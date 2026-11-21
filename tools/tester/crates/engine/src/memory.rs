//! Guest memory: a 4 GiB reservation per side, whose pages hold what a state
//! writes, and otherwise the fill, made when a page is first touched.
//!
//! Game code follows pointers it loaded or computed, which random initial
//! states rarely make valid. So an access outside the fixed regions maps the
//! page on that side, filled from the state's seed and the page's address,
//! and both sides see the same contents. The regions' pages start each state
//! inaccessible too, and the first access fills them with what filling the
//! whole region would have put there: the generator is a counter, so a page's
//! words follow from the seed and where the page is in the regions.

use std::arch::x86_64::*;
use std::cell::Cell;

pub const PAGE: u32 = 0x1000;
/// 4 GiB plus room for accesses that run past the top.
pub const SPACE: usize = (1 << 32) + 0x10000;
/// Below and above the space: a string instruction that wraps stops in it.
const GUARD: usize = 1 << 20;
pub const MAGIC: u32 = 0x3FFF_F000;
pub const GDT: u32 = 0x3FFF_E000;
pub const USER_ENTRY: u32 = GDT + 0x800;
pub const USER_FRAME: u32 = GDT + 0x810;
pub const MAX_DEMAND_PAGES: usize = 256;
pub const RNG_STEP: u64 = 0x9E37_79B9_7F4A_7C15;
/// Page-outs of released demand pages wait for this many of them.
const RESIDENT_LIMIT: usize = 16384;
/// More pages than this that a state touches are no routine for the states
/// after it (STICKY): a large input, whose pages cost little to protect
/// together.
const STICKY_MAX: usize = 256;

pub const OPT_X87: u32 = 1;
pub const OPT_NAN_ANY: u32 = 4;
pub const OPT_FUNC: u32 = 64;
pub const OPT_FP_FILL: u32 = 128;
pub const OPT_SMALL_FILL: u32 = 256;
pub const OPT_TRAPS: u32 = 512;
pub const OPT_NO_DEMAND: u32 = 2048;
pub const OPT_COVER: u32 = 4096;
pub const OPT_IMAGE: u32 = 8192;

#[derive(Clone, Copy)]
pub struct Region {
    pub base: u32,
    pub size: u32,
    pub code: bool,
    /// The words of the regions before it, which a fill of them all fills first.
    pub words: u64,
}

/// The fill of a state, which all sides of a comparison share.
pub struct Fill {
    pub regions: Vec<Region>,
    pub image: Vec<(u32, Vec<u8>)>,
    pub seed: u64,
    pub opts: u32,
    pub no_demand: bool,
    pub small: bool,
    has_avx512: bool,
    profiled: bool,
    // Filled bytes, explicit copies, and lengths offered to exact comparisons.
    pub byte_counts: Cell<[u64; 4]>,
}

#[inline]
pub fn next(s: &mut u64) -> u64 {
    *s = s.wrapping_add(RNG_STEP);
    let mut z = *s;
    z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
    z ^ (z >> 31)
}

impl Fill {
    pub fn new() -> Self {
        Self {
            regions: Vec::new(),
            image: Vec::new(),
            seed: 0,
            opts: 0,
            no_demand: false,
            small: false,
            has_avx512: is_x86_feature_detected!("avx512f") && is_x86_feature_detected!("avx512dq"),
            profiled: std::env::var_os("CIV3R_PROFILE").is_some(),
            byte_counts: Cell::new([0; 4]),
        }
    }

    /// A mix of pointers into the data region, small signed values and random
    /// (or small unsigned) words.
    fn words(&self, p: *mut u32, n: u32, state: &mut u64) {
        self.count_bytes(0, n as usize * 4);
        let data = self.regions[0];
        let index = data.size / 4;
        let mut k = 0;
        let fp = self.opts & OPT_FP_FILL != 0;
        if self.has_avx512 && index.is_power_of_two() {
            k = unsafe { fill_vector(p, n, state, data.base, index, self.small, fp) };
        }
        while k < n {
            let x = next(state);
            let w = if fp && k & 1 != 0 && x & 4 != 0 {
                // Sign, exponent 2^-40..2^40, random mantissa bits.
                (((x >> 63) << 31) | ((983 + (x >> 8) % 81) << 20) | ((x >> 24) & 0xFFFFF)) as u32
            } else {
                match x & 3 {
                    0 => data.base.wrapping_add((((x >> 8) % index as u64) * 4) as u32),
                    1 => (x >> 8) as u8 as i8 as i32 as u32,
                    _ if self.small => ((x >> 32) % 16) as u32,
                    _ => (x >> 32) as u32,
                }
            };
            unsafe { p.add(k as usize).write_unaligned(w) };
            k += 1;
        }
    }

