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

#include "civ3/engine/native/snippets.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/game/replay.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/path_finder.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t magnitude(int32_t v) { return v < 0 ? minus(0, v) : v; }

UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[u32(type)];
}
Building building_of(int32_t b) {
	return civ3::the_scenario().buildings()[u32(b)];
}
WorkerJob job_of(Job j) { return civ3::the_scenario().worker_jobs()[j]; }
Player player_of(int32_t p) { return civ3::player(u32(p)); }

// A player's field as the original reads it, from the first player's.
// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
bool is_water(const Tile& t) {
	return static_cast<uint8_t>(t.is_water()) != 0;
}

bool has(const Unit& u, uint32_t ability) {
	return civ3::units::has_ability(u, static_cast<int32_t>(ability));
}
bool type_has(int32_t type, uint32_t ability) {
	return civ3::biq::unit_type::has_ability(type_of(type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(const Unit& u, uint32_t ability) {
	const int32_t of_army = civ3::units::army_type(u);
	if (type_has(u.type(), ability)) return true;
	return of_army != no_type && type_has(of_army, ability);
}

int32_t clamped(int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; }
int32_t hit_points_left(const Unit& u) {
	return clamped(minus(civ3::units::max_hit_points(u), u.damage()), most_points);
}

City city_at(int32_t x, int32_t y) { return civ3::map::city_at(x, y); }
int32_t improvements_with_flag(const City& city, uint32_t flag) {
	return civ3::cities::count_improvements_with_flag(city, flag);
}

// The airbase of a tile with an airfield, by the tile's building id, as the
// original looks it up in the airbases' list; 0 for none.
civ3::MapBuilding airbase_at(const Tile& t) {
	const auto id = static_cast<int16_t>(t.get_building());
	return civ3::airbases().at_address<civ3::MapBuilding>(civ3::airbases().object(id));
}

// Whether the player has the tech of a worker job, and the resources it
// needs at (x, y); and whether the player can do the job at (x, y), of the
// tile search's flag `flag`.
bool job_tech(int32_t player, Job j) {
	return civ3::players::has_tech(player_of(player), job_of(j).required_tech());
}
bool job_resources(int32_t player, Job j, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::players::has_resources_for_job(player_of(player), static_cast<int32_t>(j), x, y)) != 0;
}
bool can_do_job(const Unit& u, Job j) {
	return static_cast<uint8_t>(civ3::players::can_do_worker_job(player_of(u.owner()), static_cast<int32_t>(j), u.x(), u.y(), false)) != 0;
}

// The city nearest a unit on its landmass, of its owner (find_nearest_city).
City nearest_city(const Unit& u) {
	const auto landmass = static_cast<int16_t>(
		tile_there(u.x(), u.y()).get_landmass());
	return civ3::map::nearest_city(u.x(), u.y(), u.owner(), int32_t{landmass}, static_cast<int32_t>(M32), static_cast<int32_t>(M32), civ3::City::none());
}

// The text of a choice of the telepad's popup, as select_transport writes a
// transport's: strcat's onto temp_str.
void append(civ3::gaddr<const char> s) {
	civ3::gaddr<char> end = civ3::temp_str().ptr();
	while (civ3::deref(end.as<uint8_t>()).get()) end += 1;
	uint8_t b;
	do {
		b = civ3::deref(s.as<const uint8_t>()).get();
		s += 1;
		civ3::deref(end.as<uint8_t>()) = b;
		end += 1;
	} while (b);
}

// The tile search for a target (path_finder_find): whether it finds one.
bool search(uint32_t kind, int32_t x, int32_t y, const Unit& u, uint32_t a6, uint32_t a7) {
	return civ3::path_finder::find(civ3::the_path_finder(), kind, x, y, u.owner(), u.id(), static_cast<int32_t>(a6), a7, 0, false) >= 0;
}

// Whether the player owns the airbase or other building on (x, y).
bool owns_building_at(const Unit& u, int32_t x, int32_t y) {
	const Tile t = tile_there(x, y);
	if (!t.has_airfield(0)) return false;
	return static_cast<int32_t>(t.building_owner()) == u.owner();
}

} // namespace

namespace civ3::biq::unit_type {

bool has_action(UnitType t, uint32_t action) {
	return (t.actions()[action >> 28] & action &
	        UnitType::action_bits) != 0;
}

} // namespace civ3::biq::unit_type

namespace civ3::biq::int_list {

bool contains(IntList l, int32_t v) {
	const int32_t n = l.count();
	for (int32_t i = 0; i < n; ++i)
		if (l.items().first()[u32(i)] == v) return true;
	return false;
}

} // namespace civ3::biq::int_list

namespace civ3::units {

// The moves left, the action's bit in its type's word (read at the word's
// index unchecked, as the original does) and its place on the map first.
// The walks keep their next slot in the command's argument slot.
bool can_perform_command(Unit u, uint32_t command) {
	civ3::storage_t<int32_t> slot_storage = static_cast<int32_t>(command);
	civ3::Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
	const int32_t used = u.moves_used();
	if (clamped(minus(max_move_points(u), used), most_points) <= 0) return false;
	const UnitType t = type_of(u.type());
	const uint32_t word = command >> 28;
	if ((t.actions()[word].get() & command & UnitType::action_bits) == 0)
		return false;
	const Map map = the_map();
	if (!map::in_bounds(map, u.x(), u.y())) return false;
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const auto again = [&](uint32_t other) { return can_perform_command(u, other); };
	const auto blitzed_out = [&] { return (u.status() & has_attacked) && !has(u, UnitType::blitz); };

	switch (word) {
	case UnitType::orders:
		switch (command) {
		case 1: case 2: case 4: case 8: case 0x10: case 0x20: case 0x40: return true;
		default: return false;
		}
	case UnitType::special_actions:
		switch (command) {
		case 0x10000001: return select_transport(u, x, y, false) != 0;
		case 0x10000002: {
			// Unload: what it carries, and not at sea or an army's.
			const IdList units = the_unit_list();
			int32_t n = 0;
			for (auto id = civ3::map::first_unit_at(x, y, slot.ptr()); id != -1;
			     id = tile_units::get(the_tile_units(), slot.get(), slot.ptr())) {
				const Unit v{(id_list::object(units, id)).as<Unit>()};
				if (v && v.container() == u.id())
					n = plus(n, plus(civ3::units::carried_count(v), 1));
			}
			if (n < 1) return false;
			if (is_water(tile_there(x, y))) return false;
			return !has(u, UnitType::army);
		}
		case 0x10000004: return can_airlift(u);
		case 0x10000008: {
			// Pillage: of what is built on a tile without a city or colony.
			if (blitzed_out()) return false;
			const Tile here = map::tile_at(x, y);
			if (tile::has_city(here)) return false;
			if (tile::has_colony(here)) return false;
			return (here.get_overlays(0) & 0x1000001fu) != 0;
		}
		case 0x10000010:
			// Bombard: from land, or a ship, or a tactical missile.
			if (blitzed_out()) return false;
			if (!is_water(map::tile_at(x, y))) return true;
			if (t.unit_class() == UnitType::sea) return true;
			return type_or_army_has(u, UnitType::tactical_missile);
		case 0x10000020: return can_airdrop(u);
		case 0x10000040: {
			// Build an army: a great leader of no kind or a military one, in a
			// city, with cities enough for one more army.
			if (!(has(u, UnitType::great_leader) && (u.leader_kind() & 3) == 0)) {
				if (!has(u, UnitType::great_leader)) return false;
				if (!(u.leader_kind() & Unit::military_leader)) return false;
			}
			if (!tile::has_city(map::tile_at(x, y))) return false;
			const int32_t armies = static_cast<int16_t>(civ3::player(owner).army_count().get());
			const auto needed = static_cast<int32_t>(u32(plus(armies, 1)) * u32(civ3::the_scenario().rules().cities_per_army().get()));
			return needed <= civ3::player(owner).city_count();
		}
		case 0x10000080: return can_hurry_production(u, City{0}, false);
		case 0x10000100: return can_upgrade(u);
		case 0x10000200: return can_rescue_captive(u);
		case 0x10008000: {
			// Teleport: from its tile's telepads, else to the best one's.
			if (u.container() != -1) return false;
			if (!biq::unit_type::has_action(t, command)) return false;
			civ3::storage_t<civ3::gaddr<Unit>> telepad_storage{};
			if (find_telepad(u, civ3::teleport_x(), civ3::teleport_y(), false, civ3::local_view<civ3::gaddr<Unit>>(telepad_storage).ptr()))
				return true;
			return find_teleport_target(u, civ3::teleport_x().ptr().as<int32_t>(), civ3::teleport_y().ptr().as<int32_t>());
		}
		case 0x10100000:
			// Sacrifice: a hurt unit of a player, not of its own race, in a city.
			if (owner == 0) return false;
			if (has(u, UnitType::flag_unit)) return false;
			if (hit_points_left(u) == 0) return false;
			if (!players::knows_tech_with_flags(player_of(owner), sacrifice_tech)) return false;
			if (civ3::player(owner).race() == u.race()) return false;
			return city_at(x, y) != 0;
		case 0x10200000:
			// A scientific leader's age, in a city, outside one.
			if (!city_at(x, y)) return false;
			if (!has(u, UnitType::great_leader)) return false;
			if (!(u.leader_kind() & Unit::scientific_leader)) return false;
			return static_cast<uint8_t>(civ3::players::in_science_age(player_of(owner))) == 0;
		default: return false;
		}
	case UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			return static_cast<uint32_t>(civ3::map::colony_blocked(map, x, y, owner)) == 0;
		case 0x20000002:
			return map::city_site_blocked(map, x, y, owner, true) == 0;
		case 0x20000004: return can_do_job(u, road);
		case 0x20000008: return can_do_job(u, railroad);
		case 0x20000010: return can_do_job(u, fortress);
		case 0x20000020: return can_do_job(u, mine);
		case 0x20000040:
			if (!job_tech(owner, irrigation)) return false;
			return can_do_job(u, irrigation);
		case 0x20000080: return can_do_job(u, clear_forest);
		case 0x20000100: return can_do_job(u, clear_jungle);
		case 0x20000200: return can_do_job(u, plant_forest);
		case 0x20000400: return can_do_job(u, clear_pollution);
		case 0x20000800: return civ3::player(owner).city_count() > 0;
		case 0x20001000: {
			// Join a city that can grow without an improvement; its yields[3]
			// not below 0 [what: not known].
			const City city = city_at(x, y);
			if (!city) return false;
			if (cities::requires_improvement_to_grow(city) != -1) return false;
			return city.yields()[3] >= 0;
		}
		case 0x20002000: return can_do_job(u, airfield);
		case 0x20004000: return can_do_job(u, radar_tower);
		case 0x20008000: return can_do_job(u, outpost);
		case 0x20010000: return can_do_job(u, barricade);
		default: return false;
		}
	case UnitType::air_missions:
		switch (command) {
		case 0x30000001: return !(u.status() & has_attacked) || has(u, UnitType::blitz);
		case 0x30000002: case 0x30000004: case 0x30000008: return true;
		case 0x30000010:
			if (blitzed_out()) return false;
			return players::knows_tech_with_flags(player_of(owner), precision_strike_tech);
		default: return false;
		}
	case UnitType::actions_mix:
		switch (command) {
		case 0x40000001: return again(0x40);
		case 0x40000002:
			if (type_or_army_has(u, UnitType::nuclear)) return false;
			if (type_or_army_has(u, UnitType::cruise_missile)) return false;
			return again(0x10000010);
		case 0x40000004:
			if (job_tech(owner, road) && job_resources(owner, road, x, y)) return true;
			return can_build_railroad_at(u, x, y);
		case 0x40000008: return job_tech(owner, road) && job_resources(owner, road, x, y);
		case 0x40000010: return job_tech(owner, railroad) && job_resources(owner, railroad, x, y);
		case 0x40000020:
			if (civ3::player(owner).city_count() <= 0) return false;
			if (job_tech(owner, road) && job_resources(owner, road, x, y)) return true;
			return job_tech(owner, railroad) && job_resources(owner, railroad, x, y);
		case 0x40000040: {
			// Irrigate the nearest city's tiles: one that can grow without an
			// improvement, with fresh water near it or its owner's tech.
			const City city = nearest_city(u);
			if (!city) return false;
			if (cities::requires_improvement_to_grow(city) != -1) return false;
			if (!players::knows_tech_with_flags(player_of(owner), irrigates_anywhere) &&
			    static_cast<uint8_t>(civ3::map::near_fresh_water(map, int32_t{city.x()}, int32_t{city.y()}, true)) == 0)
				return false;
			return job_tech(owner, irrigation);
		}
		case 0x40000080:
			if (!again(0x20000800)) return false;
			return job_tech(owner, clear_forest);
		case 0x40000100:
			if (!again(0x20000800)) return false;
			return job_tech(owner, clear_jungle);
		case 0x40000200:
			if (!again(0x20000800)) return false;
			return job_tech(owner, clear_pollution);
		case 0x40000400:
		case 0x40004000:
			if (!again(0x20000800)) return false;
			return nearest_city(u) != 0;
		case 0x40000800: return again(0x20000800);
		case 0x40001000:
		case 0x40002000:
			if (type_or_army_has(u, UnitType::nuclear)) return false;
			if (type_or_army_has(u, UnitType::cruise_missile)) return false;
			return again(command == 0x40001000 ? 0x30000001 : 0x30000010);
		case 0x40008000:
			if (civ3::player(owner).city_count() <= 0) return false;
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
bool can_upgrade(Unit u) {
	if (const Unit container = find_unit(the_unit_list(), u.container()); container && has_ability(container, UnitType::army))
		return false;
	const City city = city_at(u.x(), u.y());
	if (!city) return false;
	if (civ3::cities::upgrade_type(city, u.type()) == -1) return false;
	const int32_t owner = u.owner();
	const int32_t gold = plus(civ3::player(owner).gold_rest(),
	                          civ3::player(owner).gold_key());
	if (upgrade_cost(u) > gold) return false;
	const City again = city_at(u.x(), u.y());
	if (!again) return false;
	switch (type_of(u.type()).unit_class()) {
	case UnitType::land: return improvements_with_flag(again, barracks) > 0;
	case UnitType::sea: return improvements_with_flag(again, harbour) > 0;
	case UnitType::air: return improvements_with_flag(again, airport) > 0;
	default: return false;
	}
}

// The difference of the two types' costs times RULE's upgrade cost, halved
// by a wonder, and for a player no person plays divided by the difficulty
// above the third; none below 0.
int32_t upgrade_cost(Unit u) {
	const City city = city_at(u.x(), u.y());
	if (!city) return 0;
	const auto to = civ3::cities::upgrade_type(city, u.type());
	if (to == -1) return 0;
	const Player p = player_of(u.owner());
	const auto from_cost = civ3::players::unit_cost(p, u.type(), false);
	const auto to_cost = civ3::players::unit_cost(p, to, false);
	int32_t cost = static_cast<int32_t>(u32(civ3::the_scenario().rules().upgrade_cost()) * u32(minus(to_cost, from_cost)));
	if (players::count_wonders_with_flag(player_of(u.owner()), halves_upgrades, City{0}) > 0)
		cost /= 2;
	const Game game = the_game();
	const uint32_t bit = 1u << (u32(civ3::player(u.owner()).id()) & 31);
	if (!(game.human_players() & bit)) {
		const int32_t difficulty = game.difficulty();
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
bool can_rescue_captive(Unit u) {
	if (u.captive_race() != -1) return false;
	const int32_t x = u.x(), y = u.y();
	if (!map::in_bounds(the_map(), x, y)) return false;
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	const IdList units = the_unit_list();
	const auto race = [&](int32_t p) { return int32_t{civ3::player(p).race()}; };
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const auto alliance = [&](int32_t r) { return biq::game_setup::civ_alliance(setup, r); };
	for (int32_t id = s.first(map::tile_at(x, y)); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || !has(v, UnitType::flag_unit)) continue;
		if (civ3::the_scenario().game_setup().capture_any_flag()) return true;
		if (the_game().flags() & civs_allied) {
			if (alliance(race(v.owner())) == 0) return race(v.owner()) == race(u.owner());
			const int32_t theirs = race(v.owner());
			const int32_t ours = alliance(race(u.owner()));
			return alliance(theirs) == ours;
		}
		if (race(v.owner()) != race(u.owner())) return true;
	}
	return false;
}

// Its rescue of the first captive on its tile it can free, as
// can_rescue_captive asks, in the unit list's order: the replay's, the
// captive's race and type carried, the screen player of the captive's race
// told THEY_TOOK_FLAG outside the alliances' games and those that let any
// flag be taken; then the captive goes.
void rescue_captive(Unit u) {
	const IdList units = the_unit_list();
	const auto race = [&](int32_t p) { return int32_t{civ3::player(p).race()}; };
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const auto alliance = [&](int32_t r) { return biq::game_setup::civ_alliance(setup, r); };
	const auto any_flag = [&] { return civ3::the_scenario().game_setup().capture_any_flag() != 0; };
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit v = find_unit(units, id);
		if (!v || v.x() != u.x() || v.y() != u.y() || !has(v, UnitType::flag_unit)) continue;
		bool frees;
		if (civ3::the_scenario().game_setup().capture_any_flag().get() == 1) {
			frees = true;
		} else if (the_game().flags() & civs_allied) {
			if (alliance(race(v.owner())) == 0) {
				frees = race(v.owner()) == race(u.owner());
			} else {
				const int32_t theirs = race(v.owner());
				const int32_t ours = alliance(race(u.owner()));
				frees = alliance(theirs) == ours;
			}
		} else {
			frees = race(v.owner()) != race(u.owner());
		}
		if (!frees) continue;
		// 0x005c0d2a pushes the rescuer's owner and coordinates as dwords.
		civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_rescue), u.owner(), u.x(), u.y(), nullptr, 0);
		u.captive_race() = static_cast<int8_t>(v.race());
		u.captive_type() = static_cast<int16_t>(v.type());
		if (race(v.owner()) == race(civ3::the_main_screen().screen_player()) && !(the_game().flags() & civs_allied) &&
		    !any_flag()) {
			const Popup form(civ3::ui::get_popup_form());
			const gaddr<const char> leader =
			    players::leader_name(player_of(u.owner()));
			engine::text_param_string(0, leader, -1, -1);
			const uint32_t flag = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? network_popup : 0;
			form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_they_took_flag.ptr(), M32, 0, flag, 0);
			civ3::ui::popup_show(form, 0, 0);
		}
		civ3::units::despawn(v, 0, false, false, false, false, false, false);
		return;
	}
}

// The great leader's hurry of an improvement (the city's order, read into
// locals 4 and 8 below the entry esp): a leader of no kind hurries a wonder
// or a spaceship part, a military one anything but a great wonder, a
// scientific one anything; a strict hurry not an ordinary improvement
// cheaper than the leader's least.
bool can_hurry_production(Unit u, City city, bool strict) {
	if (!city) city = city_at(u.x(), u.y());
	if (!city) return false;
	civ3::storage_t<int32_t> type_storage{};
	const civ3::Local<int32_t> type = civ3::local_view<int32_t>(type_storage);
	civ3::storage_t<int32_t> id_storage{};
	const civ3::Local<int32_t> id = civ3::local_view<int32_t>(id_storage);
	civ3::cities::get_order(city, type.ptr(), id.ptr());
	if (type.get() != City::improvement) return false;
	const int32_t building = id.get();
	const Building b = building_of(building);
	const auto wonderish = [&] { return (b.characteristics() & (wonder | small_wonder)) != 0; };
	const auto cost = [&] {
		return civ3::players::improvement_cost(player_of(u.owner()), building, false);
	};
	if (has(u, UnitType::great_leader) && (u.leader_kind() & 3) == 0)
		return wonderish() || b.spaceship_part() != -1;
	if (has(u, UnitType::great_leader) && (u.leader_kind() & Unit::military_leader)) {
		if (!(b.characteristics() & small_wonder) && wonderish()) return false;
		return !(strict && !wonderish() && cost() < military_hurry_least);
	}
	if (!type_or_army_has(u, UnitType::great_leader)) return false;
	if (!(u.leader_kind() & Unit::scientific_leader)) return false;
	return !(strict && !wonderish() && cost() < scientific_hurry_least);
}

// From a city with an airport that has not airlifted this turn, or an
// airfield whose airbase has not.
bool can_airlift(Unit u) {
	const City city = city_at(u.x(), u.y());
	if (city && improvements_with_flag(city, airport) > 0 && !(city.status() & airlifted)) return true;
	const Tile t = tile_there(u.x(), u.y());
	if (!t.has_airfield(0)) return false;
	const MapBuilding airbase = airbase_at(t);
	return airbase && airbase.airlifted() == 0;
}

// An aircraft that carries something, or a unit that has not moved, in a
// city with an airport or on an airfield. The walk's next slot is a local 4
// below the entry esp.
bool can_airdrop(Unit u) {
	if (type_of(u.type()).unit_class() == UnitType::air) {
		civ3::storage_t<int32_t> next_storage{};
		const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
		const IdList units = the_unit_list();
		int32_t n = 0;
		for (auto id = civ3::map::first_unit_at(u.x(), u.y(), next.ptr());
		     id != -1; id = tile_units::get(the_tile_units(), next.get(), next.ptr())) {
			const Unit v{(id_list::object(units, id)).as<Unit>()};
			if (v && v.container() == u.id())
				n = plus(n, plus(civ3::units::carried_count(v), 1));
		}
		return n > 0;
	}
	const City city = city_at(u.x(), u.y());
	if (city && u.moves_used() == 0 && improvements_with_flag(city, airport) > 0) return true;
	const Tile t = tile_there(u.x(), u.y());
	if (!t.has_airfield(0)) return false;
	return airbase_at(t) && u.moves_used() == 0;
}

// Not water its owner has explored, nor a tile the search finds a holder of.
bool check_airdrop_target(Unit u, int32_t x, int32_t y) {
	const Tile t = tile_there(x, y);
	if (is_water(t)) {
		const uint32_t bit = 1u << (u32(civ3::player(u.owner()).id()) & 31);
		if (tile_there(x, y).explored() & bit) return false;
	}
	return !search(airdrop_search, x, y, u, 0, any_player);
}

// An airfield of its owner's, or a tile the search finds: a city with an
// airport (the search's building flags).
bool check_airlift_target(Unit u, int32_t x, int32_t y) {
	if (owns_building_at(u, x, y)) return true;
	the_path_finder().improvement_flags() = airport;
	return search(airlift_search, x, y, u, 0, 1);
}

// The search's argument is the same whether the unit has ability 3 or not.
bool check_precision_strike_target(Unit u, int32_t x, int32_t y) {
	return search(precision_search, x, y, u, 0, any_player);
}

// Within six times its type's operational range (500 for none), by the sum
// of the distances in x and y halved, the short way round where the map
// wraps.
bool in_rebase_range(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	int32_t dx = magnitude(minus(x, u.x())), dy = magnitude(minus(y, u.y()));
	if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = minus(map.width(), dx);
	if ((map.wrap_flags() & Map::wraps_y) && dy > map.height() / 2) dy = minus(map.height(), dy);
	int32_t range = type_of(u.type()).operational_range();
	if (range < 1) range = unlimited_range;
	return plus(dx, dy) / 2 <= static_cast<int32_t>(u32(range) * u32(rebase_reach));
}

// In range by the map's distances, then an airfield of its owner's or a
// tile the search finds.
bool check_rebase_target(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const int32_t dx = map::distance_x(map, x, u.x());
	const int32_t dy = map::distance_y(map, y, u.y());
	int32_t range = type_of(u.type()).operational_range();
	if (range < 1) range = unlimited_range;
	if (plus(dy, dx) / 2 > static_cast<int32_t>(u32(range) * u32(rebase_reach))) return false;
	if (owns_building_at(u, x, y)) return true;
	return search(rebase_search, x, y, u, 0, 1);
}

// A telepad on (x, y) for the unit: a city's that it may use, else a unit's
// of its owner (can_carry_by_telepad), the first or, with `ask` for the
// player at the screen, the one picked of several, whose choices name each
// with its hit points less one. The result in `out` (none for a city's); the
// walk's next slot is in y's argument slot (the original keeps it in x's),
// which the `ret` pops, the number's text a local 0x50 below the
// entry esp.
bool find_telepad(Unit u, int32_t x, int32_t y, bool ask, civ3::gaddr<civ3::gaddr<Unit>> out) {
	int32_t y_slot_storage = y;
	civ3::storage_t<int32_t> number_storage{};
	const civ3::Local<int32_t> number = civ3::local_view<int32_t>(number_storage);
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(y_slot_storage);
	civ3::deref(out) = nullptr;
	const Map map = the_map();
	if (!map::in_bounds(map, x, y)) return false;
	const int32_t owner = u.owner();
	const auto at_screen = [&] { return civ3::the_main_screen().screen_player() == owner; };
	if (ask && at_screen())
		civ3::ui::popup_set_text_key(civ3::telepad_popup().popup(), civ3::script_path().ptr(), ::source_literals::str_select_telepad.ptr(), static_cast<int32_t>(M32), nullptr, 0x40);
	if (const City city = city_at(x, y);
	    city && cities::can_teleport(city, u))
		return true;
	if (!map::in_bounds(map, x, y)) return false;
	const Stack s{next.ptr()};
	const IdList units = the_unit_list();
	int32_t found = 0;
	Unit first = Unit::none();
	for (int32_t id = s.first(map::tile_at(x, y)); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != owner || !can_carry_by_telepad(v, u)) continue;
		++found;
		if (!ask) {
			civ3::deref(out) = v;
			return true;
		}
		if (found == 1) first = v;
		if (!at_screen()) continue;
		civ3::temp_str().bytes()[0] = 0;
		append(v.name().bytes()[0] ? v.name().ptr() : type_of(v.type()).name().ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_open_paren.ptr());

		append(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[civ3::labels::space_available / 4].get()));
		append(::civ3::source_literals::str_space.ptr());
		const int32_t left = hit_points_left(v) - 1 > 0 ? hit_points_left(v) - 1 : 0;
		civ3::crt::write_decimal(number.ptr().as<char>(), left);
		append(number.ptr().as<const char>());
		append(::civ3::source_literals::str_close_paren.ptr());
		civ3::ui::popup_add_choice(civ3::telepad_popup().popup().choices(), civ3::temp_str().ptr(), v.id());
	}
	if (found == 0) return false;
	if (found == 1 || !at_screen()) {
		civ3::deref(out) = first;
		return static_cast<bool>(first);
	}
	const auto choice = civ3::ui::popup_show(civ3::telepad_popup().popup(), 0, 0);
	const Unit picked = find_unit(units, choice);
	civ3::deref(out) = picked;
	return static_cast<bool>(picked);
}

