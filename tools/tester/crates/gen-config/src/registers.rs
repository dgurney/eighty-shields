//! The recompiler's analysis of which scratch registers callers read after a call
//! (civ3_recomp::registers), as the overrides suite asks of it.

pub use civ3_recomp::registers::{ALL, Analysis, PUSH_KNOWN, VALUE_KNOWN, analyze, names, part_bits};

use civ3_gen::util::OrdMap;
use civ3_recomp::registers::Target;

/// The parts that `names` gives the names of. The names come from data that
/// `overrides::load` or the audit checked.
pub fn parse(text: &[String]) -> u32 {
    civ3_recomp::registers::parse(text).unwrap_or_else(|e| panic!("{e}"))
}

/// The indirect calls whose callers read the result's low byte, by function
/// (generate's `read_sites`): the offsets of their return addresses from its
/// entry and whether they read al alone (a bool), but in the C runtime
/// `crt`, whose callbacks (atexit's, qsort's) its own tests stand for.
pub fn read_sites(res: &Analysis, crt: (u32, u32)) -> OrdMap<u32, Vec<(i64, bool)>> {
    let mut out: OrdMap<u32, Vec<(i64, bool)>> = OrdMap::default();
    for site in &res.sites {
        if site.target != Target::Indirect || (crt.0 <= site.caller && site.caller < crt.1) {
            continue;
        }
        let v = site.reads(res.ret[&site.caller]);
        let read = (v >> VALUE_KNOWN | v >> PUSH_KNOWN) & 7;
        if read & 1 != 0 {
            let call = res.prog.functions[&site.caller].blocks.iter().flat_map(|b| &b.insns).find(|i| i.ip() == site.ip).expect("a site's call");
            // Negative in a function that shares code below its entry.
            let entry = (i64::from(call.i.next_ip32()) - i64::from(site.caller), read == 1);
            match out.get_mut(&site.caller) {
                Some(list) => list.push(entry),
                None => out.insert(site.caller, vec![entry]),
            }
        }
    }
    out
}
