// The multiplayer game's start after the setup screen's Launch
// (civ3/include/civ3/ui/mp_setup_screen.h): the game and its map made from
// the setup, the players' records put to their players, and the wait for
// the other machines.

#include "civ3/ui/mp_setup_screen.h"

#include <cstring>

#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/setup_screen_messages.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(input_resume);
CIV3_HAND_WRITTEN(scenario_load_default);
CIV3_HAND_WRITTEN(game_reset);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(map_prepare_generation);
CIV3_HAND_WRITTEN(map_generate_world);
CIV3_HAND_WRITTEN(map_set_up_scenario);
CIV3_HAND_WRITTEN(initialize_map_music);
CIV3_HAND_WRITTEN(sight_refresh_unit_sight);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(neighbor_offset);
CIV3_HAND_WRITTEN(sight_reveal_tile);
CIV3_HAND_WRITTEN(player_check_elimination);
CIV3_HAND_WRITTEN(main_screen_select_unit);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(main_gui_start);
CIV3_HAND_WRITTEN(map_view_lay_out);
CIV3_HAND_WRITTEN(map_view_update);
CIV3_HAND_WRITTEN(main_screen_start_turns);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(map_reveal);
CIV3_HAND_WRITTEN(map_place_scenario_things);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(mp_message_make);
CIV3_HAND_WRITTEN(timer_set);
CIV3_HAND_WRITTEN(animator_collect_units);
CIV3_HAND_WRITTEN(pump_messages_step);
CIV3_HAND_WRITTEN(pump_frame);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(save_version_reset);
CIV3_HAND_WRITTEN(remove_autosaves);
CIV3_HAND_WRITTEN(prefs_write_string);
CIV3_HAND_WRITTEN(player_start);
CIV3_HAND_WRITTEN(race_in_play);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(map_largest_adjacent_sea);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(biq_game_setup_civ_alliance);
CIV3_HAND_WRITTEN(player_establish_embassy);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(random_int);
CIV3_HAND_WRITTEN(mp_layer_local_id);
CIV3_HAND_WRITTEN(mp_message_send);
CIV3_HAND_WRITTEN(mp_set_player_name);
CIV3_RECOMPILED(player_in_game);
CIV3_HAND_WRITTEN(mp_departures_handle);
CIV3_HAND_WRITTEN(mp_host_poll);
CIV3_HAND_WRITTEN(mp_game_poll);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The start's frame: its depth after it saves four registers, and below
// the entry esp its waiting popup (a game popup of its own vtables), the
// go message, the scenario's civilizations and a neighbour's offsets.
constexpr uint32_t depth = 0x27ac;
constexpr uint32_t popup_at = 0x26c0, message_at = 0x2774, civs_at = 0x2740, dx_at = 0x2778, dy_at = 0x277c;

int32_t clamp(rc::Cpu& c, int32_t v, int32_t lo, int32_t hi) {
	return static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(v), u32(lo), u32(hi)}));
}

bool hosts(rc::Cpu& c) { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)) != 0; }

// The local machine's record, as mp_local_player_slot finds it, inlined.
int32_t local_slot(rc::Cpu& c) {
	if (!the_mp_object(c).unknown_1c()) return Field<int32_t>(c.mem, globals::screen_player);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == call_at(c, depth, civ3_mp_layer_local_id)) return k;
	return 0;
}

bool in_game(rc::Cpu& c, Player p) { return (the_game(c).player_bits() >> (u32(p.id()) & 31)) & 1; }

// A map index's tile: its row, and its column of the row's half-width,
// shifted by the row's parity, as the map's x of a diamond.
void tile_of(rc::Cpu& c, int32_t index, int32_t& x, int32_t& y) {
	const int32_t i = index & 0xffff, half = the_map(c).width() >> 1;
	y = i / half;
	x = i % half * 2 + (y & 1);
}

// The main screen opened on the game: the turn window, the screen cleared,
// the interface started and the map laid out.
void open_main_screen(rc::Cpu& c) {
	method_at(c, depth, civ3_window_open, globals::turn_window, {0});
	method_at(c, depth, civ3_form_clear, globals::main_screen, {0x80000000});
	method_at(c, depth, civ3_main_gui_start, globals::main_gui);
	method_at(c, depth, civ3_map_view_lay_out, globals::map_view, {~0u, ~0u, 1});
	method_at(c, depth, civ3_map_view_update, globals::map_view);
}

