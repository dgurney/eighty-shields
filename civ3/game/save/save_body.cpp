// The save's body (civ3/include/civ3/game/save.h): the records of a saved
// game written one after another, or read back, the objects of the lists by
// id made anew as they are read; and what a load calls once they are: the
// trade network built again, the screens' kept state reset, and the
// tutorial's texts let go of.
//
// The records, in their order: the scenario's, the game's (GAME), the
// console's (CNSL), from minor 9 the map's world (WRLD with the tiles'), the
// 32 players' (LEAD), before minor 9 the map's world, the units, the cities
// and the colonies, the 0x100 bytes of saved_search_folder (followed by 8 bytes
// that a load skips before minor 4), the 32 palaces (PALV), the history, the
// tutorial (TUTR), FAXX, the replay, from minor 1 the network game's queue
// (NETQ) and object, then the airbases, the victory locations, the radar
// towers and the outposts. A write draws rand() once, for the GAME record's
// save_nonce, before the GAME record.
//
// Only save_game (which sets the format to the current one, 0x18.0x0a) and
// load_game (which refuses majors below 0x0e) call it, and nothing else
// sets save_major but the new game's start (0x00593f00, to 0x18): so the
// original's paths for majors below 8 (save 7's compatibility, the default
// rules loaded instead of the scenario's record, and its debug string), and
// its checks for majors above 3, 9 and 0xb before the tutorial's read and
// the FAXX and replay records, which every major it can see passes, are left
// out. Its debug printf of the units' count (0x005f9920, an empty function)
// is not called; its OutputDebugStringA of a player's corrupt unit count is.
// It passes no local's address on, so its calls go from its entry esp.

#include "civ3/game/image_strings.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/animation.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/files.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/text.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/id_list.h"
#include "civ3/game/city.h"
#include "civ3/game/replay.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/exe_names.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_fixing_corrupt_save, "[::game_data()]: Fixing corrupt saved game...\n");
CIV3_STRING(str_variables, "VARIABLES");

} // namespace source_literals
} // namespace

namespace {

using civ3::DataIO;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;

// A list emptied as the original inlines id_list_clear(0): its free list and
// last cleared, then where it has slots each one freed and its object, if
// any, deleted through its item (the item's scalar deleting destructor).
void clear(IdList* list) {
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	if (!list->slots) return;
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		if (civ3::IdItem* item(list->slots[i].item); item) item->delete_with(1);
		list->slots[i].item = 0;
	}
}

// The network game's queue (NETQ), the object at the network object's
// 0x216c, whose record is its vtable's serialize.
// What the network object's dword at 0x20 loses at a load, down to 0
// [guess: a count of turns].
constexpr uint32_t mp_load_rewind = 5;
// The bytes of saved_search_folder, and those a load skips after them in a save
// before minor 4.
constexpr uint32_t scenario_bytes = 0x100, old_scenario_slack = 8;
constexpr int32_t first_minor_without_slack = 4;
// The minors from which a save holds the map's world before the players,
// and the network game's records; before minor 1 a unit's `state` of 11 and
// more is of an older numbering, three less [guess: three states added].
constexpr int32_t first_minor_with_early_world = 9, first_minor_with_network = 1;
constexpr int32_t first_minor_with_new_states = 1, first_moved_state = 11, moved_states_by = 3;
// A tile's place in the map's pixels: its x * 64, y * 32, as the halves of
// x * 128 and y * 64 the original computes.
constexpr uint32_t pixels_x_shift = 7, pixels_y_shift = 6;

// What the records go through: the buffer, the bytes done, and the way.
struct Records {
		uint8_t* at;
	bool write;
	uint32_t total = 0;

