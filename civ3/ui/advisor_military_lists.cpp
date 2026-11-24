// The military advisor's lists by type and its draw
// (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/game/native/folded_methods.h"
#include "civ3/ui/interface_art.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/lines.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/audio.h"
#include "civ3/game/native/int_vector.h"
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

CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(military_advisor_arrange);
CIV3_HAND_WRITTEN(color_from_rgb);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(id_list_object);
CIV3_HAND_WRITTEN(int_copy);
CIV3_HAND_WRITTEN(int_vector_at);
CIV3_HAND_WRITTEN(method_noop_2);
CIV3_HAND_WRITTEN(int_vector_resize);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(unit_rows_out_of_range);
CIV3_HAND_WRITTEN(unit_rows_reset);
CIV3_HAND_WRITTEN(unit_type_has_ability);
CIV3_HAND_WRITTEN(vector_out_of_range);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t row_size = 0x1c;
CIV3_GLOBAL(military_background, advisor_background, Surface);
CIV3_GLOBAL(military_lines, opengl_renderer, LineRenderer);

int32_t shown_player(rc::Cpu& c, uint32_t self) { return MilitaryAdvisor(c, self).shown_player().get(); }
Ptr<biq::UnitType> types(rc::Cpu& c) { return the_scenario(c).unit_types(); }
int32_t type_count(rc::Cpu& c) { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); }

// A vector's checked element, whose failure throws as std::vector::at does.
uint32_t row_at(rc::Cpu& c, uint32_t depth, UnitRows rows, uint32_t i) {
	const uint32_t first = rows.first().get();
	if (!first || (rows.last().get() - first) / row_size <= i) civ3::direct_at<civ3::game::unit_rows_out_of_range>(c,
		depth, rows.addr);
	return rows.first()[i].addr;
}

// Whether a type is `family` or one of its kin (its record's 0xa0).
bool of_family(rc::Cpu& c, int32_t type, int32_t family) {
	return type == family || types(c)[u32(type)].base_type().get() == family;
}

// Whether the player's units and cities may be listed: its military map or
// a spy, or the debug bit; `debug` is how this caller tests the bit.
bool see_units(rc::Cpu& c, uint32_t depth, int32_t other, bool (*debug)(rc::Cpu&, uint32_t)) {
	if (debug(c, depth)) return true;
	const Player you = player(c, me(c));
	return (you.contact()[u32(other)] & Player::military_map) || you.spy()[u32(other)];
}
bool debug_inline(rc::Cpu& c, uint32_t depth) { return debug_bit(c, depth, 8); }
bool debug_called(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::game::has_debug_bit>(c,
	depth, the_game(c), 8)) != 0; }

// The two lines of a bar's being shown with `range` or hidden, and its count.
void show_bar(rc::Cpu& c, uint32_t depth, uint32_t self, bool mine, uint32_t k, bool more, int32_t range, int32_t scroll) {
	const MilitaryAdvisor screen(c, self);
	const ScrollBar bar = screen.row_bars()[!mine][k];
	Field<int32_t> range_at = screen.row_ranges()[!mine][k];
	if (more) {
		civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, depth, bar, 0, range);
		range_at = range;
		civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, bar, scroll);
		if (!civ3::direct_at<civ3::engine::window_shown>(c, depth, Window(c, bar.addr))) Window(c, bar.addr).open_at(c, depth, 0);
	} else {
		Window(c, bar.addr).close_at(c, depth);
		range_at = 0;
	}
}

} // namespace

