//! Constants and small helpers of test modules that the core's stubs use, each under
//! its module's name: core's stubs come below the module crates, which take them from
//! here.

use std::sync::LazyLock;

use civ3_gen::harness::DATA;

fn lines(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}

pub mod city_queries {
    pub const PLAYERS: i64 = 4;
}

pub mod city_turn {
    use super::DATA;
    pub const SPAWNED_UNIT: i64 = DATA + 0x78;
    pub const POPUP_FORM: i64 = DATA + 0x7C;
    // The city that the stub of the nearest city gives where its result's bit 0 is
    // clear (a razing's, unit_move.rs).
    pub const NEAREST_CITY: i64 = DATA + 0x90;
    // 1 where the stub of a tile's occupier gives none (-1) whatever its result (a
    // new start's tiles with no one around, unit_move.rs).
    pub const NO_OCCUPIERS: i64 = DATA + 0x94;
    // The cities that the AI's choices of a city to spread propaganda in or to
    // sabotage pick from (their stubs): a count, then each city the list has, its id
    // and its owner.
    pub const SPY_CITIES: i64 = DATA + 0x9C;
    // The imports that the stub of whether a player can import a resource allows,
    // where IMPORTS_MARK_AT holds IMPORTS_MARK (the negotiations' world).
    pub const IMPORTS_LEFT: i64 = DATA + 0x10C;
    pub const IMPORTS_MARK_AT: i64 = DATA + 0x110;
    pub const IMPORTS_MARK: i64 = 0x494D5054;
}

pub mod drawing {
    use crate::answers;
    use crate::guest::{g, Guest};

    /// The sprite's constructor, of drawing.rs's stubs: the flc, text and pcx tests reach it,
    /// and need nothing else of that module.
    pub fn sprite_construct() -> Guest {
        let mut body = vec!["mov dword ptr [ecx], {sprite_vtable}".to_owned()];
        body.extend((4..0x28).step_by(4).map(|off| format!("mov dword ptr [ecx+{off}], 0")));
        body.push("mov eax, ecx".to_owned());
        body.push("ret".to_owned());
        g(0, body).this().game().returns(answers::this(""))
    }
}

pub mod file_browser {
    // The longest folder the browser moves to (civ3/ui/file_browser.cpp's).
    pub const FOLDER_MAX: i64 = 0x102;
}

pub mod file_dialog {
    use super::{lines, DATA};
    // Where the stubs and the platform's definition find the answer: a pointer to its
    // path, or 0 for a dialog cancelled.
    pub const DIALOG_ANSWER: i64 = DATA + 0x88;

    /// GetSaveFileNameA(ofn) and GetOpenFileNameA(ofn) as the answer has it: 0, or the
    /// path in lpstrFile, the part after its last '\\' in lpstrFileTitle, and 1. Not
    /// logged: hand-written code asks the platform.
    pub fn stub() -> Vec<String> {
        lines(&[
            &format!("mov eax, dword ptr [{DIALOG_ANSWER:#x}]"), "test eax, eax", "jz 9f", "push esi", "push edi",
            "mov esi, eax", "mov edi, dword ptr [esp+12]", "mov edi, dword ptr [edi+0x1c]",
            "mov edx, esi",
            "3:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "cmp al, 0x5c",
            "jne 4f", "mov edx, esi", "4:", "test al, al", "jnz 3b",
            "mov edi, dword ptr [esp+12]", "mov edi, dword ptr [edi+0x24]",
            "5:", "mov al, byte ptr [edx]", "mov byte ptr [edi], al", "inc edx", "inc edi", "test al, al", "jnz 5b",
            "pop edi", "pop esi", "mov eax, 1", "9:", "ret 4",
        ])
    }
}

pub mod hall_of_fame {
    use super::DATA;
    // The slots of the stubs' results: player_leader_name's name and the image that
    // pcx_read's puts in its surface.
    pub const HOF_LEADER: i64 = DATA + 0x80;
    pub const HOF_IMAGE: i64 = DATA + 0x84;
}

pub mod main_menu {
    use super::DATA;
    // Where MENU_MARK holds MENU_MAGIC plus a count (main_menu.rs's main-menu-choosing), the stub of
    // the messages' pump (pump_messages_idle) moves the mouse (the word at MENU_MOUSE_AT, the main
    // screen's mouse_y, toggled by 0x20) that many more times, then picks the first item
    // (main_menu_choice, at MENU_CHOICE_AT), as the player's keys or clicks do while the menu waits: the
    // menu's loop (main_menu_choose) needs a player who picks one in the end. The mark keeps the other
    // tests, whose data region holds random words there, as they were.
    pub const MENU_MARK: i64 = DATA + 0x134;
    pub const MENU_CHOICE_AT: i64 = DATA + 0x138;
    pub const MENU_MOUSE_AT: i64 = DATA + 0x13C;
    pub const MENU_MAGIC: i64 = 0x4D454E00;
}

pub mod unit_art {
    use super::DATA;
    // Where FLC_OPEN_MARK holds FLC_OPEN_MAGIC, flc_open's stub gives the FLC it opens the header at
    // FLC_OPEN_HEADER as its data and its header, as a real open does: a unit type's art's reader's
    // world (gen-ui's animations.rs), which reads the header's frames after the open, and the player's
    // sprite's sizes and origin as its attach makes them, from six dwords after the header (the
    // header's width and height, its sprite's, its left and top).
    pub const FLC_OPEN_MARK: i64 = DATA + 0x70;
    pub const FLC_OPEN_HEADER: i64 = DATA + 0x108;
    pub const FLC_OPEN_MAGIC: i64 = 0x4F434C46;
}

