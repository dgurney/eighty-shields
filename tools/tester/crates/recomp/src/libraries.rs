//! The statically linked libraries of Civ3Conquests.exe (data/areas.toml): the
//! code their entries reach, or the runs of code areas.toml gives them, which the
//! progress report counts apart (report.rs), and the libraries that are dropped
//! rather than rewritten, which the recompiler leaves out (docs/ARCHITECTURE.md,
//! "Dropped libraries").
//!
//! The game's subsystems (data/areas.toml, `subsystems`) are what the report
//! counts the game's code by: the code that each one's seeds dominate in the
//! call graph (subsystems()), and apart the code that only theirs reaches
//! (shared()).
//!
//! A library is dropped once each of its entries is either hand-written in
//! overrides.toml (with `dropped = true` where it does none of the library's
//! work, `platform = true` for the C runtime's adapters on the platform's, as
//! jgl.dll's heap is, or rewritten, as the DCL's are), or one that areas.toml
//! says nothing reaches (`unreachable`), which keeps only a body that traps.
//! Its other functions are then unreachable, but the hand-written ones among
//! them, which are its entries too, unless code outside it calls them past its
//! entries or takes their addresses, which dropped() refuses: recompiled code,
//! as a hand-written function's original is not compiled into the build that
//! drops the library (the build without overrides and the shadow check's
//! originals keep what they call, emit.rs).

use crate::bail;
use crate::cfg::{Function, Program};
use crate::module::{EXE, Module};
use crate::overrides::{Overrides, parse_table, toml_text};
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, fnmatch, read_text,
};
use iced_x86::{FlowControl as F, OpKind as OK};
use toml::{Table, Value};

/// The areas file that `table` was read from, by the module it says it
/// describes, for messages.
pub fn areas_path(table: &Table) -> String {
    Module::of_areas(table).unwrap_or(&EXE).areas_path()
}

#[derive(Clone, Debug)]
pub struct Library {
    pub name: String,
    pub title: String,
    pub issue: Option<i64>,
    pub functions: FxSet<u32>,
    pub entries: Vec<u32>,
    /// Functions of it that code outside it calls, which are not entries.
    pub leaks: FxMap<u32, FxSet<u32>>,
    /// The entries that nothing reaches (`unreachable`), among `entries`.
    pub unreachable: FxSet<u32>,
}

/// What the recompiler leaves out of the dropped libraries: functions it emits
/// nothing for, and unreachable entries it emits a trap for.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Dropped {
    pub gone: FxSet<u32>,
    pub traps: FxSet<u32>,
}

/// Civ3Conquests.exe's areas.
pub fn load_areas() -> Res<Table> {
    load_areas_of(&EXE)
}

/// A module's areas, from its file in data/ (module.rs), which says which
/// module it describes unless it is the exe's.
pub fn load_areas_of(module: &Module) -> Res<Table> {
    let path = module.areas_path();
    let table =
        parse_table(&read_text(&path)?).map_err(|e| RecompileError(format!("{path}: {e}")))?;
    let of = Module::of_areas(&table).map_err(|e| RecompileError(format!("{path}: {e}")))?;
    if of != module {
        bail!("{path} describes {}, not {}", of.file, module.file);
    }
    Ok(table)
}

/// The functions `f` calls or tail-jumps to directly.
pub fn edges(f: &Function) -> FxSet<u32> {
    let mut out: FxSet<u32> = f.calls.iter().copied().collect();
    out.extend(
        f.blocks
            .iter()
            .filter(|b| b.tails())
            .map(|b| b.target.unwrap()),
    );
    out
}

/// An import thunk: `jmp [slot]`.
pub fn thunk(prog: &Program, f: &Function) -> bool {
    let mut it = f.insns();
    let (Some(ins), None) = (it.next(), it.next()) else {
        return false;
    };
    ins.i.flow_control() == F::IndirectBranch
        && ins.i.op0_kind() == OK::Memory
        && prog.is_import_slot(ins.i.memory_displacement64())
}

/// The 32-bit immediates of `f`'s instructions: the code addresses it takes among them.
pub fn taken(f: &Function) -> Vec<u32> {
    let mut out = Vec::new();
    for ins in f.insns() {
        for k in 0..ins.i.op_count() {
            if ins.i.op_kind(k) == OK::Immediate32 {
                out.push(ins.i.immediate(k) as u32);
            }
        }
    }
    out
}

