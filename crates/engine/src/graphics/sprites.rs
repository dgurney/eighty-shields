//! The engine's sprites, their draws through jgl's, and the FLC player's
//! sprites. A sprite with a deferred file reads it into the deferred
//! sprites' scratch surface at its draw, which takes the event sink as
//! making a surface does (`owner`). A sprite that the engine state's arena
//! holds is taken out while it draws.

use civ3_jgl::graphsy::JglSystem;
use civ3_jgl::palette::JglPaletteRef;

use crate::engine_statics::screen_pixel_format;
use crate::flc::{
	Civ3PaletteRef, FlicAnim, FlicAnimRef, FlicSprite, JglSprite, SPRITE_HOLDER, Sprite,
};
use crate::graphics::drawing::{as_holder, jgl_and_global};
use crate::graphics::surface::delete_palette;
use crate::pcx::{Buffer, BufferOwner};
use crate::state::EngineState;

/// The jgl palette of the engine's palette `palette_ref`, or none.
fn palette(es: &EngineState, palette_ref: Option<Civ3PaletteRef>) -> Option<JglPaletteRef> {
	palette_ref.and_then(|p| es.palettes[p].jgl_palette)
}

fn dimensions(sprite: &mut Sprite, w: u32, h: u32) {
	sprite.trimmed_width = w as i32;
	sprite.width = w as i32;
	sprite.trimmed_height = h as i32;
	sprite.height = h as i32;
	sprite.origin_x = 0;
	sprite.origin_y = 0;
}

/// A deferred sprite's draw: its file read into the scratch surface
/// (colours 10 to 0xf5 into no palette), copied onto `dest` (keyed or
/// not), and the scratch surface released.
fn deferred(
	sprite: &Sprite,
	owner: &mut dyn BufferOwner,
	dest: Option<&Buffer>,
	x: u32,
	y: u32,
	key: u32,
	keyed: bool,
) -> u32 {
	let path = sprite
		.path
		.as_deref()
		.expect("a deferred sprite has its file");
	let mut temp = std::mem::take(&mut owner.es().sprite_temporary_surface);
	let result = temp.load_pcx(owner, path, None, 10, 0xec, 0);
	let es = owner.es();
	let r = if result != 0 {
		result
	} else {
		let copied = if keyed {
			temp.draw_mono(es, dest, x, y, key)
		} else {
			temp.draw(es, dest, x, y)
		};
		temp.close(es);
		copied
	};
	es.sprite_temporary_surface = temp;
	r
}