pub mod interface_art {
    use super::DATA;
    // Where RESOLVE_MARK holds RESOLVE_MAGIC, scenario_resolve's stub resolves the name at
    // RESOLVE_NAME to the path at RESOLVE_PATH, as the resolver gives the path where it found a file:
    // one the tester's file system can name (at most 15 bytes, files_stubs::NAME_CAPACITY), for a name that
    // is longer (Text\PediaIcons.txt, which the buildings' art reads).
    pub const RESOLVE_MARK: i64 = DATA + 0x144;
    pub const RESOLVE_NAME: i64 = DATA + 0x148;
    pub const RESOLVE_PATH: i64 = DATA + 0x14C;
    pub const RESOLVE_MAGIC: i64 = 0x564C_5352;
}

pub mod heap {
    use civ3_gen::harness::{BIG, DEEP_STACK, STACK, STACK_SIZE};
    pub const STACKS: i64 = BIG + 0x40000;
    pub const WINDOW: i64 = 0x2000;
    pub const WINDOWS: i64 = 64;
    pub const STACK_TOP: i64 = STACKS + WINDOWS * WINDOW;
    // What a call log has for an argument that points into a stack (the tests' or the
    // heap test's), whose place depends on the depths of the calls that lead to the
    // stub; what stubs write through it is compared as memory.
    pub const STACK_ARGUMENT: i64 = 0x57AC0000;

    /// `load` into eax, with a stack address replaced by STACK_ARGUMENT.
    pub fn stack_masked(load: &str) -> Vec<String> {
        let mut out = vec![load.to_string()];
        for (lo, hi) in [(DEEP_STACK, STACK + STACK_SIZE), (STACKS, STACK_TOP)] {
            out.push(format!("cmp eax, {lo:#x}"));
            out.push("jb 47f".into());
            out.push(format!("cmp eax, {hi:#x}"));
            out.push("jae 47f".into());
            out.push(format!("mov eax, {STACK_ARGUMENT:#x}"));
            out.push("47:".into());
        }
        out
    }
}

pub mod ini_file {
    // The game's folder, which the tester's GetCurrentDirectoryA gives, as the platform
    // names it (platform/vfs.h).
    pub const GAME_FOLDER: &[u8] = b"C:\\Civ3\\Conquests";
}

pub mod map_placement {
    use super::{lines, LazyLock};
    pub const SITE_RECORDS: i64 = 0x240;
    pub const GOOD_SIZE: i64 = 0x5C;
    pub const TERR_SIZE: i64 = 0xF0;
    // "TERR", little-endian.
    pub const TERR_TAG: i64 = 0x52524554;
    // The guests the callbacks' table adds: the AI's value of a site,
    // small (-3 to 12) so that the start locations' sort, which runs through every
    // value between the least and the greatest, ends soon; the resources' site check,
    // whose fourth argument the callee reads as a byte; and the scenario's records, as
    // the game's lookup gives them, from the map's SITE_RECORDS.
    pub static SITE_VALUE: LazyLock<Vec<String>> = LazyLock::new(|| lines(&["and eax, 15", "sub eax, 3"]));
    pub static SITE_RECORD: LazyLock<Vec<String>> = LazyLock::new(|| {
        lines(&[
            "mov eax, dword ptr [esp+8]", "cmp eax, -1", "jne 5f",
            &format!("cmp dword ptr [esp+4], {TERR_TAG:#x}"),
            &format!("mov eax, dword ptr [ecx+{:#x}]", SITE_RECORDS + 8), "je 6f",
            &format!("mov eax, dword ptr [ecx+{SITE_RECORDS:#x}]"), "6:", "ret 12",
            "5:", "push edx", &format!("cmp dword ptr [esp+8], {TERR_TAG:#x}"), "je 7f",
            &format!("imul eax, eax, {GOOD_SIZE:#x}"),
            &format!("add eax, dword ptr [ecx+{:#x}]", SITE_RECORDS + 4), "jmp 8f",
            "7:", &format!("imul eax, eax, {TERR_SIZE:#x}"),
            &format!("add eax, dword ptr [ecx+{:#x}]", SITE_RECORDS + 12),
            "8:", "mov edx, dword ptr [esp+16]", "mov dword ptr [edx], eax", "pop edx", "ret 12",
        ])
    });
}

pub mod map_scenario {
    use super::DATA;
    // What the stub of the screen of the players' choices gives (setup-mode): the address
    // of its result, the screen player's civilization and the 32 other players'
    // civilizations, one after the other.
    pub const SETUP_CHOICES: i64 = DATA + 0x100;
    // The GAME section whose list of playable civilizations the stub of the check of one
    // answers by, as the game's check does (setup-mode), where it holds its address; else
    // the stub gives its results.
    pub const PLAYABLE_SETUP: i64 = DATA + 0x104;
    // The players (player.h): their size.
    pub const PLAYER_SIZE: i64 = 0x20E4;
    pub const RACE_ID: i64 = 0x91C;
    // Where RACE_SEARCH_MARK has the stub of a civilization's player search the world's
    // players as the game does (race_player): the placements take the player of a
    // civilization in play unchecked, which the game always has.
    pub const RACE_SEARCH_AT: i64 = DATA + 0x114;
    pub const RACE_SEARCH_MARK: i64 = 0x52414345;
}

