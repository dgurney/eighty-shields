// The workers' jobs (civ3/include/civ3/game/unit.h, player.h and tile.h,
// docs/re/units.md, "Workers' jobs", docs/re/map.md, "The terrain's
// change"): a worker's rate and the turns left of its job; a turn of its
// work, which carries the job out once the work of the units on the tile
// reaches the job's cost; the end of the jobs that make an airfield, a radar
// tower or an outpost; whether a player can do a job at a tile and has the
// resources for it; the overlays a job adds, and a tile's change of terrain.
// The code is the same in both releases but for the frames below.
//
// The original reads the players' fields through the players_ globals where
// it indexes them by a player, and through the player's address where it has
// one; the hand-written code does the same, as the tester keeps the two
// apart. The walks' next slot and neighbor_offset's offsets stay where the
// original's frame has them, and the calls are below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(main_screen_unit_on_screen);
CIV3_RECOMPILED(main_screen_map_message);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(city_can_take_outside_shields);
CIV3_RECOMPILED(city_order_cost);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_RECOMPILED(unit_set_worker_animation);
CIV3_RECOMPILED(unit_clear_worker_animation);
CIV3_RECOMPILED(tile_mining_bonus);
CIV3_RECOMPILED(tile_road_bonus);
CIV3_RECOMPILED(map_near_fresh_water);
CIV3_RECOMPILED(trade_net_tile_connected);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(player_find_enemy_near);
CIV3_HAND_WRITTEN(player_has_resources_for_job);
CIV3_HAND_WRITTEN(player_add_airbase);
CIV3_HAND_WRITTEN(player_add_radar_tower);
CIV3_HAND_WRITTEN(player_add_outpost);
CIV3_HAND_WRITTEN(airfield_remove);
CIV3_HAND_WRITTEN(map_remove_radar_tower);
CIV3_HAND_WRITTEN(map_remove_outpost);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::MapJob;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Terrain;
using civ3::biq::WorkerJob;
using civ3::units::Stack;
using rc::Cpu;
using Job = WorkerJob::Job;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The civilizations' trait that speeds their workers by half [guess:
// industrious], by has_trait (vtable slot 0), and the techs' flag that
// doubles the rate [guess: replaceable parts' "doubles work rate"].
constexpr uint32_t fast_workers = 5, double_work = 0x40000;
// The ability whose units the worker's check for enemies near counts apart
// [guess: what it is], and that check's last arguments.
constexpr int32_t enemies_ability = 0x11, enemies_kind = 0x31;
// The terrains (Tile::terrain_type, base_terrain) the jobs treat apart.
constexpr int32_t tundra = 3, forest = 7, coast = 0xb;
// The overlay bits (Tile::overlays): an airfield, a radar tower, an outpost,
// a pine forest, the craters, and the forest harvested once (features); the
// flags' kind of the tile's features, which set_flags and clear_flags take.
constexpr uint32_t airfield_bit = 0x20000000, radar_bit = 0x40000000, outpost_bit = 0x80000000,
                   pine_bit = 0x200000, craters_bit = 0x100, harvested_bit = 0x10000000, redraw_bit = 0x400000;
