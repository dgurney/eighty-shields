//! Where the game's files are, for the overrides suite's states: the scenario object
//! with its folders, the GAME section's fields that the resolver reads, and names whose
//! candidates are files of the stdio world (files.rs), for the folders, the scenario's
//! folder and the resolver (civ3/game/paths.cpp).
//!
//! The world's names are 15 bytes at most, so the candidates are short: a scenario's
//! folder of a letter or two, search folders of one, and the files `f` and `q`. The
//! folders of Civilization III and Play the World are among them as the scenario holds
//! them, set already (short ones), or as the game's folders make them where they are
//! empty: that of Civilization III ("C:\Civ3\") fits.
//!
//! Kinds (the tester's README, "overrides"):
//!
//! - paths-scenario: the scenario (ecx), of random bytes but its folder (none, one
//!   ending in '\' or not, one of two levels, "\"), its folders of Civilization III and
//!   Play the World (empty, so that they are set, or set already, with a '\' at their
//!   end or without), the byte before the resolver's buffer (a '\' or not, which the
//!   resolver reads where a search folder makes an empty folder) and the byte before
//!   each folder;
//! - paths-folders (a global): the scenario's search folders, separated by ';' (none,
//!   one, two, empty ones between, before and after them, one that ends in '\');
//! - paths-fantasy (a global): an unchecked GAME dword at 0x005e2be6.
//!   Only 1 selects the Fantasy search folder (0x005987b4);
//! - paths-fantasy-folder (a global): the resolver's fantasy folder, which it clears:
//!   random bytes;
//! - paths-name: a file's name for the resolver, whose candidates are the names of most
//!   of the world's files;
//! - paths-scenario-file: a scenario file's path for set_folder: with and without an
//!   extension and folders, ending in '\', empty, of the scenario's folder in another
//!   case, and around the 0x103 bytes it keeps;
//! - paths-copy: a scenario file's path for the finder: a file of the world, whose
//!   copies at the other candidates have its bytes or others.

use crate::cx::Ctx;
use crate::files::World;
use civ3_gen::args::Val;
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_stubs::files_stubs::{FILE_SIZE, F_CAP, F_DATA, F_NAME, F_SIZE, NAME_CAPACITY, NFILES};
use std::borrow::Cow;

// The scenario's fields (civ3/include/civ3/game/scenario.h) and its size as far as the
// resolver's buffer, with room after it.
pub const PATH: i64 = 0x128;
pub const FILE: i64 = 0x22C;
pub const CHANGED: i64 = 0x330;
pub const CIV3: i64 = 0x333;
pub const PTW: i64 = 0x437;
pub const FOUND: i64 = 0x743;
pub const FROM_SAVED_GAME: i64 = 0x332;
pub const SCENARIO_SIZE: i64 = 0x900;
pub const FIELD: i64 = 0x104;
pub const FOLDERS_SIZE: i64 = 0x1450;

