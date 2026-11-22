//! The network game's lobby (civ3/ui/mp_lobby.cpp, mp_lobby_draw.cpp), its games and the session's
//! description, GameSpy's staging room's object (civ3/ui/gamespy_staging.cpp) and a player's record's
//! reset (civ3/net/multiplayer.cpp). The lobby is its global's only instance: the main menu runs it
//! (0x0054f5d0's call of 0x0047f3e0), the game popups' poll polls it (0x0049f4c4), and its own code
//! passes it on.
//!
//! - mp-lobby: the lobby at `mp_lobby` as its set-up (0x0047e6a0) and the run since leave it: its
//!   vtable's slots callbacks, its surface one of drawing's, its sprites, its spots as the set-up
//!   places them (the password's as the draw measures it, 0x0047f6f4), its games as the list's fill
//!   (0x00481e30) and the sort leave them, its chat's field and its two scroll bars, its Location and
//!   filters as conquests.ini gives them, its chat's ring as the set-up leaves it (only GameSpy's
//!   callbacks write it, 0x0047f1a0 to 0x0047f3c0, which never run: areas.toml's
//!   [libraries.gamespy_lobby]), its nick, selection, pointer, scroll, sort and result, and the
//!   network layer's hosts found (`mp_hosts`) for its fill.
//! - mp-lobby-surface, mp-lobby-static, mp-lobby-memory: the same at its surface, the global for its
//!   static destructor, and the global before its constructor, which only its static constructor
//!   calls (0x0047dea5).
//! - mp-lobby-game, mp-lobby-row, mp-lobby-shown: a game's row of the games' draw (0x00480f4d): the
//!   index of a game in the list, its row among those shown and its place among the games.
//! - mp-lobby-x, mp-lobby-y: a place on the lobby: in or at the edges of a spot, the list's rows, the
//!   chat's box, or anywhere on the screen.
//! - mp-lobby-key: RETURN, ESC or another key.
//! - mp-game, mp-game-memory: a game of the lists, as the network layer's host records hold one (a
//!   host's session description, 0x0048f960), and a game's memory before its constructor.
//! - mp-session-game: the session's description at `mp_session_game`, made or not yet (its guard's
//!   bit 0, 0x0048f96a).
//! - mp-session-records: the players' records' kinds of slot, which the description counts.
//! - mp-session-address: the session's address, its name, which the description copies.
//! - mp-player-record: a record's memory, which its reset makes (the setup's message's, 0x0048fb69).
//! - gamespy-staging, gamespy-staging-surface, gamespy-staging-static, gamespy-staging-memory: the
//!   staging room's object at `gamespy_staging` as its constructor leaves it (nothing else runs of
//!   it: areas.toml's [libraries.gamespy_staging]), and the global before it.
//! - gamespy-picker, gamespy-picker-memory: one of the room's pickers as its constructor leaves it,
//!   and its memory before.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::engine_picker;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::consts::POPUP_FORM;
use civ3_gen_stubs::files_stubs::{FS_PROFILE, NPROFILE, PROFILE_ENTRY, PROFILE_KEY, PROFILE_VALUE};
use civ3_gen_world::cx::Cx;

use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;

use crate::governor;
use crate::mp_popups::{self, sprites, surface};

const SURFACE: usize = 0x274;
const SPRITE_SIZE: usize = 0x2C;

// The lobby (civ3/include/civ3/ui/mp_lobby.h).
const LOBBY_SIZE: usize = 0x142084;
const EXIT_BUTTON: usize = 0x574;
const BACKGROUND: usize = 0xC48;
const BAR: usize = 0xC74;
const ARROWS: usize = 0xCA0;
const SMALL_BOXES: usize = 0xCF8;
const WIDE_BOX: usize = 0xD7C;
const SPOTS: usize = 0xDA8;
const GAMES: usize = 0x96E88;
const CHAT_FIELD: usize = 0x12CE88;
const CHAT_SCROLL: usize = 0x12E82C;
const GAMES_SCROLL: usize = 0x12FBEC;
const LOCATION: usize = 0x130FAC;
const PING_FILTER: usize = 0x130FB0;
const CHAT: usize = 0x130FC4;
const CHAT_LINES: usize = 0x1413C4;
const NICK: usize = 0x1417C4;
const SELECTED: usize = 0x1417E4;
const HOVERED: usize = 0x1417E8;
const CHAT_FIRST: usize = 0x1417EC;
const GAMES_COUNT: usize = 0x1417FC;
const TIP_SHOWN: usize = 0x141800;
const REFRESHED_AT: usize = 0x141804;
const SORT_COLUMN: usize = 0x141808;
const RESULT: usize = 0x14180C;
const GAMESPY_TRIED: usize = 0x141810;
const ASCENDING: usize = 0x141813;
const CHAT_OVERFLOWED: usize = 0x141815;
const DIRECT_IP_SPRITES: usize = 0x141818;
const DIRECT_IP_BUTTON: usize = 0x14189C;
const TIP: usize = 0x141F70;
const TIP_RECT: usize = 0x142074;
const GAMES_MAX: usize = 0x800;
const ROWS: i64 = 0x12;

