//! The network game's queue of held messages (civ3/include/civ3/net/net_queue.h), at the
//! network object's 0x216c, with the network object's step, which its writes compare the
//! messages' steps with:
//!
//! - net-queue: the queue as the poll's adds leave it (0x00469112), every message added in
//!   turn by a model of net_queue_add (`add`), an add that would crash left out (below);
//!   its cursor where the methods' walks leave it: none, a node, or the first;
//! - net-queue-read: so too, and now and then with a last node without a message, which a
//!   read leaves where a message's block could not be had (0x0048439f..0x00484409: its
//!   node is linked before the block is allocated);
//! - net-queue-message: a message for the queue's add, as the poll takes it from the layer:
//!   now and then of the step, time and kind of one of the queue's, so that each of the
//!   add's passes compares equal ones;
//! - net-queue-step: the step for net_queue_take: the network object's (the poll's callers,
//!   0x00468cd3 and 0x0046912a, pass it), one of the messages' steps, or one before or
//!   after them;
//! - net-queue-record: a queue as a save holds it (net_queue_write's): the count, then the
//!   messages, from none up;
//! - net-queue-room: room for net_queue_write's record of the queue before it (its
//!   callers, the save's serialize, give it the record's size, net_queue_record_size's).
//!
//! The messages are those that the poll keeps (0x00468bfd..0x00469112): of any kind of the
//! game's past the go and its reply but those it acts on at once (the turn's end and begin,
//! the latency, a chat, an audience and its reply, 0x51, 0x52, 0x54 and 0x68), the step
//! from which they are due their sender's two on (net::message_make), so near the
//! network object's; the ms since their sender's step began; their sender a player's slot
//! (mp_local_player_slot, 0x00495ab0: a record's, 1 to 8, or the screen player, 1 to 31,
//! where the network object's byte at 0x1c is clear); their size their sender's, from the
//! head alone up, which no method of the queue reads but to copy them.
//!
//! The add's last pass compares the queue's senders with the new message's kind
//! (0x004841fb), so that a message of the first's step, time and kind whose sender is not
//! below the first's, where the first's sender is not below the new kind, is linked after
//! no node: a write to 4 that crashes the game (0x0048424c), a bug kept. It needs the first's
//! sender to be at least the new kind, which is 0x0b or more for every kind the poll queues
//! (0x004690ee), so senders numbered 11 or more: the screen players of a game of that many
//! players. The kinds keep it out: the model drops such an add from a queue, and draws a new
//! message for the test.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

/// MpObject's step and its queue (civ3/include/civ3/net/mp_object.h).
const STEP: i64 = 0x20;
const QUEUE: i64 = 0x216c;
/// NetQueue's fields and a node's size (net_queue.h).
const HEAD: i64 = 0x1c;
const CURSOR: i64 = 0x20;
/// A message's head (message.h): its size, kind, sender, due step and time.
const HEAD_SIZE: i64 = 0x30;
const FROM: usize = 0x10;
const DUE: usize = 0x28;
const TIME: usize = 0x2c;

/// The kinds that the poll keeps: past the go (9) and its reply (10), but those of its
/// switch's cases (0x00468bf0's table).
fn kept_kind(k: i64) -> bool {
    (0x0b..=0x73).contains(&k) && k != 0x35 && ![0x12, 0x13, 0x1d, 0x1f, 0x20, 0x21, 0x51, 0x52, 0x54, 0x68].contains(&k)
}

/// The kinds that the queue's walks look for (0x0046f50a, 0x0046f807, 0x00470b2b: the step,
/// a city) and that a save keeps whatever their step (0x00484453..0x0048445d: a unit's move,
/// a unit, a city), which the messages take often.
const NOTED: [i64; 4] = [0x0c, 0x0e, 0x11, 0x2e];

#[derive(Clone)]
struct Msg {
    kind: u32,
    due: u32,
    time: u32,
    from: u32,
    bytes: Vec<u8>,
}

/// What the states of a test share: the network object's step and the queue's messages in
/// their order.
#[derive(Clone)]
struct Queue {
    step: u32,
    msgs: Vec<Msg>,
}

fn u(v: i64) -> u32 {
    v as u32
}

/// The network object's step: any dword, as a save's network record gives it back (the
/// object's DataIO, save_body.cpp) and each step's end moves it on (0x00469436); its edges
/// those where its due steps wrap.
fn step(cx: &mut Cx, edge: Option<usize>) -> u32 {
    match edge {
        Some(e) => [0, 5, 0xffff_fffe, 0x7fff_ffff][e % 4],
        None if cx.rng.random() < 0.2 => cx.rng.choice(&[0u32, 1, 0xffff_fffe, 0xffff_ffff, 0x7fff_fffe]),
        None => u(cx.rng.randrange(0, 0x1_0000)),
    }
}

