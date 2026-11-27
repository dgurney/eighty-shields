// The static constructors of the game's global lists, tables and constants,
// which the C runtime's table of initialisers (0x00680004) runs once before
// WinMain, and the destructors that they give atexit, which its exit calls
// on each walk of its callbacks, last registered first. What a constructor
// that writes no more than its globals returns no caller reads.
#include "platform/lifetime.h"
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
#include "civ3/guest/platform.h"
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

namespace {

template <auto Destroy>
uint32_t at_exit() {
	return platform::lifetime::on_exit(Destroy);
}

template <auto Construct, auto Destroy, class Object>
uint32_t construct_global(Object object) {
	Construct(object);
	return at_exit<Destroy>();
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

// A list by id as its constructor leaves it: empty, with no slots.
template <class List> void empty_id_list(List l, civ3::Vtable vtable) {
	l.vtable() = vtable;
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
void civ3::game::spaceship_colors_initialize() {
	color(spaceship_colors()[0], -0x44, 0x73, 0x34);
	return;
}
void civ3::game::spaceship_ready_colors_initialize() {
	color(spaceship_colors()[1], 0x17, 0x5d, 0x40);
	return;
}
void civ3::game::unread_spaceship_colors_initialize() {
	color(unread_spaceship_colors()[0], -0x44, 0x73, 0x34);
	return;
}
void civ3::game::unread_spaceship_ready_colors_initialize() {
	color(unread_spaceship_colors()[1], 0x17, 0x5d, 0x40);
	return;
}
// The saved game's GUID starts as GUID_NULL. The copy goes through eax, ecx
// and edx, which no caller reads.
void civ3::game::save_guid_initialize() {
	civ3::bytes_of(save_guid()).copy_forward(Bytes(::source_literals::guid_null.ptr()), 16);
	return;
}
// The game's lists by id, empty, each with the destructor that frees its
// slots.
uint32_t civ3::game::city_list_initialize() {
	empty_id_list(the_city_list(), CIV3_VTABLE(city_id_list_vtable));
	return at_exit<&city_list_destroy>();
}
uint32_t civ3::game::colony_list_initialize() {
	empty_id_list(colonies(), CIV3_VTABLE(colony_id_list_vtable));
	return at_exit<&colony_list_destroy>();
}
uint32_t civ3::game::airbase_list_initialize() {
	empty_id_list(airbases(), CIV3_VTABLE(airbase_id_list_vtable));
	return at_exit<&airbase_list_destroy>();
}
uint32_t civ3::game::radar_tower_list_initialize() {
	empty_id_list(radar_towers(), CIV3_VTABLE(radar_tower_id_list_vtable));
	return at_exit<&radar_tower_list_destroy>();
}
uint32_t civ3::game::outpost_list_initialize() {
	empty_id_list(outposts(), CIV3_VTABLE(outpost_id_list_vtable));
	return at_exit<&outpost_list_destroy>();
}
uint32_t civ3::game::victory_location_list_initialize() {
	empty_id_list(victory_locations(), CIV3_VTABLE(victory_location_id_list_vtable));
	return at_exit<&victory_location_list_destroy>();
}
uint32_t civ3::game::unit_list_initialize() {
	empty_id_list(the_unit_list(), CIV3_VTABLE(unit_id_list_vtable));
	return at_exit<&unit_list_destroy>();
}
uint32_t civ3::game::deferred_deletions_initialize() {
	empty_id_list(the_deferred_deletions(), CIV3_VTABLE(deferred_deletions_vtable));
	return at_exit<&deferred_deletions_destroy>();
}
// The deferred deletions' destructor, guarded by a bit of its own as the
// scenario screen's statics' are (screen_statics.cpp): the list's vtable
// and its slots freed.
void civ3::game::deferred_deletions_destroy() {
	const uint8_t done = deferred_deletions_destroyed().get();
	if (done & 1) return;
	const civ3::IdList l = the_deferred_deletions();
	l.vtable() = CIV3_VTABLE(deferred_deletions_vtable);
	deferred_deletions_destroyed() = static_cast<uint8_t>(done | 1);
	if (const gaddr<civ3::IdSlot> slots = l.slots().get()) {
		civ3::crt::operator_delete(civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	return;
}
// The deferred deletions' list's scalar deleting destructor, slot 0 of its
// vtable: its vtable, its slots freed, and itself where the flags say.
civ3::IdList civ3::game::deferred_deletions_delete(IdList l, uint32_t flags) {
	l.vtable() = CIV3_VTABLE(deferred_deletions_vtable);
	if (const gaddr<civ3::IdSlot> slots = l.slots().get()) {
		civ3::crt::operator_delete(civ3::gaddr<void>(slots));
		l.slots().set(0);
	}
	if (flags & 1) civ3::crt::operator_delete(l.ptr());
	return l;
}
// The tiles' chains of units: a list by id too, with the id that a lookup
// outside its slots gives, 0 until the game's start sets it to -1.
uint32_t civ3::game::tile_units_initialize() {
	const civ3::TileUnits l = civ3::the_tile_units();
	empty_id_list(l, CIV3_VTABLE(tile_units_vtable));
	l.no_unit() = 0;
	return at_exit<&tile_units_destroy>();
}
// A global whose destructor is empty, which atexit is given all the same.
uint32_t civ3::game::trivial_static_initialize() { return at_exit<&trivial_static_destroy>(); }
void civ3::game::trivial_static_destroy() { return; }
// The objects whose constructors are inlined: a vtable and the fields the
// constructor sets.
uint32_t civ3::game::advisor_words_initialize() {
	the_advisor_words().vtable() = CIV3_VTABLE(advisor_words_vtable);
	return at_exit<&advisor_words_destroy>();
}
// The path finder's dword at 0x18, which nothing else writes, and its
// building flags.
uint32_t civ3::game::path_finder_initialize() {
	const PathFinder finder = the_path_finder();
	finder.vtable() = CIV3_VTABLE(path_finder_vtable);
	finder.ability() = 0;
	finder.improvement_flags() = 0;
	return at_exit<&path_finder_destroy>();
}
// Their destructors, which only put the class's vtable back.
void civ3::game::advisor_words_destroy() {
	the_advisor_words().vtable() = CIV3_VTABLE(advisor_words_vtable);
	return;
}
void civ3::game::path_finder_destroy() {
	the_path_finder().vtable() = CIV3_VTABLE(path_finder_vtable);
	return;
}
// The advisors' words' scalar deleting destructor, slot 0 of their vtable.
civ3::AdvisorWords civ3::game::advisor_words_delete(AdvisorWords self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(advisor_words_vtable);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The trade network without its arrays: their pointers null.
uint32_t civ3::game::trade_net_initialize() {
	const civ3::TradeNet net = civ3::the_trade_net();
	net.vtable() = CIV3_VTABLE(trade_net_vtable);
	net.per_tile().set(0);
	net.kept_steps().set(0);
	net.kept_frontier().set(0);
	net.steps().set(0);
	net.frontier().set(0);
	return at_exit<&trade_net_destroy>();
}
// The stealth attack's candidates (unit_choose_stealth_target), an empty
// vector. Its allocator, an empty class's byte that nothing reads, is 0
// (the original copies the top byte of the dword that `push ecx` reserves).
uint32_t civ3::game::stealth_target_candidates_initialize() {
	const civ3::biq::IntVector v = civ3::stealth_target_candidates();
	v.allocator() = 0;

	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return at_exit<&stealth_target_candidates_destroy>();
}
// The arrays of objects, through the C runtime's array iterators.
uint32_t civ3::game::players_initialize() {
	civ3::crt::eh_vector_constructor_iterator(the_players().ptr(), sizeof(Player::Layout), Player::count, code_of<&player_construct>(), code_of<&players::destruct>());
	return at_exit<&players_destroy>();
}
uint32_t civ3::game::cursor_sprites_initialize() {
	civ3::crt::eh_vector_constructor_iterator(cursor_sprites().ptr(), sizeof(Sprite::Layout), 23, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	return at_exit<&cursor_sprites_destroy>();
}
uint32_t civ3::game::palaces_initialize() {
	civ3::crt::eh_vector_constructor_iterator(the_palaces().ptr(), sizeof(Palace::Layout), Palace::count, code_of<&palace_construct>(), code_of<&dataio_only_destruct>());
	return at_exit<&palaces_destroy>();
}
// That destructor, which exit calls: the 32 palaces' DataIO parts.
void civ3::game::palaces_destroy() {
	civ3::crt::eh_vector_destructor_iterator(the_palaces().ptr(), sizeof(Palace::Layout), Palace::count, code_of<&dataio_only_destruct>());
	return;
}
// The destructor of the classes whose own destructor is DataIO's alone (the
// palaces' and others' that the linker folded into one).
void civ3::game::dataio_only_destruct(DataIO self) {
	engine::dataio_destruct(self);
}
// The scalar deleting destructor shared by the palace's vtable and three
// other classes' (0x004ac3d0).
civ3::DataIO civ3::game::dataio_only_delete(DataIO self, uint32_t flags) {
	dataio_only_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}
namespace {

CIV3_GLOBAL(remark_return_address, remark_return_address, uint32_t);
CIV3_GLOBAL_INIT(remark_output, remark_output, civ3::game::RemarkOutput,
                 civ3::code_of<&civ3::game::remark_output_debug_string>().as<uint32_t(civ3::gaddr<const char>, int32_t)>());

} // namespace

// The debug remarks' group MAIN, as the remarks' add of a group adds one,
// then the groups that the command line's /R switches turn on. MAIN is the
// first group already: the image's table holds it alone, and the only other
// add (the network layer's NetWork, 0x00499810, an initialiser before this
// one) puts its group after it. So the add finds it at 0 and goes on.
uint32_t civ3::game::remark_groups_initialize() {
	remark_levels() = 0;
	const gaddr<const char> line = civ3::pointer_from_host<const char>(platform::process::command_line());
	remark_parse_command_line(line);
	const uint32_t result = print_main_remark(1, ::civ3::source_literals::str_adding_remark_group.ptr(), 0u, ::civ3::image_strings::remark_group_main().get());
	remark_return_address() = 0;
	return result;
}
// A date in place: its DataIO, the date's vtable and its reset.
void construct_date(const civ3::Date& d) {
	civ3::engine::dataio_construct(d.as<civ3::DataIO>());
	d.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(d);
}

// The debug remarks' output (0x0072d6b8's function): the text to the debugger.
uint32_t civ3::game::remark_output_debug_string(gaddr<const char> text) {
	platform::process::debug_output(civ3::host_text(text));
	return 0;
}
// The bad-group notice (0x0058a820) uses the original's formatting and the
// same callback as the group's lines.
static uint32_t output_remark(civ3::gaddr<const char> format, civ3::crt::FormatArguments args) {
	uint8_t buffer_storage[0x400]{};

	const civ3::gaddr<char> buffer = civ3::local_view<uint8_t[0x400]>(buffer_storage).ptr().as<char>();
	civ3::crt::format_list(buffer, 0x3fc, format, args);
	const civ3::game::RemarkOutput output = remark_output();
	return output(buffer.as<const char>(), 0);
}

// The group's threshold is two bits in the enable mask (0x0058ab60).
uint32_t civ3::game::print_group(gaddr<const char> group, int32_t level, gaddr<const char> format, crt::FormatArguments args) {
	uint8_t line_storage[0x400]{};
	const uint32_t count = remark_group_count();
	uint32_t index = 0;
	while (index < count && remark_group_names()[index].get() != group) ++index;
	if (index == count) {
		const std::array words{crt::format_argument(group)};
		output_remark(::source_literals::str_remark_group_not_found.ptr(), crt::FormatArguments(words));
		index = 0;
	}
	const uint64_t enabled = remark_levels();
	const int32_t limit = static_cast<int32_t>((enabled >> ((2u * index) & 63u)) & 3u);
	if (level > limit) return 0;
	if (!format) return 1;

	const Bytes line(civ3::local_view<uint8_t[0x400]>(line_storage).ptr());
	crt::strncpy_msvc(line.ptr<char>(), group, 0x40u);
	const uint32_t end = static_cast<uint32_t>(line.str().size());
	line.at<uint8_t>(end) = ':';
	line.at<uint8_t>(end + 1) = ' ';
	const Bytes body = line + end + 2;
	const uint32_t available = 0x3fc - end - 2;
	const uint32_t written = crt::format_list(body.ptr<char>(), available, format, args);
	(body + written).strcpy(::civ3::source_literals::str_newline.get());
	const RemarkOutput output = remark_output();
	output(line.ptr<const char>(), level);
	return 1;
}

// /R<0-3> changes all groups, /R<0-3>:<group> changes the matching groups
// (0x0058a940). A prefix of a group name matches if its token has ended.
void civ3::game::remark_parse_command_line(gaddr<const char> line) {
	civ3::storage_t<int32_t> level_slot_storage{};
	const Local<int32_t> level_slot = civ3::local_view<int32_t>(level_slot_storage);
	const Bytes command(line);
	uint32_t p = 0;
	while (const uint8_t ch = command.at<uint8_t>(p)) {
		++p;
		if (ch != '/' || command.at<uint8_t>(p) != 'R') continue;
		++p;
		const int32_t level = command.at<int8_t>(p) - '0';
		level_slot.set(level);
		if (static_cast<uint32_t>(level) > 3u) continue;
		++p;
		remarks_on() = 1;
		const uint8_t next = command.at<uint8_t>(p);
		if (next == ' ' || next == 0) {
			remark_levels() = static_cast<uint64_t>(level) * 0x5555555555555555ull;
			continue;
		}
		++p;
		if (next != ':') continue;
		const uint32_t count = remark_group_count();
		for (uint32_t i = 0; i < count; ++i) {
			const Bytes name(remark_group_names()[i]);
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
			const uint64_t bits = remark_levels();
			remark_levels() = (bits & ~(uint64_t{3} << shift)) | (static_cast<uint64_t>(level) << shift);
		}
	}
}
// The game's base (game.h's Game): its DataIO, its date and its plague with
// the plague's two dates, then its FOURCCs, the arrays none, the rules'
// defaults of a new game's set-up and the United Nations' election none.
// The original resets the dates and clears the plague's two dwords twice.
civ3::Game civ3::game::game_base_construct(const civ3::Game g) {
	civ3::engine::dataio_construct(g.as<civ3::DataIO>());
	g.random().state() = 0;
	construct_date(g.date());
	const civ3::Plague plague = g.plague();
	civ3::engine::dataio_construct(plague.as<civ3::DataIO>());
	construct_date(plague.start());
	construct_date(plague.checked());
	plague.io().vtable() = CIV3_VTABLE(plague_vtable);
	plague.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_plgi.get()), true);
	const auto reset_plague = [&] {
		civ3::date::construct(plague.checked());
		civ3::date::construct(plague.start());
		plague.occurrences() = 0;
		plague.unknown_1c() = 0;
	};
	reset_plague();
	g.io().vtable() = CIV3_VTABLE(game_base_vtable);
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
	civ3::date::construct(g.date());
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
// The history (score.h's History): its DataIO, no turns, no players, "HIST";
// and its clear, each turn deleted (slot 0 with 1) from the first.
civ3::History civ3::game::history_construct(History h) {
	engine::dataio_construct(h.io());
	h.io().vtable() = CIV3_VTABLE(history_vtable);
	h.first() = nullptr;
	h.last() = nullptr;
	h.turn_count() = 0;
	h.players() = 0;
	h.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_hist.get()), true);
	return h;
}
void civ3::game::history_clear(History h) {
	h.turn_count() = 0;
	h.players() = 0;
	while (const HistoryTurn first = *h.first()) {
		const gaddr<civ3::HistoryTurn> next = first.next().get();
		first.delete_with(1);
		h.first().set(next);
	}
	h.last() = nullptr;
}
// Its destructor at the exit (history_destroy's): its vtable, the clear
// inlined, then its DataIO's; and its scalar deleting destructor (slot 0).
void civ3::game::history_destruct(const civ3::History h) {
	h.io().vtable() = CIV3_VTABLE(history_vtable);
	history_clear(h);
	engine::dataio_destruct(h.io());
}
civ3::History civ3::game::history_delete(History self, uint32_t flags) {
	civ3::game::history_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// Scalar deleting destructor of a HistoryTurn (0x00541d10).
civ3::HistoryTurn civ3::game::history_turn_delete(HistoryTurn t, uint32_t flags) {
	t.vtable() = CIV3_VTABLE(history_turn_vtable);
	for (const civ3::gaddr<int32_t> p : {t.players().get(), t.power().get(), t.scores().get(), t.cultures().get(),
	                         t.victory_points().get()}) {
		if (p) civ3::crt::operator_delete(p);
	}
	if (flags & 1) civ3::crt::operator_delete(t.ptr());
	return t;
}
// A palace (palace.h's Palace), an element of the players' array: its
// DataIO, no levels to build, "PalV", its block from its achievements to
// those levels.
civ3::Palace civ3::game::palace_construct(const civ3::Palace p) {
	civ3::engine::dataio_construct(p.as<civ3::DataIO>());
	p.io().vtable() = CIV3_VTABLE(palace_vtable);
	p.levels_to_build() = 0;
	p.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_palv.get()), true);
	p.io().set_block(p, civ3::palace_block);
	return p;
}
// The game, its base's constructor's object with the game's own vtable.
civ3::Game civ3::game::game_construct(Game self) {
	civ3::game::game_base_construct(self);
	self.io().vtable() = CIV3_VTABLE(game_vtable);
	return self;
}
// An int vector with no storage. The allocator, an empty class's byte
// that nothing reads, is 0 (the original takes the byte at esp+3 after its
// `push ecx`: the top byte of `this`).
civ3::biq::IntVector civ3::game::int_vector_construct_empty(const civ3::biq::IntVector v) {
	v.allocator() = 0;

	v.first().set(0);
	v.last().set(0);
	v.end().set(0);
	return v;
}
// The objects constructed by their classes' constructors.
uint32_t civ3::game::unit_art_initialize() {
	engine::unit_art_construct(civ3::the_unit_art());
	return at_exit<&engine::unit_art_destroy>();
}
uint32_t civ3::game::citizen_art_initialize() {
	return construct_global<&citizen_art_construct, &citizen_art_destroy>(the_citizen_art());
}
uint32_t civ3::game::input_timer_initialize() {
	return construct_global<&engine::timer_construct, &input_timer_destroy>(the_input_timer());
}
uint32_t civ3::game::lava_initialize() {
	return construct_global<&int_vector_construct_empty, &lava_destroy>(the_lava());
}
uint32_t civ3::game::game_initialize() {
	return construct_global<&game_construct, &game_destroy>(the_game());
}
uint32_t civ3::game::opengl_renderer_initialize() {
	return construct_global<&engine::opengl_construct, &opengl_renderer_destroy>(the_opengl_renderer());
}
uint32_t civ3::game::history_initialize() {
	return construct_global<&history_construct, &history_destroy>(the_history());
}
uint32_t civ3::game::victory_status_initialize() {
	return construct_global<&ui::victory_status_construct, &victory_status_destroy>(the_victory_status());
}
uint32_t civ3::game::static_palette_initialize() {
	return construct_global<&engine::palette_construct, &static_palette_destroy>(the_static_palette());
}
uint32_t civ3::game::preferences_initialize() {
	return construct_global<&preferences_construct, &preferences_destroy>(the_audio_preferences());
}
uint32_t civ3::game::replay_city_tiles_initialize() {
	return construct_global<&int_vector_construct_empty, &replay_city_tiles_destroy>(the_replay_city_tiles());
}
uint32_t civ3::game::flak_units_initialize() {
	units::flak_units_construct();
	return at_exit<&flak_units_destroy>();
}
uint32_t civ3::game::dummy_tile_initialize() {
	return construct_global<&tile_construct, &dummy_tile_destroy>(dummy_tile());
}
uint32_t civ3::game::campaign_record_initialize() {
	civ3::hall_of_fame::record_construct(the_campaign_record());
	return at_exit<&campaign_record_destroy>();
}
uint32_t civ3::game::replay_initialize() {
	civ3::replay::construct(civ3::the_replay());
	return at_exit<&replay_destroy>();
}
// Their destroyers, each its class's destructor on its global.
uint32_t civ3::game::input_timer_destroy() { return civ3::engine::timer_destruct(the_input_timer()); }
uint32_t civ3::game::lava_destroy() { return civ3::units::int_vector_destruct(the_lava()); }
void civ3::game::campaign_record_destroy() { hall_of_fame::record_destruct(the_campaign_record()); }
void civ3::game::history_destroy() { history_destruct(the_history()); }
void civ3::game::victory_status_destroy() {
	civ3::ui::victory_status_destruct(the_victory_status());
	return;
}
void civ3::game::static_palette_destroy() { engine::palette_destruct(the_static_palette()); }
uint32_t civ3::game::preferences_destroy() { return civ3::game::preferences_destruct(the_audio_preferences()); }
uint32_t civ3::game::replay_city_tiles_destroy() {
	return civ3::units::int_vector_destruct(the_replay_city_tiles());
}
void civ3::game::replay_destroy() {
	civ3::replay::destruct(civ3::the_replay());
	return;
}
void civ3::game::dummy_tile_destroy() {
	civ3::tile::destruct(dummy_tile());
	return;
}
// The trade network's destructor, inlined: its own vtable, then its arrays
// freed.
void civ3::game::trade_net_destroy() {
	civ3::the_trade_net().vtable() = CIV3_VTABLE(trade_net_vtable);
	trade_net::free_arrays(the_trade_net());
}
// A network game's join: no name, nothing to connect to (the empty string
// appended to what the loader left, zeros), not direct and not pending.
void civ3::game::mp_join_initialize() {
	civ3::mp_join_name().bytes()[0] = 0;
	civ3::bytes_of(join_address()).strcat(::civ3::source_literals::str_none.get());
	civ3::mp_join_direct() = 0;
	civ3::mp_join_pending() = 0;
}
