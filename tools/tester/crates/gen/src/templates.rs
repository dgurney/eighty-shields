//! templates.py: snippets that make the effects of tested code observable.
//! Every template starts with `popfd` (random initial flags) and ends with
//! `ret`.

use crate::harness::*;
use std::sync::atomic::{AtomicU32, Ordering};

static LABEL: AtomicU32 = AtomicU32::new(0);

/// Builds a `Vec<String>` of `&str`s and `String`s.
#[macro_export]
macro_rules! lines {
    ($($e:expr),* $(,)?) => { vec![$(String::from($e)),*] };
}

pub const CLEAR_PUSHED: &str = "mov dword ptr [esp-4], 0";

/// The test's next assembler-local label. The number is global, as Python's
/// module's: the order in which tests are made decides the text.
pub fn label(name: &str) -> String {
    let n = LABEL.fetch_add(1, Ordering::Relaxed) + 1;
    format!(".L{name}{n}")
}

pub fn setcc_all(base: i64) -> Vec<String> {
    CCS.iter().enumerate().map(|(k, cc)| format!("set{cc} byte ptr [{}]", hb(base + k as i64))).collect()
}

pub const ESP_SHIFT: i64 = 0x6000;

pub fn save_esp(on: bool) -> Vec<String> {
    if !on {
        return Vec::new();
    }
    vec![format!("mov dword ptr [{}], esp", hb(SLOT_ESP_SAVE)), format!("lea esp, [esp-{ESP_SHIFT:#x}]")]
}

pub fn restore_esp(on: bool) -> Vec<String> {
    if !on {
        return Vec::new();
    }
    vec![format!("mov dword ptr [{}], esp", hb(SLOT_ESP)), format!("mov esp, dword ptr [{}]", hb(SLOT_ESP_SAVE))]
}

pub fn observe_masks(masks: &mut Masks, undef: FlagSet, setcc_base: i64, flags_slot: i64) {
    for (k, cc) in CCS.iter().enumerate() {
        mask_byte(masks, setcc_base + k as i64, cc_flags(cc) & undef == 0);
    }
    masks.insert(flags_slot, flags_mask(undef));
}

fn start(esp: bool, code: &[String], extra: usize) -> Vec<String> {
    let mut lines = Vec::with_capacity(4 + code.len() + extra);
    lines.push("popfd".to_owned());
    lines.extend(save_esp(esp));
    lines.extend_from_slice(code);
    lines
}

pub fn t_setcc(code: &[String], undef: FlagSet, esp: bool) -> (Snippet, Masks) {
    let mut lines = start(esp, code, 24);
    lines.extend(setcc_all(SLOT_SETCC));
    lines.push("pushfd".to_owned());
    lines.push(format!("pop dword ptr [{}]", hb(SLOT_FLAGS)));
    lines.push(CLEAR_PUSHED.to_owned());
    lines.extend(restore_esp(esp));
    lines.push("ret".to_owned());
    let mut masks = Masks::new();
    observe_masks(&mut masks, undef, SLOT_SETCC, SLOT_FLAGS);
    (Snippet::new(lines), masks)
}

pub fn t_branch(code: &[String], cc: &str, esp: bool) -> Snippet {
    let (taken, done) = (label("t"), label("d"));
    let mut lines = start(esp, code, 9);
    lines.push(format!("j{cc} {taken}"));
    lines.push(format!("mov byte ptr [{}], 1", hb(SLOT_BRANCH)));
    lines.push(format!("jmp {done}"));
    lines.push(format!("{taken}:"));
    lines.push(format!("mov byte ptr [{}], 2", hb(SLOT_BRANCH)));
    lines.push(format!("{done}:"));
    lines.extend(restore_esp(esp));
    lines.push("ret".to_owned());
    Snippet::new(lines)
}

pub fn t_carry(code: &[String], esp: bool) -> Vec<Snippet> {
    let mut out = Vec::with_capacity(3);
    for (op, slot, imm) in [("adc", SLOT_ADC, "0x7ffffffe"), ("sbb", SLOT_SBB, "0x80000001")] {
        let mut lines = start(esp, code, 4);
        lines.push(format!("{op} dword ptr [{}], {imm}", hb(slot)));
        lines.extend(restore_esp(esp));
        lines.push("ret".to_owned());
        out.push(Snippet::new(lines));
    }
    let mut lines = start(esp, code, 4);
    lines.push(format!("rcr dword ptr [{}], 1", hb(SLOT_RCR)));
    lines.extend(restore_esp(esp));
    lines.push("ret".to_owned());
    out.push(Snippet::new(lines));
    out
}

pub fn t_successor(code: &[String], undef: FlagSet, esp: bool) -> (Snippet, Masks) {
    let nxt = label("n");
    let mut lines = start(esp, code, 26);
    lines.push(format!("jmp {nxt}"));
    lines.push(format!("{nxt}:"));
    lines.extend(setcc_all(SLOT_SETCC2));
    lines.push("pushfd".to_owned());
    lines.push(format!("pop dword ptr [{}]", hb(SLOT_FLAGS2)));
    lines.push(CLEAR_PUSHED.to_owned());
    lines.extend(restore_esp(esp));
    lines.push("ret".to_owned());
    let mut masks = Masks::new();
    observe_masks(&mut masks, undef, SLOT_SETCC2, SLOT_FLAGS2);
    (Snippet::new(lines), masks)
}

pub fn t_plain(code: &[String], esp: bool) -> Snippet {
    let mut lines = start(esp, code, 3);
    lines.extend(restore_esp(esp));
    lines.push("ret".to_owned());
    Snippet::new(lines)
}
