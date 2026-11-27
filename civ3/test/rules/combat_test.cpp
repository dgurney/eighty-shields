// Unit tests for combat rule logic (#461).
// Uses only step 2's typed views, accessors, civ3::direct, and civ3::Scratch*
// on real saves from saves/, with zero guest-machine references.

#include "civ3/test/rules/harness.h"

#include "civ3/game/biq/building.h"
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
#include "civ3/ui/main_screen.h"
#include "platform/clock.h"

#include <cstdint>
#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t kSeedA = 0x13579bdfu;
constexpr uint32_t kSeedB = 0x2468ace1u;
constexpr uint32_t kSeedC = 0x7fedcba9u;

Unit find_unit_if(auto pred) {
	const IdList list = the_unit_list();
	for (int32_t id = 0; id <= list.last(); ++id) {
		const Unit u = find_unit(list, id);
		if (u && pred(u)) return u;
	}
	return Unit::none();
}

City find_city_if(auto pred) {
	const IdList list = the_city_list();
	for (int32_t id = 0; id <= list.last(); ++id) {
		const City c = find_city(list, id);
		if (c && pred(c)) return c;
	}
	return City::none();
}

int32_t count_units_if(auto pred) {
	int32_t n = 0;
	const IdList list = the_unit_list();
	for (int32_t id = 0; id <= list.last(); ++id) {
		const Unit u = find_unit(list, id);
		if (u && pred(u)) ++n;
	}
	return n;
}

int32_t find_unit_type_if(auto pred) {
	const Scenario s = the_scenario();
	for (int32_t i = 0; i < s.unit_type_count(); ++i) {
		if (pred(s.unit_types()[static_cast<uint32_t>(i)])) return i;
	}
	return -1;
}

int32_t player_gold(const Player& p) {
	return static_cast<int32_t>(static_cast<uint32_t>(p.gold_key().get()) +
	                            static_cast<uint32_t>(p.gold_rest().get()));
}

int32_t unit_hp(Unit u) {
	return units::max_hit_points(u) - u.damage().get();
}

int32_t neighbor_dir(int32_t from_x, int32_t from_y, int32_t to_x, int32_t to_y) {
	return map::neighbor_index(the_map(), from_x, from_y, to_x, to_y, 9);
}

void disable_animations() {
	// Clear animation preference bits so headless combat/bombard runs test pure
	// rule outcomes without UI animation delays.
	the_game().preferences() = 0u;
}

int32_t pick_bystander(int32_t exclude_a, int32_t exclude_b = -1) {
	const uint32_t bits = the_game().player_bits();
	for (int32_t pid = 1; pid < static_cast<int32_t>(Player::count); ++pid) {
		if (!(bits & (1u << pid)) || pid == exclude_a || pid == exclude_b) continue;
		if (exclude_b > 0 && (player(static_cast<uint32_t>(exclude_b)).treaties()[static_cast<uint32_t>(pid)] & 5u))
			continue;
		return pid;
	}
	for (int32_t pid = 1; pid < static_cast<int32_t>(Player::count); ++pid) {
		if ((bits & (1u << pid)) && pid != exclude_a && pid != exclude_b) return pid;
	}
	return 1;
}

// Find an adjacent (enemy city, friendly unit) pair; if none starts adjacent,
// move a matching friendly unit via units::move onto an open land tile next to
// an enemy city that has a defender.
bool find_or_stage_adjacent_siege(int32_t attacker_owner, auto unit_pred, City& out_city, Unit& out_unit, int32_t& out_dir) {
	const Fighter f = the_fighter();
	const IdList cities = the_city_list();
	const IdList units = the_unit_list();
	// First prefer a pair that already starts adjacent in the save.
	for (int32_t cid = 0; cid <= cities.last(); ++cid) {
		const City c = find_city(cities, cid);
		if (!c || c.owner() == attacker_owner || c.owner() == 0) continue;
		if (!fighter::choose_defender(f, c.x(), c.y())) continue;
		for (int32_t uid = 0; uid <= units.last(); ++uid) {
			const Unit u = find_unit(units, uid);
			if (!u || u.owner() != attacker_owner || !unit_pred(u)) continue;
			const int32_t d = neighbor_dir(u.x(), u.y(), c.x(), c.y());
			if (d >= 1 && d <= 8) {
				out_city = c;
				out_unit = u;
				out_dir = d;
				return true;
			}
		}
	}
	// Otherwise stage a matching unit onto an open land neighbour of an enemy city via units::move.
	const Unit u = find_unit_if([&](Unit cand) { return cand.owner() == attacker_owner && unit_pred(cand); });
	if (!u) return false;
	Scratch<int32_t> dx, dy;
	for (int32_t cid = 0; cid <= cities.last(); ++cid) {
		const City c = find_city(cities, cid);
		if (!c || c.owner() == attacker_owner || c.owner() == 0) continue;
		if (!fighter::choose_defender(f, c.x(), c.y())) continue;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), c.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), c.y() + dy.get());
			if (!map::in_bounds(the_map(), nx, ny)) continue;
			const Tile t = map::tile_at(nx, ny);
			if (t.is_water() || map::city_at(nx, ny)) continue;
			if (fighter::choose_defender(f, nx, ny)) continue;
			units::move(u, nx, ny);
			const int32_t att_dir = neighbor_dir(u.x(), u.y(), c.x(), c.y());
			if (att_dir >= 1 && att_dir <= 8) {
				out_city = c;
				out_unit = u;
				out_dir = att_dir;
				return true;
			}
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// 1. Target preference comparators (prefer_defender, prefer_attacker,
//    prefer_weaker_defender) — covers #465 unreached prefer_attacker &
//    prefer_weaker_defender.
// ---------------------------------------------------------------------------
void test_prefer_comparators(Harness& h) {
h.load_save("saves/rome_unit_actions.SAV");
	const Fighter f = the_fighter();

	const Unit knight = find_unit_if([&](Unit u) {
		return u.owner() == 1 && units::attack_strength(u) > 0 &&
		       units::defence_strength(u) > 0 &&
		       !units::has_ability(u, biq::UnitType::army);
	});
	const Unit rifle = find_unit_if([&](Unit u) {
		return u.owner() == 1 && u.id() != knight.id() &&
		       units::attack_strength(u) > 0 &&
		       units::defence_strength(u) > 0 &&
		       units::attack_strength(u) != units::attack_strength(knight);
	});
	const Unit worker = find_unit_if([&](Unit u) {
		return u.owner() == 1 && units::defence_strength(u) == 0;
	});
	h.require(static_cast<bool>(knight) && static_cast<bool>(rifle) && static_cast<bool>(worker),
	          "Distinct Roman units found");

	// Spawn a king-flagged unit if one exists in scenario rules, otherwise reuse a unit.
	const int32_t king_type = find_unit_type_if([&](biq::UnitType t) {
		return (t.abilities() & (1u << biq::UnitType::king)) != 0;
	});
	Unit king = Unit::none();
	if (king_type >= 0) {
		king = players::spawn_unit(player(1), king_type, knight.x(), knight.y(), -1, -1, 1, 0, -1);
	}

	const Unit none_u = Unit::none();

	// prefer_defender: higher strength, equal strength tie-breakers, positive flag, king last.
	{
		h.set_game_rng(kSeedA);
		Record r;
		r.add("vs_none_pos", fighter::prefer_defender(f, knight, 10, none_u, 0, true))
		 .add("vs_none_zero_pos", fighter::prefer_defender(f, worker, 0, none_u, 0, true))
		 .add("vs_none_zero_any", fighter::prefer_defender(f, worker, 0, none_u, 0, false))
		 .add("stronger", fighter::prefer_defender(f, rifle, 20, knight, 10, true))
		 .add("weaker", fighter::prefer_defender(f, knight, 10, rifle, 20, true))
		 .add("tie_a_vs_b", fighter::prefer_defender(f, knight, 12, rifle, 12, true))
		 .add("tie_b_vs_a", fighter::prefer_defender(f, rifle, 12, knight, 12, true))
		 .add("king_vs_norm", king ? fighter::prefer_defender(f, king, 50, knight, 10, true) : -1)
		 .add("norm_vs_king", king ? fighter::prefer_defender(f, knight, 10, king, 50, true) : -1)
		 .hex("rng", h.game_rng());
		h.check("prefer_defender_matrix", r);
	}

	// prefer_attacker (#465 unreached): higher strength, equal strength tie-breakers, positive flag.
	{
		h.set_game_rng(kSeedA);
		Record r;
		r.add("vs_none_pos", fighter::prefer_attacker(f, knight, 10, none_u, 0, true))
		 .add("vs_none_zero_pos", fighter::prefer_attacker(f, worker, 0, none_u, 0, true))
		 .add("vs_none_zero_any", fighter::prefer_attacker(f, worker, 0, none_u, 0, false))
		 .add("stronger", fighter::prefer_attacker(f, rifle, 20, knight, 10, true))
		 .add("weaker", fighter::prefer_attacker(f, knight, 10, rifle, 20, true))
		 .add("tie_a_vs_b", fighter::prefer_attacker(f, knight, 12, rifle, 12, true))
		 .add("tie_b_vs_a", fighter::prefer_attacker(f, rifle, 12, knight, 12, true))
		 .hex("rng", h.game_rng());
		h.check("prefer_attacker_matrix", r);
	}

	// prefer_weaker_defender (#465 unreached): lower strength, tie-breakers, king handling.
	{
		h.set_game_rng(kSeedA);
		Record r;
		r.add("vs_none_pos", fighter::prefer_weaker_defender(f, knight, 10, none_u, 0, true))
		 .add("vs_none_zero_pos", fighter::prefer_weaker_defender(f, worker, 0, none_u, 0, true))
		 .add("vs_none_zero_any", fighter::prefer_weaker_defender(f, worker, 0, none_u, 0, false))
		 .add("weaker", fighter::prefer_weaker_defender(f, knight, 10, rifle, 20, true))
		 .add("stronger", fighter::prefer_weaker_defender(f, rifle, 20, knight, 10, true))
		 .add("tie_a_vs_b", fighter::prefer_weaker_defender(f, knight, 12, rifle, 12, true))
		 .add("tie_b_vs_a", fighter::prefer_weaker_defender(f, rifle, 12, knight, 12, true))
		 .add("king_vs_norm", king ? fighter::prefer_weaker_defender(f, king, 1, knight, 10, true) : -1)
		 .add("norm_vs_king", king ? fighter::prefer_weaker_defender(f, knight, 10, king, 1, true) : -1)
		 .hex("rng", h.game_rng());
		h.check("prefer_weaker_defender_matrix", r);
	}
}

