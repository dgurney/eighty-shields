// The main screen's small methods and slots (civ3/include/civ3/ui/main_screen.h):
// its deleting destructor, the mouse wheel's scroll, the end of a mode, the
// zoom's toggle, the Tab key's voice, the ambient sound's timer, the
// right-click menu's scroll by its More item, and the destructors of two
// popups nothing shows.

#include "platform/input.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/prefs.h"

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(cursor_update);
CIV3_HAND_WRITTEN(window_route_key);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(context_menu_draw_item);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(sound_set_pan);
CIV3_HAND_WRITTEN(sound_set_pitch);
CIV3_HAND_WRITTEN(sound_play);
CIV3_HAND_WRITTEN(timer_set);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(main_screen_mode_target);
CIV3_HAND_WRITTEN(main_screen_mode_path);
CIV3_HAND_WRITTEN(main_screen_destruct);
CIV3_HAND_WRITTEN(right_click_menu_destruct);
CIV3_HAND_WRITTEN(game_popup_destruct);
CIV3_RECOMPILED(voice_transmit_start);
CIV3_RECOMPILED(voice_transmit_stop);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The right-click menu's scroll's direction (right_click_menu_scroll's
// second dword): 1 down, -1 up, the way its More item pages
// (context_menu_more, 0x004d7bf0).
constexpr uint32_t scroll_direction_at = 0x21b8;
// The interface's sounds, 0x6c bytes each (interface_sounds).
constexpr uint32_t sound_size = 0x6c;

} // namespace

uint32_t main_screen_delete(rc::Cpu& c, MainScreen self, uint32_t flags) {
	call_method(c, civ3_main_screen_destruct, self.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t right_click_menu_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	call_method(c, civ3_right_click_menu_destruct, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

// The deleting destructors of the parts' vtables, which take their part
// back to the object: the right-click menu's and the main screen's surface
// part (0x274) and the main screen's DataIO part (0x574).
uint32_t right_click_menu_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<right_click_menu_delete>(c, part - Form::surface_at, flags);
}
uint32_t main_screen_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<main_screen_delete>(c, MainScreen(c, part - Form::surface_at), flags);
}
uint32_t main_screen_dataio_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<main_screen_delete>(c, MainScreen(c, part - MainScreen::dataio_at), flags);
}

uint32_t main_screen_record_size(rc::Cpu& c, uint32_t dataio) { return method_at(c, 0, civ3_dataio_record_size, dataio); }

void main_screen_paint(rc::Cpu& c, MainScreen self) {
	// Its drawing is the animator's: the map drawn anew, but as the game quits.
	if (!rc::rd32(c.mem, globals::quit_game)) Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
}

void main_screen_wheel(rc::Cpu& c, MainScreen self, int32_t delta, int32_t, int32_t) {
	// The step of a scroll, which the callee writes where the original has
	// it: the width 8 bytes and the height 4 below the return address.
	constexpr uint32_t depth = 0x14;
	const uint32_t width = c.esp - 8, height = c.esp - 4;
	direct_at<main_screen_tile_size>(c, depth, self, gaddr<int32_t>(width), gaddr<int32_t>(height));
	int32_t x = self.scroll_x(), y = self.scroll_y();
	// Two steps a notch of the wheel (WHEEL_DELTA, 120), across with Shift.
	const int32_t notches = delta / -120;
	if (static_cast<uint8_t>(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8))
		x += 2 * notches * Field<int32_t>(c.mem, width);
	else
		y += 2 * notches * Field<int32_t>(c.mem, height);
	direct_at<main_screen_scroll_to>(c, depth, self, x, y, 0, uint8_t{0});
}

int32_t main_screen_end_mode(rc::Cpu& c, MainScreen self) {
	const int32_t mode = self.mode_5() ? 5 : self.mode().get();
	if (!mode) return 0;
	const bool range_shown = Field<int32_t>(c.mem, globals::map_range_shown) != 0;
	if (self.mode()) {
		self.mode() = 0;
		self.mode_5() = 0;
		call_method(c, civ3_window_set_cursor, self.addr, {u32(MainScreen::mode_7f00)});
		call(c, civ3_cursor_update);
	}
	self.unknown_4ed4() = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1.
	constexpr uint32_t depth = 0x14;
	const uint32_t tile_x = c.esp - 4, tile_y = c.esp - 8;
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr,
	              {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, tile_y})) {
		method_at(c, depth, civ3_main_screen_mode_target, self.addr, {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, tile_y)});
		if (self.mode() && self.mode() != MainScreen::mode_7f00) method_at(c, depth, civ3_main_screen_mode_path, self.addr);
	}
	Field<int32_t>(c.mem, globals::map_range_shown) = 0;
	if (range_shown) call_virtual(c, self.addr, Window::refresh);
	return mode;
}

