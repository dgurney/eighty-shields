//! What the reference's run leaves besides its final state, folded from its
//! events as they come: a run can make billions of them.

use crate::dbt::context::{LOG_BLOCK, LOG_EIP, LOG_FLOAT, LOG_KIND, LOG_RANGE, LOG_READ, LOG_SIZE, LOG_WRITE};
use crate::fillcheck::FillTrace;
use crate::spec::Test;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FpStore {
    pub addr: u32,
    pub size: u32, // a float (4) or a double (8)
}

const NO_COPY: usize = usize::MAX;
/// What a write in this frame does to the bytes depends on the byte.
const BY_BYTE: u8 = 2;
/// A dead byte nothing wrote; else 1 if its last writer keeps it, or 0.
pub const UNWRITTEN: u8 = 2;

pub struct Folds {
    test: *const Test,
    /// Y line: the function returns when its return address is popped, and
    /// the block that follows must be the one at that address.
    ret_addr: u32,
    ret_slot: u32,
    called: bool,
    returned: bool,
    pub bad_return: bool,
    /// DIFFTEST_REACHES.
    reaches: Vec<u32>,
    pub reached: bool,
    /// B ... writers.
    writers: bool,
    dead_lo: u32,
    dead_hi: u32,
    /// The frames of copies that are running, as (entry esp, index in copies).
    frames: Vec<(u32, usize)>,
    /// The copy the block that runs is in and its frame's entry esp.
    copy: usize,
    /// The copy before it, or NO_COPY.
    last_copy: usize,
    copy_esp: u32,
    /// Whether that frame is the first, which the test's own code called.
    copy_outermost: bool,
    /// That copy's code, and the last frame's entry esp: what a block must
    /// stay within for nothing to change.
    copy_base: u32,
    copy_size: u32,
    copy_entry: u32,
    top_esp: u32,
    /// Whether a write keeps its bytes here, or BY_BYTE.
    frame_keep: u8,
    /// The esp that code that is no copy (a stub, a callback) was entered
    /// with from a copy: what it writes below it is its own frame.
    stub_esp: u32,
    /// Per dead byte: whether its last writer keeps it, or UNWRITTEN.
    pub kept: Vec<u8>,
    /// The bytes of `kept` a run wrote, which are all the next has to reset: a
    /// dead frame is far larger than what a run writes of it.
    kept_lo: usize,
    kept_hi: usize,
    /// Float stores no later write overlapped.
    float_stores: bool,
    pub fp_stores: Vec<FpStore>,
    /// The second fill's trace of this run.
    pub trace: *mut FillTrace,
    /// The instruction whose accesses come next (trace).
    pub eip: u32,
    range_open: bool,
    range_start: u32,
}

impl Folds {
    pub fn new(reaches: Vec<u32>) -> Self {
        Self {
            test: std::ptr::null(),
            ret_addr: 0,
            ret_slot: 0,
            called: false,
            returned: false,
            bad_return: false,
            reaches,
            reached: false,
            writers: false,
            dead_lo: 0,
            dead_hi: 0,
            frames: Vec::new(),
            copy: NO_COPY,
            last_copy: NO_COPY,
            copy_esp: 0,
            copy_outermost: false,
            copy_base: 0,
            copy_size: 0,
            copy_entry: 0,
            top_esp: u32::MAX,
            frame_keep: 1,
            stub_esp: 0,
            kept: Vec::new(),
            kept_lo: usize::MAX,
            kept_hi: 0,
            float_stores: false,
            fp_stores: Vec::new(),
            trace: std::ptr::null_mut(),
            eip: 0,
            range_open: false,
            range_start: 0,
        }
    }

