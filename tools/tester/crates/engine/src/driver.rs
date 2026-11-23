//! The differential test driver: runs every test snippet's lifted code and the
//! original machine code on the host CPU from the same initial state, then
//! compares the final states.
//!
//! The generators stream the tests and their states (spec.rs), from a file or
//! standard input for `-`. Output, one line per failing state (up to a limit
//! per test) and one summary line per test:
//!
//!   F <id> <state> <field>=<lifted>/<reference> ...
//!   D <id> <state> <field>=<lifted>/<reference> ...      a state that differs only as the A/P/Q lines allow
//!   Z <id> <state> <trapped|inconclusive> status=<lifted>/<reference> fault=<lifted>/<reference> eip=<reference>
//!                                                         a state not compared
//!   R <id> <passed> <failed> <trapped> <inconclusive> <known>
//!   C <id> <addr>:<size>...                               blocks of the code that the reference ran (OPT_COVER)
//!   Q <id> <state>                                        a state whose reference reached an address of DIFFTEST_REACHES
//!   P <id> <microseconds> 0 0 0                           how long the test's states took
//!   G <id> <state> <cause> <field>=<first>/<second> ...   a state whose outcome differs with another fill (Z line), and
//!                                                         for the first ones where the original's runs went apart
//!   W <id> <checked> <failed> <copies> <masked> <known>   the states run with another fill, those whose outcome
//!                                                         differed, those that differed only in copies of it, and
//!                                                         those only in what masked readers kept (traced_masked)
//!
//! A variant prints its own F, D, Z and R lines, under its id. Passed, failed
//! and known states are the ones whose final states were compared. Trapped
//! states trapped the same way on both sides, so only the kind of trap was
//! compared; inconclusive states compared nothing.

use std::borrow::Cow;
use std::collections::HashMap;
use std::fs::File;
use std::io::{BufRead, BufReader, Read, Write};
use std::os::raw::{c_char, c_int};
use std::time::{Duration, Instant};

use crate::compare::{Final, Sides, diff, to_f80};
use crate::dbt::context::Zone;
use crate::dbt::{Engine, Mode, Stop, X87};
use crate::fillcheck::{Apart, FillCounts, FillDiff, FillRun, FillTrace, SECOND_FILL, compare_fills, traced_copies, traced_masked, traced_stores, where_apart};
use crate::folds::Folds;
use crate::lifted::{self, LiftedIn};
use crate::memory::{Fill, GDT, MAGIC, OPT_COVER, OPT_FUNC, OPT_IMAGE, OPT_NO_DEMAND, OPT_SMALL_FILL, OPT_TRAPS, OPT_X87, PAGE, Region, Side, USER_ENTRY, USER_FRAME, next};
use crate::results::{Counts, Sink, TextSink};
use crate::spec::{self, Allow, KIND_STATUS, Ran, State, Test, hx};
use civ3_gen::profile;

/// Where the stubs of exit read: unmapped.
pub const EXIT: u32 = 0x0E0E_0000;
/// Where alloc() reads when a state runs out of the tester's heap: unmapped.
pub const HEAP_OVERFLOW: u32 = 0x0E0F_0000;
/// Windows' selectors (as the lifter's `segreg` reads them): user-mode code and
/// flat data, the TEB in FS, and ring-0 data, for the descriptors' page.
pub const SEL_CS: u32 = 0x23;
pub const SEL_DATA: u32 = 0x2B;
pub const SEL_FS: u32 = 0x53;
pub const SEL_SS0: u32 = 0x18;
/// The host stack the tests run on, with a guard page below it. Lifted code
/// recurses on the host stack as the guest code does on its own, with larger
/// frames: the game gives a guest thread 16 times its guest stack
/// (hle::host_stack_for), and so does the driver, for the largest guest stack
/// of the tester's layouts (harness::STACK_SIZE and DEEP_STACK_SIZE).
const HOST_STACK: usize = 16 * (0x18000 + 0xF8000);
const SIGNAL_STACK: usize = 1 << 20;

enum InstructionTrace {
    Off,
    All,
    Auto,
    States(Vec<usize>),
}

impl InstructionTrace {
    fn configured() -> &'static Self {
        static TRACE: std::sync::OnceLock<InstructionTrace> = std::sync::OnceLock::new();
        TRACE.get_or_init(Self::from_env)
    }

    fn from_env() -> Self {
        let Some(value) = std::env::var_os("DIFFTEST_TRACE") else { return Self::Off };
        match value.to_str() {
            Some("0" | "1" | "all" | "") => Self::All,
            Some("auto") => Self::Auto,
            Some(list) => Self::States(list.split(',').map(|word| {
                usize::from_str_radix(word.strip_prefix("0x").unwrap_or(word), 16)
                    .unwrap_or_else(|_| die("DIFFTEST_TRACE expects all, auto, or comma-separated hexadecimal states"))
            }).collect()),
            None => die("invalid DIFFTEST_TRACE"),
        }
    }

    fn includes(&self, state: usize) -> bool {
        matches!(self, Self::All) || matches!(self, Self::States(states) if states.contains(&state))
    }
}

/// Parse the selector before a suite builds or waits for the heavy lock.
pub fn instruction_trace_requested() -> bool {
    !matches!(InstructionTrace::configured(), InstructionTrace::Off)
}

pub struct Config {
    pub show: i32,
    pub dump: Option<(u32, u32)>,
    instruction_trace: &'static InstructionTrace,
    print: bool,
    pub fill_traces: Option<i32>,
}

/// What the signal handler and the test's run share.
pub struct Globals {
    pub fill: Box<Fill>,
    pub lifted: Box<Side>,
    pub reference: Box<Side>,
    /// Where the first variant's lifted run stays, whose pages the second fill's run
    /// compares with its own, while the others run in `lifted`.
    pub aside: Box<Side>,
    /// That run and the second fill's: their copies of pages, which a worker's states
    /// reuse.
    pub first_fill: FillRun,
    pub second_fill: FillRun,
    /// The region pages of the running state, sorted.
    pub state_pages: Vec<u32>,
    /// Whether the engine has the zones.
    pub sparse_events: bool,
    pub engine: Box<Engine>,
    pub folds: Box<Folds>,
    pub code_base: u32,
    pub fs_base: u32,
    pub gdt: [u64; SEL_FS as usize / 8 + 1],
    pub fault_addr: u64,
    pub sink: Box<dyn Sink>,
    pub cfg: Config,
    /// The regions of the layouts: the tests of the BIG region have more.
    pub layouts: [Vec<Region>; 2],
    pub big: bool,
    pub files: HashMap<String, Vec<u8>>,
}

static mut G: *mut Globals = std::ptr::null_mut();
static mut STACK_GUARD: *mut u8 = std::ptr::null_mut();

#[inline]
pub fn g() -> &'static mut Globals {
    unsafe { &mut *G }
}

pub fn globals_ready() -> bool {
    unsafe { !G.is_null() }
}

fn die(msg: &str) -> ! {
    crate::dbt::instruction_trace::flush_on_crash();
    eprintln!("driver: {msg}");
    std::process::exit(2)
}

