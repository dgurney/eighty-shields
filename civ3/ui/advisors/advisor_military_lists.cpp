// The military advisor's lists by type and its draw
// (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/game/folded_methods.h"
#include "civ3/ui/interface_art.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"

namespace civ3::ui {

using namespace military;

namespace {


CIV3_GLOBAL(military_background, advisor_background, Surface);
CIV3_GLOBAL(military_lines, opengl_renderer, LineRenderer);

int32_t shown_player(MilitaryAdvisor self) { return self.shown_player().get(); }
Ptr<biq::UnitType> types() { return the_scenario().unit_types(); }
int32_t type_count() { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get())); }

// A vector's checked element, whose failure throws as std::vector::at does.
UnitRow row_at(UnitRows rows, uint32_t i) {
	const gaddr<UnitRow> first = rows.first().get();
	if (!first || static_cast<uint32_t>(rows.last().get().elements_since(first)) <= i) civ3::game::unit_rows_out_of_range(rows.ptr());
	return rows.first()[i];
}

// Whether a type is `family` or one of its kin (its record's 0xa0).
bool of_family(int32_t type, int32_t family) {
	return type == family || types()[type].base_type().get() == family;
}

// Whether the player's units and cities may be listed: its military map or
// a spy, or the debug bit; `debug` is how this caller tests the bit.
bool see_units(int32_t other, bool (*debug)()) {
	if (debug()) return true;
	const Player you = player(civ3::ui::screen_player().get());
	return (you.contact()[other] & Player::military_map) || you.spy()[other];
}
bool debug_inline() { return debug_bit(8); }
bool debug_called() { return static_cast<uint8_t>(civ3::game::has_debug_bit(the_game(), 8)) != 0; }

// The two lines of a bar's being shown with `range` or hidden, and its count.
void show_bar(MilitaryAdvisor self, bool mine, uint32_t k, bool more, int32_t range, int32_t scroll) {
	const MilitaryAdvisor screen = self;
	const ScrollBar bar = screen.row_bars()[!mine][k];
	Field<int32_t> range_at = screen.row_ranges()[!mine][k];
	if (more) {
		civ3::ui::scroll_bar_set_range(bar, 0, range);
		range_at = range;
		civ3::ui::scroll_bar_set_position(bar, scroll);
		if (!civ3::engine::window_shown(bar.as<Window>())) bar.as<Window>().open(0);
	} else {
		bar.as<Window>().close();
		range_at = 0;
	}
}

} // namespace

namespace {

// Whether the screen's player may see the other's units by its military map
// or the debug bit, as the original tests them inline.
bool sees(int32_t other) {
	if (debug_bit(8)) return true;
	return (player(civ3::ui::screen_player().get()).contact()[other] & Player::military_map) != 0;
}

// A list's bar: shown with the rows past its page's six where `more`, else
// hidden, with the range kept.
void arrange_bar(ScrollBar bar, Field<int32_t> range, Field<int32_t> page, bool more, int32_t count) {
	if (more) {
		civ3::ui::scroll_bar_set_range(bar, 0, count - 6);
		range = count - 6;
		civ3::ui::scroll_bar_set_position(bar, page.get());
		if (!civ3::engine::window_shown(bar.as<Window>())) bar.as<Window>().open(0);
	} else {
		bar.as<Window>().close();
		range = 0;
	}
}

} // namespace

