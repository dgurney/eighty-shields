//! Writes the generated C++ for one module.

use crate::bail;
use crate::cfg::{Kind, Program};
use crate::lift::{
    FunctionLifter, Liveness, entry_flags_read, flag_call_sites, flag_names, liveness,
};
use crate::overrides::{self, Override, Overrides};
use crate::pe::Import;
use crate::registers;
use crate::stack::StackDepths;
use crate::util::{FxMap, FxSet, RecompileError, Res, basename, data_dir, path_str, read_text, signed};
use rayon::prelude::*;
use std::cmp::Reverse;
use std::collections::BinaryHeap;
use std::path::Path;

/// What the lifter asks of the module.
pub struct ModuleInfo {
    pub prefix: String,
    /// Entry -> C++ name of the functions overrides.rs names: the hand-written
    /// ones and the recompiled ones that those call.
    pub names: FxMap<u32, String>,
    /// Whether calls name every function by its address (callee), as the game
    /// build's do: a name that overrides.rs gives then changes only the code of
    /// the function it names.
    pub by_address: bool,
    pub hand_written: FxSet<u32>,
    /// The stack audit's hooks (rc/audit.h, docs/ARCHITECTURE.md), and the heap
    /// audit's: entry -> the HeapRole of a heap function, or "wrapper" for one
    /// that only calls them.
    pub audit: bool,
    pub heap: FxMap<u32, &'static str>,
    /// Entry -> its counter in the coverage build (rc/coverage.h), the index of
    /// its entry in the module's function table.
    pub coverage: Option<FxMap<u32, usize>>,
    /// The shadow check's stores of bytes copied from stack that nothing set
    /// (dead_copies), which tell it what they stored: the bytes of the store
    /// from an offset, a size of 0 for all of it.
    pub dead_copies: FxMap<u32, (u32, u32)>,
    import_index: FxMap<u32, usize>,
}

impl ModuleInfo {
    pub fn new(prog: &Program, prefix: &str, names: FxMap<u32, String>) -> ModuleInfo {
        let import_index = prog
            .img
            .imports
            .iter()
            .enumerate()
            .map(|(k, imp)| (imp.iat, k))
            .collect();
        ModuleInfo {
            prefix: prefix.to_string(),
            names,
            by_address: false,
            hand_written: FxSet::default(),
            audit: false,
            heap: FxMap::default(),
            coverage: None,
            dead_copies: FxMap::default(),
            import_index,
        }
    }

    pub fn fname(&self, va: u32) -> String {
        match self.names.get(&va) {
            Some(n) if !n.is_empty() => n.clone(),
            _ => format!("{}_{va:08x}", self.prefix),
        }
    }

    /// What a direct call or tail jump to `va` calls.
    pub fn callee(&self, va: u32) -> String {
        if self.by_address {
            format!("{}_{va:08x}", self.prefix)
        } else {
            self.fname(va)
        }
    }

    /// The statement that counts a call of the function at `va`, if calls are counted.
    pub fn coverage_hit(&self, va: u32) -> Option<String> {
        let table = self.coverage.as_ref().filter(|t| !t.is_empty())?;
        Some(format!(
            "    rc::coverage::hit({}_coverage[{}]);",
            self.prefix, table[&va]
        ))
    }

    pub fn import_call(&self, imp: &Import) -> String {
        format!(
            "{}_imports[{}](c)",
            self.prefix, self.import_index[&imp.iat]
        )
    }
}

pub fn cstr(s: &str) -> String {
    format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\""))
}

/// A function's analysis at the flags known before any were passed: what a
/// visit of it in the fixed point takes while those it depends on are as then.
struct FlagVisit {
    live: Liveness,
    entry: u8,
    sites: Vec<(u32, Option<u32>)>,
    /// The functions whose flags on entry the answers would depend on.
    asks: Vec<u32>,
}

fn visit(prog: &Program, va: u32) -> FlagVisit {
    let f = &prog.functions[&va];
    let live = liveness(prog, f, false);
    let entry = entry_flags_read(prog, f, &live);
    let sites = flag_call_sites(prog, f, &live);
    let mut asks = Vec::new();
    for ins in f.insns() {
        let i = &ins.i;
        match i.flow_control() {
            iced_x86::FlowControl::Call | iced_x86::FlowControl::IndirectCall
                if i.op0_kind() == iced_x86::OpKind::NearBranch32 =>
            {
                asks.push(i.near_branch_target() as u32);
            }
            iced_x86::FlowControl::UnconditionalBranch
            | iced_x86::FlowControl::ConditionalBranch => {
                asks.push(i.near_branch_target() as u32);
            }
            _ => {}
        }
    }
    FlagVisit {
        live,
        entry,
        sites,
        asks,
    }
}