fn ints(v: Option<&Value>) -> Vec<i64> {
    v.and_then(Value::as_array)
        .map(|a| a.iter().filter_map(Value::as_integer).collect())
        .unwrap_or_default()
}

/// The C runtime's code of data/areas.toml, [start, end).
pub fn crt(table: &Table) -> (u32, u32) {
    let crt = ints(table.get("crt"));
    (crt[0] as u32, crt[1] as u32)
}

/// The statically linked libraries of data/areas.toml; `entries` are the entries
/// of overrides.toml's functions, by name.
pub fn libraries(
    prog: &Program,
    table: &Table,
    entries: &OrdMap<String, u32>,
) -> Res<Vec<Library>> {
    let (crt_lo, crt_hi) = crt(table);
    let (crt_lo, crt_hi) = (i64::from(crt_lo), i64::from(crt_hi));
    let areas = areas_path(table);
    let mut out = Vec::new();
    let mut callers: FxMap<u32, FxSet<u32>> = FxMap::default();
    for f in prog.functions.values() {
        for t in edges(f) {
            callers.entry(t).or_default().insert(f.entry);
        }
    }
    let empty = Table::new();
    let libs = table
        .get("libraries")
        .and_then(Value::as_table)
        .unwrap_or(&empty);
    for (name, spec) in libs {
        let unreachable: FxSet<u32> = ints(spec.get("unreachable"))
            .into_iter()
            .map(|v| v as u32)
            .collect();
        let mut roots: Vec<u32> = Vec::new();
        if let Some(a) = spec.get("entries").and_then(Value::as_array) {
            roots.extend(
                a.iter()
                    .filter_map(Value::as_str)
                    .filter_map(|n| entries.get(&n.to_string()).copied()),
            );
        }
        roots.extend(ints(spec.get("addresses")).into_iter().map(|v| v as u32));
        let mut sorted: Vec<u32> = unreachable.iter().copied().collect();
        sorted.sort_unstable();
        roots.extend(sorted);
        let hex = |vs: &[u32]| {
            vs.iter()
                .map(|r| format!("{r:08x}"))
                .collect::<Vec<_>>()
                .join(", ")
        };
        let missing: Vec<u32> = roots
            .iter()
            .copied()
            .filter(|r| !prog.functions.contains_key(r))
            .collect();
        if !missing.is_empty() {
            bail!(
                "{areas}: library {name} has entries {}, which are not functions",
                hex(&missing)
            );
        }
        let mut lib: FxSet<u32> = FxSet::default();
        let mut work: Vec<u32> = roots.clone();
        let code = spec
            .get("code")
            .and_then(Value::as_array)
            .filter(|c| !c.is_empty());
        if let Some(code) = code {
            // Its runs of code, entries and all: what nothing reaches among
            // them is the library's too.
            let runs: Vec<(i64, i64)> = code
                .iter()
                .map(|r| {
                    let r = ints(Some(r));
                    (r[0], r[1])
                })
                .collect();
            lib = prog
                .functions
                .keys()
                .copied()
                .filter(|va| {
                    runs.iter()
                        .any(|(a, b)| *a <= *va as i64 && (*va as i64) < *b)
                })
                .collect();
            let outside: Vec<u32> = roots.iter().copied().filter(|r| !lib.contains(r)).collect();
            if !outside.is_empty() {
                bail!(
                    "{areas}: library {name} has entries {} outside its code",
                    hex(&outside)
                );
            }
            work.clear();
        }
        while let Some(va) = work.pop() {
            let Some(f) = prog.functions.get(&va) else {
                continue;
            };
            if lib.contains(&va) || (crt_lo <= va as i64 && (va as i64) < crt_hi) || thunk(prog, f)
            {
                continue;
            }
            lib.insert(va);
            work.extend(edges(f));
            // The callbacks it passes on.
            work.extend(taken(f));
        }
        let rootset: FxSet<u32> = roots.iter().copied().collect();
        let mut leaks: FxMap<u32, FxSet<u32>> = FxMap::default();
        for va in lib.iter().filter(|va| !rootset.contains(va)) {
            if let Some(cs) = callers.get(va) {
                let outside: FxSet<u32> = cs.iter().copied().filter(|c| !lib.contains(c)).collect();
                if !outside.is_empty() {
                    leaks.insert(*va, outside);
                }
            }
        }
        let title = spec
            .get("title")
            .and_then(Value::as_str)
            .unwrap_or_else(|| panic!("library {name} has no title"));
        out.push(Library {
            name: name.clone(),
            title: title.to_string(),
            issue: spec.get("issue").and_then(Value::as_integer),
            functions: lib,
            entries: roots,
            leaks,
            unreachable,
        });
    }
    Ok(out)
}

