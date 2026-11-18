//! The stamp of the record of real games' values (ranges.bin's section 2, #392):
//! for each session, the hand-written functions of the build it was last recorded
//! on, as the shadow build lists them (a session's `stamp` lines,
//! civ3/state/value_hash.cpp). A function that every session of today's list
//! was recorded against and that the record has no values of is one no session
//! calls; one that some session was not recorded against may be one the record
//! is stale for. Most sessions share a set, so the section holds each distinct
//! set once:
//!
//! ```text
//! u sets, each: u modules, each: u length and the module's file name's bytes,
//!     u entries, then the entries in order, each a u of its distance from the
//!     one before (the first from 0)
//! u sessions, each: u length and the name's bytes, u its set's index
//! ```

use crate::keys::{self, module_index};
use crate::util::{RecompileError, Res};
use std::collections::{BTreeMap, BTreeSet};

/// A function by its module (module.rs's MODULES) and entry, as keys.rs keys it.
pub type Function = (usize, u32);

/// The section's tag in ranges.bin.
pub const TAG: u64 = 2;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Stamp {
    sessions: BTreeMap<String, BTreeSet<Function>>,
}

impl Stamp {
    /// A session recorded again: its stamp is the build's of that recording.
    pub fn set(&mut self, session: &str, functions: BTreeSet<Function>) {
        self.sessions.insert(session.to_owned(), functions);
    }

    /// Takes the other stamp's sessions over this one's.
    pub fn join(&mut self, other: Stamp) {
        self.sessions.extend(other.sessions);
    }

    /// Drops the sessions that `list` (the golden master's today) does not have;
    /// returns them.
    pub fn retain_sessions(&mut self, list: &BTreeSet<String>) -> Vec<String> {
        let gone: Vec<String> = self.sessions.keys().filter(|s| !list.contains(*s)).cloned().collect();
        for s in &gone {
            self.sessions.remove(s);
        }
        gone
    }

    /// Drops the functions that `keep` refuses (no longer in overrides.toml, whose
    /// values the merge drops too).
    pub fn retain_functions(&mut self, keep: impl Fn(Function) -> bool) {
        for set in self.sessions.values_mut() {
            set.retain(|f| keep(*f));
        }
    }

