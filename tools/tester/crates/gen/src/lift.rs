//! What the generators need of the lifter, and the way to it: the recompiler
//! is the code under test.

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

pub use civ3_recomp::testlift::{LiftRequest as Request, Lifted};

/// Lifts assembled code, in this process, on `jobs` threads: Build.lift's functions
/// and warnings, and the recompiler's program of them.
pub fn run(code: &[u8], request: &Request, jobs: usize) -> Result<(Lifted, civ3_recomp::cfg::Program), String> {
    let pool = rayon::ThreadPoolBuilder::new().num_threads(jobs).build().map_err(|e| e.to_string())?;
    pool.install(|| civ3_recomp::testlift::lift_tests(code, request)).map_err(|e| e.0)
}
