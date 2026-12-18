//! The sprites' draws onto surfaces: sprite slot 0x44, which picks the draw
//! of the sprite's and the surface's kinds, slot 0x94, which picks a
//! translucent draw by its level, and the draws themselves. The slots take
//! `global`, the global palette holder (`JglState::global_palette_holder`)
//! resolved by the caller, whose jgl palette the 8-bit pixels index where
//! neither the draw nor the sprite gives one; the draws take what they read
//! of it.
//!
//! The original draws keep their loops' counters and row skips in statics
//! of jgl's.data, around 0x10070da0, rather than in registers or on the
//! stack. Every read of one of them in jgl.dll comes after its own
//! function's write of it on every path, and nothing holds their addresses,
//! so what a draw leaves there is read by nothing, and these keep them as
//! locals. Nor do they keep the scale's two ratios that the originals store
//! there as floats, which only their scaled paths read.

use crate::blit::{self, Reads, Scale, lend, load16, store16, store16_within};
use crate::keyed;
use crate::palette::{
	Global, JglPaletteRef, PaletteHolder, global_jgl_palette, global_palette, rgb555,
};
use crate::rect::Rect;
use crate::sprite::{self, JglSprite, JglSpriteRef};
use crate::state::JglState;
use crate::surface::{self, JglBufferRef, PixelAt};

pub(crate) const OK: u32 = 0;
pub(crate) const NO_PIXELS: u32 = 3;
const BAD_LEVEL: u32 = 3;
pub(crate) const NOT_DRAWABLE: u32 = 7;
pub(crate) const NO_PALETTE: u32 = 0x10;
const NO_SURFACE: u32 = 0x10;
pub(crate) const BAD_BITS: u32 = 0x17;

/// The sprite's own palette, which the slots replace with the one they are
/// given while they draw, and give back once they have asked for its
/// pixels.
pub(crate) struct OwnPalette {
	sprite: JglSpriteRef,
	own: Option<JglPaletteRef>,
}

impl OwnPalette {
	pub(crate) fn new(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		palette: Option<JglPaletteRef>,
	) -> Self {
		let surface_data = sprite::live(jgl, sprite);
		let own = surface_data.palette;
		if palette.is_some() {
			surface_data.palette = palette;
		}
		Self { sprite, own }
	}

	/// The palette back and the sprite's pixels done with, whatever the
	/// draw gave.
	pub(crate) fn done(&self, jgl: &mut JglState, result: u32) -> u32 {
		let surface_data = sprite::live(jgl, self.sprite);
		surface_data.palette = self.own;
		surface_data.release_data(1);
		result
	}
}

impl JglSprite {
	/// Sprite slot 0x44: draws the sprite onto `surface` with its top left
	/// corner at (x, y), with `palette` for its own if not none.
	pub fn do_draw(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let Some(onto) = surface else {
			return NOT_DRAWABLE;
		};
		if sprite::live(jgl, sprite).get_data().is_none() {
			return NOT_DRAWABLE;
		}
		// The draw of the sprite's kind onto the surface's, and the sprite's
		// own palette back, whatever it gave.
		let own = OwnPalette::new(jgl, sprite, palette);
		let bits = sprite::live(jgl, sprite).bits;
		if bits != 8 && bits != 16 {
			return own.done(jgl, BAD_BITS);
		}
		let onto_bits = surface::live(jgl, onto).format().bits;
		if onto_bits != 8 && onto_bits != 16 {
			return own.done(jgl, BAD_BITS);
		}
		// The original's draws of a trimmed sprite are left out, as no
		// sprite is trimmed (sprite_flag::trimmed).
		let result = if bits == 16 {
			Self::draw_16(jgl, sprite, surface, x, y, global)
		} else if onto_bits == 16 {
			Self::draw_8_to_16(jgl, sprite, surface, x, y, global)
		} else {
			Self::draw_8_to_8(jgl, sprite, surface, x, y)
		};
		own.done(jgl, result)
	}

