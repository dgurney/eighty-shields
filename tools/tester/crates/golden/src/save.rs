//! Saved games: their bytes (the game compresses some), where two differ by
//! record, the bytes the game saves without having set them, and the game's debug
//! mode in one.
//!
//! The records are found by their FOURCCs, not by walking the file, as parts of it
//! are not records (the scenario's BIQ data, the arrays after GAME): a known FOURCC
//! with a plausible size, the same in both files, starts a record, and a difference
//! belongs to the innermost one that holds it. Memory the game saves uninitialised
//! can hold text that looks like a record (script.txt's "#CITY"), but such a FOURCC
//! rarely has the same bytes in both files.

use sha2::{Digest, Sha256};
use std::collections::BTreeMap;
use std::path::Path;

const FOURCCS: [&[u8; 4]; 27] = [
    b"BIC ", b"GAME", b"CNSL", b"WRLD", b"LEAD", b"UNIT", b"CITY", b"CLNY", b"AIBS", b"VLOC", b"RADT", b"OUTP", b"DATE",
    b"PLGI", b"TILE", b"CONT", b"CTZN", b"CTPG", b"BINF", b"BITM", b"POPD", b"IDLS", b"RPLE", b"RPLT", b"ESPN", b"CULT",
    b"PALV",
];
const MAX_SIZE: usize = 0x200000;
const MAGIC: &[u8] = b"CIV3\0\x1a";

/// A record's FOURCC, its size and the inclusive ranges of its unset bytes.
pub type Unset = (&'static [u8; 4], usize, &'static [(usize, usize)]);

/// The bytes of a record's data that come from memory the game never set, by FOURCC
/// and size (a record's parts share its FOURCC), as inclusive ranges: what the heap
/// poison changed in the golden master's and the stack audit's saves
/// (docs/re/heap.md, "The saves"). tools/tester/data/waivers.txt counts the ranges.
pub static UNSET: &[Unset] = &[
    (b"AIBS", 0x14, &[(0x11, 0x13)]),
    (b"CITY", 0x10, &[(0x09, 0x0b)]),
    (b"CITY", 0x88, &[(0x09, 0x0b), (0x34, 0x37), (0x40, 0x47), (0x49, 0x4b), (0x81, 0x83)]),
    (b"CITY", 0x94, &[(0x03, 0x17)]),
    (b"CTPG", 0x10, &[(0x09, 0x0b)]),
    (b"CTZN", 0x12c, &[(0x03, 0x107)]),
    (b"DATE", 0x54, &[(0x01, 0x3f)]),
    (b"RPLE", 0x0a, &[(0x07, 0x09)]),
    (b"TILE", 0x24, &[(0x02, 0x03), (0x1d, 0x1d)]),
    (b"TILE", 0x80, &[(0x76, 0x77)]),
    (b"UNIT", 0x1d8, &[(0x3e, 0x3f), (0x49, 0x4b), (0x55, 0x8f), (0xa0, 0x19f), (0x1ac, 0x1af), (0x1bd, 0x1bf), (0x1c9, 0x1c9), (0x1ce, 0x1cf)]),
];

/// A count the game saves that holds what the heap held until the game first sets it,
/// by FOURCC and size, the offset of the count and the values that a count descending
/// from one the game set can take; a value outside them descends from the heap's, and
/// is unset as `UNSET`'s bytes are. A new city's teleports (CITY of 8 bytes, City+0x36c
/// with the record's version after it): nothing sets it before the city's first upkeep
/// (0x004be999) but the rewrite's set-up (docs/re/departures.md, "A new city's
/// teleports"). From a set 0 (the upkeep, the set-up) a teleport makes it 1 (0x004c0ff0,
/// called at 0x005c4e50 on the path that city_can_teleport, 0x004c0f00, let through only
/// where the count was below 1, a signed test): so 0 or 1. Before that upkeep the
/// original's heap value decides whether the city can be teleported to, and a teleport
/// adds one to that value; a save made then, which a PBEM game makes of a city founded
/// in its owner's turn (the pbem session), keeps it, and the next load reads it back
/// (0x004bc39b). tools/tester/data/waivers.txt counts the entries.
pub static NEVER_SET: &[(&[u8; 4], usize, usize, &[u32])] = &[(b"CITY", 0x08, 0x00, &[0, 1])];