#[derive(Clone, Debug)]
pub struct Subsystem {
    pub name: String,
    pub title: String,
    pub issue: Option<i64>,
    pub seeds: FxSet<u32>,
}

/// What is left of a row of the report's subsystems: nothing (`done = true`),
/// or what the open issues of `rest` list.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Tracking {
    Done,
    Rest(Vec<i64>),
}

fn tracking_of(areas: &str, what: &str, spec: &Value) -> Res<Tracking> {
    match (spec.get("done"), spec.get("rest")) {
        (Some(Value::Boolean(true)), None) => Ok(Tracking::Done),
        (None, Some(Value::Array(a))) if !a.is_empty() => {
            let issues: Vec<i64> = a.iter().filter_map(Value::as_integer).collect();
            if issues.len() != a.len() {
                bail!("{areas}: {what}'s `rest` holds something that is not an issue number");
            }
            Ok(Tracking::Rest(issues))
        }
        (Some(_), Some(_)) => bail!("{areas}: {what} has both `done` and `rest`"),
        (None, None) => bail!("{areas}: {what} has neither `done = true` nor `rest`"),
        (Some(_), None) => bail!("{areas}: {what}'s `done` is not `true`"),
        (None, Some(_)) => bail!("{areas}: {what}'s `rest` is not a list of issue numbers"),
    }
}

/// The tracking of each subsystem of data/areas.toml, and of the top-level
/// tables `rows` (the report's rows outside the subsystems), by name.
pub fn tracking(table: &Table, rows: &[&str]) -> Res<OrdMap<String, Tracking>> {
    let areas = areas_path(table);
    let empty = Table::new();
    let specs = table
        .get("subsystems")
        .and_then(Value::as_table)
        .unwrap_or(&empty);
    let mut out = OrdMap::new();
    for (name, spec) in specs {
        out.insert(
            name.clone(),
            tracking_of(&areas, &format!("subsystem {name}"), spec)?,
        );
    }
    for name in rows {
        let Some(spec) = table.get(*name) else {
            bail!("{areas}: [{name}] is missing");
        };
        out.insert(name.to_string(), tracking_of(&areas, &format!("[{name}]"), spec)?);
    }
    Ok(out)
}

/// The functions whose addresses the data sections hold: vtables' slots, tables
/// of callbacks and handlers.
pub fn stored(prog: &Program) -> FxSet<u32> {
    let img = &prog.img;
    let mut out = FxSet::default();
    for s in img.data_sections() {
        let data = img.read(s.va as u64, s.vsize.min(s.raw_size) as u64);
        for w in data.chunks_exact(4) {
            let v = u32::from_le_bytes(w.try_into().unwrap());
            if prog.functions.contains_key(&v) {
                out.insert(v);
            }
        }
    }
    out
}

pub type Graph = FxMap<i64, FxSet<i64>>;

/// The immediate dominator of each node that `root` reaches (Cooper, Harvey and
/// Kennedy, "A Simple, Fast Dominance Algorithm").
pub fn dominators(succ: &Graph, root: i64) -> FxMap<i64, i64> {
    let sorted = |n: i64| -> Vec<i64> {
        let mut v: Vec<i64> = succ
            .get(&n)
            .map(|s| s.iter().copied().collect())
            .unwrap_or_default();
        v.sort_unstable();
        v
    };
    let mut order: Vec<i64> = Vec::new();
    let mut seen: FxSet<i64> = FxSet::default();
    seen.insert(root);
    let mut stack: Vec<(i64, Vec<i64>, usize)> = vec![(root, sorted(root), 0)];
    while let Some((node, next, at)) = stack.last_mut() {
        let mut pushed = None;
        while *at < next.len() {
            let m = next[*at];
            *at += 1;
            if seen.insert(m) {
                pushed = Some(m);
                break;
            }
        }
        match pushed {
            Some(m) => stack.push((m, sorted(m), 0)),
            None => {
                order.push(*node);
                stack.pop();
            }
        }
    }
    order.reverse();
    let rpo = order;
    let index: FxMap<i64, usize> = rpo.iter().enumerate().map(|(k, n)| (*n, k)).collect();
    let mut preds: FxMap<i64, Vec<i64>> = rpo.iter().map(|n| (*n, Vec::new())).collect();
    for n in &rpo {
        if let Some(ms) = succ.get(n) {
            for m in ms {
                preds.get_mut(m).unwrap().push(*n);
            }
        }
    }
    let mut idom: FxMap<i64, i64> = FxMap::default();
    idom.insert(root, root);
    let mut changed = true;
    while changed {
        changed = false;
        for n in &rpo[1..] {
            let mut done = preds[n].iter().filter(|p| idom.contains_key(p));
            let mut new = *done.next().unwrap();
            for p in done {
                let (mut a, mut b) = (*p, new);
                while a != b {
                    while index[&a] > index[&b] {
                        a = idom[&a];
                    }
                    while index[&b] > index[&a] {
                        b = idom[&b];
                    }
                }
                new = a;
            }
            if idom.get(n) != Some(&new) {
                idom.insert(*n, new);
                changed = true;
            }
        }
    }
    idom
}

