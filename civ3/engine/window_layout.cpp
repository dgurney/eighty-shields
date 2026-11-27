// A form's resize and its caption buttons' places.
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/controls.h"


namespace civ3::engine {
namespace {

CIV3_GLOBAL(window_handling, window_handling, gaddr<Window>);

uint32_t area_width(civ3::Window w) {
	return static_cast<uint32_t>(w.area_right().get()) - static_cast<uint32_t>(w.area_left().get());
}
uint32_t area_height(civ3::Window w) {
	return static_cast<uint32_t>(w.area_bottom().get()) - static_cast<uint32_t>(w.area_top().get());
}
JglSurface bar_surface(rc::Cpu& c, Window bar) {
	return drawing_surface(c, bar.as<Form>().surface());
}

} // namespace

// The form resized to (width, height), its frame's outer size unless
// `client`: the window's slot 0x54 may change all three first; a client
// size is at least 1 by 1, an outer one at least its frame's and is made
// the client's. The surface is made anew at that size (of 16 bits where
// the window's flag bit 31 asks, with `palette`), then the window's
// geometry follows. The surface's result. The original keeps the three in
// their argument slots, where slot 0x54 changes them.
uint32_t window_resize(rc::Cpu& c, Form form, int32_t input_width, int32_t input_height, uint32_t input_client, uint32_t input_result) {

	const Window window = form.window();
	Local<int32_t> width = civ3::local_view<int32_t>(input_width), height = civ3::local_view<int32_t>(input_height);
	const Local<uint32_t> client = civ3::local_view<uint32_t>(input_client);
	window.adjust_resize(c, width.ptr(), height.ptr(), client.ptr());
	if (client) {
		if (width < 1) width = 1;
		if (height < 1) height = 1;
	} else {
		civ3::storage_t<int32_t> min_height_storage{};
		civ3::storage_t<int32_t> min_width_storage{};
		Local<int32_t> min_width = civ3::local_view<int32_t>(min_width_storage), min_height = civ3::local_view<int32_t>(min_height_storage);
		min_width = 1;
		min_height = 1;
		direct_at<window_outer_size>(c, 8, window, min_width.ptr(), min_height.ptr());
		if (width < min_width.get()) width = min_width.get();
		if (height < min_height.get()) height = min_height.get();
		direct_at<window_inner_size>(c, 8, window, width.ptr(), height.ptr());
	}
	surface_creating(c) = 1;
	const uint32_t depth = window.flags() >> 28 & 8;
	const int32_t w = width, h = height;
	const uint32_t result = direct_at<surface_init>(c, 8, form.surface(), static_cast<uint32_t>(w),
	                                                static_cast<uint32_t>(h), civ3::local_view<uint32_t>(input_result).get(), 0, depth, 0);
	surface_creating(c) = 0;
	if (result) return result;
	return direct_at<window_resize_base>(c, 8, window, w, h, 1, 0);
}

// The caption's buttons moved to the frame's top right, the third first
// and the others left of it (both at the same place, as the original).
void window_place_caption_buttons(rc::Cpu& c, const civ3::Window window) {
	const uint32_t margin = static_cast<uint32_t>(window.frame_margin().get());
	uint32_t x = static_cast<uint32_t>(window.right().get()) - 2 * margin - static_cast<uint32_t>(window.left().get()) -
	             static_cast<uint32_t>(window.frame_top().get()) - static_cast<uint32_t>(window.frame_width().get()) - 2;
	if (const Window button = *window.caption_buttons()[2]) {
		civ3::direct<civ3::engine::window_move>(c, button, x, margin);
		const JglSurface surface = bar_surface(c, *window.caption_buttons()[2]);
		x += 0xfffffffdu - (surface ? surface.width(c) : 0);
	}
	if (const Window button = *window.caption_buttons()[1]) civ3::direct<civ3::engine::window_move>(c,
		button, x, margin);
	if (const Window button = *window.caption_buttons()[0]) civ3::direct<civ3::engine::window_move>(c,
		button, x, margin);
}

// The window's geometry made for (width, height) after a resize: the
// window's slot 0x54 may change them first (a plain window's; a form's
// surface was made at them already). A frameless window's client size
// changes alone; otherwise the frame does, the client area follows inside
// it, and the frame is drawn (slot 0x134). Then the clip, the drawing
// owner's resize (slot 0x0c) where it is another window, the fit, jgl's
// blit and the paint (slot 0x58). The original keeps the three in their
// argument slots, as `window_resize` does.
uint32_t window_resize_base(rc::Cpu& c, Window window, int32_t input_width, int32_t input_height, uint32_t input_client, uint32_t) {

	const Local<int32_t> width = civ3::local_view<int32_t>(input_width), height = civ3::local_view<int32_t>(input_height);
	Local<uint32_t> client = civ3::local_view<uint32_t>(input_client);
	if (!window.has_drawing_surface(c)) window.adjust_resize(c, width.ptr(), height.ptr(), client.ptr());
	const auto w = [&] { return static_cast<uint32_t>(width.get()); };
	const auto h = [&] { return static_cast<uint32_t>(height.get()); };
	bool frame = true;
	if (client) {
		if (!(window.style() & civ3::Window::child)) {
			window.area_right() = static_cast<int32_t>(static_cast<uint32_t>(window.area_left().get()) + w());
			window.area_bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.area_top().get()) + h());
			frame = false;
		} else {
			direct<window_outer_size>(c, window, width.ptr(), height.ptr());
			client = 0;
		}
	}
	if (frame) {
		window.right() = static_cast<int32_t>(static_cast<uint32_t>(window.left().get()) + w());
		window.bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.top().get()) + h());
		window.area_left() = 0;
		window.area_top() = 0;
		window.area_right() = static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) - static_cast<uint32_t>(window.left().get()));
		window.area_bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) - static_cast<uint32_t>(window.top().get()));
		direct<window_inner_rect>(c, window, civ3::cast<UiRect>(c, window.area_left()));
	}
	window.draw_frame(c);
	direct<debug_trace>(c);
	direct<window_update_clip>(c, window, window.clip_area());
	if (window.routing_root() != window) Window(c, window.routing_root()).resize(c, width, height, 0, 0);
	direct<window_fit>(c, window, area_width(window), area_height(window));
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->invalidate_window(c, UiRect(c, 0));
	window.paint(c);
	return 0;
}