fn fill_on_fault(addr: u64) -> bool {
    let gl = g();
    let fill = &*gl.fill;
    for side in [&mut gl.lifted, &mut gl.reference] {
        let base = side.mem as u64;
        if addr.wrapping_sub(base) < 1 << 32 {
            return side.fill_on_fault(fill, (addr - base) as u32 & !(PAGE - 1));
        }
    }
    false
}

unsafe extern "C" fn on_signal(sig: c_int, si: *mut libc::siginfo_t, uctx: *mut libc::c_void) {
    if !globals_ready() {
        unsafe {
            libc::signal(sig, libc::SIG_DFL);
            libc::raise(sig);
        }
        return;
    }
    let at = unsafe { (*si).si_addr() } as u64;
    if sig == libc::SIGSEGV && fill_on_fault(at) {
        return; // retries the access
    }
    if unsafe { Engine::signal(sig, si, uctx) } {
        return;
    }
    let in_lifted = lifted::in_lifted();
    // Code that recursed past even that ends its run (on the signal stack),
    // which compares as a trap that the reference's run does not have.
    let guard = unsafe { STACK_GUARD } as u64;
    if sig == libc::SIGSEGV && in_lifted && at >= guard && at < guard + PAGE as u64 {
        unsafe { lifted::civ3_lifted_abort(lifted::STOP_TRAP, c"host stack overflow".as_ptr() as *const c_char) };
    }
    if sig == libc::SIGPROF && !in_lifted {
        return; // the limit expired just after the code finished
    }
    if !in_lifted {
        let rip = unsafe { (*uctx.cast::<libc::ucontext_t>()).uc_mcontext.gregs[libc::REG_RIP as usize] };
        crate::dbt::instruction_trace::flush_on_crash();
        eprintln!("driver: signal {sig} at {rip:#x}, address {at:#x}");
        unsafe {
            libc::signal(sig, libc::SIG_DFL);
            libc::raise(sig);
        }
        return;
    }
    let gl = g();
    gl.fault_addr = at.wrapping_sub(gl.lifted.mem as u64);
    if sig == libc::SIGSEGV
        && gl.fault_addr < (1 << 32) + PAGE as u64
        && gl.lifted.demand(&gl.fill, gl.fault_addr as u32 & !(PAGE - 1), crate::memory::MAX_DEMAND_PAGES)
    {
        return; // retries the access
    }
    unsafe { lifted::civ3_lifted_abort(sig, std::ptr::null()) };
}

/// Reads the state's files once per test: most of a test's states have the same.
fn file(gl: &mut Globals, path: &str) -> *const Vec<u8> {
    if !gl.files.contains_key(path) {
        let bytes = std::fs::read(path).unwrap_or_else(|_| die(&format!("cannot open {path}")));
        gl.files.insert(path.to_owned(), bytes);
    }
    &gl.files[path]
}

fn side_write(side: &mut Side, f: &Fill, addr: u32, data: *const u8, size: usize) {
    // A whole page of input replaces its fill before anything reads it.
    side.fill_range(f, addr, size, true);
    unsafe { std::ptr::copy_nonoverlapping(data, side.at(addr), size) };
    f.count_bytes(1, size);
}

/// What a state writes before it runs, on the lifted side.
fn write_state(gl: &mut Globals, s: &State) {
    for f in &s.files {
        let bytes: *const [u8] = match &f.bytes {
            Some(bytes) => &**bytes,
            None => unsafe { &*file(gl, &f.path) }.as_slice(),
        };
        let bytes = unsafe { &*bytes };
        side_write(&mut gl.lifted, &gl.fill, f.at, bytes.as_ptr(), bytes.len());
    }
    for (addr, size) in &s.zeros {
        gl.lifted.fill_range(&gl.fill, *addr, *size as usize, true);
        unsafe { std::ptr::write_bytes(gl.lifted.at(*addr), 0, *size as usize) };
    }
    for (addr, bytes) in s.writes() {
        side_write(&mut gl.lifted, &gl.fill, addr, bytes.as_ptr(), bytes.len());
    }
    let frame = [s.eflags as u32, MAGIC];
    side_write(&mut gl.lifted, &gl.fill, s.regs[4] as u32, frame.as_ptr().cast(), 8);
}

/// Wild pointers reach the driver's pages too: each state starts them afresh,
/// on both sides, so that a store into the descriptors cannot break later
/// runs, and diff compares them.
pub fn driver_pages(mem: *mut u8, gdt: &[u64], t: &Test, s: &State) {
    let user_frame = [t.entry, SEL_CS, 0x202, s.regs[4] as u32, SEL_DATA];
    unsafe {
        std::ptr::write_bytes(mem.add(MAGIC as usize), 0, PAGE as usize);
        *mem.add(MAGIC as usize) = 0xF4; // hlt
        std::ptr::write_bytes(mem.add(GDT as usize), 0, PAGE as usize);
        std::ptr::copy_nonoverlapping(gdt.as_ptr().cast::<u8>(), mem.add(GDT as usize), std::mem::size_of_val(gdt));
        *mem.add(USER_ENTRY as usize) = 0xCF; // iretd
        std::ptr::copy_nonoverlapping(user_frame.as_ptr().cast::<u8>(), mem.add(USER_FRAME as usize), 20);
    }
}

/// With `seed`, the bytes that the state does not write are filled from it
/// rather than from the state's seed (the second fill). Without `reference`,
/// that side starts empty.
fn fill_regions(t: &Test, s: &State, seed: u64, reference: bool) {
    let _profile = profile::span("reset-fill");
    let gl = g();
    gl.lifted.release();
    gl.reference.release();
    gl.fill.seed = seed;
    gl.fill.opts = t.opts;
    gl.fill.no_demand = t.opts & OPT_NO_DEMAND != 0;
    gl.fill.small = t.opts & OPT_SMALL_FILL != 0 && s.seed % 4 == 0;
    write_state(gl, s);
    gl.lifted.fill_kept_pages(&gl.fill);
    // The reference starts from the same memory: the pages written so far as
    // they are now, the others as they fill.
    if reference {
        copy_to_reference(gl);
    }
    driver_pages(gl.lifted.mem, &gl.gdt, t, s);
    driver_pages(gl.reference.mem, &gl.gdt, t, s);
    gl.lifted.arm();
    if reference {
        gl.reference.arm();
    }
}

fn copy_to_reference(gl: &mut Globals) {
    gl.lifted.region_pages.sort_unstable();
    let mut k = 0;
    while k < gl.lifted.region_pages.len() {
        let pages = &gl.lifted.region_pages;
        let page = pages[k];
        let mut n = 1;
        while k + n < pages.len() && pages[k + n] == page + n as u32 * PAGE {
            n += 1;
        }
        let size = n * PAGE as usize;
        gl.reference.fill_range(&gl.fill, page, size, true);
        unsafe { std::ptr::copy_nonoverlapping(gl.lifted.at(page), gl.reference.at(page), size) };
        gl.fill.count_bytes(1, size);
        k += n;
    }
}

/// The lifted side anew, for the next variant, with the reference's as it is.
fn fill_lifted(t: &Test, s: &State) {
    let _profile = profile::span("reset-fill");
    let gl = g();
    gl.lifted.release();
    write_state(gl, s);
    gl.lifted.fill_kept_pages(&gl.fill);
    driver_pages(gl.lifted.mem, &gl.gdt, t, s);
    gl.lifted.arm();
}

