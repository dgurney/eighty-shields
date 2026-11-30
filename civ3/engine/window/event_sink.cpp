// The event sink that jgl's window procedure calls: its slots for the
// window's size, paint, hit test, keys, characters, the mouse's wheel,
// presses and releases, moves (with the drag of a window's frame they
// continue), activation, timer messages and the old network layer's message.

#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/global.h"

#include <array>
#include "civ3/ui/regions.h"
#include "civ3/engine/rectangle.h"
#include "platform/input.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

constexpr platform::input::Key shift_key = platform::input::Key::shift, control_key = platform::input::Key::control,
                              alt_key = platform::input::Key::alt;
constexpr uint32_t shift_bit = 0x10000, control_bit = 0x20000, alt_bit = 0x40000;
CIV3_GLOBAL(selected_timer, timer_selected, EngineTimer*);
CIV3_GLOBAL(legacy_network_manager, legacy_network_manager, void*);

uint32_t press_hooks(uint32_t (*callback)(int32_t, int32_t), int32_t x, int32_t y) {
	if (callback) callback(x, y);
	const auto after = window_system().after_key;
	return after ? after() : 0;
}

} // namespace

} // namespace civ3::engine

// drag(x, y), of the window that ui_defaults+0x58 drags: the move's, which
// jumps to it with its own arguments. The drag of the window's frame on to
// the pointer's (x, y) (turned into the window's coordinates in place), from the
// point ui_defaults+0x5c had: its caption (2) moves it; an edge or corner
// (10 to 17) resizes its outer rectangle, no smaller than its frame's
// minimums, and resizes its routing root (slot 0xc) to it, the drag's point
// following the right and bottom edges. The rectangles before and after,
// and the companion window's (+0x12c) as a framed window's move moves it
// too, are redrawn and presented.
uint32_t civ3::Window::drag(int32_t input_x, int32_t input_y) {
	Window* w = this;
	// The original's frame: 0x38 bytes of locals below four saved registers.

	int32_t& x = input_x, &y = input_y;
	int32_t min_w_storage{};
	int32_t min_h_storage{};
	int32_t& min_h = min_h_storage, &min_w = min_w_storage;
	UiRect after_storage{};
	UiRect before_storage{};
	UiRect* before = &before_storage, *after = &after_storage;
	UiRect companion_rect_storage{};
	UiRect* companion_rect = &companion_rect_storage;
	engine::WindowSystemState* state = &engine::window_system();
	const bool framed = w->style & Window::child;
	if (framed) w->Window::origin_from_screen(&x, &y);
	else w->Window::from_screen(&x, &y);
	const int32_t dx = x - state->drag_x, dy = y - state->drag_y;
	if (!dx && !dy) return 0u;
	min_w = w->minimum_frame_width;
	min_h = w->minimum_frame_height;
	w->Window::outer_size(&min_w, &min_h);
	const int32_t wmin = min_w, hmin = min_h;
	UiRect* area = reinterpret_cast<UiRect*>(&w->area_left), *outer(reinterpret_cast<UiRect*>(&w->left));
	const auto invalidated = [&](UiRect* rect) {
		UiRect* from = framed ? outer : area;
		rect->left = 0;
		rect->top = 0;
		rect->right = from->right - from->left;
		rect->bottom = from->bottom - from->top;
		if (framed) w->Window::invalidate_child(rect);
		else w->Window::invalidate(rect);
	};
	invalidated(before);
	const uint32_t hit = state->drag_hit;
	if (hit != 2 && (hit < 10 || hit > 17)) return hit - 2;
	const std::array<int32_t*, 4> edges = {&outer->left, &outer->top, &outer->right, &outer->bottom};
	const auto at = [&](uint32_t i) -> decltype(auto) { return *edges[i]; };
	const auto put = [&](uint32_t i, int32_t value) { *edges[i] = value; };
	const auto shift = [&](UiRect* rect) {
		rect->left = rect->left + dx;
		rect->top = rect->top + dy;
		rect->right = rect->right + dx;
		rect->bottom = rect->bottom + dy;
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
		state->drag_x = state->drag_x + by;
	};
	const auto shortest = [&](bool bottom) {
		if (at(b) - at(t) >= hmin) return;
		if (!bottom) return put(t, at(b) - hmin);
		const int32_t by = at(t) - at(b) + hmin;
		put(b, at(b) + by);
		state->drag_y = state->drag_y + by;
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
			if (Window* companion = w->companion) {
				UiRect* companion_area = reinterpret_cast<UiRect*>(&companion->area_left);
				companion_rect->left = companion_area->left;
				companion_rect->top = companion_area->top;
				companion_rect->right = companion_area->right;
				companion_rect->bottom = companion_area->bottom;
				shift(companion_area);
				civ3::set_rect(companion_rect, civ3::get_rect(companion_rect).united(civ3::get_rect(companion_area)));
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
		state->drag_x = state->drag_x + dx;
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
		state->drag_y = state->drag_y + dy;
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
		state->drag_x = state->drag_x + dx;
		shortest(false);
		narrowest(true);
		break;
	case 16:
		put(l, at(l) + dx);
		put(b, at(b) + dy);
		state->drag_y = state->drag_y + dy;
		shortest(true);
		narrowest(false);
		break;
	case 17:
		put(r, at(r) + dx);
		put(b, at(b) + dy);
		state->drag_x = state->drag_x + dx;
		state->drag_y = state->drag_y + dy;
		shortest(true);
		narrowest(true);
		break;
	}
	if (resized) static_cast<Window*>(w->routing_root)->resize(at(r) - at(l), at(b) - at(t), 0, 0);
	invalidated(after);
	civ3::set_rect(before, civ3::get_rect(before).united(civ3::get_rect(after)));
	// The picture popup's companion (0x0049f8e0) moves only with a framed caption.
	if (w->companion && companion_moved)
		civ3::set_rect(before, civ3::get_rect(before).united(civ3::get_rect(companion_rect)));
	w->Window::update_clip(&w->clip_area);
	state->presenting = 1;
	engine::windows_redraw(before, nullptr);
	engine::window_present_rectangle(before);
	const uint32_t result = 0u;
	state->presenting = 0;
	return result;
}

// paint(rect): the windows redrawn in `rect` and it presented.
uint32_t civ3::engine::WindowEventSink::paint_rect(UiRect* rect) {
	windows_redraw(rect, nullptr);
	window_present_rectangle(rect);
	return 0u;
}

// hit_test(x, y): where on the game's own window frame the screen point is,
// as Windows' hit-test codes, where it has a frame and no window is dragged;
// else the client (1). A fixed window has its caption (2) above its title's
// height; a resizable one has corners (13, 14, 16, 17) and edges (10, 11,
// 12, 15) half its frame's top wide, then the caption, and otherwise no
// part of it (0).
uint32_t civ3::engine::WindowEventSink::hit_test(int32_t screen_x, int32_t screen_y) {
	Window* w = host_window();
	if (!w || window_system().drag_window || !(w->style & Window::child)) return 1;
	UiRect bounds_storage{};
	UiRect* bounds = &bounds_storage;
	window_graphics()->window_rect(bounds);
	const int32_t x = screen_x - bounds->left, y = screen_y - bounds->top;
	const int32_t edge = w->frame_top / 2;
	const int32_t caption = w->flags & 0x10 ? w->frame_width : w->frame_top;
	if (!(w->flags & 0x400)) return y < caption ? 2 : 1;
	const int32_t last_y = w->bottom - w->top - edge - 1;
	if (x < edge) return y < edge ? 13 : y <= last_y ? 10 : 16;
	if (x > w->right - w->left - edge - 1) return y < edge ? 14 : y <= last_y ? 11 : 17;
	if (y < edge) return 12;
	if (y > last_y) return 15;
	return y < caption ? 2 : 0;
}

// wheel(delta, x, y): the cursor of the window under the pointer, and the
// wheel to it where the pointer is not on its frame.
uint32_t civ3::engine::WindowEventSink::wheel(int32_t delta, int32_t input_x, int32_t input_y) {

	int32_t& x = input_x, &y = input_y;
	Window* window = window_at_pointer(&x, &y);
	civ3::engine::window_cursor_update(window, 1, -1, -1);
	if (!window || window_system().pointer_in_frame) return 0u;
	return window->input_wheel(delta, x, y);
}

// A drag continues, otherwise the old window sees the pointer leave and the
// new window sees its new coordinates.
uint32_t civ3::engine::WindowEventSink::mouse_move(int32_t original_x, int32_t original_y) {
	int32_t original_x_slot_storage = original_x;
	int32_t original_y_slot_storage = original_y;
	WindowSystemState* state = &window_system();
	if (Window* dragged = state->drag_window) return dragged->Window::drag(original_x, original_y);

	int32_t& x = original_x_slot_storage, &y = original_y_slot_storage;
	Window* window = window_at_pointer(&x, &y);
	civ3::engine::window_cursor_update(window, 1, -1, -1);
	if (!window) return 0u;
	if (Window* last = state->moved_over; last && window != last) {
		Window* holder = state->input_holder;
		if (!holder || holder == last) {
			last->input_leave(x, y);
			ui::region_map_hide_tip(&state->moved_over->regions);
		}
	}
	state->moved_over = window;
	return window->input_move(x, y, state->pointer_in_frame);
}

// A caption or edge hit starts a drag; other presses go to the window.
uint32_t civ3::engine::WindowEventSink::left_down(uint32_t twice, int32_t input_x, int32_t input_y) {

	int32_t& x = input_x, &y = input_y;
	WindowSystemState* state = &window_system();
	if (Window* window = window_at_pointer(&x, &y)) {
		const bool host = window == host_window();
		const bool on_frame = state->pointer_in_frame != 0;
		if (!(host && on_frame)) {
			if ((on_frame || (window->flags & 0x4000000)) && x >= 0 && y >= 0) {
				if (const int32_t hit = window->hit_frame(x, y)) {
					window->Window::register_window();
					if (hit == 2 || (hit > 9 && hit <= 17)) {
						state->drag_hit = static_cast<uint32_t>(hit);
						state->drag_window = window;
						state->drag_x = x;
						state->drag_y = y;
						return 0u;
					}
				}
			}
			window->input_left_down(twice, x, y, state->pointer_in_frame);
		}
	}
	return press_hooks(state->left_press_callback, x, y);
}

uint32_t civ3::engine::WindowEventSink::left_up(int32_t input_x, int32_t input_y) {
	WindowSystemState* state = &window_system();
	state->drag_window = nullptr;

	int32_t& x = input_x, &y = input_y;
	Window* window = window_at_pointer(&x, &y);
	return window ? window->input_left_up(x, y, state->pointer_in_frame) : 0;
}

uint32_t civ3::engine::WindowEventSink::right_down(uint32_t twice, int32_t input_x, int32_t input_y) {

	int32_t& x = input_x, &y = input_y;
	WindowSystemState* state = &window_system();
	if (Window* window = window_at_pointer(&x, &y))
		window->input_right_down(twice, x, y, state->pointer_in_frame);
	return press_hooks(state->right_press_callback, x, y);
}

uint32_t civ3::engine::WindowEventSink::right_up(int32_t input_x, int32_t input_y) {
	WindowSystemState* state = &window_system();
	state->drag_window = nullptr;

	int32_t& x = input_x, &y = input_y;
	Window* window = window_at_pointer(&x, &y);
	return window ? window->input_right_up(x, y, state->pointer_in_frame) : 0;
}

// size(cx, cy): the screen object's resize, where there is one.
uint32_t civ3::engine::WindowEventSink::set_size(int32_t width, int32_t height) {
	if (Window* screen = host_window()) screen->resize(width, height, 0, 0);
	return 0u;
}

// key(vk, down): the key with the modifiers held to the window that takes
// input, then to the key hook where it is pressed, then the after-key hook.
uint32_t civ3::engine::WindowEventSink::key(uint32_t key, uint32_t down) {
	if (platform::input::was_key_down(shift_key)) key |= shift_bit;
	if (platform::input::was_key_down(control_key)) key |= control_bit;
	if (platform::input::was_key_down(alt_key)) key |= alt_bit;
	if (Window* window = engine_input_target(); window) window->input_key(key, down);
	if (const auto hook = window_system().key_hook; hook && down) hook(key);
	const auto after = window_system().after_key;
	return after ? after() : 0;
}

// char(ch): to the window that takes input.
uint32_t civ3::engine::WindowEventSink::character(uint32_t character) {
	Window* window = engine_input_target();
	return window ? window->input_character(character) : 0;
}

// The mouse clip follows activation while a window holds capture.
uint32_t civ3::engine::WindowEventSink::activate(uint32_t active, uint32_t) {
	Window* captured = captured_window();
	if (!active) {
		window_system().hovered_window = nullptr;
		window_system().secondary_hovered_window = nullptr;
		return captured ? platform::input::confine_cursor(false) : 0;
	}
	return captured ? captured->Window::capture(&capture_bounds()) : 0;
}

// timer(timer): an engine timer's posted tick (message 0x401). A one-shot
// timer stops at its second tick; while a timer is selected only it fires;
// none fires while the pump is masked.
// Its result is what the original leaves in eax: the mask, the stop's, the
// selected timer or the method's.
civ3::Word civ3::engine::WindowEventSink::on_timer(EngineTimer* timer) {
	timer->posted = 0;
	if (const uint32_t mask = civ3::engine::engine_pump_mask()) return mask;
	const uint32_t flags = timer->flags;
	if (flags & 1) {
		if (flags & 2) return timer->stop();
		timer->flags = flags | 2;
	}
	EngineTimer* selected = selected_timer();
	if (selected && timer != selected) return selected;
	if (const TimerCallback callback = timer->callback) callback(timer->first_argument);
	if (const TimerMethod method = timer->method) return method(timer->first_argument, timer->second_argument);
	return 0u;
}

// The old network layer's message (0x402): its manager's poll, but no code
// makes the manager, so there is nothing to poll.
void civ3::engine::WindowEventSink::on_network() {
	static_cast<void>(legacy_network_manager());
}

