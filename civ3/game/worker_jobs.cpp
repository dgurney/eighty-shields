// The workers' jobs (civ3/include/civ3/game/unit.h, player.h and tile.h): a
// worker's rate and the turns left of its job; a turn of its
// work, which carries the job out once the work of the units on the tile
// reaches the job's cost; the end of the jobs that make an airfield, a radar
// tower or an outpost; whether a player can do a job at a tile and has the
// resources for it; the overlays a job adds, and a tile's change of terrain.
//
// The original reads the players' fields through the players_ globals where
// it indexes them by a player, and through the player's address where it has
// one; the hand-written code does the same, as the tester keeps the two
// apart. The walks' next slot and neighbor_offset's offsets stay where the
// original's frame has them, and the calls are below them.

#include "civ3/ui/animator.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_harvest_forest, "HARVEST_FOREST");
CIV3_STRING(str_mimimi, "MIMIMI");

} // namespace source_literals
} // namespace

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
using Job = WorkerJob::Job;

constexpr uint32_t none = 0xFFFFFFFFu;
// The civilizations' trait that speeds their workers by half [guess:
// industrious], by has_trait (vtable slot 0), and the techs' flag that
// doubles the rate [guess: replaceable parts' "doubles work rate"].
constexpr uint32_t fast_workers = 5, double_work = 0x40000;
// The last arguments of the worker's check for enemies near.
constexpr int32_t enemies_kind = 0x31;
// The terrains (Tile::terrain_type_slot, base_terrain) the jobs treat apart.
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
// The map's vtable slot that redraws it [guess: what it does].

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(int32_t p) { return civ3::player(u32(p)); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
int32_t screen_id() { return civ3::player(screen_player()).id(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
Terrain terrain_of(uint32_t t) { return civ3::the_scenario().terrains()[t]; }
WorkerJob job_of(int32_t j) { return civ3::the_scenario().worker_jobs()[u32(j)]; }
MapJob map_job(int32_t j) { return civ3::the_map().jobs()[u32(j)]; }
Unit unit_by_id(int32_t id) { return civ3::find_unit(civ3::the_unit_list(), id); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
// The same where the original inlines map::tile too.
Tile tile_inline(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const int32_t index = tile_index(map, x, y);
	if (!map.tiles().get() || index >= int32_t{map.tile_count()}) return civ3::dummy_tile();
	return {map.tiles()[u32(index)].get()};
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
template <class F> void walk(gaddr<int32_t> next, int32_t x, int32_t y, F&& each) {
	if (!civ3::map::in_bounds(civ3::the_map(), x, y)) return;
	const Stack units{next};
	for (int32_t id = units.first(civ3::map::tile_at(x, y)); id != -1;
	     id = units.after())
		each(id);
}

int32_t idiv(int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error("unit_job_turns_left");
	return a / b;
}

void text_param(gaddr<char> text) {
	civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// Whether the screen player has explored (x, y) where the unit is on the
// screen: then the map is redrawn.
void redraw_if_seen(const Unit& u, int32_t x, int32_t y) {
	if (!civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0))
		return;
	if (tile_there(x, y).explored() & bit(screen_id()))
		civ3::the_animator().map_redraw() = 1;
}

} // namespace

namespace civ3::units {

// The rate is a float of the frame's: the government's rate, half again for
// a civilization of fast workers, stored as a float before the rest of the
// arithmetic.
int32_t job_rate(Unit u, int32_t) {
	const int32_t owner = u.owner();
	const auto government = civ3::the_scenario().governments()[u32(
		civ3::player(owner).government())];
	float rate = static_cast<float>(static_cast<double>(government.worker_rate()));
	const auto civ = civ3::the_scenario().civilizations()[u32(
		civ3::player(owner).race())];
	if (static_cast<uint8_t>(civ.has_trait(fast_workers)))
		rate = static_cast<float>(static_cast<double>(rate) * static_cast<double>(::civ3::source_literals::float_1_5.get()));
	const bool doubled = players::knows_tech_with_flags(player_of(owner), double_work);
	double work = static_cast<double>(rate);
	if (doubled) work += work;
	if (civ3::player(owner).race() != u.race())
		work *= static_cast<double>(::civ3::source_literals::float_half.get());
	const auto type = civ3::the_scenario().unit_types()[u32(u.type())];
	const int32_t v = civ3::ftol(work * static_cast<double>(type.worker_strength().get()));
	return v < 1 ? 1 : v;
}

// The cost, of the job's TFRM record times the tile's movement cost, less
// the work done and the work of this turn of each unit there on the job
// with moves left, over the units' rates: the turns, rounded up, and one
// more. The walk's next slot is 0xc below the entry esp.
int32_t job_turns_left(Unit u, int32_t job) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const int32_t cost = tile::movement_cost(tile_there(u.x(), u.y()));
	int32_t left = times(job_of(map_job(job).worker_job()).turns(), cost);
	const auto moves_left = [&](const Unit& v) {
		const int32_t used = v.moves_used();
		return minus(units::max_move_points(v), used) > 0;
	};
	int32_t rates = units::job_rate(u, job);
	if (moves_left(u)) left = minus(left, rates);
	walk(next.ptr(), u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(id);
		if (!v || v.job() != job) return;
		left = minus(left, v.job_progress());
		if (v == u) return;
		const int32_t rate = units::job_rate(v, job);
		rates = plus(rates, rate);
		if (moves_left(v)) left = minus(left, rate);
	});
	const int32_t turns = idiv(left, rates);
	return times(turns, rates) < left ? plus(turns, 2) : plus(turns, 1);
}

// The frame's locals: the walks' next slot, 0x24 below the entry esp (0x28
// in the original's, whose frame is 4 bytes deeper), and neighbor_offset's offsets
// at 8 and 4 below it.
void work_simple_job(Unit u, int32_t job) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const auto stop = [&](const Unit& v) { civ3::units::set_state(v, 0); };
	if (tile::has_city(tile_there(x, y))) {
		stop(u);
		return;
	}
	const Game game = the_game();
	// A computer's worker, or an automated one, stops for enemies near.
	if (!(game.human_players() & bit(civ3::player(owner).id())) || u.automated()) {
		const bool other = !units::has_ability(u, biq::UnitType::hidden_nationality);
		if (static_cast<uint8_t>(civ3::players::find_enemy_near(player_of(owner), u32(x), u32(y), true, (static_cast<uint8_t>(other) != 0), false, true, false, static_cast<int32_t>(enemies_kind), nullptr))) {
			stop(u);
			return;
		}
	}

	const Tile t = tile_there(x, y);
	const int32_t movement = tile::movement_cost(t);
	const int32_t cost = times(job_of(map_job(job).worker_job()).turns(), movement);
	t.terrain_type();
	const int32_t progress = u.job_progress();
	u.job_progress() = plus(units::job_rate(u, job), progress);
	u.job() = job;
	u.moves_used() = units::max_move_points(u);
	if (game.player_bits() & bit(screen_id()))
		civ3::engine::unit_set_worker_animation(civ3::the_unit_art(), u, u32(job));

	int32_t done = 0;
	walk(next.ptr(), u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(id);
		if (v && v.job() == job) done = plus(done, v.job_progress());
	});
	if (done < cost) return;
	// The job is done: the units on it are free of it, and those with its
	// orders stop.
	walk(next.ptr(), u.x(), u.y(), [&](int32_t id) {
		const Unit v = unit_by_id(id);
		if (!v) return;
		if (v.job() == job) {
			v.job_progress() = 0;
			v.job() = -1;
		}
		if (v.state() == plus(job, job_states)) stop(v);
	});

	const bool was_forest = static_cast<int32_t>(t.terrain_type()) == forest;
	uint32_t removes = map_job(job).removes();
	const uint32_t adds = map_job(job).adds();
	if (terrain_of(t.terrain_type()).worker_job() == job) {
		if (job == Job::plant_forest && static_cast<int32_t>(t.base_terrain()) == tundra)
			t.set_flags(features, pine_bit, -1, -1);
		const uint32_t to = t.terrain_rule_70();
		map::change_tile_terrain(the_map(), static_cast<int32_t>(to), x, y);
	}
	// A fortress or barricade takes the place of an airfield, radar tower
	// or outpost.
	if ((job == Job::fortress || job == Job::barricade) &&
	    static_cast<uint8_t>(t.has_building())) {
		if (t.has_airfield(0)) {
			const auto id = static_cast<int16_t>(t.get_building());
			if (const MapBuilding b = civ3::airbases().at_address<MapBuilding>(civ3::airbases().object(id)))
				civ3::buildings::remove_airbase(b, true);
		}
		if (t.has_radar(0))
			civ3::map::remove_radar_tower(civ3::the_map(), x, y);
		if (t.has_outpost(0))
			civ3::map::remove_outpost(civ3::the_map(), x, y);
	}
	if (job >= Job::plant_forest && job <= Job::clear_wetlands &&
	    static_cast<uint8_t>(t.is_landmark()))
		t.set_landmark(0);
	switch (job) {
	case Job::mine: case Job::irrigation: case Job::fortress: case Job::barricade: case Job::road:
	case Job::railroad: case Job::plant_forest: case Job::airfield: case Job::radar_tower: case Job::outpost:
		t.set_unknown_24(0);
		break;
	default:
		break;
	}
	if (job == Job::clear_damage && !t.has_pollution(0) && t.has_craters(0))
		removes |= craters_bit;
	t.clear_flags(0, removes, x, y);
	tile::set_flags_by(tile_there(x, y), 0, adds, x, y, u);

	// A forest's first harvest gives its shields to a city of the owner's
	// near that takes them.
	if (was_forest && static_cast<int32_t>(t.terrain_type()) != forest &&
	    !(t.get_features() & harvested_bit)) {
		const Map map = the_map();
		City city{0};
		for (int32_t k = 1; k < harvest_tiles; ++k) {
			map::neighbor_offset(k, dx.ptr(), dy.ptr());
			const int32_t nx = wrapped(plus(x, dx.get()), map.width(),
			                           map.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(plus(y, dy.get()), map.height(),
			                           map.wrap_flags() & Map::wraps_y);
			if (!on_map(map, nx, ny)) continue;
			const City near = map::city_at(nx, ny);
			if (near && near.owner() == owner &&
			    static_cast<uint8_t>(civ3::cities::can_take_outside_shields(near, 0))) {
				city = near;
				break;
			}
		}
		const int32_t shields = civ3::the_scenario().rules().forest_shields();
		if (city && shields > 0) {
			city.status() |= outside_shields;
			const int32_t sum = plus(civ3::the_scenario().rules().forest_shields(), city.shields());
			const auto order_cost = [&] { return civ3::cities::order_cost(city); };
			city.shields() = sum < order_cost() ? sum : order_cost();
			if (owner == screen_player()) {
				text_param(city.name().ptr());
				civ3::engine::text_param_int(0, static_cast<int32_t>(civ3::the_scenario().rules().forest_shields()));
				civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, ::source_literals::str_harvest_forest.ptr(), 1);
			}
		}
		t.set_flags(features, harvested_bit, -1, -1);
	}
	redraw_if_seen(u, x, y);
	civ3::engine::unit_clear_worker_animation(civ3::the_unit_art(), u);
}

// The worker's player's new building at its place, then the worker gone.
void build_airfield(Unit u) {
	civ3::buildings::add_airbase(player_of(u.owner()), u.x(), u.y(), static_cast<int32_t>(none), true);
	redraw_if_seen(u, u.x(), u.y());
	civ3::units::despawn(u, 0, true, false, false, false, false, false);
}

void build_radar_tower(Unit u) {
	civ3::buildings::add_radar_tower(player_of(u.owner()), u.x(), u.y(), static_cast<int32_t>(none));
	redraw_if_seen(u, u.x(), u.y());
	civ3::units::despawn(u, 0, true, false, false, false, false, false);
}

void build_outpost(Unit u) {
	civ3::buildings::add_outpost(player_of(u.owner()), u.x(), u.y(), static_cast<int32_t>(none));
	redraw_if_seen(u, u.x(), u.y());
	civ3::units::despawn(u, 0, true, false, false, false, false, false);
}

} // namespace civ3::units