constexpr uint32_t features = 2;
// The techs' flag of one that lets irrigation reach from anywhere [guess:
// electricity's].
constexpr uint32_t irrigation_anywhere = 2;
// The states (Unit::State) of the jobs' orders: the job plus this.
constexpr int32_t job_states = 2;
// The tiles around a forest a harvest looks for a city in: neighbor_offset's
// 1 to 20.
constexpr int32_t harvest_tiles = 21;
// The city's status bit of shields from outside [guess: what reads it].
constexpr uint32_t outside_shields = 0x10;
// The map's vtable slot that redraws it [guess: what it does], the popup
// form's slot that sets its text, and the text label of a colony's
// warning, 4 lower in GOG's table.
constexpr uint32_t map_redraw_slot = 0x80, popup_text_slot = 0x170;
constexpr uint32_t label_by_colony = civ3::off(0xad0, 0xacc);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
int32_t screen_id(const Cpu& c) { return of_player<int32_t>(c, civ3::globals::players_id, screen_player(c)); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
Terrain terrain_of(const Cpu& c, uint32_t t) { return Ptr<Terrain>(c.mem, civ3::globals::scenario_terrains)[t]; }
WorkerJob job_of(const Cpu& c, int32_t j) { return Ptr<WorkerJob>(c.mem, civ3::globals::scenario_worker_jobs)[u32(j)]; }
MapJob map_job(const Cpu& c, int32_t j) { return civ3::the_map(c).jobs()[u32(j)]; }
Unit unit_by_id(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
// The same where the original inlines map::tile too.
Tile tile_inline(const Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const int32_t index = tile_index(map, x, y);
	if (!map.tiles().get() || index >= int32_t{map.tile_count()}) return civ3::dummy_tile(c);
	return {c.mem, map.tiles()[u32(index)].get()};
}
uint32_t tile_call(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, t.addr, slot, args);
}
bool tile_has(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot) {
	return static_cast<uint8_t>(tile_call(c, depth, t, slot, {0})) != 0;
}
// x and y wrapped once where the map wraps that way, as the original
// inlines wrap_x and wrap_y.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	return v >= size ? minus(v, size) : v;
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }

// The units on (x, y), by the original's walk of the tile's units.
template <class F> void walk(Cpu& c, uint32_t depth, uint32_t next, int32_t x, int32_t y, F&& each) {
	if (!civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y)) return;
	const Stack units{c, next};
	for (int32_t id = units.first(civ3::direct_at<civ3::map::tile_at>(c, depth, x, y), depth); id != -1;
	     id = units.after())
		each(id);
}

int32_t idiv(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "unit_job_turns_left");
	return a / b;
}

void text_param(Cpu& c, uint32_t depth, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {0, text, none, none});
}

// Whether the screen player has explored (x, y) where the unit is on the
// screen: then the map is redrawn.
void redraw_if_seen(Cpu& c, uint32_t depth, uint32_t tile_depth, const Unit& u, int32_t x, int32_t y) {
	if (!static_cast<uint8_t>(civ3::method_at(c, depth, civ3_main_screen_unit_on_screen, civ3::globals::main_screen,
	                                          {u.addr, 0, 0})))
		return;
	if (tile_there(c, tile_depth, x, y).explored() & bit(screen_id(c)))
		Field<uint8_t>(c.mem, civ3::globals::map_redraw) = 1;
}

} // namespace

namespace civ3::units {

// The rate is a float of the frame's: the government's rate, half again for
// a civilization of fast workers, which the original stores as a float
// before the rest of its x87 arithmetic, as below.
int32_t job_rate(rc::Cpu& c, Unit u, int32_t) {
	constexpr uint32_t depth = 8;
	const int32_t owner = u.owner();
	const auto government = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(
		of_player<int32_t>(c, globals::players_government, owner))];
	float rate = static_cast<float>(static_cast<double>(government.worker_rate()));
	const auto civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(
		of_player<int32_t>(c, globals::players_race, owner))];
	if (static_cast<uint8_t>(virtual_at(c, depth, civ.addr, 0, {fast_workers}))) {
		rc::fpush(c, static_cast<double>(rate));
		rc::farith(c, 0, rc::ldf32(c.mem, globals::float_1_5), '*', false);
		rate = static_cast<float>(FST(0));
		rc::fpop(c);
	}
	const bool doubled = direct_at<players::knows_tech_with_flags>(c, depth, player_of(c, owner), double_work);
	rc::fpush(c, static_cast<double>(rate));
	if (doubled) rc::farith(c, 0, FST(0), '+', false);
	if (of_player<int32_t>(c, globals::players_race, owner) != u.race())
		rc::farith(c, 0, rc::ldf32(c.mem, globals::float_half), '*', false);
	const auto type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
	rc::farith(c, 0, rc::ldf32(c.mem, type.worker_strength().addr), '*', false);
	const auto v = static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
	return v < 1 ? 1 : v;
}

