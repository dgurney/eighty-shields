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
#include "civ3/guest/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(tile_first_unit_at);
CIV3_HAND_WRITTEN(unit_carried_count);
CIV3_HAND_WRITTEN(city_count_improvements_with_flag);
CIV3_HAND_WRITTEN(city_get_order);
CIV3_HAND_WRITTEN(city_upgrade_type);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(player_in_science_age);
CIV3_HAND_WRITTEN(player_can_do_worker_job);
CIV3_HAND_WRITTEN(player_has_resources_for_job);
CIV3_HAND_WRITTEN(map_colony_blocked);
CIV3_HAND_WRITTEN(map_near_fresh_water);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(path_finder_find);
CIV3_HAND_WRITTEN(popup_set_text_key);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(replay_add);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);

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
using rc::Cpu;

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

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t magnitude(int32_t v) { return v < 0 ? minus(0, v) : v; }

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(type)];
}
Building building_of(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
WorkerJob job_of(const Cpu& c, Job j) { return civ3::Ptr<WorkerJob>(c.mem, civ3::globals::scenario_worker_jobs)[j]; }
Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }

// A player's field as the original reads it, from the first player's.
template <class T> civ3::Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool overlay(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, slot, {0})) != 0;
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water_slot)) != 0;
}

bool has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}
bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	const int32_t of_army = civ3::direct_at<civ3::units::army_type>(c, depth, u);
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != no_type && type_has(c, depth, of_army, ability);
}

int32_t clamped(int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; }
int32_t hit_points_left(Cpu& c, uint32_t depth, const Unit& u) {
	return clamped(minus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), u.damage()), most_points);
}

City city_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) { return civ3::direct_at<civ3::map::city_at>(c, depth, x, y); }
int32_t improvements_with_flag(Cpu& c, uint32_t depth, const City& city, uint32_t flag) {
	return static_cast<int32_t>(civ3::method_at(c, depth, civ3_city_count_improvements_with_flag, city.addr, {flag}));
}

// The airbase of a tile with an airfield, by the tile's building id, as the
// original looks it up in the airbases' list; 0 for none.
uint32_t airbase_at(Cpu& c, uint32_t depth, const Tile& t) {
	const auto id = static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_building_slot));
	return IdList(c, civ3::globals::airbase_list).object(id);
}

// Whether the player has the tech of a worker job, and the resources it
// needs at (x, y); and whether the player can do the job at (x, y), of the
// tile search's flag `flag`.
bool job_tech(Cpu& c, uint32_t depth, int32_t player, Job j) {
	return civ3::direct_at<civ3::players::has_tech>(c, depth, player_of(c, player), job_of(c, j).required_tech());
}
bool job_resources(Cpu& c, uint32_t depth, int32_t player, Job j, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_has_resources_for_job, player_of(c, player).addr,
	                                            {j, u32(x), u32(y)})) != 0;
}
bool can_do_job(Cpu& c, uint32_t depth, const Unit& u, Job j) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_can_do_worker_job,
	                                            player_of(c, u.owner()).addr,
	                                            {j, u32(u.x()), u32(u.y()), 0})) != 0;
}

// The city nearest a unit on its landmass, of its owner (find_nearest_city).
uint32_t nearest_city(Cpu& c, uint32_t depth, const Unit& u) {
	const auto landmass = static_cast<int16_t>(
		civ3::virtual_at(c, depth, tile_there(c, depth, u.x(), u.y()).addr, Tile::get_landmass_slot));
	return civ3::call_at(c, depth, civ3_find_nearest_city,
	                     {u32(u.x()), u32(u.y()), u32(u.owner()), u32(int32_t{landmass}), M32, M32, 0});
}

// The text of a choice of the telepad's popup, as select_transport writes a
// transport's: strcat's onto temp_str.
void append(Cpu& c, uint32_t s) {
	uint32_t end = civ3::globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}

// The tile search for a target (path_finder_find): whether it finds one.
bool search(Cpu& c, uint32_t kind, int32_t x, int32_t y, const Unit& u, uint32_t a6, uint32_t a7) {
	return static_cast<int32_t>(civ3::call_method(c, civ3_path_finder_find, civ3::globals::path_finder,
	                                              {kind, u32(x), u32(y), u32(u.owner()), u32(u.id()), a6, a7, 0, 0})) >= 0;
}

// Whether the player owns the airbase or other building on (x, y).
bool owns_building_at(Cpu& c, const Unit& u, int32_t x, int32_t y) {
	const Tile t = tile_there(c, 0, x, y);
	if (!overlay(c, 0, t, Tile::has_airfield_slot)) return false;
	return static_cast<int32_t>(civ3::call_virtual(c, t.addr, Tile::building_owner_slot)) == u.owner();
}

} // namespace

namespace civ3::biq::unit_type {

bool has_action(rc::Cpu&, UnitType t, uint32_t action) {
	return (rc::rd32(t.mem, t.addr + offsetof(UnitType::Layout, actions) + 4 * (action >> 28)) & action &
	        UnitType::action_bits) != 0;
}

} // namespace civ3::biq::unit_type

