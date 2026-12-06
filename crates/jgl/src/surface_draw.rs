//! jgl.dll's surfaces' own code: the accessors of their vtable
//! (0x10068238) and their software drawing, the slots and the kernels of
//! each pixel size that the slots pick. The originals call the surface's
//! own slots through its vtable, as these do, and a slot that jumps to
//! another (`jmp [eax+slot]`) calls it.
//!
//! A colour is a 16-bit pixel or, where it is 0 or more, a palette index of
//! the surface's palette, or of the global holder's where the surface has
//! none (to_pixel): `global` is that holder
//! (`JglState::global_palette_holder`), resolved by the caller. The 16-bit
//! kernels write the low 16 bits of what they convert, and the 8-bit ones
//! the low byte of what they are given.
//!
//! Two kernels keep a row skip in a static of jgl's.data that nothing reads
//! after them: the 16-bit fill's at 0x10070d5c, which nothing reads at all,
//! and the 8-bit fill's at 0x10070d64, which only its own loop reads after
//! its own write. These keep them as locals, or drop the unread one. Slot
//! 0x84's exception registration, whose handler only unwinds, is left out.
//! The kernels write the pixels while the platform lends them; the locks
//! and the other slots they call keep the original's order among
//! themselves.

use crate::blit::{self, Reads, Source, lend, lend_one, load16, store16};
use crate::palette::{Global, PaletteHolder, PaletteRef, global_palette, rgb555};
use crate::rect::Rect;
use crate::sprite::{Sprite, SpritePixels};
use crate::state::JglState;
use crate::surface::{PixelAt, Surface, SurfaceFormat, SurfaceRef, live};

/// shade_16's: the rectangle outside the bounds
const no_pixels: u32 = 3;
/// the first pixel's address is null
const not_locked: u32 = 7;
const no_argument: u32 = 0x10;
/// neither 8 nor 16 bits, where a slot asks
const bad_bits: u32 = 0x17;

/// `colour`, where it is 0 or more, as the pixel of its low byte in the
/// surface's palette, or the global holder's where the surface has none, in
/// the surface's 16-bit format, RGB555 (SurfaceFormat), whose test the
/// originals make first is left out; with no palette it stays as it is.
fn to_pixel(jgl: &JglState, surface: SurfaceRef, colour: &mut i32, global: Global) {
	if *colour < 0 {
		return;
	}
	let palette = match jgl
		.surfaces
		.get(surface)
		.expect("a surface drawn on is live")
		.palette
	{
		Some(palette) => palette,
		None => {
			let Some(holder) = global else {
				return;
			};
			let Some(palette) = holder else {
				return;
			};
			palette
		}
	};
	*colour = i32::from(rgb555(jgl, palette)[(*colour as u32 & 0xff) as usize]);
}

/// `rep stos` of `n` elements of `size` bytes of `v` from `to` on, forwards
/// as the originals store them; returns where it ends.
fn store(pixels: &mut [u8], mut to: u32, v: u32, size: u32, n: u32) -> u32 {
	let bytes = v.to_le_bytes();
	for _ in 0..n {
		let at = to as usize;
		pixels[at..at + size as usize].copy_from_slice(&bytes[..size as usize]);
		to += size;
	}
	to
}

impl Surface {
	/// Slot 0x0c: the address of the pixel at (x, y), locking the pixels
	/// once more (slot 0x10), or none where x or y is past the bounds' width
	/// or height or there are no pixels. Neither is tested against 0, and a
	/// size other than 8, 16, 24 or 32 bits gives none with the lock taken.
	pub fn pixel(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		if x >= self.get_width() as i32 {
			return None;
		}
		if y >= self.get_height() as i32 {
			return None;
		}
		let pixels = self.lock_pixels()?;
		let at = (self.pitch as u32) * (y as u32) + (x as u32);
		let size = match self.pixel_format.bits {
			8 => 1,
			16 => 2,
			24 => 3,
			32 => 4,
			_ => return None,
		};
		Some(PixelAt(pixels.0 + size * at))
	}

	/// Slot 0x10: its pixels, which it holds as locked, counting the lock
	/// where there are some.
	pub fn lock_pixels(&mut self) -> Option<PixelAt> {
		let pixels = self.pixels;
		self.locked = pixels;
		if pixels.is_some() {
			self.locks += 1;
		}
		pixels
	}

	/// Slot 0x14, for 8-bit pixels: slot 0x0c's.
	pub fn pixel8(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		self.pixel(x, y)
	}

	/// Slot 0x18: slot 0x10's.
	pub fn bits8(&mut self) -> Option<PixelAt> {
		self.lock_pixels()
	}

	/// Slot 0xc4: the clip its bounds, through slot 0x34.
	pub fn reset_clip(&mut self) -> u32 {
		let bounds = self.bounds;
		self.set_clip(Some(&bounds))
	}

