//! The network game's poll and its per-step work (civ3/net/poll.cpp): the network object and
//! the players' side of its steps as a network game leaves them.
//!
//! - mp-players-state: the players' side (globals::mp_players_state, poll.h's MpPlayers) with the
//!   network game around it (`session`), as the poll's host part and its handlers of a go
//!   and of a turn's end take it;
//! - mp-poll-object: the network object (globals::mp_object) with the same game around it,
//!   its fields that the step's functions read: the step, whether it runs, the steps since
//!   the reset, the interval and its factors, the step they were weighed at, and its queue
//!   (net_queue.rs's, now and then of a few messages);
//! - mp-game-poll: the network object with the players' side too, and the layer's messages that
//!   the receive's stub answers (net_received.rs's): none to a few of the session's kinds and
//!   of those the poll holds.
//!
//! The game around them (`session`): the kind of game (globals::mp_game_type: 0, 1 or a
//! PBEM's 2, the setup's choices), its count of machines (1 to 8), the setup's timer (-1 to
//! 2), the screen player one of the machines' players, the players 0 to 8 with their index
//! as their id (the invariants'), some of them people, the records of the machines that play
//! them (net.rs's), the turns' ends, the diplomacy's byte, and the game's generator.

use civ3_gen::args::{Kind, Val};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

/// MpPlayers' fields (poll.h).
const GOS: i64 = 0x00;
const TURN_PLAYER: i64 = 0x14;
const TURN_BEGUN: i64 = 0x18;
const TURN_ENDED: i64 = 0x1c;
/// MpObject's (mp_object.h).
const STEP: i64 = 0x20;
const RUNNING: i64 = 0x38;
const STEP_BEGAN: i64 = 0x2054;
const LATENCY: i64 = 0x2058;
const STEPS_SINCE_RESET: i64 = 0x2060;
const CLOCK_STARTED: i64 = 0x2078;
const MOST_IDLE_UNITS: i64 = 0x2080;
const MOST_CITIES: i64 = 0x2084;
const WEIGHED_STEP: i64 = 0x2088;
const INTERVAL: i64 = 0x211c;
const QUEUE_HEAD: i64 = 0x216c + 0x1c;
const PROGRESS_FROM: i64 = 0x30;
const PROGRESS_TO: i64 = 0x34;
const TURN_BEGUN_BYTE: i64 = 0x39;
const FOUGHT: i64 = 0x3a;
const GO_REPLIED: i64 = 0x3b;
const DRAW_KEPT: i64 = 0x3bf;
const DROPPED: i64 = 0x424;
const GO_REPLIED_AT: i64 = 0x430;
const DRAWS: i64 = 0x1240;
const GO_AT: i64 = 0x2050;
const LATENCY_STEP: i64 = 0x205c;
const UNKNOWN_2120: i64 = 0x2120;
const END_TURN_STEP: i64 = 0x2124;
const UNKNOWN_2128: i64 = 0x2128;
const RESYNCHING: i64 = 0x213e;
const FIGHTING: i64 = 0x2168;
const ANIMATING: i64 = 0x2169;
/// The game's preferences and turn (game.h); the wait dialog's player (poll.cpp).
const GAME_PREFERENCES: i64 = 0x20;
const GAME_TURN: i64 = 0x54;
const WAIT_DIALOG_PLAYER: i64 = 0xccc;
/// The players' records (player.h): their size and id; the game's (game.h) generator and
/// bits of human players and of players in the game.
const PLAYER_SIZE: i64 = 0x20e4;
const PLAYER_ID: i64 = 0x1c;
const GAME_RANDOM: i64 = 0x5c;
const GAME_HUMANS: i64 = 0x64;
const GAME_PLAYERS: i64 = 0x68;
/// The machines' records (mp_player.h).
const RECORD_SIZE: i64 = 0x63c;
const RECORD_PLAYER: i64 = 0x62c;
const RECORD_SLOT: i64 = 0x61c;