	uint8_t* here() const { return at + static_cast<int32_t>(total); }
	// A record's bytes added, false where it failed (0).
	bool add(uint32_t n) {
		total += n;
		return n != 0;
	}
	// DataIO's serialize(write, bytes) of a static object.
	bool serialize(civ3::GameState& rules_state, DataIO* record) {
		return add(record->DataIO::serialize_record(rules_state, write, here()));
	}
	// The message log's progress bar, a step of a load's.
	void progress() const {
		if (!write) civ3::game::the_interface().progress(1, nullptr);
	}
	// Each object of a list by id written (its vtable's write), by its slots
	// in turn as far as its last, which each write could change.
	bool write_list(civ3::GameState& rules_state, IdList* list) {
		for (int32_t id = 0; id <= list->last; ++id)
			if (DataIO* object = static_cast<DataIO*>(list->object(id)))
				if (!add(object->write(rules_state, here()))) return false;
		return true;
	}
	// `count` objects read into a list (emptied before): each one allocated
	// and constructed by `make` (or 0 where the allocation failed, whose
	// vtable the original then calls through), read (its vtable's read) and
	// put in the list at the id its record gives; `each` then sees it.
	template <class Object, class Make, class Each>
	bool read_list(civ3::GameState& rules_state, IdList* list, int32_t& count, Make make, Each each) {
		for (int32_t i = 0; i < count; ++i) {
			void* const block = civ3::crt::operator_new(sizeof(Object));
			Object* object = block ? make(block) : nullptr;
			if (!add(object->read(rules_state, here()))) return false;
			list->put(rules_state, object->id, object);
			each(object);
		}
		progress();
		return true;
	}
	// The same into a list emptied first.
	template <class Object, class Make> bool read_list(civ3::GameState& rules_state, IdList* list, int32_t& count, Make make) {
		clear(list);
		return read_list<Object>(rules_state, list, count, make, [](Object*) {});
	}
};

// A map building of the class made in a block of its base's size, which
// the classes do not add to.
template <class Building> auto made() {
	static_assert(sizeof(Building) == sizeof(civ3::MapBuilding));
	return [](void* block) -> civ3::MapBuilding* { return new (block) Building; };
}

// GAME's save_nonce from rand(): its remainder by 1024 as the original's
// signed modulo leaves it, of which the low word is kept.
int32_t nonce(uint32_t r) { return (static_cast<int32_t>(r) % 1024) & 0xffff; }

// A player's unit count, which a corrupt save leaves below 0, given to the
// game's count and cleared, with the debug string.
void fix_unit_count(civ3::GameState& rules_state, Player* p) {
	if (p->unit_count >= 0) return;
	platform::process::debug_output(civ3::host_text(::source_literals::str_fixing_corrupt_save.ptr()));
	const int32_t n = p->unit_count;
	p->unit_count = 0;
	rules_state.game.unit_count += n < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(n)) : n;
}

// A unit just read: on its tile's chain, its animation's art loaded, its
// animation placed on its tile where it has holds_art set, and its state
// moved to the current numbering in an older save.
void place_unit(civ3::GameState& rules_state, Unit* u, Unit*& selected) {
	civ3::Map* map = &rules_state.scenario.map;
	// The tile's index as map_tile_at computes it; the original asks
	// map_tile for it twice, once for get_unit and once for the field.
	const uint32_t half_width = static_cast<uint32_t>(map->width >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xffff) >> 1)) & 0xffff;
	civ3::Tile* tile = map->tile(rules_state, static_cast<int32_t>(index));
	u->enter(rules_state, tile);
	const int32_t owner = u->owner;
	rules_state.scenario.animation_path(rules_state, u, civ3::player(rules_state, owner)->era, civ3::temp_str().ptr(), owner);
	civ3::Animation* a = &u->animation;
	civ3::the_unit_art().load_animation(civ3::temp_str().ptr(), a, u->owner, 0xffffffff, 1, true);
	if (a->holds_art) {
		const int32_t x = u->x, y = u->y;
		a->tile_y = y;
		a->tile_x = x;
		a->set_position(static_cast<int32_t>(static_cast<uint32_t>(x) << pixels_x_shift) / 2, static_cast<int32_t>(static_cast<uint32_t>(y) << pixels_y_shift) / 2);
		a->hold_position();
		a->object = u;
	}
	if (rules_state.save_minor < first_minor_with_new_states && u->state >= first_moved_state)
		u->state += moved_states_by;
	if (u->selected) selected = u;
}

// The units emptied before the load's: the animator's, the unit list's and
// the tiles' chains (whose slots the original takes as there).
void empty_units(civ3::GameState& rules_state) {
	civ3::game::the_interface().reset_animations();
	clear(&rules_state.unit_list);
	civ3::TileUnits* chains = &rules_state.tile_units;
	chains->free_head = -1;
	chains->free_count = 0;
	chains->last = -1;
	for (int32_t i = 0; i < chains->capacity; ++i) {
		chains->slots[i].next = -1;
		chains->slots[i].unit = 0;
	}
	civ3::game::deferred_deletions_flush(rules_state);
	civ3::game::the_interface().select_unit(nullptr, 0u);
}

} // namespace

