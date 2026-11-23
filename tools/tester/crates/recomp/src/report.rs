//! How far the readable source has got (docs/ARCHITECTURE.md, "Levels of
//! hand-written code"): Civ3Conquests.exe's functions and instruction bytes by
//! level and area, and the frontier.
//!
//! ```text
//! recomp report ../game_gog/Conquests/Civ3Conquests.exe [--frontier N] [--list N|all]
//!     [--out report.bin] [--functions functions.tsv] [--check]
//! ```
//!
//! jgl.dll's is the same from its own files (module.rs: jgl/overrides.toml,
//! once it has hand-written code, and data/jgl-areas.toml): its areas are the C
//! runtime, libpng and zlib, and its own code, and its subsystems are the parts
//! of its code that the areas file gives by address (libraries::parts), every
//! function in one, so it has no shared or none rows. What follows says it of
//! the exe.
//!
//! A function is hand-written at its level (civ3/overrides.toml) or recompiled.
//! Its area is that of the library whose entries reach it (data/areas.toml); the
//! engine's within the engine's run of code; for a hand-written one, the folder
//! of civ3/ that defines it; otherwise the C runtime's within its run of code,
//! its function's for an exception-handling funclet, and the game's or the
//! engine's for the rest, which are interleaved and not told apart. The libraries
//! that an issue drops are listed apart and left out of the totals. Import thunks
//! are not functions here, and nor are the strays of overrides.toml, data that
//! the scan for code pointers takes for entries. A function's bytes are those of
//! the instructions of its CFG, so code that two functions share counts in both.
//!
//! The game's code (the game's area and the game's or the engine's) is also
//! counted by subsystem (data/areas.toml, libraries::subsystems): a function is
//! in the subsystem whose seeds dominate it, the nearest of them on every path to
//! it from the program's roots; the rest is shared, where those paths all go
//! through some subsystem's code (libraries::shared), or in none.
//!
//! Under each subsystem's row, and under shared and none, the text lists the
//! largest of its recompiled functions but the funclets (--list), marking those
//! that nothing reaches in the hand-written build, those whose callers and
//! address takers are all hand-written, and those that only data holds. What
//! reaches a function is a walk from the entry point, the exports, the functions
//! whose addresses data holds and the `recompiled = true` entries that civ3/
//! names, through the calls, tail jumps and taken addresses of recompiled
//! functions; a hand-written function's original code no longer runs, so the
//! walk stops at it. --functions writes a line for every function. Each row has
//! `done` or `rest` in data/areas.toml, and --check, instead of the text, fails
//! on a reached function of a done row, on a dropped library's trap or dropped
//! function that a reached recompiled function (but a funclet) calls or takes, or
//! that a data slot holds, unless the library's `waivers` give the reason nothing
//! reaches it so (by its address, or by the runs of data that hold it, `held`),
//! and on a waiver of one that nothing does, and prints the rest's issues.
//!
//! Before any of it, the report refuses a hand-written function of the C
//! runtime's code without `needed_by`, and a `needed_by` that the code and the
//! original's calls don't bear out (check_needed_by).
//!
//! The frontier is the recompiled functions whose direct callees are all
//! hand-written: those that call nothing among them, and those whose indirect
//! calls are marked, as their callees are not known.
//!
//! The platform boundary is the exe's imports: for each, the recompiled functions
//! that call it (through its IAT slot, by a call, a tail jump, a load of the slot
//! into a register or a call of an import thunk) and the files of civ3/ whose
//! hand-written code calls it through its slot (civ3::imports::<name>, which
//! civ3::call_import and civ3::import_at take, or which the code reads to call),
//! and apart the imports that nothing calls in the hand-written build, which the
//! HLE keeps only for the build without overrides and for jgl.dll.
//!
//! With --coverage, the call counts of a coverage build's sessions
//! (tools/tests/coverage.sh) say what the sessions run: the functions and bytes
//! reached by area and by session, the hand-written functions that no session
//! reaches, which of the frontier they run, and the calls of each import's
//! recompiled callers. A file counts if its build was made from this
//! Civ3Conquests.exe.

use crate::args::Args;
use crate::bail;
use crate::cfg::{FUNCINFO_MAGIC, Function, Kind, Program};
use crate::libraries::{
    self, Dropped, Library, Tracking, dropped, edges, load_areas_of, parts, shared, stored,
    subsystems, subsystems_by_code, thunk,
};
use crate::map;
use crate::metadata::metadata_for;
use crate::module::{EXE, Module};
use crate::overrides::{self, LEVELS, NeededBy, Override, Overrides, parse_table};
use crate::pe::Image;
use crate::registers;
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, basename, commas, data_dir, path_str, read_text,
    stem, wrap,
};
use crate::value::Value;
use iced_x86::{FlowControl as F, Mnemonic as M, OpKind as OK, Register as R};
use regex::Regex;
use std::path::Path;
use toml::Table;

/// The areas of the totals, in order. Hand-written code is in civ3/<folder>.
const ORDER: [&str; 6] = [
    "C runtime",
    "engine",
    "game",
    "game or engine",
    "jgl",
    "third party",
];
const COLUMNS: [&str; 4] = ["faithful", "readable", "native", "recompiled"];
/// The game's code that no subsystem's seeds dominate, but that only the
/// subsystems' code reaches.
const SHARED: &str = "shared";
/// The rest of it.
const NONE: &str = "none";
/// How many of an import's recompiled callers the text names.
const IMPORT_CALLERS: usize = 12;

fn folder_area(folder: &str) -> Option<&'static str> {
    Some(match folder {
        "crt" => "C runtime",
        "engine" => "engine",
        "game" | "net" | "ui" => "game",
        "dcl" | "libs" => "third party",
        _ => return None,
    })
}

/// The files under `src` with one of `extensions`, sorted: not what is under a
/// hidden name.
fn source_files(src: &str, extensions: &[&str]) -> Vec<String> {
    fn walk(dir: &Path, extensions: &[&str], out: &mut Vec<String>) {
        let Ok(entries) = std::fs::read_dir(dir) else {
            return;
        };
        for e in entries.flatten() {
            let name = e.file_name().to_string_lossy().into_owned();
            if name.starts_with('.') {
                continue;
            }
            let path = e.path();
            if path.is_dir() {
                walk(&path, extensions, out);
            } else if extensions.iter().any(|x| name.ends_with(x)) {
                out.push(path_str(&path));
            }
        }
    }
    let mut out = Vec::new();
    walk(Path::new(src), extensions, &mut out);
    out.sort();
    out
}

fn cpp_files(src: &str) -> Vec<String> {
    source_files(src, &[".cpp"])
}

/// The `recompiled = true` entries of `ovr` that the hand-written code under
/// `src` names, headers included (civ3/include/civ3/override.h):
/// `CIV3_RECOMPILED(name)`, `entries::name` and `civ3_name`.
pub fn named_entries(src: &str, ovr: &Overrides) -> Res<FxSet<u32>> {
    named_entries_of(src, ovr, &EXE)
}

/// named_entries() of a module's hand-written code: `<MACROS>_RECOMPILED(name)`,
/// `entries::name` and `<prefix>_name`.
pub fn named_entries_of(src: &str, ovr: &Overrides, module: &Module) -> Res<FxSet<u32>> {
    let name = Regex::new(&format!(
        r"\b{}_RECOMPILED\(\s*(\w+)|\bentries::(\w+)|\b{}_(\w+)",
        module.macros, module.prefix
    ))
    .unwrap();
    let recompiled: FxMap<&str, u32> = ovr
        .values()
        .filter(|ov| ov.recompiled)
        .map(|ov| (ov.name.as_str(), ov.entry))
        .collect();
    let mut out = FxSet::default();
    for path in source_files(src, &[".cpp", ".h"]) {
        let text = read_text(&path)?;
        for c in name.captures_iter(&text) {
            let n = c.iter().skip(1).flatten().next().unwrap().as_str();
            if let Some(va) = recompiled.get(n) {
                out.insert(*va);
            }
        }
    }
    Ok(out)
}

fn relative<'a>(path: &'a str, src: &str) -> &'a str {
    path.strip_prefix(src)
        .unwrap_or(path)
        .trim_start_matches(['/', std::path::MAIN_SEPARATOR])
}

/// The area of each hand-written function, by the folder of civ3/ that defines it.
pub fn folders(src: &str) -> Res<FxMap<String, &'static str>> {
    folders_of(src, &EXE)
}

/// folders() of a module: jgl.dll's hand-written functions are all its own
/// code's, whatever folder of jgl/ holds them.
pub fn folders_of(src: &str, module: &Module) -> Res<FxMap<String, &'static str>> {
    folders_from(src, module, &definitions_of(src, module)?)
}

/// folders_of() from the module's definitions_of().
fn folders_from(src: &str, module: &Module, defs: &FxMap<String, String>) -> Res<FxMap<String, &'static str>> {
    let mut out = FxMap::default();
    for (name, rel) in defs {
        if !module.is_exe() {
            out.insert(name.clone(), "jgl");
            continue;
        }
        let folder = rel.split('/').next().unwrap_or(rel);
        let Some(area) = folder_area(folder) else {
            bail!("{src}/{rel}: {name} is in civ3/{folder}, which has no area");
        };
        out.insert(name.clone(), area);
    }
    Ok(out)
}

/// The file that defines each hand-written function of a module, relative to
/// `src`, with `/` between its folders.
pub fn definitions_of(src: &str, module: &Module) -> Res<FxMap<String, String>> {
    // The macros that define a hand-written function (civ3/include/civ3/override.h,
    // and the adapter of a native one, civ3/include/civ3/native.h).
    let definition = Regex::new(&format!(
        r"(?m)^{}_(?:CDECL|STDCALL|THISCALL|REGISTERS|ADAPTER)\((\w+)",
        module.macros
    ))
    .unwrap();
    let mut out = FxMap::default();
    for path in cpp_files(src) {
        let rel = relative(&path, src).replace(std::path::MAIN_SEPARATOR, "/");
        for c in definition.captures_iter(&read_text(&path)?) {
            out.insert(c[1].to_string(), rel.clone());
        }
    }
    Ok(out)
}

