// The domestic advisor's screen (civ3/include/civ3/ui/advisor_domestic.h).

#include "civ3/ui/art_assets.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/front_end.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/game.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/scroll_bar.h"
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

#include <array>
#include <cstring>
#include <string>


namespace civ3::ui {

namespace {

using namespace advisor_text;

// The screen's fields, by their places in the form.
// The window's slots.
constexpr uint32_t rows = 9;
CIV3_GLOBAL(domestic_culture_advisor, culture_advisor, Form);
CIV3_GLOBAL(advisor_background, advisor_background, Surface);
CIV3_GLOBAL(default_tooltip_font, default_tooltip_font, uint32_t);
CIV3_GLOBAL(happy_icon, happy_icon, Sprite);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t surface_of(Form self) { return self.surface().addr; }
void clear_dragging(DomesticAdvisor advisor) {
	advisor.dragging()[0] = 0;
	advisor.dragging()[1] = 0;
}

void clear_tips(DomesticAdvisor advisor) {
	for (uint32_t i = 0; i < advisor.tips_shown().count; ++i) advisor.tips_shown()[i] = 0;
}

void place_box(UiRect box, int32_t left, int32_t top, int32_t right, int32_t bottom) {
	box.left() = left;
	box.top() = top;
	box.right() = right;
	box.bottom() = bottom;
}

void refresh(rc::Cpu& c, Form self) { self.window().refresh(c); }

// The id a row holds, the list's top counted in.
int32_t row_id(const rc::Cpu& c, Form self, int32_t row) {
	const DomesticAdvisor advisor(c, self.addr);
	return advisor.city_ids()[advisor.first_city().get() + row];
}

bool in_box(UiRect box, int32_t x, int32_t y) {
	return x >= box.left() && x <= box.right() && y <= box.bottom() && y >= box.top();
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	constexpr uint32_t depth = 4;
	const Local<uint32_t> id = Frame(c).local<uint32_t>(depth);
	const int32_t found = direct_at<region_map_at>(c, depth, DomesticAdvisor(c, self.addr).regions(), x, y, id.ptr(), gaddr<uint32_t>(0u));
	return found == -1 ? -1 : s32(id.get());
}

Player screen_owner(const rc::Cpu& c) { return player(c, the_main_screen(c).screen_player().get()); }
uint32_t the_player(const rc::Cpu& c) { return screen_owner(c).addr; }

bool may_mobilize(rc::Cpu& c) {
	return static_cast<uint8_t>(civ3::direct<civ3::players::knows_tech_with_flags>(c,
		civ3::Player(c, the_player(c)), 0x20));
}

// The citizen a city's list holds at `index`, or 0.
uint32_t citizen_at(const rc::Cpu& c, uint32_t city, int32_t index) {
	const IdList list = City(c, city).citizens();
	if (!list.slots().get() || index > list.last()) return 0;
	return list.slots()[u32(index)].object_address();
}

void sound_if_on(rc::Cpu& c, uint32_t name) {
	if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_play>(c, name);
}

void stop_if_on(rc::Cpu& c) {
	if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_stop>(c,
		::civ3::source_literals::str_mousescroll.ptr().addr);
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(rc::Cpu& c, Form self, int32_t column) {
	if (DomesticAdvisor(c, self.addr).column().get() == column) {
		auto ascending = DomesticAdvisor(c, self.addr).ascending();
		ascending[column] = ascending[column] == 0;
	} else {
		DomesticAdvisor(c, self.addr).column() = column;
		civ3::direct<civ3::game::play_sound_effect>(c, 0x1a);
	}
	refresh(c, self);
}

// A slider's rate at a place on its track, by the pixels a step takes.
int32_t rate_at(int32_t x, int32_t pixels) {
	const int32_t rate = (x - 0x23b) / pixels;
	return rate < 0 ? 0 : rate > 10 ? 10 : rate;
}

// The government's or mobilization's button pressed: its picture, its name and what it does.
void press_button(rc::Cpu& c, Form self, UiRect box, uint32_t text) {
	const int32_t left = box.left(), top = box.top();
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, DomesticAdvisor(c, self.addr).button_art()[2].get()),
		civ3::Surface(c, surface_of(self)), u32(left), u32(top), civ3::Palette(c, 0));
	temp_clear(c);
	if (text) temp_append_at(c, text);
	draw_temp_at(c, surface_of(self), font(c, 0xc), left + 7, top + 8);
}

void set_city_cursor(rc::Cpu& c, Form self) {
	if ((the_game(c).preferences().get() & 0x80000) && !DomesticAdvisor(c, self.addr).cursor_set().get()) {
		civ3::direct<civ3::engine::window_set_cursor_image>(c, civ3::Window(c, self.addr),
			screen_cursor_sprites(c)[city_cursor_index].addr, cursor_hot_x(c)[city_cursor_index].get(),
			cursor_hot_y(c)[city_cursor_index].get());
		DomesticAdvisor(c, self.addr).cursor_set() = 1;
	}
}

// Over the left of a button's box, where its help is.
bool over_left_of(UiRect box, int32_t x, int32_t y) {
	const int32_t left = box.left(), top = box.top();
	return x > left - 0x5a && x < left - 0xa && y > top && y < top + 0x16;
}

// The mouse left the row it was on: its word said anew.
void say_again(rc::Cpu& c, Form self) {
	Advisor(c, self.addr).said_at() = platform::timer::milliseconds(c);
	Advisor(c, self.addr).fading() = 0;
	direct<advisor_advice>(c, civ3::the_advisor_words(c), 0);
}

void hover_refresh(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	if (advisor.city_ids()[advisor.hovered_row().get()]) direct<game::play_sound_effect>(c, 0xf);
	refresh(c, self);
	civ3::direct<civ3::ui::window_refresh>(c, civ3::Form(c, self.addr));
	advisor.sounded_row() = advisor.hovered_row();
}

// The tip's rectangle at a place, its citizen's or a column's.
UiRect tip_rect(const rc::Cpu& c, Form self, int32_t left, int32_t top) {
	const UiRect rect = DomesticAdvisor(c, self.addr).tip_box();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + 0x14;
	rect.bottom() = top + 0xa;
	return rect;
}

} // namespace

void domestic_advisor_init(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	const uint32_t a = self.addr;
	advisor.unknown_3f10() = 0;
	Advisor(c, a).said_at() = 0;
	Advisor(c, a).faded_at() = 0;
	Advisor(c, a).fade() = 0;
	Advisor(c, a).fading() = 0;
	advisor.keeps_art() = 0;
	advisor.cursor_set() = 0;
	advisor.hovered_column() = 8;
	advisor.hovered_order() = -1;
	for (uint32_t k = 0; k < advisor.labels().count; ++k) advisor.labels()[k].bytes()[0] = 0;
	advisor.first_city() = 0;
	advisor.city_count() = 0;
	for (uint32_t k = 0; k < 512; ++k) advisor.city_ids()[k] = -1;
	advisor.row_font() = default_tooltip_font(c).get();
	for (uint32_t k = 0, y = 0x131; k < rows; ++k, y += 0x2d) {
		const UiRect row = advisor.row_boxes()[k], order = advisor.order_boxes()[k];
		row.left() = 0x60;
		row.top() = y;
		row.right() = 0xf1;
		row.bottom() = y + 0x25;
		order.left() = 0x258;
		order.top() = y;
		order.right() = 0x366;
		order.bottom() = y + 0x25;
		civ3::direct<civ3::ui::region_map_add>(c, advisor.regions(), static_cast<int32_t>(k), 0,
			0x60, static_cast<int32_t>(y), 0x91, 0x25, 0);
	}
	clear_tips(DomesticAdvisor(c, self.addr));
	for (uint32_t k = 0; k < 0xf; ++k) {
		advisor.ascending()[k] = 1;
		advisor.sorted_ascending()[k] = 1;
	}
	advisor.sorted_ascending()[0] = 0;
	advisor.column() = 9;
	advisor.sorted_column() = 9;
	advisor.ascending()[0] = 0;
	advisor.ascending()[9] = 0;
	advisor.sorted_ascending()[9] = 0;
	place_box(advisor.government_box(), 0x28a, 0xb7, 0x31c, 0xd1);
	place_box(advisor.mobilize_box(), 0x28a, 0xd1, 0x352, 0xe7);
	advisor.panel_highlighted()[0] = 0;
	advisor.panel_highlighted()[1] = 0;
	advisor.hovered_panel() = 0;
	advisor.plus_art().set(0);
	advisor.minus_art().set(0);
	for (uint32_t k = 0; k < 3; ++k) advisor.button_art()[k].set(0);
	DomesticAdvisor(c, self.addr).tip_row() = -1;
	clear_dragging(advisor);
	DomesticAdvisor(c, self.addr).tip_citizen() = -1;
	// The sliders' arrows' boxes and their tracks.
	place_box(advisor.arrow_boxes()[0], 0x2df, 0x6f, 0x2eb, 0x7b);
	place_box(advisor.arrow_boxes()[1], 0x233, 0x72, 0x23f, 0x78);
	place_box(advisor.arrow_boxes()[2], 0x2df, 0x7e, 0x2eb, 0x8a);
	place_box(advisor.arrow_boxes()[3], 0x233, 0x81, 0x23f, 0x87);
	place_box(advisor.science_track(), 0x23b, 0x57, 0x2e9, 0x6e);
	place_box(advisor.luxury_track(), 0x23b, 0x86, 0x2e9, 0x9d);
	civ3::direct<civ3::ui::scroll_bar_defaults_small>(c);
	civ3::direct<civ3::ui::scroll_bar_create>(c, advisor.scroll_bar(), 0x3c0, 0x13c, 0xa, 0x17a, a, 0, 0);
	advisor.hovered_row() = -1;
	advisor.sounded_row() = -1;
	civ3::direct<civ3::ui::domestic_advisor_arrange>(c, civ3::Form(c, a));
}