pub mod scenario_life {
    use super::DATA;
    // The explosions' palette that the start-up's stub loads into the scenario
    // (ScenarioLayout::explosion_palette, at PALETTE_FIELD), where PALETTE_MARK_AT holds
    // PALETTE_MARK: none (0), or a block of the state's, as explosion_palette_load leaves it.
    pub const PALETTE: i64 = DATA + 0x154;
    pub const PALETTE_MARK_AT: i64 = DATA + 0x158;
    pub const PALETTE_MARK: i64 = 0x50414C45;
    pub const PALETTE_FIELD: i64 = 0x3e3c;
}

pub mod net {
    use civ3_gen::harness::{ABS, IMAGE_BASE};
    // The network layer's received messages, which the stub of its receive (0x0047b470,
    // messages.rs) answers where RECEIVED_MARK_AT holds RECEIVED_MARK: RECEIVED_AT holds the
    // place of a table of the test's messages, ended by none, which each call moves on by
    // one; past its end the stub answers none, as the layer does with its queue empty. They
    // are the places of the layer's own queue of messages (its deque's next element, at
    // 0x009afa30, and its count, at 0x009afa50, which its receive reads, 0x0049b100), which no
    // other code reads and the stubs of the layer stand for.
    pub const RECEIVED_AT: i64 = ABS + 0x009afa30 - IMAGE_BASE;
    pub const RECEIVED_MARK_AT: i64 = ABS + 0x009afa50 - IMAGE_BASE;
    pub const RECEIVED_MARK: i64 = 0x5245_4356;
}

pub mod win_main {
    use super::DATA;
    // The command line that GetCommandLineA's stub answers, which win-command-args places.
    pub const COMMAND_LINE: i64 = DATA + 0x15C;
}

pub mod text {
    use super::lines;
    use crate::files_stubs::{find_file, ERROR_FILE_NOT_FOUND};

    /// The test's stubs of the Win32 functions that files_stubs.rs's do otherwise, as (name,
    /// body, stack arguments); `last_error` is the stubs' last error. The original's
    /// search path asks FindFirstFileA whether a file is there, which the platform's
    /// attributes tell the hand-written one (the file whose name is the whole path): a
    /// search that is at its end at once, without a handle record or the find data, and
    /// a FindClose of nothing.
    pub fn import_stub_bodies(last_error: i64) -> Vec<(&'static str, Vec<String>, i64)> {
        let mut first = lines(&["push ebx", "push esi", "mov esi, dword ptr [esp+12]"]);
        first.extend(find_file("esi"));
        first.extend(lines(&[
            "test eax, eax", "mov eax, 0x5a5a", "jnz 28f",
            &format!("mov dword ptr [{last_error:#x}], {ERROR_FILE_NOT_FOUND}"), "or eax, -1",
            "28:", "pop esi", "pop ebx", "ret 8",
        ]));
        vec![("FindFirstFileA", first, 2), ("FindClose", lines(&["mov eax, 1", "ret 4"]), 1)]
    }
}

pub mod tile_rules {
    use super::{lines, LazyLock};
    pub const TERR_SIZE: i64 = 0xF0;
    // Where the rule-map keeps the address of its TERR records, which rule_terrain_record
    // reads: past the map's fields (MapLayout's, to its renderer's vtable at 0x234), in no
    // field of the map's that a game has.
    pub const MAP_RECORDS: i64 = 0x238;
    // The map's record lookup (thiscall: tag, index, out): the TERR record of the index,
    // written to out.
    pub static RECORD: LazyLock<Vec<String>> = LazyLock::new(|| {
        lines(&[
            "push edx", "mov eax, dword ptr [esp+12]", &format!("imul eax, eax, {TERR_SIZE:#x}"),
            &format!("add eax, dword ptr [ecx+{MAP_RECORDS:#x}]"), "mov edx, dword ptr [esp+16]",
            "mov dword ptr [edx], eax", "pop edx", "ret 12",
        ])
    });
}

pub mod ui {
    use super::DATA;
    // Where MEASURED_MARK holds MEASURED_MAGIC, surface_text_width's stub measures its text as the drawing
    // world's fonts do (8 pixels a letter) rather than answer: a box's text cut letter by letter
    // (tech_tree_draw_box) reads what no game's font gives otherwise.
    pub const MEASURED_MARK: i64 = DATA + 0x6C;
    pub const MEASURED_MAGIC: i64 = 0x5452_4157;
    // The mark of a state whose world sets the text buffer (text-buffer), in a tester's
    // dword of the data region.
    pub const TEXT_BUFFER_MARK: i64 = DATA + 0x120;
    pub const TEXT_BUFFER_MAGIC: i64 = 0x46554254;
    // The mark of a state whose world links the tiles' effects (the animator's queue's), in which the
    // stub of their removal gives the effect's next one of the list, as the removal does: elsewhere a
    // tile's effect is random bytes, which the stub must not read.
    pub const EFFECTS_MARK: i64 = DATA + 0xC8;
    pub const EFFECTS_MAGIC: i64 = 0x54434645;
    // The jgl palette that a palette's make (its slot 0, palette_make) gives, where a world makes palettes on
    // the stack (the territory border's own, map_renderer_draw_border): the guest drawing_palette_make_marked
    // puts it in the palette as jgl's new palette would be.
    pub const MADE_PALETTE: i64 = DATA + 0xDC;
    // The choices' list's vbtable, as its constructor sets it (0x00671a9c): its virtual
    // bases' offsets from the vbtable's place, +4; and all five of the class's, by where
    // in the list each is.
    pub const CHOICES_VBTABLE: [i64; 3] = [-4, 0x208, 0x780];
    pub const CHOICES_VBTABLES: [(i64, [i64; 3]); 5] = [
        (0x4, CHOICES_VBTABLE), (0x60, [0, 0x1AC, 0x724]), (0x84, [0, 0x188, 0x700]), (0xA0, [0, 0x16C, 0x6E4]),
        (0x17C, [0, 0x90, 0x608]),
    ];

