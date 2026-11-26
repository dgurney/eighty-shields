//! The stubs and entries added after the game stubs' tables, up to the answers'
//! application, in the tables' fixed order.

use crate::answers;
use crate::consts::*;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;
use crate::why::Why::{self, *};

/// (entry, name, why it is stubbed, stack arguments, thiscall, arguments recorded by their low byte).
pub const STRIKE_STUBS: &[(i64, &str, Why, i64, bool, &[i64])] = &[
    (0x005c0e20, "unit_prepare_bombard", World, 2, true, &[]),
    (0x005c1210, "unit_bombard_direction", Output, 2, true, &[]),
    (0x005b3d10, "unit_nuke", World, 2, true, &[]),
    (0x005b4bb0, "unit_cruise_missile", World, 2, true, &[]),
    // It shows the target's tiles to the owner and updates the strike's sight (strike_animations.cpp);
    // cruise_missile calls only stubs after it. Its animator's only rand is the screen's shake, which never
    // runs (draws.rs, SHAKE).
    (0x005c8b30, "unit_animate_cruise_missile", World, 2, true, &[]),
    (0x00474a90, "mp_send_missile_tile", Host, 3, true, &[]),
    (0x00474b60, "mp_send_missile_bombard", Host, 2, true, &[]),
    (0x00474d10, "mp_send_air_bombard", Host, 4, true, &[]),
    (0x004a2b40, "fighter_missile_bombard", World, 2, true, &[]),
    (0x004a3320, "fighter_special_bombard", World, 2, true, &[]),
    (0x004a3a70, "fighter_bombard_tile", World, 4, true, &[]),
    (0x004c0dc0, "city_takes_special_bombard", Answer, 0, true, &[]),
    (0x0052c850, "path_finder_tile_defended", Answer, 4, false, &[2, 3]),
    (0x005b3bb0, "unit_prepare_nuke", World, 2, true, &[]),
    (0x005b4070, "unit_nuke_blast", World, 3, true, &[]),
    (0x005b4a00, "unit_nuke_intercepted", World, 4, true, &[]),
    // The launch's animation and the unit's display byte 0x24e, past its saved record. Its animator's only
    // rand is the screen's shake, which never runs (draws.rs, SHAKE), and its only draws of the game's
    // numbers are the network poll's (draws.rs, POLL).
    (0x005c92f0, "unit_animate_nuke_launch", Output, 0, true, &[]),
    // It draws from rand, whose seed the rules draw from too: the strike's animation's constructor
    // (unit_animate_strike, animation_construct, 0x00402270), as its draws.rs entry says.
    (0x005c9460, "unit_animate_nuke_blast", World, 2, true, &[]),
    // It shows the target's tiles to the owner and updates the strike's sight, and draws from rand, whose
    // seed the rules draw from too (animation_construct), as its draws.rs entry says.
    (0x005c98d0, "unit_animate_sdi", World, 2, true, &[]),
    (0x00474990, "mp_send_nuke", Host, 6, true, &[]),
    (0x004b3290, "city_has_unprotected_improvement", Answer, 1, true, &[]),
    (0x0055b1a0, "sight_reveal_tile", World, 2, true, &[]),
    (0x00475940, "mp_send_unit_experience", Host, 2, true, &[]),
    (0x00475a60, "mp_send_unit_status", Host, 2, true, &[]),
    (0x004da770, "main_screen_name_unit", Loop, 2, true, &[1]),
    (0x004023a0, "animation_destruct", Paired, 0, true, &[]),
    (0x00403c70, "animation_complete", Output, 0, true, &[]),
    (0x004059b0, "unit_type_art_stop_sound", Output, 2, true, &[]),
    (0x00440b60, "player_roll_to_declare_war", World, 1, true, &[]),
];
pub const SCENARIO_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x00558650, "message_log_begin_progress", Output, 3, true),
    (0x005f3ea0, "map_alloc_resource_counts", World, 0, true),
    (0x005d3100, "map_mark_chokepoints", World, 0, true),
    (0x0056d030, "request_redraw", Output, 0, false),
    (0x00538750, "game_resize_continents", World, 1, true),
    (0x0057f210, "trade_net_set_up", World, 0, true),
    (0x00578a00, "map_view_redraw_tiles", Output, 1, true),
    (0x00566a20, "player_add_colony", World, 4, true),
    (0x005d90e0, "map_add_victory_location", World, 3, true),
    (0x005eeee0, "map_place_start_locations", World, 5, true),
    (0x005d1980, "map_place_scenario_start_locations", World, 2, true),
    (0x005d21e0, "map_place_scenario_camps", World, 0, true),
    (0x005d2370, "map_place_scenario_colonies", World, 0, true),
    (0x005d24b0, "map_place_scenario_colony", World, 2, true),
    (0x005d25f0, "map_place_scenario_cities", World, 0, true),
    (0x005d2cc0, "map_place_scenario_units", World, 0, true),
    (0x005d2e40, "map_place_scenario_unit", World, 2, true),
    (0x0055f990, "player_place_camp_units", World, 3, true),
];
pub const VICTORY_STUBS: &[(i64, &str, Why, i64)] = &[
    (0x004e2820, "main_screen_victory_movie", Output, 1),
    (0x0046e3c0, "mp_un_election", Host, 0),
    (0x00475ec0, "mp_request_end", Host, 0),
    // The name list's base's destructor, which deletes its nodes and items
    // and so sets the object arena: its callers read neither the list nor the
    // arena after, as each sets the arena to the list's own next
    // (game_popup.h:99-104, screen_statics.cpp:804-806, main_screen.cpp:2070).
    (0x004010a0, "name_list_base_destruct", World, 0),
    (0x0060a030, "button_destruct_members", Paired, 0),
    (0x0060aee0, "button_base_destruct", Paired, 0),
    // The text field group's and the check box's form parts' destructors:
    // their vtables, and text_field_reset's and the list part's and form's
    // destructors' stubs. Their callers, the popup choices' destructors
    // (popup_choices_life.cpp:65-67, victory.cpp:342-344,
    // player_setup_input.cpp:263-265, text_field_thunks.cpp:33, check_box.cpp:132),
    // take the other members apart after them and read neither.
    (0x0061f540, "text_field_form_destruct", World, 0),
    (0x00614630, "choice_grid_destruct", Paired, 0),
    (0x0061df10, "check_box_form_part_destruct", World, 0),
    (0x0061c8d0, "radio_list_reset", Output, 0),
    (0x00615e20, "list_box_destruct", Paired, 0),
];
pub const NEW_GAME_STUBS: &[(i64, &str, Why, i64, bool, &[i64])] = &[
    (0x005eceb0, "map_make_land", World, 0, true, &[]),
    (0x005ed440, "map_separate_continents", World, 0, true, &[]),
    (0x005eeb00, "map_make_coasts", World, 0, true, &[]),
    (0x005edb70, "map_make_hills", World, 0, true, &[]),
    (0x005eddb0, "map_make_regions", World, 0, true, &[]),
    (0x005f1480, "map_make_climate", World, 0, true, &[]),
    (0x005ed5d0, "map_make_lakes", World, 0, true, &[]),
    (0x005f07d0, "map_make_rivers", World, 0, true, &[]),
    (0x005f22a0, "map_place_resources", World, 1, true, &[]),
    (0x005f21b0, "map_place_huts", World, 1, true, &[]),
    (0x005f2090, "map_add_bonus_grassland", World, 1, true, &[]),
    (0x005eb580, "map_generate", World, 3, true, &[1]),
    (0x004c9220, "id_list_clear", World, 1, true, &[]),
    (0x004dbf40, "main_screen_reset_units", Output, 0, true, &[]),
    (0x0057b540, "palace_view_reset", Output, 0, true, &[]),
    (0x00542020, "history_clear", World, 0, true, &[]),
    (0x00538880, "game_reset_wonder_arrays", World, 0, true, &[]),
    (0x005387f0, "game_reset_tech_array", World, 0, true, &[]),
    (0x005dee10, "prefs_read_fdt", Host, 0, false, &[]),
    (0x00599ef0, "scenario_set_up_leaders", World, 0, true, &[]),
    (0x00539290, "game_has_setup_kind", Answer, 1, true, &[]),
    (0x005e2380, "game_setup_is_playable", Answer, 1, true, &[]),
    (0x005d8a90, "map_prepare_generation", World, 0, true, &[]),
    // Its one caller, game_set_up (new_game.cpp:234), passes the screen only
    // to the stubs of its run and destructor, and reads none of it.
    (0x00581380, "player_setup_screen_construct", Model, 0, true, &[]),
    (0x005816d0, "player_setup_screen_run", Loop, 4, true, &[3]),
    (0x00581510, "player_setup_screen_destruct", Paired, 0, true, &[]),
    (0x00587090, "prefs_write_setup", Host, 0, false, &[]),
    (0x005a0050, "game_start_players", World, 50, false, &[49]),
    (0x00593ac0, "remove_autosaves", Host, 0, false, &[]),
];
pub const END_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x0049ff90, "close_popups", Output, 1, false),
    (0x00620760, "timer_stop", Host, 0, true),
    (0x005fa6e0, "sound_play", Output, 0, true),
    (0x005df030, "date_units_at_turn", Answer, 1, true),
    (0x005ce750, "victory_screen_show", Loop, 2, true),
    (0x0058c7d0, "replay_screen_show", Loop, 0, true),
    (0x004fd030, "demographics_show", Loop, 0, true),
    (0x00545eb0, "victory_status_show", Loop, 0, true),
    (0x00589610, "rank_view_show", Loop, 0, true),
    (0x00540710, "high_scores_write", Host, 2, true),
    (0x0053fb80, "hall_of_fame_show", Loop, 0, true),
    (0x004a97a0, "campaign_record_add", Host, 7, true),
    (0x004a96c0, "campaign_record_all_won", Host, 0, true),
    (0x004aa190, "campaign_screen_show", Loop, 1, true),
];
pub const UI_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    // A city's citizens' changes and the yields they recompute, which work on the city, its tiles and
    // its owner (city_citizens.cpp's callees, and city_toggle_tile for the screen's click).
    (0x004bb950, "city_toggle_tile", World, 1, true),
    // The menu of a unit in the city, which the right click opens on the row under the pointer.
    (0x00422440, "city_form_unit_menu", Loop, 3, true),
    (0x004c2740, "city_set_tile_worked", World, 2, true),
    (0x004b05d0, "city_recompute_production", World, 0, true),
    (0x004b07c0, "city_recompute_commerce", World, 0, true),
    (0x00472340, "mp_send_specialist_type", Host, 3, true),
    (0x0060ad90, "control_construct", Output, 0, true),
    (0x00602030, "window_create", Output, 9, true),
    (0x00619150, "popup_choices_construct", Output, 1, true),
    (0x0060c840, "choice_list_add", Output, 2, true),
    (0x0061b0c0, "context_menu_measure", Output, 1, true),
    (0x0061a330, "context_menu_check", Output, 1, true),
    (0x0061a380, "context_menu_set_state", Output, 2, true),
    (0x00602450, "window_resize", Output, 4, true),
    (0x00604dc0, "window_move", Output, 2, true),
    (0x0062c7c0, "menu_bar_choose", Loop, 1, true),
    (0x0062c930, "menu_bar_close", Output, 0, true),
    (0x00605290, "window_set_title", Output, 1, true),
    (0x006192a0, "popup_choices_set_kind", Output, 5, true),
    (0x0061fb80, "text_field_group_text", Answer, 1, true),
    (0x0060b1c0, "button_set_text_style0", Output, 4, true),
    (0x0060b200, "button_set_text_style1", Output, 4, true),
    (0x0060b240, "button_set_text_style2", Output, 4, true),
    (0x0046bbf0, "screens_free", Answer, 2, true),
    (0x005f82e0, "sprite_draw", Output, 4, true),
    (0x005a3a80, "spaceship_screen_close", Output, 0, true),
    (0x005a3ce0, "spaceship_screen_fill", Output, 0, true),
    (0x005a3470, "spaceship_screen_load", Output, 0, true),
    (0x005a3b20, "spaceship_screen_mark_hot_spots", Output, 0, true),
    (0x004b3130, "city_queue_add", World, 4, true),
    (0x0047b490, "mp_message_send", Host, 3, false),
    (0x005f8130, "sprite_draw_scaled", Output, 7, true),
    (0x005f8630, "sprite_draw_shaded_scaled", Output, 8, true),
    (0x005f8770, "sprite_draw_filtered_scaled", Output, 8, true),
    (0x005f88b0, "sprite_draw_blended", Output, 6, true),
    (0x005f8940, "sprite_draw_blended_scaled", Output, 9, true),
    (0x005f4570, "map_renderer_base_draw_layers", Output, 7, true),
    (0x005f4550, "map_renderer_base_forward", Output, 3, true),
    // An army's drawing with its top defender's and the new city's tiles that a settler shows, which the unit's
    // drawing calls (unit_draw).
    (0x005cc430, "unit_draw_army", Output, 5, true),
    // The tutorial popup's text and the game popup's close, which its paint and its close end in.
    (0x00613bb0, "popup_draw_text", Output, 0, true),
    (0x0049f520, "game_popup_hide_head", Output, 0, true),
    // The opening of its progress window, which the log's beginning of a progress calls.
    (0x005584f0, "main_gui_open_progress", Output, 3, true),
    // And the step of its progress window, which the log's progress calls (no other hand-written code does).
    (0x0062cb10, "progress_window_step", Output, 2, true),
    // The interface's clicks on the map and on its box at 0x14038, and its status panel's drawing, which its
    // mouse's slots call.
    (0x00555ed0, "main_gui_click_map", World, 2, true),
    (0x00555cc0, "main_gui_click_players_panel", World, 2, true),
    // In a network game it runs the game's clock on (main_gui.cpp:922), which the time limit reads
    // (victory.cpp:1053).
    (0x00552340, "main_gui_draw_players_panel", World, 0, true),
    // And the unit's picture's: the units it carries and its still drawing.
    (0x00553830, "main_gui_draw_passengers", Output, 0, true),
    // And its start's layout of its boxes and command buttons.
    (0x00557720, "main_gui_place_boxes", Output, 0, true),
    (0x005518c0, "main_gui_create_command_buttons", Output, 0, true),
    // And the unit box's picture of its unit, its buttons and its strengths, which only the unit box calls
    // (main_gui_draw_unit_box), each with a test of its own.
    (0x00554280, "main_gui_draw_unit_picture", Output, 1, true),
    (0x005545d0, "main_gui_open_buttons", Output, 0, true),
    (0x005543b0, "main_gui_unit_strengths", Output, 2, true),
    // And the screen player's income, its line's (the player's own test, phase-player, has its world).
    (0x0055dd50, "player_compute_income", Answer, 0, true),
    // And its lines, drawn right-aligned in a width (as the other text draws here).
    (0x005ff3c0, "surface_draw_text_right_in_width", Output, 5, true),
    // And the paint's drawing of its unit box and navigator.
    (0x00554860, "main_gui_draw_unit_box", Output, 0, true),
    (0x005534c0, "main_gui_draw_navigator", Output, 5, true),
    // And the map click's of its navigator's view.
    (0x0057af90, "map_view_click", World, 2, true),
    // And the replay's drawing of a turn (replay_draw.cpp): its map view's marks of a city and of a razed
    // city, a tile's territory cleared and painted, which draw on the view's surfaces, and the replay
    // screen's handling of an entry.
    (0x00579840, "replay_mark_city", Output, 2, true),
    (0x00579a40, "replay_mark_razed_city", Output, 3, true),
    (0x005795a0, "replay_clear_tile_territory", Output, 2, true),
    (0x00579320, "replay_paint_tile_territory", Output, 3, true),
    (0x0058e560, "replay_screen_show_entry", Output, 3, true),
    // And the replay screen's histograph (civ3/ui/replay_screen_draw.cpp), the victory status's graph of a
    // measure up to a turn on its surface, and its set-up of the victory status's columns, which its own
    // set-up calls (the victory status's, #320); both read the players' history and the victory status.
    (0x005479f0, "histograph_draw_graph", Output, 8, true),
    (0x005426c0, "victory_status_set_up", World, 1, true),
    // And the panel's clearing's setting up of its command buttons.
    (0x00550bb0, "main_gui_set_up_command_buttons", Output, 0, true),
    (0x005cca00, "unit_draw_still", Output, 2, true),
    (0x004dd800, "main_screen_draw_city_site", Output, 0, true),
    // And its oval under a unit and the selected unit's marker.
    (0x005f84b0, "sprite_draw_keyed_scaled", Output, 8, true),
    (0x004f03e0, "animator_draw_marker", Output, 2, true),
    // And the still drawing's decoding of the unit's idle art (unit_draw_still); its attach is the flc test's.
    (0x005f7dd0, "flc_player_decode", Output, 3, true),
    (0x004e5580, "main_screen_draw_city_hud", Output, 1, true),
    (0x004e48d0, "main_screen_draw_colony_labels", Output, 1, true),
    (0x004bfbf0, "city_draw_framed", Output, 7, true),
    (0x005f8270, "sprite_draw_direct", Output, 4, true),
    (0x005f8a70, "sprite_draw_tinted", Output, 6, true),
    (0x005ff750, "surface_draw_wrapped_at", Output, 4, true),
    (0x0055a3a0, "player_civ_color", Answer, 0, true),
    (0x0049dfc0, "advisor_click", Output, 2, true),
    (0x0049e050, "advisor_mouse_move", Output, 2, true),
    (0x0049e0f0, "advisor_draw", Output, 0, true),
    (0x004fc7c0, "culture_advisor_destruct", StartUp, 0, true),
    (0x00522b50, "domestic_advisor_destruct", StartUp, 0, true),
    (0x0051f280, "domestic_advisor_list_cities", Output, 0, true),
    (0x00520c60, "domestic_advisor_draw_government", Output, 0, true),
    (0x00522080, "domestic_advisor_set_science", World, 1, true),
    (0x00522260, "domestic_advisor_set_luxury", World, 1, true),
    (0x00561350, "player_research_name", Output, 1, true),
    (0x00566270, "player_research_turns_text", Output, 3, true),
    (0x005fd910, "surface_draw_text_right_with_font", Output, 5, true),
    (0x0049e430, "advisors_hover_tabs", Output, 2, true),
    (0x004bed80, "city_cycle_specialist_type", World, 4, true),
    (0x004bf080, "city_citizen_menu", Loop, 4, true),
    (0x004abce0, "citizen_set_tip", Output, 0, true),
    (0x005fe130, "surface_wrap", Model, 4, true),
    (0x0060c100, "list_part_reset", Output, 0, true),
    (0x00605340, "window_scroll_v_to", Output, 1, true),
    (0x00605360, "window_scroll_h_to", Output, 1, true),
    (0x00605380, "window_scroll_v_range", Output, 2, true),
    (0x006053a0, "window_scroll_h_range", Output, 2, true),
    (0x006053c0, "window_scroll_v_page", Output, 1, true),
    (0x006053e0, "window_scroll_h_page", Output, 1, true),
    (0x00602650, "window_blit", Output, 0, true),
    (0x00607b30, "window_register", Host, 0, true),
    (0x00607ec0, "windows_update", Output, 0, false),
    (0x006055c0, "window_fit", Output, 2, true),
    (0x00604a70, "window_invalidate", Output, 1, true),
    (0x00604ac0, "window_invalidate_child", Output, 1, true),
    (0x006033e0, "window_capture", Host, 1, true),
    (0x00603480, "window_release_capture", Host, 0, true),
    (0x00604a20, "window_contains", Answer, 1, true),
    (0x004d7810, "map_message_show", Output, 4, true),
    (0x004e3e90, "main_screen_unit_at", Answer, 3, true),
    (0x004e79b0, "main_screen_production_menu", Loop, 3, true),
    (0x004e8850, "main_screen_open_right_click_menu", Loop, 4, true),
    (0x005aa820, "open_tile_info", Loop, 3, true),
    (0x005be970, "unit_can_move", Answer, 0, true),
    (0x004df510, "main_screen_mode_reset", Output, 0, true),
    (0x004d8620, "main_screen_mode_cursor", Output, 3, true),
    (0x004dc2a0, "main_screen_mode_target", World, 2, true),
    (0x004dc480, "main_screen_mode_path", World, 0, true),
    (0x005b0d80, "tutorial_key_check", Output, 0, true),
    (0x006207b0, "timer_reset", Host, 0, true),
    // What the game popups' slots (civ3/ui/game_popup_slots.cpp) call of the popup and the
    // network: the right-click menu's dismissal, the popup's script, answer, choices' sprites
    // and colours and its test of none shown, the network's setup screens' polls, and the
    // map's centring on a named city.
    (0x0061a880, "window_dismiss", Output, 0, true),
    (0x00610df0, "popup_read_script", Output, 6, true),
    (0x00613680, "popup_answer", Paired, 1, true),
    (0x00614240, "popup_set_choices_radio_sprites", Output, 3, true),
    (0x00614270, "popup_set_choices_word_14e0", Output, 1, true),
    (0x00614280, "popup_set_choices_word_14e4", Output, 1, true),
    (0x00613ba0, "popup_none_shown", Answer, 0, true),
    (0x0048b7e0, "mp_session_poll", Host, 0, true),
    (0x00498a10, "gamespy_staging_poll", Host, 0, true),
    (0x0047f4a0, "mp_lobby_poll", Host, 0, true),
    (0x0049fe20, "game_popup_center_on_city", Output, 1, true),
    // The main screen's members whose ends are tested apart (civ3/ui/main_screen_ends.cpp): the
    // interface's, the animator's and the navigator's (a map view).
    (0x004edf50, "main_gui_destruct", StartUp, 0, true),
    (0x004ee8c0, "animator_destruct", StartUp, 0, true),
    (0x00578000, "map_view_destruct", StartUp, 0, true),
    // The interface's command buttons' reset (their slot 0x170), each tested apart.
    (0x00551890, "main_gui_reset_commands", Output, 0, true),
    // The victory status screen's reset's (civ3/game/victory.cpp): its list part's preparation and
    // its picker's field's refresh, each tested apart.
    (0x0060c300, "list_part_prepare", Output, 0, true),
    (0x006214e0, "picker_field_refresh", Output, 0, true),
    (0x0054ec40, "main_menu_pick", Loop, 1, false),
    (0x0054ee20, "main_menu_draw", Output, 0, false),
    (0x0046a3e0, "mp_key_down", Host, 2, true),
    // The network game's chat and a player's upgrade of a type's units, which its keys open (civ3/net/mp_keys.cpp):
    // each a popup that waits for the person, its sending its own tests', and the upgrade's own, of the type's units.
    (0x00472410, "mp_chat", Loop, 0, true),
    (0x0056aae0, "player_upgrade_all_units", Loop, 1, true),
    (0x0056af00, "player_upgrade_all", World, 1, true),
    (0x00619e10, "context_menu_reset", Output, 0, true),
    (0x0061b320, "context_menu_draw_item", Output, 2, true),
    (0x0047a880, "units_control_toggle", Output, 1, true),
    (0x004e3680, "main_screen_debug_key", World, 0, true),
    (0x005d08a0, "wonders_screen_show", Loop, 0, true),
    (0x004de2a0, "main_screen_tile_size", Answer, 2, true),
    // The map's scroll at its edges, which input_tick calls as the turn waits.
    (0x004de430, "main_screen_edge_scroll", Output, 0, true),
    // The clean map's toggle (civ3/ui/main_screen_jobs.cpp), which the Map menu's item 2 is.
    // The clean map is a bit of the debug bits, which the GAME record keeps.
    (0x004eb970, "main_screen_toggle_clean_map", World, 0, true),
    // The progress window's open (civ3/engine/progress_window.cpp), whose window the interface's
    // progress (main_gui_open_progress) makes.
    (0x0062ca60, "progress_window_open", Output, 4, true),
    (0x004de6f0, "main_screen_move_unit", World, 3, true),
    (0x004daa70, "main_screen_issue_command", World, 2, true),
    (0x004cbc20, "civilopedia_show_entry", Loop, 2, true),
    (0x005541f0, "message_log_jump", Output, 0, true),
    (0x004ecbd0, "main_screen_cities_popup", Loop, 0, true),
    (0x0056c7f0, "game_menu_show", Loop, 0, true),
    (0x004ded80, "main_screen_m_key", World, 0, true),
    (0x004ec5a0, "main_screen_clean_map_popup", Loop, 0, true),
    (0x00588610, "preferences_run", World, 0, true),
    (0x0056b040, "player_change_password", Loop, 0, true),
    (0x004de8b0, "main_screen_upgrade_all_units", World, 1, true),
    (0x006044b0, "window_set_cursor", Output, 1, true),
    // jgl's pump of a message (message_pump.cpp:38).
    (0x006268a0, "cursor_update", Host, 0, false),
    (0x004e2400, "main_screen_zoom_key", Output, 2, true),
    (0x004e25b0, "main_screen_bracket_key", Output, 2, true),
    (0x004e0130, "main_screen_retire", Loop, 0, true),
    (0x004dc5c0, "main_screen_confirm_revolution", Loop, 0, true),
    (0x00610510, "popup_clear_choices", Output, 2, true),
    (0x004e3370, "main_screen_choose_player", Loop, 2, true),
    (0x00604460, "window_set_cursor_image", Output, 3, true),
    (0x00471b10, "mp_send_goto", Host, 3, true),
    (0x00471c20, "mp_send_teleport", Host, 4, true),
    (0x00472d80, "mp_send_unit_target", Host, 4, true),
    (0x00472ec0, "mp_send_bombard", Host, 4, true),
    (0x00473520, "mp_send_join", Host, 5, true),
    (0x004738f0, "mp_send_air_action", Host, 4, true),
    (0x00473ea0, "mp_send_create_unit", Host, 5, true),
    (0x00474720, "mp_send_city_rally", Host, 3, true),
    (0x00475f70, "mp_send_landmass_rally", Host, 3, true),
    (0x004bdf10, "city_set_landmass_rally", World, 2, true),
    (0x004e3100, "main_screen_unit_target", World, 4, true),
    (0x004e3030, "main_screen_unit_action", World, 4, true),
    (0x004e6cb0, "main_screen_create_unit", World, 2, true),
    (0x004e7540, "main_screen_join", World, 4, true),
    (0x004e7830, "main_screen_join_air", World, 4, true),
    (0x004e3b10, "main_screen_tile_to_point", Answer, 4, true),
    (0x005fef70, "surface_draw_text", Output, 4, true),
    (0x005ff1a0, "surface_draw_text_in", Output, 6, true),
    (0x004e7e30, "menu_unit_item_write_text", Output, 0, true),
    (0x0061a2e0, "context_menu_disable_item", Output, 1, true),
    (0x004d7af0, "context_menu_split", Output, 3, true),
    (0x0061a160, "context_menu_add_separator", Output, 1, true),
    (0x005c6290, "unit_select", World, 0, true),
    (0x004da440, "main_screen_other_unit", World, 2, true),
    (0x00474510, "mp_send_wake_all", Host, 1, true),
    (0x00475180, "mp_send_wake_transported", Host, 1, true),
    (0x004743d0, "mp_send_fortify_all", Host, 1, true),
    (0x004ea590, "main_screen_wake_all", World, 1, true),
    (0x004ea400, "main_screen_wake_transported", World, 1, true),
    (0x004ea710, "main_screen_fortify_all", World, 1, true),
    (0x00407800, "aerial_view_open", Loop, 1, true),
    (0x004dd240, "main_screen_disorder_report", Loop, 2, true),
    (0x004732a0, "mp_send_city_citizens", Host, 5, true),
    (0x004b9e40, "city_can_conduct_espionage", Answer, 0, true),
    (0x004c18f0, "city_espionage_menu", Loop, 0, true),
    (0x0053b5c0, "governor_open", Loop, 0, true),
    (0x004742b0, "mp_send_abandon_city", Host, 3, true),
    (0x004ea8e0, "main_screen_abandon_city", World, 2, true),
    (0x004d8790, "main_screen_set_mode", World, 2, true),
    (0x004d8690, "main_screen_set_mode_range", World, 4, true),
    (0x004d8870, "main_screen_fortify", World, 1, true),
    (0x004d7f90, "main_screen_confirm_disband", Loop, 1, true),
    (0x004d8b80, "main_screen_confirm_upgrade", Loop, 1, true),
    (0x004d82b0, "main_screen_confirm_sacrifice", Loop, 1, true),
    (0x004d8ae0, "main_screen_load", World, 1, true),
    (0x004d9c80, "main_screen_found_city", World, 0, true),
    (0x004d8fb0, "main_screen_irrigate", World, 1, true),
    (0x004d9060, "main_screen_automate", World, 1, true),
    (0x004d9090, "main_screen_join_city", World, 1, true),
    (0x004d90d0, "main_screen_build_airfield", World, 1, true),
    (0x004d9170, "main_screen_build_radar_tower", World, 1, true),
    (0x004d9120, "main_screen_build_outpost", World, 1, true),
    (0x004d8f60, "main_screen_build_barricade", World, 1, true),
    (0x004d91c0, "main_screen_bombing", World, 1, true),
    (0x004d92c0, "main_screen_recon", World, 1, true),
    (0x004d93c0, "main_screen_intercept", World, 1, true),
    (0x004d93f0, "main_screen_rebase", World, 1, true),
    (0x004d94f0, "main_screen_precision_strike", World, 1, true),
    (0x004d95f0, "main_screen_sentry_wait", World, 1, true),
    (0x004d9620, "main_screen_auto_bombard", World, 1, true),
    (0x004e2c30, "main_screen_job_to_tile", World, 2, true),
    (0x004d97b0, "main_screen_road_to_tile", World, 1, true),
    (0x004d97e0, "main_screen_railroad_to_tile", World, 1, true),
    (0x004d9810, "main_screen_auto_trade_routes", World, 1, true),
    (0x004d9840, "main_screen_auto_irrigate", World, 1, true),
    (0x004d98f0, "main_screen_auto_clear_forest", World, 1, true),
    (0x004d9920, "main_screen_auto_clear_swamp", World, 1, true),
    (0x004d9950, "main_screen_auto_clear_pollution", World, 1, true),
    (0x004d9980, "main_screen_auto_city_actions", World, 1, true),
    (0x004d99b0, "main_screen_auto_save_tiles", World, 1, true),
    (0x004d99e0, "main_screen_auto_air_bombard", World, 1, true),
    (0x004d9ae0, "main_screen_auto_precision_strike", World, 1, true),
    (0x004d9be0, "main_screen_auto_save_city_tiles", World, 1, true),
    (0x004d9c10, "main_screen_go_to_city", World, 1, true),
    (0x004eb9c0, "main_screen_go_to_city_popup", Loop, 1, true),
    (0x004df360, "main_screen_destruct", StartUp, 0, true),
    (0x00557e70, "main_gui_reset_group_buttons", Output, 0, true),
    (0x004d7a70, "right_click_menu_destruct", StartUp, 0, true),
    (0x0062ba10, "movie_player_play", Output, 4, true),
    // It fills the right-click menu with the orders the city can take (civ3/ui/city_production_menu.cpp), whose
    // count and chosen item's link its one caller reads (main_screen_production_menu): that caller's world holds
    // the menu as the fill leaves it, links of the Civilopedia's improvements and unit types whose records the
    // link stubs give back (gen-ui's ui.rs, production_menu and pedia_links).
    (0x004b6050, "city_production_menu", World, 1, true),
    (0x00471fb0, "mp_send_production", Host, 3, true),
    (0x004c1d80, "city_restore_order", World, 0, true),
    // The shutdowns that game_shutdown calls before the fatal error's exit, of the process's devices.
    (0x0060bcd0, "feedback_shutdown", StartUp, 0, false),
    (0x005f9cd0, "sound_shutdown", StartUp, 0, false),
    (0x006204b0, "engine_shutdown", StartUp, 0, false),
    // The labels' load's, at each scenario's load: the text buffer's pool emptied and the old labels freed,
    // neither of which the load reads back, and a line of the file read into the pool.
    (0x0060f5f0, "string_pool_reset", World, 1, true),
    (0x0060f6c0, "text_labels_free", World, 0, false),
    (0x0060e6e0, "text_read_line_pooled", Host, 0, false),
    // A unit added to the animator's moves.
    (0x004f0290, "animator_add_moving", Output, 1, true),
    // The local player's slot of the network game's records, which the fatal error's message reads.
    (0x00495ab0, "mp_local_player_slot", Answer, 0, false),
    (0x004ba6d0, "city_can_add_specialist", Answer, 1, true),
    (0x00474650, "mp_send_unit_name", Host, 2, true),
    (0x004d9c40, "main_screen_rename_unit", Loop, 1, true),
    (0x004714c0, "mp_send_unit_command", Host, 2, true),
    (0x00470c90, "mp_queue_build_city", Host, 0, true),
    (0x004688f0, "mp_unit_wait", Host, 0, true),
    (0x00471700, "mp_send_end_turn", Host, 0, true),
    (0x00579f00, "navigator_toggle", Output, 0, true),
    (0x0057ad70, "map_view_draw", Output, 3, true),
    (0x006025a0, "window_redraw_rect", Output, 2, true),
    (0x0060b2e0, "button_set_text", Output, 1, true),
    (0x0049d240, "advisors_refresh", Output, 0, true),
    (0x004bfbf0, "city_draw_framed", Output, 7, true),
    (0x004ed2d0, "main_screen_group_move", World, 2, true),
    (0x005559e0, "main_gui_command_tooltip", Output, 1, true),
    (0x005f83e0, "sprite_draw_for_hud", Output, 6, true),
    (0x005fcab0, "surface_set_clip", Output, 1, true),
    (0x006000d0, "surface_draw_line", Output, 5, true),
    (0x005ffed0, "surface_set_transparent", Output, 2, true),
    (0x005ff1f0, "surface_draw_text_in_rect", Output, 3, true),
    (0x006009f0, "surface_draw_frame", Output, 6, true),
    (0x0055a400, "player_color", Answer, 0, true),
    // It writes the city's hud_icons and hud_drawn, which the CITY record saves (city.h:176); its callers
    // read neither after.
    (0x004b9c60, "city_draw_hud_icon", World, 3, true),
    (0x0062b1a0, "opengl_init", Output, 1, true),
    (0x0062b570, "opengl_set_opacity", Output, 1, true),
    (0x0062b490, "opengl_set_color", Output, 1, true),
    (0x0062b5b0, "opengl_set_line_width", Output, 1, true),
    (0x0062b450, "opengl_draw_line", Output, 4, true),
    (0x004c4c50, "map_renderer_draw_changed", Output, 2, true),
    (0x004c4ef0, "map_renderer_draw_fog", Output, 3, true),
    (0x004f0cd0, "map_list_erase", World, 2, true),
    (0x00602360, "form_fill_area", Output, 2, true),
    (0x00553b40, "main_gui_draw_messages", Output, 0, true),
    (0x004e46c0, "main_screen_goto_path", Output, 0, true),
    (0x004efb70, "animator_queue_animations", Output, 1, true),
    (0x00405fc0, "animations_step", Output, 4, true),
    (0x00402620, "animation_decode_frame", Output, 2, true),
    (0x004f0b90, "animator_place", Output, 6, true),
    (0x005da590, "volcano_offset", Output, 2, true),
    (0x004f0320, "animator_draw_animation", Output, 4, true),
    (0x00403120, "animation_draw_extra", Output, 4, true),
    // It resets an army's army_top_defender where that unit is gone, which combat reads
    // (combat_units.cpp:253).
    (0x004f08f0, "animator_draw_units", World, 3, true),
    (0x004f0780, "animator_draw_deaths", Output, 4, true),
    (0x004d7d40, "map_message_draw", Output, 2, true),
    (0x005c6570, "unit_activate", World, 0, true),
    (0x004f04f0, "animator_end_message", Output, 1, true),
    (0x006025f0, "window_present", Output, 1, true),
    (0x00425060, "city_form_list_refresh", Output, 0, true),
    (0x00598a90, "scenario_unit_art_path", Host, 4, true),
    (0x005d7ff0, "map_draw_tile_yields", Output, 7, true),
    (0x00425300, "city_form_load_improvement_art", Host, 0, true),
    (0x00425730, "city_form_center", Output, 0, true),
    (0x0049d2b0, "advisors_can_close", Output, 0, true),
    (0x004bf660, "city_draw_citizens", Output, 3, true),
    (0x005b18c0, "tutorial_city_screen_lessons", Loop, 0, true),
    // These three run the animator, whose only rand is the screen's shake, which never runs (draws.rs,
    // SHAKE): the city screen's pictures alone.
    (0x00421b20, "city_form_close", Output, 0, true),
    (0x0041bce0, "city_form_previous_city", Output, 0, true),
    (0x0041bae0, "city_form_next_city", Output, 0, true),
    (0x00474e60, "mp_send_clear_queue", Host, 1, true),
    (0x0060bd90, "feedback_on", Host, 0, false),
    (0x0060bd20, "feedback_play", Host, 1, false),
    (0x004bec50, "city_citizen_at", Answer, 3, true),
    // A click shows the popup of the citizen's unhappiness modally.
    (0x0041f030, "city_form_citizen_tip", Loop, 4, true),
    (0x00420860, "city_form_draw_highlighted_yields", Output, 3, true),
    (0x004205b0, "city_form_hover_tile", Output, 2, true),
    (0x00420ae0, "city_form_unit_row_at", Answer, 2, true),
    // Not the real one: region_map_show_tip's and region_map_timer's worlds hold no tip window that
    // it would draw through.
    (0x00609bf0, "window_show_tip", Output, 2, true),
    (0x00602440, "window_fill_rect", Output, 5, true),
    (0x004191c0, "city_form_draw_header", Output, 2, true),
    (0x00421cb0, "city_form_fill_improvements", Output, 0, true),
    (0x005ff840, "surface_draw_text_fit", Output, 4, true),
    (0x004bfab0, "city_draw_production_income_icons", Output, 2, true),
    (0x0041dfd0, "city_form_draw_stock", Output, 6, true),
    (0x005ff480, "surface_draw_text_right", Output, 4, true),
    (0x0041c920, "city_form_draw_luxuries", Output, 0, true),
    (0x005ff0e0, "surface_draw_text_centered", Output, 5, true),
    (0x004c0750, "city_draw_units", Output, 6, true),
    (0x005ba750, "unit_draw_health_bar", Output, 4, true),
    (0x0060d2c0, "scroll_bar_set_range", Output, 2, true),
    (0x0060d340, "scroll_bar_set_position", Model, 1, true),
    (0x004228a0, "city_form_draw_production_art", Output, 3, true),
    (0x005fd750, "surface_draw_text_centered_in", Output, 6, true),
    (0x00473c30, "mp_send_end_deals", Host, 2, true),
    (0x0051c860, "message_list_append", Output, 3, true),
    (0x00517b70, "diplomacy_form_ai_answer", Output, 0, true),
    (0x0051b4f0, "diplomacy_form_ai_mood", Output, 0, true),
    // The advisor's words draw from rand, whose seed the rules draw from too; its callers do not call rand
    // themselves.
    (0x0042b2a0, "advisor_say", World, 1, true),
    (0x005161a0, "diplomacy_form_print_any_message", Output, 2, true),
    (0x00510730, "diplomacy_form_print_ai_message", Output, 2, true),
    (0x005157e0, "diplomacy_form_print_message", Output, 2, true),
    (0x0050e4a0, "diplomacy_form_print_tradable_item_name", Output, 6, true),
    (0x00518aa0, "diplomacy_form_draw_tradeable_items", Output, 1, true),
    (0x00519500, "diplomacy_form_draw_table", Output, 0, true),
    (0x005182f0, "diplomacy_form_draw_advice", Output, 0, true),
    (0x005184f0, "diplomacy_form_draw_their_message", Output, 0, true),
    (0x005187a0, "diplomacy_form_draw_our_choices", Output, 0, true),
    (0x0051c3e0, "diplomacy_form_draw_expressions", Output, 1, true),
    (0x0055a460, "player_dim_color", Answer, 0, true),
    (0x005fe8a0, "surface_line_height", Answer, 0, true),
    (0x00437f80, "player_would_trade_tech", Answer, 2, true),
    (0x00517150, "diplomacy_form_end_meeting", World, 0, true),
    (0x005fe1f0, "surface_wrap_text", Output, 3, true),
    (0x0050ea50, "surface_wrap_line", Output, 2, true),
    (0x00565400, "territory_bounce_trespassers", World, 1, true),
    (0x00472940, "mp_send_accept_deal", Host, 1, true),
    (0x004729c0, "mp_send_offer", Host, 6, true),
    (0x00473dd0, "mp_send_bounce_trespassers", Host, 2, true),
    (0x00612b90, "popup_prepare", Output, 0, true),
    // The advice draws from rand, whose seed the rules draw from too, as do advisor_quip and the advisors'
    // advice below; advisor_advice, which calls them, does not call rand itself, nor do its callers.
    (0x0042b310, "advisor_advice", World, 1, true),
    (0x0042a9b0, "advisor_quip", World, 1, true),
    (0x0055a130, "player_leader_possessive", Answer, 2, true),
    (0x005010e0, "player_third_of_relation_1", Answer, 1, true),
    (0x00448b00, "player_best_unit", Answer, 0, true),
    (0x004f8dc0, "culture_compare_text", Answer, 2, true),
    (0x005afcd0, "trade_net_resource_amount", Answer, 3, true),
    (0x004292f0, "domestic_advisor_advice", World, 1, true),
    (0x004295f0, "trade_advisor_advice", World, 1, true),
    (0x00429970, "military_advisor_advice", Output, 1, true),
    (0x0042a200, "culture_advisor_advice", World, 1, true),
    (0x0042a4f0, "science_advisor_advice", Output, 1, true),
    (0x005356b0, "foreign_advisor_first_spoken", Answer, 0, true),
    (0x00535680, "foreign_advisor_next_word_kind", Output, 0, true),
    // It draws from rand too; its callers advisor_advice and foreign_advisor_on_move do not call it themselves.
    (0x00534cf0, "foreign_advice_text", World, 2, true),
    (0x0049dca0, "advisors_evaluate", Answer, 3, true),
    (0x0061bca0, "process_text_snippet", Model, 2, false),
    (0x00522890, "domestic_advisor_arrange", Output, 0, true),
    (0x005741c0, "military_advisor_arrange", Output, 0, true),
    (0x00577a40, "military_advisor_destruct", StartUp, 0, true),
    (0x005778e0, "unit_rows_reset", Output, 0, true),
    (0x00577120, "unit_rows_erase", Output, 2, true),
    (0x005778a0, "unit_row_reset", Output, 0, true),
    (0x005769d0, "unit_rows_resize", Output, 2, true),
    (0x00576de0, "unit_rows_insert", Output, 3, true),
    (0x0058ac80, "int_vector_destruct", Paired, 0, true),
    (0x0061df70, "check_box_reset", Output, 0, true),
    (0x0061e130, "check_box_set_text", Output, 3, true),
    (0x0061e360, "check_box_set_checked", Output, 1, true),
    (0x0060ceb0, "scroll_bar_create", Output, 7, true),
    (0x0052fb40, "foreign_advisor_arrange", Output, 0, true),
    (0x0054c600, "unit_icon_index", Host, 3, false),
    // Its callers read none of the popup it makes: a static's constructor
    // (screen_statics.cpp:131) registers its destructor next, and the
    // diplomacy screen's (diplomacy_form.cpp:905, diplomacy_click.cpp:339)
    // pass it only to stubs (popup_form_set_text, popup_show and the
    // destructors).
    (0x004a0090, "game_popup_construct", Model, 0, true),
    (0x00427360, "game_popup_destruct", Paired, 0, true),
    (0x004c8220, "leader_art_load", Host, 3, true),
    // Its sway draws from rand, whose seed the rules draw from too (leader_art_advance): its stub
    // draws as the function can (UI_STUBS' loop).
    (0x004c8400, "leader_art_draw", World, 2, true),
    (0x004c8590, "leader_art_reset", Output, 0, true),
    (0x004c8880, "leader_art_set_mood", Output, 1, true),
    (0x004c89a0, "leader_art_mood_up", Output, 0, true),
    (0x004c8ad0, "leader_art_mood_down", Output, 0, true),
    (0x006010c0, "flc_open", Host, 4, true),
    (0x00516e80, "diplomacy_form_ask_peace", World, 0, true),
    (0x00517610, "diplomacy_form_propose_deal", World, 1, true),
    (0x00517ee0, "diplomacy_form_advise_trade", Output, 0, true),
    (0x00476040, "mp_send_alliance_peace", Host, 2, true),
    (0x00472a90, "mp_send_deal", Host, 4, true),
    (0x0043bcd0, "player_ai_make_up_deal", World, 6, true),
    (0x0043c9b0, "player_ai_propose_loan", World, 5, true),
    (0x0043dab0, "player_ai_propose_passage", World, 5, true),
    (0x0043d610, "player_ai_peace_terms", World, 3, true),
    (0x00440cc0, "player_ai_crowded_by", Answer, 1, true),
    (0x00501390, "player_capitals_share_landmass", Answer, 1, true),
    (0x0050df80, "diplomacy_form_choose_player", Loop, 1, true),
    // The diplomacy screen as a window (civ3/ui/diplomacy_window.cpp): its
    // destructor, the leader's art's close, the network's messages and the
    // session's slot of a player, the voice chat's stop and the window's keys.
    (0x00504690, "diplomacy_form_destruct", StartUp, 0, true),
    (0x004c8980, "leader_art_close", Output, 0, true),
    (0x004728b0, "mp_send_end_audience", Host, 2, true),
    (0x00474df0, "mp_send_expression", Host, 3, true),
    (0x00469780, "mp_slot_of_player", Answer, 1, true),
    (0x0049bcf0, "voice_transmit_stop", Host, 0, false),
    (0x0049bda0, "voice_transmit_start", Host, 0, false),
    (0x00473450, "mp_send_mobilization", Host, 2, true),
    (0x006088b0, "window_route_key", Output, 2, true),
    (0x00469880, "mp_pump", Host, 0, true),
    (0x004726a0, "mp_send_audience", Host, 2, true),
    (0x0054f370, "main_menu_choose", Loop, 0, false),
    (0x00585bc0, "prefs_read_setup", Host, 1, false),
    (0x005fd6b0, "surface_draw_text_at", Output, 5, true),
    (0x005fd8b0, "surface_draw_text_right_width_with_font", Output, 6, true),
    (0x005fd860, "surface_draw_text_centered_at_with_font", Output, 5, true),
    (0x005fda00, "surface_draw_text_lines", Output, 5, true),
    (0x005dcd50, "world_setup_run", Loop, 2, true),
    (0x005dcf70, "world_setup_load_art", Host, 2, true),
    (0x005dd980, "world_setup_release_art", Output, 0, true),
    // Its one caller, main_menu_new_game (front_end.cpp:675), passes the
    // screen only to the stubs of its run and destructor.
    (0x005dc910, "world_setup_construct", Model, 0, true),
    (0x005dcac0, "world_setup_destruct", Paired, 0, true),
    (0x0054e140, "game_set_up", Loop, 1, false),
    (0x006021e0, "window_set_rect", Output, 6, true),
    (0x0062b750, "font_text_width", Answer, 1, true),
    (0x006238b0, "text_field_create", Output, 6, true),
    (0x00625f40, "text_field_set_limit", Model, 1, true),
    (0x00549d10, "popup_load_art", Host, 0, false),
    (0x006219a0, "combo_set_topbar", Output, 1, false),
    (0x006219f0, "combo_set_buttons", Output, 1, false),
    (0x00582e50, "player_setup_list_civs", Output, 1, true),
    (0x00582f80, "player_setup_fill_lists", Output, 0, true),
    (0x00585710, "player_setup_make_civ_list", Output, 0, true),
    (0x005857e0, "player_setup_count_civs", World, 0, true),
    (0x005858d0, "player_setup_read_rules", World, 0, true),
    (0x004ccf10, "civilopedia_show", Loop, 0, true),
    (0x004c98a0, "civilopedia_clear", Output, 0, true),
    (0x004cda00, "civilopedia_entry_sort_allowed", Output, 0, true),
    (0x004d5c30, "civilopedia_section_construct", Model, 4, true),
    (0x004d04e0, "civilopedia_building_construct", Model, 1, true),
    (0x004ce710, "civilopedia_good_construct", Model, 1, true),
    (0x004d3c00, "civilopedia_worker_job_construct", Model, 2, true),
    (0x004d2800, "civilopedia_terrain_construct", Model, 2, true),
    (0x005f9300, "sound_mixer_set_volume", Host, 2, true),
    (0x005940f0, "scenario_set_up", World, 0, true),
    // The global object's life (civ3/game/scenario_life.cpp): each part's
    // constructor and destructor, which its own tests copy, and what the
    // run calls, which works on the rest of the game: the start-up (al, its
    // failure), the game's loop and the interface's art and texts freed.
    (0x004c92d0, "scenario_construct", StartUp, 0, true),
    (0x00593f40, "scenario_base_construct", StartUp, 0, true),
    (0x0059b5a0, "biq_version_set_title", StartUp, 1, true),
    (0x004a0ea0, "fighter_construct", StartUp, 0, true),
    (0x005d8990, "map_construct", StartUp, 0, true),
    (0x005f3a80, "map_base_construct", StartUp, 0, true),
    (0x005e89d0, "map_job_construct", StartUp, 1, true),
    (0x005ea600, "tile_set_map", StartUp, 1, false),
    (0x004c2980, "map_renderer_construct", StartUp, 0, true),
    (0x004c9500, "scenario_destruct", StartUp, 0, true),
    (0x004c7ae0, "map_renderer_destruct", StartUp, 0, true),
    (0x005f3c10, "map_base_destruct", StartUp, 0, true),
    (0x004f61b0, "game_loop", Loop, 1, false),
    (0x0049dad0, "advisors_free_art", StartUp, 0, true),
    (0x00407a70, "aerial_view_free_art", StartUp, 0, true),
    (0x0054ba70, "interface_art_free", StartUp, 0, false),
    (0x0054c5c0, "improvement_art_free", StartUp, 0, false),
    (0x0054a540, "combo_art_free", StartUp, 0, false),
    (0x004e2ae0, "main_screen_save_scroll_speed", Host, 0, true),
    (0x005d8a70, "map_free", StartUp, 0, true),
    // WinMain's (civ3/game/win_main.cpp): what it sets up, which their own
    // tests copy, and the engine's start, CPU-info, the force feedback's
    // start and the run, which work on the rest of the process.
    (0x004406e0, "flavor_prefs_read", Host, 0, false),
    (0x00405f90, "unit_art_set_up", StartUp, 1, true),
    (0x00406cf0, "unit_art_init_tables", StartUp, 0, false),
    (0x00403730, "unit_art_init_lists", StartUp, 0, false),
    (0x00403d10, "unit_art_build_dim_tables", StartUp, 0, false),
    (0x00620310, "engine_start", StartUp, 4, false),
    (0x0062ce00, "cpu_info", Host, 2, false),
    (0x0060bad0, "feedback_initialize", StartUp, 2, false),
    (0x004c9170, "scenario_run", Loop, 3, true),
    (0x0054f540, "main_menu_music", Host, 0, false),
    (0x0051f250, "domestic_advisor_reset_for_game", World, 0, true),
    (0x005b0010, "trade_advisor_reset_for_game", World, 0, true),
    (0x00576670, "military_advisor_reset_for_game", World, 0, true),
    (0x00535a30, "foreign_advisor_reset_for_game", World, 0, true),
    (0x004fbdb0, "culture_advisor_reset_for_game", World, 0, true),
    (0x005b0b00, "tutorial_set_on", World, 1, true),
    (0x0059b200, "scenario_load_default", Host, 1, true),
    (0x0054ea40, "main_menu_new_game", Loop, 1, false),
    (0x004aaa40, "campaign_chosen", Host, 0, true),
    (0x004e0520, "main_screen_preferences", Loop, 0, true),
    (0x004f8a00, "credits_run", Loop, 0, true),
    // The credits' run's set-up and loading (civ3/ui/credits.cpp), of which the run
    // reads nothing: the window's place, font, line height and button, and the art and lines that the
    // loading reads from the install's files (credits_draw.rs has states of what they leave).
    (0x004f7670, "credits_set_up", Output, 0, true),
    (0x004f77b0, "credits_load", Host, 0, true),
    (0x005f9c50, "sound_open_device", Host, 2, false),
    (0x00537540, "sound_set_up", Host, 0, true),
    (0x004848a0, "mp_game_type_reset", Host, 1, true),
    (0x004858f0, "mp_session_reset", Host, 0, true),
    (0x00485870, "mp_player_records_clear", Host, 0, true),
    (0x00486710, "mp_session_run", Loop, 0, true),
    (0x00467d20, "mp_reset_players", Host, 0, true),
    (0x00468330, "mp_reset", Host, 0, true),
    (0x0049a920, "mp_host_session", Loop, 2, false),
    (0x0047f3e0, "mp_lobby_run", Loop, 0, true),
    (0x00494630, "mp_setup_screen", Loop, 2, false),
    // GameSpy's staging room's run (0x00497dc0, unreachable): the original main menu's for the
    // lobby's results 1 and 3, which the lobby's stub never gives.
    (0x00497dc0, "gamespy_staging_run", Host, 1, true),
    // The join's connects of the setup screen's set-up (mp_session_set_up), which open DirectPlay's
    // session by its address or its name: whether it joined (al).
    (0x0047aea0, "mp_connect_direct", Host, 2, true),
    (0x0047afa0, "mp_joining_run_address", Host, 2, true),
    // This machine's name in DirectPlay's session, which the leader's names and the start set through
    // the peer's COM object.
    (0x0049a850, "mp_set_player_name", Host, 1, false),
    // The setup screen's chat, which the Enter key sends: its message to every machine through
    // DirectPlay.
    (0x00492c10, "mp_session_send_chat", Host, 0, true),
    // A line added to the setup screen's log, which its scroll bar's range and place follow: the call
    // log has the line and its colour.
    (0x00491460, "mp_session_add_line", Output, 2, true),
    // The new multiplayer game's players (civ3/ui/mp_setup_start.cpp), which the start calls after the
    // map's generation (whose stubs make none of its draws) and tested apart: it resets the game and
    // gives the played records' players their civilizations, starts and colours.
    (0x005a1b20, "mp_start_players", World, 0, false),
    (0x00626ec0, "gamespy_qr_shutdown", Host, 1, false),
    // GameSpy's peer shut down as the setup screen's run ends (mp_session_run), which closes its sockets
    // (WinSock's) where the lobby made one.
    (0x00622840, "gamespy_peer_shutdown", Host, 1, false),
    (0x006026e0, "form_blit_rect", Output, 1, true),
    (0x0062c810, "menu_bar_hover", Output, 2, true),
    // The controls' constructors, whose callers (other controls' and screens'
    // constructors) write their own vtables and fields after them and read
    // none of theirs: list_box_construct's (file_browser_setup.cpp:104,
    // screen_statics.cpp:259, picker.cpp:252, popup_choices_parts.cpp:64,
    // tagged_list_box.cpp:48, scenario_screen.cpp:532), radio_list_construct's
    // (era_splash.cpp:390, screen_statics.cpp:712, popup_choices_parts.cpp:65),
    // check_box_construct's (popup_choices_parts.cpp:66, advisor_foreign.cpp:1448,
    // audio_policy.cpp:808, governor.cpp:199, screen_statics.cpp:261), and
    // choice_grid_construct's and text_field_base_construct's one,
    // popup_choices_construct (popup_choices_parts.cpp:67-68). Of the list
    // part, radio_list_construct reads the first text colour (below).
    (0x0060bda0, "list_part_construct", Model, 0, true),
    (0x00615ce0, "list_box_construct", Model, 1, true),
    (0x0061c7e0, "radio_list_construct", Model, 1, true),
    (0x0061de30, "check_box_construct", Model, 1, true),
    (0x006142d0, "choice_grid_construct", Model, 1, true),
    (0x0061f460, "text_field_base_construct", Model, 1, true),
    (0x0061dfc0, "check_box_attach", Output, 4, true),
    (0x0061f610, "text_field_make", Output, 4, true),
    (0x00614a30, "choice_grid_attach", Output, 4, true),
    (0x0061c910, "radio_list_attach", Output, 4, true),
    (0x0061fc60, "text_field_layout", Output, 0, true),
    (0x00614e20, "choice_grid_layout", Output, 0, true),
    (0x0061c8d0, "radio_list_reset", Output, 0, true),
    (0x00614940, "choice_grid_prepare", Output, 1, true),
    (0x00614a10, "choice_grid_set_arena", Output, 1, true),
    (0x0061f5b0, "text_field_reset", Output, 0, true),
    (0x0060c660, "list_part_set_allocation", Output, 1, true),
    (0x0060c7a0, "list_part_set_arena", Output, 1, true),
    // The interface's art (civ3/ui/interface_art.cpp): what interface_load_art
    // and startup_load_art call, the title's art, the explosions' shade
    // tables, the controls' and cursors' art, and the other loaders. Each
    // reads its PCX files, and interface_load_art runs at each scenario's
    // load (scenario_load_art), not only at the start-up.
    (0x0054b180, "title_load_art", Host, 0, false),
    (0x0062c090, "shade_tables_make", Host, 2, false),
    (0x0054a550, "controls_load_art", Host, 0, false),
    (0x0054aec0, "cursors_load_art", Host, 0, false),
    (0x005497d0, "cities_load_art", Host, 0, false),
    (0x0054ac00, "domestic_load_aux_icon", Host, 0, false),
    (0x0054b780, "cities_load_icons", Host, 0, false),
    (0x0054b890, "movement_leds_load", Host, 0, false),
    (0x0054acd0, "foreign_advisor_load_art", Host, 0, false),
    (0x0054bef0, "improvement_art_load", Host, 1, false),
    (0x0054a2c0, "units_load_art", Host, 0, false),
];
/// The scenario's start-up's (civ3/game/start_up.cpp, #282): the functions it calls that have it as
/// their only caller, whose tests are their own (the screens' start-ups, the start-up's folders and
/// fonts), and the flavours' reset, whose other callers are FLAV's reader's, a stub itself. The call
/// log has them with their objects and arguments.
pub const START_UP_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x00550760, "startup_init", StartUp, 0, false),
    (0x004e2b00, "main_screen_init", StartUp, 0, true),
    (0x004c3080, "map_renderer_init", StartUp, 5, true),
    (0x0049db60, "advisors_init", StartUp, 0, true),
    (0x0057b4d0, "palace_view_init", StartUp, 0, true),
    (0x004fcfc0, "demographics_init", StartUp, 0, true),
    (0x00407940, "aerial_view_init", StartUp, 0, true),
    (0x00416eb0, "city_form_init", StartUp, 0, true),
    (0x005049d0, "diplomacy_form_init", StartUp, 0, true),
    (0x0042b260, "advisor_words_init", StartUp, 0, true),
];
/// The scenario's loads (civ3/game/scenario_load.cpp): what they call that reads the install's
/// files or plays the interface (the load sequence, the BIQ file's write, the folders, the scenario
/// screen, the art's and texts' loaders), whose tests are their own. The call log has them with
/// their objects and arguments.
pub const LOAD_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    // The game menu's tail jumps (0x0056c7f0), each tested apart.
    (0x0056c980, "game_menu_show_map", Loop, 0, true),
    (0x004e2a90, "main_screen_load_game", Loop, 0, true),
    (0x004e0500, "main_screen_leave", World, 0, true),
    (0x00473040, "mp_save_game", Host, 0, true),
    // The victory movie's play (0x004e2820), tested apart.
    (0x0062ba10, "movie_player_play", Output, 4, true),
    (0x0059ab50, "scenario_load_sequence", Host, 2, true),
    (0x00597fe0, "scenario_find_folder", Host, 1, true),
    (0x00586fb0, "prefs_write_string", Host, 2, false),
    (0x0059cd50, "scenario_screen_destruct", Paired, 0, true),
    (0x0059a760, "scenario_load_art", Host, 1, true),
    (0x0054d380, "scenario_set_script_path", Host, 0, false),
    (0x005366c0, "interface_sound_load", Host, 0, true),
    (0x0054b9f0, "interface_load_art", Host, 0, false),
    (0x00417520, "city_form_load_art", Host, 0, true),
    (0x004c9930, "civilopedia_read", Host, 3, true),
    (0x0053e4b0, "history_book_load_art", Host, 0, true),
    (0x00556670, "main_gui_load_art", Host, 0, true),
    (0x00406540, "unit_art_load_palettes", Host, 0, true),
    (0x004abc80, "citizen_art_load", Host, 0, true),
    (0x004ec400, "main_screen_load_leaders", Host, 0, true),
    (0x0049dc70, "advisors_load_all", Host, 0, true),
    (0x00505550, "diplomacy_form_load_tables", Host, 0, true),
    (0x00504da0, "diplomacy_form_load_art", Host, 0, true),
    (0x0059dd50, "scenario_lists_fill", Host, 0, true),
    (0x0059d220, "scenario_screen_list", Output, 0, true),
    (0x0059ce50, "scenario_screen_end", Output, 0, true),
    (0x0057a7f0, "minimap_draw", Output, 3, false),
    (0x0059eb70, "scenario_screen_load_labels", Host, 0, true),
    (0x0059dab0, "scenario_screen_load_art", Host, 0, true),
    (0x0059d150, "scenario_screen_make_buttons", Output, 0, true),
];
/// The game poll's callees (civ3/net/poll.cpp) that its world does not hold, as (entry, name,
/// reason, stack arguments), all thiscall on the network object: the step's animations and
/// cities' events, the host's latency, the wait dialog's close,
/// the held messages' handlers and the rules' resynchronisation.
pub const NET_POLL_STUBS: &[(i64, &str, Why, i64)] = &[
    (0x0046bf10, "mp_play_animations", World, 0),
    (0x0046cf40, "mp_show_deferred_popup", World, 0),
    (0x0046ebf0, "mp_send_latency", World, 1),
    (0x0047de70, "mp_wait_dialog_close", Output, 0),
    (0x0046f8b0, "mp_handle_message", World, 1),
    (0x00478eb0, "mp_apply_resynch", World, 1),
];
/// The network layer's functions that the lobby's popups call (civ3/ui/mp_joining.cpp,
/// mp_waiting.cpp): the joins of a listed session, of an IPv4 address as a number and as text, and
/// the connect's state asked again. The layer's remark, which its host list's functions call, is
/// late_4's model (mp_layer_remark).
/// (entry, name, why, stack arguments, thiscall).
pub const MP_POPUP_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x0049ae60, "mp_join_found_host", Host, 3, false),
    (0x0049af60, "mp_connect_ip", Host, 4, false),
    (0x0049ad80, "mp_join_complete", Host, 0, false),
];
/// The handlers of the held messages' switch (mp_handle_message, civ3/net/received.cpp): each changes the
/// game's state of its kind's message (units, cities, players, the diplomacy screen), which the switch
/// does not read back; their own tests run them on their callees' worlds. The switch is their only
/// caller.
pub const MP_HANDLER_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x00478e80, "mp_receive_preferences", World, 1, true),
    (0x00479c40, "mp_receive_research", World, 1, true),
    (0x00479d30, "mp_receive_diplomacy", World, 1, true),
    (0x00479da0, "mp_receive_palace", World, 1, true),
    (0x0047a1f0, "mp_receive_unit_status", World, 1, true),
    (0x0047a590, "mp_receive_contacts", World, 1, true),
    (0x004787e0, "mp_receive_abandon_city", World, 1, true),
    (0x0047a510, "mp_receive_request_end", World, 1, true),
    (0x00479bb0, "mp_receive_run_game", World, 1, true),
    (0x00479b70, "mp_receive_wake_transported", World, 1, true),
    (0x00479cc0, "mp_receive_check_elimination", World, 1, true),
    (0x00478b80, "mp_receive_queue_add", World, 1, true),
    (0x0047a5f0, "mp_receive_landmass_rally", World, 1, true),
    (0x00477590, "mp_receive_unit_set_state", World, 1, true),
    (0x00477260, "mp_receive_go_to", World, 1, true),
    (0x00478190, "mp_receive_unit_target", World, 1, true),
    (0x004784d0, "mp_receive_join", World, 1, true),
    (0x00478900, "mp_receive_nuke", World, 1, true),
    (0x00478ac0, "mp_receive_air_bombard", World, 1, true),
    (0x00476fb0, "mp_receive_unit", World, 1, true),
    (0x00476e60, "mp_receive_unit_command", World, 1, true),
    (0x004771a0, "mp_receive_unit_wake", World, 1, true),
    (0x00478250, "mp_receive_unit_order", World, 1, true),
    (0x0047a670, "mp_receive_rebase", World, 1, true),
    (0x0047a440, "mp_receive_attack", World, 1, true),
    (0x00477330, "mp_receive_rate_change", World, 1, true),
    (0x00479be0, "mp_receive_city_owner", World, 1, true),
    (0x00477620, "mp_receive_specialist_type", World, 1, true),
    (0x00478bd0, "mp_receive_expression", World, 1, true),
    (0x00479e00, "mp_receive_pillage", World, 1, true),
    (0x004768c0, "mp_receive_battle", World, 1, true),
    (0x00476a90, "mp_receive_capture", World, 1, true),
    (0x004761e0, "mp_receive_found_city", World, 1, true),
    (0x004785c0, "mp_receive_air_action", World, 1, true),
    (0x00478b30, "mp_receive_airdrop", World, 1, true),
    (0x00478890, "mp_receive_defensive_bombard", World, 1, true),
    (0x00478970, "mp_receive_missile_tile", World, 1, true),
    (0x004789d0, "mp_receive_interception", World, 1, true),
    (0x00478a40, "mp_receive_intercepted", World, 1, true),
    (0x00479e50, "mp_receive_unit_experience", World, 1, true),
    (0x00476d80, "mp_receive_production", World, 1, true),
    (0x00477500, "mp_receive_queue_set", World, 1, true),
    (0x00478350, "mp_receive_city_citizens", World, 1, true),
    (0x00478c00, "mp_receive_clear_queue", World, 1, true),
    (0x0047a230, "mp_receive_spaceship_choice", World, 1, true),
    (0x0047a530, "mp_receive_capture_city", World, 1, true),
    (0x00477090, "mp_receive_goals", World, 1, true),
    (0x00479c70, "mp_receive_unlock_technology", World, 1, true),
    (0x0047a640, "mp_receive_alliance_peace", World, 1, true),
    (0x0047a4c0, "mp_receive_end_deal_item", World, 1, true),
    (0x00478710, "mp_receive_end_deals", World, 1, true),
    (0x00478110, "mp_receive_espionage", World, 1, true),
    (0x00477c70, "mp_receive_accept_deal", World, 1, true),
    (0x00477df0, "mp_receive_offer", World, 1, true),
    (0x00477e90, "mp_receive_deal", World, 1, true),
    (0x004780f0, "mp_receive_clear_deal", World, 1, true),
    (0x00476330, "mp_receive_step", World, 1, true),
    (0x00478fe0, "mp_receive_un_election", World, 1, true),
    (0x00479370, "mp_receive_un_vote", World, 1, true),
];
pub const POLICY_UI_STUBS: &[(i64, &str, Why, i64, bool)] = &[
    (0x0060cd50, "scroll_bar_reset", Output, 0, true),
    (0x00620c80, "picker_create", Output, 6, true),
    (0x00621010, "picker_reset", Output, 0, true),
    (0x00621550, "picker_open", Loop, 0, true),
    (0x00495a70, "mp_poll", Host, 0, false),
    (0x004750b0, "mp_send_preferences", Host, 2, true),
    (0x005ff300, "surface_draw_text_centered_at", Output, 4, true),
];