void military_advisor_arrange(MilitaryAdvisor self) {
	const auto by_city = [&](bool mine) { return (mine ? self.our_cities() : self.shown_cities()) != 0; };
	const MilitaryAdvisor screen = self;
	const auto off_page = [](int32_t n, Field<int32_t> page) { return n < page.get() || page.get() + 6 < n; };
	const IdList cities = the_city_list();
	// The player's cities, and whether some lie off the list's page.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
			const City at = cities.at_address<City>(cities.object(id));
			if (!at || at.owner() != static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) continue;
			if (off_page(n, screen.first_city_row()[0])) more = true;
			++n;
		}
		arrange_bar(screen.page_bars()[0], screen.panel_row_limits()[0], screen.first_city_row()[0], more && by_city(true), n);
	}
	// The shown player's that the player may see, counted before the test.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City at = cities.at_address<City>(cities.object(id));
			const int32_t shown = shown_player(self);
			if (!at || at.owner() != static_cast<uint32_t>(shown)) continue;
			if (shown == civ3::ui::screen_player().get() || sees(shown)) ++n;
			if (off_page(n, screen.first_city_row()[1])) more = true;
		}
		arrange_bar(screen.page_bars()[1], screen.panel_row_limits()[1], screen.first_city_row()[1], more && by_city(false), n);
	}
	const Ptr<biq::UnitType> records = types();
	const auto type_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get())); };
	const auto family = [&](int32_t t) { return records[t].base_type().get(); };
	const auto kin = [&](int32_t k, int32_t t) { return k == t || family(k) == t; };
	const auto has_units = [&](int32_t p, int32_t k) {
		return player(p).unit_type_counts()[k].get();
	};
	// The player's types of no family that are not leaders: each that it has
	// units of, or a city building, of its kin.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t t = 0; t < type_count(); ++t) {
			if (family(t) != -1) continue;
			if (n < screen.first_type_row()[0].get()) more = true;
			if (civ3::biq::unit_type::has_ability(records[t], civ3::biq::UnitType::great_leader))
				continue;
			const int32_t mine = civ3::ui::screen_player().get();
			for (int32_t k = 0; k < type_count(); ++k) {
				if (!kin(k, t)) continue;
				if (has_units(mine, k) > 0) {
					++n;
					continue;
				}
				bool building = false;
				for (int32_t id = 0, last = cities.last(); id <= last && !building; ++id) {
					const City at = cities.at_address<City>(cities.object(id));
					if (!at) continue;
					const City city = at;
					building = city.owner() == static_cast<uint32_t>(mine) && city.order().type() == City::unit && city.order().id() == k;
				}
				if (building) {
					++n;
					break;
				}
			}
			if (screen.first_type_row()[0].get() + 6 < n) more = true;
		}
		arrange_bar(screen.page_bars()[2], screen.panel_row_limits()[2], screen.first_type_row()[0], more && !by_city(true), n);
	}
	// The shown player's types of no family that it has a unit of its own
	// race of, and a unit of the kin that the player may see.
	{
		int32_t n = 0;
		bool more = false;
		const IdList units = the_unit_list();
		for (int32_t t = 0; t < type_count(); ++t) {
			const int32_t shown = shown_player(self);
			if (shown == -1) break;
			if (family(t) != -1) continue;
			bool found = false;
			if (n < screen.first_type_row()[1].get()) more = true;
			for (int32_t k = 0; k < type_count(); ++k) {
				const int32_t q = shown_player(self);
				if (!kin(k, t) || has_units(q, k) <= 0) continue;
				bool own_race = false;
				for (int32_t id = 0; id <= units.last() && !own_race; ++id) {
					const Unit at = units.at_address<Unit>(units.object(id));
					own_race = at && at.owner() == q && at.race() == player(q).race().get();
				}
				if (!own_race) continue;
				for (int32_t id = 0; id <= units.last(); ++id) {
					const Unit at = units.at_address<Unit>(units.object(id));
					if (!at || at.owner() != q || at.type() != k) continue;
					if (q != civ3::ui::screen_player().get() && !sees(q) &&
					    !player(civ3::ui::screen_player().get()).spy()[shown_player(self)])
						continue;
					found = true;
					break;
				}
				if (found) {
					++n;
					break;
				}
			}
			if (found && screen.first_type_row()[1].get() + 6 < n) more = true;
		}
		arrange_bar(screen.page_bars()[3], screen.panel_row_limits()[3], screen.first_type_row()[1], more && !by_city(false), n);
	}
}