pub const DIRS: [&[u8]; 6] = [b"", b"s\\", b"d\\s\\", b"s", b"\\", b"S\\"];
/// The folders of Civilization III and Play the World as the scenario holds them: empty,
/// so that the getters set them, or set already.
pub const CIV3_ROOTS: [&[u8]; 3] = [b"c\\", b"c", b"..\\"];
pub const PTW_ROOTS: [&[u8]; 3] = [b"p\\", b"p", b"..\\Civ3PTW\\"];
/// The game's folders as the getters leave them (C:\Civ3\ and its civ3PTW\), and
/// relative ones of the same folders.
pub const DEFAULT_ROOTS: [&[u8]; 4] = [b"..\\", b"..\\Civ3PTW\\", b"C:\\Civ3\\", b"C:\\Civ3\\civ3PTW\\"];
pub const SEARCH_FOLDERS: [&[u8]; 6] = [b"", b"a", b"a;b", b"b\\;a", b"a;;b", b";a;"];
pub const FANTASY: [i64; 6] = [i32::MIN as i64, -1, 0, 1, 2, i32::MAX as i64];
pub const NAMES: [&[u8]; 3] = [b"f", b"x\\f", b""];
pub const SCENARIO_FILES: [&[u8]; 12] = [
    b"s.biq", b"S.BIQ", b"d\\s.biq", b"s", b"s\\", b"", b"a.b\\c", b"..\\x",
    &[b'a'; 0x102], &[b'a'; 0x103], &{
        let mut s = [b'a'; 0x104];
        (s[0x100], s[0x101], s[0x102], s[0x103]) = (b'.', b'b', b'i', b'q');
        s
    }, &{
        let mut s = [b'a'; 0x104];
        (s[0x101], s[0x102], s[0x103]) = (b'.', b'b', b'\\');
        s
    },
];
pub const COPIES: [&[u8]; 5] = [b"q", b"x\\q", b"Scenarios\\q", b"q.biq", b""];
pub const SCENARIOS: &[u8] = b"Scenarios\\";

pub const KINDS: [(&str, i64); 7] = [
    ("paths-scenario", DIRS.len() as i64 * 2), ("paths-folders", SEARCH_FOLDERS.len() as i64),
    ("paths-fantasy", FANTASY.len() as i64), ("paths-fantasy-folder", 1), ("paths-name", NAMES.len() as i64),
    ("paths-scenario-file", SCENARIO_FILES.len() as i64), ("paths-copy", COPIES.len() as i64),
];
/// The order the kinds are made in: those the names' candidates depend on first.
pub const ORDER: [&str; 7] = ["paths-folders", "paths-fantasy", "paths-fantasy-folder", "paths-scenario", "paths-name", "paths-scenario-file", "paths-copy"];
/// The kinds whose files are the stdio world's.
pub const WORLD: [&str; 2] = ["paths-name", "paths-copy"];

/// The scenario's folder and those of Civilization III and Play the World.
#[derive(Clone, Copy, Default, Debug)]
pub struct Paths {
    pub dir: &'static [u8],
    pub civ3: &'static [u8],
    pub ptw: &'static [u8],
}

/// `field`: a field of `size` bytes holding `s` and its NUL, random bytes after (the
/// driver's fill).
pub fn field(s: &[u8], size: i64) -> Sparse {
    let mut out = Sparse::new(size as usize);
    out.put(0, s);
    out.put(s.len(), &[0]);
    out
}

fn scenario(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, ctx: &mut Ctx) -> Result<i64, GenError> {
    let mut obj = Sparse::new(SCENARIO_SIZE as usize);
    let d = match edge {
        Some(e) => DIRS[e % DIRS.len()],
        None => rng.choice(&DIRS),
    };
    let preset = match edge {
        Some(e) => e / DIRS.len() == 1,
        None => rng.random() < 0.5,
    };
    let civ3: &[u8] = if preset { rng.choice(&CIV3_ROOTS) } else { b"" };
    let ptw: &[u8] = if preset && rng.random() < 0.8 { rng.choice(&PTW_ROOTS) } else { b"" };
    let n = rng.randrange_to(12);
    let mut file = [0u8; 12];
    for c in &mut file[..n as usize] {
        *c = rng.choice(b"abcXYZ._\\");
    }
    for (at, s) in [(PATH, d), (FILE, &file[..n as usize]), (CIV3, civ3), (PTW, ptw)] {
        obj.put(at as usize, s);
        obj.put(at as usize + s.len(), &[0]);
    }
    for at in [PTW - 1, FOUND - 1] {
        if rng.random() < 0.3 {
            obj.put(at as usize, b"\\");
        }
    }
    // The byte before the civilization's folder is from_saved_game, a flag (0x332), not
    // a path's.
    obj.put(FROM_SAVED_GAME as usize, &[rng.choice(&[0, 0, 1])]);
    let a = lay.place(rng, SCENARIO_SIZE, 0)?;
    st.write_sparse(a, &obj);
    ctx.paths = Some(Paths { dir: d, civ3, ptw });
    Ok(a)
}