fn late_0(t: &mut Tables) {
    // Their entries.
    t.stubs_list(&[
        (0x00653832, "calloc", Heap), (0x00649fa7, "malloc", Heap), (0x0064b4fa, "realloc", Heap), (0x00649ebe, "free", Heap),
        (0x00649a8b, "operator_new", Heap), (0x00649a80, "operator_delete", Heap),
        (0x1004d9d0, "crt_operator_new", Heap), (0x1004d760, "crt_operator_delete", Heap), (0x1004e0a0, "crt_malloc", Heap),
        (0x1004ebe0, "crt_free", Heap),
        (0x0064caf8, "_amsg_exit", Exit), (0x0064aa07, "cxx_throw_exception", Exit), (0x005cd6b0, "flak_range_error_text", Uncopyable),
        (0x005b2670, "flak_range_error", Uncopyable), (0x0064a918, "exception_construct", Uncopyable),
        (0x0064e3c5, "_heap_init", Heap), (0x0064a10e, "exit", Exit), (0x0064a11f, "_exit", Exit),
        (0x0064f6f0, "_msize", Heap), (0x004ef9f0, "animator_remove_animation", Output),
        (0x005da7d0, "tile_destruct", World),
        // It sets the tile's sight mask, which sight reads (map_sight.cpp:136); its callers read none after it.
        (0x005d6500, "map_refresh_tile", World),
        (0x004b0e80, "city_recompute_yields_and_happiness", World), (0x0057def0, "trade_net_road_changed", World),
        (0x0056d770, "city_owner_at", Answer), (0x0056d7a0, "building_owner_at", Answer), (0x0056d340, "combat_occupier_at", Answer),
        (0x0056d630, "occupier_at", Answer), (0x005a6060, "count_units_at", Answer),
        (0x005b2370, "unit_escorters_reset", World),
        (0x004069e0, "effect_animation_load", Host), (0x004058b0, "unit_type_art_frame_count", Answer),
        (0x005b2cd0, "unit_add_escorter", World),
        (0x005b0380, "deferred_delete", World),
        (0x005cdac0, "error_message", Exit),
        (0x0064a4af, "eh_vector_constructor_iterator", Model), (0x0064a257, "eh_vector_destructor_iterator", Model),
        (0x0061c570, "text_param_int", Output), (0x0061c5a0, "text_param_string", Output),
        (0x0060f6a0, "text_buffer_check_ptr", Model), (0x00495840, "popup_set_text_key", Output), (0x006193a0, "popup_add_choice", Model),
        (0x00611530, "popup_show", Loop), (0x004c1f80, "hash_table_look_up", Answer), (0x0057f0a0, "trade_net_connected", Answer),
        (0x0055e730, "player_imports_resource", Answer), (0x0055e850, "player_count_resource_offers", Answer),
        (0x00558f70, "player_is_enemy_unit", Answer), (0x0056a7c0, "player_can_build_unit", Answer),
        (0x0056a2a0, "player_can_build_improvement", Answer), (0x004ae280, "city_largest_adjacent_sea", Answer),
        (0x004bb2a0, "city_resisting_citizens", Answer), (0x005eedb0, "map_largest_adjacent_sea", Answer),
        (0x005f39e0, "map_has_fresh_water", Answer), (0x005f37f0, "map_river_within", Answer), (0x005f38c0, "map_lake_within", Answer),
        (0x005da1a0, "tile_resource_visible_to", Answer), (0x0056cd80, "map_river_defence_bonus", Answer),
        (0x005bcae0, "unit_army_bonus", Answer),
        (0x005392d0, "game_preferences_for", Answer), (0x00474140, "mp_despawn", Host),
        // The bombard's animation draws from rand (0x005caf80's own call), whose seed the rules draw from too;
        // no tested function draws from rand after it (civ3-tester draws), so its stub makes none.
        (0x005631b0, "player_count_aggression", World), (0x005caf80, "unit_bombard_animation", World),
        (0x005b3ab0, "unit_can_pillage", Answer),
        (0x005b3040, "unit_set_state", Model),
        (0x005c3510, "unit_check_bombard_target", Answer), (0x005c1410, "unit_bombard_tile", World),
        (0x004c0c70, "city_bombard_defence", Answer), (0x004c1000, "city_naval_bombard_defence", Answer),
        (0x004c1320, "city_bombard_building", World), (0x004c1470, "city_naval_bombard_building", World),
        (0x004a36c0, "fighter_air_bombard_targets", Answer), (0x004e69f0, "main_screen_tile_on_screen", Answer),
        (0x004ed220, "main_screen_map_message", Output), (0x004df6b0, "main_screen_show_tile", Output),
        // The animator and the units' animations below (and unit_animate_move's, unit_animate_air_combat's,
        // player_reset_unit_animations'): their only rand is the screen's shake, which never runs, and their
        // only draws of the game's numbers the network poll's, while it applies another player's message
        // (draws.rs, SHAKE and POLL).
        (0x004ef410, "animator_collect_units", Output), (0x004eeb20, "animator_run", Output), (0x004f0010, "animator_wait", Output),
        (0x004f00f0, "animator_play_unit", Output), (0x004697b0, "mp_check_current_combat", Host),
        (0x005540d0, "message_log_add", Output),
        (0x00537700, "play_sound_effect", Output), (0x0046b9f0, "mp_queue_animation", Host),
        (0x005c8180, "unit_play_attack_animation", Output), (0x005babb0, "unit_animate_battle_move", Output),
        (0x005cd490, "unit_set_network_ready", Output), (0x004a4b30, "fighter_animate_end", Output),
        (0x004a8240, "fighter_animate_start", Output), (0x0056d040, "find_nearest_city", Answer), (0x00471180, "mp_send_battle", Host),
        (0x004748c0, "mp_send_defensive_bombard", Host), (0x005fc420, "surface_construct", Output),
        (0x005fc580, "surface_destruct", Output), (0x005cd300, "unit_leave_group", Model),
        (0x0052c720, "path_finder_find", Answer), (0x004edf20, "unit_owner_on_military_map_of", Answer), (0x005bae60, "unit_animate_move", Output),
        (0x005d7180, "map_food_yield_at", Answer), (0x005d75f0, "map_shield_yield_at", Answer),
        (0x005d7ad0, "map_commerce_yield_at", Answer), (0x004b0710, "city_tourism", Answer), (0x004b0ac0, "city_wealth_income", Answer),
        (0x004bdde0, "city_count_on_continent", Answer),
        (0x004f8ce0, "culture_building_points", Answer), (0x004c2420, "city_building_age", Answer), (0x004bb410, "city_count_citizens_of_race", Answer),
        (0x004acd70, "city_order_cost", Answer),
        (0x00569fe0, "player_improvement_cost", Answer),
        (0x0056a210, "player_unit_cost", Answer),
        (0x004af5d0, "city_confirm_production_switch", Loop),
        (0x004b0470, "city_add_or_remove_tile_yield", World),
        (0x004c2680, "city_tile_in_area", Answer),
        (0x004b10f0, "city_recompute_food_and_yields", World),
        (0x004b0540, "city_update_food_consumption", World),
        (0x0055a080, "player_remove_unit_strategies", World),
        (0x0055a0e0, "player_add_unit_strategies", World),
        (0x004dd420, "main_screen_wonder_started", Output),
        (0x0041c0b0, "city_form_refresh", Output),
        (0x004da120, "main_screen_confirm_population_unit", Loop),
        (0x005694d0, "player_spawn_unit", World),
        (0x004b0160, "city_unit_experience", Answer),
        (0x0041bab0, "city_form_after_draft", Output),
        (0x0056bec0, "unit_delete", World),
        (0x00568950, "player_check_elimination", World),
        (0x005c3900, "unit_check_rebase_target", Answer),
        (0x004708b0, "mp_send_unit", Host),
        (0x004b0090, "city_next_in_queue", World),
        (0x00535d80, "advisor_close", Output),
        (0x005daa90, "colony_remove", World),
        (0x00565a00, "player_capture_camp", World),
        (0x005db0d0, "airfield_transfer", World),
        (0x005daec0, "airfield_remove", World),
        (0x005db990, "radar_tower_remove", World),
        (0x005db4e0, "outpost_remove", World),
        (0x0057d980, "trade_net_recompute_player_connections", World),
        (0x0057e450, "trade_net_recompute_resources", World),
        (0x00580540, "trade_net_set_unit_path", Answer),
        (0x004c0690, "city_upgrade_type", Answer),
        (0x004c0f00, "city_can_teleport", Answer),
        (0x0055efa0, "player_can_do_worker_job", Loop),
        (0x0055eeb0, "player_has_resources_for_job", Answer),
        (0x00467c70, "unit_can_build_railroad_at", Answer),
        (0x005d7080, "map_colony_blocked", Answer),
        (0x005f3160, "map_city_site_blocked", Answer),
        (0x005d8400, "map_near_fresh_water", Answer),
        (0x004ed0c0, "main_screen_redraw_tile", Output),
        (0x004de210, "main_screen_extend_dirty", Output),
        (0x005ba1d0, "unit_update_sight", World),
        (0x006027c0, "window_refresh", Output),
        // Its popup's picker sets the city's next order as the person leaves it (city_wonders.cpp:541); its
        // callers read no order after it.
        (0x004b8740, "city_show_production_done", Loop),
        (0x00538fe0, "game_wonder_built", Answer),
        (0x004c9860, "building_civilopedia_kind", Answer),
        (0x004cbab0, "civilopedia_find_key", Answer),
        (0x0049e050, "advisor_mouse_move", Output),
        (0x0049dfc0, "advisor_click", Output),
        (0x0049e0f0, "advisor_draw", Output),
        // The network game's poll and the timer drive it (advisor_base.cpp:171).
        (0x0049e350, "advisor_poll", Host),
        (0x0049e430, "advisors_hover_tabs", Output),
        (0x0055a430, "player_text_color", Answer),
        (0x005cda40, "text_spread", Output),
        (0x0050e6a0, "deal_item_text", Output),
        (0x0052e230, "foreign_advisor_destruct", StartUp),
        (0x0061c620, "text_param_link", Output),
        (0x0060f760, "popup_construct", Model),
        (0x00610dd0, "popup_checked", Answer), (0x00610dc0, "popup_set_checked", Output),
        // The forms' constructors, its callers, write their own vtables and
        // fields after it and read none of its (the window's and surface's
        // fields, the frame's): engine/, game/ and ui/'s 55 calls, which go
        // on to their members' constructors and their own fields.
        (0x00601e20, "form_construct", Model),
        (0x00601f20, "form_destruct", Paired),
        (0x00425a60, "popup_destruct", Paired),
        (0x0049fc50, "get_popup_form", Model),
        (0x0055a210, "player_civ_adjective", Answer),
        (0x0055a240, "player_civ_noun", Answer),
        (0x005565b0, "main_gui_show_notice", Output),
        (0x004c2040, "citizen_list_add", Model),
        // It closes the reader's file and frees its two buffers, setting both
        // to none, as the stub does: text_reader_init (text_fields.cpp:93)
        // sets them anew after it, but not the field where the heap has no
        // block for the line.
        (0x0060e7f0, "text_reader_base_destruct", World),
        // It runs until a click or a key closes it (advisor_spaceship.cpp:968).
        (0x005a3910, "spaceship_screen_update", Loop),
        (0x0055cb20, "player_set_capital", World),
        (0x004c1f20, "date_construct_turn", Answer),
        (0x00539010, "game_set_wonder_city", World),
        (0x00538ff0, "game_set_wonder_built", World),
        (0x0058b5d0, "replay_add", World),
        (0x0055cf10, "player_recompute_maintenance", World),
        (0x004b32f0, "city_improvement_gold", Answer),
        (0x004c2350, "player_set_treasury", World),
        (0x004b5050, "city_can_take_outside_shields", Answer),
        (0x004b3340, "city_improvement_shields", Answer),
        // Its window runs until the person closes it.
        (0x005cf640, "wonder_movie_play", Loop),
        (0x0047a430, "popup_form_set_text", Output),
        (0x0055c9a0, "player_wonder_golden_age", World),
        (0x00561580, "player_can_research", Answer),
        (0x00475460, "mp_unlock_technology", Host),
        (0x0057de90, "trade_net_recompute_city_connections", World),
        (0x0055a560, "player_recompute_auto_improvements", World),
        (0x00561290, "player_recompute_gains", World),
        (0x005612f0, "player_recompute_economy", World),
        (0x005d8520, "map_sea_direction", Answer),
        (0x0055b540, "player_check_contact", World),
        (0x00560160, "player_collect_income", World),
        (0x0055cfb0, "player_improvements_maintenance", Answer),
        (0x0055d310, "player_units_maintenance", Answer),
        (0x005007b0, "player_war_weariness", Answer),
        (0x004f8e20, "culture_add_turn", World),
        (0x00500ad0, "player_update_war_weariness", World),
        (0x00560320, "player_limit_rates", World),
        (0x0057cda0, "palace_add_levels", World),
        (0x0057cd30, "palace_can_upgrade", Answer),
        (0x0057cd10, "palace_upgrade", World),
        (0x0057c8a0, "palace_view_show", Output),
        (0x00495f80, "player_in_game", Answer),
        (0x0055d550, "player_cities_gold", Answer),
        (0x0055d6f0, "player_cities_corruption", Answer),
        (0x0055d600, "player_gold_paid", Answer),
        (0x005625d0, "player_choose_research", World),
        (0x00475390, "mp_send_research", Host),
        (0x004cbe10, "civilopedia_open", Loop),
        (0x0052b170, "espionage_screen_open", Loop),
        (0x005d3030, "map_reveal", World),
        // Its window runs until the person closes it.
        (0x00523080, "era_splash_show", Loop),
        (0x00406b40, "unit_refresh_art", Output),
        (0x00501760, "player_city_for_message", Answer),
        (0x005995a0, "scenario_researcher_name", Answer),
        // Its count (0), which the stubs of the items' adds and of the open
        // read; its callers (player_research.cpp:418,
        // advisor_military_input.cpp:296,335, advisor_foreign.cpp:1114,1208,
        // screen_statics.cpp:434) read only the chosen item's id, which those
        // stubs write.
        (0x00619c10, "context_menu_construct", Model),
        (0x00619db0, "context_menu_make_window", Output),
        (0x00619d30, "context_menu_destruct", Paired),
        (0x005f7e50, "sprite_construct", Output),
        (0x006208a0, "picker_construct", Model),
        (0x006214b0, "picker_set_parent", Output),
        (0x00621c50, "picker_add", Output),
        (0x00621610, "picker_select", Output),
        (0x00620a30, "picker_destruct", Paired),
        (0x0061c690, "text_param_list", Output),
        (0x0054cb90, "scroll_bar_defaults_small", Output),
        (0x0054caf0, "scroll_bar_defaults_large", Output),
        (0x005a67f0, "tech_picture", Output),
        (0x00614d90, "popup_picture_set", Output),
        (0x0049d070, "advisors_open", Loop),
        (0x0058a900, "remark", Output),
        (0x0058c490, "replay_screen_construct", StartUp), (0x004e8760, "menu_unit_items_construct", StartUp),
        (0x00405d40, "unit_art_construct", StartUp), (0x005b2590, "flak_units_construct", StartUp),
        (0x0053e200, "history_book_destruct", StartUp), (0x004a89d0, "campaign_record_construct", StartUp),
        (0x004a9cd0, "campaign_screen_destruct", StartUp), (0x004a8c80, "campaign_record_destruct", StartUp),
        (0x004f8b20, "credits_destruct", StartUp), (0x00528db0, "espionage_screen_destruct", StartUp),
        (0x0056c590, "game_menu_destruct", StartUp),
        (0x00541fa0, "history_destruct", StartUp), (0x00541ac0, "victory_status_destruct", StartUp),
        (0x0058c630, "replay_screen_destruct", StartUp),
        (0x0049e920, "notice_popup_destruct", StartUp), (0x00522f50, "era_splash_destruct", StartUp),
        (0x0052bcf0, "unused_form_destruct", StartUp), (0x005aa780, "tile_info_destruct", StartUp),
        (0x005b08d0, "tutorial_destruct", StartUp), (0x005cfec0, "wonder_movie_destruct", StartUp),
        (0x0058b110, "replay_construct", StartUp),
        (0x0060fdf0, "popup_reset", Paired),
        (0x0060f070, "table_destruct", Paired),
        (0x00425850, "popup_choices_destruct_members", Paired),
        (0x0060bfc0, "list_part_destruct", Paired),
        // A name list's destructor through its arena part: its nodes and
        // items deleted, which sets the object arena. Its callers read neither
        // the list nor the arena after: each sets the object arena to the
        // list's own next (name_list.cpp:142,284, game_popup.h:102,
        // screen_statics.cpp:166, scenario_screen.cpp:180, main_screen.cpp:2097).
        (0x00423270, "arena_list_destruct", World),
        (0x005f7e80, "sprite_release", Paired),
        (0x00416000, "button_destruct", Paired),
        // Its buffer freed and its fields cleared; its callers end the arena
        // with it (text_fields.cpp:238,311, arena_lifecycle.cpp:62,
        // game_popup.cpp:50, screen_statics.cpp:815, picker.cpp:402,
        // list_part.cpp:146) and read none of it after.
        (0x005f78d0, "arena_destruct", World),
        (0x005c59b0, "unit_disembark", World),
        // Its callers read none of the passengers after it: unit_step and
        // unit_teleport return its result (unit_move.cpp:806,1095), the
        // command refreshes the interface (main_commands.cpp:177), and the
        // AI's transports set their own state or return (ai_fleet.cpp:544,
        // 1755,1827,2027).
        (0x005c5420, "unit_disembark_passengers", World),
        (0x005bcc90, "unit_add_to_army", World),
        (0x004736b0, "mp_send_leave_group", Host),
        (0x00473d00, "mp_send_war", Host),
        (0x0047a780, "unit_id_list_append", World),
        (0x00475c20, "mp_send_attack", Host),
        (0x00469b70, "mp_fight", Host),
        (0x004e6c30, "main_screen_redraw_explored_tile", Output),
        (0x004e69d0, "main_screen_unit_on_screen", Answer),
        (0x00501f20, "player_declare_war", World),
        (0x0055a370, "player_leader_gender", Answer),
        (0x0053aa50, "government_leader_title", Answer),
        (0x00539d60, "race_player", Answer),
        (0x0057ccd0, "palace_earn_upgrade", World),
        (0x005d6360, "map_remove_radar_tower", World),
        (0x005d6430, "map_remove_outpost", World),
        (0x004e6b50, "main_screen_draw_tile", Output),
        // A tech's message is a modal popup (main_screen_hut.cpp:89).
        (0x004dcaf0, "main_screen_hut_message", Loop),
        (0x005f3e70, "map_resource_count", Answer),
        (0x005f3e80, "map_set_resource_count", World),
        (0x00442480, "game_city_site_value", Answer),
        (0x00561620, "player_tech_chain_depth", Answer),
        (0x00470bd0, "mp_send_city", Host),
        (0x00475240, "mp_send_city_owner", Host),
        (0x004720b0, "mp_send_city_name", Host),
        (0x00471370, "mp_send_capture", Host),
        (0x00475750, "mp_send_pillage", Host),
        (0x004066e0, "map_direction", Answer),
        // A worker's animation draws from rand (0x004068e0's own call), whose seed the rules draw from too; no
        // tested function draws from rand after it (civ3-tester draws), so its stub makes none.
        (0x004068e0, "unit_set_worker_animation", World),
        (0x004069c0, "unit_clear_worker_animation", Output),
        (0x005dbec0, "tile_mining_bonus", Answer),
        (0x005dbf10, "tile_road_bonus", Answer),
        (0x0057f130, "trade_net_tile_connected", Answer),
        (0x00566d50, "player_add_airbase", World),
        (0x00567080, "player_add_radar_tower", World),
        (0x005673a0, "player_add_outpost", World),
        (0x005dad00, "airfield_construct", Model),
        (0x005db7d0, "radar_tower_construct", Model),
        (0x005db230, "outpost_construct", Model),
        (0x005dad80, "airfield_place", World),
        (0x005db850, "radar_tower_place", World),
        (0x005db2b0, "outpost_place", World),
        (0x004ed120, "main_screen_watches_unit_at", Answer),
        (0x004b3220, "city_has_improvements", Answer),
        (0x004c11e0, "city_air_defence", Answer),
        (0x0052c7a0, "path_finder_in_range", Answer),
        // The two draw from rand, whose seed the rules draw from too: their animation's constructor
        // (animation_construct, 0x00402270). No tested function draws from rand after them (civ3-tester
        // draws), so their stubs make none of those draws.
        (0x005cb2a0, "unit_animate_interception", World),
        (0x005ca860, "unit_animate_strike", World),
        // The drops show the target's tiles to the owner and update the strike's sight; land_airdrop reads
        // only the screen player's sight, where the owner is another. Their animator's only rand is the
        // screen's shake, which never runs (draws.rs, SHAKE).
        (0x005c8280, "unit_animate_air_drop", World),
        (0x005c8930, "unit_animate_paradrop", World),
        (0x00576cd0, "vector_out_of_range", Exit),
        (0x00473f80, "mp_send_unit_action", Host),
        (0x00476110, "mp_send_rebase", Host),
        (0x00474c30, "mp_send_interception", Host),
        (0x00470700, "mp_send_unit_moved", Host),
        (0x00469590, "mp_unit_busy", Host),
        (0x004f02c0, "animator_drop_unit", Output),
        (0x004ef740, "animator_forget_unit", Output),
        (0x00406200, "unit_animation_release", Output),
        (0x0046be30, "mp_holds_unit", Host),
        (0x0046be70, "mp_forget_unit", Host),
        (0x0055a020, "player_unit_type_lost", World),
        (0x0055c830, "player_set_science_age", World),
        (0x0055c8c0, "player_start_golden_age", World),
        (0x00425a30, "popup_choices_destruct", Paired),
        (0x004731e0, "mp_start_revolution", Host),
        (0x0044a950, "unit_has_military_ability", Answer),
        (0x0056d480, "map_military_owner_at", Answer),
        (0x005daeb0, "airbase_reset_airlift", World),
        (0x004b3c30, "city_plague_turn", World),
        (0x004b4090, "city_plague_end", World),
        (0x004216a0, "city_form_show", Loop),
        (0x005f3320, "map_resource_site_ok", Answer),
        (0x005da5e0, "tile_start_effect", World),
        (0x005da7a0, "tile_stop_effect", World),
        (0x005e8d00, "terrain_name", Model),
        (0x0058bf70, "lava_resize", Uncopyable),
        (0x004f72e0, "lava_out_of_range", Exit),
        (0x005f2df0, "map_camp_site_ok", Answer),
        (0x00602230, "form_clear", Output),
        (0x00605010, "window_open", Output),
        (0x005564b0, "main_gui_close", Output),
        (0x004f0550, "animator_end_messages", Output),
        // The animator's frame (animator.cpp): its views, the map renderer's drawing and the screen's
        // surfaces, which the move's and the battle's slides call between their steps and whose worlds hold
        // none of; the other callers are the animator's run, wait and play, whose stubs stand for it.
        (0x004eec40, "animator_update", Output),
        (0x0055a340, "player_civ_formal_name", Answer),
        (0x00610b30, "popup_add_text", Output),
        (0x0061faa0, "text_field_init", Output),
        (0x00578780, "map_view_update", Output),
        (0x0056b5e0, "player_ai_greet", World),
        (0x0056b680, "player_ai_propose", World),
        (0x00505f40, "diplomacy_form_do_diplomacy", Loop),
        (0x004f1b60, "game_check_victory", World),
        (0x004f6810, "game_united_nations_vote", World),
        (0x004dfb90, "main_screen_end_human_turn", World),
        (0x004e26a0, "main_screen_new_game", Output),
        (0x005508c0, "game_prepare_start", World),
        // It drops the platform's pending keys and mouse (message_pump.cpp:47).
        (0x00626a20, "game_prepare_screens", Host),
        (0x0054f5d0, "game_start", Loop),
        (0x004eb8a0, "main_screen_start_turns", Output),
        (0x005780e0, "map_view_lay_out", Output),
        // It sets the history book's year from the turn's date, of the time scale that game_loop's world does
        // not have, and the book's bit that a game started; game_loop reads neither after.
        (0x0053e860, "history_book_start", World),
        (0x005574d0, "main_gui_start", Output),
        (0x005d1ea0, "map_place_scenario_things", World),
        // It changes the debug bits, the screen player's score and its civilization's names; game_loop reads
        // none of them after.
        (0x004e3210, "main_screen_debug_start", World),
        (0x00609ba0, "window_shown", Answer),
        (0x00601f80, "form_reset", Output),
        (0x004de6e0, "input_pause", Host),
        (0x004de6c0, "input_resume", Host),
        (0x0054d840, "game_start_single", Loop),
        (0x006205d0, "timer_set", Host),
        (0x004695f0, "mp_run_game", Host),
        (0x0047b520, "mp_host_end", Host),
        (0x00626860, "pump_messages_idle", Host),
        (0x006051c0, "window_close", Output),
        (0x00424c50, "city_form_order_text", Answer),
        (0x00535ea0, "sound_stop", Host),
        (0x0059fd80, "game_reset", World),
        (0x00535f00, "game_cleanup", Output),
        (0x00593c30, "autosave", Host),
        (0x00592c50, "save_game_dialog", Loop),
        (0x004f5550, "game_people_turns", Loop),
        (0x004f5ef0, "perform_interturn", Loop),
        (0x004f4f70, "player_reset_unit_animations", Output),
        (0x004f4ea0, "player_fortify_unit_animations", Output),
        (0x00446840, "player_begin_turn", World),
        (0x00445ea0, "player_review_units", World),
        (0x00472190, "mp_unit_set_state", Host),
        (0x00471a20, "mp_unit_wake", Host),
        (0x004addc0, "city_reaches_capital", Answer),
        (0x00440e10, "player_ai_would_meet_with", Answer),
        (0x0056b450, "player_queue_ai_contact", World),
        (0x0056b4a0, "player_queue_ai_deal", World),
        // It only reads: the leader's skip_first_turn against the turn.
        (0x004dfb10, "main_screen_player_sits_out", Answer),
        // unit_skip_turn on the player's units; its caller then runs their orders, a stub.
        (0x004dfab0, "main_screen_skip_units", World),
        (0x00449b20, "player_run_unit_orders", World),
        (0x006268c0, "pump_messages", Host),
        (0x00441f10, "game_ai_diplomacy", World),
        // The history book draws from rand (0x0053e900's own call), whose seed the rules draw from too; no
        // tested function draws from rand after it (civ3-tester draws), so its stub makes none.
        (0x0053e900, "history_book_show", World),
        (0x00441f80, "game_power_ranking", World),
        (0x0055a510, "player_has_wonder", Answer),
        (0x00538480, "game_update_score_averages", World),
        (0x00542230, "history_record_turn", World),
        (0x00406120, "unit_art_refresh", Output),
        (0x005b04f0, "deferred_deletions_flush", World),
        (0x005604b0, "player_do_production_phase", World),
        (0x004f5250, "world_plague", World),
        (0x004f4380, "world_climate", World),
        (0x004f4cb0, "world_resource_upkeep", World),
        (0x004f5040, "world_mark_culture_leaders", World),
        (0x004f73e0, "history_years_since", Answer),
        (0x00561220, "player_begin_unit_turns", World),
        (0x005c7700, "unit_start_turn", World),
        (0x004b1dc0, "city_requires_improvement_to_grow", Answer),
        (0x004b1f90, "city_count_improvements_with_flag", Answer),
        (0x00578e90, "map_view_refresh", Output),
        (0x0057e320, "trade_net_add_city", World),
        (0x00535d20, "play_city_sound", Output),
        (0x00437e30, "city_get_order", Model),
        (0x004baaf0, "city_reset_specialists", World),
        // The city screen, for the person (city_form_show).
        (0x004acd20, "city_zoom_to", Loop),
        // Its one caller, do_capture_city (city_capture.cpp:535-542), writes
        // every field of the copy it reads over it (dataio_assign the base's
        // after the vtable, then the CTPG's own), and dataio_destruct its
        // vtable.
        (0x004ac310, "city_ctpg_construct", Model),
        (0x004484c0, "player_recompute_landmasses", World),
        (0x0046f7e0, "mp_forget_city", Host),
        (0x00500830, "player_cancel_deals", World),
        (0x00503a10, "player_cancel_pact", World),
        (0x0055e9b0, "player_trade_route_to", Answer),
        (0x00475670, "mp_send_diplomacy", Host),
        (0x004f0e60, "game_end", Loop),
        (0x00499940, "mp_close", Host),
        // Its popups, and the killer's palace's upgrade; check_elimination reads no palace after.
        (0x004dce90, "main_screen_civ_destroyed", World),
        (0x0046f880, "mp_drop_player", Host),
        (0x00448790, "player_cities_rush_unit", World),
        (0x00473b50, "mp_send_relation", Host), (0x00475d00, "mp_send_end_deal_item", Host),
        (0x0055e940, "player_exchanges_resource_with", Answer), (0x00443a40, "game_ai_trade_margin", Answer),
        (0x005e2420, "game_setup_has_alliances", Answer),
        (0x00590030, "serialize_game_data", Host), (0x0059a270, "scenario_record_size", Answer), (0x00538ef0, "game_record_size", Answer),
        (0x00559e30, "player_record_size", Answer), (0x005d9740, "map_world_record_size", Answer),
        (0x00542670, "history_record_size", Answer), (0x0058b580, "replay_record_size", Answer), (0x00591e20, "save_size", Answer),
        (0x005fa8d0, "sound_is_playing", Host), (0x005fa500, "sound_fade_out", Host), (0x00535fb0, "map_music_stop", Host),
        (0x00536080, "initialize_map_music", Host), (0x004dba70, "main_screen_select_unit", Output),
        (0x004df9e0, "main_screen_center_on", Output), (0x004df700, "main_screen_scroll_to", Output),
        // The units' animations' set-up draws from rand (unit_set_worker_animation's), whose seed the rules
        // draw from too; no tested function draws from rand after it (civ3-tester draws).
        (0x00558700, "message_log_progress", Output), (0x0058ff50, "units_set_animations", World),
        (0x00626920, "flush_paint_messages", Host), (0x00592380, "save_file_dialog", Loop), (0x00591bb0, "save_game", Host),
        (0x004a0180, "file_window_create", Output), (0x00629210, "file_browser_save", Loop), (0x00629440, "file_browser_load", Loop),
        (0x005920e0, "load_game", Host), (0x0048fa60, "mp_send_game_setup", Host),
        (0x005df2b0, "date_format", Output), (0x005df5d0, "date_format_current", Output),
        (0x00594ff0, "scenario_read_buildings", World), (0x005951c0, "scenario_read_continents", World),
        (0x005952c0, "scenario_read_difficulties", World), (0x005958f0, "scenario_read_espionage", World),
        (0x00595ae0, "scenario_read_governments", World), (0x00595b80, "scenario_read_leaders", World),
        (0x00595c40, "unit_types_read", World), (0x005961f0, "scenario_read_civilizations", World),
        (0x005963a0, "scenario_read_rules", World), (0x00596490, "terrains_read", World),
        (0x00596990, "scenario_read_worker_jobs", World),
        (0x00596ce0, "scenario_read_tiles", World), (0x00596de0, "scenario_read_units", World),
        (0x00596ef0, "scenario_read_world_characteristics", World), (0x00596f80, "scenario_read_world_map", World),
        (0x00596fd0, "scenario_read_world_sizes", World), (0x0052d2c0, "flavors_read", World),
        (0x00599cf0, "scenario_swap_players", World), (0x005eb1e0, "world_characteristics_read", World),
        (0x005f3a30, "world_map_reset", World), (0x005f41b0, "world_map_read", World), (0x005f3cc0, "map_allocate_tiles", World),
        (0x005ea1f0, "tile_read_biq", World), (0x005e0e90, "continent_construct", Model), 
        (0x005e0fe0, "continent_read", World), (0x005d8cb0, "map_clear_continents", Model), (0x005d8cd0, "map_add_continent", World),
        (0x005d8dc0, "map_finish_continents", World),
        (0x00597790, "scenario_write_cities", Host), (0x00597800, "scenario_write_colonies", Host),
        (0x00597870, "scenario_write_continents", Host), (0x00597910, "scenario_write_game_setup", Host),
        (0x00597960, "scenario_write_leaders", Host), (0x005979d0, "scenario_write_civilizations", Host),
        (0x00597a50, "scenario_write_start_locations", Host), (0x00597ac0, "scenario_write_techs", Host),
        (0x00597b30, "scenario_write_terrains", Host), (0x00597bb0, "scenario_write_worker_jobs", Host),
        (0x00597c20, "scenario_write_tiles", Host), (0x00597ca0, "scenario_write_units", Host),
        (0x00597d10, "scenario_write_world_characteristics", Host), (0x00597d60, "scenario_write_world_map", Host),
        (0x00597db0, "scenario_write_world_sizes", Host), (0x0059a5e0, "scenario_save_to_stream", Host),
        (0x0059a440, "scenario_load_from_stream", Host), (0x0059b030, "scenario_load", Host),
        (0x00598580, "scenario_resolve", Host), (0x004c59e0, "map_resource_sprite", Output), (0x005fc710, "surface_init", Output),
        (0x005fc5f0, "surface_release", Output),
        (0x005fc820, "pcx_read", Host), (0x005f8080, "sprite_copy_surface", Output), (0x005f7f90, "sprite_from_surface", Output),
        (0x006021e0, "window_set_rect", Output), (0x00609d90, "window_set_host", Output), (0x00607260, "window_show", Output),
        (0x0060b050, "button_create", Output), (0x0060b370, "button_set_tooltip", Output), (0x0055a270, "player_leader_name", Answer),
        (0x00615e80, "list_box_clear", Output), (0x00618a10, "list_box_add", Output), (0x00615f20, "list_box_select", Output),
        (0x0060c4b0, "list_part_set_bounds", Output), (0x0060ca60, "list_part_set_fonts", Output), (0x0060ca90, "list_set_normal_text_style", Output),
        (0x004256f0, "city_form_building_icon", Output), (0x0054cad0, "font_get", Output), (0x0059b480, "scenario_reload", Host), (0x0059ed20, "scenario_screen_describe", Output),
        (0x0060e6b0, "text_open", Host), (0x0060e6d0, "text_read_line", Host), (0x0060e6a0, "text_close", Host),
        (0x00628af0, "language_set", StartUp), (0x005506a0, "labels_load", Host), (0x00610aa0, "popup_set_cancel_text", StartUp),
        (0x00610a10, "popup_set_ok_text", StartUp), (0x0054b9a0, "startup_load_art", StartUp), (0x0054d3e0, "fonts_init", StartUp),
        (0x00613760, "script_set_path", World), (0x0060cb20, "control_set_default_fonts", Output),
        (0x00613ae0, "popup_set_heading_fonts", Output), (0x006139e0, "popup_set_default_fonts", Output),
        (0x0060b2b0, "button_set_default_fonts", Output), (0x0062bbb0, "font_table_create", StartUp),
        (0x0062bd60, "font_table_get", Output), (0x0062c7b0, "font_set_default", StartUp), (0x006031b0, "window_frame_set_defaults", Output),
        (0x0054cc30, "ui_styles_init", Output),
    ]);
}