void military_advisor_list_by_type(MilitaryAdvisor self, int32_t p) {
	// The 0 that a row's vector grows with, where the original's frame has
	// it.
	civ3::storage_t<int32_t> zero_storage{};
	Local<int32_t> zero = civ3::local_view<int32_t>(zero_storage);
	const MilitaryAdvisor screen = self;
	const bool mine_at_entry = p == civ3::ui::screen_player().get();
	const int32_t page = screen.first_type_row()[!mine_at_entry].get();
	const UnitRows rows = mine_at_entry ? screen.our_rows() : screen.shown_rows();
	const auto made = [&] { return static_cast<int32_t>(rows.player().get()) == p && rows.listed().get() && static_cast<int32_t>(rows.row_count().get()) >= 1; };
	int32_t total = 0;
	if (!made()) {
		civ3::ui::unit_rows_reset(rows);
		rows.player() = static_cast<uint32_t>(p);
		const auto watched = [&] { return p == shown_player(self) && shown_player(self) != civ3::ui::screen_player().get(); };
		bool listed = true;
		if (watched()) listed = see_units(shown_player(self), debug_inline);
		const IdList units = the_unit_list();
		for (int32_t t = 0; listed && t < type_count(); ++t) {
			const biq::UnitType record = types()[t];
			if (record.base_type().get() != -1) continue;
			if (p != shown_player(self) && static_cast<uint8_t>(civ3::biq::unit_type::has_ability(record, civ3::biq::UnitType::great_leader))) continue;
			// Any of its family, of the player's own, not taken from another.
			bool any = false;
			for (int32_t j = 0; !any && j < type_count(); ++j) {
				if (j != t && types()[j].base_type().get() != t) continue;
				if (player(p).unit_type_counts()[j].get() <= 0) continue;
				for (int32_t id = 0; !any && id <= units.last(); ++id) {
					const Unit u = civ3::cast<Unit>(civ3::id_list::object(the_unit_list(), id));
					if (u && u.owner() == p && !military_unit_captured(self, p, u)) any = true;
				}
			}
			if (!any) continue;
			if (p == shown_player(self)) {
				bool has = false;
				for (int32_t id = 0; !has && id <= units.last(); ++id) {
					const Unit u = units.at_address<Unit>(units.object(id));
					has = u && u.owner() == p && of_family(u.type(), t);
				}
				if (!has) continue;
			}
			const int32_t i = total++;
			{
				const UnitRow row = row_at(rows, static_cast<uint32_t>(i));
				const gaddr<int32_t> emptied = civ3::int_vector::copy(row.last().get(), row.last().get(), row.first().get());
				game::method_noop_2(emptied, row.last().get());
				row.last().set(emptied);
			}
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit u = units.at_address<Unit>(units.object(id));
				if (!u || u.owner() != p || !of_family(u.type(), t)) continue;
				if (p == shown_player(self) && shown_player(self) != civ3::ui::screen_player().get() && !see_units(shown_player(self), debug_called)) continue;
				if (u.race() != player(p).race()) continue;
				const UnitRow row = row_at(rows, static_cast<uint32_t>(i));
				const gaddr<int32_t> first = row.first().get();
				const int32_t room = first ? row.last().get().elements_since(first) : 0;
				const int32_t used = static_cast<int32_t>(row.count().get());
				if (used >= room - 1) {
					zero = 0;
					civ3::int_vector::resize_entry(row.as<biq::IntVector>(), static_cast<uint32_t>(used + 0xa), zero.ptr());
				}
				const uint32_t next = row.count().get();
				row.count() = next + 1;
				// The cached row refers to the unit by its list id.
				const gaddr<int32_t> slot = game::int_vector_at(row.as<biq::IntVector>(), next);
				deref(slot) = id;
			}
			row_at(rows, static_cast<uint32_t>(i)).type() = t;
			row_at(rows, static_cast<uint32_t>(i)).listed() = 1;
			if (i >= static_cast<int32_t>(rows.row_count().get())) rows.row_count() = static_cast<uint32_t>(total);
		}
		rows.listed() = 1;
	}
	if (made()) {
		for (uint32_t k = 0; k < 6; ++k) screen.row_bars()[p != civ3::ui::screen_player().get()][k].form().window().close();
		int32_t i = 0;
		for (; i < static_cast<int32_t>(rows.row_count().get()); ++i)
			if (i >= page && i < page + 6) military_advisor_draw_type_row(self, i, i - page, p);
		total = i;
	}
	screen.type_row_count()[p != civ3::ui::screen_player().get()] = total;
}

