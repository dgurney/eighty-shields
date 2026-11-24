// The advisors' form (civ3/include/civ3/ui/advisors_form.h).

#include "platform/timer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisors_form.h"

#include <cstring>
#include <string>
#include <string_view>

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"

CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(sound_play);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(map_view_tile_destruct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(map_view_construct);
CIV3_HAND_WRITTEN(map_view_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_from_screen);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {

namespace {

using F = AdvisorsForm;

constexpr int32_t tab_count = 6, tab_first_y = 0xf2, tab_height = 0x3e, tab_x = 4, tab_width = 0x40;
constexpr uint32_t tab_sprites = 3;
constexpr int32_t no_tab = -1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t screen(rc::Cpu&, F self) { return self.screens()[u32(self.current())]; }

bool shown(rc::Cpu& c, uint32_t window) { return call_method(c, civ3_window_shown, window) != 0; }

int32_t tab_y(int32_t tab) { return tab_first_y + tab * tab_height; }

int32_t tab_at(int32_t x, int32_t y) {
	for (int32_t k = 0; k < tab_count; ++k)
		if (x >= tab_x && x <= tab_x + tab_width && y >= tab_y(k) && y <= tab_y(k) + tab_height) return k;
	return no_tab;
}

// The two below are advisors_can_close and advisors_refresh as the compiler
// inlined them in most callers, which the tester's stubs of those two don't
// stand for.
bool leave_screen(rc::Cpu& c, F self) {
	if (const uint32_t s = screen(c, self)) {
		if (!static_cast<uint8_t>(call_virtual(c, s, F::can_close))) return false;
		call_virtual(c, screen(c, self), Window::close_slot);
		rc::wr8(c.mem, globals::map_redraw, 1);
	}
	return true;
}

void refresh_screen(rc::Cpu& c, F self) {
	if (!screen(c, self)) return;
	direct<window_refresh>(c, self.form());
	if (static_cast<uint8_t>(call_virtual(c, screen(c, self), F::shows_itself)))
		call_virtual(c, screen(c, self), Window::open_slot, {0});
	if (self.current() != 5) return;
	direct<window_refresh>(c, self.form());
	call_virtual(c, screen(c, self), Window::refresh_slot);
}

// The screen chosen, where it is another and the one shown may close.
void choose(rc::Cpu& c, F self, int32_t which) {
	if (which >= 8 || which == self.current() || !leave_screen(c, self)) return;
	self.current() = which;
	if (!shown(c, self.addr)) return;
	call_virtual(c, self.addr, Window::refresh_slot);
	refresh_screen(c, self);
}

// A mouse event sent on to the screen, where `test`, its x or y, is on the
// form: at a large screen's, the form's coordinates are the screen's.
void pass_mouse(rc::Cpu& c, F self, uint32_t slot, int32_t test, int32_t x, int32_t y) {
	const uint32_t s = screen(c, self);
	if (!s || test < 0) return;
	if (static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width)) <= 0x400) {
		constexpr uint32_t depth = 8;
		const uint32_t x_at = c.esp - 4, y_at = c.esp - 8;
		rc::wr32(c.mem, x_at, u32(x));
		rc::wr32(c.mem, y_at, u32(y));
		method_at(c, depth, civ3_window_from_screen, s, {x_at, y_at});
		x = static_cast<int32_t>(rc::rd32(c.mem, x_at));
		y = static_cast<int32_t>(rc::rd32(c.mem, y_at));
	}
	call_virtual(c, screen(c, self), slot, {u32(x), u32(y)});
}

// A tab's sprite, of the three.
uint32_t tab_sprite(F self, int32_t tab, uint32_t which) {
	return self.addr + F::tabs + u32(tab) * tab_sprites * F::sprite_size + which * F::sprite_size;
}

} // namespace

void advisors_refresh(rc::Cpu& c, F self) { refresh_screen(c, self); }

bool advisors_can_close(rc::Cpu& c, F self) { return leave_screen(c, self); }

int32_t advisors_poll(rc::Cpu& c, F self) {
	civ3::direct<civ3::net::poll>(c);
	const uint32_t s = screen(c, self);
	if (s && self.current() != 6) call_virtual(c, s, F::poll);
	return 1;
}

