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
use crate::palette::{Global, JglPaletteRef, PaletteHolder, global_palette, rgb555};
use crate::rect::Rect;
use crate::sprite::{JglSprite, SpritePixels};
use crate::state::JglState;
use crate::surface::{BufferFormat, JglBuffer, JglBufferRef, PixelAt, live};

/// shade_16's: the rectangle outside the bounds
const NO_PIXELS: u32 = 3;
/// the first pixel's address is null
const NOT_LOCKED: u32 = 7;
const NO_ARGUMENT: u32 = 0x10;
/// neither 8 nor 16 bits, where a slot asks
const BAD_BITS: u32 = 0x17;

/// `colour`, where it is 0 or more, as the pixel of its low byte in the
/// surface's palette, or the global holder's where the surface has none, in
/// the surface's 16-bit format, RGB555 (BufferFormat), whose test the
/// originals make first is left out; with no palette it stays as it is.
fn to_pixel(jgl: &JglState, surface: JglBufferRef, colour: i32, global: Global) -> i32 {
	if colour < 0 {
		return colour;
	}
	let own = jgl
		.surfaces
		.get(surface)
		.expect("a surface drawn on is live")
		.palette;
	let Some(palette) = own.or(global.flatten()) else {
		return colour;
	};
	i32::from(rgb555(jgl, palette)[(colour & 0xff) as usize])
}

/// `rep stos` of `n` elements of `size` bytes of `v` from `to` on, forwards
/// as the originals store them; returns where it ends.
#[inline]
fn store(pixels: &mut [u8], to: u32, v: u32, size: u32, n: u32) -> u32 {
	if n == 0 {
		return to;
	}
	let end = to + n * size;
	let bytes = v.to_le_bytes();
	let value = &bytes[..size as usize];
	for word in pixels[to as usize..end as usize].chunks_exact_mut(size as usize) {
		word.copy_from_slice(value);
	}
	end
}

