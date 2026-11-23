// The static constructors of the game's global lists, tables and constants,
// which the C runtime's table of initialisers (0x00680004) runs once before
// WinMain, and the destructors that they give atexit, which its exit calls
// on each walk of its callbacks, last registered first. What a constructor
// that writes no more than its globals returns no caller reads.
#include "civ3/guest/view.h"
#include "platform/process.h"
#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/id_list.h"
#include "civ3/game/palace.h"
#include "civ3/game/replay.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/victory_status.h"

#include <cstring>

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(remark);
CIV3_HAND_WRITTEN(remark_print);
CIV3_HAND_WRITTEN(remark_parse_command_line);
CIV3_HAND_WRITTEN(remark_output_format);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(opengl_construct);
CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(preferences_construct);
CIV3_HAND_WRITTEN(tile_construct);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(citizen_art_construct);
CIV3_HAND_WRITTEN(flak_units_construct);
CIV3_HAND_WRITTEN(game_construct);
CIV3_HAND_WRITTEN(game_base_construct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(campaign_record_destruct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(history_construct);
CIV3_HAND_WRITTEN(unit_art_construct);
CIV3_HAND_WRITTEN(int_vector_construct_empty);
CIV3_HAND_WRITTEN(victory_status_construct);
CIV3_HAND_WRITTEN(history_destruct);
CIV3_HAND_WRITTEN(trade_net_free_arrays);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(preferences_destruct);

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
// The deferred deletions' destructor, guarded by a bit of its own as the
// scenario screen's statics' are (screen_statics.cpp): the list's vtable
// and its slots freed.
CIV3_CDECL(deferred_deletions_destroy) {
	const uint8_t done = rc::rd8(c.mem, globals::deferred_deletions_destroyed);
	if (done & 1) return c.eax;
	const civ3::IdList l(c, globals::deferred_deletions);
	l.vtable() = globals::deferred_deletions_vtable;
	rc::wr8(c.mem, globals::deferred_deletions_destroyed, static_cast<uint8_t>(done | 1));
	if (const uint32_t slots = l.slots().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	return c.eax;
}
// The deferred deletions' list's scalar deleting destructor, slot 0 of its
// vtable: its vtable, its slots freed, and itself where the flags say.
CIV3_THISCALL(deferred_deletions_delete, 1) {
	const civ3::IdList l(c, c.ecx);
	l.vtable() = globals::deferred_deletions_vtable;
	if (const uint32_t slots = l.slots().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(l.addr));
	return l.addr;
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
// Their destructors, which only put the class's vtable back.
CIV3_CDECL(advisor_words_destroy) {
	rc::wr32(c.mem, globals::advisor_words, globals::advisor_words_vtable);
	return c.eax;
}
CIV3_CDECL(path_finder_destroy) {
	rc::wr32(c.mem, globals::path_finder, globals::path_finder_vtable);
	return c.eax;
}
// The advisors' words' scalar deleting destructor, slot 0 of their vtable.
CIV3_THISCALL(advisor_words_delete, 1) {
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self, globals::advisor_words_vtable);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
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
// vector. Its allocator, an empty class's byte that nothing reads, is 0
// (the original copies the top byte of the dword that `push ecx` reserves).
CIV3_CDECL(stealth_target_candidates_initialize) {
	const civ3::biq::IntVector v(c, globals::stealth_target_candidates);
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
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

// That destructor, which exit calls: the 32 palaces' DataIO parts.
CIV3_CDECL(palaces_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(globals::palaces), 0xb0, 32,
	                                                       entries::dataio_only_destruct);
	return c.eax;
}

// The destructor of the classes whose own destructor is DataIO's alone (the
// palaces' and others' that the linker folded into one).
CIV3_THISCALL(dataio_only_destruct, 0) { return civ3::call_method(c, civ3_dataio_destruct, c.ecx); }
// Their scalar deleting destructor (0x004ac3d0), slot 0 of the vtables that
// the palaces' (0x0066e268) and three others' classes share.
CIV3_THISCALL(dataio_only_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_dataio_only_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The debug remarks' group MAIN, as the remarks' add of a group adds one,
// then the groups that the command line's /R switches turn on. MAIN is the
// first group already: the image's table holds it alone, and the only other
// add (the network layer's NetWork, 0x00499810, an initialiser before this
// one) puts its group after it. So the add finds it at 0 and goes on.
CIV3_CDECL(remark_groups_initialize) {
	rc::wr32(c.mem, globals::remark_groups_enabled, 0);
	rc::wr32(c.mem, globals::remark_groups_enabled + 4, 0);
	const uint32_t line = platform::process::command_line(c);
	civ3::call(c, civ3_remark_parse_command_line, {line});
	const uint32_t r = civ3::call(c, civ3_remark,
	                              {1, globals::str_adding_remark_group, 0, rc::rd32(c.mem, globals::remark_group_main)});
	// What remark kept of its return address.
	rc::wr32(c.mem, globals::remark_return_address, 0);
	return r;
}

// A date in place: its DataIO, the date's vtable and its reset.
void construct_date(rc::Cpu& c, const civ3::Date& d) {
	civ3::call_method(c, civ3_dataio_construct, d.addr);
	d.io().vtable() = globals::date_vtable;
	civ3::direct<civ3::date::construct>(c, d);
}

// The debug remarks' output (0x0072d6b8's function): the text to the
// debugger.
CIV3_CDECL(remark_output_debug_string) { platform::process::debug_output(c, A(0)); return 0; }

// Formats a remark notice with _vsnprintf into a stack buffer and sends it to
// the configured remark output callback (0x0058a820). Its one caller's
// format is "Remark Group \"%s\" *** NOT FOUND ***\n" with a group's name;
// the remarks reach only the debugger's output (remark_output), but their
// arguments are their callers' va_list, which only the compatibility
// formatting walks.
CIV3_CDECL(remark_output_format) {
	constexpr uint32_t depth = 0x400;
	const uint32_t buf = c.esp - depth;
	civ3::crt::format_list(c, depth, buf, 0x3fc, A(0), c.esp + 8);
	return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, globals::remark_output), {buf, 0});
}

// Formats and emits a debug remark for `group` when `level` is within its
// enabled 2-bit threshold (0x0058ab60). Returns 1 when enabled, 0 otherwise.
CIV3_CDECL(remark_print) {
	constexpr uint32_t depth = 0x408;
	const uint32_t group = A(0);
	const int32_t level = static_cast<int32_t>(A(1));
	const uint32_t fmt = A(2);
	const uint32_t count = rc::rd32(c.mem, globals::remark_group_count);
	uint32_t idx = 0;
	while (idx < count && rc::rd32(c.mem, globals::remark_group_names + 4 * idx) != group) ++idx;
	if (idx == count) {
		civ3::call_at(c, depth, civ3_remark_output_format, {globals::str_remark_group_not_found, group});
		idx = 0;
	}
	const uint64_t enabled = rc::rdT<uint64_t>(c.mem, globals::remark_groups_enabled);
	const int32_t limit = static_cast<int32_t>((enabled >> ((2u * idx) & 63u)) & 3u);
	if (level > limit) return 0;
	if (!fmt) return 1;
	const uint32_t buf = c.esp - 0x400;
	civ3::call_at(c, depth, civ3_strncpy, {buf, group, 0x40});
	const uint32_t len = static_cast<uint32_t>(std::strlen(civ3::ptr(c, buf)));
	uint32_t p = buf + len;
	rc::wr8(c.mem, p++, ':');
	rc::wr8(c.mem, p++, ' ');
	const uint32_t avail = (buf + 0x3fc) - p;
	const uint32_t written = civ3::crt::format_list(c, depth, p, avail, fmt, c.esp + 0x10);
	civ3::copy_str(c, p + written, globals::str_newline);
	civ3::call_indirect_at(c, depth, rc::rd32(c.mem, globals::remark_output), {buf, static_cast<uint32_t>(level)});
	return 1;
}

// Emits a debug remark on the MAIN group (0x0058a900).
CIV3_CDECL(remark) {
	if (!rc::rd32(c.mem, globals::remarks_on)) return 0;
	if (A(0) && !rc::rdT<uint64_t>(c.mem, globals::remark_groups_enabled)) return 0;
	// The original saves its return address in remark_return_address so it can
	// prepend remark_group_main directly in front of the caller's varargs.
	const uint32_t ret_addr = rc::rd32(c.mem, c.esp);
	rc::wr32(c.mem, globals::remark_return_address, ret_addr);
	rc::wr32(c.mem, c.esp, rc::rd32(c.mem, globals::remark_group_main));
	civ3::push(c, rc::return_to_host);
	civ3_remark_print(c);
	rc::wr32(c.mem, c.esp, rc::rd32(c.mem, globals::remark_return_address));
	return c.eax;
}

// Parses /R<0-3> and /R<0-3>:<group> switches from the command line into
// remarks_on and remark_groups_enabled (0x0058a940).
CIV3_CDECL(remark_parse_command_line) {
	// The original reuses its argument slot to spill the parsed level digit.
	civ3::Field<int32_t> level_slot(c.mem, c.esp + 4);
	uint32_t p = A(0);
	while (const uint8_t ch = rc::rd8(c.mem, p)) {
		++p;
		if (ch != '/' || rc::rd8(c.mem, p) != 'R') continue;
		++p;
		const int32_t level = static_cast<int32_t>(static_cast<int8_t>(rc::rd8(c.mem, p))) - '0';
		level_slot = level;
		if (static_cast<uint32_t>(level) > 3u) continue;
		++p;
		rc::wr32(c.mem, globals::remarks_on, 1);
		const uint8_t next = rc::rd8(c.mem, p);
		if (next == ' ' || next == 0) {
			const uint64_t all = static_cast<uint64_t>(static_cast<int64_t>(level)) * 0x5555555555555555ull;
			rc::wrT<uint64_t>(c.mem, globals::remark_groups_enabled, all);
			continue;
		}
		++p;
		if (next != ':') continue;
		const uint32_t count = rc::rd32(c.mem, globals::remark_group_count);
		for (uint32_t i = 0; i < count; ++i) {
			const uint32_t name = rc::rd32(c.mem, globals::remark_group_names + 4 * i);
			uint32_t s = p, t = name;
			while (const uint8_t sc = rc::rd8(c.mem, s)) {
				const auto cs = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(sc)));
				const auto ct = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rc::rd8(c.mem, t))));
				if (civ3::crt::to_upper(cs) != civ3::crt::to_upper(ct)) break;
				++s;
				++t;
			}
			// The original checks only that the switch token ended at space or
			// NUL, so a prefix of a group name matches it.
			const uint8_t end = rc::rd8(c.mem, s);
			if (end != ' ' && end != 0) continue;
			const uint32_t shift = (2u * i) & 63u;
			uint64_t bits = rc::rdT<uint64_t>(c.mem, globals::remark_groups_enabled);
			bits = (bits & ~(uint64_t{3} << shift)) | (uint64_t{static_cast<uint32_t>(level)} << shift);
			rc::wrT<uint64_t>(c.mem, globals::remark_groups_enabled, bits);
		}
	}
	return c.eax;
}

