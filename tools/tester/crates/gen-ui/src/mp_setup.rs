//! The network game's setup, its messages and the files it transfers (civ3/net/,
//! civ3/include/civ3/net/session.h, setup_messages.h): the players' records, the staging screen
//! (the global mp_session), the setup (the global mp_setup) and the setup's messages, made once a
//! state and read by the kinds, as a session of the staging screen leaves them.
//!
//! - mp-records (the global mp_player_records): the nine records from the dword before it (their
//!   DirectPlay ids): each played by nobody, closed, the AI, a person at the host's machine or a
//!   machine's (the record's constructor's kinds, mp_player.h), with a machine's id or none, its
//!   name, its civilization (none, one of the RACE records or the count, a random one), the leader
//!   it takes (1 to the scenario's LEAD records), its slot and its ready state. Every byte is set,
//!   as a record's texts are copied whole by the messages of records: zeros past each text, as the
//!   global's zeros and the records' resets leave them.
//! - mp-local-id (the global mp_local_id): this machine's DirectPlay id: a record's, mostly, or one
//!   no record has (a machine not yet in the records).
//! - mp-by-machine (the global mp_object+0x1c): whether mp_local_player_slot finds this machine's
//!   record by its id rather than taking the screen player.
//! - mp-session (ecx): the staging screen: its vtable's slots (Window's open, close, run,
//!   end_modal and refresh), its flags and its dues to each record (net/mp_session.h), its log's
//!   ring and scroll bar, the slots' widgets and pickers, the chat's field, the times of its last
//!   send, poll and countdown.
//! - mp-setup (the global mp_setup): the host's setup, every byte: its type and kind, the map's
//!   choices, the saved game and the address, the rules, the speed, the count of machines, the
//!   limits and the version.
//! - mp-slot: a record's slot, 0 to 8.
//! - mp-id: a DirectPlay id: a record's, this machine's or a new machine's.
//! - mp-name: a machine's player's name, as DirectPlay gives it.
//! - mp-line: a line of the log: a machine's joining, a chat's text.
//! - mp-setup-message: a setup message (net/setup_messages.h) of a kind the staging screen's poll
//!   passes on, as its sender builds it.
//! - mp-records-message: a message of every record, and mp-record-out a record's room.
//! - mp-file-data, mp-file-size: a received file's bytes and their count.
//! - mp-scenario-path: a scenario's path, as its message carries it; mp-temp-path: a temporary
//!   scenario's path, none, "" or one.
//! - mp-connecting: the Direct IP join's popup; mp-address: an address, as the join's field gives it.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_stubs::consts::POPUP_FORM;
use civ3_gen_stubs::guest::{cat, g, l, Guest, RESULT};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_files::saves::set_file;
use civ3_gen_stubs::files_stubs::{ATTR_DIRECTORY, ATTR_READONLY, FS_FAIL, IOINFO_BLOCK, PIOINFO_ENTRIES};
use civ3_gen_world::cx::Cx;

/// A record's fields (civ3/include/civ3/net/mp_player.h), from its id.
const RECORD: i64 = 0x63C;
const RECORDS: usize = 9;
/// All the records, one per player; those past the setup's nine as mp_player_records_clear
/// leaves them (0x00485870), which nothing of the setup's changes.
const ALL_RECORDS: usize = 32;
const R_NAME: usize = 0x004;
const R_SLOT: usize = 0x620;
const R_READY: usize = 0x624;
const R_628: usize = 0x628;
const R_CIV: usize = 0x62C;
const R_PLAYER: usize = 0x630;
const R_KIND: usize = 0x634;
/// The kinds of player of a record.
const OPEN: i64 = 0;
const CLOSED: i64 = 1;
const AI: i64 = 2;
const PERSON: i64 = 3;
const REMOTE: i64 = 4;

/// The staging screen's fields (civ3/include/civ3/net/mp_session.h).
mod session {
    pub const FROM_SAVE: i64 = 0xCCC;
    pub const UNKNOWN_CCD: i64 = 0xCCD;
    pub const SENDS_SCENARIO: i64 = 0xCCF;
    pub const SEND_SETUP: i64 = 0x25110;
    pub const SLOT_WIDGETS: i64 = 0x25584;
    pub const SLOT_WIDGET: i64 = 0x6D4;
    pub const CIV_PICKERS: i64 = 0x292F8;
    pub const PICKER: i64 = 0x34C0;
    pub const SCREEN_PICKERS: i64 = 0xCD0;
    pub const SPEED_PICKER: i64 = 0x7650;
    pub const CHAT_FIELD: i64 = 0x5DEF8;
    pub const LOG_SCROLL: i64 = 0x5F89C;
    pub const OWES_FILES: i64 = 0x62104;
    pub const COUNTING_DOWN: i64 = 0x6210D;
    pub const SETUP_CHANGED: i64 = 0x6210E;
    pub const REDRAW: i64 = 0x62110;
    pub const LEAVING: i64 = 0x62111;
    pub const CUSTOM_RULES: i64 = 0x62112;
    pub const OWES_SCENARIO: i64 = 0x62113;
    pub const OWES_SAVE_QUERY: i64 = 0x6211C;
    pub const SETUP_LOAD_PATH: i64 = 0x72E2C;
    pub const LOG_FIRST: i64 = 0x73F30;
    pub const LOG_NEXT: i64 = 0x73F34;
    pub const LOG_COUNT: i64 = 0x73F38;
    pub const COUNTDOWN_BEGAN: i64 = 0x73F48;
    pub const LAST_POLL: i64 = 0x73F4C;
    pub const COUNTDOWN_SECONDS: i64 = 0x73F54;
    pub const OWES_RECORD: i64 = 0x73F58;
    pub const LAST_SEND: i64 = 0x73F68;
    pub const JOINED: i64 = 0x73F6C;
    pub const JOINED_AT: i64 = 0x73F78;
    pub const READY: i64 = 0x73F9C;
}

