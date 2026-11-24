// The military advisor's hit test (civ3/include/civ3/ui/advisor_military.h):
// what is under the pointer, a unit or a city, on the leaders' panel, the
// bottom panels' rows of units taken and lost, and the lists' rows.

#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"

CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(int_vector_at);
CIV3_HAND_WRITTEN(main_screen_hides_unit);
CIV3_HAND_WRITTEN(unit_rows_out_of_range);
CIV3_HAND_WRITTEN(map_in_bounds);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(military_advisor_city_row_hit);
CIV3_HAND_WRITTEN(military_advisor_lost_unit);
CIV3_HAND_WRITTEN(military_advisor_panels_hit);
CIV3_HAND_WRITTEN(military_advisor_row_hit);
CIV3_HAND_WRITTEN(military_advisor_sees);
CIV3_HAND_WRITTEN(military_advisor_taken_unit);
CIV3_HAND_WRITTEN(military_advisor_type_row_hit);
CIV3_HAND_WRITTEN(tile_units_get);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(unit_is_leader);
CIV3_HAND_WRITTEN(unit_rows_size);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr uint32_t shown_at = 0x35c4;

int32_t shown(rc::Cpu& c, uint32_t self) { return i32(rc::rd32(c.mem, self + shown_at)); }
int32_t field(rc::Cpu& c, uint32_t self, uint32_t at) { return i32(rc::rd32(c.mem, self + at)); }

template <class T> Field<T> of(rc::Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * uint32_t{sizeof(Player::Layout)} + offset};
}
bool contact(rc::Cpu& c, int32_t q) { return (of<uint8_t>(c, globals::players_contact, me(c), 4 * u32(q)) & Player::military_map) != 0; }
bool spy(rc::Cpu& c, int32_t q) { return of<uint8_t>(c, globals::players_spy, me(c), u32(q)) != 0; }
int32_t race_of(rc::Cpu& c, int32_t q) { return of<int32_t>(c, globals::players_race, q); }
bool debug_called(rc::Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {8})) != 0;
}
// The inline test of the other's military map or the debug bit.
bool sees_inline(rc::Cpu& c, uint32_t depth, int32_t q) { return debug_bit(c, depth, 8) || contact(c, q); }
// The shown player's units and cities that the player may see by its
// military map, a spy or the debug bit, as the lists' lookups test them.
bool sees_shown(rc::Cpu& c, uint32_t depth, uint32_t self) {
	const int32_t q = shown(c, self);
	return q == me(c) || debug_called(c, depth) || contact(c, q) || spy(c, shown(c, self));
}

// A rectangle's left, top, right and bottom hold the point.
bool inside(rc::Cpu& c, uint32_t rect, int32_t x, int32_t y) {
	const auto at = [&](uint32_t k) { return i32(rc::rd32(c.mem, rect + 4 * k)); };
	return at(0) <= x && x <= at(2) && y <= at(3) && at(1) <= y;
}

// The `n`th city of player p, or none.
uint32_t nth_city(rc::Cpu& c, int32_t p, int32_t n) {
	const IdList cities = the_city_list(c);
	int32_t k = 0;
	for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
		const uint32_t at = cities.object(id);
		if (!at || City(c, at).owner() != u32(p)) continue;
		if (k == n) return at;
		++k;
	}
	return 0;
}

void put(rc::Cpu& c, uint32_t out, uint32_t v) { rc::wr32(c.mem, out, v); }

} // namespace

bool military_advisor_sees(rc::Cpu& c, uint32_t, int32_t p) { return p == me(c) || sees_inline(c, 4, p); }

void military_advisor_taken_unit(rc::Cpu& c, uint32_t self, uint32_t out, int32_t column, int32_t p) {
	constexpr uint32_t depth = 0x18;
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const uint32_t at = units.object(id);
		if (!at) continue;
		const Unit u(c, at);
		// The player's units of another civilization's: taken.
		if (race_of(c, u.owner()) == u.race()) continue;
		if (u.owner() != me(c)) {
			const int32_t q = shown(c, self);
			if (u.owner() != q) continue;
			if (q != me(c) && !debug_called(c, depth) && !contact(c, q) && !spy(c, shown(c, self))) continue;
		}
		if (u.owner() == me(c) && p == me(c)) {
			if (n == field(c, self, 0x3d38) + column) return put(c, out, at);
			++n;
		}
		if (u.owner() == shown(c, self) && p == shown(c, self)) {
			if (n == field(c, self, 0x3d40) + column) return put(c, out, at);
			++n;
		}
	}
}

