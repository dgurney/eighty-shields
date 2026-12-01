// A scenario's map at a new game: its
// start locations, then what its records place once the game starts, and
// the tiles revealed.
//
// The start locations and what is placed draw on the game's own generator
// (Game::random), in the original's order. The records are
// the scenario's own (the global's), read again where the original reads
// them again. The debug strings that the original sends to
// OutputDebugStringA are still sent; its debug printf, an empty function,
// is not called. A local whose address is passed on (the new SLOC record,
// a city's name) stays at the original's place below the entry esp.

#include "civ3/game/biq/map_objects.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/game/replay.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/map.h"
#include "civ3/game/map_sight.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/interface.h"
#include "civ3/exe_names.h"
#include "platform/process.h"
#include "platform/input.h"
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
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_place_victory_point, "\tPlace victory point location...\n");
CIV3_STRING(str_placing_cities, "Placing cities...\n");
CIV3_STRING(str_placing_colonies, "Placing colonies...\n");
CIV3_STRING(str_placing_units, "Placing units...\n");
CIV3_STRING(str_setting_up_tile_objects, "Setting up tile objects...\n");

} // namespace source_literals
} // namespace

namespace {

using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
namespace biq = civ3::biq;
namespace map = civ3::map;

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
constexpr int32_t player_count_max = static_cast<int32_t>(Player::count);
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;

// A player by its slot, which the records' owners give unchecked.
// The slot of a player's record's owner: the LEAD record's index, one past
// the barbarians, as the original's `owner >= 0 ? owner + 1 : owner`.
int32_t slot_of(int32_t owner) { return owner >= 0 ? owner + 1 : owner; }
// Whether the player in a slot is in the game: its id's bit of the game's
// players (a shift by the id's low five bits).
bool live(civ3::GameState& rules_state, int32_t slot) {
	const uint32_t id = static_cast<uint32_t>(civ3::player(rules_state, slot)->id);
	return (rules_state.game.player_bits & (1u << (id & 31))) != 0;
}
// A RACE record by its index, unchecked.
int32_t race_player(civ3::GameState& rules_state, civ3::biq::Civilization* civ) {
	return civ->player(rules_state);
}
bool race_in_play(civ3::GameState& rules_state, civ3::biq::Civilization* civ) {
	return civ->in_play(rules_state) != 0;
}

// A tile's place by its index (the index's low word): its row by `idiv` of
// the half width, and twice the remainder plus the row's parity.
using Place = civ3::map::TileCoords;
// The start locations, the map's 32 dwords from 0x16c, by address, as the
// original reaches past them for an owner of -1 or less.
int32_t& start_location(Map* map, int32_t slot) {
	return map->start_locations[slot];
}

void log_step() {
	civ3::game::the_interface().progress(1, nullptr);
}
void debug(const char* text) {
	platform::process::debug_output(civ3::host_text(text));
}

// The busy cursor over a step, and the progress dialog of `steps` started
// where no busy cursor was up; as the original inlines it.
struct BusyCursor {
		uint32_t depth;
	platform::input::SystemCursor saved = platform::input::SystemCursor::none;
	bool started = false;

	BusyCursor(uint32_t depth, uint32_t steps) : depth(depth) {
		saved = platform::input::cursor();
		platform::input::set_cursor(idc_wait);
		started = !civ3::game::the_interface().busy();
		if (started) civ3::game::the_interface().progress_begin(steps);
	}
	void end() {
		if (started) civ3::game::the_interface().end_busy();
		platform::input::set_cursor(saved);
	}
};

// An array of `count` blocks from operator new (unchecked, as the
// original's), and a shuffle of its indices on the game's generator: each
// in turn swapped with one drawn of the count, which is read again at each.
int32_t* new_order(int32_t& count) {
	int32_t* const order = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(count) * 4));
	for (int32_t i = 0; i < count; ++i) order[i] = i;
	return order;
}
void shuffle(civ3::GameState& rules_state, int32_t* order, int32_t& count) {
	civ3::Random* rng = &rules_state.game.random;
	for (int32_t i = 0; i < count; ++i) {
		const int32_t j = rng->draw(static_cast<uint32_t>(count)) & 0xffff;
		if (j == i) continue;
		std::swap(order[i], order[j]);
	}
}
int32_t order_at(int32_t* order, int32_t i) { return order[i]; }

} // namespace