// A new game's settings from the setup: the game's limits and victory
// conditions (0 for each of the first ones its default), and the map's
// generation, or a scenario's map set up with the records' civilizations.
void set_up_new_game(rc::Cpu& c) {
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	const Map map = the_map(c);
	const auto records = [&](auto&& each) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) each(mp_player::record(c, k), k);
	};
	Field<uint32_t>(c.mem, the_mp_object(c).clock_started().addr) = 0;
	the_mp_object(c).clock() = 0;
	game.human_players() = 0;
	uint32_t humans = 0;
	records([&](mp_player::Record r, int32_t) {
		if (r.civ() != -1 && r.kind() == mp_player::remote) humans |= 1u << (u32(r.slot()) & 31);
	});
	game.human_players() = humans;
	int32_t played = 0;
	records([&](mp_player::Record r, int32_t) {
		if (r.kind() == mp_player::remote || r.kind() == mp_player::ai) ++played;
	});
	Field<int32_t>(c.mem, globals::map_civ_count) = clamp(c, played, 1, 0x1f);
	if (Field<int32_t>(c.mem, globals::scenario_map_sections_loaded) == 0) {
		call_at(c, depth, civ3_game_reset);
		map.world().world_size() = clamp(c, setup.world_size(), 0, 4);
		const auto size = [&] {
			return biq::WorldSize(c, rc::rd32(c.mem, globals::scenario_world_sizes) +
			                             uint32_t{sizeof(biq::WorldSizeLayout)} * u32(map.world().world_size()));
		};
		map.width() = clamp(c, size().width(), 0x10, 0x16a) & ~1;
		map.height() = clamp(c, size().height(), 0x10, 0x16a) & ~1;
		map.civ_distance() = clamp(c, size().civ_distance(), 1, 0x16a);
		map.world().aridity() = clamp(c, setup.aridity(), 0, 3);
		map.world().chosen_barbarian_activity() = clamp(c, setup.barbarians(), -1, 4);
		map.world().ocean_coverage() = clamp(c, setup.ocean_coverage(), 0, 4);
		map.world().age() = clamp(c, setup.age(), 0, 3);
		map.world().landmass() = clamp(c, setup.landmass(), 0, 3);
		map.world().temperature() = clamp(c, setup.temperature(), 0, 3);
		// The records with a civilization chosen that the civilization's
		// slot 0 allows (with 7) [what: not known, its test].
		int32_t chosen = 0;
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			const int32_t kind = r.kind(), civ = r.civ();
			if (kind == mp_player::open || kind == mp_player::closed || civ <= 0 ||
			    civ >= Field<int32_t>(c.mem, globals::scenario_civilization_count))
				continue;
			const uint32_t record =
			    rc::rd32(c.mem, globals::scenario_civilizations) + uint32_t{sizeof(biq::CivilizationLayout)} * u32(civ);
			if (static_cast<uint8_t>(virtual_at(c, depth, record, 0, {7}))) ++chosen;
		}
		method_at(c, depth, civ3_map_prepare_generation, globals::map);
		method_at(c, depth, civ3_map_generate_world, globals::map, {setup.seed(), u32(chosen)});
		return;
	}
	// A scenario's map: its start locations given to the played records'
	// civilizations, a random one as -2.
	const int32_t count = played;
	const uint32_t civs = c.esp - civs_at;
	for (uint32_t i = 0; i < 32; ++i) rc::wr32(c.mem, civs + 4 * i, ~0u);
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = mp_player::record(c, i + 1).civ();
		rc::wr32(c.mem, civs + 4 * u32(i), u32(civ >= Field<int32_t>(c.mem, globals::scenario_civilization_count) ? -2 : civ));
	}
	method_at(c, depth, civ3_map_set_up_scenario, globals::map, {u32(count), civs});
	for (int32_t i = 0; i < count; ++i) {
		const int32_t civ = static_cast<int32_t>(rc::rd32(c.mem, civs + 4 * u32(i)));
		mp_player::record(c, i + 1).civ() = civ == -2 ? Field<int32_t>(c.mem, globals::scenario_civilization_count).get() : civ;
	}
}

