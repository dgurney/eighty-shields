// The domestic advisor's screen (civ3/include/civ3/ui/advisor_domestic.h).

#include "civ3/ui/art_assets.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/front_end.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/game.h"
#include "civ3/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window.h"
#include "civ3/engine/startup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gcon_governments, "GCON_Governments");
CIV3_STRING(str_gcon_mobilization, "GCON_Mobilization");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_domestic.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_text.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/regions.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <array>
#include <cstring>
#include <string>

namespace civ3::ui {

namespace {

using namespace advisor_text;

// The screen's fields, by their places in the form.
// The window's slots.
constexpr uint32_t rows = 9;

Surface* surface_of(Form* self) { return &self->surface; }
void clear_dragging(DomesticAdvisor* advisor) {
	advisor->dragging[0] = 0;
	advisor->dragging[1] = 0;
}

void clear_tips(DomesticAdvisor* advisor) {
	for (uint32_t i = 0; i < std::size(advisor->tips_shown); ++i) advisor->tips_shown[i] = 0;
}

void place_box(UiRect* box, int32_t left, int32_t top, int32_t right, int32_t bottom) {
	box->left = left;
	box->top = top;
	box->right = right;
	box->bottom = bottom;
}

void refresh(Form* self) { self->window.refresh(); }

// The id a row holds, the list's top counted in.
int32_t row_id(Form* self, int32_t row) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	return advisor->city_ids[advisor->first_city + row];
}

bool in_box(UiRect* box, int32_t x, int32_t y) {
	return x >= box->left && x <= box->right && y <= box->bottom && y >= box->top;
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(Form* self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	civ3::storage_t<uint32_t> id_storage{};
	const Local<uint32_t> id = civ3::local_view<uint32_t>(id_storage);
	const int32_t found = region_map_at(&civ3::cast<DomesticAdvisor*>(self)->regions, x, y, id.ptr(), gaddr<uint32_t>(nullptr));
	return found == -1 ? -1 : static_cast<int32_t>(id.get());
}

Player* screen_owner() { return player(the_main_screen().screen_player); }
Player* the_player() { return screen_owner(); }

bool may_mobilize() {
	return static_cast<uint8_t>(civ3::players::knows_tech_with_flags(the_player(), 0x20));
}

// The citizen a city's list holds at `index`, or 0.
Citizen* citizen_at(City* city, int32_t index) {
	IdList* list = &city->citizens;
	if (!list->slots || index > list->last) return nullptr;
	return civ3::cast<Citizen*>(list->slots[index].object_address());
}

void sound_if_on(gaddr<const char> name) {
	if (civ3::engine::feedback_on()) civ3::engine::feedback_play(name);
}

void stop_if_on() {
	if (civ3::engine::feedback_on()) civ3::engine::feedback_stop(::civ3::source_literals::str_mousescroll.ptr());
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(Form* self, int32_t column) {
	if (civ3::cast<DomesticAdvisor*>(self)->column == column) {
		auto ascending = civ3::cast<DomesticAdvisor*>(self)->ascending;
		ascending[column] = ascending[column] == 0;
	} else {
		civ3::cast<DomesticAdvisor*>(self)->column = column;
		civ3::game::play_sound_effect(0x1a);
	}
	refresh(self);
}

// A slider's rate at a place on its track, by the pixels a step takes.
int32_t rate_at(int32_t x, int32_t pixels) {
	const int32_t rate = (x - 0x23b) / pixels;
	return rate < 0 ? 0 : rate > 10 ? 10 : rate;
}

// The government's or mobilization's button pressed: its picture, its name and what it does.
void press_button(Form* self, UiRect* box, gaddr<char> text) {
	const int32_t left = box->left, top = box->top;
	civ3::engine::sprite_draw(civ3::cast<civ3::Sprite*>(civ3::cast<DomesticAdvisor*>(self)->button_art[2]), surface_of(self), static_cast<uint32_t>(left), static_cast<uint32_t>(top), nullptr);
	temp_clear();
	if (text) temp_append_at(text);
	draw_temp_at(surface_of(self), font(0xc), left + 7, top + 8);
}

void set_city_cursor(Form* self) {
	if ((the_game().preferences & 0x80000) && !civ3::cast<DomesticAdvisor*>(self)->cursor_set) {
		civ3::engine::window_set_cursor_image(civ3::cast<civ3::Window*>(self), &screen_cursor_sprites()[static_cast<int32_t>(city_cursor_index)], cursor_hot_x()[static_cast<int32_t>(city_cursor_index)], cursor_hot_y()[static_cast<int32_t>(city_cursor_index)]);
		civ3::cast<DomesticAdvisor*>(self)->cursor_set = 1;
	}
}

// Over the left of a button's box, where its help is.
bool over_left_of(UiRect* box, int32_t x, int32_t y) {
	const int32_t left = box->left, top = box->top;
	return x > left - 0x5a && x < left - 0xa && y > top && y < top + 0x16;
}

// The mouse left the row it was on: its word said anew.
void say_again(Form* self) {
	civ3::cast<Advisor*>(self)->said_at = platform::timer::milliseconds();
	civ3::cast<Advisor*>(self)->fading = 0;
	advisor_advice(&the_advisor_words(), 0);
}

void hover_refresh(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	if (advisor->city_ids[advisor->hovered_row]) game::play_sound_effect(0xf);
	refresh(self);
	civ3::ui::window_refresh(self);
	advisor->sounded_row = advisor->hovered_row;
}

// The tip's rectangle at a place, its citizen's or a column's.
UiRect* tip_rect(Form* self, int32_t left, int32_t top) {
	UiRect* rect = &civ3::cast<DomesticAdvisor*>(self)->tip_box;
	rect->left = left;
	rect->top = top;
	rect->right = left + 0x14;
	rect->bottom = top + 0xa;
	return rect;
}

} // namespace

void domestic_advisor_init(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	Advisor* a = civ3::cast<Advisor*>(self);
	advisor->unknown_3f10 = 0;
	a->said_at = 0;
	a->faded_at = 0;
	a->fade = 0;
	a->fading = 0;
	advisor->keeps_art = 0;
	advisor->cursor_set = 0;
	advisor->hovered_column = 8;
	advisor->hovered_order = -1;
	for (uint32_t k = 0; k < std::size(advisor->labels); ++k) advisor->labels[k][0] = 0;
	advisor->first_city = 0;
	advisor->city_count = 0;
	for (uint32_t k = 0; k < 512; ++k) advisor->city_ids[k] = -1;
	advisor->row_font = default_tooltip_font();
	for (uint32_t k = 0, y = 0x131; k < rows; ++k, y += 0x2d) {
		UiRect* row = &advisor->row_boxes[k], *order = &advisor->order_boxes[k];
		row->left = 0x60;
		row->top = y;
		row->right = 0xf1;
		row->bottom = y + 0x25;
		order->left = 0x258;
		order->top = y;
		order->right = 0x366;
		order->bottom = y + 0x25;
		civ3::ui::region_map_add(&advisor->regions, static_cast<int32_t>(k), 0, 0x60, static_cast<int32_t>(y), 0x91, 0x25, gaddr<const char>(nullptr));
	}
	clear_tips(civ3::cast<DomesticAdvisor*>(self));
	for (uint32_t k = 0; k < 0xf; ++k) {
		advisor->ascending[k] = 1;
		advisor->sorted_ascending[k] = 1;
	}
	advisor->sorted_ascending[0] = 0;
	advisor->column = 9;
	advisor->sorted_column = 9;
	advisor->ascending[0] = 0;
	advisor->ascending[9] = 0;
	advisor->sorted_ascending[9] = 0;
	place_box(&advisor->government_box, 0x28a, 0xb7, 0x31c, 0xd1);
	place_box(&advisor->mobilize_box, 0x28a, 0xd1, 0x352, 0xe7);
	advisor->panel_highlighted[0] = 0;
	advisor->panel_highlighted[1] = 0;
	advisor->hovered_panel = 0;
	advisor->plus_art = 0;
	advisor->minus_art = 0;
	for (uint32_t k = 0; k < 3; ++k) advisor->button_art[k] = 0;
	civ3::cast<DomesticAdvisor*>(self)->tip_row = -1;
	clear_dragging(advisor);
	civ3::cast<DomesticAdvisor*>(self)->tip_citizen = -1;
	// The sliders' arrows' boxes and their tracks.
	place_box(&advisor->arrow_boxes[0], 0x2df, 0x6f, 0x2eb, 0x7b);
	place_box(&advisor->arrow_boxes[1], 0x233, 0x72, 0x23f, 0x78);
	place_box(&advisor->arrow_boxes[2], 0x2df, 0x7e, 0x2eb, 0x8a);
	place_box(&advisor->arrow_boxes[3], 0x233, 0x81, 0x23f, 0x87);
	place_box(&advisor->science_track, 0x23b, 0x57, 0x2e9, 0x6e);
	place_box(&advisor->luxury_track, 0x23b, 0x86, 0x2e9, 0x9d);
	civ3::ui::scroll_bar_defaults_small();
	civ3::ui::scroll_bar_create(&advisor->scroll_bar, 0x3c0, 0x13c, 0xa, 0x17a, civ3::cast<Window*>(a), 0, 0);
	advisor->hovered_row = -1;
	advisor->sounded_row = -1;
	civ3::ui::domestic_advisor_arrange(civ3::cast<civ3::Form*>(a));
}

int32_t domestic_advisor_key(Form* self, uint32_t, int32_t key) {
	const int32_t top = civ3::cast<DomesticAdvisor*>(self)->first_city;
	if (key == 0x26 || key == 0x68) {
		if (top > 0) {
			civ3::cast<DomesticAdvisor*>(self)->first_city = static_cast<uint16_t>(top - 1);
			civ3::ui::domestic_advisor_draw_government(self);
			refresh(self);
		}
		return 1;
	}
	if (key == 0x28 || key == 0x62) {
		if (top + static_cast<int32_t>(rows) < civ3::cast<DomesticAdvisor*>(self)->city_count) {
			civ3::cast<DomesticAdvisor*>(self)->first_city = static_cast<uint16_t>(top + 1);
			civ3::ui::domestic_advisor_draw_government(self);
			refresh(self);
		}
		return 1;
	}
	return 0;
}

void domestic_advisor_paint(Form* self) {
	civ3::ui::domestic_advisor_list_cities(self);
	engine::WindowSurface* own = civ3::cast<civ3::engine::WindowSurface*>(self->surface.jgl_surface);
	civ3::engine::form_clear(self, own ? own->clear_colour() : 0xff);
	domestic_advisor_draw_title(self);
	domestic_advisor_draw_icons(self);
	if (civ3::cast<DomesticAdvisor*>(self)->city_count > 0) {
		domestic_advisor_sort(self);
		domestic_advisor_draw_cities(self);
		domestic_advisor_draw_sliders(self);
		domestic_advisor_draw_income(self);
	}
	civ3::ui::advisor_draw(civ3::cast<civ3::Advisor*>(self));
	civ3::ui::domestic_advisor_draw_government(self);
}

void domestic_advisor_left_up(Form* self, int32_t x, int32_t y) {
	civ3::ui::advisor_click(civ3::cast<civ3::Advisor*>(self), x, y);
	clear_dragging(civ3::cast<DomesticAdvisor*>(self));
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->government_box, x, y)) {
		const uint32_t government = screen_owner()->government;
		const gaddr<char> name = the_scenario().governments[government].name.ptr();
		press_button(self, &civ3::cast<DomesticAdvisor*>(self)->government_box, name);
		civ3::ui::main_screen_confirm_revolution(&civ3::the_main_screen());
	}
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->mobilize_box, x, y) && may_mobilize()) {
		const uint32_t mobilized = screen_owner()->mobilized;
		press_button(self, &civ3::cast<DomesticAdvisor*>(self)->mobilize_box, mobilized == 0 ? civ3::cast<DomesticAdvisor*>(self)->labels[51].ptr() : mobilized == 1 ? civ3::cast<DomesticAdvisor*>(self)->labels[52].ptr() : 0);
		civ3::ui::main_screen_m_key(&civ3::the_main_screen());
	}
	const int32_t id = region_id_at(self, x, y);
	if (id != -1) {
		const int32_t held = row_id(self, id);
		if (held != -1) {
			if (City* city = city_at(held)) {
				self->window.close();
				civ3::cities::zoom_to(city, 0x70);
			}
		}
	} else {
		for (uint32_t row = 0; row < rows; ++row) {
			City* city = city_at(row_id(self, static_cast<int32_t>(row)));
			if (!city) continue;
			const auto index = city_citizen_at(city, x, y, &civ3::cast<DomesticAdvisor*>(self)->order_boxes[row]);
			if (index == -1) continue;
			Citizen* citizen = index >= 0 ? citizen_at(city, index) : nullptr;
			civ3::ui::city_cycle_specialist_type(city, x, y, citizen, &self->window);
		}
	}
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->science_track, x, y)) {
		const int32_t now = screen_owner()->science_rate, rate = rate_at(x, 16);
		if (now != rate) civ3::ui::domestic_advisor_set_science(self, rate - now);
		return;
	}
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->luxury_track, x, y)) {
		const int32_t now = screen_owner()->luxury_rate, rate = rate_at(x, 16);
		if (now != rate) civ3::ui::domestic_advisor_set_luxury(self, rate - now);
		return;
	}
	const bool shift = platform::input::is_key_down(platform::input::Key::shift);
	domestic_advisor_header_click(self, x, y, shift);
}

