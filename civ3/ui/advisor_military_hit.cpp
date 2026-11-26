// The military advisor's hit test (civ3/include/civ3/ui/advisor_military.h):
// what is under the pointer, a unit or a city, on the leaders' panel, the
// bottom panels' rows of units taken and lost, and the lists' rows.

#include "civ3/game/scenario.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/game/game.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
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

int32_t shown(rc::Cpu&, MilitaryAdvisor self) { return self.shown_player().get(); }

bool contact(rc::Cpu& c, int32_t q) { return (player(c, me(c)).contact()[u32(q)] & Player::military_map) != 0; }
bool spy(rc::Cpu& c, int32_t q) { return player(c, me(c)).spy()[u32(q)].get() != 0; }
int32_t race_of(rc::Cpu& c, int32_t q) { return player(c, q).race().get(); }
bool debug_called(rc::Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::game::has_debug_bit>(c, depth, the_game(c),
		8)) != 0;
}
// The inline test of the other's military map or the debug bit.
bool sees_inline(rc::Cpu& c, uint32_t depth, int32_t q) { return debug_bit(c, depth, 8) || contact(c, q); }
// The shown player's units and cities that the player may see by its
// military map, a spy or the debug bit, as the lists' lookups test them.
bool sees_shown(rc::Cpu& c, uint32_t depth, MilitaryAdvisor self) {
	const int32_t q = shown(c, self);
	return q == me(c) || debug_called(c, depth) || contact(c, q) || spy(c, shown(c, self));
}

// A rectangle's left, top, right and bottom hold the point.
bool inside(UiRect rect, int32_t x, int32_t y) {
	return rect.left() <= x && x <= rect.right() && y <= rect.bottom() && rect.top() <= y;
}

// The `n`th city of player p, or none.
City nth_city(rc::Cpu& c, int32_t p, int32_t n) {
	const IdList cities = the_city_list(c);
	int32_t k = 0;
	for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
		const City at = cities.at_address<City>(cities.object(id));
		if (!at || at.owner() != u32(p)) continue;
		if (k == n) return at;
		++k;
	}
	return City::none(c);
}

// The unit or city hit, written where the caller asks for it.
template <class V> void put(rc::Cpu& c, gaddr<gaddr<V>> out, V v) { deref(c, out) = v; }
template <class V> void put(rc::Cpu& c, gaddr<gaddr<V>> out, std::nullptr_t) { deref(c, out) = nullptr; }

} // namespace

bool military_advisor_sees(rc::Cpu& c, MilitaryAdvisor, int32_t p) { return p == me(c) || sees_inline(c, 4, p); }

void military_advisor_taken_unit(rc::Cpu& c, MilitaryAdvisor self, gaddr<gaddr<Unit>> out, int32_t column, int32_t p) {
	constexpr uint32_t depth = 0x18;
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit at = units.at_address<Unit>(units.object(id));
		if (!at) continue;
		const Unit u = at;
		// The player's units of another civilization's: taken.
		if (race_of(c, u.owner()) == u.race()) continue;
		if (u.owner() != me(c)) {
			const int32_t q = shown(c, self);
			if (u.owner() != q) continue;
			if (q != me(c) && !debug_called(c, depth) && !contact(c, q) && !spy(c, shown(c, self))) continue;
		}
		if (u.owner() == me(c) && p == me(c)) {
			if (n == self.panel_columns()[0].get() + column) return put(c, out, at);
			++n;
		}
		if (u.owner() == shown(c, self) && p == shown(c, self)) {
			if (n == self.panel_columns()[2].get() + column) return put(c, out, at);
			++n;
		}
	}
}

void military_advisor_lost_unit(rc::Cpu& c, MilitaryAdvisor self, gaddr<gaddr<Unit>> out, int32_t column, int32_t p) {
	constexpr uint32_t depth = 0x14;
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit at = units.at_address<Unit>(units.object(id));
		if (!at) continue;
		const Unit u = at;
		if (u.owner() != me(c)) {
			if (u.owner() != shown(c, self)) continue;
			if (!civ3::direct_at<civ3::ui::military_advisor_sees>(c, depth, self,
				shown(c, self)) &&
			    !spy(c, shown(c, self)))
				continue;
		}
		// Another's units of the player's civilization: lost to it.
		const int32_t race = u.race();
		if (race_of(c, u.owner()) == race) continue;
		if (race == race_of(c, me(c)) && p == me(c)) {
			if (n == self.panel_columns()[1].get() + column) return put(c, out, at);
			++n;
		}
		if (race == race_of(c, shown(c, self)) && p == shown(c, self)) {
			if (n == self.panel_columns()[3].get() + column) return put(c, out, at);
			++n;
		}
	}
}