    /// For a run of the test.
    pub fn reset(&mut self, t: &Test) {
        self.test = t;
        self.ret_addr = t.ret_addr;
        self.ret_slot = t.ret_slot;
        self.called = false;
        self.returned = false;
        self.bad_return = false;
        self.reached = false;
        self.writers = t.writers();
        self.dead_lo = t.dead_lo;
        self.dead_hi = t.dead_hi;
        self.frames.clear();
        self.copy = NO_COPY;
        self.last_copy = NO_COPY;
        self.copy_esp = 0;
        self.copy_outermost = false;
        (self.copy_base, self.copy_size, self.copy_entry) = (0, 0, 0);
        self.top_esp = u32::MAX;
        self.frame_keep = 1;
        self.stub_esp = 0;
        if self.kept_lo < self.kept_hi {
            let hi = self.kept_hi.min(self.kept.len());
            self.kept[self.kept_lo.min(hi)..hi].fill(UNWRITTEN);
        }
        (self.kept_lo, self.kept_hi) = (usize::MAX, 0);
        self.kept.resize(if self.writers { (t.dead_hi - t.dead_lo) as usize } else { 0 }, UNWRITTEN);
        self.float_stores = t.float_stores();
        self.fp_stores.clear();
        self.trace = std::ptr::null_mut();
        self.eip = 0;
        self.range_open = false;
    }

    pub fn reaches_any(&self) -> bool {
        !self.reaches.is_empty()
    }

    /// Whether the run should log its writes for these.
    pub fn logs_writes(t: &Test) -> bool {
        t.writers() || t.float_stores()
    }

    /// Whether the last writer of a dead byte did not keep it.
    #[inline]
    pub fn unkept(&self, a: u32) -> bool {
        !self.kept.is_empty() && self.kept[(a - self.dead_lo) as usize] != 1
    }

    /// The entries in `[p, end)`.
    ///
    /// # Safety
    /// They are whole dwords that the translated code wrote, or are about to
    /// have their other half (a string's range) written: the log is in pairs.
    pub unsafe fn drain(&mut self, mut p: *const u32, end: *const u32) {
        if self.trace.is_null() && self.reaches.is_empty() && !self.float_stores {
            return unsafe { self.drain_plain(p, end) };
        }
        while p < end {
            let (w, v) = unsafe { (*p, *p.add(1)) };
            p = unsafe { p.add(2) };
            self.entry(w, v);
        }
    }

    fn entry(&mut self, w: u32, v: u32) {
        match w & LOG_KIND {
            LOG_BLOCK => self.on_block(w & !LOG_KIND, v),
            LOG_WRITE => {
                if w & LOG_RANGE != 0 {
                    if self.range_open {
                        self.range_open = false;
                        self.on_range(self.range_start, v, w & LOG_SIZE);
                    } else {
                        self.range_open = true;
                        self.range_start = v;
                    }
                } else {
                    self.on_write(v, w & LOG_SIZE, w & LOG_FLOAT != 0);
                }
            }
            LOG_READ => self.on_read(v, w & LOG_SIZE),
            LOG_EIP => self.eip = w & !LOG_KIND,
            _ => unreachable!(),
        }
    }

    /// Almost all a run's events change nothing: blocks that stay in their
    /// copy and frame, writes outside the dead frame.
    unsafe fn drain_plain(&mut self, mut p: *const u32, end: *const u32) {
        let (lo, span) = (self.dead_lo, self.dead_hi.wrapping_sub(self.dead_lo));
        let writers = self.writers;
        while p < end {
            let (w, v) = unsafe { (*p, *p.add(1)) };
            p = unsafe { p.add(2) };
            if w & LOG_BLOCK != 0 {
                let address = w & !LOG_KIND;
                if writers && (v > self.top_esp || address.wrapping_sub(self.copy_base) >= self.copy_size || address == self.copy_entry) {
                    self.writers_block(address, v);
                }
                if !self.returned && self.ret_slot != 0 {
                    self.ret_block(address, v);
                }
            } else if w & LOG_RANGE != 0 {
                self.entry(w, v);
            } else if writers && v.wrapping_sub(lo) < span {
                let at = v.wrapping_sub(lo) as usize;
                if self.frame_keep != BY_BYTE && at + 4 <= self.kept.len() && w == LOG_WRITE | 4 {
                    let word = if self.frame_keep == 1 { 0x0101_0101u32 } else { 0 };
                    self.kept_lo = self.kept_lo.min(at);
                    self.kept_hi = self.kept_hi.max(at + 4);
                    unsafe { self.kept.as_mut_ptr().add(at).cast::<u32>().write_unaligned(word) };
                } else {
                    self.dead_write(v, w & LOG_SIZE);
                }
            }
        }
    }