void domestic_advisor_right_up(Form* self, int32_t x, int32_t y) {
	for (uint32_t row = 0; row < rows; ++row) {
		City* city = city_at(row_id(self, static_cast<int32_t>(row)));
		if (!city) break;
		UiRect* order = &civ3::cast<DomesticAdvisor*>(self)->order_boxes[row];
		const auto index = city_citizen_at(city, x, y, order);
		if (index != -1) {
			Citizen* citizen = index >= 0 ? citizen_at(city, index) : nullptr;
			civ3::ui::city_citizen_menu(city, x, y, citizen, false);
			break;
		}
		if (x > 0x32a && x < 0x39d) {
			const int32_t top = order->top;
			if (top < y && top + 0x23 > y) {
				civ3::ui::main_screen_production_menu(&civ3::the_main_screen(), city, x, y);
				refresh(self);
				return;
			}
			continue;
		}
		const int32_t id = region_id_at(self, x, y);
		if (id == -1) continue;
		const int32_t held = row_id(self, id);
		if (held == -1) continue;
		City* chosen = city_at(held);
		if (!chosen) continue;
		// To the cultural advisor, on that city.
		culture_advisor_select_city(the_culture_advisor().form(), chosen);
		int32_t& current = the_advisors().current;
		if (current == 4) continue;
		AdvisorsForm* advisors = &the_advisors();
		if (!advisors_can_close(advisors)) continue;
		current = 4;
		if (!civ3::engine::window_shown(civ3::cast<civ3::Window*>(advisors))) continue;
		civ3::cast<Window*>(advisors)->refresh();
		advisors_refresh(advisors);
	}
	domestic_advisor_help_at(self, x, y);
}