/// Refuses what AGENTS.md doesn't allow of the hand-written functions of the C
/// runtime's code (`module.crt`): one without `needed_by` (overrides::NeededBy),
/// and `needed_by` on a function outside it, where it would mean nothing. The
/// platform's must be defined in a file that includes one of platform/'s
/// headers, which is as far as a reason in words can be checked. Each named
/// caller must be hand-written, its original must call the function or take its
/// address (`refs`, the original's callers and address takers of an entry), and
/// the file that defines it must name the function: `crt::<name>`,
/// `<prefix>_<name>`, `entries::<name>` or `<MACROS>_HAND_WRITTEN(<name>)`. The
/// callers that need the function needn't all be named. `defs` (definitions_of)
/// has every hand-written function of `ovr`, which report() checks first.
pub fn check_needed_by(
    toml_path: &str,
    src: &str,
    module: &Module,
    ovr: &Overrides,
    defs: &FxMap<String, String>,
    refs: &dyn Fn(u32) -> Vec<u32>,
) -> Res<()> {
    let by_name: FxMap<&str, &Override> = ovr.values().map(|ov| (ov.name.as_str(), ov)).collect();
    let platform = Regex::new(r#"(?m)^\s*#\s*include\s*"platform/"#).unwrap();
    let mut texts: FxMap<&str, String> = FxMap::default();
    for rel in defs.values() {
        if !texts.contains_key(rel.as_str()) {
            texts.insert(rel, read_text(&path_str(&Path::new(src).join(rel)))?);
        }
    }
    let folder = module.folder;
    let mut problems = Vec::new();
    for ov in ovr.values().filter(|ov| !ov.recompiled) {
        let n = &ov.name;
        let rel = &defs[n];
        let crt = rel.starts_with(module.crt);
        match &ov.needed_by {
            NeededBy::Nothing if crt => problems.push(format!(
                "[{n}] is defined in {folder}/{rel}, the C runtime's, but has no needed_by: a C runtime function is \
                 hand-written only where the platform or a hand-written caller needs it (AGENTS.md)"
            )),
            NeededBy::Nothing => {}
            _ if !crt => problems.push(format!(
                "[{n}] has needed_by, which means nothing outside the C runtime's code ({folder}/{}), but \
                 {folder}/{rel} defines it",
                module.crt
            )),
            NeededBy::Platform(_) => {
                if !platform.is_match(&texts[rel.as_str()]) {
                    problems.push(format!(
                        "[{n}] is needed by the platform, but {folder}/{rel}, which defines it, includes none of \
                         platform/'s headers"
                    ));
                }
            }
            NeededBy::Callers(callers) => {
                let named = Regex::new(&format!(
                    r"\b(?:crt::|{prefix}_|entries::){name}\b|\b{macros}_HAND_WRITTEN\(\s*{name}\b",
                    prefix = module.prefix,
                    macros = module.macros,
                    name = regex::escape(n)
                ))
                .unwrap();
                let calls = refs(ov.entry);
                for c in callers {
                    let Some(caller) = by_name.get(c.as_str()) else {
                        problems.push(format!("[{n}]'s needed_by names {c}, which {toml_path} doesn't list"));
                        continue;
                    };
                    if caller.recompiled {
                        problems.push(format!("[{n}]'s needed_by names {c}, which is recompiled, not hand-written"));
                        continue;
                    }
                    if !calls.contains(&caller.entry) {
                        problems.push(format!(
                            "[{n}]'s needed_by names {c}, whose original neither calls it nor takes its address"
                        ));
                    }
                    let file = &defs[c];
                    if !named.is_match(&texts[file.as_str()]) {
                        problems.push(format!(
                            "[{n}]'s needed_by names {c}, but {folder}/{file}, which defines it, doesn't name {n}"
                        ));
                    }
                }
            }
        }
    }
    if !problems.is_empty() {
        bail!("{toml_path}:\n  {}", problems.join("\n  "));
    }
    Ok(())
}

/// `text` without its comments, the literals' text kept, so that a comment that
/// mentions a name is not a use of it.
pub fn without_comments(text: &str) -> String {
    let b = text.as_bytes();
    let mut out = String::with_capacity(text.len());
    let mut k = 0;
    while k < b.len() {
        match b[k] {
            b'/' if b.get(k + 1) == Some(&b'/') => {
                while k < b.len() && b[k] != b'\n' {
                    k += 1;
                }
            }
            b'/' if b.get(k + 1) == Some(&b'*') => {
                k += 2;
                while k < b.len() && !(b[k] == b'*' && b.get(k + 1) == Some(&b'/')) {
                    if b[k] == b'\n' {
                        out.push('\n');
                    }
                    k += 1;
                }
                k += 2;
                out.push(' ');
            }
            q @ (b'"' | b'\'') => {
                let start = k;
                k += 1;
                while k < b.len() && b[k] != q && b[k] != b'\n' {
                    k += if b[k] == b'\\' { 2 } else { 1 };
                }
                k = (k + 1).min(b.len());
                out.push_str(&text[start..k]);
            }
            _ => {
                let start = k;
                k += text[k..].chars().next().map_or(1, char::len_utf8);
                out.push_str(&text[start..k]);
            }
        }
    }
    out
}

/// Refuses a use of the waits' tokens that the proof does not cover
/// (overrides::check_waits; docs/ARCHITECTURE.md, "Spins waited out" and
/// "Repeated rounds waited out"), in the module's hand-written code under `src`,
/// headers included. Of each kind of wait, a spin's (`spins::Proven`,
/// `wait_until`, `Spin`) and a round's (`rounds::Proven`, `frame_wait`,
/// `Round`): each token of `ovr`'s waits of the kind
/// (`<kind>::Proven::<function>_<wait>`) is named exactly once, in the file that
/// defines its function (`defs`, definitions_of), and none that `ovr` does not
/// declare; every statement that names the wait's call names a token of its
/// kind; and nothing names the tokens' type, whose constructor only the proof's
/// `Proven` may call.
pub fn check_waits_named(toml_path: &str, src: &str, module: &Module, ovr: &Overrides, defs: &FxMap<String, String>) -> Res<()> {
    let folder = module.folder;
    // Each kind's namespace, call and type, by Wait::is_round.
    let kinds = [("spins", "wait_until", "Spin"), ("rounds", "frame_wait", "Round")];
    let mut tokens: Vec<OrdMap<String, (String, usize)>> = vec![OrdMap::new(), OrdMap::new()];
    for ov in ovr.values().filter(|ov| !ov.recompiled) {
        for w in &ov.waits {
            tokens[w.is_round() as usize].insert(w.token(&ov.name), (ov.name.clone(), 0));
        }
    }
    let files: Vec<(String, String)> = source_files(src, &[".cpp", ".h"])
        .into_iter()
        .map(|path| Ok((relative(&path, src).replace(std::path::MAIN_SEPARATOR, "/"), without_comments(&read_text(&path)?))))
        .collect::<Res<_>>()?;
    let mut problems = Vec::new();
    for (k, (space, call, ty)) in kinds.iter().enumerate() {
        let tokens = &mut tokens[k];
        let token = Regex::new(&format!(r"\b{space}::Proven::(\w+)")).unwrap();
        let wait = Regex::new(&format!(r"\b{call}\b")).unwrap();
        let named_type = Regex::new(&format!(r"\b{ty}\b")).unwrap();
        for (rel, text) in &files {
            let line = |at: usize| text[..at].matches('\n').count() + 1;
            for c in token.captures_iter(text) {
                let at = line(c.get(0).unwrap().start());
                let n = &c[1];
                let Some((function, count)) = tokens.get_mut(&n.to_string()) else {
                    problems.push(format!("{folder}/{rel}:{at} names {space}::Proven::{n}, which no wait of {toml_path} is"));
                    continue;
                };
                *count += 1;
                if defs.get(function.as_str()) != Some(rel) {
                    problems.push(format!(
                        "{folder}/{rel}:{at} names {space}::Proven::{n}, which only the file that defines {function} may name"
                    ));
                }
            }
            for m in wait.find_iter(text) {
                let end = text[m.end()..].find(';').map_or(text.len(), |e| m.end() + e);
                if !token.is_match(&text[m.start()..end]) {
                    problems.push(format!(
                        "{folder}/{rel}:{} names {call} without a token of a proven wait in its statement",
                        line(m.start())
                    ));
                }
            }
            for m in named_type.find_iter(text) {
                problems.push(format!(
                    "{folder}/{rel}:{} names {ty}, the waits' tokens' type, which only the proof makes",
                    line(m.start())
                ));
            }
        }
        for (n, (function, count)) in tokens.iter() {
            if *count != 1 {
                problems.push(format!(
                    "{space}::Proven::{n}, {function}'s wait, is named {count} times in {folder}/, not once"
                ));
            }
        }
    }
    if !problems.is_empty() {
        bail!("{toml_path}:\n  {}", problems.join("\n  "));
    }
    Ok(())
}

/// `text` without its comments or string/character literals, preserving newlines.
fn without_comments_or_literals(text: &str) -> String {
    let b = text.as_bytes();
    let mut out = String::with_capacity(text.len());
    let mut k = 0;
    while k < b.len() {
        match b[k] {
            b'/' if b.get(k + 1) == Some(&b'/') => {
                while k < b.len() && b[k] != b'\n' {
                    k += 1;
                }
            }
            b'/' if b.get(k + 1) == Some(&b'*') => {
                k += 2;
                while k < b.len() && !(b[k] == b'*' && b.get(k + 1) == Some(&b'/')) {
                    if b[k] == b'\n' {
                        out.push('\n');
                    }
                    k += 1;
                }
                k += 2;
                out.push(' ');
            }
            q @ (b'"' | b'\'') => {
                k += 1;
                while k < b.len() && b[k] != q && b[k] != b'\n' {
                    k += if b[k] == b'\\' { 2 } else { 1 };
                }
                k = (k + 1).min(b.len());
                out.push(' ');
            }
            _ => {
                let start = k;
                k += text[k..].chars().next().map_or(1, char::len_utf8);
                out.push_str(&text[start..k]);
            }
        }
    }
    out
}

/// Refuses a `<MACROS>_RECOMPILED(name)` declaration whose `name` is not a
/// `recompiled = true` entry of `ovr`, and a `<MACROS>_HAND_WRITTEN(name)`
/// whose `name` is not a hand-written entry of `ovr`.
pub fn check_declarations(toml_path: &str, src: &str, module: &Module, ovr: &Overrides) -> Res<()> {
    let folder = module.folder;
    let by_name: FxMap<&str, &Override> = ovr.values().map(|ov| (ov.name.as_str(), ov)).collect();
    let re = Regex::new(&format!(
        r"\b{}_(RECOMPILED|HAND_WRITTEN)\s*\(\s*(\w+)\s*\)",
        module.macros
    ))
    .unwrap();
    let mut problems = Vec::new();
    for path in source_files(src, &[".cpp", ".h"]) {
        let rel = relative(&path, src).replace(std::path::MAIN_SEPARATOR, "/");
        let text = without_comments_or_literals(&read_text(&path)?);
        let line = |at: usize| text[..at].matches('\n').count() + 1;
        for c in re.captures_iter(&text) {
            let start = c.get(0).unwrap().start();
            let line_start = text[..start].rfind('\n').map_or(0, |i| i + 1);
            let before = text[line_start..start].trim_start();
            if before.starts_with('#') && before[1..].trim_start().starts_with("define") {
                continue;
            }
            let at = line(start);
            let kind = &c[1];
            let name = &c[2];
            match (kind, by_name.get(name)) {
                ("RECOMPILED", Some(ov)) if ov.recompiled => {}
                ("RECOMPILED", Some(_)) => problems.push(format!(
                    "{folder}/{rel}:{at} declares {}_{kind}({name}), which is hand-written in {toml_path}",
                    module.macros
                )),
                ("HAND_WRITTEN", Some(ov)) if !ov.recompiled => {}
                ("HAND_WRITTEN", Some(_)) => problems.push(format!(
                    "{folder}/{rel}:{at} declares {}_{kind}({name}), which is recompiled in {toml_path}",
                    module.macros
                )),
                (_, None) => problems.push(format!(
                    "{folder}/{rel}:{at} declares {}_{kind}({name}), which {toml_path} doesn't list",
                    module.macros
                )),
                _ => unreachable!(),
            }
        }
    }
    if !problems.is_empty() {
        bail!("{toml_path}:\n  {}", problems.join("\n  "));
    }
    Ok(())
}

/// The imports that the hand-written code calls, by name, with the files of civ3/
/// that call them.
fn handwritten_imports(src: &str) -> Res<FxMap<String, Vec<String>>> {
    // An import that hand-written code calls through its IAT slot
    // (civ3/include/civ3/override.h, civ3::call_import and civ3::import_at).
    let import = Regex::new(r"\bimports::(\w+)").unwrap();
    let mut out: FxMap<String, Vec<String>> = FxMap::default();
    for path in cpp_files(src) {
        let rel = relative(&path, src).replace(std::path::MAIN_SEPARATOR, "/");
        for c in import.captures_iter(&read_text(&path)?) {
            let files = out.entry(c[1].to_string()).or_default();
            if !files.contains(&rel) {
                files.push(rel.clone());
            }
        }
    }
    for files in out.values_mut() {
        files.sort();
    }
    Ok(out)
}

/// The IAT slots that `f` reads: calls and tail jumps through them, and loads of
/// an import's address to call it through a register.
fn import_slots(prog: &Program, f: &Function) -> FxSet<u32> {
    let mut out = FxSet::default();
    for ins in f.insns() {
        let i = &ins.i;
        for k in 0..i.op_count() {
            if i.op_kind(k) == OK::Memory
                && i.memory_base() == R::None
                && i.memory_index() == R::None
                && prog.is_import_slot(i.memory_displacement64())
            {
                out.insert(i.memory_displacement64() as u32);
            }
        }
    }
    out
}

/// Whether `f` calls or jumps through a pointer, not counting its imports and
/// switch tables.
fn indirect(prog: &Program, f: &Function) -> bool {
    for b in &f.blocks {
        if b.kind == Kind::Jmpi && b.switch.as_ref().is_none_or(|s| s.is_empty()) {
            let i = &b.last().i;
            if !(i.op0_kind() == OK::Memory
                && i.memory_base() == R::None
                && prog.is_import_slot(i.memory_displacement64()))
            {
                return true;
            }
        }
        for ins in &b.insns {
            let i = &ins.i;
            if i.flow_control() == F::IndirectCall
                && !(i.op0_kind() == OK::Memory
                    && i.memory_base() == R::None
                    && i.memory_index() == R::None
                    && prog.is_import_slot(i.memory_displacement64()))
            {
                return true;
            }
        }
    }
    false
}

/// The function of each funclet: the handler stub at or after `start` that a
/// function's C++ exception frame registers (its prologue pushes it), which is
/// `mov eax, offset FuncInfo; jmp`, and the unwind actions of its FuncInfo
/// there; and its catch blocks wherever they are, as MSVC places them after
/// their function's code (`basic_string::_Copy`'s, 0x00426a39).
pub fn funclet_parents(prog: &Program, start: u64) -> FxMap<u32, u32> {
    let mut out = FxMap::default();
    let img = &prog.img;
    let read = |va: u64| -> Option<u64> {
        (img.contains(va) && img.contains(va + 3)).then(|| img.u32(va) as u64)
    };
    for f in prog.funcs() {
        let va = f.entry;
        if va as u64 >= start {
            continue;
        }
        for a in f.insns() {
            if !(a.mn() == M::Push && a.i.op0_kind() == OK::Immediate32) {
                continue;
            }
            let stub = a.i.immediate(0) & 0xFFFFFFFF;
            let Some(mov) = (if stub >= start {
                prog.decode(stub)
            } else {
                None
            }) else {
                continue;
            };
            if mov.mn() != M::Mov || mov.i.op1_kind() != OK::Immediate32 {
                continue;
            }
            let fi = mov.i.immediate(1) & 0xFFFFFFFF;
            if !read(fi).is_some_and(|m| FUNCINFO_MAGIC.contains(&(m as u32))) {
                continue;
            }
            out.insert(stub as u32, va);
            let field = |k: u64| read(fi + k).unwrap_or(0);
            let (nstates, unwind, ntry, trymap) = (field(4), field(8), field(12), field(16));
            for k in 0..nstates {
                if let Some(action) = read(unwind + 8 * k + 4).filter(|v| *v != 0 && *v >= start) {
                    out.insert(action as u32, va);
                }
            }
            for k in 0..ntry {
                let (ncatch, handlers) = (
                    read(trymap + 20 * k + 12).unwrap_or(0),
                    read(trymap + 20 * k + 16).unwrap_or(0),
                );
                for j in 0..ncatch {
                    if let Some(h) = read(handlers + 16 * j + 12).filter(|v| *v != 0)
                    {
                        out.insert(h as u32, va);
                    }
                }
            }
        }
    }
    out
}

/// The functions of `kept` that can run in the hand-written build: `roots`, and
/// what the recompiled functions among them call, tail-jump to or take the
/// address of, and so on. A hand-written function (`hand`) is reached, but what
/// its original code refers to is not, as that code no longer runs. A call by a
/// computed address from hand-written code is not seen.
pub fn reached(
    prog: &Program,
    kept: &FxSet<u32>,
    hand: &FxSet<u32>,
    roots: &FxSet<u32>,
) -> FxSet<u32> {
    let mut out = FxSet::default();
    let mut work: Vec<u32> = roots.iter().copied().collect();
    while let Some(va) = work.pop() {
        if !kept.contains(&va) || !out.insert(va) || hand.contains(&va) {
            continue;
        }
        let f = &prog.functions[&va];
        work.extend(edges(f));
        work.extend(libraries::taken(f));
    }
    out
}

/// What refers to each function in the original code, sorted: the functions
/// that call or tail-jump to it, those that take its address, and the data
/// slots that hold it. A function's references to itself and the strays' are
/// left out.
struct References {
    callers: FxMap<u32, Vec<u32>>,
    takers: FxMap<u32, Vec<u32>>,
    slots: FxMap<u32, Vec<u32>>,
}

impl References {
    fn new(prog: &Program, strays: &FxSet<u32>) -> References {
        let mut callers: FxMap<u32, Vec<u32>> = FxMap::default();
        let mut takers: FxMap<u32, Vec<u32>> = FxMap::default();
        for (va, f) in prog.functions.iter().filter(|(va, _)| !strays.contains(va)) {
            for t in edges(f).into_iter().filter(|t| t != va) {
                callers.entry(t).or_default().push(*va);
            }
            for t in libraries::taken(f) {
                if t != *va && prog.functions.contains_key(&t) {
                    takers.entry(t).or_default().push(*va);
                }
            }
        }
        let mut slots: FxMap<u32, Vec<u32>> = FxMap::default();
        for s in prog.img.data_sections() {
            let data = prog.img.read(s.va as u64, s.vsize.min(s.raw_size) as u64);
            for (k, w) in data.as_chunks::<4>().0.iter().enumerate() {
                let v = u32::from_le_bytes(*w);
                if prog.functions.contains_key(&v) {
                    slots.entry(v).or_default().push(s.va + 4 * k as u32);
                }
            }
        }
        for list in callers
            .values_mut()
            .chain(takers.values_mut())
            .chain(slots.values_mut())
        {
            list.sort_unstable();
            list.dedup();
        }
        References {
            callers,
            takers,
            slots,
        }
    }

    fn of(map: &FxMap<u32, Vec<u32>>, va: u32) -> &[u32] {
        map.get(&va).map_or(&[], Vec::as_slice)
    }

    fn callers(&self, va: u32) -> &[u32] {
        Self::of(&self.callers, va)
    }

    fn takers(&self, va: u32) -> &[u32] {
        Self::of(&self.takers, va)
    }

    fn slots(&self, va: u32) -> &[u32] {
        Self::of(&self.slots, va)
    }
}

/// A library's waiver of what data holds by where it holds it (`held = [[start,
/// end], ...]`), as runs of addresses: None for a waiver by address (`at`).
pub fn held_waiver(waiver: &toml::Value) -> Option<Vec<(i64, i64)>> {
    let runs = waiver.get("held")?.as_array()?;
    Some(
        runs.iter()
            .filter_map(|r| match r.as_array()?.as_slice() {
                [toml::Value::Integer(a), toml::Value::Integer(b)] if a < b => Some((*a, *b)),
                _ => None,
            })
            .collect(),
    )
}

/// Which of a `held` waiver's runs hold a dropped function's data slots, where
/// it waives the function: nothing reached calls or takes it (`uncalled`), data
/// holds it and every slot that does is in one of the runs. None otherwise.
pub fn held_by(runs: &[(i64, i64)], uncalled: bool, slots: &[u32]) -> Option<Vec<usize>> {
    if !uncalled || slots.is_empty() {
        return None;
    }
    let mut out: Vec<usize> = Vec::new();
    for s in slots {
        let s = i64::from(*s);
        let k = runs.iter().position(|(a, b)| *a <= s && s < *b)?;
        if !out.contains(&k) {
            out.push(k);
        }
    }
    Some(out)
}

/// The marks of the subsystems' lists: nothing reaches the function in the
/// hand-written build; it is reached and every function that calls it or takes
/// its address is hand-written; it is reached and only data slots hold it.
const UNREACHED: &str = "unreached";
const HAND_CALLERS: &str = "hand";
const DATA_ONLY: &str = "data";

/// What the per-function data (`--functions`), the subsystems' lists and the
/// unreached totals say of each function.
struct Census<'a> {
    prog: &'a Program,
    ovr: &'a Overrides,
    hand: &'a FxMap<u32, &'a Override>,
    kept: &'a FxSet<u32>,
    strays: &'a FxSet<u32>,
    gone: &'a Dropped,
    parents: &'a FxMap<u32, u32>,
    size: &'a FxMap<u32, i64>,
    refs: References,
    reachable: FxSet<u32>,
}