impl JglBuffer {
	/// Slot 0x0c: the address of the pixel at (x, y), locking the pixels
	/// once more (slot 0x10), or none where x or y is past the bounds' width
	/// or height or there are no pixels. Neither is tested against 0, and a
	/// size other than 8, 16, 24 or 32 bits gives none with the lock taken.
	pub fn get_data_at(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		if x >= self.width() as i32 || y >= self.height() as i32 {
			return None;
		}
		let pixels = self.get_data()?;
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
	pub fn get_data(&mut self) -> Option<PixelAt> {
		let pixels = self.pixels;
		self.locked = pixels;
		if pixels.is_some() {
			self.locks += 1;
		}
		pixels
	}

	/// Slot 0x14, for 8-bit pixels: slot 0x0c's.
	pub fn get_data_8_at(&mut self, x: i32, y: i32) -> Option<PixelAt> {
		self.get_data_at(x, y)
	}

	/// Slot 0x18: slot 0x10's.
	pub fn get_data_8(&mut self) -> Option<PixelAt> {
		self.get_data()
	}

	/// Slot 0xc4: the clip its bounds, through slot 0x34.
	pub fn reset_clip(&mut self) -> u32 {
		let bounds = self.bounds;
		self.set_clip(Some(&bounds))
	}

	/// Its clip (slots 0xc8 and 0xcc).
	pub fn clip_rect(&self) -> &Rect {
		&self.clip
	}

	/// Its bounds (slots 0xd0 and 0xd4).
	pub fn bounds_rect(&self) -> &Rect {
		&self.bounds
	}

	pub fn width(&self) -> u32 {
		(self.bounds.right - self.bounds.left) as u32
	}

	pub fn height(&self) -> u32 {
		(self.bounds.bottom - self.bounds.top) as u32
	}

	pub fn pitch(&self) -> u32 {
		self.pitch as u32
	}

	pub fn format(&self) -> &BufferFormat {
		&self.pixel_format
	}

	pub fn palette(&self) -> Option<JglPaletteRef> {
		self.palette
	}

	/// Slot 0x24's body: `count` locks undone, and at none or fewer, the
	/// count and the locked pixels cleared. The count, as it went.
	pub fn do_release_data(&mut self, count: i32) -> i32 {
		let left = self.locks - count;
		self.locks = left;
		if left <= 0 {
			self.locked = None;
			self.locks = 0;
		}
		left
	}

	/// Slot 0xc0: the colour that clears it.
	pub fn clear_colour(&self) -> u32 {
		self.clear_colour
	}

	/// Slot 0x44: `rect`, or where it is none the whole surface, filled with
	/// `colour`, by the pixel size; anything else is left.
	pub fn fill(
		jgl: &mut JglState,
		surface: JglBufferRef,
		rect: Option<&Rect>,
		colour: i32,
		global: Option<&mut dyn PaletteHolder>,
	) {
		fill(jgl, surface, rect.copied(), colour, global_palette(global));
	}

	/// Slot 0x64: a line from (x0, y0) to (x1, y1), both ends drawn, by the
	/// pixel size. The exe passes a sixth argument, 1, which nothing reads.
	pub fn line(
		jgl: &mut JglState,
		surface: JglBufferRef,
		x0: i32,
		y0: i32,
		x1: i32,
		y1: i32,
		colour: i32,
		global: Option<&mut dyn PaletteHolder>,
	) {
		let global = global_palette(global);
		match live(jgl, surface).format().bits {
			8 => line_8(jgl, surface, x0, y0, x1, y1, colour),
			16 => line_16(jgl, surface, x0, y0, x1, y1, colour, global),
			_ => {}
		}
	}

	/// Slot 0x48: the 16-bit pixels of `rect`, or of the bounds where it is
	/// none, mixed with `colour`: `percent` of 100 of each pixel's channels
	/// (0 to 100), the rest the colour's.
	pub fn tint(
		jgl: &mut JglState,
		surface: JglBufferRef,
		rect: Option<&Rect>,
		colour: i32,
		percent: i32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		if live(jgl, surface).format().bits != 16 {
			return BAD_BITS;
		}
		tint_16(
			jgl,
			surface,
			rect.copied(),
			colour,
			percent,
			global_palette(global),
		);
		0
	}

	/// Slot 0x54: the 16-bit pixels of `rect` within the bounds through
	/// `table`, at `level` of 100 (of 15 levels, the table's 32768 pixels
	/// each, the last the pixels as they are); a pixel of RGB555's magenta
	/// takes the pixel of `from` at the same place instead. Both surfaces'
	/// first pixels' locks (slot 0x1c) are never undone, as the original
	/// leaves them.
	pub fn fill_shadow_over_underlay(
		jgl: &mut JglState,
		surface: JglBufferRef,
		rect: Option<&Rect>,
		from: JglBufferRef,
		level: i32,
		table: &[u16],
	) -> u32 {
		if live(jgl, surface).format().bits != 16 {
			return BAD_BITS;
		}
		if live(jgl, from).format().bits != 16 {
			return BAD_BITS;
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
	pub fn change_color(
		jgl: &mut JglState,
		surface: JglBufferRef,
		rect: Option<&Rect>,
		from: u32,
		to: u32,
	) -> u32 {
		let Some(&rect) = rect else {
			return NO_ARGUMENT;
		};
		let surface_data = live(jgl, surface);
		match surface_data.format().bits {
			16 => replace_16(surface_data, rect, from, to),
			8 => replace_8(surface_data, rect, from, to),
			_ => BAD_BITS,
		}
	}

	/// Slot 0x5c: the 8-bit pixels of `rect` within the clip through
	/// `table`, of 256 bytes; a surface of another size is left.
	pub fn map_colors(&mut self, rect: Option<&Rect>, table: Option<&[u8; 256]>) -> u32 {
		if self.format().bits != 8 {
			return 0;
		}
		let rect = *rect.expect("a remap's rectangle is given");
		let Some(table) = table else {
			return NO_ARGUMENT;
		};
		remap_8(self, rect, table)
	}

	/// Slot 0x84: the surface drawn onto `onto` with its top left corner at
	/// (x, y), but where it has its clear colour (sprite slot 0x44's draw):
	/// a sprite on the stack, where the original's frame has it, that has
	/// the surface's pixels, locked, its size and pitch, its palette and its
	/// clear colour as the key, drawn with the surface's palette (slot 0xe8);
	/// then the sprite gives the pixels back (they are not its own to free)
	/// and is destroyed. Its base enters jgl's list of objects and leaves it
	/// as any sprite's does.
	pub fn do_draw(
		jgl: &mut JglState,
		surface: JglBufferRef,
		onto: Option<JglBufferRef>,
		x: i32,
		y: i32,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let sprite = jgl.sprites.insert(JglSprite::default());
		JglSprite::construct(jgl, sprite, None);
		let surface_data = live(jgl, surface);
		let bits = surface_data.pixel_format.bits;
		let pixels = surface_data
			.get_data()
			.map(|_| SpritePixels::Surface(surface));
		let (pitch, width, height) = (
			surface_data.pitch,
			surface_data.width() as i32,
			surface_data.height() as i32,
		);
		let (own, key) = (surface_data.palette, surface_data.clear_colour as i32);
		let palette = surface_data.palette();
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
		let result = JglSprite::do_draw(jgl, sprite, onto, x, y, palette, global);
		live(jgl, surface).release_data(1);
		jgl.sprites
			.get_mut(sprite)
			.expect("the surface's sprite is live")
			.pixels = None;
		JglSprite::destruct(jgl, sprite, None);
		jgl.sprites.remove(sprite);
		result
	}
}

fn fill(
	jgl: &mut JglState,
	surface: JglBufferRef,
	rect: Option<Rect>,
	colour: i32,
	global: Global,
) {
	match live(jgl, surface).format().bits {
		8 => fill_8(jgl, surface, rect, colour, global),
		16 => fill_16(jgl, surface, rect, colour, global),
		_ => {}
	}
}

/// The 16-bit fill of `rect` within the clip, or of the whole surface where
/// it is none.
pub fn fill_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	rect: Option<Rect>,
	colour: i32,
	global: Global,
) {
	let Some(rect) = rect else {
		fill_all_16(jgl, surface, colour, global);
		return;
	};
	let colour = to_pixel(jgl, surface, colour, global);
	let surface_data = live(jgl, surface);
	// The rectangle, clipped, where the original's frame has it, for
	// IntersectRect.
	let pixel = colour as u32 & 0xffff;
	let r = rect.intersect(*surface_data.clip_rect());
	if r.empty() {
		return;
	}
	let Some(PixelAt(mut to)) = surface_data.get_data_16_at(r.left, r.top) else {
		return;
	};
	let width = r.right - r.left;
	let rows = (r.bottom as u32) - (r.top as u32);
	let pitch = surface_data.pitch();
	lend_one(surface_data.dc, |pixels| {
		for _ in 0..rows {
			fill_row_16(pixels, to, pixel, width);
			to += 2 * pitch;
		}
	});
	surface_data.release_data(1);
}

/// The whole 16-bit surface filled: where the clip is the bounds, its rows'
/// pixels as one run of the bounds' right times bottom; otherwise the clip
/// through slot 0x44, with the colour converted already, which slot 0x44
/// converts again where it is still 0 or more.
pub fn fill_all_16(jgl: &mut JglState, surface: JglBufferRef, colour: i32, global: Global) {
	let colour = to_pixel(jgl, surface, colour, global);
	let surface_data = live(jgl, surface);
	let clip = *surface_data.clip_rect();
	if clip != *surface_data.bounds_rect() {
		fill(jgl, surface, Some(clip), colour, global);
		return;
	}
	let PixelAt(to) = surface_data
		.get_data_16()
		.expect("a filled surface has pixels");
	let bottom = surface_data.bounds_rect().bottom as u32;
	let right = surface_data.bounds_rect().right as u32;
	lend_one(surface_data.dc, |pixels| {
		fill_row_16(pixels, to, colour as u32, (right * bottom) as i32);
	});
	surface_data.release_data(1);
}

/// `count` 16-bit pixels of the low 16 bits of `colour` from `to` on: one
/// where the count is odd, then the rest in pairs.
pub fn fill_row_16(pixels: &mut [u8], mut to: u32, colour: u32, count: i32) {
	let pair = (colour & 0xffff) << 16 | (colour & 0xffff);
	if count & 1 != 0 {
		store16(pixels, to, colour as u16);
		to += 2;
	}
	let pairs = count / 2;
	if pairs > 0 {
		store(pixels, to, pair, 4, pairs as u32);
	}
}

/// The 8-bit fill of `rect` within the clip, or of the whole surface where
/// it is none, with the low byte of `colour`.
pub fn fill_8(
	jgl: &mut JglState,
	surface: JglBufferRef,
	rect: Option<Rect>,
	colour: i32,
	global: Global,
) {
	let Some(rect) = rect else {
		fill_all_8(jgl, surface, colour, global);
		return;
	};
	let surface_data = live(jgl, surface);
	let r = rect.intersect(*surface_data.clip_rect());
	if r.empty() {
		return;
	}
	let Some(PixelAt(mut to)) = surface_data.get_data_8_at(r.left, r.top) else {
		return;
	};
	let rows = (r.bottom as u32) - (r.top as u32);
	let width = (r.right as u32) - (r.left as u32);
	let skip = surface_data.pitch() - width;
	let quad = (colour as u32 & 0xff) * 0x0101_0101;
	// The intersection is not empty, so neither count is 0.
	lend_one(surface_data.dc, |pixels| {
		for _ in 0..rows {
			to = store(pixels, to, quad, 4, width >> 2);
			to = store(pixels, to, quad, 1, width & 3);
			to += skip;
		}
	});
	surface_data.release_data(1);
}

/// The whole 8-bit surface filled: where the clip is the bounds, the
/// bounds' bottom times its right rounded up to dwords, from the pixels
/// on; otherwise the clip through slot 0x44.
pub fn fill_all_8(jgl: &mut JglState, surface: JglBufferRef, colour: i32, global: Global) {
	let surface_data = live(jgl, surface);
	let clip = *surface_data.clip_rect();
	if clip != *surface_data.bounds_rect() {
		fill(jgl, surface, Some(clip), colour, global);
		return;
	}
	let PixelAt(to) = surface_data
		.get_data_8()
		.expect("a filled surface has pixels");
	let bottom = surface_data.bounds_rect().bottom as u32;
	let right = surface_data.bounds_rect().right as u32;
	let quads = right.div_ceil(4) * bottom;
	lend_one(surface_data.dc, |pixels| {
		store(pixels, to, (colour as u32 & 0xff) * 0x0101_0101, 4, quads);
	});
	surface_data.release_data(1);
}

/// The line of 8 or 16 bits (the originals 0x10005190 and 0x10002810, the
/// same code but for the pixel's size): Bresenham's from the left end,
/// starting where the line enters the clip, of `pixel` (its low byte for
/// 8 bits), the first one's address through slot 0x18 or 0x20, whose lock
/// is never undone, as the originals leave it.
fn bresenham(
	buffer: &mut JglBuffer,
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
	if buffer.get_data().is_none() {
		return;
	}
	let Rect {
		left,
		top,
		right,
		bottom,
	} = *buffer.clip_rect();
	let pitch = buffer.pitch();
	let dx = x1 - x0;
	let dy = y1 - y0;
	let (mut x, mut y) = (x0, y0);
	// The first pixel's address, by the pitch and then slot 0x18 or 0x20.
	let first = |buffer: &mut JglBuffer, x: i32, y: i32| {
		let row = buffer.pitch();
		let pixels = if size == 1 {
			buffer.get_data_8()
		} else {
			buffer.get_data_16()
		};
		pixels.expect("a locked surface has pixels").0 + size * (row * (y as u32) + (x as u32))
	};
	let dc = buffer.dc;
	if y0 < y1 {
		if x0 > right || y0 > bottom || x1 < left || y1 < top {
			buffer.release_data(1);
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
				buffer.release_data(1);
				return;
			}
			let mut to = first(buffer, x, y);
			lend_one(dc, |pixels| {
				put(pixels, to);
				x1 = x1.min(right - 1);
				while x < x1 {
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
				}
			});
			buffer.release_data(1);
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
			buffer.release_data(1);
			return;
		}
		let mut to = first(buffer, x, y);
		lend_one(dc, |pixels| {
			put(pixels, to);
			y1 = y1.min(bottom - 1);
			while y < y1 {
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
			}
		});
		buffer.release_data(1);
		return;
	}
	// Going up.
	if x0 > right || y0 < top || x1 < left || y1 > bottom {
		buffer.release_data(1);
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
			buffer.release_data(1);
			return;
		}
		let mut to = first(buffer, x, y);
		lend_one(dc, |pixels| {
			put(pixels, to);
			x1 = x1.min(right - 1);
			while x < x1 {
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
			}
		});
		buffer.release_data(1);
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
		buffer.release_data(1);
		return;
	}
	let mut to = first(buffer, x, y);
	lend_one(dc, |pixels| {
		put(pixels, to);
		y1 = y1.max(top);
		while y > y1 {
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
		}
	});
	buffer.release_data(1);
}

