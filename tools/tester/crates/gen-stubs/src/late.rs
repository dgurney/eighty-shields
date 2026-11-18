//! The stubs and entries added after the game stubs' tables, up to the answers'
//! application, in the tables' fixed order.

use crate::answers;
use crate::consts::*;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;

/// (entry, name, stack arguments, thiscall, arguments recorded by their low byte).
pub const STRIKE_STUBS: &[(i64, &str, i64, bool, &[i64])] = &[
    (0x005c0e20, "unit_prepare_bombard", 2, true, &[]),
    (0x005c1210, "unit_bombard_direction", 2, true, &[]),
    (0x005b3d10, "unit_nuke", 2, true, &[]),
    (0x005b4bb0, "unit_cruise_missile", 2, true, &[]),
    (0x005c8b30, "unit_animate_cruise_missile", 2, true, &[]),
    (0x00474a90, "mp_send_missile_tile", 3, true, &[]),
    (0x00474b60, "mp_send_missile_bombard", 2, true, &[]),
    (0x00474d10, "mp_send_air_bombard", 4, true, &[]),
    (0x004a2b40, "fighter_missile_bombard", 2, true, &[]),
    (0x004a3320, "fighter_special_bombard", 2, true, &[]),
    (0x004a3a70, "fighter_bombard_tile", 4, true, &[]),
    (0x004c0dc0, "city_takes_special_bombard", 0, true, &[]),
    (0x0052c850, "path_finder_tile_defended", 4, false, &[2, 3]),
    (0x005b3bb0, "unit_prepare_nuke", 2, true, &[]),
    (0x005b4070, "unit_nuke_blast", 3, true, &[]),
    (0x005b4a00, "unit_nuke_intercepted", 4, true, &[]),
    (0x005c92f0, "unit_animate_nuke_launch", 0, true, &[]),
    (0x005c9460, "unit_animate_nuke_blast", 2, true, &[]),
    (0x005c98d0, "unit_animate_sdi", 2, true, &[]),
    (0x00474990, "mp_send_nuke", 6, true, &[]),
    (0x004b3290, "city_has_unprotected_improvement", 1, true, &[]),
    (0x0055b1a0, "sight_reveal_tile", 2, true, &[]),
    (0x00475940, "mp_send_unit_experience", 2, true, &[]),
    (0x00475a60, "mp_send_unit_status", 2, true, &[]),
    (0x004da770, "main_screen_name_unit", 2, true, &[1]),
    (0x004023a0, "animation_destruct", 0, true, &[]),
    (0x00403c70, "animation_complete", 0, true, &[]),
    (0x004059b0, "animation_play_sound", 2, true, &[]),
    (0x005c7e90, "unit_update_strike_sight", 2, true, &[]),
    (0x0055ad90, "sight_see_by_units", 2, true, &[]),
    (0x00440b60, "player_roll_to_declare_war", 1, true, &[]),
];
pub const SCENARIO_STUBS: &[(i64, &str, i64, bool)] = &[
    (0x00558650, "message_log_begin_progress", 3, true),
    (0x005f3ea0, "map_alloc_resource_counts", 0, true),
    (0x005d3100, "map_mark_chokepoints", 0, true),
    (0x0056d030, "request_redraw", 0, false),
    (0x00538750, "game_resize_continents", 1, true),
    (0x0057f210, "trade_net_set_up", 0, true),
    (0x00578a00, "map_view_redraw_tiles", 1, true),
    (0x00566a20, "player_add_colony", 4, true),
    (0x005d90e0, "map_add_victory_location", 3, true),
    (0x005eeee0, "map_place_start_locations", 5, true),
    (0x005d1980, "map_place_scenario_start_locations", 2, true),
    (0x005d21e0, "map_place_scenario_camps", 0, true),
    (0x005d2370, "map_place_scenario_colonies", 0, true),
    (0x005d24b0, "map_place_scenario_colony", 2, true),
    (0x005d25f0, "map_place_scenario_cities", 0, true),
    (0x005d2b20, "map_place_scenario_city", 3, true),
    (0x005d2cc0, "map_place_scenario_units", 0, true),
    (0x005d2e40, "map_place_scenario_unit", 2, true),
    (0x0055f990, "player_place_camp_units", 3, true),
];
pub const VICTORY_STUBS: &[(i64, &str, i64)] = &[
    (0x004e2820, "main_screen_victory_movie", 1),
    (0x0046e3c0, "mp_un_election", 0),
    (0x00475ec0, "mp_request_end", 0),
    (0x004015d0, "name_list_clear", 0),
    (0x004010a0, "name_list_base_destruct", 0),
    (0x0060a030, "button_destruct_members", 0),
    (0x0060aee0, "button_base_destruct", 0),
    (0x0061f540, "text_field_form_destruct", 0),
    (0x00614630, "choice_grid_destruct", 0),
    (0x0061df10, "check_box_form_part_destruct", 0),
    (0x0061c8d0, "radio_list_reset", 0),
    (0x00615e20, "list_box_destruct", 0),
];
pub const NEW_GAME_STUBS: &[(i64, &str, i64, bool, &[i64])] = &[
    (0x005f1f50, "map_finalize_settings", 0, true, &[]),
    (0x005eceb0, "map_make_land", 0, true, &[]),
    (0x005ed440, "map_separate_continents", 0, true, &[]),
    (0x005eeb00, "map_make_coasts", 0, true, &[]),
    (0x005edb70, "map_make_hills", 0, true, &[]),
    (0x005eddb0, "map_make_regions", 0, true, &[]),
    (0x005f1480, "map_make_climate", 0, true, &[]),
    (0x005ed5d0, "map_make_lakes", 0, true, &[]),
    (0x005f07d0, "map_make_rivers", 0, true, &[]),
    (0x005f22a0, "map_place_resources", 1, true, &[]),
    (0x005f21b0, "map_place_huts", 1, true, &[]),
    (0x005f2090, "map_add_bonus_grassland", 1, true, &[]),
    (0x005eb580, "map_generate", 3, true, &[1]),
    (0x004c9220, "id_list_clear", 1, true, &[]),
    (0x004dbf40, "main_screen_reset_units", 0, true, &[]),
    (0x0057b540, "palace_view_reset", 0, true, &[]),
    (0x00542020, "history_clear", 0, true, &[]),
    (0x00538880, "game_reset_wonder_arrays", 0, true, &[]),
    (0x005387f0, "game_reset_tech_array", 0, true, &[]),
    (0x00539040, "game_reset_building_arrays", 0, true, &[]),
    (0x005dee10, "prefs_read_fdt", 0, false, &[]),
    (0x00599ef0, "scenario_set_up_leaders", 0, true, &[]),
    (0x00539290, "game_has_setup_kind", 1, true, &[]),
    (0x005e2380, "game_setup_is_playable", 1, true, &[]),
    (0x005d8a90, "map_prepare_generation", 0, true, &[]),
    (0x00581380, "player_setup_screen_construct", 0, true, &[]),
    (0x005816d0, "player_setup_screen_run", 4, true, &[3]),
    (0x00581510, "player_setup_screen_destruct", 0, true, &[]),
    (0x005d16f0, "map_generate_world", 2, true, &[]),
    (0x005d1840, "map_set_up_scenario", 2, true, &[]),
    (0x00587090, "prefs_write_setup", 0, false, &[]),
    (0x005a0050, "game_start_players", 50, false, &[49]),
    (0x00593ac0, "remove_autosaves", 0, false, &[]),
    (0x00567c80, "player_start", 1, true, &[]),
];
pub const END_STUBS: &[(i64, &str, i64, bool)] = &[
    (0x0049ff90, "close_popups", 1, false),
    (0x00620760, "timer_stop", 0, true),
    (0x005fa6e0, "sound_play", 0, true),
    (0x005df030, "date_units_at_turn", 1, true),
    (0x005ce750, "victory_screen_show", 2, true),
    (0x0058c7d0, "replay_screen_show", 0, true),
    (0x004fd030, "demographics_show", 0, true),
    (0x00545eb0, "victory_status_show", 0, true),
    (0x00589610, "rank_view_show", 0, true),
    (0x00540710, "high_scores_write", 2, true),
    (0x0053fb80, "hall_of_fame_show", 0, true),
    (0x004a97a0, "campaign_record_add", 7, true),
    (0x004a96c0, "campaign_record_all_won", 0, true),
    (0x004aa190, "campaign_screen_show", 1, true),
];
pub const UI_STUBS: &[(i64, &str, i64, bool)] = &[
    // A city's citizens' changes and the yields they recompute, which work on the city, its tiles and
    // its owner (city_citizens.cpp's callees, and city_toggle_tile for the screen's click).
    (0x004bb950, "city_toggle_tile", 1, true),
    // The menu of a unit in the city, which the right click opens on the row under the pointer.
    (0x00422440, "city_form_unit_menu", 3, true),
    (0x004bace0, "city_make_specialist", 2, true),
    (0x004c2740, "city_set_tile_worked", 2, true),
    (0x004bb6f0, "city_start_working_tile", 1, true),
    (0x004b05d0, "city_recompute_production", 0, true),
    (0x004b07c0, "city_recompute_commerce", 0, true),
    (0x00472340, "mp_send_specialist_type", 3, true),
    (0x0060ad90, "control_construct", 0, true),
    (0x00602030, "window_create", 9, true),
    (0x00619150, "popup_choices_construct", 1, true),
    (0x0060c840, "choice_list_add", 2, true),
    (0x0061b0c0, "context_menu_measure", 1, true),
    (0x0061a330, "context_menu_check", 1, true),
    (0x0061a380, "context_menu_set_state", 2, true),
    (0x00602450, "window_resize", 4, true),
    (0x00604dc0, "window_move", 2, true),
    (0x0062c7c0, "menu_bar_choose", 1, true),
    (0x0062c930, "menu_bar_close", 0, true),
    (0x00605290, "window_set_title", 1, true),
    (0x006192a0, "popup_choices_set_kind", 5, true),
    (0x0061fb80, "popup_choices_value", 1, true),
    (0x0060b1c0, "button_set_text_style0", 4, true),
    (0x0060b200, "button_set_text_style1", 4, true),
    (0x0060b240, "button_set_text_style2", 4, true),
    (0x0046bbf0, "screens_busy", 2, true),
    (0x005f82e0, "sprite_draw", 4, true),
    (0x005a3a80, "spaceship_screen_close", 0, true),
    (0x005a3ce0, "spaceship_screen_fill", 0, true),
    (0x005a3470, "spaceship_screen_load", 0, true),
    (0x005a3b20, "spaceship_screen_mark_hot_spots", 0, true),
    (0x004affe0, "city_queue_set", 4, true),
    (0x004b3130, "city_queue_add", 4, true),
    (0x0047b490, "mp_message_send", 3, false),
    (0x005f8130, "sprite_draw_scaled", 7, true),
    (0x005f8630, "sprite_draw_shaded_scaled", 8, true),
    (0x005f8770, "sprite_draw_filtered_scaled", 8, true),
    (0x005f88b0, "sprite_draw_blended", 6, true),
    (0x005f8940, "sprite_draw_blended_scaled", 9, true),
    (0x005f4570, "map_renderer_base_draw_layers", 7, true),
    (0x005f4550, "map_renderer_base_forward", 3, true),
    // An army's drawing with its top defender's and the new city's tiles that a settler shows, which the unit's
    // drawing calls (unit_draw).
    (0x005cc430, "unit_draw_army", 5, true),
    // The tutorial popup's text and the game popup's close, which its paint and its close end in.
    (0x00613bb0, "popup_draw_text", 0, true),
    (0x0049f520, "game_popup_hide_head", 0, true),
    // The opening of its progress window, which the log's beginning of a progress calls.
    (0x005584f0, "main_gui_open_progress", 3, true),
    // And the step of its progress window, which the log's progress calls (no other hand-written code does).
    (0x0062cb10, "progress_window_step", 2, true),
    // The interface's clicks on the map and on its box at 0x14038, and its status panel's drawing, which its
    // mouse's slots call.
    (0x00555ed0, "main_gui_click_map", 2, true),
    (0x00555cc0, "main_gui_click_players_panel", 2, true),
    (0x00552340, "main_gui_draw_players_panel", 0, true),
    // And the unit's picture's: the units it carries and its still drawing.
    (0x00553830, "main_gui_draw_passengers", 0, true),
    // And its start's layout of its boxes and command buttons.
    (0x00557720, "main_gui_place_boxes", 0, true),
    (0x005518c0, "main_gui_create_command_buttons", 0, true),
    // And the unit box's picture of its unit, its buttons and its strengths, which only the unit box calls
    // (main_gui_draw_unit_box), each with a test of its own.
    (0x00554280, "main_gui_draw_unit_picture", 1, true),
    (0x005545d0, "main_gui_open_buttons", 0, true),
    (0x005543b0, "main_gui_unit_strengths", 2, true),
    // And the screen player's income, its line's (the player's own test, phase-player, has its world).
    (0x0055dd50, "player_compute_income", 0, true),
    // And its lines, drawn right-aligned in a width (as the other text draws here).
    (0x005ff3c0, "surface_draw_text_right_in_width", 5, true),
    // And the paint's drawing of its unit box and navigator.
    (0x00554860, "main_gui_draw_unit_box", 0, true),
    (0x005534c0, "main_gui_draw_navigator", 5, true),
    // And the map click's of its navigator's view.
    (0x0057af90, "map_view_click", 2, true),
    // And the replay's drawing of a turn (replay_draw.cpp): its map view's marks of a city and of a razed
    // city, a tile's territory cleared and painted, which draw on the view's surfaces, and the replay
    // screen's handling of an entry.
    (0x00579840, "replay_mark_city", 2, true),
    (0x00579a40, "replay_mark_razed_city", 3, true),
    (0x005795a0, "replay_clear_tile_territory", 2, true),
    (0x00579320, "replay_paint_tile_territory", 3, true),
    (0x0058e560, "replay_screen_show_entry", 3, true),
    // And the panel's clearing's setting up of its command buttons.
    (0x00550bb0, "main_gui_set_up_command_buttons", 0, true),
    (0x005cca00, "unit_draw_still", 2, true),
    (0x004dd800, "main_screen_draw_city_site", 0, true),
    // And its oval under a unit and the selected unit's marker.
    (0x005f84b0, "sprite_draw_keyed_scaled", 8, true),
    (0x004f03e0, "animator_draw_marker", 2, true),
    // And the still drawing's decoding of the unit's idle art (unit_draw_still); its attach is the flc test's.
    (0x005f7dd0, "flc_player_decode", 3, true),
    (0x004e5580, "main_screen_draw_city_hud", 1, true),
    (0x004e48d0, "main_screen_draw_colony_labels", 1, true),
    (0x004bfbf0, "city_draw_framed", 7, true),
    (0x005f8270, "sprite_draw_direct", 4, true),
    (0x005f8a70, "sprite_draw_tinted", 6, true),
    (0x005ff750, "surface_draw_wrapped_at", 4, true),
    (0x0055a3a0, "player_civ_color", 0, true),
    (0x0049dfc0, "advisor_click", 2, true),
    (0x0049e050, "advisor_mouse_move", 2, true),
    (0x0049e0f0, "advisor_draw", 0, true),
    (0x004fc7c0, "culture_advisor_destruct", 0, true),
    (0x00522b50, "domestic_advisor_destruct", 0, true),
    (0x0051f280, "domestic_advisor_list_cities", 0, true),
    (0x00520c60, "domestic_advisor_draw_government", 0, true),
    (0x00522080, "domestic_advisor_set_science", 1, true),
    (0x00522260, "domestic_advisor_set_luxury", 1, true),
    (0x00561350, "player_research_name", 1, true),
    (0x00566270, "player_research_turns_text", 3, true),
    (0x005fd910, "surface_draw_text_right_with_font", 5, true),
    (0x0049e430, "advisors_hover_tabs", 2, true),
    (0x004bed80, "city_cycle_specialist_type", 4, true),
    (0x004bf080, "city_citizen_menu", 4, true),
    (0x004abce0, "citizen_set_tip", 0, true),
    (0x005fe130, "surface_wrap", 4, true),
    (0x0060c100, "list_part_reset", 0, true),
    (0x00605340, "window_scroll_v_to", 1, true),
    (0x00605360, "window_scroll_h_to", 1, true),
    (0x00605380, "window_scroll_v_range", 2, true),
    (0x006053a0, "window_scroll_h_range", 2, true),
    (0x006053c0, "window_scroll_v_page", 1, true),
    (0x006053e0, "window_scroll_h_page", 1, true),
    (0x00602650, "window_blit", 0, true),
    (0x00607b30, "window_register", 0, true),
    (0x00607ec0, "windows_update", 0, false),
    (0x006055c0, "window_fit", 2, true),
    (0x00604a70, "window_invalidate", 1, true),
    (0x00604ac0, "window_invalidate_child", 1, true),
    (0x006033e0, "window_capture", 1, true),
    (0x00603480, "window_release_capture", 0, true),
    (0x00604a20, "window_contains", 1, true),
    (0x004d7810, "map_message_show", 4, true),
    (0x004e3e90, "main_screen_unit_at", 3, true),
    (0x004e79b0, "main_screen_production_menu", 3, true),
    (0x004e8850, "main_screen_open_right_click_menu", 4, true),
    (0x005aa820, "open_tile_info", 3, true),
    (0x005be970, "unit_can_move", 0, true),
    (0x004df510, "main_screen_mode_reset", 0, true),
    (0x004d8620, "main_screen_mode_cursor", 3, true),
    (0x004dc2a0, "main_screen_mode_target", 2, true),
    (0x004dc480, "main_screen_mode_path", 0, true),
    (0x005b0d80, "tutorial_key_check", 0, true),
    (0x006207b0, "timer_reset", 0, true),
    // What the game popups' slots (civ3/ui/game_popup_slots.cpp) call of the popup and the
    // network: the right-click menu's dismissal, the popup's script, answer, choices' sprites
    // and colours and its test of none shown, the network's setup screens' polls, and the
    // map's centring on a named city.
    (0x0061a880, "window_dismiss", 0, true),
    (0x00610df0, "popup_read_script", 6, true),
    (0x00613680, "popup_answer", 1, true),
    (0x00614240, "popup_set_choices_words", 3, true),
    (0x00614270, "popup_set_choices_word_14e0", 1, true),
    (0x00614280, "popup_set_choices_word_14e4", 1, true),
    (0x00613ba0, "popup_none_shown", 0, true),
    (0x0048b7e0, "mp_session_poll", 0, true),
    (0x00498a10, "gamespy_poll", 0, true),
    (0x0047f4a0, "mp_lobby_poll", 0, true),
    (0x0049fe20, "game_popup_center_on_city", 1, true),
    // The main screen's members whose ends are tested apart (civ3/ui/main_screen_ends.cpp): the
    // interface's, the animator's and the navigator's (a map view).
    (0x004edf50, "main_gui_destruct", 0, true),
    (0x004ee8c0, "animator_destruct", 0, true),
    (0x00578000, "map_view_destruct", 0, true),
    // The interface's command buttons' reset (their slot 0x170), each tested apart.
    (0x00551890, "main_gui_reset_commands", 0, true),
    // The victory status screen's reset's (civ3/game/victory.cpp): its list part's preparation and
    // its picker's field's refresh, each tested apart.
    (0x0060c300, "list_part_prepare", 0, true),
    (0x006214e0, "picker_field_refresh", 0, true),
    (0x0054ec40, "main_menu_pick", 1, false),
    (0x0054ee20, "main_menu_draw", 0, false),
    (0x0046a3e0, "mp_key_down", 2, true),
    (0x00619e10, "context_menu_reset", 0, true),
    (0x0061b320, "context_menu_draw_item", 2, true),
    (0x004dfe30, "main_screen_cancel", 0, true),
    (0x0047a880, "units_control_toggle", 1, true),
    (0x004e3680, "main_screen_debug_key", 0, true),
    (0x005d08a0, "wonders_screen_show", 0, true),
    (0x004de2a0, "main_screen_tile_size", 2, true),
    // The map's scroll at its edges, which input_tick calls as the turn waits.
    (0x004de430, "main_screen_edge_scroll", 0, true),
    // The clean map's toggle (civ3/ui/main_screen_jobs.cpp), which the Map menu's item 2 is.
    (0x004eb970, "main_screen_toggle_clean_map", 0, true),
    // The progress window's open (civ3/engine/progress_window.cpp), whose window the interface's
    // progress (main_gui_open_progress) makes.
    (0x0062ca60, "progress_window_open", 4, true),
    (0x004de6f0, "main_screen_move_unit", 3, true),
    (0x004daa70, "main_screen_issue_command", 2, true),
    (0x004cbc20, "civilopedia_show_entry", 2, true),
    (0x005541f0, "message_log_jump", 0, true),
    (0x00592d90, "load_game_dialog", 1, false),
    (0x004ecbd0, "main_screen_cities_popup", 0, true),
    (0x0056c7f0, "game_menu_show", 0, true),
    (0x004ded80, "main_screen_m_key", 0, true),
    (0x004ec5a0, "main_screen_clean_map_popup", 0, true),
    (0x00588610, "p_key_toggle", 0, true),
    (0x0056b040, "player_change_password", 0, true),
    (0x004de8b0, "main_screen_upgrade_all_units", 1, true),
    (0x006044b0, "window_set_cursor", 1, true),
    (0x006268a0, "cursor_update", 0, false),
    (0x004e2400, "main_screen_zoom_key", 2, true),
    (0x004e25b0, "main_screen_bracket_key", 2, true),
    (0x004e0130, "main_screen_retire", 0, true),
    (0x004dc5c0, "main_screen_confirm_revolution", 0, true),
    (0x00610510, "popup_clear_choices", 2, true),
    (0x004e3370, "main_screen_choose_player", 2, true),
    (0x00604460, "window_set_cursor_image", 3, true),
    (0x00471b10, "mp_send_goto", 3, true),
    (0x00471c20, "mp_send_teleport", 4, true),
    (0x00472d80, "mp_send_unit_target", 4, true),
    (0x00472ec0, "mp_send_bombard", 4, true),
    (0x00473520, "mp_send_join", 5, true),
    (0x004738f0, "mp_send_air_action", 4, true),
    (0x00473ea0, "mp_send_create_unit", 5, true),
    (0x00474720, "mp_send_city_rally", 3, true),
    (0x00475f70, "mp_send_landmass_rally", 3, true),
    (0x004bdf10, "city_set_landmass_rally", 2, true),
    (0x004e3100, "main_screen_unit_target", 4, true),
    (0x004e3030, "main_screen_unit_action", 4, true),
    (0x004e6cb0, "main_screen_create_unit", 2, true),
    (0x004e7540, "main_screen_join", 4, true),
    (0x004e7830, "main_screen_join_air", 4, true),
    (0x004e3b10, "main_screen_tile_to_point", 4, true),
    (0x005fef70, "surface_draw_text", 4, true),
    (0x005ff1a0, "surface_draw_text_in", 6, true),
    (0x005e8cf0, "terrain_landmark_name", 0, true),
    (0x004e7e30, "menu_unit_item_write_text", 0, true),
    (0x0061a2e0, "context_menu_disable_item", 1, true),
    (0x004d7af0, "context_menu_split", 3, true),
    (0x0061a160, "context_menu_add_separator", 1, true),
    (0x005c6290, "unit_select", 0, true),
    (0x004da440, "main_screen_other_unit", 2, true),
    (0x00474510, "mp_send_wake_all", 1, true),
    (0x00475180, "mp_send_wake_transported", 1, true),
    (0x004743d0, "mp_send_fortify_all", 1, true),
    (0x004ea590, "main_screen_wake_all", 1, true),
    (0x004ea400, "main_screen_wake_transported", 1, true),
    (0x004ea710, "main_screen_fortify_all", 1, true),
    (0x00407800, "aerial_view_open", 1, true),
    (0x004dd240, "main_screen_disorder_report", 2, true),
    (0x004732a0, "mp_send_city_citizens", 5, true),
    (0x004b9e40, "city_can_conduct_espionage", 0, true),
    (0x004c18f0, "city_espionage_menu", 0, true),
    (0x0053b5c0, "governor_open", 0, true),
    (0x004742b0, "mp_send_abandon_city", 3, true),
    (0x004ea8e0, "main_screen_abandon_city", 2, true),
    (0x004d8790, "main_screen_set_mode", 2, true),
    (0x004d8690, "main_screen_set_mode_range", 4, true),
    (0x004d8870, "main_screen_fortify", 1, true),
    (0x004d7f90, "main_screen_confirm_disband", 1, true),
    (0x004d8b80, "main_screen_confirm_upgrade", 1, true),
    (0x004d82b0, "main_screen_confirm_sacrifice", 1, true),
    (0x004d8ae0, "main_screen_load", 1, true),
    (0x004d9c80, "main_screen_found_city", 0, true),
    (0x004d8fb0, "main_screen_irrigate", 1, true),
    (0x004d9060, "main_screen_automate", 1, true),
    (0x004d9090, "main_screen_join_city", 1, true),
    (0x004d90d0, "main_screen_build_airfield", 1, true),
    (0x004d9170, "main_screen_build_radar_tower", 1, true),
    (0x004d9120, "main_screen_build_outpost", 1, true),
    (0x004d8f60, "main_screen_build_barricade", 1, true),
    (0x004d91c0, "main_screen_bombing", 1, true),
    (0x004d92c0, "main_screen_recon", 1, true),
    (0x004d93c0, "main_screen_intercept", 1, true),
    (0x004d93f0, "main_screen_rebase", 1, true),
    (0x004d94f0, "main_screen_precision_strike", 1, true),
    (0x004d95f0, "main_screen_sentry_wait", 1, true),
    (0x004d9620, "main_screen_auto_bombard", 1, true),
    (0x004e2c30, "main_screen_job_to_tile", 2, true),
    (0x004d97b0, "main_screen_road_to_tile", 1, true),
    (0x004d97e0, "main_screen_railroad_to_tile", 1, true),
    (0x004d9810, "main_screen_auto_trade_routes", 1, true),
    (0x004d9840, "main_screen_auto_irrigate", 1, true),
    (0x004d98f0, "main_screen_auto_clear_forest", 1, true),
    (0x004d9920, "main_screen_auto_clear_swamp", 1, true),
    (0x004d9950, "main_screen_auto_clear_pollution", 1, true),
    (0x004d9980, "main_screen_auto_city_actions", 1, true),
    (0x004d99b0, "main_screen_auto_save_tiles", 1, true),
    (0x004d99e0, "main_screen_auto_air_bombard", 1, true),
    (0x004d9ae0, "main_screen_auto_precision_strike", 1, true),
    (0x004d9be0, "main_screen_auto_save_city_tiles", 1, true),
    (0x004d9c10, "main_screen_go_to_city", 1, true),
    (0x004eb9c0, "main_screen_go_to_city_popup", 1, true),
    (0x004df360, "main_screen_destruct", 0, true),
    (0x00557e70, "main_gui_reset_group_buttons", 0, true),
    (0x004d7a70, "right_click_menu_destruct", 0, true),
    (0x0062ba10, "movie_player_play", 4, true),
    (0x004b6050, "city_production_menu", 1, true),
    (0x00471fb0, "mp_send_production", 3, true),
    (0x004c1d80, "city_restore_order", 0, true),
    // The shutdowns that game_shutdown calls before the fatal error's exit, of the process's devices.
    (0x0060bcd0, "feedback_shutdown", 0, false),
    (0x005f9cd0, "sound_shutdown", 0, false),
    (0x006204b0, "engine_shutdown", 0, false),
    // The labels' load's: the text buffer's pool emptied, the old labels freed, and a line of the file read
    // into the pool.
    (0x0060f5f0, "string_pool_reset", 1, true),
    (0x0060f6c0, "text_labels_free", 0, false),
    (0x0060e6e0, "text_read_line_pooled", 0, false),
    // A unit added to the animator's moves.
    (0x004f0290, "animator_add_moving", 1, true),
    // The local player's slot of the network game's records, which the fatal error's message reads.
    (0x00495ab0, "mp_local_player_slot", 0, false),
    (0x004ba6d0, "city_can_add_specialist", 1, true),
    (0x00474650, "mp_send_unit_name", 2, true),
    (0x004d9c40, "main_screen_rename_unit", 1, true),
    (0x004714c0, "mp_send_unit_command", 2, true),
    (0x00470c90, "mp_send_build_city", 0, true),
    (0x004688f0, "mp_unit_wait", 0, true),
    (0x00471700, "mp_send_end_turn", 0, true),
    (0x00579f00, "navigator_toggle", 0, true),
    (0x0057ad70, "map_view_draw", 3, true),
    (0x006025a0, "window_redraw_rect", 2, true),
    (0x0060b2e0, "button_set_text", 1, true),
    (0x0049d240, "advisors_refresh", 0, true),
    (0x004bfbf0, "city_draw_framed", 7, true),
    (0x004ed2d0, "main_screen_group_move", 2, true),
    (0x005559e0, "main_gui_command_tooltip", 1, true),
    (0x005f83e0, "sprite_draw_for_hud", 6, true),
    (0x005fcab0, "surface_set_clip", 1, true),
    (0x006000d0, "surface_draw_line", 5, true),
    (0x005ffed0, "surface_set_transparent", 2, true),
    (0x005ff1f0, "surface_draw_text_in_rect", 3, true),
    (0x006009f0, "surface_draw_frame", 6, true),
    (0x0055a400, "player_color", 0, true),
    (0x004b9c60, "city_draw_hud_icon", 3, true),
    (0x0062b1a0, "opengl_init", 1, true),
    (0x0062b570, "opengl_set_opacity", 1, true),
    (0x0062b490, "opengl_set_color", 1, true),
    (0x0062b5b0, "opengl_set_line_width", 1, true),
    (0x0062b450, "opengl_draw_line", 4, true),
    (0x004c4c50, "map_renderer_draw_changed", 2, true),
    (0x004c4ef0, "map_renderer_draw_fog", 3, true),
    (0x004f0cd0, "map_list_erase", 2, true),
    (0x00602360, "form_fill_area", 2, true),
    (0x00553b40, "main_gui_draw_messages", 0, true),
    (0x004e46c0, "main_screen_goto_path", 0, true),
    (0x004efb70, "animator_queue_animations", 1, true),
    (0x00405fc0, "animations_step", 4, true),
    (0x00402620, "animation_advance", 2, true),
    (0x004f0b90, "animator_place", 6, true),
    (0x005da590, "volcano_offset", 2, true),
    (0x004f0320, "animator_draw_animation", 4, true),
    (0x00403120, "animation_draw_extra", 4, true),
    (0x004f08f0, "animator_draw_units", 3, true),
    (0x004f0780, "animator_draw_deaths", 4, true),
    (0x004d7d40, "map_message_draw", 2, true),
    (0x005c6570, "unit_activate", 0, true),
    (0x004f04f0, "animator_end_message", 1, true),
    (0x006025f0, "window_present", 1, true),
    (0x00425060, "city_form_list_refresh", 0, true),
    (0x00598a90, "scenario_unit_art_path", 4, true),
    (0x005d7ff0, "map_draw_tile_yields", 7, true),
    (0x00425300, "city_form_load_improvement_art", 0, true),
    (0x00425730, "city_form_center", 0, true),
    (0x0049d2b0, "advisors_can_close", 0, true),
    (0x004bf660, "city_draw_citizens", 3, true),
    (0x005b18c0, "tutorial_city_screen_lessons", 0, true),
    (0x00421b20, "city_form_close", 0, true),
    (0x0041bce0, "city_form_previous_city", 0, true),
    (0x0041bae0, "city_form_next_city", 0, true),
    (0x0041c170, "city_form_queue_set", 4, true),
    (0x00474e60, "mp_send_clear_queue", 1, true),
    (0x0060bd90, "feedback_on", 0, false),
    (0x0060bd20, "feedback_play", 1, false),
    (0x004bec50, "city_citizen_at", 3, true),
    (0x0041f030, "city_form_citizen_tip", 4, true),
    (0x00420860, "city_form_draw_highlighted_yields", 3, true),
    (0x004205b0, "city_form_hover_tile", 2, true),
    (0x00420ae0, "city_form_unit_row_at", 2, true),
    (0x00609bf0, "window_show_tip", 2, true),
    (0x00602440, "window_fill_rect", 5, true),
    (0x004191c0, "city_form_draw_header", 2, true),
    (0x00421cb0, "city_form_fill_improvements", 0, true),
    (0x005ff840, "surface_draw_text_fit", 4, true),
    (0x004bfab0, "city_draw_production_income_icons", 2, true),
    (0x0041dfd0, "city_form_draw_stock", 6, true),
    (0x005ff480, "surface_draw_text_right", 4, true),
    (0x0041c920, "city_form_draw_luxuries", 0, true),
    (0x005ff0e0, "surface_draw_text_centered", 5, true),
    (0x004c0750, "city_draw_units", 6, true),
    (0x005ba750, "unit_draw_health_bar", 4, true),
    (0x0060d2c0, "scroll_bar_set_range", 2, true),
    (0x0060d340, "scroll_bar_set_position", 1, true),
    (0x004228a0, "city_form_draw_production_art", 3, true),
    (0x005fd750, "surface_draw_text_centered_in", 6, true),
    (0x00473c30, "mp_send_end_deals", 2, true),
    (0x0051c860, "message_list_append", 3, true),
    (0x00517b70, "diplomacy_form_ai_answer", 0, true),
    (0x0051b4f0, "diplomacy_form_ai_mood", 0, true),
    (0x0042b2a0, "advisor_say", 1, true),
    (0x005161a0, "diplomacy_form_print_any_message", 2, true),
    (0x00510730, "diplomacy_form_print_ai_message", 2, true),
    (0x005157e0, "diplomacy_form_print_message", 2, true),
    (0x0050e4a0, "diplomacy_form_print_tradable_item_name", 6, true),
    (0x00518aa0, "diplomacy_form_draw_tradeable_items", 1, true),
    (0x00519500, "diplomacy_form_draw_table", 0, true),
    (0x005182f0, "diplomacy_form_draw_advice", 0, true),
    (0x005184f0, "diplomacy_form_draw_their_message", 0, true),
    (0x005187a0, "diplomacy_form_draw_our_choices", 0, true),
    (0x0051c3e0, "diplomacy_form_draw_expressions", 1, true),
    (0x0055a460, "player_dim_color", 0, true),
    (0x005fe8a0, "surface_line_height", 0, true),
    (0x00437f80, "player_would_trade_tech", 2, true),
    (0x00517150, "diplomacy_form_end_meeting", 0, true),
    (0x005fe1f0, "surface_wrap_text", 3, true),
    (0x0050ea50, "surface_wrap_line", 2, true),
    (0x00565400, "territory_bounce_trespassers", 1, true),
    (0x00472940, "mp_send_accept_deal", 1, true),
    (0x004729c0, "mp_send_offer", 6, true),
    (0x00473dd0, "mp_send_bounce_trespassers", 2, true),
    (0x00612b90, "popup_prepare", 0, true),
    (0x0042b310, "advisor_advice", 1, true),
    (0x0042a9b0, "advisor_quip", 1, true),
    (0x0055a130, "player_leader_possessive", 2, true),
    (0x005010e0, "player_third_of_relation_1", 1, true),
    (0x00448b00, "player_best_unit", 0, true),
    (0x004f8dc0, "culture_compare_text", 2, true),
    (0x005afcd0, "trade_net_resource_amount", 3, true),
    (0x004292f0, "domestic_advisor_advice", 1, true),
    (0x004295f0, "trade_advisor_advice", 1, true),
    (0x00429970, "military_advisor_advice", 1, true),
    (0x0042a200, "culture_advisor_advice", 1, true),
    (0x0042a4f0, "science_advisor_advice", 1, true),
    (0x005356b0, "foreign_advisor_first_spoken", 0, true),
    (0x00535680, "foreign_advisor_next_word_kind", 0, true),
    (0x00534cf0, "foreign_advice_text", 2, true),
    (0x0049dca0, "advisors_evaluate", 3, true),
    (0x0061bca0, "process_text_snippet", 2, false),
    (0x00522890, "domestic_advisor_arrange", 0, true),
    (0x005741c0, "military_advisor_arrange", 0, true),
    (0x00577a40, "military_advisor_destruct", 0, true),
    (0x005771d0, "unit_rows_out_of_range", 0, true),
    (0x005778e0, "unit_rows_reset", 0, true),
    (0x00577120, "unit_rows_erase", 2, true),
    (0x005778a0, "unit_row_reset", 0, true),
    (0x005769d0, "unit_rows_resize", 2, true),
    (0x00576de0, "unit_rows_insert", 3, true),
    (0x0058ac80, "int_vector_destruct", 0, true),
    (0x0061df70, "check_box_reset", 0, true),
    (0x0061e130, "check_box_set_text", 3, true),
    (0x0061e360, "check_box_set_checked", 1, true),
    (0x0060ceb0, "scroll_bar_create", 7, true),
    (0x0052fb40, "foreign_advisor_arrange", 0, true),
    (0x0054c600, "unit_icon_index", 3, false),
    (0x004a0090, "game_popup_construct", 0, true),
    (0x00427360, "game_popup_destruct", 0, true),
    (0x004c8220, "leader_art_load", 3, true),
    (0x004c8400, "leader_art_draw", 2, true),
    (0x004c8590, "leader_art_reset", 0, true),
    (0x004c8880, "leader_art_set_mood", 1, true),
    (0x004c89a0, "leader_art_mood_up", 0, true),
    (0x004c8ad0, "leader_art_mood_down", 0, true),
    (0x006010c0, "flc_open", 4, true),
    (0x00516e80, "diplomacy_form_ask_peace", 0, true),
    (0x00517610, "diplomacy_form_propose_deal", 1, true),
    (0x00517ee0, "diplomacy_form_advise_trade", 0, true),
    (0x00476040, "mp_send_alliance_peace", 2, true),
    (0x00472a90, "mp_send_deal", 4, true),
    (0x0043bcd0, "player_ai_make_up_deal", 6, true),
    (0x0043c9b0, "player_ai_propose_loan", 5, true),
    (0x0043dab0, "player_ai_propose_passage", 5, true),
    (0x0043d610, "player_ai_peace_terms", 3, true),
    (0x00440cc0, "player_ai_crowded_by", 1, true),
    (0x00501390, "player_capitals_share_landmass", 1, true),
    (0x0050df80, "diplomacy_form_choose_player", 1, true),
    // The diplomacy screen as a window (civ3/ui/diplomacy_window.cpp): its
    // destructor, the leader's art's close, the network's messages and the
    // session's slot of a player, the voice chat's stop and the window's keys.
    (0x00504690, "diplomacy_form_destruct", 0, true),
    (0x004c8980, "leader_art_close", 0, true),
    (0x004728b0, "mp_send_end_audience", 2, true),
    (0x00474df0, "mp_send_expression", 3, true),
    (0x00469780, "mp_slot_of_player", 1, true),
    (0x0049bcf0, "voice_transmit_stop", 0, false),
    (0x0049bda0, "voice_transmit_start", 0, false),
    (0x00473450, "mp_send_mobilization", 2, true),
    (0x006088b0, "window_route_key", 2, true),
    (0x00469880, "mp_pump", 0, true),
    (0x004726a0, "mp_send_audience", 2, true),
    (0x0054f370, "main_menu_choose", 0, false),
    (0x00585bc0, "prefs_read_setup", 1, false),
    (0x005fd6b0, "surface_draw_text_at", 5, true),
    (0x005fd8b0, "surface_draw_text_right_width_with_font", 6, true),
    (0x005fd860, "surface_draw_text_centered_at_with_font", 5, true),
    (0x005fda00, "surface_draw_text_lines", 5, true),
    (0x005dcd50, "world_setup_run", 2, true),
    (0x005dcf70, "world_setup_load_art", 2, true),
    (0x005dd980, "world_setup_release_art", 0, true),
    (0x005dc910, "world_setup_construct", 0, true),
    (0x005dcac0, "world_setup_destruct", 0, true),
    (0x0054e140, "game_set_up", 1, false),
    (0x006021e0, "window_set_rect", 6, true),
    (0x0062b750, "font_text_width", 1, true),
    (0x006238b0, "text_field_create", 6, true),
    (0x00625f40, "text_field_set_limit", 1, true),
    (0x00549d10, "popup_load_art", 0, false),
    (0x006219a0, "combo_set_topbar", 1, false),
    (0x006219f0, "combo_set_buttons", 1, false),
    (0x00582e50, "player_setup_list_civs", 1, true),
    (0x00582f80, "player_setup_fill_lists", 0, true),
    (0x00585710, "player_setup_make_civ_list", 0, true),
    (0x005857e0, "player_setup_count_civs", 0, true),
    (0x005858d0, "player_setup_read_rules", 0, true),
    (0x004ccf10, "civilopedia_show", 0, true),
    (0x004c98a0, "civilopedia_clear", 0, true),
    (0x004cda00, "civilopedia_entry_sort_allowed", 0, true),
    (0x004d5c30, "civilopedia_section_construct", 4, true),
    (0x004d04e0, "civilopedia_building_construct", 1, true),
    (0x004ce710, "civilopedia_good_construct", 1, true),
    (0x004d3c00, "civilopedia_worker_job_construct", 2, true),
    (0x004d2800, "civilopedia_terrain_construct", 2, true),
    (0x005f9300, "sound_mixer_set_volume", 2, true),
    (0x0058b2e0, "replay_clear", 0, true),
    (0x005940f0, "scenario_set_up", 0, true),
    // The global object's life (civ3/game/scenario_life.cpp): each part's
    // constructor and destructor, which its own tests copy, and what the
    // run calls, which works on the rest of the game: the start-up (al, its
    // failure), the game's loop and the interface's art and texts freed.
    (0x004c92d0, "scenario_construct", 0, true),
    (0x00593f40, "scenario_base_construct", 0, true),
    (0x0059b5a0, "biq_version_set_title", 1, true),
    (0x004a0ea0, "fighter_construct", 0, true),
    (0x005d8990, "map_construct", 0, true),
    (0x005f3a80, "map_base_construct", 0, true),
    (0x005e89d0, "map_job_construct", 1, true),
    (0x005ea600, "tile_set_map", 1, false),
    (0x004c2980, "map_renderer_construct", 0, true),
    (0x004c9500, "scenario_destruct", 0, true),
    (0x004c7ae0, "map_renderer_destruct", 0, true),
    (0x005f3c10, "map_base_destruct", 0, true),
    (0x004f61b0, "game_loop", 1, false),
    (0x0049dad0, "advisors_free_art", 0, true),
    (0x00407a70, "aerial_view_free_art", 0, true),
    (0x0054ba70, "interface_art_free", 0, false),
    (0x0054c5c0, "improvement_art_free", 0, false),
    (0x0054a540, "combo_art_free", 0, false),
    (0x004e2ae0, "main_screen_save_scroll_speed", 0, true),
    (0x005d8a70, "map_free", 0, true),
    // WinMain's (civ3/game/win_main.cpp): what it sets up, which their own
    // tests copy, and the engine's start, CPU-info, the force feedback's
    // start and the run, which work on the rest of the process.
    (0x004406e0, "flavor_prefs_read", 0, false),
    (0x00405f90, "unit_art_set_up", 1, true),
    (0x00406cf0, "unit_art_init_tables", 0, false),
    (0x00403730, "unit_art_init_lists", 0, false),
    (0x00403d10, "unit_art_build_dim_tables", 0, false),
    (0x00620310, "engine_start", 4, false),
    (0x0062ce00, "cpu_info", 2, false),
    (0x0060bad0, "feedback_initialize", 2, false),
    (0x004c9170, "scenario_run", 3, true),
    (0x0054f540, "main_menu_music", 0, false),
    (0x0051f250, "domestic_advisor_reset_for_game", 0, true),
    (0x005b0010, "trade_advisor_reset_for_game", 0, true),
    (0x00576670, "military_advisor_reset_for_game", 0, true),
    (0x00535a30, "foreign_advisor_reset_for_game", 0, true),
    (0x004fbdb0, "culture_advisor_reset_for_game", 0, true),
    (0x005b0b00, "tutorial_set_on", 1, true),
    (0x0059b200, "scenario_load_default", 1, true),
    (0x0054ea40, "main_menu_new_game", 1, false),
    (0x004aaa40, "campaign_chosen", 0, true),
    (0x004e0520, "main_screen_hall_of_fame", 0, true),
    (0x004f8a00, "credits_run", 0, true),
    (0x005f9c50, "sound_open_device", 2, false),
    (0x00537540, "sound_set_up", 0, true),
    (0x004848a0, "mp_game_type_reset", 1, true),
    (0x004858f0, "mp_session_reset", 0, true),
    (0x00485870, "mp_player_records_clear", 0, true),
    (0x00486710, "mp_session_run", 0, true),
    (0x00467d20, "mp_reset_players", 0, true),
    (0x00468330, "mp_reset", 0, true),
    (0x0047b560, "mp_host_begin", 2, true),
    (0x0049a920, "mp_host_session", 2, false),
    (0x0047f3e0, "mp_lobby_run", 0, true),
    (0x00494630, "mp_setup_screen", 2, false),
    (0x00497dc0, "gamespy_connect", 1, true),
    (0x00626ec0, "gamespy_qr_shutdown", 1, false),
    (0x006026e0, "form_blit_rect", 1, true),
    (0x0062c810, "menu_bar_hover", 2, true),
    (0x0060bda0, "list_part_construct", 0, true),
    (0x00615ce0, "list_box_construct", 1, true),
    (0x0061c7e0, "radio_list_construct", 1, true),
    (0x0061de30, "check_box_construct", 1, true),
    (0x006142d0, "choice_grid_construct", 1, true),
    (0x0061f460, "text_field_base_construct", 1, true),
    (0x0061dfc0, "check_box_attach", 4, true),
    (0x0061f610, "text_field_make", 4, true),
    (0x00614a30, "choice_grid_attach", 4, true),
    (0x0061c910, "radio_list_attach", 4, true),
    (0x0061fc60, "text_field_layout", 0, true),
    (0x00614e20, "choice_grid_layout", 0, true),
    (0x0061c8d0, "radio_list_reset", 0, true),
    (0x00614940, "choice_grid_prepare", 1, true),
    (0x00614a10, "choice_grid_set_arena", 1, true),
    (0x0061f5b0, "text_field_reset", 0, true),
    (0x0060c660, "list_part_set_allocation", 1, true),
    (0x0060c7a0, "list_part_set_arena", 1, true),
    // The interface's art (civ3/ui/interface_art.cpp): what interface_load_art
    // and startup_load_art call, the title's art, the explosions' shade
    // tables, the controls' and cursors' art, and the other loaders.
    (0x0054b180, "title_load_art", 0, false),
    (0x0062c090, "shade_tables_make", 2, false),
    (0x0054a550, "controls_load_art", 0, false),
    (0x0054aec0, "cursors_load_art", 0, false),
    (0x005497d0, "cities_load_art", 0, false),
    (0x0054ac00, "domestic_load_aux_icon", 0, false),
    (0x0054b780, "cities_load_icons", 0, false),
    (0x0054b890, "movement_leds_load", 0, false),
    (0x0054acd0, "foreign_advisor_load_art", 0, false),
    (0x0054bef0, "improvement_art_load", 1, false),
    (0x0054a2c0, "units_load_art", 0, false),
];
/// The scenario's start-up's (civ3/game/start_up.cpp, #282): the functions it calls that have it as
/// their only caller, whose tests are their own (the screens' start-ups, the start-up's folders and
/// fonts), and the flavours' reset, whose other callers are FLAV's reader's, a stub itself. The call
/// log has them with their objects and arguments.
pub const START_UP_STUBS: &[(i64, &str, i64, bool)] = &[
    (0x00550760, "startup_init", 0, false),
    (0x004e2b00, "main_screen_init", 0, true),
    (0x004c3080, "map_renderer_init", 5, true),
    (0x0049db60, "advisors_init", 0, true),
    (0x0057b4d0, "palace_view_init", 0, true),
    (0x004fcfc0, "demographics_init", 0, true),
    (0x00407940, "aerial_view_init", 0, true),
    (0x00416eb0, "city_form_init", 0, true),
    (0x005049d0, "diplomacy_form_init", 0, true),
    (0x0042b260, "advisor_words_init", 0, true),
    (0x0052cf90, "flavors_reset", 0, true),
];
/// The scenario's loads (civ3/game/scenario_load.cpp): what they call that reads the install's
/// files or plays the interface (the load sequence, the BIQ file's write, the folders, the scenario
/// screen, the art's and texts' loaders), whose tests are their own. The call log has them with
/// their objects and arguments.
pub const LOAD_STUBS: &[(i64, &str, i64, bool)] = &[
    // The game menu's tail jumps (0x0056c7f0), each tested apart.
    (0x0056c980, "game_menu_show_map", 0, true),
    (0x004e2a90, "main_screen_load_game", 0, true),
    (0x004e0500, "main_screen_leave", 0, true),
    (0x00473040, "mp_save_game", 0, true),
    // The victory movie's play (0x004e2820), tested apart.
    (0x0062ba10, "movie_player_play", 4, true),
    (0x0059ab50, "scenario_load_sequence", 2, true),
    (0x00597f00, "scenario_set_folder", 1, true),
    (0x00597fe0, "scenario_find_folder", 1, true),
    (0x00586fb0, "prefs_write_string", 2, false),
    (0x0059cd50, "scenario_screen_destruct", 0, true),
    (0x0059a760, "scenario_load_art", 1, true),
    (0x0054d380, "scenario_set_script_path", 0, false),
    (0x005366c0, "interface_sound_load", 0, true),
    (0x0054b9f0, "interface_load_art", 0, false),
    (0x00417520, "city_form_load_art", 0, true),
    (0x004c9930, "civilopedia_read", 3, true),
    (0x0053e4b0, "history_book_load_art", 0, true),
    (0x00556670, "main_gui_load_art", 0, true),
    (0x00406540, "unit_art_load_palettes", 0, true),
    (0x004abc80, "citizen_art_load", 0, true),
    (0x004ec400, "main_screen_load_leaders", 0, true),
    (0x0049dc70, "advisors_load_all", 0, true),
    (0x00505550, "diplomacy_form_load_tables", 0, true),
    (0x00504da0, "diplomacy_form_load_art", 0, true),
    (0x0059dd50, "scenario_lists_fill", 0, true),
    (0x0059d220, "scenario_screen_list", 0, true),
    (0x0059ce50, "scenario_screen_end", 0, true),
    (0x0057a7f0, "minimap_draw", 3, false),
    (0x0059eb70, "scenario_screen_load_labels", 0, true),
    (0x0059dab0, "scenario_screen_load_art", 0, true),
    (0x0059d150, "scenario_screen_make_buttons", 0, true),
];
pub const POLICY_UI_STUBS: &[(i64, &str, i64, bool)] = &[
    (0x0060cd50, "scroll_bar_reset", 0, true),
    (0x00620c80, "picker_create", 6, true),
    (0x00621010, "picker_reset", 0, true),
    (0x00621550, "picker_open", 0, true),
    (0x00495a70, "mp_poll", 0, false),
    (0x004750b0, "mp_send_preferences", 2, true),
    (0x005ff300, "surface_draw_text_centered_at", 4, true),
];

