//! What the rest of the crate shares: its error, a map that keeps its first
//! insertion's order, and the formatting of its messages and reports.

use std::fmt;
use std::hash::Hash;

pub type FxMap<K, V> = rustc_hash::FxHashMap<K, V>;
pub type FxSet<K> = rustc_hash::FxHashSet<K>;

/// A diagnostic of the recompiler, whose text is the message the user sees.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RecompileError(pub String);

impl fmt::Display for RecompileError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for RecompileError {}

pub type Res<T> = Result<T, RecompileError>;

#[macro_export]
macro_rules! bail {
    ($($t:tt)*) => { return Err($crate::util::RecompileError(format!($($t)*))) };
}

/// A map in the order of first insertion: reinserting keeps a key's place.
#[derive(Clone, Debug)]
pub struct OrdMap<K, V> {
    items: Vec<(K, V)>,
    index: FxMap<K, usize>,
}

impl<K, V> Default for OrdMap<K, V> {
    fn default() -> Self {
        OrdMap {
            items: Vec::new(),
            index: FxMap::default(),
        }
    }
}

impl<K: Hash + Eq + Clone, V> OrdMap<K, V> {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn len(&self) -> usize {
        self.items.len()
    }

    pub fn is_empty(&self) -> bool {
        self.items.is_empty()
    }

    pub fn get(&self, k: &K) -> Option<&V> {
        self.index.get(k).map(|&n| &self.items[n].1)
    }

    pub fn get_mut(&mut self, k: &K) -> Option<&mut V> {
        self.index.get(k).map(|&n| &mut self.items[n].1)
    }

    pub fn contains_key(&self, k: &K) -> bool {
        self.index.contains_key(k)
    }

    pub fn insert(&mut self, k: K, v: V) {
        match self.index.get(&k) {
            Some(&n) => self.items[n].1 = v,
            None => {
                self.index.insert(k.clone(), self.items.len());
                self.items.push((k, v));
            }
        }
    }

    pub fn entry_or(&mut self, k: K, make: impl FnOnce() -> V) -> &mut V {
        let n = match self.index.get(&k) {
            Some(&n) => n,
            None => {
                let n = self.items.len();
                self.index.insert(k.clone(), n);
                self.items.push((k, make()));
                n
            }
        };
        &mut self.items[n].1
    }

    pub fn iter(&self) -> impl Iterator<Item = (&K, &V)> {
        self.items.iter().map(|(k, v)| (k, v))
    }

    pub fn keys(&self) -> impl Iterator<Item = &K> {
        self.items.iter().map(|(k, _)| k)
    }

    pub fn values(&self) -> impl Iterator<Item = &V> {
        self.items.iter().map(|(_, v)| v)
    }
}

impl<K: Hash + Eq + Clone, V> FromIterator<(K, V)> for OrdMap<K, V> {
    fn from_iter<I: IntoIterator<Item = (K, V)>>(it: I) -> Self {
        let mut m = OrdMap::new();
        for (k, v) in it {
            m.insert(k, v);
        }
        m
    }
}

/// `n` with a comma between each three digits.
pub fn commas(n: i64) -> String {
    let digits = n.unsigned_abs().to_string();
    let mut out = String::with_capacity(digits.len() + digits.len() / 3 + 1);
    if n < 0 {
        out.push('-');
    }
    for (k, c) in digits.chars().enumerate() {
        if k > 0 && (digits.len() - k).is_multiple_of(3) {
            out.push(',');
        }
        out.push(c);
    }
    out
}

/// `n` with its sign, + too.
pub fn signed(n: i64) -> String {
    format!("{n:+}")
}