// ---------------------------------------------------------------------------
// 2. fighter_can_defend, fighter_choose_defender,
//    fighter_choose_weakest_defender (#465), fighter_bombard_defender,
//    fighter_air_bombard_targets, fighter_shows_battle.
// ---------------------------------------------------------------------------
void test_defender_selection(Harness& h) {
h.load_save("saves/rome_unit_actions.SAV");
	const Fighter f = the_fighter();

	const City rome = find_city_if([&](City c) { return c.owner() == 1; });
	const Unit land_u = find_unit_if([&](Unit u) {
		return u.owner() == 1 && u.x() == rome.x() && u.y() == rome.y() &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
		           biq::UnitType::land &&
		       units::defence_strength(u) > 0;
	});
	const Unit air_u = find_unit_if([&](Unit u) {
		return u.owner() == 1 &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
		           biq::UnitType::air;
	});
	const Unit sea_u = find_unit_if([&](Unit u) {
		return u.owner() == 1 &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
		           biq::UnitType::sea;
	});
	const Unit enemy_sea = find_unit_if([&](Unit u) {
		return u.owner() > 1 &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
		           biq::UnitType::sea;
	});
	h.require(static_cast<bool>(rome) && static_cast<bool>(land_u) && static_cast<bool>(air_u) &&
	          static_cast<bool>(sea_u) && static_cast<bool>(enemy_sea),
	          "Rome, land, air, sea, and enemy sea units present");

	// can_defend across unit classes, tiles, zero HP, and army membership.
	{
		h.set_game_rng(kSeedA);
		const int32_t saved_dmg = land_u.damage();
		const bool land_on_land = fighter::can_defend(f, land_u, rome.x(), rome.y());
		const bool land_on_water = fighter::can_defend(f, land_u, sea_u.x(), sea_u.y());
		const bool sea_on_water = fighter::can_defend(f, sea_u, sea_u.x(), sea_u.y());
		const bool sea_on_city = fighter::can_defend(f, sea_u, rome.x(), rome.y());
		const bool air_in_city = fighter::can_defend(f, air_u, rome.x(), rome.y());
		land_u.damage() = units::max_hit_points(land_u);
		const bool land_dead = fighter::can_defend(f, land_u, rome.x(), rome.y());
		land_u.damage() = saved_dmg;

		Record r;
		r.add("land_on_land", land_on_land)
		 .add("land_on_water", land_on_water)
		 .add("sea_on_water", sea_on_water)
		 .add("sea_on_city", sea_on_city)
		 .add("air_in_city", air_in_city)
		 .add("land_dead", land_dead)
		 .hex("rng", h.game_rng());
		h.check("can_defend_cases", r);
	}

	// choose_defender & choose_weakest_defender (#465) on Rome's multi-unit stack and off-map.
	{
		h.set_game_rng(kSeedA);
		const Unit best = fighter::choose_defender(f, rome.x(), rome.y());
		const Unit weakest = fighter::choose_weakest_defender(f, rome.x(), rome.y());
		const Unit offmap_best = fighter::choose_defender(f, -1, -1);
		const Unit offmap_weak = fighter::choose_weakest_defender(f, -1, -1);
		const Unit sea_best = fighter::choose_defender(f, enemy_sea.x(), enemy_sea.y());
		const Unit sea_weak = fighter::choose_weakest_defender(f, enemy_sea.x(), enemy_sea.y());

		Record r;
		r.add("rome_best_type", best ? best.type().get() : -1)
		 .add("rome_weak_type", weakest ? weakest.type().get() : -1)
		 .add("rome_distinct", (best && weakest && best.id() != weakest.id()))
		 .add("offmap_best", static_cast<bool>(offmap_best))
		 .add("offmap_weak", static_cast<bool>(offmap_weak))
		 .add("sea_best_type", sea_best ? sea_best.type().get() : -1)
		 .add("sea_weak_type", sea_weak ? sea_weak.type().get() : -1)
		 .hex("rng", h.game_rng());
		h.check("choose_defender_and_weakest", r);
	}

	// bombard_defender (non-lethal vs lethal land/sea) and air_bombard_targets.
	{
		h.set_game_rng(kSeedA);
		const Unit bomber = find_unit_if([&](Unit u) {
			const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
			return u.owner() == 1 && t.unit_class() == biq::UnitType::air && t.bombard_strength() > 0;
		});
		h.require(static_cast<bool>(bomber), "Roman bomber present");

		const Unit bd_normal = fighter::bombard_defender(f, enemy_sea, rome.x(), rome.y(), enemy_sea.owner(), false, false);
		const Unit bd_lethal = fighter::bombard_defender(f, enemy_sea, rome.x(), rome.y(), enemy_sea.owner(), true, true);
		const Unit bd_sea = fighter::bombard_defender(f, bomber, enemy_sea.x(), enemy_sea.y(), bomber.owner(), false, false);
		const int32_t air_targets_rome = fighter::air_bombard_targets(f, enemy_sea, rome.x(), rome.y());
		const int32_t air_targets_sea =
		    fighter::air_bombard_targets(f, bomber, enemy_sea.x(), enemy_sea.y());

		Record r;
		r.add("bd_normal_type", bd_normal ? bd_normal.type().get() : -1)
		 .add("bd_lethal_type", bd_lethal ? bd_lethal.type().get() : -1)
		 .add("bd_sea_type", bd_sea ? bd_sea.type().get() : -1)
		 .add("air_targets_rome", air_targets_rome)
		 .add("air_targets_sea", air_targets_sea)
		 .hex("rng", h.game_rng());
		h.check("bombard_defender_and_air_targets", r);
	}

	// shows_battle: preference bits, screen player vs AI, always flag.
	{
		h.set_game_rng(kSeedA);
		const uint32_t saved_prefs = the_game().preferences();
		the_game().preferences() = 0xffffffffu;
		const bool own_all_on = fighter::shows_battle(f, land_u, enemy_sea, false);
		const bool own_always = fighter::shows_battle(f, land_u, enemy_sea, true);
		the_game().preferences() = 0u;
		const bool own_all_off = fighter::shows_battle(f, land_u, enemy_sea, false);
		const bool own_off_always = fighter::shows_battle(f, land_u, enemy_sea, true);
		the_game().preferences() = saved_prefs;

		Record r;
		r.add("own_all_on", own_all_on)
		 .add("own_always", own_always)
		 .add("own_all_off", own_all_off)
		 .add("own_off_always", own_off_always)
		 .hex("rng", h.game_rng());
		h.check("shows_battle_cases", r);
	}
}

// ---------------------------------------------------------------------------
// 3. fighter_defensive_bombarder & fighter_defensive_bombard_damage
// ---------------------------------------------------------------------------
void test_defensive_bombard(Harness& h) {
h.load_save("saves/huns_fall_of_rome_battles.SAV");
	const Fighter f = the_fighter();

	const City arbela = find_city_if([&](City c) { return c.owner() != 1; });
	const Unit marauder = find_unit_if([&](Unit u) {
		return u.owner() == 1 && units::attack_strength(u) > 0 &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
	});
	const Unit catapult = find_unit_if([&](Unit u) {
		const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
		return u.owner() == 1 && t.bombard_strength() > 0 && t.bombard_range() > 0 && t.rate_of_fire() > 0;
	});
	const Unit defender = fighter::choose_defender(f, arbela.x(), arbela.y());
	h.require(static_cast<bool>(arbela) && static_cast<bool>(marauder) && static_cast<bool>(catapult) &&
	          static_cast<bool>(defender),
	          "Huns attacker, catapult, and Arbela defender present");

	// Spawn a friendly catapult on Arbela's tile to act as defensive bombarder.
	const Unit def_cat = players::spawn_unit(player(defender.owner()), catapult.type(), arbela.x(), arbela.y(), -1, -1, 1, 0, -1);
	h.require(static_cast<bool>(def_cat), "Defensive catapult spawned");

	{
		h.set_game_rng(kSeedA);
		const Unit picked = fighter::defensive_bombarder(f, marauder, defender);
		// Already-bombarded (0x40) is skipped.
		def_cat.status() |= 0x40u;
		const Unit skipped_used = fighter::defensive_bombarder(f, marauder, defender);
		def_cat.status() &= ~0x40u;
		// Attacker at 1 HP cannot be defensively bombarded.
		const int32_t saved_dmg = marauder.damage();
		marauder.damage() = units::max_hit_points(marauder) - 1;
		const Unit skipped_1hp = fighter::defensive_bombarder(f, marauder, defender);
		marauder.damage() = saved_dmg;

		Record r;
		r.add("picked_ok", picked && picked.id() == def_cat.id())
		 .add("skipped_used", static_cast<bool>(skipped_used))
		 .add("skipped_1hp", static_cast<bool>(skipped_1hp))
		 .hex("rng", h.game_rng());
		h.check("defensive_bombarder_selection", r);
	}

	// The zero seed draws zero first (random.cpp), below the hit threshold
	// in fighter_defensive_bombard_damage (combat_units.cpp).
	const uint32_t seeds[] = {0x00010000u, 0x10000000u, 0x40000000u, 0u};
	for (int i = 0; i < 4; ++i) {
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		const City c = find_city_if([&](City city) { return city.owner() != 1; });
		const Unit att = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::attack_strength(u) > 0 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
		});
		const Unit cat = find_unit_if([&](Unit u) {
			const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
			return u.owner() == 1 && t.bombard_strength() > 0 && t.bombard_range() > 0 && t.rate_of_fire() > 0;
		});
		const Unit def = fighter::choose_defender(f, c.x(), c.y());
		const Unit dcat = players::spawn_unit(player(def.owner()), cat.type(), c.x(), c.y(), -1, -1, 1, 0, -1);
		att.damage() = units::max_hit_points(att) - 2; // hit brings attacker to 1 HP -> aggression
		h.set_game_rng(seeds[i]);
		fighter::defensive_bombard_damage(f, dcat, att);

		Record r;
		r.add("att_hp", unit_hp(att))
		 .add("bombarded_bit", (dcat.status().get() & 0x40u) != 0)
		 .hex("rng", h.game_rng());
		h.check("fighter_defensive_bombard_damage", "0x004a3280", "seed_" + std::to_string(i), r);
	}
}