// Whether the teleport's mode may pick (x, y): land the unit's owner has
// explored, with a telepad of its owner's to carry it there (find_telepad,
// unasked, whose result goes into y's argument slot).
bool check_teleport_target(Unit u, int32_t x, int32_t y) {
	civ3::storage_t<civ3::gaddr<Unit>> result_storage{};
	if (is_water(tile_there(x, y))) return false;
	const int32_t owner = u.owner();
	const uint32_t bit = 1u << (u32(civ3::player(owner).id()) & 31);
	if (!(tile_there(x, y).explored() & bit)) return false;
	return find_telepad(u, x, y, false, civ3::local_view<civ3::gaddr<Unit>>(result_storage).ptr());
}

// The telepad its AI likes best (its vtable's unknown_2c) of its owner's
// units and cities, in `out_x` and `out_y` (-1 for none), and whether it can
// teleport there; the telepad's result is in out_y's argument slot.
bool find_teleport_target(Unit u, gaddr<int32_t> out_x, gaddr<int32_t> out_y) {
	civ3::storage_t<civ3::gaddr<Unit>> telepad_storage{};
	civ3::deref(out_x) = M32;
	int32_t best = 0;
	civ3::deref(out_y) = M32;
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != u.owner() || !can_carry_by_telepad(v, u)) continue;
		const auto score = u.ai_site_value(v.x(), v.y(), City::none());
		if (score <= best) continue;
		best = score;
		civ3::deref(out_x) = u32(v.x());
		civ3::deref(out_y) = u32(v.y());
	}
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || int32_t{city.owner()} != u.owner() ||
		    !cities::can_teleport(city, u))
			continue;
		const int32_t cx = city.x(), cy = city.y();
		const auto score = static_cast<int32_t>(u.ai_site_value(cx, cy, city));
		if (score <= best) continue;
		best = score;
		civ3::deref(out_x) = u32(cx);
		civ3::deref(out_y) = u32(cy);
	}
	const auto x = static_cast<int32_t>(civ3::deref(out_x).get()), y = static_cast<int32_t>(civ3::deref(out_y).get());
	const Map map = the_map();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return false;
	return find_telepad(u, x, y, false, civ3::local_view<civ3::gaddr<Unit>>(telepad_storage).ptr());
}

