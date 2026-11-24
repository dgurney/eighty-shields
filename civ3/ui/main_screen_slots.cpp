#include "civ3/ui/native/screen_statics.h"
// The main screen's small methods and slots (civ3/include/civ3/ui/main_screen.h):
// its deleting destructor, the mouse wheel's scroll, the end of a mode, the
// zoom's toggle, the Tab key's voice, the ambient sound's timer, the
// right-click menu's scroll by its More item, and the destructors of two
// popups nothing shows.

#include "civ3/ui/front_end.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/ui/game_popup.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/source_literals.h"
#include "platform/input.h"
#include "civ3/net/layer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/context_menu_input.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/prefs.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

CIV3_GLOBAL(the_interface_sounds, interface_sounds, embed<SoundProxy>[63]);
CIV3_GLOBAL(unused_popup_a, unused_game_popup_a, GamePopup);
CIV3_GLOBAL(unused_popup_b, unused_game_popup_b, GamePopup);

RightClickScroll menu_scroll(const rc::Cpu& c, ContextMenu menu) {
	return {c, menu.addr + static_cast<uint32_t>(sizeof(ContextMenuLayout))};
}

} // namespace

uint32_t main_screen_delete(rc::Cpu& c, MainScreen self, uint32_t flags) {
	civ3::direct<civ3::ui::main_screen_destruct>(c, self.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t right_click_menu_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	direct<civ3::ui::right_click_menu_destruct>(c, civ3::ContextMenu(c, self));
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

// The deleting destructors of the parts' vtables, which take their part
// back to the object: the right-click menu's and the main screen's surface
// part (0x274) and the main screen's DataIO part (0x574).
uint32_t right_click_menu_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<right_click_menu_delete>(c, Form::from_surface(Surface(c, part)).addr, flags);
}
uint32_t main_screen_part_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<main_screen_delete>(c, MainScreen(c, Form::from_surface(Surface(c, part)).addr), flags);
}
uint32_t main_screen_dataio_delete(rc::Cpu& c, uint32_t part, uint32_t flags) {
	return direct<main_screen_delete>(c, MainScreen::from_cnsl(DataIO(c, part)), flags);
}

uint32_t main_screen_record_size(rc::Cpu& c, uint32_t dataio) { return civ3::direct_at<civ3::engine::dataio_record_size>(c,
	0, civ3::DataIO(c, dataio)); }

void main_screen_paint(rc::Cpu& c, MainScreen self) {
	// Its drawing is the animator's: the map drawn anew, but as the game quits.
	if (!civ3::quit_game(c).get()) Animator(c, self.animator().addr).map_redraw() = 1;
}

void main_screen_wheel(rc::Cpu& c, MainScreen self, int32_t delta, int32_t, int32_t) {
	// The step of a scroll, which the callee writes where the original has
	// it: the width 8 bytes and the height 4 below the return address.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	const Local<int32_t> width = frame.local<int32_t>(8), height = frame.local<int32_t>(4);
	direct_at<main_screen_tile_size>(c, depth, self, width.ptr(), height.ptr());
	int32_t x = self.scroll_x(), y = self.scroll_y();
	// Two steps a notch of the wheel (WHEEL_DELTA, 120), across with Shift.
	const int32_t notches = delta / -120;
	if (static_cast<uint8_t>(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8))
		x += 2 * notches * width.get();
	else
		y += 2 * notches * height.get();
	direct_at<main_screen_scroll_to>(c, depth, self, x, y, 0, uint8_t{0});
}

int32_t main_screen_end_mode(rc::Cpu& c, MainScreen self) {
	const int32_t mode = self.mode_5() ? 5 : self.mode().get();
	if (!mode) return 0;
	const bool range_shown = map_range_shown(c) != 0;
	if (self.mode()) {
		self.mode() = 0;
		self.mode_5() = 0;
		civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), MainScreen::mode_7f00);
		civ3::direct<civ3::engine::cursor_update>(c);
	}
	self.unknown_4ed4() = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	const Local<int32_t> tile_x = frame.local<int32_t>(4), tile_y = frame.local<int32_t>(8);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
		self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
		civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
			tile_x.get(), tile_y.get());
		if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::direct_at<civ3::ui::main_screen_mode_path>(c,
			depth, civ3::MainScreen(c, self.addr));
	}
	map_range_shown(c) = 0;
	if (range_shown) ::civ3::Window(c, self.addr).refresh(c);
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
	Field<uint8_t> zoomed = civ3::the_scenario(c).map_zoomed();
	zoomed = !zoomed;
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_map_zoom.ptr().addr), zoomed ? 1 : 0, 0);
	direct<main_screen_center_on>(c, self, x - 1, y - 1, 0, 1, uint8_t{0});
}

void main_screen_route_key(rc::Cpu& c, MainScreen self, int32_t key, int32_t down) {
	// Tab speaks to the other players of a network game while it is held.
	if (key == 9) {
		if (down)
			direct<civ3::net::voice_transmit_start>(c);
		else
			direct<civ3::net::voice_transmit_stop>(c);
	}
	civ3::direct<civ3::engine::window_route_key>(c, civ3::Window(c, self.addr), u32(key), u32(down));
}

