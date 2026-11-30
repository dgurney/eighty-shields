// The advisors' form (civ3/include/civ3/ui/advisors_form.h).

#include "civ3/ui/advisor_base.h"
#include "civ3/engine/state.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/inspect.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/audio.h"
#include "civ3/game/audio.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "platform/window.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/guest/global.h"
#include "civ3/text.h"

#include <cstring>
#include <string>
#include <string_view>

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(advisors_close_sound, advisors_close_sound, SoundProxy);
using F = AdvisorsForm;

constexpr int32_t tab_count = 6, tab_first_y = 0xf2, tab_height = 0x3e, tab_x = 4, tab_width = 0x40;
constexpr int32_t no_tab = -1;

Advisor* screen(F* self) { return self->screens[self->current]; }

// Whether a window (the form, a screen or a menu, each a window at its
// start) is shown.
template <class W> bool shown(W window) {
	return civ3::engine::window_shown(static_cast<Window*>(window)) != 0;
}

int32_t tab_y(int32_t tab) { return tab_first_y + tab * tab_height; }

int32_t tab_at(int32_t x, int32_t y) {
	for (int32_t k = 0; k < tab_count; ++k)
		if (x >= tab_x && x <= tab_x + tab_width && y >= tab_y(k) && y <= tab_y(k) + tab_height) return k;
	return no_tab;
}

// The two below are AdvisorsForm::can_close_shown and AdvisorsForm::refresh_shown as the compiler
// inlined them in most callers, which the tester's stubs of those two don't
// stand for.
bool leave_screen(F* self) {
	if (Advisor* s = screen(self)) {
		if (!s->may_close()) return false;
		static_cast<::civ3::Window*>(screen(self))->close();
		civ3::the_animator().map_redraw = 1;
	}
	return true;
}

void refresh_screen(F* self) {
	if (!screen(self)) return;
	window_refresh(self);
	if (screen(self)->show_self())
		static_cast<::civ3::Window*>(screen(self))->open(0);
	if (self->current != 5) return;
	window_refresh(self);
	static_cast<::civ3::Window*>(screen(self))->refresh();
}

// The screen chosen, where it is another and the one shown may close.
void choose(F* self, int32_t which) {
	if (which >= 8 || which == self->current || !leave_screen(self)) return;
	self->current = which;
	if (!shown(self)) return;
	static_cast<::civ3::Window*>(self)->refresh();
	refresh_screen(self);
}

// A mouse event sent on to the screen, where `test`, its x or y, is on the
// form: at a large screen's, the form's coordinates are the screen's.
void pass_mouse(F* self, uint32_t slot, int32_t test, int32_t x, int32_t y) {
	Window* s = static_cast<Window*>(screen(self));
	if (!s || test < 0) return;
	if (static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width)) <= 0x400) {

		int32_t local_y_storage{};
		int32_t local_x_storage{};
		int32_t& local_x = local_x_storage, &local_y = local_y_storage;
		local_x = x;
		local_y = y;
		civ3::engine::window_from_screen(s, &local_x, &local_y);
		x = local_x;
		y = local_y;
	}
	Advisor* target = screen(self);
	switch (slot) {
	case F::mouse_down_slot: target->left_button_up(x, y); break;
	case F::mouse_up_slot: target->right_up(x, y); break;
	case F::mouse_move_slot: target->mouse_move(static_cast<uint32_t>(x), static_cast<uint32_t>(y)); break;
	}
}

// A tab's sprite, of the three.
Sprite* tab_sprite(F* self, int32_t tab, uint32_t which) {
	return &self->tab_sprites[tab][static_cast<int32_t>(which)];
}

} // namespace
} // namespace civ3::ui

void civ3::AdvisorsForm::refresh_shown() {
	AdvisorsForm* self = this;
	ui::refresh_screen(self);
}

bool civ3::AdvisorsForm::can_close_shown() {
	AdvisorsForm* self = this;
	return ui::leave_screen(self);
}

