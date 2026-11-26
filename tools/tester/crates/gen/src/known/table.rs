//! The known differences' table, its addresses as numbers (game_place's, M1): `known.rs` has what it means.

use super::*;

pub static KNOWN: &[Known] = &[
    Known {
        pattern: "^override replay_(catch_up|first_turn_caught_up) \\| civ3_replay_(catch_up|first_turn_caught_up) against ",
        reason: "the turns that the replay's catch-up adds (0x0058b7b0, and through it 0x0058b8e0) take a byte of the original's frame that nothing set at their 0x24 ([esp+13h], 0x0058b81f, stored at 0x0058b82a, dead-copies.toml), which neither the game nor a save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither); the hand-written catch-up writes 0: that byte of each new turn only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("replay_turn_vtable"), offset: 0x24, size: 0x1 }], ..NONE },
        states: Count::Recorded(81),
    },
    Known {
        pattern: "^override replay_(last_turn_number|screen_(show|set_up|left_up|tick|draw|popup_tick|add_date|show_entry)) \\| civ3_replay_(last_turn_number|screen_(show|set_up|left_up|tick|draw|popup_tick|add_date|show_entry)) against ",
        reason: "the turns that the replay's catch-up adds where the game's turn is past the log's last (0x0058b7b0), which the replay screen reaches through the log's last turn's number (0x0058be80) and its first turn (0x0058b8e0): its set-up (0x0058cbe9, through its show), its buttons (0x0058d23e, 0x0058d3b7, 0x0058d46a, 0x0058d56f), its play (0x0058dc25, 0x0058dcd8), its drawings (0x0058e248, 0x0058e2eb, 0x0058fded, 0x0058fe91, 0x0058e791, 0x0058e835) and its date (0x0058e3f9): each takes a byte of the original's frame that nothing set at its 0x24 ([esp+13h], 0x0058b81f, stored at 0x0058b82a, dead-copies.toml), which neither the game nor a save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither); the hand-written catch-up writes 0: that byte of each new turn only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("replay_turn_vtable"), offset: 0x24, size: 0x1 }], ..NONE },
        states: Count::Recorded(132),
    },
    Known {
        pattern: "^override (int_vector_construct_empty|lava_initialize|replay_city_tiles_initialize) \\| civ3_(int_vector_construct_empty|lava_initialize|replay_city_tiles_initialize) against ",
        reason: "an int vector made empty (int_vector_construct_empty, 0x004f4360, and the lava's and the replay's static vectors that it makes, 0x004f4330, 0x0058ac50): its allocator, an empty class's byte (std::allocator<int>), which the original copies from the top byte of the dword that its `push ecx` reserves (0x004f4363, dead-copies.toml) and the rewrite writes 0; the vectors' code never reads it (civ3/game/int_vector.cpp's methods take only the pointers): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }, Range { base: Base::Zero, offset: 0x216283cc, size: 0x1 }, Range { base: Base::Zero, offset: 0x218885b4, size: 0x1 }], ..NONE },
        states: Count::Recorded(230),
    },
    Known {
        pattern: "^override mp_received_initialize \\| civ3_mp_received_initialize against ",
        reason: "the network layer's queue of received messages (mp_received, 0x009afa24): its deque's allocator, an empty class's byte, which the original copies from the top byte of the dword that its `push ecx` reserves (0x0049b031, through the constructor's store at 0x0049c61a, dead-copies.toml) and the rewrite writes 0; the queue's code takes only the iterators, the map and the count: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x215afa24, size: 0x1 }], ..NONE },
        states: Count::Recorded(50),
    },
    Known {
        pattern: "^override mp_hosts_initialize \\| civ3_mp_hosts_initialize against ",
        reason: "the network layer's hosts found (mp_hosts, 0x009afa18): its list's allocator, an empty class's byte, which the original copies from the top byte of the dword that its `push ecx` reserves (0x0049b441, stored at 0x0049b447, dead-copies.toml) and the rewrite writes 0; the list's code takes only the sentinel and the count: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x215afa18, size: 0x1 }], ..NONE },
        states: Count::Recorded(51),
    },
    Known {
        pattern: "^override stealth_target_candidates_initialize \\| civ3_stealth_target_candidates_initialize against ",
        reason: "the stealth attack's static vector of candidates (0x00ca395c): its allocator, an empty class's byte (std::allocator<int>), which the original copies from the top byte of the dword that its `push ecx` reserves (0x005b67d1, dead-copies.toml) and the rewrite writes 0; the vectors' code never reads it (civ3/game/int_vector.cpp's methods take only the pointers): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x218a395c, size: 0x1 }], ..NONE },
        states: Count::Recorded(41),
    },
    Known {
        pattern: "^override campaign_record_construct \\| civ3_campaign_record_construct against ",
        reason: "a campaign record's entries' vector (the record's 0x24): its allocator, which the original copies from [esp+13h] (0x004a89fa, stored at 0x004a8a0e), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the record's code and its DataIO record (the count and the entries) never read it: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x24, size: 0x1 }], ..NONE },
        states: Count::Recorded(2173),
    },
    Known {
        pattern: "^override city_base_construct \\| civ3_city_base_construct against ",
        reason: "a city's timers' vector (the city's 0x378): its allocator, which the original copies from [esp+13h] (0x004ac73e, stored at 0x004ac748), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the vector's code takes only its pointers, and the city's save leaves it out: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x378, size: 0x1 }], ..NONE },
        states: Count::Recorded(77),
    },
    Known {
        pattern: "^override flak_units_construct \\| civ3_flak_units_construct against ",
        reason: "the flak units' vector (at its object's 0): its allocator, which the original copies from [esp+3] after its `sub esp, 38h` (0x005b25a8, stored at 0x005b25b6), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the vector's code takes only its pointers: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }], ..NONE },
        states: Count::Recorded(71),
    },
    Known {
        pattern: "^override flavors_write \\| civ3_flavors_write against ",
        reason: "the flavours that the write inserts up to the count: each one's relations' allocator (the flavour's 0x108), copied from the default flavour in the frame, whose allocator the original takes from [esp+3bh] (0x0052d578, stored at 0x0052d581), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the write saves only each flavour's version, name, relation count and relations, and the flavours' code takes only the vectors' pointers: that byte of each flavour only (Base::FieldElements: the vector at 0xc, flavours of 0x118 bytes)",
        allow: Allow { ranges: &[Range { base: Base::FieldElements("ecx", 0xc, 0x118), offset: 0x108, size: 0x1 }], ..NONE },
        states: Count::Recorded(87),
    },
    Known {
        pattern: "^override int_vector_construct \\| civ3_int_vector_construct against ",
        reason: "an int vector made from an allocator (0x0052d870): the byte its argument points to, which every one of its ten callers (0x0052cfcc, 0x0056e727, 0x0056e795, 0x00571abe, 0x00571b27, 0x00571bac, 0x00571c1b, 0x00573dbb, 0x00573e77 and 0x0057411c) points at [esp+13h] of its own frame, a byte none of them sets, and which the original copies at 0x0052d87a, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the vectors' code takes only the pointers: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }], ..NONE },
        states: Count::Recorded(81),
    },
    Known {
        pattern: "^override (unit_base_construct|unit_construct) \\| civ3_(unit_base_construct|unit_construct) against ",
        reason: "a unit's escorters' vector (the unit's 0x21c): its allocator, which the base constructor copies from [esp+13h] (0x005b289a, stored at 0x005b28a1), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the IDLS record is the vector's count and ids, and the escorters' code takes only the pointers: that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x21c, size: 0x1 }], ..NONE },
        states: Count::Recorded(147),
    },
    Known {
        pattern: "^override main_screen_construct \\| civ3_main_screen_construct against ",
        reason: "the main screen's redraw list (its 0x2e19c): its vector's allocator, which the constructor copies from [esp+13h] (0x004df1a8, stored at 0x004df1b2), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml), and its animator's (at 0x2e1b8) three vectors' allocators (the animator's 0x18dc, 0x18ec and 0x18fc), which the animator's constructor copies from its frame's [esp+3] and [esp+0bh] (0x004ee7d8, 0x004ee7fe, 0x004ee81e), and the hand-written one writes 0 (animator_construct's known difference); the vectors' code takes only their pointers, and no record holds them: those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x2e19c, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x2e1b8 + 0x18dc, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x2e1b8 + 0x18ec, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x2e1b8 + 0x18fc, size: 0x1 }], ..NONE },
        states: Count::Recorded(82),
    },
    Known {
        pattern: "^override main_screen_initialize \\| civ3_main_screen_initialize against ",
        reason: "the main screen that the static initialiser constructs (main_screen, 0x009f8700, at 0x215f8700 in the tests): its redraw list's allocator (the screen's 0x2e19c), which the constructor copies from [esp+13h] (0x004df1a8, stored at 0x004df1b2), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml), and its animator's (at 0x2e1b8) three vectors' allocators (the animator's 0x18dc, 0x18ec and 0x18fc), which the animator's constructor copies from its frame's [esp+3] and [esp+0bh] (0x004ee7d8, 0x004ee7fe, 0x004ee81e), and the hand-written one writes 0 (animator_construct's known difference); the vectors' code takes only their pointers, and no record holds them: those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x2162689c, size: 0x1 }, Range { base: Base::Zero, offset: 0x21628194, size: 0x1 }, Range { base: Base::Zero, offset: 0x216281a4, size: 0x1 }, Range { base: Base::Zero, offset: 0x216281b4, size: 0x1 }], ..NONE },
        states: Count::Recorded(82),
    },
    Known {
        pattern: "^override player_spawn_unit \\| civ3_player_spawn_unit against ",
        reason: "the unit that the spawn makes: its escorters' vector's allocator (the unit's 0x21c), which its base constructor copies from [esp+13h] (0x005b289a, stored at 0x005b28a1), a byte of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the IDLS record is the vector's count and ids, and the escorters' code takes only the pointers: that byte of each unit only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("unit_vtable"), offset: 0x21c, size: 0x1 }], ..NONE },
        states: Count::Recorded(1774),
    },
    Known {
        pattern: "^override unit_type_construct \\| civ3_unit_type_construct against ",
        reason: "a unit type's three int lists (the telepads at 0xdc, the stealth targets at 0xf8 and the building telepads at 0x110): their vectors' allocators at 8 into each, which the original copies from [esp+3] and twice from [esp+0bh] (0x0059c088, 0x0059c0b5 and 0x0059c0e1, stored at 0x0059c0a0, 0x0059c0cb and 0x0059c0ef), bytes of its frame that nothing set, an empty class's byte (std::allocator) that nothing reads, where the rewrite writes 0 (dead-copies.toml); the lists' code and the PRTO reader take only the counts and pointers: those three bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0xe4, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x100, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x118, size: 0x1 }], ..NONE },
        states: Count::Recorded(68),
    },
    Known {
        pattern: "^override campaign_screen_list_chosen \\| civ3_campaign_screen_list_chosen against ",
        reason: "the original's tail jump to its vtable's slot 0xd4 (0x004aabaa) passes the button's 2 in its own argument's slot, which the slot's callee pops (ret 4 at 0x004aab5e, 0x004aab7d, 0x004aab92) and nothing reads after; the rewrite calls the slot with an argument of its own, so that slot of its caller's keeps the key",
        allow: Allow { ranges: &[Range { base: Base::Reg("esp"), offset: -0x5ffc, size: 0x4 }], ..NONE },
        states: Count::Recorded(70),
    },
    Known {
        pattern: "^override file_window_create \\| civ3_file_window_create against ",
        reason: "the window's surface without a JGL surface after window_create (0x00602030 returns before surface_init gives it one where window_create_base or surface_init fails): the original draws the popups' frame (0x004a0241) in its local rectangle, which only the JGL surface's slot 0xd0 sets (0x004a0228), so at what the stack holds; the rewrite draws none (docs/re/departures.md, \"The file window's frame without a JGL surface\"); only the stubs' calls and answers can change, and what the later stubs' answers set: the three icons' sizes (sprite_from_surface's, +0x18 and +0x1c), the list's row height from the folder icon's (list part +0x38, at ecx+0x3a68), and the three words at +0x654 of OK and Cancel (ecx+0x135c, ecx+0x1a30) that the browser's open sets from its buttons' making",
        allow: Allow {
            ranges: &[
                Range { base: Base::Zero, offset: 0x218c3e8c, size: 0x8 },
                Range { base: Base::Zero, offset: 0x218c3eb8, size: 0x8 },
                Range { base: Base::Zero, offset: 0x218c3ee4, size: 0x8 },
                Range { base: Base::Reg("ecx"), offset: 0x135c, size: 0xc },
                Range { base: Base::Reg("ecx"), offset: 0x1a30, size: 0xc },
                Range { base: Base::Reg("ecx"), offset: 0x3a68, size: 0x4 },
            ],
            stub_traces: true,
            when: &[Ran { all: &[0x4a0235], none: &[0x4a0228], starts: &[] }],
            initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\0\0\0\0", offset: 0x278 }],
            known_fill: true,
            ..NONE
        },
        states: Count::Recorded(35),
    },
    Known {
        pattern: "^override date_format \\| civ3_date_format against ",
        reason: "a date of no unit (none of years, months and weeks: the GAME record's base_time_unit, which its reader takes unchecked) with the Mayan calendar's FDT 1 to 4: the original jumps past every case (0x005df336 to 0x005df572) and appends its local text buffer (0x005df58f), which only the cases of years and months fill, so what the stack holds; the rewrite appends an empty text (docs/re/departures.md, \"A Mayan date of no unit\"): the text appended to the output only",
        allow: Allow {
            ranges: &[Range { base: Base::Field("esp", -0x5ffc), offset: 0, size: 0x200 }],
            when: &[Ran { all: &[0x5df58f], none: &[], starts: &[0x5df572] }],
            within: &[Within { global: "date_calendar", lo: 1, hi: 4 }],
            known_fill: true,
            ..NONE
        },
        states: Count::Unset { recorded: 5, why: "0x005df58f appends an unset local string; which bytes precede its NUL depends on the generated code addresses left on the stack" },
    },
    Known {
        pattern: "^override victory_status_draw \\| civ3_victory_status_draw against ",
        reason: "the first page where the scenario's alliances win together and the screen player is out of the game: the leaders leave its entry at -1 (0x00544116; their alliances' loop, 0x00544149, sets it only for a player in the game, 0x0054417b and 0x005441a6), and the original draws the frame's dword below the values (0x0054472a, 0x0054490e: the last of its text buffer, which nothing set) as its score or points, where the rewrite draws 0 (docs/re/departures.md, \"The victory status of a player out of the game\"): the number's text in the call log only",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x544149], none: &[0x54417b, 0x5441a6], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Unset { recorded: 3, why: "0x0054472a and 0x0054490e read the frame's dword below the values, which can hold 0, the rewrite's value, by chance" },
    },
    Known {
        pattern: "^override game_popup_center_on_city \\| civ3_game_popup_center_on_city against ",
        reason: "a map_center line without a number (an empty one): its sscanf assigns nothing (0x0049fe3c), and the original takes what its frame holds at the number's local (0x104 below the entry esp, which the state gives as an earlier line left it) as an entered text's index, copies that text (0x0049fe5b to 0x0049fe7f) and centres the map on each explored city of its name (0x0049ff62); the rewrite centres nothing (docs/re/departures.md, \"A map_center directive without a number\"): the calls of the cities' search and centring only",
        allow: Allow {
            regs: &["eax"],
            stub_traces: true,
            when: &[Ran { all: &[0x49fe81], none: &[], starts: &[] }],
            initial: &[InitialBytes { base: InitialBase::Field("esp", -0x5ffc), data: b"\x00", offset: 0x0 }],
            known_fill: true,
            ..NONE
        },
        states: Count::Recorded(40),
    },
    Known {
        pattern: "^override graphsy_pump_other \\| jgl_graphsy_pump_other against ",
        reason: "the queue's first message past 0xff of the time 0xffffffff where it holds none up to 0xff (the first PeekMessageA, 0x1003d4ef, wrote nothing to the first of the three MSGs, and the second or third found one): the original keeps the first MSG as the earliest, whose time it set to -1, as no later time is below it (0x1003d541, its replacement at 0x1003d545 never runs), and takes off the queue and handles the message of the window and number that the first MSG's unset bytes hold (0x1003d560 to 0x1003d570); the rewrite takes and handles the one found (docs/re/departures.md, \"The message pump's earliest message\"); only the calls of PeekMessageA, TranslateMessage and DispatchMessageA can change",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x1003d4f5, 0x1003d528], none: &[0x1003d545], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Recorded(3),
    },
    Known {
        pattern: "^override map_renderer_draw_changed \\| civ3_map_renderer_draw_changed against ",
        reason: "the changed tiles' rectangle: the original joins each tile's rectangle (UnionRect, 0x004c4d8f) into its local at esp+0x1c, which nothing set before the first, so the rectangle it copies and fogs takes in what the stack held where that is not empty; the rewrite starts from an empty one (docs/re/departures.md, \"The map's changed tiles' rectangle\"); only the calls after can change, the copy's and the fog's, with the rectangle they are passed",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x4c4d8f], none: &[], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Recorded(739),
    },
    Known {
        pattern: "^override city_do_production \\| civ3_city_do_production against ",
        reason: "a city's order of a kind other than none, an improvement or a unit, which a save's city record gives (the tests' 3, its exact bytes at 0x50): the original's switch takes as its cost the local at its entry esp-4 (0x004b9a6e), which only the other kinds' cases write, so the stack's leftover decides whether the city keeps its shields or gets city_order_cost's (0x004b9a72 to 0x004b9a81); the rewrite takes a cost of 0 (docs/re/departures.md, \"A city's order of no kind\"); only the city's shields (0x44) and the city_order_cost call can change",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x44, size: 0x4 }], stub_traces: true, when: &[Ran { all: &[0x4b9a6e], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\x03\0\0\0", offset: 0x50 }], known_fill: true, ..NONE },
        states: Count::Recorded(13),
    },
    Known {
        pattern: "^override city_production_picker \\| civ3_city_production_picker against ",
        reason: "a city without an order (0x004b74fd to 0x004b77cc, which the AI's choice leaves where the city can build none of what it looks at): the original passes picker_select (0x004b77d8) the local its items' links are kept in, which nothing set yet, so the picker's choice is what the stack held; the rewrite chooses none, -1 (docs/re/departures.md, \"The production picker's choice without an order\"); only the choice's call and the picker's chosen (0x1c) can change",
        allow: Allow { ranges: &[Range { base: Base::Field("esp", -0x5ffc), offset: 0x1c, size: 0x4 }], stub_traces: true, when: &[Ran { all: &[0x4b77cc], none: &[], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Recorded(37),
    },
    Known {
        pattern: "^override city_set_up \\| civ3_city_set_up against ",
        reason: "a new city's order id (0x4c) and teleports this turn (0x36c), which neither the original's constructors nor its set-up set: the rewrite's set-up sets order id to -2 (\"no order yet\", so the first city_set_production does not return early on stale -1; docs/re/departures.md, \"A new city's order\") and teleports to 0 (docs/re/departures.md, \"A new city's teleports\"); those eight bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x4c, size: 0x4 }, Range { base: Base::Reg("ecx"), offset: 0x36c, size: 0x4 }], ..NONE },
        states: Count::Recorded(2112),
    },
    Known {
        pattern: "^override player_unlock_technology \\| civ3_player_unlock_technology against ",
        reason: "the game popup's picture (0x13d8 of the popup that get_popup_form gives, which the tests keep at 0x2000007c), where the original set it to its own sprite on its stack (0x00561a23) and leaves it as it returns, the sprite gone: the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000007c), offset: 0x13d8, size: 0x4 }], when: &[Ran { all: &[0x561a23], none: &[], starts: &[] }], ..NONE },
        states: Count::Recorded(39),
    },
    Known {
        pattern: "^override player_do_production_phase \\| civ3_player_do_production_phase against ",
        reason: "the game popup's picture (0x13d8 of the popup that get_popup_form gives, which the tests keep at 0x2000007c), where player_unlock_technology, which it reaches through a free tech, set it to its own sprite on its stack (0x00561a23) and leaves it as it returns, the sprite gone: the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000007c), offset: 0x13d8, size: 0x4 }], when: &[Ran { all: &[0x561a23], none: &[], starts: &[] }], ..NONE },
        states: Count::Unset { recorded: 0, why: "the filtered run's states reach the free tech's popup (3) where the full run's reach none: the count is the run's layout's, as a filtered run lays the tester's code out otherwise (README.md, \"Debugging a failure\")" },
    },
    Known {
        pattern: "^override (player_update_cities_and_units|volcano_lava|world_climate) \\| civ3_(player_update_cities_and_units|volcano_lava|world_climate) against ",
        reason: "the game popup's picture (0x13d8 of the popup that get_popup_form gives, which the tests keep at 0x2000007c), where player_unlock_technology, which they reach through a building's two free advances (city_production.cpp's add_or_remove_improvement), set it to its own sprite on its stack (0x00561a23) and leaves it as it returns, the sprite gone: the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000007c), offset: 0x13d8, size: 0x4 }], when: &[Ran { all: &[0x561a23], none: &[], starts: &[] }], ..NONE },
        states: Count::Recorded(3),
    },
    Known {
        pattern: "^override mp_receive_unlock_technology \\| civ3_mp_receive_unlock_technology against ",
        reason: "the game popup's picture (0x13d8 of the popup that get_popup_form gives, which the tests keep at 0x2000007c), where player_unlock_technology, which the message's unlock calls (0x00479cb7), set it to its own sprite on its stack (0x00561a23) and leaves it as it returns, the sprite gone: the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000007c), offset: 0x13d8, size: 0x4 }], when: &[Ran { all: &[0x561a23], none: &[], starts: &[] }], ..NONE },
        states: Count::Recorded(193),
    },
    Known {
        pattern: "^override player_choose_research \\| civ3_player_choose_research against ",
        reason: "the game popup's picture (0x13d8 of the popup that get_popup_form gives, which the tests keep at 0x2000007c), where the original set it to its own sprite on its stack (0x00562d07, 0x00562e2b) and leaves it as it returns, the sprite gone: the rewrite drops it (docs/re/departures.md, \"The game popup's picture after its caller\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000007c), offset: 0x13d8, size: 0x4 }], when: &[Ran { all: &[0x562d07], none: &[], starts: &[] }, Ran { all: &[0x562e2b], none: &[], starts: &[] }], ..NONE },
        states: Count::Recorded(50),
    },
    Known {
        pattern: "^override civilopedia_section_construct \\| civ3_civilopedia_section_construct against ",
        reason: "a head's chosen row (0x134), which the original's constructor leaves as the heap had it and the list's first choice compares (0x004d5ee4): the rewrite's sets none, -1 (docs/re/departures.md, \"A section's head's chosen row\"); those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x134, size: 0x4 }], ..NONE },
        states: Count::Recorded(676),
    },
    Known {
        pattern: "^override military_advisor_mouse_move \\| civ3_military_advisor_mouse_move against ",
        reason: "the leaders' cursor set (0x28d34, by 0x0056fc52 on an earlier move) and no region under the pointer (0x0060f240 leaves the local unset, 0x0056fc04 taken): the original tests the unset local at 0x0056fe2b, whatever earlier code left, and keeps the cursor on 6 or 7; the rewrite takes no region and restores it (docs/re/departures.md, \"The military advisor's cursor\"); only the flag and the calls after it can change",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x28d34, size: 0x1 }], stub_traces: true, when: &[Ran { all: &[0x56fe2b], none: &[0x56fc0a], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\x01", offset: 0x28d34 }], known_fill: true, ..NONE },
        states: Count::Recorded(407),
    },
    Known {
        pattern: "^override diplomacy_form_mouse_move \\| civ3_diplomacy_form_mouse_move against ",
        reason: "the force feedback for a list's row the mouse came to (0x0050c798, 0x0050c993) where the lists' search never reached its walk (0x0050c30c): the original reads the row's category at 0x0050c7ae or 0x0050c9ab, then the list's side and the Civilopedia's flag, from locals only the search sets, whatever earlier code left, and plays an effect for a leftover category of 0 to 10; the rewrite takes no row and plays none (docs/re/departures.md, \"The diplomacy screen's feedback over its lists\"); the effect's call takes a result of the stubs' queue, so what the function works out after it from the stubs' answers can change too: the rows under the mouse of their list and of the table, the box, the expression, the parts drawn again and the calls",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0xea1, size: 0x6 }, Range { base: Base::Reg("ecx"), offset: 0xeb8, size: 0xc }, Range { base: Base::Reg("ecx"), offset: 0xef8, size: 0x4 }, Range { base: Base::Reg("ecx"), offset: 0x206c, size: 0x4 }], stub_traces: true, when: &[Ran { all: &[0x50c7ae], none: &[0x50c30c], starts: &[] }, Ran { all: &[0x50c9ab], none: &[0x50c30c], starts: &[] }], ..NONE },
        states: Count::Recorded(25),
    },
    Known {
        pattern: "^override surface_text_width_n \\| civ3_surface_text_width_n against ",
        reason: "the short dropdown label repeats the nine-byte command skip at '=' and advances past its NUL; the original measures unset bytes, while the rewrite ends the label at the text's end (docs/re/departures.md, \"Drop-down labels that run past the text\"); only the width and measurement-call log can change",
        allow: Allow { regs: &["eax"], stub_traces: true, when: &[Ran { all: &[0x5fe745, 0x5fe780], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"$DROPLINK1choice=target>~\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: Count::Recorded(85),
    },
    Known {
        pattern: "^override surface_wrap_text \\| civ3_surface_wrap_text against ",
        reason: "the same exact short dropdown-label overrun, after the prefix fit on the line: end the label instead of wrapping unset bytes; only the returned split, remaining/cumulative width, dropdown state and measurement-call log can change (docs/re/departures.md, \"Drop-down labels that run past the text\")",
        allow: Allow { regs: &["eax"], ranges: &[Range { base: Base::Field("esp", -24568), offset: 0x0, size: 0x4 }, Range { base: Base::Reg("ecx"), offset: 0x48, size: 0x4 }, Range { base: Base::Zero, offset: 0x218ab2c0, size: 0x4 }], stub_traces: true, when: &[Ran { all: &[0x5fe3fa, 0x5fe41e], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"$DROPLINK1choice=target>~\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: Count::Recorded(79),
    },
    Known {
        pattern: "^override process_text_snippet \\| civ3_process_text_snippet against ",
        reason: "a numeric plural selector's first gender-dependent choice reads its unset gender local (0x0061c025); use masculine/0, docs/re/departures.md, \"The gender of a numeric selector\"; these generated selectors have one-character alternatives, so only output byte 0 changes",
        allow: Allow { ranges: &[Range { base: Base::Field("esp", -24568), offset: 0x0, size: 0x1 }], when: &[Ran { all: &[0x61c025, 0x61c105], none: &[0x61c061], starts: &[] }, Ran { all: &[0x61c025, 0x61c10e], none: &[0x61c061], starts: &[] }, Ran { all: &[0x61c025, 0x61c127], none: &[0x61c061], starts: &[] }], ..NONE },
        states: Count::Recorded(14),
    },
    Known {
        pattern: "^(shld|shrd) r16, r16, imm \\|",
        reason: "shld/shrd with 16-bit operands are not translated (lift error, traps); the game has none",
        allow: Allow { kinds: 0x4, ..NONE },
        states: Count::Recorded(6624),
    },
    Known {
        pattern: "^override edit_field_character \\| civ3_edit_field_character against ",
        reason: "a copy or cut of the selection (Ctrl+C, Ctrl+X): the original's strncpy (0x00624c89) fills its GlobalAlloc block of the selection's length and one (0x00624c42) but for its last byte, the NUL, which it leaves as the block held it and the clipboard takes as a character where it is not 0; the rewrite writes the NUL (docs/re/departures.md, \"The clipboard's copy past its selection\"). The block is the run's last of the tester's heap (alloc in gen-stubs' helpers.rs), so its last byte is one of the 8 below the heap's next free byte (HEAP, 0x2000001c) after it, the others written alike by both or the heap's slack: that byte only",
        allow: Allow { ranges: &[Range { base: Base::At(0x2000001c), offset: -0x9, size: 0x8 }], when: &[Ran { all: &[0x624c89], none: &[], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Unset { recorded: 3, why: "the original's byte is what the tester's heap held, which can be 0, as the rewrite's is" },
    },
    Known {
        pattern: "^override jgl_surface_construct \\| jgl_jgl_surface_construct against ",
        reason: "a new jgl surface's colours_serial (0x78), the serial number of the palette its DIB section's colours came from, which the original's constructor (0x100015f0) leaves as jgl's heap gave it and the rewrite's sets to 0xffffffff, which no palette's serial number is, as the debug heap's 0xcdcdcdcd is not: the palette's constructor and invalidate set 0 and its renew 1 to 0xffff (jgl/surface.cpp); its one reader is set_palette (0x10001ca0), which sets the colours for any other number: those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x78, size: 0x4 }], ..NONE },
        states: Count::Unset { recorded: 85, why: "the original leaves the block's bytes there, the world's zeros as jgl's heap gives them, or the fill's where another fill runs, which can be 0xffffffff, as the rewrite's are" },
    },
    Known {
        pattern: "^override graphsy_new_surface \\| jgl_graphsy_new_surface against ",
        reason: "the new jgl surface's colours_serial (0x78), as graphsy slot 0x7c's call of the constructor (0x1003c02a) leaves it: the original's constructor (0x100015f0) leaves the bytes jgl's heap gave, and the rewrite's sets 0xffffffff, which no palette's serial number is (jgl_surface_construct's known difference above); the surface found by its vtable (surface_vtable): those four bytes only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("surface_vtable"), offset: 0x78, size: 0x4 }], ..NONE },
        states: Count::Unset { recorded: 0, why: "the original leaves the tester's heap's bytes there, which can be 0xffffffff, as the rewrite's are" },
    },
    Known {
        pattern: "^override edit_field_paint \\| civ3_edit_field_paint against ",
        reason: "a selection on one line of an edit field of several lines whose caret's line is scrolled out of view (the mouse's wheel, 0x006259e0): the original tints it at a top it reads from a local that it sets only where the caret's line is shown (0x00624307, read at 0x00624353 and in the tints from 0x00624691), which holds what earlier calls left on its stack; the rewrite takes that line's top as the caret's would be (docs/re/departures.md, \"The edit field's selection, scrolled out of view\"): only the tints' rectangles change, which the call log has; its change flag is clear (with it set, the paint first scrolls the caret's line into view)",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x624353, 0x6245d8], none: &[], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("ecx"), data: b"\x00\x00\x00\x00", offset: 0x1938 }], known_fill: true, ..NONE },
        states: Count::Recorded(12),
    },
    Known {
        pattern: "^override domestic_advisor_sort \\| civ3_domestic_advisor_sort against ",
        reason: "every city past the first pass's bound (9999): the original marks taken the row of a local it never set (written at 0x00521ff7, read at 0x00522017), here left at 0x300, a word past the list; the rewrite takes the first row, which the final copy overwrites (docs/re/departures.md, \"The advisors' sorts past their bounds\"): only that stray word differs",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x4680, size: 0x2 }], when: &[Ran { all: &[0x522017], none: &[0x521ff7], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("esp"), data: b"\x00\x03\x00\x00", offset: -0x6418 }], ..NONE },
        states: Count::Recorded(8),
    },
    Known {
        pattern: "^override culture_advisor_sort \\| civ3_culture_advisor_sort against ",
        reason: "every city past the first pass's bound (99999999): the original marks taken the row of a local it never set (written at 0x004fc1cc, 0x004fc21e, 0x004fc294, 0x004fc31d, 0x004fc36f and 0x004fc41c, read at 0x004fc43f), here left at 0x300, a dword past the list; the rewrite takes the first row, which the final copy overwrites (docs/re/departures.md, \"The advisors' sorts past their bounds\"): only that stray dword differs",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x3550, size: 0x4 }], when: &[Ran { all: &[0x4fc43f], none: &[0x4fc1cc, 0x4fc21e, 0x4fc294, 0x4fc31d, 0x4fc36f, 0x4fc41c], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Reg("esp"), data: b"\x00\x03\x00\x00", offset: -0x6418 }], ..NONE },
        states: Count::Recorded(12),
    },
    Known {
        pattern: "^override unit_ai_captive_home \\| civ3_unit_ai_captive_home against ",
        reason: "the game's bug: where no path to a victory location of the unit's landmass was searched, the original's second pass compares the length a search that never ran left in its local; the hand-written one finds none then and asks nothing more (a departure the user chose, docs/re/departures.md, \"The captive's victory location\"), which changes its result and the calls of count_units_at's stub that the second pass makes",
        allow: Allow { regs: &["eax"], stub_traces: true, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }], ..NONE },
        states: Count::Recorded(50),
    },
    Known {
        pattern: "^override unit_ai_(take_captive_home|army|defence|offence) \\| civ3_unit_ai_(take_captive_home|army|defence|offence) against ",
        reason: "the same bug, through the captive's way home (take_captive_home, which the attackers, the defenders and the armies take with a captive in Reverse Capture the Flag): its choice decides the move that follows, the go-to's or the rest of the move function's, which can end in the original's own divide error where the rest divides by an army's move points of none (an army without units, as form_army makes one before any unit joins it, of a type whose first strategy is defence, at a road movement rate of 1: the defenders' attack search, 0x00452f57)",
        allow: Allow { kinds: 0x7, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }], ..NONE },
        states: Count::Recorded(359),
    },
    Known {
        pattern: "^override unit_ai_naval_transport \\| civ3_unit_ai_naval_transport against ",
        reason: "the same bug, where a transport carrying a captive heads for its home; and the port search's, which asks whether a captive is on the tile the last scan of the map ended on, unset where no scan ran, which the hand-written one takes as no tile (docs/re/departures.md, \"The naval transport's port search\"): either decides the move that follows",
        allow: Allow { kinds: 0x3, when: &[Ran { all: &[0x44f637], none: &[0x44f5b5], starts: &[] }, Ran { all: &[0x45b809], none: &[0x45a759, 0x45aa43, 0x45b06d], starts: &[] }], ..NONE },
        states: Count::Unset { recorded: 10, why: "0x0044f637 and 0x0045b809 read unset search locals; a leftover pointer can coincide with the rewrite's no-result choice depending on code/stack layout" },
    },
    Known {
        pattern: "^override map_make_regions \\| civ3_map_make_regions against ",
        reason: "a deliberate departure (docs/re/departures.md, \"The map's first region choice\"): the map's first choice of a region with a neighbour off the map reads the words its frame's end holds before any choice of the map wrote them, what the shuffle's last draw left there, which the hand-written one takes as no region: in the states whose original skipped a neighbour off the map (a check's jump to 0x005ee99d, which the choice's own skips enter at 0x005ee995), the regions of the tiles and the landmasses' counts of them (the map's words at 0x3c and 0x38)",
        allow: Allow { ranges: &[Range { base: Base::Field("ecx", 0x3c), offset: 0x0, size: 0x20000 }, Range { base: Base::Field("ecx", 0x38), offset: 0x0, size: 0x20000 }], when: &[Ran { all: &[], none: &[], starts: &[0x5ee99d] }], ..NONE },
        states: Count::Recorded(8),
    },
    Known {
        pattern: "^override shade_tables_make \\| civ3_shade_tables_make against ",
        reason: "the explosion palette's PCX not opened (pcx_read returns 6 at 0x005fc9dd before it gives the palette its entries, and palette_construct, 0x005fbfa0, leaves no jgl palette): the original skips the entries' call (0x0062c10e) and picks the colours from its RGB buffer unset, while the rewrite takes none (docs/re/departures.md, \"The shade tables without a palette\"); only the tables past the 15 shades (the heap from 0x241f0008, the end of 15 tables of 0x10000 bytes, to 0x242f0008, the end of the 31 that 16 colours make, which the RGB555 indices, as jgl's IsRGB565 answers 0, stay in), the heap's next block and the call log, whose operator new's size follows the tables' count, can change",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x2000001c, size: 0x4 }, Range { base: Base::Zero, offset: 0x241f0008, size: 0x100000 }], stub_traces: true, when: &[Ran { all: &[0x62c121], none: &[0x62c10e], starts: &[] }], initial: &[InitialBytes { base: InitialBase::Field("esp", -24572), data: b"\x00\x00\x00\x00", offset: 0x0 }], known_fill: true, ..NONE },
        states: Count::Recorded(24),
    },
    Known {
        pattern: "^override aerial_view_load_cultures \\| civ3_aerial_view_load_cultures against ",
        reason: "a culture group past the editor's five (a scenario's RACE record's, which its reader takes unchecked, biq/civilization.cpp; the one caller passes any culture above -1, 0x0040cf53): the original's switches of the palace's and the walls' names (0x0040d6aa, 0x0040d892 and 0x0040e0ce) copy nothing, and it names their files from the buffer at its esp+0x3d8 that nothing set, where the rewrite loads none of them (docs/re/departures.md, \"The City View's unnamed culture\"): with no walls' case run (0x0040e0da, 0x0040e0f0, 0x0040e106, 0x0040e11c, 0x0040e132), only the call log and the sprites those loads fill, the walls' pieces 5 to 13 (the view's 0x1824 to 0x1844) and the palaces' pictures and shadows (its buildings 0 and 0x4e, at 0x1278, 0x13b0, 0x14f0 and 0x1628), can differ; and as the stubs answer the reads in turn, the original's reads of the palace's unnamed files shift the answers its later claims and reads take (the culture's fourth sheet, 0x0040db5d on), whose arts may be any building's (aerial_view_building_of): the claims (the view's art_taken at 0xf60 and art_of at 0x1000) and any building's sprite and shadow (those at 0x1278 and 0x14f0, 0x9e each)",
        allow: Allow { ranges: &AERIAL_CULTURE_RANGES, stub_traces: true, when: &[Ran { all: &[0x40e146], none: &[0x40e0da, 0x40e0f0, 0x40e106, 0x40e11c, 0x40e132], starts: &[] }], ..NONE },
        states: Count::Recorded(100),
    },
    Known {
        pattern: "^override mp_records_take_leaders \\| civ3_mp_records_take_leaders against ",
        reason: "the last LEAD record's take: the original tests the dword 0x70 bytes into each record, the next one's custom_civ_data (0x00493e2e), for the last on into the heap past the scenario's array of them, which no record set, where the rewrite takes it as 0 (docs/re/departures.md, \"The leaders' names past the last record\"): the name and gender of the last leader's player's record only, of the worlds' three or nine leaders (gen-ui's player_setup: records 3 and 9 of mp_player_records)",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x215108c0, size: 0x10 }, Range { base: Base::Zero, offset: 0x21510dd4, size: 0x4 }, Range { base: Base::Zero, offset: 0x21512e28, size: 0x10 }, Range { base: Base::Zero, offset: 0x2151333c, size: 0x4 }], when: &[Ran { all: &[0x493e7f], none: &[], starts: &[] }], known_fill: true, ..NONE },
        states: Count::Recorded(79),
    },
    Known {
        pattern: "^override mp_play_animations \\| civ3_mp_play_animations against ",
        reason: "an interception's end (action 6, 0x0046c8a4) where no look-up of the walk set the other unit's local at esp+0x18: neither an action 3's play or end (0x0046c19a, 0x0046c1c3, 0x0046c651) nor the entry's own play (0x0046c274, 0x0046c27a), which the City View, the advisors or a nuclear unit or cruise missile skip (0x0046c0f1, 0x0046c103, 0x0046c115, 0x0046c126): the original reads the id at 0x20 of what its frame held there (0x0046c8bf; the state gives one of the world's units, as an earlier walk's look-up leaves it), the rewrite takes the entry's own other unit (docs/re/departures.md, \"An interception's other unit\"): the interception's message (kind 0x49) in the call log only",
        allow: Allow { stub_traces: true, when: &[Ran { all: &[0x46c8a4], none: &[0x46c19a, 0x46c1c3, 0x46c274, 0x46c27a, 0x46c651], starts: &[] }], ..NONE },
        states: Count::Recorded(12),
    },
    Known {
        pattern: "^override spaceship_screen_fill \\| civ3_spaceship_screen_fill against ",
        reason: "a scenario of one to nine kinds of part (the RULE record's count, which its reader clamps to 0 to 100; the player's array holds that many, player_allocate_arrays, 0x00567a17): the original reads ten of the array (0x005a3d19), on into the heap past it, before the art's load refuses such a scenario (0x005a34bf), where the rewrite takes the parts past the count as not built (docs/re/departures.md, \"The spaceship screen's parts past the scenario's\"): the parts built (0xdb0) and the progress of the parts past the first (0xe30 to 0xe53) only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0xdb0, size: 0x4 }, Range { base: Base::Reg("ecx"), offset: 0xe30, size: 0x24 }], when: &[Ran { all: &[0x5a3d48], none: &[], starts: &[] }], within: &[Within { global: "scenario_spaceship_part_count", lo: 1, hi: 9 }], known_fill: true, ..NONE },
        states: Count::Recorded(28),
    },
    Known {
        pattern: "^override military_advisor_(construct|initialize) \\| civ3_military_advisor_(construct|initialize) against ",
        reason: "the allocators of the screen's two tables of rows (0x5b8 and 0x5d4), as its constructor makes them (and its static initializer, which constructs the global screen through it), which the original copies from a byte of its frame that nothing set ([esp+13h], 0x00573d78 and 0x00573e3d), an empty class's byte that nothing reads (the rows' code only copies the rows' own: dead-copies.toml), where the rewrite writes 0: those two bytes only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("military_advisor_vtable"), offset: 0x5b8, size: 0x1 }, Range { base: Base::Vtable("military_advisor_vtable"), offset: 0x5d4, size: 0x1 }], ..NONE },
        states: Count::Recorded(142),
    },
    Known {
        pattern: "^override unit_row_make \\| civ3_unit_row_make against ",
        reason: "a row's allocator, an empty class's byte (std::allocator<int>, the row's vector's) that nothing reads: the original stores the top byte of `this` there, its frame's spill of ecx (0x00577873, [esp+3] after the push of ecx), where the rewrite writes 0; the vector code only copies it (the row's copy, 0x00577662, dead-copies.toml): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }], ..NONE },
        states: Count::Recorded(65),
    },
    Known {
        pattern: "^override map_view_tile_construct \\| civ3_map_view_tile_construct against ",
        reason: "a map view's tile record's allocator, an empty class's byte that nothing reads: the original stores the top byte of `this` there, its frame's spill of ecx (0x005784a3, [esp+3] after the push of ecx, stored at 0x005784a7, dead-copies.toml), where the rewrite writes 0; the records' code takes only the vector's pointers (map_view_tile_destruct, int_vector_insert): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x4, size: 0x1 }], ..NONE },
        states: Count::Recorded(70),
    },
    Known {
        pattern: "^override luxury_list_construct \\| civ3_luxury_list_construct against ",
        reason: "the luxuries' list's allocator, an empty class's byte that nothing reads: the original stores a byte of its frame it never writes there ([esp+3] at 0x0041c868, stored at 0x0041c876, dead-copies.toml), where the rewrite writes 0 (#350): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }], ..NONE },
        states: Count::Recorded(73),
    },
    Known {
        pattern: "^override luxury_list_static_initialize \\| civ3_luxury_list_static_initialize against ",
        reason: "the luxuries' list's allocator, as luxury_list_construct's (its constructor, which the static initialiser calls on the global luxury_list, relocated to 0x213409e8): that byte only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x213409e8, size: 0x1 }], ..NONE },
        states: Count::Recorded(73),
    },
    Known {
        pattern: "^override replay_(construct|add|clear|add_first_turn) \\| civ3_replay_(construct|add|clear|add_first_turn) against ",
        reason: "the replay log's constructor and the turns that replay_add and the log's clear (its first turn's addition, 0x0058b000, through the clear's tail jump) make take a byte of the original's frame that nothing set (the log's 0x1c and each turn's 0x24, dead-copies.toml's stores), which neither the game nor a save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither); the hand-written ones write 0: those bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x1c, size: 0x1 }, Range { base: Base::Vtable("replay_turn_vtable"), offset: 0x24, size: 0x1 }], ..NONE },
        states: Count::Recorded(1040),
    },
    Known {
        pattern: "^override (replay_(destruct|delete|destroy|read)|game_start) \\| (civ3_replay_(destruct|delete|destroy|read)|civ3_game_start) against ",
        reason: "the first turn that the log's clear adds (0x0058b000, through the clear's tail jump), which the log's destructors, its read and the game's start (front_end.cpp's start, 0x0054f5d0) call: its 0x24 takes a byte of the original's frame that nothing set ([esp+13h], 0x0058b041, dead-copies.toml), which neither the game nor a save reads (replay_write and replay_turn_write, 0x0058b3a0 and 0x0058ade0, save neither; the destructors leave the turn allocated, as the original does); the hand-written clear writes 0: that byte of the turn only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("replay_turn_vtable"), offset: 0x24, size: 0x1 }], ..NONE },
        states: Count::Recorded(778),
    },
    Known {
        pattern: "^override scenario_(set_up|renew_flavors) \\| civ3_scenario_(set_up|renew_flavors) against ",
        reason: "the BIQ data's set-up makes FLAV's object anew (0x00595a70), whose constructor (0x0052ce58) takes its vector's allocator byte from a byte of its frame that nothing set; an allocator is an empty class, whose byte neither the game nor a scenario's FLAV section (flavors_write writes the version, name, count and flavours) reads, and the hand-written constructor's is 0: the new object's 0xc only",
        allow: Allow { ranges: &[Range { base: Base::Field("ecx", 0x3e2c), offset: 0xc, size: 0x1 }], ..NONE },
        states: Count::Recorded(138),
    },
    Known {
        pattern: "^override flavors_construct \\| civ3_flavors_construct against ",
        reason: "FLAV's object's constructor (0x0052ce58) takes its vector's allocator byte from a byte of its frame that nothing set; an allocator is an empty class, whose byte neither the game nor a scenario's FLAV section (flavors_write writes the version, name, count and flavours) reads, and the hand-written constructor's is 0: the object's 0xc only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0xc, size: 0x1 }], ..NONE },
        states: Count::Recorded(66),
    },
    Known {
        pattern: "^override flavors_read \\| civ3_flavors_read against ",
        reason: "the relations of the default flavour that FLAV's reader inserts copies of (0x0052d32f) take their allocator byte from a byte of the original's frame that nothing set, which the flavours' copy constructor (0x0052de04) copies into each new flavour's relations; an allocator is an empty class, whose byte neither the game nor a scenario's FLAV section (flavors_write writes the version, name, count and ints) reads, and the hand-written default's is 0: the first nine flavours' relations' (0x108 of each, the most flavours the tests' files have)",
        allow: Allow { ranges: &[Range { base: Base::Field("ecx", 0x10), offset: 0x108, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x220, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x338, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x450, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x568, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x680, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x798, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x8b0, size: 0x1 }, Range { base: Base::Field("ecx", 0x10), offset: 0x9c8, size: 0x1 }], ..NONE },
        states: Count::Recorded(25),
    },
    Known {
        pattern: "^override campaign_(entries_reset|record_read|record_clear|record_all_won|record_add|screen_init|screen_show) \\| civ3_campaign_(entries_reset|record_read|record_clear|record_all_won|record_add|screen_init|screen_show) against ",
        reason: "the cleared entry that the campaigns' record's reset and read fill their vector with (0x004a8889, 0x004a8d79) leaves its DataIO's last_error as its frame held it, which no constructor sets and the entries' copy constructor copies into each entry (stack-reads.toml's copy at 0x004ab7b5); nothing reads it (DataIO's code only sets it, in dataio_fail, 0x004fcc10, and the CMRC and GMRC records keep none of the DataIO), and the hand-written fill's is 0: the entries' last_error only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("campaign_entry_vtable"), offset: 0x4, size: 0x4 }], ..NONE },
        states: Count::Recorded(9783),
    },
    Known {
        pattern: "^override fighter_fight \\| civ3_fighter_fight against ",
        reason: "a sentry's battle that the attacker loses or breaks off, shown on this machine: fighter_fight (0x004a53a0) sets the defender's animation kind only for a fortified defender (0x004a56d9) or one it clears the orders of (0x004a56f6), and for a sentry reads the local unset (0x004a6f28, 0x004a706c) into the animation of the defender and of its army's unit, facing them 3 where it holds 7; the rewrite takes idle (docs/re/departures.md, \"A sentry's animation after a battle\"); only the listed units' animation kinds and directions (0x288, 0x284)",
        allow: Allow { ranges: &[Range { base: Base::Items("unit_list", 0x1c), offset: 0x284, size: 0x8 }], when: &[Ran { all: &[0x4a6f43], none: &[0x4a56d9, 0x4a56f0], starts: &[] }, Ran { all: &[0x4a7087], none: &[0x4a56d9, 0x4a56f0], starts: &[] }], known_fill: true, fill_stores: &[0x403cc4, 0x4a6f34, 0x4a6f69, 0x4a7078, 0x4a70ad], ..NONE },
        states: Count::Recorded(186),
    },
    Known {
        pattern: "^override unit_attack \\| civ3_unit_attack against ",
        reason: "a sentry's battle that the attacker loses or breaks off, shown on this machine: fighter_fight (0x004a53a0) sets the defender's animation kind only for a fortified defender (0x004a56d9) or one it clears the orders of (0x004a56f6), and for a sentry reads the local unset (0x004a6f28, 0x004a706c) into the animation of the defender and of its army's unit, facing them 3 where it holds 7; the rewrite takes idle (docs/re/departures.md, \"A sentry's animation after a battle\"); only the listed units' animation kinds and directions (0x288, 0x284)",
        allow: Allow { ranges: &[Range { base: Base::Items("unit_list", 0x1c), offset: 0x284, size: 0x8 }], when: &[Ran { all: &[0x4a6f43], none: &[0x4a56d9, 0x4a56f0], starts: &[] }, Ran { all: &[0x4a7087], none: &[0x4a56d9, 0x4a56f0], starts: &[] }], known_fill: true, fill_stores: &[0x403cc4, 0x4a6f34, 0x4a6f69, 0x4a7078, 0x4a70ad], ..NONE },
        states: Count::Recorded(42),
    },
    Known {
        pattern: "^override unit_step \\| civ3_unit_step against ",
        reason: "a sentry's battle that the attacker loses or breaks off, shown on this machine: fighter_fight (0x004a53a0) sets the defender's animation kind only for a fortified defender (0x004a56d9) or one it clears the orders of (0x004a56f6), and for a sentry reads the local unset (0x004a6f28, 0x004a706c) into the animation of the defender and of its army's unit, facing them 3 where it holds 7; the rewrite takes idle (docs/re/departures.md, \"A sentry's animation after a battle\"); only the listed units' animation kinds and directions (0x288, 0x284)",
        allow: Allow { ranges: &[Range { base: Base::Items("unit_list", 0x1c), offset: 0x284, size: 0x8 }], when: &[Ran { all: &[0x4a6f43], none: &[0x4a56d9, 0x4a56f0], starts: &[] }, Ran { all: &[0x4a7087], none: &[0x4a56d9, 0x4a56f0], starts: &[] }], known_fill: true, fill_stores: &[0x403cc4, 0x4a6f34, 0x4a6f69, 0x4a7078, 0x4a70ad], ..NONE },
        states: Count::Unset { recorded: 3, why: "fighter_fight's unset sentry animation local (0x004a6f28/0x004a706c) can equal idle or a prior frame's value; only the guarded animation fields are allowed" },
    },
    Known {
        pattern: "^override unit_escorted_step \\| civ3_unit_escorted_step against ",
        reason: "a sentry's battle that the attacker loses or breaks off, shown on this machine: fighter_fight (0x004a53a0) sets the defender's animation kind only for a fortified defender (0x004a56d9) or one it clears the orders of (0x004a56f6), and for a sentry reads the local unset (0x004a6f28, 0x004a706c) into the animation of the defender and of its army's unit, facing them 3 where it holds 7; the rewrite takes idle (docs/re/departures.md, \"A sentry's animation after a battle\"); only the listed units' animation kinds and directions (0x288, 0x284)",
        allow: Allow { ranges: &[Range { base: Base::Items("unit_list", 0x1c), offset: 0x284, size: 0x8 }], when: &[Ran { all: &[0x4a6f43], none: &[0x4a56d9, 0x4a56f0], starts: &[] }, Ran { all: &[0x4a7087], none: &[0x4a56d9, 0x4a56f0], starts: &[] }], known_fill: true, fill_stores: &[0x403cc4, 0x4a6f34, 0x4a6f69, 0x4a7078, 0x4a70ad], ..NONE },
        states: Count::Recorded(6),
    },
    Known {
        pattern: "^override main_screen_move_unit \\| civ3_main_screen_move_unit against ",
        reason: "a sentry's battle that the attacker loses or breaks off, shown on this machine: fighter_fight (0x004a53a0) sets the defender's animation kind only for a fortified defender (0x004a56d9) or one it clears the orders of (0x004a56f6), and for a sentry reads the local unset (0x004a6f28, 0x004a706c) into the animation of the defender and of its army's unit, facing them 3 where it holds 7; the rewrite takes idle (docs/re/departures.md, \"A sentry's animation after a battle\"); only the listed units' animation kinds and directions (0x288, 0x284)",
        allow: Allow { ranges: &[Range { base: Base::Items("unit_list", 0x1c), offset: 0x284, size: 0x8 }], when: &[Ran { all: &[0x4a6f43], none: &[0x4a56d9, 0x4a56f0], starts: &[] }, Ran { all: &[0x4a7087], none: &[0x4a56d9, 0x4a56f0], starts: &[] }], known_fill: true, fill_stores: &[0x403cc4, 0x4a6f34, 0x4a6f69, 0x4a7078, 0x4a70ad], ..NONE },
        states: Count::Unset { recorded: 1, why: "fighter_fight's unset sentry animation local (0x004a6f28/0x004a706c) can equal idle or a prior frame's value; only the guarded animation fields are allowed" },
    },
    Known {
        pattern: "^override menu_unit_items_construct \\| ",
        reason: "the list's allocator (0), an empty class's byte that the original copies from its frame's [esp+3], which nothing set (0x004e8778, stored at 0x004e8788), and an item's padding (0xb), which the original copies with the item's dword at 8 from the item it copies, and so from the blank items its constructor and main_screen_open_right_click_menu make on their stacks (0x004e8760, 0x004e8ac0) over bytes nothing set (dead-copies.toml's stores), and which nothing reads: the items' readers (menu_unit_item_construct, _assign, _before and _write_text, main_screen_open_right_click_menu) read 0 to 0xa only; the hand-written ones copy the item's fields; the hand-written one writes 0: those bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x0, size: 0x1 }, Range { base: Base::Elements("ecx", 0xc), offset: 0xb, size: 0x1 }], ..NONE },
        states: Count::Recorded(82),
    },
    Known {
        pattern: "^override unit_art_construct \\| civ3_unit_art_construct against ",
        reason: "its two lists' allocators (the units' art's 0x8c and 0x98), an empty class's byte that the original copies from its frame's [esp+3] and [esp+0bh], which nothing set (0x00405d58, 0x00405d85, stored at 0x00405d65 and 0x00405d93), and which nothing reads: the lists' code (ptr_list_insert, ptr_list_erase, the art's loads, refreshes and end) takes only the heads and sizes, and the value hash and the saves leave the units' art out; the hand-written one writes 0: those bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x8c, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x98, size: 0x1 }], ..NONE },
        states: Count::Recorded(69),
    },
    Known {
        pattern: "^override animator_construct \\| ",
        reason: "its three vectors' allocators (the animations' at 0x18dc, the battle effects' at 0x18ec, the battle units' at 0x18fc), an empty class's byte that the original copies from its frame's [esp+3] and [esp+0bh], which nothing set (0x004ee7d8, 0x004ee7fe, 0x004ee81e), and which nothing reads: the vectors' code (int_vector_erase, int_vector_insert, the animator's and the strikes' readers) copies and compares only their pointers, and the value hash and the saves leave the animator out; the hand-written one writes 0: those bytes only",
        allow: Allow { ranges: &[Range { base: Base::Reg("ecx"), offset: 0x18dc, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x18ec, size: 0x1 }, Range { base: Base::Reg("ecx"), offset: 0x18fc, size: 0x1 }], ..NONE },
        states: Count::Recorded(75),
    },
    Known {
        pattern: "^override menu_unit_items_resize \\| civ3_menu_unit_items_resize against ",
        reason: "an item's padding (0xb), which the original copies with the item's dword at 8 from the item it copies, and so from the blank items its constructor and main_screen_open_right_click_menu make on their stacks (0x004e8760, 0x004e8ac0) over bytes nothing set (dead-copies.toml's stores), and which nothing reads: the items' readers (menu_unit_item_construct, _assign, _before and _write_text, main_screen_open_right_click_menu) read 0 to 0xa only; the hand-written ones copy the item's fields: that byte of the list's items only",
        allow: Allow { ranges: &[Range { base: Base::Elements("ecx", 0xc), offset: 0xb, size: 0x1 }], ..NONE },
        states: Count::Recorded(113),
    },
    Known {
        pattern: "^override main_screen_open_right_click_menu \\| civ3_main_screen_open_right_click_menu against ",
        reason: "an item's padding (0xb), which the original copies with the item's dword at 8 from the item it copies, and so from the blank items its constructor and main_screen_open_right_click_menu make on their stacks (0x004e8760, 0x004e8ac0) over bytes nothing set (dead-copies.toml's stores), and which nothing reads: the items' readers (menu_unit_item_construct, _assign, _before and _write_text, main_screen_open_right_click_menu) read 0 to 0xa only; the hand-written ones copy the item's fields, through the list's resize (0x004ed3b0): that byte of menu_unit_items' items only",
        allow: Allow { ranges: &[Range { base: Base::Elements("menu_unit_items", 0xc), offset: 0xb, size: 0x1 }], ..NONE },
        states: Count::Recorded(1653),
    },
    Known {
        pattern: "^override serialize_game_data \\| civ3_serialize_game_data against ",
        reason: "the units a load makes: the unit's base constructor (unit_base_construct, 0x005b2850) copies a byte of its frame that nothing set into the escorters' vector's allocator (the unit's 0x21c), an empty class's byte that neither the game nor a save reads (the IDLS record is the vector's count and ids, and the value hash leaves the allocators out); the hand-written constructor writes 0 (dead-copies.toml): that byte of each unit only",
        allow: Allow { ranges: &[Range { base: Base::Vtable("unit_vtable"), offset: 0x21c, size: 0x1 }], ..NONE },
        states: Count::Unset { recorded: 566, why: "unit_base_construct copies an unset stack byte into the unread allocator at unit+0x21c; it can already equal the rewrite's zero, depending on prior frames" },
    },
    Known {
        pattern: "^function Civ3Conquests\\.exe:00642320 \\|",
        reason: "Cyrix CPU check: reads ZF after div, which is undefined; the lifter's result is the Intel one, which the function returns in eax and keeps in its frame (the flags word it pushes with pushfw, and its local at [ebp-4])",
        allow: Allow { regs: &["eax"], ranges: &[Range { base: Base::Reg("esp"), offset: -24588, size: 0x8 }], ..NONE },
        states: Count::Recorded(24),
    },
    Known {
        pattern: "^function jgl\\.dll:100593e1 \\|",
        reason: "CRT exp() entry in the unused exp dispatch table: fscale results beyond the double exponent range, and in range the double model's rounding of x * log2(e) before its split into an integer and a fraction, an error of about |x| ulps, which a result a double holds keeps under 768 (|x| < 745); and the low byte of the status word that fstsw stores at [ebp-0xa0], the sticky exception bits the model leaves clear: every reader in this code (0x100593f7 to 0x1005969d) takes the high byte at [ebp-0x9f]",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 0, mode: "ulps", ulps: 768 }], ranges: &[Range { base: Base::Reg("ebp"), offset: -0xa0, size: 0x1 }], ..NONE },
        states: Count::Recorded(15),
    },
    Known {
        pattern: "^function jgl\\.dll:10059810 \\|",
        reason: "CRT exp() core: fscale results beyond the double exponent range",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }], ..NONE },
        states: Count::Recorded(3),
    },
    Known {
        pattern: "^function jgl\\.dll:1005f230 \\|",
        reason: "MSVC's Pentium FDIV workaround (_adj_fdiv's divide), which the game never runs: its only way in, exp's divide (0x1005940f, through 0x1005fa21), takes it only where _adjust_fdiv (0x10070f54) is 1, which IsProcessorFeaturePresent(0) or the CRT's test divide (0x10051b30) makes only on a Pentium with the FDIV bug. The tester gives it two 80-bit operands from its random stack, which the double model cannot hold: unnormals, which the x87 rejects with its default NaN and the model reads as numbers, and exponents beyond the double range, which overflow or underflow; any value in ST(0)",
        allow: Allow { st: &[Tol { st: 0, mode: "any", ulps: 0 }], ..NONE },
        states: Count::Recorded(12),
    },
    Known {
        pattern: "^function jgl\\.dll:1005fa21 \\|",
        reason: "MSVC's Pentium FDIV workaround's entry that spills two x87 operands as 80-bit values and divides them (0x1005fa21, never run, as _adj_fdiv's divide): the divide runs with 64-bit precision control, which the double model rounds to 53 bits",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: Count::Recorded(0),
    },
    Known {
        pattern: "^function Civ3Conquests\\.exe:00652cc2 \\|",
        reason: "fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of eax: the CRT's raising of a floating-point exception does fstsw ax only to wait for it, reads nothing of it, and all five callers (0x00652830, 0x0065284a, 0x0065286c, 0x006529ff, 0x00652a16) overwrite eax before they read it (0x00652872, 0x00652a1f)",
        allow: Allow { reg_bits: &[("eax", 0x2FF)], ..NONE },
        states: Count::Recorded(7),
    },
    Known {
        pattern: "^function jgl\\.dll:10050b25 \\|",
        reason: "fnstsw ax exposes the sticky exception bits and C1, which the model does not keep, in al and bit 9 of eax: pow's test of an integer exponent gives its answer in cl and reads ah through sahf, which takes neither (C1 is no flag's); both callers (0x10050aa8, 0x10050b02) go on with cl, and eax is overwritten (0x10050aca, 0x10050b1b, 0x100598ff) or dies at pow's return, whose result is in ST(0) (0x100598ae)",
        allow: Allow { reg_bits: &[("eax", 0x2FF)], ..NONE },
        states: Count::Recorded(15),
    },
    Known {
        pattern: "^block .*\\bfld(pi|l2e|l2t|lg2|ln2)\\b",
        reason: "x87 constants have 64-bit precision on the x87, 53 bits in the double model (and results outside the double range)",
        allow: Allow { kinds: 0x20, st: &[Tol { st: 0, mode: "ulps", ulps: 1 }, Tol { st: 1, mode: "ulps", ulps: 1 }, Tol { st: 2, mode: "ulps", ulps: 1 }, Tol { st: 3, mode: "ulps", ulps: 1 }, Tol { st: 4, mode: "ulps", ulps: 1 }, Tol { st: 5, mode: "ulps", ulps: 1 }, Tol { st: 6, mode: "ulps", ulps: 1 }, Tol { st: 7, mode: "ulps", ulps: 1 }, Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 1, mode: "range", ulps: 0 }, Tol { st: 2, mode: "range", ulps: 0 }, Tol { st: 3, mode: "range", ulps: 0 }, Tol { st: 4, mode: "range", ulps: 0 }, Tol { st: 5, mode: "range", ulps: 0 }, Tol { st: 6, mode: "range", ulps: 0 }, Tol { st: 7, mode: "range", ulps: 0 }], ..NONE },
        states: Count::Recorded(0),
    },
    Known {
        pattern: "^block .*\\bf(i?(add|sub|subr|mul|div|divr)p?|scale)\\b",
        reason: "x87 registers have a 15-bit exponent: results outside the double range (from random memory operands, or fscale) overflow, underflow or lose subnormal bits in the double model",
        allow: Allow { kinds: 0x20, st: &[Tol { st: 0, mode: "range", ulps: 0 }, Tol { st: 1, mode: "range", ulps: 0 }, Tol { st: 2, mode: "range", ulps: 0 }, Tol { st: 3, mode: "range", ulps: 0 }, Tol { st: 4, mode: "range", ulps: 0 }, Tol { st: 5, mode: "range", ulps: 0 }, Tol { st: 6, mode: "range", ulps: 0 }, Tol { st: 7, mode: "range", ulps: 0 }], ..NONE },
        states: Count::Recorded(0),
    },
    Known {
        pattern: "^(x87 constants|fldpi|fldl2e|fldl2t|fldlg2|fldln2) \\|",
        reason: "x87 constants have 64-bit precision on the x87, 53 bits in the double model (equal once rounded to a double)",
        allow: Allow { st: &[Tol { st: 0, mode: "nearest", ulps: 0 }], ..NONE },
        states: Count::Recorded(336),
    },
    Known {
        pattern: "^fild m64 above 2\\^53 \\|",
        reason: "fild m64 of integers above 2^53: exact on the x87, rounded in the double model",
        allow: Allow { st: &[Tol { st: 0, mode: "nearest", ulps: 0 }], ..NONE },
        states: Count::Recorded(47),
    },
    Known {
        pattern: "^arithmetic under rounding mode [123] \\|",
        reason: "the double model rounds arithmetic results to nearest; the game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: Count::Recorded(334),
    },
    Known {
        pattern: "^fst m32 rounding mode [123] \\|",
        reason: "the double model rounds float stores to nearest; the game changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)",
        allow: Allow { mem: &[(0x21000200, 1)], ..NONE },
        states: Count::Recorded(46),
    },
    Known {
        pattern: "^arithmetic with precision control 64 \\|",
        reason: "64-bit precision control is not modelled (the runtime warns); the game sets it only inside floor()/ceil() around exact operations",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: Count::Recorded(202),
    },
    Known {
        pattern: "^(arithmetic beyond the double exponent range|fscale exponent range) \\|",
        reason: "x87 registers have a 15-bit exponent: results outside the double range overflow, underflow or lose subnormal bits in the double model",
        allow: Allow { st: &[Tol { st: 0, mode: "range", ulps: 0 }], ..NONE },
        states: Count::Recorded(32),
    },
    Known {
        pattern: "^CRT exp\\(\\) core on the host CPU \\|",
        reason: "f2xm1 is approximated with pow(2, x) - 1 in double precision; the x87 result differs in the last bit for about 0.5% of arguments",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: Count::Recorded(1),
    },
    Known {
        pattern: "^(fsin|fcos)( out of range)? \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }], ..NONE },
        states: Count::Recorded(162),
    },
    // What fnstsw and sahf leave of the same instructions: the reference is the hardware's
    // 64-bit result, the lifted code's libm's double.
    Known {
        pattern: "^(fxam ; )?(fsin|fcos) \\+ fnstsw ax ; sahf \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }], ..NONE },
        states: Count::Recorded(746),
    },
    Known {
        pattern: "^fptan \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 1, mode: "tan", ulps: 1 }], ..NONE },
        states: Count::Recorded(48),
    },
    Known {
        pattern: "^fsincos \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "trig", ulps: 1 }, Tol { st: 1, mode: "trig", ulps: 1 }], ..NONE },
        states: Count::Recorded(48),
    },
    Known {
        pattern: "^(fpatan|fyl2x) \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 1 }], ..NONE },
        states: Count::Recorded(139),
    },
    Known {
        pattern: "^fyl2xp1 \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi",
        allow: Allow { st: &[Tol { st: 0, mode: "ulps", ulps: 2 }], ..NONE },
        states: Count::Recorded(47),
    },
    Known {
        pattern: "^f2xm1 \\|",
        reason: "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results and reduces large arguments with its own approximation of pi; f2xm1 is pow(2, x) - 1, which loses the low bits of small results",
        allow: Allow { st: &[Tol { st: 0, mode: "unit", ulps: 1 }], ..NONE },
        states: Count::Recorded(96),
    },
    Known {
        pattern: "^fprem1? large quotients \\|",
        reason: "fprem/fprem1 quotient bits (C0, C3, C1) are exact only while the quotient is below 2^52; nothing in the game reads them",
        allow: Allow { fsw: 0x4300, ..NONE },
        states: Count::Recorded(33),
    },
    Known {
        pattern: "^fprem1? partial remainders \\|",
        reason: "fprem/fprem1 always compute the complete remainder; the x87 stops after 63 bits of exponent with C2=1, and the CRT loops until C2 clears (see the loop tests)",
        allow: Allow { fsw: 0x4700, st: &[Tol { st: 0, mode: "any", ulps: 0 }], ..NONE },
        states: Count::Recorded(96),
    },
    Known {
        pattern: "^override jgl_surface_fill \\| jgl_jgl_surface_fill against ",
        reason: "slot 0x44's fill (0x10002270), which the surface's bits give the 16-bit or the 8-bit fill: the row skip of jgl's 16-bit fill of a rectangle (0x10003f70, at 0x21a70d5c in the tests), which it writes once (0x10004079) and nothing in jgl.dll reads, and no instruction or data of jgl.dll holds its address (`recomp scratch game_gog/Conquests/jgl.dll 10070d5c 10070d60`); the hand-written fill keeps it as a C++ local (jgl/surface_draw.cpp, civ3/state/shadow_known.cpp's entry): that static only; and the row skip of jgl's 8-bit fill of a rectangle (0x10006510, at 0x21a70d64 in the tests), which only its own rows' loop reads (0x100065dd), after its write (0x100065a9) with no call between; no other function of jgl.dll writes or reads it, and no instruction or data of jgl.dll holds its address (`recomp scratch game_gog/Conquests/jgl.dll 10070d64 10070d68`); the hand-written fill keeps it as a C++ local (jgl/surface_draw.cpp, civ3/state/shadow_known.cpp's entry): that static only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d5c, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70d64, size: 0x4 }], ..NONE },
        states: Count::Recorded(69),
    },
    Known {
        pattern: "^override jgl_surface_fill_16 \\| jgl_jgl_surface_fill_16 against ",
        reason: "the row skip of jgl's 16-bit fill of a rectangle (0x10003f70, at 0x21a70d5c in the tests), which it writes once (0x10004079) and nothing in jgl.dll reads, and no instruction or data of jgl.dll holds its address (`recomp scratch game_gog/Conquests/jgl.dll 10070d5c 10070d60`); the hand-written fill keeps it as a C++ local (jgl/surface_draw.cpp, civ3/state/shadow_known.cpp's entry): that static only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d5c, size: 0x4 }], ..NONE },
        states: Count::Recorded(48),
    },
    Known {
        pattern: "^override jgl_surface_fill_8 \\| jgl_jgl_surface_fill_8 against ",
        reason: "the row skip of jgl's 8-bit fill of a rectangle (0x10006510, at 0x21a70d64 in the tests), which only its own rows' loop reads (0x100065dd), after its write (0x100065a9) with no call between; no other function of jgl.dll writes or reads it, and no instruction or data of jgl.dll holds its address (`recomp scratch game_gog/Conquests/jgl.dll 10070d64 10070d68`); the hand-written fill keeps it as a C++ local (jgl/surface_draw.cpp, civ3/state/shadow_known.cpp's entry): that static only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d64, size: 0x4 }], ..NONE },
        states: Count::Recorded(55),
    },
    Known {
        pattern: "^override jgl_surface_draw_behind \\| jgl_jgl_surface_draw_behind against ",
        reason: "slot 0x38's draw behind (0x10001e20), which the surfaces' bits give the draw behind a 16-bit or an 8-bit one: the statics of jgl's draw of an 8-bit surface behind a 16-bit one (0x10006a90: a row's width and a quarter of it, the rows, the rows' steps and the palette's table at 0x10070d68, 0x10070d6c, 0x10070d70 and 0x10070d78 to 0x10070d80, at 0x21a70d68 to 0x21a70d84 in the tests). Each read of them in jgl.dll is in 0x10006a90, 0x10007340 or surface slot 0x3c's draw 0x10006d20, after a write of it by the same function on every path, and no direct call between them reaches a function that writes them; the indirect calls between them are the surfaces' and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070d54 10070da0`); the hand-written draw keeps them as C++ locals (jgl/surface.cpp, civ3/state/shadow_known.cpp's entries): those statics only; and the statics of jgl's draw of an 8-bit surface behind an 8-bit one (0x10007340: the rows' steps and the count of 4-pixel groups at 0x10070d84, 0x10070d8c and 0x10070d90, at 0x21a70d84 to 0x21a70d94 in the tests). Each read of them in jgl.dll is in 0x10006a90, 0x10007340 or surface slot 0x3c's draw 0x10006d20, after a write of it by the same function on every path, and no direct call between them reaches a function that writes them; the indirect calls between them are the surfaces' accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070d54 10070da0`); the hand-written draw keeps them as C++ locals (jgl/surface.cpp, civ3/state/shadow_known.cpp's entries): those statics only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d68, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70d78, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70d84, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70d8c, size: 0x8 }], ..NONE },
        states: Count::Recorded(372),
    },
    Known {
        pattern: "^override jgl_surface_draw_behind_8_to_16 \\| jgl_jgl_surface_draw_behind_8_to_16 against ",
        reason: "the statics of jgl's draw of an 8-bit surface behind a 16-bit one (0x10006a90: a row's width and a quarter of it, the rows, the rows' steps and the palette's table at 0x10070d68, 0x10070d6c, 0x10070d70 and 0x10070d78 to 0x10070d80, at 0x21a70d68 to 0x21a70d84 in the tests). Each read of them in jgl.dll is in 0x10006a90, 0x10007340 or surface slot 0x3c's draw 0x10006d20, after a write of it by the same function on every path, and no direct call between them reaches a function that writes them; the indirect calls between them are the surfaces' and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070d54 10070da0`); the hand-written draw keeps them as C++ locals (jgl/surface.cpp, civ3/state/shadow_known.cpp's entries): those statics only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d68, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70d78, size: 0xc }], ..NONE },
        states: Count::Recorded(1315),
    },
    Known {
        pattern: "^override jgl_surface_draw_behind_8_to_8 \\| jgl_jgl_surface_draw_behind_8_to_8 against ",
        reason: "the statics of jgl's draw of an 8-bit surface behind an 8-bit one (0x10007340: the rows' steps and the count of 4-pixel groups at 0x10070d84, 0x10070d8c and 0x10070d90, at 0x21a70d84 to 0x21a70d94 in the tests). Each read of them in jgl.dll is in 0x10006a90, 0x10007340 or surface slot 0x3c's draw 0x10006d20, after a write of it by the same function on every path, and no direct call between them reaches a function that writes them; the indirect calls between them are the surfaces' accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070d54 10070da0`); the hand-written draw keeps them as C++ locals (jgl/surface.cpp, civ3/state/shadow_known.cpp's entries): those statics only",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70d84, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70d8c, size: 0x8 }], ..NONE },
        states: Count::Recorded(6),
    },
    Known {
        pattern: "^override (sprite_blit_16|sprite_blit_shaded_16) \\| jgl_(sprite_blit_16|sprite_blit_shaded_16) against ",
        reason: "the statics of jgl's 16-bit sprite blit (0x1000a1d0) and of its object's two other blits (0x1000a440, 0x1000a740): their loops' counts, row skips and pitches, the key, the table and the scale's ratios (0x10070da0 to 0x10070dd0, at 0x21a70da0 in the tests). On every path of jgl.dll to each read of one of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070da0 10070dd0`); the hand-written blits keep them as C++ locals (jgl/sprite_draw.cpp, civ3/state/shadow_known.cpp's entries)",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70da0, size: 0x30 }], ..NONE },
        states: Count::Recorded(1408),
    },
    Known {
        pattern: "^override (sprite_blit_8_to_16|sprite_blit_direct_8_to_16|sprite_blit_keyed_8_to_16|sprite_blit_shaded_8_to_16|sprite_blit_filtered_8_to_16|sprite_blit_translucent_555_1|sprite_blit_translucent_555_2|sprite_blit_translucent_555_3|sprite_blit_translucent_555_4|sprite_blit_translucent_555_5|sprite_blit_translucent_555_6|sprite_blit_translucent_555_7|sprite_blit_translucent_555_8|sprite_blit_translucent_555_9|sprite_blit_translucent_555_10|sprite_blit_translucent_555_11|sprite_blit_translucent_555_12|sprite_blit_translucent_555_13|sprite_blit_translucent_555_14|sprite_blit_translucent_555_15|sprite_blit_translucent|sprite_blit_filtered) \\| jgl_(sprite_blit_8_to_16|sprite_blit_direct_8_to_16|sprite_blit_keyed_8_to_16|sprite_blit_shaded_8_to_16|sprite_blit_filtered_8_to_16|sprite_blit_translucent_555_1|sprite_blit_translucent_555_2|sprite_blit_translucent_555_3|sprite_blit_translucent_555_4|sprite_blit_translucent_555_5|sprite_blit_translucent_555_6|sprite_blit_translucent_555_7|sprite_blit_translucent_555_8|sprite_blit_translucent_555_9|sprite_blit_translucent_555_10|sprite_blit_translucent_555_11|sprite_blit_translucent_555_12|sprite_blit_translucent_555_13|sprite_blit_translucent_555_14|sprite_blit_translucent_555_15|sprite_blit_translucent|sprite_blit_filtered) against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70dd0, size: 0x64 }], ..NONE },
        states: Count::Recorded(15830),
    },
    Known {
        pattern: "^override (sprite_blit_alpha|sprite_blit_alpha_8_to_16) \\| jgl_(sprite_blit_alpha|sprite_blit_alpha_8_to_16) against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70ddc, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70dfc, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e0c, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70e18, size: 0x8 }], ..NONE },
        states: Count::Recorded(2653),
    },
    Known {
        pattern: "^override (sprite_blit_blended|sprite_blit_blended_8_to_16) \\| jgl_(sprite_blit_blended|sprite_blit_blended_8_to_16) against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70ddc, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70de8, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70dfc, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e0c, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70e18, size: 0x8 }], ..NONE },
        states: Count::Recorded(4224),
    },
    Known {
        pattern: "^override (sprite_blit_blended_scaled|sprite_blit_blended_scaled_8_to_16) \\| jgl_(sprite_blit_blended_scaled|sprite_blit_blended_scaled_8_to_16) against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70ddc, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70de8, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70df0, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70dfc, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e0c, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70e18, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70e24, size: 0x10 }], ..NONE },
        states: Count::Recorded(4224),
    },
    Known {
        pattern: "^override (sprite_blit_8_to_8|sprite_blit_direct_8_to_8) \\| jgl_(sprite_blit_8_to_8|sprite_blit_direct_8_to_8) against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10070e84 to 0x10070edc, at 0x21a70e84 in the tests): their loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's colour, and the two row steps (0x10070e94, 0x10070e98) that each walk writes through the pointers at 0x1006c118 and 0x1006c11c. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 10070edc`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70e84, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e94, size: 0x1c }, Range { base: Base::Zero, offset: 0x21a70eb4, size: 0x4 }, Range { base: Base::Zero, offset: 0x21a70ec0, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ecc, size: 0x10 }], ..NONE },
        states: Count::Recorded(808),
    },
    Known {
        pattern: "^override sprite_blit_keyed_8_to_8 \\| jgl_sprite_blit_keyed_8_to_8 against ",
        reason: "the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10070e84 to 0x10070edc, at 0x21a70e84 in the tests): their loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's colour, and the two row steps (0x10070e94, 0x10070e98) that each walk writes through the pointers at 0x1006c118 and 0x1006c11c. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 10070edc`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70e84, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e94, size: 0x1c }, Range { base: Base::Zero, offset: 0x21a70eb4, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ec0, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ecc, size: 0x10 }], ..NONE },
        states: Count::Recorded(2112),
    },
    Known {
        pattern: "^override (sprite_blit_keyed|sprite_blit_direct) \\| jgl_(sprite_blit_keyed|sprite_blit_direct) against ",
        reason: "slots 0x74 and 0x5c, which the surface's bits give the draw onto 16 bits or onto 8: the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes; and the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10070e84 to 0x10070edc, at 0x21a70e84 in the tests): their loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's colour, and the two row steps (0x10070e94, 0x10070e98) that each walk writes through the pointers at 0x1006c118 and 0x1006c11c. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 10070edc`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70dd0, size: 0x64 }, Range { base: Base::Zero, offset: 0x21a70e84, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e94, size: 0x1c }, Range { base: Base::Zero, offset: 0x21a70eb4, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ec0, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ecc, size: 0x10 }], ..NONE },
        states: Count::Recorded(726),
    },
    Known {
        pattern: "^override sprite_blit_shaded \\| jgl_sprite_blit_shaded against ",
        reason: "slot 0x7c, which the sprite's bits give the draw of an 8-bit sprite or of a 16-bit one: the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes; and the statics of jgl's 16-bit sprite blit (0x1000a1d0) and of its object's two other blits (0x1000a440, 0x1000a740): their loops' counts, row skips and pitches, the key, the table and the scale's ratios (0x10070da0 to 0x10070dd0, at 0x21a70da0 in the tests). On every path of jgl.dll to each read of one of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070da0 10070dd0`); the hand-written blits keep them as C++ locals (jgl/sprite_draw.cpp, civ3/state/shadow_known.cpp's entries)",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70da0, size: 0x30 }, Range { base: Base::Zero, offset: 0x21a70dd0, size: 0x64 }], ..NONE },
        states: Count::Recorded(250),
    },
    Known {
        pattern: "^override sprite_blit \\| jgl_sprite_blit against ",
        reason: "slot 0x44, which the sprite's and the surface's bits give the draw of a 16-bit sprite, or of an 8-bit one onto 16 bits or onto 8: the statics of jgl's 16-bit sprite blit (0x1000a1d0) and of its object's two other blits (0x1000a440, 0x1000a740): their loops' counts, row skips and pitches, the key, the table and the scale's ratios (0x10070da0 to 0x10070dd0, at 0x21a70da0 in the tests). On every path of jgl.dll to each read of one of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070da0 10070dd0`); the hand-written blits keep them as C++ locals (jgl/sprite_draw.cpp, civ3/state/shadow_known.cpp's entries); the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes; and the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10070e84 to 0x10070edc, at 0x21a70e84 in the tests): their loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's colour, and the two row steps (0x10070e94, 0x10070e98) that each walk writes through the pointers at 0x1006c118 and 0x1006c11c. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 10070edc`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70da0, size: 0x94 }, Range { base: Base::Zero, offset: 0x21a70e84, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e94, size: 0x1c }, Range { base: Base::Zero, offset: 0x21a70eb4, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ec0, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ecc, size: 0x10 }], ..NONE },
        states: Count::Recorded(693),
    },
    Known {
        pattern: "^override jgl_surface_draw \\| jgl_jgl_surface_draw against ",
        reason: "surface slot 0x84, which draws through sprite slot 0x44 (0x10008180): the statics of jgl's 16-bit sprite blit (0x1000a1d0) and of its object's two other blits (0x1000a440, 0x1000a740): their loops' counts, row skips and pitches, the key, the table and the scale's ratios (0x10070da0 to 0x10070dd0, at 0x21a70da0 in the tests). On every path of jgl.dll to each read of one of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and no instruction or data of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070da0 10070dd0`); the hand-written blits keep them as C++ locals (jgl/sprite_draw.cpp, civ3/state/shadow_known.cpp's entries); the statics of jgl's blits of 8-bit sprites onto 16-bit surfaces (0x10070dd0 to 0x10070e34, at 0x21a70dd0 in the tests): their loops' counts, row skips, pitches, tables, colour, fixed-point steps and fractions, the scale's ratios, and the two row steps (0x10070dec, 0x10070df0) that each walk writes through the pointers at 0x1006c108 and 0x1006c10c before its rows' loop and reads only in it. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's and the palette's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070dd0 10070e34`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes; and the statics of jgl's blits of 8-bit sprites onto 8-bit surfaces (0x10070e84 to 0x10070edc, at 0x21a70e84 in the tests): their loops' counts, row skips, pitches, fixed-point steps and fractions, the scale's ratios, the keyed blit's colour, and the two row steps (0x10070e94, 0x10070e98) that each walk writes through the pointers at 0x1006c118 and 0x1006c11c. On every path of jgl.dll to each other read of them a write of it by the same function comes first, and no direct call between them reaches a function that writes them; the indirect calls between them are the surface's accessors, which write none of them; and nothing else of jgl.dll holds their addresses (`recomp scratch game_gog/Conquests/jgl.dll 10070e84 10070edc`); the hand-written blits keep them as C++ locals (civ3/state/shadow_known.cpp's entries): of those, the bytes each writes",
        allow: Allow { ranges: &[Range { base: Base::Zero, offset: 0x21a70da0, size: 0x94 }, Range { base: Base::Zero, offset: 0x21a70e84, size: 0xc }, Range { base: Base::Zero, offset: 0x21a70e94, size: 0x1c }, Range { base: Base::Zero, offset: 0x21a70eb4, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ec0, size: 0x8 }, Range { base: Base::Zero, offset: 0x21a70ecc, size: 0x10 }], ..NONE },
        states: Count::Recorded(2112),
    },
    Known {
        pattern: "^override game_start_players \\| civ3_game_start_players against ",
        reason: "a random rival's civilization with culturally linked start locations: the players' start (0x005a01bd's reset of every player with -1) leaves each placed player's race -1 until the starts after every choice, and the original compares the culture group of RACE[-1], the heap's bytes before the array (0x005a085b, a hotseat game's AIs; 0x005a0b87, the others'), where the rewrite finds no group (docs/re/departures.md, \"The culture of a player not started\"); where they match and the start locations share a landmass, the original takes the candidate (its blocks after a match, 0x005a086f and 0x005a0b9b, reached only so) and skips the plain choice's draw of rand: the rivals' civilizations and all that their starts and rand's draws decide",
        allow: Allow { kinds: 0x3, when: &[Ran { all: &[0x5a086f], none: &[], starts: &[] }, Ran { all: &[0x5a0b9b], none: &[], starts: &[] }], ..NONE },
        states: Count::Recorded(18),
    },
    Known {
        pattern: "^override mp_session_draw(_settings)? \\| civ3_mp_session_draw(_settings)? against ",
        reason: "the settings drawn as texts (mp_session_draw_settings, which the setup screen's draw calls) of a new network game's row of a host not this machine's own and not ready (0x00489a97) or of the AI (0x00489e0a), without a scenario's human leaders (0x00489aad and 0x00489ab6, 0x00489e11 and 0x00489e1a; a game-wide test, so no row of the call takes the leaders' branch): the original compares its local at esp+0x18 with -1 (0x00489b18, 0x00489e78) to draw the \"none\" label, and only the leaders' branch sets it (0x00489ac1, 0x00489c1a, 0x00489e25), so it is what the stack held; the rewrite takes the record's civilization (docs/re/departures.md, \"The setup screen's civilization without leaders\"); only the row's text in the call log and the screen's text (0x72f30) can change",
        allow: Allow {
            ranges: &[Range { base: Base::Reg("ecx"), offset: 0x72f30, size: 0x104 }],
            stub_traces: true,
            when: &[
                Ran { all: &[0x489b18], none: &[0x489ac1, 0x489c1a, 0x489e25], starts: &[] },
                Ran { all: &[0x489e78], none: &[0x489ac1, 0x489c1a, 0x489e25], starts: &[] },
            ],
            known_fill: true,
            ..NONE
        },
        states: Count::Unset { recorded: 9, why: "0x00489b18 and 0x00489e78 compare a local nothing set, whose leftover can equal -1 where the record's civilization is -1, or differ from it where it is not" },
    },
];