/// A folder of the scenario as the getter gives it: as it is, with a '\' added, or the
/// game's where it is empty; appended to `out` with `tail` after each.
fn push_roots(r: &[u8], tail: &[&[u8]], out: &mut Vec<Vec<u8>>) {
    if r.is_empty() {
        for root in DEFAULT_ROOTS {
            let mut c = root.to_vec();
            for t in tail {
                c.extend_from_slice(t);
            }
            out.push(c);
        }
        return;
    }
    let mut c = r.to_vec();
    if !r.ends_with(b"\\") {
        c.push(b'\\');
    }
    for t in tail {
        c.extend_from_slice(t);
    }
    out.push(c);
}

/// Gives most of the world's files the names of candidates that fit (and the first
/// `first`, mostly).
fn name_world(rng: &mut Random, st: &mut State, w: &mut World, candidates: &[Vec<u8>], first: Option<&'static [u8]>) {
    let fits = |c: &[u8]| !c.is_empty() && (c.len() as i64) < NAME_CAPACITY;
    let fit: Vec<&Vec<u8>> = candidates.iter().filter(|c| fits(c)).collect();
    if fit.is_empty() {
        return;
    }
    for i in 0..NFILES as usize {
        let name: Cow<'static, [u8]> = if i == 0 && first.is_some_and(fits) && rng.random() < 0.8 {
            Cow::Borrowed(first.unwrap())
        } else if rng.random() < 0.7 {
            Cow::Owned(rng.choice_ref(&fit).to_vec())
        } else {
            continue;
        };
        let mut padded = [0u8; NAME_CAPACITY as usize];
        padded[..name.len()].copy_from_slice(&name);
        st.write(w.fs + i as i64 * FILE_SIZE + F_NAME, &padded);
        w.files[i].0 = name;
    }
}

fn resolver_name(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut World, edge: Option<usize>, ctx: &Ctx) -> Result<i64, GenError> {
    let name = match edge {
        Some(e) => NAMES[e],
        None => rng.choice(&NAMES),
    };
    let align = rng.randrange_to(4);
    let a = lay.place(rng, name.len() as i64 + 1, align)?;
    write_string(st, a, name);
    let p = ctx.paths.unwrap_or_default();
    let d = p.dir;
    let mut candidates = vec![name.to_vec(), [b"Fantasy\\", name].concat()];
    push_roots(p.ptw, &[name], &mut candidates);
    push_roots(p.civ3, &[name], &mut candidates);
    if !d.is_empty() {
        let joined = |folder: &[u8]| [folder, if folder.ends_with(b"\\") { b"" } else { b"\\" }, name].concat();
        candidates.push(joined(d));
        let mut parent: &[u8] = b"";
        if d.len() >= 2 && d.ends_with(b"\\") {
            let inner = &d[..d.len() - 1];
            if let Some(k) = inner.iter().rposition(|c| *c == b'\\') {
                parent = &d[..k + 1];
            }
        }
        for entry in ctx.folders.unwrap_or(b"").split(|c| *c == b';') {
            let folder = [parent, entry].concat();
            candidates.push(joined(&folder));
            // Where the folder is empty, as the byte before the buffer is.
            candidates.push([&folder[..], name].concat());
        }
    }
    name_world(rng, st, w, &candidates, None);
    Ok(a)
}

#[inline]
fn write_string(st: &mut State, a: i64, s: &[u8]) {
    let out = st.reserve(a, s.len() + 1);
    out[..s.len()].copy_from_slice(s);
    out[s.len()] = 0;
}

