//! The network layer's state (civ3/include/civ3/net/layer.h), as the layer's handler and the
//! game leave it:
//!
//! - mp-received-queue (the global mp_received): the queue of the messages that came, a
//!   std::deque made by the handler's appends (0x0049c640) and the take's removals (0x0049b100),
//!   which a model of MSVC 6's deque replays: none to a few blocks' worth of appends, the map
//!   grown where its last place is reached, and some of them taken again, so that the queue's
//!   first is anywhere in its block, its last block's end included. Each message is a head of
//!   its own (the handler's block of a received message, at least a head's size), of a kind of
//!   the game's, from a player's slot.
//! - mp-hosts (the global mp_hosts): the hosts found, a std::list of entries as the handler of
//!   a search's answer makes them (0x0049b680): none to a few, each found at a tick near the
//!   expiry's edge or long before (0 for one whose answer changed size), with a round trip and
//!   an answer of the size mp_session_describe gives (0x12c bytes), the address the rewrite's
//!   0 (civ3/net/layer.cpp keeps the host's address on the host's side: layer_state.cpp's
//!   entries are made with 0 at 0x50, the only writer of the rewrite's).
//! - mp-hosts-unmade (the global mp_hosts): the list before its static initialiser, the
//!   loader's zeros, at the process's start, where allocations hold: the initialiser's one
//!   allocation is unchecked (0x0049b451), and nothing has taken memory yet.
//! - mp-host-index: an index of the hosts found, as the lobby asks for them: from 0 up to the
//!   first past the list's last, where its loop stops (0x00481efe..0x00481f13).
//! - mp-slots (the global mp_slot_words, with the names of mp_slot_names): the setup's eight
//!   slots of players gone or joined, as the handler's destroy (0x0049bbd3), the poll's slot
//!   joined (0x00468fe6) and error_message fill them in turn, first free first: each an id, a
//!   record's or another machine's, its name (a record's or another), and its word, DirectPlay's
//!   reason (1 to 4), the poll's 1 or error_message's 0; the free ones' name, id and word 0, as
//!   the departures' handling and the main menu leave them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

/// The deque's layout (layer.h's MessageDequeLayout): its iterators' four dwords each, from 4
/// and 0x14, the map and its size, the count; a block of 0x400 pointers.
const BEGIN: usize = 0x04;
const END: usize = 0x14;
const MAP: usize = 0x24;
const MAP_SIZE: usize = 0x28;
const SIZE: usize = 0x2c;
const BLOCK: i64 = 0x1000;
/// A message's head (message.h): its size, kind and sender.
const HEAD: usize = 0x30;
/// The list's (HostListLayout) and an entry's (HostEntryLayout) fields.
const ENTRY: i64 = 0x9c;
const REPLY: i64 = 0x12c;
/// The expiry's three intervals of TCP/IP's 1500 ms (layer.h's enum_interval_ms).
const KEPT: i64 = 3 * 1500;
/// The setup's slots: names of 0x104 bytes, the ids, then the words.
const SLOTS: usize = 8;
const SLOT_NAME: i64 = 0x104;
/// The players' records (mp_player.h): 0x63c bytes, the id the dword before the name.
const RECORD: i64 = 0x63c;

/// The model's deque: the map's places (block addresses), and its iterators as
/// (block's place, element) pairs, which `write` lays out.
struct Deque {
    map: i64,
    map_size: i64,
    places: Vec<i64>,
    begin: (i64, i64),
    end: (i64, i64),
    size: i64,
}