void domestic_advisor_mouse_move(Form* self, int32_t x, int32_t y) {
	civ3::ui::advisor_mouse_move(civ3::cast<civ3::Advisor*>(self), x, y);
	int32_t hovered = domestic_advisor_column_tip(self, x, y);
	if (over_left_of(&civ3::cast<DomesticAdvisor*>(self)->government_box, x, y)) hovered = 9;
	else if (over_left_of(&civ3::cast<DomesticAdvisor*>(self)->mobilize_box, x, y) && may_mobilize()) hovered = 10;
	bool over = hovered != 8;
	if (over) {
		set_city_cursor(self);
		if (civ3::cast<DomesticAdvisor*>(self)->hovered_column != hovered) {
			const gaddr<const char> name = hovered < 8 && civ3::cast<DomesticAdvisor*>(self)->city_ids[0] != -1 ? ::civ3::source_literals::str_mouseoverleftright.ptr() : ::civ3::source_literals::str_mouseoverright.ptr();
			sound_if_on(name);
		}
	} else {
		if (civ3::cast<DomesticAdvisor*>(self)->cursor_set) {
			civ3::engine::window_set_cursor(civ3::cast<civ3::Window*>(self), 0x7f00);
			civ3::cast<DomesticAdvisor*>(self)->cursor_set = 0;
		}
		if (civ3::engine::feedback_on()) {
			if (in_box(&civ3::cast<DomesticAdvisor*>(self)->science_track, x, y)) hovered = 0xb;
			else if (in_box(&civ3::cast<DomesticAdvisor*>(self)->luxury_track, x, y)) hovered = 0xc;
			if (hovered != 8 && civ3::cast<DomesticAdvisor*>(self)->hovered_column != hovered) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
		}
	}
	civ3::cast<DomesticAdvisor*>(self)->hovered_column = hovered;
	// The panel of the button under the mouse.
	const auto panel = [&](int32_t which, bool first, bool second) {
		if (civ3::cast<DomesticAdvisor*>(self)->hovered_panel == which) return;
		if (which) sound_if_on(::civ3::source_literals::str_mouseoverleft.ptr());
		civ3::cast<DomesticAdvisor*>(self)->panel_highlighted[0] = first;
		civ3::cast<DomesticAdvisor*>(self)->panel_highlighted[1] = second;
		refresh(self);
	};
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->government_box, x, y)) {
		panel(1, true, false);
		civ3::cast<DomesticAdvisor*>(self)->hovered_panel = 1;
	} else if (in_box(&civ3::cast<DomesticAdvisor*>(self)->mobilize_box, x, y) && may_mobilize()) {
		panel(2, false, true);
		civ3::cast<DomesticAdvisor*>(self)->hovered_panel = 2;
	} else {
		panel(0, false, false);
		civ3::cast<DomesticAdvisor*>(self)->hovered_panel = 0;
	}
	// The citizen under the mouse, and its tip.
	for (uint32_t row = 0; !over && row < rows; ++row) {
		UiRect* order = &civ3::cast<DomesticAdvisor*>(self)->order_boxes[static_cast<int32_t>(row)];
		if (civ3::cast<DomesticAdvisor*>(self)->tip_row != static_cast<int32_t>(row) &&
		    (x < order->left || x > order->right || y > order->bottom || y < order->top))
			continue;
		City* city = city_at(row_id(self, static_cast<int32_t>(row)));
		if (!city) continue;
		const auto index = city_citizen_at(city, x, y, order);
		if (index < 0) continue;
		const int32_t before = civ3::cast<DomesticAdvisor*>(self)->tip_citizen;
		over = true;
		civ3::cast<DomesticAdvisor*>(self)->tip_row = static_cast<int32_t>(row);
		if (index == before) continue;
		UiRect* rect = tip_rect(self, x - 0x23, y);
		civ3::engine::window_invalidate(civ3::cast<civ3::Window*>(self), rect);
		Citizen* citizen = citizen_at(city, index);
		civ3::ui::citizen_set_tip(citizen);
		civ3::engine::window_show_tip(civ3::cast<civ3::Window*>(self), citizen->tip.ptr(), rect);
		civ3::cast<DomesticAdvisor*>(self)->tip_citizen = index;
		if (civ3::engine::feedback_on() && static_cast<uint8_t>(civ3::cities::can_draft(city, citizen_at(city, index))))
			civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverright.ptr());
	}
	// A slider dragged.
	const auto drag = [&]<auto Set>(uint8_t& flag, UiRect* track, int32_t& current_rate) {
		if (!flag) return;
		if (in_box(track, x, y)) {
			const int32_t now = current_rate, rate = rate_at(x, 17);
			if (now != rate) Set(self, rate - now);
		} else {
			flag = 0;
			stop_if_on();
		}
	};
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	drag.operator()<domestic_advisor_set_science>(advisor->dragging[0], &advisor->science_track, screen_owner()->science_rate);
	drag.operator()<domestic_advisor_set_luxury>(advisor->dragging[1], &advisor->luxury_track, screen_owner()->luxury_rate);
	if (!over) {
		civ3::cast<DomesticAdvisor*>(self)->tip_row = -1;
		civ3::cast<DomesticAdvisor*>(self)->tip_citizen = -1;
		clear_tips(civ3::cast<DomesticAdvisor*>(self));
	}
	// The row under the mouse: the advisor speaks again for a new one.
	const int32_t id = region_id_at(self, x, y);
	if (id != -1) {
		const int32_t row = civ3::cast<DomesticAdvisor*>(self)->first_city + id;
		if (row < civ3::cast<DomesticAdvisor*>(self)->city_count) {
			civ3::cast<DomesticAdvisor*>(self)->hovered_row = row;
			if (civ3::cast<DomesticAdvisor*>(self)->sounded_row != row) {
				say_again(self);
				sound_if_on(::civ3::source_literals::str_mouseoverleftright.ptr());
				hover_refresh(self);
			}
		} else {
			civ3::cast<DomesticAdvisor*>(self)->hovered_row = -1;
			if (civ3::cast<DomesticAdvisor*>(self)->sounded_row != -1) {
				say_again(self);
				hover_refresh(self);
			}
		}
	} else {
		civ3::cast<DomesticAdvisor*>(self)->hovered_row = -1;
		if (civ3::cast<DomesticAdvisor*>(self)->sounded_row != -1) {
			civ3::cast<DomesticAdvisor*>(self)->sounded_row = -1;
			refresh(self);
		}
	}
	// The sound of the production's column.
	if (civ3::engine::feedback_on()) {
		uint32_t found = rows;
		if (x > 0x32a && x < 0x39d) {
			for (uint32_t row = 0; row < rows; ++row) {
				if (!city_at(row_id(self, static_cast<int32_t>(row)))) continue;
				const int32_t top = civ3::cast<DomesticAdvisor*>(self)->order_boxes[row].top;
				if (top < y && top + 0x23 > y) {
					found = row;
					break;
				}
			}
		}
		if (found == rows) {
			civ3::cast<DomesticAdvisor*>(self)->hovered_order = -1;
		} else if (civ3::cast<DomesticAdvisor*>(self)->hovered_order != static_cast<int32_t>(found)) {
			sound_if_on(::civ3::source_literals::str_mouseoverright.ptr());
			civ3::cast<DomesticAdvisor*>(self)->hovered_order = found;
		}
	}
	const bool tab = static_cast<uint8_t>(civ3::ui::advisors_hover_tabs(&the_advisors(), x, y));
	if (!tab && !over) civ3::engine::tooltip_hide();
}

void domestic_advisor_draw_icons(Form* self) {
	struct Icon {
		Sprite* sprite;
		uint32_t x, y;
	};
	const auto icons_art = domestic_icons();
	const std::array<Icon, 11> icons = {{{&icons_art[6], 0xea, 0xf5},
	                                     {&icons_art[5], 0xf1, 0xfa},
	                                     {&icons_art[4], 0x114, 0xf5},
	                                     {&icons_art[3], 0x11b, 0xfa},
	                                     {&icons_art[2], 0x145, 0xf5},
	                                     {&icons_art[1], 0x14c, 0xfa},
	                                     {&icons_art[11], 0x1b3, 0xf5},
	                                     {&happy_icon(), 0x1bf, 0xf5},
	                                     {&icons_art[0], 0x1e5, 0xf5},
	                                     {&icons_art[23], 0x210, 0xf6},
	                                     {&art_assets::domestic_gold_icon(), 0x18f, 0xf5}}};
	for (const Icon& icon : icons) civ3::engine::sprite_draw(icon.sprite, surface_of(self), icon.x, icon.y, nullptr);
}

int32_t domestic_advisor_column_tip(Form* self, int32_t x, int32_t y) {
	if (y <= 0xfa || y >= 0x122) {
		clear_tips(civ3::cast<DomesticAdvisor*>(self));
		return 8;
	}
	struct Column {
		int32_t lo, hi;
		int32_t index;
		int32_t back;
		uint32_t text;
	};
	static constexpr std::array<Column, 7> columns = {{{0xf1, 0x117, 0, 0x12, 30},
	                                                   {0x11b, 0x141, 1, 0x14, 31},
	                                                   {0x1b9, 0x1df, 2, 0xa, 32},
	                                                   {0x14c, 0x172, 3, 0xa, 33},
	                                                   {0x18f, 0x1b5, 5, 0xa, 35},
	                                                   {0x1e5, 0x20b, 6, 0xa, 36},
	                                                   {0x210, 0x236, 7, 0xa, 37}}};
	for (const Column& column : columns) {
		if (x <= column.lo || x >= column.hi) continue;
		uint8_t& flag = civ3::cast<DomesticAdvisor*>(self)->tips_shown[column.index];
		if (flag) return column.index;
		clear_tips(civ3::cast<DomesticAdvisor*>(self));
		flag = 1;
		UiRect* rect = tip_rect(self, x - column.back, y);
		civ3::engine::window_invalidate(civ3::cast<civ3::Window*>(self), rect);
		civ3::engine::window_show_tip(civ3::cast<civ3::Window*>(self), civ3::cast<DomesticAdvisor*>(self)->labels[static_cast<int32_t>(column.text)].ptr(), rect);
		return column.index;
	}
	return 8;
}

