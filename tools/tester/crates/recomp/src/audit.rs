//! The stack audit's report (docs/re/stack.md): what the audit build's runs
//! (`golden audit`, tools/tester/crates/golden/src/audit.rs) logged, by reading
//! instruction, beside the static candidates of frame.rs.
//!
//! ```text
//! recomp audit ../game_gog/Conquests/Civ3Conquests.exe <logs> \
//!     [--markdown out.md] [--out out.bin] [--kept kept.toml]
//! ```
//!
//! <logs> is a directory of the runs' <session>.tsv files (rc/audit.h). It lists:
//!
//! - the reads of dead stack, by reading instruction: the offset from its
//!   function's entry esp, the instructions that wrote the bytes last and those
//!   at which they died (by function), and how often each session read them. A
//!   stale slot (a push of a register a returned function left) that a callee
//!   reads as its argument is a register read, not a frame's: it is counted apart;
//! - the reads of ecx and edx that another function left (`left`, or kept through
//!   a call that did not write them, `through`), with the parts read; eax, mostly
//!   results, is only counted;
//! - the static candidates, by function, with those the runs confirmed marked;
//! - the instructions that, in the end, read ecx and edx that a function leaves
//!   its callers, as registers.rs finds them.
//!
//! Each read has a class (docs/re/stack.md, "Classes"): what the poison experiment
//! (tools/tests/stack-poison.sh) found, which data/reads.toml records by
//! instruction, or else what the instruction does with the value.

use crate::args::Args;
use crate::bail;
use crate::cfg::{Function, Kind, Program, seh_prologues, with_info};
use crate::frame;
use crate::kept;
use crate::map;
use crate::metadata::metadata_for;
use crate::overrides::{self, Override, Overrides, parse_table};
use crate::pe::Image;
use crate::registers::{self, ECX_EDX, How};
use crate::report::write_value;
use crate::stack::{StackDepths, signed32};
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, commas, data_dir, os_error, path_str, read_text,
    repo_root, signed, stem,
};
use crate::value::Value;
use iced_x86::{FlowControl as F, Mnemonic as M, OpAccess as A, OpKind as OK, Register as R};
use rayon::prelude::*;
use std::collections::{BTreeMap, BTreeSet};

pub const NEVER: u64 = 0x1FFFFFFF;
pub const HOST: u64 = 1 << 29;
const SOURCE_REGISTER: u32 = 30; // rc/audit.h
/// The registers whose pushes the audit follows, by its numbers.
const PUSHED: [R; 3] = [R::EAX, R::ECX, R::EDX];
/// The classes of register reads that the function that leaves the register has
/// to keep leaving it for: the others' values are not used (cpuid's, independent,
/// unreachable, reserved) or, in merges, do not change the game. A pushed value is
/// kept where a run reads its slot (load_logs' stale).
const KEEP: [&str; 4] = ["result", "convention", "result or convention", "game"];

/// The runs' reads of dead stack at one instruction.
#[derive(Clone, Debug, Default)]
pub struct Read {
    pub function: u32,
    pub ip: u32,
    pub kinds: BTreeSet<String>,
    pub offsets: BTreeSet<i64>,
    pub sizes: BTreeSet<i64>,
    /// Instructions, or NEVER, or 0 for host code; for a stale slot, the writer of
    /// the register pushed.
    pub writers: BTreeSet<u64>,
    pub deaths: BTreeSet<u64>,
    /// (kind, writer, offset from the writing frame's entry esp, length) of the runs.
    pub places: FxSet<(String, u64, i64, i64)>,
    /// By session.
    pub counts: OrdMap<String, i64>,
}

/// The runs' reads of ecx or edx that another function left, at one instruction.
#[derive(Clone, Debug)]
pub struct RegRead {
    pub function: u32,
    pub ip: u32,
    pub push: bool,
    /// left, merge or through.
    pub kind: String,
    pub parts: u32,
    /// Writing instructions, or calls (through, host).
    pub writers: BTreeSet<u64>,
    pub counts: OrdMap<String, i64>,
}

/// Function names and the function of an instruction, for the exe and jgl.dll:
/// overrides.toml's names, then the metadata's.
pub struct Names<'a> {
    pub progs: &'a [Program],
    names: FxMap<u32, String>,
    functions: FxMap<u32, &'a Function>,
    entries: Vec<u32>,
    owners: FxMap<u32, Vec<u32>>,
}

fn overrides_path() -> String {
    path_str(&repo_root().join("civ3").join("overrides.toml"))
}

/// Hexadecimal, with a minus sign where it is negative.
fn signed_hex(v: i64) -> String {
    if v < 0 {
        format!("-{:x}", -v)
    } else {
        format!("{v:x}")
    }
}

impl<'a> Names<'a> {
    pub fn new(progs: &'a [Program]) -> Res<Names<'a>> {
        let mut names: FxMap<u32, String> = overrides::load(&overrides_path())?
            .values()
            .map(|ov| (ov.entry, ov.name.clone()))
            .collect();
        // jgl.dll's hand-written functions, by their names (module.rs).
        let jgl = crate::module::JGL.overrides();
        if std::path::Path::new(&jgl).exists() {
            names.extend(overrides::load(&jgl)?.values().map(|ov| (ov.entry, ov.name.clone())));
        }
        let mut functions: FxMap<u32, &'a Function> = FxMap::default();
        for p in progs {
            functions.extend(p.functions.iter().map(|(va, f)| (*va, f)));
        }
        let mut entries: Vec<u32> = functions.keys().copied().collect();
        entries.sort_unstable();
        let mut owners: FxMap<u32, Vec<u32>> = FxMap::default();
        for (va, f) in &functions {
            for ins in f.insns() {
                let o = owners.entry(ins.ip()).or_default();
                if !o.contains(va) {
                    o.push(*va);
                }
            }
        }
        Ok(Names {
            progs,
            names,
            functions,
            entries,
            owners,
        })
    }

    pub fn prog(&self, ip: u64) -> &'a Program {
        self.progs
            .iter()
            .find(|p| p.img.contains(ip))
            .expect("an instruction of no module")
    }

