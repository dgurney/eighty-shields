//! Lines drawn into the pixels of a surface, as the game's line object draws
//! them: antialiased, alpha-blended, and optionally dashed. A pen holds its
//! own colour, width and dash; nothing is current, so every call names its
//! pen. Every call with pen 0 does nothing.
//!
//! A pen is a number, as the game keeps it in a 32-bit field.

use civ3_core::log::{Level, fatal, log};
use zeno::{Command, Mask, PathBuilder, Vector};

use crate::renderer::renderer;
use crate::surface::Handle;
use crate::surfaces::Surface;

pub type PenHandle = u32;

// Marks the surface as one pens can be opened on, which must be one of 16
// bits a pixel.
pub fn prepare(handle: Handle) {
	let mut renderer = renderer();
	let Some(surface) = renderer
		.surfaces
		.entries
		.get_mut(&handle)
		.filter(|s| s.layout.palette.is_none())
	else {
		fatal(format_args!(
			"lines::prepare({handle:08x}): not a 16-bit surface"
		));
	};
	surface.lines_ready = true;
}

// A pen on the surface: white, opaque, one pixel wide and solid. 0 if the
// surface was never prepared; pens otherwise count up from 0x00010000.
pub fn open(handle: Handle) -> PenHandle {
	let mut renderer = renderer();
	let Some(surface) = renderer.surfaces.entries.get(&handle) else {
		fatal(format_args!("lines::open({handle:08x}): no such surface"));
	};
	// jgl remakes the surface when it resizes one. Windows refused a GL
	// context on a DC without a pixel format, so those lines disappear.
	if !surface.lines_ready {
		log(
			Level::Warn,
			format_args!(
				"lines::open({handle:08x}): the surface was never prepared, so no lines on it"
			),
		);
		return 0;
	}
	let (width, height) = (surface.layout.size.right, surface.layout.size.bottom);
	let pen = renderer.pens.insert(Pen::new(handle, width, height));
	log(
		Level::Debug,
		format_args!("lines::open({handle:08x}) = {pen:08x}, {width}x{height}"),
	);
	pen
}

pub fn close(pen: PenHandle) {
	if pen != 0 && renderer().pens.entries.remove(&pen).is_none() {
		fatal(format_args!("lines::close({pen:08x}): no such pen"));
	}
}

fn edit_pen(pen: PenHandle, call: &str, edit: impl FnOnce(&mut Pen)) {
	if pen != 0 {
		let mut renderer = renderer();
		let state = renderer
			.pens
			.entries
			.get_mut(&pen)
			.unwrap_or_else(|| fatal(format_args!("lines::{call}({pen:08x}): no such pen")));
		edit(state);
	}
}

// Channels in [0, 1].
pub fn color(pen: PenHandle, red: f32, green: f32, blue: f32, alpha: f32) {
	edit_pen(pen, "color", |state| {
		state.color = [red, green, blue, alpha]
	});
}

pub fn width(pen: PenHandle, width: f32) {
	edit_pen(pen, "width", |state| state.width = width);
}

// Dashed: 5 pixels off, 5 on, and so on, restarting for every line.
pub fn dashed(pen: PenHandle, dashed: bool) {
	edit_pen(pen, "dashed", |state| state.dashed = dashed);
}

// A line between two pixel corners of the surface, x to the right and y down
// from its top-left corner: (x, y) is the corner shared by pixels x - 1 and x
// of rows y - 1 and y.
pub fn line(pen: PenHandle, x1: i32, y1: i32, x2: i32, y2: i32) {
	if pen == 0 {
		return;
	}
	let mut renderer = renderer();
	let renderer = &mut *renderer;
	let state = renderer
		.pens
		.entries
		.get(&pen)
		.unwrap_or_else(|| fatal(format_args!("lines::line({pen:08x}): no such pen")));
	let surface = renderer
		.surfaces
		.entries
		.get_mut(&state.surface)
		.unwrap_or_else(|| {
			fatal(format_args!(
				"lines::line({pen:08x}): the pen's surface is gone"
			))
		});
	state.draw(surface, [x1, y1], [x2, y2]);
}

pub(crate) struct Pen {
	pub surface: u32,
	size: [f64; 2],
	pub color: [f32; 4],
	pub width: f32,
	pub dashed: bool,
}

impl Pen {
	pub fn new(surface: u32, width: i32, height: i32) -> Self {
		Self {
			surface,
			size: [width.into(), height.into()],
			color: [1.; 4],
			width: 1.,
			dashed: false,
		}
	}