/// The 16-bit line: a vertical or horizontal one by its own kernel, else
/// Bresenham's.
pub fn line_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	x0: i32,
	y0: i32,
	x1: i32,
	y1: i32,
	colour: i32,
	global: Global,
) {
	if x0 == x1 {
		return vline_16(jgl, surface, x0, y0, y1, colour, global);
	}
	if y0 == y1 {
		return hline_16(jgl, surface, x0, x1, y0, colour, global);
	}
	let colour = to_pixel(jgl, surface, colour, global);
	bresenham(live(jgl, surface), x0, y0, x1, y1, colour as u16, 2);
}

/// The 8-bit line, as the 16-bit one of the colour's low byte, an index.
pub fn line_8(
	jgl: &mut JglState,
	surface: JglBufferRef,
	x0: i32,
	y0: i32,
	x1: i32,
	y1: i32,
	colour: i32,
) {
	let surface_data = live(jgl, surface);
	if x0 == x1 {
		return vline_8(surface_data, x0, y0, y1, colour);
	}
	if y0 == y1 {
		return hline_8(surface_data, x0, x1, y0, colour);
	}
	bresenham(surface_data, x0, y0, x1, y1, u16::from(colour as u8), 1);
}

/// A horizontal 16-bit line from x0 to x1 on row y, both ends drawn, within
/// the clip. None where x0 is x1. What the original leaves in eax, which
/// nothing reads, is left out here and in the other lines.
pub fn hline_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	mut x0: i32,
	mut x1: i32,
	y: i32,
	colour: i32,
	global: Global,
) {
	let clip = *live(jgl, surface).clip_rect();
	if y < clip.top || y >= clip.bottom || x0 == x1 {
		return;
	}
	let colour = to_pixel(jgl, surface, colour, global);
	let surface_data = live(jgl, surface);
	let pixel = colour as u32 & 0xffff;
	if x0 > x1 {
		std::mem::swap(&mut x0, &mut x1);
	}
	if x0 >= clip.right || x1 < clip.left {
		return;
	}
	let x0 = x0.max(clip.left);
	let x1 = x1.min(clip.right - 1);
	let Some(PixelAt(to)) = surface_data.get_data_16_at(x0, y) else {
		return;
	};
	let n = x1 - x0 + 1;
	if n > 0 {
		lend_one(surface_data.dc, |pixels| {
			let to = store(pixels, to, pixel << 16 | pixel, 4, n as u32 >> 1);
			store(pixels, to, pixel, 2, n as u32 & 1);
		});
	}
	surface_data.release_data(1);
}

