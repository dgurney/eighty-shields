//! Values outside the record that the game reaches all the same, each with how. Each why is the
//! evidence: keep it with its entry.

use crate::registry::Registry;
use civ3_gen::harness::M32;

/// The globals whose overrides.toml values are of games that the real games'
/// sessions (single-player games of today's saves) do not play: older saves' and
/// scenarios' formats, which the readers take, and network games' states and
/// queues: an edge case the game reaches.
pub fn input(w: &str) -> Option<&'static str> {
    Some(match w {
        "g:multiplayer_state" => "a network game's state (civ3/net/multiplayer.cpp)",
        "g:mp_object+0x3a268" => "a network game's queue of messages (civ3/game/animation_queue.cpp)",
        "g:mp_object+0x6a268" => "a network game's queue of moves (civ3/game/animation_queue.cpp)",
        "g:mp_object+0x2060" => "a network game's counter, which the session's reset clears (0x00468377, 0x004686bf) and 0x00469439 adds 1 to; mp_send_goals sends only past 2 (civ3/ui/advisor_tree.cpp)",
        "g:language" => "a localized install's language (the cities' \"New\" in its tongue, unit_move.rs's NEW_LABELS)",
        "g:game+0x339" => "a hotseat game, which the new game's start sets (game.h's is_offline_mp; civ3/game/game_start.cpp)",
        "g:game+0x28" => "the debug mode's bits (game.h's debug_bits; city_founding.cpp, combat_units.cpp)",
        "g:save_major" => "an older save's format, which the load reads (civ3/game/city.cpp, player.cpp: the save version's checks)",
        "g:save_minor" => "an older save's format, which the load reads (civ3/game/city.cpp, player.cpp: the save version's checks)",
        "g:scenario_old_format" => "a scenario of an older format (PTW's, the original's), which the BIC reader takes (civ3/game/biq/scenario_file.cpp, a version below 12.03; biq/terrain.cpp, 12 TERR records)",
        "g:diplomacy_form_is_open" => "the diplomacy form's open byte (the form at 0x00a35200, +0xea7), which its opening sets (0x0050722e, 0x0050b451) and its close clears (0x005056c4, 0x00505daa): a tech, an era or a government that a deal gives while the form is open",
        "g:mp_diplomacy_busy" => "player 11's byte of the per-player flags at 0x0074d092, which a click on the screen player's box toggles (0x00555e18, indexed by screen_player) in a game of 12 players or more",
        "g:conquests_scenario_list_made" => "Conquests!' search's list, made at the search's first call: the Campaigns screen's draw (0x004aa390) searches again at each draw, through 0x004aaa70",
        _ => return None,
    })
}

pub type Test = fn(i64) -> bool;

// The scenario screen's statics' destructors (civ3/ui/screen_statics.cpp) on the exit's
// second walk of its callbacks, with their own guard bit set by the first: exit (0x0064a10e)
// walks the whole atexit table from its end on each call (0x0064a173 to 0x0064a192), and the
// static windows' and popups' destructors, run after the engine's, reach exit(3) on a failed
// arena allocation (overrides.toml, engine_cursor_sprite_destroy's comment), which starts the
// walk again. The first walk's values are the sessions'.
const EXIT_AGAIN_WHY: &str = "the exit's second walk of the callbacks, which a destructor's exit(3) on a failed arena allocation starts (exit, 0x0064a173 to 0x0064a192): the destructor's own bit is set by the first";

/// The kinds of which some values are of games that the real games' sessions do
/// not play, by which values and why: a stealth attack's target, which the attack
/// passes the battle; a city that the barbarians (player 0) capture; a network
/// game's city id, the host's, that a founding passes.
pub fn kind(base: &str) -> Option<(Test, &'static str)> {
    Some(match base {
        "battle-rival" => (|v| v != 0, "a stealth attack's target (civ3/game/unit_move.cpp, unit_choose_stealth_target)"),
        "capture-player" => (|v| v == 0, "a city that the barbarians capture (player 0)"),
        "found-name" => (|v| v == 0, "a city made without a name, which the game names (civ3/game/player_end.cpp, civ3/game/unit_finds.cpp: create_city's null name)"),
        "found-id" => (|v| v != M32, "a network game's city id, the host's (civ3/game/city_founding.cpp, found_city)"),
        _ => return None,
    })
}

/// The title's sprites as their static constructors leave them, where the title's picture does
/// not read.
const TITLE_WHY: &str = "the title's pictures (Art\\Title, which scenario_resolve may take from a scenario's folder) cut through sprite_from_surface, which returns before its capture for a surface without a jgl surface, where pcx_read failed, or not of 8 bits (civ3/engine/sprites.cpp), leaving the static sprite's 0; the background's size is that surface's, 0 without one (civ3/ui/front_end.cpp, title_load_art)";

/// A dword as the signed 32-bit number the code reads.
fn signed(v: i64) -> i64 {
    v as u32 as i32 as i64
}

/// WM_MOUSEWHEEL's delta, which the window manager's wheel slot passes on.
fn wheel_delta(v: i64) -> bool {
    let s = signed(v);
    s != 0 && s % 120 == 0 && (-32768..=32767).contains(&s)
}

/// A window-local pointer position in a mouse message's 16-bit word.
fn window_local(v: i64) -> bool {
    (-32768..=32767).contains(&signed(v))
}

/// Any dword.
fn any(_: i64) -> bool {
    true
}