int32_t domestic_advisor_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	const int32_t top = DomesticAdvisor(c, self.addr).first_city().get();
	if (key == 0x26 || key == 0x68) {
		if (top > 0) {
			DomesticAdvisor(c, self.addr).first_city() = static_cast<uint16_t>(top - 1);
			civ3::direct<civ3::ui::domestic_advisor_draw_government>(c, civ3::Form(c, self.addr));
			refresh(c, self);
		}
		return 1;
	}
	if (key == 0x28 || key == 0x62) {
		if (top + s32(rows) < DomesticAdvisor(c, self.addr).city_count().get()) {
			DomesticAdvisor(c, self.addr).first_city() = static_cast<uint16_t>(top + 1);
			civ3::direct<civ3::ui::domestic_advisor_draw_government>(c, civ3::Form(c, self.addr));
			refresh(c, self);
		}
		return 1;
	}
	return 0;
}

void domestic_advisor_paint(rc::Cpu& c, Form self) {
	civ3::direct<civ3::ui::domestic_advisor_list_cities>(c, civ3::Form(c, self.addr));
	const uint32_t own = self.surface().jgl_surface().get();
	civ3::direct<civ3::engine::form_clear>(c, civ3::Form(c, self.addr),
		own ? civ3::engine::WindowSurface(c, own).clear_colour(c) : 0xff);
	direct<domestic_advisor_draw_title>(c, self);
	direct<domestic_advisor_draw_icons>(c, self);
	if (DomesticAdvisor(c, self.addr).city_count().get() > 0) {
		direct<domestic_advisor_sort>(c, self);
		direct<domestic_advisor_draw_cities>(c, self);
		direct<domestic_advisor_draw_sliders>(c, self);
		direct<domestic_advisor_draw_income>(c, self);
	}
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self.addr));
	civ3::direct<civ3::ui::domestic_advisor_draw_government>(c, civ3::Form(c, self.addr));
}

void domestic_advisor_left_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_click>(c, civ3::Advisor(c, self.addr), x, y);
	clear_dragging(DomesticAdvisor(c, self.addr));
	if (in_box(DomesticAdvisor(c, self.addr).government_box(), x, y)) {
		const uint32_t government = screen_owner(c).government().get();
		const uint32_t name = the_scenario(c).governments()[government].name().addr;
		press_button(c, self, DomesticAdvisor(c, self.addr).government_box(), name);
		civ3::direct<civ3::main_screen::confirm_revolution>(c, civ3::the_main_screen(c).addr);
	}
	if (in_box(DomesticAdvisor(c, self.addr).mobilize_box(), x, y) && may_mobilize(c)) {
		const uint32_t mobilized = screen_owner(c).mobilized().get();
		press_button(c, self, DomesticAdvisor(c, self.addr).mobilize_box(), mobilized == 0 ? DomesticAdvisor(c, self.addr).labels()[51].addr : mobilized == 1 ? DomesticAdvisor(c, self.addr).labels()[52].addr : 0);
		civ3::direct<civ3::ui::main_screen_m_key>(c, civ3::the_main_screen(c));
	}
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1) {
		const int32_t held = row_id(c, self, id);
		if (held != -1) {
			if (const uint32_t city = city_at(c, held)) {
				self.window().close(c);
				civ3::direct<civ3::cities::zoom_to>(c, civ3::City(c, city), 0x70);
			}
		}
	} else {
		for (uint32_t row = 0; row < rows; ++row) {
			const uint32_t city = city_at(c, row_id(c, self, s32(row)));
			if (!city) continue;
			const auto index = direct<city_citizen_at>(c, City(c, city), x, y, DomesticAdvisor(c, self.addr).order_boxes()[row]);
			if (index == -1) continue;
			const uint32_t citizen = index >= 0 ? citizen_at(c, city, index) : 0;
			civ3::direct<civ3::ui::city_cycle_specialist_type>(c, civ3::City(c, city), x, y,
				civ3::Citizen(c, citizen), self.addr);
		}
	}
	if (in_box(DomesticAdvisor(c, self.addr).science_track(), x, y)) {
		const int32_t now = screen_owner(c).science_rate().get(), rate = rate_at(x, 16);
		if (now != rate) civ3::direct<civ3::ui::domestic_advisor_set_science>(c, civ3::Form(c, self.addr),
			rate - now);
		return;
	}
	if (in_box(DomesticAdvisor(c, self.addr).luxury_track(), x, y)) {
		const int32_t now = screen_owner(c).luxury_rate().get(), rate = rate_at(x, 16);
		if (now != rate) civ3::direct<civ3::ui::domestic_advisor_set_luxury>(c, civ3::Form(c, self.addr),
			rate - now);
		return;
	}
	const bool shift = (platform::input::asynchronous_key_state(c, 0x10) >> 8 & 0xff) != 0;
	direct<domestic_advisor_header_click>(c, self, x, y, shift);
}

void domestic_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	for (uint32_t row = 0; row < rows; ++row) {
		const uint32_t city = city_at(c, row_id(c, self, s32(row)));
		if (!city) break;
		const UiRect order = DomesticAdvisor(c, self.addr).order_boxes()[row];
		const auto index = direct<city_citizen_at>(c, City(c, city), x, y, order);
		if (index != -1) {
			const uint32_t citizen = index >= 0 ? citizen_at(c, city, index) : 0;
			civ3::direct<civ3::ui::city_citizen_menu>(c, civ3::City(c, city), x, y, civ3::Citizen(c, citizen),
				false);
			break;
		}
		if (x > 0x32a && x < 0x39d) {
			const int32_t top = order.top();
			if (top < y && top + 0x23 > y) {
				civ3::direct<civ3::ui::main_screen_production_menu>(c, civ3::the_main_screen(c),
					civ3::City(c, city), x, y);
				refresh(c, self);
				return;
			}
			continue;
		}
		const int32_t id = region_id_at(c, self, x, y);
		if (id == -1) continue;
		const int32_t held = row_id(c, self, id);
		if (held == -1) continue;
		const uint32_t chosen = city_at(c, held);
		if (!chosen) continue;
		// To the cultural advisor, on that city.
		direct<culture_advisor_select_city>(c, domestic_culture_advisor(c), chosen);
		Field<int32_t> current = the_advisors(c).current();
		if (current.get() == 4) continue;
		const AdvisorsForm advisors = civ3::the_advisors(c);
		if (!direct<advisors_can_close>(c, advisors)) continue;
		current = 4;
		if (!civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, advisors.addr))) continue;
		Window(c, advisors.addr).refresh(c);
		direct<advisors_refresh>(c, advisors);
	}
	direct<domestic_advisor_help_at>(c, self, x, y);
}