// A text field's text (civ3/include/civ3/ui/text_field.h) and a scroll bar's bounds and position
// (scroll_bar.h).
const FIELD_TEXT: usize = 0x1934;
const BAR_MINIMUM: usize = 0x580;
const BAR_POSITION: usize = 0x58C;

// A game of the lists (MpGame).
const GAME_SIZE: usize = 0x12C;
const GAME_TURNS: usize = 0x104;
const GAME_VERSION: usize = 0x11C;

/// The spots as the set-up places them (0x0047eb70 to 0x0047ecd6): left, top, right, bottom.
const SPOT_RECTS: [[i64; 4]; 14] = [
    [0x19, 0x90, 0xCD, 0xA8], [0x19, 0xB1, 0xCD, 0xC9], [0x19, 0xD2, 0xCD, 0xEA], [0x19, 0xF3, 0xCD, 0x10B],
    [0x19, 0x114, 0xCD, 0x12C], [0x19, 0x135, 0xCD, 0x14D], [0xE4, 0x5A, 0x1A3, 0x72], [0x1AA, 0x5A, 0x232, 0x72],
    [0x239, 0x5A, 0x2C1, 0x72], [0x2C7, 0x5A, 0x31F, 0x72], [0x327, 0x5A, 0x37E, 0x72], [0x385, 0x5A, 0x3C9, 0x72],
    [0x19, 0x5A, 0xCD, 0x72], [0x1A, 0x48, 0x2A, 0x58],
];

/// This game's version (the image's version_major and version_minor, 0x0066cac4 and 0x0066cac8),
/// which the list's fill keeps a host's game of (0x00481f15 to 0x00481f31).
const VERSION: [i64; 2] = [1, 22];

/// A game's name: a player's Net Name and " 's game" as a host's button makes it (0x00481c3b), the
/// session's name of up to 0x103 bytes (copy_line, 0x0048f98e), short ones mostly, now and then too
/// wide for its column.
fn game_name(cx: &mut Cx) -> Vec<u8> {
    let n = match cx.rng.randrange_to(10) {
        0 => cx.rng.randrange(0x30, 0x104),
        _ => cx.rng.randrange(1, 0x18),
    };
    (0..n).map(|_| cx.rng.choice(b"abcWXYZ019 _'")).collect()
}

/// A game's bytes as a host's session description makes it (0x0048f960): its name, its turns of the
/// setup's game type (mp_game_type, 0 to 4: 0x00494630's), its rules (the setup's game_rules, 0 to 9:
/// 0x004850f4's), its state open (0, 0x0048f9ce: only GameSpy's rooms have the others), its players
/// (at least 1) and slots open (0 to 8, of the eight records), its ping as the layer's list measures
/// it, and its version, this one's or another's.
fn game_bytes(cx: &mut Cx, ours: bool) -> Vec<u8> {
    let mut g = vec![0u8; GAME_SIZE];
    let name = game_name(cx);
    g[..name.len()].copy_from_slice(&name);
    let most = cx.rng.randrange(0, 9);
    let players = cx.rng.randrange(1, 9);
    let ping = cx.rng.choice(&[0, 1, 50, 199, 200, 201, 399, 400, 401, 1500, -1]);
    let fields = [cx.rng.randrange(0, 5), cx.rng.randrange(0, 10), 0, players, most, ping];
    g[GAME_TURNS..GAME_TURNS + 24].copy_from_slice(&words(&fields));
    let version = if ours || cx.rng.random() < 0.7 { VERSION } else { [cx.rng.choice(&[0, 1, 2]), cx.rng.choice(&[0, 21, 22, 23])] };
    g[GAME_VERSION..GAME_VERSION + 8].copy_from_slice(&words(&version));
    g[GAME_VERSION + 8] = cx.rng.choice(b"\0abf");
    g
}

