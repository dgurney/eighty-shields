//! The guest's layout, the state generators' common draws, and
//! what a test is. `Test::states` hands a test's states out one at a time,
//! each straight from its generator: the driver takes them from there, in
//! the thread that runs them, without a wire between.

use crate::random::Random;
use crate::state::{signed_hex, State, M32 as M32_};
use iced_x86::{Mnemonic, Register};
use std::collections::{BTreeMap, HashMap, HashSet};
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;

pub const M32: i64 = M32_;

pub const CODE_BASE: i64 = 0x30000000;
pub const DATA: i64 = 0x20000000;
pub const DATA_SIZE: i64 = 0x10000;
pub const FIXED_SLOTS_END: i64 = 0x180;
// The stubs' memo of their answers (gen-stubs' consistent.rs): the address of MEMO_ENTRIES entries, each a
// question's key (never 0, an empty entry's) and its answer, which a state places last; 0 for none. And how many it
// holds. Its contents follow the calls, which the call log compares, so the comparisons leave it out.
pub const MEMO_AT: i64 = DATA + 0x64;
pub const MEMO_COUNT: i64 = DATA + 0x68;
pub const MEMO_ENTRIES: i64 = 0x80;
pub const MEMO_SIZE: i64 = 8 * MEMO_ENTRIES;
pub const ABS: i64 = 0x21000000;
pub const ABS_SIZE: i64 = 0x900000;
pub const IMAGE_BASE: i64 = 0x400000;
pub const OUT: i64 = 0x22000000;
pub const OUT_SIZE: i64 = 0x1000;
pub const STACK: i64 = 0x2EFF8000;
pub const STACK_SIZE: i64 = 0x18000;
pub const ESP0: i64 = 0x2F008000;
pub const FS_BASE: i64 = OUT + 0x800;
pub const REGIONS: [(i64, i64); 4] = [(DATA, DATA_SIZE), (ABS, ABS_SIZE), (OUT, OUT_SIZE), (STACK, STACK_SIZE)];
pub const BIG: i64 = 0x24000000;
pub const BIG_SIZE: i64 = 0x1000000;
pub const DEEP_STACK: i64 = STACK - 0xF8000;
// jgl.dll's image (0x7c000 bytes at 0x10000000) in the tester, as the exe's is in ABS:
// each of its addresses at a fixed distance from the game's (jgl_place).
pub const JGL_BASE: i64 = 0x10000000;
pub const JGL: i64 = 0x21A00000;
pub const JGL_SIZE: i64 = 0x80000;
// The flc test's mark (DATA + 0x160): the shared stubs of the palette's constructor and the FLC player's attach
// (gen-dedicated's flc::stubs, which every world calls) do as the game's only in a world that holds it, and
// fail elsewhere. Next to it the jgl palette the constructor gives; the attach gives the player the sprite at
// FLC_WORLD_SPRITE, in BIG.
pub const FLC_WORLD_MARK: i64 = 0x20000160;
pub const FLC_WORLD_MAGIC: i64 = 0x464C4357;
pub const FLC_WORLD_SPRITE: i64 = BIG + 0x24;
pub const DEEP_STACK_SIZE: i64 = 0xF8000;

pub const EAX: usize = 0;
pub const ECX: usize = 1;
pub const EDX: usize = 2;
pub const EBX: usize = 3;
pub const ESP: usize = 4;
pub const EBP: usize = 5;
pub const ESI: usize = 6;
pub const EDI: usize = 7;
pub const REG_NAMES: [&str; 8] = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"];

pub const OPT_X87: i64 = 1;
pub const OPT_NAN_ANY: i64 = 4;
pub const OPT_FUNC: i64 = 64;
pub const OPT_FP_FILL: i64 = 128;
pub const OPT_SMALL_FILL: i64 = 256;
pub const OPT_TRAPS: i64 = 512;
pub const OPT_NO_DEMAND: i64 = 2048;
pub const OPT_COVER: i64 = 4096;
pub const OPT_IMAGE: i64 = 8192;

