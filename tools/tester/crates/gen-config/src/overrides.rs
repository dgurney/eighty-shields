//! civ3/overrides.toml and the tester's own: the hand-written
//! functions and the recompiled ones they call, by name, with the function's
//! entry and what the overrides suite needs to call it.
//!
//! An entry with `recompiled = true` is a recompiled function that hand-written
//! code calls. A function that never returns (`noreturn = true`), hand-written
//! or recompiled, ends what counts as the code of the functions that call it.
//! Each hand-written function has a `level`, how far it is from a transcription
//! of the original. [globals] names game globals, with their address (and the
//! size of a table, for the tester), and [imports] names the Win32 functions
//! that hand-written code calls through the import table, by DLL. [strays] is
//! the report's.

use crate::kept::Kept;
use crate::registers;
use civ3_gen::program::{Function, Image, Kind, Program};
use civ3_gen::toml::{self, Table, Value};
use civ3_gen::util::{OrdMap, float_text};
use iced_x86::{FlowControl as F, OpKind};
use std::collections::{HashMap, HashSet};
use std::fmt::Write as _;
use std::path::{Path, PathBuf};

pub use civ3_recomp::overrides::{LEVELS, Override, PRECISIONS, RESERVED, RETURNS, TESTS, stack_args};

/// (offset from the entry esp, length).
pub type Ranges = Vec<(i64, i64)>;

/// A document's entries: `items` in its order, with the lookup by address and the
/// order by address.
pub struct Overrides {
    pub items: Vec<Override>,
    index: HashMap<u32, u32>,
    by_va: Vec<u32>,
}

impl Overrides {
    pub fn get(&self, va: u32) -> Option<&Override> {
        self.index.get(&va).map(|k| &self.items[*k as usize])
    }

    pub fn contains(&self, va: u32) -> bool {
        self.index.contains_key(&va)
    }

    /// In the entries' order.
    pub fn sorted(&self) -> impl Iterator<Item = &Override> {
        self.by_va.iter().map(|k| &self.items[*k as usize])
    }

    /// No entries: the test-only overrides of a module that has none.
    pub fn empty() -> Overrides {
        Overrides { items: Vec::new(), index: HashMap::new(), by_va: Vec::new() }
    }
}

/// The named globals and imports: their addresses, and for an import its IAT
/// slot's.
#[derive(Default)]
pub struct Names {
    pub globals: OrdMap<String, i64>,
    /// name -> (DLL as the image names it, IAT slot)
    pub imports: OrdMap<String, (String, i64)>,
    /// The bytes of the globals that are more than a dword (tables).
    pub sizes: OrdMap<String, i64>,
    /// The entries of the functions overrides.toml names, hand-written and
    /// recompiled: the hand-written ones compute the original's return
    /// addresses from theirs, and push the others' as the original does.
    pub entries: OrdMap<String, u32>,
    /// The tokens of the proven waits (civ3_recomp::overrides::check_waits).
    pub tokens: civ3_recomp::overrides::Tokens,
}

/// civ3/overrides.toml, under the repository's root.
pub fn game_toml(root: &Path) -> PathBuf {
    root.join("civ3").join("overrides.toml")
}

/// The test-only overrides (`TEST_TOML`).
pub fn test_toml(root: &Path) -> PathBuf {
    root.join("tools").join("tester").join("overrides").join("overrides.toml")
}

/// The overrides.toml of a module whose functions hand-written code replaces
/// (civ3_recomp::module): civ3/overrides.toml, jgl/overrides.toml.
pub fn module_toml(root: &Path, module: &civ3_recomp::module::Module) -> PathBuf {
    root.join(module.folder).join("overrides.toml")
}

/// A module's test-only overrides: the exe's (`test_toml`), and those of jgl.dll in
/// a folder of its name beside them.
pub fn test_toml_of(root: &Path, module: &civ3_recomp::module::Module) -> PathBuf {
    if module.is_exe() { test_toml(root) } else { root.join("tools").join("tester").join("overrides").join(module.folder).join("overrides.toml") }
}

