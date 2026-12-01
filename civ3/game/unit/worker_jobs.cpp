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

#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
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
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_harvest_forest, "HARVEST_FOREST");
CIV3_STRING(str_mimimi, "MIMIMI");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapJob;
using civ3::Player;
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

int32_t screen_id(civ3::GameState& rules_state) { return civ3::player(rules_state, civ3::game::the_interface().screen_player())->id; }
WorkerJob* job_of(civ3::GameState& rules_state, int32_t j) { return &rules_state.scenario.worker_jobs[j]; }
MapJob* map_job(civ3::GameState& rules_state, int32_t j) { return &rules_state.scenario.map.jobs[j]; }

// The tile's index, as the original inlines tile_at's: unchecked.
// The same where the original inlines map::tile too.
Tile* tile_inline(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const int32_t index = map->tile_index(x, y);
	if (!map->tiles || index >= int32_t{map->tile_count}) return &rules_state.dummy_tile;
	return map->tiles[index];
}
// x and y wrapped once where the map wraps that way, as the original
// inlines wrap_x and wrap_y.

// The units on (x, y), by the original's walk of the tile's units.
template <class F> void walk(civ3::GameState& rules_state, int32_t* next, int32_t x, int32_t y, F&& each) {
	if (!rules_state.scenario.map.in_bounds(x, y)) return;
	const Stack units{next};
	for (int32_t id = units.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1;
	     id = units.after(rules_state))
		each(id);
}

void text_param(char* text) {
	civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// Whether the screen player has explored (x, y) where the unit is on the
// screen: then the map is redrawn.
void redraw_if_seen(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	if (!civ3::game::the_interface().unit_on_screen(u, 0, 0))
		return;
	if (civ3::map::tile_at(rules_state, x, y)->explored & civ3::bit(screen_id(rules_state)))
		civ3::game::the_interface().redraw_map();
}

} // namespace

// The rate is a float of the frame's: the government's rate, half again for
// a civilization of fast workers, stored as a float before the rest of the
// arithmetic.
int32_t civ3::Unit::job_rate(civ3::GameState& rules_state, int32_t) {
	Unit* u = this;
	const int32_t owner = u->owner;
	auto& government = rules_state.scenario.governments[
		civ3::player(rules_state, owner)->government];
	float rate = static_cast<float>(static_cast<double>(government.worker_rate));
	auto& civ = rules_state.scenario.civilizations[
		civ3::player(rules_state, owner)->race];
	if (static_cast<uint8_t>(civ.has_trait(fast_workers)))
		rate = static_cast<float>(static_cast<double>(rate) * static_cast<double>(::civ3::source_literals::float_1_5.get()));
	const bool doubled = civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, double_work);
	double work = static_cast<double>(rate);
	if (doubled) work += work;
	if (civ3::player(rules_state, owner)->race != u->race)
		work *= static_cast<double>(::civ3::source_literals::float_half.get());
	auto& type = rules_state.scenario.unit_types[u->type];
	const int32_t v = civ3::ftol(work * static_cast<double>(type.worker_strength));
	return v < 1 ? 1 : v;
}

// The cost, of the job's TFRM record times the tile's movement cost, less
// the work done and the work of this turn of each unit there on the job
// with moves left, over the units' rates: the turns, rounded up, and one
// more. The walk's next slot is 0xc below the entry esp.
int32_t civ3::Unit::job_turns_left(civ3::GameState& rules_state, int32_t job) {
	Unit* u = this;
	int32_t next{};
	const int32_t cost = civ3::map::tile_at(rules_state, u->x, u->y)->movement_cost(rules_state);
	int32_t left = job_of(rules_state, map_job(rules_state, job)->worker_job)->turns * cost;
	const auto moves_left = [&](Unit* v) {
		const int32_t used = v->moves_used;
		return v->max_move_points(rules_state) - used > 0;
	};
	int32_t rates = u->job_rate(rules_state, job);
	if (moves_left(u)) left = left - rates;
	walk(rules_state, &next, u->x, u->y, [&](int32_t id) {
		Unit* v = civ3::find_unit(rules_state, id);
		if (!v || v->job != job) return;
		left = left - v->job_progress;
		if (v == u) return;
		const int32_t rate = v->job_rate(rules_state, job);
		rates = rates + rate;
		if (moves_left(v)) left = left - rate;
	});
	const int32_t turns = civ3::checked_div(left, rates, "Unit::job_turns_left");
	return turns * rates < left ? turns + 2 : turns + 1;
}

