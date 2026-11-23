//! The recompiler's discovery and diagnostics on small synthetic images (no game
//! files, assembler or compiler needed).

use civ3_recomp::audit::{NEVER, frame_keeps, load_logs, overwritten};
use civ3_recomp::cache;
use civ3_recomp::cfg::Program;
use civ3_recomp::emit::{EmitOptions, emit_module};
use civ3_recomp::frame::{Exposure, arguments_end};
use civ3_recomp::libraries::{
    Dropped, Tracking, dominators, dropped, hand_written_strays, libraries, parts, shared, stored, subsystems,
    subsystems_by_code, tracking, unhashed,
};
use civ3_recomp::lift::ZF;
use civ3_recomp::metadata::{Computed, MetaFunction, Metadata};
use civ3_recomp::overrides::{
    self, Names, Override, Overrides, Tokens, check_dead_args, check_returns, check_strays, header,
    imports_of, load_strays, parse_table,
};
use civ3_recomp::pe::{Image, Import, Section};
use civ3_recomp::registers::{self, How, levels, mask};
use civ3_recomp::report::{folders, held_by, held_waiver, named_entries, reached};
use civ3_recomp::stack::StackDepths;
use civ3_recomp::util::{FxMap, FxSet, OrdMap, RecompileError, Res};
use iced_x86::Register as R;
use regex::Regex;
use std::collections::{BTreeMap, BTreeSet};
use std::path::PathBuf;
use std::sync::atomic::{AtomicU32, Ordering};

const BASE: u32 = 0x400000;
// Code addresses such as 0x404041 ("A@@") look like text in data.
const TEXT: u32 = 0x404000;
const DATA: u32 = 0x405000;
const IAT_SLOT: u32 = DATA; // the image's only import
const NOT_CODE: u32 = DATA + 0x100;

type Code = Vec<(u32, Vec<u8>)>;

fn rel32(ip: u32, length: u32, target: u32) -> Vec<u8> {
    (target.wrapping_sub(ip + length)).to_le_bytes().to_vec()
}

fn le(vs: &[i64]) -> Vec<u8> {
    vs.iter().flat_map(|v| (*v as u32).to_le_bytes()).collect()
}

fn cat(parts: &[&[u8]]) -> Vec<u8> {
    parts.concat()
}

/// A PE-like image with one code page and one data page holding the IAT. Data can
/// go anywhere in the data page except the IAT slot.
fn image(code: &[(u32, Vec<u8>)]) -> Image {
    let mut mem = vec![0u8; (DATA + 0x1000 - BASE) as usize];
    for (va, b) in code {
        let at = (va - BASE) as usize;
        mem[at..at + b.len()].copy_from_slice(b);
    }
    Image {
        path: "unit".into(),
        file_size: mem.len() as u64,
        base: BASE,
        size: mem.len() as u32,
        entry: TEXT,
        mem,
        sections: vec![
            Section::new(".text", TEXT, 0x1000, 0x1000, true, false),
            Section::new(".data", DATA, 0x1000, 0x1000, false, true),
        ],
        imports: vec![Import::new("kernel32.dll", "GetTickCount", IAT_SLOT)],
        ..Image::default()
    }
}

fn entry(va: u32) -> MetaFunction {
    MetaFunction {
        entry: va,
        name: None,
        noreturn: false,
    }
}

fn named(va: u32, name: &str) -> MetaFunction {
    MetaFunction {
        entry: va,
        name: Some(name.into()),
        noreturn: false,
    }
}

fn metadata(functions: &[MetaFunction]) -> Metadata {
    Metadata {
        functions: functions.to_vec(),
        ..Metadata::default()
    }
}

fn program(code: &[(u32, Vec<u8>)]) -> Program {
    Program::new(image(code), &Metadata::default()).unwrap()
}

fn program_with(code: &[(u32, Vec<u8>)], functions: &[MetaFunction]) -> Program {
    Program::new(image(code), &metadata(functions)).unwrap()
}

/// A directory of a test's files, gone with it.
struct TempDir(PathBuf);

impl TempDir {
    fn new() -> TempDir {
        static NEXT: AtomicU32 = AtomicU32::new(0);
        let dir = std::env::temp_dir().join(format!(
            "civ3-recomp-test-{}-{}",
            std::process::id(),
            NEXT.fetch_add(1, Ordering::Relaxed)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        TempDir(dir)
    }

    fn path(&self) -> &str {
        self.0.to_str().unwrap()
    }

    fn join(&self, name: &str) -> String {
        self.0.join(name).to_str().unwrap().to_string()
    }
}

impl Drop for TempDir {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

fn read_dir_names(dir: &str) -> Vec<String> {
    let mut names: Vec<String> = std::fs::read_dir(dir)
        .unwrap()
        .flatten()
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .collect();
    names.sort();
    names
}

/// Discover and emit the program; the lines of its warnings file.
fn warnings_of(prog: &mut Program) -> Res<Vec<String>> {
    prog.discover()?;
    let out = TempDir::new();
    emit_module(prog, "ut", out.path(), EmitOptions::default())?;
    let text = std::fs::read_to_string(out.join("ut_warnings.txt")).unwrap();
    Ok(text
        .lines()
        .filter(|l| !l.is_empty())
        .map(str::to_string)
        .collect())
}

/// Discover and emit the program; its generated C++ (with the module's table, when
/// there are overrides).
fn emitted(prog: &mut Program, overrides: Option<&Overrides>, originals: bool) -> Res<String> {
    prog.discover()?;
    let out = TempDir::new();
    emit_module(
        prog,
        "ut",
        out.path(),
        EmitOptions {
            overrides,
            originals,
            ..EmitOptions::default()
        },
    )?;
    let mut parts = String::new();
    for name in read_dir_names(out.path()) {
        if name.contains("_part_")
            || name.ends_with("_with.cpp")
            || (overrides.is_some_and(|o| !o.is_empty())
                && (name.ends_with("_module.cpp") || name.ends_with("_funcs.h")))
        {
            parts.push_str(&std::fs::read_to_string(out.join(&name)).unwrap());
        }
    }
    Ok(parts)
}

#[track_caller]
fn assert_err<T: std::fmt::Debug>(result: Res<T>, pattern: &str) {
    let e: RecompileError = result.expect_err(&format!("no error, wanted: {pattern}"));
    assert!(
        Regex::new(pattern).unwrap().is_match(&e.0),
        "{:?} does not match {pattern:?}",
        e.0
    );
}

#[track_caller]
fn assert_has(warnings: &[String], w: &str) {
    assert!(warnings.iter().any(|x| x == w), "{w:?} not in {warnings:?}");
}

// A function that reads ZF on entry: jne +1; ret; ret
const READS_ZF: &[u8] = b"\x75\x01\xc3\xc3";
const READER: u32 = TEXT + 0x41;

mod diagnostics {
    use super::*;

    #[test]
    fn jcc_outside_code() {
        // test eax, eax; jz NOT_CODE; ret
        let jz = TEXT + 2;
        let mut prog = program(&[(
            TEXT,
            cat(&[b"\x85\xc0\x0f\x84", &rel32(jz, 6, NOT_CODE), b"\xc3"]),
        )]);
        assert_has(
            &warnings_of(&mut prog).unwrap(),
            &format!("{TEXT:08x}: jcc outside code at {jz:08x}"),
        );
    }

    #[test]
    fn call_outside_code() {
        // call NOT_CODE; ret
        let mut prog = program(&[(TEXT, cat(&[b"\xe8", &rel32(TEXT, 5, NOT_CODE), b"\xc3"]))]);
        assert_has(
            &warnings_of(&mut prog).unwrap(),
            &format!("{TEXT:08x}: {TEXT:08x}: call to unknown target {NOT_CODE:08x}"),
        );
    }
}

mod flag_passing {
    use super::*;

    #[test]
    fn flags_after_indirect_call() {
        // call [IAT_SLOT]; jz +0; ret
        let mut prog = program(&[(
            TEXT,
            cat(&[b"\xff\x15", &le(&[IAT_SLOT as i64]), b"\x74\x00\xc3"]),
        )]);
        assert_err(
            warnings_of(&mut prog),
            &format!("{TEXT:08x}: {TEXT:08x}: flags read after an indirect call"),
        );
    }

    #[test]
    fn flags_after_call_outside_code() {
        // call NOT_CODE; jz +0; ret: the call traps, so the flags after it never matter.
        let mut prog = program(&[(
            TEXT,
            cat(&[b"\xe8", &rel32(TEXT, 5, NOT_CODE), b"\x74\x00\xc3"]),
        )]);
        assert_has(
            &warnings_of(&mut prog).unwrap(),
            &format!("{TEXT:08x}: {TEXT:08x}: call to unknown target {NOT_CODE:08x}"),
        );
    }

    #[test]
    fn unknown_flags_passed_in() {
        // div ecx; call READER; ret
        let at = TEXT + 2;
        let mut prog = program(&[
            (
                TEXT,
                cat(&[b"\xf7\xf1\xe8", &rel32(at, 5, READER), b"\xc3"]),
            ),
            (READER, READS_ZF.to_vec()),
        ]);
        assert_has(
            &warnings_of(&mut prog).unwrap(),
            &format!(
                "{TEXT:08x}: {at:08x}: passes flag zf to {READER:08x} after call/div (assumed false)"
            ),
        );
    }

    #[test]
    fn known_flags_passed_in() {
        // cmp eax, ebx; call READER; ret
        let at = TEXT + 2;
        let mut prog = program(&[
            (
                TEXT,
                cat(&[b"\x39\xd8\xe8", &rel32(at, 5, READER), b"\xc3"]),
            ),
            (READER, READS_ZF.to_vec()),
        ]);
        assert_eq!(warnings_of(&mut prog).unwrap(), Vec::<String>::new());
        let flags: Vec<(u32, u8)> = prog
            .flag_entry_funcs
            .iter()
            .map(|(k, v)| (*k, *v))
            .collect();
        assert_eq!(flags, [(READER, ZF)]);
    }

    #[test]
    fn reader_pointer_after_text() {
        // cmp eax, ebx; call READER; ret, and a {char name[4]; fn} entry pointing at READER.
        let at = TEXT + 2;
        let mut prog = program(&[
            (
                TEXT,
                cat(&[b"\x39\xd8\xe8", &rel32(at, 5, READER), b"\xc3"]),
            ),
            (READER, READS_ZF.to_vec()),
            (DATA + 0x10, cat(&[b"NAME", &le(&[READER as i64])])),
        ]);
        assert_err(
            warnings_of(&mut prog),
            &format!("{READER:08x} reads zf on entry but is also reached indirectly"),
        );
        assert!(!prog.scanned.contains(&READER));
    }
}

const CASES: [u32; 4] = [TEXT + 0x40, TEXT + 0x41, TEXT + 0x42, TEXT + 0x43]; // four `ret`s
const TABLE: u32 = DATA + 0x20;
const TABLE2: u32 = DATA + 0x40;

/// `code` at TEXT and a table of the four CASES at TABLE, then a zero.
fn switch_code(code: Vec<u8>, extra: Code) -> Code {
    let mut out = vec![
        (TEXT, code),
        (CASES[0], b"\xc3\xc3\xc3\xc3".to_vec()),
        (
            TABLE,
            le(&[
                CASES[0] as i64,
                CASES[1] as i64,
                CASES[2] as i64,
                CASES[3] as i64,
                0,
            ]),
        ),
    ];
    out.extend(extra);
    out
}

fn switch_targets(prog: &mut Program, jmp: u32) -> Vec<u32> {
    let f = prog.build_function(TEXT).unwrap();
    f.blocks
        .iter()
        .find(|b| !b.insns.is_empty() && b.last().ip() == jmp)
        .unwrap()
        .switch
        .clone()
        .unwrap_or_default()
}

mod switch_bound {
    use super::*;

    #[test]
    fn register_bound() {
        // cmp eax, 1; ja +7; jmp [eax*4+TABLE]; ret
        let code = cat(&[
            b"\x83\xf8\x01\x77\x07\xff\x24\x85",
            &le(&[TABLE as i64]),
            b"\xc3",
        ]);
        assert_eq!(
            switch_targets(&mut program(&switch_code(code, vec![])), TEXT + 5),
            CASES[..2]
        );
    }

    #[test]
    fn spilled_index_bound() {
        // mov [ebp-0Ch], ecx; cmp dword ptr [ebp-0Ch], 1; ja +10; mov edx, [ebp-0Ch]; jmp [edx*4+TABLE]; ret
        let code = cat(&[
            b"\x89\x4d\xf4\x83\x7d\xf4\x01\x77\x0a\x8b\x55\xf4\xff\x24\x95",
            &le(&[TABLE as i64]),
            b"\xc3",
        ]);
        assert_eq!(
            switch_targets(&mut program(&switch_code(code, vec![])), TEXT + 12),
            CASES[..2]
        );
    }

    #[test]
    fn memory_write_between() {
        // As above with mov [ebp-10h], eax after the ja, which could alias the slot.
        let code = cat(&[
            b"\x89\x4d\xf4\x83\x7d\xf4\x01\x77\x0d\x89\x45\xf0\x8b\x55\xf4\xff\x24\x95",
            &le(&[TABLE as i64]),
            b"\xc3",
        ]);
        assert_eq!(
            switch_targets(&mut program(&switch_code(code, vec![])), TEXT + 15),
            CASES
        );
    }

    #[test]
    fn join_from_another_switch() {
        // 0: test ebx, ebx; 2: jnz 16; 4: cmp ecx, 1; 7: ja 23; 9: jmp [ecx*4+TABLE];
        // 16: jmp [eax*4+TABLE2]; 23: ret. TABLE2 holds 7 (the ja), so the first
        // switch's compare is not on every path, though no direct branch targets the ja.
        let code = cat(&[
            b"\x85\xdb\x75\x0c\x83\xf9\x01\x77\x0e\xff\x24\x8d",
            &le(&[TABLE as i64]),
            b"\xff\x24\x85",
            &le(&[TABLE2 as i64]),
            b"\xc3",
        ]);
        let mut prog = program(&switch_code(
            code,
            vec![(TABLE2, le(&[(TEXT + 7) as i64, 0]))],
        ));
        assert_eq!(switch_targets(&mut prog, TEXT + 9), CASES);
        assert_eq!(switch_targets(&mut prog, TEXT + 16), [TEXT + 7]);
    }

    #[test]
    fn table_shorter_than_bound() {
        // cmp eax, 5; ja +7; jmp [eax*4+TABLE]; ret: warned once, although discovery builds functions twice.
        let code = cat(&[
            b"\x83\xf8\x05\x77\x07\xff\x24\x85",
            &le(&[TABLE as i64]),
            b"\xc3",
        ]);
        let mut prog = program(&switch_code(code, vec![]));
        assert_eq!(
            warnings_of(&mut prog).unwrap(),
            [format!(
                "switch at {:08x}: table shorter than its bound",
                TEXT + 5
            )]
        );
        assert_eq!(switch_targets(&mut prog, TEXT + 5), CASES);
    }
}

const SETJMP: u32 = TEXT + 0x40;
const FRAME: &[u8] = b"\x55\x8b\xec"; // push ebp; mov ebp, esp

fn seh_prologue(table: u32) -> Vec<u8> {
    // push ebp; mov ebp, esp; push -1; push table; push handler; mov eax, fs:[0]
    cat(&[
        FRAME,
        b"\x6a\xff\x68",
        &le(&[table as i64]),
        b"\x68",
        &le(&[(TEXT + 0x7f) as i64]),
        b"\x64\xa1\x00\x00\x00\x00",
    ])
}

fn call(ip: u32, target: u32) -> Vec<u8> {
    cat(&[b"\xe8", &rel32(ip, 5, target)])
}

fn jmp(ip: u32, target: u32) -> Vec<u8> {
    cat(&[b"\xe9", &rel32(ip, 5, target)])
}

fn setjmp_prog(code: Vec<u8>) -> Program {
    program_with(
        &[
            (TEXT, code),
            (SETJMP, b"\x33\xc0\xc3".to_vec()),
            (TEXT + 0x7f, b"\xc3".to_vec()),
        ],
        &[named(SETJMP, "__setjmp3")],
    )
}

// push ebp; mov ebp, esp; push -1; push STUB; mov eax, fs:[0]; ret. STUB is mov
// eax, FUNCINFO; jmp ___CxxFrameHandler; FUNCINFO has one try block with one catch block.
fn cxx_prog(catch: Vec<u8>) -> Program {
    cxx_prog_at(TEXT + 0x50, catch)
}

// cxx_prog with its catch block at `catch_at`.
fn cxx_prog_at(catch_at: u32, catch: Vec<u8>) -> Program {
    let (stub, cont, frame_handler) = (TEXT + 0x40, TEXT + 0x60, TEXT + 0x70);
    let (fi, unwind, trymap, handlers) = (DATA + 0x20, DATA + 0x40, DATA + 0x50, DATA + 0x70);
    program_with(
        &[
            (
                TEXT,
                cat(&[
                    FRAME,
                    b"\x6a\xff\x68",
                    &le(&[stub as i64]),
                    b"\x64\xa1\x00\x00\x00\x00\xc3",
                ]),
            ),
            (
                stub,
                cat(&[
                    b"\xb8",
                    &le(&[fi as i64]),
                    b"\xe9",
                    &rel32(stub + 5, 5, frame_handler),
                ]),
            ),
            (catch_at, catch),
            (cont, b"\x33\xc0\xc3".to_vec()),
            (frame_handler, b"\xc3".to_vec()),
            (
                fi,
                le(&[0x19930520, 1, unwind as i64, 1, trymap as i64, 0, 0]),
            ),
            (unwind, le(&[-1, 0])),
            (trymap, le(&[0, 0, 1, 1, handlers as i64])),
            (handlers, le(&[0, 0, 0, catch_at as i64])),
        ],
        &[named(frame_handler, "___CxxFrameHandler")],
    )
}

mod funclets {
    use super::*;
    use civ3_recomp::report::funclet_parents;

    #[test]
    fn catch_block_before_the_funclets() {
        // A catch block among the functions' code, as MSVC places one after its function, is its
        // function's funclet, as one after `start` is.
        for catch_at in [TEXT + 0x20, TEXT + 0x50] {
            let mut prog = cxx_prog_at(catch_at, b"\xb8\x00\x00\x00\x00\xc3".to_vec());
            prog.discover().unwrap();
            let parents = funclet_parents(&prog, (TEXT + 0x40) as u64);
            assert_eq!(parents.get(&catch_at), Some(&TEXT), "{catch_at:#x}");
            assert_eq!(parents.get(&(TEXT + 0x40)), Some(&TEXT));
        }
    }
}

mod resume_points {
    use super::*;

    #[test]
    fn setjmp_return() {
        // push ebp; mov ebp, esp; call SETJMP; test eax, eax; pop ebp; ret
        let at = TEXT + 3;
        let mut prog = setjmp_prog(cat(&[FRAME, &call(at, SETJMP), b"\x85\xc0\x5d\xc3"]));
        let code = emitted(&mut prog, None, false).unwrap();
        assert_eq!(prog.functions[&TEXT].resumes, [at + 5]);
        assert!(code.contains(&format!(
            "switch (at) {{ case 0x{:x}u: goto L_{:08x}; }}",
            at + 5,
            at + 5
        )));
        assert!(code.contains(&format!(
            "ut_{TEXT:08x}_resumes[] = {{{{0x{:x}u, 4u}}}};",
            at + 5
        )));
        assert!(code.contains(&format!(
            "rc::run_resumable(c, ut_{TEXT:08x}_body, ut_{TEXT:08x}_resumes, 1u, true);"
        )));
    }

    #[test]
    fn setjmp_return_without_frame_pointer() {
        // push eax; push eax; call SETJMP; pop ecx; pop ecx; ret: resumed by esp, 8
        // bytes below the entry esp.
        let at = TEXT + 2;
        let mut prog = setjmp_prog(cat(&[b"\x50\x50", &call(at, SETJMP), b"\x59\x59\xc3"]));
        let code = emitted(&mut prog, None, false).unwrap();
        assert!(code.contains(&format!(
            "ut_{TEXT:08x}_resumes[] = {{{{0x{:x}u, 8u}}}};",
            at + 5
        )));
        assert!(code.contains(&format!(
            "rc::run_resumable(c, ut_{TEXT:08x}_body, ut_{TEXT:08x}_resumes, 1u, false);"
        )));
    }

    #[test]
    fn setjmp_return_at_unknown_depth() {
        // mov esp, eax; call SETJMP; ret: without a frame pointer, esp cannot tell
        // the calls apart.
        let at = TEXT + 2;
        let mut prog = setjmp_prog(cat(&[b"\x8b\xe0", &call(at, SETJMP), b"\xc3"]));
        assert_err(
            emitted(&mut prog, None, false),
            &format!("resume point {:08x} .* unknown stack depth", at + 5),
        );
    }

    #[test]
    fn flags_read_at_resume_point() {
        // push ebp; mov ebp, esp; call SETJMP; jz +0; pop ebp; ret
        let at = TEXT + 3;
        let mut prog = setjmp_prog(cat(&[FRAME, &call(at, SETJMP), b"\x74\x00\x5d\xc3"]));
        assert_has(
            &warnings_of(&mut prog).unwrap(),
            &format!(
                "{TEXT:08x}: {:08x}: resume point reads flags zf (assumed false)",
                at + 5
            ),
        );
    }

    #[test]
    fn other_callee() {
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, SETJMP), b"\xc3"])),
            (SETJMP, b"\xc3".to_vec()),
        ]);
        assert!(prog.build_function(TEXT).unwrap().resumes.is_empty());
    }

    #[test]
    fn except_blocks() {
        // Two functions with adjacent scope tables. The first has an __except block
        // and a nested __finally block (called, not resumed); read on, its table
        // would continue with the second one's entry.
        let (filt, exc, fin, filt2, exc2) = (
            TEXT + 0x60,
            TEXT + 0x61,
            TEXT + 0x62,
            TEXT + 0x63,
            TEXT + 0x64,
        );
        let (t1, t2) = (DATA + 0x20, DATA + 0x38);
        let mut prog = program(&[
            (TEXT, cat(&[&seh_prologue(t1), b"\xc3"])),
            (TEXT + 0x30, cat(&[&seh_prologue(t2), b"\xc3"])),
            (filt, b"\xc3\xc3\xc3\xc3\xc3".to_vec()),
            (TEXT + 0x7f, b"\xc3".to_vec()),
            (t1, le(&[-1, filt as i64, exc as i64, 0, 0, fin as i64])),
            (t2, le(&[-1, filt2 as i64, exc2 as i64])),
        ]);
        let f = prog.build_function(TEXT).unwrap();
        assert_eq!(f.resumes, [exc]);
        assert!(f.has_block(exc));
        assert_eq!(prog.build_function(TEXT + 0x30).unwrap().resumes, [exc2]);
    }

    #[test]
    fn scanned_resume_point_is_no_function() {
        // The code-pointer scan finds the __except block in the scope table, and the
        // filter, which is called and returns.
        let (filt, exc, table) = (TEXT + 0x60, TEXT + 0x61, DATA + 0x20);
        let mut prog = program(&[
            (TEXT, cat(&[&seh_prologue(table), b"\xc3"])),
            (filt, b"\xc3\xc3".to_vec()),
            (TEXT + 0x7f, b"\xc3".to_vec()),
            (table, le(&[-1, filt as i64, exc as i64])),
        ]);
        let code = emitted(&mut prog, None, false).unwrap();
        assert_eq!(prog.functions[&TEXT].resumes, [exc]);
        assert!(prog.functions.contains_key(&filt));
        assert!(!prog.functions.contains_key(&exc));
        assert!(!code.contains(&format!("void ut_{exc:08x}(")));
    }

    #[test]
    fn switch_bound_stops_at_resume_point() {
        // The SEH prologue, cmp ecx, 1; ja +7; jmp [ecx*4+TABLE]; ret, with the jmp as
        // an __except block: entered there, ecx has not been compared.
        let (jmp_at, table) = (TEXT + 26, DATA + 0x60);
        let code = cat(&[
            &seh_prologue(table),
            b"\x83\xf9\x01\x77\x07\xff\x24\x8d",
            &le(&[TABLE as i64]),
            b"\xc3",
        ]);
        let mut prog = program(&switch_code(
            code,
            vec![
                (TEXT + 0x7f, b"\xc3".to_vec()),
                (table, le(&[-1, (TEXT + 0x7f) as i64, jmp_at as i64])),
            ],
        ));
        assert_eq!(prog.build_function(TEXT).unwrap().resumes, [jmp_at]);
        assert_eq!(switch_targets(&mut prog, jmp_at), CASES);
    }

    #[test]
    fn catch_continuation() {
        // The catch block is mov eax, CONT; ret. CONT is not reachable from the entry.
        let cont = TEXT + 0x60;
        let f = cxx_prog(cat(&[b"\xb8", &le(&[cont as i64]), b"\xc3"]))
            .build_function(TEXT)
            .unwrap();
        assert_eq!(f.resumes, [cont]);
        assert!(f.has_block(cont));
    }

    #[test]
    fn catch_continuation_not_visible() {
        // xor eax, eax; ret
        let mut prog = cxx_prog(b"\x33\xc0\xc3".to_vec());
        assert!(prog.build_function(TEXT).unwrap().resumes.is_empty());
        assert_eq!(
            prog.warnings,
            [format!(
                "catch block {:08x} of {TEXT:08x}: return at {:08x} has no `mov eax, offset continuation`, so the function cannot continue there",
                TEXT + 0x50,
                TEXT + 0x52
            )]
        );
    }
}

const HELPER: u32 = TEXT + 0x40;
const OTHER: u32 = TEXT + 0x50;
const MID: u32 = TEXT + 0x60;
const POP_RET: &[u8] = b"\x58\xc3"; // pop eax; ret: returns to the caller's caller

fn set_of<T: std::hash::Hash + Eq + Copy>(items: &[T]) -> FxSet<T> {
    items.iter().copied().collect()
}

mod far_returns {
    use super::*;