void military_advisor_lost_unit(rc::Cpu& c, uint32_t self, uint32_t out, int32_t column, int32_t p) {
	constexpr uint32_t depth = 0x14;
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const uint32_t at = units.object(id);
		if (!at) continue;
		const Unit u(c, at);
		if (u.owner() != me(c)) {
			if (u.owner() != shown(c, self)) continue;
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_military_advisor_sees, self, {u32(shown(c, self))})) &&
			    !spy(c, shown(c, self)))
				continue;
		}
		// Another's units of the player's civilization: lost to it.
		const int32_t race = u.race();
		if (race_of(c, u.owner()) == race) continue;
		if (race == race_of(c, me(c)) && p == me(c)) {
			if (n == field(c, self, 0x3d3c) + column) return put(c, out, at);
			++n;
		}
		if (race == race_of(c, shown(c, self)) && p == shown(c, self)) {
			if (n == field(c, self, 0x3d44) + column) return put(c, out, at);
			++n;
		}
	}
}

void military_advisor_panels_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t out) {
	constexpr uint32_t depth = 0x8;
	// A taken panel's three columns of icons, and a lost panel's two.
	const auto taken_column = [&](uint32_t rect) {
		const int32_t left = field(c, self, rect);
		if (x < left + 0x12) return 0;
		if (left + 0x3c < x && x < left + 0x4e) return 1;
		if (left + 0x78 < x && x < left + 0x8a) return 2;
		return -1;
	};
	const auto panels = [&](uint32_t taken, uint32_t lost, auto player) {
		if (inside(c, self + taken, x, y))
			if (const int32_t k = taken_column(taken); k != -1)
				method_at(c, depth, civ3_military_advisor_taken_unit, self, {out, u32(k), u32(player())});
		if (inside(c, self + lost, x, y)) {
			if (x < field(c, self, lost) + 0x12) method_at(c, depth, civ3_military_advisor_lost_unit, self, {out, 0, u32(player())});
			if (field(c, self, lost) + 0x3c < x && x < field(c, self, lost) + 0x4e)
				method_at(c, depth, civ3_military_advisor_lost_unit, self, {out, 1, u32(player())});
		}
	};
	panels(0x10028, 0x10038, [&] { return me(c); });
	if (shown(c, self) < 1) return;
	panels(0x10048, 0x10058, [&] { return shown(c, self); });
}

void military_advisor_city_row_hit(rc::Cpu& c, uint32_t self, int32_t p, int32_t page, int32_t row, int32_t column, uint32_t out_unit,
                                   uint32_t out_city) {
	constexpr uint32_t depth = 0x14;
	put(c, out_unit, 0);
	put(c, out_city, 0);
	// The row's city: the (page + row)th of p's. The row can be one past p's
	// last city: the hit test (0x005701c0) bounds the row on the page by the
	// list's count (0x0057055f, 0x005705fb), which military_advisor_draw_cities
	// (0x00572190) writes as all the cities it counted from the list's first,
	// or the player's city count once its page is full (0x005722c4 to
	// 0x00572324), not as the rows past the page. Then the original takes the
	// object the list's last slot holds (0x005707ca), and with no slots in use
	// the row's own value (0x005707fb). Its only caller is the row's hit
	// (0x00570680), whose only caller is the hit test, from the pointer's
	// move, right click and left click (0x0056fbc0, 0x005710d0, 0x00571d00).
	const IdList cities = the_city_list(c);
	const int32_t target = page + row;
	int32_t n = 0;
	uint32_t at = u32(row);
	for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
		at = cities.object(id);
		if (!at || City(c, at).owner() != u32(p)) continue;
		if (n == target) break;
		++n;
	}
	if (n != target) {
		put(c, out_city, 0);
		put(c, out_unit, 0);
		return;
	}
	const City city(c, at);
	const int32_t x = city.x(), y = city.y();
	int32_t k = 0;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_map_in_bounds, globals::map, {u32(x), u32(y)}))) {
		// The tile's units: each the player may see, the shown player's of
		// them where the player is not the screen's; a leader only in the
		// shown player's list. `next` is the row's argument slot, as the
		// original keeps it.
		const uint32_t next = c.esp + 0xc;
		const int32_t half = the_map(c).width().get() >> 1;
		const uint32_t index = (u32(half) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		const uint32_t tile = method_at(c, depth, civ3_map_tile, globals::map, {index});
		const TileUnits list = the_tile_units(c);
		const IdList units = the_unit_list(c);
		const int32_t first = i32(virtual_at(c, depth + 4, tile, Tile::get_unit_slot));
		for (int32_t id = i32(method_at(c, depth, civ3_tile_units_get, list.addr, {u32(first), next})); id != -1;) {
			if (const uint32_t u = units.object(id)) {
				const bool leader = static_cast<uint8_t>(method_at(c, depth, civ3_unit_is_leader, u)) != 0;
				if ((!leader || p == shown(c, self)) &&
				    (p == me(c) || (Unit(c, u).owner() == shown(c, self) && sees_shown(c, depth, self)))) {
					if (k == column) {
						put(c, out_unit, u);
						put(c, out_city, 0);
						return;
					}
					++k;
				}
			}
			const int32_t slot = i32(rc::rd32(c.mem, next));
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				const civ3::TileUnitSlot s = list.slots()[u32(slot)];
				rc::wr32(c.mem, next, u32(s.next()));
				id = s.unit();
			} else {
				rc::wr32(c.mem, next, u32(-1));
				id = list.no_unit();
			}
		}
	}
	// Past its units, the unit it builds, where the player may see it.
	if (k == column && (city.owner() == u32(me(c)) || sees_inline(c, depth, city.owner())) && city.order().type() == City::unit) {
		put(c, out_city, at);
		put(c, out_unit, 0);
		return;
	}
	put(c, out_city, 0);
	put(c, out_unit, 0);
}

