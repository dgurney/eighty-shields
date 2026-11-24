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

#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/screen_clears.h"

CIV3_HAND_WRITTEN(dataio_serialize);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_base_construct);
CIV3_HAND_WRITTEN(city_base_construct);
CIV3_HAND_WRITTEN(deferred_deletions_flush);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(unit_animation_path);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(animation_hold_position);
CIV3_HAND_WRITTEN(colony_construct);
CIV3_HAND_WRITTEN(airfield_construct);
CIV3_HAND_WRITTEN(victory_location_construct);
CIV3_HAND_WRITTEN(radar_tower_construct);
CIV3_HAND_WRITTEN(outpost_construct);
CIV3_HAND_WRITTEN(history_clear);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(main_screen_start_turns);
CIV3_HAND_WRITTEN(diplomacy_form_reset);
CIV3_HAND_WRITTEN(player_recompute_auto_improvements);
CIV3_HAND_WRITTEN(trade_net_recompute_player_connections);
CIV3_HAND_WRITTEN(trade_net_recompute_resources);

namespace {

using civ3::DataIO;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A list emptied as the original inlines id_list_clear(0): its free list and
// last cleared, then where it has slots each one freed and its object, if
// any, deleted through its item (the item's scalar deleting destructor).
void clear(Cpu& c, const IdList& list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const uint32_t item = list.slots()[u32(i)].item()) civ3::call_virtual(c, item, 0, {1});
		list.slots()[u32(i)].item() = 0;
	}
}

// The network game's queue (NETQ), the object at the network object's
// 0x216c, whose record is its vtable's serialize.
constexpr uint32_t mp_queue = 0x216c;
// What the network object's dword at 0x20 loses at a load, down to 0
// [guess: a count of turns].
constexpr uint32_t mp_rewound_at = 0x20, mp_load_rewind = 5;
// Where every object of a list keeps its id: after the list item's base.
constexpr uint32_t id_at = IdList::item_base + 4;
// The bytes of saved_search_folder, and those a load skips after them in a save
// before minor 4.
constexpr uint32_t scenario_bytes = 0x100, old_scenario_slack = 8;
constexpr int32_t first_minor_without_slack = 4;
// The minors from which a save holds the map's world before the players,
// and the network game's records; before minor 1 a unit's `state` of 11 and
// more is of an older numbering, three less [guess: three states added].
constexpr int32_t first_minor_with_early_world = 9, first_minor_with_network = 1;
constexpr int32_t first_minor_with_new_states = 1, first_moved_state = 11, moved_states_by = 3;
// The objects' sizes, which the reader allocates, and its colonies',
// victory locations', radar towers' and outposts' (0x30) and airbases'.
constexpr uint32_t unit_size = sizeof(civ3::UnitLayout), city_size = sizeof(civ3::CityLayout);
constexpr uint32_t small_building_size = 0x30, airbase_size = 0x34;
// A tile's place in the map's pixels: its x * 64, y * 32, as the halves of
// x * 128 and y * 64 the original computes.
constexpr uint32_t pixels_x_shift = 7, pixels_y_shift = 6;

// What the records go through: the buffer, the bytes done, and the way.
struct Records {
	Cpu& c;
	uint32_t at;
	bool write;
	uint32_t total = 0;

	uint32_t here() const { return at + total; }
	// A record's bytes added, false where it failed (0).
	bool add(uint32_t n) {
		total += n;
		return n != 0;
	}
	// DataIO's serialize(write, bytes) of a static object.
	bool serialize(uint32_t object) {
		return add(civ3::call_method(c, civ3_dataio_serialize, object, {write ? 1u : 0u, here()}));
	}
	// The message log's progress bar, a step of a load's.
	void progress() const {
		if (!write) civ3::call_method(c, civ3_message_log_progress, civ3::globals::main_gui, {1, 0});
	}
	// Each object of a list by id written (its vtable's write), by its slots
	// in turn as far as its last, which each write could change.
	bool write_list(uint32_t list) {
		const IdList l(c, list);
		for (int32_t id = 0; id <= l.last(); ++id)
			if (const uint32_t object = l.object(id))
				if (!add(civ3::call_virtual(c, object, DataIO::write_slot, {here()}))) return false;
		return true;
	}
	// `count` objects read into a list (emptied before): each one allocated
	// and constructed by `make` (or 0 where the allocation failed, whose
	// vtable the original then calls through), read (its vtable's read) and
	// put in the list at the id its record gives; `each` then sees it.
	template <class Make, class Each>
	bool read_list(uint32_t list, const civ3::Field<int32_t>& count, uint32_t size, Make make, Each each) {
		for (int32_t i = 0; i < count; ++i) {
			const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, size).addr;
			const uint32_t object = block ? make(block) : 0;
			if (!add(civ3::call_virtual(c, object, DataIO::read_slot, {here()}))) return false;
			civ3::id_list::put(c, 0, IdList(c, list), civ3::Field<int32_t>(c.mem, object + id_at), object);
			each(object);
		}
		progress();
		return true;
	}
	// The same into a list emptied first.
	template <class Make> bool read_list(uint32_t list, const civ3::Field<int32_t>& count, uint32_t size, Make make) {
		clear(c, IdList(c, list));
		return read_list(list, count, size, make, [](uint32_t) {});
	}
};

