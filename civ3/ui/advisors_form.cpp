// The advisors' form (civ3/include/civ3/ui/advisors_form.h).

#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/inspect.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/surface.h"
#include "civ3/game/audio.h"
#include "civ3/guest/code.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/native/advisors_form.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/guest/bytes.h"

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
CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {

namespace {

using F = AdvisorsForm;

constexpr int32_t tab_count = 6, tab_first_y = 0xf2, tab_height = 0x3e, tab_x = 4, tab_width = 0x40;
constexpr int32_t no_tab = -1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t screen(rc::Cpu&, F self) { return self.screens()[u32(self.current())]; }

bool shown(rc::Cpu& c, uint32_t window) { return civ3::direct<civ3::engine::window_shown>(c,
	civ3::Window(c, window)) != 0; }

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
		if (!Advisor(c, s).may_close(c)) return false;
		::civ3::Window(c, screen(c, self)).close(c);
		civ3::the_animator(c).map_redraw() = 1;
	}
	return true;
}

void refresh_screen(rc::Cpu& c, F self) {
	if (!screen(c, self)) return;
	direct<window_refresh>(c, self.form());
	if (Advisor(c, screen(c, self)).show_self(c))
		::civ3::Window(c, screen(c, self)).open(c, 0);
	if (self.current() != 5) return;
	direct<window_refresh>(c, self.form());
	::civ3::Window(c, screen(c, self)).refresh(c);
}

// The screen chosen, where it is another and the one shown may close.
void choose(rc::Cpu& c, F self, int32_t which) {
	if (which >= 8 || which == self.current() || !leave_screen(c, self)) return;
	self.current() = which;
	if (!shown(c, self.addr)) return;
	::civ3::Window(c, self.addr).refresh(c);
	refresh_screen(c, self);
}

// A mouse event sent on to the screen, where `test`, its x or y, is on the
// form: at a large screen's, the form's coordinates are the screen's.
void pass_mouse(rc::Cpu& c, F self, uint32_t slot, int32_t test, int32_t x, int32_t y) {
	const uint32_t s = screen(c, self);
	if (!s || test < 0) return;
	if (static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get())) <= 0x400) {
		constexpr uint32_t depth = 8;
		const Frame frame(c);
		Local<int32_t> local_x = frame.local<int32_t>(4), local_y = frame.local<int32_t>(8);
		local_x = x;
		local_y = y;
		civ3::direct_at<civ3::engine::window_from_screen>(c, depth, civ3::Window(c, s), local_x.ptr(), local_y.ptr());
		x = local_x.get();
		y = local_y.get();
	}
	const Advisor target(c, screen(c, self));
	switch (slot) {
	case F::mouse_down: target.left_down(c, x, y); break;
	case F::mouse_up: target.right_up(c, x, y); break;
	case F::mouse_move: target.form().window().mouse_move(c, u32(x), u32(y)); break;
	}
}

// A tab's sprite, of the three.
uint32_t tab_sprite(F self, int32_t tab, uint32_t which) {
	return self.tab_sprites()[u32(tab)][which].addr;
}

} // namespace

void advisors_refresh(rc::Cpu& c, F self) { refresh_screen(c, self); }

bool advisors_can_close(rc::Cpu& c, F self) { return leave_screen(c, self); }

int32_t advisors_poll(rc::Cpu& c, F self) {
	civ3::direct<civ3::net::poll>(c);
	const uint32_t s = screen(c, self);
	if (s && self.current() != 6) Advisor(c, s).poll_screen(c);
	return 1;
}

int32_t advisors_key(rc::Cpu& c, F self, int32_t character, int32_t key) {
	if (const uint32_t s = screen(c, self))
		if (Window(c, s).key_down(c, u32(character), key)) return 1;
	constexpr int32_t f1 = 0x70, f6 = 0x75, f7 = 0x76, f11 = 0x7a;
	if (key == 0xd || key == 0x1b) {
		civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
		::civ3::Window(c, self.addr).close(c);
		direct<window_refresh>(c, Form(c, civ3::the_main_gui(c).addr));
		return 1;
	}
	if (key >= f7 && key <= f11) {
		::civ3::Window(c, self.addr).close(c);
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
		::civ3::Window(c, self.addr).refresh(c);
		direct<advisors_refresh>(c, self);
	}
	return 1;
}