	/// Slot 0xc8's body: its clip copied out to `out`.
	pub fn do_get_clip(&self, out: &mut Rect) {
		*out = self.clip;
	}

	/// Slot 0xd0's body: its bounds copied out to `out`.
	pub fn do_get_bounds(&self, out: &mut Rect) {
		*out = self.bounds;
	}

	/// Slot 0xcc's body: its clip.
	pub fn do_clip(&self) -> &Rect {
		&self.clip
	}

	/// Slot 0xd4's body: its bounds.
	pub fn do_bounds(&self) -> &Rect {
		&self.bounds
	}

	pub fn do_width(&self) -> i32 {
		self.bounds.right - self.bounds.left
	}

	pub fn do_height(&self) -> i32 {
		self.bounds.bottom - self.bounds.top
	}

	pub fn do_pitch(&self) -> i32 {
		self.pitch
	}

	pub fn do_format(&self) -> &SurfaceFormat {
		&self.pixel_format
	}

	pub fn do_palette(&self) -> Option<PaletteRef> {
		self.palette
	}

	/// Slot 0x24's body: `count` locks undone, and at none or fewer, the
	/// count and the locked pixels cleared. The count, as it went.
	pub fn do_unlock(&mut self, count: i32) -> i32 {
		let left = self.locks - count;
		self.locks = left;
		if left <= 0 {
			self.locked = None;
			self.locks = 0;
		}
		left
	}

	/// Slot 0xc0: the colour that clears it.
	pub fn get_clear_colour(&self) -> u32 {
		self.clear_colour
	}

	/// Slot 0x44: `rect`, or where it is none the whole surface, filled with
	/// `colour`, by the pixel size; anything else is left.
	pub fn fill(
		jgl: &mut JglState,
		surface: SurfaceRef,
		rect: Option<&Rect>,
		colour: i32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		fill(jgl, surface, rect.copied(), colour, global_palette(global))
	}

	/// Slot 0x64: a line from (x0, y0) to (x1, y1), both ends drawn, by the
	/// pixel size. The exe passes a sixth argument, 1, which nothing reads.
	pub fn line(
		jgl: &mut JglState,
		surface: SurfaceRef,
		x0: i32,
		y0: i32,
		x1: i32,
		y1: i32,
		colour: i32,
		_unused: u32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		match live(jgl, surface).format().bits {
			8 => line_8(jgl, surface, x0, y0, x1, y1, colour),
			16 => line_16(jgl, surface, x0, y0, x1, y1, colour, global),
			_ => {}
		}
		0
	}

	/// Slot 0x48: the 16-bit pixels of `rect`, or of the bounds where it is
	/// none, mixed with `colour`: `percent` of 100 of each pixel's channels
	/// (0 to 100), the rest the colour's.
	pub fn tint(
		jgl: &mut JglState,
		surface: SurfaceRef,
		rect: Option<&Rect>,
		colour: i32,
		percent: i32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		if live(jgl, surface).format().bits != 16 {
			return bad_bits;
		}
		tint_16(
			jgl,
			surface,
			rect.copied(),
			colour,
			percent,
			global_palette(global),
		)
	}

	/// Slot 0x54: the 16-bit pixels of `rect` within the bounds through
	/// `table`, at `level` of 100 (of 15 levels, the table's 32768 pixels
	/// each, the last the pixels as they are); a pixel of RGB555's magenta
	/// takes the pixel of `from` at the same place instead. Both surfaces'
	/// first pixels' locks (slot 0x1c) are never undone, as the original
	/// leaves them.
	pub fn shade(
		jgl: &mut JglState,
		surface: SurfaceRef,
		rect: Option<&Rect>,
		from: Option<SurfaceRef>,
		level: i32,
		table: &[u16],
	) -> u32 {
		if live(jgl, surface).format().bits != 16 {
			return bad_bits;
		}
		let from = from.expect("a shade's other surface is given");
		if live(jgl, from).format().bits != 16 {
			return bad_bits;
		}
		shade_16(
			jgl,
			surface,
			*rect.expect("a shade's rectangle is given"),
			from,
			level,
			table,
		)
	}

	/// Slot 0x58: the pixels of `rect` within the clip that are `from` made
	/// `to`, by the pixel size (their low byte for 8 bits, their low 16 bits
	/// for 16).
	pub fn replace_colour(
		jgl: &mut JglState,
		surface: SurfaceRef,
		rect: Option<&Rect>,
		from: u32,
		to: u32,
	) -> u32 {
		let Some(rect) = rect else {
			return no_argument;
		};
		let s = live(jgl, surface);
		let bits = s.format().bits;
		let (x, y) = (rect.left, rect.top);
		let (w, h) = (rect.right - x, rect.bottom - y);
		match bits {
			16 => replace_16(s, x, y, w, h, from, to),
			8 => replace_8(s, x, y, w, h, from, to),
			_ => bad_bits,
		}
	}

