// Whether a unit can carry out a command, and the queries under it
// (civ3/include/civ3/game/unit.h): its
// upgrade and the upgrade's cost, a captive's rescue, a great leader's
// hurry, the airlift and the airdrop, the targets of the air missions and
// of a rebase, the telepads and a stealth attack.
//
// Where the original passes the address of a local or of an argument slot
// (the walks' next slots, a city's order, the telepad's number and its
// result), it stays where the original has it, and the calls are below it;
// what else the original keeps in its argument slots, which its `ret` pops,
// nothing reads.

#include "civ3/engine/snippets.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/game/replay.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/path_finder.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/clamp.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_select_assassin, "SELECT_ASSASSIN");
CIV3_STRING(str_select_telepad, "SELECT_TELEPAD");
CIV3_STRING(str_they_took_flag, "THEY_TOOK_FLAG");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::units::Stack;
using civ3::biq::Building;
using civ3::biq::UnitType;
using civ3::biq::WorkerJob;
constexpr int32_t no_type = -1;
constexpr uint32_t M32 = 0xFFFFFFFFu;
// A stealth attack (UnitType::actions' id), and the room its candidates'
// vector grows by.
constexpr uint32_t stealth_attack = 0x10010000;
constexpr uint32_t candidates_room = 10;
// The replay's kind of a captive freed.
constexpr uint32_t replay_rescue = 9;
// The popup's flag of a network game.
constexpr uint32_t network_popup = 0x4000;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The game's flag of the scenario's civilizations in alliances (Game::flags).
constexpr uint32_t civs_allied = 0x20000;
// Moves and hit points left are clamped to this.
constexpr int32_t most_points = 9999;
// The flags of improvements a city needs for an aircraft's airlift and
// airdrop (an airport), and for each class's upgrade (a barracks, a harbour
// and the airport).
constexpr uint32_t airport = 0x40000, barracks = 2, harbour = 0x20000;
// A building's characteristics (Building::Characteristic).
constexpr uint32_t wonder = Building::wonder, small_wonder = Building::small_wonder;
// The city's status bit of an airlift out of it this turn.
constexpr uint32_t airlifted = 4;
// The wonder flag that halves the upgrade's cost (a Leonardo's Workshop),
// and the tech flags of a great leader's sacrifice and of a precision strike.
constexpr uint32_t halves_upgrades = 0x40, sacrifice_tech = 0x100000, precision_strike_tech = 0x80;
// The tech flag that lets cities irrigate without fresh water.
constexpr uint32_t irrigates_anywhere = 2;
// The improvement's costs below which a strict hurry fails: a military
// leader's and a scientific one's.
constexpr int32_t military_hurry_least = 100, scientific_hurry_least = 200;
// The tile search's kinds (path_finder_find) of an airdrop's, an airlift's,
// a precision strike's and a rebase's target, and the argument the first
// three pass for any player [what: not known].
constexpr uint32_t airdrop_search = 1, precision_search = 2, rebase_search = 0x403, airlift_search = 0x1002,
                   any_player = 0xfffe;
// A rebase's reach in tiles per operational range, and the range of a type
// without one.
constexpr int32_t rebase_reach = 6, unlimited_range = 500;
// The worker jobs (TFRM records) the commands ask about.
enum Job : uint32_t {
	mine = 0, irrigation = 1, fortress = 2, road = 3, railroad = 4, plant_forest = 5, clear_forest = 6,
	clear_jungle = 7, clear_pollution = 8, airfield = 9, radar_tower = 0x0a, outpost = 0x0b, barricade = 0x0c,
};

WorkerJob* job_of(civ3::GameState& rules_state, Job j) { return &rules_state.scenario.worker_jobs[j]; }

// A player's field as the original reads it, from the first player's.
// The tile's index, as the original inlines tile_at's: unchecked.

bool has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return u->has_ability(rules_state, static_cast<int32_t>(ability));
}
bool type_has(civ3::GameState& rules_state, int32_t type, uint32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, ability)) return true;
	return of_army != no_type && type_has(rules_state, of_army, ability);
}

int32_t improvements_with_flag(civ3::GameState& rules_state, City* city, uint32_t flag) {
	return city->count_improvements_with_flag(rules_state, flag);
}

// The airbase of a tile with an airfield, by the tile's building id, as the
// original looks it up in the airbases' list; 0 for none.
civ3::MapBuilding* airbase_at(civ3::GameState& rules_state, Tile* t) {
	const auto id = static_cast<int16_t>(t->get_building());
	return static_cast<civ3::MapBuilding*>(rules_state.airbase_list.object(id));
}

// Whether the player has the tech of a worker job, and the resources it
// needs at (x, y); and whether the player can do the job at (x, y), of the
// tile search's flag `flag`.
bool job_tech(civ3::GameState& rules_state, int32_t player, Job j) {
	return civ3::player(rules_state, player)->has_tech(rules_state, job_of(rules_state, j)->required_tech);
}
bool job_resources(civ3::GameState& rules_state, int32_t player, Job j, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::player(rules_state, player)->has_resources_for_job(rules_state, static_cast<int32_t>(j), x, y)) != 0;
}
bool can_do_job(civ3::GameState& rules_state, Unit* u, Job j) {
	return static_cast<uint8_t>(civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, static_cast<int32_t>(j), u->x, u->y, false)) != 0;
}

