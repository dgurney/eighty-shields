// The military advisor's lists by type and its draw
// (civ3/include/civ3/ui/advisor_military.h).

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
constexpr uint32_t type_size = 0x138, type_name = 8, type_family = 0xa0;
constexpr uint32_t shown_at = 0x35c4;

int32_t shown_player(rc::Cpu& c, uint32_t self) { return static_cast<int32_t>(rc::rd32(c.mem, self + shown_at)); }

uint32_t types(rc::Cpu& c) { return rc::rd32(c.mem, globals::scenario_unit_types); }
int32_t type_count(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_unit_type_count)); }

// A vector's checked element, whose failure throws as std::vector::at does.
uint32_t row_at(rc::Cpu& c, uint32_t depth, uint32_t rows, uint32_t i) {
	const uint32_t first = rc::rd32(c.mem, rows + 4);
	if (!first || (rc::rd32(c.mem, rows + 8) - first) / row_size <= i) method_at(c, depth, civ3_unit_rows_out_of_range, rows);
	return rc::rd32(c.mem, rows + 4) + i * row_size;
}

// Whether a type is `family` or one of its kin (its record's 0xa0).
bool of_family(rc::Cpu& c, int32_t type, int32_t family) {
	return type == family || static_cast<int32_t>(rc::rd32(c.mem, types(c) + u32(type) * type_size + type_family)) == family;
}

// Whether the player's units and cities may be listed: its military map or
// a spy, or the debug bit; `debug` is how this caller tests the bit.
bool see_units(rc::Cpu& c, uint32_t depth, int32_t other, bool (*debug)(rc::Cpu&, uint32_t)) {
	if (debug(c, depth)) return true;
	const Player you = player(c, me(c));
	return (you.contact()[u32(other)] & Player::military_map) || you.spy()[u32(other)];
}
bool debug_inline(rc::Cpu& c, uint32_t depth) { return debug_bit(c, depth, 8); }
bool debug_called(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {8})) != 0; }

// The two lines of a bar's being shown with `range` or hidden, and its count.
void show_bar(rc::Cpu& c, uint32_t depth, uint32_t self, bool mine, uint32_t k, bool more, int32_t range, int32_t scroll) {
	const uint32_t bar = self + (mine ? 0x150e4 : 0x1c764) + k * 0x13c0;
	const uint32_t range_at = self + (mine ? 0x28cf4 : 0x28d0c) + k * 4;
	if (more) {
		method_at(c, depth, civ3_scroll_bar_set_range, bar, {0, u32(range)});
		rc::wr32(c.mem, range_at, u32(range));
		method_at(c, depth, civ3_scroll_bar_set_position, bar, {u32(scroll)});
		if (!method_at(c, depth, civ3_window_shown, bar)) virtual_at(c, depth, bar, 4, {0});
	} else {
		virtual_at(c, depth, bar, 8);
		rc::wr32(c.mem, range_at, 0);
	}
}

} // namespace

namespace {

// Another player's field, at the players_ global of its field.
template <class T> Field<T> of(rc::Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * uint32_t{sizeof(Player::Layout)} + offset};
}

// Whether the screen's player may see the other's units by its military map
// or the debug bit, as the original tests them inline.
bool sees(rc::Cpu& c, uint32_t depth, int32_t other) {
	if (debug_bit(c, depth, 8)) return true;
	return (of<uint8_t>(c, globals::players_contact, me(c), 4 * u32(other)) & Player::military_map) != 0;
}

// A list's bar: shown with the rows past its page's six where `more`, else
// hidden, with the range kept.
void arrange_bar(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t bar_at, uint32_t range_at, uint32_t page_at, bool more,
                 int32_t count) {
	const uint32_t bar = self + bar_at;
	if (more) {
		method_at(c, depth, civ3_scroll_bar_set_range, bar, {0, u32(count - 6)});
		rc::wr32(c.mem, self + range_at, u32(count - 6));
		method_at(c, depth, civ3_scroll_bar_set_position, bar, {rc::rd32(c.mem, self + page_at)});
		if (!method_at(c, depth, civ3_window_shown, bar)) virtual_at(c, depth, bar, 4, {0});
	} else {
		virtual_at(c, depth, bar, 8);
		rc::wr32(c.mem, self + range_at, 0);
	}
}

} // namespace

