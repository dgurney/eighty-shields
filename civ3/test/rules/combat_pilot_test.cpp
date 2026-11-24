// Pilot unit test for rule logic (#460): combat odds (fighter_odds, 0x004a0ed0).
// Uses only step 2's typed views, accessors, and civ3::direct on real saves,
// with zero guest-machine references.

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

#include <cstdint>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t kSeed = 0x12345678u;
constexpr uint32_t kUnitAttacked = 0x04u;

Unit find_first_unit(Context& ctx, auto predicate) {
	const IdList list = the_unit_list(ctx);
	for (int32_t id = 0; id <= list.last(); ++id) {
		const Unit u = find_unit(list, id);
		if (u && predicate(u)) return u;
	}
	return Unit::none(ctx);
}

City find_first_city(Context& ctx, auto predicate) {
	const IdList list = the_city_list(ctx);
	for (int32_t id = 0; id <= list.last(); ++id) {
		const City city = find_city(list, id);
		if (city && predicate(city)) return city;
	}
	return City::none(ctx);
}

void record_odds(Harness& h, std::string_view name, Unit attacker, Unit defender, bool bombarding, bool ignore_bonuses) {
	auto& ctx = h.ctx();
	h.set_game_rng(kSeed);
	const int32_t result = direct<fighter::odds>(ctx, the_fighter(ctx), attacker, defender, bombarding, ignore_bonuses);
	h.check(name, Record().add("odds", result).hex("rng", h.game_rng()));
}

