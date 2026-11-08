//! The coverage floor of the overrides suite (README.md, "Coverage of the
//! originals"): each hand-written function's tests must reach at least FLOOR of its
//! original's blocks, or the function fails, unless EXCEPTIONS lists the blocks that
//! no state can reach, with the evidence: then the rest must reach the floor, and a
//! state that reaches a listed block fails the entry. The fix for a function under
//! the floor is its generator's, not the list.

use std::collections::{BTreeSet, HashMap};

/// The share of an original's blocks that its function's states must reach.
pub const FLOOR: f64 = 0.8;

/// The original's blocks (their game addresses, as the recompiler splits the
/// function) on the paths that `reason` says no game takes.
pub struct Unreachable {
    pub name: &'static str,
    pub blocks: &'static [u32],
    #[allow(dead_code)] // The evidence, for whoever reads the table.
    pub reason: &'static str,
}

#[path = "coverage_table.rs"]
mod table;

pub use table::EXCEPTIONS;

pub fn exceptions() -> HashMap<&'static str, &'static Unreachable> {
    EXCEPTIONS.iter().map(|e| (e.name, e)).collect()
}

/// The share of a function's blocks but those `entry` excuses that its states reach
/// (`reached` of `blocks`, all but `missed`).
pub fn share(reached: usize, blocks: &BTreeSet<u32>, missed: &BTreeSet<u32>, entry: &Unreachable) -> f64 {
    let excused: BTreeSet<u32> = entry.blocks.iter().copied().filter(|b| blocks.contains(b)).collect();
    let rest = blocks.len() - excused.len();
    if rest == 0 {
        return 1.0;
    }
    let got = excused.iter().filter(|b| !missed.contains(b)).count();
    (reached - got) as f64 / rest as f64
}
