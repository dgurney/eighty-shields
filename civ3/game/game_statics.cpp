// The static constructors of the game's global lists, tables and constants,
// which the C runtime's table of initialisers (0x00680004) runs once before
// WinMain, and the destructors that they give atexit, which its exit calls
// on each walk of its callbacks, last registered first. What a constructor
// that writes no more than its globals returns no caller reads.
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/id_list.h"
#include "civ3/game/replay.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_RECOMPILED(remark);
CIV3_RECOMPILED(remark_parse_command_line);
CIV3_HAND_WRITTEN(opengl_construct);
CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(preferences_construct);
CIV3_HAND_WRITTEN(tile_construct);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(citizen_art_construct);
CIV3_HAND_WRITTEN(flak_units_construct);
CIV3_HAND_WRITTEN(game_construct);
CIV3_RECOMPILED(game_base_construct);
CIV3_RECOMPILED(campaign_record_destruct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_RECOMPILED(history_construct);
CIV3_RECOMPILED(unit_art_construct);
CIV3_HAND_WRITTEN(int_vector_construct_empty);
CIV3_RECOMPILED(victory_status_construct);

namespace {

namespace globals = civ3::globals;
namespace entries = civ3::entries;

uint32_t at_exit(rc::Cpu& c, uint32_t destroy) { return civ3::call(c, civ3_atexit, {destroy}); }

// A global constructed by its class's constructor (thiscall, no arguments).
uint32_t object(rc::Cpu& c, rc::HostFn construct, uint32_t global, uint32_t destroy) {
	civ3::call_method(c, construct, global);
	return at_exit(c, destroy);
}

// A list by id as its constructor leaves it: empty, with no slots.
void empty_id_list(rc::Cpu& c, uint32_t list, uint32_t vtable) {
	const civ3::IdList l(c, list);
	l.vtable() = vtable;
	l.slots().set(0);
	l.free_head() = -1;
	l.free_count() = 0;
	l.last() = -1;
	l.capacity() = 0;
}

// A colour of three dwords (red, green and blue), which the spaceship
// screen adds to its parts' glow.
void color(rc::Cpu& c, uint32_t at, int32_t r, int32_t g, int32_t b) {
	rc::wr32(c.mem, at, static_cast<uint32_t>(r));
	rc::wr32(c.mem, at + 4, static_cast<uint32_t>(g));
	rc::wr32(c.mem, at + 8, static_cast<uint32_t>(b));
}

} // namespace

// The spaceship screen's two colours (civ3/ui/advisor_spaceship.cpp), each
// its own static constructor, and a copy of them that another of the
// screen's sources defines and nothing reads.
CIV3_CDECL(spaceship_colors_initialize) {
	color(c, globals::spaceship_colors, -0x44, 0x73, 0x34);
	return c.eax;
}
CIV3_CDECL(spaceship_ready_colors_initialize) {
	color(c, globals::spaceship_colors + 0xc, 0x17, 0x5d, 0x40);
	return c.eax;
}
CIV3_CDECL(unread_spaceship_colors_initialize) {
	color(c, globals::unread_spaceship_colors, -0x44, 0x73, 0x34);
	return c.eax;
}
CIV3_CDECL(unread_spaceship_ready_colors_initialize) {
	color(c, globals::unread_spaceship_colors + 0xc, 0x17, 0x5d, 0x40);
	return c.eax;
}

// The saved game's GUID starts as GUID_NULL. The copy goes through eax, ecx
// and edx, which no caller reads.
CIV3_CDECL(save_guid_initialize) {
	civ3::copy_forward(c, globals::save_guid, globals::guid_null, 16);
	return c.eax;
}

// The game's lists by id, empty, each with the destructor that frees its
// slots.
CIV3_CDECL(city_list_initialize) {
	empty_id_list(c, globals::city_list, globals::city_id_list_vtable);
	return at_exit(c, entries::city_list_destroy);
}
CIV3_CDECL(colony_list_initialize) {
	empty_id_list(c, globals::colony_list, globals::colony_id_list_vtable);
	return at_exit(c, entries::colony_list_destroy);
}
CIV3_CDECL(airbase_list_initialize) {
	empty_id_list(c, globals::airbase_list, globals::airbase_id_list_vtable);
	return at_exit(c, entries::airbase_list_destroy);
}
CIV3_CDECL(radar_tower_list_initialize) {
	empty_id_list(c, globals::radar_tower_list, globals::radar_tower_id_list_vtable);
	return at_exit(c, entries::radar_tower_list_destroy);
}
CIV3_CDECL(outpost_list_initialize) {
	empty_id_list(c, globals::outpost_list, globals::outpost_id_list_vtable);
	return at_exit(c, entries::outpost_list_destroy);
}
CIV3_CDECL(victory_location_list_initialize) {
	empty_id_list(c, globals::victory_location_list, globals::victory_location_id_list_vtable);
	return at_exit(c, entries::victory_location_list_destroy);
}
CIV3_CDECL(unit_list_initialize) {
	empty_id_list(c, globals::unit_list, globals::unit_id_list_vtable);
	return at_exit(c, entries::unit_list_destroy);
}
CIV3_CDECL(deferred_deletions_initialize) {
	empty_id_list(c, globals::deferred_deletions, globals::deferred_deletions_vtable);
	return at_exit(c, entries::deferred_deletions_destroy);
}
// The tiles' chains of units: a list by id too, with the id that a lookup
// outside its slots gives, 0 until the game's start sets it to -1.
CIV3_CDECL(tile_units_initialize) {
	const civ3::TileUnits l = civ3::the_tile_units(c);
	empty_id_list(c, l.addr, globals::tile_units_vtable);
	l.no_unit() = 0;
	return at_exit(c, entries::tile_units_destroy);
}

// A global whose destructor is empty, which atexit is given all the same.
CIV3_CDECL(trivial_static_initialize) { return at_exit(c, entries::trivial_static_destroy); }
CIV3_CDECL(trivial_static_destroy) { return c.eax; }

// The objects whose constructors are inlined: a vtable and the fields the
// constructor sets.
CIV3_CDECL(advisor_words_initialize) {
	rc::wr32(c.mem, globals::advisor_words, globals::advisor_words_vtable);
	return at_exit(c, entries::advisor_words_destroy);
}
// The path finder's dword at 0x18, which nothing else writes, and its
// building flags.
CIV3_CDECL(path_finder_initialize) {
	rc::wr32(c.mem, globals::path_finder, globals::path_finder_vtable);
	rc::wr32(c.mem, globals::path_finder + 0x18, 0);
	rc::wr32(c.mem, globals::path_finder_building_flags, 0);
	return at_exit(c, entries::path_finder_destroy);
}
// The trade network without its arrays: their pointers null.
CIV3_CDECL(trade_net_initialize) {
	const civ3::TradeNet net(c, globals::trade_net);
	net.vtable() = globals::trade_net_vtable;
	net.per_tile().set(0);
	net.kept_steps().set(0);
	net.kept_frontier().set(0);
	net.steps().set(0);
	net.frontier().set(0);
	return at_exit(c, entries::trade_net_destroy);
}
// The stealth attack's candidates (unit_choose_stealth_target), an empty
// vector. Its allocator, an empty class's byte, is copied from the top byte
// of the dword that `push ecx` reserves: ecx's on entry, which nothing reads.
CIV3_CDECL(stealth_target_candidates_initialize) {
	const civ3::biq::IntVector v(c, globals::stealth_target_candidates);
	v.allocator() = static_cast<uint8_t>(c.ecx >> 24);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return at_exit(c, entries::stealth_target_candidates_destroy);
}

// The arrays of objects, through the C runtime's array iterators.
CIV3_CDECL(players_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(globals::players), 0x20e4, 32,
	                                                        entries::player_construct, entries::player_destruct);
	return at_exit(c, entries::players_destroy);
}
CIV3_CDECL(cursor_sprites_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(globals::cursor_sprites), 0x2c, 23,
	                                                        entries::sprite_construct, entries::sprite_destruct);
	return at_exit(c, entries::cursor_sprites_destroy);
}
CIV3_CDECL(palaces_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(globals::palaces), 0xb0, 32,
	                                                        entries::palace_construct, entries::dataio_only_destruct);
	return at_exit(c, entries::palaces_destroy);
}