    pub mod drawing {
        use crate::consts::LOG_HASH;

        /// Observe the RECT payloads that jgl reads through stack arguments.
        pub fn observe_rectangles(arguments: &[i64]) -> Vec<String> {
            let mut body = super::super::lines(&[
                "push eax", "push ecx", "push edx", "push esi", &format!("mov edx, dword ptr [{LOG_HASH:#x}]"),
            ]);
            for arg in arguments {
                body.extend(super::super::lines(&[
                    &format!("mov esi, dword ptr [esp+{}]", 20 + arg * 4), "test esi, esi", "jz 2f", "mov ecx, 4",
                    "1:", "mov eax, dword ptr [esi]", "xor edx, eax", "imul edx, edx, 0x1000193",
                    "add esi, 4", "dec ecx", "jnz 1b", "2:",
                ]));
            }
            body.extend(super::super::lines(&[
                &format!("mov dword ptr [{LOG_HASH:#x}], edx"), "pop esi", "pop edx", "pop ecx", "pop eax",
            ]));
            body
        }
    }

    pub mod engine_control_parts {
        // The mark before the reader's line that has the text parameters' stub copy a line
        // (process_text_snippet).
        pub const SCRIPT_LINE_MARK: i64 = 0x50435253;
    }

    pub mod engine_edit_field_input {
        // The tester's mark of the field's surfaces, whose line height the stub of
        // surface_line_height then gives from +0x2c.
        pub const LINE_MARK: i64 = 0x4C494E45;
    }

    pub mod engine_text {
        pub const PICKER_ANSWER: i64 = super::DATA + 0x170;
    }
}

pub mod unit_move {
    use super::DATA;
    pub const HUT_CITY: i64 = DATA + 0x8C;
    // The transport that unit_find_transport's stub gives: a unit of the world.
    pub const TRANSPORT: i64 = DATA + 0x140;
    // The callbacks a goody hut's objects call, which a test whose copies take one has (gen-units' finds): its
    // city's methods (city_add_population's), a civilization's has_trait, a player's AI's liking of a tech and its
    // attitude.
    pub const HUT_GUESTS: [&str; 4] = ["thiscall0", "thiscall1", "player_tech_value", "player_attitude"];
    // The callback of the game's popup form's text slot (its vtable's 0x170), which a test whose copies move a unit has
    // (gen-moves' move_popup: a move onto a colony of the screen player's tells of it, unit_move.cpp's move).
    pub const MOVE_GUESTS: [&str; 1] = ["thiscall6"];
    // The callbacks of a player's answers to the taking of a city (its vtable's accepts_converted_city and
    // razes_captured_city, player.h), of the AI's methods of the city that it calls (city.h's best_defender,
    // assign_citizens, ai_set_production) and of a civilization's adjective and noun that its texts name, which a test
    // whose copies take one has (gen-moves' take_answers).
    pub const TAKE_GUESTS: [&str; 3] = ["thiscall1", "thiscall2_type", "getter"];
    // The callback of a civilization's free techs (its vtable's get_free_tech, biq/civilization.h), which a new era asks,
    // where a test's copies unlock a tech (gen-moves' unlock_world).
    pub const UNLOCK_GUESTS: [&str; 2] = ["civ_free_tech", "thiscall0"];
    // The callback of a city's citizens put to work again (its vtable's slot 0x38), where a test's copies remove its
    // citizens (gen-moves' population_answers).
    pub const POPULATION_GUESTS: [&str; 1] = ["thiscall1"];
    // The getter of a civilization's adjective and noun, where a test's copies raze a city (gen-moves' raze_answers).
    pub const RAZE_GUESTS: [&str; 1] = ["getter"];
    pub const IMPROVEMENT_GUESTS: [&str; 2] = ["hash_key_index", "thiscall6"];
    pub const FOUNDING_GUESTS: [&str; 13] = ["thiscall0", "thiscall1", "thiscall3", "thiscall0_type", "thiscall2_type",
        "city_best_worker_tile_slot", "city_defenders_wanted", "city_level", "city_method_6c", "city_count_44",
        "city_supported_units", "city_instruct_worker", "city_worst_worked_tile_slot"];
    // The functions whose copies a test has as guests of their own (copy:<name>) where it copies them: a unit's move, a
    // goody hut's taking, a flag's unit at a capital, a unit's despawn, a city's stop of a citizen working a tile, the
    // AI's move of a worker, a city's change of owner and its taking, a tech's unlock, a city's upkeep, the loss of one
    // of its buildings, its razing, the removal of its citizens, a citizen's assimilation, the AI's weighing of peace,
    // the borders' recompute and a building's addition or removal, which the hooks and worlds that make what they read
    // look for (MOVE_COPY, HUT_COPY, CAPITAL_COPY, DESPAWN_COPY, STOP_WORKING_COPY, TERRAFORMER_COPY, CAPTURE_COPY,
    // TAKE_COPY, UNLOCK_COPY, UPKEEP_COPY, DESTROY_COPY, RAZE_COPY, POPULATION_COPY, ASSIMILATE_COPY, PEACE_COPY,
    // BORDERS_COPY, IMPROVEMENT_COPY).
    pub const KNOWN_COPIES: [&str; 18] = [
        "unit_move",
        "player_take_goody_hut",
        "player_spawn_at_capital",
        "unit_despawn",
        "city_stop_working_tile",
        "unit_ai_move_terraformer",
        "player_do_capture_city",
        "player_capture_city",
        "player_unlock_technology",
        "city_do_upkeep",
        "city_destroy_building",
        "city_raze",
        "city_remove_population",
        "citizen_assimilate",
        "player_peace_value",
        "territory_recompute_borders",
        "city_add_or_remove_improvement",
        "player_create_city",
    ];
    pub const MOVE_COPY: &str = "copy:unit_move";
    pub const HUT_COPY: &str = "copy:player_take_goody_hut";
    pub const CAPITAL_COPY: &str = "copy:player_spawn_at_capital";
    pub const DESPAWN_COPY: &str = "copy:unit_despawn";
    pub const STOP_WORKING_COPY: &str = "copy:city_stop_working_tile";
    pub const TERRAFORMER_COPY: &str = "copy:unit_ai_move_terraformer";
    pub const CAPTURE_COPY: &str = "copy:player_do_capture_city";
    pub const TAKE_COPY: &str = "copy:player_capture_city";
    pub const UNLOCK_COPY: &str = "copy:player_unlock_technology";
    pub const UPKEEP_COPY: &str = "copy:city_do_upkeep";
    pub const DESTROY_COPY: &str = "copy:city_destroy_building";
    pub const RAZE_COPY: &str = "copy:city_raze";
    pub const POPULATION_COPY: &str = "copy:city_remove_population";
    pub const ASSIMILATE_COPY: &str = "copy:citizen_assimilate";
    pub const PEACE_COPY: &str = "copy:player_peace_value";
    pub const BORDERS_COPY: &str = "copy:territory_recompute_borders";
    pub const IMPROVEMENT_COPY: &str = "copy:city_add_or_remove_improvement";
    pub const FOUNDING_COPY: &str = "copy:player_create_city";
}

