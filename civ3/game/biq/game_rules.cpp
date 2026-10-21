// The scenario's GAME and RULE objects (docs/re/bic.md, "The other
// sections"): their constructors, resets, destructors, record readers and
// the GAME object's setter of its playable civilizations. The code is the
// same in both releases but for GOG's reset of the GAME object, whose
// compiler calls the clamp once for equal values and copies "Unknown" a byte
// at a time, and the GAME reader's test of the version, which differs only
// for a NaN.
//
// The resets clamp constants to the fields' ranges, as the editor's setters
// do [guess], so the results are constants; they still make the calls, at
// the originals' depths, as their argument pushes accumulate until a pop of
// several. GOG's strncpy keeps the ebx it saves (kept.json).

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(biq_game_setup_reset);
CIV3_HAND_WRITTEN(biq_game_setup_set_playable_civ_count);

namespace {

using civ3::Holding;
using civ3::biq::GameSetup;
using civ3::biq::Rules;
using rc::Cpu;

int32_t clamp_at(Cpu& c, uint32_t depth, int32_t v, int32_t lo, int32_t hi) {
	return static_cast<int32_t>(civ3::call_at(c, depth, civ3_clamp_int,
	                                          {static_cast<uint32_t>(v), static_cast<uint32_t>(lo),
	                                           static_cast<uint32_t>(hi)}));
}

// The GAME object's timescale, as reset sets it: the turns of each of its
// seven parts, and the years (base time units) of each turn in them.
constexpr int32_t timescale_turns[7] = {25, 25, 40, 50, 100, 100, 100};
constexpr int32_t timescale_units[7] = {50, 40, 25, 20, 10, 5, 2};

} // namespace

CIV3_THISCALL(biq_game_setup_construct, 0) {
	const GameSetup g(c, c.ecx);
	const Holding esi(c, &Cpu::esi, g.addr);
	g.playable_civs() = nullptr;
	g.civ_alliances() = nullptr;
	g.unknown_b0() = 0;
	civ3::method_at(c, 4, civ3_biq_game_setup_reset, g.addr);
	return g.addr;
}

// set_playable_civ_count(n): both arrays freed, and n of each allocated, the
// civilizations -1 and the alliances 0. Returns what the original leaves:
// n for a positive n, else 0.
CIV3_THISCALL(biq_game_setup_set_playable_civ_count, 1) {
	const GameSetup g(c, c.ecx);
	const uint32_t n = A(0);
	const Holding esi(c, &Cpu::esi, g.addr);
	if (const uint32_t civs = g.playable_civs().get()) civ3::call_at(c, 4, civ3_operator_delete, {civs});
	if (const uint32_t alliances = g.civ_alliances().get()) civ3::call_at(c, 4, civ3_operator_delete, {alliances});
	g.playable_civs() = nullptr;
	g.civ_alliances() = nullptr;
	g.playable_civ_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	g.playable_civs().set(civ3::call_at(c, 4, civ3_operator_new, {n << 2}));
	// The second below the first's argument, which the original pops after.
	g.civ_alliances().set(civ3::call_at(c, 8, civ3_operator_new, {static_cast<uint32_t>(g.playable_civ_count()) << 2}));
	int32_t i = 0;
	while (i < g.playable_civ_count()) {
		g.playable_civs()[static_cast<uint32_t>(i)] = -1;
		g.civ_alliances()[static_cast<uint32_t>(i)] = 0;
		++i;
	}
	return static_cast<uint32_t>(i);
}

CIV3_THISCALL(biq_game_setup_destruct, 0) {
	return civ3::method_at(c, 0, civ3_biq_game_setup_set_playable_civ_count, c.ecx, {0});
}

