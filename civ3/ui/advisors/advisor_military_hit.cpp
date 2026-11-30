// The military advisor's hit test (civ3/include/civ3/ui/advisor_military.h):
// what is under the pointer, a unit or a city, on the leaders' panel, the
// bottom panels' rows of units taken and lost, and the lists' rows.

#include "civ3/game/scenario.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/game.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace military;

namespace {

int32_t shown(MilitaryAdvisor* self) { return self->shown_player; }

bool contact(int32_t q) { return (player(civ3::screen_player())->contact[q] & Player::military_map) != 0; }
bool spy(int32_t q) { return player(civ3::screen_player())->spy[q] != 0; }
int32_t race_of(int32_t q) { return player(q)->race; }
bool debug_called() {
	return static_cast<uint8_t>(civ3::game::has_debug_bit(&the_game(), 8)) != 0;
}
// The inline test of the other's military map or the debug bit.
bool sees_inline(int32_t q) { return debug_bit(8) || contact(q); }
// The shown player's units and cities that the player may see by its
// military map, a spy or the debug bit, as the lists' lookups test them.
bool sees_shown(MilitaryAdvisor* self) {
	const int32_t q = shown(self);
	return q == civ3::screen_player() || debug_called() || contact(q) || spy(shown(self));
}

// A rectangle's left, top, right and bottom hold the point.
bool inside(UiRect* rect, int32_t x, int32_t y) {
	return rect->left <= x && x <= rect->right && y <= rect->bottom && rect->top <= y;
}

// The `n`th city of player p, or none.
City* nth_city(int32_t p, int32_t n) {
	IdList* cities = &the_city_list();
	int32_t k = 0;
	for (int32_t id = 0, last = cities->last; id <= last; ++id) {
		City* at = civ3::cast<City*>(cities->object(id));
		if (!at || at->owner != static_cast<uint32_t>(p)) continue;
		if (k == n) return at;
		++k;
	}
	return nullptr;
}

// The unit or city hit, written where the caller asks for it.
template <class V> void put(gaddr<V*> out, V* v) { deref(out) = v; }
template <class V> void put(gaddr<V*> out, std::nullptr_t) { deref(out) = nullptr; }

} // namespace

bool military_advisor_sees(MilitaryAdvisor*, int32_t p) { return p == civ3::screen_player() || sees_inline(p); }

void military_advisor_taken_unit(MilitaryAdvisor* self, gaddr<Unit*> out, int32_t column, int32_t p) {
	IdList* units = &the_unit_list();
	int32_t n = 0;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* at = civ3::cast<Unit*>(units->object(id));
		if (!at) continue;
		Unit* u = at;
		// The player's units of another civilization's: taken.
		if (race_of(u->owner) == u->race) continue;
		if (u->owner != civ3::screen_player()) {
			const int32_t q = shown(self);
			if (u->owner != q) continue;
			if (q != civ3::screen_player() && !debug_called() && !contact(q) && !spy(shown(self))) continue;
		}
		if (u->owner == civ3::screen_player() && p == civ3::screen_player()) {
			if (n == self->panel_columns[0] + column) return put(out, at);
			++n;
		}
		if (u->owner == shown(self) && p == shown(self)) {
			if (n == self->panel_columns[2] + column) return put(out, at);
			++n;
		}
	}
}

void military_advisor_lost_unit(MilitaryAdvisor* self, gaddr<Unit*> out, int32_t column, int32_t p) {
	IdList* units = &the_unit_list();
	int32_t n = 0;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* at = civ3::cast<Unit*>(units->object(id));
		if (!at) continue;
		Unit* u = at;
		if (u->owner != civ3::screen_player()) {
			if (u->owner != shown(self)) continue;
			if (!civ3::ui::military_advisor_sees(self, shown(self)) &&
			    !spy(shown(self)))
				continue;
		}
		// Another's units of the player's civilization: lost to it.
		const int32_t race = u->race;
		if (race_of(u->owner) == race) continue;
		if (race == race_of(civ3::screen_player()) && p == civ3::screen_player()) {
			if (n == self->panel_columns[1] + column) return put(out, at);
			++n;
		}
		if (race == race_of(shown(self)) && p == shown(self)) {
			if (n == self->panel_columns[3] + column) return put(out, at);
			++n;
		}
	}
}