    #[test]
    fn pops_own_return_address() {
        // call HELPER; ret
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, POP_RET.to_vec()),
        ]);
        let code = emitted(&mut prog, None, false).unwrap();
        assert_eq!(prog.far_rets, set_of(&[(HELPER, HELPER + 1)]));
        assert_eq!(prog.return_frames, set_of(&[TEXT]));
        assert!(code.contains(&format!(
            "rc::return_far(c, esp - 4u, 0x{:x}u);",
            HELPER + 1
        )));
        assert!(code.contains(&format!(
            "rc::run_resumable(c, ut_{TEXT:08x}_body, nullptr, 0u, false);"
        )));
        assert!(prog.warnings.is_empty());
    }

    #[test]
    fn merged_return() {
        // call HELPER; ret. HELPER pops its own return address when cl is odd, and
        // both paths reach one ret, whichever the depth walk finds first.
        let helpers: [&[u8]; 2] = [
            // test cl, 1; jz +1; pop eax; ret
            b"\xf6\xc1\x01\x74\x01\x58\xc3",
            // test cl, 1; jz +3; pop eax; jmp +1; nop; ret
            b"\xf6\xc1\x01\x74\x03\x58\xeb\x01\x90\xc3",
        ];
        for helper in helpers {
            let ret = HELPER + helper.len() as u32 - 1;
            let mut prog = program(&[
                (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
                (HELPER, helper.to_vec()),
            ]);
            let code = emitted(&mut prog, None, false).unwrap();
            assert_eq!(prog.far_rets, set_of(&[(HELPER, ret)]));
            assert_eq!(prog.return_frames, set_of(&[TEXT, HELPER]));
            assert!(code.contains(&format!(
                "if (esp - 4u != c.frames->entry_esp) rc::return_far(c, esp - 4u, 0x{ret:x}u);"
            )));
            assert!(code.contains(&format!(
                "rc::run_resumable(c, ut_{HELPER:08x}_body, nullptr, 0u, false);"
            )));
        }
    }

    #[test]
    fn loop_moving_esp() {
        // call HELPER; ret. HELPER: push eax; dec ecx; jnz -4; ret: the ret's depth is
        // a different one after every pass, and ends up unknown.
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, b"\x50\x49\x75\xfc\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let (rets, _) = StackDepths::new(&prog).walk(&prog.functions[&HELPER]);
        let mut want: BTreeSet<Option<i64>> = (1..9).map(|k| Some(-4 * k)).collect();
        want.insert(None);
        assert_eq!(rets.len(), 1);
        assert_eq!(rets.get(&(HELPER + 4)).unwrap(), &want);
    }

    #[test]
    fn shared_return() {
        // call OTHER; call HELPER; ret. OTHER jumps to the ret at OTHER+5, HELPER pops
        // eax and jumps there too: only HELPER's copy returns far.
        let shared = OTHER + 5;
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, OTHER), &call(TEXT + 5, HELPER), b"\xc3"]),
            ),
            (OTHER, cat(&[&jmp(OTHER, shared), b"\xc3"])),
            (HELPER, cat(&[b"\x58", &jmp(HELPER + 1, shared)])),
        ]);
        let code = emitted(&mut prog, None, false).unwrap();
        assert_eq!(prog.far_rets, set_of(&[(HELPER, shared)]));
        assert_eq!(code.matches("rc::return_far(").count(), 1);
    }

    #[test]
    fn frames_through_tail_jump() {
        // TEXT: call OTHER; call MID; ret. OTHER: call HELPER; ret. MID: jmp HELPER.
        // Through MID's tail jump HELPER returns from TEXT, through OTHER it returns
        // from OTHER.
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, OTHER), &call(TEXT + 5, MID), b"\xc3"]),
            ),
            (OTHER, cat(&[&call(OTHER, HELPER), b"\xc3"])),
            (MID, jmp(MID, HELPER)),
            (HELPER, POP_RET.to_vec()),
        ]);
        emitted(&mut prog, None, false).unwrap();
        assert_eq!(prog.return_frames, set_of(&[TEXT, OTHER, MID]));
    }

    #[test]
    fn return_below_own_slot() {
        // call HELPER; ret. HELPER: push eax; ret, which jumps to eax.
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, b"\x50\xc3".to_vec()),
        ]);
        assert_eq!(
            warnings_of(&mut prog).unwrap(),
            [format!(
                "{HELPER:08x}: {:08x}: ret with esp -4 pops an address the function pushed (traps)",
                HELPER + 1
            )]
        );
        assert!(prog.return_frames.is_empty());
    }

    #[test]
    fn flag_returning_frame() {
        // call OTHER; jz +0; ret. OTHER: call HELPER; cmp eax, eax; ret, which
        // publishes the flags its caller reads; HELPER's return from OTHER would not.
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, OTHER), b"\x74\x00\xc3"])),
            (OTHER, cat(&[&call(OTHER, HELPER), b"\x39\xc0\xc3"])),
            (HELPER, POP_RET.to_vec()),
        ]);
        assert_err(
            warnings_of(&mut prog),
            &format!(
                "{HELPER:08x}: {:08x}: ret with esp \\+4 can return from {OTHER:08x}, whose callers read flags it returns",
                HELPER + 1
            ),
        );
    }
}

fn override_of(va: u32, name: &str) -> Override {
    Override::new(name, va, "eax")
}

fn hand_written(va: u32) -> Overrides {
    [(va, override_of(va, "helper"))].into_iter().collect()
}

fn recompiled(va: u32) -> Overrides {
    [(
        va,
        Override {
            recompiled: true,
            ..override_of(va, "helper")
        },
    )]
    .into_iter()
    .collect()
}

fn with(mut a: Overrides, b: Overrides) -> Overrides {
    for ov in b.values() {
        a.insert(ov.entry, ov.clone());
    }
    a
}

mod overrides_tests {
    use super::*;

    #[track_caller]
    fn refused(prog: &mut Program, va: u32, why: &str) {
        assert_err(
            emitted(prog, Some(&hand_written(va)), false),
            &format!("override helper: {va:08x} {why}, which a hand-written"),
        );
    }

    fn helper_call() -> Code {
        vec![
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, b"\xc3".to_vec()),
        ]
    }

    #[test]
    fn no_body() {
        // call HELPER; ret, and HELPER: ret, hand-written.
        let code = emitted(
            &mut program(&helper_call()),
            Some(&hand_written(HELPER)),
            false,
        )
        .unwrap();
        // Calls name the address, whose thunk calls the hand-written function.
        assert!(code.contains(&format!("c.esp = esp; ut_{HELPER:08x}(c); RC_SYNC_IN;")));
        assert!(code.contains(&format!(
            "void ut_helper(rc::Cpu& c);\nvoid ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}"
        )));
        assert!(code.contains(&format!("{{0x{HELPER:08x}u, ut_helper}},")));
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
    }

    #[test]
    fn dead_copies() {
        // mov al, [esp+13h]; mov [esi+24h], al; ret: a shadow build notes the store
        // that dead_copies names, with its address and size.
        let code = vec![(TEXT, b"\x8a\x44\x24\x13\x88\x46\x24\xc3".to_vec())];
        let mut prog = program(&code);
        prog.discover().unwrap();
        let out = TempDir::new();
        let options = EmitOptions { originals: true, dead_copies: [(TEXT + 4, (0, 0))].into_iter().collect(), ..EmitOptions::default() };
        emit_module(&mut prog, "ut", out.path(), options).unwrap();
        let text: String = read_dir_names(out.path())
            .iter()
            .filter(|n| n.contains("_part_"))
            .map(|n| std::fs::read_to_string(out.join(n)).unwrap())
            .collect();
        assert!(text.contains("rc::shadow_dead_copy(m, (uint32_t)(esi + 0x24u), 1u);"));
        assert_eq!(text.matches("shadow_dead_copy").count(), 1);
    }

    #[test]
    fn originals() {
        // The shadow build's: the hand-written function's original too, under a name
        // of its own, and the table of them with where the result is, what later code
        // reads of ecx and edx and of its frame.
        let ov = Override {
            keeps_frame: vec![(-8, 4)],
            keeps_registers: vec!["edx".into()],
            ..Override::new("helper", HELPER, "al")
        };
        let ovs: Overrides = [(HELPER, ov)].into_iter().collect();
        let mut prog = program(&helper_call());
        let code = emitted(&mut prog, Some(&ovs), true).unwrap();
        assert!(code.contains("void ut_orig_helper(rc::Cpu& c) {"));
        assert!(code.contains(&format!(
            "void ut_helper(rc::Cpu& c);\nvoid ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}"
        )));
        assert!(code.contains("static const rc::MemRange ut_kept_0[] = {{0xfffffff8u, 4u}};"));
        assert!(code.contains(&format!("{{\"helper\", 0x{HELPER:08x}u, ut_orig_helper, rc::ShadowReturns::al, 0x1c0u, ut_kept_0, 1u, 0u, false}},")));
        assert!(code.contains("extern const uint32_t ut_original_count = 1u;"));
        assert!(
            !emitted(&mut prog, Some(&ovs), false)
                .unwrap()
                .contains("ut_orig_helper")
        );
    }

    #[test]
    fn shadow_originals_keep_inlined_helpers_and_their_callees() {
        let ovs = hand_written(TEXT);
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, cat(&[&call(HELPER, OTHER), b"\xc3"])),
            (OTHER, b"\xb8\x07\x00\x00\x00\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        for originals in [false, true] {
            let out = TempDir::new();
            emit_module(&mut prog, "ut", out.path(), EmitOptions {
                overrides: Some(&ovs), originals,
                traps: [HELPER].into_iter().collect(),
                dropped: [OTHER].into_iter().collect(),
                ..EmitOptions::default()
            }).unwrap();
            let text: String = read_dir_names(out.path()).iter().filter(|n| n.ends_with(".cpp"))
                .map(|n| std::fs::read_to_string(out.join(n)).unwrap()).collect();
            assert_eq!(text.contains("an entry of a dropped library"), !originals);
            assert_eq!(text.contains(&format!("void ut_{OTHER:08x}(rc::Cpu& c) {{")), originals);
            assert_eq!(text.contains("ut_orig_helper"), originals);
        }
    }

    #[test]
    fn both_builds_share_all_but_what_is_replaced() {
        let ovs = hand_written(HELPER);
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (HELPER, b"\xc3".to_vec()),
            (OTHER, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let out = TempDir::new();
        emit_module(
            &mut prog,
            "ut",
            out.path(),
            EmitOptions {
                overrides: Some(&ovs),
                without_too: true,
                insns_per_file: Some(1),
                ..EmitOptions::default()
            },
        )
        .unwrap();
        let read = |n: &str| std::fs::read_to_string(out.join(n)).unwrap();
        // The replaced function: its thunk in one build, its original under its
        // address's name in the other, in the place its part would have had.
        assert!(read("ut_with.cpp").contains(&format!("void ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}")));
        assert!(read("ut_without_001.cpp").contains(&format!("void ut_{HELPER:08x}(rc::Cpu& c) {{")));
        // The rest is in the parts both compile, which don't mention the name.
        let parts = read("ut_part_000.cpp") + &read("ut_part_002.cpp");
        assert!(parts.contains(&format!("ut_{HELPER:08x}(c)")));
        assert!(!parts.contains("ut_helper"));
        assert!(!std::path::Path::new(&out.join("ut_part_001.cpp")).exists());
        // Each module's table names its build's function.
        assert!(read("ut_module.cpp").contains(&format!("{{0x{HELPER:08x}u, ut_helper}}")));
        assert!(read("ut_without_module.cpp").contains(&format!("{{0x{HELPER:08x}u, ut_{HELPER:08x}}}")));
        let sources = read("ut_sources.cmake");
        assert!(sources.contains("set(UT_WITH_SOURCES\n    ${CMAKE_CURRENT_LIST_DIR}/ut_with.cpp\n    ${CMAKE_CURRENT_LIST_DIR}/ut_module.cpp\n)"), "{sources}");
        assert!(sources.contains("set(UT_WITHOUT_SOURCES\n    ${CMAKE_CURRENT_LIST_DIR}/ut_without_001.cpp\n    ${CMAKE_CURRENT_LIST_DIR}/ut_without_module.cpp\n)"), "{sources}");
    }

    #[test]
    fn other_files_unchanged() {
        // call HELPER; call OTHER; ret, a file per function: hand-writing HELPER
        // changes its file alone, which every other includes.
        let files = |overrides: Option<&Overrides>| -> BTreeMap<String, String> {
            let mut prog = program(&[
                (
                    TEXT,
                    cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
                ),
                (HELPER, b"\xc3".to_vec()),
                (OTHER, b"\xc3".to_vec()),
            ]);
            prog.discover().unwrap();
            let out = TempDir::new();
            emit_module(
                &mut prog,
                "ut",
                out.path(),
                EmitOptions {
                    overrides,
                    insns_per_file: Some(1),
                    ..EmitOptions::default()
                },
            )
            .unwrap();
            read_dir_names(out.path())
                .into_iter()
                .filter(|n| n.contains("_part_") || n.ends_with("_funcs.h"))
                .map(|n| (n.clone(), std::fs::read_to_string(out.join(&n)).unwrap()))
                .collect()
        };
        let ovs = hand_written(HELPER);
        let (before, after) = (files(None), files(Some(&ovs)));
        // The function leaves its part, here left empty, and no other changes.
        let changed: Vec<&String> = before
            .keys()
            .filter(|n| after.get(*n) != Some(&before[*n]))
            .collect();
        assert_eq!(changed, ["ut_part_001.cpp"]);
        assert!(after.keys().all(|n| before.contains_key(n)));
    }

    #[test]
    fn tail_jump() {
        // jmp HELPER
        let mut prog = program_with(
            &[(TEXT, jmp(TEXT, HELPER)), (HELPER, b"\xc3".to_vec())],
            &[entry(HELPER)],
        );
        assert!(
            emitted(&mut prog, Some(&hand_written(HELPER)), false)
                .unwrap()
                .contains(&format!("ut_{HELPER:08x}(c);\n    return;"))
        );
    }

    #[test]
    fn returns_checked() {
        // call HELPER; test al, al; ret, or with mov ecx, eax for the test, and
        // HELPER: mov al, 1; ret.
        let check = |after: &[u8], returns: &str| -> Res<()> {
            let mut prog = program(&[
                (TEXT, cat(&[&call(TEXT, HELPER), after, b"\xc3"])),
                (HELPER, b"\xb0\x01\xc3".to_vec()),
            ]);
            prog.discover().unwrap();
            let ovs: Overrides = [(HELPER, Override::new("helper", HELPER, returns))]
                .into_iter()
                .collect();
            check_returns(&ovs, &registers::analyze(&prog, true))
        };
        check(b"\x84\xc0", "al").unwrap();
        assert_err(
            check(b"\x84\xc0", "none"),
            &format!(
                "override helper: {HELPER:08x} returns none, but its callers read al after it"
            ),
        );
        assert_err(
            check(b"\x8b\xc8", "al"),
            "returns al, but its callers read ah, eax\\[16:31\\] after it",
        );
        // cmp ax, 0FFFFh; and movsx ecx, ax, then mov ecx, eax.
        check(b"\x66\x83\xf8\xff", "ax").unwrap();
        check(b"\x0f\xbf\xc8", "ax").unwrap();
        assert_err(
            check(b"\x8b\xc8", "ax"),
            "returns ax, but its callers read eax\\[16:31\\] after it",
        );
        // mov al, [esi]; mov ecx, eax; and ecx, 0FFh: a merge, which reads nothing of
        // what HELPER left.
        check(b"\x8a\x06\x8b\xc8\x81\xe1\xff\x00\x00\x00", "al").unwrap();
    }

    #[test]
    fn dead_args_checked() {
        // push 1; push 2; call HELPER, then `after`, and HELPER: `body`, a cdecl
        // function of two stack arguments with dead_args.
        struct Case<'a> {
            after: &'a [u8],
            body: &'a [u8],
            taken: bool,
            tail: bool,
            mid: &'a [u8],
        }
        let check = |c: Case| -> Res<()> {
            let code = vec![
                (
                    TEXT,
                    cat(&[b"\x6a\x01\x6a\x02", &call(TEXT + 4, HELPER), c.after]),
                ),
                (HELPER, c.body.to_vec()),
                (OTHER, b"\xc3".to_vec()),
                (
                    MID,
                    if c.tail {
                        jmp(MID, HELPER)
                    } else {
                        c.mid.to_vec()
                    },
                ),
                (DATA + 0x20, le(&[HELPER as i64])),
            ];
            let mut img = image(&code);
            img.relocs = if c.taken { vec![DATA + 0x20] } else { vec![] };
            let mut prog =
                Program::new(img, &metadata(&[entry(HELPER), entry(OTHER), entry(MID)])).unwrap();
            prog.discover().unwrap();
            let ovs: Overrides = [
                (
                    HELPER,
                    Override {
                        args: vec!["int32".into(), "int32".into()],
                        dead_args: true,
                        ..Override::new("helper", HELPER, "eax")
                    },
                ),
                (
                    OTHER,
                    Override {
                        args: vec!["int32".into()],
                        ..Override::new("other", OTHER, "eax")
                    },
                ),
            ]
            .into_iter()
            .collect();
            check_dead_args(&prog, &ovs)
        };
        let plain = |after: &'static [u8]| Case {
            after,
            body: b"\xc3",
            taken: false,
            tail: false,
            mid: b"\xc3",
        };
        let ok = |after: Vec<u8>| {
            let after: &'static [u8] = Box::leak(after.into_boxed_slice());
            check(plain(after)).unwrap();
        };
        let no = |c: Case, why: String| {
            assert_err(
                check(c),
                &format!("override helper: {HELPER:08x} has dead_args, but {why}"),
            )
        };
        let add_esp_8: &'static [u8] = b"\x83\xc4\x08";
        let ret: &'static [u8] = b"\xc3";
        let at = format!("after its call at {:08x} ", TEXT + 4);
        let leak = |v: Vec<u8>| -> &'static [u8] { Box::leak(v.into_boxed_slice()) };
        ok(cat(&[add_esp_8, ret]));
        // A push of OTHER's argument below them.
        ok(cat(&[
            b"\x6a\x03",
            &call(TEXT + 11, OTHER),
            b"\x83\xc4\x0c",
            ret,
        ]));
        // mov eax, [esp+4], above them as soon as they are popped.
        ok(cat(&[add_esp_8, b"\x8b\x44\x24\x04", ret]));
        no(
            plain(leak(cat(&[b"\x8b\x44\x24\x04", add_esp_8, ret]))),
            format!("{at}{:08x} reads them", TEXT + 9),
        );
        // pop ecx; pop ecx.
        no(
            plain(leak(cat(&[b"\x59\x59", ret]))),
            format!("{at}{:08x} reads them", TEXT + 9),
        );
        // OTHER reads its argument only, but without one pushed that is theirs.
        no(
            plain(leak(cat(&[&call(TEXT + 9, OTHER), add_esp_8, ret]))),
            format!("{at}{:08x} calls code that may reach them", TEXT + 9),
        );
        // A recompiled function that addresses no stack arguments, then one that
        // reads its first: mov eax, [esp+4]; ret.
        let call_mid = leak(cat(&[&call(TEXT + 9, MID), add_esp_8, ret]));
        check(plain(call_mid)).unwrap();
        no(
            Case {
                mid: b"\x8b\x44\x24\x04\xc3",
                ..plain(call_mid)
            },
            format!("{at}{:08x} calls code that may reach them", TEXT + 9),
        );
        // jz +0 first.
        no(
            plain(leak(cat(&[b"\x74\x00", add_esp_8, ret]))),
            format!("{at}{:08x} branches before it pops them", TEXT + 9),
        );
        no(
            Case {
                body: b"\xc2\x08\x00",
                ..plain(ret)
            },
            "pops its arguments".to_string(),
        );
        let popping = leak(cat(&[add_esp_8, ret]));
        no(
            Case {
                taken: true,
                ..plain(popping)
            },
            "its address is taken".to_string(),
        );
        no(
            Case {
                tail: true,
                ..plain(popping)
            },
            format!("{MID:08x} jumps to it"),
        );
    }

    #[test]
    fn flags_on_entry() {
        // cmp eax, ebx; call READER; ret
        let mut prog = program(&[
            (TEXT, cat(&[b"\x39\xd8", &call(TEXT + 2, READER), b"\xc3"])),
            (READER, READS_ZF.to_vec()),
        ]);
        refused(&mut prog, READER, "reads zf on entry");
    }

    #[test]
    fn flags_returned() {
        // call HELPER; jz +0; ret, and HELPER: cmp eax, ebx; ret
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\x74\x00\xc3"])),
            (HELPER, b"\x39\xd8\xc3".to_vec()),
        ]);
        refused(&mut prog, HELPER, "returns a result in the flags");
    }

    #[test]
    fn far_return() {
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, POP_RET.to_vec()),
        ]);
        refused(
            &mut prog,
            HELPER,
            "returns through another stack slot than its caller's",
        );
        refused(
            &mut prog,
            TEXT,
            "can be left by a callee's return through another stack slot",
        );
    }

    #[test]
    fn resume_points() {
        // push ebp; mov ebp, esp; call SETJMP; pop ebp; ret
        let mut prog = program_with(
            &[
                (TEXT, cat(&[FRAME, &call(TEXT + 3, SETJMP), b"\x5d\xc3"])),
                (SETJMP, b"\x33\xc0\xc3".to_vec()),
            ],
            &[named(SETJMP, "__setjmp3")],
        );
        refused(
            &mut prog,
            TEXT,
            "has resume points that non-local jumps enter",
        );
    }

    #[test]
    fn except_blocks() {
        // The SEH prologue, nop, ret, with an __except block (ret) whose filter is the
        // function's own ret, as the CRT entry's filter follows its call to exit: only
        // exception dispatch, which never happens, enters the block or calls the filter.
        let (filt, exc, table) = (TEXT + 22, TEXT + 0x60, DATA + 0x20);
        let mut prog = program(&[
            (TEXT, cat(&[&seh_prologue(table), b"\x90\xc3"])),
            (exc, b"\xc3".to_vec()),
            (TEXT + 0x7f, b"\xc3".to_vec()),
            (table, le(&[-1, filt as i64, exc as i64])),
        ]);
        let code = emitted(&mut prog, Some(&hand_written(TEXT)), false).unwrap();
        assert_eq!(prog.functions[&TEXT].resumes, [exc]);
        assert_eq!(prog.functions[&TEXT].eh_filters, [filt]);
        assert!(code.contains("void ut_helper(rc::Cpu& c);\n"));
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
        assert!(!code.contains(&format!("L_{exc:08x}")));
        // The filter keeps its recompiled copy, which nothing calls.
        assert!(code.contains(&format!("void ut_{filt:08x}(rc::Cpu& c) {{")));
    }

    #[test]
    fn except_block_and_setjmp() {
        // The same with a call to setjmp, whose return longjmp can resume.
        let (exc, table) = (TEXT + 0x60, DATA + 0x20);
        let mut prog = program_with(
            &[
                (
                    TEXT,
                    cat(&[&seh_prologue(table), &call(TEXT + 21, SETJMP), b"\xc3"]),
                ),
                (exc, b"\xc3".to_vec()),
                (SETJMP, b"\x33\xc0\xc3".to_vec()),
                (TEXT + 0x7f, b"\xc3".to_vec()),
                (table, le(&[-1, (TEXT + 0x7f) as i64, exc as i64])),
            ],
            &[named(SETJMP, "__setjmp3")],
        );
        refused(
            &mut prog,
            TEXT,
            "has resume points that non-local jumps enter",
        );
    }

    #[test]
    fn catch_continuation() {
        let mut prog = cxx_prog(cat(&[b"\xb8", &le(&[(TEXT + 0x60) as i64]), b"\xc3"]));
        let code = emitted(&mut prog, Some(&hand_written(TEXT)), false).unwrap();
        assert_eq!(prog.functions[&TEXT].eh_resumes, [TEXT + 0x60]);
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
    }

    #[test]
    fn filter_of_another_function() {
        // Code shared with the filter of another function's scope table is shared as
        // any other: call OTHER; call HELPER; ret, and OTHER's filter is HELPER's ret.
        let (exc, table) = (TEXT + 0x60, DATA + 0x20);
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, OTHER), &call(TEXT + 5, HELPER), b"\xc3"]),
            ),
            (HELPER, b"\x90\xc3".to_vec()),
            (OTHER, cat(&[&seh_prologue(table), b"\xc3"])),
            (exc, b"\xc3".to_vec()),
            (TEXT + 0x7f, b"\xc3".to_vec()),
            (table, le(&[-1, (HELPER + 1) as i64, exc as i64])),
        ]);
        refused(
            &mut prog,
            HELPER,
            &format!("shares code with {:08x}", HELPER + 1),
        );
    }

    #[test]
    fn shared_code() {
        // call HELPER; call MID; ret: OTHER jumps into the middle of HELPER (nop; ret).
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (HELPER, b"\x90\xc3".to_vec()),
            (OTHER, jmp(OTHER, HELPER + 1)),
        ]);
        refused(&mut prog, HELPER, &format!("shares code with {OTHER:08x}"));
    }

    #[test]
    fn shared_with_unreachable() {
        // call HELPER; ret: OTHER, which only the metadata knows, jumps into the middle
        // of HELPER (nop; ret), as a C runtime function falls into the body of an entry
        // that nothing calls. Once something calls OTHER, its copy of the code runs.
        let code = vec![
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, b"\x90\xc3".to_vec()),
            (OTHER, jmp(OTHER, HELPER + 1)),
        ];
        let mut prog = program_with(&code, &[entry(OTHER)]);
        assert!(
            !emitted(&mut prog, Some(&hand_written(HELPER)), false)
                .unwrap()
                .contains("void ut_helper(rc::Cpu& c) {")
        );
        let mut prog = program_with(&code, &[entry(OTHER)]);
        prog.code_pointers.insert(OTHER);
        refused(&mut prog, HELPER, &format!("shares code with {OTHER:08x}"));
    }

    #[test]
    fn shared_with_stray_pointer() {
        // call HELPER; ret, and a dword of data that points into the middle of HELPER
        // (nop; ret), which the scan for code pointers takes for an entry, as 0x004c002c
        // in City_can_build_improvement: shared, unless the override says it is a
        // stray; a stray that the scan does not take from its code is refused.
        let code = vec![
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, b"\x90\xc3".to_vec()),
            (DATA + 0x20, le(&[(HELPER + 1) as i64])),
        ];
        refused(
            &mut program(&code),
            HELPER,
            &format!("shares code with {:08x}", HELPER + 1),
        );
        let stray = |a: u32| -> Overrides {
            [(
                HELPER,
                Override {
                    strays: vec![a as i64],
                    ..override_of(HELPER, "helper")
                },
            )]
            .into_iter()
            .collect()
        };
        assert!(
            !emitted(&mut program(&code), Some(&stray(HELPER + 1)), false)
                .unwrap()
                .contains("void ut_helper(rc::Cpu& c) {")
        );
        assert_err(
            emitted(&mut program(&code), Some(&stray(HELPER)), false),
            &format!("its stray {HELPER:08x} is no entry"),
        );
    }

    #[test]
    fn shared_with_hand_written() {
        // call HELPER; call OTHER; ret, and OTHER jumps into the middle of HELPER:
        // hand-written both, nothing of the code stays recompiled.
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (HELPER, b"\x90\xc3".to_vec()),
            (OTHER, jmp(OTHER, HELPER + 1)),
        ]);
        let ovs = with(
            hand_written(HELPER),
            [(OTHER, override_of(OTHER, "other"))].into_iter().collect(),
        );
        let code = emitted(&mut prog, Some(&ovs), false).unwrap();
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
        assert!(!code.contains("void ut_other(rc::Cpu& c) {"));
    }

    #[test]
    fn shared_past_noreturn() {
        // call HELPER; call OTHER; ret, and HELPER: call MID; nop, which falls into
        // OTHER (nop; ret): shared, unless MID never returns, as arena_alloc calls exit
        // before the next function.
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (
                HELPER,
                cat(&[
                    &call(HELPER, MID),
                    &vec![0x90u8; (OTHER - HELPER - 5) as usize],
                ]),
            ),
            (OTHER, b"\x90\xc3".to_vec()),
            (MID, b"\xc3".to_vec()),
        ]);
        refused(&mut prog, HELPER, &format!("shares code with {OTHER:08x}"));
        let exits: Overrides = [(
            MID,
            Override {
                recompiled: true,
                noreturn: true,
                ..override_of(MID, "exit")
            },
        )]
        .into_iter()
        .collect();
        let code = emitted(&mut prog, Some(&with(hand_written(HELPER), exits)), false).unwrap();
        assert!(code.contains("void ut_helper(rc::Cpu& c);\n"));
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
    }

    #[test]
    fn shared_into_past_noreturn() {
        // The same program with OTHER hand-written: HELPER's CFG runs on into it past
        // its call of MID, shared unless MID never returns, as error_message calls exit
        // before save_read_magic.
        let code = vec![
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (
                HELPER,
                cat(&[
                    &call(HELPER, MID),
                    &vec![0x90u8; (OTHER - HELPER - 5) as usize],
                ]),
            ),
            (OTHER, b"\x90\xc3".to_vec()),
            (MID, b"\xc3".to_vec()),
        ];
        refused(&mut program(&code), OTHER, &format!("shares code with {HELPER:08x}"));
        let exits: Overrides = [(
            MID,
            Override {
                recompiled: true,
                noreturn: true,
                ..override_of(MID, "exit")
            },
        )]
        .into_iter()
        .collect();
        let code = emitted(&mut program(&code), Some(&with(hand_written(OTHER), exits)), false).unwrap();
        assert!(code.contains("void ut_helper(rc::Cpu& c);\n"));
        assert!(!code.contains("void ut_helper(rc::Cpu& c) {"));
    }

    #[test]
    fn not_a_function() {
        let mut prog = program(&[(TEXT, b"\x90\xc3".to_vec())]);
        assert_err(
            emitted(&mut prog, Some(&hand_written(TEXT + 1)), false),
            &format!("override helper: {:08x} is not the entry", TEXT + 1),
        );
    }

    #[test]
    fn recompiled_keeps_body() {
        // call HELPER; ret, and HELPER: ret, which hand-written code calls.
        let code = emitted(
            &mut program(&helper_call()),
            Some(&recompiled(HELPER)),
            false,
        )
        .unwrap();
        assert!(code.contains(&format!("c.esp = esp; ut_{HELPER:08x}(c); RC_SYNC_IN;")));
        assert!(code.contains("void ut_helper(rc::Cpu& c);\n"));
        assert!(code.contains("void ut_helper(rc::Cpu& c) {"));
        assert!(code.contains(&format!(
            "void ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}"
        )));
        assert!(code.contains(&format!("{{0x{HELPER:08x}u, ut_helper}},")));
    }

    #[test]
    fn recompiled_refused() {
        // A recompiled function may share code, but it must return to its hand-written
        // caller, without flags.
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\x74\x00\xc3"])),
            (HELPER, b"\x39\xd8\xc3".to_vec()),
        ]);
        assert_err(
            emitted(&mut prog, Some(&recompiled(HELPER)), false),
            &format!(
                "recompiled helper: {HELPER:08x} returns a result in the flags, which a hand-written caller cannot handle"
            ),
        );
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, HELPER), b"\xc3"])),
            (HELPER, POP_RET.to_vec()),
        ]);
        assert_err(
            emitted(&mut prog, Some(&recompiled(HELPER)), false),
            &format!("recompiled helper: {HELPER:08x} does not always return"),
        );
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, HELPER), &call(TEXT + 5, OTHER), b"\xc3"]),
            ),
            (HELPER, b"\x90\xc3".to_vec()),
            (OTHER, jmp(OTHER, HELPER + 1)),
        ]);
        assert!(
            emitted(&mut prog, Some(&recompiled(HELPER)), false)
                .unwrap()
                .contains("void ut_helper(rc::Cpu& c) {")
        );
    }
}

