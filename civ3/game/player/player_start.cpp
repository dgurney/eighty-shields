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
#include "civ3/guest/override.h"
#include "civ3/game/state.h"
#include "civ3/guest/frame.h"

namespace {

using civ3::City;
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
bool has_leaders() { return civ3::the_scenario().leader_count > 0 && civ3::the_scenario().first_human_player > -1; }
Leader* leader(int32_t index) { return &civ3::the_scenario().leaders[index]; }
Civilization* civ_of(int32_t race) {
	return &civ3::the_scenario().civilizations[race];
}
// Whether it knows a tech, by the game's mask of those who know it; the
// tech count, no tech, it does not, as the original's tests go.
bool knows(Player* p, int32_t t) {
	return t != civ3::the_scenario().tech_count && (static_cast<uint32_t>(civ3::the_game().per_tech_1[t]) & civ3::bit(p->id)) != 0;
}
void give(Player* p, int32_t t) { civ3::players::unlock_technology(p, t, 0u, 1u, 0u); }

// The unit type it starts with for `type`: the last of the types that
// `type` upgrades to in turn that it can build, or `type` itself.
int32_t best_upgrade(Player* p, int32_t type) {
	int32_t best = type;
	for (int32_t next = civ3::scenario::unit_type(type)->upgrade_to; next != -1; next = civ3::scenario::unit_type(next)->upgrade_to) {
		if (civ3::players::can_build_unit(p, next, 0, false))
			best = next;
	}
	return best;
}
void spawn(Player* p, int32_t type, uint32_t x, uint32_t y) {
	civ3::players::spawn_unit(p, type, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}
void enter_eras(Player* p) {
	while (civ3::players::advance_era(p)) civ3::players::enter_new_era(p, 1u, 1u);
}

// Its difficulty: a person's the game's, an AI's the RULE's default.
int32_t default_difficulty(Player* p) {
	return (civ3::the_game().human_players & civ3::bit(p->id)) ? civ3::the_game().difficulty
	                                                           : civ3::the_scenario().rules.default_difficulty;
}

// Its units, cities and colonies, each the list's object owned by it,
// looked up again after each removal, which can change the list.
void remove_holdings(Player* p) {
	IdList* units = &civ3::the_unit_list();
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u{civ3::cast<Unit*>(units->object(i))};
		if (u && u->owner == p->id)
			civ3::units::despawn(u, 0, false, false, false, false, false, false);
	}
	IdList* cities = &civ3::the_city_list();
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city{civ3::cast<City*>(cities->object(i))};
		if (city && int32_t{city->owner} == p->id) civ3::cities::raze(city, 0, false);
	}
	IdList* colonies = &civ3::the_colony_list();
	for (int32_t i = 0; i <= colonies->last; ++i) {
		MapBuilding* colony{civ3::cast<MapBuilding*>(colonies->object(i))};
		if (colony && int32_t{colony->owner} == p->id) civ3::buildings::remove_colony(colony, true);
	}
}

// Its relations with player k: cleared, at war only between the barbarians
// and the others, its deals with k (the list emptied as the original
// inlines triple_list_clear) given the start's deal unless one of the two
// is the barbarians or k is itself.
void reset_relations(Player* p, int32_t k) {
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
	civ3::triple_list::clear(&p->lists[static_cast<int32_t>(q)]);
	p->contact_waiting[static_cast<int32_t>(q)] = 0;
	p->contact_kind[static_cast<int32_t>(q)] = -1;
	p->deal_waiting[static_cast<int32_t>(q)] = 0;
	p->deal_message[static_cast<int32_t>(q)] = -1;
	p->deal_arg[static_cast<int32_t>(q)] = -1;
	p->deal_from[static_cast<int32_t>(q)] = -1;
	p->deal_no_audience[static_cast<int32_t>(q)] = 0;
	p->deal_meeting[static_cast<int32_t>(q)] = 0;
	p->deal_their_proposal[static_cast<int32_t>(q)] = 0;
	civ3::triple_list::clear(&p->hotseat_offers[static_cast<int32_t>(q)]);
	civ3::triple_list::clear(&p->lists_1ed0[static_cast<int32_t>(q)]);
	p->hotseat_accepted[static_cast<int32_t>(q)] = 0;
	if (p->id != 0 && k != 0 && k != p->id) {
		// The header that 0x00500ec0 appends (a deal ending
		// deal_header_turns from now), as diplomacy's deals have it, counting
		// its one item.
		civ3::triple_list::append(&p->lists[static_cast<int32_t>(q)], deal_header_kind, 0, static_cast<int32_t>(static_cast<uint32_t>(civ3::the_game().turn) + static_cast<uint32_t>(deal_header_turns)));
		civ3::cast<civ3::TripleNode*>(p->lists[static_cast<int32_t>(q)].tail)->item[1] = 1;
		civ3::triple_list::append(&p->lists[static_cast<int32_t>(q)], 0, 0, 0);
	}
}

} // namespace

