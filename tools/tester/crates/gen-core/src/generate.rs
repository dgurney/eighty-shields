//! gen_overrides.generate: every hand-written function of overrides.toml against
//! the original code, in two tests from the same states; and what the dedicated
//! tests get of it (`Gen`, Python's `prepare`, `copies`, `guest`, `relocated`).

use crate::kinds::{parse_args, parse_kind, world_turns, IMAGE_MAX};
use crate::make_args::{make_args, NumericFns, Spec, COMMAND_WORLDS, HEAP_SIZE};
use crate::registry::{Registry, COPY_SLOTS};
use crate::relocation::{check_fits, relocate, section_of, ImageData};
use civ3_gen::args::{Kind, Where};
use civ3_gen::gen_funcs::{copy_snippet, function_info, globals_init, label, FunctionInfo};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::program::{targets, Depths, Function, Kind as BlockKind, Program};
use civ3_gen::regex::Regex;
use civ3_gen::templates as t;
use civ3_gen::util::OrdMap;
use civ3_gen::values::{x87_state, X87Opts};
use civ3_gen_checks::ranges;
use civ3_gen_config::frame::{Exposure, ENDS};
use civ3_gen_config::kept::{load_kept, masked_readers, Kept};
use civ3_gen_config::libraries;
use civ3_gen_config::overrides::{self as ov_toml, Override, Overrides};
use civ3_gen_config::registers;
use civ3_gen_stubs::consts::*;
use civ3_gen_stubs::guest::{answer_problem, answer_sites_init, answer_sites_table, guest_snippet, Guest};
use civ3_gen_stubs::owners;
use civ3_gen_stubs::tables::{process_files, Tables};
use civ3_gen_world::cx::Places;
use civ3_gen_world::{files, world};
use iced_x86::{FlowControl, Mnemonic, OpKind, Register as R};
use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::sync::{Arc, OnceLock};

pub const EXE: &str = "Civ3Conquests.exe";
/// The most bytes of a copy, from a function's first to its last: the tile's
/// get_overlays jumps to the base's `ret 4`, 59 KiB on.
const COPY_MAX: i64 = 0x10000;
const RANDOM_STATES: i64 = 64;
/// The file functions' states (files.make_world) have more to go through.
const WORLD_STATES: i64 = 256;
const X87_CONDITIONS: i64 = 0x4500;
const X87_EXCEPTIONS: i64 = 0x003F;
const CFLTCVT_TABLE: [&str; 6] = ["_cfltcvt", "_cropzeros", "_fassign", "_forcdecpt", "_positive", "_cfltcvt"];
/// The precision control field of the control word, by precision in bits.
fn precision_control(bits: i64) -> i64 {
    match bits {
        24 => 0,
        53 => 2,
        64 => 3,
        _ => panic!("no precision {bits}"),
    }
}

/// The tests whose states run long by design, with limits of their own (Unicorn's
/// translation blocks, the lifted code's CPU seconds).
fn limits_of(name: &str) -> Option<(i64, i64)> {
    Some(match name {
        // The land's step, which fills two or three noise maps for each of its maps
        // and may make several (map_generation.py).
        "map_make_land" => (0x8000000, 120),
        // The Civilopedia's reading of the install's file, line by line through its
        // hundreds of sections (front_end.PEDIA).
        "civilopedia_read" => (0x40000000, 600),
        // The rivers' steps, which trace up to a few rivers of up to 20 edges, each
        // edge weighing the 98 tiles around three ahead of it (map_rivers.py); the
        // chokepoints' pass, which searches paths between the tiles around each land
        // tile of a river-world, and the regions' walks over a terrain-map's landmasses.
        "map_make_rivers" | "map_river_course" | "map_river_fork" | "map_mark_chokepoints" | "map_make_regions" => (0x8000000, 120),
        // The passes over a whole map the game makes, of 128 tiles at least
        // (map_generation.SIDE_MIN): the borders' recomputation, which weighs every
        // city's claim on each tile, and the start locations' search of the tiles.
        "territory_recompute_borders" | "scenario_start_locations_from_tiles" | "map_place_scenario_start_locations" => (0x1000000, 30),
        // The bombers' AI, which weighs each tile of its operational range, up to real
        // games' 16 (a square of 33 tiles a side), by its bombardment value and the
        // enemies' air danger there (unit_move.py).
        "unit_ai_air_bombard" => (0x1000000, 30),
        // The explosions' shade tables, which fill 15 to 31 tables of 32768 colours,
        // asking jgl's pixel format twice for each (0x0062c090).
        "shade_tables_make" => (0x8000000, 120),
        _ => return None,
    })
}

static REGISTRY: OnceLock<&'static Registry> = OnceLock::new();

/// The run's registry: what `Generate::new` was given.
pub fn registry() -> &'static Registry {
    REGISTRY.get().expect("the registry is set before states are made")
}

/// Sets it for a test that makes states without `generate`; a later call changes nothing.
pub fn set_registry(reg: &'static Registry) {
    let _ = REGISTRY.set(reg);
}

/// A test that can't be made yet: the Python module it waits on and why.
#[derive(Clone, Debug)]
pub struct Waited {
    pub module: &'static str,
    pub what: String,
    /// The tests it stands for, 0 where not known (a dedicated group's).
    pub tests: usize,
}

/// The modules all of an override's kinds wait on: the first that `parse_args` met is one,
/// and a stub of another module may show up once these are ported.
fn kind_owners(reg: &Registry, tables: &Tables, ov: &Override) -> Vec<&'static str> {
    let mut out = Vec::new();
    let args = ov.args.iter().map(|a| a.rsplit_once('=').map_or(a.as_str(), |x| x.1));
    let globals = ov.globals.iter().map(|g| g.1.as_str());
    let thread = ov.thread.iter().map(|t| t.1.as_str());
    for text in args.chain(globals).chain(thread) {
        if let Err(w) = parse_kind(reg, tables, text) {
            if !out.contains(&w.0) {
                out.push(w.0);
            }
        }
    }
    out
}

impl From<crate::kinds::Waits> for Waited {
    fn from(w: crate::kinds::Waits) -> Waited {
        Waited { module: w.0, what: "a kind".to_owned(), tests: 0 }
    }
}

/// `prepare`'s results.
pub struct Prepared {
    pub closure: Vec<i64>,
    pub copied: Vec<i64>,
    /// IAT slot -> import, in dict order.
    pub imports: OrdMap<i64, String>,
    /// The import stubs by name, sorted.
    pub stub_of: Vec<(String, Snip)>,
}

/// What generate() keeps for its tests and the dedicated ones: Python's locals.
pub struct Gen<'a> {
    pub reg: &'static Registry,
    pub tables: &'static Tables,
    pub prog: &'a Program,
    pub root: PathBuf,
    pub game: Overrides,
    pub test_only: Overrides,
    pub kept: Kept,
    pub reads: registers::Analysis,
    pub read_sites: HashMap<i64, Vec<(i64, bool)>>,
    pub crt: (u32, u32),
    /// copies[va], or copies[-va] for the own copy of a function that others stub.
    pub copies: HashMap<i64, Snip>,
    pub guests: HashMap<String, Snip>,
    pub hand_written: HashMap<String, String>,
    pub named: HashMap<String, String>,
    pub keeps: Keeps,
    /// Where a dedicated test's states say its large inputs are.
    pub data_dir: PathBuf,
    /// The files and directories whose files the dedicated tests run over.
    pub corpus: Vec<String>,
    pub globals_at: Arc<Places>,
    pub names: ov_toml::Names,
    pub image: ImageData,
    pub infos: HashMap<i64, Arc<FunctionInfo>>,
    pub exposure: Exposure<'a>,
    depths: Depths<'a>,
    by_game_entry: HashSet<u32>,
    world_stubbed: HashSet<u32>,
    pointers: HashSet<u32>,
    recompiled: HashMap<u32, String>,
    entry_names: HashMap<u32, String>,
    entry_constants: HashMap<u32, Vec<i64>>,
    pub waits: Vec<(String, Waited)>,
}

