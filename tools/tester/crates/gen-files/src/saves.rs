//! Saved games and the files compressed through PKWARE's DCL (civ3/game/save.cpp): the
//! files of the stdio world made saved games of each format, compressed or not, the temporary
//! file that compress and decompress write through, the streams the DCL's callbacks get, and the
//! names and GUIDs that a save and a load take.
//!
//! A compressed file is a stream of binary literals that explode reads back: a literal is a 0
//! bit and its byte, the end the length code of 519, a 1 bit, the seven bits of its code and eight
//! bits of 255, least significant first, then a byte of zeros.
//!
//! - saves-path: a file's name: a saved game of a world's file, of the current format with a
//!   GUID, compressed or not, of a format the loader refuses (major 0x0d, minor 1), without a
//!   minor (major 0x10) or a GUID (minor 6), with a bad magic or end of text, cut short in its
//!   magic, and compressed but cut short; a world's file as it is, but for a NUL in its first
//!   0x100 bytes and a first byte of no DCL mode (MAGIC_COPY); a name no file has; "". Now and
//!   then save0.tmp is a read-only file of the world, so that compress and decompress make
//!   save1.tmp;
//! - saves-guid, saves-guid-or-null: a GUID, the saved game's (of the saves-path before it) or
//!   another, or (the second) none;
//! - saves-out: where decompress and compress put the temporary file: none, mostly, a world's
//!   file, a new name or "";
//! - saves-name: a save's path: without a dot, with one, a world's file's, "" and one too long
//!   for a file of the world;
//! - saves-temp: the temporary file (its first 0x40 bytes): no name, also with bytes after its
//!   NUL, a world file's name, a name no file has, a directory's;
//! - saves-data: the buffer that implode gives the write callback, 0x1000 bytes of its output
//!   (random bytes, as compressed data is);
//! - saves-unit (a global): the main screen's unit, which a load centres the map on: none, or one
//!   (as far as its place, 0x30 bytes) on a map's tile;
//! - saves-count: a callback's &size: 0, 1, 7, 0x800, 0x1000 or any up to it, as large as its
//!   buffer (buffer:0x1000, saves-data);
//! - saves-streams: a callback's streams, the file a save reads and the one it writes
//!   (files::read_stream and write_stream), and a CRC;
//! - saves-vtable (a global): the vtable of an object that the global starts, random words with
//!   record_size at its record size's slot (0x10): the network game's queue's, which save_size
//!   asks;
//! - saves-popup (a global): the global keeps its path's first dword, and the popup that
//!   get_popup_form's stub gives (POPUP_FORM) is an object whose vtable has thiscall6 at its text
//!   slot (0x170).

use crate::{d, string};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::consts::POPUP_FORM;
use civ3_gen_stubs::files_stubs::{ATTR_ARCHIVE, ATTR_DIRECTORY, ATTR_NORMAL, ATTR_READONLY, F_ATTR, F_NAME, F_SIZE, F_SIZE_HIGH, FILE_SIZE, NAME_CAPACITY, NFILES};
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::files::{self, World};

const GUID: usize = 16;
// The temporary file's bytes: its first, which hold its name, as the functions touch no others
// (the game's has 0x400).
const TEMP_SIZE: usize = 0x40;
const STREAMS_SIZE: i64 = 0xC;
// The popup's vtable slot that a failed save's message is set with. The popup's size as far as
// popup_show's stub reaches (the button that closed it, at 0x1fd8): a smaller object at the end
// of the room would have the stub write past it.
const POPUP_TEXT: i64 = 0x170;
const POPUP_SLOTS: i64 = 0x60;
const POPUP_SIZE: i64 = 0x1FDC;

#[derive(Clone, Copy)]
struct Save {
    major: i32,
    minor: Option<i32>,
    guid: bool,
    magic: &'static [u8],
    mark: u8,
    compressed: bool,
    /// Keeps that many bytes of the file; `usize::MAX` the whole of it.
    cut: usize,
}

const fn save(major: i32, minor: Option<i32>, guid: bool, magic: &'static [u8], mark: u8, compressed: bool, cut: usize) -> Save {
    Save { major, minor, guid, magic, mark, compressed, cut }
}

