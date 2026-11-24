// The static constructors of the game's global lists, tables and constants,
// which the C runtime's table of initialisers (0x00680004) runs once before
// WinMain, and the destructors that they give atexit, which its exit calls
// on each walk of its callbacks, last registered first. What a constructor
// that writes no more than its globals returns no caller reads.
#include "civ3/game/path_finder.h"
#include "civ3/game/image_strings.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/native/remarks.h"
#include "civ3/guest/format_arguments.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "platform/process.h"
#include "civ3/crt/format.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/game/native/object_lifetimes.h"
#include "civ3/game/native/unit_statics.h"
#include "civ3/game/native/player.h"
#include "civ3/game/native/tile.h"
#include "civ3/game/save.h"
#include "civ3/ui/native/screen_statics.h"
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
#include "civ3/game/unit_state.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/victory_status.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_LITERAL(guid_null, uint8_t[16], {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0});
CIV3_STRING(str_game_fourcc, "GAME");
CIV3_STRING(str_hist, "HIST");
CIV3_STRING(str_palv, "PalV");
CIV3_STRING(str_plgi, "PLGI");
CIV3_STRING(str_remark_group_not_found, "Remark Group \"%s\" *** NOT FOUND ***\n");

} // namespace source_literals
} // namespace

CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(palette_destruct);

namespace {

template <auto Destroy>
uint32_t at_exit(rc::Cpu& c) {
	const civ3::Code<void()> callback(civ3::code_of<Destroy>().addr);
	return static_cast<uint32_t>(civ3::direct<civ3::crt::atexit>(c, callback));
}

template <auto Construct, auto Destroy, class Object>
uint32_t construct_global(rc::Cpu& c, Object object) {
	civ3::direct<Construct>(c, object);
	return at_exit<Destroy>(c);
}

CIV3_GLOBAL(the_deferred_deletions, deferred_deletions, civ3::IdList);
CIV3_GLOBAL(deferred_deletions_destroyed, deferred_deletions_destroyed, uint8_t);
CIV3_GLOBAL(cursor_sprites, cursor_sprites, civ3::embed<civ3::Sprite>[23]);
CIV3_GLOBAL(join_address, mp_join_connect, char[0x104]);
CIV3_GLOBAL(the_input_timer, input_timer, civ3::EngineTimer);
CIV3_GLOBAL(the_lava, lava, civ3::biq::IntVector);
CIV3_GLOBAL(the_opengl_renderer, opengl_renderer, civ3::LineRenderer);
CIV3_GLOBAL(the_victory_status, victory_status, civ3::VictoryStatus);
CIV3_GLOBAL(the_static_palette, static_palette, civ3::Palette);
CIV3_GLOBAL(the_audio_preferences, preferences_screen, civ3::AudioPreferences);
CIV3_GLOBAL(the_replay_city_tiles, replay_city_tiles, civ3::biq::IntVector);
CIV3_GLOBAL(the_flak_units, flak_units, civ3::biq::IntVector);

// A list by id as its constructor leaves it: empty, with no slots.
template <class List> void empty_id_list(List l, civ3::Vtable vtable) {
	l.vtable() = vtable.addr;
	l.slots().set(0);
	l.free_head() = -1;
	l.free_count() = 0;
	l.last() = -1;
	l.capacity() = 0;
}

// A colour of three dwords (red, green and blue), which the spaceship
// screen adds to its parts' glow.
CIV3_GLOBAL(spaceship_colors, spaceship_colors, int32_t[2][3]);
CIV3_GLOBAL(unread_spaceship_colors, unread_spaceship_colors, int32_t[2][3]);

void color(const civ3::Array<civ3::Field<int32_t>, 3>& rgb, int32_t r, int32_t g, int32_t b) {
	rgb[0] = r;
	rgb[1] = g;
	rgb[2] = b;
}

} // namespace