/// generate's results.
pub struct Generated {
    pub tests: Vec<Test>,
    /// override copy label -> C++ name.
    pub hand_written: HashMap<String, String>,
    /// copy label -> C++ name of a recompiled function overrides.toml names.
    pub named: HashMap<String, String>,
    pub header: String,
    /// (function, what it waits on): not made.
    pub waits: Vec<(String, Waited)>,
    pub masked: Vec<i64>,
    /// Where each named global is: (start, size, name), for the report.
    pub places: Vec<(i64, i64, String)>,
    /// The image's initialised data at its places in the tester: (address, bytes).
    pub image: Vec<(i64, Vec<u8>)>,
}

fn pointed(prog: &Program, f: &Function, pointers: &HashSet<u32>, by_game_entry: &HashSet<u32>) -> Vec<u32> {
    let mut out = Vec::new();
    for b in &f.blocks {
        for i in prog.block_insns(b) {
            if i.mnemonic() == Mnemonic::Push && i.len() == 5 && i.op0_kind() == OpKind::Immediate32 {
                let v = i.immediate32();
                if pointers.contains(&v) || by_game_entry.contains(&v) {
                    out.push(v);
                }
            }
        }
    }
    out
}

/// sealed: function_info's copy of `fn`, with a jump to itself after it if it ends in
/// a call that does not return (ExitProcess, _exit), where the CFG ends: the tester's
/// lifter does not know that the call does not return, and would lift on into the
/// padding after the copy (a ret would pop what the call's arguments left). Neither
/// side gets there.
fn seal(prog: &Program, f: &Function, info: &mut FunctionInfo) {
    let end = info.lo + info.raw.len() as i64;
    if f.blocks.iter().any(|b| b.kind == BlockKind::Noret && prog.last(b).next_ip32() as i64 == end) {
        info.raw.extend_from_slice(b"\xeb\xfe");
    }
}