/// A reset game's bytes (0x00483f40): no name, its kinds, players and ping -1, at most 8 players.
fn reset_game(data: &mut Sparse, at: usize) {
    data.put(at, &[0]);
    data.put(at + GAME_TURNS, &words(&[-1, -1, -1, -1, 8, -1]));
}

/// The network layer's hosts found (0x0049b680's list at mp_hosts, a list of nodes of next, previous
/// and an entry): each entry the time it answered (its first dword, of GetTickCount), its ping (+4),
/// its name (+8, 0x40 bytes), its game's bytes (+0x48 points to them, +0x9c, of the size +0x4c gives,
/// a host's description's 0x12c, 0x0048fa20), and its address object (+0x50, which the list's expiry
/// releases through its slot 8). `count` of them.
fn hosts(cx: &mut Cx, count: usize) -> R<()> {
    let head = place(cx, 0xC)?;
    let mut nodes = vec![head];
    for _ in 0..count {
        nodes.push(place(cx, 0xC)?);
    }
    for k in 0..nodes.len() {
        let next = nodes[(k + 1) % nodes.len()];
        let prev = nodes[(k + nodes.len() - 1) % nodes.len()];
        cx.st.write(nodes[k], &words(&[next, prev]));
        if k == 0 {
            continue;
        }
        let entry = place(cx, 0x9C + GAME_SIZE as i64)?;
        let ping = cx.rng.choice(&[0, 10, 199, 200, 399, 400, 1200]);
        cx.st.write(entry, &words(&[cx.rng.getrandbits(32), ping]));
        let name = game_name(cx);
        let mut n = name[..name.len().min(0x3F)].to_vec();
        n.push(0);
        cx.st.write(entry + 8, &n);
        // The host's address: 0, as the hand-written layer leaves it (civ3/net/layer.cpp keeps
        // the address on the host's side).
        cx.st.write(entry + 0x48, &words(&[entry + 0x9C, GAME_SIZE as i64, 0]));
        let ours = cx.rng.random() < 0.8;
        let g = game_bytes(cx, ours);
        cx.st.write(entry + 0x9C, &g);
        cx.st.write(nodes[k] + 8, &d(entry));
    }
    cx.st.write(cx.places["mp_hosts"] + 4, &words(&[head, count as i64]));
    // The enumeration's retry interval (mp_enum_interval, which GetSPCaps fills at the layer's
    // set-up, 0x0049a54e; the loader's 0 before it), whose three a host is kept for.
    cx.st.write(cx.places["mp_enum_interval"], &d(cx.rng.choice(&[1500, 1500, 0])));
    Ok(())
}

/// The games of the lobby's list: `n` of them in its first slots, the rest of which the fill leaves
/// empty, some of them empty too where the filters or the version left a host out; the sort moves
/// only the games between them (0x00483528).
fn games(cx: &mut Cx, data: &mut Sparse, n: usize) -> Vec<usize> {
    let mut shown = Vec::new();
    for k in 0..GAMES_MAX {
        let at = GAMES + GAME_SIZE * k;
        if k < n && cx.rng.random() < 0.8 {
            let g = game_bytes(cx, true);
            data.put(at, &g);
            // The ping as the layer measured it (0x00481f5a).
            data.put(at + 0x118, &d(cx.rng.choice(&[0, 15, 199, 200, 201, 399, 400, 401, 900])));
            shown.push(k);
        } else {
            reset_game(data, at);
        }
    }
    shown
}