fn unset_of(tag: &[u8], size: usize) -> &'static [(usize, usize)] {
    UNSET.iter().find(|(t, s, _)| t.as_slice() == tag && *s == size).map_or(&[], |(_, _, r)| r)
}

// PKWARE DCL's codes, as zlib's blast.c writes them: run lengths of code lengths,
// each byte (count - 1) << 4 | length, for the lengths' 16 groups and the distances'
// 64 high bits; and the groups' base lengths and extra bits.
const LENGTH_CODES: [u8; 6] = [2, 35, 36, 53, 38, 23];
const DISTANCE_CODES: [u8; 7] = [2, 20, 53, 230, 247, 151, 248];
const LENGTH_BASE: [u32; 16] = [3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264];
const LENGTH_EXTRA: [u32; 16] = [0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8];

struct Huffman {
    count: [u32; 14],
    symbols: Vec<u32>,
}

fn huffman(runs: &[u8]) -> Huffman {
    let lengths: Vec<u8> = runs.iter().flat_map(|b| std::iter::repeat_n(b & 15, usize::from(b >> 4) + 1)).collect();
    let mut count = [0; 14];
    for n in &lengths {
        count[usize::from(*n)] += 1;
    }
    let mut symbols = Vec::new();
    for n in 1..14 {
        symbols.extend(lengths.iter().enumerate().filter(|(_, m)| **m == n).map(|(s, _)| s as u32));
    }
    Huffman { count, symbols }
}

struct Bits<'a> {
    data: &'a [u8],
    pos: usize,
    buf: u32,
    n: u32,
}

impl Bits<'_> {
    fn take(&mut self, n: u32) -> Result<u32, &'static str> {
        while self.n < n {
            let Some(b) = self.data.get(self.pos) else { return Err("the stream ends early") };
            self.buf |= u32::from(*b) << self.n;
            self.pos += 1;
            self.n += 8;
        }
        let v = self.buf & ((1 << n) - 1);
        self.buf >>= n;
        self.n -= n;
        Ok(v)
    }

    fn decode(&mut self, code: &Huffman) -> Result<u32, &'static str> {
        let (mut v, mut first, mut index) = (0, 0, 0);
        for n in 1..14 {
            v |= self.take(1)? ^ 1; // the codes' bits are inverted
            if v < first + code.count[n] {
                return Ok(code.symbols[(index + v - first) as usize]);
            }
            index += code.count[n];
            first = (first + code.count[n]) << 1;
            v <<= 1;
        }
        Err("a code that is none")
    }
}

/// A binary-mode DCL stream's bytes.
pub fn explode(data: &[u8]) -> Result<Vec<u8>, &'static str> {
    if data.len() < 2 || data[0] != 0 || !(4..=6).contains(&data[1]) {
        return Err("not a binary-mode DCL stream");
    }
    let dict_bits = u32::from(data[1]);
    let mut bits = Bits { data, pos: 2, buf: 0, n: 0 };
    let mut out = Vec::new();
    let (lengths, distances) = (huffman(&LENGTH_CODES), huffman(&DISTANCE_CODES));
    loop {
        if bits.take(1)? == 0 {
            out.push(bits.take(8)? as u8);
            continue;
        }
        let group = bits.decode(&lengths)? as usize;
        let length = LENGTH_BASE[group] + bits.take(LENGTH_EXTRA[group])?;
        if length == 519 {
            return Ok(out);
        }
        let low = if length == 2 { 2 } else { dict_bits };
        let dist = ((bits.decode(&distances)? << low) + bits.take(low)? + 1) as usize;
        if dist > out.len() {
            return Err("a distance before the start");
        }
        // An overlapping backreference repeats its initial period.
        let start = out.len() - dist;
        for k in 0..length as usize {
            out.push(out[start + k]);
        }
    }
}

/// An uncompressed saved game's bytes, exploded if the game compressed it, or an
/// error saying what it is not.
pub fn load(path: &Path) -> Result<Vec<u8>, String> {
    let data = std::fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let data = if data.starts_with(MAGIC) { data } else { explode(&data).unwrap_or_default() };
    if data.starts_with(MAGIC) { Ok(data) } else { Err(format!("{}: not a saved game", path.display())) }
}

#[derive(Clone, Copy)]
pub struct Record {
    pub at: usize,
    pub tag: [u8; 4],
    pub size: usize,
}