// The cost, of the job's TFRM record times the tile's movement cost, less
// the work done and the work of this turn of each unit there on the job
// with moves left, over the units' rates: the turns, rounded up, and one
// more. The walk's next slot is 0xc below the entry esp in both releases.
int32_t job_turns_left(rc::Cpu& c, Unit u, int32_t job) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t next = c.esp - 0xc;
	const int32_t cost = direct_at<tile::movement_cost>(c, depth, tile_there(c, depth, u.x(), u.y()));
	int32_t left = times(job_of(c, map_job(c, job).worker_job()).turns(), cost);
	const auto moves_left = [&](const Unit& v) {
		const int32_t used = v.moves_used();
		return minus(direct_at<units::max_move_points>(c, depth, v), used) > 0;
	};
	int32_t rates = direct_at<units::job_rate>(c, depth, u, job);
	if (moves_left(u)) left = minus(left, rates);
	walk(c, depth, next, u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(c, id);
		if (!v || v.job() != job) return;
		left = minus(left, v.job_progress());
		if (v.addr == u.addr) return;
		const int32_t rate = direct_at<units::job_rate>(c, depth, v, job);
		rates = plus(rates, rate);
		if (moves_left(v)) left = minus(left, rate);
	});
	const int32_t turns = idiv(c, left, rates);
	return times(turns, rates) < left ? plus(turns, 2) : plus(turns, 1);
}