    pub fn name(&self, va: u32) -> String {
        let name = self
            .names
            .get(&va)
            .map_or_else(|| self.functions[&va].name.clone(), |n| n.clone());
        if self.progs[0].img.contains(va as u64) {
            name
        } else {
            format!("jgl!{name}")
        }
    }

    /// The function an instruction is in: of those whose code has it, the nearest
    /// entry at or before it.
    pub fn function_of(&self, ip: u64) -> Option<u32> {
        let Some(owners) = u32::try_from(ip).ok().and_then(|i| self.owners.get(&i)) else {
            let k = self.entries.partition_point(|e| *e as u64 <= ip);
            return (k > 0).then(|| self.entries[k - 1]);
        };
        owners
            .iter()
            .copied()
            .filter(|f| *f as u64 <= ip)
            .max()
            .or_else(|| owners.iter().copied().min())
    }

    /// An instruction as `function+offset`.
    pub fn where_(&self, ip: u64) -> String {
        if ip == NEVER {
            return "never written".into();
        }
        if ip == 0 {
            return "host code".into();
        }
        match self.function_of(ip) {
            Some(f) => format!("{}+{}", self.name(f), signed_hex(ip as i64 - f as i64)),
            None => format!("{ip:08x}"),
        }
    }

    /// What the call at `ip` calls.
    pub fn call_target(&self, ip: u64) -> String {
        let prog = self.prog(ip);
        let Some(ins) = prog.decode(ip) else {
            return "a pointer".into();
        };
        if ins.i.op0_kind() == OK::NearBranch32 {
            return self.name(ins.i.near_branch_target() as u32);
        }
        if ins.i.op0_kind() == OK::Memory {
            if let Some(imp) = prog.import_at(ins.i.memory_displacement64() & 0xFFFFFFFF) {
                if ins.i.memory_base() == R::None {
                    return imp.name.clone();
                }
            }
        }
        "a pointer".into()
    }
}

/// The handlers that functions' exception frames register, which run only when a
/// guest exception is dispatched, never (docs/ARCHITECTURE.md, "Calls").
pub fn seh_handlers(prog: &Program) -> FxSet<u32> {
    let mut out = FxSet::default();
    for s in prog.img.code_sections() {
        seh_prologues(prog.img.read(s.va as u64, s.vsize as u64), |_, handler| {
            if prog.functions.contains_key(&handler) {
                out.insert(handler);
            }
        });
    }
    out
}

/// Whether the slot that the push at `ip` makes is written whole before anything
/// reads it, in the straight-line code after it: a local that the push only
/// reserves (`push ecx` before `fstp dword ptr [esp]`).
pub fn overwritten(prog: &Program, ip: u32) -> bool {
    let mut ins = prog.decode(ip as u64).unwrap();
    let mut off = 0i64; // the slot's offset from esp
    for _ in 0..12 {
        let Some(next) = prog.decode(ins.next() as u64) else {
            return false;
        };
        ins = next;
        if ins.i.flow_control() != F::Next {
            return false;
        }
        let i = &ins.i;
        let verdict = with_info(i, |info| {
            for m in info.used_memory() {
                if m.base() != R::ESP || m.index() != R::None {
                    continue;
                }
                let disp = signed32(m.displacement());
                let size = m.memory_size().size() as i64;
                if disp + size <= off || disp >= off + 4 {
                    continue;
                }
                return Some(m.access() == A::Write && disp <= off && disp + size >= off + 4);
            }
            None
        });
        if let Some(v) = verdict {
            return v;
        }
        if ins.mn() == M::Push {
            off += 4;
        } else if ins.mn() == M::Pop {
            off -= 4;
            if off < 0 {
                return false;
            }
        } else if with_info(i, |info| {
            info.used_registers()
                .iter()
                .any(|u| u.register() == R::ESP && matches!(u.access(), A::Write | A::ReadWrite))
        }) {
            return false;
        }
    }
    false
}

/// A row of the static reads: what register_keeps reads back of it.
pub struct StaticRead {
    function: u32,
    ip: u32,
    how: How,
    parts: u32,
    producers: Vec<u32>,
    class: String,
    left_by: Vec<String>,
    at: String,
}

/// The instructions that read, in the end, ecx and edx that a function leaves its
/// callers (registers.rs, known reads), with their classes.
fn static_register_reads(
    prog: &Program,
    names: &Names,
    game: &FxSet<i64>,
    noreturn: &FxSet<u32>,
    restore: &FxSet<u32>,
) -> Vec<StaticRead> {
    let res = registers::analyze(prog, false);
    let entries: Vec<u32> = prog.order.clone();
    let traced: Vec<(u32, FxMap<(u32, u32, How), u32>)> = entries
        .par_iter()
        .filter_map(|va| {
            let known = (res.ret[va] as u32) & ECX_EDX & registers::ALL;
            (known != 0).then(|| (*va, res.trace(*va, known, noreturn, false)))
        })
        .collect();
    let mut readers: BTreeMap<(u32, u32, How), (u32, BTreeSet<u32>)> = BTreeMap::new();
    for (va, found) in traced {
        for ((f, ip, how), parts) in found {
            if how != How::Indirect {
                let r = readers.entry((f, ip, how)).or_default();
                r.0 |= parts;
                r.1.insert(va);
            }
        }
    }
    let handlers = seh_handlers(prog);
    let mut out = Vec::new();
    for ((f, ip, how), (parts, producers)) in readers {
        let kept: Vec<u32> = producers
            .iter()
            .copied()
            .filter(|p| registers::live(res.summary[p].1) & parts == parts || restore.contains(p))
            .collect();
        let ins = prog.decode(ip as u64).unwrap();
        let class = if game.contains(&(ip as i64)) {
            "game"
        } else if how == How::Merge {
            "merge"
        } else if how == How::Push {
            if overwritten(prog, ip) {
                "reserved"
            } else {
                "pushed"
            }
        } else if ins.mn() == M::Cpuid {
            "cpuid"
        } else if res.minus_one(ins) {
            "independent"
        } else if handlers.contains(&f) {
            "unreachable"
        } else if kept.len() == producers.len() {
            "convention"
        } else if kept.is_empty() {
            "result"
        } else {
            "result or convention"
        };
        let mut left_by: Vec<String> = producers.iter().map(|p| names.name(*p)).collect();
        left_by.sort();
        out.push(StaticRead {
            function: f,
            ip,
            how,
            parts,
            producers: producers.into_iter().collect(),
            class: class.to_string(),
            left_by,
            at: names.where_(ip as u64),
        });
    }
    out
}