namespace civ3::biq::int_list {

bool contains(rc::Cpu&, IntList l, int32_t v) {
	const int32_t n = l.count();
	const uint32_t first = l.items().first().get();
	for (int32_t i = 0; i < n; ++i)
		if (static_cast<int32_t>(rc::rd32(l.mem, first + 4 * u32(i))) == v) return true;
	return false;
}

} // namespace civ3::biq::int_list

namespace civ3::units {

// The moves left, the action's bit in its type's word (read at the word's
// index unchecked, as the original does) and its place on the map first.
// The walks keep their next slot in the command's argument slot.
bool can_perform_command(rc::Cpu& c, Unit u, uint32_t command) {
	const uint32_t slot = c.esp + 4;
	const int32_t used = u.moves_used();
	if (clamped(minus(direct<max_move_points>(c, u), used), most_points) <= 0) return false;
	const UnitType t = type_of(c, u.type());
	const uint32_t word = command >> 28;
	if ((rc::rd32(c.mem, t.addr + offsetof(UnitType::Layout, actions) + 4 * word) & command & UnitType::action_bits) == 0)
		return false;
	const Map map = the_map(c);
	if (!direct<map::in_bounds>(c, map, u.x(), u.y())) return false;
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const auto again = [&](uint32_t other) { return direct<can_perform_command>(c, u, other); };
	const auto blitzed_out = [&] { return (u.status() & has_attacked) && !has(c, 0, u, UnitType::blitz); };

	switch (word) {
	case UnitType::orders:
		switch (command) {
		case 1: case 2: case 4: case 8: case 0x10: case 0x20: case 0x40: return true;
		default: return false;
		}
	case UnitType::special_actions:
		switch (command) {
		case 0x10000001: return direct<select_transport>(c, u, x, y, false).addr != 0;
		case 0x10000002: {
			// Unload: what it carries, and not at sea or an army's.
			const IdList units = the_unit_list(c);
			int32_t n = 0;
			for (auto id = static_cast<int32_t>(call(c, civ3_tile_first_unit_at, {u32(x), u32(y), slot})); id != -1;
			     id = direct<tile_units::get>(c, the_tile_units(c), static_cast<int32_t>(rc::rd32(c.mem, slot)),
			                                  gaddr<int32_t>(slot))) {
				const Unit v(c, direct<id_list::object>(c, units, id));
				if (v && v.container() == u.id())
					n = plus(n, plus(static_cast<int32_t>(call_method(c, civ3_unit_carried_count, v.addr)), 1));
			}
			if (n < 1) return false;
			if (is_water(c, 0, tile_there(c, 0, x, y))) return false;
			return !has(c, 0, u, UnitType::army);
		}
		case 0x10000004: return direct<can_airlift>(c, u);
		case 0x10000008: {
			// Pillage: of what is built on a tile without a city or colony.
			if (blitzed_out()) return false;
			const Tile here = direct<map::tile_at>(c, x, y);
			if (direct<tile::has_city>(c, here)) return false;
			if (direct<tile::has_colony>(c, here)) return false;
			return (call_virtual(c, here.addr, Tile::get_overlays_slot, {0}) & 0x1000001fu) != 0;
		}
		case 0x10000010:
			// Bombard: from land, or a ship, or a tactical missile.
			if (blitzed_out()) return false;
			if (!is_water(c, 0, direct<map::tile_at>(c, x, y))) return true;
			if (t.unit_class() == UnitType::sea) return true;
			return type_or_army_has(c, 0, u, UnitType::tactical_missile);
		case 0x10000020: return direct<can_airdrop>(c, u);
		case 0x10000040: {
			// Build an army: a great leader of no kind or a military one, in a
			// city, with cities enough for one more army.
			if (!(has(c, 0, u, UnitType::great_leader) && (u.leader_kind() & 3) == 0)) {
				if (!has(c, 0, u, UnitType::great_leader)) return false;
				if (!(u.leader_kind() & Unit::military_leader)) return false;
			}
			if (!direct<tile::has_city>(c, direct<map::tile_at>(c, x, y))) return false;
			const int32_t armies = static_cast<int16_t>(of_player<int16_t>(c, globals::players_army_count, owner).get());
			const auto needed = static_cast<int32_t>(u32(plus(armies, 1)) * u32(Field<int32_t>(c.mem, globals::scenario_cities_per_army).get()));
			return needed <= of_player<int32_t>(c, globals::players_city_count, owner);
		}
		case 0x10000080: return direct<can_hurry_production>(c, u, City{c, 0}, false);
		case 0x10000100: return direct<can_upgrade>(c, u);
		case 0x10000200: return direct<can_rescue_captive>(c, u);
		case 0x10008000: {
			// Teleport: from its tile's telepads, else to the best one's.
			if (u.container() != -1) return false;
			if (!direct<biq::unit_type::has_action>(c, t, command)) return false;
			rc::wr32(c.mem, slot, 0);
			if (direct<find_telepad>(c, u, Field<int32_t>(c.mem, globals::teleport_x), Field<int32_t>(c.mem, globals::teleport_y),
			                         false, gaddr<uint32_t>(slot)))
				return true;
			return direct<find_teleport_target>(c, u, gaddr<int32_t>(globals::teleport_x), gaddr<int32_t>(globals::teleport_y));
		}
		case 0x10100000:
			// Sacrifice: a hurt unit of a player, not of its own race, in a city.
			if (owner == 0) return false;
			if (has(c, 0, u, UnitType::flag_unit)) return false;
			if (hit_points_left(c, 0, u) == 0) return false;
			if (!direct<players::knows_tech_with_flags>(c, player_of(c, owner), sacrifice_tech)) return false;
			if (of_player<int32_t>(c, globals::players_race, owner) == u.race()) return false;
			return city_at(c, 0, x, y).addr != 0;
		case 0x10200000:
			// A scientific leader's age, in a city, outside one.
			if (!city_at(c, 0, x, y)) return false;
			if (!has(c, 0, u, UnitType::great_leader)) return false;
			if (!(u.leader_kind() & Unit::scientific_leader)) return false;
			return static_cast<uint8_t>(call_method(c, civ3_player_in_science_age, player_of(c, owner).addr)) == 0;
		default: return false;
		}
	case UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			return call_method(c, civ3_map_colony_blocked, map.addr, {u32(x), u32(y), u32(owner)}) == 0;
		case 0x20000002:
			return direct<map::city_site_blocked>(c, map, x, y, owner, true) == 0;
		case 0x20000004: return can_do_job(c, 0, u, road);
		case 0x20000008: return can_do_job(c, 0, u, railroad);
		case 0x20000010: return can_do_job(c, 0, u, fortress);
		case 0x20000020: return can_do_job(c, 0, u, mine);
		case 0x20000040:
			if (!job_tech(c, 0, owner, irrigation)) return false;
			return can_do_job(c, 0, u, irrigation);
		case 0x20000080: return can_do_job(c, 0, u, clear_forest);
		case 0x20000100: return can_do_job(c, 0, u, clear_jungle);
		case 0x20000200: return can_do_job(c, 0, u, plant_forest);
		case 0x20000400: return can_do_job(c, 0, u, clear_pollution);
		case 0x20000800: return of_player<int32_t>(c, globals::players_city_count, owner) > 0;
		case 0x20001000: {
			// Join a city that can grow without an improvement; its yields[3]
			// not below 0 [what: not known].
			const City city = city_at(c, 0, x, y);
			if (!city) return false;
			if (direct<cities::requires_improvement_to_grow>(c, city) != -1) return false;
			return city.yields()[3] >= 0;
		}
		case 0x20002000: return can_do_job(c, 0, u, airfield);
		case 0x20004000: return can_do_job(c, 0, u, radar_tower);
		case 0x20008000: return can_do_job(c, 0, u, outpost);
		case 0x20010000: return can_do_job(c, 0, u, barricade);
		default: return false;
		}
	case UnitType::air_missions:
		switch (command) {
		case 0x30000001: return !(u.status() & has_attacked) || has(c, 0, u, UnitType::blitz);
		case 0x30000002: case 0x30000004: case 0x30000008: return true;
		case 0x30000010:
			if (blitzed_out()) return false;
			return direct<players::knows_tech_with_flags>(c, player_of(c, owner), precision_strike_tech);
		default: return false;
		}
	case UnitType::actions_mix:
		switch (command) {
		case 0x40000001: return again(0x40);
		case 0x40000002:
			if (type_or_army_has(c, 0, u, UnitType::nuclear)) return false;
			if (type_or_army_has(c, 0, u, UnitType::cruise_missile)) return false;
			return again(0x10000010);
		case 0x40000004:
			if (job_tech(c, 0, owner, road) && job_resources(c, 0, owner, road, x, y)) return true;
			return direct<can_build_railroad_at>(c, u, x, y);
		case 0x40000008: return job_tech(c, 0, owner, road) && job_resources(c, 0, owner, road, x, y);
		case 0x40000010: return job_tech(c, 0, owner, railroad) && job_resources(c, 0, owner, railroad, x, y);
		case 0x40000020:
			if (of_player<int32_t>(c, globals::players_city_count, owner) <= 0) return false;
			if (job_tech(c, 0, owner, road) && job_resources(c, 0, owner, road, x, y)) return true;
			return job_tech(c, 0, owner, railroad) && job_resources(c, 0, owner, railroad, x, y);
		case 0x40000040: {
			// Irrigate the nearest city's tiles: one that can grow without an
			// improvement, with fresh water near it or its owner's tech.
			const City city(c, nearest_city(c, 0, u));
			if (!city) return false;
			if (direct<cities::requires_improvement_to_grow>(c, city) != -1) return false;
			if (!direct<players::knows_tech_with_flags>(c, player_of(c, owner), irrigates_anywhere) &&
			    static_cast<uint8_t>(call_method(c, civ3_map_near_fresh_water, map.addr,
			                                     {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 1})) == 0)
				return false;
			return job_tech(c, 0, owner, irrigation);
		}
		case 0x40000080:
			if (!again(0x20000800)) return false;
			return job_tech(c, 0, owner, clear_forest);
		case 0x40000100:
			if (!again(0x20000800)) return false;
			return job_tech(c, 0, owner, clear_jungle);
		case 0x40000200:
			if (!again(0x20000800)) return false;
			return job_tech(c, 0, owner, clear_pollution);
		case 0x40000400:
		case 0x40004000:
			if (!again(0x20000800)) return false;
			return nearest_city(c, 0, u) != 0;
		case 0x40000800: return again(0x20000800);
		case 0x40001000:
		case 0x40002000:
			if (type_or_army_has(c, 0, u, UnitType::nuclear)) return false;
			if (type_or_army_has(c, 0, u, UnitType::cruise_missile)) return false;
			return again(command == 0x40001000 ? 0x30000001 : 0x30000010);
		case 0x40008000:
			if (of_player<int32_t>(c, globals::players_city_count, owner) <= 0) return false;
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
bool can_upgrade(rc::Cpu& c, Unit u) {
	if (const Unit container = find_unit(the_unit_list(c), u.container()); container && direct<has_ability>(c, container, UnitType::army))
		return false;
	const City city = city_at(c, 0, u.x(), u.y());
	if (!city) return false;
	if (static_cast<int32_t>(call_method(c, civ3_city_upgrade_type, city.addr, {u32(u.type())})) == -1) return false;
	const int32_t owner = u.owner();
	const int32_t gold = plus(of_player<int32_t>(c, globals::players_gold_rest, owner),
	                          of_player<int32_t>(c, globals::players_gold_key, owner));
	if (direct<upgrade_cost>(c, u) > gold) return false;
	const City again = city_at(c, 0, u.x(), u.y());
	if (!again) return false;
	switch (type_of(c, u.type()).unit_class()) {
	case UnitType::land: return improvements_with_flag(c, 0, again, barracks) > 0;
	case UnitType::sea: return improvements_with_flag(c, 0, again, harbour) > 0;
	case UnitType::air: return improvements_with_flag(c, 0, again, airport) > 0;
	default: return false;
	}
}

// The difference of the two types' costs times RULE's upgrade cost, halved
// by a wonder, and for a player no person plays divided by the difficulty
// above the third; none below 0.
int32_t upgrade_cost(rc::Cpu& c, Unit u) {
	const City city = city_at(c, 0, u.x(), u.y());
	if (!city) return 0;
	const auto to = static_cast<int32_t>(call_method(c, civ3_city_upgrade_type, city.addr, {u32(u.type())}));
	if (to == -1) return 0;
	const Player p = player_of(c, u.owner());
	const auto from_cost = static_cast<int32_t>(call_method(c, civ3_player_unit_cost, p.addr, {u32(u.type()), 0}));
	const auto to_cost = static_cast<int32_t>(call_method(c, civ3_player_unit_cost, p.addr, {u32(to), 0}));
	int32_t cost = static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::scenario_upgrade_cost)) * u32(minus(to_cost, from_cost)));
	if (direct<players::count_wonders_with_flag>(c, player_of(c, u.owner()), halves_upgrades, City{c, 0}) > 0)
		cost /= 2;
	const Game game = the_game(c);
	const uint32_t bit = 1u << (u32(of_player<int32_t>(c, globals::players_id, u.owner())) & 31);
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
bool can_rescue_captive(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	if (u.captive_race() != -1) return false;
	const int32_t x = u.x(), y = u.y();
	if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return false;
	const Stack s{c, c.esp - depth};
	const IdList units = the_unit_list(c);
	const auto race = [&](int32_t p) { return int32_t{of_player<int32_t>(c, globals::players_race, p)}; };
	const biq::GameSetup setup(c, globals::game_setup);
	const auto alliance = [&](int32_t r) { return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, r); };
	for (int32_t id = s.first(direct_at<map::tile_at>(c, depth, x, y), depth); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || !has(c, depth, v, UnitType::flag_unit)) continue;
		if (Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag)) return true;
		if (the_game(c).flags() & civs_allied) {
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
void rescue_captive(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x14;
	const IdList units = the_unit_list(c);
	const auto race = [&](int32_t p) { return int32_t{of_player<int32_t>(c, globals::players_race, p)}; };
	const biq::GameSetup setup(c, globals::game_setup);
	const auto alliance = [&](int32_t r) { return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, r); };
	const auto any_flag = [&] { return Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag) != 0; };
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit v = find_unit(units, id);
		if (!v || v.x() != u.x() || v.y() != u.y() || !has(c, depth, v, UnitType::flag_unit)) continue;
		bool frees;
		if (rc::rd8(c.mem, globals::game_setup_capture_any_flag) == 1) {
			frees = true;
		} else if (the_game(c).flags() & civs_allied) {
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
		method_at(c, depth, civ3_replay_add, globals::replay, {replay_rescue, u32(u.owner()), u32(u.x()), u32(u.y()), 0, 0});
		u.captive_race() = static_cast<int8_t>(v.race());
		u.captive_type() = static_cast<int16_t>(v.type());
		if (race(v.owner()) == race(Field<int32_t>(c.mem, globals::screen_player)) && !(the_game(c).flags() & civs_allied) &&
		    !any_flag()) {
			const uint32_t form = call_at(c, depth, civ3_get_popup_form);
			call_at(c, depth, civ3_text_param_string,
			        {0, method_at(c, depth, civ3_player_leader_name, player_of(c, u.owner()).addr), M32, M32});
			const uint32_t flag = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? network_popup : 0;
			virtual_at(c, depth, form, Popup::text_slot, {globals::script_path, globals::str_they_took_flag, M32, 0, flag, 0});
			method_at(c, depth, civ3_popup_show, form, {0, 0});
		}
		method_at(c, depth, civ3_unit_despawn, v.addr, {0, 0, 0, 0, 0, 0, 0});
		return;
	}
}