void advisors_left_up(rc::Cpu& c, F self, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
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
	const Frame frame(c);
	const Text<0x104> text = frame.local<char[0x104]>(0x104);
	const UiRect rect = frame.local<UiRect>(0x124);
	const uint32_t surface = self.form().surface().addr;
	const auto draw_tab = [&](int32_t tab, uint32_t which) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, tab_sprite(self, tab, which)),
			civ3::Surface(c, surface), u32(tab_x), u32(tab_y(tab)), civ3::Palette(c, 0));
	};
	const int32_t tab = tab_at(x, y);
	const int32_t last = self.hovered();
	if (tab == no_tab) {
		if (last != no_tab) {
			draw_tab(last, last == self.current() ? 2 : 0);
			civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
		}
		self.hovered() = no_tab;
		return false;
	}
	if (tab == last) return true;
	if (last != no_tab && last != self.current()) draw_tab(last, 0);
	if (tab != self.current()) draw_tab(tab, 1);
	// The name and the word after it, which reads the other way in the
	// install's language 4, from the form of the global's own.
	const AdvisorsForm global = the_advisors(c);
	const std::string_view name = Bytes(c, global.tab_names()[u32(tab)].addr).str();
	const std::string_view word = Bytes(c, global.tab_names()[6].addr).str();
	std::string tip;
	if (civ3::snippet_state::language(c).get() == 4)
		tip.append(" ").append(word).append(":  ").append(name);
	else
		tip.append(name).append(" ").append(word);
	Bytes(c, text.addr).copy(tip.c_str(), tip.size() + 1);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::ui::font_get_at(c, depth, 0xc, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	const uint32_t width = civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, surface),
		text.addr);
	const Text<0x104> stored_tip = self.tip();
	Bytes(c, stored_tip.addr).strcpy(Bytes(c, text.addr));
	rect.left() = 0x42;
	rect.top() = y;
	rect.right() = static_cast<int32_t>(width + 0x42);
	rect.bottom() = y + 0xe;
	civ3::direct_at<civ3::engine::window_invalidate>(c, depth, self.form().window(), rect);
	civ3::direct_at<civ3::engine::window_show_tip>(c, depth, civ3::Window(c, self.addr), stored_tip.addr,
		civ3::UiRect(c, rect.addr));
	if (direct_at<engine::feedback_on>(c, depth)) direct_at<engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr());
	self.hovered() = tab;
	return true;
}

void advisors_draw(rc::Cpu& c, F self) {
	const uint32_t surface = self.form().surface().addr;
	// One of the six, as nothing sets it to the others (advisors_open's callers).
	const int32_t current = self.current();
	// The science advisor's background by the page it shows.
	const uint32_t background = current == 5 ? science_advisor_page(c).get() + 5 : u32(current);
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.background_sprites()[background].addr),
		civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
	const int32_t era = player(c, civ3::the_main_screen(c).screen_player().get()).era();
	const uint32_t picture = u32((era + current * 4) * 4 + self.mood());
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.advisor_pictures()[picture].addr),
		civ3::Surface(c, surface), 0x352, 0, civ3::Palette(c, 0));
	for (int32_t tab = 0; tab < tab_count; ++tab)
		civ3::direct<civ3::engine::sprite_draw>(c,
			civ3::Sprite(c, tab_sprite(self, tab, self.current() == tab ? 2 : 0)), civ3::Surface(c, surface),
			u32(tab_x), u32(tab_y(tab)), civ3::Palette(c, 0));
	const uint32_t s = screen(c, self);
	if (s && shown(c, s)) ::civ3::Window(c, screen(c, self)).refresh(c);
}

void advisors_button(rc::Cpu& c, F self, int32_t id) {
	if (id) return;
	civ3::direct<civ3::engine::sound_play>(c, advisors_close_sound(c));
	::civ3::Window(c, self.addr).close(c);
	direct<window_refresh>(c, Form(c, civ3::the_main_gui(c).addr));
}

void advisors_pass_on(rc::Cpu& c, F self, uint32_t a, uint32_t b, uint32_t d) {
	const uint32_t s = screen(c, self);
	if (s && shown(c, s)) Advisor(c, screen(c, self)).pass_event(c, a, b, d);
}

void advisors_close(rc::Cpu& c, F self) {
	if (!shown(c, self.addr) || !leave_screen(c, self)) return;
	::civ3::Window(c, self.addr).end_modal(c);
	direct<window_close>(c, Window(c, self.addr));
}

void advisors_open(rc::Cpu& c, F self, int32_t which) {
	if (civ3::direct<civ3::net::is_multiplayer>(c) && shown(c, civ3::the_right_click_menu(c).addr))
		direct<window_dismiss>(c, civ3::the_right_click_menu(c).form().window());
	choose(c, self, which);
	if (shown(c, self.addr)) return;
	self.key_after() = 0;
	direct<window_open>(c, Window(c, self.addr), 0u);
	refresh_screen(c, self);
	civ3::direct<civ3::ui::close_popups>(c, false);
	::civ3::Window(c, self.addr).run(c, 0, 0, 0);
	if (const int32_t key = self.key_after()) {
		const uint32_t window = civ3::engine::window_graphics(c)->window_handle(c);
		platform::timer::post(c, window, 0x100, u32(key), 0);
		self.key_after() = 0;
	}
}