void main_screen_ambient_sound(rc::Cpu& c, MainScreen self) {
	// One of the interface's sounds 0x37 to 0x3e, panned and pitched at
	// random, then the timer set for the next in 30 to 60 s.
	const int32_t pan = static_cast<int32_t>((static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 0x7f) & 0xffff) - 0x3f;
	const int32_t pick = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 8;
	self.ambient_sound() = 0x3e - static_cast<int32_t>(u32(pick) & 0xffff);
	const auto sound = [&] { return the_interface_sounds(c)[u32(self.ambient_sound())]; };
	civ3::direct<civ3::engine::sound_set_pan>(c, sound(), u32(pan));
	const int32_t pitch = static_cast<int32_t>((static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 0x4b0) & 0xffff) - 0x258;
	civ3::direct<civ3::engine::sound_set_pitch>(c, sound(), u32(pitch));
	civ3::direct<civ3::engine::sound_play>(c, sound());
	const uint32_t wait = (u32(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 0x7530) & 0xffff) + 0x7530;
	civ3::direct<civ3::engine::timer_set>(c, self.turn_timer(),
		civ3::TimerCallback(civ3::code_of<&main_screen_timer_tick>().addr), self.addr, wait, 5);
}

void main_screen_timer_tick(rc::Cpu& c, uint32_t screen) {
	if (screen) direct<main_screen_ambient_sound>(c, MainScreen(c, screen));
}

void right_click_menu_flip_scroll(rc::Cpu& c, uint32_t self) {
	Field<int32_t> direction = menu_scroll(c, ContextMenu(c, self)).direction();
	direction = direction < 0 ? 1 : -1;
	const uint32_t state = menu_scroll_icons(c)[direction > 0 ? 1 : 0].addr;
	direct<context_menu_set_state>(c, ContextMenu(c, self), -2, state);
	const int32_t item = direct<context_menu_find>(c, ContextMenu(c, self), -2);
	direct<context_menu_draw_item>(c, ContextMenu(c, self), item, 0);
}

void right_click_menu_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t, int32_t) {
	// The menu's hook, for its More item, where `delta` goes against the
	// scroll's direction; the menu refreshed where it answers.
	const Code<uint32_t(int32_t, uint32_t)> hook(ContextMenu(c, self).hook().get());
	if (!hook) return;
	const int32_t direction = menu_scroll(c, ContextMenu(c, self)).direction().get();
	if (!((delta < 0 && direction > 0) || (delta > 0 && direction < 0))) return;
	if (hook(c, -2, self)) ::civ3::Window(c, self).refresh(c);
}

// A long menu split into pages of `count` from `first` to `last`: the items
// past the first page hidden, and its More item (id -2, labels' 0xb98) with
// the down arrow, which context_menu_more pages by.
void context_menu_split(rc::Cpu& c, ContextMenu self, int32_t first, int32_t last, int32_t count) {
	constexpr uint32_t depth = 8;
	const RightClickScroll scroll = menu_scroll(c, self);
	scroll.last() = last;
	scroll.top() = first;
	scroll.first() = first;
	scroll.direction() = 1;
	scroll.page() = count;
	scroll.split() = 1;
	self.hook() = code_of<&context_menu_more>().addr;
	scroll.arrow_shown() = 1;
	for (int32_t i = self.count() - 1; i >= scroll.first() + scroll.page(); --i) direct_at<context_menu_hide>(c, depth, self, i);
	const gaddr<const char> label = text_labels(c)[0xb98 / sizeof(uint32_t)].get();
	const uint32_t text = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), label).addr;
	direct_at<context_menu_add_item>(c, depth, self, -2, gaddr<int8_t>(text), false, 0);
	direct_at<context_menu_set_state>(c, depth, self, -2, menu_scroll_icons(c)[1].addr);
}

// The More item's hook (cdecl (item, menu)): a page on in the scroll's
// direction, the first item's page shown again before the last's; at the
// end the direction turned and the item's arrow with it. 0 for no menu.
uint32_t context_menu_more(rc::Cpu& c, int32_t item, uint32_t menu) {
	constexpr uint32_t depth = 8;
	if (!menu) return 0;
	const ContextMenu self(c, menu);
	const RightClickScroll scroll = menu_scroll(c, self);
	const int32_t count = scroll.page();
	uint32_t arrow;
	if (scroll.direction() < 1) {
		if (scroll.top() != scroll.first()) {
			scroll.top() = scroll.top() + scroll.direction();
			scroll.arrow_shown() = 0;
			direct_at<context_menu_hide>(c, depth, self, scroll.top() + count);
			direct_at<context_menu_show>(c, depth, self, scroll.top().get());
		}
		if (scroll.top() != scroll.first()) return 1;
		scroll.direction() = 1;
		arrow = menu_scroll_icons(c)[1].addr;
	} else {
		if (u32(scroll.top() + count) <= u32(scroll.last())) {
			direct_at<context_menu_hide>(c, depth, self, scroll.top().get());
			direct_at<context_menu_show>(c, depth, self, scroll.top() + count);
			scroll.top() = scroll.top() + scroll.direction();
		}
		if (u32(scroll.page() + scroll.top()) <= u32(scroll.last())) return 1;
		scroll.direction() = -1;
		arrow = menu_scroll_icons(c)[0].addr;
	}
	scroll.arrow_shown() = 1;
	direct_at<context_menu_set_state>(c, depth + 4, self, item, arrow);
	return 1;
}

void unused_game_popup_a_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::game_popup_destruct>(c,
	unused_popup_a(c)); }
void unused_game_popup_b_destroy(rc::Cpu& c) { civ3::direct<civ3::ui::game_popup_destruct>(c,
	unused_popup_b(c)); }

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
