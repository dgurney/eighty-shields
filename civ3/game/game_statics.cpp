// The static constructors of the game's global lists, tables and constants,
// which the C runtime's table of initialisers (0x00680004) runs once before
// WinMain, and the destructors that they give atexit, which its exit calls
// on each walk of its callbacks, last registered first. What a constructor
// that writes no more than its globals returns no caller reads.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/game/path_finder.h"
#include "civ3/text.h"
#include "civ3/game/image_strings.h"
#include "civ3/engine/dataio.h"
#include "civ3/globals.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/remarks.h"
#include "civ3/crt/format_arguments.h"
#include "civ3/game/source_literals.h"
#include "civ3/raw.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/host_pointers.h"
#include "civ3/classes.h"
#include "platform/process.h"
#include "civ3/crt/format.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/unit.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/save.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/id_list.h"
#include "civ3/game/palace.h"
#include "civ3/game/replay.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

#include <cstring>
#include <iterator>
#include <memory>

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

// The global constructed by its class's constructor, and its destroyer
// given atexit.
template <auto Destroy, class Object, class... Args>
uint32_t construct_global(Object& object, Args&... args) {
	if constexpr (sizeof...(Args)) new (&object) Object(args...);
	else new (&object) Object;
	return at_exit<Destroy>();
}

CIV3_GLOBAL(deferred_deletions_destroyed, deferred_deletions_destroyed, uint8_t);

} // namespace

// The saved game's GUID starts as GUID_NULL. The copy goes through eax, ecx
// and edx, which no caller reads.
void civ3::game::save_guid_initialize(civ3::GameState& rules_state) {
	std::memcpy(civ3::raw_bytes(&rules_state.save_guid), civ3::raw_bytes(::source_literals::guid_null.ptr()), 16);
	return;
}
// The game's lists by id, empty, each with its destructor.
uint32_t civ3::game::city_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.city_list) CityIdList;
	return at_exit<&city_list_destroy>();
}
uint32_t civ3::game::colony_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.colony_list) ColonyIdList;
	return at_exit<&colony_list_destroy>();
}
uint32_t civ3::game::airbase_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.airbase_list) AirbaseIdList;
	return at_exit<&airbase_list_destroy>();
}
uint32_t civ3::game::radar_tower_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.radar_tower_list) RadarTowerIdList;
	return at_exit<&radar_tower_list_destroy>();
}
uint32_t civ3::game::outpost_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.outpost_list) OutpostIdList;
	return at_exit<&outpost_list_destroy>();
}
uint32_t civ3::game::victory_location_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.victory_location_list) VictoryLocationIdList;
	return at_exit<&victory_location_list_destroy>();
}
uint32_t civ3::game::unit_list_initialize(civ3::GameState& rules_state) {
	new (&rules_state.unit_list) UnitList;
	return at_exit<&unit_list_destroy>();
}
uint32_t civ3::game::deferred_deletions_initialize(civ3::GameState& rules_state) {
	new (&rules_state.deferred_deletions) DeferredDeletions;
	return at_exit<&deferred_deletions_destroy>();
}
// The deferred deletions' destructor at the exit, guarded by a bit of its
// own as the scenario screen's statics' are (screen_statics.cpp).
void civ3::game::deferred_deletions_destroy() {
	const uint8_t done = deferred_deletions_destroyed();
	if (done & 1) return;
	deferred_deletions_destroyed() = static_cast<uint8_t>(done | 1);
	std::destroy_at(&civ3::game_state.deferred_deletions);
}
// The deferred deletions' list's destructor: its slots freed, not the
// objects they hold; and its scalar deleting destructor, slot 0 of its
// vtable.
civ3::DeferredDeletions::~DeferredDeletions() {
	if (civ3::IdSlot* held = slots) {
		civ3::crt::operator_delete(static_cast<void*>(held));
		slots = 0;
	}
}
void civ3::DeferredDeletions::delete_with(uint32_t flags) {
	DeferredDeletions* l = this;
	l->~DeferredDeletions();
	if (flags & 1) civ3::crt::operator_delete(l);
}
// The tiles' chains of units: a list by id too.
uint32_t civ3::game::tile_units_initialize(civ3::GameState& rules_state) {
	new (&rules_state.tile_units) TileUnits;
	return at_exit<&tile_units_destroy>();
}
// A global whose destructor is empty, which atexit is given all the same.
uint32_t civ3::game::trivial_static_initialize() { return at_exit<&trivial_static_destroy>(); }
void civ3::game::trivial_static_destroy() { return; }
// The path finder's and the trade network's constructors, inlined, and
// their destructors.
uint32_t civ3::game::path_finder_initialize(civ3::GameState& rules_state) {
	new (&rules_state.path_finder) PathFinder;
	return at_exit<&path_finder_destroy>();
}
void civ3::game::path_finder_destroy() { std::destroy_at(&civ3::game_state.path_finder); }
uint32_t civ3::game::trade_net_initialize(civ3::GameState& rules_state) {
	new (&rules_state.trade_net) civ3::TradeNet;
	return at_exit<&trade_net_destroy>();
}
// The stealth attack's candidates (unit_choose_stealth_target), an empty
// vector.
uint32_t civ3::game::stealth_target_candidates_initialize(civ3::GameState& rules_state) {
	new (&rules_state.stealth_target_candidates) std::vector<int32_t>;
	return at_exit<&stealth_target_candidates_destroy>();
}
// The arrays of objects, each element constructed in order, as the C
// runtime's array iterator does.
uint32_t civ3::game::players_initialize(civ3::GameState& rules_state) {
	std::uninitialized_default_construct(std::begin(rules_state.players), std::end(rules_state.players));
	return at_exit<&players_destroy>();
}
uint32_t civ3::game::palaces_initialize(civ3::GameState& rules_state) {
	std::uninitialized_default_construct(std::begin(rules_state.palaces), std::end(rules_state.palaces));
	return at_exit<&palaces_destroy>();
}
// That destructor, which exit calls: each palace's (its DataIO's), from the
// last.
void civ3::game::palaces_destroy() {
	for (uint32_t k = Palace::count; k-- > 0;) std::destroy_at(&civ3::game_state.palaces[k]);
}
namespace {

CIV3_GLOBAL(remark_return_address, remark_return_address, uint32_t);
CIV3_GLOBAL_INIT(remark_output, remark_output, civ3::game::RemarkOutput,
                 &civ3::game::remark_output_debug_string);

} // namespace

