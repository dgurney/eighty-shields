//! The places of the stubs' process state, in the tester's slots.

use civ3_gen::harness::{DATA, M32, OUT};

// The stubs' thread, in the first bytes of the data region, below every
// placement (Layout): its one TLS slot (whatever the index), last error and id,
// and the heap the stub calloc and malloc allocate from (the next free byte and
// the end), with the number of allocations left before one fails and whether
// TlsSetValue fails.
pub const TLS: i64 = DATA + 0x10;
pub const LAST_ERROR: i64 = DATA + 0x14;
pub const THREAD_ID: i64 = DATA + 0x18;
pub const HEAP: i64 = DATA + 0x1C;
pub const HEAP_END: i64 = DATA + 0x3C;
pub const ALLOC_LEFT: i64 = DATA + 0x40;
pub const TLS_FAILS: i64 = DATA + 0x44;
pub const HEAP_SIZE: i64 = 0x2000;
// The start of the heap (alloc()).
pub const HEAP_START: i64 = DATA + 0x5C;
// The address of the last block handed out by alloc(), or 0 before the first allocation:
// realloc reuses it when called on the top block.
pub const LAST_BLOCK: i64 = DATA + 0xE4;
// The lead-byte ranges GetCPInfo gives a double-byte code page, as Windows does,
// and those of the code pages it gives no lead bytes.
pub const LEAD_BYTES: [(i64, &[u8]); 7] = [
    (932, b"\x81\x9f\xe0\xfc"), (20932, b"\x8e\x8e\xa1\xfe"), (936, b"\x81\xfe"), (949, b"\x81\xfe"),
    (950, b"\x81\xfe"), (54936, b"\x81\xfe"), (1361, b"\x84\xd3\xd8\xde\xe0\xf9"),
];
pub const INT32_EDGES: [i64; 5] = [0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF];

