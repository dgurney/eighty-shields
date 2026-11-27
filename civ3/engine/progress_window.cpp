// The progress form used by map generation, with a label and a bar.
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/progress_window.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_drawing.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/image_strings.h"
#include "civ3/engine/rectangle.h"

#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_percent_format, "%d%%");

} // namespace source_literals
} // namespace

namespace civ3::engine {
namespace {

void copy_rect(UiRect to, UiRect from) {
	to.left() = from.left();
	to.top() = from.top();
	to.right() = from.right();
	to.bottom() = from.bottom();
}

WindowSurface window_surface(ProgressWindow window) {
	return civ3::cast<WindowSurface>(window.form().surface().jgl_surface().get());
}

uint32_t width_at(ProgressWindow window) {
	const WindowSurface surface = window_surface(window);
	return surface ? surface.width() : 0;
}

uint32_t height_at(ProgressWindow window) {
	const WindowSurface surface = window_surface(window);
	return surface ? surface.height() : 0;
}

} // namespace

ProgressWindow progress_window_construct(gaddr<ProgressWindow> storage) {
	const ProgressWindow window = ProgressWindow(storage);
	form_construct(window.form());
	window.form().window().vtable() = CIV3_VTABLE(progress_window_vtable);
	window.form().surface().vtable() = CIV3_VTABLE(progress_window_surface_vtable);
	window.frame() = nullptr;
	progress_window_reset(window);
	window.area().left() = 0;
	window.area().top() = 0;
	window.area().right() = 0;
	window.area().bottom() = 0;
	return window;
}

// No steps done of none, and the default label.
void progress_window_reset(ProgressWindow window) {
	civ3::bytes_of(window.label()).strcpy(Bytes(image_strings::ansi_empty.ptr()));
	window.scale() = 0.0;
	window.steps_done() = 0;
	window.bar_colour() = 0;
	window.bar_end() = 0;
	window.text_colour() = 0;
	window.steps() = 0;
}

// The bar's area is the surface's, less two pixels on each side.
uint32_t progress_window_open(ProgressWindow window, UiRect rect, Window parent, int32_t steps, DrawingFont font) {
	progress_window_reset(window);
	window_set_rect(window.form(), rect, gaddr<const char>{}, 0x20, parent, Window(0), WindowFrameMetrics(0));
	const WindowSurface surface = window_surface(window);
	const UiRect area = window.area();
	copy_rect(area, surface ? surface.bounds() : UiRect(0));
	platform::rect::inflate(civ3::rect_storage(area), ~1u, ~1u);
	const int32_t width = area.right() - area.left();
	window.steps() = steps;
	window.scale() = static_cast<double>(width) / static_cast<double>(steps);
	const DrawingFont no_font(0);
	surface_set_font(window.form().surface(), font, no_font, no_font, no_font);
	return 0;
}

uint32_t progress_window_draw_frame(ProgressWindow window, int32_t part) {
	window_draw_frame_parts(window.form().window(), part);
	return 0u;
}

ProgressWindow progress_window_delete(ProgressWindow window, uint32_t flags) {
	form_destruct(window.form());
	if (flags & 1) crt::operator_delete(window.ptr());
	return window;
}

ProgressWindow progress_window_surface_delete(Surface surface, uint32_t flags) {
	return progress_window_delete(Form::from_surface(surface).as<ProgressWindow>(), flags);
}

// Redraw where the bar reaches past its start or the label changed.
uint32_t progress_window_step(ProgressWindow window, int32_t steps, gaddr<const char> label) {
	const int32_t done = std::min<int32_t>(window.steps_done() + steps, window.steps());
	window.steps_done() = done;
	const int32_t end = civ3::ftol(static_cast<double>(done) * window.scale());
	window.bar_end() = end;
	if (label) {
		const Bytes text(label);
		const Text<0x80> destination = window.label();
		size_t n = 0;
		while (n < destination.count - 1 && text.at<uint8_t>(n)) ++n;
		for (size_t i = 0; i < destination.count; ++i)
			destination.bytes()[i] = i < n ? text.at<uint8_t>(i).get() : 0;
	}
	if (!end && !label) return 0u;
	const Window form = window.form().window();
	form.refresh();
	window_frame_surface(form, ~0u);
	return pump_paint_step();
}

// The label is drawn twice with different clips and colours.
uint32_t progress_window_paint(ProgressWindow window) {
	char percent_text[16]{};
	const Bytes percent(pointer_from_host<char>(percent_text));
	civ3::storage_t<UiRect> rest_storage{};
	civ3::storage_t<UiRect> bar_storage{};
	const UiRect bar = civ3::local_view<UiRect>(bar_storage), rest = civ3::local_view<UiRect>(rest_storage);
	const Surface surface = window.form().surface();
	if (const SurfaceFrame art = *window.frame()) {
		const WindowSurface drawing = window_surface(window);
		const UiRect rect = drawing ? drawing.bounds() : UiRect(0);
		surface_draw_sprite_frame(surface, rect.as<Clip>(), art);
	} else {
		form_clear(window.form(), window.background_colour());
	}

	copy_rect(bar, window.area());
	bar.right() = window.bar_end();
	form_fill_area(window.form(), bar, window.bar_colour());
	Bytes text = civ3::bytes_of(window.label());
	if (!text.at<uint8_t>(0)) {
		const int32_t steps = window.steps();
		const int32_t share = window.steps_done() * 100;
		if (!steps || (share == INT32_MIN && steps == -1)) divide_error("progress_window_paint");
		crt::format(percent.ptr<char>(), ::source_literals::str_percent_format.ptr(), share / steps);
		text = percent;
	}
	const auto label = [&](uint32_t width, uint32_t height) {
		const uint32_t line = surface_baseline_height(surface);
		const int32_t y = static_cast<int32_t>(height - line) / 2;
		surface_draw_text_centered(surface, text.ptr<const char>(), 0, y, width, static_cast<int32_t>(text.str().size()));
	};
	surface_set_clip(surface, bar.as<Clip>());
	surface_set_style0(surface, window.text_colour(), ~0u, 2, 2);
	{
		const uint32_t width = width_at(window), height = height_at(window);
		label(width, height);
	}
	const uint32_t height = height_at(window), width = width_at(window);
	rest.left() = bar.right();
	rest.top() = bar.top();
	rest.right() = width;
	rest.bottom() = height + static_cast<uint32_t>(bar.top());
	surface_set_clip(surface, rest.as<Clip>());
	surface_set_style0(surface, window.bar_colour(), ~0u, 2, 2);
	{
		const uint32_t width = width_at(window), height = height_at(window);
		label(width, height);
	}
	if (const JglSurface drawing = drawing_surface(surface)) drawing.reset_clip();
	return 0u;
}

} // namespace civ3::engine