// The great leader's hurry of an improvement (the city's order, read into
// locals 4 and 8 below the entry esp): a leader of no kind hurries a wonder
// or a spaceship part, a military one anything but a great wonder, a
// scientific one anything; a strict hurry not an ordinary improvement
// cheaper than the leader's least.
bool can_hurry_production(rc::Cpu& c, Unit u, City city, bool strict) {
	constexpr uint32_t depth = 8;
	if (!city) city = city_at(c, depth, u.x(), u.y());
	if (!city) return false;
	const uint32_t type = c.esp - 4, id = c.esp - 8;
	method_at(c, depth, civ3_city_get_order, city.addr, {type, id});
	if (static_cast<int32_t>(rc::rd32(c.mem, type)) != City::improvement) return false;
	const auto building = static_cast<int32_t>(rc::rd32(c.mem, id));
	const Building b = building_of(c, building);
	const auto wonderish = [&] { return (b.characteristics() & (wonder | small_wonder)) != 0; };
	const auto cost = [&] {
		return static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, player_of(c, u.owner()).addr,
		                                      {u32(building), 0}));
	};
	if (has(c, depth, u, UnitType::great_leader) && (u.leader_kind() & 3) == 0)
		return wonderish() || b.spaceship_part() != -1;
	if (has(c, depth, u, UnitType::great_leader) && (u.leader_kind() & Unit::military_leader)) {
		if (!(b.characteristics() & small_wonder) && wonderish()) return false;
		return !(strict && !wonderish() && cost() < military_hurry_least);
	}
	if (!type_or_army_has(c, depth, u, UnitType::great_leader)) return false;
	if (!(u.leader_kind() & Unit::scientific_leader)) return false;
	return !(strict && !wonderish() && cost() < scientific_hurry_least);
}

