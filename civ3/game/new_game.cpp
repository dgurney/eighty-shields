// A new game's setup and the game's reset (docs/re/players.md, "A new game's
// start"): the players' civilizations, the map generated or the scenario's,
// the start, and the setup's preferences saved; and the reset of the game's
// lists and counts at a game's end and a new one's start. The code is the same
// in both releases but for the compilers' arrangement of it and the frame's
// places.
//
// The setup draws the random civilizations on the C runtime's rand, whose
// state is the game's (docs/re/rand.md), in the original's order.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/new_game.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(deferred_delete);
CIV3_RECOMPILED(id_list_clear);
CIV3_HAND_WRITTEN(main_screen_select_unit);
CIV3_RECOMPILED(main_screen_reset_units);
CIV3_RECOMPILED(palace_reset);
CIV3_RECOMPILED(palace_view_reset);
CIV3_RECOMPILED(history_clear);
CIV3_RECOMPILED(game_reset_wonder_arrays);
CIV3_RECOMPILED(game_reset_tech_array);
CIV3_RECOMPILED(game_reset_building_arrays);
CIV3_RECOMPILED(clamp_int);
CIV3_RECOMPILED(game_setup_is_playable);
CIV3_RECOMPILED(game_has_setup_kind);
CIV3_RECOMPILED(initialize_map_music);
CIV3_RECOMPILED(map_prepare_generation);
CIV3_RECOMPILED(message_log_begin_progress);
CIV3_RECOMPILED(player_setup_screen_construct);
CIV3_RECOMPILED(player_setup_screen_destruct);
CIV3_RECOMPILED(player_setup_screen_run);
CIV3_RECOMPILED(prefs_read_fdt);
CIV3_RECOMPILED(scenario_set_up_leaders);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(rand);

namespace {

using civ3::CustomLeader;
using civ3::CustomLeaderLayout;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::NewGame;
using civ3::Scenario;
using civ3::WorldCharacteristics;
using civ3::by_value;
using civ3::gaddr;
using rc::Cpu;
namespace globals = civ3::globals;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

// The palaces, one of 0xb0 bytes per player, from `palaces` to
// `palaces_end`.
constexpr uint32_t palace_size = 0xb0;
// The game's bytes from 0x70 to 0xba, which the reset clears [what: not
// known], and its dword at 0x13c.
constexpr uint32_t game_unknown_70 = 0x70, game_unknown_70_size = 0x4b, game_unknown_13c = 0x13c;

// A list of objects emptied as the reset inlines it: its free list and last
// cleared, then where it has slots each one freed and its object, if any,
// handed to the deferred deletion.
void empty(Cpu& c, IdList list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const uint32_t item = list.slots()[u32(i)].item()) civ3::call_method(c, civ3_deferred_delete, item);
		list.slots()[u32(i)].item() = 0;
	}
}

// The setup's frame: the places of the locals whose addresses it passes
// on, below the entry esp, and the depth of its calls below them: the
// players' civilizations by player (from player 1), the civilizations of a
// scenario's start locations (from player 0, -2 for any), the custom
// leader, the screen of the players' choices, an object of 0x6c860 bytes,
// and the screen player's civilization, which the screen gives.
constexpr uint32_t setup_depth = civ3::off(0x6cc20, 0x6cc1c);
constexpr uint32_t civs_at = 0x6cbf8, scenario_civs_at = 0x6cb78, leader_at = 0x6caf8, screen_at = 0x6ca40;
constexpr uint32_t screen_civ_at = civ3::off(0x6cc10, 0x6cc0c);
// The setup's modes: the players' choices taken as they are (a quick
// start), and a scenario's (whose map, where it has one, is the
// scenario's); the others ask them on the screen.
constexpr int32_t mode_new = 0, mode_automatic = 2, mode_scenario = 3;
// What the screen gives where the players' choices were made (else -1,
// cancelled).
constexpr int32_t screen_done = 1;
// A world size's limits: the map's width and height, even, from 16 to 362,
// its distance between civilizations from 1, and its civilizations from 1
// to 31.
constexpr uint32_t size_min = 0x10, size_max = 0x16a, players_max = 0x1f;
// Game::flags: the AI's random civilizations are left to the start, which
// gives them by the culture groups of their neighbours [likely: the
// "culturally linked start locations" rule].
constexpr uint32_t culturally_linked = 1u << 6;
// A player's civilization that the start locations give: any.
constexpr int32_t any_civilization = -2;
// The slot of the map's object at 0x234 (globals::map_grid_object) that turns
// its grid on [likely].
constexpr uint32_t grid_on_slot = 0x110;
// The progress dialog's steps of a new game: the start's and the map's.
constexpr int32_t steps_generated = 5, steps_scenario = 0xe;