/// The records found in both files. Not one that starts in the unset bytes of a
/// record before it: those can hold a stale record header (a date's, "DATE" and
/// 0x54), whose "record" would take in the real ones after it.
pub fn records(a: &[u8], b: &[u8]) -> Vec<Record> {
    let mut out = Vec::new();
    // The unset ranges so far, sorted, which do not overlap.
    let mut unset: Vec<(usize, usize)> = Vec::new();
    for p in 0..a.len().saturating_sub(7) {
        if !a[p].is_ascii_uppercase() {
            continue;
        }
        let tag: [u8; 4] = a[p..p + 4].try_into().unwrap();
        if !FOURCCS.contains(&&tag) || a[p..p + 8] != b[p..p + 8] {
            continue;
        }
        let size = u32::from_le_bytes(a[p + 4..p + 8].try_into().unwrap()) as usize;
        let k = unset.partition_point(|r| *r <= (p, usize::MAX));
        let in_unset = k > 0 && unset[k - 1].1 >= p;
        if size > 0 && size < MAX_SIZE && p + 8 + size <= a.len() && !in_unset {
            out.push(Record { at: p, tag, size });
            for (lo, hi) in unset_of(&tag, size) {
                let range = (p + 8 + lo, p + 8 + hi);
                let k = unset.partition_point(|r| *r <= range);
                unset.insert(k, range);
            }
        }
    }
    out
}

/// Zeroes the unset bytes of the records, and the never-set counts.
pub(crate) fn clear_unset(data: &mut [u8], recs: &[Record]) {
    for r in recs {
        for (lo, hi) in unset_of(&r.tag, r.size) {
            data[r.at + 8 + lo..=r.at + 8 + hi].fill(0);
        }
        for (tag, size, at, set) in NEVER_SET {
            if r.tag != **tag || r.size != *size {
                continue;
            }
            let k = r.at + 8 + at;
            let value = u32::from_le_bytes(data[k..k + 4].try_into().unwrap());
            if !set.contains(&value) {
                data[k..k + 4].fill(0);
            }
        }
    }
}

pub fn hex(bytes: &[u8]) -> String {
    let mut s = String::with_capacity(bytes.len() * 2);
    for b in bytes {
        s.push_str(&format!("{b:02x}"));
    }
    s
}

pub fn sha256(data: &[u8]) -> String {
    hex(&Sha256::digest(data))
}

/// The SHA-256 of the save's exploded bytes, with the unset ones as zeros with
/// `unset`: what the golden master hashes a save as.
pub fn hash(path: &Path, unset: bool) -> Result<String, String> {
    let mut data = load(path)?;
    if unset {
        let recs = records(&data, &data);
        clear_unset(&mut data, &recs);
    }
    Ok(sha256(&data))
}

/// Sorted offsets as inclusive ranges.
fn ranges(offsets: &[usize]) -> Vec<(usize, usize)> {
    let mut sorted = offsets.to_vec();
    sorted.sort_unstable();
    let mut out: Vec<(usize, usize)> = Vec::new();
    for o in sorted {
        match out.last_mut() {
            Some(last) if o <= last.1 + 1 => last.1 = o,
            _ => out.push((o, o)),
        }
    }
    out
}

