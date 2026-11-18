//! Game functions that need the rest of the process, by name.

use crate::answers;
use crate::consts::ORDER_TEXT;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;

fn game_stubs_1_0(t: &mut Tables) {
    t.game("player_set_capital", g(1, rl(&["ret 4"])).this().game());
    t.game("date_construct_turn", g(1, rl(&["mov dword ptr [ecx+0x68], eax", "ret 4"])).this().game());
    t.game("game_set_wonder_city", g(2, rl(&["ret 8"])).this().game());
    t.game("game_set_wonder_built", g(2, rl(&["ret 8"])).this().game());
    t.game("replay_add", g(6, rl(&["ret 24"])).this().game());
    t.game("player_recompute_maintenance", g(0, rl(&["ret"])).this().game());
    t.game("city_improvement_gold", g(1, rl(&["ret 4"])).this().game());
    t.game("player_set_treasury", g(1, rl(&["ret 4"])).this().game());
    t.game("city_can_take_outside_shields", g(1, rl(&["ret 4"])).this().game());
    t.game("city_improvement_shields", g(1, rl(&["ret 4"])).this().game());
    t.game("wonder_movie_play", g(2, rl(&["ret 8"])).this().game());
    t.game("popup_form_set_text", g(6,
        l(&["jmp C_popup_text"])).this().unrecorded().game().callbacks(&["popup_text"]));
    t.game("player_wonder_golden_age", g(0, rl(&["ret"])).this().game());
    // Whether a player can research a tech: 0 or 1 in eax, as the game's
    // gives it, which its callers test whole (the AI's production choice); but in the
    // negotiations' world (marks::city_turn::IMPORTS_MARK_AT) never one it knows (the
    // game's mask of who knows each tech, Game+0x4f4), as the game's check,
    // which the AI's trades of techs end by.
    t.game("player_can_research", g(1, rl(&["and eax, 1", &format!("cmp dword ptr [{:#x}], {:#x}",
        city_turn::IMPORTS_MARK_AT, city_turn::IMPORTS_MARK), "jne 6f", "push edx", "push ebx",
        "mov edx, dword ptr [esp+0xc]", "cmp edx, dword ptr [{scenario_tech_count}]", "jae 5f",
        "mov ebx, dword ptr [{game}+0x4f4]", "mov ebx, dword ptr [ebx+edx*4]", "push ecx",
        "mov ecx, dword ptr [ecx+0x1c]", "and ecx, 31", "shr ebx, cl", "pop ecx", "test ebx, 1", "jz 5f",
        "xor eax, eax", "5:", "pop ebx", "pop edx", "6:", "ret 4"])).this().game());
    // A tech's flags are read as bytes (players::unlock_technology): the
    // Great Library pushes its flag of the research from a register whose
    // upper bytes are whatever the code left there (edx).
    t.game("mp_unlock_technology", g(5, rl(&["ret 20"])).this().game().bytes(&[2, 3, 4]));
    // A new tech: in the negotiations' world (marks::city_turn::IMPORTS_MARK_AT), the
    // player knows it then (the game's mask of who knows each tech,
    // Game+0x4f4, of a tech of the scenario's), as the game's gives it, which
    // the AI's trades of techs end by.
    t.game("player_unlock_technology", g(4, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", city_turn::IMPORTS_MARK_AT,
        city_turn::IMPORTS_MARK), "jne 6f", "push eax", "push edx", "mov eax, dword ptr [esp+0xc]",
        "cmp eax, dword ptr [{scenario_tech_count}]", "jae 5f", "mov edx, dword ptr [{game}+0x4f4]", "push ecx",
        "mov ecx, dword ptr [ecx+0x1c]", "and ecx, 31", "push ebx", "mov ebx, 1", "shl ebx, cl",
        "or dword ptr [edx+eax*4], ebx", "pop ebx", "pop ecx", "5:", "pop edx", "pop eax", "6:",
        "ret 16"])).this().game().bytes(&[1, 2, 3]));
    t.game("trade_net_recompute_city_connections", g(1, rl(&["ret 4"])).this().game());
    t.game("player_recompute_auto_improvements", g(0, rl(&["ret"])).this().game());
    t.game("player_recompute_gains", g(0, rl(&["ret"])).this().game());
    t.game("player_recompute_economy", g(0, rl(&["ret"])).this().game());
    // Mostly none or one, the counts that a city's capture tells apart, else
    // a larger one, never negative (the AI's value of a nuke divides by one
    // more).
    t.game("city_count_citizens_of_race", g(1, rl(&["test eax, 0x100", "jnz 5f", "and eax, 1", "ret 4", "5:",
        "and eax, 0xffff", "ret 4"])).this().game());
    t.game("city_recompute_cultural_level", g(3, rl(&["ret 12"])).this().game());
    // What a save and a load call (civ3/game/save.cpp): the records'
    // writer and reader, the sizes of the objects' records (a player's is
    // hand-written, whose own tests copy it), the save's size, which is the
    // next result's low byte and 0x40, a size the world's files hold, the
    // screen's, the sound's and the main screen's functions, the Save
    // dialog, and save_game for the dialog's saver. The call log has them
    // with their objects and arguments.
    t.game("serialize_game_data", g(2, rl(&["ret"])).game());
    t.game("scenario_record_size", g(0, rl(&["ret"])).this().game());
    t.game("game_record_size", g(0, rl(&["ret"])).this().game());
    t.game("player_record_size", g(0, rl(&["ret"])).this().game());
    t.game("map_world_record_size", g(0, rl(&["ret"])).this().game());
    t.game("history_record_size", g(0, rl(&["ret"])).this().game());
    t.game("replay_record_size", g(0, rl(&["ret"])).this().game());
    t.game("save_size", g(0, rl(&["ret"])).game());
    t.game("sound_is_playing", g(0, rl(&["ret"])).this().game());
    t.game("sound_fade_out", g(1, rl(&["ret 4"])).this().game());
    t.game("map_music_stop", g(0, rl(&["ret"])).game());
    t.game("initialize_map_music", g(3, rl(&["ret"])).game());
    t.game("main_screen_select_unit", g(2, rl(&["ret 8"])).this().game());
    t.game("main_screen_center_on", g(5, rl(&["ret 20"])).this().game());
    t.game("main_screen_scroll_to", g(4, rl(&["ret 16"])).this().game());
    t.game("message_log_progress", g(2, rl(&["ret 8"])).this().game());
    t.game("units_set_animations", g(0, rl(&["ret"])).game());
    t.game("flush_paint_messages", g(0, rl(&["ret"])).game());
}

