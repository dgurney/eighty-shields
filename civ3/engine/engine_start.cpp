// The engine's start and shutdown: jgl loaded and its window made, then the
// subsystems that the start's flags ask for, each of which can fail the
// start with its code; and the shutdown, which releases them all whatever
// was started. The cursor's static sprite, which a start option would load,
// lives with them.
#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/engine/files.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/window_defaults.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/palette_list.h"
#include "civ3/engine/native/radio_sprites.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_sprites_load.h"
#include "civ3/engine/native/engine_start.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/startup.h"
#include "civ3/engine/native/timer.h"
#include "civ3/guest/override.h"
#include "platform/input.h"

namespace {

CIV3_GLOBAL(engine_start_flags, engine_start_flags, uint32_t);
CIV3_GLOBAL(global_font, font_global, civ3::DrawingFont);
CIV3_GLOBAL(window_resources, window_resource_defaults, civ3::WindowResourceDefaults);
CIV3_GLOBAL(engine_cursor_width, engine_cursor_width, uint32_t);
CIV3_GLOBAL(engine_cursor_height, engine_cursor_height, uint32_t);
CIV3_GLOBAL(engine_cursor_sprite, engine_cursor_sprite, civ3::Sprite);
CIV3_GLOBAL(engine_cursor_sprite_guard, engine_cursor_sprite_guard, uint8_t);

// The start's flags that the game passes, its only caller's constant
// 0x9a87 (0x0056c30b): jgl's window, the interface, the palettes, the
// engine's state, the fonts, the file dialog's labels, the cursor's
// metrics and the timers. The other options' subsystems (radio and check
// boxes' sprites, the dialogs' defaults, the cursor's sprite, the sine
// table, the string pool) are never started, though the shutdown releases
// them.
enum Flag : uint32_t {
	interface = 0x1,
	palettes = 0x2,
	engine_state = 0x4,
	fonts = 0x80,
	file_labels = 0x200,
	cursor_metrics = 0x800,
	timers = 0x1000,
	jgl_window = 0x8000,
};

} // namespace

// The engine started with jgl from `path` and the window of `title`:
// 0, or the failing step's code (0x19 without jgl).
uint32_t civ3::engine::engine_start(gaddr<const char> path, gaddr<const char> title, uint32_t flags, uint32_t resource) {
	engine_start_flags() = flags;
	const civ3::engine::WindowGraphics jgl = civ3::engine::engine_load_jgl(path);
	civ3::engine::window_graphics() = jgl;
	if (!jgl) return 0x19;
	if (flags & jgl_window) {
		const uint32_t result = jgl.initialize(civ3::engine::window_event_sink(), title, civ3::engine::screen_surface(), resource);
		if (result) {
			civ3::engine::engine_shutdown();
			return result;
		}
	}
	if (flags & interface) {
		if (const uint32_t result = engine_ui_init()) return result;
	}
	if (flags & palettes) {
		palette_manager_init();
		default_palette_ptr() = primary_palette();
		civ3::engine::palette_make(primary_palette());
		civ3::engine::palette_present(primary_palette());
	}
	if (flags & engine_state) {
		if (const uint32_t result = engine_zero()) return result;
	}
	if (flags & fonts) {
		if (const uint32_t result = civ3::engine::fonts_initialize(global_font())) return result;
		ui::button_set_default_fonts(global_font(), gaddr<DrawingFont>{}, gaddr<DrawingFont>{});
		window_resources().title_font() = default_font_ptr().get();
	}
	if (flags & file_labels) {
		if (const uint32_t result = civ3::engine::file_window_title_load()) return result;
	}
	if (flags & cursor_metrics) {
		if (const uint32_t result = civ3::engine::engine_cursor_metrics()) return result;
	}
	if (flags & timers) return civ3::engine::timer_system_init();
	return 0;
}

// Every subsystem released, started or not, jgl last.
uint32_t civ3::engine::engine_shutdown() {
	civ3::engine::direct_draw_shutdown();
	civ3::engine::timer_system_shutdown();
	civ3::engine::debug_trace();
	civ3::engine::debug_trace();
	civ3::engine::engine_radio_sprites_shutdown();
	civ3::engine::text_sprites_release();
	civ3::engine::fonts_shutdown();
	civ3::engine::engine_cursor_sprite_release();
	civ3::engine::file_window_title_free();
	ui::popup_defaults_release();
	civ3::engine::debug_trace();
	civ3::engine::engine_ui_shutdown();
	civ3::engine::palette_manager_shutdown();
	string_pool_clear(civ3::the_text_buffer());
	return civ3::engine::engine_release_jgl();
}
// The system cursor's size (SM_CXCURSOR, SM_CYCURSOR), kept for the
// engine's cursor. 0.
uint32_t civ3::engine::engine_cursor_metrics() {
	engine_cursor_width() = platform::input::metric(13);
	engine_cursor_height() = platform::input::metric(14);
	return 0;
}
// The cursor's static sprite: constructed by the C runtime's initializers,
// with its release registered at exit; released at shutdown too.
void civ3::engine::engine_cursor_sprite_release() {
	civ3::engine::sprite_release(engine_cursor_sprite());
}
civ3::Sprite civ3::engine::engine_cursor_sprite_construct() {
	return civ3::engine::sprite_construct(engine_cursor_sprite());
}
// Its destructor, run once at exit: the sprite's vtable put back, then the
// release.
void civ3::engine::engine_cursor_sprite_destroy() {
	const uint8_t guard = engine_cursor_sprite_guard();
	if (guard & 1) return;
	engine_cursor_sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	engine_cursor_sprite_guard() = guard | 1;
	sprite_release(engine_cursor_sprite());
}
uint32_t civ3::engine::engine_cursor_sprite_at_exit() {
	return platform::lifetime::on_exit(&engine_cursor_sprite_destroy);
}
// The C runtime's initializer of the sprite (its __xc entry at 0x006803c0).
uint32_t civ3::engine::engine_cursor_sprite_init() {
	civ3::engine::engine_cursor_sprite_construct();
	return civ3::engine::engine_cursor_sprite_at_exit();
}
