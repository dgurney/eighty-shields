//! The bytes a state writes, latest write first, without a byte map per
//! state: the writes sorted by address and swept once into segments, each a
//! span of bytes whose latest write is one write. Python's two `Memory`
//! classes are byte maps by page; these give the same answers for every read,
//! `start` included: a byte's latest write has an index from `start` on exactly
//! when any write from `start` on has it, so one sweep serves both.
//!
//! A `Memory` keeps its buffers from state to state. It holds no borrow of the
//! state, whose writes only grow while it is checked; reads take the state.

use std::cell::{Cell, RefCell};
use std::collections::BinaryHeap;

use civ3_gen::state::State;

/// Spans sorted by address, disjoint, each from one write.
#[derive(Default)]
pub struct Segments {
    pub lo: Vec<i64>,
    pub hi: Vec<i64>,
    write: Vec<u32>,
    // Where the last read found itself: reads mostly go forward, so that the
    // next is here or in the gap after it.
    hint: Cell<usize>,
}

impl Segments {
    fn clear(&mut self) {
        self.lo.clear();
        self.hi.clear();
        self.write.clear();
        self.hint.set(0);
    }

    #[inline]
    fn push(&mut self, lo: i64, hi: i64, write: u32) {
        match (self.hi.last_mut(), self.write.last()) {
            // A longer write under a shorter one comes back as itself.
            (Some(last), Some(w)) if *w == write && *last == lo => *last = hi,
            _ => {
                self.lo.push(lo);
                self.hi.push(hi);
                self.write.push(write);
            }
        }
    }

    pub fn len(&self) -> usize {
        self.lo.len()
    }

    pub fn is_empty(&self) -> bool {
        self.lo.is_empty()
    }

    /// The segment that holds the byte at `a`.
    #[inline]
    fn find(&self, a: i64) -> Option<usize> {
        let (lo, hi) = (&self.lo[..], &self.hi[..]);
        let k = self.hint.get();
        if let Some(l) = lo.get(k) {
            if *l <= a {
                if a < hi[k] {
                    return Some(k);
                }
                match lo.get(k + 1) {
                    None => return None,
                    Some(next) if a < *next => return None,
                    Some(_) if a < hi[k + 1] => {
                        self.hint.set(k + 1);
                        return Some(k + 1);
                    }
                    _ => {}
                }
            }
        }
        let at = lo.partition_point(|x| *x <= a);
        if at == 0 {
            return None;
        }
        self.hint.set(at - 1);
        (a < hi[at - 1]).then_some(at - 1)
    }

    /// Whether the byte at `a` is written.
    #[inline]
    pub fn byte_written(&self, a: i64) -> bool {
        self.find(a).is_some()
    }

    /// Whether any byte of [a, a + n) is written.
    #[inline]
    pub fn written(&self, a: i64, n: i64) -> bool {
        if n <= 0 {
            return false;
        }
        let k = self.lo.partition_point(|x| *x < a + n);
        k != 0 && self.hi[k - 1] > a
    }

    /// The `n` (at most 4) bytes at `a` as a little-endian number, or None
    /// where the state leaves one of them to the fill.
    #[inline]
    pub fn word(&self, st: &State, a: i64, n: usize) -> Option<u32> {
        let k = self.find(a)?;
        if a + n as i64 > self.hi[k] {
            return self.word_across(st, a, n);
        }
        let (at, data) = st.write_at(self.write[k] as usize);
        let off = (a - at as i64) as usize;
        Some(match n {
            4 => {
                let b = &data[off..off + 4];
                u32::from_le_bytes([b[0], b[1], b[2], b[3]])
            }
            2 => u16::from_le_bytes([data[off], data[off + 1]]) as u32,
            _ => data[off] as u32,
        })
    }

