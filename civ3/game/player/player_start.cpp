// A player's start at a new game (civ3/include/civ3/game/new_game.h): its
// arrays and fields reset,
// its units, cities and colonies removed, its relations with every other
// player started anew, and where it is in the game its arrays allocated,
// its techs given and its first units placed at its start location. The
// original calls the arrays' clear a second time without setting ecx again,
// which the first call leaves as it was.
//
// The treasury's split draws on timeGetTime, as every change of it does
// (players::split_treasury). The original reads its LEAD record, the
// scenario's arrays and its own fields again after each call, and so does
// this. The start units' count and type are read inline where the original
// calls the LEAD record's two accessors (0x005e4a80 and
// 0x005e4a90), which only read them.

#include "civ3/game/biq/civilization.h"
#include "civ3/raw.h"
#include "civ3/game/interface.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include "civ3/globals.h"

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Scenario;
using civ3::Unit;
using civ3::biq::Civilization;
using civ3::biq::Leader;
using civ3::biq::Tech;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;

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
// The free techs of a civilization (Civilization::get_free_tech_slot).
constexpr uint32_t free_tech_count = 4;
// The deal every player starts with toward each other: its header for no
// more turns than the present, then one item of kind 0 [guess: peace].
constexpr int32_t deal_header_kind = -1, deal_header_turns = 0;
// The kept queue's orders, whose types the start clears.
constexpr uint32_t kept_orders = 9;

// Whether the scenario has LEAD records that set up the players, as the
// original tests it before each use of them.
bool has_leaders(civ3::GameState& rules_state) { return rules_state.scenario.leader_count > 0 && rules_state.scenario.first_human_player > -1; }
Leader* leader(civ3::GameState& rules_state, int32_t index) { return &rules_state.scenario.leaders[index]; }
Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}
// Whether it knows a tech, by the game's mask of those who know it; the
// tech count, no tech, it does not, as the original's tests go.
bool knows(civ3::GameState& rules_state, Player* p, int32_t t) {
	return t != rules_state.scenario.tech_count && (static_cast<uint32_t>(rules_state.game.per_tech_1[t]) & civ3::bit(p->id)) != 0;
}
void give(civ3::GameState& rules_state, Player* p, int32_t t) { p->unlock_technology(rules_state, t, 0u, 1u, 0u); }

// The unit type it starts with for `type`: the last of the types that
// `type` upgrades to in turn that it can build, or `type` itself.
int32_t best_upgrade(civ3::GameState& rules_state, Player* p, int32_t type) {
	int32_t best = type;
	for (int32_t next = civ3::scenario::unit_type(rules_state, type)->upgrade_to; next != -1; next = civ3::scenario::unit_type(rules_state, next)->upgrade_to) {
		if (p->can_build_unit(rules_state, next, 0, false))
			best = next;
	}
	return best;
}
void spawn(civ3::GameState& rules_state, Player* p, int32_t type, uint32_t x, uint32_t y) {
	p->spawn_unit(rules_state, type, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}
void enter_eras(civ3::GameState& rules_state, Player* p) {
	while (p->advance_era(rules_state)) p->enter_new_era(rules_state, 1u, 1u);
}

// Its difficulty: a person's the game's, an AI's the RULE's default.
int32_t default_difficulty(civ3::GameState& rules_state, Player* p) {
	return (rules_state.game.human_players & civ3::bit(p->id)) ? rules_state.game.difficulty
	                                                           : rules_state.scenario.rules.default_difficulty;
}

// Its units, cities and colonies, each the list's object owned by it,
// looked up again after each removal, which can change the list.
void remove_holdings(civ3::GameState& rules_state, Player* p) {
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u{static_cast<Unit*>(units->object(i))};
		if (u && u->owner == p->id)
			u->despawn(rules_state, 0, false, false, false, false, false, false);
	}
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city{static_cast<City*>(cities->object(i))};
		if (city && int32_t{city->owner} == p->id) city->raze(rules_state, 0, false);
	}
	IdList* colonies = &rules_state.colony_list;
	for (int32_t i = 0; i <= colonies->last; ++i) {
		MapBuilding* colony{static_cast<MapBuilding*>(colonies->object(i))};
		if (colony && int32_t{colony->owner} == p->id) colony->remove_colony(rules_state, true);
	}
}