pub const SW_CC: i64 = 0x4500;
pub const SW_ALL_CC: i64 = 0x4700;
pub const SW_C2: i64 = 0x0400;

pub const CF: i64 = 0x1;
pub const PF: i64 = 0x4;
pub const AF: i64 = 0x10;
pub const ZF: i64 = 0x40;
pub const SF: i64 = 0x80;
pub const DF: i64 = 0x400;
pub const OF: i64 = 0x800;
pub const IF: i64 = 0x200;
pub const IOPL: i64 = 0x3000;
pub const NT: i64 = 0x4000;
pub const AC: i64 = 0x40000;
pub const ID: i64 = 0x200000;
pub const EFLAGS_COMPARED: i64 = M32 & !AF;

/// A set of the five modelled flags, as `undef` and CC_FLAGS use them.
pub type FlagSet = u8;
pub const U_CF: FlagSet = 1;
pub const U_PF: FlagSet = 2;
pub const U_ZF: FlagSet = 4;
pub const U_SF: FlagSet = 8;
pub const U_OF: FlagSet = 16;

pub const CCS: [&str; 16] = ["o", "no", "b", "ae", "e", "ne", "be", "a", "s", "ns", "p", "np", "l", "ge", "le", "g"];

pub fn cc_flags(cc: &str) -> FlagSet {
    match cc {
        "o" | "no" => U_OF,
        "b" | "ae" => U_CF,
        "e" | "ne" => U_ZF,
        "be" | "a" => U_CF | U_ZF,
        "s" | "ns" => U_SF,
        "p" | "np" => U_PF,
        "l" | "ge" => U_SF | U_OF,
        "le" | "g" => U_ZF | U_SF | U_OF,
        _ => panic!("no condition {cc}"),
    }
}

pub const SLOT_SETCC: i64 = OUT;
pub const SLOT_FLAGS: i64 = OUT + 0x10;
pub const SLOT_FLAGS2: i64 = OUT + 0x14;
pub const SLOT_BRANCH: i64 = OUT + 0x20;
pub const SLOT_ADC: i64 = OUT + 0x24;
pub const SLOT_SBB: i64 = OUT + 0x28;
pub const SLOT_RCR: i64 = OUT + 0x2C;
pub const SLOT_SETCC2: i64 = OUT + 0x30;
pub const SLOT_ESP_SAVE: i64 = OUT + 0x40;
pub const SLOT_ESP: i64 = OUT + 0x44;
pub const SLOT_AX: i64 = OUT + 0x48;
pub const SLOT_CALL: i64 = OUT + 0x4C;
pub const SLOT_CHOICES_VBTABLES: i64 = OUT + 0x50;
pub const SLOT_POPUP_CHOICES: i64 = OUT + 0x100;
pub const POPUP_CHOICES_MAX: i64 = 32;
pub const SLOT_POPUP_VTABLE: i64 = OUT + 0x200;
pub const SLOT_GOODS: i64 = OUT + 0x380;

/// Where the overrides suite keeps the exe's address `a`. The instruction suites
/// (forms, funcs) put every other absolute operand, jgl.dll's too, into ABS's first
/// 64 KiB, where it reads the fill.
pub fn game_place(a: i64) -> i64 {
    if (IMAGE_BASE..IMAGE_BASE + ABS_SIZE).contains(&a) { ABS + a - IMAGE_BASE } else { ABS + (a & 0xFFFF) }
}

/// Where the overrides suite keeps jgl.dll's address `a`, and the exe's as
/// game_place does.
pub fn image_place(a: i64) -> i64 {
    if (JGL_BASE..JGL_BASE + JGL_SIZE).contains(&a) { JGL + a - JGL_BASE } else { game_place(a) }
}

/// The fixed regions of the tests without the BIG region and of those with it. A region's
/// fill follows from the words of the regions before it (engine's memory.rs), so jgl's
/// image comes last in both, and the others' fills are what they were before it.
pub fn layouts() -> [Vec<(u32, u32)>; 2] {
    let small: Vec<(u32, u32)> = REGIONS.iter().map(|(b, s)| (*b as u32, *s as u32)).collect();
    let mut big = small.clone();
    big.extend([(BIG as u32, BIG_SIZE as u32), (DEEP_STACK as u32, DEEP_STACK_SIZE as u32)]);
    let mut small = small;
    for l in [&mut small, &mut big] {
        l.push((JGL as u32, JGL_SIZE as u32));
    }
    [small, big]
}

