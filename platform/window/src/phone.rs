//! The phone presents a live part of the game's framebuffer under a layer
//! of touch controls. The game still owns its original surfaces and clock.
#[cfg(not(test))]
pub use crate::uikit::long_press;
#[cfg(not(test))]
pub use crate::window::click_from_touch;
use crate::{Rect, Size, geometry::Layout, gesture::Point};

pub const GAME: Size = Size {
	width: 1024,
	height: 768,
};

// Layout and contacts use UIKit points. Two samples per point keep the
// small type crisp without rasterizing the entire map at the panel's DPI.
pub const SCALE: i32 = 2;

// iPhone 18 Pro in landscape, with the home indicator at the bottom.
const DEFAULT_PREVIEW: &str = "874x402,62,0,62,20";

// Keep host window units separate from the phone's points. A small window
// or an iPad in split view must never select the phone interface by itself.
#[cfg(not(test))]
pub(crate) static PREVIEW: std::sync::LazyLock<Option<(i32, i32)>> =
	std::sync::LazyLock::new(|| {
		if cfg!(any(target_os = "ios", target_os = "emscripten")) {
			return None;
		}
		let spec = std::env::var("CIV3R_PHONE_WINDOW")
			.ok()
			.filter(|s| !s.is_empty())?;
		Some(
			dimensions(&spec)
				.expect("CIV3R_PHONE_WINDOW expects a positive WxH in window coordinates"),
		)
	});