impl Deque {
    fn new() -> Self {
        Deque { map: 0, map_size: 0, places: Vec::new(), begin: (0, 0), end: (0, 0), size: 0 }
    }
    fn block_of(&self, node: i64) -> i64 {
        self.places[((node - self.map) / 4) as usize]
    }
    fn set_place(&mut self, node: i64, block: i64) {
        let k = ((node - self.map) / 4) as usize;
        self.places[k] = block;
    }
    /// The map grown to `count` places, the old ones from a quarter of it on (0x0049c990).
    fn grow(&mut self, cx: &mut Cx, count: i64) -> R<i64> {
        let map = place_bytes(cx, &vec![0; (4 * count) as usize])?;
        let at = map + 4 * (count >> 2);
        let first = (self.begin.0 - self.map) / 4;
        let last = (self.end.0 - self.map) / 4;
        let mut places = vec![0; count as usize];
        for (i, k) in (first..=last).enumerate() {
            places[((at - map) / 4) as usize + i] = self.places[k as usize];
        }
        self.places = places;
        self.map = map;
        self.map_size = count;
        Ok(at)
    }
    /// A new block after the last, in the map's next place or a grown map's.
    fn place(&mut self, cx: &mut Cx, block: i64) -> R<()> {
        if self.end.0 < self.map + 4 * self.map_size - 4 {
            self.end.0 += 4;
            self.set_place(self.end.0, block);
            self.end.1 = block;
            return Ok(());
        }
        let blocks = ((self.end.0 - self.begin.0) >> 2) + 1;
        let next_off = self.begin.1;
        let at = self.grow(cx, 2 * blocks)?;
        let last = at + 4 * blocks;
        self.set_place(last, block);
        self.begin.0 = at;
        self.begin.1 = next_off;
        self.end = (last, block);
        Ok(())
    }
    /// MSVC 6's push_back (0x0049c640), its elements' values kept by the caller.
    fn push(&mut self, cx: &mut Cx, values: &mut Vec<(i64, i64)>, message: i64) -> R<()> {
        let end_last = if self.size > 0 { self.block_of(self.end.0) + BLOCK } else { 0 };
        if self.size > 0 && self.end.1 != end_last {
            let slot = self.end.1;
            self.end.1 = slot + 4;
            values.push((slot, message));
            if slot + 4 == end_last {
                let block = place_bytes(cx, &vec![0; BLOCK as usize])?;
                self.place(cx, block)?;
            }
            self.size += 1;
            return Ok(());
        }
        let block = place_bytes(cx, &vec![0; BLOCK as usize])?;
        if self.size == 0 {
            self.map_size = 2;
            self.map = place_bytes(cx, &[0; 8])?;
            self.places = vec![0, block];
            self.begin = (self.map + 4, block + BLOCK / 2);
            self.end = self.begin;
        } else {
            self.place(cx, block)?;
        }
        let slot = self.end.1;
        self.end.1 = slot + 4;
        values.push((slot, message));
        self.size += 1;
        Ok(())
    }
    /// The take's removal of the first (0x0049b16b), its freed blocks left as they are.
    fn pop(&mut self) {
        self.begin.1 += 4;
        self.size -= 1;
        let last = self.block_of(self.begin.0) + BLOCK;
        if self.size != 0 && self.begin.1 != last {
            return;
        }
        self.begin.0 += 4;
        if self.size == 0 {
            self.begin = (0, 0);
            self.end = (0, 0);
        } else {
            self.begin.1 = self.block_of(self.begin.0);
        }
    }
    fn iterator(&self, it: (i64, i64)) -> [i64; 4] {
        if it.0 == 0 {
            return [0; 4];
        }
        let block = self.block_of(it.0);
        [block, block + BLOCK, it.1, it.0]
    }
}

/// The queue: a count of appends and of takes of them. The messages still queued are placed,
/// a few at most; those taken were given back and freed (mp_message_return), so the slots
/// they leave point to one block that stands for them, which nothing reads again.
fn received_queue(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let (pushes, pops) = match edge {
        Some(0) => (0, 0),
        Some(1) => (1, 0),
        Some(2) => (0x401, 0x3ff),
        Some(3) => (0x400, 0x3fe),
        _ => {
            let pushes = cx.rng.choice(&[1, 2, 3, 6, 0x200, 0x3ff, 0x400, 0x401, 0x5ff, 0x600]);
            let pops = (pushes - cx.rng.randrange(1, 9)).max(0);
            (pushes, pops)
        }
    };
    let kept = (pushes - pops) as usize;
    let mut bytes = vec![0u8; HEAD * (kept + 1)];
    for k in 0..=kept {
        let m = &mut bytes[k * HEAD..(k + 1) * HEAD];
        let size = HEAD as i64 + 4 * cx.rng.randrange(0, 0x40);
        m[0..4].copy_from_slice(&d(size));
        m[4..8].copy_from_slice(&d(cx.rng.randrange(1, 0x74)));
        m[0x10..0x14].copy_from_slice(&d(cx.rng.randrange(1, 9)));
        m[0x24..0x28].copy_from_slice(&d(cx.rng.randrange(0, 0x1_0000_0000)));
    }
    let messages = place_bytes(cx, &bytes)?;
    let mut q = Deque::new();
    let mut values = Vec::new();
    for k in 0..pushes {
        let m = if k < pops { messages + (kept * HEAD) as i64 } else { messages + (k - pops) * HEAD as i64 };
        q.push(cx, &mut values, m)?;
    }
    for _ in 0..pops {
        q.pop();
    }
    for (slot, message) in values {
        cx.st.write32(slot, message);
    }
    let mut s = Sparse::new(0x30);
    for (k, v) in q.iterator(q.begin).iter().enumerate() {
        s.put_u32(BEGIN + 4 * k, *v);
    }
    for (k, v) in q.iterator(q.end).iter().enumerate() {
        s.put_u32(END + 4 * k, *v);
    }
    s.put_u32(MAP, q.map);
    s.put_u32(MAP_SIZE, q.map_size);
    s.put_u32(SIZE, q.size);
    Ok(Val::Bytes(s))
}

