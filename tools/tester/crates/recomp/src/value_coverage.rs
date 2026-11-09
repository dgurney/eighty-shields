//! What the golden master's value hash leaves out (docs/ARCHITECTURE.md, "Testing
//! aids"): the guest memory that changes between a session's hashes but that the
//! value hash's walk never reads.
//!
//! ```text
//! recomp value-coverage ../game_gog/Conquests/Civ3Conquests.exe <dir> [--out out.bin] [--top 40]
//! ```
//!
//! <dir> is `civ3-tester golden`'s VALUE_COVERAGE_DIR from a stack audit build with the heap
//! audit on (HEAP_AUDIT_DIR), a directory per session with each hash's memory
//! (<n>_memory.bin, CIV3R_STATE_DUMP), the walk's bytes (<n>_covered.txt) and the
//! live heap blocks (<n>_blocks.txt, CIV3R_VALUE_COVERAGE) with the C runtime's
//! freed pieces, and the HLE's allocations (<n>_hle.txt). Between each hash and the
//! next, a byte the walk read at neither is uncovered if it changed, or if its
//! block is new: a block is the same one when the next hash has a live block at its
//! address of the same size from the same call. The uncovered bytes are counted by
//! where they are: a heap block by the call that allocated it (its return address,
//! as `function+offset`), the exe's data by named global (overrides.toml) or else
//! by page, the C runtime's freed memory as one, the HLE's allocations by kind and
//! caller (HeapAlloc, GlobalAlloc, VirtualAlloc's commits and the HLE's own), and
//! what is left by page.

use crate::args::Args;
use crate::audit::{Names, load_programs};
use crate::bail;
use crate::map;
use crate::overrides;
use crate::pe::Image;
use crate::report::write_value;
use crate::util::{
    OrdMap, RecompileError, Res, commas, os_error, path_str, read_file, read_text, repo_root,
};
use crate::value::Value;
use std::path::Path;

const PAGE: u64 = 0x1000;

/// Sorted, merged [start, end) runs, for asking how much of a run they cover.
struct Ranges {
    starts: Vec<u64>,
    ends: Vec<u64>,
}

fn field(s: Option<&str>, path: &str) -> Res<u64> {
    let Some(s) = s else {
        bail!("{path}: a line too short")
    };
    u64::from_str_radix(s, 16).map_err(|e| RecompileError(format!("{path}: {e}")))
}

impl Ranges {
    fn load(path: &str) -> Res<Ranges> {
        let (mut starts, mut ends) = (Vec::new(), Vec::new());
        for line in read_text(path)?.lines() {
            let mut f = line.split_whitespace();
            let (a, n) = (field(f.next(), path)?, field(f.next(), path)?);
            starts.push(a);
            ends.push(a + n);
        }
        Ok(Ranges { starts, ends })
    }

    /// The parts of [a, b) the runs cover.
    fn covered(&self, a: u64, b: u64) -> Vec<(u64, u64)> {
        let mut k = self.starts.partition_point(|s| *s <= a).saturating_sub(1);
        let mut out = Vec::new();
        while k < self.starts.len() && self.starts[k] < b {
            let (lo, hi) = (a.max(self.starts[k]), b.min(self.ends[k]));
            if lo < hi {
                out.push((lo, hi));
            }
            k += 1;
        }
        out
    }

    fn uncovered(&self, a: u64, b: u64) -> Vec<(u64, u64)> {
        let mut out = Vec::new();
        let mut at = a;
        for (lo, hi) in self.covered(a, b) {
            if lo > at {
                out.push((at, lo));
            }
            at = hi;
        }
        if at < b {
            out.push((at, b));
        }
        out
    }
}

/// Runs of memory by their start, each with what it is.
struct Spans<T> {
    spans: OrdMap<u64, (u64, T)>,
    starts: Vec<u64>,
}