/// A scroll bar of the lobby's: its slots, its bounds as the games' draw sets them (0x00480f8a) and
/// its position within them.
fn scroll_bar(cx: &mut Cx, data: &mut Sparse, at: usize, most: i64) -> R<i64> {
    data.put(at, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    let position = if most > 0 { cx.rng.randrange(0, most + 1) } else { 0 };
    data.put(at + BAR_MINIMUM, &words(&[0, most]));
    data.put(at + BAR_POSITION, &d(position));
    Ok(position)
}

fn lobby(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["mp_lobby"];
    let mut data = Sparse::new(LOBBY_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xE8, "thiscall2"), (0x110, "window_run"),
        (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    surface(cx, &mut data)?;
    data.put(EXIT_BUTTON, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
    for s in [BACKGROUND, BAR, ARROWS, ARROWS + SPRITE_SIZE] {
        let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
        let bytes = read(cx, sprite, SPRITE_SIZE);
        data.put(s, &bytes);
    }
    sprites(cx, &mut data, SMALL_BOXES)?;
    let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
    let bytes = read(cx, sprite, SPRITE_SIZE);
    data.put(WIDE_BOX, &bytes);
    // The Location: the LAN's, or GameSpy's where conquests.ini's Location was 1 and the run did not
    // try GameSpy again (0x0047f408), or where the password's box was clicked (0x00481a07).
    let location = match edge {
        Some(2) => 1,
        Some(_) => 0,
        None => i64::from(cx.rng.random() < 0.2),
    };
    let mut spots = SPOT_RECTS;
    if location == 1 && cx.rng.random() < 0.7 {
        // The password's spot as the draw measures it with GameSpy's Location (0x0047f6f4).
        spots[13][2] = cx.rng.randrange(0x46, 0xC0);
    }
    for (k, r) in spots.iter().enumerate() {
        data.put(SPOTS + 0x10 * k, &words(r));
    }
    let n = match edge {
        Some(0) => 0,
        Some(1) => 0x40,
        _ => match cx.rng.randrange_to(6) {
            0 => 0,
            1 => cx.rng.randrange(0x13, 0x60) as usize,
            _ => cx.rng.randrange(1, 0x10) as usize,
        },
    };
    let shown = games(cx, &mut data, n);
    // The rooms' list, which only GameSpy fills: as the set-up and the fill reset it.
    for k in 0..GAMES_MAX {
        reset_game(&mut data, 0xE88 + GAME_SIZE * k);
    }
    // The chat's field: its slots, and its text, the field's buffer of up to its limit, 0x104
    // (0x0047ea0a), mostly empty.
    data.put(CHAT_FIELD, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xF0, "thiscall1"), (0x124, "thiscall0")])?));
    let len = match cx.rng.randrange_to(4) {
        0 => cx.rng.randrange(1, 0x30),
        1 => cx.rng.choice(&[0xB3, 0xB4, 0xB5, 0x103]),
        _ => 0,
    };
    let mut text: Vec<u8> = (0..len).map(|_| cx.rng.choice(b"hello WORLD 1!")).collect();
    text.push(0);
    let buffer = place(cx, 0x108)?;
    cx.st.write(buffer, &text);
    data.put(CHAT_FIELD + FIELD_TEXT, &d(buffer));
    // The chat's bar, which nothing moves without GameSpy's lines, and the games', as their draw
    // ranges it.
    scroll_bar(cx, &mut data, CHAT_SCROLL, 0)?;
    let count = shown.len() as i64;
    let scrolled = scroll_bar(cx, &mut data, GAMES_SCROLL, (count - ROWS).max(0))?;
    data.put(LOCATION, &d(location));
    // The filters, of conquests.ini's keys as the filters' screen writes them (0x0047d580): the ping
    // 0 to 2, the players' two bits, the types' and states' three, the rules' seven.
    let filters = [cx.rng.randrange(0, 3), cx.rng.randrange(0, 4), cx.rng.randrange(0, 8), cx.rng.randrange(0, 0x80),
        cx.rng.randrange(0, 8)];
    data.put(PING_FILTER, &words(&filters));
    for k in 0..0x100 {
        data.put(CHAT + 0x104 * k, &[0]);
        data.put(CHAT_LINES + 4 * k, &d(-1));
    }
    // The nick: conquests.ini's Net Name, up to the prompt's 0x14 characters (0x0047ef6d, 0x00483399).
    let n = cx.rng.randrange(0, 0x15);
    let mut nick: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcXYZ019_")).collect();
    nick.push(0);
    data.put(NICK, &nick);
    // The selection: none, a game's, or a slot that a double click on an empty row chose
    // (0x004814f1), which the fill does not clear.
    let selected = match cx.rng.randrange_to(4) {
        0 => -1,
        1 if !shown.is_empty() => cx.rng.choice(&shown) as i64,
        2 => cx.rng.randrange(0, GAMES_MAX as i64 - 1),
        _ => -1,
    };
    data.put(SELECTED, &d(selected));
    // The spot or game under the pointer, as the pointer's move leaves it (0x004823d0).
    let hovered = match cx.rng.randrange_to(4) {
        0 => -1,
        1 => cx.rng.choice(&[0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13]),
        2 if !shown.is_empty() => 0xE + cx.rng.choice(&shown) as i64,
        _ => -1,
    };
    data.put(HOVERED, &d(hovered));
    data.put(CHAT_FIRST, &words(&[0, 0, 0, scrolled]));
    // The games counted at their last draw: now's, or before the last fill (the fill draws after
    // it, but through a refresh).
    let counted = if cx.rng.random() < 0.8 { count } else { cx.rng.randrange(0, 0x40) };
    data.put(GAMES_COUNT, &d(counted));
    data.put(TIP_SHOWN, &d(cx.rng.choice(&[-1, hovered])));
    data.put(REFRESHED_AT, &d(cx.rng.getrandbits(32)));
    data.put(SORT_COLUMN, &d(cx.rng.randrange(0, 6)));
    data.put(RESULT, &d(cx.rng.choice(&[0, 0, 2])));
    // GameSpy tried, and its rooms' refresh, which the fill toggles with GameSpy's Location
    // (0x004820ef).
    let refreshing = if location == 1 { cx.rng.randrange(0, 2) as u8 } else { 0 };
    data.put(GAMESPY_TRIED, &[cx.rng.randrange(0, 2) as u8, refreshing]);
    data.put(ASCENDING, &[cx.rng.randrange(0, 2) as u8, cx.rng.randrange(0, 2) as u8, 0]);
    sprites(cx, &mut data, DIRECT_IP_SPRITES)?;
    data.put(DIRECT_IP_BUTTON, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(TIP, &[0]);
    data.put(TIP_RECT, &words(&[0, 0, 0, 0]));
    cx.st.write_sparse(at, &data);
    debug_assert!(data.get(CHAT_OVERFLOWED, CHAT_OVERFLOWED + 1) == [0]);
    // The network layer's hosts, which the fill lists.
    let hosts_found = match edge {
        Some(0) => 0,
        Some(1) => 0x18,
        _ => match cx.rng.randrange_to(5) {
            0 => 0,
            1 => cx.rng.randrange(0x13, 0x28) as usize,
            _ => cx.rng.randrange(1, 8) as usize,
        },
    };
    hosts(cx, hosts_found)?;
    // The game's popup form (get_popup_form's stub's), which the nick's prompts and the joins show:
    // its text's slot, after which the player types a nick.
    let popup = place(cx, 0x26B4)?;
    write_table(cx, popup, &[(0x170, "mp_nick_typed")])?;
    cx.st.write(POPUP_FORM, &d(popup));
    ini(cx)?;
    let function = cx.ctx.function.clone();
    let f = function.as_str();
    // The join's popup, which the joins run (mp_joining_run_listed and mp_connect_direct).
    if matches!(f, "mp_lobby_join" | "mp_lobby_on_double_click" | "mp_lobby_on_left_click" | "mp_lobby_on_button") {
        mp_popups::joining(cx, None)?;
        if f == "mp_lobby_on_button" {
            mp_popups::ip_log(cx, None)?;
            // The Direct IP's game popup in the frame shows the join's failure through its vtable's
            // text slot (0x170, game_popup_read_script, 0x0049f090), which the popup's constructor
            // sets (popup_vtable, construct_game_popup): the popup_text callback stands for it, as
            // it does in the popups that popup_construct's stub makes.
            let slot = cx.places["popup_vtable"] + 0x170;
            let text = entry(cx, "popup_text");
            cx.st.write32(slot, text);
        }
    }
    // The filters' screen, which the Filters button runs (mp_filters_run, 0x0048175b).
    if f == "mp_lobby_on_left_click" {
        mp_popups::filters(cx, None)?;
    }
    // GameSpy's connect's popup, which the run's connect runs (gamespy_connecting_run).
    if matches!(f, "mp_lobby_connect_gamespy" | "mp_lobby_run") {
        let at = governor::gamespy(cx, None)?;
        // Its modal loop as the dropped SDK's failure ends it, not the set-up's connected.
        write_table(cx, at, &[(0x8, "thiscall0"), (0x110, "gamespy_connecting_fails"), (0x114, "thiscall0"), (0x124, "thiscall0")])?;
    }
    // The art's reads (and the filters' background's, which the Filters button reads): the install has it (pcx_read's stub: consts::PCX_HOLD), into a jgl surface of
    // the drawing world's, whose slots give its size; now and then a read fails.
    if matches!(f, "mp_lobby_load_art" | "mp_lobby_run" | "mp_lobby_setup" | "mp_lobby_on_left_click") {
        cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
        let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
        let jgl = word(cx, surface + 4);
        cx.st.write32(HOF_IMAGE, jgl);
    }
    cx.ctx.set(LobbyGames { shown, scrolled });
    Ok(at)
}

