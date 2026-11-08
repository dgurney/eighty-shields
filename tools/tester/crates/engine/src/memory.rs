//! Guest memory: a 4 GiB reservation per side, whose pages hold what a state
//! writes, and otherwise the fill, made when a page is first touched.

use std::arch::x86_64::*;

pub const PAGE: u32 = 0x1000;
pub const SPACE: usize = (1 << 32) + 0x10000;
pub const MAGIC: u32 = 0x3FFF_F000;
pub const GDT: u32 = 0x3FFF_E000;
pub const MAX_DEMAND_PAGES: usize = 256;
const RNG_STEP: u64 = 0x9E37_79B9_7F4A_7C15;

pub const OPT_FP_FILL: u32 = 128;
pub const OPT_SMALL_FILL: u32 = 256;
pub const OPT_NO_DEMAND: u32 = 2048;
pub const OPT_IMAGE: u32 = 8192;

#[derive(Clone, Copy)]
pub struct Region {
    pub base: u32,
    pub size: u32,
    pub code: bool,
    /// The words of the regions before it, which a fill of them all fills first.
    pub words: u64,
}

/// The fill of a state, which both sides of a comparison share.
#[derive(Default)]
pub struct Fill {
    pub regions: Vec<Region>,
    pub image: Vec<(u32, Vec<u8>)>,
    pub seed: u64,
    pub opts: u32,
    pub no_demand: bool,
    pub small: bool,
    has_avx512: bool,
}

#[inline]
fn next(s: &mut u64) -> u64 {
    *s = s.wrapping_add(RNG_STEP);
    let mut z = *s;
    z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
    z ^ (z >> 31)
}

impl Fill {
    pub fn new() -> Self {
        Self { has_avx512: is_x86_feature_detected!("avx512f") && is_x86_feature_detected!("avx512dq"), ..Default::default() }
    }

    /// A mix of pointers into the data region, small signed values and random
    /// (or small unsigned) words.
    fn words(&self, p: *mut u32, n: u32, state: &mut u64) {
        let data = self.regions[0];
        let index = data.size / 4;
        let mut k = 0;
        let fp = self.opts & OPT_FP_FILL != 0;
        if !fp && self.has_avx512 && index.is_power_of_two() {
            k = unsafe { fill_vector(p, n, state, data.base, index, self.small) };
        }
        while k < n {
            let x = next(state);
            let w = if fp && k & 1 != 0 && x & 4 != 0 {
                (((x >> 63) << 31) | ((983 + (x >> 8) % 81) << 20) | ((x >> 24) & 0xFFFFF)) as u32
            } else {
                match x & 3 {
                    0 => data.base.wrapping_add((((x >> 8) % index as u64) * 4) as u32),
                    1 => (x >> 8) as u8 as i8 as i32 as u32,
                    _ => {
                        if self.small {
                            ((x >> 32) % 16) as u32
                        } else {
                            (x >> 32) as u32
                        }
                    }
                }
            };
            unsafe { p.add(k as usize).write_unaligned(w) };
            k += 1;
        }
    }

    fn demand_words(&self, p: *mut u8, page: u32) {
        let mut s = self.seed ^ (page as u64).wrapping_mul(0xD1B5_4A32_D192_ED03);
        self.words(p.cast(), PAGE / 4, &mut s);
    }

