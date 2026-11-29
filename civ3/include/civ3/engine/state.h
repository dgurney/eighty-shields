// The engine's state shared across files and layers.
#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/frame.h"
#include "civ3/engine/image_strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/text_layout.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_defaults.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/image_strings.h"

namespace civ3 {

// A button's art as a new button takes it: its states' fills, then its
// nine frame pieces' sprites by state (Button's state_fills and
// piece_sprites).
struct ButtonArtLayout {
	gaddr<SurfaceFrame> state_fills[3];
	gaddr<Sprite> piece_sprites[9][3];
};
struct ButtonArt : View<ButtonArt, ButtonArtLayout> {
	using View::View;
	CIV3_FIELDS(state_fills, piece_sprites)
};

// One object, zero-filled before the game starts; each member is named after
// its original symbol and registered under its address.
struct EngineState {
	embed<SnippetLink> text_param_links[snippet_state::text_count];
	embed<SnippetList> text_param_lists[snippet_state::text_count];
	int32_t text_param_default_gender;
	int32_t text_param_default_plural;
	uint32_t language;
	storage_t<TextReader> text_reader;
	storage_t<StringPool> text_buffer;
	FixedString<0x1000> temp_str;
	gaddr<Palette> default_palette;
	gaddr<struct DrawingFont> default_font;
	uint32_t surface_creating;
	storage_t<Palette> palette_primary;
	storage_t<PaletteList> palette_list;
	storage_t<SoundDevice> sound_wave_manager;
	storage_t<SoundDevice> sound_midi_manager;
	storage_t<SoundDevice> sound_input_manager;
	gaddr<JglObject> jgl;
	uint32_t color_key;
	storage_t<DrawingFont> font_global;
	uint8_t key_swallowed;
	gaddr<Arena> object_arena;
	storage_t<LineRenderer> opengl_renderer;
	storage_t<Surface> sprite_temporary_surface;
	uint32_t text_back_color;
	uint32_t unit_art_mirror[8];
	gaddr<DwordList> unit_art_palettes;
	gaddr<DwordList> unit_art_sheets;
	storage_t<WindowHookDefaults> window_hook_defaults;
	storage_t<WindowResourceDefaults> window_resource_defaults;
	storage_t<WindowFrameDefaults> window_frame_settings;
	Code<void(gaddr<Form>, gaddr<const char>, Surface)> popup_background_hook;
	gaddr<char> prefs_value;
	storage_t<ButtonArt> button_art;
	uint32_t last_text_x;
	int32_t scroll_bar_width;
	int32_t unit_art_actions[19 * 9];
	int32_t unit_art_directions[19 * 9];
	gaddr<uint16_t> resource_shade;
	storage_t<TextFlow> text_flow;
	storage_t<UnitArt> unit_art;
	gaddr<Window> focus_lost;
	gaddr<Window> tooltip_owner;
	embed<Sprite> engine_check_box_sprites[3];
	uint32_t engine_pump_mask;
	storage_t<UiRect> window_capture_state;
	gaddr<Window> window_captured;
	gaddr<Window> window_host;
	uint32_t window_drawing_count;
	gaddr<Window> window_drawing_order[0x800 / sizeof(uint32_t)];
	storage_t<UiRect> window_pending_rectangle;
	gaddr<char> window_tooltip_text;
	gaddr<Sprite> window_cursor_sprite;
	int32_t window_cursor_x;
	int32_t window_cursor_y;
	uint32_t window_cursor_width;
	uint32_t window_cursor_height;
	storage_t<UiRect> window_cursor_dirty;
	storage_t<engine::WindowEventSink> window_jgl_hook;
	storage_t<Surface> window_pending_surface;
	storage_t<Surface> window_screen_surface;
	storage_t<engine::WindowSystemState> ui_defaults;
	gaddr<Window> modal_windows[4];
	gaddr<Window> modal_others[4];
	embed<Sprite> text_sprites[3];
	gaddr<Sprite> window_frame_defaults[11];
	gaddr<Palette> window_palette;
	int32_t window_root_count;
	gaddr<Window> window_roots[0x80];
	storage_t<engine::DebugWindow> debug_window;
	gaddr<const char> animation_kind_names[19];
	gaddr<const char> script_keywords[24];
	gaddr<const char> bic_in_tmp_name;
	gaddr<const char> bic_out_tmp_name;
	gaddr<const char> labels_file;
	gaddr<const char> script_file;
	FixedString<snippet_state::text_size> entered_text[snippet_state::text_count];
	storage_t<Palette> static_palette;
	gaddr<Palette> text_palette;
	uint32_t instance_mutex;
};
inline EngineState engine_state;

CIV3_SHARED(text_param_links, engine_state, text_param_links, embed<SnippetLink>[snippet_state::text_count]);
CIV3_SHARED(text_param_lists, engine_state, text_param_lists, embed<SnippetList>[snippet_state::text_count]);
CIV3_SHARED(text_param_default_gender, engine_state, text_param_default_gender, int32_t);
CIV3_SHARED(text_param_default_plural, engine_state, text_param_default_plural, int32_t);
CIV3_SHARED(language, engine_state, language, uint32_t);
CIV3_SHARED(the_text_reader, engine_state, text_reader, TextReader);
CIV3_SHARED(the_text_buffer, engine_state, text_buffer, StringPool);
CIV3_SHARED(temp_str, engine_state, temp_str, FixedString<0x1000>);
CIV3_SHARED(default_palette, engine_state, default_palette, gaddr<Palette>);
CIV3_SHARED(default_font, engine_state, default_font, gaddr<struct DrawingFont>);
CIV3_SHARED(surface_creating, engine_state, surface_creating, uint32_t);
CIV3_SHARED(primary_palette, engine_state, palette_primary, Palette);
CIV3_SHARED(the_palette_list, engine_state, palette_list, PaletteList);
CIV3_SHARED(the_sound_wave_manager, engine_state, sound_wave_manager, SoundDevice);
CIV3_SHARED(the_sound_midi_manager, engine_state, sound_midi_manager, SoundDevice);
CIV3_SHARED(the_sound_input_manager, engine_state, sound_input_manager, SoundDevice);
CIV3_SHARED(the_jgl, engine_state, jgl, gaddr<JglObject>);
CIV3_SHARED_INIT(color_key, engine_state, color_key, uint32_t, 0xff);
CIV3_SHARED(global_font, engine_state, font_global, DrawingFont);
CIV3_SHARED(key_swallowed, engine_state, key_swallowed, uint8_t);
CIV3_SHARED(object_arena, engine_state, object_arena, gaddr<Arena>);
CIV3_SHARED(the_line_renderer, engine_state, opengl_renderer, LineRenderer);
CIV3_SHARED(sprite_temporary_surface, engine_state, sprite_temporary_surface, Surface);
CIV3_SHARED_INIT(text_back_color, engine_state, text_back_color, uint32_t, 0xff);
CIV3_SHARED(unit_art_mirror, engine_state, unit_art_mirror, uint32_t[8]);
CIV3_SHARED(unit_art_palettes, engine_state, unit_art_palettes, gaddr<DwordList>);
CIV3_SHARED(unit_art_sheets, engine_state, unit_art_sheets, gaddr<DwordList>);
CIV3_SHARED(window_hook_defaults, engine_state, window_hook_defaults, WindowHookDefaults);
CIV3_SHARED(window_resources, engine_state, window_resource_defaults, WindowResourceDefaults);
CIV3_SHARED_INIT(window_frame_settings, engine_state, window_frame_settings, WindowFrameDefaults, {247, 24, {-1, 1, 1}, 8, -1, 7, 2});
CIV3_GLOBAL_PART(unknown_0074cedc, unknown_0074cedc, uint32_t, &(window_frame_settings().native().title_height));
CIV3_SHARED(popup_background_hook, engine_state, popup_background_hook, Code<void(gaddr<Form>, gaddr<const char>, Surface)>);
CIV3_SHARED(prefs_value, engine_state, prefs_value, gaddr<char>);
CIV3_SHARED(button_art, engine_state, button_art, ButtonArt);
CIV3_SHARED(last_text_x, engine_state, last_text_x, uint32_t);
CIV3_SHARED(scroll_bar_width, engine_state, scroll_bar_width, int32_t);
CIV3_SHARED(unit_art_actions, engine_state, unit_art_actions, int32_t[19 * 9]);
CIV3_SHARED(unit_art_directions, engine_state, unit_art_directions, int32_t[19 * 9]);
CIV3_SHARED(resource_shade, engine_state, resource_shade, gaddr<uint16_t>);
CIV3_SHARED(text_flow_state, engine_state, text_flow, TextFlow);
CIV3_GLOBAL_PART(text_flow_used, text_flow_used, int32_t, &(text_flow_state().native().used));
CIV3_SHARED(the_unit_art, engine_state, unit_art, UnitArt);
CIV3_GLOBAL_PART(player_palettes, player_palettes, gaddr<Palette>[32], &(the_unit_art().native().palettes));
CIV3_SHARED(focus_lost, engine_state, focus_lost, gaddr<Window>);
CIV3_SHARED(tooltip_owner, engine_state, tooltip_owner, gaddr<Window>);
CIV3_SHARED(the_static_palette, engine_state, static_palette, civ3::Palette);
CIV3_SHARED(text_palette, engine_state, text_palette, gaddr<civ3::Palette>);

} // namespace civ3

