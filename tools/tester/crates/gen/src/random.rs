//! A Mersenne Twister (MT19937) and the draws made from it. The rules are part of
//! what a test is: how a seed becomes the key, which words a draw takes and which it
//! rejects, how a float comes of two words. The tests' states depend on them word for
//! word, so tests/random.txt pins them.

use sha2::{Digest, Sha512};

const N: usize = 624;
const M: usize = 397;

#[derive(Clone)]
pub struct Random {
    mt: [u32; N],
    index: usize,
}

impl Random {
    /// The complete stream position, for opt-in generator equivalence checks.
    pub fn proof(&self, out: &mut Vec<u8>) {
        out.extend_from_slice(&(self.index as u64).to_le_bytes());
        for word in self.mt { out.extend_from_slice(&word.to_le_bytes()); }
    }
    /// Seeds from a string: the string and its SHA-512, as one big-endian
    /// integer that seeds the generator.
    pub fn from_str(seed: &str) -> Self {
        Self::from_bytes(seed.as_bytes())
    }

    pub fn from_bytes(seed: &[u8]) -> Self {
        let digest = Sha512::digest(seed);
        let mut all = Vec::with_capacity(seed.len() + digest.len());
        all.extend_from_slice(seed);
        all.extend_from_slice(&digest);
        Self::from_key(&big_endian_words(&all))
    }

    /// Seeds from an integer: its absolute value's 32-bit words, low first.
    pub fn from_int(seed: i128) -> Self {
        let mut n = seed.unsigned_abs();
        let mut key = Vec::with_capacity(4);
        while n != 0 {
            key.push(n as u32);
            n >>= 32;
        }
        if key.is_empty() {
            key.push(0);
        }
        Self::from_key(&key)
    }

    fn from_key(key: &[u32]) -> Self {
        let mut r = Random { mt: [0; N], index: N };
        r.mt[0] = 19650218;
        for i in 1..N {
            r.mt[i] = 1812433253u32
                .wrapping_mul(r.mt[i - 1] ^ (r.mt[i - 1] >> 30))
                .wrapping_add(i as u32);
        }
        let (mut i, mut j) = (1, 0);
        for _ in 0..N.max(key.len()) {
            r.mt[i] = (r.mt[i] ^ (r.mt[i - 1] ^ (r.mt[i - 1] >> 30)).wrapping_mul(1664525))
                .wrapping_add(key[j])
                .wrapping_add(j as u32);
            i += 1;
            j += 1;
            if i >= N {
                r.mt[0] = r.mt[N - 1];
                i = 1;
            }
            if j >= key.len() {
                j = 0;
            }
        }
        for _ in 0..N - 1 {
            r.mt[i] = (r.mt[i] ^ (r.mt[i - 1] ^ (r.mt[i - 1] >> 30)).wrapping_mul(1566083941))
                .wrapping_sub(i as u32);
            i += 1;
            if i >= N {
                r.mt[0] = r.mt[N - 1];
                i = 1;
            }
        }
        r.mt[0] = 0x80000000;
        r
    }

    #[inline]
    fn word(&mut self) -> u32 {
        if self.index >= N {
            self.refill();
        }
        let mut y = self.mt[self.index];
        self.index += 1;
        y ^= y >> 11;
        y ^= (y << 7) & 0x9D2C5680;
        y ^= (y << 15) & 0xEFC60000;
        y ^ (y >> 18)
    }

    #[cold]
    fn refill(&mut self) {
        const MATRIX: [u32; 2] = [0, 0x9908B0DF];
        let mt = &mut self.mt;
        for k in 0..N - M {
            let y = (mt[k] & 0x80000000) | (mt[k + 1] & 0x7FFFFFFF);
            mt[k] = mt[k + M] ^ (y >> 1) ^ MATRIX[(y & 1) as usize];
        }
        for k in N - M..N - 1 {
            let y = (mt[k] & 0x80000000) | (mt[k + 1] & 0x7FFFFFFF);
            mt[k] = mt[k + M - N] ^ (y >> 1) ^ MATRIX[(y & 1) as usize];
        }
        let y = (mt[N - 1] & 0x80000000) | (mt[0] & 0x7FFFFFFF);
        mt[N - 1] = mt[M - 1] ^ (y >> 1) ^ MATRIX[(y & 1) as usize];
        self.index = 0;
    }

