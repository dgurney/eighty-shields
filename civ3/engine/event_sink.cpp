// The event sink that jgl's window procedure calls: its slots for the
// window's size, paint, hit test, keys, characters, the mouse's wheel,
// presses and releases, moves (with the drag of a window's frame they
// continue), activation, timer messages and the old network layer's message.

#include "civ3/engine/native/event_sink.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/engine/native/window_pointer.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/frame.h"

#include <array>
#include "civ3/ui/regions.h"
#include "civ3/engine/rectangle.h"
#include "platform/input.h"
#include "civ3/guest/override.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/ui/controls.h"


namespace civ3::engine {
namespace {

constexpr uint32_t shift_key = 0x10, control_key = 0x11, alt_key = 0x12;
constexpr uint32_t shift_bit = 0x10000, control_bit = 0x20000, alt_bit = 0x40000;
CIV3_GLOBAL(after_key_hook, engine_after_key_hook, Code<uint32_t()>);
CIV3_GLOBAL(key_hook, engine_key_hook, Code<void(uint32_t)>);
CIV3_GLOBAL(selected_timer, timer_selected, gaddr<EngineTimer>);
CIV3_GLOBAL(legacy_network_manager, legacy_network_manager, gaddr<void>);

uint32_t press_hooks(rc::Cpu& c, Code<uint32_t(int32_t, int32_t)> callback, int32_t x, int32_t y) {
	if (callback) callback(c, x, y);
	const Code<uint32_t()> after = after_key_hook(c);
	return after ? after(c) : 0;
}

} // namespace

// drag(x, y), of the window that ui_defaults+0x58 drags: the move's, which
// jumps to it with its own arguments. The drag of the window's frame on to
// the pointer's (x, y) (turned into the window's coordinates in place), from the
// point ui_defaults+0x5c had: its caption (2) moves it; an edge or corner
// (10 to 17) resizes its outer rectangle, no smaller than its frame's
// minimums, and resizes its routing root (slot 0xc) to it, the drag's point
// following the right and bottom edges. The rectangles before and after,
// and the companion window's (+0x12c) as a framed window's move moves it
// too, are redrawn and presented.
uint32_t window_drag(rc::Cpu& c, Window w, int32_t input_x, int32_t input_y) {
	// The original's frame: 0x38 bytes of locals below four saved registers.
	constexpr uint32_t depth = 0x48;

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	civ3::storage_t<int32_t> min_w_storage{};
	civ3::storage_t<int32_t> min_h_storage{};
	Local<int32_t> min_h = civ3::local_view<int32_t>(min_h_storage), min_w = civ3::local_view<int32_t>(min_w_storage);
	civ3::storage_t<UiRect> after_storage{};
	civ3::storage_t<UiRect> before_storage{};
	const UiRect before = civ3::local_view<UiRect>(before_storage), after = civ3::local_view<UiRect>(after_storage);
	civ3::storage_t<UiRect> companion_rect_storage{};
	const UiRect companion_rect = civ3::local_view<UiRect>(companion_rect_storage);
	const WindowSystemState state = window_system(c);
	const bool framed = w.style() & Window::child;
	if (framed) direct_at<window_origin_from_screen>(c, depth, w, x.ptr(), y.ptr());
	else direct_at<window_from_screen>(c, depth, w, x.ptr(), y.ptr());
	const int32_t dx = x.get() - state.drag_x().get(), dy = y.get() - state.drag_y().get();
	if (!dx && !dy) return 0u;
	min_w = w.minimum_frame_width().get();
	min_h = w.minimum_frame_height().get();
	direct_at<window_outer_size>(c, depth, w, min_w.ptr(), min_h.ptr());
	const int32_t wmin = min_w, hmin = min_h;
	const UiRect area = civ3::cast<UiRect>(c, w.area_left()), outer(c, w.left().ptr().as<UiRect>());
	const auto invalidated = [&](UiRect rect) {
		const UiRect from = framed ? outer : area;
		rect.left() = 0;
		rect.top() = 0;
		rect.right() = from.right().get() - from.left().get();
		rect.bottom() = from.bottom().get() - from.top().get();
		if (framed) direct_at<window_invalidate_child>(c, depth, w, rect);
		else direct_at<window_invalidate>(c, depth, w, rect);
	};
	invalidated(before);
	const uint32_t hit = state.drag_hit();
	if (hit != 2 && (hit < 10 || hit > 17)) return hit - 2;
	std::array<Field<int32_t>, 4> edges = {outer.left(), outer.top(), outer.right(), outer.bottom()};
	const auto at = [&](uint32_t i) { return edges[i].get(); };
	const auto put = [&](uint32_t i, int32_t value) { edges[i] = value; };
	const auto shift = [&](UiRect rect) {
		rect.left() = rect.left().get() + dx;
		rect.top() = rect.top().get() + dy;
		rect.right() = rect.right().get() + dx;
		rect.bottom() = rect.bottom().get() + dy;
	};
	enum { l, t, r, b };
	// The outer rectangle no narrower or shorter than the minimums, moving
	// the edge the drag holds; where that is the right or bottom one, the
	// drag's point follows it.
	const auto narrowest = [&](bool right) {
		if (at(r) - at(l) >= wmin) return;
		if (!right) return put(l, at(r) - wmin);
		const int32_t by = at(l) - at(r) + wmin;
		put(r, at(r) + by);
		state.drag_x() = state.drag_x().get() + by;
	};
	const auto shortest = [&](bool bottom) {
		if (at(b) - at(t) >= hmin) return;
		if (!bottom) return put(t, at(b) - hmin);
		const int32_t by = at(t) - at(b) + hmin;
		put(b, at(b) + by);
		state.drag_y() = state.drag_y().get() + by;
	};
	bool companion_moved = false;
	bool resized = true;
	switch (hit) {
	case 2:
		resized = false;
		if (!framed) {
			shift(area);
		} else {
			shift(outer);
			if (const Window companion = *w.companion()) {
				const UiRect companion_area = civ3::cast<UiRect>(c, companion.area_left());
				companion_rect.left() = companion_area.left();
				companion_rect.top() = companion_area.top();
				companion_rect.right() = companion_area.right();
				companion_rect.bottom() = companion_area.bottom();
				shift(companion_area);
				platform::rect::unite(civ3::rect_storage(c, companion_rect), civ3::rect_storage(c, companion_rect), civ3::rect_storage(c, companion_area));
				companion_moved = true;
			}
		}
		break;
	case 10:
		if (!dx) { resized = false; break; }
		put(l, at(l) + dx);
		narrowest(false);
		break;
	case 11:
		if (!dx) { resized = false; break; }
		put(r, at(r) + dx);
		state.drag_x() = state.drag_x().get() + dx;
		narrowest(true);
		break;
	case 12:
		if (!dy) { resized = false; break; }
		put(t, at(t) + dy);
		shortest(false);
		break;
	case 15:
		if (!dy) { resized = false; break; }
		put(b, at(b) + dy);
		state.drag_y() = state.drag_y().get() + dy;
		shortest(true);
		break;
	case 13:
		put(l, at(l) + dx);
		put(t, at(t) + dy);
		shortest(false);
		narrowest(false);
		break;
	case 14:
		put(r, at(r) + dx);
		put(t, at(t) + dy);
		state.drag_x() = state.drag_x().get() + dx;
		shortest(false);
		narrowest(true);
		break;
	case 16:
		put(l, at(l) + dx);
		put(b, at(b) + dy);
		state.drag_y() = state.drag_y().get() + dy;
		shortest(true);
		narrowest(false);
		break;
	case 17:
		put(r, at(r) + dx);
		put(b, at(b) + dy);
		state.drag_x() = state.drag_x().get() + dx;
		state.drag_y() = state.drag_y().get() + dy;
		shortest(true);
		narrowest(true);
		break;
	}
	if (resized) Window(c, w.routing_root()).resize_at(c, depth, at(r) - at(l), at(b) - at(t), 0, 0);
	invalidated(after);
	platform::rect::unite(civ3::rect_storage(c, before), civ3::rect_storage(c, before), civ3::rect_storage(c, after));
	// The picture popup's companion (0x0049f8e0) moves only with a framed caption.
	if (w.companion() && companion_moved)
		platform::rect::unite(civ3::rect_storage(c, before), civ3::rect_storage(c, before), civ3::rect_storage(c, companion_rect));
	direct_at<window_update_clip>(c, depth, w, w.clip_area());
	state.presenting() = 1;
	direct_at<windows_redraw>(c, depth, before, Window(c, 0));
	direct_at<window_present_rectangle>(c, depth, before);
	const uint32_t result = 0u;
	state.presenting() = 0;
	return result;
}

// paint(rect): the windows redrawn in `rect` and it presented.
uint32_t engine_sink_paint(rc::Cpu& c, WindowEventSink, UiRect rect) {
	direct<windows_redraw>(c, rect, Window(c, 0));
	direct<window_present_rectangle>(c, rect);
	return 0u;
}

// hit_test(x, y): where on the game's own window frame the screen point is,
// as WM_NCHITTEST's codes, where it has a frame and no window is dragged;
// else the client (1). A fixed window has its caption (2) above its title's
// height; a resizable one has corners (13, 14, 16, 17) and edges (10, 11,
// 12, 15) half its frame's top wide, then the caption, and otherwise no
// part of it (0).
uint32_t engine_sink_hit_test(rc::Cpu& c, WindowEventSink, int32_t screen_x, int32_t screen_y) {
	const Window w = *host_window(c);
	if (!w || window_system(c).drag_window() || !(w.style() & Window::child)) return 1;
	constexpr uint32_t depth = 0x10;
	civ3::storage_t<UiRect> bounds_storage{};
	const UiRect bounds = civ3::local_view<UiRect>(bounds_storage);
	window_graphics(c)->window_rect_at(c, depth, bounds);
	const int32_t x = screen_x - bounds.left().get(), y = screen_y - bounds.top().get();
	const int32_t edge = w.frame_top() / 2;
	const int32_t caption = w.flags() & 0x10 ? w.frame_width().get() : w.frame_top().get();
	if (!(w.flags() & 0x400)) return y < caption ? 2 : 1;
	const int32_t last_y = w.bottom() - w.top() - edge - 1;
	if (x < edge) return y < edge ? 13 : y <= last_y ? 10 : 16;
	if (x > w.right() - w.left() - edge - 1) return y < edge ? 14 : y <= last_y ? 11 : 17;
	if (y < edge) return 12;
	if (y > last_y) return 15;
	return y < caption ? 2 : 0;
}

// wheel(delta, x, y): the cursor of the window under the pointer, and the
// wheel to it where the pointer is not on its frame.
uint32_t engine_sink_wheel(rc::Cpu& c, WindowEventSink, int32_t delta, int32_t input_x, int32_t input_y) {

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr());
	direct<window_cursor_update>(c, window, 1, -1, -1);
	if (!window || window_system(c).pointer_in_frame()) return 0u;
	return window.input_wheel(c, delta, x.get(), y.get());
}

