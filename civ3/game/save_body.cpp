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

namespace {

using civ3::DataIO;
using civ3::Game;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
CIV3_GLOBAL(console_record, cnsl, DataIO);
CIV3_GLOBAL(saved_folder, saved_search_folder, char[0x100]);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A list emptied as the original inlines id_list_clear(0): its free list and
// last cleared, then where it has slots each one freed and its object, if
// any, deleted through its item (the item's scalar deleting destructor).
void clear(const IdList& list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const civ3::IdItem item(list.slots()[u32(i)].item()); item) item.delete_with(1);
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
// A tile's place in the map's pixels: its x * 64, y * 32, as the halves of
// x * 128 and y * 64 the original computes.
constexpr uint32_t pixels_x_shift = 7, pixels_y_shift = 6;

// What the records go through: the buffer, the bytes done, and the way.
struct Records {
		civ3::gaddr<uint8_t> at;
	bool write;
	uint32_t total = 0;

	civ3::gaddr<uint8_t> here() const { return at + static_cast<int32_t>(total); }
	// A record's bytes added, false where it failed (0).
	bool add(uint32_t n) {
		total += n;
		return n != 0;
	}
	// DataIO's serialize(write, bytes) of a static object.
	bool serialize(DataIO record) {
		return add(civ3::engine::dataio_serialize(record, write, here()));
	}
	// The message log's progress bar, a step of a load's.
	void progress() const {
		if (!write) civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
	}
	// Each object of a list by id written (its vtable's write), by its slots
	// in turn as far as its last, which each write could change.
	bool write_list(IdList list) {
		for (int32_t id = 0; id <= list.last(); ++id)
			if (const DataIO object = list.at_address<DataIO>(list.object(id)))
				if (!add(object.write(here()))) return false;
		return true;
	}
	// `count` objects read into a list (emptied before): each one allocated
	// and constructed by `make` (or 0 where the allocation failed, whose
	// vtable the original then calls through), read (its vtable's read) and
	// put in the list at the id its record gives; `each` then sees it.
	template <class Object, class Make, class Each>
	bool read_list(IdList list, const civ3::Field<int32_t>& count, Make make, Each each) {
		for (int32_t i = 0; i < count; ++i) {
			const Object block(civ3::crt::operator_new(sizeof(typename Object::Layout)).template as<Object>());
			const Object object = block ? make(block) : Object::none();
			if (!add(object.io().read(here()))) return false;
			civ3::id_list::put(list, object.id(), object.ptr());
			each(object);
		}
		progress();
		return true;
	}
	// The same into a list emptied first.
	template <class Object, class Make> bool read_list(IdList list, const civ3::Field<int32_t>& count, Make make) {
		clear(list);
		return read_list<Object>(list, count, make, [](Object) {});
	}
};

// A constructor that returns the object.
template <auto Construct> auto constructed() {
	return [](civ3::MapBuilding building) { return Construct(building); };
}

// GAME's save_nonce from rand(): its remainder by 1024 as the original's
// signed modulo leaves it, of which the low word is kept.
int32_t nonce(uint32_t r) { return (static_cast<int32_t>(r) % 1024) & 0xffff; }

// A player's unit count, which a corrupt save leaves below 0, given to the
// game's count and cleared, with the debug string.
void fix_unit_count(const Player& p) {
	if (p.unit_count() >= 0) return;
	platform::process::debug_output(civ3::host_text(::source_literals::str_fixing_corrupt_save.ptr()));
	const int32_t n = p.unit_count();
	p.unit_count() = 0;
	civ3::the_game().unit_count() += n < 0 ? static_cast<int32_t>(0u - u32(n)) : n;
}

// A unit just read: on its tile's chain, its animation's art loaded, its
// animation placed on its tile where it has holds_art set, and its state
// moved to the current numbering in an older save.
void place_unit(const Unit& u, Unit& selected) {
	const civ3::Map map = civ3::the_map();
	// The tile's index as map_tile_at computes it; the original asks
	// map_tile for it twice, once for get_unit and once for the field.
	const uint32_t half_width = u32(map.width() >> 1);
	const uint32_t index = (half_width * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
	const civ3::Tile tile = civ3::map::tile(map, static_cast<int32_t>(index));
	civ3::tile_units::enter(u, tile);
	const int32_t owner = u.owner();
	civ3::units::animation_path(civ3::the_scenario(), u, civ3::player(u32(owner)).era(), civ3::temp_str().ptr(), owner);
	const civ3::Animation a = u.animation();
	civ3::engine::unit_art_load_animation(civ3::the_unit_art(), civ3::temp_str().ptr(), a, u.owner(), 0xffffffff, 1, true);
	if (a.holds_art()) {
		const int32_t x = u.x(), y = u.y();
		a.tile_y() = y;
		a.tile_x() = x;
		civ3::engine::animation_set_position(a, static_cast<int32_t>(u32(x) << pixels_x_shift) / 2, static_cast<int32_t>(u32(y) << pixels_y_shift) / 2);
		civ3::engine::animation_hold_position(a);
		a.object().set(u.ptr());
	}
	if (civ3::save_minor() < first_minor_with_new_states && u.state() >= first_moved_state)
		u.state() += moved_states_by;
	if (u.selected()) selected = u;
}

// The units emptied before the load's: the animator's, the unit list's and
// the tiles' chains (whose slots the original takes as there).
void empty_units() {
	civ3::ui::animator_reset(civ3::the_animator());
	clear(civ3::the_unit_list());
	const civ3::TileUnits chains = civ3::the_tile_units();
	chains.free_head() = -1;
	chains.free_count() = 0;
	chains.last() = -1;
	for (int32_t i = 0; i < chains.capacity(); ++i) {
		chains.slots()[u32(i)].next() = -1;
		chains.slots()[u32(i)].unit() = 0;
	}
	civ3::game::deferred_deletions_flush();
	civ3::ui::main_screen_select_unit(civ3::the_main_screen(), Unit::none(), 0u);
}

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

} // namespace

uint32_t civ3::save::serialize_game_data(gaddr<uint8_t> at, bool write) {
	Records r{at, write};
	const Game game = the_game();
	const auto world = [&] { return r.serialize(the_map().world_record()); };
	if (!write) civ3::game::deferred_deletions_flush();
	if (!r.serialize(the_scenario().io())) return 0;
	if (write)
		game.save_nonce() = nonce(civ3::crt::rand());
	else
		r.progress();
	if (!r.serialize(game.io())) return 0;
	r.progress();
	if (!r.serialize(console_record())) return 0;
	r.progress();
	if (save_minor() >= first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	for (uint32_t i = 0; i < Player::count; ++i) {
		const Player p = player(i);
		if (!r.serialize(p.io())) return 0;
		fix_unit_count(p);
	}
	r.progress();
	if (save_minor() < first_minor_with_early_world) {
		if (!world()) return 0;
		r.progress();
	}
	Unit selected = Unit::none();
	if (write) {
		if (!r.write_list(the_unit_list()) || !r.write_list(the_city_list()) ||
		    !r.write_list(colonies()))
			return 0;
	} else {
		// The units' list is emptied with the animator's and the tiles' chains.
		empty_units();
		const auto place = [&](Unit unit) { place_unit(unit, selected); };
		const auto make_unit = [&](Unit unit) {
			units::construct_base(unit);
			unit.io().vtable() = CIV3_VTABLE(unit_vtable);
			unit.item_vtable() = CIV3_VTABLE(unit_item_vtable);
			return unit;
		};
		const auto make_city = [&](City city) {
			game::city_base_construct(city);
			city.io().vtable() = CIV3_VTABLE(city_vtable);
			city.item_vtable() = CIV3_VTABLE(city_item_vtable);
			return city;
		};
		if (!r.read_list<Unit>(the_unit_list(), game.unit_count(), make_unit, place) ||
		    !r.read_list<City>(the_city_list(), game.city_count(), make_city) ||
		    !r.read_list<MapBuilding>(colonies(), game.colony_count(),
		                 constructed<game::colony_construct>()))
			return 0;
	}
	{
		const gaddr<uint8_t> from = write ? saved_folder().ptr().as<uint8_t>() : r.here();
		const gaddr<uint8_t> to = write ? r.here() : saved_folder().ptr().as<uint8_t>();
		Bytes(to).copy_forward(Bytes(from), scenario_bytes);
		r.total += scenario_bytes;
		if (!write) {
			r.progress();
			if (save_minor() < first_minor_without_slack) r.total += old_scenario_slack;
			r.progress();
		}
	}
	for (uint32_t i = 0; i < Palace::count; ++i) {
		const Palace p = the_palaces()[i];
		if (!write) civ3::palaces::reset(p);
		const DataIO record = p.as<DataIO>();
		if (!r.add(write ? engine::dataio_write(record, r.here())
		                 : engine::dataio_read(record, r.here()))) return 0;
	}
	const Tutorial tutorial = the_tutorial();
	if (write) {
		if (!r.add(static_cast<uint32_t>(history::write(the_history(), r.here())))) return 0;
		if (!r.add(civ3::engine::dataio_write(tutorial.as<civ3::DataIO>(), r.here()))) return 0;
	} else {
		civ3::ui::palace_view_reset(net::screens::palace_view());
		r.progress();
		civ3::game::history_clear(civ3::the_history());
		if (!r.add(static_cast<uint32_t>(history::read(the_history(), r.here())))) return 0;
		r.progress();
		if (!multiplayer() && tutorial.on()) tutorial::unload(tutorial);
		if (!r.add(civ3::engine::dataio_read(tutorial.as<civ3::DataIO>(), r.here()))) return 0;
		if (!multiplayer() && tutorial.on()) {
			tutorial::set_on(tutorial, false);
			tutorial::load(tutorial);
		}
		r.progress();
	}
	if (!r.serialize(faxx_record())) return 0;
	r.progress();
	if (!r.serialize(the_replay().io())) return 0;
	r.progress();
	const bool network = save_minor() >= first_minor_with_network;
	if (network && !r.add(the_mp_object().queue().io().serialize_record(write, r.here())))
		return 0;
	r.progress();
	if (network) {
		const uint32_t n = civ3::engine::dataio_serialize(the_mp_object().io(), static_cast<bool>(write), r.here());
		if (!n) return 0;
		if (!write) {
			Field<int32_t> rewound = civ3::the_mp_object().step();
			const auto v = static_cast<int32_t>(u32(rewound) - mp_load_rewind);
			rewound = v < 0 ? 0 : v;
		}
		r.add(n);
	}
	if (write)
		return r.write_list(airbases()) && r.write_list(victory_locations()) &&
		               r.write_list(radar_towers()) && r.write_list(outposts())
		           ? r.total
		           : 0;
	r.progress();
	if (!r.read_list<MapBuilding>(airbases(), game.airbase_count(), constructed<game::airfield_construct>()) ||
	    !r.read_list<MapBuilding>(victory_locations(), game.victory_location_count(),
	                 constructed<game::victory_location_construct>()) ||
	    !r.read_list<MapBuilding>(radar_towers(), game.radar_tower_count(),
	                 constructed<game::radar_tower_construct>()) ||
	    !r.read_list<MapBuilding>(outposts(), game.outpost_count(),
	                 constructed<game::outpost_construct>()))
		return 0;
	const MainScreen screen = civ3::the_main_screen();
	if (!screen.city_font()) civ3::ui::main_screen_start_turns(screen);
	rebuild_trade_network();
	civ3::ui::diplomacy_form_reset(civ3::the_diplomacy_form());
	reset_screens();
	r.progress();
	if (!(game.flags() & Game::keep_random_state)) game.random().state() = platform::timer::milliseconds();
	if (selected) ui::main_screen_select_unit(screen, selected, 0u);
	return r.total;
}

void civ3::save::rebuild_trade_network() {
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_building_trade_network.ptr()));
	const Game game = the_game();
	const auto in_game = [&](const Player& p) { return (game.player_bits() & (1u << (u32(p.id()) & 31))) != 0; };
	// Players 1 to 31: the barbarians have no network.
	for (uint32_t i = 1; i < Player::count; ++i)
		if (const Player p = player(i); in_game(p)) civ3::players::recompute_auto_improvements(p);
	for (uint32_t i = 1; i < Player::count; ++i)
		if (in_game(player(i)))
			civ3::trade_net::recompute_player_connections(civ3::the_trade_net(), static_cast<int32_t>(i), false, false, static_cast<int32_t>(0xffffffff));
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), true);
}