F advisors_construct(rc::Cpu& c, F self) {
	const auto sprites = [&](Sprite first, int32_t count) {
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(first.addr), Sprite::size, count,
		                                            ::civ3::code_of<&civ3::engine::sprite_construct>().addr, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	sprites(self.background_sprites()[0], 0xa);
	sprites(self.tab_sprites()[0][0], 0x12);
	sprites(self.close_pictures()[0], 3);
	direct<button_construct>(c, self.dismiss_button());
	sprites(self.advisor_pictures()[0], 0x60);
	civ3::direct<civ3::ui::map_view_construct>(c, self.advisor_map().addr);
	self.form().window().vtable() = CIV3_VTABLE(advisors_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(advisors_part_vtable).addr;
	for (uint32_t k = 0; k < 10; ++k) self.loaded_backgrounds()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 6; ++k) self.loaded_pictures()[k].bytes()[0] = 0;
	self.loaded_tabs().bytes()[0].set(0);
	self.loaded_close().bytes()[0].set(0);
	self.loaded_labels().bytes()[0].set(0);
	self.screens()[0] = net::screens::domestic_advisor(c).addr;
	self.screens()[6] = 0;
	self.screens()[1] = the_trade_advisor(c).addr;
	self.screens()[2] = the_military_advisor(c).addr;
	self.screens()[3] = the_foreign_advisor(c).addr;
	self.screens()[4] = the_culture_advisor(c).addr;
	self.screens()[5] = the_tech_tree(c).addr;
	self.screens()[7] = 0;
	for (uint32_t k = 0; k < 7; ++k) self.tab_names()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 4; ++k) self.mood_names()[k].bytes()[0] = 0;
	self.current() = 0;
	self.area_top() = 0;
	self.area_left() = 0;
	self.area_bottom() = 0;
	self.area_right() = 0;
	return self;
}

void advisors_destruct(rc::Cpu& c, F self) {
	const auto sprites = [&](Sprite first, int32_t count) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(first.addr), Sprite::size, count,
		                                           ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	civ3::direct<civ3::ui::map_view_destruct>(c, self.advisor_map().addr);
	sprites(self.advisor_pictures()[0], 0x60);
	const Button button = self.dismiss_button();
	const Control control = button.control();
	control.form().window().vtable() = CIV3_VTABLE(button_vtable).addr;
	control.form().surface().vtable() = CIV3_VTABLE(button_part_vtable).addr;
	civ3::direct<civ3::engine::button_destruct_members>(c, button);
	civ3::direct<civ3::ui::button_base_destruct>(c, control);
	sprites(self.close_pictures()[0], 3);
	sprites(self.tab_sprites()[0][0], 0x12);
	sprites(self.background_sprites()[0], 0xa);
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

F advisors_delete(rc::Cpu& c, F self, uint32_t flags) {
	direct<advisors_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

F advisors_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<advisors_delete>(c, F(c, Form::from_surface(Surface(c, surface)).addr), flags);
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
uint32_t civ3::ui::map_view_tile_destruct(rc::Cpu& c, const uint32_t record) {
	const civ3::MapViewTile tile(c, record);
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(tile.first().get()));
	tile.first().set(0);
	tile.last().set(0);
	tile.end().set(0);
	return 0;
}
CIV3_ADAPTER(map_view_tile_destruct, civ3::ui::map_view_tile_destruct);

// The map view's constructor (0x00577f80): its four surfaces made, no
// points and no tile records.
uint32_t civ3::ui::map_view_construct(rc::Cpu& c, const uint32_t view) {
	const civ3::MapView self(c, view);
	for (const civ3::Surface surface : {self.terrain(), self.territory(), self.shaded(), self.drawn()})
		civ3::direct<civ3::engine::surface_construct>(c, surface);
	self.tiles().set(0);
	self.points().set(0);
	return view;
}
CIV3_ADAPTER(map_view_construct, civ3::ui::map_view_construct);

// The map view's destructor (the advisors' form's at 0x41e0, the main
// screen's and another's): its tile records' array, new[]'s, and its
// pixels' points freed, then its four surfaces, the last first.
void civ3::ui::map_view_destruct(rc::Cpu& c, const uint32_t view) {
	const civ3::MapView self(c, view);
	if (const uint32_t records = self.tiles().get()) {
		// The array allocation stores the element count before the first record.
		const civ3::gaddr<int32_t> cookie(records - sizeof(int32_t));
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(records), sizeof(civ3::MapViewTileLayout), civ3::deref(c, cookie).get(),
		                                                       ::civ3::code_of<&civ3::ui::map_view_tile_destruct>().addr);
		civ3::direct<civ3::crt::operator_delete>(c, cookie.as<void>());
	}
	if (const uint32_t points = self.points().get())
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(points));
	for (const civ3::Surface surface : {self.drawn(), self.shaded(), self.territory(), self.terrain()})
		civ3::direct<civ3::engine::surface_destruct>(c, surface);
}
CIV3_ADAPTER(map_view_destruct, civ3::ui::map_view_destruct);