impl<T: Clone> Spans<T> {
    fn new(spans: OrdMap<u64, (u64, T)>) -> Self {
        let mut starts: Vec<u64> = spans.keys().copied().collect();
        starts.sort_unstable();
        Spans { spans, starts }
    }

    /// The span that holds a: its start, end and what it is.
    fn at(&self, a: u64) -> Option<(u64, u64, T)> {
        let k = self.starts.partition_point(|s| *s <= a);
        if k == 0 {
            return None;
        }
        let base = self.starts[k - 1];
        let (size, what) = self.spans.get(&base).unwrap();
        (a < base + size).then(|| (base, base + size, what.clone()))
    }

    fn next_start(&self, a: u64) -> u64 {
        let k = self.starts.partition_point(|s| *s <= a);
        self.starts.get(k).copied().unwrap_or(1 << 32)
    }
}

/// One hash's memory, coverage and heap blocks.
struct Snapshot {
    /// The dump's runs, by page, so that a run that grew between hashes compares
    /// page by page.
    memory: OrdMap<u64, (usize, usize)>,
    data: Vec<u8>,
    covered: Ranges,
    /// The C runtime's live blocks (base -> size, site), its freed pieces, and the
    /// HLE's allocations (base -> size, caller, kind).
    blocks: OrdMap<u64, (u64, u64)>,
    live: Spans<u64>,
    freed: Spans<u64>,
    hle: Spans<(u64, String)>,
}

impl Snapshot {
    fn load(session: &str, n: usize) -> Res<Snapshot> {
        let file = |name: String| path_str(&Path::new(session).join(name));
        let data = read_file(&file(format!("{n}_memory.bin")))?;
        let mut memory = OrdMap::new();
        let mut at = 0usize;
        while at < data.len() {
            let a = u32::from_le_bytes(data[at..at + 4].try_into().unwrap()) as u64;
            let size = u32::from_le_bytes(data[at + 4..at + 8].try_into().unwrap()) as usize;
            at += 8;
            let mut off = 0usize;
            while off < size {
                memory.insert(
                    a + off as u64,
                    (at + off, at + size.min(off + PAGE as usize)),
                );
                off += PAGE as usize;
            }
            at += size;
        }
        let covered = Ranges::load(&file(format!("{n}_covered.txt")))?;
        let path = file(format!("{n}_blocks.txt"));
        if !Path::new(&path).exists() {
            bail!("{path} is missing: run a stack audit build with HEAP_AUDIT_DIR");
        }
        let mut blocks: OrdMap<u64, (u64, u64)> = OrdMap::new();
        let mut freed: OrdMap<u64, (u64, u64)> = OrdMap::new();
        for line in read_text(&path)?.lines() {
            let mut f = line.split_whitespace();
            let (base, size, site) = (
                field(f.next(), &path)?,
                field(f.next(), &path)?,
                field(f.next(), &path)?,
            );
            let state = f.next().unwrap_or("");
            if state == "live" {
                blocks.insert(base, (size, site))
            } else {
                freed.insert(base, (size, site))
            }
        }
        let live = Spans::new(
            blocks
                .iter()
                .map(|(a, (size, site))| (*a, ((*size + 3) & !3, *site)))
                .collect(),
        );
        let freed = Spans::new(freed);
        let mut hle: OrdMap<u64, (u64, (u64, String))> = OrdMap::new();
        let path = file(format!("{n}_hle.txt"));
        for line in read_text(&path)?.lines() {
            let mut f = line.split_whitespace();
            let (base, size, caller) = (
                field(f.next(), &path)?,
                field(f.next(), &path)?,
                field(f.next(), &path)?,
            );
            hle.insert(base, (size, (caller, f.next().unwrap_or("").to_string())));
        }
        let hle = Spans::new(hle);
        Ok(Snapshot {
            memory,
            data,
            covered,
            blocks,
            live,
            freed,
            hle,
        })
    }

    fn page(&self, base: u64) -> Option<&[u8]> {
        self.memory.get(&base).map(|(a, b)| &self.data[*a..*b])
    }
}