// The new game's players set up from the records, and each host's
// player's start seen: its units' sight and the tiles about its start.
void start_new_game(rc::Cpu& c, int32_t host_count) {
	set_up_new_game(c);
	Field<int32_t>(c.mem, globals::screen_player) = local_slot(c);
	direct_at<mp_start_players>(c, depth);
	const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
	call_at(c, depth, civ3_initialize_map_music, {u32(screen), u32(player(c, u32(screen)).era()), 1});
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.id() != 0) player(c, u32(k)).unknown_130c() = r.unknown_638();
	}
	const Map map = the_map(c);
	for (int32_t p = 1; p < host_count + 1; ++p) {
		const Player who = player(c, u32(p));
		method_at(c, depth, civ3_sight_refresh_unit_sight, who.addr);
		if (p == Field<int32_t>(c.mem, globals::screen_player)) {
			Field<uint32_t>(c.mem, globals::map_view_flags) |= 1;
			method_at(c, depth, civ3_window_refresh, globals::main_gui);
		}
		const int32_t start = map.start_locations()[u32(p)];
		if (start < 0) continue;
		int32_t x, y;
		tile_of(c, start, x, y);
		for (int32_t n = 0; n < 0x15; ++n) {
			call_at(c, depth, civ3_neighbor_offset, {u32(n), c.esp - dx_at, c.esp - dy_at});
			const uint32_t wraps = map.wrap_flags();
			const int32_t width = map.width(), height = map.height();
			int32_t nx = static_cast<int32_t>(rc::rd32(c.mem, c.esp - dx_at)) + x;
			if (wraps & Map::wraps_x) {
				if (nx < 0) nx += width;
				else if (nx >= width) nx -= width;
			}
			int32_t ny = static_cast<int32_t>(rc::rd32(c.mem, c.esp - dy_at)) + y;
			if (wraps & Map::wraps_y) {
				if (ny < 0) ny += height;
				else if (ny >= height) ny -= height;
			}
			// The original keeps the low 16 bits of each, so a tile off the
			// map's top or left is past its end.
			nx &= 0xffff;
			ny &= 0xffff;
			if (nx < width && ny < height) method_at(c, depth, civ3_sight_reveal_tile, who.addr, {u32(nx), u32(ny)});
		}
	}
	const MpSession screen_ = the_mp_session(c);
	// The records' players: each machine's record its own index (and its
	// number [what: not known, unknown_620]) in a new game of its own, else
	// its number for its player.
	if ((!screen_.unknown_ccf() || mp_setup::the_mp_setup(c).game_kind() == 3) && !screen_.unknown_ccc()) {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.id() == 0) continue;
			r.player() = k;
			r.slot() = k;
		}
	} else {
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.id() != 0) r.player() = r.slot();
		}
	}
}

// A saved game's start: the screen player this machine's record's, the
// people's players, the records' names the players' leaders', the main
// screen opened, and the players out of the game that no AI's record keeps
// checked for their elimination.
void start_saved_game(rc::Cpu& c) {
	const Game game = the_game(c);
	const int32_t local = local_slot(c);
	game.random().state() = mp_setup::the_mp_setup(c).seed();
	game.human_players() = 0;
	Field<int32_t>(c.mem, globals::screen_player) = mp_player::record(c, local).player().get();
	uint32_t humans = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		if (r.kind() == mp_player::remote) humans |= 1u << (u32(r.player()) & 31);
	}
	game.human_players() = humans;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		const Player p = player(c, u32(r.player()));
		if (!in_game(c, p)) continue;
		copy_str(c, r.name().addr, method_at(c, depth, civ3_player_leader_name, p.addr));
		if (k == local_slot(c)) call_at(c, depth, civ3_mp_set_player_name, {r.name().addr});
	}
	open_main_screen(c);
	for (int32_t i = 0; i < 32; ++i) {
		const Player p = player(c, u32(i));
		const int32_t id = p.id();
		if (!((game.player_bits() >> (u32(id) & 31)) & 1) || id == 0 || ((game.human_players() >> (u32(id) & 31)) & 1)) continue;
		if (mp_setup::the_mp_setup(c).game_type() != 2) {
			bool kept = false;
			for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
				const mp_player::Record r = mp_player::record(c, k);
				if (r.player() == i && r.kind() == mp_player::ai) kept = true;
			}
			if (kept) continue;
		}
		method_at(c, depth, civ3_player_check_elimination, p.addr, {~0u, 0, 1});
	}
	method_at(c, depth, civ3_main_screen_select_unit, globals::main_screen, {0, 0});
}