fn late_1(t: &mut Tables) {
    // The AI's value of a deal's (#205), by the AI's own code.
    t.stubs_list(&[
        (0x00438470, "player_ai_adjust_value", Answer),
        (0x00449590, "player_ai_map_value", Answer), (0x00448bf0, "player_ai_tech_value", Answer),
        (0x0055ec40, "player_can_import_from", Answer), (0x0055e700, "player_uses_received_resource", Answer),
    ]);
    t.stubs_list(&[
        (0x00472c90, "mp_send_espionage", Host), (0x004f8c50, "culture_opinion", Answer),
        (0x0044a630, "player_ai_propaganda_target", Answer), (0x0044a800, "player_ai_sabotage_target", Answer),
        (0x0055b3a0, "player_reveal_map", World),
        (0x004bcff0, "city_recompute_happiness", World), (0x0044a5b0, "player_best_tech_from", Answer),
    ]);
    t.stubs_list(&[
        (0x005b2f10, "unit_set_escortee", World), (0x0044ce50, "unit_find_transport", Answer),
        (0x005b34c0, "unit_found_city", World),
        (0x005b39d0, "unit_join_city", World), (0x005c5110, "unit_load", World),
        (0x005676c0, "player_optimal_city_count", Answer), (0x0044d450, "unit_site_unclaimed", Answer),
        (0x005d7180, "map_food_yield_at", Answer), (0x005d75f0, "map_shield_yield_at", Answer),
        (0x005d7ad0, "map_commerce_yield_at", Answer),
        // A draft changes the city's draft count, unhappiness and size and makes a unit, which no caller reads
        // back: the menus' and the screen's button return after it (city_citizens.cpp:254,
        // city_form_production.cpp:196, main_screen.cpp:1066), and city_ai_manage's loop (ai_city_turn.cpp:178)
        // counts the city's defenders through count_units_at, an answer of the queue that the unit made changes
        // nothing of.
        (0x004b4dd0, "city_can_draft", Answer), (0x004b4f70, "city_draft", World), (0x004b6010, "city_hurry", World),
        (0x00566140, "player_research_turns", Answer), (0x00466a60, "unit_take_order", World),
        (0x0044d610, "unit_ai_seek_city", World), (0x0044dd00, "unit_ai_seek_victory_location", World),
        (0x0044fae0, "unit_ai_barbarian", World), (0x004507b0, "unit_ai_offence", World), (0x00452510, "unit_ai_defence", World),
        (0x00455140, "unit_ai_move_artillery", World), (0x00455690, "unit_ai_explore", World), (0x004557d0, "unit_ai_army", World),
        (0x004566e0, "unit_ai_cruise_missile", World), (0x00456840, "unit_ai_air_bombard", World),
        (0x004579e0, "unit_ai_air_defence", World), (0x00458120, "unit_ai_naval_power", World),
        (0x00459ce0, "unit_ai_air_transport", World), (0x0045a170, "unit_ai_naval_transport", World),
        (0x0045bf90, "unit_ai_carrier", World), (0x0045fed0, "unit_ai_move_leader", World), (0x004602c0, "unit_ai_nuke", World),
        (0x00460540, "unit_ai_icbm", World), (0x00460620, "unit_ai_naval_missile", World), (0x00460ee0, "unit_ai_king", World),
        (0x005c2e80, "unit_sacrifice", World),
    ]);
}