// ---------------------------------------------------------------------------
// 4. fighter_begin, fighter_begin_against, unit_opponent_set & unit_opponent (#465)
// ---------------------------------------------------------------------------
void test_begin_and_opponent(Harness& h) {
h.load_save("saves/huns_fall_of_rome_battles.SAV");
	disable_animations();
	const Fighter f = the_fighter();

	City arbela = City::none();
	Unit marauder = Unit::none();
	int32_t dir = -1;
	const bool staged = find_or_stage_adjacent_siege(1, [&](Unit u) {
		    return units::attack_strength(u) > 0 &&
		           the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
	    }, arbela, marauder, dir);
	const Unit def = staged ? fighter::choose_defender(f, arbela.x(), arbela.y()) : Unit::none();
	h.require(staged && static_cast<bool>(def), "Adjacent Marauder and enemy city defender present");

	{
		h.set_game_rng(kSeedA);
		fighter::begin(f, marauder, dir, Unit::none());
		Record r;
		r.add("att_id", f.attacker() ? (*f.attacker()).id().get() : -1)
		 .add("def_id", f.defender() ? (*f.defender()).id().get() : -1)
		 .add("att_retreat", f.attacker_may_retreat().get())
		 .add("def_retreat", f.defender_may_retreat().get())
		 .add("dir", f.attack_direction().get())
		 .add("opp_dir", f.defence_direction().get())
		 .hex("rng", h.game_rng());
		h.check("fighter_begin_fast_vs_city", r);
	}

	{
		h.set_game_rng(kSeedA);
		fighter::begin_against(f, marauder, def, dir);
		Record r;
		r.add("att_id", f.attacker() ? (*f.attacker()).id().get() : -1)
		 .add("def_id", f.defender() ? (*f.defender()).id().get() : -1)
		 .add("att_retreat", f.attacker_may_retreat().get())
		 .add("def_retreat", f.defender_may_retreat().get())
		 .hex("rng", h.game_rng());
		h.check("fighter_begin_against_explicit", r);
	}

	// unit_opponent_set (#465 unreached) & unit_opponent.
	{
		h.set_game_rng(kSeedA);
		const int32_t set_ret = units::set_opponent(marauder.battle(), def);
		const Unit got = units::opponent(marauder.battle());
		const int32_t clear_ret = units::set_opponent(marauder.battle(), Unit::none());
		const Unit cleared = units::opponent(marauder.battle());

		Record r;
		r.add("set_ret", set_ret)
		 .add("got_matches", got && got.id() == def.id())
		 .add("clear_ret", clear_ret)
		 .add("cleared_none", !cleared)
		 .hex("rng", h.game_rng());
		h.check("unit_opponent_set_and_get", r);
	}
}

// ---------------------------------------------------------------------------
// 5. unit_army_fighter
// ---------------------------------------------------------------------------
void test_army_fighter(Harness& h) {
h.load_save("saves/rome_unit_actions.SAV");

	const City rome = find_city_if([&](City c) { return c.owner() == 1; });
	const Unit u1 = find_unit_if([&](Unit u) {
		return u.owner() == 1 && u.x() == rome.x() && u.y() == rome.y() &&
		       units::attack_strength(u) > 0 && units::defence_strength(u) > 0 &&
		       !units::has_ability(u, biq::UnitType::army);
	});
	const Unit u2 = find_unit_if([&](Unit u) {
		return u.owner() == 1 && u.x() == rome.x() && u.y() == rome.y() && u.id() != u1.id() &&
		       units::attack_strength(u) > 0 && units::defence_strength(u) > 0 &&
		       !units::has_ability(u, biq::UnitType::army);
	});
	h.require(static_cast<bool>(rome) && static_cast<bool>(u1) && static_cast<bool>(u2),
	          "Two Roman land units in Rome");

	// Non-army unit returns itself.
	{
		h.set_game_rng(kSeedA);
		const Unit self_res = units::army_fighter(u1, 4, 1u);
		Record r;
		r.add("is_self", self_res && self_res.id() == u1.id())
		 .hex("rng", h.game_rng());
		h.check("army_fighter_non_army", r);
	}

	const int32_t army_type = the_scenario().rules().build_army_unit();
	const Unit army = players::spawn_unit(player(1), army_type, rome.x(), rome.y(), -1, -1, 1, 0, -1);
	h.require(static_cast<bool>(army), "Spawned army");
	units::load(u1, army);
	units::load(u2, army);

	const int32_t max_hp = units::max_hit_points(army);
	{
		h.set_game_rng(kSeedA);
		Record r;
		r.add("max_hp", max_hp);
		for (int32_t dmg : {0, max_hp / 2, max_hp - 1}) {
			army.damage() = dmg;
			const Unit atk_pick = units::army_fighter(army, max_hp, 1u);
			const Unit def_pick = units::army_fighter(army, max_hp, 0u);
			r.add("atk_" + std::to_string(dmg), atk_pick ? atk_pick.type().get() : -1)
			 .add("def_" + std::to_string(dmg), def_pick ? def_pick.type().get() : -1);
		}
		r.hex("rng", h.game_rng());
		h.check("army_fighter_damage_shares", r);
	}
}

// ---------------------------------------------------------------------------
// 6. unit_retreat
// ---------------------------------------------------------------------------
void test_unit_retreat(Harness& h) {
h.load_save("saves/huns_fall_of_rome_battles.SAV");
	disable_animations();

	const Unit marauder = find_unit_if([&](Unit u) {
		return u.owner() == 1 && units::attack_strength(u) > 0 &&
		       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
	});
	h.require(static_cast<bool>(marauder), "Huns Marauder present");

	// Find a clear adjacent land direction so retreat genuinely moves the unit.
	{
		int32_t open_dir = -1;
		Scratch<int32_t> dx, dy;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), marauder.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), marauder.y() + dy.get());
			if (!map::in_bounds(the_map(), nx, ny)) continue;
			const Tile t = map::tile_at(nx, ny);
			if (!t.is_water() && !map::city_at(nx, ny) &&
			    !fighter::choose_defender(the_fighter(), nx, ny)) {
				open_dir = d;
				break;
			}
		}
		h.require(open_dir >= 1, "Open adjacent land tile for retreat");
		const int32_t sx = marauder.x(), sy = marauder.y();
		h.set_game_rng(kSeedA);
		const bool ok = units::retreat(marauder, open_dir);
		Record r;
		r.add("retreated", ok)
		 .add("moved", marauder.x() != sx || marauder.y() != sy)
		 .add("dx", marauder.x() - sx)
		 .add("dy", marauder.y() - sy)
		 .hex("rng", h.game_rng());
		h.check("unit_retreat_open_land", r);
	}
}

// ---------------------------------------------------------------------------
// 7. unit_score_kill (promotion, golden age, MGL creation, enslave, elite sea)
// ---------------------------------------------------------------------------
void test_score_kill(Harness& h) {
// Case A: regular promotion, guaranteed promotion (status & 2), and elite MGL spawn (AI player -> no dialog).
	{
		h.load_save("saves/rome_unit_actions.SAV");
		disable_animations();
		// Use AI player (owner > 1) without an existing MGL as winner so MGL creation can trigger without human dialog.
		const int32_t leader_type = the_scenario().rules().battle_created_unit();
		const Unit enemy = find_unit_if([&](Unit u) {
			return u.owner() > 1 && units::attack_strength(u) > 0 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			           biq::UnitType::land &&
			       (leader_type < 0 ||
			        player(static_cast<uint32_t>(u.owner().get())).unit_type_counts()[static_cast<uint32_t>(leader_type)] == 0);
		});
		const Unit victim = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::attack_strength(u) > 0 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			           biq::UnitType::land;
		});
		h.require(static_cast<bool>(enemy) && static_cast<bool>(victim), "AI land unit and Roman victim present");

		// Regular -> test fixed seed roll.
		enemy.experience() = 1;
		enemy.status() &= ~2u;
		h.set_game_rng(kSeedA);
		units::score_kill(enemy, victim, true);
		const int32_t exp_after_roll = enemy.experience();
		const uint32_t st_after_roll = enemy.status();
		const uint32_t rng_after_roll = h.game_rng();

		// Guaranteed promotion when status bit 2 is set (veteran -> elite).
		enemy.experience() = 2;
		enemy.status() |= 2u;
		h.set_game_rng(kSeedB);
		units::score_kill(enemy, victim, false);
		const int32_t exp_guaranteed = enemy.experience();
		const uint32_t rng_guaranteed = h.game_rng();

		// Elite land unit scoring kills across seeds spanning upper RNG bits until MGL triggers.
		int32_t leaders_made = 0;
		uint32_t mgl_rng_final = 0;
		for (uint32_t s = 1; s <= 128; ++s) {
			enemy.experience() = 3;
			enemy.status() &= ~Unit::made_leader;
			h.set_game_rng(s * 0x01010101u);
			units::score_kill(enemy, victim, true);
			if (enemy.status().get() & Unit::made_leader) {
				++leaders_made;
				mgl_rng_final = h.game_rng();
				break;
			}
		}

		Record r;
		r.add("exp_after_roll", exp_after_roll)
		 .add("st2_after_roll", (st_after_roll & 2u) != 0)
		 .hex("rng_roll", rng_after_roll)
		 .add("exp_guaranteed", exp_guaranteed)
		 .hex("rng_guar", rng_guaranteed)
		 .add("leaders_made", leaders_made)
		 .hex("rng_mgl", mgl_rng_final);
		h.check("score_kill_promotions_and_mgl", r);
	}

	// Case B: Unique Unit golden age trigger (Legionary in rome_golden_ages.SAV) & elite sea flag.
	{
		h.load_save("saves/rome_golden_ages.SAV");
		disable_animations();
		const Unit uu = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::has_ability(u, 0xf);
		});
		const Unit foe = find_unit_if([&](Unit u) { return u.owner() > 1; });
		h.require(static_cast<bool>(uu) && static_cast<bool>(foe), "Roman Legionary UU and foe present");

		// Set screen_player to a bystander so triggering Golden Age does not open a modal dialog.
		the_main_screen().screen_player() = pick_bystander(1, foe.owner());
		const int32_t ga_before = player(1).golden_age_end();
		h.set_game_rng(kSeedA);
		units::score_kill(uu, foe, true);
		const int32_t ga_after = player(1).golden_age_end();

		Record r;
		r.add("ga_before", ga_before)
		 .add("ga_after", ga_after)
		 .add("exp_after", uu.experience().get())
		 .hex("rng", h.game_rng());
		h.check("score_kill_golden_age", r);
	}
}

// ---------------------------------------------------------------------------
// 8. fighter_fight & unit_after_win across multiple seeds (wins, losses, retreats)
// ---------------------------------------------------------------------------
void test_fight_and_after_win(Harness& h) {
const Fighter f = the_fighter();

	const uint32_t seeds[] = {0x00000001u, 0x12345678u, 0x55aa55aau, 0xdeadbeefu, 0xfeedfaceu};
	for (int i = 0; i < 5; ++i) {
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		City arbela = City::none();
		Unit marauder = Unit::none();
		int32_t dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, [&](Unit u) {
			    return units::attack_strength(u) > 0 &&
			           the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
		    }, arbela, marauder, dir);
		h.require(staged, "Marauder adjacent to enemy city");
		player(1).at_war()[static_cast<uint32_t>(arbela.owner().get())] = 1;
		player(static_cast<uint32_t>(arbela.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, arbela.owner());
		const int32_t mid = marauder.id();
		const int32_t victim_owner = arbela.owner();

		h.set_game_rng(seeds[i]);
		h.set_crt_rng(seeds[i]);
		const bool won = fighter::fight(f, marauder, dir, Unit::none());
		const Unit alive_att = find_unit(the_unit_list(), mid);
		const int32_t after = (won && alive_att)
		                          ? units::after_win(alive_att, arbela.x(), arbela.y(), victim_owner)
		                          : -1;
		Record r;
		r.add("won", won)
		 .add("att_alive", static_cast<bool>(alive_att))
		 .add("att_hp", alive_att ? unit_hp(alive_att) : 0)
		 .add("att_exp", alive_att ? alive_att.experience().get() : -1)
		 .add("after_win", after)
		 .hex("rng", h.game_rng());
		h.check("fight_marauder_vs_arbela_seed_" + std::to_string(i), r);
	}

	// Empty tile fight returns true immediately with zero RNG draws.
	{
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		const Unit marauder = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::attack_strength(u) > 0 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
		});
		h.require(static_cast<bool>(marauder), "Marauder present");
		// Find an adjacent empty land tile.
		int32_t empty_dir = -1;
		Scratch<int32_t> dx, dy;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), marauder.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), marauder.y() + dy.get());
			if (!map::in_bounds(the_map(), nx, ny)) continue;
			if (!fighter::choose_defender(f, nx, ny) && !map::city_at(nx, ny)) {
				empty_dir = d;
				break;
			}
		}
		h.require(empty_dir >= 1, "Adjacent empty tile found");
		h.set_game_rng(kSeedA);
		const bool won = fighter::fight(f, marauder, empty_dir, Unit::none());
		Record r;
		r.add("won", won).hex("rng", h.game_rng());
		h.check("fight_empty_tile", r);
	}
}