int32_t rand_(Cpu& c, uint32_t depth) { return static_cast<int32_t>(civ3::call_at(c, depth, civ3_rand)); }
bool seafaring_civ(Cpu& c, uint32_t depth, int32_t civ) {
	const uint32_t record = civ3::the_scenario(c).civilizations().get() + u32(civ) * civ3::elem_size<civ3::biq::Civilization>;
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, record, civ3::biq::Civilization::has_trait,
	                                             {civ3::biq::Civilization::seafaring})) != 0;
}
bool playable(Cpu& c, uint32_t depth, int32_t civ) {
	return civ3::method_at(c, depth, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)}) != 0;
}
// A draw where the civilizations start: rand() of the count but the
// barbarians' (its low word), 0 for a word of 0; its low word.
int32_t draw_start(Cpu& c, uint32_t depth, int32_t civ_count) {
	const uint32_t of = u32(civ_count - 1) & 0xffff;
	return of == 0 ? 0 : (rand_(c, depth) % static_cast<int32_t>(of)) & 0xffff;
}
// The civilization `at` places after `start`, of all but the barbarians
// (RACE 0); the original's idiv.
int32_t civ_after(Cpu& c, int32_t start, int32_t at, int32_t civ_count) {
	const int32_t of = civ_count - 1;
	if (of == 0 || (of == -1 && plus(start, at) == INT32_MIN)) civ3::divide_error(c, "game_set_up");
	return plus(start, at) % of + 1;
}

} // namespace