const WHOLE: usize = usize::MAX;
const SAVES: [Save; 10] = [
    save(0x18, Some(0x0A), true, b"CIV3\0", 0x1A, true, WHOLE),
    save(0x18, Some(0x0A), true, b"CIV3\0", 0x1A, false, WHOLE),
    save(0x0D, None, false, b"CIV3\0", 0x1A, false, WHOLE),
    save(0x10, None, false, b"CIV3\0", 0x1A, false, WHOLE),
    save(0x11, Some(0x01), false, b"CIV3\0", 0x1A, false, WHOLE),
    save(0x11, Some(0x06), false, b"CIV3\0", 0x1A, false, WHOLE),
    save(0x18, Some(0x0A), true, b"CIV2\0", 0x1A, false, WHOLE),
    save(0x18, Some(0x0A), true, b"CIV3\0", 0x1B, false, WHOLE),
    save(0x18, Some(0x0A), true, b"CIV3\0", 0x1A, false, 3),
    save(0x18, Some(0x0A), true, b"CIV3\0", 0x1A, true, 9),
];
// After them: a world's file as it is, a name no file has, "". The original's loader copies the
// magic, as far as the view's first NUL, into a buffer of 0x100 bytes of its frame, which a longer
// run overflows into the temporary file's name and on (civ3/game/save.cpp): the files have a NUL
// in their first 0x100 bytes, and zeros past their end. A world's file as it is starts with no
// DCL mode (2 and up), which explode refuses at once: explode over random bytes can write over the
// callbacks' pointers in its work buffer, which the two sides hold as different addresses (the
// copy's and the game's), so that its next call fails otherwise on each.
const MAGIC_COPY: i64 = 0x100;
const PATHS: usize = SAVES.len() + 3;
// A name a world's file gives, in OUTS and NAMES.
const FILE: &[u8] = b"file";
// The edge before them is none, mostly.
const OUTS: [&[u8]; 3] = [FILE, b"o.sav", b""];
const NAMES: [&[u8]; 5] = [b"s", b"t.sav", FILE, b"", b"a long name for a save"];
const COUNTS: [i64; 5] = [0, 1, 7, 0x800, 0x1000];
// The bytes of implode's buffer that the write callback writes, at most.
const DATA_BYTES: usize = 0x1000;
// A unit's bytes as far as its place, and its place (unit.h).
const UNIT_BYTES: usize = 0x30;
const UNIT_X: usize = 0x24;
// The record size's slot of a DataIO's vtable.
const RECORD_SIZE: i64 = 0x10;
const DATAIO_SLOTS: i64 = 5;

#[derive(Default)]
struct Bits {
    out: Vec<u8>,
    acc: u32,
    n: u32,
}

impl Bits {
    fn put(&mut self, value: u32, bits: u32) {
        self.acc |= (value & ((1 << bits) - 1)) << self.n;
        self.n += bits;
        while self.n >= 8 {
            self.out.push(self.acc as u8);
            self.acc >>= 8;
            self.n -= 8;
        }
    }
}

/// `data` as a compressed stream of binary literals (the module's doc).
fn implode(data: &[u8], dict_bits: u8) -> Vec<u8> {
    let mut w = Bits::default();
    for b in data {
        w.put(0, 1);
        w.put(*b as u32, 8);
    }
    w.put(1, 1);
    w.put(0, 7);
    w.put(0xFF, 8);
    let mut out = vec![0, dict_bits];
    out.extend(&w.out);
    if w.n != 0 {
        out.push(w.acc as u8);
    }
    // And a byte after the end, as implode's output has, which explode's bit buffer reads ahead
    // into.
    out.push(0);
    out
}

fn save_bytes(rng: &mut Random, spec: &Save, guid: &[u8]) -> Vec<u8> {
    let mut data = spec.magic.to_vec();
    data.push(spec.mark);
    data.extend(spec.major.to_le_bytes());
    if let Some(minor) = spec.minor {
        data.extend(minor.to_le_bytes());
    }
    if spec.guid {
        data.extend(guid);
    }
    let n = rng.randrange_to(0x40) as usize;
    data.extend(rng.randbytes(n));
    if spec.compressed {
        let bits = rng.choice(&[4, 5, 6]);
        data = implode(&data, bits);
    }
    data.truncate(spec.cut);
    data
}

