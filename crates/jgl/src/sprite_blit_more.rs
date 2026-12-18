//! The sprites' draws onto 8-bit surfaces, and the alpha, masked and
//! blended draws (sprite slots 0x50, 0x58, 0x88, 0x8c). The slots take
//! `global`, the global palette holder
//! (`JglState::global_palette_holder`), resolved by the caller; the draws
//! take what they read of it. The sprites these draw have their own pixels
//! (only a surface's draw, slot 0x84, has a sprite of a surface's).

use crate::blit::{
	self, PAST_SPRITE, Reads, Scale, Source, lend, load16_within, store16, store16_within,
};
use crate::palette::{
	Global, JglPaletteRef, PaletteHolder, global_jgl_palette, global_palette, rgb555,
};
use crate::rect::Rect;
use crate::sprite::{self, JglSprite, JglSpriteRef};
use crate::sprite_draw::{BAD_BITS, NO_PALETTE, NO_PIXELS, OK};
use crate::state::JglState;
use crate::surface::{self, JglBufferRef, PixelAt};

const BAD_FORMAT: u32 = 1;
const PAST_END: u32 = 0x1b;

/// The key colour of 16-bit surfaces, RGB555 magenta, which the blended
/// draws read as where `onto` shows `under`.
const MAGENTA: u16 = 0x7c1f;

/// The sprite's palette, or the global holder's, which the originals take
/// without asking whether there is a holder. Its table of 16-bit pixels is
/// of the surface's format, which is RGB555 (BufferFormat): the originals'
/// error for another format is left out.
fn palette_of(jgl: &mut JglState, sprite: JglSpriteRef, global: Global) -> Option<JglPaletteRef> {
	sprite::live(jgl, sprite)
		.palette
		.or_else(|| global_jgl_palette(global))
}

/// The sprite's rectangle at (x, y) clipped to the surface's clip.
fn clipped(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: JglBufferRef,
	x: i32,
	y: i32,
) -> Option<Rect> {
	let (width, height) = {
		let surface_data = sprite::live(jgl, sprite);
		(surface_data.width, surface_data.height)
	};
	let r = Rect {
		left: x,
		top: y,
		right: ((width as u32) + (x as u32)) as i32,
		bottom: ((height as u32) + (y as u32)) as i32,
	};
	blit::clip(surface::live(jgl, surface), r)
}

/// The sprite's own pixels, which these draws read.
fn heap(jgl: &JglState, sprite: JglSpriteRef) -> &[u8] {
	jgl.sprites
		.get(sprite)
		.expect("a drawn sprite is live")
		.heap_pixels()
		.expect("a blended sprite has its own pixels")
}

/// Below 0xe0: the palette's pixel; 0xe0 to 0xef: the shade levels 0xf to
/// 0x1e, 0xf0 to 0xfe the levels 0 to 0xe, of the pixel at `to` (or
/// `under`'s where `to` is magenta). `onto` is walked with `under`'s pitch,
/// so a pixel of it can lie past its end, where the original reads and
/// writes out of bounds: those pixels are skipped. A level's entry past the
/// shades, where the original reads what follows the exe's table, leaves
/// the pixel as it is.
fn blend(
	index: u32,
	table: &[u16; 256],
	shades: &[u16],
	pixels: &mut [u8],
	reads: Reads<'_>,
	under: u32,
	to: u32,
) {
	if index < 0xe0 {
		store16_within(pixels, to, table[index as usize]);
		return;
	}
	let level = if index < 0xf0 {
		index - 0xd1
	} else {
		index - 0xf0
	};
	let Some(there) = load16_within(pixels, to) else {
		return;
	};
	let pixel = if there == MAGENTA {
		u32::from(
			reads
				.word(pixels, under)
				.expect("a blended draw reads within the surface under it"),
		)
	} else {
		u32::from(there)
	};
	if let Some(&shade) = shades.get((level << 15 | pixel) as usize) {
		store16(pixels, to, shade);
	}
}

