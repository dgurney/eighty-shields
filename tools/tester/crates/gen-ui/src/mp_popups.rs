//! The network game's popups and the lobby's filters (civ3/ui/mp_joining.cpp, mp_waiting.cpp and
//! mp_filters.cpp), each its global's only instance: every caller passes the global (the lobby's join,
//! 0x0048223b; the setup screen's, 0x00486272 and 0x0048628c; the network poll's wait, 0x0046eaff; the
//! lobby's filters button, 0x00481756).
//!
//! - mp-joining: the join's popup at `mp_connecting`: its vtable's slots callbacks (its modal loop the
//!   model of its poll's end, mp_joining_run), its surface one of drawing's, its cancel button's
//!   images as an earlier set-up cut them, the connect's state as the network layer gives it (an
//!   HRESULT: under way, done or failed), the time of its set-up and the seconds counted since, up to
//!   the poll that ends it, the joins tried, and whether it connected or the player cancelled, as
//!   the set-up and the poll leave them (never both, mp_joining_run's comment).
//! - mp-joining-surface, mp-joining-static, mp-joining-memory: the same at its surface, the global
//!   for its static destructor, and the global before its constructor, which only its static
//!   constructor calls (0x0047aae5).
//! - mp-joining-key: ESC or another key.
//! - mp-join-player: the player's name that a join takes: the lobby's from conquests.ini's
//!   "Net Name" (0x00482211), or the setup screen's (0x0048628b, 0x0048626d), up to 0x103 bytes.
//! - mp-join-game: the lobby's game the join takes, an index of its list's 0x800 (0x00482110 passes
//!   its selection, which the list's click sets below 0x7ff, 0x00481aab to 0x00481abe).
//! - mp-waiting: the wait's popup at `mp_wait_dialog`: its slots callbacks, its surface, its drop
//!   button (shown or not), the player it waits on or all (-1), and its clock; mp-waiting-surface,
//!   mp-waiting-static and mp-waiting-memory as the join's.
//! - mp-waiting-names: the players' records' names, which the wait's draw reads of the player it
//!   waits on.
//! - mp-filters: the filters at `mp_filters`: its slots callbacks, its surface, its background, its
//!   buttons, its ping's picker (its drop list's parts), its boxes' places as the set-up gives them,
//!   their checks, the ping and the box under the pointer; mp-filters-surface, mp-filters-static and
//!   mp-filters-memory as the join's.
//! - mp-filters-picker: the filters' ping picker, whose choice is one of its three or none.
//! - mp-filters-x, mp-filters-y: a place on the filters: mostly in or at the edges of a box.
//! - mp-filters-key: RETURN, ESC or another key.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::engine_picker::{self, picker_at};
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_files::hall_of_fame::free_stream;
use civ3_gen_files::saves::set_file;
use civ3_gen_stubs::files_stubs::{ATTR_NORMAL, FS_FAIL};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

use crate::governor::popup_frame_art;

const SURFACE: usize = 0x274;
const SURFACE_SIZE: usize = 0x2B8;
const BUTTON: usize = 0x574;
const BUTTON_STYLE: usize = 0xA0;
const SPRITE_SIZE: usize = 0x2C;

// The join's popup (civ3/include/civ3/ui/mp_joining.h).
const JOINING_SIZE: usize = 0xCF0;
const JOINING_SPRITES: usize = 0xC48;
const JOINING_CONNECT: usize = 0xCDC;
const JOINING_STARTED: usize = 0xCE0;
const JOINING_SECONDS: usize = 0xCE4;
const JOINING_ATTEMPTS: usize = 0xCE8;
const JOINING_CONNECTED: usize = 0xCEC;

// The wait's popup (civ3/include/civ3/ui/mp_waiting.h).
const WAITING_SIZE: usize = 0xCE8;
const WAITING_SPRITES: usize = 0xC48;
const WAITING_PLAYER: usize = 0xCCC;
const WAITING_STARTED: usize = 0xCE0;
const WAITING_SECONDS: usize = 0xCE4;
const RECORD_SIZE: i64 = 0x63C;