    pub fn random(&mut self) -> f64 {
        let a = (self.word() >> 5) as f64;
        let b = (self.word() >> 6) as f64;
        (a * 67108864.0 + b) * (1.0 / 9007199254740992.0)
    }

    /// `k` random bits, at most 63, as an i64: what is done with them goes on
    /// signed.
    #[inline]
    pub fn getrandbits(&mut self, k: u32) -> i64 {
        debug_assert!(k <= 63);
        self.getrandbits_u64(k) as i64
    }

    #[inline]
    pub fn getrandbits_u64(&mut self, k: u32) -> u64 {
        if k == 0 {
            0
        } else if k <= 32 {
            (self.word() >> (32 - k)) as u64
        } else {
            let lo = self.word() as u64;
            let hi = (self.word() >> (64 - k)) as u64;
            hi << 32 | lo
        }
    }

    pub fn getrandbits_u128(&mut self, k: u32) -> u128 {
        let mut out = 0u128;
        let mut at = 0;
        while at < k {
            let left = k - at;
            let w = self.word();
            let w = if left < 32 { w >> (32 - left) } else { w };
            out |= (w as u128) << at;
            at += 32;
        }
        out
    }

    /// `n` bytes: whole words, low first, the last one's top bytes.
    pub fn randbytes(&mut self, n: usize) -> Vec<u8> {
        let mut out = Vec::with_capacity(n);
        self.randbytes_into(n, &mut out);
        out
    }

    pub fn randbytes_into(&mut self, n: usize, out: &mut Vec<u8>) {
        out.reserve(n);
        let mut left = n;
        while left >= 4 {
            out.extend_from_slice(&self.word().to_le_bytes());
            left -= 4;
        }
        if left > 0 {
            let w = self.word() >> (32 - 8 * left as u32);
            out.extend_from_slice(&w.to_le_bytes()[..left]);
        }
    }

    /// A value below `n`, by rejection from n's bit length: n a power of two takes
    /// a bit more than it needs, and half of the draws are thrown away.
    #[inline]
    pub fn randbelow(&mut self, n: u64) -> u64 {
        let k = 64 - n.leading_zeros();
        let mut r = self.getrandbits_u64(k);
        while r >= n {
            r = self.getrandbits_u64(k);
        }
        r
    }

    pub fn randbelow_u128(&mut self, n: u128) -> u128 {
        if n <= u64::MAX as u128 {
            return self.randbelow(n as u64) as u128;
        }
        let k = 128 - n.leading_zeros();
        let mut r = self.getrandbits_u128(k);
        while r >= n {
            r = self.getrandbits_u128(k);
        }
        r
    }

    /// A value in 0..stop.
    pub fn randrange_to(&mut self, stop: i64) -> i64 {
        assert!(stop > 0, "empty range for randrange()");
        self.randbelow(stop as u64) as i64
    }

    /// A value in start..stop.
    #[inline]
    pub fn randrange(&mut self, start: i64, stop: i64) -> i64 {
        let width = stop as i128 - start as i128;
        assert!(width > 0, "empty range in randrange({start}, {stop})");
        (start as i128 + self.randbelow_u128(width as u128) as i128) as i64
    }

    /// A value of start, start + step and so on, before stop.
    pub fn randrange_step(&mut self, start: i64, stop: i64, step: i64) -> i64 {
        let width = stop as i128 - start as i128;
        let step = step as i128;
        assert!(step != 0, "zero step for randrange()");
        let top = if step > 0 { width + step - 1 } else { width + step + 1 };
        // Floor division.
        let n = top / step - ((top % step != 0 && (top < 0) != (step < 0)) as i128);
        assert!(n > 0, "empty range in randrange({start}, {stop}, {step})");
        (start as i128 + step * self.randbelow_u128(n as u128) as i128) as i64
    }

    /// A value in a..=b.
    #[inline]
    pub fn randint(&mut self, a: i64, b: i64) -> i64 {
        let width = b as i128 - a as i128 + 1;
        assert!(width > 0, "empty range in randint({a}, {b})");
        (a as i128 + self.randbelow_u128(width as u128) as i128) as i64
    }

