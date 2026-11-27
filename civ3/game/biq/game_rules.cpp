// The scenario's GAME and RULE objects: their constructors, resets,
// destructors, record readers and writes, and the GAME object's setter of its
// playable civilizations. The reset of the GAME object calls the clamp once
// for equal values and copies "Unknown" a byte at a time.
//
// The resets clamp constants to the fields' ranges, as the editor's setters
// do [guess], so the results are constants; they still make the calls.

#include "civ3/game/biq/native/game_rules.h"
#include "civ3/guest/override.h"
#include "civ3/game/clamp.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/frame.h"
#include "version.h"


namespace {
namespace source_literals {

CIV3_STRING(str_black_death, "Black Death");
CIV3_STRING(str_unknown, "Unknown");

} // namespace source_literals
} // namespace


namespace {

using civ3::biq::GameSetup;
using civ3::biq::Rules;

int32_t clamp(rc::Cpu& c, int32_t v, int32_t lo, int32_t hi) {
	return civ3::direct<civ3::clamp_int>(c, v, lo, hi);
}

// The GAME object's timescale, as reset sets it: the turns of each of its
// seven parts, and the years (base time units) of each turn in them.
constexpr int32_t timescale_turns[7] = {25, 25, 40, 50, 100, 100, 100};
constexpr int32_t timescale_units[7] = {50, 40, 25, 20, 10, 5, 2};

} // namespace

civ3::biq::GameSetup civ3::game::biq_game_setup_construct(rc::Cpu& c, const civ3::biq::GameSetup g) {
	g.playable_civs() = nullptr;
	g.civ_alliances() = nullptr;
	g.fantasy_mode() = 0;
	civ3::direct<civ3::biq::game_setup::reset>(c, g);
	return g;
}
CIV3_ADAPTER(biq_game_setup_construct, civ3::game::biq_game_setup_construct);

// set_playable_civ_count(n): both arrays freed, and n of each allocated, the
// civilizations -1 and the alliances 0. Returns what the original leaves:
// n for a positive n, else 0.
uint32_t civ3::biq::game_setup::set_playable_civ_count(rc::Cpu& c, GameSetup g, uint32_t n) {
	if (const gaddr<int32_t> civs = g.playable_civs().get()) civ3::direct<civ3::crt::operator_delete>(c, civs);
	if (const gaddr<int32_t> alliances = g.civ_alliances().get()) civ3::direct<civ3::crt::operator_delete>(c, alliances);
	g.playable_civs() = nullptr;
	g.civ_alliances() = nullptr;
	g.playable_civ_count() = static_cast<int32_t>(n);
	if (!n) return 0;
	g.playable_civs().set(civ3::direct<civ3::crt::operator_new>(c, n << 2).as<int32_t>());
	g.civ_alliances().set((
		civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(g.playable_civ_count()) << 2)).as<int32_t>());
	int32_t i = 0;
	while (i < g.playable_civ_count()) {
		g.playable_civs()[static_cast<uint32_t>(i)] = -1;
		g.civ_alliances()[static_cast<uint32_t>(i)] = 0;
		++i;
	}
	return static_cast<uint32_t>(i);
}

uint32_t civ3::biq::game_setup::destruct(rc::Cpu& c, GameSetup g) {
	return direct<set_playable_civ_count>(c, g, 0u);
}