// The debug remarks' group MAIN, as the remarks' add of a group adds one,
// then the groups that the command line's /R switches turn on. MAIN is the
// first group already: the image's table holds it alone, and the only other
// add (the network layer's NetWork, 0x00499810, an initialiser before this
// one) puts its group after it. So the add finds it at 0 and goes on.
uint32_t civ3::game::remark_groups_initialize(civ3::GameState& rules_state) {
	rules_state.remark_groups_enabled = 0;
	remark_parse_command_line(rules_state, command_line());
	const uint32_t result = print_main_remark(rules_state, 1, ::civ3::source_literals::str_adding_remark_group.ptr(), 0u, rules_state.remark_group_main);
	remark_return_address() = 0;
	return result;
}
const char* civ3::game::command_line() { return civ3::pointer_from_host<const char>(""); }

// The debug remarks' output (0x0072d6b8's function): the text to the debugger.
uint32_t civ3::game::remark_output_debug_string(const char* text, int32_t) {
	platform::process::debug_output(civ3::host_text(text));
	return 0;
}
// The bad-group notice (0x0058a820) uses the original's formatting and the
// same callback as the group's lines.
static uint32_t output_remark(const char* format, civ3::crt::FormatArguments args) {
	uint8_t buffer_storage[0x400]{};

	char* const buffer = reinterpret_cast<char*>(buffer_storage);
	civ3::crt::format_list(buffer, 0x3fc, format, args);
	const civ3::game::RemarkOutput output = remark_output();
	return output(static_cast<const char*>(buffer), 0);
}

// The group's threshold is two bits in the enable mask (0x0058ab60).
uint32_t civ3::game::print_group(civ3::GameState& rules_state, const char* group, int32_t level, const char* format, crt::FormatArguments args) {
	uint8_t line_storage[0x400]{};
	const uint32_t count = rules_state.remark_group_count;
	uint32_t index = 0;
	while (index < count && rules_state.remark_group_names[static_cast<int32_t>(index)] != group) ++index;
	if (index == count) {
		const std::array words{crt::format_argument(group)};
		output_remark(::source_literals::str_remark_group_not_found.ptr(), crt::FormatArguments(words));
		index = 0;
	}
	const uint64_t enabled = rules_state.remark_groups_enabled;
	const int32_t limit = static_cast<int32_t>((enabled >> ((2u * index) & 63u)) & 3u);
	if (level > limit) return 0;
	if (!format) return 1;

	char* const line = reinterpret_cast<char*>(line_storage);
	crt::strncpy_msvc(line, group, 0x40u);
	char* const text = line;
	const uint32_t end = static_cast<uint32_t>(std::strlen(text));
	text[end] = ':';
	text[end + 1] = ' ';
	const uint32_t available = 0x3fc - end - 2;
	const uint32_t written = crt::format_list(line + static_cast<int32_t>(end + 2), available, format, args);
	// A truncated format returns -1, which puts the newline over the space.
	civ3::cstr::copy(text + end + 2 + static_cast<int32_t>(written), ::civ3::source_literals::str_newline.get());
	const RemarkOutput output = remark_output();
	output(line, level);
	return 1;
}