// The frame's locals: the walks' next slot, 0x24 below the entry esp (0x28
// in the original's, whose frame is 4 bytes deeper), and neighbor_offset's offsets
// at 8 and 4 below it.
void civ3::Unit::work_simple_job(civ3::GameState& rules_state, int32_t job) {
	Unit* u = this;
	int32_t next{};
	int32_t dx{};
	int32_t dy{};
	const int32_t x = u->x, y = u->y, owner = u->owner;
	const auto stop = [&](Unit* v) { v->set_state(rules_state, 0); };
	if (civ3::map::tile_at(rules_state, x, y)->has_city()) {
		stop(u);
		return;
	}
	Game* game = &rules_state.game;
	// A computer's worker, or an automated one, stops for enemies near.
	if (!(game->human_players & civ3::bit(civ3::player(rules_state, owner)->id)) || u->automated) {
		const bool other = !u->has_ability(rules_state, biq::UnitType::hidden_nationality);
		if (static_cast<uint8_t>(civ3::player(rules_state, owner)->find_enemy_near(rules_state, static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, (static_cast<uint8_t>(other) != 0), false, true, false, static_cast<int32_t>(enemies_kind), nullptr))) {
			stop(u);
			return;
		}
	}

	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const int32_t movement = t->movement_cost(rules_state);
	const int32_t cost = job_of(rules_state, map_job(rules_state, job)->worker_job)->turns * movement;
	t->terrain_type();
	const int32_t progress = u->job_progress;
	u->job_progress = u->job_rate(rules_state, job) + progress;
	u->job = job;
	u->moves_used = u->max_move_points(rules_state);
	if (game->player_bits & civ3::bit(screen_id(rules_state)))
		civ3::the_unit_art().set_worker_animation(u, static_cast<uint32_t>(job));

	int32_t done = 0;
	walk(rules_state, &next, u->x, u->y, [&](int32_t id) {
		Unit* v = civ3::find_unit(rules_state, id);
		if (v && v->job == job) done = done + v->job_progress;
	});
	if (done < cost) return;
	// The job is done: the units on it are free of it, and those with its
	// orders stop.
	walk(rules_state, &next, u->x, u->y, [&](int32_t id) {
		Unit* v = civ3::find_unit(rules_state, id);
		if (!v) return;
		if (v->job == job) {
			v->job_progress = 0;
			v->job = -1;
		}
		if (v->state == job + job_states) stop(v);
	});

	const bool was_forest = static_cast<int32_t>(t->terrain_type()) == forest;
	uint32_t removes = map_job(rules_state, job)->removes;
	const uint32_t adds = map_job(rules_state, job)->adds;
	if (civ3::scenario::terrain(rules_state, static_cast<int32_t>(t->terrain_type()))->worker_job == job) {
		if (job == Job::plant_forest && static_cast<int32_t>(t->base_terrain()) == tundra)
			t->set_flags(rules_state, features, pine_bit, -1, -1);
		const uint32_t to = t->terrain_rule_70(rules_state);
		rules_state.scenario.map.change_tile_terrain(rules_state, static_cast<int32_t>(to), x, y);
	}
	// A fortress or barricade takes the place of an airfield, radar tower
	// or outpost.
	if ((job == Job::fortress || job == Job::barricade) &&
	    static_cast<uint8_t>(t->has_building())) {
		if (t->has_airfield(0)) {
			const auto id = static_cast<int16_t>(t->get_building());
			if (MapBuilding* b = static_cast<MapBuilding*>(rules_state.airbase_list.object(id)))
				b->remove_airbase(rules_state, true);
		}
		if (t->has_radar(0))
			rules_state.scenario.map.remove_radar_tower(rules_state, x, y);
		if (t->has_outpost(0))
			rules_state.scenario.map.remove_outpost(rules_state, x, y);
	}
	if (job >= Job::plant_forest && job <= Job::clear_wetlands &&
	    static_cast<uint8_t>(t->is_landmark()))
		t->set_landmark(0);
	switch (job) {
	case Job::mine: case Job::irrigation: case Job::fortress: case Job::barricade: case Job::road:
	case Job::railroad: case Job::plant_forest: case Job::airfield: case Job::radar_tower: case Job::outpost:
		t->set_unknown_24(0);
		break;
	default:
		break;
	}
	if (job == Job::clear_damage && !t->has_pollution(0) && t->has_craters(0))
		removes |= craters_bit;
	t->clear_flags(rules_state, 0, removes, x, y);
	civ3::map::tile_at(rules_state, x, y)->set_flags_by(rules_state, 0, adds, x, y, u);

	// A forest's first harvest gives its shields to a city of the owner's
	// near that takes them.
	if (was_forest && static_cast<int32_t>(t->terrain_type()) != forest &&
	    !(t->get_features() & harvested_bit)) {
		Map* map = &rules_state.scenario.map;
		City* city = nullptr;
		for (int32_t k = 1; k < harvest_tiles; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t nx = civ3::map::wrap_coord(x + dx, map->width, map->wrap_flags & Map::wraps_x);
			const int32_t ny = civ3::map::wrap_coord(y + dy, map->height, map->wrap_flags & Map::wraps_y);
			if (!map->in_bounds(nx, ny)) continue;
			City* near = map::city_at(rules_state, nx, ny);
			if (near && near->owner == owner &&
			    static_cast<uint8_t>(near->can_take_outside_shields(rules_state, 0))) {
				city = near;
				break;
			}
		}
		const int32_t shields = rules_state.scenario.rules.forest_shields;
		if (city && shields > 0) {
			city->status |= outside_shields;
			const int32_t sum = rules_state.scenario.rules.forest_shields + city->shields;
			const auto order_cost = [&] { return city->order_cost(rules_state); };
			city->shields = sum < order_cost() ? sum : order_cost();
			if (owner == civ3::game::the_interface().screen_player()) {
				text_param(city->name.ptr());
				civ3::engine::text_param_int(0, static_cast<int32_t>(rules_state.scenario.rules.forest_shields));
				civ3::game::the_interface().map_message(x, y, ::source_literals::str_harvest_forest.ptr(), 1);
			}
		}
		t->set_flags(rules_state, features, harvested_bit, -1, -1);
	}
	redraw_if_seen(rules_state, u, x, y);
	civ3::the_unit_art().clear_worker_animation(u);
}

