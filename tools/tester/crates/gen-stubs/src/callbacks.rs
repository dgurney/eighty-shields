//! Guest functions that arguments and globals point to (callback:<name>), by
//! calling convention: they return the next result. compare(a, b) is a comparator (qsort's)
//! that orders elements by their first byte, unsigned, so that sorted, reversed and equal
//! elements behave as with a real one.

use crate::consts::*;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;
use civ3_gen::harness::SLOT_POPUP_CHOICES;

fn callbacks_0(t: &mut Tables) {
    // Guest functions that arguments and globals point to (callback:<name>), by
    // calling convention: they return the next result. compare(a, b) is a
    // comparator (qsort's) that orders elements by their first byte, unsigned,
    // so that sorted, reversed and equal elements behave as with a real one.
    t.callback("cdecl0", g(0, rl(&["ret"])));
    t.callback("cdecl1", g(1, rl(&["ret"])));
    t.callback("cdecl2", g(2, rl(&["ret"])));
    t.callback("stdcall0", g(0, rl(&["ret"])));
    t.callback("stdcall1", g(1, rl(&["ret 4"])));
    t.callback("stdcall3", g(3, rl(&["ret 12"])));
    t.callback("stdcall4", g(4, rl(&["ret 16"])));
    t.callback("thiscall0", g(0, rl(&["ret"])).this());
    t.callback("civilization_name", g(0, l(&["lea eax, [ecx+0x9c]", "ret"])).this().unrecorded());
    // A RACE record's other name getters (biq::Civilization's slots 8, 0x10, 0x14 and 0x18): its
    // adjective, leader's name and title and noun.
    t.callback("civilization_adjective", g(0, l(&["lea eax, [ecx+0x74]", "ret"])).this().unrecorded());
    t.callback("civilization_leader_name", g(0, l(&["lea eax, [ecx+0x1c]", "ret"])).this().unrecorded());
    t.callback("civilization_leader_title", g(0, l(&["lea eax, [ecx+0x3c]", "ret"])).this().unrecorded());
    t.callback("civilization_noun", g(0, l(&["lea eax, [ecx+0xc4]", "ret"])).this().unrecorded());
    t.callback("thiscall1", g(1, rl(&["ret 4"])).this());
    t.callback("thiscall2", g(2, rl(&["ret 8"])).this());
    // A unit type's art's INI's reader (its slot 8), which returns 0 at its one return (0x0040580f), and an
    // AMB sound's load (its slot 0xc4), which succeeds or fails (civ3/engine/unit_art.cpp, animation.cpp).
    // The reader's FLCs by kind are its own sounds' paths here (0x188 on), which its constructor leaves
    // null: an art whose kinds have no FLC each, as the reader adds a null one for a kind without its file.
    t.callback("art_read_ini", g(2, l(&["lea eax, [ecx+0x188]", "mov dword ptr [ecx+0x13c], eax", "xor eax, eax", "ret 8"])).this());
    t.callback("sound_amb_load", g(2, rl(&["ret 8"])).this());
    // A WAV sound's open (its slot 0x90, sound_wave_open), which the art's INI's reader tests for 0 only.
    t.callback("sound_wave_open", g(2, rl(&["ret 8"])).this());
    // A WAV sound's type (its slot 0x78): 1, which sound_wave_construct gives it, and which the mixer's
    // add reads before it sets the sound's volume (its slot 0x40, a thiscall1).
    t.callback("sound_wave_type", g(0, l(&["mov eax, 1", "ret"])).this());
    // An AMB sound's type (its slot 0x78): 5, which sound_amb_construct gives it.
    t.callback("sound_amb_type", g(0, l(&["mov eax, 5", "ret"])).this());
    // Whether a sound plays (its slot 0x5c), which the animations' steps test whole.
    t.callback("sound_playing", g(0, rl(&["ret"])).this());
    // Whether a sound's file is loaded (its slot 0x60), which the palace view's hover tests whole.
    t.callback("sound_loaded", g(0, rl(&["ret"])).this());
    // A unit's is_enemy_of_player (0x00466bb0), its flag by its low byte: the
    // method reads it as al, and the attacks pass what get_city left above it.
    // At war with every other player, or any answer.
    t.callback("unit_wartime_enemy", g(2, l(&["mov eax, [esp+4]", "cmp eax, [ecx+0x34]", "setne al", "movzx eax, al",
        "ret 8"])).this().bytes(&[1]));
    t.callback("unit_is_enemy_of_player", g(2, rl(&["ret 8"])).this().bytes(&[1]));
    // A unit's step (slot 0x4c, units::escorted_step): 0 to 4 or 10, of the
    // queue's low bits, mapped here rather than at the return, as the step
    // it makes (0) costs it moves (Unit::moves_used, in the road rate's
    // parts), at least a road's part, as units::step charges every step but
    // a railroad's, so that a turn's loop of steps ends as its moves run out.
    // (A nop splits the queue's lines, which tell answering() to map the
    // result at the return.)
    let mut step: Vec<String> = RESULT.iter().take(1).cloned().collect();
    step.push("nop".to_string());
    step.extend(RESULT.iter().skip(1).cloned());
    step.extend(l(&["and eax, 7", "cmp eax, 5", "jb 1f", "mov eax, 10", "je 1f", "mov eax, 1", "1:", "test eax, eax",
        "jnz 2f", "add dword ptr [ecx+0x50], 1", "2:", "ret 8"]));
    t.callback("unit_step", g(2, step).this());
    t.callback("thiscall3", g(3, rl(&["ret 12"])).this());
    t.callback("thiscall4", g(4, rl(&["ret 16"])).this());
    t.callback("thiscall5", g(5, rl(&["ret 20"])).this());
    t.callback("thiscall6", g(6, rl(&["ret 24"])).this());
    // A popup's text, its vtable's slot 0x170 (script, key, a, b, flags, c),
    // which the stubs of popup_set_text_key and popup_form_set_text call too:
    // the compiler inlines those wrappers in some places.
    // The lobby's prompts for a nick (civ3/ui/mp_lobby.cpp, 0x0047ef6d and 0x00483399): the popup's
    // text set (its slot 0x170), after which the player types into its field, which leaves the
    // name in entered_text as the popup closes: none to seven letters and spaces, every other one a
    // space and the last one too, by the result, so that the
    // prompts' loops, which ask again while it is empty, ask once or a few times.
    t.callback("mp_nick_typed", g(6, rl(&["push edi", &format!("mov edi, {:#x}", civ3_gen::harness::game_place(0x00cb8b38)),
        "and eax, 7", "1:", "test eax, eax", "jz 2f", "mov byte ptr [edi], 0x6e", "test eax, 1", "jz 3f",
        "mov byte ptr [edi], 0x20", "3:", "inc edi", "dec eax", "jmp 1b", "2:",
        "mov byte ptr [edi], 0", "pop edi", "ret 24"])).this());
    // A popup's text: the call log has it. The setup screen's Game Limits list (mp_session_command's
    // keys, 0x006855b8 for a host and 0x006855a4 else, 0x00491f92 and 0x00491fba) is its script's fifteen
    // limits, which popup_show's stub then answers among (their values 0 to 14, the switch at 0x00492311):
    // the choices kept as the shown popup's, on its first showing only, as the list comes back after each
    // limit until it is cancelled (0x00491e94), which the later showings' three choices answer sooner.
    let mut text = vec!["push edx".to_owned(), "mov edx, dword ptr [esp+12]".to_owned(),
        format!("cmp edx, {:#x}", civ3_gen::harness::game_place(0x006855b8)), "je 7f".to_owned(),
        format!("cmp edx, {:#x}", civ3_gen::harness::game_place(0x006855a4)), "jne 9f".to_owned(), "7:".to_owned(),
        format!("lea edx, [ecx+{POPUP_CHOICES_AT:#x}]"), format!("cmp edx, dword ptr [{POPUP_CHOICES_LIST:#x}]"), "je 9f".to_owned(),
        format!("mov dword ptr [{POPUP_CHOICES_LIST:#x}], edx"),
        format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 15")];
    for k in 0..15i64 {
        text.push(format!("mov dword ptr [{:#x}], {k}", SLOT_POPUP_CHOICES + 4 + 4 * k));
    }
    text.extend(["9:".to_owned(), "pop edx".to_owned(), "ret 24".to_owned()]);
    let text: Vec<&str> = text.iter().map(String::as_str).collect();
    t.callback("popup_text", g(6, rl(&text)).this());
    t.callback("thiscall7", g(7, rl(&["ret 28"])).this());
    t.callback("thiscall8", g(8, rl(&["ret 32"])).this());
    t.callback("thiscall10", g(0xa, rl(&["ret 40"])).this());
    // The jgl object's window handle and size (its slots 0x20, 0xa8 and
    // 0xac), and a jgl surface's colour key, width and height (its slots
    // 0xc0, 0xd8 and 0xdc).
    t.callback("jgl_hwnd", g(0, rl(&["ret"])).this());
    t.callback("jgl_width", g(0, rl(&["ret"])).this());
    t.callback("jgl_height", g(0, rl(&["ret"])).this());
    // Its IsRGB565 (slot 0xb4), graphsy's 0x1003bf10, as it is: `xor eax,eax;
    // ret`, as every jgl surface is RGB555 (jgl/include/jgl/surface.h,
    // SurfaceFormat; #378). It reads and writes nothing, so its calls are not
    // logged and take no result, and hand-written code that leaves them out
    // compares the same.
    t.callback("jgl_is_rgb565", g(0, l(&["xor eax, eax", "ret"])).this().unrecorded());
    // Its instance (slot 0x24), and the display set to a size, depth and
    // refresh rate, or kept at a size (slots 0x58, 0x5c and 0x60), which
    // WinMain asks for (civ3/game/win_main.cpp).
    t.callback("jgl_instance", g(0, rl(&["ret"])).this());
    t.callback("jgl_set_mode2", g(2, rl(&["ret 8"])).this());
    t.callback("jgl_set_mode3", g(3, rl(&["ret 12"])).this());
    t.callback("jgl_set_mode5", g(5, rl(&["ret 20"])).this());
    t.callback("jgl_set_mode4", g(4, rl(&["ret 16"])).this());
    t.callback("surface_color_key", g(0, rl(&["ret"])).this());
    t.callback("surface_width", g(0, rl(&["ret"])).this());
    // A jgl sprite's palette (jgl_sprite::palette, 0x14), which popup_load_art hands to a surface's
    // set_palette.
    t.callback("sprite_palette", g(0, rl(&["ret"])).this());
    t.callback("surface_height", g(0, rl(&["ret"])).this());
    // The advisor an advisor's screen names (its slot 0x170, advisors.h).
    t.callback("advisor_kind", g(0, rl(&["ret"])).this());
    // The same, as a screen's class gives it: the same at each call, which the draw of its word relies
    // on (it takes no word for 6), from where gen-ui's advisor-self puts it.
    t.callback("advisor_own_kind", g(0, l(&["mov eax, dword ptr [ecx+0x5bc]", "ret"])).this());
    // A screen's key (its slot 0x8c), whose result the form reads whole.
    t.callback("advisor_screen_key", g(2, rl(&["ret 8"])).this());
    // A tile's methods of random results, by their results (map.h's Tile
    // slots), for the tests of a tile of random bytes: a bool of a player's
    // and of its own, a dword of flags (its features, its overlays as a
    // player knows them), a byte (its rivers, its territory), a word (an id
    // in ax: its city, building, landmass) and a type (bits of its terrain).
    t.callback("tile_bool1", g(1, rl(&["ret 4"])).this());
    t.callback("tile_bool0", g(0, rl(&["ret"])).this());
    t.callback("tile_overlays_any", g(1, rl(&["ret 4"])).this());
    t.callback("tile_dword0", g(0, rl(&["ret"])).this());
    t.callback("tile_byte0", g(0, rl(&["ret"])).this());
    // A tile's territory (get_territory, slot 0x98): a player or none, 0.
    t.callback("tile_territory", g(0, rl(&["and eax, 31", "ret"])).this());
    t.callback("tile_word0", g(0, rl(&["ret"])).this());
    t.callback("tile_nibble0", g(0, rl(&["ret"])).this());
    t.callback("tile_stage", g(0, rl(&["ret"])).this());
    // A player's methods whose results the AI's code reads (player.h's
    // slots): attitude_toward, mood_toward, relation_score, eight,
    // tech_value, map_value and consider_trade.
    // The attitude within half the map's height and width, as attitude_toward
    // clamps it (attitude.cpp): the queue's result modulo the span's size, from
    // its least.
    t.callback("player_attitude", g(2, rl(&["push ecx", "push edx", "mov ecx, dword ptr [{map}+0x154]",
        "add ecx, dword ptr [{map}+0x168]", "mov edx, ecx", "shr edx, 31", "add ecx, edx", "sar ecx, 1",
        "lea ecx, [ecx+ecx+1]", "xor edx, edx", "div ecx", "shr ecx, 1", "mov eax, edx", "sub eax, ecx", "pop edx",
        "pop ecx", "ret 8"])).this());
    t.callback("player_mood", g(2, rl(&["ret 8"])).this());
}

fn callbacks_1(t: &mut Tables) {
    t.callback("player_relation_score", g(1, rl(&["and eax, 0x7ff8", "ret 4"])).this());
    t.callback("player_eight", g(0, rl(&["ret"])).this());
    t.callback("player_best_government", g(0, rl(&["ret"])).this());
    // A city's AI's tile for a worker and the defenders it wants (city.h's
    // slots 0x40 and 0x5c).
    t.callback("city_best_worker_tile_slot", g(2, rl(&["ret 8"])).this());
    t.callback("city_defenders_wanted", g(0, rl(&["ret"])).this());
    // A unit's escorters wanted and its count of slot 0x2c (unit.h), a
    // city's levels (is_metropolis, is_city_or_larger), its slots 0x44 and
    // 0x6c, its supported units and its instruction of a worker (city.h).
    t.callback("unit_escorts_needed", g(0, rl(&["ret"])).this());
    // Its slot 0x24 (escorts_with_it), which sets both its flags always:
    // whether an escorter is with it (any of the result's bits 0 to 2), and
    // one of them that may move on (bit 0 or 1), mostly.
    t.callback("unit_escorts_with_it", g(2, rl(&["push edx", "push ecx", "mov edx, dword ptr [esp+12]", "test al, 7",
        "setnz cl", "mov byte ptr [edx], cl", "mov edx, dword ptr [esp+16]", "test al, 3", "setnz cl",
        "mov byte ptr [edx], cl", "pop ecx", "pop edx", "ret 8"])).this());
    t.callback("unit_count_2c", g(3, rl(&["ret 12"])).this());
    // The right-click menu's scroll (0x004d7bf0, the hook context_menu_split installs, cdecl: the item, the menu),
    // which answers 0 for no menu, else 1: the queue's bit 0.
    t.callback("menu_scroll_hook", g(2, rl(&["and eax, 1", "ret"])));
    // And its value of a tile (its slot 0x30): slot 0x2c's count, halved and
    // raised by 2 or 4.
    t.callback("unit_tile_value", g(2, rl(&["ret 8"])).this());
    // Its AI's value of a target unit (slot 0x6c).
    t.callback("unit_target_value", g(1, rl(&["ret 4"])).this());
    t.callback("city_level", g(0, rl(&["ret"])).this());
    t.callback("city_method_6c", g(2, rl(&["ret 8"])).this());
    t.callback("city_count_44", g(1, rl(&["ret 4"])).this());
    t.callback("city_supported_units", g(0, rl(&["ret"])).this());
    t.callback("city_worst_worked_tile_slot", g(0, rl(&["ret"])).this());
    t.callback("city_instruct_worker", g(4, rl(&["ret 16"])).this());
    t.callback("city_worker_job", g(4, rl(&["ret 16"])).this());
    // A player's comparison of the civilizations' flavours (its slot 0xa8),
    // a popup form's can_show (0x19c), and a jgl surface's DC and its bits
    // (its slots 0x28 and 0x10), these in the tester's own
    // pixels (SURFACE_BITS).
    t.callback("player_compare_races", g(1, rl(&["ret 4"])).this());
    t.callback("popup_can_show", g(0, rl(&["ret"])).this());
    // A window's modal loop (its slot 0x110), which answers whether it ran.
    t.callback("window_run", g(3, rl(&["ret 12"])).this());
    // The wonders screen's modal loop, during which its key handler keeps a function key it closed by
    // (wonders_screen_key, its 0x1f4c): the queue's key, or none.
    t.callback("wonders_run", g(3, rl(&["mov dword ptr [ecx+0x1f4c], eax", "ret 12"])).this());
    // The victory status's modal loop, during which its key slots keep a function key it closed by
    // (victory_status_key_down, victory_status_raw_key, its 0x5f0): the queue's key, or none.
    t.callback("victory_status_run", g(3, rl(&["mov dword ptr [ecx+0x5f0], eax", "ret 12"])).this());
    // The join popup's modal loop (mp_joining's slot 0x110), which its poll, key and button end
    // (civ3/ui/mp_joining.cpp): connected (1, 0), unconnected once the connect failed or the time ran
    // out (0, 0), or cancelled (0, 1), in its connected and cancelled (0xcec, 0xced), the first an
    // eighth of the time, as each is another try of a join by address. Never both: the
    // set-up alone sets connected (0x0047adfa), and a cancel clears it (0x0047b1be, 0x0047b1fb).
    t.callback("mp_joining_run", g(3, rl(&["and eax, 7", "jz 1f", "cmp eax, 4", "ja 2f", "mov byte ptr [ecx+0xcec], 1",
        "mov byte ptr [ecx+0xced], 0", "xor eax, eax", "ret 12", "2:", "mov byte ptr [ecx+0xcec], 0",
        "mov byte ptr [ecx+0xced], 1", "mov eax, 1", "ret 12", "1:", "mov byte ptr [ecx+0xcec], 0",
        "mov byte ptr [ecx+0xced], 0", "ret 12"])).this());
    // GameSpy's connect's popup's modal loop (gamespy_connecting's slot 0x110) as the lobby's connect
    // runs it with the dropped SDK (civ3/ui/gamespy_connecting.cpp): its poll's think answers the
    // connect's failure (civ3/libs/gamespy.cpp's peerConnect), which leaves it answered, unconnected
    // and of no success (0xce4, 0xce5, 0xce8), or the player cancels, which leaves it unconnected.
    t.callback("gamespy_connecting_fails", g(3, rl(&["mov byte ptr [ecx+0xce4], 0", "test eax, 1", "jz 1f",
        "mov byte ptr [ecx+0xce5], 1", "mov dword ptr [ecx+0xce8], 0", "1:", "xor eax, eax", "ret 12"])).this());
    // A civilization's leader's title (its slot 0x14): the record's field, as the game's getter gives it.
    t.callback("civ_leader_title", g(0, l(&["lea eax, [ecx+0x3c]", "ret"])).this());
    // A sprite's art's palette (its slot 0x14): the object after the vtable.
    t.callback("sprite_palette_part", g(0, l(&["mov eax, dword ptr [ecx+4]", "ret"])).this());
    // A palette's make (its slot 0, flc.h's Palette), which sets its jgl palette: the one a world keeps for it
    // past the palette's own fields (+0x5c).
    // A map view's surfaces' jgl surfaces (map_view.rs's map-view-world, the view_* callbacks): the address of the pixel at (x, y) of
    // their pixels (at 4, rows of 8's width), the pixels, their width and height (8 and 0xc) and their changed
    // rectangle (at 0x10).
    t.callback("view_pixel_at", g(2, l(&["mov eax, dword ptr [esp+8]", "imul eax, dword ptr [ecx+8]", "add eax, dword ptr [esp+4]",
        "add eax, eax", "add eax, dword ptr [ecx+4]", "ret 8"])).this());
    t.callback("view_pixels", g(0, l(&["mov eax, dword ptr [ecx+4]", "ret"])).this());
    t.callback("view_width", g(0, l(&["mov eax, dword ptr [ecx+8]", "ret"])).this());
    t.callback("view_height", g(0, l(&["mov eax, dword ptr [ecx+0xc]", "ret"])).this());
    t.callback("view_rect", g(0, l(&["lea eax, [ecx+0x10]", "ret"])).this());
    t.callback("palette_make", g(0, l(&["push eax", "mov eax, dword ptr [ecx+0x5c]", "mov dword ptr [ecx+4], eax",
        "pop eax", "ret"])).this());
    t.callback("surface_dc", g(0, rl(&["ret"])).this());
    // IDirectPlayVoiceClient::SetTransmitTargets (the voice chat's client's slot 0x2c): its HRESULT.
    t.callback("voice_set_targets", g(4, rl(&["ret 16"])));
    t.callback("surface_lock_bits", g(0, l(&[&format!("mov eax, {SURFACE_BITS:#x}"), "ret"])).this());
    // A DataIO record's size (its slot 0x10) and a civilization's free tech
    // (its RACE record's slot 0x1c).
    t.callback("record_size", g(0, rl(&["ret"])).this());
    t.callback("civ_free_tech", g(1, rl(&["ret 4"])).this());
    t.callback("player_tech_value", g(3, tech_value()).this());
    t.callback("player_map_value", g(2, rl(&["ret 8"])).this());
    // The answer to a deal, which leaves its outputs where it is given them, as the game's does (it
    // clears all three first): the shortfall and the lasting one, from the queue's value (the lasting
    // one now and then the same, or none), and no third player.
    t.callback("player_consider_trade", g(0xa, rl(&[
        "push ecx", "push edx", "mov edx, dword ptr [esp+0x28]", "test edx, edx", "jz 1f", "movsx ecx, al", "shl ecx, 3",
        "mov dword ptr [edx], ecx", "1:", "mov edx, dword ptr [esp+0x2c]", "test edx, edx", "jz 3f", "movsx ecx, al",
        "test eax, 0x10000", "jnz 2f", "xor ecx, ecx", "test eax, 0x20000", "jnz 2f", "movsx ecx, ah", "2:", "shl ecx, 3",
        "mov dword ptr [edx], ecx", "3:", "mov edx, dword ptr [esp+0x30]", "test edx, edx", "jz 4f",
        "mov dword ptr [edx], 0", "4:", "pop edx", "pop ecx", "ret 40",
    ])).this());
    // A civilization's has_trait(trait) and effective aggression (its RACE
    // record's slots 0 and 0x20, civilization.h).
    t.callback("civ_has_trait", g(1, rl(&["ret 4"])).this());
    t.callback("civ_aggression", g(0, rl(&["ret"])).this());
    // The map's art's picture's pixels and size (map_view.rs's art-renderer).
    t.callback("art_pixels", g(0, l(&[&format!("mov eax, dword ptr [{ART_PIXELS:#x}]"), "ret"])).this());
    t.callback("art_size", g(0, l(&[&format!("mov eax, dword ptr [{ART_SIZE:#x}]"), "ret"])).this());
    // The map's zoom (Map's slot 0x28), the map_zoomed byte, as the game's getter reads it (0x005d16d0, a
    // load of the byte and a return); unrecorded, as the name getters above: it only reads, and how often a
    // drawing asks it is its min and max macros' and sums' (the city site's lines, the colony labels), which
    // the rewrites do not keep.
    t.callback("map_zoom", g(0, l(&["push edx", &format!("mov edx, dword ptr [{MAP_ZOOMED:#x}]"),
        "mov al, byte ptr [edx]", "pop edx", "ret"])).this().unrecorded());
    // A slot that mostly succeeds (ui.rs's popup-show, its slot 0x184,
    // whose error ends the showing): 0, but the queue's value when its
    // three low bits are 0.
    // A jgl object's new surface that fails, so that the pictures a test
    // reads leave their surfaces without one.
    t.callback("thiscall2_null", g(2, l(&["xor eax, eax", "ret 8"])).this());
    t.callback("thiscall0_ok", g(0, rl(&["test al, 7", "jz 5f", "xor eax, eax", "5:", "ret"])).this());
    // A context menu's modal loop (ui.rs's context-menu, its slot 0x110):
    // the item it chooses, -1 to 6, from the queue.
    t.callback("menu_run", g(3, rl(&["and eax, 7", "dec eax", "mov dword ptr [ecx+0x2190], eax", "ret 12"])).this());
    // A city's choice of a unit type (city.h's best_attacker, best_defender
    // and best_warship): -1 or one of the world's first three types, by the
    // queue's two low bits.
    t.callback("thiscall0_type", g(0, rl(&["and eax, 3", "dec eax", "cmp eax, dword ptr [{scenario_unit_type_count}]",
        "jl 3f", "or eax, -1", "3:", "ret"])).this());
    t.callback("thiscall2_type", g(2, rl(&["and eax, 3", "dec eax", "cmp eax, dword ptr [{scenario_unit_type_count}]",
        "jl 3f", "or eax, -1", "3:", "ret 8"])).this());
    // A city's choice of a unit type (its slot 0x24, which a player's review
    // of its units asks): one of the first two (every world has them) or
    // none (-1), by the result.
    t.callback("city_unit_type_choice", g(0, rl(&["and eax, 3", "cmp eax, 2", "jb 5f", "mov eax, -1", "5:",
        "ret"])).this());
    // A unit's sea (unit.h's slot 0x34, which the AI's fleet indexes the
    // players' arrays by): one of the moves' world's four landmasses.
    t.callback("thiscall0_landmass", g(0, rl(&["and eax, 3", "ret"])).this());
    // An AI's choice of research (player.h's choose_research, slot 0x58): a
    // tech of the phase-player's world's five, its count or -1.
    t.callback("player_choice_of_research", g(1, rl(&["and eax, 7", "cmp eax, 6", "jb 5f", "mov eax, -1", "5:",
        "ret 4"])).this());
    // The weakest city of its foes on a landmass (players::weakest_target_city,
    // slot 0x4c, which the landmasses' recompute asks): a city id of the
    // world's few, or -1.
    t.callback("player_weakest_target_city", g(1, rl(&["and eax, 7", "cmp eax, 6", "jb 5f", "mov eax, -1", "5:",
        "ret 4"])).this());
    // A player's choice of a unit to disband (player.h's slot_34, which a
    // player's maintenance asks): none or the world's unit (city_turn.rs's
    // SPAWNED_UNIT), as the queue's bit 0 says.
    t.callback("player_unit_to_disband", g(0, cat(&[&RESULT, &l(&["test al, 1", "mov eax, 0", "jnz 5f"]),
        &world_object(SPAWNED_UNIT), &l(&["5:", "ret"])])).this());
    // The tile methods that the TILE section's reader calls on each tile
    // (map-tiles): one each, so that the call log tells them apart.
    for name in ["tile_set_stage", "tile_set_city", "tile_set_building", "tile_set_unit", "tile_set_territory"] {
        t.callback(name, g(1, rl(&["ret 4"])).this());
    }
}

fn callbacks_2(t: &mut Tables) {
    // The map's lookup of the game's scenario's records (map.h's
    // Map::scenario_record_slot), which the WMAP record's write asks for the GOOD
    // count (map-tiles): a count of at most 7, as the map's resources'
    // counts hold, or with the sign bit, whose count * 4 wraps.
    t.callback("map_record", g(3, rl(&["and eax, 0x80000007", "ret 12"])).this());
    // A hash table's key_index(key) (player.h's PlayerHash): the key masked
    // with the table's mask, the bucket count less one in the cities'
    // worlds (city_queries.rs).
    t.callback("hash_key_index", g(1, l(&["mov eax, dword ptr [esp+4]", "and eax, dword ptr [ecx+0x10]",
        "ret 4"])).this());
    // And its too_full(), as the game's (0x0056bb50): its keys fill more than
    // half its buckets.
    t.callback("hash_too_full", g(0, l(&["push edx", "mov eax, dword ptr [ecx+8]", "add eax, eax", "xor edx, edx",
        "cmp eax, dword ptr [ecx+12]", "setg dl", "mov eax, edx", "pop edx", "ret"])).this());
    // A DataIO's record methods as a record of its size would have them: the
    // size plus 8, its record's bytes, from size() and write(bytes) or
    // read(bytes); 0 for a size of -8, a failure (players.rs).
    t.callback("record0", g(0, l(&["mov eax, dword ptr [ecx+12]", "add eax, 8", "ret"])).this());
    t.callback("record1", g(1, l(&["mov eax, dword ptr [ecx+12]", "add eax, 8", "ret 4"])).this());
    // A DataIO's write(bytes) and read(bytes), which return the next result:
    // a stub each, so that a call of one for the other shows in the call log.
    t.callback("dataio_write", g(1, rl(&["ret 4"])).this());
    t.callback("dataio_read", g(1, rl(&["ret 4"])).this());
    // A getter of an object's field, which answers with the object itself
    // (a civilization's texts, biq.rs).
    t.callback("getter", g(0, l(&["mov eax, ecx", "ret"])).this());
    // A world's tiles' get_overlays(player), as the tile's own (map.h): the
    // overlays for player 0 or one who sees the tile now, else the low byte
    // of them that the player last saw. (The tile's own tail-jumps to the
    // base's farther than a copy reaches.)
    t.callback("tile_overlays", g(1, l(&["mov edx, dword ptr [esp+4]", "test dl, dl", "jnz 5f",
        "mov eax, dword ptr [ecx+0x28]", "ret 4", "5:", "push esi", "mov esi, dword ptr [ecx+0xd0]",
        "or esi, dword ptr [ecx+0x64]", "or esi, dword ptr [ecx+0x60]", "or esi, dword ptr [ecx+0x5c]", "push ecx",
        "movzx ecx, dl", "mov eax, 1", "shl eax, cl", "pop ecx", "test eax, esi", "pop esi", "jz 6f",
        "mov eax, dword ptr [ecx+0x28]", "ret 4", "6:", "movzx eax, dl", "movzx eax, byte ptr [ecx+eax+0xae]",
        "ret 4"])).this().unrecorded());
    // A world's tiles' set_terrain_at(type, x, y): the tile's terrain type,
    // and as the game's, its base terrain too for the land's bases (below 4)
    // and the water (from 11).
    t.callback("tile_set_terrain", g(3, l(&["push edx", "mov eax, dword ptr [esp+8]", "and eax, 15",
        "and dword ptr [ecx+0x2c], 0xffff0fff", "mov edx, eax", "shl edx, 12", "or dword ptr [ecx+0x2c], edx",
        "cmp eax, 4", "jb 5f", "cmp eax, 11", "jb 6f", "5:", "and dword ptr [ecx+0x2c], 0xfffff0ff", "shl eax, 8",
        "or dword ptr [ecx+0x2c], eax", "6:", "pop edx", "ret 12"])).this());
    // The map's slots that the map generation's steps call (map_generation.rs):
    // its landmasses' list completed and sorted, added to and cleared, the
    // terrain's reset, the landmasses found again and the terrain's fixes,
    // each logged; and its
    // landmass by index and their count, as the game's (map.h's
    // continent_count).
    t.callback("map_finish_sorted_continents_slot", g(0, rl(&["ret"])).this());
    t.callback("map_add_continent_slot", g(1, rl(&["ret 4"])).this());
    t.callback("map_clear_continents_slot", g(0, rl(&["ret"])).this());
    t.callback("map_find_landmasses_slot", g(0, rl(&["ret"])).this());
    t.callback("map_fix_terrain_slot", g(0, rl(&["ret"])).this());
    t.callback("map_reset_terrain_slot", g(2, rl(&["ret 8"])).this());
    t.callback("map_continent", g(1, l(&["mov eax, dword ptr [esp+4]", "mov ecx, dword ptr [ecx+0x214]",
        "lea eax, [eax+eax*4]", "lea eax, [ecx+eax*8]", "ret 4"])).this().unrecorded());
    t.callback("map_continent_count", g(0, l(&["movzx eax, word ptr [ecx+0x230]", "test eax, eax", "jnz 5f",
        "mov eax, dword ptr [ecx+0x228]", "sub eax, dword ptr [ecx+0x224]", "inc eax", "5:",
        "ret"])).this().unrecorded());
    // The map's slots that what the generation places calls (map_placement.rs):
    // the AI's value of a site, small; the resources' site check, whose
    // fourth argument its callee reads as a byte; and the scenario's GOOD and
    // TERR records, from the world's.
    t.callback("map_site_value", g(2, cat(&[&RESULT, &map_placement::SITE_VALUE, &l(&["ret 8"])])).this());
    t.callback("map_resource_site_slot", g(4, rl(&["ret 16"])).this().bytes(&[3]));
    // The renderer's border of a tile's territory (slot 0xdc, 0x004c3b40), whose outer flag it reads by its low byte
    // (0x004c3bfd, 0x004c3c5b): its caller pushes the byte's whole dword, the rest of it never set (0x005f5391).
    t.callback("renderer_draw_border", g(8, rl(&["ret 32"])).this().bytes(&[2]));
    // And the hut's site check (its slot 0x48), a bool.
    t.callback("map_hut_site_ok", g(2, rl(&["ret 8"])).this());
    t.callback("map_site_record", g(3, map_placement::SITE_RECORD.clone()).this());
    // A river map's tiles' methods that the lakes' and rivers' steps call
    // (map_rivers.rs): add_rivers and clear_rivers, which set and clear the
    // bits of `rivers` (a byte the callers push with what they like above
    // it), each logged; and whether the tile is a landmark (bit 29 of its
    // features), as the game's.
    t.callback("tile_add_rivers", g(1, l(&["push eax", "mov eax, dword ptr [esp+8]", "or byte ptr [ecx+4], al",
        "pop eax", "ret 4"])).this().bytes(&[0]));
    t.callback("tile_clear_rivers", g(1, l(&["push eax", "mov eax, dword ptr [esp+8]", "not eax",
        "and byte ptr [ecx+4], al", "pop eax", "ret 4"])).this().bytes(&[0]));
    t.callback("tile_is_landmark", g(0, l(&["mov eax, dword ptr [ecx+0x30]", "shr eax, 29", "and eax, 1",
        "ret"])).this().unrecorded());
    // And the map's has_fresh_water(x, y), logged: from the queue of
    // results, yes for one in 64, so that a landmass's tiles may all
    // lack it.
    t.callback("map_has_fresh_water_guest", g(2, rl(&["cmp eax, 0x04000000", "setb al", "movzx eax, al",
        "ret 8"])).this());
    // The tile's terrain type, base terrain and features as its own methods
    // answer (tile_methods.cpp), for the tests of the methods that compare
    // them with the 15 types and the features' bits.
    t.callback("tile_terrain_type", g(0, l(&["mov eax, dword ptr [ecx+0x2c]", "shr eax, 12", "and eax, 15",
        "ret"])).this().unrecorded());
    // A tile's terrain type or base terrain from the queue of results, for
    // the tests of a tile of random bytes: one of the 14, which index the
    // scenario's terrains (tile_rules.rs).
    t.callback("tile_terrain_index", g(0, rl(&["and eax, 15", "cmp eax, 13", "jbe 5f", "sub eax, 8", "5:",
        "ret"])).this());
    // The owner of a tile's city or building from the queue of results: none
    // (-1) or one of the 32 players.
    t.callback("tile_player_index", g(0, rl(&["and eax, 0x3f", "cmp eax, 32", "jb 5f", "or eax, -1", "5:",
        "ret"])).this());
    // The map's TERR record of a terrain (tile_rules.rs's rule-map).
    t.callback("rule_terrain_record", g(3, tile_rules::RECORD.clone()).this());
    // The tile's terrain's TERR record's 0x70 (Tile::terrain_rule_70_slot), a
    // terrain to turn it into, which the workers' AI indexes the terrains
    // with: one of the 14, or none (-1), by the result.
    t.callback("tile_terrain_rule", g(0, rl(&["push edx", "push ecx", "xor edx, edx", "mov ecx, 15", "div ecx",
        "lea eax, [edx-1]", "pop ecx", "pop edx", "ret"])).this());
    // Nuclear damage repeats this pure query. All TERR records in its
    // world have the same pollution effect, so repeated calls read the
    // same field and neither consume an answer nor produce a call effect.
    t.callback("nuke_terrain_rule", g(0, l(&["mov eax, dword ptr [{scenario_terrains}]",
        "mov eax, dword ptr [eax+0x74]", "ret"])).this().unrecorded());
    // Whether a world's tile has a building, and the owners of its city and
    // building, for the queries of who holds a tile (civ3/game/occupancy.cpp):
    // -1 where it has none, else one of the first four players by a byte of
    // it (unknown_21 for the city's, victory_location for the building's).
    t.callback("tile_has_building_guest", g(0, l(&["xor eax, eax", "cmp word ptr [ecx+0x1c], -1", "setne al",
        "ret"])).this().unrecorded());
    t.callback("tile_city_owner_guest", g(0, l(&["or eax, -1", "cmp word ptr [ecx+0x1a], -1", "je 5f",
        "movzx eax, byte ptr [ecx+0x21]", "and eax, 3", "5:", "ret"])).this().unrecorded());
    t.callback("tile_building_owner_guest", g(0, l(&["or eax, -1", "cmp word ptr [ecx+0x1c], -1", "je 5f",
        "movzx eax, byte ptr [ecx+0x22]", "and eax, 3", "5:", "ret"])).this().unrecorded());
    t.callback("tile_base_terrain", g(0, l(&["mov eax, dword ptr [ecx+0x2c]", "shr eax, 8", "and eax, 15",
        "ret"])).this().unrecorded());
    t.callback("tile_features", g(0, l(&["mov eax, dword ptr [ecx+0x30]", "ret"])).this().unrecorded());
    t.callback("compare", g(2, l(&["mov eax, dword ptr [esp+4]", "mov edx, dword ptr [esp+8]",
        "movzx eax, byte ptr [eax]", "movzx edx, byte ptr [edx]", "sub eax, edx", "ret"])));
    // The record methods of a city's parts and citizens (cities.rs): a write
    // that writes nothing and returns up to 0x3c bytes, 0 now and then; a
    // read that steps over the record at its argument, returning its size
    // with the header (0 for a size of -8), and copies its bytes to the
    // part's block, as many as both have (DataIO's size and block_begin);
    // and a citizen's, which takes the citizen's index from the record.
    t.callback("record_write", g(1, rl(&["and eax, 0x3c", "ret 4"])).this());
    t.callback("record_read", g(1, l(&["push esi", "push edi", "mov esi, dword ptr [esp+12]",
        "mov eax, dword ptr [esi+4]", "test eax, eax", "js 5f", "mov edx, dword ptr [ecx+12]", "cmp edx, eax",
        "jbe 6f", "mov edx, eax", "6:", "mov edi, dword ptr [ecx+0x14]", "add esi, 8", "mov ecx, edx", "rep movsb",
        "5:", "add eax, 8", "pop edi", "pop esi", "ret 4"])).this());
    // The campaigns' record's read (hall_of_fame.rs): up to three entries in
    // use, named "a" and "b" by turns, with a score and a difficulty, from
    // the next result.
    t.callback("campaign_read", g(1, rl(&["push ebx", "push esi", "mov ebx, eax", "mov edx, eax", "and edx, 3",
        "mov dword ptr [ecx+0x20], edx", "mov esi, dword ptr [ecx+0x28]", "test esi, esi", "jz 6f", "5:",
        "test edx, edx", "jz 6f", "mov eax, edx", "and eax, 1", "add eax, 0x61", "mov dword ptr [esi+0x20], eax",
        "mov eax, ebx", "shr eax, 8", "and eax, 0xff", "mov dword ptr [esi+0x128], eax", "mov eax, ebx",
        "shr eax, 16", "and eax, 7", "mov dword ptr [esi+0x134], eax", "ror ebx, 5", "add esi, 0x348", "dec edx",
        "jmp 5b", "6:", "mov eax, ebx", "pop esi", "pop ebx", "ret 4"])).this());
}

fn callbacks_3(t: &mut Tables) {
    t.callback("citizen_read", g(1, l(&["mov eax, dword ptr [esp+4]", &format!("mov edx, dword ptr [eax+{:#x}]",
        8 + world::CITY_CITIZEN_INDEX), &format!("mov dword ptr [ecx+{:#x}], edx", 0x20 + world::CITY_CITIZEN_INDEX),
        "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"])).this());
    // The records of a saved game as the save's body writes and reads them (civ3/game/save_body.cpp,
    // gen-files' save_body.rs): an object's write, which writes nothing and gives 4 to 0x40 bytes,
    // never 0, as no object's write fails (DataIO's writes the object's block, which every object of
    // a save has); a read that steps over the record at its argument, its size and header, and copies
    // nothing, 0 for a size of -8 (a record cut short); a list object's, which takes its id (its 0x20)
    // from the record's first dword too; a unit's, which takes its fields 0x20 to 0x67 (its id, place,
    // owner, type, `selected` and `state`) from the record's first 0x48 bytes; and the network queue's
    // serialize(write, bytes), the write's or the read's.
    t.callback("save_record_write", g(1, rl(&["and eax, 0x3c", "add eax, 4", "ret 4"])).this());
    t.callback("save_record_skip", g(1, l(&["mov eax, dword ptr [esp+4]", "mov eax, dword ptr [eax+4]", "add eax, 8",
        "ret 4"])).this());
    t.callback("save_object_read", g(1, l(&["mov eax, dword ptr [esp+4]", "mov edx, dword ptr [eax+8]",
        "mov dword ptr [ecx+0x20], edx", "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"])).this());
    t.callback("save_unit_read", g(1, l(&["push esi", "push edi", "push ecx", "mov esi, dword ptr [esp+16]",
        "lea esi, [esi+8]", "lea edi, [ecx+0x20]", "mov ecx, 0x12", "cld", "rep movsd", "pop ecx", "pop edi", "pop esi",
        "mov eax, dword ptr [esp+4]", "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"])).this());
    t.callback("save_record_serialize", g(2, cat(&[&l(&["cmp byte ptr [esp+4], 0", "jne 5f", "mov eax, dword ptr [esp+8]",
        "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 8", "5:"]), &RESULT, &l(&["and eax, 0x3c", "add eax, 4",
        "ret 8"])])).this());
}

pub(crate) fn callbacks(t: &mut Tables) {
    callbacks_0(t);
    callbacks_1(t);
    callbacks_2(t);
    callbacks_3(t);
}