void military_advisor_arrange(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x28;
	const auto by_city = [&](bool mine) { return rc::rd8(c.mem, self + (mine ? 0x35f2 : 0x35f3)) != 0; };
	const auto page = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, self + at)); };
	const auto off_page = [&](int32_t n, uint32_t at) { return n < page(at) || page(at) + 6 < n; };
	const IdList cities = the_city_list(c);
	// The player's cities, and whether some lie off the list's page.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
			const uint32_t at = cities.object(id);
			if (!at || City(c, at).owner() != rc::rd32(c.mem, globals::screen_player)) continue;
			if (off_page(n, 0x35d8)) more = true;
			++n;
		}
		arrange_bar(c, depth, self, 0x101e4, 0x28ce4, 0x35d8, more && by_city(true), n);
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
			if (off_page(n, 0x35dc)) more = true;
		}
		arrange_bar(c, depth, self, 0x115a4, 0x28ce8, 0x35dc, more && by_city(false), n);
	}
	const uint32_t types = rc::rd32(c.mem, globals::scenario_unit_types);
	const auto type_count = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_unit_type_count)); };
	const auto family = [&](int32_t t) { return static_cast<int32_t>(rc::rd32(c.mem, types + u32(t) * 0x138 + 0xa0)); };
	const auto kin = [&](int32_t k, int32_t t) { return k == t || family(k) == t; };
	const auto has_units = [&](int32_t p, int32_t k) {
		return Field<int16_t>(c.mem, of<uint32_t>(c, globals::players_unit_type_counts, p).get() + 2 * u32(k)).get();
	};
	// The player's types of no family that are not leaders: each that it has
	// units of, or a city building, of its kin.
	{
		int32_t n = 0;
		bool more = false;
		for (int32_t t = 0; t < type_count(); ++t) {
			if (family(t) != -1) continue;
			if (n < page(0x35c8)) more = true;
			if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_type_has_ability, types + u32(t) * 0x138, {u32(civ3::biq::UnitType::great_leader)})))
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
			if (page(0x35c8) + 6 < n) more = true;
		}
		arrange_bar(c, depth, self, 0x12964, 0x28cec, 0x35c8, more && !by_city(true), n);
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
			if (n < page(0x35cc)) more = true;
			for (int32_t k = 0; k < type_count(); ++k) {
				const int32_t q = shown_player(c, self);
				if (!kin(k, t) || has_units(q, k) <= 0) continue;
				bool own_race = false;
				for (int32_t id = 0; id <= units.last() && !own_race; ++id) {
					const uint32_t at = units.object(id);
					own_race = at && Unit(c, at).owner() == q && Unit(c, at).race() == of<int32_t>(c, globals::players_race, q).get();
				}
				if (!own_race) continue;
				for (int32_t id = 0; id <= units.last(); ++id) {
					const uint32_t at = units.object(id);
					if (!at || Unit(c, at).owner() != q || Unit(c, at).type() != k) continue;
					if (q != me(c) && !sees(c, depth, q) &&
					    !of<uint8_t>(c, globals::players_spy, me(c), u32(shown_player(c, self))))
						continue;
					found = true;
					break;
				}
				if (found) {
					++n;
					break;
				}
			}
			if (found && page(0x35cc) + 6 < n) more = true;
		}
		arrange_bar(c, depth, self, 0x13d24, 0x28cf0, 0x35cc, more && !by_city(false), n);
	}
}