pub const ROOT: i64 = -1;

/// The call graph that subsystems() and shared() walk: each function's calls,
/// tail jumps and the code addresses it takes, and a root (ROOT) that reaches the
/// program's entry point, the functions whose addresses data holds and those
/// nothing calls. `strays` (overrides.toml) are no functions in it.
pub fn graph(prog: &Program, strays: &FxSet<u32>) -> Graph {
    let mut root: FxSet<u32> = stored(prog);
    root.insert(prog.img.entry);
    let mut succ: Graph = FxMap::default();
    let mut called: FxSet<u32> = FxSet::default();
    for f in prog.functions.values() {
        let va = f.entry;
        if strays.contains(&va) {
            continue;
        }
        let mut targets = edges(f);
        targets.extend(taken(f));
        targets.retain(|t| prog.functions.contains_key(t) && *t != va && !strays.contains(t));
        called.extend(targets.iter().copied());
        succ.insert(va as i64, targets.iter().map(|t| *t as i64).collect());
    }
    root.extend(
        prog.functions
            .keys()
            .copied()
            .filter(|va| !called.contains(va)),
    );
    root.retain(|va| prog.functions.contains_key(va) && !strays.contains(va));
    succ.insert(ROOT, root.iter().map(|t| *t as i64).collect());
    succ
}