/// The first variant's lifted run stays as it is from here on. A run of its fill comes first,
/// and `lifted` holds it until something else is to run there.
fn set_first_run_aside(gl: &mut Globals) {
    if gl.first_fill.finished() && gl.first_fill.is_in(&gl.lifted) {
        std::mem::swap(&mut gl.lifted, &mut gl.aside);
    }
}

/// As fill_lifted, where the first variant's run kept the same pages: a copy of them takes a
/// fraction of the time of filling them and writing the state again.
fn restore_lifted(t: &Test, s: &State, pages: &[u32]) {
    let _profile = profile::span("reset-fill");
    let gl = g();
    gl.lifted.release();
    gl.first_fill.restore(&gl.fill, &mut gl.lifted, pages);
    driver_pages(gl.lifted.mem, &gl.gdt, t, s);
    gl.lifted.arm();
}

/// How many states a test's kept pages (Side::keep_pages) serve, before one
/// that finds out anew which pages its states touch.
const STICKY_STATES: usize = 8;

/// Before a state's memory is made.
fn plan_kept_pages(k: usize) {
    let gl = g();
    // What keep_pages takes for a page's mapping holds only of a side released.
    if k % STICKY_STATES <= 1 {
        gl.aside.release();
    }
    // The state before this was the one that found out.
    if k % STICKY_STATES == 1 {
        let mut pages: Vec<u32> = gl.lifted.region_pages.iter().chain(&gl.reference.region_pages).copied().collect();
        pages.sort_unstable();
        pages.dedup();
        if pages.len() <= 256 {
            gl.lifted.keep_pages(&pages);
            gl.reference.keep_pages(&pages);
            gl.aside.keep_pages(&pages);
        }
    }
    if k % STICKY_STATES == 0 {
        gl.lifted.drop_kept_pages();
        gl.reference.drop_kept_pages();
        gl.aside.drop_kept_pages();
    }
}

/// How long the lifted code may take on a state. Where the reference ran to its end, native
/// on both sides, the lifted code stays within a small factor of it, so a state that hangs
/// needn't use up the test's limit. A reference that stopped early bounds nothing: the
/// compiler may have dropped the load it faulted on, and the lifted code runs on.
fn lifted_limit(t: &Test, reference: Duration, finished: bool) -> i64 {
    const FLOOR_MICROS: i64 = 50_000;
    const FACTOR: i64 = 50;
    let test = t.max_seconds * 1_000_000;
    if finished { (FLOOR_MICROS + FACTOR * reference.as_micros() as i64).min(test) } else { test }
}

/// The bottom of the stack that `esp` is in: of the regions that hold it and those that
/// run on below it without a gap (the deep stack of the tests of the BIG region).
fn stack_floor(regions: &[Region], esp: u32) -> u32 {
    let mut floor = esp;
    while let Some(r) = regions.iter().find(|r| r.base < floor && floor <= r.base + r.size) {
        floor = r.base;
    }
    floor
}

fn run_lifted(s: &State, fn_: *mut libc::c_void, limit_micros: i64) -> Final {
    let gl = g();
    // Lifted code reads c.rflags only after a publish: a call or tail jump
    // into a function that reads flags on entry, or a return from one that
    // returns them. Random flags (those split_eflags takes) instead of the
    // all-clear default make a missing publish show.
    let mut rng = s.seed ^ 0x5DEE_CE66D;
    let rflags = next(&mut rng) as u32 & 0x244CC5;
    let x = s.x87_or_empty();
    let regions: Vec<u32> = gl.fill.regions.iter().filter(|r| !r.code).flat_map(|r| [r.base, r.size]).collect();
    let input = LiftedIn {
        regs: s.regs.map(|r| r as u32),
        st: x.regs,
        mem: gl.lifted.mem,
        fs_base: gl.fs_base,
        rflags,
        stack_floor: stack_floor(&gl.fill.regions, s.regs[4] as u32),
        regions: regions.as_ptr(),
        region_count: (regions.len() / 2) as u32,
        touched: gl.lifted.region_bits(),
        cw: x.cw as u16,
        sw: x.sw as u16,
        tag: x.tag as u16,
        x87: s.x87.is_some() as u8,
    };
    let out = lifted::run(&input, fn_, limit_micros);
    let mut f = Final { regs: out.regs, cw: out.cw, sw: out.sw, ..Default::default() };
    for k in 0..8 {
        f.st[k] = to_f80(out.st[k]);
    }
    match out.stop {
        0 => f.status = Cow::Borrowed("ok"),
        libc::SIGPROF => f.status = Cow::Borrowed("timeout"),
        lifted::STOP_TRAP => {
            let end = out.trap.iter().position(|b| *b == 0).unwrap_or(out.trap.len());
            let trap = String::from_utf8_lossy(&out.trap[..end]).into_owned();
            f.status = if trap.contains("divide error") { Cow::Borrowed("de") } else { Cow::Owned(trap) };
        }
        _ => {
            f.status = Cow::Borrowed("fault");
            f.fault = gl.fault_addr;
        }
    }
    f
}

/// What the test asks of the reference's translation.
pub fn mode_of(t: &Test, gl: &Globals, trace: bool) -> Mode {
    let writes = Folds::logs_writes(t);
    let mut mode = Mode {
        cover: t.opts & OPT_COVER != 0,
        log_blocks: t.ret_slot != 0 || t.writers() || gl.folds.reaches_any(),
        log_writes: writes,
        trace,
        print: gl.cfg.print,
        sparse_blocks: false,
    };
    // Those without the zones, and those that look at each block, have every event.
    mode.sparse_blocks = mode.log_blocks && gl.sparse_events && !gl.folds.reaches_any() && !trace;
    if trace {
        mode.cover = false;
        mode.log_blocks = true;
        mode.log_writes = true;
    }
    mode
}

/// The state's x87 registers and the SSE control register, as the reference
/// starts with them. Without an X line all zero (so a precision of 24 bits), and
/// every register empty, so that its stack has room to push.
pub fn x87_of(s: &State) -> (X87, u32) {
    let x = match &s.x87 {
        Some(x) => X87 { cw: x.cw as u16, sw: x.sw as u16, tag: x.tag as u16, st: x.regs.map(to_f80) },
        None => X87 { cw: 0, sw: 0, tag: 0xFFFF, st: [(0, 0); 8] },
    };
    (x, 0)
}

/// The native reference's run of the state.
fn run_reference(t: &Test, s: &State, trace: *mut FillTrace) -> Final {
    let gl = g();
    gl.folds.reset(t);
    gl.folds.trace = trace;
    let mode = mode_of(t, gl, !trace.is_null());
    let (x, mxcsr) = x87_of(s);
    let folds: *mut Folds = &mut *gl.folds;
    let (regs, out) = Engine::run(mode, t.entry, s.regs.map(|r| r as u32), &x, mxcsr, t.max_blocks, folds);
    let gl = g();
    let mut f = Final { regs, cw: out.cw, sw: out.sw, tag: out.tag, st: out.st, eip: gl.engine.eip, ..Default::default() };
    match gl.engine.stop {
        Stop::Returned => f.status = Cow::Borrowed("ok"),
        Stop::Interrupt(0) => f.status = Cow::Borrowed("de"),
        Stop::Interrupt(6) => f.status = Cow::Borrowed("invalid instruction"),
        Stop::Interrupt(n) => f.status = Cow::Owned(format!("int{n}")),
        Stop::Fault { address, read } => {
            f.status = Cow::Borrowed("fault");
            f.fault = address as u64;
            f.fault_read = read;
        }
        Stop::Wild { address } => {
            f.status = Cow::Borrowed("wild");
            f.fault = address as u64;
        }
        Stop::Limit => f.status = Cow::Borrowed("timeout"),
        Stop::Unsupported { eip } => f.status = Cow::Owned(format!("unsupported@{eip:x}")),
    }
    f.bad_return = gl.folds.bad_return;
    f.fp_stores = std::mem::take(&mut gl.folds.fp_stores);
    f
}