// From a city with an airport that has not airlifted this turn, or an
// airfield whose airbase has not.
bool can_airlift(rc::Cpu& c, Unit u) {
	const City city = city_at(c, 0, u.x(), u.y());
	if (city && improvements_with_flag(c, 0, city, airport) > 0 && !(city.status() & airlifted)) return true;
	const Tile t = tile_there(c, 0, u.x(), u.y());
	if (!overlay(c, 0, t, Tile::has_airfield_slot)) return false;
	const uint32_t airbase = airbase_at(c, 0, t);
	return airbase && civ3::MapBuilding(c.mem, airbase).airlifted() == 0;
}

// An aircraft that carries something, or a unit that has not moved, in a
// city with an airport or on an airfield. The walk's next slot is a local 4
// below the entry esp.
bool can_airdrop(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	if (type_of(c, u.type()).unit_class() == UnitType::air) {
		const uint32_t next = c.esp - depth;
		const IdList units = the_unit_list(c);
		int32_t n = 0;
		for (auto id = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(u.x()), u32(u.y()), next}));
		     id != -1; id = direct_at<tile_units::get>(c, depth, the_tile_units(c), static_cast<int32_t>(rc::rd32(c.mem, next)),
		                                              gaddr<int32_t>(next))) {
			const Unit v(c, direct_at<id_list::object>(c, depth, units, id));
			if (v && v.container() == u.id())
				n = plus(n, plus(static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, v.addr)), 1));
		}
		return n > 0;
	}
	const City city = city_at(c, depth, u.x(), u.y());
	if (city && u.moves_used() == 0 && improvements_with_flag(c, depth, city, airport) > 0) return true;
	const Tile t = tile_there(c, depth, u.x(), u.y());
	if (!overlay(c, depth, t, Tile::has_airfield_slot)) return false;
	return airbase_at(c, depth, t) && u.moves_used() == 0;
}