/// Flags assumed dead across calls, except in hand-written CRT code that passes
/// results in EFLAGS. Returns a function's final flag liveness.
///
/// - Functions that read flags on entry (MSVC's __chkesp tests ZF from the
///   caller's `cmp esi, esp`; the CRT's math dispatchers test the ZF that
///   _fload_withFB returned) get them from c.rflags, where direct callers and
///   tail jumps publish them.
/// - A direct call followed by a flag read marks the callee (and anything it
///   tail-calls) as flag-returning: its returns publish the flags in c.rflags,
///   so its rets read all flags. After an indirect call that is a recompiler
///   error, like flags read on entry by a function that is also reached
///   indirectly: neither can be passed.
///
/// Both properties feed each other's liveness, so they are computed to a fixed
/// point, lowest address first. Nearly every function's first visit sees the
/// flags as nobody has passed them yet, so those are made on all threads, and
/// the fixed point takes each one that is still good when its turn comes.
pub fn analyze_flags(prog: &mut Program) -> Res<FxMap<u32, Liveness>> {
    let mut users: FxMap<u32, Vec<u32>> = FxMap::default(); // direct callers and tail-jump sources
    for f in prog.functions.values() {
        for t in &f.calls {
            users.entry(*t).or_default().push(f.entry);
        }
        for b in &f.blocks {
            if b.tails() {
                users.entry(b.target.unwrap()).or_default().push(f.entry);
            }
        }
    }
    let entries = prog.sorted_entries();
    let mut first: FxMap<u32, FlagVisit> =
        if prog.flag_entry_funcs.is_empty() && prog.flag_return_funcs.is_empty() {
            let this = &*prog;
            entries
                .par_iter()
                .map(|va| (*va, visit(this, *va)))
                .collect()
        } else {
            FxMap::default()
        };
    let mut dirty: FxSet<u32> = entries.iter().copied().collect();
    let mut queue: BinaryHeap<Reverse<u32>> = entries.iter().map(|va| Reverse(*va)).collect();
    let mut result: FxMap<u32, Liveness> = FxMap::default();
    while let Some(Reverse(va)) = queue.pop() {
        dirty.remove(&va);
        let reusable = first.remove(&va).filter(|v| {
            !prog.flag_return_funcs.contains(&va)
                && (prog.flag_entry_funcs.is_empty()
                    || !v.asks.iter().any(|t| prog.flag_entry_funcs.contains_key(t)))
        });
        let v = reusable.unwrap_or_else(|| visit(prog, va));
        let mark = |queue: &mut BinaryHeap<Reverse<u32>>, dirty: &mut FxSet<u32>, f: u32| {
            if dirty.insert(f) {
                queue.push(Reverse(f));
            }
        };
        if v.entry != 0 && prog.flag_entry_funcs.get(&va) != Some(&v.entry) {
            prog.flag_entry_funcs.insert(va, v.entry);
            if let Some(us) = users.get(&va) {
                for u in us {
                    mark(&mut queue, &mut dirty, *u);
                }
            }
        }
        for (site, target) in &v.sites {
            if prog.flag_call_sites.contains(site) {
                continue;
            }
            let Some(target) = target else {
                bail!(
                    "{va:08x}: {site:08x}: flags read after an indirect call, which cannot return them"
                );
            };
            if !prog.functions.contains_key(target) {
                continue; // a call outside the code, which traps (lift::op_call warns)
            }
            prog.flag_call_sites.insert(*site);
            let mut work = vec![*target];
            while let Some(f) = work.pop() {
                if !prog.flag_return_funcs.insert(f) {
                    continue;
                }
                mark(&mut queue, &mut dirty, f);
                if let Some(func) = prog.functions.get(&f) {
                    work.extend(
                        func.blocks
                            .iter()
                            .filter(|b| b.tails())
                            .map(|b| b.target.unwrap()),
                    );
                }
            }
        }
        result.insert(va, v.live);
    }
    // Only direct calls and tail jumps can pass flags in.
    let mut indirect: FxSet<u32> = prog.code_pointers.clone();
    indirect.extend(prog.img.export_addresses());
    indirect.insert(prog.img.entry);
    for f in prog.functions.values() {
        for b in &f.blocks {
            if b.kind == Kind::Jmpi {
                if let Some(sw) = &b.switch {
                    indirect.extend(sw.iter().copied().filter(|t| prog.is_boundary(*t)));
                }
            }
        }
    }
    let mut passed: Vec<(u32, u8)> = prog
        .flag_entry_funcs
        .iter()
        .map(|(k, v)| (*k, *v))
        .collect();
    passed.sort_unstable();
    for (va, live) in passed {
        if indirect.contains(&va) {
            bail!(
                "{va:08x} reads {} on entry but is also reached indirectly, where the flags cannot be passed",
                flag_names(live).join(", ")
            );
        }
    }
    Ok(result)
}

