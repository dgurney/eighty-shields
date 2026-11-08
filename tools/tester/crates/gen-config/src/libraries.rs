//! tools/recomp/data/areas.toml (libraries.py): the suite reads only the C
//! runtime's run of code.

use civ3_gen::toml::{self, Table, Value};
use std::path::Path;

pub fn load_areas(root: &Path) -> Table {
    let path = root.join("tools").join("recomp").join("data").join("areas.toml");
    toml::parse(&std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display())))
}

/// `tuple(load_areas()["crt"])`: the C runtime's code, [start, end).
pub fn crt(areas: &Table) -> (u32, u32) {
    match areas.get("crt").and_then(Value::as_array) {
        Some([Value::Int(a), Value::Int(b)]) => (*a as u32, *b as u32),
        v => panic!("areas.toml: crt is {v:?}, not [start, end]"),
    }
}