impl<'a> Gen<'a> {
    pub fn exe(&self) -> &'static str {
        EXE
    }

    pub fn function(&self, va: i64) -> &'a Function {
        self.prog.function(va as u32).unwrap_or_else(|| panic!("{va:08x} is no function"))
    }

    /// The entry of a hand-written function of the game, by its name.
    pub fn hand_written_entry(&self, name: &str) -> Option<i64> {
        self.game.items.iter().find(|ov| ov.name == name && !ov.recompiled).map(|ov| ov.entry as i64)
    }

    pub fn numeric_fns(&self) -> NumericFns {
        NumericFns { by_base: self.reg.numeric.iter().filter_map(|(b, (m, _))| self.reg.modules[*m].numeric_fn.map(|f| (*b, f))).collect() }
    }

    /// Replaces each `{global}` in a body's line by that global's place.
    fn format_places(&self, lines: &mut [String]) {
        for line in lines.iter_mut().filter(|l| l.contains('{')) {
            let mut out = String::with_capacity(line.len());
            let mut rest = line.as_str();
            while let Some(at) = rest.find('{') {
                out.push_str(&rest[..at]);
                let close = at + rest[at..].find('}').unwrap();
                out.push_str(&format!("{:#x}", self.globals_at[&rest[at + 1..close]]));
                rest = &rest[close + 1..];
            }
            out.push_str(rest);
            *line = out;
        }
    }

    /// `guest`: a guest every test shares.
    pub fn guest(&mut self, name: &str, g: &Guest) -> Snip {
        let mut snip = guest_snippet(name, g, None);
        // A count that bounds its answer is a game's global, {<global>}.
        self.format_places(&mut snip.lines);
        if let Some(have) = self.guests.get(name) {
            assert!(have.lines == snip.lines, "guest {name} is not the one an earlier test made, which every test shares");
            return have.clone();
        }
        let snip = snip.share();
        self.guests.insert(name.to_owned(), snip.clone());
        snip
    }

    fn info(&mut self, f: i64) -> Result<Arc<FunctionInfo>, Waited> {
        if let Some(i) = self.infos.get(&f) {
            return Ok(i.clone());
        }
        let func = self.function(f);
        let (prog, image) = (self.prog, &self.image);
        let constants = self.entry_constants.get(&(f as u32)).cloned().unwrap_or_default();
        let rel = move |img: &civ3_gen::program::Image, i: &iced_x86::Instruction, raw: &[u8]| relocate(img, i, raw, &constants, image);
        let mut info = function_info(prog, func, &mut self.depths, Some(&rel), COPY_MAX, true, &self.by_game_entry)
            .unwrap_or_else(|| panic!("the tester cannot copy {f:08x}"));
        seal(prog, func, &mut info);
        let info = Arc::new(info);
        self.infos.insert(f, info.clone());
        Ok(info)
    }

    /// `prepare`: the functions `roots` call, copied or stubbed. `own` are stubs of a
    /// dedicated test's own (entry -> tag and guest), of functions that only its tests
    /// reach, for which it sets up a world (flc.py). `globals` are the override's, for
    /// its import calls.
    pub fn prepare(&mut self, roots: &[i64], name: &str, globals: &[(String, String)], own: &[(i64, String, Guest)]) -> Result<Prepared, Waited> {
        let tables = self.tables;
        let own_of = |f: i64| own.iter().find(|o| o.0 == f);
        let is_stub = |f: i64| tables.stubs.contains(&f);
        // A stubbed function is copied for its own tests.
        let stubbed = |f: i64| (is_stub(f) && !roots.contains(&f)) || own_of(f).is_some();
        // The originals and everything they call, copied, but for the stubs.
        let mut closure: Vec<i64> = Vec::new();
        let mut seen = HashSet::new();
        let mut work: Vec<i64> = roots.iter().rev().copied().collect();
        while let Some(f) = work.pop() {
            if seen.insert(f) {
                closure.push(f);
                if !stubbed(f) {
                    let func = self.function(f);
                    let mut next: Vec<i64> = targets(func).into_iter().map(|x| x as i64).collect();
                    next.extend(pointed(self.prog, func, &self.pointers, &self.by_game_entry).into_iter().map(|x| x as i64));
                    next.sort_unstable();
                    next.dedup();
                    work.extend(next);
                }
            }
        }
        let copied: Vec<i64> = closure.iter().copied().filter(|f| !stubbed(*f)).collect();
        let imports = self.import_calls(name, globals, &copied)?;
        for f in &copied {
            self.info(*f)?;
        }
        // A function that its callers only tail-jump to returns from them through its
        // return address, as in the game.
        let mut called: HashSet<i64> = roots.iter().copied().collect();
        for f in &copied {
            called.extend(self.function(*f).calls.iter().map(|x| *x as i64));
        }
        for f in &copied {
            let info = self.infos[f].clone();
            if let Some(p) = info.problem {
                assert!(!called.contains(f) && p == "returns through another stack slot", "override {name}: the tester cannot copy {f:08x} ({p})");
            }
            // The stub has the label O_<entry>; a stubbed function's own copy P_<entry>,
            // under its entry's key negated.
            let key = if is_stub(*f) || roots.contains(f) && self.world_stubbed.contains(&(*f as u32)) { -f } else { *f };
            if let Some(c) = self.copies.get(&key) {
                // An earlier test stubbed it under the label that the copy would have.
                assert!(c.copy_of.is_some(), "{name}: copies {f:08x}, which an earlier test stubs");
            } else {
                let c = copy_snippet(EXE, *f, &info, if key < 0 { "P" } else { "O" }, "O").share();
                if key > 0 {
                    if let Some(n) = self.recompiled.get(&(*f as u32)) {
                        self.named.insert(c.name.clone(), format!("civ3_{n}"));
                    }
                }
                self.copies.insert(key, c);
            }
        }
        // Where the copies call a root that the other tests stub (realloc's malloc and
        // free), they reach its stub, as hand-written code does: in the tester the stubs
        // take the names civ3_<name>.
        let mut reached: HashSet<i64> = HashSet::new();
        for f in &copied {
            reached.extend(targets(self.function(*f)).into_iter().map(|x| x as i64));
        }
        for f in &closure {
            if stubbed(*f) || is_stub(*f) && reached.contains(f) {
                let label_ = label(EXE, *f, "O");
                let (tag, g): (String, Guest) = match own_of(*f) {
                    Some((_, tag, g)) => (tag.clone(), g.clone()),
                    None => {
                        let tag = tables.stubs.get(f).unwrap().clone();
                        let g = tables.game_stubs.get(&tag).cloned().ok_or_else(|| Waited { module: owners::game_stub(&tag), what: format!("stub {tag}"), tests: 0 })?;
                        (tag, g)
                    }
                };
                if let Some(problem) = answer_problem(answer_reads(&self.reads, *f) as i64, *f, &tag, &g) {
                    panic!("override {name}: its game stub of {problem} (answers.py)");
                }
                let mut g = g;
                if g.game {
                    g.depth = self.exposure.reaches(*f as u32);
                    let of = self.exposure.of(*f as u32);
                    g.saves = Exposure::names(of).iter().map(|s| (*s).to_owned()).collect();
                }
                let mut stub = guest_snippet(&label_, &g, Some(&tag));
                // A stub's body names the game's globals it reads (the popup
                // constructor's object_arena, a count that bounds its answer), as
                // {<global>}.
                self.format_places(&mut stub.lines);
                if let Some(c) = self.copies.get(f) {
                    // The copies call it by its label, hand-written code by its name:
                    // every test has the one that the first made, so a test whose own is
                    // another would run that one in a run of all the tests and its own in
                    // a run of its alone.
                    assert!(c.lines == stub.lines, "{name}: its stub of {f:08x} is not the one an earlier test has, which every test shares");
                    continue;
                }
                self.copies.insert(*f, stub.share());
                // Hand-written code calls the stub where the game has the recompiled
                // function, or the hand-written one, whose own tests call it as
                // civ3_tested_<name>.
                if let Some(n) = self.entry_names.get(&(*f as u32)) {
                    self.named.insert(label_, format!("civ3_{n}"));
                }
            }
        }
        // Import stubs of this test's own have labels of their own.
        let mut wanted: Vec<String> = imports.iter().map(|(_, n)| n.clone()).collect();
        wanted.sort_unstable();
        wanted.dedup();
        let mut stub_of = Vec::with_capacity(wanted.len());
        for n in wanted {
            // DLL exports can contain decorations such as @8. Hex encoding gives every
            // exact export name a distinct legal assembler label.
            let hex: String = n.bytes().map(|b| format!("{b:02x}")).collect();
            let own = has_test_import(tables, name, &n);
            let label_ = if own { format!("I_{name}_{hex}") } else { format!("I_{hex}") };
            let g = tables.import_stub(name, &n, &self.globals_at).ok_or_else(|| Waited { module: owners::import_stub(&n), what: format!("import {n}"), tests: 0 })?;
            stub_of.push((n, self.guest(&label_, &g)));
        }
        Ok(Prepared { closure, copied, imports, stub_of })
    }

    /// See [`import_calls`].
    fn import_calls(&self, name: &str, globals: &[(String, String)], funcs: &[i64]) -> Result<OrdMap<i64, String>, Waited> {
        import_calls(self.prog, self.tables, name, globals, funcs)
    }

    /// `init.update(infos[f][4])` for each of `copied`.
    pub fn init_of(&self, copied: &[i64]) -> Vec<(i64, Vec<u8>)> {
        let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
        for f in copied {
            for (a, data) in self.infos[f].globals.iter() {
                init.insert(*a, data.clone());
            }
        }
        init.items
    }

    /// `{relocated(a): stub_of[n] for a, n in imports.items()}`.
    pub fn slots_of(&self, p: &Prepared) -> Vec<(i64, Snip)> {
        p.imports.iter().map(|(a, n)| (game_place(*a), p.stub_of.iter().find(|(m, _)| m == n).unwrap().1.clone())).collect()
    }

    /// `root_copy`: the copy of a dedicated test's root `va` that its driver calls: at
    /// copies[-va] where `va` is a function that the other tests stub, whose stub is at
    /// copies[va].
    pub fn root_copy(&self, va: i64) -> Snip {
        root_copy(&self.copies, va)
    }

    /// `closure_copies`: the copies of a dedicated test's `closure`, and of those of its
    /// `roots` that the other tests stub, the stubs if its copies call them: another test
    /// may have made a stub that these do not call, whose name (civ3_<name>) would then
    /// take the hand-written function's place in a run of all the tests but not in one of
    /// these alone.
    pub fn closure_copies(&self, closure: &[i64], roots: &[i64]) -> Vec<Snip> {
        closure_copies(&self.copies, closure, roots)
    }
}

/// `import_calls`: the IAT slots that `funcs` read, with the imports' names: calls
/// through them (`call [slot]`), tail jumps to them (`jmp [slot]`, getSystemCP's)
/// and loads of an import's address to call it through a register (`mov esi, [slot];
/// call esi`). Other indirect calls reach what the states point them to: callbacks,
/// or nothing, and so do tail jumps through a pointer in an object (`jmp
/// [edx+0x114]`, a vtable's slot). Switch tables are copied with their function
/// (gen_funcs.function_info); tail jumps through the sound DLL export table use the
/// audio world's initialized callback slots. Other global jumps would need the game.
pub fn import_calls(prog: &Program, tables: &Tables, name: &str, globals: &[(String, String)], funcs: &[i64]) -> Result<OrdMap<i64, String>, Waited> {
    let audio = |g: &str| globals.iter().find(|(n, _)| n == g).map(|(_, k)| k.as_str());
    let mut out = OrdMap::default();
    for f in funcs {
        for b in &prog.function(*f as u32).unwrap_or_else(|| panic!("{f:08x} is no function")).blocks {
            for i in prog.block_insns(b) {
                let memory = i.op0_kind() == OpKind::Memory;
                let absolute = i.memory_base() == R::None && i.memory_index() == R::None;
                let disp = i.memory_displacement64() as i64 & M32;
                if i.flow_control() == FlowControl::IndirectBranch && !(b.kind == BlockKind::Jmpi && !b.switch.is_empty()) {
                    let to_import = memory && absolute && prog.import_at(disp as u32).is_some();
                    let through_object = memory && i.memory_base() != R::None;
                    // These four wrappers tail-call the initialized sound DLL's
                    // exports. Every audio-state world installs their callbacks.
                    let sound_slot = match i.ip32() {
                        0x005f9e5f => 0x00caad34,
                        0x005f9e7c => 0x00caad54,
                        0x005f9e9f => 0x00caad2c,
                        0x005f9ebf => 0x00caad30,
                        _ => -1,
                    };
                    let through_sound = sound_slot != -1
                        && memory
                        && absolute
                        && disp == sound_slot
                        && matches!(audio("sound_initialized"), Some("audio-state" | "audio-static-state" | "audio-policy-static-state" | "audio-policy-state"))
                        && audio("sound_exports") == Some("image");
                    assert!(to_import || through_object || through_sound, "override {name}: the tester cannot copy {f:08x} (indirect jump at {:08x})", i.ip32());
                }
                for k in 0..i.op_count() {
                    if i.op_kind(k) != OpKind::Memory || !absolute || i.memory_segment() == R::FS {
                        continue;
                    }
                    let Some(imp) = prog.import_at(disp as u32) else { continue };
                    if !tables.import_stubs.contains(&imp.name) && !has_test_import(tables, name, &imp.name) {
                        let module = owners::import_stub(&imp.name);
                        assert!(module != "gen_overrides", "override {name}: {f:08x} calls {}!{}, which has no stub", imp.dll, imp.name);
                        return Err(Waited { module, what: format!("{}!{}", imp.dll, imp.name), tests: 0 });
                    }
                    out.insert(imp.iat as i64, imp.name.clone());
                }
            }
        }
    }
    Ok(out)
}