fn late_0(t: &mut Tables) {
    // Their entries.
    t.stubs_list(&[
        (0x00653832, "calloc"), (0x00649fa7, "malloc"), (0x0064b4fa, "realloc"), (0x00649ebe, "free"),
        (0x00649a8b, "operator_new"), (0x00649a80, "operator_delete"),
        (0x1004d9d0, "crt_operator_new"), (0x1004d760, "crt_operator_delete"), (0x1004e0a0, "crt_malloc"),
        (0x1004ebe0, "crt_free"),
        (0x0064caf8, "_amsg_exit"), (0x0064aa07, "cxx_throw_exception"), (0x005cd6b0, "flak_range_error_text"),
        (0x005b2670, "flak_range_error"), (0x004265f0, "string_grow"), (0x00426580, "string_tidy"),
        (0x00426380, "string_assign"), (0x0064a918, "exception_construct"),
        (0x0064e3c5, "_heap_init"), (0x0064a10e, "exit"), (0x0064a11f, "_exit"),
        (0x0064f6f0, "_msize"), (0x004ef9f0, "animator_remove_animation"),
        (0x005da7d0, "tile_destruct"), (0x005d6500, "map_refresh_tile"),
        (0x004b0e80, "city_recompute_yields_and_happiness"), (0x0057def0, "trade_net_road_changed"),
        (0x004bbc80, "city_stop_working_tile"),
        (0x0056d770, "city_owner_at"), (0x0056d7a0, "building_owner_at"), (0x0056d340, "combat_occupier_at"),
        (0x0056d630, "occupier_at"), (0x005a6060, "count_units_at"),
        (0x005b2370, "unit_escorters_reset"), (0x00402270, "animation_construct"),
        (0x004069e0, "effect_animation_load"), (0x004058b0, "animation_info_frame_count"),
        (0x005b2cd0, "unit_add_escorter"),
        (0x004c0ac0, "city_animation_setup"), (0x005b0380, "deferred_delete"),
        (0x005cdac0, "error_message"),
        (0x0064a4af, "eh_vector_constructor_iterator"), (0x0064a257, "eh_vector_destructor_iterator"),
        (0x0061c570, "text_param_int"), (0x0061c5a0, "text_param_string"),
        (0x0060f6a0, "text_buffer_check_ptr"), (0x00495840, "popup_set_text_key"), (0x006193a0, "popup_add_choice"),
        (0x00611530, "popup_show"), (0x004c1f80, "hash_table_look_up"), (0x0057f0a0, "trade_net_connected"),
        (0x0055e730, "player_imports_resource"), (0x0055e850, "player_count_resource_offers"),
        (0x00558f70, "player_is_enemy_unit"), (0x0056a7c0, "player_can_build_unit"),
        (0x0056a2a0, "player_can_build_improvement"), (0x004ae280, "city_largest_adjacent_sea"),
        (0x004bb2a0, "city_resisting_citizens"), (0x005eedb0, "map_largest_adjacent_sea"),
        (0x005f39e0, "map_has_fresh_water"), (0x005f37f0, "map_river_within"), (0x005f38c0, "map_lake_within"),
        (0x005da1a0, "tile_resource_visible_to"), (0x0056cd80, "map_river_defence_bonus"),
        (0x005bcae0, "unit_army_bonus"),
        (0x005392d0, "game_preferences_for"), (0x00474140, "mp_despawn"),
        (0x005631b0, "player_count_aggression"), (0x005caf80, "unit_bombard_animation"),
        (0x005b3ab0, "unit_can_pillage"), (0x005b4dc0, "unit_destroy_tile_improvements"),
        (0x005b3040, "unit_set_state"), (0x005bef00, "unit_score_kill"), (0x005bbbc0, "unit_despawn"),
        (0x005c3510, "unit_check_bombard_target"), (0x005c1410, "unit_bombard_tile"),
        (0x004c1590, "city_destroy_building"), (0x004ba230, "city_remove_population"),
        (0x004c0c70, "city_bombard_defence"), (0x004c1000, "city_naval_bombard_defence"),
        (0x004c1320, "city_bombard_building"), (0x004c1470, "city_naval_bombard_building"),
        (0x004a36c0, "fighter_air_bombard_targets"), (0x004e69f0, "main_screen_tile_on_screen"),
        (0x004ed220, "main_screen_map_message"), (0x004df6b0, "main_screen_show_tile"),
        (0x004ef410, "animator_collect_units"), (0x004eeb20, "animator_run"), (0x004f0010, "animator_wait"),
        (0x004f00f0, "animator_play_unit"), (0x004697b0, "mp_check_current_combat"),
        (0x005540d0, "message_log_add"),
        (0x00537700, "play_sound_effect"), (0x0046b9f0, "mp_send_unit_animation"),
        (0x005c8180, "unit_play_attack_animation"), (0x005babb0, "unit_animate_battle_move"),
        (0x005cd490, "unit_send_animation"), (0x004a4b30, "fighter_animate_end"),
        (0x004a8240, "fighter_animate_start"), (0x0056d040, "find_nearest_city"), (0x00471180, "mp_send_battle"),
        (0x004748c0, "mp_send_defensive_bombard"), (0x005fc420, "surface_construct"),
        (0x005fc580, "surface_destruct"), (0x005cd300, "unit_leave_group"),
        (0x0052c720, "path_finder_find"), (0x004edf20, "unit_owner_on_military_map_of"), (0x005bae60, "unit_animate_move"),
        (0x005bd220, "unit_move"), (0x005d7180, "map_food_yield_at"), (0x005d75f0, "map_shield_yield_at"),
        (0x005d7ad0, "map_commerce_yield_at"), (0x004b0710, "city_tourism"), (0x004b0ac0, "city_wealth_income"),
        (0x004bdad0, "city_set_base_moods"), (0x004bdbe0, "city_change_moods"),
        (0x004bd6d0, "city_add_war_happiness"), (0x004bd780, "city_add_war_weariness"),
        (0x004bd9b0, "city_add_nationality_unhappiness"), (0x004bdde0, "city_count_on_continent"),
        (0x004f8ce0, "culture_building_points"), (0x004c2420, "city_building_age"), (0x004bb410, "city_count_citizens_of_race"),
        (0x004b0c60, "city_recompute_cultural_level"),
        (0x004acd70, "city_order_cost"),
        (0x00569fe0, "player_improvement_cost"),
        (0x0056a210, "player_unit_cost"),
        (0x004af5d0, "city_confirm_production_switch"),
        (0x004b0470, "city_add_or_remove_tile_yield"),
        (0x004c2680, "city_tile_in_area"),
        (0x004b10f0, "city_recompute_food_and_yields"),
        (0x004b0540, "city_update_food_consumption"),
        (0x0055a080, "player_remove_unit_strategies"),
        (0x0055a0e0, "player_add_unit_strategies"),
        (0x004dd420, "main_screen_wonder_started"),
        (0x0041c0b0, "city_form_refresh"),
        (0x004da120, "main_screen_confirm_population_unit"),
        (0x005694d0, "player_spawn_unit"),
        (0x004b0160, "city_unit_experience"),
        (0x004aecc0, "city_raze"),
        (0x0041bab0, "city_form_after_draft"),
        (0x0056bec0, "unit_delete"),
        (0x00568950, "player_check_elimination"),
        (0x005c3900, "unit_check_rebase_target"),
        (0x005c71c0, "unit_rebase"),
        (0x004708b0, "mp_send_unit"),
        (0x004b0090, "city_next_in_queue"),
        (0x00535d80, "advisor_close"),
        (0x005daa90, "colony_remove"),
        (0x00565a00, "player_capture_camp"),
        (0x0055c6b0, "player_take_goody_hut"),
        (0x005db0d0, "airfield_transfer"),
        (0x005daec0, "airfield_remove"),
        (0x005db990, "radar_tower_remove"),
        (0x005db4e0, "outpost_remove"),
        (0x0057d980, "trade_net_recompute_player_connections"),
        (0x0057e450, "trade_net_recompute_resources"),
        (0x00580540, "trade_net_set_unit_path"),
        (0x004c0690, "city_upgrade_type"),
        (0x004c0f00, "city_can_teleport"),
        (0x0055efa0, "player_can_do_worker_job"),
        (0x0055eeb0, "player_has_resources_for_job"),
        (0x00467c70, "unit_can_build_railroad_at"),
        (0x005d7080, "map_colony_blocked"),
        (0x005f3160, "map_city_site_blocked"),
        (0x005d8400, "map_near_fresh_water"),
        (0x004ed0c0, "main_screen_redraw_tile"),
        (0x004de210, "main_screen_extend_dirty"),
        (0x005ba1d0, "unit_update_sight"),
        (0x006027c0, "window_refresh"),
        (0x004b8740, "city_show_production_done"),
        (0x00538fe0, "game_wonder_built"),
        (0x004b9950, "city_do_production"),
        (0x004c9860, "building_civilopedia_kind"),
        (0x004cbba0, "civilopedia_link"),
        (0x004cbab0, "civilopedia_find_key"),
        (0x0049e050, "advisor_mouse_move"),
        (0x0049dfc0, "advisor_click"),
        (0x0049e0f0, "advisor_draw"),
        (0x0049e350, "advisor_poll"),
        (0x0049e430, "advisors_hover_tabs"),
        (0x0055a430, "player_text_color"),
        (0x005cda40, "text_spread"),
        (0x0050e6a0, "deal_item_text"),
        (0x0052e230, "foreign_advisor_destruct"),
        (0x0061c620, "text_param_link"),
        (0x0060f760, "popup_construct"),
        (0x00610dd0, "popup_checked"), (0x00610dc0, "popup_set_checked"),
        (0x00601e20, "form_construct"),
        (0x00601f20, "form_destruct"),
        (0x00425a60, "popup_destruct"),
        (0x0049fc50, "get_popup_form"),
        (0x0055a210, "player_civ_adjective"),
        (0x0055a240, "player_civ_noun"),
        (0x005565b0, "main_gui_show_notice"),
        (0x004c2040, "citizen_list_add"),
        (0x004abd90, "citizen_init"),
        (0x0060e7f0, "text_reader_base_destruct"),
        (0x005a3910, "spaceship_screen_update"),
        (0x0055cb20, "player_set_capital"),
        (0x004c1f20, "date_construct_turn"),
        (0x00539010, "game_set_wonder_city"),
        (0x00538ff0, "game_set_wonder_built"),
        (0x0058b5d0, "replay_add"),
        (0x0055cf10, "player_recompute_maintenance"),
        (0x004b32f0, "city_improvement_gold"),
        (0x004c2350, "player_set_treasury"),
        (0x004b5050, "city_can_take_outside_shields"),
        (0x004b3340, "city_improvement_shields"),
        (0x005cf640, "wonder_movie_play"),
        (0x0047a430, "popup_form_set_text"),
        (0x0055c9a0, "player_wonder_golden_age"),
        (0x00561580, "player_can_research"),
        (0x00475460, "mp_unlock_technology"),
        (0x00561860, "player_unlock_technology"),
        (0x0057de90, "trade_net_recompute_city_connections"),
        (0x0055a560, "player_recompute_auto_improvements"),
        (0x00561290, "player_recompute_gains"),
        (0x005612f0, "player_recompute_economy"),
        (0x005d8520, "map_sea_direction"),
        (0x0055f9f0, "player_place_barbarian_camp"),
        (0x0055b540, "player_check_contact"),
        (0x00560160, "player_collect_income"),
        (0x0055dfd0, "player_pay_unit_maintenance"),
        (0x0055cfb0, "player_improvements_maintenance"),
        (0x0055d310, "player_units_maintenance"),
        (0x00560280, "player_sell_improvement"),
        (0x00562200, "player_advance_research"),
        (0x00560050, "player_update_cities_and_units"),
        (0x0055cbb0, "player_choose_government"),
        (0x005007b0, "player_war_weariness"),
        (0x0055ce50, "player_start_revolution"),
        (0x004f8e20, "culture_add_turn"),
        (0x00500ad0, "player_update_war_weariness"),
        (0x00560320, "player_limit_rates"),
        (0x0057cda0, "palace_add_levels"),
        (0x0057cd30, "palace_can_upgrade"),
        (0x0057cd10, "palace_upgrade"),
        (0x0057c8a0, "palace_view_show"),
        (0x00495f80, "player_in_game"),
        (0x0055d550, "player_cities_gold"),
        (0x0055d6f0, "player_cities_corruption"),
        (0x0055d600, "player_gold_paid"),
        (0x005625d0, "player_choose_research"),
        (0x00475390, "mp_send_research"),
        (0x004cbe10, "civilopedia_open"),
        (0x0052b170, "espionage_screen_open"),
        (0x005d3030, "map_reveal"),
        (0x00523080, "era_splash_show"),
        (0x00406b40, "unit_refresh_art"),
        (0x00501760, "player_city_for_message"),
        (0x00449530, "player_suggest_research"),
        (0x005995a0, "scenario_researcher_name"),
        (0x00619c10, "context_menu_construct"),
        (0x00619db0, "context_menu_make_window"),
        (0x00619d30, "context_menu_destruct"),
        (0x005f7e50, "sprite_construct"),
        (0x006208a0, "picker_construct"),
        (0x006214b0, "picker_set_parent"),
        (0x00621c50, "picker_add"),
        (0x00621610, "picker_select"),
        (0x00620a30, "picker_destruct"),
        (0x0061c690, "text_param_list"),
        (0x0054cb90, "scroll_bar_defaults_small"),
        (0x0054caf0, "scroll_bar_defaults_large"),
        (0x005a67f0, "tech_picture"),
        (0x00614d90, "popup_picture_set"),
        (0x004cbbf0, "civilopedia_link_record"),
        (0x004cbbc0, "civilopedia_link_kind"),
        (0x0049d070, "advisors_open"),
        (0x0058a900, "remark"),
        (0x0058c490, "replay_screen_construct"), (0x004e8760, "menu_unit_items_construct"),
        (0x00405d40, "unit_art_construct"), (0x005b2590, "flak_units_construct"),
        (0x0053e200, "history_book_destruct"), (0x004a89d0, "campaign_record_construct"),
        (0x004a9cd0, "campaign_screen_destruct"), (0x004a8c80, "campaign_record_destruct"),
        (0x004f8b20, "credits_destruct"), (0x00528db0, "espionage_screen_destruct"),
        (0x0056c590, "game_menu_destruct"),
        (0x00541fa0, "history_destruct"), (0x00541ac0, "victory_status_destruct"),
        (0x0058c630, "replay_screen_destruct"),
        (0x0049e920, "notice_popup_destruct"), (0x00522f50, "era_splash_destruct"),
        (0x0052bcf0, "unused_form_destruct"), (0x005aa780, "tile_info_destruct"),
        (0x005b08d0, "tutorial_destruct"), (0x005cfec0, "wonder_movie_destruct"),
        (0x0058b110, "replay_construct"),
        (0x0060fdf0, "popup_reset"),
        (0x0060f070, "table_destruct"),
        (0x00425850, "popup_choices_destruct_members"),
        (0x0060bfc0, "list_part_destruct"),
        (0x00423270, "arena_list_destruct"),
        (0x005f7e80, "sprite_release"),
        (0x00416000, "button_destruct"),
        (0x005f78d0, "arena_destruct"),
        (0x005b6820, "unit_choose_stealth_target"),
        (0x005b8b50, "unit_after_win"),
        (0x005c59b0, "unit_disembark"),
        (0x005c5420, "unit_disembark_passengers"),
        (0x005bcc90, "unit_add_to_army"),
        (0x004736b0, "mp_send_leave_group"),
        (0x00473d00, "mp_send_war"),
        (0x0047a780, "unit_id_list_append"),
        (0x00475c20, "mp_send_attack"),
        (0x00469b70, "mp_fight"),
        (0x004e6c30, "main_screen_redraw_explored_tile"),
        (0x004e69d0, "main_screen_unit_on_screen"),
        (0x00501f20, "player_declare_war"),
        (0x0055a370, "player_leader_gender"),
        (0x00563410, "player_capture_city"),
        (0x0056afb0, "player_spawn_at_capital"),
        (0x0053aa50, "government_leader_title"),
        (0x00539d60, "race_player"),
        (0x0057ccd0, "palace_earn_upgrade"),
        (0x005d6360, "map_remove_radar_tower"),
        (0x005d6430, "map_remove_outpost"),
        (0x004e6b50, "main_screen_draw_tile"),
        (0x004dcaf0, "main_screen_hut_message"),
        (0x005f3e70, "map_resource_count"),
        (0x005f3e80, "map_set_resource_count"),
        (0x00442480, "game_city_site_value"),
        (0x005663c0, "player_create_city"),
        (0x0055f7b0, "player_hut_unit_type"),
        (0x00561620, "player_tech_chain_depth"),
        (0x00470bd0, "mp_send_city"),
        (0x00475240, "mp_send_city_owner"),
        (0x004720b0, "mp_send_city_name"),
        (0x00471370, "mp_send_capture"),
        (0x004066e0, "map_direction"),
        (0x004b9f60, "city_add_population"),
        (0x00405890, "animation_info_has"),
        (0x004068e0, "unit_set_worker_animation"),
        (0x004069c0, "unit_clear_worker_animation"),
        (0x005dbec0, "tile_mining_bonus"),
        (0x005dbf10, "tile_road_bonus"),
        (0x0057f130, "trade_net_tile_connected"),
        (0x00566d50, "player_add_airbase"),
        (0x00567080, "player_add_radar_tower"),
        (0x005673a0, "player_add_outpost"),
        (0x005dad00, "airfield_construct"),
        (0x005db7d0, "radar_tower_construct"),
        (0x005db230, "outpost_construct"),
        (0x005dad80, "airfield_place"),
        (0x005db850, "radar_tower_place"),
        (0x005db2b0, "outpost_place"),
        (0x004ed120, "main_screen_watches_unit_at"),
        (0x004b3220, "city_has_improvements"),
        (0x004c11e0, "city_air_defence"),
        (0x0052c7a0, "path_finder_in_range"),
        (0x004a4520, "fighter_air_combat"),
        (0x005cb2a0, "unit_animate_interception"),
        (0x005ca860, "unit_animate_strike"),
        (0x005c8280, "unit_animate_air_drop"),
        (0x005c8930, "unit_animate_paradrop"),
        (0x00576cd0, "vector_out_of_range"),
        (0x00473f80, "mp_send_unit_action"),
        (0x00476110, "mp_send_rebase"),
        (0x00474c30, "mp_send_interception"),
        (0x00470700, "mp_send_unit_moved"),
        (0x00469590, "mp_unit_busy"),
        (0x004f02c0, "animator_drop_unit"),
        (0x004ef740, "animator_forget_unit"),
        (0x00406200, "unit_animation_release"),
        (0x0046be30, "mp_holds_unit"),
        (0x0046be70, "mp_forget_unit"),
        (0x0055a020, "player_unit_type_lost"),
        (0x0055c830, "player_set_science_age"),
        (0x0053a860, "player_anarchy_length"),
        (0x0055cd60, "player_set_government"),
        (0x0055c8c0, "player_start_golden_age"),
        (0x00425a30, "popup_choices_destruct"),
        (0x004731e0, "mp_start_revolution"),
        (0x0044a950, "unit_has_military_ability"),
        (0x0056d480, "map_military_owner_at"),
        (0x004be970, "city_do_upkeep"),
        (0x005daeb0, "airbase_reset_airlift"),
        (0x004b3c30, "city_plague_turn"),
        (0x004b4090, "city_plague_end"),
        (0x005d5d00, "map_resource_runs_out"),
        (0x004b3700, "city_catch_plague"),
        (0x004216a0, "city_form_show"),
        (0x005f3320, "map_resource_site_ok"),
        (0x005da5e0, "tile_start_effect"),
        (0x005da7a0, "tile_stop_effect"),
        (0x004f4040, "volcano_lava"),
        (0x005e8d00, "terrain_name"),
        (0x0058bf70, "lava_resize"),
        (0x004f72e0, "lava_out_of_range"),
        (0x005f2df0, "map_camp_site_ok"),
        (0x00602230, "form_clear"),
        (0x00605010, "window_open"),
        (0x005564b0, "main_gui_close"),
        (0x004f0550, "animator_end_messages"),
        (0x0055a340, "player_civ_formal_name"),
        (0x00610b30, "popup_add_text"),
        (0x0061faa0, "text_field_init"),
        (0x00578780, "map_view_update"),
        (0x0056b5e0, "player_ai_greet"),
        (0x0056b680, "player_ai_propose"),
        (0x00505f40, "diplomacy_form_do_diplomacy"),
        (0x004f1b60, "game_check_victory"),
        (0x004f6810, "game_united_nations_vote"),
        (0x004dfb90, "main_screen_end_human_turn"),
        (0x004e26a0, "main_screen_new_game"),
        (0x005508c0, "game_prepare_start"),
        (0x00626a20, "game_prepare_screens"),
        (0x0054f5d0, "game_start"),
        (0x004eb8a0, "main_screen_start_turns"),
        (0x005780e0, "map_view_lay_out"),
        (0x0053e860, "history_book_start"),
        (0x005574d0, "main_gui_start"),
        (0x005d1ea0, "map_place_scenario_things"),
        (0x004e3210, "main_screen_debug_start"),
        (0x00609ba0, "window_shown"),
        (0x00601f80, "form_reset"),
        (0x004de6e0, "input_pause"),
        (0x004de6c0, "input_resume"),
        (0x0054d840, "game_start_single"),
        (0x006205d0, "timer_set"),
        (0x004695f0, "mp_run_game"),
        (0x0047b520, "mp_host_end"),
        (0x00626860, "pump_messages_idle"),
        (0x006051c0, "window_close"),
        (0x00424c50, "city_form_order_text"),
        (0x00535ea0, "sound_stop"),
        (0x0059fd80, "game_reset"),
        (0x00535f00, "game_cleanup"),
        (0x00593c30, "autosave"),
        (0x00592c50, "save_game_dialog"),
        (0x004f5550, "game_people_turns"),
        (0x004f5ef0, "perform_interturn"),
        (0x004f4f70, "player_reset_unit_animations"),
        (0x004f4ea0, "player_fortify_unit_animations"),
        (0x00446840, "player_begin_turn"),
        (0x00445ea0, "player_review_units"),
        (0x00472190, "mp_unit_set_state"),
        (0x00471a20, "mp_unit_wake"),
        (0x004addc0, "city_reaches_capital"),
        (0x004380f0, "player_ai_warn_intruder"),
        (0x00438370, "player_ai_threaten_intruder"),
        (0x004397f0, "player_ai_choose_war"),
        (0x00439a10, "player_ai_propose_trade"),
        (0x00440e10, "player_ai_would_meet_with"),
        (0x0043d160, "player_ai_offer_peace"),
        (0x0043b880, "player_ai_demand_tribute"),
        (0x0043d8c0, "player_ai_offer_pact"),
        (0x0043dbc0, "player_ai_offer_alliance"),
        (0x0043de10, "player_ai_offer_embargo"),
        (0x0056b450, "player_queue_ai_contact"),
        (0x0056b4a0, "player_queue_ai_deal"),
        (0x004dfb10, "main_screen_player_sits_out"),
        (0x004dfab0, "main_screen_skip_units"),
        (0x00449b20, "player_run_unit_orders"),
        (0x006268c0, "pump_messages"),
        (0x00441f10, "game_ai_diplomacy"),
        (0x0053e900, "history_book_show"),
        (0x00441f80, "game_power_ranking"),
        (0x0055a510, "player_has_wonder"),
        (0x00538480, "game_update_score_averages"),
        (0x00542230, "history_record_turn"),
        (0x00406120, "unit_art_refresh"),
        (0x005b04f0, "deferred_deletions_flush"),
        (0x005604b0, "player_do_production_phase"),
        (0x004f5250, "world_plague"),
        (0x004f4380, "world_climate"),
        (0x004f4cb0, "world_resource_upkeep"),
        (0x004f5040, "world_mark_culture_leaders"),
        (0x004f73e0, "history_years_since"),
        (0x00561220, "player_begin_unit_turns"),
        (0x005c7700, "unit_start_turn"),
        (0x004b1dc0, "city_requires_improvement_to_grow"),
        (0x004b1f90, "city_count_improvements_with_flag"),
        (0x004ae2a0, "city_set_up"),
        (0x004acf40, "city_add_or_remove_improvement"),
        (0x005d4830, "territory_recompute_borders"),
        (0x00578e90, "map_view_refresh"),
        (0x0057e320, "trade_net_add_city"),
        (0x004ac590, "city_base_construct"),
        (0x004afab0, "city_set_production"),
        (0x00535d20, "play_city_sound"),
        (0x00437e30, "city_get_order"),
        (0x004baaf0, "city_reset_specialists"),
        (0x0055cd00, "city_force_resettlement"),
        (0x004acd20, "city_zoom_to"),
        (0x004ac310, "city_ctpg_construct"),
        (0x004abe90, "citizen_update_resistance"),
        (0x004484c0, "player_recompute_landmasses"),
        (0x0046f7e0, "mp_forget_city"),
        (0x00500830, "player_cancel_deals"),
        (0x00503a10, "player_cancel_pact"),
        (0x005025b0, "player_make_peace"),
        (0x00501cd0, "player_make_contact"),
        (0x0055e9b0, "player_trade_route_to"),
        (0x00475670, "mp_send_diplomacy"),
        (0x004f0e60, "game_end"),
        (0x00499940, "mp_close"),
        (0x004dce90, "main_screen_civ_destroyed"),
        (0x0046f880, "mp_drop_player"),
        (0x00448790, "player_cities_rush_unit"),
        (0x0043a790, "player_expire_deals"),
        (0x00473b50, "mp_send_relation"), (0x00475d00, "mp_send_end_deal_item"),
        (0x0055e940, "player_exchanges_resource_with"), (0x00443a40, "game_ai_trade_margin"),
        (0x005e2420, "game_setup_has_alliances"), (0x0043a5d0, "player_ai_add_gold"),
        (0x00590030, "serialize_game_data"), (0x0059a270, "scenario_record_size"), (0x00538ef0, "game_record_size"),
        (0x00559e30, "player_record_size"), (0x005d9740, "map_world_record_size"),
        (0x00542670, "history_record_size"), (0x0058b580, "replay_record_size"), (0x00591e20, "save_size"),
        (0x005fa8d0, "sound_is_playing"), (0x005fa500, "sound_fade_out"), (0x00535fb0, "map_music_stop"),
        (0x00536080, "initialize_map_music"), (0x004dba70, "main_screen_select_unit"),
        (0x004df9e0, "main_screen_center_on"), (0x004df700, "main_screen_scroll_to"),
        (0x00558700, "message_log_progress"), (0x0058ff50, "units_set_animations"),
        (0x00626920, "flush_paint_messages"), (0x00592380, "save_file_dialog"), (0x00591bb0, "save_game"),
        (0x004a0180, "file_window_create"), (0x00629210, "file_browser_save"), (0x00629440, "file_browser_load"),
        (0x005920e0, "load_game"), (0x0048fa60, "mp_send_game_setup"),
        (0x005df2b0, "date_format"), (0x005df5d0, "date_format_current"),
        (0x00594ff0, "scenario_read_buildings"), (0x005951c0, "scenario_read_continents"),
        (0x005952c0, "scenario_read_difficulties"), (0x005958f0, "scenario_read_espionage"),
        (0x00595ae0, "scenario_read_governments"), (0x00595b80, "scenario_read_leaders"),
        (0x00595c40, "unit_types_read"), (0x005961f0, "scenario_read_civilizations"),
        (0x005963a0, "scenario_read_rules"), (0x00596490, "terrains_read"),
        (0x00596990, "scenario_read_worker_jobs"),
        (0x00596ce0, "scenario_read_tiles"), (0x00596de0, "scenario_read_units"),
        (0x00596ef0, "scenario_read_world_characteristics"), (0x00596f80, "scenario_read_world_map"),
        (0x00596fd0, "scenario_read_world_sizes"), (0x0052d2c0, "flavors_read"),
        (0x00599cf0, "scenario_swap_players"), (0x005eb1e0, "world_characteristics_read"),
        (0x005f3a30, "world_map_reset"), (0x005f41b0, "world_map_read"), (0x005f3cc0, "map_allocate_tiles"),
        (0x005ea1f0, "tile_read_biq"), (0x005e0e90, "continent_construct"), (0x005e0f30, "continent_reset"),
        (0x005e0fe0, "continent_read"), (0x005d8cb0, "map_clear_continents"), (0x005d8cd0, "map_add_continent"),
        (0x005d8dc0, "map_finish_continents"),
        (0x00597790, "scenario_write_cities"), (0x00597800, "scenario_write_colonies"),
        (0x00597870, "scenario_write_continents"), (0x00597910, "scenario_write_game_setup"),
        (0x00597960, "scenario_write_leaders"), (0x005979d0, "scenario_write_civilizations"),
        (0x00597a50, "scenario_write_start_locations"), (0x00597ac0, "scenario_write_techs"),
        (0x00597b30, "scenario_write_terrains"), (0x00597bb0, "scenario_write_worker_jobs"),
        (0x00597c20, "scenario_write_tiles"), (0x00597ca0, "scenario_write_units"),
        (0x00597d10, "scenario_write_world_characteristics"), (0x00597d60, "scenario_write_world_map"),
        (0x00597db0, "scenario_write_world_sizes"), (0x0059a5e0, "scenario_save_to_stream"),
        (0x0059a440, "scenario_load_from_stream"), (0x0059b030, "scenario_load"),
        (0x00598580, "scenario_resolve"), (0x004c59e0, "map_resource_sprite"), (0x005fc710, "surface_init"),
        (0x005fc5f0, "surface_release"),
        (0x005fc820, "pcx_read"), (0x005f8080, "sprite_copy_surface"), (0x005f7f90, "sprite_from_surface"),
        (0x006021e0, "window_set_rect"), (0x00609d90, "window_set_host"), (0x00607260, "window_show"),
        (0x0060b050, "button_create"), (0x0060b370, "button_set_tooltip"), (0x0055a270, "player_leader_name"),
        (0x00615e80, "list_box_clear"), (0x00618a10, "list_box_add"), (0x00615f20, "list_box_select"),
        (0x0060c4b0, "window_set_bounds"), (0x0060ca60, "window_set_font"), (0x0060ca90, "window_set_text_color"),
        (0x004256f0, "city_form_building_icon"), (0x0054cad0, "font_get"), (0x0059b480, "scenario_reload"), (0x0059ed20, "scenario_screen_describe"),
        (0x0060e6b0, "text_open"), (0x0060e6d0, "text_read_line"), (0x0060e6a0, "text_close"),
        (0x00628af0, "language_set"), (0x005506a0, "labels_load"), (0x00610aa0, "popup_set_cancel_text"),
        (0x00610a10, "popup_set_ok_text"), (0x0054b9a0, "startup_load_art"), (0x0054d3e0, "fonts_init"),
        (0x00613760, "script_set_path"), (0x0060cb20, "control_set_default_fonts"),
        (0x00613ae0, "popup_set_heading_fonts"), (0x006139e0, "popup_set_default_fonts"),
        (0x0060b2b0, "button_set_default_fonts"), (0x0062bbb0, "font_table_create"),
        (0x0062bd60, "font_table_get"), (0x0062c7b0, "font_set_default"), (0x006031b0, "window_frame_set_defaults"),
        (0x0054cc30, "ui_styles_init"),
    ]);
}

