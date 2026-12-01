// An AI city's turn: the sale of the improvements that a better one replaces
// (its slot 0x14), and
// its defence, drafts, rushes and upgrades of its order (slot 0x18). The
// offsets that neighbor_offset gives, the walk of its tile's units and the
// order whose turns it asks for stay at the original's places below the
// entry esp, and the calls go below them.

#include "civ3/game/ai.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
namespace biq = civ3::biq;

bool strategy(civ3::GameState& rules_state, int32_t type, int32_t s) { return (civ3::scenario::unit_type(rules_state, type)->ai_strategies & civ3::bit(s)) != 0; }
biq::Government* government_of(civ3::GameState& rules_state, int32_t player) {
	return &rules_state.scenario.governments[civ3::player(rules_state, player)->government];
}

// Whether an improvement beats the best by production (0 for an obsolete
// one), then the lower maintenance, then the lower pollution.
bool beats(int32_t production, biq::Building* r, int32_t best_production, int32_t best_maintenance, int32_t best_pollution) {
	if (production != best_production) return production > best_production;
	if (r->maintenance != best_maintenance) return r->maintenance < best_maintenance;
	return r->pollution < best_pollution;
}

} // namespace

// Its slot 0x14: of the improvements of flag 0x2000 (production), the best
// it has only from elsewhere (a wonder's), and those it has itself and may
// lose that do no better sold.
void civ3::City::sell_replaced(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t count = rules_state.scenario.building_count;
	int32_t production = 0, maintenance = 0, pollution = 0;
	for (int32_t b = 0; b < count; ++b) {
		biq::Building* r = civ3::scenario::building(rules_state, b);
		if (!(r->flags & 0x2000) || !city->has_improvement(rules_state, b, true) || city->has_improvement(rules_state, b, false))
			continue;
		const int32_t p = city->improvement_obsolete(rules_state, b) ? 0 : r->production;
		if (!beats(p, r, production, maintenance, pollution)) continue;
		production = r->production, maintenance = r->maintenance, pollution = r->pollution;
	}
	for (int32_t b = 0; b < count; ++b) {
		biq::Building* r = civ3::scenario::building(rules_state, b);
		if (!(r->flags & 0x2000) || !static_cast<uint8_t>(city->has_unprotected_improvement(rules_state, b)))
			continue;
		const int32_t p = city->improvement_obsolete(rules_state, b) ? 0 : r->production;
		if (!beats(p, r, production, maintenance, pollution)) city->sell_improvement(rules_state, b, 1u);
	}
}