/// What the kinds after the session's read of it.
#[derive(Clone, Copy)]
pub struct Session {
    pub machines: i64,
    pub humans: i64,
    pub step: i64,
}

/// The network game around the poll (the module's doc).
pub fn session(cx: &mut Cx, edge: Option<usize>) -> Session {
    let places = |cx: &Cx, name: &str| cx.places[name];
    let game_type = match edge {
        Some(e) => e as i64 % 3,
        None => cx.rng.choice(&[0, 0, 1, 2]),
    };
    cx.st.write32(places(cx, "mp_game_type"), game_type);
    let machines = cx.rng.randrange(1, 9);
    cx.st.write32(places(cx, "mp_machine_count"), machines);
    cx.st.write32(places(cx, "mp_turn_timer"), cx.rng.randrange(-1, 3));
    // The people: the machines' players, from 1.
    let mut humans = 0i64;
    for p in 1..=machines {
        humans |= 1 << p;
    }
    if cx.rng.random() < 0.2 {
        humans &= !(1 << cx.rng.randrange(1, machines + 1));
    }
    let players = places(cx, "players");
    for i in 0..9 {
        cx.st.write32(players + PLAYER_SIZE * i + PLAYER_ID, i);
    }
    let game = places(cx, "game");
    cx.st.write32(game + GAME_HUMANS, humans);
    cx.st.write32(game + GAME_PLAYERS, humans | 1 | (cx.rng.randrange_to(0x200) & !humans));
    cx.st.write32(game + GAME_RANDOM, cx.rng.randrange(0, 0x1_0000_0000));
    cx.st.write32(places(cx, "screen_player"), cx.rng.randrange(1, machines + 1));
    // The machines' records: those of the session's machines with an id and their player,
    // the others free.
    let records = places(cx, "mp_player_records");
    for slot in 1..9 {
        let record = records + RECORD_SIZE * slot;
        let here = slot <= machines;
        let id = if here && cx.rng.random() < 0.9 { cx.rng.randrange(1, 0x1_0000_0000) } else { 0 };
        cx.st.write32(record - 4, id);
        cx.st.write32(record + RECORD_PLAYER, if here { slot } else { -1 });
        // The record's slot (its dword at 0x61c, which the reply check looks the slots up by,
        // 0x0046e95e), the setup's, as its player.
        cx.st.write32(record + RECORD_SLOT, if here { slot } else { 0 });
    }
    let done = places(cx, "mp_turn_done");
    for k in 0..9 {
        cx.st.write(done + k, &[(cx.rng.random() < 0.6) as u8]);
    }
    cx.st.write(places(cx, "mp_paused"), &[(cx.rng.random() < 0.2) as u8]);
    cx.st.write(places(cx, "mp_waiting"), &[(cx.rng.random() < 0.15) as u8]);
    cx.st.write(places(cx, "game_end_running"), &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write32(places(cx, "mp_turn_player"), cx.rng.randrange(0, machines + 1));
    cx.st.write32(places(cx, "quit_game"), (cx.rng.random() < 0.03) as i64);
    cx.st.write(places(cx, "main_gui_open"), &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write(places(cx, "turn_waiting"), &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write32(game + GAME_TURN, cx.rng.choice(&[0, 1, 5, 100]));
    // The preferences a game holds: those of the new game's setup or a save's, within the record's.
    cx.st.write32(game + GAME_PREFERENCES, cx.rng.randrange(0, 330934272));
    let step = match cx.rng.randrange_to(4) {
        0 => cx.rng.choice(&[0, 1, 2]),
        _ => cx.rng.randrange(0, 0x1_0000),
    };
    Session { machines, humans, step }
}

/// The network object's fields of the step (the module's doc).
fn object(cx: &mut Cx, s: &Session) -> R<()> {
    let at = cx.places["mp_object"];
    cx.st.write32(at + STEP, s.step);
    cx.st.write(at + RUNNING, &[(cx.rng.random() < 0.8) as u8]);
    cx.st.write32(at + LATENCY, cx.rng.choice(&[50, 50, 120, 500]));
    cx.st.write32(at + STEPS_SINCE_RESET, cx.rng.choice(&[0, 1, 2, 3, 4, 5, 100]));
    let clock = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
    cx.st.write32(at + CLOCK_STARTED, clock);
    cx.st.write32(at + MOST_IDLE_UNITS, cx.rng.randrange_to(60));
    cx.st.write32(at + MOST_CITIES, cx.rng.randrange_to(30));
    cx.st.write32(at + WEIGHED_STEP, if cx.rng.random() < 0.3 { s.step } else { s.step - 1 });
    cx.st.write32(at + INTERVAL, cx.rng.randrange(0, 400));
    // The step's marks of the go replies come and their times and draws, by the step modulo 100
    // and the player (0x00468f0c, 0x00468f2f, 0x0046f020): mostly come for the steps before,
    // now and then not.
    let now = cx.rng.randrange(0x1_0000, 0x1_0000_0000);
    let mut replied = vec![0u8; 900];
    let mut times = Vec::with_capacity(900);
    let mut draws = Vec::with_capacity(900);
    for r in replied.iter_mut() {
        *r = (cx.rng.random() < 0.7) as u8;
        times.push(now - cx.rng.choice(&[0, 100, 4000, 6000, 70000]));
        draws.push(if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(0x400) });
    }
    cx.st.write(at + GO_REPLIED, &replied);
    cx.st.write(at + GO_REPLIED_AT, &words(&times));
    cx.st.write(at + DRAWS, &words(&draws));
    let kept: Vec<u8> = (0..100).map(|_| (cx.rng.random() < 0.5) as u8).collect();
    cx.st.write(at + DRAW_KEPT, &kept);
    let dropped: Vec<u8> = (0..9).map(|_| (cx.rng.random() < 0.2) as u8).collect();
    cx.st.write(at + DROPPED, &dropped);
    let from = s.step - cx.rng.randrange_to(6);
    cx.st.write32(at + PROGRESS_FROM, from);
    cx.st.write32(at + PROGRESS_TO, if cx.rng.random() < 0.4 { s.step } else { s.step + cx.rng.randrange(1, 40) });
    cx.st.write(at + TURN_BEGUN_BYTE, &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write(at + FOUGHT, &[(cx.rng.random() < 0.3) as u8]);
    cx.st.write32(at + GO_AT, now - cx.rng.randrange_to(10000));
    cx.st.write32(at + LATENCY_STEP, s.step - cx.rng.randrange_to(12));
    cx.st.write32(at + UNKNOWN_2120, s.step - cx.rng.randrange_to(8));
    cx.st.write32(at + END_TURN_STEP, s.step - cx.rng.randrange_to(6));
    cx.st.write(at + UNKNOWN_2128, &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write(at + RESYNCHING, &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write(at + FIGHTING, &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write(at + ANIMATING, &[(cx.rng.random() < 0.05) as u8]);
    // The step's clock against the reading's: now and then past the steps' delay.
    cx.st.write32(at + STEP_BEGAN, now - cx.rng.choice(&[0, 30, 60, 600]));
    if cx.rng.random() < 0.5 {
        crate::net_queue::held(cx, s.step as u32)?;
    } else {
        cx.st.write32(at + QUEUE_HEAD, 0);
        cx.st.write32(at + QUEUE_HEAD + 4, 0);
    }
    Ok(())
}

/// The wait dialog (globals::mp_wait_dialog), a window whose vtable's slots 0x08, 0x110 and 0x114
/// its open and close call (0x0047db1c, 0x0047de72, 0x0047de7d): callbacks of the window's own
/// conventions; and the player it waits for.
fn wait_dialog(cx: &mut Cx) -> R<()> {
    let at = cx.places["mp_wait_dialog"];
    let mut slots = vec![0i64; 0x118 / 4];
    for (slot, guest) in [(0x08, "thiscall0"), (0x110, "thiscall3"), (0x114, "thiscall0")] {
        slots[slot / 4] = entry(cx, guest);
    }
    let vtable = civ3_gen_units::place(cx, &words(&slots))?;
    cx.st.write32(at, vtable);
    cx.st.write32(at + WAIT_DIALOG_PLAYER, cx.rng.randrange(-1, 9));
    Ok(())
}

/// The players' side of the steps (MpPlayers): the gos come so far, the turn's players and
/// the turns' ends.
fn players(cx: &mut Cx, s: &Session) -> i64 {
    let at = cx.places["mp_players_state"];
    cx.st.write32(at + GOS, cx.rng.randrange(0, s.machines));
    let turn = cx.rng.randrange(-1, 10);
    cx.st.write32(at + TURN_PLAYER, turn);
    cx.st.write32(at + TURN_BEGUN, if cx.rng.random() < 0.3 { turn } else { cx.rng.randrange(-1, 10) });
    for k in 0..9 {
        cx.st.write(at + TURN_ENDED + k, &[(cx.rng.random() < 0.6) as u8]);
    }
    at
}

/// The kinds of the messages that the game poll receives: the session's, which it acts on at
/// once, and some of those it holds.
const RECEIVED: [i64; 18] = [9, 0x0a, 0x0a, 0x12, 0x13, 0x1d, 0x1f, 0x20, 0x21, 0x51, 0x52, 0x54, 0x68, 0x0c, 0x5f, 0x0e, 0x2e, 0x41];

/// The layer's messages for the poll: none to a few, from the session's machines.
fn received(cx: &mut Cx, s: &Session) -> R<()> {
    let n = cx.rng.choice(&[0, 1, 1, 2, 3, 5]);
    let local_id = cx.rng.randrange(1, 0x1_0000_0000);
    let mut messages = Vec::new();
    for _ in 0..n {
        let kind = cx.rng.choice(&RECEIVED);
        let from = crate::net_received::sender(cx, s.step, local_id);
        messages.push(crate::net_received::received(cx, kind, &from)?);
    }
    cx.st.write32(cx.places["mp_local_id"], local_id);
    crate::net_received::queue_received(cx, &messages)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    if base != "mp-go-reply" {
        wait_dialog(cx)?;
    }
    match base {
        "mp-players-state" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            let at = players(cx, &s);
            cx.ctx.set(s);
            int(at)
        }
        "mp-poll-object" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        "mp-game-poll" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            players(cx, &s);
            received(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        "mp-go-reply" => {
            // A go reply from another machine of the session (session's), of a step about the
            // host's own latest reply's (mp_send_latency's search, 0x0046ec37..0x0046ec7d: the
            // step's hundreds and its index modulo 100), before, at or after it.
            let s = cx.ctx.get::<Session>().copied().unwrap_or(Session { machines: 2, humans: 6, step: 10 });
            let ours = s.step / 100 + (s.step + cx.rng.randrange(-3, 6)).rem_euclid(100);
            let player = cx.rng.randrange(1, s.machines + 1);
            let step = ours + cx.rng.randrange(-3, 4);
            let draw = cx.rng.randrange_to(0x400);
            let mut bytes: Vec<u8> = (0..0x3c).map(|_| cx.rng.randrange_to(256) as u8).collect();
            for (at, v) in [(0, 0x3c), (4, 0x0a), (8, 8), (0x10, player), (0x20, cx.rng.randrange(1, 0x1_0000)), (0x24, 0),
                            (0x28, s.step + 2), (0x30, player), (0x34, step), (0x38, draw)] {
                bytes[at..at + 4].copy_from_slice(&d(v));
            }
            int(civ3_gen_units::place(cx, &bytes)?)
        }
        "mp-wait-dialog" => {
            int(cx.places["mp_wait_dialog"])
        }
        _ => panic!("net_poll: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("mp-players-state", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-poll-object", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-game-poll", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-go-reply", 1),
        KindDecl::new("mp-wait-dialog", 1).guests(&[("thiscall0", None), ("thiscall3", None)]),
    ];
    common::module("net_poll", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
