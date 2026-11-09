//! An insertion-ordered map, and floats' shortest text and scaling.

use std::collections::HashMap;
use std::hash::Hash;

/// A map that iterates in insertion order: a second insertion keeps the first's
/// place and takes the new value.
#[derive(Clone)]
pub struct OrdMap<K, V> {
    pub items: Vec<(K, V)>,
    index: HashMap<K, usize>,
}

impl<K, V> Default for OrdMap<K, V> {
    fn default() -> Self {
        OrdMap { items: Vec::new(), index: HashMap::new() }
    }
}

impl<K: Eq + Hash + Clone, V> OrdMap<K, V> {
    pub fn insert(&mut self, k: K, v: V) {
        match self.index.get(&k) {
            Some(at) => self.items[*at].1 = v,
            None => {
                self.index.insert(k.clone(), self.items.len());
                self.items.push((k, v));
            }
        }
    }

    pub fn get(&self, k: &K) -> Option<&V> {
        self.index.get(k).map(|at| &self.items[*at].1)
    }

    pub fn get_mut(&mut self, k: &K) -> Option<&mut V> {
        self.index.get(k).map(|at| &mut self.items[*at].1)
    }

    pub fn contains(&self, k: &K) -> bool {
        self.index.contains_key(k)
    }

    pub fn iter(&self) -> impl Iterator<Item = &(K, V)> {
        self.items.iter()
    }

    pub fn len(&self) -> usize {
        self.items.len()
    }

    pub fn is_empty(&self) -> bool {
        self.items.is_empty()
    }
}

/// The shortest digits that read back the same value: plain from 1e-4 to below
/// 1e16, else with an exponent of at least two digits.
pub fn float_text(v: f64) -> String {
    if v.is_nan() {
        return "nan".into();
    }
    if v.is_infinite() {
        return if v > 0.0 { "inf".into() } else { "-inf".into() };
    }
    if v == 0.0 {
        return if v.is_sign_negative() { "-0.0".into() } else { "0.0".into() };
    }
    let sci = format!("{:e}", v.abs());
    let (mantissa, exp) = sci.split_once('e').unwrap();
    let exp: i32 = exp.parse().unwrap();
    let digits: String = mantissa.chars().filter(|c| *c != '.').collect();
    let sign = if v < 0.0 { "-" } else { "" };
    if (-4..16).contains(&exp) {
        let body = if exp < 0 {
            format!("0.{}{digits}", "0".repeat((-exp - 1) as usize))
        } else if digits.len() as i32 <= exp + 1 {
            format!("{digits}{}.0", "0".repeat((exp + 1) as usize - digits.len()))
        } else {
            format!("{}.{}", &digits[..(exp + 1) as usize], &digits[(exp + 1) as usize..])
        };
        return format!("{sign}{body}");
    }
    let frac = if digits.len() > 1 { format!(".{}", &digits[1..]) } else { String::new() };
    let es = if exp < 0 { '-' } else { '+' };
    format!("{sign}{}{frac}e{es}{:02}", &digits[..1], exp.abs())
}

/// x times 2^e. Exact where the result is normal, as one multiplication by
/// a power of two is correctly rounded; a result too large panics.
pub fn ldexp(x: f64, e: i64) -> f64 {
    if x == 0.0 || !x.is_finite() {
        return x;
    }
    if (-1022..=1023).contains(&e) {
        let r = x * f64::from_bits(((e + 1023) as u64) << 52);
        assert!(r.is_finite(), "math range error");
        return r;
    }
    // Beyond one power: bring x to [1, 2), then do it in two steps of which
    // the first is exact.
    let exp = ((x.to_bits() >> 52) & 0x7FF) as i64;
    let (m, shift) = if exp == 0 {
        let scaled = x * f64::from_bits((1023 + 54u64) << 52);
        (scaled, -54)
    } else {
        (x, 0)
    };
    let exp = ((m.to_bits() >> 52) & 0x7FF) as i64 - 1023;
    let unit = f64::from_bits((m.to_bits() & !(0x7FFu64 << 52)) | (1023u64 << 52));
    let total = exp + shift + e;
    assert!(total <= 1023, "math range error");
    if total >= -1022 {
        return unit * f64::from_bits(((total + 1023) as u64) << 52);
    }
    // Subnormal or gone: an exact step, then one multiplication that rounds.
    let rest = total + 1022;
    if rest < -1022 {
        return 0.0f64.copysign(x);
    }
    (unit * f64::from_bits(((rest + 1023) as u64) << 52)) * f64::from_bits(1u64 << 52)
}

#[cfg(test)]
mod tests {
    use super::{ldexp, float_text};

    #[test]
    fn float_text_forms() {
        for (v, s) in [
            (0.0, "0.0"),
            (-0.0, "-0.0"),
            (1.5, "1.5"),
            (-3.0, "-3.0"),
            (1e300, "1e+300"),
            (-1e300, "-1e+300"),
            (5e-324, "5e-324"),
            (1e-5, "1e-05"),
            (0.0001, "0.0001"),
            (1e16, "1e+16"),
            (123456789012345680.0, "1.2345678901234568e+17"),
            (1234567890123456.0, "1234567890123456.0"),
            (0.1, "0.1"),
            (2.5, "2.5"),
        ] {
            assert_eq!(float_text(v), s);
        }
    }

    #[test]
    fn ldexp_exact() {
        assert_eq!(ldexp(1.5, 40), 1.5 * (1u64 << 40) as f64);
        assert_eq!(ldexp(1.0, -1070), f64::from_bits(1 << 4));
        assert_eq!(ldexp(1.0, -1074), f64::from_bits(1));
        assert_eq!(ldexp(1.0, 1023), f64::from_bits(2046u64 << 52));
        assert_eq!(ldexp(f64::from_bits(1), 1074), 1.0);
    }
}
