//! The base of jgl.dll's objects and the list of every one of them (jgl/include/jgl/object.h):
//!
//! - jgl-objects: the list (the global at 0x10070d34) as the objects' constructors and
//!   destructors leave it: a ring of nodes (0x14 bytes each, from operator new, linked both
//!   ways from the head), one of each live object, the state's (common.rs's `Live`) and a few
//!   palettes besides (the game keeps hundreds of objects: every surface, sprite, palette and
//!   font); its count of them; the cursor at one of them (the node the add made last, or the
//!   one before the node the destructor took out last) and its object in `current`; each
//!   node's flag and the list's copy of it 0, the base constructor's (0x1000131f, its add's
//!   only caller). An empty list has no head or cursor, and `current` the object whose
//!   destruction emptied it, or none since the start-up (0x10001250, which clears the list).
//! - jgl-object-list: a pointer to that list, which the add (0x100014b0) is given (its only
//!   caller, the base constructor, passes the global's address).
//! - jgl-object: an object of the list (a palette, the class of the fewest dependencies), or,
//!   for the base constructor, the new block its derived constructor got from operator new
//!   (graphsy's slots 0x78 to 0x80), not yet in the list.
//! - jgl-object-node: a node of the list that the base destructor has just taken out of the
//!   ring, which its own scalar deleting destructor (0x10001530) is called on: its links are
//!   still its old neighbours'.
//! - jgl-node-flag: the add's flag, 0 (the base constructor's, its only caller).
//! - jgl-delete-flags: a scalar deleting destructor's flags, 1: every call of an object's slot
//!   0 and of a node's passes 1 (the list's delete_all, 0x10001410; the base destructor,
//!   0x100013b9 and 0x100013d6; the exe's releases of its palettes, surfaces and sprites).
//!
//! The list's nodes and its objects come from operator new, which the original's add uses
//! unchecked (it writes through the node it got, null or not): a failed allocation crashes
//! the game, so the states have none (`allocations_hold`), but for graphsy's makes, which test
//! their object's block before the constructor adds its node: in some of their states the
//! first allocation fails (`allocation_limit`).

use crate::common::{block, lives, vtable};
use crate::palette;
use civ3_gen::args::Val;
use civ3_gen::harness::{image_place, GenError};
use civ3_gen::state::Sparse;
use civ3_gen_world::cx::Cx;

pub const OBJECT_LIST: i64 = 0x10070d34;
pub const LIST_VTABLE: i64 = 0x10068218;
pub const OBJECT_VTABLE: i64 = 0x1006821c;
pub const NODE_VTABLE: i64 = 0x10068220;
pub const NODE_SIZE: i64 = 0x14;
const LIST_SIZE: usize = 0x1c;
/// The slots of a node's vtable, one: its scalar deleting destructor.
pub const NODE_SLOTS: [(i64, &str); 1] = [(0x00, "object_node_delete")];

/// The kinds and their edge cases: an empty list, of one object and of several.
pub const KINDS: [(&str, i64); 6] =
    [("jgl-objects", 3), ("jgl-object-list", 3), ("jgl-object", 2), ("jgl-object-node", 2), ("jgl-node-flag", 1), ("jgl-delete-flags", 1)];

/// Nodes of `objects` in a ring at new places, each pointing to its neighbours, with its node
/// vtable and flag 0: their addresses.
fn ring(cx: &mut Cx, objects: &[i64]) -> Result<Vec<i64>, GenError> {
    let mut nodes = Vec::with_capacity(objects.len());
    for _ in objects {
        nodes.push(block(cx, NODE_SIZE)?);
    }
    let n = nodes.len();
    for k in 0..n {
        let mut node = Sparse::new(NODE_SIZE as usize);
        node.put_u32(0, image_place(NODE_VTABLE));
        node.put_u32(4, nodes[(k + n - 1) % n]);
        node.put_u32(8, nodes[(k + 1) % n]);
        node.put_u32(0xc, objects[k]);
        node.put(0x10, &[0]);
        cx.st.write_sparse(nodes[k], &node);
    }
    Ok(nodes)
}