/// The hosts found: the list's sentinel and its nodes in order, each entry with its answer.
fn hosts(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let n = match edge {
        Some(0) => 0,
        Some(1) => 1,
        _ => cx.rng.choice(&[1, 2, 3, 5]),
    };
    let mut entries = Vec::new();
    for _ in 0..n {
        let mut e = vec![0u8; (ENTRY + REPLY) as usize];
        let found = match cx.rng.randrange_to(5) {
            0 => 0,
            _ => cx.rng.randrange(0, 0x1_0000_0000),
        };
        e[0..4].copy_from_slice(&d(found));
        e[4..8].copy_from_slice(&d(cx.rng.randrange(0, KEPT)));
        let name_len = cx.rng.randrange(0, 0x40) as usize;
        for b in &mut e[8..8 + name_len] {
            *b = cx.rng.randrange(0x20, 0x7f) as u8;
        }
        e[0x4c..0x50].copy_from_slice(&d(REPLY));
        e[0x54..0x58].copy_from_slice(&d(0x48));
        for b in &mut e[0x5c..0x6c] {
            *b = cx.rng.randrange(0, 0x100) as u8;
        }
        e[0x7c..0x80].copy_from_slice(&d(8));
        for b in &mut e[ENTRY as usize..] {
            *b = cx.rng.randrange(0, 0x100) as u8;
        }
        let at = place_bytes(cx, &e)?;
        cx.st.write32(at + 0x48, at + ENTRY);
        entries.push(at);
    }
    let head = place_bytes(cx, &[0; 0xc])?;
    let mut nodes = Vec::new();
    for &e in &entries {
        let node = place_bytes(cx, &[0; 0xc])?;
        cx.st.write32(node + 8, e);
        nodes.push(node);
    }
    let ring: Vec<i64> = std::iter::once(head).chain(nodes.iter().copied()).collect();
    for (i, &node) in ring.iter().enumerate() {
        cx.st.write32(node, ring[(i + 1) % ring.len()]);
        cx.st.write32(node + 4, ring[(i + ring.len() - 1) % ring.len()]);
    }
    let mut s = Sparse::new(0xc);
    s.put_u32(4, head);
    s.put_u32(8, n);
    cx.ctx.set(HostCount(n));
    Ok(Val::Bytes(s))
}

/// The count of the state's hosts found, for its indexes.
#[derive(Clone)]
struct HostCount(i64);

/// The setup's slots, filled first free first, so that the ids are in the first and the rest
/// free; or now and then with a free one between, which the departures' handling leaves.
fn slots(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let names = cx.places["mp_slot_names"];
    let records = cx.places["mp_player_records"];
    let filled = match edge {
        Some(0) => 0,
        Some(1) => SLOTS,
        _ => cx.rng.randrange(0, SLOTS as i64 + 1) as usize,
    };
    let mut s = Sparse::new(0x40);
    for k in 0..SLOTS {
        let used = k < filled && !(k > 0 && cx.rng.random() < 0.1);
        let at = names + SLOT_NAME * k as i64;
        if !used {
            cx.st.write(at, &[0]);
            s.put_u32(4 * k, 0);
            s.put_u32(0x20 + 4 * k, 0);
            continue;
        }
        let record = records + RECORD * cx.rng.randrange(1, 9);
        let id = if cx.rng.random() < 0.6 { cx.st.read_word32(record - 4).unwrap_or(0) } else { 0 };
        let id = if id == 0 { cx.rng.randrange(1, 0x1_0000_0000) } else { id };
        let name: Vec<u8> = if cx.rng.random() < 0.5 {
            let held = cx.st.read_written(record, 0x103).map(|b| b.to_vec()).unwrap_or_default();
            held.into_iter().take_while(|b| *b != 0).collect()
        } else {
            (0..cx.rng.randrange(1, 0x20)).map(|_| cx.rng.randrange(0x20, 0x7f) as u8).collect()
        };
        let mut text = name;
        text.push(0);
        cx.st.write(at, &text);
        s.put_u32(4 * k, id);
        s.put_u32(0x20 + 4 * k, cx.rng.choice(&[0, 1, 1, 2, 3, 4]));
    }
    Ok(Val::Bytes(s))
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-received-queue" => received_queue(cx, edge),
        "mp-hosts" => hosts(cx, edge),
        "mp-slots" => slots(cx, edge),
        "mp-hosts-unmade" => {
            cx.ctx.allocations_hold = true;
            let mut s = Sparse::new(0xc);
            for at in [0, 4, 8] {
                s.put_u32(at, 0);
            }
            Ok(Val::Bytes(s))
        }
        "mp-host-index" => {
            let n = cx.ctx.get::<HostCount>().map_or(0, |c| c.0);
            int(cx.rng.randrange(0, n + 1))
        }
        _ => panic!("mp_layer: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("mp-received-queue", 4),
        KindDecl::new("mp-hosts", 2),
        KindDecl::new("mp-slots", 2),
        KindDecl::new("mp-host-index", 1),
        KindDecl::new("mp-hosts-unmade", 1),
    ];
    common::module("mp_layer", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