/// The runs of `new` that differ from `old` (all of it without one).
fn changed_runs(old: Option<&[u8]>, new: &[u8], base: u64) -> Vec<(u64, u64)> {
    let Some(old) = old.filter(|o| o.len() == new.len()) else {
        return vec![(base, base + new.len() as u64)];
    };
    if old == new {
        return Vec::new();
    }
    let (mut runs, mut start): (Vec<(u64, u64)>, Option<usize>) = (Vec::new(), None);
    const STEP: usize = 64;
    let mut off = 0;
    while off < new.len() {
        let end = (off + STEP).min(new.len());
        if old[off..end] == new[off..end] {
            if let Some(s) = start.take() {
                runs.push((base + s as u64, base + off as u64));
            }
        } else {
            for k in off..end {
                if old[k] != new[k] {
                    start.get_or_insert(k);
                } else if let Some(s) = start.take() {
                    runs.push((base + s as u64, base + k as u64));
                }
            }
        }
        off = end;
    }
    if let Some(s) = start {
        runs.push((base + s as u64, base + new.len() as u64));
    }
    runs
}

pub fn report(exe: &str, root: &str) -> Res<Value> {
    let img = Image::load(exe)?;
    let progs = load_programs(exe)?;
    let names = Names::new(&progs)?;
    let g = overrides::names(
        &path_str(&repo_root().join("civ3").join("overrides.toml")),
        &img,
    )?;
    let mut globals: Vec<(u64, u64, String)> = g
        .globals
        .iter()
        .map(|(n, a)| {
            (
                *a as u64,
                *a as u64 + g.sizes.get(n).copied().unwrap_or(4) as u64,
                n.clone(),
            )
        })
        .collect();
    globals.sort();
    let gstarts: Vec<u64> = globals.iter().map(|g| g.0).collect();
    let Some(data) = img.sections.iter().find(|s| s.name == ".data") else {
        bail!("{exe} has no .data section")
    };
    let (data_lo, data_hi) = (data.va as u64, (data.end() + PAGE - 1) & !(PAGE - 1));
    let site_name = |site: u64| {
        if site != 0 {
            names.where_(site - 1)
        } else {
            "unknown".to_string()
        }
    };
    let hle_name = |kind: &str, caller: u64| {
        format!(
            "hle {kind} {}",
            if caller != 0 {
                site_name(caller)
            } else {
                "the HLE".to_string()
            }
        )
    };

    // Uncovered bytes by place: changed in place, or in new blocks.
    let mut changed: OrdMap<String, i64> = OrdMap::new();
    let mut fresh: OrdMap<String, i64> = OrdMap::new();
    let mut by_session: OrdMap<String, OrdMap<String, i64>> = OrdMap::new();
    // Of the last hash of each session: each allocation site's live blocks, bytes,
    // and the bytes the walk read.
    let mut live: OrdMap<String, [i64; 3]> = OrdMap::new();
    let mut sessions: Vec<String> = std::fs::read_dir(root)
        .map_err(|e| os_error(&e, root))?
        .flatten()
        .filter(|e| e.path().is_dir())
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .filter(|d| d != "heap")
        .collect();
    sessions.sort();
    for name in &sessions {
        let session = path_str(&Path::new(root).join(name));
        let count = std::fs::read_dir(&session)
            .map_err(|e| os_error(&e, &session))?
            .flatten()
            .filter(|e| {
                let n = e.file_name().to_string_lossy().into_owned();
                !n.starts_with('.') && n.ends_with("_covered.txt")
            })
            .count();
        let mut prev: Option<Snapshot> = None;
        for n in 0..count {
            let cur = Snapshot::load(&session, n)?;
            if let Some(prev) = &prev {
                let bases: Vec<u64> = cur.memory.keys().copied().collect();
                for base in bases {
                    let mem = cur.page(base).unwrap();
                    for (a, b) in changed_runs(prev.page(base), mem, base) {
                        for (lo, hi) in cur.covered.uncovered(a, b) {
                            for (lo, hi) in prev.covered.uncovered(lo, hi) {
                                let mut at = lo;
                                while at < hi {
                                    // Where the uncovered bytes from `at` are, up to
                                    // where that ends (by `hi`), counted in `changed`
                                    // or `fresh`.
                                    let (end, key, is_fresh) = if let Some((base, end, site)) =
                                        cur.live.at(at)
                                    {
                                        let end = hi.min(end);
                                        let same = prev.blocks.get(&base) == cur.blocks.get(&base);
                                        (end, format!("heap {}", site_name(site)), !same)
                                    } else {
                                        let mut end = hi.min(cur.live.next_start(at));
                                        if let Some(span) = cur.freed.at(at) {
                                            end = end.min(span.1);
                                            (end, "freed C runtime heap".to_string(), false)
                                        } else if let Some(span) = cur.hle.at(at) {
                                            let (caller, kind) = &span.2;
                                            end = end.min(span.1).min(cur.freed.next_start(at));
                                            (
                                                end,
                                                hle_name(kind, *caller),
                                                prev.hle.at(at).as_ref() != Some(&span),
                                            )
                                        } else if data_lo <= at && at < data_hi {
                                            end = end
                                                .min(data_hi)
                                                .min(cur.freed.next_start(at))
                                                .min(cur.hle.next_start(at));
                                            let k = gstarts.partition_point(|s| *s <= at);
                                            let inside = k > 0 && at < globals[k - 1].1;
                                            if inside {
                                                end = end.min(globals[k - 1].1);
                                            } else {
                                                if let Some(next) = globals.get(k) {
                                                    end = end.min(next.0);
                                                }
                                                end = end.min((at | (PAGE - 1)) + 1);
                                            }
                                            let place = if inside {
                                                globals[k - 1].2.clone()
                                            } else {
                                                format!("page {:08x}", at & !(PAGE - 1))
                                            };
                                            (end, format!("data {place}"), false)
                                        } else {
                                            end = end
                                                .min((at | (PAGE - 1)) + 1)
                                                .min(cur.freed.next_start(at))
                                                .min(cur.hle.next_start(at));
                                            (end, format!("other {:08x}", at & !(PAGE - 1)), false)
                                        }
                                    };
                                    *(if is_fresh { &mut fresh } else { &mut changed })
                                        .entry_or(key.clone(), || 0) += (end - at) as i64;
                                    let kind = key.split(' ').next().unwrap().to_string();
                                    *by_session
                                        .entry_or(name.clone(), OrdMap::new)
                                        .entry_or(kind, || 0) += (end - at) as i64;
                                    at = end;
                                }
                            }
                        }
                    }
                }
            }
            prev = Some(cur);
        }
        if let Some(prev) = &prev {
            let walked = |base: u64, size: u64| -> i64 {
                prev.covered
                    .covered(base, base + size)
                    .iter()
                    .map(|(lo, hi)| (hi - lo) as i64)
                    .sum()
            };
            for (base, (size, site)) in prev.blocks.iter() {
                let s = live.entry_or(site_name(*site), || [0; 3]);
                s[0] += 1;
                s[1] += *size as i64;
                s[2] += walked(*base, *size);
            }
            for (base, (size, (caller, kind))) in prev.hle.spans.iter() {
                // The C runtime's own heap, whose blocks are counted above.
                if prev.live.next_start(base - 1) < base + size {
                    continue;
                }
                let s = live.entry_or(hle_name(kind, *caller), || [0; 3]);
                s[0] += 1;
                s[1] += *size as i64;
                s[2] += walked(*base, *size);
            }
        }
    }
    let counts = |m: &OrdMap<String, i64>| {
        Value::Map(
            m.iter()
                .map(|(k, v)| (k.clone(), Value::from(*v)))
                .collect(),
        )
    };
    Ok(map! {
        "sessions" => Value::Map(by_session.iter().map(|(k, v)| (k.clone(), counts(v))).collect()),
        "changed" => counts(&changed),
        "fresh" => counts(&fresh),
        "live" => Value::Map(live.iter().map(|(k, v)| (k.clone(), map! {"blocks" => v[0], "bytes" => v[1], "covered" => v[2]})).collect()),
    })
}