    /// The segment over the byte at `a`: its end and its write's address and
    /// bytes, for one who reads along it.
    #[inline]
    pub(crate) fn segment<'s>(&self, st: &'s State, a: i64) -> Option<(i64, i64, &'s [u8])> {
        let k = self.find(a)?;
        let (at, data) = st.write_at(self.write[k] as usize);
        Some((self.hi[k], at as i64, data))
    }

    /// The dword at `a` if the latest write over its first byte holds all four.
    pub(crate) fn whole_write32(&self, st: &State, a: i64) -> Option<i64> {
        let k = self.find(a)?;
        let (at, data) = st.write_at(self.write[k] as usize);
        let off = (a - at as i64) as usize;
        let b = data.get(off..off + 4)?;
        Some(u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64)
    }

    #[cold]
    fn word_across(&self, st: &State, a: i64, n: usize) -> Option<u32> {
        let mut bytes = [0; 4];
        self.read(st, a, &mut bytes[..n]).then(|| u32::from_le_bytes(bytes))
    }

    /// Fills `out` from the bytes at `a`, or false where one is unset.
    pub fn read(&self, st: &State, a: i64, out: &mut [u8]) -> bool {
        let mut done = 0;
        while done < out.len() {
            let at = a + done as i64;
            let Some(k) = self.find(at) else { return false };
            let (w, data) = st.write_at(self.write[k] as usize);
            let m = ((self.hi[k] - at) as usize).min(out.len() - done);
            let off = (at - w as i64) as usize;
            out[done..done + m].copy_from_slice(&data[off..off + m]);
            done += m;
        }
        true
    }
}

/// A state's writes as segments, and its layout's placements.
#[derive(Default)]
pub struct Memory {
    // The writes by address, then age: address << 32 | index. No empty ones.
    order: Vec<u64>,
    merging: Vec<u64>,
    indexed: usize,
    heap: BinaryHeap<(u32, i64)>,
    pub(crate) all: Segments,
    // invariants.Memory's placements, sorted when first asked.
    spans: Vec<(i64, i64)>,
    sorted: bool,
    pub(crate) scratch: crate::invariants::Scratch,
    pub(crate) ranges: crate::ranges::Scratch,
}

impl Memory {
    /// Forgets the state before.
    pub fn clear(&mut self) {
        self.order.clear();
        self.indexed = 0;
        self.all.clear();
        self.spans.clear();
        self.sorted = true;
    }

    /// `Memory.read`: the `n` bytes at `a` as of the last `sync`, or None where the state leaves one
    /// to the fill.
    pub fn read(&self, st: &State, a: i64, n: usize) -> Option<Vec<u8>> {
        let mut out = vec![0; n];
        self.all.read(st, a, &mut out).then_some(out)
    }

    /// Takes in the writes appended since the last call; `Memory.update`.
    pub fn sync(&mut self, st: &State) {
        let count = st.write_count();
        if self.indexed == count {
            return;
        }
        let from = self.order.len();
        for k in self.indexed..count {
            if st.write_len(k) != 0 {
                self.order.push((st.write_at(k).0 as u64) << 32 | k as u64);
            }
        }
        self.indexed = count;
        if from == self.order.len() {
            return;
        }
        self.order[from..].sort_unstable();
        if from != 0 && self.order[from - 1] > self.order[from] {
            self.merge(from);
        }
        self.sweep(st);
    }

    // The sorted parts before and after `from` as one sorted list.
    fn merge(&mut self, from: usize) {
        let first = self.order[..from].partition_point(|x| *x < self.order[from]);
        self.merging.clear();
        self.merging.extend_from_slice(&self.order[first..from]);
        let (mut a, mut b, mut at) = (0, from, first);
        while a < self.merging.len() && b < self.order.len() {
            if self.merging[a] < self.order[b] {
                self.order[at] = self.merging[a];
                a += 1;
            } else {
                self.order[at] = self.order[b];
                b += 1;
            }
            at += 1;
        }
        let rest = &self.merging[a..];
        self.order[at..at + rest.len()].copy_from_slice(rest);
    }