/// The low 32 bits, in hex with `0x`.
pub fn hb(v: i64) -> String {
    format!("0x{:x}", v & M32)
}

pub const EDGE32: [i64; 32] = [
    0, 1, 2, 3, 7, 8, 0x1F, 0x20, 0x21, 0x7F, 0x80, 0x81, 0xFF, 0x100, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 0x10000,
    0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFF80, 0xFFFFFF7F, 0xFFFF8000, 0xFFFF7FFF,
    0x55555555, 0xAAAAAAAA, 0x00FF00FF, 0xFF00FF00,
];

pub fn rand32(rng: &mut Random) -> i64 {
    let r = rng.random();
    let mut v = if r < 0.22 {
        rng.choice(&EDGE32)
    } else if r < 0.37 {
        rng.randint(-20, 20)
    } else if r < 0.5 {
        let bits = rng.choice(&[8u32, 16]);
        let mut v = rng.getrandbits(bits);
        if rng.random() < 0.5 && v >> (bits - 1) != 0 {
            v -= 1 << bits;
        }
        v
    } else if r < 0.6 {
        DATA + rng.randrange_step(0, DATA_SIZE, 4)
    } else {
        let v = rng.getrandbits(32);
        let mut v = v >> rng.choice(&[0, 0, 0, 4, 12, 20, 28]);
        if rng.random() < 0.2 {
            v = -v;
        }
        v
    };
    if rng.random() < 0.08 {
        let last = rng.getrandbits(8);
        v = (v & !0xFF00) | (rng.choice(&[0, 0x80, 0x7F, 0xFF, last]) << 8);
    }
    v & M32
}

pub fn rand_eflags(rng: &mut Random, df: bool) -> i64 {
    let mut v = 0x202;
    for bit in [CF, PF, AF, ZF, SF, OF] {
        if rng.random() < 0.5 {
            v |= bit;
        }
    }
    if df && rng.random() < 0.5 {
        v |= DF;
    }
    v
}

pub fn stack_ptr(rng: &mut Random) -> i64 {
    ESP0 - 0x800 + rng.randrange_step(-0x200, 0x200, 4)
}

pub fn data_target(rng: &mut Random, size: i64) -> i64 {
    let margin = 0x400;
    let mut t = DATA + rng.randrange(margin, DATA_SIZE - margin - size);
    if rng.random() < 0.8 {
        t &= if size > 0 { !(size.min(8) - 1) } else { !0 };
    }
    t
}

/// What ends a state's making early.
#[derive(Debug)]
pub enum GenError {
    /// A state's placements fragmented its region past fitting one more:
    /// `StateGen::make` makes it again from the numbers drawn after it.
    NoRoom(String),
    /// An invariant the state breaks (civ3_gen_checks::invariants), or a value
    /// out of its field's range: the run stops, naming the test and the state.
    Invalid(String),
}

pub type GenResult = Result<(), GenError>;
pub type Con = Arc<dyn Fn(&mut Random, &mut State) -> GenResult + Send + Sync>;
pub type IndexedCon = Arc<dyn Fn(&mut Random, &mut State, usize) -> GenResult + Send + Sync>;

/// A constraint that nothing stops.
pub fn con<F: Fn(&mut Random, &mut State) + Send + Sync + 'static>(f: F) -> Con {
    Arc::new(move |rng, st| {
        f(rng, st);
        Ok(())
    })
}

pub const MAKE_TRIES: usize = 8;

/// Random initial state plus constraints, applied in order. Generators are
/// shared by tests; the state's draws come from the test's own stream.
#[derive(Default, Clone)]
pub struct StateGen {
    pub cons: Vec<Con>,
    pub x87: Option<Con>,
    pub df: bool,
    pub indexed: Vec<IndexedCon>,
}