/// The setup's fields (civ3/include/civ3/net/mp_setup.h).
const SETUP_SIZE: usize = 0x390;
const S_LOAD_PATH: usize = 0x130;
const S_SESSION_ADDRESS: usize = 0x23C;
const S_VERSION_MAJOR: usize = 0x350;
/// The game's version (globals version_major, version_minor), which the exe's data holds: 1.22.
const VERSION: (i64, i64) = (1, 0x16);

/// The message's head, its kind and its sender (net/message.h).
const HEAD: usize = 0x30;

/// The window slots that the setup's code calls on the screen, its slots' widgets and its log's
/// scroll bar (Window::Slot): open (how), close, run (flags, a, 0), end_modal and refresh.
const WINDOW_SLOTS: &[(i64, &str)] =
    &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x110, "thiscall3"), (0x114, "thiscall0"), (0x124, "thiscall0")];

/// "mp-file-data"'s bytes, which mp-file-size counts.
struct FileBytes(i64);

#[derive(Clone)]
struct Rec {
    id: i64,
    kind: i64,
    civ: i64,
    player: i64,
    slot: i64,
    ready: bool,
    name: Vec<u8>,
}

/// The world of one state.
#[derive(Clone)]
pub struct MpWorld {
    records: Vec<Rec>,
    local_id: i64,
    by_machine: bool,
}

/// A name as DirectPlay gives a machine's player: a few letters, now and then one of
/// player_leader_name's stub's ("L0" to "L7"), which the saved game's players are matched by.
fn name(cx: &mut Cx) -> Vec<u8> {
    match cx.rng.randrange_to(4) {
        0 => format!("L{}", cx.rng.randrange_to(8)).into_bytes(),
        1 => b"".to_vec(),
        _ => {
            let n = cx.rng.randrange(1, 0x20) as usize;
            (0..n).map(|_| cx.rng.randrange(0x41, 0x7B) as u8).collect()
        }
    }
}

/// The most characters of a Direct IP join's address and name together that its log's line holds in the
/// original's 0x100 bytes with "IP is , name is \n" and its NUL (mp_connect_direct, 0x0047af15).
const JOIN_MOST: i64 = 0x100 - 18;

/// The length of the name that mp-join-name gave, which bounds the address after it.
struct JoinName(i64);

fn join_text(cx: &mut Cx, n: i64, letters: &[u8]) -> Vec<u8> {
    (0..n).map(|_| cx.rng.choice(letters)).collect()
}

pub fn world(cx: &mut Cx) -> MpWorld {
    if let Some(w) = cx.ctx.get::<MpWorld>() {
        return w.clone();
    }
    let setup = crate::player_setup::world(cx);
    let leaders = setup.leaders.len().max(1) as i64;
    let civs = setup.count;
    let mut records = Vec::with_capacity(RECORDS);
    for k in 0..RECORDS as i64 {
        // The barbarians' record no machine holds and nobody plays.
        let kind = if k == 0 { OPEN } else { cx.rng.choice(&[OPEN, CLOSED, AI, PERSON, REMOTE, REMOTE]) };
        let id = if k == 0 || cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
        let civ = match cx.rng.randrange_to(4) {
            0 => -1,
            1 => civs,
            _ => cx.rng.randrange(1, civs.max(2)),
        };
        let player = cx.rng.randrange(1, leaders + 1);
        let slot = if cx.rng.random() < 0.8 { k } else { -1 };
        let ready = cx.rng.random() < 0.5;
        let name = name(cx);
        records.push(Rec { id, kind, civ, player, slot, ready, name });
    }
    let held: Vec<i64> = records.iter().skip(1).map(|r| r.id).filter(|id| *id != 0).collect();
    let local_id = if !held.is_empty() && cx.rng.random() < 0.8 { cx.rng.choice(&held) } else { cx.rng.randrange(1, 0x1_0000_0000) };
    let by_machine = cx.rng.random() < 0.6;
    let w = MpWorld { records, local_id, by_machine };
    cx.ctx.set(w.clone());
    w
}

/// The records' bytes from the global, the first record's id apart (the dword before it).
fn records(w: &MpWorld) -> (i64, Sparse) {
    records_of(w, ALL_RECORDS)
}

/// The first `n` records' bytes so.
fn records_of(w: &MpWorld, n: usize) -> (i64, Sparse) {
    let reset = Rec { id: 0, kind: OPEN, civ: -1, player: 1, slot: -1, ready: false, name: Vec::new() };
    let mut s = Sparse::new(RECORD as usize * n - 4);
    for (k, r) in w.records.iter().chain(std::iter::repeat(&reset)).take(n).enumerate() {
        let mut bytes = vec![0u8; RECORD as usize];
        bytes[0..4].copy_from_slice(&d(r.id));
        let n = r.name.len().min(0x103);
        bytes[R_NAME..R_NAME + n].copy_from_slice(&r.name[..n]);
        bytes[R_SLOT..R_SLOT + 4].copy_from_slice(&d(r.slot));
        bytes[R_READY] = u8::from(r.ready);
        bytes[R_628..R_628 + 4].copy_from_slice(&d(2));
        bytes[R_CIV..R_CIV + 4].copy_from_slice(&d(r.civ));
        bytes[R_PLAYER..R_PLAYER + 4].copy_from_slice(&d(r.player));
        bytes[R_KIND..R_KIND + 4].copy_from_slice(&d(r.kind));
        let at = k * RECORD as usize;
        if k == 0 {
            s.put(0, &bytes[4..]);
        } else {
            s.put(at - 4, &bytes);
        }
    }
    (w.records[0].id, s)
}

