//! Shared sprite blit helpers: scale ratios, clipping, and unscaled /
//! 16.16 fixed-point pixel walks matching jgl.dll's original behavior
//! (mirrored quirks included).
//!
//! The walks step through the sprite's and the surface's pixels as the
//! original steps its two pointers, here byte offsets from each one's
//! pixels' start that wrap as the 32-bit pointers do. A surface's pixels are
//! its drawing surface's, which the platform lends for the walk; what the
//! walk reads is a sprite's own pixels, or a surface's, which may be the
//! ones it writes.

use civ3_base::x86::wrapping_abs;
use civ3_render2d::surface::{with_pixels, with_two_pixels};

use crate::rect::Rect;
use crate::state::JglState;
use crate::surface::JglBuffer;

/// The sprites' scale (`JGLSprite::num_x`, `num_y`, and `den`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Scale {
	pub x: i32,
	pub y: i32,
	pub unit: i32,
}

impl Scale {
	pub fn new(jgl: &JglState) -> Self {
		Self {
			x: jgl.sprite_scale_numerator_x,
			y: jgl.sprite_scale_numerator_y,
			unit: jgl.sprite_scale_denominator,
		}
	}

	/// Matches x86 cdq/xor/sub abs, which leaves i32::MIN unchanged.
	pub fn unscaled(&self) -> bool {
		wrapping_abs(self.x) == wrapping_abs(self.unit)
			&& wrapping_abs(self.y) == wrapping_abs(self.unit)
	}
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Ratios {
	pub x: f32,
	pub y: f32,
}

impl Ratios {
	pub fn new(scale: &Scale) -> Self {
		Self {
			x: (f64::from(wrapping_abs(scale.x)) / f64::from(scale.unit)) as f32,
			y: (f64::from(wrapping_abs(scale.y)) / f64::from(scale.unit)) as f32,
		}
	}
}

/// MSVC _ftol (0x1004d9ec).
pub fn ftol(v: f64) -> u32 {
	civ3_base::x86::ftol(v) as u32
}

/// The part of `r` within the surface's clip, or none where none is left.
pub fn clip(surface: &JglBuffer, r: Rect) -> Option<Rect> {
	let r = r.intersect(*surface.clip_rect());
	(!r.empty()).then_some(r)
}

/// The 16-bit pixel at byte `at` of `pixels`, little-endian as x86 stores
/// it.
pub fn load16(pixels: &[u8], at: u32) -> u16 {
	let at = at as usize;
	u16::from_le_bytes([pixels[at], pixels[at + 1]])
}

pub fn store16(pixels: &mut [u8], at: u32, value: u16) {
	let at = at as usize;
	pixels[at..at + 2].copy_from_slice(&value.to_le_bytes());
}

/// The 16-bit pixel at byte `at`, none where its bytes are not all within
/// `pixels`: where the original reads past a surface's pixels.
pub fn load16_within(pixels: &[u8], at: u32) -> Option<u16> {
	let at = at as usize;
	let bytes = pixels.get(at..at.checked_add(2)?)?;
	Some(u16::from_le_bytes([bytes[0], bytes[1]]))
}

/// The 16-bit pixel stored at byte `at`, where its bytes are within
/// `pixels`; past them, where the original writes past a surface's pixels,
/// nothing.
pub fn store16_within(pixels: &mut [u8], at: u32, value: u16) {
	let at = at as usize;
	if let Some(bytes) = at.checked_add(2).and_then(|end| pixels.get_mut(at..end)) {
		bytes.copy_from_slice(&value.to_le_bytes());
	}
}

/// The entry of a table of 16-bit pixels at byte `at`, which the original
/// reads through a byte pointer, at an odd byte too; none past the table,
/// where the original reads what follows it.
pub fn table_at_byte(table: &[u16], at: u32) -> Option<u16> {
	let word = (at >> 1) as usize;
	if at & 1 == 0 {
		return table.get(word).copied();
	}
	Some((table.get(word)? >> 8) | (table.get(word + 1)? << 8))
}

/// What a read past a sprite's pixels gives: index 0xff, which no draw
/// draws. The original reads the memory before or after the sprite's block
/// there (its mirrored walks, its blended walk at other scales than a
/// half, an alpha sprite or a mask smaller than the sprite).
pub const PAST_SPRITE: u8 = 0xff;

/// What a draw reads besides the pixels it writes: other pixels, or the
/// written ones themselves, as where a surface is drawn onto itself.
#[derive(Clone, Copy)]
pub enum Reads<'a> {
	Written,
	Apart(&'a [u8]),
}

impl Reads<'_> {
	/// The byte at `at` of what is read, `written` being the pixels the
	/// draw writes; none past them.
	pub fn byte(self, written: &[u8], at: u32) -> Option<u8> {
		match self {
			Reads::Written => written.get(at as usize).copied(),
			Reads::Apart(pixels) => pixels.get(at as usize).copied(),
		}
	}

