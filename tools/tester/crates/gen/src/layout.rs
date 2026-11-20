//! Disjoint placements in the data region, drawn from the state's stream.

use crate::harness::{GenError, BIG, DATA, DATA_SIZE, FIXED_SLOTS_END};
use crate::random::Random;

pub const DATA_END: i64 = DATA + DATA_SIZE;
pub const WIDE_ROOM: i64 = 0x80000;

/// Disjoint placements in the data region, and with `wide` (a test of a wide
/// kind, `Test::big`) in the first WIDE_ROOM bytes of the BIG region once
/// the data region is full, and in the next WIDE_ROOM bytes for an object
/// that the first have no room left for.
#[derive(Clone, Copy)]
struct Fit {
    base: i64,
    end: i64,
    align: i64,
    size: i64,
    /// The start of the placement whose end is the first place left to try.
    from: i64,
}

/// How many searches of first fit a layout remembers.
const FITS: usize = 16;

pub struct Layout {
    used: Vec<(i64, i64)>,
    // Sorted starts, and the greatest end up to each, of `used` as of the
    // last refresh; `dirty` where `used` changed otherwise than by a place
    // that kept them.
    starts: Vec<i64>,
    ends: Vec<i64>,
    disjoint: bool,
    dirty: bool,
    /// Where first fit got to. A world's placements fill the region from the start, and
    /// a search that begins there passes them all, at each placement. Placements only
    /// take room: what had no room for an object has none for a larger one later.
    fits: Vec<Fit>,
    /// The next of `fits` to replace.
    next_fit: usize,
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
            fits: Vec::new(),
            next_fit: 0,
            compact,
            wide,
            wide_end: wide.then_some(BIG + WIDE_ROOM),
        }
    }

    /// The spans in the order they were taken.
    pub fn used(&self) -> &[(i64, i64)] {
        &self.used
    }

    /// Takes a span: a strided record's part, or a block's object.
    pub fn push_span(&mut self, span: (i64, i64)) {
        self.used.push(span);
        self.dirty = true;
    }

    /// Drops the spans from the n-th on: a speculative placement taken back.
    pub fn truncate(&mut self, n: usize) {
        self.used.truncate(n);
        self.dirty = true;
    }

    fn refresh(&mut self) {
        if !self.dirty {
            return;
        }
        self.dirty = false;
        self.fits.clear();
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
            let same = |f: &&Fit| f.base == base && f.end == end && f.align == align && f.size <= size;
            let resume = self.fits.iter().filter(same).map(|f| f.from).max();
            let first = lower_bound(&self.starts, base);
            if resume.is_none() && self.is_free(lo, lo + size) {
                return fits(lo);
            }
            let mut k = resume.map_or(first, |from| lower_bound(&self.starts, from));
            let stop = lower_bound(&self.starts, end);
            while k < stop {
                lo = ((self.ends[k] + 4 + 3) & !3) | align;
                let n = lower_bound(&self.starts, lo + size + 4);
                if n == 0 || self.ends[n - 1] + 4 <= lo {
                    // A placement that reaches past the first place has room before it
                    // that the search does not look at, which a later placement can change.
                    if first == 0 || self.ends[first - 1] + 4 <= (base + if base == DATA { FIXED_SLOTS_END } else { 0x100 }) | align {
                        self.remember(Fit { base, end, align, size, from: self.starts[k] });
                    }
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

    fn remember(&mut self, fit: Fit) {
        let same = |f: &Fit| f.base == fit.base && f.end == fit.end && f.align == fit.align && f.size == fit.size;
        if let Some(f) = self.fits.iter_mut().find(|f| same(f)) {
            f.from = fit.from;
        } else if self.fits.len() < FITS {
            self.fits.push(fit);
        } else {
            self.fits[self.next_fit] = fit;
            self.next_fit = (self.next_fit + 1) % FITS;
        }
    }

    /// The first of up to `tries` random candidates, each `count` fragments of
    /// `length` bytes `stride` apart, whose fragments are all free. `rng` is
    /// passed, for those that probe from another stream.
    #[allow(clippy::too_many_arguments)]
    pub fn probe(&mut self, rng: &mut Random, low: i64, width: i64, align: i64, stride: i64, count: i64, length: i64, tries: i64) -> Option<i64> {
        self.refresh();
        // A large object in a full region fails try after try, but its draws must be made.
        const HOPE: i64 = 8;
        for k in 0..tries {
            let at = ((low + rng.randbelow(width as u64) as i64) & !3) | align;
            if k == HOPE && count == 1 && !self.has_gap(low - 3, low + width + 3, length) {
                for _ in k + 1..tries {
                    rng.randbelow(width as u64);
                }
                return None;
            }
            if (0..count).all(|i| self.is_free(at + stride * i, at + stride * i + length)) {
                return Some(at);
            }
        }
        None
    }

    /// Whether `length` bytes starting in [lo, hi] can be free.
    fn has_gap(&self, lo: i64, hi: i64, length: i64) -> bool {
        let n = self.starts.len();
        // Before the first placement, between two, and after the last.
        (n == 0 || lo + length + 4 <= self.starts[0])
            || (0..n).any(|k| {
                let from = (self.ends[k] + 4).max(lo);
                from <= hi && self.starts.get(k + 1).is_none_or(|next| from + length + 4 <= *next)
            })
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

    /// The first room of `size` bytes in the data region, or the wide room after it, without a draw: for what a
    /// state places after the rest, whose draws it leaves as they were.
    pub fn place_first(&mut self, size: i64, align: i64) -> Result<i64, GenError> {
        self.refresh();
        let mut found = self.first_fit(DATA, DATA_END, size, align);
        if found.is_none() && self.wide {
            found = self.first_fit(BIG, BIG + WIDE_ROOM, size, align);
        }
        let Some(lo) = found else {
            return Err(GenError::NoRoom(format!("no room in the data region for {size:#x} bytes")));
        };
        self.used.push((lo, lo + size));
        if self.disjoint {
            let k = lower_bound(&self.starts, lo);
            self.starts.insert(k, lo);
            self.ends.insert(k, lo + size);
        } else {
            self.dirty = true;
        }
        Ok(lo)
    }

    #[inline]
    pub fn place(&mut self, rng: &mut Random, size: i64, align: i64) -> Result<i64, GenError> {
        self.place_at(rng, size, align, None)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // What getstate's equality shows: the two streams go on alike.
    fn same_stream(a: &Random, b: &Random) -> bool {
        let (mut a, mut b) = (a.clone(), b.clone());
        (0..8).all(|_| a.getrandbits_u64(64) == b.getrandbits_u64(64))
    }

    fn fragments_free(used: &[(i64, i64)], at: i64, stride: i64, count: i64, length: i64) -> bool {
        (0..count).all(|i| !used.iter().any(|(a, b)| at + stride * i < b + 4 && *a < at + stride * i + length + 4))
    }

    // A probe that gives up on a full region draws what it would have, and finds nothing
    // that the tries would have.
    #[test]
    fn hopeless_probes_draw_the_same() {
        let mut picks = Random::from_int(11);
        let mut found = [0; 2];
        for seed in 0..2000 {
            let mut lay = Layout::new(false, false);
            let mut at = DATA + 0x1000;
            for _ in 0..picks.randrange(1, 40) {
                let size = picks.randrange(1, 0x400);
                lay.push_span((at, at + size));
                at += size + picks.randrange(0, 0x200);
            }
            let (width, length, align) = (picks.randrange(1, 0x8000), picks.randrange(0, 0x1000), picks.randrange_to(4));
            let used = lay.used().to_vec();
            let (mut rng, mut model) = (Random::from_int(seed), Random::from_int(seed));
            let low = DATA + 0x1000 + picks.randrange_to(0x1000);
            let mut want = None;
            for _ in 0..1000 {
                let at = ((low + model.randbelow(width as u64) as i64) & !3) | align;
                if fragments_free(&used, at, 0, 1, length) {
                    want = Some(at);
                    break;
                }
            }
            assert_eq!(lay.probe(&mut rng, low, width, align, 0, 1, length, 1000), want, "seed {seed}");
            assert!(same_stream(&rng, &model), "seed {seed}");
            found[want.is_some() as usize] += 1;
        }
        // It has seen both.
        assert!(found[0] > 100 && found[1] > 100, "{found:?}");
    }

    #[test]
    fn interval_probes_keep_first_fit_and_rng() {
        for seed in 0..20 {
            let (mut rng, mut original) = (Random::from_int(seed), Random::from_int(seed));
            let mut lay = Layout::new(false, false);
            for k in 0..32 {
                lay.push_span((0x1000 + k * 0x200, 0x1000 + k * 0x200 + 0x180));
            }
            let used = lay.used().to_vec();
            for (stride, count, length) in [(0, 1, 0), (0, 1, 4), (0x200, 5, 4), (0x210, 17, 4), (4, 0, 4)] {
                for (low, width) in [(0x1000, 0x180), (0x1100, 0x3000), (0x1000, 16)] {
                    let mut want = None;
                    for _ in 0..1000 {
                        let at = (low + original.randrange_to(width)) & !3;
                        if fragments_free(&used, at, stride, count, length) {
                            want = Some(at);
                            break;
                        }
                    }
                    assert_eq!(lay.probe(&mut rng, low, width, 0, stride, count, length, 1000), want);
                    assert!(same_stream(&rng, &original));
                    let want = (low..low + width).step_by(16).find(|at| fragments_free(&used, *at, stride, count, length));
                    assert_eq!(lay.scan(low, low + width, 16, stride, count, length), want);
                }
            }
        }
    }

    // The first fit without the index: from the base, past one placement
    // after another in their order, as long as this one is taken.
    fn original(lay: &mut Layout, base: i64, end: i64, size: i64, align: i64) -> Option<i64> {
        let mut lo = (base + if base == DATA { FIXED_SLOTS_END } else { 0x100 }) | align;
        let mut spans: Vec<(i64, i64)> = lay.used().iter().filter(|u| base <= u.0 && u.0 < end).copied().collect();
        spans.sort_unstable();
        for (_, b) in spans {
            if lay.free(lo, lo + size) {
                break;
            }
            lo = ((b + 4 + 3) & !3) | align;
        }
        (lay.free(lo, lo + size) && lo + size <= end - 0x100).then_some(lo)
    }

    #[test]
    fn layout_first_fit() {
        let mut rng = Random::from_int(1);
        for overlaps in [false, true] {
            for _ in 0..80 {
                let mut lay = Layout::new(false, false);
                let mut at = DATA + FIXED_SLOTS_END;
                for _ in 0..200 {
                    at += rng.randrange(0, 100);
                    let size = rng.randrange(0, if overlaps { 150 } else { 8 });
                    lay.push_span((at, at + size));
                    if !overlaps {
                        at += size;
                    }
                }
                rng.shuffle(&mut lay.used);
                lay.dirty = true;
                lay.refresh();
                assert_eq!(lay.disjoint, !overlaps);
                for align in 0..4 {
                    for size in [0, 1, 4, 16, 100, 1000, 0x10000] {
                        for base in [DATA, DATA + 0x100] {
                            let want = original(&mut lay, base, DATA_END, size, align);
                            assert_eq!(lay.first_fit(base, DATA_END, size, align), want);
                        }
                    }
                }
                // Taking back speculative placements invalidates the index too.
                lay.truncate(100);
                let want = original(&mut lay, DATA, DATA_END, 500, 3);
                assert_eq!(lay.first_fit(DATA, DATA_END, 500, 3), want);
            }
        }
    }

    // What first fit remembers changes nothing: a layout made anew from the same placements,
    // which remembers nothing, finds the same places, for all sizes in any order.
    #[test]
    fn first_fit_remembers_only_what_holds() {
        let mut rng = Random::from_int(5);
        for round in 0..200 {
            let mut lay = Layout::new(rng.randrange_to(2) == 0, true);
            let (base, end) = if round % 3 == 0 { (BIG, BIG + WIDE_ROOM) } else { (DATA, DATA_END) };
            for _ in 0..rng.randrange_to(4) {
                let at = base + 0x100 + rng.randrange_to(0x4000) * 4;
                lay.push_span((at, at + rng.randrange_to(0x100)));
            }
            for _ in 0..300 {
                let size = if rng.randrange_to(4) == 0 { rng.randrange_to(0x4000) } else { 4 * rng.randrange_to(8) };
                let align = rng.randrange_to(2) * 3;
                let found = lay.first_fit(base, end, size, align);
                let mut fresh = Layout::new(false, true);
                for span in lay.used().iter().skip(1) {
                    fresh.push_span(*span);
                }
                assert_eq!(found, fresh.first_fit(base, end, size, align), "round {round} size {size:#x} align {align}");
                // Most searches are placed; another looks past where it would have gone.
                if let Some(lo) = found.filter(|_| rng.randrange_to(4) != 0) {
                    lay.used.push((lo, lo + size));
                    if lay.disjoint {
                        let k = lower_bound(&lay.starts, lo);
                        lay.starts.insert(k, lo);
                        lay.ends.insert(k, lo + size);
                    } else {
                        lay.dirty = true;
                    }
                }
            }
        }
    }

    // A placement keeps the sorted index: what a rebuilt one gives after each is the same.
    #[test]
    fn layout_keeps_index_after_placement() {
        for seed in 0..8 {
            let (mut a, mut b) = (Layout::new(false, true), Layout::new(false, true));
            let (mut ra, mut rb, mut picks) = (Random::from_int(seed), Random::from_int(seed), Random::from_int(seed));
            for i in 0..120 {
                if i % 20 == 0 {
                    let span = (BIG + 0x100 + 16 * i, BIG + 0x108 + 16 * i);
                    a.push_span(span);
                    b.push_span(span);
                }
                let (size, align) = (picks.randrange_to(800), picks.randrange_to(4));
                let at = a.place(&mut ra, size, align).unwrap();
                assert_eq!(b.place(&mut rb, size, align).unwrap(), at);
                b.dirty = true;
                assert!(same_stream(&ra, &rb));
                a.refresh();
                b.refresh();
                assert_eq!((&a.starts, &a.ends), (&b.starts, &b.ends));
            }
        }
    }
}