void test_army_attacker_switch(Harness& h) {
h.load_save("saves/rome_golden_ages.SAV");
	const Fighter battle = the_fighter();
	City target = City::none();
	Unit near = Unit::none();
	int32_t direction = -1;
	const bool staged = find_or_stage_adjacent_siege(1, [&](Unit unit) {
		return units::attack_strength(unit) > 0;
	}, target, near, direction);
	h.require(staged, "Roman unit next to a rival city");
	const int32_t troop_type = find_unit_type_if([](biq::UnitType type) { return type.name().get() == "Warrior"; });
	h.require(troop_type >= 0, "Stock Warrior available");
	const Player rome = player(1);
	const auto place = [&](int32_t type) {
		return players::spawn_unit(rome, type, near.x(), near.y(), -1, -1, 1, 0, -1);
	};
	const Unit army = place(the_scenario().rules().build_army_unit());
	const Unit first = place(troop_type), second = place(troop_type);
	h.require(army && first && second, "An army with two Warriors stands beside the city");
	units::load(first, army);
	units::load(second, army);
	rome.at_war()[target.owner()] = 1;
	player(target.owner()).at_war()[1] = 1;
	constexpr uint32_t show_battles = 0x400u;
	the_game().preferences() |= show_battles;
	h.set_game_rng(kSeedA);
	h.set_crt_rng(kSeedA);
	// The original waits 200 ms at 0x004a5aa3 when an army changes
	// attackers. Round the virtual duration to a tenth of a second
	// because earlier tests can leave the clock at another frame phase.
	const uint64_t start = platform::clock::now_us();
	const bool won = fighter::fight(battle, army, direction, Unit::none());
	const uint64_t elapsed_tenths = (platform::clock::now_us() - start + 50000) / 100000;
	h.check("army_attacker_switch", Record().add("won", won)
	        .add("elapsed_tenths", elapsed_tenths).hex("rng", h.game_rng()));
}

// ---------------------------------------------------------------------------
// 9. fighter_eval_tile_vulnerability (normal, empty, defensive bombarder, >16 HP army)
// ---------------------------------------------------------------------------
void test_eval_tile_vulnerability(Harness& h) {
h.load_save("saves/huns_fall_of_rome_battles.SAV");
	const Fighter f = the_fighter();

	City arbela = City::none();
	Unit marauder = Unit::none();
	int32_t dir = -1;
	const bool staged = find_or_stage_adjacent_siege(1, [&](Unit u) {
		    return units::attack_strength(u) > 0 &&
		           the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
	    }, arbela, marauder, dir);
	(void)dir;
	const Unit catapult = find_unit_if([&](Unit u) {
		const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
		return u.owner() == 1 && t.bombard_strength() > 0 && t.bombard_range() > 0 && t.rate_of_fire() > 0;
	});
	h.require(staged && static_cast<bool>(catapult), "Adjacent enemy city, Marauder, Catapult present");

	// Normal attack vs city, damaged attacker (attacking < defending), and with defensive bombarder.
	{
		h.set_game_rng(kSeedA);
		const int32_t v_full = fighter::eval_tile_vulnerability(f, marauder, arbela.x(), arbela.y());
		const int32_t saved_dmg = marauder.damage();
		marauder.damage() = units::max_hit_points(marauder) - 1;
		const int32_t v_1hp = fighter::eval_tile_vulnerability(f, marauder, arbela.x(), arbela.y());
		marauder.damage() = saved_dmg;

		// Add defensive bombarder to Arbela -> reduces effective attacker HP by 1.
		const Unit dcat = players::spawn_unit(player(arbela.owner()), catapult.type(), arbela.x(), arbela.y(), -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(dcat), "Defensive catapult spawned");
		const int32_t v_with_dbomb =
		    fighter::eval_tile_vulnerability(f, marauder, arbela.x(), arbela.y());

		// Empty tile -> 1024.
		int32_t v_empty = -1;
		Scratch<int32_t> dx, dy;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), marauder.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), marauder.y() + dy.get());
			if (map::in_bounds(the_map(), nx, ny) &&
			    !fighter::choose_defender(f, nx, ny)) {
				v_empty = fighter::eval_tile_vulnerability(f, marauder, nx, ny);
				break;
			}
		}

		Record r;
		r.add("v_full", v_full)
		 .add("v_1hp", v_1hp)
		 .add("v_with_dbomb", v_with_dbomb)
		 .add("v_empty", v_empty)
		 .hex("rng", h.game_rng());
		h.check("eval_tile_vulnerability_cases", r);
	}

	// Army with > 16 HP exercises the >16 scaling branch for both attacker and defender.
	{
		h.load_save("saves/rome_unit_actions.SAV");
		const City rome = find_city_if([&](City c) { return c.owner() == 1; });
		const Unit enemy = find_unit_if([&](Unit u) {
			if (u.owner() <= 1 || units::defence_strength(u) <= 0) return false;
			if (the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() !=
			    biq::UnitType::land)
				return false;
			const Unit top = fighter::choose_defender(f, u.x(), u.y());
			return top && top.owner() == u.owner();
		});
		const int32_t army_type = the_scenario().rules().build_army_unit();
		const Unit elite_src = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::attack_strength(u) > 0 &&
			       units::defence_strength(u) > 0 &&
			       !units::has_ability(u, biq::UnitType::army);
		});
		h.require(static_cast<bool>(rome) && static_cast<bool>(enemy) && static_cast<bool>(elite_src),
		          "Rome, enemy, and elite template present");
		// Give Rome the Pentagon small wonder (flag 4: larger armies -> capacity 4) so 4 elite members reach 20 HP > 16.
		for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
			if (the_scenario().buildings()[static_cast<uint32_t>(b)].small_wonder_flags() & 4u) {
				// The quiet argument skips the player's modal wonder screen.
				cities::add_or_remove_improvement(rome, b, 1u, 1u);
				break;
			}
		}
		const Unit big_army = players::spawn_unit(player(1), army_type, rome.x(), rome.y(), -1, -1, 1, 0, -1);
		// Load 4 elite units (5 HP each = 20 HP > 16).
		for (int k = 0; k < 4; ++k) {
			const Unit mem = players::spawn_unit(player(1), elite_src.type(), rome.x(), rome.y(), -1, -1, 3, 0, -1);
			mem.experience() = 3;
			units::load(mem, big_army);
		}
		h.require(unit_hp(big_army) > 16, "Army has > 16 HP");
		h.set_game_rng(kSeedA);
		const int32_t v_army_atk = fighter::eval_tile_vulnerability(f, big_army, enemy.x(), enemy.y());
		const int32_t v_army_def = fighter::eval_tile_vulnerability(f, enemy, rome.x(), rome.y());
		Record r;
		r.add("army_hp", unit_hp(big_army))
		 .add("v_army_atk", v_army_atk)
		 .add("v_army_def", v_army_def)
		 .hex("rng", h.game_rng());
		h.check("eval_tile_vulnerability_over_16hp", r);
	}
}