pub mod map_view {
    use super::DATA;
    // The vtable of a map view's jgl surfaces (gen-ui's map_view.rs, map-view-unlaid), which surface_init's
    // stub gives a surface it makes, of its size, as jgl's surface creation does, where VIEW_JGL_MARK holds
    // VIEW_JGL_MAGIC; else the stub's answer alone (the dedicated tests leave both random).
    pub const VIEW_JGL_MARK: i64 = DATA + 0x48;
    pub const VIEW_JGL: i64 = DATA + 0x4C;
    pub const VIEW_JGL_MAGIC: i64 = 0x5649_4557;
}

pub mod memo {
    // The state's memo of the answers its stubs gave (consistent.rs), next to the fixed slots.
    pub use civ3_gen::harness::{MEMO_AT, MEMO_COUNT, MEMO_ENTRIES, MEMO_SIZE};
}

pub mod tutorial {
    use super::DATA;
    // The site's counts that game_city_site_value's stub writes to its record (its fifth argument) where a
    // world sets them (ui.rs's tutorial-unit): the address of 11 dwords, or 0 for none written.
    pub const SITE_COUNTS: i64 = DATA + 0xE0;
    // MAP_WORLD where the game's map (the global) is a world's (map-world, make_args): the site's stub looks at its
    // tiles only there, as other worlds leave the map's tiles pointer what the fill gives.
    pub const MAP_WORLD_AT: i64 = DATA + 0x124;
    pub const MAP_WORLD: i64 = 0x4D415057;
}

pub mod unit_queries {
    use super::DATA;
    // A battle fixture's stable preferences, used by the getter's test stub.
    pub const BATTLE_PREFS_MARK: i64 = DATA + 0x174;
    pub const BATTLE_PREFS_MAGIC: i64 = 0x50524546;
    // The unit types every civilization can build from the start (unit_types).
    pub const STARTING: i64 = 2;
}

pub mod world {
    // A city's citizen's record, and where its index is in it.
    pub const CITY_CITIZEN_INDEX: i64 = 0x138 - 0x20;
}

pub mod biq_write {
    use super::DATA;
    // Where BIQ_WRITE_MARK holds BIQ_WRITE_MAGIC, scenario_write_file's stub sets the scenario's
    // biq_size (0x124) to BIQ_WRITE_SIZE, the bytes the BIQ file it would write holds in the world
    // (scenario_file.rs's biqfile-out-name), as the write's ftell gives them.
    pub const BIQ_WRITE_MARK: i64 = DATA + 0x128;
    pub const BIQ_WRITE_SIZE: i64 = DATA + 0x12C;
    pub const BIQ_WRITE_MAGIC: i64 = 0x4249_5157;
    // Where the stub leaves the first word of the mask of the sections it is asked to write (the
    // rules'), which the save to a stream picks by whether the default rules are loaded.
    pub const BIQ_WRITE_RULES: i64 = DATA + 0x150;
}

pub mod sea {
    use super::DATA;
    // Where SEA_MARK holds SEA_MAGIC, city_largest_adjacent_sea's stub answers a landmass below SEA_COUNT, the
    // count of the owner's arrays by landmass: a ship's port, a city on the coast, is beside a sea of the map.
    pub const SEA_MARK: i64 = DATA + 0x50;
    pub const SEA_MAGIC: i64 = 0x5345_4153;
    pub const SEA_COUNT: i64 = DATA + 0x54;
}

pub mod civilopedia {
    // The Civilopedia's functions of its links (civ3/ui/civilopedia.cpp), which read its tables of links by kind
    // (0x3618), its entries (0x9178) and their count (0x9070): a test whose copies have one of them has the
    // Civilopedia that the scenario's load makes (gen-ui's civilopedia), as every game does.
    pub const LINK_COPIES: [&str; 3] = ["civilopedia_link", "civilopedia_link_record", "civilopedia_link_kind"];
}

