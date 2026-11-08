//! The tester's copies of functions with switch tables (SwitchCopy in unit.py), on small
//! images the recompiler discovers.

use civ3_gen::gen_funcs::{FunctionInfo, copy_snippet, function_info};
use civ3_gen::program::{Depths, from_recomp};
use civ3_recomp::cfg::Program;
use civ3_recomp::metadata::{Computed, Metadata};
use civ3_recomp::pe::{Image, Section};
use std::collections::{BTreeMap, HashSet};

const BASE: u32 = 0x400000;
const TEXT: u32 = 0x404000;
const DATA: u32 = 0x405000;
const TABLE: u32 = DATA + 0x20;
const TABLE2: u32 = DATA + 0x40;
// Four `ret`s, listed at TABLE and followed by a zero.
const CASES: [u32; 4] = [TEXT + 0x40, TEXT + 0x41, TEXT + 0x42, TEXT + 0x43];
const NAME: &str = "C_unit_00404000";

fn words(vs: &[u32]) -> Vec<u8> {
    vs.iter().flat_map(|v| v.to_le_bytes()).collect()
}

fn info_of(code: &[u8], extra: &[(u32, Vec<u8>)], meta: &Metadata) -> FunctionInfo {
    let mut mem = vec![0u8; (DATA + 0x1000 - BASE) as usize];
    let mut put = |va: u32, b: &[u8]| {
        let at = (va - BASE) as usize;
        mem[at..at + b.len()].copy_from_slice(b);
    };
    put(TEXT, code);
    put(CASES[0], &[0xC3; 4]);
    put(TABLE, &words(&[CASES[0], CASES[1], CASES[2], CASES[3], 0]));
    for (va, b) in extra {
        put(*va, b);
    }
    let img = Image {
        path: "unit".into(),
        file_size: mem.len() as u64,
        base: BASE,
        size: mem.len() as u32,
        entry: TEXT,
        mem,
        sections: vec![Section::new(".text", TEXT, 0x1000, 0x1000, true, false), Section::new(".data", DATA, 0x1000, 0x1000, false, true)],
        ..Image::default()
    };
    let mut prog = Program::new(img, meta).unwrap();
    prog.discover().unwrap();
    let prog = from_recomp("unit.exe", prog);
    let mut depths = Depths::new(&prog);
    function_info(&prog, prog.function(TEXT).unwrap(), &mut depths, None, 0x3000, false, &HashSet::new()).expect("a copy")
}

fn entries(vs: &[u32]) -> Vec<Option<i64>> {
    vs.iter().map(|v| Some(*v as i64)).collect()
}

fn case(t: u32) -> String {
    format!("{NAME}_c{:x}", t - TEXT)
}

fn long_case(t: u32) -> String {
    format!(".long {}", case(t))
}

fn lines_of(info: &FunctionInfo) -> civ3_gen::harness::Snippet {
    copy_snippet("unit.exe", TEXT as i64, info, "C", "C")
}

#[test]
fn table_copied() {
    // cmp eax, 3; ja +7; jmp [eax*4+TABLE]; ret, and the cases.
    let code = [b"\x83\xf8\x03\x77\x07\xff\x24\x85".as_slice(), &TABLE.to_le_bytes(), b"\xc3"].concat();
    let info = info_of(&code, &[], &Metadata::default());
    // The table's address is at offset 8 of the copy, in the jump.
    assert_eq!(info.tables, BTreeMap::from([(8, entries(&CASES))]));
    let snip = lines_of(&info);
    let lines = &snip.lines;
    assert!(lines.contains(&format!(".long {NAME}_t8")));
    let table = lines.iter().position(|l| *l == format!("{NAME}_t8:")).unwrap();
    assert_eq!(lines[table + 1..], CASES.map(long_case));
    let labels: Vec<&String> = lines.iter().filter(|l| l.ends_with(':')).collect();
    let mut want = vec![format!("{NAME}:"), format!("{NAME}_j8:")];
    want.extend(CASES.map(|t| format!("{}:", case(t))));
    want.push(format!("{NAME}_t8:"));
    assert_eq!(labels, want.iter().collect::<Vec<_>>());
    // The lifter gets the jump's targets from the copy, as the game's build gets them
    // from the metadata.
    assert_eq!(snip.switches, [(format!("{NAME}_j8"), CASES.map(case).to_vec())]);
}