void domestic_advisor_press(Form* self, int32_t x, int32_t y) {
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->science_box, x, y)) {
		civ3::cast<DomesticAdvisor*>(self)->dragging[0] = 1;
		sound_if_on(::civ3::source_literals::str_mousescroll.ptr());
	}
	if (in_box(&civ3::cast<DomesticAdvisor*>(self)->luxury_box, x, y)) {
		civ3::cast<DomesticAdvisor*>(self)->dragging[1] = 1;
		sound_if_on(::civ3::source_literals::str_mousescroll.ptr());
	}
}

void domestic_advisor_release_drag(Form* self, int32_t, int32_t) {
	clear_dragging(civ3::cast<DomesticAdvisor*>(self));
	stop_if_on();
}

void domestic_advisor_scrolled(Form* self, int32_t, int32_t position) {
	civ3::cast<DomesticAdvisor*>(self)->first_city = static_cast<uint16_t>(position);
	refresh(self);
}

void domestic_advisor_help_at(Form* self, int32_t x, int32_t y) {
	const auto open = [&](gaddr<const char> page) {
		civ3::engine::tooltip_hide();
		civ3::ui::civilopedia_open(&the_civilopedia(), page, 1);
	};
	if (y > 0xf5 && y < 0x122) {
		if (x > 0xea && x < 0x117) open(::civ3::source_literals::str_gcon_food.ptr());
		if (x > 0x114 && x < 0x141) open(::civ3::source_literals::str_gcon_shields.ptr());
		if (x > 0x145 && x < 0x172) open(::civ3::source_literals::str_gcon_commerce.ptr());
		if (x > 0x18f && x < 0x1b5) open(::civ3::source_literals::str_gcon_maintenance.ptr());
		if (x > 0x1b9 && x < 0x1df) open(::civ3::source_literals::str_gcon_happy_faces.ptr());
		if (x > 0x1e5 && x < 0x20b) open(::civ3::source_literals::str_gcon_research.ptr());
		if (x > 0x210 && x < 0x236) open(::civ3::source_literals::str_gcon_treasury.ptr());
		return;
	}
	if (over_left_of(&civ3::cast<DomesticAdvisor*>(self)->government_box, x, y)) return open(::source_literals::str_gcon_governments.ptr());
	if (over_left_of(&civ3::cast<DomesticAdvisor*>(self)->mobilize_box, x, y)) open(::source_literals::str_gcon_mobilization.ptr());
}

void domestic_advisor_header_click(Form* self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf5 || y >= 0x122) return;
	const auto in = [&](int32_t lo, int32_t hi) { return x > lo && x < hi; };
	if (in(0x60, 0xf1)) return choose_column(self, shift ? 0 : 9);
	if (in(0xea, 0x117)) return choose_column(self, shift ? 0xb : 1);
	if (in(0x114, 0x141)) return choose_column(self, shift ? 0xc : 2);
	if (in(0x145, 0x172)) return choose_column(self, shift ? 0xd : 3);
	if (in(0x18f, 0x1b5)) return choose_column(self, 4);
	if (in(0x1b9, 0x1df)) return choose_column(self, shift ? 0xe : 5);
	if (in(0x1e5, 0x20b)) return choose_column(self, 6);
	if (in(0x210, 0x236)) return choose_column(self, 7);
	if (in(0x290, 0x335)) return choose_column(self, 8);
	if (in(0x352, 0x3ca)) return choose_column(self, 0xa);
	refresh(self);
}

bool domestic_advisor_release(Form* self) {
	if (!civ3::cast<DomesticAdvisor*>(self)->keeps_art) {
		DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
		const auto release = [&](Sprite*& field, uint32_t count) {
			Sprite* art = &*field;
			if (!art) return;
			art->delete_vector(count);
			field = nullptr;
		};
		for (uint32_t k = 0; k < 3; ++k) {
			release(advisor->plus_art, 3);
			release(advisor->minus_art, 3);
			release(advisor->button_art[k], 1);
		}
	}
	return true;
}

void domestic_advisor_wheel(Form* self, int32_t delta, int32_t, int32_t) {
	civ3::engine::tooltip_hide();
	if (delta > 0) {
		if (civ3::cast<DomesticAdvisor*>(self)->scroll_bar.position > 0) {
			civ3::cast<DomesticAdvisor*>(self)->first_city = static_cast<uint16_t>(static_cast<uint16_t>(civ3::cast<DomesticAdvisor*>(self)->first_city) - 1);
			refresh(self);
		}
	} else if (delta < 0 && civ3::cast<DomesticAdvisor*>(self)->scroll_bar.position < civ3::cast<DomesticAdvisor*>(self)->city_count - static_cast<int32_t>(rows)) {
		civ3::cast<DomesticAdvisor*>(self)->first_city = static_cast<uint16_t>(static_cast<uint16_t>(civ3::cast<DomesticAdvisor*>(self)->first_city) + 1);
		refresh(self);
	}
}

void domestic_advisor_command(Form* self, int32_t id) {
	switch (id) {
	case 0:
	case 1:
		if (civ3::cast<DomesticAdvisor*>(self)->city_count > 0) civ3::ui::domestic_advisor_set_science(self, static_cast<int32_t>(id == 0 ? 1u : ~0u));
		break;
	case 2:
	case 3:
		if (civ3::cast<DomesticAdvisor*>(self)->city_count > 0) civ3::ui::domestic_advisor_set_luxury(self, static_cast<int32_t>(id == 2 ? 1u : ~0u));
		break;
	case 4:
		self->window.parent->window.invoke_button(0);
		break;
	default:
		break;
	}
}

// The city a word of the domestic advisor's is on: the row under the
// mouse, else one that rand picks; its city by id, or none.
namespace {
City* advice_city(Form* self) {
	const uint16_t count = static_cast<uint16_t>(civ3::cast<DomesticAdvisor*>(self)->city_count);
	uint32_t row = static_cast<uint32_t>(civ3::cast<DomesticAdvisor*>(self)->hovered_row);
	if (row == 0xffffffffu) {
		row = count ? static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(count)) : 0;
		row &= 0xffff;
	}
	const int16_t id = civ3::cast<DomesticAdvisor*>(self)->city_ids[static_cast<int32_t>(row)];
	return find_city(&the_city_list(), id);
}
void param_text(uint32_t index, gaddr<const char> text) { civ3::engine::text_param_string(index, text, -1, -1); }
// The screen player's leader's title, as the script's ruler is named.
gaddr<char> ruler_title() {
	Player* me = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player));
	const int32_t gov = me->government;
	const int32_t gender = players::leader_gender(me);
	return biq::government::leader_title(&leader_titles(), gov, gender);
}
} // namespace

