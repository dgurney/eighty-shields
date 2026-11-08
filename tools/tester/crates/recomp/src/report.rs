//! How far the readable source has got (docs/ARCHITECTURE.md, "Levels of
//! hand-written code"): Civ3Conquests.exe's functions and instruction bytes by
//! level and area, and the frontier.
//!
//! ```text
//! recomp report ../game_gog/Conquests/Civ3Conquests.exe [--frontier N] [--out report.bin]
//! ```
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
use crate::libraries::{self, Library, dropped, edges, load_areas, shared, subsystems, thunk};
use crate::map;
use crate::metadata::metadata_for;
use crate::overrides::{self, LEVELS, Override, Overrides, parse_table};
use crate::pe::Image;
use crate::registers;
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, basename, commas, data_dir, path_str, read_text,
    repo_root, stem, wrap,
};
use crate::value::Value;
use iced_x86::{FlowControl as F, Mnemonic as M, OpKind as OK, Register as R};
use regex::Regex;
use std::path::Path;
use toml::Table;

/// The areas of the totals, in order. Hand-written code is in civ3/<folder>.
const ORDER: [&str; 5] = [
    "C runtime",
    "engine",
    "game",
    "game or engine",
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

/// `glob(os.path.join(src, "**", "*.cpp"), recursive=True)`, sorted: not what is
/// under a hidden name.
fn cpp_files(src: &str) -> Vec<String> {
    fn walk(dir: &Path, out: &mut Vec<String>) {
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
                walk(&path, out);
            } else if name.ends_with(".cpp") {
                out.push(path_str(&path));
            }
        }
    }
    let mut out = Vec::new();
    walk(Path::new(src), &mut out);
    out.sort();
    out
}

fn relative<'a>(path: &'a str, src: &str) -> &'a str {
    path.strip_prefix(src)
        .unwrap_or(path)
        .trim_start_matches(['/', std::path::MAIN_SEPARATOR])
}

/// The area of each hand-written function, by the folder of civ3/ that defines it.
pub fn folders(src: &str) -> Res<FxMap<String, &'static str>> {
    // The macros that define a hand-written function (civ3/include/civ3/override.h,
    // and the adapter of a native one, civ3/include/civ3/native.h).
    let definition =
        Regex::new(r"(?m)^CIV3_(?:CDECL|STDCALL|THISCALL|REGISTERS|ADAPTER)\((\w+)").unwrap();
    let mut out = FxMap::default();
    for path in cpp_files(src) {
        let rel = relative(&path, src);
        let folder = rel
            .split(['/', std::path::MAIN_SEPARATOR])
            .next()
            .unwrap_or(rel);
        for c in definition.captures_iter(&read_text(&path)?) {
            let Some(area) = folder_area(folder) else {
                bail!("{path}: {} is in civ3/{folder}, which has no area", &c[1]);
            };
            out.insert(c[1].to_string(), area);
        }
    }
    Ok(out)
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

/// The function of each funclet at or after `start`: the handler stub that a
/// function's C++ exception frame registers (its prologue pushes it), which is
/// `mov eax, offset FuncInfo; jmp`, and the unwind actions and catch blocks of
/// its FuncInfo.
fn funclet_parents(prog: &Program, start: u64) -> FxMap<u32, u32> {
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
                    if let Some(h) = read(handlers + 16 * j + 12).filter(|v| *v != 0 && *v >= start)
                    {
                        out.insert(h as u32, va);
                    }
                }
            }
        }
    }
    out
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

