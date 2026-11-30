#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/form.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/frame.h"
#include "civ3/guest/override.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/frame_sprites.h"

namespace civ3 {
struct Button;
}

namespace civ3::engine {

struct DebugWindow : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	DrawingFont font;
	uint32_t pending;
	EngineTimer timer;
	CIV3_FIELDS(font, pending, timer)

	void destruct();
	void reset_debug();
};

DebugWindow* debug_window_construct(DebugWindow*);
uint32_t debug_window_initialize();
DebugWindow* debug_window_construct_static();
uint32_t debug_window_register();
void debug_window_destroy();

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

civ3::Form* form_construct(civ3::Form* form);

} // namespace civ3::engine

namespace civ3::engine {
} // namespace civ3::engine

namespace civ3::engine {
} // namespace civ3::engine

namespace civ3::engine {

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
struct ProgressWindow : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void draw_frame_surfaces(int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	SurfaceFrame* frame;
	FixedString<0x80> label;
	Float<double> scale;
	int32_t steps_done;
	uint32_t bar_colour;
	int32_t bar_end;
	uint32_t text_colour, background_colour;
	int32_t steps;
	UiRect area;
	CIV3_FIELDS(frame, label, scale, steps_done, bar_colour, bar_end, text_colour, background_colour, steps, area)

	void reset_progress();
	uint32_t open_progress(UiRect*, Window* parent, int32_t steps, DrawingFont*);
	uint32_t draw_progress_frame(int32_t part);
	uint32_t step(int32_t steps, const char* label);
	uint32_t paint_progress();
};
#pragma pack(pop)

} // namespace civ3

namespace civ3::engine {

ProgressWindow* progress_window_construct(ProgressWindow* storage);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_primary_mouse_down();

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

// The optional three dimensions read by window_create_base (0x00603e20).
struct WindowFrameMetrics {
	int32_t title_height;
	int32_t border;
	int32_t bottom_border;
	CIV3_FIELDS(title_height, border, bottom_border)
};
static_assert(sizeof(WindowFrameMetrics) == 0xc);

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

uint32_t window_present_pending();

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

civ3::Window* window_construct(civ3::Window* window);

} // namespace civ3::engine

namespace civ3::engine {

void windows_update();

void windows_refresh_clips();

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

civ3::Window* window_at_pointer(int32_t* x, int32_t* y);
// These take a window that may be none.
void window_set_host(civ3::Window* window);
void window_register_root(civ3::Window* window);
void window_unregister_root(civ3::Window* window);
void window_raise_root(civ3::Window* window);
void window_cursor_update(civ3::Window* window, uint32_t present, int32_t x, int32_t y);

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

void windows_redraw(UiRect*, Window* from);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t key_sequence_differs(const char* text, int32_t n);
Window* engine_input_target();

} // namespace civ3::engine

namespace civ3::engine {

} // namespace civ3::engine

namespace civ3::engine {

void window_frame_set_defaults(Sprite** source);

} // namespace civ3::engine

namespace civ3 {
struct Surface;
}

namespace civ3::engine {

uint32_t engine_init_hook();
Surface* engine_construct_surface_a();
Surface* engine_construct_surface_b();
uint32_t engine_register_surface_a();
uint32_t engine_register_surface_b();
uint32_t engine_init_surface_a();
uint32_t engine_init_surface_b();
void engine_destruct_surface_a();
void engine_destruct_surface_b();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t tooltip_hide();
void window_present_rectangle(civ3::UiRect* rect);
void window_cursor_erase(uint32_t present);

} // namespace civ3::engine