void domestic_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_mouse_move>(c, civ3::Advisor(c, self.addr), x, y);
	int32_t hovered = direct<domestic_advisor_column_tip>(c, self, x, y);
	if (over_left_of(DomesticAdvisor(c, self.addr).government_box(), x, y)) hovered = 9;
	else if (over_left_of(DomesticAdvisor(c, self.addr).mobilize_box(), x, y) && may_mobilize(c)) hovered = 10;
	bool over = hovered != 8;
	if (over) {
		set_city_cursor(c, self);
		if (DomesticAdvisor(c, self.addr).hovered_column().get() != hovered) {
			const uint32_t name = hovered < 8 && DomesticAdvisor(c, self.addr).city_ids()[0].get() != -1 ? ::civ3::source_literals::str_mouseoverleftright.ptr().addr : ::civ3::source_literals::str_mouseoverright.ptr().addr;
			sound_if_on(c, name);
		}
	} else {
		if (DomesticAdvisor(c, self.addr).cursor_set().get()) {
			civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), 0x7f00);
			DomesticAdvisor(c, self.addr).cursor_set() = 0;
		}
		if (civ3::direct<civ3::engine::feedback_on>(c)) {
			if (in_box(DomesticAdvisor(c, self.addr).science_track(), x, y)) hovered = 0xb;
			else if (in_box(DomesticAdvisor(c, self.addr).luxury_track(), x, y)) hovered = 0xc;
			if (hovered != 8 && DomesticAdvisor(c, self.addr).hovered_column().get() != hovered) civ3::direct<civ3::engine::feedback_play>(c,
				::civ3::source_literals::str_mouseoverleft.ptr().addr);
		}
	}
	DomesticAdvisor(c, self.addr).hovered_column() = hovered;
	// The panel of the button under the mouse.
	const auto panel = [&](int32_t which, bool first, bool second) {
		if (DomesticAdvisor(c, self.addr).hovered_panel().get() == which) return;
		if (which) sound_if_on(c, ::civ3::source_literals::str_mouseoverleft.ptr().addr);
		DomesticAdvisor(c, self.addr).panel_highlighted()[0] = first;
		DomesticAdvisor(c, self.addr).panel_highlighted()[1] = second;
		refresh(c, self);
	};
	if (in_box(DomesticAdvisor(c, self.addr).government_box(), x, y)) {
		panel(1, true, false);
		DomesticAdvisor(c, self.addr).hovered_panel() = 1;
	} else if (in_box(DomesticAdvisor(c, self.addr).mobilize_box(), x, y) && may_mobilize(c)) {
		panel(2, false, true);
		DomesticAdvisor(c, self.addr).hovered_panel() = 2;
	} else {
		panel(0, false, false);
		DomesticAdvisor(c, self.addr).hovered_panel() = 0;
	}
	// The citizen under the mouse, and its tip.
	for (uint32_t row = 0; !over && row < rows; ++row) {
		const UiRect order = DomesticAdvisor(c, self.addr).order_boxes()[row];
		if (DomesticAdvisor(c, self.addr).tip_row() != s32(row) &&
		    (x < order.left() || x > order.right() || y > order.bottom() || y < order.top()))
			continue;
		const uint32_t city = city_at(c, row_id(c, self, s32(row)));
		if (!city) continue;
		const auto index = direct<city_citizen_at>(c, City(c, city), x, y, order);
		if (index < 0) continue;
		const int32_t before = DomesticAdvisor(c, self.addr).tip_citizen().get();
		over = true;
		DomesticAdvisor(c, self.addr).tip_row() = s32(row);
		if (index == before) continue;
		const UiRect rect = tip_rect(c, self, x - 0x23, y);
		civ3::direct<civ3::engine::window_invalidate>(c, civ3::Window(c, self.addr), rect);
		const uint32_t citizen = citizen_at(c, city, index);
		civ3::direct<civ3::citizens::set_tip>(c, civ3::Citizen(c, citizen));
		civ3::direct<civ3::engine::window_show_tip>(c, civ3::Window(c, self.addr), citizen + 0x22,
			rect);
		DomesticAdvisor(c, self.addr).tip_citizen() = index;
		if (civ3::direct<civ3::engine::feedback_on>(c) && static_cast<uint8_t>(civ3::direct<civ3::cities::can_draft>(c,
			civ3::City(c, city), civ3::Citizen(c, citizen_at(c, city, index)))))
			civ3::direct<civ3::engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverright.ptr().addr);
	}
	// A slider dragged.
	const auto drag = [&]<auto Set>(Field<uint8_t> flag, UiRect track, Field<int32_t> current_rate) {
		if (!flag.get()) return;
		if (in_box(track, x, y)) {
			const int32_t now = current_rate.get(), rate = rate_at(x, 17);
			if (now != rate) direct<Set>(c, self, rate - now);
		} else {
			flag = 0;
			stop_if_on(c);
		}
	};
	const DomesticAdvisor advisor(c, self.addr);
	drag.operator()<domestic_advisor_set_science>(advisor.dragging()[0], advisor.science_track(), screen_owner(c).science_rate());
	drag.operator()<domestic_advisor_set_luxury>(advisor.dragging()[1], advisor.luxury_track(), screen_owner(c).luxury_rate());
	if (!over) {
		DomesticAdvisor(c, self.addr).tip_row() = -1;
		DomesticAdvisor(c, self.addr).tip_citizen() = -1;
		clear_tips(DomesticAdvisor(c, self.addr));
	}
	// The row under the mouse: the advisor speaks again for a new one.
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1) {
		const int32_t row = DomesticAdvisor(c, self.addr).first_city().get() + id;
		if (row < DomesticAdvisor(c, self.addr).city_count().get()) {
			DomesticAdvisor(c, self.addr).hovered_row() = row;
			if (DomesticAdvisor(c, self.addr).sounded_row().get() != row) {
				say_again(c, self);
				sound_if_on(c, ::civ3::source_literals::str_mouseoverleftright.ptr().addr);
				hover_refresh(c, self);
			}
		} else {
			DomesticAdvisor(c, self.addr).hovered_row() = -1;
			if (DomesticAdvisor(c, self.addr).sounded_row().get() != -1) {
				say_again(c, self);
				hover_refresh(c, self);
			}
		}
	} else {
		DomesticAdvisor(c, self.addr).hovered_row() = -1;
		if (DomesticAdvisor(c, self.addr).sounded_row().get() != -1) {
			DomesticAdvisor(c, self.addr).sounded_row() = -1;
			refresh(c, self);
		}
	}
	// The sound of the production's column.
	if (civ3::direct<civ3::engine::feedback_on>(c)) {
		uint32_t found = rows;
		if (x > 0x32a && x < 0x39d) {
			for (uint32_t row = 0; row < rows; ++row) {
				if (!city_at(c, row_id(c, self, s32(row)))) continue;
				const int32_t top = DomesticAdvisor(c, self.addr).order_boxes()[row].top().get();
				if (top < y && top + 0x23 > y) {
					found = row;
					break;
				}
			}
		}
		if (found == rows) {
			DomesticAdvisor(c, self.addr).hovered_order() = -1;
		} else if (DomesticAdvisor(c, self.addr).hovered_order().get() != static_cast<int32_t>(found)) {
			sound_if_on(c, ::civ3::source_literals::str_mouseoverright.ptr().addr);
			DomesticAdvisor(c, self.addr).hovered_order() = found;
		}
	}
	const bool tab = static_cast<uint8_t>(civ3::direct<civ3::ui::advisors_hover_tabs>(c,
		civ3::the_advisors(c), x, y));
	if (!tab && !over) civ3::direct<civ3::engine::tooltip_hide>(c);
}

void domestic_advisor_draw_icons(rc::Cpu& c, Form self) {
	struct Icon {
		uint32_t sprite;
		uint32_t x, y;
	};
	const auto icons_art = domestic_icons(c);
	const std::array<Icon, 11> icons = {{{icons_art[6].addr, 0xea, 0xf5},
	                                     {icons_art[5].addr, 0xf1, 0xfa},
	                                     {icons_art[4].addr, 0x114, 0xf5},
	                                     {icons_art[3].addr, 0x11b, 0xfa},
	                                     {icons_art[2].addr, 0x145, 0xf5},
	                                     {icons_art[1].addr, 0x14c, 0xfa},
	                                     {icons_art[11].addr, 0x1b3, 0xf5},
	                                     {happy_icon(c).addr, 0x1bf, 0xf5},
	                                     {icons_art[0].addr, 0x1e5, 0xf5},
	                                     {icons_art[23].addr, 0x210, 0xf6},
	                                     {art_assets::domestic_gold_icon(c).addr, 0x18f, 0xf5}}};
	for (const Icon& icon : icons) civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, icon.sprite),
		civ3::Surface(c, surface_of(self)), icon.x, icon.y, civ3::Palette(c, 0));
}

int32_t domestic_advisor_column_tip(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (y <= 0xfa || y >= 0x122) {
		clear_tips(DomesticAdvisor(c, self.addr));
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
		Field<uint8_t> flag = DomesticAdvisor(c, self.addr).tips_shown()[column.index];
		if (flag.get()) return column.index;
		clear_tips(DomesticAdvisor(c, self.addr));
		flag = 1;
		const UiRect rect = tip_rect(c, self, x - column.back, y);
		civ3::direct<civ3::engine::window_invalidate>(c, civ3::Window(c, self.addr), rect);
		civ3::direct<civ3::engine::window_show_tip>(c, civ3::Window(c, self.addr), DomesticAdvisor(c, self.addr).labels()[column.text].addr,
			rect);
		return column.index;
	}
	return 8;
}

void domestic_advisor_press(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (in_box(DomesticAdvisor(c, self.addr).science_box(), x, y)) {
		DomesticAdvisor(c, self.addr).dragging()[0] = 1;
		sound_if_on(c, ::civ3::source_literals::str_mousescroll.ptr().addr);
	}
	if (in_box(DomesticAdvisor(c, self.addr).luxury_box(), x, y)) {
		DomesticAdvisor(c, self.addr).dragging()[1] = 1;
		sound_if_on(c, ::civ3::source_literals::str_mousescroll.ptr().addr);
	}
}

void domestic_advisor_release_drag(rc::Cpu& c, Form self, int32_t, int32_t) {
	clear_dragging(DomesticAdvisor(c, self.addr));
	stop_if_on(c);
}

void domestic_advisor_scrolled(rc::Cpu& c, Form self, int32_t, int32_t position) {
	DomesticAdvisor(c, self.addr).first_city() = static_cast<uint16_t>(position);
	refresh(c, self);
}

