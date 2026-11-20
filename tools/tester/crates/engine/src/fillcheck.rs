//! The second fill.
//!
//! The bytes a state does not write hold the fill, random words that no game
//! gives the code. A state whose outcome depends on them reads garbage,
//! whether or not the original crashes on it (README.md, "Reachable states").
//! With the Z line, each state that the test's first variant compared (the
//! original's lifted code against the reference) keeps that lifted run and
//! runs it once with another fill, and fails where the two runs end otherwise:
//! in how they ended, their registers, the x87 results, or a byte of memory
//! that either run changed or that the state wrote (G line). The lifted code
//! stands for the original: it was just found to run this state as the
//! original does, it is the recompiler's, which the other suites test
//! instruction by instruction, and it is native, so the check adds one lifted
//! run, not another reference's. A byte that both runs left as its fill
//! differs between them and is no outcome; a byte that each run copied from
//! the same place of its fill is a copy. Copies from unset stack locals need
//! the stack audit's evidence that no decision reads them (traced_masked).
//! For the first failing states of a test, the reference runs
//! the original on both fills with a trace, which gives where the runs went
//! apart and the last read of a byte of the fill before it.

use rustc_hash::FxHashMap as HashMap;
use std::mem::MaybeUninit;

use crate::compare::{Final, is_nan};
use crate::lifted;
use crate::memory::{Fill, GDT, MAGIC, OPT_NAN_ANY, OPT_X87, PAGE, Side};
use crate::spec::{Allow, MemRange, REG_NAMES, RangeBase, State, Test};

pub const SECOND_FILL: u64 = 0xC2B2_AE3D_27D4_EB4F;
const PAGE_SIZE: usize = PAGE as usize;
/// The differing bytes that no copy explains kept of a state (split_copies).
// A copied DATE can carry 63 text-tail bytes plus DataIO's four-byte last_error.
const SHOWN_BYTES: usize = 128;

pub type PageBytes = Box<[u8; PAGE_SIZE]>;

/// Scratch storage stays uninitialized until a whole page has been written.
fn new_page() -> Box<MaybeUninit<[u8; PAGE_SIZE]>> {
    Box::new_uninit()
}

/// Copies of pages by address, in one buffer that a worker's states reuse.
#[derive(Default)]
struct PageStore {
    /// Sorted.
    at: Vec<u32>,
    bytes: Vec<[u8; PAGE_SIZE]>,
}

impl PageStore {
    fn clear(&mut self) {
        self.at.clear();
        self.bytes.clear();
    }

    fn get(&self, page: u32) -> Option<&[u8; PAGE_SIZE]> {
        self.at.binary_search(&page).ok().map(|k| &self.bytes[k])
    }

    /// Copies these pages of `side`, sorted and each once.
    fn keep(&mut self, side: &Side, pages: &[u32], fill: &Fill) {
        self.at.clear();
        self.at.extend_from_slice(pages);
        self.bytes.clear();
        self.bytes.reserve(pages.len());
        for (k, &page) in pages.iter().enumerate() {
            unsafe { std::ptr::copy_nonoverlapping(side.at(page), self.bytes.as_mut_ptr().add(k).cast::<u8>(), PAGE_SIZE) };
        }
        unsafe { self.bytes.set_len(pages.len()) };
        fill.count_bytes(3, pages.len() * PAGE_SIZE);
    }
}

/// A lifted run of a state: what it started from, and how it ended. The pages as it left
/// them stay in its memory, so long as nothing else runs there (keep_ends).
pub struct FillRun {
    pub seed: u64,
    pub f: Final,
    start: PageStore,
    /// The pages the run touched, sorted.
    touched: Vec<u32>,
    memory: *const Side,
    end: PageStore,
}

impl Default for FillRun {
    fn default() -> Self {
        Self { seed: 0, f: Final::default(), start: PageStore::default(), touched: Vec::new(), memory: std::ptr::null(), end: PageStore::default() }
    }
}

impl FillRun {
    /// Before the run: what fill_regions left in `side`.
    pub fn begin(&mut self, seed: u64, side: &Side, fill: &Fill) {
        self.seed = seed;
        self.end.clear();
        self.memory = std::ptr::null();
        self.touched.clear();
        self.touched.extend_from_slice(&side.region_pages);
        self.touched.extend([MAGIC, GDT]);
        self.touched.sort_unstable();
        self.touched.dedup();
        self.start.keep(side, &self.touched, fill);
        self.touched.clear();
    }

