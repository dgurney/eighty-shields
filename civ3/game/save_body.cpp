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
#include "civ3/engine/animation.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/unit_art.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/native/id_list.h"
#include "civ3/game/native/city.h"
#include "civ3/game/replay.h"
#include "civ3/net/screen_views.h"
#include "civ3/game/native/map_object_constructs.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/screen_clears.h"

namespace {
namespace source_literals {

CIV3_STRING(str_fixing_corrupt_save, "[::game_data()]: Fixing corrupt saved game...\n");
CIV3_STRING(str_variables, "VARIABLES");

} // namespace source_literals
} // namespace

CIV3_HAND_WRITTEN(dataio_serialize);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(unit_base_construct);
CIV3_HAND_WRITTEN(city_base_construct);
CIV3_HAND_WRITTEN(unit_animation_path);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(animation_hold_position);
CIV3_HAND_WRITTEN(colony_construct);
CIV3_HAND_WRITTEN(airfield_construct);
CIV3_HAND_WRITTEN(victory_location_construct);
CIV3_HAND_WRITTEN(radar_tower_construct);
CIV3_HAND_WRITTEN(outpost_construct);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);

namespace {

using civ3::DataIO;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

CIV3_GLOBAL(console_record, cnsl, DataIO);
CIV3_GLOBAL(saved_folder, saved_search_folder, char[0x100]);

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
		if (const civ3::IdItem item(c, list.slots()[u32(i)].item()); item) item.delete_with(c, 1);
		list.slots()[u32(i)].item() = 0;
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
	bool serialize(DataIO record) {
		return add(civ3::direct<civ3::engine::dataio_serialize>(c, record, write, here()));
	}
	// The message log's progress bar, a step of a load's.
	void progress() const {
		if (!write) civ3::direct<civ3::ui::message_log_progress>(c, civ3::the_main_gui(c), 1, 0);
	}
	// Each object of a list by id written (its vtable's write), by its slots
	// in turn as far as its last, which each write could change.
	bool write_list(IdList list) {
		for (int32_t id = 0; id <= list.last(); ++id)
			if (const uint32_t object = list.object(id))
				if (!add(DataIO(c, object).write(c, civ3::gaddr<void>(here())))) return false;
		return true;
	}
	// `count` objects read into a list (emptied before): each one allocated
	// and constructed by `make` (or 0 where the allocation failed, whose
	// vtable the original then calls through), read (its vtable's read) and
	// put in the list at the id its record gives; `each` then sees it.
	template <class Object, class Make, class Each>
	bool read_list(IdList list, const civ3::Field<int32_t>& count, uint32_t size, Make make, Each each) {
		for (int32_t i = 0; i < count; ++i) {
			const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, size).addr;
			const Object object = block ? make(Object(c, block)) : Object(c, 0);
			if (!add(object.io().read(c, civ3::gaddr<void>(here())))) return false;
			civ3::id_list::put(c, 0, list, object.id(), object.addr);
			each(object);
		}
		progress();
		return true;
	}
	// The same into a list emptied first.
	template <class Object, class Make> bool read_list(IdList list, const civ3::Field<int32_t>& count, uint32_t size, Make make) {
		clear(c, list);
		return read_list<Object>(list, count, size, make, [](Object) {});
	}
};

// A constructor that returns the object.
template <auto Construct> auto constructed(Cpu& c) {
	return [&c](civ3::MapBuilding building) { return civ3::direct<Construct>(c, building); };
}

// GAME's save_nonce from rand(): its remainder by 1024 as the original's
// signed modulo leaves it, of which the low word is kept.
int32_t nonce(uint32_t r) { return (static_cast<int32_t>(r) % 1024) & 0xffff; }

// A player's unit count, which a corrupt save leaves below 0, given to the
// game's count and cleared, with the debug string.
void fix_unit_count(Cpu& c, const Player& p) {
	if (p.unit_count() >= 0) return;
	platform::process::debug_output(c, ::source_literals::str_fixing_corrupt_save.ptr().addr);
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
	civ3::direct<civ3::units::animation_path>(c, civ3::the_scenario(c), civ3::Unit(c, u.addr),
		civ3::player(c, u32(owner)).era(), civ3::temp_str(c).addr, owner);
	const civ3::Animation a = u.animation();
	civ3::direct<civ3::engine::unit_art_load_animation>(c, civ3::UnitArt(c, civ3::the_unit_art(c).addr),
		civ3::temp_str(c).addr, civ3::Animation(c, a.addr), u.owner(), 0xffffffff, 1, true);
	if (a.holds_art()) {
		const int32_t x = u.x(), y = u.y();
		a.tile_y() = y;
		a.tile_x() = x;
		civ3::direct<civ3::engine::animation_set_position>(c, civ3::Animation(c, a.addr),
			static_cast<int32_t>(u32(x) << pixels_x_shift) / 2, static_cast<int32_t>(u32(y) << pixels_y_shift) / 2);
		civ3::direct<civ3::engine::animation_hold_position>(c, civ3::Animation(c, a.addr));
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
	civ3::direct<civ3::game::deferred_deletions_flush>(c);
	civ3::direct<civ3::ui::main_screen_select_unit>(c, civ3::the_main_screen(c), 0u, 0u);
}

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

} // namespace