// reset(): the defaults of a new scenario, as the editor's [guess]: every
// civilization's alliances and arrays gone, the standard timescale from 4000
// BC, the victory points, no folders, alliances or plague but its name, and
// the multiplayer times. Leaves fantasy_mode and search_path. Returns nothing.
uint32_t civ3::biq::game_setup::reset(rc::Cpu& c, GameSetup g) {
	g.use_default_rules() = 1;
	g.default_victory_conditions() = 1;
	direct<set_playable_civ_count>(c, g, 0u);
	g.rules() = 0;
	g.place_captured_units() = 1;
	g.auto_place_kings() = 1;
	g.auto_place_victory_locations() = 1;
	g.debug_mode() = 0;
	g.use_time_limit() = 0;
	g.base_time_unit() = 0;
	g.start_month() = clamp(c, 1, 1, 12);
	g.start_week() = clamp(c, 1, 1, 52);
	g.start_year() = clamp(c, -4000, -10000, 10000);
	if (!g.start_year()) g.start_year() = 1;
	g.minute_time_limit() = clamp(c, 0, 0, 1440);
	g.turn_limit() = clamp(c, 540, 1, 1000);
	for (uint32_t k = 0; k < 7; ++k) g.turns_per_timescale_part()[k] = clamp(c, timescale_turns[k], 0, 1000);
	for (uint32_t k = 0; k < 7; ++k) g.time_units_per_turn()[k] = clamp(c, timescale_units[k], 0, 1000);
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
	g.search_folders() = "";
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
	g.plague_name().strncpy<0x103>(::source_literals::str_black_death.get());
	g.plague_grace_period() = 1;
	g.plague_max_occurrences() = 1;
	g.unknown_1b90() = -1;
	g.unknown_1b94() = 0;
	// An inlined strcpy: the string and its NUL, and nothing after them.
	Bytes(c, g.scenario_name().ptr()).strcpy(::source_literals::str_unknown.get());
	g.retain_culture() = 0;
	g.eruption_period() = 5000;
	g.mp_base_time() = 24;
	g.mp_city_time() = 3;
	g.mp_unit_time() = 1;
	return 0;
}

// reset(): the defaults of the rules, nothing allocated. Leaves unknown_90,
// unknown_94 and unknown_cc. Returns shield_cost_in_gold, the last clamp's.
uint32_t civ3::game::biq_rules_reset(rc::Cpu& c, const civ3::biq::Rules r) {
	r.unread() = 0;
	r.default_difficulty() = 0;
	r.air_intercept_chance() = clamp(c, 0, 0, 100);
	r.stealth_intercept_chance() = clamp(c, 0, 0, 100);
	r.road_movement_rate() = clamp(c, 1, 1, 1000);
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
	r.cities_per_army() = clamp(c, 1, 1, 1000);
	r.riot_chance() = clamp(c, 0, 0, 100);
	r.draft_turn_penalty() = clamp(c, 0, 0, 1000);
	r.citizens_per_happy_face() = clamp(c, 1, 1, 1000);
	r.hurry_turn_penalty() = clamp(c, 0, 0, 1000);
	r.love_king_min_population() = clamp(c, 0, 0, 1000);
	r.border_expansion_multiplier() = clamp(c, 1, 1, 1000000);
	if (const gaddr<civ3::biq::CultureLevelName> names = r.culture_level_names().get()) civ3::direct<civ3::crt::operator_delete>(c, names);
	r.culture_level_names() = nullptr;
	r.culture_level_count() = 0;
	r.forest_shields() = clamp(c, 0, 0, 1000);
	r.starting_treasury() = clamp(c, 0, 0, 1000000);
	r.food_per_citizen() = clamp(c, 1, 1, 100);
	r.building_defence_bonus() = clamp(c, 0, 0, 1000);
	r.citizen_defence_bonus() = clamp(c, 0, 0, 1000);
	r.fortress_defence_bonus() = clamp(c, 0, 0, 1000);
	r.fortification_defence_bonus() = clamp(c, 0, 0, 1000);
	r.river_defence_bonus() = clamp(c, 0, 0, 1000);
	for (uint32_t k = 0; k < 3; ++k) {
		r.city_level_defence_bonus()[k] = clamp(c, 0, 0, 1000);
		r.city_level_max_size()[k] = clamp(c, 0, 0, 1000);
		r.city_level_names()[k] = "";
	}
	r.default_money_resource() = -1;
	r.shield_value_in_gold() = clamp(c, 1, 1, 1000);
	r.citizen_value_in_shields() = 1;
	if (const gaddr<int32_t> parts = r.spaceship_parts().get()) civ3::direct<civ3::crt::operator_delete>(c, parts);
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = clamp(c, 0, 0, Rules::max_spaceship_part_count);
	if (const uint32_t n = static_cast<uint32_t>(r.spaceship_part_count().get()))
		r.spaceship_parts().set(civ3::direct<civ3::crt::operator_new>(c, n << 2).as<int32_t>());
	const int32_t cost = clamp(c, 1, 1, 1000);
	r.upgrade_cost() = 1;
	r.border_factor() = 1;
	r.max_research_turns() = 1;
	r.min_research_turns() = 1;
	r.shield_cost_in_gold() = cost;
	r.future_tech_cost() = 0;
	r.golden_age_turns() = 0;
	return static_cast<uint32_t>(cost);
}
CIV3_ADAPTER(biq_rules_reset, civ3::game::biq_rules_reset);