// reset(): the defaults of a new scenario, as the editor's [guess]: every
// civilization's alliances and arrays gone, the standard timescale from 4000
// BC, the victory points, no folders, alliances or plague but its name, and
// the multiplayer times. Leaves unknown_b0 and search_path. Returns what the
// original leaves: Steam's the bytes of "Unknown" it copied, GOG's the end of
// the copy.
CIV3_THISCALL(biq_game_setup_reset, 0) {
	constexpr uint32_t depth = civ3::release_is_gog ? 0x14 : 0x10;
	const GameSetup g(c, c.ecx);
	const Holding esi(c, &Cpu::esi, g.addr), ebx(c, &Cpu::ebx, 0);
	g.use_default_rules() = 1;
	g.default_victory_conditions() = 1;
	{
		// The registers the setter's delete sees: GOG keeps the object in esi
		// and 1 in edi, Steam the object in ebp and 1 in esi.
		const Holding esi_1(c, &Cpu::esi, civ3::release_is_gog ? g.addr : 1),
			edi(c, &Cpu::edi, civ3::release_is_gog ? 1 : c.edi),
			ebp(c, &Cpu::ebp, civ3::release_is_gog ? c.ebp : g.addr);
		civ3::method_at(c, depth, civ3_biq_game_setup_set_playable_civ_count, g.addr, {0});
	}
	g.rules() = 0;
	g.place_captured_units() = 1;
	g.auto_place_kings() = 1;
	g.auto_place_victory_locations() = 1;
	g.debug_mode() = 0;
	g.use_time_limit() = 0;
	g.base_time_unit() = 0;
	g.start_month() = clamp_at(c, depth, 1, 1, 12);
	g.start_week() = clamp_at(c, depth + 12, 1, 1, 52);
	g.start_year() = clamp_at(c, depth + 24, -4000, -10000, 10000);
	if (!g.start_year()) g.start_year() = 1;
	g.minute_time_limit() = clamp_at(c, depth, 0, 0, 1440);
	g.turn_limit() = clamp_at(c, depth + 12, 540, 1, 1000);
	if constexpr (civ3::release_is_gog) {
		// One call for each value, the pushes accumulating over six.
		const int32_t at[] = {25, 40, 50, 100};
		int32_t got[4];
		for (uint32_t k = 0; k < 4; ++k) got[k] = clamp_at(c, depth + 24 + 12 * k, at[k], 0, 1000);
		g.turns_per_timescale_part()[0] = got[0];
		g.turns_per_timescale_part()[1] = got[0];
		g.turns_per_timescale_part()[2] = got[1];
		g.turns_per_timescale_part()[3] = got[2];
		for (uint32_t k = 4; k < 7; ++k) g.turns_per_timescale_part()[k] = got[3];
		g.time_units_per_turn()[0] = got[2];
		g.time_units_per_turn()[1] = got[1];
		g.time_units_per_turn()[2] = got[0];
		for (uint32_t k = 3; k < 7; ++k)
			g.time_units_per_turn()[k] = clamp_at(c, depth + 12 * (k - 3), timescale_units[k], 0, 1000);
	} else {
		for (uint32_t k = 0; k < 4; ++k)
			g.turns_per_timescale_part()[k] = clamp_at(c, depth + 24 + 12 * k, timescale_turns[k], 0, 1000);
		for (uint32_t k = 4; k < 7; ++k)
			g.turns_per_timescale_part()[k] = clamp_at(c, depth + 12 * (k - 4), timescale_turns[k], 0, 1000);
		for (uint32_t k = 0; k < 3; ++k)
			g.time_units_per_turn()[k] = clamp_at(c, depth + 36 + 12 * k, timescale_units[k], 0, 1000);
		for (uint32_t k = 3; k < 7; ++k)
			g.time_units_per_turn()[k] = clamp_at(c, depth + 12 * (k - 3), timescale_units[k], 0, 1000);
	}
	g.victory_point_limit() = 50000;
	g.city_elimination_count() = 1;
	g.one_city_culture_win_limit() = 20000;
	g.all_cities_culture_win_limit() = 100000;
	g.domination_terrain_percent() = 66;
	g.domination_population_percent() = 66;
	g.wonder_vp() = 10;
	g.defeating_unit_vp() = 10;
	g.advancement_vp() = 5;
	g.city_conquest_vp() = 100;
	g.victory_location_vp() = 25;
	g.capture_special_unit_vp() = 1000;
	g.unknown_1a72() = 0;
	g.gold_for_capture() = 0;
	civ3::call_at(c, depth + 48, civ3_strncpy, {g.search_folders().addr, civ3::globals::ansi_empty, 0x144f});
	g.search_folders().bytes()[0x144f] = 0;
	for (uint32_t k = 0; k < 5; ++k)
		for (uint32_t b = 0; b < 256; ++b) g.alliance_names()[k].bytes()[b] = 0;
	for (uint32_t k = 0; k < 5; ++k)
		for (uint32_t j = 0; j < 5; ++j) g.alliance_wars()[k][j] = 0;
	g.map_visible() = 0;
	g.respawn_flag_units() = 1;
	g.capture_any_flag() = 0;
	g.alliance_victory_type() = 0;
	g.permit_plagues() = 0;
	g.plague_earliest_start() = 0;
	g.plague_variation() = 0;
	g.plague_duration() = 0;
	g.plague_strength() = 0;
	civ3::call_at(c, depth + 60, civ3_strncpy, {g.plague_name().addr, civ3::globals::str_black_death, 0x103});
	g.plague_grace_period() = 1;
	g.plague_max_occurrences() = 1;
	g.unknown_1b90() = -1;
	g.unknown_1b94() = 0;
	// An inlined strcpy: the string and its NUL, and nothing after them.
	civ3::copy_forward(c, g.unknown_name().addr, civ3::globals::str_unknown,
	                   static_cast<uint32_t>(std::strlen(civ3::ptr(c, civ3::globals::str_unknown))) + 1);
	g.retain_culture() = 0;
	g.eruption_period() = 5000;
	g.mp_base_time() = 24;
	g.mp_city_time() = 3;
	g.mp_unit_time() = 1;
	return civ3::release_is_gog ? g.unknown_name().addr + 8 : 8;
}

