// A player's start at a new game (civ3/include/civ3/game/new_game.h,
// docs/re/players.md, "A new game's start"): its arrays and fields reset,
// its units, cities and colonies removed, its relations with every other
// player started anew, and where it is in the game its arrays allocated,
// its techs given and its first units placed at its start location. The
// code is the same in both releases but for the compilers' arrangement of
// it: GOG's frame is larger, and it calls the arrays' clear a second time
// without setting ecx again, which the first call leaves as it was.
//
// The treasury's split draws on timeGetTime, as every change of it does
// (players::split_treasury). The original reads its LEAD record, the
// scenario's arrays and its own fields again after each call, and so does
// this. The start units' count and type are read inline where the original
// calls the LEAD record's two accessors (0x005f42e0 and 0x005f42f0 /
// 0x005e4a80 and 0x005e4a90), which only read them.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(player_free_arrays);
CIV3_RECOMPILED(player_allocate_arrays);
CIV3_RECOMPILED(player_clear_arrays);
CIV3_RECOMPILED(player_free_landmass_arrays);
CIV3_RECOMPILED(player_allocate_landmass_arrays);
CIV3_RECOMPILED(player_set_capital);
CIV3_RECOMPILED(player_can_build_unit);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(map_add_victory_location);
CIV3_RECOMPILED(main_screen_center_on);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Ptr;
using civ3::Scenario;
using civ3::Unit;
using civ3::biq::Civilization;
using civ3::biq::Leader;
using civ3::biq::Tech;
using civ3::biq::UnitType;
using rc::Cpu;
namespace globals = civ3::globals;

constexpr uint32_t none = 0xFFFFFFFFu;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

// The game's flags of regicide and mass regicide (seven kings), of the flag
// games (a flag unit to keep) and of the victory point games (a victory
// location at the start).
constexpr uint32_t regicide_games = 0x1800, mass_regicide = 0x1000, flag_games = 0x24000,
                   victory_point_games = 0x22000;
constexpr int32_t mass_kings = 7, one_king = 1;
// A LEAD record's difficulty that stands for the game's (a person's) or the
// RULE's default (an AI's).
constexpr int32_t game_difficulty = -2;
// The rates a player starts with, in tenths: no luxury, half science and
// half tax.
constexpr int32_t start_rate = 5;
// The player's flags as it starts [guess: which bit].
constexpr uint32_t start_flags = 4;
// The units by AI strategy that the start clears: the first 18 of saves
// before minor 1 and two more, not all 32.
constexpr uint32_t strategies_cleared = 20;
// The record version that its record's write writes.
constexpr int32_t record_version = Player::current_record_version;
// The trait of the civilizations that start with a scout (C3X's bit 2,
// expansionist).
constexpr uint32_t expansionist = 2;
// The free techs of a civilization (Civilization::get_free_tech).
constexpr uint32_t free_tech_count = 4;
// The deal every player starts with toward each other: its header for no
// more turns than the present, then one item of kind 0 [guess: peace].
constexpr int32_t deal_header_kind = -1, deal_header_turns = 0;
// The pairs of unknown_10b0, of which the start clears the second dwords.
constexpr uint32_t pairs_10b0 = 9;

// A part of a field that the original writes alone: a byte or a word at
// `offset` in the player.
template <class T> Field<T> at(const Player& p, uint32_t offset) { return {p.mem, p.addr + offset}; }
constexpr uint32_t off_unknown_188 = offsetof(Player::Layout, unknown_188),
                   off_unknown_ad = offsetof(Player::Layout, unknown_ad),
                   off_score = offsetof(Player::Layout, score), off_unknown_50 = offsetof(Player::Layout, unknown_50),
                   off_password = offsetof(Player::Layout, password),
                   off_leader_name = offsetof(Player::Layout, custom_leader_name),
                   off_leader_title = offsetof(Player::Layout, custom_leader_title),
                   off_formal_name = offsetof(Player::Layout, custom_formal_name),
                   off_noun = offsetof(Player::Layout, custom_noun),
                   off_adjective = offsetof(Player::Layout, custom_adjective);