fn is_identifier(s: &str) -> bool {
    let b = s.as_bytes();
    !b.is_empty() && !b[0].is_ascii_digit() && b.iter().all(|c| c.is_ascii_alphanumeric() || *c == b'_')
}

fn quoted(s: &str) -> String {
    // Single quotes, unless the text has them and no double ones.
    let q = if s.contains('\'') && !s.contains('"') { '"' } else { '\'' };
    let mut out = String::with_capacity(s.len() + 2);
    out.push(q);
    for c in s.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            '\r' => out.push_str("\\r"),
            c if c == q => {
                out.push('\\');
                out.push(c);
            }
            c => out.push(c),
        }
    }
    out.push(q);
    out
}

/// A value of the document as the errors show it.
fn value_text(v: &Value) -> String {
    match v {
        Value::Int(v) => v.to_string(),
        Value::Float(v) => float_text(*v),
        Value::Bool(v) => (if *v { "True" } else { "False" }).to_owned(),
        Value::Str(s) => quoted(s),
        Value::Array(a) => format!("[{}]", a.iter().map(value_text).collect::<Vec<_>>().join(", ")),
        Value::Table(t) => {
            format!("{{{}}}", t.items.iter().map(|(k, v)| format!("{}: {}", quoted(k), value_text(v))).collect::<Vec<_>>().join(", "))
        }
    }
}

struct NamedGlobal {
    address: i64,
    size: i64,
}

/// [globals]: name -> address and bytes, checked.
fn globals_of(path: &str, table: &Table) -> Result<OrdMap<String, NamedGlobal>, String> {
    let mut out = OrdMap::default();
    let Some(spec) = table.get("globals") else { return Ok(out) };
    let Value::Table(spec) = spec else { return Err(format!("{path}: [globals] is not a table")) };
    for (name, place) in &spec.items {
        let (true, Value::Table(place)) = (is_identifier(name), place) else {
            return Err(format!("{path}: global {name} is not a C identifier with a table of its address"));
        };
        // `container` and `alias` say how a global may overlap another, which
        // the recompiler checks (crates/recomp/src/overrides.rs, globals_of).
        let mut unknown: Vec<&str> =
            place.items.iter().map(|(k, _)| k.as_str()).filter(|k| !matches!(*k, "address" | "size" | "container" | "alias")).collect();
        if !unknown.is_empty() {
            unknown.sort_unstable();
            return Err(format!("{path}: global {name} has unknown keys {}", unknown.join(", ")));
        }
        if place.get("address").is_none() {
            return Err(format!("{path}: global {name} has no address"));
        }
        for (key, a) in place.items.iter().filter(|(k, _)| k == "address" || k == "size") {
            if !matches!(a, Value::Int(v) if 0 < *v && *v < 1 << 32) {
                let what = if key == "size" { "a size" } else { "an address" };
                return Err(format!("{path}: global {name} has {key} = {}, not {what}", value_text(a)));
            }
        }
        let int = |key: &str| place.get(key).and_then(Value::as_int);
        out.insert(name.clone(), NamedGlobal { address: int("address").unwrap(), size: int("size").unwrap_or(4) });
    }
    Ok(out)
}