impl StateGen {
    pub fn new(cons: Vec<Con>) -> Arc<StateGen> {
        Arc::new(StateGen { cons, ..Default::default() })
    }

    pub fn with(cons: Vec<Con>, x87: Option<Con>, df: bool) -> Arc<StateGen> {
        Arc::new(StateGen { cons, x87, df, indexed: Vec::new() })
    }

    /// A state whose random placements left no room for one of them is made
    /// again from the numbers drawn after it, so that the states that fit,
    /// and the tests whose states all do, stay what they were.
    pub fn make(&self, rng: &mut Random, index: usize, st: &mut State) -> GenResult {
        for _ in 0..MAKE_TRIES - 1 {
            match self.make_once(rng, index, st) {
                Err(GenError::NoRoom(_)) => {}
                done => return done,
            }
        }
        self.make_once(rng, index, st)
    }

    fn make_once(&self, rng: &mut Random, index: usize, st: &mut State) -> GenResult {
        st.reset();
        st.seed = rng.getrandbits_u64(64);
        for r in &mut st.regs {
            *r = rand32(rng);
        }
        st.eflags = rand_eflags(rng, self.df);
        st.regs[ESP] = ESP0;
        if let Some(x) = &self.x87 {
            x(rng, st)?;
        }
        for c in &self.cons {
            c(rng, st)?;
        }
        for c in &self.indexed {
            c(rng, st, index)?;
        }
        Ok(())
    }
}

/// A snippet being made: `share` gives the shared one a test takes.
#[derive(Default)]
pub struct Snippet {
    pub lines: Vec<String>,
    /// Assembler label of a callee snippet.
    pub name: String,
    /// Function name the recompiler sees (as from the Ghidra metadata).
    pub symbol: String,
    /// Callees assembled and lifted with this one.
    pub deps: Vec<Snip>,
    /// The targets of its switch jumps, by label, in the order added.
    pub switches: Vec<(String, Vec<String>)>,
    /// (game address of its first byte, offset of its entry, size).
    pub copy_of: Option<(i64, i64, i64)>,
    /// A guest whose traps (ud2) are the checks of its answers.
    pub answers: bool,
    // What assembling it finds. A state's constraints read them as they run.
    pub(crate) index: AtomicU32,
    pub(crate) entry: AtomicU32,
    pub(crate) span: [AtomicU32; 2],
}

pub type Snip = Arc<Snippet>;

impl Snippet {
    pub fn new(lines: Vec<String>) -> Snippet {
        Snippet { lines, ..Default::default() }
    }

    /// A callee, at label `name`.
    pub fn named(lines: Vec<String>, name: &str) -> Snippet {
        Snippet { lines, name: name.to_owned(), ..Default::default() }
    }

    /// A test's own, which calls `deps`.
    pub fn with_deps(lines: Vec<String>, deps: Vec<Snip>) -> Snippet {
        Snippet { lines, deps, ..Default::default() }
    }

    pub fn share(self) -> Snip {
        Arc::new(self)
    }

    /// Its entry, once assembled.
    #[inline]
    pub fn entry(&self) -> i64 {
        self.entry.load(Ordering::Relaxed) as i64
    }

    pub fn span(&self) -> (i64, i64) {
        (self.span[0].load(Ordering::Relaxed) as i64, self.span[1].load(Ordering::Relaxed) as i64)
    }

    pub fn label(&self) -> String {
        format!("S{}", self.index.load(Ordering::Relaxed))
    }

    /// Gives it an entry without assembling it: a comparison's stand-in.
    pub fn set_entry(&self, entry: i64) {
        self.entry.store(entry as u32, Ordering::Relaxed);
    }

    pub(crate) fn placed(&self, index: u32, entry: u32, span: (u32, u32)) {
        self.index.store(index, Ordering::Relaxed);
        self.entry.store(entry, Ordering::Relaxed);
        self.span[0].store(span.0, Ordering::Relaxed);
        self.span[1].store(span.1, Ordering::Relaxed);
    }
}

