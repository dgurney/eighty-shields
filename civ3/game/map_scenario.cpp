// A scenario's map at a new game (docs/re/map.md, "A scenario's map"): its
// start locations, then what its records place once the game starts, and
// the tiles revealed. The code is the same in both releases but for the
// compilers' arrangement of it and the text label of the progress dialog.
//
// The start locations and what is placed draw on the game's own generator
// (Game::random, docs/re/rand.md), in the original's order. The records are
// the scenario's own (the global's), read again where the original reads
// them again. The debug strings that the original sends to
// OutputDebugStringA are still sent; its debug printf, an empty function,
// is not called. A local whose address is passed on (the new SLOC record,
// a city's name) stays at the original's place below the entry esp.

#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/new_game.h"
#include "civ3/game/random.h"
#include "civ3/game/sight.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(biq_city_has_building);
CIV3_RECOMPILED(city_recompute_cultural_level);
CIV3_RECOMPILED(window_shown);
CIV3_RECOMPILED(cursor_refresh);
CIV3_RECOMPILED(game_resize_continents);
CIV3_RECOMPILED(game_wonder_built);
CIV3_RECOMPILED(map_add_victory_location);
CIV3_RECOMPILED(map_alloc_resource_counts);
CIV3_RECOMPILED(map_refresh_tile);
CIV3_RECOMPILED(map_view_redraw_tiles);
CIV3_RECOMPILED(map_view_refresh);
CIV3_RECOMPILED(message_log_begin_progress);
CIV3_RECOMPILED(message_log_progress);
CIV3_RECOMPILED(mp_send_city);
CIV3_RECOMPILED(player_add_colony);
CIV3_RECOMPILED(player_recompute_auto_improvements);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(race_in_play);
CIV3_RECOMPILED(race_player);
CIV3_RECOMPILED(replay_add);
CIV3_RECOMPILED(request_redraw);
CIV3_RECOMPILED(scenario_add_start_location);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_RECOMPILED(trade_net_recompute_player_connections);
CIV3_RECOMPILED(trade_net_recompute_resources);
CIV3_RECOMPILED(trade_net_set_up);
CIV3_HAND_WRITTEN(biq_start_location_reset);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(scenario_resize_cities);
CIV3_HAND_WRITTEN(scenario_resize_colonies);
CIV3_HAND_WRITTEN(scenario_resize_start_locations);
CIV3_HAND_WRITTEN(scenario_resize_units);