/// [imports]: C++ identifier -> (DLL, exported name). Ordinary imports are
/// strings. A decorated export uses { name = "_BinkOpen@8", as = "BinkOpen" }
/// so the header keeps a valid C++ identifier while resolution still checks
/// the exact PE import.
fn imports_of(path: &str, table: &Table) -> Result<OrdMap<String, (String, String)>, String> {
    let mut out = OrdMap::default();
    let Some(spec) = table.get("imports") else { return Ok(out) };
    let Value::Table(spec) = spec else { return Err(format!("{path}: [imports] is not a table")) };
    for (dll, names) in &spec.items {
        let Value::Array(names) = names else { return Err(format!("{path}: imports from {dll} are not a list of names")) };
        for entry in names {
            let (name, alias) = match entry {
                Value::Str(s) => (s.as_str(), s.as_str()),
                Value::Table(t) if t.items.len() == 2 => match (t.get("name"), t.get("as")) {
                    (Some(Value::Str(n)), Some(Value::Str(a))) if !n.is_empty() => (n.as_str(), a.as_str()),
                    _ => return Err(format!("{path}: import from {dll} is not a name or a table of name and as")),
                },
                _ => return Err(format!("{path}: import from {dll} is not a name or a table of name and as")),
            };
            if !is_identifier(alias) {
                return Err(format!("{path}: import {dll}!{alias} is not a C identifier"));
            }
            if out.contains(&alias.to_owned()) {
                return Err(format!("{path}: import {alias} is listed twice"));
            }
            let lower = dll.to_lowercase();
            let short = lower.strip_suffix(".dll").unwrap_or(&lower);
            out.insert(alias.to_owned(), (short.to_owned(), name.to_owned()));
        }
    }
    Ok(out)
}

/// A key of an override's `globals`: a global, or `<global>+<offset>`, the
/// dword at that byte offset in it (an entry of a table).
pub fn global_field(path: &str, name: &str, text: &str) -> (String, i64) {
    civ3_recomp::overrides::global_field(path, name, text).unwrap_or_else(|e| panic!("{}", e.0))
}

fn indexed(table: civ3_recomp::overrides::Overrides) -> Overrides {
    // The tester runs the original in place of a platform function, as it does a
    // recompiled function that hand-written code calls.
    let items: Vec<Override> = table
        .iter()
        .map(|(_, ov)| Override { recompiled: ov.recompiled || ov.platform, ..ov.clone() })
        .collect();
    let index = items.iter().enumerate().map(|(k, ov)| (ov.entry, k as u32)).collect();
    let mut by_va: Vec<u32> = (0..items.len() as u32).collect();
    by_va.sort_unstable_by_key(|k| items[*k as usize].entry);
    Overrides { items, index, by_va }
}

/// `load` of a document, with its error.
pub fn load_text(path: &str, text: &str) -> Result<Overrides, String> {
    use civ3_recomp::overrides as o;
    let table = o::parse_table(text)?;
    o::load_table(path, &table).map(indexed).map_err(|e| e.0)
}