void domestic_advisor_help_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const auto open = [&](uint32_t page) {
		civ3::direct<civ3::engine::tooltip_hide>(c);
		civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c), page, 1);
	};
	if (y > 0xf5 && y < 0x122) {
		if (x > 0xea && x < 0x117) open(::civ3::source_literals::str_gcon_food.ptr().addr);
		if (x > 0x114 && x < 0x141) open(::civ3::source_literals::str_gcon_shields.ptr().addr);
		if (x > 0x145 && x < 0x172) open(::civ3::source_literals::str_gcon_commerce.ptr().addr);
		if (x > 0x18f && x < 0x1b5) open(::civ3::source_literals::str_gcon_maintenance.ptr().addr);
		if (x > 0x1b9 && x < 0x1df) open(::civ3::source_literals::str_gcon_happy_faces.ptr().addr);
		if (x > 0x1e5 && x < 0x20b) open(::civ3::source_literals::str_gcon_research.ptr().addr);
		if (x > 0x210 && x < 0x236) open(::civ3::source_literals::str_gcon_treasury.ptr().addr);
		return;
	}
	if (over_left_of(DomesticAdvisor(c, self.addr).government_box(), x, y)) return open(::source_literals::str_gcon_governments.ptr().addr);
	if (over_left_of(DomesticAdvisor(c, self.addr).mobilize_box(), x, y)) open(::source_literals::str_gcon_mobilization.ptr().addr);
}

void domestic_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf5 || y >= 0x122) return;
	const auto in = [&](int32_t lo, int32_t hi) { return x > lo && x < hi; };
	if (in(0x60, 0xf1)) return choose_column(c, self, shift ? 0 : 9);
	if (in(0xea, 0x117)) return choose_column(c, self, shift ? 0xb : 1);
	if (in(0x114, 0x141)) return choose_column(c, self, shift ? 0xc : 2);
	if (in(0x145, 0x172)) return choose_column(c, self, shift ? 0xd : 3);
	if (in(0x18f, 0x1b5)) return choose_column(c, self, 4);
	if (in(0x1b9, 0x1df)) return choose_column(c, self, shift ? 0xe : 5);
	if (in(0x1e5, 0x20b)) return choose_column(c, self, 6);
	if (in(0x210, 0x236)) return choose_column(c, self, 7);
	if (in(0x290, 0x335)) return choose_column(c, self, 8);
	if (in(0x352, 0x3ca)) return choose_column(c, self, 0xa);
	refresh(c, self);
}

bool domestic_advisor_release(rc::Cpu& c, Form self) {
	if (!DomesticAdvisor(c, self.addr).keeps_art().get()) {
		const DomesticAdvisor advisor(c, self.addr);
		const auto release = [&](Ptr<Sprite> field, uint32_t count) {
			const uint32_t art = field.get();
			if (!art) return;
			Sprite(c, art).delete_vector(c, count);
			field.set(0);
		};
		for (uint32_t k = 0; k < 3; ++k) {
			release(advisor.plus_art(), 3);
			release(advisor.minus_art(), 3);
			release(advisor.button_art()[k], 1);
		}
	}
	return true;
}

void domestic_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t, int32_t) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	if (delta > 0) {
		if (DomesticAdvisor(c, self.addr).scroll_bar().position().get() > 0) {
			DomesticAdvisor(c, self.addr).first_city() = static_cast<uint16_t>(static_cast<uint16_t>(DomesticAdvisor(c, self.addr).first_city().get()) - 1);
			refresh(c, self);
		}
	} else if (delta < 0 && DomesticAdvisor(c, self.addr).scroll_bar().position().get() < DomesticAdvisor(c, self.addr).city_count().get() - s32(rows)) {
		DomesticAdvisor(c, self.addr).first_city() = static_cast<uint16_t>(static_cast<uint16_t>(DomesticAdvisor(c, self.addr).first_city().get()) + 1);
		refresh(c, self);
	}
}

void domestic_advisor_command(rc::Cpu& c, Form self, int32_t id) {
	switch (id) {
	case 0:
	case 1:
		if (DomesticAdvisor(c, self.addr).city_count().get() > 0) civ3::direct<civ3::ui::domestic_advisor_set_science>(c,
			civ3::Form(c, self.addr), static_cast<int32_t>(id == 0 ? 1u : ~0u));
		break;
	case 2:
	case 3:
		if (DomesticAdvisor(c, self.addr).city_count().get() > 0) civ3::direct<civ3::ui::domestic_advisor_set_luxury>(c,
			civ3::Form(c, self.addr), static_cast<int32_t>(id == 2 ? 1u : ~0u));
		break;
	case 4:
		Window(c, self.window().parent()).invoke_button(c, 0);
		break;
	default:
		break;
	}
}