impl Census<'_> {
    /// The function of a funclet.
    fn funclet_of(&self, va: u32) -> Option<u32> {
        self.parents.get(&va).copied()
    }

    fn recompiled(&self, va: u32) -> bool {
        self.kept.contains(&va) && !self.hand.contains_key(&va)
    }

    /// A recompiled function that some issue has to take: no funclet, which
    /// runs only while a throw unwinds (#276; data/areas.toml drops them).
    fn remaining(&self, va: u32) -> bool {
        self.recompiled(va) && self.funclet_of(va).is_none()
    }

    fn name(&self, va: u32) -> String {
        self.ovr.get(&va).map_or_else(
            || self.prog.functions[&va].name.clone(),
            |ov| ov.name.clone(),
        )
    }

    fn state(&self, va: u32) -> &str {
        if self.strays.contains(&va) {
            "stray"
        } else if thunk(self.prog, &self.prog.functions[&va]) {
            "thunk"
        } else if self.gone.gone.contains(&va) {
            "dropped"
        } else if self.gone.traps.contains(&va) {
            "trap"
        } else if let Some(ov) = self.hand.get(&va) {
            ov.level.as_str()
        } else if self.ovr.get(&va).is_some() {
            "recompiled-entry"
        } else {
            "recompiled"
        }
    }

    /// The mark of a recompiled function in the subsystems' lists, if any.
    fn mark(&self, va: u32) -> Option<&'static str> {
        if !self.reachable.contains(&va) {
            return Some(UNREACHED);
        }
        let code: Vec<u32> = self
            .refs
            .callers(va)
            .iter()
            .chain(self.refs.takers(va))
            .copied()
            .filter(|c| self.kept.contains(c))
            .collect();
        if code.is_empty() {
            (!self.refs.slots(va).is_empty()).then_some(DATA_ONLY)
        } else if code.iter().all(|c| self.hand.contains_key(c)) {
            Some(HAND_CALLERS)
        } else {
            None
        }
    }

    /// A function's line of `--functions`. `subsystem` is None outside the
    /// game's code.
    fn row(&self, va: u32, area: String, subsystem: Option<String>) -> Value {
        let mut callees: Vec<u32> = edges(&self.prog.functions[&va])
            .into_iter()
            .filter(|t| *t != va && self.prog.functions.contains_key(t))
            .collect();
        callees.sort_unstable();
        map! {
            "entry" => va,
            "name" => self.name(va),
            "bytes" => self.size[&va],
            "state" => self.state(va),
            "funclet_of" => self.funclet_of(va),
            "area" => area,
            "subsystem" => subsystem,
            "reached" => self.recompiled(va).then(|| self.reachable.contains(&va)),
            "callers" => self.refs.callers(va).to_vec(),
            "takers" => self.refs.takers(va).to_vec(),
            "slots" => self.refs.slots(va).to_vec(),
            "callees" => callees,
        }
    }

    /// A function of a subsystem's list.
    fn listed(&self, va: u32) -> Value {
        map! {
            "entry" => va,
            "name" => self.name(va),
            "bytes" => self.size[&va],
            "mark" => self.mark(va),
        }
    }
}