// A drag continues, otherwise the old window sees the pointer leave and the
// new window sees its new coordinates.
uint32_t engine_sink_mouse_move(rc::Cpu& c, WindowEventSink, int32_t original_x, int32_t original_y) {
	int32_t original_x_slot_storage = original_x;
	int32_t original_y_slot_storage = original_y;
	const WindowSystemState state = window_system(c);
	if (const Window dragged = *state.drag_window()) return direct<window_drag>(c, dragged, original_x, original_y);

	const Local<int32_t> x = civ3::local_view<int32_t>(original_x_slot_storage), y = civ3::local_view<int32_t>(original_y_slot_storage);
	const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr());
	direct<window_cursor_update>(c, window, 1, -1, -1);
	if (!window) return 0u;
	if (const Window last = *state.moved_over(); last && window != last) {
		const Window holder = *state.input_holder();
		if (!holder || holder == last) {
			last.input_leave(c, x.get(), y.get());
			direct<ui::region_map_hide_tip>(c, state.moved_over()->regions());
		}
	}
	state.moved_over() = window;
	return window.input_move(c, x.get(), y.get(), state.pointer_in_frame().get());
}

// A caption or edge hit starts a drag; other presses go to the window.
uint32_t engine_sink_left_down(rc::Cpu& c, WindowEventSink, uint32_t twice, int32_t input_x, int32_t input_y) {

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	const WindowSystemState state = window_system(c);
	if (const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr())) {
		const bool host = window == *host_window(c);
		const bool on_frame = state.pointer_in_frame().get() != 0;
		if (!(host && on_frame)) {
			if ((on_frame || (window.flags() & 0x4000000)) && x >= 0 && y >= 0) {
				if (const int32_t hit = window.hit_frame(c, x.get(), y.get())) {
					direct<window_register>(c, window);
					if (hit == 2 || (hit > 9 && hit <= 17)) {
						state.drag_hit() = static_cast<uint32_t>(hit);
						state.drag_window() = window;
						state.drag_x() = x.get();
						state.drag_y() = y.get();
						return 0u;
					}
				}
			}
			window.input_left_down(c, twice, x.get(), y.get(), state.pointer_in_frame().get());
		}
	}
	return press_hooks(c, state.left_press_callback(), x.get(), y.get());
}