fn dimensions(spec: &str) -> Option<(i32, i32)> {
	let (w, h) = spec.split_once('x')?;
	let (width, height) = (w.parse().ok()?, h.parse().ok()?);
	(width > 0 && height > 0).then_some((width, height))
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Device {
	pub width: i32,
	pub height: i32,
	pub safe: Rect,
}

impl Device {
	pub fn bounds(self) -> Rect {
		Rect::sized(0, 0, self.width, self.height)
	}

	pub fn output(self) -> Size {
		Size {
			width: (self.width * SCALE) as u32,
			height: (self.height * SCALE) as u32,
		}
	}

	pub(crate) fn layout(self) -> Layout {
		Layout {
			screen: self.output(),
			keep_aspect: true,
			integer_scale: false,
		}
	}

	// Match the presenter's pixel rounding, including fractional desktop
	// scaling. The bars beside a resized phone aren't touch targets.
	pub(crate) fn preview_point(
		self,
		window: (i32, i32),
		pixels: (i32, i32),
		x: f32,
		y: f32,
	) -> Option<Point> {
		let r = self.layout().rect(pixels.0, pixels.1);
		let x = (x * pixels.0 as f32 / window.0 as f32 - r.left as f32) / r.width() as f32;
		let y = (y * pixels.1 as f32 / window.1 as f32 - r.top as f32) / r.height() as f32;
		((0.0..1.0).contains(&x) && (0.0..1.0).contains(&y)).then_some(Point {
			x: x * self.width as f32,
			y: y * self.height as f32,
		})
	}

	#[cfg(not(test))]
	pub(crate) fn detect(window: crate::sdl::Window, previous: Option<Self>) -> Option<Self> {
		if crate::uikit::is_phone() {
			return Some(Self::landscape(
				window.points(),
				window.safe_area(),
				previous,
			));
		}
		if PREVIEW.is_none() && !(civ3_core::clock::deterministic() && crate::sdl::unseen_video()) {
			return None;
		}
		let spec = std::env::var("CIV3R_PHONE").ok().filter(|s| !s.is_empty());
		let spec = spec
			.as_deref()
			.or(PREVIEW.is_some().then_some(DEFAULT_PREVIEW))?;
		Some(
			Self::parse(spec)
				.expect("CIV3R_PHONE expects WxH[,left,top,right,bottom] in landscape points"),
		)
	}

	fn landscape(
		points: Option<(i32, i32)>,
		safe: Option<(i32, i32, i32, i32)>,
		previous: Option<Self>,
	) -> Self {
		// UIKit can report the bounds and safe area in separate events.
		// Only use the launch size before the first landscape layout.
		let (width, height) = match points {
			Some((w, h)) if w >= 480 && h >= 280 && w >= h => (w, h),
			_ => match previous {
				Some(device) => return device,
				None => (568, 320),
			},
		};
		let bounds = Rect::sized(0, 0, width, height);
		let safe = safe
			.map(|(x, y, w, h)| Rect::sized(x, y, w, h).intersect(bounds))
			.filter(|r| r.width() >= 480 && r.height() >= 280)
			.or_else(|| previous.filter(|p| p.bounds() == bounds).map(|p| p.safe))
			.unwrap_or(bounds);
		Self {
			width,
			height,
			safe,
		}
	}

	fn parse(spec: &str) -> Option<Self> {
		let mut fields = spec.split(',');
		let (width, height) = dimensions(fields.next()?)?;
		let mut inset = [0; 4];
		if fields.clone().next().is_some() {
			for side in &mut inset {
				*side = fields.next()?.parse().ok()?;
			}
		}
		if fields.next().is_some()
			|| width > 4096
			|| height > width
			|| inset.iter().any(|&v| !(0..=width).contains(&v))
		{
			return None;
		}
		let [left, top, right, bottom] = inset;
		let safe = Rect::sized(left, top, width - left - right, height - top - bottom);
		(safe.width() >= 480 && safe.height() >= 280).then_some(Self {
			width,
			height,
			safe,
		})
	}
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct View {
	/// Pixels in the game's framebuffer.
	pub source: Rect,
	/// Points on the phone.
	pub target: Rect,
}

impl View {
	pub fn point(self, x: i32, y: i32) -> (i32, i32) {
		let s = self.source;
		let t = self.target;
		(
			s.left + ((2 * (x - t.left) + 1) * s.width()).div_euclid(2 * t.width()),
			s.top + ((2 * (y - t.top) + 1) * s.height()).div_euclid(2 * t.height()),
		)
	}

	fn draw(self, input: &[u32], output: &mut [u32], device: Device) {
		let s = self.source;
		let t = self.target;
		let visible = device.bounds().intersect(t);
		if visible.empty() || s.empty() {
			return;
		}
		debug_assert_eq!(s.intersect(GAME.rect()), s);
		let src = GAME.width as usize;
		let dst = device.output().width as usize;
		let axis = |start: i32, len: i32, origin: i32, size: i32| {
			let step = (size as i64) << 16;
			(start * SCALE..(start + len) * SCALE).map(move |i: i32| {
				let pos =
					((i - start * SCALE) as i64 * 2 + 1) * step / (2 * len.max(1) * SCALE) as i64;
				let p = ((pos - 32768) >> 8).clamp(0, ((size - 1) << 8) as i64) as usize;
				let a = origin as usize + (p >> 8);
				(
					a,
					(a + 1).min((origin + size - 1) as usize),
					(p & 255) as u32,
				)
			})
		};
		let columns: Vec<_> = axis(t.left, t.width(), s.left, s.width())
			.skip(((visible.left - t.left) * SCALE) as usize)
			.take((visible.width() * SCALE) as usize)
			.collect();
		let rows = axis(t.top, t.height(), s.top, s.height())
			.skip(((visible.top - t.top) * SCALE) as usize);
		let start = (visible.top as usize * dst + visible.left as usize) * SCALE as usize;
		// At handset scale several output lines share a source row.
		// Reuse its horizontal interpolation and keep the vertical pass
		// contiguous for the vectorizer.
		let expand = |n: usize, out: &mut [u32]| {
			let row = &input[n * src..][..src];
			for (p, &(x, right, fx)) in out.iter_mut().zip(&columns) {
				*p = mix(row[x], row[right], fx);
			}
		};
		let mut top = vec![0; columns.len()];
		let mut bottom = vec![0; columns.len()];
		let mut cached = None;
		for (line, (y, next, fy)) in rows.take((visible.height() * SCALE) as usize).enumerate() {
			if cached != Some((y, next)) {
				if cached.is_some_and(|(_, last)| last == y) {
					std::mem::swap(&mut top, &mut bottom);
				} else {
					expand(y, &mut top);
				}
				expand(next, &mut bottom);
				cached = Some((y, next));
			}
			let row = &mut output[start + line * dst..][..columns.len()];
			for ((out, &a), &b) in row.iter_mut().zip(&top).zip(&bottom) {
				*out = mix(a, b, fy);
			}
		}
	}
}

// Interpolate red and blue in parallel, using the spare byte above each.
#[inline]
fn mix(a: u32, b: u32, f: u32) -> u32 {
	let rb = (a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f;
	let g = (a & 0xff00) * (256 - f) + (b & 0xff00) * f;
	((rb >> 8) & 0xff00ff) | ((g >> 8) & 0xff00)
}

#[derive(Default)]
pub(crate) struct Layer {
	pub views: Vec<View>,
	/// Straight ARGB over the views.
	pub pixels: Vec<u32>,
}

impl Layer {
	pub(crate) fn compose(&self, device: Device, input: &[u32], output: &mut [u32]) {
		if !self
			.views
			.first()
			.is_some_and(|v| v.target == device.bounds())
		{
			output.fill(0);
		}
		for view in &self.views {
			view.draw(input, output, device);
		}
		for (dst, &src) in output.iter_mut().zip(&self.pixels) {
			match src >> 24 {
				0 => (),
				255 => *dst = src,
				alpha => *dst = mix(*dst, src, alpha),
			}
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn safe_area_is_in_points_and_does_not_crop_the_map() {
		let p = Device::parse(DEFAULT_PREVIEW).unwrap();
		assert_eq!(
			p,
			Device::landscape(Some((874, 402)), Some((62, 0, 750, 382)), None)
		);
		assert_eq!(p.safe, Rect::sized(62, 0, 750, 382));
		assert_eq!(
			p.output(),
			Size {
				width: 1748,
				height: 804
			}
		);
		assert_eq!(p.bounds(), Rect::sized(0, 0, 874, 402));
		assert!(Device::parse("402x874").is_none());
		assert!(Device::parse("874x402,62,0").is_none());
		assert!(Device::parse("874x402,62,0,600,0").is_none());
	}

	#[test]
	fn preview_tracks_the_displayed_phone_after_scaling_and_resizing() {
		let p = Device::parse(DEFAULT_PREVIEW).unwrap();
		let point = |window, pixels, x, y| {
			p.preview_point(window, pixels, x, y)
				.map(|p| (p.x as i32, p.y as i32))
		};
		// The same Load Game button at fractional desktop scaling and
		// with the entire phone panel shown pixel for pixel.
		assert_eq!(
			point((621, 285), (932, 428), 143.0, 177.0),
			Some((201, 249))
		);
		assert_eq!(
			point((1748, 804), (2622, 1206), 403.0, 499.0),
			Some((201, 249))
		);
		for (w, h) in [(1000, 402), (874, 610)] {
			let project = |x, y| point((w, h), (w, h), x, y);
			assert_eq!(project(w as f32 / 2.0, h as f32 / 2.0), Some((437, 201)));
			assert_eq!(project(0.0, 0.0), None);
			assert_eq!(project((w - 1) as f32, (h - 1) as f32), None);
		}
	}

	#[test]
	fn transient_sizes_keep_a_usable_landscape_view() {
		for points in [None, Some((0, 0)), Some((402, 874))] {
			let device = Device::landscape(points, Some((0, 0, 0, 0)), None);
			assert_eq!(device.bounds(), device.safe);
			assert!(device.safe.width() >= 480 && device.safe.height() >= 280);
		}
	}

	#[test]
	fn an_incomplete_window_event_keeps_the_current_phone_layout() {
		let current = Device::parse(DEFAULT_PREVIEW).unwrap();
		for points in [None, Some((0, 0)), Some((402, 874))] {
			assert_eq!(
				Device::landscape(points, Some((0, 62, 402, 750)), Some(current)),
				current
			);
		}
		let points = Some((874, 402));
		for safe in [None, Some((0, 0, 0, 0)), Some((0, 62, 402, 750))] {
			assert_eq!(Device::landscape(points, safe, Some(current)), current);
		}
		let changed = Device::landscape(points, Some((62, 0, 750, 402)), Some(current));
		assert_eq!(changed.safe, Rect::sized(62, 0, 750, 402));
	}

	#[test]
	fn touches_sample_the_centres_of_the_displayed_points() {
		let mut buf = vec![0; (GAME.width * GAME.height) as usize];
		let p = Device {
			width: 3,
			height: 2,
			safe: Rect::sized(0, 0, 3, 2),
		};
		let v = View {
			source: Rect::sized(9, 12, 8, 4),
			target: Rect::sized(-1, 0, 4, 2),
		};
		assert_eq!(v.point(0, 0), (12, 13));
		assert_eq!(v.point(2, 1), (16, 15));
		for y in 12..16 {
			for x in 9..17 {
				buf[y * GAME.width as usize + x] = (x + 100 * y) as u32;
			}
		}
		let mut pixels = vec![0; 24];
		pixels[1] = 0xffff0000;
		pixels[2] = 0x80000000;
		let layer = Layer {
			views: vec![v],
			pixels,
		};
		let mut output = [0; 24];
		layer.compose(p, &buf, &mut output);
		assert_eq!(output[0], 1211);
		assert_eq!(output[1], 0xffff0000);
		assert_eq!(output[2], mix(1213, 0, 128));
		assert_eq!(output[23], 1516);
	}
}