// The spaceship screen's two colours (civ3/ui/advisor_spaceship.cpp), each
// its own static constructor, and a copy of them that another of the
// screen's sources defines and nothing reads.
void civ3::game::spaceship_colors_initialize(rc::Cpu& c) {
	color(spaceship_colors(c)[0], -0x44, 0x73, 0x34);
	return;
}
CIV3_ADAPTER(spaceship_colors_initialize, civ3::game::spaceship_colors_initialize);
void civ3::game::spaceship_ready_colors_initialize(rc::Cpu& c) {
	color(spaceship_colors(c)[1], 0x17, 0x5d, 0x40);
	return;
}
CIV3_ADAPTER(spaceship_ready_colors_initialize, civ3::game::spaceship_ready_colors_initialize);
void civ3::game::unread_spaceship_colors_initialize(rc::Cpu& c) {
	color(unread_spaceship_colors(c)[0], -0x44, 0x73, 0x34);
	return;
}
CIV3_ADAPTER(unread_spaceship_colors_initialize, civ3::game::unread_spaceship_colors_initialize);
void civ3::game::unread_spaceship_ready_colors_initialize(rc::Cpu& c) {
	color(unread_spaceship_colors(c)[1], 0x17, 0x5d, 0x40);
	return;
}
CIV3_ADAPTER(unread_spaceship_ready_colors_initialize, civ3::game::unread_spaceship_ready_colors_initialize);

// The saved game's GUID starts as GUID_NULL. The copy goes through eax, ecx
// and edx, which no caller reads.
void civ3::game::save_guid_initialize(rc::Cpu& c) {
	Bytes(c, save_guid(c).addr).copy_forward(c, Bytes(c, ::source_literals::guid_null.ptr()), 16);
	return;
}
CIV3_ADAPTER(save_guid_initialize, civ3::game::save_guid_initialize);