    /// After the run, in the memory `begin` was given.
    pub fn finish(&mut self, f: Final, side: &Side) {
        self.f = f;
        self.touched.extend_from_slice(&side.region_pages);
        self.touched.extend_from_slice(&side.demand_pages);
        self.touched.extend([MAGIC, GDT]);
        self.touched.sort_unstable();
        self.touched.dedup();
        self.memory = side;
    }

    /// Whether a run has finished here since the last `clear`.
    pub fn finished(&self) -> bool {
        !self.touched.is_empty()
    }

    pub fn clear(&mut self) {
        self.touched.clear();
    }

    /// `side`, as `begin` found it of the `n` region pages it kept first: they are the ones
    /// fill_regions listed, which the next variant starts from as well. Sorted, they can
    /// be made accessible together.
    pub fn restore(&self, f: &Fill, side: &mut Side, pages: &[u32]) {
        let mut k = 0;
        while k < pages.len() {
            let mut n = 1;
            while k + n < pages.len() && pages[k + n] == pages[k] + n as u32 * PAGE {
                n += 1;
            }
            side.fill_range(f, pages[k], n * PAGE_SIZE, true);
            for &page in &pages[k..k + n] {
                let from = self.start.get(page).expect("a page begin kept");
                unsafe { std::ptr::copy_nonoverlapping(from.as_ptr(), side.at(page), PAGE_SIZE) };
                f.count_bytes(1, PAGE_SIZE);
            }
            k += n;
        }
    }

    /// Whether `side` is the memory that holds the run's pages.
    pub fn is_in(&self, side: &Side) -> bool {
        std::ptr::eq(self.memory, side)
    }

    /// Copies the pages as the run left them, before its memory runs anything else.
    pub fn keep_ends(&mut self, fill: &Fill) {
        if self.memory.is_null() {
            return;
        }
        self.end.keep(unsafe { &*self.memory }, &self.touched, fill);
        self.memory = std::ptr::null();
    }

    /// The page as the run left it, if it touched it.
    fn end_page(&self, page: u32) -> Option<&[u8; PAGE_SIZE]> {
        self.touched.binary_search(&page).ok()?;
        if self.memory.is_null() {
            return self.end.get(page);
        }
        Some(unsafe { &*(*self.memory).at(page).cast::<[u8; PAGE_SIZE]>() })
    }

    pub fn initial<'a>(&self, f: &Fill, page: u32, out: &'a mut MaybeUninit<[u8; PAGE_SIZE]>) -> &'a [u8; PAGE_SIZE] {
        match self.start.get(page) {
            Some(p) => unsafe { std::ptr::copy_nonoverlapping(p.as_ptr(), out.as_mut_ptr().cast::<u8>(), PAGE_SIZE) },
            None => f.initial_words(out.as_mut_ptr().cast::<u8>(), page, self.seed),
        }
        unsafe { out.assume_init_ref() }
    }

    fn initial_bytes<'a>(&self, f: &Fill, page: u32, out: &'a mut MaybeUninit<[u8; PAGE_SIZE]>) -> &'a [u8; PAGE_SIZE] {
        self.initial(f, page, out)
    }

    pub fn final_bytes<'a>(&self, f: &Fill, page: u32, out: &'a mut MaybeUninit<[u8; PAGE_SIZE]>) -> &'a [u8; PAGE_SIZE] {
        match self.end_page(page) {
            Some(p) => {
                unsafe { std::ptr::copy_nonoverlapping(p.as_ptr(), out.as_mut_ptr().cast::<u8>(), PAGE_SIZE) };
                f.count_bytes(1, PAGE_SIZE);
                unsafe { out.assume_init_ref() }
            },
            None => self.initial(f, page, out),
        }
    }

    /// `initial` without its copy: the page as `begin` kept it, or else made anew in
    /// `made`, which holds it for as long as the caller reads it.
    fn initial_page<'a>(&'a self, f: &Fill, page: u32, made: &mut Vec<PageBytes>) -> &'a [u8; PAGE_SIZE] {
        if let Some(p) = self.start.get(page) {
            return p;
        }
        let mut p = new_page();
        f.initial_words(p.as_mut_ptr().cast::<u8>(), page, self.seed);
        let p = unsafe { p.assume_init() };
        let at: *const [u8; PAGE_SIZE] = &*p;
        made.push(p);
        // A box's bytes stay where they are when the box moves, and `made` outlives the
        // reader (compare_fills).
        unsafe { &*at }
    }

    pub fn ended(&self, exit: u64) -> bool {
        self.f.status == "ok" || (self.f.status == "fault" && self.f.fault == exit)
    }
}