// Its slot 0x18. Where an enemy holds a tile of its landmass near it (within
// 80 tiles, 48 where it has a defender of filter 3): its units of strategy
// 19 may upgrade, it drafts while it lacks defenders, builds its best
// defender (or attacker where its landmass has few of strategy 0) unless
// it has twice its cost in shields and a unit of filter 6, rushes its order
// as the government's hurrying lets it, and lets its defenders and
// attackers upgrade. Then it rushes a unit that slot 0x68 asks for and
// builds the type its unit order upgrades to, and rushes an order that
// pays to rush, by the reason (city_hurry's argument) that it pays for.
void civ3::City::ai_manage(civ3::GameState& rules_state) {
	City* city = this;
	uint8_t ask_a_storage{};
	uint8_t ask_b_storage{};
	int32_t walk_storage{};

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	CityOrder order_storage{};
	CityOrder* order = &order_storage;
	int32_t ask_count_storage{};
	int32_t* const ask_count = &ask_count_storage;
	uint8_t* const ask_a = &ask_a_storage, *ask_b = &ask_b_storage;
	Map* map = &rules_state.scenario.map;
	const int32_t own = city->owner;
	const int16_t land = map->tile_at(rules_state, city->x, city->y)->get_landmass();
	const int32_t sea = city->largest_adjacent_sea(rules_state);
	const auto at = [&](uint32_t filter, int32_t a, int32_t b, int32_t d) {
		return map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, filter, a, b, d);
	};
	const auto wanted = [&] { return static_cast<int32_t>(city->defenders_wanted(rules_state)); };
	const auto turns = [&] {
		return city->order_turns(rules_state, order, true);
	};
	const auto hurry = [&](uint32_t reason) { city->hurry(rules_state, static_cast<int32_t>(reason)); };
	const auto read_order = [&] {
		order->type = city->order.type;
		order->id = city->order.id;
	};
	// Whether the government's hurrying by population (1) is held back by
	// the unhappiness that rushing left: `per` (or `with` where it has
	// entertainers) times the turns of unhappiness a citizen rushed leaves.
	const auto unrest = [&](int32_t with, int32_t per) {
		if (government_of(rules_state, own)->hurrying != 1) return false;
		const int32_t turns_left = city->rush_unhappy_turns;
		const int32_t penalty = rules_state.scenario.rules.hurry_turn_penalty;
		const int32_t entertainer = city->best_specialist(rules_state, 0);
		const bool has = static_cast<uint32_t>(city->specialists_of(rules_state, entertainer)) != 0;
		return turns_left >= (has ? with : per) * penalty;
	};
	// The units on its tile of a strategy, each told by its slot 0x44 that
	// it may upgrade.
	const auto upgrade = [&](int32_t s) {
		if (!map->in_bounds(int32_t{city->x}, int32_t{city->y})) return;
		IdList* units = &rules_state.unit_list;
		const units::Stack walk{&walk_storage};
		for (int32_t id = walk.first(rules_state, map->tile_at(rules_state, city->x, city->y)); id != -1;
		     id = walk.after(rules_state)) {
			Unit* u = find_unit(units, id);
			if (u && u->x == city->x && u->y == city->y && strategy(rules_state, u->type, s)) u->ai_upgrade(rules_state);
		}
	};

	bool threat = false;
	{
		const int32_t tiles = at(3, 1, -1, -1) != 0 ? 49 : 81;
		for (int32_t k = 1; k < tiles; ++k) {
			map::neighbor_offset(k, dx, dy);
			const int32_t x = map->wrap_x(int32_t{city->x} + (*dx));
			const int32_t y = map->wrap_y(int32_t{city->y} + (*dy));
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			if (map->tile_at(rules_state, x, y)->get_landmass() != land) continue;
			const int32_t holder = map::combat_occupier_at(rules_state, x, y, own, true);
			if (holder == -1) continue;
			const bool hostile = (rules_state.game.flags & 0x400) ? holder != own
			                                                   : civ3::player(rules_state, own)->at_war[holder] != 0;
			if (hostile && holder != 0) threat = true;
		}
	}
	upgrade(19);
	if (threat) {
		while (at(3, 1, -1, -1) < wanted()) {
			if (!city->can_draft(rules_state, nullptr)) break;
			if (!city->draft(rules_state)) break;
		}
		int32_t best = static_cast<int32_t>(city->best_defender(rules_state, 0, 1));
		if (best != -1) {
			const int32_t defenders = strategy(rules_state, best, 1) ? at(3, 1, -1, -1) : at(6, -1, 0, -1);
			bool build = defenders < wanted();
			if (!build) {
				const int32_t cities = civ3::player(rules_state, own)->cities_on_landmass[int32_t{land}];
				const int32_t attackers = static_cast<int32_t>(
				    static_cast<uint32_t>(civ3::player(rules_state, own)->strategy_units_on(rules_state, 0, int32_t{land})));
				if (attackers < cities * 2 + 1) {
					best = static_cast<int32_t>(city->best_attacker(rules_state));
					build = true;
				} else {
					build = defenders < wanted() + 1;
				}
			}
			if (build && best != -1) {
				const int32_t shields = city->shields;
				const int32_t cost = civ3::player(rules_state, own)->unit_cost(rules_state, best, false);
				if (shields < cost * 2 || at(6, -1, 0, -1) == 0) city->set_production(rules_state, int32_t{City::unit}, best, 0u);
			}
			bool rush = true;
			if (defenders >= wanted()) {
				if (city->shields <= 0) rush = false;
				else if (unrest(2, 8)) rush = false;
			}
			if (rush) {
				read_order();
				if (turns() > 1) hurry(1);
			}
		}
		upgrade(1);
		upgrade(0);
	}

	read_order();
	if (order->type == City::unit) {
		(*ask_count) = 0;
		(*ask_a) = 0;
		(*ask_b) = 0;
		if (static_cast<uint8_t>(city->flag_needs(rules_state, ask_count, ask_a, ask_b)) &&
		    turns() > 1 &&
		    city->counts_unit(rules_state, nullptr, order->id) != 0)
			hurry(2);
		const int32_t id = order->id;
		if (!civ3::scenario::unit_type(rules_state, id)->has_ability(0xf) ||
		    civ3::player(rules_state, own)->golden_age_end != -1)
			for (int32_t u = civ3::scenario::unit_type(rules_state, id)->upgrade_to; u != -1; u = civ3::scenario::unit_type(rules_state, u)->upgrade_to)
				if (city->can_build_unit(rules_state, u, true, 0, false)) {
					city->set_production(rules_state, int32_t{City::unit}, u, 0u);
					break;
				}
	}

	if (city->shields_toward_order() <= 0) return;
	if (unrest(1, 4)) return;
	read_order();
	const int32_t id = order->id;
	const int32_t type = order->type;
	if (type == City::improvement) {
		const auto r = [&] { return civ3::scenario::building(rules_state, order->id); };
		if ((r()->flags & 2) && civ3::player(rules_state, own)->war_count(rules_state, true) > 0 && turns() > 2) return hurry(8);
		if (r()->culture > 0 && city->culture_income == 0 && turns() > 2) return hurry(4);
		if (city->requires_improvement_to_grow(rules_state) == order->id && turns() > 3) return hurry(3);
		if ((r()->flags & 0x300000) &&
		    (!static_cast<uint8_t>(city->reaches_capital(rules_state)) ||
		     city->id == civ3::player(rules_state, own)->capital) &&
		    turns() > 3)
			return hurry(5);
		if (r()->culture > 0 && city->culture_income <= r()->culture * 2 && turns() > 4) return hurry(4);
		if (r()->happy > 0 && city->citizens_in_mood(2) > 0 && turns() > 4)
			return hurry(6);
		biq::Building* b = r();
		if (!(b->flags & 0x16) && !(b->flags & 0x3800500) && b->culture <= 0 && b->production <= 0 && b->happy <= 0) return;
		if (turns() <= 6) return;
		if (government_of(rules_state, own)->hurrying == 2) {
			Player* p = civ3::player(rules_state, own);
			int32_t reserve = civ3::player(rules_state, own)->city_count * 16;
			const int32_t wonders = p->count_wonders_with_small_flag(rules_state, 8, nullptr);
			if (wonders > 0) reserve = reserve + 1000 / wonders;
			if (p->gold_rest + p->gold_key <= reserve) return;
		}
		return hurry(0);
	}
	if (type != City::unit) return;
	if (strategy(rules_state, id, 0) || strategy(rules_state, id, 1)) {
		const int32_t best = static_cast<int32_t>(city->best_defender(rules_state, 0, 0));
		if (best != order->id && best != -1) return;
		const int32_t defenders = at(3, 1, -1, -1);
		if (defenders >= wanted()) return;
		if (turns() > (defenders <= 0 ? 1 : 4)) hurry(1);
		return;
	}
	if (strategy(rules_state, id, 10)) {
		if (sea != map->largest_sea) return;
		IdList* units = &rules_state.unit_list;
		if (units->last >= 0) {
			int32_t ships = 0;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* u = find_unit(units, i);
				if (!u || u->owner != own || !strategy(rules_state, u->type, 10)) continue;
				const int32_t there = map->largest_sea;
				if (static_cast<int32_t>(u->adjacent_sea(rules_state)) == there) ++ships;
			}
			if (ships != 0) return;
		}
		if (turns() > 2) hurry(7);
		return;
	}
	if (!strategy(rules_state, id, 8) || sea != map->largest_sea) return;
	Player* p = civ3::player(rules_state, own);
	const int32_t ships = p->units_of_strategy_on(rules_state, 0xb, sea) + p->units_of_strategy_on(rules_state, 10, sea);
	if (ships > 0 && turns() > 1) hurry(0);
}