// The game's lists by id, empty, each with the destructor that frees its
// slots.
uint32_t civ3::game::city_list_initialize(rc::Cpu& c) {
	empty_id_list(the_city_list(c), CIV3_VTABLE(city_id_list_vtable));
	return at_exit<&city_list_destroy>(c);
}
CIV3_ADAPTER(city_list_initialize, civ3::game::city_list_initialize);
uint32_t civ3::game::colony_list_initialize(rc::Cpu& c) {
	empty_id_list(colonies(c), CIV3_VTABLE(colony_id_list_vtable));
	return at_exit<&colony_list_destroy>(c);
}
CIV3_ADAPTER(colony_list_initialize, civ3::game::colony_list_initialize);
uint32_t civ3::game::airbase_list_initialize(rc::Cpu& c) {
	empty_id_list(airbases(c), CIV3_VTABLE(airbase_id_list_vtable));
	return at_exit<&airbase_list_destroy>(c);
}
CIV3_ADAPTER(airbase_list_initialize, civ3::game::airbase_list_initialize);
uint32_t civ3::game::radar_tower_list_initialize(rc::Cpu& c) {
	empty_id_list(radar_towers(c), CIV3_VTABLE(radar_tower_id_list_vtable));
	return at_exit<&radar_tower_list_destroy>(c);
}
CIV3_ADAPTER(radar_tower_list_initialize, civ3::game::radar_tower_list_initialize);
uint32_t civ3::game::outpost_list_initialize(rc::Cpu& c) {
	empty_id_list(outposts(c), CIV3_VTABLE(outpost_id_list_vtable));
	return at_exit<&outpost_list_destroy>(c);
}
CIV3_ADAPTER(outpost_list_initialize, civ3::game::outpost_list_initialize);
uint32_t civ3::game::victory_location_list_initialize(rc::Cpu& c) {
	empty_id_list(victory_locations(c), CIV3_VTABLE(victory_location_id_list_vtable));
	return at_exit<&victory_location_list_destroy>(c);
}
CIV3_ADAPTER(victory_location_list_initialize, civ3::game::victory_location_list_initialize);
uint32_t civ3::game::unit_list_initialize(rc::Cpu& c) {
	empty_id_list(the_unit_list(c), CIV3_VTABLE(unit_id_list_vtable));
	return at_exit<&unit_list_destroy>(c);
}
CIV3_ADAPTER(unit_list_initialize, civ3::game::unit_list_initialize);
uint32_t civ3::game::deferred_deletions_initialize(rc::Cpu& c) {
	empty_id_list(the_deferred_deletions(c), CIV3_VTABLE(deferred_deletions_vtable));
	return at_exit<&deferred_deletions_destroy>(c);
}
CIV3_ADAPTER(deferred_deletions_initialize, civ3::game::deferred_deletions_initialize);
// The deferred deletions' destructor, guarded by a bit of its own as the
// scenario screen's statics' are (screen_statics.cpp): the list's vtable
// and its slots freed.
void civ3::game::deferred_deletions_destroy(rc::Cpu& c) {
	const uint8_t done = deferred_deletions_destroyed(c).get();
	if (done & 1) return;
	const civ3::IdList l = the_deferred_deletions(c);
	l.vtable() = CIV3_VTABLE(deferred_deletions_vtable).addr;
	deferred_deletions_destroyed(c) = static_cast<uint8_t>(done | 1);
	if (const uint32_t slots = l.slots().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	return;
}
CIV3_ADAPTER(deferred_deletions_destroy, civ3::game::deferred_deletions_destroy);
// The deferred deletions' list's scalar deleting destructor, slot 0 of its
// vtable: its vtable, its slots freed, and itself where the flags say.
civ3::IdList civ3::game::deferred_deletions_delete(rc::Cpu& c, IdList l, uint32_t flags) {
	l.vtable() = CIV3_VTABLE(deferred_deletions_vtable).addr;
	if (const uint32_t slots = l.slots().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(l.addr));
	return l;
}
CIV3_ADAPTER(deferred_deletions_delete, civ3::game::deferred_deletions_delete);
// The tiles' chains of units: a list by id too, with the id that a lookup
// outside its slots gives, 0 until the game's start sets it to -1.
uint32_t civ3::game::tile_units_initialize(rc::Cpu& c) {
	const civ3::TileUnits l = civ3::the_tile_units(c);
	empty_id_list(l, CIV3_VTABLE(tile_units_vtable));
	l.no_unit() = 0;
	return at_exit<&tile_units_destroy>(c);
}
CIV3_ADAPTER(tile_units_initialize, civ3::game::tile_units_initialize);

// A global whose destructor is empty, which atexit is given all the same.
uint32_t civ3::game::trivial_static_initialize(rc::Cpu& c) { return at_exit<&trivial_static_destroy>(c); }
CIV3_ADAPTER(trivial_static_initialize, civ3::game::trivial_static_initialize);
void civ3::game::trivial_static_destroy(rc::Cpu&) { return; }
CIV3_ADAPTER(trivial_static_destroy, civ3::game::trivial_static_destroy);

// The objects whose constructors are inlined: a vtable and the fields the
// constructor sets.
uint32_t civ3::game::advisor_words_initialize(rc::Cpu& c) {
	the_advisor_words(c).vtable() = CIV3_VTABLE(advisor_words_vtable);
	return at_exit<&advisor_words_destroy>(c);
}
CIV3_ADAPTER(advisor_words_initialize, civ3::game::advisor_words_initialize);
// The path finder's dword at 0x18, which nothing else writes, and its
// building flags.
uint32_t civ3::game::path_finder_initialize(rc::Cpu& c) {
	const PathFinder finder = the_path_finder(c);
	finder.vtable() = CIV3_VTABLE(path_finder_vtable);
	finder.ability() = 0;
	finder.improvement_flags() = 0;
	return at_exit<&path_finder_destroy>(c);
}
CIV3_ADAPTER(path_finder_initialize, civ3::game::path_finder_initialize);
// Their destructors, which only put the class's vtable back.
void civ3::game::advisor_words_destroy(rc::Cpu& c) {
	the_advisor_words(c).vtable() = CIV3_VTABLE(advisor_words_vtable);
	return;
}
CIV3_ADAPTER(advisor_words_destroy, civ3::game::advisor_words_destroy);
void civ3::game::path_finder_destroy(rc::Cpu& c) {
	the_path_finder(c).vtable() = CIV3_VTABLE(path_finder_vtable);
	return;
}
CIV3_ADAPTER(path_finder_destroy, civ3::game::path_finder_destroy);
// The advisors' words' scalar deleting destructor, slot 0 of their vtable.
civ3::AdvisorWords civ3::game::advisor_words_delete(rc::Cpu& c, AdvisorWords self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(advisor_words_vtable);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(advisor_words_delete, civ3::game::advisor_words_delete);
// The trade network without its arrays: their pointers null.
uint32_t civ3::game::trade_net_initialize(rc::Cpu& c) {
	const civ3::TradeNet net = civ3::the_trade_net(c);
	net.vtable() = CIV3_VTABLE(trade_net_vtable);
	net.per_tile().set(0);
	net.kept_steps().set(0);
	net.kept_frontier().set(0);
	net.steps().set(0);
	net.frontier().set(0);
	return at_exit<&trade_net_destroy>(c);
}
CIV3_ADAPTER(trade_net_initialize, civ3::game::trade_net_initialize);
// The stealth attack's candidates (unit_choose_stealth_target), an empty
// vector. Its allocator, an empty class's byte that nothing reads, is 0
// (the original copies the top byte of the dword that `push ecx` reserves).
uint32_t civ3::game::stealth_target_candidates_initialize(rc::Cpu& c) {
	const civ3::biq::IntVector v = civ3::stealth_target_candidates(c);
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return at_exit<&stealth_target_candidates_destroy>(c);
}
CIV3_ADAPTER(stealth_target_candidates_initialize, civ3::game::stealth_target_candidates_initialize);

// The arrays of objects, through the C runtime's array iterators.
uint32_t civ3::game::players_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(the_players(c).addr), sizeof(Player::Layout), Player::count,
	                                                        code_of<&player_construct>().addr, code_of<&players::destruct>().addr);
	return at_exit<&players_destroy>(c);
}
CIV3_ADAPTER(players_initialize, civ3::game::players_initialize);
uint32_t civ3::game::cursor_sprites_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(cursor_sprites(c).addr), sizeof(Sprite::Layout), 23,
	                                                        code_of<&engine::sprite_construct>().addr, code_of<&engine::sprite_destruct>().addr);
	return at_exit<&cursor_sprites_destroy>(c);
}
CIV3_ADAPTER(cursor_sprites_initialize, civ3::game::cursor_sprites_initialize);
uint32_t civ3::game::palaces_initialize(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(the_palaces(c).addr), sizeof(Palace::Layout), Palace::count,
	                                                        code_of<&palace_construct>().addr, code_of<&dataio_only_destruct>().addr);
	return at_exit<&palaces_destroy>(c);
}
CIV3_ADAPTER(palaces_initialize, civ3::game::palaces_initialize);

