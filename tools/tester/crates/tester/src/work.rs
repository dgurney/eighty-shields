//! The workers: forked once the tests exist, as guest memory is per process. They
//! take tests from a counter in shared memory, and leave what they find there, so
//! nothing is planned ahead and no text is read back.

use civ3_engine::driver::{self, Layout, TestRun};
use civ3_engine::fillcheck::{Apart, FillCounts};
use civ3_engine::results::{Counts, Sink};
use crate::selfcheck::patch::Patches;
use civ3_gen::harness::Test;
use std::collections::HashMap;
use std::io::Write;
use std::sync::atomic::{AtomicU64, AtomicUsize, Ordering};
use std::time::Instant;

/// Room for what one worker says. Only what it uses takes memory.
const ARENA: usize = 8 << 30;
const MAX_WORKERS: usize = 512;

fn shared_map(size: usize) -> *mut u8 {
    let p = unsafe { libc::mmap(std::ptr::null_mut(), size, libc::PROT_READ | libc::PROT_WRITE, libc::MAP_SHARED | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE, -1, 0) };
    assert!(p != libc::MAP_FAILED, "cannot map shared memory");
    p.cast()
}

#[repr(C)]
struct WorkerSlot {
    used: AtomicU64,
    /// The test it runs, plus one.
    current: AtomicU64,
    make_micros: AtomicU64,
    cpu_micros: AtomicU64,
    /// When it ran out of tests, from the workers' start: how evenly they ended.
    done_micros: AtomicU64,
}

#[repr(C)]
struct Control {
    next: AtomicUsize,
    workers: [WorkerSlot; MAX_WORKERS],
}

/// What a test's last states said, by its id. Only the worker running it writes it.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct TestSlot {
    pub has_counts: u32,
    pub has_fills: u32,
    pub counts: Counts,
    pub fills: [u32; 5],
    pub micros: u64,
}

pub struct Shared {
    control: *mut Control,
    slots: *mut TestSlot,
    arenas: Vec<*mut u8>,
    ntests: usize,
}

impl Shared {
    pub fn new(ntests: usize, workers: usize) -> Shared {
        Shared {
            control: shared_map(std::mem::size_of::<Control>()).cast(),
            slots: shared_map(ntests.max(1) * std::mem::size_of::<TestSlot>()).cast(),
            arenas: (0..workers).map(|_| shared_map(ARENA)).collect(),
            ntests,
        }
    }

    fn control(&self) -> &Control {
        unsafe { &*self.control }
    }

    pub fn slot(&self, tid: usize) -> TestSlot {
        assert!(tid < self.ntests);
        unsafe { *self.slots.add(tid) }
    }

    pub fn arena(&self, worker: usize) -> &[u8] {
        let used = self.control().workers[worker].used.load(Ordering::Acquire) as usize;
        unsafe { std::slice::from_raw_parts(self.arenas[worker], used) }
    }

    pub fn make_micros(&self) -> u64 {
        self.control().workers.iter().map(|w| w.make_micros.load(Ordering::Relaxed)).sum()
    }

    pub fn cpu_micros(&self) -> u64 {
        self.control().workers.iter().map(|w| w.cpu_micros.load(Ordering::Relaxed)).sum()
    }

    pub fn run_micros(&self) -> u64 {
        (0..self.ntests).map(|k| self.slot(k).micros).sum()
    }

    /// When the first and the last worker ran out of tests, in seconds.
    pub fn ends(&self, workers: usize) -> (f64, f64) {
        let done = self.control().workers[..workers].iter().map(|w| w.done_micros.load(Ordering::Relaxed) as f64 * 1e-6);
        done.fold((f64::MAX, 0.0), |(a, b), t| (a.min(t), b.max(t)))
    }

    /// How many of the plan's `total` tests the workers took. Fewer than all only
    /// when a drain stopped them, as they stop taking only then.
    pub fn taken(&self, total: usize) -> usize {
        self.control().next.load(Ordering::Relaxed).min(total)
    }

    pub fn current(&self, worker: usize) -> u64 {
        self.control().workers[worker].current.load(Ordering::Relaxed)
    }
}