fn scenario_file(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, ctx: &Ctx) -> Result<i64, GenError> {
    let mut s = Cow::Borrowed(match edge {
        Some(e) => SCENARIO_FILES[e],
        None => rng.choice(&SCENARIO_FILES),
    });
    let d = ctx.paths.unwrap_or_default().dir;
    // Now and then the file of the scenario's folder, in another case.
    if edge.is_none() && d.ends_with(b"\\") && rng.random() < 0.3 {
        let mut other: Vec<u8> = d[..d.len() - 1].iter().map(|c| swapcase(*c)).collect();
        other.extend_from_slice(b".biq");
        s = Cow::Owned(other);
    }
    let align = rng.randrange_to(4);
    let a = lay.place(rng, s.len() as i64 + 1, align)?;
    write_string(st, a, &s);
    Ok(a)
}

/// The byte in the other ASCII case.
#[inline]
pub fn swapcase(c: u8) -> u8 {
    if c.is_ascii_alphabetic() { c ^ 0x20 } else { c }
}

fn copy(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut World, edge: Option<usize>, ctx: &Ctx) -> Result<i64, GenError> {
    let path = match edge {
        Some(e) => COPIES[e],
        None => rng.choice(&COPIES),
    };
    let align = rng.randrange_to(4);
    let a = lay.place(rng, path.len() as i64 + 1, align)?;
    write_string(st, a, path);
    let p = ctx.paths.unwrap_or_default();
    let base = &path[path.iter().rposition(|c| *c == b'\\').map_or(0, |k| k + 1)..];
    let mut candidates = vec![[SCENARIOS, base].concat()];
    push_roots(p.ptw, &[SCENARIOS, base], &mut candidates);
    push_roots(p.civ3, &[SCENARIOS, base], &mut candidates);
    name_world(rng, st, w, &candidates, Some(path));
    // The copies have the first file's bytes, mostly, so that their sums are its sum;
    // the others theirs.
    let (data, size, cap) = w.records[0];
    for i in 1..NFILES as usize {
        if candidates.iter().any(|c| c[..] == *w.files[i].0) && rng.random() < 0.6 {
            let rec = w.fs + i as i64 * FILE_SIZE;
            for (off, v) in [(F_SIZE, size), (F_DATA, data), (F_CAP, cap)] {
                st.write_le(rec + off, v, 4);
            }
            w.records[i] = (data, size, cap);
            w.files[i].2 = size;
        }
    }
    Ok(a)
}

/// A value of one of KINDS; a global's is its words, or the bytes it sets of them.
pub fn value(rng: &mut Random, lay: &mut Layout, st: &mut State, w: Option<&mut World>, base: &str, edge: Option<usize>, ctx: &mut Ctx) -> Result<Val, GenError> {
    Ok(match base {
        "paths-folders" => {
            let s = match edge {
                Some(e) => SEARCH_FOLDERS[e],
                None => rng.choice(&SEARCH_FOLDERS),
            };
            ctx.folders = Some(s);
            Val::Bytes(field(s, FOLDERS_SIZE))
        }
        "paths-fantasy" => Val::Int(match edge {
            Some(e) => FANTASY[e],
            None => match rng.getrandbits(2) {
                0 => i64::from(rng.getrandbits(32) as i32),
                1 => 0,
                _ => 1,
            },
        }),
        // Random bytes, which the resolver clears: the driver's fill.
        "paths-fantasy-folder" => Val::Bytes(Sparse::new(FOLDERS_SIZE as usize)),
        "paths-scenario" => Val::Int(scenario(rng, lay, st, edge, ctx)?),
        "paths-scenario-file" => Val::Int(scenario_file(rng, lay, st, edge, ctx)?),
        _ => {
            let Some(w) = w else {
                panic!("a {base} argument needs the stdio world");
            };
            Val::Int(if base == "paths-name" {
                resolver_name(rng, lay, st, w, edge, ctx)?
            } else {
                copy(rng, lay, st, w, edge, ctx)?
            })
        }
    })
}