/// A picker as the setup's code finds it: its flags (with its popup or not), its popup's vtable
/// with the close (slot 8) where it has one, else its drop list's vbtable, whose entry 4 places the
/// list's form, a form with the close.
fn picker(cx: &mut Cx, at: i64) -> R<()> {
    const POPUP: i64 = 0x24;
    const DROP_LIST_VBPTR: i64 = 0x2DBC;
    let popup = cx.rng.random() < 0.5;
    let flags = (if popup { 4 } else { 0 }) | (cx.rng.randrange_to(2) << 1);
    cx.st.write(at + 5, &[flags as u8]);
    if popup {
        write_table(cx, at + POPUP, &[(0x8, "thiscall0")])?;
    } else {
        // The form at the vbtable's entry 4 from the vbptr: the list box's form, 8 bytes on.
        let vbtable = place(cx, 0xC)?;
        cx.st.write(vbtable, &words(&[0, 8, 0x10]));
        cx.st.write32(at + DROP_LIST_VBPTR, vbtable);
        write_table(cx, at + DROP_LIST_VBPTR + 8, &[(0x8, "thiscall0")])?;
    }
    Ok(())
}

/// The staging screen, at the global.
fn session_object(cx: &mut Cx, edge: Option<usize>, popup_size: i64) -> R<i64> {
    use session::*;
    let s = cx.places["mp_session"];
    write_table(cx, s, WINDOW_SLOTS)?;
    let bit = |cx: &mut Cx, p: f64| u8::from(cx.rng.random() < p);
    for at in [FROM_SAVE, UNKNOWN_CCD, SENDS_SCENARIO, SEND_SETUP, COUNTING_DOWN, SETUP_CHANGED, REDRAW, LEAVING, CUSTOM_RULES] {
        let b = bit(cx, 0.4);
        cx.st.write(s + at, &[b]);
    }
    for at in [OWES_FILES, OWES_SCENARIO, OWES_SAVE_QUERY, OWES_RECORD, JOINED, READY] {
        let flags: Vec<u8> = (0..RECORDS).map(|_| bit(cx, 0.4)).collect();
        cx.st.write(s + at, &flags);
    }
    let times: Vec<i64> = (0..RECORDS).map(|_| cx.rng.randrange(0, 0x1_0000_0000)).collect();
    cx.st.write(s + JOINED_AT, &words(&times));
    for at in [LAST_SEND, LAST_POLL, COUNTDOWN_BEGAN] {
        let t = cx.rng.randrange(0, 0x1_0000_0000);
        cx.st.write32(s + at, t);
    }
    let seconds = cx.rng.choice(&[-1, 0, 4, 5, 9, 10]);
    cx.st.write32(s + COUNTDOWN_SECONDS, seconds);
    // The log's ring, its indices within it (mp_session_add_line's modulo of 0x100): its first and
    // next lines from 0 on, a few apart, none to the whole ring, and its count up to 0xff.
    let e = edge.unwrap_or(cx.rng.randrange_to(4) as usize);
    let first = match e % 4 {
        0 => 0,
        1 => 0xFF,
        _ => cx.rng.randrange_to(0x100),
    };
    let shown = match e % 4 {
        0 => cx.rng.randrange_to(5),
        1 => cx.rng.randrange(0xF8, 0x100),
        _ => cx.rng.randrange_to(0x100),
    };
    cx.st.write32(s + LOG_FIRST, first);
    cx.st.write32(s + LOG_NEXT, (first + shown) % 0x100);
    let count = cx.rng.choice(&[0, shown, 0xFE, 0xFF]);
    cx.st.write32(s + LOG_COUNT, count);
    // The log's scroll bar: a window of the slots, and no edit field's (scroll_bar_set_position's
    // stub's mark at +0x298, which only an edit field's bar has).
    write_table(cx, s + LOG_SCROLL, WINDOW_SLOTS)?;
    cx.st.write32(s + LOG_SCROLL + 0x298, 0);
    // The slots' widgets, by record.
    for k in 0..RECORDS as i64 {
        write_table(cx, s + SLOT_WIDGETS + SLOT_WIDGET * k, WINDOW_SLOTS)?;
    }
    // The screen's eleven pickers, and each slot's two.
    for k in 0..11 {
        picker(cx, s + SCREEN_PICKERS + PICKER * k)?;
    }
    for k in 0..16 {
        picker(cx, s + CIV_PICKERS + PICKER * k)?;
    }
    // The setup's saved game as the last setup message gave it.
    let path: &[u8] = *cx.rng.choice_ref(&[&b"\0"[..], b"Saves\\game.SAV\0", b"Saves\\other.SAV\0"]);
    cx.st.write(s + SETUP_LOAD_PATH, path);
    // The chat's field (civ3/include/civ3/ui/text_field.h): its redraw (slot 0x124), its text, of
    // its length at most, empty now and then, and the length.
    write_table(cx, s + CHAT_FIELD, &[(0x124, "thiscall0")])?;
    let length = cx.rng.choice(&[0x40, 0x100]);
    let n = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, length + 1) } as usize;
    let mut chat: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x20, 0x7F) as u8).collect();
    chat.resize(length as usize + 1, 0);
    let text = place_bytes(cx, &chat)?;
    cx.st.write32(s + CHAT_FIELD + 0x1934, text);
    cx.st.write32(s + CHAT_FIELD + 0x193C, length);
    // The speed's picker's drop list: its vbtable, whose entry 8 places its list's part, and the
    // part's rows (a name list: name_list_clear's stub reads its first, +8).
    let vbtable = place(cx, 0xC)?;
    cx.st.write(vbtable, &words(&[0, 8, 0x100]));
    cx.st.write32(s + SPEED_PICKER + 0x2DBC, vbtable);
    cx.st.write32(s + SPEED_PICKER + 0x2DBC + 0x100 + 0xC0 + 8, 0);
    // The game's popup that get_popup_form's stub gives, which the game always has: a popup of
    // its text (slot 0x170) and its close. Only the handler shows it, and popup_show's stub writes
    // its +0x1fd8 (mp-session-shown); the others' tables fit the data region beside a smaller one.
    let popup = place(cx, popup_size)?;
    cx.st.write_zeros(popup, popup_size);
    write_table(cx, popup, &[(0x8, "thiscall0"), (0x170, "thiscall6")])?;
    cx.st.write32(POPUP_FORM, popup);
    Ok(s)
}