    #[inline]
    pub fn choice<T: Copy>(&mut self, seq: &[T]) -> T {
        assert!(!seq.is_empty(), "Cannot choose from an empty sequence");
        seq[self.randbelow(seq.len() as u64) as usize]
    }

    /// `choice`, for what is not `Copy`.
    pub fn choice_ref<'a, T>(&mut self, seq: &'a [T]) -> &'a T {
        assert!(!seq.is_empty(), "Cannot choose from an empty sequence");
        &seq[self.randbelow(seq.len() as u64) as usize]
    }

    /// `k` items of `population`, with replacement: one float each.
    pub fn choices<T: Copy>(&mut self, population: &[T], k: usize) -> Vec<T> {
        let n = population.len() as f64;
        (0..k).map(|_| population[(self.random() * n).floor() as usize]).collect()
    }

    /// `k` items of `population` by weight, given the weights' running totals,
    /// which each draw is compared with.
    pub fn choices_cum<T: Copy>(&mut self, population: &[T], cum_weights: &[f64], k: usize) -> Vec<T> {
        assert_eq!(population.len(), cum_weights.len(), "The number of weights does not match the population");
        let total = cum_weights[cum_weights.len() - 1];
        assert!(total > 0.0, "Total of weights must be greater than zero");
        assert!(total.is_finite(), "Total of weights must be finite");
        let hi = population.len() - 1;
        (0..k)
            .map(|_| {
                let x = self.random() * total;
                population[cum_weights[..hi].partition_point(|c| *c <= x)]
            })
            .collect()
    }

    pub fn choices_weighted<T: Copy>(&mut self, population: &[T], weights: &[f64], k: usize) -> Vec<T> {
        let mut sum = 0.0;
        let cum: Vec<f64> = weights
            .iter()
            .map(|w| {
                sum += w;
                sum
            })
            .collect();
        self.choices_cum(population, &cum, k)
    }

    /// The positions of a sample of `k`, without repeats, from a population of n.
    pub fn sample_indices(&mut self, n: usize, k: usize) -> Vec<usize> {
        assert!(k <= n, "Sample larger than population or is negative");
        let mut setsize = 21usize;
        if k > 5 {
            // 4 ** ceil(log(k * 3, 4)). k * 3 is never a power of 4, so the
            // float's rounding cannot change the ceiling.
            let mut power = 1usize;
            while power < k * 3 {
                power *= 4;
            }
            setsize += power;
        }
        let mut out = Vec::with_capacity(k);
        if n <= setsize {
            let mut pool: Vec<usize> = (0..n).collect();
            for i in 0..k {
                let j = self.randbelow((n - i) as u64) as usize;
                out.push(pool[j]);
                pool[j] = pool[n - i - 1];
            }
        } else {
            let mut selected = std::collections::HashSet::with_capacity(k);
            for _ in 0..k {
                let mut j = self.randbelow(n as u64) as usize;
                while !selected.insert(j) {
                    j = self.randbelow(n as u64) as usize;
                }
                out.push(j);
            }
        }
        out
    }

    pub fn sample<T: Clone>(&mut self, population: &[T], k: usize) -> Vec<T> {
        self.sample_indices(population.len(), k).into_iter().map(|j| population[j].clone()).collect()
    }

    pub fn shuffle<T>(&mut self, x: &mut [T]) {
        for i in (1..x.len()).rev() {
            let j = self.randbelow(i as u64 + 1) as usize;
            x.swap(i, j);
        }
    }

    #[inline]
    pub fn uniform(&mut self, a: f64, b: f64) -> f64 {
        a + (b - a) * self.random()
    }
}

/// The 32-bit words, low first, of the big-endian integer `bytes` holds,
/// without the leading zeros' words.
fn big_endian_words(bytes: &[u8]) -> Vec<u32> {
    let mut key = Vec::with_capacity(bytes.len() / 4 + 1);
    for chunk in bytes.rchunks(4) {
        key.push(chunk.iter().fold(0u32, |v, b| v << 8 | *b as u32));
    }
    while key.len() > 1 && key[key.len() - 1] == 0 {
        key.pop();
    }
    key
}