// The destructor: both arrays freed, the vtable the class's own. Returns
// what the original leaves: the last delete's result, or 0 without the
// spaceship parts.
uint32_t civ3::game::biq_rules_destruct(rc::Cpu& c, const civ3::biq::Rules r) {
	r.vtable() = CIV3_VTABLE(rules_vtable);
	if (const gaddr<civ3::biq::CultureLevelName> names = r.culture_level_names().get()) civ3::direct<civ3::crt::operator_delete>(c, names);
	r.culture_level_names() = nullptr;
	r.culture_level_count() = 0;
	uint32_t result = 0;
	if (const gaddr<int32_t> parts = r.spaceship_parts().get()) {
		civ3::direct<civ3::crt::operator_delete>(c, parts);
		result = 0u;
	}
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = 0;
	return result;
}
CIV3_ADAPTER(biq_rules_destruct, civ3::game::biq_rules_destruct);

// The vtable's scalar deleting destructor(flags): the destructor's work, and
// the object deleted if bit 0 is set. Returns the object.
civ3::biq::Rules civ3::game::biq_rules_scalar_deleting_destructor(rc::Cpu& c, const civ3::biq::Rules r, const uint32_t flags) {
	r.vtable() = CIV3_VTABLE(rules_vtable);
	if (const gaddr<civ3::biq::CultureLevelName> names = r.culture_level_names().get()) civ3::direct<civ3::crt::operator_delete>(c, names);
	r.culture_level_names() = nullptr;
	r.culture_level_count() = 0;
	if (const gaddr<int32_t> parts = r.spaceship_parts().get()) civ3::direct<civ3::crt::operator_delete>(c, parts);
	r.spaceship_parts() = nullptr;
	r.spaceship_part_count() = 0;
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, r.ptr());
	return r;
}
CIV3_ADAPTER(biq_rules_scalar_deleting_destructor, civ3::game::biq_rules_scalar_deleting_destructor);