	/// Slot 0x5c: the 8-bit pixels of `rect` within the clip through
	/// `table`, of 256 bytes; a surface of another size is left.
	pub fn remap(&mut self, rect: Option<&Rect>, table: Option<&[u8; 256]>) -> u32 {
		if self.format().bits != 8 {
			return 0;
		}
		let rect = rect.expect("a remap's rectangle is given");
		remap_8(self, rect.left, rect.top, rect.right, rect.bottom, table)
	}

	/// Slot 0x84: the surface drawn onto `onto` with its top left corner at
	/// (x, y), but where it has its clear colour (sprite slot 0x44's draw):
	/// a sprite on the stack, where the original's frame has it, that has
	/// the surface's pixels, locked, its size and pitch, its palette and its
	/// clear colour as the key, drawn with the surface's palette (slot 0xe8);
	/// then the sprite gives the pixels back (they are not its own to free)
	/// and is destroyed. Its base enters jgl's list of objects and leaves it
	/// as any sprite's does.
	pub fn draw(
		jgl: &mut JglState,
		surface: SurfaceRef,
		onto: Option<SurfaceRef>,
		x: i32,
		y: i32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let sprite = jgl.sprites.insert(Sprite::default());
		Sprite::construct(jgl, sprite, None);
		let s = live(jgl, surface);
		let bits = s.pixel_format.bits;
		let pixels = s.lock_pixels().map(|_| SpritePixels::Surface(surface));
		let (pitch, width, height) = (s.pitch, s.get_width() as i32, s.get_height() as i32);
		let (own, key) = (s.palette, s.clear_colour as i32);
		let palette = s.get_palette();
		{
			let t = jgl
				.sprites
				.get_mut(sprite)
				.expect("the surface's sprite is live");
			t.bits = bits;
			t.pixels = pixels;
			t.flags = 0;
			t.pitch = pitch;
			t.width = width;
			t.height = height;
			t.palette = own;
			t.key = key;
		}
		let result = Sprite::do_draw(jgl, sprite, onto, x, y, palette, global);
		live(jgl, surface).unlock(1);
		jgl.sprites
			.get_mut(sprite)
			.expect("the surface's sprite is live")
			.pixels = None;
		Sprite::destruct(jgl, sprite, None);
		jgl.sprites.remove(sprite);
		result
	}
}

fn fill(
	jgl: &mut JglState,
	surface: SurfaceRef,
	rect: Option<Rect>,
	colour: i32,
	global: Global,
) -> u32 {
	match live(jgl, surface).format().bits {
		8 => {
			fill_8(jgl, surface, rect, colour, global);
		}
		16 => {
			fill_16(jgl, surface, rect, colour, global);
		}
		_ => {}
	}
	0
}

/// The 16-bit fill of `rect` within the clip, or of the whole surface where
/// it is none.
pub fn fill_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	rect: Option<Rect>,
	mut colour: i32,
	global: Global,
) -> u32 {
	let Some(rect) = rect else {
		fill_all_16(jgl, surface, colour, global);
		return 0;
	};
	to_pixel(jgl, surface, &mut colour, global);
	let s = live(jgl, surface);
	// The rectangle, clipped, where the original's frame has it, for
	// IntersectRect.
	let pixel = colour as u32 & 0xffff;
	let r = rect.intersect(*s.clip_rect());
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut to)) = s.pixel16(r.left, r.top) else {
		return 0;
	};
	let width = r.right - r.left;
	let rows = (r.bottom as u32) - (r.top as u32);
	let pitch = s.get_pitch();
	lend_one(s.dc, |pixels| {
		for _ in 0..rows {
			fill_row_16(pixels, to, pixel, width);
			to += 2 * pitch;
		}
	});
	s.unlock(1);
	0
}

/// The whole 16-bit surface filled: where the clip is the bounds, its rows'
/// pixels as one run of the bounds' right times bottom; otherwise the clip
/// through slot 0x44, with the colour converted already, which slot 0x44
/// converts again where it is still 0 or more.
pub fn fill_all_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	mut colour: i32,
	global: Global,
) -> u32 {
	to_pixel(jgl, surface, &mut colour, global);
	let s = live(jgl, surface);
	let clip = *s.clip_rect();
	if clip != *s.bounds_rect() {
		return fill(jgl, surface, Some(clip), colour, global);
	}
	let PixelAt(to) = s.bits16().expect("a filled surface has pixels");
	let bottom = s.bounds_rect().bottom as u32;
	let right = s.bounds_rect().right as u32;
	lend_one(s.dc, |pixels| {
		fill_row_16(pixels, to, colour as u32, (right * bottom) as i32)
	});
	s.unlock(1)
}

