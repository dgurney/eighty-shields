#include "civ3/ui/screen_statics.h"
#include "civ3/engine/state.h"
// The main screen's small methods and slots (civ3/include/civ3/ui/main_screen.h):
// its deleting destructor, the mouse wheel's scroll, the end of a mode, the
// zoom's toggle, the Tab key's voice, the ambient sound's timer, the
// right-click menu's scroll by its More item, and the destructors of two
// popups nothing shows.

#include "civ3/ui/front_end.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/game_popup.h"
#include "civ3/guest/global.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/state.h"
#include "platform/input.h"
#include "civ3/net/layer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/animator.h"
#include "civ3/game/prefs.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

RightClickScroll* right_click_scroll(ContextMenu* menu) {
	return reinterpret_cast<RightClickScroll*>(&static_cast<RightClickMenu*>(menu)->first_visible);
}

} // namespace

void RightClickMenu::delete_instance(uint32_t a0) {
	ContextMenu* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

// The deleting destructors of the parts' vtables, which take their part
// back to the object: the right-click menu's and the main screen's surface
// part (0x274) and the main screen's DataIO part (0x574).
void RightClickMenu::delete_owned(uint32_t a0) {
	Surface* part = static_cast<civ3::Surface*>(this);
	static_cast<RightClickMenu*>(Form::from_surface(part))->RightClickMenu::delete_instance(a0);
}
MainScreen* main_screen_dataio_delete(DataIO* part, uint32_t flags) {
	MainScreen* const self = MainScreen::from_cnsl(part);
	self->MainScreen::delete_instance(flags);
	return self;
}

uint32_t main_screen_record_size(DataIO* dataio) { return civ3::engine::dataio_record_size(dataio); }

} // namespace civ3::ui

void civ3::MainScreen::delete_instance(uint32_t flags) {
	destruct();
	if (flags & 1) crt::operator_delete(this);
}

void civ3::MainScreen::delete_owned(uint32_t flags) {
	static_cast<MainScreen*>(Form::from_surface(static_cast<Surface*>(this)))->MainScreen::delete_instance(flags);
}

void civ3::MainScreen::paint() {
	MainScreen* self = this;
	// Its drawing is the animator's: the map drawn anew, but as the game quits.
	if (!quit_game()) self->animator.map_redraw = 1;
}

void civ3::MainScreen::wheel(int32_t delta, int32_t, int32_t) {
	MainScreen* self = this;
	// The step of a scroll, which the callee writes where the original has
	// it: the width 8 bytes and the height 4 below the return address.

	int32_t height_storage{};
	int32_t width_storage{};
	int32_t& width = width_storage, &height = height_storage;
	self->tile_size(&width, &height);
	int32_t x = self->scroll_x, y = self->scroll_y;
	// Two steps a notch of the wheel (WHEEL_DELTA, 120), across with Shift.
	const int32_t notches = delta / -120;
	if (platform::input::is_key_down(platform::input::Key::shift))
		x += 2 * notches * width;
	else
		y += 2 * notches * height;
	self->scroll_to(x, y, 0, uint8_t{0});
}