namespace {

using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;
namespace globals = civ3::globals;
namespace map = civ3::map;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

// The records' owner_type: the barbarians', a civilization's, a player's,
// and for start locations anyone's.
constexpr int32_t owner_anyone = 0, owner_barbarians = 1, owner_civilization = 2, owner_player = 3;
// A player's civilization that the setup leaves to the start locations.
constexpr int32_t any_civilization = -2;
// The BLDG characteristics of a great and a small wonder, and the flags of
// a building that no city is given and of one a city is given as its
// production instead.
constexpr uint32_t great_wonder = 1u << 2, small_wonder = 1u << 3;
constexpr uint32_t not_given = 1u << 0, given_as_production = 1u << 19;
// The overlays that a scenario's colony, airfield, radar tower or outpost
// clears first.
constexpr uint32_t colony_overlays = Tile::airfield | Tile::radar | Tile::outpost;
// The camps' tribe where a camp has none.
constexpr int32_t no_tribe = 0x4b;
// The map view's and the message log's arguments: the progress dialog's
// steps and a step.
constexpr uint32_t replay_scenario_placed = 0xf;
// The map's slot that counts its landmasses (map_continent_count).
constexpr uint32_t continent_count_slot = 0x88;
constexpr int32_t player_count_max = static_cast<int32_t>(Player::count);
constexpr uint32_t idc_wait = 0x7f02;

uint8_t byte_at(const Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void set_byte(Cpu& c, uint32_t a) { rc::wr8(c.mem, a, 1); }
int32_t dword_at(const Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

// A player by its slot, which the records' owners give unchecked.
Player player_at(const Cpu& c, int32_t slot) {
	return {c, globals::players + u32(slot) * civ3::elem_size<Player>};
}
// The slot of a player's record's owner: the LEAD record's index, one past
// the barbarians, as the original's `owner >= 0 ? owner + 1 : owner`.
int32_t slot_of(int32_t owner) { return owner >= 0 ? owner + 1 : owner; }
// Whether the player in a slot is in the game: its id's bit of the game's
// players (a shift by the id's low five bits).
bool live(const Cpu& c, int32_t slot) {
	const uint32_t id = u32(player_at(c, slot).id());
	return (civ3::the_game(c).player_bits() & (1u << (id & 31))) != 0;
}
// A RACE record by its index, unchecked.
uint32_t civilization(const Cpu& c, int32_t index) {
	return civ3::the_scenario(c).civilizations().get() + u32(index) * civ3::elem_size<biq::Civilization>;
}
int32_t race_player(Cpu& c, uint32_t depth, uint32_t civ) {
	return static_cast<int32_t>(civ3::method_at(c, depth, civ3_race_player, civ));
}
bool race_in_play(Cpu& c, uint32_t depth, uint32_t civ) {
	return civ3::method_at(c, depth, civ3_race_in_play, civ) != 0;
}

// A tile's place by its index (the index's low word): its row by `idiv` of
// the half width, and twice the remainder plus the row's parity.
struct Place {
	int32_t x, y;
};
Place place_of(Cpu& c, const Map& map, int32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = static_cast<int32_t>(u32(index) & 0xffff);
	const int32_t y = i / half;
	return {plus(y & 1, (i % half) * 2), y};
}
uint32_t word(int32_t v) { return u32(v) & 0xffff; }

// The start locations, the map's 32 dwords from 0x16c, by address, as the
// original reaches past them for an owner of -1 or less.
Field<int32_t> start_location(const Map& map, int32_t slot) {
	return {map.mem, map.addr + uint32_t{offsetof(Map::Layout, start_locations)} + u32(slot) * 4};
}

void progress(Cpu& c, uint32_t depth, const Map& map) { civ3::virtual_at(c, depth, map.addr, map::progress_slot); }
void log_step(Cpu& c, uint32_t depth) {
	civ3::method_at(c, depth, civ3_message_log_progress, globals::message_log, {1, 0});
}
void debug(Cpu& c, uint32_t depth, uint32_t text) {
	civ3::import_at(c, depth, civ3::imports::OutputDebugStringA, {text});
}

// The busy cursor over a step, and the progress dialog of `steps` started
// where no busy cursor was up; as the original inlines it.
struct BusyCursor {
	Cpu& c;
	uint32_t depth;
	uint32_t saved = 0;
	bool started = false;

	BusyCursor(Cpu& c, uint32_t depth, uint32_t steps) : c(c), depth(depth) {
		saved = civ3::import_at(c, depth, civ3::imports::GetCursor);
		civ3::import_at(c, depth, civ3::imports::SetCursor,
		                {civ3::import_at(c, depth, civ3::imports::LoadCursorA, {0, idc_wait})});
		started = Field<uint8_t>(c.mem, globals::cursor_busy_flag) == 0;
		if (started) civ3::method_at(c, depth, civ3_message_log_begin_progress, globals::message_log, {steps, 1, 0});
	}
	void end() {
		if (started) {
			Field<uint8_t> busy{c.mem, globals::cursor_busy_flag};
			if (busy || civ3::method_at(c, depth, civ3_window_shown, globals::cursor_object) != 0) {
				civ3::import_at(c, depth, civ3::imports::SetCursor, {Field<uint32_t>(c.mem, globals::cursor_handle)});
				busy = 0;
			}
			civ3::method_at(c, depth, civ3_cursor_refresh, globals::cursor_object);
		}
		civ3::import_at(c, depth, civ3::imports::SetCursor, {saved});
	}
};

// An array of `count` blocks from operator new (unchecked, as the
// original's), and a shuffle of its indices on the game's generator: each
// in turn swapped with one drawn of the count, which is read again at each.
uint32_t new_order(Cpu& c, uint32_t depth, const Field<int32_t>& count) {
	const uint32_t order = civ3::direct_at<civ3::crt::operator_new>(c, depth, u32(count) * 4).addr;
	for (int32_t i = 0; i < count; ++i) rc::wr32(c.mem, order + u32(i) * 4, u32(i));
	return order;
}
void shuffle(Cpu& c, uint32_t depth, uint32_t order, const Field<int32_t>& count) {
	const civ3::Random rng = civ3::the_game(c).random();
	for (int32_t i = 0; i < count; ++i) {
		const int32_t j = civ3::direct_at<civ3::random::draw>(c, depth, rng, u32(count)) & 0xffff;
		if (j == i) continue;
		const uint32_t a = rc::rd32(c.mem, order + u32(i) * 4), b = rc::rd32(c.mem, order + u32(j) * 4);
		rc::wr32(c.mem, order + u32(i) * 4, b);
		rc::wr32(c.mem, order + u32(j) * 4, a);
	}
}
int32_t order_at(const Cpu& c, uint32_t order, int32_t i) { return dword_at(c, order + u32(i) * 4); }

} // namespace

namespace civ3::map {

void set_up_scenario(Cpu& c, Map map, int32_t player_count, gaddr<int32_t> player_civs) {
	constexpr uint32_t depth = 0;
	BusyCursor cursor(c, depth, 0xf);
	direct_at<finalize_settings>(c, depth, map);
	progress(c, depth, map);
	method_at(c, depth, civ3_map_alloc_resource_counts, map.addr);
	progress(c, depth, map);
	direct_at<place_scenario_start_locations>(c, depth, map, player_count, player_civs);
	direct_at<mark_chokepoints>(c, depth, map);
	progress(c, depth, map);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(c, map, i, "map_set_up_scenario");
		method_at(c, depth, civ3_map_refresh_tile, map.addr, {word(p.x), word(p.y)});
	}
	progress(c, depth, map);
	call_at(c, depth, civ3_request_redraw);
	const uint32_t landmasses = virtual_at(c, depth, map.addr, continent_count_slot);
	method_at(c, depth, civ3_game_resize_continents, globals::game, {landmasses});
	progress(c, depth, map);
	method_at(c, depth, civ3_trade_net_set_up, globals::trade_net);
	progress(c, depth, map);
	cursor.end();
}

// Three passes over the records in the shuffled order, each while fewer
// than `player_count` and the records' count are placed; a record placed,
// or whose slot or civilization is taken, is not looked at again. The
// player's own records (kind 3) take its slot, owner + 1 (an owner of -1
// or less reaches below the 32 slots, as the original's); a
// civilization's (2) the first free slot of a player of that civilization;
// then anyone's (0), or a civilization's not yet placed for a player of any
// civilization (-2), who becomes of that one, the first free slot.
void place_scenario_start_locations(Cpu& c, Map map, int32_t player_count, gaddr<int32_t> player_civs) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	const Field<int32_t> count = s.start_location_count();
	if (count == 0) direct_at<scenario::start_locations_from_tiles>(c, depth, s);
	progress(c, depth, map);
	const auto fresh_block = [&](uint32_t bytes, const Field<int32_t>& again) {
		const uint32_t block = direct_at<crt::operator_new>(c, depth, bytes).addr;
		for (uint32_t k = 0; k < u32(again); ++k) rc::wr8(c.mem, block + k, 0);
		return block;
	};
	uint32_t civ_used = 0, used = 0, order = 0;
	if (s.civilization_count() != 0) civ_used = fresh_block(u32(s.civilization_count()), s.civilization_count());
	if (count != 0) used = fresh_block(u32(count), count);
	if (count != 0) order = direct_at<crt::operator_new>(c, depth, u32(count) * 4).addr;
	for (int32_t i = 0; i < count; ++i) rc::wr32(c.mem, order + u32(i) * 4, u32(i));
	for (int32_t k = 0; k < 32; ++k) start_location(map, k) = -1;
	progress(c, depth, map);
	shuffle(c, depth, order, count);
	progress(c, depth, map);

	const auto record = [&](int32_t i) {
		return biq::StartLocation(c, s.start_locations().get() + u32(order_at(c, order, i)) * elem_size<biq::StartLocation>);
	};
	const auto index_of = [&](const biq::StartLocation& r) {
		const uint32_t index = u32(map.width() >> 1) * u32(r.y()) + ((u32(r.x()) & 0xffff) >> 1);
		return static_cast<int32_t>(index & 0xffff);
	};
	const auto civ_of = [&](int32_t p) { return Field<int32_t>(c.mem, player_civs.addr + u32(p) * 4); };
	const auto is_used = [&](int32_t i) { return byte_at(c, used + u32(order_at(c, order, i))) != 0; };
	const auto mark_used = [&](int32_t i) { set_byte(c, used + u32(order_at(c, order, i))); };
	int32_t placed = 0;
	const auto open = [&] { return placed < player_count && placed < count; };

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		const biq::StartLocation r = record(i);
		if (r.owner_type() != owner_player || r.owner() >= player_count) continue;
		const int32_t slot = slot_of(r.owner());
		if (start_location(map, slot) == -1) {
			start_location(map, slot) = index_of(r);
			++placed;
			const int32_t civ = civ_of(record(i).owner());
			if (civ > -1) set_byte(c, civ_used + u32(civ));
		}
		mark_used(i);
	}
	progress(c, depth, map);

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		if (record(i).owner_type() != owner_civilization) continue;
		if (byte_at(c, civ_used + u32(record(i).owner()))) {
			mark_used(i);
			continue;
		}
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1 && civ_of(p) == record(i).owner()) {
				start_location(map, slot_of(p)) = index_of(record(i));
				++placed;
				set_byte(c, civ_used + u32(civ_of(p).get()));
				mark_used(i);
			}
			if (is_used(i)) break;
		}
	}
	progress(c, depth, map);

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1) {
				const biq::StartLocation r = record(i);
				if (r.owner_type() == owner_anyone ||
				    (civ_of(p) == any_civilization && byte_at(c, civ_used + u32(r.owner())) == 0)) {
					start_location(map, slot_of(p)) = index_of(r);
					++placed;
					mark_used(i);
					if (record(i).owner_type() == owner_civilization) civ_of(p) = record(i).owner();
					if (civ_of(p) > -1) set_byte(c, civ_used + u32(civ_of(p).get()));
				}
			}
			if (is_used(i)) break;
		}
	}
	progress(c, depth, map);

	if (civ_used) direct_at<crt::operator_delete>(c, depth, gaddr<void>(civ_used));
	if (used) direct_at<crt::operator_delete>(c, depth, gaddr<void>(used));
	if (order) direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));
	progress(c, depth, map);
	if (placed < player_count) {
		const int32_t seed = direct_at<random::draw>(c, depth, the_game(c).random(), 0xffff) & 0xffff;
		direct_at<place_start_locations>(c, depth, map, false, seed, -1, false, 0);
	}
	progress(c, depth, map);
}

