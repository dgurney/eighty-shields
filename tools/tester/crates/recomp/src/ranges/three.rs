//! `recomp merge3` of two branches' ranges.bin (seal.rs, tools/hooks/merge-driver):
//! the record only adds, so the merge is the union that `recomp ranges merge` makes of
//! sessions, of the ancestor's record and what each side added to it.
//!
//! The three records are read as text keyed by address (unpack with no names), which
//! needs nothing of the checkout, whose overrides.toml git may not have merged yet.
//! A line (a base, a field, a function, an input, a pointee source, a pointee) is kept
//! by key, as a three-way merge keeps a line: one that the ancestor has and a side no
//! longer has is gone (the side's merge dropped it: a field or function the code no
//! longer has, a base renamed), with what the other side added to it; one that a side
//! added is taken. A field whose layout (type, size, offset) a side corrected is that
//! side's, its other values being of other bytes; corrected differently on both, or
//! added with two layouts, it is a conflict.
//!
//! The counts of a line that all three have are each side's less the ancestor's
//! once, so that what the ancestor had is counted once, as `recomp ranges merge`
//! of all the sessions would count it; the bounds and values are joined, which
//! counts nothing twice. A side whose count is below the ancestor's did not add to
//! the ancestor's record, which the merge refuses.

use super::{INPUTS, Inputs, RECORD, Record, file, inputs_of, stamp_of, unpack};
use crate::keys::Keys;
use crate::stamp::{self, Stamp};
use crate::util::{RecompileError, Res};
use std::collections::{BTreeMap, BTreeSet};

/// A line and the lines under it, by key.
#[derive(Clone, Debug, Default, PartialEq)]
struct Node {
    cols: Vec<String>,
    children: BTreeMap<String, Node>,
}

/// The kinds of lines, outermost first along each path.
#[derive(Clone, Copy, PartialEq)]
enum Level {
    Base,
    Field,
    Function,
    Input,
    Source,
    Place,
}

impl Level {
    fn tag(self) -> &'static str {
        match self {
            Level::Base => "base",
            Level::Field => "field",
            Level::Function => "function",
            Level::Input => "input",
            Level::Source => "pointee-source",
            Level::Place => "pointee",
        }
    }

    fn child(self) -> Option<Level> {
        match self {
            Level::Base => Some(Level::Field),
            Level::Function => Some(Level::Input),
            Level::Input => Some(Level::Source),
            Level::Source => Some(Level::Place),
            Level::Field | Level::Place => None,
        }
    }

    /// The columns of its counts (unpack's lines without their tag).
    fn counts(self, cols: &[String]) -> Vec<usize> {
        match self {
            Level::Base => vec![6],
            Level::Field => match cols[1].as_str() {
                "f" => vec![5, 8],
                _ => vec![5, 6],
            },
            Level::Function | Level::Source | Level::Place => vec![1],
            Level::Input => vec![1, 2, 3, 4],
        }
    }

    /// The columns that a side may correct, whose values are of other bytes then.
    fn layout(self, cols: &[String]) -> Option<Vec<String>> {
        (self == Level::Field).then(|| cols[1..4].to_vec())
    }
}

/// A record's text as its lines' tree.
#[derive(Default)]
struct Tree {
    record: Vec<String>,
    bases: BTreeMap<String, Node>,
    functions: BTreeMap<String, Node>,
}

