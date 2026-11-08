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
//!   U <id> <state> <field>=<native>/<unicorn> ...        Unicorn disagrees with the host CPU (the oracle only)
//!   Z <id> <state> <trapped|inconclusive> status=<lifted>/<reference> fault=<lifted>/<reference> eip=<reference>
//!                                                         a state not compared
//!   R <id> <passed> <failed> <trapped> <inconclusive> <unicorn-wrong> <known>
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
use crate::dbt::{Engine, Mode, Stop, X87};
use crate::fillcheck::{FillCounts, FillDiff, FillPage, FillRun, FillTrace, SECOND_FILL, compare_fills, traced_copies, traced_masked, where_apart};
use crate::folds::Folds;
use crate::lifted::{self, LiftedIn};
use crate::memory::{Fill, GDT, MAGIC, OPT_COVER, OPT_FUNC, OPT_IMAGE, OPT_NO_DEMAND, OPT_SMALL_FILL, OPT_TRAPS, OPT_X87, PAGE, Region, Side, USER_ENTRY, USER_FRAME, next};
use crate::spec::{self, Allow, KIND_STATUS, Ran, State, Test, hx};

/// Where the stubs of exit read (gen_overrides.EXIT): unmapped.
pub const EXIT: u32 = 0x0E0E_0000;
/// Windows' selectors (as lift.py's SEGREG reads them): user-mode code and
/// flat data, the TEB in FS, and a ring-0 stack for Unicorn's way in.
pub const SEL_CS: u32 = 0x23;
pub const SEL_DATA: u32 = 0x2B;
pub const SEL_FS: u32 = 0x53;
pub const SEL_SS0: u32 = 0x18;
/// The host stack the tests run on, with a guard page below it. Lifted code
/// recurses on the host stack as the guest code does on its own, with larger
/// frames: the game gives a guest thread 16 times its guest stack
/// (hle::host_stack_for), and so does the driver, for the largest guest stack
/// of the tester's layouts (harness.py: STACK_SIZE and DEEP_STACK_SIZE).
const HOST_STACK: usize = 16 * (0x18000 + 0xF8000);
const SIGNAL_STACK: usize = 1 << 20;

pub struct Config {
    pub show: i32,
    pub dump: Option<(u32, u32)>,
    pub print: bool,
    pub fill_traces: Option<i32>,
}

/// What the signal handler and the test's run share.
pub struct Globals {
    pub fill: Box<Fill>,
    pub lifted: Box<Side>,
    pub reference: Box<Side>,
    pub engine: Box<Engine>,
    pub folds: Box<Folds>,
    pub code_base: u32,
    pub fs_base: u32,
    pub gdt: [u64; SEL_FS as usize / 8 + 1],
    pub fault_addr: u64,
    pub out: Vec<u8>,
    pub cfg: Config,
    pub files: HashMap<String, Vec<u8>>,
    #[cfg(feature = "oracle")]
    pub oracle: crate::oracle::Oracle,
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
    eprintln!("driver: {msg}");
    std::process::exit(2)
}

fn fill_on_fault(addr: u64) -> bool {
    let gl = g();
    let fill = &*gl.fill;
    #[cfg(feature = "oracle")]
    if let Some(a) = crate::oracle::in_space(addr) {
        return gl.oracle.side.fill_on_fault(fill, a & !(PAGE - 1));
    }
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
    #[cfg(feature = "oracle")]
    if crate::oracle::on_signal(sig) {
        return;
    }
    if sig == libc::SIGPROF && !in_lifted {
        return; // the limit expired just after the code finished
    }
    if !in_lifted {
        let rip = unsafe { (*uctx.cast::<libc::ucontext_t>()).uc_mcontext.gregs[libc::REG_RIP as usize] };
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
}

/// What a state writes before it runs, on the lifted side.
fn write_state(gl: &mut Globals, s: &State) {
    for (addr, path) in &s.files {
        let bytes = unsafe { &*file(gl, path) };
        side_write(&mut gl.lifted, &gl.fill, *addr, bytes.as_ptr(), bytes.len());
    }
    for (addr, size) in &s.zeros {
        gl.lifted.fill_range(&gl.fill, *addr, *size as usize, true);
        unsafe { std::ptr::write_bytes(gl.lifted.at(*addr), 0, *size as usize) };
    }
    for (addr, bytes) in &s.writes {
        side_write(&mut gl.lifted, &gl.fill, *addr, bytes.as_ptr(), bytes.len());
    }
    let frame = [s.eflags, MAGIC];
    side_write(&mut gl.lifted, &gl.fill, s.regs[4], frame.as_ptr().cast(), 8);
}

/// Wild pointers reach the driver's pages too: each state starts them afresh,
/// on both sides, so that a store into the descriptors cannot break later
/// runs, and diff compares them.
pub fn driver_pages(mem: *mut u8, gdt: &[u64], t: &Test, s: &State) {
    let user_frame = [t.entry, SEL_CS, 0x202, s.regs[4], SEL_DATA];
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
    let gl = g();
    gl.lifted.release();
    gl.reference.release();
    #[cfg(feature = "oracle")]
    crate::oracle::release(gl);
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
}

fn copy_to_reference(gl: &mut Globals) {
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
        #[cfg(feature = "oracle")]
        crate::oracle::copy_page(gl, page, size);
        k += n;
    }
}