void place_scenario_things(Cpu& c, Map map) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	map.unknown_210() = 1;
	BusyCursor cursor(c, depth, 8);
	Field<uint8_t>(c.mem, globals::temp_str) = 0;
	const uint32_t label =
		Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + labels::configuring_scenario);
	copy_str(c, globals::temp_str, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
	method_at(c, depth, civ3_message_log_progress, globals::message_log, {0, globals::temp_str});
	direct_at<place_scenario_camps>(c, depth, map);
	log_step(c, depth);
	if (s.colony_count() != 0) {
		debug(c, depth, globals::str_placing_colonies);
		direct_at<place_scenario_colonies>(c, depth, map);
	}
	log_step(c, depth);
	if (s.city_count() != 0) {
		debug(c, depth, globals::str_placing_cities);
		direct_at<place_scenario_cities>(c, depth, map);
	}
	log_step(c, depth);
	if (s.unit_count() != 0) {
		debug(c, depth, globals::str_placing_units);
		direct_at<place_scenario_units>(c, depth, map);
	}
	log_step(c, depth);
	method_at(c, depth, civ3_scenario_resize_start_locations, s.addr, {0});
	method_at(c, depth, civ3_scenario_resize_cities, s.addr, {0});
	method_at(c, depth, civ3_scenario_resize_units, s.addr, {0});
	method_at(c, depth, civ3_scenario_resize_colonies, s.addr, {0});
	log_step(c, depth);
	debug(c, depth, globals::str_building_trade_network);
	// The players but the barbarians.
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(c, k)) method_at(c, depth, civ3_player_recompute_auto_improvements, player_at(c, k).addr);
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(c, k))
			method_at(c, depth, civ3_trade_net_recompute_player_connections, globals::trade_net, {u32(k), 0, 0, ~0u});
	method_at(c, depth, civ3_trade_net_recompute_resources, globals::trade_net, {1});
	log_step(c, depth);
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i)
		if (const uint32_t city = cities.object(i)) virtual_at(c, depth, city, City::ai_set_production, {1});
	log_step(c, depth);
	cursor.end();
	map.unknown_210() = 0;
}