    /// The sessions of `list` whose stamp lacks `f`: none when the record covers it.
    pub fn lacking<'a>(&self, list: &'a [String], f: Function) -> Vec<&'a str> {
        list.iter().filter(|s| !self.sessions.get(*s).is_some_and(|set| set.contains(&f))).map(String::as_str).collect()
    }

    pub fn is_empty(&self) -> bool {
        self.sessions.is_empty()
    }

    pub fn session_names(&self) -> impl Iterator<Item = &String> {
        self.sessions.keys()
    }

    pub fn has_session(&self, session: &str) -> bool {
        self.sessions.contains_key(session)
    }

    /// The functions that some session was recorded against.
    pub fn functions(&self) -> BTreeSet<Function> {
        self.sessions.values().flatten().copied().collect()
    }

    /// Two sides' stamps of the ancestor's `a` (`recomp merge3`, ranges/three.rs), each
    /// session's: as the side that recorded it again has it; gone where a side dropped
    /// it from its list; and where both recorded it again, against the functions of
    /// either recording, both of whose values the merge keeps. The functions of
    /// `dropped`, whose values a side dropped, are in none.
    pub fn merge3(a: &Stamp, o: &Stamp, t: &Stamp, dropped: &BTreeSet<Function>) -> Stamp {
        let names: BTreeSet<&String> = a.sessions.keys().chain(o.sessions.keys()).chain(t.sessions.keys()).collect();
        let mut out = Stamp::default();
        for name in names {
            let (sa, so, st) = (a.sessions.get(name), o.sessions.get(name), t.sessions.get(name));
            let set = match crate::kept::three_way(sa, so, st) {
                Some(set) => set,
                // Both recorded it again (or one dropped it while the other recorded it
                // again: gone, as the list no longer has it).
                None => match (so, st) {
                    (Some(so), Some(st)) => Some(so | st),
                    _ => None,
                },
            };
            if let Some(mut set) = set {
                set.retain(|f| !dropped.contains(f));
                out.sessions.insert(name.clone(), set);
            }
        }
        out
    }

    /// The distinct sets, with the sessions of each, in the sessions' order.
    fn sets(&self) -> Vec<(&BTreeSet<Function>, Vec<&str>)> {
        let mut out: Vec<(&BTreeSet<Function>, Vec<&str>)> = Vec::new();
        for (session, set) in &self.sessions {
            match out.iter_mut().find(|(s, _)| *s == set) {
                Some((_, sessions)) => sessions.push(session),
                None => out.push((set, vec![session])),
            }
        }
        out
    }

    /// The section's bytes.
    pub fn pack(&self) -> Vec<u8> {
        fn u(out: &mut Vec<u8>, mut v: u64) {
            while v >= 0x80 {
                out.push((v & 0x7f) as u8 | 0x80);
                v >>= 7;
            }
            out.push(v as u8);
        }
        fn text(out: &mut Vec<u8>, s: &str) {
            u(out, s.len() as u64);
            out.extend_from_slice(s.as_bytes());
        }
        let sets = self.sets();
        let mut out = Vec::new();
        u(&mut out, sets.len() as u64);
        for (set, _) in &sets {
            let modules: BTreeSet<usize> = set.iter().map(|f| f.0).collect();
            u(&mut out, modules.len() as u64);
            for m in modules {
                text(&mut out, keys::module_file(m));
                let entries: Vec<u32> = set.iter().filter(|f| f.0 == m).map(|f| f.1).collect();
                u(&mut out, entries.len() as u64);
                let mut last = 0;
                for e in entries {
                    u(&mut out, u64::from(e - last));
                    last = e;
                }
            }
        }
        let index: BTreeMap<&str, usize> = sets.iter().enumerate().flat_map(|(k, (_, ss))| ss.iter().map(move |s| (*s, k))).collect();
        u(&mut out, index.len() as u64);
        for (session, k) in index {
            text(&mut out, session);
            u(&mut out, k as u64);
        }
        out
    }

    /// Reads a section that `pack` wrote.
    pub fn parse(mut data: &[u8]) -> Res<Stamp> {
        let short = || RecompileError("the record's stamp ends early".into());
        fn u(data: &mut &[u8], short: &dyn Fn() -> RecompileError) -> Res<u64> {
            let (mut v, mut shift) = (0u64, 0);
            loop {
                let (&b, rest) = data.split_first().ok_or_else(short)?;
                *data = rest;
                v |= u64::from(b & 0x7f) << shift;
                if b < 0x80 {
                    return Ok(v);
                }
                shift += 7;
            }
        }
        fn text(data: &mut &[u8], short: &dyn Fn() -> RecompileError) -> Res<String> {
            let n = u(data, short)? as usize;
            if n > data.len() {
                return Err(short());
            }
            let (s, rest) = data.split_at(n);
            *data = rest;
            Ok(String::from_utf8_lossy(s).into_owned())
        }
        let mut sets = Vec::new();
        for _ in 0..u(&mut data, &short)? {
            let mut set = BTreeSet::new();
            for _ in 0..u(&mut data, &short)? {
                let file = text(&mut data, &short)?;
                let m = module_index(&file).ok_or_else(|| RecompileError(format!("the record's stamp names {file}, which is no module")))?;
                let mut at = 0u64;
                for _ in 0..u(&mut data, &short)? {
                    at += u(&mut data, &short)?;
                    set.insert((m, at as u32));
                }
            }
            sets.push(set);
        }
        let mut out = Stamp::default();
        for _ in 0..u(&mut data, &short)? {
            let session = text(&mut data, &short)?;
            let k = u(&mut data, &short)? as usize;
            let set = sets.get(k).ok_or_else(|| RecompileError(format!("the record's stamp gives {session} the set {k} of {}", sets.len())))?;
            out.sessions.insert(session, set.clone());
        }
        Ok(out)
    }

    /// As `recomp dump` prints it: each set's size by module and its sessions, and
    /// the sessions of `list` that have none.
    pub fn summary(&self, list: &[String]) -> String {
        let sets = self.sets();
        let mut out = format!("# stamp: {} sessions in {} sets\n", self.sessions.len(), sets.len());
        for (k, (set, sessions)) in sets.iter().enumerate() {
            let mut by_module: BTreeMap<&str, usize> = BTreeMap::new();
            for f in *set {
                *by_module.entry(keys::module_file(f.0)).or_default() += 1;
            }
            let sizes: Vec<String> = by_module.iter().map(|(m, n)| format!("{n} of {m}")).collect();
            out.push_str(&format!("#   set {}: {} functions ({}), {} sessions: {}\n", k + 1, set.len(), sizes.join(", "), sessions.len(), sessions.join(" ")));
        }
        let missing: Vec<&str> = list.iter().filter(|s| !self.sessions.contains_key(*s)).map(String::as_str).collect();
        if !missing.is_empty() {
            out.push_str(&format!("#   {} sessions of golden-sessions.txt without a stamp: {}\n", missing.len(), missing.join(" ")));
        }
        out
    }
}