impl Tree {
    fn parse(text: &str) -> Res<Tree> {
        let mut tree = Tree::default();
        let (mut base, mut function, mut input, mut source) = (None::<String>, None::<String>, None::<String>, None::<String>);
        for line in text.lines() {
            let (tag, rest) = line.split_once('\t').ok_or_else(|| RecompileError(format!("what is {line}?")))?;
            let cols: Vec<String> = rest.split('\t').map(str::to_owned).collect();
            let key = cols[0].clone();
            let node = Node { cols, children: BTreeMap::new() };
            let missing = || RecompileError(format!("{line} is outside what it belongs to"));
            match tag {
                "record" => tree.record = node.cols,
                "base" => {
                    tree.bases.insert(key.clone(), node);
                    base = Some(key);
                }
                "field" => {
                    tree.bases.get_mut(base.as_ref().ok_or_else(missing)?).ok_or_else(missing)?.children.insert(key, node);
                }
                "function" => {
                    tree.functions.insert(key.clone(), node);
                    function = Some(key);
                }
                "input" => {
                    let f = tree.functions.get_mut(function.as_ref().ok_or_else(missing)?).ok_or_else(missing)?;
                    f.children.insert(key.clone(), node);
                    input = Some(key);
                }
                "pointee-source" | "pointee" => {
                    let f = tree.functions.get_mut(function.as_ref().ok_or_else(missing)?).ok_or_else(missing)?;
                    let i = f.children.get_mut(input.as_ref().ok_or_else(missing)?).ok_or_else(missing)?;
                    if tag == "pointee-source" {
                        i.children.insert(key.clone(), node);
                        source = Some(key);
                    } else {
                        i.children.get_mut(source.as_ref().ok_or_else(missing)?).ok_or_else(missing)?.children.insert(key, node);
                    }
                }
                _ => return Err(RecompileError(format!("what is {line}?"))),
            }
        }
        Ok(tree)
    }

    /// The lines again, as Record::add reads a session's.
    fn text(&self) -> String {
        fn emit(out: &mut String, level: Level, nodes: &BTreeMap<String, Node>) {
            for node in nodes.values() {
                out.push_str(level.tag());
                for c in &node.cols {
                    out.push('\t');
                    out.push_str(c);
                }
                out.push('\n');
                if let Some(child) = level.child() {
                    emit(out, child, &node.children);
                }
            }
        }
        let mut out = format!("record\t{}\n", self.record.join("\t"));
        emit(&mut out, Level::Base, &self.bases);
        emit(&mut out, Level::Function, &self.functions);
        out
    }
}

fn count(text: &str, which: &str) -> Res<u64> {
    text.parse().map_err(|_| RecompileError(format!("{which}'s record has the count {text}")))
}

/// Takes the ancestor's counts of a line off theirs, after checking that both sides
/// have at least them.
fn subtract(level: Level, a: &Node, o: &Node, t: &mut Node, at: &str) -> Res<()> {
    for c in level.counts(&a.cols) {
        let (na, no, nt) = (count(&a.cols[c], "the ancestor")?, count(&o.cols[c], "ours")?, count(&t.cols[c], "theirs")?);
        if no < na || nt < na {
            return Err(RecompileError(format!("{at}: a side holds fewer values than the ancestor, so it was not merged onto it (recomp ranges merge --onto)")));
        }
        t.cols[c] = (nt - na).to_string();
    }
    Ok(())
}

/// One level's three-way merge (the module's comment): what the ancestor has and a
/// side lacks goes from both; a corrected layout keeps the side that corrected it; the
/// rest is joined, the ancestor's counts taken off theirs.
fn merge_level(level: Level, a: &BTreeMap<String, Node>, o: &mut BTreeMap<String, Node>, t: &mut BTreeMap<String, Node>, at: &str, conflicts: &mut Vec<String>) -> Res<()> {
    let keys: BTreeSet<String> = a.keys().chain(o.keys()).chain(t.keys()).cloned().collect();
    for key in keys {
        let here = format!("{at}{}{key}", if at.is_empty() { "" } else { " " });
        let Some(an) = a.get(&key) else {
            if let (Some(on), Some(tn)) = (o.get(&key), t.get(&key))
                && level.layout(&on.cols) != level.layout(&tn.cols)
            {
                conflicts.push(format!("{here}, added with two layouts"));
            }
            continue;
        };
        if !o.contains_key(&key) || !t.contains_key(&key) {
            o.remove(&key);
            t.remove(&key);
            continue;
        }
        let (la, lo, lt) = (level.layout(&an.cols), level.layout(&o[&key].cols), level.layout(&t[&key].cols));
        if lo != lt {
            if lo == la {
                o.remove(&key);
            } else if lt == la {
                t.remove(&key);
            } else {
                conflicts.push(format!("{here}, whose layout both sides corrected differently"));
            }
            continue;
        }
        if lo != la {
            // Both corrected it alike: neither holds the ancestor's values of it.
            continue;
        }
        let on = o.get_mut(&key).expect("ours has it");
        let tn = t.get_mut(&key).expect("theirs has it");
        subtract(level, an, on, tn, &here)?;
        if let Some(child) = level.child() {
            merge_level(child, &an.children, &mut on.children, &mut tn.children, &here, conflicts)?;
        }
    }
    Ok(())
}