uint32_t engine_sink_left_up(rc::Cpu& c, WindowEventSink, int32_t input_x, int32_t input_y) {
	const WindowSystemState state = window_system(c);
	state.drag_window() = nullptr;

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr());
	return window ? window.input_left_up(c, x.get(), y.get(), state.pointer_in_frame().get()) : 0;
}

uint32_t engine_sink_right_down(rc::Cpu& c, WindowEventSink, uint32_t twice, int32_t input_x, int32_t input_y) {

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	const WindowSystemState state = window_system(c);
	if (const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr()))
		window.input_right_down(c, twice, x.get(), y.get(), state.pointer_in_frame().get());
	return press_hooks(c, state.right_press_callback(), x.get(), y.get());
}

uint32_t engine_sink_right_up(rc::Cpu& c, WindowEventSink, int32_t input_x, int32_t input_y) {
	const WindowSystemState state = window_system(c);
	state.drag_window() = nullptr;

	const Local<int32_t> x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	const Window window = direct<window_at_pointer>(c, x.ptr(), y.ptr());
	return window ? window.input_right_up(c, x.get(), y.get(), state.pointer_in_frame().get()) : 0;
}

// size(cx, cy): the screen object's resize, where there is one.
uint32_t engine_sink_size(rc::Cpu& c, WindowEventSink, int32_t width, int32_t height) {
	if (const Window screen = *host_window(c)) screen.resize(c, width, height, 0, 0);
	return 0u;
}