/// `root_copy`: the copy of a dedicated test's root `va` that its driver calls: at
/// copies[-va] where `va` is a function that the other tests stub, whose stub is at
/// copies[va].
pub fn root_copy(copies: &HashMap<i64, Snip>, va: i64) -> Snip {
    copies.get(&-va).unwrap_or_else(|| &copies[&va]).clone()
}

/// `closure_copies`: the copies of a dedicated test's `closure`, and of those of its
/// `roots` that the other tests stub, the stubs if its copies call them: another test
/// may have made a stub that these do not call, whose name (civ3_<name>) would then
/// take the hand-written function's place in a run of all the tests but not in one of
/// these alone.
pub fn closure_copies(copies: &HashMap<i64, Snip>, closure: &[i64], roots: &[i64]) -> Vec<Snip> {
    let mut out: Vec<Snip> = closure.iter().map(|f| if roots.contains(f) { root_copy(copies, *f) } else { copies[f].clone() }).collect();
    let candidates: Vec<i64> = closure.iter().copied().filter(|f| roots.contains(f) && copies.contains_key(&-f) && copies.contains_key(f)).collect();
    if candidates.is_empty() {
        return out;
    }
    let mut named: HashSet<&str> = HashSet::new();
    for s in &out {
        for line in s.lines.iter().filter(|l| !l.starts_with(".byte ")) {
            let b = line.as_bytes();
            let mut k = 0;
            while k < b.len() {
                if b[k].is_ascii_alphabetic() || b[k] == b'_' {
                    let from = k;
                    while k < b.len() && (b[k].is_ascii_alphanumeric() || b[k] == b'_') {
                        k += 1;
                    }
                    named.insert(&line[from..k]);
                } else {
                    k += 1;
                }
            }
        }
    }
    let extra: Vec<Snip> = candidates.iter().map(|f| copies[f].clone()).filter(|c| named.contains(c.name.as_str())).collect();
    out.extend(extra);
    out
}

/// answer_reads: the parts of eax that the callers of the function at `va` are known
/// to read after it returns, as a value or by a push (registers.py).
fn answer_reads(res: &registers::Analysis, va: i64) -> u64 {
    let v = res.ret.get(&(va as u32)).copied().unwrap_or(0);
    (v >> registers::VALUE_KNOWN | v >> registers::PUSH_KNOWN) & registers::ALL & 7
}

fn has_test_import(tables: &Tables, test: &str, name: &str) -> bool {
    tables.test_import_stubs.get(&test.to_owned()).is_some_and(|t| t.contains(&name.to_owned()))
}

/// check_stub_pops: refuses a game function's stub that pops other than the function's
/// returns do (its `ret`'s bytes): the original's caller then runs on with esp off, and
/// an argument the stub leaves out is one the hand-written code may pass wrongly unseen
/// (context_menu_draw_item's second once was). A function that ends only in tail jumps
/// is not checked, nor one discovery has no function for.
fn check_stub_pops(prog: &Program, tables: &Tables) {
    let mut bad = Vec::new();
    for (addr, name) in tables.stubs.iter() {
        let Some(g) = tables.game_stubs.get(name) else { continue };
        let pops: std::collections::BTreeSet<i64> = g
            .body
            .iter()
            .filter(|l| l.split_whitespace().next() == Some("ret"))
            .map(|l| l.split_whitespace().nth(1).map_or(0, crate::kinds::parse_int))
            .collect();
        let Some(func) = prog.function(*addr as u32) else { continue };
        if pops.is_empty() {
            continue;
        }
        let orig: std::collections::BTreeSet<i64> = func
            .blocks
            .iter()
            .filter(|b| b.kind == BlockKind::Ret)
            .map(|b| {
                let last = prog.last(b);
                if last.op_count() != 0 { last.immediate16() as i64 } else { 0 }
            })
            .collect();
        if !orig.is_empty() && pops != orig {
            bad.push(format!("{name} at {addr:08x} pops {pops:?}, the original {orig:?}"));
        }
    }
    assert!(bad.is_empty(), "game stubs that pop other than their functions: {}", bad.join("; "));
}

/// check_answers: refuses the game stubs whose functions' callers read a result that the
/// stub does not declare the range of.
fn check_answers(res: &registers::Analysis, tables: &Tables) {
    let mut bad = Vec::new();
    for (va, name) in tables.stubs.iter() {
        if let Some(g) = tables.game_stubs.get(name) {
            bad.extend(answer_problem(answer_reads(res, *va) as i64, *va, name, g));
        }
    }
    assert!(bad.is_empty(), "game stubs that answer no declared range (answers.py): {}", bad.join("; "));
}

pub fn popup_masks() -> Masks {
    [(POPUP_ANCHOR, 0), (POPUP_CHOICES_LIST, 0)].into_iter().collect()
}

/// `import_slots`: the import stubs' entries in the relocated IAT slots.
pub fn import_slots(slots: Vec<(i64, Snip)>) -> Con {
    con(move |_, st| {
        for (a, stub) in &slots {
            st.write32(*a, stub.entry());
        }
    })
}

/// `literal_prefix`'s use in `matching`: whether a filter can match a description, which
/// starts with a side's name, by what it is anchored to. Taking one for possible costs only
/// tests that the filter then drops.
pub fn sides_possible(pattern: &str) -> bool {
    let Some(rest) = pattern.strip_prefix('^') else { return true };
    let mut depth = 0;
    let mut bytes = rest.bytes();
    while let Some(b) = bytes.next() {
        match b {
            b'\\' => {
                bytes.next();
            }
            b'(' | b'[' => depth += 1,
            b')' | b']' => depth -= 1,
            b'|' if depth == 0 => return true,
            _ => {}
        }
    }
    let end = rest.find(|c: char| !(c.is_ascii_alphanumeric() || c == ' ' || c == '_' || c == '-')).unwrap_or(rest.len());
    // A quantifier makes the last of them optional.
    let end = if rest[end..].starts_with(['?', '*', '{']) { end.saturating_sub(1) } else { end };
    let prefix = &rest[..end];
    ["hand-written ", "recompiled "].iter().any(|s| s.starts_with(prefix) || prefix.starts_with(s))
}

