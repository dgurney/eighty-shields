//! The install's files that the dedicated tests run over: each content once, smallest
//! first, read once and held in memory. A state names its file by the path of a link
//! Python keeps in the build directory; here nothing is written there, and the driver
//! takes the bytes held (State::write_file_shared).

use civ3_gen::build::par_map;
use std::sync::Arc;

pub struct Entry {
    pub path: String,
    pub data: Arc<[u8]>,
    pub sha1: [u8; 20],
}

impl Entry {
    pub fn hex(&self) -> String {
        self.sha1.iter().map(|b| format!("{b:02x}")).collect()
    }
}

fn join(dir: &str, name: &str) -> String {
    if dir.ends_with('/') { format!("{dir}{name}") } else { format!("{dir}/{name}") }
}

/// `os.walk(root, followlinks=True)`'s files, in no order.
fn walk(dir: &str, out: &mut Vec<String>) {
    let Ok(entries) = std::fs::read_dir(dir) else { return };
    for e in entries {
        let path = join(dir, &e.unwrap().file_name().into_string().unwrap());
        if std::fs::metadata(&path).is_ok_and(|m| m.is_dir()) {
            walk(&path, out);
        } else {
            out.push(path);
        }
    }
}

/// The files of `roots` (files or directories) that `wanted` takes and `keep` keeps by
/// their bytes, each content once under its first path, by size and then path. A file gone
/// since the listing (an autosave the game has just replaced) is left out.
pub fn scan(roots: &[String], wanted: fn(&str) -> bool, keep: fn(&[u8]) -> bool) -> Vec<Entry> {
    let mut paths = Vec::new();
    for root in roots {
        let mut under = Vec::new();
        if std::path::Path::new(root).is_file() {
            under.push(root.clone());
        } else {
            walk(root, &mut under);
        }
        under.sort_unstable();
        paths.extend(under.into_iter().filter(|p| wanted(&p.to_lowercase())));
    }
    let jobs = std::thread::available_parallelism().map_or(1, |n| n.get());
    let read = par_map(paths.len(), jobs, |k| {
        let data = std::fs::read(&paths[k]).ok().filter(|d| keep(d))?;
        let sha1 = sha1(&data);
        Some((Arc::<[u8]>::from(data), sha1))
    });
    let mut seen = std::collections::HashSet::new();
    let mut out: Vec<Entry> = Vec::new();
    for (path, r) in paths.into_iter().zip(read) {
        if let Some((data, sha1)) = r {
            if seen.insert(sha1) {
                out.push(Entry { path, data, sha1 });
            }
        }
    }
    out.sort_by(|a, b| (a.data.len(), &a.path).cmp(&(b.data.len(), &b.path)));
    out
}

/// `os.path.basename`.
pub fn basename(path: &str) -> &str {
    path.rsplit('/').next().unwrap()
}

fn normal_parts(path: &str) -> Vec<&str> {
    let mut parts: Vec<&str> = Vec::new();
    for p in path.split('/') {
        match p {
            "" | "." => {}
            ".." => {
                parts.pop();
            }
            _ => parts.push(p),
        }
    }
    parts
}

/// `os.path.relpath(path)`: text.py names its tests, and seeds their states, by a path
/// relative to the current directory.
pub fn relpath(path: &str) -> String {
    let cwd = std::env::current_dir().unwrap();
    let cwd = cwd.to_str().unwrap();
    let absolute = if path.starts_with('/') { path.to_owned() } else { join(cwd, path) };
    let (start, to) = (normal_parts(cwd), normal_parts(&absolute));
    let common = start.iter().zip(&to).take_while(|(a, b)| a == b).count();
    let mut out: Vec<&str> = vec![".."; start.len() - common];
    out.extend(&to[common..]);
    if out.is_empty() { ".".to_owned() } else { out.join("/") }
}

/// SHA-1, which names the corpus's files and seeds their tests' picks. Not among the
/// workspace's crates, and these few lines don't call for one.
pub fn sha1(data: &[u8]) -> [u8; 20] {
    let mut h: [u32; 5] = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0];
    let mut block = |chunk: &[u8]| {
        let mut w = [0u32; 80];
        for (k, b) in chunk.chunks_exact(4).enumerate() {
            w[k] = u32::from_be_bytes(b.try_into().unwrap());
        }
        for k in 16..80 {
            w[k] = (w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16]).rotate_left(1);
        }
        let [mut a, mut b, mut c, mut d, mut e] = h;
        for (k, v) in w.iter().enumerate() {
            let (f, add) = match k / 20 {
                0 => ((b & c) | (!b & d), 0x5A827999),
                1 => (b ^ c ^ d, 0x6ED9EBA1),
                2 => ((b & c) | (b & d) | (c & d), 0x8F1BBCDC),
                _ => (b ^ c ^ d, 0xCA62C1D6u32),
            };
            let t = a.rotate_left(5).wrapping_add(f).wrapping_add(e).wrapping_add(add).wrapping_add(*v);
            (e, d, c, b, a) = (d, c, b.rotate_left(30), a, t);
        }
        for (x, y) in h.iter_mut().zip([a, b, c, d, e]) {
            *x = x.wrapping_add(y);
        }
    };
    let mut chunks = data.chunks_exact(64);
    for c in &mut chunks {
        block(c);
    }
    let rest = chunks.remainder();
    let mut last = [0u8; 128];
    last[..rest.len()].copy_from_slice(rest);
    last[rest.len()] = 0x80;
    let n = if rest.len() < 56 { 64 } else { 128 };
    last[n - 8..n].copy_from_slice(&(data.len() as u64 * 8).to_be_bytes());
    for c in last[..n].chunks_exact(64) {
        block(c);
    }
    let mut out = [0; 20];
    for (o, v) in out.chunks_exact_mut(4).zip(h) {
        o.copy_from_slice(&v.to_be_bytes());
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn hex(d: [u8; 20]) -> String {
        d.iter().map(|b| format!("{b:02x}")).collect()
    }

    #[test]
    fn sha1_vectors() {
        assert_eq!(hex(sha1(b"")), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
        assert_eq!(hex(sha1(b"abc")), "a9993e364706816aba3e25717850c26c9cd0d89d");
        let two_blocks = b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        assert_eq!(hex(sha1(two_blocks)), "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
    }

    #[test]
    fn relative_paths() {
        std::env::set_current_dir("/").unwrap();
        assert_eq!(relpath("/a/b"), "a/b");
        assert_eq!(relpath("a/../b"), "b");
    }
}