// Not water its owner has explored, nor a tile the search finds a holder of.
bool check_airdrop_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	const Tile t = tile_there(c, 0, x, y);
	if (is_water(c, 0, t)) {
		const uint32_t bit = 1u << (u32(of_player<int32_t>(c, globals::players_id, u.owner())) & 31);
		if (tile_there(c, 0, x, y).explored() & bit) return false;
	}
	return !search(c, airdrop_search, x, y, u, 0, any_player);
}

// An airfield of its owner's, or a tile the search finds: a city with an
// airport (the search's building flags).
bool check_airlift_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (owns_building_at(c, u, x, y)) return true;
	Field<uint32_t>(c.mem, globals::path_finder_building_flags) = airport;
	return search(c, airlift_search, x, y, u, 0, 1);
}

// The search's argument is the same whether the unit has ability 3 or not.
bool check_precision_strike_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	return search(c, precision_search, x, y, u, 0, any_player);
}

// Within six times its type's operational range (500 for none), by the sum
// of the distances in x and y halved, the short way round where the map
// wraps.
bool in_rebase_range(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	const Map map = the_map(c);
	int32_t dx = magnitude(minus(x, u.x())), dy = magnitude(minus(y, u.y()));
	if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = minus(map.width(), dx);
	if ((map.wrap_flags() & Map::wraps_y) && dy > map.height() / 2) dy = minus(map.height(), dy);
	int32_t range = type_of(c, u.type()).operational_range();
	if (range < 1) range = unlimited_range;
	return plus(dx, dy) / 2 <= static_cast<int32_t>(u32(range) * u32(rebase_reach));
}