/// The game's subsystems of data/areas.toml, and the subsystem of each function
/// that one's seeds dominate: every path to it from the program's roots (its entry
/// point, the functions whose addresses data holds, those nothing calls) goes
/// through a seed of it, by calls, tail jumps and the code addresses code takes.
/// The nearest seed on those paths decides, so a subsystem's seeds that another's
/// code calls stay its own. `outside` (the C runtime, the libraries) is no
/// subsystem's. `entries` are overrides.toml's functions by name.
pub fn subsystems(
    prog: &Program,
    table: &Table,
    entries: &OrdMap<String, u32>,
    outside: &FxSet<u32>,
    strays: &FxSet<u32>,
) -> Res<(Vec<Subsystem>, FxMap<u32, String>)> {
    let areas = areas_path(table);
    let empty = Table::new();
    let specs = table
        .get("subsystems")
        .and_then(Value::as_table)
        .unwrap_or(&empty);
    let mut seeds: FxMap<u32, FxSet<String>> = FxMap::default();
    let mut named: OrdMap<u32, FxSet<String>> = OrdMap::new();
    let mut out = Vec::new();
    for (name, spec) in specs {
        let mut mine: FxSet<u32> = FxSet::default();
        if let Some(patterns) = spec.get("entries").and_then(Value::as_array) {
            for pattern in patterns.iter().filter_map(Value::as_str) {
                let found: Vec<u32> = entries
                    .iter()
                    .filter(|(n, _)| fnmatch(n, pattern))
                    .map(|(_, va)| *va)
                    .collect();
                if found.is_empty() {
                    bail!(
                        "{areas}: subsystem {name}'s entry {pattern} is no function of overrides.toml"
                    );
                }
                mine.extend(found.iter().copied());
                if !pattern.contains(['*', '?', '[']) {
                    named
                        .entry_or(found[0], FxSet::default)
                        .insert(name.clone());
                }
            }
        }
        for va in ints(spec.get("addresses")) {
            let va = va as u32;
            if !prog.functions.contains_key(&va) {
                bail!("{areas}: subsystem {name} has {va:08x}, which is not a function");
            }
            mine.insert(va);
        }
        if let Some(vtables) = spec.get("vtables").and_then(Value::as_array) {
            for v in vtables {
                let v = ints(Some(v));
                let (vt, slots) = (v[0], v[1]);
                for k in 0..slots {
                    let va = prog.img.u32((vt + 4 * k) as u64);
                    if !prog.functions.contains_key(&va) {
                        bail!(
                            "{areas}: subsystem {name}'s vtable {vt:08x} has {va:08x} in slot {:#x}, which is not a function",
                            4 * k
                        );
                    }
                    mine.insert(va);
                }
            }
        }
        for va in mine.iter().filter(|va| !outside.contains(va)) {
            seeds.entry(*va).or_default().insert(name.clone());
        }
        let title = spec
            .get("title")
            .and_then(Value::as_str)
            .unwrap_or_else(|| panic!("subsystem {name} has no title"));
        out.push(Subsystem {
            name: name.clone(),
            title: title.to_string(),
            issue: spec.get("issue").and_then(Value::as_integer),
            seeds: FxSet::default(),
        });
    }
    // A function that one subsystem's entries name, rather than match by a
    // pattern, is that one's whatever else lists it, as `city_*` would
    // otherwise take the cities' founding and capture from theirs. A function
    // that several subsystems list otherwise, such as DataIO's slots in every
    // object's vtable, or that two name, is none of theirs.
    for (va, names) in named.iter() {
        if seeds.contains_key(va) {
            seeds.insert(*va, names.clone());
        }
    }
    let seed_of: FxMap<u32, String> = seeds
        .iter()
        .filter(|(_, names)| names.len() == 1)
        .map(|(va, names)| (*va, names.iter().next().unwrap().clone()))
        .collect();
    for s in &mut out {
        s.seeds = seed_of
            .iter()
            .filter(|(_, n)| **n == s.name)
            .map(|(va, _)| *va)
            .collect();
    }
    let idom = dominators(&graph(prog, strays), ROOT);
    let mut owner: FxMap<i64, Option<String>> = FxMap::default();
    owner.insert(ROOT, None);
    let mut found: FxMap<u32, String> = FxMap::default();
    for &node in idom.keys() {
        if node == ROOT {
            continue;
        }
        let mut path = Vec::new();
        let mut va = node;
        while !owner.contains_key(&va) {
            if let Some(s) = seed_of.get(&(va as u32)) {
                owner.insert(va, Some(s.clone()));
                break;
            }
            path.push(va);
            va = idom[&va];
        }
        let result = owner[&va].clone();
        for p in path {
            owner.insert(p, result.clone());
        }
        if !outside.contains(&(node as u32)) {
            if let Some(n) = owner[&node].clone() {
                found.insert(node as u32, n);
            }
        }
    }
    Ok((out, found))
}

/// Whether an areas file's subsystems are given by their code, as jgl.dll's
/// parts are, rather than by seeds whose code they dominate.
pub fn subsystems_by_code(table: &Table) -> bool {
    table
        .get("subsystems")
        .and_then(Value::as_table)
        .is_some_and(|t| !t.is_empty() && t.values().all(|s| s.get("code").is_some()))
}