mod overrides_list {
    use super::*;

    /// `text` with level = "faithful" in each table of a hand-written function that
    /// has no level, for the tests of the other keys.
    fn with_levels(text: &str) -> String {
        let mut parts: Vec<String> = vec![String::new()];
        for line in text.split_inclusive('\n') {
            if line.starts_with('[') {
                parts.push(String::new());
            }
            parts.last_mut().unwrap().push_str(line);
        }
        let mut out = parts[0].clone();
        for part in &parts[1..] {
            let (head, body) = part.split_once('\n').unwrap_or((part, ""));
            if !head.starts_with("[globals]")
                && !head.starts_with("[imports")
                && !body.contains("level =")
                && !body.contains("recompiled = true")
            {
                out.push_str(&format!("{head}\nlevel = \"faithful\"\n{body}"));
            } else {
                out.push_str(part);
            }
        }
        out
    }

    fn write_toml(text: &str) -> (TempDir, String) {
        let dir = TempDir::new();
        let path = dir.join("overrides.toml");
        std::fs::write(&path, text).unwrap();
        (dir, path)
    }

    fn load(text: &str) -> Res<Overrides> {
        let (_dir, path) = write_toml(&with_levels(text));
        overrides::load(&path)
    }

    fn load_raw(text: &str) -> Res<Overrides> {
        let (_dir, path) = write_toml(text);
        overrides::load(&path)
    }

    fn faithful(name: &str, entry: u32, returns: &str) -> Override {
        Override {
            level: "faithful".into(),
            ..Override::new(name, entry, returns)
        }
    }

    #[test]
    fn loads() {
        let text =
            "[strlen]\naddress = 0x401000\nargs = [\"string\"]\n[other]\naddress = 0x403000\n";
        let got = load(text).unwrap();
        assert_eq!(got.len(), 2);
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                args: vec!["string".into()],
                ..faithful("strlen", 0x401000, "eax")
            }
        );
        assert_eq!(
            got.get(&0x403000).unwrap(),
            &faithful("other", 0x403000, "eax")
        );
    }

    #[test]
    fn address() {
        for (text, error) in [
            ("[f]\n", r"\[f\] has address = None, not an address"),
            (
                "[f]\naddress = 0\n",
                r"\[f\] has address = 0, not an address",
            ),
            (
                "[f]\naddress = 0x100000000\n",
                "address = 4294967296, not an address",
            ),
            (
                "[f]\naddress = true\n",
                r"\[f\] has address = True, not an address",
            ),
            (
                "[f]\naddress = \"a\"\n",
                r"\[f\] has address = 'a', not an address",
            ),
        ] {
            assert_err(load(text), error);
        }
    }

    #[test]
    fn frame() {
        assert!(
            load("[f]\naddress = 0x401000\nframe = true\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .frame
        );
        assert_err(
            load("[f]\naddress = 0x401000\nframe = 1\n"),
            "frame = 1, not true or false",
        );
    }

    #[test]
    fn keeps() {
        let text = "[f]\naddress = 0x401000\nkeeps.frame = [[-4, 4]]\nkeeps.registers = [\"ch\"]\n";
        let got = load(text).unwrap();
        let ov = got.get(&0x401000).unwrap();
        assert_eq!(ov.keeps_frame, [(-4, 4)]);
        assert_eq!(ov.keeps_registers, ["ch"]);
        for (keeps, error) in [
            ("{ frame = [[-4, 0]] }", "keeps frame = .*, not a list of"),
            ("{ frame = [[-4]] }", "not a list of"),
            (
                "{ registers = [\"eax\"] }",
                "keeps registers = .*, not parts of ecx and edx",
            ),
            ("{ registers = [\"cx[0:3]\"] }", "not parts of ecx and edx"),
            ("{ stack = [] }", "not a table of frame and registers"),
            ("[]", "not a table of frame and registers"),
        ] {
            assert_err(
                load(&format!("[f]\naddress = 0x401000\nkeeps = {keeps}\n")),
                error,
            );
        }
        assert_err(
            load("[f]\naddress = 0x401000\nframe = true\nkeeps = { frame = [[-4, 4]] }\n"),
            "frame = true keeps all of it",
        );
    }

    #[test]
    fn stray() {
        assert_eq!(
            load("[f]\naddress = 0x401000\nstray = [0x401004]\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .strays,
            [0x401004]
        );
        for stray in ["{ a = [0x401004] }", "[true]", "[\"a\"]"] {
            assert_err(
                load(&format!("[f]\naddress = 0x401000\nstray = {stray}\n")),
                "not a list of addresses",
            );
        }
    }

    #[test]
    fn part_bits() {
        assert_eq!(registers::part_bits(0o5), 0xFFFF00FF);
    }

    #[test]
    fn precision() {
        assert_eq!(
            load("[f]\naddress = 0x401000\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .precision,
            [53]
        );
        let got =
            load("[f]\naddress = 0x401000\nreturns = \"st0\"\nprecision = [24, 64]\n").unwrap();
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                precision: vec![24, 64],
                ..faithful("f", 0x401000, "st0")
            }
        );
    }

    #[test]
    fn recompiled_functions() {
        let got = load("[_getptd]\naddress = 0x401000\nrecompiled = true\n").unwrap();
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                recompiled: true,
                ..Override::new("_getptd", 0x401000, "eax")
            }
        );
        assert!(
            load("[exit]\naddress = 0x401000\nrecompiled = true\nnoreturn = true\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .noreturn
        );
        // A hand-written one too.
        assert!(
            load("[exit]\naddress = 0x401000\nnoreturn = true\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .noreturn
        );
    }

    #[test]
    fn platform_exit_is_noreturn() {
        let got = load("[exit]\naddress = 0x401000\nplatform = true\nlevel = \"native\"\nnoreturn = true\n")
            .unwrap();
        let exit = got.get(&0x401000).unwrap();
        assert!(exit.platform && exit.noreturn);
    }

    #[test]
    fn needed_by() {
        use civ3_recomp::overrides::NeededBy;
        let needed = |spec: &str| -> Res<NeededBy> {
            Ok(load(&format!("[f]\naddress = 0x401000\n{spec}\n"))?.get(&0x401000).unwrap().needed_by.clone())
        };
        assert_eq!(needed("").unwrap(), NeededBy::Nothing);
        assert_eq!(
            needed("needed_by = { platform = \"the host's files\" }").unwrap(),
            NeededBy::Platform("the host's files".into())
        );
        assert_eq!(
            needed("needed_by = [\"g\", \"h\"]").unwrap(),
            NeededBy::Callers(vec!["g".into(), "h".into()])
        );
        for bad in [
            "needed_by = { platform = \" \" }",
            "needed_by = { platform = \"why\", also = 1 }",
            "needed_by = { callers = [\"g\"] }",
            "needed_by = []",
            "needed_by = [\"g\", 3]",
            "needed_by = \"g\"",
        ] {
            assert_err(needed(bad), "has needed_by = .*, not \\{ platform");
        }
        assert_err(needed("needed_by = [\"g\", \"g\"]"), "needed_by names g twice");
        // A platform function and one a dedicated test runs can have it; a
        // recompiled one can't.
        assert!(matches!(
            needed("platform = true\nneeded_by = { platform = \"why\" }").unwrap(),
            NeededBy::Platform(_)
        ));
        assert!(matches!(needed("test = \"dcl\"\nneeded_by = [\"g\"]").unwrap(), NeededBy::Callers(_)));
        assert_err(
            load_raw("[f]\naddress = 0x401000\nrecompiled = true\nneeded_by = [\"g\"]\n"),
            "unknown keys needed_by",
        );
    }

    #[test]
    fn dedicated() {
        // An override that a dedicated test of the tester's covers.
        let got = load("[f]\naddress = 0x401000\ntest = \"dcl\"\nframe = true\n").unwrap();
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                frame: true,
                test: "dcl".into(),
                ..faithful("f", 0x401000, "eax")
            }
        );
    }

    #[test]
    fn level() {
        // Every hand-written function has one; a recompiled one has none.
        assert_eq!(
            load_raw("[f]\naddress = 0x401000\nlevel = \"native\"\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .level,
            "native"
        );
        assert_eq!(
            load_raw("[f]\naddress = 0x401000\nrecompiled = true\n")
                .unwrap()
                .get(&0x401000)
                .unwrap()
                .level,
            ""
        );
        for (text, error) in [
            (
                "[f]\naddress = 1\n",
                r"\[f\] has no level, not one of faithful, readable, native",
            ),
            (
                "[f]\naddress = 1\nlevel = \"done\"\n",
                "level = 'done', not one of faithful",
            ),
            ("[f]\naddress = 1\ntest = \"dcl\"\n", "has no level"),
            (
                "[f]\naddress = 1\nrecompiled = true\nlevel = \"faithful\"\n",
                "unknown keys level",
            ),
        ] {
            assert_err(load_raw(text), error);
        }
    }

    #[test]
    fn untested() {
        // Why the tester has no world of a function yet, beside the args it will take.
        let ov = load_raw("[f]\naddress = 0x401000\nlevel = \"faithful\"\nargs = [\"int\"]\nuntested = \"no world yet\"\n").unwrap();
        assert_eq!(ov.get(&0x401000).unwrap().untested, "no world yet");
        assert_eq!(load_raw("[f]\naddress = 0x401000\nlevel = \"faithful\"\n").unwrap().get(&0x401000).unwrap().untested, "");
        for (text, error) in [
            ("[f]\naddress = 1\nlevel = \"faithful\"\nuntested = \"\"\n", "untested = '', not why"),
            ("[f]\naddress = 1\nlevel = \"faithful\"\nuntested = true\n", "untested = True, not why"),
            ("[f]\naddress = 1\nrecompiled = true\nuntested = \"x\"\n", "unknown keys untested"),
        ] {
            assert_err(load_raw(text), error);
        }
    }

    #[test]
    fn errors() {
        for (text, error) in [
            ("[00401000]\naddress = 1\n", "not a C identifier"),
            ("[f]\naddress = 1\nsize = 4\n", "unknown keys size"),
            ("[f]\naddress = 1\nreturns = \"st1\"\n", "returns 'st1'"),
            (
                "[f]\naddress = 1\nprecision = [32]\n",
                r"precision = \[32\], not a list",
            ),
            (
                "[f]\naddress = 1\nprecision = []\n",
                r"precision = \[\], not a list",
            ),
            (
                "[f]\naddress = 1\nprecision = [24, 24]\n",
                "not a list of distinct",
            ),
            (
                "[f]\naddress = 1\nrecompiled = 1\n",
                "recompiled = 1, not true or false",
            ),
            (
                "[f]\naddress = 1\nrecompiled = true\nargs = []\n",
                "unknown keys args",
            ),
            (
                "[f]\naddress = 1\ntest = \"dcl\"\nnoreturn = true\n",
                "unknown keys noreturn",
            ),
            (
                "[f]\naddress = 1\nrecompiled = true\nnoreturn = 1\n",
                "noreturn = 1, not true",
            ),
            (
                "[f]\naddress = 1\ntest = \"x\"\n",
                "test = 'x', not one of dcl",
            ),
            (
                "[f]\naddress = 1\ntest = \"dcl\"\nargs = []\n",
                "unknown keys args",
            ),
            (
                "[f]\naddress = 1\ndropped = true\nargs = []\n",
                "unknown keys args",
            ),
            (
                "[f]\naddress = 1\ndropped = 1\n",
                "has dropped = 1, not true or false",
            ),
            (
                "[f]\naddress = 1\n[g]\naddress = 1\n",
                r"\[g\] and \[f\] are both 00000001",
            ),
        ] {
            assert_err(load(text), error);
        }
    }

    // Addresses in the data page of image(), for names().
    fn globals_text() -> String {
        format!(
            "[globals]\nmode = {{ address = {:#x} }}\ntable = {{ address = {:#x}, size = 0x40 }}\n",
            DATA + 0x10,
            DATA + 0x30
        )
    }
    const IMPORTS: &str =
        "[imports]\nkernel32 = [\"TlsGetValue\"]\n\"USER32.dll\" = [\"MessageBoxA\"]\n";

    fn named_imports() -> Vec<Import> {
        vec![
            Import::new("KERNEL32.dll", "TlsGetValue", DATA + 0x800),
            Import::new("KERNEL32.dll", "TlsSetValue", DATA + 0x804),
            Import::new("USER32.dll", "MessageBoxA", DATA + 0x900),
        ]
    }

    fn names_of(text: &str, imports: Vec<Import>) -> Res<Names> {
        let mut img = image(&[]);
        img.imports = imports;
        let (_dir, path) = write_toml(text);
        overrides::names(&path, &img)
    }

    #[test]
    fn globals_set() {
        // The tester sets a function's globals; the tables are not functions.
        let text = format!(
            "{}{IMPORTS}[f]\naddress = 0x401000\nglobals = {{ mode = \"int32\" }}\n",
            globals_text()
        );
        let got = load(&text).unwrap();
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                globals: vec![("mode".into(), "int32".into())],
                ..faithful("f", 0x401000, "eax")
            }
        );
        let got =
            load("[f]\naddress = 0x401000\nthread = { 0x18 = \"pointer-or-null\" }\n").unwrap();
        assert_eq!(
            got.get(&0x401000).unwrap(),
            &Override {
                thread: vec![(0x18, "pointer-or-null".into())],
                ..faithful("f", 0x401000, "eax")
            }
        );
        // A dword in a global, after the global.
        let text = format!(
            "{}[f]\naddress = 0x401000\nglobals = {{ table = \"int32\", \"table+0x3c\" = \"pointer\" }}\n",
            globals_text()
        );
        assert_eq!(
            load(&text).unwrap().get(&0x401000).unwrap().globals,
            [
                ("table".to_string(), "int32".to_string()),
                ("table+0x3c".to_string(), "pointer".to_string())
            ]
        );
        for (field, error) in [
            ("table+0x3d", "past the end of table"),
            ("mode+4", "past the end of mode"),
            ("table+x", "not a global or <global>\\+<offset>"),
            ("other+4", "which \\[globals\\] does not list"),
        ] {
            assert_err(
                load(&format!(
                    "{}[f]\naddress = 0x401000\nglobals = {{ \"{field}\" = \"int32\" }}\n",
                    globals_text()
                )),
                error,
            );
        }
    }

    #[test]
    fn names_resolve() {
        let got = names_of(&format!("{}{IMPORTS}", globals_text()), named_imports()).unwrap();
        let globals: Vec<(&String, &u32)> = got.globals.iter().collect();
        assert_eq!(
            globals,
            [
                (&"mode".to_string(), &(DATA + 0x10)),
                (&"table".to_string(), &(DATA + 0x30))
            ]
        );
        assert_eq!(
            got.imports.get(&"TlsGetValue".to_string()).unwrap(),
            &("KERNEL32.dll".to_string(), DATA + 0x800)
        );
        assert_eq!(
            got.imports.get(&"MessageBoxA".to_string()).unwrap(),
            &("USER32.dll".to_string(), DATA + 0x900)
        );
        assert_eq!(got.imports.len(), 2);
        assert_eq!(got.sizes.get(&"table".to_string()), Some(&0x40));
        assert_eq!(got.sizes.len(), 1);
        assert!(got.entries.is_empty());
    }

    #[test]
    fn names_refused() {
        // An import that the image lacks is a mistake; so is a global outside the image's data.
        let cases: Vec<(String, Vec<Import>, String)> = vec![
            (
                IMPORTS.to_string(),
                named_imports()[..1].to_vec(),
                "import user32!MessageBoxA is not in the image's import table".into(),
            ),
            (
                "[imports]\nuser32 = [\"TlsGetValue\"]\n".to_string(),
                named_imports(),
                "import user32!TlsGetValue is not".into(),
            ),
            (
                format!("[globals]\ncode = {{ address = {TEXT:#x} }}\n"),
                vec![],
                format!("global code at {TEXT:08x} is not data"),
            ),
            (
                format!("[globals]\nfar = {{ address = {:#x} }}\n", DATA + 0x1000),
                vec![],
                "global far .* is not data".into(),
            ),
            (
                format!(
                    "[globals]\nlong = {{ address = {:#x}, size = 0x20 }}\n",
                    DATA + 0xff0
                ),
                vec![],
                "global long .* is not data".into(),
            ),
        ];
        for (text, imports, error) in cases {
            assert_err(names_of(&text, imports), &error);
        }
    }

    #[test]
    fn header_text() {
        let names = Names {
            globals: [("mode".to_string(), 0x9d24e4u32)].into_iter().collect(),
            imports: [(
                "TlsGetValue".to_string(),
                ("KERNEL32.dll".to_string(), 0x682108u32),
            )]
            .into_iter()
            .collect(),
            sizes: OrdMap::new(),
            entries: [("_lock".to_string(), 0x66cf25u32)].into_iter().collect(),
            tokens: Tokens { spins: vec![("f_tick".to_string(), 0x401000)], rounds: vec![("f_round".to_string(), 0x401010)] },
        };
        let text = header(&names, "test");
        assert!(text.contains("namespace civ3::spins {\nstruct Proven {\n\tstatic constexpr platform::timer::Spin f_tick{0x00401000u};\n};\n}"));
        assert!(text.contains("namespace civ3::rounds {\nstruct Proven {\n\tstatic constexpr platform::window::Round f_round{0x00401010u};\n};\n}"));
        assert!(text.contains("#include \"platform/window.h\""));
        assert!(text.contains(
            "namespace civ3::entries {\ninline constexpr uint32_t _lock = 0x0066cf25u;\n}"
        ));
        assert!(text.contains(
            "namespace civ3::globals {\ninline constexpr uint32_t mode = 0x009d24e4u;\n}"
        ));
        assert!(text.contains("namespace civ3::imports {\ninline constexpr uint32_t TlsGetValue = 0x00682108u; // KERNEL32.dll\n}"));
        // jgl.dll's are in its own namespace.
        let text = overrides::header_in(&names, "test", "jgl");
        assert!(text.contains(
            "namespace jgl::entries {\ninline constexpr uint32_t _lock = 0x0066cf25u;\n}"
        ));
        assert!(!text.contains("civ3::"));
        assert!(!text.contains("platform/timer.h") && !text.contains("spins"));
        assert!(!text.contains("platform/window.h") && !text.contains("rounds"));
    }

    #[test]
    fn names_of_two_modules() {
        // A name is one function's in both modules.
        let dir = TempDir::new();
        let ours = dir.join("ours.toml");
        let theirs = dir.join("theirs.toml");
        std::fs::write(&ours, "[blit]\naddress = 0x401000\nlevel = \"readable\"\n[fill]\naddress = 0x401010\nlevel = \"readable\"\n").unwrap();
        std::fs::write(&theirs, "[fill]\naddress = 0x402000\nlevel = \"readable\"\n").unwrap();
        let ovr = overrides::load(&ours).unwrap();
        assert_err(overrides::check_unique(&ours, &theirs, &ovr), "fill are names of");
        overrides::check_unique(&ours, &dir.join("none.toml"), &ovr).unwrap();
        std::fs::write(&theirs, "[copy]\naddress = 0x402000\nlevel = \"readable\"\n").unwrap();
        overrides::check_unique(&ours, &theirs, &ovr).unwrap();
    }

    #[test]
    fn sources_of_modules() {
        // Each module's folder of hand-written code, but for what APART names.
        let dir = TempDir::new();
        for f in ["civ3/a.cpp", "civ3/state/b.cpp", "jgl/c.cpp", "jgl/sprite/d.cpp", "jgl/e.h"] {
            let p = dir.join(f);
            std::fs::create_dir_all(std::path::Path::new(&p).parent().unwrap()).unwrap();
            std::fs::write(&p, "").unwrap();
        }
        let rel = |v: Vec<String>| -> Vec<String> {
            v.iter().map(|p| p.strip_prefix(dir.path()).unwrap().replace('\\', "/")).collect()
        };
        assert_eq!(rel(overrides::sources(dir.path())), ["/civ3/a.cpp"]);
        assert_eq!(rel(overrides::sources_of(dir.path(), "jgl")), ["/jgl/c.cpp", "/jgl/sprite/d.cpp"]);
    }

    #[test]
    fn names_errors() {
        let g = globals_text();
        let cases: Vec<(String, &str)> = vec![
            ("globals = 1\n".into(), r"\[globals\] is not a table"),
            ("imports = []\n".into(), r"\[imports\] is not a table"),
            (
                "[globals]\nmode = 0x9d24e4\n".into(),
                "global mode is not a C identifier with a table",
            ),
            (
                "[globals]\nmode = { address = 1, xbox = 2 }\n".into(),
                "global mode has unknown keys xbox",
            ),
            (
                "[globals]\nmode = { size = 4 }\n".into(),
                "global mode has no address",
            ),
            (
                "[globals]\nmode = { address = -1 }\n".into(),
                "global mode has address = -1, not an address",
            ),
            (
                "[globals]\nmode = { address = 0 }\n".into(),
                "global mode has address = 0, not an address",
            ),
            (
                "[globals]\nmode = { address = 0x100000000 }\n".into(),
                "has address = 4294967296, not an address",
            ),
            (
                "[globals]\nmode = { address = true }\n".into(),
                "global mode has address = True, not an address",
            ),
            (
                "[globals]\nmode = { address = 1, size = 0 }\n".into(),
                "global mode has size = 0, not a size",
            ),
            (
                "[globals]\nmode = { address = \"a\" }\n".into(),
                "global mode has address = 'a', not an address",
            ),
            (
                "[globals]\n\"a-b\" = { address = 1 }\n".into(),
                "global a-b is not a C identifier",
            ),
            (
                "[imports]\nkernel32 = \"TlsGetValue\"\n".into(),
                "imports from kernel32 are not a list",
            ),
            (
                "[imports]\nkernel32 = [\"Tls-GetValue\"]\n".into(),
                "import kernel32!Tls-GetValue is not a C",
            ),
            (
                "[imports]\nkernel32 = [\"Sleep\"]\nuser32 = [\"Sleep\"]\n".into(),
                "import Sleep is listed twice",
            ),
            (
                "[f]\naddress = 1\nglobals = { mode = \"int32\" }\n".into(),
                r"\[f\] sets global mode, which \[globals\] does not list",
            ),
            (
                format!("{g}[f]\naddress = 1\nglobals = [\"mode\"]\n"),
                "not a table of kinds",
            ),
            (
                format!("{g}[f]\naddress = 1\nglobals = {{ mode = 1 }}\n"),
                "not a table of kinds",
            ),
            (
                "[f]\naddress = 1\nrecompiled = true\nglobals = {}\n".into(),
                "unknown keys globals",
            ),
            (
                "[f]\naddress = 1\nthread = { 0x18 = 1 }\n".into(),
                "has thread = .*, not a table of kinds",
            ),
            (
                "[f]\naddress = 1\nthread = { x = \"int32\" }\n".into(),
                "sets thread field 'x', not a byte",
            ),
            (
                "[f]\naddress = 1\nrecompiled = true\nthread = {}\n".into(),
                "unknown keys thread",
            ),
            (
                "[globals]\na = { address = 0x100 }\nb = { address = 0x100 }\n".into(),
                "globals a .* and b .* overlap",
            ),
            (
                "[globals]\na = { address = 0x100, size = 8 }\nb = { address = 0x104 }\n".into(),
                "globals a .* and b .* overlap",
            ),
            (
                "[globals]\na = { address = 0x100, size = 8, container = true }\nb = { address = 0x106 }\n".into(),
                "globals a .* and b .* overlap",
            ),
            (
                "[globals]\na = { address = 0x100, size = 8, container = 1 }\n".into(),
                "global a has container = 1, not true",
            ),
            (
                "[globals]\na = { address = 0x100 }\nb = { address = 0x100, alias = { of = \"a\" } }\n".into(),
                "global b has alias = .*, not",
            ),
            (
                "[globals]\na = { address = 0x104 }\nb = { address = 0x100, alias = { of = \"a\", why = \"x\" } }\n".into(),
                "global b is an alias of a, which is at another address",
            ),
            (
                "[globals]\nb = { address = 0x100, alias = { of = \"a\", why = \"x\" } }\n".into(),
                "global b is an alias of a, which \\[globals\\] does not list",
            ),
        ];
        for (text, error) in cases {
            assert_err(load(&text), error);
        }
    }

    /// A container that gives its layout ties each global it holds to the
    /// field its name gives, which the generated checks then test.
    #[test]
    fn globals_tie_to_layout_fields() {
        let ties = |text: &str| {
            let (_dir, path) = write_toml(&with_levels(text));
            overrides::ties(&path)
        };
        let text = "[globals]\n\
                    t = { address = 0x100, size = 0x10, container = { type = \"civ3::TLayout\", header = \"t.h\", prefix = \"t_\" } }\n\
                    t_count = { address = 0x104 }\n\
                    u = { address = 0x200, size = 8, container = true }\n\
                    u_first = { address = 0x200 }\n";
        let (tied, headers) = ties(text).unwrap();
        assert_eq!(headers, vec!["t.h".to_string()]);
        assert_eq!(tied.len(), 1);
        assert_eq!((tied[0].field.as_str(), tied[0].offset, tied[0].size), ("count", 4, 4));
        let header = overrides::ties_header(&tied, &headers, "test");
        assert!(header.contains("static_assert(offsetof(civ3::TLayout, count) == 0x4"));
        assert!(header.contains("static_assert(sizeof(std::declval<civ3::TLayout&>().count) == 0x4"));
        assert_err(
            ties("[globals]\nt = { address = 0x100, size = 0x10, container = { type = \"T\", header = \"t.h\", prefix = \"t_\" } }\ncount = { address = 0x104 }\n"),
            "global count is in t, whose parts' names start with 't_'",
        );
        assert_err(
            load("[globals]\nt = { address = 0x100, size = 0x10, container = { type = \"T\" } }\n"),
            "global t has container = .*, not true or",
        );
    }

    /// Globals overlap only as a container's parts or as a marked alias.
    #[test]
    fn globals_overlap_allowed() {
        let text = "[globals]\n\
                    t = { address = 0x100, size = 0x10, container = true }\n\
                    t_first = { address = 0x100 }\n\
                    t_last = { address = 0x10c }\n\
                    v = { address = 0x200 }\n\
                    w = { address = 0x200, alias = { of = \"v\", why = \"folded\" } }\n";
        load(text).unwrap();
    }
}