// The GAME record's reader (civ3/include/civ3/game/biq/reader.h), given the
// version as a float: the playable civilizations reallocated by the setter
// from the count in the file, the timescale and the folders, then for a
// version above 11.19 the rest of Conquests' fields, mostly alone, in the
// file's order, else one dword for map_visible. unknown_1a72 is cleared where
// the record ends before it, eruption_period 5000 where it or unknown_1b90 is
// missing. What is left of the length is kept in the file's argument slot,
// which the length is read into. Returns fseek's result.
int32_t civ3::biq::game_setup::read(rc::Cpu& c, GameSetup g, gaddr<CrtFile> file, uint32_t version_bits) {
	uint32_t version_bits_slot_storage = version_bits;

	RecordReader in(c, file);
	in.read_length();
	if (in.group({{g.use_default_rules().ptr(), 4}, {g.default_victory_conditions().ptr(), 4}}) && in.left() >= 4) {
		in.field(g.playable_civ_count().ptr(), 4);
		direct<set_playable_civ_count>(c, g, static_cast<uint32_t>(g.playable_civ_count().get()));
	}
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.playable_civs())
		in.field(g.playable_civs().get(), n << 2);
	in.group({{g.rules().ptr(), 4}, {g.place_captured_units().ptr(), 4}, {g.auto_place_kings().ptr(), 4},
	          {g.auto_place_victory_locations().ptr(), 4}, {g.debug_mode().ptr(), 4}, {g.use_time_limit().ptr(), 4},
	          {g.base_time_unit().ptr(), 4}, {g.start_month().ptr(), 4}, {g.start_week().ptr(), 4},
	          {g.start_year().ptr(), 4}, {g.minute_time_limit().ptr(), 4}, {g.turn_limit().ptr(), 4}});
	in.group({{g.turns_per_timescale_part().ptr(), 0x1c}, {g.time_units_per_turn().ptr(), 0x1c}});
	in.field(g.search_folders().ptr(), 0x1450);
	// The newer format for a greater version, and for a NaN too.
	if (Version(std::bit_cast<float>(version_bits)).at_most(11.19f)) {
		if (in.left() >= 4) {
			const Local<uint32_t> visible = civ3::local_view<uint32_t>(version_bits_slot_storage);
			in.field(visible.ptr(), 4);
			g.map_visible() = visible.get() != 0;
		}
		g.unknown_1a72() = 0;
		g.eruption_period() = 5000;
		return in.finish();
	}
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.civ_alliances())
		in.field(g.civ_alliances().get(), n << 2);
	in.group({{g.victory_point_limit().ptr(), 4}, {g.city_elimination_count().ptr(), 4},
	          {g.one_city_culture_win_limit().ptr(), 4}, {g.all_cities_culture_win_limit().ptr(), 4},
	          {g.domination_terrain_percent().ptr(), 4}, {g.domination_population_percent().ptr(), 4},
	          {g.wonder_vp().ptr(), 4}, {g.defeating_unit_vp().ptr(), 4}, {g.advancement_vp().ptr(), 4},
	          {g.city_conquest_vp().ptr(), 4}, {g.victory_location_vp().ptr(), 4},
	          {g.capture_special_unit_vp().ptr(), 4}, {g.fantasy_mode().ptr(), 4}});
	if (!in.field(g.unknown_1a72().ptr(), 1)) g.unknown_1a72() = 0;
	in.field(g.alliance_names().ptr(), 0x500);
	in.field(g.alliance_wars().ptr(), 0x64);
	in.field(g.alliance_victory_type().ptr(), 4);
	in.field(g.plague_name().ptr(), 0x104);
	in.field(g.permit_plagues().ptr(), 1);
	in.group({{g.plague_earliest_start().ptr(), 4}, {g.plague_variation().ptr(), 4}, {g.plague_duration().ptr(), 4},
	          {g.plague_strength().ptr(), 4}, {g.plague_grace_period().ptr(), 4},
	          {g.plague_max_occurrences().ptr(), 4}, {g.unknown_1b94().ptr(), 4}});
	in.field(g.scenario_name().ptr(), 0x104);
	in.field(g.respawn_flag_units().ptr(), 4);
	in.field(g.capture_any_flag().ptr(), 1);
	in.field(g.gold_for_capture().ptr(), 4);
	in.group({{g.map_visible().ptr(), 1}, {g.retain_culture().ptr(), 1}});
	if (!in.group({{g.unknown_1b90().ptr(), 4}, {g.eruption_period().ptr(), 4}})) g.eruption_period() = 5000;
	in.group({{g.mp_base_time().ptr(), 4}, {g.mp_city_time().ptr(), 4}, {g.mp_unit_time().ptr(), 4}});
	return in.finish();
}