void test_fighter_odds_pilot(Harness& h) {
	auto& ctx = h.ctx();

	// 1. Ground combat, bombardment, fortification, city walls, radar cover,
	//    river crossing, and ignore_bonuses on huns_fall_of_rome_battles.SAV.
	h.load_save("saves/huns_fall_of_rome_battles.SAV");
	const Scenario s = the_scenario(ctx);

	const Unit catapult = find_first_unit(ctx, [&](Unit u) {
		return u.owner() == 1 && s.unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() > 0;
	});
	const Unit marauder = find_first_unit(ctx, [&](Unit u) {
		const biq::UnitType t = s.unit_types()[static_cast<uint32_t>(u.type().get())];
		return u.owner() == 1 && t.attack() > 0 && t.bombard_strength() == 0;
	});
	const Unit city_defender = find_first_unit(ctx, [&](Unit u) {
		if (u.owner() <= 1) return false;
		const Tile t = direct<map::tile_at>(ctx, u.x(), u.y());
		return direct<tile::has_city>(ctx, t) && direct<units::defence_strength>(ctx, u) > 0;
	});
	h.require(static_cast<bool>(catapult), "Huns catapult present");
	h.require(static_cast<bool>(marauder), "Huns marauder present");
	h.require(static_cast<bool>(city_defender), "Enemy city defender present");

	// Baseline vs city defender (walls/buildings + fortification).
	record_odds(h, "city_defender_normal", marauder, city_defender, false, false);
	record_odds(h, "city_defender_ignore_bonuses", marauder, city_defender, false, true);
	record_odds(h, "catapult_bombard_city", catapult, city_defender, true, false);
	record_odds(h, "catapult_bombard_ignore_bonuses", catapult, city_defender, true, true);

	// Fortification bonus requires moves_left > 0 on land.
	const int32_t saved_state = city_defender.state();
	const int32_t saved_moves = city_defender.moves_used();
	city_defender.state() = Unit::fortified;
	city_defender.moves_used() = 0;
	record_odds(h, "fortified_with_moves", marauder, city_defender, false, false);
	city_defender.moves_used() = direct<units::max_move_points>(ctx, city_defender);
	record_odds(h, "fortified_no_moves", marauder, city_defender, false, false);
	city_defender.state() = 0;
	city_defender.moves_used() = 0;
	record_odds(h, "unfortified_in_city", marauder, city_defender, false, false);
	city_defender.state() = saved_state;
	city_defender.moves_used() = saved_moves;

	// Radar tower attack bonus (+25% when radar_cover bit for attacker's owner is set).
	const Tile def_tile = direct<map::tile_at>(ctx, city_defender.x(), city_defender.y());
	const uint32_t saved_radar = def_tile.radar_cover();
	def_tile.radar_cover() = saved_radar | (1u << static_cast<uint32_t>(marauder.owner().get()));
	record_odds(h, "attacker_radar_cover", marauder, city_defender, false, false);
	def_tile.radar_cover() = saved_radar;

	// River crossing defence bonus: find any adjacent land pair with river_defence_bonus > 0.
	const Map map = the_map(ctx);
	int32_t rx1 = -1, ry1 = -1, rx2 = -1, ry2 = -1;
	Scratch<int32_t> dx(ctx), dy(ctx);
	for (int32_t y = 0; y < map.height() && rx1 < 0; ++y) {
		for (int32_t x = (y & 1); x < map.width() && rx1 < 0; x += 2) {
			const Tile t1 = direct<map::tile_at>(ctx, x, y);
			if (t1.is_water(ctx) || direct<tile::has_city>(ctx, t1)) continue;
			for (int32_t dir = 1; dir <= 8; ++dir) {
				direct<map::neighbor_offset>(ctx, dir, dx.ptr(), dy.ptr());
				const int32_t nx = x + dx.get();
				const int32_t ny = y + dy.get();
				if (!direct<map::in_bounds>(ctx, map, nx, ny)) continue;
				const Tile t2 = direct<map::tile_at>(ctx, nx, ny);
				if (t2.is_water(ctx) || direct<tile::has_city>(ctx, t2)) continue;
				if (direct<map::river_defence_bonus>(ctx, x, y, nx, ny) > 0) {
					rx1 = x;
					ry1 = y;
					rx2 = nx;
					ry2 = ny;
					break;
				}
			}
		}
	}
	h.require(rx1 >= 0, "Adjacent land tiles across a river found");
	const int32_t ma_x = marauder.x(), ma_y = marauder.y();
	const int32_t cd_x = city_defender.x(), cd_y = city_defender.y();
	marauder.x() = rx1;
	marauder.y() = ry1;
	city_defender.x() = rx2;
	city_defender.y() = ry2;
	city_defender.state() = 0;
	record_odds(h, "across_river_normal", marauder, city_defender, false, false);
	record_odds(h, "across_river_bombard", catapult, city_defender, true, false);
	marauder.x() = ma_x;
	marauder.y() = ma_y;
	city_defender.x() = cd_x;
	city_defender.y() = cd_y;

	// 2. Amphibious attack bonus on huns_amphibious_marauder.SAV (water -> land).
	h.load_save("saves/huns_amphibious_marauder.SAV");
	const Unit amphib = find_first_unit(ctx, [&](Unit u) {
		return u.owner() == 1 && direct<units::has_ability>(ctx, u, biq::UnitType::amphibious) &&
		       direct<map::tile_at>(ctx, u.x(), u.y()).is_water(ctx);
	});
	const Unit shore_def = find_first_unit(ctx, [&](Unit u) {
		return u.owner() > 1 && !direct<map::tile_at>(ctx, u.x(), u.y()).is_water(ctx) &&
		       direct<units::defence_strength>(ctx, u) > 0;
	});
	h.require(static_cast<bool>(amphib), "Amphibious marauder on water present");
	h.require(static_cast<bool>(shore_def), "Land defender present");

	// Fresh amphibious attack (+25% attack bonus).
	amphib.status() = amphib.status() & ~kUnitAttacked;
	record_odds(h, "amphibious_fresh", amphib, shore_def, false, false);
	// Already attacked with blitz ability (keeps +25% bonus).
	amphib.status() = amphib.status() | kUnitAttacked;
	record_odds(h, "amphibious_attacked_with_blitz", amphib, shore_def, false, false);
	// Already attacked without blitz ability (loses +25% bonus).
	const biq::UnitType amphib_type = the_scenario(ctx).unit_types()[static_cast<uint32_t>(amphib.type().get())];
	const uint32_t saved_abilities = amphib_type.abilities();
	amphib_type.abilities() = saved_abilities & ~(1u << biq::UnitType::blitz);
	record_odds(h, "amphibious_attacked_no_blitz", amphib, shore_def, false, false);
	amphib_type.abilities() = saved_abilities;

	// 3. Barbarian combat bonus & Great Wall wonder on rome_city_wonders.SAV.
	//    Rome (player 1) owns Caesarea (with the Great Wall) in this save;
	//    find a barbarian unit (owner 0), a Roman unit (owner 1), and another
	//    civ's unit (owner > 1) without the Great Wall.
	h.load_save("saves/rome_city_wonders.SAV");
	const Unit barb = find_first_unit(ctx, [&](Unit u) {
		return u.owner() == 0 && direct<units::attack_strength>(ctx, u) > 0 &&
		       direct<units::defence_strength>(ctx, u) > 0;
	});
	const Unit roman = find_first_unit(ctx, [&](Unit u) {
		return u.owner() == 1 && direct<units::attack_strength>(ctx, u) > 0 &&
		       direct<units::defence_strength>(ctx, u) > 0;
	});
	const Unit aztec = find_first_unit(ctx, [&](Unit u) {
		return u.owner() > 1 && direct<units::attack_strength>(ctx, u) > 0 &&
		       direct<units::defence_strength>(ctx, u) > 0;
	});
	h.require(static_cast<bool>(barb), "Barbarian unit present");
	h.require(static_cast<bool>(roman), "Roman unit present");
	h.require(static_cast<bool>(aztec), "Non-Roman civ unit present");

	// Attacking barbarian and defending against barbarian (with and without Great Wall).
	record_odds(h, "roman_vs_barbarian_great_wall", roman, barb, false, false);
	record_odds(h, "barbarian_vs_roman_great_wall", barb, roman, false, false);
	record_odds(h, "aztec_vs_barbarian_no_wall", aztec, barb, false, false);
	record_odds(h, "barbarian_vs_aztec_no_wall", barb, aztec, false, false);

	// Clamping to 1 (0 defence) and high-defence odds.
	const Unit worker = find_first_unit(ctx, [&](Unit u) {
		return u.owner() == 1 && direct<units::defence_strength>(ctx, u) == 0;
	});
	h.require(static_cast<bool>(worker), "Zero-defence worker present");
	record_odds(h, "clamp_min_zero_defence", aztec, worker, false, true);

	// 4. Containing army bonus and army fortification on rome_unit_actions.SAV.
	h.load_save("saves/rome_unit_actions.SAV");
	Unit strongest = Unit::none(ctx);
	int32_t best_atk = 0;
	const IdList ulist = the_unit_list(ctx);
	for (int32_t id = 0; id <= ulist.last(); ++id) {
		const Unit u = find_unit(ulist, id);
		if (!u || u.owner() != 1 || u.container() != -1 || direct<units::has_ability>(ctx, u, biq::UnitType::army))
			continue;
		const int32_t atk = direct<units::attack_strength>(ctx, u);
		const int32_t def = direct<units::defence_strength>(ctx, u);
		if (atk > best_atk && def > 0) {
			best_atk = atk;
			strongest = u;
		}
	}
	const Unit enemy_u = find_first_unit(ctx, [&](Unit u) {
		return u.owner() > 1 && direct<units::attack_strength>(ctx, u) > 0 &&
		       direct<units::defence_strength>(ctx, u) > 0;
	});
	h.require(static_cast<bool>(strongest), "Roman combat unit present");
	h.require(static_cast<bool>(enemy_u), "Enemy combat unit present");
	// Baseline before entering an army, unfortified.
	strongest.state() = 0;
	strongest.moves_used() = 0;
	record_odds(h, "before_army_attack", strongest, enemy_u, false, true);
	record_odds(h, "before_army_defence", enemy_u, strongest, false, false);

	const int32_t army_type = the_scenario(ctx).rules().build_army_unit();
	const Unit army = direct<players::spawn_unit>(ctx, player(ctx, 1), army_type, strongest.x(), strongest.y(),
	                                              -1, -1, 1, 0, -1);
	h.require(static_cast<bool>(army), "Spawned army unit");
	direct<units::load>(ctx, strongest, army);
	// Load enough companions on the same tile so total attack >= 6 (army_bonus = floor(sum/6) > 0).
	for (int32_t sum = best_atk; sum < 6; sum += best_atk) {
		const Unit ally = direct<players::spawn_unit>(ctx, player(ctx, 1), strongest.type(), strongest.x(),
		                                              strongest.y(), -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(ally), "Spawned army companion unit");
		direct<units::load>(ctx, ally, army);
	}
	army.state() = 0;
	army.moves_used() = 0;
	record_odds(h, "in_army_attack", strongest, enemy_u, false, true);
	record_odds(h, "in_army_unfortified_defence", enemy_u, strongest, false, false);
	army.state() = Unit::fortified;
	army.moves_used() = 0;
	record_odds(h, "in_army_fortified_defence", enemy_u, strongest, false, false);
}

CIV3_RULE_TEST("combat_pilot", "fighter_odds", "0x004a0ed0", test_fighter_odds_pilot);

} // namespace
