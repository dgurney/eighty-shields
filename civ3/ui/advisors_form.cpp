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

namespace civ3::ui {

namespace {

using F = AdvisorsForm;

constexpr int32_t tab_count = 6, tab_first_y = 0xf2, tab_height = 0x3e, tab_x = 4, tab_width = 0x40;
constexpr int32_t no_tab = -1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Advisor screen(F self) { return *self.screens()[u32(self.current())]; }

// Whether a window (the form, a screen or a menu, each a window at its
// start) is shown.
template <class W> bool shown(W window) {
	return civ3::engine::window_shown(window.template as<Window>()) != 0;
}

int32_t tab_y(int32_t tab) { return tab_first_y + tab * tab_height; }

int32_t tab_at(int32_t x, int32_t y) {
	for (int32_t k = 0; k < tab_count; ++k)
		if (x >= tab_x && x <= tab_x + tab_width && y >= tab_y(k) && y <= tab_y(k) + tab_height) return k;
	return no_tab;
}

// The two below are advisors_can_close and advisors_refresh as the compiler
// inlined them in most callers, which the tester's stubs of those two don't
// stand for.
bool leave_screen(F self) {
	if (const Advisor s = screen(self)) {
		if (!s.may_close()) return false;
		screen(self).as<::civ3::Window>().close();
		civ3::the_animator().map_redraw() = 1;
	}
	return true;
}

void refresh_screen(F self) {
	if (!screen(self)) return;
	window_refresh(self.form());
	if (screen(self).show_self())
		screen(self).as<::civ3::Window>().open(0);
	if (self.current() != 5) return;
	window_refresh(self.form());
	screen(self).as<::civ3::Window>().refresh();
}

// The screen chosen, where it is another and the one shown may close.
void choose(F self, int32_t which) {
	if (which >= 8 || which == self.current() || !leave_screen(self)) return;
	self.current() = which;
	if (!shown(self)) return;
	self.as<::civ3::Window>().refresh();
	refresh_screen(self);
}

// A mouse event sent on to the screen, where `test`, its x or y, is on the
// form: at a large screen's, the form's coordinates are the screen's.
void pass_mouse(F self, uint32_t slot, int32_t test, int32_t x, int32_t y) {
	const Window s = screen(self).as<Window>();
	if (!s || test < 0) return;
	if (static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width().get())) <= 0x400) {

		civ3::storage_t<int32_t> local_y_storage{};
		civ3::storage_t<int32_t> local_x_storage{};
		Local<int32_t> local_x = civ3::local_view<int32_t>(local_x_storage), local_y = civ3::local_view<int32_t>(local_y_storage);
		local_x = x;
		local_y = y;
		civ3::engine::window_from_screen(s, local_x.ptr(), local_y.ptr());
		x = local_x.get();
		y = local_y.get();
	}
	const Advisor target = screen(self);
	switch (slot) {
	case F::mouse_down: target.left_down(x, y); break;
	case F::mouse_up: target.right_up(x, y); break;
	case F::mouse_move: target.form().window().mouse_move(u32(x), u32(y)); break;
	}
}

// A tab's sprite, of the three.
Sprite tab_sprite(F self, int32_t tab, uint32_t which) {
	return self.tab_sprites()[u32(tab)][which];
}

} // namespace

void advisors_refresh(F self) { refresh_screen(self); }

bool advisors_can_close(F self) { return leave_screen(self); }

int32_t advisors_poll(F self) {
	civ3::net::poll();
	const Advisor s = screen(self);
	if (s && self.current() != 6) s.poll_screen();
	return 1;
}

int32_t advisors_key(F self, int32_t character, int32_t key) {
	if (const Window s = screen(self).as<Window>())
		if (s.key_down(u32(character), key)) return 1;
	constexpr int32_t f1 = 0x70, f6 = 0x75, f7 = 0x76, f11 = 0x7a;
	if (key == 0xd || key == 0x1b) {
		civ3::game::play_sound_effect(0x15);
		self.as<::civ3::Window>().close();
		window_refresh(civ3::the_main_gui().as<Form>());
		return 1;
	}
	if (key >= f7 && key <= f11) {
		self.as<::civ3::Window>().close();
		self.key_after() = key;
		return 1;
	}
	if (key < f1 || key > f6) return 1;
	const int32_t tab = key - f1;
	if (tab == self.current()) return 1;
	// F3, F4 and F5 call advisors_can_close; the others have it inlined.
	const bool may = tab >= 2 && tab <= 4 ? advisors_can_close(self) : leave_screen(self);
	if (!may) return 1;
	self.current() = tab;
	if (shown(self)) {
		self.as<::civ3::Window>().refresh();
		advisors_refresh(self);
	}
	return 1;
}

void advisors_left_up(F self, int32_t x, int32_t y) {
	civ3::engine::tooltip_hide();
	const int32_t tab = tab_at(x, y);
	if (tab != no_tab) choose(self, tab);
	pass_mouse(self, F::mouse_down, y, x, y);
}