fn game_stubs_1_1(t: &mut Tables) {
    // The save dialog (0x0059f9d0) leaves the saves' folder it browsed in
    // temp_str, and where it succeeds (0; its answer, 0 or 1, fitted here
    // before the test) the file chosen in its buffer: "Saves\" and
    // "Saves\Game1.SAV".
    t.game("save_file_dialog", g(2, rl(&["mov dword ptr [{temp_str}], 0x65766153",
        "mov dword ptr [{temp_str}+4], 0x5c73", "and eax, 1", "jnz 3f", "push eax", "mov eax, dword ptr [esp+8]",
        "mov dword ptr [eax], 0x65766153", "mov dword ptr [eax+4], 0x61475c73", "mov dword ptr [eax+8], 0x2e31656d",
        "mov dword ptr [eax+12], 0x564153", "pop eax", "3:", "ret"])).game());
    t.game("save_game", g(3, rl(&["ret"])).game());
    // The Save dialog's and the Load command's (civ3/game/save_dialogs.cpp): the file window's
    // window made over the main screen (file_window_create), which the tests show nothing of;
    // its browser's runs, which answer what the Windows file box's dialogs do (DIALOG_ANSWER, the
    // file chosen or none, gen-files' save_dialogs.rs); a load (load_game), which answers a Load
    // (civ3/include/civ3/game/save.h) and now and then leaves the saved game's search folder
    // empty, as a saved game of no scenario's has it; and the network game's host's sending of
    // the game's setup to its players.
    t.game("file_window_create", g(0, l(&["ret"])).this().game());
    for name in ["file_browser_save", "file_browser_load"] {
        t.game(name, g(0, l(&[&format!("mov eax, dword ptr [{:#x}]", file_dialog::DIALOG_ANSWER), "ret"])).this().game());
    }
    t.game("load_game", g(1, rl(&["test al, 8", "jz 1f", "mov byte ptr [{saved_search_folder}], 0", "1:", "ret"])).game());
    t.game("mp_send_game_setup", g(1, l(&["ret 4"])).this().game());
    // The autosaves' formatters of a date (civ3/game/save.cpp): they add a
    // letter of two (autosaves::DATES) to the path, so that the path is one
    // that the world's files can have: by the parity of the low byte of the
    // date's year (Date+0x68, which the turn sets), or of the result for the
    // current turn's.
    t.game("date_format", g(2, cat(&[&RESULT, &date_format(&["mov eax, dword ptr [esp+16]",
        "mov eax, dword ptr [eax+0x68]", "test al, al", "setnp al"])])).game());
    t.game("date_format_current", g(1, cat(&[&RESULT, &date_format(&["test al, al", "setnp al"])])).game());
    // What the scenario's loader and load sequence call (civ3/game/biq/scenario_file.cpp):
    // the readers of the sections that the loader does not read itself
    // (#160's), which read nothing, so that the loader skips their sections,
    // and the swap of two players, which works on the game's scenario. The
    // call log has them with their objects and arguments.
    for name in ["scenario_read_buildings", "scenario_read_continents", "scenario_read_difficulties", "scenario_read_espionage", "scenario_read_governments", "scenario_read_leaders", "unit_types_read", "scenario_read_civilizations", "scenario_read_rules", "terrains_read", "scenario_read_worker_jobs", "scenario_read_tiles", "scenario_read_units", "scenario_read_world_characteristics", "scenario_read_world_map", "scenario_read_world_sizes", "flavors_read"] {
        t.game(name, g(1, rl(&["ret 4"])).this().game());
    }
    t.game("scenario_swap_players", g(2, rl(&["ret 8"])).this().game());
    // What the readers of the map's sections call (civ3/game/biq/map_sections.cpp),
    // which work on the game's map, its tiles and landmasses: the records'
    // readers, the map's reset of WMAP's fields, its allocation of its tiles,
    // a tile's reader of its BIQ record, whose flags (old_format and an old
    // version) it reads as bytes, and a landmass's constructor, reset and
    // reader and the map's clear, addition and completion of its landmasses.
    // The clear sets the map's largest_sea to -1, as the game's does, which
    // the CONT reader puts back. The call log has them with their objects and
    // arguments.
    t.game("world_characteristics_read", g(1, rl(&["ret 4"])).this().game());
    t.game("world_map_reset", g(0, rl(&["ret"])).this().game());
    t.game("world_map_read", g(1, rl(&["ret 4"])).this().game());
    // The tiles' allocation (civ3/game/map_slots.cpp's allocate_tiles) leaves what the TILE
    // reader then walks: the count's low 16 bits as the map's tile count and that many tiles,
    // or where the count is 0 or an allocation fails no tiles and a count of 0, answering
    // whether it made them; the map's own count keeps its tiles. Its new tiles are the old
    // ones again, whose methods the world's tiles have, in turn: what the reader does with each
    // is a call of the tile's own (the call log's), and the tiles a map holds are never none.
    t.game("map_allocate_tiles", g(1, cat(&[
        &l(&[
            "push ebx", "push esi", "push edi", "mov esi, ecx", "movzx ebx, word ptr [esp+16]",
            "movzx edi, word ptr [esi+0x40]", "mov eax, 1", "cmp ebx, edi", "je 9f", "mov word ptr [esi+0x40], bx",
            "test ebx, ebx", "jz 8f", "lea ecx, [ebx*4]",
        ]),
        &alloc(false),
        &l(&[
            "test eax, eax", "jz 8f", "mov edx, dword ptr [esi+0x148]", "mov dword ptr [esi+0x148], eax",
            "push ebp", "xor ebp, ebp", "xor ecx, ecx", "1:", "cmp ebp, edi", "jb 2f", "xor ebp, ebp", "2:",
            "push dword ptr [edx+ebp*4]", "pop dword ptr [eax+ecx*4]", "inc ebp", "inc ecx", "cmp ecx, ebx", "jb 1b",
            "pop ebp", "mov eax, 1", "jmp 9f",
            "8:", "mov dword ptr [esi+0x148], 0", "mov word ptr [esi+0x40], 0", "xor eax, eax",
            "9:", "pop edi", "pop esi", "pop ebx", "ret 4",
        ]),
    ])).this().game());
    t.game("tile_read_biq", g(3, rl(&["ret 12"])).this().game().bytes(&[1, 2]));
    // The landmass's constructor makes it land of no tiles, which the map's
    // finish and sort read of the array's records it constructs, with its
    // vtables, through which the reorder deletes its array.
    t.game("continent_construct", g(0, l(&["mov dword ptr [ecx], {continent_vtable}",
        "mov dword ptr [ecx+0x1c], {continent_item_vtable}", "mov dword ptr [ecx+0x20], 1",
        "mov dword ptr [ecx+0x24], 0", "mov eax, ecx", "ret"])).this().game());
    t.game("continent_read", g(1, rl(&["ret 4"])).this().game());
    t.game("map_clear_continents", g(0, cat(&[&l(&["mov dword ptr [ecx+0x150], -1"]), &RESULT,
        &l(&["ret"])])).this().game());
    t.game("map_add_continent", g(1, rl(&["ret 4"])).this().game());
    t.game("map_finish_continents", g(0, rl(&["ret"])).this().game());
    // What the scenario's writer calls (civ3/game/biq/scenario_writer.cpp):
    // its section writers, which have tests of their own (thiscall (file)).
    // The call log has them with the scenario and the file.
    for name in ["scenario_write_cities", "scenario_write_colonies", "scenario_write_continents", "scenario_write_game_setup", "scenario_write_leaders", "scenario_write_civilizations", "scenario_write_start_locations", "scenario_write_techs", "scenario_write_terrains", "scenario_write_worker_jobs", "scenario_write_tiles", "scenario_write_units", "scenario_write_world_characteristics", "scenario_write_world_map", "scenario_write_world_sizes"] {
        t.game(name, g(1, rl(&["ret 4"])).this().game());
    }
}