/// `count` 16-bit pixels of the low 16 bits of `colour` from `to` on: one
/// where the count is odd, then the rest in pairs. What the original leaves
/// in eax: the pair, or with no pairs to store, half the count.
pub fn fill_row_16(pixels: &mut [u8], to: u32, colour: u32, count: i32) -> u32 {
	let pair = (colour & 0xffff) << 16 | (colour & 0xffff);
	let mut at = to;
	if count & 1 != 0 {
		store16(pixels, at, colour as u16);
		at += 2;
	}
	let pairs = count / 2;
	if pairs <= 0 {
		return pairs as u32;
	}
	store(pixels, at, pair, 4, pairs as u32);
	pair
}

/// The 8-bit fill of `rect` within the clip, or of the whole surface where
/// it is none, with the low byte of `colour`.
pub fn fill_8(
	jgl: &mut JglState,
	surface: SurfaceRef,
	rect: Option<Rect>,
	colour: i32,
	global: Global,
) -> u32 {
	let Some(rect) = rect else {
		fill_all_8(jgl, surface, colour, global);
		return 0;
	};
	let s = live(jgl, surface);
	let r = rect.intersect(*s.clip_rect());
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut to)) = s.pixel8(r.left, r.top) else {
		return 0;
	};
	let rows = (r.bottom as u32) - (r.top as u32);
	let width = (r.right as u32) - (r.left as u32);
	let skip = s.get_pitch() - width;
	let quad = (colour as u32 & 0xff) * 0x0101_0101;
	// The intersection is not empty, so neither count is 0.
	lend_one(s.dc, |pixels| {
		for _ in 0..rows {
			to = store(pixels, to, quad, 4, width >> 2);
			to = store(pixels, to, quad, 1, width & 3);
			to += skip;
		}
	});
	s.unlock(1);
	0
}

/// The whole 8-bit surface filled: where the clip is the bounds, the
/// bounds' bottom times its right rounded up to dwords, from the pixels
/// on; otherwise the clip through slot 0x44.
pub fn fill_all_8(jgl: &mut JglState, surface: SurfaceRef, colour: i32, global: Global) -> u32 {
	let s = live(jgl, surface);
	let clip = *s.clip_rect();
	if clip != *s.bounds_rect() {
		return fill(jgl, surface, Some(clip), colour, global);
	}
	let PixelAt(to) = s.bits8().expect("a filled surface has pixels");
	let bottom = s.bounds_rect().bottom as u32;
	let right = s.bounds_rect().right as u32;
	let quads = ((right >> 2) + u32::from(right & 3 != 0)) * bottom;
	lend_one(s.dc, |pixels| {
		store(pixels, to, (colour as u32 & 0xff) * 0x0101_0101, 4, quads)
	});
	s.unlock(1)
}