fn late_1(t: &mut Tables) {
    // The AI's value of a deal's (#205), by the AI's own code.
    t.stubs_list(&[
        (0x00438470, "player_ai_adjust_value"),
        (0x00449590, "player_ai_map_value"), (0x00448bf0, "player_ai_tech_value"),
        (0x0055ec40, "player_can_import_from"), (0x0055e700, "player_uses_received_resource"),
    ]);
    t.stubs_list(&[
        (0x00472c90, "mp_send_espionage"), (0x004f8c50, "culture_opinion"),
        (0x0044a630, "player_ai_propaganda_target"), (0x0044a800, "player_ai_sabotage_target"),
        (0x00526870, "espionage_establish_embassy"), (0x00526c00, "espionage_investigate_city"),
        (0x00526da0, "espionage_steal_tech"), (0x00527470, "espionage_steal_world_map"),
        (0x00527870, "espionage_plant_spy"), (0x00527bb0, "espionage_steal_plans"),
        (0x00527fc0, "espionage_spread_propaganda"), (0x005283e0, "espionage_sabotage_production"),
        (0x00528800, "espionage_expose_spy"), (0x0055b3a0, "player_reveal_map"),
        (0x004bcff0, "city_recompute_happiness"), (0x0044a5b0, "player_best_tech_from"),
    ]);
    t.stubs_list(&[
        (0x005b2f10, "unit_set_escortee"), (0x0044ce50, "unit_find_transport"),
        (0x0044e610, "unit_ai_wait_for_escorts"), (0x005b34c0, "unit_found_city"),
        (0x005b39d0, "unit_join_city"), (0x005bc300, "unit_disband"), (0x005c5110, "unit_load"),
        (0x005676c0, "player_optimal_city_count"), (0x0044d450, "unit_site_unclaimed"),
        (0x005d7180, "map_food_yield_at"), (0x005d75f0, "map_shield_yield_at"),
        (0x005d7ad0, "map_commerce_yield_at"),
        (0x004b4dd0, "city_can_draft"), (0x004b4f70, "city_draft"), (0x004b6010, "city_hurry"),
        (0x00566140, "player_research_turns"), (0x005b5280, "unit_attack_tile"), (0x00466a60, "unit_take_order"),
        (0x0044d610, "unit_ai_seek_city"), (0x0044dd00, "unit_ai_seek_victory_location"),
        (0x0044fae0, "unit_ai_barbarian"), (0x004507b0, "unit_ai_offence"), (0x00452510, "unit_ai_defence"),
        (0x00455140, "unit_ai_move_artillery"), (0x00455690, "unit_ai_explore"), (0x004557d0, "unit_ai_army"),
        (0x004566e0, "unit_ai_cruise_missile"), (0x00456840, "unit_ai_air_bombard"),
        (0x004579e0, "unit_ai_air_defence"), (0x00458120, "unit_ai_naval_power"),
        (0x00459ce0, "unit_ai_air_transport"), (0x0045a170, "unit_ai_naval_transport"),
        (0x0045bf90, "unit_ai_carrier"), (0x0045fed0, "unit_ai_move_leader"), (0x004602c0, "unit_ai_nuke"),
        (0x00460540, "unit_ai_icbm"), (0x00460620, "unit_ai_naval_missile"), (0x00460ee0, "unit_ai_king"),
        (0x005c2e80, "unit_sacrifice"),
    ]);
}

