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

RightClickScroll menu_scroll(ContextMenu menu) {
	return menu.member_at<RightClickScroll>(static_cast<uint32_t>(sizeof(ContextMenuLayout)));
}

} // namespace

MainScreen main_screen_delete(MainScreen self, uint32_t flags) {
	civ3::ui::main_screen_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

ContextMenu right_click_menu_delete(ContextMenu self, uint32_t flags) {
	civ3::ui::right_click_menu_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

// The deleting destructors of the parts' vtables, which take their part
// back to the object: the right-click menu's and the main screen's surface
// part (0x274) and the main screen's DataIO part (0x574).
ContextMenu right_click_menu_part_delete(Surface part, uint32_t flags) {
	return right_click_menu_delete(Form::from_surface(part).as<ContextMenu>(), flags);
}
MainScreen main_screen_part_delete(Surface part, uint32_t flags) {
	return main_screen_delete(Form::from_surface(part).as<MainScreen>(), flags);
}
MainScreen main_screen_dataio_delete(DataIO part, uint32_t flags) {
	return main_screen_delete(MainScreen::from_cnsl(part), flags);
}

uint32_t main_screen_record_size(DataIO dataio) { return civ3::engine::dataio_record_size(dataio); }

void main_screen_paint(MainScreen self) {
	// Its drawing is the animator's: the map drawn anew, but as the game quits.
	if (!civ3::quit_game().get()) civ3::cast<Animator>(self.animator()).map_redraw() = 1;
}

void main_screen_wheel(MainScreen self, int32_t delta, int32_t, int32_t) {
	// The step of a scroll, which the callee writes where the original has
	// it: the width 8 bytes and the height 4 below the return address.

	civ3::storage_t<int32_t> height_storage{};
	civ3::storage_t<int32_t> width_storage{};
	const Local<int32_t> width = civ3::local_view<int32_t>(width_storage), height = civ3::local_view<int32_t>(height_storage);
	main_screen_tile_size(self, width.ptr(), height.ptr());
	int32_t x = self.scroll_x(), y = self.scroll_y();
	// Two steps a notch of the wheel (WHEEL_DELTA, 120), across with Shift.
	const int32_t notches = delta / -120;
	if (static_cast<uint8_t>(platform::input::asynchronous_key_state(0x10) >> 8))
		x += 2 * notches * width.get();
	else
		y += 2 * notches * height.get();
	main_screen_scroll_to(self, x, y, 0, uint8_t{0});
}

int32_t main_screen_end_mode(MainScreen self) {
	const int32_t mode = self.mode_5() ? 5 : self.mode().get();
	if (!mode) return 0;
	const bool range_shown = map_range_shown() != 0;
	if (self.mode()) {
		self.mode() = 0;
		self.mode_5() = 0;
		civ3::engine::window_set_cursor(self.as<civ3::Window>(), MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	self.unknown_4ed4() = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1.

	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(self, self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
		civ3::ui::main_screen_mode_target(self, tile_x.get(), tile_y.get());
		if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::ui::main_screen_mode_path(self);
	}
	map_range_shown() = 0;
	if (range_shown) self.as<::civ3::Window>().refresh();
	return mode;
}

void main_screen_toggle_zoom(MainScreen self) {
	// The middle of the tiles shown, on the map's diagonal grid, which the
	// map is centred on again at the other zoom.
	int32_t x = (self.screen_tile_left() + self.screen_tile_right()) / 2;
	const int32_t y = (self.screen_tile_top() + self.screen_tile_bottom()) / 2;
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	Field<uint8_t> zoomed = civ3::the_scenario().map_zoomed();
	zoomed = !zoomed;
	prefs::write_int(::civ3::source_literals::str_map_zoom.ptr().as<const char>(), zoomed ? 1 : 0, 0);
	main_screen_center_on(self, x - 1, y - 1, 0, 1, uint8_t{0});
}

void main_screen_route_key(MainScreen self, int32_t key, int32_t down) {
	// Tab speaks to the other players of a network game while it is held.
	if (key == 9) {
		if (down)
			civ3::net::voice_transmit_start();
		else
			civ3::net::voice_transmit_stop();
	}
	civ3::engine::window_route_key(self.as<civ3::Window>(), u32(key), u32(down));
}

void main_screen_ambient_sound(MainScreen self) {
	// One of the interface's sounds 0x37 to 0x3e, panned and pitched at
	// random, then the timer set for the next in 30 to 60 s.
	const int32_t pan = static_cast<int32_t>((static_cast<int32_t>(civ3::crt::rand()) % 0x7f) & 0xffff) - 0x3f;
	const int32_t pick = static_cast<int32_t>(civ3::crt::rand()) % 8;
	self.ambient_sound() = 0x3e - static_cast<int32_t>(u32(pick) & 0xffff);
	const auto sound = [&] { return the_interface_sounds()[u32(self.ambient_sound())]; };
	civ3::engine::sound_set_pan(sound(), u32(pan));
	const int32_t pitch = static_cast<int32_t>((static_cast<int32_t>(civ3::crt::rand()) % 0x4b0) & 0xffff) - 0x258;
	civ3::engine::sound_set_pitch(sound(), u32(pitch));
	civ3::engine::sound_play(sound());
	const uint32_t wait = (u32(static_cast<int32_t>(civ3::crt::rand()) % 0x7530) & 0xffff) + 0x7530;
	civ3::engine::timer_set(self.turn_timer(), civ3::timer_callback<&main_screen_timer_tick>(), self, wait, 5);
}

void main_screen_timer_tick(MainScreen screen) {
	if (screen) main_screen_ambient_sound(screen);
}

void right_click_menu_flip_scroll(ContextMenu self) {
	Field<int32_t> direction = menu_scroll(self).direction();
	direction = direction < 0 ? 1 : -1;
	const Sprite state = menu_scroll_icons()[direction > 0 ? 1 : 0];
	context_menu_set_state(self, -2, state);
	const int32_t item = context_menu_find(self, -2);
	context_menu_draw_item(self, item, 0);
}

void right_click_menu_wheel(ContextMenu self, int32_t delta, int32_t, int32_t) {
	// The menu's hook, for its More item, where `delta` goes against the
	// scroll's direction; the menu refreshed where it answers.
	const Code<uint32_t(int32_t, gaddr<void>)> hook = self.hook();
	if (!hook) return;
	const int32_t direction = menu_scroll(self).direction().get();
	if (!((delta < 0 && direction > 0) || (delta > 0 && direction < 0))) return;
	if (hook(-2, self.ptr())) self.as<::civ3::Window>().refresh();
}

// A long menu split into pages of `count` from `first` to `last`: the items
// past the first page hidden, and its More item (id -2, labels' 0xb98) with
// the down arrow, which context_menu_more pages by.
void context_menu_split(ContextMenu self, int32_t first, int32_t last, int32_t count) {
	const RightClickScroll scroll = menu_scroll(self);
	scroll.last() = last;
	scroll.top() = first;
	scroll.first() = first;
	scroll.direction() = 1;
	scroll.page() = count;
	scroll.split() = 1;
	self.hook() = code_of<&context_menu_more>();
	scroll.arrow_shown() = 1;
	for (int32_t i = self.count() - 1; i >= scroll.first() + scroll.page(); --i) context_menu_hide(self, i);
	const gaddr<const char> label = text_labels()[0xb98 / sizeof(uint32_t)].get();
	const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	context_menu_add_item(self, -2, text.as<int8_t>(), false, civ3::Sprite::none());
	context_menu_set_state(self, -2, menu_scroll_icons()[1]);
}

// The More item's hook (cdecl (item, menu)): a page on in the scroll's
// direction, the first item's page shown again before the last's; at the
// end the direction turned and the item's arrow with it. 0 for no menu.
uint32_t context_menu_more(int32_t item, ContextMenu menu) {
	if (!menu) return 0;
	const ContextMenu self = menu;
	const RightClickScroll scroll = menu_scroll(self);
	const int32_t count = scroll.page();
	Sprite arrow = Sprite::none();
	if (scroll.direction() < 1) {
		if (scroll.top() != scroll.first()) {
			scroll.top() = scroll.top() + scroll.direction();
			scroll.arrow_shown() = 0;
			context_menu_hide(self, scroll.top() + count);
			context_menu_show(self, scroll.top().get());
		}
		if (scroll.top() != scroll.first()) return 1;
		scroll.direction() = 1;
		arrow = menu_scroll_icons()[1];
	} else {
		if (u32(scroll.top() + count) <= u32(scroll.last())) {
			context_menu_hide(self, scroll.top().get());
			context_menu_show(self, scroll.top() + count);
			scroll.top() = scroll.top() + scroll.direction();
		}
		if (u32(scroll.page() + scroll.top()) <= u32(scroll.last())) return 1;
		scroll.direction() = -1;
		arrow = menu_scroll_icons()[0];
	}
	scroll.arrow_shown() = 1;
	context_menu_set_state(self, item, arrow);
	return 1;
}

void unused_game_popup_a_destroy() { civ3::ui::game_popup_destruct(unused_popup_a()); }
void unused_game_popup_b_destroy() { civ3::ui::game_popup_destruct(unused_popup_b()); }

} // namespace civ3::ui