// The frame's locals: the walks' next slot, 0x24 below the entry esp in
// Steam and 0x28 in GOG, and neighbor_offset's offsets at 8 and 4 below it
// in both.
void work_simple_job(rc::Cpu& c, Unit u, int32_t job) {
	constexpr uint32_t depth = off(0x34, 0x38);
	const uint32_t next = c.esp - off(0x24, 0x28), dx = c.esp - 8, dy = c.esp - 4;
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const auto stop = [&](const Unit& v) { method_at(c, depth, civ3_unit_set_state, v.addr, {0}); };
	if (direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y))) {
		stop(u);
		return;
	}
	const Game game = the_game(c);
	// A computer's worker, or an automated one, stops for enemies near.
	if (!(game.human_players() & bit(of_player<int32_t>(c, globals::players_id, owner))) || u.automated()) {
		const bool other = !direct_at<units::has_ability>(c, depth, u, enemies_ability);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, player_of(c, owner).addr,
		                                   {u32(x), u32(y), 1, other, 0, 1, 0, enemies_kind, 0}))) {
			stop(u);
			return;
		}
	}

	const Tile t = tile_there(c, depth, x, y);
	const int32_t movement = direct_at<tile::movement_cost>(c, depth, t);
	const int32_t cost = times(job_of(c, map_job(c, job).worker_job()).turns(), movement);
	tile_call(c, depth, t, Tile::terrain_type);
	const int32_t progress = u.job_progress();
	u.job_progress() = plus(direct_at<units::job_rate>(c, depth, u, job), progress);
	u.job() = job;
	u.moves_used() = direct_at<units::max_move_points>(c, depth, u);
	if (game.player_bits() & bit(screen_id(c)))
		method_at(c, depth, civ3_unit_set_worker_animation, globals::map_directions, {u.addr, u32(job)});

	int32_t done = 0;
	walk(c, depth, next, u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(c, id);
		if (v && v.job() == job) done = plus(done, v.job_progress());
	});
	if (done < cost) return;
	// The job is done: the units on it are free of it, and those with its
	// orders stop.
	walk(c, depth, next, u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(c, id);
		if (!v) return;
		if (v.job() == job) {
			v.job_progress() = 0;
			v.job() = -1;
		}
		if (v.state() == plus(job, job_states)) stop(v);
	});

	const bool was_forest = static_cast<int32_t>(tile_call(c, depth, t, Tile::terrain_type)) == forest;
	uint32_t removes = map_job(c, job).removes();
	const uint32_t adds = map_job(c, job).adds();
	if (terrain_of(c, tile_call(c, depth, t, Tile::terrain_type)).worker_job() == job) {
		if (job == Job::plant_forest && static_cast<int32_t>(tile_call(c, depth, t, Tile::base_terrain)) == tundra)
			tile_call(c, depth, t, Tile::set_flags, {features, pine_bit, none, none});
		const uint32_t to = tile_call(c, depth, t, Tile::terrain_rule_70);
		direct_at<map::change_tile_terrain>(c, depth, the_map(c), static_cast<int32_t>(to), x, y);
	}
	// A fortress or barricade takes the place of an airfield, radar tower
	// or outpost.
	if ((job == Job::fortress || job == Job::barricade) &&
	    static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_building))) {
		if (tile_has(c, depth, t, Tile::has_airfield)) {
			const auto id = static_cast<int16_t>(tile_call(c, depth, t, Tile::get_building));
			if (const uint32_t b = IdList(c, globals::airbase_list).object(id))
				method_at(c, depth, civ3_airfield_remove, b, {1});
		}
		if (tile_has(c, depth, t, Tile::has_radar))
			method_at(c, depth, civ3_map_remove_radar_tower, globals::map, {u32(x), u32(y)});
		if (tile_has(c, depth, t, Tile::has_outpost))
			method_at(c, depth, civ3_map_remove_outpost, globals::map, {u32(x), u32(y)});
	}
	if (job >= Job::plant_forest && job <= Job::clear_wetlands &&
	    static_cast<uint8_t>(tile_call(c, depth, t, Tile::is_landmark)))
		tile_call(c, depth, t, Tile::set_landmark, {0});
	switch (job) {
	case Job::mine: case Job::irrigation: case Job::fortress: case Job::barricade: case Job::road:
	case Job::railroad: case Job::plant_forest: case Job::airfield: case Job::radar_tower: case Job::outpost:
		tile_call(c, depth, t, Tile::set_unknown_24, {0});
		break;
	default:
		break;
	}
	if (job == Job::clear_damage && !tile_has(c, depth, t, Tile::has_pollution) && tile_has(c, depth, t, Tile::has_craters))
		removes |= craters_bit;
	tile_call(c, depth, t, Tile::clear_flags, {0, removes, u32(x), u32(y)});
	direct_at<tile::set_flags_by>(c, depth, tile_there(c, depth, x, y), 0, adds, x, y, u);

	// A forest's first harvest gives its shields to a city of the owner's
	// near that takes them.
	if (was_forest && static_cast<int32_t>(tile_call(c, depth, t, Tile::terrain_type)) != forest &&
	    !(tile_call(c, depth, t, Tile::get_features) & harvested_bit)) {
		const Map map = the_map(c);
		City city{c.mem, 0};
		for (int32_t k = 1; k < harvest_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t nx = wrapped(plus(x, static_cast<int32_t>(rc::rd32(c.mem, dx))), map.width(),
			                           map.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(plus(y, static_cast<int32_t>(rc::rd32(c.mem, dy))), map.height(),
			                           map.wrap_flags() & Map::wraps_y);
			if (!on_map(map, nx, ny)) continue;
			const City near = direct_at<map::city_at>(c, depth, nx, ny);
			if (near && near.owner() == owner &&
			    static_cast<uint8_t>(method_at(c, depth, civ3_city_can_take_outside_shields, near.addr, {0}))) {
				city = near;
				break;
			}
		}
		const int32_t shields = Field<int32_t>(c.mem, globals::scenario_forest_shields);
		if (city && shields > 0) {
			city.status() |= outside_shields;
			const int32_t sum = plus(Field<int32_t>(c.mem, globals::scenario_forest_shields), city.shields());
			const auto order_cost = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_city_order_cost, city.addr)); };
			city.shields() = sum < order_cost() ? sum : order_cost();
			if (owner == screen_player(c)) {
				text_param(c, depth, city.name().addr);
				call_at(c, depth, civ3_text_param_int, {0, Field<uint32_t>(c.mem, globals::scenario_forest_shields)});
				method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
				          {u32(x), u32(y), globals::str_harvest_forest, 1});
			}
		}
		tile_call(c, depth, t, Tile::set_flags, {features, harvested_bit, none, none});
	}
	redraw_if_seen(c, depth, depth, u, x, y);
	method_at(c, depth, civ3_unit_clear_worker_animation, globals::map_directions, {u.addr});
}