namespace civ3::players {

bool has_resources_for_job(Player p, int32_t job, int32_t x, int32_t y) {
	if (job == Job::road) return true;
	const IdList cities = civ3::the_city_list();
	for (uint32_t k = 0; k < 2; ++k) {
		if (job_of(job).required_resources()[k] == -1) continue;
		bool found = false;
		for (int32_t i = 0; !found && i <= cities.last(); ++i) {
			const City city{cities.object(i).as<City>()};
			if (!city || int32_t{city.owner()} != p.id()) continue;
			found = static_cast<uint8_t>(civ3::trade_net::tile_connected(civ3::the_trade_net(), city, x, y)) &&
			        cities::has_resource(city, job_of(job).required_resources()[k]);
		}
		if (!found) return false;
	}
	return true;
}

// The popup form is the game's, which the original looks up first.
bool can_do_worker_job(Player p, int32_t job, int32_t x, int32_t y, bool ask) {
	const Popup form(civ3::ui::get_popup_form());
	const auto tile = [&] { return tile_there(x, y); };
	const auto territory = [&] { return static_cast<uint8_t>(tile().get_territory()); };
	const auto terrain = [&] { return terrain_of(tile().terrain_type()); };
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
		if (!static_cast<uint32_t>(civ3::tile::mining_bonus(tile()))) return false;
		break;
	case Job::irrigation: {
		if (!tile::irrigation_bonus(tile())) return false;
		if (civ3::map::near_fresh_water(civ3::the_map(), x, y, true))
			break;
		// Away from fresh water, a tech of the player's must carry it.
		const int32_t techs = civ3::the_scenario().tech_count();
		bool known = false;
		for (int32_t t = 0; !known && t < techs; ++t)
			known = (civ3::the_scenario().techs()[u32(t)].flags() & irrigation_anywhere) &&
			        (the_game().per_tech_1()[u32(t)] & bit(p.id()));
		if (!known) return false;
		break;
	}
	case Job::road:
	case Job::railroad:
		if (!static_cast<uint32_t>(civ3::tile::road_bonus(tile()))) return false;
		break;
	case Job::clear_damage:
		if (!tile().has_pollution_or_craters(0)) return false;
		break;
	case Job::fortress:
		if (!terrain().allow_forts()) return false;
		break;
	case Job::barricade:
		if (!terrain().allow_forts() || !tile().has_fortress(0) ||
		    tile().has_barricade(0))
			return false;
		break;
	default:
		break;
	}

