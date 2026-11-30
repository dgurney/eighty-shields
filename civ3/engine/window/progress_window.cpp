// The progress form used by map generation, with a label and a bar.
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/image_strings.h"
#include "civ3/engine/rectangle.h"

#include <algorithm>
#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_percent_format, "%d%%");

} // namespace source_literals
} // namespace

namespace civ3::engine {
namespace {

void copy_rect(UiRect* to, UiRect* from) {
	to->left = from->left;
	to->top = from->top;
	to->right = from->right;
	to->bottom = from->bottom;
}

WindowSurface* window_surface(ProgressWindow* window) {
	return static_cast<WindowSurface*>(window->jgl_surface);
}

uint32_t width_at(ProgressWindow* window) {
	WindowSurface* surface = window_surface(window);
	return surface ? surface->get_width() : 0;
}

uint32_t height_at(ProgressWindow* window) {
	WindowSurface* surface = window_surface(window);
	return surface ? surface->get_height() : 0;
}

} // namespace

ProgressWindow* progress_window_construct(ProgressWindow* storage) {
	ProgressWindow* window = static_cast<ProgressWindow*>(storage);
	form_construct(window);
	new (window) civ3::ProgressWindow;
	window->frame = nullptr;
	window->reset_progress();
	window->area.left = 0;
	window->area.top = 0;
	window->area.right = 0;
	window->area.bottom = 0;
	return window;
}

} // namespace civ3::engine

// No steps done of none, and the default label.
void civ3::ProgressWindow::reset_progress() {
	ProgressWindow* window = this;
	window->label.assign((image_strings::ansi_empty.ptr()));
	window->scale = 0.0;
	window->steps_done = 0;
	window->bar_colour = 0;
	window->bar_end = 0;
	window->text_colour = 0;
	window->steps = 0;
}

// The bar's area is the surface's, less two pixels on each side.
uint32_t civ3::ProgressWindow::open_progress(UiRect* rect, Window* parent, int32_t steps, DrawingFont* font) {
	ProgressWindow* window = this;
	window->reset_progress();
	window->Form::set_rect(rect, static_cast<const char*>(nullptr), 0x20, parent, nullptr, nullptr);
	engine::WindowSurface* surface = engine::window_surface(window);
	UiRect* area = &window->area;
	engine::copy_rect(area, surface ? surface->bounds_rect() : nullptr);
	civ3::set_rect(area, civ3::get_rect(area).inflated(~1u, ~1u));
	const int32_t width = area->right - area->left;
	window->steps = steps;
	window->scale = static_cast<double>(width) / static_cast<double>(steps);
	DrawingFont* no_font(0);
	window->Surface::set_font(font, no_font, no_font, no_font);
	return 0;
}

uint32_t civ3::ProgressWindow::draw_progress_frame(int32_t part) {
	ProgressWindow* window = this;
	window->Window::draw_frame_surfaces(part);
	return 0u;
}


void civ3::ProgressWindow::delete_instance(uint32_t flags) {
	ProgressWindow* window = this;
	window->Form::destruct();
	if (flags & 1) crt::operator_delete(window);
}

void civ3::ProgressWindow::delete_owned(uint32_t flags) {
	static_cast<ProgressWindow*>(Form::from_surface(static_cast<Surface*>(this)))->ProgressWindow::delete_instance(flags);
}


// Redraw where the bar reaches past its start or the label changed.
uint32_t civ3::ProgressWindow::step(int32_t steps, const char* label) {
	ProgressWindow* window = this;
	const int32_t done = std::min<int32_t>(window->steps_done + steps, window->steps);
	window->steps_done = done;
	const int32_t end = civ3::ftol(static_cast<double>(done) * window->scale);
	window->bar_end = end;
	if (label) {
		// At most 0x7f bytes, the rest of the field NUL.
		const char* const text = label;
		civ3::FixedString<0x80>& destination = window->label;
		size_t n = 0;
		while (n < destination.capacity - 1 && text[n]) ++n;
		destination.assign_n({text, n}, destination.capacity);
	}
	if (!end && !label) return 0u;
	Window* form = window;
	form->refresh();
	form->Window::frame_surface(~0u);
	return engine::pump_paint_step();
}

// The label is drawn twice with different clips and colours.
uint32_t civ3::ProgressWindow::paint_progress() {
	ProgressWindow* window = this;
	civ3::FixedString<16> percent{};
	UiRect rest_storage{};
	UiRect bar_storage{};
	UiRect* bar = &bar_storage, *rest = &rest_storage;
	Surface* surface = window;
	if (SurfaceFrame* art = window->frame) {
		engine::WindowSurface* drawing = engine::window_surface(window);
		UiRect* rect = drawing ? drawing->bounds_rect() : nullptr;
		surface->Surface::draw_sprite_frame(static_cast<Clip*>(rect), art);
	} else {
		window->Form::clear(window->background_colour);
	}

	engine::copy_rect(bar, &window->area);
	bar->right = window->bar_end;
	window->Form::fill_area(bar, window->bar_colour);
	const char* text = window->label.ptr();
	if (window->label.empty()) {
		const int32_t steps = window->steps;
		const int32_t share = window->steps_done * 100;
		if (!steps || (share == INT32_MIN && steps == -1)) divide_error("ProgressWindow::paint_progress");
		crt::format(percent.ptr(), ::source_literals::str_percent_format.ptr(), share / steps);
		text = percent.ptr();
	}
	const auto label = [&](uint32_t width, uint32_t height) {
		const uint32_t line = surface->Surface::baseline_height();
		const int32_t y = static_cast<int32_t>(height - line) / 2;
		surface->Surface::draw_text_centered(text, 0, y, width, static_cast<int32_t>(std::strlen(text)));
	};
	surface->Surface::set_clip(static_cast<Clip*>(bar));
	surface->Surface::set_style0(window->text_colour, ~0u, 2, 2);
	{
		const uint32_t width = engine::width_at(window), height = engine::height_at(window);
		label(width, height);
	}
	const uint32_t height = engine::height_at(window), width = engine::width_at(window);
	rest->left = bar->right;
	rest->top = bar->top;
	rest->right = width;
	rest->bottom = height + static_cast<uint32_t>(bar->top);
	surface->Surface::set_clip(static_cast<Clip*>(rest));
	surface->Surface::set_style0(window->bar_colour, ~0u, 2, 2);
	{
		const uint32_t width = engine::width_at(window), height = engine::height_at(window);
		label(width, height);
	}
	if (JglSurface* drawing = drawing_surface(surface)) drawing->reset_clip();
	return 0u;
}