int32_t advisors_key(rc::Cpu& c, F self, int32_t character, int32_t key) {
	if (const uint32_t s = screen(c, self))
		if (call_virtual(c, s, F::key, {u32(character), u32(key)})) return 1;
	constexpr int32_t f1 = 0x70, f6 = 0x75, f7 = 0x76, f11 = 0x7a;
	if (key == 0xd || key == 0x1b) {
		call(c, civ3_play_sound_effect, {0x15});
		call_virtual(c, self.addr, Window::close_slot);
		direct<window_refresh>(c, Form(c, globals::main_gui));
		return 1;
	}
	if (key >= f7 && key <= f11) {
		call_virtual(c, self.addr, Window::close_slot);
		self.key_after() = key;
		return 1;
	}
	if (key < f1 || key > f6) return 1;
	const int32_t tab = key - f1;
	if (tab == self.current()) return 1;
	// F3, F4 and F5 call advisors_can_close; the others have it inlined.
	const bool may = tab >= 2 && tab <= 4 ? direct<advisors_can_close>(c, self) : leave_screen(c, self);
	if (!may) return 1;
	self.current() = tab;
	if (shown(c, self.addr)) {
		call_virtual(c, self.addr, Window::refresh_slot);
		direct<advisors_refresh>(c, self);
	}
	return 1;
}

void advisors_left_up(rc::Cpu& c, F self, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const int32_t tab = tab_at(x, y);
	if (tab != no_tab) choose(c, self, tab);
	pass_mouse(c, self, F::mouse_down, y, x, y);
}

void advisors_mouse_move(rc::Cpu& c, F self, int32_t x, int32_t y) {
	direct<advisors_hover_tabs>(c, self, x, y);
	pass_mouse(c, self, F::mouse_move, x, x, y);
}

void advisors_right_up(rc::Cpu& c, F self, int32_t x, int32_t y) { pass_mouse(c, self, F::mouse_up, x, x, y); }

bool advisors_hover_tabs(rc::Cpu& c, F self, int32_t x, int32_t y) {
	// The tooltip's rectangle and text, on the stack as the callees read
	// them; the calls go below them.
	constexpr uint32_t depth = 0x138;
	const uint32_t text = c.esp - 0x104, rect = c.esp - 0x124;
	const uint32_t surface = self.addr + Form::surface_at;
	const auto draw_tab = [&](int32_t tab, uint32_t which) {
		method_at(c, depth, civ3_sprite_draw, tab_sprite(self, tab, which), {surface, u32(tab_x), u32(tab_y(tab)), 0});
	};
	const int32_t tab = tab_at(x, y);
	const int32_t last = self.hovered();
	if (tab == no_tab) {
		if (last != no_tab) {
			draw_tab(last, last == self.current() ? 2 : 0);
			call_at(c, depth, civ3_tooltip_hide);
		}
		self.hovered() = no_tab;
		return false;
	}
	if (tab == last) return true;
	if (last != no_tab && last != self.current()) draw_tab(last, 0);
	if (tab != self.current()) draw_tab(tab, 1);
	// The name and the word after it, which reads the other way in the
	// install's language 4, from the form of the global's own.
	const uint32_t names = globals::advisors + offsetof(AdvisorsFormLayout, tab_names);
	const std::string_view name = ptr(c, names + u32(tab) * 0x104), word = ptr(c, names + 6 * 0x104);
	std::string tip;
	if (rc::rd32(c.mem, globals::language) == 4)
		tip.append(" ").append(word).append(":  ").append(name);
	else
		tip.append(name).append(" ").append(word);
	civ3::guest_copy(c, text, tip.c_str(), tip.size() + 1);
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
	const uint32_t width = method_at(c, depth, civ3_surface_text_width, surface, {text});
	const uint32_t tip_at = self.addr + offsetof(AdvisorsFormLayout, tip);
	copy_str(c, tip_at, text);
	rc::wr32(c.mem, rect, 0x42);
	rc::wr32(c.mem, rect + 4, u32(y));
	rc::wr32(c.mem, rect + 8, width + 0x42);
	rc::wr32(c.mem, rect + 12, u32(y) + 0xe);
	method_at(c, depth, civ3_window_invalidate, self.addr, {rect});
	method_at(c, depth, civ3_window_show_tip, self.addr, {tip_at, rect});
	if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
	self.hovered() = tab;
	return true;
}