	/// Sprite slot 0x5c: as draw(), but the 8-bit sprites' index 0xfe is
	/// drawn too, and a 16-bit sprite is not drawn.
	pub fn do_draw_254(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let Some(onto) = surface else {
			return NOT_DRAWABLE;
		};
		if sprite::live(jgl, sprite).get_data().is_none() {
			return NOT_DRAWABLE;
		}
		let own = OwnPalette::new(jgl, sprite, palette);
		let bits = sprite::live(jgl, sprite).bits;
		if bits != 8 && bits != 16 {
			return own.done(jgl, BAD_BITS);
		}
		let onto_bits = surface::live(jgl, onto).format().bits;
		if bits == 16 || (onto_bits != 8 && onto_bits != 16) {
			return own.done(jgl, BAD_BITS);
		}
		let result = if onto_bits == 16 {
			Self::draw_254_8_to_16(jgl, sprite, surface, x, y, global)
		} else {
			Self::draw_254_8_to_8(jgl, sprite, surface, x, y)
		};
		own.done(jgl, result)
	}

	/// A 16-bit sprite onto a surface of 16-bit pixels (or one of 8, whose
	/// pixels it writes as 16 bits all the same), unscaled: the scaled and
	/// the mirrored draws draw nothing.
	pub fn draw_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		global: Global,
	) -> u32 {
		let Some(onto) = surface else {
			return NO_PIXELS;
		};
		if sprite::live(jgl, sprite).pixels.is_none() {
			return NO_PIXELS;
		}
		if sprite::live(jgl, sprite).key >= 0 {
			// The key's index into the palette's pixel: the surface's
			// palette, which the original asks for again, or the global
			// one.
			let palette = match surface::live(jgl, onto).palette() {
				Some(_) => surface::live(jgl, onto).palette(),
				None => global.flatten(),
			};
			if let Some(palette) = palette {
				// The table of the surface's format, which is RGB555
				// (BufferFormat).
				let table = rgb555(jgl, palette);
				let surface_data = sprite::live(jgl, sprite);
				surface_data.key = i32::from(table[(surface_data.key as u32 & 0xff) as usize]);
			}
		}
		let (key, from_pitch, width, height) = {
			let surface_data = sprite::live(jgl, sprite);
			(
				surface_data.key as u16,
				surface_data.pitch as u32,
				surface_data.width,
				surface_data.height,
			)
		};
		let to_pitch = surface::live(jgl, onto).pitch();
		let unit = civ3_base::x86::wrapping_abs(jgl.sprite_scale_denominator);
		if civ3_base::x86::wrapping_abs(jgl.sprite_scale_numerator_x) != unit
			|| civ3_base::x86::wrapping_abs(jgl.sprite_scale_numerator_y) != unit
		{
			surface::live(jgl, onto).release_data(1);
			return OK;
		}
		// The sprite's rectangle on the surface, clipped, where the
		// original's frame has it (ebp-0x14), for IntersectRect.
		let r = Rect {
			left: x,
			top: y,
			right: ((width as u32) + (x as u32)) as i32,
			bottom: ((height as u32) + (y as u32)) as i32,
		}
		.intersect(*surface::live(jgl, onto).clip_rect());
		if r.empty() {
			surface::live(jgl, onto).release_data(1);
			return OK;
		}
		if jgl.sprite_scale_numerator_x < 0 || jgl.sprite_scale_numerator_y < 0 {
			surface::live(jgl, onto).release_data(1);
			return OK;
		}
		let (left, top) = (r.left as u32, r.top as u32);
		let mut from = 2 * ((top - (y as u32)) * from_pitch - (x as u32) + left);
		let PixelAt(at) = surface::live(jgl, onto)
			.get_data_16()
			.expect("a drawn surface has pixels");
		let mut to = at + 2 * (to_pitch * top + left);
		let rows = (r.bottom as u32) - top;
		let width = (r.right as u32) - left;
		let onto_dc = surface::live(jgl, onto).dc;
		let s = jgl.sprites.get(sprite).expect("a drawn sprite is live");
		let source = sprite::source(s, &jgl.surfaces).expect("a drawn sprite has pixels");
		// The intersection is not empty, so neither count is 0. Rows of
		// other pixels than the surface's do not overlap its own, which the
		// keyed copy takes in bulk; the surface's own the pixel loop takes,
		// as the original does where they overlap. Onto an 8-bit surface
		// the rows of 16-bit pixels run past its end, where the original
		// writes out of bounds: only the in-bounds pixels are drawn.
		lend(onto_dc, source, |pixels, reads| {
			for _ in 0..rows {
				let (row, length) = (to as usize, 2 * width as usize);
				match reads {
					Reads::Apart(sprite_pixels)
						if row + length <= pixels.len()
							&& from as usize + length <= sprite_pixels.len() =>
					{
						keyed::copy(
							&mut pixels[row..],
							&sprite_pixels[from as usize..],
							width,
							key,
						)
					}
					_ => {
						for k in 0..width {
							if let Some(pixel) = reads.word(pixels, from + 2 * k)
								&& pixel != key
							{
								store16_within(pixels, to + 2 * k, pixel);
							}
						}
					}
				}
				from += 2 * from_pitch;
				to += 2 * to_pitch;
			}
		});
		surface::live(jgl, onto).release_data(1);
		OK
	}

	/// An 8-bit sprite onto a 16-bit surface, but its indices 0xfe and 0xff.
	pub fn draw_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		global: Global,
	) -> u32 {
		draw_8_to_16_from(jgl, sprite, surface, x, y, 0xfe, global)
	}

	/// The same but for its index 0xff alone (sprite slot 0x5c's).
	pub fn draw_254_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		global: Global,
	) -> u32 {
		draw_8_to_16_from(jgl, sprite, surface, x, y, 0xff, global)
	}

	/// Sprite slot 0x94: an 8-bit sprite drawn translucently onto a 16-bit
	/// RGB555 surface. `level_bits` is a float in [0, 1]; `skip_last_eight`
	/// skips the indices 0xf8 to 0xfe too.
	pub fn do_draw_translucent(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		level_bits: u32,
		palette: Option<JglPaletteRef>,
		skip_last_eight: bool,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let own = OwnPalette::new(jgl, sprite, palette);
		// Without a surface or pixels, the sprite keeps the palette it was
		// given.
		let Some(onto) = surface else {
			return NO_SURFACE;
		};
		if sprite::live(jgl, sprite).get_data().is_none() {
			return NOT_DRAWABLE;
		}
		if sprite::live(jgl, sprite).bits != 8 {
			return own.done(jgl, BAD_BITS);
		}
		match surface::live(jgl, onto).format().bits {
			8 => return own.done(jgl, OK),
			16 => {}
			_ => return own.done(jgl, BAD_BITS),
		}
		let level = f64::from(f32::from_bits(level_bits));
		if level < 0.0 || level > 1.0 {
			return own.done(jgl, BAD_LEVEL);
		}
		let k = sixteenths_of(level);
		if k == 0 {
			return own.done(jgl, OK);
		}
		// The original's RGB565 kernels are left out, as every surface is
		// RGB555 (BufferFormat).
		let result =
			TRANSLUCENT_555[(k - 1) as usize](jgl, sprite, onto, x, y, skip_last_eight, global);
		own.done(jgl, result)
	}
}

