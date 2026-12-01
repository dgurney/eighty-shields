// Unit test for combat odds (fighter_odds, 0x004a0ed0).

#include "civ3/test/rules/harness.h"

#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t kSeed = 0x12345678u;
constexpr uint32_t kUnitAttacked = 0x04u;

Unit* find_first_unit(auto predicate) {
	IdList* list = &the_unit_list();
	for (int32_t id = 0; id <= list->last; ++id) {
		Unit* u = find_unit(list, id);
		if (u && predicate(u)) return u;
	}
	return nullptr;
}

City* find_first_city(auto predicate) {
	IdList* list = &the_city_list();
	for (int32_t id = 0; id <= list->last; ++id) {
		City* city = find_city(list, id);
		if (city && predicate(city)) return city;
	}
	return nullptr;
}

void record_odds(Harness& h, std::string_view name, Unit* attacker, Unit* defender, bool bombarding, bool ignore_bonuses) {
h.set_game_rng(kSeed);
	const int32_t result = the_fighter().odds(civ3::game_state, attacker, defender, bombarding, ignore_bonuses);
	h.check(name, Record().add("odds", result).hex("rng", h.game_rng()));
}

void test_fighter_odds_pilot(Harness& h) {
// 1. Ground combat, bombardment, fortification, city walls,
	//    river crossing, and ignore_bonuses on huns_fall_of_rome_battles.SAV.
	h.load_save("saves/huns_fall_of_rome_battles.SAV");
	Scenario* s = &the_scenario();

	Unit* catapult = find_first_unit([&](Unit* u) {
		return u->owner == 1 && s->unit_types[static_cast<uint32_t>(u->type)].bombard_strength > 0;
	});
	Unit* marauder = find_first_unit([&](Unit* u) {
		biq::UnitType* t = &s->unit_types[static_cast<uint32_t>(u->type)];
		return u->owner == 1 && t->attack > 0 && t->bombard_strength == 0;
	});
	Unit* city_defender = find_first_unit([&](Unit* u) {
		if (u->owner <= 1) return false;
		Tile* t = map::tile_at(civ3::game_state, u->x, u->y);
		return t->has_city() && u->defence_strength(civ3::game_state) > 0;
	});
	h.require(static_cast<bool>(catapult), "Huns catapult present");
	h.require(static_cast<bool>(marauder), "Huns marauder present");
	h.require(static_cast<bool>(city_defender), "Enemy city defender present");

	// Baseline vs city defender (walls/buildings + fortification) and catapult bombardment.
	record_odds(h, "city_defender_normal", marauder, city_defender, false, false);
	record_odds(h, "catapult_bombard_city", catapult, city_defender, true, false);
	record_odds(h, "catapult_bombard_ignore_bonuses", catapult, city_defender, true, true);

	// Fortification bonus requires moves_left > 0 on land.
	const int32_t saved_state = city_defender->state;
	const int32_t saved_moves = city_defender->moves_used;
	city_defender->state = Unit::fortified;
	city_defender->moves_used = 0;
	record_odds(h, "fortified_with_moves", marauder, city_defender, false, false);
	city_defender->moves_used = city_defender->max_move_points(civ3::game_state);
	record_odds(h, "fortified_no_moves", marauder, city_defender, false, false);
	city_defender->state = 0;
	city_defender->moves_used = 0;
	record_odds(h, "unfortified_in_city", marauder, city_defender, false, false);
	city_defender->state = saved_state;
	city_defender->moves_used = saved_moves;

	// River crossing defence bonus: find a land defender tile (rx2, ry2) that has
	// one adjacent land tile (rx1, ry1) strictly across a river
	// (river_defence_bonus(rx1, ry1, rx2, ry2) > river_defence_bonus(-1, -1, rx2, ry2))
	// and another adjacent land tile (sx, sy) with NO river crossing
	// (river_defence_bonus(sx, sy, rx2, ry2) == river_defence_bonus(-1, -1, rx2, ry2)).
	// Move units via units::move so tile unit chains stay valid.
	Map* map = &the_map();
	int32_t rx1 = -1, ry1 = -1, rx2 = -1, ry2 = -1, sx = -1, sy = -1;
	Scratch<int32_t> dx, dy;
	for (int32_t y = 0; y < map->height && rx1 < 0; ++y) {
		for (int32_t x = (y & 1); x < map->width && rx1 < 0; x += 2) {
			Tile* t2 = map::tile_at(civ3::game_state, x, y);
			if (t2->is_water() || t2->has_city()) continue;
			const int32_t terrain_only = map::river_defence_bonus(civ3::game_state, -1, -1, x, y);
			int32_t across_x = -1, across_y = -1, same_x = -1, same_y = -1;
			for (int32_t dir = 1; dir <= 8; ++dir) {
				map::neighbor_offset(dir, dx.ptr(), dy.ptr());
				const int32_t nx = x + dx.get();
				const int32_t ny = y + dy.get();
				if (!map->in_bounds(nx, ny)) continue;
				Tile* t1 = map::tile_at(civ3::game_state, nx, ny);
				if (t1->is_water() || t1->has_city()) continue;
				const int32_t bonus = map::river_defence_bonus(civ3::game_state, nx, ny, x, y);
				if (bonus > terrain_only && across_x < 0) {
					across_x = nx;
					across_y = ny;
				} else if (bonus == terrain_only && same_x < 0) {
					same_x = nx;
					same_y = ny;
				}
			}
			if (across_x >= 0 && same_x >= 0) {
				rx1 = across_x;
				ry1 = across_y;
				rx2 = x;
				ry2 = y;
				sx = same_x;
				sy = same_y;
			}
		}
	}
	h.require(rx1 >= 0 && sx >= 0, "Land tile with both river-crossing and same-side neighbours found");
	city_defender->move(civ3::game_state, rx2, ry2);
	city_defender->state = 0;
	marauder->move(civ3::game_state, sx, sy);
	record_odds(h, "same_side_no_river", marauder, city_defender, false, false);
	marauder->move(civ3::game_state, rx1, ry1);
	record_odds(h, "across_river_normal", marauder, city_defender, false, false);
	catapult->move(civ3::game_state, rx1, ry1);
	// Bombard passes (-1, -1) as origin, so it ignores the river crossing bonus.
	record_odds(h, "bombard_ignores_river", catapult, city_defender, true, false);

	// 2. Amphibious attack bonus on huns_amphibious_marauder.SAV (water -> land).
	h.load_save("saves/huns_amphibious_marauder.SAV");
	Unit* amphib = find_first_unit([&](Unit* u) {
		return u->owner == 1 && u->has_ability(civ3::game_state, biq::UnitType::amphibious) &&
		       map::tile_at(civ3::game_state, u->x, u->y)->is_water();
	});
	Unit* shore_def = find_first_unit([&](Unit* u) {
		return u->owner > 1 && !map::tile_at(civ3::game_state, u->x, u->y)->is_water() &&
		       u->defence_strength(civ3::game_state) > 0;
	});
	h.require(static_cast<bool>(amphib), "Amphibious marauder on water present");
	h.require(static_cast<bool>(shore_def), "Land defender present");

	// Fresh amphibious attack (+25% attack bonus).
	amphib->status = amphib->status & ~kUnitAttacked;
	record_odds(h, "amphibious_fresh", amphib, shore_def, false, false);
	// Already attacked with blitz ability (keeps +25% bonus).
	amphib->status = amphib->status | kUnitAttacked;
	record_odds(h, "amphibious_attacked_with_blitz", amphib, shore_def, false, false);
	// Already attacked without blitz ability (loses +25% bonus).
	biq::UnitType* amphib_type = &the_scenario().unit_types[static_cast<uint32_t>(amphib->type)];
	const uint32_t saved_abilities = amphib_type->abilities;
	amphib_type->abilities = saved_abilities & ~(1u << biq::UnitType::blitz);
	record_odds(h, "amphibious_attacked_no_blitz", amphib, shore_def, false, false);
	amphib_type->abilities = saved_abilities;

	// 3. Barbarian combat bonus & Great Wall wonder on rome_city_wonders.SAV.
	//    Rome (player 1) owns Caesarea (with the Great Wall) in this save;
	//    find a barbarian unit (owner 0), a Roman unit (owner 1), and another
	//    civ's unit (owner > 1) without the Great Wall.
	h.load_save("saves/rome_city_wonders.SAV");
	Unit* barb = find_first_unit([&](Unit* u) {
		return u->owner == 0 && u->attack_strength(civ3::game_state) > 0 &&
		       u->defence_strength(civ3::game_state) > 0;
	});
	Unit* roman = find_first_unit([&](Unit* u) {
		return u->owner == 1 && u->attack_strength(civ3::game_state) > 0 &&
		       u->defence_strength(civ3::game_state) > 0;
	});
	Unit* aztec = find_first_unit([&](Unit* u) {
		return u->owner > 1 && u->attack_strength(civ3::game_state) > 0 &&
		       u->defence_strength(civ3::game_state) > 0;
	});
	h.require(static_cast<bool>(barb), "Barbarian unit present");
	h.require(static_cast<bool>(roman), "Roman unit present");
	h.require(static_cast<bool>(aztec), "Non-Roman civ unit present");

	// Attacking barbarian and defending against barbarian (with and without Great Wall).
	record_odds(h, "roman_vs_barbarian_great_wall", roman, barb, false, false);
	record_odds(h, "barbarian_vs_roman_great_wall", barb, roman, false, false);
	record_odds(h, "aztec_vs_barbarian_no_wall", aztec, barb, false, false);
	record_odds(h, "barbarian_vs_aztec_no_wall", barb, aztec, false, false);

	// Clamping to 1 (0 defence) in normal ground combat.
	Unit* worker = find_first_unit([&](Unit* u) {
		return u->owner == 1 && u->defence_strength(civ3::game_state) == 0;
	});
	h.require(static_cast<bool>(worker), "Zero-defence worker present");
	record_odds(h, "clamp_min_zero_defence", aztec, worker, false, false);

	// 4. Air interception (the production caller of bombarding=false, ignore_bonuses=true:
	//    civ3/game/air_combat.cpp:77) on rome_air_missile_strikes.SAV.
	h.load_save("saves/rome_air_missile_strikes.SAV");
	Unit* jet = find_first_unit([&](Unit* u) {
		biq::UnitType* t = &the_scenario().unit_types[static_cast<uint32_t>(u->type)];
		return u->owner > 1 && t->unit_class == biq::UnitType::air && t->attack > 0;
	});
	Unit* bomber = find_first_unit([&](Unit* u) {
		biq::UnitType* t = &the_scenario().unit_types[static_cast<uint32_t>(u->type)];
		return u->owner == 1 && t->unit_class == biq::UnitType::air && t->bombard_strength > 0;
	});
	h.require(static_cast<bool>(jet) && static_cast<bool>(bomber), "Interceptor and bomber present");
	record_odds(h, "air_interception_ignore_bonuses", jet, bomber, false, true);

	// 5. Containing army bonus and army fortification on rome_unit_actions.SAV.
	h.load_save("saves/rome_unit_actions.SAV");
	Unit* strongest = nullptr;
	int32_t best_atk = 0;
	IdList* ulist = &the_unit_list();
	for (int32_t id = 0; id <= ulist->last; ++id) {
		Unit* u = find_unit(ulist, id);
		if (!u || u->owner != 1 || u->container != -1 || u->has_ability(civ3::game_state, biq::UnitType::army))
			continue;
		const int32_t atk = u->attack_strength(civ3::game_state);
		const int32_t def = u->defence_strength(civ3::game_state);
		if (atk > best_atk && def > 0) {
			best_atk = atk;
			strongest = u;
		}
	}
	Unit* enemy_u = find_first_unit([&](Unit* u) {
		return u->owner > 1 && u->attack_strength(civ3::game_state) > 0 &&
		       u->defence_strength(civ3::game_state) > 0;
	});
	h.require(static_cast<bool>(strongest), "Roman combat unit present");
	h.require(static_cast<bool>(enemy_u), "Enemy combat unit present");
	// Baseline before entering an army, unfortified.
	strongest->state = 0;
	strongest->moves_used = 0;
	record_odds(h, "before_army_attack", strongest, enemy_u, false, false);
	record_odds(h, "before_army_defence", enemy_u, strongest, false, false);

	const int32_t army_type = the_scenario().rules.build_army_unit;
	Unit* army = player(civ3::game_state, 1)->spawn_unit(civ3::game_state, army_type, strongest->x, strongest->y, -1, -1, 1, 0, -1);
	h.require(static_cast<bool>(army), "Spawned army unit");
	strongest->load(civ3::game_state, army);
	// Load enough companions on the same tile so total attack >= 6 (army_bonus = floor(sum/6) > 0).
	for (int32_t sum = best_atk; sum < 6; sum += best_atk) {
		Unit* ally = player(civ3::game_state, 1)->spawn_unit(civ3::game_state, strongest->type, strongest->x, strongest->y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(ally), "Spawned army companion unit");
		ally->load(civ3::game_state, army);
	}
	army->state = 0;
	army->moves_used = 0;
	record_odds(h, "in_army_attack", strongest, enemy_u, false, false);
	record_odds(h, "in_army_unfortified_defence", enemy_u, strongest, false, false);
	army->state = Unit::fortified;
	army->moves_used = 0;
	record_odds(h, "in_army_fortified_defence", enemy_u, strongest, false, false);
}