	/// A sprite's index at `at`: past its pixels, `PAST_SPRITE`.
	pub fn index(self, written: &[u8], at: u32) -> u8 {
		self.byte(written, at).unwrap_or(PAST_SPRITE)
	}

	pub fn word(self, written: &[u8], at: u32) -> Option<u16> {
		match self {
			Reads::Written => load16_within(written, at),
			Reads::Apart(pixels) => load16_within(pixels, at),
		}
	}
}

/// Where a draw's other pixels are: a sprite's own, from jgl's heap, or a
/// drawing surface's (its handle).
#[derive(Clone, Copy)]
pub enum Source<'a> {
	Heap(&'a [u8]),
	Surface(u32),
}

/// `draw` given the pixels of the drawing surface `onto`, which it writes,
/// and those of `source`, which it reads: the original's pointers into both
/// for the draw's length.
pub fn lend<T>(onto: u32, source: Source<'_>, draw: impl FnOnce(&mut [u8], Reads<'_>) -> T) -> T {
	let lent = match source {
		Source::Heap(from) => with_pixels(onto, |to, _| draw(to, Reads::Apart(from))),
		Source::Surface(from) if from == onto => {
			with_pixels(onto, |to, _| draw(to, Reads::Written))
		}
		Source::Surface(from) => {
			with_two_pixels(onto, from, |to, _, from, _| draw(to, Reads::Apart(from)))
		}
	};
	lent.expect("a surface with pixels has its drawing surface")
}

/// `draw` given the pixels of the drawing surface `surface`.
pub fn lend_one<T>(surface: u32, draw: impl FnOnce(&mut [u8]) -> T) -> T {
	with_pixels(surface, |pixels, _| draw(pixels))
		.expect("a surface with pixels has its drawing surface")
}

// The steps through the sprite for each pixel and row of the surface, in
// 16.16 fixed point: the unit over each magnitude, as idiv makes them.
pub(crate) fn step_of(unit: i32, scale: i32, function: &str) -> u32 {
	let n = ((unit as u32) << 16) as i32;
	let d = wrapping_abs(scale);
	if d == 0 || (n == i32::MIN && d == -1) {
		civ3_base::x86::divide_error(function);
	}
	(n / d) as u32
}

/// The scaled walks' rectangle from the ratios, and with them truncated,
/// offset: the rectangle, and its left and top.
pub(crate) fn scaled_rect(
	width: i32,
	height: i32,
	x: i32,
	y: i32,
	ratios: Ratios,
) -> (Rect, u32, u32) {
	let top = (y as u32) + ftol(f64::from(ratios.y));
	let left = (x as u32) + ftol(f64::from(ratios.x));
	let right = left + ftol(f64::from(width) * f64::from(ratios.x));
	let bottom = top + ftol(f64::from(height) * f64::from(ratios.y));
	let r = Rect {
		left: left as i32,
		top: top as i32,
		right: right as i32,
		bottom: bottom as i32,
	};
	(r, left, top)
}

/// A walk of a sprite's pixels and the surface's, unscaled or by the
/// scale's 16.16 steps, which the original's two loops make alike but for
/// the size of the surface's pixels.
enum Walk {
	Unscaled {
		from: u32,
		to: u32,
		rows: u32,
		width: u32,
		step: u32,
		next: u32,
		to_next: u32,
	},
	Scaled {
		from: u32,
		to: u32,
		rows: u32,
		to_next: u32,
		next: u32,
		next_carry: u32,
		start_x: u32,
		step_x: u32,
		step_y: u32,
		step_whole_x: u32,
		backwards: bool,
		fractions: u32,
		count: u32,
	},
}