/// Finds the returns of called functions that pop another return address than
/// the one their caller's call pushed (jgl's CRT `exp` helper pops its own for
/// huge arguments, so it returns to its caller's caller). Each one becomes
/// rc::return_far, which returns from the running call whose return address it
/// pops; those calls run through rc::run_resumable. A return below the
/// function's own slot pops an address the function pushed, and traps. A ret
/// also reached with the function's own slot on top runs in a frame of its own,
/// so that it can tell the two apart and return normally.
///
/// Runs after analyze_flags: a call left this way does not publish the flags its
/// own returns would.
pub fn analyze_returns(prog: &mut Program, warnings: &mut Vec<String>) -> Res<()> {
    let mut far_rets: Vec<(u32, u32)> = Vec::new();
    let mut return_frames: FxSet<u32> = FxSet::default();
    let result = find_far_returns(prog, warnings, &mut far_rets, &mut return_frames);
    prog.far_rets.extend(far_rets);
    prog.return_frames.extend(return_frames);
    result
}

fn find_far_returns(
    prog: &Program,
    warnings: &mut Vec<String>,
    far_rets: &mut Vec<(u32, u32)>,
    return_frames: &mut FxSet<u32>,
) -> Res<()> {
    let mut depths = StackDepths::new(prog);
    let mut callers: FxMap<u32, FxSet<u32>> = FxMap::default();
    let mut jumpers: FxMap<u32, FxSet<u32>> = FxMap::default(); // tail-jump sources
    for f in prog.functions.values() {
        for t in &f.calls {
            callers.entry(*t).or_default().insert(f.entry);
        }
        for b in &f.blocks {
            if b.tails() {
                jumpers
                    .entry(b.target.unwrap())
                    .or_default()
                    .insert(f.entry);
            }
        }
    }
    // Not calls outside the code, which trap.
    let mut called: Vec<u32> = callers
        .keys()
        .copied()
        .filter(|va| prog.functions.contains_key(va))
        .collect();
    called.sort_unstable();
    for va in called {
        let (rets, _) = depths.walk(&prog.functions[&va]);
        let mut rets: Vec<_> = rets.iter().collect();
        rets.sort_by_key(|(ip, _)| **ip);
        for (ip, ds) in rets {
            let far: Vec<i64> = ds.iter().flatten().copied().filter(|d| *d != 0).collect();
            if far.is_empty() {
                continue;
            }
            far_rets.push((va, *ip));
            // An unknown depth is taken to be ordinary.
            if ds.contains(&Some(0)) || ds.contains(&None) {
                return_frames.insert(va);
            }
            for d in far {
                if d < 0 {
                    warnings.push(format!("{va:08x}: {ip:08x}: ret with esp {} pops an address the function pushed (traps)", signed(d)));
                    continue;
                }
                // The calls that can own the slot d bytes above the entry esp:
                // a caller's return address lies at least 4 bytes above its
                // callee's, a tail-jump source's at least at its target's.
                let mut frames: FxSet<u32> = FxSet::default();
                let mut work = vec![(va, d)];
                let mut seen = FxSet::default();
                while let Some((f, left)) = work.pop() {
                    if !seen.insert((f, left)) {
                        continue;
                    }
                    for (users, cost) in [(callers.get(&f), 4), (jumpers.get(&f), 0)] {
                        if left >= cost {
                            for u in users.into_iter().flatten() {
                                frames.insert(*u);
                                work.push((*u, left - cost));
                            }
                        }
                    }
                }
                return_frames.extend(frames.iter().copied());
                let flagged = frames
                    .iter()
                    .filter(|u| prog.flag_return_funcs.contains(u))
                    .min();
                if let Some(flagged) = flagged {
                    if !prog.flag_return_funcs.contains(&va) {
                        bail!(
                            "{va:08x}: {ip:08x}: ret with esp {} can return from {flagged:08x}, whose callers read flags it returns",
                            signed(d)
                        );
                    }
                }
            }
        }
    }
    Ok(())
}

/// The heap audit's functions of the exe by their names in civ3/overrides.toml:
/// those that hand out and take back blocks or copy them, by their roles
/// data/dead-copies.toml's stores: the instructions of the exe that store
/// bytes copied from stack that nothing set, which the shadow check's runs
/// note (rc::shadow_dead_copy), as hand-written code notes its own
/// (civ3::dead_stack_copied). An entry is the instruction's address, all of
/// whose store is such bytes, or [address, offset, size] for those of it.
pub fn dead_copies() -> Res<FxMap<u32, (u32, u32)>> {
    dead_copies_from(&data_dir().join("dead-copies.toml"))
}

pub fn dead_copies_from(path: &Path) -> Res<FxMap<u32, (u32, u32)>> {
    let path = path_str(path);
    let table = overrides::parse_table(&read_text(&path)?).map_err(|e| RecompileError(format!("{path}: {e}")))?;
    let Some(stores) = table.get("stores").and_then(toml::Value::as_array) else {
        bail!("{path}: no stores");
    };
    let bad = |v: &toml::Value| RecompileError(format!("{path}: {v:?} is no store"));
    stores
        .iter()
        .map(|v| {
            if let Some(a) = v.as_integer() {
                return Ok((a as u32, (0, 0)));
            }
            match v.as_array().map(|p| p.iter().map(toml::Value::as_integer).collect::<Option<Vec<i64>>>()) {
                Some(Some(p)) if p.len() == 3 && p[2] > 0 => Ok((p[0] as u32, (p[1] as u32, p[2] as u32))),
                _ => Err(bad(v)),
            }
        })
        .collect()
}

