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
#include "civ3/ui/main_screen.h"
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
#include "civ3/guest/bytes.h"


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
using rc::Cpu;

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
// The free techs of a civilization (Civilization::get_free_tech_slot).
constexpr uint32_t free_tech_count = 4;
// The deal every player starts with toward each other: its header for no
// more turns than the present, then one item of kind 0 [guess: peace].
constexpr int32_t deal_header_kind = -1, deal_header_turns = 0;
// The kept queue's orders, whose types the start clears.
constexpr uint32_t kept_orders = 9;

Scenario scenario(const Cpu& c) { return civ3::the_scenario(c); }
// Whether the scenario has LEAD records that set up the players, as the
// original tests it before each use of them.
bool has_leaders(const Cpu& c) { return scenario(c).leader_count() > 0 && scenario(c).first_human_player() > -1; }
Leader leader(const Cpu& c, int32_t index) { return scenario(c).leaders()[u32(index)]; }
int32_t tech_count(const Cpu& c) { return civ3::the_scenario(c).tech_count(); }
Tech tech(const Cpu& c, int32_t t) { return civ3::the_scenario(c).techs()[u32(t)]; }
UnitType unit_type(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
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
		if (civ3::direct_at<civ3::players::can_build_unit>(c, 0, civ3::Player(c, p.addr), next,
			0, false))
			best = next;
	}
	return best;
}
void spawn(Cpu& c, const Player& p, int32_t type, uint32_t x, uint32_t y) {
	civ3::direct_at<civ3::players::spawn_unit>(c, 0, civ3::Player(c, p.addr), type, static_cast<int32_t>(x),
		static_cast<int32_t>(y), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0,
		static_cast<int32_t>(none));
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
		const Unit u{c, units.object(i)};
		if (u && u.owner() == p.id())
			civ3::direct<civ3::units::despawn>(c, u, 0, false, false, false, false, false, false);
	}
	const IdList cities = civ3::the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city{c, cities.object(i)};
		if (city && int32_t{city.owner()} == p.id()) civ3::direct<civ3::cities::raze>(c, city, 0, false);
	}
	const IdList colonies = civ3::colonies(c);
	for (int32_t i = 0; i <= colonies.last(); ++i) {
		const MapBuilding colony{c, colonies.object(i)};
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
	p.contact_waiting()[q] = 0;
	p.contact_kind()[q] = -1;
	p.deal_waiting()[q] = 0;
	p.deal_message()[q] = -1;
	p.deal_arg()[q] = -1;
	p.deal_from()[q] = -1;
	p.deal_no_audience()[q] = 0;
	p.deal_meeting()[q] = 0;
	p.deal_their_proposal()[q] = 0;
	civ3::direct<civ3::triple_list::clear>(c, p.hotseat_offers()[q]);
	civ3::direct<civ3::triple_list::clear>(c, p.lists_1ed0()[q]);
	p.hotseat_accepted()[q] = 0;
	if (p.id() != 0 && k != 0 && k != p.id()) {
		// The header that 0x00500ec0 appends (a deal ending
		// deal_header_turns from now), as diplomacy's deals have it, counting
		// its one item.
		civ3::direct<civ3::triple_list::append>(c, p.lists()[q], deal_header_kind, 0,
		                                        static_cast<int32_t>(u32(civ3::the_game(c).turn()) + u32(deal_header_turns)));
		civ3::TripleNode{c, p.lists()[q].tail().get()}.item()[1] = 1;
		civ3::direct<civ3::triple_list::append>(c, p.lists()[q], 0, 0, 0);
	}
}

} // namespace