// The game's base (game.h's Game): its DataIO, its date and its plague with
// the plague's two dates, then its FOURCCs, the arrays none, the rules'
// defaults of a new game's set-up and the United Nations' election none.
// The original resets the dates and clears the plague's two dwords twice.
CIV3_THISCALL(game_base_construct, 0) {
	const civ3::Game g(c, c.ecx);
	civ3::call_method(c, civ3_dataio_construct, g.addr);
	g.random().state() = 0;
	construct_date(c, g.date());
	const civ3::Plague plague = g.plague();
	civ3::call_method(c, civ3_dataio_construct, plague.addr);
	construct_date(c, plague.start());
	construct_date(c, plague.checked());
	plague.io().vtable() = globals::plague_vtable;
	plague.io().fourcc() = civ3::record_code(c.mem + globals::str_plgi, true);
	const auto reset_plague = [&] {
		civ3::direct<civ3::date::construct>(c, plague.checked());
		civ3::direct<civ3::date::construct>(c, plague.start());
		plague.occurrences() = 0;
		plague.unknown_1c() = 0;
	};
	reset_plague();
	g.io().vtable() = globals::game_base_vtable;
	g.io().fourcc() = civ3::record_code(c.mem + globals::str_game_fourcc, true);
	g.ai_patrol() = 1;
	g.per_continent().set(0);
	g.per_tech_1().set(0);
	g.wonder_cities().set(0);
	g.wonders_built().set(0);
	g.building_kinds().set(0);
	g.building_kinds_often().set(0);
	g.unit_type_kinds().set(0);
	g.unit_type_kinds_often().set(0);
	g.tech_kinds().set(0);
	g.last_player() = 0;
	g.continent_count() = 0;
	g.airbase_count() = 0;
	g.victory_location_count() = 0;
	g.unknown_340()[3] = 0x42;
	g.unknown_340()[4] = 0x42;
	g.record_version() = 5;
	g.unknown_340()[7] = 5;
	g.radar_tower_count() = 0;
	g.outpost_count() = 0;
	g.unknown_158() = 0;
	g.is_offline_mp() = 0;
	g.is_pbem() = 0;
	rc::wr8(c.mem, g.password().addr, 0);
	g.time_limit() = 0;
	g.victory_point_limit() = 50000;
	g.turn_limit() = 540;
	g.play_time() = 0;
	g.unknown_340()[0] = 1;
	g.unknown_340()[1] = 20000;
	g.unknown_340()[2] = 100000;
	g.unknown_340()[5] = 10;
	g.unknown_340()[6] = 10;
	g.unknown_340()[8] = 100;
	g.unknown_340()[9] = 25;
	g.unknown_340()[10] = 1000;
	g.gold_for_capture() = 0;
	g.aggression() = 2;
	civ3::direct<civ3::date::construct>(c, g.date());
	reset_plague();
	g.un_owner() = -1;
	g.un_accepted() = 0;
	for (uint32_t i = 0; i < 32; ++i) {
		g.un_voted()[i] = 0;
		g.un_votes()[i] = 0;
		g.un_candidates()[i] = 0;
	}
	return g.addr;
}