void military_advisor_panels_hit(MilitaryAdvisor* self, int32_t x, int32_t y, gaddr<Unit*> out) {
	// A taken panel's three columns of icons, and a lost panel's two.
	const auto taken_column = [&](UiRect* rect) {
		const int32_t left = rect->left;
		if (x < left + 0x12) return 0;
		if (left + 0x3c < x && x < left + 0x4e) return 1;
		if (left + 0x78 < x && x < left + 0x8a) return 2;
		return -1;
	};
	const auto panels = [&](UiRect* taken, UiRect* lost, auto player) {
		if (inside(taken, x, y))
			if (const int32_t k = taken_column(taken); k != -1)
				civ3::ui::military_advisor_taken_unit(self, out, k, player());
		if (inside(lost, x, y)) {
			if (x < lost->left + 0x12) civ3::ui::military_advisor_lost_unit(self, out, 0, player());
			if (lost->left + 0x3c < x && x < lost->left + 0x4e)
				civ3::ui::military_advisor_lost_unit(self, out, 1, player());
		}
	};
	panels(&self->capture_panels[0], &self->capture_panels[1], [&] { return civ3::screen_player(); });
	if (shown(self) < 1) return;
	panels(&self->capture_panels[2], &self->capture_panels[3], [&] { return shown(self); });
}