Scenario scenario(const Cpu& c) { return civ3::the_scenario(c); }
// Whether the scenario has LEAD records that set up the players, as the
// original tests it before each use of them.
bool has_leaders(const Cpu& c) { return scenario(c).leader_count() > 0 && scenario(c).first_human_player() > -1; }
Leader leader(const Cpu& c, int32_t index) { return scenario(c).leaders()[u32(index)]; }
int32_t tech_count(const Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_tech_count); }
Tech tech(const Cpu& c, int32_t t) { return Ptr<Tech>(c.mem, globals::scenario_techs)[u32(t)]; }
UnitType unit_type(const Cpu& c, int32_t t) { return Ptr<UnitType>(c.mem, globals::scenario_unit_types)[u32(t)]; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return Ptr<Civilization>(c.mem, globals::scenario_civilizations)[u32(race)];
}
// Whether it knows a tech, by the game's mask of those who know it; the
// tech count, no tech, it does not, as the original's tests go.
bool knows(const Cpu& c, const Player& p, int32_t t) {
	return t != tech_count(c) && (u32(civ3::the_game(c).per_tech_1()[u32(t)].get()) & bit(p.id())) != 0;
}
void give(Cpu& c, Player p, int32_t t) { civ3::direct<civ3::players::unlock_technology>(c, p, t, 0u, 1u, 0u); }

// The unit type it starts with for `type`: the last of the types that
// `type` upgrades to in turn that it can build, or `type` itself.
int32_t best_upgrade(Cpu& c, const Player& p, int32_t type) {
	int32_t best = type;
	for (int32_t next = unit_type(c, type).upgrade_to(); next != -1; next = unit_type(c, next).upgrade_to()) {
		if (static_cast<uint8_t>(civ3::method_at(c, 0, civ3_player_can_build_unit, p.addr, {u32(next), 0, 0})))
			best = next;
	}
	return best;
}
void spawn(Cpu& c, const Player& p, int32_t type, uint32_t x, uint32_t y) {
	civ3::method_at(c, 0, civ3_player_spawn_unit, p.addr, {u32(type), x, y, none, none, 0, 0, none});
}
void enter_eras(Cpu& c, Player p) {
	while (civ3::direct<civ3::players::advance_era>(c, p)) civ3::direct<civ3::players::enter_new_era>(c, p, 1u, 1u);
}

// Its difficulty: a person's the game's, an AI's the RULE's default.
int32_t default_difficulty(const Cpu& c, const Player& p) {
	return (civ3::the_game(c).human_players() & bit(p.id())) ? civ3::the_game(c).difficulty().get()
	                                                           : scenario(c).rules().default_difficulty().get();
}

// Its units, cities and colonies, each the list's object owned by it,
// looked up again after each removal, which can change the list.
void remove_holdings(Cpu& c, Player p) {
	const IdList units = civ3::the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u{c.mem, units.object(i)};
		if (u && u.owner() == p.id())
			civ3::direct<civ3::units::despawn>(c, u, 0, false, false, false, false, false, false);
	}
	const IdList cities = civ3::the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city{c.mem, cities.object(i)};
		if (city && int32_t{city.owner()} == p.id()) civ3::direct<civ3::cities::raze>(c, city, 0, false);
	}
	const IdList colonies(c, globals::colony_list);
	for (int32_t i = 0; i <= colonies.last(); ++i) {
		const MapBuilding colony{c.mem, colonies.object(i)};
		if (colony && int32_t{colony.owner()} == p.id()) civ3::direct<civ3::buildings::remove_colony>(c, colony, true);
	}
}