// That destructor, which exit calls: the 32 palaces' DataIO parts.
void civ3::game::palaces_destroy(rc::Cpu& c) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(the_palaces(c).addr), sizeof(Palace::Layout), Palace::count,
	                                                       code_of<&dataio_only_destruct>().addr);
	return;
}
CIV3_ADAPTER(palaces_destroy, civ3::game::palaces_destroy);

// The destructor of the classes whose own destructor is DataIO's alone (the
// palaces' and others' that the linker folded into one).
void civ3::game::dataio_only_destruct(rc::Cpu& c, DataIO self) {
	direct<engine::dataio_destruct>(c, self);
}
CIV3_ADAPTER(dataio_only_destruct, civ3::game::dataio_only_destruct);

// The scalar deleting destructor shared by the palace's vtable and three
// other classes' (0x004ac3d0).
civ3::DataIO civ3::game::dataio_only_delete(rc::Cpu& c, DataIO self, uint32_t flags) {
	direct<dataio_only_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(dataio_only_delete, civ3::game::dataio_only_delete);

namespace {

CIV3_GLOBAL(remark_return_address, remark_return_address, uint32_t);
CIV3_GLOBAL(remark_output, remark_output, civ3::game::RemarkOutput);

} // namespace

// The debug remarks' group MAIN, as the remarks' add of a group adds one,
// then the groups that the command line's /R switches turn on. MAIN is the
// first group already: the image's table holds it alone, and the only other
// add (the network layer's NetWork, 0x00499810, an initialiser before this
// one) puts its group after it. So the add finds it at 0 and goes on.
uint32_t civ3::game::remark_groups_initialize(rc::Cpu& c) {
	remark_levels(c) = 0;
	const gaddr<const char> line(platform::process::command_line(c));
	direct<remark_parse_command_line>(c, line);
	const uint32_t result = print_main_remark_at(c, 0, 1, ::civ3::source_literals::str_adding_remark_group.ptr(),
	                                             0u, ::civ3::image_strings::remark_group_main(c).get());
	remark_return_address(c) = 0;
	return result;
}
CIV3_ADAPTER(remark_groups_initialize, civ3::game::remark_groups_initialize);

// A date in place: its DataIO, the date's vtable and its reset.
void construct_date(rc::Cpu& c, const civ3::Date& d) {
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, d.addr));
	d.io().vtable() = CIV3_VTABLE(date_vtable).addr;
	civ3::direct<civ3::date::construct>(c, d);
}

// The debug remarks' output (0x0072d6b8's function): the text to the debugger.
uint32_t civ3::game::remark_output_debug_string(rc::Cpu& c, gaddr<const char> text) {
	platform::process::debug_output(c, text.addr);
	return 0;
}
CIV3_ADAPTER(remark_output_debug_string, civ3::game::remark_output_debug_string);