const WHEEL_WHY: &str = "the wheel's turn: engine_sink_wheel (0x006303c0) passes WM_MOUSEWHEEL's delta, the signed high word of its wParam, which the platform makes the wheel's notches times 120 (on_wheel, hle/src/user32.cpp), several at once where the wheel turns fast, never 0; the function is a window's wheel slot, called only through its vtable";
const WHEEL_AT_WHY: &str = "a window-local pointer position: engine_sink_wheel (0x006303c0) passes the pointer's screen position less the window's origin (window_at_pointer, 0x00609110), unclipped, in the 16-bit signed words of the mouse message; the function is a window's wheel slot, called only through its vtable";
const DATE_YEAR_WHY: &str = "a date's year, 0 as 1, which date_format passes (civ3/game/dates.cpp, year_or_1): the time scale's start year plus the units of its parts' turns up to the date's turn (civ3/game/dates.cpp, units_at_turn; civ3/game/turn_loop.cpp, date::set_turn), in 32-bit arithmetic, of the GAME record's start_year, turns_per_timescale_part and time_units_per_turn, which its reader takes from a scenario's file unchecked (biq_game_setup_read, 0x005e26e0, civ3/game/biq/game_rules.cpp): any int32 but 0";
const MOUSE_AT_WHY: &str = "a window-local pointer position: the window manager's mouse slots (0x00605890..0x00605e40, the move 0x00630320) pass the window under the pointer (window_at_pointer, 0x00609110) or the window that holds the input (ui_defaults+0x68) the pointer's screen position less the window's origin, unclipped, in the 16-bit signed words of the mouse messages; the function is a window's mouse slot, called only through its vtable";
const KEY_CHARACTER_WHY: &str = "the key slot's first argument: window_key_down (0x00605f10) pushes its own ebp (0x00605fb4), which it never sets, as its caller left it: any dword";
const KEY_CODE_WHY: &str = "a key slot's code: window_key_down (0x00605f10) passes the virtual key with the bits 0x10000, 0x20000 and 0x40000 of Shift, Ctrl and Alt held; any key the keyboard gives";
const CLEAN_MAP_WHY: &str = "the clean map's bits: the setup's CleanMap, read from conquests.ini as 32 digits of bits unchecked (civ3/game/prefs.cpp, bits_key), and what the clean map's popup (0x004ec5a0) leaves of them, any of its 13 boxes' bits cleared, all of them where none is ticked";
const SCENARIO_LEADERS_WHY: &str = "a scenario's LEAD records, which its sections' reader allocates (civ3/game/biq/sections.cpp, biq/resize.cpp) for a file with players, as Conquests' scenarios have; the Player Setup of such a scenario (the scenario and scenariolist sessions' Egypt) runs with them";