// key(vk, down): the key with the modifiers held to the window that takes
// input, then to the key hook where it is pressed, then the after-key hook.
uint32_t engine_sink_key(rc::Cpu& c, WindowEventSink, uint32_t key, uint32_t down) {
	if (platform::input::key_state(c, shift_key) & 0x8000) key |= shift_bit;
	if (platform::input::key_state(c, control_key) & 0x8000) key |= control_bit;
	if (platform::input::key_state(c, alt_key) & 0x8000) key |= alt_bit;
	if (const Window window = direct<engine_input_target>(c); window) window.input_key(c, key, down);
	if (const Code<void(uint32_t)> hook = key_hook(c); hook && down) hook(c, key);
	const Code<uint32_t()> after = after_key_hook(c);
	return after ? after(c) : 0;
}

// char(ch): to the window that takes input.
uint32_t engine_sink_char(rc::Cpu& c, WindowEventSink, uint32_t character) {
	const Window window = direct<engine_input_target>(c);
	return window ? window.input_character(c, character) : 0;
}

// The mouse clip follows activation while a window holds capture.
uint32_t engine_sink_activate(rc::Cpu& c, WindowEventSink, uint32_t active, uint32_t) {
	const Window captured = *captured_window(c);
	if (!active) {
		window_system(c).hovered_window() = nullptr;
		window_system(c).secondary_hovered_window() = nullptr;
		return captured ? platform::input::confine_cursor(c, false) : 0;
	}
	return captured ? direct<window_capture>(c, captured, capture_bounds(c)) : 0;
}

// timer(timer): an engine timer's posted tick (message 0x401). A one-shot
// timer stops at its second tick; while a timer is selected only it fires;
// none fires while the pump is masked.
// Its result is what the original leaves in eax: the mask, the stop's, the
// selected timer or the method's.
civ3::Word engine_sink_timer(rc::Cpu& c, WindowEventSink, EngineTimer timer) {
	timer.posted() = 0;
	if (const uint32_t mask = civ3::engine::engine_pump_mask(c).get()) return mask;
	const uint32_t flags = timer.flags();
	if (flags & 1) {
		if (flags & 2) return direct<timer_stop>(c, timer);
		timer.flags() = flags | 2;
	}
	const EngineTimer selected = *selected_timer(c);
	if (selected && timer != selected) return selected;
	if (const TimerCallback callback = timer.callback()) callback(c, timer.first_argument());
	if (const TimerMethod method = timer.method()) return method(c, timer.first_argument(), timer.second_argument());
	return 0u;
}

// The old network layer's message (0x402): its manager's poll, but no code
// makes the manager, so there is nothing to poll.
void engine_sink_network(rc::Cpu& c, WindowEventSink) {
	static_cast<void>(legacy_network_manager(c).get());
}

} // namespace civ3::engine

CIV3_ADAPTER(window_drag, civ3::engine::window_drag);
CIV3_ADAPTER(engine_sink_hit_test, civ3::engine::engine_sink_hit_test);
CIV3_ADAPTER(engine_sink_wheel, civ3::engine::engine_sink_wheel);
CIV3_ADAPTER(engine_sink_mouse_move, civ3::engine::engine_sink_mouse_move);
CIV3_ADAPTER(engine_sink_left_down, civ3::engine::engine_sink_left_down);
CIV3_ADAPTER(engine_sink_left_up, civ3::engine::engine_sink_left_up);
CIV3_ADAPTER(engine_sink_right_down, civ3::engine::engine_sink_right_down);
CIV3_ADAPTER(engine_sink_right_up, civ3::engine::engine_sink_right_up);
CIV3_ADAPTER(engine_sink_size, civ3::engine::engine_sink_size);
CIV3_ADAPTER(engine_sink_char, civ3::engine::engine_sink_char);
CIV3_ADAPTER(engine_sink_activate, civ3::engine::engine_sink_activate);
CIV3_ADAPTER(engine_sink_paint, civ3::engine::engine_sink_paint);
CIV3_ADAPTER(engine_sink_key, civ3::engine::engine_sink_key);
CIV3_ADAPTER(engine_sink_timer, civ3::engine::engine_sink_timer);
CIV3_ADAPTER(engine_sink_network, civ3::engine::engine_sink_network);
