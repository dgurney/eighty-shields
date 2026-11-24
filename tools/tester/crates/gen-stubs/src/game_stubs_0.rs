//! Game functions that need the rest of the process, by name.

use civ3_gen::harness::{POPUP_CHOICES_MAX, SLOT_POPUP_CHOICES, SLOT_POPUP_VTABLE};
use crate::consts::*;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;

fn game_stubs_0_0(t: &mut Tables) {
    // Game functions that need the rest of the process, by name: the C
    // runtime's allocator needs the small-block heap that startup sets up, and
    // _amsg_exit(code) ends the process after a runtime error such as a failed
    // allocation, which the per-thread data and the locks do not check: its
    // stub ends the state as exit's does (EXIT), with the call in the log.
    // The functions that end the process are hand-written too: their own
    // tests copy them (generate).
    t.game("calloc", g(2, cat(&[&l(&["mov ecx, dword ptr [esp+4]", "imul ecx, dword ptr [esp+8]"]), &alloc(true),
        &l(&["ret"])])).game());
    t.game("malloc", g(1, cat(&[&l(&["mov ecx, dword ptr [esp+4]"]), &alloc(false), &l(&["ret"])])).game());
    // HeapFree's result, rather than the eax of the call, which a hand-written
    // caller need not keep.
    t.game("free", g(1, l(&["mov eax, 1", "ret"])).game());
    // operator new is _nh_malloc's, which malloc's stub stands for, and
    // operator delete free's.
    t.game("operator_new", g(1, cat(&[&l(&["mov ecx, dword ptr [esp+4]"]), &alloc(false), &l(&["ret"])])).game());
    t.game("operator_delete", g(1, l(&["mov eax, 1", "ret"])).game());
    // jgl.dll's own C runtime's allocator (its debug heap, 0x1004d9d0, 0x1004d760,
    // 0x1004e0a0, 0x1004ebe0), which needs the heap that the DLL's startup sets up
    // as the exe's does: the same stubs, under their own names, which
    // jgl/overrides.toml's crt_* take.
    t.game("crt_operator_new", g(1, cat(&[&l(&["mov ecx, dword ptr [esp+4]"]), &alloc(false), &l(&["ret"])])).game());
    t.game("crt_operator_delete", g(1, l(&["mov eax, 1", "ret"])).game());
    t.game("crt_malloc", g(1, cat(&[&l(&["mov ecx, dword ptr [esp+4]"]), &alloc(false), &l(&["ret"])])).game());
    t.game("crt_free", g(1, l(&["mov eax, 1", "ret"])).game());
    // A new block of the size, whose bytes it leaves, or 0: the heap's
    // blocks are not the game's, so there is nothing to copy (except when
    // growing the last block in place).
    t.game("realloc", g(2, cat(&[&l(&["mov ecx, dword ptr [esp+8]"]), &realloc_alloc(), &l(&["ret"])])).game());
    t.game("_amsg_exit", g(1, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"])));
    // The size of a block, which the heap's blocks do not keep: what the
    // queue gives.
    t.game("_msize", g(1, rl(&["ret"])).game());
    // The heap that the allocator stubs stand for.
    t.game("_heap_init", g(1, rl(&["ret"])).game());
    // These end the process.
    t.game("exit", g(1, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"])));
    t.game("_exit", g(1, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"])));
    // So does the C++ runtime's throw (_CxxThrowException), whose exceptions
    // the game never catches (docs/ARCHITECTURE.md, "Exceptions"): the vectors'
    // range errors that a failed allocation leads to.
    t.game("cxx_throw_exception", g(2, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret 8"])));
    // And the range error's string and object that the flak list's constructor
    // makes before it (0x005cd6b0, 0x005b2670), whose string copy has a catch
    // the tester cannot copy: they give back `this`.
    t.game("flak_range_error_text", g(2, l(&["mov eax, ecx", "ret 8"])).this());
    t.game("flak_range_error", g(1, l(&["mov eax, ecx", "ret 4"])).this());
    // The same for the exception's construction on vector_out_of_range's path,
    // which leaves its object, and which the call log leaves out: the
    // hand-written range error (civ3/game/int_vector.cpp) makes no exception
    // base, as its constructor is the C++ runtime's and only a catch would
    // read it, and its throw is the platform's end of the process
    // (platform::process::uncaught_throw), which the tester's platform makes
    // the throw's call of cxx_throw_exception (tools/tester/platform/process.cpp).
    t.game("exception_construct", g(1, l(&["mov eax, ecx", "ret 4"])).this().unrecorded().game());
    // The tiles' animated effects' list (civ3/game/tile.cpp): removing one,
    // which the call log has with the list and its arguments; it gives the
    // effect's next one, which the frame's queue walks on to
    // (civ3/ui/animator.cpp, animator_queue_animations).
    t.game("animator_remove_animation", g(2, cat(&[&l(&[&format!("cmp dword ptr [{:#x}], {:#x}", ui::EFFECTS_MARK,
        ui::EFFECTS_MAGIC), "jne 1f", "mov eax, dword ptr [esp+4]", "mov eax, dword ptr [eax+0x198]", "ret 8", "1:"]), &RESULT,
        &l(&["ret 8"])])).this().game());
    // What the tiles' methods call (civ3/game/tile_methods.cpp): the tile's
    // destructor, the map's redraw of a tile and a city's recomputation of
    // its yields and happiness, which work on the game's lists and map, and
    // the trade network's update for a road: the call log has them with
    // their objects and arguments.
    t.game("tile_destruct", g(0, rl(&["ret"])).this().game());
    t.game("trade_net_road_changed", g(2, rl(&["ret 8"])).this().game());
    t.game("map_refresh_tile", g(2, rl(&["ret 8"])).this().game());
    t.game("city_recompute_yields_and_happiness", g(0, rl(&["ret"])).this().game());
    // Who holds a tile, which the game finds in its lists of units, cities
    // and buildings: -1 for none or a player, as the queue gives; the units
    // none where the world says that no one is around (NO_OCCUPIERS is 1).
    t.game("city_owner_at", g(2, cat(&[&RESULT, &OWNER, &l(&["ret"])])).game());
    t.game("building_owner_at", g(2, cat(&[&RESULT, &OWNER, &l(&["ret"])])).game());
    t.game("combat_occupier_at", g(4, cat(&[&l(&[&format!("cmp dword ptr [{NO_OCCUPIERS:#x}], 1"), "jne 4f",
        "or eax, -1", "ret", "4:"]), &RESULT, &OWNER, &l(&["ret"])])).game());
    // The occupier: none where the world says that no one is around
    // (NO_OCCUPIERS is 1), else as the others, but a player (the
    // barbarians) where the units' count before it found some, either way:
    // the game's finds the owner of a tile's first unit (occupancy.cpp).
    t.game("occupier_at", g(4, cat(&[&l(&[&format!("cmp dword ptr [{NO_OCCUPIERS:#x}], 1"), "jne 4f", "or eax, -1",
        "jmp 8f", "4:"]), &RESULT, &OWNER, &l(&["8:", "cmp eax, -1", "jne 7f",
        &format!("cmp dword ptr [{UNITS_COUNTED:#x}], 0"), "je 7f", "xor eax, eax", "7:", "ret"])])).game());
    // The units on a tile, of a player and kinds: 0 to 3, around the counts
    // its callers compare with, or with bit 8 of the queue's a larger one,
    // never negative. Those of the strategy of air defence (filter 2 of 7),
    // which only the AI's air defence asks, where one of its units counts
    // (by which it divides), at least 1.
    t.game("count_units_at", g(6, rl(&["test eax, 0x100", "jnz 5f", "and eax, 3", "cmp dword ptr [esp+12], 2",
        "jne 6f", "cmp dword ptr [esp+16], 7", "jne 6f", "inc eax", "6:",
        &format!("mov dword ptr [{UNITS_COUNTED:#x}], eax"), "ret", "5:", "and eax, 0xffff",
        &format!("mov dword ptr [{UNITS_COUNTED:#x}], eax"), "ret"])).game());
    // What the units' functions call (civ3/game/unit.cpp): the escorters'
    // reset, which allocates, and an escorter's addition, which works on
    // other units and the map. The call log has their objects and arguments.
    // (The animation's constructor runs: it draws from rand, as its callers
    // do after it, tile_effects.cpp's start_effect. A unit's escortee's change is
    // copied: it works on the unit list, which the tests have.)
    t.game("unit_escorters_reset", g(0, rl(&["ret"])).this().game());
    // And a tile effect's art (civ3/game/tile_effects.cpp): its load, which reads the art's files and
    // gives the animation its info (0xe4) for the effects' kinds 1 to 11 (civ3/engine/animation.cpp,
    // load_effect; unit_art_load_animation sets it, 0x0040650a), here ANIMATION_INFO, and the count of
    // the frames of a kind of its art, asked of that info.
    t.game("effect_animation_load", g(2, cat(&[&l(&["mov eax, dword ptr [esp+8]", "dec eax", "cmp eax, 11", "jae 70f",
        "mov eax, dword ptr [esp+4]", &format!("mov dword ptr [eax+0xe4], {ANIMATION_INFO:#x}"), "70:"]),
        &rl(&["ret 8"])])).this().game());
    t.game("unit_type_art_frame_count", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_add_escorter", g(1, rl(&["ret 4"])).this().game());
    // The deferred deletion of an object a list held, which works on a list
    // of the game's: the call log has it with its arguments.
    t.game("deferred_delete", g(0, rl(&["ret"])).this().game());
    // The game's error message (the TERR section's reader's, for a count of
    // terrains it does not take): its dialog box, then the game's shutdown and
    // exit with the code (civ3/ui/error_message.cpp), which never returns: the
    // stub ends the state. The call log has its text's key and the code.
    t.game("error_message", g(2, ends_state()).game());
    // The C runtime's iterators over arrays of objects (`eh vector constructor
    // iterator'(array, size, count, constructor, destructor), `eh vector
    // destructor iterator'(array, size, count, destructor)), as the game's do
    // it: the constructor on each element from the first, the destructor on
    // each from the last. The code passes the functions by their game entries,
    // whose copies POINTED_TABLE gives; an element whose constructor the test
    // did not copy is zeroed, and the destructor not called.
    // Each call is made with STUB_FRAME bytes below the stub cleared, as an
    // element's constructor reads an uninitialised local (a std::vector's
    // allocator byte, which only don't-care reads read): so that it reads the
    // same whatever depth the stub is called at.
    t.game("eh_vector_constructor_iterator", g(5, cat(&[&l(&["push ebx", "push esi", "push edi", "push ebp"]),
        &pointed_copy(0x20), &l(&["mov ebp, eax", "mov esi, dword ptr [esp+0x14]", "mov ebx, dword ptr [esp+0x1c]",
        "test ebx, ebx", "jle 9f", "6:", "test ebp, ebp", "jz 7f"]), &CLEAR_BELOW, &l(&["mov ecx, esi", "call ebp",
        "jmp 8f", "7:", "mov edi, esi", "mov ecx, dword ptr [esp+0x18]", "xor eax, eax", "rep stosb", "8:",
        "add esi, dword ptr [esp+0x18]", "dec ebx", "jnz 6b", "9:", "pop ebp", "pop edi", "pop esi", "pop ebx",
        "ret 20"])])).game());
    t.game("eh_vector_destructor_iterator", g(4, cat(&[&l(&["push ebx", "push esi", "push edi", "push ebp"]),
        &pointed_copy(0x20), &l(&["mov ebp, eax", "test ebp, ebp", "jz 9f", "mov ebx, dword ptr [esp+0x1c]",
        "mov eax, dword ptr [esp+0x18]", "imul eax, ebx", "mov esi, dword ptr [esp+0x14]", "add esi, eax", "6:",
        "dec ebx", "js 9f", "sub esi, dword ptr [esp+0x18]"]), &CLEAR_BELOW, &l(&["mov ecx, esi", "call ebp",
        "jmp 6b", "9:", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 16"])])).game());
    // The scenario's section readers (civ3/game/biq/sections.cpp): the
    // popup's parameters of a count they do not expect (whose error box is
    // error_message), and the text labels' check, which returns the label.
    t.game("text_param_int", g(2, rl(&["ret"])).game());
    t.game("text_param_string", g(4, rl(&["ret"])).game());
    // As the game's: the start of the buffer for a label at or before it,
    // none for one past its end, else the label; where the world sets no
    // buffer (marks::ui::TEXT_BUFFER_MARK) and gives labels of its own, which are
    // the buffer's texts in the game, the label.
    t.game("text_buffer_check_ptr", g(1, l(&["mov eax, dword ptr [esp+4]", &format!("cmp dword ptr [{:#x}], {:#x}",
        ui::TEXT_BUFFER_MARK, ui::TEXT_BUFFER_MAGIC), "jne 6f", "cmp eax, dword ptr [ecx+8]", "ja 5f",
        "mov eax, dword ptr [ecx+8]", "ret 4", "5:", "push edx", "mov edx, dword ptr [ecx+8]",
        "add edx, dword ptr [ecx+0x10]", "cmp eax, edx", "pop edx", "jbe 6f", "xor eax, eax", "6:",
        "ret 4"])).this().game());
    // The popup that select_transport shows (civ3/game/unit_moves.cpp): its
    // text, a choice and its showing, which the call log has with their
    // arguments; the choice the player makes is the queue's.
    // The popup's text: its vtable's slot 0x170 with 0 for its last argument,
    // popup_text, as the popup's constructor's stub gives it.
    t.game("popup_set_text_key", g(5, l(&["push 0", "push dword ptr [esp+24]", "push dword ptr [esp+24]",
        "push dword ptr [esp+24]", "push dword ptr [esp+24]", "push dword ptr [esp+24]", "call C_popup_text",
        "ret 20"])).this().unrecorded().game().callbacks(&["popup_text"]));
    // The choice's value is kept (SLOT_POPUP_CHOICES) for the showing, with
    // the list it was added to (a choice added to another list starts it
    // again).
    t.game("popup_add_choice", g(2, rl(&["push edx", &format!("mov edx, dword ptr [{SLOT_POPUP_CHOICES:#x}]"),
        "test edx, edx", "jz 4f", &format!("cmp ecx, dword ptr [{POPUP_CHOICES_LIST:#x}]"), "je 5f", "xor edx, edx",
        &format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], edx"), "4:",
        &format!("mov dword ptr [{POPUP_CHOICES_LIST:#x}], ecx"), "5:", &format!("cmp edx, {POPUP_CHOICES_MAX}"),
        "jae 3f", "push eax", "mov eax, dword ptr [esp+0x10]", &format!("mov dword ptr [{:#x}+edx*4], eax",
        SLOT_POPUP_CHOICES + 4), "pop eax", &format!("inc dword ptr [{SLOT_POPUP_CHOICES:#x}]"), "3:", "pop edx",
        "ret 8"])).this().game());
    // The popup's showing, which leaves the button that closed it (its
    // 0x1fd8, 0 to 3 by the result's low bits) [guess: popup_show's], and
    // returns what the player picks, as popup_show does: the value of one
    // of the choices added to its list since it was made, or with none (the
    // choices of its text's, or a message) one of the first three, or -1 for
    // none (cancelled). The choices are then the next popup's to add.
    // A line a world gives for the popup's field (POPUP_ENTERED) is copied into it first.
    t.game("popup_show", g(2, rl(&["push esi", "push edi", "push eax", &format!("mov esi, dword ptr [{POPUP_ENTERED:#x}]"),
        "test esi, esi", "jz 72f", &format!("mov edi, dword ptr [{:#x}]", POPUP_ENTERED + 4), "71:", "mov al, byte ptr [esi]",
        "mov byte ptr [edi], al", "inc esi", "inc edi", "test al, al", "jnz 71b", &format!("mov dword ptr [{POPUP_ENTERED:#x}], 0"),
        "72:", "pop eax", "pop edi", "pop esi",
        "push edx", "mov edx, eax", "and edx, 3", "mov dword ptr [ecx+0x1fd8], edx",
        "push ecx", &format!("lea edx, [ecx+{POPUP_CHOICES_AT:#x}]"),
        &format!("cmp edx, dword ptr [{POPUP_CHOICES_LIST:#x}]"), "je 6f",
        &format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0"), "6:",
        &format!("mov ecx, dword ptr [{SLOT_POPUP_CHOICES:#x}]"), "test ecx, ecx", "jnz 3f", "mov ecx, 3", "3:",
        "inc ecx", "xor edx, edx", "div ecx", "dec ecx", "or eax, -1", "cmp edx, ecx", "jae 5f", "mov eax, edx",
        &format!("cmp dword ptr [{SLOT_POPUP_CHOICES:#x}], 0"), "je 5f", &format!("mov eax, dword ptr [{:#x}+edx*4]",
        SLOT_POPUP_CHOICES + 4), "5:", &format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0"), "pop ecx", "pop edx",
        "ret 8"])).this().game());
    // What the cities' queries call (civ3/game/city_queries.cpp) that works
    // on the game's trade, the map's water and a hash table: the call log has
    // them with their objects and arguments, and their results are the
    // queue's, a landmass, a resource or -1 (OWNER) for the seas and a
    // tile's resource.
    t.game("hash_table_look_up", g(2, rl(&["ret 8"])).this().game());
    t.game("trade_net_connected", g(3, rl(&["ret 12"])).this().game());
    // Whether a player imports a resource (diplomacy_deals.cpp's
    // imports_resource): never for none (-1) or a player not in the game,
    // else one answer for each player and resource in a state, as its trades
    // decide it, whoever asks (imports_bit). The AI's values of a resource ask
    // it again of what their callers asked (diplomacy_value.cpp's
    // embargo_value and luxury_value), where the queue's next results would
    // answer otherwise.
    t.game("player_imports_resource", g(1, cat(&[&l(&["mov eax, dword ptr [esp+4]", "cmp eax, -1", "je 8f", "push edx",
        "push ebx", "mov ebx, dword ptr [ecx+0x1c]", "and ebx, 31", "bt dword ptr [{game}+0x68], ebx", "jnc 7f"]),
        &imports_bit("eax", "ebx"), &l(&["shr eax, 31", "pop ebx", "pop edx", "ret 4", "7:", "pop ebx", "pop edx", "8:",
        "xor eax, eax", "ret 4"])])).this().game());
}

/// A bit of the state's for the values of the registers `terms` names, in eax's top bit and the sign flag: a
/// hash of each times its multiplier, plus `salt`, with the state's first four results of the queue (its first
/// alone is mostly an edge value or a small number), mixed as MurmurHash3's finaliser does, so that each of
/// eax's bits is one. The first term is taken into eax first, so it may be eax; edx is lost, so no other term
/// may be. The stubs of the trade's
/// queries answer from it, one answer for the same arguments in a state, as the trades decide it; those that
/// answered from the queue before still take their result from it, unread, so that the other stubs' answers
/// stay where they were.
fn state_bit(terms: &[(&str, u32)], salt: u32) -> Vec<String> {
    let mut out = Vec::new();
    for (i, (reg, k)) in terms.iter().enumerate() {
        let to = if i == 0 { "eax" } else { "edx" };
        out.push(format!("mov {to}, {reg}"));
        out.push(format!("imul {to}, {to}, {k:#x}"));
        if i > 0 {
            out.push("add eax, edx".into());
        }
    }
    if salt != 0 {
        out.push(format!("add eax, {salt:#x}"));
    }
    out.extend(l(&["push ecx", &format!("mov ecx, dword ptr [{RESULTS_START:#x}]"), "add eax, dword ptr [ecx]",
        "imul eax, eax, 0x9e3779b1", "add eax, dword ptr [ecx+4]", "imul eax, eax, 0x9e3779b1",
        "add eax, dword ptr [ecx+8]", "imul eax, eax, 0x9e3779b1", "add eax, dword ptr [ecx+12]", "pop ecx",
        "mov edx, eax", "shr edx, 16", "xor eax, edx", "imul eax, eax, 0x85ebca6b", "mov edx, eax", "shr edx, 13",
        "xor eax, edx", "imul eax, eax, 0xc2b2ae35", "mov edx, eax", "shr edx, 16", "xor eax, edx", "test eax, eax"]));
    out
}

/// A likelier bit of the state's than state_bit's, set in three states of four: state_bit's top bit or the one
/// below it, in eax's top bit and the sign flag.
fn likely_bit(terms: &[(&str, u32)], salt: u32) -> Vec<String> {
    cat(&[&state_bit(terms, salt), &l(&["mov edx, eax", "shl edx, 1", "or eax, edx", "test eax, eax"])])
}

/// A likelier bit still, set in seven states of eight: state_bit's top bit or one of the two below it.
fn most_likely_bit(terms: &[(&str, u32)], salt: u32) -> Vec<String> {
    cat(&[&state_bit(terms, salt), &l(&["mov edx, eax", "shl edx, 1", "or eax, edx", "shl edx, 1", "or eax, edx",
        "test eax, eax"])])
}

/// Whether a trade route joins the exporter's (edi, an id) capital to the importer's (esi), as
/// player_trade_route_to's stub answers: never with the barbarians or a player not in the game, else a bit of
/// the two for a route between players at peace, and where the byte at `route_war` is 0, so that a war
/// does not matter, another for one between players at war: a route that `route_war` allows is one without it
/// too. Jumps to 80f where there is none; edx is lost.
fn route_bits(route_war: &str) -> Vec<String> {
    cat(&[&l(&["test edi, edi", "jz 80f", "test esi, esi", "jz 80f", "bt dword ptr [{game}+0x68], edi", "jnc 80f",
        "bt dword ptr [{game}+0x68], esi", "jnc 80f"]),
        &state_bit(&[("edi", 0x2c1b3c6d), ("esi", 0x297a2d39)], 0x5bd1e995),
        &l(&["js 81f", &format!("cmp byte ptr {route_war}, 0"), "jne 80f"]),
        &state_bit(&[("edi", 0x2c1b3c6d), ("esi", 0x297a2d39)], 0x68e31da4), &l(&["jns 80f", "81:"])])
}

/// Whether the player of id `id` imports the resource `good` (registers), as player_imports_resource's stub
/// answers for a player in the game: its bit of the state's.
fn imports_bit(good: &str, id: &str) -> Vec<String> {
    state_bit(&[(good, 0x9e3779b1), (id, 0x27d4eb2f)], 0)
}

fn game_stubs_0_1(t: &mut Tables) {
    // The AI's value of a deal's callees (#205): its adjustment of a value by
    // a draw and its attitude, its values of maps and of a tech, and the
    // tests of a resource's trade, which reach its whole view of the world.
    // The adjustment (civ3/game/ai_diplomacy.cpp, ai_adjust_value) as the
    // original computes it, with its markup by attitude from the queue: where
    // it haggles outside a network game, its draw from the game's random
    // numbers and the share below twice the difficulty that the draw gives,
    // that many percent more; with `by_attitude`, a markup of 100 to 100 plus
    // 12 times the difficulty percent (the aggression is at most 4 times the
    // difficulty, the hostility's part from minus it to twice it). The
    // products wrap as the original's do; where the most markup's could, the
    // answer is the queue's result, which it takes either way. It stays a
    // stub: run for real, the AI's make-up loop (make_up_deal) steps the
    // shortfall down a unit at a time while its wrapped markup stays above
    // it, through up to 2^31 values for the sums that the other stubs' values
    // make (compute_income's, tech_value's).
    t.game("player_ai_adjust_value", g(4, cat(&[&l(&["push ebx", "push ecx", "push edx",
        "mov ebx, dword ptr [esp+20]", "cmp byte ptr [esp+24], 0", "je 71f", "cmp dword ptr [{multiplayer_state}], 4",
        "je 71f", "cmp dword ptr [{multiplayer_state}], 5", "je 71f", "mov eax, dword ptr [{game}+0x5c]",
        "imul eax, eax, 0x41c64e6d", "add eax, 0x3039", "mov dword ptr [{game}+0x5c], eax", "shr eax, 16",
        "and eax, 0x7fff", "mov ecx, dword ptr [{game}+0x2c]", "add ecx, ecx", "and ecx, 0xffff", "imul eax, ecx",
        "shr eax, 15", "add eax, 100", "imul eax, ebx", "cdq", "mov ecx, 100", "idiv ecx", "mov ebx, eax", "71:"]),
        &RESULT, &l(&["cmp byte ptr [esp+28], 0", "jne 72f", "mov eax, ebx", "jmp 79f", "72:",
        "mov ecx, dword ptr [{game}+0x2c]", "cmp ecx, 0xaaaaaaa", "ja 79f", "imul ecx, ecx, 12", "push eax",
        "mov eax, ebx", "cdq", "xor eax, edx", "sub eax, edx", "lea edx, [ecx+100]", "mul edx", "test edx, edx",
        "jnz 78f", "test eax, eax", "js 78f", "pop eax", "inc ecx", "xor edx, edx", "div ecx", "lea eax, [edx+100]",
        "imul eax, ebx", "cdq", "mov ecx, 100", "idiv ecx", "jmp 79f", "78:", "pop eax", "79:", "pop edx", "pop ecx",
        "pop ebx", "ret 16"])])).this().game().bytes(&[2, 3]));
    t.game("player_ai_map_value", g(2, rl(&["ret 8"])).this().game());
    t.game("player_ai_tech_value", g(3, tech_value()).this().game());
    // Whether a player can import a resource from another (diplomacy_deals.cpp's
    // can_export, of the other's to it): one answer for the same arguments in a
    // state, as the trades decide it, made of the parts that the function
    // tests, so that the answers of their other arguments agree: none for -1 or
    // where the player imports it already (as player_imports_resource's stub
    // answers); the resource's tech and the trade not yet made, a likely bit
    // (likely_bit) of the two players and the resource; with `routed` (the
    // fifth argument) a trade route, as player_trade_route_to's stub answers it
    // (route_bits); then a spare copy, a likely bit of the other and the
    // resource, or else (without `spare_only`) its own copy in use, another. Where the state counts the
    // imports a negotiation finds (marks::city_turn::IMPORTS_LEFT), none past
    // them, as each trade made takes its resource off what the other lacks
    // (negotiate_with's loop makes a trade between its rounds' calls).
    t.game("player_can_import_from", g(5, cat(&[&RESULT, &l(&[&format!("cmp dword ptr [{:#x}], {:#x}",
        city_turn::IMPORTS_MARK_AT, city_turn::IMPORTS_MARK), "jne 1f",
        &format!("cmp dword ptr [{:#x}], 0", city_turn::IMPORTS_LEFT), "jg 2f",
        "xor eax, eax", "ret 20", "2:", &format!("dec dword ptr [{:#x}]", city_turn::IMPORTS_LEFT), "1:", "push ebx",
        "push esi", "push edi", "push edx", "mov ebx, dword ptr [esp+24]", "cmp ebx, -1", "je 80f",
        "mov esi, dword ptr [ecx+0x1c]", "and esi, 31", "mov edi, dword ptr [esp+20]", "and edi, 31",
        "bt dword ptr [{game}+0x68], esi", "jnc 10f"]), &imports_bit("ebx", "esi"), &l(&["js 80f", "10:"]),
        &most_likely_bit(&[("edi", 0x2c1b3c6d), ("esi", 0x297a2d39), ("ebx", 0x165667b1)], 0x1b873593),
        &l(&["jns 80f", "cmp byte ptr [esp+36], 0", "je 30f"]), &route_bits("[esp+32]"), &l(&["30:"]),
        &most_likely_bit(&[("edi", 0x2c1b3c6d), ("ebx", 0x165667b1)], 0x3c6ef372),
        &l(&["js 70f", "cmp byte ptr [esp+28], 0", "jne 80f"]),
        &likely_bit(&[("edi", 0x2c1b3c6d), ("ebx", 0x165667b1)], 0x1656667b),
        &l(&["jns 80f", "70:", "mov eax, 1", "jmp 90f", "80:", "xor eax, eax", "90:", "pop edx", "pop edi", "pop esi",
        "pop ebx", "ret 20"])])).this().game());
    // Whether a player uses a copy it receives of a resource (its trade with
    // itself, diplomacy_deals.cpp's receives): one answer for each player and
    // resource in a state, whoever asks, a bit of the state's; for a player in
    // the game and a resource, only where it imports it (as
    // player_imports_resource's stub answers), as imports_resource counts its
    // trade with itself. The trade advisor's drawing asks it of each resource
    // three times (advisor_trade.cpp's trade_draw_received).
    t.game("player_uses_received_resource", g(1, cat(&[&RESULT, &l(&["push edx", "push ebx",
        "mov ebx, dword ptr [ecx+0x1c]", "and ebx, 31", "mov eax, dword ptr [esp+12]", "cmp eax, -1", "je 6f",
        "bt dword ptr [{game}+0x68], ebx",
        "jnc 6f"]), &imports_bit("eax", "ebx"), &l(&["jns 8f", "mov eax, dword ptr [esp+12]", "6:"]),
        &state_bit(&[("eax", 0x9e3779b1), ("ebx", 0x27d4eb2f)], 0x7feb352d),
        &l(&["shr eax, 31", "pop ebx", "pop edx", "ret 4", "8:", "xor eax, eax", "pop ebx", "pop edx", "ret 4"])]))
        .this().game());
    // The players in the game that a player trades a resource with and does
    // not get it from (diplomacy_deals.cpp's count_resource_offers): none for
    // -1 or a player not in the game, else one count for each player and
    // resource in a state, whoever asks, of the players but the barbarians
    // that a bit of the state's holds for it (half of them). The trade
    // advisor counts each resource again as it draws and explains them
    // (advisor_trade.cpp).
    t.game("player_count_resource_offers", g(1, cat(&[&RESULT, &l(&["mov eax, dword ptr [esp+4]", "cmp eax, -1",
        "je 9f", "push ebx", "push edx", "push esi", "mov ebx, dword ptr [ecx+0x1c]", "and ebx, 31",
        "bt dword ptr [{game}+0x68], ebx", "jnc 8f", "mov esi, eax"]),
        &state_bit(&[("esi", 0x9e3779b1), ("ebx", 0x27d4eb2f)], 0x2545f491), &l(&["mov esi, eax",
        "and esi, dword ptr [{game}+0x68]", "and esi, -2", "xor eax, eax", "1:", "test esi, esi", "jz 2f",
        "lea ebx, [esi-1]", "and esi, ebx", "inc eax", "jmp 1b", "2:", "pop esi", "pop edx", "pop ebx", "ret 4", "8:",
        "pop esi", "pop edx", "pop ebx", "9:", "xor eax, eax", "ret 4"])])).this().game());
    t.game("player_is_enemy_unit", g(1, rl(&["ret 4"])).this().game());
    // Whether the player can build a unit type (thiscall, type, a,
    // allow_kings): what the queue gives, but always for the worlds' first
    // two types, which stand for the Workers and the defender that every
    // civilization can build from the start in every real scenario
    // (unit_queries::unit_types), so that a city can always build both.
    t.game("player_can_build_unit", g(3, cat(&[&l(&[&format!("cmp dword ptr [esp+4], {}", unit_queries::STARTING),
        "jb 1f"]), &RESULT, &l(&["and eax, 1", "ret 0xc", "1:", "mov eax, 1", "ret 0xc"])])).this().game());
    t.game("player_can_build_improvement", g(2, rl(&["ret 8"])).this().game());
    t.game("city_largest_adjacent_sea", g(0, cat(&[&RESULT, &l(&[&format!("cmp dword ptr [{:#x}], {:#x}", sea::SEA_MARK, sea::SEA_MAGIC),
        "jne 8f", "push edx", "xor edx, edx", &format!("div dword ptr [{:#x}]", sea::SEA_COUNT), "mov eax, edx", "pop edx", "ret", "8:"]),
        &OWNER, &l(&["ret"])])).this().game());
    t.game("city_resisting_citizens", g(1, rl(&["ret 4"])).this().game());
    t.game("map_largest_adjacent_sea", g(2, cat(&[&RESULT, &OWNER, &l(&["ret 8"])])).this().game());
    t.game("map_has_fresh_water", g(2, rl(&["ret 8"])).this().game());
    t.game("map_river_within", g(3, rl(&["ret 12"])).this().game());
    t.game("map_lake_within", g(3, rl(&["ret 12"])).this().game());
    t.game("tile_resource_visible_to", g(1, cat(&[&RESULT, &OWNER, &l(&["ret 4"])])).this().game());
    // What the battle's functions call (civ3/game/combat.cpp): the river's
    // bonus, a unit's army's bonus, the game's preferences, and the despawn
    // of a unit in a network game, which sends a message. The call log has
    // them with their objects and arguments, and their results are the
    // queue's, as small as the game's: a terrain's defence bonus and the
    // river's, and a share of the army's units' strengths, none negative, by
    // whose sums with the strengths the odds divide. The fortification and
    // the moves left, whose results some of the originals drop, run as they
    // are: they read only.
    t.game("map_river_defence_bonus", g(4, rl(&["and eax, 0xff", "ret"])).game());
    // An army's bonus, of its members on its tile (units::army_bonus): none for a unit that is neither an army (its
    // type's ability 0x12) nor in one (its container, -1), as the function returns; the queue's else.
    t.game("unit_army_bonus", g(1, rl(&["cmp dword ptr [ecx+0x60], -1", "jne 1f", "mov edx, dword ptr [ecx+0x40]",
        "imul edx, edx, 0x138", "add edx, dword ptr [{scenario_unit_types}]", "test dword ptr [edx+0x88], 0x40000", "jnz 1f",
        "xor eax, eax", "ret 4", "1:", "and eax, 0x1f", "ret 4"])).this().game());
    // The preferences mostly show the battles of the unit class (0x400), which
    // the bombard's animation needs.
    // A fighter's animation choices read the same preferences throughout
    // its battle; the world's marker opts into the original's getter.
    t.game("game_preferences_for", g(1, rl(&[&format!("cmp dword ptr [{:#x}], {:#x}", unit_queries::BATTLE_PREFS_MARK,
        unit_queries::BATTLE_PREFS_MAGIC), "jne 4f", "mov eax, dword ptr [ecx+0x20]", "cmp dword ptr [esp+4], 2",
        "jne 5f", "cmp dword ptr [{multiplayer_state}], 2", "je 5f", "cmp dword ptr [{multiplayer_state}], 4",
        "je 5f", "and eax, 0xfe7ff80f", "jmp 5f", "4:", "test al, 3", "jz 5f", "or eax, 0x400", "5:",
        "ret 4"])).this().game());
    t.game("mp_despawn", g(6, rl(&["ret 24"])).this().game());
    // What bombardment calls (civ3/game/bombard.cpp) that works on the rest of
    // the game: the players' relations, the units' and cities' changes, the
    // screen, the animator and the network game. The call log has them with
    // their objects and arguments, and their results are the queue's; the
    // buildings a city's bombard destroys also give the flag that it
    // destroyed none, from the result's bit 9. The defender against
    // bombardment, which reads only, is copied.
    t.game("player_count_aggression", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_bombard_animation", g(3, rl(&["ret 12"])).this().game().bytes(&[2]));
    t.game("unit_can_pillage", g(2, rl(&["ret 8"])).this().game());
    // A unit's orders: no orders (0) as the game's set_state always gives
    // them (civ3/game/unit_move.cpp), its destination, path and job cleared,
    // so that a loop on its orders (a person's exploration in a network
    // game, unit_orders.cpp) ends; other orders unchanged, which the game's
    // may turn into a done turn (0x22).
    t.game("unit_set_state", g(1, rl(&["cmp dword ptr [esp+4], 0", "jne 1f", "cmp dword ptr [ecx+0x64], 0", "je 1f",
        "mov dword ptr [ecx+0xb0], -1", "mov dword ptr [ecx+0xb4], -1", "mov dword ptr [ecx+0x1c0], 0",
        "mov dword ptr [ecx+0x54], 0", "mov dword ptr [ecx+0x58], -1", "mov dword ptr [ecx+0x64], 0", "1:", "ret 4"]))
        .this().game());
    t.game("unit_check_bombard_target", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_bombard_tile", g(2, rl(&["ret 8"])).this().game());
    t.game("city_bombard_defence", g(0, rl(&["ret"])).this().game());
    t.game("city_naval_bombard_defence", g(0, rl(&["ret"])).this().game());
    t.game("city_bombard_building", g(1, cat(&[&RESULT, &NONE_DESTROYED, &l(&["ret 4"])])).this().game());
    t.game("city_naval_bombard_building", g(1, cat(&[&RESULT, &NONE_DESTROYED, &l(&["ret 4"])])).this().game());
    t.game("fighter_air_bombard_targets", g(3, rl(&["ret 12"])).this().game());
    t.game("main_screen_tile_on_screen", g(4, rl(&["ret 16"])).this().game());
    // Its last argument, whether the message is hidden, is read as a byte
    // (a capture's is a `sete al` above what eax held).
    t.game("main_screen_map_message", g(4, rl(&["ret 16"])).this().game().bytes(&[3]));
    t.game("main_screen_show_tile", g(2, rl(&["ret 8"])).this().game());
    t.game("animator_collect_units", g(0, rl(&["ret"])).this().game());
}

fn game_stubs_0_2(t: &mut Tables) {
    t.game("animator_run", g(0, rl(&["ret"])).this().game());
    // The animator's wait returns nothing its callers read, and takes no
    // result: a pause more or fewer (known.rs, the battle's) leaves the
    // results of the calls after it as they were.
    t.game("animator_wait", g(2, l(&["xor eax, eax", "ret 8"])).this().game());
    t.game("animator_play_unit", g(3, rl(&["ret 12"])).this().game());
    t.game("mp_check_current_combat", g(2, rl(&["ret 8"])).this().game());
    t.game("message_log_add", g(3, rl(&["ret 12"])).this().game());
    // And what the zone of control plays and sends (civ3/game/zone_of_control.cpp):
    // a sound and a network game's message of a unit's animation.
    t.game("play_sound_effect", g(1, rl(&["ret"])).game());
    // Its two flags are bytes (0x0046bb17, 0x0046bb48), which the switch's case pushes with the
    // rest of their slots unset (0x0046ffc8, 0x0046ffda).
    t.game("mp_queue_animation", g(0xa, rl(&["ret 40"])).this().game().bytes(&[3, 7]));
    // And what the battle calls (civ3/game/fight.cpp): the units' animations,
    // those of its start and end, the nearest city (whose distance the
    // globals give), the network game's messages, and the Surface it
    // constructs on its stack, whose address the log has as a stack's.
    t.game("unit_play_attack_animation", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_animate_battle_move", g(4, rl(&["ret 16"])).this().game());
    t.game("unit_set_network_ready", g(1, rl(&["ret 4"])).this().game());
    t.game("fighter_animate_end", g(1, rl(&["ret 4"])).this().game());
    t.game("fighter_animate_start", g(2, rl(&["ret 8"])).this().game());
    // The nearest city: none, or the world's (NEAREST_CITY), as the queue's
    // bit 0 says. The function leaves its distance in nearest_city_distance and
    // its steps in nearest_city_steps, 0x7fffffff where it finds none (its
    // start sets both so); a city's are the world's, which its kinds set, at
    // least 1 (no two players' cities share a tile), which the stub keeps to.
    t.game("find_nearest_city", g(7, cat(&[&RESULT, &l(&["test al, 1", "mov eax, 0", "jnz 5f"]),
        &world_object(NEAREST_CITY), &l(&["5:", "test eax, eax", "jnz 6f",
        "mov dword ptr [{nearest_city_distance}], 0x7fffffff", "mov dword ptr [{nearest_city_steps}], 0x7fffffff", "ret",
        "6:", "cmp dword ptr [{nearest_city_distance}], 0", "jg 7f", "mov dword ptr [{nearest_city_distance}], 1", "7:",
        "cmp dword ptr [{nearest_city_steps}], 0", "jg 8f", "mov dword ptr [{nearest_city_steps}], 1", "8:",
        "ret"])])).game());
    t.game("mp_send_battle", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_defensive_bombard", g(2, rl(&["ret 8"])).this().game());
    // A surface without a jgl surface yet, as the constructor leaves it.
    t.game("surface_construct", g(0, l(&["mov dword ptr [ecx+4], 0", "mov dword ptr [ecx+0xac],0", "mov eax, ecx",
        "ret"])).this().game());
    t.game("surface_destruct", g(0, rl(&["ret"])).this().game());
    // leave_group (unit_life.cpp) clears group_move and calls set_state(0).
    // The changed orders clear the destination, path and job (unit_move.cpp);
    // group_turn needs that destination cleared after a failed step, or its
    // next path search repeats the same failed move forever.
    t.game("unit_leave_group", g(0, rl(&["mov byte ptr [ecx+0x1e8], 0", "cmp dword ptr [ecx+0x64], 0", "je 1f",
        "mov dword ptr [ecx+0xb0], -1", "mov dword ptr [ecx+0xb4], -1", "mov dword ptr [ecx+0x1c0], 0",
        "mov dword ptr [ecx+0x54], 0", "mov dword ptr [ecx+0x58], -1", "mov dword ptr [ecx+0x64], 0", "1:", "ret"]))
        .this().game());
    // And what a unit's retreat asks and does (civ3/game/combat_units.cpp):
    // the path finder's look at a tile, the contact of a unit's owner, the
    // animation of its move, whose facing and flag are bytes, and the move.
    t.game("path_finder_find", g(9, rl(&["ret 36"])).this().game());
    t.game("unit_owner_on_military_map_of", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_animate_move", g(5, rl(&["ret 20"])).this().game().bytes(&[3, 4]));
    // What the city's turn calls (civ3/game/city_yields.cpp) that works on the
    // rest of the game: the map's yields of a tile, a building's tourism, the
    // income of building wealth and the buildings of a continent. The call
    // log has them with their objects and arguments, and their results are
    // the queue's.
    t.game("map_food_yield_at", g(6, rl(&["ret 24"])).this().game());
    t.game("map_shield_yield_at", g(6, rl(&["ret 24"])).this().game());
    t.game("map_commerce_yield_at", g(6, rl(&["ret 24"])).this().game());
    // A wonder's tourism is 0 or an even 2 to 14 by its age (city.h): the
    // queue's, so masked, as the improvements' list draws an icon each.
    t.game("city_tourism", g(1, rl(&["and eax, 0xe", "ret 4"])).this().game());
    t.game("city_wealth_income", g(0, rl(&["ret"])).this().game());
    t.game("city_count_on_continent", g(1, rl(&["ret 4"])).this().game());
    // And its culture's: a building's culture by its owner's reckoning and
    // the citizens of a race. The culture is a BLDG record's, the editor's
    // small number, doubled for an old wonder: below 16, as the
    // improvements' list draws an icon each.
    t.game("culture_building_points", g(2, rl(&["and eax, 0xf", "ret 8"])).this().game());
    // The years since a city built a building (#341): the queue's, not
    // negative, mostly below 4096, which takes every threshold of the
    // tourism's and the culture's, and now and then any: nothing bounds a
    // game's years above, as a scenario's dates are its file's.
    t.game("city_building_age", g(1, rl(&["test eax, 0x1000", "jz 1f", "and eax, 0x7fffffff", "ret 4", "1:", "and eax, 0xfff",
        "ret 4"])).this().game());
    // And its production's and growth's (civ3/game/city_production.cpp): the
    // costs of its orders, the screens and popups, the player's counts and
    // economy, the techs, the wonders and the replay. A player's new unit is
    // none or the world's unit (SPAWNED_UNIT), as the queue's bit 0 says; the
    // game's popup is the world's (POPUP_FORM); a date of a turn has the
    // queue's year; a new citizen is the queue's value, which only the
    // citizen's set-up's stub gets.
    t.game("city_order_cost", g(0, rl(&["ret"])).this().game());
    t.game("player_improvement_cost", g(2, rl(&["ret 8"])).this().game());
    t.game("player_unit_cost", g(2, rl(&["ret 8"])).this().game());
    t.game("city_confirm_production_switch", g(2, rl(&["ret 8"])).this().game());
    t.game("city_add_or_remove_tile_yield", g(2, rl(&["ret 8"])).this().game());
    t.game("city_tile_in_area", g(1, rl(&["ret 4"])).this().game());
}

fn game_stubs_0_3(t: &mut Tables) {
    t.game("city_recompute_food_and_yields", g(0, rl(&["ret"])).this().game());
    t.game("city_update_food_consumption", g(0, rl(&["ret"])).this().game());
    t.game("player_remove_unit_strategies", g(2, rl(&["ret 8"])).this().game());
    t.game("player_add_unit_strategies", g(2, rl(&["ret 8"])).this().game());
    t.game("main_screen_wonder_started", g(2, rl(&["ret 8"])).this().game());
    t.game("city_form_refresh", g(0, rl(&["ret"])).this().game());
    t.game("main_screen_confirm_population_unit", g(2, rl(&["ret 8"])).this().game());
    // The game's spawn (0x00575900) makes no unit of no type (-1), and none
    // with its unit list full (8192 units) or where another player's unit
    // stands on the tile, unless told to (its sixth argument), which none of
    // the stub's callers' worlds have: else it makes one, here the world's.
    // The queue's result is taken all the same, so that the calls after it
    // get the results they had.
    t.game("player_spawn_unit", g(8, cat(&[&RESULT, &l(&["cmp dword ptr [esp+4], -1", "mov eax, 0", "je 5f"]),
        &world_object(SPAWNED_UNIT), &l(&["test eax, eax", "jz 5f", "mov edx, dword ptr [ecx+0x1c]",
        "mov dword ptr [eax+0x34], edx", "mov edx, dword ptr [esp+4]", "mov dword ptr [eax+0x40], edx",
        "mov edx, dword ptr [esp+8]", "mov dword ptr [eax+0x24], edx", "mov edx, dword ptr [esp+12]",
        "mov dword ptr [eax+0x28], edx", "5:", "ret 32"])])).this().game());
    t.game("city_unit_experience", g(1, rl(&["ret 4"])).this().game());
    // A unit deleted through its list item (its slot 0, 0x1c into it), whose own test is unit_delete's.
    t.game("unit_delete", g(1, rl(&["ret 4"])).this().game());
    // The city screen after its city drafted, which the draft calls where the screen is shown.
    t.game("city_form_after_draft", g(0, rl(&["ret"])).this().game());
    // Its flag of a king lost in regicide is read as a byte (the despawn
    // sets al alone). A player's elimination (civ3/game/player_end.cpp),
    // whose game's players a razed or taken city's landmasses are recomputed
    // over next (city_raze.cpp, city_capture.cpp), the one thing of it its
    // callers read, decided as the function decides it (player_end.cpp:133-150):
    // never the barbarians'; a player already out of the game's players is
    // out (true) at once; where not forced (its third argument), one of a
    // city stays (false) outside a regicide game (the game's flags 0x1800),
    // and one of a unit whose type founds cities (worker actions bit 1),
    // or in a regicide game of a king (ability 0x1d), stays. A king in an
    // army is a unit of the army's owner itself, as units board only their
    // owner's (unit_moves.cpp's select_transport), so the scan of the
    // player's units finds it as the function's has_ability of the army
    // would. The rest end the player, out of the game's players (true), but
    // where an AI's new start may follow (player_end.cpp:199: not a person's,
    // a landmass given, not started again before, a game of new starts,
    // 0x80), which a free site of its landmass decides, as the queue's bit 0
    // says: out (true), or started again and still in (false).
    t.game("player_check_elimination", g(3, cat(&[&l(&["cmp dword ptr [ecx+0x1c], 0", "jne 1f", "xor eax, eax", "ret 12", "1:",
        "push edx", "mov edx, dword ptr [ecx+0x1c]", "and edx, 31", "bt dword ptr [{game}+0x68], edx", "pop edx", "jc 3f",
        "mov eax, 1", "ret 12", "3:", "cmp byte ptr [esp+12], 0", "jne 4f", "test dword ptr [{game}+0x24], 0x1800", "jnz 30f",
        "cmp dword ptr [ecx+0x194], 0", "jle 30f", "xor eax, eax", "ret 12",
        "30:", "push ebx", "push esi", "push edi", "mov esi, dword ptr [{unit_list}+4]", "test esi, esi", "jz 38f",
        "mov edi, dword ptr [{unit_list}+0x10]", "xor ebx, ebx",
        "31:", "cmp ebx, edi", "jg 38f", "mov eax, dword ptr [esi+ebx*8+4]", "test eax, eax", "jz 37f",
        "mov edx, dword ptr [eax+0x18]", "cmp edx, dword ptr [ecx+0x1c]", "jne 37f",
        "mov edx, dword ptr [eax+0x24]", "imul edx, edx, 0x138", "add edx, dword ptr [{scenario_unit_types}]",
        "test dword ptr [{game}+0x24], 0x1800", "jz 32f", "test dword ptr [edx+0x88], 0x20000000", "jnz 39f", "jmp 37f",
        "32:", "test dword ptr [edx+0xb0], 2", "jnz 39f",
        "37:", "inc ebx", "jmp 31b",
        "39:", "pop edi", "pop esi", "pop ebx", "xor eax, eax", "ret 12",
        "38:", "pop edi", "pop esi", "pop ebx", "4:"]),
        &RESULT, &l(&["push edx", "mov edx, dword ptr [ecx+0x1c]", "and edx, 31", "bt dword ptr [{game}+0x64], edx", "pop edx",
        "jc 5f", "cmp dword ptr [esp+4], -1", "je 5f", "test dword ptr [ecx+0x40], 2", "jnz 5f",
        "test dword ptr [{game}+0x24], 0x80", "jz 5f", "test eax, 1", "jz 6f",
        "5:", "push edx", "mov edx, dword ptr [ecx+0x1c]", "and edx, 31", "btr dword ptr [{game}+0x68], edx", "pop edx",
        "mov eax, 1", "ret 12", "6:", "xor eax, eax", "ret 12"])])).this().game().bytes(&[2]));
    t.game("unit_check_rebase_target", g(2, rl(&["ret 8"])).this().game());
    // What a tile that changes hands calls of what is on it, the trade
    // network's recomputations after the borders change, and the path search
    // that the bounce of trespassers asks a cost of (which it leaves alone).
    t.game("colony_remove", g(1, rl(&["ret 4"])).this().game());
    t.game("player_capture_camp", g(2, rl(&["ret 8"])).this().game());
    t.game("airfield_transfer", g(1, rl(&["ret 4"])).this().game());
    t.game("airfield_remove", g(1, rl(&["ret 4"])).this().game());
    t.game("radar_tower_remove", g(0, rl(&["ret"])).this().game());
    t.game("outpost_remove", g(0, rl(&["ret"])).this().game());
    t.game("trade_net_recompute_player_connections", g(4, rl(&["ret 16"])).this().game());
    // Its quiet flag is read as a byte (trade_net.cpp's recompute_resources): a tech's unlock passes on its own,
    // which the Great Library pushes from a register whose upper bytes are whatever the code left there.
    t.game("trade_net_recompute_resources", g(1, rl(&["ret 4"])).this().game().bytes(&[0]));
    // The path's direction, and its length into the pointer where there is
    // one (the game's always writes it), the next result. None to its own
    // place, length 0, as the game's search answers at once
    // (civ3/game/path_search.cpp); none to a goal off the map (-1, a unit's
    // go-to cleared, which a group's go-to searches after its leader leaves
    // it), length -1: the search's frontier holds only the map's tiles, so
    // that it never reaches one off it. (The game's reads the goal's step
    // before its array, which the rewrite takes as never reached: docs/re/departures.md,
    // "A path to a goal outside the steps".)
    t.game("trade_net_set_unit_path", g(8, cat(&[&l(&["xor eax, eax", "mov edx, dword ptr [esp+4]",
        "cmp edx, dword ptr [esp+12]", "jne 70f", "mov edx, dword ptr [esp+8]", "cmp edx, dword ptr [esp+16]", "je 74f", "70:",
        "or eax, -1", "cmp dword ptr [esp+12], 0", "jl 74f", "cmp dword ptr [esp+16], 0", "jl 74f"]), &RESULT,
        &l(&["push eax"]), &RESULT,
        &l(&["mov edx, dword ptr [esp+36]", "test edx, edx", "jz 72f", "mov dword ptr [edx], eax", "72:", "pop eax",
        "ret 32", "74:", "mov edx, dword ptr [esp+32]", "test edx, edx", "jz 73f", "mov dword ptr [edx], eax", "73:",
        "xor eax, eax", "ret 32"])])).this().game());
    // What the commands call (civ3/game/unit_commands.cpp) that works on the
    // rest of the game: the type a city upgrades a unit to and its telepad,
    // the worker jobs (#181) and a unit's road to a tile, and the map's tests
    // of a colony's and a city's place and of fresh water.
    // The type a city upgrades a unit's type to (or none, -1): the same for
    // the same city and type at each call, as the game's is, so that a
    // check that allowed an upgrade and the upgrade agree; the queue's
    // result is taken all the same.
    t.game("city_upgrade_type", g(1, rl(&["mov eax, ecx", "xor eax, dword ptr [esp+4]", "imul eax, eax, 0x9E3779B1",
        "shr eax, 8", "test al, 3", "jnz 1f", "or eax, -1", "ret 4", "1:", "push edx", "push ecx", "xor edx, edx",
        "mov ecx, dword ptr [{scenario_unit_type_count}]", "test ecx, ecx", "jle 2f", "div ecx", "mov eax, edx",
        "jmp 3f", "2:", "or eax, -1", "3:", "pop ecx", "pop edx", "ret 4"])).this().game());
    t.game("city_can_teleport", g(1, rl(&["ret 4"])).this().game());
    t.game("player_can_do_worker_job", g(4, rl(&["ret 16"])).this().game());
    t.game("player_has_resources_for_job", g(3, rl(&["ret 12"])).this().game());
    t.game("unit_can_build_railroad_at", g(2, rl(&["ret 8"])).this().game());
    t.game("map_colony_blocked", g(3, rl(&["ret 12"])).this().game());
    t.game("map_city_site_blocked", g(4, rl(&["ret 16"])).this().game());
    t.game("map_near_fresh_water", g(3, rl(&["ret 12"])).this().game());
    // What the moves call (civ3/game/unit_move.cpp) that works on the rest
    // of the game: a transport left, passengers set down, a unit added to an
    // army, the network game's messages and battle, the main screen's
    // redraw and look-up, a declaration of war, a leader's gender and title,
    // a city taken, a flag's unit spawned, a race's player, a palace's
    // upgrade and the radar tower's and outpost's removal.
    // Off its transport, as the game's: a transport's passengers set down
    // one by one until none is left to (unit_disembark_passengers).
    t.game("unit_disembark", g(2, cat(&[&l(&["mov dword ptr [ecx+0x60], -1"]), &RESULT,
        &l(&["ret 8"])])).this().game());
    t.game("unit_disembark_passengers", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_add_to_army", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_send_leave_group", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_send_war", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_id_list_append", g(1, rl(&["push edx", &format!("mov edx, dword ptr [{APPEND_ROOM:#x}]"), "test edx, edx",
        "jz 79f", &format!("cmp edx, dword ptr [{:#x}]", APPEND_ROOM + 4), "jae 79f", "lea eax, [edx+0x10]",
        &format!("mov dword ptr [{APPEND_ROOM:#x}], eax"), &format!("mov eax, dword ptr [{:#x}]", APPEND_ROOM + 8),
        "mov dword ptr [edx], eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [edx+4], eax", "mov dword ptr [edx+8], 0",
        "mov eax, dword ptr [ecx+0xc]", "mov dword ptr [edx+0xc], eax", "test eax, eax", "jz 77f", "mov dword ptr [eax+8], edx",
        "jmp 78f", "77:", "mov dword ptr [ecx+8], edx", "78:", "mov dword ptr [ecx+0xc], edx", "mov eax, dword ptr [ecx+4]",
        "inc eax", "mov dword ptr [ecx+4], eax", "79:", "pop edx", "ret 4"])).this().game());
    t.game("mp_send_attack", g(4, rl(&["ret 16"])).this().game());
}

/// Code that answers 0 (eax) for a site of [esp+4] and [esp+8] with a city within two tiles of it, in a world's map
/// (marks::tutorial::MAP_WORLD_AT), and returns then: the tiles of map::neighbor_offset's rings 0 to 2 (dx and dy of
/// |dx| + |dy| up to 4, x + y even), each wrapped where the map wraps (map::wrap_x and wrap_y: once, by the width or
/// the height) and skipped off the map, at the map's index of it (ai_city_sites.cpp's index_of, its tile or the dummy
/// past the tiles, map::tile).
fn site_city() -> Vec<String> {
    l(&[&format!("cmp dword ptr [{:#x}], {:#x}", tutorial::MAP_WORLD_AT, tutorial::MAP_WORLD), "jne 83f",
        "push ebx", "push esi", "push edi", "push ebp", "push ecx", "push edx", "mov esi, -4", "71:", "mov edi, -4", "72:",
        "mov ebx, edi", "test ebx, ebx", "jge 84f", "neg ebx", "84:", "mov ebp, esi", "test ebp, ebp", "jge 85f", "neg ebp",
        "85:", "add ebx, ebp", "cmp ebx, 4",
        "jg 74f", "mov ebx, edi", "add ebx, esi", "test ebx, 1", "jnz 74f",
        "mov ebx, dword ptr [esp+28]", "add ebx, edi", "test dword ptr [{map}+0x1f0], 1", "jz 75f", "test ebx, ebx", "jge 76f",
        "add ebx, dword ptr [{map}+0x168]", "jmp 75f", "76:", "cmp ebx, dword ptr [{map}+0x168]", "jl 75f",
        "sub ebx, dword ptr [{map}+0x168]", "75:",
        "mov ebp, dword ptr [esp+32]", "add ebp, esi", "test dword ptr [{map}+0x1f0], 2", "jz 77f", "test ebp, ebp", "jge 78f",
        "add ebp, dword ptr [{map}+0x154]", "jmp 77f", "78:", "cmp ebp, dword ptr [{map}+0x154]", "jl 77f",
        "sub ebp, dword ptr [{map}+0x154]", "77:",
        "test ebx, ebx", "jl 74f", "cmp ebx, dword ptr [{map}+0x168]", "jge 74f", "test ebp, ebp", "jl 74f",
        "cmp ebp, dword ptr [{map}+0x154]", "jge 74f",
        "mov ecx, dword ptr [{map}+0x168]", "sar ecx, 1", "imul ecx, ebp", "and ebx, 0xffff", "shr ebx, 1", "add ecx, ebx",
        "and ecx, 0xffff", "mov edx, dword ptr [{map}+0x148]", "test edx, edx", "jz 79f", "movzx ebx, word ptr [{map}+0x40]",
        "cmp ecx, ebx", "jge 79f", "mov ecx, dword ptr [edx+ecx*4]", "jmp 80f", "79:", "mov ecx, {dummy_tile}", "80:",
        "cmp word ptr [ecx+0x1a], -1", "jne 81f",
        "74:", "inc edi", "cmp edi, 4", "jle 72b", "inc esi", "cmp esi, 4", "jle 71b", "jmp 82f",
        "81:", "xor eax, eax", "pop edx", "pop ecx", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 20",
        "82:", "pop edx", "pop ecx", "pop ebp", "pop edi", "pop esi", "pop ebx", "83:"])
}

fn game_stubs_0_4(t: &mut Tables) {
    t.game("mp_fight", g(1, rl(&["ret 4"])).this().game());
    t.game("main_screen_redraw_explored_tile", g(2, rl(&["ret 8"])).this().game());
    t.game("main_screen_unit_on_screen", g(3, rl(&["ret 12"])).this().game());
    t.game("player_declare_war", g(2, rl(&["ret 8"])).this().game());
    t.game("player_leader_gender", g(0, rl(&["ret"])).this().game());
    t.game("government_leader_title", g(2, rl(&["ret 8"])).this().game());
    // The player whose race the civilization is, by the result: one of the
    // 32, or -1 for none, as the game's search of the players gives; in the
    // scenario map's world (marks::map_scenario::RACE_SEARCH_AT), whose players and
    // civilizations in play are the game's, the search itself: the first of
    // the players up to the game's last (0x144) whose race is the
    // civilization's id.
    t.game("race_player", g(0, cat(&[&l(&[&format!("cmp dword ptr [{:#x}], {:#x}", map_scenario::RACE_SEARCH_AT,
        map_scenario::RACE_SEARCH_MARK), "je 80f"]), &RESULT, &l(&["push edx", "xor edx, edx", "mov ecx, 33",
        "div ecx", "lea eax, [edx-1]", "pop edx", "ret", "80:", "push esi", "xor eax, eax", "mov edx, {players_race}",
        "81:", "cmp eax, dword ptr [{game}+0x144]", "jg 82f", &format!("mov esi, dword ptr [ecx+{:#x}]",
        map_scenario::RACE_ID), "cmp dword ptr [edx], esi", "je 83f", "82:", &format!("add edx, {:#x}",
        map_scenario::PLAYER_SIZE), "inc eax", "cmp eax, 32", "jl 81b", "or eax, -1", "83:", "pop esi",
        "ret"])])).this().game());
    t.game("palace_earn_upgrade", g(1, rl(&["ret 4"])).this().game());
    t.game("map_remove_radar_tower", g(2, rl(&["ret 8"])).this().game());
    t.game("map_remove_outpost", g(2, rl(&["ret 8"])).this().game());
    // What units' finds call (civ3/game/unit_finds.cpp): the main screen's
    // drawing of a tile and its hut message (cdecl, of 6 to 8 arguments,
    // of which the log keeps the first 6, which every call has), the map's
    // resource counts, the game's test of a city's site, the unit a hut
    // gives and a tech's depth, the network game's messages of a city and of a capture, the
    // map's direction between places, a city's new people and an
    // animation's art.
    t.game("main_screen_draw_tile", g(4, rl(&["ret 16"])).this().game());
    t.game("main_screen_hut_message", g(6, rl(&["ret"])).game());
    t.game("map_resource_count", g(1, rl(&["ret 4"])).this().game());
    t.game("map_set_resource_count", g(2, rl(&["ret 8"])).this().game());
    // A site's value, and its counts written to its record (the fifth argument) where a world gives them
    // (marks::tutorial::SITE_COUNTS); 0 where a city is within two tiles of the site, as the function's first look
    // around it gives (civ3/game/ai_city_sites.cpp's city_site_value: the 25 tiles of rings 0 to 2, each place
    // wrapped by the map's flags, those off the map skipped, a city by the tile's get_city, its +0x1a).
    t.game("game_city_site_value", g(5, cat(&[&RESULT, &site_city(), &l(&["push esi", "push edi", "push ecx",
        &format!("mov esi, dword ptr [{:#x}]", tutorial::SITE_COUNTS), "test esi, esi", "jz 9f",
        "mov edi, dword ptr [esp+32]", "test edi, edi", "jz 9f", "mov ecx, 11", "cld", "rep movsd", "9:", "pop ecx",
        "pop edi", "pop esi", "ret 20"])])).this().game());
    t.game("player_tech_chain_depth", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_city", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_city_owner", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_city_name", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_capture", g(2, rl(&["ret 8"])).this().game());
    // A pillage's message to the network game's others (unit_finds.cpp's destroy_tile_improvements), the session's.
    t.game("mp_send_pillage", g(5, rl(&["ret 20"])).this().game());
    // The original writes ECX from the stack at 0x004066f4 (map wraps X)
    // or 0x00406728 (no X wrap) before its first read. Only dx and dy
    // are inputs; logging a caller's stale ECX gives a different answer.
    t.game("map_direction", g(2, rl(&["ret 8"])).game());
    // What the workers' jobs call (worker_jobs.cpp): the worker's animations,
    // the tile's bonuses of a mine and a road, the trade net's link of a tile
    // to a city, the makers of an airbase (its trade
    // net's flag a byte), a radar tower and an outpost, and their objects'
    // constructors, which return the object, and placements.
    // A worker's animation for its job (0x004068e0): its kind (the job's by the function's table, 1 past 12),
    // unchanged where it is the unit's already (+0x2a0); else, but while the unit moves (+0x24d), the kind set and its
    // first frame drawn from rand.
    t.game("unit_set_worker_animation", g(2, cat(&[&l(&["mov edx, dword ptr [esp+8]", "mov eax, 1", "cmp edx, 12", "ja 9f",
        "mov eax, 0xe", "test edx, edx", "je 9f", "mov eax, 0xf", "cmp edx, 1", "je 9f", "cmp edx, 8", "je 9f",
        "mov eax, 0xb", "cmp edx, 2", "je 9f", "cmp edx, 12", "je 9f", "mov eax, 0xd", "cmp edx, 3", "je 9f", "cmp edx, 4",
        "je 9f", "mov eax, 0x12", "cmp edx, 5", "je 9f", "mov eax, 0x11", "cmp edx, 6", "je 9f", "mov eax, 0x10", "cmp edx, 7",
        "je 9f", "mov eax, 1", "9:", "mov edx, dword ptr [esp+4]", "cmp dword ptr [edx+0x2a0], eax", "je 8f",
        "cmp byte ptr [edx+0x24d], 0", "jne 8f", "mov dword ptr [edx+0x2a0], eax"]), &rand_draw(), &l(&["8:", "ret 8"])])).this().game());
    t.game("unit_clear_worker_animation", g(1, rl(&["ret 4"])).this().game());
    t.game("tile_mining_bonus", g(0, rl(&["ret"])).this().game());
    t.game("tile_road_bonus", g(0, rl(&["ret"])).this().game());
    t.game("trade_net_tile_connected", g(3, rl(&["ret 12"])).this().game());
    t.game("player_add_airbase", g(4, rl(&["ret 16"])).this().game().bytes(&[3]));
    t.game("player_add_radar_tower", g(3, rl(&["ret 12"])).this().game());
    t.game("player_add_outpost", g(3, rl(&["ret 12"])).this().game());
    // The constructors give the object its class's vtable, as the game's do, which the save's
    // body (civ3/game/save_body.cpp) reads its record through.
    t.game("airfield_construct", g(0, l(&["mov dword ptr [ecx], {airfield_vtable}", "mov eax, ecx", "ret"])).this().game());
    t.game("radar_tower_construct", g(0, l(&["mov dword ptr [ecx], {radar_tower_vtable}", "mov eax, ecx", "ret"])).this().game());
    t.game("outpost_construct", g(0, l(&["mov dword ptr [ecx], {outpost_vtable}", "mov eax, ecx", "ret"])).this().game());
    t.game("airfield_place", g(5, rl(&["ret 20"])).this().game().bytes(&[4]));
    t.game("radar_tower_place", g(4, rl(&["ret 16"])).this().game());
}

fn game_stubs_0_5(t: &mut Tables) {
    t.game("outpost_place", g(4, rl(&["ret 16"])).this().game());
    // What the transport and air missions call (unit_air.cpp): the main
    // screen's watch of a unit, a city's improvements and air defence, the
    // path finder's reach, the animations, a vector's range error and the
    // network game's messages.
    t.game("main_screen_watches_unit_at", g(3, rl(&["ret 12"])).this().game());
    t.game("city_has_improvements", g(0, rl(&["ret"])).this().game());
    t.game("city_air_defence", g(0, rl(&["ret"])).this().game());
    t.game("path_finder_in_range", g(5, rl(&["ret 20"])).this().game());
    t.game("unit_animate_air_combat", g(4, rl(&["ret 16"])).this().game().bytes(&[3]));
    t.game("unit_animate_interception", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_animate_strike", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_animate_air_drop", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_animate_paradrop", g(2, rl(&["ret 8"])).this().game());
    // The vector's range error, which throws an out_of_range that the game
    // never catches: the stub ends the state.
    t.game("vector_out_of_range", g(0, ends_state()).this().game());
    // 0x00473f80 copies arguments 4 and 8 into byte fields of its packet.
    t.game("mp_send_unit_action", g(9, rl(&["ret 36"])).this().game().bytes(&[3, 7]));
    t.game("mp_send_rebase", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_send_interception", g(4, rl(&["ret 16"])).this().game());
    t.game("mp_send_unit_moved", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_unit_busy", g(1, rl(&["ret 4"])).this().game());
    // What the unit's life calls (unit_life.cpp): the animator's drop and
    // forgetting of a unit, its art's release, the network game's check and
    // forgetting of a unit, the player's loss of a unit type and golden age,
    // and a city's need of an improvement to grow and count of healing
    // buildings.
    t.game("animator_drop_unit", g(1, rl(&["ret 4"])).this().game());
    t.game("animator_forget_unit", g(1, rl(&["ret 4"])).this().game());
    t.game("unit_animation_release", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_holds_unit", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_forget_unit", g(1, rl(&["ret 4"])).this().game());
    t.game("player_unit_type_lost", g(2, rl(&["ret 8"])).this().game());
    t.game("player_set_science_age", g(1, rl(&["ret 4"])).this().game());
    // The improvement a city needs to grow is none for every city below the size of its level's
    // (city_queries.cpp, requires_improvement_to_grow), most of a game's: none for an odd result.
    t.game("city_requires_improvement_to_grow", g(0, rl(&["test al, 1", "jz 5f", "or eax, -1", "5:", "ret"])).this().game());
    t.game("city_count_improvements_with_flag", g(1, rl(&["ret 4"])).this().game());
    // What the founding of a city calls (city_founding.cpp): the map view's
    // refresh of the tiles around a place and the trade net's news of a city.
    t.game("map_view_refresh", g(3, rl(&["ret 12"])).this().game());
    t.game("trade_net_add_city", g(1, rl(&["ret 4"])).this().game());
    // What the taking of a city calls (city_capture.cpp): its new order,
    // which works on its owner's orders, corruption and the rest of a city's
    // turn (city_production.cpp, whose own tests have it), a raid's sound,
    // the city's order (its own type and id, into the pointers it is given
    // where they are not null, as the game's gives them), its specialists put
    // back to work, the city on the screen, its CTPG's constructor, the
    // players' landmasses recomputed and the network's forgetting of a city.
    t.game("play_city_sound", g(1, rl(&["ret"])).game());
    // A city's order into the two pointers, where given: its type and its id, all
    // that the function does but leave the second pointer in eax, which no caller
    // reads (civ3/game/city_orders.cpp).
    t.game("city_get_order", g(2, rl(&["mov eax, dword ptr [esp+4]", "test eax, eax", "jz 2f",
        "mov edx, dword ptr [ecx+0x50]", "mov dword ptr [eax], edx", "2:", "mov eax, dword ptr [esp+8]",
        "test eax, eax", "jz 3f", "mov edx, dword ptr [ecx+0x4c]", "mov dword ptr [eax], edx", "3:",
        "ret 8"])).this().game());
    t.game("city_reset_specialists", g(2, rl(&["ret 8"])).this().game());
    t.game("city_zoom_to", g(1, rl(&["ret 4"])).this().game());
    t.game("city_ctpg_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game());
}

fn game_stubs_0_6(t: &mut Tables) {
    t.game("player_recompute_landmasses", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_forget_city", g(1, rl(&["ret 4"])).this().game());
    // What a player's end calls (player_end.cpp): the end of its deals with
    // another and of others' deals against it, the game's end, the network
    // layer's close, the message of a player destroyed and the network's drop
    // of a player.
    t.game("player_cancel_deals", g(2, rl(&["ret 8"])).this().game());
    t.game("player_cancel_pact", g(4, rl(&["ret 16"])).this().game());
    // And what the deals call (civ3/game/diplomacy_deals.cpp): a trade route
    // between two players and the network's message of a treaty. The contact
    // runs: negotiate_with reads the contact it makes; and peace.
    // The trade route's (diplomacy_deals.cpp's trade_route_to): one answer for
    // the same players and route_war in a state, whoever asks (route_bits),
    // which player_can_import_from's stub takes for its route too. The advisors
    // ask it again of the same players as they draw (advisor_foreign.cpp,
    // advisor_trade.cpp).
    t.game("player_trade_route_to", g(2, cat(&[&RESULT, &l(&["push ebx", "push esi", "push edi", "push edx",
        "mov edi, dword ptr [ecx+0x1c]", "and edi, 31", "mov esi, dword ptr [esp+20]", "and esi, 31"]),
        &route_bits("[esp+24]"), &l(&["mov eax, 1", "jmp 90f", "80:", "xor eax, eax", "90:", "pop edx", "pop edi",
        "pop esi", "pop ebx", "ret 8"])])).this().game());
    t.game("mp_send_diplomacy", g(4, rl(&["ret 16"])).this().game());
    // What contact, war and peace call (diplomacy_war.cpp): an AI's cities'
    // rush_unit (the slot 0x48, called directly).
    t.game("player_cities_rush_unit", g(0, rl(&["ret"])).this().game());
    t.game("game_end", g(2, rl(&["ret"])).game());
    t.game("mp_close", g(0, rl(&["ret"])).game());
    t.game("main_screen_civ_destroyed", g(2, rl(&["ret 8"])).this().game());
    t.game("mp_drop_player", g(1, rl(&["ret 4"])).this().game());
    t.game("mp_send_unit", g(2, rl(&["ret 8"])).this().game());
    t.game("city_next_in_queue", g(0, rl(&["ret"])).this().game());
    t.game("advisor_close", g(0, rl(&["ret"])).game());
    t.game("main_screen_redraw_tile", g(2, rl(&["ret 8"])).this().game());
    t.game("main_screen_extend_dirty", g(2, rl(&["ret 8"])).this().game());
    t.game("unit_update_sight", g(3, rl(&["ret 12"])).this().game());
    t.game("window_refresh", g(0, rl(&["ret"])).this().game());
    t.game("city_show_production_done", g(2, rl(&["ret 8"])).this().game());
    t.game("game_wonder_built", g(1, rl(&["ret 4"])).this().game());
    t.game("building_civilopedia_kind", g(1, rl(&["ret"])).game());
    // The link of a record of a kind: where a world marks its Civilopedia (marks::civilopedia), its table's,
    // as the function reads it.
    // The entry of a key: one of the Civilopedia's (its count at 0x9070), as its callers' keys, the concepts'
    // that the game names (ui/city_form_units.cpp:436, ui/advisor_espionage.cpp:624), each have one where the
    // Civilopedia's file lists them, as the install's does; where one does not, the original reads the pointer
    // before the entries (city_form_units.cpp's entries()[-1]).
    t.game("civilopedia_find_key", g(1, rl(&["push ecx", "push edx", "mov ecx, dword ptr [ecx+0x9070]", "test ecx, ecx",
        "jle 4f", "xor edx, edx", "div ecx", "mov eax, edx", "jmp 5f", "4:", "mov eax, -1", "5:", "pop edx", "pop ecx",
        "ret 4"])).this().game());
    // The foreign advisor's base class and what it shows.
    t.game("advisor_mouse_move", g(2, rl(&["ret 8"])).this().game());
    t.game("advisor_click", g(2, rl(&["ret 8"])).this().game());
    t.game("advisor_draw", g(0, rl(&["ret"])).this().game());
    t.game("advisor_poll", g(0, rl(&["ret"])).this().game());
    t.game("advisors_hover_tabs", g(2, rl(&["ret 8"])).this().game());
    t.game("player_text_color", g(0, rl(&["ret"])).this().game());
    t.game("text_spread", g(4, rl(&["ret"])).game());
    t.game("deal_item_text", g(4, rl(&["ret 16"])).this().game());
    t.game("foreign_advisor_destruct", g(0, rl(&["ret"])).this().game());
    t.game("text_param_link", g(3, rl(&["ret"])).game());
    // The popup's constructor, which gives its name lists at 0x13e8 and
    // 0x1418 their vbtable, which the inline destructors read: a table in
    // the first list's cursor fields (0x13f0), which they leave alone, whose
    // base is at 0x24, as name_list_vbtable's, and both lists empty (their
    // counts at 0x10); and its list of choices at 0x1468 the class's five
    // (marks::ui::CHOICES_VBTABLES), which the inline destructors read too, in
    // slots of the tester's.
    // Its vtable a table whose slot 0x170, which the text's setters call
    // (popup_set_text_key and popup_form_set_text, or their code inlined),
    // is a callback.
    // A popup's check boxes' bits (popup_setters.cpp), of a popup that
    // popup_construct's stub made, which holds none: the boxes the person
    // checked, and their setting, which the call log has.
    t.game("popup_checked", g(0, rl(&["ret"])).this().game());
    t.game("popup_set_checked", g(1, rl(&["ret 4"])).this().game());
    t.game("popup_construct", g(0, cat(&[&l(&[&format!("mov dword ptr [{POPUP_ANCHOR:#x}], ecx"),
        &format!("mov dword ptr [ecx], {SLOT_POPUP_VTABLE:#x}"),
        // Its title's cell none (the constructor's parent, 0x5c8: popup.cpp), which popup_set_title frees
        // before it sets its copy.
        "mov dword ptr [ecx+0x5c8], 0",
        &format!("mov dword ptr [{:#x}], offset C_popup_text", SLOT_POPUP_VTABLE + 0x170),
        "push dword ptr [{object_arena}]", "pop dword ptr [ecx+0x1418+0x2c]", "push dword ptr [{object_arena}]",
        "pop dword ptr [ecx+0x13e8+0x2c]", "push edx", "lea edx, [ecx+0x13f0]", "mov dword ptr [edx+4], 0x24",
        "mov dword ptr [ecx+0x13ec], edx", "mov dword ptr [ecx+0x141c], edx", "mov dword ptr [ecx+0x13f0], 0",
        "mov dword ptr [ecx+0x1420], 0", "mov dword ptr [ecx+0x13f8], 0", "mov dword ptr [ecx+0x1428], 0",
        &format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0")]), &popup_vbtables(), &l(&["pop edx",
        &format!("mov eax, dword ptr [{POPUP_ANCHOR:#x}]"), "ret"])])).this().game().callbacks(&["popup_text"]));
    t.game("form_construct", g(0, rl(&["ret"])).this().game());
    // The last steps of a popup's destructor, inlined or called, which drop
    // it as POPUP_ANCHOR.
    t.game("form_destruct", g(0, cat(&[&DROP_POPUP, &RESULT, &l(&["ret"])])).this().game());
    t.game("popup_destruct", g(0, cat(&[&DROP_POPUP, &RESULT, &l(&["ret"])])).this().game());
    // The popup form's getter (0x004a6790 / 0x0049fc50) is `mov eax,
    // 0x009d9d48; ret`: how many times code asks it changes nothing the
    // game reads, so its calls are not logged (the main menu's network game
    // asks it again for the form it holds).
    t.game("get_popup_form", g(0, cat(&[&world_object(POPUP_FORM), &l(&["ret"])])).game().unrecorded());
    t.game("player_civ_adjective", g(0, player_name(0, 'A', 0)).this().game());
    t.game("player_civ_noun", g(0, player_name(1, 'N', 0)).this().game());
    t.game("main_gui_show_notice", g(2, rl(&["ret 8"])).this().game());
    // A citizen's index into the dword its argument points to, as the list's
    // add gives it, and the citizen: one of the tester's own (CITIZEN), which
    // its init sets up, or none, now and then, where the list cannot grow.
    t.game("citizen_list_add", g(1, rl(&["mov ecx, dword ptr [esp+4]", "mov edx, eax", "and edx, 7",
        "mov dword ptr [ecx], edx", "and eax, 0x38", "cmp eax, 0x38", "mov eax, 0", "je 5f",
        &format!("mov eax, {CITIZEN:#x}"), "5:", "ret 4"])).this().game());
    t.game("text_reader_base_destruct", g(0, rl(&["mov dword ptr [ecx+0x214], 0", "mov dword ptr [ecx+0x218], 0", "ret"]))
        .this().game());
    t.game("spaceship_screen_update", g(1, rl(&["ret 4"])).this().game());
}

pub(crate) fn game_stubs_0(t: &mut Tables) {
    game_stubs_0_0(t);
    game_stubs_0_1(t);
    game_stubs_0_2(t);
    game_stubs_0_3(t);
    game_stubs_0_4(t);
    game_stubs_0_5(t);
    game_stubs_0_6(t);
}