// The RULE record's reader (civ3/include/civ3/game/biq/reader.h), which keeps
// what is left of the length in `unread`: the spaceship parts and the culture
// levels' names reallocated from their counts in the file (the parts' clamped
// to 0 to 100), the rest in groups in the file's order. Returns fseek's
// result.
int32_t civ3::biq::rules::read(rc::Cpu& c, Rules r, gaddr<CrtFile> f) {
	civ3::biq::RecordReader in(c, f, r.unread().ptr());
	in.read_length(r.unread().ptr());
	in.field(r.city_level_names().ptr(), 0x60);
	if (in.left() >= 4) {
		in.field(r.spaceship_part_count().ptr(), 4);
		const int32_t n = r.spaceship_part_count();
		if (const gaddr<int32_t> old = r.spaceship_parts().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
		r.spaceship_parts() = nullptr;
		constexpr int32_t most = Rules::max_spaceship_part_count;
		r.spaceship_part_count() = n < 0 ? 0 : n > most ? most : n;
		if (const uint32_t m = static_cast<uint32_t>(r.spaceship_part_count().get()))
			r.spaceship_parts().set(civ3::direct<civ3::crt::operator_new>(c, m << 2).as<int32_t>());
	}
	if (const uint32_t n = static_cast<uint32_t>(r.spaceship_part_count().get()); n && r.spaceship_parts())
		in.field(r.spaceship_parts().get(), n << 2);
	in.group({{r.advanced_barbarian().ptr(), 4}, {r.basic_barbarian().ptr(), 4}, {r.barbarian_sea_unit().ptr(), 4},
	          {r.cities_per_army().ptr(), 4}, {r.riot_chance().ptr(), 4}, {r.draft_turn_penalty().ptr(), 4},
	          {r.shield_cost_in_gold().ptr(), 4}, {r.fortress_defence_bonus().ptr(), 4},
	          {r.citizens_per_happy_face().ptr(), 4}, {r.unknown_90().ptr(), 4}, {r.unknown_94().ptr(), 4},
	          {r.forest_shields().ptr(), 4}, {r.shield_value_in_gold().ptr(), 4},
	          {r.citizen_value_in_shields().ptr(), 4}, {r.default_difficulty().ptr(), 4},
	          {r.battle_created_unit().ptr(), 4}, {r.build_army_unit().ptr(), 4},
	          {r.building_defence_bonus().ptr(), 4}, {r.citizen_defence_bonus().ptr(), 4},
	          {r.default_money_resource().ptr(), 4}, {r.air_intercept_chance().ptr(), 4},
	          {r.stealth_intercept_chance().ptr(), 4}, {r.starting_treasury().ptr(), 4}, {r.unknown_cc().ptr(), 4},
	          {r.food_per_citizen().ptr(), 4}, {r.river_defence_bonus().ptr(), 4}, {r.hurry_turn_penalty().ptr(), 4},
	          {r.scout_unit().ptr(), 4}, {r.captured_unit().ptr(), 4}, {r.road_movement_rate().ptr(), 4},
	          {r.start_unit_1().ptr(), 4}, {r.start_unit_2().ptr(), 4}, {r.love_king_min_population().ptr(), 4}});
	in.group({{r.city_level_defence_bonus().ptr(), 12}, {r.city_level_max_size().ptr(), 12}});
	if (in.field(r.fortification_defence_bonus().ptr(), 4) && in.left() >= 4) {
		in.field(r.culture_level_count().ptr(), 4);
		const uint32_t n = static_cast<uint32_t>(r.culture_level_count().get());
		if (const gaddr<civ3::biq::CultureLevelName> old = r.culture_level_names().get())
			civ3::direct<civ3::crt::operator_delete>(c, old);
		r.culture_level_names() = nullptr;
		r.culture_level_count() = static_cast<int32_t>(n);
		if (n) r.culture_level_names().set(civ3::direct<civ3::crt::operator_new>(c, n << 6).as<civ3::biq::CultureLevelName>());
	}
	if (const uint32_t n = static_cast<uint32_t>(r.culture_level_count().get()); n && r.culture_level_names())
		in.field(r.culture_level_names().get(), n << 6);
	in.group({{r.border_expansion_multiplier().ptr(), 4}, {r.border_factor().ptr(), 4}, {r.future_tech_cost().ptr(), 4},
	          {r.golden_age_turns().ptr(), 4}, {r.max_research_turns().ptr(), 4}, {r.min_research_turns().ptr(), 4},
	          {r.flag_unit().ptr(), 4}, {r.upgrade_cost().ptr(), 4}});
	return in.finish();
}

// write(file): the RULE record (civ3/include/civ3/game/biq/writer.h), its
// fields in the reader's order, each array as one after its count where the
// record has both a count and the array. The counts are written as they are:
// the reader clamps the parts' to 0 to 100 and allocates for the names'.
// Returns fseek's result.
int32_t civ3::biq::rules::write(rc::Cpu& c, Rules r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.city_level_names(), r.spaceship_part_count());
	if (const uint32_t n = static_cast<uint32_t>(r.spaceship_part_count().get()); n && r.spaceship_parts())
		w.field(r.spaceship_parts().get(), n << 2);
	w.fields(r.advanced_barbarian(), r.basic_barbarian(), r.barbarian_sea_unit(), r.cities_per_army(),
	         r.riot_chance(), r.draft_turn_penalty(), r.shield_cost_in_gold(), r.fortress_defence_bonus(),
	         r.citizens_per_happy_face(), r.unknown_90(), r.unknown_94(), r.forest_shields(),
	         r.shield_value_in_gold(), r.citizen_value_in_shields(), r.default_difficulty(),
	         r.battle_created_unit(), r.build_army_unit(), r.building_defence_bonus(), r.citizen_defence_bonus(),
	         r.default_money_resource(), r.air_intercept_chance(), r.stealth_intercept_chance(),
	         r.starting_treasury(), r.unknown_cc(), r.food_per_citizen(), r.river_defence_bonus(), r.hurry_turn_penalty(),
	         r.scout_unit(), r.captured_unit(), r.road_movement_rate(), r.start_unit_1(), r.start_unit_2(),
	         r.love_king_min_population(), r.city_level_defence_bonus(), r.city_level_max_size(),
	         r.fortification_defence_bonus(), r.culture_level_count());
	if (const uint32_t n = static_cast<uint32_t>(r.culture_level_count().get()); n && r.culture_level_names())
		w.field(r.culture_level_names().get().as<int32_t>(), n << 6);
	w.fields(r.border_expansion_multiplier(), r.border_factor(), r.future_tech_cost(), r.golden_age_turns(),
	         r.max_research_turns(), r.min_research_turns(), r.flag_unit(), r.upgrade_cost());
	return w.finish();
}