/// (rc::audit::HeapRole), and those that only call them, which the audit passes
/// over to find who allocated a block.
pub fn heap_functions(path: &str) -> Res<FxMap<u32, &'static str>> {
    let mut out = FxMap::default();
    for ov in overrides::load(path)?.values() {
        let role = match ov.name.as_str() {
            "_heap_alloc" => "alloc",
            "calloc" => "calloc",
            "realloc" => "realloc",
            "free" => "free",
            "memcpy" | "memmove" => "copy",
            "operator_new" | "operator_delete" | "malloc" | "_nh_malloc" | "_msize"
            | "arena_new" => "wrapper",
            // jgl.dll's debug C runtime: its blocks are _heap_alloc_dbg's and
            // _free_dbg's, which every other allocator and free of it calls
            // (_calloc_dbg through _malloc_dbg, and zeroes the block itself).
            "crt_heap_alloc_dbg" => "debug_alloc",
            "crt_free_dbg" => "debug_free",
            "crt_realloc_dbg" => "realloc",
            "crt_memcpy" => "copy",
            "crt_operator_new" | "crt_operator_delete" | "crt_malloc" | "crt_free"
            | "crt_nh_malloc" | "crt_nh_malloc_dbg" | "crt_malloc_dbg" | "crt_calloc"
            | "crt_calloc_dbg" | "crt_msize_dbg" => "wrapper",
            _ => continue,
        };
        out.insert(ov.entry, role);
    }
    let mut roles: Vec<&str> = out.values().copied().collect();
    roles.sort_unstable();
    roles.dedup();
    // The exe's C runtime, or jgl.dll's debug one.
    let whole: [&[&str]; 2] = [
        &["alloc", "calloc", "copy", "free", "realloc", "wrapper"],
        &["copy", "debug_alloc", "debug_free", "realloc", "wrapper"],
    ];
    if !whole.contains(&roles.as_slice()) {
        bail!("{path}: the heap audit's functions are not all there");
    }
    Ok(out)
}

/// The table of the hand-written functions' originals (emit_module's
/// `originals`): each one's name, entry, original, where its result is, the parts
/// of eax, ecx and edx it keeps (registers::parse's bits), the bytes of its
/// frame that later code reads, at offsets from its entry esp, and the bytes of
/// its stack arguments where no caller reads them after it returns (dead_args), and
/// whether it is a C runtime function on the platform's (`platform = true`).
fn write_originals(out: &mut String, prefix: &str, ovs: &[&Override]) -> Res<()> {
    for ov in ovs {
        out.push_str(&format!("void {prefix}_orig_{}(rc::Cpu& c);\n", ov.name));
    }
    out.push('\n');
    for (k, ov) in ovs.iter().enumerate() {
        let frame: Vec<String> = ov
            .keeps_frame
            .iter()
            .map(|(off, n)| format!("{{0x{:x}u, {n}u}}", *off as u64 & 0xFFFFFFFF))
            .collect();
        let frame = if frame.is_empty() {
            "{0u, 0u}".to_string()
        } else {
            frame.join(", ")
        };
        out.push_str(&format!(
            "static const rc::MemRange {prefix}_kept_{k}[] = {{{frame}}};\n"
        ));
    }
    out.push_str(&format!(
        "\nextern const rc::ShadowDesc {prefix}_originals[] = {{\n"
    ));
    if ovs.is_empty() {
        // A module with no hand-written function yet: an array has an element.
        out.push_str("    {nullptr, 0u, nullptr, rc::ShadowReturns::none, 0u, nullptr, 0u, 0u, false},\n");
    }
    for (k, ov) in ovs.iter().enumerate() {
        let regs = registers::parse(&ov.keeps_registers).map_err(RecompileError)?;
        let returns = match ov.returns.as_str() {
            "none" => "none",
            "al" => "al",
            "ax" => "ax",
            "edx:eax" => "edx_eax",
            "st0" => "st0",
            _ => "eax",
        };
        let dead_args = if ov.dead_args { 4 * overrides::stack_args(&ov.args) } else { 0 };
        out.push_str(&format!(
            "    {{{}, 0x{:08x}u, {prefix}_orig_{}, rc::ShadowReturns::{returns}, 0x{regs:x}u, {prefix}_kept_{k}, {}u, {dead_args}u, {}}},\n",
            cstr(&ov.name),
            ov.entry,
            ov.name,
            ov.keeps_frame.len(),
            ov.platform
        ));
    }
    out.push_str("};\n");
    out.push_str(&format!(
        "extern const uint32_t {prefix}_original_count = {}u;\n\n",
        ovs.len()
    ));
    Ok(())
}

