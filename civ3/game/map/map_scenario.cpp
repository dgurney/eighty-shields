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
#include "civ3/engine/text.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/replay.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/continents.h"
#include "civ3/game/map_sight.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/guest/override.h"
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

using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Scenario;
using civ3::Tile;
using civ3::gaddr;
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
bool live(int32_t slot) {
	const uint32_t id = static_cast<uint32_t>(civ3::player(slot).id());
	return (civ3::the_game().player_bits() & (1u << (id & 31))) != 0;
}
// A RACE record by its index, unchecked.
int32_t race_player(civ3::biq::Civilization civ) {
	return civ3::biq::civilization::player(civ);
}
bool race_in_play(civ3::biq::Civilization civ) {
	return civ3::biq::civilization::in_play(civ) != 0;
}

// A tile's place by its index (the index's low word): its row by `idiv` of
// the half width, and twice the remainder plus the row's parity.
using Place = civ3::map::TileCoords;
// The start locations, the map's 32 dwords from 0x16c, by address, as the
// original reaches past them for an owner of -1 or less.
Field<int32_t> start_location(const Map& map, int32_t slot) {
	return map.start_locations()[slot];
}

void progress(const Map& map) { map.progress(); }
void log_step() {
	civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
}
void debug(gaddr<const char> text) {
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
		started = civ3::the_main_screen().cursor_busy_flag() == 0;
		if (started) civ3::ui::message_log_begin_progress(civ3::the_main_gui(), steps, 1, civ3::DrawingFont::none());
	}
	void end() {
		if (started) {
			Field<uint8_t> busy = civ3::the_main_screen().cursor_busy_flag();
			if (busy || civ3::engine::window_shown(civ3::cast<civ3::Window>(civ3::the_main_screen().cursor_object())) != 0) {
				platform::input::set_cursor(static_cast<platform::input::SystemCursor>(civ3::the_main_screen().cursor_handle().get()));
				busy = 0;
			}
			civ3::engine::form_reset(civ3::cast<civ3::Form>(civ3::the_main_screen().cursor_object()));
		}
		platform::input::set_cursor(saved);
	}
};

// An array of `count` blocks from operator new (unchecked, as the
// original's), and a shuffle of its indices on the game's generator: each
// in turn swapped with one drawn of the count, which is read again at each.
civ3::gaddr<int32_t> new_order(const Field<int32_t>& count) {
	const civ3::gaddr<int32_t> order = civ3::crt::operator_new(static_cast<uint32_t>(count) * 4).as<int32_t>();
	for (int32_t i = 0; i < count; ++i) civ3::elements(order)[i] = i;
	return order;
}
void shuffle(civ3::gaddr<int32_t> order, const Field<int32_t>& count) {
	const civ3::Random rng = civ3::the_game().random();
	for (int32_t i = 0; i < count; ++i) {
		const int32_t j = civ3::random::draw(rng, static_cast<uint32_t>(count)) & 0xffff;
		if (j == i) continue;
		swap(civ3::elements(order)[i], civ3::elements(order)[j]);
	}
}
int32_t order_at(civ3::gaddr<int32_t> order, int32_t i) { return civ3::elements(order)[i]; }

} // namespace