// Its relations with player k: cleared, at war only between the barbarians
// and the others, its deals with k (the list emptied as the original
// inlines triple_list_clear) given the start's deal unless one of the two
// is the barbarians or k is itself.
void reset_relations(civ3::GameState& rules_state, Player* p, int32_t k) {
	const uint32_t q = static_cast<uint32_t>(k);
	for (uint32_t r = 0; r < 19; ++r) p->relations[static_cast<int32_t>(q)][r] = 0;
	p->unknown_b30[static_cast<int32_t>(q)] = 0;
	p->unknown_bb0[static_cast<int32_t>(q)] = 0;
	p->unknown_c30[static_cast<int32_t>(q)] = 0;
	p->unknown_cb0[static_cast<int32_t>(q)] = 0;
	const int32_t id = p->id;
	p->at_war[static_cast<int32_t>(q)] = (id == 0 || k == 0) && k != id ? 1 : 0;
	p->embassy[static_cast<int32_t>(q)] = 0;
	p->spy[static_cast<int32_t>(q)] = 0;
	p->unknown_d90[static_cast<int32_t>(q)] = 0;
	p->unknown_db0[static_cast<int32_t>(q)] = 0;
	p->unknown_e30[static_cast<int32_t>(q)] = 0;
	p->contact[static_cast<int32_t>(q)] = 0;
	p->treaties[static_cast<int32_t>(q)] = 0;
	p->alliances[static_cast<int32_t>(q)] = 0;
	p->embargoes[static_cast<int32_t>(q)] = 0;
	p->lists[static_cast<int32_t>(q)].clear();
	p->contact_waiting[static_cast<int32_t>(q)] = 0;
	p->contact_kind[static_cast<int32_t>(q)] = -1;
	p->deal_waiting[static_cast<int32_t>(q)] = 0;
	p->deal_message[static_cast<int32_t>(q)] = -1;
	p->deal_arg[static_cast<int32_t>(q)] = -1;
	p->deal_from[static_cast<int32_t>(q)] = -1;
	p->deal_no_audience[static_cast<int32_t>(q)] = 0;
	p->deal_meeting[static_cast<int32_t>(q)] = 0;
	p->deal_their_proposal[static_cast<int32_t>(q)] = 0;
	p->hotseat_offers[static_cast<int32_t>(q)].clear();
	p->lists_1ed0[static_cast<int32_t>(q)].clear();
	p->hotseat_accepted[static_cast<int32_t>(q)] = 0;
	if (p->id != 0 && k != 0 && k != p->id) {
		// The header that 0x00500ec0 appends (a deal ending
		// deal_header_turns from now), as diplomacy's deals have it, counting
		// its one item.
		p->lists[static_cast<int32_t>(q)].append(deal_header_kind, 0, static_cast<int32_t>(static_cast<uint32_t>(rules_state.game.turn) + static_cast<uint32_t>(deal_header_turns)));
		static_cast<civ3::TripleNode*>(p->lists[static_cast<int32_t>(q)].tail)->item[1] = 1;
		p->lists[static_cast<int32_t>(q)].append(0, 0, 0);
	}
}

} // namespace

