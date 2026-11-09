//! The game's files in the overrides suite's states: saves, autosaves, the scenario list,
//! the hall of fame, the file dialog, the ini file, the start-up and the replay.

pub mod autosaves;
pub mod file_dialog;
pub mod game_record;
pub mod hall_of_fame;
pub mod ini_file;
pub mod replay;
pub mod save_dialogs;
pub mod save_body;
pub mod saves;
pub mod scenario_life;
pub mod scenario_list;
pub mod startup;
pub mod win_main;

use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![
        saves::module(),
        save_body::module(),
        autosaves::module(),
        hall_of_fame::module(),
        replay::module(),
        game_record::module(),
        scenario_list::module(),
        startup::module(),
        scenario_life::module(),
        win_main::module(),
        ini_file::module(),
        file_dialog::module(),
        save_dialogs::module(),
    ]
}

/// A string of the data region at a random alignment.
pub fn string(rng: &mut Random, lay: &mut Layout, st: &mut State, s: &[u8]) -> Result<i64, GenError> {
    let al = rng.randrange_to(4);
    let a = lay.place(rng, s.len() as i64 + 1, al)?;
    st.reserve(a, s.len() + 1)[..s.len()].copy_from_slice(s);
    Ok(a)
}

/// A dword's bytes, of what may be negative.
pub fn d(v: i64) -> [u8; 4] {
    ((v & M32) as u32).to_le_bytes()
}

/// The dwords of bytes in place, as a global's value.
pub fn words(data: &[u8]) -> Vec<i64> {
    data.chunks_exact(4).map(|w| u32::from_le_bytes([w[0], w[1], w[2], w[3]]) as i64).collect()
}

/// `s` padded with NULs to at least `n` bytes.
pub fn ljust(s: &[u8], n: i64) -> Vec<u8> {
    let mut out = s.to_vec();
    out.resize(out.len().max(n as usize), 0);
    out
}

/// `s` before its last dot, or all of it without one.
fn stem(s: &[u8]) -> &[u8] {
    match s.iter().rposition(|b| *b == b'.') {
        Some(k) => &s[..k],
        None => s,
    }
}

/// A string and its NUL in an object.
fn put_string(b: &mut Sparse, at: usize, s: &[u8]) {
    b.put(at, s);
    b.put(at + s.len(), &[0]);
}

/// A byte string of `fill` between a head and a tail, for the long names of the edge cases.
const fn spelled<const N: usize>(head: &[u8], fill: u8, tail: &[u8]) -> [u8; N] {
    let mut out = [fill; N];
    let mut i = 0;
    while i < head.len() {
        out[i] = head[i];
        i += 1;
    }
    i = 0;
    while i < tail.len() {
        out[N - tail.len() + i] = tail[i];
        i += 1;
    }
    out
}