/// Whether the reference's run shows a c line's precondition.
pub fn ran_matches(r: &Ran, blocks: &[(u32, u32)]) -> bool {
    let did = |a: u32| blocks.iter().any(|b| a.wrapping_sub(b.0) < b.1);
    let started = |a: u32| blocks.iter().any(|b| b.0 == a);
    r.all.iter().all(|a| did(*a)) && r.starts.iter().all(|a| started(*a)) && !r.none.iter().any(|a| did(*a))
}

/// A test's run, a state at a time as the spec gives them: the tester makes
/// each as the driver runs the one before, and a part of a test can have
/// thousands of states of a world each, which are never held together.
pub struct TestRun {
    fn_: *mut libc::c_void,
    limit_micros: i64,
    max_print: u32,
    auto_traced: u32,
    counts: Vec<Counts>,
    fills: FillCounts,
    next: usize,
    took: Duration,
    /// All the test's states' blocks, for its C lines.
    covered: HashMap<u32, u32>,
    /// Whether a state's own blocks are asked after (c lines): otherwise
    /// they gather in the coverage map until the end of the test.
    needs_ran: bool,
}

impl TestRun {
    pub fn new(t: &Test, max_print: u32) -> Self {
        lifted::set_redirects(&[]);
        let fn_ = lifted::find_fn(t.entry);
        if fn_.is_null() {
            // Once for the test, if its states are split over several specs.
            for v in &t.variants {
                let sink = &mut g().sink;
                if t.first == 0 {
                    sink.differs(false, v.id, 0, &format!(" missing-function={:x}/", t.entry), None);
                    sink.counts(v.id, &Counts { fail: 1, ..Default::default() });
                } else {
                    sink.counts(v.id, &Counts::default());
                }
            }
        }
        let needs_ran = t.variants.iter().any(|v| !v.allow.when.is_empty() || v.allow.guards.iter().any(|g| !g.when.is_empty()));
        Self {
            fn_,
            limit_micros: 0,
            max_print,
            auto_traced: 0,
            counts: vec![Counts::default(); t.variants.len()],
            fills: FillCounts::default(),
            next: 0,
            took: Duration::ZERO,
            covered: HashMap::new(),
            needs_ran,
        }
    }

    fn compared(&self, n: &Counts, t: &Test) -> u32 {
        n.pass + n.fail + n.known + if t.opts & OPT_TRAPS != 0 { n.trapped } else { 0 }
    }

    /// Whether the next state would run: the reserve states are only for while
    /// no state has been compared.
    pub fn wants_next(&self, t: &Test) -> bool {
        !self.fn_.is_null() && !(self.next >= t.reserve && self.counts.iter().all(|n| self.compared(n, t) > 0))
    }

    pub fn state(&mut self, t: &Test, s: &State) {
        let k = self.next;
        let wanted = self.wants_next(t);
        self.next += 1;
        if !wanted {
            return;
        }
        let start = Instant::now();
        self.run_state(t, s, k);
        self.took += start.elapsed();
    }