uint32_t civ3::save::serialize_game_data(civ3::GameState& rules_state, uint8_t* at, bool write) {
	Records r{at, write};
	Game* game = &rules_state.game;
	const auto world = [&] { return r.serialize(rules_state, static_cast<WorldRecord*>(&rules_state.scenario.map)); };
	if (!write) civ3::game::deferred_deletions_flush(rules_state);
	if (!r.serialize(rules_state, &rules_state.scenario)) return 0;
	if (write)
		game->save_nonce = nonce(civ3::crt::rand());
	else
		r.progress();
	if (!r.serialize(rules_state, game)) return 0;
	r.progress();
	if (!r.serialize(rules_state, civ3::game::the_interface().console_record())) return 0;
	r.progress();
	if (rules_state.save_minor >= first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	for (uint32_t i = 0; i < Player::count; ++i) {
		Player* p = player(rules_state, i);
		if (!r.serialize(rules_state, p)) return 0;
		fix_unit_count(rules_state, p);
	}
	r.progress();
	if (rules_state.save_minor < first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	Unit* selected = nullptr;
	if (write) {
		if (!r.write_list(rules_state, &rules_state.unit_list) || !r.write_list(rules_state, &rules_state.city_list) ||
		    !r.write_list(rules_state, &rules_state.colony_list))
			return 0;
	} else {
		// The units' list is emptied with the animator's and the tiles' chains.
		empty_units(rules_state);
		const auto place = [&](Unit* unit) { place_unit(rules_state, unit, selected); };
		const auto make_unit = [&](void* unit) {
			return new (unit) Unit;
		};
		const auto make_city = [&](void* city) {
			return new (city) City(rules_state);
		};
		if (!r.read_list<Unit>(rules_state, &rules_state.unit_list, game->unit_count, make_unit, place) ||
		    !r.read_list<City>(rules_state, &rules_state.city_list, game->city_count, make_city) ||
		    !r.read_list<MapBuilding>(rules_state, &rules_state.colony_list, game->colony_count,
		                 made<civ3::Colony>()))
			return 0;
	}
	{
		uint8_t* const from = write ? reinterpret_cast<uint8_t*>(rules_state.saved_search_folder.ptr()) : r.here();
		uint8_t* const to = write ? r.here() : reinterpret_cast<uint8_t*>(rules_state.saved_search_folder.ptr());
		civ3::copy_forward(civ3::raw_bytes(to), civ3::raw_bytes(from), scenario_bytes);
		r.total += scenario_bytes;
		if (!write) {
			r.progress();
			if (rules_state.save_minor < first_minor_without_slack) r.total += old_scenario_slack;
			r.progress();
		}
	}
	for (uint32_t i = 0; i < Palace::count; ++i) {
		Palace* p = &rules_state.palaces[i];
		if (!write) p->reset();
		DataIO* record = static_cast<DataIO*>(p);
		if (!r.add(write ? record->DataIO::write(rules_state, r.here())
		                 : record->DataIO::read(rules_state, r.here()))) return 0;
	}
	Tutorial* tutorial = &rules_state.tutorial;
	if (write) {
		if (!r.add(static_cast<uint32_t>(static_cast<int32_t>(rules_state.history.write(rules_state, r.here()))))) return 0;
		if (!r.add(static_cast<civ3::DataIO*>(tutorial)->DataIO::write(rules_state, r.here()))) return 0;
	} else {
		civ3::game::the_interface().reset_palace_view();
		r.progress();
		rules_state.history.clear();
		if (!r.add(static_cast<uint32_t>(static_cast<int32_t>(rules_state.history.read(rules_state, r.here()))))) return 0;
		r.progress();
		if (!civ3::net::is_multiplayer() && tutorial->on) tutorial->unload();
		if (!r.add(static_cast<civ3::DataIO*>(tutorial)->DataIO::read(rules_state, r.here()))) return 0;
		if (!civ3::net::is_multiplayer() && tutorial->on) {
			tutorial->set_on(rules_state, false);
			tutorial->load(rules_state);
		}
		r.progress();
	}
	if (!r.serialize(rules_state, civ3::game::the_interface().foreign_advisor_record())) return 0;
	r.progress();
	if (!r.serialize(rules_state, &rules_state.replay)) return 0;
	r.progress();
	const bool network = rules_state.save_minor >= first_minor_with_network;
	if (network && !r.add(the_mp_object().queue.serialize_record(rules_state, write, r.here())))
		return 0;
	r.progress();
	if (network) {
		const uint32_t n = the_mp_object().DataIO::serialize_record(rules_state, static_cast<bool>(write), r.here());
		if (!n) return 0;
		if (!write) {
			int32_t& rewound = civ3::the_mp_object().step;
			const auto v = static_cast<int32_t>(static_cast<uint32_t>(rewound) - mp_load_rewind);
			rewound = v < 0 ? 0 : v;
		}
		r.add(n);
	}
	if (write)
		return r.write_list(rules_state, &rules_state.airbase_list) && r.write_list(rules_state, &rules_state.victory_location_list) &&
		               r.write_list(rules_state, &rules_state.radar_tower_list) && r.write_list(rules_state, &rules_state.outpost_list)
		           ? r.total
		           : 0;
	r.progress();
	if (!r.read_list<MapBuilding>(rules_state, &rules_state.airbase_list, game->airbase_count, made<civ3::Airfield>()) ||
	    !r.read_list<MapBuilding>(rules_state, &rules_state.victory_location_list, game->victory_location_count,
	                 made<civ3::VictoryLocation>()) ||
	    !r.read_list<MapBuilding>(rules_state, &rules_state.radar_tower_list, game->radar_tower_count,
	                 made<civ3::RadarTower>()) ||
	    !r.read_list<MapBuilding>(rules_state, &rules_state.outpost_list, game->outpost_count,
	                 made<civ3::Outpost>()))
		return 0;
	civ3::game::Interface& ui = civ3::game::the_interface();
	if (!ui.turns_started()) ui.start_turns();
	rebuild_trade_network(rules_state);
	ui.reset_screens();
	r.progress();
	if (!(game->flags & Game::keep_random_state)) game->random.state = platform::timer::milliseconds();
	if (selected) ui.select_unit(selected, 0u);
	return r.total;
}

void civ3::save::rebuild_trade_network(civ3::GameState& rules_state) {
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_building_trade_network.ptr()));
	Game* game = &rules_state.game;
	const auto in_game = [&](Player* p) { return (game->player_bits & (1u << (static_cast<uint32_t>(p->id) & 31))) != 0; };
	// Players 1 to 31: the barbarians have no network.
	for (uint32_t i = 1; i < Player::count; ++i)
		if (Player* p = player(rules_state, i); in_game(p)) p->recompute_auto_improvements(rules_state);
	for (uint32_t i = 1; i < Player::count; ++i)
		if (in_game(player(rules_state, i)))
			rules_state.trade_net.recompute_player_connections(rules_state, static_cast<int32_t>(i), false, false, static_cast<int32_t>(0xffffffff));
	rules_state.trade_net.recompute_resources(rules_state, true);
}

