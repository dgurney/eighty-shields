//! tools/tester/data/kept.toml's file (docs/re/stack.md, "What a hand-written
//! function keeps"): written by `recomp audit --kept` (audit.rs), which
//! tools/tests/kept.sh runs, merged by `recomp merge3` and checked by `recomp sealed`
//! (seal.rs). A function to a line, which keeps its diffs readable:
//!
//! ```text
//! generated = "..."
//! seal = { generator = "recomp audit --kept", version = 1, sha256 = "..." }
//! game = "<the MD5 of the Civ3Conquests.exe audited>"
//!
//! [hand-written]
//! <function> = { frame = [[offset, length], ...], registers = ["edx[16:31]", ...] }
//!
//! [recompiled]
//! <entry> = [[offset, length], ...]
//!
//! [sessions]
//! <session> = "<its definition when its runs were audited>"
//! ```
//!
//! The seal's digest is of the file without its line. A session's definition is the
//! part of the stack audit's key for its logs that the repository gives
//! (civ3_golden::key::definition): a session whose definition differs, or one that
//! the audit has and the file does not, is one the file is stale for, which the
//! check says but does not fail on, as a session or a save added to the repository
//! (`load-<save>`) needs no new audit to be committed. A session without one is of
//! a file converted at the seal or of a merge of two audits of other definitions.

use crate::seal::{Kind, Seal, Verdict};
use crate::util::{RecompileError, Res};
use std::collections::BTreeMap;
use std::path::Path;

pub const GENERATOR: &str = "recomp audit --kept";
pub const VERSION: u64 = 1;
const GENERATED: &str = "generated = \"recomp audit --kept (tools/tester/crates/recomp/src/audit.rs); docs/re/stack.md explains it\"";

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Kept {
    /// The MD5 of the Civ3Conquests.exe that the audit's runs played.
    pub game: String,
    /// Each hand-written function's entry, by name: its value's TOML.
    pub hand_written: BTreeMap<String, String>,
    /// Each recompiled function's frame bytes read, by entry: its value's TOML.
    pub recompiled: BTreeMap<String, String>,
    /// The audit's sessions' definitions, by name.
    pub sessions: BTreeMap<String, String>,
}

impl Kept {
    /// The file, sealed.
    pub fn text(&self) -> String {
        let mut lines = vec![GENERATED.to_owned(), format!("game = \"{}\"", self.game), String::new(), "[hand-written]".to_owned()];
        lines.extend(self.hand_written.iter().map(|(k, v)| format!("{k} = {v}")));
        lines.extend([String::new(), "[recompiled]".to_owned()]);
        lines.extend(self.recompiled.iter().map(|(k, v)| format!("{k} = {v}")));
        if !self.sessions.is_empty() {
            lines.extend([String::new(), "[sessions]".to_owned()]);
            lines.extend(self.sessions.iter().map(|(k, v)| format!("{k} = \"{v}\"")));
        }
        let content = lines.join("\n") + "\n";
        let seal = Seal::of(Kind::Kept, content.as_bytes()).line();
        let (first, rest) = content.split_once('\n').expect("the generated line");
        format!("{first}\n{seal}\n{rest}")
    }

    /// Reads a file that `text` wrote, or one of before the seal, which has no game.
    pub fn parse(text: &str) -> Res<Kept> {
        let mut k = Kept::default();
        let mut section = "";
        for line in text.lines() {
            if line.is_empty() || line.starts_with("generated = ") || line.starts_with("seal = ") {
                continue;
            }
            if let Some(name) = line.strip_prefix('[').and_then(|l| l.strip_suffix(']')) {
                section = match name {
                    "hand-written" | "recompiled" | "sessions" => name,
                    _ => return Err(RecompileError(format!("kept.toml has no section [{name}]"))),
                };
                continue;
            }
            let (key, value) = line.split_once(" = ").ok_or_else(|| RecompileError(format!("kept.toml: what is {line}?")))?;
            let string = || value.strip_prefix('"').and_then(|v| v.strip_suffix('"')).map(str::to_owned).ok_or_else(|| RecompileError(format!("kept.toml: {line} is no string")));
            match section {
                "" if key == "game" => k.game = string()?,
                "hand-written" => {
                    k.hand_written.insert(key.to_owned(), value.to_owned());
                }
                "recompiled" => {
                    k.recompiled.insert(key.to_owned(), value.to_owned());
                }
                "sessions" => {
                    k.sessions.insert(key.to_owned(), string()?);
                }
                _ => return Err(RecompileError(format!("kept.toml: what is {line}?"))),
            }
        }
        Ok(k)
    }
}