// The parameters of DOMESTICADVICECITYSIZE (0x005211f0) on a city of the
// list's: its name, its food (some to spare or too little: the labels' lines
// 0x3164 and 0x3268, with 0x1a08), the ruler's title, and where its store
// would let it grow past its size level, the improvement it needs (0x3b8c an
// aqueduct's kind, 0x3c90 the rest). advice_value 2. A surplus over 1 first
// sets the much-to-spare line 0x3060, with 0x2f5c, and advice_value 0, which
// the original overwrites at once as for any surplus (0x005212c2 to
// 0x005212e6). Whether the list has a city.
bool domestic_advisor_city_advice(Form* self) {
	if (!static_cast<uint16_t>(civ3::cast<DomesticAdvisor*>(self)->city_count)) return false;
	City* city = advice_city(self);
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	auto& labels = advisor->labels;
	param_text(0, city->name.ptr());
	int32_t& value = the_advisors().mood;
	const int32_t surplus = city->yields[City::food_surplus];
	if (surplus > 1) {
		param_text(1, labels[42].ptr());
		param_text(3, labels[41].ptr());
		value = 0;
	}
	if (city->yields[City::food_surplus] > 0) {
		param_text(1, labels[43].ptr());
		param_text(3, labels[20].ptr());
	} else {
		param_text(1, labels[44].ptr());
		param_text(3, labels[20].ptr());
	}
	value = 2;
	param_text(2, ruler_title());
	param_text(4, ::civ3::source_literals::str_none.ptr());
	// The city's size level: 0 or 1 within the second's most, else 2.
	const int32_t size = city->population.size;
	auto&& most = city_level_max_sizes();
	int32_t level = 2;
	if (size <= most[1]) level = size > most[0] ? 1 : 0;
	const int32_t food = city->food;
	const int32_t factor = players::food_cost_factor(player(city->owner), false);
	if (food >= factor * (level + 1) * 2) {
		const int32_t needed = cities::requires_improvement_to_grow(city);
		if (needed != -1) {
			const auto buildings = civ3::the_scenario().buildings;
			param_text(4, labels[buildings[static_cast<uint32_t>(needed)].flags & biq::Building::allows_city_level_2 ? 53 : 54].ptr());
		}
	}
	return true;
}

// The parameters of DOMESTICADVICEHAPPINESS (0x00521440): the ruler's
// title, and of a city of the list's (made again where the player's
// cities are other than its rows), its name and its citizens' moods:
// more of mood 0 than of mood 2 (0x3470), fewer (0x3574, advice_value 2),
// as many (0x3678, and advice_value 0 for these and the first). Whether
// the list had a city.
bool domestic_advisor_happiness_advice(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	auto& labels = advisor->labels;
	const int16_t count = static_cast<int16_t>(static_cast<uint16_t>(advisor->city_count));
	if (!count) return false;
	if (count != player(static_cast<uint32_t>(civ3::the_main_screen().screen_player))->city_count) {
		civ3::ui::domestic_advisor_list_cities(self);
		domestic_advisor_sort(self);
	}
	param_text(0, ruler_title());
	City* city = advice_city(self);
	if (!city) return true;
	param_text(1, city->name.ptr());
	const auto mood = [&](int32_t m) { return cities::citizens_in_mood(city, m); };
	int32_t& value = the_advisors().mood;
	uint32_t line;
	const int32_t unhappy = mood(2);
	if (mood(0) > unhappy) {
		line = 46;
	} else {
		const int32_t unhappy_again = mood(2);
		if (mood(0) < unhappy_again) {
			param_text(2, labels[47].ptr());
			value = 2;
			return true;
		}
		line = 48;
	}
	param_text(2, labels[static_cast<int32_t>(line)].ptr());
	value = 0;
	return true;
}

uint8_t domestic_advisor_keeps_art(Form* self) { return civ3::cast<DomesticAdvisor*>(self)->keeps_art; }

// The advisors' base, two fonts (0x3eb8 and 0x3ed8), its regions' table
// (0x4020), a sprite (0x4570), its scroll bar (0x45a8) and five buttons,
// and its vtables.
Form* domestic_advisor_construct(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	construct_advisor_base(civ3::cast<Advisor*>(self));
	for (uint32_t i = 0; i < std::size(advisor->fonts); ++i)
		engine::font_construct(&advisor->fonts[i]);
	construct_table(&advisor->regions);
	construct_sprite(&advisor->panel_sprite);
	construct_scroll_bar(&advisor->scroll_bar);
	for (uint32_t i = 0; i < std::size(advisor->arrows); ++i)
		construct_button(&advisor->arrows[i]);
	construct_button(&advisor->close_button);
	set_form_vtables(self, CIV3_VTABLE(domestic_advisor_vtable), CIV3_VTABLE(domestic_advisor_part_vtable));
	return self;
}
void domestic_advisor_destruct(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	set_form_vtables(self, CIV3_VTABLE(domestic_advisor_vtable), CIV3_VTABLE(domestic_advisor_part_vtable));
	button_destruct(&advisor->close_button);
	for (size_t i = std::size(advisor->arrows); i-- > 0;)
		button_destruct(&advisor->arrows[i]);
	destruct_scroll_bar(&advisor->scroll_bar.form);
	destruct_sprite(&advisor->panel_sprite);
	destruct_table(&advisor->regions);
	destruct_font(&advisor->fonts[1]);
	destruct_font(&advisor->fonts[0]);
	destruct_advisor_base(civ3::cast<Advisor*>(self));
}

Form* domestic_advisor_delete(Form* self, int32_t flags) {
	domestic_advisor_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

Form* domestic_advisor_delete_from_surface(Surface* surface, int32_t flags) {
	return domestic_advisor_delete(Form::from_surface(surface), flags);
}

void domestic_advisor_draw_title(Form* self) {
	Surface* surface = surface_of(self);
	set_font(surface, font(0x18));
	style_black(surface);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[23].ptr());
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	Surface* back = &advisor_background();
	const uint32_t width = back->jgl_surface ? civ3::cast<civ3::engine::WindowSurface*>(back->jgl_surface)->width() : 0;
	civ3::engine::surface_copy_same_area(back, surface, 0, 0x15, width, 0x1a);
	// Its rectangle, which the text's drawing gets a pointer to; the call goes below it.
	Clip rect_storage{};
	Clip* rect = civ3::local_view<Clip>(rect_storage);
	rect->left = 0xf7;
	rect->top = 0x15;
	rect->right = 0x309;
	rect->bottom = 0x2f;
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect, static_cast<int32_t>(civ3::temp_str().size()));
}

void domestic_advisor_draw_sliders(Form* self) {
	Surface* surface = surface_of(self);
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	Player* owner = screen_owner();
	const auto icons = domestic_icons();
	Sprite* science_icon = &icons[0];
	Sprite* luxury_icon = &icons[11];
	const auto box = [&](UiRect* rect, int32_t rate, Sprite* icon, int32_t top, int32_t bottom) {
		const int32_t x = rate * 16 + 0x23b;
		place_box(rect, x, top, x + icon->width, icon->height + bottom);
	};
	box(&advisor->science_box, owner->science_rate, science_icon, 0x57, 0x57);
	box(&advisor->luxury_box, owner->luxury_rate, luxury_icon, 0x83, 0x86);
	temp_clear();
	DrawingFont* f = font(0xa);
	const auto percent = [&](int32_t rate, uint32_t y) {
		temp_append_int(rate * 10);
		temp_append("%");
		engine::surface_draw_text_area_with_font(surface, f, temp_str().ptr(), 0x2fa, y, 0x19, 0xa, static_cast<int32_t>(civ3::temp_str().size()));
	};
	percent(owner->science_rate, 0x5f);
	temp_clear();
	percent(owner->luxury_rate, 0x8c);
	temp_clear();
	engine::sprite_draw(science_icon, &self->surface, static_cast<uint32_t>(advisor->science_box.left), static_cast<uint32_t>(advisor->science_box.top) - 6, nullptr);
	engine::sprite_draw(luxury_icon, &self->surface, static_cast<uint32_t>(advisor->luxury_box.left), static_cast<uint32_t>(advisor->luxury_box.top), nullptr);
}