// reset(): the defaults of the rules, nothing allocated. Leaves unknown_90,
// unknown_94 and unknown_cc. Returns shield_cost_in_gold, the last clamp's.
CIV3_THISCALL(biq_rules_reset, 0) {
	constexpr uint32_t depth = 0x10;
	const Rules r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr);
	r.unread() = 0;
	r.default_difficulty() = 0;
	r.air_intercept_chance() = clamp_at(c, depth, 0, 0, 100);
	r.stealth_intercept_chance() = clamp_at(c, depth + 12, 0, 0, 100);
	r.road_movement_rate() = clamp_at(c, depth + 24, 1, 1, 1000);
	r.advanced_barbarian() = -1;
	r.basic_barbarian() = -1;
	r.barbarian_sea_unit() = -1;
	r.build_army_unit() = -1;
	r.battle_created_unit() = -1;
	r.scout_unit() = -1;
	r.captured_unit() = -1;
	r.start_unit_1() = -1;
	r.start_unit_2() = -1;
	r.flag_unit() = -1;
	r.cities_per_army() = clamp_at(c, depth + 36, 1, 1, 1000);
	r.hurry_turn_penalty() = clamp_at(c, depth + 48, 0, 0, 100);
	r.draft_turn_penalty() = clamp_at(c, depth + 60, 0, 0, 1000);
	r.citizens_per_happy_face() = clamp_at(c, depth, 1, 1, 1000);
	r.riot_chance() = clamp_at(c, depth + 12, 0, 0, 1000);
	r.love_king_min_population() = clamp_at(c, depth + 24, 0, 0, 1000);
	r.border_expansion_multiplier() = clamp_at(c, depth + 36, 1, 1, 1000000);
	{
		// ebx is -1 from the unit types on, which GOG's strncpy saves below.
		const Holding ebx(c, &Cpu::ebx, 0xFFFFFFFFu), edi(c, &Cpu::edi, 0);
		if (const uint32_t names = r.culture_level_names().get())
			civ3::call_at(c, depth, civ3_operator_delete, {names});
		r.culture_level_names() = nullptr;
		r.culture_level_count() = 0;
		// ebp saved below the frame from here.
		constexpr uint32_t inner = depth + 4;
		r.forest_shields() = clamp_at(c, inner, 0, 0, 1000);
		r.starting_treasury() = clamp_at(c, inner + 12, 0, 0, 1000000);
		r.food_per_citizen() = clamp_at(c, inner + 24, 1, 1, 100);
		r.building_defence_bonus() = clamp_at(c, inner + 36, 0, 0, 1000);
		r.citizen_defence_bonus() = clamp_at(c, inner + 48, 0, 0, 1000);
		r.fortress_defence_bonus() = clamp_at(c, inner + 60, 0, 0, 1000);
		r.fortification_defence_bonus() = clamp_at(c, inner, 0, 0, 1000);
		r.river_defence_bonus() = clamp_at(c, inner + 12, 0, 0, 1000);
		for (uint32_t k = 0; k < 3; ++k) {
			const Holding ebp(c, &Cpu::ebp, r.city_level_names()[k].addr + 0x1f),
				edi_k(c, &Cpu::edi, r.city_level_max_size()[k].addr);
			r.city_level_defence_bonus()[k] = clamp_at(c, inner, 0, 0, 1000);
			r.city_level_max_size()[k] = clamp_at(c, inner + 12, 0, 0, 1000);
			civ3::call_at(c, inner + 24, civ3_strncpy, {r.city_level_names()[k].addr, civ3::globals::ansi_empty, 0x1f});
			r.city_level_names()[k].bytes()[0x1f] = 0;
		}
		r.default_money_resource() = -1;
		const Holding edi_1(c, &Cpu::edi, 1);
		r.shield_value_in_gold() = clamp_at(c, inner, 1, 1, 1000);
	}
	const Holding ebx(c, &Cpu::ebx, 0), edi(c, &Cpu::edi, 1);
	r.citizen_value_in_shields() = 1;
	if (const uint32_t parts = r.spaceship_parts().get()) civ3::call_at(c, depth, civ3_operator_delete, {parts});
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = clamp_at(c, depth, 0, 0, Rules::max_spaceship_part_count);
	if (const uint32_t n = static_cast<uint32_t>(r.spaceship_part_count().get()))
		r.spaceship_parts().set(civ3::call_at(c, depth, civ3_operator_new, {n << 2}));
	const int32_t cost = clamp_at(c, depth, 1, 1, 1000);
	r.upgrade_cost() = 1;
	r.border_factor() = 1;
	r.max_research_turns() = 1;
	r.min_research_turns() = 1;
	r.shield_cost_in_gold() = cost;
	r.future_tech_cost() = 0;
	r.golden_age_turns() = 0;
	return static_cast<uint32_t>(cost);
}