/// A vertical 16-bit line from y0 to y1 in column x, both ends drawn,
/// within the clip, as hline_16. None where y0 is y1.
pub fn vline_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	x: i32,
	mut y0: i32,
	mut y1: i32,
	colour: i32,
	global: Global,
) {
	let clip = *live(jgl, surface).clip_rect();
	if x < clip.left || x >= clip.right || y0 == y1 {
		return;
	}
	let colour = to_pixel(jgl, surface, colour, global);
	let surface_data = live(jgl, surface);
	let pixel = colour as u16;
	if y0 > y1 {
		std::mem::swap(&mut y0, &mut y1);
	}
	if y0 >= clip.bottom || y1 < clip.top {
		return;
	}
	let y0 = y0.max(clip.top);
	let y1 = y1.min(clip.bottom - 1);
	let Some(PixelAt(mut to)) = surface_data.get_data_16_at(x, y0) else {
		return;
	};
	let step = 2 * surface_data.pitch();
	lend_one(surface_data.dc, |pixels| {
		for _ in y0..=y1 {
			store16(pixels, to, pixel);
			to += step;
		}
	});
	surface_data.release_data(1);
}

/// A horizontal 8-bit line, as hline_16 of the colour's low byte, an index,
/// and its first pixel's address through slot 0x14.
pub fn hline_8(buffer: &mut JglBuffer, mut x0: i32, mut x1: i32, y: i32, colour: i32) {
	let clip = *buffer.clip_rect();
	if y < clip.top || y >= clip.bottom || x0 == x1 {
		return;
	}
	if x0 > x1 {
		std::mem::swap(&mut x0, &mut x1);
	}
	if x0 >= clip.right || x1 < clip.left {
		return;
	}
	let x0 = x0.max(clip.left);
	let x1 = x1.min(clip.right - 1);
	let Some(PixelAt(to)) = buffer.get_data_8_at(x0, y) else {
		return;
	};
	let pixel = colour as u32 & 0xff;
	let n = x1 - x0 + 1;
	if n > 0 {
		lend_one(buffer.dc, |pixels| {
			let to = store(pixels, to, pixel * 0x0101_0101, 4, n as u32 >> 2);
			store(pixels, to, pixel, 1, n as u32 & 3);
		});
	}
	buffer.release_data(1);
}