/// An 8-bit sprite onto a 16-bit surface, through the palette's table of
/// the surface's format: `pixel(table, index, pixels, at)` draws the
/// sprite's pixel of `index` onto the surface's at `at`.
pub(crate) fn draw_8_to_16_with(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	x: i32,
	y: i32,
	global: Global,
	mut pixel: impl FnMut(&[u16; 256], u32, &mut [u8], u32),
) -> u32 {
	let Some(onto) = surface else {
		return NO_PIXELS;
	};
	if sprite::live(jgl, sprite).pixels.is_none() || surface::live(jgl, onto).get_data().is_none() {
		return NO_PIXELS;
	}
	// The sprite's palette, or the global holder's, which the original
	// takes without asking whether there is a holder.
	let palette = sprite::live(jgl, sprite)
		.palette
		.or_else(|| global_jgl_palette(global));
	let Some(palette) = palette else {
		surface::live(jgl, onto).release_data(1);
		return NO_PALETTE;
	};
	let scale = Scale::new(jgl);
	let ratios = blit::Ratios::new(&scale);
	let from_pitch = sprite::live(jgl, sprite).pitch as u32;
	let to_pitch = surface::live(jgl, onto).pitch();
	// The table of the surface's format, which is RGB555 (BufferFormat).
	let table = rgb555(jgl, palette);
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
		|index, pixels, at| pixel(&table, u32::from(index), pixels, at),
	);
	OK
}