/// `snip` and its callees, each once, by the object's identity.
fn reachable(snip: &Snip) -> Vec<Snip> {
    let mut out = Vec::new();
    let mut seen = HashSet::new();
    let mut work = vec![snip.clone()];
    while let Some(s) = work.pop() {
        if seen.insert(Arc::as_ptr(&s)) {
            work.extend(s.deps.iter().cloned());
            out.push(s);
        }
    }
    out
}

/// The pages of the code that the test's snippet and its callees were
/// assembled to.
pub fn own_pages(t: &Test) -> Vec<i64> {
    let mut pages = Vec::new();
    for s in reachable(&t.snip) {
        let (lo, hi) = s.span();
        pages.extend((lo & !0xFFF..hi).step_by(0x1000));
    }
    pages.sort_unstable();
    pages.dedup();
    pages
}

/// The copies of game functions among `snip` and its callees, each once.
pub fn copies_of(snip: &Snip) -> Vec<Snip> {
    let mut out: Vec<Snip> = reachable(snip).into_iter().filter(|s| s.copy_of.is_some()).collect();
    out.sort_by_key(|s| s.entry());
    out
}

/// Where the test's copies have the readers of new heap
/// memory that the heap audit lists as masked, sorted, each once.
pub fn masked_readers(t: &Test, masked: &[i64]) -> Vec<i64> {
    let mut out = Vec::new();
    for s in copies_of(&t.snip) {
        let (lo, entry_off, size) = s.copy_of.unwrap();
        out.extend(masked.iter().filter(|g| lo <= **g && **g < lo + size).map(|g| s.entry() - entry_off + g - lo));
    }
    out.sort_unstable();
    out.dedup();
    out
}

pub fn byte_line(data: &[u8]) -> String {
    let mut s = String::with_capacity(6 + data.len() * 6);
    s.push_str(".byte ");
    for (k, b) in data.iter().enumerate() {
        if k != 0 {
            s.push_str(", ");
        }
        use std::fmt::Write;
        write!(s, "0x{b:02x}").unwrap();
    }
    s
}

pub type Masks = BTreeMap<i64, i64>;
/// The named globals' places: every overrides test shares one.
pub type Places = Arc<HashMap<String, i64>>;
/// A copy's entry -> where its frame ends and the bytes of it kept: every
/// overrides test shares one.
pub type Keeps = Arc<HashMap<i64, (i64, Vec<(i64, i64)>)>>;

/// Exclude (keep=false) one byte of the OUT area from the comparison.
pub fn mask_byte(masks: &mut Masks, addr: i64, keep: bool) {
    let w = addr & !3;
    let sh = (addr & 3) * 8;
    let mut m = *masks.get(&w).unwrap_or(&M32);
    if !keep {
        m &= !(0xFF << sh);
    }
    masks.insert(w, m & M32);
}

pub fn flags_mask(undef: FlagSet) -> i64 {
    let mut m = EFLAGS_COMPARED;
    for (flag, bit) in [(U_CF, CF), (U_PF, PF), (U_ZF, ZF), (U_SF, SF), (U_OF, OF)] {
        if undef & flag != 0 {
            m &= !bit;
        }
    }
    m
}