// The city a word of the domestic advisor's is on: the row under the
// mouse, else one that rand picks; its city by id, or none.
namespace {
City advice_city(rc::Cpu& c, Form self) {
	const uint16_t count = static_cast<uint16_t>(DomesticAdvisor(c, self.addr).city_count().get());
	uint32_t row = u32(DomesticAdvisor(c, self.addr).hovered_row().get());
	if (row == 0xffffffffu) {
		row = count ? static_cast<uint32_t>(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % static_cast<int32_t>(count)) : 0;
		row &= 0xffff;
	}
	const int16_t id = DomesticAdvisor(c, self.addr).city_ids()[row].get();
	return find_city(the_city_list(c), id);
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { civ3::direct<civ3::engine::text_param_string>(c, index,
	text, -1, -1); }
// The screen player's leader's title, as the script's ruler is named.
uint32_t ruler_title(rc::Cpu& c) {
	const Player me = player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
	const int32_t gov = me.government();
	const int32_t gender = direct<players::leader_gender>(c, me);
	return direct<biq::government::leader_title>(c, leader_titles(c).addr, gov, gender).addr;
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
bool domestic_advisor_city_advice(rc::Cpu& c, Form self) {
	if (!static_cast<uint16_t>(DomesticAdvisor(c, self.addr).city_count().get())) return false;
	const City city = advice_city(c, self);
	const DomesticAdvisor advisor(c, self.addr);
	const Array<Text<0x104>, 55> labels = advisor.labels();
	param_text(c, 0, city.name().addr);
	Field<int32_t> value = civ3::the_advisors(c).mood();
	const int32_t surplus = city.yields()[City::food_surplus];
	if (surplus > 1) {
		param_text(c, 1, labels[42].addr);
		param_text(c, 3, labels[41].addr);
		value = 0;
	}
	if (city.yields()[City::food_surplus] > 0) {
		param_text(c, 1, labels[43].addr);
		param_text(c, 3, labels[20].addr);
	} else {
		param_text(c, 1, labels[44].addr);
		param_text(c, 3, labels[20].addr);
	}
	value = 2;
	param_text(c, 2, ruler_title(c));
	param_text(c, 4, ::civ3::source_literals::str_none.ptr().addr);
	// The city's size level: 0 or 1 within the second's most, else 2.
	const int32_t size = city.population().size();
	const Array<Field<int32_t>, 3> most = aerial::city_level_max_sizes(c);
	int32_t level = 2;
	if (size <= most[1]) level = size > most[0] ? 1 : 0;
	const int32_t food = city.food();
	const int32_t factor = direct<players::food_cost_factor>(c, player(c, city.owner()), false);
	if (food >= factor * (level + 1) * 2) {
		const int32_t needed = direct<cities::requires_improvement_to_grow>(c, city);
		if (needed != -1) {
			const auto buildings = civ3::the_scenario(c).buildings();
			param_text(c, 4, labels[buildings[static_cast<uint32_t>(needed)].flags() & biq::Building::allows_city_level_2 ? 53 : 54].addr);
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
bool domestic_advisor_happiness_advice(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	const Array<Text<0x104>, 55> labels = advisor.labels();
	const int16_t count = static_cast<int16_t>(static_cast<uint16_t>(advisor.city_count().get()));
	if (!count) return false;
	if (count != player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())).city_count()) {
		civ3::direct<civ3::ui::domestic_advisor_list_cities>(c, self);
		direct<domestic_advisor_sort>(c, self);
	}
	param_text(c, 0, ruler_title(c));
	const City city = advice_city(c, self);
	if (!city) return true;
	param_text(c, 1, city.name().addr);
	const auto mood = [&](int32_t m) { return direct<cities::citizens_in_mood>(c, city, m); };
	Field<int32_t> value = civ3::the_advisors(c).mood();
	uint32_t line;
	const int32_t unhappy = mood(2);
	if (mood(0) > unhappy) {
		line = 46;
	} else {
		const int32_t unhappy_again = mood(2);
		if (mood(0) < unhappy_again) {
			param_text(c, 2, labels[47].addr);
			value = 2;
			return true;
		}
		line = 48;
	}
	param_text(c, 2, labels[line].addr);
	value = 0;
	return true;
}

uint8_t domestic_advisor_keeps_art(rc::Cpu& c, Form self) { return DomesticAdvisor(c, self.addr).keeps_art().get(); }

// The advisors' base, two fonts (0x3eb8 and 0x3ed8), its regions' table
// (0x4020), a sprite (0x4570), its scroll bar (0x45a8) and five buttons,
// and its vtables.
Form domestic_advisor_construct(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	construct_advisor_base(c, self.addr);
	for (uint32_t i = 0; i < advisor.fonts().count; ++i)
		direct<engine::font_construct>(c, advisor.fonts()[i]);
	construct_table(c, advisor.regions().addr);
	construct_sprite(c, advisor.panel_sprite().addr);
	construct_scroll_bar(c, advisor.scroll_bar().addr);
	for (uint32_t i = 0; i < advisor.arrows().count; ++i)
		construct_button(c, advisor.arrows()[i].addr);
	construct_button(c, advisor.close_button().addr);
	set_form_vtables(self, CIV3_VTABLE(domestic_advisor_vtable), CIV3_VTABLE(domestic_advisor_part_vtable));
	return self;
}
void domestic_advisor_destruct(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	set_form_vtables(self, CIV3_VTABLE(domestic_advisor_vtable), CIV3_VTABLE(domestic_advisor_part_vtable));
	destruct_button_inline(c, advisor.close_button().addr);
	for (size_t i = advisor.arrows().count; i-- > 0;)
		destruct_button_inline(c, advisor.arrows()[i].addr);
	destruct_scroll_bar(c, advisor.scroll_bar().addr);
	destruct_sprite(c, advisor.panel_sprite().addr);
	destruct_table(c, advisor.regions().addr);
	destruct_font(c, advisor.fonts()[1].addr);
	destruct_font(c, advisor.fonts()[0].addr);
	destruct_advisor_base(c, self.addr);
}

uint32_t domestic_advisor_delete(rc::Cpu& c, Form self, int32_t flags) {
	direct<domestic_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t domestic_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<domestic_advisor_delete>(c, Form::from_surface(Surface(c, surface)), flags);
}

void domestic_advisor_draw_title(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	set_font(c, surface, font(c, 0x18));
	style_black(c, surface);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[23].addr);
	civ3::direct<civ3::engine::text_spread>(c, civ3::temp_str(c).addr, 0x104, 0x20, 2);
	const Surface back = advisor_background(c);
	const uint32_t width = back.jgl_surface().get() ? engine::WindowSurface(c, back.jgl_surface().get()).width(c) : 0;
	civ3::direct<civ3::engine::surface_copy_same_area>(c, back, civ3::Surface(c, surface), 0,
		0x15, width, 0x1a);
	// Its rectangle, which the text's drawing gets a pointer to; the call goes below it.
	constexpr uint32_t depth = 0x10;
	const Clip rect = Frame(c).local<Clip>(depth);
	rect.left() = 0xf7;
	rect.top() = 0x15;
	rect.right() = 0x309;
	rect.bottom() = 0x2f;
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface),
		civ3::temp_str(c).addr, rect, static_cast<int32_t>(temp_length(c)));
}

void domestic_advisor_draw_sliders(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const DomesticAdvisor advisor(c, self.addr);
	const Player owner = screen_owner(c);
	const auto icons = domestic_icons(c);
	const Sprite science_icon = icons[0];
	const Sprite luxury_icon = icons[11];
	const auto box = [&](UiRect rect, int32_t rate, Sprite icon, int32_t top, int32_t bottom) {
		const int32_t x = rate * 16 + 0x23b;
		place_box(rect, x, top, x + icon.width(), icon.height() + bottom);
	};
	box(advisor.science_box(), owner.science_rate(), science_icon, 0x57, 0x57);
	box(advisor.luxury_box(), owner.luxury_rate(), luxury_icon, 0x83, 0x86);
	temp_clear(c);
	const uint32_t f = font(c, 0xa);
	const auto percent = [&](int32_t rate, uint32_t y) {
		temp_append_int(c, rate * 10);
		temp_append(c, "%");
		direct<engine::surface_draw_text_area_with_font>(c, Surface(c, surface),
			DrawingFont(c, f), temp_str(c).addr, 0x2fa, y, 0x19, 0xa,
			static_cast<int32_t>(temp_length(c)));
	};
	percent(owner.science_rate(), 0x5f);
	temp_clear(c);
	percent(owner.luxury_rate(), 0x8c);
	temp_clear(c);
	direct<engine::sprite_draw>(c, science_icon, self.surface(), u32(advisor.science_box().left()),
		u32(advisor.science_box().top()) - 6, Palette(c, 0));
	direct<engine::sprite_draw>(c, luxury_icon, self.surface(), u32(advisor.luxury_box().left()),
		u32(advisor.luxury_box().top()), Palette(c, 0));
}

void domestic_advisor_draw_cities(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	// The line's text (a local of the original's that draws get pointers to) and what the city builds, which
	// the turns' function gets a pointer to, where the original's frame has them; those calls go below them.
	constexpr uint32_t depth = 0x110;
	const Frame frame(c);
	const auto line = frame.local<char[0x104]>(0x108);
	const CityOrder order = frame.local<CityOrder>(0x110);
	const auto put_line = [&](const std::string& s) { Bytes(c, line.addr).copy(s.c_str(), s.size() + 1); };
	const auto line_at = [&](const std::string& s, uint32_t f, int32_t x, int32_t y) {
		put_line(s);
		civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, f), line.addr, u32(x), u32(y), static_cast<int32_t>(s.size()));
	};
	const auto line_right = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		civ3::direct_at<civ3::engine::surface_draw_text_right_width_with_font>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, DomesticAdvisor(c, self.addr).row_font().get()), line.addr, u32(x - 0x14), u32(y), 0x14,
			static_cast<int32_t>(s.size()));
	};
	const auto line_centered = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		civ3::direct_at<civ3::engine::surface_draw_text_centered_at_with_font>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, DomesticAdvisor(c, self.addr).row_font().get()), line.addr, u32(x), u32(y), static_cast<int32_t>(s.size()));
	};
	const DomesticAdvisor advisor(c, self.addr);
	const auto label = [&](uint32_t index) { return std::string(Bytes(c, advisor.labels()[index].addr).str()); };
	const auto number = [](int32_t v) { return std::to_string(v); };
	uint32_t f = font(c, 0xc);
	int32_t k = DomesticAdvisor(c, self.addr).first_city().get();
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[19].addr);
	draw_temp_at(c, surface, f, 0x74, 0x102);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[18].addr);
	draw_temp_at(c, surface, f, 0x2b8, 0x102);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[15].addr);
	draw_temp_at(c, surface, f, 0x37a, 0x102);
	uint32_t row = 0;
	for (;;) {
		const int32_t id = DomesticAdvisor(c, self.addr).city_ids()[k].get();
		if (id == -1 || row >= rows) break;
		// A row of a city that isn't the player's holds the loop here, as the original's: the list's function makes none.
		const City city = find_city(the_city_list(c), id);
		if (!city.addr || city.owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) continue;
		const UiRect row_box = DomesticAdvisor(c, self.addr).row_boxes()[row];
		const int32_t left = row_box.left().get(), y = row_box.top().get() + 0xf;
		temp_clear(c);
		temp_append_at(c, city.name().addr);
		if (temp_length(c) > 0xa) {
			civ3::temp_str(c).bytes()[0xa] = 0;
			temp_append(c, "...");
		}
		// The city's name: the row under the mouse's colour, else in disorder's, and bold by its flag.
		if (DomesticAdvisor(c, self.addr).hovered_row().get() == k) {
			style(c, surface, 0x80005960);
		} else {
			f = font_get_at(c, 0, 0xc, city.governor().get() & 1 ? 2 : 0, 0).addr;
			if (city.status().get() & 1) style(c, surface, 0x80007464);
			else style_black(c, surface);
		}
		draw_temp_at(c, surface, f, left + 0xf, y);
		temp_clear(c);
		f = font(c, 0xc);
		style_black(c, surface);
		int32_t x = left + 0x9f;
		const std::string divider = label(20);
		line_at(divider, f, x, y);
		style(c, surface, 0x80007464);
		line_right(number(city.yields()[City::food_eaten].get()), x, y);
		style(c, surface, 0x80003924);
		line_at(number(city.yields()[City::food_surplus].get()), DomesticAdvisor(c, self.addr).row_font().get(), x + 4, y);
		x += 0x2a;
		style_black(c, surface);
		line_at(divider, f, x, y);
		style(c, surface, 0x80007464);
		line_right(number(city.yields()[City::shield_waste].get()), x, y);
		style(c, surface, 0x800014d2);
		line_at(number(city.yields()[City::shields_net].get()), DomesticAdvisor(c, self.addr).row_font().get(), x + 4, y);
		x += 0x2a;
		style_black(c, surface);
		line_at(divider, f, x, y);
		style(c, surface, 0x80007464);
		line_right(number(city.yields()[City::corruption].get()), x, y);
		style_black(c, surface);
		line_at(number(city.yields()[City::commerce_net].get()), DomesticAdvisor(c, self.addr).row_font().get(), x + 4, y);
		x += 0x42;
		// Its upkeep, under a government that charges one.
		style(c, surface, 0x80007464);
		const int32_t government = player(c, city.owner()).government();
		const bool charged = the_scenario(c).governments()[government].requires_maintenance() != 0;
		line_centered(number(charged ? city.upkeep().get() : 0), x, y);
		x += 0x32;
		style_black(c, surface);
		line_at(divider, f, x, y);
		const int32_t content = s32(static_cast<uint32_t>(civ3::direct<civ3::cities::citizens_in_mood>(c, city, 0)));
		style(c, surface, 0x80002239);
		line_right(number(content), x, y);
		line_at(number(s32(static_cast<uint32_t>(civ3::direct<civ3::cities::citizens_in_mood>(c, city, 1)))), DomesticAdvisor(c, self.addr).row_font().get(), x + 4, y);
		x += 0x2a;
		style(c, surface, 0x80004891);
		line_centered(number(s32(static_cast<uint32_t>(civ3::direct<civ3::cities::net_commerce>(c, city, 1, true)))), x, y);
		x += 0x2c;
		style(c, surface, 0x800041e0);
		line_centered(number(s32(static_cast<uint32_t>(civ3::direct<civ3::cities::net_commerce>(c, city, 2, false)))), x, y);
		direct<city_draw_citizens>(c, city, surface, DomesticAdvisor(c, self.addr).order_boxes()[row], uint8_t{1});
		x += 5 + 0x13b;
		direct<city_draw_order_icon>(c, city.addr, surface, x, row_box.top().get());
		// What it builds, and in how many turns.
		const int32_t which = city.order().id(), kind = city.order().type();
		x += 0x22;
		temp_clear(c);
		if (kind == City::improvement) temp_append_at(c, the_scenario(c).buildings()[which].name().addr);
		else if (kind == City::unit) temp_append_at(c, the_scenario(c).unit_types()[which].name().addr);
		const uint32_t build_font = font_get_at(c, 0, 0xa, city.governor().get() & 0x10 ? 2 : 0, 0).addr;
		style(c, surface, 0x800014d2);
		set_font(c, surface, font(c, 0xa));
		const int32_t room = 0x3b6 - x;
		fit_cutting(c, 0, civ3::temp_str(c).addr, surface, room);
		const int32_t top = y - 4;
		draw_temp_at(c, surface, build_font, x, top);
		order.id() = which;
		order.type() = kind;
		const auto turns = [&] { return s32(static_cast<uint32_t>(civ3::direct_at<civ3::cities::order_turns>(c, depth,
			city, gaddr<CityOrder>(order.addr), true))); };
		temp_clear(c);
		std::string text = label(21) + number(turns());
		temp_append(c, " ");
		text += label(turns() > 1 ? 16 : 17);
		text += label(22);
		put_line(text);
		fit_cutting(c, depth, line.addr, surface, room);
		civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, build_font), line.addr, u32(x), u32(top + 0xa), Bytes(c, line.addr).str().size());
		f = DomesticAdvisor(c, self.addr).row_font().get();
		++row;
		++k;
	}
}