/// The lifted side anew, for the next variant, with the reference's as it is.
fn fill_lifted(t: &Test, s: &State) {
    let gl = g();
    gl.lifted.release();
    write_state(gl, s);
    gl.lifted.fill_kept_pages(&gl.fill);
    driver_pages(gl.lifted.mem, &gl.gdt, t, s);
}

/// How many states a test's kept pages (Side::keep_pages) serve, before one
/// that finds out anew which pages its states touch.
const STICKY_STATES: usize = 8;

/// Before a state's memory is made.
fn plan_kept_pages(k: usize) {
    let gl = g();
    // The state before this was the one that found out.
    if k % STICKY_STATES == 1 {
        let mut pages: Vec<u32> = gl.lifted.region_pages.iter().chain(&gl.reference.region_pages).copied().collect();
        pages.sort_unstable();
        pages.dedup();
        if pages.len() <= 256 {
            gl.lifted.keep_pages(&pages);
            gl.reference.keep_pages(&pages);
        }
    }
    if k % STICKY_STATES == 0 {
        gl.lifted.drop_kept_pages();
        gl.reference.drop_kept_pages();
    }
}

fn run_lifted(t: &Test, s: &State, fn_: *mut libc::c_void) -> Final {
    let gl = g();
    // Lifted code reads c.rflags only after a publish: a call or tail jump
    // into a function that reads flags on entry, or a return from one that
    // returns them. Random flags (those split_eflags takes) instead of the
    // all-clear default make a missing publish show.
    let mut rng = s.seed ^ 0x5DEE_CE66D;
    let rflags = next(&mut rng) as u32 & 0x244CC5;
    let input = LiftedIn {
        regs: s.regs,
        st: s.st,
        mem: gl.lifted.mem,
        fs_base: gl.fs_base,
        rflags,
        cw: s.cw,
        sw: s.sw,
        tag: s.tag,
        x87: s.x87 as u8,
    };
    let out = lifted::run(&input, fn_, t.max_seconds);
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
    };
    if trace {
        mode.cover = false;
        mode.log_blocks = true;
        mode.log_writes = true;
    }
    #[cfg(feature = "oracle")]
    if !trace {
        mode.cover = true;
    }
    mode
}