namespace civ3::players {

void start(Player* p, int32_t race) {
	civ3::players::free_arrays(p);
	civ3::players::free_landmass_arrays(p);
	civ3::players::allocate_landmass_arrays(p, 0);
	p->race = race;
	p->unknown_24 = 0;
	p->unknown_28 = 0;
	for (uint32_t k = 0; k < 4; ++k) p->victory_points[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) p->unknown_15b8[k] = 0;
	p->capital_loss_turns = 0;
	p->capital_taker = -1;
	// Only the low word, as the original writes it.
	p->army_count = 0;
	civ3::players::set_capital(p, nullptr);
	p->culture.level = 0;
	p->culture.total = 0;
	p->culture.per_turn = 0;
	p->culture.owner = p->id;
	p->espionage[0].owner = p->id;
	p->espionage[1].owner = p->id;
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
	if (id != 0 && has_leaders() && lead < civ3::the_scenario().leader_count) {
		split_treasury(p->gold_key, p->gold_rest, leader(lead)->start_cash);
		set_government(p, leader(lead)->government);
		const int32_t difficulty = leader(lead)->difficulty;
		p->difficulty = difficulty == game_difficulty ? default_difficulty(p) : difficulty;
	} else {
		split_treasury(p->gold_key, p->gold_rest, civ3::the_scenario().rules.starting_treasury);
		set_government(p, civ3::the_scenario().default_government);
		p->difficulty = default_difficulty(p);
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
	recompute_economy(p);
	p->science_rate = start_rate;
	recompute_economy(p);
	p->tax_rate = start_rate;
	recompute_economy(p);

	remove_holdings(p);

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
	p->record_version = record_version;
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
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) reset_relations(p, k);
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
	if (!(the_game().player_bits & civ3::bit(p->id))) return;
	civ3::players::free_arrays(p);
	civ3::players::allocate_arrays(p);
	civ3::players::clear_arrays(p);
	civ3::players::clear_arrays(p);
	const int32_t landmasses = continent_count(&the_map());
	civ3::players::free_landmass_arrays(p);
	civ3::players::allocate_landmass_arrays(p, landmasses);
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
		if (knows(p, t)) return;
		const int32_t era = civ3::scenario::tech(t)->era;
		if (era == 0 || era == -1) give(p, t);
	};
	if (has_leaders() && leader(li)->custom_civ_data != 0) {
		for (int32_t j = 0; j < leader(li)->start_tech_count; ++j) {
			const int32_t t = leader(li)->start_techs[j];
			if (t != -1) era_tech(t);
		}
	} else {
		for (uint32_t k = 0; k < free_tech_count; ++k) {
			const int32_t t =
				static_cast<int32_t>(civ_of(p->race)->get_free_tech(static_cast<int32_t>(k)));
			if (t > -1) era_tech(t);
		}
	}

	// Its start location, by the tile's index (its low word), as the
	// original divides it.
	const int32_t index = static_cast<int32_t>(static_cast<uint32_t>(the_map().start_locations[p->id]) & 0xffff);
	const int32_t half = the_map().width >> 1;
	if (half == 0) divide_error("player_start");
	const int32_t y_row = index / half;
	const uint32_t x = (static_cast<uint32_t>(y_row & 1) + static_cast<uint32_t>(index % half) * 2) & 0xffff, y = static_cast<uint32_t>(y_row) & 0xffff;

	// Its first units: the LEAD record's, each type the best it can build of
	// those it upgrades to, else the RULE's two.
	if (has_leaders()) {
		for (int32_t j = 0; j < leader(li)->start_unit_count; ++j) {
			for (int32_t n = 0; n < leader(li)->start_units[j].count; ++n) {
				const int32_t type = leader(li)->start_units[j].unit_type;
				spawn(p, best_upgrade(p, type), x, y);
			}
		}
	} else {
		spawn(p, civ3::the_scenario().rules.start_unit_1, x, y);
		spawn(p, civ3::the_scenario().rules.start_unit_2, x, y);
	}
	Game* game = &the_game();
	if ((game->flags & regicide_games) && civ3::the_scenario().game_setup.auto_place_kings) {
		for (int32_t k = 0; k < ((game->flags & mass_regicide) ? mass_kings : one_king); ++k)
			spawn(p, civ_of(p->race)->king_unit, x, y);
	}
	if ((game->flags & flag_games) && civ3::the_scenario().game_setup.place_captured_units)
		spawn(p, civ3::the_scenario().rules.flag_unit, x, y);
	if ((game->flags & victory_point_games) && civ3::the_scenario().game_setup.auto_place_victory_locations)
		civ3::map::add_victory_location(&civ3::the_map(), static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(none));
	if (static_cast<uint8_t>(civ_of(p->race)->has_trait(static_cast<int32_t>(expansionist)))) {
		const int32_t scout = civ3::the_scenario().rules.scout_unit;
		if (scout >= 0) spawn(p, best_upgrade(p, scout), x, y);
	}
	if (p->id == civ3::game::the_interface().screen_player())
		civ3::game::the_interface().center_on(static_cast<int32_t>(x), static_cast<int32_t>(y), 0, false);
	enter_eras(p);

	// The techs of the eras before its LEAD record's initial era, then the
	// eras they open.
	if (has_leaders()) {
		for (int32_t t = 0; t < civ3::the_scenario().tech_count; ++t) {
			const int32_t era = civ3::scenario::tech(t)->era;
			if (era == -1 || knows(p, t)) continue;
			if (era < leader(li)->initial_era) give(p, t);
		}
		enter_eras(p);
	}
	if (p->id != 0 && has_leaders() && li < civ3::the_scenario().leader_count) {
		p->anarchy_turns = 0;
		set_government(p, leader(li)->government);
	}
}

} // namespace civ3::players