// The bad-group notice (0x0058a820) uses the original's formatting and the
// same callback as the group's lines.
uint32_t civ3::game::remark_output_format(rc::Cpu& c, gaddr<const char> format) {
	constexpr uint32_t depth = 0x400;
	const Frame frame(c);
	const gaddr<char> buffer = frame.local<uint8_t>(depth).ptr().as<char>();
	crt::format_list(c, depth, buffer, 0x3fc, format, crt::FormatArguments(frame, 1));
	const RemarkOutput output = remark_output(c);
	return output.at(c, depth, buffer.as<const char>(), 0);
}
CIV3_ADAPTER(remark_output_format, civ3::game::remark_output_format);

// The group's threshold is two bits in the enable mask (0x0058ab60).
uint32_t civ3::game::remark_print(rc::Cpu& c, gaddr<const char> group, int32_t level, gaddr<const char> format) {
	constexpr uint32_t depth = 0x408;
	const uint32_t count = remark_group_count(c);
	uint32_t index = 0;
	while (index < count && remark_group_names(c)[index].get() != group.addr) ++index;
	if (index == count) {
		direct_variadic_at<&remark_output_format>(c, depth, ::source_literals::str_remark_group_not_found.ptr(), group);
		index = 0;
	}
	const uint64_t enabled = remark_levels(c);
	const int32_t limit = static_cast<int32_t>((enabled >> ((2u * index) & 63u)) & 3u);
	if (level > limit) return 0;
	if (!format.addr) return 1;

	const Frame frame(c);
	const Bytes line(c, frame.local<uint8_t>(0x400).ptr());
	direct_at<crt::strncpy_msvc>(c, depth, line.ptr<char>(), group, 0x40u);
	const uint32_t end = static_cast<uint32_t>(line.str().size());
	line.at<uint8_t>(end) = ':';
	line.at<uint8_t>(end + 1) = ' ';
	const Bytes body = line + end + 2;
	const uint32_t available = 0x3fc - end - 2;
	const uint32_t written = crt::format_list(c, depth, body.ptr<char>(), available, format, crt::FormatArguments(frame, 3));
	(body + written).strcpy(::civ3::source_literals::str_newline.get());
	const RemarkOutput output = remark_output(c);
	output.at(c, depth, line.ptr<const char>(), level);
	return 1;
}
CIV3_ADAPTER(remark_print, civ3::game::remark_print);

// The MAIN entry (0x0058a900) prepends its group to the caller's format
// arguments in place, leaving the rest of the frame at the original addresses.
uint32_t civ3::game::remark(rc::Cpu& c, int32_t level, gaddr<const char>) {
	if (!remarks_on(c) || (level && !remark_levels(c))) return 0;
	return call_with_prefixed_argument<&remark_print>(c, ::civ3::image_strings::remark_group_main(c).get(), remark_return_address(c));
}
CIV3_ADAPTER(remark, civ3::game::remark);

// /R<0-3> changes all groups, /R<0-3>:<group> changes the matching groups
// (0x0058a940). A prefix of a group name matches if its token has ended.
void civ3::game::remark_parse_command_line(rc::Cpu& c, gaddr<const char> line) {
	const Local<int32_t> level_slot = Frame(c).arg<int32_t>(0);
	const Bytes command(c, line);
	uint32_t p = 0;
	while (const uint8_t ch = command.at<uint8_t>(p)) {
		++p;
		if (ch != '/' || command.at<uint8_t>(p) != 'R') continue;
		++p;
		const int32_t level = command.at<int8_t>(p) - '0';
		level_slot.set(level);
		if (static_cast<uint32_t>(level) > 3u) continue;
		++p;
		remarks_on(c) = 1;
		const uint8_t next = command.at<uint8_t>(p);
		if (next == ' ' || next == 0) {
			remark_levels(c) = static_cast<uint64_t>(level) * 0x5555555555555555ull;
			continue;
		}
		++p;
		if (next != ':') continue;
		const uint32_t count = remark_group_count(c);
		for (uint32_t i = 0; i < count; ++i) {
			const Bytes name(remark_group_names(c)[i]);
			uint32_t s = p, t = 0;
			while (const int8_t ch = command.at<int8_t>(s)) {
				const int8_t other = name.at<int8_t>(t);
				if (crt::to_upper(static_cast<uint32_t>(ch)) != crt::to_upper(static_cast<uint32_t>(other))) break;
				++s;
				++t;
			}
			const uint8_t end = command.at<uint8_t>(s);
			if (end != ' ' && end != 0) continue;
			const uint32_t shift = (2u * i) & 63u;
			const uint64_t bits = remark_levels(c);
			remark_levels(c) = (bits & ~(uint64_t{3} << shift)) | (static_cast<uint64_t>(level) << shift);
		}
	}
}
CIV3_ADAPTER(remark_parse_command_line, civ3::game::remark_parse_command_line);