/// The file's seal's line, and the file without it.
pub fn split_seal(text: &str) -> (String, Option<String>) {
    let mut content = String::with_capacity(text.len());
    let mut seal = None;
    for line in text.split_inclusive('\n') {
        if seal.is_none() && line.starts_with("seal = ") {
            seal = Some(line.trim_end().to_owned());
        } else {
            content.push_str(line);
        }
    }
    (content, seal)
}

/// The definitions of the stack audit's sessions today (civ3_golden::sessions::audit),
/// by name.
pub fn definitions(root: &Path) -> Res<BTreeMap<String, String>> {
    let sessions = civ3_golden::sessions::audit(root).map_err(RecompileError)?;
    sessions.iter().map(|s| Ok((s.name.clone(), civ3_golden::key::definition(s, root).map_err(RecompileError)?))).collect()
}

/// The MD5 that the repository's metadata of a game binary has, which the build and
/// the recompiler hold the install to (metadata.rs).
pub fn game_md5(root: &Path, binary: &str) -> Res<String> {
    let path = root.join("tools/tester/data").join(format!("{binary}.meta"));
    Ok(crate::metadata::Metadata::load(&crate::util::path_str(&path))?.md5)
}

/// What the file records of its inputs against the repository's: an error for another
/// game, a note for the sessions it is stale for.
pub fn check_inputs(data: &[u8], root: &Path) -> Res<Verdict> {
    let k = Kept::parse(std::str::from_utf8(data).map_err(|_| RecompileError("it is not UTF-8".into()))?)?;
    let mut v = Verdict::default();
    let md5 = game_md5(root, "Civ3Conquests.exe")?;
    if k.game != md5 {
        v.errors.push(format!("its audit played the Civ3Conquests.exe of MD5 {}, not the one of the metadata ({md5}): {}", k.game, Kind::Kept.remake()));
    }
    let today = definitions(root)?;
    let stale = stale_sessions(&k.sessions, &today, true);
    if !stale.is_empty() {
        v.notes.push(format!("stale for sessions of the audit, {stale} (tools/tests/kept.sh brings it up to date)"));
    }
    Ok(v)
}

/// The sessions whose definition `recorded` has not as `today` has it, by why, as a
/// note's text; empty where there are none. A session `recorded` lacks is one added
/// since where `added` and it has any, else one recorded before the seal.
pub fn stale_sessions(recorded: &BTreeMap<String, String>, today: &BTreeMap<String, String>, added: bool) -> String {
    let mut groups: [(&str, Vec<&str>); 5] = [
        ("changed since", Vec::new()),
        ("added since", Vec::new()),
        ("gone since", Vec::new()),
        ("of an unknown definition, audited again on both sides of a merge", Vec::new()),
        ("of definitions not recorded, as they were recorded before the seal (#398)", Vec::new()),
    ];
    for (s, d) in today {
        match recorded.get(s) {
            Some(r) if r == d => {}
            Some(r) if r.is_empty() => groups[3].1.push(s),
            Some(_) => groups[0].1.push(s),
            None if added && !recorded.is_empty() => groups[1].1.push(s),
            None => groups[4].1.push(s),
        }
    }
    groups[2].1.extend(recorded.keys().filter(|s| !today.contains_key(*s)).map(String::as_str));
    let parts: Vec<String> = groups.iter().filter(|(_, v)| !v.is_empty()).map(|(why, v)| format!("{} {why}: {}", v.len(), names(v))).collect();
    parts.join("; ")
}

/// A list of names as a note gives it: the first few.
pub fn names(list: &[&str]) -> String {
    const FEW: usize = 8;
    if list.len() <= FEW {
        list.join(" ")
    } else {
        format!("{} and {} more", list[..FEW].join(" "), list.len() - FEW)
    }
}