fn print_report(r: &Value, top: usize) {
    println!("uncovered bytes that changed or are in new blocks, by session and kind:");
    let mut sessions: Vec<&(String, Value)> = r["sessions"].entries().iter().collect();
    sessions.sort_by_key(|(k, _)| k.as_str());
    for (s, kinds) in sessions {
        let mut items: Vec<(&String, i64)> =
            kinds.entries().iter().map(|(k, v)| (k, v.int())).collect();
        items.sort();
        let list: Vec<String> = items
            .iter()
            .map(|(k, v)| format!("{k} {}", commas(*v)))
            .collect();
        println!("  {s}: {}", list.join(", "));
    }
    let mut total: OrdMap<String, i64> = OrdMap::new();
    for (k, v) in r["changed"].entries().iter().chain(r["fresh"].entries()) {
        *total.entry_or(k.clone(), || 0) += v.int();
    }
    println!("top {top} places (changed in place + in new blocks, summed over sessions' steps):");
    let mut items: Vec<(&String, &i64)> = total.iter().collect();
    // Stable: ties stay in the order the places were found.
    items.sort_by_key(|(_, v)| -**v);
    let of = |map: &Value, k: &str| map.get(k).map_or(0, Value::int);
    for (k, v) in items.into_iter().take(top) {
        println!(
            "  {:>12}  {k}  ({} + {})",
            commas(*v),
            commas(of(&r["changed"], k)),
            commas(of(&r["fresh"], k))
        );
    }
    println!(
        "top {top} allocation sites by live bytes at the sessions' last hashes (blocks, bytes, walked):"
    );
    let mut sites: Vec<&(String, Value)> = r["live"].entries().iter().collect();
    sites.sort_by_key(|(_, v)| -(v["bytes"].int() - v["covered"].int()));
    for (k, v) in sites.into_iter().take(top) {
        println!(
            "  {:>12} unwalked  {k}  ({} blocks, {} bytes, {} walked)",
            commas(v["bytes"].int() - v["covered"].int()),
            commas(v["blocks"].int()),
            commas(v["bytes"].int()),
            commas(v["covered"].int())
        );
    }
}