namespace civ3::map {

void set_up_scenario(Map map, int32_t player_count, gaddr<int32_t> player_civs) {
	constexpr uint32_t depth = 0;
	BusyCursor cursor(depth, 0xf);
	finalize_settings(map);
	progress(map);
	civ3::map::alloc_resource_counts(map);
	progress(map);
	place_scenario_start_locations(map, player_count, player_civs);
	mark_chokepoints(map);
	progress(map);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = civ3::map::tile_coords(map, i, "map_set_up_scenario");
		civ3::map::refresh_tile(map, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
	}
	progress(map);
	civ3::ui::request_redraw();
	const uint32_t landmasses = map.continent_count();
	civ3::game::resize_continents(civ3::the_game(), static_cast<int32_t>(landmasses));
	progress(map);
	civ3::trade_net::set_up(civ3::the_trade_net());
	progress(map);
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
void place_scenario_start_locations(Map map, int32_t player_count, gaddr<int32_t> player_civs) {
	const Scenario s = the_scenario();
	const Field<int32_t> count = s.start_location_count();
	if (count == 0) scenario::start_locations_from_tiles(s);
	progress(map);
	const auto fresh_block = [&](uint32_t bytes, const Field<int32_t>& again) {
		const gaddr<uint8_t> block = crt::operator_new(bytes).as<uint8_t>();
		for (uint32_t k = 0; k < static_cast<uint32_t>(again); ++k) civ3::elements(block)[k] = 0;
		return block;
	};
	gaddr<uint8_t> civ_used = nullptr, used = nullptr;
	gaddr<int32_t> order = nullptr;
	if (s.civilization_count() != 0) civ_used = fresh_block(static_cast<uint32_t>(s.civilization_count()), s.civilization_count());
	if (count != 0) used = fresh_block(static_cast<uint32_t>(count), count);
	if (count != 0) order = crt::operator_new(static_cast<uint32_t>(count) * 4).as<int32_t>();
	for (int32_t i = 0; i < count; ++i) civ3::elements(order)[i] = i;
	for (int32_t k = 0; k < 32; ++k) start_location(map, k) = -1;
	progress(map);
	shuffle(order, count);
	progress(map);

	const auto record = [&](int32_t i) {
		return s.start_locations()[order_at(order, i)];
	};
	const auto index_of = [&](const biq::StartLocation& r) {
		const uint32_t index = static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(r.y()) + ((static_cast<uint32_t>(r.x()) & 0xffff) >> 1);
		return static_cast<int32_t>(index & 0xffff);
	};
	const auto civ_of = [&](int32_t p) { return civ3::elements(player_civs)[p]; };
	const auto is_used = [&](int32_t i) { return civ3::elements(used)[order_at(order, i)] != 0; };
	const auto mark_used = [&](int32_t i) { civ3::elements(used)[order_at(order, i)] = 1; };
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
			if (civ > -1) civ3::elements(civ_used)[civ] = 1;
		}
		mark_used(i);
	}
	progress(map);

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		if (record(i).owner_type() != owner_civilization) continue;
		if (civ3::elements(civ_used)[record(i).owner()]) {
			mark_used(i);
			continue;
		}
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1 && civ_of(p) == record(i).owner()) {
				start_location(map, slot_of(p)) = index_of(record(i));
				++placed;
				civ3::elements(civ_used)[civ_of(p).get()] = 1;
				mark_used(i);
			}
			if (is_used(i)) break;
		}
	}
	progress(map);

	for (int32_t i = 0; i < count && open(); ++i) {
		if (is_used(i)) continue;
		for (int32_t p = 0; p < player_count; ++p) {
			if (start_location(map, slot_of(p)) == -1) {
				const biq::StartLocation r = record(i);
				if (r.owner_type() == owner_anyone ||
				    (civ_of(p) == any_civilization && civ3::elements(civ_used)[r.owner()] == 0)) {
					start_location(map, slot_of(p)) = index_of(r);
					++placed;
					mark_used(i);
					if (record(i).owner_type() == owner_civilization) civ_of(p) = record(i).owner();
					if (civ_of(p) > -1) civ3::elements(civ_used)[civ_of(p).get()] = 1;
				}
			}
			if (is_used(i)) break;
		}
	}
	progress(map);

	if (civ_used) crt::operator_delete(civ_used);
	if (used) crt::operator_delete(used);
	if (order) crt::operator_delete(order);
	progress(map);
	if (placed < player_count) {
		const int32_t seed = random::draw(the_game().random(), 0xffff) & 0xffff;
		place_start_locations(map, false, seed, -1, false, 0);
	}
	progress(map);
}

