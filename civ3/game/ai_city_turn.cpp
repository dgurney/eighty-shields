// An AI city's turn (#216): the
// sale of the improvements that a better one replaces (its slot 0x14), and
// its defence, drafts, rushes and upgrades of its order (slot 0x18). The
// offsets that neighbor_offset gives, the walk of its tile's units and the
// order whose turns it asks for stay at the original's places below the
// entry esp, and the calls go below them.

#include "civ3/guest/bytes.h"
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
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"

CIV3_HAND_WRITTEN(city_largest_adjacent_sea);
CIV3_HAND_WRITTEN(city_has_unprotected_improvement);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(city_draft);
CIV3_HAND_WRITTEN(city_hurry);
CIV3_HAND_WRITTEN(city_order_turns);
CIV3_HAND_WRITTEN(city_shields_toward_order);
CIV3_HAND_WRITTEN(city_citizens_in_mood);
CIV3_HAND_WRITTEN(city_reaches_capital);
CIV3_HAND_WRITTEN(best_specialist);
CIV3_HAND_WRITTEN(city_specialists_of);
CIV3_HAND_WRITTEN(player_strategy_units_on);
CIV3_HAND_WRITTEN(player_unit_cost);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;


uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
Player player_at(int32_t q, const Cpu& c) { return civ3::player(c, u32(q)); }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
biq::UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
biq::Building building(const Cpu& c, int32_t b) { return civ3::the_scenario(c).buildings()[u32(b)]; }
bool strategy(const Cpu& c, int32_t type, int32_t s) { return (type_of(c, type).ai_strategies() & bit(s)) != 0; }
biq::Government government_of(const Cpu& c, int32_t player) {
	return civ3::the_scenario(c).governments()[u32(civ3::player(c, u32(player)).government())];
}

// Whether an improvement beats the best by production (0 for an obsolete
// one), then the lower maintenance, then the lower pollution.
bool beats(int32_t production, biq::Building r, int32_t best_production, int32_t best_maintenance, int32_t best_pollution) {
	if (production != best_production) return production > best_production;
	if (r.maintenance() != best_maintenance) return r.maintenance() < best_maintenance;
	return r.pollution() < best_pollution;
}

} // namespace