/// conquests.ini's keys of the lobby's, as the game writes them: its Net Name (the nick's prompts,
/// up to 0x14 characters, 0x0047ef6d; 0x00483399), its Direct IP's address (0x00483a8b, as the
/// player typed it), its Location (0x00481717, 0x0048172d) and password (0x00481a1a), and the filters
/// as their screen writes them (0x0047d580); some of them, in the stdio world's INI table, where the
/// test has one.
const LOBBY_KEYS: [(&[u8], &[&[u8]]); 8] = [
    (b"Net Name", &[b"", b"Bob", b"a b", b"Bob ", b" ", b"Player", b"nnnnnnnnnnnnnnnnnnn "]),
    (b"DirectIP", &[b"", b"localhost", b"10.0.0.2", b"192.168.100.200"]),
    (b"Location", &[b"0", b"1"]),
    (b"Password", &[b"0", b"1"]),
    (b"PingFilters", &[b"0", b"1", b"2"]),
    (b"TypeFilters", &[b"0", b"3", b"7"]),
    (b"RulesFilters", &[b"0", b"1", b"127"]),
    (b"StateFilters", &[b"0", b"5"]),
];

fn ljust(text: &[u8], n: i64) -> Vec<u8> {
    let mut v = text.to_vec();
    v.resize(n as usize, 0);
    v
}