void place_scenario_things(Map map) {
	constexpr uint32_t depth = 0;
	const Scenario s = the_scenario();
	map.unknown_210() = 1;
	BusyCursor cursor(depth, 8);
	const Bytes message = civ3::bytes_of(temp_str());
	message.at<uint8_t>(0) = 0;
	const gaddr<const char> label(text_labels()[labels::configuring_scenario / 4].get());
	message.strcpy(Bytes(engine::text_buffer_check_ptr(the_text_buffer(), label)));
	civ3::ui::message_log_progress(civ3::the_main_gui(), 0, civ3::temp_str().ptr());
	place_scenario_camps(map);
	log_step();
	if (s.colony_count() != 0) {
		debug(::source_literals::str_placing_colonies.ptr());
		place_scenario_colonies(map);
	}
	log_step();
	if (s.city_count() != 0) {
		debug(::source_literals::str_placing_cities.ptr());
		place_scenario_cities(map);
	}
	log_step();
	if (s.unit_count() != 0) {
		debug(::source_literals::str_placing_units.ptr());
		place_scenario_units(map);
	}
	log_step();
	biq::resize_start_locations(s, 0);
	biq::resize_cities(s, 0);
	biq::resize_units(s, 0);
	biq::resize_colonies(s, 0);
	log_step();
	debug(::civ3::source_literals::str_building_trade_network.ptr());
	// The players but the barbarians.
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(k)) civ3::players::recompute_auto_improvements(civ3::player(k));
	for (int32_t k = 1; k < player_count_max; ++k)
		if (live(k))
			civ3::trade_net::recompute_player_connections(civ3::the_trade_net(), k, false, false, -1);
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), true);
	log_step();
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i)
		if (const City city = find_city(cities, i)) city.ai_set_production(1);
	log_step();
	cursor.end();
	map.unknown_210() = 0;
}

// A camp's tile tells its tribe (get_barbarian_tribe's word) and the
// victory point its victory location's id (get_victory_location's); a victory
// location of the list with that id at the tile's place, by the words of
// its x and y, leaves it alone, else the tile's id is cleared and a new
// victory location made on the game's map.
void place_scenario_camps(Map map) {
	debug(::source_literals::str_setting_up_tile_objects.ptr());
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = tile_unchecked(map, i);
		if (static_cast<uint8_t>(t.has_camp(0))) {
			if (static_cast<int16_t>(t.get_barbarian_tribe()) == -1)
				t.set_barbarian_tribe(static_cast<uint32_t>(no_tribe));
			const Place p = civ3::map::tile_coords(map, i, "map_place_scenario_camps");
			const int32_t tribe = static_cast<int16_t>(t.get_barbarian_tribe());
			players::place_camp_units(civ3::player(0), tribe, static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
		}
		if (!static_cast<uint8_t>(t.has_victory_location())) continue;
		const Place p = civ3::map::tile_coords(map, i, "map_place_scenario_camps");
		const int32_t id = static_cast<int16_t>(t.get_victory_location());
		const MapBuilding there(civ3::victory_locations().object(id).as<MapBuilding>());
		if (there && static_cast<int16_t>(there.x()) == static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)) &&
		    static_cast<int16_t>(there.y()) == static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)))
			continue;
		t.set_victory_location(-1);
		civ3::map::add_victory_location(civ3::the_map(), static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)), -1);
		debug(::source_literals::str_place_victory_point.ptr());
	}
}

void place_scenario_colonies(Map map) {
	const Scenario s = the_scenario();
	const Field<int32_t> count = s.colony_count();
	const civ3::gaddr<int32_t> order = new_order(count);
	shuffle(order, count);
	for (int32_t k = 0; k < count; ++k) {
		const biq::Colony r = s.colonies()[order_at(order, k)];
		if (r.owner_type() == owner_civilization) {
			const int32_t player = race_player(civ3::scenario::civilization(r.owner()));
			if (race_in_play(civ3::scenario::civilization(r.owner())))
				place_scenario_colony(map, player, r);
		} else if (r.owner_type() == owner_player) {
			const int32_t slot = slot_of(r.owner());
			if (live(slot)) place_scenario_colony(map, slot, r);
		}
	}
	crt::operator_delete(order);
}