impl Drop for Shared {
    fn drop(&mut self) {
        unsafe {
            libc::munmap(self.control.cast(), std::mem::size_of::<Control>());
            libc::munmap(self.slots.cast(), self.ntests.max(1) * std::mem::size_of::<TestSlot>());
            for a in &self.arenas {
                libc::munmap((*a).cast(), ARENA);
            }
        }
    }
}

// What a record of the arena is: its first byte.
const R_DIFFERS: u8 = 1;
const R_SKIPPED: u8 = 2;
const R_FILL: u8 = 3;
const R_COVER: u8 = 4;
const R_FINDINGS: u8 = 5;
const R_REACHED: u8 = 6;

/// Writes records into a worker's arena: little-endian, and read back by `Reader`.
struct ShmSink {
    arena: *mut u8,
    at: usize,
    used: *const AtomicU64,
    slots: *mut TestSlot,
    /// The ids of the run's own tests end here: for the planted bugs' runs of them,
    /// whose failures are expected, only the counts are kept.
    reported: u32,
}

impl ShmSink {
    fn bytes(&mut self, b: &[u8]) {
        assert!(self.at + b.len() < ARENA, "a worker's results are over {ARENA} bytes");
        unsafe { std::ptr::copy_nonoverlapping(b.as_ptr(), self.arena.add(self.at), b.len()) };
        self.at += b.len();
    }

    fn u8(&mut self, v: u8) {
        self.bytes(&[v]);
    }

    fn u32(&mut self, v: u32) {
        self.bytes(&v.to_le_bytes());
    }

    fn u64(&mut self, v: u64) {
        self.bytes(&v.to_le_bytes());
    }

    fn text(&mut self, s: &str) {
        self.u32(s.len() as u32);
        self.bytes(s.as_bytes());
    }

    fn slot(&mut self, id: u32) -> &mut TestSlot {
        unsafe { &mut *self.slots.add(id as usize) }
    }

    fn findings(&mut self, id: u32, states: u32, inputs: &[Finding]) {
        self.u8(R_FINDINGS);
        self.u32(id);
        self.u32(states);
        self.u32(inputs.len() as u32);
        for f in inputs {
            self.text(&f.input);
            self.u32(f.random);
            self.u32(f.edge);
            self.text(&f.why);
        }
    }

    fn publish(&self) {
        unsafe { (*self.used).store(self.at as u64, Ordering::Release) };
    }
}

impl Sink for ShmSink {
    fn differs(&mut self, known: bool, id: u32, state: u32, fields: &str, faults: Option<(u64, u64)>) {
        if id >= self.reported {
            return;
        }
        self.u8(R_DIFFERS);
        self.u8(known as u8);
        self.u32(id);
        self.u32(state);
        self.u8(faults.is_some() as u8);
        let (l, u) = faults.unwrap_or((0, 0));
        self.u64(l);
        self.u64(u);
        self.text(fields);
    }

    fn not_compared(&mut self, id: u32, state: u32, why: &str, lifted: &str, reference: &str, lifted_fault: u64, reference_fault: u64, eip: u32) {
        if id >= self.reported {
            return;
        }
        self.u8(R_SKIPPED);
        self.u32(id);
        self.u32(state);
        self.u8((why == "trapped") as u8);
        self.u64(lifted_fault);
        self.u64(reference_fault);
        self.u32(eip);
        self.text(lifted);
        self.text(reference);
    }

    fn reached(&mut self, id: u32, state: u32) {
        if id >= self.reported {
            return;
        }
        self.u8(R_REACHED);
        self.u32(id);
        self.u32(state);
    }

    fn fill_state(&mut self, id: u32, state: u32, cause: &str, fields: &str, apart: &Apart) {
        if id >= self.reported {
            return;
        }
        self.u8(R_FILL);
        self.u32(id);
        self.u32(state);
        self.text(cause);
        self.text(fields);
        let pair = |p: Option<(u32, u32)>| p.map_or((u64::MAX, 0), |(a, b)| (a as u64, b as u64));
        let (branch, read, write) = (apart.branch.map_or(u64::MAX, |b| b as u64), pair(apart.read), pair(apart.write));
        self.u64(branch);
        self.u64(read.0);
        self.u32(read.1 as u32);
        self.u64(write.0);
        self.u32(write.1 as u32);
        let reference = apart.reference.as_ref();
        self.u8(reference.is_some() as u8);
        self.text(reference.map_or("", |r| &r.0));
        self.text(reference.map_or("", |r| &r.1));
    }

