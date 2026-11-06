// The engine's start and shutdown (docs/re/engine-windows.md, "Start and
// shutdown"): jgl loaded and its window made, then the subsystems that the
// start's flags ask for, each of which can fail the start with its code;
// and the shutdown, which releases them all whatever was started. The
// cursor's static sprite, which a start option would load, lives with them.
#include "civ3/override.h"
#include "platform/input.h"

CIV3_HAND_WRITTEN(engine_load_jgl);
CIV3_HAND_WRITTEN(engine_release_jgl);
CIV3_HAND_WRITTEN(engine_ui_init);
CIV3_HAND_WRITTEN(engine_ui_shutdown);
CIV3_HAND_WRITTEN(engine_shutdown);
CIV3_HAND_WRITTEN(engine_cursor_metrics);
CIV3_HAND_WRITTEN(palette_manager_init);
CIV3_HAND_WRITTEN(palette_manager_shutdown);
CIV3_HAND_WRITTEN(palette_make);
CIV3_HAND_WRITTEN(palette_present);
CIV3_HAND_WRITTEN(fonts_initialize);
CIV3_HAND_WRITTEN(fonts_shutdown);
CIV3_HAND_WRITTEN(timer_system_init);
CIV3_HAND_WRITTEN(timer_system_shutdown);
CIV3_HAND_WRITTEN(engine_zero);
CIV3_HAND_WRITTEN(debug_trace);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(engine_cursor_sprite_release);
CIV3_HAND_WRITTEN(engine_cursor_sprite_construct);
CIV3_HAND_WRITTEN(engine_cursor_sprite_at_exit);
CIV3_RECOMPILED(button_set_default_fonts);
CIV3_RECOMPILED(engine_file_labels_init);
CIV3_RECOMPILED(engine_file_labels_shutdown);
CIV3_RECOMPILED(engine_video_shutdown);
CIV3_RECOMPILED(engine_radio_sprites_shutdown);
CIV3_RECOMPILED(engine_check_sprites_shutdown);
CIV3_RECOMPILED(engine_dialog_defaults_shutdown);
CIV3_RECOMPILED(engine_string_pool_shutdown);

namespace {

// The start's flags that the game passes, its only caller's constant
// 0x9a87 (0x0056c30b): jgl's window, the interface, the palettes, the
// engine's state, the fonts, the file dialog's labels, the cursor's
// metrics and the timers. The other options' subsystems (radio and check
// boxes' sprites, the dialogs' defaults, the cursor's sprite, the sine
// table, the string pool) are never started, though the shutdown releases
// them (docs/re/engine-windows.md).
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
CIV3_CDECL(engine_start) {
	const uint32_t path = A(0), title = A(1), flags = A(2), resource = A(3);
	rc::wr32(c.mem, civ3::globals::engine_start_flags, flags);
	const uint32_t jgl = civ3::call(c, civ3_engine_load_jgl, {path});
	rc::wr32(c.mem, civ3::globals::jgl, jgl);
	if (!jgl) return 0x19;
	if (flags & jgl_window) {
		const uint32_t result = civ3::call_virtual(c, jgl, 4,
			{civ3::globals::window_jgl_hook, title, civ3::globals::window_screen_surface, resource});
		if (result) {
			civ3::call(c, civ3_engine_shutdown);
			return result;
		}
	}
	if (flags & interface) {
		if (const uint32_t result = civ3::call(c, civ3_engine_ui_init, {title, 1})) return result;
	}
	if (flags & palettes) {
		civ3::call(c, civ3_palette_manager_init, {0});
		rc::wr32(c.mem, civ3::globals::default_palette, civ3::globals::palette_primary);
		civ3::call_method(c, civ3_palette_make, civ3::globals::palette_primary);
		civ3::call_method(c, civ3_palette_present, civ3::globals::palette_primary);
	}
	if (flags & engine_state) {
		if (const uint32_t result = civ3::call(c, civ3_engine_zero)) return result;
	}
	if (flags & fonts) {
		if (const uint32_t result = civ3::call(c, civ3_fonts_initialize, {civ3::globals::font_global})) return result;
		civ3::call(c, civ3_button_set_default_fonts, {civ3::globals::font_global, 0, 0});
		rc::wr32(c.mem, civ3::globals::window_resource_defaults + 4, rc::rd32(c.mem, civ3::globals::default_font));
	}
	if (flags & file_labels) {
		if (const uint32_t result = civ3::call(c, civ3_engine_file_labels_init)) return result;
	}
	if (flags & cursor_metrics) {
		if (const uint32_t result = civ3::call(c, civ3_engine_cursor_metrics)) return result;
	}
	if (flags & timers) return civ3::call(c, civ3_timer_system_init);
	return 0;
}

// Every subsystem released, started or not, jgl last.
CIV3_CDECL(engine_shutdown) {
	civ3::call(c, civ3_engine_video_shutdown);
	civ3::call(c, civ3_timer_system_shutdown);
	civ3::call(c, civ3_debug_trace);
	civ3::call(c, civ3_debug_trace);
	civ3::call(c, civ3_engine_radio_sprites_shutdown);
	civ3::call(c, civ3_engine_check_sprites_shutdown);
	civ3::call(c, civ3_fonts_shutdown);
	civ3::call(c, civ3_engine_cursor_sprite_release);
	civ3::call(c, civ3_engine_file_labels_shutdown);
	civ3::call(c, civ3_engine_dialog_defaults_shutdown);
	civ3::call(c, civ3_debug_trace);
	civ3::call(c, civ3_engine_ui_shutdown);
	civ3::call(c, civ3_palette_manager_shutdown);
	civ3::call_method(c, civ3_engine_string_pool_shutdown, civ3::globals::text_buffer);
	return civ3::call(c, civ3_engine_release_jgl);
}

// The system cursor's size (SM_CXCURSOR, SM_CYCURSOR), kept for the
// engine's cursor. 0.
CIV3_CDECL(engine_cursor_metrics) {
	rc::wr32(c.mem, civ3::globals::engine_cursor_width, platform::input::metric(c, 13));
	rc::wr32(c.mem, civ3::globals::engine_cursor_height, platform::input::metric(c, 14));
	return 0;
}

// The cursor's static sprite: constructed by the C runtime's initializers,
// with its release registered at exit; released at shutdown too.
CIV3_CDECL(engine_cursor_sprite_release) {
	return civ3::call_method(c, civ3_sprite_release, civ3::globals::engine_cursor_sprite);
}

CIV3_CDECL(engine_cursor_sprite_construct) {
	return civ3::call_method(c, civ3_sprite_construct, civ3::globals::engine_cursor_sprite);
}

// Its destructor, run once at exit: the sprite's vtable put back, then the
// release.
CIV3_CDECL(engine_cursor_sprite_destroy) {
	const uint8_t guard = rc::rd8(c.mem, civ3::globals::engine_cursor_sprite_guard);
	if (guard & 1) return c.eax;
	rc::wr32(c.mem, civ3::globals::engine_cursor_sprite, civ3::globals::sprite_vtable);
	rc::wr8(c.mem, civ3::globals::engine_cursor_sprite_guard, guard | 1);
	return civ3::call_method(c, civ3_sprite_release, civ3::globals::engine_cursor_sprite);
}

CIV3_CDECL(engine_cursor_sprite_at_exit) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_cursor_sprite_destroy});
}

// The C runtime's initializer of the sprite (its __xc entry at 0x006803c0).
CIV3_CDECL(engine_cursor_sprite_init) {
	civ3::call(c, civ3_engine_cursor_sprite_construct);
	return civ3::call(c, civ3_engine_cursor_sprite_at_exit);
}