namespace {

// Whether the screen's player may see the other's units by its military map
// or the debug bit, as the original tests them inline.
bool sees(rc::Cpu& c, uint32_t depth, int32_t other) {
	if (debug_bit(c, depth, 8)) return true;
	return (player(c, me(c)).contact()[u32(other)] & Player::military_map) != 0;
}

// A list's bar: shown with the rows past its page's six where `more`, else
// hidden, with the range kept.
void arrange_bar(rc::Cpu& c, uint32_t depth, ScrollBar bar, Field<int32_t> range, Field<int32_t> page, bool more,
                 int32_t count) {
	if (more) {
		civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, depth, bar, 0, count - 6);
		range = count - 6;
		civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, bar,
			page.get());
		if (!civ3::direct_at<civ3::engine::window_shown>(c, depth, Window(c, bar.addr))) Window(c, bar.addr).open_at(c, depth, 0);
	} else {
		Window(c, bar.addr).close_at(c, depth);
		range = 0;
	}
}

} // namespace

void military_advisor_arrange(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x28;
	const auto by_city = [&](bool mine) { return (mine ? MilitaryAdvisor(c, self).our_cities() : MilitaryAdvisor(c, self).shown_cities()) != 0; };
	const MilitaryAdvisor screen(c, self);
	const auto off_page = [](int32_t n, Field<int32_t> page) { return n < page.get() || page.get() + 6 < n; };
	const IdList cities = the_city_list(c);
	// The player's cities, and whether some lie off the list's page.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
			const uint32_t at = cities.object(id);
			if (!at || City(c, at).owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) continue;
			if (off_page(n, screen.first_city_row()[0])) more = true;
			++n;
		}
		arrange_bar(c, depth, screen.page_bars()[0], screen.panel_row_limits()[0], screen.first_city_row()[0], more && by_city(true), n);
	}
	// The shown player's that the player may see, counted before the test.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const uint32_t at = cities.object(id);
			const int32_t shown = shown_player(c, self);
			if (!at || City(c, at).owner() != u32(shown)) continue;
			if (shown == me(c) || sees(c, depth, shown)) ++n;
			if (off_page(n, screen.first_city_row()[1])) more = true;
		}
		arrange_bar(c, depth, screen.page_bars()[1], screen.panel_row_limits()[1], screen.first_city_row()[1], more && by_city(false), n);
	}
	const Ptr<biq::UnitType> records = types(c);
	const auto type_count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get())); };
	const auto family = [&](int32_t t) { return records[u32(t)].base_type().get(); };
	const auto kin = [&](int32_t k, int32_t t) { return k == t || family(k) == t; };
	const auto has_units = [&](int32_t p, int32_t k) {
		return player(c, p).unit_type_counts()[u32(k)].get();
	};
	// The player's types of no family that are not leaders: each that it has
	// units of, or a city building, of its kin.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t t = 0; t < type_count(); ++t) {
			if (family(t) != -1) continue;
			if (n < screen.first_type_row()[0].get()) more = true;
			if (civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth,
				records[u32(t)], civ3::biq::UnitType::great_leader))
				continue;
			const int32_t mine = me(c);
			for (int32_t k = 0; k < type_count(); ++k) {
				if (!kin(k, t)) continue;
				if (has_units(mine, k) > 0) {
					++n;
					continue;
				}
				bool building = false;
				for (int32_t id = 0, last = cities.last(); id <= last && !building; ++id) {
					const uint32_t at = cities.object(id);
					if (!at) continue;
					const City city(c, at);
					building = city.owner() == u32(mine) && city.order().type() == City::unit && city.order().id() == k;
				}
				if (building) {
					++n;
					break;
				}
			}
			if (screen.first_type_row()[0].get() + 6 < n) more = true;
		}
		arrange_bar(c, depth, screen.page_bars()[2], screen.panel_row_limits()[2], screen.first_type_row()[0], more && !by_city(true), n);
	}
	// The shown player's types of no family that it has a unit of its own
	// race of, and a unit of the kin that the player may see.
	{
		int32_t n = 0;
		bool more = false;
		const IdList units = the_unit_list(c);
		for (int32_t t = 0; t < type_count(); ++t) {
			const int32_t shown = shown_player(c, self);
			if (shown == -1) break;
			if (family(t) != -1) continue;
			bool found = false;
			if (n < screen.first_type_row()[1].get()) more = true;
			for (int32_t k = 0; k < type_count(); ++k) {
				const int32_t q = shown_player(c, self);
				if (!kin(k, t) || has_units(q, k) <= 0) continue;
				bool own_race = false;
				for (int32_t id = 0; id <= units.last() && !own_race; ++id) {
					const uint32_t at = units.object(id);
					own_race = at && Unit(c, at).owner() == q && Unit(c, at).race() == player(c, q).race().get();
				}
				if (!own_race) continue;
				for (int32_t id = 0; id <= units.last(); ++id) {
					const uint32_t at = units.object(id);
					if (!at || Unit(c, at).owner() != q || Unit(c, at).type() != k) continue;
					if (q != me(c) && !sees(c, depth, q) &&
					    !player(c, me(c)).spy()[u32(shown_player(c, self))])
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
		arrange_bar(c, depth, screen.page_bars()[3], screen.panel_row_limits()[3], screen.first_type_row()[1], more && !by_city(false), n);
	}
}

void military_advisor_list_by_type(rc::Cpu& c, uint32_t self, int32_t p) {
	// The 0 that a row's vector grows with, where the original's frame has
	// it.
	constexpr uint32_t depth = 0x44;
	Local<int32_t> zero = Frame(c).local<int32_t>(8);
	const MilitaryAdvisor screen(c, self);
	const bool mine_at_entry = p == me(c);
	const int32_t page = screen.first_type_row()[!mine_at_entry].get();
	const UnitRows rows = mine_at_entry ? screen.our_rows() : screen.shown_rows();
	const auto made = [&] { return static_cast<int32_t>(rows.player().get()) == p && rows.listed().get() && static_cast<int32_t>(rows.row_count().get()) >= 1; };
	int32_t total = 0;
	if (!made()) {
		civ3::direct_at<civ3::ui::unit_rows_reset>(c, depth, rows);
		rows.player() = u32(p);
		const auto watched = [&] { return p == shown_player(c, self) && shown_player(c, self) != me(c); };
		bool listed = true;
		if (watched()) listed = see_units(c, depth, shown_player(c, self), debug_inline);
		const IdList units = the_unit_list(c);
		for (int32_t t = 0; listed && t < type_count(c); ++t) {
			const biq::UnitType record = types(c)[u32(t)];
			if (record.base_type().get() != -1) continue;
			if (p != shown_player(c, self) && static_cast<uint8_t>(civ3::direct_at<civ3::biq::unit_type::has_ability>(c,
				depth, record, civ3::biq::UnitType::great_leader))) continue;
			// Any of its family, of the player's own, not taken from another.
			bool any = false;
			for (int32_t j = 0; !any && j < type_count(c); ++j) {
				if (j != t && types(c)[u32(j)].base_type().get() != t) continue;
				if (player(c, p).unit_type_counts()[u32(j)].get() <= 0) continue;
				for (int32_t id = 0; !any && id <= units.last(); ++id) {
					const uint32_t u = civ3::direct_at<civ3::id_list::object>(c, depth,
						the_unit_list(c), id);
					if (u && Unit(c, u).owner() == p && !direct_at<military_unit_captured>(c, depth, self, p, Unit(c, u))) any = true;
				}
			}
			if (!any) continue;
			if (p == shown_player(c, self)) {
				bool has = false;
				for (int32_t id = 0; !has && id <= units.last(); ++id) {
					const uint32_t u = units.object(id);
					has = u && Unit(c, u).owner() == p && of_family(c, Unit(c, u).type(), t);
				}
				if (!has) continue;
			}
			const int32_t i = total++;
			{
				const uint32_t row = row_at(c, depth, rows, u32(i));
				const uint32_t emptied = civ3::direct_at<civ3::int_vector::copy>(c, depth, UnitRow(c, row).last().get(),
					UnitRow(c, row).last().get(), UnitRow(c, row).first().get());
				direct_at<game::method_noop_2>(c, depth, emptied, UnitRow(c, row).last().get());
				UnitRow(c, row).last().set(emptied);
			}
			for (int32_t id = 0; id <= units.last(); ++id) {
				const uint32_t u = units.object(id);
				if (!u || Unit(c, u).owner() != p || !of_family(c, Unit(c, u).type(), t)) continue;
				if (p == shown_player(c, self) && shown_player(c, self) != me(c) && !see_units(c, depth, shown_player(c, self), debug_called)) continue;
				if (Unit(c, u).race() != player(c, p).race()) continue;
				const uint32_t row = row_at(c, depth, rows, u32(i));
				const uint32_t first = UnitRow(c, row).first().get();
				const int32_t room = first ? static_cast<int32_t>((UnitRow(c, row).last().get() - first) >> 2) : 0;
				const int32_t used = static_cast<int32_t>(UnitRow(c, row).count().get());
				if (used >= room - 1) {
					zero = 0;
					civ3::direct_at<civ3::int_vector::resize_entry>(c, depth, civ3::biq::IntVector(c, row),
						u32(used + 0xa), zero.addr);
				}
				const uint32_t next = UnitRow(c, row).count().get();
				UnitRow(c, row).count() = next + 1;
				const uint32_t slot = direct_at<game::int_vector_at>(c, depth, biq::IntVector(c, row), next);
				Bytes(c, slot).at<uint32_t>(0) = u;
			}
			UnitRow(c, row_at(c, depth, rows, u32(i))).type() = t;
			UnitRow(c, row_at(c, depth, rows, u32(i))).listed() = 1;
			if (i >= static_cast<int32_t>(rows.row_count().get())) rows.row_count() = u32(total);
		}
		rows.listed() = 1;
	}
	if (made()) {
		for (uint32_t k = 0; k < 6; ++k) screen.row_bars()[p != me(c)][k].form().window().close_at(c, depth);
		int32_t i = 0;
		for (; i < static_cast<int32_t>(rows.row_count().get()); ++i)
			if (i >= page && i < page + 6) direct_at<military_advisor_draw_type_row>(c, depth, self, i, i - page, p);
		total = i;
	}
	screen.type_row_count()[p != me(c)] = total;
}

void military_advisor_draw_type_row(rc::Cpu& c, uint32_t self, int32_t i, int32_t row_on_page, int32_t p) {
	// The palette, where the original's frame has it.
	constexpr uint32_t depth = 0x39c;
	const uint32_t palette = Frame(c).local<uint8_t[0x300]>(0x300).addr;
	const Surface surface = MilitaryAdvisor(c, self).form().surface();
	const bool mine = p == me(c);
	const MilitaryAdvisor screen(c, self);
	const UnitRows rows = mine ? screen.our_rows() : screen.shown_rows();
	const uint32_t row = row_at(c, depth, rows, u32(i));
	const int32_t type = static_cast<int32_t>(UnitRow(c, row).type().get());
	const uint32_t k = u32(row_on_page);
	const int32_t scroll = MilitaryAdvisor(c, self).row_columns()[mine ? 2 : 3][k].get();
	const UiRect name_rect = me(c) == p ? screen.our_city_names()[k] : screen.shown_city_names()[k];
	text_clear(c);
	style_black(c, depth, surface);
	uint32_t font = get_font(c, depth, 0xc);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface, civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	text_add(c, types(c)[u32(type)].name().addr);
	fit_text(c, depth, surface);
	draw_text_at(c, depth, surface, font, u32(name_rect.left().get() + 0xa), u32((name_rect.bottom().get() - name_rect.top().get()) / 2 + name_rect.top().get() - 3));
	text_clear(c);
	bool more = scroll > 0;
	const UiRect rest = p == me(c) ? screen.our_unit_rows()[k] : screen.shown_unit_rows()[k];
	get_font(c, depth, 9);
	style_gold(c, depth, surface);
	const uint32_t icon_index = static_cast<uint32_t>(civ3::direct_at<civ3::units::icon_index>(c, depth, type, me(c), 0));
	int32_t count = 0, over = 0, x = 0;
	for (int32_t j = 0; j < static_cast<int32_t>(UnitRow(c, row).count().get()); ++j) {
		const uint32_t first = UnitRow(c, row).first().get();
		if (!first || ((UnitRow(c, row).last().get() - first) >> 2) <= u32(j)) civ3::direct_at<civ3::game::vector_out_of_range>(c,
			depth, row);
		const uint32_t u = u32(UnitRow(c, row).first()[u32(j)].get());
		if (!u || Unit(c, u).owner() != p || !of_family(c, Unit(c, u).type(), type)) continue;
		if (p == shown_player(c, self) && shown_player(c, self) != me(c) && !see_units(c, depth, shown_player(c, self), debug_called)) continue;
		if (Unit(c, u).race() != player(c, p).race()) continue;
		const uint32_t icon = the_unit_icons(c)[icon_index].addr;
		if (count < scroll || x + 0x20 > rest.right().get() - rest.left().get()) {
			more = true;
			++over;
		} else {
			const int32_t height = Sprite(c, icon).height().get();
			const int32_t y = (rest.bottom().get() - height - rest.top().get()) / 2 + rest.top().get();
			const int32_t left = rest.left().get() + x;
			give_owner_palette(c, depth, p, icon, palette);
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, icon), surface,
				u32(left), u32(y), civ3::Palette(c, 0));
			text_clear(c);
			x += 0x20;
		}
		++count;
	}
	show_bar(c, depth, self, p == me(c), k, more, over, scroll);
	const UiRect name_again = p == me(c) ? screen.our_city_names()[k] : screen.shown_city_names()[k];
	text_clear(c);
	style_black(c, depth, surface);
	font = get_font(c, depth, 0xc);
	text_add(c, MilitaryAdvisor(c, self).labels()[18].addr);
	text_add_number(c, count);
	text_add(c, MilitaryAdvisor(c, self).labels()[20].addr);
	civ3::direct_at<civ3::engine::surface_draw_text_right_with_font>(c, depth, surface,
		civ3::DrawingFont(c, font), civ3::temp_str(c).addr, u32(name_again.left().get() + 5),
		u32((name_again.bottom().get() - name_again.top().get()) / 2 + name_again.top().get() - 3),
		static_cast<int32_t>(text_length(c, civ3::temp_str(c).addr)));
	text_clear(c);
}