fn late_2(t: &mut Tables) {
    t.stubs_list(&[
        (0x004a46a0, "fighter_finish_air_combat"), (0x005c9f10, "unit_animate_air_combat"),
    ]);
    // The strike order's effects and animations are compared as calls; each
    // rewritten callee is checked as a root, with its real queries and RNG.
    for (addr, name, n, this, bytes) in STRIKE_STUBS {
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this_if(*this).game().bytes(bytes));
        t.stub(*addr, name);
    }
    // A scenario's map (map_scenario.rs, #225): what its functions call that
    // needs the rest of the process (the progress dialog, the resources'
    // counts, the tiles' survey, the redraws, the game's array per landmass,
    // the trade network's set-up, a colony, a victory location and the
    // generator's start locations), and their own steps, whose tests the
    // callers' tests leave to them.

    for (addr, name, n, this) in SCENARIO_STUBS {
        t.stub(*addr, name);
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this_if(*this).game());
    }
    // The generation's start locations take two flags as bytes, which slot
    // 0x74 pushes with what its registers held above them.
    t.game_mut("map_place_start_locations").bytes = vec![0, 3];
}

fn late_3(t: &mut Tables) {
    // The victory check's and the hotseat vote's (civ3/game/victory.cpp, #232):
    // the victory movie, the network's election and its request of the game's
    // end, and the parts of the popups' destructors they inline, whose objects
    // the popups' stubs never built.

    for (addr, name, n) in VICTORY_STUBS {
        t.stub(*addr, name);
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this().game());
    }
    // The generation's sequence and the new game (#226): the steps that slot
    // 0x74 calls directly, whose tests are their own; the generation that the
    // generated map calls; and what the setup, the start, a player's start and
    // the game's reset call that needs the rest of the process (the screen of the
    // players' choices, the preferences, the game's arrays and lists, the main
    // screen and the palaces' view) or has tests of its own (the start, a
    // player's start, the scenario's map). `bytes` are the arguments recorded by
    // their low byte, flags that a caller pushes with what its register held
    // above them.

    // A cdecl function's caller pops its arguments.
    for (addr, name, n, this, bytes) in NEW_GAME_STUBS {
        t.stub(*addr, name);
        // A cdecl function's caller pops its arguments.
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game().bytes(bytes));
    }
    // The screen of the players' choices fills the screen player's civilization
    // and the others' as a person chose them (map_scenario's setup-mode, at
    // marks::map_scenario::SETUP_CHOICES; its result too), where the state gives them.

    t.game("player_setup_screen_run", g(4, cat(&[&l(&[&format!("mov eax, dword ptr [{:#x}]",
        map_scenario::SETUP_CHOICES), "test eax, eax", "jz 6f", "push esi", "push edi", "push ecx", "mov esi, eax",
        "mov edi, dword ptr [esp+0x10]", "mov eax, dword ptr [esi+4]", "mov dword ptr [edi], eax",
        "mov edi, dword ptr [esp+0x14]", "lea esi, [esi+8]", "mov ecx, 32", "cld", "rep movsd", "pop ecx", "pop edi",
        "pop esi", &format!("mov eax, dword ptr [{:#x}]", map_scenario::SETUP_CHOICES), "mov eax, dword ptr [eax]",
        "ret 16", "6:"]), &RESULT, &l(&["ret 16"])])).this().game().bytes(&[3]));
    // The check that the GAME section allows a civilization: as the game's (none
    // listed allows any) where the state set up the section's list
    // (marks::map_scenario::PLAYABLE_SETUP holds its address), else a result.

}