/// What the record says of the functions under test that it has no values of
/// (#392): those some session of today's list was not recorded against, with
/// those sessions, which the record is stale for; those every session was
/// recorded against, which no session calls, that unrecorded.toml does not
/// explain; and those it does.
#[derive(Debug, Default, PartialEq)]
pub struct Unrecorded {
    pub stale: Vec<(String, Vec<String>)>,
    pub unexplained: Vec<String>,
    pub explained: Vec<String>,
}

/// Judges `functions` (each one's name and key) against the record (`recorded`,
/// whether it has values of a function), its stamp, today's sessions `list` and
/// unrecorded.toml's functions `table`.
pub fn judge(functions: &[(&str, Function)], recorded: impl Fn(Function) -> bool, stamp: &Stamp, list: &[String], table: &BTreeSet<String>) -> Unrecorded {
    let mut out = Unrecorded::default();
    for &(name, f) in functions.iter().filter(|(_, f)| !recorded(*f)) {
        let lacking = stamp.lacking(list, f);
        if !lacking.is_empty() {
            out.stale.push((name.to_owned(), lacking.into_iter().map(str::to_owned).collect()));
        } else if table.contains(name) {
            out.explained.push(name.to_owned());
        } else {
            out.unexplained.push(name.to_owned());
        }
    }
    out
}