// The worker's player's new building at its place, then the worker gone.
void build_airfield(rc::Cpu& c, Unit u) {
	method_at(c, 4, civ3_player_add_airbase, player_of(c, u.owner()).addr, {u32(u.x()), u32(u.y()), none, 1});
	redraw_if_seen(c, 4, 8, u, u.x(), u.y());
	method_at(c, 4, civ3_unit_despawn, u.addr, {0, 1, 0, 0, 0, 0, 0});
}

void build_radar_tower(rc::Cpu& c, Unit u) {
	method_at(c, 4, civ3_player_add_radar_tower, player_of(c, u.owner()).addr, {u32(u.x()), u32(u.y()), none});
	redraw_if_seen(c, 4, 8, u, u.x(), u.y());
	method_at(c, 4, civ3_unit_despawn, u.addr, {0, 1, 0, 0, 0, 0, 0});
}

void build_outpost(rc::Cpu& c, Unit u) {
	method_at(c, 4, civ3_player_add_outpost, player_of(c, u.owner()).addr, {u32(u.x()), u32(u.y()), none});
	redraw_if_seen(c, 4, 8, u, u.x(), u.y());
	method_at(c, 4, civ3_unit_despawn, u.addr, {0, 1, 0, 0, 0, 0, 0});
}

} // namespace civ3::units