void civ3::Player::start(civ3::GameState& rules_state, int32_t race) {
	Player* p = this;
	p->free_arrays();
	p->free_landmass_arrays();
	p->allocate_landmass_arrays(0);
	p->race = race;
	p->unknown_24 = 0;
	p->unknown_28 = 0;
	for (uint32_t k = 0; k < 4; ++k) p->victory_points[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) p->unknown_15b8[k] = 0;
	p->capital_loss_turns = 0;
	p->capital_taker = -1;
	// Only the low word, as the original writes it.
	p->army_count = 0;
	p->set_capital(rules_state, nullptr);
	p->culture.level = 0;
	p->culture.total = 0;
	p->culture.per_turn = 0;
	p->culture.owner = p->id;
	p->espionage_record(0)->owner = p->id;
	p->espionage_record(1)->owner = p->id;
	p->mobilized = 0;
	p->tiles_discovered = 0;
	p->tech_acquired_pending = 0;
	p->tech_acquired_first_source[0] = 0;
	p->tech_acquired_second_source[0] = 0;
	p->acquired_tech = -1;
	p->research_goals.start = 0;
	p->research_goals.count = 0;
	p->research_goals.changed = 1;
	p->anarchy_turns = 0;

	// Its treasury, government and difficulty: its LEAD record's (by its id
	// less one, the barbarians aside), else the RULE's.
	const int32_t id = p->id;
	const int32_t lead = id >= 0 ? id - 1 : id;
	if (id != 0 && has_leaders(rules_state) && lead < rules_state.scenario.leader_count) {
		players::split_treasury(p->gold_key, p->gold_rest, leader(rules_state, lead)->start_cash);
		p->set_government(rules_state, leader(rules_state, lead)->government);
		const int32_t difficulty = leader(rules_state, lead)->difficulty;
		p->difficulty = difficulty == game_difficulty ? default_difficulty(rules_state, p) : difficulty;
	} else {
		players::split_treasury(p->gold_key, p->gold_rest, rules_state.scenario.rules.starting_treasury);
		p->set_government(rules_state, rules_state.scenario.default_government);
		p->difficulty = default_difficulty(rules_state, p);
	}

	p->era = 0;
	if (p->research != -1) {
		p->research = -1;
		p->research_bulbs = 0;
		p->research_turns = 0;
	}
	p->research_turns = 0;
	p->future_techs = 0;
	p->luxury_rate = 0;
	p->recompute_economy(rules_state);
	p->science_rate = start_rate;
	p->recompute_economy(rules_state);
	p->tax_rate = start_rate;
	p->recompute_economy(rules_state);

	remove_holdings(rules_state, p);

	p->government_timer = 0;
	p->next_scientific_leader = 0;
	p->next_military_leader = 0;
	p->next_city_name = 0;
	p->golden_age_end = -1;
	p->flags = start_flags;
	p->score = 0.0f;
	std::memset(civ3::raw_bytes(&p->unknown_50), 0, sizeof(Player::unknown_50));
	for (uint32_t k = 0; k < strategies_cleared; ++k) {
		p->units_by_strategy[k] = 0;
		p->units_in_production[k] = 0;
	}
	p->record_version = ::record_version;
	p->unit_count = 0;
	p->military_unit_count = 0;
	p->city_count = 0;
	p->cities_lost = 0;
	p->colony_count = 0;
	p->airbase_count = 0;
	p->radar_tower_count = 0;
	p->outpost_count = 0;
	p->tech_count = 0;
	p->password[0] = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) reset_relations(rules_state, p, k);
	for (uint32_t k = 0; k < kept_orders; ++k) p->kept_queue[k].type = 0;
	p->colour = 0;
	if (race == -1) {
		p->custom_leader_name[0] = 0;
		p->custom_formal_name[0] = 0;
		p->custom_noun[0] = 0;
		p->custom_adjective[0] = 0;
		p->custom_leader_title[0] = 0;
		p->custom_gender = 0;
		p->custom_198 = 1;
	}
	// The hash of its automatic improvements emptied: each bucket's value
	// 0 and its key -1.
	PlayerHash* hash = &p->hash;
	if (hash->buckets) {
		hash->count = 0;
		for (int32_t i = 0; i < hash->bucket_count; ++i) {
			civ3::PlayerHashBucket* bucket = &hash->buckets[i];
			bucket->value = 0;
			bucket->key = -1;
		}
	}

	// The rest is for a player in the game.
	if (!(rules_state.game.player_bits & civ3::bit(p->id))) return;
	p->free_arrays();
	p->allocate_arrays(rules_state);
	p->clear_arrays(rules_state);
	p->clear_arrays(rules_state);
	const int32_t landmasses = rules_state.scenario.map.continent_count();
	p->free_landmass_arrays();
	p->allocate_landmass_arrays(landmasses);
	for (int32_t i = 0; i < landmasses; ++i) {
		const uint32_t k = static_cast<uint32_t>(i);
		p->unknown_1600[static_cast<int32_t>(k)] = 0;
		p->unknown_1608[static_cast<int32_t>(k)] = -1;
		p->unknown_160c[static_cast<int32_t>(k)] = -1;
		p->cities_on_landmass[static_cast<int32_t>(k)] = 0;
		p->unknown_1604[static_cast<int32_t>(k)] = 0;
	}
	if (p->id == 0) return;

	// Its techs: its LEAD record's where the record has a civilization of its
	// own, else its civilization's free techs; each it lacks of no era (or
	// era 0).
	const int32_t li = p->id >= 0 ? p->id - 1 : p->id;
	const auto era_tech = [&](int32_t t) {
		if (knows(rules_state, p, t)) return;
		const int32_t era = civ3::scenario::tech(rules_state, t)->era;
		if (era == 0 || era == -1) give(rules_state, p, t);
	};
	if (has_leaders(rules_state) && leader(rules_state, li)->custom_civ_data != 0) {
		for (int32_t j = 0; j < leader(rules_state, li)->start_tech_count; ++j) {
			const int32_t t = leader(rules_state, li)->start_techs[j];
			if (t != -1) era_tech(t);
		}
	} else {
		for (uint32_t k = 0; k < free_tech_count; ++k) {
			const int32_t t =
				static_cast<int32_t>(civ_of(rules_state, p->race)->get_free_tech(static_cast<int32_t>(k)));
			if (t > -1) era_tech(t);
		}
	}

	// Its start location, by the tile's index (its low word), as the
	// original divides it.
	const int32_t index = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.start_locations[p->id]) & 0xffff);
	const int32_t half = rules_state.scenario.map.width >> 1;
	if (half == 0) divide_error("Player::start");
	const int32_t y_row = index / half;
	const uint32_t x = (static_cast<uint32_t>(y_row & 1) + static_cast<uint32_t>(index % half) * 2) & 0xffff, y = static_cast<uint32_t>(y_row) & 0xffff;

	// Its first units: the LEAD record's, each type the best it can build of
	// those it upgrades to, else the RULE's two.
	if (has_leaders(rules_state)) {
		for (int32_t j = 0; j < leader(rules_state, li)->start_unit_count; ++j) {
			for (int32_t n = 0; n < leader(rules_state, li)->start_units[j].count; ++n) {
				const int32_t type = leader(rules_state, li)->start_units[j].unit_type;
				spawn(rules_state, p, best_upgrade(rules_state, p, type), x, y);
			}
		}
	} else {
		spawn(rules_state, p, rules_state.scenario.rules.start_unit_1, x, y);
		spawn(rules_state, p, rules_state.scenario.rules.start_unit_2, x, y);
	}
	Game* game = &rules_state.game;
	if ((game->flags & regicide_games) && rules_state.scenario.game_setup.auto_place_kings) {
		for (int32_t k = 0; k < ((game->flags & mass_regicide) ? mass_kings : one_king); ++k)
			spawn(rules_state, p, civ_of(rules_state, p->race)->king_unit, x, y);
	}
	if ((game->flags & flag_games) && rules_state.scenario.game_setup.place_captured_units)
		spawn(rules_state, p, rules_state.scenario.rules.flag_unit, x, y);
	if ((game->flags & victory_point_games) && rules_state.scenario.game_setup.auto_place_victory_locations)
		rules_state.scenario.map.add_victory_location(rules_state, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(none));
	if (static_cast<uint8_t>(civ_of(rules_state, p->race)->has_trait(static_cast<int32_t>(expansionist)))) {
		const int32_t scout = rules_state.scenario.rules.scout_unit;
		if (scout >= 0) spawn(rules_state, p, best_upgrade(rules_state, p, scout), x, y);
	}
	if (p->id == civ3::game::the_interface().screen_player())
		civ3::game::the_interface().center_on(static_cast<int32_t>(x), static_cast<int32_t>(y), 0, false);
	enter_eras(rules_state, p);

	// The techs of the eras before its LEAD record's initial era, then the
	// eras they open.
	if (has_leaders(rules_state)) {
		for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
			const int32_t era = civ3::scenario::tech(rules_state, t)->era;
			if (era == -1 || knows(rules_state, p, t)) continue;
			if (era < leader(rules_state, li)->initial_era) give(rules_state, p, t);
		}
		enter_eras(rules_state, p);
	}
	if (p->id != 0 && has_leaders(rules_state) && li < rules_state.scenario.leader_count) {
		p->anarchy_turns = 0;
		p->set_government(rules_state, leader(rules_state, li)->government);
	}
}

