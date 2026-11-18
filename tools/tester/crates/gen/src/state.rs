//! A state: what a test's run starts from. Writes are flat, so that making a
//! state allocates nothing once its buffers have grown, and the driver takes
//! it as it is. `encode` writes it as a spec file's records, its wire format.

use std::collections::HashMap;
use std::hash::{BuildHasherDefault, Hasher};
use std::sync::Arc;

pub const M32: i64 = 0xFFFFFFFF;

/// (cw, sw, tag, 8 x double bits in physical order).
#[derive(Clone, Copy, Default)]
pub struct X87 {
    pub cw: i64,
    pub sw: i64,
    pub tag: i64,
    pub regs: [u64; 8],
}

#[derive(Clone, Copy)]
struct Write {
    at: u32,
    len: u32,
    // Offset in `bytes`, or the index in `shared`.
    loc: u32,
    is_shared: bool,
}

/// The name of a generator's mark of tools/tester/data/reached.toml (`placed:<name>`),
/// which gives the reason and the evidence of a value the game reaches.
#[derive(Clone, Copy, Debug)]
pub struct Placed(pub &'static str);

/// Where `State::mark_reached` says a value is: an address or an input's name.
#[derive(Clone)]
pub enum Where {
    Address(i64),
    Name(String),
}

#[derive(Default)]
struct PageIndex {
    // Page -> the newest node of its chain, in the order of the writes.
    heads: HashMap<u32, u32, BuildHasherDefault<PageHash>>,
    // (write, the page's previous node, or NO_NODE).
    nodes: Vec<(u32, u32)>,
    indexed: usize,
}

const NO_NODE: u32 = u32::MAX;

#[derive(Default)]
pub struct PageHash(u64);

impl Hasher for PageHash {
    fn finish(&self) -> u64 {
        self.0
    }
    fn write(&mut self, _: &[u8]) {
        unreachable!("pages hash as u32");
    }
    fn write_u32(&mut self, v: u32) {
        self.0 = (v as u64).wrapping_mul(0x9E3779B97F4A7C15);
    }
}

/// Input too large for the wire, which names it by its path.
pub struct FileInput {
    pub at: u32,
    pub path: String,
    /// The file's bytes where the generator holds them, so that a driver in this process
    /// needs no file at the path; None: it reads the path.
    pub bytes: Option<Arc<[u8]>>,
}

#[derive(Default)]
pub struct State {
    pub seed: u64,
    pub regs: [i64; 8],
    pub eflags: i64,
    pub x87: Option<X87>,
    /// Written before `writes`.
    pub files: Vec<FileInput>,
    /// (address, size): after `files`, before `writes`.
    pub zeros: Vec<(u32, i64)>,
    /// (where, size, why): the values that reached.toml's marks pass.
    pub reached: Vec<(Where, i64, &'static str)>,
    /// (input, why, edge): what ranges::check found outside the real games' values.
    pub ranges: Vec<(String, String, bool)>,
    /// (lo, hi) or (lo, hi, the record's start): place_strided's partial records.
    pub parts: Vec<Vec<i64>>,
    pub typed_parts: Vec<((String, i64), Vec<(i64, i64)>)>,
    /// (kind, address): objects a world names for the invariants' checks.
    pub objects: Vec<(&'static str, i64)>,
    writes: Vec<Write>,
    bytes: Vec<u8>,
    shared: Vec<Arc<[u8]>>,
    index: PageIndex,
}

impl State {
    /// The x87 registers the lifted code starts from: the state's, or none in use.
    pub fn x87_or_empty(&self) -> X87 {
        self.x87.unwrap_or(X87 { cw: 0x27F, sw: 0, tag: 0xFFFF, regs: [0; 8] })
    }

    /// For the next state of a test: keeps the buffers' memory.
    pub fn reset(&mut self) {
        self.x87 = None;
        self.files.clear();
        self.zeros.clear();
        self.reached.clear();
        self.ranges.clear();
        self.parts.clear();
        self.typed_parts.clear();
        self.objects.clear();
        self.writes.clear();
        self.bytes.clear();
        self.shared.clear();
        if self.index.indexed != 0 {
            self.index.heads.clear();
            self.index.nodes.clear();
            self.index.indexed = 0;
        }
    }

    /// A value of the state is an edge case the game reaches, which the mark
    /// `placed:<name>` of tools/tester/data/reached.toml gives with its evidence:
    /// `size` bytes at an address, or an input by its name in the record (eax,
    /// s<n> for the n-th stack dword, g:<global>).
    pub fn mark_reached(&mut self, at: Where, mark: Placed, size: i64) {
        self.reached.push((at, size, civ3_recomp::reached::placed(mark.0)));
    }

    /// An input that one of reached.toml's marks of inputs passes (gen-core's
    /// reached.rs, which make_args applies), for its why.
    pub fn mark_input(&mut self, input: String, why: &'static str) {
        self.reached.push((Where::Name(input), 4, why));
    }

    #[inline]
    pub fn write(&mut self, addr: i64, data: &[u8]) {
        self.reserve(addr, data.len()).copy_from_slice(data);
    }

    /// Room for a write of `n` bytes, for the caller to fill: no temporary
    /// buffer for what is packed in place.
    #[inline]
    pub fn reserve(&mut self, addr: i64, n: usize) -> &mut [u8] {
        let loc = self.bytes.len();
        self.writes.push(Write { at: (addr & M32) as u32, len: n as u32, loc: loc as u32, is_shared: false });
        self.bytes.resize(loc + n, 0);
        &mut self.bytes[loc..]
    }

    /// `v`'s low n bytes, little-endian, at `addr`.
    #[inline]
    pub fn write_le(&mut self, addr: i64, v: i64, n: usize) {
        let b = v.to_le_bytes();
        self.write(addr, &b[..n]);
    }

    #[inline]
    pub fn write32(&mut self, addr: i64, value: i64) {
        self.write_le(addr, value & M32, 4);
    }

    /// A large immutable buffer without its copy (a file's bytes, an image's).
    pub fn write_shared(&mut self, addr: i64, data: Arc<[u8]>) {
        let loc = self.shared.len() as u32;
        self.writes.push(Write { at: (addr & M32) as u32, len: data.len() as u32, loc, is_shared: true });
        self.shared.push(data);
    }

    /// Writes a Sparse: each run of the bytes it sets.
    pub fn write_sparse(&mut self, addr: i64, data: &Sparse) {
        for (off, run) in data.runs() {
            self.write(addr + off as i64, run);
        }
    }

    pub fn write_file(&mut self, addr: i64, path: &str) {
        assert!(!path.chars().any(char::is_whitespace), "the driver cannot read a path with white space: {path:?}");
        self.files.push(FileInput { at: (addr & M32) as u32, path: path.to_owned(), bytes: None });
    }

    /// `write_file` of bytes the generator holds: the wire has the same record.
    pub fn write_file_shared(&mut self, addr: i64, path: &str, bytes: Arc<[u8]>) {
        self.write_file(addr, path);
        self.files.last_mut().unwrap().bytes = Some(bytes);
    }

    pub fn write_zeros(&mut self, addr: i64, size: i64) {
        self.zeros.push(((addr & M32) as u32, size));
    }

    pub fn writes_len(&self) -> usize {
        self.writes.len()
    }

    /// The state's writes in their order.
    pub fn writes(&self) -> impl Iterator<Item = (u32, &[u8])> {
        self.writes.iter().map(|w| (w.at, self.bytes_of(w)))
    }

    /// How many writes the state has.
    #[inline]
    pub fn write_count(&self) -> usize {
        self.writes.len()
    }

    /// The `k`-th write's length.
    #[inline]
    pub fn write_len(&self, k: usize) -> usize {
        let w = &self.writes[k];
        if w.is_shared { self.shared[w.loc as usize].len() } else { w.len as usize }
    }

    /// The `k`-th write: (address, bytes).
    #[inline]
    pub fn write_at(&self, k: usize) -> (u32, &[u8]) {
        let w = &self.writes[k];
        (w.at, self.bytes_of(w))
    }

    #[inline]
    fn bytes_of(&self, w: &Write) -> &[u8] {
        if w.is_shared {
            &self.shared[w.loc as usize]
        } else {
            &self.bytes[w.loc as usize..(w.loc + w.len) as usize]
        }
    }

    fn refresh_index(&mut self) {
        while self.index.indexed < self.writes.len() {
            let k = self.index.indexed;
            let w = self.writes[k];
            if w.len != 0 {
                for page in (w.at >> 12)..=((w.at as u64 + w.len as u64 - 1) >> 12) as u32 {
                    let node = self.index.nodes.len() as u32;
                    let head = self.index.heads.entry(page).or_insert(NO_NODE);
                    self.index.nodes.push((k as u32, *head));
                    *head = node;
                }
            }
            self.index.indexed += 1;
        }
    }

    fn find(&mut self, addr: i64, size: usize) -> Option<(usize, usize)> {
        let (addr, end) = (addr, addr + size as i64);
        if size == 0 {
            return self.writes.iter().enumerate().rev().find_map(|(k, w)| {
                (w.at as i64 <= addr && addr <= w.at as i64 + w.len as i64).then(|| (k, (addr - w.at as i64) as usize))
            });
        }
        self.refresh_index();
        let mut node = *self.index.heads.get(&((addr >> 12) as u32))?;
        while node != NO_NODE {
            let (k, prev) = self.index.nodes[node as usize];
            let w = self.writes[k as usize];
            if w.at as i64 <= addr && end <= w.at as i64 + w.len as i64 {
                return Some((k as usize, (addr - w.at as i64) as usize));
            }
            node = prev;
        }
        None
    }

    /// The latest write containing the whole span, as generators read it;
    /// None where no write does. Partial later writes are
    /// deliberately not combined with that write.
    pub fn read_written(&mut self, addr: i64, size: usize) -> Option<&[u8]> {
        let (k, off) = self.find(addr, size)?;
        let w = self.writes[k];
        Some(&self.bytes_of(&w)[off..off + size])
    }

    /// `read_word32`/`maybe_written32`.
    pub fn read_word32(&mut self, addr: i64) -> Option<i64> {
        let b = self.read_written(addr, 4)?;
        Some(u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64)
    }

    pub fn contains_write(&mut self, addr: i64) -> bool {
        self.find(addr, 1).is_some()
    }

    pub fn starts_write(&self, addr: i64) -> bool {
        self.writes.iter().any(|w| w.at as i64 == addr)
    }

    pub fn overlaps_rows(&self, first: i64, stride: i64, count: i64, width: i64) -> bool {
        self.writes.iter().any(|w| {
            let p = ((w.at as i64 - first - width).div_euclid(stride) + 1).max(0);
            p < count && first + p * stride < w.at as i64 + w.len as i64
        })
    }

    /// The state's records in a spec file.
    pub fn encode(&self, out: &mut Vec<u8>) {
        out.push(b'S');
        out.push(b' ');
        push_hex(out, self.seed);
        for r in &self.regs {
            out.push(b' ');
            push_hex(out, *r as u64);
        }
        out.push(b' ');
        push_hex(out, self.eflags as u64);
        out.push(b'\n');
        if let Some(x) = &self.x87 {
            out.extend_from_slice(b"X ");
            push_hex(out, x.cw as u64);
            out.push(b' ');
            push_hex(out, x.sw as u64);
            out.push(b' ');
            push_hex(out, x.tag as u64);
            for v in &x.regs {
                out.push(b' ');
                push_hex(out, *v);
            }
            out.push(b'\n');
        }
        for f in &self.files {
            out.extend_from_slice(b"F ");
            push_hex(out, f.at as u64);
            out.push(b' ');
            out.extend_from_slice(f.path.as_bytes());
            out.push(b'\n');
        }
        for (a, size) in &self.zeros {
            out.extend_from_slice(b"0 ");
            push_hex(out, *a as u64);
            out.push(b' ');
            push_hex(out, *size as u64);
            out.push(b'\n');
        }
        for w in &self.writes {
            out.extend_from_slice(b"W ");
            push_hex(out, w.at as u64);
            out.push(b' ');
            push_hex(out, w.len as u64);
            out.push(b'\n');
            out.extend_from_slice(self.bytes_of(w));
        }
    }
}

#[inline]
pub fn push_hex(out: &mut Vec<u8>, v: u64) {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let n = (67 - (v | 1).leading_zeros()) / 4;
    for k in (0..n).rev() {
        out.push(DIGITS[(v >> (4 * k) & 15) as usize]);
    }
}

/// Hex in which a negative value has a sign, not two's complement.
pub fn signed_hex(v: i64) -> String {
    if v < 0 { format!("-{:x}", v.unsigned_abs()) } else { format!("{v:x}") }
}

/// An object of which a state sets some bytes: State::write_sparse writes only
/// those, and the driver fills the others. Reading a byte not set is an
/// error: a state maker cannot take a decision from what the driver gives
/// another value.
#[derive(Clone, Debug)]
pub struct Sparse {
    pub data: Vec<u8>,
    pub set: Vec<u8>,
}

impl Sparse {
    pub fn new(size: usize) -> Self {
        Sparse { data: vec![0; size], set: vec![0; size] }
    }

    pub fn len(&self) -> usize {
        self.data.len()
    }

    pub fn is_empty(&self) -> bool {
        self.data.is_empty()
    }

    #[inline]
    pub fn put(&mut self, at: usize, bytes: &[u8]) {
        self.data[at..at + bytes.len()].copy_from_slice(bytes);
        self.set[at..at + bytes.len()].fill(1);
    }

    /// One integer in n bytes, wrapped to them.
    #[inline]
    pub fn put_le(&mut self, at: usize, v: i64, n: usize) {
        self.put(at, &v.to_le_bytes()[..n]);
    }

    #[inline]
    pub fn put_u32(&mut self, at: usize, v: i64) {
        self.put_le(at, v, 4);
    }

    /// The bytes lo..hi: panics on a byte not set.
    pub fn get(&self, lo: usize, hi: usize) -> &[u8] {
        assert!(!self.set[lo..hi].contains(&0), "bytes {lo:#x}..{hi:#x} of a Sparse are not all set: the driver fills them");
        &self.data[lo..hi]
    }

    pub fn get_u32(&self, at: usize) -> i64 {
        let b = self.get(at, at + 4);
        u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64
    }

    /// The set bytes: (offset, bytes) of each run of them.
    pub fn runs(&self) -> impl Iterator<Item = (usize, &[u8])> {
        let mut at = 0;
        std::iter::from_fn(move || {
            let lo = at + self.set[at..].iter().position(|b| *b != 0)?;
            let hi = lo + self.set[lo..].iter().position(|b| *b == 0).unwrap_or(self.set.len() - lo);
            at = hi;
            Some((lo, &self.data[lo..hi]))
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn write_records_and_reads() {
        let mut st = State::default();
        st.write(0x1000, &[1, 2, 3, 4]);
        st.write32(0x1FFE, -1);
        st.write(0x1000, &[9, 9]);
        assert_eq!(st.read_written(0x1000, 2), Some(&[9, 9][..]));
        // The latest write that holds the whole span: later partial writes
        // are not combined with it.
        assert_eq!(st.read_written(0x1000, 4), Some(&[1, 2, 3, 4][..]));
        assert_eq!(st.read_word32(0x1FFE), Some(0xFFFFFFFF));
        assert_eq!(st.read_word32(0x2000), None);
        assert!(st.contains_write(0x2001));
        assert!(!st.contains_write(0x2002));
        assert!(st.starts_write(0x1FFE) && !st.starts_write(0x1FFF));
        let mut wire = Vec::new();
        st.encode(&mut wire);
        let text = b"S 0 0 0 0 0 0 0 0 0 0\nW 1000 4\n\x01\x02\x03\x04W 1ffe 4\n\xff\xff\xff\xffW 1000 2\n\x09\x09";
        assert_eq!(wire, text);
        st.reset();
        assert_eq!(st.read_word32(0x1000), None);
    }

    #[test]
    fn negative_values_on_the_wire() {
        let mut st = State::default();
        st.regs[0] = -2;
        st.seed = u64::MAX;
        let mut wire = Vec::new();
        st.encode(&mut wire);
        assert!(wire.starts_with(b"S ffffffffffffffff fffffffffffffffe 0 "));
        assert_eq!(signed_hex(-16), "-10");
    }

    #[test]
    fn sparse_runs() {
        let mut s = Sparse::new(8);
        s.put(1, &[5, 6]);
        s.put_u32(4, 0x01020304);
        let runs: Vec<(usize, &[u8])> = s.runs().collect();
        assert_eq!(runs, [(1, &[5, 6][..]), (4, &[4, 3, 2, 1][..])]);
        let mut st = State::default();
        st.write_sparse(0x10, &s);
        let writes: Vec<(u32, &[u8])> = st.writes().collect();
        assert_eq!(writes, [(0x11, &[5, 6][..]), (0x14, &[4, 3, 2, 1][..])]);
        assert_eq!(s.get(1, 3), [5, 6]);
    }

    #[test]
    #[should_panic(expected = "not all set")]
    fn sparse_refuses_unset_bytes() {
        Sparse::new(4).get(0, 1);
    }
}
