//! The main screen's lists of units and messages (civ3/game/unit_spawn.cpp, civ3/ui/animator.cpp):
//!
//! - unit-id-list: a list of unit ids (main_screen.h's UnitIdList) of none to three nodes, linked by their
//!   next and prev, its first, last and count theirs;
//! - unit-id-after: after it, none or one of its nodes, as the cycle's cursor is;
//! - message-animator: the animator (animator.h) with none to four map messages being shown, each a
//!   message of 0x170 bytes whose index is its slot.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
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
            let n = edge_or_choice(cx, edge, &[0usize, 1, 3]);
            let vtable = cx.rng.getrandbits(32);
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
        "unit-id-after" => {
            let nodes = cx.ctx.get::<Nodes>().map_or(Vec::new(), |n| n.0.clone());
            if nodes.is_empty() || edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.3) {
                0
            } else {
                *cx.rng.choice_ref(&nodes)
            }
        }
        _ => {
            let n = edge_or_choice(cx, edge, &[0usize, 1, 4]);
            let mut animator = cx.rng.randbytes(ANIMATOR_SIZE);
            for slot in 0..n {
                let mut m = cx.rng.randbytes(MESSAGE_SIZE);
                m[MESSAGE_INDEX..MESSAGE_INDEX + 4].copy_from_slice(&(slot as u32).to_le_bytes());
                let at = place_bytes(cx, &m)?;
                animator[MESSAGES + 4 * slot..MESSAGES + 4 * slot + 4].copy_from_slice(&d(at));
            }
            animator[MESSAGE_COUNT..MESSAGE_COUNT + 4].copy_from_slice(&d(n as i64));
            place_bytes(cx, &animator)?
        }
    };
    int(v)
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("unit-id-list", 3), KindDecl::new("unit-id-after", 1), KindDecl::new("message-animator", 3)];
    common::module("unit_id_lists", kinds, value)
}