/// Decorated imports keep their exact export names and
/// usable C++ aliases.
mod import_aliases {
    use super::*;

    fn resolve(dll: &str, name: &str, text: &str) -> Res<Names> {
        let mut img = image(&[]);
        img.imports = vec![Import::new(dll, name, DATA)];
        let dir = TempDir::new();
        let path = dir.join("overrides.toml");
        std::fs::write(&path, text).unwrap();
        overrides::names(&path, &img)
    }

    const ALIAS: &str = "[imports]\nbinkw32 = [{ name = \"_BinkOpen@8\", as = \"BinkOpen\" }]\n";

    fn imports_from(text: &str) -> Res<Vec<(String, (String, String))>> {
        Ok(imports_of("test", &parse_table(text).unwrap())?
            .iter()
            .map(|(k, v)| (k.clone(), v.clone()))
            .collect())
    }

    #[test]
    fn resolves_decorated_export() {
        let resolved = resolve("BINKW32.dll", "_BinkOpen@8", ALIAS).unwrap();
        assert_eq!(
            resolved.imports.get(&"BinkOpen".to_string()).unwrap(),
            &("BINKW32.dll".to_string(), DATA)
        );
        let text = header(&resolved, "alias test");
        assert!(text.contains("uint32_t BinkOpen ="));
        assert!(!text.contains("uint32_t _BinkOpen@8"));
    }

    #[test]
    fn mixed_names() {
        let got = imports_from("[imports]\n\"USER32.dll\" = [\"ShowCursor\"]\nbinkw32 = [{ name = \"_BinkOpen@8\", as = \"BinkOpen\" }]\n").unwrap();
        assert_eq!(
            got,
            [
                (
                    "ShowCursor".to_string(),
                    ("user32".to_string(), "ShowCursor".to_string())
                ),
                (
                    "BinkOpen".to_string(),
                    ("binkw32".to_string(), "_BinkOpen@8".to_string())
                )
            ]
        );
    }

    #[test]
    fn checks_export_not_alias() {
        assert_err(
            resolve("binkw32.dll", "BinkOpen", ALIAS),
            "_BinkOpen@8 is not in the image",
        );
    }

    #[test]
    fn rejects_bad_and_duplicate_aliases() {
        for entry in [
            "{ name = \"_BinkOpen@8\" }",
            "{ name = \"\", as = \"BinkOpen\" }",
            "{ name = \"_BinkOpen@8\", as = \"bad-alias\" }",
            "{ name = 3, as = \"BinkOpen\" }",
        ] {
            assert!(
                imports_from(&format!("[imports]\nbinkw32 = [{entry}]\n")).is_err(),
                "{entry}"
            );
        }
        assert_err(
            imports_from(
                "[imports]\na = [\"BinkOpen\"]\nb = [{ name = \"_BinkOpen@8\", as = \"BinkOpen\" }]\n",
            ),
            "BinkOpen is listed twice",
        );
    }
}

fn no_outside() -> FxSet<u32> {
    FxSet::default()
}

fn entries_of(items: &[(&str, u32)]) -> OrdMap<String, u32> {
    items.iter().map(|(n, va)| (n.to_string(), *va)).collect()
}

fn found_of(items: &[(u32, &str)]) -> FxMap<u32, String> {
    items.iter().map(|(va, n)| (*va, n.to_string())).collect()
}

mod report_areas {
    use super::*;

    #[test]
    fn library() {
        // The library is what its entry reaches, by calls and the code addresses it
        // takes, short of the C runtime; game code that calls into it past the entry shows.
        let (lib, inner, callback, leaked, crt) = (
            TEXT + 0x100,
            TEXT + 0x120,
            TEXT + 0x140,
            TEXT + 0x160,
            TEXT + 0x200,
        );
        let mut prog = program(&[
            (
                TEXT,
                cat(&[&call(TEXT, lib), &call(TEXT + 5, leaked), b"\xc3"]),
            ),
            (
                lib,
                cat(&[
                    &call(lib, inner),
                    b"\x68",
                    &le(&[callback as i64]),
                    b"\x58\xc3",
                ]),
            ),
            (
                inner,
                cat(&[&call(inner, crt), &call(inner + 5, leaked), b"\xc3"]),
            ),
            (callback, b"\xc3".to_vec()),
            (leaked, b"\xc3".to_vec()),
            (crt, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let table = |addr: u32| {
            parse_table(&format!(
                "crt = [{crt}, {}]\n[libraries.x]\ntitle = \"X\"\naddresses = [{addr}]\n",
                crt + 0x100
            ))
            .unwrap()
        };
        let got = libraries(&prog, &table(lib), &OrdMap::new()).unwrap();
        assert_eq!(got.len(), 1);
        assert_eq!(got[0].functions, set_of(&[lib, inner, callback, leaked]));
        assert_eq!(got[0].leaks.len(), 1);
        assert_eq!(got[0].leaks[&leaked], set_of(&[TEXT]));
        assert_err(
            libraries(&prog, &table(lib + 0x23), &OrdMap::new()),
            "library x has entries 00404123, which are not functions",
        );
    }

    #[test]
    fn dominators_of_a_join() {
        // 0 -> 1 -> 3, 0 -> 2 -> 3, 3 -> 4: 3 joins two paths.
        let g: FxMap<i64, FxSet<i64>> = [
            (0, set_of(&[1, 2])),
            (1, set_of(&[3])),
            (2, set_of(&[3])),
            (3, set_of(&[4])),
        ]
        .into_iter()
        .collect();
        let got = dominators(&g, 0);
        let want: FxMap<i64, i64> = [(0, 0), (1, 0), (2, 0), (3, 0), (4, 3)]
            .into_iter()
            .collect();
        assert_eq!(got, want);
    }

    #[test]
    fn subsystems_of_seeds() {
        // main calls a and c; a calls b and d; b calls e; c calls d; the vtable at slot
        // holds v, which calls f. A function is the nearest seed's that is on every path
        // to it: e is b's subsystem's, not a's, and d, which c reaches too, is none's.
        let [a, b, c, d, e, v, f] = [0u32, 1, 2, 3, 4, 5, 6].map(|k| TEXT + 0x100 + 0x20 * k);
        let slot = DATA + 0x200;
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, a), &call(TEXT + 5, c), b"\xc3"])),
            (a, cat(&[&call(a, b), &call(a + 5, d), b"\xc3"])),
            (b, cat(&[&call(b, e), b"\xc3"])),
            (c, cat(&[&call(c, d), b"\xc3"])),
            (d, b"\xc3".to_vec()),
            (e, b"\xc3".to_vec()),
            (v, cat(&[&call(v, f), b"\xc3"])),
            (f, b"\xc3".to_vec()),
            (slot, le(&[v as i64])),
        ]);
        prog.discover().unwrap();
        let one = "[subsystems.one]\ntitle = \"One\"\nentries = [\"f_a*\"]\n";
        let two = format!("[subsystems.two]\ntitle = \"Two\"\naddresses = [{b}]\n");
        let three = format!("[subsystems.three]\ntitle = \"Three\"\nvtables = [[{slot}, 1]]\n");
        let none = FxSet::default();
        let f_a = entries_of(&[("f_a", a)]);
        let table = parse_table(&format!("{one}{two}{three}")).unwrap();
        let (subs, found) = subsystems(&prog, &table, &f_a, &no_outside(), &none).unwrap();
        let seeds: Vec<(&str, FxSet<u32>)> = subs
            .iter()
            .map(|s| (s.name.as_str(), s.seeds.clone()))
            .collect();
        assert_eq!(
            seeds,
            [
                ("one", set_of(&[a])),
                ("two", set_of(&[b])),
                ("three", set_of(&[v]))
            ]
        );
        assert_eq!(
            found,
            found_of(&[
                (a, "one"),
                (b, "two"),
                (e, "two"),
                (v, "three"),
                (f, "three")
            ])
        );
        // What is outside, as the C runtime, is no subsystem's.
        assert_eq!(
            subsystems(&prog, &table, &f_a, &set_of(&[e, f]), &none)
                .unwrap()
                .1,
            found_of(&[(a, "one"), (b, "two"), (v, "three")])
        );
        // A seed that two subsystems list is neither's: b is a's then.
        let table = parse_table(&format!("[subsystems.one]\ntitle = \"One\"\nentries = [\"f_a*\"]\naddresses = [{b}]\n{two}{three}")).unwrap();
        assert_eq!(
            subsystems(&prog, &table, &f_a, &no_outside(), &none)
                .unwrap()
                .1,
            found_of(&[
                (a, "one"),
                (b, "one"),
                (e, "one"),
                (v, "three"),
                (f, "three")
            ])
        );
        // But one that a subsystem names, rather than matches by a pattern, is that
        // one's: b is two's again.
        let f_ab = entries_of(&[("f_a", a), ("f_b", b)]);
        let one_star = "[subsystems.one]\ntitle = \"One\"\nentries = [\"f_*\"]\n";
        let two_named = "[subsystems.two]\ntitle = \"Two\"\nentries = [\"f_b\"]\n";
        let table = parse_table(&format!("{one_star}{two_named}{three}")).unwrap();
        assert_eq!(
            subsystems(&prog, &table, &f_ab, &no_outside(), &none)
                .unwrap()
                .1,
            found_of(&[
                (a, "one"),
                (b, "two"),
                (e, "two"),
                (v, "three"),
                (f, "three")
            ])
        );
        // Or another's address, and outside it is still no subsystem's.
        let three_also = format!(
            "[subsystems.three]\ntitle = \"Three\"\nvtables = [[{slot}, 1]]\naddresses = [{b}]\n"
        );
        let table = parse_table(&format!("{one_star}{two_named}{three_also}")).unwrap();
        assert_eq!(
            subsystems(&prog, &table, &f_ab, &no_outside(), &none)
                .unwrap()
                .1,
            found_of(&[
                (a, "one"),
                (b, "two"),
                (e, "two"),
                (v, "three"),
                (f, "three")
            ])
        );
        assert_eq!(
            subsystems(&prog, &table, &f_ab, &set_of(&[b, e]), &none)
                .unwrap()
                .1,
            found_of(&[(a, "one"), (v, "three"), (f, "three")])
        );
        // One that two subsystems name is neither's.
        let three_named = "[subsystems.three]\ntitle = \"Three\"\nentries = [\"f_b\"]\n";
        let table = parse_table(&format!("{one_star}{two_named}{three_named}")).unwrap();
        assert_eq!(
            subsystems(&prog, &table, &f_ab, &no_outside(), &none)
                .unwrap()
                .1,
            found_of(&[(a, "one"), (b, "one"), (e, "one")])
        );
        let bad = |text: &str, entries: &OrdMap<String, u32>| {
            subsystems(
                &prog,
                &parse_table(text).unwrap(),
                entries,
                &no_outside(),
                &none,
            )
            .map(|r| r.1)
        };
        assert_err(
            bad(
                "[subsystems.one]\ntitle = \"One\"\nentries = [\"g_*\"]\n",
                &f_a,
            ),
            "subsystem one's entry g_\\* is no function",
        );
        assert_err(
            bad(
                &format!(
                    "[subsystems.one]\ntitle = \"One\"\naddresses = [{}]\n",
                    TEXT + 0x123
                ),
                &OrdMap::new(),
            ),
            "subsystem one has 00404123, which is not a function",
        );
        assert_err(
            bad(
                &format!("[subsystems.one]\ntitle = \"One\"\nvtables = [[{slot}, 2]]\n"),
                &OrdMap::new(),
            ),
            "vtable 00405200 has 00000000 in slot 0x4",
        );
    }

    #[test]
    fn parts_by_code() {
        // Parts, as jgl.dll's: each function is the part's whose runs hold its
        // entry, whatever calls it, and every function is in one.
        let [a, b, c] = [0u32, 1, 2].map(|k| TEXT + 0x100 + 0x20 * k);
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, a), &call(TEXT + 5, c), b"\xc3"])),
            (a, cat(&[&call(a, b), b"\xc3"])),
            (b, b"\xc3".to_vec()),
            (c, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let none = FxSet::default();
        let table = |one: &str, two: &str| {
            parse_table(&format!(
                "module = \"jgl.dll\"\n[subsystems.one]\ntitle = \"One\"\ncode = {one}\nrest = [1]\n\
                 [subsystems.two]\ntitle = \"Two\"\ncode = {two}\nrest = [2]\n"
            ))
            .unwrap()
        };
        let both = table(&format!("[[{TEXT}, {b}], [{c}, {}]]", c + 1), &format!("[[{b}, {c}]]"));
        assert!(subsystems_by_code(&both));
        let (subs, found) = parts(&prog, &both, &none).unwrap();
        let names: Vec<&str> = subs.iter().map(|s| s.name.as_str()).collect();
        assert_eq!(names, ["one", "two"]);
        assert_eq!(
            found,
            found_of(&[(TEXT, "one"), (a, "one"), (b, "two"), (c, "one")])
        );
        // A stray is in none.
        let (_, found) = parts(&prog, &both, &set_of(&[c])).unwrap();
        assert_eq!(found, found_of(&[(TEXT, "one"), (a, "one"), (b, "two")]));
        assert_err(
            parts(&prog, &table(&format!("[[{TEXT}, {b}]]"), &format!("[[{b}, {c}]]")), &none),
            &format!("jgl-areas.toml: functions {c:08x} are in no subsystem's code"),
        );
        assert_err(
            parts(&prog, &table(&format!("[[{TEXT}, {}]]", c + 1), &format!("[[{b}, {c}]]")), &none),
            &format!("subsystem two's code \\[{b:#010x}, {c:#010x}\\) overlaps one's"),
        );
        assert_err(
            parts(&prog, &table(&format!("[[{b}, {a}]]"), &format!("[[{b}, {c}]]")), &none),
            "subsystem one's code has",
        );
        // Seeds and code don't mix: those are subsystems by dominance.
        let mixed = parse_table(&format!(
            "[subsystems.one]\ntitle = \"One\"\ncode = [[{TEXT}, {}]]\naddresses = [{a}]\nrest = [1]\n",
            c + 1
        ))
        .unwrap();
        assert!(subsystems_by_code(&mixed));
        assert_err(parts(&prog, &mixed, &none), "subsystem one has `addresses`");
        let seeded = parse_table(&format!(
            "[subsystems.one]\ntitle = \"One\"\naddresses = [{a}]\nrest = [1]\n"
        ))
        .unwrap();
        assert!(!subsystems_by_code(&seeded));
    }

    #[test]
    fn modules() {
        use civ3_recomp::module::{EXE, JGL, Module};
        assert_eq!(Module::of("game/Conquests/civ3conquests.EXE").unwrap(), &EXE);
        assert_eq!(Module::of("jgl.dll").unwrap(), &JGL);
        assert_err(Module::of("sound.dll"), "sound.dll is none of the modules");
        assert_eq!(Module::of_areas(&parse_table("crt = [1, 2]\n").unwrap()).unwrap(), &EXE);
        assert_eq!(Module::of_areas(&parse_table("module = \"jgl.dll\"\n").unwrap()).unwrap(), &JGL);
        assert_err(Module::of_areas(&parse_table("module = 3\n").unwrap()), "`module` is");
        // Each one's areas file says it is that module's.
        for m in civ3_recomp::module::MODULES {
            civ3_recomp::libraries::load_areas_of(m).unwrap();
        }
    }

    #[test]
    fn folders_of_jgl() {
        // jgl.dll's hand-written functions are its own code's, in any folder.
        use civ3_recomp::module::JGL;
        let src = TempDir::new();
        std::fs::create_dir_all(src.join("sprite")).unwrap();
        std::fs::write(
            src.join("sprite/a.cpp"),
            "JGL_CDECL(blit) {\n}\nCIV3_CDECL(strlen) {\n}\n",
        )
        .unwrap();
        let got = civ3_recomp::report::folders_of(src.path(), &JGL).unwrap();
        assert_eq!(got.len(), 1);
        assert_eq!(got["blit"], "jgl");
    }

    #[test]
    fn folders_of_code() {
        let src = TempDir::new();
        std::fs::create_dir_all(src.join("crt")).unwrap();
        std::fs::write(
            src.join("crt/a.cpp"),
            "CIV3_HAND_WRITTEN(_getptd);\nCIV3_CDECL(strlen) {\n}\nCIV3_THISCALL(f, 1) {\n}\n",
        )
        .unwrap();
        let got = folders(src.path()).unwrap();
        assert_eq!(got.len(), 2);
        assert_eq!(got["strlen"], "C runtime");
        assert_eq!(got["f"], "C runtime");
        std::fs::create_dir_all(src.join("misc")).unwrap();
        std::fs::write(src.join("misc/b.cpp"), "CIV3_REGISTERS(g) {\n}\n").unwrap();
        assert_err(folders(src.path()), "g is in civ3/misc, which has no area");
    }

    #[test]
    fn needed_by_of_crt() {
        use civ3_recomp::module::{EXE, JGL, Module};
        use civ3_recomp::overrides::NeededBy;
        use civ3_recomp::report::{check_needed_by, definitions_of};
        let src = TempDir::new();
        for dir in ["crt", "game"] {
            std::fs::create_dir_all(src.join(dir)).unwrap();
        }
        let files = [
            ("crt/heap.cpp", "#include \"platform/heap.h\"\nCIV3_CDECL(malloc) {\n}\n"),
            ("crt/qsort.cpp", "CIV3_REGISTERS(qsort) {\n}\n"),
            ("game/sort.cpp", "CIV3_HAND_WRITTEN(qsort);\nCIV3_CDECL(sort_cities) {\n}\n"),
            ("game/other.cpp", "// qsort\nCIV3_CDECL(other) {\n}\n"),
        ];
        for (name, text) in files {
            std::fs::write(src.join(name), text).unwrap();
        }
        const MALLOC: u32 = 0x401000;
        const QSORT: u32 = 0x402000;
        const SORT: u32 = 0x403000;
        const OTHER: u32 = 0x404000;
        const HELPER: u32 = 0x405000;
        let base = |qsort: NeededBy| -> Overrides {
            let hand = |name: &str, va: u32, needed_by: NeededBy| Override {
                level: "readable".into(),
                needed_by,
                ..Override::new(name, va, "eax")
            };
            [
                hand("malloc", MALLOC, NeededBy::Platform("the platform's heap".into())),
                hand("qsort", QSORT, qsort),
                hand("sort_cities", SORT, NeededBy::Nothing),
                hand("other", OTHER, NeededBy::Nothing),
                Override { recompiled: true, ..Override::new("helper", HELPER, "eax") },
            ]
            .into_iter()
            .map(|ov| (ov.entry, ov))
            .collect()
        };
        let callers = |names: &[&str]| NeededBy::Callers(names.iter().map(|n| n.to_string()).collect());
        // The originals of sort_cities and the recompiled helper call qsort;
        // other takes its address.
        let refs = |va: u32| if va == QSORT { vec![SORT, HELPER, OTHER] } else { vec![] };
        let check = |ovr: &Overrides, module: &Module, refs: &dyn Fn(u32) -> Vec<u32>| {
            let defs = definitions_of(src.path(), module).unwrap();
            check_needed_by("overrides.toml", src.path(), module, ovr, &defs, refs)
        };
        check(&base(callers(&["sort_cities"])), &EXE, &refs).unwrap();
        assert_err(
            check(&base(NeededBy::Nothing), &EXE, &refs),
            r"\[qsort\] is defined in civ3/crt/qsort.cpp, the C runtime's, but has no needed_by",
        );
        assert_err(
            check(&base(callers(&["nobody"])), &EXE, &refs),
            "names nobody, which overrides.toml doesn't list",
        );
        assert_err(
            check(&base(callers(&["helper"])), &EXE, &refs),
            "names helper, which is recompiled, not hand-written",
        );
        assert_err(
            check(&base(callers(&["sort_cities"])), &EXE, &|_| vec![]),
            "names sort_cities, whose original neither calls it nor takes its address",
        );
        // other's original takes qsort's address, but its own code doesn't name
        // it: a comment isn't a use.
        assert_err(
            check(&base(callers(&["other"])), &EXE, &refs),
            "names other, but civ3/game/other.cpp, which defines it, doesn't name qsort",
        );
        assert_err(
            check(&base(NeededBy::Platform("the host's sort".into())), &EXE, &refs),
            r"\[qsort\] is needed by the platform, but civ3/crt/qsort.cpp, which defines it, includes none",
        );
        let mut outside = base(callers(&["sort_cities"]));
        outside.get_mut(&SORT).unwrap().needed_by = NeededBy::Platform("why".into());
        assert_err(
            check(&outside, &EXE, &refs),
            r"\[sort_cities\] has needed_by, which means nothing outside the C runtime's code \(civ3/crt/\)",
        );
        // jgl.dll's C runtime is one file.
        std::fs::write(src.join("crt.cpp"), "JGL_CDECL(crt_free) {\n}\n").unwrap();
        std::fs::write(src.join("crt_list.cpp"), "JGL_CDECL(crt_list) {\n}\n").unwrap();
        let jgl: Overrides = ["crt_free", "crt_list"]
            .iter()
            .zip([MALLOC, QSORT])
            .map(|(n, va)| (va, Override { level: "native".into(), ..Override::new(n, va, "eax") }))
            .collect();
        assert_err(
            check(&jgl, &JGL, &refs),
            r"^overrides.toml:\n  \[crt_free\] is defined in jgl/crt.cpp, the C runtime's, but has no needed_by[^\n]*$",
        );
    }

    #[test]
    fn tracking_of_rows() {
        let rows = "[shared]\ndone = true\n[none]\nrest = [7]\n";
        let table = |sub: &str| parse_table(&format!("[subsystems.one]\n{sub}{rows}")).unwrap();
        let got = tracking(&table("rest = [3, 5]\n"), &["shared", "none"]).unwrap();
        let got: Vec<(&str, &Tracking)> = got.iter().map(|(k, v)| (k.as_str(), v)).collect();
        assert_eq!(
            got,
            [
                ("one", &Tracking::Rest(vec![3, 5])),
                ("shared", &Tracking::Done),
                ("none", &Tracking::Rest(vec![7]))
            ]
        );
        let rows_of = |sub: &str| tracking(&table(sub), &["shared", "none"]);
        assert_err(
            rows_of("done = true\nrest = [3]\n"),
            "subsystem one has both `done` and `rest`",
        );
        assert_err(
            rows_of(""),
            "subsystem one has neither `done = true` nor `rest`",
        );
        assert_err(
            rows_of("done = false\n"),
            "subsystem one's `done` is not `true`",
        );
        assert_err(
            rows_of("rest = []\n"),
            "subsystem one's `rest` is not a list",
        );
        assert_err(
            rows_of("rest = [\"#3\"]\n"),
            "subsystem one's `rest` holds something",
        );
        assert_err(
            tracking(&table("done = true\n"), &["shared", "none", "other"]),
            "\\[other\\] is missing",
        );
    }

    #[test]
    fn reached_in_the_hand_written_build() {
        // The entry point calls a, which calls b and takes c's address; data holds the
        // hand-written h, whose original code calls d and e; d calls g; e, which the
        // hand-written code names, calls f. What only h's original code reaches is
        // not reached through it.
        let [a, b, c, h, d, e, f, g] = [0u32, 1, 2, 3, 4, 5, 6, 7].map(|k| TEXT + 0x100 + 0x20 * k);
        let slot = DATA + 0x200;
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, a), b"\xc3"])),
            (a, cat(&[&call(a, b), b"\x68", &le(&[c as i64]), b"\xc3"])),
            (b, b"\xc3".to_vec()),
            (c, b"\xc3".to_vec()),
            (h, cat(&[&call(h, d), &call(h + 5, e), b"\xc3"])),
            (d, cat(&[&call(d, g), b"\xc3"])),
            (e, cat(&[&call(e, f), b"\xc3"])),
            (f, b"\xc3".to_vec()),
            (g, b"\xc3".to_vec()),
            (slot, le(&[h as i64])),
        ]);
        prog.discover().unwrap();
        let kept: FxSet<u32> = prog.functions.keys().copied().collect();
        assert_eq!(kept, set_of(&[TEXT, a, b, c, h, d, e, f, g]));
        let mut roots = stored(&prog);
        roots.extend([TEXT, e]);
        let got = reached(&prog, &kept, &set_of(&[h]), &roots);
        assert_eq!(got, set_of(&[TEXT, a, b, c, h, e, f]));
    }

    #[test]
    fn entries_the_sources_name() {
        let src = TempDir::new();
        let ovr_path = src.join("overrides.toml");
        let [e, g, k, x] = [0x401000, 0x401010, 0x401020, 0x401030];
        std::fs::write(
            &ovr_path,
            format!(
                "[f_e]\naddress = {e:#x}\nrecompiled = true\n[f_g]\naddress = {g:#x}\nrecompiled = true\n\
                 [f_k]\naddress = {k:#x}\nrecompiled = true\n[f_x]\naddress = {x:#x}\nrecompiled = true\n"
            ),
        )
        .unwrap();
        let ovr = overrides::load(&ovr_path).unwrap();
        std::fs::create_dir_all(src.join("game")).unwrap();
        std::fs::write(
            src.join("game/a.cpp"),
            "civ3::call(c, civ3_f_e, {});\ncall(c, entries::f_k);\nmy_civ3_f_x; civ3_f_xy;\n",
        )
        .unwrap();
        std::fs::write(src.join("game/b.h"), "CIV3_RECOMPILED(f_g);\n").unwrap();
        assert_eq!(named_entries(src.path(), &ovr).unwrap(), set_of(&[e, g, k]));
    }
}