/// The walk of the sprite (`width` by `height`) at (x, y) onto the
/// surface, or none where the clip leaves nothing, which unlocks the
/// surface once. `bytes` is the size of the surface's pixels, whose first
/// is locked through slot 0x20 for 2 and 0x18 for 1.
fn plan(
	(width, height): (i32, i32),
	surface: &mut JglBuffer,
	x: i32,
	y: i32,
	scale: &Scale,
	ratios: Ratios,
	from_pitch: u32,
	to_pitch: u32,
	bytes: u32,
) -> Option<Walk> {
	let lock = |surface: &mut JglBuffer| {
		let at = if bytes == 2 {
			surface.get_data_16()
		} else {
			surface.get_data_8()
		};
		at.expect("a walked surface has pixels").0
	};
	if scale.unscaled() {
		let sprite = Rect {
			left: x,
			top: y,
			right: ((width as u32) + (x as u32)) as i32,
			bottom: ((height as u32) + (y as u32)) as i32,
		};
		let Some(r) = clip(surface, sprite) else {
			surface.release_data(1);
			return None;
		};
		let (left, top) = (r.left as u32, r.top as u32);
		let from = (top - (y as u32)) * from_pitch - (x as u32) + left;
		let to = lock(surface) + bytes * (to_pitch * top + left);
		let rows = (r.bottom as u32) - top;
		let width = (r.right as u32) - left;
		// The step along a row and to the next one, as each mirroring has
		// it.
		let step = if scale.x < 0 { !0u32 } else { 1 };
		let next = if scale.y < 0 {
			0u32 - (from_pitch + step * width)
		} else {
			from_pitch - step * width
		};
		return Some(Walk::Unscaled {
			from,
			to,
			rows,
			width,
			step,
			next,
			to_next: bytes * (to_pitch - width),
		});
	}
	// Scaled: the rectangle from the ratios, and with them truncated, offset.
	let (scaled, left, top) = scaled_rect(width, height, x, y, ratios);
	let Some(r) = clip(surface, scaled) else {
		surface.release_data(1);
		return None;
	};
	let (to_left, to_top) = (r.left as u32, r.top as u32);
	let to = lock(surface) + bytes * (to_pitch * to_top + to_left);
	let to_next = bytes * (surface.pitch() - ((r.right as u32) - to_left));
	let walked = (r.right as u32) - to_left;
	let rows = (r.bottom as u32) - to_top;
	let step_x = step_of(scale.unit, scale.x, "a sprite's blit");
	let step_y = step_of(scale.unit, scale.y, "a sprite's blit");
	// Where the clipped rectangle starts in the sprite, and the sprite's
	// pixels a row takes, as fractions whose low halves stay the fraction.
	let start_y = (to_top - top) * step_y;
	let start_x = (to_left - left) * step_x;
	let row_span = (step_x * walked + (start_x & 0xffff)) >> 16;
	let whole_y = (start_y >> 16) & 0xffff;
	let whole_x = (start_x >> 16) & 0xffff;
	let rows_y = (step_y >> 16) & 0xffff;
	let step_whole_x = (step_x >> 16) & 0xffff;
	let height = height as u32;
	let sprite_width = width as u32;
	let (from, next) = if scale.x >= 0 && scale.y >= 0 {
		(
			whole_y * from_pitch + whole_x,
			(rows_y - 1) * from_pitch + (from_pitch - row_span),
		)
	} else if scale.x >= 0 {
		(
			(height - whole_y - 1) * from_pitch + whole_x,
			rows_y * from_pitch + row_span,
		)
	} else if scale.y >= 0 {
		(
			whole_y * from_pitch - whole_x + sprite_width - 1,
			rows_y * from_pitch + row_span,
		)
	} else {
		(
			(height - whole_y - 1) * from_pitch - whole_x + sprite_width - 1,
			rows_y * from_pitch - row_span,
		)
	};
	Some(Walk::Scaled {
		from,
		to,
		rows,
		to_next,
		next,
		// A row whose fraction carries steps one more row of the sprite.
		next_carry: next + from_pitch,
		start_x,
		step_x,
		step_y,
		step_whole_x,
		backwards: scale.x < 0,
		// The fractions, y's in the upper half and x's in the lower, and
		// the count of a row's pixels in the upper half of the x step, as
		// the original's registers hold them: its loop ends when that goes
		// below 0.
		fractions: (start_y << 16) | (start_x & 0xffff),
		count: (walked - 1) << 16,
	})
}

/// The planned walk over the lent pixels: `pixel` gets each pixel's sprite
/// byte and the surface's pixels with its offset.
fn run(
	walk: Walk,
	to_pixels: &mut [u8],
	reads: Reads<'_>,
	bytes: u32,
	pixel: &mut impl FnMut(u8, &mut [u8], u32),
) {
	match walk {
		Walk::Unscaled {
			mut from,
			mut to,
			rows,
			width,
			step,
			next,
			to_next,
		} => {
			for _ in 0..rows {
				// The map draws whole rows from separate sprites. Check
				// their bounds once, keeping the pixel walk for overlapping
				// surfaces, mirrored rows and reads past the sprite.
				if step == 1
					&& let Reads::Apart(pixels) = reads
					&& let Some(row) = pixels
						.get(from as usize..)
						.and_then(|p| p.get(..width as usize))
				{
					for &index in row {
						pixel(index, to_pixels, to);
						to += bytes;
					}
					from += width;
				} else {
					for _ in 0..width {
						let index = reads.index(to_pixels, from);
						pixel(index, to_pixels, to);
						from += step;
						to += bytes;
					}
				}
				from += next;
				to += to_next;
			}
		}
		Walk::Scaled {
			mut from,
			mut to,
			rows,
			to_next,
			next,
			next_carry,
			start_x,
			step_x,
			step_y,
			step_whole_x,
			backwards,
			mut fractions,
			count,
		} => {
			// The clip leaves at least one row.
			for _ in 0..rows {
				let mut counter = count | (step_x & 0xffff);
				let mut fx = start_x & 0xffff;
				loop {
					let index = reads.index(to_pixels, from);
					pixel(index, to_pixels, to);
					fx += counter & 0xffff;
					let carry = fx >> 16;
					fx &= 0xffff;
					from = if backwards {
						from - (step_whole_x + carry)
					} else {
						from + (step_whole_x + carry)
					};
					to += bytes;
					counter -= 0x10000;
					if (counter as i32) < 0 {
						break;
					}
				}
				to += to_next;
				let (stepped, carried) =
					((fractions & 0xffff_0000) | fx).overflowing_add(step_y << 16);
				fractions = stepped;
				from += if carried { next_carry } else { next };
			}
		}
	}
}