/// Each page either run touched: the initial and final bytes of both.
struct FillPage<'a> {
    ia: &'a [u8; PAGE_SIZE],
    ib: &'a [u8; PAGE_SIZE],
    fa: &'a [u8; PAGE_SIZE],
    fb: &'a [u8; PAGE_SIZE],
}

#[derive(Default)]
pub struct FillDiff {
    pub cause: String, // status, registers, x87, memory, copy, or none
    pub fields: String,
    pub bytes: Vec<u32>, // differing bytes that are no copies
    pub copied: usize,   // differing bytes that are copies
    pub more: bool,      // more bytes than `bytes` differ, which are no copies
}

#[derive(Default)]
pub struct FillCounts {
    pub checked: u32,
    pub failed: u32,
    pub copies: u32,
    pub masked: u32,
    pub known: u32,
    pub traced: i32,
}

fn hex(v: u64) -> String {
    format!("{v:x}")
}

fn rd32(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]])
}

/// Splits the differing bytes `d` (sorted) into copies of the fill, bytes
/// that each run holds from the same other place of its own initial bytes,
/// and the others. A copy starts where four differing bytes, none more than
/// 16 apart (a struct copied whole, with its padding between fields the state
/// wrote, which differ in neither run), are the initial bytes of one place in
/// both runs, so that a computed value matches a place of the fill by chance
/// once in 2^64, and goes on while the bytes after it are at the same shift;
/// fewer bytes are copies only at a shift found so for the state, as the tail
/// of a copy whose other bytes the state wrote.
fn split_copies(t: &Test, pages: &HashMap<u32, &FillPage<'_>>, d: &[u32], others: &mut Vec<u32>, copied: &mut usize, more: &mut bool) {
    if d.is_empty() {
        return;
    }
    const OFFSET: u32 = PAGE - 1;
    let at = |a: u32| pages.get(&(a & !OFFSET));
    let matches = |x: u32, shift: u32| {
        if shift == 0 {
            return false;
        }
        let from = x.wrapping_add(shift);
        // An unset local can be a later decision's input (#351). Its copy needs
        // the stack audit's evidence, checked by traced_masked, not a value match.
        if from >= t.dead_lo && from < t.dead_hi {
            return false;
        }
        let Some(src) = at(from) else { return false };
        let dst = at(x).unwrap();
        let (o, q) = ((from & OFFSET) as usize, (x & OFFSET) as usize);
        src.ia[o] == dst.fa[q] && src.ib[o] == dst.fb[q]
    };
    // The places of the fill, by their initial bytes in both runs: those
    // where the fills differ, which a differing byte's copy is from. Made at
    // the first search.
    let mut starts: Vec<u32> = Vec::new();
    let mut offsets: Vec<u32> = Vec::new();
    let mut known: Vec<u32> = Vec::new();
    let mut i = 0;
    while i < d.len() {
        let mut shift = {
            let mut found = 0;
            let near = i + 4 <= d.len() && (i + 1..i + 4).all(|k| d[k] - d[k - 1] <= 16);
            if near {
                if starts.is_empty() {
                    starts = vec![0; 0x10001];
                    for p in pages.values() {
                        for o in 0..PAGE_SIZE {
                            if p.ia[o] != p.ib[o] {
                                starts[((p.ia[o] as usize) << 8 | p.ib[o] as usize) + 1] += 1;
                            }
                        }
                    }
                    for k in 1..starts.len() {
                        starts[k] += starts[k - 1];
                    }
                    offsets = vec![0; *starts.last().unwrap() as usize];
                    let mut next: Vec<u32> = starts[..0x10000].to_vec();
                    for (page, p) in pages {
                        for o in 0..PAGE_SIZE {
                            if p.ia[o] != p.ib[o] {
                                let key = (p.ia[o] as usize) << 8 | p.ib[o] as usize;
                                offsets[next[key] as usize] = page + o as u32;
                                next[key] += 1;
                            }
                        }
                    }
                }
                let p = at(d[i]).unwrap();
                let o = (d[i] & OFFSET) as usize;
                let key = (p.fa[o] as usize) << 8 | p.fb[o] as usize;
                for c in starts[key]..starts[key + 1] {
                    let s = offsets[c as usize].wrapping_sub(d[i]);
                    if (i..i + 4).all(|k| matches(d[k], s)) {
                        found = s;
                        break;
                    }
                }
            }
            found
        };
        if shift != 0 {
            if !known.contains(&shift) {
                known.push(shift);
            }
        } else {
            for &k in &known {
                if matches(d[i], k) {
                    shift = k;
                    break;
                }
            }
        }
        if shift == 0 {
            // The state fails: no more is shown of it than its first bytes.
            others.push(d[i]);
            i += 1;
            if others.len() == SHOWN_BYTES {
                *more = true;
                return;
            }
            continue;
        }
        let mut j = i + 1;
        while j < d.len() && d[j] - d[j - 1] <= 16 && matches(d[j], shift) {
            j += 1;
        }
        *copied += j - i;
        i = j;
    }
}

