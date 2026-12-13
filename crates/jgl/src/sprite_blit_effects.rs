//! The sprites' keyed, shaded and filtered draws (sprite slots 0x74, 0x7c,
//! 0x84). The slots take `global`, the global palette holder
//! (`JglState::global_palette_holder`), resolved by the caller; the draws
//! take what they read of it.

use crate::blit::{self, Scale, lend, load16, store16, table_at_byte};
use crate::palette::{
	Global, JglPaletteRef, PaletteHolder, global_jgl_palette, global_palette, rgb555,
};
use crate::rect::Rect;
use crate::sprite::{self, JglSprite, JglSpriteRef};
use crate::sprite_draw::{BAD_BITS, NO_PIXELS, NOT_DRAWABLE, OK, OwnPalette};
use crate::state::JglState;
use crate::surface::{self, JglBufferRef, PixelAt};

/// A null pointer where there must be an object: the surface, the sprite's
/// pixels or the palette.
const NULL_POINTER: u32 = 0x10;

/// What the 8-bit draws onto 16 bits ask for before their walk: the
/// sprite's pixels, the surface and its lock, and the palette (the
/// sprite's, or the global holder's, which the originals take without
/// asking whether there is a holder), which it gives, or the draw's result.
fn start_8_to_16(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	global: Global,
) -> Result<(JglBufferRef, JglPaletteRef), u32> {
	let Some(onto) = surface else {
		return Err(NO_PIXELS);
	};
	if sprite::live(jgl, sprite).pixels.is_none() || surface::live(jgl, onto).get_data().is_none() {
		return Err(NO_PIXELS);
	}
	let palette = sprite::live(jgl, sprite)
		.palette
		.or_else(|| global_jgl_palette(global));
	let Some(palette) = palette else {
		surface::live(jgl, onto).release_data(1);
		return Err(NULL_POINTER);
	};
	Ok((onto, palette))
}

/// The pixel of the shaded and filtered draws: the table's entry of a level
/// and the surface's pixel, of 2^15 entries a level; none past the table,
/// where the original reads what follows the exe's table, and the surface's
/// pixel stays as it is.
fn through(table: &[u16], level: u32, pixels: &[u8], at: u32) -> Option<u16> {
	table
		.get((level << 15 | u32::from(load16(pixels, at))) as usize)
		.copied()
}

/// The 8-bit sprite onto the 16-bit surface `onto` (whose pixels are
/// locked once) in its walk, `pixel` drawing each of its pixels.
fn walk_8_to_16(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	onto: JglBufferRef,
	x: i32,
	y: i32,
	pixel: impl FnMut(u8, &mut [u8], u32),
) -> u32 {
	let scale = Scale::new(jgl);
	let ratios = blit::Ratios::new(&scale);
	let from_pitch = sprite::live(jgl, sprite).pitch as u32;
	let to_pitch = surface::live(jgl, onto).pitch();
	let JglState {
		sprites, surfaces, ..
	} = jgl;
	let s = sprites.get(sprite).expect("a drawn sprite is live");
	let source = sprite::source(s, surfaces).expect("a drawn sprite has pixels");
	let onto = surfaces.get_mut(onto).expect("a drawn surface is live");
	blit::walk_8_to_16(
		(s.width, s.height),
		source,
		onto,
		x,
		y,
		&scale,
		ratios,
		from_pitch,
		to_pitch,
		pixel,
	);
	OK
}

/// The kernels of slots 0x7c and 0x84 for each kind of sprite.
type Through =
	fn(&mut JglState, JglSpriteRef, Option<JglBufferRef>, i32, i32, &[u16], Global) -> u32;