/// The functions that a record has values or a stamp of.
fn functions(tree: &Tree, stamp: &Stamp) -> BTreeSet<stamp::Function> {
    let keys = Keys::default();
    tree.functions.keys().filter_map(|n| keys.function(n)).chain(stamp.functions()).collect()
}

/// `recomp merge3` of three records.
pub fn merge3(a: &[u8], o: &[u8], t: &[u8]) -> Res<Vec<u8>> {
    let keys = Keys::default();
    let read = |which: &str, data: &[u8]| -> Res<(Tree, u64, Stamp, Option<Inputs>)> {
        let located = |e: RecompileError| RecompileError(format!("{which}: {}", e.0));
        let (text, n) = unpack(data, &keys).map_err(located)?;
        Ok((Tree::parse(&text).map_err(located)?, n, stamp_of(data).map_err(located)?, inputs_of(data).map_err(located)?))
    };
    let (ta, na, sa, ia) = read("the ancestor", a)?;
    let (mut to, no, so, io) = read("ours", o)?;
    let (mut tt, nt, st, it) = read("theirs", t)?;
    if no < na || nt < na {
        return Err(RecompileError("a side sums fewer sessions than the ancestor, so it was not merged onto it".into()));
    }
    // A function that a side dropped (overrides.toml no longer has it) goes from the
    // stamp too, so that no session claims it as recorded without its values.
    let (fa, fo, ft) = (functions(&ta, &sa), functions(&to, &so), functions(&tt, &st));
    let dropped: BTreeSet<stamp::Function> = fa.iter().filter(|f| !fo.contains(f) || !ft.contains(f)).copied().collect();
    let mut conflicts = Vec::new();
    // The walks and calls, as a line's counts.
    for k in 0..ta.record.len() {
        let (va, vo, vt) = (count(&ta.record[k], "the ancestor")?, count(&to.record[k], "ours")?, count(&tt.record[k], "theirs")?);
        if vo < va || vt < va {
            return Err(RecompileError("a side counts fewer walks or calls than the ancestor, so it was not merged onto it".into()));
        }
        tt.record[k] = (vt - va).to_string();
    }
    merge_level(Level::Base, &ta.bases, &mut to.bases, &mut tt.bases, "", &mut conflicts)?;
    merge_level(Level::Function, &ta.functions, &mut to.functions, &mut tt.functions, "", &mut conflicts)?;
    if !conflicts.is_empty() {
        return Err(RecompileError(format!("both sides changed differently: {}", conflicts.join("; "))));
    }
    let mut merged = Record::default();
    let mut stale = BTreeSet::new();
    merged.add(&to.text(), &super::Current::default(), &mut stale).map_err(|e| RecompileError(format!("ours: {}", e.0)))?;
    merged.add(&tt.text(), &super::Current::default(), &mut stale).map_err(|e| RecompileError(format!("theirs: {}", e.0)))?;
    merged.sessions = no + nt - na;
    let stamp = Stamp::merge3(&sa, &so, &st, &dropped);
    let games = |i: &Option<Inputs>| i.as_ref().map(|i| i.games.clone());
    let sessions = |i: &Option<Inputs>| i.as_ref().map(|i| i.sessions.clone()).unwrap_or_default();
    let games = match crate::kept::three_way(games(&ia).as_ref(), games(&io).as_ref(), games(&it).as_ref()) {
        Some(g) => g.unwrap_or_default(),
        None => return Err(RecompileError("the sides were recorded on other game binaries".into())),
    };
    let mut inputs = Inputs { games, sessions: crate::kept::merge_sessions(&sessions(&ia), &sessions(&io), &sessions(&it)) };
    inputs.sessions.retain(|s, _| stamp.has_session(s));
    let mut sections = vec![(RECORD, merged.section(&keys)?)];
    if !stamp.is_empty() {
        sections.push((stamp::TAG, stamp.pack()));
    }
    sections.push((INPUTS, inputs.pack()));
    Ok(file(&sections))
}