pub fn compare_fills(
    t: &Test,
    s: &State,
    fill: &Fill,
    exit: u64,
    a: &FillRun,
    b: &FillRun,
    allow: Option<&Allow>,
) -> FillDiff {
    let mut out = FillDiff::default();
    let add = |fields: &mut String, field: &str, av: &str, bv: &str| {
        fields.push(' ');
        fields.push_str(field);
        fields.push('=');
        fields.push_str(av);
        fields.push('/');
        fields.push_str(bv);
    };
    if a.f.status != b.f.status || (a.f.status == "fault" && a.f.fault != b.f.fault) {
        out.cause = "status".to_owned();
        add(&mut out.fields, "status", &a.f.status, &b.f.status);
        if a.f.status == "fault" || b.f.status == "fault" {
            add(&mut out.fields, "fault", &hex(a.f.fault), &hex(b.f.fault));
        }
        return out;
    }
    if !a.ended(exit) {
        out.cause = "none".to_owned(); // both trapped alike, which only a test that expects it compares
        return out;
    }
    if a.f.status == "ok" {
        for k in 0..8 {
            if (a.f.regs[k] ^ b.f.regs[k]) & t.gpr_mask[k] != 0 && !allow.is_some_and(|al| al.regs >> k & 1 != 0) {
                if out.cause.is_empty() {
                    out.cause = "registers".to_owned();
                }
                add(&mut out.fields, REG_NAMES[k], &hex(a.f.regs[k] as u64), &hex(b.f.regs[k] as u64));
            }
        }
        if t.opts & OPT_X87 != 0 {
            // What the function leaves on the x87 stack: the values it pushed
            // beyond what it was given, its TOP, control word and the
            // condition codes the test compares. Popped values are dead.
            let (ta, tb, t0) = (((a.f.sw >> 11) & 7) as u32, ((b.f.sw >> 11) & 7) as u32, ((s.x87_or_empty().sw >> 11) & 7) as u32);
            let mut x87 = false;
            if ta != tb {
                x87 = true;
                add(&mut out.fields, "top", &hex(ta as u64), &hex(tb as u64));
            }
            if (a.f.sw ^ b.f.sw) & t.sw_mask != 0 {
                x87 = true;
                add(&mut out.fields, "fsw", &hex(a.f.sw as u64), &hex(b.f.sw as u64));
            }
            if a.f.cw != b.f.cw {
                x87 = true;
                add(&mut out.fields, "fcw", &hex(a.f.cw as u64), &hex(b.f.cw as u64));
            }
            if ta == tb {
                for k in 0..(t0.wrapping_sub(ta) & 7) {
                    let (va, vb) = (a.f.st[((ta + k) & 7) as usize], b.f.st[((ta + k) & 7) as usize]);
                    if va != vb && !(t.opts & OPT_NAN_ANY != 0 && is_nan(va) && is_nan(vb)) {
                        x87 = true;
                        add(&mut out.fields, &format!("st{k}"), &lifted::f80_str(va.0, va.1), &lifted::f80_str(vb.0, vb.1));
                    }
                }
            }
            if x87 && out.cause.is_empty() {
                out.cause = "x87".to_owned();
            }
        }
    }
    // Memory, byte by byte: a byte differs where its final values do, unless
    // each run left its initial value there (the fill, which differs). The
    // dead frame below the stack is not compared: what a returned function
    // left there is a local, and one that decided something shows in what it
    // decided.
    let mut list: Vec<u32> = a.touched.iter().chain(&b.touched).copied().collect();
    list.sort_unstable();
    list.dedup();
    let masks: HashMap<u32, u32> = t.masks.iter().copied().collect();
    let final_word = |address: u32| {
        let mut result = 0u32;
        let mut page = new_page();
        for k in 0..4u32 {
            let x = address.wrapping_add(k);
            let page = b.final_bytes(fill, x & !(PAGE - 1), &mut page);
            result |= (page[(x & (PAGE - 1)) as usize] as u32) << (8 * k);
        }
        result
    };
    let mut allowed: Vec<(u32, u32)> = Vec::new();
    if let Some(al) = allow {
        for r in &al.ranges {
            let r: &MemRange = r;
            if r.base == RangeBase::Object {
                continue;
            }
            if matches!(r.base, RangeBase::Elements | RangeBase::RegElements) {
                let vector = if r.base == RangeBase::Elements { r.at } else { (s.regs[r.at as usize] as u32).wrapping_add(r.vector_off) };
                for object in crate::compare::vector_elements(|a| Some(final_word(a)), vector, r.at_off) {
                    allowed.push((object.wrapping_add(r.offset), r.size));
                }
                continue;
            }
            if r.base == RangeBase::Items {
                for object in crate::compare::list_objects(|a| Some(final_word(a)), r.at, r.at_off) {
                    allowed.push((object.wrapping_add(r.offset), r.size));
                }
                continue;
            }
            let base = match r.base {
                RangeBase::Reg => s.regs[r.at as usize] as u32,
                RangeBase::Ptr => final_word(r.at),
                RangeBase::RegPtr => final_word((s.regs[r.at as usize] as u32).wrapping_add(r.at_off)),
                _ => 0,
            };
            allowed.push((base.wrapping_add(r.offset), r.size));
        }
    }
    let memo = crate::compare::memo_words(final_word(civ3_gen::harness::MEMO_AT as u32));
    let allowed_byte = |x: u32| allowed.iter().any(|r| x.wrapping_sub(r.0) < r.1) || memo(x & !3);
    let mut differ: Vec<u32> = Vec::new();
    let mut made: Vec<PageBytes> = Vec::new();
    let mut all: Vec<FillPage<'_>> = Vec::with_capacity(list.len());
    for &page in &list {
        let (ia, ib) = (a.initial_page(fill, page, &mut made), b.initial_page(fill, page, &mut made));
        let p = FillPage { ia, ib, fa: a.end_page(page).unwrap_or(ia), fb: b.end_page(page).unwrap_or(ib) };
        all.push(p);
        let p = &all[all.len() - 1];
        // Most pages' runs left them as they found them: all their words go by below.
        if (p.fa[..] == p.ia[..] && p.fb[..] == p.ib[..]) || p.fa[..] == p.fb[..] {
            continue;
        }
        let mut o = 0;
        while o < PAGE_SIZE {
            if o & 7 == 0 {
                // Eight bytes at a time where none differs.
                let word = |b: &[u8; PAGE_SIZE]| u64::from_le_bytes(b[o..o + 8].try_into().unwrap());
                let (fa, fb, ia, ib) = (word(p.fa), word(p.fb), word(p.ia), word(p.ib));
                if fa == fb || (fa == ia && fb == ib) {
                    o += 8;
                    continue;
                }
            }
            let x = page + o as u32;
            let at = o;
            o += 1;
            if x >= t.dead_lo && x < t.dead_hi {
                continue;
            }
            let m = match masks.get(&(x & !3)) {
                Some(mask) => (mask >> (8 * (x & 3))) as u8,
                None => 0xFF,
            };
            if (p.fa[at] ^ p.fb[at]) & m == 0 {
                continue;
            }
            if (p.fa[at] ^ p.ia[at]) & m == 0 && (p.fb[at] ^ p.ib[at]) & m == 0 {
                continue;
            }
            if allowed_byte(x) {
                continue;
            }
            differ.push(x);
        }
    }
    let pages: HashMap<u32, &FillPage<'_>> = if differ.is_empty() { HashMap::default() } else { list.iter().copied().zip(&all).collect() };
    let mut more = false;
    split_copies(t, &pages, &differ, &mut out.bytes, &mut out.copied, &mut more);
    out.more = more;
    let mut shown = 0;
    let mut last = 1u32;
    for &x in &out.bytes {
        let w = x & !3;
        if w == last {
            continue;
        }
        last = w;
        if shown == 4 {
            break;
        }
        shown += 1;
        let p = &pages[&(w & !(PAGE - 1))];
        let o = (w & (PAGE - 1)) as usize;
        add(&mut out.fields, &format!("[{w:08x}]"), &hex(rd32(&p.fa[..], o) as u64), &hex(rd32(&p.fb[..], o) as u64));
    }
    if !out.bytes.is_empty() {
        out.fields.push_str(&format!(" bytes={}{}", out.bytes.len(), if more { "+" } else { "" }));
    }
    if out.copied != 0 {
        out.fields.push_str(&format!(" copied={}", out.copied));
    }
    if out.cause.is_empty() {
        out.cause = if !out.bytes.is_empty() {
            "memory"
        } else if out.copied != 0 {
            "copy"
        } else {
            "none"
        }
        .to_owned();
    }
    out
}