/// The world's records that hold a file (not a directory).
fn files_of(w: &World) -> Vec<usize> {
    w.files.iter().enumerate().filter(|(_, f)| f.1 != 0 && f.1 & ATTR_DIRECTORY == 0).map(|(i, _)| i).collect()
}

/// Gives the world's record i bytes (as many as its room holds), a name or attributes: each stays
/// as it is for None, and its attributes are written back whichever.
pub fn set_file(st: &mut State, w: &mut World, i: usize, data: Option<&[u8]>, name: Option<&'static [u8]>, attr: Option<i64>) {
    let rec = w.fs + i as i64 * FILE_SIZE;
    let (at, _, cap) = w.records[i];
    let (_, mut a, mut size) = w.files[i];
    if let Some(data) = data {
        let n = data.len().min(cap as usize);
        // The rest of its room zeros, as a view has them past a file's end: reserve's are.
        st.reserve(at, cap as usize)[..n].copy_from_slice(&data[..n]);
        size = n as i64;
        st.write32(rec + F_SIZE, size);
        st.write(rec + F_SIZE_HIGH, &[0; 4]);
        if a == 0 || a & ATTR_DIRECTORY != 0 {
            a = ATTR_NORMAL;
        }
        w.records[i] = (at, size, cap);
    }
    if let Some(name) = name {
        w.files[i].0 = name.into();
        st.write(rec + F_NAME, &crate::ljust(name, NAME_CAPACITY));
    }
    if let Some(attr) = attr {
        a = attr;
    }
    st.write32(rec + F_ATTR, a);
    w.files[i].1 = a;
    w.files[i].2 = size;
}

fn path(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut World, edge: Option<usize>, ctx: &mut Ctx) -> Result<i64, GenError> {
    let mut e = match edge {
        Some(e) => e,
        None => {
            let all: Vec<usize> = (0..PATHS).collect();
            rng.choices_weighted(&all, &[6.0, 3.0, 1.0, 1.0, 2.0, 1.0, 1.0, 1.0, 1.0, 2.0, 2.0, 1.0, 1.0], 1)[0]
        }
    };
    let guid = rng.randbytes(GUID);
    ctx.set(Guid(guid.clone()));
    let mut held = files_of(w);
    let nfiles = NFILES as usize;
    // The temporary file's first name taken now and then by a read-only file, which fopen cannot
    // open for writing.
    if w.files.len() > 1 && rng.random() < 0.25 {
        let mut free: Vec<usize> = (0..nfiles).filter(|i| w.files[*i].1 == 0).collect();
        if free.is_empty() {
            free = (0..nfiles).collect();
        }
        let i = rng.choice(&free);
        set_file(st, w, i, None, Some(b"save0.tmp"), Some(ATTR_ARCHIVE | ATTR_READONLY));
        held = files_of(w);
    }
    if let Some(spec) = SAVES.get(e) {
        let data = save_bytes(rng, spec, &guid);
        let room: Vec<usize> = (0..nfiles).filter(|i| w.records[*i].2 >= data.len() as i64 && &*w.files[*i].0 != b"save0.tmp").collect();
        if !room.is_empty() {
            let i = rng.choice(&room);
            set_file(st, w, i, Some(&data), None, None);
            return string(rng, lay, st, &w.files[i].0);
        }
        e = SAVES.len();
    }
    if e == SAVES.len() && !held.is_empty() {
        let i = rng.choice(&held);
        let (at, size, _) = w.records[i];
        if size != 0 {
            let first = rng.randrange(2, 256) as u8;
            st.write(at, &[first]);
            let nul = rng.randrange(1, 2i64.max(size.min(MAGIC_COPY)));
            st.write(at + nul, &[0]);
        }
        return string(rng, lay, st, &w.files[i].0);
    }
    let s = if e == SAVES.len() + 2 { b"" as &[u8] } else { rng.choice(&[b"none" as &[u8], b"z.zz"]) };
    string(rng, lay, st, s)
}

/// A name: a world's file's for FILE, else the bytes.
fn named(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &World, s: &[u8]) -> Result<i64, GenError> {
    if s != FILE {
        return string(rng, lay, st, s);
    }
    let held = files_of(w);
    if held.is_empty() {
        return string(rng, lay, st, b"none");
    }
    let i = rng.choice(&held);
    string(rng, lay, st, &w.files[i].0)
}