namespace civ3::game {

// The screen player's civilization drawn where it is the random one (the
// count of civilizations): one playable that no player has, from a place
// drawn on rand; -1 where none is.
static int32_t draw_screen_civ(Cpu& c, uint32_t depth, uint32_t civs) {
	const Scenario s = the_scenario(c);
	const int32_t start = draw_start(c, depth, s.civilization_count());
	bool free = false;
	int32_t civ = 0;
	for (int32_t j = 1; j < s.civilization_count(); ++j) {
		civ = civ_after(c, start, j, s.civilization_count());
		if (playable(c, depth, civ)) {
			free = true;
			for (int32_t k = 0; k < the_map(c).civ_count(); ++k) {
				free = static_cast<int32_t>(rc::rd32(c.mem, civs + u32(k) * 4)) != civ;
				if (!free) break;
			}
		}
		if (free) break;
	}
	return free ? civ : -1;
}

int32_t set_up(Cpu& c, int32_t mode) {
	constexpr uint32_t depth = setup_depth;
	const Map map = the_map(c);
	const Scenario s = the_scenario(c);
	const NewGame ng = the_new_game(c);
	const Game g = the_game(c);
	const uint32_t civs = c.esp - civs_at, leader = c.esp - leader_at;
	const auto civ_at = [&](int32_t k) { return Field<int32_t>(c.mem, civs + u32(k) * 4); };
	const bool generated = !(mode == mode_scenario && Field<uint32_t>(c.mem, globals::scenario_unknown_84c) != 0);
	for (uint32_t k = 0; k < 32; ++k) rc::wr32(c.mem, civs + 4 * k, 0xffffffff);
	for (uint32_t k = 0; k < sizeof(CustomLeaderLayout); k += 4)
		rc::wr32(c.mem, leader + k, rc::rd32(c.mem, ng.addr + offsetof(NewGame::Layout, leader_name) + k));
	call_at(c, depth, civ3_prefs_read_fdt);
	if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && Field<uint8_t>(c.mem, globals::achievements_on))
		ng.difficulty() = 0;
	if (generated) {
		const auto world_size = [&] { return s.world_sizes()[u32(map.world().world_size())]; };
		const auto clamp = [&](int32_t v, uint32_t lo, uint32_t hi) {
			return static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(v), lo, hi}));
		};
		map.width() = static_cast<int32_t>(u32(clamp(world_size().width(), size_min, size_max)) & ~1u);
		map.height() = static_cast<int32_t>(u32(clamp(world_size().height(), size_min, size_max)) & ~1u);
		map.civ_distance() = clamp(world_size().civ_distance(), 1, size_max);
		const int32_t players = s.leader_count() > 0 && s.first_human_player() > -1 ? s.leader_count().get()
		                                                                             : world_size().civ_count().get();
		map.civ_count() = clamp(players, 1, players_max);
	}
	method_at(c, depth, civ3_scenario_set_up_leaders, s.addr);
	int32_t screen_civ = 0, count = 1;
	if (mode == mode_automatic) {
		g.flags() = ng.rules();
		g.difficulty() = ng.difficulty();
		const int32_t limit = ng.turn_limit();
		g.turn_limit() = limit < 1 ? 1 : limit > 1000 ? 1000 : limit;
		g.victory_point_limit() = ng.victory_point_limit();
		for (uint32_t k = 0; k < 12; ++k)
			rc::wr32(c.mem, g.addr + offsetof(Game::Layout, unknown_340) + 4 * k,
			         rc::rd32(c.mem, ng.addr + offsetof(NewGame::Layout, cities_to_eliminate) + 4 * k));
		g.unknown_4e8() = ng.aggression();
		screen_civ = ng.factions()[0];
		if (screen_civ <= 0 || screen_civ > s.civilization_count()) screen_civ = 1;
		// Each other player's faction, or where it is none of the
		// civilizations the random one (the count), but none past the
		// seventh player where the game is not of the setup's kind 2.
		for (int32_t i = 1; i < map.civ_count(); ++i) {
			int32_t f = ng.factions()[u32(i)];
			if (f < 0 || f > s.civilization_count()) {
				const bool kind = static_cast<uint8_t>(method_at(c, depth, civ3_game_has_setup_kind, g.addr, {2})) != 0;
				f = !kind && i >= 7 ? 0 : s.civilization_count().get();
			}
			civ_at(i - 1) = f;
			if (f != 0 && f != -1) ++count;
		}
		if (count >= map.civ_count()) count = map.civ_count();
		// A civilization that two players have, or one the screen player
		// has, becomes the random one for the others.
		for (int32_t i = 1; i < count; ++i) {
			const int32_t v = civ_at(i - 1);
			if (v <= 0 || v >= s.civilization_count()) continue;
			if (screen_civ == v) {
				civ_at(i - 1) = s.civilization_count().get();
				continue;
			}
			for (int32_t k = 1; k < count; ++k)
				if (k != i && civ_at(k - 1) == civ_at(i - 1)) civ_at(k - 1) = s.civilization_count().get();
		}
		if (screen_civ == s.civilization_count()) screen_civ = draw_screen_civ(c, depth, civs);
	} else {
		const uint32_t screen = c.esp - screen_at;
		method_at(c, depth, civ3_player_setup_screen_construct, screen);
		const bool cancelled =
			static_cast<int32_t>(method_at(c, depth, civ3_player_setup_screen_run, screen,
			                               {c.esp - screen_civ_at, civs, leader, mode == mode_new ? 1u : 0u})) != screen_done;
		screen_civ = static_cast<int32_t>(rc::rd32(c.mem, c.esp - screen_civ_at));
		for (int32_t k = 0; k < map.civ_count(); ++k)
			if (civ_at(k) != 0 && civ_at(k) != -1) ++count;
		if (screen_civ == s.civilization_count()) screen_civ = draw_screen_civ(c, depth, civs);
		method_at(c, depth, civ3_player_setup_screen_destruct, screen);
		if (cancelled) return 1;
	}
	map.civ_count() = count < 1 ? 1 : count > 31 ? 31 : count;
	s.game_setup().unknown_1a72() = mode == mode_scenario ? 1 : 0;
	for (uint32_t k = 0; k < sizeof(CustomLeaderLayout); k += 4)
		rc::wr32(c.mem, ng.addr + offsetof(NewGame::Layout, leader_name) + k, rc::rd32(c.mem, leader + k));
	// The seafaring civilizations, whose players start by the sea; the AI's
	// random ones drawn on rand, but where the start draws them: one not
	// playable, or one no player has.
	int32_t seafaring = seafaring_civ(c, depth, screen_civ) ? 1 : 0;
	for (int32_t k = 0; k < count; ++k) {
		if (!(g.flags() & culturally_linked) && civ_at(k) == s.civilization_count()) {
			const int32_t start = draw_start(c, depth, s.civilization_count());
			for (int32_t j = 0; j < s.civilization_count(); ++j) {
				const int32_t civ = civ_after(c, start, j, s.civilization_count());
				bool take = !playable(c, depth, civ);
				if (!take) {
					take = true;
					for (int32_t q = 0; q < count && take; ++q)
						if (civ_at(q) == civ || screen_civ == civ) take = false;
				}
				if (take) {
					civ_at(k) = civ;
					break;
				}
			}
		}
		const int32_t v = civ_at(k);
		if (v != 0 && v >= 0 && v < s.civilization_count() && seafaring_civ(c, depth, v)) ++seafaring;
	}
	// The same civilizations as the last game's keep its count.
	if (mode == mode_new) {
		bool same = screen_civ == ng.final_civs()[0];
		for (int32_t k = 0; same && k < count; ++k)
			same = civ_at(k) == static_cast<int32_t>(rc::rd32(c.mem, ng.addr + offsetof(NewGame::Layout, final_civs) + 4 + u32(k) * 4));
		if (same) seafaring = ng.seafaring();
	}
	ng.seafaring() = seafaring;
	if (generated) {
		method_at(c, depth, civ3_map_prepare_generation, map.addr);
		direct_at<map::generate_world>(c, depth, map, ng.seed().get(), seafaring);
		const WorldCharacteristics w = map.world();
		ng.seed() = map.seed();
		ng.final_aridity() = w.final_aridity();
		ng.final_barbarian_activity() = w.barbarian_activity();
		ng.final_landmass() = w.final_landmass();
		ng.final_ocean_coverage() = w.final_ocean_coverage();
		ng.final_temperature() = w.final_temperature();
		ng.final_age() = w.final_age();
		ng.final_world_size() = w.world_size();
	} else {
		// The scenario's start locations, of player 0 on, any for the
		// random civilization.
		const uint32_t scenario_civs = c.esp - scenario_civs_at;
		for (uint32_t k = 0; k < 32; ++k) rc::wr32(c.mem, scenario_civs + 4 * k, 0xffffffff);
		rc::wr32(c.mem, scenario_civs, u32(screen_civ));
		for (int32_t k = 1; k < count; ++k) {
			const int32_t v = civ_at(k - 1);
			rc::wr32(c.mem, scenario_civs + u32(k) * 4, u32(v == s.civilization_count() ? any_civilization : v));
		}
		direct_at<map::set_up_scenario>(c, depth, map, count, gaddr<int32_t>(scenario_civs));
		screen_civ = static_cast<int32_t>(rc::rd32(c.mem, scenario_civs));
		for (int32_t k = 1; k < count; ++k) {
			const int32_t v = static_cast<int32_t>(rc::rd32(c.mem, scenario_civs + u32(k) * 4));
			civ_at(k - 1) = v == any_civilization ? s.civilization_count().get() : v;
		}
		ng.seed() = 0;
	}
	if (direct_at<prefs::read_int>(c, depth, gaddr<const char>(globals::str_grid_on), 0, 0) != 0 &&
	    Field<int32_t>(c.mem, globals::map_grid_shown) == 0)
		virtual_at(c, depth, globals::map_grid_object, grid_on_slot);
	const uint32_t steps = u32(count + (Field<uint32_t>(c.mem, globals::scenario_unknown_84c) != 0 ? steps_scenario : steps_generated));
	method_at(c, depth, civ3_message_log_begin_progress, globals::message_log, {steps, 1, 0});
	direct_at<start_players>(c, depth, count, gaddr<int32_t>(civs), screen_civ, by_value<CustomLeader>{CustomLeader(c, leader)},
	                         false);
	const int32_t screen_player = Field<int32_t>(c.mem, globals::screen_player);
	call_at(c, depth, civ3_initialize_map_music, {u32(screen_player), u32(player(c, u32(screen_player)).era()), 1});
	ng.final_civs()[0] = screen_civ;
	// Up to 32 players' as the original copies them, the last over
	// `seafaring`.
	for (int32_t k = 0; k < count; ++k)
		rc::wr32(c.mem, ng.addr + offsetof(NewGame::Layout, final_civs) + 4 + u32(k) * 4, u32(civ_at(k)));
	direct_at<prefs::write_setup>(c, depth);
	return 0;
}