namespace civ3::players {

void start(Cpu& c, Player p, int32_t race) {
	civ3::direct_at<civ3::players::free_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::free_landmass_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::allocate_landmass_arrays>(c, 0, civ3::Player(c, p.addr), 0);
	p.race() = race;
	p.unknown_24() = 0;
	p.unknown_28() = 0;
	for (uint32_t k = 0; k < 4; ++k) p.victory_points()[k] = 0;
	for (uint32_t k = 0; k < 4; ++k) p.unknown_15b8()[k] = 0;
	p.capital_loss_turns() = 0;
	p.capital_taker() = -1;
	// Only the low word, as the original writes it.
	p.army_count() = 0;
	civ3::direct_at<civ3::players::set_capital>(c, 0, civ3::Player(c, p.addr), civ3::City(c, 0));
	p.culture().level() = 0;
	p.culture().total() = 0;
	p.culture().per_turn() = 0;
	p.culture().owner() = p.id();
	p.espionage()[0].owner() = p.id();
	p.espionage()[1].owner() = p.id();
	p.mobilized() = 0;
	p.tiles_discovered() = 0;
	p.tech_acquired_pending() = 0;
	p.tech_acquired_first_source().bytes()[0] = 0;
	p.tech_acquired_second_source().bytes()[0] = 0;
	p.acquired_tech() = -1;
	p.research_goals().start() = 0;
	p.research_goals().count() = 0;
	p.research_goals().changed() = 1;
	p.anarchy_turns() = 0;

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
		split_treasury(c, 0, p.gold_key(), p.gold_rest(), civ3::the_scenario(c).rules().starting_treasury());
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
	p.next_scientific_leader() = 0;
	p.next_military_leader() = 0;
	p.next_city_name() = 0;
	p.golden_age_end() = -1;
	p.flags() = start_flags;
	p.score() = 0.0f;
	civ3::Bytes(c, p.unknown_50().addr).fill(0, sizeof(Player::Layout::unknown_50));
	for (uint32_t k = 0; k < strategies_cleared; ++k) {
		p.units_by_strategy()[k] = 0;
		p.units_in_production()[k] = 0;
	}
	p.record_version() = record_version;
	p.unit_count() = 0;
	p.military_unit_count() = 0;
	p.city_count() = 0;
	p.cities_lost() = 0;
	p.colony_count() = 0;
	p.airbase_count() = 0;
	p.radar_tower_count() = 0;
	p.outpost_count() = 0;
	p.tech_count() = 0;
	p.password().bytes()[0] = 0;
	for (int32_t k = 0; k < int32_t{Player::count}; ++k) reset_relations(c, p, k);
	for (uint32_t k = 0; k < kept_orders; ++k) p.kept_queue()[k].type() = 0;
	p.colour() = 0;
	if (race == -1) {
		p.custom_leader_name().bytes()[0] = 0;
		p.custom_formal_name().bytes()[0] = 0;
		p.custom_noun().bytes()[0] = 0;
		p.custom_adjective().bytes()[0] = 0;
		p.custom_leader_title().bytes()[0] = 0;
		p.custom_gender() = 0;
		p.custom_198() = 1;
	}
	// The hash of its automatic improvements emptied: each bucket's value
	// 0 and its key -1.
	const PlayerHash hash = p.hash();
	if (hash.buckets()) {
		hash.count() = 0;
		for (int32_t i = 0; i < hash.bucket_count(); ++i) {
			const civ3::PlayerHashBucket bucket(c, hash.buckets() + u32(i) * PlayerHash::bucket_size);
			bucket.value() = 0;
			bucket.key() = -1;
		}
	}

	// The rest is for a player in the game.
	if (!(the_game(c).player_bits() & bit(p.id()))) return;
	civ3::direct_at<civ3::players::free_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::allocate_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::clear_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::clear_arrays>(c, 0, civ3::Player(c, p.addr));
	const int32_t landmasses = continent_count(the_map(c));
	civ3::direct_at<civ3::players::free_landmass_arrays>(c, 0, civ3::Player(c, p.addr));
	civ3::direct_at<civ3::players::allocate_landmass_arrays>(c, 0, civ3::Player(c, p.addr), landmasses);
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
				static_cast<int32_t>(::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).get_free_tech(c, static_cast<int32_t>(k)));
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
		spawn(c, p, civ3::the_scenario(c).rules().start_unit_1(), x, y);
		spawn(c, p, civ3::the_scenario(c).rules().start_unit_2(), x, y);
	}
	const Game game = the_game(c);
	if ((game.flags() & regicide_games) && civ3::the_scenario(c).game_setup().auto_place_kings()) {
		for (int32_t k = 0; k < ((game.flags() & mass_regicide) ? mass_kings : one_king); ++k)
			spawn(c, p, civ_of(c, p.race()).king_unit(), x, y);
	}
	if ((game.flags() & flag_games) && civ3::the_scenario(c).game_setup().place_captured_units())
		spawn(c, p, civ3::the_scenario(c).rules().flag_unit(), x, y);
	if ((game.flags() & victory_point_games) && civ3::the_scenario(c).game_setup().auto_place_victory_locations())
		civ3::direct_at<civ3::map::add_victory_location>(c, 0, civ3::the_map(c), static_cast<int32_t>(x),
			static_cast<int32_t>(y), static_cast<int32_t>(none));
	if (static_cast<uint8_t>(::civ3::biq::Civilization(c, civ_of(c, p.race()).addr).has_trait(c, static_cast<int32_t>(expansionist)))) {
		const int32_t scout = scenario(c).rules().scout_unit();
		if (scout >= 0) spawn(c, p, best_upgrade(c, p, scout), x, y);
	}
	if (p.id() == civ3::the_main_screen(c).screen_player())
		(civ3::direct_at<civ3::ui::main_screen_center_on>(c, 0, civ3::the_main_screen(c),
			static_cast<int32_t>(x), static_cast<int32_t>(y), 0, 0, 0), civ3::previous_result(c));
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
		p.anarchy_turns() = 0;
		direct<set_government>(c, p, leader(c, li).government().get());
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_start, civ3::players::start);
