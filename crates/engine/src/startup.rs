//! jgl's load and release, and the engine's interface's start and end. The
//! engine's start, end and cursor are the interface's
//! (`civ3_ui::engine::engine_start`), as is `Window::set_default_focus`; the small
//! statics are `engine_statics`'s.

use civ3_jgl::graphsy::{EventSink, JglSystem, JglSystemRef, get_graphsy_object_ptr};
use civ3_jgl::object::Holders;
use civ3_jgl::state::JglState;

pub use crate::engine_statics::{
	direct_draw_release_clipper, direct_draw_shutdown, file_window_title_free,
	file_window_title_load, language_set, screen_depth, screen_pixel_format,
	sprite_temporary_construct, sprite_temporary_destroy, sprite_temporary_initialize,
	sprite_temporary_register, unread_dword_initialize,
};
use crate::pcx::{Buffer, BufferOwner};
use crate::regions::WindowId;
use crate::state::EngineState;

/// The graphics object (`jgl`, the engine state's) released, which deletes
/// every jgl object still made, and forgotten. 0. jgl's deletes clear their
/// holders' pointers, which `holders` finds: the engine's fonts, sprites
/// and palettes and the interface's surfaces, which its caller lends apart
/// from the engine state's graphics object and jgl state.
pub fn engine_release_jgl(
	jgl: &mut Option<JglSystemRef>,
	jgl_state: &mut JglState,
	holders: &mut dyn Holders,
) {
	if jgl.is_some() {
		JglSystem::cleanup_system(jgl_state, holders);
	}
	*jgl = None;
}

/// WinMain (0x0056c30b) requests the linked JGL implementation by name:
/// the graphics object, kept as `EngineState::jgl`, or none. jgl's Get
/// Object always makes the library object, so the original's release
/// where it gives none is never reached here.
pub fn engine_load_jgl(es: &mut EngineState, path: Option<&[u8]>) -> Option<JglSystemRef> {
	path?;
	let graphics = get_graphsy_object_ptr(&mut es.jgl_state);
	es.jgl = graphics;
	graphics
}

/// The graphics object (`graphics`, the engine state's) shut down, which
/// releases the screen surface (the interface's) through `sink`. 0.
pub fn engine_ui_shutdown(graphics: Option<JglSystemRef>, sink: &mut dyn EventSink) {
	if let Some(graphics) = graphics {
		JglSystem::close_app(sink, graphics);
	}
}

/// The current root for engine input (Window::set_default_focus, 0x00607260): the modal
/// windows (`modal_windows` of the game's context, the interface's)
/// cleared. Its temporary surface's region-table destructors flush the
/// timers' messages through `owner` even with no active timer: an empty
/// drawing surface still pumps events, which keeps the original's
/// lifetime.
pub fn engine_ui_init<O: BufferOwner>(
	owner: &mut O,
	modal_windows: impl FnOnce(&mut O) -> &mut [Option<WindowId>; 4],
) {
	let mut temporary = Buffer::new(owner);
	for window in modal_windows(owner).iter_mut() {
		*window = None;
	}
	temporary.destruct(owner);
}

/// The engine's holders of jgl's objects as graphsy's release finds them
/// (`engine_release_jgl`): its fonts and palettes, by the identities they
/// give their jgl objects. Its surfaces and sprites give one identity for
/// all (`pcx::SURFACE_HOLDER`, `flc::sprite_holder`) and find their jgl
/// objects gone where they next look, so none is found for them.
pub struct EngineHolders<'a> {
	pub fonts: &'a mut civ3_base::Arena<crate::drawing::Font>,
	pub palettes: &'a mut civ3_base::Arena<crate::flc::Civ3Palette>,
	/// The palette whose holder the last `palette_holder` found.
	found: Option<crate::flc::Civ3PaletteRef>,
}

impl<'a> EngineHolders<'a> {
	pub fn new(
		fonts: &'a mut civ3_base::Arena<crate::drawing::Font>,
		palettes: &'a mut civ3_base::Arena<crate::flc::Civ3Palette>,
	) -> Self {
		Self {
			fonts,
			palettes,
			found: None,
		}
	}
}

impl civ3_jgl::palette::PaletteHolder for EngineHolders<'_> {
	fn make_palette(&mut self, _jgl: &mut JglState) {
		unreachable!("graphsy's release makes no palette")
	}
	fn jgl_palette(&mut self) -> &mut Option<civ3_jgl::palette::JglPaletteRef> {
		let palette = self.found.expect("a found palette holder");
		&mut self.palettes[palette].jgl_palette
	}
}

impl Holders for EngineHolders<'_> {
	fn engine_surface(
		&mut self,
		_id: civ3_jgl::surface::EngineBufferId,
	) -> Option<&mut dyn civ3_jgl::surface::EngineBuffer> {
		None
	}
	fn palette_holder(
		&mut self,
		id: civ3_jgl::palette::PaletteHolderId,
	) -> Option<&mut dyn civ3_jgl::palette::PaletteHolder> {
		let palette = id.cast::<crate::flc::Civ3Palette>();
		if !self.palettes.contains(palette) {
			return None;
		}
		self.found = Some(palette);
		Some(self)
	}
	fn font_holder(
		&mut self,
		id: civ3_jgl::font::FontHolderId,
	) -> Option<&mut Option<civ3_jgl::font::JglFontRef>> {
		self.fonts.get_mut(id.cast()).map(|font| &mut font.jgl_font)
	}
	fn sprite_holder(
		&mut self,
		_id: civ3_jgl::sprite::SpriteHolderId,
	) -> Option<&mut Option<civ3_jgl::sprite::JglSpriteRef>> {
		None
	}
}
