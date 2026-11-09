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
        "g:game+0x28" => "the debug mode's bits (game.h's debug_bits; city_founding.cpp, combat_units.cpp)",
        "g:save_major" => "an older save's format, which the load reads (civ3/game/city.cpp, player.cpp: the save version's checks)",
        "g:save_minor" => "an older save's format, which the load reads (civ3/game/city.cpp, player.cpp: the save version's checks)",
        "g:scenario_old_format" => "a scenario of an older format (PTW's, the original's), which the BIC reader takes (civ3/game/biq/scenario_file.cpp, a version below 12.03; biq/terrain.cpp, 12 TERR records)",
        "g:popups_off" => "the diplomacy form's open byte (the form at 0x00a35200, +0xea7), which its opening sets (0x0050722e, 0x0050b451) and its close clears (0x005056c4, 0x00505daa): a tech, an era or a government that a deal gives while the form is open",
        "g:mp_diplomacy_busy" => "player 11's byte of the per-player flags at 0x0074d092, which a click on the screen player's box toggles (0x00555e18, indexed by screen_player) in a game of 12 players or more",
        "g:conquests_scenario_list_made" => "Conquests!' search's list, made at the search's first call: the Campaigns screen's draw (0x004aa390) searches again at each draw, through 0x004aaa70",
        _ => return None,
    })
}

pub type Test = fn(i64) -> bool;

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

/// One function's arguments of which some values are of games that the real
/// games' sessions do not play: which values, and the caller that passes them.
const ARGS: &[(&str, &str, Test, &str)] = &[
    ("text_param_int", "s0", |v| v == 0xe, "main-screen text passes literal integer parameter slot 14 at 0x00491f53/0x00491f55; the setter permits slots 0..19, and the complete caller audit uses only 0..14"),
    ("text_param_int", "s1", |v| 0 <= v && v <= M32, "0x00461af3..0x00461afc passes scenario_forest_shields straight from the BIQ rule; biq_rules_read reads this signed 32-bit field without a clamp"),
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
    ("game_city_site_ok", "s4", |v| v != 0, "the city-site advice passes its 11-word details buffer (civ3/game/ai_city_sites.cpp)"),
    ("main_gui_click_status_panel", "g:main_screen_unit", |v| v == 0, "the main screen has no selected unit after deselection (civ3/ui/main_gui.cpp)"),
    ("main_gui_click_status_panel", "g:turn_waiting", |v| v == 0, "the status panel is also clickable while the turn runs (civ3/ui/main_gui.cpp)"),
    ("startup_init", "g:text_labels", |v| v != 0, "the table that labels_load (0x005506a0, a stub here) loads before startup_init reads OK's and Cancel's labels from it (civ3/game/install.cpp); the game enters with none"),
    ("government_unit_support", "s2", |v| v == 0, "its calls pass a local's address for one output and 0 for the other, which output varies by call (0x0055d0ce, 0x0055d341)"),
    ("government_unit_support", "s3", |v| v != 0, "its calls pass a local's address for one output and 0 for the other, which output varies by call (0x0055d0ce, 0x0055d341)"),
    ("player_war_target_value", "g:unknown_009e5ce4", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
    ("player_ai_choose_war", "g:unknown_009e5ce4", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
    ("player_alliance_value", "g:unknown_009e5ce4", |v| v == 0x7fffffff, "what find_nearest_city (0x0056d040) leaves where it found no city, which it sets first"),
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
    ("diplomacy_form_print_ai_message", "s0", |v| v == 0, "0x0051876a and 0x00518a52 pass the message the diplomacy form keeps at 0x1390, and 0x005177fe one computed before its block, which nothing shown keeps from 0; its constant calls push 21, 24, 25 and 41"),
    ("civilopedia_link", "s1", |v| v == 0, "37 of its 71 calls push constants 4 to 13 and many building_text_kind's 5, 10 or 11 (0x004c9860) or 0x004c9820's 1 to 3, but others push a kind computed before their blocks (0x004b88b2, 0x0050bb2e, 0x0052a19a, 0x0052b556, 0x005a47f7 and more), which nothing shown keeps from 0"),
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
];

/// The entries of a function's input, of core's and of the modules'.
pub fn arg(reg: &Registry, function: &str, input: &str) -> Vec<(Test, &'static str)> {
    let mine = ARGS.iter().filter(|a| a.0 == function && a.1 == input).map(|a| (a.2, a.3));
    let theirs = reg.modules.iter().flat_map(|m| m.reached_args.iter()).filter(|a| a.function == function && a.input == input).map(|a| (a.test, a.why));
    mine.chain(theirs).collect()
}
