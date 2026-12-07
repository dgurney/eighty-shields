//! The engine's sprites, their draws through jgl's, and the FLC player's
//! sprites. A sprite with a deferred file reads it into the deferred
//! sprites' scratch surface at its draw, which takes the event sink as
//! making a surface does (`owner`). A sprite that the engine state's arena
//! holds is taken out while it draws.

use civ3_jgl::graphsy::Graphsy;
use civ3_jgl::palette::PaletteRef as JglPaletteRef;

use crate::engine_statics::screen_pixel_format;
use crate::flc::{Flc, FlcPlayer, FlcRef, JglSprite, PaletteRef, SPRITE_HOLDER, Sprite};
use crate::graphics::drawing::{as_holder, jgl_and_global};
use crate::graphics::surface::delete_palette;
use crate::pcx::{Surface, SurfaceOwner};
use crate::state::EngineState;

/// The jgl palette of the engine's palette `p`, or none.
fn palette(es: &EngineState, p: Option<PaletteRef>) -> Option<JglPaletteRef> {
	p.and_then(|p| es.palettes[p].jgl_palette)
}

fn dimensions(s: &mut Sprite, w: u32, h: u32) {
	s.trimmed_width = w as i32;
	s.width = w as i32;
	s.trimmed_height = h as i32;
	s.height = h as i32;
	s.origin_x = 0;
	s.origin_y = 0;
}

/// A deferred sprite's draw: its file read into the scratch surface
/// (colours 10 to 0xf5 into no palette), copied onto `dest` (keyed or
/// not), and the scratch surface released.
fn deferred(
	s: &Sprite,
	owner: &mut dyn SurfaceOwner,
	dest: Option<&Surface>,
	x: u32,
	y: u32,
	key: u32,
	keyed: bool,
) -> u32 {
	let path = s.path.as_deref().expect("a deferred sprite has its file");
	let mut temp = std::mem::take(&mut owner.es().sprite_temporary_surface);
	let result = temp.read_pcx(owner, path, None, 10, 0xec, 0);
	let es = owner.es();
	let r = if result != 0 {
		result
	} else {
		let copied = if keyed {
			temp.copy_keyed(es, dest, x, y, key)
		} else {
			temp.copy_at(es, dest, x, y)
		};
		temp.release_surface(es);
		copied
	};
	es.sprite_temporary_surface = temp;
	r
}

/// The unscaled destinations share the same checks and error order.
fn direct_draw_error(s: &Sprite, dest: Option<&Surface>) -> u32 {
	if s.path.is_some() {
		return 0x18;
	}
	let Some(dest) = dest else {
		return 0x10;
	};
	if s.jgl_sprite.is_none() || dest.jgl_surface.is_none() {
		return 7;
	}
	0
}

fn scaled_origin(origin: i32, numerator: u32, denominator: u32) -> u32 {
	(((origin as u32) * numerator) as i32 / denominator as i32) as u32
}

/// `draw` at the sprites' scale `sx` and `sy` over `den`, the sprite's
/// origin scaled meanwhile, and the scale and origin back after it.
fn scaled_draw(
	s: &mut Sprite,
	es: &mut EngineState,
	sx: u32,
	sy: u32,
	den: u32,
	draw: impl FnOnce(&mut Sprite, &mut EngineState) -> u32,
) -> u32 {
	let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
	Graphsy::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
	Graphsy::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
	let (ox, oy) = (s.origin_x, s.origin_y);
	s.origin_x = scaled_origin(ox, sx, den) as i32;
	s.origin_y = scaled_origin(oy, sy, den) as i32;
	let result = draw(s, es);
	s.origin_x = ox;
	s.origin_y = oy;
	Graphsy::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
	result
}

/// `scaled_draw` of a draw that can make a surface (a deferred file's),
/// which takes the game's context.
fn scaled_draw_owned(
	s: &mut Sprite,
	owner: &mut dyn SurfaceOwner,
	sx: u32,
	sy: u32,
	den: u32,
	draw: impl FnOnce(&mut Sprite, &mut dyn SurfaceOwner) -> u32,
) -> u32 {
	let es = owner.es();
	let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
	Graphsy::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
	Graphsy::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
	let (ox, oy) = (s.origin_x, s.origin_y);
	s.origin_x = scaled_origin(ox, sx, den) as i32;
	s.origin_y = scaled_origin(oy, sy, den) as i32;
	let result = draw(s, owner);
	s.origin_x = ox;
	s.origin_y = oy;
	Graphsy::set_sprite_scale(&mut owner.es().jgl_state, oldx, oldy, oldden);
	result
}

