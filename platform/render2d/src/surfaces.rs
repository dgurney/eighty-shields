use civ3_core::log::fatal;

use crate::bridge::ffi::{Color, Rect};
use crate::pixels::Pixels;

impl Rect {
	pub fn sized(width: i32, height: i32) -> Self {
		Self {
			left: 0,
			top: 0,
			right: width,
			bottom: height,
		}
	}

	pub fn width(self) -> i32 {
		self.right - self.left
	}

	pub fn height(self) -> i32 {
		self.bottom - self.top
	}

	pub fn is_empty(self) -> bool {
		self.right <= self.left || self.bottom <= self.top
	}

	pub fn intersect(self, other: Self) -> Self {
		Self {
			left: self.left.max(other.left),
			top: self.top.max(other.top),
			right: self.right.min(other.right),
			bottom: self.bottom.min(other.bottom),
		}
	}
}

pub struct Layout {
	pub size: Rect,
	pub clip: Rect,
	pub stride: usize,
	pub palette: Option<Box<[u32; 256]>>,
}

impl Layout {
	fn bytes_per_pixel(&self) -> usize {
		if self.palette.is_some() { 1 } else { 2 }
	}

	pub fn row(&self, y: i32) -> std::ops::Range<usize> {
		let start = y as usize * self.stride;
		start..start + self.stride
	}

	fn rgb(&self, row: &[u8], x: usize) -> u32 {
		if let Some(palette) = &self.palette {
			palette[row[x] as usize]
		} else {
			rgb555_to_rgb(u16::from_le_bytes([row[2 * x], row[2 * x + 1]]))
		}
	}

	fn put_rgb(&self, row: &mut [u8], x: usize, rgb: u32) {
		if let Some(palette) = &self.palette {
			row[x] = nearest_index(palette, rgb);
		} else {
			row[2 * x..2 * x + 2].copy_from_slice(&rgb_to_rgb555(rgb).to_le_bytes());
		}
	}
}

pub struct Surface {
	pub layout: Layout,
	pub pixels: Pixels,
	pub font: u32,
	pub color: Color,
	pub lines_ready: bool,
}

impl Surface {
	pub fn new(width: i32, height: i32, bpp: u32, colors: &[u32]) -> Option<Self> {
		// jgl asks for paletted or RGB555 DIBs. Only its unused LoadPNG entry
		// point could ask for a different depth.
		if bpp != 8 && bpp != 16 {
			fatal(format_args!(
				"surface of {bpp} bits a pixel not implemented"
			));
		}
		if width <= 0 || height <= 0 {
			return None;
		}
		let stride = u32::try_from((width as u64 * u64::from(bpp)).div_ceil(32) * 4).ok()? as usize;
		let pixels = Pixels::new(stride.checked_mul(height as usize)?)?;
		let size = Rect::sized(width, height);
		let mut surface = Self {
			layout: Layout {
				size,
				clip: size,
				stride,
				palette: (bpp == 8).then(|| Box::new([0; 256])),
			},
			pixels,
			font: 0,
			color: Color::default(),
			lines_ready: false,
		};
		surface.set_palette(colors);
		Some(surface)
	}

	pub fn set_palette(&mut self, colors: &[u32]) {
		if let Some(palette) = &mut self.layout.palette {
			for (entry, &color) in palette.iter_mut().zip(colors) {
				*entry = color & 0xFF_FFFF;
			}
		}
	}

	pub fn blit(&mut self, to: Rect, source: &Self, from: Rect) {
		copy(
			&self.layout,
			&mut self.pixels,
			to,
			Image {
				layout: &source.layout,
				pixels: &source.pixels,
				first_row: 0,
			},
			from,
		);
	}

	pub fn blit_self(&mut self, to: Rect, from: Rect) {
		if to.intersect(self.layout.clip).is_empty() {
			return;
		}
		// Screen shake copies potentially overlapping parts of one surface.
		// Keep the source rows as they were before any destination write.
		let top = from.top.max(0);
		let bottom = from
			.bottom
			.max(from.top.saturating_add(1))
			.min(self.layout.size.bottom);
		let rows = if top < bottom {
			self.pixels[self.layout.row(top).start..self.layout.row(bottom).start].to_vec()
		} else {
			Vec::new()
		};
		copy(
			&self.layout,
			&mut self.pixels,
			to,
			Image {
				layout: &self.layout,
				pixels: &rows,
				first_row: top,
			},
			from,
		);
	}