// Its relations with player k: cleared, at war only between the barbarians
// and the others, its deals with k (the list emptied as the original
// inlines triple_list_clear) given the start's deal unless one of the two
// is the barbarians or k is itself.
void reset_relations(Cpu& c, Player p, int32_t k) {
	const uint32_t q = u32(k);
	for (uint32_t r = 0; r < 19; ++r) p.relations()[q][r] = 0;
	p.unknown_b30()[q] = 0;
	p.unknown_bb0()[q] = 0;
	p.unknown_c30()[q] = 0;
	p.unknown_cb0()[q] = 0;
	const int32_t id = p.id();
	p.at_war()[q] = (id == 0 || k == 0) && k != id ? 1 : 0;
	p.embassy()[q] = 0;
	p.spy()[q] = 0;
	p.unknown_d90()[q] = 0;
	p.unknown_db0()[q] = 0;
	p.unknown_e30()[q] = 0;
	p.contact()[q] = 0;
	p.treaties()[q] = 0;
	p.alliances()[q] = 0;
	p.embargoes()[q] = 0;
	civ3::direct<civ3::triple_list::clear>(c, p.lists()[q]);
	p.unknown_1510()[q] = 0;
	p.unknown_1530()[q] = -1;
	p.unknown_130d()[q] = 0;
	p.unknown_1330()[q] = -1;
	p.unknown_13b0()[q] = -1;
	p.unknown_1430()[q] = -1;
	p.unknown_14b0()[q] = 0;
	p.unknown_14d0()[q] = 0;
	p.unknown_14f0()[q] = 0;
	civ3::direct<civ3::triple_list::clear>(c, p.lists_1cd0()[q]);
	civ3::direct<civ3::triple_list::clear>(c, p.lists_1ed0()[q]);
	p.unknown_11e4()[q] = 0;
	if (p.id() != 0 && k != 0 && k != p.id()) {
		// The header that 0x0050ab00 / 0x00500ec0 appends (a deal ending
		// deal_header_turns from now), as diplomacy's deals have it, counting
		// its one item.
		civ3::direct<civ3::triple_list::append>(c, p.lists()[q], deal_header_kind, 0,
		                                        static_cast<int32_t>(u32(civ3::the_game(c).turn()) + u32(deal_header_turns)));
		civ3::TripleNode{c.mem, p.lists()[q].tail().get()}.item()[1] = 1;
		civ3::direct<civ3::triple_list::append>(c, p.lists()[q], 0, 0, 0);
	}
}

} // namespace