/// A run's read of ecx or edx that another function left; `restored` where that
/// function restores what its caller had there, `reserves` for a push that only
/// reserves a slot (overwritten()).
fn register_class(r: &RegRead, game: &FxSet<i64>, restored: bool, reserves: bool) -> &'static str {
    if game.contains(&(r.ip as i64)) {
        return "game";
    }
    if r.kind == "merge" {
        return "merge";
    }
    if r.push {
        return if reserves { "reserved" } else { "pushed" };
    }
    if r.kind == "through" || restored {
        return "convention";
    }
    "result"
}

/// The bytes of the frames of each function of `ends` that the runs read after it
/// returned, as [offset from its entry esp, length], merged: `places` are the
/// reads' (kind, writer, offset, length), `ends` where each function's arguments
/// end, from its entry esp. A read of a slot while it is stale is the pusher's
/// own; bytes above its arguments (which it may reuse as locals) are its callers',
/// which it writes through pointers as results.
pub fn frame_keeps(
    places: &[&(String, u64, i64, i64)],
    function_of: impl Fn(u64) -> Option<u32>,
    ends: &FxMap<u32, i64>,
) -> BTreeMap<u32, Vec<(i64, i64)>> {
    let mut found: BTreeMap<u32, BTreeSet<i64>> = BTreeMap::new();
    for (kind, w, place, run) in places.iter().map(|p| (&p.0, p.1, p.2, p.3)) {
        let f = if kind == "dead" && w != 0 && w != NEVER && w & HOST == 0 {
            function_of(w)
        } else {
            None
        };
        if let Some((f, end)) = f.and_then(|f| ends.get(&f).map(|e| (f, *e))) {
            found
                .entry(f)
                .or_default()
                .extend((place..place + run).filter(|o| *o < end));
        }
    }
    let mut out = BTreeMap::new();
    for (f, offs) in found {
        let mut ranges: Vec<(i64, i64)> = Vec::new();
        for o in offs {
            match ranges.last_mut() {
                Some(r) if r.0 + r.1 == o => r.1 += 1,
                _ => ranges.push((o, 1)),
            }
        }
        if !ranges.is_empty() {
            out.insert(f, ranges);
        }
    }
    out
}

/// The runs' logs, per file read in turn.
#[derive(Default)]
pub struct Logs {
    pub reads: OrdMap<(u32, u32), Read>,
    pub regs: BTreeMap<(u32, u32, bool, String), RegRead>,
    pub counted: OrdMap<String, OrdMap<String, i64>>,
    /// The instructions that wrote a register whose push a run read (as an
    /// argument or a local, while it was stale or after it died), with the
    /// register's number (eax, ecx, edx), the function that read the slot and
    /// whether it was one of its arguments (else a local of its).
    pub stale: FxSet<(u64, u32, u32, bool)>,
}

fn bad_line(path: &str, e: impl std::fmt::Display) -> RecompileError {
    RecompileError(format!("{path}: {e}"))
}

/// The runs' logs: reads of dead stack, register reads, per session the stale
/// arguments and eax reads they only count, and the stale pushes.
pub fn load_logs(paths: &[String]) -> Res<Logs> {
    let mut logs = Logs::default();
    for path in paths {
        let session = stem(path).to_string();
        for line in read_text(path)?.lines() {
            if line.starts_with('#') {
                continue;
            }
            let t: Vec<&str> = line.split('\t').collect();
            let hex = |k: usize| u64::from_str_radix(t[k], 16).map_err(|e| bad_line(path, e));
            let dec = |k: usize| t[k].parse::<i64>().map_err(|e| bad_line(path, e));
            if t[0] == "stack" {
                let kind = t[1];
                let (func, ip) = (hex(2)? as u32, hex(3)? as u32);
                let (off, run, size) = (dec(4)?, dec(5)?, dec(6)?);
                let (writer, death, place, mut source, n) =
                    (hex(7)?, hex(8)?, dec(9)?, hex(10)?, dec(11)?);
                let pushed = source >> SOURCE_REGISTER;
                source &= (1 << SOURCE_REGISTER) - 1;
                if pushed != 0 {
                    logs.stale
                        .insert((source, pushed as u32 - 1, func, off >= 0));
                }
                if kind == "stale" && off >= 0 {
                    *logs
                        .counted
                        .entry_or(session.clone(), OrdMap::new)
                        .entry_or("stale arguments".into(), || 0) += n;
                    continue;
                }
                let r = logs.reads.entry_or((func, ip), || Read {
                    function: func,
                    ip,
                    ..Read::default()
                });
                r.kinds.insert(kind.to_string());
                r.offsets.insert(off);
                r.sizes.insert(size);
                r.writers
                    .insert(if kind == "stale" { source } else { writer });
                r.deaths.insert(death);
                r.places.insert((kind.to_string(), writer, place, run));
                *r.counts.entry_or(session.clone(), || 0) += n;
            } else if t[0] == "register" {
                let kind = t[1];
                let (func, ip, parts) = (hex(2)? as u32, hex(3)? as u32, hex(4)? as u32);
                let (push, writer, n) = (t[5] == "1", hex(6)?, dec(7)?);
                if parts & ECX_EDX == 0 {
                    *logs
                        .counted
                        .entry_or(session.clone(), OrdMap::new)
                        .entry_or("eax reads".into(), || 0) += n;
                    continue;
                }
                let r = logs
                    .regs
                    .entry((func, ip, push, kind.to_string()))
                    .or_insert_with(|| RegRead {
                        function: func,
                        ip,
                        push,
                        kind: kind.to_string(),
                        parts: 0,
                        writers: BTreeSet::new(),
                        counts: OrdMap::new(),
                    });
                r.parts |= parts & ECX_EDX;
                r.writers.insert(writer);
                *r.counts.entry_or(session.clone(), || 0) += n;
            }
        }
    }
    Ok(logs)
}