// In range by the map's distances, then an airfield of its owner's or a
// tile the search finds.
bool check_rebase_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const int32_t dx = direct<map::distance_x>(c, map, x, u.x());
	const int32_t dy = direct<map::distance_y>(c, map, y, u.y());
	int32_t range = type_of(c, u.type()).operational_range();
	if (range < 1) range = unlimited_range;
	if (plus(dy, dx) / 2 > static_cast<int32_t>(u32(range) * u32(rebase_reach))) return false;
	if (owns_building_at(c, u, x, y)) return true;
	return search(c, rebase_search, x, y, u, 0, 1);
}

// A telepad on (x, y) for the unit: a city's that it may use, else a unit's
// of its owner (can_carry_by_telepad), the first or, with `ask` for the
// player at the screen, the one picked of several, whose choices name each
// with its hit points less one. The result in `out` (none for a city's); the
// walk's next slot is in y's argument slot (the original keeps it in x's),
// which the `ret` pops, the number's text a local 0x50 below the
// entry esp.
bool find_telepad(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool ask, gaddr<uint32_t> out) {
	constexpr uint32_t depth = 0x58;
	const uint32_t number = c.esp - 0x50, next = c.esp + 8;
	rc::wr32(c.mem, out.addr, 0);
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return false;
	const int32_t owner = u.owner();
	const auto at_screen = [&] { return Field<int32_t>(c.mem, globals::screen_player) == owner; };
	if (ask && at_screen())
		method_at(c, depth, civ3_popup_set_text_key, globals::telepad_popup,
		          {globals::script_path, globals::str_select_telepad, M32, 0, 0x40});
	if (const City city = city_at(c, depth, x, y);
	    city && direct_at<cities::can_teleport>(c, depth, city, u))
		return true;
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return false;
	const Stack s{c, next};
	const IdList units = the_unit_list(c);
	int32_t found = 0;
	uint32_t first = 0;
	for (int32_t id = s.first(direct_at<map::tile_at>(c, depth, x, y), depth); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != owner || !direct_at<can_carry_by_telepad>(c, depth, v, u)) continue;
		++found;
		if (!ask) {
			rc::wr32(c.mem, out.addr, v.addr);
			return true;
		}
		if (found == 1) first = v.addr;
		if (!at_screen()) continue;
		rc::wr8(c.mem, globals::temp_str, 0);
		append(c, rc::rd8(c.mem, v.addr + offsetof(Unit::Layout, name))
		              ? v.addr + static_cast<uint32_t>(offsetof(Unit::Layout, name))
		              : type_of(c, v.type()).addr + static_cast<uint32_t>(offsetof(UnitType::Layout, name)));
		append(c, globals::str_space);
		append(c, globals::str_open_paren);
		const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
		append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                    {rc::rd32(c.mem, labels + civ3::labels::space_available)}));
		append(c, globals::str_space);
		const int32_t left = hit_points_left(c, depth, v) - 1 > 0 ? hit_points_left(c, depth, v) - 1 : 0;
		civ3::crt::write_decimal(c, number, left);
		append(c, number);
		append(c, globals::str_close_paren);
		method_at(c, depth, civ3_popup_add_choice, globals::telepad_popup_choices, {globals::temp_str, u32(v.id())});
	}
	if (found == 0) return false;
	if (found == 1 || !at_screen()) {
		rc::wr32(c.mem, out.addr, first);
		return first != 0;
	}
	const auto choice = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, globals::telepad_popup, {0, 0}));
	const Unit picked = find_unit(units, choice);
	rc::wr32(c.mem, out.addr, picked.addr);
	return picked.addr != 0;
}

// Whether the teleport's mode may pick (x, y): land the unit's owner has
// explored, with a telepad of its owner's to carry it there (find_telepad,
// unasked, whose result goes into y's argument slot).
bool check_teleport_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	if (is_water(c, depth, tile_there(c, depth, x, y))) return false;
	const int32_t owner = u.owner();
	const uint32_t bit = 1u << (u32(of_player<int32_t>(c, globals::players_id, owner)) & 31);
	if (!(tile_there(c, depth + 4, x, y).explored() & bit)) return false;
	return direct_at<find_telepad>(c, depth, u, x, y, false, gaddr<uint32_t>(c.esp + 8));
}