mod held_waivers {
    use super::*;

    #[test]
    fn runs_of_the_data() {
        // A waiver by where data holds a library's functions: its runs, and which of
        // them hold a function that only data holds, every slot of it in one.
        let w = parse_table("held = [[0x100, 0x200], [0x300, 0x400]]\nwhy = \"w\"\n").unwrap();
        let runs = held_waiver(&toml::Value::Table(w)).unwrap();
        assert_eq!(runs, vec![(0x100, 0x200), (0x300, 0x400)]);
        assert_eq!(held_by(&runs, true, &[0x104, 0x1fc]), Some(vec![0]));
        assert_eq!(held_by(&runs, true, &[0x104, 0x304]), Some(vec![0, 1]));
        // A slot outside them, none, or a reached recompiled caller: no waiver.
        assert_eq!(held_by(&runs, true, &[0x104, 0x200]), None);
        assert_eq!(held_by(&runs, true, &[]), None);
        assert_eq!(held_by(&runs, false, &[0x104]), None);
        // A waiver by address is none of these.
        let at = parse_table("at = [0x100]\nwhy = \"w\"\n").unwrap();
        assert_eq!(held_waiver(&toml::Value::Table(at)), None);
    }
}

mod dropped_libraries {
    use super::*;

    const LIB: u32 = TEXT + 0x100;
    const INNER: u32 = TEXT + 0x120;
    const CRT: u32 = TEXT + 0x200;

    fn areas(rest: &str) -> toml::Table {
        parse_table(&format!("crt = [{CRT}, {}]\n[libraries.x]\ntitle = \"X\"\nissue = 1\nentries = [\"lib\"]\n{rest}", CRT + 0x100)).unwrap()
    }

    fn game_program(game: Vec<u8>) -> Program {
        // The game calls the library's entry, which calls a function of its own and
        // the C runtime.
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, LIB), &game, b"\xc3"])),
            (LIB, cat(&[&call(LIB, INNER), b"\xc3"])),
            (INNER, cat(&[&call(INNER, CRT), b"\xc3"])),
            (CRT, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        prog
    }

    fn lib_entry(is_dropped: bool) -> Overrides {
        [(
            LIB,
            Override {
                level: "readable".into(),
                dropped: is_dropped,
                ..Override::new("lib", LIB, "eax")
            },
        )]
        .into_iter()
        .collect()
    }

    fn emitted_code(
        prog: &mut Program,
        gone: FxSet<u32>,
        traps: FxSet<u32>,
        include_module: bool,
    ) -> String {
        let out = TempDir::new();
        let ovs = lib_entry(true);
        emit_module(
            prog,
            "ut",
            out.path(),
            EmitOptions {
                overrides: Some(&ovs),
                dropped: gone,
                traps,
                ..EmitOptions::default()
            },
        )
        .unwrap();
        let mut code = String::new();
        for n in read_dir_names(out.path()) {
            if n.contains("_part_")
                || n.ends_with("_with.cpp")
                || (include_module && (n.ends_with("_module.cpp") || n.ends_with("_funcs.h")))
            {
                code.push_str(&std::fs::read_to_string(out.join(&n)).unwrap());
            }
        }
        code
    }

    #[test]
    fn dropped_functions() {
        let mut prog = game_program(vec![]);
        assert_eq!(
            dropped(&prog, &areas(""), &lib_entry(true)).unwrap(),
            Dropped {
                gone: set_of(&[INNER]),
                traps: FxSet::default()
            }
        );
        // So does an entry rewritten with the library's work, which is no
        // dropped = true, as the DCL's are; not while an entry is recompiled,
        // nor without overrides.
        assert_eq!(
            dropped(&prog, &areas(""), &lib_entry(false)).unwrap(),
            Dropped {
                gone: set_of(&[INNER]),
                traps: FxSet::default()
            }
        );
        let recompiled: Overrides = [(
            LIB,
            Override {
                recompiled: true,
                ..Override::new("lib", LIB, "eax")
            },
        )]
        .into_iter()
        .collect();
        assert_eq!(dropped(&prog, &areas(""), &recompiled).unwrap(), Dropped::default());
        assert_eq!(
            dropped(&prog, &areas(""), &Overrides::new()).unwrap(),
            Dropped::default()
        );
        let code = emitted_code(&mut prog, set_of(&[INNER]), FxSet::default(), true);
        assert!(code.contains(&format!("{{0x{LIB:08x}u, ut_lib}},")));
        assert!(!code.contains(&format!("ut_{INNER:08x}")));
        assert!(code.contains(&format!("ut_{CRT:08x}")));
    }

    #[test]
    fn refused() {
        // Game code that calls the library past its entry, or takes the address of one
        // of its functions, keeps it.
        let prog = game_program(call(TEXT + 5, INNER));
        assert_err(
            dropped(&prog, &areas(""), &lib_entry(true)),
            &format!("{TEXT:08x}, outside it, calls its {INNER:08x}"),
        );
        let prog = game_program(cat(&[b"\x68", &le(&[INNER as i64]), b"\x58"]));
        assert_err(
            dropped(&prog, &areas(""), &lib_entry(true)),
            &format!("{TEXT:08x}, outside it, takes the address of its {INNER:08x}"),
        );
        let crt: Overrides = [(
            CRT,
            Override {
                level: "readable".into(),
                dropped: true,
                ..Override::new("crt", CRT, "eax")
            },
        )]
        .into_iter()
        .collect();
        assert_err(
            dropped(&prog, &areas(""), &with(lib_entry(true), crt)),
            r"\[crt\] has dropped = true, but it is the entry of no ",
        );
    }

    #[test]
    fn strays_of_hand_written_functions() {
        // A hand-written function's strays get nothing in the build with overrides,
        // a recompiled one's are not the table's to give.
        let ovs: Overrides = [
            (LIB, Override { level: "readable".into(), strays: vec![i64::from(LIB) + 4], ..Override::new("lib", LIB, "eax") }),
            (INNER, Override { recompiled: true, strays: vec![i64::from(INNER) + 4], ..Override::new("inner", INNER, "eax") }),
        ]
        .into_iter()
        .collect();
        assert_eq!(hand_written_strays(&ovs), set_of(&[LIB + 4]));
    }

    #[test]
    fn platform_entries() {
        // An entry that is the platform's (an adapter of the C runtime's on the
        // platform's, platform = true) drops the library as one with dropped = true
        // does.
        let prog = game_program(vec![]);
        let platform: Overrides = [(
            LIB,
            Override {
                level: "native".into(),
                platform: true,
                ..Override::new("lib", LIB, "eax")
            },
        )]
        .into_iter()
        .collect();
        assert_eq!(
            dropped(&prog, &areas(""), &platform).unwrap(),
            Dropped {
                gone: set_of(&[INNER]),
                traps: FxSet::default()
            }
        );
    }

    // HELPER, outside the library, calls its INNER and takes its address.
    const HELPER: u32 = TEXT + 0x80;

    fn helper_program() -> Program {
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, LIB), &call(TEXT + 5, HELPER), b"\xc3"])),
            (
                HELPER,
                cat(&[&call(HELPER, INNER), b"\x68", &le(&[INNER as i64]), b"\x58\xc3"]),
            ),
            (LIB, cat(&[&call(LIB, INNER), b"\xc3"])),
            (INNER, cat(&[&call(INNER, CRT), b"\xc3"])),
            (CRT, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        prog
    }

    fn helper(recompiled: bool) -> Overrides {
        [(
            HELPER,
            Override {
                level: if recompiled { String::new() } else { "readable".into() },
                recompiled,
                ..Override::new("helper", HELPER, "eax")
            },
        )]
        .into_iter()
        .collect()
    }

    #[test]
    fn hand_written_callers() {
        // A hand-written function's original, which the build that drops the library
        // does not compile, may call it past its entries and take the address of one
        // of its functions; recompiled code may not.
        let prog = helper_program();
        assert_eq!(
            dropped(&prog, &areas(""), &with(lib_entry(true), helper(false))).unwrap(),
            Dropped {
                gone: set_of(&[INNER]),
                traps: FxSet::default()
            }
        );
        assert_err(
            dropped(&prog, &areas(""), &with(lib_entry(true), helper(true))),
            &format!("{HELPER:08x}, outside it, calls its {INNER:08x}"),
        );
    }

    #[test]
    fn originals_keep_what_they_call() {
        // The shadow build keeps what a hand-written function's original calls of a
        // dropped library, and gives it its original; the build with overrides
        // leaves it out.
        let ovs = with(lib_entry(true), helper(false));
        let emit = |originals: bool| {
            let mut prog = helper_program();
            let out = TempDir::new();
            emit_module(
                &mut prog,
                "ut",
                out.path(),
                EmitOptions {
                    overrides: Some(&ovs),
                    dropped: set_of(&[INNER]),
                    originals,
                    ..EmitOptions::default()
                },
            )
            .unwrap();
            let mut code = String::new();
            for n in read_dir_names(out.path()) {
                if n.contains("_part_") || n.ends_with("_with.cpp") {
                    code.push_str(&std::fs::read_to_string(out.join(&n)).unwrap());
                }
            }
            code
        };
        let body = format!("void ut_{INNER:08x}(rc::Cpu& c) {{");
        let shadow = emit(true);
        assert!(shadow.contains(&body));
        assert!(shadow.contains("void ut_orig_helper(rc::Cpu& c) {"));
        assert!(!emit(false).contains(&body));
    }

    #[test]
    fn hand_written_functions_of_its_code() {
        // A library given by its code keeps the hand-written functions in it, which
        // are its entries whether `entries` names them or not (the C runtime's run of
        // code: what hand-written callers need of it), so that recompiled code
        // outside may call them and take their addresses; the rest of it goes, and
        // recompiled code that calls that is still refused.
        let other = TEXT + 0x140;
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, LIB), &call(TEXT + 5, HELPER), b"\xc3"])),
            (
                HELPER,
                cat(&[&call(HELPER, INNER), b"\x68", &le(&[INNER as i64]), b"\x58\xc3"]),
            ),
            (LIB, cat(&[&call(LIB, INNER), &call(LIB + 5, other), b"\xc3"])),
            (INNER, cat(&[&call(INNER, CRT), b"\xc3"])),
            (other, b"\xc3".to_vec()),
            (CRT, b"\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let areas = parse_table(&format!(
            "crt = [{CRT}, {}]\n[libraries.x]\ntitle = \"X\"\nissue = 1\nentries = [\"lib\"]\ncode = [[{LIB}, {CRT}]]\n",
            CRT + 0x100
        ))
        .unwrap();
        let inner: Overrides = [(
            INNER,
            Override {
                level: "native".into(),
                ..Override::new("inner", INNER, "eax")
            },
        )]
        .into_iter()
        .collect();
        assert_eq!(
            dropped(&prog, &areas, &with(with(lib_entry(false), inner), helper(true))).unwrap(),
            Dropped {
                gone: set_of(&[other]),
                traps: FxSet::default()
            }
        );
        assert_err(
            dropped(&prog, &areas, &with(lib_entry(false), helper(true))),
            &format!("{HELPER:08x}, outside it, calls its {INNER:08x}"),
        );
    }

    #[test]
    fn code() {
        // A library given by its code is all of it, what nothing reaches too, and an
        // entry that nothing reaches keeps a body that traps.
        let dead = TEXT + 0x180;
        let mut prog = program_with(
            &[
                (
                    TEXT,
                    cat(&[&call(TEXT, LIB), &call(TEXT + 5, INNER), b"\xc3"]),
                ),
                (LIB, cat(&[&call(LIB, CRT), b"\xc3"])),
                (INNER, b"\xc3".to_vec()),
                (dead, cat(&[&call(dead, LIB), b"\xc3"])),
                (CRT, b"\xc3".to_vec()),
            ],
            &[entry(dead)],
        );
        prog.discover().unwrap();
        let table = areas(&format!(
            "code = [[{LIB}, {CRT}]]\nunreachable = [{INNER}]\n"
        ));
        assert_eq!(
            dropped(&prog, &table, &lib_entry(true)).unwrap(),
            Dropped {
                gone: set_of(&[dead]),
                traps: set_of(&[INNER])
            }
        );
        let code = emitted_code(&mut prog, set_of(&[dead]), set_of(&[INNER]), false);
        assert!(code.contains(&format!(
            "rc::trap(c, 0x{INNER:08x}u, \"an entry of a dropped library"
        )));
        assert!(!code.contains(&format!("ut_{dead:08x}")));
        let table = areas(&format!(
            "code = [[{LIB}, {CRT}]]\nunreachable = [{INNER}, {LIB}]\n"
        ));
        assert_err(
            dropped(&prog, &table, &lib_entry(true)),
            r"\[lib\] is hand-written, but .* as an entry nothing reaches",
        );
        let table = areas(&format!(
            "code = [[{INNER}, {CRT}]]\nunreachable = [{INNER}]\n"
        ));
        assert_err(
            dropped(&prog, &table, &lib_entry(true)),
            &format!("library x has entries {LIB:08x} outside its code"),
        );
    }

    #[test]
    fn unhashed_ranges() {
        assert_eq!(
            unhashed(&areas("output = [[0x500010, 4], [0x500000, 8]]\n")).unwrap(),
            [(0x500000, 8), (0x500010, 4)]
        );
        assert!(unhashed(&areas("")).unwrap().is_empty());
        assert_err(
            unhashed(&areas("output = [[0x500000]]\n")),
            r"library x has output \[5242880\], not",
        );
    }
}

mod strays {
    use super::*;

    const FN: u32 = TEXT + 0x100;

    fn load(text: &str) -> Res<Vec<(u32, Vec<i64>)>> {
        let dir = TempDir::new();
        let path = dir.join("o.toml");
        std::fs::write(&path, text).unwrap();
        Ok(load_strays(&path)?
            .iter()
            .map(|(k, v)| (*k, v.clone()))
            .collect())
    }

    #[test]
    fn loads() {
        assert_eq!(
            load("[strays]\n0x00401000 = [0x401004]\n").unwrap(),
            [(0x401000, vec![0x401004])]
        );
        assert!(load("[f]\naddress = 1\n").unwrap().is_empty());
        for (bad, err) in [
            ("[strays]\nf = [1]\n", "not the address"),
            ("[strays]\n0x0g = [1]\n", "not the address"),
            ("[strays]\n0x401000 = []\n", "not a list"),
            ("[strays]\n0x401000 = [true]\n", "not a list"),
            ("strays = 1\n", "not a table"),
        ] {
            assert_err(load(bad), err);
        }
    }

    #[test]
    fn check() {
        // FN: mov eax, imm32; ret. Data points at its second byte (inside the mov) and
        // at its ret.
        let f = FN;
        let code = vec![
            (TEXT, cat(&[&call(TEXT, f), b"\xc3"])),
            (f, b"\xb8\x01\x02\x03\x04\xc3".to_vec()),
            (DATA + 0x20, le(&[(f + 1) as i64, (f + 5) as i64])),
        ];
        let mut prog = program(&code);
        prog.discover().unwrap();
        assert!(prog.scanned.contains(&(f + 5)));
        // The scan takes none inside an instruction of a function it knows, but one it
        // builds later can cover it (0x00544450); as if it did:
        prog.scanned.insert(f + 1);
        let strays = |va: u32, places: &[u32]| -> OrdMap<u32, Vec<i64>> {
            [(va, places.iter().map(|p| *p as i64).collect())]
                .into_iter()
                .collect()
        };
        let empty = Overrides::new();
        check_strays(&prog, &strays(f, &[f + 1, f + 5]), &empty).unwrap();
        assert_err(check_strays(&prog, &strays(f, &[f]), &empty), "no entry");
        assert_err(
            check_strays(&prog, &strays(TEXT, &[f + 5]), &empty),
            "no entry",
        );
        assert_err(
            check_strays(&prog, &strays(f + 2, &[f + 5]), &empty),
            "not the entry of a function",
        );
        let hand: Overrides = [(f, override_of(f, "helper"))].into_iter().collect();
        assert_err(
            check_strays(&prog, &strays(f, &[f + 5]), &hand),
            "hand-written",
        );
    }

    #[test]
    fn shared_code() {
        // main calls a and c; a and c call d; d calls e; b, which nothing calls, calls e
        // too. d is reached only through the subsystems' a and c; e also through b,
        // which no subsystem has.
        let [a, b, c, d, e] = [0u32, 1, 2, 3, 4].map(|k| TEXT + 0x100 + 0x20 * k);
        let mut prog = program(&[
            (TEXT, cat(&[&call(TEXT, a), &call(TEXT + 5, c), b"\xc3"])),
            (a, cat(&[&call(a, d), b"\xc3"])),
            (c, cat(&[&call(c, d), b"\xc3"])),
            (d, cat(&[&call(d, e), b"\xc3"])),
            (b, cat(&[&call(b, e), b"\xc3"])),
            (e, b"\xc3".to_vec()),
            (DATA + 0x40, le(&[b as i64])),
        ]);
        prog.discover().unwrap();
        let table = parse_table(&format!("[subsystems.one]\ntitle = \"One\"\naddresses = [{a}]\n[subsystems.two]\ntitle = \"Two\"\naddresses = [{c}]\n")).unwrap();
        let none = FxSet::default();
        let (_, found) = subsystems(&prog, &table, &OrdMap::new(), &no_outside(), &none).unwrap();
        assert_eq!(found, found_of(&[(a, "one"), (c, "two")]));
        assert_eq!(shared(&prog, &found, &none), set_of(&[d]));
        // Without b, e is shared too; as a stray, b is no function.
        assert_eq!(shared(&prog, &found, &set_of(&[b])), set_of(&[d, e]));
        let (_, found) =
            subsystems(&prog, &table, &OrdMap::new(), &no_outside(), &set_of(&[b])).unwrap();
        assert_eq!(found, found_of(&[(a, "one"), (c, "two")]));
    }
}

const CALLEE: u32 = TEXT + 0x80;
const CALLEE2: u32 = TEXT + 0xa0;

mod scratch_registers {
    use super::*;

    /// What callers read of what `fn`, by default CALLEE, leaves.
    fn prog_of(code: &[(u32, Vec<u8>)]) -> Program {
        // The callees are entries even where only a jump leads to them.
        let functions: Vec<MetaFunction> = [CALLEE, CALLEE2]
            .into_iter()
            .filter(|va| code.iter().any(|(a, _)| a == va))
            .map(entry)
            .collect();
        let mut prog = program_with(code, &functions);
        prog.discover().unwrap();
        prog
    }

    fn reads_of(res: &registers::Analysis, f: u32) -> Vec<(String, Vec<String>)> {
        levels(res.ret[&f])
            .into_iter()
            .map(|(k, v)| (k.to_string(), v))
            .collect()
    }

    fn known(parts: &[&str]) -> Vec<(String, Vec<String>)> {
        vec![(
            "known".to_string(),
            parts.iter().map(|p| p.to_string()).collect(),
        )]
    }

    /// The instructions that read what `f` leaves, and how.
    fn readers(res: &registers::Analysis, f: u32) -> BTreeSet<(u32, How)> {
        res.trace(f, registers::ALL, &FxSet::default(), false)
            .keys()
            .map(|(_, ip, how)| (*ip, *how))
            .collect()
    }

    fn one(ip: u32, how: How) -> BTreeSet<(u32, How)> {
        [(ip, how)].into_iter().collect()
    }

    fn no_reads() -> Vec<(String, Vec<String>)> {
        Vec::new()
    }