// ---------------------------------------------------------------------------
// 10. Bombardment suite: bombard_roll, collateral_damage, bombard_city,
//     bombard_tile, missile_bombard, special_bombard (#465),
//     check_bombard_target, prepare_bombard, bombard_direction, bombard,
//     cruise_missile, auto_bombard, city_takes_special_bombard (#465),
//     city_stops_stealth_attack (#465).
// ---------------------------------------------------------------------------
void test_bombardment(Harness& h) {
const Fighter f = the_fighter();

	// 10a. Catapult bombardment on huns_fall_of_rome_battles.SAV.
	const auto is_ranged_bombarder = [&](Unit u) {
		const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
		return t.unit_class() == biq::UnitType::land && t.bombard_strength() > 0 && t.bombard_range() > 0 &&
		       t.rate_of_fire() > 0;
	};
	{
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		City arbela = City::none();
		Unit cat = Unit::none();
		int32_t cat_dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, is_ranged_bombarder, arbela, cat, cat_dir);
		(void)cat_dir;
		const Unit non_bomb = find_unit_if([&](Unit u) {
			return u.owner() == 1 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].bombard_strength() == 0;
		});
		h.require(staged && static_cast<bool>(non_bomb), "Adjacent enemy city, catapult, and non-bombarder present");

		h.set_game_rng(kSeedA);
		const bool roll_null = fighter::bombard_roll(f, Unit::none(), arbela.x(), arbela.y());
		const bool roll_zero = fighter::bombard_roll(f, non_bomb, arbela.x(), arbela.y());
		const bool roll_cat1 = fighter::bombard_roll(f, cat, arbela.x(), arbela.y());
		const bool roll_cat2 = fighter::bombard_roll(f, cat, arbela.x(), arbela.y());
		const bool target_ok = units::check_bombard_target(cat, arbela.x(), arbela.y());
		const int32_t bdir = units::bombard_direction(cat, arbela.x(), arbela.y());
		const bool invalid_kind = fighter::bombard_city(f, cat, arbela, 99, 0);

		Record r;
		r.add("roll_null", roll_null)
		 .add("roll_zero", roll_zero)
		 .add("roll_cat1", roll_cat1)
		 .add("roll_cat2", roll_cat2)
		 .add("target_ok", target_ok)
		 .add("bdir", bdir)
		 .add("invalid_kind", invalid_kind)
		 .hex("rng", h.game_rng());
		h.check("bombard_roll_and_queries", r);
	}

	// 10b. bombard_city (population & buildings) and bombard_tile / units::bombard / auto_bombard.
	{
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		City arbela = City::none();
		Unit cat = Unit::none();
		int32_t cat_dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, is_ranged_bombarder, arbela, cat, cat_dir);
		(void)cat_dir;
		const Unit def = staged ? fighter::choose_defender(f, arbela.x(), arbela.y()) : Unit::none();
		h.require(staged && static_cast<bool>(def), "Adjacent enemy city, catapult, defender present");
		player(1).at_war()[static_cast<uint32_t>(arbela.owner().get())] = 1;
		player(static_cast<uint32_t>(arbela.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, arbela.owner());

		const int32_t pop_before = arbela.population().size();
		const int32_t def_hp_before = unit_hp(def);
		h.set_game_rng(kSeedB);
		const bool pop_res = fighter::bombard_city(f, cat, arbela, 0, 2);
		const int32_t pop_after = arbela.population().size();
		const bool bld_res = fighter::bombard_city(f, cat, arbela, 1, 2);
		const bool collat = fighter::collateral_damage(f, cat, def);
		const bool prep = units::prepare_bombard(cat, arbela.x(), arbela.y());
		units::bombard(cat, arbela.x(), arbela.y());
		const int32_t def_hp_after = unit_hp(def);

		Record r;
		r.add("pop_before", pop_before)
		 .add("pop_res", pop_res)
		 .add("pop_after", pop_after)
		 .add("bld_res", bld_res)
		 .add("collat", collat)
		 .add("prep", prep)
		 .add("def_hp_before", def_hp_before)
		 .add("def_hp_after", def_hp_after)
		 .add("cat_attacked", (cat.status().get() & 4u) != 0)
		 .hex("rng", h.game_rng());
		h.check("bombard_city_and_tile", r);
	}

	// 10c. auto_bombard: at war vs at peace resets state.
	{
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		City arbela = City::none();
		Unit cat = Unit::none();
		int32_t cat_dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, is_ranged_bombarder, arbela, cat, cat_dir);
		(void)cat_dir;
		h.require(staged, "Adjacent enemy city and catapult present");
		player(1).at_war()[static_cast<uint32_t>(arbela.owner().get())] = 1;
		player(static_cast<uint32_t>(arbela.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, arbela.owner());

		cat.bombard_x() = arbela.x();
		cat.bombard_y() = arbela.y();
		cat.state() = 0x17;
		h.set_game_rng(kSeedA);
		units::auto_bombard(cat);
		const uint32_t status_war = cat.status();
		const uint32_t rng_war = h.game_rng();

		// At peace -> auto_bombard clears state to 0.
		player(1).at_war()[static_cast<uint32_t>(arbela.owner().get())] = 0;
		cat.status() &= ~4u;
		cat.state() = 0x17;
		units::auto_bombard(cat);

		Record r;
		r.add("war_attacked", (status_war & 4u) != 0)
		 .add("peace_state", cat.state().get())
		 .hex("rng_war", rng_war)
		 .hex("rng_end", h.game_rng());
		h.check("unit_auto_bombard_war_and_peace", r);
	}

	// 10d. Cruise missile (unit_cruise_missile & fighter_missile_bombard) on rome_air_missile_strikes.SAV.
	{
		h.load_save("saves/rome_air_missile_strikes.SAV");
		disable_animations();
		City wash = City::none();
		Unit cm = Unit::none();
		int32_t cm_dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, [&](Unit u) { return units::has_ability(u, biq::UnitType::cruise_missile); }, wash, cm, cm_dir);
		(void)cm_dir;
		h.require(staged, "Enemy city and adjacent Roman cruise missile staged");
		// Put at war so confirm_war never prompts a dialog.
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, wash.owner());

		const int32_t cm_id = cm.id();
		const int32_t target_pop_before = wash.population().size();
		const int32_t enemy_units_before =
		    count_units_if([&](Unit u) { return u.owner() == wash.owner() && u.x() == wash.x() && u.y() == wash.y(); });
		h.set_game_rng(kSeedA);
		units::cruise_missile(cm, wash.x(), wash.y());
		const bool cm_gone = !find_unit(the_unit_list(), cm_id);
		const int32_t enemy_units_after =
		    count_units_if([&](Unit u) { return u.owner() == wash.owner() && u.x() == wash.x() && u.y() == wash.y(); });

		Record r;
		r.add("cm_despawned", cm_gone)
		 .add("pop_before", target_pop_before)
		 .add("pop_after", wash.population().size().get())
		 .add("def_before", enemy_units_before)
		 .add("def_after", enemy_units_after)
		 .hex("rng", h.game_rng());
		h.check("cruise_missile_and_missile_bombard", r);
	}

	// 10e. fighter_special_bombard (#465), city_takes_special_bombard (#465),
	//      and city_stops_stealth_attack (#465).
	{
		h.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations();
		City arbela = City::none();
		Unit cat = Unit::none();
		int32_t dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, is_ranged_bombarder, arbela, cat, dir);
		h.require(staged, "Adjacent enemy city and catapult present");
		the_main_screen().screen_player() = pick_bystander(1, arbela.owner());

		const bool takes_spec = cities::takes_special_bombard(arbela);
		const bool stops_stealth = cities::stops_stealth_attack(arbela);
		const Unit def = fighter::choose_defender(f, arbela.x(), arbela.y());

		// Special bombard against Arbela (city branch) and against an enemy unit outside a city (stack branch).
		h.set_game_rng(kSeedA);
		fighter::special_bombard(f, cat, dir);
		const uint32_t rng_city = h.game_rng();

		// Find an empty land neighbour of catapult and spawn a visible enemy land unit there.
		int32_t open_dir = -1;
		int32_t ox = -1, oy = -1;
		Scratch<int32_t> dx, dy;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), cat.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), cat.y() + dy.get());
			if (!map::in_bounds(the_map(), nx, ny)) continue;
			const Tile t = map::tile_at(nx, ny);
			if (!t.is_water() && !map::city_at(nx, ny) &&
			    !fighter::choose_defender(f, nx, ny)) {
				open_dir = d;
				ox = nx;
				oy = ny;
				break;
			}
		}
		h.require(open_dir >= 1 && static_cast<bool>(def), "Open tile next to catapult found");
		const Unit field_foe = players::spawn_unit(player(arbela.owner()), def.type(), ox, oy, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(field_foe), "Spawned enemy land unit");
		field_foe.unknown_1ed() = 0;
		h.set_game_rng(kSeedC);
		fighter::special_bombard(f, cat, open_dir);

		Record r;
		r.add("takes_spec", takes_spec)
		 .add("stops_stealth", stops_stealth)
		 .hex("rng_city", rng_city)
		 .add("field_flag", field_foe.unknown_1ed().get())
		 .hex("rng_field", h.game_rng());
		h.check("special_bombard_and_city_queries", r);
	}
}

// ---------------------------------------------------------------------------
// 11. Air combat, SAM/interception, air recon, and precision strike
// ---------------------------------------------------------------------------
void test_air_combat_and_missions(Harness& h) {
const Fighter f = the_fighter();

	// 11a. fighter_air_combat & fighter_finish_air_combat across seeds (full-HP and 1-HP interceptor so both win paths run).
	const uint32_t air_seeds[] = {0x10000001u, 0x20000002u, 0x30000003u, 0x40000004u};
	for (int i = 0; i < 4; ++i) {
		h.load_save("saves/rome_air_missile_strikes.SAV");
		disable_animations();
		const Unit fighter_u = find_unit_if([&](Unit u) {
			const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
			return u.owner() > 1 && t.unit_class() == biq::UnitType::air && t.attack() > 0;
		});
		const Unit bomber_u = find_unit_if([&](Unit u) {
			const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
			return u.owner() == 1 && t.unit_class() == biq::UnitType::air && t.bombard_strength() > 0;
		});
		h.require(static_cast<bool>(fighter_u) && static_cast<bool>(bomber_u),
		          "American fighter and Roman bomber present");
		// On the last two cases, damage the fighter to 1 HP so bomber-win outcomes also run.
		if (i >= 2) fighter_u.damage() = units::max_hit_points(fighter_u) - 1;
		const int32_t fid = fighter_u.id(), bid = bomber_u.id();
		const int32_t tx = fighter_u.x(), ty = fighter_u.y();
		h.set_game_rng(air_seeds[i]);
		fighter::air_combat(f, fighter_u, bomber_u, tx, ty);
		const Unit f_after = find_unit(the_unit_list(), fid);
		const Unit b_after = find_unit(the_unit_list(), bid);

		Record r;
		r.add("fighter_alive", static_cast<bool>(f_after))
		 .add("fighter_hp", f_after ? unit_hp(f_after) : 0)
		 .add("bomber_alive", static_cast<bool>(b_after))
		 .add("bomber_hp", b_after ? unit_hp(b_after) : 0)
		 .hex("rng", h.game_rng());
		h.check("air_combat_seed_" + std::to_string(i), r);
	}

	// 11b. unit_try_flying_over_tile (SAM battery in rome_sam_interception.SAV).
	const uint32_t sam_seeds[] = {0x00010000u, 0x20000000u, 0x50000000u, 0x70000000u};
	for (int i = 0; i < 4; ++i) {
		h.load_save("saves/rome_sam_interception.SAV");
		disable_animations();
		const City wash = find_city_if([&](City c) {
			if (c.owner() <= 1) return false;
			for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
				if (the_scenario().buildings()[static_cast<uint32_t>(b)].air_power() > 0 &&
				    cities::has_improvement(c, b, false))
					return true;
			}
			return false;
		});
		const Unit bomber = find_unit_if([&](Unit u) {
			const biq::UnitType t = the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
			return u.owner() == 1 && t.unit_class() == biq::UnitType::air && t.bombard_strength() > 0;
		});
		h.require(static_cast<bool>(wash) && static_cast<bool>(bomber), "Enemy SAM city and Roman bomber present");
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, wash.owner());
		const int32_t bid = bomber.id();
		h.set_game_rng(sam_seeds[i]);
		const bool stopped = units::try_flying_over_tile(bomber, wash.x(), wash.y());
		const Unit after = find_unit(the_unit_list(), bid);

		Record r;
		r.add("stopped", stopped)
		 .add("alive", static_cast<bool>(after))
		 .add("moves_used", after ? after.moves_used().get() : -1)
		 .hex("rng", h.game_rng());
		h.check("sam_try_flying_over_seed_" + std::to_string(i), r);
	}

	// 11c. unit_air_recon, unit_clear_air_recon, unit_can_precision_strike (#465), unit_precision_strike.
	{
		h.load_save("saves/rome_unit_actions.SAV");
		disable_animations();
		const City wash = find_city_if([&](City c) { return c.owner() != 1; });
		const Unit stealth = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::has_ability(u, biq::UnitType::stealth);
		});
		h.require(static_cast<bool>(wash) && static_cast<bool>(stealth),
		          "Washington and Roman Stealth Bomber present");

		h.set_game_rng(kSeedA);
		const bool can_ps_rome = units::can_precision_strike(stealth);
		units::air_recon(stealth, wash.x(), wash.y());
		const bool recon_set = (stealth.status().get() & 0x2000u) != 0 ||
		                       (stealth.recon_x() == wash.x() && stealth.recon_y() == wash.y());
		const Tile t_wash = map::tile_at(wash.x(), wash.y());
		const uint32_t vis_during = t_wash.visible_by_recon();
		units::clear_air_recon(stealth);
		const uint32_t vis_after = t_wash.visible_by_recon();

		// Precision strike against Washington (at war so no dialog).
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;
		stealth.moves_used() = 0;
		const int32_t pop_before = wash.population().size();
		h.set_game_rng(kSeedB);
		units::precision_strike(stealth, wash.x(), wash.y());

		Record r;
		r.add("can_ps_rome", can_ps_rome)
		 .add("recon_set", recon_set)
		 .add("vis_during", (vis_during & (1u << 1)) != 0)
		 .add("vis_after", (vis_after & (1u << 1)) != 0)
		 .add("recon_cleared_xy", stealth.recon_x() == -1 && stealth.recon_y() == -1)
		 .add("pop_before", pop_before)
		 .add("pop_after", wash.population().size().get())
		 .add("attacked_bit", (stealth.status().get() & 4u) != 0)
		 .hex("rng", h.game_rng());
		h.check("air_recon_and_precision_strike", r);
	}
}