    fn fill_counts(&mut self, id: u32, f: &FillCounts) {
        let s = self.slot(id);
        s.has_fills = 1;
        s.fills = [f.checked, f.failed, f.copies, f.masked, f.known];
    }

    fn counts(&mut self, id: u32, n: &Counts) {
        let s = self.slot(id);
        s.has_counts = 1;
        s.counts = *n;
    }

    fn cover(&mut self, id: u32, blocks: &[(u32, u32)]) {
        if id >= self.reported {
            return;
        }
        self.u8(R_COVER);
        self.u32(id);
        self.u32(blocks.len() as u32);
        for (a, n) in blocks {
            self.u32(*a);
            self.u32(*n);
        }
    }

    fn took(&mut self, id: u32, micros: u64) {
        self.slot(id).micros += micros;
    }

    fn test_done(&mut self) {
        self.publish();
    }

    fn text(&mut self, _line: &str) {}
}

/// The summary of what ranges.check found of a test's states, as they would go by.
#[derive(Default, Clone)]
pub struct Finding {
    pub input: String,
    pub random: u32,
    pub edge: u32,
    /// Of its first state with the input.
    pub why: String,
}

pub struct Line {
    pub known: bool,
    pub state: u32,
    /// Starts with a space.
    pub fields: String,
    pub faults: Option<(u64, u64)>,
}

pub struct Skip {
    pub state: u32,
    pub trapped: bool,
    pub lifted: String,
    pub reference: String,
    pub lifted_fault: u64,
    pub reference_fault: u64,
    pub eip: u32,
}

pub struct FillLine {
    pub state: u32,
    pub cause: String,
    pub fields: String,
    pub apart: Apart,
}

/// What the workers said, by test.
#[derive(Default)]
pub struct Results {
    pub lines: HashMap<u32, Vec<Line>>,
    pub skipped: HashMap<u32, Vec<Skip>>,
    pub fills: HashMap<u32, Vec<FillLine>>,
    pub covered: HashMap<u32, Vec<(u32, u32)>>,
    pub findings: HashMap<u32, (u32, Vec<Finding>)>,
    /// The states whose reference reached an address of DIFFTEST_REACHES.
    pub reached: Vec<(u32, u32)>,
}

struct Reader<'a> {
    b: &'a [u8],
    at: usize,
}

impl<'a> Reader<'a> {
    fn u8(&mut self) -> u8 {
        self.at += 1;
        self.b[self.at - 1]
    }

    fn u32(&mut self) -> u32 {
        self.at += 4;
        u32::from_le_bytes(self.b[self.at - 4..self.at].try_into().unwrap())
    }

    fn u64(&mut self) -> u64 {
        self.at += 8;
        u64::from_le_bytes(self.b[self.at - 8..self.at].try_into().unwrap())
    }

    fn text(&mut self) -> String {
        let n = self.u32() as usize;
        self.at += n;
        String::from_utf8_lossy(&self.b[self.at - n..self.at]).into_owned()
    }
}