void military_advisor_panels_hit(rc::Cpu& c, MilitaryAdvisor self, int32_t x, int32_t y, gaddr<gaddr<Unit>> out) {
	constexpr uint32_t depth = 0x8;
	// A taken panel's three columns of icons, and a lost panel's two.
	const auto taken_column = [&](UiRect rect) {
		const int32_t left = rect.left();
		if (x < left + 0x12) return 0;
		if (left + 0x3c < x && x < left + 0x4e) return 1;
		if (left + 0x78 < x && x < left + 0x8a) return 2;
		return -1;
	};
	const auto panels = [&](UiRect taken, UiRect lost, auto player) {
		if (inside(taken, x, y))
			if (const int32_t k = taken_column(taken); k != -1)
				(civ3::direct_at<civ3::ui::military_advisor_taken_unit>(c, depth, self, out, k, player()), civ3::previous_result(c));
		if (inside(lost, x, y)) {
			if (x < lost.left().get() + 0x12) civ3::direct_at<civ3::ui::military_advisor_lost_unit>(c, depth,
				self, out, 0, player());
			if (lost.left().get() + 0x3c < x && x < lost.left().get() + 0x4e)
				(civ3::direct_at<civ3::ui::military_advisor_lost_unit>(c, depth, self, out, 1, player()), civ3::previous_result(c));
		}
	};
	panels(self.capture_panels()[0], self.capture_panels()[1], [&] { return me(c); });
	if (shown(c, self) < 1) return;
	panels(self.capture_panels()[2], self.capture_panels()[3], [&] { return shown(c, self); });
}

void military_advisor_city_row_hit(rc::Cpu& c, MilitaryAdvisor self, int32_t p, int32_t page, int32_t row, int32_t column,
                                   gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city) {
	constexpr uint32_t depth = 0x14;
	put(c, out_unit, nullptr);
	put(c, out_city, nullptr);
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
	// With no slots in use the original's is the row's own value, which is 0
	// there: the target is then 0, and neither the page nor the row is below
	// 0.
	City at = City::none(c);
	for (int32_t id = 0, last = cities.last(); id <= last; ++id) {
		at = cities.at_address<City>(cities.object(id));
		if (!at || at.owner() != u32(p)) continue;
		if (n == target) break;
		++n;
	}
	if (n != target) {
		put(c, out_city, nullptr);
		put(c, out_unit, nullptr);
		return;
	}
	const City city = at;
	const int32_t x = city.x(), y = city.y();
	int32_t k = 0;
	if (civ3::direct_at<civ3::map::in_bounds>(c, depth, the_map(c), x, y)) {
		// The tile's units: each the player may see, the shown player's of
		// them where the player is not the screen's; a leader only in the
		// shown player's list. `next` is the row's argument slot, as the
		// original keeps it.
		Local<int32_t> next = Frame(c).arg<int32_t>(2);
		const int32_t half = the_map(c).width().get() >> 1;
		const uint32_t index = (u32(half) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		const civ3::Tile tile = civ3::direct_at<civ3::map::tile>(c, depth, the_map(c),
			static_cast<int32_t>(index));
		const TileUnits list = the_tile_units(c);
		const IdList units = the_unit_list(c);
		const int32_t first = i32(static_cast<uint32_t>(tile.get_unit_at(c, depth + 4)));
		for (int32_t id = i32(static_cast<uint32_t>(civ3::direct_at<civ3::tile_units::get>(c, depth, list, first,
			next.ptr()))); id != -1;) {
			if (const Unit u = units.at_address<Unit>(units.object(id))) {
				const bool leader = static_cast<uint8_t>(civ3::direct_at<civ3::units::is_leader>(c, depth,
					u)) != 0;
				if ((!leader || p == shown(c, self)) &&
				    (p == me(c) || (u.owner() == shown(c, self) && sees_shown(c, depth, self)))) {
					if (k == column) {
						put(c, out_unit, u);
						put(c, out_city, nullptr);
						return;
					}
					++k;
				}
			}
			const int32_t slot = next.get();
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				const civ3::TileUnitSlot s = list.slots()[u32(slot)];
				next = s.next().get();
				id = s.unit();
			} else {
				next = -1;
				id = list.no_unit();
			}
		}
	}
	// Past its units, the unit it builds, where the player may see it.
	if (k == column && (city.owner() == u32(me(c)) || sees_inline(c, depth, city.owner())) && city.order().type() == City::unit) {
		put(c, out_city, at);
		put(c, out_unit, nullptr);
		return;
	}
	put(c, out_city, nullptr);
	put(c, out_unit, nullptr);
}