// The waiting popup's destructor, inlined: the head's, then the popup's:
// its choices' members whole, the radio list's too; its text list's own
// clear called and its base's inlined, the list at 0x13e8 the other way
// round; its buttons' members and bases.
void destruct_waiting_popup(rc::Cpu& c, GamePopup p) {
	destruct_game_popup_start(c, depth, p);
	const uint32_t choices = p.addr + Popup::choices_at;
	destruct_popup_choices_members(c, depth, choices, true);
	method_at(c, depth, civ3_list_part_destruct, choices + 0x784);
	method_at(c, depth, civ3_form_destruct, choices + 0x20c);
	const auto list_end = [&](NameList list) {
		rc::wr32(c.mem, globals::object_arena, list.base_arena());
		list.base_vtable() = globals::arena_object_vtable;
	};
	// The vtables of the list and of its virtual base, which the original
	// finds by the list's vbtable: a name list's places it at 0x28
	// (globals::name_list_vbtable), as list_part.cpp's resets take it.
	const auto set_vtables = [&](NameList list, uint32_t vtable, uint32_t vbase) {
		list.vtable() = vtable;
		list.base_vtable() = vbase;
	};
	const NameList texts(c, p.addr + Popup::texts_at);
	set_vtables(texts, globals::name_list_vtable, globals::name_list_vbase_vtable);
	method_at(c, depth, civ3_name_list_clear, texts.addr);
	texts.index() = 0;
	set_vtables(texts, globals::name_list_base_vtable, globals::name_list_base_vbase_vtable);
	name_list_clear(c, texts);
	texts.index() = 0;
	list_end(texts);
	const NameList other(c, p.addr + Popup::name_list_13e8_at);
	set_vtables(other, globals::name_list_vtable, globals::name_list_vbase_vtable);
	name_list_clear(c, other);
	other.index() = 0;
	set_vtables(other, globals::name_list_base_vtable, globals::name_list_base_vbase_vtable);
	method_at(c, depth, civ3_name_list_clear, other.addr);
	other.index() = 0;
	list_end(other);
	destruct_game_popup_end<Inline::once, Inline::once>(c, depth, p);
}

} // namespace

