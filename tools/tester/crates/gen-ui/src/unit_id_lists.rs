//! The main screen's lists of units and messages (civ3/game/unit_spawn.cpp, civ3/ui/animator.cpp):
//!
//! - unit-id-list: a list of unit ids (main_screen.h's UnitIdList) of none to three nodes, linked by their
//!   next and prev, its first, last and count theirs;
//! - unit-id-after: after it, none or one of its nodes, as the cycle's cursor is;
//! - message-animator: the animator (animator.h) with none to four map messages being shown, each a
//!   message of 0x170 bytes whose index is its slot.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{CopyRule, KindDecl, Module};
use civ3_gen_controls::engine_control_parts::{install_section, text_lines};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

const NODE_SIZE: usize = 0x10;
const ANIMATOR_SIZE: usize = 0x1AF0;
const MESSAGES: usize = 0x1810;
const MESSAGE_COUNT: usize = 0x18D8;
const MESSAGE_SIZE: usize = 0x170;
const MESSAGE_INDEX: usize = 0x20;

struct Nodes(Vec<i64>);

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    let v = match k.base {
        "unit-id-list" => {
            // The screen's cycle list, which holds the node its cursor is on when it inserts (0x004dbc85).
            let n = if cx.ctx.function == "unit_id_list_insert" {
                edge_or_choice(cx, edge, &[1usize, 1, 3])
            } else {
                edge_or_choice(cx, edge, &[0usize, 1, 3])
            };
            let vtable = if cx.ctx.function == "unit_id_list_delete" {
                let vt = cx.places["unit_id_node_vtable"];
                cx.st.write32(vt, cx.guests["copy:unit_id_node_delete"].entry());
                vt
            } else {
                cx.rng.getrandbits(32)
            };
            let mut nodes = Vec::with_capacity(n);
            for _ in 0..n {
                let mut node = vec![0u8; NODE_SIZE];
                node[0..4].copy_from_slice(&(vtable as u32).to_le_bytes());
                let id = cx.rng.randrange_to(40) as u32;
                node[4..8].copy_from_slice(&id.to_le_bytes());
                nodes.push(place_bytes(cx, &node)?);
            }
            for (i, &node) in nodes.iter().enumerate() {
                let next = nodes.get(i + 1).copied().unwrap_or(0);
                let prev = if i == 0 { 0 } else { nodes[i - 1] };
                cx.st.write(node + 8, &[d(next), d(prev)].concat());
            }
            let (first, last) = (nodes.first().copied().unwrap_or(0), nodes.last().copied().unwrap_or(0));
            cx.ctx.set(Nodes(nodes));
            place_bytes(cx, &[d(vtable), d(n as i64), d(first), d(last)].concat())?
        }
        // The screen's cycle cursor that main_screen_select_unit inserts at, a node of the list: its loop stops
        // on none (0x004dbc85).
        "unit-id-cursor" => {
            let nodes = cx.ctx.get::<Nodes>().map(|n| n.0.clone()).expect("a unit-id-cursor needs its list's nodes");
            *cx.rng.choice_ref(&nodes)
        }
        "unit-id-after" => {
            let nodes = cx.ctx.get::<Nodes>().map_or(Vec::new(), |n| n.0.clone());
            if nodes.is_empty() || edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.3) {
                0
            } else {
                *cx.rng.choice_ref(&nodes)
            }
        }
        "map-message" => {
            let m = map_message(cx)?;
            // The show's waiting for its first second, which its timer's callback ends as the pump runs it.
            if cx.ctx.function == "map_message_show" {
                cx.ctx.pump_clears = m + 4;
            }
            m
        }
        // A message's key in the script, one of those the game passes, and the lines of its section that the
        // text reader's stub gives: the install's, or a scenario's own script's, which may hold the directives
        // a map message reads (#timer, script_line_condition's 7) or skips (the other keywords and conditions),
        // or end at an unknown one (a condition of -1).
        "message-key" => {
            let key = *cx.rng.choice_ref(&[&b"COMBATCONQUER"[..], &b"LANDCONQUER"[..], &b"NOTAMPHIB"[..]]);
            let lines: Vec<Vec<u8>> = if cx.rng.random() < 0.6 {
                install_section(key)
            } else {
                let own: &[&str] = *cx.rng.choice_ref(&[
                    &["#timer 5", "Only some units may."][..],
                    &["Our forces", "#advisor 2", " took it."][..],
                    &["#civ 1", "#timer 12"][..],
                    &["First", "#unknown word", "Never read"][..],
                ]);
                own.iter().map(|l| l.as_bytes().to_vec()).collect()
            };
            text_lines(cx, &lines)?;
            let mut text = key.to_vec();
            text.push(0);
            place_bytes(cx, &text)?
        }
        // One of the animator's messages that message-animator made.
        "animator-message" => {
            let messages = cx.ctx.get::<Messages>().map_or(Vec::new(), |m| m.0.clone());
            if messages.is_empty() {
                map_message(cx)?
            } else {
                *cx.rng.choice_ref(&messages)
            }
        }
        // A rectangle on the screen that a message's place is tested against.
        "message-rect" => {
            let left = cx.rng.randrange_to(1024);
            let top = cx.rng.randrange_to(768);
            let (w, h) = (cx.rng.randrange_to(200), cx.rng.randrange_to(30));
            place_bytes(cx, &[d(left), d(top), d(left + w), d(top + h)].concat())?
        }
        // The animator of its static place (the global animator), as message-animator's.
        "message-animator-global" => {
            let at = cx.places["animator"];
            message_animator(cx, edge, Some(at))?;
            return Ok(Val::Int(cx.st.read_word32(at).unwrap_or(0)));
        }
        _ => message_animator(cx, edge, None)?,
    };
    int(v)
}

