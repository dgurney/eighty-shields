//! What a test's copies need prepared, and where the game's data is kept
//! (OverrideCallPreparation, Filter and test_places in unit.py, and image_data_test.py).

mod common;

use civ3_gen::harness::{ABS, ABS_SIZE, IMAGE_BASE, Snippet, game_place};
use civ3_gen::pack::pack;
use civ3_gen::program::{Image, Program, Section, read_dump};
use civ3_gen_config::overrides::{Names, Overrides, check_test_only, load_text};
use civ3_gen_core::generate::{closure_copies, import_calls, root_copy, sides_possible};
use civ3_gen_core::relocation::{ImageData, check_fits};
use common::tables;
use std::collections::HashMap;
use std::panic::catch_unwind;
use std::path::Path;
use std::sync::Arc;

/// A program whose one function is `jmp [slot]` at `site`, as a dump gives it: the block a
/// computed jump, no switch's.
fn tail_jump(site: u32, slot: u32) -> Program {
    fn u32_(out: &mut Vec<u8>, v: u32) {
        out.extend_from_slice(&v.to_le_bytes());
    }
    fn text(out: &mut Vec<u8>, s: &str) {
        u32_(out, s.len() as u32);
        out.extend_from_slice(s.as_bytes());
    }
    let base = site & !0xFFF;
    let mut mem = vec![0u8; 0x2000];
    let at = (site - base) as usize;
    mem[at..at + 2].copy_from_slice(&[0xFF, 0x25]);
    mem[at + 2..at + 6].copy_from_slice(&slot.to_le_bytes());
    let mut out = Vec::new();
    u32_(&mut out, 1);
    text(&mut out, "unit.exe");
    for v in [base, mem.len() as u32, site] {
        u32_(&mut out, v);
    }
    u32_(&mut out, mem.len() as u32);
    out.extend_from_slice(&mem);
    u32_(&mut out, 1); // a section of code
    text(&mut out, ".text");
    for v in [base, mem.len() as u32, mem.len() as u32, 1, 0] {
        u32_(&mut out, v);
    }
    u32_(&mut out, 0); // imports
    u32_(&mut out, 0); // names
    u32_(&mut out, 1); // functions
    u32_(&mut out, site);
    u32_(&mut out, 1); // blocks
    const JMPI: u32 = 6;
    for v in [site, JMPI, u32::MAX, 1, 0, 0] {
        u32_(&mut out, v); // start, kind, target, instructions, succs, switch
    }
    for _ in 0..5 {
        u32_(&mut out, 0); // calls, trap reasons, resumes and the exception handlers' two
    }
    read_dump(&out).remove(0)
}

fn jumps_ok(site: u32, slot: u32, globals: &[(&str, &str)]) -> bool {
    let globals: Vec<(String, String)> = globals.iter().map(|(g, k)| ((*g).to_owned(), (*k).to_owned())).collect();
    let prog = tail_jump(site, slot);
    match catch_unwind(|| import_calls(&prog, tables(), "sound_export", &globals, &[site as i64])) {
        Ok(calls) => {
            let calls = calls.unwrap_or_else(|w| panic!("waits on {}", w.module));
            assert!(calls.is_empty());
            true
        }
        Err(raised) => {
            let why = raised.downcast_ref::<String>().expect("a message");
            assert!(why.contains("indirect jump"), "{why}");
            false
        }
    }
}

#[test]
fn sound_export_tails_require_the_audio_world() {
    let world = [("sound_initialized", "audio-state"), ("sound_exports", "image")];
    for (site, slot) in [(0x5f9e5f, 0xcaad34), (0x5f9e7c, 0xcaad54), (0x5f9e9f, 0xcaad2c), (0x5f9ebf, 0xcaad30)] {
        assert!(jumps_ok(site, slot, &world), "{site:#x}");
        for globals in [&[][..], &world[..1], &[world[0], ("sound_exports", "buffer:44")][..]] {
            assert!(!jumps_ok(site, slot, globals), "{site:#x} {globals:?}");
        }
        assert!(!jumps_ok(site, slot + 4, &world), "{site:#x}: another slot");
        assert!(!jumps_ok(site + 1, slot, &world), "{site:#x}: another site");
    }
}

#[test]
fn world_stubbed_root_uses_its_original_copy() {
    const TEXT: i64 = 0x404000;
    const OTHER: i64 = 0x405000;
    let snip = |name: &str| Snippet::named(vec!["ret".to_owned()], name).share();
    let (original, stub, child) = (snip("P_root"), snip("O_root"), snip("O_child"));
    // A world-specific stub is absent from the generic STUBS table. Its original still has a
    // negative key, even without a stub copy.
    let without = HashMap::from([(-TEXT, original.clone()), (OTHER, child.clone())]);
    let with = HashMap::from([(-TEXT, original.clone()), (TEXT, stub), (OTHER, child.clone())]);
    for copies in [without, with] {
        assert!(Arc::ptr_eq(&root_copy(&copies, TEXT), &original));
        let got = closure_copies(&copies, &[TEXT, OTHER], &[TEXT]);
        assert_eq!(got.len(), 2);
        assert!(Arc::ptr_eq(&got[0], &original) && Arc::ptr_eq(&got[1], &child));
    }
}