    #[inline]
    pub fn count_bytes(&self, kind: usize, bytes: usize) {
        if self.profiled {
            let mut counts = self.byte_counts.get();
            counts[kind] += bytes as u64;
            self.byte_counts.set(counts);
        }
    }

    /// A demand page's initial words.
    pub fn demand_words(&self, p: *mut u8, page: u32, seed: u64) {
        let mut s = seed ^ (page as u64).wrapping_mul(0xD1B5_4A32_D192_ED03);
        self.words(p.cast(), PAGE / 4, &mut s);
    }

    /// A region page's initial words: the image's data where the test starts
    /// from it, which the state holds whatever its fill, and the fill elsewhere.
    pub fn region_words(&self, p: *mut u8, r: &Region, page: u32, seed: u64) {
        let mut s = seed.wrapping_add((r.words + ((page - r.base) / 4) as u64).wrapping_mul(RNG_STEP));
        self.words(p.cast(), PAGE / 4, &mut s);
        if self.opts & OPT_IMAGE == 0 {
            return;
        }
        for (addr, bytes) in &self.image {
            let lo = (*addr as u64).max(page as u64);
            let hi = (*addr as u64 + bytes.len() as u64).min(page as u64 + PAGE as u64);
            if lo < hi {
                unsafe {
                    std::ptr::copy_nonoverlapping(
                        bytes.as_ptr().add((lo - *addr as u64) as usize),
                        p.add((lo - page as u64) as usize),
                        (hi - lo) as usize,
                    )
                };
            }
        }
    }

    pub fn fixed_page(&self, page: u32) -> bool {
        page == MAGIC || page == GDT || self.regions.iter().any(|r| page.wrapping_sub(r.base) < r.size)
    }

    pub fn filled_region(&self, page: u32) -> Option<&Region> {
        self.regions.iter().find(|r| !r.code && page.wrapping_sub(r.base) < r.size)
    }

    /// A page's initial words on a side that has not touched it, with `seed`.
    pub fn initial_words(&self, p: *mut u8, page: u32, seed: u64) {
        match self.filled_region(page) {
            Some(r) => self.region_words(p, r, page, seed),
            None => self.demand_words(p, page, seed),
        }
    }
}

impl Default for Fill {
    fn default() -> Self {
        Self::new()
    }
}