#[derive(Clone, Copy, Default)]
struct Write {
    eip: u32,        // 0: not written
    reads: u32,      // the reads before it
    copy_reads: u32, // the copy_reads before it
    offset: u32,     // this byte's offset in the store
}

#[derive(Clone, Copy)]
pub struct Read {
    pub at: usize, // the number of blocks run so far: the read is in blocks[at - 1]
    pub eip: u32,
    pub addr: u32, // its first byte of the fill
    pub base: u32, // the access
    pub size: u32,
}

/// The reference's run of the original with a trace: the blocks it ran, its
/// reads of bytes that differ between the fills and that the run had not
/// written yet, and the last writer of each byte.
pub struct FillTrace {
    a: *const FillRun,
    b: *const FillRun,
    fill: *const Fill,
    code_base: u32,
    gdt: u32,
    init: HashMap<u32, (PageBytes, PageBytes)>, // initial bytes of both, by page
    writer: HashMap<u32, Vec<Write>>,           // by page, per byte: its last write
    pub blocks: Vec<u32>,
    pub reads: Vec<Read>,
    // The reads that take a byte of the fill, those that also take bytes the
    // run wrote among them: a struct copied a dword at a time takes its
    // padding with the fields beside it (traced_copies).
    pub copy_reads: Vec<Read>,
}