/// `matching`: the functions whose tests `pattern` (--filter) can pick.
fn matching(game: &Overrides, test_only: &Overrides, pattern: &Regex) -> HashSet<String> {
    let mut out = HashSet::new();
    for t in [game, test_only] {
        for ov in t.sorted().filter(|ov| !ov.recompiled && ov.test.is_empty() && !ov.dropped) {
            let at_precision = |who: String, bits: i64| {
                let suffix = if ov.precision.len() > 1 { format!(" at {bits}-bit precision") } else { String::new() };
                format!("{who} against {EXE}:{:08x}{suffix}", ov.entry)
            };
            let hit = pattern.search(&format!("override {}", ov.name))
                || ov.precision.iter().any(|b| pattern.search(&at_precision(format!("civ3_{}", ov.name), *b)) || pattern.search(&at_precision("recompiled".to_owned(), *b)));
            if hit {
                out.insert(ov.name.clone());
            }
        }
    }
    out
}

/// __main__'s default of --corpus.
fn default_corpus(root: &Path, game_dir: &Path) -> Vec<String> {
    let gog = root.join("game_gog");
    let mut corpus = vec![game_dir.to_str().unwrap().to_owned()];
    if gog.is_dir() {
        corpus.push(gog.to_str().unwrap().to_owned());
    }
    let mut saves: Vec<String> = std::fs::read_dir(root)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .filter(|f| f.to_lowercase().ends_with(".sav"))
        .map(|f| root.join(f).to_str().unwrap().to_owned())
        .collect();
    saves.sort_unstable();
    corpus.extend(saves);
    corpus
}

/// What `generate` needs: the data of the repository, and the game's program.
pub fn generate(reg: &'static Registry, tables: &'static Tables, prog: &Program, root: &Path, game_dir: &Path, data_dir: &Path, filter: Option<&str>, corpus: &civ3_gen::build::Corpus) -> Generated {
    REGISTRY.set(reg).ok().expect("one registry a run");
    // The real scenarios' records, which the generators take as the base of theirs.
    civ3_gen_checks::real_biq::load(game_dir.to_str().unwrap());
    for m in &reg.modules {
        if let Some(init) = m.init {
            init(game_dir, data_dir);
        }
    }
    let img = &prog.img;
    check_fits(img);
    // What the callers of the stubbed functions read of their results.
    let reads = registers::analyze(prog);
    let areas = libraries::load_areas(root);
    let crt = libraries::crt(&areas);
    let read_sites: HashMap<i64, Vec<(i64, bool)>> = registers::read_sites(&reads, crt).items.into_iter().map(|(k, v)| (k as i64, v)).collect();
    let toml_path = ov_toml::game_toml(root);
    let test_toml_path = ov_toml::test_toml(root);
    let game = ov_toml::load(&toml_path);
    let test_only = ov_toml::load(&test_toml_path);
    ov_toml::check_test_only(root, &game, &test_only);
    let kept = load_kept(root);
    // An entry of a dropped library keeps nothing of the library's frames.
    for ov in &game.items {
        if !ov.recompiled && !ov.frame && !ov.dropped {
            ov_toml::check_keeps(&toml_path, ov, &kept);
        }
    }
    check_stub_pops(prog, tables);
    check_answers(&reads, tables);
    let frames = ov_toml::frame_tables(prog, &game, &test_only, &kept);
    let by_entry = ov_toml::by_entry(&game, &test_only);
    let noreturn = ov_toml::noreturn_of(&by_entry);
    let pointers: HashSet<u32> = by_entry.iter().filter(|(_, ov)| !ov.recompiled).map(|(va, _)| *va).collect();
    let recompiled: HashMap<u32, String> = by_entry.iter().filter(|(_, ov)| ov.recompiled).map(|(va, ov)| (*va, ov.name.clone())).collect();
    let entry_names: HashMap<u32, String> = by_entry.iter().map(|(va, ov)| (*va, ov.name.clone())).collect();
    let entry_constants: HashMap<u32, Vec<i64>> = by_entry.iter().map(|(va, ov)| (*va, ov.constants.clone())).collect();
    let keeps: HashMap<i64, (i64, Vec<(i64, i64)>)> = frames.keeps.iter().map(|(va, v)| (*va as i64, v.clone())).collect();
    let mut ends = noreturn.clone();
    ends.extend(game.items.iter().filter(|ov| ENDS.contains(&ov.name.as_str())).map(|ov| ov.entry));
    let exposure = Exposure::new(prog, &frames.read, ends);
    let names = ov_toml::game_names(root, img);
    let all_names: HashMap<String, i64> = game.items.iter().map(|ov| (ov.name.clone(), ov.entry as i64)).collect();
    // The copies take the copies of these instead of the game's (BY_GAME_ENTRY).
    let by_game_entry: HashSet<u32> = BY_GAME_ENTRY.iter().filter_map(|n| names.entries.get(&(*n).to_owned()).copied()).collect();
    // The flc test's world stubs these (flc.stubs()), whose stubs keep O_<entry>: where
    // another test copies one of them as a root, its copy is P_<entry>, as a stubbed
    // function's is.
    let world_stubbed: HashSet<u32> = ["palette_construct", "flc_player_construct", "flc_player_attach", "sprite_copy", "palette_destruct"].iter().filter_map(|n| names.entries.get(&(*n).to_owned()).copied()).collect();
    // Globals that share an address (a table's end and the next global) keep the larger
    // size.
    let mut named_places: HashMap<i64, i64> = HashMap::new();
    for (n, a) in names.globals.iter() {
        let size = names.sizes.get(n).copied().unwrap_or(4);
        let e = named_places.entry(*a).or_insert(0);
        *e = (*e).max(size);
    }
    let image = ImageData::new(img, &names);
    let globals_at: Arc<Places> = Arc::new(names.globals.iter().map(|(n, a)| (n.clone(), game_place(*a))).collect());
    // The bytes of each named global and import slot (a table's extent).
    for (_, (_, a)) in names.imports.iter() {
        named_places.insert(*a, 4);
    }
    let header = {
        let mut h = ov_toml::Names::default();
        for (n, a) in globals_at.iter() {
            h.globals.insert(n.clone(), *a);
        }
        for (n, (dll, a)) in names.imports.iter() {
            h.imports.insert(n.clone(), (dll.clone(), game_place(*a)));
        }
        for (n, e) in names.entries.iter() {
            h.entries.insert(n.clone(), *e);
        }
        ov_toml::header(&h, "the tester's addresses")
    };
    let masked = masked_readers(root);
    let pattern = filter.map(Regex::new);
    // A filtered run makes a dedicated test only if the filter can pick it, as Python's
    // does: the others' files would be read for nothing.
    let sides = filter.is_none_or(sides_possible);
    let dedicated_on = |group: &str| sides || pattern.as_ref().is_none_or(|p| p.search(group));
    let corpus = match corpus {
        civ3_gen::build::Corpus::Paths(paths) => paths.clone(),
        civ3_gen::build::Corpus::Default => default_corpus(root, game_dir),
    };
    let picked = pattern.as_ref().map(|p| matching(&game, &test_only, p));
    let mut g = Gen {
        reg,
        tables,
        prog,
        root: root.to_owned(),
        game,
        test_only,
        kept,
        reads,
        read_sites,
        crt,
        copies: HashMap::new(),
        guests: HashMap::new(),
        hand_written: HashMap::new(),
        named: HashMap::new(),
        keeps: Arc::new(keeps),
        data_dir: data_dir.to_owned(),
        corpus,
        globals_at: globals_at.clone(),
        names,
        image,
        infos: HashMap::new(),
        exposure,
        depths: Depths::new(prog),
        by_game_entry,
        world_stubbed,
        pointers,
        recompiled,
        entry_names,
        entry_constants,
        waits: Vec::new(),
    };
    let mut tests: Vec<Test> = Vec::new();
    let order: Vec<(bool, u32)> = g.game.sorted().map(|ov| (true, ov.entry)).chain(g.test_only.sorted().map(|ov| (false, ov.entry))).collect();
    let noreturn = Arc::new(noreturn);
    for (is_game, va) in order {
        let table = if is_game { &g.game } else { &g.test_only };
        let ov = table.get(va).unwrap().clone();
        if ov.recompiled || !ov.test.is_empty() || ov.dropped || picked.as_ref().is_some_and(|p| !p.contains(&ov.name)) {
            continue;
        }
        let path = if is_game { &toml_path } else { &test_toml_path };
        match override_tests(&mut g, &ov, path, &named_places, &all_names, &noreturn) {
            Ok(made) => add(&mut tests, made),
            Err(mut w) => {
                let mut owners = kind_owners(reg, tables, &ov);
                if !owners.contains(&w.module) {
                    owners.insert(0, w.module);
                }
                w.what = format!("{} ({})", owners.join(","), w.what);
                w.tests = 2 * ov.precision.len();
                g.waits.push((ov.name.clone(), w));
            }
        }
    }
    if dedicated_on("sequence") {
        if let Err(w) = crate::sequence::sequence_tests(&mut g).map(|made| add(&mut tests, made)) {
            g.waits.push(("sequence".to_owned(), w));
        }
    }
    // dcl, heap, flc, text, pcx, in Python's order: each makes tests whichever others
    // are made.
    for group in crate::registry::DEDICATED {
        if !dedicated_on(group) {
            continue;
        }
        match reg.dedicated(group) {
            Some(d) => add(&mut tests, (d.make)(&mut g)),
            None => g.waits.push((group.to_owned(), Waited { module: group, what: "its dedicated test".to_owned(), tests: 0 })),
        }
    }
    // Every state starts from the image's initialised data (ImageData).
    for t in &mut tests {
        t.opts |= OPT_IMAGE;
    }
    let places = g.globals_at.iter().map(|(n, a)| (*a, g.names.sizes.get(n).copied().unwrap_or(4), n.clone())).collect();
    let image = g.image.spans.iter().map(|(a, data)| (game_place(*a), data.clone())).collect();
    Generated { tests, hand_written: g.hand_written, named: g.named, header, waits: g.waits, masked, places, image }
}