/// A vertical 8-bit line, as vline_16 of the colour's low byte, its first
/// pixel's address through slot 0x14.
pub fn vline_8(buffer: &mut JglBuffer, x: i32, mut y0: i32, mut y1: i32, colour: i32) {
	let clip = *buffer.clip_rect();
	if x < clip.left || x >= clip.right || y0 == y1 {
		return;
	}
	if y0 > y1 {
		std::mem::swap(&mut y0, &mut y1);
	}
	if y0 >= clip.bottom || y1 < clip.top {
		return;
	}
	let y0 = y0.max(clip.top);
	let y1 = y1.min(clip.bottom - 1);
	let Some(PixelAt(mut to)) = buffer.get_data_8_at(x, y0) else {
		return;
	};
	let step = buffer.pitch();
	let pixel = colour as u8;
	lend_one(buffer.dc, |pixels| {
		for _ in y0..=y1 {
			pixels[to as usize] = pixel;
			to += step;
		}
	});
	buffer.release_data(1);
}

/// The tint's blend of a colour into 16-bit pixels (slot 0x48): each channel
/// at the top of a byte.
struct Tint {
	/// The pixels' share in 256ths of `percent` of 100 (0 to 100).
	keep: i32,
	/// The colour's channels, each its share of the rest of 256.
	red: i32,
	green: i32,
	blue: i32,
}