fn late_4(t: &mut Tables) {
    t.game("game_setup_is_playable", g(1, cat(&[&l(&[&format!("cmp ecx, dword ptr [{:#x}]",
        map_scenario::PLAYABLE_SETUP), "jne 6f", "push esi", "push edx", "push edi", "mov eax, 1",
        "mov esi, dword ptr [ecx+0x10]", "test esi, esi", "jz 8f", "xor eax, eax", "mov edx, dword ptr [ecx+8]",
        "mov edi, dword ptr [esp+0x10]", "7:", "test esi, esi", "jle 8f", "cmp dword ptr [edx], edi", "jne 9f",
        "mov eax, 1", "jmp 8f", "9:", "add edx, 4", "dec esi", "jmp 7b", "8:", "pop edi", "pop edx", "pop esi",
        "ret 4", "6:"]), &RESULT, &l(&["ret 4"])])).this().game());
    // The end of the game's and retirement's (civ3/game/victory.cpp, #233): the
    // popups' closing, the turn timer's stop, the credits' music, the date's
    // time units at a turn (which read the GAME's time scale), the screens and
    // their loops (#59), and the high scores' and the campaigns' files (#165),
    // whose tests are their own.

    for (addr, name, n, this) in END_STUBS {
        t.stub(*addr, name);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // The governor's dialog's and the GameSpy connect's popup's (civ3/ui/governor.cpp,
    // gamespy_connecting.cpp, #317): the network game's message of the settings to the host,
    // and the dropped GameSpy SDK's peer (civ3/libs/gamespy.cpp), whose connect the popup's run
    // starts, whose think reports the failed connect to the popup's callback and which is never
    // connected.
    t.stub(0x004737c0, "mp_send_governor");
    t.game("mp_send_governor", g(4, rl(&["ret 16"])).this().game());
    t.stub(0x00622970, "gamespy_peer_think");
    t.game("gamespy_peer_think", g(1, rl(&["ret"])).game());
    t.stub(0x00622450, "gamespy_peer_connect");
    t.game("gamespy_peer_connect", g(7, l(&["xor eax, eax", "ret"])).game().returns(answers::one_of(&[0],
        "GameSpy is dropped: its connect, which the game starts without blocking, reports its failure on the next \
         think (civ3/libs/gamespy.cpp's peerConnect)")));
    t.stub(0x00622620, "gamespy_peer_is_connected");
    t.game("gamespy_peer_is_connected", g(1, l(&["xor eax, eax", "ret"])).game().returns(answers::one_of(&[0],
        "GameSpy is dropped: its peer never connects (civ3/libs/gamespy.cpp's peerIsConnected)")));
    // The interface's (civ3/ui/, #241): what its windows, buttons, popups and
    // menus call of the window and the form that needs the rest of the process
    // (the window's constructors, its making), whose arguments the call log
    // has.
    // The map's drawing (civ3/ui/map_renderer.cpp, map_view.cpp and
    // animator.cpp): the surfaces' lines, clips, styles and texts, the
    // cities' boxes' colours, icons and OpenGL frames, and what the
    // animator draws and steps.
    // The city screen's (civ3/ui/city_form.cpp): its lists, art,
    // animations, sounds, tips, the regions the mouse is over and
    // what it highlights, and the commands it passes on.
    // The advisors' (civ3/ui/advisors.cpp): what an advisor says.
    // The diplomacy screen's (civ3/ui/diplomacy_form.cpp).
    // The diplomacy screen's clicks (civ3/ui/diplomacy_click.cpp): a
    // player's units sent out of another's territory, the network's
    // messages of that, of an offer and of an acceptance, and a popup's
    // layout before it is placed.
    // The diplomacy screen's opening (diplomacy_form_do_diplomacy):
    // its popups, the leader's art, whom to meet and the network's
    // calls.
    // The front end's (civ3/ui/front_end.cpp): the main menu's screen,
    // music and the screens it resets, the preferences, the sound,
    // the scenarios' and saves' loads, the conquests, the credits,
    // the network game's setup, session and lobby, and the new game
    // and world setup screens' runs.
    // The context menu's (civ3/ui/context_menu_input.cpp): the blit
    // of a rectangle of a window to the screen, and the menu bar's
    // hover, with the mouse's place on the screen.
    // The list part's constructor, which the check box's calls.
    // The popup's choices' members (civ3/ui/popup_choices_parts.cpp):
    // their constructors, attaches, measures, resets and the setters
    // of their rows' allocation.

    // The start-up (0x004c8da0), which loads the explosions' palette into the
    // scenario, as its stub does from marks::scenario_life where a run's world
    // set it, and answers whether it failed (al).
    {
        use crate::marks::scenario_life::{PALETTE, PALETTE_FIELD, PALETTE_MARK, PALETTE_MARK_AT};
        t.stub(0x004c8da0, "scenario_start_up");
        t.game("scenario_start_up", g(0, cat(&[&l(&[
            &format!("cmp dword ptr [{PALETTE_MARK_AT:#x}], {PALETTE_MARK:#x}"), "jne 1f", "push eax",
            &format!("mov eax, dword ptr [{PALETTE:#x}]"), &format!("mov dword ptr [ecx+{PALETTE_FIELD:#x}], eax"),
            "pop eax", "1:",
        ]), &rl(&["ret"])])).this().game());
    }
    // The pooled field of the global text reader's line (0x0060e700), whose
    // reads are stubs too: the line itself, where a state has one.
    t.stub(0x0060e700, "text_read_field_pooled");
    t.game("text_read_field_pooled", g(0, l(&[&format!("mov eax, dword ptr [{TEXT_LINE_AT:#x}]"), "ret"])).game());
    for (addr, name, n, this) in UI_STUBS {
        t.stub(*addr, name);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // How far a city's units were drawn (city_draw_units, thiscall: the surface, the rectangle, the units
    // to skip, drawn_at, compact and more), which the military advisor's city rows read after the call:
    // written through drawn_at where it is given, as the function always does before it returns
    // (civ3/ui/city_draw.cpp), a whole number of 0x20-wide icons that fit in the rectangle's width, up to
    // 15, by the queue's value.
    t.game("city_draw_units", g(6, cat(&[&RESULT, &l(&["push edx", "push ecx", "push eax",
        "mov edx, dword ptr [esp+0x14]", "mov ecx, dword ptr [edx+8]", "sub ecx, dword ptr [edx]", "sar ecx, 5",
        "and eax, 0xf", "cmp eax, ecx", "jle 1f", "mov eax, ecx", "1:", "test eax, eax", "jge 2f", "xor eax, eax", "2:",
        "shl eax, 5", "mov edx, dword ptr [esp+0x1c]", "test edx, edx", "jz 3f", "mov dword ptr [edx], eax", "3:",
        "pop eax", "pop ecx", "pop edx", "ret 24"])])).this().game());
    // The local player's slot, as a network game has it (1 to 7, or 0 for none: 0x00495ab0), the only game
    // its one tested caller asks it in (error_message's is_multiplayer).
    t.game("mp_local_player_slot", g(0, rl(&["and eax, 7", "ret"])).game());
    // A city's start of work on a tile, where a state marks it (marks::working).
    t.game("city_start_working_tile", g(1, cat(&[&l(&[&format!("cmp dword ptr [{:#x}], {:#x}", working::WORKING_MARK, working::WORKING_MAGIC),
        "jne 9f", "push esi", "push edi", "push ebx", "mov esi, dword ptr [ecx+0xe0]", "mov edi, dword ptr [ecx+0xec]", "xor ebx, ebx",
        "1:", "cmp ebx, edi", "jg 8f", "mov eax, dword ptr [esi+ebx*8+4]", "test eax, eax", "jz 2f", "cmp byte ptr [eax+4], 0", "jne 2f",
        "cmp byte ptr [eax+5], 0", "jne 2f", "mov edx, dword ptr [esp+16]", "mov byte ptr [eax+5], dl", "jmp 8f", "2:", "inc ebx", "jmp 1b",
        "8:", "pop ebx", "pop edi", "pop esi", "9:"]), &RESULT, &l(&["ret 4"])])).this().game());
    // A window's cursor takes the stack below its call as its original does: the four arguments and the call
    // of window_cursor_update (0x006044c2 to 0x006044dd) and that function's 0x18 bytes and three saves
    // (0x00606b74 to 0x00606b7e), 0x44 bytes, so that a caller's text there is overwritten as in the game.
    t.game("window_set_cursor", g(1, cat(&[&l(&["push edi", "push ecx", "push eax", "lea edi, [esp-0x38]",
        "mov ecx, 0x38", "xor eax, eax", "rep stosb", "pop eax", "pop ecx", "pop edi"]), &RESULT, &l(&["ret 4"])])).this().game());
    // A text's width: the queue's answer, or where a world marks it (ui::MEASURED_MARK) 8 pixels a letter, as
    // the drawing world's fonts measure.
    t.stub(0x005fe560, "surface_text_width");
    t.game("surface_text_width", g(1, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", ui::MEASURED_MARK, ui::MEASURED_MAGIC), "jne 5f",
        "push edi", "mov edi, dword ptr [esp+8]", "xor eax, eax", "1:", "cmp byte ptr [edi+eax], 0", "je 2f", "inc eax", "jmp 1b",
        "2:", "shl eax, 3", "pop edi", "5:", "ret 4"])).this().game());
    t.stub(0x004e3c60, "main_screen_tile_from_point");
    // The part of a city's box under a point (0x004eab10): the queue's, its city written where the pointer
    // says, none where it finds no box, else the one the state's pointer holds.
    t.stub(0x004eab10, "main_screen_city_box_at");
    t.game("main_screen_city_box_at", g(3, rl(&["cmp eax, -1", "jne 1f", "push edx", "mov edx, dword ptr [esp+16]",
        "mov dword ptr [edx], 0", "pop edx", "1:", "ret 12"])).this().game());
    // A frame of the message pump, whose message loop runs the timers' callbacks: the byte a state names
    // cleared (PUMP_CLEARS), as a map message's first second's callback clears its waiting.
    t.stub(0x00626830, "pump_frame");
    t.game("pump_frame", g(0, rl(&["push edx", &format!("mov edx, dword ptr [{PUMP_CLEARS:#x}]"), "test edx, edx",
        "jz 1f", "mov byte ptr [edx], 0", "1:", "pop edx", "ret"])).game());
    // A map message's place on the screen, which gives its rectangle (its 0x28) as the message's own code
    // does at both its returns (0x004d7e07, 0x004d7e96).
    t.stub(0x004d7dc0, "map_message_rect");
    t.game("map_message_rect", g(0, l(&["lea eax, [ecx+0x28]", "ret"])).this().game());
    // An animated unit's frame's rectangle at the view's corner, which gives the unit's rectangle on the
    // screen (its 0x25c) as the unit's own code does (0x005cbd4d, 0x005cbf43); and its drawing.
    t.stub(0x005cbc30, "unit_frame_rect");
    t.game("unit_frame_rect", g(3, l(&["lea eax, [ecx+0x25c]", "ret 12"])).this().game());
    t.stub(0x005cbf50, "unit_draw");
    t.game("unit_draw", g(4, rl(&["ret 16"])).this().game());
    // The tooltip taken away (0x00609d60), which loads ecx with the shown
    // tip's text (window_tooltip_text) before it tests it, and calls on
    // where there is one: its callers' ecx is not theirs after it.
    t.stub(0x00609d60, "tooltip_hide");
    t.game("tooltip_hide", g(0, rl(&[&format!("mov ecx, dword ptr [{:#x}]", civ3_gen::harness::game_place(0x00cad334)), "ret"])).game());
    // The diplomacy screen's deal made, whose argument is a bool: its callers set the low byte alone
    // (0x00517afb's sete cl).
    t.stub(0x005171f0, "diplomacy_form_accept_deal");
    t.game("diplomacy_form_accept_deal", g(1, rl(&["ret 4"])).this().game().bytes(&[0]));
    // The scroll bar's position's stub sets an edit field's bar's position as
    // the setter does (its bounds' clamp; the fixture's bars are not reversed),
    // whose paint scrolls until its caret's line is shown and reads the
    // position back (civ3/ui/edit_field_paint.cpp): its form's surface has
    // marks::ui::engine_edit_field_input::LINE_MARK at +0x24, which the engine never reads.
    // The others' bars are left as before.
    t.game("scroll_bar_set_position", g(1, rl(&[&format!("cmp dword ptr [ecx+0x298], {:#x}",
        ui::engine_edit_field_input::LINE_MARK), "jne 8f", "push edx", "mov edx, dword ptr [esp+8]",
        "cmp edx, dword ptr [ecx+0x580]", "jge 6f", "mov edx, dword ptr [ecx+0x580]", "jmp 7f", "6:",
        "cmp edx, dword ptr [ecx+0x584]", "jle 7f", "mov edx, dword ptr [ecx+0x584]", "7:",
        "mov dword ptr [ecx+0x58c], edx", "pop edx", "8:", "ret 4"])).this().game());
    // The wrap's stub gives a caller that asks for them (the edit field's,
    // civ3/ui/edit_field_paint.cpp; the others pass none) the starts of its
    // lines, its text's start and then every 4 + (its length & 15) characters
    // of it, at most 0x400 (its callers' locals), and their count, as the wrap
    // writes them: the same lines for each wrap of a text, as the game's for a
    // field's width (engine_edit_field_input::starts_of).
    t.game("surface_wrap", g(4, rl(&["cmp dword ptr [esp+12], 0", "je 9f", "cmp dword ptr [esp+16], 0", "je 9f",
        "push eax", "push ebx", "push esi", "push edi", "push ecx", "push edx", "mov esi, dword ptr [esp+28]",
        "mov edi, dword ptr [esp+36]", "mov dword ptr [edi], esi", "mov ecx, 1", "mov edx, esi", "1:",
        "cmp byte ptr [edx], 0", "je 2f", "inc edx", "jmp 1b", "2:", "mov ebx, edx", "sub ebx, esi", "and ebx, 0xf",
        "add ebx, 4", "3:", "lea eax, [esi+ebx]", "cmp eax, edx", "jae 4f", "cmp ecx, 0x400", "jae 4f",
        "mov esi, eax", "mov dword ptr [edi+ecx*4], esi", "inc ecx", "jmp 3b", "4:", "mov eax, dword ptr [esp+40]",
        "mov dword ptr [eax], ecx", "pop edx", "pop ecx", "pop edi", "pop esi", "pop ebx", "pop eax", "9:",
        "ret 16"])).this().game());
    // The edit field's limit's stub gives the field an empty text of its
    // limit, as the limit's setter does (the text field group's making reads
    // the text's length after it).
    t.game("text_field_set_limit", g(1, cat(&[&RESULT, &l(&["push eax", "push ecx", "mov ecx, dword ptr [esp+12]",
        "inc ecx"]), &alloc(false), &l(&["pop ecx", "mov dword ptr [ecx+0x1934], eax", "test eax, eax", "jz 1f",
        "mov byte ptr [eax], 0", "1:", "pop eax", "ret 4"])])).this().game());
    // The main menu's run leaves the player's choice in main_menu_choice, which
    // the game's start goes on by: one of its eleven (0 to 10, the last the
    // exit). main_menu.cpp's choose pumps messages until the choice is not
    // -1, so returning with no choice would invent a state its caller cannot see.
    // In main-loop worlds the finite user's script shares BACKS_OUT's budget:
    // choose exit after its remaining menu visits, rather than cycling the
    // random answer queue through credits or Hall of Fame forever.
    t.game("main_menu_choose", g(0, rl(&["and eax, 0xf", "cmp eax, 10", "jbe 4f", "mov eax, 10", "4:",
        "push edx", &format!("mov edx, dword ptr [{GAME_QUIT_MARK:#x}]"), &format!("sub edx, {GAME_QUIT_MAGIC:#x}"),
        "cmp edx, 8", "ja 5f", "test edx, edx", "jz 6f", &format!("dec dword ptr [{GAME_QUIT_MARK:#x}]"),
        "jmp 5f", "6:", "mov eax, 10", "5:", "pop edx",
        "mov dword ptr [{main_menu_choice}], eax", "ret"])).game());
    // The diplomacy screen's printing of a message (the AI's, or any of the
    // script's) leaves its text in temp_str, which the screen then takes: here
    // a text of its own, of two dwords.
    // A popup's layout leaves its size, which the diplomacy screen's question
    // of an amount places it by: within the screen's 1024 by 768.
    t.game("popup_prepare", g(0, rl(&["push eax", "and eax, 0x3ff", "mov dword ptr [ecx+0x1f94], eax", "pop eax",
        "push eax", "shr eax, 12", "and eax, 0x1ff", "mov dword ptr [ecx+0x1f98], eax", "pop eax", "ret"])).this().game());
    for name in ["diplomacy_form_print_ai_message", "diplomacy_form_print_message", "diplomacy_form_print_any_message"] {
        t.game(name, g(2, rl(&["mov dword ptr [{temp_str}], 0x6c6c6557", "mov dword ptr [{temp_str}+4], 0x2e", "ret 8"]))
            .this().game());
    }
}