uint32_t mp_setup_screen(rc::Cpu& c, int32_t, int32_t) {
	const MpSession screen = the_mp_session(c);
	const mp_setup::MpSetup setup = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	call_at(c, depth, civ3_input_resume);
	if (!screen.unknown_ccc() && !screen.unknown_ccf())
		for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) mp_player::record(c, k).player() = k;
	if (setup.game_kind() == 0) {
		method_at(c, depth, civ3_scenario_load_default, globals::scenario, {0});
		call_at(c, depth, civ3_game_reset);
		Field<int32_t>(c.mem, globals::map_civ_count) = clamp(c, 8, 1, 0x1f);
	}
	if (!screen.unknown_ccc()) {
		// The setup's limits and victory conditions, each of the first 0
		// for its default.
		game.difficulty() = setup.difficulty();
		game.flags() = setup.rules();
		game.turn_limit() = clamp(c, setup.turn_limit() == 0 ? 540 : setup.turn_limit().get(), 1, 1000);
		game.victory_point_limit() = setup.victory_points() == 0 ? 50000 : setup.victory_points().get();
		game.time_limit() = setup.time_limit() != 0 ? u32(setup.time_limit()) * 60000 : 0;
		const auto victory = game.unknown_340();
		const auto or_default = [](int32_t v, int32_t d) { return v == 0 ? d : v; };
		victory[0] = or_default(setup.victory()[0], 1);
		victory[1] = or_default(setup.victory()[1], 20000);
		victory[2] = or_default(setup.victory()[2], 100000);
		victory[3] = or_default(setup.victory()[3], 66);
		victory[4] = or_default(setup.victory()[4], 66);
		victory[5] = setup.victory()[5].get();
		victory[6] = setup.victory()[6].get();
		victory[7] = setup.victory()[7].get();
		victory[8] = setup.victory()[8].get();
		victory[9] = setup.victory()[9].get();
		victory[10] = setup.victory()[10].get();
		game.gold_for_capture() = setup.gold_for_capture();
		game.aggression() = setup.aggression();
	}
	const int32_t host_count = setup.machine_count();
	direct_at<mp_sort_player_records>(c, depth);
	game.random().state() = setup.seed();
	if (screen.unknown_ccc()) start_saved_game(c);
	else start_new_game(c, host_count);

	// The wait for the other machines, under the popup that says so.
	const GamePopup popup(c, c.esp - popup_at);
	the_mp_object(c).unknown_1c() = 0;
	method_at(c, depth, civ3_popup_construct, popup.addr);
	method_at(c, depth, civ3_form_construct, popup.addr + GamePopup::head_at);
	const Form form = Popup(c, popup.addr).form();
	form.window().vtable() = globals::mp_waiting_popup_vtable;
	form.surface().vtable() = globals::mp_waiting_popup_part_vtable;
	popup.with_advisor() = 0;
	c.ecx = popup.addr;
	call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::mp_waiting_popup_vtable + Popup::text_slot),
	                 {globals::script_path, globals::str_waiting_for_session, ~0u, 0, 0, 0});
	Popup(c, popup.addr).flags() = 0x16040;
	direct_at<popup_show>(c, depth, Popup(c, popup.addr), 0, 0);
	method_at(c, depth, civ3_main_screen_start_turns, globals::main_screen);
	method_at(c, depth, civ3_map_view_lay_out, globals::advisor_map_view, {0x12c, 0x91, 1});
	// The view on this machine's start, or its current unit (the flag just
	// cleared, the screen player's start).
	int32_t x, y;
	tile_of(c, the_map(c).start_locations()[u32(local_slot(c))], x, y);
	if (!screen.unknown_ccc()) open_main_screen(c);
	const uint32_t unit = Field<uint32_t>(c.mem, globals::current_unit);
	if (unit) {
		const Unit u(c, unit);
		method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(u.x()), u32(u.y()), 0, 0, 0});
	} else {
		method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(x & 0xffff), u32(y & 0xffff), 0, 0, 0});
	}
	method_at(c, depth, civ3_map_reveal, globals::map, {Field<uint8_t>(c.mem, globals::game_setup_map_visible) ? 1u : 0u});
	if (Field<int32_t>(c.mem, globals::scenario_map_sections_loaded) != 0 && !screen.unknown_ccc()) {
		method_at(c, depth, civ3_map_place_scenario_things, globals::map);
		if (rc::rd8(c.mem, globals::cursor_busy_flag) || method_at(c, depth, civ3_window_shown, globals::cursor_object)) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, rc::rd32(c.mem, globals::cursor_handle));
			rc::wr8(c.mem, globals::cursor_busy_flag, 0);
		}
		method_at(c, depth, civ3_form_reset, globals::cursor_object);
	}
	const MpObject object = the_mp_object(c);
	if (object.battle_tiles()) call_at(c, depth, civ3_operator_delete, {object.battle_tiles().get()});
	object.battle_tiles().set(call_at(c, depth, civ3_operator_new, {u32(the_map(c).tile_count())}));
	const net::GoMessage go(c.mem, c.esp - message_at);
	const auto send_go = [&](uint32_t to, int32_t player) {
		method_at(c, depth, civ3_mp_message_make, go.addr, {static_cast<uint32_t>(net::MessageKind::go), 0x34, 0, 0});
		go.player() = player;
		call_at(c, depth, civ3_mp_message_send, {to, go.addr, 8});
	};
	// A client tells the host it waits; the host waits for each client's
	// go, then tells them all, and the game runs.
	if (!hosts(c)) send_go(~0u, local_slot(c));
	for (;;) {
		bool waiting;
		if (hosts(c)) waiting = Field<int32_t>(c.mem, globals::mp_players_state) < setup.machine_count() - 1;
		else waiting = !object.running();
		if (!waiting) break;
		if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
			call_at(c, depth, civ3_mp_departures_handle);
			if (hosts(c)) method_at(c, depth, civ3_mp_host_poll, globals::mp_players_state);
			method_at(c, depth, civ3_mp_game_poll, globals::mp_object);
			call_at(c, depth, civ3_pump_messages_step);
		}
		call_at(c, depth, civ3_pump_frame);
	}
	if (hosts(c)) {
		send_go(0, local_slot(c));
		const auto now = [&] { return civ3::platform_at<platform::timer::milliseconds>(c, depth); };
		Field<uint32_t>(c.mem, globals::mp_players_go_at) = now();
		mp_setup::clear_slots(c);
		object.running() = 1;
		object.go_at() = now();
		object.step_began() = now();
	}
	Field<uint8_t>(c.mem, globals::turn_waiting) = 1;
	method_at(c, depth, civ3_timer_set, globals::input_timer, {entries::input_tick, 1, 0x42, 0x42});
	method_at(c, depth, civ3_animator_collect_units, globals::animator);
	method_at(c, depth, civ3_popup_reset, popup.addr);
	const uint32_t result = Field<int32_t>(c.mem, globals::quit_game) == 0;
	destruct_waiting_popup(c, popup);
	return result;
}