/// The known differences that hold besides a test's own entry, each where its conditions hold: the bytes of an object
/// that the functions of many tests make, whichever entry each test has (known.rs, also).
pub static ALSO: &[Known] = &[
    Known {
        pattern: "^override replay_screen_(left_up|tick) \\| civ3_replay_screen_(left_up|tick) against ",
        reason: "the replay screen's forward button and its play (0x0058d496, 0x0058dcfc), which draw the turn shown (replay_draw_turn, 0x0058b900): where a city founded finds the city tiles' slots full, the draw grows them by ten (lava_resize at 0x0058b9cf and 0x0058ba89) with the pair at its esp+0x14 or esp+0x1c (0x0058b9b7, 0x0058ba71), which nothing sets and here hold what the screen's earlier calls left below its frame; the rewrite takes them free, (-1, -1) (docs/re/departures.md, \"The replay's new slots for founded cities\"): the city tiles' slots (replay_city_tiles' elements), in the states whose draw grew them only",
        allow: Allow {
            ranges: &[Range { base: Base::Elements("replay_city_tiles", 0x8), offset: 0x0, size: 0x8 }],
            when: &[Ran { all: &[0x58b9cf], none: &[], starts: &[] }, Ran { all: &[0x58ba89], none: &[], starts: &[] }],
            ..NONE
        },
        states: Count::Unset { recorded: 0, why: "the original's pair is what the screen's earlier calls left below its frame, which can already be free" },
    },
    Known {
        pattern: "^override [a-z0-9_]+ \\| civ3_[a-z0-9_]+ against ",
        reason: "a city that the test's functions make (city_construct, player_create_city: the base constructor's store at 0x004ac748 run), of the game's city vtable (city_vtable, 0x0066dc78), listed still or gone again: its order id (0x4c), which the rewrite's set-up sets to -2 (docs/re/departures.md, \"A new city's order\"), its teleports this turn (0x36c), which neither the original's constructors nor its set-up set and the rewrite's set-up sets to 0 (docs/re/departures.md, \"A new city's teleports\"), and its timers' vector's allocator (0x378), an empty class's byte that nothing reads, which the original copies from a byte of its frame that nothing set and the rewrite writes 0 (dead-copies.toml, 0x004ac748): those nine bytes of those cities only",
        allow: Allow {
            ranges: &[Range { base: Base::Vtable("city_vtable"), offset: 0x4c, size: 0x4 }, Range { base: Base::Vtable("city_vtable"), offset: 0x36c, size: 0x4 }, Range { base: Base::Vtable("city_vtable"), offset: 0x378, size: 0x1 }],
            when: &[Ran { all: &[0x4ac748], none: &[], starts: &[] }],
            ..NONE
        },
        states: Count::Unset { recorded: 0, why: "the original's bytes are what the heap and its frame held, which can already equal the rewrite's values" },
    },
    Known {
        pattern: "^override [a-z0-9_]+ \\| civ3_[a-z0-9_]+ against Civ3Conquests\\.exe:",
        reason: "a wide character from 0x100 up that the C runtime's formatting writes (_output's %C and %S, 0x0064f8f6) through wctomb, whose C locale's path stores EILSEQ in errno (0x00654800, through _errno at 0x00651db0), which nothing reads: every use of _errno's pointer in the exe is a store (civ3/crt/fileops.cpp); the rewrite stores none and writes no data block (civ3/crt/output.cpp): the thread's data block, which the original writes only there, at its errno (8), or, where the thread has none, makes (_getptd, 0x0064dc93), with its TLS slot and the heap's next free byte, the allocations left and the last block of the tester's heap, the block's 0x74 bytes rounded to the heap's 8, and the calls _getptd makes (TlsGetValue, the block's allocation, TlsSetValue, GetCurrentThreadId, SetLastError) in the call log only",
        allow: Allow {
            ranges: &[
                Range { base: Base::At(DATA + 0x10), offset: 0x0, size: 0x78 },
                Range { base: Base::Zero, offset: DATA + 0x10, size: 0x4 },
                Range { base: Base::Zero, offset: DATA + 0x1c, size: 0x4 },
                Range { base: Base::Zero, offset: DATA + 0x40, size: 0x4 },
                Range { base: Base::Zero, offset: DATA + 0xe4, size: 0x4 },
                Range { base: Base::Zero, offset: LOG_COUNT, size: 0xc },
                Range { base: Base::At(LOG_END), offset: -LOG_SIZE, size: LOG_SIZE },
            ],
            when: &[Ran { all: &[0x654800], none: &[], starts: &[] }],
            ..NONE
        },
        states: Count::Recorded(0),
    },
];