    fn sweep(&mut self, st: &State) {
        self.all.clear();
        let (order, segs, heap) = (&self.order, &mut self.all, &mut self.heap);
        let n = order.len();
        let start = |i: usize| (order[i] >> 32) as i64;
        let index = |i: usize| order[i] as u32;
        let end = |i: usize| start(i) + st.write_len(index(i) as usize) as i64;
        let mut i = 0;
        while i < n {
            let stop = end(i);
            if i + 1 == n || start(i + 1) >= stop {
                segs.push(start(i), stop, index(i));
                i += 1;
                continue;
            }
            // Writes overlap here: the latest of those over each place, until
            // none is left.
            let mut pos = start(i);
            heap.clear();
            loop {
                while i < n && start(i) <= pos {
                    heap.push((index(i), end(i)));
                    i += 1;
                }
                while heap.peek().is_some_and(|top| top.1 <= pos) {
                    heap.pop();
                }
                let Some(&(k, last)) = heap.peek() else { break };
                let stop = if i < n { last.min(start(i)) } else { last };
                segs.push(pos, stop, k);
                pos = stop;
            }
        }
    }

    pub(crate) fn set_placed(&mut self, placed: &[(i64, i64)]) {
        self.spans.clear();
        self.spans.extend_from_slice(placed);
        self.sorted = false;
    }

    // `placed`'s: whether a placement reaches into the n bytes at a. Placements
    // are disjoint: the last that starts before the end is the only one that can.
    pub(crate) fn in_a_placement(&mut self, a: i64, n: i64) -> bool {
        if !self.sorted {
            self.spans.sort_unstable();
            self.sorted = true;
        }
        let k = self.spans.partition_point(|s| s.0 < a + n);
        k != 0 && self.spans[k - 1].1 > a
    }

    /// Fills `own` with what `sync` knows of the writes from `start` on, and
    /// `runs` with its merged spans.
    pub fn own_writes(&self, start: usize, own: &mut Segments, runs: &mut Runs) {
        own.clear();
        runs.lo.clear();
        runs.hi.clear();
        for k in 0..self.all.len() {
            if self.all.write[k] as usize >= start {
                let (lo, hi) = (self.all.lo[k], self.all.hi[k]);
                own.lo.push(lo);
                own.hi.push(hi);
                own.write.push(self.all.write[k]);
                match runs.hi.last_mut() {
                    Some(last) if lo <= *last => *last = hi,
                    _ => {
                        runs.lo.push(lo);
                        runs.hi.push(hi);
                    }
                }
            }
        }
    }
}

/// Merged spans of written bytes.
#[derive(Default)]
pub struct Runs {
    pub lo: Vec<i64>,
    pub hi: Vec<i64>,
}

thread_local! {
    static MEMORY: RefCell<Memory> = RefCell::default();
}

/// This thread's `Memory`, for the checks of one state after another.
pub fn with_memory<R>(f: impl FnOnce(&mut Memory) -> R) -> R {
    MEMORY.with_borrow_mut(f)
}

#[cfg(test)]
mod tests {
    use super::*;
    use civ3_gen::pyrandom::Random;

    use civ3_gen::state::Sparse;

    // Each byte's latest write, as Python's byte maps hold them.
    fn byte_map(writes: &[(i64, Vec<u8>)]) -> std::collections::HashMap<i64, u8> {
        let mut out = std::collections::HashMap::new();
        for (at, data) in writes {
            out.extend(data.iter().enumerate().map(|(k, v)| (at + k as i64, *v)));
        }
        out
    }

    fn model_read(map: &std::collections::HashMap<i64, u8>, a: i64, n: i64) -> Option<Vec<u8>> {
        (0..n).map(|k| map.get(&(a + k)).copied()).collect()
    }

    fn read(segs: &Segments, st: &State, a: i64, n: usize) -> Option<Vec<u8>> {
        let mut out = vec![0; n];
        segs.read(st, a, &mut out).then_some(out)
    }