#[target_feature(enable = "avx512f,avx512dq,avx2")]
unsafe fn fill_vector(p: *mut u32, n: u32, counter: &mut u64, base: u32, words: u32, small: bool, fp: bool) -> u32 {
    let step = RNG_STEP as i64;
    let mul = |k: i64| step.wrapping_mul(k);
    let steps = _mm512_setr_epi64(mul(1), mul(2), mul(3), mul(4), mul(5), mul(6), mul(7), mul(8));
    let m1 = _mm512_set1_epi64(0xBF58_476D_1CE4_E5B9u64 as i64);
    let m2 = _mm512_set1_epi64(0x94D0_49BB_1331_11EBu64 as i64);
    let zero = _mm512_setzero_si512();
    let one = _mm512_set1_epi64(1);
    let three = _mm512_set1_epi64(3);
    let sign = _mm512_set1_epi64(128);
    let mask = _mm512_set1_epi64(if small { 15 } else { u32::MAX as i64 });
    let region = _mm512_set1_epi64(base as i64);
    let index = _mm512_set1_epi64(words as i64 - 1);
    let low27 = _mm512_set1_epi64((1 << 27) - 1);
    let low20 = _mm512_set1_epi64((1 << 20) - 1);
    // Keeps the sum of the parts positive.
    let offset81 = _mm512_set1_epi64(81 << 21);
    // 2^38 / 81, rounded up: exact for the sum's values, under 2^29.
    let inverse81 = _mm512_set1_epi64(3393554407);
    let eighty_one = _mm512_set1_epi64(81);
    let exponent0 = _mm512_set1_epi64(983);
    let four = _mm512_set1_epi64(4);
    let mut k = 0;
    while n - k >= 8 {
        let mut x = _mm512_add_epi64(_mm512_set1_epi64(*counter as i64), steps);
        *counter = counter.wrapping_add(RNG_STEP.wrapping_mul(8));
        x = _mm512_mullo_epi64(_mm512_xor_si512(x, _mm512_srli_epi64::<30>(x)), m1);
        x = _mm512_mullo_epi64(_mm512_xor_si512(x, _mm512_srli_epi64::<27>(x)), m2);
        x = _mm512_xor_si512(x, _mm512_srli_epi64::<31>(x));
        let kind = _mm512_and_si512(x, three);
        let byte = _mm512_and_si512(_mm512_srli_epi64::<8>(x), _mm512_set1_epi64(255));
        let signed_byte = _mm512_sub_epi64(_mm512_xor_si512(byte, sign), sign);
        let pointer = _mm512_add_epi64(region, _mm512_slli_epi64::<2>(_mm512_and_si512(_mm512_srli_epi64::<8>(x), index)));
        let mut out = _mm512_and_si512(_mm512_srli_epi64::<32>(x), mask);
        out = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(kind, one), out, signed_byte);
        out = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(kind, zero), out, pointer);
        if fp {
            // The doubles' high words, in half of the odd words (Fill::words).
            // 2^27 is -1 mod 81 and 2^54 is 1, so a sum of its 27-bit parts has the
            // remainder of x >> 8; it fits 32 bits, where a multiply gives the quotient.
            let y = _mm512_srli_epi64::<8>(x);
            let parts = _mm512_add_epi64(_mm512_and_si512(y, low27), _mm512_srli_epi64::<54>(y));
            let v = _mm512_sub_epi64(_mm512_add_epi64(parts, offset81), _mm512_and_si512(_mm512_srli_epi64::<27>(y), low27));
            let q = _mm512_srli_epi64::<38>(_mm512_mul_epu32(v, inverse81));
            let r = _mm512_sub_epi64(v, _mm512_mul_epu32(q, eighty_one));
            let exponent = _mm512_slli_epi64::<20>(_mm512_add_epi64(r, exponent0));
            let sign = _mm512_slli_epi64::<31>(_mm512_srli_epi64::<63>(x));
            let mantissa = _mm512_and_si512(_mm512_srli_epi64::<24>(x), low20);
            let double = _mm512_or_si512(_mm512_or_si512(sign, exponent), mantissa);
            let high_words = _mm512_mask_test_epi64_mask(0xAA, x, four);
            out = _mm512_mask_blend_epi64(high_words, out, double);
        }
        unsafe { _mm256_storeu_si256(p.add(k as usize).cast(), _mm512_cvtepi64_epi32(out)) };
        k += 8;
    }
    k
}

/// One side's memory: what it has touched of the regions and past them.
pub struct Side {
    pub mem: *mut u8,
    pub region_pages: Vec<u32>,
    pub demand_pages: Vec<u32>,
    region_bits: Vec<u64>,
    demand_bits: Vec<u64>,
    /// With page 0 behind a file, the page after 4 GiB shows it too: the
    /// access that runs past the top of the address space wraps to it.
    wraps: bool,
    /// Released demand pages that still hold memory, one bit each and listed.
    resident: Vec<u32>,
    resident_bits: Vec<u64>,
    /// Region pages that stay accessible between states: a test's states touch
    /// mostly the same ones, and refilling a page costs a fifth of a fault and
    /// two protection changes. Each state starts with them filled, as if it
    /// had touched them, which compares what is the same on both sides.
    sticky: Vec<u32>,
    sticky_bits: Vec<u64>,
    /// Region pages released but still accessible, one bit each and listed. The next
    /// state may want them too: only `arm` takes them away, as faults tell what a run
    /// touches, and changing a page's protection costs far more than looking at a bit.
    stale: Vec<u32>,
    stale_bits: Vec<u64>,
}

fn bit(bits: &[u64], page: u32) -> bool {
    bits[(page >> 18) as usize] >> ((page >> 12) & 63) & 1 != 0
}

fn set_bit(bits: &mut [u64], page: u32) {
    bits[(page >> 18) as usize] |= 1 << ((page >> 12) & 63);
}

fn clear_bit(bits: &mut [u64], page: u32) {
    bits[(page >> 18) as usize] &= !(1 << ((page >> 12) & 63));
}

fn protect(p: *mut u8, n: usize, prot: i32) {
    assert!(unsafe { libc::mprotect(p.cast(), n, prot) } == 0, "mprotect failed");
}