impl FillTrace {
    pub fn new(a: &FillRun, b: &FillRun, fill: &Fill, code_base: u32) -> Self {
        Self {
            a,
            b,
            fill,
            code_base,
            gdt: GDT,
            init: HashMap::default(),
            writer: HashMap::default(),
            blocks: Vec::new(),
            reads: Vec::new(),
            copy_reads: Vec::new(),
        }
    }

    fn unset(&mut self, x: u32) -> bool {
        let (page, o) = (x & !(PAGE - 1), (x & (PAGE - 1)) as usize);
        if x >= self.code_base && x < self.gdt {
            return false;
        }
        if self.writer.get(&page).is_some_and(|w| w[o].eip != 0) {
            return false;
        }
        let (a, b, fill) = (self.a, self.b, self.fill);
        let e = self.init.entry(page).or_insert_with(|| unsafe {
            let (mut ia, mut ib) = (new_page(), new_page());
            (*a).initial(&*fill, page, &mut ia);
            (*b).initial(&*fill, page, &mut ib);
            (ia.assume_init(), ib.assume_init())
        });
        e.0[o] != e.1[o]
    }

    /// A read that also takes bytes the run wrote is left out: the compiler
    /// loads a byte it just stored as a dword and masks the rest (`and eax, 0xff`).
    pub fn on_read(&mut self, eip: u32, address: u32, size: u32) {
        if self.copy_reads.len() >= 1 << 22 {
            return;
        }
        let mut unset = -1i32;
        let mut wrote = false;
        for k in 0..size {
            let x = address.wrapping_add(k);
            if self.writer.get(&(x & !(PAGE - 1))).is_some_and(|w| w[(x & (PAGE - 1)) as usize].eip != 0) {
                wrote = true;
            } else if unset < 0 && self.unset(x) {
                unset = k as i32;
            }
        }
        if unset < 0 {
            return;
        }
        let r = Read { at: self.blocks.len(), eip, addr: address.wrapping_add(unset as u32), base: address, size };
        self.copy_reads.push(r);
        if !wrote {
            self.reads.push(r);
        }
    }

    pub fn on_write(&mut self, eip: u32, address: u32, size: u32) {
        let (reads, copy_reads) = (self.reads.len() as u32, self.copy_reads.len() as u32);
        for k in 0..size {
            let x = address.wrapping_add(k);
            let w = self.writer.entry(x & !(PAGE - 1)).or_insert_with(|| vec![Write::default(); PAGE as usize]);
            w[(x & (PAGE - 1)) as usize] = Write { eip, reads, copy_reads, offset: k };
        }
    }

    /// The byte's last write: its address, and the reads before it.
    fn last_write(&self, x: u32) -> Option<&Write> {
        self.writer.get(&(x & !(PAGE - 1))).map(|w| &w[(x & (PAGE - 1)) as usize]).filter(|w| w.eip != 0)
    }
}