fn late_2(t: &mut Tables) {
    t.stubs_list(&[
        (0x005c9f10, "unit_animate_air_combat", Output),
    ]);
    // The strike order's effects and animations are compared as calls; each
    // rewritten callee is checked as a root, with its real queries and RNG.
    for (addr, name, why, n, this, bytes) in STRIKE_STUBS {
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this_if(*this).game().bytes(bytes));
        t.stub(*addr, name, *why);
    }
    // A scenario's map (map_scenario.rs, #225): what its functions call that
    // needs the rest of the process (the progress dialog, the resources'
    // counts, the tiles' survey, the redraws, the game's array per landmass,
    // the trade network's set-up, a colony, a victory location and the
    // generator's start locations), and their own steps, whose tests the
    // callers' tests leave to them.

    for (addr, name, why, n, this) in SCENARIO_STUBS {
        t.stub(*addr, name, *why);
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this_if(*this).game());
    }
    for (addr, name, why, n, this) in MP_POPUP_STUBS {
        t.stub(*addr, name, *why);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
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

    for (addr, name, why, n) in VICTORY_STUBS {
        t.stub(*addr, name, *why);
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this().game());
    }
    // A name list emptied (civ3/ui/name_list.cpp's name_list_clear), which its
    // callers fill again (file_browser_list, city_form_improvement_popup) or
    // destroy: what the list's code reads of it next, as the clear leaves it.
    // Its first, count and index 0, and where it had nodes the cursor at the
    // first, where the walk round their circle ends (add, list_template.h, links
    // the last to the first), and object_arena 0, as the nodes' deletes leave it
    // (delete_arena_object). A first goes with a count of 1 or more: only add
    // sets a first, and grows the count with it. The items' names freed and the
    // nodes deleted are memory that nothing reads again.
    t.stub(0x004015d0, "name_list_clear", Model);
    t.game("name_list_clear", g(0, l(&["mov eax, dword ptr [ecx+8]", "test eax, eax", "jz 1f",
        "mov dword ptr [ecx+0xc], eax", "mov dword ptr [{object_arena}], 0", "1:", "mov dword ptr [ecx+8], 0",
        "mov dword ptr [ecx+0x10], 0", "mov dword ptr [ecx+0x14], 0", "ret"])).this().game());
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
    for (addr, name, why, n, this, bytes) in NEW_GAME_STUBS {
        t.stub(*addr, name, *why);
        // A cdecl function's caller pops its arguments.
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game().bytes(bytes));
    }
    // The start's custom leader (its stack arguments 3 to 48) is the screen player's only outside a
    // hotseat game (its last argument): a hotseat game's start never reads it (civ3/game/game_start.cpp,
    // start_players), and the network game's setup passes its frame's unset bytes there (0x0048e3f3).
    {
        let leader: Vec<i64> = (3..49).collect();
        t.game_mut("game_start_players").unread_if = Some((49, leader));
    }
    // The screen of the players' choices fills the screen player's civilization
    // and the others' as a person chose them (map_scenario's setup-mode, at
    // marks::map_scenario::SETUP_CHOICES; its result too), where the state gives them.
    // Its placement of the players then draws rand once where that civilization is
    // the random one (the count) and the scenario has more than one human leader
    // (player_setup_place_players, player_setup.cpp:218-230; a leader's human
    // flag at +8 of its 0x6c bytes).
    let mut placed = l(&["push eax", "push ecx", "push edx", &format!("mov eax, dword ptr [{:#x}]",
        map_scenario::SETUP_CHOICES), "mov eax, dword ptr [eax+4]", "cmp eax, dword ptr [{scenario_civilization_count}]",
        "jne 9f", "mov ecx, dword ptr [{scenario_leader_count}]", "test ecx, ecx", "jle 9f",
        "cmp dword ptr [{scenario_human_leader}], -1", "jle 9f", "mov edx, dword ptr [{scenario_leaders}]",
        "xor eax, eax", "8:", "cmp dword ptr [edx+8], 0", "je 7f", "inc eax", "7:", "add edx, 0x6c", "dec ecx",
        "jnz 8b", "cmp eax, 1", "jle 9f"]);
    placed.extend(crate::draws::rand_draws(1));
    placed.extend(l(&["9:", "pop edx", "pop ecx", "pop eax"]));
    t.game("player_setup_screen_run", g(4, cat(&[&l(&[&format!("mov eax, dword ptr [{:#x}]",
        map_scenario::SETUP_CHOICES), "test eax, eax", "jz 6f", "push esi", "push edi", "push ecx", "mov esi, eax",
        "mov edi, dword ptr [esp+0x10]", "mov eax, dword ptr [esi+4]", "mov dword ptr [edi], eax",
        "mov edi, dword ptr [esp+0x14]", "lea esi, [esi+8]", "mov ecx, 32", "cld", "rep movsd", "pop ecx", "pop edi",
        "pop esi"]), &placed, &l(&[&format!("mov eax, dword ptr [{:#x}]", map_scenario::SETUP_CHOICES),
        "mov eax, dword ptr [eax]", "ret 16", "6:"]), &RESULT, &l(&["ret 16"])])).this().game().bytes(&[3]));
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

    for (addr, name, why, n, this) in END_STUBS {
        t.stub(*addr, name, *why);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // The governor's dialog's and the GameSpy connect's popup's (civ3/ui/governor.cpp,
    // gamespy_connecting.cpp, #317): the network game's message of the settings to the host,
    // and the dropped GameSpy SDK's peer (civ3/libs/gamespy.cpp), whose connect the popup's run
    // starts, whose think reports the failed connect to the popup's callback and which is never
    // connected.
    t.stub(0x004737c0, "mp_send_governor", Host);
    t.game("mp_send_governor", g(4, rl(&["ret 16"])).this().game());
    t.stub(0x00622970, "gamespy_peer_think", Host);
    t.game("gamespy_peer_think", g(1, rl(&["ret"])).game());
    t.stub(0x00622450, "gamespy_peer_connect", Host);
    // Its nick error callback (the fourth argument) it never calls (civ3/libs/gamespy.cpp's
    // peerConnect), so the hand-written popup's run passes none where the original passes
    // 0x0053a580 (#283).
    t.game("gamespy_peer_connect", g(7, l(&["xor eax, eax", "ret"])).game().unread(&[3]).returns(answers::one_of(&[0],
        "GameSpy is dropped: its connect, which the game starts without blocking, reports its failure on the next \
         think (civ3/libs/gamespy.cpp's peerConnect)")));
    // The dropped SDK's peer's making, title and end (civ3/libs/gamespy.cpp), which the lobby's
    // connect calls: a peer of the handle 1, a title set, and an end.
    t.stub(0x00622390, "gamespy_peer_initialize", Host);
    t.game("gamespy_peer_initialize", g(1, l(&["mov eax, 1", "ret"])).game().returns(answers::one_of(&[1],
        "GameSpy is dropped: its peer is the handle 1 (civ3/libs/gamespy.cpp's peerInitialize)")));
    t.stub(0x00622630, "gamespy_peer_set_title", Host);
    t.game("gamespy_peer_set_title", g(8, l(&["mov eax, 1", "ret"])).game().returns(answers::one_of(&[1],
        "GameSpy is dropped: its title is set (civ3/libs/gamespy.cpp's peerSetTitle)")));
    t.stub(0x00622840, "gamespy_peer_shutdown", Host);
    t.game("gamespy_peer_shutdown", g(1, l(&["xor eax, eax", "ret"])).game());
    // The GameSpy SDK's functions that the lobby's originals call only where the peer is connected
    // or the connect's popup succeeded (civ3/ui/mp_lobby.cpp, tools/tester/data/areas.toml's
    // [libraries.gamespy_lobby]), which the stubs above never allow: stubbed so that the originals
    // can be copied without the SDK's sockets; a call would be logged as the hand-written code's
    // missing one.
    for (addr, name, n) in [(0x00622a70, "gamespy_peer_join_title_room", 4), (0x00625fc0, "gamespy_check_password", 6),
                            (0x00622d80, "gamespy_peer_create_room", 7), (0x00622d50, "gamespy_peer_join_room", 6),
                            (0x00622f40, "gamespy_peer_list_rooms", 4), (0x00622fb0, "gamespy_peer_stop_listing", 1),
                            (0x00623030, "gamespy_peer_send_message", 4), (0x006229e0, "gamespy_peer_change_nick", 5),
                            (0x006225e0, "gamespy_peer_retry_nick", 2), (0x00626760, "gamespy_value_for_key", 3)] {
        t.stub(addr, name, Host);
        t.game(name, g(n, l(&["xor eax, eax", "ret"])).game().returns(answers::one_of(&[0],
            "never called: only behind GameSpy's connected peer, which the dropped SDK never has")));
    }
    t.stub(0x00622620, "gamespy_peer_is_connected", Host);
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
        t.stub(0x004c8da0, "scenario_start_up", StartUp);
        t.game("scenario_start_up", g(0, cat(&[&l(&[
            &format!("cmp dword ptr [{PALETTE_MARK_AT:#x}], {PALETTE_MARK:#x}"), "jne 1f", "push eax",
            &format!("mov eax, dword ptr [{PALETTE:#x}]"), &format!("mov dword ptr [ecx+{PALETTE_FIELD:#x}], eax"),
            "pop eax", "1:",
        ]), &rl(&["ret"])])).this().game());
    }
    // The pooled field of the global text reader's line (0x0060e700), whose
    // reads are stubs too: the line itself, where a state has one.
    t.stub(0x0060e700, "text_read_field_pooled", Host);
    t.game("text_read_field_pooled", g(0, l(&[&format!("mov eax, dword ptr [{TEXT_LINE_AT:#x}]"), "ret"])).game());
    for (addr, name, why, n, this) in UI_STUBS.iter().chain(MP_HANDLER_STUBS) {
        t.stub(*addr, name, *why);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // A group's move takes its Ctrl as a byte, which the network game's keys push as the dword of their
    // frame that holds the byte, with what the dead stack held above it (mp_key_down, 0x0046b572); the
    // move reads the byte alone (main_screen_group_move's 0x004ed2d0, civ3/ui/main_screen.h's uint8_t).
    t.game_mut("main_screen_group_move").bytes = vec![1];
    // The layer's start for the game's GUID (0x0047b560), stdcall: it reads no ecx, which its
    // native callers leave (civ3/ui/front_end.cpp).
    t.stub(0x0047b560, "mp_host_begin", Host);
    t.game("mp_host_begin", g(2, rl(&["ret 8"])).game());
    // The session's send of a message records the message (messages.rs).
    t.game("mp_message_send", crate::messages::send_stub());
    // The network game's setup (#238, civ3/net/): what the staging screen's poll, the setup's
    // handler and the senders call of each other, each of which has tests of its own; the network
    // layer's part that they call, the platform's; and the game's start's map, whose tests are its
    // own. Each takes its answer from the queue where its callers read one (answers.rs).
    for (addr, name, why, n, this) in [
        (0x00493730, "mp_receive_rules_file", Host, 3, true),
        (0x004938d0, "mp_receive_scenario_file", Host, 3, true),
        (0x00493a30, "mp_receive_save_file", Host, 2, true),
        (0x00493300, "mp_send_save_file", Host, 2, true),
        (0x004935b0, "mp_send_scenario_file", Host, 1, true),
        (0x0048fb30, "mp_send_player", Host, 2, true),
        (0x0048f7d0, "mp_send_records", Host, 1, true),
        (0x00491be0, "mp_session_player_left", Host, 2, true),
        (0x00491590, "mp_session_remove_player", World, 1, true),
        (0x0048aaf0, "mp_session_make_speed_picker", Output, 0, true),
        (0x00493e10, "mp_records_take_leaders", World, 0, false),
        (0x00493ea0, "mp_session_take_leader_civs", World, 0, true),
        (0x00493f40, "mp_setup_take_game_rules", World, 0, false),
        (0x00494000, "mp_setup_take_rules_flags", World, 0, true),
        (0x00494050, "mp_setup_take_difficulty", World, 0, false),
        (0x00494070, "mp_records_take_save_players", World, 0, true),
        (0x0059aa50, "scenario_file_is_tournament", Answer, 0, false),
        (0x00592b10, "save_present_with_guid", Answer, 2, false),
        (0x00490400, "mp_session_handle", World, 1, true),
        (0x005d16f0, "map_generate_world", World, 2, true),
        (0x005d1840, "map_set_up_scenario", World, 2, true),
        (0x00494220, "mp_sort_player_records", World, 0, false),
        (0x00495b00, "mp_departures_handle", Host, 0, false),
        (0x0047b480, "mp_message_return", Host, 1, false),
        (0x0049b290, "mp_layer_send", Host, 1, false),
        (0x0048f960, "mp_session_describe", Host, 0, false),
        (0x00484010, "net_queue_clear", World, 0, true),
        (0x0049af20, "mp_connect", Host, 4, false),
        (0x0047ac50, "mp_joining_setup", Output, 0, true),
    ] {
        t.stub(addr, name, why);
        let pops = if this { 4 * n } else { 0 };
        t.game(name, g(n, rl(&[&ret_n(pops)])).this_if(this).game());
    }
    // The rules' send is stdcall.
    t.stub(0x00493480, "mp_send_rules_file", Host);
    t.game("mp_send_rules_file", g(1, rl(&["ret 4"])).game());
    // The network layer's remark (0x00499900), which keeps its return address in a global and
    // pops it, so that the tester cannot copy it: what it does where the remarks print nothing,
    // as in every state of the layer's tests (civ3/overrides.toml's evidence of remarks_on and
    // remark_groups_enabled): 0 where they are off (0x00499909), or where the level is above 0
    // and no group is on (0x0049991e); a state where it would print traps. Not logged: the
    // hand-written layer asks the remarks' printer only where this would reach it
    // (civ3/net/layer_state.cpp, remark).
    t.stub(0x00499900, "mp_layer_remark", Model);
    {
        let on = civ3_gen::harness::game_place(0x0072d6c0);
        let groups = civ3_gen::harness::game_place(0x00c88580);
        t.game("mp_layer_remark", g(2, l(&[
            &format!("mov eax, dword ptr [{on:#x}]"), "test eax, eax", "jz 1f",
            "cmp dword ptr [esp+4], 0", "je 2f",
            &format!("mov eax, dword ptr [{groups:#x}]"), &format!("or eax, dword ptr [{:#x}]", groups + 4), "jz 1f",
            "2:", "ud2", "1:", "ret",
        ])).unrecorded().game().returns(crate::answers::span(0, 0, "whether it printed: never, in the layer's states (0x00499909, 0x0049991e)")));
    }
    // The next message that came (0x0047b470, a peek for 1 or a take for 0): messages.rs's, of
    // the network layer's queue as a staging screen's world or the game poll's world sets it.
    t.stub(0x0047b470, "mp_message_next", Host);
    t.game("mp_message_next", crate::messages::receive_stub());
    // The poll's host part and its messages (civ3/net/poll.cpp), which change the session's state that
    // mp_poll's world does not hold: their own tests take them.
    t.stub(0x00467d50, "mp_host_poll", World);
    t.game("mp_host_poll", g(0, l(&["ret"])).this().game());
    // The game poll's messages (0x00468b70): as the game's start waits for the other machines
    // (civ3/ui/mp_setup_start.cpp), each round brings a go, as its handler takes it: a client's to
    // the host, which counts it in the players' state (0x00468d57's call of 0x00467f00, its first
    // dword's increment at 0x00467f13), and the host's to a client, which starts its game (the
    // network object's running, 0x00468d67). The stub does both at once: the count as all eight
    // machines' gos leave it, at least the wait's (the hosts less one, at most seven), so both waits
    // end on the first round. It stores the count rather than adding to it, since mp_poll's world,
    // which calls it too, holds no players' state.
    t.stub(0x00468b70, "mp_game_poll", World);
    t.game("mp_game_poll", g(0, l(&[&format!("mov dword ptr [{:#x}], 8", civ3_gen::harness::game_place(0x0074af34)),
        "mov byte ptr [ecx+0x38], 1", "ret"])).this().game());
    // What the game poll hands the messages and the step to (civ3/net/poll.cpp): their own tests take them.
    for (addr, name, why, n) in NET_POLL_STUBS {
        t.stub(*addr, name, *why);
        t.game(name, g(*n, rl(&[&ret_n(4 * n)])).this().game());
    }
    {
        use crate::marks::unit_art::{FLC_OPEN_HEADER, FLC_OPEN_MAGIC, FLC_OPEN_MARK};
        // Only an open that succeeds: a failed one's caller closes the FLC, which would free its data.
        // The answer fitted here as before the return (answers::fit, which keeps a fitted one), its
        // labels renamed from fit's own.
        let fitted: Vec<String> = answers::fit(answers::returns().get(&"flc_open").expect("flc_open's answer"))
            .into_iter()
            .map(|line| line.replace("94", "84").replace("95", "85").replace("93", "83"))
            .collect();
        // In the art's world three of four opens succeed (the install's FLCs all open), so that its
        // states reach the kinds that reuse one.
        t.game_mut("flc_open").body = cat(&[&RESULT, &l(&[
            &format!("cmp dword ptr [{FLC_OPEN_MARK:#x}], {FLC_OPEN_MAGIC:#x}"), "jne 2f", "test al, 3", "jz 2f",
            "xor eax, eax", "2:"]), &fitted, &l(&[
            "test eax, eax", "jnz 1f",
            &format!("cmp dword ptr [{FLC_OPEN_MARK:#x}], {FLC_OPEN_MAGIC:#x}"), "jne 1f", "push edx",
            &format!("mov edx, dword ptr [{FLC_OPEN_HEADER:#x}]"), "mov dword ptr [ecx+0x44], edx",
            "mov dword ptr [ecx+0x58], edx", "push eax",
            // The player's sprite as the open's attach leaves it (flc_player_attach): its sizes and origin,
            // which the world gives after the header.
            "mov eax, dword ptr [edx+0x80]", "mov dword ptr [ecx+0x18], eax",
            "mov eax, dword ptr [edx+0x84]", "mov dword ptr [ecx+0x1c], eax",
            "mov eax, dword ptr [edx+0x88]", "mov dword ptr [ecx+0x20], eax",
            "mov eax, dword ptr [edx+0x8c]", "mov dword ptr [ecx+0x24], eax",
            "mov eax, dword ptr [edx+0x90]", "mov dword ptr [ecx+0x28], eax",
            "mov eax, dword ptr [edx+0x94]", "mov dword ptr [ecx+0x2c], eax",
            "pop eax", "pop edx", "1:", "ret 16",
        ])]);
    }
    // The list part's first text colour, which radio_list_construct reads
    // after it (radio_list.cpp:86-87), from the list parts' defaults as the
    // constructor's set_defaults takes it (list_part.cpp:77).
    t.game_mut("list_part_construct").body = rl(&["push edx", "mov edx, dword ptr [{list_part_image_defaults}+0x14]",
        "mov dword ptr [ecx+0x80], edx", "pop edx", "ret"]);
    // The unit rows' range error, which throws an out_of_range that the game
    // never catches: the stub ends the state.
    t.stub(0x005771d0, "unit_rows_out_of_range", Exit);
    t.game("unit_rows_out_of_range", g(0, ends_state()).this().game());
    // A leader's head's draw advances its frames, which draws from rand at most once, where the time since
    // its last step is past its pause and the head is at its target (civ3/ui/leader_art.cpp,
    // leader_art_advance): which the art's state decides, and here bit 3 of the result, the time it
    // answers. diplomacy_form_do_diplomacy draws from rand after it (diplomacy_form.cpp:1102).
    t.game_mut("leader_art_draw").body = cat(&[&RESULT, &l(&["test al, 8", "jz 70f"]), &rand_draw(), &l(&["70:", "ret 8"])]);
    // The "really quit?" popup of the main screen (0x004dfe30): a yes sets quit_game (0x00cc37bc), which
    // its callers read next (main_screen_leave, main_screen_key_down): the person's answer, by the queue.
    t.stub(0x004dfe30, "main_screen_cancel", Loop);
    t.game("main_screen_cancel", g(0, rl(&["test al, 1", "jz 1f",
        &format!("mov dword ptr [{:#x}], 1", civ3_gen::harness::game_place(0x00cc37bc)), "1:", "ret"])).this().game());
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
    // A window's cursor takes the stack below its call as its original does: the four arguments and the call
    // of window_cursor_update (0x006044c2 to 0x006044dd) and that function's 0x18 bytes and three saves
    // (0x00606b74 to 0x00606b7e), 0x44 bytes, so that a caller's text there is overwritten as in the game.
    t.game("window_set_cursor", g(1, cat(&[&l(&["push edi", "push ecx", "push eax", "lea edi, [esp-0x38]",
        "mov ecx, 0x38", "xor eax, eax", "rep stosb", "pop eax", "pop ecx", "pop edi"]), &RESULT, &l(&["ret 4"])])).this().game());
    // A text's width: the queue's answer, or where a world marks it (ui::MEASURED_MARK) 8 pixels a letter, as
    // the drawing world's fonts measure.
    t.stub(0x005fe560, "surface_text_width", Answer);
    t.game("surface_text_width", g(1, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", ui::MEASURED_MARK, ui::MEASURED_MAGIC), "jne 5f",
        "push edi", "mov edi, dword ptr [esp+8]", "xor eax, eax", "1:", "cmp byte ptr [edi+eax], 0", "je 2f", "inc eax", "jmp 1b",
        "2:", "shl eax, 3", "pop edi", "5:", "ret 4"])).this().game());
    t.stub(0x004e3c60, "main_screen_tile_from_point", Answer);
    // The part of a city's box under a point (0x004eab10): the queue's, -1 to 2, its city written where the
    // pointer says, none with -1 (as the function's every -1 writes it), else the one the state's pointer holds.
    t.stub(0x004eab10, "main_screen_city_box_at", Answer);
    t.game("main_screen_city_box_at", g(3, rl(&["and eax, 3", "dec eax", "cmp eax, -1", "jne 1f", "push edx", "mov edx, dword ptr [esp+16]",
        "mov dword ptr [edx], 0", "pop edx", "1:", "ret 12"])).this().game());
    // A frame of the message pump, whose message loop runs the timers' callbacks: the byte a state names
    // cleared (PUMP_CLEARS), as a map message's first second's callback clears its waiting.
    t.stub(0x00626830, "pump_frame", Host);
    t.game("pump_frame", g(0, rl(&["push edx", &format!("mov edx, dword ptr [{PUMP_CLEARS:#x}]"), "test edx, edx",
        "jz 1f", "mov byte ptr [edx], 0", "1:", "pop edx", "ret"])).game());
    // The load dialog (civ3/game/save_dialogs.cpp), a modal loop: whether a game was chosen (the queue's,
    // answers.rs), and the chosen file's path where its caller gives a buffer for it, as the setup
    // screen's choice of a saved game does (mp_setup_slot_chosen, 0x004852a6): a name where a game was
    // chosen, else none (0x004852ed reads its first byte).
    t.stub(0x00592d90, "load_game_dialog", Loop);
    t.game("load_game_dialog", g(1, cat(&[&RESULT, &l(&["push edx", "mov edx, dword ptr [esp+8]", "test edx, edx", "jz 1f",
        "mov byte ptr [edx], 0", "test eax, eax", "jz 1f", "mov byte ptr [edx], 0x53", "mov byte ptr [edx+1], 0", "1:",
        "pop edx", "ret"])])).game());
    // A map message's place on the screen, which gives its rectangle (its 0x28) as the message's own code
    // does at both its returns (0x004d7e07, 0x004d7e96).
    t.stub(0x004d7dc0, "map_message_rect", Output);
    t.game("map_message_rect", g(0, l(&["lea eax, [ecx+0x28]", "ret"])).this().game());
    // An animated unit's frame's rectangle at the view's corner, which gives the unit's rectangle on the
    // screen (its 0x25c) as the unit's own code does (0x005cbd4d, 0x005cbf43); and its drawing.
    t.stub(0x005cbc30, "unit_frame_rect", Output);
    t.game("unit_frame_rect", g(3, l(&["lea eax, [ecx+0x25c]", "ret 12"])).this().game());
    t.stub(0x005cbf50, "unit_draw", Output);
    t.game("unit_draw", g(4, rl(&["ret 16"])).this().game());
    // The tooltip taken away (0x00609d60), which loads ecx with the shown
    // tip's text (window_tooltip_text) before it tests it, and calls on
    // where there is one: its callers' ecx is not theirs after it. Not the
    // real one, which its callers' worlds would allow: the hand-written one
    // leaves ecx alone, which would hide a caller's use of ecx after the call
    // (selfcheck's window_show_tip plant).
    t.stub(0x00609d60, "tooltip_hide", Output);
    t.game("tooltip_hide", g(0, rl(&[&format!("mov ecx, dword ptr [{:#x}]", civ3_gen::harness::game_place(0x00cad334)), "ret"])).game());
    // The diplomacy screen's deal made, whose argument is a bool: its callers set the low byte alone
    // (0x00517afb's sete cl).
    t.stub(0x005171f0, "diplomacy_form_accept_deal", World);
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
    // world_setup_load_art's), a new game's list (player_setup_list_civs) and the Civilopedia's
    // remembering of a page (civilopedia_show_entry's 2nd).
    for (name, at) in [("world_setup_run", 1), ("world_setup_load_art", 1), ("player_setup_list_civs", 0),
                       ("civilopedia_show_entry", 1)] {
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
    t.stub(0x00632ed0, "legacy_network_poll", Unreached);
    t.game("legacy_network_poll", g(0, l(&["ud2"])).this().game());
    // The C runtime's floating-point error (_except1), which floor (0x0064bf08) calls for a
    // signalling NaN, and for an inexact result where the precision exception is unmasked
    // (0x0064bfb1): the arguments of the histograph's floors are finite (0x00547c0b, 0x00547cab)
    // and the game never unmasks the exceptions, so no state reaches it, and its copy would need
    // RaiseException.
    t.stub(0x006524c8, "_except1", Unreached);
    t.game("_except1", g(0, l(&["ud2"])).game());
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
    t.stub(0x0060eff0, "table_construct", Model);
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
    t.stub(0x004e3d90, "main_screen_hides_unit", Answer);
    t.game("main_screen_hides_unit", g(1, rl(&["mov eax, dword ptr [esp+4]", "shr eax, 4", "test al, 7", "setz al",
        "movzx eax, al", "ret 4"])).this().game());
    // A context menu's items, whose texts the stubs hash into MENU_TEXT_HASH as
    // they are added, as the call log has only their address, and whose ids
    // they keep in the menu's next item as the menu does; and its open, which
    // chooses one of them, or none, by the queue's value.

    for (addr, name, n) in [(0x00619E70, "context_menu_add_item", 4), (0x0061A110, "context_menu_add_item_and_set_color", 3)] {
        t.stub(addr, name, Output);
        t.game(name, g(n, cat(&[&RESULT, &MENU_TEXT, &l(&[
            "push eax", "push edx", "mov eax, dword ptr [ecx+0x2184]", "cmp eax, 0x100", "jae 4f", "imul eax, eax, 0x1c",
            "mov edx, dword ptr [esp+12]", "mov dword ptr [ecx+eax+0x580], edx", "mov dword ptr [ecx+eax+0x584], 1",
            "inc dword ptr [ecx+0x2184]", "4:", "pop edx", "pop eax", &format!("ret {}", 4 * n),
        ])])).this().game());
    }
}