    // The state's flat writes in their order, with what reading them and the wire give.
    // What it held against was Python's source and extension copies of the same; a list
    // of the writes and a byte map stand in for them here. Python's value of up to 66
    // bits masks to 32 as one of 63 does.
    #[test]
    fn flat_state_writes() {
        let mut st = State::default();
        st.seed = 1;
        st.write(0xFFF, b"initial");
        let mut expected: Vec<(i64, Vec<u8>)> = vec![(0xFFF, b"initial".to_vec())];
        let mut mem = Memory::default();
        let mut rng = Random::from_int(9);
        for k in 0..200 {
            let at = rng.randrange(0xFF0, 0x1020);
            let data = if k % 2 != 0 {
                let value = rng.randrange(-(1 << 62), 1 << 62);
                st.write32(at + (1 << 32), value);
                ((value & 0xFFFFFFFF) as u32).to_le_bytes().to_vec()
            } else {
                let n = rng.randrange_to(40) as usize;
                let data = rng.randbytes(n);
                st.write(at, &data);
                data
            };
            expected.push((at, data));
            let got: Vec<(i64, Vec<u8>)> = st.writes().map(|(a, d)| (a as i64, d.to_vec())).collect();
            assert_eq!(got, expected);
            let backwards: Vec<i64> = (0..st.write_count()).rev().map(|j| st.write_at(j).0 as i64).collect();
            assert_eq!(backwards, expected.iter().rev().map(|e| e.0).collect::<Vec<_>>());
            assert_eq!(st.writes_len(), expected.len());
            mem.sync(&st);
            let start = expected.len() / 2;
            let (mut own, mut runs) = (Segments::default(), Runs::default());
            mem.own_writes(start, &mut own, &mut runs);
            let (all, from_start) = (byte_map(&expected), byte_map(&expected[start..]));
            for addr in 0xFEF..0x1025i64 {
                assert_eq!(read(&mem.all, &st, addr, 4), model_read(&all, addr, 4));
                assert_eq!(read(&own, &st, addr, 4), model_read(&from_start, addr, 4));
                assert_eq!(st.contains_write(addr), expected.iter().any(|(a, d)| *a <= addr && addr < a + d.len() as i64));
                assert_eq!(st.starts_write(addr), expected.iter().any(|(a, _)| *a == addr));
                let word = expected.iter().rev().find(|(a, d)| *a <= addr && addr + 4 <= a + d.len() as i64).map(|(a, d)| {
                    let off = (addr - a) as usize;
                    u32::from_le_bytes([d[off], d[off + 1], d[off + 2], d[off + 3]]) as i64
                });
                assert_eq!(st.read_word32(addr), word);
            }
        }
        // A Sparse's runs are copied as they stand, and wrap with the address.
        let mut sparse = Sparse::new(200000);
        sparse.put(0, b"a");
        sparse.put(20, &[b'x'; 15]);
        sparse.put(40, &vec![b'y'; 199960]);
        let before: Vec<(usize, Vec<u8>)> = sparse.runs().map(|(off, d)| (off, d.to_vec())).collect();
        st.write_sparse(0xFFFFFFFF, &sparse);
        expected.extend(before.iter().map(|(off, d)| ((0xFFFFFFFFi64 + *off as i64) & 0xFFFFFFFF, d.clone())));
        sparse.put(0, &[99]);
        sparse.put(40, &[b'z'; 10]);
        let got: Vec<(i64, Vec<u8>)> = st.writes().map(|(a, d)| (a as i64, d.to_vec())).collect();
        assert_eq!(got, expected);
        // On the wire, what the list says.
        let mut want = b"S 1 0 0 0 0 0 0 0 0 0\n".to_vec();
        for (a, d) in &expected {
            want.extend_from_slice(format!("W {a:x} {:x}\n", d.len()).as_bytes());
            want.extend_from_slice(d);
        }
        let mut wire = Vec::new();
        st.encode(&mut wire);
        assert_eq!(wire, want);
    }

    #[test]
    fn incremental_memory() {
        let mut rng = Random::from_int(1);
        let mut st = State::default();
        let mut writes = Vec::new();
        let mut mem = Memory::default();
        for _ in 0..100 {
            let at = rng.randrange(0xFF0, 0x1010);
            let n = rng.randrange_to(20) as usize;
            let data = rng.randbytes(n);
            st.write(at, &data);
            writes.push((at, data));
            mem.sync(&st);
            let map = byte_map(&writes);
            for a in 0xFEF..0x1021i64 {
                for n in [0, 1, 2, 4, 8] {
                    assert_eq!(read(&mem.all, &st, a, n as usize), model_read(&map, a, n), "{a:#x} {n}");
                }
            }
        }
    }

