// The engine's input routing: the bridges from the platform's events to a
// window's key and pointer methods, which keep which window holds the
// pressed button, and the window that takes the input.
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/window.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mdebug, "mdebug");

} // namespace source_literals
} // namespace

#include "civ3/ui/controls.h"
#include "civ3/ui/state.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(typed_keys, typed_keys, uint8_t[10]);
CIV3_GLOBAL_INIT(typed_key_cursor, typed_keys_cursor, uint8_t*, civ3::global_ptr<&typed_keys>());
CIV3_GLOBAL(window_last_key, window_last_key, uint32_t);

// A window of flag 0x200 takes no double clicks.
constexpr uint32_t no_double_click = 0x200;

// The window of a press: put at the top, given its parent's focus, and
// kept as the one that holds the pointer (the alternate's if `alternate`).
void press(Window* window, uint32_t alternate) {
	window->Window::register_window();
	if (Window* parent = static_cast<Window*>(window->parent)) parent->focus(static_cast<Window*>(window));
	WindowSystemState* state = &window_system();
	(alternate ? state->secondary_hovered_window : state->hovered_window) = window;
	(alternate ? state->hovered_window : state->secondary_hovered_window) = nullptr;
}

// The window that held the pointer, which a release forgets; whether the
// release at (x, y) is inside the client area of `window`, which held it.
bool released_inside(Window* window, int32_t x, int32_t y) {
	WindowSystemState* state = &window_system();
	Window* first = state->hovered_window;
	Window* holder = first ? first : state->secondary_hovered_window;
	state->secondary_hovered_window = nullptr;
	state->hovered_window = nullptr;
	if (holder != window) return false;
	civ3::UiRect r_storage{};
	civ3::UiRect* r = &r_storage;
	r->left = 0;
	r->top = 0;
	r->right = static_cast<int32_t>(static_cast<uint32_t>(window->area_right) - static_cast<uint32_t>(window->area_left));
	r->bottom = static_cast<int32_t>(static_cast<uint32_t>(window->area_bottom) - static_cast<uint32_t>(window->area_top));
	return civ3::ui::rect_contains(x, y, r);
}

} // namespace

} // namespace civ3::engine

// A key's press or release, by `down`; a press is kept as the last key.
// The original first offers it to the older network layer's manager, which
// is never made.
uint32_t civ3::Window::route_key(uint32_t key, uint32_t down) {
	Window* window = this;
	if (!down) return window->Window::key_up(key);
	engine::window_last_key() = key;
	return window->Window::raw_key_down(key);
}

namespace civ3::engine {

// Whether the last `n` characters typed differ from `text`'s, read back
// from the ring of the last ten.
uint32_t key_sequence_differs(const char* text, int32_t n) {
	const char* const expected = text;
	uint8_t* const start = reinterpret_cast<uint8_t*>(&typed_keys());
	uint8_t* typed = typed_key_cursor();
	for (; n > 0; --n) {
		if ((*typed) != static_cast<uint8_t>(expected[n - 1])) return 1;
		typed -= 1;
		if (typed < start) typed = start + 9;
	}
	return 0;
}

} // namespace civ3::engine

// A character typed: kept in the ring of the last ten, where "mdebug"
// shows or hides the debug window; then offered to the scroll bars (their
// slot 0x8c, with the last key) and to the window's key dispatch.
void civ3::Window::character(uint8_t ch) {
	Window* window = this;
	*engine::typed_key_cursor() = ch;
	if (!engine::key_sequence_differs(::source_literals::str_mdebug.ptr(), 6)) {
		Window* debug = static_cast<Window*>(&engine::debug_window());
		if (debug->Window::shown()) ui::window_close(debug);
		else ui::window_open(debug, 0);
	}
	uint8_t* const start = reinterpret_cast<uint8_t*>(&engine::typed_keys());
	uint8_t* const next = engine::typed_key_cursor() + 1;
	engine::typed_key_cursor() = next >= start + 10 ? start : next;
	const uint32_t signed_ch = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(ch)));
	for (Window* bar : {window->scroll_v, window->scroll_h}) {
		if (bar && bar->key_down(signed_ch, static_cast<int32_t>(engine::window_last_key()))) return;
	}
	window->Window::dispatch_key_down(signed_ch, engine::window_last_key());
}

