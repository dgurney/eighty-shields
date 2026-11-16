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
#[path = "coverage_jgl.rs"]
mod jgl_table;

pub use jgl_table::JGL_EXCEPTIONS;
pub use table::EXCEPTIONS;

/// The exe's entries and jgl.dll's.
pub fn all() -> impl Iterator<Item = &'static Unreachable> {
    EXCEPTIONS.iter().chain(JGL_EXCEPTIONS)
}

pub fn exceptions() -> HashMap<&'static str, &'static Unreachable> {
    all().map(|e| (e.name, e)).collect()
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

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn floor_applies_to_the_blocks_not_excused() {
        let blocks: BTreeSet<u32> = (0..10).collect();
        let entry = Unreachable { name: "f", blocks: &[8, 9], reason: "unreachable" };
        // 7 of the 8 blocks not excused reached.
        assert_eq!(share(7, &blocks, &BTreeSet::from([7, 8, 9]), &entry), 7.0 / 8.0);
        // A reached excused block does not count toward the rest.
        assert_eq!(share(7, &blocks, &BTreeSet::from([6, 7, 8]), &entry), 6.0 / 8.0);
        assert_eq!(share(0, &BTreeSet::from([8, 9]), &BTreeSet::from([8, 9]), &entry), 1.0);
    }

    #[test]
    fn every_listed_function_has_blocks() {
        for entry in all() {
            assert!(!entry.blocks.is_empty(), "{}", entry.name);
            let unique: BTreeSet<&u32> = entry.blocks.iter().collect();
            assert_eq!(unique.len(), entry.blocks.len(), "{}", entry.name);
        }
        // Each name once: `exceptions` would keep the last.
        assert_eq!(exceptions().len(), all().count());
    }
}