void place_scenario_colony(Map map, int32_t player, biq::Colony record) {
	const Tile t =
		tile_xy(map, static_cast<int32_t>((static_cast<uint32_t>(record.x()) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(record.y()) & 0xffffu)));
	t.clear_flags(static_cast<int32_t>(Tile::overlays), colony_overlays, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	const Player p = civ3::player(player);
	const int32_t x = record.x(), y = record.y();
	switch (static_cast<uint32_t>(record.improvement())) {
	case 0: civ3::buildings::add_colony(p, x, y, -1, false); break;
	case 1: buildings::add_airbase(p, x, y, -1, false); break;
	case 2: buildings::add_radar_tower(p, x, y, -1); break;
	case 3: buildings::add_outpost(p, x, y, -1); break;
	default: break;
	}
}

// The cities' buildings: each great or small wonder, and each building that
// BLDG's flag 0 marks (one no city is given by its own record), goes to
// the cities whose records have it, in an order drawn anew for each, the
// civilizations' cities first for a wonder and the players' first for the
// others, a great wonder until it is built and a small one but where its
// player has it already.
void place_scenario_cities(Map map) {
	const Scenario s = the_scenario();
	const Field<int32_t> count = s.city_count();
	const auto record = [&](int32_t k) { return s.cities()[k]; };
	for (const bool automatic : {false, true}) {
		for (int32_t k = 0; k < count; ++k) {
			const biq::City r = record(k);
			if ((r.use_auto_name() != 0) != automatic) continue;
			if (r.owner_type() == owner_civilization) {
				const int32_t player = race_player(civ3::scenario::civilization(r.owner()));
				const int32_t civ = r.owner();
				if (race_in_play(civ3::scenario::civilization(civ)))
					place_scenario_city(map, player, civ, r);
			} else if (r.owner_type() == owner_player) {
				const int32_t slot = slot_of(r.owner());
				if (live(slot)) place_scenario_city(map, slot, civ3::player(slot).race(), r);
			}
		}
	}
	replay::add(the_replay(), replay_scenario_placed, 0, 0, 0, nullptr, 0);

	const civ3::gaddr<int32_t> order = new_order(count);
	for (int32_t b = 0; b < s.building_count(); ++b) {
		const auto building = [&] { return s.buildings()[b]; };
		const auto wonder = [&] { return (building().characteristics() & (great_wonder | small_wonder)) != 0; };
		if (!wonder() && !(building().flags() & not_given)) continue;
		shuffle(order, count);
		for (int32_t e = 0; e < count + count; ++e) {
			if ((building().characteristics() & great_wonder) &&
			    civ3::game::wonder_built(civ3::the_game(), b))
				break;
			const bool first_round = e < count;
			const biq::City r = record(order_at(order, first_round ? e : e - count));
			const int32_t wanted = first_round == wonder() ? owner_civilization : owner_player;
			if (r.owner_type() != wanted) continue;
			const int32_t player = r.owner_type() == owner_civilization
			                           ? race_player(civ3::scenario::civilization(r.owner()))
			                           : slot_of(r.owner());
			if (!biq::city::has_building(r, b)) continue;
			const City city = city_at(r.x(), r.y());
			if (!city) continue;
			if ((building().characteristics() & small_wonder) &&
			    civ3::player(player).small_wonder_cities()[b] != -1)
				continue;
			cities::add_or_remove_improvement(city, b, 1, 1);
		}
	}
	crt::operator_delete(order);

	log_step();
	for (int32_t k = 0; k < count; ++k) {
		const City city = city_at(record(k).x(), record(k).y());
		if (!city) continue;
		civ3::cities::recompute_cultural_level(city, false, true, true);
		civ3::ui::map_view_refresh(civ3::cast<civ3::MapView>(civ3::the_main_screen().map_view()), int32_t{city.x()}, int32_t{city.y()}, city.culture_level());
	}
	log_step();
	territory::recompute_borders(map);
	for (int32_t k = 0; k < count; ++k) {
		const City city = city_at(record(k).x(), record(k).y());
		if (!city) continue;
		city.assign_citizens(1);
		civ3::ui::map_view_refresh(civ3::cast<civ3::MapView>(civ3::the_main_screen().map_view()), int32_t{city.x()}, int32_t{city.y()}, city.culture_level());
	}
	replay::add(the_replay(), replay_scenario_placed, 0, 0, 0, nullptr, 0);
}

// The name, for a record named automatically, is the player's next, in a
// buffer 0x18 below the entry esp. The city's culture for
// its owner is the record's, at least 0, and the player's total gains it,
// at least 0 after.
void place_scenario_city(Map, int32_t player, int32_t civ, biq::City record) {
	civ3::storage_t<char[0x18]> name_storage{};
	const gaddr<char> name(civ3::local_view<char[0x18]>(name_storage).ptr());
	const Player p = civ3::player(player);
	if (record.use_auto_name()) players::next_city_name(p, name, City(0));
	const gaddr<const char> chosen = record.use_auto_name() ? name.as<const char>() : record.name().ptr().as<const char>();
	const City city =
		players::create_city(p, record.x(), record.y(), civ, -1, chosen, false);
	if (!city) return;
	if (civ3::net::is_multiplayer())
		net::send_city(the_mp_object(), city.id(), 0);
	if (record.size() > 1) cities::add_population(city, record.size() - 1, -1);
	const int32_t culture = record.culture();
	city.culture()[city.owner()] = culture > 0 ? culture : 0;
	Field<int32_t> total = p.culture().total();
	total += record.culture();
	if (total < 0) total = 0;
	for (int32_t i = 0; i < record.building_count(); ++i) {
		const int32_t b = record.buildings()[i];
		if (b == -1) continue;
		const biq::Building building = the_scenario().buildings()[b];
		if (building.characteristics() & (great_wonder | small_wonder)) continue;
		const uint32_t flags = building.flags();
		if (flags & not_given) continue;
		if (flags & given_as_production) cities::set_production(city, 1, b, 0);
		else cities::add_or_remove_improvement(city, b, 1, 1);
	}
	city.ai_set_production(1);
}

void place_scenario_units(Map map) {
	const Scenario s = the_scenario();
	const Field<int32_t> count = s.unit_count();
	const civ3::gaddr<int32_t> order = new_order(count);
	shuffle(order, count);
	for (int32_t k = 0; k < count; ++k) {
		const biq::Unit r = s.units()[order_at(order, k)];
		if (r.owner_type() == owner_barbarians) {
			if (live(0) && race_in_play(civ3::scenario::civilization(0)))
				place_scenario_unit(map, 0, r);
		} else if (r.owner_type() == owner_civilization) {
			const int32_t player = race_player(civ3::scenario::civilization(r.owner()));
			if (race_in_play(civ3::scenario::civilization(r.owner())))
				place_scenario_unit(map, player, r);
		} else if (r.owner_type() == owner_player) {
			const int32_t slot = slot_of(r.owner());
			if (live(slot)) place_scenario_unit(map, slot, r);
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
void place_scenario_unit(Map, int32_t player, biq::Unit record) {
	const Scenario s = the_scenario();
	const Player p = civ3::player(player);
	if (record.use_civ_king())
		record.unit_type() = civ3::scenario::civilization(p.race()).king_unit().get();
	const int32_t base = record.unit_type();
	if (base == -1) return;
	const auto type_at = [&](int32_t t) {
		return s.unit_types()[t];
	};
	int32_t type = base;
	if (record.ai_strategy() == -1) {
		int32_t choices = 1;
		for (int32_t t = base; t < s.unit_type_count(); ++t)
			if (type_at(t).base_type() == base) ++choices;
		int32_t n = random::draw(the_game().random(), static_cast<uint32_t>(choices)) & 0xffff;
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
		const uint32_t bit = 1u << (static_cast<uint32_t>(record.ai_strategy()) & 31);
		if (type < s.unit_type_count() && !(type_at(type).ai_strategies() & bit)) {
			while (type < s.unit_type_count() &&
			       !(type_at(type).base_type() == base && (type_at(type).ai_strategies() & bit)))
				++type;
		}
	}
	if (type >= s.unit_type_count()) return;
	const int32_t tribe = record.owner_type() == owner_barbarians ? int32_t{record.owner()} : -1;
	const Unit unit = civ3::players::spawn_unit(p, type, record.x(), record.y(), tribe, -1, 0, 0, -1);
	if (!unit) return;
	const Unit u = unit;
	if (!record.custom_name().get().empty())
		civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(record.custom_name()));
	u.experience() = record.experience();
}

// The shift by the player's id is by its low five bits; the map's tile at
// an index outside it is the dummy tile.
void reveal(Map map, bool all) {
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = tile(map, i);
		if (!all && !static_cast<uint8_t>(t.has_feature_15())) continue;
		const Place p = civ3::map::tile_coords(map, i, "map_reveal");
		for (int32_t k = 0; k < player_count_max; ++k)
			if (live(k))
				players::reveal_tile(civ3::player(k), static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu)), static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu)));
	}
	civ3::ui::map_view_redraw_tiles(civ3::cast<civ3::MapView>(civ3::the_main_screen().map_view()), 1);
}

} // namespace civ3::map