/// The `*.tsv` of a directory, sorted: none with a hidden name.
pub fn tsv_files(dir: &str) -> Vec<String> {
    let mut out: Vec<String> = std::fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| {
            let n = e.file_name().to_string_lossy().into_owned();
            !n.starts_with('.') && n.ends_with(".tsv")
        })
        .map(|e| path_str(&e.path()))
        .collect();
    out.sort();
    out
}

pub fn load_programs(exe: &str) -> Res<Vec<Program>> {
    let dir = std::path::Path::new(exe)
        .parent()
        .map(path_str)
        .unwrap_or_default();
    let jgl = if dir.is_empty() {
        "jgl.dll".to_string()
    } else {
        path_str(&std::path::Path::new(&dir).join("jgl.dll"))
    };
    let mut progs = Vec::new();
    for path in [exe.to_string(), jgl] {
        let img = Image::load(&path)?;
        let meta = metadata_for(&img)?;
        let mut prog = Program::new(img, &meta)?;
        prog.discover()?;
        progs.push(prog);
    }
    Ok(progs)
}

fn counts_value(counts: &OrdMap<String, i64>) -> Value {
    Value::Map(
        counts
            .iter()
            .map(|(k, v)| (k.clone(), Value::from(*v)))
            .collect(),
    )
}

fn reads_ints(table: &toml::Table, key: &str) -> FxSet<i64> {
    table
        .get(key)
        .and_then(toml::Value::as_array)
        .map(|a| a.iter().filter_map(toml::Value::as_integer).collect())
        .unwrap_or_default()
}

fn ranges_value(ranges: &[(i64, i64)]) -> Value {
    Value::List(
        ranges
            .iter()
            .map(|(o, n)| Value::List(vec![(*o).into(), (*n).into()]))
            .collect(),
    )
}