// The city nearest a unit on its landmass, of its owner (find_nearest_city).
City* nearest_city(civ3::GameState& rules_state, Unit* u) {
	const auto landmass = static_cast<int16_t>(
		civ3::map::tile_at(rules_state, u->x, u->y)->get_landmass());
	return civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, int32_t{landmass}, static_cast<int32_t>(M32), static_cast<int32_t>(M32), nullptr);
}

// The text of a choice of the telepad's popup, as select_transport writes a
// transport's: strcat's onto temp_str.
void append(const char* s) {
	char* end = civ3::temp_str().ptr();
	while ((*reinterpret_cast<uint8_t*>(end))) end += 1;
	uint8_t b;
	do {
		b = (*reinterpret_cast<const uint8_t*>(s));
		s += 1;
		(*reinterpret_cast<uint8_t*>(end)) = b;
		end += 1;
	} while (b);
}

// The tile search for a target (path_finder_find): whether it finds one.
bool search(civ3::GameState& rules_state, uint32_t kind, int32_t x, int32_t y, Unit* u, uint32_t a6, uint32_t a7) {
	return rules_state.path_finder.find(rules_state, kind, x, y, u->owner, u->id, static_cast<int32_t>(a6), a7, 0, false) >= 0;
}

// Whether the player owns the airbase or other building on (x, y).
bool owns_building_at(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	if (!t->has_airfield(0)) return false;
	return static_cast<int32_t>(t->building_owner(rules_state)) == u->owner;
}

} // namespace

bool civ3::biq::UnitType::has_action(uint32_t action) {
	biq::UnitType* t = this;
	return (t->actions[action >> 28] & action &
	        biq::UnitType::action_bits) != 0;
}

bool civ3::biq::IntList::contains(int32_t v) {
	biq::IntList* l = this;
	const int32_t n = l->count;
	for (int32_t i = 0; i < n; ++i)
		if (l->items.first[i] == v) return true;
	return false;
}