	pub fn draw_glyph(&mut self, area: Rect, coverage: &[u8], color: TextColor) {
		let clip = self.layout.clip.intersect(area);
		if clip.is_empty() {
			return;
		}
		let width = area.width() as usize;
		let x = (clip.left - area.left) as usize;
		let n = clip.width() as usize;
		for y in clip.top..clip.bottom {
			let offset = (y - area.top) as usize * width + x;
			let mask = &coverage[offset..offset + n];
			let row = &mut self.pixels[self.layout.row(y)];
			for (x, &alpha) in (clip.left as usize..).zip(mask) {
				if alpha == 0 {
					continue;
				}
				match color {
					TextColor::Index(index) => row[x] = index,
					TextColor::Rgb(fg) => {
						let rgb = if alpha == 255 {
							fg
						} else {
							let alpha = u32::from(alpha);
							let bg = self.layout.rgb(row, x);
							let mix = |shift: u32| {
								let f = (fg >> shift) & 255;
								let b = (bg >> shift) & 255;
								((b * (255 - alpha) + f * alpha + 127) / 255) << shift
							};
							mix(16) | mix(8) | mix(0)
						};
						self.layout.put_rgb(row, x, rgb);
					}
				}
			}
		}
	}

	pub fn underline(&mut self, area: Rect, color: TextColor) {
		let clip = self.layout.clip.intersect(area);
		for y in clip.top..clip.bottom {
			let row = &mut self.pixels[self.layout.row(y)];
			for x in clip.left..clip.right {
				match color {
					TextColor::Index(index) => row[x as usize] = index,
					TextColor::Rgb(rgb) => self.layout.put_rgb(row, x as usize, rgb),
				}
			}
		}
	}

	pub fn text_color(&self) -> TextColor {
		let color = self.color;
		let rgb = if color.indexed {
			0
		} else {
			u32::from(color.red) << 16 | u32::from(color.green) << 8 | u32::from(color.blue)
		};
		match &self.layout.palette {
			Some(palette) => TextColor::Index(if color.indexed {
				u8::try_from(color.index).unwrap_or(0)
			} else {
				nearest_index(palette, rgb)
			}),
			None => TextColor::Rgb(rgb),
		}
	}
}

#[derive(Clone, Copy)]
pub enum TextColor {
	Index(u8),
	Rgb(u32),
}

pub fn rgb555_to_rgb(pixel: u16) -> u32 {
	let p = u32::from(pixel);
	let widen = |v| (v << 3) | (v >> 2);
	widen((p >> 10) & 31) << 16 | widen((p >> 5) & 31) << 8 | widen(p & 31)
}

fn rgb_to_rgb555(rgb: u32) -> u16 {
	((((rgb >> 19) & 31) << 10) | (((rgb >> 11) & 31) << 5) | ((rgb >> 3) & 31)) as u16
}

fn nearest_index(palette: &[u32; 256], rgb: u32) -> u8 {
	let mut best = 0;
	let mut best_distance = i32::MAX;
	for (index, &color) in palette.iter().enumerate() {
		let diff = |shift| ((color >> shift) & 255u32) as i32 - ((rgb >> shift) & 255u32) as i32;
		let distance = diff(16).pow(2) + diff(8).pow(2) + diff(0).pow(2);
		if distance < best_distance {
			best = index as u8;
			best_distance = distance;
		}
	}
	best
}

// The tutorial restores a box relative to its pointer, right to left when
// the citizens are left of the popup (0x005b1cd9). GDI orders both rectangles
// in that case. Opposite signs would mirror, which the game never requests.
pub fn order(to: &mut Rect, from: &mut Rect) {
	if to.width() < 0 && from.width() < 0 {
		std::mem::swap(&mut to.left, &mut to.right);
		std::mem::swap(&mut from.left, &mut from.right);
	}
	if to.height() < 0 && from.height() < 0 {
		std::mem::swap(&mut to.top, &mut to.bottom);
		std::mem::swap(&mut from.top, &mut from.bottom);
	}
	let (dw, dh, sw, sh) = (to.width(), to.height(), from.width(), from.height());
	if dw < 0 || dh < 0 || sw < 0 || sh < 0 {
		fatal(format_args!(
			"blit with mirroring extents ({dw}x{dh} from {sw}x{sh}) not implemented"
		));
	}
}

struct Image<'a> {
	layout: &'a Layout,
	pixels: &'a [u8],
	first_row: i32,
}

impl Image<'_> {
	fn row(&self, y: i32) -> &[u8] {
		&self.pixels[self.layout.row(y - self.first_row)]
	}

	fn rgb(&self, x: i32, y: i32) -> u32 {
		self.layout.rgb(self.row(y), x as usize)
	}
}