void domestic_advisor_draw_income(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const uint32_t player = the_player(c);
	const auto gold_line = [&](uint32_t label, uint32_t f, int32_t y, int32_t value) {
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[label].addr);
		temp_append(c, " ");
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[25].addr);
		temp_append_int(c, value);
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, civ3::Surface(c, surface),
			civ3::DrawingFont(c, f), civ3::temp_str(c).addr, 0xce, u32(y), static_cast<int32_t>(temp_length(c)));
		temp_clear(c);
	};
	const auto height = [&](uint32_t f) { return DrawingFont(c, f).baseline_height().get(); };
	// What comes in: from cities, taxmen, other civilizations and interest.
	uint32_t f = font(c, 0xc);
	style_black(c, surface);
	temp_clear(c);
	gold_line(1, f, 0x64, s32(static_cast<uint32_t>(civ3::direct<civ3::players::gnp>(c, civ3::Player(c, player)))));
	int32_t y = height(f) * 2 + 0x62;
	gold_line(3, f, y, s32(static_cast<uint32_t>(civ3::direct<civ3::players::cities_gold>(c, civ3::Player(c, player)))));
	y += height(f) * 2 - 2;
	gold_line(2, f, y, direct<game::player_tribute_income>(c, player));
	const int32_t line_step = height(f) * 2 - 2;
	gold_line(4, f, y + line_step, direct<game::player_small_wonder_income>(c, player));
	const uint32_t title = font(c, 0xe);
	style(c, surface, 0x80000de5);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[0].addr);
	temp_append(c, " ");
	temp_append_int(c, s32(static_cast<uint32_t>(civ3::direct<civ3::players::total_income>(c, civ3::Player(c, player)))));
	draw_temp_at(c, surface, title, 0xfa, 0x6a);
	// What goes out.
	f = font(c, 0xc);
	style_black(c, surface);
	const auto cost_line = [&](int32_t at_y, int32_t value, uint32_t label) {
		temp_clear(c);
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[26].addr);
		temp_append_int(c, value);
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[label].addr);
		draw_temp_at(c, surface, f, 0x181, at_y);
	};
	cost_line(0x5b, s32(static_cast<uint32_t>(civ3::direct<civ3::players::cities_science>(c, civ3::Player(c, player)))), 24);
	y = height(f) * 2 + 0x59;
	f = font(c, 0xc);
	style_black(c, surface);
	cost_line(y, direct<game::player_cities_luxury_upkeep>(c, player), 29);
	y += height(f) * 2 - 2;
	cost_line(y, s32(static_cast<uint32_t>(civ3::direct<civ3::players::cities_corruption>(c, civ3::Player(c, player)))), 6);
	y += height(f) * 2 - 2;
	const uint32_t government = screen_owner(c).government().get();
	cost_line(y, s32(static_cast<uint32_t>(civ3::direct<civ3::players::improvements_maintenance>(c, civ3::Player(c, player),
		static_cast<int32_t>(government)))), 7);
	y += height(f) * 2 - 2;
	cost_line(y, s32(static_cast<uint32_t>(civ3::direct<civ3::players::units_maintenance>(c, civ3::Player(c, player),
		static_cast<int32_t>(screen_owner(c).government().get())))), 8);
	const int32_t last_step = height(f) * 2 - 2;
	temp_clear(c);
	cost_line(y + last_step, s32(static_cast<uint32_t>(civ3::direct<civ3::players::gold_paid>(c, civ3::Player(c, player)))), 9);
	style(c, surface, 0x80007464);
	const uint32_t expenses = font(c, 0xe);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[5].addr);
	temp_append(c, " ");
	temp_append_int(c, direct<game::player_total_costs>(c, player));
	draw_temp_at(c, surface, expenses, 0xfa, 0x9b);
	// The balance: its word by its sign, its gain or loss, the treasury.
	font(c, 0xc);
	const uint32_t big = font(c, 0xe);
	temp_clear(c);
	const auto income = s32(static_cast<uint32_t>(civ3::direct<civ3::players::compute_income>(c, civ3::Player(c, player))));
	uint32_t word;
	if (income < 0) {
		style(c, surface, 0x80007464);
		word = 13;
	} else if (income == 0) {
		style_black(c, surface);
		word = 12;
	} else {
		style(c, surface, 0x80000de5);
		word = 11;
	}
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[word].addr);
	draw_temp_at(c, surface, big, 0x187, 0xc6);
	style(c, surface, 0x800035b4);
	temp_clear(c);
	const uint32_t net = font(c, 0xe);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[38].addr);
	temp_append(c, " ");
	if (income >= 0) {
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[39].addr);
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[25].addr);
	} else {
		temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[40].addr);
	}
	temp_append_int(c, income);
	draw_temp_at(c, surface, net, 0xfa, 0xc6);
	temp_clear(c);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[27].addr);
	temp_append(c, " ");
	temp_append_int(c, s32(u32(screen_owner(c).gold_rest()) + u32(screen_owner(c).gold_key())));
	temp_append(c, " ");
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[28].addr);
	draw_temp_centered(c, surface, net, 0x4b, 0xc6, 0xa3);
	// What the player researches, and in how many turns.
	style(c, surface, 0x80004891);
	temp_clear(c);
	const uint32_t science = font(c, 0xc);
	const int32_t research = screen_owner(c).research().get();
	if (research == -1) return;
	civ3::direct<civ3::players::research_name>(c, civ3::Player(c, player), civ3::temp_str(c).addr);
	temp_append(c, " ");
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[21].addr);
	civ3::direct<civ3::players::research_turns_text>(c, civ3::Player(c, player), civ3::temp_str(c).addr, research, true);
	temp_append_at(c, DomesticAdvisor(c, self.addr).labels()[22].addr);
	set_font(c, surface, science);
	fit_by_surface(c, surface, 0xda);
	draw_temp_at(c, surface, science, 0x236, 0xa9);
}