namespace civ3::players {

void start(Cpu& c, Player p, int32_t race) {
	method_at(c, 0, civ3_player_free_arrays, p.addr);
	method_at(c, 0, civ3_player_free_landmass_arrays, p.addr);
	method_at(c, 0, civ3_player_allocate_landmass_arrays, p.addr, {0});
	p.race() = race;
	p.unknown_24() = 0;
	p.unknown_28() = 0;
	for (uint32_t k = 0; k < 4; ++k) p.victory_points()[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) p.unknown_15b8()[k] = 0;
	p.capital_loss_turns() = 0;
	p.capital_taker() = -1;
	// Only the low word, as the original writes it.
	at<uint16_t>(p, off_unknown_188) = 0;
	method_at(c, 0, civ3_player_set_capital, p.addr, {0});
	p.culture().unknown_1c() = 0;
	p.culture().total() = 0;
	p.culture().unknown_24() = 0;
	p.culture().unknown_28() = p.id();
	p.espionage()[0].owner() = p.id();
	p.espionage()[1].owner() = p.id();
	p.mobilized() = 0;
	p.tiles_discovered() = 0;
	p.unknown_ac() = 0;
	at<uint8_t>(p, off_unknown_ad) = 0;
	at<uint8_t>(p, off_unknown_ad + 0x20) = 0;
	p.unknown_f0() = -1;
	p.ring().start() = 0;
	p.ring().count() = 0;
	p.ring().changed() = 1;
	p.unknown_9c() = 0;

	// Its treasury, government and difficulty: its LEAD record's (by its id
	// less one, the barbarians aside), else the RULE's.
	const int32_t id = p.id();
	const int32_t lead = id >= 0 ? id - 1 : id;
	if (id != 0 && has_leaders(c) && lead < scenario(c).leader_count()) {
		split_treasury(c, 0, p.gold_key(), p.gold_rest(), leader(c, lead).start_cash());
		direct<set_government>(c, p, leader(c, lead).government().get());
		const int32_t difficulty = leader(c, lead).difficulty();
		p.difficulty() = difficulty == game_difficulty ? default_difficulty(c, p) : difficulty;
	} else {
		split_treasury(c, 0, p.gold_key(), p.gold_rest(), Field<int32_t>(c.mem, globals::scenario_start_gold));
		direct<set_government>(c, p, scenario(c).default_government().get());
		p.difficulty() = default_difficulty(c, p);
	}

	p.era() = 0;
	if (p.research() != -1) {
		p.research() = -1;
		p.research_bulbs() = 0;
		p.research_turns() = 0;
	}
	p.research_turns() = 0;
	p.future_techs() = 0;
	p.luxury_rate() = 0;
	direct<recompute_economy>(c, p);
	p.science_rate() = start_rate;
	direct<recompute_economy>(c, p);
	p.tax_rate() = start_rate;
	direct<recompute_economy>(c, p);

	remove_holdings(c, p);

	p.government_timer() = 0;
	p.unknown_15d8() = 0;
	p.unknown_38() = 0;
	p.next_city_name() = 0;
	p.golden_age_end() = -1;
	p.flags() = start_flags;
	at<uint32_t>(p, off_score) = 0;
	for (uint32_t k = 0; k < 0x4c; k += 4) at<uint32_t>(p, off_unknown_50 + k) = 0;
	for (uint32_t k = 0; k < strategies_cleared; ++k) {
		p.units_by_strategy()[k] = 0;
		p.unknown_148()[k] = 0;
	}
	p.record_version() = record_version;
	p.unit_count() = 0;
	p.military_unit_count() = 0;
	p.city_count() = 0;
	p.cities_lost() = 0;
	p.unknown_198() = 0;
	p.airbase_count() = 0;
	p.radar_tower_count() = 0;
	p.outpost_count() = 0;
	p.unknown_1a0() = 0;
	at<uint8_t>(p, off_password) = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) reset_relations(c, p, k);
	for (uint32_t k = 0; k < pairs_10b0; ++k) p.unknown_10b0()[k][1] = 0;
	p.unknown_10f8() = 0;
	if (race == -1) {
		at<uint8_t>(p, off_leader_name) = 0;
		at<uint8_t>(p, off_formal_name) = 0;
		at<uint8_t>(p, off_noun) = 0;
		at<uint8_t>(p, off_adjective) = 0;
		at<uint8_t>(p, off_leader_title) = 0;
		p.custom_gender() = 0;
		p.custom_198() = 1;
	}
	// The hash of its automatic improvements emptied: each bucket's value
	// 0 and its key -1.
	const PlayerHash hash = p.hash();
	if (hash.buckets()) {
		hash.count() = 0;
		for (int32_t i = 0; i < hash.bucket_count(); ++i) {
			const uint32_t bucket = hash.buckets() + u32(i) * PlayerHash::bucket_size;
			rc::wr32(c.mem, bucket + 4, 0);
			rc::wr32(c.mem, bucket, none);
		}
	}

	// The rest is for a player in the game.
	if (!(the_game(c).player_bits() & bit(p.id()))) return;
	method_at(c, 0, civ3_player_free_arrays, p.addr);
	method_at(c, 0, civ3_player_allocate_arrays, p.addr);
	method_at(c, 0, civ3_player_clear_arrays, p.addr);
	method_at(c, 0, civ3_player_clear_arrays, p.addr);
	const int32_t landmasses = continent_count(the_map(c));
	method_at(c, 0, civ3_player_free_landmass_arrays, p.addr);
	method_at(c, 0, civ3_player_allocate_landmass_arrays, p.addr, {u32(landmasses)});
	for (int32_t i = 0; i < landmasses; ++i) {
		const uint32_t k = u32(i);
		p.unknown_1600()[k] = 0;
		p.unknown_1608()[k] = -1;
		p.unknown_160c()[k] = -1;
		p.cities_on_landmass()[k] = 0;
		p.unknown_1604()[k] = 0;
	}
	if (p.id() == 0) return;