fn map_at(p: *mut u8, fd: i32) {
    let at = unsafe {
        libc::mmap(p.cast(), PAGE as usize, libc::PROT_NONE, libc::MAP_SHARED | libc::MAP_FIXED, fd, 0)
    };
    assert!(at != libc::MAP_FAILED, "cannot map page 0");
}

impl Side {
    pub fn new(wraps: bool, region_words: u64) -> Self {
        let p = unsafe {
            libc::mmap(
                std::ptr::null_mut(),
                SPACE + 2 * GUARD,
                libc::PROT_NONE,
                libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE,
                -1,
                0,
            )
        };
        assert!(p != libc::MAP_FAILED, "cannot reserve guest space");
        let mem = unsafe { p.cast::<u8>().add(GUARD) };
        if wraps {
            let fd = unsafe { libc::memfd_create(c"page0".as_ptr(), 0) };
            assert!(fd >= 0 && unsafe { libc::ftruncate(fd, PAGE as i64) } == 0, "cannot create the page 0 file");
            map_at(mem, fd);
            map_at(unsafe { mem.add(1 << 32) }, fd);
        }
        Self {
            mem,
            region_pages: Vec::with_capacity((region_words * 4 / PAGE as u64) as usize + 1),
            demand_pages: Vec::with_capacity(4 * MAX_DEMAND_PAGES),
            region_bits: vec![0; (1 << 20) / 64],
            demand_bits: vec![0; (1 << 20) / 64],
            wraps,
            resident: Vec::with_capacity(RESIDENT_LIMIT),
            resident_bits: vec![0; (1 << 20) / 64],
            sticky: Vec::with_capacity(STICKY_MAX),
            sticky_bits: vec![0; (1 << 20) / 64],
            stale: Vec::with_capacity(STICKY_MAX),
            stale_bits: vec![0; (1 << 20) / 64],
        }
    }

    #[inline]
    pub fn at(&self, addr: u32) -> *mut u8 {
        unsafe { self.mem.add(addr as usize) }
    }

    pub fn commit(&self, base: u32, size: u32) {
        protect(self.at(base), size as usize, libc::PROT_READ | libc::PROT_WRITE);
    }

    /// The code, read-only: all sides of all workers share its pages.
    pub fn map_code(&self, fd: i32, base: u32, size: u32) {
        let at = unsafe { libc::mmap(self.at(base).cast(), size as usize, libc::PROT_READ, libc::MAP_SHARED | libc::MAP_FIXED, fd, 0) };
        assert!(at != libc::MAP_FAILED, "cannot map the code");
    }

    #[inline]
    pub fn has_demand(&self, page: u32) -> bool {
        bit(&self.demand_bits, page)
    }

    #[inline]
    pub fn has_region(&self, page: u32) -> bool {
        bit(&self.region_bits, page)
    }

    /// The region pages touched this state, a bit each (bit k of word k / 64 is
    /// page k), for the code under test to read (lifted::LiftedIn::touched).
    pub fn region_bits(&self) -> *const u64 {
        self.region_bits.as_ptr()
    }

    /// Whether the address lies in this side's space, the guards too, and
    /// which guest address that is.
    #[inline]
    pub fn guest_of(&self, host: u64) -> Option<u64> {
        let base = self.mem as u64;
        let below = base - GUARD as u64;
        if host >= below && host < base + (SPACE + GUARD) as u64 { Some(host.wrapping_sub(base)) } else { None }
    }

    fn init_region_page(&mut self, f: &Fill, r: &Region, page: u32, fill: bool) {
        clear_bit(&mut self.stale_bits, page);
        if fill {
            f.region_words(self.at(page), r, page, f.seed);
        }
        self.region_pages.push(page);
        set_bit(&mut self.region_bits, page);
    }

