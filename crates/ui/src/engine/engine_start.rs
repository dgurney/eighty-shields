//! The engine's start and shutdown: jgl loaded and its window made, then
//! the subsystems that the start's flags ask for, each of which can fail
//! the start with its code; and the shutdown, which releases them all
//! whatever was started. The cursor's static sprite, which a start option
//! would load, lives with them.

use civ3_base::text::cstr;
use civ3_engine::debug_trace::debug_trace;
use civ3_engine::engine_statics::{
	direct_draw_shutdown, file_window_title_free, file_window_title_load,
};
use civ3_engine::flc::{Palette, Sprite};
use civ3_engine::graphics::palette_list::{palette_manager_init, palette_manager_shutdown};
use civ3_engine::graphics::radio_sprites::engine_radio_sprites_shutdown;
use civ3_engine::startup::{
	EngineHolders, engine_load_jgl, engine_release_jgl, engine_ui_init, engine_ui_shutdown,
};
use civ3_engine::text::fonts::{fonts_initialize, fonts_shutdown};
use civ3_engine::text::text_sprites_load::text_sprites_release;
use civ3_engine::timer::{timer_system_init, timer_system_shutdown};
use civ3_jgl::graphsy::Graphsy;
use civ3_jgl::surface::EngineSurfaceId;

use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::state::UiCx;

/// The start's flags that the game passes, its only caller's constant
/// 0x9a87 (0x0056c30b): jgl's window, the interface, the palettes, the
/// engine's state, the fonts, the file dialog's labels, the cursor's
/// metrics and the timers. The other options' subsystems (radio and check
/// boxes' sprites, the dialogs' defaults, the cursor's sprite, the sine
/// table, the string pool) are never started, though the shutdown releases
/// them.
mod flag {
	pub const interface: u32 = 0x1;
	pub const palettes: u32 = 0x2;
	pub const engine_state: u32 = 0x4;
	pub const fonts: u32 = 0x80;
	pub const file_labels: u32 = 0x200;
	pub const cursor_metrics: u32 = 0x800;
	pub const timers: u32 = 0x1000;
	pub const jgl_window: u32 = 0x8000;
}

/// The system cursor's width and height (GetSystemMetrics(13) and (14)),
/// as the host gives them.
const cursor_size: u32 = 32;

/// The engine started with jgl from `path` and the window of `title`: 0,
/// or the failing step's code (0x19 without jgl).
pub fn engine_start(
	cx: &mut UiCx<'_>,
	path: Option<&[u8]>,
	title: &[u8],
	flags: u32,
	resource: u32,
) -> u32 {
	cx.ui.engine_start_flags = flags;
	let Some(jgl) = engine_load_jgl(cx.es, path) else {
		return 0x19;
	};
	if flags & flag::jgl_window != 0 {
		let screen: EngineSurfaceId = cx.ui.window_screen_surface.cast();
		let result = Graphsy::initialize(cx, jgl, cstr::view(title), Some(screen), resource);
		if result != 0 {
			engine_shutdown(cx);
			return result;
		}
	}
	if flags & flag::interface != 0 {
		let result = engine_ui_init(cx, |cx| &mut cx.ui.modal_windows);
		if result != 0 {
			return result;
		}
	}
	if flags & flag::palettes != 0 {
		palette_manager_init(cx.es);
		let primary = cx.es.palette_primary;
		cx.es.default_palette = Some(primary);
		Palette::make_palette(cx.es, primary);
		Palette::present(cx.es, primary);
	}
	if flags & flag::engine_state != 0 {
		let result = civ3_engine::audio_helpers::engine_zero();
		if result != 0 {
			return result;
		}
	}
	if flags & flag::fonts != 0 {
		let global = cx.es.font_global;
		let result = fonts_initialize(cx.es, Some(global));
		if result != 0 {
			return result;
		}
		crate::controls::button_input::button_set_default_fonts(cx, Some(global), None, None);
		cx.ui.window_resource_defaults.title_font = cx.es.default_font;
	}
	if flags & flag::file_labels != 0 {
		let result = file_window_title_load(cx.es);
		if result != 0 {
			return result;
		}
	}
	if flags & flag::cursor_metrics != 0 {
		let result = engine_cursor_metrics(cx);
		if result != 0 {
			return result;
		}
	}
	if flags & flag::timers != 0 {
		return timer_system_init(cx.es);
	}
	0
}

/// Every subsystem released, started or not, jgl last.
pub fn engine_shutdown(cx: &mut UiCx<'_>) -> u32 {
	direct_draw_shutdown(cx.es);
	timer_system_shutdown(cx.es);
	debug_trace();
	debug_trace();
	engine_radio_sprites_shutdown(cx.es);
	text_sprites_release(cx.es);
	fonts_shutdown(cx.es);
	engine_cursor_sprite_release(cx);
	file_window_title_free(cx.es);
	crate::popup::popup_setters::popup_defaults_release(cx);
	debug_trace();
	let graphics = cx.es.window_graphics();
	engine_ui_shutdown(graphics, cx);
	palette_manager_shutdown(cx.es);
	cx.es.text_buffer.clear();
	let es = &mut *cx.es;
	let mut holders = EngineHolders::new(&mut es.fonts, &mut es.palettes);
	engine_release_jgl(&mut es.jgl, &mut es.jgl_state, &mut holders)
}

/// (0x006340d0) The system cursor's width and height, kept for the
/// engine's cursor. 0.
pub fn engine_cursor_metrics(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.engine_cursor_width = cursor_size;
	cx.ui.engine_cursor_height = cursor_size;
	0
}

/// The cursor's static sprite released, at the shutdown.
pub fn engine_cursor_sprite_release(cx: &mut UiCx<'_>) {
	let sprite = cx.ui.engine_cursor_sprite;
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, s| {
			s.release(civ3_engine::pcx::SurfaceOwner::es(calls));
		});
	});
}

/// The cursor's static sprite constructed by the C runtime's initializers.
pub fn engine_cursor_sprite_construct(cx: &mut UiCx<'_>) -> civ3_engine::flc::SpriteRef {
	let sprite = cx.ui.engine_cursor_sprite;
	cx.es.sprites[sprite] = Sprite::new();
	sprite
}

/// Its destructor, run once at exit: the sprite's class put back, then the
/// release.
pub fn engine_cursor_sprite_destroy(cx: &mut UiCx<'_>) {
	let guard = cx.ui.engine_cursor_sprite_guard;
	if guard & 1 != 0 {
		return;
	}
	cx.ui.engine_cursor_sprite_guard = guard | 1;
	let sprite = cx.ui.engine_cursor_sprite;
	cx.es.sprites[sprite].vtable = civ3_base::vtable!(sprite_vtable);
	engine_cursor_sprite_release(cx);
}

pub fn engine_cursor_sprite_at_exit(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::engine_cursor_sprite_destroy)
}

/// The C runtime's initializer of the sprite (its __xc entry at
/// 0x006803c0).
pub fn engine_cursor_sprite_init(cx: &mut UiCx<'_>) -> u32 {
	engine_cursor_sprite_construct(cx);
	engine_cursor_sprite_at_exit(cx)
}