pub mod list_rows {
    use super::DATA;
    // Where ROWS_MARK holds ROWS_MAGIC, the stubs of list_box_clear and list_box_add keep the count of the box's
    // rows (its list part's, at the virtual base's 0xc0, a name list whose count is at 0x10) as the functions do
    // (civ3/ui/list_box.cpp, list_part_reset's clear and name_list_add_named's add): the city screen's keys
    // read the queue's rows again after each change of it (city_form_key_down's Shift+Delete).
    pub const ROWS_MARK: i64 = DATA + 0x60;
    pub const ROWS_MAGIC: i64 = 0x524F_5753;
    // Where it holds PICKS_MAGIC instead, picker_add's stub adds a row to a picker's drop list as the function
    // does (civ3/ui/picker.cpp, list_box_add's name_list_add): a node of the stubs' heap with the row's id,
    // appended to the circle of the rows (the list part's name list, at its 0xc0) and counted, or none and 4
    // where the heap has no room (answers.rs's list_box_add). The setup screen's fill of the civilizations
    // walks the rows it added for random's (mp_session_fill_civs, 0x0048f754).
    pub const PICKS_MAGIC: i64 = 0x5049_434B;
}

pub mod spaceship {
    use super::DATA;
    // The milliseconds that timeGetTime's stub gives in the spaceship screen's update's test, which each read
    // moves on by 0 to 63 of the queue's: the screen's loop refreshes it each 32; and in the end screens' draws
    // (gen-ui's end_screens).
    pub const CLOCK: i64 = DATA + 0x8;
}

/// The animator's wait's tests (animator_wait, civ3/game/move_animations.cpp; gen-moves' bombard.rs, wait-ms): the
/// performance counter's block, which their QueryPerformanceCounter's stub reads (test_imports.rs): its 64-bit count,
/// which each read gives and then moves on by its 32-bit step after it.
pub mod animator {
    use super::DATA;
    pub const COUNTER: i64 = DATA + 0xC;
}

/// The tests of a hand-written function that waits out a spin of the original
/// (platform::timer::wait_until, tools/tester/platform/platform_timer.cpp): the
/// clock is spaceship::CLOCK, which their timeGetTime's stub moves on by
/// WAIT_STEP before each read, and WAIT_MODEL is the wait's, JUMP or EARLY_WAKE.
pub mod waits {
    use super::DATA;
    pub const WAIT_STEP: i64 = DATA + 0xC0;
    pub const WAIT_MODEL: i64 = DATA + 0xD0;
    /// The clock moved on to just before the original's spin's last read.
    pub const JUMP: i64 = 0;
    /// Back at once.
    pub const EARLY_WAKE: i64 = 1;

    /// tester_clock.h: the places and models for the tester's wait_until, and for its
    /// frame_wait those of the rounds' world (rounds) and of the call log and the
    /// queue of results, which the round compares apart.
    pub fn header() -> String {
        use super::rounds as r;
        use crate::consts::{LOG_COUNT, LOG_END, LOG_HASH, LOG_PTR, LOG_SIZE, RESULTS};
        let consts = [
            ("CLOCK", super::spaceship::CLOCK),
            ("WAIT_STEP", WAIT_STEP),
            ("WAIT_MODEL", WAIT_MODEL),
            ("JUMP", JUMP),
            ("EARLY_WAKE", EARLY_WAKE),
            ("ROUNDS_MARK", r::ROUNDS_MARK),
            ("ROUNDS_MAGIC", r::ROUNDS_MAGIC),
            ("ROUNDS_WORLD", r::ROUNDS_WORLD),
            ("ROUND_NEXT", r::NEXT),
            ("ROUND_PENDING", r::PENDING),
            ("ROUND_TAKEN", r::TAKEN),
            ("ROUND_DISPATCHED", r::DISPATCHED),
            ("ROUND_READINGS", r::READINGS),
            ("ROUND_RING", r::RING),
            ("ROUND_RING_SIZE", r::RING_SIZE),
            ("LOG_COUNT", LOG_COUNT),
            ("LOG_HASH", LOG_HASH),
            ("LOG_PTR", LOG_PTR),
            ("LOG_END", LOG_END),
            ("LOG_SIZE", LOG_SIZE),
            ("RESULTS", RESULTS),
        ];
        let mut out = String::from("// Written by the tester.\n#pragma once\n#include <cstdint>\n\nnamespace tester_clock {\n");
        for (k, v) in consts {
            out.push_str(&format!("inline constexpr uint32_t {k} = {v:#x};\n"));
        }
        out.push_str("}\n");
        out
    }
}