// /R<0-3> changes all groups, /R<0-3>:<group> changes the matching groups
// (0x0058a940). A prefix of a group name matches if its token has ended.
void civ3::game::remark_parse_command_line(civ3::GameState& rules_state, const char* line) {
	[[maybe_unused]] int32_t level_slot{};
	const char* const command = line;
	const auto at = [&](uint32_t k) { return static_cast<uint8_t>(command[k]); };
	uint32_t p = 0;
	while (const uint8_t ch = at(p)) {
		++p;
		if (ch != '/' || at(p) != 'R') continue;
		++p;
		const int32_t level = static_cast<int8_t>(command[p]) - '0';
		level_slot = level;
		if (static_cast<uint32_t>(level) > 3u) continue;
		++p;
		rules_state.remarks_on = 1;
		const uint8_t next = at(p);
		if (next == ' ' || next == 0) {
			rules_state.remark_groups_enabled = static_cast<uint64_t>(level) * 0x5555555555555555ull;
			continue;
		}
		++p;
		if (next != ':') continue;
		const uint32_t count = rules_state.remark_group_count;
		for (uint32_t i = 0; i < count; ++i) {
			const char* const name = (rules_state.remark_group_names[i]);
			uint32_t s = p, t = 0;
			while (const int8_t ch = static_cast<int8_t>(command[s])) {
				const int8_t other = static_cast<int8_t>(name[t]);
				if (crt::to_upper(static_cast<uint32_t>(ch)) != crt::to_upper(static_cast<uint32_t>(other))) break;
				++s;
				++t;
			}
			const uint8_t end = at(s);
			if (end != ' ' && end != 0) continue;
			const uint32_t shift = (2u * i) & 63u;
			const uint64_t bits = rules_state.remark_groups_enabled;
			rules_state.remark_groups_enabled = (bits & ~(uint64_t{3} << shift)) | (static_cast<uint64_t>(level) << shift);
		}
	}
}
// The game's base (game.h's Game): its DataIO, its date and its plague with
// the plague's two dates, then its FOURCCs, the arrays none, the rules'
// defaults of a new game's set-up and the United Nations' election none.
// The original resets the dates and clears the plague's two dwords twice.
// The plague: its DataIO and its two dates, then "PLGI" and its reset.
civ3::Plague::Plague(civ3::GameState& rules_state) : start(rules_state), checked(rules_state) {
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_plgi.get()), true);
	reset(rules_state);
}
void civ3::Plague::reset(civ3::GameState& rules_state) {
	checked.reset_to_start(rules_state);
	start.reset_to_start(rules_state);
	occurrences = 0;
	unknown_1c = 0;
}
civ3::GameBase::GameBase(civ3::GameState& rules_state) : date(rules_state), plague(rules_state) {
	GameBase* g = this;
	g->random.state = 0;
	g->fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_game_fourcc.get()), true);
	g->ai_patrol = 1;
	g->per_continent = 0;
	g->per_tech_1 = 0;
	g->wonder_cities = 0;
	g->wonders_built = 0;
	g->building_kinds = 0;
	g->building_kinds_often = 0;
	g->unit_type_kinds = 0;
	g->unit_type_kinds_often = 0;
	g->tech_kinds = 0;
	g->last_player = 0;
	g->continent_count = 0;
	g->airbase_count = 0;
	g->victory_location_count = 0;
	g->unknown_340[3] = 0x42;
	g->unknown_340[4] = 0x42;
	g->record_version = 5;
	g->unknown_340[7] = 5;
	g->radar_tower_count = 0;
	g->outpost_count = 0;
	g->unknown_158 = 0;
	g->is_offline_mp = 0;
	g->is_pbem = 0;
	g->password[0] = 0;
	g->time_limit = 0;
	g->victory_point_limit = 50000;
	g->turn_limit = 540;
	g->play_time = 0;
	g->unknown_340[0] = 1;
	g->unknown_340[1] = 20000;
	g->unknown_340[2] = 100000;
	g->unknown_340[5] = 10;
	g->unknown_340[6] = 10;
	g->unknown_340[8] = 100;
	g->unknown_340[9] = 25;
	g->unknown_340[10] = 1000;
	g->gold_for_capture = 0;
	g->aggression = 2;
	g->date.reset_to_start(rules_state);
	g->plague.reset(rules_state);
	g->un_owner = -1;
	g->un_accepted = 0;
	for (uint32_t i = 0; i < 32; ++i) {
		g->un_voted[i] = 0;
		g->un_votes[i] = 0;
		g->un_candidates[i] = 0;
	}
}
// The history (score.h's History): its DataIO, no turns, no players, "HIST";
// and its clear, each turn deleted (slot 0 with 1) from the first.
civ3::History::History() {
	first = nullptr;
	last = nullptr;
	turn_count = 0;
	players = 0;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_hist.get()), true);
}
void civ3::History::clear() {
	History* h = this;
	h->turn_count = 0;
	h->players = 0;
	while (HistoryTurn* first = h->first) {
		civ3::HistoryTurn* next = first->next;
		first->delete_with(1);
		h->first = next;
	}
	h->last = nullptr;
}
// Its destructor at the exit (history_destroy's): its vtable, the clear
// inlined, then its DataIO's; and its scalar deleting destructor (slot 0).
civ3::History::~History() { clear(); }
civ3::DataIO* civ3::History::delete_this(uint32_t flags) { return delete_object(flags); }
// Scalar deleting destructor of a HistoryTurn (0x00541d10).
civ3::HistoryTurn::~HistoryTurn() {
	for (int32_t* const p : {players, power, scores, cultures, victory_points}) {
		if (p) civ3::crt::operator_delete(p);
	}
}
void civ3::HistoryTurn::delete_with(uint32_t flags) {
	HistoryTurn* t = this;
	t->~HistoryTurn();
	if (flags & 1) civ3::crt::operator_delete(t);
}
// A palace (palace.h's Palace), an element of the players' array: its
// DataIO, no levels to build, "PalV", its block from its achievements to
// those levels.
civ3::Palace::Palace() {
	levels_to_build = 0;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_palv.get()), true);
	set_block(this, civ3::palace_block);
}
// The objects constructed by their classes' constructors.
uint32_t civ3::game::unit_art_initialize() { return construct_global<&engine::unit_art_destroy>(civ3::the_unit_art()); }
uint32_t civ3::game::input_timer_initialize(civ3::GameState& rules_state) { return construct_global<&input_timer_destroy>(rules_state.input_timer); }
uint32_t civ3::game::lava_initialize(civ3::GameState& rules_state) { return construct_global<&lava_destroy>(rules_state.lava); }
uint32_t civ3::game::game_initialize(civ3::GameState& rules_state) { return construct_global<&game_destroy>(rules_state.game, rules_state); }
uint32_t civ3::game::opengl_renderer_initialize() {
	return construct_global<&opengl_renderer_destroy>(civ3::the_line_renderer());
}
uint32_t civ3::game::history_initialize(civ3::GameState& rules_state) { return construct_global<&history_destroy>(rules_state.history); }
uint32_t civ3::game::static_palette_initialize() {
	return construct_global<&static_palette_destroy>(civ3::the_static_palette());
}
uint32_t civ3::game::replay_city_tiles_initialize(civ3::GameState& rules_state) {
	return construct_global<&replay_city_tiles_destroy>(rules_state.replay_city_tiles);
}
uint32_t civ3::game::flak_units_initialize(civ3::GameState& rules_state) {
	units::flak_units_clear(rules_state);
	return at_exit<&flak_units_destroy>();
}
uint32_t civ3::game::dummy_tile_initialize(civ3::GameState& rules_state) { return construct_global<&dummy_tile_destroy>(rules_state.dummy_tile, rules_state); }
uint32_t civ3::game::campaign_record_initialize(civ3::GameState& rules_state) {
	return construct_global<&campaign_record_destroy>(rules_state.campaign_record, rules_state);
}
uint32_t civ3::game::replay_initialize(civ3::GameState& rules_state) { return construct_global<&replay_destroy>(rules_state.replay); }
// Their destroyers, each its class's destructor on its global.
void civ3::game::input_timer_destroy() { std::destroy_at(&civ3::game_state.input_timer); }
uint32_t civ3::game::lava_destroy() {
	std::destroy_at(&civ3::game_state.lava);
	return 0;
}
void civ3::game::campaign_record_destroy() { std::destroy_at(&civ3::game_state.campaign_record); }
void civ3::game::history_destroy() { std::destroy_at(&civ3::game_state.history); }
void civ3::game::static_palette_destroy() { std::destroy_at(&civ3::the_static_palette()); }
uint32_t civ3::game::replay_city_tiles_destroy() {
	std::destroy_at(&civ3::game_state.replay_city_tiles);
	return 0;
}
void civ3::game::replay_destroy() { std::destroy_at(&civ3::game_state.replay); }
void civ3::game::dummy_tile_destroy() { std::destroy_at(&civ3::game_state.dummy_tile); }
// The trade network's destructor, inlined: its own vtable, then its arrays
// freed.
void civ3::game::trade_net_destroy() { std::destroy_at(&civ3::game_state.trade_net); }