void advisors_draw(rc::Cpu& c, F self) {
	const uint32_t surface = self.addr + Form::surface_at;
	// One of the six, as nothing sets it to the others (advisors_open's callers).
	const int32_t current = self.current();
	// The science advisor's background by the page it shows.
	const uint32_t background = current == 5 ? rc::rd32(c.mem, globals::science_advisor_page) + 5 : u32(current);
	call_method(c, civ3_sprite_draw, self.addr + F::backgrounds + background * F::sprite_size, {surface, 0, 0, 0});
	const int32_t era = player(c, static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player))).era();
	const uint32_t picture = u32((era + current * 4) * 4 + self.mood());
	call_method(c, civ3_sprite_draw, self.addr + F::pictures + picture * F::sprite_size, {surface, 0x352, 0, 0});
	for (int32_t tab = 0; tab < tab_count; ++tab)
		call_method(c, civ3_sprite_draw, tab_sprite(self, tab, self.current() == tab ? 2 : 0),
		            {surface, u32(tab_x), u32(tab_y(tab)), 0});
	const uint32_t s = screen(c, self);
	if (s && shown(c, s)) call_virtual(c, screen(c, self), Window::refresh_slot);
}

void advisors_button(rc::Cpu& c, F self, int32_t id) {
	if (id) return;
	call_method(c, civ3_sound_play, globals::advisors_close_sound);
	call_virtual(c, self.addr, Window::close_slot);
	direct<window_refresh>(c, Form(c, globals::main_gui));
}

void advisors_pass_on(rc::Cpu& c, F self, uint32_t a, uint32_t b, uint32_t d) {
	const uint32_t s = screen(c, self);
	if (s && shown(c, s)) call_virtual(c, screen(c, self), F::passed_on, {a, b, d});
}

void advisors_close(rc::Cpu& c, F self) {
	if (!shown(c, self.addr) || !leave_screen(c, self)) return;
	call_virtual(c, self.addr, Window::end_modal_slot);
	direct<window_close>(c, Window(c, self.addr));
}

void advisors_open(rc::Cpu& c, F self, int32_t which) {
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer)) && shown(c, globals::right_click_menu))
		direct<window_dismiss>(c, Window(c, globals::right_click_menu));
	choose(c, self, which);
	if (shown(c, self.addr)) return;
	self.key_after() = 0;
	direct<window_open>(c, Window(c, self.addr), 0u);
	refresh_screen(c, self);
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run_slot, {0, 0, 0});
	if (const int32_t key = self.key_after()) {
		const uint32_t window = call_virtual(c, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		platform::timer::post(c, window, 0x100, u32(key), 0);
		self.key_after() = 0;
	}
}

F advisors_construct(rc::Cpu& c, F self) {
	const auto sprites = [&](uint32_t at, int32_t count) {
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.addr + at), F::sprite_size, count,
		                                            entries::sprite_construct, entries::sprite_destruct);
	};
	call_method(c, civ3_form_construct, self.addr);
	sprites(F::backgrounds, 0xa);
	sprites(F::tabs, 0x12);
	sprites(F::close_sprites, 3);
	direct<button_construct>(c, Button(c, self.addr + F::close_button));
	sprites(F::pictures, 0x60);
	call_method(c, civ3_map_view_construct, self.addr + F::map_view);
	self.form().window().vtable() = globals::advisors_vtable;
	self.form().surface().vtable() = globals::advisors_part_vtable;
	for (uint32_t k = 0; k < 10; ++k) rc::wr8(c.mem, self.loaded_backgrounds()[k].addr, 0);
	for (uint32_t k = 0; k < 6; ++k) rc::wr8(c.mem, self.loaded_pictures()[k].addr, 0);
	rc::wr8(c.mem, self.loaded_tabs().addr, 0);
	rc::wr8(c.mem, self.loaded_close().addr, 0);
	rc::wr8(c.mem, self.loaded_labels().addr, 0);
	self.screens()[0] = globals::domestic_advisor;
	self.screens()[6] = 0;
	self.screens()[1] = globals::trade_advisor;
	self.screens()[2] = globals::military_advisor;
	self.screens()[3] = globals::foreign_advisor;
	self.screens()[4] = globals::culture_advisor;
	self.screens()[5] = globals::tech_tree;
	self.screens()[7] = 0;
	for (uint32_t k = 0; k < 7; ++k) rc::wr8(c.mem, self.tab_names()[k].addr, 0);
	for (uint32_t k = 0; k < 4; ++k) rc::wr8(c.mem, self.mood_names()[k].addr, 0);
	self.current() = 0;
	self.area_top() = 0;
	self.area_left() = 0;
	self.area_bottom() = 0;
	self.area_right() = 0;
	return self;
}