/// Reads an arena's records into `out`.
pub fn read_arena(arena: &[u8], out: &mut Results) {
    let mut r = Reader { b: arena, at: 0 };
    let opt = |v: u64, second: u32| (v != u64::MAX).then_some((v as u32, second));
    while r.at < arena.len() {
        match r.u8() {
            R_DIFFERS => {
                let known = r.u8() != 0;
                let id = r.u32();
                let state = r.u32();
                let has = r.u8() != 0;
                let (l, u) = (r.u64(), r.u64());
                let fields = r.text();
                out.lines.entry(id).or_default().push(Line { known, state, fields, faults: has.then_some((l, u)) });
            }
            R_SKIPPED => {
                let id = r.u32();
                let state = r.u32();
                let trapped = r.u8() != 0;
                let (lifted_fault, reference_fault) = (r.u64(), r.u64());
                let eip = r.u32();
                let lifted = r.text();
                let reference = r.text();
                out.skipped.entry(id).or_default().push(Skip { state, trapped, lifted, reference, lifted_fault, reference_fault, eip });
            }
            R_FILL => {
                let id = r.u32();
                let state = r.u32();
                let cause = r.text();
                let fields = r.text();
                let branch = r.u64();
                let (read, read_at) = (r.u64(), r.u32());
                let (write, write_at) = (r.u64(), r.u32());
                let has = r.u8() != 0;
                let (a, b) = (r.text(), r.text());
                let apart = Apart {
                    branch: (branch != u64::MAX).then_some(branch as u32),
                    read: opt(read, read_at),
                    write: opt(write, write_at),
                    reference: has.then_some((a, b)),
                };
                out.fills.entry(id).or_default().push(FillLine { state, cause, fields, apart });
            }
            R_REACHED => {
                let (id, state) = (r.u32(), r.u32());
                out.reached.push((id, state));
            }
            R_COVER => {
                let id = r.u32();
                let n = r.u32();
                let list = out.covered.entry(id).or_default();
                for _ in 0..n {
                    let (a, s) = (r.u32(), r.u32());
                    list.push((a, s));
                }
            }
            R_FINDINGS => {
                let id = r.u32();
                let states = r.u32();
                let n = r.u32();
                let mut list = Vec::with_capacity(n as usize);
                for _ in 0..n {
                    let input = r.text();
                    let (random, edge) = (r.u32(), r.u32());
                    let why = r.text();
                    list.push(Finding { input, random, edge, why });
                }
                out.findings.insert(id, (states, list));
            }
            other => panic!("a record of kind {other} in a worker's results"),
        }
    }
}

/// What the workers run and how.
pub struct Plan<'a> {
    pub tests: &'a [Test],
    /// The tests to run: their ids. The variants run in theirs.
    pub work: Vec<usize>,
    pub symbols: &'a HashMap<String, u32>,
    pub masked: &'a [i64],
    pub copied_stores: &'a [(u32, (u32, u32))],
    pub nstates: usize,
    pub seed: i64,
    pub max_print: u32,
    pub code_fd: i32,
    pub code_size: u32,
    pub image: Vec<(u32, Vec<u8>)>,
    pub code_base: u32,
    pub fs_base: u32,
    pub regions: [Vec<(u32, u32)>; 2],
    pub zones: Option<Vec<civ3_engine::dbt::context::Zone>>,
    /// Where to keep the specs of the tests whose group or description this
    /// matches, for debugging; the layout's lines come first.
    pub keep: Option<KeepSpecs>,
    /// The planted bugs' runs of tests, which the workers take after `work`.
    pub planted: Vec<PlantedRun>,
}

impl Plan<'_> {
    /// How many tests the workers take: the run's own, then the planted bugs' runs.
    pub fn count(&self) -> usize {
        self.work.len() + self.planted.len()
    }

    /// How many test runs the first `taken` of them are, with their variants.
    pub fn runs(&self, taken: usize) -> usize {
        let test = |k: usize| if k < self.work.len() { self.work[k] } else { self.planted[k - self.work.len()].test };
        (0..taken).map(|k| 1 + self.tests[test(k)].variants.len()).sum()
    }
}

/// A test's run with a planted bug on. Its variants' results are in the slots from
/// `first_slot`, in the driver's order.
#[derive(Clone, Copy)]
pub struct PlantedRun {
    pub plant: usize,
    pub test: usize,
    pub first_slot: usize,
}

pub struct KeepSpecs {
    pub dir: std::path::PathBuf,
    pub filter: Option<civ3_gen::regex::Regex>,
    pub layout: Vec<String>,
}