void domestic_advisor_draw_cities(Form* self) {
	Surface* surface = surface_of(self);
	// The line's text (a local of the original's that draws get pointers to) and what the city builds, which
	// the turns' function gets a pointer to, where the original's frame has them; those calls go below them.

	civ3::FixedString<0x104> line{};
	CityOrder order_storage{};
	CityOrder* order = civ3::local_view<CityOrder>(order_storage);
	const auto put_line = [&](const std::string& s) { line.assign(s); };
	const auto line_at = [&](const std::string& s, DrawingFont* f, int32_t x, int32_t y) {
		put_line(s);
		civ3::engine::surface_draw_text_at(surface, f, line.ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(s.size()));
	};
	const auto line_right = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		civ3::engine::surface_draw_text_right_width_with_font(surface, &*civ3::cast<DomesticAdvisor*>(self)->row_font, line.ptr(), static_cast<uint32_t>(x - 0x14), static_cast<uint32_t>(y), 0x14, static_cast<int32_t>(s.size()));
	};
	const auto line_centered = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		civ3::engine::surface_draw_text_centered_at_with_font(surface, &*civ3::cast<DomesticAdvisor*>(self)->row_font, line.ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(s.size()));
	};
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	const auto label = [&](uint32_t index) { return std::string(advisor->labels[static_cast<int32_t>(index)].view()); };
	const auto number = [](int32_t v) { return std::to_string(v); };
	DrawingFont* f = font(0xc);
	int32_t k = civ3::cast<DomesticAdvisor*>(self)->first_city;
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[19].ptr());
	draw_temp_at(surface, f, 0x74, 0x102);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[18].ptr());
	draw_temp_at(surface, f, 0x2b8, 0x102);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[15].ptr());
	draw_temp_at(surface, f, 0x37a, 0x102);
	uint32_t row = 0;
	for (;;) {
		const int32_t id = civ3::cast<DomesticAdvisor*>(self)->city_ids[k];
		if (id == -1 || row >= rows) break;
		// A row of a city that isn't the player's holds the loop here, as the original's: the list's function makes none.
		City* city = find_city(&the_city_list(), id);
		if (!city || city->owner != static_cast<uint32_t>(civ3::the_main_screen().screen_player)) continue;
		UiRect* row_box = &civ3::cast<DomesticAdvisor*>(self)->row_boxes[static_cast<int32_t>(row)];
		const int32_t left = row_box->left, y = row_box->top + 0xf;
		temp_clear();
		temp_append_at(city->name.ptr());
		if (civ3::temp_str().size() > 0xa) {
			civ3::temp_str()[0xa] = 0;
			temp_append("...");
		}
		// The city's name: the row under the mouse's colour, else in disorder's, and bold by its flag.
		if (civ3::cast<DomesticAdvisor*>(self)->hovered_row == k) {
			style(surface, 0x80005960);
		} else {
			f = font_get(0xc, city->governor & 1 ? 2 : 0);
			if (city->status & 1) style(surface, 0x80007464);
			else style_black(surface);
		}
		draw_temp_at(surface, f, left + 0xf, y);
		temp_clear();
		f = font(0xc);
		style_black(surface);
		int32_t x = left + 0x9f;
		const std::string divider = label(20);
		line_at(divider, f, x, y);
		style(surface, 0x80007464);
		line_right(number(city->yields[City::food_eaten]), x, y);
		style(surface, 0x80003924);
		line_at(number(city->yields[City::food_surplus]), civ3::cast<DomesticAdvisor*>(self)->row_font, x + 4, y);
		x += 0x2a;
		style_black(surface);
		line_at(divider, f, x, y);
		style(surface, 0x80007464);
		line_right(number(city->yields[City::shield_waste]), x, y);
		style(surface, 0x800014d2);
		line_at(number(city->yields[City::shields_net]), civ3::cast<DomesticAdvisor*>(self)->row_font, x + 4, y);
		x += 0x2a;
		style_black(surface);
		line_at(divider, f, x, y);
		style(surface, 0x80007464);
		line_right(number(city->yields[City::corruption]), x, y);
		style_black(surface);
		line_at(number(city->yields[City::commerce_net]), civ3::cast<DomesticAdvisor*>(self)->row_font, x + 4, y);
		x += 0x42;
		// Its upkeep, under a government that charges one.
		style(surface, 0x80007464);
		const int32_t government = player(city->owner)->government;
		const bool charged = the_scenario().governments[government].requires_maintenance != 0;
		line_centered(number(charged ? city->upkeep : 0), x, y);
		x += 0x32;
		style_black(surface);
		line_at(divider, f, x, y);
		const int32_t content = static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::citizens_in_mood(city, 0)));
		style(surface, 0x80002239);
		line_right(number(content), x, y);
		line_at(number(static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::citizens_in_mood(city, 1)))), civ3::cast<DomesticAdvisor*>(self)->row_font, x + 4, y);
		x += 0x2a;
		style(surface, 0x80004891);
		line_centered(number(static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::net_commerce(city, 1, true)))), x, y);
		x += 0x2c;
		style(surface, 0x800041e0);
		line_centered(number(static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::net_commerce(city, 2, false)))), x, y);
		city_draw_citizens(city, surface, &civ3::cast<DomesticAdvisor*>(self)->order_boxes[static_cast<int32_t>(row)], uint8_t{1});
		x += 5 + 0x13b;
		city_draw_order_icon(city, surface, x, row_box->top);
		// What it builds, and in how many turns.
		const int32_t which = city->order.id, kind = city->order.type;
		x += 0x22;
		temp_clear();
		if (kind == City::improvement) temp_append_at(the_scenario().buildings[which].name.ptr());
		else if (kind == City::unit) temp_append_at(the_scenario().unit_types[which].name.ptr());
		DrawingFont* build_font = font_get(0xa, city->governor & 0x10 ? 2 : 0);
		style(surface, 0x800014d2);
		set_font(surface, font(0xa));
		const int32_t room = 0x3b6 - x;
		fit_cutting(civ3::temp_str().ptr(), surface, room);
		const int32_t top = y - 4;
		draw_temp_at(surface, build_font, x, top);
		order->id = which;
		order->type = kind;
		const auto turns = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::cities::order_turns(city, civ3::cast<CityOrder*>(order), true))); };
		temp_clear();
		std::string text = label(21) + number(turns());
		temp_append(" ");
		text += label(turns() > 1 ? 16 : 17);
		text += label(22);
		put_line(text);
		fit_cutting(line.ptr(), surface, room);
		civ3::engine::surface_draw_text_at(surface, build_font, line.ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(top + 0xa), line.size());
		f = civ3::cast<DomesticAdvisor*>(self)->row_font;
		++row;
		++k;
	}
}

void domestic_advisor_draw_income(Form* self) {
	Surface* surface = surface_of(self);
	Player* player = the_player();
	const auto gold_line = [&](uint32_t label, DrawingFont* f, int32_t y, int32_t value) {
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[static_cast<int32_t>(label)].ptr());
		temp_append(" ");
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[25].ptr());
		temp_append_int(value);
		civ3::engine::surface_draw_text_right_with_font(surface, f, civ3::temp_str().ptr(), 0xce, static_cast<uint32_t>(y), static_cast<int32_t>(civ3::temp_str().size()));
		temp_clear();
	};
	const auto height = [&](DrawingFont* f) { return f->baseline_height; };
	// What comes in: from cities, taxmen, other civilizations and interest.
	DrawingFont* f = font(0xc);
	style_black(surface);
	temp_clear();
	gold_line(1, f, 0x64, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::gnp(player))));
	int32_t y = height(f) * 2 + 0x62;
	gold_line(3, f, y, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::cities_gold(player))));
	y += height(f) * 2 - 2;
	gold_line(2, f, y, game::player_tribute_income(player));
	const int32_t line_step = height(f) * 2 - 2;
	gold_line(4, f, y + line_step, game::player_small_wonder_income(player));
	DrawingFont* title = font(0xe);
	style(surface, 0x80000de5);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[0].ptr());
	temp_append(" ");
	temp_append_int(static_cast<int32_t>(static_cast<uint32_t>(civ3::players::total_income(player))));
	draw_temp_at(surface, title, 0xfa, 0x6a);
	// What goes out.
	f = font(0xc);
	style_black(surface);
	const auto cost_line = [&](int32_t at_y, int32_t value, uint32_t label) {
		temp_clear();
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[26].ptr());
		temp_append_int(value);
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[static_cast<int32_t>(label)].ptr());
		draw_temp_at(surface, f, 0x181, at_y);
	};
	cost_line(0x5b, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::cities_science(player))), 24);
	y = height(f) * 2 + 0x59;
	f = font(0xc);
	style_black(surface);
	cost_line(y, game::player_cities_luxury_upkeep(player), 29);
	y += height(f) * 2 - 2;
	cost_line(y, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::cities_corruption(player))), 6);
	y += height(f) * 2 - 2;
	const uint32_t government = screen_owner()->government;
	cost_line(y, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::improvements_maintenance(player, static_cast<int32_t>(government)))), 7);
	y += height(f) * 2 - 2;
	cost_line(y, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::units_maintenance(player, static_cast<int32_t>(screen_owner()->government)))), 8);
	const int32_t last_step = height(f) * 2 - 2;
	temp_clear();
	cost_line(y + last_step, static_cast<int32_t>(static_cast<uint32_t>(civ3::players::gold_paid(player))), 9);
	style(surface, 0x80007464);
	DrawingFont* expenses = font(0xe);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[5].ptr());
	temp_append(" ");
	temp_append_int(game::player_total_costs(player));
	draw_temp_at(surface, expenses, 0xfa, 0x9b);
	// The balance: its word by its sign, its gain or loss, the treasury.
	font(0xc);
	DrawingFont* big = font(0xe);
	temp_clear();
	const auto income = static_cast<int32_t>(static_cast<uint32_t>(civ3::players::compute_income(player)));
	uint32_t word;
	if (income < 0) {
		style(surface, 0x80007464);
		word = 13;
	} else if (income == 0) {
		style_black(surface);
		word = 12;
	} else {
		style(surface, 0x80000de5);
		word = 11;
	}
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[static_cast<int32_t>(word)].ptr());
	draw_temp_at(surface, big, 0x187, 0xc6);
	style(surface, 0x800035b4);
	temp_clear();
	DrawingFont* net = font(0xe);
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[38].ptr());
	temp_append(" ");
	if (income >= 0) {
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[39].ptr());
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[25].ptr());
	} else {
		temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[40].ptr());
	}
	temp_append_int(income);
	draw_temp_at(surface, net, 0xfa, 0xc6);
	temp_clear();
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[27].ptr());
	temp_append(" ");
	temp_append_int(static_cast<int32_t>(static_cast<uint32_t>(screen_owner()->gold_rest) + static_cast<uint32_t>(screen_owner()->gold_key)));
	temp_append(" ");
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[28].ptr());
	draw_temp_centered(surface, net, 0x4b, 0xc6, 0xa3);
	// What the player researches, and in how many turns.
	style(surface, 0x80004891);
	temp_clear();
	DrawingFont* science = font(0xc);
	const int32_t research = screen_owner()->research;
	if (research == -1) return;
	civ3::players::research_name(player, civ3::temp_str().ptr());
	temp_append(" ");
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[21].ptr());
	civ3::players::research_turns_text(player, civ3::temp_str().ptr(), research, true);
	temp_append_at(civ3::cast<DomesticAdvisor*>(self)->labels[22].ptr());
	set_font(surface, science);
	fit_by_surface(surface, 0xda);
	draw_temp_at(surface, science, 0x236, 0xa9);
}