void civ3::Tutorial::unload() {
	Tutorial* self = this;
	if (!self->on) return;
	for (uint32_t k = 0; k < 4; ++k) {
		crt::operator_delete(self->texts[k]);
		self->texts[k] = 0;
	}
	self->on = 0;
}

uint32_t civ3::Tutorial::set_on(civ3::GameState& rules_state, bool on) {
	Tutorial* self = this;
	if (on) return self->on ? 0 : self->load(rules_state);
	self->unload();
	return 0;
}

uint32_t civ3::Tutorial::load(civ3::GameState& rules_state) {
	Tutorial* self = this;
	// The reader is a local of the original's frame, below its saved ebx;
	// the reads go on below the three registers more it saves.
	ZeroFilled<TextReader> reader_storage;
	TextReader* reader = reader_storage.get();
	if (self->on) return 0;
	reader->init(0x104);
	char* const path = rules_state.scenario.resolve(rules_state, rules_state.tutorial_file, true);
	if (static_cast<uint32_t>(reader->open(path, ::source_literals::str_variables.ptr())) != 0) return 1;
	for (uint32_t k = 0; k < 4; ++k) {
		const char* const line = (reader->read_line());
		const uint32_t size = static_cast<uint32_t>(std::strlen(line)) + 1;
		char* const text = static_cast<char*>(crt::operator_new(size));
		self->texts[k] = text;
		std::memmove(text, line, size);
	}
	reader->close();
	self->on = 1;
	return 0;
}