/// The subsystems of an areas file that gives each one's code as runs [start,
/// end) (`code`), and the subsystem of each function: the one whose runs hold
/// its entry. The runs may not overlap, and every function of the image but the
/// import thunks and `strays` must be in one, so that the rows add up to the
/// module.
pub fn parts(
    prog: &Program,
    table: &Table,
    strays: &FxSet<u32>,
) -> Res<(Vec<Subsystem>, FxMap<u32, String>)> {
    let areas = areas_path(table);
    let empty = Table::new();
    let specs = table
        .get("subsystems")
        .and_then(Value::as_table)
        .unwrap_or(&empty);
    let mut runs: Vec<(i64, i64, String)> = Vec::new();
    let mut out = Vec::new();
    for (name, spec) in specs {
        for key in ["entries", "addresses", "vtables"] {
            if spec.get(key).is_some() {
                bail!("{areas}: subsystem {name} has `{key}`, but its subsystems are given by their code");
            }
        }
        let code = spec.get("code").and_then(Value::as_array).filter(|c| !c.is_empty());
        let Some(code) = code else {
            bail!("{areas}: subsystem {name} has no `code`, as [[start, end], ...]");
        };
        for r in code {
            let r = ints(Some(r));
            if r.len() != 2 || r[0] >= r[1] {
                bail!("{areas}: subsystem {name}'s code has {r:x?}, which is not [start, end]");
            }
            runs.push((r[0], r[1], name.clone()));
        }
        let title = spec
            .get("title")
            .and_then(Value::as_str)
            .unwrap_or_else(|| panic!("subsystem {name} has no title"));
        out.push(Subsystem {
            name: name.clone(),
            title: title.to_string(),
            issue: spec.get("issue").and_then(Value::as_integer),
            seeds: FxSet::default(),
        });
    }
    runs.sort();
    for w in runs.windows(2) {
        if w[1].0 < w[0].1 {
            bail!(
                "{areas}: subsystem {}'s code [{:#010x}, {:#010x}) overlaps {}'s [{:#010x}, {:#010x})",
                w[1].2, w[1].0, w[1].1, w[0].2, w[0].0, w[0].1
            );
        }
    }
    let mut found: FxMap<u32, String> = FxMap::default();
    let mut outside: Vec<u32> = Vec::new();
    for (va, f) in &prog.functions {
        if strays.contains(va) || thunk(prog, f) {
            continue;
        }
        let v = i64::from(*va);
        match runs.iter().find(|(a, b, _)| *a <= v && v < *b) {
            Some((_, _, name)) => {
                found.insert(*va, name.clone());
            }
            None => outside.push(*va),
        }
    }
    if !outside.is_empty() {
        outside.sort_unstable();
        let list: Vec<String> = outside.iter().map(|va| format!("{va:08x}")).collect();
        bail!("{areas}: functions {} are in no subsystem's code", list.join(", "));
    }
    Ok((out, found))
}

/// The functions that only the subsystems' code reaches, of those that no
/// subsystem's seeds dominate (`found`, from subsystems()): every path to them
/// from the program's roots goes through a subsystem's code, if through no one
/// subsystem's seeds.
pub fn shared(prog: &Program, found: &FxMap<u32, String>, strays: &FxSet<u32>) -> FxSet<u32> {
    let succ = graph(prog, strays);
    let mut seen: FxSet<i64> = FxSet::default();
    seen.insert(ROOT);
    let mut work = vec![ROOT];
    while let Some(n) = work.pop() {
        if let Some(ts) = succ.get(&n) {
            for t in ts {
                if !seen.contains(t) && !found.contains_key(&(*t as u32)) {
                    seen.insert(*t);
                    work.push(*t);
                }
            }
        }
    }
    prog.functions
        .keys()
        .copied()
        .filter(|va| {
            !strays.contains(va) && !seen.contains(&(*va as i64)) && !found.contains_key(va)
        })
        .collect()
}