    /// Fills the pages of `[addr, addr + size)` in the regions. With
    /// `overwrite`, whole pages stay unfilled: the caller writes them. Large
    /// inputs and zero spans need one protection change per region, rather
    /// than one syscall per page.
    pub fn fill_range(&mut self, f: &Fill, addr: u32, size: usize, overwrite: bool) {
        if size == 0 {
            return;
        }
        let end = addr as u64 + size as u64;
        let mut page = (addr & !(PAGE - 1)) as u64;
        while page < end {
            let p = page as u32;
            // Most writes fall on a page that an earlier one filled.
            if self.has_region(p) {
                page += PAGE as u64;
                continue;
            }
            let Some(r) = f.filled_region(p).copied() else {
                page += PAGE as u64;
                continue;
            };
            let hi = end.min(r.base as u64 + r.size as u64);
            let stop = (hi + PAGE as u64 - 1) & !(PAGE as u64 - 1);
            if (page..stop).step_by(PAGE as usize).any(|q| !bit(&self.sticky_bits, q as u32) && !self.has_region(q as u32) && !bit(&self.stale_bits, q as u32)) {
                protect(self.at(page as u32), (stop - page) as usize, libc::PROT_READ | libc::PROT_WRITE);
            }
            while page < stop {
                let at = page as u32;
                if !self.has_region(at) {
                    let whole = overwrite && page >= addr as u64 && page + PAGE as u64 <= end;
                    self.init_region_page(f, &r, at, !whole);
                }
                page += PAGE as u64;
            }
        }
    }

