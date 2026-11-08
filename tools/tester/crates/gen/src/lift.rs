//! What the generators need of lift.py, and the interface to it: the
//! recompiler stays in Python as the code under test (recomp/testlift.py).

use std::path::Path;
use std::process::Command;

/// lift.TRAP_MNEMONICS.
pub fn is_trap_mnemonic(mn: &str) -> bool {
    matches!(
        mn,
        "int3" | "int" | "int1" | "into" | "hlt" | "ud2" | "ud0" | "ud1" | "in" | "out" | "insb" | "insw" | "insd" | "outsb" | "outsw"
            | "outsd" | "cli" | "sti" | "iret" | "iretd" | "retf" | "lds" | "les" | "lfs" | "lgs" | "lss" | "arpl" | "bound" | "aaa"
            | "aas" | "daa" | "das" | "aam" | "aad" | "salc" | "str" | "sldt" | "sgdt" | "sidt" | "lgdt" | "lidt" | "lldt" | "ltr"
            | "smsw" | "lmsw" | "verr" | "verw" | "lar" | "lsl" | "clts" | "invd" | "wbinvd" | "invlpg" | "rdmsr" | "wrmsr" | "rdpmc"
            | "sysenter" | "sysexit" | "syscall" | "sysret" | "jmpe" | "icebp"
    )
}

/// What Build.lift gives: the warnings, each with the mnemonic that
/// harness.check_warnings asks of its flag read ("" for others), and the
/// lifted functions by entry, in address order.
pub struct Lifted {
    pub warnings: Vec<(String, String)>,
    pub funcs: Vec<(u32, String)>,
}

#[derive(Default)]
pub struct Request {
    /// (entry, symbol) of each snippet.
    pub snippets: Vec<(u32, String)>,
    /// The resolved switches of the snippets: jump -> targets.
    pub switches: Vec<(u32, Vec<u32>)>,
    pub hand_written: Vec<(u32, String)>,
    pub named: Vec<(u32, String)>,
}

fn put_u32(out: &mut Vec<u8>, v: u32) {
    out.extend_from_slice(&v.to_le_bytes());
}

fn put_str(out: &mut Vec<u8>, s: &str) {
    put_u32(out, s.len() as u32);
    out.extend_from_slice(s.as_bytes());
}

impl Request {
    pub fn encode(&self, code_path: &Path) -> Vec<u8> {
        let mut out = Vec::new();
        put_str(&mut out, code_path.to_str().unwrap());
        put_u32(&mut out, self.snippets.len() as u32);
        for (e, s) in &self.snippets {
            put_u32(&mut out, *e);
            put_str(&mut out, s);
        }
        put_u32(&mut out, self.switches.len() as u32);
        for (at, targets) in &self.switches {
            put_u32(&mut out, *at);
            put_u32(&mut out, targets.len() as u32);
            for t in targets {
                put_u32(&mut out, *t);
            }
        }
        put_u32(&mut out, self.hand_written.len() as u32);
        for (e, n) in &self.hand_written {
            put_u32(&mut out, *e);
            put_str(&mut out, n);
        }
        put_u32(&mut out, self.named.len() as u32);
        for (e, n) in &self.named {
            put_u32(&mut out, *e);
            put_str(&mut out, n);
        }
        out
    }
}

/// `python -m recomp lift-tests`. `python` runs in `tools_dir`.
pub fn run(python: &Path, tools_dir: &Path, request: &Path, response: &Path, jobs: usize) {
    let status = Command::new(python)
        .current_dir(tools_dir)
        .args(["-m", "recomp", "lift-tests"])
        .arg(request)
        .arg(response)
        .args(["-j", &jobs.to_string()])
        .status()
        .expect("the recompiler's Python");
    assert!(status.success(), "lift-tests failed");
}

pub fn read_response(data: &[u8]) -> Lifted {
    let mut at = 0;
    let u32_ = |at: &mut usize| {
        let v = u32::from_le_bytes(data[*at..*at + 4].try_into().unwrap());
        *at += 4;
        v as usize
    };
    let text = |at: &mut usize, n: usize| {
        let s = String::from_utf8(data[*at..*at + n].to_vec()).unwrap();
        *at += n;
        s
    };
    let n = u32_(&mut at);
    let mut warnings = Vec::with_capacity(n);
    for _ in 0..n {
        let k = u32_(&mut at);
        let w = text(&mut at, k);
        let k = u32_(&mut at);
        warnings.push((w, text(&mut at, k)));
    }
    let n = u32_(&mut at);
    let mut funcs = Vec::with_capacity(n);
    for _ in 0..n {
        let e = u32_(&mut at) as u32;
        let k = u32_(&mut at);
        funcs.push((e, text(&mut at, k)));
    }
    Lifted { warnings, funcs }
}