namespace civ3::cities {

// Its slot 0x14: of the improvements of flag 0x2000 (production), the best
// it has only from elsewhere (a wonder's), and those it has itself and may
// lose that do no better sold.
void sell_replaced(Cpu& c, City city) {
	const int32_t count = civ3::the_scenario(c).building_count();
	int32_t production = 0, maintenance = 0, pollution = 0;
	for (int32_t b = 0; b < count; ++b) {
		const biq::Building r = building(c, b);
		if (!(r.flags() & 0x2000) || !direct<has_improvement>(c, city, b, true) || direct<has_improvement>(c, city, b, false))
			continue;
		const int32_t p = direct<improvement_obsolete>(c, city, b) ? 0 : r.production();
		if (!beats(p, r, production, maintenance, pollution)) continue;
		production = r.production(), maintenance = r.maintenance(), pollution = r.pollution();
	}
	for (int32_t b = 0; b < count; ++b) {
		const biq::Building r = building(c, b);
		if (!(r.flags() & 0x2000) || !static_cast<uint8_t>(civ3::direct<civ3::cities::has_unprotected_improvement>(c,
			city, b)))
			continue;
		const int32_t p = direct<improvement_obsolete>(c, city, b) ? 0 : r.production();
		if (!beats(p, r, production, maintenance, pollution)) direct<sell_improvement>(c, city, b, 1u);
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
void ai_manage(Cpu& c, City city) {
	civ3::storage_t<uint8_t> ask_a_storage{};
	civ3::storage_t<uint8_t> ask_b_storage{};
	civ3::storage_t<int32_t> walk_storage{};
	constexpr uint32_t depth = 0x38;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	CityOrderLayout order_storage{};
	const CityOrder order = local_view<CityOrder>(order_storage);
	civ3::storage_t<int32_t> ask_count_storage{};
	const gaddr<int32_t> ask_count = civ3::local_view<int32_t>(ask_count_storage).ptr();
	const gaddr<uint8_t> ask_a = civ3::local_view<uint8_t>(ask_a_storage).ptr(), ask_b = civ3::local_view<uint8_t>(ask_b_storage).ptr();
	const Map map = the_map(c);
	const int32_t own = city.owner();
	const int16_t land = direct_at<map::tile>(c, depth, map, index_of(map, city.x(), city.y())).get_landmass(c);
	const int32_t sea = civ3::direct_at<civ3::cities::largest_adjacent_sea>(c, depth,
		city);
	const auto at = [&](uint32_t filter, int32_t a, int32_t b, int32_t d) {
		return direct_at<map::count_units_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}, filter, a, b, d);
	};
	const auto wanted = [&] { return static_cast<int32_t>(city.defenders_wanted_at(c, depth)); };
	const auto turns = [&] {
		return civ3::direct_at<civ3::cities::order_turns>(c, depth, city,
			order.ptr(), true);
	};
	const auto hurry = [&](uint32_t reason) { civ3::direct_at<civ3::cities::hurry>(c, depth,
		city, static_cast<int32_t>(reason)); };
	const auto read_order = [&] {
		order.type() = city.order().type();
		order.id() = city.order().id();
	};
	// Whether the government's hurrying by population (1) is held back by
	// the unhappiness that rushing left: `per` (or `with` where it has
	// entertainers) times the turns of unhappiness a citizen rushed leaves.
	const auto unrest = [&](int32_t with, int32_t per) {
		if (government_of(c, own).hurrying() != 1) return false;
		const int32_t turns_left = city.rush_unhappy_turns();
		const int32_t penalty = civ3::the_scenario(c).rules().hurry_turn_penalty();
		const int32_t entertainer = civ3::direct_at<civ3::cities::best_specialist>(c, depth,
			city, 0);
		const bool has = static_cast<uint32_t>(civ3::direct_at<civ3::cities::specialists_of>(c, depth, city,
			entertainer)) != 0;
		return turns_left >= times(has ? with : per, penalty);
	};
	// The units on its tile of a strategy, each told by its slot 0x44 that
	// it may upgrade.
	const auto upgrade = [&](int32_t s) {
		if (!direct_at<map::in_bounds>(c, depth, map, int32_t{city.x()}, int32_t{city.y()})) return;
		const IdList units = the_unit_list(c);
		const units::Stack walk{c, civ3::local_view<int32_t>(walk_storage).ptr()};
		for (int32_t id = walk.first(direct_at<map::tile>(c, depth, map, index_of(map, city.x(), city.y())), depth); id != -1;
		     id = walk.after()) {
			const Unit u = find_unit(units, id);
			if (u && u.x() == city.x() && u.y() == city.y() && strategy(c, u.type(), s)) u.ai_upgrade_at(c, depth);
		}
	};

	bool threat = false;
	{
		const int32_t tiles = at(3, 1, -1, -1) != 0 ? 49 : 81;
		for (int32_t k = 1; k < tiles; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			if (direct_at<map::tile>(c, depth, map, index_of(map, x, y)).get_landmass(c) != land) continue;
			const int32_t holder = direct_at<map::combat_occupier_at>(c, depth, x, y, own, true);
			if (holder == -1) continue;
			const bool hostile = (the_game(c).flags() & 0x400) ? holder != own
			                                                   : civ3::player(c, u32(own)).at_war()[u32(holder)] != 0;
			if (hostile && holder != 0) threat = true;
		}
	}
	upgrade(19);
	if (threat) {
		while (at(3, 1, -1, -1) < wanted()) {
			if (!civ3::direct_at<civ3::cities::can_draft>(c, depth, city,
				civ3::Citizen(c, 0))) break;
			if (!civ3::direct_at<civ3::cities::draft>(c, depth, city)) break;
		}
		int32_t best = static_cast<int32_t>(city.best_defender_at(c, depth, 0, 1));
		if (best != -1) {
			const int32_t defenders = strategy(c, best, 1) ? at(3, 1, -1, -1) : at(6, -1, 0, -1);
			bool build = defenders < wanted();
			if (!build) {
				const int32_t cities = civ3::player(c, u32(own)).cities_on_landmass()[u32(int32_t{land})];
				const int32_t attackers = static_cast<int32_t>(
				    static_cast<uint32_t>(civ3::direct_at<civ3::players::strategy_units_on>(c, depth,
				        player_at(own, c), 0, int32_t{land})));
				if (attackers < plus(times(cities, 2), 1)) {
					best = static_cast<int32_t>(city.best_attacker_at(c, depth));
					build = true;
				} else {
					build = defenders < plus(wanted(), 1);
				}
			}
			if (build && best != -1) {
				const int32_t shields = city.shields();
				const int32_t cost = civ3::direct_at<civ3::players::unit_cost>(c, depth,
					player_at(own, c), best, false);
				if (shields < times(cost, 2) || at(6, -1, 0, -1) == 0) direct_at<set_production>(c, depth, city, int32_t{City::unit}, best, 0u);
			}
			bool rush = true;
			if (defenders >= wanted()) {
				if (city.shields() <= 0) rush = false;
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
	if (order.type() == City::unit) {
		civ3::deref(c, ask_count) = 0;
		civ3::deref(c, ask_a) = 0;
		civ3::deref(c, ask_b) = 0;
		if (static_cast<uint8_t>(city.flag_needs_at(c, depth, ask_count, ask_a, ask_b)) &&
		    turns() > 1 &&
		    city.counts_unit_at(c, depth, Unit::none(c), order.id().get()) != 0)
			hurry(2);
		const int32_t id = order.id();
		if (!direct_at<biq::unit_type::has_ability>(c, depth, type_of(c, id), 0xf) ||
		    civ3::player(c, u32(own)).golden_age_end() != -1)
			for (int32_t u = type_of(c, id).upgrade_to(); u != -1; u = type_of(c, u).upgrade_to())
				if (direct_at<can_build_unit>(c, depth, city, u, true, 0, false)) {
					direct_at<set_production>(c, depth, city, int32_t{City::unit}, u, 0u);
					break;
				}
	}

	if (civ3::direct_at<civ3::cities::shields_toward_order>(c, depth, city) <= 0) return;
	if (unrest(1, 4)) return;
	read_order();
	const int32_t id = order.id();
	const int32_t type = order.type();
	if (type == City::improvement) {
		const auto r = [&] { return building(c, order.id()); };
		if ((r().flags() & 2) && direct_at<players::war_count>(c, depth, player_at(own, c), true) > 0 && turns() > 2) return hurry(8);
		if (r().culture() > 0 && city.culture_income() == 0 && turns() > 2) return hurry(4);
		if (direct_at<requires_improvement_to_grow>(c, depth, city) == order.id() && turns() > 3) return hurry(3);
		if ((r().flags() & 0x300000) &&
		    (!static_cast<uint8_t>(civ3::direct_at<civ3::cities::reaches_capital>(c, depth,
		        city)) ||
		     city.id() == civ3::player(c, u32(own)).capital()) &&
		    turns() > 3)
			return hurry(5);
		if (r().culture() > 0 && city.culture_income() <= times(r().culture(), 2) && turns() > 4) return hurry(4);
		if (r().happy() > 0 && civ3::direct_at<civ3::cities::citizens_in_mood>(c, depth,
			city, 2) > 0 && turns() > 4)
			return hurry(6);
		const biq::Building b = r();
		if (!(b.flags() & 0x16) && !(b.flags() & 0x3800500) && b.culture() <= 0 && b.production() <= 0 && b.happy() <= 0) return;
		if (turns() <= 6) return;
		if (government_of(c, own).hurrying() == 2) {
			const Player p = player_at(own, c);
			int32_t reserve = times(civ3::player(c, u32(own)).city_count(), 16);
			const int32_t wonders = direct_at<players::count_wonders_with_small_flag>(c, depth, p, 8, City{c, 0});
			if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
			if (plus(p.gold_rest(), p.gold_key()) <= reserve) return;
		}
		return hurry(0);
	}
	if (type != City::unit) return;
	if (strategy(c, id, 0) || strategy(c, id, 1)) {
		const int32_t best = static_cast<int32_t>(city.best_defender_at(c, depth, 0, 0));
		if (best != order.id() && best != -1) return;
		const int32_t defenders = at(3, 1, -1, -1);
		if (defenders >= wanted()) return;
		if (turns() > (defenders <= 0 ? 1 : 4)) hurry(1);
		return;
	}
	if (strategy(c, id, 10)) {
		if (sea != map.largest_sea()) return;
		const IdList units = the_unit_list(c);
		if (units.last() >= 0) {
			int32_t ships = 0;
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u = find_unit(units, i);
				if (!u || u.owner() != own || !strategy(c, u.type(), 10)) continue;
				const int32_t there = map.largest_sea();
				if (static_cast<int32_t>(u.adjacent_sea_at(c, depth)) == there) ++ships;
			}
			if (ships != 0) return;
		}
		if (turns() > 2) hurry(7);
		return;
	}
	if (!strategy(c, id, 8) || sea != map.largest_sea()) return;
	const Player p = player_at(own, c);
	const int32_t ships = plus(direct_at<players::units_of_strategy_on>(c, depth, p, 0xb, sea),
	                           direct_at<players::units_of_strategy_on>(c, depth, p, 10, sea));
	if (ships > 0 && turns() > 1) hurry(0);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_sell_replaced, civ3::cities::sell_replaced);
CIV3_ADAPTER(city_ai_manage, civ3::cities::ai_manage);