/// A message kept by the poll, its step and time from `like` now and then so that the add's
/// passes meet equal ones.
fn message(cx: &mut Cx, step: u32, like: &[Msg]) -> Msg {
    let kind = if cx.rng.random() < 0.4 {
        cx.rng.choice(&NOTED)
    } else {
        loop {
            let k = cx.rng.randrange(0x0b, 0x74);
            if kept_kind(k) {
                break k;
            }
        }
    };
    // The sender's step, two after its own (net::message_make), its own near ours.
    let mut due = step.wrapping_add(2).wrapping_add(u(cx.rng.randrange(-4, 5)));
    let mut time = if cx.rng.random() < 0.5 { cx.rng.choice(&[0u32, 0, 7, 50, 51]) } else { u(cx.rng.randrange(0, 5000)) };
    let from = if cx.rng.random() < 0.8 { u(cx.rng.randrange(1, 9)) } else { u(cx.rng.randrange(1, 32)) };
    let mut kind = kind as u32;
    if !like.is_empty() && cx.rng.random() < 0.6 {
        let o = &like[cx.rng.randrange_to(like.len() as i64) as usize];
        due = o.due;
        if cx.rng.random() < 0.7 {
            time = o.time;
            if cx.rng.random() < 0.5 {
                kind = o.kind;
            }
        }
    }
    let size = HEAD_SIZE + 4 * cx.rng.choice(&[0, 0, 1, 2, 3, 4, 0x10]);
    let mut bytes: Vec<u8> = (0..size).map(|_| cx.rng.randrange_to(256) as u8).collect();
    bytes[..4].copy_from_slice(&(size as u32).to_le_bytes());
    bytes[4..8].copy_from_slice(&kind.to_le_bytes());
    bytes[FROM..FROM + 4].copy_from_slice(&from.to_le_bytes());
    bytes[DUE..DUE + 4].copy_from_slice(&due.to_le_bytes());
    bytes[TIME..TIME + 4].copy_from_slice(&time.to_le_bytes());
    Msg { kind, due, time, from, bytes }
}

/// net_queue_add's place of `m` (civ3/net/net_queue.cpp, 0x00484040), or none where the add
/// would link it after no node and crash.
fn place_of(list: &[Msg], m: &Msg) -> Option<usize> {
    let n = list.len();
    if n == 0 {
        return Some(0);
    }
    let mut c = 0;
    while c < n && list[c].due < m.due {
        c += 1;
    }
    if c == n || (c == 0 && m.due < list[0].due) || m.due != list[c].due {
        return Some(c);
    }
    while list[c].due == m.due && list[c].time < m.time {
        c += 1;
        if c == n {
            return Some(n);
        }
    }
    if (c == 0 && m.time < list[0].time) || m.time != list[c].time {
        return Some(c);
    }
    while list[c].time == m.time && list[c].kind < m.kind {
        c += 1;
        if c == n {
            return Some(n);
        }
    }
    if (c == 0 && m.kind < list[0].kind) || m.kind != list[c].kind {
        return Some(c);
    }
    while list[c].time == m.time && list[c].kind == m.kind && list[c].from < m.kind {
        c += 1;
        if c == n {
            return Some(n);
        }
    }
    if c == 0 {
        return if m.from < list[0].from { Some(0) } else { None };
    }
    Some(c)
}

/// A queue of none to several messages, each added by the model.
fn queue(cx: &mut Cx, edge: Option<usize>) -> Queue {
    let step = step(cx, edge);
    let n = match edge {
        Some(0) => 0,
        Some(1) => 1,
        Some(_) => 6,
        None => cx.rng.choice(&[0, 1, 2, 3, 4, 6, 9]),
    };
    let mut msgs: Vec<Msg> = Vec::new();
    for _ in 0..n {
        let m = message(cx, step, &msgs);
        if let Some(at) = place_of(&msgs, &m) {
            msgs.insert(at, m);
        }
    }
    Queue { step, msgs }
}

/// The queue written into the network object at the global's place, with the step, its nodes
/// and messages placed apart; `null_last` adds a last node without a message.
fn write_queue(cx: &mut Cx, q: &Queue, null_last: bool) -> R<i64> {
    let object = cx.places["mp_object"];
    cx.st.write32(object + STEP, q.step as i64);
    let mut messages = Vec::with_capacity(q.msgs.len());
    for m in &q.msgs {
        messages.push(place_bytes(cx, &m.bytes)?);
    }
    if null_last {
        messages.push(0);
    }
    let mut nodes = vec![0i64; messages.len()];
    for i in (0..messages.len()).rev() {
        let next = if i + 1 < messages.len() { nodes[i + 1] } else { 0 };
        nodes[i] = place_bytes(cx, &words(&[messages[i], next]))?;
    }
    let head = nodes.first().copied().unwrap_or(0);
    let cursor = match cx.rng.randrange_to(3) {
        0 => 0,
        1 => head,
        _ if nodes.is_empty() => 0,
        _ => nodes[cx.rng.randrange_to(nodes.len() as i64) as usize],
    };
    let at = object + QUEUE;
    cx.st.write32(at + HEAD, head);
    cx.st.write32(at + CURSOR, cursor);
    cx.ctx.set(q.clone());
    Ok(at)
}