// The destructor: both arrays freed, the vtable the class's own. Returns
// what the original leaves: the last delete's result, or 0 without the
// spaceship parts.
CIV3_THISCALL(biq_rules_destruct, 0) {
	const Rules r(c, c.ecx);
	const Holding esi(c, &Cpu::esi, r.addr), edi(c, &Cpu::edi, 0);
	r.vtable() = civ3::globals::rules_vtable;
	if (const uint32_t names = r.culture_level_names().get()) civ3::call_at(c, 8, civ3_operator_delete, {names});
	r.culture_level_names() = nullptr;
	r.culture_level_count() = 0;
	uint32_t result = r.spaceship_parts().get();
	if (result) result = civ3::call_at(c, 8, civ3_operator_delete, {result});
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = 0;
	return result;
}

// The vtable's scalar deleting destructor(flags): the destructor's work, and
// the object deleted if bit 0 is set. Returns the object.
CIV3_THISCALL(biq_rules_scalar_deleting_destructor, 1) {
	const Rules r(c, c.ecx);
	const uint32_t flags = A(0);
	const Holding esi(c, &Cpu::esi, r.addr), edi(c, &Cpu::edi, 0);
	r.vtable() = civ3::globals::rules_vtable;
	if (const uint32_t names = r.culture_level_names().get()) civ3::call_at(c, 8, civ3_operator_delete, {names});
	r.culture_level_names() = nullptr;
	r.culture_level_count() = 0;
	if (const uint32_t parts = r.spaceship_parts().get()) civ3::call_at(c, 8, civ3_operator_delete, {parts});
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = 0;
	if (flags & 1) civ3::call_at(c, 8, civ3_operator_delete, {r.addr});
	return r.addr;
}