/// A session's counts, as rc/coverage.h writes them.
pub struct Session {
    pub name: String,
    /// The modules' MD5s, and each function's calls by module and entry.
    pub md5: OrdMap<String, String>,
    pub calls: FxMap<String, FxMap<u32, i64>>,
}

pub fn read_coverage(path: &str) -> Res<Session> {
    let (mut md5, mut calls) = (OrdMap::new(), FxMap::<String, FxMap<u32, i64>>::default());
    for line in read_text(path)?.lines() {
        if line.starts_with('#') {
            continue;
        }
        let f: Vec<&str> = line.split('\t').collect();
        match f[0] {
            "module" => {
                md5.insert(f[1].to_string(), f[2].to_string());
                calls.entry(f[1].to_string()).or_default();
            }
            "function" => {
                let va =
                    u32::from_str_radix(f[2], 16).map_err(|e| RecompileError(e.to_string()))?;
                let n = f[3]
                    .parse()
                    .map_err(|e: std::num::ParseIntError| RecompileError(e.to_string()))?;
                calls.entry(f[1].to_string()).or_default().insert(va, n);
            }
            kind => bail!("{path}: {kind} is not a line of a coverage log"),
        }
    }
    Ok(Session {
        name: stem(path).to_string(),
        md5,
        calls,
    })
}

type Columns = [[i64; 2]; 4];

fn columns_value(c: &Columns) -> Value {
    Value::Map(
        COLUMNS
            .iter()
            .zip(c)
            .map(|(n, v)| (n.to_string(), Value::List(vec![v[0].into(), v[1].into()])))
            .collect(),
    )
}

fn column_of(hand: &FxMap<u32, &Override>, va: u32) -> usize {
    match hand.get(&va) {
        Some(ov) => LEVELS.iter().position(|l| *l == ov.level).unwrap(),
        None => 3,
    }
}

const COVERAGE_COLUMNS: [&str; 4] = ["all", "reached", "hand-written", "hand-written reached"];
type CoverageCells = [[i64; 2]; 4];

fn coverage_value(c: &CoverageCells) -> Value {
    Value::Map(
        COVERAGE_COLUMNS
            .iter()
            .zip(c)
            .map(|(n, v)| (n.to_string(), Value::List(vec![v[0].into(), v[1].into()])))
            .collect(),
    )
}

fn toml_value(v: &toml::Value) -> Value {
    match v {
        toml::Value::String(s) => s.as_str().into(),
        toml::Value::Integer(n) => (*n).into(),
        toml::Value::Boolean(b) => (*b).into(),
        toml::Value::Array(a) => Value::List(a.iter().map(toml_value).collect()),
        toml::Value::Table(t) => {
            Value::Map(t.iter().map(|(k, x)| (k.clone(), toml_value(x))).collect())
        }
        other => panic!("{other:?} is not of kept.toml"),
    }
}

/// tools/tester/data/kept.toml: what later code reads of each hand-written
/// function's frame and registers (`recomp audit --kept`, docs/re/stack.md).
pub fn load_kept(path: &str) -> Res<Table> {
    parse_table(&read_text(path)?).map_err(|e| RecompileError(format!("{path}: {e}")))
}