/// The names of all the module's hand-written functions, shadowed or not, which
/// the ranges record writes as the set its session was recorded against
/// (civ3/state/value_hash.cpp, `stamp` lines).
fn write_hand_written(out: &mut String, prefix: &str, names: &[&str]) {
    out.push_str(&format!("extern const char* const {prefix}_hand_written[] = {{\n"));
    if names.is_empty() {
        out.push_str("    nullptr,\n");
    }
    for name in names {
        out.push_str(&format!("    {},\n", cstr(name)));
    }
    out.push_str("};\n");
    out.push_str(&format!("extern const uint32_t {prefix}_hand_written_count = {}u;\n\n", names.len()));
}

#[derive(Clone, Debug, Default)]
pub struct EmitOptions<'a> {
    pub overrides: Option<&'a Overrides>,
    pub insns_per_file: Option<usize>,
    pub audit: bool,
    pub coverage: bool,
    pub dropped: FxSet<u32>,
    pub traps: FxSet<u32>,
    pub unhashed: Vec<(i64, i64)>,
    pub heap: Option<FxMap<u32, &'static str>>,
    pub originals: bool,
    /// With `originals`, the stores that ModuleInfo::dead_copies names.
    pub dead_copies: FxMap<u32, (u32, u32)>,
    /// Also what a build without the overrides needs: the originals of what they
    /// replace, and its own module.
    pub without_too: bool,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Stats {
    pub functions: usize,
    pub insns: usize,
    pub overrides: usize,
    pub files: usize,
    pub warnings: usize,
}

fn write(path: &Path, text: &str) -> Res<()> {
    std::fs::write(path, text).map_err(|e| RecompileError(format!("{}: {e}", path.display())))
}