void military_advisor_city_row_hit(MilitaryAdvisor* self, int32_t p, int32_t page, int32_t row, int32_t column, gaddr<Unit*> out_unit, gaddr<City*> out_city) {
	int32_t row_slot_storage = row;
	put(out_unit, nullptr);
	put(out_city, nullptr);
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
	IdList* cities = &the_city_list();
	const int32_t target = page + row;
	int32_t n = 0;
	// With no slots in use the original's is the row's own value, which is 0
	// there: the target is then 0, and neither the page nor the row is below
	// 0.
	City* at = nullptr;
	for (int32_t id = 0, last = cities->last; id <= last; ++id) {
		at = civ3::cast<City*>(cities->object(id));
		if (!at || at->owner != static_cast<uint32_t>(p)) continue;
		if (n == target) break;
		++n;
	}
	if (n != target) {
		put(out_city, nullptr);
		put(out_unit, nullptr);
		return;
	}
	City* city = at;
	const int32_t x = city->x, y = city->y;
	int32_t k = 0;
	if (civ3::map::in_bounds(&the_map(), x, y)) {
		// The tile's units: each the player may see, the shown player's of
		// them where the player is not the screen's; a leader only in the
		// shown player's list. `next` is the row's argument slot, as the
		// original keeps it.
		Local<int32_t> next = civ3::local_view<int32_t>(row_slot_storage);
		const int32_t half = the_map().width >> 1;
		const uint32_t index = (static_cast<uint32_t>(half) * static_cast<uint32_t>(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		civ3::Tile* tile = civ3::map::tile(&the_map(), static_cast<int32_t>(index));
		TileUnits* list = &the_tile_units();
		IdList* units = &the_unit_list();
		const int32_t first = static_cast<int32_t>(static_cast<uint32_t>(tile->get_unit()));
		for (int32_t id = static_cast<int32_t>(static_cast<uint32_t>(civ3::tile_units::get(list, first, next.ptr()))); id != -1;) {
			if (Unit* u = civ3::cast<Unit*>(units->object(id))) {
				const bool leader = static_cast<uint8_t>(civ3::units::is_leader(u)) != 0;
				if ((!leader || p == shown(self)) &&
				    (p == civ3::screen_player() || (u->owner == shown(self) && sees_shown(self)))) {
					if (k == column) {
						put(out_unit, u);
						put(out_city, nullptr);
						return;
					}
					++k;
				}
			}
			const int32_t slot = next.get();
			if (list->slots && slot >= 0 && slot <= list->last) {
				civ3::TileUnitSlot* s = &list->slots[slot];
				next = s->next;
				id = s->unit;
			} else {
				next = -1;
				id = list->no_unit;
			}
		}
	}
	// Past its units, the unit it builds, where the player may see it.
	if (k == column && (city->owner == static_cast<uint32_t>(civ3::screen_player()) || sees_inline(city->owner)) && city->order.type == City::unit) {
		put(out_city, at);
		put(out_unit, nullptr);
		return;
	}
	put(out_city, nullptr);
	put(out_unit, nullptr);
}

void military_advisor_type_row_hit(MilitaryAdvisor* self, int32_t p, int32_t page, int32_t row, int32_t column, gaddr<Unit*> out_unit, gaddr<City*> out_city) {
	MilitaryAdvisor* screen = self;
	UnitRows* rows = p == civ3::screen_player() ? &screen->our_rows : &screen->shown_rows;
	const uint32_t i = static_cast<uint32_t>(page + row);
	const auto check = [&] {
		UnitRow* first = rows->first;
		if (!first || static_cast<uint32_t>(static_cast<int32_t>(rows->last - first)) <= i)
			civ3::game::unit_rows_out_of_range(rows);
	};
	const auto row_at = [&]() -> auto& { return rows->first[static_cast<int32_t>(i)]; };
	const auto hides = [&](Unit* unit) {
		if (civ3::ui::main_screen_hides_unit(&civ3::the_main_screen(), unit)) put(out_unit, nullptr);
	};
	// The list as made: the row's units by their place in it.
	if (rows->player == p && rows->listed) {
		if (rows->row_count <= static_cast<int32_t>(i)) {
			put(out_unit, nullptr);
			put(out_city, nullptr);
			return;
		}
		check();
		if (column < row_at().count) {
			if (static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(civ3::ui::unit_rows_size(rows)))) <= i) civ3::game::unit_rows_out_of_range(rows);
			const gaddr<int32_t> slot = civ3::game::int_vector_at(civ3::cast<civ3::biq::IntVector*>(&row_at()), static_cast<uint32_t>(column));
			IdList* units = &the_unit_list();
			Unit* unit = civ3::cast<Unit*>(units->object(deref(slot).get()));
			put(out_unit, unit);
			hides(unit);
			return;
		}
		put(out_unit, nullptr);
	}
	// Else the units of the row's type or its kin, then the cities building
	// one.
	check();
	const int32_t type = row_at().type;
	biq::UnitType* types = the_scenario().unit_types;
	const auto kin = [&](int32_t t) { return t == type || types[t].base_type == type; };
	int32_t k = 0;
	IdList* units = &the_unit_list();
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* at = civ3::cast<Unit*>(units->object(id));
		if (!at) continue;
		Unit* u = at;
		// The owner as the player sees it: none for another's unit of hidden
		// nationality.
		const int32_t mine = civ3::screen_player();
		const bool hidden = static_cast<uint8_t>(civ3::units::has_ability(at, civ3::biq::UnitType::hidden_nationality)) != 0;
		const int32_t seen = hidden && mine != -1 && mine != 0 && mine != u->owner ? 0 : u->owner;
		if (seen != p || !kin(u->type)) continue;
		if (p != civ3::screen_player() && (u->owner != shown(self) || !sees_shown(self))) continue;
		if (k == column) {
			put(out_unit, at);
			put(out_city, nullptr);
			hides(at);
			return;
		}
		++k;
	}
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* at = civ3::cast<City*>(cities->object(id));
		if (!at) continue;
		City* city = at;
		if (city->owner != static_cast<uint32_t>(p)) continue;
		if (city->owner != static_cast<uint32_t>(civ3::screen_player()) && !sees_inline(city->owner)) continue;
		if (city->order.type != City::unit || !kin(city->order.id)) continue;
		if (k == column) {
			put(out_unit, nullptr);
			put(out_city, at);
			return;
		}
		++k;
	}
	put(out_unit, nullptr);
	put(out_city, nullptr);
}