// The units' list, then the units on each tile's (which holds no objects,
// and whose slots it frees whether it has them or not), the palaces, the
// palace's view and the history, then the cities', colonies' and airbases'
// lists, the victory locations', radar towers' and outposts' cleared by
// their own method, the main screen's selected unit and its units, and the
// game's counts and arrays.
void reset(Cpu& c) {
	empty(c, IdList(c, globals::unit_list));
	const IdList tile_units(c, globals::tile_units);
	tile_units.free_head() = -1;
	tile_units.free_count() = 0;
	tile_units.last() = -1;
	for (int32_t i = 0; i < tile_units.capacity(); ++i) {
		tile_units.slots()[u32(i)].next_free() = -1;
		tile_units.slots()[u32(i)].item() = 0;
	}
	for (uint32_t p = globals::palaces; p < globals::palaces_end; p += palace_size) call_method(c, civ3_palace_reset, p);
	call_method(c, civ3_palace_view_reset, globals::palace_view);
	call_method(c, civ3_history_clear, globals::history);
	empty(c, IdList(c, globals::city_list));
	empty(c, IdList(c, globals::colony_list));
	empty(c, IdList(c, globals::airbase_list));
	call_method(c, civ3_id_list_clear, globals::victory_location_list, {1});
	call_method(c, civ3_id_list_clear, globals::radar_tower_list, {1});
	call_method(c, civ3_id_list_clear, globals::outpost_list, {1});
	call_method(c, civ3_main_screen_select_unit, globals::main_screen, {0, 0});
	rc::wr32(c.mem, globals::main_screen_unknown_4dc0, 0xffffffff);
	call_method(c, civ3_main_screen_reset_units, globals::main_screen);
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, globals::main_screen_unknown_4e5c + 4 * k, 0xffffffff);
	const Game g = the_game(c);
	g.play_time() = 0;
	g.ticks_at_save() = call_import(c, imports::GetTickCount);
	g.debug_bits() = 0;
	g.human_players() = 0;
	g.player_bits() = 0;
	g.races() = 0;
	g.end_kind() = -1;
	g.winner() = -1;
	g.un_countdown() = 0;
	g.turn() = 0;
	g.unit_count() = 0;
	g.city_count() = 0;
	g.colony_count() = 0;
	g.airbase_count() = 0;
	g.radar_tower_count() = 0;
	g.outpost_count() = 0;
	g.victory_location_count() = 0;
	g.unknown_040() = 0;
	g.warming_level() = 0;
	call_method(c, civ3_game_reset_wonder_arrays, g.addr);
	call_method(c, civ3_game_reset_tech_array, g.addr);
	for (uint32_t k = 0; k < game_unknown_70_size; ++k) rc::wr8(c.mem, g.addr + game_unknown_70 + k, 0);
	rc::wr32(c.mem, g.addr + game_unknown_13c, 0);
	call_method(c, civ3_game_reset_building_arrays, g.addr);
}

} // namespace civ3::game

CIV3_ADAPTER(game_reset, civ3::game::reset);
CIV3_ADAPTER(game_set_up, civ3::game::set_up);