/// The same, but for the indices from `transparent` on.
fn draw_8_to_16_from(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	x: i32,
	y: i32,
	transparent: u32,
	global: Global,
) -> u32 {
	draw_8_to_16_with(
		jgl,
		sprite,
		surface,
		x,
		y,
		global,
		|table, index, pixels, at| {
			if index < transparent {
				store16(pixels, at, table[index as usize]);
			}
		},
	)
}

/// An 8-bit sprite onto a 16-bit RGB555 surface, each pixel `SIXTEENTHS` of
/// the sprite's and the rest the surface's (jgl.dll has one function for
/// each), through the RGB565 table where the surface's format says so, as
/// the original, but blended as RGB555 all the same: do_draw_translucent()
/// takes the RGB565 kernels for such a surface.
pub fn draw_translucent_555<const SIXTEENTHS: u32>(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: JglBufferRef,
	x: i32,
	y: i32,
	skip_last_eight: bool,
	global: Global,
) -> u32 {
	let transparent = if skip_last_eight { 0xf8 } else { 0xff };
	draw_8_to_16_with(
		jgl,
		sprite,
		Some(surface),
		x,
		y,
		global,
		|table, index, pixels, at| {
			if index < transparent {
				let colour = table[index as usize];
				store16(
					pixels,
					at,
					blit::blend_555(SIXTEENTHS, u32::from(colour), u32::from(load16(pixels, at))),
				);
			}
		},
	)
}

/// The edges between the levels' sixteenths lie 1/32 off them (jgl's float
/// at 0x1006843c).
const THIRTY_SECOND: f64 = 0.03125;

/// The sixteenth nearest the level, from 0 (nothing drawn) to 15, as the
/// original finds it: in a tree of tests against the edges, each made as a
/// sixteenth plus or minus 1/32, whose ties go to the even sixteenth. A NaN
/// takes 8, and anything above 15/16 takes 15.
fn sixteenths_of(level: f64) -> u32 {
	// Whether the level is above k/16 + 1/32, or below k/16 - 1/32 (both
	// false for NaN).
	let above = |k: u32| level > f64::from(k) / 16.0 + THIRTY_SECOND;
	let below = |k: u32| level < f64::from(k) / 16.0 - THIRTY_SECOND;
	if !above(8) {
		if !below(8) {
			return 8;
		}
		if above(4) {
			if above(6) {
				return 7;
			}
			return if below(6) { 5 } else { 6 };
		}
		if !below(4) {
			return 4;
		}
		if above(2) {
			return 3;
		}
		if !below(2) {
			return 2;
		}
		return u32::from(level > THIRTY_SECOND);
	}
	if !above(12) {
		if !below(12) {
			return 12;
		}
		if above(10) {
			return 11;
		}
		return if below(10) { 9 } else { 10 };
	}
	if !above(14) {
		return if below(14) { 13 } else { 14 };
	}
	15
}

type Translucent = fn(&mut JglState, JglSpriteRef, JglBufferRef, i32, i32, bool, Global) -> u32;

/// The kernels of 1 to 15 sixteenths.
const TRANSLUCENT_555: [Translucent; 15] = [
	draw_translucent_555::<1>,
	draw_translucent_555::<2>,
	draw_translucent_555::<3>,
	draw_translucent_555::<4>,
	draw_translucent_555::<5>,
	draw_translucent_555::<6>,
	draw_translucent_555::<7>,
	draw_translucent_555::<8>,
	draw_translucent_555::<9>,
	draw_translucent_555::<10>,
	draw_translucent_555::<11>,
	draw_translucent_555::<12>,
	draw_translucent_555::<13>,
	draw_translucent_555::<14>,
	draw_translucent_555::<15>,
];

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn levels() {
		assert_eq!(sixteenths_of(0.0), 0);
		assert_eq!(sixteenths_of(0.5), 8);
		assert_eq!(sixteenths_of(1.0), 15);
		assert_eq!(sixteenths_of(f64::NAN), 8);
		// A tie goes to the even sixteenth.
		assert_eq!(sixteenths_of(3.0 / 32.0), 2);
	}
}