/// The report of the runs of the exe, whose jgl.dll is next to it.
pub fn report(exe: &str, logs_dir: &str) -> Res<Value> {
    let progs = load_programs(exe)?;
    let prog = &progs[0];
    let img = &prog.img;
    let names = Names::new(&progs)?;
    let paths = tsv_files(logs_dir);
    if paths.is_empty() {
        bail!("{logs_dir} has no logs (<session>.tsv)");
    }
    let Logs {
        reads,
        regs,
        counted,
        stale,
    } = load_logs(&paths)?;
    let sessions: Vec<Value> = paths.iter().map(|p| Value::from(stem(p))).collect();
    let (cands, unfollowed) = frame::all_candidates(prog);
    let confirmed: FxSet<(u32, u32)> = cands
        .iter()
        .map(|c| (c.function, c.ip))
        .filter(|k| reads.contains_key(k))
        .collect();
    let reads_path = path_str(&data_dir().join("reads.toml"));
    let known = parse_table(&read_text(&reads_path)?)
        .map_err(|e| RecompileError(format!("{reads_path}: {e}")))?;
    let (save, game) = (reads_ints(&known, "save"), reads_ints(&known, "game"));
    let departure = reads_ints(&known, "departure");
    let ovr: Overrides = overrides::load(&overrides_path())?;
    // jgl.dll's hand-written functions keep what its callers read of them too
    // (module.rs); their names are no exe function's (overrides::check_unique).
    let jgl_path = crate::module::JGL.overrides();
    let jgl_ovr: Overrides = if std::path::Path::new(&jgl_path).exists() {
        overrides::load(&jgl_path)?
    } else {
        Overrides::default()
    };
    // The module whose code has `va`.
    let prog_of = |va: u32| progs.iter().find(|p| p.img.contains(va as u64));
    let function = |va: u32| prog_of(va).and_then(|p| p.functions.get(&va));
    let noreturn: FxSet<u32> = ovr
        .values()
        .chain(jgl_ovr.values())
        .filter(|ov| ov.noreturn)
        .map(|ov| ov.entry)
        .collect();
    let by_name: FxMap<&str, u32> = ovr
        .values()
        .map(|ov| (ov.name.as_str(), ov.entry))
        .collect();
    let restore_names: Vec<&str> = known
        .get("restore")
        .and_then(toml::Value::as_array)
        .map(|a| a.iter().filter_map(toml::Value::as_str).collect())
        .unwrap_or_default();
    let mut unknown: Vec<&str> = restore_names
        .iter()
        .copied()
        .filter(|n| !by_name.contains_key(n))
        .collect();
    unknown.sort();
    unknown.dedup();
    if !unknown.is_empty() {
        bail!(
            "{reads_path}: restore names {}, which civ3/overrides.toml does not have",
            unknown.join(", ")
        );
    }
    let restore: FxSet<u32> = restore_names.iter().map(|n| by_name[n]).collect();

    let hand: FxMap<u32, &Override> = ovr
        .values()
        .chain(jgl_ovr.values())
        .filter(|ov| !ov.recompiled)
        .map(|ov| (ov.entry, ov))
        .collect();
    // Where each one's arguments end: those its ret pops, or those it addresses,
    // which a cdecl function's caller pops.
    let mut ends: FxMap<u32, i64> = FxMap::default();
    let mut depths: Vec<StackDepths> = progs.iter().map(StackDepths::new).collect();
    let depths_of = |va: u32| progs.iter().position(|p| p.img.contains(va as u64)).unwrap();
    let mut listed: Vec<u32> = hand
        .keys()
        .copied()
        .filter(|va| function(*va).is_some())
        .collect();
    listed.sort_unstable();
    for va in &listed {
        let f = function(*va).unwrap();
        let addressed = frame::arguments_end(f, &mut depths[depths_of(*va)]);
        if addressed.is_none() {
            eprintln!(
                "audit: {}'s depths cannot be followed: its frame's bytes are only those up to the end of the arguments its ret pops",
                hand[va].name
            );
        }
        ends.insert(
            *va,
            (4 + overrides::popped(f, &noreturn)?).max(addressed.unwrap_or(4)),
        );
    }

    let stack_class = |r: &Read| -> &'static str {
        if save.contains(&(r.ip as i64)) {
            return "save";
        }
        if departure.contains(&(r.ip as i64)) {
            return "departure";
        }
        if r.kinds.len() == 1 && r.kinds.contains("stale") {
            "stale"
        } else {
            "don't-care"
        }
    };
    // Only the reads that matter to the game: a don't-care read changes neither
    // its course nor a save, so what it reads need not be kept, and the rewrite
    // does not make a departure's read (docs/re/departures.md).
    let places: Vec<&(String, u64, i64, i64)> = reads
        .values()
        .filter(|r| !matches!(stack_class(r), "don't-care" | "departure"))
        .flat_map(|r| r.places.iter())
        .collect();
    let function_of = |w: u64| names.function_of(w);

    let replaced = |reader: u32, producer: u32| -> bool {
        // Whether a read is one that hand-written code took the place of: a native
        // function's read after its own call of the producer. The audit builds run
        // the original, so their runs and the static analysis see that read; a
        // native caller calls the producer with civ3::direct or civ3::call, takes
        // its result as C++ and reads nothing else of ecx and edx after the call
        // (docs/ARCHITECTURE.md, "Native functions"). A read of what a native
        // function's own caller left, on its entry, is still kept, and so is any
        // read in code of a lower level, which may read c.ecx or c.edx after a
        // call (the C runtime's 64-bit results).
        hand.get(&reader).is_some_and(|ov| ov.level == "native")
            && function(reader).is_some_and(|f| f.calls.contains(&producer))
    };
    let restored = |r: &RegRead| -> bool {
        r.kind == "left"
            && r.writers.iter().all(|w| {
                w & HOST == 0 && names.function_of(*w).is_some_and(|f| restore.contains(&f))
            })
    };
    let reserves = |r: &RegRead| r.push && overwritten(names.prog(r.ip as u64), r.ip);

    let static_regs: Vec<StaticRead> = progs
        .iter()
        .flat_map(|p| static_register_reads(p, &names, &game, &noreturn, &restore))
        .collect();

    let call = |w: u64| -> String {
        let site = w & !HOST;
        format!(
            "{}the call of {} at {}",
            if w & HOST != 0 { "host code, " } else { "" },
            names.call_target(site),
            names.where_(site)
        )
    };
    let writer = |w: u64| {
        if w & HOST != 0 {
            call(w)
        } else {
            names.where_(w)
        }
    };

    let mut sorted_reads: Vec<(&(u32, u32), &Read)> = reads.iter().collect();
    sorted_reads.sort_by_key(|(k, _)| **k);
    let stack: Vec<Value> = sorted_reads
        .iter()
        .map(|(_, r)| {
            let written: BTreeSet<String> = r.writers.iter().map(|w| writer(*w)).collect();
            let died: BTreeSet<String> = r.deaths.iter().map(|d| names.where_(*d)).collect();
            map! {
                "function" => r.function, "name" => names.name(r.function), "ip" => r.ip, "at" => names.where_(r.ip as u64),
                "kinds" => r.kinds.iter().cloned().collect::<Vec<_>>(), "offsets" => r.offsets.iter().copied().collect::<Vec<_>>(),
                "sizes" => r.sizes.iter().copied().collect::<Vec<_>>(), "written" => written.into_iter().collect::<Vec<_>>(),
                "died" => died.into_iter().collect::<Vec<_>>(), "static" => confirmed.contains(&(r.function, r.ip)),
                "class" => stack_class(r), "counts" => counts_value(&r.counts),
            }
        })
        .collect();
    let register_rows: Vec<Value> = regs
        .values()
        .map(|r| {
            let left: BTreeSet<String> = r.writers.iter().map(|w| if r.kind == "through" || w & HOST != 0 { call(*w) } else { names.where_(*w) }).collect();
            map! {
                "function" => r.function, "name" => names.name(r.function), "ip" => r.ip, "at" => names.where_(r.ip as u64),
                "push" => r.push, "kind" => r.kind.as_str(), "parts" => registers::names(r.parts), "left" => left.into_iter().collect::<Vec<_>>(),
                "class" => register_class(r, &game, restored(r), reserves(r)), "counts" => counts_value(&r.counts),
            }
        })
        .collect();
    let static_rows: Vec<Value> = static_regs
        .iter()
        .map(|x| {
            map! {
                "function" => x.function, "at" => x.at.as_str(), "ip" => x.ip, "how" => x.how.name(), "parts" => registers::names(x.parts),
                "producers" => x.producers.clone(), "left_by" => x.left_by.clone(), "class" => x.class.as_str(),
            }
        })
        .collect();
    let keeps: Value = Value::Map(
        frame_keeps(&places, function_of, &ends)
            .iter()
            .map(|(f, ranges)| (hand[f].name.clone(), ranges_value(ranges)))
            .collect::<BTreeMap<_, _>>()
            .into_iter()
            .collect(),
    );
    let recompiled_keeps = {
        // The same of the recompiled functions, by entry: the tester
        // compares those bytes of a recompiled callee's frame, not all of it
        // (tools/tester/README.md). Only those whose frames the runs read
        // are listed.
        let mut writers: BTreeSet<u32> = BTreeSet::new();
        for (kind, w, _, _) in places.iter().map(|p| (&p.0, p.1, p.2, p.3)) {
            if kind == "dead" && w != 0 && w != NEVER && w & HOST == 0 {
                if let Some(f) = names.function_of(w) {
                    if !hand.contains_key(&f) && function(f).is_some() {
                        writers.insert(f);
                    }
                }
            }
        }
        let mut others: FxMap<u32, i64> = FxMap::default();
        for va in writers {
            let f = function(va).unwrap();
            let addressed = frame::arguments_end(f, &mut depths[depths_of(va)]);
            others.insert(
                va,
                (4 + overrides::popped(f, &noreturn)?).max(addressed.unwrap_or(4)),
            );
        }
        Value::Map(
            frame_keeps(&places, function_of, &others)
                .iter()
                .map(|(f, ranges)| (format!("{f:08x}"), ranges_value(ranges)))
                .collect(),
        )
    };
    let register_keeps = {
        // The parts of ecx and edx that each hand-written function leaves and its
        // callers read (KEEP), statically or in the runs, but for the reads that
        // hand-written callers no longer make (replaced).
        let mut found: BTreeMap<String, u32> = BTreeMap::new();
        // Who can push what a function leaves: its direct callers, unless a tail
        // jump or a pointer (an indirect call) reaches it too, which this does not
        // follow.
        let mut callers: FxMap<u32, Vec<u32>> = FxMap::default();
        let mut tailed: FxSet<u32> = FxSet::default();
        for f in progs.iter().flat_map(|p| p.functions.values()) {
            for t in &f.calls {
                callers.entry(*t).or_default().push(f.entry);
            }
            for b in &f.blocks {
                if matches!(b.kind, Kind::Tail | Kind::Tailcc) {
                    tailed.extend(b.target);
                }
            }
        }
        let is_native = |g: u32| hand.get(&g).is_some_and(|ov| ov.level == "native");
        let only_native_callers = |f: u32| {
            function(f).is_some()
                && !tailed.contains(&f)
                && !prog_of(f).unwrap().code_pointers.contains(&f)
                && callers
                    .get(&f)
                    .is_some_and(|c| !c.is_empty() && c.iter().all(|g| is_native(*g)))
        };
        for x in &static_regs {
            if KEEP.contains(&x.class.as_str()) {
                for f in &x.producers {
                    if hand.contains_key(f) && !replaced(x.function, *f) {
                        *found.entry(hand[f].name.clone()).or_default() |= x.parts;
                    }
                }
            }
        }
        for (w, reg, reader, argument) in &stale {
            let f = if *w != NEVER && w & HOST == 0 {
                names.function_of(*w)
            } else {
                None
            };
            // Slots that hand-written code fills with values of its own: an
            // argument of a function that only native callers call (a bool pushed
            // as such, not `sete cl; push ecx` with what another callee left above
            // it), or a native function's local, which is a C++ local.
            if if *argument {
                only_native_callers(*reader)
            } else {
                is_native(*reader)
            } {
                continue;
            }
            if let Some(f) = f.filter(|f| hand.contains_key(f)) {
                let mut written = with_info(&names.prog(*w).decode(*w).unwrap().i, |info| {
                    info.used_registers()
                        .iter()
                        .filter(|u| matches!(u.access(), A::Write | A::ReadWrite))
                        .fold(0, |m, u| m | registers::mask(u.register()))
                });
                written &= registers::mask(PUSHED[*reg as usize]) & ECX_EDX;
                if written != 0 {
                    *found.entry(hand[&f].name.clone()).or_default() |= written;
                }
            }
        }
        for r in regs.values() {
            if KEEP.contains(&register_class(r, &game, restored(r), reserves(r))) {
                for w in &r.writers {
                    let mut f = if r.kind != "through" && w & HOST == 0 {
                        names.function_of(*w)
                    } else {
                        None
                    };
                    if r.kind == "through" {
                        let call = names.prog(*w).decode(*w).unwrap().i;
                        f = (call.op0_kind() == OK::NearBranch32)
                            .then(|| call.near_branch_target() as u32);
                    }
                    if let Some(f) = f.filter(|f| hand.contains_key(f)) {
                        if !replaced(r.function, f) {
                            *found.entry(hand[&f].name.clone()).or_default() |= r.parts;
                        }
                    }
                }
            }
        }
        Value::Map(
            found
                .iter()
                .map(|(n, p)| (n.clone(), Value::from(registers::names(*p))))
                .collect(),
        )
    };
    let mut hand_written: Vec<String> = ends.keys().map(|va| hand[va].name.clone()).collect();
    hand_written.sort();
    let static_list: Vec<Value> = cands
        .iter()
        .map(|c| {
            map! {
                "function" => c.function, "name" => names.name(c.function), "ip" => c.ip, "offset" => c.offset,
                "size" => c.size, "escapes" => c.escapes, "confirmed" => confirmed.contains(&(c.function, c.ip)),
            }
        })
        .collect();
    Ok(map! {
        "md5" => img.md5.as_str(),
        "sessions" => Value::List(sessions),
        "counted" => Value::Map(counted.iter().map(|(s, c)| (s.clone(), counts_value(c))).collect()),
        "stack" => Value::List(stack),
        "registers" => Value::List(register_rows),
        "static_registers" => Value::List(static_rows),
        "keeps" => keeps,
        "recompiled_keeps" => recompiled_keeps,
        "register_keeps" => register_keeps,
        "hand_written" => hand_written,
        "static" => Value::List(static_list),
        "unfollowed" => unfollowed,
        "exe_readers" => reads.keys().filter(|(f, _)| img.contains(*f as u64)).count(),
    })
}