void military_advisor_draw(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x10;
	const MilitaryAdvisor screen(c, self);
	const Surface surface = screen.form().surface();
	civ3::direct_at<civ3::engine::opengl_init>(c, depth, military_lines(c),
		self ? surface : Surface(c, 0));
	for (uint32_t k = 0; k < 6; ++k) {
		for (const Button& button : {screen.our_city_buttons()[k], screen.our_type_buttons()[k],
		                              screen.shown_city_buttons()[k], screen.shown_type_buttons()[k]})
			button.control().form().window().close_at(c, depth);
	}
	for (uint32_t k = 0; k < 2; ++k) {
		screen.our_list_buttons()[k].control().form().window().close_at(c, depth);
		screen.shown_list_buttons()[k].control().form().window().close_at(c, depth);
	}
	const uint32_t image = MilitaryAdvisor(c, self).form().surface().jgl_surface().get();
	civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, self),
		image ? civ3::engine::WindowSurface(c, image).clear_colour_at(c, depth) : 0xffu);
	const auto background = [&] { return military_background(c).jgl_surface().get(); };
	uint32_t width = 0, height = 0;
	if (background()) {
		height = civ3::engine::WindowSurface(c, background()).height_at(c, depth);
		if (background()) width = civ3::engine::WindowSurface(c, background()).width_at(c, depth);
	}
	civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, military_background(c),
		self ? surface : Surface(c, 0), 0x42, MilitaryAdvisor(c, self).screen_top().get(), width - 0x42, height);
	const auto say_hidden = [&] {
		text_clear(c);
		text_add(c, MilitaryAdvisor(c, self).labels()[11].addr);
		direct_at<advisor_say_snippet>(c, depth, civ3::the_advisor_words(c), 2, civ3::temp_str(c).addr);
	};
	const auto sees = [&](int32_t owner) { return owner == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner)] & Player::military_map); };
	const auto map = [&](bool redraw, int32_t x, int32_t y) { direct_at<military_advisor_draw_map>(c, depth, self, redraw, x, y); };
	const uint32_t unit = MilitaryAdvisor(c, self).hovered_unit().get(), city = MilitaryAdvisor(c, self).hovered_city().get();
	const auto fire = [&](Field<uint32_t> last, uint32_t now) {
		if (last.get() != now) civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0xf);
		last = now;
	};
	const auto refused = [&] {
		map(false, -1, -1);
		get_font(c, depth, 0x14);
		set_style(c, depth, surface, civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0xed, 0x1c, 0x24));
		say_hidden();
	};
	if (unit) {
		if (sees(Unit(c, unit).owner().get())) {
			fire(MilitaryAdvisor(c, self).sounded_unit(), unit);
			map(true, Unit(c, unit).x().get(), Unit(c, unit).y().get());
		} else {
			refused();
		}
	} else if (city) {
		if (sees(City(c, city).owner().get())) {
			fire(MilitaryAdvisor(c, self).sounded_city(), city);
			map(true, City(c, city).x().get(), City(c, city).y().get());
		} else {
			refused();
		}
	} else {
		map(false, -1, -1);
	}
	direct_at<military_advisor_draw_titles>(c, depth, self);
	direct_at<military_advisor_draw_maintenance>(c, depth, self);
	direct_at<military_advisor_draw_tabs>(c, depth, self);
	direct_at<military_advisor_draw_leaders>(c, depth, self);
	direct_at<military_advisor_draw_panel_headings>(c, depth, self);
	direct_at<military_advisor_draw_taken_units>(c, depth, self);
	if (MilitaryAdvisor(c, self).our_cities().get())
		direct_at<military_advisor_draw_cities>(c, depth, self, me(c));
	else
		direct_at<military_advisor_list_by_type>(c, depth, self, me(c));
	const int32_t shown = shown_player(c, self);
	if (MilitaryAdvisor(c, self).shown_cities().get()) {
		if (shown > 0) {
			if (shown == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(shown)] & Player::military_map)) {
				direct_at<military_advisor_draw_cities>(c, depth, self, shown_player(c, self));
			} else {
				get_font(c, depth, 0x14);
				style_red(c, depth, surface);
				say_hidden();
			}
		}
	} else if (shown > 0) {
		direct_at<military_advisor_list_by_type>(c, depth, self, shown);
	}
	civ3::direct<civ3::ui::military_advisor_arrange>(c, self);
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self));
}

// The player the screen shows (0x00574cd0), or -1.
int32_t military_advisor_shown_player(rc::Cpu& c, uint32_t self) { return shown_player(c, self); }

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_arrange, civ3::ui::military_advisor_arrange);
CIV3_ADAPTER(military_advisor_list_by_type, civ3::ui::military_advisor_list_by_type);
CIV3_ADAPTER(military_advisor_draw_type_row, civ3::ui::military_advisor_draw_type_row);
CIV3_ADAPTER(military_advisor_draw, civ3::ui::military_advisor_draw);
CIV3_ADAPTER(military_advisor_shown_player, civ3::ui::military_advisor_shown_player);