    /// The start of a block.
    #[inline]
    pub fn on_block(&mut self, address: u32, esp: u32) {
        if !self.trace.is_null() {
            unsafe { (*self.trace).blocks.push(address) };
        }
        if !self.reaches.is_empty() && self.reaches.contains(&address) {
            self.reached = true;
        }
        if self.writers {
            self.writers_block(address, esp);
        }
        if self.ret_slot != 0 && !self.returned {
            self.ret_block(address, esp);
        }
    }

    #[inline]
    fn ret_block(&mut self, address: u32, esp: u32) {
        if !self.called {
            self.called = esp == self.ret_slot;
        } else if esp > self.ret_slot {
            self.returned = true;
            self.bad_return = address != self.ret_addr;
        }
    }

    /// A frame ends when esp rises above its entry esp; a copy's frame starts
    /// at its entry, with the return address at esp (once for a loop back to
    /// the entry).
    fn writers_block(&mut self, address: u32, esp: u32) {
        let t = unsafe { &*self.test };
        while self.frames.last().is_some_and(|f| f.0 < esp) {
            self.frames.pop();
        }
        // Most blocks stay in the same copy, and both decisions below need
        // the same lookup when a call or return leaves it.
        let was = self.copy;
        let mut c = was;
        if c == NO_COPY || address.wrapping_sub(t.copies[c].base) >= t.copies[c].size {
            // A return mostly goes back to the copy a call left.
            let last = self.last_copy;
            c = if last != NO_COPY && address.wrapping_sub(t.copies[last].base) < t.copies[last].size { last } else { copy_at(t, address) };
            self.last_copy = was;
        }

        // A stub or callback entered from a running copy; the test's own
        // code, which a returning copy goes back to, is no stub.
        if was != NO_COPY && c == NO_COPY {
            self.stub_esp = if self.frames.is_empty() { 0 } else { esp };
        }
        self.copy = NO_COPY;
        if c != NO_COPY {
            if t.copies[c].entry == address && self.frames.last() != Some(&(esp, c)) {
                self.frames.push((esp, c));
            }
            if let Some(f) = self.frames.iter().rposition(|x| x.1 == c) {
                self.copy = c;
                self.copy_esp = self.frames[f].0;
                self.copy_outermost = f == 0;
            }
            let k = &t.copies[c];
            (self.copy_base, self.copy_size, self.copy_entry) = (k.base, k.size, k.entry);
        } else {
            // Between the copies around it, nothing changes either.
            let next = t.copies.partition_point(|k| k.base <= address);
            let lo = if next == 0 { 0 } else { t.copies[next - 1].base.wrapping_add(t.copies[next - 1].size) };
            let hi = t.copies.get(next).map_or(u32::MAX, |k| k.base);
            (self.copy_base, self.copy_size, self.copy_entry) = (lo, hi.wrapping_sub(lo), u32::MAX);
        }
        self.top_esp = self.frames.last().map_or(u32::MAX, |f| f.0);
        self.frame_keep = if self.copy == NO_COPY {
            (self.stub_esp == 0) as u8
        } else {
            let k = &t.copies[self.copy];
            if k.all {
                1
            } else if k.keeps.is_empty() && !self.copy_outermost {
                0
            } else {
                BY_BYTE
            }
        };
    }

    #[inline]
    pub fn on_read(&mut self, address: u32, size: u32) {
        if !self.trace.is_null() {
            let eip = self.eip;
            unsafe { (*self.trace).on_read(eip, address, size) };
        }
    }