// The original asks the target's tile before the unit's; a land unit may
// attack a land tile from the sea only as an amphibious unit with an attack
// that has not attacked (or has blitz). Then the target's type, or the type
// it is a strategy of, among the unit's type's stealth targets.
bool can_stealth_attack(Unit u, Unit target) {
	if (!target) return false;
	const UnitType t = type_of(u.type());
	if (t.unit_class() == UnitType::land) {
		const Tile there = tile_there(target.x(), target.y());
		const Tile here = tile_there(u.x(), u.y());
		if (is_water(there)) return false;
		if (is_water(here) && !is_water(there)) {
			if (!has(u, UnitType::amphibious) || attack_strength(u) <= 0) return false;
			if ((u.status() & has_attacked) && !has(u, UnitType::blitz)) return false;
		}
	}
	const int32_t base = type_of(target.type()).base_type();
	if (base != -1 && biq::int_list::contains(type_of(u.type()).stealth_targets(), base)) return true;
	return biq::int_list::contains(type_of(u.type()).stealth_targets(), target.type());
}

// The candidates are in a vector kept for them (stealth_target_candidates),
// grown to ten more than it holds when it is full. The original's resize
// also shrinks a vector at least that long (0x005b6a83), which it never
// meets: it resizes only a full vector, whatever an earlier call left.
// The walk's next slot is x's argument slot, as the original's, and the
// growth's fill a local 4 below the entry esp.
bool choose_stealth_target(Unit u, int32_t player, int32_t x, int32_t y, bool ask, civ3::gaddr<civ3::gaddr<Unit>> out) {
	int32_t x_slot_storage = x;
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(x_slot_storage);
	civ3::storage_t<int32_t> fill_storage{};
	civ3::Local<int32_t> fill = civ3::local_view<int32_t>(fill_storage);
	if (out) civ3::deref(out) = nullptr;
	if (!(type_of(u.type()).actions()[UnitType::special_actions] & stealth_attack)) return false;
	if (const City city = city_at(x, y); city && cities::stops_stealth_attack(city))
		return false;
	const bool popup = !static_cast<uint8_t>(civ3::net::is_multiplayer()) && ask &&
	                   civ3::the_main_screen().screen_player() == u.owner();
	if (popup)
		civ3::ui::popup_form_set_text(civ3::stealth_target_popup().popup(), civ3::script_path().ptr(), ::source_literals::str_select_assassin.ptr(), static_cast<int32_t>(M32), nullptr, 0, nullptr);
	if (!map::in_bounds(the_map(), x, y)) return false;
	const IdList units = the_unit_list();
	const biq::IntVector candidates = civ3::stealth_target_candidates();
	const auto size = [&]() -> uint32_t {
		const civ3::gaddr<int32_t> first = candidates.first().get();
		return first ? static_cast<uint32_t>(candidates.last().get().elements_since(first)) : 0;
	};
	const Stack s{next.ptr()};
	int32_t count = 0;
	for (int32_t id = s.first(tile_there(x, y)); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != player || !can_stealth_attack(u, v)) continue;
		++count;
		if (!ask) {
			if (count > 1) return true;
			continue;
		}
		if (popup) {
			civ3::temp_str().bytes()[0] = 0;
			append(v.name().bytes()[0] ? v.name().ptr() : type_of(v.type()).name().ptr());
			civ3::ui::popup_add_choice(civ3::stealth_target_popup().popup().choices(), civ3::temp_str().ptr(), v.id());
		}
		if (u32(count) > size()) {
			fill = 0;
			civ3::int_vector::insert(candidates, candidates.last().get(), u32(count) + candidates_room - size(), fill.ptr());
		}
		candidates.first()[u32(count - 1)] = v.id();
	}
	if (count <= 1 || !out) return false;
	if (popup) {
		const auto choice = civ3::ui::popup_show(civ3::stealth_target_popup().popup(), 0, 0);
		const Unit picked = find_unit(units, choice);
		civ3::deref(out) = picked;
		return static_cast<bool>(picked);
	}
	// Its AI's choice: the one it values most, a king at once.
	int32_t best = -1;
	for (int32_t i = 0; i < count; ++i) {
		const Unit v = find_unit(units, candidates.first()[u32(i)]);
		const auto value = static_cast<int32_t>(u.ai_target_value(v));
		if (value <= best && !type_or_army_has(v, UnitType::king)) continue;
		best = value;
		civ3::deref(out) = v;
		if (type_or_army_has(v, UnitType::king)) break;
	}
	return static_cast<bool>(civ3::deref(out));
}