impl Sprite {
	/// The constructor: its vtable, no jgl sprite, file or palette.
	pub fn new() -> Self {
		let mut s = Self {
			vtable: civ3_base::vtable!(SPRITE_VTABLE),
			jgl_sprite: None,
			path: None,
			palette: None,
			..Self::default()
		};
		dimensions(&mut s, 0, 0);
		s
	}

	/// The destructor: `release`.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.release(es);
	}

	/// The vector deleting destructor (slot 0, 0x00419160): with the flags'
	/// bit 1 an array of sprites, each destroyed from the last, which is the
	/// array's holder's to do (`FlcPlayer::release` its cache's), else the
	/// one sprite; the block freed for bit 0 is its holder's place.
	pub fn vector_deleting_destructor(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
	}

	/// Its jgl sprite destroyed (jgl's destructor clears `jgl_sprite`), its
	/// deferred file and its own palette freed, and no size; nothing where
	/// there is no graphics object.
	pub fn release(&mut self, es: &mut EngineState) {
		if es.jgl.is_none() {
			return;
		}
		if let Some(graphics) = self.jgl_sprite {
			// graphsy's delete slot (0x94): the sprite's scalar deleting
			// destructor, which clears `jgl_sprite`. One that graphsy's
			// release deleted is gone, as its destructor cleared the
			// original's pointer to it.
			if es.jgl_state.sprites.contains(graphics) {
				JglSprite::delete_object(
					&mut es.jgl_state,
					graphics,
					1,
					Some(&mut self.jgl_sprite),
				);
			}
			self.jgl_sprite = None;
		}
		if self.path.is_some() {
			self.path = None;
		}
		if let Some(p) = self.palette {
			delete_palette(es, p);
			self.palette = None;
		}
		dimensions(self, 0, 0);
	}

	/// `path` kept to be read at the first draw, `w` by `h`: 0.
	pub fn defer_file(&mut self, es: &mut EngineState, path: &[u8], w: u32, h: u32) -> u32 {
		self.release(es);
		self.path = Some(civ3_base::text::until_nul(path).to_vec());
		dimensions(self, w, h);
		0
	}

	/// The rectangle of an 8-bit `source` at (x, y), `w` by `h` (an odd
	/// width but 1 one less), captured into it: 0x10 without a source, 7
	/// without its jgl surface, 0 for another bits, or the capture's result.
	pub fn from_surface(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		flags: u32,
		trim: u32,
	) -> u32 {
		let Some(from) = source else {
			return 0x10;
		};
		let Some(graphics) = from.jgl_surface else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		let w = if w > 1 && w & 1 != 0 { w - 1 } else { w };
		self.capture8(es, source, x, y, w, h, flags, trim)
	}

	/// As `from_surface`, the pixels of `low` to `high` made `index` and the
	/// capture's transparent ones.
	pub fn from_surface_scaled(
		&mut self,
		es: &mut EngineState,
		source: Option<&Surface>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		index: u32,
		low: i32,
		high: i32,
		flags: u32,
		trim: u32,
	) -> u32 {
		let Some(from) = source else {
			return 0x10;
		};
		let Some(graphics) = from.jgl_surface else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		let w = if w > 1 && w & 1 != 0 { w - 1 } else { w };
		self.capture_scaled8(es, source, x, y, w, h, index, low, high, flags, trim)
	}

	/// `from_surface`, then the source's own palette made the sprite's.
	pub fn copy_surface(
		&mut self,
		es: &mut EngineState,
		source: Option<&mut Surface>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		flags: u32,
		trim: u32,
	) {
		let source = source.expect("a surface is given");
		self.from_surface(es, Some(&*source), x, y, w, h, flags, trim);
		self.palette = source.own_palette;
		source.own_palette = None;
	}

	pub fn copy_surface_scaled(
		&mut self,
		es: &mut EngineState,
		source: Option<&mut Surface>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		index: u32,
		low: i32,
		high: i32,
		flags: u32,
		trim: u32,
	) {
		let source = source.expect("a surface is given");
		self.from_surface_scaled(
			es,
			Some(&*source),
			x,
			y,
			w,
			h,
			index,
			low,
			high,
			flags,
			trim,
		);
		self.palette = source.own_palette;
		source.own_palette = None;
	}

	pub fn draw_direct(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_surface);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_direct(
			jgl,
			graphics,
			target,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			colours,
			as_holder(&mut global),
		)
	}

	/// The shade table is of 16-bit entries.
	pub fn draw_shaded(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		shade: &[u16],
		pal: Option<PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_surface);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_shaded(
			jgl,
			graphics,
			target,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			shade,
			colours,
			as_holder(&mut global),
		)
	}

	/// The filter is a shade table, of 16-bit entries, which the original
	/// takes as bytes.
	pub fn draw_filtered(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		filter: &[u16],
		pal: Option<PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_surface);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_filtered(
			jgl,
			graphics,
			target,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			filter,
			colours,
			as_holder(&mut global),
		)
	}

	/// Its pixels but those of `key` drawn; a deferred file copied keyed.
	pub fn draw_keyed(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		key: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, key, true);
		}
		let es = owner.es();
		let Some(dest) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, dest.jgl_surface) else {
			return 7;
		};
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_keyed(
			jgl,
			graphics,
			Some(target),
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			key,
			colours,
			as_holder(&mut global),
		)
	}

	pub fn draw_keyed_scaled(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		key: u32,
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		scaled_draw_owned(self, owner, sx, sy, den, |s, owner| {
			s.draw_keyed(owner, dest, x, y, key, pal)
		})
	}

	pub fn draw_shaded_scaled(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		shade: &[u16],
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		scaled_draw(self, es, sx, sy, den, |s, es| {
			s.draw_shaded(es, dest, x, y, shade, pal)
		})
	}

	pub fn draw_filtered_scaled(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		filter: &[u16],
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		scaled_draw(self, es, sx, sy, den, |s, es| {
			s.draw_filtered(es, dest, x, y, filter, pal)
		})
	}

	/// The sprite onto `onto` through the 8-bit `alpha` sprite, lightened by
	/// `under`'s pixels (jgl's draw_alpha, slot 0x50).
	pub fn draw_for_hud(
		&mut self,
		es: &mut EngineState,
		alpha: Option<&Sprite>,
		under: Option<&Surface>,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		let (Some(under), Some(alpha)) = (under, alpha) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none()
			|| under.jgl_surface.is_none()
			|| alpha.jgl_sprite.is_none()
			|| onto.expect("a surface to draw onto").jgl_surface.is_none()
		{
			return 7;
		}
		let target = onto.and_then(|o| o.jgl_surface);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_alpha(
			jgl,
			graphics,
			alpha.jgl_sprite,
			under.jgl_surface,
			target,
			x,
			y,
			colours,
			as_holder(&mut global),
		)
	}

	/// Drawn through `mask` (jgl's draw_masked): the player list passes its
	/// images 9 and 10 and the form's surface.
	pub fn draw_masked(
		&mut self,
		es: &mut EngineState,
		mask: Option<&Sprite>,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		let (Some(mask), Some(dest)) = (mask, dest) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none() || dest.jgl_surface.is_none() || mask.jgl_sprite.is_none() {
			return 7;
		}
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		JglSprite::draw_masked(
			&mut es.jgl_state,
			graphics,
			mask.jgl_sprite,
			dest.jgl_surface,
			x,
			y,
			colours,
		)
	}

	/// The mode is a table of 16-bit shades, which the original takes as
	/// bytes.
	pub fn draw_blended(
		&mut self,
		es: &mut EngineState,
		under: Option<&Surface>,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		mode: &[u16],
		pal: Option<PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return 0x18;
		}
		let (Some(under), Some(onto)) = (under, onto) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none() || onto.jgl_surface.is_none() || under.jgl_surface.is_none() {
			return 7;
		}
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_blended(
			jgl,
			graphics,
			under.jgl_surface,
			onto.jgl_surface,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			mode,
			colours,
			as_holder(&mut global),
		)
	}

	pub fn draw_tinted(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		amount: u32,
		pal: Option<PaletteRef>,
		tint: u32,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_surface);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_tinted(
			jgl,
			graphics,
			target,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			amount,
			colours,
			tint,
			as_holder(&mut global),
		)
	}

	/// `source`'s jgl sprite copied into a new one of its own, with its
	/// fields; nothing where `source` has none (0x005f8af0).
	pub fn copy(&mut self, es: &mut EngineState, source: Option<&Sprite>) {
		let source = source.expect("a sprite is given");
		let Some(from) = source.jgl_sprite else {
			return;
		};
		self.release(es);
		// The original shares the source's block of its deferred file,
		// which both sprites' releases then free; the copy has its own.
		self.path = source.path.clone();
		self.trimmed_width = source.trimmed_width;
		self.trimmed_height = source.trimmed_height;
		self.width = source.width;
		self.height = source.height;
		self.origin_x = source.origin_x;
		self.origin_y = source.origin_y;
		self.flags = source.flags;
		self.jgl_sprite = Graphsy::make_sprite(&mut es.jgl_state, Some(SPRITE_HOLDER), self.flags);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_key(0xff);
		JglSprite::copy_from(&mut es.jgl_state, graphics, Some(from));
	}

	/// An 8-bit jgl sprite of `w` by `h`, with the primary palette: jgl's
	/// result, the size kept where it is 0.
	pub fn create8(&mut self, es: &mut EngineState, w: u32, h: u32) -> u32 {
		self.release(es);
		self.jgl_sprite = Graphsy::make_sprite(&mut es.jgl_state, Some(SPRITE_HOLDER), 1);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_key(0xff);
		let colours = palette(es, Some(es.palette_primary));
		let result = JglSprite::create(&mut es.jgl_state, graphics, None, w, h, 8, 1, colours);
		if result == 0 {
			dimensions(self, w, h);
		}
		result
	}

	/// A jgl sprite of the screen's bits, `w` by `h`: 0. The original keeps
	/// the size where jgl's create fails, the reverse of create8's test.
	pub fn create_screen(&mut self, es: &mut EngineState, w: u32, h: u32) -> u32 {
		self.release(es);
		self.jgl_sprite = Graphsy::make_sprite(&mut es.jgl_state, Some(SPRITE_HOLDER), 1);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_key(0xff);
		let bits = *screen_pixel_format(es);
		let colours = palette(es, Some(es.palette_primary));
		let result = JglSprite::create(&mut es.jgl_state, graphics, None, w, h, bits, 1, colours);
		if result != 0 {
			dimensions(self, w, h);
		}
		0
	}

	/// Its jgl sprite drawn onto `dest` at (x, y) plus its origin, scaled by
	/// the sprites' scale, with `pal` for its own; a deferred file copied
	/// instead.
	pub fn draw(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, 0, false);
		}
		let es = owner.es();
		let Some(dest) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, dest.jgl_surface) else {
			return 7;
		};
		let (mut sx, mut sy, mut den) = (0, 0, 0);
		Graphsy::get_sprite_scale(&es.jgl_state, &mut sx, &mut sy, &mut den);
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw(
			jgl,
			graphics,
			Some(target),
			scaled_origin(self.origin_x, sx, den) + x,
			scaled_origin(self.origin_y, sy, den) + y,
			colours,
			as_holder(&mut global),
		)
	}

	/// As `draw`, at the scale `sx` and `sy` over `den`: 0 once drawn, which
	/// asks for the destination before the deferred file.
	pub fn draw_scaled(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		dest: Option<&Surface>,
		x: u32,
		y: u32,
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<PaletteRef>,
	) -> u32 {
		let Some(target) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, target.jgl_surface) else {
			return 7;
		};
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, 0, false);
		}
		let es = owner.es();
		let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
		Graphsy::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
		Graphsy::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw(
			jgl,
			graphics,
			Some(target),
			scaled_origin(self.origin_x, sx, den) + x,
			scaled_origin(self.origin_y, sy, den) + y,
			colours,
			as_holder(&mut global),
		);
		Graphsy::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
		0
	}

	pub fn draw_blended_scaled(
		&mut self,
		es: &mut EngineState,
		under: Option<&Surface>,
		onto: Option<&Surface>,
		x: u32,
		y: u32,
		sx: u32,
		sy: u32,
		den: u32,
		mode: &[u16],
		pal: Option<PaletteRef>,
	) -> u32 {
		let Some(under) = under else {
			return 0x10;
		};
		let (Some(graphics), Some(from)) = (self.jgl_sprite, under.jgl_surface) else {
			return 7;
		};
		let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
		let (ox, oy) = (self.origin_x, self.origin_y);
		Graphsy::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
		Graphsy::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
		self.origin_x = scaled_origin(ox, sx, den) as i32;
		self.origin_y = scaled_origin(oy, sy, den) as i32;
		let target = onto.expect("a surface to draw onto").jgl_surface;
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		let result = JglSprite::draw_blended_scaled(
			jgl,
			graphics,
			Some(from),
			target,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			sx,
			sy,
			den,
			mode,
			colours,
			as_holder(&mut global),
		);
		self.origin_x = ox;
		self.origin_y = oy;
		Graphsy::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
		result
	}
}

