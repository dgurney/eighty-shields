#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/frame.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 {

// The progress object is embedded in the main GUI at 0x138f0. Its
// 64-bit scale is stored as two guest words starting at 0x5f8.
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
static_assert(offsetof(ProgressWindowLayout, frame) == 0x574);
static_assert(offsetof(ProgressWindowLayout, label) == 0x578);
static_assert(offsetof(ProgressWindowLayout, scale) == 0x5f8);
static_assert(offsetof(ProgressWindowLayout, steps_done) == 0x600);
static_assert(offsetof(ProgressWindowLayout, steps) == 0x614);
static_assert(offsetof(ProgressWindowLayout, area) == 0x618);
static_assert(sizeof(ProgressWindowLayout) == 0x628);

struct ProgressWindow : View<ProgressWindow, ProgressWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, frame, label, scale, steps_done, bar_colour, bar_end, text_colour, background_colour, steps, area)
};

} // namespace civ3

namespace civ3::engine {

ProgressWindow progress_window_construct(rc::Cpu&, gaddr<ProgressWindow> storage);
void progress_window_reset(rc::Cpu&, ProgressWindow);
uint32_t progress_window_open(rc::Cpu&, ProgressWindow, UiRect, Window parent, int32_t steps, DrawingFont);
uint32_t progress_window_draw_frame(rc::Cpu&, ProgressWindow, int32_t part);
ProgressWindow progress_window_delete(rc::Cpu&, ProgressWindow, uint32_t flags);
ProgressWindow progress_window_surface_delete(rc::Cpu&, Surface, uint32_t flags);
uint32_t progress_window_step(rc::Cpu&, ProgressWindow, int32_t steps, gaddr<const char> label);
uint32_t progress_window_paint(rc::Cpu&, ProgressWindow);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::progress_window_construct, progress_window_construct);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_reset, progress_window_reset);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_open, progress_window_open);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_draw_frame, progress_window_draw_frame);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_delete, progress_window_delete);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_surface_delete, progress_window_surface_delete);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_step, progress_window_step);
CIV3_NATIVE(thiscall, civ3::engine::progress_window_paint, progress_window_paint);