/// The tests of a hand-written function whose loop waits out its repeated rounds
/// (platform::window::frame_wait, tools/tester/platform/frame_wait.cpp; docs/ARCHITECTURE.md,
/// "Repeated rounds waited out"): where ROUNDS_MARK holds ROUNDS_MAGIC, ROUNDS_WORLD points to
/// the rounds' world, a block of these dwords and its schedule of the clock's readings after
/// them. Each read of the clock (the run's timeGetTime and the draw's, which the screen's
/// refresh stands for: read()) takes the schedule's next entry, a base and an offset, and sets
/// spaceship::CLOCK to it, never back: the base the clock itself (BASE_CLOCK), or a field of
/// the screen (BASE_A, BASE_B, at the offsets FIELD_A and FIELD_B of SCREEN). Once the schedule
/// is over, a read moves the clock on by 0x100 ms and makes the person's input wait (PENDING),
/// which the pump of its kind (INPUT_KIND: CLICK for pump_mouse, KEY for pump_keyboard) takes
/// (TAKEN), writing a byte 1 at SCREEN + INPUT_AT and, where it is not -1, at SCREEN +
/// INPUT_AT2, and counting DISPATCHED: the window procedure's handler that the platform runs. The
/// reads are counted (READINGS) and the last RING_SIZE kept (RING, by the count), from which the
/// tester's frame_wait knows a round's readings as the platform's does; the draw leaves what it
/// drew in PICTURE.
pub mod rounds {
    use super::DATA;
    pub const ROUNDS_MARK: i64 = DATA + 0x0;
    pub const ROUNDS_WORLD: i64 = DATA + 0x4;
    pub const ROUNDS_MAGIC: i64 = 0x524E_4453;
    pub const NEXT: i64 = 0x00;
    pub const END: i64 = 0x04;
    pub const PENDING: i64 = 0x08;
    pub const TAKEN: i64 = 0x0C;
    pub const DISPATCHED: i64 = 0x10;
    pub const PICTURE: i64 = 0x14;
    pub const INPUT_KIND: i64 = 0x18;
    pub const INPUT_AT: i64 = 0x1C;
    pub const INPUT_AT2: i64 = 0x20;
    pub const SCREEN: i64 = 0x24;
    pub const FIELD_A: i64 = 0x28;
    pub const FIELD_B: i64 = 0x2C;
    pub const READINGS: i64 = 0x30;
    pub const RING: i64 = 0x34;
    pub const RING_SIZE: i64 = 4;
    /// The schedule's first entry, of 8 bytes each: the base, then the offset.
    pub const SCHEDULE: i64 = RING + 4 * RING_SIZE;
    pub const BASE_CLOCK: i64 = 0;
    pub const BASE_A: i64 = 1;
    pub const BASE_B: i64 = 2;
    pub const CLICK: i64 = 1;
    pub const KEY: i64 = 2;
    /// How far a read past the schedule moves the clock on.
    pub const AFTER: i64 = 0x100;

    /// A read of the rounds' world's clock into eax, as timeGetTime answers: ecx kept, edx not.
    pub fn read() -> Vec<String> {
        let clock = super::spaceship::CLOCK;
        let w = format!("dword ptr [{ROUNDS_WORLD:#x}]");
        [
            "push ecx".to_string(),
            format!("mov ecx, {w}"),
            format!("mov edx, dword ptr [ecx+{NEXT:#x}]"),
            format!("cmp edx, dword ptr [ecx+{END:#x}]"),
            "jae 7f".to_string(),
            format!("add dword ptr [ecx+{NEXT:#x}], 8"),
            "mov eax, dword ptr [edx]".to_string(),
            "test eax, eax".to_string(),
            "jz 5f".to_string(),
            format!("mov eax, dword ptr [ecx+{SCREEN:#x}+eax*4]"),
            format!("add eax, dword ptr [ecx+{SCREEN:#x}]"),
            "mov eax, dword ptr [eax]".to_string(),
            "jmp 6f".to_string(),
            "5:".to_string(),
            format!("mov eax, dword ptr [{clock:#x}]"),
            "6:".to_string(),
            "add eax, dword ptr [edx+4]".to_string(),
            "jmp 8f".to_string(),
            "7:".to_string(),
            format!("mov dword ptr [ecx+{PENDING:#x}], 1"),
            format!("mov eax, dword ptr [{clock:#x}]"),
            format!("add eax, {AFTER:#x}"),
            "8:".to_string(),
            "mov edx, eax".to_string(),
            format!("sub edx, dword ptr [{clock:#x}]"),
            "jns 9f".to_string(),
            format!("mov eax, dword ptr [{clock:#x}]"),
            "9:".to_string(),
            format!("mov dword ptr [{clock:#x}], eax"),
            format!("mov edx, dword ptr [ecx+{READINGS:#x}]"),
            format!("and edx, {:#x}", RING_SIZE - 1),
            format!("mov dword ptr [ecx+{RING:#x}+edx*4], eax"),
            format!("inc dword ptr [ecx+{READINGS:#x}]"),
            "pop ecx".to_string(),
        ]
        .into()
    }

    /// The person's input of `kind`, taken by its pump where it waits (the start of the pump's
    /// stub): eax and edx not kept.
    pub fn take(kind: i64) -> Vec<String> {
        let w = format!("dword ptr [{ROUNDS_WORLD:#x}]");
        [
            format!("cmp dword ptr [{ROUNDS_MARK:#x}], {ROUNDS_MAGIC:#x}"),
            "jne 3f".to_string(),
            format!("mov eax, {w}"),
            format!("cmp dword ptr [eax+{INPUT_KIND:#x}], {kind}"),
            "jne 3f".to_string(),
            format!("cmp dword ptr [eax+{PENDING:#x}], 0"),
            "je 3f".to_string(),
            format!("cmp dword ptr [eax+{TAKEN:#x}], 0"),
            "jne 3f".to_string(),
            format!("mov dword ptr [eax+{TAKEN:#x}], 1"),
            format!("inc dword ptr [eax+{DISPATCHED:#x}]"),
            "push ecx".to_string(),
            format!("mov ecx, dword ptr [eax+{SCREEN:#x}]"),
            format!("mov edx, dword ptr [eax+{INPUT_AT:#x}]"),
            "mov byte ptr [ecx+edx], 1".to_string(),
            format!("mov edx, dword ptr [eax+{INPUT_AT2:#x}]"),
            "test edx, edx".to_string(),
            "js 4f".to_string(),
            "mov byte ptr [ecx+edx], 1".to_string(),
            "4:".to_string(),
            "pop ecx".to_string(),
            "3:".to_string(),
        ]
        .into()
    }
}