	pub fn draw(&self, surface: &mut Surface, a: [i32; 2], b: [i32; 2]) {
		// Civ3's line object (0x0062b1a0..0x0062b5f0) sets glOrtho(0, w,
		// 0, h, -1, 1). Keep its projection, clipping and viewport round trip.
		let project =
			|v: [i32; 2]| std::array::from_fn(|i| (2. / self.size[i]) * f64::from(v[i]) - 1.);
		let Some((a, b)) = clip_segment(project(a), project(b)) else {
			return;
		};
		let viewport = |v: [f64; 2]| std::array::from_fn(|i| (v[i] + 1.) * self.size[i] / 2.);
		let (a, b) = (viewport(a), viewport(b));
		log(
			Level::Trace,
			format_args!(
				"gl line {a:?}-{b:?} rgba {:?} width {}{}",
				self.color,
				self.width,
				if self.dashed { " stipple" } else { "" },
			),
		);
		let size = [surface.layout.size.right, surface.layout.size.bottom];
		// NT's bitmap OpenGL mapped window row y to DIB scanline y. jgl's
		// DIB is top-down, which is why this draws in display row order.
		raster_line(self.width, self.dashed, a, b, size, |x, y, mask| {
			let row = &mut surface.pixels[surface.layout.row(y as i32)];
			for (x, &coverage) in (x..).zip(mask) {
				if coverage != 0 {
					let pixel = &mut row[x * 2..x * 2 + 2];
					let value = u16::from_le_bytes([pixel[0], pixel[1]]);
					let mixed = blend_pixel(value, x, y, self.color, f32::from(coverage) / 255.);
					pixel.copy_from_slice(&mixed.to_le_bytes());
				}
			}
		});
	}
}

// Liang-Barsky in normalized device coordinates. Distances are measured
// from the first vertex, including when a stippled line runs backwards.
fn clip_segment(a: [f64; 2], b: [f64; 2]) -> Option<([f64; 2], [f64; 2])> {
	let (mut enter, mut exit) = (0.0_f64, 1.0_f64);
	for i in 0..2 {
		for sign in [1., -1.] {
			let (da, db) = (1. + sign * a[i], 1. + sign * b[i]);
			if da < 0. && db < 0. {
				return None;
			}
			if da < 0. {
				enter = enter.max(da / (da - db));
			} else if db < 0. {
				exit = exit.min(da / (da - db));
			}
		}
	}
	let at = |t| std::array::from_fn(|i| a[i] + (b[i] - a[i]) * t);
	(enter <= exit).then(|| {
		(
			if enter == 0. { a } else { at(enter) },
			if exit == 1. { b } else { at(exit) },
		)
	})
}

fn raster_line(
	width: f32,
	dashed: bool,
	a: [f64; 2],
	b: [f64; 2],
	size: [i32; 2],
	mut out: impl FnMut(usize, usize, &[u8]),
) {
	let length = (b[0] - a[0]).hypot(b[1] - a[1]);
	if length == 0. {
		return;
	}
	let direction = [(b[0] - a[0]) / length, (b[1] - a[1]) / length];
	let half_width = f64::from(width) / 2.;
	let normal = [-direction[1] * half_width, direction[0] * half_width];
	let mut path = Vec::<Command>::new();
	let (mut lo, mut hi) = ([f32::INFINITY; 2], [f32::NEG_INFINITY; 2]);
	let mut quad = |start: f64, end: f64| {
		for (i, (along, side)) in [(start, 1.), (end, 1.), (end, -1.), (start, -1.)]
			.into_iter()
			.enumerate()
		{
			let point: [f32; 2] =
				std::array::from_fn(|j| (a[j] + direction[j] * along + side * normal[j]) as f32);
			for j in 0..2 {
				lo[j] = lo[j].min(point[j]);
				hi[j] = hi[j].max(point[j]);
			}
			if i == 0 {
				path.move_to(point);
			} else {
				path.line_to(point);
			}
		}
		path.close();
	};
	if dashed {
		// glLineStipple(5, 0xAAAA): skip 5, draw 5, from the clipped first
		// vertex of every segment. Count by length, at any angle.
		let mut start = 5.;
		while start < length {
			quad(start, (start + 5.).min(length));
			start += 10.;
		}
	} else {
		quad(0., length);
	}
	let lo: [i32; 2] = std::array::from_fn(|i| (lo[i].floor() as i32).clamp(0, size[i]));
	let hi: [i32; 2] = std::array::from_fn(|i| (hi[i].ceil() as i32).clamp(0, size[i]));
	if hi[0] <= lo[0] || hi[1] <= lo[1] {
		return;
	}
	let (w, h) = ((hi[0] - lo[0]) as u32, (hi[1] - lo[1]) as u32);
	let (mask, _) = Mask::new(path.as_slice())
		.size(w, h)
		.offset(Vector::new(-lo[0] as f32, -lo[1] as f32))
		.render();
	for (y, row) in mask.chunks_exact(w as usize).enumerate() {
		out(lo[0] as usize, lo[1] as usize + y, row);
	}
}