fn late_7(t: &mut Tables) {
    // The tile's menu's list's index out of range, which throws an
    // out_of_range that the game never catches: never, as the menu indexes
    // only its items, and where it did the stub ends the state.
    t.stub(0x004edbe0, "menu_unit_items_out_of_range", Exit);
    t.game("menu_unit_items_out_of_range", g(0, ends_state()).this().game());
    // The luxuries' list's copy of the range error, which the originals of
    // the list's subscript and draw call and the hand-written ones replace
    // with vector_out_of_range's (both throw the same): never, as its draw
    // and sort index only its entries; where they did, the stub ends the
    // state.
    t.stub(0x00425ee0, "luxury_list_out_of_range", Exit);
    t.game("luxury_list_out_of_range", g(0, ends_state()).this().game());
    // A unit's animation's art recoloured for a player (0x00403040, thiscall,
    // the player), which answers the palette object of its kind's art (that
    // art's 0x78): here the object at 0x78 of the animation's art (its 0xe4),
    // whose jgl palette (its 4) the state gives and the city screen's draw
    // passes on to the blended draw.
    t.stub(0x00403040, "animation_player_palette", Output);
    t.game("animation_player_palette", g(1, rl(&["mov eax, dword ptr [ecx+0xe4]", "add eax, 0x78", "ret 4"])).this().game()
        .returns(answers::pointer("the animation's art's palette object", false)));
    // The screen player's next city's name (players::next_city_name: the
    // buffer, a city), which the founding of a city offers: one of its own.
    t.stub(0x00565bd0, "player_next_city_name", World);
    t.game("player_next_city_name", g(2, rl(&["push eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 0x656d6f52",
        "mov byte ptr [eax+4], 0", "pop eax", "ret 8"])).this().game());
    // The culture a unit's sacrifice gives (0x005c2d60): the queue's low
    // half.
    t.stub(0x005c2d60, "unit_sacrifice_culture", Answer);
    t.game("unit_sacrifice_culture", g(0, rl(&["and eax, 0xffff", "ret"])).this().game().returns(answers::span(0, 0x7fffffff,
        "its type's cost times the rules' factor over ten, doubled by each wonder that doubles it (0x005c2d60)")));
    t.stub(0x0061a480, "context_menu_open", Loop);
    t.game("context_menu_open", g(3, rl(&["push edx", "push esi", "mov esi, dword ptr [ecx+0x2184]", "and esi, 0xff",
        "inc esi", "and eax, 0xffff", "xor edx, edx", "div esi", "dec edx", "mov dword ptr [ecx+0x2190], edx",
        "pop esi", "pop edx", "ret 12"])).this().game());
    // The tile under a point, which the function writes where the two pointers
    // say, its x and y of one parity (the tiles' diamond: x - y is twice the
    // diagonal across), and 1 for one off the map: by the queue's value's bit 0
    // off the map, above its top row (y -1), else on its second row (y 1), and
    // by its bit 1 x 1 or 3, a tile of any world map; or where the state names
    // a tile (POINT_TILE: x in the low half, y in the high), that one, on the map.
    t.game("main_screen_tile_from_point", g(4, rl(&["push edx", &format!("cmp dword ptr [{POINT_TILE:#x}], 0"), "jne 2f",
        "mov edx, dword ptr [esp+16]", "push eax", "and eax, 2", "or eax, 1", "mov dword ptr [edx], eax", "pop eax",
        "mov edx, dword ptr [esp+20]", "push eax", "and eax, 1", "add eax, eax", "neg eax", "inc eax",
        "mov dword ptr [edx], eax", "pop eax", "pop edx", "and eax, 1", "ret 16", "2:", "push ecx", &format!("mov ecx, dword ptr [{POINT_TILE:#x}]"),
        "mov edx, dword ptr [esp+20]", "movzx eax, cx", "mov dword ptr [edx], eax", "shr ecx, 16",
        "mov edx, dword ptr [esp+24]", "mov dword ptr [edx], ecx", "xor eax, eax", "pop ecx", "pop edx", "ret 16"])).this().game());
    // The main screen's scroll step in pixels (civ3/ui/main_screen_view.cpp): its scroll speed clamped to 0
    // to 2 and kept, the tile's width (0x80, or 0x40 zoomed) shifted right by two less the speed, and half
    // that its height, written where the two pointers say; whether the map is zoomed the queue's bit 0,
    // which the function asks the map's vtable, which the worlds lack.
    t.game("main_screen_tile_size", g(2, rl(&["push edx", "push ecx", "mov edx, dword ptr [ecx+0x4db8]",
        "cmp edx, 0", "jge 1f", "xor edx, edx", "1:", "cmp edx, 2", "jle 2f", "mov edx, 2", "2:",
        "mov dword ptr [ecx+0x4db8], edx", "mov ecx, 2", "sub ecx, edx", "and eax, 1", "mov edx, 0x80", "jz 3f",
        "mov edx, 0x40", "3:", "shr edx, cl", "mov eax, dword ptr [esp+12]", "mov dword ptr [eax], edx", "shr edx, 1",
        "mov eax, dword ptr [esp+16]", "mov dword ptr [eax], edx", "pop ecx", "pop edx", "ret 8"])).this().game());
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
    // go off the screen's top or bottom), written where the two pointers say. (A landmark's name runs:
    // its TERR record's, which the worlds' records have.)
    t.game("main_screen_tile_to_point", g(4, rl(&["push edx", "mov edx, dword ptr [esp+16]", "push eax",
        "and eax, 0x3ff", "mov dword ptr [edx], eax", "pop eax", "push eax", "shr eax, 10", "and eax, 0x7f",
        "mov edx, dword ptr [esp+24]", "mov dword ptr [edx], eax", "pop eax", "pop edx", "ret 16"])).this().game());
    // A citizen under the mouse is in this city's list. An arbitrary count as
    // an id almost always misses it, leaving the screen's citizen paths untested.
    t.game("city_citizen_at", g(3, rl(&["push edx", "push ecx", "mov ecx, dword ptr [ecx+0xec]", "add ecx, 2",
        "xor edx, edx", "div ecx", "lea eax, [edx-1]", "test eax, eax", "js 3f", "mov ecx, dword ptr [esp]",
        "mov edx, dword ptr [ecx+0xe0]", "cmp dword ptr [edx+eax*8+4], 0", "jne 3f", "or eax, -1", "3:", "pop ecx",
        "pop edx", "ret 12"])).this().game());
    // A successful embargo names the third player in its last out-parameter
    // (0043de10); begin_turn passes that on to the UI.
    // The FLC's constructor, which the end's Historical Ranking passes to an
    // iterator, calls the FLC player's: the flc test's stub of it (flc::stubs),
    // which every test shares. Its callers read none of the player:
    // flc_construct and leader_art_construct (flc.cpp:216, leader_art.cpp:95,97)
    // write their own fields after it, and the Historical Ranking
    // (victory.cpp:523) passes its players only to rank_view_show's stub and
    // flc_player_destruct, which writes their vtables and calls the release's
    // stubs.
    t.stub(0x005f7b30, "flc_player_construct", Model);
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
    // The title and the name draw from rand once where their record has more
    // than none to choose from, its title pairs or names (civ3/game/player_names.cpp,
    // leader_title; civ3/game/biq/era.cpp), which the callers' worlds do not
    // hold: as bit 3 of the result says.
    for (name, k, letter, pops) in [("government_leader_title", 3, 'T', 8), ("scenario_researcher_name", 5, 'E', 4)] {
        let text = player_name(k, letter, pops);
        let (result, rest) = text.split_at(RESULT.len());
        t.game_mut(name).body = cat(&[result, &l(&["test al, 8", "jz 70f"]), &rand_draw(), &l(&["70:"]), rest]);
    }
    // A culture's comparison writes advice_value as the function does (civ3/ui/advisor_culture.cpp, the
    // products wrapping): 0 where theirs * 4 < mine * 3, else 2 where mine * 4 is above theirs * 3, else
    // as it is; which the advisor's words read.
    t.game_mut("culture_compare_text").body = cat(&[&l(&["push ebx", "push ecx", "push edx",
        "mov ecx, dword ptr [esp+16]", "mov edx, dword ptr [esp+20]", "lea eax, [edx*4]", "lea ebx, [ecx+ecx*2]",
        "cmp eax, ebx", "jge 1f", "mov dword ptr [{advice_value}], 0", "jmp 3f", "1:", "lea eax, [ecx*4]",
        "lea ebx, [edx+edx*2]", "cmp eax, ebx", "jle 3f", "mov dword ptr [{advice_value}], 2", "3:", "pop edx", "pop ecx",
        "pop ebx"]), &player_name(6, 'C', 8)]);
    // A leader's possessive is written into the caller's text (its size 0xa, room for the stub's), which
    // the function leaves in eax (text_change_case's), as its caller reads it.
    t.game_mut("player_leader_possessive").body = rl(&["and eax, 7", "add eax, 0x30", "push edx",
        "mov edx, dword ptr [esp+8]", "mov byte ptr [edx], 0x50", "mov byte ptr [edx+1], al", "mov byte ptr [edx+2], 0",
        "mov eax, edx", "pop edx", "ret 8"]);
    // A text field group's field's text, or none for a field it lacks: a text of its own, as player_name's.
    let at = PLAYER_NAMES + 8 * 8;
    t.game_mut("text_field_group_text").body = rl(&["test al, 8", "jnz 4f", "xor eax, eax", "ret 4", "4:", "and eax, 7",
        "add eax, 0x30", &format!("mov byte ptr [{at:#x}], 0x56"), &format!("mov byte ptr [{:#x}], al", at + 1),
        &format!("mov byte ptr [{:#x}], 0", at + 2), &format!("mov eax, {at:#x}"), "ret 4"]);
    t.game_mut("map_message_rect").body = l(&["lea eax, [ecx+0x28]", "ret"]);
    t.game_mut("unit_frame_rect").body = l(&["lea eax, [ecx+0x25c]", "ret 12"]);
    crate::consistent::apply(t);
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
        (0x0063a5a0, "engine_poll_movies", Host), (0x0063a5d0, "avi_player_tick", Unreached),
    ]);
}