	if (tile::has_city(tile())) return false;
	// The tech count itself, as an index, counts as one not known.
	const int32_t tech = job_of(job).required_tech();
	if (tech != -1 && (tech == civ3::the_scenario().tech_count() ||
	                   !(the_game().per_tech_1()[u32(tech)] & bit(p.id()))))
		return false;
	const auto overlays = [&] { return tile().get_overlays(0); };
	if (overlays() & map_job(job).adds()) return false;
	const uint32_t needs = map_job(job).needs();
	if ((overlays() & needs) != needs) return false;
	if (map_job(job).changes_terrain() != -1) {
		const uint8_t holder = territory();
		if (int32_t{holder} != p.id() && holder != 0) return false;
		if (terrain().worker_job() != job) return false;
	}
	if (!civ3::players::has_resources_for_job(p, job, x, y))
		return false;
	if (multiplayer() || !ask || screen_player() != p.id()) return true;

	// The screen player confirms the improvements the job replaces, each
	// job's that adds one of them, or a building by a colony.
	const auto confirmed = [&] {
		form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_mimimi.ptr(), none, 0, 0, 0);
		return static_cast<uint32_t>(civ3::ui::popup_show(form, 0, 0)) != 0;
	};
	const uint32_t removes = map_job(job).removes();
	if (const uint32_t replaced = overlays() & removes) {
		for (int32_t j = 0; j < WorkerJob::count; ++j) {
			if (!(map_job(j).adds() & replaced)) continue;
			text_param(job_of(j).name().ptr());
			if (!confirmed()) return false;
		}
		return true;
	}
	if (!tile::has_colony(tile())) return true;
	if (job != Job::airfield && job != Job::radar_tower && job != Job::outpost) return true;
	const gaddr<const char> label = civ3::text_labels()[civ3::labels::colony / 4].get();
	text_param(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label));
	return confirmed();
}

} // namespace civ3::players