/// What the recompiler leaves out of the dropped libraries: each library that an
/// issue drops whose entries are all hand-written (with `dropped = true` or
/// `platform = true` where they do none of the library's work, or rewritten, as
/// the DCL's are), but for those nothing reaches, which trap. The other
/// functions of it get nothing, but its hand-written ones, which are its entries
/// whether `entries` names them or not (the C runtime's run of code holds the
/// rewritten functions that hand-written callers need among those that only its
/// own code reaches). An override with `dropped = true` must be an entry of a
/// library that an issue drops, and recompiled code outside the library must
/// reach only its entries: what a hand-written function's original calls, the
/// hand-written build does not compile.
pub fn dropped(prog: &Program, table: &Table, overrides: &Overrides) -> Res<Dropped> {
    if overrides.is_empty() {
        return Ok(Dropped::default());
    }
    let areas = areas_path(table);
    let by_name: OrdMap<String, u32> = overrides
        .values()
        .map(|ov| (ov.name.clone(), ov.entry))
        .collect();
    let libs = libraries(prog, table, &by_name)?;
    let hand_written: FxSet<u32> = overrides
        .values()
        .filter(|ov| !ov.recompiled)
        .map(|ov| ov.entry)
        .collect();
    let mut entry_of: FxMap<u32, &Library> = FxMap::default();
    for lib in libs.iter().filter(|l| l.issue.is_some()) {
        for va in &lib.entries {
            entry_of.insert(*va, lib);
        }
    }
    for ov in overrides.values() {
        let lib = entry_of.get(&ov.entry);
        if ov.dropped && lib.is_none() {
            bail!(
                "[{}] has dropped = true, but it is the entry of no library that {areas} has an issue drop",
                ov.name
            );
        }
        if let Some(lib) = lib {
            if lib.unreachable.contains(&ov.entry) {
                bail!(
                    "[{}] is hand-written, but {areas} has library {}'s {:08x} as an entry nothing reaches",
                    ov.name,
                    lib.name,
                    ov.entry
                );
            }
        }
    }
    let mut out = Dropped::default();
    let dropping: Vec<&Library> = libs
        .iter()
        .filter(|lib| {
            lib.issue.is_some()
                && lib
                    .entries
                    .iter()
                    .all(|va| lib.unreachable.contains(va) || hand_written.contains(va))
        })
        .collect();
    // What the dropped libraries' code calls or takes of another dropped
    // library is dropped with it (LoadPNG's libpng and libpng's zlib), and
    // what only hand-written functions' originals call.
    let all_dropped: FxSet<u32> = dropping
        .iter()
        .flat_map(|lib| lib.functions.iter().copied())
        .collect();
    for lib in dropping {
        // A hand-written function of it is compiled, so that code outside the
        // library may call it.
        let leak = lib
            .leaks
            .iter()
            .filter(|(va, _)| !hand_written.contains(va))
            .filter_map(|(va, outside)| {
                let outside = outside
                    .iter()
                    .filter(|c| !all_dropped.contains(c) && !hand_written.contains(c))
                    .min()?;
                Some((*va, *outside))
            })
            .min();
        if let Some((va, outside)) = leak {
            bail!(
                "library {} cannot be dropped: {outside:08x}, outside it, calls its {va:08x}, which is not an entry",
                lib.name,
            );
        }
        let entries: FxSet<u32> = lib
            .entries
            .iter()
            .copied()
            .chain(lib.functions.iter().copied().filter(|va| hand_written.contains(va)))
            .collect();
        let inner: FxSet<u32> = lib.functions.difference(&entries).copied().collect();
        for f in prog.funcs() {
            if !lib.functions.contains(&f.entry)
                && !all_dropped.contains(&f.entry)
                && !hand_written.contains(&f.entry)
            {
                if let Some(r) = taken(f).into_iter().filter(|t| inner.contains(t)).min() {
                    bail!(
                        "library {} cannot be dropped: {:08x}, outside it, takes the address of its {r:08x}, which is not an entry",
                        lib.name,
                        f.entry
                    );
                }
            }
        }
        out.gone.extend(
            inner
                .iter()
                .copied()
                .filter(|va| !lib.unreachable.contains(va)),
        );
        out.traps.extend(lib.unreachable.iter().copied());
    }
    Ok(out)
}

/// The strays of the hand-written functions (overrides.toml's `stray`): places in
/// their originals that the scan for code pointers takes for entries from data that
/// holds no pointer. The build with overrides compiles none of those originals, and
/// nothing calls a stray, so it gets nothing there either; the builds that compile
/// the originals keep them (emit.rs).
pub fn hand_written_strays(overrides: &Overrides) -> FxSet<u32> {
    overrides
        .values()
        .filter(|ov| !ov.recompiled)
        .flat_map(|ov| ov.strays.iter().map(|s| *s as u32))
        .collect()
}

/// What the dropped libraries' original code writes that the game never reads
/// (`output`), as [address, size]: the state hash leaves it out, as a build with
/// the library dropped never writes it.
pub fn unhashed(table: &Table) -> Res<Vec<(i64, i64)>> {
    let areas = areas_path(table);
    let mut out = Vec::new();
    let empty = Table::new();
    for (name, spec) in table
        .get("libraries")
        .and_then(Value::as_table)
        .unwrap_or(&empty)
    {
        let Some(output) = spec.get("output").and_then(Value::as_array) else {
            continue;
        };
        for r in output {
            let range: Option<(i64, i64)> = r.as_array().and_then(|a| match a.as_slice() {
                [Value::Integer(addr), Value::Integer(n)] if *n > 0 => Some((*addr, *n)),
                _ => None,
            });
            match range.filter(|_| spec.get("issue").is_some()) {
                Some(range) => out.push(range),
                None => bail!(
                    "{areas}: library {name} has output {}, not [address, size] of a library that an issue drops",
                    toml_text(r)
                ),
            }
        }
    }
    out.sort_unstable();
    Ok(out)
}