/// Slots 0x7c and 0x84: the 8-bit sprite onto a 16-bit surface by `from_8`,
/// the 16-bit one by `from_16`, and onto another surface nothing.
fn draw_through(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	x: i32,
	y: i32,
	table: &[u16],
	palette: Option<JglPaletteRef>,
	global: Global,
	from_8: Through,
	from_16: Through,
) -> u32 {
	let own = OwnPalette::new(jgl, sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	let Some(onto) = surface else {
		return NULL_POINTER;
	};
	if sprite::live(jgl, sprite).get_data().is_none() {
		return NOT_DRAWABLE;
	}
	let bits = sprite::live(jgl, sprite).bits;
	if bits != 8 && bits != 16 {
		return own.done(jgl, BAD_BITS);
	}
	let onto_bits = surface::live(jgl, onto).format().bits;
	// The original's test of a trimmed sprite, which it does not draw, is
	// left out, as no sprite is trimmed (sprite_flag::trimmed).
	if bits == 16 {
		if onto_bits != 16 {
			return own.done(jgl, BAD_BITS);
		}
		let result = from_16(jgl, sprite, surface, x, y, table, global);
		return own.done(jgl, result);
	}
	if onto_bits == 8 {
		return own.done(jgl, OK);
	}
	if onto_bits != 16 {
		return own.done(jgl, BAD_BITS);
	}
	let result = from_8(jgl, sprite, surface, x, y, table, global);
	own.done(jgl, result)
}

impl JglSprite {
	/// Sprite slot 0x74: the 8-bit sprite's pixels below index 0xfe drawn
	/// in a single colour.
	pub fn do_draw_mono(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		colour: i32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let own = OwnPalette::new(jgl, sprite, palette);
		// Without a surface or pixels the original returns before it gives
		// the palette back.
		let Some(onto) = surface else {
			return NULL_POINTER;
		};
		if sprite::live(jgl, sprite).get_data().is_none() {
			return NULL_POINTER;
		}
		let bits = sprite::live(jgl, sprite).bits;
		if bits != 8 && bits != 16 {
			return own.done(jgl, BAD_BITS);
		}
		// The original asks for a 16-bit sprite's surface's format, and goes
		// no further.
		let onto_bits = surface::live(jgl, onto).format().bits;
		if bits == 16 {
			return own.done(jgl, BAD_BITS);
		}
		// The original's draws of a trimmed sprite are left out, as no
		// sprite is trimmed (sprite_flag::trimmed).
		let result = match onto_bits {
			16 => Self::draw_mono_8_to_16(jgl, sprite, surface, x, y, colour, global),
			8 => Self::draw_mono_8_to_8(jgl, sprite, surface, x, y, colour as u8),
			_ => BAD_BITS,
		};
		own.done(jgl, result)
	}

	/// Sprite slot 0x7c: the sprite's pixels through `table` against the
	/// 16-bit surface's pixel.
	pub fn do_draw_multi_table_dest(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		table: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		draw_through(
			jgl,
			sprite,
			surface,
			x,
			y,
			table,
			palette,
			global_palette(global),
			Self::draw_multi_table_dest_8_to_16,
			Self::draw_multi_table_dest_16,
		)
	}

	/// Sprite slot 0x84: as slot 0x7c, filtered.
	pub fn do_draw_16_shadows(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		table: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		draw_through(
			jgl,
			sprite,
			surface,
			x,
			y,
			table,
			palette,
			global_palette(global),
			Self::draw_16_shadows_8_to_16,
			Self::draw_unsupported_16,
		)
	}

	/// The 8-bit sprite's pixels below index 0xfe in one colour onto a
	/// 16-bit surface.
	pub fn draw_mono_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		colour: i32,
		global: Global,
	) -> u32 {
		let (onto, palette) = match start_8_to_16(jgl, sprite, surface, global) {
			Ok(started) => started,
			Err(result) => return result,
		};
		let pixel = if colour >= 0 {
			// The table of the surface's format, which is RGB555
			// (BufferFormat).
			rgb555(jgl, palette)[(colour as u32 & 0xff) as usize]
		} else {
			colour as u16
		};
		walk_8_to_16(jgl, sprite, onto, x, y, |index, pixels, at| {
			if index < 0xfe {
				store16(pixels, at, pixel);
			}
		})
	}

	/// The 8-bit sprite onto a 16-bit surface through `table`: below index
	/// 0xfe, the index plus 8 (in its byte) is the level. The palette only
	/// has to be there.
	pub fn draw_multi_table_dest_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		table: &[u16],
		global: Global,
	) -> u32 {
		let (onto, _) = match start_8_to_16(jgl, sprite, surface, global) {
			Ok(started) => started,
			Err(result) => return result,
		};
		walk_8_to_16(jgl, sprite, onto, x, y, |index, pixels, at| {
			let index = u32::from(index);
			if index < 0xfe
				&& let Some(pixel) = through(table, (index + 8) & 0xff, pixels, at)
			{
				store16(pixels, at, pixel);
			}
		})
	}

	/// The same, but index 0 is black and the indices 1 to 15 are the
	/// levels 0 to 14: the others leave the surface as it is.
	pub fn draw_16_shadows_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		table: &[u16],
		global: Global,
	) -> u32 {
		let (onto, _) = match start_8_to_16(jgl, sprite, surface, global) {
			Ok(started) => started,
			Err(result) => return result,
		};
		walk_8_to_16(jgl, sprite, onto, x, y, |index, pixels, at| {
			let index = u32::from(index);
			if index == 0 {
				store16(pixels, at, 0);
			} else if index - 1 < 0xf
				&& let Some(pixel) = through(table, index - 1, pixels, at)
			{
				store16(pixels, at, pixel);
			}
		})
	}

	/// A 16-bit sprite onto a 16-bit surface through `table`, unscaled:
	/// where a pixel's low byte is not 0xff, the entry at the byte offset of
	/// the sprite's pixel in the upper half and the surface's in the lower
	/// (past the table, the surface's pixel as it is, where the original
	/// reads what follows the exe's table). Scaled, it draws nothing but asks the surface for its pixels and
	/// pitch, and divides as the other scaled draws do; mirrored, nothing.
	pub fn draw_multi_table_dest_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		table: &[u16],
		_global: Global,
	) -> u32 {
		let Some(onto) = surface else {
			return NO_PIXELS;
		};
		if sprite::live(jgl, sprite).pixels.is_none()
			|| surface::live(jgl, onto).get_data().is_none()
		{
			return NO_PIXELS;
		}
		let s = Scale::new(jgl);
		let ratios = blit::Ratios::new(&s);
		let from_pitch = sprite::live(jgl, sprite).pitch as u32;
		sprite::live(jgl, sprite).key = 0xff;
		let to_pitch = surface::live(jgl, onto).pitch();
		let (width, height) = {
			let sp = sprite::live(jgl, sprite);
			(sp.width, sp.height)
		};
		if s.unscaled() {
			let sprite_rect = Rect {
				left: x,
				top: y,
				right: ((width as u32) + (x as u32)) as i32,
				bottom: ((height as u32) + (y as u32)) as i32,
			};
			let Some(r) =
				blit::clip(surface::live(jgl, onto), sprite_rect).filter(|_| s.x >= 0 && s.y >= 0)
			else {
				surface::live(jgl, onto).release_data(1);
				return OK;
			};
			let (left, top) = (r.left as u32, r.top as u32);
			let mut from = 2 * ((top - (y as u32)) * from_pitch - (x as u32) + left);
			let PixelAt(at) = surface::live(jgl, onto)
				.get_data_16()
				.expect("a drawn surface has pixels");
			let mut to = at + 2 * (to_pitch * top + left);
			let rows = (r.bottom as u32) - top;
			let columns = (r.right as u32) - left;
			let from_next = 2 * (from_pitch - columns);
			let to_next = 2 * (to_pitch - columns);
			let onto_dc = surface::live(jgl, onto).dc;
			let sp = jgl.sprites.get(sprite).expect("a drawn sprite is live");
			let source = sprite::source(sp, &jgl.surfaces).expect("a drawn sprite has pixels");
			// The intersection is not empty, so neither count is 0.
			lend(onto_dc, source, |pixels, reads| {
				for _ in 0..rows {
					for _ in 0..columns {
						let own = reads.word(pixels, from);
						if let Some(own) = own
							&& own & 0xff != 0xff
							&& let Some(pixel) = table_at_byte(
								table,
								u32::from(own) << 16 | u32::from(load16(pixels, to)),
							) {
							store16(pixels, to, pixel);
						}
						from += 2;
						to += 2;
					}
					from += from_next;
					to += to_next;
				}
			});
			surface::live(jgl, onto).release_data(1);
			return OK;
		}
		// Scaled: the rectangle's size from the ratios, at (x, y).
		let scaled = Rect {
			left: x,
			top: y,
			right: (blit::ftol(f64::from(width) * f64::from(ratios.x)) + (x as u32)) as i32,
			bottom: (blit::ftol(f64::from(height) * f64::from(ratios.y)) + (y as u32)) as i32,
		};
		let onto = surface::live(jgl, onto);
		if blit::clip(onto, scaled).is_some() {
			onto.get_data_16();
			onto.pitch();
			// The steps in 16.16 fixed point that the other scaled draws
			// walk by, which this one only computes: idiv's divide error is
			// all that is left of them.
			for scale in [s.x, s.y] {
				blit::step_of(s.unit, scale, "a sprite's shaded blit");
			}
		}
		onto.release_data(1);
		OK
	}

	/// Slot 0x84 for 16-bit sprites (0x1000aa40): a 16-bit sprite filtered,
	/// nothing drawn.
	pub fn draw_unsupported_16(
		_jgl: &mut JglState,
		_sprite: JglSpriteRef,
		_surface: Option<JglBufferRef>,
		_x: i32,
		_y: i32,
		_table: &[u16],
		_global: Global,
	) -> u32 {
		OK
	}
}