/// The setup's kinds that the staging screen's poll passes on (net/message.h), and the
/// messages of the setup's handler's tests: one of each by the edges.
const SETUP_KINDS: [i64; 14] = [1, 2, 3, 4, 5, 6, 7, 8, 0x4C, 0x4D, 0x69, 0x6A, 0x6F, 0x70];

/// A setup message as its sender builds it (net/setup_messages.h): its head's size, kind and
/// sender, and the fields that its kind's sender writes.
fn setup_message(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let kind = match edge {
        Some(e) => SETUP_KINDS[e % SETUP_KINDS.len()],
        None => cx.rng.choice(&SETUP_KINDS),
    };
    let w = world(cx);
    let slot = cx.rng.randrange_to(RECORDS as i64);
    let mut body: Vec<u8> = Vec::new();
    match kind {
        1 => {
            let (_, recs) = records_of(&w, RECORDS);
            let all = read_sparse(&recs);
            let mut rec = vec![0u8; RECORD as usize];
            // The record of the slot, its id first (the dword before the global's bytes).
            rec[0..4].copy_from_slice(&d(w.records[slot as usize].id));
            let at = slot as usize * RECORD as usize;
            if slot == 0 {
                rec[4..].copy_from_slice(&all[0..RECORD as usize - 4]);
            } else {
                rec.copy_from_slice(&all[at - 4..at - 4 + RECORD as usize]);
            }
            rec[R_SLOT..R_SLOT + 4].copy_from_slice(&d(slot));
            body = rec;
        }
        2 => body = read_sparse(&setup(cx)),
        4 => {
            let n = cx.rng.randrange_to(0x104) as usize;
            let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(1, 0x100) as u8).collect();
            text.resize(0x104, 0);
            body = text;
            body.extend(d(cx.rng.choice(&[0x80000000, 0x80007FD9, 0])));
        }
        5 | 0x69 => body = d(slot).to_vec(),
        6 => {
            let n = cx.rng.randrange_to(0x40) as usize;
            body = cx.rng.randbytes(n);
        }
        0x4C => {
            let n = cx.rng.randrange_to(0x40) as usize;
            body.extend(d(cx.rng.randrange_to(2)));
            body.extend(d(n as i64));
            body.extend(cx.rng.randbytes(n));
            body.push(0);
        }
        0x4D => {
            let n = cx.rng.randrange_to(0x40) as usize;
            let mut path = b"Scenarios\\x.biq".to_vec();
            path.resize(0x104, 0);
            body.extend(path);
            body.extend(d(n as i64));
            body.extend(cx.rng.randbytes(n));
            body.push(0);
        }
        0x6A => {
            let (id0, recs) = records_of(&w, RECORDS);
            body.extend(d(id0));
            body.extend(read_sparse(&recs));
        }
        0x6F => {
            let mut path = b"Saves\\game.SAV".to_vec();
            path.resize(0x104, 0);
            body.extend(path);
            body.extend(cx.rng.randbytes(16));
        }
        0x70 => {
            body.extend(d(cx.rng.randrange(1, RECORDS as i64)));
            body.extend([cx.rng.randrange_to(2) as u8, 0, 0, 0]);
        }
        _ => {}
    }
    let size = HEAD + body.len();
    let mut m = vec![0u8; size];
    m[0..4].copy_from_slice(&d(size as i64));
    m[4..8].copy_from_slice(&d(kind));
    // The sender's slot, which mp_message_send writes (a record's own sends it, kind 1).
    let from = if kind == 1 && cx.rng.random() < 0.6 { slot } else { cx.rng.randrange_to(RECORDS as i64) };
    m[0x10..0x14].copy_from_slice(&d(from));
    m[HEAD..].copy_from_slice(&body);
    place_bytes(cx, &m)
}