// The GAME record's reader (civ3/game/biq/reader.h), given the version as a
// float: the playable civilizations reallocated by the setter from the count
// in the file, the timescale and the folders, then for a version above 11.19
// the rest of Conquests' fields, mostly alone, in the file's order, else one
// dword for map_visible. unknown_1a72 is cleared where the record ends before
// it, eruption_period 5000 where it or unknown_1b90 is missing. What is left
// of the length is kept in the file's argument slot, which the length is read
// into. Returns fseek's result.
//
// The original holds the file in edi, the object in esi and 1 in ebp
// throughout; ebx holds the count's address while it reads it and sets the
// array up, then 0, and 0x104 from the plague's name on.
CIV3_THISCALL(biq_game_setup_read, 2) {
	constexpr uint32_t depth = 0x10;
	const GameSetup g(c, c.ecx);
	const uint32_t f = A(0);
	const Holding edi(c, &Cpu::edi, f), esi(c, &Cpu::esi, g.addr), ebp(c, &Cpu::ebp, 1), ebx(c, &Cpu::ebx, c.ebx);
	civ3::biq::RecordReader in(c, depth, f);
	in.read_length(c.esp + 4);
	if (in.group({{g.use_default_rules().addr, 4}, {g.default_victory_conditions().addr, 4}}) && in.left() >= 4) {
		c.ebx = g.playable_civ_count().addr;
		in.field(g.playable_civ_count().addr, 4);
		civ3::method_at(c, depth, civ3_biq_game_setup_set_playable_civ_count, g.addr,
		                {static_cast<uint32_t>(g.playable_civ_count().get())});
	}
	c.ebx = 0;
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.playable_civs())
		in.field(g.playable_civs().get(), n << 2);
	in.group({{g.rules().addr, 4}, {g.place_captured_units().addr, 4}, {g.auto_place_kings().addr, 4},
	          {g.auto_place_victory_locations().addr, 4}, {g.debug_mode().addr, 4}, {g.use_time_limit().addr, 4},
	          {g.base_time_unit().addr, 4}, {g.start_month().addr, 4}, {g.start_week().addr, 4},
	          {g.start_year().addr, 4}, {g.minute_time_limit().addr, 4}, {g.turn_limit().addr, 4}});
	in.group({{g.turns_per_timescale_part().addr, 0x1c}, {g.time_units_per_turn().addr, 0x1c}});
	in.field(g.search_folders().addr, 0x1450);
	// fld, fcomp with 11.19f and fnstsw ax: Steam's `test ah, 0x41; je` and
	// GOG's `jp` take the newer format for a greater version, and GOG's for a
	// NaN too.
	rc::fpush(c, rc::ldf32(c.mem, c.esp + 8));
	rc::fcom(c, FST(0), static_cast<double>(11.19f));
	rc::fpop(c);
	const uint32_t conditions = c.fpu.sw >> 8 & 0x41;
	const bool newer = civ3::release_is_gog ? conditions == 0 || conditions == 0x41 : conditions == 0;
	if (!newer) {
		if (in.left() >= 4) {
			in.field(c.esp + 8, 4);
			g.map_visible() = rc::rd32(c.mem, c.esp + 8) != 0;
		}
		g.unknown_1a72() = 0;
		g.eruption_period() = 5000;
		return in.finish();
	}
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.civ_alliances())
		in.field(g.civ_alliances().get(), n << 2);
	in.group({{g.victory_point_limit().addr, 4}, {g.city_elimination_count().addr, 4},
	          {g.one_city_culture_win_limit().addr, 4}, {g.all_cities_culture_win_limit().addr, 4},
	          {g.domination_terrain_percent().addr, 4}, {g.domination_population_percent().addr, 4},
	          {g.wonder_vp().addr, 4}, {g.defeating_unit_vp().addr, 4}, {g.advancement_vp().addr, 4},
	          {g.city_conquest_vp().addr, 4}, {g.victory_location_vp().addr, 4},
	          {g.capture_special_unit_vp().addr, 4}, {g.unknown_b0().addr, 4}});
	if (!in.field(g.unknown_1a72().addr, 1)) g.unknown_1a72() = 0;
	in.field(g.alliance_names().addr, 0x500);
	in.field(g.alliance_wars().addr, 0x64);
	in.field(g.alliance_victory_type().addr, 4);
	c.ebx = 0x104;
	in.field(g.plague_name().addr, 0x104);
	in.field(g.permit_plagues().addr, 1);
	in.group({{g.plague_earliest_start().addr, 4}, {g.plague_variation().addr, 4}, {g.plague_duration().addr, 4},
	          {g.plague_strength().addr, 4}, {g.plague_grace_period().addr, 4},
	          {g.plague_max_occurrences().addr, 4}, {g.unknown_1b94().addr, 4}});
	in.field(g.unknown_name().addr, 0x104);
	in.field(g.respawn_flag_units().addr, 4);
	in.field(g.capture_any_flag().addr, 1);
	in.field(g.gold_for_capture().addr, 4);
	in.group({{g.map_visible().addr, 1}, {g.retain_culture().addr, 1}});
	if (!in.group({{g.unknown_1b90().addr, 4}, {g.eruption_period().addr, 4}})) g.eruption_period() = 5000;
	in.group({{g.mp_base_time().addr, 4}, {g.mp_city_time().addr, 4}, {g.mp_unit_time().addr, 4}});
	return in.finish();
}