/// The walk of the sprite onto the surface, where the clip leaves any of
/// it, the surface unlocked after it.
fn walk(
	size: (i32, i32),
	from: Source<'_>,
	surface: &mut JglBuffer,
	x: i32,
	y: i32,
	scale: &Scale,
	ratios: Ratios,
	from_pitch: u32,
	to_pitch: u32,
	bytes: u32,
	mut pixel: impl FnMut(u8, &mut [u8], u32),
) {
	let Some(planned) = plan(
		size, surface, x, y, scale, ratios, from_pitch, to_pitch, bytes,
	) else {
		return;
	};
	lend(surface.dc, from, |to, reads| {
		run(planned, to, reads, bytes, &mut pixel)
	});
	surface.release_data(2);
}

/// Walk an 8-bit sprite (`size`, its width and height, and its pixels
/// `from`) onto a 16-bit surface, invoking `pixel` per clipped pixel with
/// the sprite's byte and the surface's pixels and the offset of its two
/// bytes.
pub fn walk_8_to_16(
	size: (i32, i32),
	from: Source<'_>,
	surface: &mut JglBuffer,
	x: i32,
	y: i32,
	scale: &Scale,
	ratios: Ratios,
	from_pitch: u32,
	to_pitch: u32,
	pixel: impl FnMut(u8, &mut [u8], u32),
) {
	walk(
		size, from, surface, x, y, scale, ratios, from_pitch, to_pitch, 2, pixel,
	);
}

/// Blend RGB555 pixels by `sixteenths`/16, matching jgl.dll's 15
/// translucent kernels (0x10015f90..0x100242cf).
pub fn blend_555(sixteenths: u32, from: u32, onto: u32) -> u16 {
	let channel = |shift: u32| {
		((sixteenths * ((from >> shift) & 0x1f) + (16 - sixteenths) * ((onto >> shift) & 0x1f))
			>> 4)
			<< shift
	};
	(channel(10) | channel(5) | channel(0)) as u16
}

/// Walk an 8-bit sprite onto an 8-bit surface (0x10036cc0).
pub fn walk_8_to_8(
	size: (i32, i32),
	from: Source<'_>,
	surface: &mut JglBuffer,
	x: i32,
	y: i32,
	scale: &Scale,
	ratios: Ratios,
	from_pitch: u32,
	to_pitch: u32,
	pixel: impl FnMut(u8, &mut [u8], u32),
) {
	walk(
		size, from, surface, x, y, scale, ratios, from_pitch, to_pitch, 1, pixel,
	);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn scales() {
		let s = Scale {
			x: -2,
			y: 2,
			unit: 2,
		};
		assert!(s.unscaled());
		let s = Scale {
			x: 3,
			y: 2,
			unit: 2,
		};
		assert!(!s.unscaled());
		assert_eq!(Ratios::new(&s), Ratios { x: 1.5, y: 1.0 });
		assert_eq!(ftol(2.9), 2);
		assert_eq!(ftol(-1.5), (-1i32) as u32);
	}

	#[test]
	fn blends() {
		// All of one, then half of each.
		assert_eq!(blend_555(16, 0x7fff, 0), 0x7fff);
		assert_eq!(blend_555(0, 0x7fff, 0x1234), 0x1234 & 0x7fff);
		assert_eq!(blend_555(8, 0x7c00, 0x001f), (15 << 10) | 15);
	}

	#[test]
	fn odd_table_bytes() {
		let table = [0x1122u16, 0x3344, 0x5566];
		assert_eq!(table_at_byte(&table, 2), Some(0x3344));
		assert_eq!(table_at_byte(&table, 3), Some(0x6633));
		assert_eq!(table_at_byte(&table, 5), None);
		assert_eq!(table_at_byte(&table, 6), None);
	}
}