/// The setup, every byte, as the host's setup screen and a setup message leave it.
fn setup(cx: &mut Cx) -> Sparse {
    let mut b = vec![0u8; SETUP_SIZE];
    let put = |b: &mut Vec<u8>, at: usize, v: i64| b[at..at + 4].copy_from_slice(&d(v));
    put(&mut b, 0, cx.rng.choice(&[0, 1, 2, 3, 4]));
    put(&mut b, 4, cx.rng.choice(&[0, 1, 2, 3]));
    put(&mut b, 8, cx.rng.randrange_to(3));
    for (at, lo, hi) in [(0xC, -1, 5), (0x10, -2, 6), (0x14, -1, 5), (0x18, -1, 6), (0x1C, -1, 5), (0x20, -1, 5), (0x24, -1, 6)] {
        let v = cx.rng.randrange(lo, hi);
        put(&mut b, at, v);
    }
    let seed = cx.rng.randrange(0, 0x1_0000_0000);
    put(&mut b, 0x28, seed);
    let path: &[u8] = *cx.rng.choice_ref(&[&b""[..], b"Saves\\game.SAV", b"Saves\\other.SAV"]);
    b[S_LOAD_PATH..S_LOAD_PATH + path.len()].copy_from_slice(path);
    let rules = cx.rng.choice(&[0, 270857, 295199, 438793]);
    put(&mut b, 0x230, rules);
    put(&mut b, 0x234, cx.rng.randrange_to(4));
    put(&mut b, 0x238, cx.rng.randrange(1, 9));
    b[S_SESSION_ADDRESS..S_SESSION_ADDRESS + 9].copy_from_slice(b"127.0.0.1");
    put(&mut b, 0x33C, cx.rng.randrange_to(8));
    for (at, v) in [(0x340, cx.rng.choice(&[0, 50, 540, 1500])), (0x344, cx.rng.choice(&[0, 5500, 50000])), (0x348, cx.rng.choice(&[0, 1, 30]))] {
        put(&mut b, at, v);
    }
    put(&mut b, 0x34C, cx.rng.randrange_to(2));
    let (major, minor) = if cx.rng.random() < 0.8 { VERSION } else { (cx.rng.randrange_to(2), cx.rng.choice(&[0x16, 0x15])) };
    put(&mut b, S_VERSION_MAJOR, major);
    put(&mut b, S_VERSION_MAJOR + 4, minor);
    b[S_VERSION_MAJOR + 8] = b'f';
    for k in 0..11 {
        let v = if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange(1, 100001) };
        put(&mut b, 0x35C + 4 * k, v);
    }
    put(&mut b, 0x388, cx.rng.choice(&[0, 500]));
    put(&mut b, 0x38C, cx.rng.randrange_to(5));
    whole(&b)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-records" => {
            let w = world(cx);
            let (id0, s) = records(&w);
            cx.st.write32(cx.places["mp_player_records"] - 4, id0);
            Ok(Val::Bytes(s))
        }
        "mp-local-id" => int(world(cx).local_id),
        "mp-by-machine" => int(i64::from(world(cx).by_machine)),
        "mp-session" => int(session_object(cx, edge, 0x40)?),
        "mp-session-shown" => int(session_object(cx, edge, 0x1FDC)?),
        "mp-setup" => Ok(Val::Bytes(setup(cx))),
        "mp-slot" => int(match edge {
            Some(e) => [0, 1, 8][e % 3],
            None => cx.rng.randrange_to(RECORDS as i64),
        }),
        "mp-id" => {
            let w = world(cx);
            let held: Vec<i64> = w.records.iter().skip(1).map(|r| r.id).filter(|id| *id != 0).collect();
            int(match cx.rng.randrange_to(4) {
                0 => w.local_id,
                1 if !held.is_empty() => cx.rng.choice(&held),
                _ => cx.rng.randrange(1, 0x1_0000_0000),
            })
        }
        "mp-name" => {
            let mut n = name(cx);
            n.push(0);
            int(place_bytes(cx, &n)?)
        }
        "mp-line" => {
            let n = match edge {
                Some(0) => 0,
                Some(_) => 0x103,
                None => cx.rng.randrange_to(0x104),
            } as usize;
            let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(1, 0x100) as u8).collect();
            text.push(0);
            int(place_bytes(cx, &text)?)
        }
        "mp-records-message" => {
            let w = world(cx);
            let (id0, s) = records_of(&w, RECORDS);
            let mut m = Sparse::new(HEAD + RECORD as usize * RECORDS);
            m.put_u32(0, (HEAD + RECORD as usize * RECORDS) as i64);
            m.put_u32(4, 0x6A);
            m.put_u32(HEAD, id0);
            m.put(HEAD + 4, &read_sparse(&s));
            int(place_sparse(cx, &m)?)
        }
        "mp-record-out" => int(place(cx, RECORD)?),
        "mp-temp-path" => {
            let e = edge.unwrap_or(cx.rng.randrange_to(3) as usize);
            match e % 3 {
                0 => int(0),
                1 => int(string(cx, b"")?),
                _ => int(string(cx, b"TempRulesResynch.sav")?),
            }
        }
        "mp-scenario-path" => int(string(cx, b"Scenarios\\Mesopotamia.biq")?),
        "mp-setup-message" => int(setup_message(cx, edge)?),
        "mp-file-slot" => {
            // The machine a file goes to (1 to 8, as the callers' records), and the files as the
            // host's folder has them: the rules of the scenario's choice (scenario_rules_choice's
            // first byte: civ3F.bix for 2, else conquests.biq), or the scenario's file, there or
            // not.
            files_hold(cx)?;
            let f = cx.ctx.function.clone();
            if f == "mp_send_rules_file" {
                let choice = cx.rng.randrange_to(3);
                cx.st.write(cx.places["scenario_rules_choice"], &[choice as u8]);
                if cx.rng.random() < 0.8 {
                    let name: &'static [u8] = if choice == 2 { b"civ3F.bix" } else { b"conquests.biq" };
                    let n = cx.rng.randrange(1, 0x80) as usize;
                    name_file(cx, name, n);
                }
            } else if f == "mp_send_scenario_file" {
                let path: &'static [u8] = b"Mesopotamia.biq";
                let mut text = path.to_vec();
                text.resize(0x104, 0);
                cx.st.write(cx.places["scenario_file"], &text);
                if cx.rng.random() < 0.8 {
                    let n = cx.rng.randrange(1, 0x80) as usize;
                    name_file(cx, path, n);
                }
            }
            int(cx.rng.randrange(1, RECORDS as i64))
        }
        "mp-file-data" => {
            files_hold(cx)?;
            // The saved game's file there now and then, which the receive removes before it makes
            // it anew.
            if cx.ctx.function == "mp_receive_save_file" && cx.rng.random() < 0.5 {
                name_file(cx, b"MPSave.tmp", 4);
            }
            let n = match edge {
                Some(0) => 0,
                _ => cx.rng.randrange(1, 0x80),
            } as usize;
            cx.ctx.set(FileBytes(n as i64));
            let data = cx.rng.randbytes(n.max(1));
            int(place_bytes(cx, &data)?)
        }
        "mp-file-size" => int(cx.ctx.get::<FileBytes>().map_or(0, |f| f.0)),
        "mp-tournament-file" => {
            // MPScenario.tmp as the scenario's message wrote it, or none.
            files_hold(cx)?;
            if cx.rng.random() < 0.8 {
                let n = cx.rng.choice(&[1, 0x40, 0x1000, 0x1800]) as usize;
                name_file(cx, b"MPScenario.tmp", n);
            }
            let mut text = b"MPScenario.tmp".to_vec();
            text.push(0);
            Ok(Val::Bytes(whole(&text)))
        }
        "mp-connecting" => {
            // The Direct IP join's popup: a form whose run (slot 0x110) ends as the connect's
            // callback or the person ends it, connected or cancelled or neither
            // (mp_connecting_run), and the joins tried so far.
            let at = cx.places["mp_connecting"];
            write_table(cx, at, &[(0x110, "mp_connecting_run")])?;
            let tried = cx.rng.randrange_to(4);
            cx.st.write32(at + 0xCE8, tried);
            int(at)
        }
        "mp-pending-deal" => {
            // The network's pending deal (mp_pending_deal): its flag, kind, amount, AI and flags,
            // and its two lists (TripleList at 0x14 and 0x24: vtable, count, head, tail), each of
            // none to a few nodes, whose vtable's slot 0 is their deleting destructor.
            let mut deal = Sparse::new(0x34);
            deal.put(0, &[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
            deal.put(4, &words(&[cx.rng.randrange_to(0x20), cx.rng.randrange_to(100), cx.rng.randrange_to(32)]));
            deal.put(0x10, &[cx.rng.randrange_to(2) as u8, cx.rng.randrange_to(2) as u8, 0, 0]);
            for list in [0x14usize, 0x24] {
                let n = cx.rng.randrange_to(4) as usize;
                let vtable = table(cx, &[(0, "thiscall1")])?;
                let mut nodes: Vec<i64> = Vec::new();
                for _ in 0..n {
                    nodes.push(place(cx, 0x18)?);
                }
                for (k, node) in nodes.iter().enumerate() {
                    let next = nodes.get(k + 1).copied().unwrap_or(0);
                    let prev = if k == 0 { 0 } else { nodes[k - 1] };
                    cx.st.write(*node, &words(&[vtable, 1, 2, 3, next, prev]));
                }
                deal.put(list, &words(&[table(cx, &[(0, "thiscall1")])?, n as i64, nodes.first().copied().unwrap_or(0),
                    nodes.last().copied().unwrap_or(0)]));
            }
            Ok(Val::Bytes(deal))
        }
        "mp-resynch-message" => {
            // A resynchronisation's saved game (kind 0x54, which no code makes), its bytes after the head; and the
            // scenario's rules as the write of them around the load reads them (its default rules'
            // kind, the kind it loaded last, whether the last load succeeded).
            files_hold(cx)?;
            let n = cx.rng.randrange_to(0x80) as usize;
            let mut m = vec![0u8; HEAD];
            m[0..4].copy_from_slice(&d((HEAD + n) as i64));
            m[4..8].copy_from_slice(&d(0x54));
            m.extend(cx.rng.randbytes(n));
            let scenario = cx.places["scenario"];
            let kinds = [cx.rng.randrange_to(3) as u8, cx.rng.randrange_to(3) as u8, cx.rng.randrange_to(2) as u8];
            cx.st.write(scenario + 0x1C, &kinds);
            int(place_bytes(cx, &m)?)
        }
        "mp-resynch-name" => {
            // The resynchronisation's saved game's name: the game's is "Saves\\resynch.sav", of more
            // characters than a name of the tester's file system holds (files_stubs::NAME_CAPACITY,
            // 15), which would fail its open; the test's is the file's own name, so that the
            // original's stream opens as the game's does.
            let mut text = b"resynch.sav".to_vec();
            text.resize(18, 0);
            Ok(Val::Bytes(whole(&text)))
        }
        "mp-players" => {
            // The players as a game's start finds them: each its own index as its id, its era, and
            // no cities yet.
            let mut ps = Sparse::new(0x20E4 * 32);
            for k in 0..32usize {
                ps.put_u32(0x20E4 * k + 0x1C, k as i64);
                ps.put_u32(0x20E4 * k + 0xF4, cx.rng.randrange_to(4));
                ps.put_u32(0x20E4 * k + 0x194, 0);
            }
            Ok(Val::Bytes(ps))
        }
        "mp-world-sizes" => {
            // The scenario's five WSIZ records, as the default rules' (biq/world_size.h): each's
            // height, civilizations' distance and width, from tiny to huge.
            let at = place(cx, 0x54 * 5)?;
            for k in 0..5i64 {
                let w = [60, 80, 100, 130, 180][k as usize];
                cx.st.write32(at + 0x54 * k + 0x44, w);
                cx.st.write32(at + 0x54 * k + 0x48, cx.rng.randrange(8, 20));
                cx.st.write32(at + 0x54 * k + 0x50, w);
            }
            int(at)
        }
        "mp-arrivals" => {
            // The network layer's queue of messages that came (mp_received_count, and the place
            // of the first's pointer): none, or a setup message, or one of the game's (a chat's,
            // kind 0x1f), which the staging screen's poll leaves.
            let e = edge.unwrap_or(cx.rng.randrange_to(4) as usize);
            if e == 0 {
                return int(0);
            }
            let message = if e == 1 {
                let mut m = vec![0u8; HEAD];
                m[0..4].copy_from_slice(&d(HEAD as i64));
                m[4..8].copy_from_slice(&d(0x1F));
                place_bytes(cx, &m)?
            } else {
                setup_message(cx, None)?
            };
            let front = place_bytes(cx, &d(message))?;
            cx.st.write32(cx.places["mp_received_front"], front);
            int(cx.rng.randrange(1, 4))
        }
        "mp-join-name" => {
            // The name a Direct IP join gives (mp_connect_direct): the lobby's Net Name of conquests.ini
            // (mp_lobby_on_button) or a command line's +name (read_switches, civ3/game/win_main.cpp), of any
            // length, mostly a short one; with the address, under the 239 characters at which its log's line
            // overruns its frame (docs/re/departures.md, "The Direct IP log line past its frame"). No '%': the
            // line is fprintf's format (0x0047af20), which a '%' has read arguments the call never passes.
            let n = match edge {
                Some(0) => 0,
                Some(_) => JOIN_MOST,
                None if cx.rng.random() < 0.7 => cx.rng.randrange(1, 0x20),
                None => cx.rng.randrange_to(JOIN_MOST + 1),
            };
            let mut text = join_text(cx, n, b" !\"#$&'()*+,-./0123456789:;<=>?@ABCXYZ[]^_`abcxyz{|}~");
            cx.ctx.set(JoinName(n));
            text.push(0);
            int(place_bytes(cx, &text)?)
        }
        "mp-address" => {
            // The Direct IP field's address, of up to 0x103 characters (popup_form_set_text's limit, 0x00483a07,
            // which the game popup's text slot 0x0049f090 passes to popup_read_script's text_field_init, the
            // field's text_field_set_limit), or a command line's +connect of any length; under the 239
            // characters with the name (mp-join-name, made before it).
            let name = cx.ctx.get::<JoinName>().map_or(0, |j| j.0);
            let most = (JOIN_MOST - name).min(0x103);
            let text = match edge {
                Some(_) => join_text(cx, most, b"0123456789."),
                None if most >= 21 && cx.rng.random() < 0.5 => {
                    let mut a: Vec<String> = (0..4).map(|_| cx.rng.randrange_to(256).to_string()).collect();
                    if cx.rng.random() < 0.3 {
                        let port = cx.rng.randrange(1, 0x10000);
                        a[3] = format!("{}:{port}", a[3]);
                    }
                    a.join(".").into_bytes()
                }
                None => {
                    let n = cx.rng.randrange_to(most + 1);
                    join_text(cx, n, b"0123456789.:-abcdefghijklmnopqrstuvwxyz")
                }
            };
            int(string(cx, &text)?)
        }
        _ => panic!("mp_setup: no kind {base}"),
    }
}