/// The line of 8 or 16 bits (the originals 0x10005190 and 0x10002810, the
/// same code but for the pixel's size): Bresenham's from the left end,
/// starting where the line enters the clip, of `pixel` (its low byte for
/// 8 bits), the first one's address through slot 0x18 or 0x20, whose lock
/// is never undone, as the originals leave it.
fn bresenham(
	s: &mut Surface,
	mut x0: i32,
	mut y0: i32,
	mut x1: i32,
	mut y1: i32,
	pixel: u16,
	size: u32,
) {
	let put = |pixels: &mut [u8], at: u32| {
		if size == 1 {
			pixels[at as usize] = pixel as u8;
		} else {
			store16(pixels, at, pixel);
		}
	};
	if x1 < x0 {
		std::mem::swap(&mut x0, &mut x1);
		std::mem::swap(&mut y0, &mut y1);
	}
	if s.lock_pixels().is_none() {
		return;
	}
	// The clip, copied out to the original's local.
	let mut clip = Rect::default();
	s.get_clip(&mut clip);
	let (left, top, right, bottom) = (clip.left, clip.top, clip.right, clip.bottom);
	let pitch = s.get_pitch();
	let dx = x1 - x0;
	let dy = y1 - y0;
	let (mut x, mut y) = (x0, y0);
	// The first pixel's address, by the pitch and then slot 0x18 or 0x20.
	let first = |s: &mut Surface, x: i32, y: i32| {
		let row = s.get_pitch();
		let pixels = if size == 1 { s.bits8() } else { s.bits16() };
		pixels.expect("a locked surface has pixels").0 + size * (row * (y as u32) + (x as u32))
	};
	let dc = s.dc;
	if y0 < y1 {
		if x0 > right || y0 > bottom || x1 < left || y1 < top {
			s.unlock(1);
			return;
		}
		if dx >= dy {
			let step = dy + dy;
			let diagonal = dy - dx + dy - dx;
			let mut error = dy + dy - dx;
			while x < left || y < top {
				if error > 0 {
					error += diagonal;
					y += 1;
				} else {
					error += step;
				}
				x += 1;
			}
			if x >= right || y >= bottom {
				s.unlock(1);
				return;
			}
			let mut to = first(s, x, y);
			lend_one(dc, |pixels| {
				put(pixels, to);
				if x1 >= right {
					x1 = right - 1;
				}
				if x >= x1 {
					return;
				}
				loop {
					if error > 0 {
						y += 1;
						if y >= bottom {
							return;
						}
						error += diagonal;
						to += size * pitch;
					} else {
						error += step;
					}
					to += size;
					x += 1;
					put(pixels, to);
					if x >= x1 {
						return;
					}
				}
			});
			s.unlock(1);
			return;
		}
		let step = dx + dx;
		let diagonal = dx - dy + dx - dy;
		let mut error = dx + dx - dy;
		while x < left || y < top {
			if error > 0 {
				error += diagonal;
				x += 1;
			} else {
				error += step;
			}
			y += 1;
		}
		if x >= right || y >= bottom {
			s.unlock(1);
			return;
		}
		let mut to = first(s, x, y);
		lend_one(dc, |pixels| {
			put(pixels, to);
			if y1 >= bottom {
				y1 = bottom - 1;
			}
			if y >= y1 {
				return;
			}
			loop {
				if error > 0 {
					x += 1;
					if x >= right {
						return;
					}
					error += diagonal;
					to += size;
				} else {
					error += step;
				}
				y += 1;
				to += size * pitch;
				put(pixels, to);
				if y >= y1 {
					return;
				}
			}
		});
		s.unlock(1);
		return;
	}
	// Going up.
	if x0 > right || y0 < top || x1 < left || y1 > bottom {
		s.unlock(1);
		return;
	}
	let rise = civ3_base::x86::wrapping_abs(dy);
	if dx >= rise {
		let step = rise + rise;
		let diagonal = rise - dx + rise - dx;
		let mut error = rise + rise - dx;
		while x < left || y >= bottom {
			if error > 0 {
				error += diagonal;
				y -= 1;
			} else {
				error += step;
			}
			x += 1;
		}
		if x >= right || y < top {
			s.unlock(1);
			return;
		}
		let mut to = first(s, x, y);
		lend_one(dc, |pixels| {
			put(pixels, to);
			if x1 >= right {
				x1 = right - 1;
			}
			if x >= x1 {
				return;
			}
			loop {
				if error > 0 {
					y -= 1;
					if y < top {
						return;
					}
					error += diagonal;
					to -= size * pitch;
				} else {
					error += step;
				}
				to += size;
				x += 1;
				put(pixels, to);
				if x >= x1 {
					return;
				}
			}
		});
		s.unlock(1);
		return;
	}
	let step = dx + dx;
	let diagonal = dx - rise + dx - rise;
	let mut error = dx + dx - rise;
	while x < left || y >= bottom {
		if error > 0 {
			error += diagonal;
			x += 1;
		} else {
			error += step;
		}
		y -= 1;
	}
	if x >= right || y < top {
		s.unlock(1);
		return;
	}
	let mut to = first(s, x, y);
	lend_one(dc, |pixels| {
		put(pixels, to);
		if y1 < top {
			y1 = top;
		}
		if y <= y1 {
			return;
		}
		loop {
			if error > 0 {
				x += 1;
				if x >= right {
					return;
				}
				error += diagonal;
				to += size;
			} else {
				error += step;
			}
			y -= 1;
			to -= size * pitch;
			put(pixels, to);
			if y <= y1 {
				return;
			}
		}
	});
	s.unlock(1);
}

/// The 16-bit line: a vertical or horizontal one by its own kernel, else
/// Bresenham's.
pub fn line_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	x0: i32,
	y0: i32,
	x1: i32,
	y1: i32,
	mut colour: i32,
	global: Global,
) {
	if x0 == x1 {
		return vline_16(jgl, surface, x0, y0, y1, colour, global);
	}
	if y0 == y1 {
		return hline_16(jgl, surface, x0, x1, y0, colour, global);
	}
	to_pixel(jgl, surface, &mut colour, global);
	bresenham(live(jgl, surface), x0, y0, x1, y1, colour as u16, 2);
}

/// The 8-bit line, as the 16-bit one of the colour's low byte, an index.
pub fn line_8(
	jgl: &mut JglState,
	surface: SurfaceRef,
	x0: i32,
	y0: i32,
	x1: i32,
	y1: i32,
	colour: i32,
) {
	let s = live(jgl, surface);
	if x0 == x1 {
		return vline_8(s, x0, y0, y1, colour);
	}
	if y0 == y1 {
		return hline_8(s, x0, x1, y0, colour);
	}
	bresenham(s, x0, y0, x1, y1, u16::from(colour as u8), 1);
}