fn late_10(t: &mut Tables) {
    // What the save's body (civ3/game/save_body.cpp) calls that needs the rest of the process: the
    // history's record, read (as save_record_skip steps over a record) and written (its count and
    // dates, 0xc bytes and more: history_write never gives 0), which history_record.cpp hand-writes
    // and tests; the scenario's path of a unit's art (with a holiday's, by the local time), which needs
    // Text\PediaIcons.txt in the stdio world; the
    // tutorial's load of text\tutorial.txt, 0 where it loaded; and the diplomacy screen's reset.
    // A unit's art loaded leaves its animation's 0x111 set, as the load always does at its end
    // (0x004064e8), which the load's placing of its units reads.
    t.stubs_list(&[
        (0x00542450, "history_read", World), (0x00542330, "history_write", World), (0x00598e60, "unit_animation_path", Host),
        (0x005b0b50, "tutorial_load", Host), (0x00505670, "diplomacy_form_reset", Output), (0x004062a0, "unit_art_load_animation", Host),
    ]);
    t.game("history_read", g(1, l(&["mov eax, dword ptr [esp+4]", "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"]))
        .this().game().returns(answers::count("the bytes of the history's record, or 0 for one cut short")));
    t.game("history_write", answering(g(1, rl(&["and eax, 0x3c", "add eax, 0xc", "ret 4"])).this().game(),
        answers::span(0xc, 0x48, "the history's bytes: its count, its dates and its turns'")));
    t.game("unit_animation_path", answering(g(4, rl(&["and eax, 1", "ret 16"])).this().game(),
        answers::boolean("whether an entry of the owner's era was found (civ3/game/unit_art_path.cpp): 0 for a holiday's art")));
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
    for (addr, name, why, n, this) in LOAD_STUBS {
        t.stub(*addr, name, *why);
        let pops = if *this { 4 * n } else { 0 };
        t.game(name, g(*n, rl(&[&ret_n(pops)])).this_if(*this).game());
    }
    // A vector of ints' constructor (0x0052d870), as the game's: no storage, and its allocator,
    // an empty class's byte that no caller reads (the vectors' code takes only the pointers),
    // 0 as the hand-written one makes it. The original copies the byte its argument points to,
    // which each of its callers points at a byte of its frame that nothing set (its own tests'
    // known difference): a copy here would hand a caller's test the two sides' unset bytes.
    t.stub(0x0052d870, "int_vector_construct", Model);
    t.game("int_vector_construct", g(1, l(&["mov byte ptr [ecx], 0",
        "mov dword ptr [ecx+4], 0", "mov dword ptr [ecx+8], 0", "mov dword ptr [ecx+0xc], 0", "mov eax, ecx", "ret 4"])).this().game());
    // The scenario screen's run (0x0059ec50), as far as the load reads it after: the path of the file
    // the person chose (+0x854, ScenarioScreen::path), which the list's choice copies there
    // (scenario_screen_choose, 0x0059f6a0), here "a.biq".
    t.stub(0x0059ec50, "scenario_screen_run", Loop);
    t.game("scenario_screen_run", g(0, rl(&["mov dword ptr [ecx+0x854], 0x69622e61", "mov dword ptr [ecx+0x858], 0x71", "ret"])).this().game());
    // The BIQ file's write (0x00597070), which the scenario's load and its art's load call: its
    // result (0, or 6 where the file cannot be opened), and the file's bytes as the scenario's
    // biq_size where the state names them (marks::biq_write), which the save to a stream copies; and
    // the mask's first word (the rules'), which the save picks.
    t.stub(0x00597070, "scenario_write_file", Host);
    t.game("scenario_write_file", g(2, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", biq_write::BIQ_WRITE_MARK, biq_write::BIQ_WRITE_MAGIC),
        "jne 1f", "push edx", &format!("mov edx, dword ptr [{:#x}]", biq_write::BIQ_WRITE_SIZE), "mov dword ptr [ecx+0x124], edx", "pop edx",
        "1:", "push eax", "mov eax, dword ptr [esp+12]", "mov eax, dword ptr [eax]",
        &format!("mov dword ptr [{:#x}], eax", biq_write::BIQ_WRITE_RULES), "pop eax", "ret 8"])).this().game());
    // The scenario screen's constructor (0x0059cc90), as far as the searches of its folders read it:
    // the folders its argument picks (+0x2908, scenario_list.h's `scenarios`).
    t.stub(0x0059cc90, "scenario_screen_construct", Model);
    t.game("scenario_screen_construct", g(1, l(&["mov eax, dword ptr [esp+4]", "mov dword ptr [ecx+0x2908], eax", "mov eax, ecx", "ret 4"])).this().game());
    // Their bool arguments, which their callers push with what the register held above the byte.
    t.game_mut("scenario_load_art").bytes = vec![0];
    t.game_mut("civilopedia_read").bytes = vec![2];
    for (addr, name, why, n, this) in START_UP_STUBS {
        t.stub(*addr, name, *why);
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