/// The unscaled destinations share the same checks and error order.
fn direct_draw_error(sprite: &Sprite, dest: Option<&Buffer>) -> u32 {
	if sprite.path.is_some() {
		return 0x18;
	}
	let Some(dest) = dest else {
		return 0x10;
	};
	if sprite.jgl_sprite.is_none() || dest.jgl_buffer.is_none() {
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
	sprite: &mut Sprite,
	es: &mut EngineState,
	sx: u32,
	sy: u32,
	den: u32,
	draw: impl FnOnce(&mut Sprite, &mut EngineState) -> u32,
) -> u32 {
	let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
	JglSystem::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
	JglSystem::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
	let (ox, oy) = (sprite.origin_x, sprite.origin_y);
	sprite.origin_x = scaled_origin(ox, sx, den) as i32;
	sprite.origin_y = scaled_origin(oy, sy, den) as i32;
	let result = draw(sprite, es);
	sprite.origin_x = ox;
	sprite.origin_y = oy;
	JglSystem::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
	result
}

/// `scaled_draw` of a draw that can make a surface (a deferred file's),
/// which takes the game's context.
fn scaled_draw_owned(
	sprite: &mut Sprite,
	owner: &mut dyn BufferOwner,
	sx: u32,
	sy: u32,
	den: u32,
	draw: impl FnOnce(&mut Sprite, &mut dyn BufferOwner) -> u32,
) -> u32 {
	let es = owner.es();
	let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
	JglSystem::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
	JglSystem::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
	let (ox, oy) = (sprite.origin_x, sprite.origin_y);
	sprite.origin_x = scaled_origin(ox, sx, den) as i32;
	sprite.origin_y = scaled_origin(oy, sy, den) as i32;
	let result = draw(sprite, owner);
	sprite.origin_x = ox;
	sprite.origin_y = oy;
	JglSystem::set_sprite_scale(&mut owner.es().jgl_state, oldx, oldy, oldden);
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

	/// The destructor calls `close`.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.close(es);
	}

	/// Its jgl sprite destroyed (jgl's destructor clears `jgl_sprite`), its
	/// deferred file and its own palette freed, and no size; nothing where
	/// there is no graphics object.
	pub fn close(&mut self, es: &mut EngineState) {
		if es.jgl.is_none() {
			return;
		}
		if let Some(graphics) = self.jgl_sprite {
			// graphsy's delete slot (0x94): the sprite's scalar deleting
			// destructor, which clears `jgl_sprite`. One that graphsy's
			// release deleted is gone, as its destructor cleared the
			// original's pointer to it.
			if es.jgl_state.sprites.contains(graphics) {
				JglSprite::delete(&mut es.jgl_state, graphics, Some(&mut self.jgl_sprite));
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
	pub fn init_from_file(&mut self, es: &mut EngineState, path: &[u8], w: u32, h: u32) {
		self.close(es);
		self.path = Some(civ3_base::text::until_nul(path).to_vec());
		dimensions(self, w, h);
	}

	/// The rectangle of an 8-bit `source` at (x, y), `w` by `h` (an odd
	/// width but 1 one less), captured into it: 0x10 without a source, 7
	/// without its jgl surface, 0 for another bits, or the capture's result.
	#[expect(clippy::too_many_arguments)]
	pub fn extract(
		&mut self,
		es: &mut EngineState,
		source: Option<&Buffer>,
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
		let Some(graphics) = from.jgl_buffer else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		let w = if w > 1 && w & 1 != 0 { w - 1 } else { w };
		self.extract_8(es, source, x, y, w, h, flags, trim)
	}

	/// As `extract`, the pixels of `low` to `high` made `index` and the
	/// capture's transparent ones.
	#[expect(clippy::too_many_arguments)]
	pub fn extract_range(
		&mut self,
		es: &mut EngineState,
		source: Option<&Buffer>,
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
		let Some(graphics) = from.jgl_buffer else {
			return 7;
		};
		if es.jgl_state.surfaces[graphics].format().bits != 8 {
			return 0;
		}
		let w = if w > 1 && w & 1 != 0 { w - 1 } else { w };
		self.extract_8_range(es, source, x, y, w, h, index, low, high, flags, trim)
	}

	/// `extract`, then the source's own palette made the sprite's.
	#[expect(clippy::too_many_arguments)]
	pub fn extract_private_palette(
		&mut self,
		es: &mut EngineState,
		source: Option<&mut Buffer>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		flags: u32,
		trim: u32,
	) {
		let source = source.expect("a surface is given");
		self.extract(es, Some(&*source), x, y, w, h, flags, trim);
		self.palette = source.own_palette;
		source.own_palette = None;
	}

	#[expect(clippy::too_many_arguments)]
	pub fn extract_range_private_palette(
		&mut self,
		es: &mut EngineState,
		source: Option<&mut Buffer>,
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
		self.extract_range(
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

	pub fn draw_254(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_buffer);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_254(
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
	pub fn draw_multi_table_dest(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		shade: &[u16],
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_buffer);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_multi_table_dest(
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
	pub fn draw_16_shadows(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		filter: &[u16],
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_buffer);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_16_shadows(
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
	pub fn draw_mono(
		&mut self,
		owner: &mut dyn BufferOwner,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		key: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, key, true);
		}
		let es = owner.es();
		let Some(dest) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, dest.jgl_buffer) else {
			return 7;
		};
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_mono(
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

	#[expect(clippy::too_many_arguments)]
	pub fn draw_mono_scaled(
		&mut self,
		owner: &mut dyn BufferOwner,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		key: u32,
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		scaled_draw_owned(self, owner, sx, sy, den, |s, owner| {
			s.draw_mono(owner, dest, x, y, key, pal)
		})
	}

	#[expect(clippy::too_many_arguments)]
	pub fn draw_multi_table_dest_scaled(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		shade: &[u16],
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		scaled_draw(self, es, sx, sy, den, |s, es| {
			s.draw_multi_table_dest(es, dest, x, y, shade, pal)
		})
	}

	#[expect(clippy::too_many_arguments)]
	pub fn draw_16_shadows_scaled(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		filter: &[u16],
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		scaled_draw(self, es, sx, sy, den, |s, es| {
			s.draw_16_shadows(es, dest, x, y, filter, pal)
		})
	}

	/// The sprite onto `onto` through the 8-bit `alpha` sprite, lightened by
	/// `under`'s pixels (jgl's draw_antialiased, slot 0x50).
	#[expect(clippy::too_many_arguments)]
	pub fn draw_antialiased(
		&mut self,
		es: &mut EngineState,
		alpha: Option<&Sprite>,
		under: Option<&Buffer>,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let (Some(under), Some(alpha)) = (under, alpha) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none()
			|| under.jgl_buffer.is_none()
			|| alpha.jgl_sprite.is_none()
			|| onto.expect("a surface to draw onto").jgl_buffer.is_none()
		{
			return 7;
		}
		let target = onto.and_then(|o| o.jgl_buffer);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_antialiased(
			jgl,
			graphics,
			alpha.jgl_sprite,
			under.jgl_buffer,
			target,
			x,
			y,
			colours,
			as_holder(&mut global),
		)
	}

	/// Drawn through `mask` (jgl's draw_with_alpha): the player list passes its
	/// images 9 and 10 and the form's surface.
	pub fn draw_with_alpha(
		&mut self,
		es: &mut EngineState,
		mask: Option<&Sprite>,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let (Some(mask), Some(dest)) = (mask, dest) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none() || dest.jgl_buffer.is_none() || mask.jgl_sprite.is_none() {
			return 7;
		}
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		JglSprite::draw_with_alpha(
			&mut es.jgl_state,
			graphics,
			mask.jgl_sprite,
			dest.jgl_buffer,
			x,
			y,
			colours,
		)
	}

	/// The mode is a table of 16-bit shades, which the original takes as
	/// bytes.
	#[expect(clippy::too_many_arguments)]
	pub fn draw_civ3_units(
		&mut self,
		es: &mut EngineState,
		under: Option<&Buffer>,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		mode: &[u16],
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return 0x18;
		}
		let (Some(under), Some(onto)) = (under, onto) else {
			return 0x10;
		};
		if self.jgl_sprite.is_none() || onto.jgl_buffer.is_none() || under.jgl_buffer.is_none() {
			return 7;
		}
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_civ3_units(
			jgl,
			graphics,
			under.jgl_buffer,
			onto.jgl_buffer,
			self.origin_x as u32 + x,
			self.origin_y as u32 + y,
			mode,
			colours,
			as_holder(&mut global),
		)
	}

	#[expect(clippy::too_many_arguments)]
	pub fn draw_translucent(
		&mut self,
		es: &mut EngineState,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		amount: u32,
		pal: Option<Civ3PaletteRef>,
		tint: u32,
	) -> u32 {
		let error = direct_draw_error(self, dest);
		if error != 0 {
			return error;
		}
		let target = dest.and_then(|d| d.jgl_buffer);
		let graphics = self.jgl_sprite.expect("checked");
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		JglSprite::draw_translucent(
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
		self.close(es);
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
		self.jgl_sprite =
			JglSystem::get_sprite_data(&mut es.jgl_state, Some(SPRITE_HOLDER), self.flags);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_seethru(0xff);
		JglSprite::copy_from(&mut es.jgl_state, graphics, Some(from));
	}

	/// An 8-bit jgl sprite of `w` by `h`, with the primary palette: jgl's
	/// result, the size kept where it is 0.
	pub fn create_blank_8(&mut self, es: &mut EngineState, w: u32, h: u32) -> u32 {
		self.close(es);
		self.jgl_sprite = JglSystem::get_sprite_data(&mut es.jgl_state, Some(SPRITE_HOLDER), 1);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_seethru(0xff);
		let colours = palette(es, Some(es.palette_primary));
		let result = JglSprite::init(&mut es.jgl_state, graphics, None, w, h, 8, 1, colours);
		if result == 0 {
			dimensions(self, w, h);
		}
		result
	}

	/// A jgl sprite of the screen's bits, `w` by `h`: 0. The original keeps
	/// the size where jgl's create fails, the reverse of create_blank_8's test.
	pub fn create_blank(&mut self, es: &mut EngineState, w: u32, h: u32) {
		self.close(es);
		self.jgl_sprite = JglSystem::get_sprite_data(&mut es.jgl_state, Some(SPRITE_HOLDER), 1);
		let graphics = self.jgl_sprite.expect("graphsy makes the sprite");
		es.jgl_state.sprites[graphics].set_seethru(0xff);
		let bits = *screen_pixel_format(es);
		let colours = palette(es, Some(es.palette_primary));
		let result = JglSprite::init(&mut es.jgl_state, graphics, None, w, h, bits, 1, colours);
		if result != 0 {
			dimensions(self, w, h);
		}
	}

	/// Its jgl sprite drawn onto `dest` at (x, y) plus its origin, scaled by
	/// the sprites' scale, with `pal` for its own; a deferred file copied
	/// instead.
	pub fn draw(
		&mut self,
		owner: &mut dyn BufferOwner,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, 0, false);
		}
		let es = owner.es();
		let Some(dest) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, dest.jgl_buffer) else {
			return 7;
		};
		let (mut sx, mut sy, mut den) = (0, 0, 0);
		JglSystem::get_sprite_scale(&es.jgl_state, &mut sx, &mut sy, &mut den);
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
	#[expect(clippy::too_many_arguments)]
	pub fn draw_scaled(
		&mut self,
		owner: &mut dyn BufferOwner,
		dest: Option<&Buffer>,
		x: u32,
		y: u32,
		sx: u32,
		sy: u32,
		den: u32,
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let Some(target) = dest else {
			return 0x10;
		};
		let (Some(graphics), Some(target)) = (self.jgl_sprite, target.jgl_buffer) else {
			return 7;
		};
		if self.path.is_some() {
			return deferred(self, owner, dest, x, y, 0, false);
		}
		let es = owner.es();
		let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
		JglSystem::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
		JglSystem::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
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
		JglSystem::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
		0
	}

	#[expect(clippy::too_many_arguments)]
	pub fn draw_civ3_units_scaled(
		&mut self,
		es: &mut EngineState,
		under: Option<&Buffer>,
		onto: Option<&Buffer>,
		x: u32,
		y: u32,
		sx: u32,
		sy: u32,
		den: u32,
		mode: &[u16],
		pal: Option<Civ3PaletteRef>,
	) -> u32 {
		let Some(under) = under else {
			return 0x10;
		};
		let (Some(graphics), Some(from)) = (self.jgl_sprite, under.jgl_buffer) else {
			return 7;
		};
		let (mut oldx, mut oldy, mut oldden) = (0, 0, 0);
		let (ox, oy) = (self.origin_x, self.origin_y);
		JglSystem::get_sprite_scale(&es.jgl_state, &mut oldx, &mut oldy, &mut oldden);
		JglSystem::set_sprite_scale(&mut es.jgl_state, sx, sy, den);
		self.origin_x = scaled_origin(ox, sx, den) as i32;
		self.origin_y = scaled_origin(oy, sy, den) as i32;
		let target = onto.expect("a surface to draw onto").jgl_buffer;
		let colours = palette(es, pal);
		let (jgl, mut global) = jgl_and_global(es);
		let result = JglSprite::draw_civ3_units_scaled(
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
		JglSystem::set_sprite_scale(&mut es.jgl_state, oldx, oldy, oldden);
		result
	}
}

impl FlicSprite {
	/// The constructor: its vtable, its sprite's, no FLC and direction -1.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(FLIC_SPRITE_VTABLE),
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
	pub fn close(&mut self, es: &mut EngineState) {
		self.flc = None;
		self.chunk = None;
		self.frame = 0;
		self.direction = -1;
		if let Some(mut cache) = self.cache.take() {
			for sprite in cache.iter_mut().rev() {
				sprite.destruct(es);
			}
		}
		self.sprite.close(es);
	}

	/// Its sprite where it has an FLC (the original returns its address).
	pub fn current_sprite(&mut self) -> Option<&mut Sprite> {
		self.flc.is_some().then_some(&mut self.sprite)
	}

	/// Its FLC's frame `frame` of `direction` decoded into its sprite (the
	/// first of them into its cache's sprite `target`, if given): whether it
	/// has an FLC and the FLC a header (the original returns its sprite's
	/// address, or 0).
	pub fn seek_anim(
		&mut self,
		es: &mut EngineState,
		direction: u32,
		frame: u32,
		target: Option<u32>,
	) -> bool {
		match self.flc {
			Some(flc) => FlicAnim::seek_anim(es, flc, direction, frame, self, target),
			None => false,
		}
	}

	/// `flc` attached: its sprite made of the header's size and origin, with
	/// the FLC's palette or the default, and with `cache` a sprite of each
	/// direction (of the mask's) holding its first frame; then the first
	/// frame of direction 0 decoded. 0x10 without an FLC, 7 without its
	/// data, the sprites' errors, or whether a decode found no header.
	pub fn init(&mut self, es: &mut EngineState, flc: Option<FlicAnimRef>, cache: u32) -> u32 {
		let Some(flc) = flc else {
			return 0x10;
		};
		if es.flcs[flc].data.is_none() {
			return 7;
		}
		self.close(es);
		self.flc = Some(flc);
		let header = FlicAnim::header_of(es, flc);
		let (width, height) = (u32::from(header.width), u32::from(header.height));
		let result = self.sprite.create_blank_8(es, width, height);
		if result != 0 {
			self.close(es);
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
				let made = frame.create_blank_8(es, width, height);
				if made != 0 {
					self.close(es);
					return made;
				}
				frame.origin_x = i32::from(header.left);
				frame.origin_y = i32::from(header.top);
				frame.width = i32::from(header.sprite_width);
				frame.height = i32::from(header.sprite_height);
				if !self.seek_anim(es, i, 0xffff_ffff, Some(i)) {
					return 1;
				}
			}
		}
		u32::from(!self.seek_anim(es, 0, 0xffff_ffff, None))
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn constructed() {
		let s = Sprite::new();
		assert_eq!(s.vtable, civ3_base::vtable!(SPRITE_VTABLE));
		let p = FlicSprite::new();
		assert_eq!((p.direction, p.frame, p.sprite.vtable), (-1, 0, s.vtable));
		assert_eq!(scaled_origin(-6, 3, 2), -9i32 as u32);
	}
}