pub fn report(
    path: &str,
    toml_path: &str,
    src: &str,
    table: &Table,
    read_later: &Table,
    sessions: &[Session],
) -> Res<Value> {
    let img = Image::load(path)?;
    let module = Module::of(path)?;
    let meta = metadata_for(&img)?;
    let mut prog = Program::new(img, &meta)?;
    prog.discover()?;
    let prog = &prog;
    // A module that has no hand-written code yet has no overrides.toml.
    let listed = module.is_exe() || Path::new(toml_path).exists();
    let ovr: Overrides = if listed { overrides::load(toml_path)? } else { Overrides::new() };
    let by_name: OrdMap<String, u32> = ovr.values().map(|ov| (ov.name.clone(), ov.entry)).collect();
    let hand: FxMap<u32, &Override> = ovr
        .values()
        .filter(|ov| !ov.recompiled)
        .map(|ov| (ov.entry, ov))
        .collect();
    let defs = definitions_of(src, module)?;
    let where_ = folders_from(src, module, &defs)?;
    for ov in ovr.values().filter(|ov| !ov.recompiled) {
        if !defs.contains_key(&ov.name) {
            bail!(
                "{toml_path}: [{}] is hand-written, but nothing in {src} defines it",
                ov.name
            );
        }
    }
    let range = |key: &str| -> (i64, i64) {
        let a = table[key].as_array().unwrap();
        (a[0].as_integer().unwrap(), a[1].as_integer().unwrap())
    };
    // jgl.dll has no engine's run of code.
    let crt = range("crt");
    let engine = if table.contains_key("engine") { range("engine") } else { (0, 0) };
    // Where the exe's game and engine are interleaved, jgl.dll's code is its own.
    let rest_area = if module.is_exe() { "game or engine" } else { "jgl" };
    let by_code = subsystems_by_code(table);
    let funclets = table["funclets"].as_integer().unwrap();
    let mut strays: FxSet<u32> = ovr
        .values()
        .flat_map(|ov| ov.strays.iter().map(|f| *f as u32))
        .collect();
    if listed {
        strays.extend(
            overrides::load_strays(toml_path)?
                .values()
                .flatten()
                .map(|f| *f as u32),
        );
    }
    let refs = References::new(prog, &strays);
    check_needed_by(toml_path, src, module, &ovr, &defs, &|va| {
        refs.callers(va).iter().chain(refs.takers(va)).copied().collect()
    })?;
    check_waits_named(toml_path, src, module, &ovr, &defs)?;
    check_declarations(toml_path, src, module, &ovr)?;
    let libs = libraries::libraries(prog, table, &by_name)?;
    let lib_of: FxMap<u32, &Library> = libs
        .iter()
        .flat_map(|lib| lib.functions.iter().map(move |va| (*va, lib)))
        .collect();
    let parents = funclet_parents(prog, funclets as u64);

    fn area_of<'a>(
        va: u32,
        lib_of: &FxMap<u32, &'a Library>,
        hand: &FxMap<u32, &Override>,
        where_: &FxMap<String, &'static str>,
        parents: &FxMap<u32, u32>,
        crt: (i64, i64),
        engine: (i64, i64),
        rest: &str,
    ) -> String {
        let v = va as i64;
        if let Some(lib) = lib_of.get(&va) {
            return lib.name.clone();
        }
        if engine.0 <= v && v < engine.1 {
            return "engine".into();
        }
        if let Some(ov) = hand.get(&va) {
            return where_[&ov.name].to_string();
        }
        if crt.0 <= v && v < crt.1 {
            return "C runtime".into();
        }
        if let Some(p) = parents.get(&va) {
            return area_of(*p, lib_of, hand, where_, parents, crt, engine, rest);
        }
        rest.into()
    }
    let area = |va: u32| area_of(va, &lib_of, &hand, &where_, &parents, crt, engine, rest_area);

    let size: FxMap<u32, i64> = prog
        .functions
        .iter()
        .map(|(va, f)| (*va, f.insns().map(|ins| ins.len() as i64).sum()))
        .collect();
    // The dropped libraries' functions but their hand-written entries are not recompiled.
    let gone = dropped(prog, table, &ovr)?;
    let kept: FxSet<u32> = prog
        .functions
        .iter()
        .filter(|(va, f)| {
            !thunk(prog, f)
                && !gone.gone.contains(va)
                && !gone.traps.contains(va)
                && !strays.contains(va)
        })
        .map(|(va, _)| *va)
        .collect();
    let third_party: FxSet<&str> = table
        .get("libraries")
        .and_then(toml::Value::as_table)
        .map(|t| t.keys().map(|k| k.as_str()).collect())
        .unwrap_or_default();
    let main_area = |a: String| {
        if third_party.contains(a.as_str()) {
            "third party".to_string()
        } else {
            a
        }
    };
    let mut totals: FxMap<String, Columns> = FxMap::default();
    let mut apart: FxMap<String, Columns> = FxMap::default();
    for va in &kept {
        let lib = lib_of.get(va);
        let cell = if let Some(lib) = lib.filter(|l| l.issue.is_some()) {
            apart.entry(lib.name.clone()).or_default()
        } else {
            totals.entry(main_area(area(*va))).or_default()
        };
        let c = &mut cell[column_of(&hand, *va)];
        c[0] += 1;
        c[1] += size[va];
    }
    // What the subsystems divide: the exe's game code, or all of a module whose
    // subsystems are given by their code (jgl.dll's parts).
    let game: FxSet<u32> = kept
        .iter()
        .copied()
        .filter(|va| by_code || matches!(area(*va).as_str(), "game" | "game or engine"))
        .collect();
    let outside: FxSet<u32> = prog
        .functions
        .keys()
        .copied()
        .filter(|va| !game.contains(va))
        .collect();
    let (subs, mut sub_of) = if by_code {
        parts(prog, table, &strays)?
    } else {
        subsystems(prog, table, &by_name, &outside, &strays)?
    };
    let mut common = if by_code { FxSet::default() } else { shared(prog, &sub_of, &strays) };
    // A part's funclets are its own; in the exe a funclet is its function's.
    for va in game.iter().filter(|_| !by_code) {
        // A funclet is its function's, as for the areas.
        {
            if let Some(p) = parents.get(va) {
                match sub_of.get(p).cloned() {
                    Some(s) => {
                        sub_of.insert(*va, s);
                    }
                    None => {
                        sub_of.remove(va);
                    }
                }
                if common.contains(p) {
                    common.insert(*va);
                } else {
                    common.remove(va);
                }
            }
        }
    }
    let subsystem = |va: u32| -> String {
        match sub_of.get(&va) {
            Some(s) if !s.is_empty() => s.clone(),
            _ => {
                if common.contains(&va) {
                    SHARED.to_string()
                } else {
                    NONE.to_string()
                }
            }
        }
    };
    let mut by_sub: OrdMap<String, Columns> = subs
        .iter()
        .map(|s| (s.name.clone(), Columns::default()))
        .collect();
    // Parts leave nothing to the rows of shared and none (libraries::parts).
    let outside_rows: &[&str] = if by_code { &[] } else { &[SHARED, NONE] };
    for name in outside_rows {
        by_sub.insert(name.to_string(), Columns::default());
    }
    for va in &game {
        let c = &mut by_sub.get_mut(&subsystem(*va)).unwrap()[column_of(&hand, *va)];
        c[0] += 1;
        c[1] += size[va];
    }
    let tracks = libraries::tracking(table, outside_rows)?;
    let mut roots = stored(prog);
    roots.insert(prog.img.entry);
    roots.extend(prog.img.export_addresses());
    roots.extend(named_entries_of(src, &ovr, module)?);
    let hand_set: FxSet<u32> = hand.keys().copied().collect();
    let census = Census {
        prog,
        ovr: &ovr,
        hand: &hand,
        kept: &kept,
        strays: &strays,
        gone: &gone,
        parents: &parents,
        size: &size,
        refs,
        reachable: reached(prog, &kept, &hand_set, &roots),
    };
    // The dropped libraries' traps and dropped functions that a reached recompiled
    // function calls or takes (but a funclet, which no guest exception runs), or that a
    // data slot holds: an `unreachable` entry that something may reach after all,
    // unless its library's `waivers` give the reason it cannot, as
    // `{ at = [addresses], why = "..." }`, or, for the functions of the library that
    // only data holds, every slot in some of the runs [start, end) of the data that
    // holds them, `{ held = [[start, end], ...], why = "..." }` (held_waiver).
    let mut dropped_held: Vec<Value> = Vec::new();
    let mut used: FxSet<u32> = FxSet::default();
    let mut used_runs: FxSet<(String, usize, usize)> = FxSet::default();
    let mut needless: Vec<Value> = Vec::new();
    {
        let mut out: Vec<u32> = gone.gone.iter().chain(&gone.traps).copied().collect();
        out.sort_unstable();
        for va in out {
            let mut callers: Vec<u32> = census
                .refs
                .callers(va)
                .iter()
                .chain(census.refs.takers(va))
                .copied()
                .filter(|c| census.recompiled(*c) && census.reachable.contains(c) && census.funclet_of(*c).is_none())
                .collect();
            callers.sort_unstable();
            callers.dedup();
            let slots = census.refs.slots(va).to_vec();
            if callers.is_empty() && slots.is_empty() {
                continue;
            }
            let lib = lib_of.get(&va).map_or("", |l| l.name.as_str());
            let waivers = table
                .get("libraries")
                .and_then(|l| l.get(lib))
                .and_then(|l| l.get("waivers"))
                .and_then(toml::Value::as_array)
                .map_or(&[][..], Vec::as_slice);
            let why = waivers
                .iter()
                .find_map(|e| {
                    let at = e.get("at")?.as_array()?;
                    at.iter().any(|a| a.as_integer() == Some(i64::from(va))).then(|| e.get("why")?.as_str().map(str::to_owned)).flatten()
                })
                .or_else(|| {
                    waivers.iter().enumerate().find_map(|(k, e)| {
                        let runs = held_waiver(e)?;
                        let used = held_by(&runs, callers.is_empty(), &slots)?;
                        for r in used {
                            used_runs.insert((lib.to_owned(), k, r));
                        }
                        e.get("why")?.as_str().map(str::to_owned)
                    })
                });
            used.insert(va);
            dropped_held.push(map! {
                "entry" => va,
                "library" => lib.to_owned(),
                "state" => census.state(va),
                "callers" => callers,
                "slots" => slots,
                "waived" => why,
            });
        }
    }
    // A waiver of an address that nothing calls, takes or holds any more.
    if let Some(libs) = table.get("libraries").and_then(toml::Value::as_table) {
        for (name, lib) in libs {
            let waivers = lib.get("waivers").and_then(toml::Value::as_array).map_or(&[][..], Vec::as_slice);
            for a in waivers.iter().filter_map(|w| w.get("at")?.as_array()).flatten().filter_map(toml::Value::as_integer) {
                if !used.contains(&(a as u32)) {
                    needless.push(map! {"library" => name.clone(), "entry" => a});
                }
            }
            for (k, runs) in waivers.iter().enumerate().filter_map(|(k, w)| Some((k, held_waiver(w)?))) {
                for (r, (start, _)) in runs.iter().enumerate() {
                    if !used_runs.contains(&(name.clone(), k, r)) {
                        needless.push(map! {"library" => name.clone(), "entry" => *start, "run" => true});
                    }
                }
            }
        }
    }
    let mut all: Vec<u32> = prog.functions.keys().copied().collect();
    all.sort_unstable();
    let function_rows: Vec<Value> = all
        .iter()
        .map(|&va| census.row(va, area(va), game.contains(&va).then(|| subsystem(va))))
        .collect();
    // Each subsystem's remaining functions, the largest first.
    let mut remaining: Vec<u32> = game
        .iter()
        .copied()
        .filter(|va| census.remaining(*va))
        .collect();
    remaining.sort_by_key(|va| (-size[va], *va));
    let mut listed: FxMap<String, Vec<Value>> = FxMap::default();
    for &va in &remaining {
        listed
            .entry(subsystem(va))
            .or_default()
            .push(census.listed(va));
    }
    // The remaining functions that nothing reaches, everywhere, by area.
    const GAME: &str = "the game's code";
    let mut unreached: FxMap<String, [i64; 2]> = FxMap::default();
    for &va in all
        .iter()
        .filter(|va| census.remaining(**va) && !census.reachable.contains(va))
    {
        let key = if game.contains(&va) && !by_code {
            GAME.to_string()
        } else {
            main_area(area(va))
        };
        let cell = unreached.entry(key).or_default();
        cell[0] += 1;
        cell[1] += size[&va];
    }
    let unreached_rows: Vec<(String, Value)> = [GAME, "C runtime", "engine", "jgl", "third party"]
        .iter()
        .filter_map(|a| {
            unreached
                .get(*a)
                .map(|c| (a.to_string(), Value::from(c.to_vec())))
        })
        .collect();
    let apart_functions: FxSet<u32> = libs
        .iter()
        .filter(|l| l.issue.is_some())
        .flat_map(|l| l.functions.iter().copied())
        .collect();
    let mut sorted_kept: Vec<u32> = kept.iter().copied().collect();
    sorted_kept.sort_unstable();
    struct Frontier {
        entry: u32,
        name: String,
        area: String,
        bytes: i64,
        callees: usize,
        indirect: bool,
        subsystem: Option<String>,
    }
    let mut frontier: Vec<Frontier> = Vec::new();
    for &va in &sorted_kept {
        if hand.contains_key(&va) || apart_functions.contains(&va) {
            continue;
        }
        let f = &prog.functions[&va];
        let callees: Vec<u32> = edges(f).into_iter().filter(|t| kept.contains(t)).collect();
        if callees.iter().all(|t| hand.contains_key(t)) {
            frontier.push(Frontier {
                entry: va,
                name: ovr.get(&va).map_or(f.name.clone(), |ov| ov.name.clone()),
                area: main_area(area(va)),
                bytes: size[&va],
                callees: callees.len(),
                indirect: indirect(prog, f),
                subsystem: sub_of.get(&va).cloned(),
            });
        }
    }
    frontier.sort_by_key(|f| (-f.bytes, f.entry));
    // The platform boundary: each import's recompiled callers, and the files of
    // hand-written code that call it.
    let thunk_slot: FxMap<u32, u32> = prog
        .functions
        .iter()
        .filter(|(_, f)| thunk(prog, f))
        .map(|(va, f)| (*va, *import_slots(prog, f).iter().next().unwrap()))
        .collect();
    let mut import_callers: FxMap<u32, FxSet<u32>> = prog
        .iat
        .keys()
        .map(|slot| (*slot, FxSet::default()))
        .collect();
    for &va in sorted_kept.iter().filter(|va| !hand.contains_key(va)) {
        let f = &prog.functions[&va];
        let mut slots = import_slots(prog, f);
        slots.extend(edges(f).iter().filter_map(|t| thunk_slot.get(t).copied()));
        for slot in slots {
            import_callers.get_mut(&slot).unwrap().insert(va);
        }
    }
    let hand_imports = handwritten_imports(src)?;
    let mut iats: Vec<&crate::pe::Import> = Vec::new();
    {
        // An address's last import, in the place of its first.
        let mut seen: OrdMap<u32, usize> = OrdMap::new();
        for (k, imp) in prog.img.imports.iter().enumerate() {
            seen.insert(imp.iat, k);
        }
        iats.extend(seen.values().map(|k| &prog.img.imports[*k]));
    }
    iats.sort_by_key(|imp| (imp.dll.to_lowercase(), imp.name.clone()));
    struct ImportRow<'a> {
        imp: &'a crate::pe::Import,
        recompiled: Vec<u32>,
        hand_written: Vec<String>,
        calls: i64,
    }
    let mut imports: Vec<ImportRow> = iats
        .iter()
        .map(|imp| {
            let mut recompiled: Vec<u32> = import_callers[&imp.iat].iter().copied().collect();
            recompiled.sort_unstable();
            ImportRow {
                imp,
                recompiled,
                hand_written: hand_imports.get(&imp.name).cloned().unwrap_or_default(),
                calls: 0,
            }
        })
        .collect();
    // What holds a hand-written function at its level: its callers' reads of the
    // scratch registers it leaves (registers.rs).
    let regs = registers::analyze_across(prog, false, registers::callers_reads(path)?);
    let mut by_level: Vec<&Override> = hand.values().copied().collect();
    by_level.sort_by(|a, b| a.name.cmp(&b.name));
    let mut held: Vec<Value> = Vec::new();
    let nobody = FxSet::default();
    for ov in &by_level {
        let va = ov.entry;
        let lv = registers::levels(regs.ret[&va] & registers::planes(registers::ECX_EDX));
        if lv.is_empty() {
            continue;
        }
        let mut h = vec![
            ("entry".to_string(), Value::from(va)),
            ("name".to_string(), ov.name.as_str().into()),
            ("level".to_string(), ov.level.as_str().into()),
            ("returns".to_string(), ov.returns.as_str().into()),
        ];
        for (k, parts) in &lv {
            h.push((k.to_string(), parts.clone().into()));
        }
        if let Some((_, known)) = lv.iter().find(|(k, _)| *k == "known") {
            let parts = registers::parse(known).unwrap();
            let readers: Vec<Value> = regs
                .trace_sorted(va, parts, &nobody, false)
                .iter()
                .map(|((f, ip, how), p)| map! {"function" => *f, "at" => *ip, "how" => how.name(), "parts" => registers::names(*p)})
                .collect();
            h.push(("readers".to_string(), Value::List(readers)));
        }
        held.push(Value::Map(h));
    }
    // What holds a faithful function there: the bytes of its frame and the
    // register parts that later code reads, which it would keep at readable too;
    // one that keeps none has nothing to hold it.
    let (mut nothing, mut kept_rows, mut unaudited) = (Vec::new(), Vec::new(), Vec::new());
    let read_hand = read_later
        .get("hand-written")
        .and_then(toml::Value::as_table);
    for ov in by_level.iter().filter(|ov| ov.level == "faithful") {
        match read_hand.and_then(|t| t.get(&ov.name)) {
            None => unaudited.push(Value::from(ov.name.as_str())),
            Some(k) => {
                let frame = k["frame"].as_array().unwrap();
                let registers = k["registers"].as_array().unwrap();
                if !frame.is_empty() || !registers.is_empty() {
                    let bytes: i64 = frame.iter().map(|r| r[1].as_integer().unwrap()).sum();
                    kept_rows.push(map! {
                        "entry" => ov.entry, "name" => ov.name.as_str(), "frame" => toml_value(&k["frame"]),
                        "bytes" => bytes, "registers" => toml_value(&k["registers"]),
                    });
                } else {
                    nothing.push(Value::from(ov.name.as_str()));
                }
            }
        }
    }
    let exe = basename(&prog.img.path).to_string();
    let sessions: Vec<&Session> = sessions
        .iter()
        .filter(|s| s.md5.get(&exe) == Some(&prog.img.md5))
        .collect();
    let mut coverage = Value::Null;
    let mut frontier_calls: Vec<Option<i64>> = vec![None; frontier.len()];
    if !sessions.is_empty() {
        let reached: Vec<FxSet<u32>> = sessions
            .iter()
            .map(|s| {
                s.calls[&exe]
                    .iter()
                    .filter(|(va, n)| **n != 0 && kept.contains(va))
                    .map(|(va, _)| *va)
                    .collect()
            })
            .collect();
        let everywhere: FxSet<u32> = reached.iter().flatten().copied().collect();
        // The sessions' own counts are of the totals, as the areas' are.
        let calls: FxMap<u32, i64> = everywhere
            .iter()
            .map(|va| {
                (
                    *va,
                    sessions
                        .iter()
                        .map(|s| s.calls[&exe].get(va).copied().unwrap_or(0))
                        .sum(),
                )
            })
            .collect();
        let mut by_area: FxMap<String, CoverageCells> = FxMap::default();
        let mut cov_sub: FxMap<String, CoverageCells> = FxMap::default();
        for &va in &sorted_kept {
            let lib = lib_of.get(&va);
            let key = match lib.filter(|l| l.issue.is_some()) {
                Some(l) => l.name.clone(),
                None => main_area(area(va)),
            };
            let flags = [
                true,
                everywhere.contains(&va),
                hand.contains_key(&va),
                hand.contains_key(&va) && everywhere.contains(&va),
            ];
            let add = |cells: &mut CoverageCells| {
                for (cell, inside) in cells.iter_mut().zip(flags) {
                    if inside {
                        cell[0] += 1;
                        cell[1] += size[&va];
                    }
                }
            };
            add(by_area.entry(key).or_default());
            if game.contains(&va) {
                add(cov_sub.entry(subsystem(va)).or_default());
            }
        }
        let mut unreached: FxMap<&str, Vec<Value>> = FxMap::default();
        for ov in &by_level {
            if !everywhere.contains(&ov.entry) {
                unreached
                    .entry(where_[&ov.name])
                    .or_default()
                    .push(ov.name.as_str().into());
            }
        }
        let mut per_session = Vec::new();
        for (k, (ss, mine)) in sessions.iter().zip(&reached).enumerate() {
            let mine: FxSet<u32> = mine
                .iter()
                .copied()
                .filter(|va| !apart_functions.contains(va))
                .collect();
            let alone: Vec<u32> = mine
                .iter()
                .copied()
                .filter(|va| {
                    !reached
                        .iter()
                        .enumerate()
                        .any(|(j, r)| j != k && r.contains(va))
                })
                .collect();
            per_session.push(map! {
                "name" => ss.name.as_str(), "functions" => mine.len(), "bytes" => mine.iter().map(|va| size[va]).sum::<i64>(),
                "alone" => alone.len(), "alone_bytes" => alone.iter().map(|va| size[va]).sum::<i64>(),
            });
        }
        for (f, slot) in frontier.iter().zip(&mut frontier_calls) {
            *slot = Some(calls.get(&f.entry).copied().unwrap_or(0));
        }
        for imp in &mut imports {
            imp.calls = imp
                .recompiled
                .iter()
                .map(|va| calls.get(va).copied().unwrap_or(0))
                .sum();
        }
        let mut all_calls: Vec<(u32, i64)> = calls.iter().map(|(k, v)| (*k, *v)).collect();
        all_calls.sort_unstable();
        coverage = map! {
            "sessions" => Value::List(per_session),
            "areas" => Value::Map(ORDER.iter().filter_map(|a| by_area.get(*a).map(|c| (a.to_string(), coverage_value(c)))).collect()),
            "subsystems" => Value::Map(by_sub.keys().filter_map(|n| cov_sub.get(n).map(|c| (n.clone(), coverage_value(c)))).collect()),
            "apart" => Value::Map(libs.iter().filter_map(|l| by_area.get(&l.name).map(|c| (l.title.clone(), coverage_value(c)))).collect()),
            "unreached" => Value::Map(ORDER.iter().filter_map(|a| unreached.get(*a).map(|n| (a.to_string(), Value::List(n.clone())))).collect()),
            "calls" => Value::Map(all_calls.iter().map(|(va, n)| (format!("{va:08x}"), Value::from(*n))).collect()),
        };
    }
    let has_coverage = coverage.truthy();
    let subsystem_row = |name: &str, title: &str, issue: Option<i64>| {
        let (done, rest) = match tracks.get(&name.to_string()).unwrap() {
            Tracking::Done => (true, Value::Null),
            Tracking::Rest(issues) => (false, Value::from(issues.clone())),
        };
        map! {
            "name" => name,
            "title" => title,
            "issue" => issue,
            "done" => done,
            "rest" => rest,
            "columns" => columns_value(by_sub.get(&name.to_string()).unwrap()),
            "remaining" => listed.get(name).cloned().unwrap_or_default(),
        }
    };
    let mut subsystem_rows: Vec<Value> = subs
        .iter()
        .map(|s| subsystem_row(&s.name, &s.title, s.issue))
        .collect();
    if !by_code {
        subsystem_rows.push(subsystem_row(
            SHARED,
            "reached only through the subsystems' code",
            None,
        ));
        subsystem_rows.push(subsystem_row(NONE, "in no subsystem", None));
    }
    let apart_rows: Vec<Value> = libs
        .iter()
        .filter(|l| l.issue.is_some())
        .map(|l| {
            let dropped = l.entries.iter().all(|e| hand.contains_key(e) || l.unreachable.contains(e));
            let columns = apart.get(&l.name).map_or(Value::Map(Vec::new()), columns_value);
            map! {"name" => l.name.as_str(), "title" => l.title.as_str(), "issue" => l.issue, "dropped" => dropped, "columns" => columns, "entries" => l.entries.clone()}
        })
        .collect();
    let leaks: Vec<(String, Value)> = libs
        .iter()
        .filter(|l| !l.leaks.is_empty())
        .map(|l| {
            let mut items: Vec<(&u32, &FxSet<u32>)> = l.leaks.iter().collect();
            items.sort_by_key(|(va, _)| **va);
            let rows = items
                .iter()
                .map(|(va, callers)| {
                    let mut c: Vec<u32> = callers.iter().copied().collect();
                    c.sort_unstable();
                    (va.to_string(), Value::from(c))
                })
                .collect();
            (l.name.clone(), Value::Map(rows))
        })
        .collect();
    let frontier_rows: Vec<Value> = frontier
        .iter()
        .zip(&frontier_calls)
        .map(|(f, calls)| {
            let mut row = map! {
                "entry" => f.entry, "name" => f.name.as_str(), "area" => f.area.as_str(), "bytes" => f.bytes,
                "callees" => f.callees, "indirect" => f.indirect, "subsystem" => f.subsystem.clone(),
            };
            if let Some(n) = calls {
                row.set("calls", *n);
            }
            row
        })
        .collect();
    let import_rows: Vec<Value> = imports
        .iter()
        .map(|i| {
            let mut row = map! {"dll" => i.imp.dll.as_str(), "name" => i.imp.name.as_str(), "recompiled" => i.recompiled.clone(), "hand_written" => i.hand_written.clone()};
            if has_coverage {
                row.set("calls", i.calls);
            }
            row
        })
        .collect();
    Ok(map! {
        "module" => module.file,
        "by_code" => by_code,
        "areas" => Value::Map(ORDER.iter().filter_map(|a| totals.get(*a).map(|c| (a.to_string(), columns_value(c)))).collect()),
        "subsystems" => Value::List(subsystem_rows),
        "unreached" => Value::Map(unreached_rows),
        "functions" => Value::List(function_rows),
        "apart" => Value::List(apart_rows),
        "leaks" => Value::Map(leaks),
        "dropped_held" => Value::List(dropped_held),
        "needless_waivers" => Value::List(needless),
        "frontier" => Value::List(frontier_rows),
        "hand_written" => hand.len(),
        "registers" => Value::List(held),
        "faithful" => map! {"nothing" => Value::List(nothing), "kept" => Value::List(kept_rows), "unaudited" => Value::List(unaudited)},
        "imports" => Value::List(import_rows),
        "coverage" => coverage,
    })
}