// The destructor of the classes whose own destructor is DataIO's alone (the
// palaces' and others' that the linker folded into one).
CIV3_THISCALL(dataio_only_destruct, 0) { return civ3::call_method(c, civ3_dataio_destruct, c.ecx); }

// The debug remarks' group MAIN, as the remarks' add of a group adds one,
// then the groups that the command line's /R switches turn on. MAIN is the
// first group already: the image's table holds it alone, and the only other
// add (the network layer's NetWork, 0x00499810, an initialiser before this
// one) puts its group after it. So the add finds it at 0 and goes on.
CIV3_CDECL(remark_groups_initialize) {
	rc::wr32(c.mem, globals::remark_groups_enabled, 0);
	rc::wr32(c.mem, globals::remark_groups_enabled + 4, 0);
	const uint32_t line = civ3::call_import(c, civ3::imports::GetCommandLineA);
	civ3::call(c, civ3_remark_parse_command_line, {line});
	const uint32_t r = civ3::call(c, civ3_remark,
	                              {1, globals::str_adding_remark_group, 0, rc::rd32(c.mem, globals::remark_group_main)});
	// What remark kept of its return address.
	rc::wr32(c.mem, globals::remark_return_address, 0);
	return r;
}

// The game, its base's constructor's object with the game's own vtable.
CIV3_THISCALL(game_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_game_base_construct, self);
	rc::wr32(c.mem, self, globals::game_vtable);
	return self;
}