// The game's base (game.h's Game): its DataIO, its date and its plague with
// the plague's two dates, then its FOURCCs, the arrays none, the rules'
// defaults of a new game's set-up and the United Nations' election none.
// The original resets the dates and clears the plague's two dwords twice.
civ3::Game civ3::game::game_base_construct(rc::Cpu& c, const civ3::Game g) {
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, g.addr));
	g.random().state() = 0;
	construct_date(c, g.date());
	const civ3::Plague plague = g.plague();
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, plague.addr));
	construct_date(c, plague.start());
	construct_date(c, plague.checked());
	plague.io().vtable() = CIV3_VTABLE(plague_vtable).addr;
	plague.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_plgi.get()), true);
	const auto reset_plague = [&] {
		civ3::direct<civ3::date::construct>(c, plague.checked());
		civ3::direct<civ3::date::construct>(c, plague.start());
		plague.occurrences() = 0;
		plague.unknown_1c() = 0;
	};
	reset_plague();
	g.io().vtable() = CIV3_VTABLE(game_base_vtable).addr;
	g.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_game_fourcc.get()), true);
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
	g.password().bytes()[0] = 0;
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
	return g;
}
CIV3_ADAPTER(game_base_construct, civ3::game::game_base_construct);

// The history (score.h's History): its DataIO, no turns, no players, "HIST";
// and its clear, each turn deleted (slot 0 with 1) from the first.
civ3::History civ3::game::history_construct(rc::Cpu& c, History h) {
	direct<engine::dataio_construct>(c, h.io());
	h.io().vtable() = CIV3_VTABLE(history_vtable).addr;
	h.first() = nullptr;
	h.last() = nullptr;
	h.turn_count() = 0;
	h.players() = 0;
	h.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_hist.get()), true);
	return h;
}
CIV3_ADAPTER(history_construct, civ3::game::history_construct);

void civ3::game::history_clear(rc::Cpu& c, History h) {
	h.turn_count() = 0;
	h.players() = 0;
	while (const HistoryTurn first = *h.first()) {
		const uint32_t next = first.next().get();
		first.delete_with(c, 1);
		h.first().set(next);
	}
	h.last() = nullptr;
}
CIV3_ADAPTER(history_clear, civ3::game::history_clear);
// Its destructor at the exit (history_destroy's): its vtable, the clear
// inlined, then its DataIO's; and its scalar deleting destructor (slot 0).
void civ3::game::history_destruct(rc::Cpu& c, const civ3::History h) {
	h.io().vtable() = CIV3_VTABLE(history_vtable).addr;
	history_clear(c, h);
	direct<engine::dataio_destruct>(c, h.io());
}
CIV3_ADAPTER(history_destruct, civ3::game::history_destruct);
civ3::History civ3::game::history_delete(rc::Cpu& c, History self, uint32_t flags) {
	civ3::direct<civ3::game::history_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(history_delete, civ3::game::history_delete);

// Scalar deleting destructor of a HistoryTurn (0x00541d10).
civ3::HistoryTurn civ3::game::history_turn_delete(rc::Cpu& c, HistoryTurn t, uint32_t flags) {
	t.vtable() = CIV3_VTABLE(history_turn_vtable);
	for (const uint32_t p : {t.players().get(), t.power().get(), t.scores().get(), t.cultures().get(),
	                         t.victory_points().get()}) {
		if (p) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(p));
	}
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(t.addr));
	return t;
}
CIV3_ADAPTER(history_turn_delete, civ3::game::history_turn_delete);

// A palace (palace.h's Palace), an element of the players' array: its
// DataIO, no levels to build, "PalV", its block from its achievements to
// those levels.
civ3::Palace civ3::game::palace_construct(rc::Cpu& c, const civ3::Palace p) {
	civ3::direct<civ3::engine::dataio_construct>(c, civ3::DataIO(c, p.addr));
	p.io().vtable() = CIV3_VTABLE(palace_vtable).addr;
	p.levels_to_build() = 0;
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_palv.get()), true);
	p.io().set_block(c, p, CIV3_SAVED(civ3::Palace, achievements, levels_to_build));
	return p;
}
CIV3_ADAPTER(palace_construct, civ3::game::palace_construct);