namespace civ3::biq::rules {
int32_t culture_level(rc::Cpu&, Rules r, int32_t points) {
	const int32_t count = r.culture_level_count();
	for (int32_t i = 0; i < count; ++i)
		if (points <= static_cast<int32_t>((1u << (i & 31)) * static_cast<uint32_t>(r.border_expansion_multiplier()))) return i;
	return count == 0 ? 0 : count - 1;
}
} // namespace civ3::biq::rules

CIV3_ADAPTER(biq_rules_write, civ3::biq::rules::write);
CIV3_ADAPTER(rules_culture_level, civ3::biq::rules::culture_level);

// write(file): the GAME record (civ3/include/civ3/game/biq/writer.h), always
// of the newer format: the reader's fields in its order, those it reads out
// of order where it reads them, and map_visible as its byte rather than the
// older format's dword. Each array goes as one after the count where the
// object has both a count that is not 0 and the array, whatever the count.
// The strings and the alliances' names go whole, past their NULs, as the
// object holds them. Returns fseek's
// result.
int32_t civ3::biq::game_setup::write(rc::Cpu& c, GameSetup g, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(g.use_default_rules(), g.default_victory_conditions(), g.playable_civ_count());
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.playable_civs())
		w.field(g.playable_civs().get(), n << 2);
	w.fields(g.rules(), g.place_captured_units(), g.auto_place_kings(), g.auto_place_victory_locations(),
	         g.debug_mode(), g.use_time_limit(), g.base_time_unit(), g.start_month(), g.start_week(),
	         g.start_year(), g.minute_time_limit(), g.turn_limit(), g.turns_per_timescale_part(),
	         g.time_units_per_turn(), g.search_folders());
	if (const uint32_t n = static_cast<uint32_t>(g.playable_civ_count().get()); n && g.civ_alliances())
		w.field(g.civ_alliances().get(), n << 2);
	w.fields(g.victory_point_limit(), g.city_elimination_count(), g.one_city_culture_win_limit(),
	         g.all_cities_culture_win_limit(), g.domination_terrain_percent(), g.domination_population_percent(),
	         g.wonder_vp(), g.defeating_unit_vp(), g.advancement_vp(), g.city_conquest_vp(), g.victory_location_vp(),
	         g.capture_special_unit_vp(), g.fantasy_mode(), g.unknown_1a72(), g.alliance_names(), g.alliance_wars(),
	         g.alliance_victory_type(), g.plague_name(), g.permit_plagues(), g.plague_earliest_start(),
	         g.plague_variation(), g.plague_duration(), g.plague_strength(), g.plague_grace_period(),
	         g.plague_max_occurrences(), g.unknown_1b94(), g.scenario_name(), g.respawn_flag_units(),
	         g.capture_any_flag(), g.gold_for_capture(), g.map_visible(), g.retain_culture(), g.unknown_1b90(),
	         g.eruption_period(), g.mp_base_time(), g.mp_city_time(), g.mp_unit_time());
	return w.finish();
}