    fn run_state(&mut self, t: &Test, s: &State, k: usize) {
        let _profile = profile::span("driver-other");
        let gl = g();
        let number = t.first + k;
        plan_kept_pages(k);
        fill_regions(t, s, s.seed, true);
        // What the state itself has of the regions, before anything asks after more.
        gl.state_pages.clone_from(&gl.lifted.region_pages);
        // Capture the predicate before either implementation can change an
        // input pointer or the string it points to. An unmapped input cannot
        // match.
        let initial_matches: Vec<bool> = t.variants.iter().map(|v| v.allow.initial.iter().all(|c| initial_matches(gl, s, c))).collect();

        // The reference's run, which all the variants are compared against.
        gl.cfg.print = gl.cfg.instruction_trace.includes(number);
        if gl.cfg.print {
            std::io::stderr().write_all(format!("  state {:x} {number:x}\n", t.variants[0].id).as_bytes()).expect("write trace header");
        }
        let reference_start = Instant::now();
        let mut rf = {
            let _profile = profile::span("reference");
            run_reference(t, s, std::ptr::null_mut())
        };
        self.limit_micros = lifted_limit(t, reference_start.elapsed(), rf.status == "ok");
        let mut ran: Vec<(u32, u32)> = Vec::new();
        {
            let _profile = profile::span("coverage");
            let mode = mode_of(t, gl, false);
            if self.needs_ran {
                gl.engine.take_cover(mode, &mut ran);
                if t.opts & OPT_COVER != 0 {
                    for &(a, n) in &ran {
                        let m = self.covered.entry(a).or_insert(0);
                        *m = (*m).max(n);
                    }
                }
            }
        }
        if gl.folds.reached {
            gl.sink.reached(t.variants[0].id, number as u32);
        }

        // Whether the first variant's lifted run, the original's, called
        // through a pointer to no function: a state whose garbage the
        // original calls, which the others are not compared on either.
        let mut failed_state = false;
        let mut garbage_call = false;
        gl.first_fill.clear();
        let mut fill_allowances: Vec<usize> = Vec::new();
        let compared_before = self.counts[0].pass + self.counts[0].known;
        for v in 0..t.variants.len() {
            let var = &t.variants[v];
            // Every state not compared: a whole function's state that the
            // original does not run to its end is one that the game does not
            // make (tests/README.md, "Reachable states").
            let skip = |why: &str, l_status: &str, l_fault: u64, rf: &Final| {
                g().sink.not_compared(var.id, number as u32, why, l_status, &rf.status, l_fault, rf.fault, rf.eip);
            };
            if rf.status == "timeout" {
                // Not run on the lifted side, which might run into its own
                // limit. Snippets end by construction, so there the test is
                // broken; a function may not end from a random state.
                if t.opts & OPT_FUNC != 0 {
                    self.counts[v].inconclusive += 1;
                    skip("inconclusive", "-", 0, &rf);
                } else {
                    let n = &mut self.counts[v];
                    if n.fail < self.max_print {
                        g().sink.differs(false, var.id, number as u32, &format!(" status=-/timeout eip={:x}", rf.eip), None);
                    }
                    failed_state = true;
                    n.fail += 1;
                }
                continue;
            }
            // A whole function whose original cannot read its input has no
            // outcome to compare. A compiler may drop that load and run a huge
            // garbage loop instead (#355); neither run would compare values.
            // EXIT and HEAP_OVERFLOW are intentional stub reads: handle them below.
            if t.opts & OPT_FUNC != 0 && rf.status == "fault" && rf.fault_read && rf.fault != EXIT as u64 && rf.fault != HEAP_OVERFLOW as u64 {
                self.counts[v].inconclusive += 1;
                skip("inconclusive", "-", 0, &rf);
                continue;
            }
            if v > 0 {
                set_first_run_aside(gl);
                if gl.first_fill.finished() {
                    restore_lifted(t, s, &gl.state_pages);
                } else {
                    fill_lifted(t, s);
                }
            }
            lifted::set_redirects(&var.redirect);
            if v == 0 && t.fill_check {
                gl.first_fill.begin(s.seed, &gl.lifted, &gl.fill);
            }
            let mut l = {
                let _profile = profile::span("lifted");
                run_lifted(s, self.fn_, self.limit_micros)
            };
            if v == 0 && t.fill_check {
                gl.first_fill.finish(l.clone(), &gl.lifted);
            }
            // A stub of a function that ends the process (exit) reads EXIT as
            // its first instruction: both runs stop there with the memory of
            // the call, which is compared as a return's. Nothing sees the
            // registers that the process ends with, nor the depth it was
            // called at, nor the thread's exception list (fs:0), which the
            // original leaves at a handler's frame that it registered and
            // never takes back (error_message's, 0x005cdad3; a throw's).
            let exits = l.status == "fault" && rf.status == "fault" && l.fault == EXIT as u64 && rf.fault == EXIT as u64;
            let l_oom = l.status == "fault" && l.fault == HEAP_OVERFLOW as u64;
            let rf_oom = rf.status == "fault" && rf.fault == HEAP_OVERFLOW as u64;
            if exits {
                l.status = Cow::Borrowed("ok");
                l.regs = rf.regs;
            }
            let saved_status = rf.status.clone();
            if exits {
                rf.status = Cow::Borrowed("ok");
            } else {
                if l_oom {
                    l.status = Cow::Borrowed("out-of-heap");
                }
                if rf_oom {
                    rf.status = Cow::Borrowed("out-of-heap");
                }
            }
            lifted::set_redirects(&[]);
            // Where the original's run shows no precondition of a c line, the
            // variant's allowance does not hold.
            let strict = Allow::default();
            let holds = initial_matches[v] && (var.allow.when.is_empty() || var.allow.when.iter().any(|r| ran_matches(r, &ran)));
            let allow = if holds { &var.allow } else { &strict };
            // And the ranges of each guard whose own conditions hold (known::ALSO).
            let guarded;
            let allow = if var.allow.guards.iter().any(|g| g.when.is_empty() || g.when.iter().any(|r| ran_matches(r, &ran))) {
                let mut merged = allow.clone();
                for g in var.allow.guards.iter().filter(|g| g.when.is_empty() || g.when.iter().any(|r| ran_matches(r, &ran))) {
                    merged.ranges.extend(g.ranges.iter().cloned());
                }
                guarded = merged;
                &guarded
            } else {
                allow
            };
            if allow.known_fill {
                fill_allowances.push(v);
            }
            let mut d = String::new();
            let no_function = l.status.contains(":indirect call to an address with no function");
            if v == 0 && no_function {
                garbage_call = true;
            }
            if !l_oom && !rf_oom && t.opts & OPT_FUNC != 0
                && (rf.status == "wild"
                    || rf.bad_return
                    || (no_function && rf.status != "ok")
                    || garbage_call
                    || (t.opts & OPT_X87 != 0 && rf.sw & 0x40 != 0 && s.x87_or_empty().sw & 0x40 == 0))
            {
                // Inconclusive: a whole function returned through a slot that
                // did not hold its return address (the lifted code returns
                // structurally), out of the code or into it; or it called through a
                // pointer to no function, which the reference runs from
                // wherever it points until that faults (a state's garbage
                // vtable that lands in the code, where the place of each
                // test's code decides what happens), or in the original's own
                // lifted run whatever the reference made of it; or the x87
                // stack under/overflowed (the function expected different x87
                // arguments; tags are not modelled).
                self.counts[v].inconclusive += 1;
                skip("inconclusive", &l.status, l.fault, &rf);
                if exits || rf_oom {
                    rf.status = saved_status;
                }
                continue;
            }
            let bad;
            let mut faults = None;
            if l.status != rf.status {
                d = format!(" status={}/{}", l.status, rf.status);
                if l.status == "fault" || rf.status == "fault" {
                    d.push_str(&format!(" fault={:x}/{:x}", l.fault, rf.fault));
                    faults = Some((l.fault, rf.fault));
                }
                bad = l_oom || rf_oom || allow.kinds & KIND_STATUS == 0;
            } else if l_oom {
                d = " out-of-heap".to_owned();
                bad = true;
            } else if l.status == "ok" {
                let mut sides = Sides {
                    lifted: &mut gl.lifted,
                    reference: &mut gl.reference,
                    fill: &gl.fill,
                    regions: &gl.fill.regions,
                    show: gl.cfg.show,
                    unread: if exits { Some(gl.fs_base) } else { None },
                };
                let _profile = profile::span("comparison");
                bad = diff(t, s, &l, &rf, &gl.folds, allow, var.sw_mask, &mut sides, &mut d);
            } else {
                // Both trapped the same way. Fault addresses are not compared:
                // the compiled code may reorder independent loads.
                self.counts[v].trapped += 1;
                skip("trapped", &l.status, l.fault, &rf);
                if exits || rf_oom {
                    rf.status = saved_status;
                }
                continue;
            }
            if exits || rf_oom {
                rf.status = saved_status;
            }
            if let Some((lo, hi)) = gl.cfg.dump {
                // Both sides' words in [lo, hi), for debugging (README.md).
                let mut a = lo & !3;
                while a < hi {
                    eprintln!("M {:x} {:x} {:08x} {:08x} {:08x}", var.id, number, a, gl.lifted.rd32(a), gl.reference.rd32(a));
                    a += 4;
                }
            }
            let n = &mut self.counts[v];
            if d.is_empty() {
                n.pass += 1;
            } else if !bad {
                if n.known < self.max_print {
                    g().sink.differs(true, var.id, number as u32, &d, faults);
                }
                n.known += 1;
            } else {
                if n.fail < self.max_print {
                    g().sink.differs(false, var.id, number as u32, &d, faults);
                }
                failed_state = true;
                n.fail += 1;
            }
        }
        // The first variant already ran the lifted original on this fill.
        if t.fill_check && self.counts[0].pass + self.counts[0].known > compared_before {
            let failed = self.fills.failed;
            self.check_fill(t, s, number, &fill_allowances);
            failed_state |= self.fills.failed != failed;
        }
        if gl.first_fill.finished() {
            gl.aside.release();
        }
        if failed_state && matches!(gl.cfg.instruction_trace, InstructionTrace::Auto) && self.auto_traced < self.max_print {
            self.auto_traced += 1;
            fill_regions(t, s, s.seed, true);
            gl.cfg.print = true;
            std::io::stderr().write_all(format!("  state {:x} {number:x}\n", t.variants[0].id).as_bytes()).expect("write trace header");
            run_reference(t, s, std::ptr::null_mut());
        }
    }