/// tools/recomp/data/kept.toml: what later code reads of each hand-written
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
    let meta = metadata_for(&img)?;
    let mut prog = Program::new(img, &meta)?;
    prog.discover()?;
    let prog = &prog;
    let ovr: Overrides = overrides::load(toml_path)?;
    let by_name: OrdMap<String, u32> = ovr.values().map(|ov| (ov.name.clone(), ov.entry)).collect();
    let hand: FxMap<u32, &Override> = ovr
        .values()
        .filter(|ov| !ov.recompiled)
        .map(|ov| (ov.entry, ov))
        .collect();
    let where_ = folders(src)?;
    for ov in ovr.values().filter(|ov| !ov.recompiled) {
        if !where_.contains_key(&ov.name) {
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
    let (crt, engine) = (range("crt"), range("engine"));
    let funclets = table["funclets"].as_integer().unwrap();
    let mut strays: FxSet<u32> = ovr
        .values()
        .flat_map(|ov| ov.strays.iter().map(|f| *f as u32))
        .collect();
    strays.extend(
        overrides::load_strays(toml_path)?
            .values()
            .flatten()
            .map(|f| *f as u32),
    );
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
        funclets: i64,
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
        if v >= funclets {
            if let Some(p) = parents.get(&va) {
                return area_of(*p, lib_of, hand, where_, parents, crt, engine, funclets);
            }
        }
        "game or engine".into()
    }
    let area = |va: u32| area_of(va, &lib_of, &hand, &where_, &parents, crt, engine, funclets);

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
    let game: FxSet<u32> = kept
        .iter()
        .copied()
        .filter(|va| matches!(area(*va).as_str(), "game" | "game or engine"))
        .collect();
    let outside: FxSet<u32> = prog
        .functions
        .keys()
        .copied()
        .filter(|va| !game.contains(va))
        .collect();
    let (subs, mut sub_of) = subsystems(prog, table, &by_name, &outside, &strays)?;
    let mut common = shared(prog, &sub_of, &strays);
    for va in &game {
        // A funclet is its function's, as for the areas.
        if *va as i64 >= funclets {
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
    by_sub.insert(SHARED.to_string(), Columns::default());
    by_sub.insert(NONE.to_string(), Columns::default());
    for va in &game {
        let c = &mut by_sub.get_mut(&subsystem(*va)).unwrap()[column_of(&hand, *va)];
        c[0] += 1;
        c[1] += size[va];
    }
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
        // prog.iat's dict: an address's last import, in the place of its first.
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
    let regs = registers::analyze(prog, false);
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
    let mut subsystem_rows: Vec<Value> = subs
        .iter()
        .map(|s| map! {"name" => s.name.as_str(), "title" => s.title.as_str(), "issue" => s.issue, "columns" => columns_value(by_sub.get(&s.name).unwrap())})
        .collect();
    subsystem_rows.push(map! {"name" => SHARED, "title" => "reached only through the subsystems' code", "issue" => Value::Null, "columns" => columns_value(by_sub.get(&SHARED.to_string()).unwrap())});
    subsystem_rows.push(map! {"name" => NONE, "title" => "in no subsystem", "issue" => Value::Null, "columns" => columns_value(by_sub.get(&NONE.to_string()).unwrap())});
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
        "areas" => Value::Map(ORDER.iter().filter_map(|a| totals.get(*a).map(|c| (a.to_string(), columns_value(c)))).collect()),
        "subsystems" => Value::List(subsystem_rows),
        "apart" => Value::List(apart_rows),
        "leaks" => Value::Map(leaks),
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

pub fn text(r: &Value, limit: usize) -> String {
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
    out.push("the game's code (game, and game or engine) by subsystem:".into());
    for s in r["subsystems"].list() {
        let issue = if s["issue"].truthy() {
            format!(" (#{})", s["issue"].int())
        } else {
            String::new()
        };
        out.push(format!(
            "  {:<14}{}  {}{issue}",
            s["name"].str(),
            cells(&s["columns"]),
            s["title"].str()
        ));
    }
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
    out.extend(imports_text(r["imports"].list(), has_cov));
    if has_cov {
        out.extend(coverage_text(cov, fr));
    }
    out.join("\n")
}

fn imports_text(imports: &[Value], coverage: bool) -> Vec<String> {
    let used = |imp: &Value| {
        !imp["recompiled"].list().is_empty() || !imp["hand_written"].list().is_empty()
    };
    let called: Vec<&Value> = imports.iter().filter(|i| used(i)).collect();
    let mut out = vec![format!(
        "imports: {} of the exe's {} are called in the hand-written build, {} by recompiled code and {} by hand-written code{}:",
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

fn coverage_text(cov: &Value, frontier: &[Value]) -> Vec<String> {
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
        out.push("the game's code by subsystem:".into());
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

pub fn write_value(path: &str, v: &Value) -> Res<()> {
    std::fs::write(path, v.encode()).map_err(|e| crate::util::os_error(&e, path))
}

/// `recomp report`.
pub fn main(argv: &[String]) -> i32 {
    let root = repo_root();
    let mut args = Args::parse(
        argv,
        &["--overrides", "--src", "--frontier", "--out"],
        &[],
        &["--coverage"],
    );
    let exe = args.positional(0, "exe");
    let toml_path = args
        .value("--overrides")
        .unwrap_or_else(|| path_str(&root.join("civ3").join("overrides.toml")));
    let src = args
        .value("--src")
        .unwrap_or_else(|| path_str(&root.join("civ3")));
    let frontier: usize = args
        .value("--frontier")
        .map_or(30, |v| v.parse().expect("--frontier takes a number"));
    let coverage = args.values("--coverage");
    args.finish(1);
    let run = || -> Res<Value> {
        let table = load_areas()?;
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
    println!("{}", text(&r, frontier));
    if let Some(path) = args.value("--out") {
        if let Err(e) = write_value(&path, &r) {
            eprintln!("error: {e}");
            return 1;
        }
    }
    0
}