int32_t civ3::AdvisorsForm::poll_shown() {
	AdvisorsForm* self = this;
	civ3::net::poll();
	Advisor* s = ui::screen(self);
	if (s && self->current != 6) s->is_running_modal();
	return 1;
}

int32_t civ3::AdvisorsForm::on_key(int32_t character, int32_t key) {
	AdvisorsForm* self = this;
	if (Window* s = static_cast<Window*>(ui::screen(self)))
		if (s->key_down(static_cast<uint32_t>(character), key)) return 1;
	constexpr int32_t f1 = 0x70, f6 = 0x75, f7 = 0x76, f11 = 0x7a;
	if (key == 0xd || key == 0x1b) {
		civ3::game::play_sound_effect(0x15);
		static_cast<::civ3::Window*>(self)->close();
		ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui()));
		return 1;
	}
	if (key >= f7 && key <= f11) {
		static_cast<::civ3::Window*>(self)->close();
		self->key_after = key;
		return 1;
	}
	if (key < f1 || key > f6) return 1;
	const int32_t tab = key - f1;
	if (tab == self->current) return 1;
	// F3, F4 and F5 call AdvisorsForm::can_close_shown; the others have it inlined.
	const bool may = tab >= 2 && tab <= 4 ? self->can_close_shown() : ui::leave_screen(self);
	if (!may) return 1;
	self->current = tab;
	if (ui::shown(self)) {
		static_cast<::civ3::Window*>(self)->refresh();
		self->refresh_shown();
	}
	return 1;
}

void civ3::AdvisorsForm::left_up(int32_t x, int32_t y) {
	AdvisorsForm* self = this;
	civ3::engine::tooltip_hide();
	const int32_t tab = ui::tab_at(x, y);
	if (tab != ui::no_tab) ui::choose(self, tab);
	ui::pass_mouse(self, ui::F::mouse_down_slot, y, x, y);
}

void civ3::AdvisorsForm::move(int32_t x, int32_t y) {
	AdvisorsForm* self = this;
	self->hover_tabs(x, y);
	ui::pass_mouse(self, ui::F::mouse_move_slot, x, x, y);
}

void civ3::AdvisorsForm::right_click(int32_t x, int32_t y) {
	AdvisorsForm* self = this;
	ui::pass_mouse(self, ui::F::mouse_up_slot, x, x, y);
}

bool civ3::AdvisorsForm::hover_tabs(int32_t x, int32_t y) {
	AdvisorsForm* self = this;
	// The tooltip's rectangle and text, on the stack as the callees read
	// them; the calls go below them.

	civ3::FixedString<0x104> text{};
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	Surface* surface = self;
	const auto draw_tab = [&](int32_t tab, uint32_t which) {
		civ3::engine::sprite_draw(ui::tab_sprite(self, tab, which), surface, static_cast<uint32_t>(ui::tab_x), static_cast<uint32_t>(ui::tab_y(tab)), nullptr);
	};
	const int32_t tab = ui::tab_at(x, y);
	const int32_t last = self->hovered;
	if (tab == ui::no_tab) {
		if (last != ui::no_tab) {
			draw_tab(last, last == self->current ? 2 : 0);
			civ3::engine::tooltip_hide();
		}
		self->hovered = ui::no_tab;
		return false;
	}
	if (tab == last) return true;
	if (last != ui::no_tab && last != self->current) draw_tab(last, 0);
	if (tab != self->current) draw_tab(tab, 1);
	// The name and the word after it, which reads the other way in the
	// install's language 4, from the form of the global's own.
	AdvisorsForm* global = &the_advisors();
	const std::string_view name = global->tab_names[tab].view();
	const std::string_view word = global->tab_names[6].view();
	std::string tip;
	if (civ3::language() == 4)
		tip.append(" ").append(word).append(":  ").append(name);
	else
		tip.append(name).append(" ").append(word);
	text.assign(tip);
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), nullptr, nullptr, nullptr);
	const uint32_t width = civ3::engine::surface_text_width(surface, text.ptr());
	civ3::FixedString<0x104>& stored_tip = self->tip;
	stored_tip.assign(text.view());
	rect->left = 0x42;
	rect->top = y;
	rect->right = static_cast<int32_t>(width + 0x42);
	rect->bottom = y + 0xe;
	civ3::engine::window_invalidate(self, rect);
	civ3::engine::window_show_tip(static_cast<civ3::Window*>(self), stored_tip.ptr(), rect);
	if (engine::feedback_on()) engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	self->hovered = tab;
	return true;
}