/// The files' world as the transfers find it: no read or write fails (the senders read their
/// file into the message unchecked, 0x004933dc, 0x00493552, 0x0049367e, and the receivers write
/// through a stream they do not check, 0x00493a79), and no file of the setup's names read-only or
/// a directory, which the game's folder never holds (the setup writes and removes them itself).
fn files_hold(cx: &mut Cx) -> R<()> {
    let w = cx.world.as_deref_mut().expect("the transfers' kinds have the stdio world");
    cx.st.write(w.fs + FS_FAIL, &[0; 4]);
    for i in 0..w.files.len() {
        if w.files[i].1 & (ATTR_READONLY | ATTR_DIRECTORY) != 0 && SETUP_FILES.contains(&&*w.files[i].0) {
            set_file(cx.st, w, i, None, Some(b"other.tmp"), Some(0x20));
        }
    }
    // A handle for each of the files they open: not every one of the C runtime's 64 blocks of
    // handles full, which no game opens (its few streams take a block's few).
    if w.nhandle == PIOINFO_ENTRIES * IOINFO_BLOCK {
        let blocks = if w.pioinfo[1] == w.pioinfo[0] { 1 } else { 2 };
        for k in blocks..PIOINFO_ENTRIES as usize {
            w.pioinfo[k] = 0;
            cx.st.write32(cx.places["__pioinfo"] + 4 * k as i64, 0);
        }
        w.nhandle = blocks as i64 * IOINFO_BLOCK;
        cx.st.write32(cx.places["_nhandle"], w.nhandle);
    }
    // Room for the files the transfers make: a free record, as a folder has room for a file.
    if !w.files.iter().any(|f| f.1 == 0) {
        let last = w.files.len() - 1;
        set_file(cx.st, w, last, None, None, Some(0));
    }
    // A stream for each: __piob's table with four free entries more, which _getstream fills, as
    // the platform's streams the game opens never run out (civ3/crt/streams.cpp).
    let mut table = w.table.clone();
    table.extend([0; 4]);
    let piob = cx.lay.place(cx.rng, 4 * table.len() as i64, 0)?;
    cx.st.write(piob, &words(&table));
    cx.st.write32(cx.places["__piob"], piob);
    cx.st.write32(cx.places["_nstream"], table.len() as i64);
    w.table = table;
    Ok(())
}

