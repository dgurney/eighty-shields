// The engine's input routing: the bridges from the platform's events to a
// window's key and pointer methods, which keep which window holds the
// pressed button, and the window that takes the input.
#include "civ3/guest/bytes.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/engine/native/window_input.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mdebug, "mdebug");

} // namespace source_literals
} // namespace

#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(typed_keys, typed_keys, uint8_t[10]);
CIV3_GLOBAL_INIT(typed_key_cursor, typed_keys_cursor, gaddr<uint8_t>, civ3::global_ptr<&typed_keys>());
CIV3_GLOBAL(window_last_key, window_last_key, uint32_t);
CIV3_GLOBAL(debug_window, debug_window, Window);
CIV3_GLOBAL(running_popup, popup_running, gaddr<Window>);

// A window of flag 0x200 takes no double clicks.
constexpr uint32_t no_double_click = 0x200;

// The window of a press: put at the top, given its parent's focus, and
// kept as the one that holds the pointer (the alternate's if `alternate`).
void press(Window window, uint32_t alternate) {
	civ3::engine::window_register(window);
	if (const Window parent = window.parent()->as<Window>()) parent.focus(window.as<Window>());
	const WindowSystemState state = window_system();
	(alternate ? state.secondary_hovered_window() : state.hovered_window()) = window;
	(alternate ? state.hovered_window() : state.secondary_hovered_window()) = nullptr;
}

// The window that held the pointer, which a release forgets; whether the
// release at (x, y) is inside the client area of `window`, which held it.
bool released_inside(Window window, int32_t x, int32_t y) {
	const WindowSystemState state = window_system();
	const Window first = *state.hovered_window();
	const Window holder = first ? first : *state.secondary_hovered_window();
	state.secondary_hovered_window() = nullptr;
	state.hovered_window() = nullptr;
	if (holder != window) return false;
	civ3::storage_t<civ3::UiRect> r_storage{};
	const civ3::UiRect r = civ3::local_view<civ3::UiRect>(r_storage);
	r.left() = 0;
	r.top() = 0;
	r.right() = static_cast<int32_t>(static_cast<uint32_t>(window.area_right()) - static_cast<uint32_t>(window.area_left()));
	r.bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.area_bottom()) - static_cast<uint32_t>(window.area_top()));
	return civ3::ui::rect_contains(x, y, r);
}

} // namespace

// A key's press or release, by `down`; a press is kept as the last key.
// The original first offers it to the older network layer's manager, which
// is never made.
uint32_t window_route_key(Window window, uint32_t key, uint32_t down) {
	if (!down) return window_key_up(window, key);
	window_last_key() = key;
	return window_raw_key_down(window, key);
}

// Whether the last `n` characters typed differ from `text`'s, read back
// from the ring of the last ten.
uint32_t key_sequence_differs(gaddr<const char> text, int32_t n) {
	const Bytes expected(text);
	const gaddr<uint8_t> start = typed_keys().ptr();
	gaddr<uint8_t> typed = typed_key_cursor().get();
	for (; n > 0; --n) {
		if (deref(typed).get() != expected.at<uint8_t>(static_cast<uint32_t>(n) - 1).get()) return 1;
		typed -= 1;
		if (typed < start) typed = start + 9;
	}
	return 0;
}

// A character typed: kept in the ring of the last ten, where "mdebug"
// shows or hides the debug window; then offered to the scroll bars (their
// slot 0x8c, with the last key) and to the window's key dispatch.
void window_character(Window window, uint8_t ch) {
	*typed_key_cursor() = ch;
	if (!key_sequence_differs(::source_literals::str_mdebug.ptr(), 6)) {
		const Window debug = debug_window();
		if (window_shown(debug)) ui::window_close(debug);
		else ui::window_open(debug, 0);
	}
	const gaddr<uint8_t> start = typed_keys().ptr();
	const gaddr<uint8_t> next = typed_key_cursor().get() + 1;
	typed_key_cursor().set(next >= start + 10 ? start : next);
	const uint32_t signed_ch = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(ch)));
	for (const Window bar : {*window.scroll_v(), *window.scroll_h()}) {
		if (bar && bar.key_down(signed_ch, static_cast<int32_t>(window_last_key().get()))) return;
	}
	window_key_down(window, signed_ch, window_last_key().get());
}

