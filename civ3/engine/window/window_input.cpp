// Input propagates to the selected control before the containing window.
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/code.h"
#include "civ3/guest/global.h"
#include "platform/input.h"

namespace civ3::engine {
namespace {

using PointerCallback = Code<uint32_t(uint32_t, uint32_t)>;

bool disabled(civ3::Window* window) {
	return (window->flags & 0x200000) || (window->style & 8);
}

Window* selected(civ3::Window* window) {
	civ3::ControlList* controls = &window->controls;
	return controls->first ? controls->cursor->control : nullptr;
}

void notify(SoundProxy* hook) {
	if (hook) hook->play();
}

} // namespace

uint32_t window_key_down(Window* window, uint32_t character, uint32_t key) {
	if (disabled(window)) return 0;
	if (key == 13 || key == 0x1000d) window->invoke_button(-1);
	else if (key == 27) window->invoke_button(-2);
	if (window->controls.count) {
		Window* control = selected(window);
		if (key == 9) control->advance_focus();
		else if (window_key_down(control, character, key)) return 1;
	}
	window_system().handling = window;
	const Code<uint32_t(uint32_t, uint32_t)> callback = window->input_callbacks[8].as<uint32_t(uint32_t, uint32_t)>();
	const uint32_t handled = callback ? callback(character, key) : 0;
	const uint32_t result = window->key_down(character, static_cast<int32_t>(key));
	notify(window->event_hooks[9]);
	return handled + result;
}

uint32_t window_key_up(civ3::Window* window, const uint32_t character) {
	if (disabled(window)) return 0;
	if (window->controls.count && civ3::engine::window_key_up(selected(window), character))
		return 1;
	window_system().handling = window;
	const Code<uint32_t(uint32_t)> callback = window->input_callbacks[10].as<uint32_t(uint32_t)>();
	const uint32_t handled = callback ? callback(character) : 0;
	const uint32_t result = window->release_key(character);
	notify(window->event_hooks[11]);
	return handled + result;
}

namespace {

// The window's slots for a pointer event: a region's under the pointer,
// the window's, and its alternate's.
template <class Region, class Point, class Alternate>
void pointer_event(Window& window, uint32_t x, uint32_t y, uint32_t alternate, uint32_t event, uint32_t normal_hook, uint32_t alternate_hook, Region on_region, Point on_window, Alternate on_alternate) {
	if (disabled(&window)) return;
	if (!alternate) {
		window_system().handling = &window;
		const PointerCallback callback = window.input_callbacks[static_cast<int32_t>(event)].as<uint32_t(uint32_t, uint32_t)>();
		if (callback) callback(x, y);
	}
	if (event == 3) {
		if (const PointerCallback callback = window_system().left_press_callback.as<uint32_t(uint32_t, uint32_t)>()) callback(x, y);
	}
	if (alternate) {
		on_alternate(x, y);
		notify(window.event_hooks[static_cast<int32_t>(alternate_hook)]);
		return;
	}

	UiRect rectangle_storage{};
	UiRect* rectangle = &rectangle_storage;
	uint32_t detail_storage{};
	uint32_t id_storage{};
	uint32_t& id = id_storage, &detail = detail_storage;
	const int32_t hit = civ3::ui::region_map_at_rect(&window.regions, static_cast<int32_t>(x), static_cast<int32_t>(y), &id, &detail, rectangle);
	bool handled = false;
	if (hit >= 0)
		handled = on_region(uint32_t{id}, uint32_t{detail}, rectangle) != 0;
	if (!handled) on_window(x, y);
	notify(window.event_hooks[static_cast<int32_t>(normal_hook)]);
}

} // namespace

uint32_t window_left_double_click(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 0, 12, 22,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_left_double_click(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->left_double_click(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_left_double_click(px, py); });
	return 0;
}
uint32_t window_right_double_click(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 1, 13, 23,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_right_double_click(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->right_double_click(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_right_double_click(px, py); });
	return 0;
}
uint32_t window_left_up(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 2, 3, 16,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_left_up(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->left_button_up(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_left_up(px, py); });
	return 0;
}
uint32_t window_left_down(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 3, 4, 17,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_left_down(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->left_button_down(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_left_down(px, py); });
	return 0;
}
// A button's release that a shown window gets wherever it is let go, after
// the window that held the pointer had its release inside it
// (window_route_left_up and window_route_right_up): the left's (slot 0x7c)
// and the right's (0x88). Nothing routes the middle button.
uint32_t window_left_released(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 4, 5, 18,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_left_released(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->left_released(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_left_released(px, py); });
	return 0;
}
uint32_t window_right_up(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 5, 6, 19,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_right_up(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->right_up(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_right_up(px, py); });
	return 0;
}
uint32_t window_right_down(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 6, 7, 20,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_right_down(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->right_down(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_right_down(px, py); });
	return 0;
}
uint32_t window_right_released(Window* window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(*window, x, y, alternate, 7, 8, 21,
		[&](uint32_t id, uint32_t detail, UiRect* r) { return window->region_right_released(id, detail, r); },
		[&](uint32_t px, uint32_t py) { window->right_released(px, py); },
		[&](uint32_t px, uint32_t py) { window->alternate_right_released(px, py); });
	return 0;
}

namespace {

bool non_character_key(uint32_t key) {
	if (key >= 0x60 && key <= 0x6f && key != 0x6c) return true;
	return !(platform::input::key_to_char(static_cast<platform::input::Key>(key & 0xfff8ffff)) & 0xffff);
}

bool scroll_key(civ3::Window* window, uint32_t key, Window* bar, uint32_t& handled) {
	if (!bar) return false;
	if (bar->key_down(0, static_cast<int32_t>(key))) return true;
	if (!handled && non_character_key(key))
		handled = window_key_down(window, 0, key);
	return false;
}

} // namespace

uint32_t window_raw_key_down(civ3::Window* window, const uint32_t key) {
	if (disabled(window)) return 0;
	uint32_t handled = 0;
	if (window->controls.count) {
		civ3::Window* control = selected(window);
		if (scroll_key(control, key, control->scroll_v, handled)) return 1;
		if (scroll_key(control, key, control->scroll_h, handled)) return 1;
		if (!control->scroll_v && !control->scroll_h && !handled && non_character_key(key) &&
		    window_key_down(control, 0, key)) return 1;
		if (civ3::engine::window_raw_key_down(control, key)) return 1;
	}
	if (scroll_key(window, key, window->scroll_v, handled)) return 1;
	if (scroll_key(window, key, window->scroll_h, handled)) return 1;
	if (!window->scroll_v && !window->scroll_h && !handled && non_character_key(key) &&
	    window_key_down(window, 0, key)) return 1;
	window_system().handling = window;
	const Code<uint32_t(uint32_t)> callback = window->input_callbacks[9].as<uint32_t(uint32_t)>();
	const uint32_t result = callback ? callback(key) : 0;
	const uint32_t answer = window->press_key(key);
	notify(window->event_hooks[10]);
	return result + answer;
}

} // namespace civ3::engine