/// `resolve`: generate's functions (copy label -> C++ name) by the entries of the
/// assembled copies, of those the tests kept (--filter).
pub fn resolve(names: &HashMap<String, String>, snippets: &[Snip]) -> Vec<(u32, String)> {
    let entry: HashMap<&str, i64> = snippets.iter().filter(|s| !s.name.is_empty()).map(|s| (s.name.as_str(), s.entry())).collect();
    let mut out: Vec<(u32, String)> = names.iter().filter_map(|(n, name)| entry.get(n.as_str()).map(|e| (*e as u32, name.clone()))).collect();
    out.sort_unstable();
    out
}

/// `copy_entries`: generate's civ3_names.h with the entries of BY_GAME_ENTRY's functions
/// declared, and a source that defines them: those of their copies, where the assembled
/// tests have them, else the game's. Their copies move with the tests a run assembles, and
/// every hand-written source includes the header: as constants there, each run with another
/// filter would compile all of them again; the code only passes them as values.
pub fn copy_entries(header: &str, snippets: &[Snip]) -> (String, String) {
    let entry: HashMap<&str, i64> = snippets.iter().filter(|s| !s.name.is_empty()).map(|s| (s.name.as_str(), s.entry())).collect();
    let mut out = header.to_owned();
    let mut defs = String::new();
    for n in BY_GAME_ENTRY {
        let start = format!("inline constexpr uint32_t {n} = 0x");
        let Some(at) = out.find(&start) else { continue };
        let digits = at + start.len();
        let end = digits + out[digits..].find("u;").unwrap();
        let game = i64::from_str_radix(&out[digits..end], 16).unwrap();
        let place = entry.get(label(EXE, game, "O").as_str()).copied().unwrap_or(game);
        defs.push_str(&format!("extern const uint32_t {n} = 0x{place:08x}u;\n"));
        out.replace_range(at..end + 2, &format!("extern const uint32_t {n};"));
    }
    let source = format!("#include <cstdint>\n\nnamespace civ3::entries {{\n{defs}}}\n");
    (out, source)
}

/// Keeps a generator's `variant_of`s, indices into its own list.
fn add(tests: &mut Vec<Test>, made: Vec<Test>) {
    let base = tests.len();
    tests.extend(made.into_iter().map(|mut t| {
        t.variant_of = t.variant_of.map(|k| k + base);
        t
    }));
}

