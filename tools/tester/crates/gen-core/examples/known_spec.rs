//! Prints each known difference's spec lines over two fake copies, to compare with
//! Python's known.spec_lines: most of those entries' tests wait on modules, and
//! a filtered run proves the lines only for the tests it holds.

use civ3_gen::harness::*;
use civ3_gen::known::{spec_lines, KNOWN};
use civ3_gen_config::overrides as ov;
use std::collections::HashMap;

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let programs = civ3_gen::program::read_dump(&std::fs::read(&args[1]).unwrap());
    let prog = programs.iter().find(|p| p.exe == "Civ3Conquests.exe").unwrap();
    let names = ov::game_names(args[2].as_ref(), &prog.img);
    let places: HashMap<String, i64> = names.globals.iter().map(|(n, a)| (n.clone(), game_place(*a))).collect();
    let copy = |lo: i64, off: i64, size: i64, entry: u32| {
        let mut s = Snippet::default();
        s.copy_of = Some((lo, off, size));
        s.set_entry(entry as i64);
        s.share()
    };
    let copies = [copy(0x400000, 0x10, 0x900000, 0x30000010), copy(0x500000, 0x20, 0x100000, 0x31000020)];
    for (k, e) in KNOWN.iter().enumerate() {
        for line in spec_lines(&e.allow, &places, &copies) {
            println!("{k} {line}");
        }
    }
}