impl Tint {
	fn new(colour: u32, percent: i32) -> Self {
		let keep = (percent.clamp(0, 100) << 8) / 100;
		let mix = 0x100 - keep;
		let share = |channel: u32| (channel as i32 * mix) >> 8;
		Self {
			keep,
			red: share(Self::red_of(colour)),
			green: share(Self::green_of(colour)),
			blue: share(Self::blue_of(colour)),
		}
	}

	// The originals ask `JGLSys::screen_mask` (slot 0xb4) before each channel
	// and pixel; it answers 0 (BufferFormat), so these are RGB555's.
	fn red_of(pixel: u32) -> u32 {
		(pixel >> 7) & 0xf8
	}
	fn green_of(pixel: u32) -> u32 {
		(pixel >> 2) & 0xf8
	}
	fn blue_of(pixel: u32) -> u32 {
		(pixel << 3) & 0xff
	}

	fn blend(&self, pixels: &mut [u8], at: u32) {
		let pixel = u32::from(load16(pixels, at));
		let mixed =
			|channel: u32, share: i32| (((channel as i32 * self.keep) >> 8) + share) as u32 & 0xff;
		let r = mixed(Self::red_of(pixel), self.red);
		let g = mixed(Self::green_of(pixel), self.green);
		let b = mixed(Self::blue_of(pixel), self.blue);
		let out = (((r >> 3) | 0xffe0_0000) << 5 | g >> 3) << 5 | b >> 3;
		store16(pixels, at, out as u16);
	}
}