void civ3::Map::set_up_scenario(civ3::GameState& rules_state, int32_t player_count, int32_t* player_civs) {
	Map* map = this;
	constexpr uint32_t depth = 0;
	BusyCursor cursor(depth, 0xf);
	map->finalize_settings();
	map->progress();
	map->alloc_resource_counts(rules_state);
	map->progress();
	map->place_scenario_start_locations(rules_state, player_count, player_civs);
	map->mark_chokepoints(rules_state);
	map->progress();
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const Place p = map->tile_coords(i, "map_set_up_scenario");
		map->refresh_tile(rules_state, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
	}
	map->progress();
	civ3::game::the_interface().redraw_screen();
	const uint32_t landmasses = map->continent_count();
	rules_state.game.resize_continents(static_cast<int32_t>(landmasses));
	map->progress();
	rules_state.trade_net.set_up(rules_state);
	map->progress();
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
void civ3::Map::place_scenario_start_locations(civ3::GameState& rules_state, int32_t player_count, int32_t* player_civs) {
	Map* map = this;
	Scenario* s = &rules_state.scenario;
	int32_t& count = s->start_location_count;
	if (count == 0) s->start_locations_from_tiles(rules_state);
	map->progress();
	const auto fresh_block = [&](uint32_t bytes, int32_t& again) {
		uint8_t* const block = static_cast<uint8_t*>(crt::operator_new(bytes));
		for (uint32_t k = 0; k < static_cast<uint32_t>(again); ++k) block[k] = 0;
		return block;
	};
	uint8_t* civ_used = nullptr, *used = nullptr;
	int32_t* order = nullptr;
	if (s->civilization_count != 0) civ_used = fresh_block(static_cast<uint32_t>(s->civilization_count), s->civilization_count);
	if (count != 0) used = fresh_block(static_cast<uint32_t>(count), count);
	if (count != 0) order = static_cast<int32_t*>(crt::operator_new(static_cast<uint32_t>(count) * 4));
	for (int32_t i = 0; i < count; ++i) order[i] = i;
	for (int32_t k = 0; k < 32; ++k) start_location(map, k) = -1;
	map->progress();
	shuffle(rules_state, order, count);
	map->progress();

	const auto record = [&](int32_t i) -> auto& {
		return s->start_locations[order_at(order, i)];
	};
	const auto index_of = [&](biq::StartLocation* r) {
		const uint32_t index = static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(r->y) + ((static_cast<uint32_t>(r->x) & 0xffff) >> 1);
		return static_cast<int32_t>(index & 0xffff);
	};
	const auto civ_of = [&](int32_t p) -> decltype(auto) { return player_civs[p]; };
	const auto is_used = [&](int32_t i) { return used[order_at(order, i)] != 0; };
	const auto mark_used = [&](int32_t i) { used[order_at(order, i)] = 1; };
	int32_t placed = 0;
	const auto open = [&] { return placed < player_count && placed < count; };

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		biq::StartLocation* r = &record(i);
		if (r->owner_type != owner_player || r->owner >= player_count) continue;
		const int32_t slot = slot_of(r->owner);
		if (start_location(map, slot) == -1) {
			start_location(map, slot) = index_of(r);
			++placed;
			const int32_t civ = civ_of(record(i).owner);
			if (civ > -1) civ_used[civ] = 1;
		}
		mark_used(i);
	}
	map->progress();

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		if (record(i).owner_type != owner_civilization) continue;
		if (civ_used[record(i).owner]) {
			mark_used(i);
			continue;
		}
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1 && civ_of(p) == record(i).owner) {
				start_location(map, slot_of(p)) = index_of(&record(i));
				++placed;
				civ_used[civ_of(p)] = 1;
				mark_used(i);
			}
			if (is_used(i)) break;
		}
	}
	map->progress();

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1) {
				biq::StartLocation* r = &record(i);
				if (r->owner_type == owner_anyone ||
				    (civ_of(p) == any_civilization && civ_used[r->owner] == 0)) {
					start_location(map, slot_of(p)) = index_of(r);
					++placed;
					mark_used(i);
					if (record(i).owner_type == owner_civilization) civ_of(p) = record(i).owner;
					if (civ_of(p) > -1) civ_used[civ_of(p)] = 1;
				}
			}
			if (is_used(i)) break;
		}
	}
	map->progress();

	if (civ_used) crt::operator_delete(civ_used);
	if (used) crt::operator_delete(used);
	if (order) crt::operator_delete(order);
	map->progress();
	if (placed < player_count) {
		const int32_t seed = rules_state.game.random.draw(0xffff) & 0xffff;
		map->place_start_locations(rules_state, false, seed, -1, false, 0);
	}
	map->progress();
}

