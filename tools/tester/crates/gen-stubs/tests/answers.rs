//! The game stubs' answers: fit() maps any result into its range, keeping one in it,
//! and check() traps outside it. Each is a small 32-bit program of its own, assembled
//! and run on the CPU, which says
//! what it leaves in eax or dies of the trap.

#![cfg(all(target_os = "linux", target_arch = "x86_64"))]

use civ3_gen_stubs::answers::{self, Returns, boolean, check, fit, index, one_of, pointer, span, span_in};
use std::os::unix::process::ExitStatusExt;
use std::path::Path;
use std::process::Command;
use std::sync::atomic::{AtomicU32, Ordering};

// The signals a trap ends a program with: SIGILL, SIGTRAP, SIGBUS, SIGFPE and SIGSEGV (sys_signal, 48, in i386's
// numbering).
const TRAPS: [i64; 5] = [4, 5, 7, 8, 11];

const RESULTS: [i64; 13] = [0, 1, 2, 3, 7, 8, 12, 0x100, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0x12345678];

fn tool(name: &str, args: &[&str], dir: &Path) {
    let status = Command::new(name).args(args).current_dir(dir).status().unwrap_or_else(|e| panic!("{name}: {e}"));
    assert!(status.success(), "{name} {args:?}");
}

/// eax after `lines` from `eax`, or None where they trapped. `{count}` in them is a dword
/// that holds `count`.
fn run_code(lines: &[String], eax: i64, count: i64) -> Option<i64> {
    static NEXT: AtomicU32 = AtomicU32::new(0);
    let dir = Path::new(env!("CARGO_TARGET_TMPDIR")).join(format!("answers-{}-{}", std::process::id(), NEXT.fetch_add(1, Ordering::Relaxed)));
    std::fs::create_dir_all(&dir).unwrap();
    let body = lines.join("\n").replace("{count}", "the_count");
    // Writes eax to stdout, then exits: no C runtime in a 32-bit process. A trap (ud2's SIGILL, or a fault) ends it
    // through its own handler with 128 and the signal's number, as a shell reports a signal, rather than through the
    // kernel's default action, which dumps its core.
    let handlers: String = TRAPS.iter().map(|s| format!("mov eax, 48\nmov ebx, {s}\nlea ecx, trapped\nint 0x80\n")).collect();
    let source = format!(
        ".intel_syntax noprefix\n.data\nthe_count: .long {count}\n.text\ntrapped:\nmov ebx, dword ptr [esp+4]\nadd ebx, 128\n\
         mov eax, 1\nint 0x80\n.globl _start\n_start:\n{handlers}mov eax, {eax:#x}\n{body}\n\
         push eax\nmov ecx, esp\nmov edx, 4\nmov ebx, 1\nmov eax, 4\nint 0x80\nmov eax, 1\nxor ebx, ebx\nint 0x80\n"
    );
    std::fs::write(dir.join("a.s"), source).unwrap();
    tool("as", &["--32", "-o", "a.o", "a.s"], &dir);
    tool("ld", &["-m", "elf_i386", "-o", "a", "a.o"], &dir);
    let out = Command::new(dir.join("a")).output().unwrap_or_else(|e| panic!("a 32-bit program: {e}"));
    std::fs::remove_dir_all(&dir).unwrap();
    if out.status.signal().is_some() || out.status.code().is_some_and(|c| c > 128) {
        return None;
    }
    assert!(out.status.success(), "{:?}", out.status);
    Some(u32::from_le_bytes(out.stdout[..4].try_into().unwrap()) as i64)
}

#[test]
fn fit_and_check() {
    let ranges: [Returns; 7] = [
        span(0, 1, "t"),
        span(-1, 31, "t"),
        span(1, 9999, "t"),
        boolean("t"),
        one_of(&[0, 3, 0xE], "t"),
        one_of(&[-1, 5], "t"),
        span_in(-1, 7, "t", "al"),
    ];
    for r in &ranges {
        for v in RESULTS {
            let code: Vec<String> = fit(r).into_iter().chain(check(r)).collect();
            let got = run_code(&code, v, 0).unwrap_or_else(|| panic!("{r:?} traps on the fit of {v:#x}"));
            assert!(r.holds(got), "{r:?}: fit({v:#x}) = {got:#x}");
            if r.holds(v) && r.part == "eax" {
                assert_eq!(got, v, "{r:?} changed {v:#x}, which is in it");
            }
            assert_eq!(run_code(&check(r), v, 0).is_none(), !r.holds(v), "{r:?}'s check of {v:#x}");
        }
    }
}

#[test]
fn count() {
    let r = index("count", "t", true);
    let code: Vec<String> = fit(&r).into_iter().chain(check(&r)).collect();
    for n in [0, 1, 5] {
        for v in RESULTS {
            let got = run_code(&code, v, n).unwrap_or_else(|| panic!("the fit of {v:#x} below {n} traps"));
            assert!(got == 0xFFFFFFFF || got < n, "index below {n}: fit({v:#x}) = {got:#x}");
        }
    }
}

#[test]
fn pointers() {
    let r = pointer("t", true);
    assert_eq!(run_code(&check(&r), 0x1234, 0), None);
    assert_eq!(run_code(&check(&r), 0, 0), Some(0));
    assert_eq!(run_code(&check(&r), answers::STATE_LO + 8, 0), Some(answers::STATE_LO + 8));
    assert_eq!(run_code(&check(&pointer("t", false)), 0, 0), None);
}
