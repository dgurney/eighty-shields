#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/form.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/frame.h"
#include "civ3/guest/override.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/code.h"
#include "civ3/engine/frame_sprites.h"

namespace civ3 {
struct Button;
}

namespace civ3::engine {

void button_destruct_members(civ3::Button button);

} // namespace civ3::engine

namespace civ3::engine {

struct DebugWindowLayout {
	embed<Form> form;
	embed<DrawingFont> font;
	uint32_t pending;
	embed<EngineTimer> timer;
};
struct DebugWindow : View<DebugWindow, DebugWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, font, pending, timer)
};

DebugWindow debug_window_construct(DebugWindow);
void debug_window_destruct(DebugWindow);
void debug_window_reset(DebugWindow);
DebugWindow debug_window_delete(DebugWindow, uint32_t flags);
DebugWindow debug_window_surface_delete(Surface, uint32_t flags);
uint32_t debug_window_initialize();
DebugWindow debug_window_construct_static();
uint32_t debug_window_register();
void debug_window_destroy();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_sink_paint(WindowEventSink sink, civ3::UiRect rect);
uint32_t engine_sink_key(WindowEventSink sink, uint32_t key, uint32_t down);
Word engine_sink_timer(WindowEventSink sink, civ3::EngineTimer timer);
void engine_sink_network(WindowEventSink sink);