    pub fn finish(&mut self, t: &Test) {
        let _profile = profile::span("coverage-report");
        if self.fn_.is_null() {
            return;
        }
        let gl = g();
        let start = Instant::now();
        if t.fill_check {
            gl.sink.fill_counts(t.variants[0].id, &self.fills);
        }
        for (v, n) in self.counts.iter().enumerate() {
            gl.sink.counts(t.variants[v].id, n);
        }
        if t.opts & OPT_COVER != 0 {
            let mut blocks: Vec<(u32, u32)> = self.covered.drain().collect();
            let mode = mode_of(t, gl, false);
            gl.engine.take_cover(Mode { print: false, ..mode }, &mut blocks);
            gl.engine.take_cover(Mode { print: true, ..mode }, &mut blocks);
            blocks.sort_unstable();
            blocks.dedup_by_key(|b| b.0);
            gl.sink.cover(t.variants[0].id, &blocks);
        }
        // The time of all its variants.
        self.took += start.elapsed();
        gl.sink.took(t.variants[0].id, self.took.as_micros() as u64);
    }

    /// The first variant's lifted run is `a`; the second's fill is anew here.
    fn check_fill(&mut self, t: &Test, s: &State, number: usize, allowances: &[usize]) {
        let _profile = profile::span("fill-audit");
        let gl = g();
        set_first_run_aside(gl);
        fill_regions(t, s, s.seed ^ SECOND_FILL, false);
        gl.second_fill.begin(s.seed ^ SECOND_FILL, &gl.lifted, &gl.fill);
        lifted::set_redirects(&[]);
        let f = run_lifted(s, self.fn_, self.limit_micros);
        gl.second_fill.finish(f, &gl.lifted);
        let (a, b) = (&gl.first_fill, &gl.second_fill);

        let mut d = compare_fills(t, s, &gl.fill, EXIT as u64, a, b, None);
        self.fills.checked += 1;
        if d.cause == "none" {
            return;
        }
        // The traces below run in that memory.
        gl.second_fill.keep_ends(&gl.fill);
        let b = &gl.second_fill;
        let mut trace = None;
        if d.cause == "memory" && !d.more {
            // Both classifications ask about the same execution. In particular,
            // audited stack copies must not need two instruction-traced replays.
            let (tr, _) = trace_fill(t, s, a, b, a.seed);
            if traced_copies(&tr, t, &g().fill, a, b, &mut d) {
                d.cause = "copy".to_owned();
                d.fields = format!(" copied={}", d.copied);
            } else if (!t.masked.is_empty() || !t.copied_stores.is_empty()) && !d.bytes.is_empty() && traced_masked(&tr, t, &gl.fill, a, b, &d) {
                d.cause = "masked".to_owned();
                d.fields.push_str(&format!(" masked={}", d.bytes.len()));
            }
            trace = Some(tr);
        }
        if d.cause != "copy" && d.cause != "masked" {
            let mut second_trace = None;
            for &v in allowances {
                let narrowed = compare_fills(t, s, &gl.fill, EXIT as u64, a, b, Some(&t.variants[v].allow));
                if narrowed.cause == "none" || narrowed.cause == "copy" {
                    let stores = &t.variants[v].allow.fill_stores;
                    if !stores.is_empty() {
                        let Some(ta) = &trace else { continue };
                        let (tb, status) = second_trace.get_or_insert_with(|| trace_fill(t, s, a, b, b.seed));
                        if status != "ok" || !traced_stores(ta, tb, &gl.fill, a, b, &d, stores) {
                            continue;
                        }
                    }
                    self.fills.known += 1;
                    gl.sink.fill_state(t.variants[0].id, number as u32, "known", &d.fields, &Apart::default());
                    return;
                }
            }
        }
        match d.cause.as_str() {
            "copy" => self.fills.copies += 1,
            "masked" => self.fills.masked += 1,
            _ => self.fills.failed += 1,
        }
        // DIFFTEST_FILL_TRACES: how many of a test's failing states are traced.
        let traces = gl.cfg.fill_traces.unwrap_or(self.max_print as i32);
        let mut place = Apart::default();
        if d.cause != "copy" && d.cause != "masked" {
            if self.fills.traced < traces {
                place = trace_fills(t, s, a, b, &d);
            }
            self.fills.traced += 1;
        }
        gl.sink.fill_state(t.variants[0].id, number as u32, &d.cause, &d.fields, &place);
    }

}

/// The reference's run of the original with a trace, on the fill of `seed`.
pub fn trace_fill(t: &Test, s: &State, a: &FillRun, b: &FillRun, seed: u64) -> (FillTrace, String) {
    fill_regions(t, s, seed, true);
    let gl = g();
    let mut tr = FillTrace::new(a, b, &gl.fill, gl.code_base);
    // The way in, a block of every trace.
    tr.blocks.push(USER_ENTRY);
    let f = run_reference(t, s, &mut tr);
    (tr, f.status.into_owned())
}

fn trace_fills(t: &Test, s: &State, a: &FillRun, b: &FillRun, d: &FillDiff) -> Apart {
    let (ta, ua) = trace_fill(t, s, a, b, a.seed);
    let (tb, ub) = trace_fill(t, s, a, b, b.seed);
    where_apart(&ta, &tb, &ua, &ub, a, b, d)
}

fn initial_matches(gl: &mut Globals, s: &State, c: &spec::InitialBytes) -> bool {
    let readable = |gl: &mut Globals, address: u32, size: usize| {
        let end = address as u64 + size as u64;
        if end > 1 << 32 {
            return false;
        }
        let mut page = (address & !(PAGE - 1)) as u64;
        while page < end {
            if gl.fill.filled_region(page as u32).is_none() {
                return false;
            }
            page += PAGE as u64;
        }
        gl.lifted.fill_range(&gl.fill, address, size, false);
        true
    };
    let mut address = if c.absolute { 0 } else { s.regs[c.reg as usize] as u32 };
    if c.indirect {
        address = address.wrapping_add(c.pointer_offset);
        if !readable(gl, address, 4) {
            return false;
        }
        address = gl.lifted.rd32(address);
    }
    address = address.wrapping_add(c.offset);
    if let Some((lo, hi)) = c.within {
        return readable(gl, address, 4) && (lo..=hi).contains(&gl.lifted.rd32(address));
    }
    readable(gl, address, c.bytes.len()) && gl.lifted.bytes(address, c.bytes.len()) == &c.bytes[..]
}

/// The guest's layout, which a worker's memory is made from.
pub struct Layout {
    pub code_base: u32,
    /// Its whole pages, in a memory file that all sides of all workers map.
    pub code_fd: i32,
    pub code_size: u32,
    pub fs_base: u32,
    /// (base, size) of the fixed regions of the two layouts: a test uses one,
    /// and the words of a region don't depend on which.
    pub regions: [Vec<(u32, u32)>; 2],
    pub image: Vec<(u32, Vec<u8>)>,
    /// The copies of game functions of all the tests this process may run, by base, each
    /// once; None where that is not known or they overlap, which runs every block's event.
    pub zones: Option<Vec<Zone>>,
}