    #[test]
    fn read_after_call() {
        // call CALLEE; mov eax, ecx; ret: ecx is what CALLEE (mov ecx, 1; ret) leaves.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE), b"\x8b\xc1\xc3"])),
            (CALLEE, b"\xb9\x01\0\0\0\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["ecx"]));
        assert_eq!(readers(&res, CALLEE), one(TEXT + 5, How::Use));
    }

    #[test]
    fn noreturn() {
        // As read_after_call, with CALLEE one that never returns.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE), b"\x8b\xc1\xc3"])),
            (CALLEE, b"\xb9\x01\0\0\0\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        let ecx = mask(R::ECX);
        assert!(res.trace(CALLEE, ecx, &set_of(&[CALLEE]), false).is_empty());
        let got = res.trace_sorted(CALLEE, ecx, &FxSet::default(), false);
        assert_eq!(
            got.into_iter().collect::<Vec<_>>(),
            [((TEXT, TEXT + 5, How::Use), ecx)]
        );
    }

    #[test]
    fn written_first() {
        // call CALLEE; xor ecx, ecx; mov eax, ecx; ret
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE), b"\x33\xc9\x8b\xc1\xc3"])),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        assert_eq!(
            reads_of(&registers::analyze(&prog, true), CALLEE),
            no_reads()
        );
    }

    #[test]
    fn parts() {
        // call CALLEE; mov cl, 1; movzx eax, cx; and edx, 0FFFFh; ret: ch, and dx, which the and keeps.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    b"\xb1\x01\x0f\xb7\xc1\x81\xe2\xff\xff\0\0\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        assert_eq!(
            reads_of(&registers::analyze(&prog, true), CALLEE),
            known(&["ch", "dx"])
        );
    }

    #[test]
    fn through_return() {
        // TEXT: call CALLEE2; mov eax, edx; ret. CALLEE2: call CALLEE; ret, so CALLEE's edx is what TEXT reads.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE2), b"\x8b\xc2\xc3"])),
            (CALLEE2, cat(&[&call(CALLEE2, CALLEE), b"\xc3"])),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["edx"]));
        assert_eq!(readers(&res, CALLEE), one(TEXT + 5, How::Use));
    }

    #[test]
    fn tail_jump() {
        // CALLEE2: jmp CALLEE, so its callers read what CALLEE leaves.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE2), b"\x8b\xc2\xc3"])),
            (CALLEE2, jmp(CALLEE2, CALLEE)),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["edx"]));
        assert_eq!(res.tails.len(), 1);
        assert_eq!(res.tails[&CALLEE], set_of(&[CALLEE2]));
    }

    #[test]
    fn through_callee() {
        // call CALLEE; call CALLEE2; mov eax, ecx; ret: CALLEE2 (ret) leaves ecx as CALLEE left it.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    &call(TEXT + 5, CALLEE2),
                    b"\x8b\xc1\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["ecx"]));
        assert_eq!(reads_of(&res, CALLEE2), known(&["ecx"]));
    }

    #[test]
    fn argument() {
        // call CALLEE; call CALLEE2; ret, with CALLEE2: mov eax, [ecx]; ret, a method
        // whose this is whatever CALLEE left in ecx.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[&call(TEXT, CALLEE), &call(TEXT + 5, CALLEE2), b"\xc3"]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\x8b\x01\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["ecx"]));
        assert_eq!(readers(&res, CALLEE), one(CALLEE2, How::Use));
    }

    #[test]
    fn push() {
        // call CALLEE; push ecx; pop eax; ret: ecx only goes on the stack.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE), b"\x51\x58\xc3"])),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(
            reads_of(&res, CALLEE),
            vec![("pushed".to_string(), vec!["ecx".to_string()])]
        );
        assert_eq!(readers(&res, CALLEE), one(TEXT + 5, How::Push));
    }

    #[test]
    fn indirect() {
        // call [DATA+0x10]; mov eax, edx; ret, with CALLEE's address at DATA+0x10:
        // whatever an indirect call may reach is maybe read.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[b"\xff\x15", &le(&[(DATA + 0x10) as i64]), b"\x8b\xc2\xc3"]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (DATA + 0x10, le(&[CALLEE as i64])),
        ]);
        let res = registers::analyze(&prog, true);
        let maybe = vec![("maybe".to_string(), vec!["edx".to_string()])];
        assert_eq!(reads_of(&res, CALLEE), maybe);
        assert!(res.indirect.contains(&CALLEE));
        assert_eq!(
            levels(res.indirect_reads),
            vec![("maybe", vec!["edx".to_string()])]
        );
    }

    #[test]
    fn across_modules() {
        // As indirect, but another module's code makes the indirect call: what it
        // reads after its indirect calls (ecx here) is maybe read after every
        // function that a pointer reaches, and nothing else changes.
        let prog = prog_of(&[
            (TEXT, b"\xc3".to_vec()),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\xc3".to_vec()),
            (DATA + 0x10, le(&[CALLEE as i64])),
        ]);
        let alone = registers::analyze(&prog, true);
        assert_eq!(reads_of(&alone, CALLEE), no_reads());
        let foreign = (mask(R::ECX) as u64) << registers::VALUE;
        let res = registers::analyze_across(&prog, true, foreign);
        let maybe = vec![("maybe".to_string(), vec!["ecx".to_string()])];
        assert_eq!(reads_of(&res, CALLEE), maybe);
        assert_eq!(reads_of(&res, CALLEE2), no_reads());
        assert_eq!(
            levels(res.indirect_reads),
            vec![("maybe", vec!["ecx".to_string()])]
        );
        // Known reads of the other module's are maybe here: its calls are indirect.
        let res = registers::analyze_across(&prog, true, (mask(R::ECX) as u64) << registers::VALUE_KNOWN);
        assert_eq!(reads_of(&res, CALLEE), no_reads());
    }

    #[test]
    fn import() {
        // call CALLEE; call [IAT_SLOT]; mov eax, ecx; ret: the import leaves its own ecx.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    b"\xff\x15",
                    &le(&[IAT_SLOT as i64]),
                    b"\x8b\xc1\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
        ]);
        assert_eq!(
            reads_of(&registers::analyze(&prog, true), CALLEE),
            no_reads()
        );
    }

    #[test]
    fn overwritten_by_callee() {
        // call CALLEE; call CALLEE2; mov eax, ecx; ret, with CALLEE2: mov eax, [ecx];
        // mov ecx, 5; ret: CALLEE's ecx is CALLEE2's this, and the read after CALLEE2
        // is of CALLEE2's own ecx.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    &call(TEXT + 5, CALLEE2),
                    b"\x8b\xc1\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\x8b\x01\xb9\x05\0\0\0\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["ecx"]));
        assert_eq!(readers(&res, CALLEE), one(CALLEE2, How::Use));
        assert_eq!(readers(&res, CALLEE2), one(TEXT + 10, How::Use));
    }

    #[test]
    fn idioms() {
        // The instructions whose result does not depend on (some of) a register: what
        // TEXT reads after CALLEE.
        let cases: [(&[u8], Vec<(String, Vec<String>)>); 6] = [
            (b"\x1b\xc0", no_reads()),                         // sbb eax, eax
            (b"\x83\xc8\xff", no_reads()),                     // or eax, -1
            (b"\x80\xe4\x0f", known(&["ah"])),                 // and ah, 0Fh
            (b"\x80\xe4\x00", no_reads()),                     // and ah, 0
            (b"\xa9\x00\x00\x01\x00", known(&["eax[16:31]"])), // test eax, 10000h
            (b"\xff\x70\x04", known(&["eax"])),                // push [eax+4]: eax is an address
        ];
        for (code, read) in cases {
            let prog = prog_of(&[
                (TEXT, cat(&[&call(TEXT, CALLEE), code, b"\xc3"])),
                (CALLEE, b"\xc3".to_vec()),
            ]);
            assert_eq!(
                reads_of(&registers::analyze(&prog, true), CALLEE),
                read,
                "{code:x?}"
            );
        }
    }

    #[test]
    fn rep() {
        // call CALLEE; call CALLEE2; mov eax, ecx; ret, with CALLEE2: rep movsb; ret,
        // which counts with CALLEE's ecx and leaves its own, 0.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    &call(TEXT + 5, CALLEE2),
                    b"\x8b\xc1\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\xf3\xa4\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        assert_eq!(reads_of(&res, CALLEE), known(&["ecx"]));
        assert_eq!(readers(&res, CALLEE), one(CALLEE2, How::Use));
    }

    #[test]
    fn merge() {
        // call CALLEE; mov cx, 1; add eax, ecx: the upper half that CALLEE left is
        // merged with a lower half the code replaced. call CALLEE2; and dl, 0FEh; mov
        // eax, edx: the and changes CALLEE2's dl bit by bit, so edx is still its value.
        let prog = prog_of(&[
            (
                TEXT,
                cat(&[
                    &call(TEXT, CALLEE),
                    b"\x66\xb9\x01\x00\x03\xc1",
                    &call(TEXT + 11, CALLEE2),
                    b"\x80\xe2\xfe\x8b\xc2\xc3",
                ]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (CALLEE2, b"\xc3".to_vec()),
        ]);
        let res = registers::analyze(&prog, true);
        let nobody = FxSet::default();
        let (ecx, edx) = (mask(R::ECX), mask(R::EDX));
        let got: Vec<_> = res
            .trace_sorted(CALLEE, ecx, &nobody, false)
            .into_iter()
            .collect();
        assert_eq!(
            got,
            [(
                (TEXT, TEXT + 9, How::Merge),
                registers::parse(&["ecx[16:31]"]).unwrap()
            )]
        );
        let got: Vec<_> = res
            .trace_sorted(CALLEE2, edx, &nobody, false)
            .into_iter()
            .collect();
        assert_eq!(
            got,
            [
                (
                    (TEXT, TEXT + 16, How::Use),
                    registers::parse(&["dl"]).unwrap()
                ),
                ((TEXT, TEXT + 19, How::Use), edx)
            ]
        );
    }

    #[test]
    fn no_merge() {
        // Reads of an upper part above a part the code replaced that are no merges:
        // CALLEE's ch alone (mov cl, 1; mov [DATA], ch), and its upper half moved down
        // (mov cx, ax; shr ecx, 16).
        let (ch, upper) = (
            registers::parse(&["ch"]).unwrap(),
            registers::parse(&["ecx[16:31]"]).unwrap(),
        );
        let ecx = mask(R::ECX);
        for (code, how, parts) in [
            (
                cat(&[b"\xb1\x01\x88\x2d", &le(&[DATA as i64])]),
                How::Store,
                ch,
            ),
            (b"\x66\x8b\xc8\xc1\xe9\x10".to_vec(), How::Use, upper),
        ] {
            let prog = prog_of(&[
                (TEXT, cat(&[&call(TEXT, CALLEE), &code, b"\xc3"])),
                (CALLEE, b"\xc3".to_vec()),
            ]);
            let res = registers::analyze(&prog, true);
            let got: Vec<(How, u32)> = res
                .trace(CALLEE, ecx, &FxSet::default(), false)
                .into_iter()
                .map(|(k, v)| (k.2, v))
                .collect();
            assert_eq!(got, [(how, parts)]);
        }
    }

    #[test]
    fn minus_one() {
        // call CALLEE; cmp eax, -1; jne +3; or ecx, eax; ret; mov ecx, 1; ret: the or
        // gives -1 whatever CALLEE's ecx is, so its read is independent (audit.rs). Not
        // with je, or with eax written after the cmp (mov eax, 5 before the jne).
        let cases: [(&[u8], bool); 3] = [
            (b"\x83\xf8\xff\x75\x03", true),
            (b"\x83\xf8\xff\x74\x03", false),
            (b"\x83\xf8\xff\xb8\x05\0\0\0\x75\x03", false),
        ];
        for (code, independent) in cases {
            let prog = prog_of(&[
                (
                    TEXT,
                    cat(&[&call(TEXT, CALLEE), code, b"\x0b\xc8\xc3\xb9\x01\0\0\0\xc3"]),
                ),
                (CALLEE, b"\xc3".to_vec()),
            ]);
            let res = registers::analyze(&prog, true);
            let ins = prog.decode((TEXT + 5 + code.len() as u32) as u64).unwrap();
            assert_eq!(res.minus_one(ins), independent, "{code:x?}");
        }
    }

    #[test]
    fn switch_tail() {
        // CALLEE2: jmp [DATA+0x20+eax*4], a table whose entry is CALLEE: a tail jump, so
        // CALLEE's callers are CALLEE2's.
        let prog = prog_of(&[
            (TEXT, cat(&[&call(TEXT, CALLEE2), b"\x8b\xc2\xc3"])),
            (
                CALLEE2,
                cat(&[b"\xff\x24\x85", &le(&[(DATA + 0x20) as i64])]),
            ),
            (CALLEE, b"\xc3".to_vec()),
            (DATA + 0x20, le(&[CALLEE as i64])),
        ]);
        let res = registers::analyze(&prog, true);
        let lv = reads_of(&res, CALLEE);
        assert_eq!(lv.iter().find(|(k, _)| k == "known").unwrap().1, ["edx"]);
        assert_eq!(res.tails[&CALLEE], set_of(&[CALLEE2]));
        assert!(readers(&res, CALLEE).contains(&(TEXT + 5, How::Use)));
    }

    #[test]
    fn names() {
        let cases: [(u32, &[&str]); 5] = [
            (registers::ALL, &["eax", "ecx", "edx"]),
            (0o12, &["ah", "cl"]),
            (0o400, &["edx[16:31]"]),
            (0o3, &["ax"]),
            (0o5, &["al", "eax[16:31]"]),
        ];
        for (parts, text) in cases {
            assert_eq!(registers::names(parts), text);
            assert_eq!(registers::parse(text).unwrap(), parts);
        }
    }
}

mod metadata_checks {
    use super::*;

    #[test]
    fn entry_outside_code() {
        let r = Program::new(
            image(&[(TEXT, b"\xc3".to_vec())]),
            &metadata(&[entry(NOT_CODE)]),
        );
        assert_err(
            r.map(|_| ()),
            &format!("entry {NOT_CODE:08x} is not in a code section"),
        );
    }

    #[test]
    fn jump_target_outside_code() {
        let meta = Metadata {
            computed: vec![Computed {
                at: TEXT,
                targets: vec![NOT_CODE],
            }],
            ..Metadata::default()
        };
        let r = Program::new(image(&[(TEXT, b"\xc3".to_vec())]), &meta);
        assert_err(
            r.map(|_| ()),
            &format!("target {NOT_CODE:08x} .* neither code nor the jump's pointer"),
        );
    }

    #[test]
    fn import_thunk_target() {
        // jmp [IAT_SLOT]: Ghidra lists the slot as the jump's target.
        let meta = Metadata {
            computed: vec![Computed {
                at: TEXT,
                targets: vec![IAT_SLOT],
            }],
            ..Metadata::default()
        };
        let mut prog = Program::new(
            image(&[(TEXT, cat(&[b"\xff\x25", &le(&[IAT_SLOT as i64])]))]),
            &meta,
        )
        .unwrap();
        assert!(!prog.switch.contains_key(&TEXT));
        assert_eq!(warnings_of(&mut prog).unwrap(), Vec::<String>::new());
    }
}

mod audit {
    use super::*;

    #[test]
    fn overwritten_slot() {
        // push ecx; fstp dword ptr [esp]: the push only reserves the slot.
        // push ecx; mov al, [esp]: it reads what was pushed.
        let cases: [(&[u8], bool); 2] = [
            (b"\x51\xd9\x1c\x24\xc3", true),
            (b"\x51\x8a\x04\x24\xc3", false),
        ];
        for (code, whole) in cases {
            let mut prog = program(&[(TEXT, code.to_vec())]);
            prog.discover().unwrap();
            assert_eq!(overwritten(&prog, TEXT), whole, "{code:x?}");
        }
    }

    #[test]
    fn exposure() {
        // TEXT: push ebx; mov esi, 1; push esi; call HELPER; pop esi; pop ebx; ret.
        // HELPER: push edi; pop edi; ret. TEXT saves its caller's ebx at -4, but its esi
        // only after writing it; HELPER saves the edi TEXT leaves alone.
        let mut prog = program(&[
            (
                TEXT,
                cat(&[
                    b"\x53\xbe\x01\0\0\0\x56",
                    &call(TEXT + 7, HELPER),
                    b"\x5e\x5b\xc3",
                ]),
            ),
            (HELPER, b"\x57\x5f\xc3".to_vec()),
        ]);
        prog.discover().unwrap();
        let (ebx, edi) = (1u8, 4u8);
        let kept = |items: Vec<(u32, Vec<i64>)>| -> FxMap<u32, FxSet<i64>> {
            items
                .into_iter()
                .map(|(va, o)| (va, o.into_iter().collect()))
                .collect()
        };
        assert_eq!(
            Exposure::new(&prog, FxMap::default(), FxSet::default()).of(TEXT),
            ebx | edi
        );
        // Hand-written: only what is saved in kept bytes counts.
        assert_eq!(
            Exposure::new(
                &prog,
                kept(vec![(TEXT, vec![-4, -3, -2, -1]), (HELPER, vec![])]),
                FxSet::default()
            )
            .of(TEXT),
            ebx
        );
        assert_eq!(
            Exposure::new(
                &prog,
                kept(vec![(TEXT, vec![]), (HELPER, vec![])]),
                FxSet::default()
            )
            .of(TEXT),
            0
        );
        // A call that ends the process: nothing reads HELPER's frame after it.
        assert_eq!(
            Exposure::new(&prog, FxMap::default(), set_of(&[HELPER])).of(TEXT),
            ebx
        );
        assert_eq!(Exposure::names(ebx | edi), ["ebx", "edi"]);
    }

    #[test]
    fn arguments_ends() {
        // mov [esp+8], eax; ret: the second argument, reused. push ebp; mov ebp, esp; mov
        // al, [ebp+0Ch]; pop ebp; ret: the second's low byte.
        let cases: [(&[u8], i64); 3] = [
            (b"\x89\x44\x24\x08\xc3", 12),
            (b"\x55\x8b\xec\x8a\x45\x0c\x5d\xc3", 9),
            (b"\xc3", 4),
        ];
        for (code, end) in cases {
            let mut prog = program(&[(TEXT, code.to_vec())]);
            prog.discover().unwrap();
            assert_eq!(
                arguments_end(&prog.functions[&TEXT], &mut StackDepths::new(&prog)),
                Some(end),
                "{code:x?}"
            );
        }
    }

    #[test]
    fn logs_and_frame_keeps() {
        // HELPER (ret 4) wrote [-8, -4), its argument and its caller's bytes at +40;
        // OTHER (cdecl, two arguments) its second argument; TEXT pushed ecx that MID
        // left, which a later read finds stale and then dead.
        let (push, left) = (TEXT + 3, MID + 1);
        let source = (2u64 << 30) | left as u64; // ecx, rc/audit.h's source_register
        let lines = [
            format!(
                "stack\tdead\t{OTHER:08x}\t{:08x}\t-40\t4\t4\t{:08x}\t{:08x}\t-8\t0\t3",
                OTHER + 9,
                HELPER + 2,
                HELPER + 9
            ),
            format!(
                "stack\tdead\t{OTHER:08x}\t{:08x}\t-30\t4\t4\t{:08x}\t{:08x}\t4\t0\t1",
                OTHER + 12,
                HELPER + 5,
                HELPER + 9
            ),
            format!(
                "stack\tdead\t{OTHER:08x}\t{:08x}\t-20\t4\t4\t{:08x}\t{:08x}\t40\t0\t1",
                OTHER + 15,
                HELPER + 6,
                HELPER + 9
            ),
            format!(
                "stack\tstale\t{TEXT:08x}\t{:08x}\t-4\t4\t4\t{push:08x}\t0\t-4\t{source:08x}\t2",
                TEXT + 8
            ),
            format!(
                "stack\tdead\t{OTHER:08x}\t{:08x}\t-50\t4\t4\t{push:08x}\t{:08x}\t-4\t{source:08x}\t1",
                OTHER + 18,
                TEXT + 20
            ),
            format!(
                "stack\tdead\t{TEXT:08x}\t{:08x}\t-70\t4\t4\t{:08x}\t{:08x}\t8\t0\t1",
                TEXT + 24,
                OTHER + 2,
                OTHER + 9
            ),
            format!(
                "stack\tdead\t{OTHER:08x}\t{:08x}\t-60\t4\t4\t{NEVER:08x}\t0\t0\t0\t1",
                OTHER + 21
            ),
        ];
        let dir = TempDir::new();
        let path = dir.join("session.tsv");
        std::fs::write(&path, format!("# stack: ...\n{}\n", lines.join("\n"))).unwrap();
        let logs = load_logs(std::slice::from_ref(&path)).unwrap();
        // The pushed ecx, with the function that read its slot: TEXT's own local while
        // stale, then OTHER's once dead.
        assert_eq!(
            logs.stale,
            set_of(&[
                (left as u64, 1, TEXT, false),
                (left as u64, 1, OTHER, false)
            ])
        );
        assert_eq!(
            logs.reads
                .get(&(TEXT, TEXT + 8))
                .unwrap()
                .writers
                .iter()
                .copied()
                .collect::<Vec<_>>(),
            [left as u64]
        );
        let places: Vec<&(String, u64, i64, i64)> =
            logs.reads.values().flat_map(|r| r.places.iter()).collect();
        let function_of = |w: u64| -> Option<u32> {
            let w = w as u32;
            if (HELPER..HELPER + 16).contains(&w) {
                Some(HELPER)
            } else if w == push {
                Some(TEXT)
            } else if w == OTHER + 2 {
                Some(OTHER)
            } else {
                None
            }
        };
        let ends: FxMap<u32, i64> = [(HELPER, 8), (TEXT, 4), (OTHER, 12)].into_iter().collect();
        // Bytes above HELPER's argument are its caller's; the stale read is TEXT's own
        // slot, but its read after TEXT returned is TEXT's.
        let got = frame_keeps(&places, function_of, &ends);
        let want: BTreeMap<u32, Vec<(i64, i64)>> = [
            (HELPER, vec![(-8, 4), (4, 4)]),
            (TEXT, vec![(-4, 4)]),
            (OTHER, vec![(8, 4)]),
        ]
        .into_iter()
        .collect();
        assert_eq!(got, want);
    }
}

mod output_cache {
    use super::*;

    #[test]
    fn kept_by_contents() {
        let d = TempDir::new();
        let (a, b) = (d.join("a"), d.join("b"));
        for path in [&a, &b] {
            std::fs::write(path, "same").unwrap();
        }
        // Files are keyed by their contents, not their paths.
        let x = ["x".to_string()];
        let y = ["y".to_string()];
        let key = |path: Option<&str>, o: &[String]| cache::key(&[("input", path)], o).unwrap();
        assert_eq!(key(Some(&a), &x), key(Some(&b), &x));
        assert_ne!(key(Some(&a), &x), key(Some(&a), &y));
        assert_ne!(key(Some(&a), &x), key(None, &x));
        let (out, kept, back) = (d.join("out"), d.join("kept"), d.join("back"));
        std::fs::create_dir_all(&out).unwrap();
        std::fs::write(format!("{out}/f.cpp"), "code").unwrap();
        assert_eq!(cache::restore(&kept, "k", &back).unwrap(), None);
        cache::keep(&kept, "k", &out, "summary").unwrap();
        assert_eq!(
            cache::restore(&kept, "k", &back).unwrap().as_deref(),
            Some("summary")
        );
        assert_eq!(read_dir_names(&back), ["f.cpp"]);
        assert_eq!(
            std::fs::read_to_string(format!("{back}/f.cpp")).unwrap(),
            "code"
        );
    }
}

/// The register analysis's checks of the real exe; skipped without the
/// install (CIV3_DIR, or the checkout's game_gog/).
mod install {
    use super::*;
    use civ3_recomp::metadata::metadata_for;
    use civ3_recomp::util::repo_root;
    use std::sync::OnceLock;

    fn exe() -> Option<String> {
        let dirs = [
            std::env::var("CIV3_DIR").ok().map(PathBuf::from),
            Some(repo_root().join("game_gog")),
        ];
        dirs.into_iter()
            .flatten()
            .map(|d| d.join("Conquests").join("Civ3Conquests.exe"))
            .find(|p| p.exists())
            .map(|p| p.to_string_lossy().into_owned())
    }

    fn real() -> Option<&'static Program> {
        static PROG: OnceLock<Option<Program>> = OnceLock::new();
        PROG.get_or_init(|| {
            let img = Image::load(&exe()?).ok()?;
            let meta = metadata_for(&img).ok()?;
            let mut prog = Program::new(img, &meta).ok()?;
            prog.discover().ok()?;
            Some(prog)
        })
        .as_ref()
    }

    fn check(f: u32, want: &[(&str, &[&str])], reader: Option<(u32, u32, How)>) {
        let Some(prog) = real() else { return };
        let res = registers::analyze(prog, false);
        let got = levels(res.ret[&f] & registers::planes(registers::ECX_EDX));
        let want: Vec<(&str, Vec<String>)> = want
            .iter()
            .map(|(k, v)| (*k, v.iter().map(|s| s.to_string()).collect()))
            .collect();
        assert_eq!(got, want);
        if let Some(r) = reader {
            assert!(
                res.trace(f, registers::ECX_EDX, &FxSet::default(), false)
                    .contains_key(&r)
            );
        }
    }

    #[test]
    fn chkstk() {
        // _chkstk keeps ecx, and the large frames of methods that call it keep `this`
        // past it: mov edi, ecx.
        check(
            0x0064a800,
            &[("known", &["ecx", "edx[16:31]"]), ("maybe", &["dx"])],
            Some((0x00422440, 0x00422461, How::Use)),
        );
    }

    #[test]
    fn allmul() {
        // The 64-bit product is the result in edx:eax: adc ecx, edx.
        check(
            0x0064b9d0,
            &[("known", &["edx"]), ("maybe", &["ecx"])],
            Some((0x004a7280, 0x004a7478, How::Use)),
        );
    }

    #[test]
    fn strncpy() {
        // Only calls through pointers after it may read what strncpy leaves.
        check(0x0064b120, &[("maybe", &["ecx", "edx"])], None);
    }
}

mod endless_blocks {
    use super::*;

    // Function::endless: the blocks from which no path leaves the function. A `jmp $`
    // behind a branch, a loop of two blocks with no exit, and a loop that exits.
    #[test]
    fn blocks_no_path_leaves() {
        let mut prog = program(&[
            // test eax, eax; jz +1; ret; jmp $
            (TEXT, b"\x85\xc0\x74\x01\xc3\xeb\xfe".to_vec()),
            // test eax, eax; jz +1; ret; inc eax; jmp -3 (to the inc)
            (TEXT + 0x20, b"\x85\xc0\x74\x01\xc3\x40\xeb\xfd".to_vec()),
            // dec eax; jnz -3; ret
            (TEXT + 0x40, b"\x48\x75\xfd\xc3".to_vec()),
        ]);
        assert_eq!(prog.build_function(TEXT).unwrap().endless(), set_of(&[TEXT + 5]));
        assert_eq!(prog.build_function(TEXT + 0x20).unwrap().endless(), set_of(&[TEXT + 0x25]));
        assert!(prog.build_function(TEXT + 0x40).unwrap().endless().is_empty());
    }
}

mod evidence {
    use super::*;
    use civ3_recomp::evidence::{Claim, Code as Evidence, Layouts, ModuleTable, Outcome, Tables, check, check_tables, pruned, sample_clause, sample_clause_beyond_absence};
    use std::collections::BTreeSet;

    // The claimed function, its caller, a function unrelated to it, readers of a
    // global and of a record's field, a virtual call through a vtable that holds
    // the claimed function at 4, and the constructor that stores that vtable.
    const TARGET: u32 = TEXT;
    const CALLER: u32 = TEXT + 0x20;
    const CALL_SITE: u32 = CALLER + 2;
    const UNRELATED: u32 = TEXT + 0x40;
    const GLOBAL_READER: u32 = TEXT + 0x60;
    const FIELD_READER: u32 = TEXT + 0x80;
    const VIRTUAL_CALLER: u32 = TEXT + 0xa0;
    const CONSTRUCTOR: u32 = TEXT + 0xc0;
    const COUNTER: u32 = DATA + 0x10;
    const VTABLE: u32 = DATA + 0x40;

    fn code() -> Vec<Evidence> {
        let text: Code = vec![
            // mov eax, [esp+4]; ret
            (TARGET, b"\x8b\x44\x24\x04\xc3".to_vec()),
            // push 1; call TARGET; add esp, 4; ret
            (CALLER, cat(&[b"\x6a\x01", &call(CALL_SITE, TARGET), b"\x83\xc4\x04\xc3"])),
            // mov eax, 1; ret
            (UNRELATED, b"\xb8\x01\x00\x00\x00\xc3".to_vec()),
            // mov eax, [COUNTER]; ret
            (GLOBAL_READER, cat(&[b"\xa1", &le(&[COUNTER as i64]), b"\xc3"])),
            // mov eax, [ecx+0x2c]; ret
            (FIELD_READER, b"\x8b\x41\x2c\xc3".to_vec()),
            // mov eax, [ecx]; call [eax+4]; ret
            (VIRTUAL_CALLER, b"\x8b\x01\xff\x50\x04\xc3".to_vec()),
            // mov dword [ecx], VTABLE; ret
            (CONSTRUCTOR, cat(&[b"\xc7\x01", &le(&[VTABLE as i64]), b"\xc3"])),
            (VTABLE, le(&[UNRELATED as i64, TARGET as i64])),
        ];
        let entries: Vec<MetaFunction> = [TARGET, CALLER, UNRELATED, GLOBAL_READER, FIELD_READER, VIRTUAL_CALLER, CONSTRUCTOR].map(entry).to_vec();
        let mut prog = program_with(&text, &entries);
        prog.discover().unwrap();
        vec![Evidence::new(&prog, &FxSet::default())]
    }

    fn input() -> Claim {
        Claim::Input { name: "target".into(), entry: TARGET }
    }

    #[test]
    fn an_input_needs_an_address_that_reaches_it() {
        let code = code();
        for at in [TARGET, CALL_SITE, CALLER, VTABLE + 4, VIRTUAL_CALLER] {
            assert_eq!(check(&code, &input(), &[at]), Ok(()), "{at:#x}");
        }
        // Another address may be a caller further up, as long as one reaches it.
        assert_eq!(check(&code, &input(), &[UNRELATED, CALL_SITE]), Ok(()));
        let unrelated = check(&code, &input(), &[UNRELATED]).unwrap_err();
        assert!(unrelated.starts_with("no address is in target (0x00404000) itself"), "{unrelated}");
        // The vtable's other slot holds another function.
        assert!(check(&code, &input(), &[VTABLE]).is_err());
        assert!(check(&code, &input(), &[]).is_err());
    }

    #[test]
    fn an_address_starts_an_instruction_or_is_a_slot() {
        let code = code();
        for at in [TARGET + 1, COUNTER, BASE + 0x100000] {
            let e = check(&code, &Claim::Any, &[at]).unwrap_err();
            assert!(e.contains("no instruction's start in a function"), "{at:#x}: {e}");
        }
        assert_eq!(check(&code, &Claim::Any, &[UNRELATED, VTABLE]), Ok(()));
    }

    #[test]
    fn globals_and_fields_need_their_readers() {
        let code = code();
        let counter = Claim::Global { name: "counter".into(), at: COUNTER, size: 4, offset: 0, within: Vec::new() };
        assert_eq!(check(&code, &counter, &[GLOBAL_READER]), Ok(()));
        assert!(check(&code, &counter, &[UNRELATED]).is_err());
        // A dword of a static object that a method reads through `this`.
        let part = Claim::Global { name: "part".into(), at: COUNTER + 0x2c, size: 4, offset: 0, within: vec![COUNTER] };
        assert_eq!(check(&code, &part, &[FIELD_READER]), Ok(()));
        let layouts = Layouts::parse("base\tunits[]\th\t\t0\t0x100\t0\t1\t-\nfield\tx\ti\t4\t44\t-\t1\t0\t0\t1\t*\nfield\tid\ti\t4\t0\t-\t1\n");
        let x = layouts.claim("units[]", "x").unwrap();
        assert_eq!(check(&code, &x, &[FIELD_READER]), Ok(()));
        assert!(check(&code, &x, &[UNRELATED]).is_err());
        // Offset 0 can't be told from the record itself.
        assert_eq!(check(&code, &layouts.claim("units[]", "id").unwrap(), &[UNRELATED]), Ok(()));
    }

    #[test]
    fn a_reason_that_rests_on_a_sample_fails() {
        for why in [
            "a city's id, up to the 400 the recorded games hold",
            "0 or 1, as the record of real games has it",
            "the sessions pass 2 to 7 (main_screen_mouse_move, 0x004e0d40)",
            "the install's files have it 0",
        ] {
            assert!(sample_clause(why).is_some(), "{why}");
        }
        for why in [
            "the new game's setup clamps it to 16..362 (game_set_up, 0x0054e140)",
            "the GAME record's flag, which its reader takes unchecked; the install's files are a sample of it",
            "the record's reader takes it unchecked (biq_game_setup_read, 0x005e26e0)",
        ] {
            assert_eq!(sample_clause(why), None, "{why}");
        }
    }

    const OVERRIDES: &str = "[target]\naddress = 0x00404000\nargs = [\"only-of:0,1\", \"int32\"]\nlevel = \"native\"\n";

    fn run(limits: &str, overrides: &str, baseline: &str) -> Outcome {
        run_all(limits, overrides, baseline, "", &BTreeSet::new(), "")
    }

    fn run_with(limits: &str, overrides: &str, baseline: &str, unrecorded: &str, recorded: &BTreeSet<(usize, u32)>) -> Outcome {
        run_all(limits, overrides, baseline, unrecorded, recorded, "")
    }

    fn run_marks(limits: &str, overrides: &str, baseline: &str, reached: &str) -> Outcome {
        run_all(limits, overrides, baseline, "", &BTreeSet::new(), reached)
    }