// The form drawn (slot 0x58): the background of the screen, the advisor's
// picture, the tabs and the screen.
void civ3::AdvisorsForm::paint() {
	AdvisorsForm* self = this;
	Surface* surface = self;
	// One of the six, as nothing sets it to the others (AdvisorsForm::open_advisor's callers).
	const int32_t current = self->current;
	// The science advisor's background by the page it shows.
	const uint32_t background = current == 5 ? science_advisor_page() + 5 : static_cast<uint32_t>(current);
	civ3::engine::sprite_draw(&self->background_sprites[static_cast<int32_t>(background)], surface, 0, 0, nullptr);
	const int32_t era = player(civ3::the_main_screen().screen_player)->era;
	const uint32_t picture = static_cast<uint32_t>((era + current * 4) * 4 + self->mood);
	civ3::engine::sprite_draw(&self->advisor_pictures[static_cast<int32_t>(picture)], surface, 0x352, 0, nullptr);
	for (int32_t tab = 0; tab < ui::tab_count; ++tab)
		civ3::engine::sprite_draw((ui::tab_sprite(self, tab, self->current == tab ? 2 : 0)), surface, static_cast<uint32_t>(ui::tab_x), static_cast<uint32_t>(ui::tab_y(tab)), nullptr);
	Advisor* s = ui::screen(self);
	if (s && ui::shown(s)) static_cast<::civ3::Window*>(ui::screen(self))->refresh();
}

void civ3::AdvisorsForm::button(int32_t id) {
	AdvisorsForm* self = this;
	if (id) return;
	civ3::engine::sound_play(&ui::advisors_close_sound());
	static_cast<::civ3::Window*>(self)->close();
	ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui()));
}

void civ3::AdvisorsForm::pass_on(uint32_t a, uint32_t b, uint32_t d) {
	AdvisorsForm* self = this;
	Advisor* s = ui::screen(self);
	if (s && ui::shown(s)) ui::screen(self)->input_wheel(a, b, d);
}

void civ3::AdvisorsForm::close_form() {
	AdvisorsForm* self = this;
	if (!ui::shown(self) || !ui::leave_screen(self)) return;
	static_cast<::civ3::Window*>(self)->end_modal();
	ui::window_close(static_cast<Window*>(self));
}

void civ3::AdvisorsForm::open_advisor(int32_t which) {
	AdvisorsForm* self = this;
	if (civ3::net::is_multiplayer() && ui::shown(&the_right_click_menu()))
		window_dismiss(&the_right_click_menu());
	ui::choose(self, which);
	if (ui::shown(self)) return;
	self->key_after = 0;
	ui::window_open(static_cast<Window*>(self), 0u);
	ui::refresh_screen(self);
	civ3::ui::close_popups(false);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
	if (const int32_t key = self->key_after) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		self->key_after = 0;
	}
}