fn worker(plan: &Plan, patches: &mut Patches, shared: &Shared, index: usize, start: Instant) {
    let control = shared.control();
    let slot = &control.workers[index];
    // The driver's sink, and what this loop adds to it between tests.
    let sink = Box::into_raw(Box::new(ShmSink { arena: shared.arenas[index], at: 0, used: &slot.used, slots: shared.slots, reported: plan.tests.len() as u32 }));
    patches.writable();
    driver::setup(
        Layout {
            code_base: plan.code_base,
            code_fd: plan.code_fd,
            code_size: plan.code_size,
            fs_base: plan.fs_base,
            regions: plan.regions.clone(),
            image: plan.image.clone(),
            zones: plan.zones.clone(),
        },
        unsafe { Box::from_raw(sink) },
    );
    driver::g().engine.share_trace_output();
    let mut wire = Vec::new();
    let mut make_micros = 0u64;
    loop {
        // While the heavy runs drain, the tests that run finish and no other starts.
        if civ3_golden::heavy::draining().is_some() {
            break;
        }
        let k = control.next.fetch_add(1, Ordering::Relaxed);
        if k >= plan.count() {
            break;
        }
        let (test, planted) = if k < plan.work.len() {
            (plan.work[k], None)
        } else {
            let planted = plan.planted[k - plan.work.len()];
            patches.select(planted.plant);
            (planted.test, Some(planted))
        };
        let t = &plan.tests[test];
        civ3_gen::profile::family(&t.group);
        slot.current.store(test as u64 + 1, Ordering::Relaxed);
        let mut d = crate::conv::driver_test(t, plan.tests, plan.symbols, plan.masked, plan.copied_stores, plan.nstates);
        let mut spec = if planted.is_none() { keep_spec(plan, t, &d) } else { None };
        if let Some(planted) = planted {
            for (v, variant) in d.variants.iter_mut().enumerate() {
                variant.id = (planted.first_slot + v) as u32;
            }
        }
        driver::begin_test(t.big);
        let mut run = TestRun::new(&d, plan.max_print);
        let mut states = t.states(plan.seed, plan.nstates);
        let (n, _) = t.state_counts(plan.nstates);
        let mut found_states = 0u32;
        let mut found: Vec<Finding> = Vec::new();
        let mut at = 0;
        while run.wants_next(&d) {
            civ3_gen::profile::state(test, at);
            let start = Instant::now();
            let st = {
                let _profile = civ3_gen::profile::span("generation");
                states.next()
            };
            let Some(st) = st else { break };
            make_micros += start.elapsed().as_micros() as u64;
            if !st.ranges.is_empty() {
                found_states += 1;
                for (input, why, edge) in &st.ranges {
                    let e = match found.iter_mut().find(|f| f.input == *input) {
                        Some(e) => e,
                        None => {
                            found.push(Finding { input: input.clone(), why: why.clone(), ..Default::default() });
                            found.last_mut().unwrap()
                        }
                    };
                    if *edge {
                        e.edge += 1;
                    } else {
                        e.random += 1;
                    }
                }
            }
            if let Some(f) = &mut spec {
                if at == n {
                    f.write_all(b"V\n").unwrap();
                }
                wire.clear();
                st.encode(&mut wire);
                f.write_all(&wire).unwrap();
            }
            at += 1;
            run.state(&d, st);
        }
        run.finish(&d);
        if let Some(f) = &mut spec {
            f.write_all(b"E\n").unwrap();
        }
        let sink = unsafe { &mut *sink };
        if found_states != 0 && planted.is_none() {
            sink.findings(t.tid as u32, found_states, &found);
        }
        sink.publish();
    }
    slot.make_micros.store(make_micros, Ordering::Relaxed);
    // Once per worker, not per state. Children start with zero resource usage;
    // elapsed spans above include descheduling and are not CPU measurements.
    let mut usage = unsafe { std::mem::zeroed::<libc::rusage>() };
    assert_eq!(unsafe { libc::getrusage(libc::RUSAGE_SELF, &mut usage) }, 0);
    let micros = |t: libc::timeval| t.tv_sec as u64 * 1_000_000 + t.tv_usec as u64;
    slot.cpu_micros.store(micros(usage.ru_utime) + micros(usage.ru_stime), Ordering::Relaxed);
    if let Some(dir) = std::env::var_os("CIV3R_PROFILE") {
        std::fs::create_dir_all(&dir).expect("create resource profile directory");
        let bytes = driver::g().fill.byte_counts.get();
        let cache = driver::g().engine.cache_counts;
        let text = format!("user_us\tsystem_us\tpeak_rss_kib\tminor_faults\tmajor_faults\tfilled_bytes\tinput_reference_restore_copied_bytes\tcomparison_span_bytes\tfill_snapshot_copied_bytes\tdbt_entry_hits\tdbt_entry_misses\tdbt_translation_requests\tparent_pid\n{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", micros(usage.ru_utime), micros(usage.ru_stime), civ3_golden::usage::peak_rss_kib(&usage), usage.ru_minflt, usage.ru_majflt, bytes[0], bytes[1], bytes[2], bytes[3], cache[0], cache[1], cache[2], unsafe { libc::getppid() });
        std::fs::write(std::path::Path::new(&dir).join(format!("resource-{}.tsv", std::process::id())), text).expect("write worker resource profile");
    }
    slot.done_micros.store(start.elapsed().as_micros() as u64, Ordering::Relaxed);
    civ3_gen::profile::finish();
    unsafe { &mut *sink }.publish();
}