fn offsets_text(offs: &[Value]) -> String {
    let shown: Vec<String> = offs.iter().take(4).map(|o| signed(o.int())).collect();
    shown.join(", ") + if offs.len() > 4 { ", ..." } else { "" }
}

pub fn total(counts: &Value) -> i64 {
    counts.entries().iter().map(|(_, v)| v.int()).sum()
}

/// `{n} {class}`, the most frequent class first.
pub fn classes_text(rows: &[Value]) -> String {
    let mut counts: Vec<(String, i64)> = Vec::new();
    for row in rows {
        let c = row["class"].str();
        match counts.iter_mut().find(|(n, _)| n == c) {
            Some(e) => e.1 += 1,
            None => counts.push((c.to_string(), 1)),
        }
    }
    counts.sort_by_key(|(c, n)| (-*n, c.clone()));
    counts
        .iter()
        .map(|(c, n)| format!("{n} {c}"))
        .collect::<Vec<_>>()
        .join(", ")
}

fn first_of(items: &[String], n: usize) -> String {
    let shown: Vec<&str> = items.iter().take(n).map(String::as_str).collect();
    shown.join("; ") + if items.len() > n { " ..." } else { "" }
}

pub fn markdown(r: &Value) -> String {
    let mut out: Vec<String> = vec![
        "<!-- Generated by `recomp audit` (tools/tester/crates/recomp/src/audit.rs) from the stack audit's runs".into(),
        "     (`golden audit`); docs/re/stack.md explains it. Do not edit. -->".into(),
        String::new(),
        "# Stack audit: the reading sites".into(),
        String::new(),
    ];
    let (stack, regs, statics) = (r["stack"].list(), r["registers"].list(), r["static"].list());
    let functions: FxSet<i64> = stack.iter().map(|s| s["function"].int()).collect();
    let mut counted: Vec<(&String, &Value)> =
        r["counted"].entries().iter().map(|(k, v)| (k, v)).collect();
    counted.sort_by_key(|(k, _)| k.as_str());
    let counted_text: Vec<String> = counted
        .iter()
        .map(|(s, c)| {
            let mut items: Vec<(&String, i64)> =
                c.entries().iter().map(|(k, v)| (k, v.int())).collect();
            items.sort();
            format!(
                "{s}: {}",
                items
                    .iter()
                    .map(|(k, v)| format!("{} {k}", commas(*v)))
                    .collect::<Vec<_>>()
                    .join(", ")
            )
        })
        .collect();
    let sessions = r["sessions"].strs();
    out.push(format!(
        "Sessions: {}. {} instructions in {} functions read dead stack, {} times; {} read ecx or edx that another function left, {} times. Counted apart: {}.",
        sessions.join(", "),
        stack.len(),
        functions.len(),
        commas(stack.iter().map(|s| total(&s["counts"])).sum()),
        regs.len(),
        commas(regs.iter().map(|s| total(&s["counts"])).sum()),
        counted_text.join("; ")
    ));
    out.extend([
        String::new(),
        "## Reads of dead stack".into(),
        String::new(),
        format!(
            "Offsets are from the entry esp of the reading function; *dead* bytes were freed since they were written, *stale* ones hold a push of a register that a returned function left. A read the static candidates have is marked ✓. Classes: {}.",
            classes_text(stack)
        ),
        String::new(),
        "| reader | offset | bytes | kind | written last by | died in | reads | sessions | static | class |".into(),
        "|---|---|---|---|---|---|---|---|---|---|".into(),
    ]);
    for s in stack {
        let sizes: Vec<String> = s["sizes"]
            .list()
            .iter()
            .map(|v| v.int().to_string())
            .collect();
        out.push(format!(
            "| `{}` | {} | {} | {} | {} | {} | {} | {} | {} | {} |",
            s["at"].str(),
            offsets_text(s["offsets"].list()),
            sizes.join(", "),
            s["kinds"].strs().join(", "),
            first_of(&s["written"].strs(), 3),
            first_of(&s["died"].strs(), 3),
            commas(total(&s["counts"])),
            s["counts"].entries().len(),
            if s["static"].bool() { "✓" } else { "" },
            s["class"].str()
        ));
    }
    out.extend([
        String::new(),
        "## ecx and edx that another function left".into(),
        String::new(),
        format!(
            "*left*: written by a function that has returned since; *through*: the reader's own, or its caller's, kept through a call that did not write it. Classes: {}.",
            classes_text(regs)
        ),
        String::new(),
        "| reader | parts | how | kind | left by | reads | sessions | class |".into(),
        "|---|---|---|---|---|---|---|---|".into(),
    ]);
    for s in regs {
        out.push(format!(
            "| `{}` | {} | {} | {} | {} | {} | {} | {} |",
            s["at"].str(),
            s["parts"].strs().join(" "),
            if s["push"].bool() { "push" } else { "use" },
            s["kind"].str(),
            first_of(&s["left"].strs(), 3),
            commas(total(&s["counts"])),
            s["counts"].entries().len(),
            s["class"].str()
        ));
    }
    let mut by_fn: OrdMap<String, Vec<&Value>> = OrdMap::new();
    for c in statics {
        by_fn
            .entry_or(
                format!("{} ({:08x})", c["name"].str(), c["function"].int()),
                Vec::new,
            )
            .push(c);
    }
    let n_conf = statics.iter().filter(|c| c["confirmed"].bool()).count();
    out.extend([
        String::new(),
        "## Static candidates".into(),
        String::new(),
        format!(
            "{} reads in {} functions of the exe (frame.rs), {n_conf} of them confirmed by the runs (**bold**), of the runs' {} readers in the exe; `*` marks a slot at or above an address the function takes. Each is the reading instruction and its offset. {} functions whose stack depths frame.rs cannot follow are left out.",
            statics.len(),
            by_fn.len(),
            r["exe_readers"].int(),
            r["unfollowed"].list().len()
        ),
        String::new(),
    ]);
    let mut functions: Vec<(&String, &Vec<&Value>)> = by_fn.iter().collect();
    functions.sort_by_key(|(_, cs)| cs[0]["function"].int());
    for (f, cs) in functions {
        let items: Vec<String> = cs
            .iter()
            .map(|c| {
                let item = format!(
                    "{:08x}{} {}",
                    c["ip"].int(),
                    if c["escapes"].bool() { "*" } else { "" },
                    signed(c["offset"].int())
                );
                if c["confirmed"].bool() {
                    format!("**{item}**")
                } else {
                    item
                }
            })
            .collect();
        out.push(format!("- {f}: {}", items.join(", ")));
    }
    let sr = r["static_registers"].list();
    out.extend([
        String::new(),
        "## ecx and edx that callers read (registers.rs)".into(),
        String::new(),
        format!(
            "The instructions that read, in the end, the ecx or edx that a function leaves its callers, known reads only. Classes: {}.",
            classes_text(sr)
        ),
        String::new(),
        "| reader | parts | how | left by | class |".into(),
        "|---|---|---|---|---|".into(),
    ]);
    for x in sr {
        let left = x["left_by"].strs();
        let shown: Vec<&str> = left.iter().take(3).map(String::as_str).collect();
        out.push(format!(
            "| `{}` | {} | {} | {}{} | {} |",
            x["at"].str(),
            x["parts"].strs().join(" "),
            x["how"].str(),
            shown.join(", "),
            if left.len() > 3 { " ..." } else { "" },
            x["class"].str()
        ));
    }
    let (fk, rk) = (&r["keeps"], &r["register_keeps"]);
    out.extend([
        String::new(),
        "## What the hand-written functions keep".into(),
        String::new(),
        "The bytes of each hand-written function's frames that the runs read after it returns, as offset from its entry esp and length, and the parts of ecx and edx that its callers read as results, by convention, pushed or in merges that change the game.".into(),
        String::new(),
        "| function | frame bytes | registers |".into(),
        "|---|---|---|".into(),
    ]);
    let mut all_names: BTreeSet<&String> = fk.entries().iter().map(|(n, _)| n).collect();
    all_names.extend(rk.entries().iter().map(|(n, _)| n));
    for name in all_names {
        let ranges: Vec<String> = fk
            .get(name)
            .map(|v| v.list())
            .unwrap_or(&[])
            .iter()
            .map(|p| {
                let (o, n) = (p.list()[0].int(), p.list()[1].int());
                if n > 1 {
                    format!("{}..{}", signed(o), signed(o + n - 1))
                } else {
                    signed(o)
                }
            })
            .collect();
        let regs_text = rk.get(name).map_or(String::new(), |v| v.strs().join(" "));
        out.push(format!("| {name} | {} | {regs_text} |", ranges.join(", ")));
    }
    out.push(String::new());
    out.join("\n")
}

