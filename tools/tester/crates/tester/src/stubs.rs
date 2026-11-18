//! The stubs of hand-written functions (#394): a stub keeps its function from running
//! in its callers' tests, so each has a reason (gen-stubs' why.rs), which every run
//! checks at its start, and waivers.txt counts them by reason. Every entry of the
//! tables is stubbed in every test but its function's own, so all of them are global.

use civ3_gen_stubs::tables::Tables;
use civ3_gen_stubs::why::Why;
use civ3_recomp::module::{EXE, JGL};
use civ3_recomp::overrides;
use std::collections::{BTreeMap, HashSet};
use std::sync::OnceLock;

/// The hand-written functions that the tables stub, by entry: their names and reasons.
pub struct Account {
    pub stubbed: BTreeMap<u32, (String, Why)>,
}

impl Account {
    /// How many have each reason, in why.rs's order.
    pub fn by_reason(&self) -> Vec<(Why, usize)> {
        Why::ALL.iter().map(|w| (*w, self.stubbed.values().filter(|(_, why)| why == w).count())).collect()
    }
}

/// The entries of both modules' hand-written functions (overrides.toml's without
/// `recompiled = true`).
fn hand_written() -> Result<HashSet<u32>, String> {
    let mut out = HashSet::new();
    for module in [&EXE, &JGL] {
        let table = overrides::load(&module.overrides()).map_err(|e| e.0)?;
        out.extend(table.values().filter(|ov| !ov.recompiled).map(|ov| ov.entry));
    }
    Ok(out)
}

/// The tables' stubs of `hand_written`, or the error that names those without a reason.
pub fn account_of(tables: &Tables, hand_written: &HashSet<u32>) -> Result<Account, String> {
    let is_hand_written = |entry: i64| u32::try_from(entry).is_ok_and(|e| hand_written.contains(&e));
    let unexplained = tables.unexplained(&is_hand_written);
    if !unexplained.is_empty() {
        return Err(format!(
            "stubs of hand-written functions without a reason (gen-stubs' why.rs; Tables::stub takes one):\n  {}",
            unexplained.join("\n  ")
        ));
    }
    let stubbed = tables
        .stubs
        .iter()
        .filter(|(entry, _)| is_hand_written(*entry))
        .map(|(entry, name)| (*entry as u32, (name.clone(), *tables.reasons.get(entry).unwrap())))
        .collect();
    Ok(Account { stubbed })
}

/// The run's account, from the tables that its modules build.
pub fn account() -> Result<&'static Account, String> {
    static ACCOUNT: OnceLock<Result<Account, String>> = OnceLock::new();
    ACCOUNT
        .get_or_init(|| account_of(&civ3_gen_core::suite::stub_tables(&crate::modules()), &hand_written()?))
        .as_ref()
        .map_err(Clone::clone)
}

/// waivers.txt's count of the stubs of hand-written functions with `why`.
pub fn count(why: Why) -> Result<usize, String> {
    Ok(account()?.stubbed.values().filter(|(_, w)| *w == why).count())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_stub_of_a_hand_written_function_has_a_reason() {
        if let Err(e) = account() {
            panic!("{e}");
        }
    }

    // `Tables::stub` takes a reason, so only an entry written into `stubs` itself has
    // none: the check names it.
    #[test]
    fn a_stub_without_a_reason_fails() {
        let mut tables = Tables::default();
        tables.stubs.insert(0x00401000, "draw".to_owned());
        tables.stubs.insert(0x00402000, "recompiled".to_owned());
        let hand_written: HashSet<u32> = [0x00401000].into();
        let e = account_of(&tables, &hand_written).err().unwrap();
        assert!(e.ends_with("\n  draw (0x00401000)"), "{e}");
        tables.reasons.insert(0x00401000, Why::Output);
        let account = account_of(&tables, &hand_written).unwrap();
        assert_eq!(account.stubbed.len(), 1);
        assert_eq!(account.by_reason().iter().find(|(w, _)| *w == Why::Output).unwrap().1, 1);
    }
}