// The telepad its AI likes best (its vtable's unknown_2c) of its owner's
// units and cities, in `out_x` and `out_y` (-1 for none), and whether it can
// teleport there; the telepad's result is in out_y's argument slot.
bool find_teleport_target(rc::Cpu& c, Unit u, gaddr<int32_t> out_x, gaddr<int32_t> out_y) {
	const uint32_t slot = c.esp + 8;
	rc::wr32(c.mem, out_x.addr, M32);
	int32_t best = 0;
	rc::wr32(c.mem, out_y.addr, M32);
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != u.owner() || !direct<can_carry_by_telepad>(c, v, u)) continue;
		const auto score = static_cast<int32_t>(call_virtual(c, u.addr, Unit::ai_site_value_slot, {u32(v.x()), u32(v.y()), 0}));
		if (score <= best) continue;
		best = score;
		rc::wr32(c.mem, out_x.addr, u32(v.x()));
		rc::wr32(c.mem, out_y.addr, u32(v.y()));
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || int32_t{city.owner()} != u.owner() ||
		    !direct<cities::can_teleport>(c, city, u))
			continue;
		const int32_t cx = city.x(), cy = city.y();
		const auto score = static_cast<int32_t>(call_virtual(c, u.addr, Unit::ai_site_value_slot, {u32(cx), u32(cy), city.addr}));
		if (score <= best) continue;
		best = score;
		rc::wr32(c.mem, out_x.addr, u32(cx));
		rc::wr32(c.mem, out_y.addr, u32(cy));
	}
	const auto x = static_cast<int32_t>(rc::rd32(c.mem, out_x.addr)), y = static_cast<int32_t>(rc::rd32(c.mem, out_y.addr));
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return false;
	rc::wr32(c.mem, slot, 0);
	return direct<find_telepad>(c, u, x, y, false, gaddr<uint32_t>(slot));
}

// The original asks the target's tile before the unit's; a land unit may
// attack a land tile from the sea only as an amphibious unit with an attack
// that has not attacked (or has blitz). Then the target's type, or the type
// it is a strategy of, among the unit's type's stealth targets.
bool can_stealth_attack(rc::Cpu& c, Unit u, Unit target) {
	if (!target) return false;
	const UnitType t = type_of(c, u.type());
	if (t.unit_class() == UnitType::land) {
		const Tile there = tile_there(c, 0, target.x(), target.y());
		const Tile here = tile_there(c, 0, u.x(), u.y());
		if (is_water(c, 0, there)) return false;
		if (is_water(c, 0, here) && !is_water(c, 0, there)) {
			if (!has(c, 0, u, UnitType::amphibious) || direct<attack_strength>(c, u) <= 0) return false;
			if ((u.status() & has_attacked) && !has(c, 0, u, UnitType::blitz)) return false;
		}
	}
	const int32_t base = type_of(c, target.type()).base_type();
	if (base != -1 && direct<biq::int_list::contains>(c, type_of(c, u.type()).stealth_targets(), base)) return true;
	return direct<biq::int_list::contains>(c, type_of(c, u.type()).stealth_targets(), target.type());
}

// The candidates are in a vector kept for them (stealth_target_candidates),
// grown to ten more than it holds when it is full. The original's resize
// also shrinks a vector at least that long (0x005b6a83), which it never
// meets: it resizes only a full vector, whatever an earlier call left.
// The walk's next slot is x's argument slot, as the original's, and the
// growth's fill a local 4 below the entry esp.
bool choose_stealth_target(rc::Cpu& c, Unit u, int32_t player, int32_t x, int32_t y, bool ask, gaddr<uint32_t> out) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t next = c.esp + 8, fill = c.esp - 4;
	if (out.addr) rc::wr32(c.mem, out.addr, 0);
	if (!(type_of(c, u.type()).actions()[UnitType::special_actions] & stealth_attack)) return false;
	if (const City city = city_at(c, depth, x, y); city && direct_at<cities::stops_stealth_attack>(c, depth, city))
		return false;
	const bool popup = !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && ask &&
	                   Field<int32_t>(c.mem, globals::screen_player) == u.owner();
	if (popup)
		method_at(c, depth, civ3_popup_form_set_text, globals::stealth_target_popup,
		          {globals::script_path, globals::str_select_assassin, M32, 0, 0, 0});
	if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return false;
	const IdList units = the_unit_list(c);
	const biq::IntVector candidates(c, globals::stealth_target_candidates);
	const auto first = [&] { return static_cast<uint32_t>(candidates.first().get()); };
	const auto size = [&] {
		return first() ? static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(candidates.last().get()) - first()) >> 2) : 0;
	};
	const Stack s{c, next};
	int32_t count = 0;
	for (int32_t id = s.first(tile_there(c, depth, x, y), depth); id != -1; id = s.after()) {
		const Unit v = find_unit(units, id);
		if (!v || v.owner() != player || !direct_at<can_stealth_attack>(c, depth, u, v)) continue;
		++count;
		if (!ask) {
			if (count > 1) return true;
			continue;
		}
		if (popup) {
			rc::wr8(c.mem, globals::temp_str, 0);
			append(c, rc::rd8(c.mem, v.addr + offsetof(Unit::Layout, name))
			              ? v.addr + static_cast<uint32_t>(offsetof(Unit::Layout, name))
			              : type_of(c, v.type()).addr + static_cast<uint32_t>(offsetof(UnitType::Layout, name)));
			method_at(c, depth, civ3_popup_add_choice, civ3::Popup(c, globals::stealth_target_popup).choices().addr,
			          {globals::temp_str, u32(v.id())});
		}
		if (u32(count) > size()) {
			rc::wr32(c.mem, fill, 0);
			method_at(c, depth, civ3_int_vector_insert, candidates.addr,
			          {static_cast<uint32_t>(candidates.last().get()), u32(count) + candidates_room - size(), fill});
		}
		rc::wr32(c.mem, first() + 4 * u32(count - 1), u32(v.id()));
	}
	if (count <= 1 || !out.addr) return false;
	if (popup) {
		const auto choice = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, globals::stealth_target_popup, {0, 0}));
		const Unit picked = find_unit(units, choice);
		rc::wr32(c.mem, out.addr, picked.addr);
		return picked.addr != 0;
	}
	// Its AI's choice: the one it values most, a king at once.
	int32_t best = -1;
	for (int32_t i = 0; i < count; ++i) {
		const Unit v = find_unit(units, static_cast<int32_t>(rc::rd32(c.mem, first() + 4 * u32(i))));
		const auto value = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::ai_target_value_slot, {v.addr}));
		if (value <= best && !type_or_army_has(c, depth, v, UnitType::king)) continue;
		best = value;
		rc::wr32(c.mem, out.addr, v.addr);
		if (type_or_army_has(c, depth, v, UnitType::king)) break;
	}
	return rc::rd32(c.mem, out.addr) != 0;
}