// The moves left, the action's bit in its type's word (read at the word's
// index unchecked, as the original does) and its place on the map first.
// The walks keep their next slot in the command's argument slot.
bool civ3::Unit::can_perform_command(civ3::GameState& rules_state, uint32_t command) {
	Unit* u = this;
	int32_t slot = static_cast<int32_t>(command);
	const int32_t used = u->moves_used;
	if (civ3::clamp_int(u->max_move_points(rules_state) - used, 0, most_points) <= 0) return false;
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	const uint32_t word = command >> 28;
	if ((t->actions[word] & command & UnitType::action_bits) == 0)
		return false;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(u->x, u->y)) return false;
	const int32_t x = u->x, y = u->y, owner = u->owner;
	const auto again = [&](uint32_t other) { return u->can_perform_command(rules_state, other); };
	const auto blitzed_out = [&] { return (u->status & has_attacked) && !has(rules_state, u, UnitType::blitz); };

	switch (word) {
	case UnitType::orders:
		switch (command) {
		case 1: case 2: case 4: case 8: case 0x10: case 0x20: case 0x40: return true;
		default: return false;
		}
	case UnitType::special_actions:
		switch (command) {
		case 0x10000001: return u->select_transport(rules_state, x, y, false) != 0;
		case 0x10000002: {
			// Unload: what it carries, and not at sea or an army's.
			IdList* units = &rules_state.unit_list;
			int32_t n = 0;
			for (auto id = civ3::map::first_unit_at(rules_state, x, y, &slot); id != -1;
			     id = rules_state.tile_units.get(slot, &slot)) {
				Unit* v{static_cast<Unit*>((id_list::object(units, id)))};
				if (v && v->container == u->id)
					n = n + v->carried_count(rules_state) + 1;
			}
			if (n < 1) return false;
			if ((civ3::map::tile_at(rules_state, x, y)->is_water() != 0)) return false;
			return !has(rules_state, u, UnitType::army);
		}
		case 0x10000004: return u->can_airlift(rules_state);
		case 0x10000008: {
			// Pillage: of what is built on a tile without a city or colony.
			if (blitzed_out()) return false;
			Tile* here = map::tile_at(rules_state, x, y);
			if (here->has_city()) return false;
			if (here->has_colony()) return false;
			return (here->get_overlays(0) & 0x1000001fu) != 0;
		}
		case 0x10000010:
			// Bombard: from land, or a ship, or a tactical missile.
			if (blitzed_out()) return false;
			if (!(map::tile_at(rules_state, x, y)->is_water() != 0)) return true;
			if (t->unit_class == UnitType::sea) return true;
			return type_or_army_has(rules_state, u, UnitType::tactical_missile);
		case 0x10000020: return u->can_airdrop(rules_state);
		case 0x10000040: {
			// Build an army: a great leader of no kind or a military one, in a
			// city, with cities enough for one more army.
			if (!(has(rules_state, u, UnitType::great_leader) && (u->leader_kind & 3) == 0)) {
				if (!has(rules_state, u, UnitType::great_leader)) return false;
				if (!(u->leader_kind & Unit::military_leader)) return false;
			}
			if (!map::tile_at(rules_state, x, y)->has_city()) return false;
			const int32_t armies = static_cast<int16_t>(civ3::player(rules_state, owner)->army_count);
			const auto needed = static_cast<int32_t>(static_cast<uint32_t>(armies + 1) * static_cast<uint32_t>(rules_state.scenario.rules.cities_per_army));
			return needed <= civ3::player(rules_state, owner)->city_count;
		}
		case 0x10000080: return u->can_hurry_production(rules_state, nullptr, false);
		case 0x10000100: return u->can_upgrade(rules_state);
		case 0x10000200: return u->can_rescue_captive(rules_state);
		case 0x10008000: {
			// Teleport: from its tile's telepads, else to the best one's.
			if (u->container != -1) return false;
			if (!t->has_action(command)) return false;
			Unit* telepad_storage{};
			if (u->find_telepad(rules_state, rules_state.teleport_x, rules_state.teleport_y, false, &telepad_storage))
				return true;
			return u->find_teleport_target(rules_state, reinterpret_cast<int32_t*>(&rules_state.teleport_x), reinterpret_cast<int32_t*>(&rules_state.teleport_y));
		}
		case 0x10100000:
			// Sacrifice: a hurt unit of a player, not of its own race, in a city.
			if (owner == 0) return false;
			if (has(rules_state, u, UnitType::flag_unit)) return false;
			if (units::hit_points_left(rules_state, u) == 0) return false;
			if (!civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, sacrifice_tech)) return false;
			if (civ3::player(rules_state, owner)->race == u->race) return false;
			return civ3::map::city_at(rules_state, x, y) != 0;
		case 0x10200000:
			// A scientific leader's age, in a city, outside one.
			if (!civ3::map::city_at(rules_state, x, y)) return false;
			if (!has(rules_state, u, UnitType::great_leader)) return false;
			if (!(u->leader_kind & Unit::scientific_leader)) return false;
			return static_cast<uint8_t>(civ3::player(rules_state, owner)->in_science_age(rules_state)) == 0;
		default: return false;
		}
	case UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			return static_cast<uint32_t>(map->colony_blocked(rules_state, x, y, owner)) == 0;
		case 0x20000002:
			return map->city_site_blocked(rules_state, x, y, owner, true) == 0;
		case 0x20000004: return can_do_job(rules_state, u, road);
		case 0x20000008: return can_do_job(rules_state, u, railroad);
		case 0x20000010: return can_do_job(rules_state, u, fortress);
		case 0x20000020: return can_do_job(rules_state, u, mine);
		case 0x20000040:
			if (!job_tech(rules_state, owner, irrigation)) return false;
			return can_do_job(rules_state, u, irrigation);
		case 0x20000080: return can_do_job(rules_state, u, ::clear_forest);
		case 0x20000100: return can_do_job(rules_state, u, clear_jungle);
		case 0x20000200: return can_do_job(rules_state, u, plant_forest);
		case 0x20000400: return can_do_job(rules_state, u, ::clear_pollution);
		case 0x20000800: return civ3::player(rules_state, owner)->city_count > 0;
		case 0x20001000: {
			// Join a city that can grow without an improvement; its yields[3]
			// not below 0 [what: not known].
			City* city = civ3::map::city_at(rules_state, x, y);
			if (!city) return false;
			if (city->requires_improvement_to_grow(rules_state) != -1) return false;
			return city->yields[3] >= 0;
		}
		case 0x20002000: return can_do_job(rules_state, u, airfield);
		case 0x20004000: return can_do_job(rules_state, u, radar_tower);
		case 0x20008000: return can_do_job(rules_state, u, outpost);
		case 0x20010000: return can_do_job(rules_state, u, barricade);
		default: return false;
		}
	case UnitType::air_missions:
		switch (command) {
		case 0x30000001: return !(u->status & has_attacked) || has(rules_state, u, UnitType::blitz);
		case 0x30000002: case 0x30000004: case 0x30000008: return true;
		case 0x30000010:
			if (blitzed_out()) return false;
			return civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, precision_strike_tech);
		default: return false;
		}
	case UnitType::actions_mix:
		switch (command) {
		case 0x40000001: return again(0x40);
		case 0x40000002:
			if (type_or_army_has(rules_state, u, UnitType::nuclear)) return false;
			if (type_or_army_has(rules_state, u, UnitType::cruise_missile)) return false;
			return again(0x10000010);
		case 0x40000004:
			if (job_tech(rules_state, owner, road) && job_resources(rules_state, owner, road, x, y)) return true;
			return u->can_build_railroad_at(rules_state, x, y);
		case 0x40000008: return job_tech(rules_state, owner, road) && job_resources(rules_state, owner, road, x, y);
		case 0x40000010: return job_tech(rules_state, owner, railroad) && job_resources(rules_state, owner, railroad, x, y);
		case 0x40000020:
			if (civ3::player(rules_state, owner)->city_count <= 0) return false;
			if (job_tech(rules_state, owner, road) && job_resources(rules_state, owner, road, x, y)) return true;
			return job_tech(rules_state, owner, railroad) && job_resources(rules_state, owner, railroad, x, y);
		case 0x40000040: {
			// Irrigate the nearest city's tiles: one that can grow without an
			// improvement, with fresh water near it or its owner's tech.
			City* city = nearest_city(rules_state, u);
			if (!city) return false;
			if (city->requires_improvement_to_grow(rules_state) != -1) return false;
			if (!civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, irrigates_anywhere) &&
			    static_cast<uint8_t>(map->near_fresh_water(int32_t{city->x}, int32_t{city->y}, true)) == 0)
				return false;
			return job_tech(rules_state, owner, irrigation);
		}
		case 0x40000080:
			if (!again(0x20000800)) return false;
			return job_tech(rules_state, owner, ::clear_forest);
		case 0x40000100:
			if (!again(0x20000800)) return false;
			return job_tech(rules_state, owner, clear_jungle);
		case 0x40000200:
			if (!again(0x20000800)) return false;
			return job_tech(rules_state, owner, ::clear_pollution);
		case 0x40000400:
		case 0x40004000:
			if (!again(0x20000800)) return false;
			return nearest_city(rules_state, u) != 0;
		case 0x40000800: return again(0x20000800);
		case 0x40001000:
		case 0x40002000:
			if (type_or_army_has(rules_state, u, UnitType::nuclear)) return false;
			if (type_or_army_has(rules_state, u, UnitType::cruise_missile)) return false;
			return again(command == 0x40001000 ? 0x30000001 : 0x30000010);
		case 0x40008000:
			if (civ3::player(rules_state, owner)->city_count <= 0) return false;
			if (again(0x10)) return true;
			return again(0x30000008);
		case 0x40010000: return true;
		default: return false;
		}
	default: return false;
	}
}