void main_screen_toggle_zoom(rc::Cpu& c, MainScreen self) {
	// The middle of the tiles shown, on the map's diagonal grid, which the
	// map is centred on again at the other zoom.
	int32_t x = (self.screen_tile_left() + self.screen_tile_right()) / 2;
	const int32_t y = (self.screen_tile_top() + self.screen_tile_bottom()) / 2;
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	Field<uint8_t> zoomed(c.mem, globals::map_zoomed);
	zoomed = !zoomed;
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_map_zoom), zoomed ? 1 : 0, 0);
	direct<main_screen_center_on>(c, self, x - 1, y - 1, 0, 1, uint8_t{0});
}

void main_screen_route_key(rc::Cpu& c, MainScreen self, int32_t key, int32_t down) {
	// Tab speaks to the other players of a network game while it is held.
	if (key == 9) {
		if (down)
			call(c, civ3_voice_transmit_start);
		else
			call(c, civ3_voice_transmit_stop);
	}
	call_method(c, civ3_window_route_key, self.addr, {u32(key), u32(down)});
}

void main_screen_ambient_sound(rc::Cpu& c, MainScreen self) {
	// One of the interface's sounds 0x37 to 0x3e, panned and pitched at
	// random, then the timer set for the next in 30 to 60 s.
	const int32_t pan = static_cast<int32_t>((static_cast<int32_t>(call(c, civ3_rand)) % 0x7f) & 0xffff) - 0x3f;
	const int32_t pick = static_cast<int32_t>(call(c, civ3_rand)) % 8;
	self.ambient_sound() = 0x3e - static_cast<int32_t>(u32(pick) & 0xffff);
	const auto sound = [&] { return globals::interface_sounds + sound_size * u32(self.ambient_sound()); };
	call_method(c, civ3_sound_set_pan, sound(), {u32(pan)});
	const int32_t pitch = static_cast<int32_t>((static_cast<int32_t>(call(c, civ3_rand)) % 0x4b0) & 0xffff) - 0x258;
	call_method(c, civ3_sound_set_pitch, sound(), {u32(pitch)});
	call_method(c, civ3_sound_play, sound());
	const uint32_t wait = (u32(static_cast<int32_t>(call(c, civ3_rand)) % 0x7530) & 0xffff) + 0x7530;
	call_method(c, civ3_timer_set, self.addr + MainScreen::turn_timer_at, {entries::main_screen_timer_tick, self.addr, wait, 5});
}

void main_screen_timer_tick(rc::Cpu& c, uint32_t screen) {
	if (screen) direct<main_screen_ambient_sound>(c, MainScreen(c, screen));
}

void right_click_menu_flip_scroll(rc::Cpu& c, uint32_t self) {
	Field<int32_t> direction(c.mem, self + scroll_direction_at);
	direction = direction < 0 ? 1 : -1;
	const uint32_t state = globals::menu_scroll_arrows + 0x2c * (direction > 0 ? 1u : 0u);
	direct<context_menu_set_state>(c, ContextMenu(c, self), -2, state);
	const int32_t item = direct<context_menu_find>(c, ContextMenu(c, self), -2);
	call_method(c, civ3_context_menu_draw_item, self, {u32(item), 0});
}

void right_click_menu_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t, int32_t) {
	// The menu's hook, for its More item, where `delta` goes against the
	// scroll's direction; the menu refreshed where it answers.
	const uint32_t hook = ContextMenu(c, self).hook();
	if (!hook) return;
	const int32_t direction = Field<int32_t>(c.mem, self + scroll_direction_at);
	if (!((delta < 0 && direction > 0) || (delta > 0 && direction < 0))) return;
	if (call_indirect(c, hook, {0xfffffffe, self})) call_virtual(c, self, Window::refresh);
}

// The right-click menu's scroll by pages (right_click_menu_scroll): the
// first item shown, the direction, the split's flag, the last item, the
// first, the page's count and the More item's flag.
namespace scroll {
constexpr uint32_t top = 0x21b4, direction = 0x21b8, split = 0x21bc, last = 0x21c0, first = 0x21c4, page = 0x21c8,
                   arrow_shown = 0x21cc;
} // namespace scroll