/// Slot 0x48's 16-bit kernel.
pub fn tint_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	rect: Option<Rect>,
	colour: i32,
	percent: i32,
	global: Global,
) {
	let colour = to_pixel(jgl, surface, colour, global);
	let surface_data = live(jgl, surface);
	// The rectangle: `rect`, or the bounds where it is none, clipped, in
	// the local where the original's frame has it; the address of its first
	// pixel, or none.
	let rect = rect.unwrap_or(*surface_data.bounds_rect());
	let r = rect.intersect(*surface_data.clip_rect());
	if r.empty() {
		return;
	}
	let Some(PixelAt(mut to)) = surface_data.get_data_16_at(r.left, r.top) else {
		return;
	};
	let rows = (r.bottom as u32) - (r.top as u32);
	let width = r.right - r.left;
	let pitch = surface_data.pitch();
	let tint = Tint::new(colour as u32 & 0xffff, percent);
	lend_one(surface_data.dc, |pixels| {
		for _ in 0..rows {
			for _ in 0..width {
				tint.blend(pixels, to);
				to += 2;
			}
			to += 2 * (pitch - width as u32);
		}
	});
	surface_data.release_data(1);
}

/// Slot 0x54's 16-bit kernel.
pub fn shade_16(
	jgl: &mut JglState,
	surface: JglBufferRef,
	rect: Rect,
	from: JglBufferRef,
	level: i32,
	table: &[u16],
) -> u32 {
	let scaled = (f64::from(level) * f64::from(0.01f32)) * f64::from(15.0f32);
	let base = (15u32 - blit::ftol(scaled)) << 15;
	let surface_data = live(jgl, surface);
	let r = rect.intersect(*surface_data.bounds_rect());
	if r.empty() {
		return NO_PIXELS;
	}
	let PixelAt(mut to) = surface_data
		.get_data_16_at(r.left, r.top)
		.expect("a shaded surface has pixels");
	let width = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	// Both surfaces' rows skip what this one's pitch leaves.
	let skip = 2 * (surface_data.pitch() - width);
	let dc = surface_data.dc;
	// `from`'s first pixel, which is none where the rectangle is past its
	// size: the original walks a null pointer then, and reads through it
	// only at a pixel of magenta. Its pixels are walked with this surface's
	// pitch, and where the original reads past them, or through that null
	// pointer, a magenta pixel keeps its own; and where the level's entry
	// is past the table, the pixel stays as it is.
	let other = live(jgl, from);
	let at = other.get_data_16_at(r.left, r.top);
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

pub fn replace_16(buffer: &mut JglBuffer, rect: Rect, from: u32, to: u32) -> u32 {
	let r = buffer.clip_rect().intersect(rect);
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut at)) = buffer.get_data_16_at(r.left, r.top) else {
		return NOT_LOCKED;
	};
	let w = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = 2 * ((buffer.pitch as u32) - w);
	let (was, now) = (from as u16, to as u16);
	lend_one(buffer.dc, |pixels| {
		for _ in 0..rows {
			for _ in 0..w {
				if load16(pixels, at) == was {
					store16(pixels, at, now);
				}
				at += 2;
			}
			at += skip;
		}
	});
	buffer.release_data(1);
	0
}

pub fn replace_8(buffer: &mut JglBuffer, rect: Rect, from: u32, to: u32) -> u32 {
	let r = buffer.clip_rect().intersect(rect);
	if r.empty() {
		return 0;
	}
	let Some(PixelAt(mut at)) = buffer.get_data_8_at(r.left, r.top) else {
		return NOT_LOCKED;
	};
	let w = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = (buffer.pitch as u32) - w;
	let (was, now) = (from as u8, to as u8);
	lend_one(buffer.dc, |pixels| {
		for _ in 0..rows {
			for _ in 0..w {
				if pixels[at as usize] == was {
					pixels[at as usize] = now;
				}
				at += 1;
			}
			at += skip;
		}
	});
	buffer.release_data(1);
	0
}

pub fn remap_8(buffer: &mut JglBuffer, rect: Rect, table: &[u8; 256]) -> u32 {
	let r = rect.intersect(*buffer.clip_rect());
	if r.empty() {
		return 0;
	}
	let width = (r.right as u32) - (r.left as u32);
	let rows = (r.bottom as u32) - (r.top as u32);
	let skip = buffer.pitch() - width;
	let Some(PixelAt(mut at)) = buffer.get_data_at(r.left, r.top) else {
		return NOT_LOCKED;
	};
	lend_one(buffer.dc, |pixels| {
		for _ in 0..rows {
			for _ in 0..width {
				let index = pixels[at as usize];
				pixels[at as usize] = table[usize::from(index)];
				at += 1;
			}
			at += skip;
		}
	});
	buffer.release_data(1);
	0
}