/// An 8-bit sprite onto an 8-bit surface: its indices below `transparent`.
fn draw_8_to_8_from(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	x: i32,
	y: i32,
	transparent: u8,
) -> u32 {
	walk_8_to_8(jgl, sprite, surface, x, y, |_| {
		move |index, pixels: &mut [u8], at| {
			if index < transparent {
				pixels[at as usize] = index;
			}
		}
	})
}

/// The 8-bit sprite's walk onto an 8-bit surface, its lock asked for first:
/// `pixel` is made of the scale and draws each of its pixels.
fn walk_8_to_8<P: FnMut(u8, &mut [u8], u32)>(
	jgl: &mut JglState,
	sprite: JglSpriteRef,
	surface: Option<JglBufferRef>,
	x: i32,
	y: i32,
	pixel: impl FnOnce(&Scale) -> P,
) -> u32 {
	let Some(onto) = surface else {
		return NO_PIXELS;
	};
	if sprite::live(jgl, sprite).pixels.is_none() || surface::live(jgl, onto).get_data().is_none() {
		return NO_PIXELS;
	}
	let scale = Scale::new(jgl);
	let ratios = blit::Ratios::new(&scale);
	let from_pitch = sprite::live(jgl, sprite).pitch as u32;
	let to_pitch = surface::live(jgl, onto).pitch();
	let pixel = pixel(&scale);
	let JglState {
		sprites, surfaces, ..
	} = jgl;
	let s = sprites.get(sprite).expect("a drawn sprite is live");
	let source = sprite::source(s, surfaces).expect("a drawn sprite has pixels");
	let onto = surfaces.get_mut(onto).expect("a drawn surface is live");
	blit::walk_8_to_8(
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

impl JglSprite {
	/// An 8-bit sprite onto an 8-bit surface, but its indices 0xfe and 0xff.
	pub fn draw_8_to_8(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
	) -> u32 {
		draw_8_to_8_from(jgl, sprite, surface, x, y, 0xfe)
	}

	/// The same but for its index 0xff alone (sprite slot 0x5c's).
	pub fn draw_254_8_to_8(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
	) -> u32 {
		draw_8_to_8_from(jgl, sprite, surface, x, y, 0xff)
	}

	/// An 8-bit sprite's shape onto an 8-bit surface in one palette index
	/// (sprite slot 0x74's draw of 8-bit sprites onto 8-bit surfaces):
	/// `colour` where the sprite has an index below 0xfe. Scaled, the
	/// original loads `colour` into al and then clears eax before each row,
	/// so its scaled walks draw the shape in index 0.
	pub fn draw_mono_8_to_8(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		colour: u8,
	) -> u32 {
		walk_8_to_8(jgl, sprite, surface, x, y, |scale| {
			let drawn = if scale.unscaled() { colour } else { 0 };
			move |index, pixels: &mut [u8], at| {
				if index < 0xfe {
					pixels[at as usize] = drawn;
				}
			}
		})
	}

	/// Sprite slot 0x50: an 8-bit sprite and an 8-bit alpha sprite of its
	/// size onto a 16-bit surface. The palette is the sprite's for the draw
	/// alone.
	pub fn do_draw_antialiased(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		alpha: Option<JglSpriteRef>,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: i32,
		y: i32,
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let under = under.expect("an alpha draw's surface under it is given");
		if surface::live(jgl, under).format().bits != 16 {
			return BAD_BITS;
		}
		if sprite::live(jgl, sprite).color_depth() != 8 {
			return BAD_BITS;
		}
		let alpha = alpha.expect("an alpha draw's alpha sprite is given");
		if sprite::live(jgl, alpha).color_depth() != 8 {
			return BAD_BITS;
		}
		let surface_data = sprite::live(jgl, sprite);
		let own = surface_data.palette;
		if palette.is_some() {
			surface_data.palette = palette;
		}
		let result = Self::draw_antialiased_8_to_16(jgl, sprite, alpha, under, onto, x, y, global);
		sprite::live(jgl, sprite).palette = own;
		result
	}

	/// Where the sprite has neither index 0xff nor alpha 0xff: its palette's
	/// pixel where the alpha is 0, else that pixel with `under`'s added to it
	/// in each of red, green and blue, scaled by alpha / 256, which can carry
	/// into the next one's bits. Only `under` is unlocked, more often than
	/// locked. The alpha sprite is walked with the sprite's pitch, and `onto`
	/// with `under`'s: reads past a smaller alpha sprite yield alpha 0xff, and
	/// writes past `onto`'s pixels are ignored.
	pub fn draw_antialiased_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		alpha: JglSpriteRef,
		under: JglBufferRef,
		onto: Option<JglBufferRef>,
		x: i32,
		y: i32,
		global: Global,
	) -> u32 {
		let Some(palette) = palette_of(jgl, sprite, global) else {
			surface::live(jgl, under).release_data(1);
			return NO_PALETTE;
		};
		let from_pitch = sprite::live(jgl, sprite).pitch as u32;
		let to_pitch = surface::live(jgl, under).pitch();
		let table = rgb555(jgl, palette);
		let Some(r) = clipped(jgl, sprite, under, x, y) else {
			surface::live(jgl, under).release_data(1);
			return OK;
		};
		let (left, top) = (r.left as u32, r.top as u32);
		let offset = (top - (y as u32)) * from_pitch - (x as u32) + left;
		let (mut from, mut through) = (offset, offset);
		let PixelAt(at) = surface::live(jgl, under)
			.get_data_16()
			.expect("an alpha draw's surface under it has pixels");
		let mut from_under = at + 2 * (to_pitch * top + left);
		let onto = onto.expect("an alpha draw's surface is given");
		let PixelAt(at) = surface::live(jgl, onto)
			.get_data_16()
			.expect("an alpha draw's surface has pixels");
		let mut to = at + 2 * (to_pitch * top + left);
		let rows = (r.bottom as u32) - top;
		let width = (r.right as u32) - left;
		let next = from_pitch - width;
		let to_next = 2 * (to_pitch - width);
		let (onto_dc, under_dc) = (surface::live(jgl, onto).dc, surface::live(jgl, under).dc);
		let (pixels_of, alpha_of) = (heap(jgl, sprite), heap(jgl, alpha));
		// A channel at bits 3 to 7 of the sprite's and `under`'s, the sum's.
		let channel = |mine: u32, theirs: u32, a: u32| (((theirs * a) >> 8) + mine) >> 3;
		lend(onto_dc, Source::Surface(under_dc), |pixels, reads| {
			for _ in 0..rows {
				for _ in 0..width {
					let index = u32::from(pixels_of[from as usize]);
					let a = if index < 0xff {
						u32::from(
							alpha_of
								.get(through as usize)
								.copied()
								.unwrap_or(PAST_SPRITE),
						)
					} else {
						0xff
					};
					if a < 0xff {
						let mine = u32::from(table[index as usize]);
						if a == 0 {
							store16_within(pixels, to, mine as u16);
						} else {
							let theirs = u32::from(
								reads
									.word(pixels, from_under)
									.expect("an alpha draw reads within the surface under it"),
							);
							let red = channel(mine >> 7 & 0xf8, theirs >> 7 & 0xf8, a);
							let green = channel(mine >> 2 & 0xf8, theirs >> 2 & 0xf8, a);
							let blue = channel(mine << 3 & 0xf8, theirs << 3 & 0xf8, a);
							store16_within(pixels, to, (red << 10 | green << 5 | blue) as u16);
						}
					}
					from += 1;
					through += 1;
					from_under += 2;
					to += 2;
				}
				from += next;
				through += next;
				from_under += to_next;
				to += to_next;
			}
		});
		surface::live(jgl, under).release_data(2);
		OK
	}

	/// Sprite slot 0x58: the sprite blended onto a 16-bit surface through
	/// the 8-bit `mask`, unclipped, stopping with 0x1b past the surface's
	/// end; the original never undoes the lock of the surface's pixel. Its
	/// stop lets the last pixel's two bytes lie just past the pixels of a
	/// surface of even width, and its unclipped walk puts pixels before
	/// them or (past the bounds) at a null pointer's offsets, where the
	/// original writes out of bounds: only in-bounds pixels are drawn, and
	/// reads past a smaller mask yield alpha 0xff.
	pub fn do_draw_with_alpha(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		mask: Option<JglSpriteRef>,
		surface: Option<JglBufferRef>,
		x: i32,
		y: i32,
		palette: Option<JglPaletteRef>,
	) -> u32 {
		let surface = surface.expect("a masked draw's surface is given");
		let surface_data = surface::live(jgl, surface);
		let height = surface_data.height();
		let area = height * surface_data.width();
		let last = area - surface_data.width() * (y as u32) - (x as u32);
		if surface_data.format().bits != 16 {
			return BAD_BITS;
		}
		if sprite::live(jgl, sprite).color_depth() != 8 {
			return BAD_BITS;
		}
		let mask = mask.expect("a masked draw's mask is given");
		if sprite::live(jgl, mask).color_depth() != 8 {
			return BAD_BITS;
		}
		let skip = surface::live(jgl, surface).width() - (sprite::live(jgl, sprite).width as u32);
		let to = surface::live(jgl, surface).get_data_at(x, y);
		let dc = surface::live(jgl, surface).dc;
		let surface_data = sprite::live(jgl, sprite);
		let own = surface_data.palette;
		if palette.is_some() {
			surface_data.palette = palette;
		}
		let (sprite_width, sprite_height) = (surface_data.width, surface_data.height);
		// The entries of the palette that slot 0x20 reads them from.
		let entries = surface_data.palette.map(|palette| {
			jgl.palettes
				.get(palette)
				.expect("a masked sprite's palette is live")
				.entries
		});
		let (pixels_of, mask_of) = (heap(jgl, sprite), heap(jgl, mask));
		let pixel = |red: u32, green: u32, blue: u32| {
			((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3) as u16
		};
		let draw = |mut onto: Option<&mut [u8]>| {
			let mut at = 0u32;
			let mut index = 0usize;
			for _ in 0..sprite_height.max(0) {
				for _ in 0..sprite_width.max(0) {
					if (at as i32) > (last as i32) {
						return PAST_END;
					}
					let i = pixels_of[index];
					if i != 0xff {
						let e = entries.expect("a masked sprite has a palette")[usize::from(i)];
						let (red, green, blue) =
							(u32::from(e.red), u32::from(e.green), u32::from(e.blue));
						let m = u32::from(mask_of.get(index).copied().unwrap_or(PAST_SPRITE));
						// The pixel's place, where the surface has one: the
						// original writes through the pixel's address
						// whatever it is, null where (x, y) is past the
						// bounds, and before or past the pixels where the
						// draw runs off the surface's top or bottom right.
						let place = to.and_then(|to| {
							let dst = to.0 + 2 * at;
							let pixels = onto.as_deref_mut()?;
							load16_within(pixels, dst).map(|there| (pixels, dst, there))
						});
						if m != 0xff
							&& let Some((pixels, dst, mut there)) = place
						{
							if m == 0 {
								there = pixel(red, green, blue);
								store16(pixels, dst, there);
							}
							let there = u32::from(there);
							let a = m + 1;
							let rest = 0x100 - a;
							let mix = |mine: u32, theirs: u32| {
								(((mine * rest) >> 8) + ((theirs * a) >> 8)) & 0xff
							};
							store16(
								pixels,
								dst,
								pixel(
									mix(red, there >> 7 & 0xf8),
									mix(green, there >> 2 & 0xf8),
									mix(blue, there << 3 & 0xf8),
								),
							);
						}
					}
					at += 1;
					index += 1;
				}
				at += skip;
			}
			OK
		};
		let result = if to.is_some() {
			blit::lend_one(dc, |pixels| draw(Some(pixels)))
		} else {
			draw(None)
		};
		sprite::live(jgl, sprite).palette = own;
		result
	}

	/// Sprite slot 0x8c: the palette is the sprite's for the draw alone.
	pub fn do_draw_civ3_units(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: i32,
		y: i32,
		shades: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		let global = global_palette(global);
		let surface_data = sprite::live(jgl, sprite);
		let own = surface_data.palette;
		if palette.is_some() {
			surface_data.palette = palette;
		}
		let result = Self::draw_civ3_units_8_to_16(jgl, sprite, under, x, y, shades, onto, global);
		sprite::live(jgl, sprite).palette = own;
		result
	}

	/// Sprite slot 0x88: the same scaled, where x and y scale alike.
	pub fn do_draw_civ3_units_scaled(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		onto: Option<JglBufferRef>,
		x: i32,
		y: i32,
		scale_x: i32,
		scale_y: i32,
		unit: i32,
		shades: &[u16],
		palette: Option<JglPaletteRef>,
		global: Option<&mut dyn PaletteHolder>,
	) -> u32 {
		if scale_x != scale_y {
			return BAD_FORMAT;
		}
		let global = global_palette(global);
		let surface_data = sprite::live(jgl, sprite);
		let own = surface_data.palette;
		if palette.is_some() {
			surface_data.palette = palette;
		}
		let result = Self::draw_civ3_units_scaled_8_to_16(
			jgl, sprite, under, x, y, scale_x, unit, shades, onto, global,
		);
		sprite::live(jgl, sprite).palette = own;
		result
	}

	/// The blended draw, unscaled: a scaled one unlocks `under` twice and
	/// draws nothing. `onto` is locked for nothing first, and walked with
	/// `under`'s pitch from its first row on.
	pub fn draw_civ3_units_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		x: i32,
		y: i32,
		shades: &[u16],
		onto: Option<JglBufferRef>,
		global: Global,
	) -> u32 {
		let Some(onto) = onto else {
			return NO_PIXELS;
		};
		surface::live(jgl, onto).get_data_16();
		let Some(under) = under else {
			return NO_PIXELS;
		};
		if sprite::live(jgl, sprite).pixels.is_none()
			|| surface::live(jgl, under).get_data().is_none()
		{
			return NO_PIXELS;
		}
		let Some(palette) = palette_of(jgl, sprite, global) else {
			surface::live(jgl, under).release_data(1);
			return NO_PALETTE;
		};
		let from_pitch = sprite::live(jgl, sprite).pitch as u32;
		let to_pitch = surface::live(jgl, under).pitch();
		let table = rgb555(jgl, palette);
		if !Scale::new(jgl).unscaled() {
			surface::live(jgl, under).release_data(2);
			return OK;
		}
		let Some(r) = clipped(jgl, sprite, under, x, y) else {
			surface::live(jgl, under).release_data(1);
			return OK;
		};
		let (left, top) = (r.left as u32, r.top as u32);
		let mut from = (top - (y as u32)) * from_pitch - (x as u32) + left;
		let PixelAt(at) = surface::live(jgl, under)
			.get_data_16()
			.expect("a blended draw's surface under it has pixels");
		let mut from_under = at + 2 * (to_pitch * top + left);
		let onto_pitch = surface::live(jgl, onto).pitch();
		let PixelAt(at) = surface::live(jgl, onto)
			.get_data_16()
			.expect("a blended draw's surface has pixels");
		let mut to = at + 2 * (onto_pitch * top + left);
		let rows = (r.bottom as u32) - top;
		let width = (r.right as u32) - left;
		let next = from_pitch - width;
		let to_next = 2 * (to_pitch - width);
		let (onto_dc, under_dc) = (surface::live(jgl, onto).dc, surface::live(jgl, under).dc);
		let indices = heap(jgl, sprite);
		lend(onto_dc, Source::Surface(under_dc), |pixels, reads| {
			for _ in 0..rows {
				let mut k = width;
				while k != 0 {
					// Index 0xff draws nothing, so skip eight transparent
					// pixels at once. Nothing is written between their
					// reads, so this reads what the pixel loop would.
					if k >= 8
						&& indices
							.get(from as usize..from as usize + 8)
							.is_some_and(|eight| eight.iter().all(|&index| index == 0xff))
					{
						k -= 8;
						from += 8;
						from_under += 16;
						to += 16;
						continue;
					}
					let index = u32::from(indices[from as usize]);
					if index < 0xff {
						blend(index, &table, shades, pixels, reads, from_under, to);
					}
					k -= 1;
					from += 1;
					from_under += 2;
					to += 2;
				}
				from += next;
				from_under += to_next;
				to += to_next;
			}
		});
		surface::live(jgl, under).release_data(2);
		OK
	}

	/// The blended draw scaled by the sprites' scale over `unit` (graphsy
	/// slot 0x9c's, which the exe's callers set to `scale` over `unit`
	/// first), where the scale is not below 0: it clips the scaled
	/// rectangle, but walks the sprite from its first pixel on, every other
	/// pixel of each row and the rows the step's whole part gives, and
	/// unlocks nothing. `onto` is walked with `under`'s pitch. At the exe's
	/// one scale, a half, the walk stays within the sprite; at others it runs
	/// past its pixels, where out-of-bounds reads yield index 0xff.
	pub fn draw_civ3_units_scaled_8_to_16(
		jgl: &mut JglState,
		sprite: JglSpriteRef,
		under: Option<JglBufferRef>,
		x: i32,
		y: i32,
		scale: i32,
		unit: i32,
		shades: &[u16],
		onto: Option<JglBufferRef>,
		global: Global,
	) -> u32 {
		let Some(onto) = onto else {
			return NO_PIXELS;
		};
		let onto_pixels = surface::live(jgl, onto).get_data_16();
		let mut s = Scale::new(jgl);
		s.unit = unit;
		let ratios = blit::Ratios::new(&s);
		let (width, height) = {
			let sp = sprite::live(jgl, sprite);
			(sp.width, sp.height)
		};
		// The rectangle where the original's frame has it (ebp-0x14).
		let (scaled, _, _) = blit::scaled_rect(width, height, x, y, ratios);
		let under = under.expect("a blended draw's surface under it is given");
		let Some(r) = blit::clip(surface::live(jgl, under), scaled) else {
			surface::live(jgl, under).release_data(1);
			return OK;
		};
		let Some(palette) = palette_of(jgl, sprite, global) else {
			surface::live(jgl, under).release_data(1);
			return NO_PALETTE;
		};
		let from_pitch = sprite::live(jgl, sprite).pitch as u32;
		let to_pitch = surface::live(jgl, under).pitch();
		let (to_left, to_top) = (r.left as u32, r.top as u32);
		let offset = 2 * (to_pitch * to_top + to_left);
		let mut from = 0u32;
		let PixelAt(at) = surface::live(jgl, under)
			.get_data_16()
			.expect("a blended draw's surface under it has pixels");
		let mut from_under = at + offset;
		let mut to = onto_pixels.expect("a blended draw's surface has pixels").0 + offset;
		let rows = (r.bottom as u32) - to_top;
		let walked = (r.right as u32) - to_left;
		let to_next = 2 * (to_pitch - walked);
		// The step through the sprite for each pixel of the surface, in 16.16
		// fixed point, as idiv makes it.
		let step = blit::step_of(unit, scale, "a sprite's blended blit");
		let table = rgb555(jgl, palette);
		if scale < 0 {
			return OK;
		}
		// The next row of the sprite: the step's whole part less one rows
		// on, from the end of what a row of the surface took, two pixels a
		// pixel whatever the step, but as the step has it.
		let row_span = (step * walked) >> 16;
		let next = (((step >> 16) & 0xffff) - 1) * from_pitch + (from_pitch - row_span);
		// The count of a row's pixels in the upper half, as the original's
		// register holds it: its loop ends when that goes below 0.
		let count = (walked - 1) << 16;
		let (onto_dc, under_dc) = (surface::live(jgl, onto).dc, surface::live(jgl, under).dc);
		let indices = heap(jgl, sprite);
		// The clip leaves at least one row.
		lend(onto_dc, Source::Surface(under_dc), |pixels, reads| {
			for _ in 0..rows {
				let mut counter = count;
				loop {
					let index =
						u32::from(indices.get(from as usize).copied().unwrap_or(PAST_SPRITE));
					if index < 0xff {
						blend(index, &table, shades, pixels, reads, from_under, to);
					}
					from += 2;
					from_under += 2;
					to += 2;
					counter -= 0x10000;
					if (counter as i32) < 0 {
						break;
					}
				}
				from_under += to_next;
				to += to_next;
				from += next;
			}
		});
		OK
	}
}