fn cells(columns: &Value) -> String {
    let mut out = String::new();
    let value = |c: &str, k: usize| columns.get(c).map_or(0, |v| v.list()[k].int());
    for c in COLUMNS {
        out.push_str(&format!(
            "{:>7} {:>9}",
            commas(value(c, 0)),
            commas(value(c, 1))
        ));
    }
    let hand_written: i64 = LEVELS.iter().map(|c| value(c, 1)).sum();
    let everything = hand_written + value("recompiled", 1);
    let share = if everything != 0 {
        (100 * hand_written) as f64 / everything as f64
    } else {
        0.0
    };
    out.push_str(&format!("{share:>8.1}%"));
    out
}

/// A subsystem row's issue and what tracks the rest: `(#108; rest #331, #341)`,
/// `(#171, done)`.
fn tracking_text(s: &Value) -> String {
    let issue = s["issue"]
        .truthy()
        .then(|| format!("#{}", s["issue"].int()));
    let rest = if s["done"].bool() {
        "done".to_string()
    } else {
        let issues: Vec<String> = s["rest"]
            .list()
            .iter()
            .map(|n| format!("#{}", n.int()))
            .collect();
        format!("rest {}", issues.join(", "))
    };
    match (issue, s["done"].bool()) {
        (Some(i), true) => format!(" ({i}, {rest})"),
        (Some(i), false) => format!(" ({i}; {rest})"),
        (None, _) => format!(" ({rest})"),
    }
}