namespace civ3::scenario {

// The new record is 0x1c below the entry esp, reset once
// and given anyone's owner and the tile's place for each tile; the old
// records are destroyed and freed as the resizes do. The tiles are the
// game's map's, unchecked.
void start_locations_from_tiles(Scenario s) {
	constexpr uint32_t header = std::max(alignof(biq::StartLocationLayout), sizeof(uint32_t));
	civ3::storage_t<biq::StartLocation> r_storage{};
	const biq::StartLocation r = civ3::local_view<biq::StartLocation>(r_storage);
	game::biq_start_location_reset(r);
	if (const gaddr<biq::StartLocation> old = s.start_locations().get()) {
		// The array's count is the dword before it, where its block begins.
		const gaddr<uint8_t> block = old.as<uint8_t>() - header;
		crt::eh_vector_destructor_iterator(old, elem_size<biq::StartLocation>, deref(block.as<int32_t>()), code_of<&engine::biq_record_destruct>().as<void(gaddr<void>)>());
		crt::operator_delete(block);
	}
	s.start_locations() = nullptr;
	s.start_location_count() = 0;
	const Map map = the_map();
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = *map.tiles()[i];
		if (!static_cast<uint8_t>(t.has_feature_19())) continue;
		r.owner_type() = 0;
		r.owner() = 0;
		const Place p = civ3::map::tile_coords(map, i, "scenario_start_locations_from_tiles");
		r.x() = static_cast<int32_t>((static_cast<uint32_t>(p.x) & 0xffffu));
		r.y() = static_cast<int32_t>((static_cast<uint32_t>(p.y) & 0xffffu));
		civ3::scenario::add_start_location(s, r.ptr());
	}
}

} // namespace civ3::scenario

namespace civ3::players {

// The tribe's byte of the game's at 0x70 is set by the tribe unchecked; the
// units are of the scenario's basic barbarian type, read for each.
void place_camp_units(Player p, int32_t tribe, int32_t x, int32_t y) {
	the_game().barbarian_tribes_in_use()[tribe] = 1;
	for (int k = 0; k < 2; ++k) {
		const uint32_t type = civ3::the_scenario().rules().basic_barbarian();
		const Unit unit =
			civ3::players::spawn_unit(p, static_cast<int32_t>(type), x, y, tribe, -1, 0, 0, -1);
		if (unit) unit.experience() = 0;
	}
}

} // namespace civ3::players