	// Its techs: its LEAD record's where the record has a civilization of its
	// own, else its civilization's free techs; each it lacks of no era (or
	// era 0).
	const int32_t li = p.id() >= 0 ? p.id() - 1 : p.id();
	const auto era_tech = [&](int32_t t) {
		if (knows(c, p, t)) return;
		const int32_t era = tech(c, t).era();
		if (era == 0 || era == -1) give(c, p, t);
	};
	if (has_leaders(c) && leader(c, li).custom_civ_data() != 0) {
		for (int32_t j = 0; j < leader(c, li).start_tech_count(); ++j) {
			const int32_t t = leader(c, li).start_techs()[u32(j)];
			if (t != -1) era_tech(t);
		}
	} else {
		for (uint32_t k = 0; k < free_tech_count; ++k) {
			const int32_t t =
				static_cast<int32_t>(call_virtual(c, civ_of(c, p.race()).addr, Civilization::get_free_tech, {k}));
			if (t > -1) era_tech(t);
		}
	}

	// Its start location, by the tile's index (its low word), as the
	// original divides it.
	const int32_t index = static_cast<int32_t>(u32(the_map(c).start_locations()[u32(p.id())].get()) & 0xffff);
	const int32_t half = the_map(c).width() >> 1;
	if (half == 0) divide_error(c, "player_start");
	const int32_t y_row = index / half;
	const uint32_t x = (u32(y_row & 1) + u32(index % half) * 2) & 0xffff, y = u32(y_row) & 0xffff;

	// Its first units: the LEAD record's, each type the best it can build of
	// those it upgrades to, else the RULE's two.
	if (has_leaders(c)) {
		for (int32_t j = 0; j < leader(c, li).start_unit_count(); ++j) {
			for (int32_t n = 0; n < leader(c, li).start_units()[u32(j)].count(); ++n) {
				const int32_t type = leader(c, li).start_units()[u32(j)].unit_type();
				spawn(c, p, best_upgrade(c, p, type), x, y);
			}
		}
	} else {
		spawn(c, p, Field<int32_t>(c.mem, globals::scenario_start_unit_1), x, y);
		spawn(c, p, Field<int32_t>(c.mem, globals::scenario_start_unit_2), x, y);
	}
	const Game game = the_game(c);
	if ((game.flags() & regicide_games) && Field<int32_t>(c.mem, globals::game_setup_auto_place_kings)) {
		for (int32_t k = 0; k < ((game.flags() & mass_regicide) ? mass_kings : one_king); ++k)
			spawn(c, p, civ_of(c, p.race()).king_unit(), x, y);
	}
	if ((game.flags() & flag_games) && Field<int32_t>(c.mem, globals::game_setup_place_captured_units))
		spawn(c, p, Field<int32_t>(c.mem, globals::scenario_flag_unit), x, y);
	if ((game.flags() & victory_point_games) && Field<int32_t>(c.mem, globals::game_setup_auto_place_victory_locations))
		method_at(c, 0, civ3_map_add_victory_location, globals::map, {x, y, none});
	if (static_cast<uint8_t>(call_virtual(c, civ_of(c, p.race()).addr, Civilization::has_trait, {expansionist}))) {
		const int32_t scout = scenario(c).rules().scout_unit();
		if (scout >= 0) spawn(c, p, best_upgrade(c, p, scout), x, y);
	}
	if (p.id() == Field<int32_t>(c.mem, globals::screen_player))
		method_at(c, 0, civ3_main_screen_center_on, globals::main_screen, {x, y, 0, 0, 0});
	enter_eras(c, p);

	// The techs of the eras before its LEAD record's initial era, then the
	// eras they open.
	if (has_leaders(c)) {
		for (int32_t t = 0; t < tech_count(c); ++t) {
			const int32_t era = tech(c, t).era();
			if (era == -1 || knows(c, p, t)) continue;
			if (era < leader(c, li).initial_era()) give(c, p, t);
		}
		enter_eras(c, p);
	}
	if (p.id() != 0 && has_leaders(c) && li < scenario(c).leader_count()) {
		p.unknown_9c() = 0;
		direct<set_government>(c, p, leader(c, li).government().get());
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_start, civ3::players::start);