// A camp's tile tells its tribe (get_barbarian_tribe's word) and the
// victory point its victory location's id (get_unknown_22's); a victory
// location of the list with that id at the tile's place, by the words of
// its x and y, leaves it alone, else the tile's id is cleared and a new
// victory location made on the game's map.
void place_scenario_camps(Cpu& c, Map map) {
	constexpr uint32_t depth = 0;
	debug(c, depth, globals::str_setting_up_tile_objects);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct_at<tile_unchecked>(c, depth, map, i);
		if (static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_camp, {0}))) {
			if (static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_barbarian_tribe)) == -1)
				virtual_at(c, depth, t.addr, Tile::set_barbarian_tribe, {u32(no_tribe)});
			const Place p = place_of(c, map, i, "map_place_scenario_camps");
			const int32_t tribe = static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_barbarian_tribe));
			direct_at<players::place_camp_units>(c, depth, player_at(c, 0), tribe, static_cast<int32_t>(word(p.x)),
			                                     static_cast<int32_t>(word(p.y)));
		}
		if (!static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_unknown_22))) continue;
		const Place p = place_of(c, map, i, "map_place_scenario_camps");
		const int32_t id = static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_unknown_22));
		const MapBuilding there(c, IdList(c, globals::victory_location_list).object(id));
		if (there && static_cast<int16_t>(there.x()) == static_cast<int32_t>(word(p.x)) &&
		    static_cast<int16_t>(there.y()) == static_cast<int32_t>(word(p.y)))
			continue;
		virtual_at(c, depth, t.addr, Tile::set_unknown_22, {~0u});
		method_at(c, depth, civ3_map_add_victory_location, globals::map, {word(p.x), word(p.y), ~0u});
		debug(c, depth, globals::str_place_victory_point);
	}
}