/// Where the original's runs on the two fills went apart, for the report.
#[derive(Default, Clone, PartialEq, Eq)]
pub struct Apart {
    /// The block before the first that differs.
    pub branch: Option<u32>,
    /// The last read of the fill before it: where, and the byte it read.
    pub read: Option<(u32, u32)>,
    /// Where the runs ran the same blocks: the last write of the first byte
    /// that differs, and its word.
    pub write: Option<(u32, u32)>,
    /// The reference's own ends, where one differs from the lifted run's.
    pub reference: Option<(String, String)>,
}

impl std::fmt::Display for Apart {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        if let Some(b) = self.branch {
            write!(f, " branch={b:x}")?;
        }
        if let Some((eip, at)) = self.write {
            write!(f, " write={eip:x}@[{at:08x}]")?;
        }
        if let Some((eip, at)) = self.read {
            write!(f, " read={eip:x}@[{at:08x}]")?;
        }
        if let Some((a, b)) = &self.reference {
            write!(f, " reference={a}/{b}")?;
        }
        Ok(())
    }
}

/// Where the original's runs on the two fills went apart (the block before the
/// first that differs) and the last read of the fill before it; where they ran
/// the same blocks, the last write of the first byte that differs and the last
/// read of the fill before it, or for registers alone the last read of the
/// fill. Also whether the reference's run on the second fill ends as the
/// lifted one did.
pub fn where_apart(ta: &FillTrace, tb: &FillTrace, ua: &str, ub: &str, a: &FillRun, b: &FillRun, d: &FillDiff) -> Apart {
    let mut out = Apart::default();
    let n = ta.blocks.len().min(tb.blocks.len());
    let mut i = 0;
    while i < n && ta.blocks[i] == tb.blocks[i] {
        i += 1;
    }
    if i < n || ta.blocks.len() != tb.blocks.len() {
        if i != 0 {
            out.branch = Some(ta.blocks[i - 1]);
        }
        if let Some(r) = ta.reads.iter().rev().find(|x| x.at <= i) {
            out.read = Some((r.eip, r.addr));
        }
    } else {
        let mut before = ta.reads.len();
        if let Some(&x) = d.bytes.first()
            && let Some(wr) = ta.last_write(x)
        {
            out.write = Some((wr.eip, x & !3));
            before = wr.reads as usize;
        }
        if before != 0 {
            let r = &ta.reads[before - 1];
            out.read = Some((r.eip, r.addr));
        }
    }
    // The lifted code stands for the original (check_fill): where the
    // reference's run on the second fill ends otherwise, it does not.
    if ua != a.f.status || ub != b.f.status {
        out.reference = Some((ua.to_owned(), ub.to_owned()));
    }
    out
}

/// Whether each differing byte that split_copies could not tell a copy by its
/// values (too few bytes at one shift, or one place copied to several, as a
/// local's padding into each element of an array it fills) is one by the
/// reference's run of the original on the state's fill: the last read of the
/// fill before the byte's last write took, at one of its bytes, the byte's
/// final values of both runs.
pub fn traced_copies(tr: &FillTrace, t: &Test, fill: &Fill, a: &FillRun, b: &FillRun, d: &mut FillDiff) -> bool {
    let (mut fa, mut fb, mut ia, mut ib) = (new_page(), new_page(), new_page(), new_page());
    let mut is_copy = |x: u32| {
        let Some(w) = tr.last_write(x) else { return false };
        if w.copy_reads == 0 {
            return false;
        }
        let r = &tr.copy_reads[w.copy_reads as usize - 1];
        let fa = a.final_bytes(fill, x & !(PAGE - 1), &mut fa);
        let fb = b.final_bytes(fill, x & !(PAGE - 1), &mut fb);
        let o = (x & (PAGE - 1)) as usize;
        let mut found = false;
        for k in 0..r.size {
            if found {
                break;
            }
            let src = r.base.wrapping_add(k);
            if src == x || (src >= t.dead_lo && src < t.dead_hi) {
                continue;
            }
            let ia = a.initial_bytes(fill, src & !(PAGE - 1), &mut ia);
            let ib = b.initial_bytes(fill, src & !(PAGE - 1), &mut ib);
            let so = (src & (PAGE - 1)) as usize;
            found = ia[so] == fa[o] && ib[so] == fb[o];
        }
        found
    };
    // A state can copy both ordinary bytes and audited stack padding. Keep
    // only the bytes still needing the audit, rather than requiring one
    // classification to explain the entire state.
    let before = d.bytes.len();
    d.bytes.retain(|x| !is_copy(*x));
    let copied = before - d.bytes.len();
    d.copied += copied;
    if copied != 0 {
        d.fields.push_str(&format!(" traced_copies={copied}"));
    }
    d.bytes.is_empty()
}

