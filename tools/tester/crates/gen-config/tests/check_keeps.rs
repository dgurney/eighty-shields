//! `check_keeps`: an override's keeps against what later code reads of it.

use civ3_gen_config::kept::{Kept, KeptEntry};
use civ3_gen_config::overrides::{Override, check_keeps, load_text};
use civ3_gen_config::registers::part_bits;
use std::collections::HashMap;
use std::panic::catch_unwind;
use std::path::Path;

fn override_f() -> Override {
    let text = "[f]\naddress = 0x401000\nlevel = \"faithful\"\nkeeps = { frame = [[-8, 4]], registers = [\"ch\"] }\n";
    load_text("t.toml", text).unwrap().items.remove(0)
}

fn kept(entry: Option<KeptEntry>) -> Kept {
    Kept { hand_written: entry.into_iter().map(|e| ("f".to_owned(), e)).collect::<HashMap<_, _>>(), recompiled: HashMap::new() }
}

fn refusal(entry: Option<KeptEntry>) -> String {
    let (ov, kept) = (override_f(), kept(entry));
    let raised = catch_unwind(|| check_keeps(Path::new("t.toml"), &ov, &kept)).expect_err("the keeps lack it");
    raised.downcast_ref::<String>().cloned().expect("a message")
}

#[test]
fn check_keeps_holds_what_is_read() {
    let read = KeptEntry { frame: vec![(-7, 2)], registers: vec!["ch".to_owned()] };
    check_keeps(Path::new("t.toml"), &override_f(), &kept(Some(read)));
    let frame = refusal(Some(KeptEntry { frame: vec![(-5, 2)], registers: Vec::new() }));
    assert!(frame.contains("frame [(-5, 2)]"), "{frame}");
    let registers = refusal(Some(KeptEntry { frame: Vec::new(), registers: vec!["ecx[16:31]".to_owned()] }));
    assert!(registers.contains("registers [\"ecx[16:31]\"]"), "{registers}");
    let absent = refusal(None);
    assert!(absent.contains("predates it"), "{absent}");
    assert_eq!(part_bits(0o5), 0xFFFF00FF);
}