/// Formats where two equal-length saves differ, by record. Empty when equal.
pub(crate) fn format_diff(a: &[u8], b: &[u8], recs: &[Record], verbose: bool) -> String {
    let differing: Vec<usize> = (0..a.len()).filter(|k| a[*k] != b[*k]).collect();
    if differing.is_empty() {
        return String::new();
    }
    let starts: Vec<usize> = recs.iter().map(|r| r.at).collect();
    // Each record's number among those of its type, and their counts.
    let mut count: BTreeMap<[u8; 4], usize> = BTreeMap::new();
    let nth: Vec<usize> = recs
        .iter()
        .map(|r| {
            let c = count.entry(r.tag).or_default();
            *c += 1;
            *c - 1
        })
        .collect();
    // The differing ranges of the file, each in the innermost record that holds it
    // (none outside every record, or in the header).
    let mut by_record: BTreeMap<Option<usize>, Vec<(usize, usize)>> = BTreeMap::new();
    for (lo, hi) in ranges(&differing) {
        let mut owner = None;
        let mut k = starts.partition_point(|s| *s <= lo);
        while k > 0 && starts[k - 1] + MAX_SIZE > lo {
            let r = &recs[k - 1];
            if r.at + 8 <= lo && hi < r.at + 8 + r.size {
                owner = Some(k - 1);
                break;
            }
            k -= 1;
        }
        by_record.entry(owner).or_default().push((lo, hi));
    }
    let mut tags: BTreeMap<[u8; 4], Vec<usize>> = BTreeMap::new();
    for k in by_record.keys().flatten() {
        tags.entry(recs[*k].tag).or_default().push(*k);
    }
    let mut out = format!("{} bytes differ\n", differing.len());
    for (tag, ks) in &tags {
        let offsets: Vec<usize> = ks
            .iter()
            .flat_map(|k| {
                let base = recs[*k].at + 8;
                by_record[&Some(*k)].iter().flat_map(move |(lo, hi)| (*lo..=*hi).map(move |o| o - base))
            })
            .collect();
        let spans: Vec<String> = ranges(&offsets)
            .iter()
            .map(|(lo, hi)| if lo == hi { format!("{lo:#x}") } else { format!("{lo:#x}-{hi:#x}") })
            .collect();
        out.push_str(&format!(
            "{}: {} of {} records, {} bytes, at {}\n",
            String::from_utf8_lossy(tag),
            ks.len(),
            count[tag],
            offsets.len(),
            spans.join(", ")
        ));
    }
    if let Some(outside) = by_record.get(&None) {
        out.push_str(&format!(
            "outside the records found: {} bytes\n",
            outside.iter().map(|(lo, hi)| hi - lo + 1).sum::<usize>()
        ));
    }
    if verbose {
        let mut listed: Vec<(&Option<usize>, &Vec<(usize, usize)>)> = by_record.iter().collect();
        listed.sort_by_key(|(_, spans)| spans[0]);
        for (k, spans) in listed {
            let place = match k {
                None => "outside the records".to_owned(),
                Some(k) => {
                    let r = &recs[*k];
                    format!("{} #{} at {:#x}", String::from_utf8_lossy(&r.tag), nth[*k], r.at)
                }
            };
            for (lo, hi) in spans {
                let rel = k.map_or(String::new(), |k| format!(" (+{:#x})", lo - recs[k].at - 8));
                out.push_str(&format!("{lo:#09x}{rel} {place}: {} / {}\n", hex(&a[*lo..=*hi]), hex(&b[*lo..=*hi])));
            }
        }
    }
    out
}

/// Prints where two saves differ, by record: each record type whose records differ,
/// how many of them do, and the byte ranges within the records' data that differ in
/// any of them, so that a difference confined to the memory the game leaves
/// uninitialised there tells itself apart from one in the game's state. With
/// `verbose`, every differing range, with the bytes of both. Exit status 0 when the
/// files are identical, 1 when they differ.
pub fn diff(a_path: &Path, b_path: &Path, verbose: bool, unset: bool) -> Result<i32, String> {
    let (mut a, mut b) = (load(a_path)?, load(b_path)?);
    if a.len() != b.len() {
        eprintln!(
            "the files differ in size: {} and {} bytes; the records are not where they would be compared",
            a.len(),
            b.len()
        );
        return Ok(1);
    }
    let recs = records(&a, &b);
    if unset {
        clear_unset(&mut a, &recs);
        clear_unset(&mut b, &recs);
    }
    let report = format_diff(&a, &b, &recs, verbose);
    if report.is_empty() {
        return Ok(0);
    }
    print!("{report}");
    Ok(1)
}

// debug_bits is at Game+0x28, and the record's data is the game from +0x1c.
const DEBUG: u32 = 0x4 | 0x8;
const GAME_SIZE: u32 = 0x350;
const DEBUG_OFFSET: usize = 0x28 - 0x1c;
// The record has been 0x350 bytes from this major on; older saves have a shorter
// one, which the game no longer writes.
const MIN_MAJOR: u32 = 0x15;

pub(crate) fn u32_at(data: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(data[at..at + 4].try_into().unwrap())
}

/// The file offset of the save's GAME record. The scenario's BIQ data comes first
/// and holds a "GAME" section of its own, whose next dword is its count of entries
/// (1), not a size; the save's own record is the first "GAME" with the record's size
/// after it.
fn game_record(data: &[u8]) -> Option<usize> {
    (0x1e..data.len().saturating_sub(8)).find(|p| &data[*p..*p + 4] == b"GAME" && u32_at(data, *p + 4) == GAME_SIZE)
}