#[derive(Clone)]
pub struct Test {
    pub snip: Snip,
    pub suite: &'static str,
    pub group: String,
    pub desc: String,
    pub gen_: Arc<StateGen>,
    /// Memory dword -> compared bits.
    pub masks: Masks,
    pub gpr_masks: Masks,
    pub opts: i64,
    /// 0: the run's number.
    pub nstates: usize,
    pub sw_mask: i64,
    pub traps: bool,
    pub reserve: usize,
    pub reserve_gen: Option<Arc<StateGen>>,
    pub known: Option<&'static crate::known::Known>,
    /// The known differences that hold alongside it, each where its conditions hold (known::ALSO).
    pub also: Vec<&'static crate::known::Known>,
    pub places: Places,
    pub ret_label: String,
    pub functions: Vec<(&'static str, u32)>,
    /// The game functions its copies reach that the tables stub (gen-stubs' why.rs), by
    /// entry, and whether the tested function calls each itself.
    pub stubbed: Vec<(u32, bool)>,
    pub state_key: String,
    pub dead: Option<(i64, i64)>,
    pub keeps: Option<Keeps>,
    pub big: bool,
    pub limits: Option<(i64, i64)>,
    /// A variant of the test at this index of its generator's list.
    pub variant_of: Option<usize>,
    pub redirect: Vec<(Snip, Snip)>,
    pub variants: Vec<usize>,
    pub tid: usize,
}

impl Test {
    pub fn new(snip: Snip, suite: &'static str, group: impl Into<String>, desc: impl Into<String>, gen_: Arc<StateGen>) -> Test {
        Test {
            snip,
            suite,
            group: group.into(),
            desc: desc.into(),
            gen_,
            masks: Masks::new(),
            gpr_masks: Masks::new(),
            opts: 0,
            nstates: 0,
            sw_mask: 0,
            traps: false,
            reserve: 0,
            reserve_gen: None,
            known: None,
            also: Vec::new(),
            places: Places::default(),
            ret_label: String::new(),
            functions: Vec::new(),
            stubbed: Vec::new(),
            state_key: String::new(),
            dead: None,
            keeps: None,
            big: false,
            limits: None,
            variant_of: None,
            redirect: Vec::new(),
            variants: Vec::new(),
            tid: 0,
        }
    }

    pub fn masks(mut self, m: Masks) -> Test {
        self.masks = m;
        self
    }

    pub fn gpr(mut self, m: Masks) -> Test {
        self.gpr_masks = m;
        self
    }

    pub fn opts(mut self, o: i64) -> Test {
        self.opts = o;
        self
    }

    pub fn nstates(mut self, n: usize) -> Test {
        self.nstates = n;
        self
    }

    pub fn traps(mut self, t: bool) -> Test {
        self.traps = t;
        self
    }

    pub fn sw_mask(mut self, m: i64) -> Test {
        self.sw_mask = m;
        self
    }

    pub fn state_rng(&self, seed: i64) -> Random {
        if self.state_key.is_empty() {
            Random::from_str(&format!("{seed}:{}:{}:{}", self.suite, self.group, self.desc))
        } else {
            Random::from_str(&format!("{seed}:{}", self.state_key))
        }
    }

    /// `state_count`: the states before the reserve, and all of them.
    pub fn state_counts(&self, nstates: usize) -> (usize, usize) {
        let n = if self.nstates != 0 { self.nstates } else { nstates };
        (n, n + self.reserve)
    }

    /// Its states from the start, for a run with `nstates` a test.
    pub fn states(&self, seed: i64, nstates: usize) -> States<'_> {
        let (n, end) = self.state_counts(nstates);
        States { test: self, rng: self.state_rng(seed), state: State::default(), k: 0, n, end, proof: crate::proof::Proof::new(self, seed) }
    }