namespace civ3::engine {

CIV3_SHARED(engine_check_box_sprites, engine_state, engine_check_box_sprites, embed<Sprite>[3]);
CIV3_SHARED(engine_pump_mask, engine_state, engine_pump_mask, uint32_t);
CIV3_SHARED(capture_bounds, engine_state, window_capture_state, UiRect);
CIV3_SHARED(captured_window, engine_state, window_captured, gaddr<Window>);
CIV3_SHARED(host_window, engine_state, window_host, gaddr<Window>);
CIV3_SHARED(window_drawing_count, engine_state, window_drawing_count, uint32_t);
CIV3_SHARED(window_drawing_order, engine_state, window_drawing_order, gaddr<Window>[0x800 / sizeof(uint32_t)]);
CIV3_SHARED(tooltip_box, engine_state, window_pending_rectangle, UiRect);
CIV3_SHARED(tooltip_text, engine_state, window_tooltip_text, gaddr<char>);
CIV3_SHARED(window_cursor_sprite, engine_state, window_cursor_sprite, gaddr<Sprite>);
CIV3_SHARED(window_cursor_x, engine_state, window_cursor_x, int32_t);
CIV3_SHARED(window_cursor_y, engine_state, window_cursor_y, int32_t);
CIV3_SHARED(window_cursor_width, engine_state, window_cursor_width, uint32_t);
CIV3_SHARED(window_cursor_height, engine_state, window_cursor_height, uint32_t);
CIV3_SHARED(window_cursor_dirty, engine_state, window_cursor_dirty, UiRect);
CIV3_SHARED(window_event_sink, engine_state, window_jgl_hook, WindowEventSink);
CIV3_SHARED(pending_surface, engine_state, window_pending_surface, Surface);
CIV3_SHARED(screen_surface, engine_state, window_screen_surface, Surface);
CIV3_SHARED(window_system, engine_state, ui_defaults, WindowSystemState);
CIV3_GLOBAL_PART(engine_after_key_hook, engine_after_key_hook, Code<uint32_t()>, &(window_system().native().after_key));
CIV3_GLOBAL_PART(engine_key_hook, engine_key_hook, Code<void(uint32_t)>, &(window_system().native().key_hook));
CIV3_GLOBAL_PART(ok_click_hook, ok_click_hook, Code<void()>, &(window_system().native().ok_click));
CIV3_GLOBAL_PART(cancel_click_hook, cancel_click_hook, Code<void()>, &(window_system().native().cancel_click));
CIV3_GLOBAL_PART(button_hover_hook, button_hover_hook, Code<void()>, &(window_system().native().button_hover));
CIV3_GLOBAL_PART(engine_input_root, engine_input_root, gaddr<Window>, &(window_system().native().fallback_input));
CIV3_GLOBAL_PART(engine_left_down_callback, engine_left_down_callback, Code<uint32_t(uint32_t, uint32_t)>, &(window_system().native().left_press_callback));
CIV3_GLOBAL_PART(hovered_window, hovered_window, gaddr<Window>, &(window_system().native().hovered_window));
CIV3_GLOBAL_PART(hovered_window2, hovered_window2, gaddr<Window>, &(window_system().native().secondary_hovered_window));
CIV3_GLOBAL_PART(modal_window, modal_window, gaddr<Window>, &(window_system().native().modal_window));
CIV3_GLOBAL_PART(window_handling, window_handling, gaddr<Window>, &(window_system().native().handling));
CIV3_SHARED(modal_windows, engine_state, modal_windows, gaddr<Window>[4]);
CIV3_SHARED(modal_others, engine_state, modal_others, gaddr<Window>[4]);
CIV3_SHARED(text_sprites, engine_state, text_sprites, embed<Sprite>[3]);
CIV3_SHARED(window_frame_defaults, engine_state, window_frame_defaults, gaddr<Sprite>[11]);
CIV3_SHARED(window_palette, engine_state, window_palette, gaddr<Palette>);
CIV3_SHARED(window_root_count, engine_state, window_root_count, int32_t);
CIV3_SHARED(window_roots, engine_state, window_roots, gaddr<Window>[0x80]);
CIV3_SHARED(debug_window, engine_state, debug_window, DebugWindow);

} // namespace civ3::engine