/// One key's three-way merge: the side that changed it from the ancestor, or both
/// where they agree; None where they changed it differently.
pub fn three_way<T: PartialEq + Clone>(a: Option<&T>, o: Option<&T>, t: Option<&T>) -> Option<Option<T>> {
    if o == t || a == t {
        Some(o.cloned())
    } else if a == o {
        Some(t.cloned())
    } else {
        None
    }
}

/// A map's three-way merge by key; the keys that the two sides changed differently go
/// to `conflicts`.
pub fn merge_map<T: PartialEq + Clone>(a: &BTreeMap<String, T>, o: &BTreeMap<String, T>, t: &BTreeMap<String, T>, conflicts: &mut Vec<String>, what: &str) -> BTreeMap<String, T> {
    let keys: std::collections::BTreeSet<&String> = a.keys().chain(o.keys()).chain(t.keys()).collect();
    let mut out = BTreeMap::new();
    for k in keys {
        match three_way(a.get(k), o.get(k), t.get(k)) {
            Some(Some(v)) => {
                out.insert(k.clone(), v);
            }
            Some(None) => {}
            None => conflicts.push(format!("{what} {k}")),
        }
    }
    out
}

/// The sessions' definitions of two sides: one that the ancestor had and a side no
/// longer has (gone from the list) goes, and one that both recorded again under other
/// definitions has an empty one, unknown, which the check takes as stale.
pub fn merge_sessions(a: &BTreeMap<String, String>, o: &BTreeMap<String, String>, t: &BTreeMap<String, String>) -> BTreeMap<String, String> {
    let keys: std::collections::BTreeSet<&String> = a.keys().chain(o.keys()).chain(t.keys()).collect();
    keys.into_iter()
        .filter_map(|k| match three_way(a.get(k), o.get(k), t.get(k)) {
            Some(v) => v.map(|v| (k.clone(), v)),
            None => (o.contains_key(k) && t.contains_key(k)).then(|| (k.clone(), String::new())),
        })
        .collect()
}

/// `recomp merge3` of two sides' kept.toml: each entry is of the function alone (the
/// audit build has no hand-written code), so an entry that one side added, changed or
/// removed is taken; one that both changed differently is of audits that disagree
/// (other sessions, another version of the audit), which only a new audit settles.
pub fn merge3(a: &[u8], o: &[u8], t: &[u8]) -> Res<Vec<u8>> {
    let parse = |which: &str, d: &[u8]| Kept::parse(std::str::from_utf8(d).map_err(|_| RecompileError(format!("{which} is not UTF-8")))?);
    let (a, o, t) = (parse("the ancestor", a)?, parse("ours", o)?, parse("theirs", t)?);
    let mut conflicts = Vec::new();
    let game = match three_way(Some(&a.game), Some(&o.game), Some(&t.game)) {
        Some(Some(g)) => g,
        _ => {
            conflicts.push("game".to_owned());
            String::new()
        }
    };
    let merged = Kept {
        game,
        hand_written: merge_map(&a.hand_written, &o.hand_written, &t.hand_written, &mut conflicts, "[hand-written]"),
        recompiled: merge_map(&a.recompiled, &o.recompiled, &t.recompiled, &mut conflicts, "[recompiled]"),
        sessions: merge_sessions(&a.sessions, &o.sessions, &t.sessions),
    };
    if !conflicts.is_empty() {
        return Err(RecompileError(format!("both sides' audits changed {} differently", conflicts.join(", "))));
    }
    Ok(merged.text().into_bytes())
}