// GL_DITHER is enabled by default. Thresholds are (Bayer[y][x] + 0.5)/16.
fn blend_pixel(dst: u16, x: usize, y: usize, color: [f32; 4], coverage: f32) -> u16 {
	const BAYER: [[u8; 4]; 4] = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]];
	let threshold = (f32::from(BAYER[y & 3][x & 3]) + 0.5) / 16.;
	let alpha = color[3] * coverage;
	let mut pixel = 0;
	for (channel, shift) in color[..3].iter().zip([10, 5, 0]) {
		let bg = f32::from((dst >> shift) & 31) / 31.;
		let value = channel * alpha + bg * (1. - alpha);
		pixel |= ((value * 31. + threshold) as u16) << shift;
	}
	pixel
}

#[cfg(test)]
mod tests {
	use super::*;
	use rand_mt::Mt;

	const WIDTHS: [f32; 5] = [1., 2., 3., 4., 6.];
	const SIZE: [i32; 2] = [100, 100];

	struct Coverage {
		size: [i32; 2],
		pixels: Vec<f64>,
	}

	impl Coverage {
		fn draw(width: f32, stippled: bool, a: [f64; 2], b: [f64; 2], size: [i32; 2]) -> Self {
			let mut pixels = vec![0.; (size[0] * size[1]) as usize];
			raster_line(width, stippled, a, b, size, |x, y, mask| {
				assert!(x + mask.len() <= size[0] as usize && y < size[1] as usize);
				let start = y * size[0] as usize + x;
				for (p, &coverage) in pixels[start..start + mask.len()].iter_mut().zip(mask) {
					assert_eq!(*p, 0., "pixel covered more than once");
					*p = f64::from(coverage) / 255.;
				}
			});
			Self { size, pixels }
		}

		fn at(&self, x: i32, y: i32) -> f64 {
			self.pixels[(y * self.size[0] + x) as usize]
		}