void military_advisor_type_row_hit(rc::Cpu& c, uint32_t self, int32_t p, int32_t page, int32_t row, int32_t column, uint32_t out_unit,
                                   uint32_t out_city) {
	constexpr uint32_t depth = 0x14;
	const UnitRows rows(c, self + (p == me(c) ? 0x5b8 : 0x5d4));
	const uint32_t i = u32(page + row);
	const auto check = [&] {
		const uint32_t first = rows.first().get();
		if (!first || u32(i32(rows.last().get() - first) / i32(UnitRow::size)) <= i)
			method_at(c, depth, civ3_unit_rows_out_of_range, rows.addr);
	};
	const auto row_at = [&] { return UnitRow(c, rows.first().get() + i * UnitRow::size); };
	const auto hides = [&](uint32_t unit) {
		if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_hides_unit, globals::main_screen, {unit}))) put(c, out_unit, 0);
	};
	// The list as made: the row's units by their place in it.
	if (rows.player() == p && rows.listed()) {
		if (rows.row_count() <= i32(i)) {
			put(c, out_unit, 0);
			put(c, out_city, 0);
			return;
		}
		check();
		if (column < row_at().count()) {
			if (u32(i32(method_at(c, depth, civ3_unit_rows_size, rows.addr))) <= i) method_at(c, depth, civ3_unit_rows_out_of_range, rows.addr);
			const uint32_t unit = rc::rd32(c.mem, method_at(c, depth, civ3_int_vector_at, row_at().addr, {u32(column)}));
			put(c, out_unit, unit);
			hides(unit);
			return;
		}
		put(c, out_unit, 0);
	}
	// Else the units of the row's type or its kin, then the cities building
	// one.
	check();
	const int32_t type = row_at().type();
	const uint32_t types = rc::rd32(c.mem, globals::scenario_unit_types);
	const auto kin = [&](int32_t t) { return t == type || i32(rc::rd32(c.mem, types + u32(t) * 0x138 + 0xa0)) == type; };
	int32_t k = 0;
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const uint32_t at = units.object(id);
		if (!at) continue;
		const Unit u(c, at);
		// The owner as the player sees it: none for another's unit of hidden
		// nationality.
		const int32_t mine = me(c);
		const bool hidden = static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, at, {u32(civ3::biq::UnitType::hidden_nationality)})) != 0;
		const int32_t seen = hidden && mine != -1 && mine != 0 && mine != u.owner() ? 0 : u.owner();
		if (seen != p || !kin(u.type())) continue;
		if (p != me(c) && (u.owner() != shown(c, self) || !sees_shown(c, depth, self))) continue;
		if (k == column) {
			put(c, out_unit, at);
			put(c, out_city, 0);
			hides(at);
			return;
		}
		++k;
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() != u32(p)) continue;
		if (city.owner() != u32(me(c)) && !sees_inline(c, depth, city.owner())) continue;
		if (city.order().type() != City::unit || !kin(city.order().id())) continue;
		if (k == column) {
			put(c, out_unit, 0);
			put(c, out_city, at);
			return;
		}
		++k;
	}
	put(c, out_unit, 0);
	put(c, out_city, 0);
}

void military_advisor_row_hit(rc::Cpu& c, uint32_t self, uint32_t rect, int32_t x, int32_t, int32_t row, int32_t list, uint32_t out_unit,
                              uint32_t out_city) {
	constexpr uint32_t depth = 4;
	// The icon's column: one each 32 pixels from the row's left.
	int32_t k = 0;
	for (int32_t edge = i32(rc::rd32(c.mem, rect)) + 0x20; x > edge; edge += 0x20) ++k;
	const auto column = [&](uint32_t scrolls) { return u32(field(c, self, scrolls + 4 * u32(row)) + k); };
	switch (list) {
	case 0:
		method_at(c, depth, civ3_military_advisor_city_row_hit, self,
		          {u32(me(c)), u32(field(c, self, 0x35d8)), u32(row), column(0x3cd8), out_unit, out_city});
		return;
	case 1:
		method_at(c, depth, civ3_military_advisor_city_row_hit, self,
		          {u32(shown(c, self)), u32(field(c, self, 0x35dc)), u32(row), column(0x3cf0), out_unit, out_city});
		return;
	case 2:
		method_at(c, depth, civ3_military_advisor_type_row_hit, self,
		          {u32(me(c)), u32(field(c, self, 0x35c8)), u32(row), column(0x3d08), out_unit, out_city});
		return;
	case 3:
		method_at(c, depth, civ3_military_advisor_type_row_hit, self,
		          {u32(shown(c, self)), u32(field(c, self, 0x35cc)), u32(row), column(0x3d20), out_unit, out_city});
		return;
	default:
		return;
	}
}