/// A horizontal 16-bit line from x0 to x1 on row y, both ends drawn, within
/// the clip, which it asks for at each test. None where x0 is x1. What the
/// original leaves in eax, which nothing reads, is left out here and in the
/// other lines.
pub fn hline_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	mut x0: i32,
	mut x1: i32,
	y: i32,
	mut colour: i32,
	global: Global,
) {
	{
		let s = live(jgl, surface);
		if y < s.clip_rect().top || y >= s.clip_rect().bottom || x0 == x1 {
			return;
		}
	}
	to_pixel(jgl, surface, &mut colour, global);
	let s = live(jgl, surface);
	let pixel = colour as u32 & 0xffff;
	if x0 > x1 {
		std::mem::swap(&mut x0, &mut x1);
	}
	if x0 >= s.clip_rect().right || x1 < s.clip_rect().left {
		return;
	}
	if x0 < s.clip_rect().left {
		x0 = s.clip_rect().left;
	}
	if x1 >= s.clip_rect().right {
		x1 = s.clip_rect().right - 1;
	}
	let Some(PixelAt(to)) = s.pixel16(x0, y) else {
		return;
	};
	let n = x1 - x0 + 1;
	if n > 0 {
		lend_one(s.dc, |pixels| {
			let to = store(pixels, to, pixel << 16 | pixel, 4, n as u32 >> 1);
			store(pixels, to, pixel, 2, n as u32 & 1);
		});
	}
	s.unlock(1);
}

/// A vertical 16-bit line from y0 to y1 in column x, both ends drawn,
/// within the clip, as hline_16. None where y0 is y1.
pub fn vline_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	x: i32,
	mut y0: i32,
	mut y1: i32,
	mut colour: i32,
	global: Global,
) {
	{
		let s = live(jgl, surface);
		if x < s.clip_rect().left || x >= s.clip_rect().right || y0 == y1 {
			return;
		}
	}
	to_pixel(jgl, surface, &mut colour, global);
	let s = live(jgl, surface);
	let pixel = colour as u16;
	if y0 > y1 {
		std::mem::swap(&mut y0, &mut y1);
	}
	if y0 >= s.clip_rect().bottom || y1 < s.clip_rect().top {
		return;
	}
	if y0 < s.clip_rect().top {
		y0 = s.clip_rect().top;
	}
	if y1 >= s.clip_rect().bottom {
		y1 = s.clip_rect().bottom - 1;
	}
	let Some(PixelAt(mut to)) = s.pixel16(x, y0) else {
		return;
	};
	let step = 2 * s.get_pitch();
	// The original's `loop`, which runs at least once.
	let mut n = (y1 as u32) - (y0 as u32) + 1;
	lend_one(s.dc, |pixels| {
		loop {
			store16(pixels, to, pixel);
			to += step;
			n -= 1;
			if n == 0 {
				break;
			}
		}
	});
	s.unlock(1);
}

/// A horizontal 8-bit line, as hline_16 of the colour's low byte, an index,
/// and its first pixel's address through slot 0x14.
pub fn hline_8(s: &mut Surface, mut x0: i32, mut x1: i32, y: i32, colour: i32) {
	if y < s.clip_rect().top || y >= s.clip_rect().bottom || x0 == x1 {
		return;
	}
	if x0 > x1 {
		std::mem::swap(&mut x0, &mut x1);
	}
	if x0 >= s.clip_rect().right || x1 < s.clip_rect().left {
		return;
	}
	if x0 < s.clip_rect().left {
		x0 = s.clip_rect().left;
	}
	if x1 >= s.clip_rect().right {
		x1 = s.clip_rect().right - 1;
	}
	let Some(PixelAt(to)) = s.pixel8(x0, y) else {
		return;
	};
	let pixel = colour as u32 & 0xff;
	let n = x1 - x0 + 1;
	if n > 0 {
		lend_one(s.dc, |pixels| {
			let to = store(pixels, to, pixel * 0x0101_0101, 4, n as u32 >> 2);
			store(pixels, to, pixel, 1, n as u32 & 3);
		});
	}
	s.unlock(1);
}