/// `recomp value-coverage`.
pub fn main(argv: &[String]) -> i32 {
    let mut args = Args::parse(argv, &["--out", "--top"], &[], &[]);
    let (exe, dir) = (args.positional(0, "exe"), args.positional(1, "dir"));
    args.finish(2);
    let top: usize = args
        .value("--top")
        .map_or(40, |v| v.parse().expect("--top takes a number"));
    let run = || -> Res<()> {
        let r = report(&exe, &dir)?;
        print_report(&r, top);
        if let Some(path) = args.value("--out") {
            write_value(&path, &r)?;
        }
        Ok(())
    };
    match run() {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn changed_runs_find_bytes() {
        let old = vec![0u8; 200];
        let mut new = old.clone();
        new[3] = 1;
        new[4] = 1;
        new[150] = 1;
        assert_eq!(
            changed_runs(Some(&old), &new, 0x1000),
            vec![(0x1003, 0x1005), (0x1096, 0x1097)]
        );
        assert_eq!(changed_runs(None, &new, 0x1000), vec![(0x1000, 0x10C8)]);
        assert!(changed_runs(Some(&old), &old, 0).is_empty());
    }

    #[test]
    fn uncovered_runs() {
        let r = Ranges {
            starts: vec![10, 30],
            ends: vec![20, 40],
        };
        assert_eq!(r.uncovered(5, 35), vec![(5, 10), (20, 30)]);
        assert_eq!(r.covered(15, 35), vec![(15, 20), (30, 35)]);
    }
}