uint32_t window_drag(civ3::Window window, int32_t x, int32_t y);
uint32_t engine_sink_hit_test(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_wheel(WindowEventSink sink, int32_t delta, int32_t x, int32_t y);
uint32_t engine_sink_mouse_move(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_left_down(WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_left_up(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_right_down(WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_right_up(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_size(WindowEventSink sink, int32_t width, int32_t height);
uint32_t engine_sink_char(WindowEventSink sink, uint32_t character);
uint32_t engine_sink_activate(WindowEventSink sink, uint32_t active, uint32_t minimized);

} // namespace civ3::engine

namespace civ3::engine {

civ3::Form form_construct(civ3::Form form);
uint32_t form_destruct(civ3::Form form);
uint32_t form_reset(civ3::Form form);
uint32_t form_measure_frame(civ3::Form form);

civ3::Form form_delete(civ3::Form form, uint32_t flags);
civ3::Form form_surface_delete(civ3::Surface surface, uint32_t flags);

void form_blit_rect(Form, UiRect);
void form_draw_to_screen(Form, UiRect);
uint32_t form_resize_surface(Form, uint32_t how, uint32_t width, uint32_t height);
uint32_t form_draw_frame_parts(civ3::Form form, int32_t which);

} // namespace civ3::engine

namespace civ3::engine {
uint32_t form_fill_area(Form form, UiRect area, uint32_t colour);
uint32_t form_clear(Form form, uint32_t colour);
} // namespace civ3::engine

namespace civ3::engine {
uint32_t surface_draw_sprite_frame(Surface surface, Clip rect, SurfaceFrame frame);
} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(engine_pump_mask, engine_pump_mask, uint32_t);
uint32_t engine_poll_movies();

uint32_t pump_frame();
uint32_t pump_messages_step();
uint32_t pump_messages_idle();
uint32_t cursor_update();
uint32_t pump_messages();
uint32_t pump_paint_step();
uint32_t flush_paint_messages();
uint32_t pump_keyboard_step();
uint32_t pump_keyboard();
uint32_t pump_mouse_step();
uint32_t pump_mouse();
uint32_t game_prepare_screens();
uint32_t pump_discard_keys();
uint32_t pump_discard_mouse();
uint32_t timer_flush_messages();

} // namespace civ3::engine

namespace civ3 {

// Embedded in the main GUI at 0x138f0; 4-byte packing aligns double scale at 0x5f8.
#pragma pack(push, 4)
struct ProgressWindowLayout {
	embed<Form> form;
	gaddr<SurfaceFrame> frame;
	char label[0x80];
	double scale;
	int32_t steps_done;
	uint32_t bar_colour;
	int32_t bar_end;
	uint32_t text_colour, background_colour;
	int32_t steps;
	embed<UiRect> area;
};
#pragma pack(pop)
struct ProgressWindow : View<ProgressWindow, ProgressWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, frame, label, scale, steps_done, bar_colour, bar_end, text_colour, background_colour, steps, area)
};

} // namespace civ3

namespace civ3::engine {

ProgressWindow progress_window_construct(gaddr<ProgressWindow> storage);
void progress_window_reset(ProgressWindow);
uint32_t progress_window_open(ProgressWindow, UiRect, Window parent, int32_t steps, DrawingFont);
uint32_t progress_window_draw_frame(ProgressWindow, int32_t part);
ProgressWindow progress_window_delete(ProgressWindow, uint32_t flags);
ProgressWindow progress_window_surface_delete(Surface, uint32_t flags);
uint32_t progress_window_step(ProgressWindow, int32_t steps, gaddr<const char> label);
uint32_t progress_window_paint(ProgressWindow);

} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(capture_bounds, window_capture_state, UiRect);
CIV3_GLOBAL(captured_window, window_captured, gaddr<Window>);

uint32_t window_capture(civ3::Window window, civ3::UiRect requested);
void window_release_capture(civ3::Window window);
uint32_t engine_primary_mouse_down();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_register_control(civ3::Window window, const civ3::Window parent);

} // namespace civ3::engine

namespace civ3::engine {

// The optional three dimensions read by window_create_base (0x00603e20).
struct WindowFrameMetricsLayout {
	int32_t title_height;
	int32_t border;
	int32_t bottom_border;
};
static_assert(sizeof(WindowFrameMetricsLayout) == 0xc);

struct WindowFrameMetrics : View<WindowFrameMetrics, WindowFrameMetricsLayout> {
	using View::View;
	CIV3_FIELDS(title_height, border, bottom_border)
};

uint32_t window_create_base(civ3::Window window, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> title, uint32_t flags, civ3::Window parent, civ3::Window refreshed, WindowFrameMetrics frame);
uint32_t window_create(civ3::Form form, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> title, uint32_t flags, civ3::Window parent, civ3::Window refreshed, WindowFrameMetrics frame);
// window_create's last part: the form's surface made at its client size for
// an outer size of width by height, in the windows' palette.
uint32_t form_make_surface(civ3::Form form, int32_t width, int32_t height, uint32_t flags);

uint32_t window_set_rect(Form form, UiRect rect, gaddr<const char> title, uint32_t flags, Window parent, Window refreshed, WindowFrameMetrics frame);

} // namespace civ3::engine

namespace civ3::engine {

void window_draw_frame_parts(Window, int32_t which);
void window_draw_background(Window, UiRect);
void window_draw_frame_to_screen(Window, UiRect, int32_t which);
void window_origin_to_screen(Window, gaddr<int32_t> x, gaddr<int32_t> y);

void window_draw_frame(civ3::Window w);

} // namespace civ3::engine

namespace civ3::engine {

void window_focus_next(Window window);
uint32_t window_is_focused(Window window);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_set_cursor(civ3::Window window, int32_t cursor);
uint32_t window_clear_caption_buttons(civ3::Window window);
Surface window_frame_surface(civ3::Window window, uint32_t which);
void form_draw_frame(Form);
uint32_t window_present_pending();
uint32_t window_fill_rect(Form form, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);

int32_t window_hit_frame(civ3::Window window, int32_t x, int32_t y);

} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(host_window, window_host, gaddr<Window>);
void window_from_pointer(civ3::Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_set_host(civ3::Window window);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_key_up(civ3::Window window, uint32_t character);
uint32_t window_raw_key_down(civ3::Window window, uint32_t key);

uint32_t window_key_down(civ3::Window window, uint32_t character, uint32_t key);
uint32_t window_left_double_click(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_double_click(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_down(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_released(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_down(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_released(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

namespace civ3::engine {

void window_place_caption_buttons(civ3::Window window);

uint32_t window_resize(civ3::Form form, int32_t width, int32_t height, uint32_t client, uint32_t palette);
uint32_t window_resize_base(civ3::Window window, int32_t width, int32_t height, uint32_t client, uint32_t palette);
void window_fit(civ3::Window window, uint32_t width, uint32_t height);

void window_set_margin(Window window, int32_t value);
void window_set_bottom_border(Window window, int32_t value);

} // namespace civ3::engine

namespace civ3::engine {

civ3::Window window_construct(civ3::Window window);
uint32_t window_reset(civ3::Window window);
uint32_t window_destruct(civ3::Window window);
uint32_t window_hooks_destruct(civ3::WindowHooks hooks);

civ3::Window window_delete(civ3::Window window, uint32_t flags);
civ3::WindowHooks window_hooks_delete(civ3::WindowHooks hooks, uint32_t flags);

} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(window_drawing_count, window_drawing_count, uint32_t);
CIV3_GLOBAL(window_drawing_order, window_drawing_order, gaddr<Window>[0x800 / sizeof(uint32_t)]);

void window_register(civ3::Window window);
void window_register_root(const Window window);
void window_unregister_root(const Window window);
void window_raise_root(const Window window);
void windows_append_drawing_order(civ3::Window window);
void windows_update();

void windows_refresh_clips();
void window_update_clip(civ3::Window window, civ3::UiRect enclosing);
uint32_t window_move(civ3::Window window, uint32_t x, uint32_t y);
void window_center(civ3::Window window);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_run_modal(civ3::Window window, uint32_t flags, Code<uint32_t()> poll, civ3::Window other);

} // namespace civ3::engine

namespace civ3::engine {

civ3::Window window_at_pointer(gaddr<int32_t> x, gaddr<int32_t> y);
civ3::Window window_hit_test(civ3::Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_cursor_update(civ3::Window window, uint32_t present, int32_t x, int32_t y);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_raise_child(civ3::Window window, const civ3::Window child);

} // namespace civ3::engine

namespace civ3::engine {

void form_redraw(Window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t unused);
uint32_t window_redraw_rect(Form, UiRect, uint32_t unused);
uint32_t window_blit(Form);
void window_redraw_area(Window, UiRect);
void windows_redraw(UiRect, Window from);
void window_present(civ3::Form form, uint32_t unused_arg_0);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t key_sequence_differs(gaddr<const char> text, int32_t n);
void window_character(civ3::Window window, uint8_t ch);
Window engine_input_target();

uint32_t window_route_key(civ3::Window window, uint32_t key, uint32_t down);
void window_route_move(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_down(civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_down(civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

namespace civ3::engine {

void window_scroll_v_to(Window window, int32_t position);
void window_scroll_v_range(Window window, int32_t minimum, int32_t maximum);
void window_scroll_h_to(Window window, int32_t position);
void window_scroll_h_range(Window window, int32_t minimum, int32_t maximum);
void window_scroll_v_page(Window window, int32_t page);
void window_scroll_h_page(Window window, int32_t page);

} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(window_frame_defaults, window_frame_defaults, gaddr<Sprite>[11]);
CIV3_GLOBAL_INIT(window_frame_initial, window_frame_initial, gaddr<Sprite>[11],
                 {global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
                  global_ptr<&art_assets::popup_border_bottom_left>(),
                  global_ptr<&art_assets::popup_border_bottom_right>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_left>(), global_ptr<&art_assets::popup_border_right>(),
                  global_ptr<&art_assets::popup_border_bottom>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_top_left>(),
                  global_ptr<&art_assets::popup_border_top_right>()});

void window_frame_set_defaults(gaddr<const gaddr<Sprite>> source);

} // namespace civ3::engine

namespace civ3 {
struct Surface;
}

namespace civ3::engine {

uint32_t engine_init_hook();
Surface engine_construct_surface_a();
Surface engine_construct_surface_b();
uint32_t engine_register_surface_a();
uint32_t engine_register_surface_b();
uint32_t engine_init_surface_a();
uint32_t engine_init_surface_b();
void engine_destruct_surface_a();
void engine_destruct_surface_b();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t tooltip_hide();
void window_present_rectangle(civ3::UiRect rect);
void window_cursor_erase(uint32_t present);
void window_show_tip(civ3::Window window, gaddr<char> text, civ3::UiRect anchor);

CIV3_GLOBAL(tooltip_box, window_pending_rectangle, UiRect);
CIV3_GLOBAL(tooltip_text, window_tooltip_text, gaddr<uint8_t>);
CIV3_GLOBAL(cursor_sprite, window_cursor_sprite, gaddr<Sprite>);
CIV3_GLOBAL(cursor_x, window_cursor_x, int32_t);
CIV3_GLOBAL(cursor_y, window_cursor_y, int32_t);
CIV3_GLOBAL(cursor_width, window_cursor_width, uint32_t);
CIV3_GLOBAL(cursor_height, window_cursor_height, uint32_t);
CIV3_GLOBAL(cursor_dirty, window_cursor_dirty, UiRect);

} // namespace civ3::engine