/// A queue of a few messages as the poll's adds leave them, of the network object at `step`,
/// written into it: for the worlds of the network object's other functions (net_poll.rs).
pub fn held(cx: &mut Cx, step: u32) -> R<()> {
    let mut q = queue(cx, None);
    q.step = step;
    let mut msgs: Vec<Msg> = Vec::new();
    for _ in 0..q.msgs.len() {
        let m = message(cx, step, &msgs);
        if let Some(at) = place_of(&msgs, &m) {
            msgs.insert(at, m);
        }
    }
    q.msgs = msgs;
    write_queue(cx, &q, false)?;
    Ok(())
}

fn shared(cx: &mut Cx) -> Queue {
    cx.ctx.get::<Queue>().cloned().unwrap_or(Queue { step: 0, msgs: Vec::new() })
}

/// The bytes of net_queue_write's record: those of the messages that a save keeps, whose
/// step is past the two that a new message's is after (0x0046f640) or that are a unit's move,
/// a unit or a city.
fn record_size(q: &Queue) -> i64 {
    let soonest = q.step.wrapping_add(2);
    4 + q.msgs.iter().filter(|m| m.due > soonest || [0x0e, 0x11, 0x2e].contains(&m.kind)).map(|m| m.bytes.len() as i64).sum::<i64>()
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    // The queue allocates its nodes and messages' blocks by operator new unchecked (0x00484056,
    // 0x0048430c, 0x00484384): a failed allocation crashes it, as only running out of memory
    // gives one; the read's of a message's block, which it tests, is net-queue-read's edge.
    hold_allocations(cx);
    match base {
        "net-queue" => {
            let q = queue(cx, edge);
            int(write_queue(cx, &q, false)?)
        }
        "net-queue-read" => {
            let q = queue(cx, edge);
            let null_last = edge == Some(3) || (edge.is_none() && cx.rng.random() < 0.1);
            int(write_queue(cx, &q, null_last)?)
        }
        "net-queue-message" => {
            let q = shared(cx);
            let m = loop {
                let m = message(cx, q.step, &q.msgs);
                if place_of(&q.msgs, &m).is_some() {
                    break m;
                }
            };
            int(place_bytes(cx, &m.bytes)?)
        }
        "net-queue-step" => {
            let q = shared(cx);
            let s = match cx.rng.randrange_to(4) {
                0 => q.step,
                _ if q.msgs.is_empty() => q.step.wrapping_add(u(cx.rng.randrange(-1, 2))),
                1 => q.msgs[0].due,
                2 => q.msgs[cx.rng.randrange_to(q.msgs.len() as i64) as usize].due,
                _ => q.msgs[cx.rng.randrange_to(q.msgs.len() as i64) as usize].due.wrapping_add(u(cx.rng.choice(&[-1, 1]))),
            };
            int(s as i64)
        }
        "net-queue-record" => {
            let q = queue(cx, edge);
            let mut bytes = words(&[q.msgs.len() as i64]);
            for m in &q.msgs {
                bytes.extend(&m.bytes);
            }
            int(place_bytes(cx, &bytes)?)
        }
        "net-queue-room" => {
            let n = record_size(&shared(cx));
            let mut room = Sparse::new(n as usize);
            room.put(0, &vec![0; n as usize]);
            let at = cx.lay.place(cx.rng, n, 0)?;
            cx.st.write_sparse(at, &room);
            int(at)
        }
        _ => panic!("net_queue: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("net-queue", 4),
        KindDecl::new("net-queue-read", 4),
        KindDecl::new("net-queue-message", 1),
        KindDecl::new("net-queue-step", 1),
        KindDecl::new("net-queue-record", 4),
        KindDecl::new("net-queue-room", 1),
    ];
    common::module("net_queue", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn m(due: u32, time: u32, kind: u32, from: u32) -> Msg {
        Msg { kind, due, time, from, bytes: Vec::new() }
    }

    // The model's places, against the passes of the original's add.
    #[test]
    fn places_follow_the_passes() {
        let list = vec![m(5, 0, 0x0c, 1), m(5, 7, 0x0e, 2), m(6, 7, 0x0e, 3)];
        assert_eq!(place_of(&list, &m(4, 0, 0x0c, 1)), Some(0));
        assert_eq!(place_of(&list, &m(5, 3, 0x0c, 1)), Some(1));
        assert_eq!(place_of(&list, &m(7, 0, 0x0c, 1)), Some(3));
        // Of the same time, the kind's pass runs on into the next step's.
        assert_eq!(place_of(&list, &m(5, 7, 0x2e, 1)), Some(3));
        // The first's step, time and kind, its sender not below the new kind: no place.
        let first = vec![m(5, 0, 0x0c, 20)];
        assert_eq!(place_of(&first, &m(5, 0, 0x0c, 20)), None);
        assert_eq!(place_of(&first, &m(5, 0, 0x0c, 3)), Some(0));
    }
}