    /// The region pages that stay accessible until further notice are `pages`
    /// (sorted), which this side need not have touched. Between states.
    pub fn keep_pages(&mut self, pages: &[u32]) {
        let pages = &pages[..pages.len().min(STICKY_MAX)];
        let needs = |side: &Self, page: u32| !side.has_region(page) && !bit(&side.stale_bits, page);
        let mut k = 0;
        while k < pages.len() {
            if !needs(self, pages[k]) {
                k += 1;
                continue;
            }
            let mut n = 1;
            while k + n < pages.len() && pages[k + n] == pages[k] + n as u32 * PAGE && needs(self, pages[k + n]) {
                n += 1;
            }
            protect(self.at(pages[k]), n * PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
            k += n;
        }
        for &page in pages {
            if !self.has_region(page) {
                clear_bit(&mut self.stale_bits, page);
                self.init_region_page_listed(page);
            }
            set_bit(&mut self.sticky_bits, page);
            self.sticky.push(page);
        }
    }

    fn init_region_page_listed(&mut self, page: u32) {
        self.region_pages.push(page);
        set_bit(&mut self.region_bits, page);
    }

    /// Back to learning what the states touch.
    pub fn drop_kept_pages(&mut self) {
        for k in 0..self.sticky.len() {
            let page = self.sticky[k];
            clear_bit(&mut self.sticky_bits, page);
            set_bit(&mut self.stale_bits, page);
            self.stale.push(page);
        }
        self.sticky.clear();
    }

    /// Takes away the released pages that the state made ready here did not want: from
    /// now on a touch of them faults. Before a run on this side.
    pub fn arm(&mut self) {
        self.stale.sort_unstable();
        self.stale.dedup();
        let mut k = 0;
        while k < self.stale.len() {
            let page = self.stale[k];
            if !bit(&self.stale_bits, page) {
                k += 1;
                continue;
            }
            let mut n = 1;
            clear_bit(&mut self.stale_bits, page);
            while k + n < self.stale.len() && self.stale[k + n] == page + n as u32 * PAGE && bit(&self.stale_bits, self.stale[k + n]) {
                clear_bit(&mut self.stale_bits, self.stale[k + n]);
                n += 1;
            }
            protect(self.at(page), n * PAGE as usize, libc::PROT_NONE);
            k += n;
        }
        self.stale.clear();
    }

    /// Fills what stays accessible and the state did not write.
    pub fn fill_kept_pages(&mut self, f: &Fill) {
        for k in 0..self.sticky.len() {
            let page = self.sticky[k];
            if !self.has_region(page) {
                let r = f.filled_region(page).copied().expect("a region's page");
                self.init_region_page(f, &r, page, true);
            }
        }
    }

    /// A fault on a region page not filled this state.
    #[inline]
    pub fn fill_on_fault(&mut self, f: &Fill, page: u32) -> bool {
        let Some(r) = f.filled_region(page).copied() else { return false };
        if self.has_region(page) {
            return false;
        }
        protect(self.at(page), PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
        self.init_region_page(f, &r, page, true);
        true
    }

    /// Maps a demand page and fills it. False where the state has no such
    /// page: a fixed page, one it has, or the limit reached.
    pub fn demand(&mut self, f: &Fill, page: u32, limit: usize) -> bool {
        if f.no_demand || f.fixed_page(page) || self.has_demand(page) || self.demand_pages.len() >= limit {
            return false;
        }
        if page == 0 && self.wraps {
            protect(self.mem, PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
            protect(unsafe { self.mem.add(1 << 32) }, PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
        } else {
            protect(self.at(page), PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
        }
        f.demand_words(self.at(page), page, f.seed);
        self.demand_pages.push(page);
        set_bit(&mut self.demand_bits, page);
        true
    }

    pub fn release(&mut self) {
        for k in 0..self.demand_pages.len() {
            let page = self.demand_pages[k];
            if page == 0 && self.wraps {
                protect(self.mem, PAGE as usize, libc::PROT_NONE);
                protect(unsafe { self.mem.add(1 << 32) }, PAGE as usize, libc::PROT_NONE);
            } else {
                protect(self.at(page), PAGE as usize, libc::PROT_NONE);
                if !bit(&self.resident_bits, page) {
                    set_bit(&mut self.resident_bits, page);
                    self.resident.push(page);
                }
            }
            clear_bit(&mut self.demand_bits, page);
        }
        self.demand_pages.clear();
        // The next fill writes a page anew, so only memory use asks for them
        // back: wild pointers touch new pages for as long as a process runs.
        if self.resident.len() >= RESIDENT_LIMIT {
            for k in 0..self.resident.len() {
                let page = self.resident[k];
                clear_bit(&mut self.resident_bits, page);
                assert!(unsafe { libc::madvise(self.at(page).cast(), PAGE as usize, libc::MADV_DONTNEED) } == 0, "madvise failed");
            }
            self.resident.clear();
        }
        for k in 0..self.region_pages.len() {
            let page = self.region_pages[k];
            clear_bit(&mut self.region_bits, page);
            if !bit(&self.sticky_bits, page) {
                set_bit(&mut self.stale_bits, page);
                self.stale.push(page);
            }
        }
        self.region_pages.clear();
    }

    #[inline]
    pub fn rd32(&self, addr: u32) -> u32 {
        unsafe { self.at(addr).cast::<u32>().read_unaligned() }
    }

    pub fn bytes(&self, addr: u32, n: usize) -> &[u8] {
        unsafe { std::slice::from_raw_parts(self.at(addr), n) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // The fill word by word, against the vector fill: this also checks the bytes past the end
    // and the next counter, which demand pages rely on. `Fill`
    // takes the vector path where the CPU has it and the region's words are a power of two.
    fn scalar(out: &mut [u32], counter: &mut u64, base: u32, words: u32, small: bool, fp: bool) {
        for (k, slot) in out.iter_mut().enumerate() {
            *counter = counter.wrapping_add(RNG_STEP);
            let mut x = *counter;
            x = (x ^ (x >> 30)).wrapping_mul(0xBF58476D1CE4E5B9);
            x = (x ^ (x >> 27)).wrapping_mul(0x94D049BB133111EB);
            x ^= x >> 31;
            *slot = if fp && k % 2 == 1 && x & 4 != 0 {
                (((x >> 63) << 31) | ((983 + (x >> 8) % 81) << 20) | ((x >> 24) & 0xFFFFF)) as u32
            } else {
                match x & 3 {
                    0 => base.wrapping_add((((x >> 8) % words as u64) * 4) as u32),
                    1 => (x >> 8) as u8 as i8 as i32 as u32,
                    _ if small => ((x >> 32) % 16) as u32,
                    _ => (x >> 32) as u32,
                }
            };
        }
    }

    #[test]
    fn vector_fill_matches_scalar() {
        for words in [1u32, 2, 3, 16, 16384, 4194304] {
            for base in [0u32, 0x20000000, 0xFFFFFFFC] {
                for n in [0usize, 1, 2, 7, 8, 9, 15, 16, 17, 1023, 1024, 2048] {
                    for seed in [0u64, 1, u64::MAX, 0x78ABCDEF0123] {
                        for (small, fp) in [(false, false), (true, false), (false, true), (true, true)] {
                            let mut fill = Fill::new();
                            fill.regions.push(Region { base, size: words * 4, code: false, words: 0 });
                            fill.small = small;
                            fill.opts = if fp { OPT_FP_FILL } else { 0 };
                            let mut expected = vec![0xCCCCCCCCu32; n + 8];
                            let mut actual = expected.clone();
                            let (mut a, mut b) = (seed, seed);
                            scalar(&mut expected[..n], &mut a, base, words, small, fp);
                            fill.words(actual.as_mut_ptr(), n as u32, &mut b);
                            assert_eq!((a, &expected), (b, &actual), "words={words} base={base:#x} n={n} seed={seed:#x} small={small} fp={fp}");
                        }
                    }
                }
            }
        }
    }
}