fn game_stubs_1_2(t: &mut Tables) {
    // What the scenario's "BIC " record's write and read call
    // (civ3/game/biq/saved_scenario.cpp): the save of the scenario into the
    // saved game and its load from there, which have tests of their own, and
    // what the load calls, the scenario loader (path, flag, mask, find the
    // folder), which works on the game's scenario. The call log has them with
    // the scenario and their arguments.
    t.game("scenario_save_to_stream", g(1, rl(&["ret 4"])).this().game());
    t.game("scenario_load_from_stream", g(1, rl(&["ret 4"])).this().game());
    t.game("scenario_load", g(4, rl(&["ret 16"])).this().game());
    // What a player's production phase calls (civ3/game/player_production.cpp):
    // the direction toward the sea and its landmass, through the fourth and
    // fifth arguments (0/-1 if absent, directions 1..8 if found), and the others, which
    // work on the game's players, cities, units and screens. The call log has
    // them with their objects and arguments.
    t.game("map_sea_direction", g(5, rl(&["push eax", "and eax, 1", "mov edx, dword ptr [esp+20]", "test edx, edx",
        "jz 72f", "xor ecx, ecx", "test eax, eax", "jz 71f", "mov ecx, dword ptr [esp]", "shr ecx, 8", "and ecx, 7",
        "inc ecx", "71:", "mov dword ptr [edx], ecx", "72:", "mov edx, dword ptr [esp+24]", "test edx, edx", "jz 74f",
        "or ecx, -1", "test eax, eax", "jz 73f", "mov ecx, dword ptr [esp]", "shr ecx, 16", "and ecx, 3", "73:",
        "mov dword ptr [edx], ecx", "74:", "add esp, 4", "ret 20"])).this().game());
    t.game("player_place_barbarian_camp", g(0, rl(&["ret"])).this().game());
    t.game("player_check_contact", g(1, rl(&["ret 4"])).this().game());
    t.game("player_collect_income", g(0, rl(&["ret"])).this().game());
    t.game("player_improvements_maintenance", g(1, rl(&["ret 4"])).this().game());
    t.game("player_units_maintenance", g(1, rl(&["ret 4"])).this().game());
    t.game("player_sell_improvement", g(0, rl(&["ret"])).this().game());
    t.game("player_advance_research", g(0, rl(&["ret"])).this().game());
    t.game("player_update_cities_and_units", g(0, rl(&["ret"])).this().game());
    t.game("player_choose_government", g(0, rl(&["ret"])).this().game());
    t.game("player_war_weariness", g(0, rl(&["ret"])).this().game());
    t.game("culture_add_turn", g(0, rl(&["ret"])).this().game());
    t.game("player_update_war_weariness", g(0, rl(&["ret"])).this().game());
    t.game("player_limit_rates", g(0, rl(&["ret"])).this().game());
    t.game("palace_add_levels", g(1, rl(&["ret 4"])).this().game());
    t.game("palace_can_upgrade", g(0, rl(&["ret"])).this().game());
    t.game("palace_upgrade", g(0, rl(&["ret"])).this().game());
    t.game("palace_view_show", g(1, rl(&["ret 4"])).this().game());
    // Membership is the game's bit of this player's id. A random bool
    // invents active players beyond the world's and makes callers read
    // their fields, which a real game's membership check skips.
    t.game("player_in_game", g(0, l(&["mov ecx, dword ptr [ecx+0x1c]", "mov eax, 1", "shl eax, cl",
        "and eax, dword ptr [{game}+0x68]", "neg eax", "sbb eax, eax", "neg eax", "ret"])).this().game());
    t.game("player_cities_gold", g(0, rl(&["ret"])).this().game());
    t.game("player_cities_corruption", g(0, rl(&["ret"])).this().game());
    t.game("player_gold_paid", g(0, rl(&["ret"])).this().game());
    // And what its government calls (#195): its government set, a golden
    // age, two of the popup's members' destructors, the network's
    // revolution, the rest of a unit's military test, the owner of a military
    // unit at a tile (-16 to 15, which the war weariness indexes the players'
    // wars by), a city's upkeep and an airbase's airlift cleared. (The turns
    // of anarchy run: they draw from the game's random numbers.)
    t.game("player_set_government", g(1, rl(&["ret 4"])).this().game());
    t.game("player_start_golden_age", g(0, rl(&["ret"])).this().game());
    t.game("popup_choices_destruct", g(0, rl(&["ret"])).this().game());
    t.game("mp_start_revolution", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_has_military_ability", g(0, rl(&["ret"])).this().game());
    t.game("map_military_owner_at", g(4, rl(&["movsx eax, al", "sar eax, 3", "ret"])).game());
    t.game("city_do_upkeep", g(0, rl(&["ret"])).this().game());
    t.game("airbase_reset_airlift", g(0, rl(&["ret"])).this().game());
    // And what the world's turn calls (#196): a city's turn of the plague
    // and its end there, a resource's running out (its flag pushed as a
    // byte's setcc leaves it), the city screen, and the check of a
    // resource's new site. A city's catching the plague runs: its turn reads
    // the infection it sets.
    t.game("city_plague_turn", g(0, rl(&["ret"])).this().game());
    t.game("city_plague_end", g(0, rl(&["ret"])).this().game());
    t.game("map_resource_runs_out", g(3, rl(&["ret 12"])).this().game().bytes(&[2]));
}

fn game_stubs_1_3(t: &mut Tables) {
    t.game("city_form_show", g(2, rl(&["ret 8"])).this().game());
    t.game("map_resource_site_ok", g(4, rl(&["ret 16"])).this().game());
    // And the climate's: a tile's effect started and stopped, a lava flow,
    // a terrain's name, and the lava vector's resize (whose insert the
    // tester cannot copy) and range error. The resize fills the pairs it
    // adds with the value its second argument points to, or cuts the
    // vector, within the storage the world gives it (the replay's city
    // tiles with room for what a turn adds); a resize past the storage,
    // which would allocate, leaves it as it is (the climate's lava, which
    // the world has at its size already or not at all).
    t.game("lava_resize", g(2, rl(&["push eax", "push ebx", "push esi", "push edi",
        "mov esi, dword ptr [ecx+4]", "mov eax, dword ptr [esp+0x14]", "lea edx, [esi+eax*8]",
        "cmp edx, dword ptr [ecx+0xc]", "ja 4f",
        "mov edi, dword ptr [ecx+8]", "mov ebx, dword ptr [esp+0x18]", "2:", "cmp edi, edx", "jae 3f",
        "mov eax, dword ptr [ebx]", "mov dword ptr [edi], eax", "mov eax, dword ptr [ebx+4]",
        "mov dword ptr [edi+4], eax", "add edi, 8", "jmp 2b", "3:",
        "mov dword ptr [ecx+8], edx", "4:", "pop edi", "pop esi", "pop ebx", "pop eax", "ret 8"])).this().game());
    // The lava's range error, which throws an out_of_range that the game
    // never catches: the stub ends the state.
    t.game("lava_out_of_range", g(0, ends_state()).this().game());
    // And the turn loop's (#197): a player's units' animations reset and
    // fortified, its start of turn and slot 0x3c's, the main screen's person
    // (a byte's result) and units, the units' orders, the message pump, the
    // AIs' diplomacy, the history book, the power ranking, the scores, the
    // history's turn, the units' art and the interface; and the hand-written
    // production phase, world's turn, units' start of turn and dates.
    t.game("player_reset_unit_animations", g(1, rl(&["ret"])).game());
    t.game("player_fortify_unit_animations", g(1, rl(&["ret"])).game());
    t.game("player_begin_turn", g(0, rl(&["ret"])).this().game());
    t.game("player_review_units", g(0, rl(&["ret"])).this().game());
    // What the review of a player's units calls: the network's state and
    // wake of a unit, the type its city would upgrade it to, and a city's
    // connection to the capital.
    t.game("mp_unit_set_state", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_unit_wake", g(1, rl(&["ret 4"])).this().game());
    t.game("city_reaches_capital", g(0, rl(&["ret"])).this().game());
    // What the start of an AI's turn calls: its warning, threat, war, demand
    // and meeting, the embargo that fills a meeting's deals (its peace, tribute,
    // pact and alliance run), and the hotseat queue's contact and deal. The
    // embargo's flags are bytes (its callees' chars), which the original pushes
    // from sete over is_multiplayer's eax.
    t.game("player_ai_warn_intruder", g(1, rl(&["ret 4"])).this().game());
    t.game("player_ai_threaten_intruder", g(1, rl(&["ret 4"])).this().game());
    t.game("player_ai_choose_war", g(0, rl(&["ret"])).this().game());
    t.game("player_ai_propose_trade", g(2, rl(&["ret 8"])).this().game());
    t.game("player_ai_would_meet_with", g(1, rl(&["ret 4"])).this().game());
    t.game("player_ai_offer_embargo", g(6, rl(&["ret 24"])).this().game().bytes(&[3, 4]));
    t.game("player_queue_ai_contact", g(2, rl(&["ret 8"])).this().game());
    t.game("player_queue_ai_deal", g(8, rl(&["ret 32"])).this().game());
    t.game("main_screen_player_sits_out", g(1, rl(&["ret 4"])).this().game());
    t.game("main_screen_skip_units", g(1, rl(&["ret 4"])).this().game());
    t.game("player_run_unit_orders", g(1, rl(&["ret 4"])).this().game());
    t.game("pump_messages", g(0, rl(&["ret"])).game());
    t.game("game_ai_diplomacy", g(0, rl(&["ret"])).this().game());
    t.game("history_book_show", g(0, rl(&["ret"])).this().game());
    t.game("game_power_ranking", g(0, rl(&["ret"])).this().game());
    t.game("player_has_wonder", g(1, rl(&["ret 4"])).this().game());
    t.game("game_update_score_averages", g(0, rl(&["ret"])).this().game());
    t.game("history_record_turn", g(0, rl(&["ret"])).this().game());
    t.game("unit_art_refresh", g(0, rl(&["ret"])).this().game());
    t.game("deferred_deletions_flush", g(0, rl(&["ret"])).game());
    t.game("player_do_production_phase", g(0, rl(&["ret"])).this().game());
    t.game("world_plague", g(0, rl(&["ret"])).game());
    t.game("world_climate", g(0, rl(&["ret"])).game());
    t.game("world_resource_upkeep", g(0, rl(&["ret"])).game());
}

fn game_stubs_1_4(t: &mut Tables) {
    t.game("world_mark_culture_leaders", g(0, rl(&["ret"])).game());
    t.game("history_years_since", g(0, rl(&["ret"])).this().game());
    t.game("player_begin_unit_turns", g(0, rl(&["ret"])).this().game());
    t.game("unit_start_turn", g(0, rl(&["ret"])).this().game());
    // And the people's turns' and the game loop's (#197): the windows, the
    // password popups' text and field, the diplomacy, the victory and the
    // vote, the person's turn, the starts and ends, and the hand-written
    // autosave, save dialog, people's turns and turn between players'. A
    // game's start pushes its flag as setne leaves it.
    t.game("form_clear", g(1, rl(&["ret 4"])).this().game());
    t.game("window_open", g(1, rl(&["ret 4"])).this().game());
    t.game("main_gui_close", g(1, rl(&["ret 4"])).this().game());
    t.game("animator_end_messages", g(0, rl(&["ret"])).this().game());
    t.game("player_civ_formal_name", g(0, player_name(2, 'F', 0)).this().game());
    t.game("popup_add_text", g(2, rl(&["ret 8"])).this().game());
    t.game("text_field_init", g(3, rl(&["ret 12"])).this().game());
    t.game("map_view_update", g(0, rl(&["ret"])).this().game());
    t.game("player_ai_greet", g(1, rl(&["ret 4"])).this().game());
    t.game("player_ai_propose", g(1, rl(&["ret 4"])).this().game());
    // Its flags (no audience, a meeting, their proposal) are bytes, which its callers push in registers of
    // other upper bytes: the log has their low bytes.
    t.game("diplomacy_form_do_diplomacy", g(8, rl(&["ret 32"])).this().game().bytes(&[3, 4, 5]));
    // What the AI's negotiations call beyond the value of a deal's (#206):
    // the network's messages of a relation and of a deal's item ended, the
    // resources two players trade both ways, the difficulty's margin of a
    // trade, the scenario's alliances and the AI's makeweight of gold.
    t.game("mp_send_relation", g(4, rl(&["ret 16"])).this().game());
    t.game("mp_send_end_deal_item", g(5, rl(&["ret 20"])).this().game());
    t.game("player_exchanges_resource_with", g(1, rl(&["ret 4"])).this().game());
    // What espionage calls (#209, civ3/game/espionage_missions.cpp): the network's
    // mission sent to the host, the culture opinion of two players' cultures
    // (one of the world's first four CULT records), the AI's cities to spread
    // propaganda in and sabotage, and the nine missions' outcomes (#210).
    t.game("mp_send_espionage", g(6, rl(&["ret 24"])).this().game());
    t.game("culture_opinion", g(2, rl(&["and eax, 3", "ret 8"])).this().game());
    t.game("player_ai_propaganda_target", g(1, cat(&[&RESULT, &AI_SPY_TARGET])).this().game());
    t.game("player_ai_sabotage_target", g(1, cat(&[&RESULT, &AI_SPY_TARGET])).this().game());
    t.game("espionage_establish_embassy", g(0, rl(&["ret"])).this().game());
    t.game("espionage_investigate_city", g(0, rl(&["ret"])).this().game());
    t.game("espionage_steal_tech", g(0, rl(&["ret"])).this().game());
    t.game("espionage_steal_world_map", g(0, rl(&["ret"])).this().game());
    t.game("espionage_plant_spy", g(0, rl(&["ret"])).this().game());
    t.game("espionage_steal_plans", g(0, rl(&["ret"])).this().game());
    t.game("espionage_spread_propaganda", g(0, rl(&["ret"])).this().game());
    t.game("espionage_sabotage_production", g(0, rl(&["ret"])).this().game());
    t.game("espionage_expose_spy", g(0, rl(&["ret"])).this().game());
    // And what the outcomes call (#210): a player's map revealed to another,
    // a city's happiness recomputed, and the AI's tech of another's it values
    // most.
    t.game("player_reveal_map", g(2, rl(&["ret 8"])).this().game());
    t.game("city_recompute_happiness", g(0, rl(&["ret"])).this().game());
    t.game("player_best_tech_from", g(1, rl(&["ret 4"])).this().game());
    // And what the settlers call (#214): an escort let go, a transport
    // looked for, the wait for escorts, a city founded and joined, the unit
    // disbanded and loaded.
    t.game("unit_set_escortee", g(1, rl(&["ret 4"])).this().game());
    // A transport is none or a unit of the moves' world (marks::unit_move::TRANSPORT),
    // as the queue's bit 0 says.
    t.game("unit_find_transport", g(2, cat(&[&RESULT, &l(&["test al, 1", "mov eax, 0", "jnz 5f"]),
        &world_object(unit_move::TRANSPORT), &l(&["5:", "ret 8"])])).this().game());
    t.game("unit_ai_wait_for_escorts", g(0, rl(&["ret"])).this().game());
    // A city founded: none, or the world's (HUT_CITY), as the queue's bit 0
    // says.
    t.game("unit_found_city", g(2, cat(&[&RESULT, &l(&["test al, 1", "mov eax, 0", "jnz 5f"]),
        &world_object(unit_move::HUT_CITY), &l(&["5:", "ret 8"])])).this().game());
    t.game("unit_join_city", g(1, rl(&["ret 4"])).this().game());
}

fn game_stubs_1_5(t: &mut Tables) {
    t.game("unit_load", g(1, rl(&["ret 4"])).this().game());
    // Whether a site is clear of another's claim, which walks the unit list
    // on each of the map's tiles of the settlers' scan.
    t.game("unit_site_unclaimed", g(2, rl(&["ret 8"])).this().game());
    // The map's yields of a tile for a city, which read the city's buildings
    // and citizens that the moves' world lacks (the workers' choice of a
    // tile, #215).
    t.game("map_food_yield_at", g(6, rl(&["ret 24"])).this().game());
    t.game("map_shield_yield_at", g(6, rl(&["ret 24"])).this().game());
    t.game("map_commerce_yield_at", g(6, rl(&["ret 24"])).this().game());
    // The optimal number of cities, whose rules the moves' world lacks: 1
    // to 32, as the game's is at least 1 (players::optimal_city_count) and a
    // city's corruption divides by it.
    t.game("player_optimal_city_count", g(0, rl(&["and eax, 0x1f", "inc eax", "ret"])).this().game());
    // A unit's attack on a tile, which reaches the battle and the network
    // (the AI's units, #217), its wait in a state, and the move functions
    // of the AI's strategies that the dispatcher calls (each its own test's).
    t.game("unit_attack_tile", g(3, rl(&["ret 12"])).this().game());
    t.game("unit_take_order", g(1, rl(&["ret 4"])).this().game());
    // The escort's searches for a city and a victory location, whose paths
    // the moves' world drives where the copies and the hand-written moves
    // part (each its own test's).
    t.game("unit_ai_seek_city", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_ai_seek_victory_location", g(2, rl(&["ret 8"])).this().game());
    // The dispatcher reads whether the unit has hit points left after each
    // (units::ai_dispatch's alive, civ3/game/ai_units.cpp): its damage, by the
    // queue, as the move leaves it (unit_damage_after).
    t.game("unit_ai_barbarian", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_offence", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_defence", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_move_artillery", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_explore", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_army", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_cruise_missile", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_air_bombard", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_air_defence", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_naval_power", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_air_transport", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_naval_transport", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_carrier", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_move_leader", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_nuke", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_icbm", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_naval_missile", g(0, unit_damage_after(false)).this().game());
    t.game("unit_ai_king", g(0, unit_damage_after(false)).this().game());
    t.game("unit_sacrifice", g(0, unit_damage_after(true)).this().game());
    // The turns a player's research takes, whose techs' costs the moves'
    // world leaves to chance (the AI's production choice, #216).
    // The turns to research a tech, as player_research_turns gives them: none
    // (0) for no tech (-1), else one at least, or 9999 where the player has
    // no science, by the result.
    t.game("player_research_turns", g(2, rl(&["cmp dword ptr [esp+4], -1", "jne 3f", "xor eax, eax", "ret 8", "3:",
        "push edx", "push ecx", "xor edx, edx", "mov ecx, 50", "div ecx", "lea eax, [edx+1]", "cmp edx, 49", "jne 4f",
        "mov eax, 9999", "4:", "pop ecx", "pop edx", "ret 8"])).this().game());
    // A city's draft, whether it may draft and its rush of its order, which
    // tell the player on screen and play sounds (the AI city's turn, #216).
    t.game("city_can_draft", g(1, rl(&["ret 4"])).this().game());
    t.game("city_draft", g(0, rl(&["ret"])).this().game());
    t.game("city_hurry", g(1, rl(&["ret 4"])).this().game());
    t.game("game_ai_trade_margin", g(0, rl(&["ret"])).this().game());
    t.game("game_setup_has_alliances", g(0, rl(&["ret"])).this().game());
    // The gold another adds toward a deal's value (civ3/game/ai_diplomacy.cpp's ai_add_gold),
    // whose `gold` and `have` its callers read next. Nothing where a pointer is null or the value
    // is had; else as the queue's low two bits say: nothing (the other has none to give), a part
    // of what is short (all it has, 1 or more), or as much as is asked: what is short, for a
    // rounded sum a turn the least whose nine tenths make it up (the ask's loop), rounded up to
    // tens past 25 with `round`. Without `round`, a sum past 20 is rounded down to tens. `have`
    // goes up by it, or by nine tenths of it for a rounded sum a turn.
    t.game("player_ai_add_gold", g(6, cat(&[
        &l(&[
            "push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+20]", "test esi, esi", "jz 9f",
            "mov edi, dword ptr [esp+24]", "test edi, edi", "jz 9f", "mov ebx, dword ptr [esp+28]", "test ebx, ebx", "jz 9f",
            "mov ebx, dword ptr [ebx]", "cmp dword ptr [edi], ebx", "jge 9f", "sub ebx, dword ptr [edi]",
        ]),
        &RESULT,
        &l(&[
            "test al, 3", "jz 9f", "test al, 2", "jnz 6f",
            // A part: 1 to what is short.
            "shr eax, 2", "xor edx, edx", "div ebx", "lea eax, [edx+1]", "jmp 7f",
            // All that is asked.
            "6:", "mov eax, ebx", "cmp byte ptr [esp+32], 0", "je 7f", "cmp byte ptr [esp+36], 0", "je 8f",
            "imul eax, ebx, 10", "add eax, 8", "xor edx, edx", "mov ecx, 9", "div ecx",
            "8:", "cmp eax, 0x19", "jle 7f", "push eax", "xor edx, edx", "mov ecx, 10", "div ecx", "pop eax", "test edx, edx",
            "jz 7f", "add eax, 10", "sub eax, edx",
            "7:", "cmp byte ptr [esp+32], 0", "jne 3f", "cmp eax, 20", "jle 4f", "push eax", "xor edx, edx", "mov ecx, 10",
            "div ecx", "pop eax", "sub eax, edx",
            "4:", "mov dword ptr [esi], eax", "add dword ptr [edi], eax", "jmp 9f",
            "3:", "mov dword ptr [esi], eax", "cmp byte ptr [esp+36], 0", "jne 5f", "add dword ptr [edi], eax", "jmp 9f",
            "5:", "imul eax, eax, 9", "cdq", "mov ecx, 10", "idiv ecx", "add dword ptr [edi], eax",
            "9:", "pop edi", "pop esi", "pop ebx", "ret 24",
        ]),
    ])).this().game());
    t.game("game_check_victory", g(1, rl(&["ret"])).game());
    t.game("game_united_nations_vote", g(1, rl(&["ret"])).game());
    t.game("main_screen_end_human_turn", g(0, rl(&["ret"])).this().game());
    t.game("main_screen_new_game", g(0, rl(&["ret"])).this().game());
}

fn game_stubs_1_6(t: &mut Tables) {
    t.game("game_prepare_start", g(0, rl(&["ret"])).game());
    t.game("game_prepare_screens", g(0, rl(&["ret"])).game());
    t.game("game_start", g(1, rl(&["ret"])).game().bytes(&[0]));
    t.game("main_screen_start_turns", g(0, rl(&["ret"])).this().game());
    t.game("map_view_lay_out", g(3, rl(&["ret 12"])).this().game());
    t.game("history_book_start", g(0, rl(&["ret"])).this().game());
    t.game("main_gui_start", g(0, rl(&["ret"])).this().game());
    t.game("map_place_scenario_things", g(0, rl(&["ret"])).this().game());
    t.game("main_screen_debug_start", g(0, rl(&["ret"])).this().game());
    t.game("window_shown", g(0, rl(&["ret"])).this().game());
    t.game("form_reset", g(0, rl(&["ret"])).this().game());
    t.game("input_pause", g(0, rl(&["ret"])).game());
    t.game("input_resume", g(0, rl(&["ret"])).game());
    t.game("game_start_single", g(0, rl(&["ret"])).game());
    t.game("timer_set", g(4, rl(&["ret 16"])).this().game());
    t.game("mp_run_game", g(0, rl(&["ret"])).this().game());
    t.game("mp_host_end", g(0, rl(&["ret"])).this().game());
    // The messages' pump, which where the main menu's mark is moves the mouse or picks an item
    // (marks::main_menu).
    {
        use crate::marks::main_menu::{MENU_CHOICE_AT, MENU_MAGIC, MENU_MARK, MENU_MOUSE_AT};
        t.game("pump_messages_idle", g(0, rl(&["push edx", &format!("mov edx, dword ptr [{MENU_MARK:#x}]"),
            &format!("sub edx, {MENU_MAGIC:#x}"), "cmp edx, 8", "ja 9f", "test edx, edx", "jnz 1f",
            &format!("mov edx, dword ptr [{MENU_CHOICE_AT:#x}]"), "mov dword ptr [edx], 0", "jmp 9f", "1:",
            &format!("dec dword ptr [{MENU_MARK:#x}]"), &format!("mov edx, dword ptr [{MENU_MOUSE_AT:#x}]"),
            "xor dword ptr [edx], 0x20", "9:", "pop edx", "ret"])).game());
    }
    t.game("window_close", g(0, rl(&["ret"])).this().game());
    // A production order's text (city_form_order_text, 0x00424c50, thiscall (id, other, type)): the
    // game makes it of the order's name and turns, apart at a `|`, and gives a copy of the heap, or none
    // where the copy's allocation fails (as a few of the queue's results have it); here a text of its
    // own (consts::ORDER_TEXT), of the id's and the result's digits about the `|`.
    t.game("city_form_order_text", g(3, rl(&[
        "test al, 0x1f", "jnz 1f", "xor eax, eax", "ret 12", "1:", "push edx", "mov edx, eax", "and edx, 7", "add edx, 0x30",
        &format!("mov byte ptr [{:#x}], dl", ORDER_TEXT + 3), "mov edx, dword ptr [esp+8]", "and edx, 7", "add edx, 0x30",
        &format!("mov byte ptr [{:#x}], dl", ORDER_TEXT + 1), &format!("mov byte ptr [{ORDER_TEXT:#x}], 0x4f"),
        &format!("mov byte ptr [{:#x}], 0x7c", ORDER_TEXT + 2), &format!("mov byte ptr [{:#x}], 0", ORDER_TEXT + 4),
        "pop edx", &format!("mov eax, {ORDER_TEXT:#x}"), "ret 12",
    ])).this().game().returns(answers::pointer("the order's text, a copy of the heap, or none where its allocation fails", true)));
    t.game("sound_stop", g(0, rl(&["ret"])).game());
    t.game("game_reset", g(0, rl(&["ret"])).game());
    t.game("game_cleanup", g(0, rl(&["ret"])).game());
    t.game("autosave", g(0, rl(&["ret"])).game());
    t.game("save_game_dialog", g(0, rl(&["ret"])).game());
    // The people's turns, which end when a person ends the turn (the human
    // turn's flag cleared) or quits (the game's quit flag, by the result's
    // low bit), as the game loop waits for.
    t.game("game_people_turns", g(0, rl(&["mov byte ptr [{loading}], 0", "test al, 1", "jz 5f",
        "mov dword ptr [{quit_game}], 1", "5:", "ret"])).game());
    t.game("perform_interturn", g(0, rl(&["ret"])).game());
    // And a barbarian camp's site.
    t.game("map_camp_site_ok", g(2, rl(&["ret 8"])).this().game());
    t.game("tile_start_effect", g(5, rl(&["ret 20"])).this().game());
    t.game("tile_stop_effect", g(0, rl(&["ret"])).this().game());
    t.game("volcano_lava", g(2, rl(&["ret"])).game());
    // A terrain's name: the record's, at 0xc (biq/terrain.h), as the game's
    // gives it.
    // A TERR record's name, all that the function does (civ3/game/biq/terrain.cpp).
    t.game("terrain_name", g(0, rl(&["lea eax, [ecx+0xc]", "ret"])).this().game());
    // And what its research calls: the next research, a person's on a popup,
    // and the network's message of it.
    t.game("player_choose_research", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_send_research", g(1, rl(&["ret 4"])).this().game());
    // And what a person's choice of research calls: the era's name, the
    // popup's objects on its frame and their texts and pictures, the
    // civilopedia's tech of a link and the advisors' screens. (The AI's
    // suggestion runs: it asks the player's tech_value, whose callback makes
    // the noise's draws, helpers.rs's tech_value.)
    t.game("scenario_researcher_name", g(1, rl(&["ret 4"])).this().game());
    // Its constructor empties its list, which the stubs of its items count on.
    t.game("context_menu_construct", g(0, rl(&["mov dword ptr [ecx+0x2184], 0", "ret"])).this().game());
    t.game("context_menu_make_window", g(1, rl(&["ret 4"])).this().game());
    t.game("context_menu_destruct", g(0, rl(&["ret"])).this().game());
    t.game("sprite_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game());
    // The picker's selection (its +0x1c), as the game's constructor and
    // select set it: none (-1) at first, then the item selected but -1.
    t.game("picker_construct", g(0, rl(&["mov dword ptr [ecx+0x1c], -1", "ret"])).this().game());
}

pub(crate) fn game_stubs_1(t: &mut Tables) {
    game_stubs_1_0(t);
    game_stubs_1_1(t);
    game_stubs_1_2(t);
    game_stubs_1_3(t);
    game_stubs_1_4(t);
    game_stubs_1_5(t);
    game_stubs_1_6(t);
}

// The damage of the unit (`this`) after an AI's move or its sacrifice: from what
// it had up to its full hit points, the most a battle leaves it, which its death
// sets (units::despawn, civ3/game/unit_life.cpp); a sacrifice only refuses or
// despawns it. Full is its experience level's base hit points and its type's
// bonus, at least 1 (units::max_hit_points). An army's (ability 0x12), whose full
// is its units' sum, and a damage outside that range stay as they were, as a move
// that does nothing leaves them.
fn unit_damage_after(sacrifice: bool) -> Vec<String> {
    let mut body = l(&["push ebx", "push esi"]);
    body.extend(RESULT.iter().cloned());
    body.extend(l(&[
        "mov esi, dword ptr [ecx+0x40]", "imul esi, esi, 0x138", "add esi, dword ptr [{scenario_unit_types}]",
        "test dword ptr [esi+0x88], 0x40000", "jnz 9f", "mov ebx, dword ptr [esi+0xa4]",
        "mov esi, dword ptr [ecx+0x44]", "imul esi, esi, 0x2c", "add esi, dword ptr [{scenario_experience}]",
        "add ebx, dword ptr [esi+0x24]", "cmp ebx, 1", "jge 1f", "mov ebx, 1", "1:",
        "mov esi, dword ptr [ecx+0x4c]", "test esi, esi", "js 9f", "cmp esi, ebx", "jg 9f",
    ]));
    if sacrifice {
        body.extend(l(&["test al, 1", "jz 9f", "mov dword ptr [ecx+0x4c], ebx"]));
    } else {
        body.extend(l(&[
            "sub ebx, esi", "inc ebx", "push edx", "xor edx, edx", "div ebx", "add esi, edx", "pop edx",
            "mov dword ptr [ecx+0x4c], esi",
        ]));
    }
    body.extend(l(&["9:", "pop esi", "pop ebx", "ret"]));
    body
}