// The filters (civ3/include/civ3/ui/mp_filters.h).
const FILTERS_SIZE: usize = 0x4B18;
const FILTERS_BACKGROUND: usize = 0x574;
const FILTERS_OK: usize = 0x5A0;
const FILTERS_CANCEL: usize = 0xC74;
const FILTERS_PICKER: usize = 0x1348;
const FILTERS_BOXES: usize = 0x4A10;
const FILTERS_CHECKED: usize = 0x4B00;
const FILTERS_PING: usize = 0x4B10;
const FILTERS_HOVERED: usize = 0x4B14;
/// The boxes' tops by their place in `boxes` (mp_filters_setup, 0x0047b8ba to 0x0047b9a5): x 0xf8 to
/// 0x1de, 0xe high.
const BOX_TOPS: [i64; 15] = [0xB5, 0xCC, 0x13C, 0x124, 0x10C, 0x181, 0x198, 0x1AF, 0x1F9, 0x211, 0x229, 0x240, 0x257, 0x26E, 0x285];

/// The connect's states: under way (DPNSUCCESS_PENDING), done, and failed (0x0049aed1's
/// 0x80158370, another error).
const CONNECT_STATES: [i64; 4] = [0x0015_800E, 0, 0x8015_8370, 0x8000_4005];

/// The form's surface, one of drawing's, with its vtable's slot 0 and its font; its jgl surface none
/// now and then (before the window is made).
pub(crate) fn surface(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0..4].copy_from_slice(&d(table(cx, &[(0, "thiscall1")])?));
    if cx.rng.random() < 0.1 {
        bytes[4..8].copy_from_slice(&d(0));
    }
    data.put(SURFACE, &bytes);
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    Ok(())
}

/// Three sprites of drawing's at `at`: the button's images.
pub(crate) fn sprites(cx: &mut Cx, data: &mut Sparse, at: usize) -> R<()> {
    for k in 0..3 {
        let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
        let bytes = read(cx, sprite, SPRITE_SIZE);
        data.put(at + SPRITE_SIZE * k, &bytes);
    }
    Ok(())
}