void place_scenario_colonies(Cpu& c, Map map) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	const Field<int32_t> count = s.colony_count();
	const uint32_t order = new_order(c, depth, count);
	shuffle(c, depth, order, count);
	for (int32_t k = 0; k < count; ++k) {
		const biq::Colony r(c, s.colonies().get() + u32(order_at(c, order, k)) * elem_size<biq::Colony>);
		if (r.owner_type() == owner_civilization) {
			const int32_t player = race_player(c, depth, civilization(c, r.owner()));
			if (race_in_play(c, depth, civilization(c, r.owner())))
				direct_at<place_scenario_colony>(c, depth, map, player, r);
		} else if (r.owner_type() == owner_player) {
			const int32_t slot = slot_of(r.owner());
			if (live(c, slot)) direct_at<place_scenario_colony>(c, depth, map, slot, r);
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));
}

void place_scenario_colony(Cpu& c, Map map, int32_t player, biq::Colony record) {
	constexpr uint32_t depth = 0;
	const Tile t =
		direct_at<tile_xy>(c, depth, map, static_cast<int32_t>(word(record.x())), static_cast<int32_t>(word(record.y())));
	virtual_at(c, depth, t.addr, Tile::clear_flags, {Tile::overlays, colony_overlays, ~0u, ~0u});
	const Player p = player_at(c, player);
	const int32_t x = record.x(), y = record.y();
	switch (u32(record.improvement())) {
	case 0: method_at(c, depth, civ3_player_add_colony, p.addr, {u32(x), u32(y), ~0u, 0}); break;
	case 1: direct_at<buildings::add_airbase>(c, depth, p, x, y, -1, false); break;
	case 2: direct_at<buildings::add_radar_tower>(c, depth, p, x, y, -1); break;
	case 3: direct_at<buildings::add_outpost>(c, depth, p, x, y, -1); break;
	default: break;
	}
}

