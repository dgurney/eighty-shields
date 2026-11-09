//! The stack audit's and the heap audit's findings that the tests read:
//! tools/tester/data/kept.toml (`python -m recomp audit --kept`, docs/re/stack.md)
//! and the readers of heap-reads.toml and stack-reads.toml.

use crate::overrides::Ranges;
use civ3_gen::toml::{self, Table, Value};
use std::collections::HashMap;
use std::path::{Path, PathBuf};

/// What later code reads of a hand-written function: the bytes of its frames,
/// as (offset from its entry esp, length), and the parts of ecx and edx.
pub struct KeptEntry {
    pub frame: Ranges,
    pub registers: Vec<String>,
}

pub struct Kept {
    /// By name. A hand-written function that is missing is one the audit's runs
    /// predate.
    pub hand_written: HashMap<String, KeptEntry>,
    /// The bytes of the recompiled functions' frames that the runs read, by
    /// entry: those of a function not listed are read nowhere.
    pub recompiled: HashMap<u32, Ranges>,
}

fn data_file(root: &Path, name: &str) -> PathBuf {
    root.join("tools").join("tester").join("data").join(name)
}

fn read(path: &Path) -> Table {
    toml::parse(&std::fs::read_to_string(path).unwrap_or_else(|e| panic!("{}: {e}", path.display())))
}

fn ranges(v: &Value) -> Ranges {
    let pair = |r: &Value| match r.as_array() {
        Some([Value::Int(o), Value::Int(n)]) => (*o, *n),
        _ => panic!("kept.toml: {r:?} is no range"),
    };
    v.as_array().unwrap_or_else(|| panic!("kept.toml: {v:?} is no list of ranges")).iter().map(pair).collect()
}

fn section<'a>(t: &'a Table, name: &str) -> &'a Table {
    t.get(name).and_then(Value::as_table).unwrap_or_else(|| panic!("kept.toml has no [{name}]"))
}

pub fn load_kept(root: &Path) -> Kept {
    parse_kept(&read(&data_file(root, "kept.toml")))
}

fn parse_kept(t: &Table) -> Kept {
    let entry = |v: &Value| {
        let e = v.as_table().unwrap_or_else(|| panic!("kept.toml: {v:?} is no table"));
        let registers = e.get("registers").and_then(Value::as_array).expect("kept.toml: an entry without registers");
        KeptEntry {
            frame: ranges(e.get("frame").expect("kept.toml: an entry without frame")),
            registers: registers.iter().map(|r| r.as_str().expect("kept.toml: a register").to_owned()).collect(),
        }
    };
    Kept {
        hand_written: section(t, "hand-written").items.iter().map(|(n, v)| (n.clone(), entry(v))).collect(),
        recompiled: section(t, "recompiled")
            .items
            .iter()
            .map(|(a, v)| (u32::from_str_radix(a, 16).unwrap_or_else(|_| panic!("kept.toml: {a} is no entry")), ranges(v)))
            .collect(),
    }
}

/// `Build.masked_readers`' list, sorted and unique: the heap audit's readers
/// whose class is masked, whose fields keep some of the heap's bits, which the
/// game masks out of every decision, and the readers of the stack's unset bytes
/// whose copies nothing reads (stack-reads.toml, each with its evidence).
pub fn masked_readers(root: &Path) -> Vec<i64> {
    let heap = read(&data_file(root, "heap-reads.toml"));
    // As heap_audit.classes()' dict: an address in two classes is the later's.
    let mut class: HashMap<i64, &str> = HashMap::new();
    for (c, ips) in &heap.items {
        for ip in ips.as_array().expect("heap-reads.toml: a class is a list") {
            class.insert(ip.as_int().expect("heap-reads.toml: an address"), c);
        }
    }
    let mut out: Vec<i64> = class.iter().filter(|(_, c)| **c == "masked").map(|(ip, _)| *ip).collect();
    let stack = read(&data_file(root, "stack-reads.toml"));
    if let Some(copy) = stack.get("copy") {
        out.extend(copy.as_array().expect("stack-reads.toml: copy is a list").iter().map(|ip| ip.as_int().expect("stack-reads.toml: an address")));
    }
    out.sort_unstable();
    out.dedup();
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_both_tables() {
        let t = toml::parse(
            "generated = \"x\"\n\n[hand-written]\nf = { frame = [[-8, 4]], registers = [\"cl\"] }\n\n[recompiled]\n00401000 = [[-16, 8], [-4, 4]]\n",
        );
        let k = parse_kept(&t);
        assert_eq!(k.hand_written["f"].frame, vec![(-8, 4)]);
        assert_eq!(k.hand_written["f"].registers, vec!["cl".to_owned()]);
        assert_eq!(k.recompiled[&0x401000], vec![(-16, 8), (-4, 4)]);
    }
}