#[cfg(test)]
mod tests {
    use super::super::Current;
    use super::*;

    const F: &str = "@Civ3Conquests.exe:0x00401000";

    /// A session's lines: a base with an int field `x` (`layout` its type, size and
    /// offset) of value `v`, and F's ecx of value `v` with a pointee.
    fn session(v: i64, layout: &str) -> String {
        format!(
            "record\t1\t10\nbase\tgame\tr\t-\t0\t8\t0\t1\t-\nfield\tx\t{layout}\t-\t1\t0\t{v}\t{v}\t{v}\nfield\ty\ti\t4\t4\t-\t1\t0\t1\t1\t1\n\
             function\t{F}\t10\ninput\tecx\t10\t0\t2\t8\t{v}\t{v}\t{v}\npointee-source\t1\t2\npointee\tgame+0x0\t2\n"
        )
    }

    /// The record of these sessions, added in order, as merge writes it.
    fn record(sessions: &[String]) -> Vec<u8> {
        let mut r = Record::default();
        for s in sessions {
            r.add(s, &Current::default(), &mut BTreeSet::new()).unwrap();
        }
        file(&[(RECORD, r.section(&Keys::default()).unwrap())])
    }

    fn text(data: &[u8]) -> String {
        let (text, n) = unpack(data, &Keys::default()).unwrap();
        format!("sessions\t{n}\n{text}")
    }

    // Each side adds a session to the ancestor's: the merge is the record of all three,
    // the ancestor's counted once, whichever side is ours.
    #[test]
    fn sessions_added_on_both_sides_are_their_union() {
        let (s0, s1, s2) = (session(1, "i\t4\t0"), session(5, "i\t4\t0"), session(9, "i\t4\t0"));
        let a = record(&[s0.clone()]);
        let o = record(&[s0.clone(), s1.clone()]);
        let t = record(&[s0.clone(), s2.clone()]);
        let all = record(&[s0, s1, s2]);
        assert_eq!(text(&merge3(&a, &o, &t).unwrap()), text(&all));
        assert_eq!(text(&merge3(&a, &t, &o).unwrap()), text(&all));
    }

    // A field one side's merge dropped (the code no longer has it) is gone, with what the
    // other side added to it; a field whose layout one side corrected is that side's.
    #[test]
    fn drops_and_corrections_are_the_side_that_made_them() {
        let s0 = session(1, "i\t4\t0");
        let a = record(&[s0.clone()]);
        let o_text = s0.replace("field\ty\ti\t4\t4\t-\t1\t0\t1\t1\t1\n", "");
        let o = record(&[o_text]);
        let t = record(&[s0.clone(), session(9, "i\t4\t0")]);
        let m = text(&merge3(&a, &o, &t).unwrap());
        assert!(!m.contains("field\ty"), "{m}");
        assert!(m.contains("field\tx\ti\t4\t0\t-\t2\t0\t1\t9\t1,9"), "{m}");
        // Theirs corrected x to 2 bytes and recorded it so: x is theirs alone.
        let t = record(&[session(3, "i\t2\t0")]);
        let o = record(&[s0.clone(), session(5, "i\t4\t0")]);
        let m = text(&merge3(&a, &o, &t).unwrap());
        assert!(m.contains("field\tx\ti\t2\t0\t-\t1\t0\t3\t3\t3"), "{m}");
        // Both corrected it differently: a conflict.
        let o = record(&[session(3, "i\t1\t0")]);
        assert!(merge3(&a, &o, &t).unwrap_err().0.contains("game x, whose layout both sides corrected differently"));
    }

    // A side that holds less than the ancestor was not merged onto it.
    #[test]
    fn a_side_that_does_not_add_is_refused() {
        let a = record(&[session(1, "i\t4\t0"), session(2, "i\t4\t0")]);
        let o = record(&[session(1, "i\t4\t0")]);
        assert!(merge3(&a, &o, &a).is_err());
    }
}