fn ini(cx: &mut Cx) -> R<()> {
    let Some(fs) = cx.world.as_deref().map(|w| w.fs) else { return Ok(()) };
    // The INI reader's buffer (prefs_value, a heap block with its header's size before it, as
    // gen-world's prefs-text makes it) and the text reader's field of what it read, which is that
    // buffer's value here: the reader's result is the value read (civ3/game/prefs.cpp's read_text),
    // not a text of its own.
    let buffer = place(cx, 0x108)? + 4;
    cx.st.write(buffer - 4, &words(&[0x111]));
    cx.st.write(buffer, b"1\0");
    cx.st.write32(cx.places["prefs_value"], buffer);
    cx.st.write32(cx.places["text_reader"] + 0x214, buffer);
    // The format that has the string reader ask the file, 2, which the lobby's connect wrote before
    // any of its input (prefs_write_setup, 0x0047effd).
    cx.st.write(fs + FS_PROFILE, &ljust(b"Prefs Format", PROFILE_KEY));
    cx.st.write(fs + FS_PROFILE + PROFILE_KEY, &ljust(b"2", PROFILE_VALUE));
    let picked = cx.rng.sample_indices(LOBBY_KEYS.len(), NPROFILE as usize - 1);
    for (slot, i) in picked.into_iter().enumerate() {
        let at = fs + FS_PROFILE + (slot as i64 + 1) * PROFILE_ENTRY;
        let (key, values) = LOBBY_KEYS[i];
        let v = cx.rng.choice(values);
        cx.st.write(at, &ljust(key, PROFILE_KEY));
        cx.st.write(at + PROFILE_KEY, &ljust(v, PROFILE_VALUE));
    }
    Ok(())
}

/// What the lobby's world tells the row's kinds.
struct LobbyGames {
    shown: Vec<usize>,
    scrolled: i64,
}

/// The part of the lobby that the x's kind chose, which the y's takes too.
struct PlaceChoice(i64, usize);