/// The list global's bytes, of the state's live objects and `extra` palettes besides, in an
/// order drawn; with `edge` 0 empty, 1 of one object, 2 of several.
fn list(cx: &mut Cx, edge: Option<usize>) -> Result<Sparse, GenError> {
    cx.ctx.allocations_hold = true;
    // Graphsy's makes (slots 0x74 to 0x80) test the object's own block: where guest memory
    // runs out, jgl's heap gives null (its TLSF heap, hle/src/k32_memory.cpp), and the make
    // returns none, before any node's allocation.
    if cx.ctx.function.starts_with("graphsy_new_") && (edge == Some(0) || edge.is_none() && cx.rng.random() < 0.15) {
        cx.ctx.allocation_limit = Some(0);
    }
    vtable(cx, NODE_VTABLE, &NODE_SLOTS);
    let mut objects = lives(cx);
    let extra = match edge {
        Some(0) if objects.is_empty() => 0,
        Some(1) => usize::from(objects.is_empty()),
        Some(_) => 3,
        None => cx.rng.randrange(0, 4) as usize,
    };
    for _ in 0..extra {
        objects.push(palette::palette(cx, None)?);
    }
    // The order of a game's constructions.
    for k in (1..objects.len()).rev() {
        let j = cx.rng.randrange(0, k as i64 + 1) as usize;
        objects.swap(k, j);
    }
    let mut data = Sparse::new(LIST_SIZE);
    data.put_u32(0, image_place(LIST_VTABLE));
    data.put(8, &[0]);
    data.put_u32(0x18, 0);
    if objects.is_empty() {
        // `current` as the last destruction or the start-up left it.
        let current = if cx.rng.random() < 0.5 { 0 } else { block(cx, palette::SIZE)? };
        for (at, v) in [(4, current), (0xc, 0), (0x10, 0), (0x14, 0)] {
            data.put_u32(at, v);
        }
        return Ok(data);
    }
    let nodes = ring(cx, &objects)?;
    let cursor = cx.rng.randrange(0, nodes.len() as i64) as usize;
    for (at, v) in [(4, objects[cursor]), (0xc, nodes.len() as i64), (0x10, nodes[0]), (0x14, nodes[cursor])] {
        data.put_u32(at, v);
    }
    Ok(data)
}

/// The list made at its global's place.
fn the_list(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let at = image_place(OBJECT_LIST);
    let data = list(cx, edge)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(match base {
        "jgl-objects" => Val::Bytes(list(cx, edge)?),
        "jgl-object-list" => Val::Int(the_list(cx, edge)?),
        "jgl-object" if matches!(cx.ctx.function.as_str(), "object_construct" | "object_list_add") => {
            // The new block, of a palette's size, which the base constructor's vtable and
            // the derived constructor's fields then take; its bytes the heap's.
            cx.ctx.allocations_hold = true;
            Val::Int(block(cx, palette::SIZE)?)
        }
        "jgl-object" => Val::Int(palette::palette(cx, edge)?),
        "jgl-object-node" => {
            // Taken out of a ring of two or more: its old neighbours, which its delete does
            // not read.
            let neighbours = [block(cx, NODE_SIZE)?, block(cx, NODE_SIZE)?];
            let node = block(cx, NODE_SIZE)?;
            let mut data = Sparse::new(NODE_SIZE as usize);
            data.put_u32(0, image_place(NODE_VTABLE));
            let (prev, next) = match edge {
                Some(0) => (neighbours[0], neighbours[0]),
                _ => (neighbours[0], neighbours[1]),
            };
            data.put_u32(4, prev);
            data.put_u32(8, next);
            data.put_u32(0xc, block(cx, palette::SIZE)?);
            data.put(0x10, &[0]);
            cx.st.write_sparse(node, &data);
            Val::Int(node)
        }
        "jgl-node-flag" => Val::Int(0),
        "jgl-delete-flags" => Val::Int(1),
        other => unreachable!("no jgl object kind {other}"),
    })
}