// The history (score.h's History): its DataIO, no turns, no players, "HIST";
// and its clear, each turn deleted (slot 0 with 1) from the first.
CIV3_THISCALL(history_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_dataio_construct, self);
	rc::wr32(c.mem, self, globals::history_vtable);
	for (const uint32_t at : {0x24u, 0x28u, 0x1cu, 0x20u}) rc::wr32(c.mem, self + at, 0);
	rc::wr32(c.mem, self + 8, civ3::record_code(c.mem + globals::str_hist, true));
	return self;
}
CIV3_THISCALL(history_clear, 0) {
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self + 0x1c, 0);
	rc::wr32(c.mem, self + 0x20, 0);
	while (const uint32_t first = rc::rd32(c.mem, self + 0x24)) {
		const uint32_t next = rc::rd32(c.mem, first + 4);
		civ3::call_virtual(c, first, 0, {1});
		rc::wr32(c.mem, self + 0x24, next);
	}
	rc::wr32(c.mem, self + 0x28, 0);
	return c.eax;
}
// Its destructor at the exit (history_destroy's): its vtable, the clear
// inlined, then its DataIO's; and its scalar deleting destructor (slot 0).
CIV3_THISCALL(history_destruct, 0) {
	const civ3::History h(c, c.ecx);
	h.io().vtable() = globals::history_vtable;
	h.turn_count() = 0;
	h.players() = 0;
	while (const civ3::HistoryTurn first{c.mem, h.first().get()}) {
		const uint32_t next = first.next().get();
		civ3::call_virtual(c, first.addr, 0, {1});
		h.first().set(next);
	}
	h.last().set(0);
	return civ3::call_method(c, civ3_dataio_destruct, h.addr);
}
CIV3_THISCALL(history_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_history_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// Scalar deleting destructor of a HistoryTurn (0x00541d10).
CIV3_THISCALL(history_turn_delete, 1) {
	const civ3::HistoryTurn t(c.mem, c.ecx);
	t.vtable() = CIV3_VTABLE(history_turn_vtable);
	for (const uint32_t p : {t.players().get(), t.power().get(), t.scores().get(), t.cultures().get(),
	                         t.victory_points().get()}) {
		if (p) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(p));
	}
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(t.addr));
	return t.addr;
}

