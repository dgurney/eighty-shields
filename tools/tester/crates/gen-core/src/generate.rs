//! Every hand-written function of overrides.toml against
//! the original code, in two tests from the same states; and what the dedicated
//! tests get of it (`Gen`: `prepare`, `copies`, `guest`, `relocated`).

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
use civ3_recomp::frame::Exposure;
use civ3_gen_config::kept::{load_kept, masked_readers, Kept};
use civ3_gen_config::overrides::{self as ov_toml, Override, Overrides};
use civ3_gen_config::registers;
use civ3_gen_stubs::consts::*;
use civ3_gen_stubs::guest::{answer_problem, answer_sites_init, answer_sites_table, guest_snippet, Guest};
use civ3_gen_stubs::tables::{process_files, Tables};
use civ3_gen_world::cx::Places;
use civ3_gen_world::{files, world};
use civ3_recomp::module::{self, Module as GameModule};
use iced_x86::{FlowControl, Mnemonic, OpKind, Register as R};
use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::sync::{Arc, OnceLock};

pub const EXE: &str = "Civ3Conquests.exe";
/// The most bytes of a copy, from a function's first to its last: the tile's
/// get_overlays jumps to the base's `ret 4`, 59 KiB on.
const COPY_MAX: i64 = 0x10000;
const RANDOM_STATES: i64 = 64;
/// The file functions' states (files::make_world) have more to go through.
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