void mp_start_players(rc::Cpu& c) {
	constexpr uint32_t d = 0xdc;
	constexpr uint32_t idc_wait = 0x7f02;
	const Game game = the_game(c);
	const Map map = the_map(c);
	const biq::GameSetup setup(c, globals::game_setup);
	const auto civ_count = [&] { return Field<int32_t>(c.mem, globals::scenario_civilization_count).get(); };
	const auto civilization = [&](int32_t civ) {
		return biq::Civilization(c, rc::rd32(c.mem, globals::scenario_civilizations) +
		                                uint32_t{sizeof(biq::CivilizationLayout)} * u32(civ));
	};
	const auto leader = [&](int32_t k) {
		return biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) + uint32_t{sizeof(biq::LeaderLayout)} * u32(k));
	};
	const auto leaders = [&] {
		return Field<int32_t>(c.mem, globals::scenario_leader_count) > 0 &&
		       Field<int32_t>(c.mem, globals::scenario_human_leader) > -1;
	};
	const auto start = [&](int32_t k) { return map.start_locations()[u32(k)]; };
	const auto bit = [](int32_t k) { return 1u << (u32(k) & 31); };
	const auto played = [](int32_t kind) { return kind == mp_player::remote || kind == mp_player::ai; };
	// The busy cursor while it works.
	const uint32_t old_cursor = civ3::platform_at<platform::input::cursor>(c, d);
	civ3::platform_at<platform::input::set_cursor>(c, d, civ3::platform_at<platform::input::load_cursor>(c, d, 0, idc_wait));
	call_at(c, d, civ3_save_version_reset);
	bool taken[32] = {};
	int32_t count = 0;
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (played(mp_player::record(c, k).kind())) ++count;
	call_at(c, d, civ3_game_reset);
	game.is_offline_mp() = 0;
	game.is_pbem() = 0;
	call_at(c, d, civ3_remove_autosaves);
	call_at(c, d, civ3_prefs_write_string, {globals::str_latest_save, globals::str_none});
	for (uint32_t p = 0; p < Player::count; ++p) method_at(c, d, civ3_player_start, player(c, p).addr, {~0u});
	game.races() |= 1;
	game.player_bits() |= 1;
	method_at(c, d, civ3_player_start, player(c, 0).addr, {0});
	// The records' custom names given to their players: the hosts' and the
	// AI's (only the hosts' in a game of type 2) with a start location; a
	// host without one is told so.
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k) {
		const mp_player::Record r = mp_player::record(c, k);
		const Player p = player(c, u32(k));
		const int32_t kind = r.kind();
		if (kind == mp_player::closed || kind == mp_player::open) continue;
		if (mp_setup::the_mp_setup(c).game_type() == 2 && kind != mp_player::remote) continue;
		if (start(k) < 0) {
			if (kind == mp_player::remote) call_at(c, d, civ3_error_message, {globals::str_start_loc_error, 1});
			continue;
		}
		const auto take = [&](uint32_t from, uint32_t into) {
			if (std::strcmp(ptr(c, from), ptr(c, globals::str_none)) == 0) return false;
			copy_str(c, into, from);
			return true;
		};
		take(r.adjective().addr, p.custom_adjective().addr);
		take(r.formal_name().addr, p.custom_formal_name().addr);
		if (take(r.name().addr, p.custom_leader_name().addr)) p.custom_gender() = r.gender();
		take(r.noun().addr, p.custom_noun().addr);
		take(r.title().addr, p.custom_leader_title().addr);
	}
	uint32_t humans = game.human_players();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).kind() == mp_player::remote) humans |= bit(k);
	game.human_players() = humans;
	// The civilizations chosen, then a random one for each played record of
	// random: of a culture whose players share a landmass with it where the
	// culturally linked starts are on, else any not yet in play.
	uint32_t races = game.races();
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(c, i).civ();
		if (taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		taken[i] = true;
		races |= bit(civ);
	}
	game.races() = races;
	const auto random_civ = [&](auto&& fits) {
		const int32_t n = civ_count();
		const int32_t from = static_cast<int32_t>(method_at(c, d, civ3_random_int, game.random().addr, {u32(n - 1)}) & 0xffff);
		for (int32_t j = 1; j < civ_count(); ++j) {
			const int32_t civ = (j + from) % (civ_count() - 1) + 1;
			if (!method_at(c, d, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)})) continue;
			if (method_at(c, d, civ3_race_in_play, civilization(civ).addr)) continue;
			if (fits(civ)) return civ;
		}
		return -1;
	};
	for (int32_t i = 1; i <= count; ++i) {
		const mp_player::Record r = mp_player::record(c, i);
		if (!played(r.kind()) || start(i) < 0 || r.civ() < civ_count()) continue;
		int32_t civ = -1;
		if (game.flags() & 0x40) {
			civ = random_civ([&](int32_t candidate) {
				for (int32_t m = 1; m <= count; ++m) {
					if (m == i || !taken[m]) continue;
					if (civilization(mp_player::record(c, m).civ()).culture_group() != civilization(candidate).culture_group()) continue;
					const uint32_t here = method_at(c, d, civ3_map_tile, globals::map, {u32(start(i))});
					const uint32_t there = method_at(c, d, civ3_map_tile, globals::map, {u32(start(m))});
					const uint16_t theirs = static_cast<uint16_t>(virtual_at(c, d, there, 0xb8));
					if (static_cast<uint16_t>(virtual_at(c, d, here, 0xb8)) == theirs) return true;
				}
				return false;
			});
		}
		if (civ < 0) civ = random_civ([](int32_t) { return true; });
		if (civ >= 0) {
			r.civ() = civ;
			game.races() |= bit(civ);
			taken[i] = true;
			continue;
		}
		// None left: the record has none, and a host's machine is listed as
		// left the game. (The original's trace of it, a call of an empty
		// function, is left out.)
		r.civ() = -1;
		if (r.kind() != mp_player::remote) continue;
		// mp_slot_add, inlined.
		direct<net::slot_add>(c, gaddr<const char>(r.name().addr), r.id(), 0);
	}
	// The starts by a sea of more than 20 tiles; without the scenario's own
	// start locations, the coastal civilizations' (slot 0 with 7) hosts', then
	// their AI's, starts moved to them.
	bool coastal[32] = {};
	for (int32_t p = 1; p < 32; ++p) {
		if (start(p) < 0) continue;
		int32_t x, y;
		tile_of(c, start(p), x, y);
		const int32_t sea =
		    static_cast<int32_t>(method_at(c, d, civ3_map_largest_adjacent_sea, globals::map, {u32(x & 0xffff), u32(y & 0xffff)}));
		if (sea == -1) continue;
		const Continent continent(c, Field<uint32_t>(c.mem, globals::map_continents) + u32(sea) * uint32_t{sizeof(ContinentLayout)});
		if (continent.tile_count() > 0x14) coastal[p] = true;
	}
	const auto seafaring = [&](const mp_player::Record& r) {
		const int32_t civ = r.civ();
		return civ != 0 && civ != -1 && static_cast<uint8_t>(virtual_at(c, d, civilization(civ).addr, 0, {7}));
	};
	if (the_scenario(c).start_location_count() == 0) {
		for (int32_t i = 1; i <= count; ++i) {
			const mp_player::Record r = mp_player::record(c, i);
			if (r.kind() == mp_player::remote && seafaring(r) && start(i) >= 0 && coastal[i]) coastal[i] = false;
		}
		for (int32_t i = 1; i <= count; ++i) {
			const mp_player::Record r = mp_player::record(c, i);
			if (!played(r.kind()) || !seafaring(r) || start(i) < 0) continue;
			if (coastal[i]) {
				coastal[i] = false;
				continue;
			}
			for (int32_t m = 1; m <= 8; ++m) {
				if (!coastal[m]) continue;
				const int32_t held = start(m);
				map.start_locations()[u32(m)] = start(i);
				map.start_locations()[u32(i)] = held;
				coastal[m] = false;
				break;
			}
		}
	}
	for (int32_t i = 1; i <= count; ++i) {
		const int32_t civ = mp_player::record(c, i).civ();
		if (!taken[i] || start(i) < 0 || civ >= civ_count()) continue;
		game.player_bits() |= bit(i);
		method_at(c, d, civ3_player_start, player(c, u32(i)).addr, {u32(civ)});
	}
	game.last_player() = static_cast<int32_t>(call_at(c, d, civ3_count_bits, {game.player_bits()})) - 1;
	// The players' colours: a scenario's leaders' own, then each
	// civilization's default, else its unique one (or the default holder's
	// trade), else the first left.
	uint32_t used = 0, doubled = 0, left = 0, assigned = 0;
	if (leaders()) {
		for (int32_t p = 1; p <= count; ++p) {
			const biq::Leader l = leader(p - 1);
			if (l.custom_civ_data() == 0) continue;
			const int32_t colour = l.color();
			if (used & bit(colour)) continue;
			player(c, u32(p)).colour() = colour;
			assigned |= bit(p);
			used |= bit(colour);
		}
	}
	for (int32_t p = 0; p <= count; ++p) {
		if (assigned & bit(p)) continue;
		const int32_t colour = civilization(player(c, u32(p)).race()).default_colour();
		if (used & bit(colour)) {
			doubled |= bit(p);
		} else {
			used |= bit(colour);
			player(c, u32(p)).colour() = colour;
		}
	}
	if (doubled) {
		for (int32_t p = 0; p <= count; ++p) {
			if (!(doubled & bit(p))) continue;
			const biq::Civilization civ = civilization(player(c, u32(p)).race());
			const int32_t unique = civ.unique_colour();
			if (!(used & bit(unique))) {
				player(c, u32(p)).colour() = unique;
				used |= bit(civ.unique_colour());
				continue;
			}
			int32_t q = 0;
			if (p > 0)
				for (; q < p; ++q)
					if (!(doubled & bit(q)) && player(c, u32(q)).colour() == civ.default_colour()) break;
			const int32_t theirs = civilization(player(c, u32(q)).race()).unique_colour();
			if ((used & bit(theirs)) || (assigned & bit(q))) {
				left |= bit(p);
				continue;
			}
			player(c, u32(p)).colour() = unique;
			player(c, u32(q)).colour() = civilization(player(c, u32(q)).race()).unique_colour().get();
			used |= bit(player(c, u32(q)).colour());
		}
		if (left) {
			for (int32_t p = 0; p <= count; ++p) {
				if (!(left & bit(p))) continue;
				for (int32_t colour = 0; colour < 32; ++colour) {
					if (used & bit(colour)) continue;
					left &= ~bit(p);
					player(c, u32(p)).colour() = colour;
					used |= bit(colour);
					break;
				}
			}
		}
	}
	// The scenario's alliances: allies in contact with a pact, alliances at
	// war at war.
	for (int32_t p = 0; p <= count; ++p) {
		if (setup.playable_civ_count() <= 0) break;
		const Player me = player(c, u32(p));
		const int32_t mine = static_cast<int32_t>(method_at(c, d, civ3_biq_game_setup_civ_alliance, globals::game_setup, {u32(me.race())}));
		if (!mine) continue;
		for (int32_t q = 0; q <= count; ++q) {
			if (q == p) continue;
			const int32_t theirs =
			    static_cast<int32_t>(method_at(c, d, civ3_biq_game_setup_civ_alliance, globals::game_setup, {u32(player(c, u32(q)).race())}));
			if (mine == theirs) {
				me.treaties()[u32(q)] |= 4;
				me.contact()[u32(q)] |= 1;
				me.contact()[u32(q)] |= 2;
			} else if (Field<int32_t>(c.mem, setup.alliance_wars().addr + 4 * (5 * u32(mine) + u32(theirs))) != 0) {
				me.relations()[u32(q)][0] += 1;
				me.at_war()[u32(q)] = 1;
				me.contact()[u32(q)] |= 1;
				me.unknown_bb0()[u32(q)] = 1000000;
				const TripleList deals = me.lists()[u32(q)];
				for (uint32_t node = deals.head().get(); node;) {
					const uint32_t next = TripleNode(c, node).next().get();
					call_virtual(c, node, 0, {1});
					node = next;
				}
				deals.head() = 0;
				deals.tail() = 0;
				deals.count() = 0;
				me.unknown_cb0()[u32(q)] += 0x78;
			}
		}
	}
	// A scenario's leaders of starting embassies: each pair of them in
	// contact with embassies.
	if (leaders()) {
		const auto embassies = [&](int32_t k) {
			int32_t id = player(c, u32(k)).id();
			if (id >= 0) --id;
			return leader(id).start_embassies() != 0;
		};
		for (int32_t p = 0; p <= count; ++p) {
			if (setup.playable_civ_count() <= 0) break;
			if (!embassies(p)) continue;
			for (int32_t q = 0; q <= count; ++q) {
				if (q == p || !embassies(q)) continue;
				player(c, u32(q)).contact()[u32(p)] |= 1;
				method_at(c, d, civ3_player_establish_embassy, player(c, u32(q)).addr, {u32(p)});
				method_at(c, d, civ3_player_establish_embassy, player(c, u32(p)).addr, {u32(q)});
			}
		}
	}
	if (mp_setup::the_mp_setup(c).game_kind() == 1) setup.unknown_1a72() = 1;
	civ3::platform_at<platform::input::set_cursor>(c, d, old_cursor);
}

void mp_waiting_popup_destruct(rc::Cpu& c, GamePopup self) {
	// Its frame: the handler's record and five registers.
	constexpr uint32_t depth = 0x20;
	destruct_game_popup<popup_destruct_inlines>(c, depth, self);
}

uint32_t mp_waiting_popup_delete(rc::Cpu& c, GamePopup self, int32_t flags) {
	direct<mp_waiting_popup_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_waiting_popup_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_waiting_popup_delete>(c, GamePopup(c, surface - Form::surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_setup_screen, civ3::ui::mp_setup_screen);
CIV3_ADAPTER(mp_start_players, civ3::ui::mp_start_players);
CIV3_ADAPTER(mp_waiting_popup_destruct, civ3::ui::mp_waiting_popup_destruct);
CIV3_ADAPTER(mp_waiting_popup_delete, civ3::ui::mp_waiting_popup_delete);
CIV3_ADAPTER(mp_waiting_popup_surface_delete, civ3::ui::mp_waiting_popup_surface_delete);