// Where the stubs of functions that end the process (exit) read, unmapped on both
// sides: the driver compares the states of a run that faults there as those of
// one that returned (crates/engine/src/driver.rs, `EXIT`).
pub const EXIT: i64 = 0x0E0E0000;
// Where alloc() reads when a state runs out of the tester's heap, unmapped on both
// sides: the driver fails the state as out of heap instead of wrapping and reusing
// live memory (crates/engine/src/driver.rs, `HEAP_OVERFLOW`).
pub const HEAP_OVERFLOW: i64 = 0x0E0F0000;
// The call log of the Guest functions (record()), next to it: the number of
// calls, an FNV-1a hash of every dword recorded, and the next free dword and the
// end of the log, which keeps the first LOG_SIZE bytes; then where the next result
// in the queue of results is, and the queue's start and end, where it wraps around.
pub const LOG_COUNT: i64 = DATA + 0x20;
pub const LOG_HASH: i64 = DATA + 0x24;
pub const LOG_PTR: i64 = DATA + 0x28;
pub const LOG_END: i64 = DATA + 0x2C;
pub const RESULTS: i64 = DATA + 0x30;
pub const RESULTS_START: i64 = DATA + 0x34;
pub const RESULTS_END: i64 = DATA + 0x38;
pub const LOG_SIZE: i64 = 0x400;
pub const RESULTS_SIZE: i64 = 0x100;
// The game popup on a stack that popup_construct's stub was given last, or 0: a
// stub's argument that points into it while its frame lives is logged by its
// offset in it plus POPUP_ARGUMENT (popup_anchored()), which the depths of the
// calls that lead to the stub leave alone, rather than as marks::heap::STACK_ARGUMENT, so
// that a pointer to the wrong member of a popup on the stack fails. The stubs of
// its destructor's last steps drop it. Each side keeps its own popup's address,
// which memory does not compare.
pub const POPUP_ANCHOR: i64 = DATA + 0x98;
// The list that the choices of SLOT_POPUP_CHOICES were added to, which popup_show's
// stub gives them for only where it is the shown popup's (its member at
// POPUP_CHOICES_AT): a choice added to the wrong member is none of the popup's.
// Each side keeps its own list's address, which memory does not compare.
pub const POPUP_CHOICES_LIST: i64 = DATA + 0xA0;
pub const POPUP_CHOICES_AT: i64 = 0x1468;
pub const POPUP_SPAN: i64 = 0x26C0;
pub const POPUP_ARGUMENT: i64 = 0x57AD0000;
// A table of the functions whose game entries the code under test passes for
// others to call (an array's constructor and destructor): (game entry, its copy)
// pairs and a zero, or 0 for none. The array iterators' stubs call the copies.
pub const POINTED_TABLE: i64 = DATA + 0x74;
// The objects that the stubs of a player's new unit and of the game's popup give,
// of a city's world (city_turn.rs).
pub const SPAWNED_UNIT: i64 = crate::marks::city_turn::SPAWNED_UNIT;
pub const POPUP_FORM: i64 = crate::marks::city_turn::POPUP_FORM;
pub const NEAREST_CITY: i64 = crate::marks::city_turn::NEAREST_CITY;
pub const NO_OCCUPIERS: i64 = crate::marks::city_turn::NO_OCCUPIERS;
// The last count of count_units_at's stub, which occupier_at's keeps to (0 in
// every state at its start).
pub const UNITS_COUNTED: i64 = DATA + 0x130;
pub const SPY_CITIES: i64 = crate::marks::city_turn::SPY_CITIES;
pub const FNV_BASIS: i64 = 0x811C9DC5;
pub const FNV_PRIME: i64 = 0x01000193;
// Results that the queue starts with in the first states, in turn.
pub const RESULT_EDGES: [i64; 6] = [0, 1, 10, 0xFFFF, M32, 0x80000000];
// Where font_get's and font_table_get's stubs keep the font they give (0x24 bytes,
// its jgl font itself), which city_form_building_icon's stub gives as a sprite too,
// its size at +0x18 (pedia_records.rs): in room of OUT that no slot has, after
// ANIMATION_INFO's, not among the data region's fixed slots, each a dword, which
// it ran over.
pub const FONT: i64 = OUT + 0xFC0;
// The line that popup_show's stub leaves in the game's field of entered text (entered_text), as a
// popup's edit field does while the person types, where a state's world gives one (net.rs's chat
// world, whose function clears the field before it shows its popup): the line's place, then the
// field's, which the stub copies the line into up to its NUL once and then forgets; none (0) in the
// others' states. In room of OUT that no slot has, between ANIMATION_INFO's 0x220 bytes and FONT.
pub const POPUP_ENTERED: i64 = OUT + 0xFA0;
// The room that unit_id_list_append's stub appends its nodes in, where a state's world gives it
// (net.rs's screen world, whose function rebuilds the main screen's list of selectable units and
// walks it, mp_unit_wait): the next node's place, the room's end and the nodes' vtable, the
// append then doing as the list's (0x0047a780: a node of 0x10 bytes, its vtable, the id and no
// next, linked after the last, the count one more, which it returns); none (0) in the others'
// states, whose stub appends nothing. In room of OUT after POPUP_ENTERED's.
pub const APPEND_ROOM: i64 = OUT + 0xFA8;
// Whether main_screen_select_unit's stub selects its unit, where a state's world asks (net.rs's
// screen world, whose function reads the selected unit back, mp_unit_wait): non-zero to set the
// screen's selected unit (main_screen.h's current_unit, 0x4d74) to the unit given, the part of the
// selection that its callers read (civ3/ui/main_screen.cpp's main_screen_select_unit); 0 in the
// others' states, whose stub selects nothing. In room of OUT after APPEND_ROOM's.
pub const SELECT_SETS: i64 = OUT + 0xFB4;
// The hash of the texts of the context menu's items that its stubs add, which
// memory compares.
pub const MENU_TEXT_HASH: i64 = DATA + 0xE8;
// The table of the return addresses of the indirect calls in an overrides test's
// copies whose callers read the result (answer_sites_table), and its mark: a
// generic callback (one without a declared answer) called from one of them
// faults (generic_check), as its result is the queue's.
pub const ANSWER_SITES: i64 = DATA + 0x118;
pub const ANSWER_SITES_MARK: i64 = DATA + 0x11C;
pub const ANSWER_SITES_MAGIC: i64 = 0x534E4141;
// Where a generic callback reached from such a call reads, unmapped (the overrides
// tests have no demand pages): ANSWER_FAULT plus the call's return address's offset
// in the code, which the report gives as the game address of the call
// (crates/tester/src/report.rs, `answer_sites`).
pub const ANSWER_FAULT: i64 = 0x0E100000;
// The citizen that the stub of a city's list's add gives (citizen_list_add), whose
// init runs (civ3/game/city_tiles.cpp): its 0x14c bytes in room of OUT that no slot
// has, past the thread's block at FS_BASE, of which the game reads fs:0 alone.
pub const CITIZEN: i64 = OUT + 0xC00;
// The art's info that the stub of a tile effect's load gives its animation
// (effect_animation_load), which only the stub of its frame count is given: room
// for its 0x220 bytes (unit_art_load_animation's operator_new, 0x0040638e) after
// CITIZEN's.
pub const ANIMATION_INFO: i64 = OUT + 0xD80;
// The pixels that the stub of a jgl surface's LockBits gives (surface_lock_bits).
pub const SURFACE_BITS: i64 = OUT + 0x7C0;
// The lines of a script's section that the global text reader's stub reads
// (text_read_line's), where a state has one (diplomacy_screen.rs's): the next of
// them (NUL-terminated, one after another), how many are left and the reader's
// line, which each read copies the next into, as the game's reader reads it into
// the buffer that prefs_value points to. With no lines (none, 0) the stub gives the
// queue's result.
// The byte that pump_frame's stub clears, where a state has one (Ctx::pump_clears): a map message's
// waiting byte, which its first second's timer callback (0x004ee500) clears in the game as the pump's
// message loop runs it.
pub const PUMP_CLEARS: i64 = DATA + 0xCC;
// The tile main_screen_tile_from_point's stub writes where its out pointers say, where a state has one
// (Ctx::point_tile): x in the low half and y in the high, 0 for none, which leaves them as they are.
pub const POINT_TILE: i64 = DATA + 0xC4;
pub const TEXT_LINES: i64 = DATA + 0xF0;
pub const TEXT_LEFT: i64 = DATA + 0xF4;
pub const TEXT_LINE_AT: i64 = DATA + 0xF8;
// Where a state's world has the game's pictures as its files give them (ctx
// "pcx-reads-hold": the map renderer's art, whose original writes into the picture
// it read unchecked), pcx_read's stub reads them: this slot holds PCX_HOLD_MAGIC,
// which the data region's fill never has.
pub const PCX_HOLD: i64 = DATA + 0xFC;
pub const PCX_HOLD_MAGIC: i64 = 0x444C4F48;
// The map's art's picture (map_view.rs's art-renderer): the pixels its jgl surface
// gives, and its width and height.
pub const ART_PIXELS: i64 = DATA + 0xB8;
pub const ART_SIZE: i64 = DATA + 0xBC;
// The address of the map_zoomed byte, which the map's zoom (map_view.rs's map-view,
// the map's slot 0x28, 0x005e0930) reads as the game's does.
pub const MAP_ZOOMED: i64 = DATA + 0xB4;
// The C runtime's per-thread data block (_tiddata) and rand's state in it.
pub const PTD_SIZE: i64 = 0x74;
pub const HOLDRAND: i64 = 0x14;
// The first states of a test with the thread go through: no data block yet, then
// blocks with each of INT32_EDGES as rand's state; each with nothing failing, with
// the first allocation failing, and with TlsSetValue failing.
pub const THREAD_EDGES: i64 = 1 + INT32_EDGES.len() as i64;
pub const THREAD_STATES: i64 = 3 * THREAD_EDGES;
// The functions that end the process besides those overrides.toml calls noreturn,
// whose tests' stubs end the state (EXIT): nothing reads a frame after them.
pub const ENDS: [&str; 1] = ["_amsg_exit"];
// The hand-written functions that hand-written code passes by their game entries
// (civ3::entries), for code that calls them through the pointer: the DCL's
// callbacks, which compress and decompress give implode and explode. The copies of
// the originals pass their copies' entries instead of the game's
// (gen_funcs::function_info's pointers), and so does hand-written code in the tester,
// whose civ3::entries has them (copy_entries): both sides keep the same pointers,
// and call the original callbacks' copies, whose hand-written functions have their
// own tests. And the Civilopedia's order of its entries, which its reading gives
// qsort, and the landmasses' order, which their sort gives it (both recompiled:
// their copies are the ones both sides call); and the city screen's queue's choice of
// a row, which its fill gives the queue's list box (city_form_queue_fill), whose
// select calls it; the histograph's ranking's order, which its sides give qsort
// (civ3/ui/histograph.cpp); and the orders of the history book's pages and of the
// Hall of Fame's table, which the pages and the table's sort give qsort.
pub const BY_GAME_ENTRY: [&str; 19] = [
    "dcl_read_file",
    "dcl_write_file",
    "civilopedia_compare",
    "check_box_construct",
    "check_box_complete_destruct",
    "map_compare_continents",
    "city_form_queue_choose",
    "histograph_compare",
    "history_book_compare_ranks",
    "high_score_order_score",
    "high_score_order_score_reverse",
    "high_score_order_name",
    "high_score_order_name_reverse",
    "high_score_order_civilization",
    "high_score_order_civilization_reverse",
    "high_score_order_difficulty",
    "high_score_order_difficulty_reverse",
    "high_score_order_victory",
    "high_score_order_victory_reverse",
];
// The stub of a player's name (its formal name, adjective or noun): a text of its
// own in the tester's slots, its letter and a digit by the result, as the game's
// give one of the player's names; each its own, as code may hold two of them at once.
pub const PLAYER_NAMES: i64 = OUT + 0x190;
// The text that the stub of a production order's text gives (city_form_order_text): room in OUT
// that no slot has.
pub const ORDER_TEXT: i64 = OUT + 0x740;
// The bytes below the array iterators' stubs that they clear before each call.
pub const STUB_FRAME: i64 = 0x100;
// A new game's set-up (game_set_up), which answers whether the player backed out of
// it (to the world setup, or the menu that game_start's loop shows again), else
// plays it: where GAME_QUIT_MARK holds GAME_QUIT_MAGIC plus a count (front_end.rs's
// main-loop), the player backs out at most that many more times, as the screens' and
// the main loop's ends need a player who does not back out for ever. The mark keeps
// the other tests, whose data region holds random words there, as they were.
// GAME_QUIT_AT is quit_game's address.
pub const GAME_QUIT_AT: i64 = DATA + 0xAC;
pub const GAME_QUIT_MARK: i64 = DATA + 0xB0;
pub const GAME_QUIT_MAGIC: i64 = 0x51C70000;
// A network session's run (mp_session_run), which ends a pending join
// (mp_join_pending, at GAME_JOIN_AT, cleared) where the mark is, as the game's does,
// so that the main loop shows the menu after it.
pub const GAME_JOIN_AT: i64 = DATA + 0xEC;
// The destructors of a popup's parts, which other objects' destructors call too:
// logged with their objects, and taking no result. The originals inline a popup's
// destructor to different depths, even within one function (the file browser's
// accept, 0x00629ee0), which hand-written code follows (GamePopupInlines). A name
// list's destruction (popup_list_destruct, which runs as its code) gives back the
// object arena, which the stub of the popup's constructor makes the arena of its
// lists, so that giving it back changes nothing.
pub const POPUP_PARTS: [&str; 19] = [
    "popup_destruct", "popup_reset", "table_destruct", "popup_choices_destruct", "popup_choices_destruct_members",
    "list_part_destruct", "form_destruct", "name_list_base_destruct",
    "arena_list_destruct", "sprite_release", "button_destruct", "button_destruct_members",
    "button_base_destruct", "arena_destruct", "text_field_form_destruct", "choice_grid_destruct",
    "check_box_form_part_destruct", "radio_list_reset", "list_box_destruct",
];
// The folders the HLE's registry answers: the install root under the key of
// Civilization III and Play the World's folder under any other (registry()).
pub const INSTALL_PATHS: [&[u8]; 2] = [b"C:\\Civ3", b"C:\\Civ3\\civ3PTW"];