void military_advisor_draw_type_row(MilitaryAdvisor self, int32_t i, int32_t row_on_page, int32_t p) {
	// The palette, where the original's frame has it.
	civ3::storage_t<uint8_t[0x300]> palette_storage{};
	const gaddr<uint8_t> palette = civ3::local_view<uint8_t[0x300]>(palette_storage).ptr();
	const Surface surface = self.form().surface();
	const bool mine = p == civ3::ui::screen_player().get();
	const MilitaryAdvisor screen = self;
	const UnitRows rows = mine ? screen.our_rows() : screen.shown_rows();
	const UnitRow row = row_at(rows, static_cast<uint32_t>(i));
	const int32_t type = static_cast<int32_t>(row.type().get());
	const uint32_t k = static_cast<uint32_t>(row_on_page);
	const int32_t scroll = self.row_columns()[mine ? 2 : 3][k].get();
	const UiRect name_rect = civ3::ui::screen_player().get() == p ? screen.our_city_names()[k] : screen.shown_city_names()[k];
	text_clear();
	style_black(surface);
	DrawingFont font = get_font(0xc);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	text_add(types()[type].name().ptr());
	fit_text(surface);
	draw_text_at(surface, font, static_cast<uint32_t>(name_rect.left().get() + 0xa), static_cast<uint32_t>((name_rect.bottom().get() - name_rect.top().get()) / 2 + name_rect.top().get() - 3));
	text_clear();
	bool more = scroll > 0;
	const UiRect rest = p == civ3::ui::screen_player().get() ? screen.our_unit_rows()[k] : screen.shown_unit_rows()[k];
	get_font(9);
	style_gold(surface);
	const uint32_t icon_index = static_cast<uint32_t>(civ3::units::icon_index(type, civ3::ui::screen_player().get(), 0));
	int32_t count = 0, over = 0, x = 0;
	for (int32_t j = 0; j < static_cast<int32_t>(row.count().get()); ++j) {
		const gaddr<int32_t> first = row.first().get();
		if (!first || static_cast<uint32_t>(row.last().get().elements_since(first)) <= static_cast<uint32_t>(j)) civ3::game::vector_out_of_range(row.ptr());
		const IdList units = the_unit_list();
		const Unit u = units.at_address<Unit>(units.object(row.first()[j].get()));
		if (!u || u.owner() != p || !of_family(u.type(), type)) continue;
		if (p == shown_player(self) && shown_player(self) != civ3::ui::screen_player().get() && !see_units(shown_player(self), debug_called)) continue;
		if (u.race() != player(p).race()) continue;
		const Sprite icon = the_unit_icons()[icon_index];
		if (count < scroll || x + 0x20 > rest.right().get() - rest.left().get()) {
			more = true;
			++over;
		} else {
			const int32_t height = icon.height().get();
			const int32_t y = (rest.bottom().get() - height - rest.top().get()) / 2 + rest.top().get();
			const int32_t left = rest.left().get() + x;
			give_owner_palette(p, icon, palette);
			civ3::engine::sprite_draw(icon, surface, static_cast<uint32_t>(left), static_cast<uint32_t>(y), civ3::Palette::none());
			text_clear();
			x += 0x20;
		}
		++count;
	}
	show_bar(self, p == civ3::ui::screen_player().get(), k, more, over, scroll);
	const UiRect name_again = p == civ3::ui::screen_player().get() ? screen.our_city_names()[k] : screen.shown_city_names()[k];
	text_clear();
	style_black(surface);
	font = get_font(0xc);
	text_add(self.labels()[18].ptr());
	text_add_number(count);
	text_add(self.labels()[20].ptr());
	civ3::engine::surface_draw_text_right_with_font(surface, font, civ3::temp_str().ptr(), static_cast<uint32_t>(name_again.left().get() + 5), static_cast<uint32_t>((name_again.bottom().get() - name_again.top().get()) / 2 + name_again.top().get() - 3), static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
	text_clear();
}

void military_advisor_draw(MilitaryAdvisor self) {
	const MilitaryAdvisor screen = self;
	const Surface surface = screen.form().surface();
	civ3::engine::opengl_init(military_lines(), self ? surface : Surface::none());
	for (uint32_t k = 0; k < 6; ++k) {
		for (const Button& button : {screen.our_city_buttons()[k], screen.our_type_buttons()[k],
		                              screen.shown_city_buttons()[k], screen.shown_type_buttons()[k]})
			button.control().form().window().close();
	}
	for (uint32_t k = 0; k < 2; ++k) {
		screen.our_list_buttons()[k].control().form().window().close();
		screen.shown_list_buttons()[k].control().form().window().close();
	}
	const engine::WindowSurface image = civ3::cast<civ3::engine::WindowSurface>(self.form().surface().jgl_surface().get());
	civ3::engine::form_clear(self.as<civ3::Form>(), image ? image.clear_colour() : 0xffu);
	const auto background = [&] { return military_background().jgl_surface().get(); };
	uint32_t width = 0, height = 0;
	if (background()) {
		height = civ3::engine::WindowSurface(background().as<civ3::engine::WindowSurface>()).height();
		if (background()) width = civ3::engine::WindowSurface(background().as<civ3::engine::WindowSurface>()).width();
	}
	civ3::engine::surface_copy_same_area(military_background(), self ? surface : Surface::none(), 0x42, self.screen_top().get(), width - 0x42, height);
	const auto say_hidden = [&] {
		text_clear();
		text_add(self.labels()[11].ptr());
		advisor_say_snippet(civ3::the_advisor_words(), 2, civ3::temp_str().ptr());
	};
	const auto sees = [&](int32_t owner) { return owner == civ3::ui::screen_player().get() || debug_bit(8) || (player(civ3::ui::screen_player().get()).contact()[owner] & Player::military_map); };
	const auto map = [&](bool redraw, int32_t x, int32_t y) { military_advisor_draw_map(self.as<Form>(), redraw, x, y); };
	const Unit unit = *self.hovered_unit();
	const City city = *self.hovered_city();
	const auto fire = [&](auto last, auto now) {
		if (last != now) civ3::game::play_sound_effect(0xf);
		last = now;
	};
	const auto refused = [&] {
		map(false, -1, -1);
		get_font(0x14);
		set_style(surface, civ3::engine::color_from_rgb(0xed, 0x1c, 0x24));
		say_hidden();
	};
	if (unit) {
		if (sees(unit.owner().get())) {
			fire(self.sounded_unit(), unit);
			map(true, unit.x().get(), unit.y().get());
		} else {
			refused();
		}
	} else if (city) {
		if (sees(city.owner().get())) {
			fire(self.sounded_city(), city);
			map(true, city.x().get(), city.y().get());
		} else {
			refused();
		}
	} else {
		map(false, -1, -1);
	}
	military_advisor_draw_titles(self);
	military_advisor_draw_maintenance(self);
	military_advisor_draw_tabs(self);
	military_advisor_draw_leaders(self);
	military_advisor_draw_panel_headings(self);
	military_advisor_draw_taken_units(self);
	if (self.our_cities().get())
		military_advisor_draw_cities(self, civ3::ui::screen_player().get());
	else
		military_advisor_list_by_type(self, civ3::ui::screen_player().get());
	const int32_t shown = shown_player(self);
	if (self.shown_cities().get()) {
		if (shown > 0) {
			if (shown == civ3::ui::screen_player().get() || debug_bit(8) || (player(civ3::ui::screen_player().get()).contact()[shown] & Player::military_map)) {
				military_advisor_draw_cities(self, shown_player(self));
			} else {
				get_font(0x14);
				style_red(surface);
				say_hidden();
			}
		}
	} else if (shown > 0) {
		military_advisor_list_by_type(self, shown);
	}
	civ3::ui::military_advisor_arrange(self);
	civ3::ui::advisor_draw(self.as<civ3::Advisor>());
}

// The player the screen shows (0x00574cd0), or -1.
int32_t military_advisor_shown_player(MilitaryAdvisor self) { return shown_player(self); }

} // namespace civ3::ui