impl FlcPlayer {
	/// The constructor: its vtable, its sprite's, no FLC and direction -1.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(FLC_PLAYER_VTABLE),
			flc: None,
			sprite: Sprite::new(),
			cache: None,
			chunk: None,
			frame: 0,
			direction: -1,
		}
	}

	/// No FLC, its cache's sprites destroyed from the last, and its sprite
	/// released.
	pub fn release(&mut self, es: &mut EngineState) {
		self.flc = None;
		self.chunk = None;
		self.frame = 0;
		self.direction = -1;
		if let Some(mut cache) = self.cache.take() {
			for sprite in cache.iter_mut().rev() {
				sprite.destruct(es);
			}
		}
		self.sprite.release(es);
	}

	/// Its sprite where it has an FLC (the original returns its address).
	pub fn loaded_sprite(&mut self) -> Option<&mut Sprite> {
		self.flc.is_some().then_some(&mut self.sprite)
	}

	/// Its FLC's frame `frame` of `direction` decoded into its sprite (the
	/// first of them into its cache's sprite `target`, if given): whether it
	/// has an FLC and the FLC a header (the original returns its sprite's
	/// address, or 0).
	pub fn decode(
		&mut self,
		es: &mut EngineState,
		direction: u32,
		frame: u32,
		target: Option<u32>,
	) -> bool {
		match self.flc {
			Some(flc) => Flc::decode_frame(es, flc, direction, frame, self, target),
			None => false,
		}
	}

	/// `flc` attached: its sprite made of the header's size and origin, with
	/// the FLC's palette or the default, and with `cache` a sprite of each
	/// direction (of the mask's) holding its first frame; then the first
	/// frame of direction 0 decoded. 0x10 without an FLC, 7 without its
	/// data, the sprites' errors, or whether a decode found no header.
	pub fn attach(&mut self, es: &mut EngineState, flc: Option<FlcRef>, cache: u32) -> u32 {
		let Some(flc) = flc else {
			return 0x10;
		};
		if es.flcs[flc].data.is_none() {
			return 7;
		}
		self.release(es);
		self.flc = Some(flc);
		let header = Flc::header_of(es, flc);
		let (width, height) = (u32::from(header.width), u32::from(header.height));
		let result = self.sprite.create8(es, width, height);
		if result != 0 {
			self.release(es);
			return result;
		}
		let main = &mut self.sprite;
		main.origin_x = i32::from(header.left);
		main.origin_y = i32::from(header.top);
		main.width = i32::from(header.sprite_width);
		main.height = i32::from(header.sprite_height);
		let pal = es.flcs[flc].palette.or(es.default_palette);
		if let (Some(graphics), Some(_)) = (main.jgl_sprite, pal) {
			let colours = palette(es, pal);
			es.jgl_state.sprites[graphics].set_palette(colours);
		}
		if cache != 0 {
			// new[] of a sprite per direction.
			let directions = u32::from(header.directions);
			self.cache = Some((0..directions).map(|_| Sprite::new()).collect());
			let mask = header.direction_mask;
			for i in 0..directions {
				if mask != 0 && mask & 1 << (i & 31) == 0 {
					continue;
				}
				let frame = &mut self.cache.as_mut().expect("its cache")[i as usize];
				let made = frame.create8(es, width, height);
				if made != 0 {
					self.release(es);
					return made;
				}
				frame.origin_x = i32::from(header.left);
				frame.origin_y = i32::from(header.top);
				frame.width = i32::from(header.sprite_width);
				frame.height = i32::from(header.sprite_height);
				if !self.decode(es, i, 0xffff_ffff, Some(i)) {
					return 1;
				}
			}
		}
		u32::from(!self.decode(es, 0, 0xffff_ffff, None))
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn constructed() {
		let s = Sprite::new();
		assert_eq!(s.vtable, civ3_base::vtable!(SPRITE_VTABLE));
		let p = FlcPlayer::new();
		assert_eq!((p.direction, p.frame, p.sprite.vtable), (-1, 0, s.vtable));
		assert_eq!(scaled_origin(-6, 3, 2), -9i32 as u32);
	}
}