// The RULE record's reader (civ3/game/biq/reader.h), which keeps what is left
// of the length in `unread`: the spaceship parts and the culture levels'
// names reallocated from their counts in the file (the parts' clamped to 0 to
// 100), the rest in groups in the file's order. Returns fseek's result.
//
// The original holds the file in ebx, the object in edi and `unread`'s
// address in esi; between the names and the culture levels' count it saves
// ebp below its frame, and holds each count's address in it while it reads
// the count and sets the array up.
CIV3_THISCALL(biq_rules_read, 1) {
	const Rules r(c, c.ecx);
	const uint32_t f = A(0);
	const Holding ebx(c, &Cpu::ebx, f), esi(c, &Cpu::esi, r.unread().addr), edi(c, &Cpu::edi, r.addr);
	civ3::biq::RecordReader in(c, 0xc, f, r.unread().addr);
	in.read_length(r.unread().addr);
	in.field(r.city_level_names().addr, 0x60);
	{
		in.set_depth(0x10);
		const Holding ebp(c, &Cpu::ebp, c.ebp);
		if (in.left() >= 4) {
			c.ebp = r.spaceship_part_count().addr;
			in.field(r.spaceship_part_count().addr, 4);
			const int32_t n = r.spaceship_part_count();
			if (const uint32_t old = r.spaceship_parts().get()) civ3::call_at(c, 0x10, civ3_operator_delete, {old});
			r.spaceship_parts() = nullptr;
			constexpr int32_t most = Rules::max_spaceship_part_count;
			r.spaceship_part_count() = n < 0 ? 0 : n > most ? most : n;
			if (const uint32_t m = static_cast<uint32_t>(r.spaceship_part_count().get()))
				r.spaceship_parts().set(civ3::call_at(c, 0x10, civ3_operator_new, {m << 2}));
		}
		if (const uint32_t n = static_cast<uint32_t>(r.spaceship_part_count().get()); n && r.spaceship_parts())
			in.field(r.spaceship_parts().get(), n << 2);
		in.group({{r.advanced_barbarian().addr, 4}, {r.basic_barbarian().addr, 4}, {r.barbarian_sea_unit().addr, 4},
		          {r.cities_per_army().addr, 4}, {r.hurry_turn_penalty().addr, 4}, {r.draft_turn_penalty().addr, 4},
		          {r.shield_cost_in_gold().addr, 4}, {r.fortress_defence_bonus().addr, 4},
		          {r.citizens_per_happy_face().addr, 4}, {r.unknown_90().addr, 4}, {r.unknown_94().addr, 4},
		          {r.forest_shields().addr, 4}, {r.shield_value_in_gold().addr, 4},
		          {r.citizen_value_in_shields().addr, 4}, {r.default_difficulty().addr, 4},
		          {r.battle_created_unit().addr, 4}, {r.build_army_unit().addr, 4},
		          {r.building_defence_bonus().addr, 4}, {r.citizen_defence_bonus().addr, 4},
		          {r.default_money_resource().addr, 4}, {r.air_intercept_chance().addr, 4},
		          {r.stealth_intercept_chance().addr, 4}, {r.starting_treasury().addr, 4}, {r.unknown_cc().addr, 4},
		          {r.food_per_citizen().addr, 4}, {r.river_defence_bonus().addr, 4}, {r.riot_chance().addr, 4},
		          {r.scout_unit().addr, 4}, {r.captured_unit().addr, 4}, {r.road_movement_rate().addr, 4},
		          {r.start_unit_1().addr, 4}, {r.start_unit_2().addr, 4}, {r.love_king_min_population().addr, 4}});
		in.group({{r.city_level_defence_bonus().addr, 12}, {r.city_level_max_size().addr, 12}});
		if (in.field(r.fortification_defence_bonus().addr, 4) && in.left() >= 4) {
			c.ebp = r.culture_level_count().addr;
			in.field(r.culture_level_count().addr, 4);
			const uint32_t n = static_cast<uint32_t>(r.culture_level_count().get());
			if (const uint32_t old = r.culture_level_names().get())
				civ3::call_at(c, 0x10, civ3_operator_delete, {old});
			r.culture_level_names() = nullptr;
			r.culture_level_count() = static_cast<int32_t>(n);
			if (n) r.culture_level_names().set(civ3::call_at(c, 0x10, civ3_operator_new, {n << 6}));
		}
	}
	in.set_depth(0xc);
	if (const uint32_t n = static_cast<uint32_t>(r.culture_level_count().get()); n && r.culture_level_names())
		in.field(r.culture_level_names().get(), n << 6);
	in.group({{r.border_expansion_multiplier().addr, 4}, {r.border_factor().addr, 4}, {r.future_tech_cost().addr, 4},
	          {r.golden_age_turns().addr, 4}, {r.max_research_turns().addr, 4}, {r.min_research_turns().addr, 4},
	          {r.flag_unit().addr, 4}, {r.upgrade_cost().addr, 4}});
	return in.finish();
}