// The cities' buildings: each great or small wonder, and each building that
// BLDG's flag 0 marks (one no city is given by its own record), goes to
// the cities whose records have it, in an order drawn anew for each, the
// civilizations' cities first for a wonder and the players' first for the
// others, a great wonder until it is built and a small one but where its
// player has it already.
void place_scenario_cities(Cpu& c, Map map) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	const Field<int32_t> count = s.city_count();
	const auto record = [&](int32_t k) { return biq::City(c, s.cities().get() + u32(k) * elem_size<biq::City>); };
	for (const bool automatic : {false, true}) {
		for (int32_t k = 0; k < count; ++k) {
			const biq::City r = record(k);
			if ((r.use_auto_name() != 0) != automatic) continue;
			if (r.owner_type() == owner_civilization) {
				const int32_t player = race_player(c, depth, civilization(c, r.owner()));
				const int32_t civ = r.owner();
				if (race_in_play(c, depth, civilization(c, civ)))
					direct_at<place_scenario_city>(c, depth, map, player, civ, r);
			} else if (r.owner_type() == owner_player) {
				const int32_t slot = slot_of(r.owner());
				if (live(c, slot)) direct_at<place_scenario_city>(c, depth, map, slot, player_at(c, slot).race(), r);
			}
		}
	}
	method_at(c, depth, civ3_replay_add, globals::replay, {replay_scenario_placed, 0, 0, 0, 0, 0});

	const uint32_t order = new_order(c, depth, count);
	for (int32_t b = 0; b < s.building_count(); ++b) {
		const auto building = [&] { return biq::Building(c, s.buildings().get() + u32(b) * elem_size<biq::Building>); };
		const auto wonder = [&] { return (building().characteristics() & (great_wonder | small_wonder)) != 0; };
		if (!wonder() && !(building().flags() & not_given)) continue;
		shuffle(c, depth, order, count);
		for (int32_t e = 0; e < plus(count, count); ++e) {
			if ((building().characteristics() & great_wonder) &&
			    static_cast<uint8_t>(method_at(c, depth, civ3_game_wonder_built, globals::game, {u32(b)})))
				break;
			const bool first_round = e < count;
			const biq::City r = record(order_at(c, order, first_round ? e : e - count));
			const int32_t wanted = first_round == wonder() ? owner_civilization : owner_player;
			if (r.owner_type() != wanted) continue;
			const int32_t player = r.owner_type() == owner_civilization
			                           ? race_player(c, depth, civilization(c, r.owner()))
			                           : slot_of(r.owner());
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_biq_city_has_building, r.addr, {u32(b)}))) continue;
			const City city = direct_at<city_at>(c, depth, r.x(), r.y());
			if (!city) continue;
			if ((building().characteristics() & small_wonder) &&
			    dword_at(c, player_at(c, player).unknown_15e8().get() + u32(b) * 4) != -1)
				continue;
			direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 1, 1);
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));

	log_step(c, depth);
	for (int32_t k = 0; k < count; ++k) {
		const City city = direct_at<city_at>(c, depth, record(k).x(), record(k).y());
		if (!city) continue;
		method_at(c, depth, civ3_city_recompute_cultural_level, city.addr, {0, 1, 1});
		method_at(c, depth, civ3_map_view_refresh, globals::map_view,
		          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(city.unknown_5c())});
	}
	log_step(c, depth);
	direct_at<territory::recompute_borders>(c, depth, map);
	for (int32_t k = 0; k < count; ++k) {
		const City city = direct_at<city_at>(c, depth, record(k).x(), record(k).y());
		if (!city) continue;
		virtual_at(c, depth, city.addr, City::method_38, {1});
		method_at(c, depth, civ3_map_view_refresh, globals::map_view,
		          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(city.unknown_5c())});
	}
	method_at(c, depth, civ3_replay_add, globals::replay, {replay_scenario_placed, 0, 0, 0, 0, 0});
}