void military_advisor_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t out_unit, uint32_t out_city) {
	constexpr uint32_t depth = 0x14;
	const auto rows_of = [&](uint32_t first, auto count, auto then) {
		for (int32_t r = 0; r < 6; ++r) {
			if (r >= count()) return then(-1);
			if (inside(c, self + first + 0x10 * u32(r), x, y)) return then(r);
		}
	};
	// The leaders' panel: the leader chosen, else the player's first.
	if (inside(c, self + 0x10018, x, y)) {
		if (const uint32_t leader = rc::rd32(c.mem, self + 0x5f0)) return put(c, out_unit, leader);
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const uint32_t at = units.object(id);
			if (!at) continue;
			if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_is_leader, at)) && Unit(c, at).owner() == me(c)) return put(c, out_unit, at);
		}
	}
	method_at(c, depth, civ3_military_advisor_panels_hit, self, {u32(x), u32(y), out_unit});
	if (rc::rd32(c.mem, out_unit)) return;
	const bool mine_by_city = rc::rd8(c.mem, self + 0x35f2) != 0, shown_by_city = rc::rd8(c.mem, self + 0x35f3) != 0;
	const auto city_rows = [&](uint32_t first, int32_t p, uint32_t page, bool see) {
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(c, self + first + 0x10 * u32(r), x, y)) continue;
			const uint32_t city = nth_city(c, p, field(c, self, page) + r);
			put(c, out_city, city && see ? city : 0);
			put(c, out_unit, 0);
			return;
		}
	};
	if (x < field(c, self, 0xfdc0)) {
		// The player's cities by city.
		if (mine_by_city) city_rows(0xfdb8, me(c), 0x35d8, true);
		return;
	}
	if (x < field(c, self, 0xfee0) && x >= field(c, self, 0xffe8)) {
		// The shown player's, where the player may see them.
		if (!shown_by_city) return;
		const int32_t q = shown(c, self);
		if (q != me(c) && !sees_inline(c, depth, q)) return;
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(c, self + 0xfed8 + 0x10 * u32(r), x, y)) continue;
			const int32_t p = shown(c, self);
			const uint32_t city = nth_city(c, p, field(c, self, 0x35dc) + r);
			const bool see = city && (p == me(c) || sees_inline(c, depth, p));
			put(c, out_city, see ? city : 0);
			put(c, out_unit, 0);
			return;
		}
		return;
	}
	const auto type_rows = [&](uint32_t first, uint32_t by_city_count, uint32_t by_type_count, bool by_city, int32_t list) {
		rows_of(first, [&] { return field(c, self, by_city ? by_city_count : by_type_count); }, [&](int32_t r) {
			if (r == -1) {
				put(c, out_city, 0);
				put(c, out_unit, 0);
				return;
			}
			method_at(c, depth, civ3_military_advisor_row_hit, self,
			          {self + first + 0x10 * u32(r), u32(x), u32(y), u32(r), u32(list), out_unit, out_city});
		});
	};
	if (x < field(c, self, 0xffe0)) {
		type_rows(0xfe18, 0x35e0, 0x35d0, mine_by_city, mine_by_city ? 0 : 2);
		return;
	}
	if (shown(c, self) <= 0) return;
	type_rows(0xff38, 0x35e4, 0x35d4, shown_by_city, shown_by_city ? 1 : 3);
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_sees, civ3::ui::military_advisor_sees);
CIV3_ADAPTER(military_advisor_taken_unit, civ3::ui::military_advisor_taken_unit);
CIV3_ADAPTER(military_advisor_lost_unit, civ3::ui::military_advisor_lost_unit);
CIV3_ADAPTER(military_advisor_panels_hit, civ3::ui::military_advisor_panels_hit);
CIV3_ADAPTER(military_advisor_city_row_hit, civ3::ui::military_advisor_city_row_hit);
CIV3_ADAPTER(military_advisor_type_row_hit, civ3::ui::military_advisor_type_row_hit);
CIV3_ADAPTER(military_advisor_row_hit, civ3::ui::military_advisor_row_hit);
CIV3_ADAPTER(military_advisor_hit, civ3::ui::military_advisor_hit);