// A constructor that returns the object.
auto constructed(Cpu& c, rc::HostFn construct) {
	return [&c, construct](uint32_t block) { return civ3::call_method(c, construct, block); };
}

// A unit's or a city's: the base's constructor, then the class's vtables,
// as the original inlines its constructor.
auto with_vtables(Cpu& c, rc::HostFn base, uint32_t vtable, uint32_t item_vtable) {
	return [&c, base, vtable, item_vtable](uint32_t block) {
		civ3::call_method(c, base, block);
		rc::wr32(c.mem, block, vtable);
		rc::wr32(c.mem, block + IdList::item_base, item_vtable);
		return block;
	};
}

// GAME's save_nonce from rand(): its remainder by 1024 as the original's
// signed modulo leaves it, of which the low word is kept.
int32_t nonce(uint32_t r) { return (static_cast<int32_t>(r) % 1024) & 0xffff; }

// A player's unit count, which a corrupt save leaves below 0, given to the
// game's count and cleared, with the debug string.
void fix_unit_count(Cpu& c, const Player& p) {
	if (p.unit_count() >= 0) return;
	platform::process::debug_output(c, civ3::globals::str_fixing_corrupt_save);
	const int32_t n = p.unit_count();
	p.unit_count() = 0;
	civ3::the_game(c).unit_count() += n < 0 ? static_cast<int32_t>(0u - u32(n)) : n;
}

// A unit just read: on its tile's chain, its animation's art loaded, its
// animation placed on its tile where it has holds_art set, and its state
// moved to the current numbering in an older save.
void place_unit(Cpu& c, const Unit& u, uint32_t& selected) {
	const civ3::Map map = civ3::the_map(c);
	// The tile's index as map_tile_at computes it; the original asks
	// map_tile for it twice, once for get_unit and once for the field.
	const uint32_t half_width = u32(map.width() >> 1);
	const uint32_t index = (half_width * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
	const civ3::Tile tile = civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
	civ3::tile_units::enter(c, u, tile);
	const int32_t owner = u.owner();
	civ3::call_method(c, civ3_unit_animation_path, civ3::globals::scenario,
	                  {u.addr, u32(civ3::player(c, u32(owner)).era()), civ3::globals::temp_str, u32(owner)});
	const civ3::Animation a = u.animation();
	civ3::call_method(c, civ3_unit_art_load_animation, civ3::globals::unit_art,
	                  {civ3::globals::temp_str, a.addr, u32(u.owner()), 0xffffffff, 1, 1});
	if (a.holds_art()) {
		const int32_t x = u.x(), y = u.y();
		a.tile_y() = y;
		a.tile_x() = x;
		civ3::call_method(c, civ3_animation_set_position, a.addr,
		                  {u32(static_cast<int32_t>(u32(x) << pixels_x_shift) / 2),
		                   u32(static_cast<int32_t>(u32(y) << pixels_y_shift) / 2)});
		civ3::call_method(c, civ3_animation_hold_position, a.addr);
		a.object().set(u.addr);
	}
	if (civ3::save_minor(c) < first_minor_with_new_states && u.state() >= first_moved_state)
		u.state() += moved_states_by;
	if (u.selected()) selected = u.addr;
}

// The units emptied before the load's: the animator's, the unit list's and
// the tiles' chains (whose slots the original takes as there).
void empty_units(Cpu& c) {
	civ3::direct<civ3::ui::animator_reset>(c, civ3::the_animator(c));
	clear(c, civ3::the_unit_list(c));
	const civ3::TileUnits chains = civ3::the_tile_units(c);
	chains.free_head() = -1;
	chains.free_count() = 0;
	chains.last() = -1;
	for (int32_t i = 0; i < chains.capacity(); ++i) {
		chains.slots()[u32(i)].next() = -1;
		chains.slots()[u32(i)].unit() = 0;
	}
	civ3::call(c, civ3_deferred_deletions_flush);
	civ3::direct<civ3::ui::main_screen_select_unit>(c, civ3::MainScreen(c, civ3::globals::main_screen), 0u, 0u);
}

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }

} // namespace