/// A memory file with `code`, in whole pages.
pub fn code_file(code: &[u8]) -> (i32, u32) {
    let size = (code.len() as u32 + 0xFFF) & !0xFFF;
    let fd = unsafe { libc::memfd_create(c"code".as_ptr(), 0) };
    assert!(fd >= 0 && unsafe { libc::ftruncate(fd, size as i64) } == 0, "cannot create the code's file");
    let mut done = 0;
    while done < code.len() {
        let n = unsafe { libc::write(fd, code[done..].as_ptr().cast(), code.len() - done) };
        assert!(n > 0, "cannot write the code's file");
        done += n as usize;
    }
    (fd, size)
}

/// Makes this thread's process ready to run tests: its guest memory, and the
/// reference's engine. On the thread that will run them.
pub fn setup(layout: Layout, sink: Box<dyn Sink>) {
    let (code_base, code_size, fs_base) = (layout.code_base, layout.code_size, layout.fs_base);
    let code = unsafe { libc::mmap(std::ptr::null_mut(), code_size as usize, libc::PROT_READ, libc::MAP_SHARED, layout.code_fd, 0) };
    assert!(code != libc::MAP_FAILED, "cannot map the code");
    let code: &'static [u8] = unsafe { std::slice::from_raw_parts(code.cast(), code_size as usize) };

    let mut words_all = 0;
    let layouts = layout.regions.map(|regions| {
        let mut out = Vec::with_capacity(regions.len() + 1);
        let mut words = 0u64;
        for (base, size) in regions {
            out.push(Region { base, size, code: false, words });
            words += size as u64 / 4;
        }
        out.push(Region { base: code_base, size: code_size, code: true, words: 0 });
        words_all = words_all.max(words);
        out
    });

    let mut fill = Box::new(Fill::new());
    fill.regions = layouts[0].clone();
    fill.image = layout.image;

    let mut lifted = Box::new(Side::new(true, words_all));
    let mut reference = Box::new(Side::new(true, words_all));
    let mut aside = Box::new(Side::new(true, words_all));
    for side in [&mut lifted, &mut reference, &mut aside] {
        // Code is read-only, so a stray write faults on both sides instead of
        // changing later tests.
        side.map_code(layout.code_fd, code_base, code_size);
        side.commit(MAGIC, PAGE);
        side.commit(GDT, PAGE);
    }

    // The descriptors of a 32-bit task, on a page of guest memory that is the
    // same on every side and that diff compares, so a wild store into it shows.
    let desc = |base: u32, access: u64| {
        let limit = 0xFFFFFu64;
        (limit & 0xFFFF)
            | (((base & 0xFF_FFFF) as u64) << 16)
            | (access << 40)
            | (((limit >> 16) & 0xF) << 48)
            | (0xCu64 << 52)
            | (((base >> 24) as u64) << 56)
    };
    let mut gdt = [0u64; SEL_FS as usize / 8 + 1];
    gdt[SEL_SS0 as usize / 8] = desc(0, 0x93); // ring-0 data
    gdt[SEL_CS as usize / 8] = desc(0, 0xFB); // user code
    gdt[SEL_DATA as usize / 8] = desc(0, 0xF3);
    gdt[SEL_FS as usize / 8] = desc(fs_base, 0xF3);

    let side_ptr: *mut Side = &mut *reference;
    let fill_ptr: *mut Fill = &mut *fill;
    let mut engine = Engine::new(code, code_base, fs_base, side_ptr, fill_ptr);
    let sparse_events = layout.zones.is_some();
    engine.zones = layout.zones.unwrap_or_default();

    let cfg = Config {
        show: std::env::var("DIFFTEST_SHOW").ok().and_then(|v| v.parse().ok()).unwrap_or(4),
        dump: std::env::var("DIFFTEST_DUMP").ok().and_then(|v| {
            let (a, b) = v.split_once(':')?;
            Some((hx(a) as u32, hx(b) as u32))
        }),
        print: false,
        instruction_trace: InstructionTrace::configured(),
        fill_traces: std::env::var("DIFFTEST_FILL_TRACES").ok().and_then(|v| v.parse().ok()),
    };
    let reaches = std::env::var("DIFFTEST_REACHES")
        .map(|v| v.split(',').map(|a| hx(a) as u32).collect())
        .unwrap_or_default();

    let gl = Box::new(Globals {
        fill,
        lifted,
        reference,
        aside,
        first_fill: FillRun::default(),
        second_fill: FillRun::default(),
        state_pages: Vec::new(),
        sparse_events,
        engine,
        folds: Box::new(Folds::new(reaches)),
        code_base,
        fs_base,
        gdt,
        fault_addr: 0,
        sink,
        cfg,
        layouts,
        big: false,
        files: HashMap::new(),
    });
    unsafe { G = Box::into_raw(gl) };
}

/// Before a test: the regions it fills, and the files it reads from anew.
pub fn begin_test(big: bool) {
    let gl = g();
    if gl.big != big {
        gl.big = big;
        gl.fill.regions = gl.layouts[big as usize].clone();
    }
    gl.files.clear();
}

/// Memory goes back and forth with the second fill's pages: the C library
/// would return it to the system between states, and fault it in again.
fn keep_heap() {
    unsafe {
        libc::mallopt(libc::M_TRIM_THRESHOLD, i32::MAX);
        libc::mallopt(libc::M_MMAP_THRESHOLD, i32::MAX);
    }
}

fn install_signals() {
    let mut sa: libc::sigaction = unsafe { std::mem::zeroed() };
    sa.sa_sigaction = on_signal as *const () as usize;
    sa.sa_flags = libc::SA_SIGINFO | libc::SA_NODEFER | libc::SA_ONSTACK;
    unsafe {
        libc::sigemptyset(&mut sa.sa_mask);
        libc::sigaction(libc::SIGPROF, &sa, std::ptr::null_mut());
        // The time limit must not interrupt a demand page being mapped.
        libc::sigaddset(&mut sa.sa_mask, libc::SIGPROF);
        for s in [libc::SIGSEGV, libc::SIGBUS, libc::SIGFPE, libc::SIGILL, libc::SIGTRAP] {
            libc::sigaction(s, &sa, std::ptr::null_mut());
        }
    }
}