fn backup_path(path: &Path) -> std::path::PathBuf {
    let base = path.as_os_str().to_owned();
    let with = |suffix: String| {
        let mut p = base.clone();
        p.push(suffix);
        std::path::PathBuf::from(p)
    };
    let mut bak = with(".bak".to_owned());
    let mut n = 0;
    while bak.exists() {
        n += 1;
        bak = with(format!(".bak.{n}"));
    }
    bak
}

/// Turns the game's debug mode on or off in a saved game. Debug mode (Shift+F1 to
/// create units, among others) helps set up a situation to investigate from a save
/// that has it, but the game offers no way to turn it on in a game under way. It is
/// the game object's `debug_bits` (Game+0x28), saved in the GAME record: this sets
/// its bits 4 and 8, which the game's own debug toggle (0x004e3210) sets together,
/// or clears them with `off` and leaves the rest. The scenario's GAME section has a
/// debug flag too, but the game reads it only when a new game starts.
///
/// The save is patched in place, written uncompressed when the game compressed it
/// (it loads either), after the file as it was is copied to save.SAV.bak, or
/// save.SAV.bak.1 and so on when that exists: every run keeps the file it replaced.
/// Nothing is written when the bits already are as asked.
pub fn set_debug(path: &Path, off: bool) -> Result<(), String> {
    let name = path.display();
    let mut data = load(path)?;
    let major = u32_at(&data, 6);
    if major < MIN_MAJOR {
        return Err(format!("{name}: format {major:#x} is older than {MIN_MAJOR:#x}, whose GAME record this does not know"));
    }
    let Some(rec) = game_record(&data) else { return Err(format!("{name}: no GAME record")) };
    let at = rec + 8 + DEBUG_OFFSET;
    let old = u32_at(&data, at);
    let new = if off { old & !DEBUG } else { old | DEBUG };
    println!("{name}: GAME record at {rec:#x}, debug_bits at {at:#x}: {old:#x} -> {new:#x}");
    if new == old {
        println!("unchanged, nothing written");
        return Ok(());
    }
    let bak = backup_path(path);
    std::fs::copy(path, &bak).map_err(|e| format!("{}: {e}", bak.display()))?;
    let times = std::fs::metadata(path).and_then(|m| m.modified()).map_err(|e| format!("{name}: {e}"))?;
    std::fs::File::options().write(true).open(&bak).and_then(|f| f.set_modified(times)).map_err(|e| format!("{}: {e}", bak.display()))?;
    data[at..at + 4].copy_from_slice(&new.to_le_bytes());
    std::fs::write(path, &data).map_err(|e| format!("{name}: {e}"))?;
    println!("the original is in {}", bak.display());
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn explodes_a_literal_and_a_repeat() {
        // Dictionary 4; literals are 0 + 8 bits, length codes and distances per
        // blast.c's own test vector, which decodes to "AIAIAIAIAIAIA".
        let data = [0u8, 4, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f];
        assert_eq!(explode(&data).unwrap(), b"AIAIAIAIAIAIA");
    }

    #[test]
    fn a_count_never_set_is_unset_and_a_set_one_is_kept() {
        // A new city's teleports as the heap left them, and as a teleport set them.
        let city = |teleports: u32| {
            let mut save = vec![0u8; 0x20];
            save[0x10..0x14].copy_from_slice(b"CITY");
            save[0x14..0x18].copy_from_slice(&8u32.to_le_bytes());
            save[0x18..0x1c].copy_from_slice(&teleports.to_le_bytes());
            save[0x1c..0x20].copy_from_slice(&4u32.to_le_bytes());
            save
        };
        let cleared = |mut save: Vec<u8>| {
            let recs = records(&save, &save);
            clear_unset(&mut save, &recs);
            save
        };
        assert_eq!(cleared(city(0x2074_291c)), city(0));
        assert_eq!(cleared(city(1)), city(1));
    }

    #[test]
    fn a_stale_header_in_unset_bytes_starts_no_record() {
        // A date whose unset bytes hold another date's header, which would claim
        // the city after it.
        let mut save = vec![0u8; 0x200];
        save[0x10..0x14].copy_from_slice(b"DATE");
        save[0x14..0x18].copy_from_slice(&0x54u32.to_le_bytes());
        save[0x20..0x24].copy_from_slice(b"DATE");
        save[0x24..0x28].copy_from_slice(&0x54u32.to_le_bytes());
        let found = records(&save, &save);
        assert_eq!(found.iter().map(|r| r.at).collect::<Vec<_>>(), [0x10]);
    }
}