fn override_tests(g: &mut Gen, ov: &Override, path: &Path, named_places: &HashMap<i64, i64>, all_names: &HashMap<String, i64>, noreturn: &Arc<HashSet<u32>>) -> Result<Vec<Test>, Waited> {
    let (reg, tables, prog) = (g.reg, g.tables, g.prog);
    let img = &prog.img;
    let va = ov.entry as i64;
    let path_text = path.to_string_lossy();
    // make_args' statements for one function by its name, whatever its kinds.
    for (name, slot, module) in [("city_at", "map_cities", "ui"), ("main_screen_right_click_tile", "map_cities", "ui"), ("game_city_site_ok", "city_sites", "city_sites"), ("city_sell_replaced", "sell_replaced", "unit_move")] {
        if ov.name == name && !reg.modules.iter().flat_map(|m| m.hooks.iter()).any(|h| h.slot == slot) {
            return Err(Waited { module, what: format!("the statement of make_args at {slot}"), tests: 0 });
        }
    }
    let args_ = parse_args(reg, tables, ov, &path_text, &g.globals_at)?;
    let has = |p: &dyn Fn(&Kind) -> bool| args_.iter().any(|(_, k)| p(k));
    let entries = |names: &[&str]| -> Vec<i64> { names.iter().map(|n| *all_names.get(*n).unwrap_or_else(|| panic!("override {}: no function {n}", ov.name))).collect() };
    // printf's and scanf's table of conversions holds the copies of the functions it
    // lists (cfltcvt-table), which the code reaches only through it.
    let table = if has(&|k| k.base == "cfltcvt-table") { entries(&CFLTCVT_TABLE) } else { Vec::new() };
    // A world's tiles hold copies of the game's methods in their vtable.
    let tile_slots: Vec<&str> = world::TILE_WORLD_SLOTS.iter().map(|(_, n)| n.strip_prefix("copy:").unwrap_or(n)).collect();
    let tile_methods = if has(&|k| k.base == "map-world") { entries(&tile_slots) } else { Vec::new() };
    // And the slots of the modules' objects (registry::COPY_SLOTS, Python's order).
    let mut slot_methods: Vec<(&'static str, &Vec<&'static str>, Vec<i64>)> = Vec::new();
    for slot in COPY_SLOTS {
        let (names, bases) = reg.copies.get(slot).unwrap();
        let on = has(&|k| bases.contains(&k.base));
        slot_methods.push((*slot, names, if on { entries(names) } else { Vec::new() }));
    }
    let mut roots = vec![va];
    let mut seen: HashSet<i64> = roots.iter().copied().collect();
    for f in table.iter().chain(&tile_methods).chain(slot_methods.iter().flat_map(|s| s.2.iter())) {
        if seen.insert(*f) {
            roots.push(*f);
        }
    }
    let p = g.prepare(&roots, &ov.name, &ov.globals, &[])?;
    // The callbacks: of the kinds, of a command world, of the import stubs and of the
    // game stubs reached, sorted.
    let mut wanted: Vec<&'static str> = Vec::new();
    for (_, k) in &args_ {
        k.callbacks(&mut wanted);
    }
    if COMMAND_WORLDS.contains(&ov.name.as_str()) {
        parse_kind(reg, tables, "command-unit")?.callbacks(&mut wanted);
    }
    for (n, _) in &p.stub_of {
        wanted.extend(tables.import_stub(&ov.name, n, &g.globals_at).unwrap().callbacks.iter().map(|c| crate::kinds::intern(c)));
    }
    for f in &p.closure {
        if let Some(n) = tables.stubs.get(f) {
            let gs = tables.game_stubs.get(n).ok_or_else(|| Waited { module: owners::game_stub(n), what: format!("stub {n}"), tests: 0 })?;
            wanted.extend(gs.callbacks.iter().map(|c| crate::kinds::intern(c)));
        }
    }
    wanted.sort_unstable();
    wanted.dedup();
    let mut callbacks: Vec<(&'static str, Snip)> = Vec::with_capacity(wanted.len());
    for n in &wanted {
        let c = tables.callbacks.get(&(*n).to_owned()).ok_or_else(|| Waited { module: owners::callback(n), what: format!("callback {n}"), tests: 0 })?;
        callbacks.push((*n, g.guest(&format!("C_{n}"), c)));
    }
    let audio_roots: Vec<i64> = slot_methods.iter().find(|s| s.0 == "audio").unwrap().2.clone();
    let mut close_roots = vec![va];
    close_roots.extend(audio_roots.iter().copied());
    let mut deps = g.closure_copies(&p.closure, &close_roots);
    deps.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
    deps.extend(callbacks.iter().map(|(_, s)| s.clone()));
    // The indirect calls of its copies whose callers read their results, where a generic
    // callback must not be reached.
    let sites: Vec<(i64, Snip)> = p.copied.iter().map(|f| (*f, g.copies.get(&-f).unwrap_or_else(|| &g.copies[f]).clone())).collect();
    let sites_table = answer_sites_table(&format!("A_{}", ov.name), &sites, &g.read_sites).share();
    deps.push(sites_table.clone());
    // A stubbed function that calls itself (a war's allies' wars, a person's check of
    // contact through the AI's), or a callee that calls it back (the diplomacy screen's AI
    // meeting), reaches its stub there, as its hand-written code's direct call does.
    if tables.stubs.contains(&va) && g.copies.contains_key(&va) && p.copied.iter().any(|f| targets(g.function(*f)).contains(&(va as u32))) {
        deps.push(g.copies[&va].clone());
    }
    let has_x87 = p.copied.iter().any(|f| g.infos[f].has_x87);
    let clears = g.function(va).blocks.iter().any(|b| prog.block_insns(b).iter().any(|i| matches!(i.mnemonic(), Mnemonic::Fnclex | Mnemonic::Fninit)));
    let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
    for f in &p.copied {
        for (a, data) in g.infos[f].globals.iter() {
            init.insert(*a, data.clone());
        }
    }
    // The calls through the IAT read its relocated slots.
    let slots = g.slots_of(&p);
    // The globals' initial bytes that the kinds take from the image.
    let globals_args = &args_[ov.args.len()..];
    for ((where_, k), (gname, _)) in globals_args.iter().zip(ov.globals.iter()) {
        let (name, offset) = ov_toml::global_field(&path_text, &ov.name, gname);
        let a = g.names.globals.get(&name).unwrap() + offset;
        let Where::Global(where_) = *where_ else { continue };
        if k.base == "vtable" {
            let n = k.guests.iter().filter_map(|(_, o)| *o).max().unwrap() + 4;
            if n > named_places[&a] {
                panic!("{path_text}: [{}] sets {gname} as a vtable of {n:#x} bytes, more than its size", ov.name);
            }
        } else if k.base == "image" && k.span.is_none() && k.strings {
            // The strings the global's dwords point to, at their relocated places, as the
            // dwords then point.
            let mut data = img.read(a, named_places[&a]).to_vec();
            let mut o = 0;
            while o + 3 < data.len() {
                let v = u32::from_le_bytes(data[o..o + 4].try_into().unwrap()) as i64;
                if let Some(sec) = section_of(img, v).filter(|s| !s.executable) {
                    let n = IMAGE_MAX.min(sec.va as i64 + sec.vsize as i64 - v);
                    let raw = img.read(v, n);
                    let end = raw.iter().position(|b| *b == 0).unwrap_or(raw.len());
                    let mut text = raw[..end].to_vec();
                    text.push(0);
                    init.insert(game_place(v), text);
                    data[o..o + 4].copy_from_slice(&(game_place(v) as u32).to_le_bytes());
                }
                o += 4;
            }
            init.insert(where_, data);
        } else if k.base == "image" && k.span.is_none() {
            init.insert(where_, g.image.read(img, a, named_places[&a]));
        } else if k.base == "image" {
            // The global points into the image's data, which the test copies to its
            // relocated place, and points there.
            let v = img.u32(a);
            let span = k.span.unwrap();
            let (lo, hi) = (v + span.0, v + span.1);
            let sec = section_of(img, lo);
            let good = sec.is_some_and(|s| !s.executable && section_of(img, hi - 1).is_some_and(|e| std::ptr::eq(e, s)));
            assert!(good, "override {}: global {gname} points to {v:08x}, which with {} is not data of the image", ov.name, k.text);
            init.insert(where_, (game_place(v) as u32).to_le_bytes().to_vec());
            init.insert(game_place(lo), g.image.read(img, lo, hi - lo));
        }
    }
    let stubbed = p.closure.iter().any(|f| tables.stubs.contains(f));
    let thread = stubbed || !p.imports.is_empty();
    // The game's code runs after the start-up's _mtinitlocks, which has the lock table's
    // static locks: without lock 0x11, which guards the table, _lock would make the
    // critical section of the lock it takes under a lock it makes first, for ever. The C
    // runtime's own tests set the table themselves.
    let in_crt = g.crt.0 <= ov.entry && ov.entry < g.crt.1;
    if thread && !in_crt {
        for n in files::STATIC_LOCKS {
            let slot = g.names.globals.get(&"_locktable".to_owned()).unwrap() + 4 * n;
            let at = game_place(slot);
            if !init.contains(&at) {
                init.insert(at, (game_place(img.u32(slot)) as u32).to_le_bytes().to_vec());
            }
        }
    }
    assert!(ov.thread.is_empty() || thread, "{path_text}: [{}] sets thread fields, but it uses no thread", ov.name);
    let recorded = !p.stub_of.is_empty() || !callbacks.is_empty() || stubbed;
    let process = process_files();
    let needs_world = |b: &str| {
        world_turns(b).is_some() || matches!(b, "stdio-world" | "biq-stream" | "section-file") || civ3_gen_world::paths::WORLD.contains(&b) || reg.kinds.get(b).is_some_and(|(_, d)| d.files)
    };
    let files_process = p.stub_of.iter().any(|(n, _)| process.contains(&n.as_str())) || args_.iter().any(|(_, k)| needs_world(k.base));
    let mut guests: civ3_gen_world::cx::Guests = callbacks.iter().map(|(n, s)| ((*n).to_owned(), s.clone())).collect();
    for (n, f) in CFLTCVT_TABLE.iter().zip(&table) {
        guests.insert(format!("copy:{n}"), g.copies[f].clone());
    }
    for (n, f) in tile_slots.iter().zip(&tile_methods) {
        guests.insert(format!("copy:{n}"), g.copies[f].clone());
    }
    for (slot, names, vas) in &slot_methods {
        for (n, f) in names.iter().zip(vas) {
            // The audio policy's are roots of their own.
            let c = if *slot == "audio" { g.root_copy(*f) } else { g.copies[f].clone() };
            guests.insert(format!("copy:{n}"), c);
        }
    }
    let mut pushed_at: Vec<u32> = Vec::new();
    for f in &p.copied {
        pushed_at.extend(pointed(prog, g.function(*f), &g.pointers, &g.by_game_entry));
    }
    pushed_at.sort_unstable();
    pushed_at.dedup();
    let pushed: Vec<(i64, Snip)> = pushed_at.iter().map(|t| (*t as i64, g.copies[&(*t as i64)].clone())).collect();
    let wide_kind = |b: &str| b == "map" || reg.kinds.get(b).is_some_and(|(_, d)| d.wide);
    let wide = args_.iter().any(|(_, k)| wide_kind(k.base)) || COMMAND_WORLDS.contains(&ov.name.as_str());
    let is_game = path.ends_with("civ3/overrides.toml");
    let rec = ranges::record();
    let arg_texts: Vec<&str> = ov.args.iter().map(String::as_str).collect();
    let global_texts: Vec<&str> = ov.globals.iter().map(|(n, _)| n.as_str()).collect();
    let inputs = ranges::inputs(&arg_texts, &global_texts, ov.thread.len());
    let mut spec = Spec::new(args_.clone(), g.globals_at.clone());
    spec.thread = thread;
    spec.recorded = recorded;
    spec.guests = Arc::new(guests);
    spec.files = files_process;
    spec.heap_size = if ov.heap != 0 { ov.heap } else { HEAP_SIZE };
    spec.pushed = pushed;
    spec.wide = wide;
    spec.failures = in_crt;
    spec.rec = rec;
    spec.name = if is_game { ov.name.clone() } else { String::new() };
    spec.inputs = inputs;
    let (args, enumerated) = make_args(reg, spec);
    // The hand-written function's test calls a copy of its own, whose entry the lifted
    // side replaces with the hand-written function.
    let own = copy_snippet(EXE, va, &g.infos[&va], &format!("H_{}", ov.name), "O").share();
    g.hand_written.insert(own.name.clone(), format!("civ3_tested_{}", ov.name));
    // A wide test's stack reaches down into the deep stack below it.
    let frame_end = ov_toml::frame_end(prog, g.function(va), ov, noreturn);
    let dead = (if wide { DEEP_STACK } else { STACK }, ESP0 - t::ESP_SHIFT + frame_end);
    // ecx and edx are scratch, but what a function that keeps its frame leaves in them can
    // reach memory too (override.h, civ3::push), and one without it keeps the parts later
    // code reads.
    let mut gpr = Masks::new();
    if !ov.frame {
        let parts = registers::parse(&ov.keeps_registers);
        let parts_of = [(ECX as i64, parts >> 3 & 7), (EDX as i64, if ov.returns == "edx:eax" { 7 } else { parts >> 6 & 7 })];
        for (r, part) in parts_of {
            if part != 7 {
                gpr.insert(r, registers::part_bits(part) as i64);
            }
        }
        // A result in ST(0), or none, leaves nothing in eax that callers read, and a bool
        // in al or a word in ax the rest of it (overrides.toml).
        match ov.returns.as_str() {
            "st0" | "none" => {
                gpr.insert(EAX as i64, 0);
            }
            "al" => {
                gpr.insert(EAX as i64, 0xFF);
            }
            "ax" => {
                gpr.insert(EAX as i64, 0xFFFF);
            }
            _ => {}
        }
    }
    let x87_args = args_.iter().any(|(w, _)| matches!(w, Where::Reg("st0" | "cw")));
    assert!(
        has_x87 || !(ov.returns == "st0" || ov.precision != [53] || x87_args),
        "{path_text}: [{}] takes or returns its result or sets a precision or rounding for the x87, which its code does not use",
        ov.name
    );
    let opts = OPT_FUNC | OPT_NO_DEMAND | if has_x87 { OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL } else { 0 };
    // A test for each precision control, from the same states otherwise: of the recompiled
    // function, with the hand-written one's as its variant (Test.redirect), which runs
    // against the same runs of the original. The original is called through a slot, which
    // the variant's calls take to the hand-written function's copy, the address it is bound
    // to.
    let original = g.root_copy(va);
    let init = globals_init(init.items);
    let slots_con = import_slots(slots);
    let sites_con = answer_sites_init(sites_table);
    let st0 = args_.iter().any(|(w, _)| *w == Where::Reg("st0")) as i64;
    let nstates = enumerated + if ov.states != 0 { ov.states } else if files_process { WORLD_STATES } else { RANDOM_STATES };
    let mut out = Vec::with_capacity(2 * ov.precision.len());
    for bits in &ov.precision {
        let many = ov.precision.len() > 1;
        let ret = format!("R_{}{}", original.name, if many { format!("_{bits}") } else { String::new() });
        let mut lines = lines!["popfd"];
        lines.extend(t::save_esp(true));
        lines.push(format!("mov dword ptr [{}], offset {}", hb(SLOT_CALL), original.name));
        lines.push(format!("call dword ptr [{}]", hb(SLOT_CALL)));
        lines.push(format!("{ret}:"));
        lines.extend(t::restore_esp(true));
        lines.push("ret".to_owned());
        let mut all_deps = Vec::with_capacity(deps.len() + 1);
        all_deps.push(own.clone());
        all_deps.extend(deps.iter().cloned());
        let snip = Snippet::with_deps(lines, all_deps).share();
        // As in gen_funcs: a few registers may be in use on entry, and C1 starts clear
        // (QEMU's compares leave it alone). An argument in ST(0) needs it in use.
        let x87 = has_x87.then(|| x87_state(st0, 3, X87Opts { c1: false, exceptions: clears, pc: precision_control(*bits), ..X87Opts::default() }));
        let gen_ = Arc::new(StateGen { cons: vec![init.clone(), slots_con.clone(), sites_con.clone()], x87, df: false, indexed: vec![args.clone()] });
        let at = format!(" against {EXE}:{:08x}{}", ov.entry, if many { format!(" at {bits}-bit precision") } else { String::new() });
        let mut test = Test::new(snip, "overrides", format!("override {}", ov.name), format!("recompiled{at}"), gen_);
        test.masks = popup_masks();
        test.gpr_masks = gpr.clone();
        test.opts = opts;
        test.nstates = nstates as usize;
        test.ret_label = ret;
        test.functions = p.copied.iter().map(|f| (EXE, *f as u32)).collect();
        test.state_key = format!("overrides:{}", ov.name);
        test.dead = Some(dead);
        test.keeps = Some(g.keeps.clone());
        test.big = wide;
        test.limits = limits_of(&ov.name);
        test.places = g.globals_at.clone();
        test.sw_mask = if has_x87 { X87_CONDITIONS | if clears { X87_EXCEPTIONS } else { 0 } } else { 0 };
        let mut variant = test.clone();
        variant.desc = format!("civ3_{}{at}", ov.name);
        variant.variant_of = Some(out.len() + 1);
        variant.redirect = vec![(original.clone(), own.clone())];
        out.push(variant);
        out.push(test);
    }
    Ok(out)
}