// The game, its base's constructor's object with the game's own vtable.
civ3::Game civ3::game::game_construct(rc::Cpu& c, Game self) {
	civ3::direct<civ3::game::game_base_construct>(c, self);
	self.io().vtable() = CIV3_VTABLE(game_vtable).addr;
	return self;
}
CIV3_ADAPTER(game_construct, civ3::game::game_construct);

// An int vector with no storage. The allocator, an empty class's byte
// that nothing reads, is 0 (the original takes the byte at esp+3 after its
// `push ecx`: the top byte of `this`).
civ3::biq::IntVector civ3::game::int_vector_construct_empty(rc::Cpu& c, const civ3::biq::IntVector v) {
	v.allocator() = 0;
	civ3::dead_stack_copied(c, v.allocator().addr, 1);
	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return v;
}
CIV3_ADAPTER(int_vector_construct_empty, civ3::game::int_vector_construct_empty);

// The objects constructed by their classes' constructors.
uint32_t civ3::game::unit_art_initialize(rc::Cpu& c) {
	direct<engine::unit_art_construct>(c, civ3::the_unit_art(c));
	return at_exit<&engine::unit_art_destroy>(c);
}
CIV3_ADAPTER(unit_art_initialize, civ3::game::unit_art_initialize);
uint32_t civ3::game::citizen_art_initialize(rc::Cpu& c) {
	return construct_global<&citizen_art_construct, &citizen_art_destroy>(c, the_citizen_art(c));
}
CIV3_ADAPTER(citizen_art_initialize, civ3::game::citizen_art_initialize);
uint32_t civ3::game::input_timer_initialize(rc::Cpu& c) {
	return construct_global<&engine::timer_construct, &input_timer_destroy>(c, the_input_timer(c));
}
CIV3_ADAPTER(input_timer_initialize, civ3::game::input_timer_initialize);
uint32_t civ3::game::lava_initialize(rc::Cpu& c) {
	return construct_global<&int_vector_construct_empty, &lava_destroy>(c, the_lava(c));
}
CIV3_ADAPTER(lava_initialize, civ3::game::lava_initialize);
uint32_t civ3::game::game_initialize(rc::Cpu& c) {
	return construct_global<&game_construct, &game_destroy>(c, the_game(c));
}
CIV3_ADAPTER(game_initialize, civ3::game::game_initialize);
uint32_t civ3::game::opengl_renderer_initialize(rc::Cpu& c) {
	return construct_global<&engine::opengl_construct, &opengl_renderer_destroy>(c, the_opengl_renderer(c));
}
CIV3_ADAPTER(opengl_renderer_initialize, civ3::game::opengl_renderer_initialize);
uint32_t civ3::game::history_initialize(rc::Cpu& c) {
	return construct_global<&history_construct, &history_destroy>(c, the_history(c));
}
CIV3_ADAPTER(history_initialize, civ3::game::history_initialize);
uint32_t civ3::game::victory_status_initialize(rc::Cpu& c) {
	return construct_global<&ui::victory_status_construct, &victory_status_destroy>(c, the_victory_status(c));
}
CIV3_ADAPTER(victory_status_initialize, civ3::game::victory_status_initialize);
uint32_t civ3::game::static_palette_initialize(rc::Cpu& c) {
	return construct_global<&engine::palette_construct, &static_palette_destroy>(c, the_static_palette(c));
}
CIV3_ADAPTER(static_palette_initialize, civ3::game::static_palette_initialize);
uint32_t civ3::game::preferences_initialize(rc::Cpu& c) {
	return construct_global<&preferences_construct, &preferences_destroy>(c, the_audio_preferences(c));
}
CIV3_ADAPTER(preferences_initialize, civ3::game::preferences_initialize);
uint32_t civ3::game::replay_city_tiles_initialize(rc::Cpu& c) {
	return construct_global<&int_vector_construct_empty, &replay_city_tiles_destroy>(c, the_replay_city_tiles(c));
}
CIV3_ADAPTER(replay_city_tiles_initialize, civ3::game::replay_city_tiles_initialize);
uint32_t civ3::game::flak_units_initialize(rc::Cpu& c) {
	return construct_global<&units::flak_units_construct, &flak_units_destroy>(c, the_flak_units(c));
}
CIV3_ADAPTER(flak_units_initialize, civ3::game::flak_units_initialize);
uint32_t civ3::game::dummy_tile_initialize(rc::Cpu& c) {
	return construct_global<&tile_construct, &dummy_tile_destroy>(c, dummy_tile(c));
}
CIV3_ADAPTER(dummy_tile_initialize, civ3::game::dummy_tile_initialize);
uint32_t civ3::game::campaign_record_initialize(rc::Cpu& c) {
	civ3::direct<civ3::hall_of_fame::record_construct>(c, the_campaign_record(c));
	return at_exit<&campaign_record_destroy>(c);
}
CIV3_ADAPTER(campaign_record_initialize, civ3::game::campaign_record_initialize);
uint32_t civ3::game::replay_initialize(rc::Cpu& c) {
	civ3::direct<civ3::replay::construct>(c, civ3::the_replay(c));
	return at_exit<&replay_destroy>(c);
}
CIV3_ADAPTER(replay_initialize, civ3::game::replay_initialize);