// Not in an army; in a city that builds what it upgrades to, of the
// improvement its class needs, with gold enough.
bool civ3::Unit::can_upgrade(civ3::GameState& rules_state) {
	Unit* u = this;
	if (Unit* container = find_unit(&rules_state.unit_list, u->container); container && container->has_ability(rules_state, UnitType::army))
		return false;
	City* city = civ3::map::city_at(rules_state, u->x, u->y);
	if (!city) return false;
	if (city->upgrade_type(rules_state, u->type) == -1) return false;
	const int32_t owner = u->owner;
	const int32_t gold = civ3::player(rules_state, owner)->gold_rest + civ3::player(rules_state, owner)->gold_key;
	if (u->upgrade_cost(rules_state) > gold) return false;
	City* again = civ3::map::city_at(rules_state, u->x, u->y);
	if (!again) return false;
	switch (civ3::scenario::unit_type(rules_state, u->type)->unit_class) {
	case UnitType::land: return improvements_with_flag(rules_state, again, barracks) > 0;
	case UnitType::sea: return improvements_with_flag(rules_state, again, harbour) > 0;
	case UnitType::air: return improvements_with_flag(rules_state, again, airport) > 0;
	default: return false;
	}
}

// The difference of the two types' costs times RULE's upgrade cost, halved
// by a wonder, and for a player no person plays divided by the difficulty
// above the third; none below 0.
int32_t civ3::Unit::upgrade_cost(civ3::GameState& rules_state) {
	Unit* u = this;
	City* city = civ3::map::city_at(rules_state, u->x, u->y);
	if (!city) return 0;
	const auto to = city->upgrade_type(rules_state, u->type);
	if (to == -1) return 0;
	Player* p = civ3::player(rules_state, u->owner);
	const auto from_cost = p->unit_cost(rules_state, u->type, false);
	const auto to_cost = p->unit_cost(rules_state, to, false);
	int32_t cost = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.upgrade_cost) * static_cast<uint32_t>(to_cost - from_cost));
	if (civ3::player(rules_state, u->owner)->count_wonders_with_flag(rules_state, halves_upgrades, nullptr) > 0)
		cost /= 2;
	Game* game = &rules_state.game;
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(rules_state, u->owner)->id) & 31);
	if (!(game->human_players & bit)) {
		const int32_t difficulty = game->difficulty;
		if (difficulty > 4) cost /= 8;
		else if (difficulty > 3) cost /= 6;
		else if (difficulty > 2) cost /= 4;
	}
	return cost < 0 ? 0 : cost;
}