    fn run_all(limits: &str, overrides: &str, baseline: &str, unrecorded: &str, recorded: &BTreeSet<(usize, u32)>, reached: &str) -> Outcome {
        let code = code();
        let reached = civ3_recomp::reached::parse(reached).unwrap();
        let limits = parse_table(limits).unwrap();
        let unrecorded = parse_table(unrecorded).unwrap();
        let table = parse_table(overrides).unwrap();
        let ovr = overrides::load_table("overrides.toml", &table).unwrap();
        let globals = overrides::globals_of("overrides.toml", &table).unwrap();
        let layouts = Layouts::parse("");
        let t = Tables {
            limits: &limits,
            limits_label: "limits.toml",
            modules: vec![ModuleTable { module: 0, label: "overrides.toml", overrides: &ovr, globals: &globals }],
            baseline,
            layouts: &layouts,
            unrecorded: &unrecorded,
            unrecorded_label: "unrecorded.toml",
            recorded,
            reached: &reached,
            reached_label: "reached.toml",
        };
        check_tables(&code, &t)
    }

    const KEPT_INPUT: &str = "overrides.toml\ttarget:s0\tonly-of:0,1\n";

    #[test]
    fn a_limit_needs_evidence_or_its_baseline_line() {
        let limit = |hi: i64, extra: &str| format!("[\"target:s1\"]\nlo = 0\nhi = {hi}\n{extra}why = \"the ability index, which nothing bounds below 30\"\n");
        let o = run(&limit(30, ""), OVERRIDES, KEPT_INPUT);
        assert_eq!(o.errors, ["limits.toml: [target:s1] (lo=0 hi=30) has no evidence: the addresses of the game's code that bound it"]);
        let kept = format!("{KEPT_INPUT}limits.toml\ttarget:s1\tlo=0 hi=30\n");
        assert!(run(&limit(30, ""), OVERRIDES, &kept).errors.is_empty());
        // A narrowed limit is a new claim.
        let o = run(&limit(7, ""), OVERRIDES, &kept);
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].contains("is lo=0 hi=7 now, lo=0 hi=30 in evidence-baseline.txt"), "{:?}", o.errors);
        // Evidence in a function unrelated to it.
        let o = run(&limit(30, &format!("evidence = [{UNRELATED:#x}]\n")), OVERRIDES, KEPT_INPUT);
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].starts_with("limits.toml: [target:s1]'s evidence: no address is in target"), "{:?}", o.errors);
        // Its caller's push, and the baseline's line left over once it has it.
        let o = run(&limit(30, &format!("evidence = [{CALL_SITE:#x}]\n")), OVERRIDES, &kept);
        assert_eq!(o.errors, ["limits.toml: [target:s1] has evidence now: drop its line of evidence-baseline.txt (--prune)"]);
        assert_eq!(pruned(&kept, &o.stale), KEPT_INPUT);
    }

    #[test]
    fn a_changed_narrowing_needs_evidence() {
        assert!(run("", OVERRIDES, KEPT_INPUT).errors.is_empty());
        let narrower = OVERRIDES.replace("only-of:0,1", "only-of:1");
        let o = run("", &narrower, KEPT_INPUT);
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].contains("[target:s0] is only-of:1 now, only-of:0,1 in evidence-baseline.txt"), "{:?}", o.errors);
        let with = format!("{narrower}evidence = {{ s0 = [{CALL_SITE:#x}] }}\n");
        assert!(run("", &with, "").errors.is_empty());
        // Evidence names only an input it narrows.
        let stray = format!("{OVERRIDES}evidence = {{ s1 = [{CALL_SITE:#x}] }}\n");
        assert!(run("", &stray, KEPT_INPUT).errors[0].contains("has evidence of s1, which is no input it narrows"));
        // A line of a claim that is gone.
        let o = run("", OVERRIDES, &format!("{KEPT_INPUT}overrides.toml\ttarget:s2\tspan:0,7\n"));
        assert_eq!(o.errors, ["evidence-baseline.txt: overrides.toml has no claim target:s2: drop the line (--prune)"]);
    }

    // That no session enters a function is a claim about every way in: its
    // caller's call and the vtable's slot that holds it.
    #[test]
    fn unreached_needs_every_way_in() {
        let code = code();
        let unreached = Claim::Unreached { name: "target".into(), entry: TARGET };
        assert_eq!(check(&code, &unreached, &[CALL_SITE, VTABLE + 4]), Ok(()));
        let e = check(&code, &unreached, &[CALL_SITE]).unwrap_err();
        assert!(e.contains("leaves out ways into target") && e.contains(&format!("{:#010x} (a slot that holds it)", VTABLE + 4)), "{e}");
        let e = check(&code, &unreached, &[VTABLE + 4, TARGET]).unwrap_err();
        assert!(e.contains(&format!("{CALL_SITE:#010x} (in {CALLER:#010x})")), "{e}");
        // A function no other refers to needs an address of its own.
        let unrelated = Claim::Unreached { name: "unrelated".into(), entry: CALLER };
        assert_eq!(check(&code, &unrelated, &[CALLER]), Ok(()));
        assert!(check(&code, &unrelated, &[UNRELATED]).is_err());
    }

    // unrecorded.toml's reason may say that the sessions do not play something, in
    // a clause that starts so, but rests on no sample otherwise.
    #[test]
    fn an_unrecorded_reason_may_say_what_the_sessions_do_not_play() {
        for why in [
            "a network game's host calls it (mp_host, 0x00401000); no session plays a network game",
            "the sessions never load a scenario with its rule set",
        ] {
            assert_eq!(sample_clause_beyond_absence(why), None, "{why}");
        }
        for why in ["the record of real games has no values of it", "no session calls it, as the record has none", "it is 0 in the install's files"] {
            assert!(sample_clause_beyond_absence(why).is_some(), "{why}");
        }
    }

    const ENTRY: &str = "[target]\nwhy = \"the debug menu calls it; no session plays the debug menu\"\n";

    // An entry of unrecorded.toml has every way in, names a hand-written function
    // and one the record has no values of; the baseline keeps one without it.
    #[test]
    fn unrecorded_entries_hold_or_go() {
        let none = BTreeSet::new();
        let evidence = format!("evidence = [{CALL_SITE:#x}, {:#x}]\n", VTABLE + 4);
        assert!(run_with("", OVERRIDES, KEPT_INPUT, &format!("{ENTRY}{evidence}"), &none).errors.is_empty());
        let o = run_with("", OVERRIDES, KEPT_INPUT, &format!("{ENTRY}evidence = [{CALL_SITE:#x}]\n"), &none);
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].starts_with("unrecorded.toml: [target]'s evidence: the evidence leaves out ways into target"), "{:?}", o.errors);
        // A session calls it now.
        let recorded: BTreeSet<(usize, u32)> = [(0, TARGET)].into_iter().collect();
        let o = run_with("", OVERRIDES, KEPT_INPUT, &format!("{ENTRY}{evidence}"), &recorded);
        assert_eq!(o.errors, ["unrecorded.toml: [target] has values in the record of real games now, so a session calls it: drop the entry"]);
        // No longer hand-written.
        let o = run_with("", "[target]\naddress = 0x00404000\nrecompiled = true\n", "", &format!("{ENTRY}{evidence}"), &none);
        assert_eq!(o.errors, ["unrecorded.toml: [target] is no hand-written function of overrides.toml: drop the entry"]);
        // Without a why, or with one that rests on a sample.
        let o = run_with("", OVERRIDES, KEPT_INPUT, &format!("[target]\n{evidence}"), &none);
        assert!(o.errors[0].contains("[target] has no why"), "{:?}", o.errors);
        let o = run_with("", OVERRIDES, KEPT_INPUT, &format!("[target]\nwhy = \"the record has no values of it\"\n{evidence}"), &none);
        assert!(o.errors[0].contains("[target]'s why rests on a sample"), "{:?}", o.errors);
        // The baseline's line of a function without an entry, which goes once a
        // session calls it.
        let kept = format!("{KEPT_INPUT}unrecorded.toml\ttarget\tunreached\n");
        let o = run_with("", OVERRIDES, &kept, "", &none);
        assert!(o.errors.is_empty(), "{:?}", o.errors);
        assert_eq!(o.counts["unrecorded.toml"], (0, 1));
        let o = run_with("", OVERRIDES, &kept, "", &recorded);
        assert_eq!(o.errors, ["evidence-baseline.txt: unrecorded.toml has no claim target: drop the line (--prune)"]);
        let o = run_with("", OVERRIDES, &kept, &format!("{ENTRY}{evidence}"), &none);
        assert_eq!(o.errors, ["unrecorded.toml: [target] has evidence now: drop its line of evidence-baseline.txt (--prune)"]);
    }

    #[test]
    fn a_mark_needs_evidence_of_what_it_is_about() {
        let mark = |key: &str, extra: &str| format!("[\"{key}\"]\n{extra}why = \"its caller pushes 1\"\n");
        let arg = |ev: u32| mark("target:s1", &format!("values = [1]\nevidence = [{ev:#x}]\n"));
        assert!(run_marks("", OVERRIDES, KEPT_INPUT, &arg(CALL_SITE)).errors.is_empty());
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &arg(UNRELATED));
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].starts_with("reached.toml: [target:s1]'s evidence: no address is in target"), "{:?}", o.errors);
        // No baseline holds a mark without evidence.
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &mark("target:s1", "values = [1]\n"));
        assert_eq!(o.errors, ["reached.toml: [target:s1]'s evidence: no evidence"]);
        // A placed mark's evidence bears on each thing it is about.
        let placed = |ev: u32| mark("placed:pushed", &format!("about = [\"target:s0\", \"other:s0\"]\nevidence = [{ev:#x}]\n"));
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &placed(CALL_SITE));
        assert_eq!(o.errors, ["reached.toml: [placed:pushed]'s other:s0 names no function, global, field or kind of the tables"]);
        // The inputs of a kind: one of its functions' is enough.
        let kind = |ev: u32| mark("placed:pushed", &format!("about = [\"kind:int32\"]\nevidence = [{ev:#x}]\n"));
        assert!(run_marks("", OVERRIDES, KEPT_INPUT, &kind(CALL_SITE)).errors.is_empty());
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &kind(UNRELATED));
        assert_eq!(o.errors.len(), 1, "{:?}", o.errors);
        assert!(o.errors[0].starts_with("reached.toml: [placed:pushed]'s evidence of kind:int32: no address is in target"), "{:?}", o.errors);
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &mark("placed:pushed", &format!("about = [\"kind:none\"]\nevidence = [{CALL_SITE:#x}]\n")));
        assert_eq!(o.errors, ["reached.toml: [placed:pushed]'s kind:none names no function, global, field or kind of the tables"]);
        // An input the function does not have.
        let o = run_marks("", OVERRIDES, KEPT_INPUT, &mark("target:s5", &format!("values = [1]\nevidence = [{CALL_SITE:#x}]\n")));
        assert_eq!(o.errors, ["reached.toml: [target:s5] names an input that target does not have in its overrides.toml"]);
        // A kind's evidence only has to be valid.
        assert!(run_marks("", OVERRIDES, KEPT_INPUT, &mark("kind:bool", &format!("values = [1]\nevidence = [{UNRELATED:#x}]\n"))).errors.is_empty());
        // Its why may name the record as a sample, not rest on it.
        let sample = format!("[\"target:s1\"]\nvalues = [1]\nevidence = [{CALL_SITE:#x}]\nwhy = \"its caller pushes 1, which the sessions never reach\"\n");
        assert_eq!(run_marks("", OVERRIDES, KEPT_INPUT, &sample).errors.len(), 1);
        let contrast = sample.replace("which the sessions never reach", "which the sessions, a sample, never reach");
        assert!(run_marks("", OVERRIDES, KEPT_INPUT, &contrast).errors.is_empty());
    }

    #[test]
    fn a_limit_whose_reason_rests_on_the_record_fails() {
        let limits = format!("[\"target:s1\"]\nvalues = [1]\nevidence = [{CALL_SITE:#x}]\nwhy = \"1, as the record of real games has it\"\n");
        let o = run(&limits, OVERRIDES, KEPT_INPUT);
        assert_eq!(o.errors, ["limits.toml: [target:s1]'s why rests on a sample, not on the game's code: \"1, as the record of real games has it\""]);
    }
}

mod one_name_per_address {
    use super::*;
    use civ3_recomp::unique::{Counts, Named, check_metadata, check_sources};

    const TOML: &str = "[globals]\nvtable = { address = 0x405010 }\n[draw]\naddress = 0x404000\nlevel = \"native\"\n";

    fn names(dir: &TempDir, files: &[&str]) -> Res<Named> {
        let mut named = Named::default();
        for (k, text) in files.iter().enumerate() {
            let path = dir.join(&format!("{k}.toml"));
            std::fs::write(&path, text).unwrap();
            named.add_file(&path)?;
        }
        Ok(named)
    }

    fn sources(named: Named, rust: &str, cpp: &str) -> Res<Counts> {
        let img = image(&[]);
        let all = [named, Named::default()];
        check_sources(&all, &[(0, &img)], &[("tables.rs".into(), rust.into())], &[("code.cpp".into(), cpp.into())])
    }

    // overrides.toml gives a function's name to no global, and its entry to none.
    #[test]
    fn a_function_and_a_global_are_two_things() {
        let dir = TempDir::new();
        names(&dir, &[TOML]).unwrap();
        let with = |g: &str| TOML.replace("[draw]", &format!("{g}\n[draw]"));
        assert_err(names(&dir, &[&with("draw = { address = 0x405020 }")]), r"\[draw\] is a function's name and a global's");
        assert_err(names(&dir, &[&with("paint = { address = 0x404000 }")]), r"\[draw\] is at 00404000, which is global paint's address");
    }

    // A second name of a place fails unless it is an alias of the same bytes; the
    // test-only file names the game's places as the game's does.
    #[test]
    fn a_second_name_is_an_alias_or_fails() {
        let dir = TempDir::new();
        let second = TOML.replace("[draw]", "vtable_copy = { address = 0x405010 }\n[draw]");
        assert_err(names(&dir, &[&second]), "globals vtable .* and vtable_copy .* overlap");
        let alias = TOML.replace("[draw]", "vtable_copy = { address = 0x405010, alias = { of = \"vtable\", why = \"folded\" } }\n[draw]");
        names(&dir, &[&alias]).unwrap();
        let other = "[globals]\nother_vtable = { address = 0x405010 }\n";
        assert_err(names(&dir, &[TOML, other]), "other_vtable is 0x00405010, which is vtable too");
        let paint = "[paint]\naddress = 0x404000\nlevel = \"native\"\n";
        assert_err(names(&dir, &[TOML, paint]), "paint is 0x00404000, which is draw too");
        let moved = "[globals]\nvtable = { address = 0x405020 }\n";
        assert_err(names(&dir, &[TOML, moved]), "vtable is 0x00405020, and 0x00405010 has that name too");
        names(&dir, &[TOML, "[globals]\nvtable = { address = 0x405010 }\n"]).unwrap();
    }

    // The tester's tables and the hand-written code's constants name an address as
    // overrides.toml does; the tables give an address one name.
    #[test]
    fn tables_and_constants_name_it_as_overrides_toml_does() {
        let dir = TempDir::new();
        let alias = TOML.replace("[draw]", "vtable_copy = { address = 0x405010, alias = { of = \"vtable\", why = \"folded\" } }\n[draw]");
        let named = || names(&dir, &[&alias]).unwrap();
        sources(named(), "t.stub(0x00404000, \"draw\"); (0x00405010, \"vtable_copy\"), (0x00404100, \"fill\")", "").unwrap();
        assert_err(sources(named(), "t.stub(0x00404000, \"paint\");", ""), "tables.rs:1: paint names 0x00404000, which overrides.toml names draw");
        assert_err(sources(named(), "\n(0x00404100, \"draw\")", ""), "tables.rs:2: draw names 0x00404100, but it is overrides.toml's name of 0x00404000");
        assert_err(sources(named(), "(0x00404100, \"fill\"), (0x00404100, \"clear\")", ""), "clear names 0x00404100, which tables.rs:1 names fill");
        assert_err(sources(named(), "(0x00404100, \"fill\"), (0x00404200, \"fill\")", ""), "fill names 0x00404200, and 0x00404100");
        let cpp = "// paint (0x00404000)\nconstexpr uint32_t draw = 0x00404000, flag = 0x00404800;\nf(0x00404100, \"0x00404000\");\n";
        // overrides.toml's three names and the constant draw.
        assert_eq!(sources(named(), "", cpp).unwrap(), Counts { checked: 4, unnamed: 1, bare: 1 });
        assert_err(sources(named(), "", "constexpr uint32_t paint = 0x00404000;"), "code.cpp:1: paint names 0x00404000, which overrides.toml names draw");
        // A number outside the images is no address.
        sources(named(), "(0x00900000, \"draw\")", "constexpr uint32_t draw = 0x40000000;").unwrap();
    }

    // The metadata's names are superseded where overrides.toml names the address,
    // and are none of its names of other addresses.
    #[test]
    fn metadata_names_are_not_overrides_names_of_others() {
        let dir = TempDir::new();
        let named = names(&dir, &[TOML]).unwrap();
        check_metadata("x.meta", &named, &metadata(&[named_fn(0x404000, "_draw"), named_fn(0x404100, "_fill")])).unwrap();
        assert_err(check_metadata("x.meta", &named, &metadata(&[named_fn(0x404100, "draw")])), "draw at 0x00404100 .overrides.toml's at 0x00404000.");
    }

    fn named_fn(va: u32, name: &str) -> MetaFunction {
        super::named(va, name)
    }
}

mod reached {
    use civ3_recomp::reached::{Form, parse};

    fn test_of(fields: &str) -> civ3_recomp::reached::Test {
        let text = format!("[\"f:s0\"]\n{fields}\nevidence = [0x401000]\nwhy = \"w\"\n");
        parse(&text).unwrap_or_else(|e| panic!("{fields}: {e}"))["f:s0"].test.clone()
    }

    fn passing(fields: &str, probes: &[i64]) -> Vec<i64> {
        let t = test_of(fields);
        probes.iter().copied().filter(|v| t.passes(*v)).collect()
    }

    const PROBES: &[i64] = &[i64::MIN, -0x8000_0001, -0x8000_0000, -32769, -32768, -240, -120, -1, 0, 1, 2, 0x80, 0x180, 120, 0x7fff_ffff, 0x8000_0000, 0xffff_ff88, 0xffff_ffff, 0x1_0000_0000];

    #[test]
    fn the_tests_pass_their_values() {
        assert_eq!(passing("values = [1, 0xffffffff]", PROBES), [1, 0xffff_ffff]);
        assert_eq!(passing("except = [0]", PROBES).len(), PROBES.len() - 1);
        assert_eq!(passing("lo = 0\nhi = 2", PROBES), [0, 1, 2]);
        assert_eq!(passing("hi = -32768", PROBES), [i64::MIN, -0x8000_0001, -0x8000_0000, -32769, -32768]);
        // Signed, a dword's 0xffffffff is -1 and its 0x80000000 the least.
        assert_eq!(passing("signed = true\nlo = -1\nhi = 0", PROBES), [i64::MIN, -1, 0, 0xffff_ffff, 0x1_0000_0000]);
        assert_eq!(passing("signed = true\nlo = 0", &[-1, 0x7fff_ffff, 0x8000_0000]), [0x7fff_ffff]);
        // The wheel's: whole notches of 120 either way, never 0, in a word.
        let wheel = "signed = true\nexcept = [0]\nlo = -32768\nhi = 32767\nmultiple_of = 120";
        assert_eq!(passing(wheel, PROBES), [-240, -120, 120, 0xffff_ff88]);
        assert_eq!(passing("mask = 0xff\nvalues = [0x80]", PROBES), [0x80, 0x180]);
        // A key with the bits of shift, control and alt (0x70000), whatever is above the dword.
        assert_eq!(passing("mask = 0xfff8ffff\nlo = 1\nhi = 0xff", &[0, 1, 0x400ff, 0x100, 0x1_0000_0041, -1]), [1, 0x400ff, 0x1_0000_0041]);
        assert_eq!(passing("only_bits = 0x700ff", &[0, 0xff, 0x100, 0x400ff, -1]), [0, 0xff, 0x400ff]);
        // One of the values, or in the range.
        assert_eq!(passing("values = [0xffffffff]\nlo = 0\nhi = 1", PROBES), [0, 1, 0xffff_ffff]);
        assert_eq!(passing("any = true", PROBES).len(), PROBES.len());
    }

    #[test]
    fn a_mark_says_what_it_is() {
        let ok = |text: &str| parse(text).unwrap_or_else(|e| panic!("{text}: {e}"));
        let marks = ok("[\"g:x\"]\nany = true\nevidence = [1]\nwhy = \"w\"\n[\"kind:k\"]\nvalues = [0]\nevidence = [1]\nwhy = \"w\"\n[\"placed:p\"]\nabout = [\"a|b\"]\nevidence = [1]\nwhy = \"w\"\n");
        assert_eq!(marks.values().map(|m| m.form).collect::<Vec<_>>(), [Form::Global, Form::Kind, Form::Placed]);
        for (text, error) in [
            ("[\"f:s0\"]\nwhy = \"w\"\n", "has no test of its values"),
            ("[\"f:s0\"]\nvalues = [1]\n", "has no why"),
            ("[\"f:s0\"]\nvalue = [1]\nwhy = \"w\"\n", "has value, which no mark has"),
            ("[\"f:s0\"]\nmask = 1\nwhy = \"w\"\n", "has no test of its values"),
            ("[\"g:x\"]\nvalues = [1]\nwhy = \"w\"\n", "any = true and no other test"),
            ("[\"placed:p\"]\nwhy = \"w\"\n", "says what about it is"),
            ("[\"placed:p\"]\nany = true\nabout = [\"g:x\"]\nwhy = \"w\"\n", "its generator decides its values"),
            ("[\"f:s0\"]\nany = true\nabout = [\"g:x\"]\nwhy = \"w\"\n", "only a placed mark has"),
            ("[\"nothing\"]\nany = true\nwhy = \"w\"\n", "is no <function>:<input>"),
        ] {
            let e = parse(text).unwrap_err();
            assert!(e.contains(error), "{text}: {e}");
        }
    }
}

mod waits {
    use super::*;
    use civ3_recomp::overrides::{Wait, WaitKind, check_waits};
    use civ3_recomp::report::{check_waits_named, definitions_of, without_comments};

    const CLOCK2: u32 = DATA + 4;
    const SPIN: u32 = TEXT + 6;

    /// `mov edi, [IAT_SLOT]`, then the cycle at SPIN: `call edi`, `cmp eax, 32h`,
    /// `jbe SPIN` with `body` before the compare; then `ret`.
    fn spinner(body: &[u8]) -> Program {
        let mut code = cat(&[b"\x8b\x3d", &le(&[IAT_SLOT as i64]), b"\xff\xd7", body, b"\x83\xf8\x32"]);
        let back = (SPIN as i64 - (TEXT as i64 + code.len() as i64 + 2)) as i8;
        code.extend_from_slice(&[0x76, back as u8, 0xc3]);
        let mut img = image(&[(TEXT, code)]);
        img.imports.push(Import::new("winmm.dll", "timeGetTime", CLOCK2));
        let mut prog = Program::new(img, &Metadata::default()).unwrap();
        prog.discover().unwrap();
        prog
    }

    fn waiting(spin: &[u32], clock: &str, recompiled: bool) -> Override {
        Override {
            recompiled,
            level: if recompiled { String::new() } else { "native".into() },
            waits: vec![Wait { name: "tick".into(), blocks: spin.to_vec(), kind: WaitKind::Spin { clock: clock.into() }, why: "nothing".into() }],
            ..Override::new("helper", TEXT, "none")
        }
    }

    #[track_caller]
    fn refused(prog: &Program, ov: &Override, why: &str) {
        assert_err(check_waits(prog, [ov]), &format!("override helper: its wait tick {why}"));
    }

    #[test]
    fn a_pure_cycle_is_proven() {
        let prog = spinner(b"");
        assert_eq!(check_waits(&prog, [&waiting(&[SPIN], "GetTickCount", false)]).unwrap(), Tokens { spins: vec![("helper_tick".to_string(), SPIN)], rounds: vec![] });
        // call [IAT_SLOT] too, and a cycle of two blocks: SPIN: call [slot]; cmp; ja OUT;
        // jmp SPIN; OUT: ret.
        let mut code = cat(&[b"\x90\x90\x90\x90\x90\x90", b"\xff\x15", &le(&[IAT_SLOT as i64]), b"\x83\xf8\x32\x77\x02"]);
        code.extend_from_slice(&[0xeb, (SPIN as i64 - (TEXT as i64 + code.len() as i64 + 2)) as i8 as u8, 0xc3]);
        let mut prog = program(&[(TEXT, code)]);
        prog.discover().unwrap();
        let second = TEXT + 0x11;
        assert_eq!(check_waits(&prog, [&waiting(&[SPIN, second], "GetTickCount", false)]).unwrap().spins[0].1, SPIN);
        refused(&prog, &waiting(&[second, SPIN, TEXT], "GetTickCount", false), &format!("has no edge from {SPIN:08x} to {TEXT:08x}"));
        // The names header has its token, made by Proven alone.
        let text = overrides::tokens_section(&Tokens { spins: vec![("helper_tick".into(), SPIN)], rounds: vec![] }, "civ3");
        assert!(text.contains(&format!("struct Proven {{\n\tstatic constexpr platform::timer::Spin helper_tick{{0x{SPIN:08x}u}};\n}};")), "{text}");
    }

    #[test]
    fn a_second_call_is_refused() {
        refused(&spinner(b"\xff\xd7"), &waiting(&[SPIN], "GetTickCount", false), "queries GetTickCount 2 times a round, not once");
        // call [timeGetTime's slot]: another import.
        let other = cat(&[b"\xff\x15", &le(&[CLOCK2 as i64])]);
        refused(&spinner(&other), &waiting(&[SPIN], "GetTickCount", false), &format!("has {:08x} call, a call of other than GetTickCount's slot", SPIN + 2));
        // The cycle's call is of GetTickCount, not of the clock it names.
        refused(&spinner(b""), &waiting(&[SPIN], "timeGetTime", false), &format!("has {SPIN:08x} call, a call of other than timeGetTime's slot"));
        refused(&spinner(b""), &waiting(&[SPIN], "Sleep", false), "polls Sleep, which the image imports 0 times, not once");
    }

    #[test]
    fn a_memory_write_is_refused() {
        // mov [NOT_CODE], eax
        let store = cat(&[b"\xa3", &le(&[NOT_CODE as i64])]);
        refused(&spinner(&store), &waiting(&[SPIN], "GetTickCount", false), &format!("has {:08x} mov, which writes memory", SPIN + 2));
        // push eax: a write of the stack.
        refused(&spinner(b"\x50"), &waiting(&[SPIN], "GetTickCount", false), &format!("has {:08x} push, which writes memory", SPIN + 2));
        // lodsb, a string instruction; fstp st(1), an x87 store.
        refused(&spinner(b"\xac"), &waiting(&[SPIN], "GetTickCount", false), &format!("has {:08x} lodsb, a string, I/O or x87 store instruction", SPIN + 2));
        refused(&spinner(b"\xdd\xd9"), &waiting(&[SPIN], "GetTickCount", false), &format!("has {:08x} fstp, a string, I/O or x87 store instruction", SPIN + 2));
    }