/// A place on the lobby, in or at the edges of a spot or a row, the chat's box, or anywhere: the x
/// chooses which, and the y follows it.
fn lobby_place(cx: &mut Cx, x: bool) -> i64 {
    let (choice, spot) = if x {
        let c = cx.rng.randrange_to(5);
        let spot = cx.rng.randrange_to(SPOT_RECTS.len() as i64) as usize;
        cx.ctx.set(PlaceChoice(c, spot));
        (c, spot)
    } else {
        cx.ctx.get::<PlaceChoice>().map(|p| (p.0, p.1)).unwrap_or((0, 0))
    };
    match choice {
        0 => cx.rng.randrange_to(if x { 0x400 } else { 0x300 }),
        1 => {
            let r = SPOT_RECTS[spot];
            if x {
                cx.rng.choice(&[r[0] - 1, r[0], (r[0] + r[2]) / 2, r[2], r[2] + 1])
            } else {
                cx.rng.choice(&[r[1] - 1, r[1], (r[1] + r[3]) / 2, r[3], r[3] + 1])
            }
        }
        2 => {
            // The chat's box (0x00482a96) and the games' (0x00482b06).
            if x {
                cx.rng.choice(&[0xE, 0xF, 0xDC, 0xDD, 0x200, 0x3F7, 0x3F8])
            } else {
                cx.rng.choice(&[0x256, 0x257, 0x280, 0x2C1, 0x2C2, 0x74, 0x75, 0x23B, 0x23C])
            }
        }
        _ => {
            // The list's rows (0x00481a1f).
            if x {
                cx.rng.choice(&[0xEC, 0xED, 0x200, 0x3C1, 0x3C2])
            } else {
                let row = cx.rng.randrange(0, ROWS + 1);
                cx.rng.choice(&[0x84, 0x85, 0x84 + 0x18 * row, 0x84 + 0x18 * row + 0x17, 0x231, 0x232])
            }
        }
    }
}

fn session_game(cx: &mut Cx) -> R<i64> {
    let at = cx.places["mp_session_game"];
    let made = cx.rng.random() < 0.7;
    if made {
        let g = game_bytes(cx, true);
        cx.st.write(at, &g);
    }
    cx.st.write(cx.places["mp_session_game_made"], &[u8::from(made)]);
    Ok(at)
}

/// The machines' records' kinds (mp_player::Kind, +0x630 from the global, the record's +0x634), of
/// records 1 to 8: open, closed, the AI, a person at the host's machine or at another's (0 to 4).
/// The global's own first dword is the barbarians' record's name, which no setup names: empty.
fn session_records(cx: &mut Cx) -> R<i64> {
    let records = cx.places["mp_player_records"];
    for p in 1..9 {
        cx.st.write(records + 0x63C * p + 0x630, &d(cx.rng.randrange(0, 5)));
    }
    Ok(0)
}

/// The session's address (mp_session_address), its name as the host's button makes it, a Net Name
/// and "'s game" (0x00481c3b), up to the field's 0xff characters; the global's first dword is its text's.
fn session_address(cx: &mut Cx) -> R<i64> {
    let at = cx.places["mp_session_address"];
    let tail = if cx.rng.random() < 0.15 { "x".repeat(0xE0) } else { String::new() };
    let name = format!("{}{}'s game", cx.rng.choice(&["Player", "Player 2", "Play"]), tail);
    let mut bytes = name.into_bytes();
    bytes.truncate(0xFF);
    bytes.push(0);
    cx.st.write(at, &bytes);
    Ok(i64::from(u32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]])))
}