uint32_t civ3::save::serialize_game_data(rc::Cpu& c, gaddr<uint8_t> at, bool write) {
	Records r{c, at.addr, write};
	const Game game = the_game(c);
	const auto world = [&] { return r.serialize(the_map(c).world_record().addr); };
	if (!write) call(c, civ3_deferred_deletions_flush);
	if (!r.serialize(globals::scenario)) return 0;
	if (write)
		game.save_nonce() = nonce(call(c, civ3_rand));
	else
		r.progress();
	if (!r.serialize(globals::game)) return 0;
	r.progress();
	if (!r.serialize(globals::cnsl)) return 0;
	r.progress();
	if (save_minor(c) >= first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	for (uint32_t i = 0; i < Player::count; ++i) {
		const Player p = player(c, i);
		if (!r.serialize(p.addr)) return 0;
		fix_unit_count(c, p);
	}
	r.progress();
	if (save_minor(c) < first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	uint32_t selected = 0;
	if (write) {
		if (!r.write_list(globals::unit_list) || !r.write_list(globals::city_list) ||
		    !r.write_list(globals::colony_list))
			return 0;
	} else {
		// The units' list is emptied with the animator's and the tiles' chains.
		empty_units(c);
		const auto place = [&](uint32_t unit) { place_unit(c, Unit(c.mem, unit), selected); };
		if (!r.read_list(globals::unit_list, game.unit_count(), unit_size,
		                 with_vtables(c, civ3_unit_base_construct, globals::unit_vtable, globals::unit_item_vtable), place) ||
		    !r.read_list(globals::city_list, game.city_count(), city_size,
		                 with_vtables(c, civ3_city_base_construct, globals::city_vtable, globals::city_item_vtable)) ||
		    !r.read_list(globals::colony_list, game.colony_count(), small_building_size,
		                 constructed(c, civ3_colony_construct)))
			return 0;
	}
	{
		const uint32_t from = write ? globals::saved_search_folder : r.here();
		const uint32_t to = write ? r.here() : globals::saved_search_folder;
		copy_forward(c, to, from, scenario_bytes);
		r.total += scenario_bytes;
		if (!write) {
			r.progress();
			if (save_minor(c) < first_minor_without_slack) r.total += old_scenario_slack;
			r.progress();
		}
	}
	for (uint32_t i = 0; i < Palace::count; ++i) {
		const Palace p = the_palaces(c)[i];
		if (!write) civ3::direct<civ3::palaces::reset>(c, p);
		if (!r.add(call_method(c, write ? civ3_dataio_write : civ3_dataio_read, p.addr, {r.here()}))) return 0;
	}
	const Tutorial tutorial = the_tutorial(c);
	if (write) {
		if (!r.add(static_cast<uint32_t>(direct<history::write>(c, History(c, globals::history), gaddr<uint8_t>(r.here()))))) return 0;
		if (!r.add(call_method(c, civ3_dataio_write, tutorial.addr, {r.here()}))) return 0;
	} else {
		civ3::direct<civ3::ui::palace_view_reset>(c, civ3::PalaceView(c, globals::palace_view));
		r.progress();
		call_method(c, civ3_history_clear, globals::history);
		if (!r.add(static_cast<uint32_t>(direct<history::read>(c, History(c, globals::history), gaddr<const uint8_t>(r.here()))))) return 0;
		r.progress();
		if (!multiplayer(c) && tutorial.on()) direct<tutorial::unload>(c, tutorial);
		if (!r.add(call_method(c, civ3_dataio_read, tutorial.addr, {r.here()}))) return 0;
		if (!multiplayer(c) && tutorial.on()) {
			direct<tutorial::set_on>(c, tutorial, false);
			direct<tutorial::load>(c, tutorial);
		}
		r.progress();
	}
	if (!r.serialize(globals::faxx)) return 0;
	r.progress();
	if (!r.serialize(globals::replay)) return 0;
	r.progress();
	const bool network = save_minor(c) >= first_minor_with_network;
	if (network && !r.add(call_virtual(c, globals::mp_object + mp_queue, DataIO::serialize, {write ? 1u : 0u, r.here()})))
		return 0;
	r.progress();
	if (network) {
		const uint32_t n = call_method(c, civ3_dataio_serialize, globals::mp_object, {write ? 1u : 0u, r.here()});
		if (!n) return 0;
		if (!write) {
			Field<int32_t> rewound(c.mem, globals::mp_object + mp_rewound_at);
			const auto v = static_cast<int32_t>(u32(rewound) - mp_load_rewind);
			rewound = v < 0 ? 0 : v;
		}
		r.add(n);
	}
	if (write)
		return r.write_list(globals::airbase_list) && r.write_list(globals::victory_location_list) &&
		               r.write_list(globals::radar_tower_list) && r.write_list(globals::outpost_list)
		           ? r.total
		           : 0;
	r.progress();
	if (!r.read_list(globals::airbase_list, game.airbase_count(), airbase_size, constructed(c, civ3_airfield_construct)) ||
	    !r.read_list(globals::victory_location_list, game.victory_location_count(), small_building_size,
	                 constructed(c, civ3_victory_location_construct)) ||
	    !r.read_list(globals::radar_tower_list, game.radar_tower_count(), small_building_size,
	                 constructed(c, civ3_radar_tower_construct)) ||
	    !r.read_list(globals::outpost_list, game.outpost_count(), small_building_size,
	                 constructed(c, civ3_outpost_construct)))
		return 0;
	const MainScreen screen(c, globals::main_screen);
	if (!screen.city_font()) call_method(c, civ3_main_screen_start_turns, screen.addr);
	direct<rebuild_trade_network>(c);
	call_method(c, civ3_diplomacy_form_reset, globals::diplomacy_form);
	direct<reset_screens>(c);
	r.progress();
	if (!(game.flags() & Game::keep_random_state)) game.random().state() = platform::timer::milliseconds(c);
	if (selected) direct<ui::main_screen_select_unit>(c, screen, selected, 0u);
	return r.total;
}

void civ3::save::rebuild_trade_network(rc::Cpu& c) {
	platform::process::debug_output(c, globals::str_building_trade_network);
	const Game game = the_game(c);
	const auto in_game = [&](const Player& p) { return (game.player_bits() & (1u << (u32(p.id()) & 31))) != 0; };
	// Players 1 to 31: the barbarians have no network.
	for (uint32_t i = 1; i < Player::count; ++i)
		if (const Player p = player(c, i); in_game(p)) call_method(c, civ3_player_recompute_auto_improvements, p.addr);
	for (uint32_t i = 1; i < Player::count; ++i)
		if (in_game(player(c, i)))
			call_method(c, civ3_trade_net_recompute_player_connections, globals::trade_net, {i, 0, 0, 0xffffffff});
	call_method(c, civ3_trade_net_recompute_resources, globals::trade_net, {1});
}

void civ3::save::reset_screens(rc::Cpu& c) {
	direct<ui::domestic_advisor_reset_for_game>(c, globals::domestic_advisor);
	direct<ui::trade_advisor_reset_for_game>(c, globals::trade_advisor);
	direct<ui::military_advisor_reset_for_game>(c, globals::military_advisor);
	direct<ui::foreign_advisor_reset_for_game>(c, globals::foreign_advisor);
	direct<ui::culture_advisor_reset_for_game>(c, globals::culture_advisor);
}

void civ3::tutorial::unload(rc::Cpu& c, Tutorial self) {
	if (!self.on()) return;
	for (uint32_t k = 0; k < 4; ++k) {
		direct<crt::operator_delete>(c, self.texts()[k].get());
		self.texts()[k] = 0;
	}
	self.on() = 0;
}

CIV3_ADAPTER(serialize_game_data, civ3::save::serialize_game_data);
CIV3_ADAPTER(rebuild_trade_network, civ3::save::rebuild_trade_network);
CIV3_ADAPTER(reset_screens, civ3::save::reset_screens);
uint32_t civ3::tutorial::set_on(rc::Cpu& c, Tutorial self, bool on) {
	if (on) return self.on() ? 0 : direct<load>(c, self);
	direct<unload>(c, self);
	return 0;
}

uint32_t civ3::tutorial::load(rc::Cpu& c, Tutorial self) {
	// The reader is a local of the original's frame, below its saved ebx;
	// the reads go on below the three registers more it saves.
	constexpr uint32_t depth = 0x230, reading = 0x23c;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	const auto destruct = [&](uint32_t at) {
		rc::wr32(c.mem, reader, globals::text_reader_vtable);
		method_at(c, at, civ3_text_reader_base_destruct, reader);
	};
	if (self.on()) {
		destruct(depth);
		return 0;
	}
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c),
	                                                            gaddr<const char>(rc::rd32(c.mem, globals::tutorial_file)), true);
	if (method_at(c, depth, civ3_text_reader_open, reader, {path.addr, globals::str_variables}) != 0) {
		destruct(depth);
		return 1;
	}
	for (uint32_t k = 0; k < 4; ++k) {
		const uint32_t line = method_at(c, reading, civ3_text_reader_read_line, reader);
		const uint32_t size = static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + line))) + 1;
		const uint32_t text = direct_at<crt::operator_new>(c, reading, size).addr;
		self.texts()[k] = text;
		civ3::guest_copy(c.mem, text, c.mem + line, size);
	}
	method_at(c, reading, civ3_text_reader_close, reader);
	self.on() = 1;
	destruct(reading);
	return 0;
}

CIV3_ADAPTER(tutorial_unload, civ3::tutorial::unload);
CIV3_ADAPTER(tutorial_load, civ3::tutorial::load);
CIV3_ADAPTER(tutorial_set_on, civ3::tutorial::set_on);