/// Overridden functions (overrides.rs) get a declaration and a dispatch entry,
/// but no body: the hand-written code defines them. The recompiled functions that
/// overrides.rs names keep theirs, under that name. The functions of `dropped`
/// (the dropped libraries', libraries.rs) get nothing, those of `traps` (their
/// entries that nothing reaches) a body that traps, and `unhashed` ([address,
/// size]) are the ranges the module descriptor lists for the state hash to leave
/// out. `audit` adds the stack audit's hooks, and the heap audit's to the
/// functions of `heap` (entry -> role, heap_functions), and `coverage` a counter
/// of each function's calls (rc/coverage.h). With `originals` each hand-written
/// function's original is recompiled too, as `<prefix>_orig_<name>`, which calls
/// what the original calls (the hand-written functions among it), and the module
/// has a table of them for the shadow check (civ3/state/shadow.cpp).
///
/// The functions that a build with the overrides and one without have alike go in
/// `<prefix>_part_NNN.cpp`, whose text doesn't depend on which build it is for, so
/// that the two can share their objects. What only one of them has goes apart:
/// `<prefix>_with.cpp` and `<prefix>_module.cpp` for the first, and with
/// `without_too` `<prefix>_without_NNN.cpp` and `<prefix>_without_module.cpp` for
/// the other, where a replaced or dropped function is the original under its
/// address's name. `<prefix>_sources.cmake` lists the three sets.
pub fn emit_module(
    prog: &mut Program,
    prefix: &str,
    out_dir: &str,
    mut opts: EmitOptions,
) -> Res<Stats> {
    let out = Path::new(out_dir);
    std::fs::create_dir_all(out).map_err(|e| RecompileError(format!("{out_dir}: {e}")))?;
    let no_overrides = Overrides::new();
    let overrides = opts.overrides.unwrap_or(&no_overrides);
    let insns_per_file = opts.insns_per_file.unwrap_or(12000);
    let hand_written: FxSet<u32> = overrides
        .values()
        .filter(|ov| !ov.recompiled)
        .map(|ov| ov.entry)
        .collect();
    if opts.originals {
        // Inlined helpers are unreachable from the rewrite, but its shadow's
        // original still calls them (#352), as it does what it calls of a
        // dropped library that only hand-written code reached (jgl.dll's C
        // runtime's helpers: libraries.rs, dropped()). Keep those bodies and
        // the dropped callees/code addresses they need. Ordinary builds keep
        // their traps. The originals of a dropped library's own entries
        // (`dropped`, `platform`) are its work, which no shadow compares.
        let mut pending: Vec<u32> = Vec::new();
        for ov in overrides.values().filter(|ov| !ov.recompiled) {
            let Some(f) = prog.functions.get(&ov.entry) else { continue };
            let own = ov.dropped || ov.platform;
            pending.extend(
                crate::libraries::edges(f)
                    .into_iter()
                    .chain(crate::libraries::taken(f))
                    .filter(|va| opts.traps.contains(va) || (!own && opts.dropped.contains(va))),
            );
        }
        while let Some(va) = pending.pop() {
            let gone = opts.dropped.remove(&va);
            let trapped = opts.traps.remove(&va);
            if !gone && !trapped {
                continue;
            }
            let f = &prog.functions[&va];
            for callee in crate::libraries::edges(f).into_iter().chain(crate::libraries::taken(f)) {
                if opts.dropped.contains(&callee) || opts.traps.contains(&callee) {
                    pending.push(callee);
                }
            }
        }
    }
    let all_entries: Vec<u32> = prog.sorted_entries();
    let entries: Vec<u32> = all_entries
        .iter()
        .copied()
        .filter(|va| !opts.dropped.contains(va))
        .collect();
    let mut module = ModuleInfo::new(
        prog,
        prefix,
        overrides
            .values()
            .map(|ov| (ov.entry, format!("{prefix}_{}", ov.name)))
            .collect(),
    );
    module.hand_written = hand_written.clone();
    module.audit = opts.audit;
    module.coverage = opts
        .coverage
        .then(|| entries.iter().enumerate().map(|(k, va)| (*va, k)).collect());
    if opts.audit {
        module.heap = opts.heap.clone().unwrap_or_default();
    }
    if opts.originals {
        module.dead_copies = opts.dead_copies.clone();
    }
    module.by_address = true;
    let hdr = format!("{prefix}_funcs.h");
    let import_count = prog.img.imports.len();
    let image_name = basename(&prog.img.path).to_string();

    // Every file includes the header and calls functions by their addresses
    // (ModuleInfo::callee), so that a function that overrides.rs names or
    // hand-writes changes only the part that holds it: there the address's name
    // is a thunk to the named function.
    let mut text = String::from(
        "// Generated by the recompiler. Do not edit.\n#pragma once\n#include \"rc/guest.h\"\n",
    );
    text.push_str(if opts.coverage {
        "#include \"rc/coverage.h\"\n\n"
    } else {
        "\n"
    });
    text.push_str(&format!(
        "extern rc::HostFn {prefix}_imports[{}];\n",
        import_count.max(1)
    ));
    if opts.coverage {
        text.push_str(&format!(
            "extern uint64_t {prefix}_coverage[{}];\n",
            entries.len()
        ));
    }
    text.push_str(&format!("extern const rc::ModuleDesc {prefix}_module;\n\n"));
    let declared = if opts.without_too {
        &all_entries
    } else {
        &entries
    };
    for va in declared {
        text.push_str(&format!("void {}(rc::Cpu& c);\n", module.callee(*va)));
    }
    write(&out.join(&hdr), &text)?;

    // The address's name for a named function, after its definition or
    // (hand-written) its declaration.
    let thunk = |va: u32| -> String {
        let (name, callee) = (module.fname(va), module.callee(va));
        if name == callee {
            return String::new();
        }
        let declaration = if hand_written.contains(&va) {
            format!("void {name}(rc::Cpu& c);\n")
        } else {
            String::new()
        };
        format!("{declaration}void {callee}(rc::Cpu& c) {{ {name}(c); }}\n")
    };

    // The originals the shadow check can run: those whose code calls or jumps
    // to nothing of the dropped libraries, which is not recompiled.
    let shadowed: FxSet<u32> = if opts.originals {
        entries
            .iter()
            .copied()
            .filter(|va| hand_written.contains(va))
            .filter(|va| {
                let f = &prog.functions[va];
                !f.calls.iter().any(|t| opts.dropped.contains(t))
                    && !f
                        .blocks
                        .iter()
                        .any(|b| b.tails() && opts.dropped.contains(&b.target.unwrap()))
            })
            .collect()
    } else {
        FxSet::default()
    };
    let mut warnings: Vec<String> = prog.warnings.clone();
    for va in &entries {
        warnings.extend(
            prog.functions[va]
                .trap_reasons
                .iter()
                .map(|r| format!("{va:08x}: {r}")),
        );
    }
    let live = analyze_flags(prog)?;
    analyze_returns(prog, &mut warnings)?;
    overrides::check(prog, overrides)?;

    // A function's text comes from the analyses alone: all at once, and in order
    // from there on.
    let prog = &*prog;
    struct Texts {
        // In the part: what both builds have.
        shared: Option<String>,
        // What the build with the overrides adds: the shadow check's original.
        with: Option<String>,
        // The original, in a build without the overrides.
        original: Option<String>,
        warnings: Vec<String>,
    }
    let by_address = |va: u32| format!("{prefix}_{va:08x}");
    let is_shared =
        |va: &u32| !(hand_written.contains(va) || opts.traps.contains(va) || opts.dropped.contains(va));
    let lifted: Vec<Res<Texts>> = all_entries
        .par_iter()
        .map(|va| {
            let f = &prog.functions[va];
            let mut t = Texts {
                shared: None,
                with: None,
                original: None,
                warnings: Vec::new(),
            };
            if is_shared(va) {
                let mut fl = FunctionLifter::new(prog, &module, f, &live[va]);
                t.shared = Some(fl.lift(None)?);
                t.warnings = fl.warnings;
                return Ok(t);
            }
            if opts.without_too {
                let mut fl = FunctionLifter::new(prog, &module, f, &live[va]);
                t.original = Some(fl.lift(Some(&by_address(*va)))?);
            }
            if shadowed.contains(va) {
                let mut fl = FunctionLifter::new(prog, &module, f, &live[va]);
                let name = format!("{prefix}_orig_{}", overrides.get(va).unwrap().name);
                t.with = Some(fl.lift(Some(&name))?);
                t.warnings = fl.warnings;
            }
            Ok(t)
        })
        .collect();
    let mut stats = Stats {
        overrides: hand_written.len(),
        ..Stats::default()
    };
    let mut parts: Vec<(String, String)> = Vec::new();
    let mut with_text = format!(
        "// Generated by the recompiler from {image_name}. Do not edit.\n#include \"{hdr}\"\n\nusing namespace rc;\n\n"
    );
    let mut originals: Vec<(String, String)> = Vec::new();
    let (mut cur, mut cur_originals): (Vec<String>, Vec<String>) = (Vec::new(), Vec::new());
    let mut cur_n = 0usize;
    let mut part = 0usize;
    let mut flush = |cur: &mut Vec<String>, cur_originals: &mut Vec<String>, cur_n: &mut usize| {
        let file = |name: String, code: &mut Vec<String>| {
            let mut text = format!(
                "// Generated by the recompiler from {image_name}. Do not edit.\n#include \"{hdr}\"\n\nusing namespace rc;\n\n"
            );
            text.push_str(&code.join("\n"));
            code.clear();
            (name, text)
        };
        if !cur.is_empty() {
            parts.push(file(format!("{prefix}_part_{part:03}.cpp"), cur));
        }
        if !cur_originals.is_empty() {
            originals.push(file(
                format!("{prefix}_without_{part:03}.cpp"),
                cur_originals,
            ));
        }
        part += 1;
        *cur_n = 0;
    };
    // The parts are split by the instructions of every function, those that are
    // not in them too, so that which functions a part holds does not depend on
    // which are hand-written.
    for (va, result) in all_entries.iter().zip(lifted) {
        let texts = result?;
        let n: usize = prog.functions[va]
            .blocks
            .iter()
            .map(|b| b.insns.len())
            .sum();
        cur_n += n;
        warnings.extend(texts.warnings);
        if let Some(t) = texts.original {
            cur_originals.push(t);
        }
        if let Some(mut t) = texts.shared {
            t.push_str(&thunk(*va));
            cur.push(t);
            stats.insns += n;
            stats.functions += 1;
        } else if hand_written.contains(va) {
            if let Some(t) = texts.with {
                with_text.push_str(&t);
                with_text.push('\n');
            }
            with_text.push_str(&thunk(*va));
        } else if opts.traps.contains(va) {
            with_text.push_str(&format!(
                "void {}(rc::Cpu& c) {{\n    rc::trap(c, 0x{va:08x}u, \"an entry of a dropped library that nothing should reach\");\n}}\n{}",
                module.fname(*va),
                thunk(*va)
            ));
        }
        if cur_n >= insns_per_file {
            flush(&mut cur, &mut cur_originals, &mut cur_n);
        }
    }
    flush(&mut cur, &mut cur_originals, &mut cur_n);
    parts
        .par_iter()
        .chain(originals.par_iter())
        .try_for_each(|(name, text)| write(&out.join(name), text))?;
    let has_with = !hand_written.is_empty() || !opts.traps.is_empty();
    if has_with {
        write(&out.join(format!("{prefix}_with.cpp")), &with_text)?;
    }

    let img = &prog.img;
    let module_text = |entries: &[u32], without: bool| -> Res<String> {
        // What the table calls a function: in a build without the overrides, what
        // they replace is the original, under its address's name.
        let fname = |va: u32| {
            if without && !is_shared(&va) {
                by_address(va)
            } else {
                module.fname(va)
            }
        };
        let mut m = format!("// Generated by the recompiler. Do not edit.\n#include \"{hdr}\"\n\n");
        // The table holds the named functions themselves, which the hand-written
        // ones' coverage counters are found by (rc/coverage.h).
        let named: Vec<String> = entries
            .iter()
            .filter(|va| fname(**va) != module.callee(**va))
            .map(|va| fname(*va))
            .collect();
        for name in &named {
            m.push_str(&format!("void {name}(rc::Cpu& c);\n"));
        }
        if !named.is_empty() {
            m.push('\n');
        }
        m.push_str(&format!(
            "rc::HostFn {prefix}_imports[{}];\n\n",
            import_count.max(1)
        ));
        m.push_str("static const rc::FnEntry functions[] = {\n");
        for va in entries {
            m.push_str(&format!("    {{0x{va:08x}u, {}}},\n", fname(*va)));
        }
        m.push_str("};\n\n");
        m.push_str("static const rc::ImportDesc imports[] = {\n");
        for imp in &img.imports {
            m.push_str(&format!(
                "    {{{}, {}, 0x{:08x}u}},\n",
                cstr(&imp.dll),
                cstr(&imp.name),
                imp.iat
            ));
        }
        if img.imports.is_empty() {
            m.push_str("    {nullptr, nullptr, 0},\n");
        }
        m.push_str("};\n\n");
        m.push_str("static const rc::ExportDesc exports[] = {\n");
        let mut exports: Vec<&(String, u32)> = img.exports.iter().collect();
        exports.sort();
        for (name, va) in &exports {
            m.push_str(&format!("    {{{}, 0x{va:08x}u}},\n", cstr(name)));
        }
        if img.exports.is_empty() {
            m.push_str("    {nullptr, 0},\n");
        }
        m.push_str("};\n\n");
        m.push_str("static const rc::MemRange unhashed[] = {\n");
        for (a, n) in &opts.unhashed {
            m.push_str(&format!("    {{0x{a:08x}u, 0x{n:x}u}},\n"));
        }
        if opts.unhashed.is_empty() {
            m.push_str("    {0, 0},\n");
        }
        m.push_str("};\n\n");
        if opts.originals && !without {
            let ovs: Vec<&Override> = entries
                .iter()
                .filter(|va| shadowed.contains(va))
                .map(|va| overrides.get(va).unwrap())
                .collect();
            write_originals(&mut m, prefix, &ovs)?;
            let mut names: Vec<&str> = overrides.values().filter(|ov| !ov.recompiled).map(|ov| ov.name.as_str()).collect();
            names.sort_unstable();
            write_hand_written(&mut m, prefix, &names);
        }
        m.push_str(&format!("const rc::ModuleDesc {prefix}_module = {{\n"));
        m.push_str(&format!("    {}, {},\n", cstr(&image_name), cstr(&img.md5)));
        m.push_str(&format!(
            "    {}ull, 0x{:016x}ull,\n",
            img.file_size, img.fnv1a
        ));
        m.push_str(&format!(
            "    0x{:08x}u, 0x{:08x}u, 0x{:08x}u,\n",
            img.base, img.size, img.entry
        ));
        m.push_str(&format!("    functions, {}u,\n", entries.len()));
        m.push_str(&format!(
            "    imports, {prefix}_imports, {}u,\n",
            import_count
        ));
        m.push_str(&format!("    exports, {}u,\n", img.exports.len()));
        m.push_str(&format!("    unhashed, {}u,\n", opts.unhashed.len()));
        m.push_str("};\n");
        if opts.coverage {
            m.push_str(&format!(
                "\nuint64_t {prefix}_coverage[{}];\n",
                entries.len()
            ));
            m.push_str("static const char* const coverage_names[] = {\n");
            for va in entries {
                let name = overrides
                    .get(va)
                    .map_or(prog.functions[va].name.as_str(), |ov| ov.name.as_str());
                m.push_str(&format!("    {},\n", cstr(name)));
            }
            m.push_str("};\n");
            m.push_str(&format!("static const rc::coverage::Module coverage(&{prefix}_module, {prefix}_coverage, coverage_names);\n"));
        }
        Ok(m)

    };
    let m = module_text(&entries, false)?;
    write(&out.join(format!("{prefix}_module.cpp")), &m)?;
    if opts.without_too {
        let m = module_text(&all_entries, true)?;
        write(&out.join(format!("{prefix}_without_module.cpp")), &m)?;
    }

    // What both builds compile, then what only each of them does.
    let up = prefix.to_uppercase();
    let listing = |var: String, files: &mut dyn Iterator<Item = String>| {
        let mut s = format!("set({var}\n");
        for name in files {
            s.push_str(&format!("    ${{CMAKE_CURRENT_LIST_DIR}}/{name}\n"));
        }
        s.push_str(")\n");
        s
    };
    let with_files = has_with.then(|| format!("{prefix}_with.cpp")).into_iter();
    let module_file = std::iter::once(format!("{prefix}_module.cpp"));
    let without_module = opts
        .without_too
        .then(|| format!("{prefix}_without_module.cpp"))
        .into_iter();
    let mut sources = listing(
        format!("{up}_GENERATED_SOURCES"),
        &mut parts.iter().map(|(n, _)| n.clone()),
    );
    sources += &listing(
        format!("{up}_WITH_SOURCES"),
        &mut with_files.chain(module_file),
    );
    sources += &listing(
        format!("{up}_WITHOUT_SOURCES"),
        &mut originals.iter().map(|(n, _)| n.clone()).chain(without_module),
    );
    write(&out.join(format!("{prefix}_sources.cmake")), &sources)?;

    write(
        &out.join(format!("{prefix}_warnings.txt")),
        &(warnings.join("\n") + "\n"),
    )?;
    stats.files = parts.len() + originals.len();
    stats.warnings = warnings.len();
    Ok(stats)
}
