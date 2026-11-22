//! The network game's senders and their messages (civ3/net/, civ3/include/civ3/net/): the
//! network object and the records of the players' machines as the senders read them. These
//! are the kinds for the multiplayer code's tests to share.
//!
//! - mp-object: the network object (globals::mp_object), with its steps (mp-steps), as the
//!   senders' `this`.
//! - mp-steps: the same fields as the bytes of the global mp_object, for a function that reads
//!   them of mp_object without being given it (mp_message_make).
//! - mp-message: a buffer for a message's head.
//! - mp-machine-player: a player, with the records of the players' machines
//!   (globals::mp_player_records) of which none, one or several play it.
//! - mp-unit-name: a unit's name as main_screen_name_unit's popup takes it.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

/// MpObject's fields (civ3/include/civ3/net/mp_object.h).
const STEP: i64 = 0x20;
const STEP_BEGAN: i64 = 0x2054;
const STEPS_SINCE_RESET: i64 = 0x2060;
/// The record of a player's machine (civ3/include/civ3/net/mp_player.h).
const RECORD_SIZE: i64 = 0x63c;
const RECORD_PLAYER: i64 = 0x62c;
const RECORD_ID_BEFORE: i64 = 4;

/// The steps since the reset: from 0, which mp_reset (0x00468377) and 0x004686bf clear,
/// each step's end adds one (0x00469439), so any count; the senders' test is `> 2`
/// (0x004722c7), whose sides the edges take.
const STEPS_EDGES: [i64; 6] = [0, 1, 2, 3, 4, 0x7fff_ffff];

/// The network object's steps: the step, which a save's network record gives back (the
/// object's DataIO, save_body.cpp) and each step's end moves on (0x00469436), any dword; the
/// time the step began, timeGetTime's (0x00469428); and the steps since the reset.
fn steps(cx: &mut Cx, edge: Option<usize>) -> Sparse {
    let mut s = Sparse::new((STEPS_SINCE_RESET + 4) as usize);
    let since = match edge {
        Some(e) => STEPS_EDGES[e % STEPS_EDGES.len()],
        None if cx.rng.random() < 0.5 => cx.rng.choice(&STEPS_EDGES),
        None => cx.rng.randrange(0, 0x1_0000),
    };
    let step = match cx.rng.randrange_to(4) {
        0 => cx.rng.choice(&[0, 1, 0x7fff_fffe, 0x7fff_ffff, -1]),
        _ => cx.rng.randrange(0, 0x1_0000),
    };
    s.put_u32(STEP as usize, step);
    s.put_u32(STEP_BEGAN as usize, cx.rng.randrange(0, 0x1_0000_0000));
    s.put_u32(STEPS_SINCE_RESET as usize, since);
    s
}

/// The players' machines: each record's DirectPlay id, none (0) or one, and its player, one of
/// the few the states' players are, so that a player is played by none, one or several of
/// them, or none (-1) [guess: a free slot's]. The ids are DirectPlay's DPNIDs, which the layer takes from its peers' infos
/// (0x0049b8b0), any dword but none.
fn machines(cx: &mut Cx) {
    let records = cx.places["mp_player_records"];
    for slot in 1..9 {
        let record = records + RECORD_SIZE * slot;
        let id = if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
        cx.st.write32(record - RECORD_ID_BEFORE, id);
        cx.st.write32(record + RECORD_PLAYER, cx.rng.choice(&[-1, 1, 2, 3, 4]));
    }
}

/// A unit's name as the popup's field takes it: at most 0x38 characters (its limit,
/// main_screen_name_unit's 0x004da82a and 0x004da84f), none a NUL.
fn unit_name(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(0) => 0,
        Some(_) => 0x38,
        None => cx.rng.randrange(0, 0x39),
    };
    let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(1, 0x100) as u8).collect();
    text.push(0);
    place_bytes(cx, &text)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-object" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            int(at)
        }
        "mp-steps" => Ok(Val::Bytes(steps(cx, edge))),
        "mp-message" => int(place(cx, 0x30)?),
        "mp-machine-player" => {
            // The diplomacy screen's other party (0x0051c3c3), a civilization.
            machines(cx);
            int(cx.rng.randrange(1, 5))
        }
        "mp-unit-name" => int(unit_name(cx, edge)?),
        _ => panic!("net: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("mp-object", STEPS_EDGES.len() as i64),
        KindDecl::new("mp-steps", STEPS_EDGES.len() as i64),
        KindDecl::new("mp-message", 1),
        KindDecl::new("mp-machine-player", 1),
        KindDecl::new("mp-unit-name", 2),
    ];
    common::module("net", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