/// The setup's files, which its transfers write and remove (the pointers mp_save_temp_name,
/// mp_rules_temp_name and mp_scenario_temp_name point to, and str_mp_save_tmp), and the
/// compressor's temporary files (civ3/game/save.cpp).
const SETUP_FILES: &[&[u8]] = &[b"iskeuvha.tmp", b"MPRules.tmp", b"MPScenario.tmp", b"MPSave.tmp", b"save0.tmp", b"save1.tmp"];

/// A file of the world named `name` with `n` random bytes, as many as its record's room holds:
/// the rules' file, the scenario's, MPScenario.tmp.
fn name_file(cx: &mut Cx, name: &'static [u8], n: usize) {
    let data = cx.rng.randbytes(n);
    let w = cx.world.as_deref_mut().expect("the transfers' kinds have the stdio world");
    let held: Vec<usize> = (0..w.files.len()).filter(|i| w.files[*i].1 & ATTR_DIRECTORY == 0 && w.records[*i].2 >= 1).collect();
    if held.is_empty() {
        return;
    }
    let i = cx.rng.choice(&held);
    set_file(cx.st, w, i, Some(&data), Some(name), Some(0x20));
}

/// The bytes of a sparse that sets all of them.
fn read_sparse(s: &Sparse) -> Vec<u8> {
    s.get(0, s.len()).to_vec()
}