// One without a captive of its own, on a tile with a captive (a unit of
// ability 0xd) that its race may free: any where the scenario lets any be
// captured, else one of another race, or where civilizations are allied, one
// of the same alliance (or of its own race outside any). The walk's next
// slot is a local 4 below the entry esp.
bool civ3::Unit::can_rescue_captive(civ3::GameState& rules_state) {
	Unit* u = this;
	if (u->captive_race != -1) return false;
	const int32_t x = u->x, y = u->y;
	if (!rules_state.scenario.map.in_bounds(x, y)) return false;
	int32_t s_storage{};
	const Stack s{&s_storage};
	IdList* units = &rules_state.unit_list;
	const auto race = [&](int32_t p) { return int32_t{civ3::player(rules_state, p)->race}; };
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	const auto alliance = [&](int32_t r) { return setup->civ_alliance(r); };
	for (int32_t id = s.first(rules_state, map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
		Unit* v = find_unit(units, id);
		if (!v || !has(rules_state, v, UnitType::flag_unit)) continue;
		if (rules_state.scenario.game_setup.capture_any_flag) return true;
		if (rules_state.game.flags & civs_allied) {
			if (alliance(race(v->owner)) == 0) return race(v->owner) == race(u->owner);
			const int32_t theirs = race(v->owner);
			const int32_t ours = alliance(race(u->owner));
			return alliance(theirs) == ours;
		}
		if (race(v->owner) != race(u->owner)) return true;
	}
	return false;
}

// Its rescue of the first captive on its tile it can free, as
// can_rescue_captive asks, in the unit list's order: the replay's, the
// captive's race and type carried, the screen player of the captive's race
// told THEY_TOOK_FLAG outside the alliances' games and those that let any
// flag be taken; then the captive goes.
void civ3::Unit::rescue_captive(civ3::GameState& rules_state) {
	Unit* u = this;
	IdList* units = &rules_state.unit_list;
	const auto race = [&](int32_t p) { return int32_t{civ3::player(rules_state, p)->race}; };
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	const auto alliance = [&](int32_t r) { return setup->civ_alliance(r); };
	const auto any_flag = [&] { return rules_state.scenario.game_setup.capture_any_flag != 0; };
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* v = find_unit(units, id);
		if (!v || v->x != u->x || v->y != u->y || !has(rules_state, v, UnitType::flag_unit)) continue;
		bool frees;
		if (rules_state.scenario.game_setup.capture_any_flag == 1) {
			frees = true;
		} else if (rules_state.game.flags & civs_allied) {
			if (alliance(race(v->owner)) == 0) {
				frees = race(v->owner) == race(u->owner);
			} else {
				const int32_t theirs = race(v->owner);
				const int32_t ours = alliance(race(u->owner));
				frees = alliance(theirs) == ours;
			}
		} else {
			frees = race(v->owner) != race(u->owner);
		}
		if (!frees) continue;
		// 0x005c0d2a pushes the rescuer's owner and coordinates as dwords.
		rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_rescue), u->owner, u->x, u->y, nullptr, 0);
		u->captive_race = static_cast<int8_t>(v->race);
		u->captive_type = static_cast<int16_t>(v->type);
		if (race(v->owner) == race(civ3::game::the_interface().screen_player()) && !(rules_state.game.flags & civs_allied) &&
		    !any_flag()) {
			civ3::game::Popup form(civ3::game::PopupKind::shared);
			const char* const leader =
			    civ3::player(rules_state, u->owner)->leader_name(rules_state);
			engine::text_param_string(0, leader, -1, -1);
			const uint32_t flag = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? network_popup : 0;
			form.text(::source_literals::str_they_took_flag.ptr(), M32, nullptr, flag);
			form.show();
		}
		v->despawn(rules_state, 0, false, false, false, false, false, false);
		return;
	}
}

// The great leader's hurry of an improvement (the city's order, read into
// locals 4 and 8 below the entry esp): a leader of no kind hurries a wonder
// or a spaceship part, a military one anything but a great wonder, a
// scientific one anything; a strict hurry not an ordinary improvement
// cheaper than the leader's least.
bool civ3::Unit::can_hurry_production(civ3::GameState& rules_state, City* city, bool strict) {
	Unit* u = this;
	if (!city) city = civ3::map::city_at(rules_state, u->x, u->y);
	if (!city) return false;
	int32_t type{};
	int32_t id{};
	city->get_order(&type, &id);
	if (type != City::improvement) return false;
	const int32_t building = id;
	Building* b = civ3::scenario::building(rules_state, building);
	const auto wonderish = [&] { return (b->characteristics & (wonder | small_wonder)) != 0; };
	const auto cost = [&] {
		return civ3::player(rules_state, u->owner)->improvement_cost(rules_state, building, false);
	};
	if (has(rules_state, u, UnitType::great_leader) && (u->leader_kind & 3) == 0)
		return wonderish() || b->spaceship_part != -1;
	if (has(rules_state, u, UnitType::great_leader) && (u->leader_kind & Unit::military_leader)) {
		if (!(b->characteristics & small_wonder) && wonderish()) return false;
		return !(strict && !wonderish() && cost() < military_hurry_least);
	}
	if (!type_or_army_has(rules_state, u, UnitType::great_leader)) return false;
	if (!(u->leader_kind & Unit::scientific_leader)) return false;
	return !(strict && !wonderish() && cost() < scientific_hurry_least);
}