// The name, for a record named automatically, is the player's next, in a
// buffer 0x18 below the entry esp in both releases. The city's culture for
// its owner is the record's, at least 0, and the player's total gains it,
// at least 0 after.
void place_scenario_city(Cpu& c, Map, int32_t player, int32_t civ, biq::City record) {
	constexpr uint32_t depth = 0x18;
	const uint32_t name = c.esp - depth;
	const Player p = player_at(c, player);
	if (record.use_auto_name()) direct_at<players::next_city_name>(c, depth, p, gaddr<char>(name), City(c, 0));
	const uint32_t chosen = record.use_auto_name() ? name : record.addr + uint32_t{offsetof(biq::City::Layout, name)};
	const City city =
		direct_at<players::create_city>(c, depth, p, record.x(), record.y(), civ, -1, gaddr<const char>(chosen), false);
	if (!city) return;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
		method_at(c, depth, civ3_mp_send_city, globals::mp_object, {u32(city.id()), 0});
	if (record.size() > 1) direct_at<cities::add_population>(c, depth, city, record.size() - 1, -1);
	const int32_t culture = record.culture();
	city.culture()[city.owner()] = culture > 0 ? culture : 0;
	Field<int32_t> total = p.culture().total();
	total += record.culture();
	if (total < 0) total = 0;
	for (int32_t i = 0; i < record.building_count(); ++i) {
		const int32_t b = dword_at(c, record.buildings().get() + u32(i) * 4);
		if (b == -1) continue;
		const biq::Building building(c, the_scenario(c).buildings().get() + u32(b) * elem_size<biq::Building>);
		if (building.characteristics() & (great_wonder | small_wonder)) continue;
		const uint32_t flags = building.flags();
		if (flags & not_given) continue;
		if (flags & given_as_production) direct_at<cities::set_production>(c, depth, city, 1, b, 0);
		else direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 1, 1);
	}
	virtual_at(c, depth, city.addr, City::ai_set_production, {1});
}

void place_scenario_units(Cpu& c, Map map) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	const Field<int32_t> count = s.unit_count();
	const uint32_t order = new_order(c, depth, count);
	shuffle(c, depth, order, count);
	for (int32_t k = 0; k < count; ++k) {
		const biq::Unit r(c, s.units().get() + u32(order_at(c, order, k)) * elem_size<biq::Unit>);
		if (r.owner_type() == owner_barbarians) {
			if (live(c, 0) && race_in_play(c, depth, civilization(c, 0)))
				direct_at<place_scenario_unit>(c, depth, map, 0, r);
		} else if (r.owner_type() == owner_civilization) {
			const int32_t player = race_player(c, depth, civilization(c, r.owner()));
			if (race_in_play(c, depth, civilization(c, r.owner())))
				direct_at<place_scenario_unit>(c, depth, map, player, r);
		} else if (r.owner_type() == owner_player) {
			const int32_t slot = slot_of(r.owner());
			if (live(c, slot)) direct_at<place_scenario_unit>(c, depth, map, slot, r);
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));
}

// The type: the record's (its civilization's king for use_civ_king, written
// to the record), none for -1. Without a strategy, a draw among the type
// and the PRTO records from it on that are a strategy of it (base_type),
// the type itself for 0, the n-th of those for n; with one, the type where
// it has that strategy's bit (a shift by its low five bits), else the
// first of those records with the bit; none where none is.
void place_scenario_unit(Cpu& c, Map, int32_t player, biq::Unit record) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario(c);
	const Player p = player_at(c, player);
	if (record.use_civ_king())
		record.unit_type() = biq::Civilization(c, civilization(c, p.race())).king_unit().get();
	const int32_t base = record.unit_type();
	if (base == -1) return;
	const auto type_at = [&](int32_t t) {
		return biq::UnitType(c, s.unit_types().get() + u32(t) * elem_size<biq::UnitType>);
	};
	int32_t type = base;
	if (record.ai_strategy() == -1) {
		int32_t choices = 1;
		for (int32_t t = base; t < s.unit_type_count(); ++t)
			if (type_at(t).base_type() == base) ++choices;
		int32_t n = direct_at<random::draw>(c, depth, the_game(c).random(), u32(choices)) & 0xffff;
		const int32_t kind = record.unit_type();
		type = kind;
		if (n != 0) {
			--n;
			while (type < s.unit_type_count()) {
				if (type_at(type).base_type() == kind) {
					if (n == 0) break;
					--n;
				}
				++type;
			}
		}
	} else {
		const uint32_t bit = 1u << (u32(record.ai_strategy()) & 31);
		if (type < s.unit_type_count() && !(type_at(type).ai_strategies() & bit)) {
			while (type < s.unit_type_count() &&
			       !(type_at(type).base_type() == base && (type_at(type).ai_strategies() & bit)))
				++type;
		}
	}
	if (type >= s.unit_type_count()) return;
	const int32_t tribe = record.owner_type() == owner_barbarians ? int32_t{record.owner()} : -1;
	const uint32_t unit = method_at(c, depth, civ3_player_spawn_unit, p.addr,
	                                {u32(type), u32(record.x()), u32(record.y()), u32(tribe), ~0u, 0, 0, ~0u});
	if (!unit) return;
	const Unit u(c, unit);
	if (!record.custom_name().get().empty())
		copy_str(c, u.addr + uint32_t{offsetof(Unit::Layout, name)},
		         record.addr + uint32_t{offsetof(biq::Unit::Layout, custom_name)});
	u.experience() = record.experience();
}