void military_advisor_type_row_hit(rc::Cpu& c, MilitaryAdvisor self, int32_t p, int32_t page, int32_t row, int32_t column,
                                   gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city) {
	constexpr uint32_t depth = 0x14;
	const MilitaryAdvisor screen = self;
	const UnitRows rows = p == me(c) ? screen.our_rows() : screen.shown_rows();
	const uint32_t i = u32(page + row);
	const auto check = [&] {
		const gaddr<UnitRow> first = rows.first().get();
		if (!first || u32(rows.last().get().elements_since(first)) <= i)
			civ3::direct_at<civ3::game::unit_rows_out_of_range>(c, depth, rows.ptr());
	};
	const auto row_at = [&] { return rows.first()[i]; };
	const auto hides = [&](Unit unit) {
		if (civ3::direct_at<civ3::ui::main_screen_hides_unit>(c, depth,
			civ3::the_main_screen(c), unit)) put(c, out_unit, nullptr);
	};
	// The list as made: the row's units by their place in it.
	if (rows.player() == p && rows.listed()) {
		if (rows.row_count() <= i32(i)) {
			put(c, out_unit, nullptr);
			put(c, out_city, nullptr);
			return;
		}
		check();
		if (column < row_at().count()) {
			if (u32(i32(static_cast<uint32_t>(civ3::direct_at<civ3::ui::unit_rows_size>(c, depth, rows)))) <= i) civ3::direct_at<civ3::game::unit_rows_out_of_range>(c,
				depth, rows.ptr());
			// The row's vector<int> holds the units' pointers.
			const gaddr<int32_t> slot = civ3::direct_at<civ3::game::int_vector_at>(c, depth,
				row_at().as<civ3::biq::IntVector>(), u32(column));
			const Unit unit = *deref(c, slot.as<gaddr<Unit>>());
			put(c, out_unit, unit);
			hides(unit);
			return;
		}
		put(c, out_unit, nullptr);
	}
	// Else the units of the row's type or its kin, then the cities building
	// one.
	check();
	const int32_t type = row_at().type();
	const Ptr<biq::UnitType> types = the_scenario(c).unit_types();
	const auto kin = [&](int32_t t) { return t == type || types[u32(t)].base_type() == type; };
	int32_t k = 0;
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit at = units.at_address<Unit>(units.object(id));
		if (!at) continue;
		const Unit u = at;
		// The owner as the player sees it: none for another's unit of hidden
		// nationality.
		const int32_t mine = me(c);
		const bool hidden = static_cast<uint8_t>(civ3::direct_at<civ3::units::has_ability>(c, depth,
			at, civ3::biq::UnitType::hidden_nationality)) != 0;
		const int32_t seen = hidden && mine != -1 && mine != 0 && mine != u.owner() ? 0 : u.owner();
		if (seen != p || !kin(u.type())) continue;
		if (p != me(c) && (u.owner() != shown(c, self) || !sees_shown(c, depth, self))) continue;
		if (k == column) {
			put(c, out_unit, at);
			put(c, out_city, nullptr);
			hides(at);
			return;
		}
		++k;
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City at = cities.at_address<City>(cities.object(id));
		if (!at) continue;
		const City city = at;
		if (city.owner() != u32(p)) continue;
		if (city.owner() != u32(me(c)) && !sees_inline(c, depth, city.owner())) continue;
		if (city.order().type() != City::unit || !kin(city.order().id())) continue;
		if (k == column) {
			put(c, out_unit, nullptr);
			put(c, out_city, at);
			return;
		}
		++k;
	}
	put(c, out_unit, nullptr);
	put(c, out_city, nullptr);
}