/// `--keep-specs`: starts a copy of the test's spec, the text the driver also reads,
/// having checked that the lines say what `d` holds.
fn keep_spec(plan: &Plan, t: &Test, d: &civ3_engine::spec::Test) -> Option<std::fs::File> {
    let keep = plan.keep.as_ref()?;
    if keep.filter.as_ref().is_some_and(|re| !re.search(&t.group) && !re.search(&t.desc)) {
        return None;
    }
    let head = crate::conv::head_lines(t, plan.tests, plan.symbols, plan.masked, plan.copied_stores);
    let mut parsed = crate::conv::from_lines(&head);
    parsed.reserve = d.reserve;
    assert!(parsed == *d, "the spec of test {} says other than its fields:\n{}\n{parsed:?}\n{d:?}", t.tid, head.join("\n"));
    let mut f = std::fs::File::create(keep.dir.join(format!("spec_{}.bin", t.tid))).unwrap();
    for line in keep.layout.iter().chain(&head) {
        writeln!(f, "{line}").unwrap();
    }
    // A test of the BIG region runs in the layout that has it (driver::begin_test).
    if t.big {
        writeln!(f, "Y").unwrap();
    }
    Some(f)
}

/// The end of what a worker said on its standard error, which is the code under
/// test's as well (its warnings of what the model does not do): shown for a worker
/// that failed.
fn tail(fd: i32) -> String {
    let size = unsafe { libc::lseek(fd, 0, libc::SEEK_END) }.max(0) as usize;
    let n = size.min(4000);
    let mut text = vec![0u8; n];
    let got = unsafe { libc::pread(fd, text.as_mut_ptr().cast(), n, (size - n) as i64) }.max(0) as usize;
    String::from_utf8_lossy(&text[..got]).into_owned()
}

/// Forks the workers and waits for them. An error names the test a failed one ran.
pub fn run(plan: &Plan, patches: &mut Patches, shared: &Shared, workers: usize) -> Result<(), String> {
    let mut pids = Vec::with_capacity(workers);
    let mut stderrs = Vec::with_capacity(workers);
    let start = Instant::now();
    // What these ask for goes to the person who asked.
    let captured = std::env::var_os("DIFFTEST_TRACE").is_none() && std::env::var_os("DIFFTEST_DUMP").is_none();
    for k in 0..workers {
        let err = unsafe { libc::memfd_create(c"stderr".as_ptr(), 0) };
        assert!(err >= 0, "cannot make a worker's standard error");
        stderrs.push(err);
        let pid = unsafe { libc::fork() };
        assert!(pid >= 0, "cannot fork");
        if pid == 0 {
            if captured {
                unsafe { libc::dup2(err, 2) };
            }
            driver::on_test_thread(|| worker(plan, patches, shared, k, start));
            unsafe { libc::_exit(0) };
        }
        pids.push(pid);
    }
    let mut failure = Ok(());
    let mut left = workers;
    while left != 0 {
        let mut status = 0;
        let pid = unsafe { libc::wait(&mut status) };
        if pid < 0 {
            return Err("waiting for the workers failed".to_owned());
        }
        let Some(k) = pids.iter().position(|p| *p == pid) else { continue };
        left -= 1;
        if status != 0 && failure.is_ok() {
            let current = shared.current(k);
            let what = if current == 0 {
                String::new()
            } else {
                let t = &plan.tests[current as usize - 1];
                format!(" in {} | {}", t.group, t.desc)
            };
            failure = Err(format!("a worker failed{what} (wait status {status:#x}):\n{}", tail(stderrs[k])));
            // No point in the rest of the run.
            for p in &pids {
                unsafe { libc::kill(*p, libc::SIGKILL) };
            }
        }
    }
    for fd in stderrs {
        unsafe { libc::close(fd) };
    }
    failure
}