fn late_5(t: &mut Tables) {
    // The third player whose regard of a player tips the advisors' words
    // (player_third_of_relation_1) is a player, 1 to 31, or none (-1), as the
    // search's (diplomacy_value.cpp's third_of) is, which its callers index the
    // players by. Only the world's players can be named: a random index of an
    // absent player makes the caller read a relation no game has.
    t.game("player_third_of_relation_1", g(1, rl(&["push edx", "xor edx, edx", &format!("mov ecx, {}",
        city_queries::PLAYERS), "div ecx", "mov eax, edx", "test eax, eax", "jnz 3f", "or eax, -1", "3:", "pop edx",
        "ret 4"])).this().game());
    // The animator's (animator.cpp): an animation's place on the screen into
    // its two outputs, two results, and the flags of where the view wraps,
    // which the callees read as bytes and the original passes from a register
    // whose upper bytes it leaves.
    // A new game's set-up (game_set_up), which answers whether the player
    // backed out of it (to the world setup, or the menu that game_start's loop
    // shows again), else plays it: where GAME_QUIT_MARK holds GAME_QUIT_MAGIC
    // plus a count (front_end.rs's main-loop), the player backs out at most that
    // many more times, as the screens' and the main loop's ends need a player
    // who does not back out for ever. The mark keeps the other tests, whose data
    // region holds random words there, as they were. GAME_QUIT_AT is quit_game's
    // address.


    t.game("game_set_up", g(1, BACKS_OUT.clone()).game());
    // And the menu's new game (main_menu_new_game, game_start's), whose answer
    // is the same: whether the player came back to the menu.
    t.game("main_menu_new_game", g(1, BACKS_OUT.clone()).game());
    // A network session's run (mp_session_run), which ends a pending join
    // (mp_join_pending, at GAME_JOIN_AT, cleared) where the mark is, as the
    // game's does, so that the main loop shows the menu after it.

    t.game("mp_session_run", g(0, rl(&["push edx", &format!("mov edx, dword ptr [{GAME_QUIT_MARK:#x}]"),
        &format!("sub edx, {GAME_QUIT_MAGIC:#x}"), "cmp edx, 8", "ja 9f",
        &format!("mov edx, dword ptr [{GAME_JOIN_AT:#x}]"), "mov byte ptr [edx], 0", "9:", "pop edx",
        "ret"])).this().game());
    // The default rules' load (scenario_load_default) where the mark is: they
    // load, as an install has them, but where the player has quit already. A
    // quick start whose load fails shows the menu's loop again at once, without
    // end but for a quit.
    t.game("scenario_load_default", g(1, rl(&["push edx", &format!("mov edx, dword ptr [{GAME_QUIT_MARK:#x}]"),
        &format!("sub edx, {GAME_QUIT_MAGIC:#x}"), "cmp edx, 8", "ja 9f",
        &format!("mov edx, dword ptr [{GAME_QUIT_AT:#x}]"), "cmp dword ptr [edx], 0", "jne 9f", "xor eax, eax", "9:",
        "pop edx", "ret 4"])).this().game());
    t.game("animator_place", g(6, cat(&[&l(&["push edx", "mov edx, dword ptr [esp+8]"]), &RESULT,
        &l(&["mov dword ptr [edx], eax", "mov edx, dword ptr [esp+12]"]), &RESULT, &l(&["mov dword ptr [edx], eax",
        "pop edx", "ret 24"])])).this().game().bytes(&[4, 5]));
    // The advisors' evaluation of a script's condition (advisors.cpp's
    // scripts) writes its two results, which the scripts' callers read: an
    // advisor of the six tabs' (0 to 5) and a mood of the four (0 to 3), as
    // the function finds them or 0 (civ3/ui/advisors.cpp, advisors_evaluate).
    t.game("advisors_evaluate", g(3, cat(&[&l(&["push edx", "mov edx, dword ptr [esp+12]"]), &RESULT,
        &l(&["and eax, 7", "cmp eax, 5", "jbe 1f", "sub eax, 4", "1:", "mov dword ptr [edx], eax", "mov edx, dword ptr [esp+16]"]), &RESULT,
        &l(&["and eax, 3", "mov dword ptr [edx], eax", "pop edx"]), &RESULT, &l(&["ret 12"])])).this().game());
    // The front end's stubs whose flag is a byte that its callers push with
    // what they like above it: a new game's (world_setup_run's 2nd,
    // world_setup_load_art's), a new game's list (player_setup_list_civs) and a
    // LAN's (gamespy_connect), and the Civilopedia's remembering of a page (civilopedia_show_entry's 2nd).
    for (name, at) in [("world_setup_run", 1), ("world_setup_load_art", 1), ("player_setup_list_civs", 0),
                       ("gamespy_connect", 0), ("civilopedia_show_entry", 1)] {
        t.game_mut(name).bytes = vec![at];
    }
    civilopedia_constructors(t);
}