uint32_t civ3::save::serialize_game_data(rc::Cpu& c, gaddr<uint8_t> at, bool write) {
	Records r{c, at.addr, write};
	const Game game = the_game(c);
	const auto world = [&] { return r.serialize(the_map(c).world_record()); };
	if (!write) civ3::direct<civ3::game::deferred_deletions_flush>(c);
	if (!r.serialize(the_scenario(c).io())) return 0;
	if (write)
		game.save_nonce() = nonce(civ3::direct<civ3::crt::rand>(c));
	else
		r.progress();
	if (!r.serialize(game.io())) return 0;
	r.progress();
	if (!r.serialize(console_record(c))) return 0;
	r.progress();
	if (save_minor(c) >= first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	for (uint32_t i = 0; i < Player::count; ++i) {
		const Player p = player(c, i);
		if (!r.serialize(p.io())) return 0;
		fix_unit_count(c, p);
	}
	r.progress();
	if (save_minor(c) < first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	uint32_t selected = 0;
	if (write) {
		if (!r.write_list(the_unit_list(c)) || !r.write_list(the_city_list(c)) ||
		    !r.write_list(colonies(c)))
			return 0;
	} else {
		// The units' list is emptied with the animator's and the tiles' chains.
		empty_units(c);
		const auto place = [&](Unit unit) { place_unit(c, unit, selected); };
		const auto make_unit = [&](Unit unit) {
			direct<units::construct_base>(c, unit);
			unit.io().vtable() = CIV3_VTABLE(unit_vtable).addr;
			unit.item_vtable() = CIV3_VTABLE(unit_item_vtable);
			return unit;
		};
		const auto make_city = [&](City city) {
			direct<game::city_base_construct>(c, city);
			city.io().vtable() = CIV3_VTABLE(city_vtable).addr;
			city.item_vtable() = CIV3_VTABLE(city_item_vtable).addr;
			return city;
		};
		if (!r.read_list<Unit>(the_unit_list(c), game.unit_count(), unit_size, make_unit, place) ||
		    !r.read_list<City>(the_city_list(c), game.city_count(), city_size, make_city) ||
		    !r.read_list<MapBuilding>(colonies(c), game.colony_count(), small_building_size,
		                 constructed<game::colony_construct>(c)))
			return 0;
	}
	{
		const uint32_t from = write ? saved_folder(c).addr : r.here();
		const uint32_t to = write ? r.here() : saved_folder(c).addr;
		Bytes(c, to).copy_forward(c, Bytes(c, from), scenario_bytes);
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
		const DataIO record(c, p.addr);
		if (!r.add(write ? direct<engine::dataio_write>(c, record, r.here())
		                 : direct<engine::dataio_read>(c, record, r.here()))) return 0;
	}
	const Tutorial tutorial = the_tutorial(c);
	if (write) {
		if (!r.add(static_cast<uint32_t>(direct<history::write>(c, the_history(c), gaddr<uint8_t>(r.here()))))) return 0;
		if (!r.add(civ3::direct<civ3::engine::dataio_write>(c, civ3::DataIO(c, tutorial.addr), r.here()))) return 0;
	} else {
		civ3::direct<civ3::ui::palace_view_reset>(c, net::screens::palace_view(c));
		r.progress();
		civ3::direct<civ3::game::history_clear>(c, civ3::the_history(c));
		if (!r.add(static_cast<uint32_t>(direct<history::read>(c, the_history(c), gaddr<const uint8_t>(r.here()))))) return 0;
		r.progress();
		if (!multiplayer(c) && tutorial.on()) direct<tutorial::unload>(c, tutorial);
		if (!r.add(civ3::direct<civ3::engine::dataio_read>(c, civ3::DataIO(c, tutorial.addr), r.here()))) return 0;
		if (!multiplayer(c) && tutorial.on()) {
			direct<tutorial::set_on>(c, tutorial, false);
			direct<tutorial::load>(c, tutorial);
		}
		r.progress();
	}
	if (!r.serialize(faxx_record(c))) return 0;
	r.progress();
	if (!r.serialize(the_replay(c).io())) return 0;
	r.progress();
	const bool network = save_minor(c) >= first_minor_with_network;
	if (network && !r.add(the_mp_object(c).queue().io().serialize_record(c, write, gaddr<void>(r.here()))))
		return 0;
	r.progress();
	if (network) {
		const uint32_t n = civ3::direct<civ3::engine::dataio_serialize>(c, the_mp_object(c).io(),
			static_cast<bool>(write), r.here());
		if (!n) return 0;
		if (!write) {
			Field<int32_t> rewound = civ3::the_mp_object(c).step();
			const auto v = static_cast<int32_t>(u32(rewound) - mp_load_rewind);
			rewound = v < 0 ? 0 : v;
		}
		r.add(n);
	}
	if (write)
		return r.write_list(airbases(c)) && r.write_list(victory_locations(c)) &&
		               r.write_list(radar_towers(c)) && r.write_list(outposts(c))
		           ? r.total
		           : 0;
	r.progress();
	if (!r.read_list<MapBuilding>(airbases(c), game.airbase_count(), airbase_size, constructed<game::airfield_construct>(c)) ||
	    !r.read_list<MapBuilding>(victory_locations(c), game.victory_location_count(), small_building_size,
	                 constructed<game::victory_location_construct>(c)) ||
	    !r.read_list<MapBuilding>(radar_towers(c), game.radar_tower_count(), small_building_size,
	                 constructed<game::radar_tower_construct>(c)) ||
	    !r.read_list<MapBuilding>(outposts(c), game.outpost_count(), small_building_size,
	                 constructed<game::outpost_construct>(c)))
		return 0;
	const MainScreen screen = civ3::the_main_screen(c);
	if (!screen.city_font()) civ3::direct<civ3::ui::main_screen_start_turns>(c, civ3::MainScreen(c, screen.addr));
	direct<rebuild_trade_network>(c);
	civ3::direct<civ3::ui::diplomacy_form_reset>(c, civ3::the_diplomacy_form(c));
	direct<reset_screens>(c);
	r.progress();
	if (!(game.flags() & Game::keep_random_state)) game.random().state() = platform::timer::milliseconds(c);
	if (selected) direct<ui::main_screen_select_unit>(c, screen, selected, 0u);
	return r.total;
}

void civ3::save::rebuild_trade_network(rc::Cpu& c) {
	platform::process::debug_output(c, ::civ3::source_literals::str_building_trade_network.ptr().addr);
	const Game game = the_game(c);
	const auto in_game = [&](const Player& p) { return (game.player_bits() & (1u << (u32(p.id()) & 31))) != 0; };
	// Players 1 to 31: the barbarians have no network.
	for (uint32_t i = 1; i < Player::count; ++i)
		if (const Player p = player(c, i); in_game(p)) civ3::direct<civ3::players::recompute_auto_improvements>(c,
			civ3::Player(c, p.addr));
	for (uint32_t i = 1; i < Player::count; ++i)
		if (in_game(player(c, i)))
			(civ3::direct<civ3::trade_net::recompute_player_connections>(c, civ3::the_trade_net(c),
				static_cast<int32_t>(i), false, false, static_cast<int32_t>(0xffffffff)), civ3::previous_result(c));
	civ3::direct<civ3::trade_net::recompute_resources>(c, civ3::the_trade_net(c), true);
}

void civ3::save::reset_screens(rc::Cpu& c) {
	direct<ui::domestic_advisor_reset_for_game>(c, ui::domestic_advisor_state(c));
	direct<ui::trade_advisor_reset_for_game>(c, the_trade_advisor(c));
	direct<ui::military_advisor_reset_for_game>(c, ui::military_advisor_state(c));
	direct<ui::foreign_advisor_reset_for_game>(c, ui::foreign_advisor_state(c));
	direct<ui::culture_advisor_reset_for_game>(c, ui::culture_advisor_state(c));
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
	const TextReader reader = Frame(c).local<TextReader>(0x228);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	const auto destruct = [&](uint32_t at) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, at, reader);
	};
	if (self.on()) {
		destruct(depth);
		return 0;
	}
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c),
	                                                            gaddr<const char>(::civ3::image_strings::tutorial_file(c).get()), true);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, path.addr,
		::source_literals::str_variables.ptr().addr)) != 0) {
		destruct(depth);
		return 1;
	}
	for (uint32_t k = 0; k < 4; ++k) {
		const Bytes line(c, direct_at<engine::text_reader_read_line>(c, reading, reader));
		const uint32_t size = static_cast<uint32_t>(line.str().size()) + 1;
		const uint32_t text = direct_at<crt::operator_new>(c, reading, size).addr;
		self.texts()[k] = text;
		Bytes(c, text).copy(line, size);
	}
	civ3::direct_at<civ3::engine::text_reader_close>(c, reading, reader);
	self.on() = 1;
	destruct(reading);
	return 0;
}

CIV3_ADAPTER(tutorial_unload, civ3::tutorial::unload);
CIV3_ADAPTER(tutorial_load, civ3::tutorial::load);
CIV3_ADAPTER(tutorial_set_on, civ3::tutorial::set_on);