/// aerial_view_load_cultures's: the walls' pieces 5 to 13 (the view's 0x1824 to 0x1844, a sprite each), the
/// claims (art_taken at 0xf60, art_of at 0x1000) and each building's sprite and shadow (0x1278 and 0x14f0, 0x9e
/// each, a sprite each).
static AERIAL_CULTURE_RANGES: [Range; 9 + 2 + 2 * 0x9e] = aerial_culture_ranges();

const fn aerial_culture_ranges() -> [Range; 9 + 2 + 2 * 0x9e] {
    const SPRITE: i64 = 0x2c;
    const NO_RANGE: Range = Range { base: Base::Zero, offset: 0, size: 0 };
    let mut out = [NO_RANGE; 9 + 2 + 2 * 0x9e];
    let mut k = 0;
    while k < 9 {
        out[k] = Range { base: Base::Field("ecx", 0x1824 + 4 * k as i64), offset: 0, size: SPRITE };
        k += 1;
    }
    out[9] = Range { base: Base::Reg("ecx"), offset: 0xf60, size: 0x9e };
    out[10] = Range { base: Base::Reg("ecx"), offset: 0x1000, size: 4 * 0x9e };
    let mut b = 0;
    while b < 0x9e {
        out[11 + 2 * b] = Range { base: Base::Field("ecx", 0x1278 + 4 * b as i64), offset: 0, size: SPRITE };
        out[12 + 2 * b] = Range { base: Base::Field("ecx", 0x14f0 + 4 * b as i64), offset: 0, size: SPRITE };
        b += 1;
    }
    out
}