    fn region_words(&self, p: *mut u8, r: &Region, page: u32) {
        let mut s = self.seed.wrapping_add((r.words + ((page - r.base) / 4) as u64).wrapping_mul(RNG_STEP));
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
}

#[target_feature(enable = "avx512f,avx512dq,avx2")]
unsafe fn fill_vector(p: *mut u32, n: u32, counter: &mut u64, base: u32, words: u32, small: bool) -> u32 {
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
    /// With a file behind page 0, the page after 4 GiB shows it too.
    wrap_fd: i32,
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

impl Side {
    pub fn new(wrap: bool) -> Self {
        let p = unsafe {
            libc::mmap(
                std::ptr::null_mut(),
                SPACE,
                libc::PROT_NONE,
                libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE,
                -1,
                0,
            )
        };
        assert!(p != libc::MAP_FAILED, "cannot reserve guest space");
        let wrap_fd = if wrap {
            let fd = unsafe { libc::memfd_create(c"page0".as_ptr(), 0) };
            assert!(fd >= 0 && unsafe { libc::ftruncate(fd, PAGE as i64) } == 0, "cannot create the page 0 file");
            fd
        } else {
            -1
        };
        Self {
            mem: p.cast(),
            region_pages: Vec::with_capacity(1 << 16),
            demand_pages: Vec::with_capacity(2 * MAX_DEMAND_PAGES),
            region_bits: vec![0; (1 << 20) / 64],
            demand_bits: vec![0; (1 << 20) / 64],
            wrap_fd,
        }
    }

    pub fn commit(&self, base: u32, size: u32) {
        protect(unsafe { self.mem.add(base as usize) }, size as usize, libc::PROT_READ | libc::PROT_WRITE);
    }

    pub fn read_only(&self, base: u32, size: u32) {
        protect(unsafe { self.mem.add(base as usize) }, size as usize, libc::PROT_READ);
    }

    pub fn has_demand(&self, page: u32) -> bool {
        bit(&self.demand_bits, page)
    }

    pub fn has_region(&self, page: u32) -> bool {
        bit(&self.region_bits, page)
    }

    fn init_region_page(&mut self, f: &Fill, r: &Region, page: u32, fill: bool) {
        if fill {
            f.region_words(unsafe { self.mem.add(page as usize) }, r, page);
        }
        self.region_pages.push(page);
        set_bit(&mut self.region_bits, page);
    }

    /// Fills the pages of `[addr, addr + size)` in the regions. With
    /// `overwrite`, whole pages stay unfilled: the caller writes them.
    pub fn fill_range(&mut self, f: &Fill, addr: u32, size: usize, overwrite: bool) {
        if size == 0 {
            return;
        }
        let end = addr as u64 + size as u64;
        let mut page = (addr & !(PAGE - 1)) as u64;
        while page < end {
            let p = page as u32;
            let region = f.filled_region(p).copied();
            let Some(r) = region.filter(|_| !self.has_region(p)) else {
                page += PAGE as u64;
                continue;
            };
            let hi = end.min(r.base as u64 + r.size as u64);
            let stop = (hi + PAGE as u64 - 1) & !(PAGE as u64 - 1);
            protect(unsafe { self.mem.add(page as usize) }, (stop - page) as usize, libc::PROT_READ | libc::PROT_WRITE);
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

    /// The first touch of a page: fills it. False leaves it to fault.
    pub fn touch(&mut self, f: &Fill, page: u32) -> bool {
        if let Some(r) = f.filled_region(page).copied() {
            if self.has_region(page) {
                return false;
            }
            protect(unsafe { self.mem.add(page as usize) }, PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
            self.init_region_page(f, &r, page, true);
            return true;
        }
        self.demand(f, page, MAX_DEMAND_PAGES)
    }

    pub fn demand(&mut self, f: &Fill, page: u32, limit: usize) -> bool {
        if f.no_demand || f.fixed_page(page) || self.has_demand(page) || self.demand_pages.len() == limit {
            return false;
        }
        if page == 0 && self.wrap_fd >= 0 {
            for at in [0u64, 1 << 32] {
                let p = unsafe {
                    libc::mmap(
                        self.mem.add(at as usize).cast(),
                        PAGE as usize,
                        libc::PROT_READ | libc::PROT_WRITE,
                        libc::MAP_SHARED | libc::MAP_FIXED,
                        self.wrap_fd,
                        0,
                    )
                };
                assert!(p != libc::MAP_FAILED, "cannot map page 0");
            }
        } else {
            protect(unsafe { self.mem.add(page as usize) }, PAGE as usize, libc::PROT_READ | libc::PROT_WRITE);
        }
        f.demand_words(unsafe { self.mem.add(page as usize) }, page);
        self.demand_pages.push(page);
        set_bit(&mut self.demand_bits, page);
        true
    }

    pub fn release(&mut self) {
        for k in 0..self.demand_pages.len() {
            let page = self.demand_pages[k];
            if page == 0 && self.wrap_fd >= 0 {
                for at in [0u64, 1 << 32] {
                    let p = unsafe {
                        libc::mmap(
                            self.mem.add(at as usize).cast(),
                            PAGE as usize,
                            libc::PROT_NONE,
                            libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_FIXED | libc::MAP_NORESERVE,
                            -1,
                            0,
                        )
                    };
                    assert!(p != libc::MAP_FAILED, "cannot release page 0");
                }
            } else {
                let at = unsafe { self.mem.add(page as usize) };
                protect(at, PAGE as usize, libc::PROT_NONE);
                assert!(unsafe { libc::madvise(at.cast(), PAGE as usize, libc::MADV_DONTNEED) } == 0, "madvise failed");
            }
            clear_bit(&mut self.demand_bits, page);
        }
        self.demand_pages.clear();
        self.region_pages.sort_unstable();
        let mut k = 0;
        while k < self.region_pages.len() {
            let mut n = 1;
            while k + n < self.region_pages.len() && self.region_pages[k + n] == self.region_pages[k] + n as u32 * PAGE {
                n += 1;
            }
            protect(unsafe { self.mem.add(self.region_pages[k] as usize) }, n * PAGE as usize, libc::PROT_NONE);
            for j in k..k + n {
                clear_bit(&mut self.region_bits, self.region_pages[j]);
            }
            k += n;
        }
        self.region_pages.clear();
    }
}
