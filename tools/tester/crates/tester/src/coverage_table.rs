//! The blocks of a function's original that no state can reach, with the evidence.

use super::Unreachable;

pub static EXCEPTIONS: &[Unreachable] = &[
    Unreachable {
        name: "voice_transmit_start",
        blocks: &[0x0049BDB5, 0x0049BDCC, 0x0049BDDB, 0x0049BDE3, 0x0049BDF0, 0x0049BDF9, 0x0049BDFF, 0x0049BE10, 0x0049BE1D,
            0x0049BE23, 0x0049BE2F, 0x0049BE46, 0x0049BE48],
        reason: "the paths with DirectPlay Voice up: voice_ready (0x009afa0c) is set only by the voice's start at 0x0049c454, past the CoCreateInstance of DirectPlay Voice's client (0x0049c2e8), which has no class in the remaster (the HLE's CoCreateInstance answers REGDB_E_CLASSNOTREG), and the hand-written start (civ3/net/layer.cpp, voice_start) only clears it",
    },
    Unreachable {
        name: "voice_transmit_to",
        blocks: &[0x0049BD31, 0x0049BD3B, 0x0049BD43, 0x0049BD51, 0x0049BD5A, 0x0049BD60, 0x0049BD76, 0x0049BD7D],
        reason: "the paths with DirectPlay Voice up: voice_ready (0x009afa0c) is set only by the voice's start at 0x0049c454, past the CoCreateInstance of DirectPlay Voice's client (0x0049c2e8), which has no class in the remaster (the HLE's CoCreateInstance answers REGDB_E_CLASSNOTREG), and the hand-written start (civ3/net/layer.cpp, voice_start) only clears it",
    },
    Unreachable {
        name: "voice_transmit_stop",
        blocks: &[0x0049BCFF],
        reason: "the paths with DirectPlay Voice up: voice_ready (0x009afa0c) is set only by the voice's start at 0x0049c454, past the CoCreateInstance of DirectPlay Voice's client (0x0049c2e8), which has no class in the remaster (the HLE's CoCreateInstance answers REGDB_E_CLASSNOTREG), and the hand-written start (civ3/net/layer.cpp, voice_start) only clears it",
    },
    Unreachable {
        name: "remark_group_add",
        blocks: &[0x0058AB03, 0x0058AB07, 0x0058AB0C],
        reason: "a group already listed, and a full list: its one caller, the network layer's static initialiser (0x00499816), adds NetWork's name (0x006857ec, through 0x006857c8) once, to the image's list of MAIN's alone (0x0072d6c4 is 1, 0x0072d6c8 MAIN's 0x0072d74c), and no other code adds a group",
    },
    Unreachable {
        name: "mp_receive_goals",
        blocks: &[0x0047710B, 0x00477121, 0x00477168],
        reason: "the fix-ups of a negative remainder of the ring's indices (`and 0x800000ff`, `jns`): the indices are a ring's start and count, which the ring keeps within 0 to 255 and 0 to 256 (the science advisor's pushes and pops, player.cpp, and the handler's own count from 0, 0x004770be), and the goals message's ring is the sender's copy of a player's (mp_send_goals, 0x00471790); their sums stay below 0x80000000",
    },
    Unreachable {
        name: "mp_session_left_up",
        blocks: &[0x0048BE6D, 0x0048BF0F, 0x0048BF52, 0x0048C01A, 0x0048C06B, 0x0048C0C8, 0x0048C113, 0x0048C185, 0x0048C211,
            0x0048C263, 0x0048C2B2, 0x0048C325, 0x0048C391, 0x0048C3E9, 0x0048C437, 0x0048C486, 0x0048C4DB, 0x0048C536,
            0x0048C5EC, 0x0048C63E, 0x0048C68C, 0x0048C6DB, 0x0048C739, 0x0048C787, 0x0048C7D5, 0x0048C826, 0x0048C877,
            0x0048C8D2, 0x0048C926, 0x0048C977, 0x0048CEA5, 0x0048CF67],
        reason: "the inlined mp_local_player_slot's taking of the screen player where the network object's flag of records by machine (0x0074af7c) is off, after each of the click's 32 reads of it (0x0048be64 to 0x0048cf5e): the flag is set by the object's reset (0x0046834e), which the multiplayer menu's entrance calls (0x0054fe67) before the setup screen's run (0x0054ffce, 0x005502ee), and cleared only at the setup screen's start of the game (0x00494f22), after the run has closed the screen's window (mp_session_run), whose clicks then reach it no more; gen-ui's mp_setup_screen.rs, FLAG_OFF_TOO",
    },
    Unreachable {
        name: "mp_session_name_leader",
        blocks: &[0x0048E790, 0x0048E794, 0x0048E79B, 0x0048E7A5, 0x0048E7B0, 0x0048E7BF, 0x0048E7C1, 0x0048E81A, 0x0048E85E,
            0x0048E862, 0x0048E869, 0x0048E873, 0x0048E87E, 0x0048E88D, 0x0048E88F, 0x0048E8E3, 0x0048E927, 0x0048E92B,
            0x0048E932, 0x0048E93C, 0x0048E947, 0x0048E956, 0x0048E958, 0x0048E9B2, 0x0048E9F6, 0x0048E9FA, 0x0048EA01,
            0x0048EA0B, 0x0048EA16, 0x0048EA25, 0x0048EA27, 0x0048EA84, 0x0048EAC8, 0x0048EACC, 0x0048EAD3, 0x0048EADD,
            0x0048EAE8, 0x0048EAF7, 0x0048EAF9, 0x0048EB49, 0x0048EB97, 0x0048EB9B, 0x0048EBA2, 0x0048EBAC, 0x0048EBB7,
            0x0048EBC6, 0x0048EBC8, 0x0048EC00],
        reason: "each of the six names' default's branch for a null field: the original tests the address of the record's field it takes the default from (lea eax, [ebx+0x90f918], then test eax, eax at 0x0048e73c, and so at 0x0048e800, 0x0048e8cb, 0x0048e994, 0x0048ea66 and 0x0048eb35), an address inside the records' global (mp_player_records, 0x0090f60c, after each record's id) that is never 0, so its branch (from 0x0048e790, 0x0048e85e, 0x0048e927, 0x0048e9f6, 0x0048eac8 and 0x0048eb97) never runs",
    },
    Unreachable {
        name: "biq_government_delete",
        blocks: &[0x0040349B, 0x004034B1, 0x004034BA],
        reason: "a single record's delete: the one caller is the array's resize (0x0059be6a), which passes 3 (0x0059be68), an array; the governments are only that array (the resize's vector constructor, 0x0059beb5, the record's one constructor call)",
    },
    Unreachable {
        name: "unit_type_art_read_ini",
        blocks: &[0x00404E08, 0x00404E0C, 0x00404E17, 0x00404E21, 0x00404E3F, 0x00404E58, 0x00404F60, 0x00404F93, 0x00405020,
            0x00405024, 0x0040502F, 0x00405039, 0x00405057, 0x00405070, 0x004050DF, 0x0040510E, 0x0040516B, 0x0040519E,
            0x00405216, 0x00405248, 0x004052C0, 0x004052F2, 0x004053D9, 0x00405421, 0x00405453, 0x004054B1, 0x004054E3,
            0x004055CB, 0x00405644, 0x004056B0, 0x004056DA, 0x00405746, 0x00405771],
        reason: "the growth of the FLCs' and the frames' lists where a kind reuses an FLC: the kind of the same name that loaded it pushed to both before (unit_type_art_load_flc, 0x004047a9 or 0x00404815, and 0x0040490c or 0x00404982), so they have room, and the art's lists' growth past their first room, which their inlined pushes give 20 entries (0x14): the doubling of a full list and the copy of its array need 20 entries before a push, but the reader runs once on an art unit_art_load_animation has just constructed, its lists empty (0x004063af, unit_type_art_construct at 0x00404360, then its slot 8 at 0x00406466), and pushes at most one entry to each list for each of its 19 kinds (the loops from 0x00404cf9 to 0x0040534a, 0x0040538a to 0x00405539 and 0x00405568 to 0x004057cf); the growth of its other lists past their first room, for the same reason; the names' list, the reader's own, starts empty too (0x00404cc4) and takes one name a kind; a kind's FLC without its data: each FLC of the table is one whose open answered 0 (unit_type_art_load_flc pushes it only then, 0x0040478d), and the open answers 0 only with its data (flc_open, 0x006014e2); the free of a kind's earlier AMB path: the art's constructor clears the 19 paths (0x00404437), the reader runs once on a new art (0x004063af, 0x00406466), and it sets each kind's path at most once, in its kind's turn of the loop (0x00405568 to 0x004057cf); operator new's null for a WAV's sound (0x00405621): out of memory",
    },
    Unreachable {
        name: "unit_type_art_load_flc",
        blocks: &[0x00404758, 0x004047C2, 0x004047F6, 0x0040486D, 0x004048A1, 0x0040492D, 0x0040495F, 0x004049F2, 0x00404A24],
        reason: "the growth of the FLCs', the loaded FLCs' and the frames' lists past their first room: its one caller is the art's INI's reader (0x00404da9), where the art's lists' growth past their first room, which their inlined pushes give 20 entries (0x14): the doubling of a full list and the copy of its array need 20 entries before a push, but the reader runs once on an art unit_art_load_animation has just constructed, its lists empty (0x004063af, unit_type_art_construct at 0x00404360, then its slot 8 at 0x00406466), and pushes at most one entry to each list for each of its 19 kinds (the loops from 0x00404cf9 to 0x0040534a, 0x0040538a to 0x00405539 and 0x00405568 to 0x004057cf); operator new's null for the FLC (0x00404731): out of memory",
    },
    Unreachable {
        name: "unit_type_art_has",
        blocks: &[0x004058A8],
        reason: "the return for an art without its FLCs' table: its callers ask it of an animation's art (Animation::info), which only unit_art_load_animation gives (animation_set_info, 0x0040650a), an art whose INI's reader ran (its slot 8, 0x00406466) or one loaded before; the reader adds an entry, an FLC or null, to the table for each of its 19 kinds (the loop from 0x00404cf9 to 0x0040533a), so the table is never null",
    },
    Unreachable {
        name: "graphsy_delete_object",
        blocks: &[0x1003C0D4],
        reason: "the return for no object: graphsy slots 0x88 to 0x94's callers, the exe's releases of its fonts, palettes, surfaces and sprites (0x0062b710 and the others: civ3/engine/fonts.cpp's font_release, drawing.cpp), call them only where their jgl object is not null, and jgl's own code never calls them",
    },
    Unreachable {
        name: "font_object_text_width",
        blocks: &[0x1003C60C],
        reason: "the width of no text: slot 0x10's callers, the exe's fonts' widths (civ3/engine/fonts.cpp's font_text_width and font_text_width_n, 0x0062b750 and 0x0062b790), return 0 for no text before they call it, and jgl's surfaces draw in the font's HFONT itself (jgl/surface.cpp, select_font)",
    },
    Unreachable {
        name: "graphsy_on_copy_data",
        blocks: &[0x1003CEC9],
        reason: "the call of the copy-data callback (0x10070f38): its only writers are the constructor's member's (0x1003c722), which clears it, and graphsy slot 0x154 (0x1003c184), which nothing calls (#378's trace, tools/tester/data/jgl-areas.toml's unreachable)",
    },
    Unreachable {
        name: "graphsy_keep_mode",
        blocks: &[0x1003B818],
        reason: "the call of slot 0x58 where `keep` is false: slot 0x60's callers are WinMain, which passes 1 (0x0056bf90, its call after \"KeepRes\" and a \"Video Mode\"), and slot 0x5c, which calls it only where its own `keep` is true, which WinMain, its only caller, passes as 0",
    },
    Unreachable {
        name: "animator_destruct",
        blocks: &[0x004EE900, 0x004EE935, 0x004EE967],
        reason: "the erases' moves of the elements after the erased range, the compiler's erase(begin(), end()) of each vector: loops from the vector's last to its last, behind `cmp eax, eax` (0x004ee8f2, 0x004ee92f, 0x004ee95e), which always jumps past them",
    },
    Unreachable {
        name: "error_message",
        blocks: &[0x005CDC5B, 0x005CDC65, 0x005CDC68],
        reason: "save_read_magic's (0x005cdc50, the next function): exit, which never returns (noreturn), is the fatal error's last call (0x005cdc43), and the bytes after it are padding (0x005cdc4b to 0x005cdc4f) that the blocks' search takes for the call's fall-through into the next function",
    },
    Unreachable {
        name: "biq_leader_set_start_unit",
        blocks: &[0x005E4A49, 0x005E4A55],
        reason: "the count's clamps to 1 and to 25: its only caller, biq_leader_assign, pushes a count of 1 (0x005e42dd, civ3/game/biq/leader.cpp)",
    },
    Unreachable {
        name: "text_change_case",
        blocks: &[0x005CDA0B, 0x005CDA1A],
        reason: "the cases 2 (CharUpperA) and 1 (toupper of the first): its callers, player_leader_pronoun's (0x0055a18d, 0x0055a1fd; civ3/game/player_names.cpp), push 0",
    },
    Unreachable {
        name: "main_screen_construct",
        blocks: &[0x004DF2C3],
        reason: "the deletes of the selectable units' nodes: the constructor makes the list empty (0x004df186 to 0x004df192) and its unit holder's unit null (0x004df136), and the one call between, main_screen_select_unit(0, 0) (0x004df200), returns at once for the unit it already has (0x004dba7b, civ3/ui/main_screen.cpp), so the list's first is null at the loop's test (0x004df2bf)",
    },
    Unreachable {
        name: "main_screen_destruct",
        blocks: &[0x004DF3BF, 0x004DF3F6, 0x004DF3FB],
        reason: "the redraw list's erase's move of the elements after the range, a loop from its last to its last behind `cmp eax, eax` (0x004df3b1); and the vector's destructor's destroy of [first, last) (0x004df3ec), after the erase set its last to its first (0x004df3df): between them only the animator's destructor runs (0x004ee8c0), which frees the animator's vectors and destroys its animation (0x004023a0: the animation's sprites and owned object), and the list's only adder is main_screen_redraw_tile (0x004ed0c0)",
    },
    Unreachable {
        name: "list_part_destruct",
        blocks: &[0x0060C04B, 0x0060C056, 0x0060C057, 0x0060C06F, 0x0060C07F, 0x0060C090, 0x0060C09E, 0x0060C0B4, 0x0060C0B7],
        reason: "the rows' base destructor's clear, inlined (0x0060c044 on), of the list that name_list_clear has just emptied (0x0060c01f, civ3/ui/name_list.cpp: its first 0); between them only the list's index and vtables are written (0x0060c026 to 0x0060c03c), so the first is null at the clear's test (0x0060c047), which always skips the walk of the nodes",
    },
    Unreachable {
        name: "luxury_list_destruct",
        blocks: &[0x0041C80F, 0x0041C810, 0x0041C824],
        reason: "the inlined erase(begin, end)'s copy of [end, end): its test of the end against itself (0x0041c80b) always skips it",
    },
    Unreachable {
        name: "luxury_list_construct",
        blocks: &[0x0041C8A6, 0x0041C8B2, 0x0041C8BA, 0x0041C8D6, 0x0041C8D8],
        reason: "the resize to 100 of a vector with storage, and its shrink: the constructor has just made the vector empty (first, last and end none), so its size is 0 and the resize only inserts",
    },
    Unreachable {
        name: "luxury_list_reset",
        blocks: &[0x00425C35, 0x00425CA2, 0x00425CA6, 0x00425CB1],
        reason: "the inlined erase(begin, end)'s copy of [end, end), behind its test of the end against itself (0x00425c33); and the resize's shrink: the reset has just emptied the list (its last set to its first, 0x00425c5d), and its one caller, city_form_draw_luxuries (civ3/ui/city_form_methods.cpp), passes the GOOD count plus one, 1 at least, so the resize only inserts",
    },
    Unreachable {
        name: "luxury_list_at",
        blocks: &[0x00425E9B],
        reason: "the range error: its one caller, city_form_draw_luxuries (civ3/ui/city_form_methods.cpp), asks only for an index below the size of a list with entries",
    },
    Unreachable {
        name: "string_assign",
        blocks: &[0x00426393, 0x004263A7, 0x004263B1, 0x004263BD, 0x004263C2, 0x004263D3, 0x004263D9, 0x00426401, 0x0042640B, 0x0042640F, 0x0042641F, 0x00426421, 0x00426429, 0x00426453, 0x00426475, 0x00426487, 0x0042648F, 0x00426494, 0x0042649A, 0x004264B5, 0x004264DA, 0x004264E5, 0x004264EA, 0x004264F1, 0x004264F8, 0x004264FD, 0x00426501, 0x00426517, 0x0042651B, 0x0042652D, 0x00426535, 0x00426539, 0x00426542, 0x0042654A, 0x00426551, 0x00426556, 0x00426575],
        reason: "every call is a range error's (vector_out_of_range and its copies, 0x0058c305 and alike): the whole of its text's string (at 0, npos), 27 characters in a block of its own that _Grow has just made, to the out_of_range's string, which _Tidy(0) has just emptied; so the strings differ and it shares the text's block, and the length errors, the assignment of a string to itself or of a part, and a copy into a block the string has or takes never run",
    },
    Unreachable {
        name: "string_tidy",
        blocks: &[0x0042658B, 0x00426592, 0x0042659A, 0x0042659F, 0x004265A5],
        reason: "every call is a range error's _Tidy(0) of the out_of_range's string, which the exception's constructor leaves unset (0x0058c2f4 and alike): the release of a block, which only a true flag asks for, never runs",
    },
    Unreachable {
        name: "string_grow",
        blocks: &[0x004265FE, 0x0042660C, 0x00426613, 0x00426618, 0x00426620, 0x0042663E, 0x00426642, 0x00426646, 0x0042664E, 0x00426653, 0x00426668, 0x00426671, 0x00426682, 0x00426686, 0x0042668B, 0x004266A7, 0x004266AF, 0x004266B4, 0x004266D1, 0x004266F3, 0x004266F8, 0x00426700],
        reason: "every call is a range error's _Grow(27, 1) of its text's string, which it has just made empty (0x0058c299 and alike): a string without a block, which takes a new one for the 27 characters; the length past max_size, a block it has or shares, a length of 0 and a call without the trim never come",
    },
    Unreachable {
        name: "popup_choices_destruct_members",
        blocks: &[0x00425905, 0x00425923, 0x00425941, 0x0042595C],
        reason: "the null tests of `this` less 0x20c that its casts to the members compile to: its `this` is the choices' form, 0x20c into the choices, never 0x20c: each of its 78 calls passes a member's address, the choices' form (popup_choices_destruct's 0x00425a3c, civ3/ui/popup_choices_life.cpp, and the deleting destructor's 0x00426d10) or a popup's member at 0x1674 of a popup in a global or in its caller's frame (popup_destruct's 0x00425abb, game_popup_destruct's 0x004273d0 and the inlined destructors of the popups that functions make on their stacks)",
    },
    Unreachable {
        name: "arena_list_destruct",
        blocks: &[0x0042334B, 0x00423354, 0x0042336C, 0x00423379, 0x00423386, 0x00423395, 0x004233A3],
        reason: "the base's inlined clear of a list with a first node: the list's own clear before it (0x004232a9 to 0x0042331f) leaves the first node none whether it found one or not, and what it calls between (the list's slot 4, which frees an item's name, and the items' and nodes' deleting destructors) adds no node",
    },
    Unreachable {
        name: "preferences_scrolled",
        blocks: &[0x0058913D, 0x00589147],
        reason: "a slider other than the main, music and effects ones: the slot's callers are scroll bars telling their parent their own id (scroll_bar_drop, scroll_bar_key, scroll_bar_arrow_click, 0x0060d939, 0x0060dade, 0x0060dff7, and the drag in civ3/ui/scroll_bar_input.cpp), directly or through the dragging slot's window_scroll_notice (0x00589050); the preferences' only scroll bars are the three that preferences_paint makes with ids 2, 1 and 0 (preference_slider, civ3/game/audio_policy.cpp), so the speed's case (0x0058913d) and the others (0x00589147) never run",
    },
    Unreachable {
        name: "unit_rows_out_of_range",
        blocks: &[0x005772A5],
        reason: "the return after the throw: _CxxThrowException (0x0064aa07, its call at 0x005772a0) raises the exception, which the game never catches (docs/ARCHITECTURE.md, \"Exceptions\"), and never returns",
    },
    Unreachable {
        name: "flavor_vector_insert",
        blocks: &[
            0x0052D97F, 0x0052DA14, 0x0052DA1C, 0x0052DA20, 0x0052DAF9, 0x0052DB01, 0x0052DB05, 0x0052DB1B, 0x0052DB5F,
            0x0052DB87, 0x0052DB8F, 0x0052DBAC, 0x0052DBC6, 0x0052DBCE, 0x0052DBD9, 0x0052DBFB, 0x0052DC0C, 0x0052DC2E,
            0x0052DC36, 0x0052DC43, 0x0052DC4B, 0x0052DC5A, 0x0052DC6B, 0x0052DC9D, 0x0052DCA5, 0x0052DCA8,
        ],
        reason: "all but an insert at the end of more flavours than the vector has: its three callers, FLAV's reset, reader and write (0x0052d010, 0x0052d3ed, flavors_write's call in civ3/game/biq/flavor.cpp), insert at `last` the count's flavours beyond the size, only where the size is below the count; so the flavours after the place, which the new block takes (0x0052da14 to 0x0052da20) and the room's moves and fills cover (0x0052daf9 to 0x0052db1b, 0x0052db5f, 0x0052db87 to 0x0052dca8), are none; and a negative new size (0x0052d97f) is a count past what the heap holds, whose copies the original then writes past its block of none",
    },
    Unreachable {
        name: "flavor_vector_erase",
        blocks: &[0x0052DCDA, 0x0052DCE0, 0x0052DCF2, 0x0052DD03, 0x0052DD32, 0x0052DD67],
        reason: "all but an erase of the flavours from the count's to the end: its three callers, FLAV's reset, reader and write (0x0052d03d, 0x0052d427, flavors_write's call in civ3/game/biq/flavor.cpp), erase (first + count, last) only where the size is above the count; so nothing after the range moves down (0x0052dcda to 0x0052dd32) and the range is never empty (0x0052dd67)",
    },
    Unreachable {
        name: "lava_out_of_range",
        blocks: &[0x004F73B5],
        reason: "the return after the throw: _CxxThrowException (0x0064aa07, its call at 0x004f73b0) raises the exception, which the game never catches (docs/ARCHITECTURE.md, \"Exceptions\"), and never returns",
    },
    Unreachable {
        name: "id_list_clear",
        blocks: &[0x004C926D, 0x004C9271],
        reason: "an object deleted at once through its vtable, for a flag of 0: every caller, all hand-written, passes 1, its objects to the deferred deletion (the citizens' renewal, civ3/game/city.cpp; the new game's, civ3/game/new_game.cpp; the start's, civ3/game/start_up.cpp)",
    },
    Unreachable {
        name: "flavor_set_defaults",
        blocks: &[0x0052CB59, 0x0052CC1F, 0x0052CC3C, 0x0052CC40, 0x0052CC5A, 0x0052CC69, 0x0052CC72, 0x0052CC7F, 0x0052CC9A],
        reason: "its inlined resize of the relations to seven, as int_vector_resize's: a capacity past 0x7fffffff (0x0052cb59); the insert at the end, whose move of the elements after the place (0x0052cc1f) and branch for elements after it (0x0052cc3c to 0x0052cc7f) never run; and the shrink's erase of [end, end) (0x0052cc9a)",
    },
    Unreachable {
        name: "int_vector_resize",
        blocks: &[0x005767DD, 0x005768AA, 0x005768CA, 0x005768CE, 0x005768E8, 0x005768F7, 0x00576900, 0x00576904, 0x0057690F, 0x0057693A],
        reason: "a capacity past 0x7fffffff elements (0x005767dd), whose fill of so many ints would run past any block; and the inlined insert at the end and erase from it: the growth inserts at the end (0x00576865 compares the end with itself), so its move of the elements after the place never runs (0x005768aa) nor its branch for elements after it (0x005768ca to 0x0057690f, which also needs a count of 0 that the size's test before excludes), and the shrink's erase copies [end, end) (0x0057693a)",
    },
    Unreachable {
        name: "lava_resize",
        blocks: &[0x0058BFDD, 0x0058C0A6, 0x0058C0CC, 0x0058C0D4, 0x0058C0EE, 0x0058C103, 0x0058C10C, 0x0058C110, 0x0058C121, 0x0058C14C],
        reason: "the same as int_vector_resize's for its pairs: a capacity past 0x7fffffff (0x0058bfdd); the inlined insert at the end, whose move of the elements after the place (0x0058c0a6) and branch for elements after it (0x0058c0cc to 0x0058c121) never run; and the shrink's erase of [end, end) (0x0058c14c)",
    },
    Unreachable {
        name: "lava_at",
        blocks: &[0x004F72CB],
        reason: "the range error: its one call, world_climate's (0x004f4525, civ3/game/world_turn.cpp), comes after the resize of the lava to its three tiles (0x004f44f2) and asks for one of them, and the resize's operator new fails only where the heap runs out",
    },
    Unreachable {
        name: "vector_out_of_range",
        blocks: &[0x00576DA5],
        reason: "the return after the throw: _CxxThrowException (0x0064aa07, its call at 0x00576da0) raises the exception, which the game never catches (docs/ARCHITECTURE.md, \"Exceptions\"), and never returns",
    },
    Unreachable {
        name: "name_list_base_construct",
        blocks: &[0x00401051],
        reason: "a complete object's vbtable and arena object: its two callers construct their derived lists, whose constructors made the virtual base, and push 0 (main_screen_go_to_city_popup at 0x004eba13, main_screen_cities_popup at 0x004ecc25, ebx and ebp cleared at 0x004eb9e0 and 0x004ecbf1); file_browser_list, hand-written, inlines its calls",
    },
    Unreachable {
        name: "main_screen_box_action",
        blocks: &[0x004EAAB9, 0x004EAAC2, 0x004EAAD6, 0x004EAADA],
        reason: "the right button's Civilopedia pages: its one caller, city_espionage_menu (0x004c1cfc, civ3/ui/main_screen_tile_menu.cpp), passes the left button, 0",
    },
    Unreachable {
        name: "unit_id_list_insert",
        blocks: &[0x004EDD77, 0x004EDDBB, 0x004EDDDD],
        reason: "operator new's null (0x004edd77, 0x004eddbb), after which the code writes through it (0x004edd7c, 0x004eddc4): the game does not survive a failed allocation; and an empty list (0x004edddd): its one caller, main_screen_select_unit (0x004dbc85), inserts at its cursor, a node of the list, in a loop that stops on none",
    },
    Unreachable {
        name: "menu_unit_items_resize",
        blocks: &[
            0x004ED3BE, 0x004ED3E7, 0x004ED451, 0x004ED555, 0x004ED55D, 0x004ED59E, 0x004ED5A2, 0x004ED5BD, 0x004ED5CA,
            0x004ED5DC, 0x004ED5DF,
        ],
        reason: "its one caller, main_screen_open_right_click_menu (0x004e8ad1), resizes the list it has just emptied (0x004e8ab5) to at least 2: the list always has storage, its constructor's 0x400 items (0x004e8801), which nothing frees (0x004ed3be, 0x004ed3e7); an empty list keeps no items to move or drop (0x004ed555 to 0x004ed5df); and a new capacity past 0x7fffffff items (0x004ed451) would need a count past any block",
    },
    Unreachable {
        name: "animator_forget_unit",
        blocks: &[
            0x004EF7EC, 0x004EF825, 0x004EF839, 0x004EF83D, 0x004EF841, 0x004EF849, 0x004EF860, 0x004EF864, 0x004EF86D,
            0x004EF878, 0x004EF87A, 0x004EF889, 0x004EF88B, 0x004EF90C, 0x004EF917, 0x004EF94C, 0x004EF959, 0x004EF967,
            0x004EF96B, 0x004EF985, 0x004EF994, 0x004EF99B, 0x004EF9A8, 0x004EF9C8,
        ],
        reason: "the inlined vector code of a battle unit it found: a found one is in [first, last), so the vector has storage (its two tests of none, 0x004ef7ec and 0x004ef825) and its size n is at least 1, so the resize to n - 1 never grows it (0x004ef839 to 0x004ef9ab, the inserts with and without new storage) and its shrink copies [last, last), which its test of the end against itself (0x004ef9c4) skips",
    },
    Unreachable {
        name: "campaign_entries_resize",
        blocks: &[
            0x004AAC12, 0x004AAC3E, 0x004AAC84, 0x004AACB2, 0x004AAD72, 0x004AAD8D, 0x004AADF9, 0x004AAE01, 0x004AAE4E,
            0x004AAE52, 0x004AAE70, 0x004AAE89, 0x004AAEA1, 0x004AAEAA, 0x004AAEBC, 0x004AAEBF,
        ],
        reason: "all but a resize of a vector without storage to ten: its one caller, the record's constructor (campaign_record_construct, 0x004a89d0, civ3/game/hall_of_fame.cpp), has just made the vector empty (first, last and end none) and asks for CampaignEntries::least, 10; so the sizes of a vector with storage (0x004aac12, 0x004aac3e, 0x004aac84), the negative length (0x004aacb2), the inserts into room it has (0x004aad72 to 0x004aae43) and the shrink (0x004aae4e to 0x004aaec4) never run",
    },
    Unreachable {
        name: "replay_add_first_turn",
        blocks: &[0x0058B084, 0x0058B0AA],
        reason: "a turn the heap had no memory for, which the original then writes through at null (0x0058b086) and crashes, and a list's head whose previous node is none: the log's head is linked to itself when made (replay_construct, civ3/game/replay.cpp) and its nodes' links are set as each is added, never cleared while the log lives",
    },
    Unreachable {
        name: "campaign_entries_reset",
        blocks: &[0x004A884D, 0x004A8977, 0x004A8979],
        reason: "the erase of the whole vector and the shrink of the resize after it: the inlined erase(begin, end) copies [end, end), which its test of the end against itself (0x004a8847) skips, and leaves the size 0, never 10 or more, so the resize to ten never takes its shrinking path (0x004a8977 to 0x004a8998)",
    },
    Unreachable {
        name: "military_advisor_construct",
        blocks: &[0x00573DE6, 0x00573E11, 0x00573EA5, 0x00573EDC],
        reason: "the inserts and the shrinks of its two tables as it first sizes them: its one caller is the screen's static initializer (military_advisor_initialize, 0x0056da60), which the C runtime's start-up runs before any scenario is read, when the unit types' count is 0; and it has just made each table empty (first, last and end null, 0x00573d91 and 0x00573e4d), so their size is 0 (unit_rows_size, 0x00576db0, gives 0 without an array): never below 0 to insert (0x00573de4, 0x00573ea3) nor above it to shrink (0x00573e0f, 0x00573eda), unsigned compares",
    },
    Unreachable {
        name: "unit_row_reset",
        blocks: &[0x005778AD, 0x005778AE, 0x005778BC],
        reason: "the inlined erase(begin, end) of the row's vector copies [end, end): its loop starts at the end it compares with (0x005778a7 moves the end into eax, 0x005778a9 compares eax with it), so it never runs",
    },
    Unreachable {
        name: "game_has_setup_kind",
        blocks: &[0x0053929B, 0x005392A4],
        reason: "the kind of bit 0, a map of more than eight civilizations: every call pushes 2 (0x00424a0f, 0x0049352c, 0x0049383d, 0x00493a37, 0x00493ae1, 0x004f1691, 0x0054e3d1, 0x00582f31, 0x00593453, 0x0059f03e, 0x005ba77c)",
    },
    Unreachable {
        name: "foreign_advisor_destruct",
        blocks: &[0x0052E396],
        reason: "the null test of its `this` that the cast to its DataIO base (0x5b8) compiles to: its callers pass the screen, never null: the static destroyer the global's address (0x0052e220), the deleting destructor (0x00533ea0, slot 0 of the screen's vtable, and the thunks 0x00535ac0 and 0x00535ad0 of its other bases' vtables) the object whose vtable the virtual call read",
    },
    Unreachable {
        name: "menu_unit_items_construct",
        blocks: &[0x004E87B2, 0x004E87D1, 0x004E87D9, 0x004E8808, 0x004E880A],
        reason: "the resize of a list with room: the constructor clears the list's first (0x004e878a) just before it tests it (0x004e87ae), so its resize to 0x400 always starts from an empty list",
    },
    Unreachable {
        name: "menu_unit_items_erase",
        blocks: &[0x004EDB94, 0x004EDB9A, 0x004EDBC5],
        reason: "the copy of the items after the erased ones: its callers erase to the list's last (main_screen_open_right_click_menu, 0x004e8ac0), or from the 0x400th item of a list with more (the constructor, 0x004e8814, of a list it has just made with 0x400: menu_unit_items_construct's own exception), so nothing follows",
    },
    Unreachable {
        name: "main_screen_ambient_sound",
        blocks: &[0x004D7EEB],
        reason: "the remainder of a negative number by 8: rand never gives one (its result is `state >> 16 & 0x7fff`, civ3/crt's rand)",
    },
    Unreachable {
        name: "main_screen_timer_tick",
        blocks: &[0x004EE79D],
        reason: "a timer without its screen: both timers of the tick pass the main screen as its user, the screen's constructor (0x004f66f1, the global main_screen) and the ambient sound's (0x004d7f7e, its `this`), and the timer calls it with its user",
    },
    Unreachable {
        name: "main_screen_mode_reset",
        blocks: &[0x004DF597, 0x004DF59E],
        reason: "the mode's path after its target: the reset clears the mode before it (0x004df534, where it is not already 0), and main_screen_mode_target, which runs between, writes only the target's flag (0x2e1ac) of the screen, so the mode it tests (0x004df58d) is always 0",
    },
    Unreachable {
        name: "path_finder_find_tile",
        blocks: &[0x0052BE53, 0x0052BE5C, 0x0052BE78, 0x0052BE80, 0x0052BFEF, 0x0052C056],
        reason: "a tile search of a range other than 0, and one not of the overlays as the player knows them: its only caller is path_finder_find (0x0052c78a) for kinds with bit 4, which only the bombard's check passes (unit_check_bombard_target, civ3/game/unit_strikes.cpp: kinds 0x2007 or 0x2207, range 0, known-only 1; the other callers' kinds, the retreat's 0x101, the airdrop's 1, the airlift's 0x1002, the precision strike's 2 and the rebase's 0x403, lack it), so its one place is neighbor_offset's 0, the target itself, which never wraps (0x0052be53 to 0x0052be80), the range's count of places is never 0 (0x0052c056), and the features' second chance (0x0052bfef to 0x0052c045) never runs",
    },
    Unreachable {
        name: "continent_item_delete",
        blocks: &[0x005D8C5D, 0x005D8C77, 0x005D8C80],
        reason: "the vector deleting destructor's array path (flags with bit 1), which the item's slot 0 never takes: its callers are the calls of a list item's slot 0, which all pass 1: the landmass list's destructor (0x004c96f5, civ3/game/map_life.cpp), the deferred deletion's sweep in deferred_deletions_flush (0x005b0529), and the save's and the scenario's lists' (civ3/game/save_body.cpp, civ3/game/scenario_life.cpp); a list's item is one object, never an element of new[]'s array",
    },
    Unreachable {
        name: "scenario_record",
        blocks: &[0x00599642, 0x0059964D, 0x00599654, 0x0059965F, 0x0059966E, 0x00599676, 0x0059967A, 0x00599685, 0x00599699, 0x005996A8, 0x005996B0, 0x005996B4, 0x005996BF, 0x005996D3, 0x005996E0, 0x00599706, 0x00599727, 0x0059972E, 0x00599739, 0x0059974C, 0x00599754, 0x00599758, 0x00599763, 0x00599771, 0x00599780, 0x00599788, 0x0059978C, 0x00599797, 0x005997B1, 0x005997BE, 0x005997C9, 0x005997D4, 0x005997DA, 0x005997E5, 0x005997EC, 0x005997F7, 0x00599806, 0x0059980E, 0x00599812, 0x0059981D, 0x00599836, 0x00599845, 0x0059984D, 0x00599851, 0x0059985C, 0x00599871, 0x0059987E, 0x00599889, 0x00599898, 0x005998A0, 0x005998A4, 0x005998AF, 0x005998C9, 0x005998D0, 0x005998DB, 0x005998EA, 0x005998F2, 0x005998F6, 0x00599901, 0x0059991A, 0x00599929, 0x00599931, 0x00599935, 0x00599940, 0x0059995A, 0x00599969, 0x00599971, 0x00599975, 0x00599980, 0x005999B0, 0x005999B2, 0x005999B9, 0x005999C0, 0x005999CB, 0x005999D8, 0x005999E3, 0x005999F2, 0x005999FA, 0x005999FE, 0x00599A09, 0x00599A1C, 0x00599A2B, 0x00599A33, 0x00599A37, 0x00599A42, 0x00599A5D, 0x00599A68, 0x00599A77, 0x00599A7F, 0x00599A83, 0x00599A8E, 0x00599AC1, 0x00599AE4, 0x00599AF3, 0x00599AFB, 0x00599AFF, 0x00599B0A, 0x00599B1F, 0x00599B2A, 0x00599B30, 0x00599B3B, 0x00599B42, 0x00599B4D, 0x00599B5C, 0x00599B64, 0x00599B68, 0x00599B73, 0x00599B8A, 0x00599BA1, 0x00599BAA, 0x00599BAF, 0x00599BB8, 0x00599BC0, 0x00599BC5, 0x00599BCD, 0x00599BD2, 0x00599BD6, 0x00599BE1, 0x00599BF2, 0x00599C01, 0x00599C09, 0x00599C0D, 0x00599C18, 0x00599C2E, 0x00599C3D, 0x00599C45, 0x00599C49, 0x00599C54, 0x00599C62, 0x00599C69, 0x00599C70, 0x00599C77, 0x00599C7F, 0x00599C8A, 0x00599C8E, 0x00599C92, 0x00599C9A, 0x00599CB1, 0x00599CBC, 0x00599CC0, 0x00599CC4, 0x00599CCC, 0x00599CD5],
        reason: "the sections other than GOOD and TERR, and an index past a section's count: its one caller is the map's slot 0x8c (map_scenario_record, 0x005d90d0), whose callers ask only GOOD and TERR (the original's pushes of their FOURCCs before its calls, 0x004e54c3, 0x005e9a22 and the others; map_placement.cpp, map_queries.cpp, map_slots.cpp and map_rivers.cpp), for the count (-1) or an index below it (a tile's resource or terrain type, a loop over the count); the other FOURCCs in the code are the section writers' (0x00597147 to 0x00597dc4), which write them to the file",
    },
    Unreachable {
        name: "place_vector_insert",
        blocks: &[0x004ED69F, 0x004ED703, 0x004ED70B, 0x004ED70F, 0x004ED713, 0x004ED71D, 0x004ED7B4, 0x004ED7B8, 0x004ED7BC, 0x004ED7C4, 0x004ED7F9, 0x004ED804, 0x004ED816, 0x004ED81A, 0x004ED82B, 0x004ED82F, 0x004ED833, 0x004ED83D, 0x004ED848, 0x004ED857, 0x004ED860, 0x004ED864],
        reason: "an insert of other than one place at the list's end: its one caller, main_screen_redraw_tile (0x004ed105), inserts one place at the list's last (its 8), so the moves of the places after the position are empty (0x004ed703 to 0x004ed71d, 0x004ed7b4 to 0x004ed7c4, 0x004ed7f9 and 0x004ed804), the fit of the places in the room left never runs (0x004ed816 to 0x004ed864), and the new length, the size plus the larger of the size and 1, is never negative (0x004ed69f)",
    },
    Unreachable {
        name: "map_add_victory_location",
        blocks: &[0x005D910A, 0x005D910E, 0x005D9116, 0x005D911E, 0x005D9125, 0x005D912C, 0x005D9148, 0x005D9191, 0x005D9193, 0x005D91A5, 0x005D91AE, 0x005D91BA, 0x005D91C4, 0x005D91D2, 0x005D91E9, 0x005D91F3, 0x005D9208, 0x005D920E, 0x005D9212, 0x005D9219, 0x005D921F, 0x005D9247, 0x005D924D, 0x005D9254, 0x005D926A, 0x005D926E, 0x005D9294, 0x005D9299, 0x005D929F, 0x005D92A6, 0x005D92AD, 0x005D92B5, 0x005D92C6, 0x005D9365, 0x005D9378, 0x005D93A5],
        reason: "both of its callers pass -1 for a new victory location (map_place_scenario_camps' 0x005d21e0, civ3/game/map_scenario.cpp, and player_start's 0x00567c80, civ3/game/player_start.cpp): the paths of a given id, with the constructor they inline, run in no game; nor does operator new's null result, after which it returns 0 (out of memory)",
    },
    Unreachable {
        name: "map_destruct",
        blocks: &[0x005DC8E1],
        reason: "the null test of its `this` that the cast to its WRLD record's DataIO compiles to: its one caller is the map's deleting destructor (0x005d8a53), which passes its own `this`, a map that the map's vtable (0x00670144) or its DataIO's vtable thunk (0x005dc270, the DataIO less 0x1f4) is called on, never null",
    },
    Unreachable {
        name: "map_object_destruct",
        blocks: &[0x005952B2],
        reason: "the null test of its `this` that the cast to the list item compiles to: its callers pass a landmass, building or victory location they hold, never null: the deleting destructors' `this` (0x005d8c8a, 0x005da8e3; 0x005e1060's item less 0x1c, reached only through the item's vtable 0x00670508), the array iterators' elements of new[]'s arrays (0x005d8c6d, and as the destructor of 0x005d8ba0's and 0x005d8f80's constructions) and two unwind funclets (0x00661170, 0x00662cc0), which never run",
    },
    Unreachable {
        name: "flak_units_construct",
        blocks: &[0x005B2609],
        reason: "the range error's throw (0x005b2609 to the throw at 0x005b265e), of a slot past the vector's size: the vector's insert of the four slots (0x005b25d3) gives it storage of four, which only a failed allocation at startup, out of memory, does not, and nothing changes it before the four subscripts (0x005b25da to 0x005b25f4)",
    },
    Unreachable {
        name: "unit_escorters_reset",
        blocks: &[0x005B239A, 0x005B23CB, 0x005B23CC, 0x005B23DA, 0x005B23FA],
        reason: "an escorters' vector without storage, and the copy of an empty range: the unit's constructor resets the vector to ten slots (unit_base_construct, civ3/game/unit.cpp), which allocates them, a failed allocation ending the game in int_vector_insert's copy into it, and only the destructors free them (unit_base_destruct, unit_escorters_destruct; the resizes of a read, unit_escorters_read, and of an add keep the storage), so the size of none (0x005b239a, from 0x005b2385 and its repeat at 0x005b2396) and the count of none after the fill wrote through it (0x005b23e9, 0x005b23fa) never are; and the inlined erase down to ten copies the elements from last to last (0x005b23c2 starts its source at last), none (0x005b23cb to its end at 0x005b23da)",
    },
    Unreachable {
        name: "unit_escorters_add",
        blocks: &[0x005B229E, 0x005B22BC, 0x005B22D2, 0x005B22E6, 0x005B2307, 0x005B230B, 0x005B2319, 0x005B2349],
        reason: "an escorters' vector without storage, and the erase of a resize to one more: the vector always has storage (unit_escorters_reset's entry has the evidence), so its sizes of none (0x005b22bc, 0x005b22d2, 0x005b22e6) and the counts of none after a write through it (0x005b2290 then 0x005b229e; 0x005b233f then 0x005b2349) never are; and the resize to the size plus one erases (0x005b22de, unsigned) only for a size of 0xffffffff, which (last - first) >> 2 of a vector whose last is not below its first never gives (0x005b2307 to 0x005b2335)",
    },
    Unreachable {
        name: "city_rate_commerce",
        blocks: &[0x004ACAF7, 0x004ACAFF, 0x004ACB2E, 0x004ACB43],
        reason: "the kind 1 path and its science age: its one caller, city_recompute_happiness (0x004bd0c9), passes kind 0 and no science age (both ebp, 0)",
    },
    Unreachable {
        name: "city_buildings_write",
        blocks: &[0x004BCC42],
        reason: "the DataIO write's failure, which needs no block or a size below 1: the buildings' block is their count's dword, which city_base_construct sets (0x004ac611) and no later set_block of theirs changes",
    },
    Unreachable {
        name: "city_specialist_commerce",
        blocks: &[0x004AC9FF, 0x004ACA2E],
        reason: "the science age's quarter more: every caller passes 0 for it (city_recompute_happiness 0x004bd0be, the players' 0x0055d593, 0x0055d856, 0x0055db43, 0x00562251, 0x00566195, 0x00569ed5)",
    },
    Unreachable {
        name: "unit_shield_cost",
        blocks: &[0x005BC960],
        reason: "a tenth of the cost: its only call (0x0044a9f2, unit_escorts_needed's, civ3/game/ai_units.cpp) pushes 0",
    },
    Unreachable {
        name: "count_units_at_unit",
        blocks: &[0x005A6038],
        reason: "no unit (null): its recompiled callers pass a unit they read fields of first, this of unit_ai_move_artillery's helpers (0x00464270, 0x00465b00, 0x00466290, esi from ecx) and a unit of the list it tested not null (0x00445730, edi from 0x00445779, tested at 0x00445788), and the hand-written ones (civ3/game/ai_units.cpp, ai_fleet.cpp, ai_production.cpp) a unit's view they read first",
    },
    Unreachable {
        name: "aerial_view_mouse_move",
        blocks: &[0x004154A0, 0x004154D0, 0x004154D8, 0x004154F8, 0x004154FF, 0x00415506, 0x0041550B, 0x00415527],
        reason: "the branch of no building under the mouse (hovered -1): hovered is -1 there only where the hit map's pixel was 255 (0x00415453; the hit map is of 8 bits, aerial_view_open's surface_init at 0x00407875, whose pixels surface_get_pixel gives as 0 to 255), whose test cleared the city cursor already (0x0041547b), so the arrow's two calls after it never find it set; and the sound's choice there is for a building of the scenario's, which -1 is not (0x004154cc)",
    },
    Unreachable {
        name: "civilopedia_tech_draw_link",
        blocks: &[
            0x004D2227, 0x004D224E, 0x004D227D, 0x004D22FD, 0x004D2308, 0x004D2359, 0x004D237E, 0x004D2386, 0x004D23B5, 0x004D23CC,
            0x004D23D6, 0x004D2409, 0x004D240C, 0x004D2416, 0x004D2444, 0x004D2483, 0x004D24A9, 0x004D24B1, 0x004D24DD, 0x004D24F4,
            0x004D24FE, 0x004D2532, 0x004D2535, 0x004D253F, 0x004D256D, 0x004D25D8, 0x004D2601, 0x004D2622,
        ],
        reason: "every style but 5: its one call (0x004d1ca8, the tech's page) asks for style 5 (0x004d1c9a)",
    },
    Unreachable {
        name: "civilopedia_tech_icon",
        blocks: &[0x004D2789],
        reason: "the null test of the form that its cast to the form's surface compiles to: an entry's small picture is drawn by its label on the Civilopedia itself (0x004cdc0c and 0x004d220e push its address), and by the lists of a section's page (0x004d5ea0, their item's hook) on the list's own window, an address in the list (0x00423ed1)",
    },
    Unreachable {
        name: "city_form_init",
        blocks: &[0x004170D9, 0x004170E4, 0x004170EB, 0x004170F1, 0x004174CB],
        reason: "the citizens' row of a city's size, and the null test of the production queue's window that the form's cast compiles to: its one call (0x004c8e5d) is the scenario's start-up's, which the scenario's run (0x004c9189), called once by WinMain (0x0056c4fe), runs before any city screen opens, so the city is the one the screen's constructor cleared (0x00416691); and the window is the global city_form's member at 0x9134, never null",
    },
    Unreachable {
        name: "luxury_list_sort",
        blocks: &[0x00425D3C, 0x00425D64, 0x00425D82, 0x00425DBD, 0x00425DE7, 0x00425E05, 0x00425E35],
        reason: "the vector::at checks' throws (0x00425ee0) and the size of no storage within a pass: a pass runs only where the list has storage (0x00425d06) and reads the entries k and k + 1 of k below the size less one (0x00425d49), and nothing in the sort changes the storage or the size",
    },
    Unreachable {
        name: "city_form_building_icon",
        blocks: &[0x0042570A],
        reason: "a large icon: every caller passes `large` 0 (the culture advisor's, civ3/ui/advisor_culture.cpp; the domestic advisor's, civ3/ui/advisor_domestic.cpp; the Civilopedia's buildings, civ3/ui/civilopedia_buildings.cpp; the production menu, civ3/ui/city_production_menu.cpp), and no recompiled code calls it",
    },
    Unreachable {
        name: "city_form_draw_citizens",
        blocks: &[0x0042492C],
        reason: "a null screen's surface: its only callers, tutorial_city_screen_lessons's three calls (0x005b1990, 0x005b1a2e, 0x005b1aa7), pass the global screen (mov ecx, 0x740a00)",
    },
    Unreachable {
        name: "city_citizen_menu",
        blocks: &[
            0x004BF0DE, 0x004BF0E5, 0x004BF1D5, 0x004BF20A, 0x004BF20C, 0x004BF21B, 0x004BF223, 0x004BF261,
            0x004BF278, 0x004BF288, 0x004BF2A1, 0x004BF2BC, 0x004BF2C5, 0x004BF2E4, 0x004BF2F3, 0x004BF2FD,
            0x004BF308, 0x004BF316, 0x004BF336, 0x004BF364, 0x004BF37F, 0x004BF389, 0x004BF38D, 0x004BF395,
            0x004BF39D, 0x004BF3A4, 0x004BF3AB, 0x004BF3B6, 0x004BF3CF, 0x004BF3DA, 0x004BF3DF, 0x004BF3F3,
            0x004BF3F7, 0x004BF407, 0x004BF41F, 0x004BF441, 0x004BF44F, 0x004BF453, 0x004BF45D, 0x004BF461,
            0x004BF469, 0x004BF471, 0x004BF478, 0x004BF48D, 0x004BF4A3, 0x004BF4AE, 0x004BF4B2, 0x004BF4CC,
            0x004BF4F7, 0x004BF505, 0x004BF509, 0x004BF513, 0x004BF517, 0x004BF51F, 0x004BF527, 0x004BF52E,
            0x004BF543, 0x004BF553, 0x004BF55E, 0x004BF562, 0x004BF57C, 0x004BF592, 0x004BF596, 0x004BF5A0,
            0x004BF5A4, 0x004BF5AC, 0x004BF5B4, 0x004BF5BB, 0x004BF5C2, 0x004BF5CD, 0x004BF5D4, 0x004BF5ED,
            0x004BF5F1, 0x004BF5FC, 0x004BF600, 0x004BF609, 0x004BF60D, 0x004BF61D,
        ],
        reason: "the conversion to a specialist, the menu's item 6: the menu adds it only where the fourth argument's byte is set (0x004bf0dc, else the item's add at 0x004bf104 is skipped), and the function's two calls, the domestic advisor's (0x0051fe2d, 0x0051fe4d), pass 0 (0x0051fe26 pushes 0; 0x0051fe45 clears eax, pushed at 0x0051fe49), so no item 6 is offered and the menu's choice (0x004bf18e) never is 6: the blocks reached only through 0x004bf0de and 0x004bf1d5",
    },
    Unreachable {
        name: "city_form_poll",
        blocks: &[0x00416122, 0x0041612B, 0x00416137, 0x0041614A, 0x00416154],
        reason: "the debug bits' test of another's city and the close: in a network game (0x004160f8), is_multiplayer answers so again (0x00416119), as it reads multiplayer_state, which nothing writes between the two calls; and the close's test is reached otherwise only with no city, which the poll never sees: window_run_modal polls the form (0x006054b0) only while it is the modal window, which city_form_show makes it after setting the city (0x0042173c), and city_form_close closes its window (0x00421b3a) before it clears the city (0x00421bd1), after which the loop ends (0x006054c9)",
    },
    Unreachable {
        name: "main_screen_init",
        blocks: &[0x004E2BC9],
        reason: "the colour of a child form without a jgl surface: window_create made the form just before (0x004e2baa), whose surface_init gives it one, and leaves it null only where jgl's create fails, which these states, holding allocations as the interface's do (common.rs, hold_allocations), never make: see trade_paint's",
    },
    Unreachable {
        name: "diplomacy_form_init",
        blocks: &[0x00504D1B, 0x00504D5B],
        reason: "the deletion of the old tables of the cities and the units: its one call (0x004c8e67) is the scenario's start-up's, which runs once as the game starts (0x004c9189, from WinMain's one call at 0x0056c4fe), and finds them as the screen's constructor cleared them (0x0050460f, 0x00504615)",
    },
    Unreachable {
        name: "advisor_word",
        blocks: &[0x0042B2F9],
        reason: "the answer for no advisor (6): its one call (0x0049e201) is in advisor_draw, which has already left (0x0049e101) for a screen whose slot 0x170, a constant of its class, gives 6",
    },
    Unreachable {
        name: "demographics_draw",
        blocks: &[0x004FD27F, 0x004FD298],
        reason: "the null test of its `this` that the form's cast compiles to: it is called through the screen's vtable (0x0066bf68) on demographics_screen, never null",
    },
    Unreachable {
        name: "hall_of_fame_draw",
        blocks: &[0x0053FBBF, 0x0053FBFD],
        reason: "the null tests of its `this` that the two casts to the form's surface compile to: it is slot 0x58 of hall_of_fame_vtable (0x0066d248), which only hall_of_fame_construct installs (0x0053f4e3), on the global hall_of_fame (its static initializer's 0x0053f411), so every call through the vtable is on that global, never null",
    },
    Unreachable {
        name: "surface_draw_string",
        blocks: &[0x005419AB],
        reason: "the return for no text: its two callers, hall_of_fame_draw_heads's last two heads, pass the buffer they copied the head into (0x00cab2d8, pushed at 0x0054102e and 0x005410bb, the calls 0x00541037 and 0x005410c4), never null",
    },
    Unreachable {
        name: "advisors_draw",
        blocks: &[0x0049D918, 0x0049D956, 0x0049D963, 0x0049D967, 0x0049D976, 0x0049D98F, 0x0049D997, 0x0049D9B0],
        reason: "the tiled background of a screen past the six: the form's current screen (0x2510) is set only to 0 (0x0049df72, 0x004fb912), to 4 (0x0051fda8), to F1 to F6's and a tab's 0 to 5 (0x0049d330, 0x0049d640), and to advisors_open's argument, which every call passes as 0 to 5 (0x004e0a96 to 0x004e0b1d, constants; 0x00555d91, a stored index it tests below 6)",
    },
    Unreachable {
        name: "mp_session_add_line",
        blocks: &[0x004914c4, 0x004914f8, 0x0049151f, 0x00491528, 0x00491530],
        reason: "the signed modulo's fix-ups of a negative and the drop of the first line where 0x100 or more are shown: the ring's next and first lines are only the staging screen's reset's (0x00486153, 0x00486159) and this function's own, modulo 0x100 (0x004914bd, 0x004914d1), so the next plus one is never negative and the lines shown, (next - first + 0x100) modulo 0x100 (0x004914ec), are 0 to 0xff, below 0x100 (0x00491517)",
    },
    Unreachable {
        name: "mp_send_records",
        blocks: &[0x0048f7fe, 0x0048f81c, 0x0048f823, 0x0048f83d, 0x0048f846, 0x0048f8cc, 0x0048f8da, 0x0048f8e9, 0x0048f8f2,
            0x0048f8fc, 0x0048f901, 0x0048f906, 0x0048f911, 0x0048f91b, 0x0048f923, 0x0048f92b, 0x0048f944],
        reason: "mode 2's mark and every send: its one call, the staging screen's poll's (0x0048ba36), pushes mode 1 (0x0048ba2c) and no slot or tail jump holds it, so the records go only where mp_records_pending is set (0x0048f80f), which only mode 2 sets (0x0048f7fe); the global lies past the exe's raw data, the loader's 0, and the indexed writes beside it, mp_slot_words' two arrays of 8 that end at it, take indices 0 to 7 (0x00468fe6, 0x0047b34f, 0x00495eb6, 0x00495ed0)",
    },
    Unreachable {
        name: "mp_records_take_leaders",
        blocks: &[0x00493e48, 0x00493e52],
        reason: "the second and later characters' compare of a leader's name with str_none, which is empty (0x0073da38, a NUL): a name whose first character is the NUL equals it at once (0x00493e44, 0x00493e46 jumps past), and any other differs at its first (0x00493e40, 0x00493e42), so the loop never reaches its second character",
    },
    Unreachable {
        name: "mp_lobby_connect_gamespy",
        blocks: &[0x0047ee60, 0x0047ef95, 0x0047ef9f, 0x0047f059, 0x0047f108, 0x0047f127, 0x0047f15c, 0x0047f164, 0x0047f186, 0x0047f191],
        reason: "the dropped SDK's answers (civ3/libs/gamespy.cpp): peerInitialize gives the peer 1, never none (0x0047ee5e's branch), so the peer stored is never none at the title (0x0047f026's), peerSetTitle succeeds (0x0047f057's), and the connect's popup never connects, its think answering failure (0x0047f0a3's branch to GameSpy's title room); and the inline strcmp's second byte against the empty string (str_none, 0x0047ef82), which only an equal non-NUL first byte reaches",
    },
    Unreachable {
        name: "mp_lobby_draw",
        blocks: &[0x0047f52f],
        reason: "the background's surface of a null `this` (MSVC's test of the form's base, 0x0047f523): the slot is the lobby's vtable's paint (0x00667058), which the window system calls on the window it paints, the global mp_lobby",
    },
    Unreachable {
        name: "mp_lobby_draw_chat",
        blocks: &[0x00480c37, 0x00480c56, 0x00480c81, 0x00480c8b, 0x00480c99, 0x00480ca6, 0x00480cfa, 0x00480d1f, 0x00480d49, 0x00480d5d, 0x00480d6a, 0x00480d8d, 0x00480dab, 0x00480db1, 0x00480db6, 0x00480dc0, 0x00480e0a, 0x00480e1e],
        reason: "the chat's ring: its places' fix-ups of a negative remainder (0x00480c37, 0x00480c56), of a ring whose first, last and scroll stay 0 (the set-up's, 0x0047e78d to 0x0047e799; only GameSpy's chat's add moves the first and last, and the chat's bar, which only that add opens, 0x00482bfc, the scroll), the inline strcmp's second byte against the empty string (0x00480c81, 0x00480c8b), and its lines past the test of the ring's line being empty (0x00480ca0): the set-up empties the ring (0x0047e76e to 0x0047e799) and only GameSpy's chat's add writes it (0x00482b7a to 0x00482bd0, in 0x00482b60, which only GameSpy's callbacks call: areas.toml's [libraries.gamespy_lobby])",
    },
    Unreachable {
        name: "mp_lobby_poll",
        blocks: &[0x0047f4b8, 0x0047f4d2, 0x0047f4df],
        reason: "the chat's redraw where its lines outgrew its box, a flag only the chat's draw sets past a line of the ring (0x00480d5d), which stays empty without GameSpy's chat (mp_lobby_draw_chat's entry above); and GameSpy's think, behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_lobby_on_key",
        blocks: &[0x00480e69, 0x00480e76],
        reason: "ESC's shutdown of GameSpy's peer, behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_lobby_send_chat",
        blocks: &[0x00482944, 0x0048294e, 0x004829ec, 0x004829f9],
        reason: "the inline strcmp's second byte against the empty string (str_none, 0x00482931), which only an equal non-NUL first byte reaches; and the line's send to GameSpy's room, behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_lobby_host",
        blocks: &[0x00481ccd, 0x00481cde, 0x00481ce6, 0x00481d16, 0x00481d18, 0x00481d2a, 0x00481d33, 0x00481d40, 0x00481d6f, 0x00481d77, 0x00481d85, 0x00481d91, 0x00481d99, 0x00481d9d, 0x00481da7, 0x00481db1, 0x00481db5, 0x00481dba, 0x00481dbe, 0x00481dca],
        reason: "a room of GameSpy's hosted with GameSpy's Location (0x00481cc0 on), behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_lobby_join",
        blocks: &[0x00482160, 0x0048216a, 0x0048227f, 0x0048228c, 0x004822d8, 0x00482308, 0x0048230d, 0x00482311, 0x00482347, 0x00482359],
        reason: "the inline strcmp's second byte against the empty string (str_none, 0x0048213f), which only an equal non-NUL first byte reaches; and a room of GameSpy's joined with GameSpy's Location (0x00482276 on), behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_lobby_change_nick",
        blocks: &[0x0048335b, 0x0048336d, 0x00483374, 0x00483379, 0x004833ed, 0x004833fa, 0x00483434, 0x00483438, 0x00483441, 0x00483459],
        reason: "GameSpy's nick errors' kinds (1 and 2), which only its callbacks pass (0x004834df in 0x00483490, 0x0053a5a6 and 0x0053a5c0 in 0x0053a580, areas.toml's [libraries.gamespy_lobby]); the Nick button passes 0 (0x00481797); and the nick's change for GameSpy, behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby takes input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_filters_poll",
        blocks: &[0x0047bf49],
        reason: "GameSpy's think (0x0047bf4a), behind GameSpy's peer, which is none (gamespy_peer 0) whenever the lobby and its filters take input: the lobby's connect stores peerInitialize's (0x0047ee59) and clears it on every way out but the connected one (0x0047f07e, 0x0047f0f9), which the dropped SDK's connect never takes (civ3/libs/gamespy.cpp's peerConnect fails)",
    },
    Unreachable {
        name: "mp_filters_draw",
        blocks: &[0x0047bf0f],
        reason: "the background's surface of a null `this` (MSVC's test of the form's base, 0x0047bf03): the slot is the filters' vtable's paint (0x00666d38), which the window system calls on the window it paints, the global mp_filters (0x00481756 runs it)",
    },
    Unreachable {
        name: "mp_request_end",
        blocks: &[0x00475ee5, 0x00475ef4],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x6b (0x00475ecc), past the switch's range check (0x6b - 9 > 0x4b at 0x00475ee0), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_alliance_peace",
        blocks: &[0x00476075, 0x00476084],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x72 (0x0047604c), past the switch's range check (0x72 - 9 > 0x4b at 0x00476070), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_spaceship_choice",
        blocks: &[0x00475B88, 0x00475B97],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x65 (0x00475b43), past the switch's range check (0x65 - 9 > 0x4b at 0x00475b7f), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_attack",
        blocks: &[0x00475C65, 0x00475C74],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x66 (0x00475c2c), past the switch's range check (0x66 - 9 > 0x4b at 0x00475c60), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_diplomacy",
        blocks: &[0x004756B5, 0x004756C4],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x60 (0x0047567c), past the switch's range check (0x60 - 9 > 0x4b at 0x004756b0), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_end_deal_item",
        blocks: &[0x00475D4D, 0x00475D5C],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x67 (0x00475d0c), past the switch's range check (0x67 - 9 > 0x4b at 0x00475d48), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_landmass_rally",
        blocks: &[0x00475FAD, 0x00475FBC],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x71 (0x00475f7c), past the switch's range check (0x71 - 9 > 0x4b at 0x00475fa4), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_pillage",
        blocks: &[0x0047579D, 0x004757AC],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x61 (0x0047575c), past the switch's range check (0x61 - 9 > 0x4b at 0x00475798), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_rebase",
        blocks: &[0x00476145, 0x00476154],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x73 (0x0047611c), past the switch's range check (0x73 - 9 > 0x4b at 0x00476140), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_research",
        blocks: &[0x004753C8, 0x004753D7],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x5b (0x004753a3), past the switch's range check (0x5b - 9 > 0x4b at 0x004753c3), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_drop_player",
        blocks: &[0x00475E30, 0x00475E3F],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x68 (0x00475e07), past the switch's range check (0x68 - 9 > 0x4b at 0x00475e2b), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_unit_status",
        blocks: &[0x00475A95, 0x00475AA4],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x64 (0x00475a6c), past the switch's range check (0x64 - 9 > 0x4b at 0x00475a90), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_wake_transported",
        blocks: &[0x004751AD, 0x004751BC],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x57 (0x0047518c), past the switch's range check (0x57 - 9 > 0x4b at 0x004751a8), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_check_elimination",
        blocks: &[0x004755E4, 0x004755F3],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x5f (0x004755c7), past the switch's range check (0x5f - 9 > 0x4b at 0x004755df), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_teleport",
        blocks: &[0x00471C9A, 0x00471CF1, 0x00471D00],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x6e (0x00471c64 and 0x00471cb8), past the switch's range check (0x6e - 9 > 0x4b at 0x00471c8c and 0x00471cd8), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_unit_experience",
        blocks: &[0x004759CA, 0x004759D9],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x63 (0x0047599b), past the switch's range check (0x63 - 9 > 0x4b at 0x004759c0), so the jump is always taken",
    },
    Unreachable {
        name: "mp_send_palace",
        blocks: &[0x004758AF, 0x004758BE],
        reason: "the switch on the message's kind: the head's maker (0x0047b420, 0x0049aff0 stores its first argument at +4) was just given 0x62 (0x00475844), past the switch's range check (0x62 - 9 > 0x4b at 0x004758aa), so the jump is always taken",
    },
    Unreachable {
        name: "remark_groups_initialize",
        blocks: &[0x0058A891, 0x0058A896, 0x0058A89B, 0x0058A8B0],
        reason: "the add of the group MAIN where the groups' table has it elsewhere than first, or not at all: the image's table holds MAIN alone (0x0072d6c4's count 1, 0x0072d6c8), and the only other writers of the table, this function and remark_group_add (0x0058aaf4), append at the count; remark_group_add's one caller (0x00499810, the network layer's NetWork) is an earlier initialiser of the C runtime's table (0x00680048, before this one's 0x006802b4), which runs each once",
    },
    Unreachable {
        name: "wonders_screen_draw",
        blocks: &[0x005D0953, 0x005D096C],
        reason: "the null branches of MSVC's cast of `this` to its surface: the method is reached only through the vtable at 0x0066ff98, which the constructor (0x005d0369) stores in the screen, so `this` is never null",
    },
    Unreachable {
        name: "domestic_advisor_draw_icons",
        blocks: &[0x005206CF, 0x005206F4, 0x00520719, 0x0052073E, 0x00520763, 0x00520788, 0x005207AD, 0x005207D2, 0x005207F7, 0x0052081C, 0x00520841],
        reason: "each sprite's call first tests this for null, to get the surface inside it: the only caller is domestic_advisor_paint (0x0051f772), a slot of the screen's vtable, which passes its own this, a member of the global advisors' form",
    },
    Unreachable {
        name: "trade_paint",
        blocks: &[0x005AB89F, 0x005AB8D0, 0x005AB8E0],
        reason: "its surface's and the advisors' jgl surface are never null at a paint but where jgl failed to make them: paint runs only from window_open and window_refresh, of a form window_create made, whose surface_init sets them before any open (the advisors' at 0x0049dba1, the screens' by window_set_rect at 0x0049dc4a, at the same fixed sizes), independent of the art, and leaves one null only where jgl's create fails in surface_init, whose result those callers ignore, which the art does not enter and no game state decides; these states hold allocations (common.rs, hold_allocations), and jgl's create has no stub that fails here",
    },
    Unreachable {
        name: "trade_draw_heading",
        blocks: &[0x005ABA00],
        reason: "the advisors' jgl surface is never null at a paint but where jgl failed to make it at 0x0049dba1: see trade_paint's",
    },
    Unreachable {
        name: "ring_remove_at",
        blocks: &[0x005AA07C, 0x005AA08B],
        reason: "the compiler's fixes of a negative remainder: a ring's start is 0 to 255 (player_start.cpp and the tree's clear set 0, player_research.cpp's pop keeps it modulo 256) and its one caller, the tech tree's can-close (0x005a7410), passes an index from 0 up, so start + index never has the sign",
    },
    Unreachable {
        name: "surface_draw_text_centered",
        blocks: &[0x005FF0EE, 0x005FF123, 0x005FF145],
        reason: "its 68 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count never above the text's length (the two strlen-is-less paths)",
    },
    Unreachable {
        name: "surface_draw_text_centered_at",
        blocks: &[0x005FF30E, 0x005FF33F, 0x005FF361],
        reason: "its 48 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count never above the text's length (the two strlen-is-less paths)",
    },
    Unreachable {
        name: "surface_draw_text_right",
        blocks: &[0x005FF48E, 0x005FF4BB, 0x005FF4DD],
        reason: "its 112 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count never above the text's length (the two strlen-is-less paths)",
    },
    Unreachable {
        name: "surface_draw_text_right_in_width",
        blocks: &[0x005FF3CE, 0x005FF3FF, 0x005FF421],
        reason: "its 6 direct calls pass a text they measured first (repne scasb) and its strlen, or less (the text flows' wrapped lines, the with-font adapters' own callers' strlen): the text is never null and the count never above the text's length (the two strlen-is-less paths)",
    },
    Unreachable {
        name: "surface_draw_wrapped_text",
        blocks: &[0x005FF66A, 0x005FF72D],
        reason: "its 16 direct calls and surface_draw_wrapped_text_with_font pass no line array and no count (push 0): the stores of the lines' starts and of their count never run",
    },
    Unreachable {
        name: "surface_draw_text",
        blocks: &[0x005FEF7D, 0x005FEFA9, 0x005FEFCB],
        reason: "its 231 direct calls pass a text they measured first (repne scasb) and its strlen, or less: the text flows' wrapped lines and the with-font adapters, which pass their own callers' strlen; so the text is never null and the count never above the text's length (the two strlen-is-less paths)",
    },
    Unreachable {
        name: "engine_sink_network",
        blocks: &[0x0063069A],
        reason: "its manager, 0x00cccbc8, has no store but the loader's zero and no escaped address: the poll it jumps to never runs",
    },
    Unreachable {
        name: "progress_window_open",
        blocks: &[0x0062CA9D],
        reason: "window_set_rect, which it calls first, makes the window's surface with a jgl surface (window_create); without one the original reads the rectangle through null: no state the game makes",
    },
    Unreachable {
        name: "file_window_title_load",
        blocks: &[0x0062AE01],
        reason: "its first call frees the title and clears 0x00cc3ef8, and nothing between that call and its inlined second free writes the cell (text_open and text_read_line touch only the reader): the second free always finds it null",
    },
    Unreachable {
        name: "file_browser_folder_icon_destroy",
        blocks: &[0x00628B58],
        reason: "the folder icon has one static constructor and one exit callback, which nothing else calls; its bit 1 of 0x00cc3e28 is clear until that single call",
    },
    Unreachable {
        name: "file_browser_file_icon_destroy",
        blocks: &[0x00628BB8],
        reason: "the file icon has one static constructor and one exit callback, which nothing else calls; its bit 2 of 0x00cc3e28 is clear until that single call",
    },
    Unreachable {
        name: "file_browser_up_icon_destroy",
        blocks: &[0x00628C18],
        reason: "the up icon has one static constructor and one exit callback, which nothing else calls; its bit 4 of 0x00cc3e28 is clear until that single call",
    },
    Unreachable {
        name: "font_delete",
        blocks: &[0x0062BD18, 0x0062BD2A, 0x0062BD33],
        reason: "the scalar delete: its one call is font_table_release's delete[] of the table's fonts (0x0062bd4c pushes 3), and no font is made by operator new alone (the others are the static font and members, constructed in place: 0x0051f683, 0x0051f693, font_global_construct, debug_window_construct)",
    },
    Unreachable {
        name: "startup_load_art",
        blocks: &[0x0054B9AE],
        reason: "the old tables' delete: its one call, startup_init's (0x005508a4), which the scenario's start-up runs once (0x004c8da3, from the run's one call by WinMain, 0x0056c4fe), comes before any explosion tables; interface_load_art makes them anew with its own copy (0x0054ba28)",
    },
    Unreachable {
        name: "improvement_art_free",
        blocks: &[0x0054C5C9],
        reason: "the free of the improvements' art: its one call (0x004c91e0) in the scenario's run comes right after interface_art_free's (0x004c91db), which frees it and clears improvement_art (0x0054ba97)",
    },
    Unreachable {
        name: "direct_draw_shutdown",
        blocks: &[0x0062F2FE],
        reason: "no instruction writes 0x00ccca08 but this one's clear, and no code takes its address: the DirectDraw object is never made",
    },
    Unreachable {
        name: "direct_draw_release_clipper",
        blocks: &[0x0062F339, 0x0062F343],
        reason: "no instruction writes 0x00ccca0c or 0x00ccca10 but the engine end's clears, and no code takes their addresses: the surface and clipper are never made",
    },
    Unreachable {
        name: "file_dialog_set_extension",
        blocks: &[0x0062E58E, 0x0062E5A8],
        reason: "its two callers, the Save and Load screens (0x005925d6, 0x00592f6e), pass save_extension, a pointer to \"SAV\" that no instruction stores to or takes the address of: the extension is never null nor longer than 3",
    },
    Unreachable {
        name: "file_browser_add_extension",
        blocks: &[0x0062962F, 0x00629641, 0x00629667],
        reason: "its two callers, the Save and Load screens (0x005926af, 0x00593010), each add one extension, \".\" and save_extension's \"SAV\" in a buffer of their own, to the browser they have just constructed (no extensions): it never has four, nor is the extension null or longer than four bytes",
    },
    Unreachable {
        name: "timer_start_periodic",
        blocks: &[0x00620671],
        reason: "both configuring wrappers start immediately after setting a callback; the only other caller6258a1 starts the caret configured at623993. The entry has no function-pointer escape",
    },
    Unreachable {
        name: "timer_start_window",
        blocks: &[0x006206F1],
        reason: "the configuring wrapper sets the callback immediately before start; the only other callers60acc0/60f502 follow their own configure_method. The entry has no function-pointer escape",
    },
    Unreachable {
        name: "window_destruct",
        blocks: &[0x00603D67, 0x00603D72, 0x00603D7E, 0x00603D94, 0x00603D9D, 0x00603DB0, 0x00603DB9, 0x00603DD0],
        reason: "reset already closes the window and clears its control ring; late Surface timer flushes cannot refill that base Window: local caret/tooltip callbacks do not register controls, repeat's74/7c/62c callbacks remain zero and parent virtuals are base no-ops, while singleton destruction follows jgl release",
    },
    Unreachable {
        name: "flc_player_attach",
        blocks: &[0x005F7C35, 0x005F7C64, 0x005F7C80, 0x005F7C82, 0x005F7C95, 0x005F7CAB, 0x005F7CAD, 0x005F7CB5, 0x005F7CC6, 0x005F7CEA, 0x005F7D3C, 0x005F7D78, 0x005F7D85],
        reason: "all eight direct callers pass0, or flc_open's flags&2; its four callers pass0, including404710's fresh private FLC whose constructor clears load_flags before any callback/publication. Neither address escapes to a callback/vtable (issue302). 0x005f7d78 and 0x005f7d85, the loop's failed frame and failed decode, are reached only from it",
    },
    Unreachable {
        name: "flc_player_release",
        blocks: &[0x005F7DAD],
        reason: "the constructor clears cache and only Attach's nonzero-flag arm writes it; all game Attach callers supply0 (issue302)",
    },
    Unreachable {
        name: "sprite_draw_scaled",
        blocks: &[0x005F8169, 0x005F8187],
        reason: "defer_file releases the existing jgl sprite before installing its path; destruction clears the owner pointer. Capture/create also release first, and copy can only copy an already-live source with no deferred path. ScaledDraw tests the jgl pointer before the path, so its deferred-file arm cannot run",
    },
    Unreachable {
        name: "timer_callback_tick",
        blocks: &[0x0062084F],
        reason: "selected-timer cell0xcc37cc starts zero and its only code references are loads6207e9/620846/630650; no address escape, data pointer or containing object spans it",
    },
    Unreachable {
        name: "player_spawn_unit",
        blocks: &[
            0x0056955C, 0x00569560, 0x00569568, 0x00569570, 0x00569577, 0x0056957E, 0x0056959D, 0x005695B3, 0x005695B5, 0x005695C7,
            0x005695D0, 0x005695DC, 0x005695E6, 0x005695F3, 0x0056960A, 0x00569614, 0x00569629, 0x0056962F, 0x00569633, 0x0056963A,
            0x00569640, 0x00569668, 0x0056966E, 0x00569679, 0x0056968F, 0x00569693, 0x005696B9, 0x005696BE, 0x005696C4, 0x005696CB,
            0x005696D2, 0x005696DA, 0x005696EB,
        ],
        reason: "a unit at a given id (0x0056955c to 0x005696fc, the id of 0 or more at 0x00569556): every call passes the id -1, the original's 40 (0x004ae5bb to 0x005b74ba, each pushing 0xffffffff in its place) and the hand-written ones (unit_spawn.cpp's callers: player_end.cpp, city_upkeep.cpp, city_capture.cpp, map_scenario.cpp, player_production.cpp, unit_life.cpp, diplomacy_deals.cpp, player_techs.cpp, city_hurry.cpp, city_production.cpp, unit_finds.cpp, world_turn.cpp, combat_credit.cpp, city_founding.cpp, player_start.cpp)",
    },
    Unreachable {
        name: "player_add_colony",
        blocks: &[
            0x00566A86, 0x00566A8A, 0x00566A92, 0x00566A9A, 0x00566AA1, 0x00566AA8, 0x00566ABE, 0x00566AC7, 0x00566AD7, 0x00566AE0,
            0x00566AEC, 0x00566AF6, 0x00566B03, 0x00566B1A, 0x00566B24, 0x00566B39, 0x00566B3F, 0x00566B43, 0x00566B4A, 0x00566B50,
            0x00566B78, 0x00566B7E, 0x00566B85, 0x00566B9C, 0x00566BA0, 0x00566BC5, 0x00566BCA, 0x00566BD0, 0x00566BD7, 0x00566BDE,
            0x00566BE6, 0x00566BF7, 0x00566C94, 0x00566CA7, 0x00566CD4,
        ],
        reason: "a colony at a given id, and a failed allocation: both callers pass the id -1 (the worker's colony, 0x005b36e5, and the scenario's, 0x005d24fa), so the list's insert at an id (0x00566a86 to 0x00566c04) never runs; and operator new returns null (0x00566c94, then 0x00566ca7 and the return of none at 0x00566cd4) only when memory runs out (the game allocates unchecked elsewhere, as the colony list's own growth does, 0x004c22c0)",
    },
    Unreachable {
        name: "campaign_entry_delete",
        blocks: &[0x004A852F],
        reason: "the scalar delete: the campaign entries are elements of the record's vector, which the record's code destroys in place through the entry's slot 0 with 0 at each of its calls (0x004a87e1; 0x004a8876 and 0x004a8cb8, whose ebp is 0 from 0x004a8868 and 0x004a8cac; 0x004aabc1, 0x004aaeac, 0x004ab047, 0x004ab3e3), and the vtable (0x00668d98) holds the slot's only address",
    },
    Unreachable {
        name: "region_entry_delete",
        blocks: &[0x0060EF78, 0x0060EF8A, 0x0060EF93],
        reason: "entries are constructed only by the array iterators in region_map_grow/reset; their only deleting virtual calls are the owning map's clear/grow, both passing3. The scalar-deletion arm has no instance/caller",
    },
    Unreachable {
        name: "list_set_default_text_style",
        blocks: &[0x0060CB5D],
        reason: "the sole caller0x0054ce8c passes EBP, zeroed at0x0054cc38 and never reassigned; the setter address does not escape, so its invalid style-index path cannot run",
    },
    Unreachable {
        name: "sound_is_playing",
        blocks: &[0x005FA8E4, 0x005FA8EB, 0x005FA8FD, 0x005FA904],
        reason: "Wave Open callers pass only0/0x102/0x506, producing internal flags0/0x20/0x62; no writer sets timed-deferred bit0x10",
    },
    Unreachable {
        name: "sound_play",
        blocks: &[0x005FA715, 0x005FA73E, 0x005FA74C, 0x005FA760],
        reason: "no Wave Open caller requests flag0x80, the only producer of internal timed-deferred bit0x10; the constructor clears it and no field address escapes",
    },
    Unreachable {
        name: "sound_flags",
        blocks: &[0x005FAD93, 0x005FAD9A, 0x005FADA8, 0x005FADAF],
        reason: "Wave Open callers0/0x102/0x506 produce only internal modes0/0x20/0x62, excluding internal flags1/8/4/0x10",
    },
    Unreachable {
        name: "sound_wave_deferred_load",
        blocks: &[0x005FAB17, 0x005FAB31, 0x005FAB38, 0x005FAB3F, 0x005FAB46, 0x005FABA2],
        reason: "explicit unit playback calls DeferredLoad after Configure saves a nonnull name; its only game creation flags0/0x102/0x506 exclude internal modes1/4/8/0x10",
    },
    Unreachable {
        name: "sound_object_delete",
        blocks: &[0x005F9EB9],
        reason: "all callers delete an object from a successful CreateSound; failed startup owns no sounds, and shutdown deletes before clearing initialized",
    },
    Unreachable {
        name: "sound_input_device_shutdown",
        blocks: &[0x005F9A2A],
        reason: "the static wave-input manager obtains a DLL device only through SoundOpenDevice flag8, but both callers pass2; its inner stays null",
    },
    Unreachable {
        name: "text_sprite_first_destroy",
        blocks: &[0x0061C718],
        reason: "the first text sprite has one CRT startup initializer and one atexit registration; its own bit1 is clear until its single destructor call",
    },
    Unreachable {
        name: "text_sprite_third_destroy",
        blocks: &[0x0061C778],
        reason: "the third text sprite has one CRT startup initializer and one atexit registration; its own bit2 is clear until its single destructor call",
    },
    Unreachable {
        name: "text_sprite_second_destroy",
        blocks: &[0x0061C7D8],
        reason: "the second text sprite has one CRT startup initializer and one atexit registration; its own bit4 is clear until its single destructor call",
    },
    Unreachable {
        name: "name_list_add_first",
        blocks: &[0x0061B8B0, 0x0061B8BF, 0x0061B8C3, 0x0061B8CF, 0x0061B904, 0x0061B90F, 0x0061B913, 0x0061B91F],
        reason: "the inlined seeks by index take the loop index, 1 to count-1, and the counter modulo the count, from count down to 2: neither is negative, so the seek back from the end never runs",
    },
    Unreachable {
        name: "check_box_draw_row",
        blocks: &[0x0061E7BA, 0x0061E7D1, 0x0061E7E0, 0x0061E7E4, 0x0061E808, 0x0061E80C, 0x0061E816, 0x0061E824, 0x0061E826, 0x0061E838, 0x0061EB67, 0x0061EB6B, 0x0061EB76, 0x0061EB78, 0x0061EB89, 0x0061EBA4, 0x0061EBB5, 0x0061EBE1, 0x0061EBFB, 0x0061EC08, 0x0061EC2A, 0x0061EC34, 0x0061E93F, 0x0061EC71, 0x0061ECA6],
        reason: "a check box's rows' lines (their items' word at +8) are 0: its add (check_box_set_text, 0x0061e130) stages 0 for them, the list box's add (0x00618a10) too, and only the radio list's measure (0x0061c9b0) sets them, in the popup's choices' shared rows only where their kind is the radio list's, whose prepares empty the rows; so the rows above taller than one line and the one-line text never run. The rest are the build inlines the list's seek and item accessors, whose checks for a negative index, a null node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle and its index stays in [0, count))",
    },
    Unreachable {
        name: "context_menu_measure",
        blocks: &[0x0061B1DB, 0x0061B1E7, 0x0061B1F8],
        reason: "its only caller, context_menu_add_item (0x0061a09e), passes the text it rejected at 0x00619e9e when null, and no data holds its address: the measure of every slot for no text is never asked for",
    },
    Unreachable {
        name: "check_box_paint",
        blocks: &[0x0061F02C, 0x0061F04D],
        reason: "the compiler tests the box (`this` less 0x20) for null before it takes its form and its surface, as for a cast of a pointer that may be null; `this` is a form at +0x20 of a box the vtable thunks reach, never at 0x20, so the box is never null",
    },
    Unreachable {
        name: "picker_draw_field",
        blocks: &[0x00621830],
        reason: "the compiler tests the field (the picker plus 0x215c) for null before it takes its surface, as for a cast of a pointer that may be null; the picker is an object of its own, never at -0x215c, so the field is never null",
    },
    Unreachable {
        name: "engine_check_box_sprite_first_destroy",
        blocks: &[0x0061DD68],
        reason: "the first check box sprite has one CRT startup initializer and one atexit registration; its own bit1 is clear until its single destructor call",
    },
    Unreachable {
        name: "engine_check_box_sprite_second_destroy",
        blocks: &[0x0061DDC8],
        reason: "the second check box sprite has one CRT startup initializer and one atexit registration; its own bit2 is clear until its single destructor call",
    },
    Unreachable {
        name: "engine_check_box_sprite_third_destroy",
        blocks: &[0x0061DE28],
        reason: "the third check box sprite has one CRT startup initializer and one atexit registration; its own bit4 is clear until its single destructor call",
    },
    Unreachable {
        name: "feedback_initialize",
        blocks: &[0x0060BAEE, 0x0060BB2A, 0x0060BB47, 0x0060BB51, 0x0060BB53, 0x0060BB80, 0x0060BB96],
        reason: "platform::feedback::create_device always returns null; project starts zero, its only nonzero writer0x60bb53 is behind that capability test, and its cell does not escape",
    },
    Unreachable {
        name: "feedback_shutdown",
        blocks: &[0x0060BCDA, 0x0060BD01],
        reason: "IFC factory returns null, so both device and project remain zero; shutdown only clears them",
    },
    Unreachable {
        name: "feedback_play",
        blocks: &[0x0060BD29, 0x0060BD47],
        reason: "the IFC project remains zero because the fixed platform factory returns null; its cell never escapes",
    },
    Unreachable {
        name: "feedback_stop",
        blocks: &[0x0060BD69, 0x0060BD7E],
        reason: "the IFC project remains zero because the fixed platform factory returns null; its cell never escapes",
    },
    Unreachable {
        name: "sound_set_type",
        blocks: &[0x005FA013, 0x005FA022, 0x005FA04F, 0x005FA05E, 0x005FA067],
        reason: "Wave constructor0x5fa5c0 passes1 and AMB constructor0x5fba60 passes5; the only other caller is VoiceRx constructor0x5fbb90, behind the permanently-zero legacy voice manager. No sound invokes SetType virtually",
    },
    Unreachable {
        name: "sound_mixer_disabled",
        blocks: &[0x005F9509],
        reason: "the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1",
    },
    Unreachable {
        name: "sound_mixer_paused",
        blocks: &[0x005F9539],
        reason: "the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1",
    },
    Unreachable {
        name: "sound_mixer_unpause",
        blocks: &[0x005F9459],
        reason: "the direct preferences calls pass channels0/1. Play and stream Play first require channel<16; Wave construction/removal uses16 and MixerAdd is the sole live-channel writer, with callers0/1",
    },
    Unreachable {
        name: "sound_timer_initialize",
        blocks: &[0x005F9E59],
        reason: "its only caller0x5f9c60 runs after successful open_library; that success requires a nonzero module and every exported ordinal",
    },
    Unreachable {
        name: "sound_version",
        blocks: &[0x005F9E79],
        reason: "its only caller0x5f9dd4 runs after a nonnull LoadLibrary and all eleven nonnull ordinals; the module cannot be unloaded during this synchronous loader",
    },
    Unreachable {
        name: "sound_library_load",
        blocks: &[0x005F9D9F, 0x005F9DE5, 0x005F9DFC],
        reason: "the shared module loader resolves the linked sound.dll and all its eleven ordinals; that interface has fixed version0x05000d01",
    },
    Unreachable {
        name: "sound_set_pan",
        blocks: &[0x005FA599, 0x005FA5A5],
        reason: "the sole direct caller0x4d7f11 passes rand()%127-63 (rand returns0..32767). Other stored pan values start at0 and pass through this setter, and no other proxy SetPan virtual slot is invoked",
    },
    Unreachable {
        name: "palette_list_destruct",
        blocks: &[0x005FC2EB, 0x005FC2F4, 0x005FC30C, 0x005FC319, 0x005FC326, 0x005FC335, 0x005FC343],
        reason: "the derived destructor clears head/count at0x005fc2b9 before entering its base destructor; if head started null it remains null. The base clear loop therefore never runs",
    },
    Unreachable {
        name: "surface_pixel_address",
        blocks: &[0x00600B47, 0x00600B66, 0x00600B97, 0x00600BD3, 0x00600C01, 0x00600C32, 0x00600C63],
        reason: "its only caller surface_get_pixel(0x00600340) rejects an absent surface and negative coordinates before0x0060038b; jgl geometry/lock getters do not remove the surface. Its address does not escape, so all null-surface getter fallbacks are unreachable",
    },
    Unreachable {
        name: "font_create",
        blocks: &[0x0062B66C],
        reason: "its remaining caller fonts_initialize(0x0062b920) passes the nonnull Times New Roman static name; font_table_create's only caller always supplies a file, so its system-font branch cannot call this with a null name",
    },
    Unreachable {
        name: "font_create_file",
        blocks: &[0x0062B6FD],
        reason: "its only caller font_table_create(0x0062bbb0) receives the nonnull LSANS.TTF/Lucida Sans constants from0x0054d3e0, so neither null argument can occur",
    },
    Unreachable {
        name: "font_table_create",
        blocks: &[0x0062BBD4, 0x0062BC98],
        reason: "its only direct caller 0x0054d3e0 passes nonnull LSANS.TTF/Lucida Sans and sizes6..42 step1; the function address does not escape, so neither zero-step nor system-font creation runs",
    },
    Unreachable {
        name: "opengl_init",
        blocks: &[0x0062B271, 0x0062B290, 0x0062B2D4, 0x0062B319, 0x0062B332, 0x0062B357, 0x0062B35B, 0x0062B369, 0x0062B36D, 0x0062B374, 0x0062B382, 0x0062B386],
        reason: "the shared graphics backend always chooses/sets the format of a valid 16-bit top-down DIB and binds the context it just created; GetDC does not remove its surface, so the later null-surface fallbacks cannot run; GetVersionExA reports NT and the constructor sets the NT projection flag, so the Win9x projection cannot run",
    },
    Unreachable {
        name: "text_param_int",
        blocks: &[0x0061C58B],
        reason: "all direct callers pass slots 0 through 14; register-passed slots trace to constants 0 or 1, and the function address does not escape",
    },
    Unreachable {
        name: "engine_poll_movies",
        blocks: &[0x0063A5AC],
        reason: "the AVI list count at 0x00ccd788 starts zero, has no writer or escaped address, and is read only by this poller; its neighboring GameSpy storage belongs to the removed SDK",
    },
    Unreachable {
        name: "fighter_missile_bombard",
        blocks: &[0x004A2C42, 0x004A2C4E, 0x004A2C61, 0x004A2C6E, 0x004A2C97, 0x004A2C9C, 0x004A2C9F, 0x004A2CA6, 0x004A2CB7, 0x004A2CBC, 0x004A2CC4, 0x004A2CD0, 0x004A2CE0, 0x004A2CEA, 0x004A2CF1, 0x004A2D6A, 0x004A2D6E, 0x004A2DCA, 0x004A2DCE, 0x004A2DDA, 0x004A2DE2, 0x004A2E40, 0x004A2E51, 0x004A2E62],
        reason: "the branch at 0x004a2c3a requires fighter_odds (0x004a0ed0, called at 0x004a2be6) to return 0; every non-trapping return of fighter_odds clamps its result to 1..1023 (0x004a11c6..0x004a11df), so this duplicate death/animation path runs in no game",
    },
    Unreachable {
        name: "prefs_read_int",
        blocks: &[0x00585B56, 0x00585B61, 0x00585B6B],
        reason: "its flag to take the default without asking the file is 0 at all 68 of its call sites: the paths with it set run in no game",
    },
    Unreachable {
        name: "prefs_read_string",
        blocks: &[0x00585A39, 0x00585A43, 0x00585A4D],
        reason: "its flag to take the default without asking the file is 0 at all 20 of its call sites (0x005501b6 and 0x00592f20 push it after xor eax, eax): the paths with it set run in no game",
    },
    Unreachable {
        name: "prefs_read_setup",
        blocks: &[0x00585C1F, 0x00585C2A, 0x00585C34, 0x00585CBD, 0x00585CC8, 0x00585CD2, 0x00585D5B, 0x00585D66, 0x00585D70, 0x00585EE8, 0x00585EF3, 0x00585EFD, 0x00585F9B, 0x00585FA6, 0x00585FB0, 0x00586048, 0x00586053, 0x0058605D, 0x005860E9, 0x005860F4, 0x005860FE, 0x00586187, 0x00586192, 0x0058619C, 0x00586225, 0x00586230, 0x0058623A, 0x005862C3, 0x005862CE, 0x005862D8, 0x00586361, 0x0058636C, 0x00586376, 0x005863FF, 0x0058640A, 0x00586414, 0x0058649D, 0x005864A8, 0x005864B2, 0x0058653B, 0x00586546, 0x00586550, 0x005865DC, 0x005865E7, 0x005865F1, 0x0058667D, 0x00586688, 0x00586692, 0x0058671E, 0x00586729, 0x00586733, 0x00586890, 0x0058689B, 0x005868A5, 0x0058693A, 0x00586945, 0x0058694F, 0x005869D8, 0x005869E3, 0x005869ED, 0x00586B9E, 0x00586BA3, 0x00586BAD],
        reason: "every call (0x00471024, 0x004868c8, 0x004c8db4, 0x0054f64b, 0x0054f76c) passes reset 0: the defaults' paths of a reset run in no game",
    },
    Unreachable {
        name: "map_reset_terrain",
        blocks: &[0x005EB457, 0x005EB45F, 0x005EB466, 0x005EB475, 0x005EB484, 0x005EB493, 0x005EB497, 0x005EB49E, 0x005EB4A5, 0x005EB4AC, 0x005EB4B3, 0x005EB4BA, 0x005EB4BF, 0x005EB4F6, 0x005EB507, 0x005EB534],
        reason: "its one caller is the map's generation (0x005eb58a), which passes ocean (13) and no renumbering: it is slot 0x78 of the map's vtable and its base's (0x00670120, 0x006707d0) and no function's address else, and of the code's 45 calls through a slot 0x78 every other one is a tile's or another class's, so the other terrains (14 to 23's jump table) and the renumbering run in no game",
    },
    Unreachable {
        name: "unit_read",
        blocks: &[0x005CD0D1, 0x005CD0D5, 0x005CD0D9, 0x005CD0E1, 0x005CD0E9, 0x005CD0F0],
        reason: "the load reads each UNIT record into a new unit (load_game, 0x005920e0), whose escorters are the ten free slots its constructor gives: the loop that lets go of the units they list (0x005cd0d1) runs in no game",
    },
    Unreachable {
        name: "biq_leader_set_start_unit_count",
        blocks: &[0x005E4AE5, 0x005E4AFD, 0x005E4B00],
        reason: "its four calls (the destructor's at 0x0040357e, and 0x00599ed0) pass 0, and no table holds its address: the allocation of a count's starting units runs in no game (the reader allocates them itself)",
    },
    Unreachable {
        name: "biq_leader_set_start_tech_count",
        blocks: &[0x005E4A05, 0x005E4A1D],
        reason: "its two calls (the destructor's at 0x00403575, and 0x00599ec5) pass 0, and no table holds its address: the allocation of a count's starting techs runs in no game (the reader allocates them itself)",
    },
    Unreachable {
        name: "player_add_airbase",
        blocks: &[0x00566DB7, 0x00566DBB, 0x00566DC3, 0x00566DCB, 0x00566DD2, 0x00566DD9, 0x00566DEF, 0x00566DF8, 0x00566E08, 0x00566E11, 0x00566E1D, 0x00566E27, 0x00566E34, 0x00566E4B, 0x00566E55, 0x00566E6A, 0x00566E70, 0x00566E74, 0x00566E7B, 0x00566E81, 0x00566EA9, 0x00566EAF, 0x00566EB6, 0x00566ECD, 0x00566ED1, 0x00566EF6, 0x00566EFB, 0x00566F01, 0x00566F08, 0x00566F0F, 0x00566F17, 0x00566F28, 0x00566FC5, 0x00566FD8, 0x00567005],
        reason: "both of its callers (0x005b37b8, 0x005d254f) pass -1 for a new airbase: the paths for an airbase of a given id run in no game; nor does operator new's null result, after which it returns 0 (out of memory)",
    },
    Unreachable {
        name: "player_add_radar_tower",
        blocks: &[0x005670E7, 0x005670EB, 0x005670F3, 0x005670FB, 0x00567106, 0x0056711C, 0x00567125, 0x00567135, 0x0056713E, 0x0056714A, 0x00567154, 0x00567161, 0x00567178, 0x00567182, 0x00567197, 0x0056719D, 0x005671A1, 0x005671A8, 0x005671AE, 0x005671D6, 0x005671DC, 0x005671E3, 0x005671FA, 0x005671FE, 0x00567223, 0x00567228, 0x0056722E, 0x00567235, 0x0056723C, 0x00567244, 0x00567255, 0x005672F2, 0x00567305],
        reason: "both of its callers (0x005b3866, 0x005d258a) pass -1 for a new radar tower: the paths of the id list's insertion at a given id run in no game; nor does operator new's null result (out of memory)",
    },
    Unreachable {
        name: "player_add_outpost",
        blocks: &[0x00567404, 0x00567408, 0x00567410, 0x00567418, 0x00567423, 0x00567439, 0x00567442, 0x00567452, 0x0056745B, 0x00567467, 0x00567471, 0x0056747E, 0x00567495, 0x0056749F, 0x005674B4, 0x005674BA, 0x005674BE, 0x005674C5, 0x005674CB, 0x005674F3, 0x005674F9, 0x00567500, 0x00567517, 0x0056751B, 0x00567540, 0x00567545, 0x0056754B, 0x00567552, 0x00567559, 0x00567561, 0x00567572, 0x0056760F, 0x00567622],
        reason: "both of its callers (0x005b3916, 0x005d25c5) pass -1 for a new outpost: the paths of the id list's insertion at a given id run in no game; nor does operator new's null result (out of memory)",
    },
    Unreachable {
        name: "_findclose",
        blocks: &[0x0064C282],
        reason: "its one caller (0x00593ac0) closes the search that _findfirst returned, which it compared with -1: FindClose's failure, and the error it sets, run in no game",
    },
    Unreachable {
        name: "list_part_prepare",
        blocks: &[0x0060C3C3, 0x0060C3CC, 0x0060C3E4, 0x0060C3F3, 0x0060C400, 0x0060C40E, 0x0060C41C, 0x0060C420, 0x0060C43C, 0x0060C445, 0x0060C45D, 0x0060C46A, 0x0060C477, 0x0060C486, 0x0060C494],
        reason: "the name list's clear is inlined three times: the first (0x0060c31d) leaves the first node null (0x0060c389), and nothing between it and the second (0x0060c3be) or the third (0x0060c437) adds a row (arena_resize touches only the arena), so their loops over the rows never run",
    },
    Unreachable {
        name: "scroll_bar_thumb_rect",
        blocks: &[0x0060E157, 0x0060E173, 0x0060E195, 0x0060E1EA, 0x0060E261, 0x0060E277, 0x0060E295, 0x0060E2BB, 0x0060E2DB, 0x0060E301, 0x0060E32C, 0x0060E352, 0x0060E375, 0x0060E3A3, 0x0060E3BC, 0x0060E3D2, 0x0060E3F0, 0x0060E41A, 0x0060E43A, 0x0060E460, 0x0060E48B, 0x0060E4B5, 0x0060E4D5, 0x0060E4FB],
        reason: "its bar's jgl surface (+0x278) is the one window_create gives it (0x0060cf89), and only a made bar gets input or draws (a failed creation returns before it opens, 0x0060cf90): the paths of no surface run in no game",
    },
    Unreachable {
        name: "choice_grid_construct",
        blocks: &[0x00614304],
        reason: "its one caller, popup_choices_construct, makes it a part of the choices and passes 0 for a complete object (0x0061920e): the construction of its virtual bases runs in no game",
    },
    Unreachable {
        name: "choice_grid_destruct",
        blocks: &[0x006146E0, 0x006146EB, 0x006146EC, 0x00614704, 0x00614714, 0x00614721, 0x0061472F, 0x00614745, 0x00614746],
        reason: "the reset it calls first (0x006146b7) clears the pictures' list (0x00614816), so the list's own destructor's inlined clear finds no node",
    },
    Unreachable {
        name: "popup_picture_set",
        blocks: &[0x00614DC4, 0x00614E02],
        reason: "the lists' adds fail only when operator new finds no memory (out of memory), which no game reaches (as button_create's)",
    },
    Unreachable {
        name: "popup_draw_text",
        blocks: &[0x00613C66, 0x00613C6A, 0x00613C78, 0x00613C80, 0x00613C87, 0x00613C91, 0x00613C93, 0x00613CC1, 0x00613CD4, 0x00613D1E, 0x00613D2C, 0x00613D36, 0x00613D38, 0x00613D42, 0x00613D56, 0x00613D60, 0x00613D62, 0x00613D6C, 0x00613D73, 0x00613D81, 0x00613D89, 0x00613D9D, 0x00613DAB, 0x00613DB3, 0x00613E4D, 0x00613E8B],
        reason: "the popup's +0x13e0 and +0x13e4 (the tiled sprite and the centred one) come only from popup_13dc's second and third words, which no code writes (the constructor 0x0060fa74 and the reset 0x00610421 only read them); its draw hook (+0x2040) only from the constructor's and the reset's 0 (0x0060fc32, 0x00610332); its frame is itself or the script reader's non-null frame (0x00610ed0); and its window, which popup_show makes before it calls this slot, has its jgl surface (surface_init fails otherwise, and popup_show returns its error, 0x006021b4)",
    },
    Unreachable {
        name: "button_create",
        blocks: &[0x0060B066, 0x0060B098],
        reason: "every caller makes the button in its window, its parent (the 8707 recorded calls all give one): the null parent's error 3 runs in no game; nor does the failed allocation of its text's copy, error 4 (out of memory)",
    },
    Unreachable {
        name: "unit_type_has_ability",
        blocks: &[0x005E4F0E],
        reason: "every caller asks for an ability below 31: the constants of its 150-odd calls and of the unit's has_ability (0x005bc8b0), which passes its own on, and the general tile search's filter, its object's +0x18 (0x00a46958), which only the object's static initialiser sets, to 0 (0x0052bdd1): the path of an ability from 32 runs in no game",
    },
    Unreachable {
        name: "scenario_resize_civilizations",
        blocks: &[0x0059C1A4, 0x0059C1CC, 0x0059C1E7],
        reason: "its only caller is the scenario's reset (0x00594160), which resizes every section to 0; RACE's reader inlines its own resize, so the new array's allocation and construction never run",
    },
    Unreachable {
        name: "biq_civilization_set_city_names",
        blocks: &[0x005E5DDF, 0x005E5DE7, 0x005E5E04],
        reason: "its only callers, one in each of 0x00596340 and 0x0059b4f0 (city names 0x00596362 and 0x0059b50d, military leaders 0x0059636f and 0x0059b518, scientific leaders 0x0059637c and 0x0059b523), pass a count of 0 and borrowed 1, the clean-up of a local RACE record and of the records' constructor; the readers set the lists inline, so the allocation for a count never runs",
    },
    Unreachable {
        name: "biq_civilization_set_military_leaders",
        blocks: &[0x005E5E3F, 0x005E5E47, 0x005E5E61],
        reason: "its only callers, one in each of 0x00596340 and 0x0059b4f0 (city names 0x00596362 and 0x0059b50d, military leaders 0x0059636f and 0x0059b518, scientific leaders 0x0059637c and 0x0059b523), pass a count of 0 and borrowed 1, the clean-up of a local RACE record and of the records' constructor; the readers set the lists inline, so the allocation for a count never runs",
    },
    Unreachable {
        name: "biq_civilization_set_scientific_leaders",
        blocks: &[0x005E5EA5, 0x005E5EAD, 0x005E5ECA],
        reason: "its only callers, one in each of 0x00596340 and 0x0059b4f0 (city names 0x00596362 and 0x0059b50d, military leaders 0x0059636f and 0x0059b518, scientific leaders 0x0059637c and 0x0059b523), pass a count of 0 and borrowed 1, the clean-up of a local RACE record and of the records' constructor; the readers set the lists inline, so the allocation for a count never runs",
    },
    Unreachable {
        name: "sprintf",
        blocks: &[0x0064A571],
        reason: "the string's count starts at 0x7FFFFFFF: _flsbuf runs only after 2 GiB of output",
    },
    Unreachable {
        name: "name_list_sort",
        blocks: &[0x0061B9B9, 0x0061B9C4, 0x0061B9C8, 0x0061B9D4, 0x0061B9FE, 0x0061BA3B, 0x0061BA55, 0x0061BA5C, 0x0061BAA5, 0x0061BABF, 0x0061BAC6, 0x0061BAED],
        reason: "the build inlines the list's seek and item accessors, whose checks for a negative index, a null node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle and its index stays in [0, count))",
    },
    Unreachable {
        name: "list_box_find",
        blocks: &[0x00618958, 0x0061895F, 0x006189BE, 0x006189C9, 0x006189CD, 0x006189D9],
        reason: "the build inlines the list's seek and item accessors, whose checks for a negative index, a null node or cursor and the wrap at the count no list the game keeps takes (its nodes form a circle and its index stays in [0, count)); a negative saved index is restored only if the cursor's index was negative, which the constructor and the seeks never leave",
    },
    Unreachable {
        name: "biq_civilization_base_construct",
        blocks: &[0x005E5D00, 0x005E5D05, 0x005E5D1E, 0x005E5D23, 0x005E5D3F, 0x005E5D44],
        reason: "the inlined setters free the three name lists only if they are set, and the constructor has just cleared them",
    },
    Unreachable {
        name: "player_base_construct",
        blocks: &[0x00558EC3, 0x00558ED8, 0x00558EF5, 0x00558F0A],
        reason: "the loops that free the nodes of the lists at +0x1cd0 and +0x1ed0 run on lists the constructor has just made empty",
    },
    Unreachable {
        name: "scenario_record_write",
        blocks: &[0x0059A428],
        reason: "dataio_write fails only on an empty block, and set_block has just set a fixed block",
    },
    Unreachable {
        name: "int_list_reset",
        blocks: &[0x005E4B50, 0x005E4B51, 0x005E4B5F],
        reason: "an inlined erase copies the empty range [end, end): its copy loop never runs",
    },
    Unreachable {
        name: "terrain_construct",
        blocks: &[0x005E8B76, 0x005E8B7A],
        reason: "the inlined array reset frees its buffer only if it is set, and the constructor has just cleared it",
    },
    Unreachable {
        name: "noise_map_at",
        blocks: &[0x005E2245, 0x005E2250],
        reason: "the clamps of the interpolated value below 0 and above 255: the bilinear weights of a map's tile keep it in 0..255",
    },
    Unreachable {
        name: "map_make_regions",
        blocks: &[0x005EDF65, 0x005EDF79, 0x005EDF7B, 0x005EDF7F, 0x005EDF92, 0x005EDFEA, 0x005EE005, 0x005EE056, 0x005EE05E, 0x005EE06E, 0x005EE073, 0x005EE097, 0x005EE09B, 0x005EE0A5, 0x005EE0AF, 0x005EE0B1, 0x005EE0B3, 0x005EE0C0, 0x005EE0C4, 0x005EE0CE, 0x005EE0D8, 0x005EE0DA, 0x005EE0DC, 0x005EE0ED, 0x005EE0F5, 0x005EE0F9, 0x005EE101, 0x005EE13F, 0x005EE162, 0x005EE17F, 0x005EE181, 0x005EE1B0, 0x005EE1C3, 0x005EE1CF, 0x005EE1E1, 0x005EE235, 0x005EE250, 0x005EE29F, 0x005EE2A7, 0x005EE2B7, 0x005EE2BC, 0x005EE2EF, 0x005EE2F3, 0x005EE2FD, 0x005EE307, 0x005EE309, 0x005EE30B, 0x005EE317, 0x005EE31B, 0x005EE325, 0x005EE32F, 0x005EE331, 0x005EE333, 0x005EE344, 0x005EE34C, 0x005EE350, 0x005EE358, 0x005EE397, 0x005EE3BA, 0x005EE3D7, 0x005EE3DF, 0x005EE3F2, 0x005EE3F4, 0x005EE428],
        reason: "joining a neighbour's region needs a landmass with 0xffff regions or more, which no map holds (the function counts only regions with tiles)",
    },
    Unreachable {
        name: "main_screen_victory_movie",
        blocks: &[0x004E2884, 0x004E2894, 0x004E289A, 0x004E28A4, 0x004E28EB, 0x004E28FB, 0x004E2901, 0x004E290B],
        reason: "the movies' paths on a CD (0x0054c950's drive), after min_install's true (0x004e287e, 0x004e28e5); the remaster's min_install is always false (civ3/game/install.cpp, its stub's xor eax,eax)",
    },
    Unreachable {
        name: "campaign_record_reload",
        blocks: &[0x004A9618, 0x004A9622],
        reason: "the truncation to 10 entries runs on a vector that has just been emptied",
    },
    Unreachable {
        name: "replay_construct",
        blocks: &[0x0058B1CE],
        reason: "the null result of operator new, after which the original writes through it (a state the original does not run to its end)",
    },
    Unreachable {
        name: "window_set_cursor",
        blocks: &[0x006044EA],
        reason: "all 46 direct callers push a constant 0x7f00, 0x7f01, 0x7f02 or 0x7f89 (IDC_ARROW, IBEAM, WAIT, HAND); the entry has no data or code-pointer reference, so the refusal of another cursor never runs",
    },
    Unreachable {
        name: "window_frame_surface",
        blocks: &[0x00607B66, 0x00607B6D, 0x00607B78, 0x00607B83, 0x00607B8E],
        reason: "its only caller, progress_dialog_update at 0x0062cb8c, pushes -1, and the entry has no data or code-pointer reference, so the switch over 0..3 never runs",
    },
    Unreachable {
        name: "window_route_key",
        blocks: &[0x006088C0, 0x006088C5, 0x006088CD, 0x006088D9, 0x006088DE, 0x006088E6, 0x006088F2],
        reason: "the older network layer's manager at 0x00cccbc8 starts zero and has no store, escaped address or containing object, so its key handlers are never offered the key",
    },
    Unreachable {
        name: "windows_update",
        blocks: &[0x00607EDF, 0x00607EE8],
        reason: "ui_defaults+0x18 (0x00cad350) has only loads (0x00607da2, 0x00607e07, 0x00607e83, 0x00607ed5, 0x00607f0a, 0x00609304), no store, address escape or data pointer, so it keeps the loader's zero",
    },
    Unreachable {
        name: "windows_append_drawing_order",
        blocks: &[0x00607DD4, 0x00607DD8, 0x00607E11, 0x00607E24, 0x00607E38, 0x00607E43, 0x00607E8D],
        reason: "the tests of ui_defaults+0x18 (0x00cad350), which keeps the loader's zero: only loads reference it",
    },
    Unreachable {
        name: "windows_redraw",
        blocks: &[0x00609312, 0x0060931D, 0x00609323, 0x0060932C, 0x00609331, 0x00609372],
        reason: "the start window and the stop at `from`, behind ui_defaults+0x18 (0x00cad350), which keeps the loader's zero: only loads reference it",
    },
    Unreachable {
        name: "unit_art_init_lists",
        blocks: &[0x004037A6, 0x004037DF, 0x004037F3, 0x00403806, 0x0040382D, 0x00403881, 0x00403885, 0x0040388D,
                  0x00403894, 0x004038AC, 0x004038C2, 0x00403904, 0x00403908, 0x00403910, 0x00403917, 0x0040392F,
                  0x00403945],
        reason: "a list that exists, a full one and a failed allocation: its only caller, unit_art_set_up (0x00405fac), runs once, from WinMain (0x0056c4e8), when the two lists' globals (0x0073da20, 0x0073da24) are the loader's zeros (their only other writer, the units' art's release at 0x004039b0, clears them), so it makes both and the first of its three inlined pushes grows the new list to 20, which the other two fit; a failed allocation's list is pushed to unchecked (0x004037e9), a crash, so these states hold allocations",
    },
    Unreachable {
        name: "engine_start",
        blocks: &[0x006203C8, 0x006203DA, 0x006203EC, 0x00620432, 0x0062044E, 0x0062045C, 0x00620474, 0x00620487],
        reason: "its only caller, 0x0056c31a, pushes the constant flags 0x9a87 and nothing takes the entry's address, so the steps of flags 0x8, 0x10, 0x20, 0x100, 0x400, 0x2000 and 0x4000 never run",
    },
    Unreachable {
        name: "form_clear",
        blocks: &[0x00602301, 0x00602308, 0x00602314, 0x00602316, 0x0060231D, 0x00602327, 0x00602329],
        reason: "the debug outline's colour at 0x00cac2ec is loader zero: its only references are the loads at 0x006022f6, 0x00602329 and 0x006023ed, with no store, address escape or data pointer",
    },
    Unreachable {
        name: "window_present",
        blocks: &[0x0060260A, 0x00602620],
        reason: "a form presents itself only once made: window_create (0x00602030) fails without the surface's jgl surface, and without one the original reads the clip at address 0",
    },
    Unreachable {
        name: "window_draw_background",
        blocks: &[0x0060824F, 0x0060826F, 0x00608279, 0x00608286, 0x00608292, 0x006082A6, 0x006082A7, 0x006082B8, 0x006082C6, 0x006082CA, 0x006082D1, 0x006082DB, 0x0060831D, 0x00608321, 0x00608335, 0x00608337, 0x0060833B, 0x0060834B, 0x0060834D, 0x00608373, 0x00608416, 0x00608422, 0x00608424, 0x0060842B, 0x00608435, 0x00608437, 0x00608457],
        reason: "a Window's background surface (+0x19c) is only stored by its constructor and reset, which store 0 (0x00603685, 0x00603aba); the other stores to +0x19c (0x004efb0e, 0x00559a0e) are of other structures, and nothing takes the field's address; and its rectangle is never null: slot 0x13c's only caller, windows_redraw (0x00609385), forwards its own, which all its callers pass (0x0060949e, 0x00609b33, 0x00609d7c, engine_sink_paint's &rcPaint at 0x006300e8; window_redraw_area's none at 0x00609443 never runs)",
    },
    Unreachable {
        name: "window_create_base",
        blocks: &[0x00603F8E, 0x00604009, 0x00604039, 0x0060424A, 0x0060425C],
        reason: "its only caller, window_create (0x00602147), makes forms, whose slot 0x120 answers `this` in all 74 form vtables, so the refusal of a form's flags never runs; and jgl is made by engine_start, whose only caller (0x0056c31a) passes flag 0x8000, before any window and released only at the shutdown; the window refreshed with it is always none: window_create forwards its eighth argument, which every caller passes 0 or a register it cleared (0x0047b858, 0x0047e6c9, 0x00486734, 0x004971c8, 0x004fd0f8, 0x005230b4, 0x0053ac0d, 0x005574d1, 0x0058c91f, 0x005cf66d) and window_set_rect its sixth, 0 at all its callers",
    },
    Unreachable {
        name: "window_set_rect",
        blocks: &[0x006021E8],
        reason: "all 18 callers pass a rectangle: a local's or a field's address (lea), 0x009b22c0 (0x0049dc4a), or progress_window_open's (0x0062ca7e), which its one caller makes a local (0x005586de); the entry has no data or code-pointer reference",
    },
    Unreachable {
        name: "window_redraw_rect",
        blocks: &[0x006025AC, 0x006025B6, 0x006025C0],
        reason: "its three callers pass a local's or a field's address (0x004fb299, 0x005579e4, 0x005701a9), and the entry has no data or code-pointer reference, so the redraw of the whole surface never runs",
    },
    Unreachable {
        name: "window_redraw_area",
        blocks: &[0x00609441],
        reason: "its only caller, form_redraw, passes its local rectangle (0x00602573..0x0060257a), and the entry has no data or code-pointer reference, so the redraw of the whole screen never runs",
    },
    Unreachable {
        name: "form_blit_rect",
        blocks: &[0x006026FB, 0x00602738],
        reason: "its only caller passes a local rectangle (0x0061b42a), and the entry has no data or code-pointer reference, so the blit of the whole form never runs; a form presents itself only once made, and window_create (0x00602030) fails without the surface's jgl surface",
    },
    Unreachable {
        name: "list_part_set_allocation",
        blocks: &[0x0060C67C, 0x0060C68F, 0x0060C69B, 0x0060C6AB, 0x0060C6B4, 0x0060C6CC, 0x0060C6D9, 0x0060C6E6, 0x0060C6F5, 0x0060C703, 0x0060C707, 0x0060C710],
        reason: "its calls pass 0 bytes: 0x00621cb5 pushes 0, and popup_choices_set_allocation (0x00619a6b to 0x00619ad2) and choice_grid_prepare (0x006149fc) pass on their own argument, which their one call each passes from popup_clear_choices' bytes (0x006106db, 0x00619ab4), 0 from every caller (civ3/ui/popup_reset.cpp); so an arena of its own is never made",
    },
    Unreachable {
        name: "popup_choices_set_kind",
        blocks: &[0x0061932C, 0x00619370],
        reason: "its one call (0x00611bef in popup_show) passes the popup's kind (+0x166c, 0x00611bc5), which popup_clear_choices and the script's reader set to 1, 2, 4 or 0x10 only (civ3/ui/popup_reset.cpp, civ3/ui/popup_script.cpp): the picture grid's case (8) and the other kinds' never run",
    },
    Unreachable {
        name: "check_box_set_text",
        blocks: &[0x0061E13C],
        reason: "its five calls push the buffer 0x0073da38, never none, so the refusal of no text never runs",
    },
    Unreachable {
        name: "picker_enable",
        blocks: &[0x00621CF8],
        reason: "its one call (0x0058318d, in 0x00582f80) pushes 0, so the enable's path never runs",
    },
    Unreachable {
        name: "text_field_group_set_label",
        blocks: &[0x0061FBCE, 0x0061FBDA],
        reason: "its one call (0x00610f1f in popup_read_script) is made only with a text (civ3/ui/popup_script.cpp, `if (text)`) and pushes index 0, so the clear of a label for no text never runs",
    },
    Unreachable {
        name: "civilization_civ_color",
        blocks: &[0x00539E02],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4, 0x00539ddc) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "civilization_dark_color",
        blocks: &[0x00539EB2],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "civilization_color",
        blocks: &[0x00539F62],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "civilization_text_color",
        blocks: &[0x0053A012],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "player_dim_color",
        blocks: &[0x0055A4CA],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "diplomacy_form_draw_advice",
        blocks: &[0x00518391],
        reason: "the RGB565 grey, where jgl's IsRGB565 (slot 0xb4, 0x0051836b) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "color_red_byte",
        blocks: &[0x005508E7],
        reason: "the RGB565 red, where jgl's IsRGB565 (slot 0xb4, 0x005508d8) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "color_green_byte",
        blocks: &[0x0057B217],
        reason: "the RGB565 green, where jgl's IsRGB565 (slot 0xb4, 0x0057b208) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "opengl_set_color",
        blocks: &[0x0062B4AC, 0x0062B4F3],
        reason: "the RGB565 red and green, where jgl's IsRGB565 (slot 0xb4, 0x0062b49d and 0x0062b4e8) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "map_view_tint_land",
        blocks: &[0x00578CFF, 0x00578D2C, 0x00578D5E, 0x00578D8B, 0x00578E31],
        reason: "the RGB565 channels and pixel, where jgl's IsRGB565 (slot 0xb4, 0x00578cf4 to 0x00578e0b) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "replay_paint_tile_territory",
        blocks: &[0x00579413, 0x00579440, 0x00579476, 0x005794A3, 0x0057954F],
        reason: "the RGB565 channels and pixel, where jgl's IsRGB565 (slot 0xb4, 0x00579408 to 0x00579529) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "replay_clear_tile_territory",
        blocks: &[0x005796A2, 0x005796D7, 0x0057970A, 0x00579737, 0x005797D4],
        reason: "the RGB565 channels and pixel, where jgl's IsRGB565 (slot 0xb4, 0x00579697 to 0x005797ae) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "credits_draw",
        blocks: &[
            0x004F7F4C, 0x004F81F1, 0x004F839B, 0x004F8617, 0x004F8620, 0x004F8637, 0x004F864A, 0x004F86BD, 0x004F86D7, 0x004F86DC,
            0x004F86F1, 0x004F8715, 0x004F874D, 0x004F8756, 0x004F876B, 0x004F8782,
        ],
        reason: "the RGB565 grey of the entries' lines (0x004f7f4c, 0x004f81f1, 0x004f839b), where jgl's IsRGB565 (slot 0xb4, 0x004f7f37, 0x004f81dc and 0x004f8386) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378); and the stages after the fade (5 to 7) and a stage past them (0x004f8617 on): once every line has gone up the stage is 3 or 4, as the paint (0x004f89cb) draws none at 0 and 1 and 2 return before (0x004f7e38, 0x004f84dc); the stage is set only to 0 and 1 by credits_run (0x004f8a2b, 0x004f8a55), 2 to 4 here (0x004f84bb, 0x004f84f0, 0x004f8556) and 6 and 7 in stages 5 and 6 (0x004f86bd, 0x004f86f1), never to 5, and the object is the global credits (0x00a283f0), whose address only 0x004f7471, 0x004f7491 and 0x0055057a take",
    },
    Unreachable {
        name: "dotted_hline16",
        blocks: &[0x0062F73F, 0x0062F746, 0x0062F74D],
        reason: "the colour's conversion for a surface format other than RGB555: its +4 (the slot 0xe4 at 0x0062f72d) 1, whose palette's RGB565 table (slot 0x1c) it takes, or another value, which returns: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "dotted_vline16",
        blocks: &[0x0062F90F, 0x0062F916, 0x0062F91D],
        reason: "the colour's conversion for a surface format other than RGB555: its +4 (the slot 0xe4 at 0x0062f8fd) 1, whose palette's RGB565 table (slot 0x1c) it takes, or another value, which returns: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
    Unreachable {
        name: "color_from_rgb",
        blocks: &[0x0048D1A8],
        reason: "the RGB565 pixel, where jgl's IsRGB565 (slot 0xb4, 0x0048d188) answers 1: graphsy's IsRGB565 (0x1003bf10) is `xor eax,eax; ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat; #378)",
    },
];