void advisors_destruct(rc::Cpu& c, F self) {
	const auto sprites = [&](uint32_t at, int32_t count) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr + at), F::sprite_size, count,
		                                           entries::sprite_destruct);
	};
	call_method(c, civ3_map_view_destruct, self.addr + F::map_view);
	sprites(F::pictures, 0x60);
	const Form button(c, self.addr + F::close_button);
	button.window().vtable() = globals::button_vtable;
	button.surface().vtable() = globals::button_part_vtable;
	call_method(c, civ3_button_destruct_members, button.addr);
	call_method(c, civ3_button_base_destruct, button.addr);
	sprites(F::close_sprites, 3);
	sprites(F::tabs, 0x12);
	sprites(F::backgrounds, 0xa);
	call_method(c, civ3_form_destruct, self.addr);
}

F advisors_delete(rc::Cpu& c, F self, uint32_t flags) {
	direct<advisors_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

F advisors_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<advisors_delete>(c, F(c, surface - Form::surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(advisors_refresh, civ3::ui::advisors_refresh);
CIV3_ADAPTER(advisors_can_close, civ3::ui::advisors_can_close);
CIV3_ADAPTER(advisors_poll, civ3::ui::advisors_poll);
CIV3_ADAPTER(advisors_key, civ3::ui::advisors_key);
CIV3_ADAPTER(advisors_left_up, civ3::ui::advisors_left_up);
CIV3_ADAPTER(advisors_mouse_move, civ3::ui::advisors_mouse_move);
CIV3_ADAPTER(advisors_right_up, civ3::ui::advisors_right_up);
CIV3_ADAPTER(advisors_hover_tabs, civ3::ui::advisors_hover_tabs);
CIV3_ADAPTER(advisors_draw, civ3::ui::advisors_draw);
CIV3_ADAPTER(advisors_button, civ3::ui::advisors_button);
CIV3_ADAPTER(advisors_pass_on, civ3::ui::advisors_pass_on);
CIV3_ADAPTER(advisors_close, civ3::ui::advisors_close);
CIV3_ADAPTER(advisors_open, civ3::ui::advisors_open);
CIV3_ADAPTER(advisors_construct, civ3::ui::advisors_construct);
CIV3_ADAPTER(advisors_destruct, civ3::ui::advisors_destruct);
CIV3_ADAPTER(advisors_delete, civ3::ui::advisors_delete);
CIV3_ADAPTER(advisors_surface_delete, civ3::ui::advisors_surface_delete);

// A map view's tile record (MapViewTile, map_view.h): its vector
// at 4's storage freed and its first, last and end cleared.
CIV3_THISCALL(map_view_tile_destruct, 0) {
	const uint32_t record = c.ecx;
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(rc::rd32(c.mem, record + 8)));
	for (const uint32_t at : {8u, 0xcu, 0x10u}) rc::wr32(c.mem, record + at, 0);
	return 0;
}

// The map view's constructor (0x00577f80): its four surfaces made, no
// points and no tile records.
CIV3_THISCALL(map_view_construct, 0) {
	const uint32_t view = c.ecx;
	for (const uint32_t at : {0x18u, 0x2d0u, 0x588u, 0x858u}) civ3::call_method(c, civ3_surface_construct, view + at);
	rc::wr32(c.mem, view + 0x844, 0);
	rc::wr32(c.mem, view + 0x840, 0);
	return view;
}

// The map view's destructor (the advisors' form's at 0x41e0, the main
// screen's and another's): its tile records' array, new[]'s, and its
// pixels' points freed, then its four surfaces, the last first.
CIV3_THISCALL(map_view_destruct, 0) {
	const uint32_t view = c.ecx;
	if (const uint32_t records = rc::rd32(c.mem, view + 0x844)) {
		const uint32_t block = records - 4;
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(records), 0x18, rc::rd32(c.mem, block),
		                                                       civ3::entries::map_view_tile_destruct);
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block));
	}
	if (const uint32_t points = rc::rd32(c.mem, view + 0x840)) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(points));
	for (const uint32_t at : {0x858u, 0x588u, 0x2d0u, 0x18u}) civ3::call_method(c, civ3_surface_destruct, view + at);
	return c.eax;
}