/// GameSpy's staging room's object as its constructor leaves it (0x00496740): its vtables, its
/// sprites as their constructor leaves them, its pickers' vtables and its controls' slots.
fn staging(cx: &mut Cx) -> R<i64> {
    let at = cx.places["gamespy_staging"];
    let mut data = Sparse::new(0xA510 + 8 * 0x6D4);
    data.put(0, &d(cx.places["gamespy_staging_vtable"]));
    data.put(SURFACE, &d(cx.places["gamespy_staging_surface_vtable"]));
    for button in std::iter::once(0x574).chain((0..8).map(|k| 0xA510 + 0x6D4 * k)) {
        data.put(button, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    }
    for k in 0..11 {
        let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
        let bytes = read(cx, sprite, SPRITE_SIZE);
        data.put(0xC48 + SPRITE_SIZE * k, &bytes);
    }
    for k in 0..2 {
        data.put(0xE2C + 0x34C0 * k, &d(cx.places["gamespy_picker_vtable"]));
        data.put(0xE2C + 0x34C0 * k + 0x34BC, &d(0));
    }
    data.put(0x77AC, &d(table(cx, &[(0x124, "thiscall0")])?));
    // The field's text, none from its constructor (text_field_construct, civ3/ui/edit_field.cpp).
    data.put(0x77AC + FIELD_TEXT, &d(0));
    data.put(0x9150, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    cx.st.write_sparse(at, &data);
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-lobby" => int(lobby(cx, edge)?),
        "mp-lobby-surface" => int(lobby(cx, edge)? + SURFACE as i64),
        "mp-lobby-static" => {
            let at = lobby(cx, edge)?;
            int(word(cx, at))
        }
        "mp-lobby-memory" => int(cx.places["mp_lobby"]),
        "mp-lobby-game" => {
            let games = cx.ctx.get::<LobbyGames>().map(|g| g.shown.clone()).unwrap_or_default();
            int(if games.is_empty() { 0 } else { cx.rng.choice(&games) as i64 })
        }
        "mp-lobby-row" => int(cx.rng.randrange(0, ROWS)),
        "mp-lobby-shown" => {
            let scrolled = cx.ctx.get::<LobbyGames>().map(|g| g.scrolled).unwrap_or(0);
            int(scrolled + cx.rng.randrange(0, ROWS))
        }
        // A place of the games' scroll bar (its id 1, 0x0047e952; the chat's, 0, is opened only by
        // GameSpy's chat, 0x00482bfc), which its moves and the wheel's keep in its range (the games'
        // draw's, 0x00480f8a; 0x00482b1c).
        "mp-lobby-place" => {
            let shown = cx.ctx.get::<LobbyGames>().map(|g| g.shown.len() as i64).unwrap_or(0);
            int(cx.rng.randrange(0, (shown - ROWS).max(0) + 1))
        }
        "mp-lobby-x" => int(lobby_place(cx, true)),
        "mp-lobby-y" => int(lobby_place(cx, false)),
        "mp-lobby-key" => int(edge_or_choice(cx, edge, &[0xD, 0x1B, 0x41])),
        // A game by value, on the stack, as the list's fill passes a host's record (0x00481f3b).
        "mp-game" => {
            let ours = cx.rng.random() < 0.5;
            let g = game_bytes(cx, ours);
            Ok(Val::Words(g.chunks(4).map(|w| u32::from_le_bytes([w[0], w[1], w[2], w[3]]) as i64).collect()))
        }
        "mp-game-memory" => int(place(cx, GAME_SIZE as i64)?),
        "mp-session-game" => int(session_game(cx)?),
        "mp-session-records" => int(session_records(cx)?),
        "mp-session-address" => int(session_address(cx)?),
        "mp-player-record" => int(place(cx, 0x63C)?),
        "gamespy-staging" => int(staging(cx)?),
        "gamespy-staging-surface" => int(staging(cx)? + SURFACE as i64),
        "gamespy-staging-static" => {
            let at = staging(cx)?;
            int(word(cx, at))
        }
        "gamespy-staging-memory" => int(cx.places["gamespy_staging"]),
        "gamespy-picker" => {
            let at = place(cx, 0x34C0)?;
            cx.st.write(at, &d(cx.places["gamespy_picker_vtable"]));
            cx.st.write(at + 0x34BC, &d(0));
            int(at)
        }
        "gamespy-picker-memory" => int(place(cx, 0x34C0)?),
        _ => panic!("mp_lobby: no kind {base}"),
    }
}

const GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall2", "stdcall1", "window_run", "mp_nick_typed", "mp_joining_run", "gamespy_connecting_fails", "popup_text"];

pub fn module() -> Module {
    let names: Vec<&'static str> = distinct(&[GUESTS, drawing::GUEST_NAMES, engine_picker::GUESTS].concat());
    let names: &'static [&'static str] = names.leak();
    let kinds = vec![
        kind("mp-lobby", 3, names).wide().files(),
        kind("mp-lobby-surface", 3, names).wide().files(),
        kind("mp-lobby-static", 3, names).wide().files(),
        KindDecl::new("mp-lobby-memory", 1).wide(),
        KindDecl::new("mp-lobby-game", 1),
        KindDecl::new("mp-lobby-row", 1),
        KindDecl::new("mp-lobby-shown", 1),
        KindDecl::new("mp-lobby-place", 1),
        KindDecl::new("mp-lobby-x", 1),
        KindDecl::new("mp-lobby-y", 1),
        KindDecl::new("mp-lobby-key", 3),
        KindDecl::new("mp-game", 1),
        KindDecl::new("mp-game-memory", 1),
        KindDecl::new("mp-session-game", 1),
        KindDecl::new("mp-session-records", 1),
        KindDecl::new("mp-session-address", 1),
        KindDecl::new("mp-player-record", 1),
        kind("gamespy-staging", 1, names).wide(),
        kind("gamespy-staging-surface", 1, names).wide(),
        kind("gamespy-staging-static", 1, names).wide(),
        KindDecl::new("gamespy-staging-memory", 1).wide(),
        KindDecl::new("gamespy-picker", 1),
        KindDecl::new("gamespy-picker-memory", 1),
    ];
    common::module("mp_lobby", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