/// A subsystem's remaining functions: their counts by mark, and the `list`
/// largest (all of them for None).
fn remaining_text(fns: &[Value], list: Option<usize>) -> Vec<String> {
    let marked = |m: &str| {
        fns.iter()
            .filter(|f| !f["mark"].is_null() && f["mark"].str() == m)
            .count()
    };
    let shown = list.map_or(fns.len(), |n| n.min(fns.len()));
    let mut out = vec![format!(
        "    {} recompiled, {} bytes: {} with only hand-written callers, {} held only by data, {} that nothing reaches; {}:",
        commas(fns.len() as i64),
        commas(fns.iter().map(|f| f["bytes"].int()).sum()),
        marked(HAND_CALLERS),
        marked(DATA_ONLY),
        marked(UNREACHED),
        if shown == fns.len() {
            "all of them".to_string()
        } else {
            format!("the {shown} largest")
        }
    )];
    for f in &fns[..shown] {
        let mark = if f["mark"].is_null() {
            ""
        } else {
            f["mark"].str()
        };
        out.push(format!(
            "      {:08x} {:>7}  {mark:<9}  {}",
            f["entry"].int(),
            commas(f["bytes"].int()),
            f["name"].str()
        ));
    }
    out
}

/// `list` is how many of each subsystem's remaining functions to name, None
/// for all.
pub fn text(r: &Value, limit: usize, list: Option<usize>) -> String {
    let mut head = format!("{:<16}", "");
    for c in COLUMNS {
        head.push_str(&format!("{c:>17}"));
    }
    head.push_str("  hand-written");
    let mut out: Vec<String> = vec!["Functions and instruction bytes".into(), head];
    let mut total: Columns = Columns::default();
    for (a, columns) in r["areas"].entries() {
        out.push(format!("{a:<16}{}", cells(columns)));
        for (k, c) in COLUMNS.iter().enumerate() {
            total[k][0] += columns[*c].list()[0].int();
            total[k][1] += columns[*c].list()[1].int();
        }
    }
    out.push(format!("{:<16}{}", "total", cells(&columns_value(&total))));
    let by_code = r["by_code"].bool();
    out.push(if by_code {
        format!("{} by part:", r["module"].str())
    } else {
        "the game's code (game, and game or engine) by subsystem:".into()
    });
    let legend = format!(
        "under each row, its recompiled functions but the funclets: their count and {} of them, \
         the largest first (--functions has them all), marked {UNREACHED} where nothing reaches \
         it in the hand-written build, {HAND_CALLERS} where every function that calls it or takes \
         its address is hand-written, and {DATA_ONLY} where only data holds it",
        match list {
            Some(n) => format!("the {n} largest"),
            None => "all".to_string(),
        }
    );
    out.extend(wrap(&legend, 100, "  "));
    for s in r["subsystems"].list() {
        out.push(format!(
            "  {:<14}{}  {}{}",
            s["name"].str(),
            cells(&s["columns"]),
            s["title"].str(),
            tracking_text(s)
        ));
        let fns = s["remaining"].list();
        if !fns.is_empty() {
            out.extend(remaining_text(fns, list));
        }
    }
    let unreached = r["unreached"].entries();
    let total = |k: usize| {
        unreached
            .iter()
            .map(|(_, c)| c.list()[k].int())
            .sum::<i64>()
    };
    let by_area: Vec<String> = unreached
        .iter()
        .map(|(a, c)| {
            format!(
                "{a} {} ({} bytes)",
                commas(c.list()[0].int()),
                commas(c.list()[1].int())
            )
        })
        .collect();
    out.push(format!(
        "unreached in the hand-written build: {} recompiled functions, {} bytes, not counting funclets: {}",
        commas(total(0)),
        commas(total(1)),
        by_area.join(", ")
    ));
    for lib in r["apart"].list() {
        let state = if lib["dropped"].bool() {
            "dropped"
        } else {
            "to be dropped"
        };
        out.push(format!(
            "{} ({state}, #{}), not in the total:",
            lib["title"].str(),
            lib["issue"].int()
        ));
        out.push(format!("{:<16}{}", "", cells(&lib["columns"])));
    }
    for (name, leaks) in r["leaks"].entries() {
        // Code that calls into the library past its entries: an entry
        // data/areas.toml lacks, or library code that its entries do not reach
        // (through a table of functions); --out lists them.
        let callers: FxSet<i64> = leaks
            .entries()
            .iter()
            .flat_map(|(_, c)| c.list().iter().map(Value::int))
            .collect();
        out.push(format!(
            "{name}: {} functions that are not entries are called from {} outside it",
            leaks.entries().len(),
            callers.len()
        ));
    }
    let fr = r["frontier"].list();
    let cov = &r["coverage"];
    let has_cov = cov.truthy();
    let mut line = format!(
        "frontier: {} recompiled functions whose direct callees are all hand-written, {} of them calling none, {} with indirect calls; the {} largest:",
        fr.len(),
        fr.iter().filter(|f| f["callees"].int() == 0).count(),
        fr.iter().filter(|f| f["indirect"].bool()).count(),
        limit.min(fr.len())
    );
    if has_cov {
        line = line.strip_suffix(':').unwrap().to_string()
            + ", and the calls the sessions make of them:";
    }
    out.push(line);
    for f in fr.iter().take(limit) {
        let calls = if has_cov {
            format!("{:>12} calls", commas(f["calls"].int()))
        } else {
            String::new()
        };
        let sub = if f["subsystem"].is_null() {
            ""
        } else {
            f["subsystem"].str()
        };
        out.push(format!(
            "  {:08x} {:>6} bytes  {:<15} {sub:<8}{:>3} callees{:<10}{calls}  {}",
            f["entry"].int(),
            commas(f["bytes"].int()),
            f["area"].str(),
            f["callees"].int(),
            if f["indirect"].bool() {
                "  indirect"
            } else {
                ""
            },
            f["name"].str()
        ));
    }
    let regs = r["registers"].list();
    let known: Vec<&Value> = regs.iter().filter(|h| h.get("known").is_some()).collect();
    let maybe = regs
        .iter()
        .filter(|h| h.get("known").is_none() && h.get("maybe").is_some())
        .count();
    out.push(format!(
        "scratch registers: of {} hand-written functions, the callers of {} read ecx or edx after they return, those of {maybe} more may (through an indirect call), and those of {} more only push them; the known reads, by the instructions that read them in the end:",
        r["hand_written"].int(),
        known.len(),
        regs.len() - known.len() - maybe
    ));
    for h in known {
        let mut hows: Vec<(String, i64)> = Vec::new();
        for rd in h["readers"].list() {
            let how = rd["how"].str();
            match hows.iter_mut().find(|(n, _)| n == how) {
                Some(e) => e.1 += 1,
                None => hows.push((how.to_string(), 1)),
            }
        }
        let parts = h["known"].strs();
        let edx = registers::parse(&parts).unwrap() & registers::parse(&["edx"]).unwrap() != 0;
        let result = if h["returns"].str() == "edx:eax" && edx {
            " (edx:eax result)"
        } else {
            ""
        };
        let pointers = hows
            .iter()
            .find(|(n, _)| n == "indirect")
            .map_or(0, |e| e.1);
        hows.retain(|(n, _)| n != "indirect");
        hows.sort();
        let list: Vec<String> = hows.iter().map(|(how, n)| format!("{n} {how}")).collect();
        let more = if pointers != 0 {
            format!(", and {pointers} calls and functions reached through pointers may")
        } else {
            String::new()
        };
        out.push(format!(
            "  {:08x} {:<30} {}{result}: {}{more}",
            h["entry"].int(),
            h["name"].str(),
            parts.join(" "),
            list.join(", ")
        ));
    }
    let f = &r["faithful"];
    out.push(format!(
        "faithful: {} functions keep nothing that later code reads (kept.toml), {} are not in it (the stack audit predates them; --out names both), and {} keep frame bytes or parts of ecx and edx:",
        f["nothing"].list().len(),
        f["unaudited"].list().len(),
        f["kept"].list().len()
    ));
    for h in f["kept"].list() {
        let n = h["frame"].list().len();
        let bytes = h["bytes"].int();
        let mut what: Vec<String> = Vec::new();
        if n != 0 {
            what.push(format!(
                "{bytes} byte{} in {n} range{}",
                if bytes != 1 { "s" } else { "" },
                if n != 1 { "s" } else { "" }
            ));
        }
        what.extend(h["registers"].strs());
        out.push(format!(
            "  {:08x} {:<30} {}",
            h["entry"].int(),
            h["name"].str(),
            what.join(", ")
        ));
    }
    out.extend(imports_text(r["imports"].list(), r["module"].str(), has_cov));
    if has_cov {
        out.extend(coverage_text(cov, fr, by_code));
    }
    out.join("\n")
}

fn imports_text(imports: &[Value], module: &str, coverage: bool) -> Vec<String> {
    let used = |imp: &Value| {
        !imp["recompiled"].list().is_empty() || !imp["hand_written"].list().is_empty()
    };
    let called: Vec<&Value> = imports.iter().filter(|i| used(i)).collect();
    let mut out = vec![format!(
        "imports: {} of {module}'s {} are called in the hand-written build, {} by recompiled code and {} by hand-written code{}:",
        called.len(),
        imports.len(),
        called
            .iter()
            .filter(|i| !i["recompiled"].list().is_empty())
            .count(),
        called
            .iter()
            .filter(|i| !i["hand_written"].list().is_empty())
            .count(),
        if coverage {
            ", with the calls the sessions make of their recompiled callers"
        } else {
            ""
        }
    )];
    for imp in called {
        let fns = imp["recompiled"].list();
        let mut line = format!(
            "  {:<40}{:>5} recompiled",
            format!("{}!{}", imp["dll"].str(), imp["name"].str()),
            fns.len()
        );
        if coverage {
            line.push_str(&format!("{:>13} calls", commas(imp["calls"].int())));
        }
        if !fns.is_empty() {
            let shown: Vec<String> = fns
                .iter()
                .take(IMPORT_CALLERS)
                .map(|va| format!("{:08x}", va.int()))
                .collect();
            line.push_str("  ");
            line.push_str(&shown.join(" "));
            if fns.len() > IMPORT_CALLERS {
                line.push_str(&format!(" and {} more", fns.len() - IMPORT_CALLERS));
            }
        }
        out.push(line);
        if !imp["hand_written"].list().is_empty() {
            out.push(format!(
                "{:<48}hand-written: {}",
                "",
                imp["hand_written"].strs().join(", ")
            ));
        }
    }
    let unused: Vec<String> = imports
        .iter()
        .filter(|i| !used(i))
        .map(|i| format!("{}!{}", i["dll"].str(), i["name"].str()))
        .collect();
    out.push(format!("imports that nothing calls in the hand-written build, which the HLE keeps for the build without overrides and jgl.dll: {}", unused.len()));
    out.extend(wrap(&unused.join(" "), 100, "  "));
    out
}