    #[inline]
    pub fn on_write(&mut self, address: u32, size: u32, float: bool) {
        if !self.trace.is_null() {
            let eip = self.eip;
            unsafe { (*self.trace).on_write(eip, address, size) };
        }
        if self.float_stores {
            let end = address as u64 + size as u64;
            self.fp_stores.retain(|f| !((f.addr as u64) < end && (address as u64) < f.addr as u64 + f.size as u64));
            if float {
                self.fp_stores.push(FpStore { addr: address, size });
            }
        }
        // An access counts by where it starts.
        if self.writers && address >= self.dead_lo && address < self.dead_hi {
            self.dead_write(address, size);
        }
    }

    /// A string instruction's writes: from `start` to where the destination
    /// ended up, one step at a time.
    fn on_range(&mut self, start: u32, end: u32, step: u32) {
        let d = end.wrapping_sub(start) as i32;
        let (lo, n) = if d >= 0 { (start, d as u32) } else { (end.wrapping_add(step), (-(d as i64)) as u32) };
        if self.float_stores {
            let hi = lo as u64 + n as u64;
            self.fp_stores.retain(|f| !((f.addr as u64) < hi && (lo as u64) < f.addr as u64 + f.size as u64));
        }
        if self.writers && n != 0 && lo < self.dead_hi && lo.wrapping_add(n) > self.dead_lo {
            let mut k = 0;
            while k < n {
                let a = lo.wrapping_add(k);
                if a >= self.dead_lo && a < self.dead_hi {
                    self.dead_write(a, step);
                }
                k += step;
            }
        }
    }

    /// Notes for each byte of the dead frame a write reaches whether its
    /// writer keeps it, from the copy the block that runs is in (a block never
    /// spans two) and that copy's frame. The bytes above the arguments of the
    /// copy that the test's own code calls, its callers', which it writes
    /// through pointers, are compared; those that the copies and stubs it
    /// calls write into the frames above them are read, if at all, by code of
    /// the test, whose results show it. So is what the test's own code writes,
    /// but not the frames of the stubs and callbacks, which stand for the
    /// HLE's imports and the rest of the process: what they push is the
    /// tester's own, and the HLE leaves nothing below the guest's esp.
    fn dead_write(&mut self, address: u32, size: u32) {
        let t = unsafe { &*self.test };
        let at = address.wrapping_sub(self.dead_lo) as usize;
        let n = (size as usize).min(self.kept.len().saturating_sub(at));
        self.kept_lo = self.kept_lo.min(at);
        self.kept_hi = self.kept_hi.max(at + n);
        if self.copy != NO_COPY && !t.copies[self.copy].all {
            let c = &t.copies[self.copy];
            let offset = address.wrapping_sub(self.copy_esp) as i32;
            let above = self.copy_outermost && offset >= c.end;
            let below = !self.copy_outermost || offset.saturating_add(n as i32) <= c.end;
            if !c.keeps.is_empty() || !(above || below) {
                for k in 0..n {
                    let offset = offset.wrapping_add(k as i32);
                    let keep = (self.copy_outermost && offset >= c.end) || c.keeps.iter().any(|r| (offset.wrapping_sub(r.0) as u32) < r.1);
                    self.kept[at + k] = keep as u8;
                }
                return;
            }
            self.mark(at, n, above);
            return;
        }
        let keep = self.copy != NO_COPY || self.stub_esp == 0;
        self.mark(at, n, keep);
    }

    #[inline]
    fn mark(&mut self, at: usize, n: usize, keep: bool) {
        for b in &mut self.kept[at..at + n] {
            *b = keep as u8;
        }
    }
}

/// The copy of a game function whose code `ip` is in, or NO_COPY.
fn copy_at(t: &Test, ip: u32) -> usize {
    let k = t.copies.partition_point(|c| c.base <= ip);
    if k == 0 {
        return NO_COPY;
    }
    let c = &t.copies[k - 1];
    if ip.wrapping_sub(c.base) < c.size { k - 1 } else { NO_COPY }
}