void civ3::save::reset_screens() {
	ui::domestic_advisor_reset_for_game(ui::domestic_advisor_state());
	ui::trade_advisor_reset_for_game(the_trade_advisor());
	ui::military_advisor_reset_for_game(ui::military_advisor_state());
	ui::foreign_advisor_reset_for_game(ui::foreign_advisor_state());
	ui::culture_advisor_reset_for_game(ui::culture_advisor_state());
}

void civ3::tutorial::unload(Tutorial self) {
	if (!self.on()) return;
	for (uint32_t k = 0; k < 4; ++k) {
		crt::operator_delete(self.texts()[k].get());
		self.texts()[k] = 0;
	}
	self.on() = 0;
}

uint32_t civ3::tutorial::set_on(Tutorial self, bool on) {
	if (on) return self.on() ? 0 : load(self);
	unload(self);
	return 0;
}

uint32_t civ3::tutorial::load(Tutorial self) {
	// The reader is a local of the original's frame, below its saved ebx;
	// the reads go on below the three registers more it saves.
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::engine::text_reader_construct(reader);
	const auto destruct = [&]() {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
	};
	if (self.on()) {
		destruct();
		return 0;
	}
	civ3::engine::text_reader_init(reader, 0x104);
	const gaddr<char> path = paths::scenario_resolve(the_scenario(), ::civ3::image_strings::tutorial_file().get(), true);
	if (static_cast<uint32_t>(civ3::engine::text_reader_open(reader, path, ::source_literals::str_variables.ptr())) != 0) {
		destruct();
		return 1;
	}
	for (uint32_t k = 0; k < 4; ++k) {
		const Bytes line(engine::text_reader_read_line(reader));
		const uint32_t size = static_cast<uint32_t>(line.str().size()) + 1;
		const civ3::gaddr<char> text = crt::operator_new(size).as<char>();
		self.texts()[k] = text;
		Bytes(text).copy(line, size);
	}
	civ3::engine::text_reader_close(reader);
	self.on() = 1;
	destruct();
	return 0;
}