void domestic_advisor_sort(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	if (advisor.city_count().get() < 2) return;
	const int32_t sorted = advisor.column().get();
	advisor.sorted_column() = sorted;
	advisor.sorted_ascending()[sorted] = advisor.ascending()[sorted];
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at the
	// first row where none does at all (docs/re/departures.md, "The advisors' sorts past their bounds").
	int32_t chosen = 0;
	for (int32_t out = 0; out < advisor.city_count().get(); ++out) {
		const auto ascending = [&] { return advisor.ascending()[advisor.column().get()].get() == 1; };
		int32_t bound = ascending() ? -9999 : 9999;
		int32_t best = -1, order_kind = 0, order_id = 0;
		for (int32_t k = 0; k < advisor.city_count().get(); ++k) {
			const int32_t id = advisor.city_ids()[k].get();
			if (id == -1) continue;
			const uint32_t city = city_at(c, id);
			if (!city) continue;
			const City candidate(c, city);
			const int32_t column = advisor.column().get();
			const bool up = ascending();
			const auto take = [&] {
				best = candidate.id();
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
					const Date a = candidate.founded(), b = City(c, city_at(c, best)).founded();
					const bool later = up ? static_cast<uint8_t>(civ3::direct<civ3::ui::date_before>(c, a, b)) != 0 : culture_date_after(c, a, b);
					if (!later) take();
				}
				break;
			case 1: by_field(candidate.yields()[3]); break;
			case 2: by_field(candidate.yields()[4]); break;
			case 3: by_field(candidate.yields()[5]); break;
			case 4: by_field(candidate.upkeep()); break;
			case 5: by_call([&] { return direct<cities::citizens_in_mood>(c, candidate, 0); }); break;
			case 6: by_call([&] { return direct<cities::net_commerce>(c, candidate, 1, 1); }); break;
			case 7: by_call([&] { return direct<cities::net_commerce>(c, candidate, 2, 0); }); break;
			case 8: by_field(candidate.population().size()); break;
			case 9:
				if (best == -1) {
					take();
				} else {
					const int32_t compared = crt::compare_ignoring_case(c, candidate.name().addr, City(c, city_at(c, best)).name().addr);
					if (up ? compared >= 0 : compared <= 0) take();
				}
				break;
			case 0xa: {
				// By what it builds: kind, then which of it.
				const CityOrder production = candidate.order();
				const int32_t kind = production.type(), which = production.id();
				const bool better = up ? kind > order_kind || (kind == order_kind && which >= order_id)
				                       : kind < order_kind || (kind == order_kind && which <= order_id);
				if (order_kind == 0 || better) {
					take();
					order_id = which;
					order_kind = kind;
				}
				break;
			}
			case 0xb: by_field(candidate.yields()[0]); break;
			case 0xc: by_field(candidate.yields()[1]); break;
			case 0xd: by_field(candidate.yields()[2]); break;
			case 0xe: by_call([&] { return direct<cities::citizens_in_mood>(c, candidate, 1); }); break;
			default: break;
			}
		}
		advisor.city_ids()[chosen] = -1;
		order[static_cast<size_t>(out)] = static_cast<int16_t>(best);
	}
	for (int32_t k = 0; k < advisor.city_count().get(); ++k)
		advisor.city_ids()[k] = order[static_cast<size_t>(k)];
}

void city_draw_order_icon(rc::Cpu& c, uint32_t city, uint32_t surface, int32_t x, int32_t y) {
	const CityOrder order = City(c, city).order();
	const int32_t kind = order.type(), which = order.id();
	uint32_t sprite;
	if (kind == 2) sprite = the_unit_icons(c)[the_scenario(c).unit_types()[which].icon().get()].addr;
	else if (kind == 1) sprite = direct<city_form_building_icon>(c, civ3::the_city_form(c), static_cast<int32_t>(which), false).addr;
	else return;
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, sprite), civ3::Surface(c, surface), u32(x), u32(y),
		civ3::Palette(c, 0));
}

void domestic_advisor_list_cities(rc::Cpu& c, Form self) {
	const DomesticAdvisor advisor(c, self.addr);
	advisor.city_count() = 0;
	for (uint32_t k = 0; k < 512; ++k) advisor.city_ids()[k] = -1;
	for (int32_t k = 0; k <= the_city_list(c).last(); ++k) {
		const uint32_t city = the_city_list(c).object(k);
		if (!city || City(c, city).owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) continue;
		const int32_t n = advisor.city_count().get();
		advisor.city_ids()[n] = static_cast<int16_t>(k);
		advisor.city_count() = static_cast<uint16_t>(n + 1);
	}
	// The list's top kept within it; with fewer than its rows' cities the
	// top goes below 0, as the original has it.
	if (!advisor.first_city().get()) return;
	const int32_t n = advisor.city_count().get();
	if (n < s32(rows)) advisor.first_city() = 0;
	if (n < advisor.first_city().get() + s32(rows)) advisor.first_city() = static_cast<uint16_t>(n - s32(rows));
}

namespace {

// The player's science or luxury rate moved by `delta` tenths, within its
// government's cap and the ten: down, into the taxes; up, the other two
// lowered to fit. In a network game the change is sent instead. The
// sound of the change, and the screen refreshed outside a network game.
void set_rate(rc::Cpu& c, Form self, int32_t delta, bool science) {
	// Its two registers saved; the calls go below them.
	constexpr uint32_t depth = 8;
	const auto me = [&] { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())); };
	const auto rate = [&] { return science ? me().science_rate() : me().luxury_rate(); };
	const auto other = [&] { return science ? me().luxury_rate() : me().science_rate(); };
	const auto economy = [&] { direct<players::recompute_economy>(c, me()); };
	const int32_t now = rate();
	const int32_t cap = civ3::the_scenario(c).governments()[u32(me().government())].rate_cap();
	const bool network = static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0;
	uint32_t sound;
	if (delta < 1) {
		const int32_t down = -delta != now && now <= -delta ? now : -delta;
		if (network) {
			direct_at<net::send_rate_change>(c, depth, the_mp_object(c), -down, science);
		} else {
			rate() = rate() - down;
			economy();
			me().tax_rate() = me().tax_rate() + down;
			economy();
		}
		sound = 0x1f;
	} else {
		if (cap < now + delta) delta = cap - now;
		if (network) {
			direct_at<net::send_rate_change>(c, depth, the_mp_object(c), delta, science);
		} else {
			rate() = rate() + delta;
			economy();
			if (other() + rate() > 10) {
				other() = 10 - rate();
				economy();
			}
			if (me().tax_rate() + other() + rate() > 10) {
				me().tax_rate() = 10 - other() - rate();
				economy();
			}
		}
		sound = 0x20;
	}
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, sound);
	if (!civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) self.window().refresh_at(c, depth);
}

} // namespace

void domestic_advisor_set_science(rc::Cpu& c, Form self, int32_t delta) { set_rate(c, self, delta, true); }
void domestic_advisor_set_luxury(rc::Cpu& c, Form self, int32_t delta) { set_rate(c, self, delta, false); }

void domestic_advisor_arrange(rc::Cpu& c, Form self) {
	// The sliders' four arrows (minus and plus of each), at their boxes.
	const DomesticAdvisor advisor(c, self.addr);
	const auto art = [&](Button button, Sprite sprites) {
		for (uint32_t i = 0; i < button.images().count; ++i)
			button.images()[i] = sprites.addr + i * sizeof(SpriteLayout);
	};
	constexpr uint32_t arrow_order[] = {0, 2, 1, 3};
	for (uint32_t k = 0; k < 4; ++k) {
		const UiRect box = advisor.arrow_boxes()[k];
		const Button button = advisor.arrows()[arrow_order[k]];
		const int32_t left = box.left(), top = box.top();
		direct<button_create>(c, button, 0, static_cast<int32_t>(k), left, top,
			box.right() - left, box.bottom() - top, self.addr, 0);
		art(button, Sprite(c, k % 2 ? advisor.plus_art().get() : advisor.minus_art().get()));
		Window(c, button.addr).close(c);
	}
	const Button close = advisor.close_button();
	direct<button_create>(c, close, 0, 4, 0x3b8, 0x2ce, 0x48, 0x30, self.addr, 0);
	art(close, advisor_close_sprites(c)[0]);
	temp_clear(c);
	temp_append_at(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), text_labels(c)[labels::exit_word / sizeof(uint32_t)].get()).addr);
	civ3::direct<civ3::ui::button_set_tooltip>(c, close, civ3::temp_str(c).addr);
	Window(c, close.addr).close(c);
}