fn late_6(t: &mut Tables) {
    // Whom the player meets: one of the first players, or none (-1).
    t.game("diplomacy_form_choose_player", g(1, rl(&["and eax, 3", "dec eax", "ret 4"])).this().game());
    // The old network layer's poll (dropped, areas.toml legacy_network), which
    // the event sink's slot jumps to behind a manager that nothing makes: no
    // state reaches it, and its copy would need the layer's imports.
    t.stub(0x00632ed0, "legacy_network_poll");
    t.game("legacy_network_poll", g(0, l(&["ud2"])).this().game());
    // The text's wrapping, whose callers loop while it gives the rest: where the
    // width left is under 64 pixels, the rest after the text's first space (none
    // where that is empty or there is no space), else none. The rest is always
    // shorter, so the callers' loops end.
    t.game("surface_wrap_text", g(3, l(&["mov eax, dword ptr [esp+4]", "mov ecx, dword ptr [esp+8]",
        "cmp dword ptr [ecx], 64", "jge 9f", "1:", "mov cl, byte ptr [eax]", "test cl, cl", "jz 9f", "inc eax",
        "cmp cl, 0x20", "jne 1b", "cmp byte ptr [eax], 0", "jne 8f", "9:", "xor eax, eax", "8:",
        "ret 12"])).this().game());
    t.game("surface_wrap_line", g(2, l(&["xor eax, eax", "ret 8"])).this().game());
    t.game("animator_draw_units", g(3, rl(&["ret 12"])).this().game().bytes(&[1, 2]));
    t.game("animator_draw_deaths", g(4, rl(&["ret 16"])).this().game().bytes(&[1, 2]));
    // The table's constructor (a member of the surface and of the popup), the
    // pcx test's stub of it, which every test shares: it returns `this`.
    t.stub(0x0060eff0, "table_construct");
    t.game("table_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game());
    // The window's making mostly succeeds, as its error ends what makes it: 0,
    // but the queue's value when its three low bits are 0.
    t.game("window_create", g(9, rl(&["test al, 7", "jz 5f", "xor eax, eax", "5:", "ret 36"])).this().game());
    // A window's invalidation of a rectangle (window_open's, on its stack):
    // the rectangle copied into the window (0x230, random bytes otherwise),
    // which compares it, as the call log has only its address.
    for name in ["window_invalidate", "window_invalidate_child"] {
        let mut body = l(&["push esi", "push edi", "mov esi, dword ptr [esp+12]"]);
        for k in 0..4 {
            body.push(format!("mov edi, dword ptr [esi+{}]", 4 * k));
            body.push(format!("mov dword ptr [ecx+{:#x}], edi", 0x230 + 4 * k));
        }
        body.extend(l(&["pop edi", "pop esi"]));
        body.extend_from_slice(&RESULT);
        body.push("ret 4".into());
        t.game(name, g(1, body).this().game());
    }
    // The unit the main screen shows at a tile: the one that ui.rs's
    // main-screen holds at 0x5000, or none, the same at each call.
    t.game("main_screen_unit_at", g(3, rl(&["mov eax, dword ptr [ecx+0x5000]", "ret 12"])).this().game());
    // Whether the main screen hides a unit from its player, a query of the unit
    // that gives the same at each call: one unit in eight, by its address.
    t.stub(0x004e3d90, "main_screen_hides_unit");
    t.game("main_screen_hides_unit", g(1, rl(&["mov eax, dword ptr [esp+4]", "shr eax, 4", "test al, 7", "setz al",
        "movzx eax, al", "ret 4"])).this().game());
    // A context menu's items, whose texts the stubs hash into MENU_TEXT_HASH as
    // they are added, as the call log has only their address, and whose ids
    // they keep in the menu's next item as the menu does; and its open, which
    // chooses one of them, or none, by the queue's value.

    for (addr, name, n) in [(0x00619E70, "context_menu_add_item", 4), (0x0061A110, "context_menu_add_item_and_set_color", 3)] {
        t.stub(addr, name);
        t.game(name, g(n, cat(&[&RESULT, &MENU_TEXT, &l(&[
            "push eax", "push edx", "mov eax, dword ptr [ecx+0x2184]", "cmp eax, 0x100", "jae 4f", "imul eax, eax, 0x1c",
            "mov edx, dword ptr [esp+12]", "mov dword ptr [ecx+eax+0x580], edx", "mov dword ptr [ecx+eax+0x584], 1",
            "inc dword ptr [ecx+0x2184]", "4:", "pop edx", "pop eax", &format!("ret {}", 4 * n),
        ])])).this().game());
    }
}

fn late_7(t: &mut Tables) {
    // The tile's menu's list's index out of range, which throws: never, as
    // the menu indexes only its items.
    t.stub(0x004edbe0, "menu_unit_items_out_of_range");
    t.game("menu_unit_items_out_of_range", g(0, rl(&["ret"])).this().game());
    // The luxuries' list's copy of the range error, which the originals of
    // the list's subscript and draw call and the hand-written ones replace
    // with vector_out_of_range's (both throw the same): never, as its draw
    // and sort index only its entries.
    t.stub(0x00425ee0, "luxury_list_out_of_range");
    t.game("luxury_list_out_of_range", g(0, rl(&["ret"])).this().game());
    // A unit's animation's art recoloured for a player (0x00403040, thiscall,
    // the player), which answers the palette object of its kind's art (that
    // art's 0x78): here the object at 0x78 of the animation's art (its 0xe4),
    // whose jgl palette (its 4) the state gives and the city screen's draw
    // passes on to the blended draw.
    t.stub(0x00403040, "animation_player_palette");
    t.game("animation_player_palette", g(1, rl(&["mov eax, dword ptr [ecx+0xe4]", "add eax, 0x78", "ret 4"])).this().game()
        .returns(answers::pointer("the animation's art's palette object", false)));
    // The screen player's next city's name (players::next_city_name: the
    // buffer, a city), which the founding of a city offers: one of its own.
    t.stub(0x00565bd0, "player_next_city_name");
    t.game("player_next_city_name", g(2, rl(&["push eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 0x656d6f52",
        "mov byte ptr [eax+4], 0", "pop eax", "ret 8"])).this().game());
    // The culture a unit's sacrifice gives (0x005c2d60): the queue's low
    // half.
    t.stub(0x005c2d60, "unit_sacrifice_culture");
    t.game("unit_sacrifice_culture", g(0, rl(&["and eax, 0xffff", "ret"])).this().game().returns(answers::span(0, 0x7fffffff,
        "its type's cost times the rules' factor over ten, doubled by each wonder that doubles it (0x005c2d60)")));
    t.stub(0x0061a480, "context_menu_open");
    t.game("context_menu_open", g(3, rl(&["push edx", "push esi", "mov esi, dword ptr [ecx+0x2184]", "and esi, 0xff",
        "inc esi", "and eax, 0xffff", "xor edx, edx", "div esi", "dec edx", "mov dword ptr [ecx+0x2190], edx",
        "pop esi", "pop edx", "ret 12"])).this().game());
    // The tile under a point: the queue's value's two low bits its x and 1 its
    // y, a tile of any world map, written where the two pointers say, and its
    // bit 0 the result; or where the state names a tile (POINT_TILE: x in the
    // low half, y in the high), that one, on the map.
    t.game("main_screen_tile_from_point", g(4, rl(&["push edx", &format!("cmp dword ptr [{POINT_TILE:#x}], 0"), "jne 2f",
        "mov edx, dword ptr [esp+16]", "push eax",
        "and eax, 3", "mov dword ptr [edx], eax", "pop eax", "mov edx, dword ptr [esp+20]", "mov dword ptr [edx], 1",
        "pop edx", "and eax, 1", "ret 16", "2:", "push ecx", &format!("mov ecx, dword ptr [{POINT_TILE:#x}]"),
        "mov edx, dword ptr [esp+20]", "movzx eax, cx", "mov dword ptr [edx], eax", "shr ecx, 16",
        "mov edx, dword ptr [esp+24]", "mov dword ptr [edx], ecx", "xor eax, eax", "pop ecx", "pop edx", "ret 16"])).this().game());
    // The main screen's size of a screen in tiles: the queue's value's four low
    // bits its width and 3 its height, written where the two pointers say.
    t.game("main_screen_tile_size", g(2, rl(&["push edx", "mov edx, dword ptr [esp+8]", "push eax", "and eax, 15",
        "mov dword ptr [edx], eax", "pop eax", "mov edx, dword ptr [esp+12]", "mov dword ptr [edx], 3", "pop edx",
        "ret 8"])).this().game());
    // A unit command's result, 0 or 1 by the queue's bit 0, and a key's move
    // of the selected unit, which ends the key where it moved it: done only by
    // one in eight of the queue's values.
    t.game("main_screen_issue_command", g(2, rl(&["and eax, 1", "ret 8"])).this().game());
    t.game("main_screen_move_unit", g(3, rl(&["test al, 7", "setz al", "movzx eax, al", "ret 12"])).this().game());
    // A command button's tooltip: one of the interface's command texts (ui.rs's
    // main-gui), as the original builds one of them into a buffer; a unit
    // type's icon, one of the eight sprites of ui.rs's gui-icons.
    t.game("main_gui_command_tooltip", g(1, rl(&["and eax, 0x3f", "imul eax, eax, 0x104", "lea eax, [ecx+eax+0x4258]",
        "ret 4"])).this().game());
    t.game("unit_icon_index", g(3, rl(&["and eax, 7", "ret"])).game());
    // An improvement's icon, whose sprite the drawing's stub only names.
    t.game("city_form_building_icon", g(2, rl(&[&format!("mov eax, {FONT:#x}"), "ret 8"])).this().game());
    // A tile's place on the screen: the queue's value's ten low bits its x and
    // its next seven its y (near the top, where a form put below the tile can
    // go off the screen's top or bottom), written where the two pointers say. A landmark's name, as
    // terrain_name's, its record.
    t.game("main_screen_tile_to_point", g(4, rl(&["push edx", "mov edx, dword ptr [esp+16]", "push eax",
        "and eax, 0x3ff", "mov dword ptr [edx], eax", "pop eax", "push eax", "shr eax, 10", "and eax, 0x7f",
        "mov edx, dword ptr [esp+24]", "mov dword ptr [edx], eax", "pop eax", "pop edx", "ret 16"])).this().game());
    t.game("terrain_landmark_name", g(0, rl(&["mov eax, ecx", "ret"])).this().game());
    // A citizen under the mouse is in this city's list. An arbitrary count as
    // an id almost always misses it, leaving the screen's citizen paths untested.
    t.game("city_citizen_at", g(3, rl(&["push edx", "push ecx", "mov ecx, dword ptr [ecx+0xec]", "add ecx, 2",
        "xor edx, edx", "div ecx", "lea eax, [edx-1]", "test eax, eax", "js 3f", "mov ecx, dword ptr [esp]",
        "mov edx, dword ptr [ecx+0xe0]", "cmp dword ptr [edx+eax*8+4], 0", "jne 3f", "or eax, -1", "3:", "pop ecx",
        "pop edx", "ret 12"])).this().game());
    // Successful demands and gifts name the third player in their last
    // out-parameter (0043dbc0, 0043de10); begin_turn passes that on to the UI.
    offers(t);
    // The FLC's constructor, which the end's Historical Ranking passes to an
    // iterator, calls the FLC player's: the flc test's stub of it (flc::stubs),
    // which every test shares.
    t.stub(0x005f7b30, "flc_player_construct");
    t.game("flc_player_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game());
    // A surface's line height is its font's ascent and descent, or its height,
    // which every font has (1 to 32 pixels here): never 0, which the lists of
    // the diplomacy screen divide their room by.
    // The edit field's surfaces (marks::ui::engine_edit_field_input::LINE_MARK at +0x24,
    // which the engine never reads) keep one line height, at +0x2c, which
    // nothing reads either: the field measures its lines again in each method,
    // and its font's height does not change between them.
    t.game("surface_line_height", g(0, rl(&[&format!("cmp dword ptr [ecx+0x24], {:#x}",
        ui::engine_edit_field_input::LINE_MARK), "jne 1f", "mov eax, dword ptr [ecx+0x2c]", "ret", "1:",
        "and eax, 0x1f", "inc eax", "ret"])).this().game());
    // The destructors of a popup's parts, which other objects' destructors call
    // too: each call is logged with its object, as any stub's, so that a missing,
    // extra or misplaced destruction fails. They take no result. The popup's
    // stubs forget the popup on the stack (POPUP_ANCHOR) once it is destroyed.
    for name in POPUP_PARTS {
        let drop = name == "popup_destruct" || name == "form_destruct";
        t.game_mut(name).body = if drop { cat(&[&DROP_POPUP, &l(&["ret"])]) } else { l(&["ret"]) };
    }
}

fn late_8(t: &mut Tables) {
    // The texts that the game gives from its records (a government's leader
    // title, a leader's possessive, one of an era's researchers' names, a
    // culture's comparison):
    // texts of their own, as player_name's, which the callers pass to the
    // popups' parameters; and a message's rectangle, its member at 0x28.
    for (name, k, letter, pops) in [("government_leader_title", 3, 'T', 8), ("player_leader_possessive", 4, 'P', 8),
                                    ("scenario_researcher_name", 5, 'E', 4), ("culture_compare_text", 6, 'C', 8)] {
        t.game_mut(name).body = player_name(k, letter, pops);
    }
    t.game_mut("map_message_rect").body = l(&["lea eax, [ecx+0x28]", "ret"]);
    t.game_mut("unit_frame_rect").body = l(&["lea eax, [ecx+0x25c]", "ret 12"]);
    for (name, r) in answers::returns().iter() {
        let stub = t.game_mut(name).clone();
        t.game(name, answering(stub, *r));
    }
    for (name, r) in answers::callback_returns().iter() {
        let stub = t.callbacks.get(&name.to_string()).unwrap_or_else(|| panic!("no callback {name}")).clone();
        t.callback(name, answering(stub, *r));
    }
    // The AVI list stays empty (nothing stores its count, 0x00ccd788). A tick is an
    // error in a test world, rather than an operation to model with WinMM.
    t.stubs_list(&[
        (0x0063a5a0, "engine_poll_movies"), (0x0063a5d0, "avi_player_tick"),
    ]);
}

fn late_10(t: &mut Tables) {
    // What the save's body (civ3/game/save_body.cpp) calls that needs the rest of the process: the
    // history's record, read (as save_record_skip steps over a record) and written (its count and
    // dates, 0xc bytes and more: history_write never gives 0), which history_record.cpp hand-writes
    // and tests; the scenario's path of a unit's art (with a holiday's, by the local time); the
    // tutorial's load of text\tutorial.txt, 0 where it loaded; and the diplomacy screen's reset.
    // A unit's art loaded leaves its animation's 0x111 set, as the load always does at its end
    // (0x004064e8), which the load's placing of its units reads.
    t.stubs_list(&[
        (0x00542450, "history_read"), (0x00542330, "history_write"), (0x00598e60, "unit_animation_path"),
        (0x005b0b50, "tutorial_load"), (0x00505670, "diplomacy_form_reset"), (0x004062a0, "unit_art_load_animation"),
    ]);
    t.game("history_read", g(1, l(&["mov eax, dword ptr [esp+4]", "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"]))
        .this().game().returns(answers::count("the bytes of the history's record, or 0 for one cut short")));
    t.game("history_write", answering(g(1, rl(&["and eax, 0x3c", "add eax, 0xc", "ret 4"])).this().game(),
        answers::span(0xc, 0x48, "the history's bytes: its count, its dates and its turns'")));
    t.game("unit_animation_path", answering(g(4, rl(&["and eax, 1", "ret 16"])).this().game(),
        answers::boolean("whether a holiday's art was found")));
    t.game("tutorial_load", answering(g(0, rl(&["and eax, 1", "ret"])).this().game(),
        answers::span(0, 1, "0 where text\\tutorial.txt loaded, else 1")));
    t.game("diplomacy_form_reset", g(0, rl(&["ret"])).this().game());
    t.game("unit_art_load_animation", g(6, rl(&["push edx", "mov edx, dword ptr [esp+12]", "mov byte ptr [edx+0x111], 1",
        "pop edx", "ret 24"])).this().game());
}

fn late_9(t: &mut Tables) {
    t.game("engine_poll_movies", g(0, l(&["xor eax, eax", "ret"])).game().returns(answers::one_of(&[0],
        "the unused AVI list has its initial count of zero")));
    t.game("avi_player_tick", g(0, l(&["ud2"])).this().game());
}

pub(crate) fn late(t: &mut Tables) {
    late_0(t);
    late_1(t);
    late_2(t);
    late_3(t);
    late_4(t);
    late_5(t);
    late_6(t);
    late_7(t);
    // Before late_8, which gives the stubs their answers.
    start_up(t);
    late_8(t);
    late_9(t);
    late_10(t);
}

fn start_up(t: &mut Tables) {
    for (addr, name, n, this) in LOAD_STUBS {
        t.stub(*addr, name);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // A vector of ints' constructor (0x0052d870), as the game's: the allocator's byte from its
    // argument, and no storage.
    t.stub(0x0052d870, "int_vector_construct");
    t.game("int_vector_construct", g(1, l(&["push eax", "mov eax, dword ptr [esp+8]", "mov al, byte ptr [eax]", "mov byte ptr [ecx], al",
        "mov dword ptr [ecx+4], 0", "mov dword ptr [ecx+8], 0", "mov dword ptr [ecx+0xc], 0", "pop eax", "mov eax, ecx", "ret 4"])).this().game());
    // The scenario screen's run (0x0059ec50), as far as the load reads it after: the path of the file
    // the person chose (+0x854, ScenarioScreen::path), which the list's choice copies there
    // (scenario_screen_choose, 0x0059f6a0), here "a.biq".
    t.stub(0x0059ec50, "scenario_screen_run");
    t.game("scenario_screen_run", g(0, rl(&["mov dword ptr [ecx+0x854], 0x69622e61", "mov dword ptr [ecx+0x858], 0x71", "ret"])).this().game());
    // The BIQ file's write (0x00597070), which the scenario's load and its art's load call: its
    // result (0, or 6 where the file cannot be opened), and the file's bytes as the scenario's
    // biq_size where the state names them (marks::biq_write), which the save to a stream copies; and
    // the mask's first word (the rules'), which the save picks.
    t.stub(0x00597070, "scenario_write_file");
    t.game("scenario_write_file", g(2, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", biq_write::BIQ_WRITE_MARK, biq_write::BIQ_WRITE_MAGIC),
        "jne 1f", "push edx", &format!("mov edx, dword ptr [{:#x}]", biq_write::BIQ_WRITE_SIZE), "mov dword ptr [ecx+0x124], edx", "pop edx",
        "1:", "push eax", "mov eax, dword ptr [esp+12]", "mov eax, dword ptr [eax]",
        &format!("mov dword ptr [{:#x}], eax", biq_write::BIQ_WRITE_RULES), "pop eax", "ret 8"])).this().game());
    // The scenario screen's constructor (0x0059cc90), as far as the searches of its folders read it:
    // the folders its argument picks (+0x2908, scenario_list.h's `scenarios`).
    t.stub(0x0059cc90, "scenario_screen_construct");
    t.game("scenario_screen_construct", g(1, l(&["mov eax, dword ptr [esp+4]", "mov dword ptr [ecx+0x2908], eax", "mov eax, ecx", "ret 4"])).this().game());
    // Their bool arguments, which their callers push with what the register held above the byte.
    t.game_mut("scenario_load_art").bytes = vec![0];
    t.game_mut("civilopedia_read").bytes = vec![2];
    for (addr, name, n, this) in START_UP_STUBS {
        t.stub(*addr, name);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
}

// Each sets its kind (+0x10c) and the index of its record or section (+0x110), which the reading files it under
// in its kind's table, the links (+0x114 to +0x120) none, and a record's its name and Civilopedia key (+4 and
// +0x44, at most 0x3f bytes each), as the constructors do (0x004de430: a section's kind is its last argument,
// its index its number; a building's an improvement's, 5; a good's its resource's, here a bonus one's, 1; a worker
// job's 7; a terrain's 8, each indexed by its record; a job's or terrain's of its flag none of a record's, its texts here empty).
fn civilopedia_constructors(t: &mut Tables) {
    type Record = Option<(&'static str, i64, i64, i64)>;
    let entries: [(&str, i64, &str, Record); 5] = [
        ("civilopedia_section_construct", 4, "dword ptr [esp+16]", None),
        ("civilopedia_building_construct", 1, "5", Some(("scenario_buildings", 0x110, 0x44, 0x64))),
        ("civilopedia_good_construct", 1, "1", Some(("scenario_goods", 0x5C, 4, 0x1C))),
        ("civilopedia_worker_job_construct", 2, "7", Some(("scenario_worker_jobs", 0x74, 4, 0x24))),
        ("civilopedia_terrain_construct", 2, "8", Some(("scenario_terrains", 0xF0, 4, 0x2C))),
    ];
    for (name, n, kind, record) in entries {
        let mut body = l(&[
            "mov dword ptr [ecx], offset 91f", &format!("mov eax, {kind}"), "mov dword ptr [ecx+0x10c], eax",
            "mov eax, dword ptr [esp+4]", "mov dword ptr [ecx+0x110], eax", "mov dword ptr [ecx+0x114], 0",
            "mov dword ptr [ecx+0x118], -1", "mov dword ptr [ecx+0x11c], 0", "mov dword ptr [ecx+0x120], -1",
            "mov byte ptr [ecx+4], 0", "mov byte ptr [ecx+0x44], 0",
        ]);
        if let Some((global, size, name_at, key_at)) = record {
            body.extend(l(&[
                if n == 2 { "cmp dword ptr [esp+8], 0" } else { "cmp eax, eax" }, "jne 83f", "push esi",
                &format!("imul esi, eax, {size}"), &format!("add esi, dword ptr [{{{global}}}]"),
            ]));
            body.extend(pedia_text(name_at, 4));
            body.extend(pedia_text(key_at, 0x44));
            body.extend(l(&["pop esi", "83:"]));
        }
        body.extend(l(&[
            "mov eax, ecx", &format!("ret {}", 4 * n), "91:",
            ".long C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0",
        ]));
        t.game(name, g(n, body).this().callbacks(&["thiscall0"]).game());
    }
}

// Successful demands and gifts name the third player in their last out-parameter (0043dbc0, 0043de10);
// begin_turn passes that on to the UI.
fn offers(t: &mut Tables) {
    for name in ["player_ai_offer_alliance", "player_ai_offer_embargo"] {
        let item = if name == "player_ai_offer_alliance" { 1 } else { 2 };
        let mut nodes = Vec::new();
        for (off, arg) in [(0, "esi"), (24, "edi")] {
            nodes.extend(l(&[
                &format!("lea ecx, [eax+{off}]"), "mov dword ptr [ecx], {triple_node_vtable}",
                &format!("mov dword ptr [ecx+4], {item}"), "mov dword ptr [ecx+8], ebx",
                "mov dword ptr [ecx+12], 0", "mov dword ptr [ecx+16], 0", "mov dword ptr [ecx+20], 0",
                &format!("mov dword ptr [{arg}+4], 1"), &format!("mov dword ptr [{arg}+8], ecx"),
                &format!("mov dword ptr [{arg}+12], ecx"),
            ]));
        }
        t.game_mut(name).body = cat(&[
            &rl(&[
                "test al, al", "jz 107f", "push ecx", "push edx", "mov edx, dword ptr [ecx+0x1c]", "mov eax, 1",
                "103:", &format!("cmp eax, {}", city_queries::PLAYERS), "jge 105f", "cmp eax, edx", "je 104f",
                "cmp eax, dword ptr [esp+20]", "je 104f", "bt dword ptr [{game}+0x68], eax", "jc 106f",
                "104:", "inc eax", "jmp 103b", "105:", "xor eax, eax", "jmp 108f",
                "106:", "mov ecx, dword ptr [esp+32]", "test ecx, ecx", "jz 109f",
                "cmp dword ptr [esp+12], 0", "je 109f", "cmp dword ptr [esp+16], 0", "je 109f",
                "mov dword ptr [ecx], eax", "push ebx", "push esi", "push edi", "mov ebx, eax",
                "mov esi, dword ptr [esp+24]", "mov edi, dword ptr [esp+28]", "mov ecx, 48",
            ]),
            &alloc(false),
            &l(&["test eax, eax", "jz 110f"]),
            &nodes,
            &l(&[
                "110:", "pop edi", "pop esi", "pop ebx", "109:", "mov eax, 1", "108:", "pop edx", "pop ecx",
                "107:", "ret 24",
            ]),
        ]);
    }
}