/// What TOML writes of a list of pairs of numbers.
fn toml_ranges(v: &Value) -> String {
    let items: Vec<String> = v
        .list()
        .iter()
        .map(|p| format!("[{}, {}]", p.list()[0].int(), p.list()[1].int()))
        .collect();
    format!("[{}]", items.join(", "))
}

/// What each hand-written function keeps of the original's frame and scratch
/// registers (docs/re/stack.md), as `hand-written`: the bytes of its frames that
/// the stack audit's runs read after it returns, but for don't-care reads, as
/// [offset from its entry esp, length], and the parts of ecx and edx that its
/// callers read as results, by convention, pushed to a slot a run reads, or in
/// merges that change the game. Then, as `recompiled`, the bytes of the recompiled
/// functions' frames that the runs read, by entry: those of a function not listed
/// are read nowhere. With the game the runs played and the definitions of the
/// sessions whose logs `logs` holds, as the repository has them now (kept.rs).
pub fn kept_toml(r: &Value, logs: &str) -> Res<String> {
    let empty = Value::List(Vec::new());
    let mut k = kept::Kept { game: r["md5"].str().to_owned(), ..kept::Kept::default() };
    // Every hand-written function, so that one missing is one the runs predate.
    for name in r["hand_written"].list() {
        let name = name.str();
        let frame = r["keeps"].get(name).unwrap_or(&empty);
        let regs = r["register_keeps"].get(name).unwrap_or(&empty);
        let parts: Vec<String> = regs.strs().iter().map(|p| format!("\"{p}\"")).collect();
        k.hand_written.insert(name.to_owned(), format!("{{ frame = {}, registers = [{}] }}", toml_ranges(frame), parts.join(", ")));
    }
    for (a, ranges) in r["recompiled_keeps"].entries() {
        k.recompiled.insert(a.clone(), toml_ranges(ranges));
    }
    // A log of a session that the audit no longer has is of no definition today.
    let today = kept::definitions(&repo_root())?;
    for path in tsv_files(logs) {
        let session = stem(&path).to_string();
        if let Some(d) = today.get(&session) {
            k.sessions.insert(session, d.clone());
        }
    }
    Ok(k.text())
}

/// `recomp audit`.
pub fn main(argv: &[String]) -> i32 {
    let mut args = Args::parse(argv, &["--markdown", "--out", "--kept"], &[], &[]);
    let (exe, logs) = (args.positional(0, "exe"), args.positional(1, "logs"));
    args.finish(2);
    let run = || -> Res<()> {
        let r = report(&exe, &logs)?;
        println!(
            "{} instructions read dead stack, {} read ecx or edx another function left; {} static candidates, {} confirmed",
            r["stack"].list().len(),
            r["registers"].list().len(),
            r["static"].list().len(),
            r["static"]
                .list()
                .iter()
                .filter(|c| c["confirmed"].bool())
                .count()
        );
        if let Some(path) = args.value("--markdown") {
            std::fs::write(&path, markdown(&r)).map_err(|e| os_error(&e, &path))?;
        }
        if let Some(path) = args.value("--out") {
            write_value(&path, &r)?;
        }
        if let Some(path) = args.value("--kept") {
            std::fs::write(&path, kept_toml(&r, &logs)?).map_err(|e| os_error(&e, &path))?;
        }
        Ok(())
    };
    match run() {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}