// The window's parts fitted to its client area: its vertical scroll bar
// down its right side and its horizontal one along its bottom (unless flag
// 0x40), short of each other; then its resize callback (+0x230) and its
// slot 0x5c with the size it was given, and the caption buttons' places.
void window_fit(rc::Cpu& c, Window window, uint32_t width, uint32_t height) {
	window_handling(c) = window;
	if (!(window.flags() & 0x40)) {
		if (const Window v = *window.scroll_v()) {
			civ3::direct<civ3::engine::window_move>(c, v, area_width(window), 0);
			uint32_t bar_height = area_height(window);
			if (const Window hbar = *window.scroll_h()) {
				if (const JglSurface surface = bar_surface(c, hbar)) bar_height -= surface.height(c);
			}
			const JglSurface surface = bar_surface(c, *window.scroll_v());
			const uint32_t bar_width = surface ? surface.width(c) : 0;
			Window(c, window.scroll_v()).resize(c, static_cast<int32_t>(bar_width), static_cast<int32_t>(bar_height), 0, 0);
		}
		if (const Window hbar = *window.scroll_h()) {
			civ3::direct<civ3::engine::window_move>(c, hbar, 0, area_height(window));
			const JglSurface surface = bar_surface(c, *window.scroll_h());
			const uint32_t bar_height = surface ? surface.height(c) : 0;
			uint32_t bar_width = area_width(window);
			if (const Window v = *window.scroll_v()) {
				if (const JglSurface vertical = bar_surface(c, v)) bar_width -= vertical.width(c);
			}
			Window(c, window.scroll_h()).resize(c, static_cast<int32_t>(bar_width), static_cast<int32_t>(bar_height), 0, 0);
		}
	}
	if (const civ3::Code<void(uint32_t, uint32_t)> resized = window.resize_callback()) resized(c, width, height);
	window.resized(c, width, height);
	direct<window_place_caption_buttons>(c, window);
}

} // namespace civ3::engine

CIV3_ADAPTER(window_resize, civ3::engine::window_resize);
CIV3_ADAPTER(window_place_caption_buttons, civ3::engine::window_place_caption_buttons);
CIV3_ADAPTER(window_resize_base, civ3::engine::window_resize_base);
CIV3_ADAPTER(window_fit, civ3::engine::window_fit);