void domestic_advisor_draw_government(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), 0x80000000u, ~0u, 2, 2);
	const DomesticAdvisor advisor(c, self.addr);
	const auto label = [&](uint32_t text, UiRect box) {
		temp_clear(c);
		temp_append_at(c, text);
		draw_temp_at(c, surface, font(c, 0xc), box.left() - 0x5a, box.top() + 0xb);
		temp_clear(c);
	};
	const auto button = [&](UiRect box, uint32_t panel) {
		const Sprite art(c, advisor.button_art()[advisor.panel_highlighted()[panel] ? 1 : 0].get());
		direct<engine::sprite_draw>(c, art, self.surface(), u32(box.left()), u32(box.top()), Palette(c, 0));
	};
	const auto text = [&](UiRect box) { draw_temp_at(c, surface, font(c, 0xc), box.left() + 7, box.top() + 8); };
	// The government: its label, its button and its name.
	label(advisor.labels()[49].addr, advisor.government_box());
	button(advisor.government_box(), 0);
	const Player me = screen_owner(c);
	temp_append_at(c, the_scenario(c).governments()[u32(me.government())].name().addr);
	text(advisor.government_box());
	temp_clear(c);
	// The mobilization, with a tech of its flag 0x20: its label, its button
	// and its state, of the two.
	if (direct<players::knows_tech_with_flags>(c, me, 0x20)) {
		label(advisor.labels()[50].addr, advisor.mobilize_box());
		button(advisor.mobilize_box(), 1);
		const int32_t mobilized = me.mobilized();
		if (mobilized == 0) temp_append_at(c, advisor.labels()[51].addr);
		else if (mobilized == 1) temp_append_at(c, advisor.labels()[52].addr);
		text(advisor.mobilize_box());
	}
	const ScrollBar bar = advisor.scroll_bar();
	if (DomesticAdvisor(c, self.addr).first_city().get() < 1 && DomesticAdvisor(c, self.addr).city_count().get() <= DomesticAdvisor(c, self.addr).first_city().get() + s32(rows)) {
		Window(c, bar.addr).close(c);
		return;
	}
	civ3::direct<civ3::ui::scroll_bar_set_range>(c, bar, 0,
		DomesticAdvisor(c, self.addr).city_count().get() - s32(rows));
	civ3::direct<civ3::ui::scroll_bar_set_position>(c, bar, DomesticAdvisor(c, self.addr).first_city().get());
	Window(c, bar.addr).open(c, 0);
}

} // namespace civ3::ui

namespace civ3::game {

namespace {

constexpr uint32_t player_slots = 32;

uint32_t cities_sum(const rc::Cpu& c, Player owner, City::Yield yield) {
	uint32_t sum = 0;
	const IdList cities = the_city_list(c);
	const int32_t last = cities.last();
	for (int32_t id = 0; id <= last; ++id) {
		const City city = find_city(cities, id);
		if (city.addr && city.owner() == static_cast<uint32_t>(owner.id().get()))
			sum += static_cast<uint32_t>(city.yields()[yield].get());
	}
	return sum;
}

} // namespace

int32_t player_small_wonder_income(rc::Cpu& c, uint32_t player_address) {
	const Player owner(c, player_address);
	const uint32_t count = static_cast<uint32_t>(direct<players::count_wonders_with_small_flag>(c, owner, 8, City(c, 0)));
	const uint32_t treasury = static_cast<uint32_t>(owner.gold_rest().get()) + static_cast<uint32_t>(owner.gold_key().get());
	const int32_t income = static_cast<int32_t>(count * treasury) / 20;
	return income > 0x32 ? 0x32 : income;
}

int32_t player_tribute_income(rc::Cpu& c, uint32_t player_address) {
	const Player owner(c, player_address);
	const uint32_t mask = the_game(c).player_bits();
	uint32_t sum = 0;
	for (uint32_t k = 1; k < player_slots; ++k) {
		const Player other = player(c, k);
		if (!(mask >> (other.id() & 31) & 1)) continue;
		sum += static_cast<uint32_t>(other.unknown_e30()[owner.id().get()].get());
	}
	return static_cast<int32_t>(sum);
}

int32_t player_cities_luxury_upkeep(rc::Cpu& c, uint32_t player_address) {
	return static_cast<int32_t>(cities_sum(c, Player(c, player_address), City::luxury));
}

int32_t player_total_costs(rc::Cpu& c, uint32_t player_address) {
	const Player owner(c, player_address);
	uint32_t total = cities_sum(c, owner, City::science) + cities_sum(c, owner, City::luxury) +
	                 cities_sum(c, owner, City::corruption);
	const int32_t government = owner.government();
	uint32_t units = 0;
	if (owner.city_count()) {
		// Unit support writes the per-unit cost through the caller's local.
		constexpr uint32_t depth = 4;
		const auto support = Frame(c).local<int32_t>(depth);
		direct_at<players::unit_support>(c, depth, owner.id().get(), government, support.ptr(), gaddr<int32_t>(0));
		const uint32_t each = static_cast<uint32_t>(support.get());
		const auto over = [&] {
			const uint32_t units_there = static_cast<uint32_t>(owner.unit_count().get()) -
			                             static_cast<uint32_t>(direct<players::maintenance_free_units>(c, owner));
			return (units_there - static_cast<uint32_t>(direct<players::free_unit_count>(c, owner, government))) * each;
		};
		if (static_cast<int32_t>(over()) > 0) units = over();
	}
	total += static_cast<uint32_t>(direct<players::improvements_maintenance>(c, owner, government)) + units;
	const uint32_t mask = the_game(c).player_bits();
	uint32_t tribute = 0;
	for (uint32_t k = 1; k < player_slots; ++k)
		if (mask >> (player(c, k).id() & 31) & 1) tribute += static_cast<uint32_t>(owner.unknown_e30()[k].get());
	return static_cast<int32_t>(tribute + total);
}

} // namespace civ3::game

CIV3_ADAPTER(domestic_advisor_draw_cities, civ3::ui::domestic_advisor_draw_cities);
CIV3_ADAPTER(domestic_advisor_draw_income, civ3::ui::domestic_advisor_draw_income);
CIV3_ADAPTER(domestic_advisor_init, civ3::ui::domestic_advisor_init);
CIV3_ADAPTER(domestic_advisor_key, civ3::ui::domestic_advisor_key);
CIV3_ADAPTER(domestic_advisor_paint, civ3::ui::domestic_advisor_paint);
CIV3_ADAPTER(domestic_advisor_left_up, civ3::ui::domestic_advisor_left_up);
CIV3_ADAPTER(domestic_advisor_right_up, civ3::ui::domestic_advisor_right_up);
CIV3_ADAPTER(domestic_advisor_mouse_move, civ3::ui::domestic_advisor_mouse_move);
CIV3_ADAPTER(domestic_advisor_draw_icons, civ3::ui::domestic_advisor_draw_icons);
CIV3_ADAPTER(domestic_advisor_column_tip, civ3::ui::domestic_advisor_column_tip);
CIV3_ADAPTER(domestic_advisor_press, civ3::ui::domestic_advisor_press);
CIV3_ADAPTER(domestic_advisor_release_drag, civ3::ui::domestic_advisor_release_drag);
CIV3_ADAPTER(domestic_advisor_scrolled, civ3::ui::domestic_advisor_scrolled);
CIV3_ADAPTER(domestic_advisor_help_at, civ3::ui::domestic_advisor_help_at);
CIV3_ADAPTER(domestic_advisor_header_click, civ3::ui::domestic_advisor_header_click);
CIV3_ADAPTER(domestic_advisor_sort, civ3::ui::domestic_advisor_sort);
CIV3_ADAPTER(domestic_advisor_release, civ3::ui::domestic_advisor_release);
CIV3_ADAPTER(domestic_advisor_wheel, civ3::ui::domestic_advisor_wheel);
CIV3_ADAPTER(domestic_advisor_command, civ3::ui::domestic_advisor_command);
CIV3_ADAPTER(domestic_advisor_city_advice, civ3::ui::domestic_advisor_city_advice);
CIV3_ADAPTER(domestic_advisor_happiness_advice, civ3::ui::domestic_advisor_happiness_advice);
CIV3_ADAPTER(domestic_advisor_keeps_art, civ3::ui::domestic_advisor_keeps_art);
CIV3_ADAPTER(domestic_advisor_construct, civ3::ui::domestic_advisor_construct);
CIV3_ADAPTER(domestic_advisor_destruct, civ3::ui::domestic_advisor_destruct);
CIV3_ADAPTER(domestic_advisor_delete, civ3::ui::domestic_advisor_delete);
CIV3_ADAPTER(domestic_advisor_delete_from_surface, civ3::ui::domestic_advisor_delete_from_surface);
CIV3_ADAPTER(domestic_advisor_draw_title, civ3::ui::domestic_advisor_draw_title);
CIV3_ADAPTER(domestic_advisor_draw_sliders, civ3::ui::domestic_advisor_draw_sliders);
CIV3_ADAPTER(city_draw_order_icon, civ3::ui::city_draw_order_icon);
CIV3_ADAPTER(player_small_wonder_income, civ3::game::player_small_wonder_income);
CIV3_ADAPTER(player_tribute_income, civ3::game::player_tribute_income);
CIV3_ADAPTER(player_cities_luxury_upkeep, civ3::game::player_cities_luxury_upkeep);
CIV3_ADAPTER(player_total_costs, civ3::game::player_total_costs);
CIV3_ADAPTER(domestic_advisor_list_cities, civ3::ui::domestic_advisor_list_cities);
CIV3_ADAPTER(domestic_advisor_set_science, civ3::ui::domestic_advisor_set_science);
CIV3_ADAPTER(domestic_advisor_set_luxury, civ3::ui::domestic_advisor_set_luxury);
CIV3_ADAPTER(domestic_advisor_arrange, civ3::ui::domestic_advisor_arrange);
CIV3_ADAPTER(domestic_advisor_draw_government, civ3::ui::domestic_advisor_draw_government);