fn coverage_row(cells: &Value) -> String {
    let v = |c: &str, k: usize| cells[c].list()[k].int();
    let mut out = String::new();
    for c in ["reached", "all"] {
        out.push_str(&format!("{:>7} {:>9}", commas(v(c, 0)), commas(v(c, 1))));
    }
    let share = if v("all", 1) != 0 {
        (100 * v("reached", 1)) as f64 / v("all", 1) as f64
    } else {
        0.0
    };
    out.push_str(&format!("{share:>8.1}%"));
    for c in ["hand-written reached", "hand-written"] {
        out.push_str(&format!("{:>7} {:>9}", commas(v(c, 0)), commas(v(c, 1))));
    }
    out
}

fn coverage_text(cov: &Value, frontier: &[Value], by_code: bool) -> Vec<String> {
    let sessions = cov["sessions"].list();
    let names: Vec<&str> = sessions.iter().map(|s| s["name"].str()).collect();
    let mut out = vec![
        format!(
            "coverage of the sessions ({}): functions and instruction bytes reached",
            names.join(", ")
        ),
        format!(
            "{:<16}{:>17}{:>17}{:>9}{:>17}{:>17}",
            "", "reached", "all", "bytes", "reached hw", "hand-written"
        ),
    ];
    let mut total: CoverageCells = CoverageCells::default();
    for (_, cells) in cov["areas"].entries() {
        for (k, c) in COVERAGE_COLUMNS.iter().enumerate() {
            total[k][0] += cells[*c].list()[0].int();
            total[k][1] += cells[*c].list()[1].int();
        }
    }
    for (a, cells) in cov["areas"].entries() {
        out.push(format!("{a:<16}{}", coverage_row(cells)));
    }
    out.push(format!(
        "{:<16}{}",
        "total",
        coverage_row(&coverage_value(&total))
    ));
    if !cov["subsystems"].entries().is_empty() {
        out.push(if by_code { "by part:" } else { "the game's code by subsystem:" }.into());
    }
    for (name, cells) in cov["subsystems"].entries() {
        out.push(format!("  {name:<14}{}", coverage_row(cells)));
    }
    for (title, cells) in cov["apart"].entries() {
        out.push(format!("{title}, not in the total:"));
        out.push(format!("{:<16}{}", "", coverage_row(cells)));
    }
    for ss in sessions {
        out.push(format!(
            "  {}: {} functions, {} bytes; {} functions, {} bytes that no other session reaches",
            ss["name"].str(),
            commas(ss["functions"].int()),
            commas(ss["bytes"].int()),
            commas(ss["alone"].int()),
            commas(ss["alone_bytes"].int())
        ));
    }
    let run: Vec<&Value> = frontier.iter().filter(|f| f["calls"].int() != 0).collect();
    out.push(format!(
        "frontier: the sessions run {} of its {} functions, {} of its {} bytes",
        run.len(),
        frontier.len(),
        commas(run.iter().map(|f| f["bytes"].int()).sum()),
        commas(frontier.iter().map(|f| f["bytes"].int()).sum())
    ));
    let n: usize = cov["unreached"]
        .entries()
        .iter()
        .map(|(_, v)| v.list().len())
        .sum();
    out.push(format!(
        "hand-written functions that no session reaches: {n}"
    ));
    for (a, fns) in cov["unreached"].entries() {
        let mut line = format!("  {a} ({}):", fns.list().len());
        for name in fns.list() {
            let name = name.str();
            if line.len() + name.len() + 1 > 100 {
                out.push(line);
                line = "   ".to_string();
            }
            line.push(' ');
            line.push_str(name);
        }
        out.push(line);
    }
    out
}

/// `--functions`: the report's functions, a line each, with a header.
fn functions_tsv(r: &Value) -> String {
    let hexes = |v: &Value| -> String {
        v.list()
            .iter()
            .map(|va| format!("{:08x}", va.int()))
            .collect::<Vec<_>>()
            .join(",")
    };
    let mut out = String::from(
        "address\tname\tbytes\tstate\tfunclet_of\tarea\tsubsystem\treached\tcallers\ttakers\tslots\tcallees\n",
    );
    for f in r["functions"].list() {
        let funclet_of = match &f["funclet_of"] {
            Value::Null => String::new(),
            p => format!("{:08x}", p.int()),
        };
        let subsystem = if f["subsystem"].is_null() {
            "-"
        } else {
            f["subsystem"].str()
        };
        let reached = match &f["reached"] {
            Value::Null => "-",
            v if v.bool() => "yes",
            _ => "no",
        };
        out.push_str(&format!(
            "{:08x}\t{}\t{}\t{}\t{funclet_of}\t{}\t{subsystem}\t{reached}\t{}\t{}\t{}\t{}\n",
            f["entry"].int(),
            f["name"].str(),
            f["bytes"].int(),
            f["state"].str(),
            f["area"].str(),
            hexes(&f["callers"]),
            hexes(&f["takers"]),
            hexes(&f["slots"]),
            hexes(&f["callees"])
        ));
    }
    out
}

/// `--check`: a line for each remaining function that a `done` row still has and
/// that something reaches, and the issues that the rows' `rest` name.
fn check(r: &Value) -> (Vec<String>, Vec<i64>) {
    let mut errors = Vec::new();
    let mut rest: Vec<i64> = Vec::new();
    for s in r["subsystems"].list() {
        if !s["done"].bool() {
            rest.extend(s["rest"].list().iter().map(Value::int));
            continue;
        }
        for f in s["remaining"].list() {
            if f["mark"].is_null() || f["mark"].str() != UNREACHED {
                errors.push(format!(
                    "{} is done (data/areas.toml), but {:08x} {} ({} bytes) is recompiled and reached",
                    s["name"].str(),
                    f["entry"].int(),
                    f["name"].str(),
                    f["bytes"].int()
                ));
            }
        }
    }
    for d in r["dropped_held"].list() {
        if !d["waived"].is_null() {
            continue;
        }
        let what = if d["state"].str() == "trap" { "an unreachable entry, a trap" } else { "dropped" };
        let mut how = Vec::new();
        if !d["callers"].list().is_empty() {
            how.push(format!("called or taken by reached recompiled {}", hex_list(d["callers"].list())));
        }
        if !d["slots"].list().is_empty() {
            how.push(format!("held by the data slots {}", hex_list(d["slots"].list())));
        }
        errors.push(format!(
            "library {}'s {:08x} is {what}, but it is {}: give the reason nothing reaches it through them in its waivers (data/areas.toml)",
            d["library"].str(),
            d["entry"].int(),
            how.join(" and ")
        ));
    }
    for d in r["needless_waivers"].list() {
        if d["run"].truthy() {
            errors.push(format!(
                "library {}'s waiver of what the data from {:08x} holds is needless: that run holds none of its functions that only data holds (data/areas.toml)",
                d["library"].str(),
                d["entry"].int()
            ));
            continue;
        }
        errors.push(format!(
            "library {}'s waiver of {:08x} is needless: nothing reached calls or takes it, and no data slot holds it (data/areas.toml)",
            d["library"].str(),
            d["entry"].int()
        ));
    }
    rest.sort_unstable();
    rest.dedup();
    (errors, rest)
}

fn hex_list(v: &[Value]) -> String {
    v.iter().map(|x| format!("{:08x}", x.int())).collect::<Vec<_>>().join(", ")
}

pub fn write_value(path: &str, v: &Value) -> Res<()> {
    std::fs::write(path, v.encode()).map_err(|e| crate::util::os_error(&e, path))
}

/// `recomp report`.
pub fn main(argv: &[String]) -> i32 {
    let mut args = Args::parse(
        argv,
        &[
            "--overrides",
            "--src",
            "--frontier",
            "--list",
            "--out",
            "--functions",
        ],
        &["--check"],
        &["--coverage"],
    );
    let exe = args.positional(0, "exe");
    // The module's own hand-written code and areas (module.rs).
    let module = match Module::of(&exe) {
        Ok(m) => m,
        Err(e) => {
            eprintln!("error: {e}");
            return 1;
        }
    };
    let toml_path = args.value("--overrides").unwrap_or_else(|| module.overrides());
    let src = args.value("--src").unwrap_or_else(|| module.src());
    let frontier: usize = args
        .value("--frontier")
        .map_or(30, |v| v.parse().expect("--frontier takes a number"));
    let list: Option<usize> = match args.value("--list").as_deref() {
        None => Some(10),
        Some("all") => None,
        Some(v) => Some(v.parse().expect("--list takes a number or all")),
    };
    let checking = args.flag("--check");
    let coverage = args.values("--coverage");
    args.finish(1);
    let run = || -> Res<Value> {
        let table = load_areas_of(module)?;
        let kept = load_kept(&path_str(&data_dir().join("kept.toml")))?;
        let sessions: Vec<Session> = coverage
            .iter()
            .map(|p| read_coverage(p))
            .collect::<Res<_>>()?;
        let r = report(&exe, &toml_path, &src, &table, &kept, &sessions)?;
        let md5 = Image::load(&exe)?.md5;
        for (path, ss) in coverage.iter().zip(&sessions) {
            if !ss.md5.values().any(|m| *m == md5) {
                bail!("{path} is not from a build of {exe}");
            }
        }
        Ok(r)
    };
    let r = match run() {
        Ok(r) => r,
        Err(e) => {
            eprintln!("error: {e}");
            return 1;
        }
    };
    if checking {
        let (errors, rest) = check(&r);
        let rest: Vec<String> = rest.iter().map(i64::to_string).collect();
        println!("rest: {}", rest.join(" "));
        for e in &errors {
            eprintln!("error: {e}");
        }
        return i32::from(!errors.is_empty());
    }
    println!("{}", text(&r, frontier, list));
    if let Some(path) = args.value("--out") {
        if let Err(e) = write_value(&path, &r) {
            eprintln!("error: {e}");
            return 1;
        }
    }
    if let Some(path) = args.value("--functions")
        && let Err(e) = std::fs::write(&path, functions_tsv(&r))
    {
        eprintln!("error: {}", crate::util::os_error(&e, &path));
        return 1;
    }
    0
}