// A long menu split into pages of `count` from `first` to `last`: the items
// past the first page hidden, and its More item (id -2, labels' 0xb98) with
// the down arrow, which context_menu_more pages by.
void context_menu_split(rc::Cpu& c, ContextMenu self, int32_t first, int32_t last, int32_t count) {
	constexpr uint32_t depth = 8;
	const auto at = [&](uint32_t off) { return Field<int32_t>(c.mem, self.addr + off); };
	at(scroll::last) = last;
	at(scroll::top) = first;
	at(scroll::first) = first;
	at(scroll::direction) = 1;
	at(scroll::page) = count;
	rc::wr8(c.mem, self.addr + scroll::split, 1);
	self.hook() = entries::context_menu_more;
	rc::wr8(c.mem, self.addr + scroll::arrow_shown, 1);
	for (int32_t i = self.count() - 1; i >= at(scroll::first) + at(scroll::page); --i) direct_at<context_menu_hide>(c, depth, self, i);
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + 0xb98);
	const uint32_t text = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
	direct_at<context_menu_add_item>(c, depth, self, -2, gaddr<int8_t>(text), false, 0);
	direct_at<context_menu_set_state>(c, depth, self, -2, globals::menu_scroll_arrows + 0x2c);
}

// The More item's hook (cdecl (item, menu)): a page on in the scroll's
// direction, the first item's page shown again before the last's; at the
// end the direction turned and the item's arrow with it. 0 for no menu.
uint32_t context_menu_more(rc::Cpu& c, int32_t item, uint32_t menu) {
	constexpr uint32_t depth = 8;
	if (!menu) return 0;
	const ContextMenu self(c, menu);
	const auto at = [&](uint32_t off) { return Field<int32_t>(c.mem, menu + off); };
	const int32_t count = at(scroll::page);
	uint32_t arrow;
	if (at(scroll::direction) < 1) {
		if (at(scroll::top) != at(scroll::first)) {
			at(scroll::top) = at(scroll::top) + at(scroll::direction);
			rc::wr8(c.mem, menu + scroll::arrow_shown, 0);
			direct_at<context_menu_hide>(c, depth, self, at(scroll::top) + count);
			direct_at<context_menu_show>(c, depth, self, at(scroll::top).get());
		}
		if (at(scroll::top) != at(scroll::first)) return 1;
		at(scroll::direction) = 1;
		arrow = globals::menu_scroll_arrows + 0x2c;
	} else {
		if (u32(at(scroll::top) + count) <= u32(at(scroll::last))) {
			direct_at<context_menu_hide>(c, depth, self, at(scroll::top).get());
			direct_at<context_menu_show>(c, depth, self, at(scroll::top) + count);
			at(scroll::top) = at(scroll::top) + at(scroll::direction);
		}
		if (u32(at(scroll::page) + at(scroll::top)) <= u32(at(scroll::last))) return 1;
		at(scroll::direction) = -1;
		arrow = globals::menu_scroll_arrows;
	}
	rc::wr8(c.mem, menu + scroll::arrow_shown, 1);
	direct_at<context_menu_set_state>(c, depth + 4, self, item, arrow);
	return 1;
}

void unused_game_popup_a_destroy(rc::Cpu& c) { call_method(c, civ3_game_popup_destruct, globals::unused_game_popup_a); }
void unused_game_popup_b_destroy(rc::Cpu& c) { call_method(c, civ3_game_popup_destruct, globals::unused_game_popup_b); }

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_delete, civ3::ui::main_screen_delete);
CIV3_ADAPTER(right_click_menu_delete, civ3::ui::right_click_menu_delete);
CIV3_ADAPTER(main_screen_wheel, civ3::ui::main_screen_wheel);
CIV3_ADAPTER(right_click_menu_part_delete, civ3::ui::right_click_menu_part_delete);
CIV3_ADAPTER(main_screen_part_delete, civ3::ui::main_screen_part_delete);
CIV3_ADAPTER(main_screen_dataio_delete, civ3::ui::main_screen_dataio_delete);
CIV3_ADAPTER(main_screen_record_size, civ3::ui::main_screen_record_size);
CIV3_ADAPTER(main_screen_paint, civ3::ui::main_screen_paint);
CIV3_ADAPTER(main_screen_end_mode, civ3::ui::main_screen_end_mode);
CIV3_ADAPTER(main_screen_toggle_zoom, civ3::ui::main_screen_toggle_zoom);
CIV3_ADAPTER(main_screen_route_key, civ3::ui::main_screen_route_key);
CIV3_ADAPTER(main_screen_ambient_sound, civ3::ui::main_screen_ambient_sound);
CIV3_ADAPTER(main_screen_timer_tick, civ3::ui::main_screen_timer_tick);
CIV3_ADAPTER(right_click_menu_flip_scroll, civ3::ui::right_click_menu_flip_scroll);
CIV3_ADAPTER(right_click_menu_wheel, civ3::ui::right_click_menu_wheel);
CIV3_ADAPTER(context_menu_split, civ3::ui::context_menu_split);
CIV3_ADAPTER(context_menu_more, civ3::ui::context_menu_more);
CIV3_ADAPTER(unused_game_popup_a_destroy, civ3::ui::unused_game_popup_a_destroy);
CIV3_ADAPTER(unused_game_popup_b_destroy, civ3::ui::unused_game_popup_b_destroy);