fn read_table(path: &Path) -> Table {
    let text = std::fs::read_to_string(path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    toml::parse(&text)
}

/// The overrides, by entry. Panics with the recompiler's error.
pub fn load(path: &Path) -> Overrides {
    civ3_recomp::overrides::load(&path.to_string_lossy()).map(indexed).unwrap_or_else(|e| panic!("{}", e.0))
}

/// The section holding `va`, as an index in `img.sections`.
fn section_of(img: &Image, va: i64) -> Option<usize> {
    img.sections.iter().position(|s| s.va as i64 <= va && va < s.va as i64 + s.vsize as i64)
}

/// The named globals and imports of `img`. Each global must be data of the
/// image, and every import must be in its import table: a missing one is a
/// mistake in overrides.toml (a misspelt name or another DLL).
pub fn names(path: &Path, img: &Image) -> Names {
    let table = read_table(path);
    let path = path.to_string_lossy();
    let named = globals_of(&path, &table).unwrap_or_else(|e| panic!("{e}"));
    for (n, place) in named.iter() {
        let sec = section_of(img, place.address);
        if sec.is_none_or(|s| img.sections[s].executable) || section_of(img, place.address + place.size - 1) != sec {
            panic!("{path}: global {n} at {:08x} is not data of the image", place.address);
        }
    }
    let mut slots: HashMap<(String, &str), &civ3_gen::program::Import> = HashMap::new();
    for imp in &img.imports {
        let lower = imp.dll.to_lowercase();
        let short = lower.strip_suffix(".dll").unwrap_or(&lower).to_owned();
        slots.entry((short, imp.name.as_str())).or_insert(imp);
    }
    let mut out = Names::default();
    for (n, (dll, exported)) in imports_of(&path, &table).unwrap_or_else(|e| panic!("{e}")).iter() {
        let Some(imp) = slots.get(&(dll.clone(), exported.as_str())) else {
            panic!("{path}: import {dll}!{exported} is not in the image's import table");
        };
        out.imports.insert(n.clone(), (imp.dll.clone(), imp.iat as i64));
    }
    for ov in &load(Path::new(&*path)).items {
        out.entries.insert(ov.name.clone(), ov.entry);
    }
    for (n, place) in named.iter() {
        out.globals.insert(n.clone(), place.address);
        if place.size != 4 {
            out.sizes.insert(n.clone(), place.size);
        }
    }
    out
}

/// The named globals and imports of both overrides.toml files, and the entries
/// of their hand-written functions.
pub fn game_names(root: &Path, img: &Image) -> Names {
    module_names(root, &civ3_recomp::module::EXE, img)
}

/// game_names() of a module: its overrides.toml's and its test-only ones'.
pub fn module_names(root: &Path, module: &civ3_recomp::module::Module, img: &Image) -> Names {
    let mut out = Names::default();
    let mut sizes: OrdMap<String, i64> = OrdMap::default();
    for path in [module_toml(root, module), test_toml_of(root, module)].into_iter().filter(|p| p.exists()) {
        let n = names(&path, img);
        for (name, a) in n.globals.iter() {
            let size = n.sizes.get(name).copied().unwrap_or(4);
            if !out.globals.contains(name) {
                out.globals.insert(name.clone(), *a);
                sizes.insert(name.clone(), size);
            }
            if (out.globals.get(name), sizes.get(name)) != (Some(a), Some(&size)) {
                panic!("{}: global {name} has another address or size than in the other overrides.toml", path.display());
            }
        }
        for (name, v) in n.imports.items {
            out.imports.insert(name, v);
        }
        for (name, v) in n.entries.items {
            out.entries.insert(name, v);
        }
    }
    for (name, size) in sizes.items {
        if size != 4 {
            out.sizes.insert(name, size);
        }
    }
    out
}

/// Refuses a test-only override of a function that civ3/overrides.toml lists:
/// hand-written there, or recompiled there for hand-written code to call, whose
/// name would then be both the lifted copy's and the test-only function's.
pub fn check_test_only(root: &Path, game: &Overrides, test_only: &Overrides) {
    check_test_only_of(root, &civ3_recomp::module::EXE, game, test_only);
}

/// check_test_only() of a module's overrides.toml and its test-only ones.
pub fn check_test_only_of(root: &Path, module: &civ3_recomp::module::Module, game: &Overrides, test_only: &Overrides) {
    for t in test_only.sorted() {
        let Some(g) = game.get(t.entry) else { continue };
        if t.recompiled {
            continue;
        }
        let (tt, gt) = (test_toml_of(root, module), module_toml(root, module));
        if g.recompiled {
            panic!(
                "{}: [{}] is [{}], a recompiled function that hand-written code calls ({}); make it hand-written there instead",
                tt.display(),
                t.name,
                g.name,
                gt.display()
            );
        }
        panic!("{}: [{}] is the hand-written game function [{}] too; remove its test-only override", tt.display(), t.name, g.name);
    }
}

/// Checks that the `keeps` of an override without its frame hold what later
/// code reads of its frame and registers (kept.toml, `read`).
pub fn check_keeps(path: &Path, ov: &Override, kept: &Kept) {
    let Some(read) = kept.hand_written.get(&ov.name) else {
        panic!(
            "{}: [{}] has frame = false, but tools/tester/data/kept.toml, which says what later code reads of it, predates it: \
             rerun the stack audit (docs/re/stack.md)",
            path.display(),
            ov.name
        );
    };
    let covered = |x: i64| ov.keeps_frame.iter().any(|(o, n)| *o <= x && x < o + n);
    let missing: Vec<&(i64, i64)> = read.frame.iter().filter(|(o, n)| !(*o..o + n).all(covered)).collect();
    let lacking = registers::parse(&read.registers) & !registers::parse(&ov.keeps_registers);
    if !missing.is_empty() || lacking != 0 {
        panic!(
            "{}: [{}] has frame = false, but its keeps lack what later code reads (tools/tester/data/kept.toml): frame {missing:?}, registers {:?}",
            path.display(),
            ov.name,
            registers::names(lacking)
        );
    }
}

/// The C++ header with `names`' constants (civ3/include/civ3/override.h
/// includes it as civ3_names.h). `what` says where they come from.
pub fn header(names: &Names, what: &str) -> String {
    header_in(names, what, "civ3")
}

/// header() of a module whose names are in namespace `ns` (jgl::globals, which
/// jgl/include/jgl/override.h includes as jgl_names.h).
pub fn header_in(names: &Names, what: &str, ns: &str) -> String {
    // The waits' tokens' types (tokens_section), of the exe's code alone.
    let timer = if ns == "civ3" { "#include \"platform/timer.h\"\n#include \"platform/window.h\"\n\n" } else { "" };
    let mut out = format!("// Generated by the recompiler: {what}. Do not edit.\n#pragma once\n\n#include <cstdint>\n\n{timer}namespace {ns}::globals {{\n");
    let mut globals: Vec<&(String, i64)> = names.globals.iter().collect();
    globals.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, a) in globals {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u;").unwrap();
    }
    write!(out, "}} // namespace {ns}::globals\n\n// The IAT slots of the imports.\nnamespace {ns}::imports {{\n").unwrap();
    let mut imports: Vec<&(String, (String, i64))> = names.imports.iter().collect();
    imports.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, (dll, a)) in imports {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u; // {dll}").unwrap();
    }
    write!(out, "}} // namespace {ns}::imports\n\n// The entries of the functions.\nnamespace {ns}::entries {{\n").unwrap();
    let mut entries: Vec<&(String, u32)> = names.entries.iter().collect();
    entries.sort_unstable_by(|a, b| a.0.cmp(&b.0));
    for (n, a) in entries {
        writeln!(out, "inline constexpr uint32_t {n} = 0x{a:08x}u;").unwrap();
    }
    writeln!(out, "}} // namespace {ns}::entries").unwrap();
    if ns == "civ3" {
        out.push('\n');
        out.push_str(&civ3_recomp::overrides::tokens_section(&names.tokens, ns));
    }
    out
}