/// The states of a test from the text form, with the reader's place.
fn run_text(path: &str, max_print: u32) -> i32 {
    let input: Box<dyn Read> = if path == "-" {
        Box::new(std::io::stdin())
    } else {
        Box::new(File::open(path).unwrap_or_else(|_| die("cannot open spec")))
    };
    let mut r = BufReader::with_capacity(1 << 20, input);
    let mut image: Vec<(u32, Vec<u8>)> = Vec::new();
    let mut t = Test::new();
    // The test's run, from its first state on, and the state being read,
    // which runs when its lines end.
    let mut run: Option<TestRun> = None;
    let mut state: Option<State> = None;
    let mut states = 0usize;
    let mut have_layout = false;
    let mut line_bytes: Vec<u8> = Vec::new();
    loop {
        line_bytes.clear();
        if r.read_until(b'\n', &mut line_bytes).unwrap_or(0) == 0 {
            break;
        }
        if line_bytes.last() == Some(&b'\n') {
            line_bytes.pop();
        }
        if line_bytes.is_empty() {
            continue;
        }
        let line = String::from_utf8_lossy(&line_bytes).into_owned();
        let f: Vec<&str> = line.split_ascii_whitespace().collect();
        if f.is_empty() {
            continue;
        }
        let (tag, f) = (f[0], &f[1..]);
        let word = |k: usize| f.get(k).copied().unwrap_or("");
        match tag {
            "L" => {
                let code = std::fs::read(word(1)).unwrap_or_else(|_| die(&format!("cannot open {}", word(1))));
                let (code_fd, code_size) = code_file(&code);
                // The regions of the tests without the BIG region, then after a `+` those of
                // the tests with it (harness::layouts).
                let split = f[3..].iter().position(|w| *w == "+").map_or(f.len(), |k| 3 + k);
                let pairs = |w: &[&str]| -> Vec<(u32, u32)> { w.chunks_exact(2).map(|p| (hx(p[0]) as u32, hx(p[1]) as u32)).collect() };
                let regions = pairs(&f[3..split]);
                let big = pairs(f.get(split + 1..).unwrap_or(&[]));
                setup(
                    Layout {
                        code_base: hx(word(0)) as u32,
                        code_fd,
                        code_size,
                        fs_base: hx(word(2)) as u32,
                        regions: [regions, big],
                        image: std::mem::take(&mut image),
                        zones: None,
                    },
                    Box::new(TextSink::new()),
                );
                have_layout = true;
            }
            "R" => {
                let bytes = std::fs::read(word(1)).unwrap_or_else(|_| die(&format!("cannot open {}", word(1))));
                if have_layout {
                    g().fill.image.push((hx(word(0)) as u32, bytes));
                } else {
                    image.push((hx(word(0)) as u32, bytes));
                }
            }
            "T" => {
                if !have_layout {
                    die("spec has no layout line");
                }
                t = Test::new();
                states = 0;
                t.variants.push(spec::Variant { id: hx(word(0)) as u32, ..Default::default() });
                t.entry = hx(word(1)) as u32;
                t.opts = hx(word(2)) as u32;
                if t.opts & OPT_IMAGE != 0 && g().fill.image.is_empty() {
                    die("a test starts from the image's data, which the spec has no R line of");
                }
                t.first = hx(if word(3).is_empty() { "0" } else { word(3) }) as usize;
                begin_test(false);
            }
            "Y" => begin_test(true),
            "S" => {
                run_pending(&mut run, &mut state, &t, max_print);
                let mut s = State::default();
                s.seed = hx(word(0));
                for k in 0..8 {
                    s.regs[k] = hx(word(1 + k)) as u32 as i64;
                }
                s.eflags = hx(word(9)) as u32 as i64;
                state = Some(s);
                states += 1;
            }
            "V" => {
                run_pending(&mut run, &mut state, &t, max_print);
                t.reserve = states;
            }
            "X" => {
                let s = state.as_mut().unwrap();
                let mut x = civ3_gen::state::X87 { cw: hx(word(0)) as i64, sw: hx(word(1)) as i64, tag: hx(word(2)) as i64, regs: [0; 8] };
                for k in 0..8 {
                    x.regs[k] = hx(word(3 + k));
                }
                s.x87 = Some(x);
            }
            "F" => state.as_mut().unwrap().write_file(hx(word(0)) as i64, word(1)),
            "0" => state.as_mut().unwrap().write_zeros(hx(word(0)) as i64, hx(word(1)) as i64),
            "W" => {
                let room = state.as_mut().unwrap().reserve(hx(word(0)) as i64, hx(word(1)) as usize);
                if r.read_exact(room).is_err() {
                    die(&format!("spec ends in the bytes of: {line}"));
                }
            }
            "E" => {
                run_pending(&mut run, &mut state, &t, max_print);
                if run.is_none() {
                    run = Some(TestRun::new(&t, max_print));
                }
                run.as_mut().unwrap().finish(&t);
                run = None;
                g().sink.test_done();
            }
            _ => {
                spec::head_line(&mut t, tag, f, &line);
            }
        }
    }
    if globals_ready() {
        g().sink.test_done();
    }
    0
}

fn run_pending(run: &mut Option<TestRun>, state: &mut Option<State>, t: &Test, max_print: u32) {
    let Some(s) = state.take() else { return };
    if run.is_none() {
        *run = Some(TestRun::new(t, max_print));
    }
    run.as_mut().unwrap().state(t, &s);
}

extern "C" fn test_thread(p: *mut libc::c_void) -> *mut libc::c_void {
    unsafe {
        let mut prof: libc::sigset_t = std::mem::zeroed();
        libc::sigemptyset(&mut prof);
        libc::sigaddset(&mut prof, libc::SIGPROF);
        libc::pthread_sigmask(libc::SIG_UNBLOCK, &prof, std::ptr::null_mut());
        // The signal handler's stack: for a fault on a full host stack, and
        // for the translator, which a jump to code not seen yet starts.
        let stack = libc::mmap(std::ptr::null_mut(), SIGNAL_STACK, libc::PROT_READ | libc::PROT_WRITE, libc::MAP_PRIVATE | libc::MAP_ANONYMOUS, -1, 0);
        let ss = libc::stack_t { ss_sp: stack, ss_flags: 0, ss_size: SIGNAL_STACK };
        libc::sigaltstack(&ss, std::ptr::null_mut());
        let f = &mut *p.cast::<&mut dyn FnMut()>();
        f();
    }
    std::ptr::null_mut()
}

/// Runs `f` where tests can run: on a thread with the host stack the lifted code
/// recurses on, with the signals its runs take.
pub fn on_test_thread(mut f: impl FnMut()) {
    keep_heap();
    install_signals();
    let mut f: &mut dyn FnMut() = &mut f;
    unsafe {
        // The time limit's SIGPROF goes to the tests' thread, as this one
        // blocks it.
        let mut prof: libc::sigset_t = std::mem::zeroed();
        libc::sigemptyset(&mut prof);
        libc::sigaddset(&mut prof, libc::SIGPROF);
        libc::pthread_sigmask(libc::SIG_BLOCK, &prof, std::ptr::null_mut());
        let stack = libc::mmap(
            std::ptr::null_mut(),
            PAGE as usize + HOST_STACK,
            libc::PROT_READ | libc::PROT_WRITE,
            libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE,
            -1,
            0,
        );
        if stack == libc::MAP_FAILED || libc::mprotect(stack, PAGE as usize, libc::PROT_NONE) != 0 {
            die("cannot map the host stack");
        }
        STACK_GUARD = stack.cast();
        let mut attr: libc::pthread_attr_t = std::mem::zeroed();
        libc::pthread_attr_init(&mut attr);
        libc::pthread_attr_setstack(&mut attr, stack.cast::<u8>().add(PAGE as usize).cast(), HOST_STACK);
        let mut thread: libc::pthread_t = std::mem::zeroed();
        if libc::pthread_create(&mut thread, &attr, test_thread, (&raw mut f).cast()) != 0 {
            die("cannot start the tests' thread");
        }
        libc::pthread_join(thread, std::ptr::null_mut());
    }
}

/// The text driver's `main`: a spec from a file or standard input, its lines on
/// standard output.
pub fn text_main(args: &[String]) -> i32 {
    if args.len() < 2 {
        die("usage: driver <spec, or - for standard input> [max failures printed per test]");
    }
    let max_print: u32 = args.get(2).and_then(|v| v.parse().ok()).unwrap_or(4);
    let mut status = 0;
    on_test_thread(|| status = run_text(&args[1], max_print));
    status
}