int32_t civ3::MainScreen::end_mode() {
	MainScreen* self = this;
	const int32_t mode = self->mode_5 ? 5 : self->mode;
	if (!mode) return 0;
	const bool range_shown = map_range_shown() != 0;
	if (self->mode) {
		self->mode = 0;
		self->mode_5 = 0;
		civ3::engine::window_set_cursor(static_cast<civ3::Window*>(self), MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	self->unknown_4ed4 = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1.

	int32_t tile_y_storage{};
	int32_t tile_x_storage{};
	int32_t& tile_x = tile_x_storage, &tile_y = tile_y_storage;
	if (static_cast<uint32_t>(self->tile_from_point(self->mouse_x, self->mouse_y, &tile_x, &tile_y))) {
		self->mode_target(tile_x, tile_y);
		if (self->mode && self->mode != MainScreen::mode_7f00) self->mode_path();
	}
	map_range_shown() = 0;
	if (range_shown) static_cast<::civ3::Window*>(self)->refresh();
	return mode;
}

void civ3::MainScreen::toggle_zoom() {
	MainScreen* self = this;
	// The middle of the tiles shown, on the map's diagonal grid, which the
	// map is centred on again at the other zoom.
	int32_t x = (self->screen_tile_left + self->screen_tile_right) / 2;
	const int32_t y = (self->screen_tile_top + self->screen_tile_bottom) / 2;
	if ((x & 1) != (y & 1)) {
		if (x & 1) --x;
		if (y & 1) ++x;
	}
	uint8_t& zoomed = civ3::the_scenario().map_zoomed;
	zoomed = !zoomed;
	prefs::write_int(::civ3::source_literals::str_map_zoom.ptr(), zoomed ? 1 : 0, 0);
	self->center_on(x - 1, y - 1, 0, 1, uint8_t{0});
}

void civ3::MainScreen::route_key(int32_t key, int32_t down) {
	MainScreen* self = this;
	// Tab speaks to the other players of a network game while it is held.
	if (key == 9) {
		if (down)
			civ3::net::voice_transmit_start();
		else
			civ3::net::voice_transmit_stop();
	}
	civ3::engine::window_route_key(static_cast<civ3::Window*>(self), static_cast<uint32_t>(key), static_cast<uint32_t>(down));
}

void civ3::MainScreen::play_ambient_sound() {
	MainScreen* self = this;
	// One of the interface's sounds 0x37 to 0x3e, panned and pitched at
	// random, then the timer set for the next in 30 to 60 s.
	const int32_t pan = static_cast<int32_t>((static_cast<int32_t>(civ3::crt::rand()) % 0x7f) & 0xffff) - 0x3f;
	const int32_t pick = static_cast<int32_t>(civ3::crt::rand()) % 8;
	self->ambient_sound = 0x3e - static_cast<int32_t>(static_cast<uint32_t>(pick) & 0xffff);
	const auto sound = [&]() -> auto& { return interface_sounds()[self->ambient_sound]; };
	civ3::engine::sound_set_pan(&sound(), static_cast<uint32_t>(pan));
	const int32_t pitch = static_cast<int32_t>((static_cast<int32_t>(civ3::crt::rand()) % 0x4b0) & 0xffff) - 0x258;
	civ3::engine::sound_set_pitch(&sound(), static_cast<uint32_t>(pitch));
	civ3::engine::sound_play(&sound());
	const uint32_t wait = (static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % 0x7530) & 0xffff) + 0x7530;
	civ3::engine::timer_set(&self->turn_timer, &ui::main_screen_timer_tick, self, wait, 5);
}

namespace civ3::ui {

uint32_t main_screen_timer_tick(Word screen) {
	if (MainScreen* s = screen.pointer<MainScreen>()) s->play_ambient_sound();
	return 0;
}

void RightClickMenu::flip_scroll() {
	ContextMenu* self = this;
	int32_t& direction = right_click_scroll(self)->direction;
	direction = direction < 0 ? 1 : -1;
	Sprite* state = &menu_scroll_arrows()[direction > 0 ? 1 : 0];
	self->set_state(-2, state);
	const int32_t item = self->find(-2);
	self->draw_item(item, 0);
}

void RightClickMenu::wheel(int32_t delta, int32_t, int32_t) {
	ContextMenu* self = this;
	// The menu's hook, for its More item, where `delta` goes against the
	// scroll's direction; the menu refreshed where it answers.
	const auto hook = self->hook;
	if (!hook) return;
	const int32_t direction = right_click_scroll(self)->direction;
	if (!((delta < 0 && direction > 0) || (delta > 0 && direction < 0))) return;
	if (hook(-2, self)) static_cast<::civ3::Window*>(self)->refresh();
}

} // namespace civ3::ui

// A long menu split into pages of `count` from `first` to `last`: the items
// past the first page hidden, and its More item (id -2, labels' 0xb98) with
// the down arrow, which context_menu_more pages by.
void civ3::ContextMenu::split(int32_t first, int32_t last, int32_t count) {
	ContextMenu* self = this;
	RightClickScroll* scroll = ui::right_click_scroll(self);
	scroll->last = last;
	scroll->top = first;
	scroll->first = first;
	scroll->direction = 1;
	scroll->page = count;
	scroll->split = 1;
	self->hook = &ui::context_menu_more;
	scroll->arrow_shown = 1;
	for (int32_t i = self->count - 1; i >= scroll->first + scroll->page; --i) hide(i);
	const char* const label = text_labels()[0xb98 / sizeof(uint32_t)];
	char* const text = civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), label);
	add_item(-2, reinterpret_cast<int8_t*>(text), false, nullptr);
	set_state(-2, &menu_scroll_arrows()[1]);
}

namespace civ3::ui {

// The More item's hook (cdecl (item, menu)): a page on in the scroll's
// direction, the first item's page shown again before the last's; at the
// end the direction turned and the item's arrow with it. 0 for no menu.
uint32_t context_menu_more(int32_t item, ContextMenu* menu) {
	if (!menu) return 0;
	ContextMenu* self = menu;
	RightClickScroll* scroll = right_click_scroll(self);
	const int32_t count = scroll->page;
	Sprite* arrow = nullptr;
	if (scroll->direction < 1) {
		if (scroll->top != scroll->first) {
			scroll->top = scroll->top + scroll->direction;
			scroll->arrow_shown = 0;
			self->hide(scroll->top + count);
			self->show(scroll->top);
		}
		if (scroll->top != scroll->first) return 1;
		scroll->direction = 1;
		arrow = &menu_scroll_arrows()[1];
	} else {
		if (static_cast<uint32_t>(scroll->top + count) <= static_cast<uint32_t>(scroll->last)) {
			self->hide(scroll->top);
			self->show(scroll->top + count);
			scroll->top = scroll->top + scroll->direction;
		}
		if (static_cast<uint32_t>(scroll->page + scroll->top) <= static_cast<uint32_t>(scroll->last)) return 1;
		scroll->direction = -1;
		arrow = &menu_scroll_arrows()[0];
	}
	scroll->arrow_shown = 1;
	self->set_state(item, arrow);
	return 1;
}

void unused_game_popup_a_destroy() { unused_game_popup_a().GamePopup::destruct(); }
void unused_game_popup_b_destroy() { unused_game_popup_b().GamePopup::destruct(); }

} // namespace civ3::ui