// The pointer's move over the window (the body at 0x00605790 that this
// entry jumps to): a disabled window (flag 0x200000) or one in a modal
// loop's pause (style 8) ignores it. The alternate move goes to slot 0xa0;
// the primary one to the window's callback at +0x238, then the hit region's
// handler (slot 0x50, which the region's hover follows) or, where none
// takes it, slot 0x6c. Each notifies its hook. The region's id and detail
// go where the original keeps them, in the dead slots of x and y.
void civ3::Window::route_move(uint32_t x, uint32_t y, uint32_t alternate) {
	Window* window = this;
	uint32_t x_slot_storage = x;
	uint32_t y_slot_storage = y;
	if ((window->flags & 0x200000) || (window->style & 8)) return;
	if (alternate) {
		window->alternate_mouse_move(x, y);
		if (SoundProxy* hook(window->event_hooks[15]); hook) hook->play();
		return;
	}
	engine::window_system().handling = window;
	if (const auto callback = window->unknown_238; callback) callback(x, y);

	uint32_t& id = x_slot_storage, &detail = y_slot_storage;
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	RegionMap* regions = &window->regions;
	bool handled = false;
	if (ui::region_map_at_rect(regions, static_cast<int32_t>(x), static_cast<int32_t>(y), &id, &detail, rect) >= 0) {
		handled = window->region_mouse_move(id, detail, rect) != 0;
		ui::region_map_hover(regions, static_cast<int32_t>(id), static_cast<int32_t>(detail), window);
	} else {
		ui::region_map_hide_tip(regions);
	}
	if (!handled) window->mouse_move(x, y);
	if (SoundProxy* hook(window->event_hooks[2]); hook) hook->play();
}

// The left button pressed on the window (a double click first where
// `twice` and the window takes them). A form (slot 0x120, which the plain
// window's answers 0) gives a press on a hypertext link of the text drawn
// last on its surface to its handler of a link to a name (slot 0x164) or a
// number (0x160). A zero response consumes the press (0x00608b07).
void civ3::Window::route_left_down(uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate) {
	Window* window = this;
	engine::press(window, alternate);
	engine::window_system().left_pressed = 1;
	if (twice && !(window->flags & engine::no_double_click))
		window->Window::dispatch_left_double_click(x, y, alternate);
	if (window->has_drawing_surface()) {
		civ3::Surface* surface = static_cast<civ3::Surface*>(static_cast<civ3::Form*>(window));
		uint32_t index{};
		RegionMap* links = &surface->link_spots;
		if (civ3::ui::region_map_at(links, static_cast<int32_t>(x), static_cast<int32_t>(y), &index, nullptr) >= 0) {
			const uint32_t i = index;
			const int32_t target = surface->link_targets[static_cast<int32_t>(i)];
			const uint32_t continue_click =
				target == -1 ? window->follow_name_link(i, surface->link_names[static_cast<int32_t>(i)])
				             : window->follow_number_link(i, target);
			if (!continue_click) return;
		}
	}
	window->Window::dispatch_left_down(x, y, alternate);
}

// The left button released: the window that held the pointer gets its
// release where it is inside its client area, and a shown window its
// slot's other release.
void civ3::Window::route_left_up(uint32_t x, uint32_t y, uint32_t alternate) {
	Window* window = this;
	if (engine::released_inside(window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		window->Window::dispatch_left_up(x, y, alternate);
	if (window->Window::shown())
		window->Window::dispatch_left_released(x, y, alternate);
}

// The right button pressed, as the left's without the hit regions.
void civ3::Window::route_right_down(uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate) {
	Window* window = this;
	engine::press(window, alternate);
	engine::window_system().left_pressed = 0;
	if (twice && !(window->flags & engine::no_double_click))
		window->Window::dispatch_right_double_click(x, y, alternate);
	window->Window::dispatch_right_down(x, y, alternate);
}

// The right button released: as the left's, with the other release always.
void civ3::Window::route_right_up(uint32_t x, uint32_t y, uint32_t alternate) {
	Window* window = this;
	if (engine::released_inside(window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		window->Window::dispatch_right_up(x, y, alternate);
	window->Window::dispatch_right_released(x, y, alternate);
}

namespace civ3::engine {

// The window that takes the input: the modal window's (the running popup's
// while one runs), else the one that holds it or the shown one; kept at
// ui_defaults+0x74, and given as its drawing owner where that is shown.
Window* engine_input_target() {
	WindowSystemState* state = &window_system();
	Window* target = state->modal_window;
	if (target) {
		if (popup_running()) target = &(*popup_running());
	} else {
		target = state->keyboard_focus;
		if (!target) target = state->fallback_input;
	}
	state->current_input_target = target;
	if (!target) return nullptr;
	Window* owner = target->routing_root;
	return owner && owner->Window::shown() ? owner : nullptr;
}

} // namespace civ3::engine