fn temp(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &World, edge: Option<usize>) -> Result<i64, GenError> {
    let e = match edge {
        Some(e) => e,
        None => rng.choices_weighted(&[0, 1, 2, 3, 4], &[6.0, 2.0, 2.0, 1.0, 1.0], 1)[0],
    };
    // A name and zeros after it, or the driver's fill's random bytes.
    let mut data = Sparse::new(TEMP_SIZE);
    if e == 1 {
        data.put(0, &[0]);
    } else if e >= 2 {
        let held = files_of(w);
        let dirs: Vec<usize> = w.files.iter().enumerate().filter(|(_, f)| f.1 & ATTR_DIRECTORY != 0).map(|(i, _)| i).collect();
        let s: &[u8] = if e == 2 && !held.is_empty() {
            &w.files[rng.choice(&held)].0
        } else if e == 4 && !dirs.is_empty() {
            &w.files[rng.choice(&dirs)].0
        } else {
            b"save3.tmp"
        };
        crate::put_string(&mut data, 0, s);
        if rng.random() >= 0.5 {
            let after = s.len() + 1;
            data.put(after, &vec![0; TEMP_SIZE - after]);
        }
    } else {
        data.put(0, &[0; TEMP_SIZE]);
    }
    let a = lay.place(rng, TEMP_SIZE as i64, 0)?;
    st.write_sparse(a, &data);
    Ok(a)
}