/// The fixed slots of the data region (below harness::FIXED_SLOTS_END, which no placement takes) are
/// constants spread over the crates, `const NAME: i64 = DATA + 0x..;`, a dword each. Two names at one
/// place let one test's mark pass for another's (MEASURED_MARK and POINT_TILE, BIQ_WRITE_MARK with
/// EFFECTS_MARK and CLOCK, BIQ_WRITE_RULES and PUMP_CLEARS, BATTLE_PREFS_MARK and FIRST_CELL, POOL and
/// ENGINE_START_JGL shared places); a name that two crates share is one slot and must have one place;
/// and data of more than a dword runs over the slots after it (font_get's font once ran over seven).
#[cfg(test)]
mod fixed_slots {
    use std::collections::BTreeMap;
    use std::path::Path;

    fn sources(dir: &Path, out: &mut Vec<std::path::PathBuf>) {
        for e in std::fs::read_dir(dir).expect("a crates directory") {
            let p = e.expect("an entry").path();
            if p.is_dir() {
                if p.file_name().is_some_and(|n| n != "tests" && n != "target") {
                    sources(&p, out);
                }
            } else if p.extension().is_some_and(|x| x == "rs") {
                out.push(p);
            }
        }
    }

    #[test]
    fn no_two_slots_share_a_place() {
        let crates = Path::new(env!("CARGO_MANIFEST_DIR")).join("..");
        let mut files = Vec::new();
        sources(&crates, &mut files);
        let mut by_place: BTreeMap<i64, BTreeMap<String, String>> = BTreeMap::new();
        let mut by_name: BTreeMap<String, i64> = BTreeMap::new();
        for f in files {
            for (n, line) in std::fs::read_to_string(&f).expect("a source").lines().enumerate() {
                let Some(rest) = line.trim().trim_start_matches("pub ").strip_prefix("const ") else { continue };
                let Some((name, value)) = rest.split_once(": i64 = DATA + 0x") else { continue };
                let Some(hex) = value.strip_suffix(';') else { continue };
                let place = i64::from_str_radix(hex, 16).expect("a hex offset");
                let at = format!("{}:{}", f.display(), n + 1);
                assert!(place % 4 == 0 && place < civ3_gen::harness::FIXED_SLOTS_END, "{at}: {name} is no fixed dword slot");
                if let Some(&other) = by_name.get(name) {
                    assert_eq!(other, place, "{at}: {name} has two places");
                }
                by_name.insert(name.to_owned(), place);
                by_place.entry(place).or_default().insert(name.to_owned(), at);
            }
        }
        let shared: Vec<String> = by_place
            .iter()
            .filter(|(_, names)| names.len() > 1)
            .map(|(place, names)| format!("DATA + {place:#x}: {:?}", names))
            .collect();
        assert!(shared.is_empty(), "fixed slots shared: {shared:#?}");
    }

    /// The names of the fixed slots, and each source file's text.
    fn slots_and_sources() -> (Vec<String>, Vec<(String, String)>) {
        let crates = Path::new(env!("CARGO_MANIFEST_DIR")).join("..");
        let mut files = Vec::new();
        sources(&crates, &mut files);
        let mut names = Vec::new();
        let mut texts = Vec::new();
        for f in files {
            let text = std::fs::read_to_string(&f).expect("a source");
            for line in text.lines() {
                let Some(rest) = line.trim().trim_start_matches("pub ").strip_prefix("const ") else { continue };
                if let Some((name, _)) = rest.split_once(": i64 = DATA + 0x") {
                    names.push(name.to_owned());
                }
            }
            texts.push((f.display().to_string(), text));
        }
        names.sort();
        names.dedup();
        (names, texts)
    }

    /// A fixed slot is one dword. A slot's name used with an offset (`NAME + 4`) holds more than its dword
    /// and runs over the slots after it, as font_get's font of 0x24 bytes once ran over seven: such data
    /// takes room of its own (OUT's, or a placement). A file's own constant of the same name, of another
    /// place, is not the slot.
    #[test]
    fn no_slot_is_wider_than_a_dword() {
        let (names, texts) = slots_and_sources();
        let mut wide = Vec::new();
        for (path, text) in &texts {
            let own = |name: &str| {
                text.lines().any(|l| {
                    let l = l.trim().trim_start_matches("pub ");
                    l.strip_prefix("const ")
                        .and_then(|r| r.strip_prefix(name))
                        .is_some_and(|r| r.starts_with(':') && !r.contains("= DATA + 0x"))
                })
            };
            for (n, line) in text.lines().enumerate() {
                let code = line.split("//").next().unwrap_or("");
                for name in &names {
                    let mut from = 0;
                    while let Some(i) = code[from..].find(name.as_str()) {
                        let at = from + i;
                        from = at + name.len();
                        let before = code[..at].chars().next_back();
                        if before.is_some_and(|c| c.is_ascii_alphanumeric() || c == '_') {
                            continue;
                        }
                        let after = &code[from..];
                        if after.starts_with(" + ") && after[3..].starts_with(|c: char| c.is_ascii_digit()) && !own(name) {
                            wide.push(format!("{path}:{}: {name}{}", n + 1, &after[..after.len().min(12)]));
                        }
                    }
                }
            }
        }
        assert!(wide.is_empty(), "fixed slots used as more than a dword: {wide:#?}");
    }
}