void civ3::Map::place_scenario_things(civ3::GameState& rules_state) {
	Map* map = this;
	constexpr uint32_t depth = 0;
	Scenario* s = &rules_state.scenario;
	map->unknown_210 = 1;
	BusyCursor cursor(depth, 8);
	temp_str()[0] = 0;
	const char* const label(rules_state.text_labels[static_cast<int32_t>(labels::configuring_scenario / 4)]);
	temp_str().assign((the_text_buffer().check_ptr(label)));
	civ3::game::the_interface().progress(0, civ3::temp_str().ptr());
	map->place_scenario_camps(rules_state);
	log_step();
	if (s->colony_count != 0) {
		debug(::source_literals::str_placing_colonies.ptr());
		map->place_scenario_colonies(rules_state);
	}
	log_step();
	if (s->city_count != 0) {
		debug(::source_literals::str_placing_cities.ptr());
		map->place_scenario_cities(rules_state);
	}
	log_step();
	if (s->unit_count != 0) {
		debug(::source_literals::str_placing_units.ptr());
		map->place_scenario_units(rules_state);
	}
	log_step();
	s->resize_start_locations(0);
	s->resize_cities(0);
	s->resize_units(0);
	s->resize_colonies(0);
	log_step();
	debug(::civ3::source_literals::str_building_trade_network.ptr());
	// The players but the barbarians.
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(rules_state, k)) civ3::player(rules_state, k)->recompute_auto_improvements(rules_state);
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(rules_state, k))
			rules_state.trade_net.recompute_player_connections(rules_state, k, false, false, -1);
	rules_state.trade_net.recompute_resources(rules_state, true);
	log_step();
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i)
		if (City* city = find_city(cities, i)) city->ai_set_production(rules_state, 1);
	log_step();
	cursor.end();
	map->unknown_210 = 0;
}

// A camp's tile tells its tribe (get_barbarian_tribe's word) and the
// victory point its victory location's id (get_victory_location's); a victory
// location of the list with that id at the tile's place, by the words of
// its x and y, leaves it alone, else the tile's id is cleared and a new
// victory location made on the game's map.
void civ3::Map::place_scenario_camps(civ3::GameState& rules_state) {
	Map* map = this;
	debug(::source_literals::str_setting_up_tile_objects.ptr());
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tile_unchecked(i);
		if (static_cast<uint8_t>(t->has_camp(0))) {
			if (static_cast<int16_t>(t->get_barbarian_tribe()) == -1)
				t->set_barbarian_tribe(static_cast<uint32_t>(no_tribe));
			const Place p = map->tile_coords(i, "map_place_scenario_camps");
			const int32_t tribe = static_cast<int16_t>(t->get_barbarian_tribe());
			civ3::player(rules_state, 0)->place_camp_units(rules_state, tribe, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
		}
		if (!static_cast<uint8_t>(t->has_victory_location())) continue;
		const Place p = map->tile_coords(i, "map_place_scenario_camps");
		const int32_t id = static_cast<int16_t>(t->get_victory_location());
		MapBuilding* there(static_cast<MapBuilding*>(rules_state.victory_location_list.object(id)));
		if (there && static_cast<int16_t>(there->x) == static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)) &&
		    static_cast<int16_t>(there->y) == static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)))
			continue;
		t->set_victory_location(-1);
		rules_state.scenario.map.add_victory_location(rules_state, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)), -1);
		debug(::source_literals::str_place_victory_point.ptr());
	}
}