pub(crate) fn joining(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["mp_connecting"];
    popup_frame_art(cx)?;
    let mut data = Sparse::new(JOINING_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "mp_joining_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(BUTTON, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    sprites(cx, &mut data, JOINING_SPRITES)?;
    surface(cx, &mut data)?;
    let connect = match edge {
        Some(e) => CONNECT_STATES[e % CONNECT_STATES.len()],
        None => cx.rng.choice(&CONNECT_STATES),
    };
    data.put(JOINING_CONNECT, &d(connect));
    data.put(JOINING_STARTED, &d(cx.rng.getrandbits(32)));
    data.put(JOINING_SECONDS, &d(cx.rng.choice(&[0, 1, 19, 20, 21])));
    data.put(JOINING_ATTEMPTS, &d(cx.rng.choice(&[0, 1, 2, 7])));
    // Connected from the set-up on, until the poll or a cancel clears it.
    let state: [u8; 2] = match cx.rng.randrange_to(3) {
        0 => [1, 0],
        1 => [0, 0],
        _ => [0, 1],
    };
    data.put(JOINING_CONNECTED, &state);
    cx.st.write_sparse(at, &data);
    Ok(at)
}

fn waiting(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["mp_wait_dialog"];
    popup_frame_art(cx)?;
    let mut data = Sparse::new(WAITING_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(BUTTON, &d(table(cx, &[(0x4, "thiscall1")])?));
    // The drop button shown or not (the window's style, Window::open_style), which the poll asks.
    data.put(BUTTON + BUTTON_STYLE, &d(cx.rng.choice(&[0, 4, 5])));
    sprites(cx, &mut data, WAITING_SPRITES)?;
    surface(cx, &mut data)?;
    // The player it waits on: the network poll's of a machine's record (0x0046eaf9), 1 to 8, or all.
    let player = match edge {
        Some(0) => -1,
        Some(_) => cx.rng.randrange(1, 9),
        None => cx.rng.choice(&[-1, 1, 2, 5, 8]),
    };
    data.put(WAITING_PLAYER, &d(player));
    let started = cx.rng.getrandbits(32);
    data.put(WAITING_STARTED, &d(started));
    data.put(WAITING_SECONDS, &d(cx.rng.choice(&[0, 1, 29, 30, 31, 59, 60, 61])));
    // The poll's two reads of timeGetTime, now and then at the half minute or the minute since the
    // set-up, where the poll's tests (0x0047de05, 0x0047de30) are.
    if cx.ctx.function == "mp_waiting_poll" && cx.rng.random() < 0.6 {
        let now = (started + cx.rng.choice(&[30_000, 30_999, 60_000, 60_500, 29_999])) & 0xFFFF_FFFF;
        cx.ctx.first_results = vec![now, now];
    }
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The players' records' names, of players 1 to 8 (the custom leader's name, at a record's start):
/// short ones and some too wide for the wait's line.
fn names(cx: &mut Cx) -> R<i64> {
    let records = cx.places["mp_player_records"];
    for p in 1..9 {
        let n = if cx.rng.random() < 0.3 { cx.rng.randrange(40, 80) } else { cx.rng.randrange(0, 16) };
        let mut name: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcWXYZ019 _")).collect();
        name.push(0);
        cx.st.write(records + RECORD_SIZE * p, &name);
    }
    Ok(records)
}

pub(crate) fn filters(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["mp_filters"];
    let mut data = Sparse::new(FILTERS_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    for button in [FILTERS_OK, FILTERS_CANCEL] {
        data.put(button, &d(table(cx, &[(0x4, "thiscall1"), (0x124, "thiscall0")])?));
    }
    let background = drawing::value_int(cx, "drawing-sprite", None)?;
    let bytes = read(cx, background, SPRITE_SIZE);
    data.put(FILTERS_BACKGROUND, &bytes);
    surface(cx, &mut data)?;
    cx.st.write_sparse(at, &data);
    // The ping's picker, its three choices' ids as the set-up adds them (0x0047bc76 to 0x0047bd20),
    // and its vtable the filters' (0x0047b62c).
    let picker = at + FILTERS_PICKER as i64;
    picker_at(cx, picker, None, true, Some(&[0, 1, 2]))?;
    cx.st.write32(picker, cx.places["mp_filters_picker_vtable"]);
    let mut data = Sparse::new(FILTERS_SIZE);
    // The boxes' places as the set-up gives them, or the global's zeros before it.
    for (k, top) in BOX_TOPS.iter().enumerate() {
        let r = if edge == Some(0) { [0; 4] } else { [0xF8, *top, 0x1DE, top + 0xE] };
        data.put(FILTERS_BOXES + 0x10 * k, &words(&r));
    }
    // The background's read: the install's art has it (pcx_read's stub: consts::PCX_HOLD), into a jgl
    // surface of the drawing world's, whose slots give its size; now and then the read fails.
    if cx.ctx.function == "mp_filters_load_background" || cx.ctx.function == "mp_filters_run" {
        cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
        let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
        let jgl = word(cx, surface + 4);
        cx.st.write32(HOF_IMAGE, jgl);
    }
    let checked: Vec<u8> = (0..15).map(|_| cx.rng.randrange_to(2) as u8).collect();
    data.put(FILTERS_CHECKED, &checked);
    data.put(FILTERS_PING, &d(cx.rng.randrange(0, 3)));
    data.put(FILTERS_HOVERED, &d(cx.rng.randrange(-1, 15)));
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// A place on the filters: in or at the edges of a box, or anywhere on the screen.
fn filters_place(cx: &mut Cx, x: bool) -> i64 {
    if cx.rng.random() < 0.15 {
        return cx.rng.randrange_to(if x { 0x400 } else { 0x300 });
    }
    if x {
        cx.rng.choice(&[0xF7, 0xF8, 0x150, 0x1DE, 0x1DF])
    } else {
        let top = cx.rng.choice(&BOX_TOPS);
        cx.rng.choice(&[top - 1, top, top + 7, top + 0xE, top + 0xF])
    }
}

/// The player's name of a join: none, a short name or a long one. The setup screen's Direct IP join
/// formats it into a line of 0x100 bytes in its frame (0x0047af15), "IP is %s, name is %s\n" with
/// the address, which an address and a name of 239 characters or more together overrun.
fn player_name(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(0) => 0,
        Some(_) => 0x3F,
        None => cx.rng.randrange(1, 21),
    };
    let mut name: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcXYZ019_ ")).collect();
    name.push(0);
    place_bytes(cx, &name)
}

/// The stdio world's IPLogfile.txt of a Direct IP join: none (fopen's "a+" makes it), there with a
/// line, or the world failing the open.
pub(crate) fn ip_log(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    let w = cx.world.as_deref_mut().expect("the Direct IP's kind has the stdio world");
    let e = match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(3) as usize,
    };
    cx.st.write32(w.fs + FS_FAIL, if e == 2 { 1 } else { 0 });
    free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
    if e == 1 {
        let room: Vec<usize> = (0..w.files.len()).filter(|i| w.records[*i].2 >= 0x40).collect();
        if !room.is_empty() {
            let i = cx.rng.choice(&room);
            set_file(cx.st, w, i, Some(b"IP is 1.2.3.4, name is x\r\n"), Some(b"IPLogfile.txt"), Some(ATTR_NORMAL));
        }
    }
    Ok(())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-joining" => int(joining(cx, edge)?),
        "mp-joining-surface" => int(joining(cx, edge)? + SURFACE as i64),
        "mp-joining-static" => {
            let at = joining(cx, edge)?;
            int(word(cx, at))
        }
        "mp-joining-memory" => int(cx.places["mp_connecting"]),
        "mp-joining-key" => int(match edge {
            Some(e) => [0x1B, 0xD][e],
            None => cx.rng.choice(&[0x1B, 0xD, 0x41]),
        }),
        "mp-join-player" => int(player_name(cx, edge)?),
        "mp-join-game" => int(match edge {
            Some(0) => 0,
            Some(_) => 0x7FE,
            None => cx.rng.randrange(0, 0x7FF),
        }),
        "mp-waiting" => int(waiting(cx, edge)?),
        "mp-waiting-surface" => int(waiting(cx, edge)? + SURFACE as i64),
        "mp-waiting-static" => {
            let at = waiting(cx, edge)?;
            int(word(cx, at))
        }
        "mp-waiting-memory" => int(cx.places["mp_wait_dialog"]),
        "mp-waiting-names" => int(names(cx)?),
        "mp-filters" => int(filters(cx, edge)?),
        "mp-filters-surface" => int(filters(cx, edge)? + SURFACE as i64),
        "mp-filters-static" => {
            let at = filters(cx, edge)?;
            int(word(cx, at))
        }
        "mp-filters-memory" => int(cx.places["mp_filters"]),
        "mp-filters-picker" => int(filters(cx, edge)? + FILTERS_PICKER as i64),
        "mp-filters-x" => int(filters_place(cx, true)),
        "mp-filters-y" => int(filters_place(cx, false)),
        "mp-filters-key" => int(match edge {
            Some(e) => [0x1B, 0xD, 0x41][e],
            None => cx.rng.choice(&[0x1B, 0xD, 0x41]),
        }),
        _ => panic!("mp_popups: no kind {base}"),
    }
}

const GUESTS: &[&str] = &["thiscall0", "thiscall1", "mp_joining_run", "window_run"];

pub fn module() -> Module {
    let names: Vec<&'static str> = distinct(&[GUESTS, drawing::GUEST_NAMES, engine_picker::GUESTS].concat());
    let names: &'static [&'static str] = names.leak();
    let kinds = vec![
        kind("mp-joining", CONNECT_STATES.len() as i64, names),
        kind("mp-joining-surface", CONNECT_STATES.len() as i64, names),
        kind("mp-joining-static", CONNECT_STATES.len() as i64, names),
        KindDecl::new("mp-joining-memory", 1),
        KindDecl::new("mp-joining-key", 2),
        KindDecl::new("mp-join-player", 2),
        KindDecl::new("mp-join-game", 2),
        kind("mp-waiting", 2, names),
        kind("mp-waiting-surface", 2, names),
        kind("mp-waiting-static", 2, names),
        KindDecl::new("mp-waiting-memory", 1),
        KindDecl::new("mp-waiting-names", 1),
        kind("mp-filters", 2, names).wide(),
        kind("mp-filters-surface", 2, names).wide(),
        kind("mp-filters-static", 2, names).wide(),
        KindDecl::new("mp-filters-memory", 1).wide(),
        kind("mp-filters-picker", 2, names).wide(),
        KindDecl::new("mp-filters-x", 1),
        KindDecl::new("mp-filters-y", 1),
        KindDecl::new("mp-filters-key", 3),
    ];
    common::module("mp_popups", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