// Their destroyers, each its class's destructor on its global.
uint32_t civ3::game::input_timer_destroy(rc::Cpu& c) { return civ3::direct<civ3::engine::timer_destruct>(c,
	the_input_timer(c)); }
CIV3_ADAPTER(input_timer_destroy, civ3::game::input_timer_destroy);
uint32_t civ3::game::lava_destroy(rc::Cpu& c) { return civ3::direct<civ3::units::int_vector_destruct>(c, the_lava(c)); }
CIV3_ADAPTER(lava_destroy, civ3::game::lava_destroy);
void civ3::game::campaign_record_destroy(rc::Cpu& c) { direct<hall_of_fame::record_destruct>(c, the_campaign_record(c)); }
CIV3_ADAPTER(campaign_record_destroy, civ3::game::campaign_record_destroy);
void civ3::game::history_destroy(rc::Cpu& c) { direct<history_destruct>(c, the_history(c)); }
CIV3_ADAPTER(history_destroy, civ3::game::history_destroy);
void civ3::game::victory_status_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::victory_status_destruct>(c, the_victory_status(c));
	return;
}
CIV3_ADAPTER(victory_status_destroy, civ3::game::victory_status_destroy);
void civ3::game::static_palette_destroy(rc::Cpu& c) { direct<engine::palette_destruct>(c, the_static_palette(c)); }
CIV3_ADAPTER(static_palette_destroy, civ3::game::static_palette_destroy);
uint32_t civ3::game::preferences_destroy(rc::Cpu& c) { return civ3::direct<civ3::game::preferences_destruct>(c,
	the_audio_preferences(c)); }
CIV3_ADAPTER(preferences_destroy, civ3::game::preferences_destroy);
uint32_t civ3::game::replay_city_tiles_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::units::int_vector_destruct>(c, the_replay_city_tiles(c));
}
CIV3_ADAPTER(replay_city_tiles_destroy, civ3::game::replay_city_tiles_destroy);
void civ3::game::replay_destroy(rc::Cpu& c) {
	civ3::direct<civ3::replay::destruct>(c, civ3::the_replay(c));
	return;
}
CIV3_ADAPTER(replay_destroy, civ3::game::replay_destroy);
void civ3::game::dummy_tile_destroy(rc::Cpu& c) {
	civ3::direct<civ3::tile::destruct>(c, dummy_tile(c));
	return;
}
CIV3_ADAPTER(dummy_tile_destroy, civ3::game::dummy_tile_destroy);
// The trade network's destructor, inlined: its own vtable, then its arrays
// freed.
void civ3::game::trade_net_destroy(rc::Cpu& c) {
	civ3::the_trade_net(c).vtable() = CIV3_VTABLE(trade_net_vtable);
	direct<trade_net::free_arrays>(c, the_trade_net(c));
}
CIV3_ADAPTER(trade_net_destroy, civ3::game::trade_net_destroy);

// A network game's join: no name, nothing to connect to (the empty string
// appended to what the loader left, zeros), not direct and not pending.
void civ3::game::mp_join_initialize(rc::Cpu& c) {
	civ3::mp_join_name(c).bytes()[0] = 0;
	Bytes(c, join_address(c).addr).strcat(::civ3::source_literals::str_none.get());
	civ3::mp_join_direct(c) = 0;
	civ3::mp_join_pending(c) = 0;
}
CIV3_ADAPTER(mp_join_initialize, civ3::game::mp_join_initialize);