		fn nonzero(&self) -> impl Iterator<Item = (i32, i32, f64)> + '_ {
			self.pixels
				.iter()
				.enumerate()
				.filter(|(_, c)| **c > 0.)
				.map(|(i, &c)| (i as i32 % self.size[0], i as i32 / self.size[0], c))
		}
	}

	#[test]
	fn horizontal_and_vertical() {
		let p = Coverage::draw(1., false, [10., 20.], [50., 20.], SIZE);
		assert_eq!(p.nonzero().count(), 80);
		for (x, y, c) in p.nonzero() {
			assert!((10..50).contains(&x) && (y == 19 || y == 20) && (c - 0.5).abs() < 0.005);
		}
		let p = Coverage::draw(3., false, [5., 0.], [5., 10.], SIZE);
		assert_eq!(p.nonzero().count(), 40);
		assert!((p.at(3, 4) - 0.5).abs() < 0.005 && (p.at(6, 4) - 0.5).abs() < 0.005);
		assert_eq!([p.at(4, 4), p.at(5, 4)], [1., 1.]);
	}

	fn unit(rng: &mut Mt) -> f64 {
		f64::from(rng.next_u32()) / (f64::from(u32::MAX) + 1.)
	}

	// Reference coverage from 64x64 samples per pixel inside the GL rectangle.
	fn supersample(a: [f64; 2], b: [f64; 2], width: f64, dashed: bool, x: i32, y: i32) -> f64 {
		let length = (b[0] - a[0]).hypot(b[1] - a[1]);
		let (dx, dy) = ((b[0] - a[0]) / length, (b[1] - a[1]) / length);
		let mut hits = 0;
		for j in 0..64 {
			for i in 0..64 {
				let px = f64::from(x) + (f64::from(i) + 0.5) / 64. - a[0];
				let py = f64::from(y) + (f64::from(j) + 0.5) / 64. - a[1];
				let (along, across) = (px * dx + py * dy, -px * dy + py * dx);
				if (0. ..=length).contains(&along)
					&& across.abs() <= width / 2.
					&& (!dashed || along % 10. >= 5.)
				{
					hits += 1;
				}
			}
		}
		f64::from(hits) / 4096.
	}

	#[test]
	fn angled_lines_match_area_and_supersampling() {
		let mut rng = Mt::new(1234);
		for dashed in [false, true] {
			for i in 0..if dashed { 40 } else { 300 } {
				let width = WIDTHS[i % WIDTHS.len()];
				let mut point = || std::array::from_fn(|_| 20. + 60. * unit(&mut rng));
				let (a, b) = (point(), point());
				let length = (b[0] - a[0]).hypot(b[1] - a[1]);
				let kept = if dashed {
					(length / 10.).floor() * 5. + (length % 10. - 5.).max(0.)
				} else {
					length
				};
				let expected = kept * f64::from(width);
				let p = Coverage::draw(width, dashed, a, b, SIZE);
				let total: f64 = p.pixels.iter().sum();
				assert!(
					(total - expected).abs() < 0.01 * expected + 0.05,
					"area {total} vs {expected}"
				);
				if i < 40 {
					for (x, y, c) in p.nonzero() {
						let expected = supersample(a, b, f64::from(width), dashed, x, y);
						assert!(
							(c - expected).abs() < 0.03,
							"coverage {c} vs {expected} at ({x}, {y})"
						);
					}
				}
			}
		}
	}

	#[test]
	fn stipple_restarts_at_first_vertex() {
		let p = Coverage::draw(1., true, [0., 0.5], [23., 0.5], SIZE);
		let lit = |x| (5..10).contains(&x) || (15..20).contains(&x);
		for x in 0..23 {
			assert_eq!(p.at(x, 0), if lit(x) { 1. } else { 0. });
		}
		assert_eq!(p.nonzero().count(), 10);
		let reverse = Coverage::draw(1., true, [23., 0.5], [0., 0.5], SIZE);
		for x in 0..23 {
			assert_eq!(reverse.at(x, 0), p.at(22 - x, 0));
		}
		assert_eq!(reverse.nonzero().count(), 10);
		for end in [0., 4., 5.] {
			assert_eq!(
				Coverage::draw(1., true, [0., 0.5], [end, 0.5], SIZE)
					.nonzero()
					.count(),
				0
			);
		}
	}

	#[test]
	fn view_volume_and_surface_clipping() {
		let p = Coverage::draw(4., false, [-5., -5.], [20., 17.], [10, 10]);
		assert!(p.at(0, 0) > 0. && p.at(9, 9) > 0.);
		assert_eq!(
			Coverage::draw(1., false, [3., 3.], [3., 3.], SIZE)
				.nonzero()
				.count(),
			0
		);

		let (a, b) = ([-0.5, 0.25], [0.5, -0.75]);
		assert_eq!(clip_segment(a, b), Some((a, b)));
		assert_eq!(
			clip_segment([-3., 0.], [1., 0.5]),
			Some(([-1., 0.25], [1., 0.5]))
		);
		assert_eq!(
			clip_segment([0., 3.], [0., -3.]),
			Some(([0., 1.], [0., -1.]))
		);
		assert_eq!(
			clip_segment([1., -0.5], [1., 0.5]),
			Some(([1., -0.5], [1., 0.5]))
		);
		assert_eq!(clip_segment([-3., 2.], [3., 2.]), None);
		assert_eq!(clip_segment([0.5, 3.], [3., 0.5]), None);
	}

	fn blend_cell(pixel: u16, color: [f32; 4], coverage: f32) -> [u16; 16] {
		std::array::from_fn(|i| blend_pixel(pixel, i % 4, i / 4, color, coverage))
	}

	#[test]
	fn bayer_dither_preserves_blended_mean() {
		for v in 0..32 {
			let pixel = v << 10 | v << 5 | v;
			assert_eq!(blend_cell(pixel, [1., 0.5, 0., 0.5], 0.), [pixel; 16]);
			assert_eq!(blend_cell(pixel, [1., 0.5, 0., 0.], 1.), [pixel; 16]);
		}
		let white = 248. / 255.;
		let cell = blend_cell(0, [white, white, white, 1.], 1.);
		for pixel in cell {
			let channel = pixel & 31;
			assert!((30..=31).contains(&channel));
			assert_eq!(pixel, channel << 10 | channel << 5 | channel);
		}
		assert_eq!(cell.into_iter().filter(|pixel| pixel & 31 == 31).count(), 2);

		let beige = 29 << 10 | 27 << 5 | 23;
		let mut rng = Mt::new(1234);
		for _ in 0..1000 {
			let color = std::array::from_fn(|_| unit(&mut rng) as f32);
			let coverage = unit(&mut rng) as f32;
			let cell = blend_cell(beige, color, coverage);
			for (channel, shift) in color[..3].iter().zip([10, 5, 0]) {
				let mean = cell
					.into_iter()
					.map(|p| f32::from((p >> shift) & 31))
					.sum::<f32>()
					/ 16.;
				let alpha = color[3] * coverage;
				let bg = f32::from((beige >> shift) & 31);
				let exact = channel * 31. * alpha + bg * (1. - alpha);
				assert!((mean - exact).abs() <= 1. / 32. + 1e-4);
			}
		}
	}
}
