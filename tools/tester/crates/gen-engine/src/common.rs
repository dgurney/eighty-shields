//! What the engine's modules share: Python's small helpers, and how their kinds join ui.py's
//! one loop.

use civ3_gen::args::Val;
use civ3_gen::harness::GenError;
use civ3_gen::state::{Sparse, Where, M32};
use civ3_gen_core::registry::{KindDecl, Loop, Module, ValueFn};
use civ3_gen_core::ui_order::UI_ORDER;
use civ3_gen_world::cx::Cx;

pub type R<T> = Result<T, GenError>;
pub type Slots<'a> = &'a [(i64, &'a str)];

/// `struct.pack("<I", v & 0xffffffff)`.
pub fn d(v: i64) -> [u8; 4] {
    ((v & M32) as u32).to_le_bytes()
}

/// `b"".join(d(v) for v in vals)`.
pub fn words(vals: &[i64]) -> Vec<u8> {
    vals.iter().flat_map(|v| d(*v)).collect()
}

pub fn place(cx: &mut Cx, size: i64) -> R<i64> {
    cx.lay.place(cx.rng, size, 0)
}

pub fn entry(cx: &Cx, name: &str) -> i64 {
    cx.guests[name].entry()
}

/// `read_written`: Python's raises where no write holds it, which ends its run.
pub fn read(cx: &mut Cx, at: i64, size: usize) -> Vec<u8> {
    cx.st.read_written(at, size).unwrap_or_else(|| panic!("no write holds {size:#x} bytes at {at:#x}")).to_vec()
}

pub fn word(cx: &mut Cx, at: i64) -> i64 {
    cx.st.read_word32(at).unwrap_or_else(|| panic!("no write holds the dword at {at:#x}"))
}

/// `<i` of what `read_written` gives.
pub fn signed(cx: &mut Cx, at: i64) -> i64 {
    word(cx, at) as u32 as i32 as i64
}

/// A stack input or a global, by its record's name.
pub fn reached(cx: &mut Cx, input: &str, why: &str) {
    cx.st.mark_reached(Where::Name(input.to_owned()), why, 4);
}

/// Bytes of the state that are an edge case the game reaches.
pub fn reached_bytes(cx: &mut Cx, at: i64, why: &str, size: i64) {
    cx.st.mark_reached(Where::Address(at), why, size);
}

/// `drawing.table` and `ui.vtable_of`, which draw alike: a table of those callbacks, the
/// driver's random words elsewhere. A slot listed twice takes its last, as `dict | dict` does.
pub fn table(cx: &mut Cx, slots: Slots) -> R<i64> {
    let size = slots.iter().map(|s| s.0).max().unwrap() + 4;
    let mut data = Sparse::new(size as usize);
    for (offset, name) in slots {
        data.put(*offset as usize, &d(entry(cx, name)));
    }
    let at = place(cx, size)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The vtable word of `at`: a new table of `slots`.
pub fn write_table(cx: &mut Cx, at: i64, slots: Slots) -> R<()> {
    let t = table(cx, slots)?;
    cx.st.write(at, &d(t));
    Ok(())
}

/// `lay.place` and `st.write` of a text with its terminator.
pub fn string(cx: &mut Cx, text: &[u8]) -> R<i64> {
    let at = place(cx, text.len() as i64 + 1)?;
    let mut bytes = text.to_vec();
    bytes.push(0);
    cx.st.write(at, &bytes);
    Ok(at)
}

/// A rectangle of its own.
pub fn rect(cx: &mut Cx, r: [i64; 4]) -> R<i64> {
    let at = place(cx, 16)?;
    cx.st.write(at, &words(&r));
    Ok(at)
}

/// ui.py adds these to every kind with an entry of GUESTS, however its module named them.
const SUFFIX: [&str; 5] = ["surface_width", "surface_height", "surface_color_key", "window_run", "unit_count_2c"];

/// A kind with an entry of ui.GUESTS: those names, then ui.py's five. A kind with no entry is
/// a plain `KindDecl::new`.
pub fn kind(base: &'static str, edges: i64, names: &[&'static str]) -> KindDecl {
    let all: Vec<(&'static str, Option<i64>)> = names.iter().chain(SUFFIX.iter()).map(|n| (*n, None)).collect();
    KindDecl::new(base, edges).guests(all.leak())
}

/// `dict.fromkeys(names)`: each name's first place.
pub fn distinct(names: &[&'static str]) -> Vec<&'static str> {
    let mut out: Vec<&'static str> = Vec::new();
    for n in names {
        if !out.contains(n) {
            out.push(*n);
        }
    }
    out
}

/// A module of ui.py's: its kinds join the one order of slot `ui`.
pub fn module(name: &'static str, kinds: Vec<KindDecl>, value: ValueFn) -> Module {
    Module { name, slot: Some("ui"), kinds, looping: Some(Loop::Order(UI_ORDER)), value: Some(value), ..Module::default() }
}

/// What ui.value does before any module's: the interface allocates unchecked, so a failed
/// allocation would crash the game.
pub fn hold_allocations(cx: &mut Cx) {
    cx.ctx.allocations_hold = true;
}

/// `edge if edge is not None else rng.randrange(n)`.
pub fn edge_or_randrange(cx: &mut Cx, edge: Option<usize>, n: i64) -> usize {
    match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(n) as usize,
    }
}

/// `xs[edge] if edge is not None else rng.choice(xs)`.
pub fn edge_or_choice<T: Copy>(cx: &mut Cx, edge: Option<usize>, xs: &[T]) -> T {
    match edge {
        Some(e) => xs[e],
        None => cx.rng.choice(xs),
    }
}

/// `xs[edge % len(xs)] if edge is not None else rng.choice(xs)`.
pub fn wrapped_or_choice<T: Copy>(cx: &mut Cx, edge: Option<usize>, xs: &[T]) -> T {
    match edge {
        Some(e) => xs[e % xs.len()],
        None => cx.rng.choice(xs),
    }
}

pub fn int(v: i64) -> R<Val> {
    Ok(Val::Int(v))
}

/// A global's bytes, all set: `result = Sparse(n); result[0:n] = bytes`.
pub fn whole(bytes: &[u8]) -> Sparse {
    let mut s = Sparse::new(bytes.len());
    s.put(0, bytes);
    s
}