// From a city with an airport that has not airlifted this turn, or an
// airfield whose airbase has not.
bool civ3::Unit::can_airlift(civ3::GameState& rules_state) {
	Unit* u = this;
	City* city = civ3::map::city_at(rules_state, u->x, u->y);
	if (city && improvements_with_flag(rules_state, city, airport) > 0 && !(city->status & airlifted)) return true;
	Tile* t = civ3::map::tile_at(rules_state, u->x, u->y);
	if (!t->has_airfield(0)) return false;
	MapBuilding* airbase = airbase_at(rules_state, t);
	return airbase && airbase->airlifted == 0;
}

// An aircraft that carries something, or a unit that has not moved, in a
// city with an airport or on an airfield. The walk's next slot is a local 4
// below the entry esp.
bool civ3::Unit::can_airdrop(civ3::GameState& rules_state) {
	Unit* u = this;
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::air) {
		int32_t next{};
		IdList* units = &rules_state.unit_list;
		int32_t n = 0;
		for (auto id = civ3::map::first_unit_at(rules_state, u->x, u->y, &next);
		     id != -1; id = rules_state.tile_units.get(next, &next)) {
			Unit* v{static_cast<Unit*>((id_list::object(units, id)))};
			if (v && v->container == u->id)
				n = n + v->carried_count(rules_state) + 1;
		}
		return n > 0;
	}
	City* city = civ3::map::city_at(rules_state, u->x, u->y);
	if (city && u->moves_used == 0 && improvements_with_flag(rules_state, city, airport) > 0) return true;
	Tile* t = civ3::map::tile_at(rules_state, u->x, u->y);
	if (!t->has_airfield(0)) return false;
	return airbase_at(rules_state, t) && u->moves_used == 0;
}

// Not water its owner has explored, nor a tile the search finds a holder of.
bool civ3::Unit::check_airdrop_target(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	if ((t->is_water() != 0)) {
		const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(rules_state, u->owner)->id) & 31);
		if (civ3::map::tile_at(rules_state, x, y)->explored & bit) return false;
	}
	return !search(rules_state, airdrop_search, x, y, u, 0, any_player);
}

// An airfield of its owner's, or a tile the search finds: a city with an
// airport (the search's building flags).
bool civ3::Unit::check_airlift_target(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (owns_building_at(rules_state, u, x, y)) return true;
	rules_state.path_finder.improvement_flags = airport;
	return search(rules_state, airlift_search, x, y, u, 0, 1);
}

// The search's argument is the same whether the unit has ability 3 or not.
bool civ3::Unit::check_precision_strike_target(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	return search(rules_state, precision_search, x, y, u, 0, any_player);
}

// Within six times its type's operational range (500 for none), by the sum
// of the distances in x and y halved, the short way round where the map
// wraps.
bool civ3::Unit::in_rebase_range(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	int32_t dx = civ3::wrapping_abs(x - u->x), dy = civ3::wrapping_abs(y - u->y);
	if ((map->wrap_flags & Map::wraps_x) && dx > map->width / 2) dx = map->width - dx;
	if ((map->wrap_flags & Map::wraps_y) && dy > map->height / 2) dy = map->height - dy;
	int32_t range = civ3::scenario::unit_type(rules_state, u->type)->operational_range;
	if (range < 1) range = unlimited_range;
	return (dx + dy) / 2 <= static_cast<int32_t>(static_cast<uint32_t>(range) * static_cast<uint32_t>(rebase_reach));
}

// In range by the map's distances, then an airfield of its owner's or a
// tile the search finds.
bool civ3::Unit::check_rebase_target(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t dx = map->distance_x(x, u->x);
	const int32_t dy = map->distance_y(y, u->y);
	int32_t range = civ3::scenario::unit_type(rules_state, u->type)->operational_range;
	if (range < 1) range = unlimited_range;
	if ((dy + dx) / 2 > static_cast<int32_t>(static_cast<uint32_t>(range) * static_cast<uint32_t>(rebase_reach))) return false;
	if (owns_building_at(rules_state, u, x, y)) return true;
	return search(rules_state, rebase_search, x, y, u, 0, 1);
}