/// The addresses of `runs()`: the instructions of `func` that can run, those
/// its entry and resume points reach, but not past a call to a function of
/// `noreturn`. Sorted.
fn runs(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Vec<u32> {
    let mut out = Vec::new();
    let mut seen = vec![false; func.blocks.len()];
    let mut work = vec![func.entry];
    work.extend(&func.resumes);
    while let Some(va) = work.pop() {
        let Ok(k) = func.blocks.binary_search_by_key(&va, |b| b.start) else { continue };
        if std::mem::replace(&mut seen[k], true) {
            continue;
        }
        let b = &func.blocks[k];
        let mut ended = false;
        for i in prog.block_insns(b) {
            out.push(i.ip32());
            if i.flow_control() == F::Call && i.op0_kind() == OpKind::NearBranch32 && noreturn.contains(&i.near_branch32()) {
                ended = true;
                break;
            }
        }
        if !ended {
            work.extend(&b.succs);
        }
    }
    out.sort_unstable();
    out
}

fn ret_pops(prog: &Program, b: &civ3_gen::program::Block) -> i64 {
    let last = prog.last(b);
    if last.op_count() != 0 { last.immediate(0) as i64 } else { 0 }
}

/// The argument bytes the function's `ret` pops, of the rets it can reach with
/// `noreturn` the functions that do not return; for a function that reaches
/// none (the C runtime's entry, which ends in exit), of all of them; none for
/// one that has none (fast_error_exit, which ends in ExitProcess). The error
/// is the RecompileError of one whose rets differ.
pub fn popped(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Result<i64, String> {
    let reached = runs(prog, func, noreturn);
    popped_of(prog, func, &reached)
}

fn popped_of(prog: &Program, func: &Function, reached: &[u32]) -> Result<i64, String> {
    let mut ns: Vec<i64> = func
        .blocks
        .iter()
        .filter(|b| b.kind == Kind::Ret && reached.binary_search(&prog.last(b).ip32()).is_ok())
        .map(|b| ret_pops(prog, b))
        .collect();
    if ns.is_empty() {
        ns = func.blocks.iter().filter(|b| b.kind == Kind::Ret).map(|b| ret_pops(prog, b)).collect();
        if ns.is_empty() {
            return Ok(0);
        }
    }
    ns.sort_unstable();
    ns.dedup();
    if ns.len() != 1 {
        let list: Vec<String> = ns.iter().map(i64::to_string).collect();
        return Err(format!("{:08x} returns with ret {}", func.entry, list.join(", ")));
    }
    Ok(ns[0])
}

/// popped(), or for a function without a ret that it reaches, what the
/// functions it tail-jumps to pop, where they agree.
pub fn tail_popped(prog: &Program, func: &Function, noreturn: &HashSet<u32>) -> Result<i64, String> {
    let reached = runs(prog, func, noreturn);
    let at = |b: &civ3_gen::program::Block| reached.binary_search(&prog.last(b).ip32()).is_ok();
    if func.blocks.iter().any(|b| b.kind == Kind::Ret && at(b)) {
        return popped_of(prog, func, &reached);
    }
    let mut tails: Vec<u32> = func.blocks.iter().filter(|b| b.kind == Kind::Tail && at(b)).map(|b| b.target).collect();
    tails.sort_unstable();
    tails.dedup();
    let mut ns = Vec::new();
    let mut known = 0;
    for t in &tails {
        if let Some(g) = prog.function(*t) {
            known += 1;
            ns.push(popped(prog, g, noreturn)?);
        }
    }
    ns.sort_unstable();
    ns.dedup();
    if ns.len() == 1 && tails.len() == known { Ok(ns[0]) } else { popped_of(prog, func, &reached) }
}

/// Where the function's frame ends, by offset from its entry esp: past its
/// return address and the arguments its ret pops, and those of a function with
/// dead_args, which its callers never read. One that returns only through tail
/// jumps (map_reveal) pops what their targets pop, as a tail call leaves its
/// caller's arguments where the target's are.
pub fn frame_end(prog: &Program, func: &Function, ov: &Override, noreturn: &HashSet<u32>) -> i64 {
    let pops = tail_popped(prog, func, noreturn).unwrap_or_else(|e| panic!("{e}"));
    4 + pops + if ov.dead_args { 4 * stack_args(&ov.args) } else { 0 }
}

/// The hand-written functions of `tables` that do not keep their whole frame,
/// by entry, with the bytes of it that they keep (keeps_frame).
pub fn frame_keeps(tables: &[&Overrides]) -> OrdMap<u32, Ranges> {
    let mut out = OrdMap::default();
    for t in tables {
        for ov in t.items.iter().filter(|ov| !ov.recompiled && !ov.frame) {
            out.insert(ov.entry, ov.keeps_frame.clone());
        }
    }
    out
}

/// generate's `by_entry`: both tables' overrides, the test-only ones' over the
/// game's.
pub fn by_entry<'a>(game: &'a Overrides, test_only: &'a Overrides) -> HashMap<u32, &'a Override> {
    game.items.iter().chain(&test_only.items).map(|ov| (ov.entry, ov)).collect()
}

/// generate's `noreturn`.
pub fn noreturn_of(by_entry: &HashMap<u32, &Override>) -> HashSet<u32> {
    by_entry.iter().filter(|(_, ov)| ov.noreturn).map(|(va, _)| *va).collect()
}

/// What generate works out of the functions' frames.
pub struct FrameTables {
    /// Each function's frame end and the bytes of it that are kept. A function
    /// not here has rets that pop different sizes, and keeps all of it.
    pub keeps: OrdMap<u32, (i64, Ranges)>,
    /// What the stack audit found read of each function's frame, for
    /// civ3_recomp::frame::Exposure.
    pub read: HashMap<u32, Ranges>,
}

/// generate's `keeps` and `read`. Each frame-less function's kept bytes, and
/// where its frame ends: above the arguments its ret pops is its callers'
/// memory, which they read, a cdecl function's arguments among it (which it may
/// use as variables), but for those of one with dead_args. A recompiled
/// function's copy keeps what later code reads of its frame (kept's
/// `recompiled`, from the stack audit), nothing for one whose frames the runs
/// never read, as a hand-written function keeps its `keeps`.
pub fn frame_tables(prog: &Program, game: &Overrides, test_only: &Overrides, kept: &Kept) -> FrameTables {
    let by_entry = by_entry(game, test_only);
    let noreturn = noreturn_of(&by_entry);
    let mut keeps: OrdMap<u32, (i64, Ranges)> = OrdMap::default();
    for (va, ranges) in frame_keeps(&[game, test_only]).items {
        let func = prog.function(va).unwrap_or_else(|| panic!("{va:08x} is no function"));
        keeps.insert(va, (frame_end(prog, func, by_entry[&va], &noreturn), ranges));
    }
    for func in &prog.functions {
        let va = func.entry;
        if keeps.contains(&va) || by_entry.get(&va).is_some_and(|ov| !ov.recompiled) {
            continue;
        }
        if let Ok(n) = popped(prog, func, &noreturn) {
            keeps.insert(va, (4 + n, kept.recompiled.get(&va).cloned().unwrap_or_default()));
        }
    }
    // Whether later code reads the frames of the functions that the game stubs
    // stand for, or of their callees, and the callee-saved registers they save
    // there: in what the stack audit found read.
    let mut read: HashMap<u32, Ranges> = HashMap::new();
    for (va, (_, ranges)) in keeps.iter() {
        if by_entry.get(va).is_none_or(|ov| ov.recompiled) {
            read.insert(*va, ranges.clone());
        }
    }
    for ov in game.items.iter().filter(|ov| !ov.recompiled) {
        if let Some(k) = kept.hand_written.get(&ov.name) {
            read.insert(ov.entry, k.frame.clone());
        }
    }
    // The test-only overrides are recompiled in the game: what the runs read of
    // their frames is the recompiled function's.
    for ov in test_only.items.iter().filter(|ov| !ov.recompiled) {
        read.insert(ov.entry, kept.recompiled.get(&ov.entry).cloned().unwrap_or_default());
    }
    FrameTables { keeps, read }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::kept::KeptEntry;

    fn table(text: &str) -> Overrides {
        load_text("t.toml", text).unwrap()
    }

    #[test]
    #[should_panic(expected = "its keeps lack what later code reads")]
    fn keeps_must_hold_what_is_read() {
        let t = table("[f]\naddress = 0x1000\nlevel = \"readable\"\nkeeps = { frame = [[-8, 4]] }\n");
        let entry = KeptEntry { frame: vec![(-8, 8)], registers: Vec::new() };
        let kept = Kept { hand_written: HashMap::from([("f".to_owned(), entry)]), recompiled: HashMap::new() };
        check_keeps(Path::new("t.toml"), &t.items[0], &kept);
    }

    #[test]
    #[should_panic(expected = "is the hand-written game function [g] too")]
    fn test_only_of_a_hand_written_function() {
        let game = table("[g]\naddress = 0x1000\nlevel = \"readable\"\n");
        let test_only = table("[t]\naddress = 0x1000\nlevel = \"readable\"\n");
        check_test_only(Path::new("."), &game, &test_only);
    }
}