namespace civ3::players {

bool has_resources_for_job(rc::Cpu& c, Player p, int32_t job, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	if (job == Job::road) return true;
	const IdList cities(c, globals::city_list);
	for (uint32_t k = 0; k < 2; ++k) {
		if (job_of(c, job).required_resources()[k] == -1) continue;
		bool found = false;
		for (int32_t i = 0; !found && i <= cities.last(); ++i) {
			const City city{c.mem, cities.object(i)};
			if (!city || int32_t{city.owner()} != p.id()) continue;
			found = static_cast<uint8_t>(method_at(c, depth, civ3_trade_net_tile_connected, globals::trade_net,
			                                       {city.addr, u32(x), u32(y)})) &&
			        direct_at<cities::has_resource>(c, depth, city, job_of(c, job).required_resources()[k]);
		}
		if (!found) return false;
	}
	return true;
}

// The popup form is the game's, which the original looks up first.
bool can_do_worker_job(rc::Cpu& c, Player p, int32_t job, int32_t x, int32_t y, bool ask) {
	constexpr uint32_t depth = 0x18;
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	const auto tile = [&] { return tile_there(c, depth, x, y); };
	const auto territory = [&] { return static_cast<uint8_t>(tile_call(c, depth, tile(), Tile::get_territory)); };
	const auto terrain = [&] { return terrain_of(c, tile_call(c, depth, tile(), Tile::terrain_type)); };
	switch (job) {
	case Job::airfield:
	case Job::outpost:
		if (territory() && int32_t{territory()} != p.id()) return false;
		if (!(job == Job::airfield ? terrain().allow_airfields() : terrain().allow_outposts())) return false;
		break;
	case Job::radar_tower:
		if (int32_t{territory()} != p.id() || !terrain().allow_radar_towers()) return false;
		break;
	case Job::mine:
		if (!method_at(c, depth, civ3_tile_mining_bonus, tile().addr)) return false;
		break;
	case Job::irrigation: {
		if (!direct_at<tile::irrigation_bonus>(c, depth, tile())) return false;
		if (static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map, {u32(x), u32(y), 1})))
			break;
		// Away from fresh water, a tech of the player's must carry it.
		const int32_t techs = Field<int32_t>(c.mem, globals::scenario_tech_count);
		bool known = false;
		for (int32_t t = 0; !known && t < techs; ++t)
			known = (Ptr<biq::Tech>(c.mem, globals::scenario_techs)[u32(t)].flags() & irrigation_anywhere) &&
			        (the_game(c).per_tech_1()[u32(t)] & bit(p.id()));
		if (!known) return false;
		break;
	}
	case Job::road:
	case Job::railroad:
		if (!method_at(c, depth, civ3_tile_road_bonus, tile().addr)) return false;
		break;
	case Job::clear_damage:
		if (!tile_has(c, depth, tile(), Tile::has_pollution_or_craters)) return false;
		break;
	case Job::fortress:
		if (!terrain().allow_forts()) return false;
		break;
	case Job::barricade:
		if (!terrain().allow_forts() || !tile_has(c, depth, tile(), Tile::has_fortress) ||
		    tile_has(c, depth, tile(), Tile::has_barricade))
			return false;
		break;
	default:
		break;
	}

	if (direct_at<tile::has_city>(c, depth, tile())) return false;
	// The tech count itself, as an index, counts as one not known.
	const int32_t tech = job_of(c, job).required_tech();
	if (tech != -1 && (tech == Field<int32_t>(c.mem, globals::scenario_tech_count) ||
	                   !(the_game(c).per_tech_1()[u32(tech)] & bit(p.id()))))
		return false;
	const auto overlays = [&] { return tile_call(c, depth, tile(), Tile::get_overlays, {0}); };
	if (overlays() & map_job(c, job).adds()) return false;
	const uint32_t needs = map_job(c, job).needs();
	if ((overlays() & needs) != needs) return false;
	if (map_job(c, job).changes_terrain() != -1) {
		const uint8_t holder = territory();
		if (int32_t{holder} != p.id() && holder != 0) return false;
		if (terrain().worker_job() != job) return false;
	}
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_player_has_resources_for_job, p.addr, {u32(job), u32(x), u32(y)})))
		return false;
	if (multiplayer(c, depth) || !ask || screen_player(c) != p.id()) return true;

	// The screen player confirms the improvements the job replaces, each
	// job's that adds one of them, or a building by a colony.
	const auto confirmed = [&] {
		virtual_at(c, depth, form, popup_text_slot, {globals::script_path, globals::str_mimimi, none, 0, 0, 0});
		return method_at(c, depth, civ3_popup_show, form, {0, 0}) != 0;
	};
	const uint32_t removes = map_job(c, job).removes();
	if (const uint32_t replaced = overlays() & removes) {
		for (int32_t j = 0; j < WorkerJob::count; ++j) {
			if (!(map_job(c, j).adds() & replaced)) continue;
			text_param(c, depth, job_of(c, j).name().addr);
			if (!confirmed()) return false;
		}
		return true;
	}
	if (!direct_at<tile::has_colony>(c, depth, tile())) return true;
	if (job != Job::airfield && job != Job::radar_tower && job != Job::outpost) return true;
	const uint32_t label = rc::rd32(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + label_by_colony);
	text_param(c, depth, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
	return confirmed();
}

} // namespace civ3::players

namespace civ3::tile {

void set_flags_by(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit u) {
	constexpr uint32_t depth = 0x10;
	if (kind == 0) {
		if (mask & airfield_bit) direct_at<units::build_airfield>(c, depth, u);
		if (mask & outpost_bit) direct_at<units::build_outpost>(c, depth, u);
		if (mask & radar_bit) direct_at<units::build_radar_tower>(c, depth, u);
	}
	tile_call(c, depth, t, Tile::set_flags, {u32(kind), mask, u32(x), u32(y)});
}

} // namespace civ3::tile