void military_advisor_list_by_type(rc::Cpu& c, uint32_t self, int32_t p) {
	// The 0 that a row's vector grows with, where the original's frame has
	// it.
	constexpr uint32_t depth = 0x44;
	const uint32_t zero_at = c.esp - 8;
	const bool mine_at_entry = p == me(c);
	const int32_t page = static_cast<int32_t>(rc::rd32(c.mem, self + (mine_at_entry ? 0x35c8 : 0x35cc)));
	const uint32_t rows = self + (mine_at_entry ? 0x5b8 : 0x5d4);
	const auto made = [&] { return static_cast<int32_t>(rc::rd32(c.mem, rows + 0x18)) == p && rc::rd8(c.mem, rows + 0x10) && static_cast<int32_t>(rc::rd32(c.mem, rows + 0x14)) >= 1; };
	int32_t total = 0;
	if (!made()) {
		method_at(c, depth, civ3_unit_rows_reset, rows);
		rc::wr32(c.mem, rows + 0x18, u32(p));
		const auto watched = [&] { return p == shown_player(c, self) && shown_player(c, self) != me(c); };
		bool listed = true;
		if (watched()) listed = see_units(c, depth, shown_player(c, self), debug_inline);
		const IdList units = the_unit_list(c);
		for (int32_t t = 0; listed && t < type_count(c); ++t) {
			const uint32_t record = types(c) + u32(t) * type_size;
			if (static_cast<int32_t>(rc::rd32(c.mem, record + type_family)) != -1) continue;
			if (p != shown_player(c, self) && static_cast<uint8_t>(method_at(c, depth, civ3_unit_type_has_ability, record, {u32(civ3::biq::UnitType::great_leader)}))) continue;
			// Any of its family, of the player's own, not taken from another.
			bool any = false;
			for (int32_t j = 0; !any && j < type_count(c); ++j) {
				if (j != t && static_cast<int32_t>(rc::rd32(c.mem, types(c) + u32(j) * type_size + type_family)) != t) continue;
				if (static_cast<int16_t>(rc::rd16(c.mem, player(c, p).unit_type_counts().get() + 2 * u32(j))) <= 0) continue;
				for (int32_t id = 0; !any && id <= units.last(); ++id) {
					const uint32_t u = method_at(c, depth, civ3_id_list_object, globals::unit_list, {u32(id)});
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
				const uint32_t emptied = call_at(c, depth, civ3_int_copy, {rc::rd32(c.mem, row + 8), rc::rd32(c.mem, row + 8), rc::rd32(c.mem, row + 4)});
				method_at(c, depth, civ3_method_noop_2, row, {emptied, rc::rd32(c.mem, row + 8)});
				rc::wr32(c.mem, row + 8, emptied);
			}
			for (int32_t id = 0; id <= units.last(); ++id) {
				const uint32_t u = units.object(id);
				if (!u || Unit(c, u).owner() != p || !of_family(c, Unit(c, u).type(), t)) continue;
				if (p == shown_player(c, self) && shown_player(c, self) != me(c) && !see_units(c, depth, shown_player(c, self), debug_called)) continue;
				if (Unit(c, u).race() != player(c, p).race()) continue;
				const uint32_t row = row_at(c, depth, rows, u32(i));
				const uint32_t first = rc::rd32(c.mem, row + 4);
				const int32_t room = first ? static_cast<int32_t>((rc::rd32(c.mem, row + 8) - first) >> 2) : 0;
				const int32_t used = static_cast<int32_t>(rc::rd32(c.mem, row + 0x10));
				if (used >= room - 1) {
					rc::wr32(c.mem, zero_at, 0);
					method_at(c, depth, civ3_int_vector_resize, row, {u32(used + 0xa), zero_at});
				}
				const uint32_t next = rc::rd32(c.mem, row + 0x10);
				rc::wr32(c.mem, row + 0x10, next + 1);
				rc::wr32(c.mem, method_at(c, depth, civ3_int_vector_at, row, {next}), u);
			}
			rc::wr32(c.mem, row_at(c, depth, rows, u32(i)) + 0x14, u32(t));
			rc::wr8(c.mem, row_at(c, depth, rows, u32(i)) + 0x18, 1);
			if (i >= static_cast<int32_t>(rc::rd32(c.mem, rows + 0x14))) rc::wr32(c.mem, rows + 0x14, u32(total));
		}
		rc::wr8(c.mem, rows + 0x10, 1);
	}
	if (made()) {
		for (uint32_t k = 0; k < 6; ++k) virtual_at(c, depth, self + (p == me(c) ? 0x150e4 : 0x1c764) + k * 0x13c0, 8);
		int32_t i = 0;
		for (; i < static_cast<int32_t>(rc::rd32(c.mem, rows + 0x14)); ++i)
			if (i >= page && i < page + 6) direct_at<military_advisor_draw_type_row>(c, depth, self, i, i - page, p);
		total = i;
	}
	rc::wr32(c.mem, self + (p == me(c) ? 0x35d0 : 0x35d4), u32(total));
}

void military_advisor_draw_type_row(rc::Cpu& c, uint32_t self, int32_t i, int32_t row_on_page, int32_t p) {
	// The palette, where the original's frame has it.
	constexpr uint32_t depth = 0x39c;
	const uint32_t palette = c.esp - depth + 0x9c;
	const uint32_t surface = self + Form::surface_at;
	const bool mine = p == me(c);
	const uint32_t rows = self + (mine ? 0x5b8 : 0x5d4);
	const uint32_t row = row_at(c, depth, rows, u32(i));
	const int32_t type = static_cast<int32_t>(rc::rd32(c.mem, row + 0x14));
	const uint32_t k = u32(row_on_page);
	const int32_t scroll = static_cast<int32_t>(rc::rd32(c.mem, self + (mine ? 0x3d08 : 0x3d20) + k * 4));
	const uint32_t panel = self + k * 16;
	const uint32_t name_rect = panel + (me(c) == p ? 0xfdb8 : 0xfed8);
	const auto rect = [&](uint32_t at, uint32_t o) { return static_cast<int32_t>(rc::rd32(c.mem, at + o)); };
	text_clear(c);
	style_black(c, depth, surface);
	uint32_t font = get_font(c, depth, 0xc);
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
	text_add(c, types(c) + u32(type) * type_size + type_name);
	fit_text(c, depth, surface);
	draw_text_at(c, depth, surface, font, u32(rect(name_rect, 0) + 0xa), u32((rect(name_rect, 0xc) - rect(name_rect, 4)) / 2 + rect(name_rect, 4) - 3));
	text_clear(c);
	bool more = scroll > 0;
	const uint32_t rest = panel + (p == me(c) ? 0xfe18 : 0xff38);
	get_font(c, depth, 9);
	style_gold(c, depth, surface);
	const uint32_t icon_index = call_at(c, depth, civ3_unit_icon_index, {u32(type), u32(me(c)), 0});
	int32_t count = 0, over = 0, x = 0;
	for (int32_t j = 0; j < static_cast<int32_t>(rc::rd32(c.mem, row + 0x10)); ++j) {
		const uint32_t first = rc::rd32(c.mem, row + 4);
		if (!first || ((rc::rd32(c.mem, row + 8) - first) >> 2) <= u32(j)) method_at(c, depth, civ3_vector_out_of_range, row);
		const uint32_t u = rc::rd32(c.mem, rc::rd32(c.mem, row + 4) + 4 * u32(j));
		if (!u || Unit(c, u).owner() != p || !of_family(c, Unit(c, u).type(), type)) continue;
		if (p == shown_player(c, self) && shown_player(c, self) != me(c) && !see_units(c, depth, shown_player(c, self), debug_called)) continue;
		if (Unit(c, u).race() != player(c, p).race()) continue;
		const uint32_t icon = rc::rd32(c.mem, globals::unit_icons) + icon_index * 0x2c;
		if (count < scroll || x + 0x20 > rect(rest, 8) - rect(rest, 0)) {
			more = true;
			++over;
		} else {
			const int32_t height = rect(icon, 0x1c);
			const int32_t y = (rect(rest, 0xc) - height - rect(rest, 4)) / 2 + rect(rest, 4);
			const int32_t left = rect(rest, 0) + x;
			give_owner_palette(c, depth, p, icon, palette);
			method_at(c, depth, civ3_sprite_draw, icon, {surface, u32(left), u32(y), 0});
			text_clear(c);
			x += 0x20;
		}
		++count;
	}
	show_bar(c, depth, self, p == me(c), k, more, over, scroll);
	const uint32_t name_again = panel + (p == me(c) ? 0xfdb8 : 0xfed8);
	text_clear(c);
	style_black(c, depth, surface);
	font = get_font(c, depth, 0xc);
	text_add(c, self + 0x1944);
	text_add_number(c, count);
	text_add(c, self + 0x1b4c);
	method_at(c, depth, civ3_surface_draw_text_right_with_font, surface,
	          {font, temp, u32(rect(name_again, 0) + 5), u32((rect(name_again, 0xc) - rect(name_again, 4)) / 2 + rect(name_again, 4) - 3), text_length(c, temp)});
	text_clear(c);
}

void military_advisor_draw(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x10;
	const uint32_t surface = self + Form::surface_at;
	method_at(c, depth, civ3_opengl_init, globals::opengl_renderer, {self ? surface : 0});
	for (uint32_t k = 0; k < 6; ++k) {
		for (const uint32_t at : {0x3d48u, 0x8f98u, 0x6670u, 0xb8c0u}) virtual_at(c, depth, self + at + k * 0x6d4, 8);
	}
	for (uint32_t k = 0; k < 2; ++k) {
		for (const uint32_t at : {0xe1e8u, 0xefa0u}) virtual_at(c, depth, self + at + k * 0x6d4, 8);
	}
	const uint32_t image = rc::rd32(c.mem, self + 0x278);
	method_at(c, depth, civ3_form_clear, self, {image ? virtual_at(c, depth, image, 0xc0) : 0xffu});
	const auto background = [&] { return rc::rd32(c.mem, globals::advisor_background + 4); };
	uint32_t width = 0, height = 0;
	if (background()) {
		height = virtual_at(c, depth, background(), 0xdc);
		if (background()) width = virtual_at(c, depth, background(), 0xd8);
	}
	method_at(c, depth, civ3_surface_copy_same_area, globals::advisor_background,
	          {self ? surface : 0, 0x42, rc::rd32(c.mem, self + 0x35ec), width - 0x42, height});
	const auto say_hidden = [&] {
		text_clear(c);
		text_add(c, self + 0x1228);
		direct_at<advisor_say_snippet>(c, depth, AdvisorWords(c, globals::advisor_words), 2, temp);
	};
	const auto sees = [&](int32_t owner) { return owner == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner)] & Player::military_map); };
	const auto map = [&](bool redraw, int32_t x, int32_t y) { direct_at<military_advisor_draw_map>(c, depth, self, redraw, x, y); };
	const uint32_t unit = rc::rd32(c.mem, self + 0x35b4), city = rc::rd32(c.mem, self + 0x35bc);
	const auto fire = [&](uint32_t last_at, uint32_t now) {
		if (rc::rd32(c.mem, self + last_at) != now) call_at(c, depth, civ3_play_sound_effect, {0xf});
		rc::wr32(c.mem, self + last_at, now);
	};
	const auto refused = [&] {
		map(false, -1, -1);
		get_font(c, depth, 0x14);
		set_style(c, depth, surface, call_at(c, depth, civ3_color_from_rgb, {0xed, 0x1c, 0x24}));
		say_hidden();
	};
	if (unit) {
		if (sees(static_cast<int32_t>(rc::rd32(c.mem, unit + 0x34)))) {
			fire(0x35b8, unit);
			map(true, static_cast<int32_t>(rc::rd32(c.mem, unit + 0x24)), static_cast<int32_t>(rc::rd32(c.mem, unit + 0x28)));
		} else {
			refused();
		}
	} else if (city) {
		if (sees(rc::rd8(c.mem, city + 0x28))) {
			fire(0x35c0, city);
			map(true, static_cast<int16_t>(rc::rd16(c.mem, city + 0x24)), static_cast<int16_t>(rc::rd16(c.mem, city + 0x26)));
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
	if (rc::rd8(c.mem, self + 0x35f2))
		direct_at<military_advisor_draw_cities>(c, depth, self, me(c));
	else
		direct_at<military_advisor_list_by_type>(c, depth, self, me(c));
	const int32_t shown = shown_player(c, self);
	if (rc::rd8(c.mem, self + 0x35f3)) {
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
	call_method(c, civ3_military_advisor_arrange, self);
	call_method(c, civ3_advisor_draw, self);
}

// The player the screen shows (0x00574cd0), or -1.
int32_t military_advisor_shown_player(rc::Cpu& c, uint32_t self) { return shown_player(c, self); }

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_arrange, civ3::ui::military_advisor_arrange);
CIV3_ADAPTER(military_advisor_list_by_type, civ3::ui::military_advisor_list_by_type);
CIV3_ADAPTER(military_advisor_draw_type_row, civ3::ui::military_advisor_draw_type_row);
CIV3_ADAPTER(military_advisor_draw, civ3::ui::military_advisor_draw);
CIV3_ADAPTER(military_advisor_shown_player, civ3::ui::military_advisor_shown_player);