// The shift by the player's id is by its low five bits; the map's tile at
// an index outside it is the dummy tile.
void reveal(Cpu& c, Map map, bool all) {
	constexpr uint32_t depth = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct_at<tile>(c, depth, map, i);
		if (!all && !static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_feature_15))) continue;
		const Place p = place_of(c, map, i, "map_reveal");
		for (int32_t k = 0; k < player_count_max; ++k)
			if (live(c, k))
				direct_at<players::reveal_tile>(c, depth, player_at(c, k), static_cast<int32_t>(word(p.x)),
				                                static_cast<int32_t>(word(p.y)));
	}
	method_at(c, depth, civ3_map_view_redraw_tiles, globals::map_view, {1});
}

} // namespace civ3::map

namespace civ3::scenario {

// The new record is 0x1c below the entry esp in both releases, reset once
// and given anyone's owner and the tile's place for each tile; the old
// records are destroyed and freed as the resizes do. The tiles are the
// game's map's, unchecked.
void start_locations_from_tiles(Cpu& c, Scenario s) {
	constexpr uint32_t depth = 0x1c;
	const biq::StartLocation r(c, c.esp - depth);
	method_at(c, depth, civ3_biq_start_location_reset, r.addr);
	if (const uint32_t old = s.start_locations().get()) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(old), elem_size<biq::StartLocation>,
		                                              dword_at(c, old - 4), entries::biq_record_destruct);
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(old - 4));
	}
	s.start_locations() = nullptr;
	s.start_location_count() = 0;
	const Map map = the_map(c);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = *map.tiles()[u32(i)];
		if (!static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_feature_19))) continue;
		r.owner_type() = 0;
		r.owner() = 0;
		const Place p = place_of(c, map, i, "scenario_start_locations_from_tiles");
		r.x() = static_cast<int32_t>(word(p.x));
		r.y() = static_cast<int32_t>(word(p.y));
		method_at(c, depth, civ3_scenario_add_start_location, s.addr, {r.addr});
	}
}

} // namespace civ3::scenario

namespace civ3::players {

// The tribe's byte of the game's at 0x70 is set by the tribe unchecked; the
// units are of the scenario's basic barbarian type, read for each.
void place_camp_units(Cpu& c, Player p, int32_t tribe, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0;
	set_byte(c, the_game(c).addr + uint32_t{offsetof(Game::Layout, unknown_070)} + u32(tribe));
	for (int k = 0; k < 2; ++k) {
		const uint32_t type = Field<uint32_t>(c.mem, globals::scenario_basic_barbarian);
		const uint32_t unit =
			method_at(c, depth, civ3_player_spawn_unit, p.addr, {type, u32(x), u32(y), u32(tribe), ~0u, 0, 0, ~0u});
		if (unit) Unit(c, unit).experience() = 0;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(map_set_up_scenario, civ3::map::set_up_scenario);
CIV3_ADAPTER(map_place_scenario_start_locations, civ3::map::place_scenario_start_locations);
CIV3_ADAPTER(map_place_scenario_things, civ3::map::place_scenario_things);
CIV3_ADAPTER(map_place_scenario_camps, civ3::map::place_scenario_camps);
CIV3_ADAPTER(map_place_scenario_colonies, civ3::map::place_scenario_colonies);
CIV3_ADAPTER(map_place_scenario_colony, civ3::map::place_scenario_colony);
CIV3_ADAPTER(map_place_scenario_cities, civ3::map::place_scenario_cities);
CIV3_ADAPTER(map_place_scenario_city, civ3::map::place_scenario_city);
CIV3_ADAPTER(map_place_scenario_units, civ3::map::place_scenario_units);
CIV3_ADAPTER(map_place_scenario_unit, civ3::map::place_scenario_unit);
CIV3_ADAPTER(map_reveal, civ3::map::reveal);
CIV3_ADAPTER(scenario_start_locations_from_tiles, civ3::scenario::start_locations_from_tiles);
CIV3_ADAPTER(player_place_camp_units, civ3::players::place_camp_units);