/// The Direct IP join's popup's run (slot 0x110, thiscall (flags, a, 0)): it ends connected
/// (bit 0 of the queue's answer), cancelled (bit 1) or neither, as the connect's callback and the
/// popup's button leave it (+0xcec, +0xced); its result, which the join does not read.
fn callbacks() -> Vec<(String, Guest)> {
    vec![("mp_connecting_run".to_owned(), g(3, cat(&[&RESULT, &l(&[
        "push edx", "mov edx, eax", "and edx, 1", "mov byte ptr [ecx+0xcec], dl", "mov edx, eax", "shr edx, 1",
        "and edx, 1", "mov byte ptr [ecx+0xced], dl", "pop edx", "ret 12",
    ])])).this())]
}

pub fn module() -> Module {
    let window = WINDOW_SLOTS.iter().map(|s| s.1).collect::<Vec<_>>();
    let kinds = vec![
        KindDecl::new("mp-records", 1),
        KindDecl::new("mp-local-id", 1),
        KindDecl::new("mp-by-machine", 1),
        common::kind("mp-session", 4, &distinct(&[window.as_slice(), &["thiscall6"]].concat())),
        common::kind("mp-session-shown", 4, &distinct(&[window.as_slice(), &["thiscall6"]].concat())),
        KindDecl::new("mp-setup", 1),
        KindDecl::new("mp-slot", 3),
        KindDecl::new("mp-id", 1),
        KindDecl::new("mp-name", 1),
        KindDecl::new("mp-join-name", 2),
        KindDecl::new("mp-line", 2),
        KindDecl::new("mp-records-message", 1),
        KindDecl::new("mp-record-out", 1),
        KindDecl::new("mp-temp-path", 3),
        KindDecl::new("mp-scenario-path", 1),
        KindDecl::new("mp-address", 1).files(),
        common::kind("mp-setup-message", SETUP_KINDS.len() as i64, &[]),
        KindDecl::new("mp-arrivals", 4),
        common::kind("mp-connecting", 1, &["mp_connecting_run"]),
        common::kind("mp-pending-deal", 1, &["thiscall1"]),
        KindDecl::new("mp-resynch-message", 1).files(),
        KindDecl::new("mp-resynch-name", 1),
        KindDecl::new("mp-players", 1),
        KindDecl::new("mp-world-sizes", 1),
        KindDecl::new("mp-file-slot", 1).files(),
        KindDecl::new("mp-file-data", 2).files(),
        KindDecl::new("mp-file-size", 1),
        KindDecl::new("mp-tournament-file", 1).files(),
    ];
    let mut m = common::module("mp_setup", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.mp_setup", callbacks: callbacks(), ..Contribution::default() });
    m
}