// The worker's player's new building at its place, then the worker gone.
void civ3::Unit::build_airfield(civ3::GameState& rules_state) {
	Unit* u = this;
	civ3::player(rules_state, u->owner)->add_airbase(rules_state, u->x, u->y, static_cast<int32_t>(none), true);
	redraw_if_seen(rules_state, u, u->x, u->y);
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

void civ3::Unit::build_radar_tower(civ3::GameState& rules_state) {
	Unit* u = this;
	civ3::player(rules_state, u->owner)->add_radar_tower(rules_state, u->x, u->y, static_cast<int32_t>(none));
	redraw_if_seen(rules_state, u, u->x, u->y);
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

void civ3::Unit::build_outpost(civ3::GameState& rules_state) {
	Unit* u = this;
	civ3::player(rules_state, u->owner)->add_outpost(rules_state, u->x, u->y, static_cast<int32_t>(none));
	redraw_if_seen(rules_state, u, u->x, u->y);
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

bool civ3::Player::has_resources_for_job(civ3::GameState& rules_state, int32_t job, int32_t x, int32_t y) {
	Player* p = this;
	if (job == Job::road) return true;
	IdList* cities = &rules_state.city_list;
	for (uint32_t k = 0; k < 2; ++k) {
		if (job_of(rules_state, job)->required_resources[k] == -1) continue;
		bool found = false;
		for (int32_t i = 0; !found && i <= cities->last; ++i) {
			City* city{static_cast<City*>(cities->object(i))};
			if (!city || int32_t{city->owner} != p->id) continue;
			found = static_cast<uint8_t>(rules_state.trade_net.tile_connected(rules_state, city, x, y)) &&
			        city->has_resource(rules_state, job_of(rules_state, job)->required_resources[k]);
		}
		if (!found) return false;
	}
	return true;
}

// The popup form is the game's, which the original looks up first.
bool civ3::Player::can_do_worker_job(civ3::GameState& rules_state, int32_t job, int32_t x, int32_t y, bool ask) {
	Player* p = this;
	civ3::game::Popup form(civ3::game::PopupKind::shared);
	const auto tile = [&] { return civ3::map::tile_at(rules_state, x, y); };
	const auto territory = [&] { return static_cast<uint8_t>(tile()->get_territory()); };
	const auto terrain = [&] { return civ3::scenario::terrain(rules_state, static_cast<int32_t>(tile()->terrain_type())); };
	switch (job) {
	case Job::airfield:
	case Job::outpost:
		if (territory() && int32_t{territory()} != p->id) return false;
		if (!(job == Job::airfield ? terrain()->allow_airfields : terrain()->allow_outposts)) return false;
		break;
	case Job::radar_tower:
		if (int32_t{territory()} != p->id || !terrain()->allow_radar_towers) return false;
		break;
	case Job::mine:
		if (!static_cast<uint32_t>(tile()->mining_bonus(rules_state))) return false;
		break;
	case Job::irrigation: {
		if (!tile()->irrigation_bonus(rules_state)) return false;
		if (rules_state.scenario.map.near_fresh_water(x, y, true))
			break;
		// Away from fresh water, a tech of the player's must carry it.
		const int32_t techs = rules_state.scenario.tech_count;
		bool known = false;
		for (int32_t t = 0; !known && t < techs; ++t)
			known = (rules_state.scenario.techs[t].flags & irrigation_anywhere) &&
			        (rules_state.game.per_tech_1[t] & civ3::bit(p->id));
		if (!known) return false;
		break;
	}
	case Job::road:
	case Job::railroad:
		if (!static_cast<uint32_t>(tile()->road_bonus(rules_state))) return false;
		break;
	case Job::clear_damage:
		if (!tile()->has_pollution_or_craters(0)) return false;
		break;
	case Job::fortress:
		if (!terrain()->allow_forts) return false;
		break;
	case Job::barricade:
		if (!terrain()->allow_forts || !tile()->has_fortress(0) ||
		    tile()->has_barricade(0))
			return false;
		break;
	default:
		break;
	}

	if (tile()->has_city()) return false;
	// The tech count itself, as an index, counts as one not known.
	const int32_t tech = job_of(rules_state, job)->required_tech;
	if (tech != -1 && (tech == rules_state.scenario.tech_count ||
	                   !(rules_state.game.per_tech_1[tech] & civ3::bit(p->id))))
		return false;
	const auto overlays = [&] { return tile()->get_overlays(0); };
	if (overlays() & map_job(rules_state, job)->adds) return false;
	const uint32_t needs = map_job(rules_state, job)->needs;
	if ((overlays() & needs) != needs) return false;
	if (map_job(rules_state, job)->changes_terrain != -1) {
		const uint8_t holder = territory();
		if (int32_t{holder} != p->id && holder != 0) return false;
		if (terrain()->worker_job != job) return false;
	}
	if (!p->has_resources_for_job(rules_state, job, x, y))
		return false;
	if (civ3::net::is_multiplayer() || !ask || civ3::game::the_interface().screen_player() != p->id) return true;

	// The screen player confirms the improvements the job replaces, each
	// job's that adds one of them, or a building by a colony.
	const auto confirmed = [&] {
		form.text(::source_literals::str_mimimi.ptr(), none, nullptr, 0);
		return static_cast<uint32_t>(form.show()) != 0;
	};
	const uint32_t removes = map_job(rules_state, job)->removes;
	if (const uint32_t replaced = overlays() & removes) {
		for (int32_t j = 0; j < WorkerJob::count; ++j) {
			if (!(map_job(rules_state, j)->adds & replaced)) continue;
			text_param(job_of(rules_state, j)->name.ptr());
			if (!confirmed()) return false;
		}
		return true;
	}
	if (!tile()->has_colony()) return true;
	if (job != Job::airfield && job != Job::radar_tower && job != Job::outpost) return true;
	const char* const label = rules_state.text_labels[static_cast<int32_t>(civ3::labels::colony / 4)];
	text_param(civ3::the_text_buffer().check_ptr(label));
	return confirmed();
}

void civ3::Tile::set_flags_by(civ3::GameState& rules_state, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit* u) {
	Tile* t = this;
	if (kind == 0) {
		if (mask & airfield_bit) u->build_airfield(rules_state);
		if (mask & outpost_bit) u->build_outpost(rules_state);
		if (mask & radar_bit) u->build_radar_tower(rules_state);
	}
	t->set_flags(rules_state, kind, mask, x, y);
}

// The corners' tiles by i: x + i / 2 - i % 2 and y + (i + 1) / 2 - 1. The
// original counts the base terrains in an array of 14 on its frame, which a
// base terrain of 14 or 15, of no TERR record, would run past.
int32_t civ3::Map::corner_base_terrains(int32_t x, int32_t y) {
	Map* m = this;
	int32_t counts[16] = {};
	for (int32_t i = 0; i < 4; ++i) {
		const int32_t cx = x + i / 2 - (i & 1), cy = y + (i + 1) / 2 - 1;
		int32_t base = coast;
		if (m->in_bounds(cx, cy)) {
			Tile* t = m->tile_xy(cx, cy);
			base = static_cast<int32_t>(t->base_terrain());
		}
		counts[static_cast<uint32_t>(base) & 15] += 1;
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
void civ3::Map::change_tile_terrain(civ3::GameState& rules_state, int32_t terrain, int32_t x, int32_t y) {
	Map* m = this;
	int32_t dx{};
	int32_t dy{};
	const int32_t old_base = tile_inline(rules_state, x, y)->base_terrain();
	const int32_t old_terrain = civ3::map::tile_at(rules_state, x, y)->terrain_type();
	tile_inline(rules_state, x, y)->set_terrain_at(rules_state, terrain, x, y);
	if (civ3::map::tile_at(rules_state, x, y)->base_terrain() == old_base) return;
	bool kept = true;
	for (int32_t k = 0; kept && k < 4; ++k)
		kept = m->corner_base_terrains(x + k / 2 - (k & 1), y + (k + 1) / 2 - 1) >= 4;
	if (!kept) {
		civ3::map::tile_at(rules_state, x, y)->set_terrain_at(rules_state, old_terrain, x, y);
		return;
	}
	const auto neighbours = [&](bool set) {
		for (int32_t k = 1; k < 9; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t nx = civ3::map::wrap_coord(dx + x, m->width, m->wrap_flags & Map::wraps_x);
			const int32_t ny = civ3::map::wrap_coord(dy + y, m->height, m->wrap_flags & Map::wraps_y);
			if (!m->in_bounds(nx, ny)) continue;
			Tile* neighbor = civ3::map::tile_at(rules_state, nx, ny);
			if (set) neighbor->set_flags(rules_state, features, redraw_bit, -1, -1);
			else neighbor->clear_flags(rules_state, features, redraw_bit, -1, -1);
		}
	};
	neighbours(true);
	m->fix_terrain(rules_state);
	neighbours(false);
}