/// "guid": the saved game's, of the saves-path before it.
struct Guid(Vec<u8>);

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    // The saves' code allocates its buffers and records unchecked: the game would crash where an
    // allocation failed.
    cx.ctx.allocations_hold = true;
    let a = match k.base {
        "saves-guid" | "saves-guid-or-null" => {
            let e = match edge {
                Some(e) => e,
                None if k.base == "saves-guid" => cx.rng.choices_weighted(&[0, 1], &[3.0, 2.0], 1)[0],
                None => cx.rng.choices_weighted(&[0, 1, 2], &[3.0, 2.0, 2.0], 1)[0],
            };
            if e == 2 {
                return Ok(Val::Int(0));
            }
            let kept = cx.ctx.get::<Guid>().map(|g| &g.0);
            let mut g = match kept {
                Some(k) => k.clone(),
                None => cx.rng.randbytes(GUID),
            };
            if e == 1 {
                for (i, b) in g.iter_mut().enumerate() {
                    if i as i64 == cx.rng.randrange_to(GUID as i64) {
                        *b ^= 1 << cx.rng.randrange_to(8);
                    }
                }
                if kept == Some(&g) {
                    g[0] ^= 1;
                }
            }
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, GUID as i64, al)?;
            cx.st.write(a, &g);
            a
        }
        "saves-unit" => {
            let none = match edge {
                Some(e) => e == 0,
                None => cx.rng.random() < 0.2,
            };
            if none {
                return Ok(Val::Int(0));
            }
            let mut unit = Sparse::new(UNIT_BYTES);
            let x = cx.rng.randrange_step(0, 200, 2);
            let y = cx.rng.randrange_to(100);
            unit.put_u32(UNIT_X, x);
            unit.put_u32(UNIT_X + 4, y);
            let a = cx.lay.place(cx.rng, UNIT_BYTES as i64, 0)?;
            cx.st.write_sparse(a, &unit);
            cx.st.mark_reached(
                Where::Name("g:current_unit".to_owned()),
                "a game loaded during another's play (the game menu's Load), whose screen has a unit selected, which the load clears (load_game, 0x005920e0)",
                4,
            );
            a
        }
        "saves-data" => {
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, DATA_BYTES as i64, al)?;
            let data = cx.rng.randbytes(DATA_BYTES);
            cx.st.write(a, &data);
            a
        }
        "saves-count" => {
            let e = match edge {
                Some(e) => e,
                None => cx.rng.randrange_to(COUNTS.len() as i64 + 1) as usize,
            };
            let n = if e < COUNTS.len() { COUNTS[e] } else { cx.rng.randrange_to(0x1001) };
            let a = cx.lay.place(cx.rng, 4, 0)?;
            cx.st.write32(a, n);
            a
        }
        // The vtables' other slots and the popup's other bytes are the driver's fill.
        "saves-vtable" => {
            let vtable = cx.lay.place(cx.rng, 4 * DATAIO_SLOTS, 0)?;
            cx.st.write32(vtable + RECORD_SIZE, cx.guests["record_size"].entry());
            vtable
        }
        "saves-popup" => {
            let vtable = cx.lay.place(cx.rng, 4 * POPUP_SLOTS, 0)?;
            cx.st.write32(vtable + POPUP_TEXT, cx.guests["thiscall6"].entry());
            let at = cx.lay.place(cx.rng, POPUP_SIZE, 0)?;
            cx.st.write32(at, vtable);
            cx.st.write32(POPUP_FORM, at);
            // The global's first dword: the script's path, which the popups are given, starts
            // "text" (the game's text\script.txt).
            u32::from_le_bytes(*b"text") as i64
        }
        _ => {
            let w = cx.world.as_deref_mut().expect("a saved game's kind has the stdio world");
            match k.base {
                "saves-path" => path(cx.rng, cx.lay, cx.st, w, edge, cx.ctx)?,
                "saves-out" => {
                    let e = match edge {
                        Some(e) => e,
                        None => cx.rng.choices_weighted(&[0, 1, 2, 3], &[6.0, 2.0, 2.0, 1.0], 1)[0],
                    };
                    if e == 0 { 0 } else { named(cx.rng, cx.lay, cx.st, w, OUTS[e - 1])? }
                }
                "saves-name" => {
                    let e = match edge {
                        Some(e) => e,
                        None => cx.rng.choices_weighted(&[0, 1, 2, 3, 4], &[3.0, 3.0, 3.0, 1.0, 1.0], 1)[0],
                    };
                    named(cx.rng, cx.lay, cx.st, w, NAMES[e])?
                }
                "saves-temp" => temp(cx.rng, cx.lay, cx.st, w, edge)?,
                _ => {
                    // saves-streams: the save's streams as it opened them, the file it reads
                    // ("rb") and the one it writes ("wb"), as the C runtime's own streams; any
                    // other stream has a handle and a buffer that no stream the game opened has.
                    let e = match edge {
                        Some(e) => e,
                        None => cx.rng.choices_weighted(&[0, 1, 2, 3], &[6.0, 1.0, 1.0, 1.0], 1)[0],
                    };
                    let out = files::write_stream(cx.rng, cx.lay, cx.st, w, false)?;
                    let any = cx.rng.randrange_to(0x400);
                    let n = cx.rng.choice(&[0, 1, 0x40, any]) as usize;
                    let data = cx.rng.randbytes(n);
                    let src = files::read_stream(cx.rng, cx.lay, cx.st, w, &data, Some(out))?;
                    let a = cx.lay.place(cx.rng, STREAMS_SIZE, 0)?;
                    let crc = if e != 3 { cx.rng.getrandbits(32) } else { M32 };
                    let bytes = cx.st.reserve(a, 12);
                    bytes[0..4].copy_from_slice(&d(src));
                    bytes[4..8].copy_from_slice(&d(out));
                    bytes[8..12].copy_from_slice(&d(crc));
                    a
                }
            }
        }
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "saves",
        kinds: vec![
            KindDecl::new("saves-path", PATHS as i64).files(),
            KindDecl::new("saves-guid", 2),
            KindDecl::new("saves-guid-or-null", 3),
            KindDecl::new("saves-out", OUTS.len() as i64 + 1).files(),
            KindDecl::new("saves-name", NAMES.len() as i64).files(),
            KindDecl::new("saves-temp", 5).files(),
            KindDecl::new("saves-count", COUNTS.len() as i64 + 1),
            KindDecl::new("saves-streams", 4).files(),
            KindDecl::new("saves-popup", 1).guests(&[("thiscall6", None)]),
            KindDecl::new("saves-vtable", 1).guests(&[("record_size", None)]),
            KindDecl::new("saves-data", 1),
            KindDecl::new("saves-unit", 2),
        ],
        // The saved game before its GUID; then the save's body's kinds (save_body.rs), which share
        // the slot: the way before the body, which goes by it.
        looping: Some(Loop::Order(&[
            "saves-path", "saves-guid", "saves-guid-or-null", "saves-out", "saves-name", "saves-temp", "saves-data", "saves-count", "saves-streams", "saves-popup", "saves-vtable",
            "saves-unit", "save-body-way", "save-players", "save-animator", "save-tutorial", "save-body",
        ])),
        value: Some(value),
        ..Module::default()
    }
}