/// The one-time conversion (seal.rs): a file of before the seal, sealed, with the game
/// that recomp audit holds its executable to (metadata_for) and no sessions'
/// definitions, which it did not record. Its lines stay as they were, which this
/// checks, in the writer's order: the committed file has two entries renamed by hand
/// in place (1da18580), out of it.
pub fn convert(data: &[u8]) -> Res<Vec<u8>> {
    let old = std::str::from_utf8(data).map_err(|_| RecompileError("kept.toml is not UTF-8".into()))?;
    let mut k = Kept::parse(old)?;
    k.game = game_md5(&crate::util::repo_root(), "Civ3Conquests.exe")?;
    let text = k.text();
    let mut rest: Vec<&str> = text.lines().filter(|l| !l.starts_with("seal = ") && !l.starts_with("game = ")).collect();
    let mut was: Vec<&str> = old.lines().collect();
    rest.sort_unstable();
    was.sort_unstable();
    if rest != was {
        return Err(RecompileError("kept.toml would change in more than its seal and game: not the writer's".into()));
    }
    Ok(text.into_bytes())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn kept(entries: &[(&str, &str)], sessions: &[(&str, &str)]) -> Kept {
        Kept {
            game: "md5".into(),
            hand_written: entries.iter().map(|(k, v)| ((*k).to_owned(), format!("{{ frame = [], registers = [{v}] }}"))).collect(),
            recompiled: BTreeMap::new(),
            sessions: sessions.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect(),
        }
    }

    #[test]
    fn the_file_round_trips_sealed() {
        let k = kept(&[("f", ""), ("g", "\"edx\"")], &[("benchmark", "d1")]);
        let text = k.text();
        assert_eq!(Kept::parse(&text).unwrap(), k);
        assert_eq!(crate::seal::state(Kind::Kept, text.as_bytes()), crate::seal::State::Sealed);
        let edited = text.replace("\"edx\"", "\"ecx\"");
        assert!(matches!(crate::seal::state(Kind::Kept, edited.as_bytes()), crate::seal::State::Broken(_)));
    }

    // Each side adds an entry: both are taken; a session each side audited again under
    // another definition has none.
    #[test]
    fn entries_added_on_both_sides_merge() {
        let a = kept(&[("f", "")], &[("s", "d0"), ("t", "d0")]);
        let o = kept(&[("f", ""), ("g", "")], &[("s", "d1"), ("t", "d0")]);
        let t = kept(&[("f", ""), ("h", "")], &[("s", "d2"), ("t", "d0")]);
        let m = Kept::parse(std::str::from_utf8(&merge3(a.text().as_bytes(), o.text().as_bytes(), t.text().as_bytes()).unwrap()).unwrap()).unwrap();
        assert_eq!(m.hand_written.keys().collect::<Vec<_>>(), ["f", "g", "h"]);
        assert_eq!(m.sessions, [("s".to_owned(), String::new()), ("t".to_owned(), "d0".to_owned())].into_iter().collect());
        let swapped = merge3(a.text().as_bytes(), t.text().as_bytes(), o.text().as_bytes()).unwrap();
        assert_eq!(swapped, m.text().into_bytes());
    }

    #[test]
    fn an_entry_changed_differently_fails() {
        let a = kept(&[("f", "")], &[]);
        let o = kept(&[("f", "\"edx\"")], &[]);
        let t = kept(&[("f", "\"ecx\"")], &[]);
        let e = merge3(a.text().as_bytes(), o.text().as_bytes(), t.text().as_bytes()).unwrap_err();
        assert!(e.0.contains("[hand-written] f"), "{}", e.0);
        // Removed on one side and unchanged on the other: removed.
        let o = kept(&[], &[]);
        let m = merge3(a.text().as_bytes(), o.text().as_bytes(), a.text().as_bytes()).unwrap();
        assert!(Kept::parse(std::str::from_utf8(&m).unwrap()).unwrap().hand_written.is_empty());
    }

    #[test]
    fn stale_sessions_are_changed_missing_and_gone() {
        let map = |p: &[(&str, &str)]| p.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect::<BTreeMap<_, _>>();
        let recorded = map(&[("a", "1"), ("b", "1"), ("c", ""), ("old", "1")]);
        let today = map(&[("a", "1"), ("b", "2"), ("c", "1"), ("new", "1")]);
        assert_eq!(
            stale_sessions(&recorded, &today, true),
            "1 changed since: b; 1 added since: new; 1 gone since: old; 1 of an unknown definition, audited again on both sides of a merge: c"
        );
        assert!(stale_sessions(&BTreeMap::new(), &today, true).starts_with("4 of definitions not recorded"));
        assert_eq!(stale_sessions(&map(&[("a", "1")]), &today, false), "3 of definitions not recorded, as they were recorded before the seal (#398): b c new");
        assert_eq!(stale_sessions(&today, &today, true), "");
    }
}