/// A vertical 8-bit line, as vline_16 of the colour's low byte, its first
/// pixel's address through slot 0x14.
pub fn vline_8(s: &mut Surface, x: i32, mut y0: i32, mut y1: i32, colour: i32) {
	if x < s.clip_rect().left || x >= s.clip_rect().right || y0 == y1 {
		return;
	}
	if y0 > y1 {
		std::mem::swap(&mut y0, &mut y1);
	}
	if y0 >= s.clip_rect().bottom || y1 < s.clip_rect().top {
		return;
	}
	if y0 < s.clip_rect().top {
		y0 = s.clip_rect().top;
	}
	if y1 >= s.clip_rect().bottom {
		y1 = s.clip_rect().bottom - 1;
	}
	let Some(PixelAt(mut to)) = s.pixel8(x, y0) else {
		return;
	};
	let step = s.get_pitch();
	let pixel = colour as u8;
	// The original's `loop`, which runs at least once.
	let mut n = (y1 as u32) - (y0 as u32) + 1;
	lend_one(s.dc, |pixels| {
		loop {
			pixels[to as usize] = pixel;
			to += step;
			n -= 1;
			if n == 0 {
				break;
			}
		}
	});
	s.unlock(1);
}

/// The tint's blend of a colour into 16-bit pixels (slot 0x48): each channel
/// at the top of a byte.
struct Tint {
	/// The pixels' share in 256ths of `percent` of 100 (0 to 100), and the
	/// colour's.
	keep: i32,
	mix: i32,
	/// The colour's channels, and for a row their share in it.
	red: i32,
	green: i32,
	blue: i32,
	mixed_red: i32,
	mixed_green: i32,
	mixed_blue: i32,
}

impl Tint {
	fn new(colour: u32, percent: i32) -> Self {
		let keep = (percent.clamp(0, 100) << 8) / 100;
		Self {
			keep,
			mix: 0x100 - keep,
			red: Self::red_of(colour) as i32,
			green: Self::green_of(colour) as i32,
			blue: Self::blue_of(colour) as i32,
			mixed_red: 0,
			mixed_green: 0,
			mixed_blue: 0,
		}
	}

	// The originals ask graphsy's IsRGB565 (slot 0xb4) before each channel
	// and pixel; it answers 0 (SurfaceFormat), so these are RGB555's.
	fn red_of(p: u32) -> u32 {
		(p >> 7) & 0xf8
	}
	fn green_of(p: u32) -> u32 {
		(p >> 2) & 0xf8
	}
	fn blue_of(p: u32) -> u32 {
		(p << 3) & 0xff
	}

	/// At the start of each row that has pixels to blend.
	fn row(&mut self) {
		self.mixed_red = (self.red * self.mix) >> 8;
		self.mixed_green = (self.green * self.mix) >> 8;
		self.mixed_blue = (self.blue * self.mix) >> 8;
	}

	fn blend(&self, pixels: &mut [u8], at: u32) {
		let pr = Self::red_of(u32::from(load16(pixels, at)));
		let pg = Self::green_of(u32::from(load16(pixels, at)));
		let r = ((((pr as i32) * self.keep) >> 8) + self.mixed_red) as u32 & 0xff;
		let g = ((((pg as i32) * self.keep) >> 8) + self.mixed_green) as u32 & 0xff;
		let b = ((((Self::blue_of(u32::from(pixels[at as usize])) as i32) * self.keep) >> 8)
			+ self.mixed_blue) as u32
			& 0xff;
		let out = (((r >> 3) | 0xffe0_0000) << 5 | g >> 3) << 5 | b >> 3;
		store16(pixels, at, out as u16);
	}
}

/// Slot 0x48's 16-bit kernel.
pub fn tint_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	rect: Option<Rect>,
	mut colour: i32,
	percent: i32,
	global: Global,
) -> u32 {
	to_pixel(jgl, surface, &mut colour, global);
	let s = live(jgl, surface);
	// The rectangle: `rect`, or the bounds where it is none, clipped, in
	// the local where the original's frame has it; the address of its first
	// pixel, or none.
	let rect = rect.unwrap_or(*s.bounds_rect());
	let r = rect.intersect(*s.clip_rect());
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut to)) = s.pixel16(r.left, r.top) else {
		return 0;
	};
	let rows = (r.bottom as u32) - (r.top as u32);
	let width = r.right - r.left;
	let pitch = s.get_pitch();
	let mut tint = Tint::new(colour as u32 & 0xffff, percent);
	lend_one(s.dc, |pixels| {
		for _ in 0..rows {
			if width > 0 {
				tint.row();
				for _ in 0..width {
					tint.blend(pixels, to);
					to += 2;
				}
			}
			to += 2 * (pitch - width as u32);
		}
	});
	s.unlock(1);
	0
}

