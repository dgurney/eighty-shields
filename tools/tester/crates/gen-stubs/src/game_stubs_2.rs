//! Game functions that need the rest of the process, by name.

use crate::consts::*;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;
use crate::why::Why::*;

fn game_stubs_2_0(t: &mut Tables) {
    t.game("picker_set_parent", g(1, rl(&["ret 4"])).this().game());
    // A choice added: in a marked world's drop lists (marks::list_rows's PICKS_MAGIC) a row, a node whose id
    // (0x04) the walks read, linked after the last (its next at 0x0c and prev at 0x10, the circle's), and the
    // count (0x10) grown; a picker of a popup (flags 4) adds to its popup instead, which no walk reads.
    let rows = "lea esi, [ecx+esi+0x2e7c]"; // the drop list (0x2db8), its vbptr (4), the part's rows (0xc0)
    t.game("picker_add", g(2, cat(&[&l(&[&format!("cmp dword ptr [{:#x}], {:#x}", list_rows::ROWS_MARK, list_rows::PICKS_MAGIC),
        "jne 69f", "test byte ptr [ecx+5], 4", "jnz 69f", "push ebx", "push esi",
        // No room for the node and the block's alignment: the heap's end, which alloc's overflow block stands for.
        &format!("mov eax, dword ptr [{HEAP_END:#x}]"), &format!("sub eax, dword ptr [{HEAP:#x}]"), "cmp eax, 0x28", "jb 60f",
        "push ecx", "mov ecx, 0x1c"]), &alloc(false),
        &l(&["pop ecx", "test eax, eax", "jnz 61f", "60:", "mov eax, 4", "jmp 68f", "61:", "mov esi, dword ptr [ecx+0x2dbc]",
        "mov esi, dword ptr [esi+8]", rows, "mov edx, dword ptr [esp+0x10]", "mov dword ptr [eax+4], edx",
        "mov ebx, dword ptr [esi+8]", "test ebx, ebx", "jnz 62f", "mov dword ptr [esi+8], eax", "mov dword ptr [eax+0xc], eax",
        "mov dword ptr [eax+0x10], eax", "jmp 63f", "62:", "mov edx, dword ptr [ebx+0x10]", "mov dword ptr [edx+0xc], eax",
        "mov dword ptr [eax+0x10], edx", "mov dword ptr [eax+0xc], ebx", "mov dword ptr [ebx+0x10], eax", "63:",
        "inc dword ptr [esi+0x10]", "xor eax, eax", "68:", "pop esi", "pop ebx", "ret 8", "69:"]), &rl(&["ret 8"])])).this().game());
    t.game("picker_select", g(1, rl(&["push edx", "mov edx, dword ptr [esp+8]", "cmp edx, -1", "je 3f",
        "mov dword ptr [ecx+0x1c], edx", "3:", "pop edx", "ret 4"])).this().game());
    t.game("picker_destruct", g(0, rl(&["ret"])).this().game());
    t.game("text_param_list", g(3, rl(&["ret"])).game());
    t.game("scroll_bar_defaults_small", g(0, rl(&["ret"])).game());
    t.game("scroll_bar_defaults_large", g(0, rl(&["ret"])).game());
    t.game("tech_picture", g(2, rl(&["ret 8"])).this().game());
    t.game("popup_picture_set", g(3, rl(&["ret 12"])).this().game());
    t.game("advisors_open", g(1, rl(&["ret 4"])).this().game());
    // A debug remark (0x0058a900), printf's arguments after a level, which
    // the tester cannot copy: it keeps its return address in a global and
    // pops it. The remarks' group's static constructor gives it four.
    t.game("remark", g(4, rl(&["ret"])).game());
    // Constructors and destructors that only the static constructors of their
    // globals and the exit's destructors call (civ3/ui/screen_statics.cpp,
    // civ3/game/game_statics.cpp), which need the screens', the units' and the
    // files' worlds, and whose answers from the queue the calls after them
    // (atexit's) would take otherwise; their own tests copy them. Each
    // returns its `this`. The deleting destructors of the destructors' classes
    // (the era splash's, the tutorial's and others') call them too.
    for name in ["replay_screen_construct", "menu_unit_items_construct", "unit_art_construct", "flak_units_construct",
                 "campaign_record_construct", "replay_construct"] {
        t.game(name, g(0, l(&["mov eax, ecx", "ret"])).this().game());
    }
    for name in ["history_book_destruct", "campaign_screen_destruct", "campaign_record_destruct", "credits_destruct",
                 "espionage_screen_destruct", "game_menu_destruct", "history_destruct", "victory_status_destruct",
                 "replay_screen_destruct", "notice_popup_destruct", "era_splash_destruct", "unused_form_destruct",
                 "tile_info_destruct", "tutorial_destruct", "wonder_movie_destruct"] {
        t.game(name, g(0, rl(&["ret"])).this().game());
    }
    // The kinds of builds of a building, a unit type and a tech
    // (civ3/game/build_kinds.cpp), which only the game's reset of its arrays
    // of them and the tech's kinds call, and which need the scenario's
    // records; their own tests copy them.
    t.stub(0x00443300, "game_building_kinds", Answer);
    t.stub(0x00443600, "game_unit_type_kinds", Answer);
    t.stub(0x00443730, "game_tech_kinds", Answer);
    t.game("game_building_kinds", g(2, rl(&["ret 8"])).this().game());
    t.game("game_unit_type_kinds", g(2, rl(&["ret 8"])).this().game());
    t.game("game_tech_kinds", g(1, rl(&["ret 4"])).this().game());
    // A player's negotiations with all, which the AI players' turn of
    // negotiations calls (game_ai_diplomacy) and which needs the diplomacy's
    // world; its own tests copy it.
    t.stub(0x0043f370, "player_negotiate_all", World);
    t.game("player_negotiate_all", g(0, rl(&["ret"])).this().game());
    // And what a new tech calls of the screens: the civilopedia's entry, the
    // diplomats' screen, the map revealed, the era's splash, a unit's art,
    // and a city of a player's to name, none or the world's (NEAREST_CITY)
    // as the queue's bit 0 says, with the tribe of the camp near it where
    // the caller asks for one: none (-1) without a city, else one of the
    // game's 0x4C (Game's unknown_070), the city's id's low six bits.
    t.game("civilopedia_open", g(2, rl(&["ret 8"])).this().game());
    t.game("espionage_screen_open", g(1, rl(&["ret 4"])).this().game());
    t.game("map_reveal", g(1, rl(&["ret 4"])).this().game());
    t.game("era_splash_show", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_refresh_art", g(1, rl(&["ret 4"])).this().game());
    t.game("player_city_for_message", g(2, cat(&[
        &l(&["mov edx, dword ptr [esp+8]", "test edx, edx", "jz 7f", "mov dword ptr [edx], -1", "7:"]),
        &RESULT, &l(&["test al, 1", "mov eax, 0", "jnz 5f"]), &world_object(NEAREST_CITY),
        &l(&["test eax, eax", "jz 5f", "mov edx, dword ptr [esp+8]", "test edx, edx", "jz 5f",
            "mov ecx, dword ptr [eax+0x20]", "and ecx, 0x3f", "mov dword ptr [edx], ecx", "5:", "ret 8"]),
    ])).this().game());
    // And the popup's destructor's, which it inlines.
    t.game("popup_reset", g(0, rl(&["ret"])).this().game());
    // as pcx.rs's
    t.game("table_destruct", g(0, l(&["ret"])).this().game());
    t.game("popup_choices_destruct_members", g(0, rl(&["ret"])).this().game());
    t.game("list_part_destruct", g(0, rl(&["ret"])).this().game());
    t.game("arena_list_destruct", g(0, rl(&["ret"])).this().game());
    t.game("sprite_release", g(0, rl(&["ret"])).this().game());
    t.game("button_destruct", g(0, rl(&["ret"])).this().game());
    t.game("arena_destruct", g(0, rl(&["ret"])).this().game());
    // What the campaigns' record and the high scores call (civ3/game/hall_of_fame.cpp):
    // the resolver, which finds a file as it is named (or, where a state marks a name,
    // at the path it gives: marks::interface_art::RESOLVE_MARK); the Campaigns
    // screen's surface, sprites, window and buttons, whose PCX read gives the
    // surface the image of its slot (marks::hall_of_fame::HOF_IMAGE); and a player's
    // leader's name, its slot's (HOF_LEADER). The call log has them with
    // their objects and arguments.
    t.game("scenario_resolve", g(2, l(&["mov eax, dword ptr [esp+4]",
        &format!("cmp dword ptr [{:#x}], {:#x}", interface_art::RESOLVE_MARK, interface_art::RESOLVE_MAGIC), "jne 1f",
        &format!("cmp eax, dword ptr [{:#x}]", interface_art::RESOLVE_NAME), "jne 1f",
        &format!("mov eax, dword ptr [{:#x}]", interface_art::RESOLVE_PATH), "1:", "ret 8"])).this().game());
    // A resource's icon (the city screen's), as the game's gives it: the
    // icon's sprite (0x2c bytes) among the map's of the resources, the small
    // ones (0x3eb0) for a nonzero second argument, else the map's (0x3eac).
    t.game("map_resource_sprite", g(2, l(&["mov eax, dword ptr [esp+4]", "lea edx, [eax+eax*4]",
        "lea eax, [eax+edx*2]", "cmp byte ptr [esp+8], 0", "je 2f", "mov ecx, dword ptr [ecx+0x3eb0]", "jmp 3f", "2:",
        "mov ecx, dword ptr [ecx+0x3eac]", "3:", "lea eax, [ecx+eax*4]", "ret 8"])).this().game());
    // Where a world marks its views' jgl surfaces (marks::map_view::VIEW_JGL_MARK), the surface given a jgl surface of
    // its (width, height): its vtable, its pixels (two bytes each, cleared), its size and its changed rectangle (all
    // of it), and 0; else the queue's answer.
    {
        use crate::marks::map_view::{VIEW_JGL, VIEW_JGL_MAGIC, VIEW_JGL_MARK};
        let mut made = l(&[&format!("cmp dword ptr [{VIEW_JGL_MARK:#x}], {VIEW_JGL_MAGIC:#x}"), "je 1f"]);
        made.extend(rl(&["ret 24"]));
        made.extend(l(&["1:", "push esi", "push edi", "mov esi, ecx", "mov ecx, 0x20"]));
        made.extend(alloc(false));
        made.extend(l(&["mov edi, eax", "mov ecx, dword ptr [esp+0xc]", "imul ecx, dword ptr [esp+0x10]", "add ecx, ecx"]));
        // Cleared: the terrain's drawing (minimap_draw, the tests' stub) would write each of them.
        made.extend(alloc(true));
        made.extend(l(&[
            &format!("mov edx, dword ptr [{VIEW_JGL:#x}]"), "mov dword ptr [edi], edx", "mov dword ptr [edi+4], eax",
            "mov eax, dword ptr [esp+0xc]", "mov dword ptr [edi+8], eax", "mov dword ptr [edi+0x18], eax",
            "mov eax, dword ptr [esp+0x10]", "mov dword ptr [edi+0xc], eax", "mov dword ptr [edi+0x1c], eax",
            "mov dword ptr [edi+0x10], 0", "mov dword ptr [edi+0x14], 0", "mov dword ptr [esi+4], edi", "xor eax, eax",
            "pop edi", "pop esi", "ret 24",
        ]));
        t.game("surface_init", g(6, made).this().game());
    }
    t.game("surface_release", g(0, rl(&["ret"])).this().game());
    // A read decodes into the surface (its jgl surface the slot's image) only
    // where it succeeds; a failure leaves the surface as it was.
    t.game("pcx_read", g(5, rl(&[&format!("cmp dword ptr [{PCX_HOLD:#x}], {PCX_HOLD_MAGIC:#x}"), "jne 5f",
        "xor eax, eax", "5:", "test eax, eax", "jnz 3f", "push eax", &format!("mov eax, dword ptr [{:#x}]",
        hall_of_fame::HOF_IMAGE), "mov dword ptr [ecx+4], eax", "pop eax", "3:", "ret 20"])).this().game());
    // A sprite cut from a surface (0x006083d0) has the width and height it
    // was cut at where the cut succeeds (0x00652980), which its users lay
    // out by; else one of its failures: no jgl surface (7), or the jgl's
    // error for a cut outside the surface (3). A copy of the surface
    // (0x00608500) takes the surface's own palette (+0xac) too, which the
    // surface no longer holds.
    t.game("sprite_from_surface", g(7, cat(&[&RESULT, &SPRITE_CUT, &l(&["ret 28"])])).this().game());
    t.game("sprite_copy_surface", g(7, cat(&[&RESULT, &SPRITE_CUT, &l(&["push eax", "mov eax, dword ptr [esp+8]",
        "push edx", "mov edx, dword ptr [eax+0xac]", "mov dword ptr [ecx+0xc], edx", "mov dword ptr [eax+0xac], 0",
        "pop edx", "pop eax", "ret 28"])])).this().game());
    t.game("window_set_rect", g(6, rl(&["ret 24"])).this().game());
    t.game("window_set_host", g(1, rl(&["ret"])).game());
    t.game("window_show", g(1, rl(&["ret"])).game());
    t.game("button_create", g(8, rl(&["ret 32"])).this().game());
    t.game("button_set_tooltip", g(1, rl(&["ret 4"])).this().game());
    t.game("player_leader_name", g(0, cat(&[&world_object_or(hall_of_fame::HOF_LEADER, &but_last(player_name(7, 'L',
        0))), &l(&["ret"])])).this().game());
    // What the scenario list calls (civ3/game/scenario_list.cpp): the list
    // box's clear, add of a row and selection, its window's bounds, font and
    // text colour, the font of a size, the scenario's load for a
    // description and the screen's description of it. The call log has
    // them with their objects and arguments.
    // A box's rows cleared and a row added, of which a marked world's keep the count (marks::list_rows): the
    // box's list part is its virtual base, at its vbtable's (4) entry 8.
    let rows_mark = format!("cmp dword ptr [{:#x}], {:#x}", list_rows::ROWS_MARK, list_rows::ROWS_MAGIC);
    let rows = ["mov eax, dword ptr [ecx+4]", "mov eax, dword ptr [eax+8]", "lea eax, [ecx+eax+4]"];
    t.game("list_box_clear", g(0, cat(&[&l(&[&rows_mark, "jne 9f", "push eax"]), &l(&rows),
        &l(&["mov dword ptr [eax+0xd0], 0", "pop eax", "9:"]), &RESULT, &l(&["ret"])])).this().game());
    t.game("list_box_add", g(3, cat(&[&l(&[&rows_mark, "jne 9f", "cmp dword ptr [esp+4], 0", "jne 1f", "mov eax, 3",
        "ret 12", "1:"]), &l(&rows), &l(&["inc dword ptr [eax+0xd0]", "xor eax, eax", "ret 12", "9:"]), &RESULT,
        &l(&["ret 12"])])).this().game());
}

fn game_stubs_2_1(t: &mut Tables) {
    t.game("list_box_select", g(1, rl(&["ret 4"])).this().game());
    t.game("list_part_set_bounds", g(5, rl(&["ret 20"])).this().game());
    t.game("list_part_set_fonts", g(3, rl(&["ret 12"])).this().game());
    t.game("list_set_normal_text_style", g(4, rl(&["ret 16"])).this().game());
    // A font of the table (ui.rs's font): one the stub writes at FONT, its
    // jgl font itself, as the surface's set_font takes it. extra_height (+8)
    // is -1 by default (font_release) or non-negative when set; vary between
    // -1 and 10 via the queue while keeping line height 12 in both cases.
    t.game("font_get", g(3, rl(&[&format!("mov dword ptr [{:#x}], {FONT:#x}", FONT + 4),
        "test al, 1", "jz 1f", &format!("mov dword ptr [{:#x}], -1", FONT + 8), "jmp 2f",
        "1:", &format!("mov dword ptr [{:#x}], 10", FONT + 8),
        "2:", &format!("mov dword ptr [{:#x}], 12", FONT + 0xc),
        &format!("mov dword ptr [{:#x}], 2", FONT + 0x10), &format!("mov eax, {FONT:#x}"), "ret"])).game());
    t.game("scenario_reload", g(2, rl(&["ret 8"])).this().game());
    t.game("scenario_screen_describe", g(0, rl(&["ret"])).this().game());
    // What the start-up calls (civ3/game/install.cpp): the global text
    // reader's open, read of a line (of a script's section where a state
    // has one, TEXT_LINES) and close, the language's and the
    // labels' set-up (whose al says whether the labels failed), the popups'
    // OK and Cancel, the explosions' palette and the start-up's fonts; and
    // what the fonts' set-up calls: the popups' script file, the controls'
    // default fonts, the font table's make and its font of a size and
    // style, the font for text without one, the text's colours and the rest
    // of the controls' defaults. The call log has them with their arguments.
    t.game("text_open", g(2, rl(&["ret"])).game());
    // At the end, an empty line and none.
    // Without a script's lines, none.
    // A line read puts the global reader's field reader at its start (its `next`, TextReader's 0x20c), as the
    // game's read does (text_reader_read_line), for the fields read from it after (text_read_field's).
    let reader_next = civ3_gen::harness::game_place(0x00cad530 + 0x20c);
    t.game("text_read_line", g(0, rl(&[&format!("cmp dword ptr [{TEXT_LINES:#x}], 0"), "je 5f", "xor eax, eax",
        &format!("cmp dword ptr [{TEXT_LEFT:#x}], 0"), "je 6f", &format!("dec dword ptr [{TEXT_LEFT:#x}]"),
        "push esi", "push edi", &format!("mov esi, dword ptr [{TEXT_LINES:#x}]"),
        &format!("mov edi, dword ptr [{TEXT_LINE_AT:#x}]"), "4:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al",
        "inc esi", "inc edi", "test al, al", "jnz 4b", &format!("mov dword ptr [{TEXT_LINES:#x}], esi"), "pop edi",
        "pop esi", &format!("mov eax, dword ptr [{TEXT_LINE_AT:#x}]"), &format!("mov dword ptr [{reader_next:#x}], eax"),
        "ret", "6:", "push ecx",
        &format!("mov ecx, dword ptr [{TEXT_LINE_AT:#x}]"), "mov byte ptr [ecx], 0", "pop ecx", "ret", "5:",
        "xor eax, eax", "ret"])).game());
    t.game("text_close", g(0, rl(&["ret"])).game());
    // A line read into the text buffer's pool, for the labels' load's 0x362 of them: none here, which the load
    // only stores.
    t.game("text_read_line_pooled", g(0, rl(&["xor eax, eax", "ret"])).game());
    t.game("language_set", g(1, rl(&["ret"])).game());
    t.game("labels_load", g(0, rl(&["ret"])).game());
    t.game("popup_set_cancel_text", g(1, rl(&["ret"])).game());
    t.game("popup_set_ok_text", g(1, rl(&["ret"])).game());
    t.game("startup_load_art", g(0, rl(&["ret"])).game());
    t.game("fonts_init", g(0, rl(&["ret"])).game());
    t.game("script_set_path", g(1, rl(&["ret"])).game());
    t.game("control_set_default_fonts", g(3, rl(&["ret"])).game());
    t.game("popup_set_heading_fonts", g(3, rl(&["ret"])).game());
    t.game("popup_set_default_fonts", g(4, rl(&["ret"])).game());
    t.game("button_set_default_fonts", g(3, rl(&["ret"])).game());
    t.game("font_table_create", g(5, rl(&["ret 20"])).this().game());
    // A font of the table: font_get's.
    t.game("font_table_get", g(2, l(&[&format!("mov dword ptr [{:#x}], {FONT:#x}", FONT + 4),
        &format!("mov dword ptr [{:#x}], 10", FONT + 8), &format!("mov dword ptr [{:#x}], 12", FONT + 0xc),
        &format!("mov dword ptr [{:#x}], 2", FONT + 0x10), &format!("mov eax, {FONT:#x}"), "ret 8"])).this().game());
    t.game("font_set_default", g(1, rl(&["ret"])).game());
    t.game("window_frame_set_defaults", g(1, rl(&["ret"])).game());
    t.game("ui_styles_init", g(0, rl(&["ret"])).game());
}

pub(crate) fn game_stubs_2(t: &mut Tables) {
    game_stubs_2_0(t);
    game_stubs_2_1(t);
}