// `literal_prefix` itself is Python's; its use in `matching` is what `sides_possible` does: a
// filter can pick a side's description unless it is anchored to other text.
#[test]
fn filter_sides() {
    for p in ["^override fighter_fight$", "^dcl$"] {
        assert!(!sides_possible(p), "{p}");
    }
    // No literal text after the anchor, or not anchored to the start of the whole string.
    for p in ["^(dcl|flc)$", "fighter", "^a|b", "(?i)^dcl", "(?m)^dcl"] {
        assert!(sides_possible(p), "{p}");
    }
    for p in ["^recompiled against", "^hand-written ", "^recomp"] {
        assert!(sides_possible(p), "{p}");
    }
}

fn table(text: &str) -> Overrides {
    load_text("t.toml", text).unwrap()
}

fn test_only_refused(game: &str, test_only: &str) -> String {
    let (game, test_only) = (table(game), table(test_only));
    let raised = catch_unwind(|| check_test_only(Path::new("."), &game, &test_only)).expect_err("refused");
    raised.downcast_ref::<String>().cloned().expect("a message")
}

#[test]
fn both_lists() {
    const HAND: &str = "[strlen]\naddress = 1\nlevel = \"faithful\"\n";
    const CALLED: &str = "[_getptd]\naddress = 2\nrecompiled = true\n";
    let root = Path::new(".");
    check_test_only(root, &table(HAND), &table("[other]\naddress = 3\nlevel = \"faithful\"\n"));
    check_test_only(root, &table(CALLED), &table(CALLED));
    let why = test_only_refused(HAND, HAND);
    assert!(why.contains("[strlen] is the hand-written game function [strlen] too"), "{why}");
    let why = test_only_refused(CALLED, "[_getptd]\naddress = 2\nlevel = \"faithful\"\n");
    assert!(why.contains("[_getptd] is [_getptd], a recompiled function"), "{why}");
}

fn image_at(base: i64, size: i64, mem: Vec<u8>) -> Image {
    let raw_size = mem.len() as u32;
    let section = Section { name: ".data".to_owned(), va: base as u32, vsize: size as u32, raw_size, executable: false, writable: true };
    Image { base, size, entry: base as u32, mem, sections: vec![section], imports: Vec::new() }
}

#[test]
fn places() {
    // Every address of the image keeps its distance from every other: a field reached from
    // its object's address is where the field's own global is, and the import table's slots
    // stay together.
    check_fits(&image_at(IMAGE_BASE, 0x8f7000, Vec::new()));
    let got = [0x400000, 0x682000, 0x6820a4, 0x9e5d08, 0x9e5d08 + 0x878].map(game_place);
    assert_eq!(got, [ABS, ABS + 0x282000, ABS + 0x2820a4, ABS + 0x5e5d08, ABS + 0x5e6580]);
    // An address outside the image is folded into ABS's first 64 KiB.
    assert_eq!(game_place(0x7ffe0304), ABS + 0x0304);
    let raised = catch_unwind(|| check_fits(&image_at(IMAGE_BASE, ABS_SIZE + 0x1000, Vec::new()))).expect_err("refused");
    assert!(raised.downcast_ref::<String>().expect("a message").contains("does not fit"));
}

// Numeric ctype entries must survive relocation of actual data pointers.
#[test]
fn ctype_flags_are_numeric_and_adjacent_pointers_relocate() {
    let base = 0x723000;
    let mut mem = vec![0u8; 0x1000];
    let (pointer, table, other_pointer, target) = (base + 0x10, base + 0x200, base + 0x18, base + 0x800);
    let mut put = |at: i64, bytes: Vec<u8>| mem[(at - base) as usize..(at - base) as usize + bytes.len()].copy_from_slice(&bytes);
    put(pointer, pack("<I", &[table]));
    put(other_pointer, pack("<I", &[target]));
    // These two digit flags resemble an address in the image's .bss.
    put(table + b'0' as i64 * 2, pack("<HH", &[0x84, 0x84]));
    let img = image_at(base, 0x900000, mem);
    let mut names = Names::default();
    for (name, at) in [("_pctype", pointer), ("ansi_empty", base + 0x2000), ("advisor_words", base + 0x2008)] {
        names.globals.insert(name.to_owned(), at);
    }
    let relocated = ImageData::new(&img, &names);
    assert_eq!(relocated.read(&img, table - 2, 514), img.read(table - 2, 514));
    assert_eq!(relocated.read(&img, pointer, 4), pack("<I", &[game_place(table)]));
    assert_eq!(relocated.read(&img, other_pointer, 4), pack("<I", &[game_place(target)]));
}