namespace civ3::image_strings {

CIV3_SHARED_INIT(animation_kind_names, engine_state, animation_kind_names, gaddr<const char>[19], {
	str_animation_kind_names_0.ptr(),
	str_animation_kind_names_1.ptr(),
	str_animation_kind_names_2.ptr(),
	str_animation_kind_names_3.ptr(),
	str_animation_kind_names_4.ptr(),
	str_animation_kind_names_5.ptr(),
	str_animation_kind_names_6.ptr(),
	str_animation_kind_names_7.ptr(),
	str_animation_kind_names_8.ptr(),
	str_animation_kind_names_9.ptr(),
	str_animation_kind_names_10.ptr(),
	str_animation_kind_names_11.ptr(),
	str_animation_kind_names_12.ptr(),
	str_animation_kind_names_13.ptr(),
	str_animation_kind_names_14.ptr(),
	str_animation_kind_names_15.ptr(),
	str_animation_kind_names_16.ptr(),
	str_animation_kind_names_17.ptr(),
	str_animation_kind_names_18.ptr()
});
CIV3_SHARED_INIT(script_keywords, engine_state, script_keywords, gaddr<const char>[24], {
	str_script_keywords_0.ptr(),
	str_script_keywords_1.ptr(),
	str_script_keywords_2.ptr(),
	str_script_keywords_3.ptr(),
	str_script_keywords_4.ptr(),
	str_script_keywords_5.ptr(),
	str_script_keywords_6.ptr(),
	str_script_keywords_7.ptr(),
	str_script_keywords_8.ptr(),
	str_script_keywords_9.ptr(),
	str_script_keywords_10.ptr(),
	str_script_keywords_11.ptr(),
	str_script_keywords_12.ptr(),
	str_script_keywords_13.ptr(),
	str_script_keywords_14.ptr(),
	str_script_keywords_15.ptr(),
	str_script_keywords_16.ptr(),
	str_script_keywords_17.ptr(),
	str_script_keywords_18.ptr(),
	str_script_keywords_19.ptr(),
	str_script_keywords_20.ptr(),
	str_script_keywords_21.ptr(),
	str_script_keywords_22.ptr(),
	str_script_keywords_23.ptr()
});
CIV3_SHARED_INIT(bic_in_tmp_name, engine_state, bic_in_tmp_name, gaddr<const char>, str_bic_in_tmp_name_text.ptr());
CIV3_SHARED_INIT(bic_out_tmp_name, engine_state, bic_out_tmp_name, gaddr<const char>, str_bic_out_tmp_name_text.ptr());
CIV3_SHARED_INIT(labels_file, engine_state, labels_file, gaddr<const char>, str_labels_file_text.ptr());
CIV3_SHARED_INIT(script_file, engine_state, script_file, gaddr<const char>, str_script_file_text.ptr());

} // namespace civ3::image_strings

namespace civ3::snippet_state {

CIV3_SHARED(entered_text, engine_state, entered_text, FixedString<text_size>[text_count]);

} // namespace civ3::snippet_state

namespace civ3 {

inline void temp_append(gaddr<const char> text) { temp_str().append(chars(text)); }
inline void temp_append(const char* text) { temp_str().append(text); }

} // namespace civ3

namespace civ3::engine {

// The jgl object as the window code calls it.
inline WindowGraphics window_graphics() { return the_jgl()->as<WindowGraphics>(); }

} // namespace civ3::engine

namespace civ3 {
CIV3_SHARED(instance_mutex, engine_state, instance_mutex, uint32_t);
} // namespace civ3
