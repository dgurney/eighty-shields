// Input propagates to the selected control before the containing window.
#include "civ3/engine/native/window_input.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "platform/input.h"



namespace civ3::engine {
namespace {

using PointerCallback = Code<uint32_t(uint32_t, uint32_t)>;
CIV3_GLOBAL(left_down_callback, engine_left_down_callback, PointerCallback);

bool disabled(civ3::Window window) {
	return (window.flags() & 0x200000) || (window.style() & 8);
}

Window selected(rc::Cpu& c, civ3::Window window) {
	const civ3::ControlList controls = window.controls();
	return controls.first() ? *controls.cursor()->control() : Window::none(c);
}

void notify(rc::Cpu& c, WindowEventHook hook) {
	if (hook) hook.notify(c);
}

} // namespace

uint32_t window_key_down(rc::Cpu& c, Window window, uint32_t character, uint32_t key) {
	if (disabled(window)) return 0;
	if (key == 13 || key == 0x1000d) window.invoke_button(c, -1);
	else if (key == 27) window.invoke_button(c, -2);
	if (window.controls().count()) {
		const Window control = selected(c, window);
		if (key == 9) control.advance_focus(c);
		else if (direct<window_key_down>(c, control, character, key)) return 1;
	}
	window_system(c).handling() = window;
	const Code<uint32_t(uint32_t, uint32_t)> callback = window.input_callbacks()[8].get().as<uint32_t(uint32_t, uint32_t)>();
	const uint32_t handled = callback ? callback(c, character, key) : 0;
	const uint32_t result = window.key_down(c, character, static_cast<int32_t>(key));
	notify(c, *window.event_hooks()[9]);
	return handled + result;
}

uint32_t window_key_up(rc::Cpu& c, const civ3::Window window, const uint32_t character) {
	if (disabled(window)) return 0;
	if (window.controls().count() && civ3::direct<civ3::engine::window_key_up>(c,
		selected(c, window), character))
		return 1;
	window_system(c).handling() = window;
	const Code<uint32_t(uint32_t)> callback = window.input_callbacks()[10].get().as<uint32_t(uint32_t)>();
	const uint32_t handled = callback ? callback(c, character) : 0;
	const uint32_t result = window.release_key(c, character);
	notify(c, *window.event_hooks()[11]);
	return handled + result;
}

namespace {

struct PointerWindow : Window {
	using Window::Window;
	CIV3_VIRTUAL(region_left_double_click, 0x34, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(left_double_click, 0x98, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_left_double_click, 0xbc, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_right_double_click, 0x30, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(right_double_click, 0x9c, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_right_double_click, 0xc0, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_left_up, 0x3c, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(left_up, 0x74, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_left_up, 0xa4, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_left_down, 0x40, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(left_down, 0x78, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_left_down, 0xa8, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_left_released, 0x48, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(left_released, 0x7c, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_left_released, 0xac, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_right_up, 0x38, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(right_up, 0x80, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_right_up, 0xb0, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_right_down, 0x44, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(right_down, 0x84, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_right_down, 0xb4, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(region_right_released, 0x4c, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(right_released, 0x88, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_right_released, 0xb8, void(uint32_t, uint32_t))
};

using RegionHandler = uint32_t (PointerWindow::*)(rc::Cpu&, uint32_t, uint32_t&&, uint32_t&&, const UiRect&) const;
using PointHandler = void (PointerWindow::*)(rc::Cpu&, uint32_t, uint32_t&, uint32_t&) const;

void pointer_event(rc::Cpu& c, PointerWindow window, uint32_t x, uint32_t y, uint32_t alternate,
                   uint32_t event, uint32_t normal_hook, uint32_t alternate_hook,
                   RegionHandler on_region, PointHandler on_window, PointHandler on_alternate) {
	if (disabled(window)) return;
	if (!alternate) {
		window_system(c).handling() = window;
		const PointerCallback callback = window.input_callbacks()[event].get().as<uint32_t(uint32_t, uint32_t)>();
		if (callback) callback(c, x, y);
	}
	if (event == 3) {
		if (const PointerCallback callback = left_down_callback(c)) callback(c, x, y);
	}
	if (alternate) {
		(window.*on_alternate)(c, 0, x, y);
		notify(c, *window.event_hooks()[alternate_hook]);
		return;
	}
	constexpr uint32_t depth = 24;

	civ3::storage_t<UiRect> rectangle_storage{};
	const UiRect rectangle = civ3::local_view<UiRect>(rectangle_storage);
	civ3::storage_t<uint32_t> detail_storage{};
	civ3::storage_t<uint32_t> id_storage{};
	const Local<uint32_t> id = civ3::local_view<uint32_t>(id_storage), detail = civ3::local_view<uint32_t>(detail_storage);
	const int32_t hit = direct_at<civ3::ui::region_map_at_rect>(c, depth, window.regions(), static_cast<int32_t>(x),
	                                                           static_cast<int32_t>(y), id.ptr(), detail.ptr(), rectangle);
	bool handled = false;
	if (hit >= 0)
		handled = (window.*on_region)(c, depth, id.get(), detail.get(), rectangle) != 0;
	if (!handled) (window.*on_window)(c, depth, x, y);
	notify(c, *window.event_hooks()[normal_hook]);
}

} // namespace

uint32_t window_left_double_click(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 0, 12, 22,
	              &PointerWindow::region_left_double_click_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::left_double_click_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_left_double_click_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_right_double_click(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 1, 13, 23,
	              &PointerWindow::region_right_double_click_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::right_double_click_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_right_double_click_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_left_up(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 2, 3, 16,
	              &PointerWindow::region_left_up_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::left_up_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_left_up_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_left_down(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 3, 4, 17,
	              &PointerWindow::region_left_down_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::left_down_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_left_down_at<uint32_t&, uint32_t&>);
	return 0;
}
// A button's release that a shown window gets wherever it is let go, after
// the window that held the pointer had its release inside it
// (window_route_left_up and window_route_right_up): the left's (slot 0x7c)
// and the right's (0x88). Nothing routes the middle button.
uint32_t window_left_released(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 4, 5, 18,
	              &PointerWindow::region_left_released_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::left_released_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_left_released_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_right_up(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 5, 6, 19,
	              &PointerWindow::region_right_up_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::right_up_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_right_up_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_right_down(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 6, 7, 20,
	              &PointerWindow::region_right_down_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::right_down_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_right_down_at<uint32_t&, uint32_t&>);
	return 0;
}
uint32_t window_right_released(rc::Cpu& c, Window window, uint32_t x, uint32_t y, uint32_t alternate) {
	pointer_event(c, window.as<PointerWindow>(), x, y, alternate, 7, 8, 21,
	              &PointerWindow::region_right_released_at<uint32_t, uint32_t, const UiRect&>,
	              &PointerWindow::right_released_at<uint32_t&, uint32_t&>, &PointerWindow::alternate_right_released_at<uint32_t&, uint32_t&>);
	return 0;
}

namespace {

bool non_character_key(rc::Cpu& c, uint32_t key) {
	if (key >= 0x60 && key <= 0x6f && key != 0x6c) return true;
	return !(platform::input::virtual_key(c, key & 0xfff8ffff, 2) & 0xffff);
}

bool scroll_key(rc::Cpu& c, civ3::Window window, uint32_t key, Window bar, uint32_t& handled) {
	if (!bar) return false;
	if (bar.key_down(c, 0, static_cast<int32_t>(key))) return true;
	if (!handled && non_character_key(c, key))
		handled = direct<window_key_down>(c, window, 0, key);
	return false;
}

} // namespace

uint32_t window_raw_key_down(rc::Cpu& c, const civ3::Window window, const uint32_t key) {
	if (disabled(window)) return 0;
	uint32_t handled = 0;
	if (window.controls().count()) {
		const civ3::Window control = selected(c, window);
		if (scroll_key(c, control, key, *control.scroll_v(), handled)) return 1;
		if (scroll_key(c, control, key, *control.scroll_h(), handled)) return 1;
		if (!control.scroll_v() && !control.scroll_h() && !handled && non_character_key(c, key) &&
		    direct<window_key_down>(c, control, 0, key)) return 1;
		if (civ3::direct<civ3::engine::window_raw_key_down>(c, control, key)) return 1;
	}
	if (scroll_key(c, window, key, *window.scroll_v(), handled)) return 1;
	if (scroll_key(c, window, key, *window.scroll_h(), handled)) return 1;
	if (!window.scroll_v() && !window.scroll_h() && !handled && non_character_key(c, key) &&
	    direct<window_key_down>(c, window, 0, key)) return 1;
	window_system(c).handling() = window;
	const Code<uint32_t(uint32_t)> callback = window.input_callbacks()[9].get().as<uint32_t(uint32_t)>();
	const uint32_t result = callback ? callback(c, key) : 0;
	const uint32_t answer = window.press_key(c, key);
	notify(c, *window.event_hooks()[10]);
	return result + answer;
}

} // namespace civ3::engine

CIV3_ADAPTER(window_key_down, civ3::engine::window_key_down);
CIV3_ADAPTER(window_key_up, civ3::engine::window_key_up);
CIV3_ADAPTER(window_raw_key_down, civ3::engine::window_raw_key_down);
CIV3_ADAPTER(window_left_double_click, civ3::engine::window_left_double_click);
CIV3_ADAPTER(window_right_double_click, civ3::engine::window_right_double_click);
CIV3_ADAPTER(window_left_up, civ3::engine::window_left_up);
CIV3_ADAPTER(window_left_down, civ3::engine::window_left_down);
CIV3_ADAPTER(window_left_released, civ3::engine::window_left_released);
CIV3_ADAPTER(window_right_up, civ3::engine::window_right_up);
CIV3_ADAPTER(window_right_down, civ3::engine::window_right_down);
CIV3_ADAPTER(window_right_released, civ3::engine::window_right_released);