// A telepad of a type with the telepad action (or bit 28 of the word) for a
// traveller with the teleport action whose type lists the telepad's, with
// more than a hit point left, within its type's range by the distances in
// x and y.
bool can_carry_by_telepad(rc::Cpu& c, Unit telepad, Unit traveller) {
	const UnitType t = type_of(c, telepad.type());
	if (!(t.actions()[UnitType::special_actions] & 0x10004000u)) return false;
	const UnitType tt = type_of(c, traveller.type());
	if (!(tt.actions()[UnitType::special_actions] & 0x10008000u)) return false;
	if (!direct<biq::int_list::contains>(c, tt.unit_telepads(), telepad.type())) return false;
	if (hit_points_left(c, 0, telepad) - 1 <= 0) return false;
	if (hit_points_left(c, 0, telepad) - 1 == 0) return false;
	const int32_t d = plus(magnitude(minus(telepad.y(), traveller.y())), magnitude(minus(telepad.x(), traveller.x())));
	return d <= t.telepad_range();
}

bool can_build_railroad_at(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	return job_tech(c, 0, u.owner(), railroad) && job_resources(c, 0, u.owner(), railroad, x, y);
}

// Its teleport (the vtable's), onto the map only, and by a telepad within
// the telepad's type's range by the distances in x and y.
void teleport_by(rc::Cpu& c, Unit u, Unit telepad, int32_t x, int32_t y) {
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	if (telepad) {
		const int32_t d = plus(magnitude(minus(u.y(), telepad.y())), magnitude(minus(u.x(), telepad.x())));
		if (d > type_of(c, telepad.type()).telepad_range()) return;
	}
	u.call_virtual(c, Unit::teleport_slot, {u32(x), u32(y), telepad.addr});
}

} // namespace civ3::units

CIV3_ADAPTER(unit_type_has_action, civ3::biq::unit_type::has_action);
CIV3_ADAPTER(int_list_contains, civ3::biq::int_list::contains);
CIV3_ADAPTER(unit_can_perform_command, civ3::units::can_perform_command);
CIV3_ADAPTER(unit_can_upgrade, civ3::units::can_upgrade);
CIV3_ADAPTER(unit_upgrade_cost, civ3::units::upgrade_cost);
CIV3_ADAPTER(unit_can_rescue_captive, civ3::units::can_rescue_captive);
CIV3_ADAPTER(unit_rescue_captive, civ3::units::rescue_captive);
CIV3_ADAPTER(unit_choose_stealth_target, civ3::units::choose_stealth_target);
CIV3_ADAPTER(unit_can_hurry_production, civ3::units::can_hurry_production);
CIV3_ADAPTER(unit_can_airlift, civ3::units::can_airlift);
CIV3_ADAPTER(unit_can_airdrop, civ3::units::can_airdrop);
CIV3_ADAPTER(unit_check_airdrop_target, civ3::units::check_airdrop_target);
CIV3_ADAPTER(unit_check_airlift_target, civ3::units::check_airlift_target);
CIV3_ADAPTER(unit_check_precision_strike_target, civ3::units::check_precision_strike_target);
CIV3_ADAPTER(unit_in_rebase_range, civ3::units::in_rebase_range);
CIV3_ADAPTER(unit_check_rebase_target, civ3::units::check_rebase_target);
CIV3_ADAPTER(unit_find_telepad, civ3::units::find_telepad);
CIV3_ADAPTER(unit_check_teleport_target, civ3::units::check_teleport_target);
CIV3_ADAPTER(unit_find_teleport_target, civ3::units::find_teleport_target);
CIV3_ADAPTER(unit_can_build_railroad_at, civ3::units::can_build_railroad_at);
CIV3_ADAPTER(unit_teleport_by, civ3::units::teleport_by);
CIV3_ADAPTER(unit_can_stealth_attack, civ3::units::can_stealth_attack);
CIV3_ADAPTER(unit_can_carry_by_telepad, civ3::units::can_carry_by_telepad);