CIV3_ADAPTER(biq_game_setup_write, civ3::biq::game_setup::write);

namespace civ3::biq::game_setup {

// The original looks for the civilization twice, the second time for its
// index: the first's test of the count is the only one.
int32_t civ_alliance(rc::Cpu&, GameSetup g, int32_t civ) {
	const int32_t n = g.playable_civ_count();
	if (!n) return 0;
	for (int32_t i = 0; i < n; ++i)
		if (g.playable_civs()[static_cast<uint32_t>(i)] == civ) return g.civ_alliances()[static_cast<uint32_t>(i)];
	return 0;
}

bool has_alliances(rc::Cpu&, GameSetup g) {
	const int32_t n = g.playable_civ_count();
	for (int32_t i = 0; i < n; ++i)
		if (g.civ_alliances()[static_cast<uint32_t>(i)] != 0) return true;
	return false;
}

bool is_playable(rc::Cpu&, GameSetup g, int32_t civ) {
	const int32_t n = g.playable_civ_count();
	if (!n) return true;
	for (int32_t i = 0; i < n; ++i)
		if (g.playable_civs()[static_cast<uint32_t>(i)] == civ) return true;
	return false;
}

} // namespace civ3::biq::game_setup

CIV3_ADAPTER(game_setup_is_playable, civ3::biq::game_setup::is_playable);
CIV3_ADAPTER(biq_game_setup_civ_alliance, civ3::biq::game_setup::civ_alliance);
CIV3_ADAPTER(game_setup_has_alliances, civ3::biq::game_setup::has_alliances);

CIV3_ADAPTER(biq_game_setup_set_playable_civ_count, civ3::biq::game_setup::set_playable_civ_count);
CIV3_ADAPTER(biq_game_setup_destruct, civ3::biq::game_setup::destruct);
CIV3_ADAPTER(biq_game_setup_reset, civ3::biq::game_setup::reset);
CIV3_ADAPTER(biq_game_setup_read, civ3::biq::game_setup::read);

CIV3_ADAPTER(biq_rules_read, civ3::biq::rules::read);