// ---------------------------------------------------------------------------
// 12. Nuclear strikes (prepare_nuke, nuke, nuke_intercepted, nuke_blast)
// ---------------------------------------------------------------------------
void test_nuclear(Harness& h) {
// 12a. Direct nuclear blast on rome_nuclear_strikes.SAV.
	{
		h.load_save("saves/rome_nuclear_strikes.SAV");
		disable_animations();
		const City wash = find_city_if([&](City c) { return c.owner() != 1; });
		const Unit icbm = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::has_ability(u, 0x10);
		});
		h.require(static_cast<bool>(wash) && static_cast<bool>(icbm), "Washington and Roman ICBM present");
		// Put at war so prepare_nuke's confirm_war returns true without modal dialog.
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;

		const int32_t icbm_id = icbm.id();
		const int32_t pop_before = wash.population().size();
		const int32_t events_before = the_game().nuclear_events();
		h.set_game_rng(kSeedA);
		const bool prep_ok = units::prepare_nuke(icbm, wash.x(), wash.y());
		units::nuke(icbm, wash.x(), wash.y());

		Record r;
		r.add("prep_ok", prep_ok)
		 .add("icbm_gone", !find_unit(the_unit_list(), icbm_id))
		 .add("events_delta", the_game().nuclear_events() - events_before)
		 .add("pop_before", pop_before)
		 .add("pop_after", wash.population().size().get())
		 .add("nuked_by", player(static_cast<uint32_t>(wash.owner().get())).relations()[1][11].get())
		 .hex("rng", h.game_rng());
		h.check("nuke_blast_direct", r);
	}

	{
		h.load_save("saves/rome_nuclear_strikes.SAV");
		disable_animations();
		const City city = find_city_if([&](City c) { return c.owner() > 1; });
		const Unit missile = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::has_ability(u, 0x10);
		});
		h.require(city && missile, "The game has a foreign city and a Roman ICBM");
		// Use the same citizen creation as the debug city screen's A
		// command. The center of the blast loses half its population
		// rounded down (nuclear.cpp, unit_nuke_blast).
		const int32_t added = 5 - city.population().size();
		h.require(added > 0, "The target can grow to size five");
		cities::add_population(city, added, -1);
		const uint32_t owner = city.owner();
		player(1).at_war()[owner] = 1;
		player(owner).at_war()[1] = 1;
		h.set_game_rng(kSeedA);
		const bool prepared = units::prepare_nuke(missile, city.x(), city.y());
		h.require(prepared, "The two countries are already at war");
		units::nuke(missile, city.x(), city.y());
		const Tile center = map::tile_at(city.x(), city.y());
		h.check("odd_population_at_blast_center", Record()
		        .add("remaining", city.population().size().get())
		        .add("center_polluted", tile::has_pollution(center, 0u))
		        .hex("rng", h.game_rng()));
	}

	// 12b. SDI interception on rome_nuclear_sdi.SAV (target a city whose owner actually holds SDI Defense).
	// SDI intercepts unless the first draw is zero (nuclear.cpp, unit_nuke).
	const uint32_t sdi_seeds[] = {0x00010000u, 0x10000000u, 0u};
	for (int i = 0; i < 3; ++i) {
		h.load_save("saves/rome_nuclear_sdi.SAV");
		disable_animations();
		const City wash = find_city_if([&](City c) {
			return c.owner() > 1 &&
			       players::count_wonders_with_small_flag(player(static_cast<uint32_t>(c.owner().get())), 0x40, City::none()) > 0;
		});
		const Unit icbm = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::has_ability(u, 0x10);
		});
		h.require(static_cast<bool>(wash) && static_cast<bool>(icbm), "Enemy SDI city and Roman ICBM present");
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, wash.owner());

		const int32_t icbm_id = icbm.id();
		const int32_t events_before = the_game().nuclear_events();
		h.set_game_rng(sdi_seeds[i]);
		units::nuke(icbm, wash.x(), wash.y());

		Record r;
		r.add("icbm_gone", !find_unit(the_unit_list(), icbm_id))
		 .add("events_delta", the_game().nuclear_events() - events_before)
		 .add("nuked_by", player(static_cast<uint32_t>(wash.owner().get())).relations()[1][11].get())
		 .hex("rng", h.game_rng());
		h.check("nuke_sdi_seed_" + std::to_string(i), r);
	}
}

// ---------------------------------------------------------------------------
// 13. fighter_apply_zone_of_control
// ---------------------------------------------------------------------------
void test_zone_of_control(Harness& h) {
const Fighter f = the_fighter();

	const uint32_t zoc_seeds[] = {0x11111111u, 0x22222222u, 0x33333333u};
	for (int i = 0; i < 3; ++i) {
		h.load_save("saves/rome_unit_actions.SAV");
		disable_animations();
		City wash = City::none();
		Unit armor = Unit::none();
		int32_t dir = -1;
		const bool staged = find_or_stage_adjacent_siege(1, [&](Unit u) {
			    return units::attack_strength(u) > 0 && units::defence_strength(u) > 0 &&
			           the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			               biq::UnitType::land;
		    }, wash, armor, dir);
		(void)dir;
		h.require(staged, "Roman land unit staged adjacent to enemy city");
		player(1).at_war()[static_cast<uint32_t>(wash.owner().get())] = 1;
		player(static_cast<uint32_t>(wash.owner().get())).at_war()[1] = 1;
		the_main_screen().screen_player() = pick_bystander(1, wash.owner());

		// Ensure Washington has a ZoC-capable defender (spawn an enemy army or ZoC land unit in Washington).
		const int32_t zoc_type = find_unit_type_if([&](biq::UnitType t) {
			return t.unit_class() == biq::UnitType::land && t.zone_of_control() != 0 && t.attack() > 0;
		});
		h.require(zoc_type >= 0, "ZoC land unit type exists");
		const Unit zoc_u = players::spawn_unit(player(wash.owner()), zoc_type, wash.x(), wash.y(), -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(zoc_u), "Spawned ZoC defender");

		// Find a tile adjacent to BOTH armor's tile and Washington.
		int32_t to_x = -1, to_y = -1;
		Scratch<int32_t> dx, dy;
		for (int32_t d = 1; d <= 8; ++d) {
			map::neighbor_offset(d, dx.ptr(), dy.ptr());
			const int32_t nx = map::wrap_x(the_map(), armor.x() + dx.get());
			const int32_t ny = map::wrap_y(the_map(), armor.y() + dy.get());
			if (nx == wash.x() && ny == wash.y()) continue;
			if (!map::in_bounds(the_map(), nx, ny)) continue;
			if (neighbor_dir(nx, ny, wash.x(), wash.y()) >= 1) {
				to_x = nx;
				to_y = ny;
				break;
			}
		}
		h.require(to_x >= 0, "Adjacent ZoC transition tile found");

		const int32_t hp_before = unit_hp(armor);
		h.set_game_rng(zoc_seeds[i]);
		fighter::apply_zone_of_control(f, armor, armor.x(), armor.y(), to_x, to_y);
		Record r;
		r.add("hp_before", hp_before)
		 .add("hp_after", unit_hp(armor))
		 .hex("rng", h.game_rng());
		h.check("zoc_land_seed_" + std::to_string(i), r);
	}

	// Early exits: 1 HP land unit and 0-defence worker never draw RNG.
	{
		h.load_save("saves/rome_unit_actions.SAV");
		const Unit worker = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::defence_strength(u) == 0;
		});
		const Unit land_u = find_unit_if([&](Unit u) {
			return u.owner() == 1 && units::defence_strength(u) > 0 &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			           biq::UnitType::land;
		});
		h.require(static_cast<bool>(worker) && static_cast<bool>(land_u), "Worker and land unit present");
		land_u.damage() = units::max_hit_points(land_u) - 1;
		h.set_game_rng(kSeedA);
		fighter::apply_zone_of_control(f, worker, worker.x(), worker.y(), worker.x() + 1, worker.y() + 1);
		fighter::apply_zone_of_control(f, land_u, land_u.x(), land_u.y(), land_u.x() + 1, land_u.y() + 1);
		Record r;
		r.add("land_hp", unit_hp(land_u)).hex("rng", h.game_rng());
		h.check("zoc_early_exits", r);
	}
}