// A telepad on (x, y) for the unit: a city's that it may use, else a unit's
// of its owner (can_carry_by_telepad), the first or, with `ask` for the
// player at the screen, the one picked of several, whose choices name each
// with its hit points less one. The result in `out` (none for a city's); the
// walk's next slot is in y's argument slot (the original keeps it in x's),
// which the `ret` pops, the number's text a local 0x50 below the
// entry esp.
bool civ3::Unit::find_telepad(civ3::GameState& rules_state, int32_t x, int32_t y, bool ask, Unit** out) {
	Unit* u = this;
	civ3::game::Popup popup(civ3::game::PopupKind::telepad);
	int32_t next = y;
	int32_t number{};
	(*out) = nullptr;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return false;
	const int32_t owner = u->owner;
	const auto at_screen = [&] { return civ3::game::the_interface().screen_player() == owner; };
	if (ask && at_screen())
		popup.text(::source_literals::str_select_telepad.ptr(), static_cast<int32_t>(M32), nullptr, civ3::game::Popup::cancel);
	if (City* city = civ3::map::city_at(rules_state, x, y);
	    city && city->can_teleport(rules_state, u))
		return true;
	if (!map->in_bounds(x, y)) return false;
	const Stack s{&next};
	IdList* units = &rules_state.unit_list;
	int32_t found = 0;
	Unit* first = nullptr;
	for (int32_t id = s.first(rules_state, map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
		Unit* v = find_unit(units, id);
		if (!v || v->owner != owner || !v->can_carry_by_telepad(rules_state, u)) continue;
		++found;
		if (!ask) {
			(*out) = v;
			return true;
		}
		if (found == 1) first = v;
		if (!at_screen()) continue;
		civ3::temp_str()[0] = 0;
		append(v->name[0] ? v->name.ptr() : civ3::scenario::unit_type(rules_state, v->type)->name.ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_open_paren.ptr());

		append(civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(civ3::labels::space_available / 4)]));
		append(::civ3::source_literals::str_space.ptr());
		const int32_t left = units::hit_points_left(rules_state, v) - 1 > 0 ? units::hit_points_left(rules_state, v) - 1 : 0;
		civ3::crt::write_decimal(reinterpret_cast<char*>(&number), left);
		append(reinterpret_cast<const char*>(&number));
		append(::civ3::source_literals::str_close_paren.ptr());
		popup.add_choice(civ3::temp_str().ptr(), v->id);
	}
	if (found == 0) return false;
	if (found == 1 || !at_screen()) {
		(*out) = first;
		return static_cast<bool>(first);
	}
	const auto choice = popup.show();
	Unit* picked = find_unit(units, choice);
	(*out) = picked;
	return static_cast<bool>(picked);
}

// Whether the teleport's mode may pick (x, y): land the unit's owner has
// explored, with a telepad of its owner's to carry it there (find_telepad,
// unasked, whose result goes into y's argument slot).
bool civ3::Unit::check_teleport_target(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	Unit* result_storage{};
	if ((civ3::map::tile_at(rules_state, x, y)->is_water() != 0)) return false;
	const int32_t owner = u->owner;
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(rules_state, owner)->id) & 31);
	if (!(civ3::map::tile_at(rules_state, x, y)->explored & bit)) return false;
	return u->find_telepad(rules_state, x, y, false, &result_storage);
}

// The telepad its AI likes best (its vtable's unknown_2c) of its owner's
// units and cities, in `out_x` and `out_y` (-1 for none), and whether it can
// teleport there; the telepad's result is in out_y's argument slot.
bool civ3::Unit::find_teleport_target(civ3::GameState& rules_state, int32_t* out_x, int32_t* out_y) {
	Unit* u = this;
	Unit* telepad_storage{};
	(*out_x) = M32;
	int32_t best = 0;
	(*out_y) = M32;
	IdList* units = &rules_state.unit_list;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* v = find_unit(units, id);
		if (!v || v->owner != u->owner || !v->can_carry_by_telepad(rules_state, u)) continue;
		const auto score = u->ai_site_value(rules_state, v->x, v->y, nullptr);
		if (score <= best) continue;
		best = score;
		(*out_x) = static_cast<uint32_t>(v->x);
		(*out_y) = static_cast<uint32_t>(v->y);
	}
	IdList* cities = &rules_state.city_list;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || int32_t{city->owner} != u->owner ||
		    !city->can_teleport(rules_state, u))
			continue;
		const int32_t cx = city->x, cy = city->y;
		const auto score = static_cast<int32_t>(u->ai_site_value(rules_state, cx, cy, city));
		if (score <= best) continue;
		best = score;
		(*out_x) = static_cast<uint32_t>(cx);
		(*out_y) = static_cast<uint32_t>(cy);
	}
	const auto x = static_cast<int32_t>((*out_x)), y = static_cast<int32_t>((*out_y));
	Map* map = &rules_state.scenario.map;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return false;
	return u->find_telepad(rules_state, x, y, false, &telepad_storage);
}

// The original asks the target's tile before the unit's; a land unit may
// attack a land tile from the sea only as an amphibious unit with an attack
// that has not attacked (or has blitz). Then the target's type, or the type
// it is a strategy of, among the unit's type's stealth targets.
bool civ3::Unit::can_stealth_attack(civ3::GameState& rules_state, Unit* target) {
	Unit* u = this;
	if (!target) return false;
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	if (t->unit_class == UnitType::land) {
		Tile* there = civ3::map::tile_at(rules_state, target->x, target->y);
		Tile* here = civ3::map::tile_at(rules_state, u->x, u->y);
		if ((there->is_water() != 0)) return false;
		if ((here->is_water() != 0) && !(there->is_water() != 0)) {
			if (!has(rules_state, u, UnitType::amphibious) || u->attack_strength(rules_state) <= 0) return false;
			if ((u->status & has_attacked) && !has(rules_state, u, UnitType::blitz)) return false;
		}
	}
	const int32_t base = civ3::scenario::unit_type(rules_state, target->type)->base_type;
	if (base != -1 && (&civ3::scenario::unit_type(rules_state, u->type)->stealth_targets)->contains(base)) return true;
	return (&civ3::scenario::unit_type(rules_state, u->type)->stealth_targets)->contains(target->type);
}