// An int vector with no storage. The allocator, an empty class, takes the
// byte at esp+3 after the original's `push ecx`: the top byte of `this`.
CIV3_THISCALL(int_vector_construct_empty, 0) {
	const civ3::biq::IntVector v(c, c.ecx);
	v.allocator() = static_cast<uint8_t>(c.ecx >> 24);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return v.addr;
}

// The objects constructed by their classes' constructors.
CIV3_CDECL(unit_art_initialize) { return object(c, civ3_unit_art_construct, globals::unit_art, entries::unit_art_destroy); }
CIV3_CDECL(citizen_art_initialize) { return object(c, civ3_citizen_art_construct, globals::citizen_art, entries::citizen_art_destroy); }
CIV3_CDECL(input_timer_initialize) { return object(c, civ3_timer_construct, globals::input_timer, entries::input_timer_destroy); }
CIV3_CDECL(lava_initialize) { return object(c, civ3_int_vector_construct_empty, globals::lava, entries::lava_destroy); }
CIV3_CDECL(game_initialize) { return object(c, civ3_game_construct, globals::game, entries::game_destroy); }
CIV3_CDECL(opengl_renderer_initialize) { return object(c, civ3_opengl_construct, globals::opengl_renderer, entries::opengl_renderer_destroy); }
CIV3_CDECL(history_initialize) { return object(c, civ3_history_construct, globals::history, entries::history_destroy); }
CIV3_CDECL(victory_status_initialize) { return object(c, civ3_victory_status_construct, globals::victory_status, entries::victory_status_destroy); }
CIV3_CDECL(static_palette_initialize) { return object(c, civ3_palette_construct, globals::static_palette, entries::static_palette_destroy); }
CIV3_CDECL(preferences_initialize) { return object(c, civ3_preferences_construct, globals::p_key_object, entries::preferences_destroy); }
CIV3_CDECL(replay_vector_initialize) { return object(c, civ3_int_vector_construct_empty, globals::replay_vector, entries::replay_vector_destroy); }
CIV3_CDECL(flak_units_initialize) { return object(c, civ3_flak_units_construct, globals::flak_units, entries::flak_units_destroy); }
CIV3_CDECL(dummy_tile_initialize) { return object(c, civ3_tile_construct, globals::dummy_tile, entries::dummy_tile_destroy); }
CIV3_CDECL(campaign_record_initialize) {
	civ3::direct<civ3::hall_of_fame::record_construct>(c, civ3::CampaignRecord(c, globals::campaign_record));
	return at_exit(c, entries::campaign_record_destroy);
}
CIV3_CDECL(replay_initialize) {
	civ3::direct<civ3::replay::construct>(c, civ3::Replay(c, globals::replay));
	return at_exit(c, entries::replay_destroy);
}

// Their destroyers, each its class's destructor on its global.
CIV3_CDECL(input_timer_destroy) { return civ3::call_method(c, civ3_timer_destruct, globals::input_timer); }
CIV3_CDECL(lava_destroy) { return civ3::direct<civ3::units::int_vector_destruct>(c, civ3::biq::IntVector(c, globals::lava)); }
CIV3_CDECL(campaign_record_destroy) { return civ3::call_method(c, civ3_campaign_record_destruct, globals::campaign_record); }

// A network game's join: no name, nothing to connect to (the empty string
// appended to what the loader left, zeros), not direct and not pending.
CIV3_CDECL(mp_join_initialize) {
	rc::wr8(c.mem, globals::mp_join_name, 0);
	const uint32_t end = globals::mp_join_connect + static_cast<uint32_t>(std::strlen(civ3::ptr(c, globals::mp_join_connect)));
	rc::wr8(c.mem, end, rc::rd8(c.mem, globals::str_none));
	rc::wr8(c.mem, globals::mp_join_direct, 0);
	rc::wr8(c.mem, globals::mp_join_pending, 0);
	return c.eax;
}