fn copy(dst: &Layout, pixels: &mut [u8], to: Rect, src: Image<'_>, from: Rect) {
	let clip = to.intersect(dst.clip);
	if clip.is_empty() {
		return;
	}
	let (dw, dh, sw, sh) = (to.width(), to.height(), from.width(), from.height());
	if sw == dw && sh == dh {
		let off = from.left - to.left;
		let lo = clip.left.max(-off);
		let hi = clip.right.min(src.layout.size.right - off);
		if lo >= hi {
			return;
		}
		let bytes = dst.bytes_per_pixel();
		for y in clip.top..clip.bottom {
			let sy = from.top + (y - to.top);
			if !(0..src.layout.size.bottom).contains(&sy) {
				continue;
			}
			let input = src.row(sy);
			let output = &mut pixels[dst.row(y)];
			if bytes == src.layout.bytes_per_pixel() {
				let source = (lo + off) as usize * bytes..(hi + off) as usize * bytes;
				output[lo as usize * bytes..hi as usize * bytes].copy_from_slice(&input[source]);
			} else {
				for x in lo..hi {
					dst.put_rgb(
						output,
						x as usize,
						src.layout.rgb(input, (x + off) as usize),
					);
				}
			}
		}
		return;
	}

	let sx = |x| from.left + (i64::from(x - to.left) * i64::from(sw) / i64::from(dw)) as i32;
	let sy = |y| from.top + (i64::from(y - to.top) * i64::from(sh) / i64::from(dh)) as i32;
	for y in clip.top..clip.bottom {
		let from_y = sy(y);
		if !(0..src.layout.size.bottom).contains(&from_y) {
			continue;
		}
		let row = &mut pixels[dst.row(y)];
		for x in clip.left..clip.right {
			let from_x = sx(x);
			if !(0..src.layout.size.right).contains(&from_x) {
				continue;
			}
			let mut rgb = src.rgb(from_x, from_y);
			if sw > dw || sh > dh {
				// jgl leaves GDI in BLACKONWHITE mode, which ANDs in the
				// pixels dropped while shrinking either axis.
				let end_x = sx(x + 1).max(from_x + 1).min(src.layout.size.right);
				let end_y = sy(y + 1).max(from_y + 1).min(src.layout.size.bottom);
				for yy in from_y..end_y {
					for xx in from_x..end_x {
						rgb &= src.rgb(xx, yy);
					}
				}
			}
			dst.put_rgb(row, x as usize, rgb);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	fn rect(left: i32, top: i32, right: i32, bottom: i32) -> Rect {
		Rect {
			left,
			top,
			right,
			bottom,
		}
	}

	#[test]
	fn dib_rows_and_clipped_blit() {
		assert!(Surface::new(0, 3, 8, &[]).is_none());
		assert!(Surface::new(3, -1, 16, &[]).is_none());
		let mut src = Surface::new(3, 2, 8, &[0, 0xFFFF_0000, 0xFF00, 0xFF]).unwrap();
		assert_eq!(&*src.pixels, &[0; 8]);
		src.pixels.copy_from_slice(&[0, 1, 2, 0xEE, 3, 2, 1, 0xEE]);
		let mut dst = Surface::new(3, 2, 16, &[]).unwrap();
		dst.layout.clip = rect(1, 0, 3, 2);
		dst.blit(dst.layout.size, &src, src.layout.size);
		assert_eq!(
			&*dst.pixels,
			&[
				0, 0, 0, 0x7C, 0xE0, 0x3, 0, 0, 0, 0, 0xE0, 0x3, 0, 0x7C, 0, 0
			]
		);

		// When both depths match, GDI copies the indices without translating.
		let mut indexed = Surface::new(3, 2, 8, &[]).unwrap();
		indexed.blit(rect(0, 0, 3, 2), &src, rect(-1, -1, 2, 1));
		assert_eq!(&*indexed.pixels, &[0, 0, 0, 0, 0, 0, 1, 0]);
	}

	#[test]
	fn stretches_in_order_and_ands_dropped_pixels() {
		let mut src = Surface::new(2, 2, 16, &[]).unwrap();
		for (pixel, value) in src
			.pixels
			.as_chunks_mut::<2>()
			.0
			.iter_mut()
			.zip([0x7FFF_u16, 0x7FE0, 0x7C1F, 0x7C1F])
		{
			*pixel = value.to_le_bytes();
		}
		let mut dst = Surface::new(3, 2, 16, &[]).unwrap();
		let mut to = rect(1, 2, 0, 0);
		let mut from = rect(2, 2, 0, 0);
		order(&mut to, &mut from);
		dst.blit(to, &src, from);
		assert_eq!(dst.pixels[0..2], 0x7FE0_u16.to_le_bytes());
		assert_eq!(dst.pixels[8..10], 0x7C1F_u16.to_le_bytes());

		dst.blit(rect(0, 0, 3, 1), &src, rect(0, 0, 2, 1));
		assert_eq!(&dst.pixels[..8], &[255, 127, 255, 127, 224, 127, 0, 0]);
		dst.blit(rect(0, 1, 1, 2), &src, src.layout.size);
		assert_eq!(dst.pixels[8..10], 0x7C00_u16.to_le_bytes());
	}

	#[test]
	fn overlapping_self_copy_reads_original_rows() {
		let mut surface = Surface::new(3, 3, 8, &[]).unwrap();
		surface
			.pixels
			.copy_from_slice(&[1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0]);
		surface.blit_self(rect(1, 1, 3, 3), rect(0, 0, 2, 2));
		assert_eq!(&*surface.pixels, &[1, 2, 3, 0, 4, 1, 2, 0, 7, 4, 5, 0]);
		surface.blit_self(rect(0, 0, 3, 3), rect(0, 2, 1, 2));
		assert_eq!(&*surface.pixels, &[0; 12]);
	}
}