void domestic_advisor_sort(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	if (advisor->city_count < 2) return;
	const int32_t sorted = advisor->column;
	advisor->sorted_column = sorted;
	advisor->sorted_ascending[sorted] = advisor->ascending[sorted];
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at 0
	// rather than an unset local where none does at all.
	int32_t chosen = 0;
	for (int32_t out = 0; out < advisor->city_count; ++out) {
		const auto ascending = [&] { return advisor->ascending[advisor->column] == 1; };
		int32_t bound = ascending() ? -9999 : 9999;
		int32_t best = -1, order_kind = 0, order_id = 0;
		for (int32_t k = 0; k < advisor->city_count; ++k) {
			const int32_t id = advisor->city_ids[k];
			if (id == -1) continue;
			City* city = city_at(id);
			if (!city) continue;
			City* candidate = city;
			const int32_t column = advisor->column;
			const bool up = ascending();
			const auto take = [&] {
				best = candidate->id;
				chosen = k;
			};
			const auto passes = [&](int32_t v) { return up ? v >= bound : v <= bound; };
			const auto by_field = [&](int32_t v) {
				if (passes(v)) {
					take();
					bound = v;
				}
			};
			// A call's value that passes is asked for again, and that one kept.
			const auto by_call = [&](const auto& evaluate) {
				if (!passes(evaluate())) return;
				take();
				bound = evaluate();
			};
			switch (column) {
			case 0:
				if (best == -1) {
					take();
				} else {
					Date* a = &candidate->founded, *b = &city_at(best)->founded;
					const bool later = up ? static_cast<uint8_t>(civ3::ui::date_before(a, b)) != 0 : culture_date_after(a, b);
					if (!later) take();
				}
				break;
			case 1: by_field(candidate->yields[3]); break;
			case 2: by_field(candidate->yields[4]); break;
			case 3: by_field(candidate->yields[5]); break;
			case 4: by_field(candidate->upkeep); break;
			case 5: by_call([&] { return cities::citizens_in_mood(candidate, 0); }); break;
			case 6: by_call([&] { return cities::net_commerce(candidate, 1, 1); }); break;
			case 7: by_call([&] { return cities::net_commerce(candidate, 2, 0); }); break;
			case 8: by_field(candidate->population.size); break;
			case 9:
				if (best == -1) {
					take();
				} else {
					const int32_t compared = crt::compare_ignoring_case(candidate->name.ptr(), city_at(best)->name.ptr());
					if (up ? compared >= 0 : compared <= 0) take();
				}
				break;
			case 0xa: {
				// By what it builds: kind, then which of it.
				CityOrder* production = &candidate->order;
				const int32_t kind = production->type, which = production->id;
				const bool better = up ? kind > order_kind || (kind == order_kind && which >= order_id)
				                       : kind < order_kind || (kind == order_kind && which <= order_id);
				if (order_kind == 0 || better) {
					take();
					order_id = which;
					order_kind = kind;
				}
				break;
			}
			case 0xb: by_field(candidate->yields[0]); break;
			case 0xc: by_field(candidate->yields[1]); break;
			case 0xd: by_field(candidate->yields[2]); break;
			case 0xe: by_call([&] { return cities::citizens_in_mood(candidate, 1); }); break;
			default: break;
			}
		}
		advisor->city_ids[chosen] = -1;
		order[static_cast<size_t>(out)] = static_cast<int16_t>(best);
	}
	for (int32_t k = 0; k < advisor->city_count; ++k)
		advisor->city_ids[k] = order[static_cast<size_t>(k)];
}

void city_draw_order_icon(City* city, Surface* surface, int32_t x, int32_t y) {
	CityOrder* order = &city->order;
	const int32_t kind = order->type, which = order->id;
	Sprite* sprite = nullptr;
	if (kind == 2) sprite = &the_unit_icons()[the_scenario().unit_types[which].icon];
	else if (kind == 1) sprite = city_form_building_icon(&the_city_form(), static_cast<int32_t>(which), false);
	else return;
	civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}

void domestic_advisor_list_cities(Form* self) {
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	advisor->city_count = 0;
	for (uint32_t k = 0; k < 512; ++k) advisor->city_ids[k] = -1;
	for (int32_t k = 0; k <= the_city_list().last; ++k) {
		City* city = civ3::cast<City*>(the_city_list().object(k));
		if (!city || city->owner != static_cast<uint32_t>(civ3::the_main_screen().screen_player)) continue;
		const int32_t n = advisor->city_count;
		advisor->city_ids[n] = static_cast<int16_t>(k);
		advisor->city_count = static_cast<uint16_t>(n + 1);
	}
	// The list's top kept within it; with fewer than its rows' cities the
	// top goes below 0, as the original has it.
	if (!advisor->first_city) return;
	const int32_t n = advisor->city_count;
	if (n < static_cast<int32_t>(rows)) advisor->first_city = 0;
	if (n < advisor->first_city + static_cast<int32_t>(rows)) advisor->first_city = static_cast<uint16_t>(n - static_cast<int32_t>(rows));
}