/// The order an open-addressing hash set of integers iterates in, given the order
/// they were added. It is kept because it fixes the order functions are discovered
/// in, and so the generated code: discovery's scan builds the functions a new one
/// calls in this order, and which become entries depends on what was built before
/// them.
pub fn open_addressing_order(items: &[u32]) -> Vec<u32> {
    const LINEAR_PROBES: usize = 9;
    const PERTURB_SHIFT: usize = 5;
    // The table has 0 as its empty slot: code addresses are not 0.
    fn insert_clean(table: &mut [u32], key: u32) {
        let mask = table.len() - 1;
        let mut perturb = key as usize;
        let mut i = key as usize & mask;
        loop {
            if table[i] == 0 {
                table[i] = key;
                return;
            }
            if i + LINEAR_PROBES <= mask {
                for j in 1..=LINEAR_PROBES {
                    if table[i + j] == 0 {
                        table[i + j] = key;
                        return;
                    }
                }
            }
            perturb >>= PERTURB_SHIFT;
            i = (i * 5 + 1 + perturb) & mask;
        }
    }
    let mut table = vec![0u32; 8];
    let mut used = 0usize;
    for &key in items {
        let mask = table.len() - 1;
        let mut perturb = key as usize;
        let mut i = key as usize & mask;
        'find: loop {
            let probes = if i + LINEAR_PROBES <= mask {
                LINEAR_PROBES
            } else {
                0
            };
            for j in 0..=probes {
                let slot = table[i + j];
                if slot == key {
                    break 'find;
                }
                if slot == 0 {
                    table[i + j] = key;
                    used += 1;
                    if used * 5 >= mask * 3 {
                        let target = if used > 50000 { used * 2 } else { used * 4 };
                        let mut size = 8;
                        while size <= target {
                            size <<= 1;
                        }
                        let mut grown = vec![0u32; size];
                        for &k in table.iter().filter(|k| **k != 0) {
                            insert_clean(&mut grown, k);
                        }
                        table = grown;
                    }
                    break 'find;
                }
            }
            perturb >>= PERTURB_SHIFT;
            i = (i * 5 + 1 + perturb) & mask;
        }
    }
    table.into_iter().filter(|k| *k != 0).collect()
}

/// The root of the checkout this binary was built from; `CIV3R_RECOMP_ROOT` names another.
pub fn repo_root() -> std::path::PathBuf {
    if let Some(r) = std::env::var_os("CIV3R_RECOMP_ROOT") {
        return r.into();
    }
    std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../../..")
        .components()
        .fold(std::path::PathBuf::new(), |mut p, c| {
            if matches!(c, std::path::Component::ParentDir) {
                p.pop();
            } else {
                p.push(c);
            }
            p
        })
}

/// tools/tester/data, the recompiler's data files.
pub fn data_dir() -> std::path::PathBuf {
    repo_root().join("tools").join("tester").join("data")
}

/// A path as the messages print it.
pub fn path_str(p: &std::path::Path) -> String {
    p.to_string_lossy().into_owned()
}

/// An I/O error with its number and path, which the reports' commands print as their error.
pub fn os_error(e: &std::io::Error, path: &str) -> RecompileError {
    let text = e.to_string();
    let text = text.split(" (os error").next().unwrap_or(&text);
    match e.raw_os_error() {
        Some(n) => RecompileError(format!("[Errno {n}] {text}: '{path}'")),
        None => RecompileError(format!("{text}: '{path}'")),
    }
}

pub fn read_file(path: &str) -> Res<Vec<u8>> {
    std::fs::read(path).map_err(|e| os_error(&e, path))
}

pub fn read_text(path: &str) -> Res<String> {
    std::fs::read_to_string(path).map_err(|e| os_error(&e, path))
}

/// The last part of a path, after the last `/` or the host's separator.
pub fn basename(path: &str) -> &str {
    path.rsplit(['/', std::path::MAIN_SEPARATOR])
        .next()
        .unwrap_or(path)
}

/// The last part of a path without its extension; a name's leading dots start none.
pub fn stem(path: &str) -> &str {
    let b = basename(path);
    match b.rfind('.') {
        Some(k) if b[..k].chars().any(|c| c != '.') => &b[..k],
        _ => b,
    }
}

