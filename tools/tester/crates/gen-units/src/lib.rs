//! The overrides suite's queries of players, units and cities, the path search's movement
//! cost and the commands.
//!
//! The crates above take from here the worlds' makers, the layouts' offsets, `Query`, `UnitRules`
//! and `CityQuery`.

pub mod build_kinds;
pub mod city_queries;
pub mod escorters;
pub mod finds;
pub mod path_search;
pub mod player_queries;
pub mod strings;
pub mod unit_commands;
pub mod unit_queries;

use civ3_gen::harness::{GenError, M32};
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::Module;
use civ3_gen_world::cx::Cx;

pub fn modules() -> Vec<Module> {
    vec![
        player_queries::module(),
        path_search::module(),
        unit_queries::module(),
        city_queries::module(),
        unit_commands::module(),
        escorters::module(),
        strings::module(),
        build_kinds::module(),
    ]
}

/// The bytes at a place of their own.
pub fn place(cx: &mut Cx, data: &[u8]) -> Result<i64, GenError> {
    let a = cx.lay.place(cx.rng, data.len() as i64, 0)?;
    cx.st.write(a, data);
    Ok(a)
}

/// `place` of a Sparse: the bytes it sets.
pub fn place_sparse(cx: &mut Cx, data: &Sparse) -> Result<i64, GenError> {
    let a = cx.lay.place(cx.rng, data.len() as i64, 0)?;
    cx.st.write_sparse(a, data);
    Ok(a)
}

/// The dword of a state's last whole write of it (`read32`).
pub fn read32(st: &mut State, a: i64) -> i64 {
    st.read_word32(a).unwrap_or_else(|| panic!("no write holds the dword at {a:#x}"))
}

/// The signed dword at `at`.
pub fn get_i32(d: &Sparse, at: i64) -> i64 {
    d.get_u32(at as usize) as u32 as i32 as i64
}

/// The unsigned dword at `at`.
pub fn get_u32(d: &Sparse, at: i64) -> i64 {
    d.get_u32(at as usize)
}

/// A dword at `at`, signed or not: the same bytes.
pub fn put32(d: &mut Sparse, at: i64, v: i64) {
    d.put_u32(at as usize, v & M32);
}

/// An index drawn by `weights`.
pub fn pick(rng: &mut Random, weights: &[f64]) -> usize {
    let population: Vec<usize> = (0..weights.len()).collect();
    rng.choices_weighted(&population, weights, 1)[0]
}

/// The dwords' bytes, each `& M32`.
pub fn le_words(words: impl IntoIterator<Item = i64>) -> Vec<u8> {
    words.into_iter().flat_map(|v| ((v & M32) as u32).to_le_bytes()).collect()
}

/// `s` padded with NULs to at least `n` bytes.
pub fn ljust(s: &[u8], n: usize) -> Vec<u8> {
    let mut out = s.to_vec();
    out.resize(out.len().max(n), 0);
    out
}

/// A list's slots: the next and the item of each, as dwords.
pub fn slots(items: impl IntoIterator<Item = (i64, i64)>) -> Vec<u8> {
    items.into_iter().flat_map(|(next, item)| le_words([next, item])).collect()
}