/// Slot 0x54's 16-bit kernel.
pub fn shade_16(
	jgl: &mut JglState,
	surface: SurfaceRef,
	rect: Rect,
	from: SurfaceRef,
	level: i32,
	table: &[u16],
) -> u32 {
	let scaled = (f64::from(level) * f64::from(0.01f32)) * f64::from(15.0f32);
	let base = (15u32 - blit::ftol(scaled)) << 15;
	let s = live(jgl, surface);
	let r = rect.intersect(*s.bounds_rect());
	if r.empty() {
		return no_pixels;
	}
	let PixelAt(mut to) = s
		.pixel16(r.left, r.top)
		.expect("a shaded surface has pixels");
	let width = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	// Both surfaces' rows skip what this one's pitch leaves.
	let skip = 2 * (s.get_pitch() - width);
	let dc = s.dc;
	// `from`'s first pixel, which is none where the rectangle is past its
	// size: the original walks a null pointer then, and reads through it
	// only at a pixel of magenta. Its pixels are walked with this surface's
	// pitch, and where the original reads past them, or through that null
	// pointer, a magenta pixel keeps its own; and where the level's entry
	// is past the table, the pixel stays as it is.
	let other = live(jgl, from);
	let at = other.pixel16(r.left, r.top);
	let from_dc = other.dc;
	let mut shade = |pixels: &mut [u8], reads: Option<Reads<'_>>| {
		let mut at = at.map_or(0, |at| at.0);
		// The original counts in 16 bits, from the low halves.
		let mut row = rows as u16;
		loop {
			let mut k = width as u16;
			loop {
				let own = load16(pixels, to);
				let pixel = if own == 0x7c1f {
					reads
						.and_then(|reads| reads.word(pixels, at))
						.unwrap_or(own)
				} else {
					own
				};
				if let Some(&shade) = table.get((base | u32::from(pixel)) as usize) {
					store16(pixels, to, shade);
				}
				at += 2;
				to += 2;
				k -= 1;
				if k == 0 {
					break;
				}
			}
			at += skip;
			to += skip;
			row -= 1;
			if row == 0 {
				break;
			}
		}
	};
	if at.is_some() {
		lend(dc, Source::Surface(from_dc), |pixels, reads| {
			shade(pixels, Some(reads))
		});
	} else {
		lend_one(dc, |pixels| shade(pixels, None));
	}
	0
}

pub fn replace_16(
	s: &mut Surface,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
	from: u32,
	to: u32,
) -> u32 {
	let r = Rect {
		left: x,
		top: y,
		right: x + width,
		bottom: y + height,
	};
	let r = s.clip_rect().intersect(r);
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut at)) = s.pixel16(r.left, r.top) else {
		return not_locked;
	};
	let w = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = 2 * ((s.pitch as u32) - w);
	let (was, now) = (from as u16, to as u16);
	lend_one(s.dc, |pixels| {
		let mut row = rows;
		loop {
			let mut k = w;
			loop {
				if load16(pixels, at) == was {
					store16(pixels, at, now);
				}
				at += 2;
				k -= 1;
				if k == 0 {
					break;
				}
			}
			at += skip;
			row -= 1;
			if row == 0 {
				break;
			}
		}
	});
	s.unlock(1);
	0
}

pub fn replace_8(
	s: &mut Surface,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
	from: u32,
	to: u32,
) -> u32 {
	let r = Rect {
		left: x,
		top: y,
		right: x + width,
		bottom: y + height,
	};
	let r = s.clip_rect().intersect(r);
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut at)) = s.pixel8(r.left, r.top) else {
		return not_locked;
	};
	let w = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = (s.pitch as u32) - w;
	let (was, now) = (from as u8, to as u8);
	lend_one(s.dc, |pixels| {
		let mut row = rows;
		loop {
			let mut k = w;
			loop {
				if pixels[at as usize] == was {
					pixels[at as usize] = now;
				}
				at += 1;
				k -= 1;
				if k == 0 {
					break;
				}
			}
			at += skip;
			row -= 1;
			if row == 0 {
				break;
			}
		}
	});
	s.unlock(1);
	0
}

pub fn remap_8(
	s: &mut Surface,
	left: i32,
	top: i32,
	right: i32,
	bottom: i32,
	table: Option<&[u8; 256]>,
) -> u32 {
	let Some(table) = table else {
		return no_argument;
	};
	let r = Rect {
		left,
		top,
		right,
		bottom,
	}
	.intersect(*s.clip_rect());
	if r.empty() {
		return 0;
	}
	let width = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = s.get_pitch() - width;
	let Some(PixelAt(mut at)) = s.pixel(r.left, r.top) else {
		return not_locked;
	};
	lend_one(s.dc, |pixels| {
		let mut row = rows;
		loop {
			let mut k = width;
			loop {
				let index = pixels[at as usize];
				pixels[at as usize] = table[usize::from(index)];
				at += 1;
				k -= 1;
				if k == 0 {
					break;
				}
			}
			at += skip;
			row -= 1;
			if row == 0 {
				break;
			}
		}
	});
	s.unlock(1);
	0
}
