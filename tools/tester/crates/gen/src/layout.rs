//! gen_overrides.Layout: disjoint placements in the data region, with its
//! random draws exactly Python's.

use crate::harness::{GenError, BIG, DATA, DATA_SIZE, FIXED_SLOTS_END};
use crate::pyrandom::Random;

pub const DATA_END: i64 = DATA + DATA_SIZE;
pub const WIDE_ROOM: i64 = 0x80000;

/// Disjoint placements in the data region, and with `wide` (a test of
/// WIDE_KINDS, Test.big) in the first WIDE_ROOM bytes of the BIG region once
/// the data region is full, and in the next WIDE_ROOM bytes for an object
/// that the first have no room left for.
pub struct Layout {
    used: Vec<(i64, i64)>,
    // Sorted starts, and the greatest end up to each, of `used` as of the
    // last refresh; `dirty` where `used` changed otherwise than by a place
    // that kept them.
    starts: Vec<i64>,
    ends: Vec<i64>,
    disjoint: bool,
    dirty: bool,
    /// Placed one after another (first fit) rather than at random: the stdio
    /// world's states fill most of the region.
    pub compact: bool,
    pub wide: bool,
    /// The end of the BIG region's room for a wide test.
    pub wide_end: Option<i64>,
}

fn lower_bound(xs: &[i64], v: i64) -> usize {
    xs.partition_point(|x| *x < v)
}

impl Layout {
    pub fn new(compact: bool, wide: bool) -> Layout {
        Layout {
            // The fixed slots, which no placement takes, wherever it looks for
            // room (free() keeps 4 bytes from each).
            used: vec![(DATA, DATA + FIXED_SLOTS_END - 4)],
            starts: Vec::new(),
            ends: Vec::new(),
            disjoint: true,
            dirty: true,
            compact,
            wide,
            wide_end: wide.then_some(BIG + WIDE_ROOM),
        }
    }

    /// `lay.used`: the spans in the order they were taken.
    pub fn used(&self) -> &[(i64, i64)] {
        &self.used
    }

    /// `lay.used.append(span)`: a strided record's part, or a block's object.
    pub fn push_span(&mut self, span: (i64, i64)) {
        self.used.push(span);
        self.dirty = true;
    }

    /// `del lay.used[n:]`: a speculative placement taken back.
    pub fn truncate(&mut self, n: usize) {
        self.used.truncate(n);
        self.dirty = true;
    }

    fn refresh(&mut self) {
        if !self.dirty {
            return;
        }
        self.dirty = false;
        let mut spans = self.used.clone();
        spans.sort_unstable();
        self.starts.clear();
        self.ends.clear();
        self.disjoint = true;
        let mut end = 0;
        for (a, b) in spans {
            self.disjoint &= a >= end;
            end = end.max(b);
            self.starts.push(a);
            self.ends.push(end);
        }
    }

    #[inline]
    fn is_free(&self, lo: i64, hi: i64) -> bool {
        let n = lower_bound(&self.starts, hi + 4);
        n == 0 || self.ends[n - 1] + 4 <= lo
    }

    pub fn free(&mut self, lo: i64, hi: i64) -> bool {
        self.refresh();
        self.is_free(lo, hi)
    }

    pub fn first_fit(&mut self, base: i64, end: i64, size: i64, align: i64) -> Option<i64> {
        self.refresh();
        let mut lo = (base + if base == DATA { FIXED_SLOTS_END } else { 0x100 }) | align;
        let fits = |lo: i64| (lo + size <= end - 0x100).then_some(lo);
        if self.disjoint {
            if self.is_free(lo, lo + size) {
                return fits(lo);
            }
            let mut k = lower_bound(&self.starts, base);
            let stop = lower_bound(&self.starts, end);
            while k < stop {
                lo = ((self.ends[k] + 4 + 3) & !3) | align;
                let n = lower_bound(&self.starts, lo + size + 4);
                if n == 0 || self.ends[n - 1] + 4 <= lo {
                    return fits(lo);
                }
                // Every intervening candidate still overlaps this blocker.
                // Keep its last few bytes: alignment can round past it.
                let want = self.ends[n - 1] - 7;
                k = k + 1 + self.ends[k + 1..stop].partition_point(|x| *x < want);
            }
            return None;
        }
        let mut spans: Vec<(i64, i64)> = self.used.iter().filter(|u| base <= u.0 && u.0 < end).copied().collect();
        spans.sort_unstable();
        for (_, b) in spans {
            if self.is_free(lo, lo + size) {
                break;
            }
            lo = ((b + 4 + 3) & !3) | align;
        }
        if self.is_free(lo, lo + size) { fits(lo) } else { None }
    }

    /// The first of up to `tries` random candidates, each `count` fragments of
    /// `length` bytes `stride` apart, whose fragments are all free. `rng` is
    /// passed, for those that probe from another stream.
    #[allow(clippy::too_many_arguments)]
    pub fn probe(&mut self, rng: &mut Random, low: i64, width: i64, align: i64, stride: i64, count: i64, length: i64, tries: i64) -> Option<i64> {
        self.refresh();
        for _ in 0..tries {
            let at = ((low + rng.randbelow(width as u64) as i64) & !3) | align;
            if (0..count).all(|i| self.is_free(at + stride * i, at + stride * i + length)) {
                return Some(at);
            }
        }
        None
    }

    pub fn scan(&mut self, low: i64, stop: i64, step: i64, stride: i64, count: i64, length: i64) -> Option<i64> {
        self.refresh();
        (low..stop).step_by(step as usize).find(|at| (0..count).all(|i| self.is_free(at + stride * i, at + stride * i + length)))
    }

    /// Start of `size` bytes ending at `end` if that is free, else starting at
    /// `align` (mod 4).
    pub fn place_at(&mut self, rng: &mut Random, size: i64, align: i64, end: Option<i64>) -> Result<i64, GenError> {
        self.refresh();
        let mut found = end.map(|e| e - size).filter(|lo| self.is_free(*lo, *lo + size));
        if found.is_none() {
            let probes = if self.compact || size > DATA_SIZE - 0x200 { 0 } else { 1000 };
            let width = if probes != 0 { DATA_SIZE - 0x100 - size - FIXED_SLOTS_END } else { 0 };
            found = self.probe(rng, DATA + FIXED_SLOTS_END, width, align, 0, 1, size, probes);
            if found.is_none() {
                found = self.first_fit(DATA, DATA_END, size, align);
            }
            if found.is_none() && self.wide {
                found = self.first_fit(BIG, BIG + WIDE_ROOM, size, align);
            }
            // An object too large for the room that strided records left (the
            // main screen beside a command world) takes the next.
            if found.is_none() && self.wide {
                found = self.first_fit(BIG + WIDE_ROOM, BIG + 2 * WIDE_ROOM, size, align);
            }
        }
        let Some(lo) = found else {
            return Err(GenError::NoRoom(format!("no room in the data region for {size:#x} bytes")));
        };
        self.used.push((lo, lo + size));
        if self.disjoint {
            // Just proved free: keep the sorted index rather than sort all
            // earlier placements on the next call.
            let k = lower_bound(&self.starts, lo);
            self.starts.insert(k, lo);
            self.ends.insert(k, lo + size);
        } else {
            self.dirty = true;
        }
        Ok(lo)
    }

    /// `lay.place(size, align)`.
    #[inline]
    pub fn place(&mut self, rng: &mut Random, size: i64, align: i64) -> Result<i64, GenError> {
        self.place_at(rng, size, align, None)
    }
}
