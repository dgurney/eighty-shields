//! The surface the art loaders read a PCX into, again only where its path
//! changed, and slice into sprites.

use civ3_base::FixedString;
use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::text::cstr;
use civ3_engine::flc::{Civ3PaletteRef, Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_game::scenario::Scenario;

use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

/// lstrcpynA's copy of an art's line: up to 0x103 bytes and a NUL, the
/// bytes past it left as they were.
pub fn copy_art_line(destination: &mut FixedString<0x104>, source: &[u8]) {
	destination.assign_capped(cstr::view(source), FixedString::<0x104>::CAPACITY);
}

/// An art loader's surface: a surface of its frame, constructed with it
/// and destroyed as it ends (`end`).
pub struct Art {
	surface: Buffer,
}

impl Art {
	pub fn new(cx: &mut UiCx<'_>) -> Self {
		Self {
			surface: Buffer::new(cx),
		}
	}

	/// Its surface's destructor, where the loader's frame ends.
	pub fn end(mut self, cx: &mut UiCx<'_>) {
		self.surface.destruct(cx);
	}

	/// The surface itself.
	pub fn surface(&mut self) -> &mut Buffer {
		&mut self.surface
	}

	/// `name` as the scenario resolves it, a fatal error where it finds
	/// none.
	pub fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
		Scenario::resolve(&mut cx.rules(), name, true).to_vec()
	}

	/// Whether `path` is not the one `loaded` keeps, which then keeps it.
	pub fn changed(path: &[u8], loaded: &mut FixedString<0x104>) -> bool {
		if same_ignoring_case(cstr::view(path), loaded.view()) {
			return false;
		}
		loaded.assign(cstr::view(path));
		true
	}

	/// The PCX at `path` read into the surface with a palette of the
	/// engine's list: the reader's result.
	pub fn read(&mut self, cx: &mut UiCx<'_>, path: &[u8]) -> u32 {
		self.surface
			.load_pcx(cx, cstr::view(path), None, 0, 0x100, Buffer::FROM_LIST)
	}

	/// Replace colour 0xfd with the transparent palette index, 0xff.
	pub fn transparent(&mut self, cx: &mut UiCx<'_>) {
		self.surface.change_color(cx.es, 0xfd, 0xff);
	}

	pub fn width(&self, cx: &UiCx<'_>) -> i32 {
		self.surface
			.jgl_buffer
			.map_or(0, |jgl| cx.es.jgl_state.surfaces[jgl].width() as i32)
	}

	pub fn height(&self, cx: &UiCx<'_>) -> i32 {
		self.surface
			.jgl_buffer
			.map_or(0, |jgl| cx.es.jgl_state.surfaces[jgl].height() as i32)
	}

	/// `sprite` cut from the rectangle at (x, y), `w` by `h`, trimmed where
	/// `trim` is set.
	#[allow(clippy::too_many_arguments)]
	pub fn cut(
		&mut self,
		cx: &mut UiCx<'_>,
		sprite: SpriteRef,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
		trim: u32,
	) {
		cut_from(cx, sprite, &self.surface, x, y, w, h, 1, trim);
	}

	/// Its jgl surface released.
	pub fn release(&mut self, cx: &mut UiCx<'_>) {
		self.surface.close(cx.es);
	}
}

/// `Sprite::extract` of the sprite in the engine's arena.
#[allow(clippy::too_many_arguments)]
pub(crate) fn cut_from(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	surface: &Buffer,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
	flags: u32,
	trim: u32,
) -> u32 {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	let result = lent.extract(cx.es, Some(surface), x, y, w, h, flags, trim);
	cx.es.sprites[sprite] = lent;
	result
}

/// `Sprite::extract_private_palette` of the sprite in the engine's arena.
#[allow(clippy::too_many_arguments)]
pub(crate) fn copy_from(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	surface: &mut Buffer,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
	flags: u32,
	trim: u32,
) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.extract_private_palette(cx.es, Some(surface), x, y, w, h, flags, trim);
	cx.es.sprites[sprite] = lent;
}

/// The sprite of the engine's arena drawn on the surface at `at` (its
/// `draw`): lent out of the arena for the draw.
pub(crate) fn draw_sprite(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	at: SurfaceAt,
	x: u32,
	y: u32,
	palette: Option<Civ3PaletteRef>,
) -> u32 {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	let result = draw_held(cx, &mut lent, at, x, y, palette);
	cx.es.sprites[sprite] = lent;
	result
}

/// A sprite of its holder's (lent by it) drawn on the surface at `at`.
pub(crate) fn draw_held(
	cx: &mut UiCx<'_>,
	sprite: &mut Sprite,
	at: SurfaceAt,
	x: u32,
	y: u32,
	palette: Option<Civ3PaletteRef>,
) -> u32 {
	cx.with_surface(at, |calls, s| sprite.draw(calls, Some(s), x, y, palette))
}

/// `Sprite::close` of the sprite in the engine's arena.
pub(crate) fn release_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.close(cx.es);
	cx.es.sprites[sprite] = lent;
}

/// The destructor of the sprite in the engine's arena, which stays there
/// as its holder's storage.
pub(crate) fn destruct_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite] = lent;
}