void advisors_mouse_move(F self, int32_t x, int32_t y) {
	advisors_hover_tabs(self, x, y);
	pass_mouse(self, F::mouse_move, x, x, y);
}

void advisors_right_up(F self, int32_t x, int32_t y) { pass_mouse(self, F::mouse_up, x, x, y); }

bool advisors_hover_tabs(F self, int32_t x, int32_t y) {
	// The tooltip's rectangle and text, on the stack as the callees read
	// them; the calls go below them.

	civ3::storage_t<char[0x104]> text_storage{};
	const Text<0x104> text = civ3::local_view<char[0x104]>(text_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const Surface surface = self.form().surface();
	const auto draw_tab = [&](int32_t tab, uint32_t which) {
		civ3::engine::sprite_draw(tab_sprite(self, tab, which), surface, u32(tab_x), u32(tab_y(tab)), civ3::Palette::none());
	};
	const int32_t tab = tab_at(x, y);
	const int32_t last = self.hovered();
	if (tab == no_tab) {
		if (last != no_tab) {
			draw_tab(last, last == self.current() ? 2 : 0);
			civ3::engine::tooltip_hide();
		}
		self.hovered() = no_tab;
		return false;
	}
	if (tab == last) return true;
	if (last != no_tab && last != self.current()) draw_tab(last, 0);
	if (tab != self.current()) draw_tab(tab, 1);
	// The name and the word after it, which reads the other way in the
	// install's language 4, from the form of the global's own.
	const AdvisorsForm global = the_advisors();
	const std::string_view name = civ3::bytes_of(global.tab_names()[u32(tab)]).str();
	const std::string_view word = civ3::bytes_of(global.tab_names()[6]).str();
	std::string tip;
	if (civ3::snippet_state::language().get() == 4)
		tip.append(" ").append(word).append(":  ").append(name);
	else
		tip.append(name).append(" ").append(word);
	civ3::bytes_of(text).copy(tip.c_str(), tip.size() + 1);
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	const uint32_t width = civ3::engine::surface_text_width(surface, text.ptr());
	const Text<0x104> stored_tip = self.tip();
	civ3::bytes_of(stored_tip).strcpy(civ3::bytes_of(text));
	rect.left() = 0x42;
	rect.top() = y;
	rect.right() = static_cast<int32_t>(width + 0x42);
	rect.bottom() = y + 0xe;
	civ3::engine::window_invalidate(self.form().window(), rect);
	civ3::engine::window_show_tip(self.as<civ3::Window>(), stored_tip.ptr(), rect);
	if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	self.hovered() = tab;
	return true;
}

void advisors_draw(F self) {
	const Surface surface = self.form().surface();
	// One of the six, as nothing sets it to the others (advisors_open's callers).
	const int32_t current = self.current();
	// The science advisor's background by the page it shows.
	const uint32_t background = current == 5 ? science_advisor_page().get() + 5 : u32(current);
	civ3::engine::sprite_draw(self.background_sprites()[background], surface, 0, 0, civ3::Palette::none());
	const int32_t era = player(civ3::the_main_screen().screen_player().get()).era();
	const uint32_t picture = u32((era + current * 4) * 4 + self.mood());
	civ3::engine::sprite_draw(self.advisor_pictures()[picture], surface, 0x352, 0, civ3::Palette::none());
	for (int32_t tab = 0; tab < tab_count; ++tab)
		civ3::engine::sprite_draw((tab_sprite(self, tab, self.current() == tab ? 2 : 0)), surface, u32(tab_x), u32(tab_y(tab)), civ3::Palette::none());
	const Advisor s = screen(self);
	if (s && shown(s)) screen(self).as<::civ3::Window>().refresh();
}

void advisors_button(F self, int32_t id) {
	if (id) return;
	civ3::engine::sound_play(advisors_close_sound());
	self.as<::civ3::Window>().close();
	window_refresh(civ3::the_main_gui().as<Form>());
}

void advisors_pass_on(F self, uint32_t a, uint32_t b, uint32_t d) {
	const Advisor s = screen(self);
	if (s && shown(s)) screen(self).pass_event(a, b, d);
}

void advisors_close(F self) {
	if (!shown(self) || !leave_screen(self)) return;
	self.as<::civ3::Window>().end_modal();
	window_close(self.as<Window>());
}

void advisors_open(F self, int32_t which) {
	if (civ3::net::is_multiplayer() && shown(civ3::the_right_click_menu()))
		window_dismiss(civ3::the_right_click_menu().form().window());
	choose(self, which);
	if (shown(self)) return;
	self.key_after() = 0;
	window_open(self.as<Window>(), 0u);
	refresh_screen(self);
	civ3::ui::close_popups(false);
	self.as<::civ3::Window>().run(0, 0, 0);
	if (const int32_t key = self.key_after()) {
		const uint32_t window = civ3::engine::window_graphics()->window_handle();
		platform::timer::post(window, 0x100, u32(key), 0);
		self.key_after() = 0;
	}
}

F advisors_construct(F self) {
	const auto sprites = [&](Sprite first, int32_t count) {
		crt::eh_vector_constructor_iterator(first.ptr(), Sprite::size, count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	civ3::engine::form_construct(self.as<civ3::Form>());
	sprites(self.background_sprites()[0], 0xa);
	sprites(self.tab_sprites()[0][0], 0x12);
	sprites(self.close_pictures()[0], 3);
	button_construct(self.dismiss_button());
	sprites(self.advisor_pictures()[0], 0x60);
	civ3::ui::map_view_construct(self.advisor_map());
	self.form().window().vtable() = CIV3_VTABLE(advisors_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(advisors_part_vtable);
	for (uint32_t k = 0; k < 10; ++k) self.loaded_backgrounds()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 6; ++k) self.loaded_pictures()[k].bytes()[0] = 0;
	self.loaded_tabs().bytes()[0].set(0);
	self.loaded_close().bytes()[0].set(0);
	self.loaded_labels().bytes()[0].set(0);
	self.screens()[0] = net::screens::domestic_advisor().as<Advisor>();
	self.screens()[6] = nullptr;
	self.screens()[1] = the_trade_advisor().as<Advisor>();
	self.screens()[2] = the_military_advisor().as<Advisor>();
	self.screens()[3] = the_foreign_advisor().as<Advisor>();
	self.screens()[4] = the_culture_advisor().as<Advisor>();
	self.screens()[5] = the_tech_tree().as<Advisor>();
	self.screens()[7] = nullptr;
	for (uint32_t k = 0; k < 7; ++k) self.tab_names()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 4; ++k) self.mood_names()[k].bytes()[0] = 0;
	self.current() = 0;
	self.area_top() = 0;
	self.area_left() = 0;
	self.area_bottom() = 0;
	self.area_right() = 0;
	return self;
}

void advisors_destruct(F self) {
	const auto sprites = [&](Sprite first, int32_t count) {
		crt::eh_vector_destructor_iterator(first.ptr(), Sprite::size, count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	civ3::ui::map_view_destruct(self.advisor_map());
	sprites(self.advisor_pictures()[0], 0x60);
	const Button button = self.dismiss_button();
	const Control control = button.control();
	control.form().window().vtable() = CIV3_VTABLE(button_vtable);
	control.form().surface().vtable() = CIV3_VTABLE(button_part_vtable);
	civ3::engine::button_destruct_members(button);
	civ3::ui::button_base_destruct(control);
	sprites(self.close_pictures()[0], 3);
	sprites(self.tab_sprites()[0][0], 0x12);
	sprites(self.background_sprites()[0], 0xa);
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

F advisors_delete(F self, uint32_t flags) {
	advisors_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

F advisors_surface_delete(Surface surface, uint32_t flags) {
	return advisors_delete(Form::from_surface(surface).as<F>(), flags);
}

} // namespace civ3::ui

// A map view's tile record (MapViewTile, map_view.h): its vector
// at 4's storage freed and its first, last and end cleared.
uint32_t civ3::ui::map_view_tile_destruct(const civ3::MapViewTile record) {
	const civ3::MapViewTile tile = record;
	civ3::crt::operator_delete(civ3::gaddr<void>(tile.first().get()));
	tile.first().set(nullptr);
	tile.last().set(nullptr);
	tile.end().set(nullptr);
	return 0;
}
// The map view's constructor (0x00577f80): its four surfaces made, no
// points and no tile records.
civ3::MapView civ3::ui::map_view_construct(const civ3::MapView view) {
	const civ3::MapView self = view;
	for (const civ3::Surface surface : {self.terrain(), self.territory(), self.shaded(), self.drawn()})
		civ3::engine::surface_construct(surface);
	self.tiles().set(nullptr);
	self.points().set(nullptr);
	return view;
}
// The map view's destructor (the advisors' form's at 0x41e0, the main
// screen's and another's): its tile records' array, new[]'s, and its
// pixels' points freed, then its four surfaces, the last first.
void civ3::ui::map_view_destruct(const civ3::MapView view) {
	const civ3::MapView self = view;
	if (const gaddr<civ3::MapViewTile> records = self.tiles().get()) {
		// The array allocation stores the element count before the first record.
		const civ3::gaddr<int32_t> cookie = (records.as<uint8_t>() - static_cast<int32_t>(civ3::tile_array_header)).as<int32_t>();
		civ3::crt::eh_vector_destructor_iterator(civ3::gaddr<void>(records), sizeof(civ3::MapViewTileLayout), civ3::deref(cookie).get(), ::civ3::code_of<&civ3::ui::map_view_tile_destruct>());
		civ3::crt::operator_delete(cookie.as<void>());
	}
	if (const gaddr<civ3::Point16> points = self.points().get())
		civ3::crt::operator_delete(civ3::gaddr<void>(points));
	for (const civ3::Surface surface : {self.drawn(), self.shaded(), self.territory(), self.terrain()})
		civ3::engine::surface_destruct(surface);
}