/// Whether each differing byte is one that a reader the heap audit lists as
/// masked (tools/tester/data/heap-reads.toml, the test's Z line), or one of an
/// unset stack byte whose copy nothing reads (stack-reads.toml), read of the
/// fill in the original's run on the first: a field of new heap memory whose
/// bits the code changes some of and keeps the rest of as the heap held them,
/// which the game masks out of every decision (docs/re/heap.md, "Classes").
/// Such states are counted apart, not hidden.
pub fn traced_masked(tr: &FillTrace, t: &Test, fill: &Fill, a: &FillRun, b: &FillRun, d: &FillDiff) -> bool {
    let listed = |eip: u32| t.masked.contains(&eip);
    let (mut fa, mut fb, mut ia, mut ib) = (new_page(), new_page(), new_page(), new_page());
    for &x in &d.bytes {
        // dead-copies.toml audits the destination bytes, including padding that
        // a wider load takes with set fields. Do not exempt the rest of a store.
        if tr.last_write(x).is_some_and(|w| t.copied_stores.iter().any(|&(eip, off, size)| {
            w.eip == eip && w.offset >= off && (size == 0 || w.offset - off < size)
        })) {
            continue;
        }
        let Some(w) = tr.last_write(x) else { return false };
        if w.copy_reads == 0 {
            return false;
        }
        // Include mixed reads: a dword can copy three unset padding bytes
        // beside a byte the constructor wrote. An unrelated earlier audited
        // read is no evidence for this write; its bytes must correspond too.
        let fa = a.final_bytes(fill, x & !(PAGE - 1), &mut fa);
        let fb = b.final_bytes(fill, x & !(PAGE - 1), &mut fb);
        let o = (x & (PAGE - 1)) as usize;
        let reads = &tr.copy_reads[..w.copy_reads as usize];
        let r = reads.last().unwrap();
        if listed(r.eip) && w.offset < r.size {
            let src = r.base.wrapping_add(w.offset);
            let ia = a.initial_bytes(fill, src & !(PAGE - 1), &mut ia);
            let ib = b.initial_bytes(fill, src & !(PAGE - 1), &mut ib);
            let so = (src & (PAGE - 1)) as usize;
            // Copies must keep the entire source byte. In-place heap masks
            // keep the fill's varying bits.
            let bits = if src == x { fa[o] ^ fb[o] } else { 0xff };
            if (fa[o] ^ ia[so]) & bits == 0 && (fb[o] ^ ib[so]) & bits == 0 {
                continue;
            }
        }
        // An array's constructors read each object's reserved bits before
        // its reader updates the meaningful ones (terrain_read, 0x005e9806).
        // Later constructors can be the last unset read. Accept only bits
        // still held from this very byte, read by its audited instruction.
        let ia = a.initial_bytes(fill, x & !(PAGE - 1), &mut ia);
        let ib = b.initial_bytes(fill, x & !(PAGE - 1), &mut ib);
        let bits = fa[o] ^ fb[o];
        if (fa[o] ^ ia[o]) & bits != 0 || (fb[o] ^ ib[o]) & bits != 0
            || !reads.iter().rev().any(|r| listed(r.eip) && x.wrapping_sub(r.base) < r.size) {
            return false;
        }
    }
    true
}

/// A store-qualified departure may touch only its named instructions' bytes.
/// The other fill may leave a byte alone (the sentry's facing changes only
/// when the unset kind happens to be 7), but may not compute another value there.
pub fn traced_stores(ta: &FillTrace, tb: &FillTrace, fill: &Fill, a: &FillRun, b: &FillRun, d: &FillDiff, stores: &[u32]) -> bool {
    let mut initial = MaybeUninit::uninit();
    let mut end = MaybeUninit::uninit();
    let listed = |tr: &FillTrace, x| tr.last_write(x).is_some_and(|w| stores.contains(&w.eip));
    let mut unchanged = |run: &FillRun, x: u32| {
        let page = x & !(PAGE - 1);
        let initial = run.initial_bytes(fill, page, &mut initial);
        let end = run.final_bytes(fill, page, &mut end);
        initial[(x & (PAGE - 1)) as usize] == end[(x & (PAGE - 1)) as usize]
    };
    !d.more && d.cause == "memory" && d.bytes.iter().all(|&x| {
        let (la, lb) = (listed(ta, x), listed(tb, x));
        (la || lb) && (la || unchanged(a, x)) && (lb || unchanged(b, x))
    })
}