namespace civ3::map {

// The corners' tiles by i: x + i / 2 - i % 2 and y + (i + 1) / 2 - 1. The
// original counts the base terrains in an array of 14 on its frame, which a
// base terrain of 14 or 15, of no TERR record, would run past.
int32_t corner_base_terrains(rc::Cpu& c, Map m, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x58;
	int32_t counts[16] = {};
	for (int32_t i = 0; i < 4; ++i) {
		const int32_t cx = plus(x, i / 2 - (i & 1)), cy = plus(y, (i + 1) / 2 - 1);
		int32_t base = coast;
		if (on_map(m, cx, cy)) {
			const Tile t{c.mem, virtual_at(c, depth, m.addr, Map::tile_xy_slot, {u32(cx), u32(cy)})};
			base = static_cast<int32_t>(tile_call(c, depth, t, Tile::base_terrain));
		}
		counts[u32(base) & 15] += 1;
	}
	int32_t kinds = 0;
	for (int32_t k = 0; k < 14; ++k)
		if (counts[k]) ++kinds;
	return kinds;
}

// The tile's lookups but the change's own are the original's inlined ones,
// of the game's map; the neighbours' wrap and bounds are of `m`'s.
// neighbor_offset's offsets are the frame's locals at 0xc and 8 below the
// entry esp in both releases.
void change_tile_terrain(rc::Cpu& c, Map m, int32_t terrain, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t dx = c.esp - 0xc, dy = c.esp - 8;
	const uint32_t old_base = tile_call(c, depth, tile_inline(c, x, y), Tile::base_terrain);
	const uint32_t old_terrain = tile_call(c, depth, tile_there(c, depth, x, y), Tile::terrain_type);
	tile_call(c, depth, tile_inline(c, x, y), Tile::set_terrain_at, {u32(terrain), u32(x), u32(y)});
	if (tile_call(c, depth, tile_there(c, depth, x, y), Tile::base_terrain) == old_base) return;
	bool kept = true;
	for (int32_t k = 0; kept && k < 4; ++k)
		kept = direct_at<corner_base_terrains>(c, depth, m, plus(x, k / 2 - (k & 1)), plus(y, (k + 1) / 2 - 1)) >= 4;
	if (!kept) {
		tile_call(c, depth, tile_there(c, depth, x, y), Tile::set_terrain_at, {old_terrain, u32(x), u32(y)});
		return;
	}
	const auto neighbours = [&](uint32_t slot) {
		for (int32_t k = 1; k < 9; ++k) {
			direct_at<neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t nx = wrapped(plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x), m.width(),
			                           m.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(plus(static_cast<int32_t>(rc::rd32(c.mem, dy)), y), m.height(),
			                           m.wrap_flags() & Map::wraps_y);
			if (on_map(m, nx, ny)) tile_call(c, depth, tile_there(c, depth, nx, ny), slot, {features, redraw_bit, none, none});
		}
	};
	neighbours(Tile::set_flags);
	virtual_at(c, depth, m.addr, map_redraw_slot);
	neighbours(Tile::clear_flags);
}

} // namespace civ3::map

CIV3_ADAPTER(unit_job_rate, civ3::units::job_rate);
CIV3_ADAPTER(unit_job_turns_left, civ3::units::job_turns_left);
CIV3_ADAPTER(unit_work_simple_job, civ3::units::work_simple_job);
CIV3_ADAPTER(unit_build_airfield, civ3::units::build_airfield);
CIV3_ADAPTER(unit_build_radar_tower, civ3::units::build_radar_tower);
CIV3_ADAPTER(unit_build_outpost, civ3::units::build_outpost);
CIV3_ADAPTER(player_has_resources_for_job, civ3::players::has_resources_for_job);
CIV3_ADAPTER(player_can_do_worker_job, civ3::players::can_do_worker_job);
CIV3_ADAPTER(tile_set_flags_by, civ3::tile::set_flags_by);
CIV3_ADAPTER(map_corner_base_terrains, civ3::map::corner_base_terrains);
CIV3_ADAPTER(map_change_tile_terrain, civ3::map::change_tile_terrain);
