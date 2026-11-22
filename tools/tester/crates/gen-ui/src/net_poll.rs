//! The network game's poll and its per-step work (civ3/net/poll.cpp): the network object and
//! the players' side of its steps as a network game leaves them.
//!
//! - mp-players-state: the players' side (globals::mp_players_state, poll.h's MpPlayers) with the
//!   network game around it (`session`), as the poll's host part and its handlers of a go
//!   and of a turn's end take it;
//! - mp-poll-object: the network object (globals::mp_object) with the same game around it,
//!   its fields that the step's functions read: the step, whether it runs, the steps since
//!   the reset, the interval and its factors, the step they were weighed at, and its queue
//!   (net_queue.rs's, now and then of a few messages).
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
    }
    let done = places(cx, "mp_turn_done");
    for k in 0..9 {
        cx.st.write(done + k, &[(cx.rng.random() < 0.6) as u8]);
    }
    cx.st.write(places(cx, "mp_paused"), &[(cx.rng.random() < 0.2) as u8]);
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
    cx.st.write32(at + STEP_BEGAN, cx.rng.randrange(0, 0x1_0000_0000));
    cx.st.write32(at + LATENCY, cx.rng.choice(&[50, 50, 120, 500]));
    cx.st.write32(at + STEPS_SINCE_RESET, cx.rng.choice(&[0, 1, 2, 3, 4, 5, 100]));
    let clock = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
    cx.st.write32(at + CLOCK_STARTED, clock);
    cx.st.write32(at + MOST_IDLE_UNITS, cx.rng.randrange_to(60));
    cx.st.write32(at + MOST_CITIES, cx.rng.randrange_to(30));
    cx.st.write32(at + WEIGHED_STEP, if cx.rng.random() < 0.3 { s.step } else { s.step - 1 });
    cx.st.write32(at + INTERVAL, cx.rng.randrange(0, 400));
    if cx.rng.random() < 0.5 {
        crate::net_queue::held(cx, s.step as u32)?;
    } else {
        cx.st.write32(at + QUEUE_HEAD, 0);
        cx.st.write32(at + QUEUE_HEAD + 4, 0);
    }
    Ok(())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    match base {
        "mp-players-state" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            let at = cx.places["mp_players_state"];
            cx.st.write32(at + GOS, cx.rng.randrange(0, s.machines));
            let turn = cx.rng.randrange(-1, 10);
            cx.st.write32(at + TURN_PLAYER, turn);
            cx.st.write32(at + TURN_BEGUN, if cx.rng.random() < 0.3 { turn } else { cx.rng.randrange(-1, 10) });
            for k in 0..9 {
                cx.st.write(at + TURN_ENDED + k, &[(cx.rng.random() < 0.6) as u8]);
            }
            cx.ctx.set(s);
            int(at)
        }
        "mp-poll-object" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        _ => panic!("net_poll: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("mp-players-state", 3), KindDecl::new("mp-poll-object", 3)];
    common::module("net_poll", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