/// The messages message-animator made.
struct Messages(Vec<i64>);

/// The animator with none to four of its messages shown, at `at` or a place of its own.
fn message_animator(cx: &mut Cx, edge: Option<usize>, at: Option<i64>) -> R<i64> {
    let n = edge_or_choice(cx, edge, &[0usize, 1, 4]);
    let mut animator = cx.rng.randbytes(ANIMATOR_SIZE);
    // Its frequency, which its start-up (0x004ee9f0, screens_start_up.cpp) takes from QueryPerformanceFrequency,
    // whose answer is always 10,000,000 (hle/src/k32_time.cpp).
    animator[0..8].copy_from_slice(&10_000_000u64.to_le_bytes());
    let mut messages = Vec::with_capacity(n);
    for slot in 0..n {
        let m = map_message(cx)?;
        cx.st.write32(m + MESSAGE_INDEX as i64, slot as i64);
        animator[MESSAGES + 4 * slot..MESSAGES + 4 * slot + 4].copy_from_slice(&d(m));
        messages.push(m);
    }
    animator[MESSAGE_COUNT..MESSAGE_COUNT + 4].copy_from_slice(&d(n as i64));
    cx.ctx.set(Messages(messages));
    match at {
        Some(a) => {
            cx.st.write(a, &animator);
            Ok(a)
        }
        None => place_bytes(cx, &animator),
    }
}

/// A map message (main_screen.h's MapMessage) as the main screen's turns' start and its shows leave it: its
/// font (whose height the place reads: its 0x8, 0xc and 0x10), its colours, its tile, its slot, whether it is
/// lowered, on the screen and shown, its place, a short text and its times; the rest the driver's fill.
fn map_message(cx: &mut Cx) -> R<i64> {
    let ascent = *cx.rng.choice_ref(&[-1i64, 9, 12]);
    let font = place_bytes(cx, &[d(0), d(0), d(ascent), d(14), d(3), d(0), d(0), d(0)].concat())?;
    let mut m = cx.rng.randbytes(MESSAGE_SIZE);
    let put = |m: &mut Vec<u8>, at: usize, v: i64| m[at..at + 4].copy_from_slice(&d(v));
    put(&mut m, 0x8, font);
    put(&mut m, 0xC, 0x80000000);
    put(&mut m, 0x10, *cx.rng.choice_ref(&[-1i64, -1, 0x8000_0000]));
    put(&mut m, 0x14, *cx.rng.choice_ref(&[0x8000_FFFFi64, 0x8000_7FFF]));
    put(&mut m, 0x18, cx.rng.randrange_to(100));
    put(&mut m, 0x1C, cx.rng.randrange_to(100));
    put(&mut m, MESSAGE_INDEX, cx.rng.randrange_to(50));
    m[0x24] = cx.rng.randrange_to(2) as u8;
    m[0x25] = cx.rng.randrange_to(2) as u8;
    m[0x26] = cx.rng.randrange_to(2) as u8;
    let left = cx.rng.randrange_to(1000);
    let top = cx.rng.randrange_to(740);
    for (k, v) in [left, top, left + 1 + cx.rng.randrange_to(200), top + 1 + cx.rng.randrange_to(20)].into_iter().enumerate() {
        put(&mut m, 0x28 + 4 * k, v);
    }
    let text = *cx.rng.choice_ref(&[&b"\0"[..], &b"Rome\0"[..], &b"Our forces have captured the city.\0"[..]]);
    m[0x68..0x68 + text.len()].copy_from_slice(text);
    put(&mut m, 0x168, cx.rng.getrandbits(32));
    put(&mut m, 0x16C, *cx.rng.choice_ref(&[3000i64, 5000, 0]));
    place_bytes(cx, &m)
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("unit-id-list", 3), KindDecl::new("unit-id-after", 1), KindDecl::new("unit-id-cursor", 1), KindDecl::new("message-animator", 3),
        KindDecl::new("message-animator-global", 3),
        KindDecl::new("map-message", 1),
        KindDecl::new("message-key", 1),
        KindDecl::new("animator-message", 1),
        KindDecl::new("message-rect", 1),
    ];
    let mut m = common::module("unit_id_lists", kinds, value);
    m.copies = vec![CopyRule { slot: "unit_id_node", names: &["unit_id_node_delete"], bases: &["unit-id-list"] }];
    m
}