void test_radar_odds(Harness& h) {
// Rome's worker built the tower in Veii's territory in this save. The
	// tower's placement populated the radar footprint (radar_tower_place,
	// civ3/game/map_buildings.cpp), which fighter_odds reads on the target.
	h.load_save("saves/rome_borders_buildings.SAV");
	Scenario* scenario = &the_scenario();
	int32_t warrior = -1;
	for (int32_t i = 0; i < scenario->unit_type_count; ++i) {
		if (scenario->unit_types[static_cast<uint32_t>(i)].name.view() == "Warrior") {
			warrior = i;
			break;
		}
	}
	h.require(warrior >= 0, "Scenario has Warriors");
	Map* map = &the_map();
	Scratch<int32_t> dx, dy;
	for (int32_t y = 0; y < map->height; ++y) {
		for (int32_t x = y & 1; x < map->width; x += 2) {
			Tile* target = map::tile_at(civ3::game_state, x, y);
			if (!(target->radar_cover & (1u << 1)) || target->is_water() ||
			    target->has_city() || target->unit != -1) continue;
			for (int32_t d = 1; d <= 8; ++d) {
				map::neighbor_offset(d, dx.ptr(), dy.ptr());
				const int32_t nx = x + dx.get(), ny = y + dy.get();
				if (!map->in_bounds(nx, ny)) continue;
				Tile* origin = map::tile_at(civ3::game_state, nx, ny);
				if (origin->is_water() || origin->unit != -1 || origin->has_city()) continue;
				Unit* attacker = player(civ3::game_state, 1)->spawn_unit(civ3::game_state, warrior, nx, ny, -1, -1, 1, 0, -1);
				Unit* defender = player(civ3::game_state, 5)->spawn_unit(civ3::game_state, warrior, x, y, -1, -1, 1, 0, -1);
				h.require(attacker && defender, "Warriors placed in two adjacent field positions");
				record_odds(h, "attacker_radar_cover", attacker, defender, false, false);
				return;
			}
		}
	}
	h.require(false, "Radar footprint contains two open land battle positions");
}

CIV3_RULE_TEST("combat_pilot", "fighter_odds", "0x004a0ed0", test_fighter_odds_pilot);
CIV3_RULE_TEST("combat_pilot", "fighter_odds_radar", "0x004a0ed0", test_radar_odds);

} // namespace