void military_advisor_row_hit(MilitaryAdvisor* self, UiRect* rect, int32_t x, int32_t, int32_t row, int32_t list, gaddr<Unit*> out_unit, gaddr<City*> out_city) {
	// The icon's column: one each 32 pixels from the row's left.
	int32_t k = 0;
	for (int32_t edge = rect->left + 0x20; x > edge; edge += 0x20) ++k;
	const auto column = [&](uint32_t list_index) { return static_cast<uint32_t>(self->row_columns[static_cast<int32_t>(list_index)][row] + k); };
	switch (list) {
	case 0:
		civ3::ui::military_advisor_city_row_hit(self, civ3::screen_player(), self->first_city_row[0], row, static_cast<int32_t>(column(0)), out_unit, out_city);
		return;
	case 1:
		civ3::ui::military_advisor_city_row_hit(self, shown(self), self->first_city_row[1], row, static_cast<int32_t>(column(1)), out_unit, out_city);
		return;
	case 2:
		civ3::ui::military_advisor_type_row_hit(self, civ3::screen_player(), self->first_type_row[0], row, static_cast<int32_t>(column(2)), out_unit, out_city);
		return;
	case 3:
		civ3::ui::military_advisor_type_row_hit(self, shown(self), self->first_type_row[1], row, static_cast<int32_t>(column(3)), out_unit, out_city);
		return;
	default:
		return;
	}
}

void military_advisor_hit(MilitaryAdvisor* self, int32_t x, int32_t y, gaddr<Unit*> out_unit,
                          gaddr<City*> out_city) {
	const auto rows_of = [&](UiRect (&rows)[6], auto count, auto then) {
		for (int32_t r = 0; r < 6; ++r) {
			if (r >= count()) return then(-1);
			if (inside(&rows[r], x, y)) return then(r);
		}
	};
	// The leaders' panel: the leader chosen, else the player's first.
	if (inside(&self->leaders_panel, x, y)) {
		if (Unit* leader = &*self->first_leader) return put(out_unit, leader);
		IdList* units = &the_unit_list();
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* at = civ3::cast<Unit*>(units->object(id));
			if (!at) continue;
			if (civ3::units::is_leader(at) && at->owner == civ3::screen_player()) return put(out_unit, at);
		}
	}
	civ3::ui::military_advisor_panels_hit(self, x, y, out_unit);
	if (deref(out_unit)) return;
	const bool mine_by_city = self->our_cities != 0, shown_by_city = self->shown_cities != 0;
	const auto city_rows = [&](UiRect (&rows)[6], int32_t p, int32_t& page, bool see) {
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(&rows[r], x, y)) continue;
			City* city = nth_city(p, page + r);
			put(out_city, city && see ? city : nullptr);
			put(out_unit, nullptr);
			return;
		}
	};
	if (x < self->our_city_names[0].right) {
		// The player's cities by city.
		if (mine_by_city) city_rows(self->our_city_names, civ3::screen_player(), self->first_city_row[0], true);
		return;
	}
	if (x < self->shown_city_names[0].right && x >= self->shown_heading.left) {
		// The shown player's, where the player may see them.
		if (!shown_by_city) return;
		const int32_t q = shown(self);
		if (q != civ3::screen_player() && !sees_inline(q)) return;
		for (int32_t r = 0; r < 6; ++r) {
			if (!inside(&self->shown_city_names[r], x, y)) continue;
			const int32_t p = shown(self);
			City* city = nth_city(p, self->first_city_row[1] + r);
			const bool see = city && (p == civ3::screen_player() || sees_inline(p));
			put(out_city, see ? city : nullptr);
			put(out_unit, nullptr);
			return;
		}
		return;
	}
	const auto type_rows = [&](UiRect (&rows)[6], int32_t& by_city_count, int32_t& by_type_count, bool by_city, int32_t list) {
		rows_of(rows, [&] { return (by_city ? by_city_count : by_type_count); }, [&](int32_t r) {
			if (r == -1) {
				put(out_city, nullptr);
				put(out_unit, nullptr);
				return;
			}
			civ3::ui::military_advisor_row_hit(self, &rows[r], x, y, r, list, out_unit, out_city);
		});
	};
	if (x < self->our_heading.right) {
		type_rows(self->our_unit_rows, self->city_row_count[0], self->type_row_count[0], mine_by_city, mine_by_city ? 0 : 2);
		return;
	}
	if (shown(self) <= 0) return;
	type_rows(self->shown_unit_rows, self->city_row_count[1], self->type_row_count[1], shown_by_city, shown_by_city ? 1 : 3);
}

} // namespace civ3::ui