// The pointer's move over the window (the body at 0x00605790 that this
// entry jumps to): a disabled window (flag 0x200000) or one in a modal
// loop's pause (style 8) ignores it. The alternate move goes to slot 0xa0;
// the primary one to the window's callback at +0x238, then the hit region's
// handler (slot 0x50, which the region's hover follows) or, where none
// takes it, slot 0x6c. Each notifies its hook. The region's id and detail
// go where the original keeps them, in the dead slots of x and y.
void window_route_move(Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	uint32_t x_slot_storage = x;
	uint32_t y_slot_storage = y;
	if ((window.flags() & 0x200000) || (window.style() & 8)) return;
	if (alternate) {
		window.alternate_mouse_move(x, y);
		if (const WindowEventHook hook(window.event_hooks()[15]); hook) hook.notify();
		return;
	}
	window_system().handling() = window;
	if (const Code<void(uint32_t, uint32_t)> callback = window.unknown_238(); callback) callback(x, y);

	const Local<uint32_t> id = civ3::local_view<uint32_t>(x_slot_storage), detail = civ3::local_view<uint32_t>(y_slot_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const RegionMap regions = window.regions();
	bool handled = false;
	if (ui::region_map_at_rect(regions, static_cast<int32_t>(x), static_cast<int32_t>(y), id.ptr(), detail.ptr(), rect) >= 0) {
		handled = window.region_mouse_move(id.get(), detail.get(), rect) != 0;
		ui::region_map_hover(regions, static_cast<int32_t>(id.get()), static_cast<int32_t>(detail.get()), window);
	} else {
		ui::region_map_hide_tip(regions);
	}
	if (!handled) window.mouse_move(x, y);
	if (const WindowEventHook hook(window.event_hooks()[2]); hook) hook.notify();
}

// The left button pressed on the window (a double click first where
// `twice` and the window takes them). A form (slot 0x120, which the plain
// window's answers 0) gives a press on a hypertext link of the text drawn
// last on its surface to its handler of a link to a name (slot 0x164) or a
// number (0x160). A zero response consumes the press (0x00608b07).
void window_route_left_down(Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate) {
	press(window, alternate);
	window_system().left_pressed() = 1;
	if (twice && !(window.flags() & no_double_click))
		window_left_double_click(window, x, y, alternate);
	if (window.has_drawing_surface()) {
		const civ3::Surface surface = window.as<civ3::Form>().surface();
		civ3::storage_t<uint32_t> index_storage{};
		const Local<uint32_t> index = civ3::local_view<uint32_t>(index_storage);
		const RegionMap links = surface.link_spots();
		if (civ3::ui::region_map_at(links, static_cast<int32_t>(x), static_cast<int32_t>(y), index.ptr(), nullptr) >= 0) {
			const uint32_t i = index.get();
			const int32_t target = surface.link_targets()[i];
			const uint32_t continue_click =
				target == -1 ? window.follow_name_link(i, surface.link_names()[i].get())
				             : window.follow_number_link(i, target);
			if (!continue_click) return;
		}
	}
	window_left_down(window, x, y, alternate);
}

// The left button released: the window that held the pointer gets its
// release where it is inside its client area, and a shown window its
// slot's other release.
void window_route_left_up(Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	if (released_inside(window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		window_left_up(window, x, y, alternate);
	if (civ3::engine::window_shown(window))
		window_left_released(window, x, y, alternate);
}

// The right button pressed, as the left's without the hit regions.
void window_route_right_down(Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate) {
	press(window, alternate);
	window_system().left_pressed() = 0;
	if (twice && !(window.flags() & no_double_click))
		window_right_double_click(window, x, y, alternate);
	window_right_down(window, x, y, alternate);
}

// The right button released: as the left's, with the other release always.
void window_route_right_up(Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	if (released_inside(window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		window_right_up(window, x, y, alternate);
	window_right_released(window, x, y, alternate);
}

// The window that takes the input: the modal window's (the running popup's
// while one runs), else the one that holds it or the shown one; kept at
// ui_defaults+0x74, and given as its drawing owner where that is shown.
Window engine_input_target() {
	const WindowSystemState state = window_system();
	Window target = *state.modal_window();
	if (target) {
		if (const Window popup = *running_popup()) target = popup;
	} else {
		target = *state.keyboard_focus();
		if (!target) target = *state.fallback_input();
	}
	state.current_input_target() = target;
	if (!target) return Window::none();
	const Window owner = *target.routing_root();
	return owner && window_shown(owner) ? owner : Window::none();
}

} // namespace civ3::engine