void military_advisor_row_hit(rc::Cpu& c, MilitaryAdvisor self, UiRect rect, int32_t x, int32_t, int32_t row, int32_t list,
                              gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city) {
	constexpr uint32_t depth = 4;
	// The icon's column: one each 32 pixels from the row's left.
	int32_t k = 0;
	for (int32_t edge = rect.left().get() + 0x20; x > edge; edge += 0x20) ++k;
	const auto column = [&](uint32_t list_index) { return u32(self.row_columns()[list_index][u32(row)].get() + k); };
	switch (list) {
	case 0:
		(civ3::direct_at<civ3::ui::military_advisor_city_row_hit>(c, depth, self, me(c), self.first_city_row()[0].get(), row,
			static_cast<int32_t>(column(0)), out_unit, out_city), civ3::previous_result(c));
		return;
	case 1:
		(civ3::direct_at<civ3::ui::military_advisor_city_row_hit>(c, depth, self, shown(c, self),
			self.first_city_row()[1].get(), row, static_cast<int32_t>(column(1)), out_unit, out_city), civ3::previous_result(c));
		return;
	case 2:
		(civ3::direct_at<civ3::ui::military_advisor_type_row_hit>(c, depth, self, me(c), self.first_type_row()[0].get(), row,
			static_cast<int32_t>(column(2)), out_unit, out_city), civ3::previous_result(c));
		return;
	case 3:
		(civ3::direct_at<civ3::ui::military_advisor_type_row_hit>(c, depth, self, shown(c, self),
			self.first_type_row()[1].get(), row, static_cast<int32_t>(column(3)), out_unit, out_city), civ3::previous_result(c));
		return;
	default:
		return;
	}
}

void military_advisor_hit(rc::Cpu& c, MilitaryAdvisor self, int32_t x, int32_t y, gaddr<gaddr<Unit>> out_unit,
                          gaddr<gaddr<City>> out_city) {
	constexpr uint32_t depth = 0x14;
	const auto rows_of = [&](const Array<UiRect, 6>& rows, auto count, auto then) {
		for (int32_t r = 0; r < 6; ++r) {
			if (r >= count()) return then(-1);
			if (inside(rows[u32(r)], x, y)) return then(r);
		}
	};
	// The leaders' panel: the leader chosen, else the player's first.
	if (inside(self.leaders_panel(), x, y)) {
		if (const Unit leader = *self.first_leader()) return put(c, out_unit, leader);
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit at = units.at_address<Unit>(units.object(id));
			if (!at) continue;
			if (civ3::direct_at<civ3::units::is_leader>(c, depth, at) && at.owner() == me(c)) return put(c, out_unit, at);
		}
	}
	civ3::direct_at<civ3::ui::military_advisor_panels_hit>(c, depth, self, x, y, out_unit);
	if (deref(c, out_unit)) return;
	const bool mine_by_city = self.our_cities().get() != 0, shown_by_city = self.shown_cities().get() != 0;
	const auto city_rows = [&](const Array<UiRect, 6>& rows, int32_t p, Field<int32_t> page, bool see) {
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(rows[u32(r)], x, y)) continue;
			const City city = nth_city(c, p, page.get() + r);
			put(c, out_city, city && see ? city : City::none(c));
			put(c, out_unit, nullptr);
			return;
		}
	};
	if (x < self.our_city_names()[0].right().get()) {
		// The player's cities by city.
		if (mine_by_city) city_rows(self.our_city_names(), me(c), self.first_city_row()[0], true);
		return;
	}
	if (x < self.shown_city_names()[0].right().get() && x >= self.shown_heading().left().get()) {
		// The shown player's, where the player may see them.
		if (!shown_by_city) return;
		const int32_t q = shown(c, self);
		if (q != me(c) && !sees_inline(c, depth, q)) return;
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(self.shown_city_names()[u32(r)], x, y)) continue;
			const int32_t p = shown(c, self);
			const City city = nth_city(c, p, self.first_city_row()[1].get() + r);
			const bool see = city && (p == me(c) || sees_inline(c, depth, p));
			put(c, out_city, see ? city : City::none(c));
			put(c, out_unit, nullptr);
			return;
		}
		return;
	}
	const auto type_rows = [&](const Array<UiRect, 6>& rows, Field<int32_t> by_city_count, Field<int32_t> by_type_count, bool by_city, int32_t list) {
		rows_of(rows, [&] { return (by_city ? by_city_count : by_type_count).get(); }, [&](int32_t r) {
			if (r == -1) {
				put(c, out_city, nullptr);
				put(c, out_unit, nullptr);
				return;
			}
			civ3::direct_at<civ3::ui::military_advisor_row_hit>(c, depth, self, rows[u32(r)], x, y,
				r, list, out_unit, out_city);
		});
	};
	if (x < self.our_heading().right().get()) {
		type_rows(self.our_unit_rows(), self.city_row_count()[0], self.type_row_count()[0], mine_by_city, mine_by_city ? 0 : 2);
		return;
	}
	if (shown(c, self) <= 0) return;
	type_rows(self.shown_unit_rows(), self.city_row_count()[1], self.type_row_count()[1], shown_by_city, shown_by_city ? 1 : 3);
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