#[test]
fn table_indexed_around_its_address() {
    // memcpy's: `jmp [ecx*4+TABLE+8]` with ecx from -2 to 1 (the table's first two entries
    // before the address), and `and eax, 3; jmp [eax*4+TABLE2]`, whose first entry is no
    // target (eax is never 0), with their targets from the metadata, as the game's have
    // them: test eax, eax; jz second; jmp [ecx*4+TABLE+8]; second: and eax, 3;
    // jmp [eax*4+TABLE2].
    let code = [
        b"\x85\xc0\x74\x07\xff\x24\x8d".as_slice(),
        &(TABLE + 8).to_le_bytes(),
        b"\x83\xe0\x03\xff\x24\x85",
        &TABLE2.to_le_bytes(),
    ]
    .concat();
    let meta = Metadata {
        computed: vec![Computed { at: TEXT + 4, targets: CASES.to_vec() }, Computed { at: TEXT + 14, targets: CASES[1..].to_vec() }],
        ..Metadata::default()
    };
    let second = words(&[0x12345678, CASES[1], CASES[2], CASES[3]]);
    let info = info_of(&code, &[(TABLE2, second)], &meta);
    let mut with_gap = vec![None];
    with_gap.extend(entries(&CASES[1..]));
    assert_eq!(info.tables, BTreeMap::from([(7, entries(&CASES)), (17, with_gap)]));
    assert_eq!(info.starts, BTreeMap::from([(7, 2)]));
    let snip = lines_of(&info);
    let lines = &snip.lines;
    let case_lines = CASES.map(long_case);
    let at = lines.iter().position(|l| *l == format!("{NAME}_t7:")).unwrap();
    assert_eq!(lines[at - 2..at], case_lines[..2]);
    assert_eq!(lines[at + 1..at + 3], case_lines[2..]);
    let at = lines.iter().position(|l| *l == format!("{NAME}_t11:")).unwrap();
    assert_eq!(lines[at + 1], ".long 0");
    assert_eq!(lines[at + 2..at + 5], case_lines[1..]);
    assert_eq!(
        snip.switches,
        [(format!("{NAME}_j7"), CASES.map(case).to_vec()), (format!("{NAME}_j11"), CASES[1..].iter().map(|t| case(*t)).collect())]
    );
}

#[test]
fn index_table_copied() {
    // A sparse switch: cmp eax, 3; ja +14; movzx ecx, byte [eax+INDEXES]; jmp [ecx*4+TABLE];
    // ret, with the indexes in the code after it, up to a byte that is no index of the
    // table (padding).
    let indexes = TEXT + 0x60;
    let code = [b"\x83\xf8\x03\x77\x0e\x0f\xb6\x88".as_slice(), &indexes.to_le_bytes(), b"\xff\x24\x8d", &TABLE.to_le_bytes(), b"\xc3"].concat();
    let info = info_of(&code, &[(indexes, vec![0, 2, 1, 3, 0x90])], &Metadata::default());
    assert_eq!(info.tables, BTreeMap::from([(15, entries(&CASES))]));
    assert_eq!(info.indexes, BTreeMap::from([(8, vec![0, 2, 1, 3])]));
    let lines = lines_of(&info).lines;
    assert!(lines.contains(&format!(".long {NAME}_b8")));
    let at = lines.iter().position(|l| *l == format!("{NAME}_b8:")).unwrap();
    assert_eq!(lines[at + 1], ".byte 0x00, 0x02, 0x01, 0x03");
}

#[test]
fn table_entries_stop_at_other_values() {
    // Without a bound the CFG reads the table for as long as it holds code addresses; the
    // copy's has the same entries.
    let code = [b"\xff\x24\x85".as_slice(), &TABLE.to_le_bytes(), b"\xc3"].concat();
    let info = info_of(&code, &[], &Metadata::default());
    assert_eq!(info.tables, BTreeMap::from([(3, entries(&CASES))]));
}