// A palace (palace.h's Palace), an element of the players' array: its
// DataIO, no levels to build, "PalV", its block from its achievements to
// those levels.
CIV3_THISCALL(palace_construct, 0) {
	const civ3::Palace p(c, c.ecx);
	civ3::call_method(c, civ3_dataio_construct, p.addr);
	p.io().vtable() = globals::palace_vtable;
	p.levels_to_build() = 0;
	p.io().fourcc() = civ3::record_code(c.mem + globals::str_palv, true);
	p.io().set_block(c, p, CIV3_SAVED(civ3::Palace, achievements, levels_to_build));
	return p.addr;
}

// The game, its base's constructor's object with the game's own vtable.
CIV3_THISCALL(game_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_game_base_construct, self);
	rc::wr32(c.mem, self, globals::game_vtable);
	return self;
}

// An int vector with no storage. The allocator, an empty class's byte
// that nothing reads, is 0 (the original takes the byte at esp+3 after its
// `push ecx`: the top byte of `this`).
CIV3_THISCALL(int_vector_construct_empty, 0) {
	const civ3::biq::IntVector v(c, c.ecx);
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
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
CIV3_CDECL(preferences_initialize) { return object(c, civ3_preferences_construct, globals::preferences_screen, entries::preferences_destroy); }
CIV3_CDECL(replay_city_tiles_initialize) { return object(c, civ3_int_vector_construct_empty, globals::replay_city_tiles, entries::replay_city_tiles_destroy); }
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
CIV3_CDECL(history_destroy) { return civ3::call_method(c, civ3_history_destruct, globals::history); }
CIV3_CDECL(victory_status_destroy) {
	civ3::direct<civ3::ui::victory_status_destruct>(c, civ3::VictoryStatus(c, globals::victory_status));
	return c.eax;
}
CIV3_CDECL(static_palette_destroy) { return civ3::call_method(c, civ3_palette_destruct, globals::static_palette); }
CIV3_CDECL(preferences_destroy) { return civ3::call_method(c, civ3_preferences_destruct, globals::preferences_screen); }
CIV3_CDECL(replay_city_tiles_destroy) {
	return civ3::direct<civ3::units::int_vector_destruct>(c, civ3::biq::IntVector(c, globals::replay_city_tiles));
}
CIV3_CDECL(replay_destroy) {
	civ3::direct<civ3::replay::destruct>(c, civ3::Replay(c, globals::replay));
	return c.eax;
}
CIV3_CDECL(dummy_tile_destroy) {
	civ3::direct<civ3::tile::destruct>(c, civ3::Tile(c, globals::dummy_tile));
	return c.eax;
}
// The trade network's destructor, inlined: its own vtable, then its arrays
// freed.
CIV3_CDECL(trade_net_destroy) {
	rc::wr32(c.mem, globals::trade_net, globals::trade_net_vtable);
	return civ3::call_method(c, civ3_trade_net_free_arrays, globals::trade_net);
}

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