/// The names of the golden master's sessions today (tools/tests/golden-sessions.txt).
pub fn session_list(repo: &std::path::Path) -> Res<Vec<String>> {
    Ok(civ3_golden::sessions::load(repo).map_err(RecompileError)?.into_iter().map(|s| s.name).collect())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn set(fs: &[Function]) -> BTreeSet<Function> {
        fs.iter().copied().collect()
    }

    // Sessions that share a set keep it once; each session gets its own back.
    #[test]
    fn shared_sets_pack_once() {
        let mut s = Stamp::default();
        s.set("a", set(&[(0, 0x401000), (0, 0x402000), (1, 0x10001000)]));
        s.set("b", set(&[(0, 0x401000), (0, 0x402000), (1, 0x10001000)]));
        s.set("c", set(&[(0, 0x401000)]));
        assert_eq!(s.sets().len(), 2);
        let back = Stamp::parse(&s.pack()).unwrap();
        assert_eq!(back, s);
        assert!(back.summary(&["a".into(), "b".into(), "c".into(), "d".into()]).contains("1 sessions of golden-sessions.txt without a stamp: d"));
    }

    // A session recorded again takes the new build's set; one the list no longer
    // has drops out; a function lacking from any listed session's set is not covered.
    #[test]
    fn re_recorded_and_dropped_sessions() {
        let mut s = Stamp::default();
        s.set("a", set(&[(0, 1)]));
        s.set("b", set(&[(0, 1)]));
        s.set("old", set(&[(0, 1)]));
        let mut again = Stamp::default();
        again.set("a", set(&[(0, 1), (0, 2)]));
        s.join(again);
        assert_eq!(s.retain_sessions(&["a".into(), "b".into()].into_iter().collect()), vec!["old".to_owned()]);
        let list = vec!["a".to_owned(), "b".to_owned()];
        assert!(s.lacking(&list, (0, 1)).is_empty());
        assert_eq!(s.lacking(&list, (0, 2)), vec!["b"]);
        assert_eq!(s.lacking(&["new".to_owned()], (0, 1)), vec!["new"]);
        s.retain_functions(|f| f.1 != 1);
        assert_eq!(s.lacking(&list, (0, 1)), vec!["a", "b"]);
    }

    // Of two sides' stamps: a session one recorded again is that side's; one both
    // recorded again has the functions of both; one a side dropped goes; a function a
    // side dropped is in none.
    #[test]
    fn two_sides_stamps_merge() {
        let stamp = |ss: &[(&str, &[Function])]| {
            let mut s = Stamp::default();
            for (name, fs) in ss {
                s.set(name, set(fs));
            }
            s
        };
        let a = stamp(&[("a", &[(0, 1)]), ("b", &[(0, 1)]), ("c", &[(0, 1)]), ("gone", &[(0, 1)])]);
        let o = stamp(&[("a", &[(0, 1), (0, 2)]), ("b", &[(0, 1), (0, 2)]), ("c", &[(0, 1)]), ("new", &[(0, 1)])]);
        let t = stamp(&[("a", &[(0, 1)]), ("b", &[(0, 1), (0, 3)]), ("c", &[(0, 1), (0, 9)]), ("gone", &[(0, 1)])]);
        let m = Stamp::merge3(&a, &o, &t, &set(&[(0, 9)]));
        assert_eq!(m, stamp(&[("a", &[(0, 1), (0, 2)]), ("b", &[(0, 1), (0, 2), (0, 3)]), ("c", &[(0, 1)]), ("new", &[(0, 1)])]));
        assert_eq!(Stamp::merge3(&a, &t, &o, &set(&[(0, 9)])), m);
    }

    // Of the functions the record has no values of: one some session's stamp lacks
    // is stale, one all have is unexplained unless the table has it.
    #[test]
    fn the_three_verdicts() {
        let mut s = Stamp::default();
        s.set("a", set(&[(0, 1), (0, 2), (0, 3), (0, 4)]));
        s.set("b", set(&[(0, 1), (0, 2), (0, 3)]));
        let list = vec!["a".to_owned(), "b".to_owned()];
        let table: BTreeSet<String> = ["explained".to_owned()].into_iter().collect();
        let functions = [("recorded", (0, 1)), ("explained", (0, 2)), ("unexplained", (0, 3)), ("new", (0, 4)), ("newer", (0, 5))];
        let u = judge(&functions, |f| f == (0, 1), &s, &list, &table);
        let strings = |v: &[&str]| v.iter().map(|s| (*s).to_owned()).collect::<Vec<_>>();
        assert_eq!(u.stale, vec![("new".to_owned(), strings(&["b"])), ("newer".to_owned(), strings(&["a", "b"]))]);
        assert_eq!(u.unexplained, strings(&["unexplained"]));
        assert_eq!(u.explained, strings(&["explained"]));
        // A function in the table that the stamp does not cover is stale all the same.
        let u = judge(&[("new", (0, 4))], |_| false, &s, &list, &["new".to_owned()].into_iter().collect());
        assert_eq!(u.stale, vec![("new".to_owned(), strings(&["b"]))]);
    }
}