// The candidates are in a vector kept for them (stealth_target_candidates),
// grown to ten more than it holds when it is full. The original's resize
// also shrinks a vector at least that long (0x005b6a83), which it never
// meets: it resizes only a full vector, whatever an earlier call left.
// The walk's next slot is x's argument slot, as the original's, and the
// growth's fill a local 4 below the entry esp.
bool civ3::Unit::choose_stealth_target(civ3::GameState& rules_state, int32_t player, int32_t x, int32_t y, bool ask, Unit** out) {
	Unit* u = this;
	civ3::game::Popup chooser(civ3::game::PopupKind::stealth_target);
	int32_t next = x;
	int32_t fill{};
	if (out) (*out) = nullptr;
	if (!(civ3::scenario::unit_type(rules_state, u->type)->actions[UnitType::special_actions] & stealth_attack)) return false;
	if (City* city = civ3::map::city_at(rules_state, x, y); city && city->stops_stealth_attack(rules_state))
		return false;
	const bool popup = !static_cast<uint8_t>(civ3::net::is_multiplayer()) && ask &&
	                   civ3::game::the_interface().screen_player() == u->owner;
	if (popup)
		chooser.text(::source_literals::str_select_assassin.ptr(), static_cast<int32_t>(M32), nullptr, 0);
	if (!rules_state.scenario.map.in_bounds(x, y)) return false;
	IdList* units = &rules_state.unit_list;
	std::vector<int32_t>& candidates = rules_state.stealth_target_candidates;
	const auto size = [&] { return static_cast<uint32_t>(candidates.size()); };
	const Stack s{&next};
	int32_t count = 0;
	for (int32_t id = s.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
		Unit* v = find_unit(units, id);
		if (!v || v->owner != player || !u->can_stealth_attack(rules_state, v)) continue;
		++count;
		if (!ask) {
			if (count > 1) return true;
			continue;
		}
		if (popup) {
			civ3::temp_str()[0] = 0;
			append(v->name[0] ? v->name.ptr() : civ3::scenario::unit_type(rules_state, v->type)->name.ptr());
			chooser.add_choice(civ3::temp_str().ptr(), v->id);
		}
		if (static_cast<uint32_t>(count) > size()) {
			fill = 0;
			candidates.insert(candidates.end(), static_cast<uint32_t>(count) + candidates_room - size(), fill);
		}
		candidates[static_cast<uint32_t>(count - 1)] = v->id;
	}
	if (count <= 1 || !out) return false;
	if (popup) {
		const auto choice = chooser.show();
		Unit* picked = find_unit(units, choice);
		(*out) = picked;
		return static_cast<bool>(picked);
	}
	// Its AI's choice: the one it values most, a king at once.
	int32_t best = -1;
	for (int32_t i = 0; i < count; ++i) {
		Unit* v = find_unit(units, candidates[static_cast<uint32_t>(i)]);
		const auto value = static_cast<int32_t>(u->ai_target_value(rules_state, v));
		if (value <= best && !type_or_army_has(rules_state, v, UnitType::king)) continue;
		best = value;
		(*out) = v;
		if (type_or_army_has(rules_state, v, UnitType::king)) break;
	}
	return static_cast<bool>((*out));
}

// A telepad of a type with the telepad action (or bit 28 of the word) for a
// traveller with the teleport action whose type lists the telepad's, with
// more than a hit point left, within its type's range by the distances in
// x and y.
bool civ3::Unit::can_carry_by_telepad(civ3::GameState& rules_state, Unit* traveller) {
	Unit* telepad = this;
	UnitType* t = civ3::scenario::unit_type(rules_state, telepad->type);
	if (!(t->actions[UnitType::special_actions] & 0x10004000u)) return false;
	UnitType* tt = civ3::scenario::unit_type(rules_state, traveller->type);
	if (!(tt->actions[UnitType::special_actions] & 0x10008000u)) return false;
	if (!tt->unit_telepads.contains(telepad->type)) return false;
	if (units::hit_points_left(rules_state, telepad) - 1 <= 0) return false;
	if (units::hit_points_left(rules_state, telepad) - 1 == 0) return false;
	const int32_t d = civ3::wrapping_abs(telepad->y - traveller->y) + civ3::wrapping_abs(telepad->x - traveller->x);
	return d <= t->telepad_range;
}

bool civ3::Unit::can_build_railroad_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	return job_tech(rules_state, u->owner, railroad) && job_resources(rules_state, u->owner, railroad, x, y);
}

// Its teleport (the vtable's), onto the map only, and by a telepad within
// the telepad's type's range by the distances in x and y.
void civ3::Unit::teleport_by(civ3::GameState& rules_state, Unit* telepad, int32_t x, int32_t y) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return;
	if (telepad) {
		const int32_t d = civ3::wrapping_abs(u->y - telepad->y) + civ3::wrapping_abs(u->x - telepad->x);
		if (d > civ3::scenario::unit_type(rules_state, telepad->type)->telepad_range) return;
	}
	u->teleport(rules_state, x, y, telepad);
}