/// One function's arguments of which some values are of games that the real
/// games' sessions do not play: which values, and the caller that passes them.
const ARGS: &[(&str, &str, Test, &str)] = &[
    ("text_param_int", "s0", |v| v == 0xe, "main-screen text passes literal integer parameter slot 14 at 0x00491f53/0x00491f55; the setter permits slots 0..19, and the complete caller audit uses only 0..14"),
    ("text_param_int", "s1", |v| 0 <= v && v <= M32, "0x00461af3..0x00461afc passes scenario_forest_shields straight from the BIQ rule; biq_rules_read reads this signed 32-bit field without a clamp"),
    ("diplomacy_form_draw_table", "g:mp_we_have_not_accepted", |v| v == 1, "a network game's: the screen's leaving sets both flags to 1 (0x00505e0c, 0x00505e11) only in a network game (the test at 0x00505df4), the code's one write of them; the sessions play none"),
    ("diplomacy_form_draw_table", "g:mp_they_have_not_accepted", |v| v == 1, "a network game's: the screen's leaving sets both flags to 1 (0x00505e0c, 0x00505e11) only in a network game (the test at 0x00505df4), the code's one write of them; the sessions play none"),
    ("text_param_link", "s0", |v| v == 1, "callers 0x0046d353/0x0046d355 and 0x004b9430/0x004b9432 pass literal link slot one"),
    ("text_param_link", "s2", |v| [M32, 0, 1, 9].contains(&v), "civilopedia_read initializes links to -1 and leaves it for a record with an empty key; otherwise civilopedia_compare sorts custom record names alphabetically, permitting small row indices including zero. text_param_link/list callers pass that result (0x004b8907 and 0x004b9432; civ3/ui/civilopedia.cpp)"),
    ("text_param_list", "s2", |v| [M32, 0, 1, 9].contains(&v), "civilopedia_read initializes links to -1 and leaves it for a record with an empty key; otherwise civilopedia_compare sorts custom record names alphabetically, permitting small row indices including zero. text_param_link/list callers pass that result (0x004b8907 and 0x004b9432; civ3/ui/civilopedia.cpp)"),
    ("text_params_save", "g:text_param_default_gender", |v| [1, 2].contains(&v), "civilization noun/adjective getters 0x0059c680/0x0059c6e0 store the BIQ RACE gender at +0x914 into this global; leader-name getters 0x0059c6a0/0x0059c6c0 use +0x910, and player custom names use +0x11ac at 0x0055a290/0x0055a2ea"),
    ("load_game", "g:players_era", |v| 0 <= v && v < 4, "loading from an existing game after research has advanced a player's era (0..3); load_game uses the era after serialize_game_data, stubbed here, for map music (civ3/game/save.cpp, load_game)"),
    ("load_game", "g:players+0x21d8", |v| 0 <= v && v < 4, "loading from an existing game after research has advanced a player's era (0..3); load_game uses the era after serialize_game_data, stubbed here, for map music (civ3/game/save.cpp, load_game)"),
    ("load_game", "g:players+0x42bc", |v| 0 <= v && v < 4, "loading from an existing game after research has advanced a player's era (0..3); load_game uses the era after serialize_game_data, stubbed here, for map music (civ3/game/save.cpp, load_game)"),
    ("load_game", "g:players+0x63a0", |v| 0 <= v && v < 4, "loading from an existing game after research has advanced a player's era (0..3); load_game uses the era after serialize_game_data, stubbed here, for map music (civ3/game/save.cpp, load_game)"),
    ("load_game", "g:players+0xe730", |v| 0 <= v && v < 4, "loading from an existing game after research has advanced a player's era (0..3); load_game uses the era after serialize_game_data, stubbed here, for map music (civ3/game/save.cpp, load_game)"),
    ("city_force_resettlement", "g:scenario_city_level_max_size", |v| 0 <= v && v <= 0x3e8, "the scenario editor's city-size rule, clamped to 0..1000 by biq_rules_reset (civ3/game/biq/game_rules.cpp); the replay's town limit is 6"),
    ("city_force_resettlement", "g:scenario_city_level_max_size+4", |v| 0 <= v && v <= 0x3e8, "the scenario editor's second city-size rule, clamped to 0..1000 by biq_rules_reset (civ3/game/biq/game_rules.cpp); the replay's city limit is 12"),
    ("main_screen_open_right_click_menu", "g:text_param_colors+0x24", |v| [0, 1, 4, 0x1f].contains(&v), "diplomacy_form_print_ai_message case 0x1f writes parameter 9 (AIALLIANCEGREETINGS); its name queries set the default grammar from RACE's raw gender/leader_gender words (biq_civilization_read, 0x910/0x914, no clamp), and text_param_string stores it at 0x00cb8b34 (0x0061c5a0..0x0061c5d0); this misnamed colour word can remain from that earlier text before opening the menu"),
    ("sight_refresh_unit_sight", "g:unit_list+0x14", |v| v == 0x64, "IdList starts with capacity 100 before its first growth (civ3/game/id_list.cpp, start_capacity and insert); the replay's unit lists had already grown"),
    ("fighter_finish_air_combat", "s4", |v| v == 0, "fighter_air_combat passes false when the interceptor loses its last hit point (0x004a4520, civ3/game/air_combat.cpp); the replay's interceptors all won"),
    ("popup_show", "g:popup_running", |v| v != 0, "a popup shown while another's modal loop runs, which popup_show sets to itself around its loop (0x00612a24) and restores after (0x00612a66); a popup's loop shows others (the Civilopedia's link, 0x0049f0e0)"),
    ("airfield_remove", "s0", |v| (v & 0xff) == 0, "a player's elimination removes its airfields with 0 (player_check_elimination)"),
    ("game_city_site_value", "s4", |v| v != 0, "the city-site advice passes its 11-word details buffer (civ3/game/ai_city_sites.cpp)"),
    ("main_gui_click_status_panel", "g:current_unit", |v| v == 0, "the main screen has no selected unit after deselection (civ3/ui/main_gui.cpp)"),
    ("main_gui_click_status_panel", "g:turn_waiting", |v| v == 0, "the status panel is also clickable while the turn runs (civ3/ui/main_gui.cpp)"),
    ("startup_init", "g:text_labels", |v| v != 0, "the table that labels_load (0x005506a0, a stub here) loads before startup_init reads OK's and Cancel's labels from it (civ3/game/install.cpp); the game enters with none"),
    ("government_unit_support", "s2", |v| v == 0, "its calls pass a local's address for one output and 0 for the other, which output varies by call (0x0055d0ce, 0x0055d341)"),
    ("government_unit_support", "s3", |v| v != 0, "its calls pass a local's address for one output and 0 for the other, which output varies by call (0x0055d0ce, 0x0055d341)"),
    ("player_war_target_value", "g:nearest_city_distance", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
    ("player_ai_choose_war", "g:nearest_city_distance", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
    ("player_alliance_value", "g:nearest_city_distance", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
    ("game_turn_score", "s1", |v| v == 0, "three of its calls push 0 for each of its outputs (0x005475a4, 0x005475f4, 0x005476dd)"),
    ("game_turn_score", "s2", |v| v == 0, "three of its calls push 0 for each of its outputs (0x005475a4, 0x005475f4, 0x005476dd)"),
    ("game_turn_score", "s3", |v| v == 0, "three of its calls push 0 for each of its outputs (0x005475a4, 0x005475f4, 0x005476dd)"),
    ("game_turn_score", "s4", |v| v == 0, "three of its calls push 0 for each of its outputs (0x005475a4, 0x005475f4, 0x005476dd)"),
    ("colony_remove", "s0", |v| v == 0, "the call at 0x00568b7e pushes 0"),
    ("name_list_construct", "g:object_arena", |v| v != 0, "the arena operator new left for the object (object_arena), which a complete name list's construction takes and clears as 0x006010c0's do; its four calls (0x0059cb00, 0x0059cbd0, 0x0059cc30, 0x0059e870) construct objects whose allocation nothing shows to be malloc's"),
    ("popup_add_text", "s0", |v| v == 0, "the people's turns' call (0x004f5550) passes a text of the lookup at 0x0060f6a0, which gives 0 for an index past its table"),
    ("text_field_set_text", "s0", |v| v == 0, "0x0061f610 passes the text its window keeps (its tenth word), which nothing before the call tests"),
    ("context_menu_add_item", "s1", |v| v == 0, "0x004bf104 passes a text of the lookup at 0x0060f6a0, which gives 0 for an index past its table"),
    ("window_focus", "s0", |v| v == 0, "0x00621ed0 passes its own form's control base, 0 where its this is none (in_ECX 0x68), through slot 0x130"),
    ("triple_list_remove", "s0", |v| v == 0, "12 of its 14 calls remove the node their walk is at, read or tested before, but the diplomacy screen's (0x0050ae23, 0x0050ae51 in 0x00507600) remove nodes it found earlier, which nothing before the calls tests"),
    ("button_set_tooltip", "s0", |v| v == 0, "0x00528f20's two calls pass a text of the lookup at 0x0060f6a0, which gives 0 for an index past its table"),
    ("int_list_contains", "s0", |v| v == 0, "its calls ask about a unit type, a PRTO index of which 0 is the first: a unit's type (its 0x40, 0x005b660d, 0x005c4ec0) or one found before (0x004c0faf, 0x005b65de)"),
    ("government_unit_support", "s0", |v| v == 0, "its nine calls (0x0055d0ce to 0x0055e006) pass the id of the player whose maintenance runs, the player's own, and nothing before them keeps the barbarians out"),
    ("player_anarchy_length", "s0", |v| v == 0, "its one call (0x0055ce89) passes the id of the player that starts a revolution (player_start_revolution, 0x0055ce50), which checks only the transition government, not the barbarians"),
    ("diplomacy_form_print_message", "s1", |v| v > 0, "diplomacy_form_reset_our_message_choices passes message 0x43 the id of the other's city that the player's units stand beside (0x00516665), any city's"),
    ("diplomacy_form_key", "s0", |v| [0x41, 0x48, 0x60, 0x61, 0x68, 0x6e].contains(&v), "window_character passes on each character the player types, with the key pressed last (0x00608970, to window_key_down's call of slot 0x8c); the sessions press only Return and Escape on the screen"),
    ("diplomacy_form_right_click", "s0", |v| (0..1024).contains(&v), "window_route_right_up (0x00608c50) passes on the mouse's place on the 1024 by 768 screen, anywhere in the window that held the button, through window_right_up to slot 0x80"),
    ("diplomacy_form_right_click", "s1", |v| (0..768).contains(&v), "window_route_right_up (0x00608c50) passes on the mouse's place on the 1024 by 768 screen, anywhere in the window that held the button, through window_right_up to slot 0x80"),
    ("diplomacy_form_route_key", "g:voice_ready", |v| v == 1, "a network game's voice chat up, which its start sets once the voice client has connected (0x0049c454)"),
    ("diplomacy_form_route_key", "g:voice_client", |v| v != 0, "a network game's voice chat's client, which its start makes (0x0049c2d6) before it sets voice_ready"),
    ("voice_transmit_to", "g:voice_ready", |v| v == 1, "a network game's voice chat up, which its start sets once the voice client has connected (0x0049c454)"),
    ("voice_transmit_to", "g:voice_client", |v| v != 0, "a network game's voice chat's client, which its start makes (0x0049c2d6) before it sets voice_ready"),
    ("voice_transmit_to", "s0", |v| v != 0, "the id in the network session of the other party's record (0x005072b9), none in a single-player game"),
    ("diplomacy_form_print_ai_message", "s0", |v| v == 0, "0x0051876a and 0x00518a52 pass the message the diplomacy form keeps at 0x1390, and 0x005177fe one computed before its block, which nothing shown keeps from 0; its constant calls push 21, 24, 25 and 41"),
    ("civilopedia_link", "s1", |v| v == 0, "37 of its 71 calls push constants 4 to 13 and many building_civilopedia_kind's 5, 10 or 11 (0x004c9860) or 0x004c9820's 1 to 3, but others push a kind computed before their blocks (0x004b88b2, 0x0050bb2e, 0x0052a19a, 0x0052b556, 0x005a47f7 and more), which nothing shown keeps from 0"),
    ("eh_vector_constructor_iterator", "s2", |v| v == 0, "the FLC player's setup (0x005f7b60) constructs an array of as many as its FLC header's word at 0x60 says, a file's, with no check of 0"),
    ("eh_vector_destructor_iterator", "s2", |v| v == 0, "an array's count kept before it, 0 for one the FLC player's setup made of an FLC header's word of 0 (0x005f7b60)"),
    ("fread", "s2", |v| v == 0, "0x00493300's calls (0x004933dc, 0x00493552, 0x0049367e) read a whole file, as many bytes as _filelength gives, 0 for an empty one"),
    ("_fread_lk", "s2", |v| v == 0, "fread's elements, which it passes on (0x0064b3fb)"),
    ("trade_net_connected", "s0", |v| v == 0, "the calls at 0x0045daae and 0x0055eaba pass a player's capital as the first, 0 where the capital's slot of the city list is empty, which nothing checks before the call"),
    ("trade_net_connected", "s1", |v| v == 0, "city_reaches_capital (0x004addc0) and the calls at 0x0045daae and 0x0055eaba pass a capital, 0 where its slot of the city list is empty, which nothing checks before the call"),
    ("name_list_sort", "s0", |v| v == 0, "the call at 0x004ec064 pushes 0"),
    ("prefs_read_int", "s1", |v| v == 0xffffffff, "the call at 0x00586f58 pushes -1"),
    ("save_game", "s2", |v| v != 0, "a network game's save passes the GUID of its caller's structure (0x0046fc5b)"),
    ("decompress_file", "s1", |v| v != 0, "the multiplayer transfers decompress MPSave.tmp, MPRules.tmp and MPScenario.tmp to their own names (0x00493357, 0x004934dd, 0x00493604)"),
    ("compress_file", "s1", |v| v != 0, "the multiplayer transfers compress the files they decompressed again, to the names 0x00685280, 0x00685284 and 0x00685288 point to (0x00493368, 0x004934ee, 0x00493615); save_game passes none (0x00591dbf)"),
    ("load_game_dialog", "s0", |v| v != 0, "a network game's loads pass a path: the session's saves' names (0x00478f52, 0x00493ac8), one a player sent (0x00491209), and the host's empty buffer, which it chooses a file into (0x004852a6); the main menu's and the main screen's keys' pass none (0x0054fc9f, 0x004e1566, 0x004e2a9d)"),
    ("save_file_dialog", "s1", |v| v == 0xfe, "the network game's save passes its buffer's 0xfe (0x00473062), save_game_dialog its 0x100 (0x00592c74)"),
    ("save_game_dialog", "g:turn_waiting", |v| v == 0, "Ctrl+S (0x004e1b1e) and the map's M key (game_menu_show, 0x0056c955) test only a PBEM game before the call (0x004e1b11), and the main screen takes keys while the turn runs, as its status panel takes clicks (main_gui_click_status_panel's); the PBEM turn's end calls it too (0x004f5e93)"),
    ("scenario_run", "g:text_labels", |v| v != 0, "the table that the start-up's labels_load (0x005506a0, under scenario_start_up, 0x004c8da0, a stub here) loads before the run reads labels, and text_labels_free frees at its end (civ3/game/scenario_life.cpp); the game enters the run with none"),
    ("win_main", "g:jgl", |v| v != 0, "the jgl object that engine_start (0x00620310, a stub here) loads before WinMain calls its slots (civ3/game/win_main.cpp); the game enters with none"),
    ("win_main", "g:sound_initialized", |v| v != 0, "what sound_open_device (0x005f9c50, a stub here) sets before WinMain's end calls sound_shutdown (0x0056c508); the game enters with 0"),
    ("sound_shutdown", "g:sound_initialized", |v| v == 0, "WinMain's end calls it (0x0056c508) whether or not the sound opened: not with conquests.ini's NoSound (0x0056c483 skips sound_open_device; civ3/game/win_main.cpp), nor where sound_open_device fails and closes the library (civ3/engine/audio.cpp, close_library)"),
    ("engine_ui_shutdown", "g:jgl", |v| v == 0, "the campaign record's static constructor (0x004a8450, run by the C runtime's initializers before WinMain loads jgl) resolves Text\\labels.txt with fatal set (campaign_record_construct; scenario_resolve, civ3/game/paths.cpp), whose missing file calls error_message (0x005cdac0), and its exit calls engine_shutdown (0x0056c540) with no jgl"),
    ("text_sprites_release", "g:jgl", |v| v == 0, "the campaign record's static constructor (0x004a8450, run by the C runtime's initializers before WinMain loads jgl) resolves Text\\labels.txt with fatal set (campaign_record_construct; scenario_resolve, civ3/game/paths.cpp), whose missing file calls error_message (0x005cdac0), and its exit calls engine_shutdown (0x0056c540) with no jgl"),
    ("engine_release_jgl", "g:jgl_module", |v| v == 0, "the campaign record's static constructor (0x004a8450, run by the C runtime's initializers before WinMain loads jgl) resolves Text\\labels.txt with fatal set (campaign_record_construct; scenario_resolve, civ3/game/paths.cpp), whose missing file calls error_message (0x005cdac0), and its exit calls engine_shutdown (0x0056c540) with no jgl"),
    ("engine_release_jgl", "g:jgl", |v| v == 0, "engine_load_jgl releases the module it opened where GetGraphsyObjectPtr is missing or gives none (0x006343fa, 0x0063440b; civ3/engine/startup.cpp), before it or engine_start writes jgl (0x00634410, 0x0062032a): the loader's 0, as WinMain's one call of engine_start (0x0056c31a) is its one load"),
    ("ui_styles_init", "g:control_metrics+0xc", |v| v == 0, "title_load_art returns before it sets the controls' metrics where the popups' background does not read (0x0054b208; civ3/ui/front_end.cpp), and the start runs it (startup_load_art, 0x005508a4) before fonts_init's ui_styles_init (0x005508a9)"),
    ("main_menu_pick", "g:title_button_sprites+0x1c", |v| v == 0, TITLE_WHY),
    ("main_menu_draw", "g:title_button_sprites+0x1c", |v| v == 0, TITLE_WHY),
    ("main_menu_choose", "g:title_button_sprites+0x1c", |v| v == 0, TITLE_WHY),
    ("player_setup_screen_run", "s3", |v| (v & 0xff) == 1, "game_set_up passes whether its mode is a new game's (0x0054e52c), which the main menu's new game asks (civ3/ui/front_end.cpp, main_menu_new_game's mode 0)"),
    ("player_setup_list_civs", "s0", |v| (v & 0xff) == 1, "player_setup_load_art passes its own flag (0x00581dcb), the run's of a new game (0x005816fb, from game_set_up's 0x0054e52c)"),
    ("tutorial_set_on", "s0", |v| (v & 0xff) == 1, "the preferences' tutorial check box passes its state, 1 where it is checked (0x005883b8; civ3/game/audio_policy.cpp); the main menu passes 0 (0x0054fb09), as the load does (civ3/game/save_body.cpp)"),
    ("main_menu_draw", "g:title_background_sprite+0x18", |v| v == 0, TITLE_WHY),
    ("main_menu_draw", "g:title_background_sprite+0x1c", |v| v == 0, TITLE_WHY),
    ("scenario_pane_top_destroy", "g:scenario_statics_destroyed", |v| (v & 0xff) == 0x80, EXIT_AGAIN_WHY),
    ("scenario_pane_right_destroy", "g:scenario_statics_destroyed", |v| (v & 0xff) == 0xc0, EXIT_AGAIN_WHY),
    ("scenario_list_bic_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x20, EXIT_AGAIN_WHY),
    ("scenario_icon_file_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x30, EXIT_AGAIN_WHY),
    ("scenario_icon_bix_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x38, EXIT_AGAIN_WHY),
    ("scenario_icon_bic_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x3c, EXIT_AGAIN_WHY),
    ("scenario_pane_top_right_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x3e, EXIT_AGAIN_WHY),
    ("scenario_pane_top_left_destroy", "g:scenario_statics_destroyed_2", |v| (v & 0xff) == 0x3f, EXIT_AGAIN_WHY),
    ("scenario_list_biq_destroy", "g:scenario_lists_destroyed", |v| (v & 0xff) == 0x2, EXIT_AGAIN_WHY),
    ("scenario_list_bix_destroy", "g:scenario_lists_destroyed", |v| (v & 0xff) == 0x3, EXIT_AGAIN_WHY),
    ("city_improvement_beats", "s0", |v| (0..=0x0078_7878).contains(&v), "the AI's production choice asks it of each improvement of flag 0x2000 that it values (civ3/game/ai_production.cpp, the improvement's worth, whose callers walk the BLDG records from 0); a record's flags are the file's, which the reader does not check, so any record can have it: a BLDG record's index, below their count, whose array of 0x110 bytes each the reader allocates, so below 2^31 / 0x110 in the game's 2 GB"),
    ("city_improvement_beats", "s1", |v| (0..=0x7fff_ffff).contains(&v), "the best production so far, 0 at first, else a BLDG record's production (civ3/game/ai_production.cpp, best_production), which the reader takes from the file unchecked"),
    ("unit_ai_work_order", "s0", |v| v == 0x12 || v == 0x14, "ai_work asks for a railroad's work (0x12, worker action bit 3) and an irrigation's or terrain change's (0x14, bits 6 to 8 and 10) after the searches before found none (civ3/game/ai_units.cpp, ai_work)"),
    ("player_ai_offer_peace", "s3", |v| v == 0, "the diplomacy screen's demand of peace passes 0 (civ3/ui/diplomacy_click.cpp, say_demand_peace), as does a player's turn in a network game (civ3/game/player_turn.cpp, not_multiplayer)"),
    ("player_ai_adjust_value", "s3", |v| v == 0, "in a network game player_ai_propose passes its proposals the by-attitude flag 0 (civ3/game/ai_diplomacy.cpp, offline(): is_multiplayer), which they pass on (markup)"),
    ("unit_has_escorter", "s0", |v| (0..=209_715_199).contains(&v), "the id of the unit that joined the escortee (unit_ai_seek_escortee passes the seeker's, 0x0044f00c; civ3/game/ai_units.cpp): a slot of the unit list, which starts with 100 and id_list_grow (0x004c22c0) doubles, so below 100 * 2^21 in the game's 2 GB (limits.toml's g:unit_list+0x10)"),
    ("tile_is_landmass_city", "s0", |v| (1..=31).contains(&v), "unit_ai_offence passes its unit's owner (civ3/game/ai_units.cpp), any of the players 1 to 31 that the AI plays; the barbarians' units move by unit_ai_barbarian"),
    ("unit_ai_find_carrier", "s0", |v| (0..=361).contains(&v), "the unit's own x (unit_ai_offence and unit_ai_defence pass it, civ3/game/ai_units.cpp), below the map's width, which the new game's setup clamps to 16..362 (game_set_up, 0x0054e140); a scenario's WMAP reader (world_map_read, 0x005f41b0) takes it from the file unchecked, the bound limits.toml's units[]|x already rests on"),
    ("unit_ai_find_carrier", "s1", |v| (0..=361).contains(&v), "the unit's own y, below the map's height, bounded as its x (limits.toml's units[]|y)"),
    ("main_screen_wheel", "s0", wheel_delta, WHEEL_WHY),
    ("main_screen_wheel", "s1", window_local, WHEEL_AT_WHY),
    ("main_screen_wheel", "s2", window_local, WHEEL_AT_WHY),
    ("right_click_menu_wheel", "s0", wheel_delta, WHEEL_WHY),
    ("right_click_menu_wheel", "s1", window_local, WHEEL_AT_WHY),
    ("right_click_menu_wheel", "s2", window_local, WHEEL_AT_WHY),
    ("popup_choices_slot_64", "s0", wheel_delta, WHEEL_WHY),
    ("popup_choices_slot_64", "s1", window_local, WHEEL_AT_WHY),
    ("popup_choices_slot_64", "s2", window_local, WHEEL_AT_WHY),
    ("popup_choices_wheel", "s0", wheel_delta, "the wheel's turn that popup_choices_slot_64, its one caller, passes on (civ3/ui/popup_choices_dispatch.cpp): WM_MOUSEWHEEL's delta from engine_sink_wheel (0x006303c0), the wheel's notches times 120 (on_wheel, hle/src/user32.cpp), never 0"),
    ("popup_choices_wheel", "s1", window_local, "the window-local pointer position that popup_choices_slot_64, its one caller, passes on (civ3/ui/popup_choices_dispatch.cpp): engine_sink_wheel's (0x006303c0), the pointer's screen position less the window's origin (window_at_pointer, 0x00609110), unclipped, in a mouse message's 16-bit signed words"),
    ("popup_choices_wheel", "s2", window_local, "the window-local pointer position that popup_choices_slot_64, its one caller, passes on (civ3/ui/popup_choices_dispatch.cpp): engine_sink_wheel's (0x006303c0), the pointer's screen position less the window's origin (window_at_pointer, 0x00609110), unclipped, in a mouse message's 16-bit signed words"),
    ("main_screen_clean_map_popup", "g:clean_map", any, CLEAN_MAP_WHY),
    ("main_screen_clean_map_popup", "g:clean_map_bits", any, CLEAN_MAP_WHY),
    ("main_screen_toggle_clean_map", "g:clean_map", any, CLEAN_MAP_WHY),
    ("main_screen_toggle_clean_map", "g:clean_map_bits", any, CLEAN_MAP_WHY),
    ("main_screen_mode_cursor", "s0", |v| [3, 0xe, 0xf].contains(&v), "the cursor of the mode entered: main_screen_job_to_tile (0x004e2c30) passes 2, 3 and 0xe for a road, a railroad and a colony to a tile, main_screen_auto_bombard (0x004d9620) 0xf, main_screen_select_unit (0x004dba70) and main_screen_right_up (0x004eb480) 0"),
    ("main_screen_mode_cursor", "s1", |v| (0..=31).contains(&v), "the cursor's hot spot's x, which its callers take from cursor_hot_x: cursors_load_art (civ3/ui/control_art.cpp) sets each from the last mark of its 32 pixels in the cursors' picture, 0 to 31, or 0 without one"),
    ("main_screen_mode_cursor", "s2", |v| (0..=31).contains(&v), "the cursor's hot spot's y, which its callers take from cursor_hot_y: cursors_load_art (civ3/ui/control_art.cpp) sets each from the last mark of its 32 pixels in the cursors' picture, 0 to 31, or 0 without one"),
    ("main_screen_unit_target", "s3", |v| [0x12, 0x13].contains(&v), "the target's kind: main_screen_perform_action (0x004e6db0) passes 0x11, 0x12 and 0x13 for its modes 2, 3 and 14 (civ3/ui/main_screen.cpp)"),
    ("main_screen_job_to_tile", "s1", |v| [0x12, 0x13].contains(&v), "the job's mode: main_screen_road_to_tile (0x004d97b0) passes 0x11, main_screen_railroad_to_tile (0x004d97e0) 0x12 and main_screen_issue_command (0x004daa70) 0x13 for a colony elsewhere (command 0x40000004)"),
    ("main_screen_join", "s3", |v| v == 1, "the join's Ctrl: main_screen_perform_action (0x004e6db0) passes the screen's joining_ctrl, which main_screen_key_down (0x004e05f0) sets to whether Ctrl was held with the join's key (civ3/ui/main_screen.cpp)"),
    ("military_advisor_taken_unit", "s1", |v| v == 1 || v == 2, "the captured units' column: military_advisor_panels_hit (0x00575ae0) passes 0, 1 or 2 by which of the panel's three columns of icons was clicked"),
    ("military_advisor_lost_unit", "s1", |v| v == 0, "the lost units' column: military_advisor_panels_hit (0x00575ae0) passes 0 or 1 by which of the panel's two columns of icons was clicked"),
    ("main_screen_fortify_all", "s0", |v| signed(v) >= 0, "a unit's id: main_screen_open_right_click_menu (0x004e8850) passes the id of the right-clicked tile's unit (civ3/ui/main_screen.cpp, its Fortify All), any unit's slot in the unit list"),
    ("main_screen_disorder_report", "s1", |v| v == 0, "its deferral: main_screen_open_right_click_menu (0x004e8850) passes 0 for a city's disorder item, city_disorder (0x004bdff0) 1"),
    ("main_screen_name_unit", "s1", |v| v == 1, "whether the unit is a leader: unit_score_kill (0x005bef00) passes 1 for the great leader a victory makes outside a network game (civ3/game/combat_credit.cpp), main_screen_rename_unit (0x004d9c40) 0"),
    ("player_setup_right_down", "s0", window_local, MOUSE_AT_WHY),
    ("player_setup_right_down", "s1", window_local, MOUSE_AT_WHY),
    ("player_setup_right_down", "g:scenario_leaders", |v| v != 0, SCENARIO_LEADERS_WHY),
    ("player_setup_name_leader", "g:scenario_leaders", |v| v != 0, SCENARIO_LEADERS_WHY),
    ("player_setup_key_down", "g:scenario_leaders", |v| v != 0, SCENARIO_LEADERS_WHY),
    ("player_setup_picker_open", "g:scenario_leaders", |v| v != 0, SCENARIO_LEADERS_WHY),
    ("player_setup_picker_chosen", "g:scenario_leaders", |v| v != 0, SCENARIO_LEADERS_WHY),
    ("player_setup_key_down", "s0", any, KEY_CHARACTER_WHY),
    ("player_setup_key_down", "s1", |v| v & !0x700ff == 0, KEY_CODE_WHY),
    ("game_menu_key", "s0", any, KEY_CHARACTER_WHY),
    ("game_menu_key", "s1", |v| v & !0x700ff == 0, KEY_CODE_WHY),
    ("main_screen_load_game", "g:start_pending", |v| v == 1, "the Load dialog's load sets it to strcmp's sign of the saved game's search folder against the one before (0x005932a5; civ3/game/save_dialogs.cpp), 1 where the new folder sorts after; nothing else sets it but the network game's clearing (0x005932bb), so a load later cancelled leaves it set"),
    ("wonder_movie_click", "s0", window_local, MOUSE_AT_WHY),
    ("wonder_movie_click", "s1", window_local, MOUSE_AT_WHY),
    ("wonder_movie_mouse_move", "s0", window_local, MOUSE_AT_WHY),
    ("wonder_movie_mouse_move", "s1", window_local, MOUSE_AT_WHY),
    ("tutorial_unit_type_needing", "s0", |v| signed(v) >= 0, "a resource: tutorial_unit_lessons (0x005b0da0) passes what tutorial_strategic_resource_near (0x005b1e90) found, the resource of a tile near the unit, any of the scenario's GOOD records but -1, for which it does not call"),
    ("tutorial_draw_pointer", "s0", any, "the pointer's start: the middle of the tutorial popup's bottom edge (0x005b1ba0), placed where its script entry's #x and #y ask (civ3/ui/popup_script.cpp, popup_set_position: the file's number unchecked; civ3/ui/popup.cpp, the placing, which takes a negative one from the screen's far edge)"),
    ("tutorial_draw_pointer", "s1", any, "the pointer's start: the middle of the tutorial popup's bottom edge (0x005b1ba0), placed where its script entry's #x and #y ask (civ3/ui/popup_script.cpp, popup_set_position: the file's number unchecked; civ3/ui/popup.cpp, the placing, which takes a negative one from the screen's far edge)"),
    ("tutorial_draw_pointer", "s2", any, "the pointer's end, in a box of the city screen (0x005b1ba0), which its layout places from half the screen's size less half its background's, the art's picture's (civ3/ui/city_form.cpp: left and top), so before the screen's edge where the picture is larger than the screen"),
    ("tutorial_draw_pointer", "s3", any, "the pointer's end, in a box of the city screen (0x005b1ba0), which its layout places from half the screen's size less half its background's, the art's picture's (civ3/ui/city_form.cpp: left and top), so before the screen's edge where the picture is larger than the screen"),
    ("city_queue_add", "s0", |v| v == 2, "a network game's message: its handler 0x00478b80, which only the messages' dispatch 0x0046f8b0 calls, passes the message's fields at 0x3c and 0x34"),
    ("city_queue_add", "s2", any, "-1 from the spaceship screen's Enqueue (civ3/ui/advisor_spaceship.cpp); else a network game's message: its handler 0x00478b80, which only the messages' dispatch 0x0046f8b0 calls, passes the message's fields at 0x3c and 0x34"),
    ("date_haab", "s1", |v| (0..=12).contains(&v), "a month's date's month + 1, which date_format passes (civ3/game/dates.cpp, mayan_date), 0 for a year's"),
    ("date_haab", "s2", |v| v != 0, DATE_YEAR_WHY),
    ("date_tzolkin", "s1", |v| (0..=12).contains(&v), "a month's date's month + 1, which date_format passes (civ3/game/dates.cpp, mayan_date), 0 for a year's"),
    ("date_tzolkin", "s2", |v| v != 0, DATE_YEAR_WHY),
    ("date_month_days", "s0", |v| (0..=12).contains(&v), "date_format passes a month's date's month + 1, date_haab and date_tzolkin month - 1 where it is 0 to 10 (civ3/game/dates.cpp)"),
    ("main_screen_group_move", "s1", |v| v == 1, "the main GUI's second group button, of the units like the unit (civ3/ui/main_gui.cpp, main_gui_button_press: like ? 1 : 0)"),
    ("main_screen_join_air", "s3", |v| v == 1, "the joining's Ctrl: 1 from the second group button through main_screen_group_move (civ3/ui/main_screen_cycle_keys.cpp) or from j with Ctrl (civ3/ui/main_screen.cpp)"),
    ("main_screen_other_unit", "s1", |v| v == 0, "a double click on a foreign unit (civ3/ui/main_screen_mouse.cpp, main_screen_left_double_click) passes 0"),
    ("main_screen_wake_all", "s0", |v| signed(v) >= 0, "the id of the tile menu's unit (civ3/ui/main_screen.cpp, main_screen_open_right_click_menu), any unit's in the list"),
    ("main_screen_wake_transported", "s0", |v| signed(v) >= 0, "the id of the tile menu's unit (civ3/ui/main_screen.cpp, main_screen_open_right_click_menu), any unit's in the list"),
    ("main_screen_hold_timer", "s1", |v| (0..65522).contains(&v), "the held tile's index, which main_screen_left_down packs for the timer (civ3/ui/main_screen_mouse.cpp: pack, tile_index), half the map's width times y plus half x: any tile of a map of at most 362 by 362 (the new game's clamp of the size, limits.toml)"),
    ("main_gui_right_up", "s0", window_local, MOUSE_AT_WHY),
    ("main_gui_right_up", "s1", window_local, MOUSE_AT_WHY),
    ("radio_list_slot_70", "s0", window_local, MOUSE_AT_WHY),
    ("radio_list_slot_70", "s1", window_local, MOUSE_AT_WHY),
    ("check_box_chosen", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("check_box_chosen", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("popup_choices_chosen", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("popup_choices_chosen", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("popup_choices_slot_98", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("popup_choices_slot_98", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("radio_list_chosen", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("radio_list_chosen", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("radio_list_slot_98", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("radio_list_slot_98", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to"),
    ("colony_place", "s0", |v| signed(v) >= 0, "the colony's id, the slot the colony list's insert gives it (civ3/game/map_buildings.cpp, add_colony), any free id of the list"),
    ("colony_place", "s3", |v| (1..=31).contains(&v), "the colony's owner, the player that builds it: a Worker's owner (civ3/game/unit_orders.cpp, player_add_colony with the unit's owner) or a scenario's colony record's player (civ3/game/map_scenario.cpp, place_scenario_colony), any player but the barbarians"),
    ("colony_place", "s4", any, "add_colony's recompute, which player_add_colony passes on: 1 from a Worker's colony (civ3/game/unit_orders.cpp), 0 from a scenario's colony record (civ3/game/map_scenario.cpp, place_scenario_colony: improvement 0, as Conquests' 3 Fall of Rome has)"),
    ("player_add_colony", "s3", any, "the recompute flag: 1 from a Worker's colony (civ3/game/unit_orders.cpp), 0 from a scenario's colony record (civ3/game/map_scenario.cpp, place_scenario_colony: improvement 0, as Conquests' 3 Fall of Rome has)"),
    ("game_popup_show_civilopedia_entry", "s0", |v| (0..40).contains(&v), "the link's index among the links of the text the popup's surface drew (civ3/engine/window_routing.cpp, window_route_left_down: the region map's hit), below the surface's 0x28 link slots (civ3/include/civ3/engine/pcx.h, link_targets)"),
    ("game_popup_show_civilopedia_entry", "s1", |v| v != 0xffff_ffff, "the link's target, any entry's number but -1, which goes to slot 0x164 instead (civ3/engine/window_routing.cpp, window_route_left_down)"),
    ("culture_add", "s0", any, "the sacrifice's culture (civ3/game/unit_life.cpp, sacrifice: sacrifice_culture's worth), its unit type's cost times the rules' sacrifice_culture_rate over ten, both read from the scenario's file unchecked"),
    ("list_box_chosen", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to (list_box_slot_98, civ3/ui/list_box_form.cpp; the drop list's and the city screen's lists pass their own slot's position on, civ3/ui/drop_list.cpp and civ3/ui/city_form_life.cpp)"),
    ("list_box_chosen", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to (list_box_slot_98, civ3/ui/list_box_form.cpp; the drop list's and the city screen's lists pass their own slot's position on, civ3/ui/drop_list.cpp and civ3/ui/city_form_life.cpp)"),
    ("list_box_slot_98", "s0", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to (list_box_slot_98, civ3/ui/list_box_form.cpp; the drop list's and the city screen's lists pass their own slot's position on, civ3/ui/drop_list.cpp and civ3/ui/city_form_life.cpp)"),
    ("list_box_slot_98", "s1", window_local, "a left double click's window-local pointer position: window_left_double_click (civ3/engine/window_input.cpp) passes the window's slot 0x98 the pointer's place in the window, in the 16-bit signed words of the mouse message; the function is that slot or what it dispatches to (list_box_slot_98, civ3/ui/list_box_form.cpp; the drop list's and the city screen's lists pass their own slot's position on, civ3/ui/drop_list.cpp and civ3/ui/city_form_life.cpp)"),
    ("file_window_ok", "s0", |v| v <= 2, "the chosen row's id, which list_box_chosen passes its parent's slot 0x10c (civ3/ui/list_box_form.cpp: list_box_selected_id): the file browser's rows have the ids 0 (a folder), 1 (a file) and 2 (the folder above) (civ3/ui/file_browser.cpp, the rows' fill), and an empty list gives 0 (civ3/ui/name_list.cpp, name_list_cursor_id)"),
    ("file_browser_ok", "s0", |v| v <= 2, "the chosen row's id, which list_box_chosen passes its parent's slot 0x10c (civ3/ui/list_box_form.cpp: list_box_selected_id): the file browser's rows have the ids 0 (a folder), 1 (a file) and 2 (the folder above) (civ3/ui/file_browser.cpp, the rows' fill), and an empty list gives 0 (civ3/ui/name_list.cpp, name_list_cursor_id); file_window_ok passes it on (civ3/ui/file_window.cpp)"),
    ("game_popup_open_civilopedia", "s0", |v| (0..40).contains(&v), "the link's index among the links of the text the popup's surface drew (civ3/engine/window_routing.cpp, window_route_left_down: the region map's hit), below the surface's 0x28 link slots (civ3/include/civ3/engine/pcx.h, link_names)"),
    ("picker_popup_chosen", "s0", window_local, "a left button's release in the picker's list, window-local in the 16-bit signed words of the mouse message: window_left_up (civ3/engine/window_input.cpp) passes the list box its slot 0x74's position, and list_box_parent_slot_74 (civ3/ui/list_box_form.cpp) passes it on to the box's parent, the picker's popup"),
    ("picker_popup_chosen", "s1", window_local, "a left button's release in the picker's list, window-local in the 16-bit signed words of the mouse message: window_left_up (civ3/engine/window_input.cpp) passes the list box its slot 0x74's position, and list_box_parent_slot_74 (civ3/ui/list_box_form.cpp) passes it on to the box's parent, the picker's popup"),
    ("picker_show_civilopedia", "s0", |v| signed(v) >= -1, "the picker's chosen row's id (civ3/ui/picker.cpp, the field's click: p.chosen()), which the pickers of this vtable give their rows from the Civilopedia's links of techs, units and improvements (civ3/game/player_research.cpp and civ3/ui/city_production_menu.cpp: picker_add with civilopedia_link): an entry's index, as many as the rules' Civilopedia has, or -1 for an object without an entry (civ3/ui/civilopedia.cpp, civilopedia_find)"),
    ("scenario_screen_select", "s0", |v| signed(v) >= 0, "the chosen row's id, which list_box_chosen passes its parent's slot 0x10c (civ3/ui/list_box_form.cpp: list_box_selected_id): the scenario lists number their files from 0 as the folders' searches find them (civ3/game/scenario_list.cpp, list_files), as many as the folders hold, and an empty list gives 0 (civ3/ui/name_list.cpp, name_list_cursor_id)"),
    ("era_splash_answer", "s0", |v| v == 0, "the first choice's id, \"What's the big picture?\" (civ3/ui/era_splash.cpp: choice_list_add with 0); the second's is 1"),
];

/// The entries of a function's input, of core's and of the modules'.
pub fn arg(reg: &Registry, function: &str, input: &str) -> Vec<(Test, &'static str)> {
    let mine = ARGS.iter().filter(|a| a.0 == function && a.1 == input).map(|a| (a.2, a.3));
    let theirs = reg.modules.iter().flat_map(|m| m.reached_args.iter()).filter(|a| a.function == function && a.input == input).map(|a| (a.test, a.why));
    mine.chain(theirs).collect()
}