/// The words of `text` in lines of at most `width` bytes, each starting with
/// `indent`; a longer word has a line of its own.
pub fn wrap(text: &str, width: usize, indent: &str) -> Vec<String> {
    let mut lines = Vec::new();
    let mut line = String::new();
    for word in text.split(' ').filter(|w| !w.is_empty()) {
        if !line.is_empty() && line.len() + 1 + word.len() > width {
            lines.push(std::mem::take(&mut line));
        }
        if line.is_empty() {
            line.push_str(indent);
        } else {
            line.push(' ');
        }
        line.push_str(word);
    }
    if !line.is_empty() {
        lines.push(line);
    }
    lines
}

/// Whether `name` matches a shell pattern (`*`, `?`, `[a-c]`, `[!a]`), case included.
pub fn fnmatch(name: &str, pattern: &str) -> bool {
    fn set(p: &[char], c: char) -> Option<(bool, usize)> {
        let mut k = 1;
        let negate = p.get(k) == Some(&'!');
        if negate {
            k += 1;
        }
        let first = k;
        let mut hit = false;
        loop {
            let a = *p.get(k)?;
            if a == ']' && k > first {
                return Some((hit != negate, k + 1));
            }
            if p.get(k + 1) == Some(&'-') && p.get(k + 2).is_some_and(|b| *b != ']') {
                if a <= c && c <= p[k + 2] {
                    hit = true;
                }
                k += 3;
            } else {
                if a == c {
                    hit = true;
                }
                k += 1;
            }
        }
    }
    fn go(n: &[char], p: &[char]) -> bool {
        match p.first() {
            None => n.is_empty(),
            Some('*') => (0..=n.len()).any(|k| go(&n[k..], &p[1..])),
            Some('?') => !n.is_empty() && go(&n[1..], &p[1..]),
            Some('[') => match n.first().map(|c| set(p, *c)) {
                Some(Some((hit, used))) => hit && go(&n[1..], &p[used..]),
                // No closing bracket: an ordinary character.
                Some(None) => n[0] == '[' && go(&n[1..], &p[1..]),
                None => false,
            },
            Some(c) => n.first() == Some(c) && go(&n[1..], &p[1..]),
        }
    }
    let n: Vec<char> = name.chars().collect();
    let p: Vec<char> = pattern.chars().collect();
    go(&n, &p)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn number_formats() {
        assert_eq!(commas(0), "0");
        assert_eq!(commas(1234567), "1,234,567");
        assert_eq!(commas(-1234), "-1,234");
        assert_eq!(signed(4), "+4");
        assert_eq!(signed(-4), "-4");
    }

    #[test]
    fn wildcard_matching() {
        assert!(fnmatch("f_a", "f_a*"));
        assert!(fnmatch("city_x", "city_?"));
        assert!(!fnmatch("g_a", "f_*"));
        assert!(fnmatch("ab", "[a-c]b"));
        assert!(!fnmatch("ab", "[!a]b"));
    }

    #[test]
    fn stems() {
        assert_eq!(stem("/a/b/load-x.tsv"), "load-x");
        assert_eq!(stem("noext"), "noext");
        assert_eq!(basename("a/b.exe"), "b.exe");
    }

    #[test]
    fn small_set_orders() {
        // These orders fix the generated code: a change here changes the order of discovery.
        assert_eq!(open_addressing_order(&[3, 1, 2]), [1, 2, 3]);
        assert_eq!(open_addressing_order(&[9, 1]), [9, 1]);
        assert_eq!(open_addressing_order(&[1, 9, 1]), [1, 9]);
        assert_eq!(
            open_addressing_order(&[0x67ed9f, 0x506936, 0x57023e, 0x61fc2c, 0x41eb38, 0x5ddcc2]),
            &[0x5ddcc2, 0x61fc2c, 0x506936, 0x41eb38, 0x57023e, 0x67ed9f]
        );
        assert_eq!(
            open_addressing_order(&[
                0x50007a, 0x436190, 0x4a19da, 0x474ec4, 0x57db76, 0x5e153a, 0x4fd7d9, 0x586e56,
                0x62dcfa, 0x4696bf, 0x64cb73, 0x500508, 0x40e6dc, 0x4deee6, 0x5a2f25, 0x51f30a,
                0x4bb720, 0x58fc8a, 0x4a46f4, 0x44aa87
            ]),
            &[
                0x44aa87, 0x500508, 0x51f30a, 0x58fc8a, 0x436190, 0x4bb720, 0x5a2f25, 0x5e153a,
                0x4696bf, 0x474ec4, 0x62dcfa, 0x586e56, 0x4fd7d9, 0x4a19da, 0x40e6dc, 0x4deee6,
                0x64cb73, 0x4a46f4, 0x57db76, 0x50007a
            ]
        );
        assert_eq!(
            open_addressing_order(&[
                0x48f190, 0x679c1a, 0x679457, 0x5c8830, 0x482bd7, 0x4886a2, 0x402d14, 0x40670c,
                0x4d77bb, 0x4dda71, 0x4aad64, 0x4ab7ae, 0x5293f9, 0x5422dd, 0x4cca9a, 0x6292a3,
                0x4d2b1b, 0x4bb075, 0x4ca9aa, 0x5896bb, 0x532f5b, 0x417168, 0x572dbc, 0x5a9dd4,
                0x4aaf06, 0x49632e, 0x50f24b, 0x443b3f, 0x554d1a, 0x535977, 0x66a95a, 0x659356,
                0x40476d, 0x663484, 0x55b01a, 0x4449b6, 0x53e659, 0x56ce13, 0x53a68e, 0x5ed487,
                0x5445f4, 0x4be353, 0x5edc48, 0x5e4e11, 0x4b558d, 0x43b5e7, 0x507548, 0x4186a1,
                0x56f3a3, 0x59eff4, 0x413804, 0x6333e5, 0x5ade10, 0x577f91, 0x58265e, 0x651673,
                0x40a4bd, 0x5d0b0a, 0x430d93, 0x4ba42f, 0x67faea, 0x4ca3cf, 0x47ae08, 0x4fcfe2,
                0x5da4c5, 0x561a5a, 0x60dcbc, 0x56c4ee, 0x61a4b6, 0x501ea5
            ]),
            &[
                0x663484, 0x413804, 0x4aaf06, 0x5ed487, 0x47ae08, 0x5d0b0a, 0x40670c, 0x4b558d,
                0x53a68e, 0x48f190, 0x5e4e11, 0x5ade10, 0x56ce13, 0x402d14, 0x577f91, 0x430d93,
                0x4cca9a, 0x4d2b1b, 0x679c1a, 0x554d1a, 0x55b01a, 0x4186a1, 0x4886a2, 0x6292a3,
                0x56f3a3, 0x501ea5, 0x4ca9aa, 0x4ab7ae, 0x49632e, 0x5c8830, 0x4ba42f, 0x4449b6,
                0x61a4b6, 0x4d77bb, 0x5896bb, 0x572dbc, 0x40a4bd, 0x443b3f, 0x60dcbc, 0x5da4c5,
                0x5edc48, 0x507548, 0x50f24b, 0x4ca3cf, 0x4be353, 0x5a9dd4, 0x659356, 0x679457,
                0x482bd7, 0x53e659, 0x66a95a, 0x532f5b, 0x561a5a, 0x5422dd, 0x58265e, 0x4fcfe2,
                0x4aad64, 0x6333e5, 0x43b5e7, 0x417168, 0x67faea, 0x40476d, 0x56c4ee, 0x4dda71,
                0x651673, 0x5445f4, 0x4bb075, 0x59eff4, 0x535977, 0x5293f9
            ]
        );
    }
}