    // RealValues.test_native_snapshots_keep_known_bytes, of what it asks of any reader: a
    // read of bytes the state partly set is none. Python's two classes told an empty read
    // apart, which nothing here asks: `word` takes 1, 2 or 4 bytes, and the packing of its
    // result into a Python int is gone.
    #[test]
    fn snapshots_keep_known_bytes() {
        let mut rng = Random::from_int(7);
        let mut st = State::default();
        let mut writes = Vec::new();
        let mut mem = Memory::default();
        for _ in 0..80 {
            let at = *rng.choice_ref(&[0x3D, 0x3F, 0x7F, 0xFFD, 0xFFF, 0x1001]);
            let n = rng.randrange(1, 12) as usize;
            let data = rng.randbytes(n);
            st.write(at, &data);
            writes.push((at, data));
            mem.sync(&st);
            let map = byte_map(&writes);
            for a in at - 1..at + n as i64 + 1 {
                for n in [1i64, 2, 4, 8] {
                    assert_eq!(read(&mem.all, &st, a, n as usize), model_read(&map, a, n));
                }
                for n in [1usize, 2, 4] {
                    let want = model_read(&map, a, n as i64).map(|b| {
                        let mut word = [0; 4];
                        word[..n].copy_from_slice(&b);
                        u32::from_le_bytes(word)
                    });
                    assert_eq!(mem.all.word(&st, a, n), want);
                }
            }
        }
        assert_eq!(read(&Memory::default().all, &State::default(), 0, 0), Some(Vec::new()));
    }

    #[test]
    fn written_spans() {
        let writes: [(i64, &[u8]); 4] = [(0xFFF, b"ab"), (0x1008, b"c"), (0x1001, b"de"), (0x1002, b"fgh")];
        let mut st = State::default();
        for (at, data) in writes {
            st.write(at, data);
        }
        let mut mem = Memory::default();
        mem.sync(&st);
        for a in 0xFFC..0x100Bi64 {
            for n in 0..10i64 {
                let want = writes.iter().any(|(at, d)| (0..d.len() as i64).any(|k| a <= at + k && at + k < a + n));
                assert_eq!(mem.all.written(a, n), want, "{a:#x} {n}");
            }
        }
    }

    // Against what Python's byte maps are: latest write wins by byte, for all
    // writes and for those from `start` on, with writes added in two steps.
    #[test]
    fn sweep_is_latest_write_by_byte() {
        let mut rng = Random::from_int(7);
        for round in 0..300 {
            let mut st = State::default();
            let mut model = vec![None::<(usize, u8)>; 0x200];
            let mut mem = Memory::default();
            let mut count = 0;
            for step in 0..2 {
                for _ in 0..rng.randrange(0, 40) {
                    let at = rng.randrange(0, 0x1F0) as usize;
                    let n = rng.randrange(0, 24) as usize;
                    let data: Vec<u8> = (0..n).map(|_| rng.getrandbits(8) as u8).collect();
                    st.write(0x1000 + at as i64, &data);
                    for (k, b) in data.iter().enumerate() {
                        if at + k < model.len() {
                            model[at + k] = Some((count, *b));
                        }
                    }
                    count += 1;
                }
                mem.sync(&st);
                let start = if step == 0 { 0 } else { rng.randrange(0, count as i64 + 1) as usize };
                let (mut own, mut runs) = (Segments::default(), Runs::default());
                mem.own_writes(start, &mut own, &mut runs);
                for (k, v) in model.iter().enumerate() {
                    let a = 0x1000 + k as i64;
                    let all = v.map(|x| x.1 as u32);
                    assert_eq!(mem.all.word(&st, a, 1), all, "round {round} byte {k}");
                    let mine = v.filter(|x| x.0 >= start).map(|x| x.1 as u32);
                    assert_eq!(own.word(&st, a, 1), mine, "round {round} byte {k} from {start}");
                    assert_eq!(runs.lo.partition_point(|l| *l <= a) > 0 && {
                        let r = runs.lo.partition_point(|l| *l <= a) - 1;
                        a < runs.hi[r]
                    }, mine.is_some());
                    let four: Option<Vec<u8>> =
                        model.get(k..k + 4).and_then(|w| w.iter().map(|x| x.map(|y| y.1)).collect());
                    let want = four.map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
                    if k + 4 <= model.len() {
                        assert_eq!(mem.all.word(&st, a, 4), want, "round {round} dword {k}");
                    }
                }
            }
        }
    }
}