    /// The spec lines of a test before its states: its T line
    /// without its id and first state, and without the U line.
    pub fn head(&self, symbols: &HashMap<String, u32>) -> Vec<String> {
        let opts = self.opts | if self.traps { OPT_TRAPS } else { 0 } | if self.suite == "overrides" { OPT_COVER } else { 0 };
        let mut head = vec![format!("T {:x} {}", self.snip.entry(), signed_hex(opts))];
        for (a, m) in &self.masks {
            if *m != M32 {
                head.push(format!("K {} {}", signed_hex(*a), signed_hex(*m)));
            }
        }
        for (r, m) in &self.gpr_masks {
            head.push(format!("G {} {:x}", signed_hex(*r), *m & M32));
        }
        if self.sw_mask != 0 {
            head.push(format!("C {}", signed_hex(self.sw_mask)));
        }
        if !self.ret_label.is_empty() {
            head.push(format!("Y {:x} {:x}", symbols[&self.ret_label], ESP0 - crate::templates::ESP_SHIFT));
        }
        if let Some((lo, hi)) = self.dead {
            let writers = if self.keeps.is_some() { " writers" } else { "" };
            head.push(format!("B {} {}{writers}", signed_hex(lo), signed_hex(hi)));
        }
        let copies = copies_of(&self.snip);
        if let Some(keeps) = &self.keeps {
            for s in &copies {
                let (lo, entry_off, size) = s.copy_of.unwrap();
                let kept = match keeps.get(&(lo + entry_off)) {
                    None => (0, " all".to_owned()),
                    Some((end, list)) => {
                        let mut text = " keep".to_owned();
                        for (o, n) in list {
                            text += &format!(" {:x} {}", *o & M32, signed_hex(*n));
                        }
                        (*end, text)
                    }
                };
                head.push(format!(
                    "O {} {} {} {:x} {}{}",
                    signed_hex(s.entry() - entry_off),
                    signed_hex(size),
                    signed_hex(lo),
                    s.entry(),
                    signed_hex(kept.0),
                    kept.1
                ));
            }
        }
        if let Some(k) = self.known {
            head.extend(crate::known::spec_lines(&k.allow, &self.places, &copies));
        }
        for k in &self.also {
            head.extend(crate::known::guard_lines(&k.allow, &self.places, &copies));
        }
        if let Some((a, b)) = self.limits {
            head.push(format!("M {} {}", signed_hex(a), signed_hex(b)));
        }
        let pages: Vec<String> = own_pages(self).iter().map(|p| format!("{p:x}")).collect();
        head.push(format!("I {}", pages.join(" ")));
        head
    }
}

/// A test's states, one at a time, in the buffers of the last one.
pub struct States<'a> {
    test: &'a Test,
    rng: Random,
    state: State,
    k: usize,
    n: usize,
    end: usize,
    proof: Option<crate::proof::Proof>,
}

impl States<'_> {
    /// The next state; its index is `index()` less one. A state's failure is the run's: it panics naming both.
    pub fn next(&mut self) -> Option<&mut State> {
        if self.k >= self.end {
            return None;
        }
        let t = self.test;
        let g = if self.k >= self.n && t.reserve_gen.is_some() { t.reserve_gen.as_ref().unwrap() } else { &t.gen_ };
        if let Err(e) = g.make(&mut self.rng, self.k, &mut self.state) {
            panic!("{} | {}, state {}: {e:?}", t.group, t.desc, self.k);
        }
        if let Some(proof) = &mut self.proof { proof.state(&self.state, &self.rng); }
        self.k += 1;
        Some(&mut self.state)
    }

    /// The states made so far.
    pub fn index(&self) -> usize {
        self.k
    }

    /// Whether the last state is a reserve one, which runs only while no
    /// state has been compared: the driver stops asking once one has.
    pub fn in_reserve(&self) -> bool {
        self.k > self.n
    }
}

/// Each test's snippet and its deps, each once, in `order`: what is assembled and
/// lifted.
pub fn snippets_of<'a>(order: impl Iterator<Item = &'a Test>) -> Vec<Snip> {
    let mut seen = HashSet::new();
    let mut out = Vec::new();
    for t in order {
        for s in std::iter::once(&t.snip).chain(t.snip.deps.iter()) {
            if seen.insert(Arc::as_ptr(s)) {
                out.push(s.clone());
            }
        }
    }
    out
}

// Instructions' and registers' names, as iced names them in lower case.

fn names<T: Copy + std::fmt::Debug>(values: impl Iterator<Item = T>) -> Vec<&'static str> {
    values.map(|v| &*Box::leak(format!("{v:?}").to_lowercase().into_boxed_str())).collect()
}

pub fn mnemonic_name(m: Mnemonic) -> &'static str {
    static NAMES: std::sync::OnceLock<Vec<&'static str>> = std::sync::OnceLock::new();
    NAMES.get_or_init(|| names(Mnemonic::values()))[m as usize]
}

pub fn register_name(r: Register) -> &'static str {
    static NAMES: std::sync::OnceLock<Vec<&'static str>> = std::sync::OnceLock::new();
    NAMES.get_or_init(|| names(Register::values()))[r as usize]
}