/// The tests whose states run long by design, with limits of their own (the
/// reference's blocks, the lifted code's CPU seconds).
fn limits_of(name: &str) -> Option<(i64, i64)> {
    Some(match name {
        // The land's step, which fills two or three noise maps for each of its maps
        // and may make several (map_generation.rs).
        "map_make_land" => (0x8000000, 120),
        // The Civilopedia's reading of the install's file, line by line through its
        // hundreds of sections (front_end::PEDIA).
        "civilopedia_read" => (0x40000000, 600),
        // The rivers' steps, which trace up to a few rivers of up to 20 edges, each
        // edge weighing the 98 tiles around three ahead of it (map_rivers.rs); the
        // chokepoints' pass, which searches paths between the tiles around each land
        // tile of a river-world, and the regions' walks over a terrain-map's landmasses.
        "map_make_rivers" | "map_river_course" | "map_river_fork" | "map_mark_chokepoints" | "map_make_regions" => (0x8000000, 120),
        // The passes over a whole map the game makes, of 128 tiles at least
        // (objects::SIDE_MIN): the borders' recomputation, which weighs every
        // city's claim on each tile, and the start locations' search of the tiles.
        "territory_recompute_borders" | "scenario_start_locations_from_tiles" | "map_place_scenario_start_locations" => (0x1000000, 30),
        // The bombers' AI, which weighs each tile of its operational range, up to real
        // games' 16 (a square of 33 tiles a side), by its bombardment value and the
        // enemies' air danger there (unit_move.rs), and the air defence's, whose bomber
        // strikes the best of those tiles where no base is better (ai_fleet.cpp).
        "unit_ai_air_bombard" | "unit_ai_air_defence" => (0x1000000, 30),
        // The explosions' shade tables, which fill 15 to 31 tables of 32768 colours,
        // asking jgl's pixel format twice for each (0x0062c090).
        "shade_tables_make" => (0x8000000, 120),
        // The units' art's dimmed tables, which fill four tables of 32768 colours,
        // asking jgl's pixel format twice for each (0x00403d10).
        "unit_art_build_dim_tables" => (0x4000000, 120),
        // A unit's turn, of up to 0x100 steps of its orders or its AI's dispatch, each with its escorters' turns;
        // a group's go-to, whose escorters step after it until their moves run out; and a person's exploration in
        // a network game, an exploration's search of the whole map at each of its moves (unit_orders.cpp).
        "unit_take_turn" | "unit_standing_orders" | "unit_group_turn" => (0x1000000, 30),
        "unit_carry_out_orders" => (0x4000000, 120),
        // A map view's lay-out, which lists each of its pixels (up to 300 by 145, its callers' sizes) among its
        // tile's records, an insertion at each vector's front (map_view_make_surfaces).
        "map_view_lay_out" => (0x8000000, 120),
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

/// `prepare`'s results.
pub struct Prepared {
    pub closure: Vec<i64>,
    pub copied: Vec<i64>,
    /// IAT slot -> import, in the order found.
    pub imports: OrdMap<i64, String>,
    /// The import stubs by name, sorted.
    pub stub_of: Vec<(String, Snip)>,
}

/// What generate() keeps for the tests of one module's functions (the exe's, with the
/// dedicated ones, and jgl.dll's): its program, names and analyses, and what all the
/// tests share (the copies, keyed by their game addresses, which the modules' images
/// keep apart, and the guests).
pub struct Gen<'a> {
    pub reg: &'static Registry,
    pub tables: &'static Tables,
    pub module: &'static GameModule,
    pub prog: &'a Program,
    pub root: PathBuf,
    pub game: Overrides,
    pub test_only: Overrides,
    pub kept: Kept,
    pub reads: registers::Analysis<'a>,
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
    other_import_slots: HashMap<i64, i64>,
    depths: Depths<'a>,
    by_game_entry: HashSet<u32>,
    world_stubbed: HashSet<u32>,
    pointers: HashSet<u32>,
    recompiled: HashMap<u32, String>,
    entry_names: HashMap<u32, String>,
    entry_constants: HashMap<u32, Vec<i64>>,
    /// The module's overrides.toml and its test-only overrides.
    toml_path: PathBuf,
    test_toml_path: PathBuf,
    /// The bytes of each named global and import slot, by its game address.
    named_places: Arc<HashMap<i64, i64>>,
    all_names: Arc<HashMap<String, i64>>,
    noreturn: Arc<HashSet<u32>>,
    /// The module's names at their places in the tester (civ3_names.h, jgl_names.h).
    header: String,
}

/// generate's results.
pub struct Generated {
    pub tests: Vec<Test>,
    /// override copy label -> C++ name.
    pub hand_written: HashMap<String, String>,
    /// copy label -> C++ name of a recompiled function overrides.toml names.
    pub named: HashMap<String, String>,
    pub header: String,
    /// jgl_names.h, the tester's addresses of jgl/overrides.toml's names.
    pub jgl_header: String,
    /// The hand-written functions that the suite has no world of yet (`untested`), that
    /// the filter could pick, with why: (name, why).
    pub untested: Vec<(String, String)>,
    pub masked: Vec<i64>,
    /// Where each named global is: (start, size, name), for the report.
    pub places: Vec<(i64, i64, String)>,
    /// The image's initialised data at its places in the tester: (address, bytes).
    pub image: Vec<(i64, Vec<u8>)>,
}

/// The functions whose addresses `f` takes: pushes as an argument, or stores, of BY_GAME_ENTRY's (a
/// callback a form's list calls, as city_form_queue_fill's mov of city_form_queue_choose, 0x0041de38).
fn pointed(prog: &Program, f: &Function, pointers: &HashSet<u32>, by_game_entry: &HashSet<u32>) -> Vec<u32> {
    let mut out = Vec::new();
    for b in &f.blocks {
        for i in prog.block_insns(b) {
            if i.mnemonic() == Mnemonic::Push && i.len() == 5 && i.op0_kind() == OpKind::Immediate32 {
                let v = i.immediate32();
                if pointers.contains(&v) || by_game_entry.contains(&v) {
                    out.push(v);
                }
            } else if i.mnemonic() == Mnemonic::Mov && i.op_count() == 2 && i.op1_kind() == OpKind::Immediate32 {
                let v = i.immediate32();
                if by_game_entry.contains(&v) {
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
    /// The module's file, whose name labels its copies.
    pub fn exe(&self) -> &'static str {
        self.module.file
    }

    /// `<prefix>_<name>`, the C++ name of a function of the module's overrides.toml.
    fn cxx(&self, name: &str) -> String {
        format!("{}_{name}", self.module.prefix)
    }

    /// Takes over what `other`'s tests made that every test shares.
    fn take_shared(&mut self, other: &mut Gen) {
        self.copies = std::mem::take(&mut other.copies);
        self.guests = std::mem::take(&mut other.guests);
        self.hand_written = std::mem::take(&mut other.hand_written);
        self.named = std::mem::take(&mut other.named);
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

    fn info(&mut self, f: i64) -> Arc<FunctionInfo> {
        if let Some(i) = self.infos.get(&f) {
            return i.clone();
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
        info
    }

    /// `prepare`: the functions `roots` call, copied or stubbed. `own` are stubs of a
    /// dedicated test's own (entry -> tag and guest), of functions that only its tests
    /// reach, for which it sets up a world (flc.rs). `globals` are the override's, for
    /// its import calls.
    pub fn prepare(&mut self, roots: &[i64], name: &str, globals: &[(String, String)], own: &[(i64, String, Guest)]) -> Prepared {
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
        let imports = self.import_calls(name, globals, &copied);
        for f in &copied {
            self.info(*f);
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
                // `remark` (0x0058a900) temporarily pops its return address into a global to prepend
                // an argument in front of varargs, then pushes it back and returns at depth 0.
                let ok = (!called.contains(f) && p == "returns through another stack slot")
                    || (roots.contains(f) && p == "pops its return address");
                assert!(ok, "override {name}: the tester cannot copy {f:08x} ({p})");
            }
            // The stub has the label O_<entry>; a stubbed function's own copy P_<entry>,
            // under its entry's key negated.
            let key = if is_stub(*f) || roots.contains(f) && self.world_stubbed.contains(&(*f as u32)) { -f } else { *f };
            if let Some(c) = self.copies.get(&key) {
                // An earlier test stubbed it under the label that the copy would have.
                assert!(c.copy_of.is_some(), "{name}: copies {f:08x}, which an earlier test stubs");
            } else {
                let c = copy_snippet(self.exe(), *f, &info, if key < 0 { "P" } else { "O" }, "O").share();
                if key > 0 {
                    if let Some(n) = self.recompiled.get(&(*f as u32)) {
                        self.named.insert(c.name.clone(), self.cxx(n));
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
                let label_ = label(self.exe(), *f, "O");
                let (tag, g): (String, Guest) = match own_of(*f) {
                    Some((_, tag, g)) => (tag.clone(), g.clone()),
                    None => {
                        let tag = tables.stubs.get(f).unwrap().clone();
                        let g = tables.game_stubs.get(&tag).cloned().unwrap_or_else(|| panic!("no game stub {tag}"));
                        (tag, g)
                    }
                };
                if let Some(problem) = answer_problem(answer_reads(&self.reads, *f) as i64, *f, &tag, &g) {
                    panic!("override {name}: its game stub of {problem} (answers.rs)");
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
                    self.named.insert(label_, self.cxx(n));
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
            let g = tables.import_stub(name, &n, &self.globals_at).unwrap_or_else(|| panic!("no stub of the import {n}"));
            stub_of.push((n, self.guest(&label_, &g)));
        }
        Prepared { closure, copied, imports, stub_of }
    }

    /// See [`import_calls`].
    fn import_calls(&self, name: &str, globals: &[(String, String)], funcs: &[i64]) -> OrdMap<i64, String> {
        import_calls(self.prog, self.tables, name, globals, funcs)
    }

    /// The initial bytes of each of `copied`, a later one's over an earlier one's.
    pub fn init_of(&self, copied: &[i64]) -> Vec<(i64, Vec<u8>)> {
        let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
        for f in copied {
            for (a, data) in self.infos[f].globals.iter() {
                init.insert(*a, data.clone());
            }
        }
        init.items
    }

    /// Each import's slot, at its place in the tester, with its stub.
    pub fn slots_of(&self, p: &Prepared) -> Vec<(i64, Snip)> {
        let mut slots = Vec::new();
        for (addr, name) in p.imports.iter() {
            let stub = &p.stub_of.iter().find(|(n, _)| n == name).unwrap().1;
            slots.push((image_place(*addr), stub.clone()));
            if let Some(other) = self.other_import_slots.get(addr) {
                slots.push((image_place(*other), stub.clone()));
            }
        }
        slots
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
/// (gen_funcs::function_info); tail jumps through the sound DLL export table use the
/// audio world's initialized callback slots. Other global jumps would need the game.
pub fn import_calls(prog: &Program, tables: &Tables, name: &str, globals: &[(String, String)], funcs: &[i64]) -> OrdMap<i64, String> {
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
                        panic!("override {name}: {f:08x} calls {}!{}, which has no stub", imp.dll, imp.name);
                    }
                    out.insert(imp.iat as i64, imp.name.clone());
                }
            }
        }
    }
    out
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
/// to read after it returns, as a value or by a push (registers.rs).
fn answer_reads(res: &registers::Analysis, va: i64) -> u64 {
    let v = res.ret.get(&(va as u32)).copied().unwrap_or(0);
    (v >> registers::VALUE_KNOWN | v >> registers::PUSH_KNOWN) & u64::from(registers::ALL) & 7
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
    assert!(bad.is_empty(), "game stubs that answer no declared range (answers.rs): {}", bad.join("; "));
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

/// Whether a filter can match a description, which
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

/// `matching`: the functions of `g`'s module whose tests `pattern` (--filter) can pick.
fn matching(g: &Gen, pattern: &Regex) -> HashSet<String> {
    let mut out = HashSet::new();
    for t in [&g.game, &g.test_only] {
        for ov in t.sorted().filter(|ov| !ov.recompiled && ov.test.is_empty() && !ov.dropped && ov.untested.is_empty()) {
            let at_precision = |who: String, bits: i64| {
                let suffix = if ov.precision.len() > 1 { format!(" at {bits}-bit precision") } else { String::new() };
                format!("{who} against {}:{:08x}{suffix}", g.exe(), ov.entry)
            };
            let hit = pattern.search(&format!("override {}", ov.name))
                || ov.precision.iter().any(|b| pattern.search(&at_precision(g.cxx(&ov.name), *b)) || pattern.search(&at_precision("recompiled".to_owned(), *b)));
            if hit {
                out.insert(ov.name.clone());
            }
        }
    }
    out
}

/// The default of --corpus.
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

/// What `generate` needs: the data of the repository, and the game's programs.
#[allow(clippy::too_many_arguments)]
pub fn generate(reg: &'static Registry, tables: &'static Tables, programs: &[Program], root: &Path, game_dir: &Path, data_dir: &Path, filter: Option<&str>, corpus: &civ3_gen::build::Corpus) -> Generated {
    REGISTRY.set(reg).ok().expect("one registry a run");
    // The real scenarios' records, which the generators take as the base of theirs.
    civ3_gen_checks::real_biq::load(game_dir.to_str().unwrap());
    for m in &reg.modules {
        if let Some(init) = m.init {
            init(game_dir, data_dir);
        }
    }
    let program = |file: &str| programs.iter().find(|p| p.exe == file).unwrap_or_else(|| panic!("no program of {file}"));
    // What the callers of the stubbed functions read of their results: in jgl.dll, its
    // own callers' and the exe's after its indirect calls, which reach jgl's methods.
    let source = civ3_recomp::testlift::discover(game_dir.to_str().unwrap(), EXE).unwrap_or_else(|e| panic!("{}", e.0));
    let reads = registers::analyze(&source, false);
    let foreign = reads.indirect_reads;
    let jgl_source = civ3_recomp::testlift::discover(game_dir.to_str().unwrap(), module::JGL.file).unwrap_or_else(|e| panic!("{}", e.0));
    let jgl_reads = civ3_recomp::registers::analyze_across(&jgl_source, false, foreign);
    let corpus = match corpus {
        civ3_gen::build::Corpus::Paths(paths) => paths.clone(),
        civ3_gen::build::Corpus::Default => default_corpus(root, game_dir),
    };
    let mut g = module_gen(reg, tables, &module::EXE, program(EXE), &source, reads, root, data_dir, corpus.clone());
    let mut j = module_gen(reg, tables, &module::JGL, program(module::JGL.file), &jgl_source, jgl_reads, root, data_dir, corpus);
    // A platform service shared by the exe and jgl uses the same stub in either
    // module's test, whichever module's import table its tester definition uses.
    for (name, (dll, addr)) in g.names.imports.iter() {
        if let Some((other_dll, other)) = j.names.imports.get(name)
            && dll.eq_ignore_ascii_case(other_dll)
        {
            g.other_import_slots.insert(*addr, *other);
            j.other_import_slots.insert(*other, *addr);
        }
    }
    // A name is one function's in both modules (the recompiler's overrides::check_unique,
    // for overrides.toml): the test-only ones' too, which data files name.
    for ov in &j.test_only.items {
        assert!(
            !g.all_names.contains_key(&ov.name) && !g.test_only.items.iter().any(|o| o.name == ov.name),
            "{}: [{}] is a function of the exe's overrides too",
            j.test_toml_path.display(),
            ov.name
        );
    }
    // kept.toml names hand-written functions: one that no overrides.toml has is a
    // function renamed since the stack audit, whose frame's reads would go unread.
    let mut stale: Vec<&String> = g.kept.hand_written.keys().filter(|n| !g.all_names.contains_key(*n) && !j.all_names.contains_key(*n)).collect();
    stale.sort();
    assert!(
        stale.is_empty(),
        "tools/tester/data/kept.toml: [hand-written] has {stale:?}, which no overrides.toml names: rename them with their functions, or rerun the stack audit (docs/re/stack.md)"
    );
    // One name per address, in overrides.toml, the metadata, the generators' tables
    // and the hand-written code (the recompiler's unique.rs, `recomp names`).
    civ3_recomp::unique::check(root, &[(0, &source.img), (1, &jgl_source.img)]).unwrap_or_else(|e| panic!("{}", e.0));
    let masked = masked_readers(root);
    let pattern = filter.map(Regex::new);
    // A filtered run makes a dedicated test only if the filter can pick it: the others'
    // files would be read for nothing.
    let sides = filter.is_none_or(sides_possible);
    let dedicated_on = |group: &str| sides || pattern.as_ref().is_none_or(|p| p.search(group));
    let mut tests: Vec<Test> = Vec::new();
    let mut untested = Vec::new();
    module_tests(&mut g, pattern.as_ref(), &mut tests, &mut untested);
    // dcl, flc, text, pcx, in `DEDICATED`'s order: each makes tests whichever others
    // are made.
    for group in crate::registry::DEDICATED {
        if !dedicated_on(group) {
            continue;
        }
        let d = reg.dedicated(group).unwrap_or_else(|| panic!("no module makes the {group} test"));
        add(&mut tests, (d.make)(&mut g));
    }
    // jgl.dll's after all of the exe's, whose states stay what they were.
    j.take_shared(&mut g);
    module_tests(&mut j, pattern.as_ref(), &mut tests, &mut untested);
    // Every state starts from the images' initialised data (ImageData).
    for t in &mut tests {
        t.opts |= OPT_IMAGE;
    }
    let mut places = Vec::new();
    let mut image = Vec::new();
    for m in [&g, &j] {
        places.extend(m.globals_at.iter().map(|(n, a)| (*a, m.names.sizes.get(n).copied().unwrap_or(4), n.clone())));
        image.extend(m.image.spans.iter().map(|(a, data)| (image_place(*a), data.clone())));
    }
    Generated { tests, hand_written: j.hand_written, named: j.named, header: g.header, jgl_header: j.header, untested, masked, places, image }
}

/// The tests of `g`'s module's hand-written functions and its test-only ones, those that
/// `pattern` can pick, in their entries' order; and those of them that have no world yet
/// (`untested`), which `untested` gets with why.
fn module_tests(g: &mut Gen, pattern: Option<&Regex>, tests: &mut Vec<Test>, untested: &mut Vec<(String, String)>) {
    let picked = pattern.map(|p| matching(g, p));
    let order: Vec<(bool, u32)> = g.game.sorted().map(|ov| (true, ov.entry)).chain(g.test_only.sorted().map(|ov| (false, ov.entry))).collect();
    for (is_game, va) in order {
        let table = if is_game { &g.game } else { &g.test_only };
        let ov = table.get(va).unwrap().clone();
        if !ov.untested.is_empty() && pattern.is_none_or(|p| p.search(&format!("override {}", ov.name))) {
            untested.push((ov.name.clone(), ov.untested.clone()));
        }
        if ov.recompiled || !ov.test.is_empty() || ov.dropped || !ov.untested.is_empty() || picked.as_ref().is_some_and(|p| !p.contains(&ov.name)) {
            continue;
        }
        let path = if is_game { g.toml_path.clone() } else { g.test_toml_path.clone() };
        let made = override_tests(g, &ov, &path, false);
        add(tests, made);
        // Its crash test: states of crash_args, on which the original crashes, each of which must trap on both sides
        // as it does (Test::traps).
        if !ov.crash_args.is_empty() {
            let crashing = Override { args: ov.crash_args.clone(), crash_args: Vec::new(), ..ov.clone() };
            let made = override_tests(g, &crashing, &path, true);
            add(tests, made);
        }
    }
}

/// The Gen of a module: its overrides.toml and its test-only ones, its names at their
/// places in the tester, its image's data and what the suite asks of the
/// recompiler's analyses of its code, checked.
#[allow(clippy::too_many_arguments)]
fn module_gen<'a>(
    reg: &'static Registry,
    tables: &'static Tables,
    module: &'static GameModule,
    prog: &'a Program,
    source: &'a civ3_recomp::cfg::Program,
    reads: registers::Analysis<'a>,
    root: &Path,
    data_dir: &Path,
    corpus: Vec<String>,
) -> Gen<'a> {
    let img = &prog.img;
    check_fits(img);
    let areas = civ3_recomp::libraries::load_areas_of(module).unwrap_or_else(|e| panic!("{}", e.0));
    let crt = civ3_recomp::libraries::crt(&areas);
    let read_sites: HashMap<i64, Vec<(i64, bool)>> = registers::read_sites(&reads, crt).items.into_iter().map(|(k, v)| (k as i64, v)).collect();
    let toml_path = ov_toml::module_toml(root, module);
    let test_toml_path = ov_toml::test_toml_of(root, module);
    let game = ov_toml::load(&toml_path);
    let test_only = if test_toml_path.exists() { ov_toml::load(&test_toml_path) } else { Overrides::empty() };
    ov_toml::check_test_only_of(root, module, &game, &test_only);
    // Only jgl.dll's hand-written functions may wait for a world: they may land before the
    // tester can make their states, checked by the shadow check and the golden master
    // meanwhile (#369's decisions), which have no test-only function. Every function of
    // the exe has its tests.
    for (path, t, game_side) in [(&toml_path, &game, true), (&test_toml_path, &test_only, false)] {
        if let Some(ov) = t.items.iter().find(|ov| !ov.untested.is_empty() && (module.is_exe() || !game_side || ov.recompiled || !ov.test.is_empty())) {
            panic!("{}: [{}] is untested, which only a hand-written function of jgl/overrides.toml without a dedicated test can be", path.display(), ov.name);
        }
    }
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
    let kept_bytes = frames.read.iter().map(|(va, ranges)| (*va, ranges.iter().flat_map(|(o, n)| *o..*o + *n).collect())).collect();
    let exposure = Exposure::new(source, kept_bytes, ends.into_iter().collect());
    let names = ov_toml::module_names(root, module, img);
    let all_names: HashMap<String, i64> = game.items.iter().map(|ov| (ov.name.clone(), ov.entry as i64)).collect();
    // The copies take the copies of these instead of the game's (BY_GAME_ENTRY).
    let by_game_entry: HashSet<u32> = BY_GAME_ENTRY.iter().filter_map(|n| names.entries.get(&(*n).to_owned()).copied()).collect();
    // The flc test's world stubs these (flc::stubs()), whose stubs keep O_<entry>: where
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
    let globals_at: Arc<Places> = Arc::new(names.globals.iter().map(|(n, a)| (n.clone(), image_place(*a))).collect());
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
            h.imports.insert(n.clone(), (dll.clone(), image_place(*a)));
        }
        for (n, e) in names.entries.iter() {
            h.entries.insert(n.clone(), *e);
        }
        // The tokens of the proven waits, as the game's build proves them.
        h.tokens = civ3_recomp::overrides::check_waits(source, game.items.iter()).unwrap_or_else(|e| panic!("{}: {}", toml_path.display(), e.0));
        ov_toml::header_in(&h, "the tester's addresses", module.prefix)
    };
    Gen {
        other_import_slots: HashMap::new(),
        reg,
        tables,
        module,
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
        globals_at,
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
        toml_path,
        test_toml_path,
        named_places: Arc::new(named_places),
        all_names: Arc::new(all_names),
        noreturn: Arc::new(noreturn),
        header,
    }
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

/// The functions that a test copies besides its tested function, by name, for the bases
/// of its arguments' and globals' kinds (`has`), in the order they join its roots: the
/// functions of printf's and scanf's table of conversions (cfltcvt-table), which the code
/// reaches only through it; the game's methods that a world's tiles hold in their vtable
/// (map-world); and each of registry::COPY_SLOTS' slots' methods, with whether the test
/// has a kind that needs them. `civ3-tester draws` asks it too.
pub fn copied_methods<'r>(
    reg: &'r Registry,
    has: &dyn Fn(&str) -> bool,
) -> (Vec<&'static str>, Vec<&'static str>, Vec<(&'static str, &'r Vec<&'static str>, bool)>) {
    let table = if has("cfltcvt-table") { CFLTCVT_TABLE.to_vec() } else { Vec::new() };
    let tiles = if has("map-world") {
        world::TILE_WORLD_SLOTS.iter().map(|(_, n)| n.strip_prefix("copy:").unwrap_or(n)).collect()
    } else {
        Vec::new()
    };
    let slots = COPY_SLOTS
        .iter()
        .map(|slot| {
            let (names, bases) = reg.copies.get(slot).unwrap();
            (*slot, names, bases.iter().any(|b| has(b)))
        })
        .collect();
    (table, tiles, slots)
}

/// The tests of `ov`, or with `crash` of its crash_args' states (its args here), each of which must trap.
fn override_tests(g: &mut Gen, ov: &Override, path: &Path, crash: bool) -> Vec<Test> {
    let tag = if crash { "_crash" } else { "" };
    let (reg, tables, prog) = (g.reg, g.tables, g.prog);
    let (named_places, all_names, noreturn) = (g.named_places.clone(), g.all_names.clone(), g.noreturn.clone());
    let (named_places, all_names, noreturn) = (&*named_places, &*all_names, &noreturn);
    let img = &prog.img;
    let va = ov.entry as i64;
    let path_text = path.to_string_lossy();
    let args_ = parse_args(reg, tables, ov, &path_text, &g.globals_at);
    let has = |p: &dyn Fn(&Kind) -> bool| args_.iter().any(|(_, k)| p(k));
    let entries = |names: &[&str]| -> Vec<i64> { names.iter().map(|n| *all_names.get(*n).unwrap_or_else(|| panic!("override {}: no function {n}", ov.name))).collect() };
    let (table, tile_slots, slots) = copied_methods(reg, &|base| has(&|k| k.base == base));
    let (table, tile_methods) = (entries(&table), entries(&tile_slots));
    let mut slot_methods: Vec<(&'static str, &Vec<&'static str>, Vec<i64>)> =
        slots.into_iter().map(|(slot, names, on)| (slot, names, if on { entries(names) } else { Vec::new() })).collect();
    let mut roots = vec![va];
    let mut seen: HashSet<i64> = roots.iter().copied().collect();
    for f in table.iter().chain(&tile_methods).chain(slot_methods.iter().flat_map(|s| s.2.iter())) {
        if seen.insert(*f) {
            roots.push(*f);
        }
    }
    let mut p = g.prepare(&roots, &ov.name, &ov.globals, &[]);
    // The territory's methods (the map's tile lookups and the tiles' setters, which it calls through their vtables)
    // where the copies recompute the borders though no kind asked for them (gen-cities' territory borders_world).
    if let Some(borders) = all_names.get("territory_recompute_borders").copied()
        && p.copied.contains(&borders)
        && let Some(s) = slot_methods.iter_mut().find(|s| s.0 == "territory" && s.2.is_empty())
    {
        s.2 = entries(s.1);
        let added: Vec<i64> = s.2.iter().copied().filter(|f| seen.insert(*f)).collect();
        if !added.is_empty() {
            roots.extend(added);
            p = g.prepare(&roots, &ov.name, &ov.globals, &[]);
        }
    }
    // The stubs its copies reach, for the report (#394): a root is copied, not stubbed.
    let calls = targets(g.function(va));
    let reached_stubs: Vec<(u32, bool)> =
        p.closure.iter().filter(|f| tables.stubs.contains(f) && !roots.contains(f)).map(|f| (*f as u32, calls.contains(&(*f as u32)))).collect();
    // The callbacks: of the kinds, of a command world, of the import stubs and of the
    // game stubs reached, sorted.
    let mut wanted: Vec<&'static str> = Vec::new();
    for (_, k) in &args_ {
        k.callbacks(&mut wanted);
    }
    if COMMAND_WORLDS.contains(&ov.name.as_str()) {
        parse_kind(reg, tables, "command-unit").callbacks(&mut wanted);
    }
    for (n, _) in &p.stub_of {
        wanted.extend(tables.import_stub(&ov.name, n, &g.globals_at).unwrap().callbacks.iter().map(|c| crate::kinds::intern(c)));
    }
    for f in &p.closure {
        if let Some(n) = tables.stubs.get(f) {
            let gs = tables.game_stubs.get(n).unwrap_or_else(|| panic!("no game stub {n}"));
            wanted.extend(gs.callbacks.iter().map(|c| crate::kinds::intern(c)));
        }
    }
    // A goody hut's, where its copies take one (gen-units' finds, which makes what it reads that no world made).
    if all_names.get("player_take_goody_hut").is_some_and(|hut| p.copied.contains(hut)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::HUT_GUESTS);
    }
    // The popup form's, where its copies move a unit (gen-moves' move_popup).
    if all_names.get("unit_move").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::MOVE_GUESTS);
    }
    // A player's answers to a city's taking, where its copies take one (gen-moves' finds).
    if all_names.get("player_capture_city").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::TAKE_GUESTS);
    }
    // A civilization's free techs, where its copies unlock a tech (gen-moves' unlock_world).
    if all_names.get("player_unlock_technology").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::UNLOCK_GUESTS);
    }
    // A civilization's adjective and noun, where its copies raze a city (gen-moves' raze_answers).
    if all_names.get("city_raze").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::RAZE_GUESTS);
    }
    // A city's citizens put to work again, where its copies remove some or found a city (gen-moves' population_answers).
    if ["city_remove_population", "player_create_city"].iter().any(|n| all_names.get(*n).is_some_and(|f| p.copied.contains(f))) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::POPULATION_GUESTS);
    }
    // The new city's methods that a founding's set-up calls, where its copies found one (gen-moves' founding_world).
    if all_names.get("player_create_city").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::FOUNDING_GUESTS);
    }
    // The owners' hashes of the buildings that cost them nothing, where its copies add or remove one (gen-cities'
    // improvement_world).
    if all_names.get("city_add_or_remove_improvement").is_some_and(|f| p.copied.contains(f)) {
        wanted.extend(civ3_gen_stubs::marks::unit_move::IMPROVEMENT_GUESTS);
    }
    wanted.sort_unstable();
    wanted.dedup();
    let mut callbacks: Vec<(&'static str, Snip)> = Vec::with_capacity(wanted.len());
    for n in &wanted {
        let c = tables.callbacks.get(&(*n).to_owned()).unwrap_or_else(|| panic!("no callback {n}"));
        callbacks.push((*n, g.guest(&format!("C_{n}"), c)));
    }
    // The slots whose copies are of functions the other tests stub (the audio's; the map's
    // queries', map_slots.rs), which take their copies, not their stubs.
    let stubbed_slot_roots: Vec<i64> =
        slot_methods.iter().filter(|s| matches!(s.0, "audio" | "map_slots")).flat_map(|s| s.2.iter().copied()).collect();
    let mut close_roots = vec![va];
    close_roots.extend(stubbed_slot_roots.iter().copied());
    let mut deps = g.closure_copies(&p.closure, &close_roots);
    deps.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
    deps.extend(callbacks.iter().map(|(_, s)| s.clone()));
    // The indirect calls of its copies whose callers read their results, where a generic
    // callback must not be reached.
    let sites: Vec<(i64, Snip)> = p.copied.iter().map(|f| (*f, g.copies.get(&-f).unwrap_or_else(|| &g.copies[f]).clone())).collect();
    let sites_table = answer_sites_table(&format!("A_{}{tag}", ov.name), &sites, &g.read_sites).share();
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
                    init.insert(image_place(v), text);
                    data[o..o + 4].copy_from_slice(&(image_place(v) as u32).to_le_bytes());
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
            init.insert(where_, (image_place(v) as u32).to_le_bytes().to_vec());
            init.insert(image_place(lo), g.image.read(img, lo, hi - lo));
        }
    }
    let stubbed = p.closure.iter().any(|f| tables.stubs.contains(f));
    let thread = stubbed || !p.imports.is_empty();
    // The game's code runs after the start-up's _mtinitlocks, which has the lock table's
    // static locks: without lock 0x11, which guards the table, _lock would make the
    // critical section of the lock it takes under a lock it makes first, for ever. The C
    // runtime's own tests set the table themselves.
    let in_crt = g.crt.0 <= ov.entry && ov.entry < g.crt.1;
    // jgl.dll links a C runtime of its own, whose lock table its overrides.toml names
    // once a test copies code of that runtime that enters a critical section (its _lock):
    // without it the copies take none.
    let locks = g.names.globals.get(&"_locktable".to_owned()).copied();
    let enters = |f: i64| {
        g.function(f).blocks.iter().flat_map(|b| prog.block_insns(b)).any(|i| {
            i.flow_control() == FlowControl::IndirectCall
                && i.memory_base() == R::None
                && prog.import_at((i.memory_displacement64() as i64 & M32) as u32).is_some_and(|m| m.name == "EnterCriticalSection")
        })
    };
    let runtime_locks = p.copied.iter().any(|f| g.crt.0 as i64 <= *f && *f < g.crt.1 as i64 && enters(*f));
    assert!(
        locks.is_some() || !(thread && !in_crt && runtime_locks),
        "{path_text}: [{}] copies the C runtime's locks, which need its _locktable, which [globals] does not name",
        ov.name
    );
    if let Some(table) = locks.filter(|_| thread && !in_crt) {
        for n in files::STATIC_LOCKS {
            let slot = table + 4 * n;
            let at = image_place(slot);
            if !init.contains(&at) {
                init.insert(at, (image_place(img.u32(slot)) as u32).to_le_bytes().to_vec());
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
    // The copies of a unit's move and of a goody hut's taking, where the test has them, by which gen-units' hooks know
    // to make what they read (finds, unit_queries' governments).
    for name in civ3_gen_stubs::marks::unit_move::KNOWN_COPIES {
        if let Some(f) = all_names.get(name).filter(|f| p.copied.contains(f))
            && let Some(c) = g.copies.get(f)
        {
            guests.insert(format!("copy:{name}"), c.clone());
        }
    }
    // The copies of the Civilopedia's links, by which gen-ui's hook knows to make the Civilopedia they read.
    for name in civ3_gen_stubs::marks::civilopedia::LINK_COPIES {
        if let Some(f) = all_names.get(name).filter(|f| p.copied.contains(f))
            && let Some(c) = g.copies.get(f)
        {
            guests.insert(format!("copy:{name}"), c.clone());
        }
    }
    for (n, f) in CFLTCVT_TABLE.iter().zip(&table) {
        guests.insert(format!("copy:{n}"), g.copies[f].clone());
    }
    for (n, f) in tile_slots.iter().zip(&tile_methods) {
        guests.insert(format!("copy:{n}"), g.copies[f].clone());
    }
    for (slot, names, vas) in &slot_methods {
        for (n, f) in names.iter().zip(vas) {
            // The audio policy's and the map's queries' are roots of their own.
            let c = if matches!(*slot, "audio" | "map_slots") { g.root_copy(*f) } else { g.copies[f].clone() };
            guests.insert(format!("copy:{n}"), c);
        }
    }
    let mut pointed_at: Vec<u32> = Vec::new();
    for f in &p.copied {
        pointed_at.extend(pointed(prog, g.function(*f), &g.pointers, &g.by_game_entry));
    }
    pointed_at.sort_unstable();
    pointed_at.dedup();
    let pointed: Vec<(i64, Snip)> = pointed_at.iter().map(|t| (*t as i64, g.copies[&(*t as i64)].clone())).collect();
    let wide_kind = |b: &str| b == "map" || reg.kinds.get(b).is_some_and(|(_, d)| d.wide);
    let wide = ov.heap > DATA_SIZE / 2 || args_.iter().any(|(_, k)| wide_kind(k.base)) || COMMAND_WORLDS.contains(&ov.name.as_str());
    let is_game = *path == g.toml_path;
    let rec = ranges::record();
    let arg_texts: Vec<&str> = ov.args.iter().map(String::as_str).collect();
    let global_texts: Vec<&str> = ov.globals.iter().map(|(n, _)| n.as_str()).collect();
    let inputs = ranges::inputs(&arg_texts, &global_texts, ov.thread.len(), ov.world.len());
    let input_sizes = ranges::input_sizes(arg_texts.len(), &global_texts, ov.thread.len(), ov.world.len(), |n| g.names.sizes.get(&n.to_owned()).copied());
    let mut spec = Spec::new(args_.clone(), g.globals_at.clone());
    spec.thread = thread;
    spec.recorded = recorded;
    spec.guests = Arc::new(guests);
    spec.files = files_process;
    spec.heap_size = if ov.heap != 0 { ov.heap } else { HEAP_SIZE };
    spec.pointed = pointed;
    spec.wide = wide;
    spec.failures = in_crt;
    spec.rec = rec;
    spec.name = if is_game { ov.name.clone() } else { String::new() };
    spec.inputs = inputs;
    spec.input_sizes = input_sizes;
    let (args, enumerated) = make_args(reg, spec);
    // The hand-written function's test calls a copy of its own, whose entry the lifted
    // side replaces with the hand-written function.
    let own = copy_snippet(g.exe(), va, &g.infos[&va], &format!("H_{}{tag}", ov.name), "O").share();
    g.hand_written.insert(own.name.clone(), g.cxx(&format!("tested_{}", ov.name)));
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
        let ret = format!("R_{}{}{tag}", original.name, if many { format!("_{bits}") } else { String::new() });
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
        // As in gen_funcs: a few registers may be in use on entry, and C1 starts clear.
        // An argument in ST(0) needs ST(0) in use.
        let x87 = has_x87.then(|| x87_state(st0, 3, X87Opts { c1: false, exceptions: clears, pc: precision_control(*bits), ..X87Opts::default() }));
        let gen_ = Arc::new(StateGen { cons: vec![init.clone(), slots_con.clone(), sites_con.clone()], x87, df: false, indexed: vec![args.clone()] });
        let at = format!(
            " against {}:{:08x}{}{}",
            g.exe(),
            ov.entry,
            if many { format!(" at {bits}-bit precision") } else { String::new() },
            if crash { " where the original crashes" } else { "" }
        );
        let mut test = Test::new(snip, "overrides", format!("override {}", ov.name), format!("recompiled{at}"), gen_);
        test.masks = popup_masks();
        test.gpr_masks = gpr.clone();
        test.opts = opts;
        test.nstates = nstates as usize;
        test.ret_label = ret;
        test.functions = p.copied.iter().map(|f| (g.exe(), *f as u32)).collect();
        test.stubbed = reached_stubs.clone();
        test.state_key = format!("overrides:{}{tag}", ov.name);
        test.traps = crash;
        test.dead = Some(dead);
        test.keeps = Some(g.keeps.clone());
        test.big = wide;
        // A test whose copies recompute the borders, a pass over the whole map, the recompute's own limits at least.
        let borders = all_names.get("territory_recompute_borders").is_some_and(|b| p.copied.contains(b));
        test.limits = match (limits_of(&ov.name), borders.then(|| limits_of("territory_recompute_borders")).flatten()) {
            (Some(a), Some(b)) => Some((a.0.max(b.0), a.1.max(b.1))),
            (a, b) => a.or(b),
        };
        test.places = g.globals_at.clone();
        test.sw_mask = if has_x87 { X87_CONDITIONS | if clears { X87_EXCEPTIONS } else { 0 } } else { 0 };
        let mut variant = test.clone();
        variant.desc = format!("{}{at}", g.cxx(&ov.name));
        variant.variant_of = Some(out.len() + 1);
        variant.redirect = vec![(original.clone(), own.clone())];
        out.push(variant);
        out.push(test);
    }
    out
}