namespace {

// The player's science or luxury rate moved by `delta` tenths, within its
// government's cap and the ten: down, into the taxes; up, the other two
// lowered to fit. In a network game the change is sent instead. The
// sound of the change, and the screen refreshed outside a network game.
void set_rate(Form* self, int32_t delta, bool science) {
	// Its two registers saved; the calls go below them.
	const auto me = [&] { return player(static_cast<uint32_t>(civ3::the_main_screen().screen_player)); };
	const auto rate = [&]() -> int32_t& { return science ? me()->science_rate : me()->luxury_rate; };
	const auto other = [&]() -> int32_t& { return science ? me()->luxury_rate : me()->science_rate; };
	const auto economy = [&] { players::recompute_economy(me()); };
	const int32_t now = rate();
	const int32_t cap = civ3::the_scenario().governments[me()->government].rate_cap;
	const bool network = static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0;
	uint32_t sound;
	if (delta < 1) {
		const int32_t down = -delta != now && now <= -delta ? now : -delta;
		if (network) {
			net::send_rate_change(&the_mp_object(), -down, science);
		} else {
			rate() = rate() - down;
			economy();
			me()->tax_rate = me()->tax_rate + down;
			economy();
		}
		sound = 0x1f;
	} else {
		if (cap < now + delta) delta = cap - now;
		if (network) {
			net::send_rate_change(&the_mp_object(), delta, science);
		} else {
			rate() = rate() + delta;
			economy();
			if (other() + rate() > 10) {
				other() = 10 - rate();
				economy();
			}
			if (me()->tax_rate + other() + rate() > 10) {
				me()->tax_rate = 10 - other() - rate();
				economy();
			}
		}
		sound = 0x20;
	}
	civ3::game::play_sound_effect(sound);
	if (!civ3::net::is_multiplayer()) self->window.refresh();
}

} // namespace

void domestic_advisor_set_science(Form* self, int32_t delta) { set_rate(self, delta, true); }
void domestic_advisor_set_luxury(Form* self, int32_t delta) { set_rate(self, delta, false); }

void domestic_advisor_arrange(Form* self) {
	// The sliders' four arrows (minus and plus of each), at their boxes.
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	const auto art = [&](Button* button, Sprite* sprites) {
		for (uint32_t i = 0; i < std::size(button->images); ++i)
			// Init arranges the closed arrows before the screen loads their sprites.
			button->images[i] = sprites ? (sprites + static_cast<int32_t>(i)) : nullptr;
	};
	constexpr uint32_t arrow_order[] = {0, 2, 1, 3};
	for (uint32_t k = 0; k < 4; ++k) {
		UiRect* box = &advisor->arrow_boxes[k];
		Button* button = &advisor->arrows[static_cast<int32_t>(arrow_order[k])];
		const int32_t left = box->left, top = box->top;
		button_create(button, nullptr, static_cast<int32_t>(k), left, top, box->right - left, box->bottom - top, self, 0u);
		art(button, (k % 2 ? advisor->plus_art : advisor->minus_art));
		civ3::cast<Window*>(button)->close();
	}
	Button* close = &advisor->close_button;
	button_create(close, nullptr, 4, 0x3b8, 0x2ce, 0x48, 0x30, self, 0u);
	art(close, &advisor_close_sprites()[0]);
	temp_clear();
	temp_append_at(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), text_labels()[labels::exit_word / sizeof(uint32_t)]));
	civ3::ui::button_set_tooltip(close, civ3::temp_str().ptr());
	civ3::cast<Window*>(close)->close();
}

void domestic_advisor_draw_government(Form* self) {
	Surface* surface = surface_of(self);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::engine::surface_set_style0(surface, 0x80000000u, ~0u, 2, 2);
	DomesticAdvisor* advisor = civ3::cast<DomesticAdvisor*>(self);
	const auto label = [&](gaddr<char> text, UiRect* box) {
		temp_clear();
		temp_append_at(text);
		draw_temp_at(surface, font(0xc), box->left - 0x5a, box->top + 0xb);
		temp_clear();
	};
	const auto button = [&](UiRect* box, uint32_t panel) {
		Sprite* art(advisor->button_art[advisor->panel_highlighted[static_cast<int32_t>(panel)] ? 1 : 0]);
		engine::sprite_draw(art, &self->surface, static_cast<uint32_t>(box->left), static_cast<uint32_t>(box->top), nullptr);
	};
	const auto text = [&](UiRect* box) { draw_temp_at(surface, font(0xc), box->left + 7, box->top + 8); };
	// The government: its label, its button and its name.
	label(advisor->labels[49].ptr(), &advisor->government_box);
	button(&advisor->government_box, 0);
	Player* me = screen_owner();
	temp_append_at(the_scenario().governments[me->government].name.ptr());
	text(&advisor->government_box);
	temp_clear();
	// The mobilization, with a tech of its flag 0x20: its label, its button
	// and its state, of the two.
	if (players::knows_tech_with_flags(me, 0x20)) {
		label(advisor->labels[50].ptr(), &advisor->mobilize_box);
		button(&advisor->mobilize_box, 1);
		const int32_t mobilized = me->mobilized;
		if (mobilized == 0) temp_append_at(advisor->labels[51].ptr());
		else if (mobilized == 1) temp_append_at(advisor->labels[52].ptr());
		text(&advisor->mobilize_box);
	}
	ScrollBar* bar = &advisor->scroll_bar;
	if (civ3::cast<DomesticAdvisor*>(self)->first_city < 1 && civ3::cast<DomesticAdvisor*>(self)->city_count <= civ3::cast<DomesticAdvisor*>(self)->first_city + static_cast<int32_t>(rows)) {
		civ3::cast<Window*>(bar)->close();
		return;
	}
	civ3::ui::scroll_bar_set_range(bar, 0, civ3::cast<DomesticAdvisor*>(self)->city_count - static_cast<int32_t>(rows));
	civ3::ui::scroll_bar_set_position(bar, civ3::cast<DomesticAdvisor*>(self)->first_city);
	civ3::cast<Window*>(bar)->open(0);
}

} // namespace civ3::ui

namespace civ3::game {

namespace {

constexpr uint32_t player_slots = 32;

uint32_t cities_sum(Player* owner, City::Yield yield) {
	uint32_t sum = 0;
	IdList* cities = &the_city_list();
	const int32_t last = cities->last;
	for (int32_t id = 0; id <= last; ++id) {
		City* city = find_city(cities, id);
		if (city && city->owner == static_cast<uint32_t>(owner->id))
			sum += static_cast<uint32_t>(city->yields[yield]);
	}
	return sum;
}

} // namespace

int32_t player_small_wonder_income(Player* player_address) {
	Player* owner = player_address;
	const uint32_t count = static_cast<uint32_t>(players::count_wonders_with_small_flag(owner, 8, nullptr));
	const uint32_t treasury = static_cast<uint32_t>(owner->gold_rest) + static_cast<uint32_t>(owner->gold_key);
	const int32_t income = static_cast<int32_t>(count * treasury) / 20;
	return income > 0x32 ? 0x32 : income;
}

int32_t player_tribute_income(Player* player_address) {
	Player* owner = player_address;
	const uint32_t mask = the_game().player_bits;
	uint32_t sum = 0;
	for (uint32_t k = 1; k < player_slots; ++k) {
		Player* other = player(k);
		if (!(mask >> (other->id & 31) & 1)) continue;
		sum += static_cast<uint32_t>(other->unknown_e30[owner->id]);
	}
	return static_cast<int32_t>(sum);
}

int32_t player_cities_luxury_upkeep(Player* player_address) {
	return static_cast<int32_t>(cities_sum(player_address, City::luxury));
}

int32_t player_total_costs(Player* player_address) {
	Player* owner = player_address;
	uint32_t total = cities_sum(owner, City::science) + cities_sum(owner, City::luxury) +
	                 cities_sum(owner, City::corruption);
	const int32_t government = owner->government;
	uint32_t units = 0;
	if (owner->city_count) {
		// Unit support writes the per-unit cost through the caller's local.
		civ3::storage_t<int32_t> support_storage{};
		const auto support = civ3::local_view<int32_t>(support_storage);
		players::unit_support(owner->id, government, support.ptr(), gaddr<int32_t>(nullptr));
		const uint32_t each = static_cast<uint32_t>(support.get());
		const auto over = [&] {
			const uint32_t units_there = static_cast<uint32_t>(owner->unit_count) -
			                             static_cast<uint32_t>(players::maintenance_free_units(owner));
			return (units_there - static_cast<uint32_t>(players::free_unit_count(owner, government))) * each;
		};
		if (static_cast<int32_t>(over()) > 0) units = over();
	}
	total += static_cast<uint32_t>(players::improvements_maintenance(owner, government)) + units;
	const uint32_t mask = the_game().player_bits;
	uint32_t tribute = 0;
	for (uint32_t k = 1; k < player_slots; ++k)
		if (mask >> (player(k)->id & 31) & 1) tribute += static_cast<uint32_t>(owner->unknown_e30[k]);
	return static_cast<int32_t>(tribute + total);
}

} // namespace civ3::game