// A telepad of a type with the telepad action (or bit 28 of the word) for a
// traveller with the teleport action whose type lists the telepad's, with
// more than a hit point left, within its type's range by the distances in
// x and y.
bool can_carry_by_telepad(Unit telepad, Unit traveller) {
	const UnitType t = type_of(telepad.type());
	if (!(t.actions()[UnitType::special_actions] & 0x10004000u)) return false;
	const UnitType tt = type_of(traveller.type());
	if (!(tt.actions()[UnitType::special_actions] & 0x10008000u)) return false;
	if (!biq::int_list::contains(tt.unit_telepads(), telepad.type())) return false;
	if (hit_points_left(telepad) - 1 <= 0) return false;
	if (hit_points_left(telepad) - 1 == 0) return false;
	const int32_t d = plus(magnitude(minus(telepad.y(), traveller.y())), magnitude(minus(telepad.x(), traveller.x())));
	return d <= t.telepad_range();
}

bool can_build_railroad_at(Unit u, int32_t x, int32_t y) {
	return job_tech(u.owner(), railroad) && job_resources(u.owner(), railroad, x, y);
}

// Its teleport (the vtable's), onto the map only, and by a telepad within
// the telepad's type's range by the distances in x and y.
void teleport_by(Unit u, Unit telepad, int32_t x, int32_t y) {
	const Map map = the_map();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	if (telepad) {
		const int32_t d = plus(magnitude(minus(u.y(), telepad.y())), magnitude(minus(u.x(), telepad.x())));
		if (d > type_of(telepad.type()).telepad_range()) return;
	}
	u.teleport(x, y, telepad);
}

} // namespace civ3::units