// ---------------------------------------------------------------------------
// 14. Post-battle city fates: capture_city, do_capture_city, raze_captured_city,
//     choose_capital, lose_spaceship, capture_citizens, citizen_set_owner,
//     citizen_set_resisting, city_raze, city_remove_population,
//     city_sell_improvement, city_set_shields, city_destroy_building,
//     city_despawn_sea_and_air_units.
// ---------------------------------------------------------------------------
void test_city_capture_and_raze(Harness& h) {
// 14a. player_do_capture_city, city_capture_citizens, citizen_set_owner, citizen_set_resisting.
	{
		h.load_save("saves/rome_city_fate.SAV");
		disable_animations();
		const City target = find_city_if([&](City c) {
			return c.owner() > 1 && c.population().size() >= 2;
		});
		h.require(static_cast<bool>(target), "Non-Roman size>=2 city present");
		const int32_t old_owner = target.owner();
		the_main_screen().screen_player() = pick_bystander(1, old_owner);
		const int32_t pop_before = target.population().size();

		h.set_game_rng(kSeedA);
		const bool cap_ret = players::do_capture_city(player(1), target, true, false);
		int32_t resisting = 0;
		const IdList citizens = target.citizens();
		Citizen first_c = Citizen::none();
		for (int32_t i = 0; i <= citizens.last(); ++i) {
			const Citizen z = find_citizen(citizens, i);
			if (!z) continue;
			if (!first_c) first_c = z;
			if (z.status() & 1u) ++resisting;
		}
		h.require(static_cast<bool>(first_c), "Captured city has a citizen");
		citizens::set_resisting(first_c, false);
		const uint32_t status_after_calm = first_c.status();
		citizens::set_owner(first_c, 1);
		const int32_t owner_after_set = first_c.owner_race();

		Record r;
		r.add("cap_ret", cap_ret)
		 .add("new_owner", target.owner().get())
		 .add("old_owner", old_owner)
		 .add("pop_before", pop_before)
		 .add("pop_after", target.population().size().get())
		 .add("resisting", resisting)
		 .add("calm_bit", (status_after_calm & 1u) != 0)
		 .add("citizen_owner", owner_after_set)
		 .hex("rng", h.game_rng());
		h.check("do_capture_city_and_citizens", r);
	}

	// 14b. player_capture_city barbarian raid path (player 0 -> bystander screen_player skips raid popup).
	{
		h.load_save("saves/rome_city_fate.SAV");
		disable_animations();
		const Unit barb = find_unit_if([&](Unit u) { return u.owner() == 0; });
		const City rome_city = find_city_if([&](City c) {
			return c.owner() == 1 && c.population().size() >= 2;
		});
		h.require(static_cast<bool>(barb) && static_cast<bool>(rome_city), "Barbarian unit and Roman city present");
		the_main_screen().screen_player() = pick_bystander(1);
		const int32_t gold_before = player_gold(player(1));
		const int32_t pop_before = rome_city.population().size();
		h.set_game_rng(kSeedA);
		const bool raid_ret = players::capture_city(player(0), rome_city, barb, true, false);
		Record r;
		r.add("raid_ret", raid_ret)
		 .add("owner_still", rome_city.owner().get())
		 .add("gold_delta", player_gold(player(1)) - gold_before)
		 .add("pop_delta", rome_city.population().size() - pop_before)
		 .hex("rng", h.game_rng());
		h.check("capture_city_barbarian_raid", r);
	}

	// 14c. player_raze_captured_city & city_raze (slaves, city count, tile cleanup).
	{
		h.load_save("saves/rome_city_fate.SAV");
		disable_animations();
		const City victim = find_city_if([&](City c) {
			return c.owner() == 1 && c.id() != player(1).capital() && c.population().size() >= 4;
		});
		const int32_t taker_id = pick_bystander(1);
		h.require(static_cast<bool>(victim) && taker_id != 1, "Non-capital size>=4 Roman city and active taker present");
		the_main_screen().screen_player() = pick_bystander(1, taker_id);
		const int32_t cid = victim.id();
		const int32_t cx = victim.x(), cy = victim.y();
		const int32_t rome_cities_before = player(1).city_count();
		const int32_t taker_units_before = count_units_if([&](Unit u) { return u.owner() == taker_id; });

		h.set_game_rng(kSeedA);
		players::raze_captured_city(player(taker_id), victim);
		const bool city_gone = !find_city(the_city_list(), cid);
		const int32_t taker_units_after = count_units_if([&](Unit u) { return u.owner() == taker_id; });

		Record r;
		r.add("city_gone", city_gone)
		 .add("tile_has_city", static_cast<bool>(map::city_at(cx, cy)))
		 .add("rome_cities_delta", player(1).city_count() - rome_cities_before)
		 .add("slaves_spawned", taker_units_after - taker_units_before)
		 .hex("rng", h.game_rng());
		h.check("raze_captured_city_and_slaves", r);
	}

	// 14d. player_choose_capital & player_lose_spaceship on celts_space_race.SAV.
	{
		h.load_save("saves/celts_space_race.SAV");
		disable_animations();
		const Player celts = player(1);
		const int32_t old_cap_id = celts.capital();
		const City old_cap = find_city(the_city_list(), old_cap_id);
		h.require(static_cast<bool>(old_cap), "Celts capital present");
		const int32_t part_count = the_scenario().rules().spaceship_part_count();
		int32_t parts_before = 0;
		for (int32_t i = 0; i < part_count; ++i)
			parts_before += celts.spaceship_parts()[static_cast<uint32_t>(i)].get();

		// Switch screen_player to an AI player so lose_spaceship does not open a human popup.
		the_main_screen().screen_player() = 2;
		h.set_game_rng(kSeedA);
		players::lose_spaceship(celts, 3);
		int32_t parts_after = 0;
		for (int32_t i = 0; i < part_count; ++i)
			parts_after += celts.spaceship_parts()[static_cast<uint32_t>(i)].get();

		players::choose_capital(celts, old_cap);
		const int32_t new_cap_id = celts.capital();

		Record r;
		r.add("parts_before", parts_before)
		 .add("parts_after", parts_after)
		 .add("old_cap", old_cap_id)
		 .add("new_cap", new_cap_id)
		 .add("cap_changed", new_cap_id != old_cap_id && new_cap_id >= 0)
		 .hex("rng", h.game_rng());
		h.check("choose_capital_and_lose_spaceship", r);
	}

	// 14e. city_remove_population, city_set_shields, city_sell_improvement,
	//      city_destroy_building, city_despawn_sea_and_air_units.
	{
		h.load_save("saves/rome_unit_actions.SAV");
		disable_animations();
		const City rome = find_city_if([&](City c) { return c.owner() == 1; });
		h.require(static_cast<bool>(rome), "Rome present");

		// set_shields clamping.
		cities::set_shields(rome, 99999);
		const int32_t shields_clamped = rome.shields();
		cities::set_shields(rome, 7);
		const int32_t shields_set = rome.shields();

		// Find an improvement present in Rome to sell, plus add another to destroy.
		int32_t owned_b = -1;
		for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
			const uint32_t ch = the_scenario().buildings()[static_cast<uint32_t>(b)].characteristics();
			if ((ch & biq::Building::wonder) == 0 && (ch & biq::Building::small_wonder) == 0 &&
			    (ch & biq::Building::center_of_empire) == 0 &&
			    cities::has_improvement(rome, b, false)) {
				owned_b = b;
				break;
			}
		}
		h.require(owned_b >= 0, "Sellable improvement present in Rome");
		const int32_t gold_before = player_gold(player(1));
		h.set_game_rng(kSeedA);
		cities::sell_improvement(rome, owned_b, 1u);
		const bool still_has_sold = cities::has_improvement(rome, owned_b, false);
		const int32_t gold_gain = player_gold(player(1)) - gold_before;

		// Add improvement back and destroy it with city_destroy_building.
		cities::add_or_remove_improvement(rome, owned_b, 1u, 0u);
		const bool destroyed_b = cities::destroy_building(rome, 2);

		// remove_population on a size>=2 city (grow Rome first if needed).
		if (rome.population().size() < 3) cities::add_population(rome, 2, -1);
		const int32_t pop_before = rome.population().size();
		const int32_t removed = cities::remove_population(rome, 1, -1, false);
		const int32_t pop_after = rome.population().size();

		// despawn_sea_and_air_units clears air units in Rome.
		const int32_t air_before = count_units_if([&](Unit u) {
			return u.x() == rome.x() && u.y() == rome.y() &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			           biq::UnitType::air;
		});
		cities::despawn_sea_and_air_units(rome, 2);
		const int32_t air_after = count_units_if([&](Unit u) {
			return u.x() == rome.x() && u.y() == rome.y() &&
			       the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())].unit_class() ==
			           biq::UnitType::air;
		});

		Record r;
		r.add("shields_clamped", shields_clamped)
		 .add("shields_set", shields_set)
		 .add("still_has_sold", still_has_sold)
		 .add("gold_gain", gold_gain)
		 .add("destroyed_b", destroyed_b)
		 .add("pop_before", pop_before)
		 .add("removed", removed)
		 .add("pop_after", pop_after)
		 .add("air_before", air_before)
		 .add("air_after", air_after)
		 .hex("rng", h.game_rng());
		h.check("city_losses_and_despawn", r);
	}
}

void test_naval_enslavement(Harness& h) {
constexpr uint32_t elite_naval_victory = 0x100;
	for (const uint32_t seed : {0u, 0x10000u}) {
		h.load_save("saves/rome_unit_actions.SAV");
		const int32_t privateer = find_unit_type_if([&](biq::UnitType t) {
			return t.name().get() == "Privateer" && t.enslave_results_in() != -1;
		});
		const Unit victim = find_unit_if([&](Unit unit) {
			return unit.owner() == 1 && the_scenario().unit_types()[static_cast<uint32_t>(unit.type().get())]
			       .unit_class() == biq::UnitType::sea && map::tile_at(unit.x(), unit.y()).is_water();
		});
		h.require(privateer >= 0 && victim, "Standard rules include Privateers and Rome has a sea unit");
		const biq::UnitType type = the_scenario().unit_types()[static_cast<uint32_t>(privateer)];
		const int32_t result_type = type.enslave_results_in();
		const int32_t owner = 5;
		h.require(!(player(owner).flags() & elite_naval_victory), "America has yet to score an elite naval victory");
		const Map map = the_map();
		Scratch<int32_t> dx, dy;
		Unit winner = Unit::none();
		for (int32_t dir = 1; dir <= 8; ++dir) {
			map::neighbor_offset(dir, dx.ptr(), dy.ptr());
			const int32_t x = map::wrap_x(map, victim.x() + dx.get());
			const int32_t y = map::wrap_y(map, victim.y() + dy.get());
			if (!map::in_bounds(map, x, y)) continue;
			const Tile tile = map::tile_at(x, y);
			if (!tile.is_water() || tile.unit() != -1) continue;
			winner = players::spawn_unit(player(owner), privateer, x, y, -1, -1, 3, 0, -1);
			break;
		}
		h.require(static_cast<bool>(winner), "Privateer on a water tile");
		winner.experience() = 3;
		const auto count = [&] {
			return count_units_if([&](Unit unit) { return unit.owner() == owner && unit.type() == result_type; });
		};
		const int32_t before = count();
		h.set_game_rng(seed);
		// The original scores an elite naval victory and checks one draw
		// against 33 for a Privateer's captured ship (combat_credit.cpp,
		// unit_score_kill).
		units::score_kill(winner, victim, true);
		h.check("unit_score_kill", "0x005bef00", seed == 0 ? "naval_capture" : "naval_no_capture",
		        Record().add("new_units", count() - before)
		        .add("elite_sea", (player(owner).flags() & elite_naval_victory) != 0).hex("rng", h.game_rng()));
	}
}