/// The state's x87 registers and the SSE control register, as the reference
/// starts with them. Without an X line those Unicorn's reset leaves, all zero
/// (so a precision of 24 bits), but for the tags, which it calls valid: the
/// hardware's say empty, so that its stack has room to push.
pub fn x87_of(s: &State) -> (X87, u32) {
    let x = if s.x87 {
        X87 { cw: s.cw, sw: s.sw, tag: s.tag, st: s.st.map(to_f80) }
    } else {
        X87 { cw: 0, sw: 0, tag: 0xFFFF, st: [(0, 0); 8] }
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
    let (regs, out) = Engine::run(mode, t.entry, s.regs, &x, mxcsr, t.max_blocks, folds);
    let gl = g();
    let mut f = Final { regs, cw: out.cw, sw: out.sw, tag: out.tag, st: out.st, eip: gl.engine.eip, ..Default::default() };
    match gl.engine.stop {
        Stop::Returned => f.status = Cow::Borrowed("ok"),
        Stop::Interrupt(0) => f.status = Cow::Borrowed("de"),
        // As Unicorn tells it, which has no interrupt for it.
        Stop::Interrupt(6) => f.status = Cow::Borrowed("uc:Invalid instruction (UC_ERR_INSN_INVALID)"),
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

macro_rules! out {
    ($($arg:tt)*) => {
        { let _ = writeln!(g().out, $($arg)*); }
    };
}

fn flush() {
    let gl = g();
    let mut done = 0;
    while done < gl.out.len() {
        let n = unsafe { libc::write(1, gl.out[done..].as_ptr().cast(), gl.out.len() - done) };
        if n <= 0 {
            std::process::exit(2);
        }
        done += n as usize;
    }
    gl.out.clear();
}

#[derive(Default, Clone, Copy)]
struct Counts {
    pass: u32,
    fail: u32,
    trapped: u32,
    inconclusive: u32,
    uc_wrong: u32,
    known: u32,
}

/// A test's run, a state at a time as the spec gives them: the tester makes
/// each as the driver runs the one before, and a part of a test can have
/// thousands of states of a world each, which are never held together.
struct TestRun {
    fn_: *mut libc::c_void,
    max_print: u32,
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
    fn new(t: &Test, max_print: u32) -> Self {
        lifted::set_redirects(&[]);
        let fn_ = lifted::find_fn(t.entry);
        if fn_.is_null() {
            // Once for the test, if its states are split over several specs.
            for v in &t.variants {
                if t.first == 0 {
                    out!("F {:x} 0 missing-function={:x}/\nR {:x} 0 1 0 0 0 0", v.id, t.entry, v.id);
                } else {
                    out!("R {:x} 0 0 0 0 0 0", v.id);
                }
            }
        }
        let needs_ran = cfg!(feature = "oracle") || t.variants.iter().any(|v| !v.allow.when.is_empty());
        Self {
            fn_,
            max_print,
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

    fn state(&mut self, t: &Test, s: &State) {
        let k = self.next;
        self.next += 1;
        if self.fn_.is_null() || (k >= t.reserve && self.counts.iter().all(|n| self.compared(n, t) > 0)) {
            return;
        }
        let start = Instant::now();
        self.run_state(t, s, k);
        self.took += start.elapsed();
    }

    fn run_state(&mut self, t: &Test, s: &State, k: usize) {
        let gl = g();
        let number = t.first + k;
        plan_kept_pages(k);
        fill_regions(t, s, s.seed, true);
        // Capture the predicate before either implementation can change an
        // input pointer or the string it points to. An unmapped input cannot
        // match.
        let initial_matches: Vec<bool> = t.variants.iter().map(|v| v.allow.initial.iter().all(|c| initial_matches(gl, s, c))).collect();

        // The reference's run, which all the variants are compared against.
        if gl.cfg.print {
            eprintln!("  uc state {:x} {:x}", t.variants[0].id, number);
        }
        let mut u = run_reference(t, s, std::ptr::null_mut());
        let mut ran: Vec<(u32, u32)> = Vec::new();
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
        if gl.folds.reached {
            out!("Q {:x} {:x}", t.variants[0].id, number);
        }
        #[cfg(feature = "oracle")]
        {
            let unicorn = crate::oracle::check(t, s, number, &u, &ran);
            crate::oracle::after(t, s, &u, unicorn, number, self.max_print, &mut self.counts[0].uc_wrong);
        }

        // Whether the first variant's lifted run, the original's, called
        // through a pointer to no function: a state whose garbage the
        // original calls, which the others are not compared on either.
        let mut garbage_call = false;
        let mut first_fill = FillRun::default();
        let mut fill_allowances: Vec<usize> = Vec::new();
        let compared_before = self.counts[0].pass + self.counts[0].known;
        for v in 0..t.variants.len() {
            let var = &t.variants[v];
            // Every state not compared: a whole function's state that the
            // original does not run to its end is one that the game does not
            // make (tests/README.md, "Reachable states").
            let skip = |why: &str, l_status: &str, l_fault: u64, u: &Final| {
                out!(
                    "Z {:x} {:x} {} status={}/{} fault={:x}/{:x} eip={:x}",
                    var.id, number, why, l_status, u.status, l_fault, u.fault, u.eip
                );
            };
            if v > 0 {
                fill_lifted(t, s);
            }
            if u.status == "timeout" {
                // Not run on the lifted side, which might run into its own
                // limit. Snippets end by construction, so there the test is
                // broken; a function may not end from a random state.
                if t.opts & OPT_FUNC != 0 {
                    self.counts[v].inconclusive += 1;
                    skip("inconclusive", "-", 0, &u);
                } else {
                    let n = &mut self.counts[v];
                    if n.fail < self.max_print {
                        out!("F {:x} {:x} status=-/timeout eip={:x}", var.id, number, u.eip);
                    }
                    n.fail += 1;
                }
                continue;
            }
            lifted::set_redirects(&var.redirect);
            if v == 0 && t.fill_check {
                first_fill = FillRun::begin(s.seed, &gl.lifted);
            }
            let mut l = run_lifted(t, s, self.fn_);
            if v == 0 && t.fill_check {
                first_fill.finish(l.clone(), &gl.lifted);
            }
            // A stub of a function that ends the process (exit) reads EXIT as
            // its first instruction: both runs stop there with the memory of
            // the call, which is compared as a return's. Nothing sees the
            // registers that the process ends with, nor the depth it was
            // called at.
            let exits = l.status == "fault" && u.status == "fault" && l.fault == EXIT as u64 && u.fault == EXIT as u64;
            if exits {
                l.status = Cow::Borrowed("ok");
                l.regs = u.regs;
            }
            let saved_u_status = u.status.clone();
            if exits {
                u.status = Cow::Borrowed("ok");
            }
            lifted::set_redirects(&[]);
            // Where the original's run shows no precondition of a c line, the
            // variant's allowance does not hold.
            let strict = Allow::default();
            let holds = initial_matches[v] && (var.allow.when.is_empty() || var.allow.when.iter().any(|r| ran_matches(r, &ran)));
            let allow = if holds { &var.allow } else { &strict };
            if allow.known_fill {
                fill_allowances.push(v);
            }
            let mut d = String::new();
            let no_function = l.status.contains(":indirect call to an address with no function");
            if v == 0 && no_function {
                garbage_call = true;
            }
            if t.opts & OPT_FUNC != 0
                && (u.status == "wild"
                    || u.bad_return
                    || (u.status == "fault" && u.fault_read && l.status == "ok")
                    || (no_function && u.status != "ok")
                    || garbage_call
                    || (t.opts & OPT_X87 != 0 && u.sw & 0x40 != 0 && s.sw & 0x40 == 0))
            {
                // Inconclusive: a whole function returned through a slot that
                // did not hold its return address (the lifted code returns
                // structurally), out of the code or into it; or it ran out of
                // demand pages on a load into a dead register (the compiler
                // drops such loads, but not stores); or it called through a
                // pointer to no function, which the reference runs from
                // wherever it points until that faults (a state's garbage
                // vtable that lands in the code, where the place of each
                // test's code decides what happens), or in the original's own
                // lifted run whatever the reference made of it; or the x87
                // stack under/overflowed (the function expected different x87
                // arguments; tags are not modelled).
                self.counts[v].inconclusive += 1;
                skip("inconclusive", &l.status, l.fault, &u);
                if exits {
                    u.status = saved_u_status;
                }
                continue;
            }
            let bad;
            if l.status != u.status {
                d = format!(" status={}/{}", l.status, u.status);
                if l.status == "fault" || u.status == "fault" {
                    d.push_str(&format!(" fault={:x}/{:x}", l.fault, u.fault));
                }
                bad = allow.kinds & KIND_STATUS == 0;
            } else if l.status == "ok" {
                let mut sides = Sides {
                    lifted: &mut gl.lifted,
                    reference: &mut gl.reference,
                    fill: &gl.fill,
                    regions: &gl.fill.regions,
                    show: gl.cfg.show,
                };
                bad = diff(t, s, &l, &u, &gl.folds, allow, &mut sides, &mut d);
            } else {
                // Both trapped the same way. Fault addresses are not compared:
                // the compiled code may reorder independent loads.
                self.counts[v].trapped += 1;
                skip("trapped", &l.status, l.fault, &u);
                if exits {
                    u.status = saved_u_status;
                }
                continue;
            }
            if exits {
                u.status = saved_u_status;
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
                    out!("D {:x} {:x}{}", var.id, number, d);
                }
                n.known += 1;
            } else {
                if n.fail < self.max_print {
                    out!("F {:x} {:x}{}", var.id, number, d);
                }
                n.fail += 1;
            }
        }
        // The first variant already ran the lifted original on this fill.
        if t.fill_check && self.counts[0].pass + self.counts[0].known > compared_before {
            self.check_fill(t, s, number, &first_fill, &fill_allowances);
        }
    }

    fn finish(&mut self, t: &Test) {
        if self.fn_.is_null() {
            return;
        }
        let gl = g();
        let start = Instant::now();
        if t.fill_check {
            let f = &self.fills;
            out!("W {:x} {:x} {:x} {:x} {:x} {:x}", t.variants[0].id, f.checked, f.failed, f.copies, f.masked, f.known);
        }
        for (v, n) in self.counts.iter().enumerate() {
            out!("R {:x} {:x} {:x} {:x} {:x} {:x} {:x}", t.variants[v].id, n.pass, n.fail, n.trapped, n.inconclusive, n.uc_wrong, n.known);
        }
        if t.opts & OPT_COVER != 0 {
            let mut blocks: Vec<(u32, u32)> = self.covered.drain().collect();
            let mode = mode_of(t, gl, false);
            gl.engine.take_cover(mode, &mut blocks);
            blocks.sort_unstable();
            blocks.dedup_by_key(|b| b.0);
            for chunk in blocks.chunks(64) {
                let mut line = format!("C {:x}", t.variants[0].id);
                for (a, n) in chunk {
                    line.push_str(&format!(" {a:x}:{n:x}"));
                }
                out!("{}", line);
            }
        }
        // The time of all its variants.
        self.took += start.elapsed();
        out!("P {:x} {:x} 0 0 0", t.variants[0].id, self.took.as_micros());
        #[cfg(feature = "oracle")]
        crate::oracle::finish_test(t);
    }

    /// The first variant's lifted run is `a`; the second's fill is anew here.
    fn check_fill(&mut self, t: &Test, s: &State, number: usize, a: &FillRun, allowances: &[usize]) {
        let gl = g();
        fill_regions(t, s, s.seed ^ SECOND_FILL, false);
        let mut b = FillRun::begin(s.seed ^ SECOND_FILL, &gl.lifted);
        lifted::set_redirects(&[]);
        let f = run_lifted(t, s, self.fn_);
        b.finish(f, &gl.lifted);

        let mut pages: HashMap<u32, FillPage> = HashMap::new();
        let mut d = compare_fills(t, s, &gl.fill, EXIT as u64, a, &b, &mut pages, None);
        self.fills.checked += 1;
        if d.cause == "memory" && !d.more && self.is_traced_copy(t, s, a, &b, &d, number) {
            d.copied += d.bytes.len();
            d.bytes.clear();
            d.cause = "copy".to_owned();
            d.fields = format!(" copied={}", d.copied);
        }
        if d.cause == "memory" && !t.masked.is_empty() && !d.bytes.is_empty() && !d.more && self.is_traced_masked(t, s, a, &b, &d, number) {
            d.cause = "masked".to_owned();
            d.fields.push_str(&format!(" masked={}", d.bytes.len()));
        }
        if d.cause == "none" {
            return;
        }
        if d.cause != "copy" && d.cause != "masked" {
            for &v in allowances {
                let mut narrowed_pages = HashMap::new();
                let narrowed = compare_fills(t, s, &gl.fill, EXIT as u64, a, &b, &mut narrowed_pages, Some(&t.variants[v].allow));
                if narrowed.cause == "none" || narrowed.cause == "copy" {
                    self.fills.known += 1;
                    out!("G {:x} {:x} known{}", t.variants[0].id, number, d.fields);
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
        let mut place = String::new();
        if d.cause != "copy" && d.cause != "masked" {
            if self.fills.traced < traces {
                place = trace_fills(t, s, a, &b, &d);
            }
            self.fills.traced += 1;
        }
        out!("G {:x} {:x} {}{}{}", t.variants[0].id, number, d.cause, d.fields, place);
    }

    fn is_traced_copy(&self, t: &Test, s: &State, a: &FillRun, b: &FillRun, d: &FillDiff, number: usize) -> bool {
        let (tr, _) = trace_fill(t, s, a, b, a.seed);
        let native = traced_copies(&tr, &g().fill, a, b, d);
        #[cfg(feature = "oracle")]
        crate::oracle::check_traced(t, s, a, b, d, native, false, &tr.blocks, number);
        let _ = number;
        native
    }

    fn is_traced_masked(&self, t: &Test, s: &State, a: &FillRun, b: &FillRun, d: &FillDiff, number: usize) -> bool {
        let (tr, _) = trace_fill(t, s, a, b, a.seed);
        let native = traced_masked(&tr, t, d);
        #[cfg(feature = "oracle")]
        crate::oracle::check_traced(t, s, a, b, d, native, true, &tr.blocks, number);
        let _ = number;
        native
    }
}

/// The reference's run of the original with a trace, on the fill of `seed`.
pub fn trace_fill(t: &Test, s: &State, a: &FillRun, b: &FillRun, seed: u64) -> (FillTrace, String) {
    fill_regions(t, s, seed, true);
    let gl = g();
    let mut tr = FillTrace::new(a, b, &gl.fill, gl.code_base);
    // The way in that Unicorn's runs had, whose block its traces show.
    tr.blocks.push(USER_ENTRY);
    let f = run_reference(t, s, &mut tr);
    (tr, f.status.into_owned())
}

fn trace_fills(t: &Test, s: &State, a: &FillRun, b: &FillRun, d: &FillDiff) -> String {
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
    let mut address = s.regs[c.reg as usize];
    if c.indirect {
        address = address.wrapping_add(c.pointer_offset);
        if !readable(gl, address, 4) {
            return false;
        }
        address = gl.lifted.rd32(address);
    }
    address = address.wrapping_add(c.offset);
    readable(gl, address, c.bytes.len()) && gl.lifted.bytes(address, c.bytes.len()) == &c.bytes[..]
}

fn setup(line: &str) {
    let f: Vec<&str> = line.split_ascii_whitespace().collect();
    let code_base = hx(f[1]) as u32;
    let fs_base = hx(f[3]) as u32;
    let mut code = std::fs::read(f[2]).unwrap_or_else(|_| die(&format!("cannot open {}", f[2])));
    let code_size = (code.len() as u32 + 0xFFF) & !0xFFF;
    code.resize(code_size as usize, 0);
    let code: &'static [u8] = Box::leak(code.into_boxed_slice());

    let mut fill = Box::new(Fill::new());
    let mut words = 0u64;
    for p in f[4..].chunks_exact(2) {
        let (base, size) = (hx(p[0]) as u32, hx(p[1]) as u32);
        fill.regions.push(Region { base, size, code: false, words });
        words += size as u64 / 4;
    }
    fill.regions.push(Region { base: code_base, size: code_size, code: true, words: 0 });

    let mut lifted = Box::new(Side::new(true, words));
    let mut reference = Box::new(Side::new(true, words));
    for side in [&mut lifted, &mut reference] {
        side.commit(code_base, code_size);
        unsafe { std::ptr::copy_nonoverlapping(code.as_ptr(), side.at(code_base), code.len()) };
        // Code is read-only, so a stray write faults on both sides instead of
        // changing later tests.
        side.read_only(code_base, code_size);
        side.commit(MAGIC, PAGE);
        side.commit(GDT, PAGE);
    }

    // Unicorn has no FS base register in 32-bit mode: load FS from a GDT,
    // which also holds the user-mode descriptors. Its page is the same on
    // every side, and diff compares it.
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
    let engine = Engine::new(code, code_base, fs_base, side_ptr, fill_ptr);

    let cfg = Config {
        show: std::env::var("DIFFTEST_SHOW").ok().and_then(|v| v.parse().ok()).unwrap_or(4),
        dump: std::env::var("DIFFTEST_DUMP").ok().and_then(|v| {
            let (a, b) = v.split_once(':')?;
            Some((hx(a) as u32, hx(b) as u32))
        }),
        print: std::env::var_os("DIFFTEST_TRACE").is_some(),
        fill_traces: std::env::var("DIFFTEST_FILL_TRACES").ok().and_then(|v| v.parse().ok()),
    };
    let reaches = std::env::var("DIFFTEST_REACHES")
        .map(|v| v.split(',').map(|a| hx(a) as u32).collect())
        .unwrap_or_default();

    let gl = Box::new(Globals {
        fill,
        lifted,
        reference,
        engine,
        folds: Box::new(Folds::new(reaches)),
        code_base,
        fs_base,
        gdt,
        fault_addr: 0,
        out: Vec::with_capacity(1 << 16),
        cfg,
        files: HashMap::new(),
        #[cfg(feature = "oracle")]
        oracle: crate::oracle::Oracle::new(code, code_base, code_size, &gdt, words),
    });
    unsafe { G = Box::into_raw(gl) };
    #[cfg(feature = "oracle")]
    crate::oracle::open();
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

fn run(args: &[String]) -> i32 {
    if args.len() < 2 {
        die("usage: driver <spec, or - for standard input> [max failures printed per test]");
    }
    let max_print: u32 = args.get(2).and_then(|v| v.parse().ok()).unwrap_or(4);
    let input: Box<dyn Read> = if args[1] == "-" {
        Box::new(std::io::stdin())
    } else {
        Box::new(File::open(&args[1]).unwrap_or_else(|_| die("cannot open spec")))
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
                setup(&line);
                have_layout = true;
                g().fill.image = std::mem::take(&mut image);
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
                g().files.clear();
            }
            "S" => {
                run_pending(&mut run, &mut state, &t, max_print);
                let mut s = State { seed: hx(word(0)), ..Default::default() };
                for k in 0..8 {
                    s.regs[k] = hx(word(1 + k)) as u32;
                }
                s.eflags = hx(word(9)) as u32;
                state = Some(s);
                states += 1;
            }
            "V" => {
                run_pending(&mut run, &mut state, &t, max_print);
                t.reserve = states;
            }
            "X" => {
                let s = state.as_mut().unwrap();
                s.x87 = true;
                s.cw = hx(word(0)) as u16;
                s.sw = hx(word(1)) as u16;
                s.tag = hx(word(2)) as u16;
                for k in 0..8 {
                    s.st[k] = hx(word(3 + k));
                }
            }
            "F" => state.as_mut().unwrap().files.push((hx(word(0)) as u32, word(1).to_owned())),
            "0" => state.as_mut().unwrap().zeros.push((hx(word(0)) as u32, hx(word(1)) as u32)),
            "W" => {
                let mut b = vec![0u8; hx(word(1)) as usize];
                if r.read_exact(&mut b).is_err() {
                    die(&format!("spec ends in the bytes of: {line}"));
                }
                state.as_mut().unwrap().writes.push((hx(word(0)) as u32, b));
            }
            "E" => {
                run_pending(&mut run, &mut state, &t, max_print);
                if run.is_none() {
                    run = Some(TestRun::new(&t, max_print));
                }
                run.as_mut().unwrap().finish(&t);
                run = None;
                flush();
            }
            _ => {
                spec::head_line(&mut t, tag, f, &line);
            }
        }
    }
    if globals_ready() {
        flush();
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

struct Args {
    args: Vec<String>,
    status: i32,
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
        let a = &mut *p.cast::<Args>();
        a.status = run(&a.args);
    }
    std::ptr::null_mut()
}

/// The driver's `main`, which the C++ side calls, with C's arguments.
///
/// # Safety
/// As C's `main` gets them.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn civ3_engine_main(argc: c_int, argv: *const *const c_char) -> c_int {
    let args: Vec<String> = (0..argc as isize)
        .map(|k| unsafe { std::ffi::CStr::from_ptr(*argv.offset(k)) }.to_string_lossy().into_owned())
        .collect();
    keep_heap();
    install_signals();
    unsafe {
        // The tests run on a thread of their own, for its stack; the time
        // limit's SIGPROF goes to it, as this one blocks it.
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
        let mut a = Args { args, status: 0 };
        let mut thread: libc::pthread_t = std::mem::zeroed();
        if libc::pthread_create(&mut thread, &attr, test_thread, (&raw mut a).cast()) != 0 {
            die("cannot start the tests' thread");
        }
        libc::pthread_join(thread, std::ptr::null_mut());
        a.status
    }
}