namespace civ3::tile {

void set_flags_by(Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit u) {
	if (kind == 0) {
		if (mask & airfield_bit) units::build_airfield(u);
		if (mask & outpost_bit) units::build_outpost(u);
		if (mask & radar_bit) units::build_radar_tower(u);
	}
	t.set_flags(kind, mask, x, y);
}

} // namespace civ3::tile

namespace civ3::map {

// The corners' tiles by i: x + i / 2 - i % 2 and y + (i + 1) / 2 - 1. The
// original counts the base terrains in an array of 14 on its frame, which a
// base terrain of 14 or 15, of no TERR record, would run past.
int32_t corner_base_terrains(Map m, int32_t x, int32_t y) {
	int32_t counts[16] = {};
	for (int32_t i = 0; i < 4; ++i) {
		const int32_t cx = plus(x, i / 2 - (i & 1)), cy = plus(y, (i + 1) / 2 - 1);
		int32_t base = coast;
		if (on_map(m, cx, cy)) {
			const Tile t = m.tile_xy(cx, cy);
			base = static_cast<int32_t>(t.base_terrain());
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
// entry esp.
void change_tile_terrain(Map m, int32_t terrain, int32_t x, int32_t y) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t old_base = tile_inline(x, y).base_terrain();
	const int32_t old_terrain = tile_there(x, y).terrain_type();
	tile_inline(x, y).set_terrain_at(terrain, x, y);
	if (tile_there(x, y).base_terrain() == old_base) return;
	bool kept = true;
	for (int32_t k = 0; kept && k < 4; ++k)
		kept = corner_base_terrains(m, plus(x, k / 2 - (k & 1)), plus(y, (k + 1) / 2 - 1)) >= 4;
	if (!kept) {
		tile_there(x, y).set_terrain_at(old_terrain, x, y);
		return;
	}
	const auto neighbours = [&](bool set) {
		for (int32_t k = 1; k < 9; ++k) {
			neighbor_offset(k, dx.ptr(), dy.ptr());
			const int32_t nx = wrapped(plus(dx.get(), x), m.width(),
			                           m.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(plus(dy.get(), y), m.height(),
			                           m.wrap_flags() & Map::wraps_y);
			if (!on_map(m, nx, ny)) continue;
			const Tile neighbor = tile_there(nx, ny);
			if (set) neighbor.set_flags(features, redraw_bit, -1, -1);
			else neighbor.clear_flags(features, redraw_bit, -1, -1);
		}
	};
	neighbours(true);
	m.fix_terrain();
	neighbours(false);
}

} // namespace civ3::map