void test_leader_rolls(Harness& h) {
struct Case {
		const char* name;
		bool advances;
		bool heroic_epic;
		uint32_t rng;
	};
	// The original's draw (0x005bf59d) uses 16 or 32 without the
	// small wonder, and 12 or 24 with it. These seeds give different
	// outcomes on opposite sides of each threshold.
	constexpr Case cases[] = {
		{"advance_can_make_leader", true, false, 0x4043a683},
		{"defend_needs_better_roll", false, false, 0x4043a683},
		{"advance_without_epic_misses", true, false, 0xdbe3a683},
		{"advance_with_epic_hits", true, true, 0xdbe3a683},
		{"defend_without_epic_misses", false, false, 0x65e7a683},
		{"defend_with_epic_hits", false, true, 0x65e7a683},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/rome_multiplayer.SAV");
		const Scenario rules = the_scenario();
		constexpr int32_t spain = 6, america = 5;
		const Player victor = player(spain), rival = player(america);
		const City madrid = find_city(the_city_list(), victor.capital());
		h.require(madrid && madrid.name().get() == "Madrid" &&
		          !(the_game().human_players() & ((1u << spain) | (1u << america))), "The saved cities belong to two AI civilizations");
		const int32_t warrior_type = find_unit_type_if([](biq::UnitType type) { return type.name().get() == "Warrior"; });
		const int32_t rifleman_type = find_unit_type_if([](biq::UnitType type) { return type.name().get() == "Rifleman"; });
		h.require(warrior_type >= 0 && rifleman_type >= 0, "The fixture has the stock land units");
		const Tile approach = map::tile_at(30, 54);
		h.require(!approach.is_water() && approach.unit() == -1 && !tile::has_city(approach),
		          "The tile outside Madrid is clear land");
		// The debug creator at 0x004e6cb0 places both land units in
		// their combat positions. Both rivals remain computer players.
		const Unit warrior = players::spawn_unit(victor, warrior_type, madrid.x(), madrid.y(), -1, -1, 0, 0, -1);
		const Unit opponent = players::spawn_unit(rival, rifleman_type, 30, 54, -1, -1, 0, 0, -1);
		h.require(warrior && opponent && !(warrior.status() & Unit::made_leader), "The fighters are adjacent");
		players::declare_war(victor, america, 0);
		const int32_t leader = rules.rules().battle_created_unit();
		h.require(leader >= 0 && victor.unit_type_counts()[leader] == 0, "Spain has room for its first leader");
		if (sample.heroic_epic) {
			int32_t epic = -1;
			for (int32_t id = 0; id < rules.building_count(); ++id)
				if (rules.buildings()[id].name().get() == "Heroic Epic") epic = id;
			h.require(epic >= 0, "The stock Heroic Epic is available");
			// The City Form's B command (0x0041f6d0) adds a building
			// a scenario could place in the city before play.
			cities::add_or_remove_improvement(madrid, epic, 1u, 1u);
		}
		const bool has_epic = players::count_wonders_with_small_flag(victor, 1, City::none()) > 0;
		h.require(has_epic == sample.heroic_epic, "Only the cases with the Epic get its bonus");
		warrior.experience() = 3;
		h.set_game_rng(sample.rng);
		h.set_crt_rng(kSeedA);
		units::score_kill(warrior, opponent, sample.advances);
		h.check(sample.name, Record().add("unit", warrior.id().get()).add("victim", opponent.id().get())
		        .add("leaders", victor.unit_type_counts()[leader].get()).add("marked", (warrior.status() & Unit::made_leader) != 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("combat", "unit_score_kill", "0x005bef00", test_leader_rolls);

Unit spawn_galley_near(Player owner, Unit target) {
	const Map map = the_map();
	Scratch<int32_t> dx, dy;
	for (int32_t direction = 1; direction <= 8; ++direction) {
		map::neighbor_offset(direction, dx.ptr(), dy.ptr());
		const int32_t x = map::wrap_x(map, target.x() + dx.get());
		const int32_t y = map::wrap_y(map, target.y() + dy.get());
		if (!map::in_bounds(map, x, y)) continue;
		const Tile tile = map::tile_at(x, y);
		if (!tile.is_water() || tile.unit() != -1) continue;
		// The debug unit creator calls this spawn at 0x004e6cb0.
		return players::spawn_unit(owner, target.type(), x, y, -1, -1, 0, 0, -1);
	}
	return Unit::none();
}

void test_naval_flag_capture(Harness& h) {
for (const bool capture_any : {true, false}) {
		h.load_save("saves/middle_ages_flags.SAV");
		const Scenario scenario = the_scenario();
		const IdList units = the_unit_list();
		const Unit victim = find_unit(units, 183), captive = find_unit(units, 184);
		constexpr uint32_t winner_id = 3;
		const Player winner = player(winner_id);
		h.require(victim && captive && captive.container() == victim.id() && captive.captive_race() != -1 &&
		          map::tile_at(victim.x(), victim.y()).is_water() && victim.owner() != winner_id,
		          "The saved Galley carries a captured flag at sea");
		h.require((the_game().flags() & 0x24000) && scenario.game_setup().capture_any_flag(),
		          "The original Middle Ages game enables naval flag capture");
		players::declare_war(winner, victim.owner(), 0);
		const int32_t ship_type = victim.type(), captive_type = captive.type(), captive_race = captive.captive_race();
		const biq::UnitType type = scenario.unit_types()[ship_type];
		h.require(type.unit_class() == biq::UnitType::sea, "The Galley is a sea unit");
		// PRTO reads the unit actions and enslavement result (0x005e54b0).
		// Give these Galleys a naval capture action, and vary the original
		// GAME option for capturing any flag (0x005e26e0).
		RuleEdits<uint32_t> actions;
		const Field<uint32_t> special = type.actions()[biq::UnitType::special_actions];
		actions.set(special, special.get() | 0x10040000u);
		RuleEdits<int32_t> result;
		result.set(type.enslave_results_in(), ship_type);
		RuleEdits<uint8_t> options;
		options.set(scenario.game_setup().capture_any_flag(), uint8_t{capture_any});

		const Unit attacker = spawn_galley_near(winner, victim);
		h.require(static_cast<bool>(attacker), "The rival Galley can attack from adjacent water");
		// A veteran ship can reach Elite through the original victory
		// promotion at 0x005bef00. Start from that experience level.
		attacker.experience() = 3;
		struct Counts { int32_t ships = 0, flags = 0, aboard = 0; };
		const auto count = [&] {
			Counts totals;
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit unit = find_unit(units, id);
				if (!unit || unit.owner() != winner_id) continue;
				if (unit.type() == ship_type) ++totals.ships;
				if (unit.type() != captive_type || unit.captive_race() != captive_race) continue;
				++totals.flags;
				const Unit carrier = find_unit(units, unit.container());
				if (carrier && carrier.owner() == winner_id && carrier.type() == ship_type) ++totals.aboard;
			}
			return totals;
		};
		const Counts before = count();
		h.set_game_rng(0x10000);
		h.set_crt_rng(kSeedA);
		// 0x005bef00 awards the ship and its flag before considering the
		// ordinary capture roll. This seed misses the ordinary roll.
		units::score_kill(attacker, victim, true);
		const Counts after = count();
		h.check(capture_any ? "captures_ship_and_carried_flag" : "ordinary_naval_capture_misses",
		        Record().add("victim", victim.id().get()).add("flag", captive.id().get()).add("winner_owner", winner_id)
		        .add("new_ships", after.ships - before.ships).add("new_flags", after.flags - before.flags)
		        .add("aboard", after.aboard - before.aboard).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_return_flag_from_sunk_transport(Harness& h) {
h.load_save("saves/middle_ages_flags.SAV");
	const IdList units = the_unit_list();
	const Unit galley = find_unit(units, 183), carrier = find_unit(units, 184);
	const Scenario scenario = the_scenario();
	const biq::GameSetup setup = scenario.game_setup();
	h.require(galley && carrier && carrier.container() == galley.id() && carrier.captive_race() != -1 &&
	          map::tile_at(galley.x(), galley.y()).is_water() && setup.capture_any_flag(),
	          "The saved Galley carries a relic bearer at sea");
	const int32_t flag_type = carrier.captive_type();
	const biq::Civilization flag_civ = scenario.civilizations()[carrier.captive_race()];
	const int32_t flag_owner = static_cast<int8_t>(biq::civilization::player(flag_civ));
	h.require(flag_owner > 0, "The relic belongs to an active civilization");
	const City capital = find_city(the_city_list(), player(flag_owner).capital());
	h.require(static_cast<bool>(capital), "The relic's civilization has its capital");
	const auto count_home_flags = [&] {
		return count_units_if([&](Unit flag) {
			return flag.owner() == flag_owner && flag.type() == flag_type &&
			       flag.x() == capital.x().get() && flag.y() == capital.y().get();
		});
	};

	const Player franks = player(3);
	h.require(galley.owner() != franks.id(), "The Frankish ship can attack the German transport");
	players::declare_war(franks, galley.owner(), 0);
	h.require(franks.at_war()[galley.owner()], "The original declaration puts the ships at war");
	const Unit attacker = spawn_galley_near(franks, galley);
	h.require(static_cast<bool>(attacker), "A Frankish Galley can approach over clear water");
	const int32_t direction = neighbor_dir(attacker.x(), attacker.y(), galley.x(), galley.y());
	h.require(direction > 0 && direction <= 8, "The Galleys are adjacent");

	// With the GAME option to capture any flag off (0x005e26e0),
	// the passenger's death at sea returns the flag through 0x005bbdb7.
	RuleEdits<uint8_t> options;
	options.set(setup.capture_any_flag(), 0);
	// Earlier combat can leave a transport at its last hit point.
	galley.damage() = units::max_hit_points(galley) - 1;
	// PRTO permits a custom ship attack (0x005e54b0). High attack
	// against normal defence makes the sinking reproducible.
	RuleEdits<int32_t> stats;
	stats.set(scenario.unit_types()[attacker.type()].attack(), 99);
	disable_animations();
	h.set_game_rng(1u);
	h.set_crt_rng(kSeedA);
	const int32_t initial = count_home_flags();
	const bool won = fighter::fight(the_fighter(), attacker, direction, Unit::none());
	h.check("flag_returned_from_sunken_transport", Record().add("won", won)
	        .add("transport_lost", !find_unit(units, 183)).add("carrier_lost", !find_unit(units, 184))
	        .add("flag_owner", flag_owner).add("capital", capital.name().get())
	        .add("returned", count_home_flags() - initial).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("combat", "player_spawn_at_capital", "0x0056afb0", test_return_flag_from_sunk_transport);
CIV3_RULE_TEST("combat", "unit_score_kill", "0x005bef00", test_naval_flag_capture);
CIV3_RULE_TEST("combat", "fighter_fight", "0x004a53a0", test_army_attacker_switch);
CIV3_RULE_TEST("combat", "unit_score_kill_privateer", "0x005bef00", test_naval_enslavement);
CIV3_RULE_TEST("combat", "fighter_prefer_comparators", "0x004a11f0", test_prefer_comparators);
CIV3_RULE_TEST("combat", "fighter_defender_selection", "0x004a1590", test_defender_selection);
CIV3_RULE_TEST("combat", "fighter_defensive_bombarder", "0x004a1ae0", test_defensive_bombard);
CIV3_RULE_TEST("combat", "fighter_begin_and_opponent", "0x004a47c0", test_begin_and_opponent);
CIV3_RULE_TEST("combat", "unit_army_fighter", "0x005bce60", test_army_fighter);
CIV3_RULE_TEST("combat", "unit_retreat", "0x005bfb60", test_unit_retreat);
CIV3_RULE_TEST("combat", "unit_score_kill", "0x005bef00", test_score_kill);
CIV3_RULE_TEST("combat", "fighter_fight", "0x004a53a0", test_fight_and_after_win);
CIV3_RULE_TEST("combat", "fighter_eval_tile_vulnerability", "0x004a7280", test_eval_tile_vulnerability);
CIV3_RULE_TEST("combat", "fighter_bombardment", "0x004a2460", test_bombardment);
CIV3_RULE_TEST("combat", "fighter_air_combat", "0x004a4520", test_air_combat_and_missions);
CIV3_RULE_TEST("combat", "unit_nuke", "0x005b3d10", test_nuclear);
CIV3_RULE_TEST("combat", "fighter_apply_zone_of_control", "0x004a76b0", test_zone_of_control);
CIV3_RULE_TEST("combat", "city_capture_and_raze", "0x00563410", test_city_capture_and_raze);

} // namespace