    #[test]
    fn a_missing_edge_is_refused() {
        let prog = spinner(b"");
        refused(&prog, &waiting(&[TEXT], "GetTickCount", false), &format!("has no edge from {TEXT:08x} to {TEXT:08x}"));
        refused(&prog, &waiting(&[SPIN + 2], "GetTickCount", false), &format!("names {:08x}, which starts no block", SPIN + 2));
        refused(&prog, &waiting(&[SPIN, SPIN], "GetTickCount", false), &format!("names {SPIN:08x} twice"));
        refused(&prog, &waiting(&[SPIN], "GetTickCount", true), "is of a recompiled function");
    }

    #[test]
    fn a_register_written_elsewhere_is_refused() {
        // mov edi, [slot]; test esi, esi; jz L; mov edi, esi; L: call edi; cmp eax, 32h;
        // jbe L; ret: another value of edi reaches the call.
        let code = cat(&[b"\x8b\x3d", &le(&[IAT_SLOT as i64]), b"\x85\xf6\x74\x02\x8b\xfe\xff\xd7\x83\xf8\x32\x76\xf9\xc3"]);
        let mut prog = program(&[(TEXT, code)]);
        prog.discover().unwrap();
        let call = TEXT + 0xc;
        refused(&prog, &waiting(&[call], "GetTickCount", false), &format!("has {call:08x} call, a call of other than GetTickCount's slot"));
        // L: call edi; cmp eax, 32h; jbe L; ret: the caller's edi.
        let mut prog = program(&[(TEXT, b"\xff\xd7\x83\xf8\x32\x76\xf9\xc3".to_vec())]);
        prog.discover().unwrap();
        refused(&prog, &waiting(&[TEXT], "GetTickCount", false), &format!("has {TEXT:08x} call, a call of other than GetTickCount's slot"));
        // mov eax, [slot]; L: call eax; ...: the call itself writes eax, as callees do.
        let code = cat(&[b"\xa1", &le(&[IAT_SLOT as i64]), b"\xff\xd0\x83\xf8\x32\x76\xf9\xc3"]);
        let mut prog = program(&[(TEXT, code)]);
        prog.discover().unwrap();
        refused(&prog, &waiting(&[TEXT + 5], "GetTickCount", false), &format!("has {:08x} call, a call of other than GetTickCount's slot", TEXT + 5));
    }

    #[test]
    fn state_carried_in_registers_is_refused() {
        let w = waiting(&[SPIN], "GetTickCount", false);
        // SPIN: call edi; inc ebx; cmp ebx, 400; jae OUT; B: cmp eax, 32h; jbe SPIN;
        // OUT: ret: a count of the rounds, which leaves at 400 whatever the clock says.
        let code = cat(&[b"\x8b\x3d", &le(&[IAT_SLOT as i64]), b"\xff\xd7\x43\x81\xfb\x90\x01\x00\x00\x73\x05\x83\xf8\x32\x76\xf0\xc3"]);
        let mut prog = program(&[(TEXT, code)]);
        prog.discover().unwrap();
        refused(&prog, &waiting(&[SPIN, TEXT + 0x11], "GetTickCount", false), &format!("has {:08x} inc, which reads ebx before the round writes it", SPIN + 2));
        // adc ecx, 0: the carry that the round's compare left in the round before.
        refused(&spinner(b"\x83\xd1\x00"), &w, &format!("has {:08x} adc, which reads cf before the round writes it", SPIN + 2));
        // mov bl, 1; mov ecx, ebx; mov ebx, eax: the round writes bl alone before it
        // reads ebx, whose upper bytes the round before wrote.
        refused(&spinner(b"\xb3\x01\x8b\xcb\x8b\xd8"), &w, &format!("has {:08x} mov, which reads ebx before the round writes it", SPIN + 4));
        // ... and with all of ebx written first it carries nothing: mov ebx, 1; mov ecx, ebx; mov ebx, eax.
        check_waits(&spinner(b"\xbb\x01\x00\x00\x00\x8b\xcb\x8b\xd8"), [&w]).unwrap();
        // fld1: the x87.
        refused(&spinner(b"\xd9\xe8"), &w, &format!("has {:08x} fld1, which moves the x87 stack", SPIN + 2));
        // lea esp, [esp]: esp written by other than the call.
        refused(&spinner(b"\x8d\x24\x24"), &w, &format!("has {:08x} lea, which writes esp", SPIN + 2));
        // mov eax, fs:[0]: a segment other than a memory operand's default.
        refused(&spinner(b"\x64\xa1\x00\x00\x00\x00"), &w, &format!("has {:08x} mov, which uses fs", SPIN + 2));
        // The jbe after the call and before the compare reads flags the round has not written.
        let code = cat(&[b"\x8b\x3d", &le(&[IAT_SLOT as i64]), b"\xff\xd7\x76\x00\x83\xf8\x32\x76\xf7\xc3"]);
        let mut prog = program(&[(TEXT, code)]);
        prog.discover().unwrap();
        refused(&prog, &waiting(&[SPIN, SPIN + 4], "GetTickCount", false), &format!("has {:08x} jbe, which reads cf, zf before the round writes it", SPIN + 2));
    }

    #[test]
    fn tokens_are_named_once_where_their_function_is() {
        use civ3_recomp::module::EXE;
        let src = TempDir::new();
        std::fs::create_dir_all(src.join("ui")).unwrap();
        let write = |name: &str, text: &str| std::fs::write(src.join(name), text).unwrap();
        let good = "CIV3_ADAPTER(helper, x);\nvoid f(rc::Cpu& c) {\n\t// wait_until's Spin, in a comment\n\tplatform_at<platform::timer::wait_until>(c, 0, civ3::spins::Proven::helper_tick,\n\t\tlast + 51);\n}\n";
        write("ui/a.cpp", good);
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\n");
        let ovr: Overrides = [(TEXT, waiting(&[SPIN], "GetTickCount", false)), (TEXT + 0x10, Override { level: "native".into(), ..Override::new("other", TEXT + 0x10, "none") })]
            .into_iter()
            .collect();
        let check = || check_waits_named("overrides.toml", src.path(), &EXE, &ovr, &definitions_of(src.path(), &EXE).unwrap());
        check().unwrap();
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nauto t = civ3::spins::Proven::helper_tick;\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names spins::Proven::helper_tick, which only the file that defines helper may name");
        assert_err(check(), r"spins::Proven::helper_tick, helper's wait, is named 2 times in civ3/, not once");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nvoid g(rc::Cpu& c) { platform::timer::wait_until(c, t, 5); }\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names wait_until without a token of a proven wait in its statement");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nconst auto s = platform::timer::Spin(5);\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names Spin, the waits' tokens' type");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nint k = civ3::spins::Proven::other_tick;\n");
        assert_err(check(), r"names spins::Proven::other_tick, which no wait of overrides.toml is");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\n");
        write("ui/a.cpp", "CIV3_ADAPTER(helper, x);\n");
        assert_err(check(), r"is named 0 times in civ3/, not once");
        assert_eq!(without_comments("a // b\nc /* d\ne */ f \"//\" '/'"), "a \nc \n  f \"//\" '/'");
    }

    // Rounds (overrides::check_round): cycles that redraw, of the shape of the
    // victory screen's and the ranking's runs, with helpers to call: F returns
    // with `ret`, G with `ret 4`, H with either (its pops not known), X never.
    const F: u32 = TEXT + 0x100;
    const G: u32 = TEXT + 0x110;
    const H: u32 = TEXT + 0x120;
    const X: u32 = TEXT + 0x130;
    /// The round's first block in rounder's code.
    const ROUND: u32 = TEXT + 4;

    fn call_at(ip: u32, target: u32) -> Vec<u8> {
        cat(&[b"\xe8", &rel32(ip, 5, target)])
    }

    /// `mov esi, ecx; xor ebx, ebx`, then the cycle at ROUND: `head`, the
    /// screen's refresh and present (`call [eax+124h]`, `call [edx+128h]` with
    /// ecx its `this`), `call F`, `body` (given where it starts), and the test of
    /// its done (`cmp [esi+57Ch], ebx; jz ROUND`); then `ret`.
    fn rounder(head: &[u8], body: impl Fn(u32) -> Vec<u8>) -> Program {
        let mut code = cat(&[b"\x8b\xf1\x33\xdb", head, b"\x8b\x06\x8b\xce\xff\x90\x24\x01\x00\x00\x8b\x16\x8b\xce\xff\x92\x28\x01\x00\x00"]);
        let at = TEXT + code.len() as u32;
        code.extend(call_at(at, F));
        let at = TEXT + code.len() as u32;
        code.extend(body(at));
        code.extend_from_slice(b"\x39\x9e\x7c\x05\x00\x00");
        let back = (ROUND as i64 - (TEXT as i64 + code.len() as i64 + 2)) as i8;
        code.extend_from_slice(&[0x74, back as u8, 0xc3]);
        let helpers = [(F, b"\xc3".to_vec()), (G, b"\xc2\x04\x00".to_vec()), (H, b"\x85\xc0\x74\x01\xc3\xc2\x04\x00".to_vec()), (X, b"\xeb\xfe".to_vec())];
        let mut all = vec![(TEXT, code)];
        all.extend(helpers);
        let mut prog = program_with(&all, &[MetaFunction { entry: X, name: None, noreturn: true }]);
        prog.discover().unwrap();
        prog
    }

    fn redrawing(blocks: &[u32]) -> Override {
        Override {
            level: "native".into(),
            waits: vec![Wait { name: "frame".into(), blocks: blocks.to_vec(), kind: WaitKind::Round, why: "nothing".into() }],
            ..Override::new("helper", TEXT, "none")
        }
    }

    #[track_caller]
    fn round_refused(prog: &Program, why: &str) {
        assert_err(check_waits(prog, [&redrawing(&[ROUND])]), &format!("override helper: its wait frame {why}"));
    }

    #[test]
    fn rounds_of_the_screens_shape_are_proven() {
        // The victory screen's: one block, its pumps two direct calls.
        let prog = rounder(b"", |at| call_at(at, F));
        assert_eq!(check_waits(&prog, [&redrawing(&[ROUND])]).unwrap(), Tokens { spins: vec![], rounds: vec![("helper_frame".to_string(), ROUND)] });
        // The ranking's: L1: cmp [esi+0B81h], bl; jnz OUT; L2: the refresh, the
        // present, two calls, cmp [esi+0B80h], bl; jz L1; OUT: ret.
        let mut code = b"\x8b\xf1\x33\xdb".to_vec();
        let l1 = TEXT + code.len() as u32;
        code.extend_from_slice(b"\x38\x9e\x81\x0b\x00\x00\x75\x00");
        let l2 = TEXT + code.len() as u32;
        code.extend_from_slice(b"\x8b\x06\x8b\xce\xff\x90\x24\x01\x00\x00\x8b\x16\x8b\xce\xff\x92\x28\x01\x00\x00");
        for _ in 0..2 {
            let at = TEXT + code.len() as u32;
            code.extend(call_at(at, F));
        }
        code.extend_from_slice(b"\x38\x9e\x80\x0b\x00\x00");
        let back = (l1 as i64 - (TEXT as i64 + code.len() as i64 + 2)) as i8;
        code.extend_from_slice(&[0x74, back as u8]);
        let out = TEXT + code.len() as u32;
        code.push(0xc3);
        code[(l2 - TEXT - 1) as usize] = (out - l2) as u8;
        let mut prog = program_with(&[(TEXT, code), (F, b"\xc3".to_vec())], &[]);
        prog.discover().unwrap();
        assert_eq!(check_waits(&prog, [&redrawing(&[l1, l2])]).unwrap().rounds, vec![("helper_frame".to_string(), l1)]);
        // A cdecl call's argument pushed and popped by add esp, a stdcall's by its ret.
        check_waits(&rounder(b"", |at| cat(&[b"\x50", &call_at(at + 1, F), b"\x83\xc4\x04"])), [&redrawing(&[ROUND])]).unwrap();
        check_waits(&rounder(b"", |at| cat(&[b"\x50", &call_at(at + 1, G)])), [&redrawing(&[ROUND])]).unwrap();
        // A read of the caller's frame above esp, which the cycle never writes.
        check_waits(&rounder(b"", |_| b"\x8b\x44\x24\x10".to_vec()), [&redrawing(&[ROUND])]).unwrap();
    }

    #[test]
    fn a_round_that_counts_its_passes_is_refused() {
        // inc ebx: a count in a register, which the round's test reads.
        round_refused(&rounder(b"", |_| b"\x43".to_vec()), &format!("has {:08x} inc, which reads ebx before the round writes it", TEXT + 0x1d));
        // inc dword ptr [esp+10h]: a count in memory.
        round_refused(&rounder(b"", |_| b"\xff\x44\x24\x10".to_vec()), &format!("has {:08x} inc, which writes memory", TEXT + 0x1d));
        // mov [esi+10h], eax: a write of the screen.
        round_refused(&rounder(b"", |_| b"\x89\x46\x10".to_vec()), &format!("has {:08x} mov, which writes memory", TEXT + 0x1d));
        // adc ecx, 0 first in the round: the carry the round before left.
        round_refused(&rounder(b"\x83\xd1\x00", |_| Vec::new()), &format!("has {ROUND:08x} adc, which reads cf before the round writes it"));
        // mov edi, ebx; ... inc edi: edi written in the round only after it is read.
        round_refused(&rounder(b"\x47", |_| Vec::new()), &format!("has {ROUND:08x} inc, which reads edi before the round writes it"));
        // fld1: the x87.
        round_refused(&rounder(b"", |_| b"\xd9\xe8".to_vec()), &format!("has {:08x} fld1, which moves the x87 stack", TEXT + 0x1d));
        // lodsb, a string instruction.
        round_refused(&rounder(b"", |_| b"\xac".to_vec()), &format!("has {:08x} lodsb, a string, I/O or x87 store instruction", TEXT + 0x1d));
    }

    #[test]
    fn a_round_that_moves_esp_is_refused() {
        // push eax, left: esp 4 below where the round began.
        round_refused(&rounder(b"", |_| b"\x50".to_vec()), "leaves esp 4 bytes below where the round started");
        // Two pushed, one popped by G's ret 4.
        round_refused(&rounder(b"", |at| cat(&[b"\x50\x50", &call_at(at + 2, G)])), "leaves esp 4 bytes below where the round started");
        // add esp, 4 alone: above where it began, into the caller's frame.
        round_refused(&rounder(b"", |_| b"\x83\xc4\x04".to_vec()), &format!("has {:08x} add, which leaves esp 4 bytes above where the round started", TEXT + 0x1d));
        // pop ecx, sub esp, 4, lea esp, [esp+4].
        for body in [&b"\x59"[..], b"\x83\xec\x04", b"\x8d\x64\x24\x04"] {
            round_refused(&rounder(b"", |_| body.to_vec()), &format!("has {:08x} [a-z]+, which writes esp other than by a push, a call or add esp", TEXT + 0x1d));
        }
        // H, whose rets pop 0 and 4.
        round_refused(&rounder(b"", |at| call_at(at, H)), &format!("has {:08x} call, a call whose callee's pops are not known", TEXT + 0x1d));
        // push eax; call [eax+8]: a call through a pointer with an argument.
        round_refused(&rounder(b"", |_| b"\x50\xff\x50\x08".to_vec()), &format!("has {:08x} call, a call through a pointer with 4 bytes of arguments", TEXT + 0x1e));
        // mov eax, [esp-4]: dead stack.
        round_refused(&rounder(b"", |_| b"\x8b\x44\x24\xfc".to_vec()), &format!("has {:08x} mov, which reads below esp", TEXT + 0x1d));
    }

    #[test]
    fn a_round_that_leaves_is_refused() {
        // call X, which never returns, cuts the cycle: no block starts at its back edge's target.
        assert_err(check_waits(&rounder(b"", |at| call_at(at, X)), [&redrawing(&[ROUND])]), &format!("override helper: its wait frame names {ROUND:08x}, which starts no block"));
        // A spin's proof is not a round's: a direct call in a spin.
        let w = waiting(&[SPIN], "GetTickCount", false);
        refused(&spinner(&call_at(SPIN + 2, F)), &w, &format!("has {:08x} call, which calls or jumps away", SPIN + 2));
        // The declared blocks of a round as for a spin.
        let prog = rounder(b"", |_| Vec::new());
        assert_err(check_waits(&prog, [&redrawing(&[ROUND, ROUND])]), &format!("names {ROUND:08x} twice"));
        assert_err(check_waits(&prog, [&redrawing(&[TEXT])]), &format!("has no edge from {TEXT:08x} to {TEXT:08x}"));
        assert_err(check_waits(&prog, [&Override { recompiled: true, level: String::new(), ..redrawing(&[ROUND]) }]), "is of a recompiled function");
    }

    /// The ranking's run's shape: the clock in edi and the phases' count in ebp
    /// before the loops; O1: `cmp [esi+0B8Ch], ebp; jge EXIT`; O2: the phase's
    /// start, `mov [esi+0B80h], bl; call edi; mov [esi+0B88h], eax; mov al,
    /// [esi+0B80h]; cmp al, bl; jnz O3`; the cycle, L1: `cmp [esi+0B81h], bl; jnz
    /// O3` and L2: the refresh, the present, two calls of F, `cmp [esi+0B80h],
    /// bl; jz L1`; O3: `extra`, then the phase moved on in memory, `mov ecx,
    /// [esi+0B8Ch]; mov al, [esi+0B81h]; inc ecx; cmp al, bl; mov [esi+0B8Ch],
    /// ecx; jz O1`; EXIT: ret. The cycle's blocks, L1 and L2.
    fn ranking(extra: &[u8]) -> (Program, u32, u32) {
        let o1 = TEXT + 15;
        let o2 = o1 + 8;
        let l1 = o2 + 24;
        let l2 = l1 + 8;
        let o3 = l2 + 38;
        let exit = o3 + 23 + extra.len() as u32;
        let rel = |from_end: u32, to: u32| (to as i64 - from_end as i64) as i8 as u8;
        let mut code = cat(&[b"\x8b\xf1\x33\xdb\x8b\x3d", &le(&[IAT_SLOT as i64]), b"\xbd\x03\x00\x00\x00"]);
        code.extend_from_slice(b"\x39\xae\x8c\x0b\x00\x00\x7d");
        code.push(rel(o2, exit));
        code.extend_from_slice(b"\x88\x9e\x80\x0b\x00\x00\xff\xd7\x89\x86\x88\x0b\x00\x00\x8a\x86\x80\x0b\x00\x00\x3a\xc3\x75");
        code.push(rel(l1, o3));
        code.extend_from_slice(b"\x38\x9e\x81\x0b\x00\x00\x75");
        code.push(rel(l2, o3));
        code.extend_from_slice(b"\x8b\x06\x8b\xce\xff\x90\x24\x01\x00\x00\x8b\x16\x8b\xce\xff\x92\x28\x01\x00\x00");
        for k in 0..2 {
            code.extend(call_at(l2 + 20 + 5 * k, F));
        }
        code.extend_from_slice(b"\x38\x9e\x80\x0b\x00\x00\x74");
        code.push(rel(o3, l1));
        code.extend_from_slice(extra);
        code.extend_from_slice(b"\x8b\x8e\x8c\x0b\x00\x00\x8a\x86\x81\x0b\x00\x00\x41\x3a\xc3\x89\x8e\x8c\x0b\x00\x00\x74");
        code.push(rel(exit, o1));
        code.push(0xc3);
        assert_eq!(TEXT + code.len() as u32, exit + 1);
        let mut prog = program_with(&[(TEXT, code), (F, b"\xc3".to_vec())], &[]);
        prog.discover().unwrap();
        (prog, l1, l2)
    }

    #[test]
    fn every_way_round_is_proven() {
        // The ranking's: the phases' loop around the cycle counts in memory.
        let (prog, l1, l2) = ranking(b"");
        assert_eq!(check_waits(&prog, [&redrawing(&[l1, l2])]).unwrap().rounds, vec![("helper_frame".to_string(), l1)]);
        let o3 = l2 + 38;
        let refused_round = |extra: &[u8], why: &str| {
            let (prog, l1, l2) = ranking(extra);
            assert_err(check_waits(&prog, [&redrawing(&[l1, l2])]), &format!("override helper: its wait frame {why}"));
        };
        // inc ebp: the phases counted in a register, which O1 compares.
        refused_round(b"\x45", &format!("has {o3:08x} inc, which reads ebp\\[0:7\\] that a way round through the loops the cycle is in"));
        // mov [esi+10h], eax: eax that the cycle's last call left.
        refused_round(b"\x89\x46\x10", &format!("has {o3:08x} mov, which reads eax\\[0:7\\] that a way round"));
        // fld1: the x87 stack moved outside the cycle.
        refused_round(b"\xd9\xe8", &format!("has {o3:08x} fld1, which moves the x87 stack"));
        // sub esp, 4: esp moved on the way round.
        refused_round(b"\x83\xec\x04", &format!("(comes back to {l1:08x} from [0-9a-f]+ with esp 4 bytes from where the round started|reaches {o3:08x} with esp at two depths, 0 and 4 bytes below)"));
        // push eax: an argument for the phase's start's call through edi.
        refused_round(b"\x50", &format!("has {:08x} call, a call through a pointer with 4 bytes of arguments", TEXT + 15 + 8 + 6));
        // mov eax, fs:[0]: a segment register outside the cycle.
        refused_round(b"\x64\xa1\x00\x00\x00\x00", &format!("has {o3:08x} mov, which uses fs"));
        // A memory write outside the cycle is the repeat check's to see.
        let (prog, l1, l2) = ranking(b"\xff\x86\x00\x01\x00\x00");
        check_waits(&prog, [&redrawing(&[l1, l2])]).unwrap();
    }

    #[test]
    fn a_wait_is_a_spin_or_a_round() {
        let load = |wait: &str| overrides::load_table("o.toml", &parse_table(&format!("[f]\naddress = 0x401000\nlevel = \"native\"\nwaits.w = {wait}\n")).unwrap());
        let ov = load("{ round = [0x401004], why = \"a click\" }").unwrap();
        assert_eq!(ov.get(&0x401000).unwrap().waits[0].kind, WaitKind::Round);
        let ov = load("{ spin = [0x401004], clock = \"timeGetTime\", why = \"a tick\" }").unwrap();
        assert_eq!(ov.get(&0x401000).unwrap().waits[0].kind, WaitKind::Spin { clock: "timeGetTime".into() });
        assert_err(load("{ spin = [0x401004], round = [0x401004], clock = \"timeGetTime\", why = \"x\" }"), "both a spin and a round");
        assert_err(load("{ why = \"x\" }"), r"not \{ spin = ");
        assert_err(load("{ round = [0x401004], clock = \"timeGetTime\", why = \"x\" }"), r"not \{ spin = ");
        assert_err(load("{ round = [0x401004] }"), r"not \{ spin = ");
    }

    #[test]
    fn round_tokens_are_named_once_where_their_function_is() {
        use civ3_recomp::module::EXE;
        let src = TempDir::new();
        std::fs::create_dir_all(src.join("ui")).unwrap();
        let write = |name: &str, text: &str| std::fs::write(src.join(name), text).unwrap();
        write("ui/a.cpp", "CIV3_ADAPTER(helper, x);\nvoid f(rc::Cpu& c) {\n\t// frame_wait's Round\n\tplatform_at<platform::window::frame_wait>(c, 0, rounds::Proven::helper_frame, [&](uint32_t t) { return still(t); });\n}\n");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\n");
        let ovr: Overrides = [(TEXT, redrawing(&[ROUND])), (TEXT + 0x10, Override { level: "native".into(), ..Override::new("other", TEXT + 0x10, "none") })]
            .into_iter()
            .collect();
        let check = || check_waits_named("overrides.toml", src.path(), &EXE, &ovr, &definitions_of(src.path(), &EXE).unwrap());
        check().unwrap();
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nauto t = civ3::rounds::Proven::helper_frame;\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names rounds::Proven::helper_frame, which only the file that defines helper may name");
        assert_err(check(), r"rounds::Proven::helper_frame, helper's wait, is named 2 times in civ3/, not once");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nvoid g(rc::Cpu& c) { platform::window::frame_wait(c, t, s); }\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names frame_wait without a token of a proven wait in its statement");
        // A spin's token is not a round's.
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nvoid g(rc::Cpu& c) { platform::window::frame_wait(c, spins::Proven::helper_frame, s); }\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names frame_wait without a token of a proven wait in its statement");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\nconst auto r = platform::window::Round(5);\n");
        assert_err(check(), r"civ3/ui/b.cpp:2 names Round, the waits' tokens' type");
        write("ui/b.cpp", "CIV3_ADAPTER(other, y);\n");
        write("ui/a.cpp", "CIV3_ADAPTER(helper, x);\n");
        assert_err(check(), r"rounds::Proven::helper_frame, helper's wait, is named 0 times in civ3/, not once");
    }

    #[test]
    fn recompiled_and_hand_written_declarations_match_overrides() {
        use civ3_recomp::module::EXE;
        use civ3_recomp::report::check_declarations;
        let src = TempDir::new();
        std::fs::create_dir_all(src.join("include/civ3")).unwrap();
        std::fs::create_dir_all(src.join("net")).unwrap();
        let write = |name: &str, text: &str| std::fs::write(src.join(name), text).unwrap();
        write(
            "include/civ3/override.h",
            "// CIV3_RECOMPILED(ignored)\n#define CIV3_RECOMPILED(name) void civ3_##name(rc::Cpu&);\n#define CIV3_HAND_WRITTEN(name) void civ3_##name(rc::Cpu&);\n",
        );
        write("net/a.cpp", "CIV3_RECOMPILED(orig);\nCIV3_HAND_WRITTEN(hand);\nconst char* s = \"CIV3_RECOMPILED(missing)\";\n");
        let ovr: Overrides = [
            (TEXT, Override { recompiled: true, ..Override::new("orig", TEXT, "none") }),
            (TEXT + 0x10, Override { level: "native".into(), ..Override::new("hand", TEXT + 0x10, "none") }),
        ]
        .into_iter()
        .collect();
        let check = || check_declarations("overrides.toml", src.path(), &EXE, &ovr);
        check().unwrap();
        write("net/a.cpp", "CIV3_RECOMPILED(hand);\n");
        assert_err(check(), r"civ3/net/a.cpp:1 declares CIV3_RECOMPILED\(hand\), which is hand-written in overrides.toml");
        write("net/a.cpp", "CIV3_RECOMPILED (hand);\n");
        assert_err(check(), r"civ3/net/a.cpp:1 declares CIV3_RECOMPILED\(hand\), which is hand-written in overrides.toml");
        write("net/a.cpp", "CIV3_HAND_WRITTEN(orig);\n");
        assert_err(check(), r"civ3/net/a.cpp:1 declares CIV3_HAND_WRITTEN\(orig\), which is recompiled in overrides.toml");
        write("net/a.cpp", "CIV3_RECOMPILED(missing);\n");
        assert_err(check(), r"civ3/net/a.cpp:1 declares CIV3_RECOMPILED\(missing\), which overrides.toml doesn't list");
    }
}
