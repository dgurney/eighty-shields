// A form's resize and its caption buttons' places.
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/guest/global.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

uint32_t area_width(civ3::Window* w) {
	return static_cast<uint32_t>(w->area_right) - static_cast<uint32_t>(w->area_left);
}
uint32_t area_height(civ3::Window* w) {
	return static_cast<uint32_t>(w->area_bottom) - static_cast<uint32_t>(w->area_top);
}
JglSurface* bar_surface(Window* bar) {
	return drawing_surface(static_cast<civ3::Surface*>(static_cast<Form*>(bar)));
}

} // namespace

} // namespace civ3::engine

// The form resized to (width, height), its frame's outer size unless
// `client`: the window's slot 0x54 may change all three first; a client
// size is at least 1 by 1, an outer one at least its frame's and is made
// the client's. The surface is made anew at that size (of 16 bits where
// the window's flag bit 31 asks, with `palette`), then the window's
// geometry follows. The surface's result. The original keeps the three in
// their argument slots, where slot 0x54 changes them.
uint32_t civ3::Form::resize(int32_t input_width, int32_t input_height, uint32_t input_client, uint32_t input_result) {
	Form* form = this;

	Window* window = form;
	int32_t& width = input_width, &height = input_height;
	uint32_t& client = input_client;
	window->adjust_resize(&width, &height, &client);
	if (client) {
		if (width < 1) width = 1;
		if (height < 1) height = 1;
	} else {
		int32_t min_height_storage{};
		int32_t min_width_storage{};
		int32_t& min_width = min_width_storage, &min_height = min_height_storage;
		min_width = 1;
		min_height = 1;
		window->Window::outer_size(&min_width, &min_height);
		if (width < min_width) width = min_width;
		if (height < min_height) height = min_height;
		window->Window::inner_size(&width, &height);
	}
	surface_creating() = 1;
	const uint32_t depth = window->flags >> 28 & 8;
	const int32_t w = width, h = height;
	const uint32_t result = form->Surface::init(static_cast<uint32_t>(w), static_cast<uint32_t>(h), input_result, 0, depth, 0);
	surface_creating() = 0;
	if (result) return result;
	return window->Window::resize(w, h, 1, 0);
}

// The caption's buttons moved to the frame's top right, the third first
// and the others left of it (both at the same place, as the original).
void civ3::Window::place_caption_buttons() {
	Window* window = this;
	const uint32_t margin = static_cast<uint32_t>(window->frame_margin);
	uint32_t x = static_cast<uint32_t>(window->right) - 2 * margin - static_cast<uint32_t>(window->left) -
	             static_cast<uint32_t>(window->frame_top) - static_cast<uint32_t>(window->frame_width) - 2;
	if (Window* button = window->caption_buttons[2]) {
		button->Window::move(x, margin);
		JglSurface* surface = engine::bar_surface(window->caption_buttons[2]);
		x += 0xfffffffdu - (surface ? surface->get_width() : 0);
	}
	if (Window* button = window->caption_buttons[1]) button->Window::move(x, margin);
	if (Window* button = window->caption_buttons[0]) button->Window::move(x, margin);
}

// The window's geometry made for (width, height) after a resize: the
// window's slot 0x54 may change them first (a plain window's; a form's
// surface was made at them already). A frameless window's client size
// changes alone; otherwise the frame does, the client area follows inside
// it, and the frame is drawn (slot 0x134). Then the clip, the drawing
// owner's resize (slot 0x0c) where it is another window, the fit, jgl's
// blit and the paint (slot 0x58). The original keeps the three in their
// argument slots, as `window_resize` does.
uint32_t civ3::Window::resize(int32_t input_width, int32_t input_height, uint32_t input_client, uint32_t) {
	Window* window = this;

	int32_t& width = input_width, &height = input_height;
	uint32_t& client = input_client;
	if (!window->has_drawing_surface()) window->adjust_resize(&width, &height, &client);
	const auto w = [&] { return static_cast<uint32_t>(width); };
	const auto h = [&] { return static_cast<uint32_t>(height); };
	bool frame = true;
	if (client) {
		if (!(window->style & civ3::Window::child)) {
			window->area_right = static_cast<int32_t>(static_cast<uint32_t>(window->area_left) + w());
			window->area_bottom = static_cast<int32_t>(static_cast<uint32_t>(window->area_top) + h());
			frame = false;
		} else {
			window->Window::outer_size(&width, &height);
			client = 0;
		}
	}
	if (frame) {
		window->right = static_cast<int32_t>(static_cast<uint32_t>(window->left) + w());
		window->bottom = static_cast<int32_t>(static_cast<uint32_t>(window->top) + h());
		window->area_left = 0;
		window->area_top = 0;
		window->area_right = static_cast<int32_t>(static_cast<uint32_t>(window->right) - static_cast<uint32_t>(window->left));
		window->area_bottom = static_cast<int32_t>(static_cast<uint32_t>(window->bottom) - static_cast<uint32_t>(window->top));
		window->Window::inner_rect(reinterpret_cast<UiRect*>(&window->area_left));
	}
	window->draw_frame();
	engine::debug_trace();
	window->Window::update_clip(&window->clip_area);
	if (window->routing_root != window) static_cast<Window*>(window->routing_root)->resize(width, height, 0, 0);
	window->Window::fit(engine::area_width(window), engine::area_height(window));
	if (engine::WindowGraphics* graphics = engine::window_graphics()) graphics->invalidate_window(nullptr);
	window->paint();
	return 0;
}

// The window's parts fitted to its client area: its vertical scroll bar
// down its right side and its horizontal one along its bottom (unless flag
// 0x40), short of each other; then its resize callback (+0x230) and its
// slot 0x5c with the size it was given, and the caption buttons' places.
void civ3::Window::fit(uint32_t width, uint32_t height) {
	Window* window = this;
	engine::window_handling() = window;
	if (!(window->flags & 0x40)) {
		if (Window* v = window->scroll_v) {
			v->Window::move(engine::area_width(window), 0);
			uint32_t bar_height = engine::area_height(window);
			if (Window* hbar = window->scroll_h) {
				if (JglSurface* surface = engine::bar_surface(hbar)) bar_height -= surface->get_height();
			}
			JglSurface* surface = engine::bar_surface(window->scroll_v);
			const uint32_t bar_width = surface ? surface->get_width() : 0;
			static_cast<Window*>(window->scroll_v)->resize(static_cast<int32_t>(bar_width), static_cast<int32_t>(bar_height), 0, 0);
		}
		if (Window* hbar = window->scroll_h) {
			hbar->Window::move(0, engine::area_height(window));
			JglSurface* surface = engine::bar_surface(window->scroll_h);
			const uint32_t bar_height = surface ? surface->get_height() : 0;
			uint32_t bar_width = engine::area_width(window);
			if (Window* v = window->scroll_v) {
				if (JglSurface* vertical = engine::bar_surface(v)) bar_width -= vertical->get_width();
			}
			static_cast<Window*>(window->scroll_h)->resize(static_cast<int32_t>(bar_width), static_cast<int32_t>(bar_height), 0, 0);
		}
	}
	if (const auto resized = window->resize_callback) resized(width, height);
	window->resized(width, height);
	window->Window::place_caption_buttons();
}