void civ3::Map::place_scenario_colonies(civ3::GameState& rules_state) {
	Map* map = this;
	Scenario* s = &rules_state.scenario;
	int32_t& count = s->colony_count;
	int32_t* const order = new_order(count);
	shuffle(rules_state, order, count);
	for (int32_t k = 0; k < count; ++k) {
		biq::Colony* r = &s->colonies[order_at(order, k)];
		if (r->owner_type == owner_civilization) {
			const int32_t player = race_player(rules_state, civ3::scenario::civilization(rules_state, r->owner));
			if (race_in_play(rules_state, civ3::scenario::civilization(rules_state, r->owner)))
				map->place_scenario_colony(rules_state, player, r);
		} else if (r->owner_type == owner_player) {
			const int32_t slot = slot_of(r->owner);
			if (live(rules_state, slot)) map->place_scenario_colony(rules_state, slot, r);
		}
	}
	crt::operator_delete(order);
}

void civ3::Map::place_scenario_colony(civ3::GameState& rules_state, int32_t player, biq::Colony* record) {
	Map* map = this;
	Tile* t =
		map->tile_xy(static_cast<int32_t>((static_cast<uint32_t>(record->x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(record->y) & 0xffffu)));
	t->clear_flags(rules_state, static_cast<int32_t>(Tile::overlays), colony_overlays, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	Player* p = civ3::player(rules_state, player);
	const int32_t x = record->x, y = record->y;
	switch (static_cast<uint32_t>(record->improvement)) {
	case 0: p->add_colony(rules_state, x, y, -1, false); break;
	case 1: p->add_airbase(rules_state, x, y, -1, false); break;
	case 2: p->add_radar_tower(rules_state, x, y, -1); break;
	case 3: p->add_outpost(rules_state, x, y, -1); break;
	default: break;
	}
}

// The cities' buildings: each great or small wonder, and each building that
// BLDG's flag 0 marks (one no city is given by its own record), goes to
// the cities whose records have it, in an order drawn anew for each, the
// civilizations' cities first for a wonder and the players' first for the
// others, a great wonder until it is built and a small one but where its
// player has it already.
void civ3::Map::place_scenario_cities(civ3::GameState& rules_state) {
	Map* map = this;
	Scenario* s = &rules_state.scenario;
	int32_t& count = s->city_count;
	const auto record = [&](int32_t k) -> auto& { return s->cities[k]; };
	for (const bool automatic : {false, true}) {
		for (int32_t k = 0; k < count; ++k) {
			biq::City* r = &record(k);
			if ((r->use_auto_name != 0) != automatic) continue;
			if (r->owner_type == owner_civilization) {
				const int32_t player = race_player(rules_state, civ3::scenario::civilization(rules_state, r->owner));
				const int32_t civ = r->owner;
				if (race_in_play(rules_state, civ3::scenario::civilization(rules_state, civ)))
					map->place_scenario_city(rules_state, player, civ, r);
			} else if (r->owner_type == owner_player) {
				const int32_t slot = slot_of(r->owner);
				if (live(rules_state, slot)) map->place_scenario_city(rules_state, slot, civ3::player(rules_state, slot)->race, r);
			}
		}
	}
	rules_state.replay.add(rules_state, replay_scenario_placed, 0, 0, 0, nullptr, 0);

	int32_t* const order = new_order(count);
	for (int32_t b = 0; b < s->building_count; ++b) {
		const auto building = [&]() -> auto& { return s->buildings[b]; };
		const auto wonder = [&] { return (building().characteristics & (great_wonder | small_wonder)) != 0; };
		if (!wonder() && !(building().flags & not_given)) continue;
		shuffle(rules_state, order, count);
		for (int32_t e = 0; e < count + count; ++e) {
			if ((building().characteristics & great_wonder) &&
			    rules_state.game.wonder_built(b))
				break;
			const bool first_round = e < count;
			biq::City* r = &record(order_at(order, first_round ? e : e - count));
			const int32_t wanted = first_round == wonder() ? owner_civilization : owner_player;
			if (r->owner_type != wanted) continue;
			const int32_t player = r->owner_type == owner_civilization
			                           ? race_player(rules_state, civ3::scenario::civilization(rules_state, r->owner))
			                           : slot_of(r->owner);
			if (!r->has_building(b)) continue;
			City* city = map::city_at(rules_state, r->x, r->y);
			if (!city) continue;
			if ((building().characteristics & small_wonder) &&
			    civ3::player(rules_state, player)->small_wonder_cities[b] != -1)
				continue;
			city->add_or_remove_improvement(rules_state, b, 1, 1);
		}
	}
	crt::operator_delete(order);

	log_step();
	for (int32_t k = 0; k < count; ++k) {
		City* city = map::city_at(rules_state, record(k).x, record(k).y);
		if (!city) continue;
		city->recompute_cultural_level(rules_state, false, true, true);
		civ3::game::the_interface().refresh_map(int32_t{city->x}, int32_t{city->y}, city->culture_level);
	}
	log_step();
	map->recompute_borders(rules_state);
	for (int32_t k = 0; k < count; ++k) {
		City* city = map::city_at(rules_state, record(k).x, record(k).y);
		if (!city) continue;
		city->assign_citizens(rules_state, 1);
		civ3::game::the_interface().refresh_map(int32_t{city->x}, int32_t{city->y}, city->culture_level);
	}
	rules_state.replay.add(rules_state, replay_scenario_placed, 0, 0, 0, nullptr, 0);
}

// The name, for a record named automatically, is the player's next, in a
// buffer 0x18 below the entry esp. The city's culture for
// its owner is the record's, at least 0, and the player's total gains it,
// at least 0 after.
void civ3::Map::place_scenario_city(civ3::GameState& rules_state, int32_t player, int32_t civ, biq::City* record) {
	civ3::FixedString<0x18> name_storage{};
	char* const name(name_storage.ptr());
	Player* p = civ3::player(rules_state, player);
	if (record->use_auto_name) p->name_next_city(rules_state, name, nullptr);
	const char* const chosen = record->use_auto_name ? static_cast<const char*>(name) : static_cast<const char*>(record->name.ptr());
	City* city =
		p->create_city(rules_state, record->x, record->y, civ, -1, chosen, false);
	if (!city) return;
	if (civ3::net::is_multiplayer())
		the_mp_object().MpObject::send_city(city->id, 0);
	if (record->size > 1) city->add_population(rules_state, record->size - 1, -1);
	const int32_t culture = record->culture;
	city->culture[city->owner] = culture > 0 ? culture : 0;
	int32_t& total = p->culture.total;
	total += record->culture;
	if (total < 0) total = 0;
	for (int32_t i = 0; i < record->building_count; ++i) {
		const int32_t b = record->buildings[i];
		if (b == -1) continue;
		biq::Building* building = &rules_state.scenario.buildings[b];
		if (building->characteristics & (great_wonder | small_wonder)) continue;
		const uint32_t flags = building->flags;
		if (flags & not_given) continue;
		if (flags & given_as_production) city->set_production(rules_state, 1, b, 0);
		else city->add_or_remove_improvement(rules_state, b, 1, 1);
	}
	city->ai_set_production(rules_state, 1);
}

void civ3::Map::place_scenario_units(civ3::GameState& rules_state) {
	Map* map = this;
	Scenario* s = &rules_state.scenario;
	int32_t& count = s->unit_count;
	int32_t* const order = new_order(count);
	shuffle(rules_state, order, count);
	for (int32_t k = 0; k < count; ++k) {
		biq::Unit* r = &s->units[order_at(order, k)];
		if (r->owner_type == owner_barbarians) {
			if (live(rules_state, 0) && race_in_play(rules_state, civ3::scenario::civilization(rules_state, 0)))
				map->place_scenario_unit(rules_state, 0, r);
		} else if (r->owner_type == owner_civilization) {
			const int32_t player = race_player(rules_state, civ3::scenario::civilization(rules_state, r->owner));
			if (race_in_play(rules_state, civ3::scenario::civilization(rules_state, r->owner)))
				map->place_scenario_unit(rules_state, player, r);
		} else if (r->owner_type == owner_player) {
			const int32_t slot = slot_of(r->owner);
			if (live(rules_state, slot)) map->place_scenario_unit(rules_state, slot, r);
		}
	}
	crt::operator_delete(order);
}

// The type: the record's (its civilization's king for use_civ_king, written
// to the record), none for -1. Without a strategy, a draw among the type
// and the PRTO records from it on that are a strategy of it (base_type),
// the type itself for 0, the n-th of those for n; with one, the type where
// it has that strategy's bit (a shift by its low five bits), else the
// first of those records with the bit; none where none is.
void civ3::Map::place_scenario_unit(civ3::GameState& rules_state, int32_t player, biq::Unit* record) {
	Scenario* s = &rules_state.scenario;
	Player* p = civ3::player(rules_state, player);
	if (record->use_civ_king)
		record->unit_type = civ3::scenario::civilization(rules_state, p->race)->king_unit;
	const int32_t base = record->unit_type;
	if (base == -1) return;
	const auto type_at = [&](int32_t t) -> auto& {
		return s->unit_types[t];
	};
	int32_t type = base;
	if (record->ai_strategy == -1) {
		int32_t choices = 1;
		for (int32_t t = base; t < s->unit_type_count; ++t)
			if (type_at(t).base_type == base) ++choices;
		int32_t n = rules_state.game.random.draw(static_cast<uint32_t>(choices)) & 0xffff;
		const int32_t kind = record->unit_type;
		type = kind;
		if (n != 0) {
			--n;
			while (type < s->unit_type_count) {
				if (type_at(type).base_type == kind) {
					if (n == 0) break;
					--n;
				}
				++type;
			}
		}
	} else {
		const uint32_t bit = 1u << (static_cast<uint32_t>(record->ai_strategy) & 31);
		if (type < s->unit_type_count && !(type_at(type).ai_strategies & bit)) {
			while (type < s->unit_type_count &&
			       !(type_at(type).base_type == base && (type_at(type).ai_strategies & bit)))
				++type;
		}
	}
	if (type >= s->unit_type_count) return;
	const int32_t tribe = record->owner_type == owner_barbarians ? int32_t{record->owner} : -1;
	Unit* unit = p->spawn_unit(rules_state, type, record->x, record->y, tribe, -1, 0, 0, -1);
	if (!unit) return;
	Unit* u = unit;
	if (!record->custom_name.view().empty())
		u->name.assign(record->custom_name);
	u->experience = record->experience;
}

// The shift by the player's id is by its low five bits; the map's tile at
// an index outside it is the dummy tile.
void civ3::Map::reveal(civ3::GameState& rules_state, bool all) {
	Map* map = this;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tile(rules_state, i);
		if (!all && !static_cast<uint8_t>(t->has_feature_15())) continue;
		const Place p = map->tile_coords(i, "map_reveal");
		for (int32_t k = 0; k < player_count_max; ++k)
			if (live(rules_state, k))
				civ3::player(rules_state, k)->reveal_tile(rules_state, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
	}
	civ3::game::the_interface().redraw_all_tiles();
}

// The new record is 0x1c below the entry esp, reset once
// and given anyone's owner and the tile's place for each tile; the old
// records are destroyed and freed as the resizes do. The tiles are the
// game's map's, unchecked.
void civ3::Scenario::start_locations_from_tiles(civ3::GameState& rules_state) {
	Scenario* s = this;
	ZeroFilled<biq::StartLocation> r_storage;
	biq::StartLocation* r = r_storage.get();
	if (biq::StartLocation* old = s->start_locations) crt::delete_array(old);
	s->start_locations = nullptr;
	s->start_location_count = 0;
	Map* map = &rules_state.scenario.map;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tiles[i];
		if (!static_cast<uint8_t>(t->has_feature_19())) continue;
		r->owner_type = 0;
		r->owner = 0;
		const Place p = map->tile_coords(i, "scenario_start_locations_from_tiles");
		r->x = static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu));
		r->y = static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu));
		s->add_start_location(r);
	}
}

// The tribe's byte of the game's at 0x70 is set by the tribe unchecked; the
// units are of the scenario's basic barbarian type, read for each.
void civ3::Player::place_camp_units(civ3::GameState& rules_state, int32_t tribe, int32_t x, int32_t y) {
	Player* p = this;
	rules_state.game.barbarian_tribes_in_use[tribe] = 1;
	for (int k = 0; k < 2; ++k) {
		const uint32_t type = rules_state.scenario.rules.basic_barbarian;
		Unit* unit =
			p->spawn_unit(rules_state, static_cast<int32_t>(type), x, y, tribe, -1, 0, 0, -1);
		if (unit) unit->experience = 0;
	}
}