namespace civ3::ui {

F* advisors_construct(F* self) {
	const auto sprites = [&](Sprite* first, int32_t count) {
		crt::eh_vector_constructor_iterator(first, Sprite::size, count, &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
	};
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	sprites(&self->background_sprites[0], 0xa);
	sprites(&self->tab_sprites[0][0], 0x12);
	sprites(&self->close_pictures[0], 3);
	button_construct(&self->dismiss_button);
	sprites(&self->advisor_pictures[0], 0x60);
	civ3::ui::map_view_construct(&self->advisor_map);
	new (self) civ3::AdvisorsForm;
	for (uint32_t k = 0; k < 10; ++k) self->loaded_backgrounds[k][0] = 0;
	for (uint32_t k = 0; k < 6; ++k) self->loaded_pictures[k][0] = 0;
	self->loaded_tabs[0] = 0;
	self->loaded_close[0] = 0;
	self->loaded_labels[0] = 0;
	self->screens[0] = static_cast<Advisor*>(&the_domestic_advisor());
	self->screens[6] = nullptr;
	self->screens[1] = static_cast<Advisor*>(&the_trade_advisor());
	self->screens[2] = static_cast<Advisor*>(&the_military_advisor());
	self->screens[3] = static_cast<Advisor*>(&the_foreign_advisor());
	self->screens[4] = static_cast<Advisor*>(&the_culture_advisor());
	self->screens[5] = static_cast<Advisor*>(&the_tech_tree());
	self->screens[7] = nullptr;
	for (uint32_t k = 0; k < 7; ++k) self->tab_names[k][0] = 0;
	for (uint32_t k = 0; k < 4; ++k) self->mood_names[k][0] = 0;
	self->current = 0;
	self->area_top = 0;
	self->area_left = 0;
	self->area_bottom = 0;
	self->area_right = 0;
	return self;
}

} // namespace civ3::ui

void civ3::AdvisorsForm::destruct() {
	AdvisorsForm* self = this;
	const auto sprites = [&](Sprite* first, int32_t count) {
		crt::eh_vector_destructor_iterator(first, Sprite::size, count, &civ3::engine::sprite_destruct);
	};
	self->advisor_map.destruct();
	sprites(&self->advisor_pictures[0], 0x60);
	Button* button = &self->dismiss_button;
	Control* control = button;
	new (control) civ3::Button;
	civ3::engine::button_destruct_members(button);
	static_cast<civ3::Button*>(control)->base_destruct();
	sprites(&self->close_pictures[0], 3);
	sprites(&self->tab_sprites[0][0], 0x12);
	sprites(&self->background_sprites[0], 0xa);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::AdvisorsForm::delete_instance(uint32_t a0) {
	AdvisorsForm* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::AdvisorsForm::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	reinterpret_cast<AdvisorsForm*>(Form::from_surface(surface))->AdvisorsForm::delete_instance(a0);
}

// A map view's tile record (MapViewTile, map_view.h): its vector
// at 4's storage freed and its first, last and end cleared.
uint32_t civ3::ui::map_view_tile_destruct(civ3::MapViewTile* record) {
	civ3::MapViewTile* tile = record;
	civ3::crt::operator_delete(static_cast<void*>(tile->first));
	tile->first = nullptr;
	tile->last = nullptr;
	tile->end = nullptr;
	return 0;
}
// The map view's constructor (0x00577f80): its four surfaces made, no
// points and no tile records.
civ3::MapView* civ3::ui::map_view_construct(civ3::MapView* view) {
	civ3::MapView* self = view;
	for (civ3::Surface* surface : {&self->terrain, &self->territory, &self->shaded, &self->drawn})
		civ3::engine::surface_construct(surface);
	self->tiles = nullptr;
	self->points = nullptr;
	return view;
}
// The map view's destructor (the advisors' form's at 0x41e0, the main
// screen's and another's): its tile records' array, new[]'s, and its
// pixels' points freed, then its four surfaces, the last first.
void civ3::MapView::destruct() {
	MapView* view = this;
	civ3::MapView* self = view;
	if (civ3::MapViewTile* records = self->tiles) {
		// The array allocation stores the element count before the first record.
		civ3::crt::ArrayHeader* const cookie = reinterpret_cast<civ3::crt::ArrayHeader*>(reinterpret_cast<uint8_t*>(records) - static_cast<int32_t>(civ3::tile_array_header));
		civ3::crt::eh_vector_destructor_iterator(static_cast<void*>(records), sizeof(civ3::MapViewTile), static_cast<civ3::crt::ArrayHeader*>(cookie)->count, &civ3::ui::map_view_tile_destruct);
		civ3::crt::operator_delete(cookie);
	}
	if (civ3::Point16* points = self->points)
		civ3::crt::operator_delete(static_cast<void*>(points));
	for (civ3::Surface* surface : {&self->drawn, &self->shaded, &self->territory, &self->terrain})
		civ3::engine::surface_destruct(surface);
}
