//! jgl.dll's palette object (jgl/include/jgl/palette.h, vtable 0x10068938, jgl/palette.cpp):
//!
//! - jgl-palette: a palette of 0x820 bytes, live (in the list of objects). graphsy's slot 0x78
//!   (0x1003bf80) makes it with operator new and the constructor (0x1003cee0), which sets its
//!   vtable, the dword at +8 and the serial numbers to 0, and its holder: the exe's engine
//!   palette that asks for it (civ3/engine/drawing.cpp, palette_make: slot 0x78 of its own
//!   address), whose jgl_palette (+4) keeps it. The entries' change (0x1003cfb0, of the
//!   default palette, slot 0x04, and of the entries' setter, slot 0x14) draws a new serial
//!   number: the linear congruential step (0x10001580) of a seed from QueryPerformanceCounter,
//!   its 15 bits r scaled to 0xFFFF (0x100015b0) and truncated by _ftol, which is 2r - 1,
//!   drawn again while 0: an odd number from 1 to 65533, or 0 before the first change and
//!   after slot 0x08's reset (0x1003cfa0, which sets both serial numbers to 0 and keeps the
//!   tables). The draw then rebuilds the tables (0x1003d000), unless they were built for the
//!   serial number it drew, which keeps an earlier build's; slot 0x18 only gives them. So a
//!   live palette has its tables' serial number: the tables of its entries, or of an earlier
//!   build's. The others are the rebuild's, the draw's and slot 0x04's (`State`). The
//!   entries' red, green and blue are any bytes (the setter copies its caller's); the rest of
//!   the object (the flags of each entry, the counter) is the fill, which nothing of it
//!   decides on.
//! - jgl-palette-or-null: that, or none: a sprite's palette is null until slot 0x10 sets it
//!   (the constructor's, 0x10007e80), and the exe gives one of its engine palette's jgl
//!   palette, null where that has made none (civ3/engine/sprites.cpp's `palette`).
//! - jgl-palette-memory: the new block of 0x820 bytes that the constructor is called on, the
//!   heap's bytes: zeros, as jgl's heap gives them (docs/re/departures.md, "jgl.dll's new
//!   blocks").
//! - jgl-holder: the engine palette that the constructor is given, as graphsy's slot 0x78 is
//!   (8 bytes: the exe's vtable, and its jgl_palette, which the constructor's caller sets to
//!   the palette after it); for a sprite's constructor, the engine sprite's field that keeps
//!   the jgl sprite (civ3/engine/sprites.cpp, graphsy slot 0x80 of `&s.jgl_sprite()`); for a
//!   surface's, the engine surface that graphsy's slot 0x7c (0x1003bff0) is given, whose
//!   jgl_surface (+4) the destructor clears.
//! - jgl-index, jgl-count: the first entry and the count of the entries' getter and setter
//!   (slots 0x10 and 0x14): the exe's calls pass 0 and 0x40 or 0x100 (civ3/engine/animation.cpp,
//!   flc.cpp, shade_tables.cpp) and the engine palette's set (civ3/engine/drawing.cpp,
//!   palette_set_quads) its caller's, the PCX read's (civ3/engine/pcx.cpp), within the 256
//!   entries: of those, the first entries (0 and 0x40) and counts (2, 0x10, 0x40 and 0x100)
//!   that real games give.
//! - jgl-rgb-out, jgl-rgb-in: the entries' RGB triples, 3 bytes for each of the count, out of
//!   the getter and into the setter (any bytes).
//! - jgl-quads: the 256 RGBQUADs that the colour table (0x1003d3a0) writes: a surface's colours
//!   (+0xac), its only caller's (slot 0xec, 0x10001ca0).
//! - jgl-seed: the seed of the draw (0x100015b0), the local of its only caller (0x1003cfb0),
//!   the performance counter's low dword, any value; jgl-random-limit its limit, 0xFFFF there.
//! - jgl-gdi-palette: the GDI palette global (0x10070f44), 0 or a handle: 0x1003d220 sets it
//!   to what CreatePalette gives (0 where that fails) and 0x1003d350 deletes it and sets 0.

use crate::common::{block, live, vtable};
use civ3_gen::args::Val;
use civ3_gen::harness::{image_place, GenError};
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_world::cx::Cx;

// jgl/include/jgl/palette.h.
pub const SIZE: i64 = 0x820;
pub const VTABLE: i64 = 0x10068938;
const LOGPALETTE: usize = 0x8;
const ENTRIES: usize = 0xc;
const RGB555: usize = 0x40c;
const RGB565: usize = 0x60c;
const HOLDER: usize = 0x80c;
const SERIAL: usize = 0x810;
const TABLES_SERIAL: usize = 0x814;
const COUNT: usize = 256;
/// The engine palette's bytes that its jgl palette is kept at (civ3/include/civ3/engine/flc.h).
const ENGINE_PALETTE: i64 = 8;
const ENGINE_JGL_PALETTE: i64 = 4;

/// The slots of a palette's vtable, each the copy of its method.
pub const SLOTS: [(i64, &str); 9] = [
    (0x00, "palette_object_delete"), (0x04, "palette_reset"), (0x08, "palette_invalidate"), (0x0c, "palette_animate"),
    (0x10, "palette_get_entries"), (0x14, "palette_set_entries"), (0x18, "palette_rgb555_table"),
    (0x1c, "palette_rgb565_table"), (0x20, "palette_entry_rgb"),
];

/// The kinds and their edge cases. jgl-palette's: those of `state`, the rebuild's last a
/// serial number of 0xFFFD.
pub const KINDS: [(&str, i64); 11] = [
    ("jgl-palette", 5), ("jgl-palette-or-null", 2), ("jgl-palette-memory", 1), ("jgl-holder", 1), ("jgl-index", 3),
    ("jgl-count", 3), ("jgl-rgb-out", 1), ("jgl-rgb-in", 1), ("jgl-quads", 1), ("jgl-seed", 3), ("jgl-random-limit", 1),
];
pub const GDI_KINDS: [(&str, i64); 1] = [("jgl-gdi-palette", GDI_PALETTES.len() as i64)];

/// The GDI palette's handles: none, and the one the start-up's make gives, the HLE's first
/// GDI object after its stock objects (hle/src/gdi32.cpp, new_object counts from 0x04010000
/// by 4), as real games have it.
const GDI_PALETTES: [i64; 2] = [0, 0x0401001c];

/// A serial number that 0x1003cfb0 can draw: 2r - 1 of a step's 15 bits r, but 0.
fn serial(rng: &mut Random) -> i64 {
    2 * rng.randint(1, 0x7FFF) - 1
}

/// The tables that the rebuild makes of `entries` (red, green, blue each), as
/// jgl/palette.cpp does.
fn tables(data: &mut Sparse, entries: &[[u8; 3]]) {
    for (k, [red, green, blue]) in entries.iter().map(|e| e.map(i64::from)).enumerate() {
        data.put_le(RGB555 + 2 * k, (red >> 3) << 10 | (green >> 3) << 5 | blue >> 3, 2);
        data.put_le(RGB565 + 2 * k, (red >> 3) << 11 | (green >> 2) << 5 | blue >> 3, 2);
    }
}

fn entries(rng: &mut Random) -> Vec<[u8; 3]> {
    (0..COUNT).map(|_| [0, 0, 0].map(|_: u8| rng.getrandbits(8) as u8)).collect()
}

/// The engine palette that keeps `palette` (jgl-holder's): its jgl_palette at +4.
fn engine_palette(cx: &mut Cx, palette: i64) -> Result<i64, GenError> {
    let holder = block(cx, ENGINE_PALETTE)?;
    cx.st.write32(holder + ENGINE_JGL_PALETTE, palette);
    Ok(holder)
}

/// A palette's serial number and tables as a function sees them.
enum State {
    /// Live, after a change: the tables of its entries, built for its serial number.
    Current,
    /// Live, its serial number drawn again by its last change: the tables of an earlier
    /// build, which the rebuild kept.
    Stale,
    /// The rebuild's (0x1003d000, called only by the serial number's draw, after it): a new
    /// serial number (the first, 1, for `first`) over another's tables.
    Drawn { first: bool },
    /// The rebuild's: the serial number drawn again, which it leaves.
    DrawnAgain,
    /// The rebuild's after slot 0x04's reset: tables built for 0, of the last build where
    /// `built` (a live palette's), else none (a new one's).
    AfterReset { built: bool },
    /// The draw's (0x1003cfb0) after slot 0x04's reset (its slot 0x08, 0x1003cfa0): both
    /// serial numbers 0, the tables of the last build where `built`; and slot 0x04's of a new
    /// palette, never built.
    Invalidated { built: bool },
}

enum Tables {
    Current,
    Earlier,
    None,
}

/// The state of the palette that `cx`'s function is given (the module's doc): only the
/// rebuild sees a serial number other than its tables', in its draw's call; only the draw
/// one reset (0x1003d090's slot 0x08, then the default entries); and only slot 0x04 a new
/// palette, before its first change: the constructor's only caller is graphsy's slot 0x78
/// (0x1003bfba), and the exe's palette_make (civ3/engine/drawing.cpp), its only caller,
/// calls slot 0x04 on the new palette next. Every other function sees live palettes.
fn state(cx: &mut Cx, edge: Option<usize>) -> State {
    let pick = |cx: &mut Cx, n: usize| edge.map_or_else(|| cx.rng.randrange_to(n as i64) as usize, |e| e % n);
    let function = cx.ctx.function.clone();
    match function.as_str() {
        "palette_update_tables" => match pick(cx, 6) {
            0 => State::Drawn { first: true },
            1 | 4 => State::Drawn { first: false },
            2 => State::DrawnAgain,
            3 => State::AfterReset { built: true },
            _ => State::AfterReset { built: false },
        },
        "palette_renew" => match pick(cx, 5) {
            0 | 4 => State::Current,
            1 => State::Stale,
            2 => State::Invalidated { built: true },
            _ => State::Invalidated { built: false },
        },
        "palette_reset" => match pick(cx, 4) {
            0 | 3 => State::Current,
            1 => State::Stale,
            _ => State::Invalidated { built: false },
        },
        _ if pick(cx, 4) == 1 => State::Stale,
        _ => State::Current,
    }
}

/// A live palette at a place of the state, as the module's doc says the game leaves it.
pub fn palette(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    vtable(cx, VTABLE, &SLOTS);
    let a = block(cx, SIZE)?;
    let mut data = Sparse::new(SIZE as usize);
    data.put_u32(0, image_place(VTABLE));
    data.put_u32(LOGPALETTE, 0);
    let now = entries(cx.rng);
    for (k, e) in now.iter().enumerate() {
        data.put(ENTRIES + 4 * k, e);
    }
    // What the palette's serial number and tables are (the module's doc).
    let (new, old, tables_of) = match state(cx, edge) {
        State::Current => {
            let s = serial(cx.rng);
            (s, s, Tables::Current)
        }
        State::Stale => {
            let s = serial(cx.rng);
            (s, s, Tables::Earlier)
        }
        State::Drawn { first } => {
            let new = if edge == Some(4) { 0xFFFD } else { serial(cx.rng) };
            let old = loop {
                let s = serial(cx.rng);
                if s != new {
                    break s;
                }
            };
            (if first { 1 } else { new }, old, Tables::Earlier)
        }
        State::DrawnAgain => {
            let s = serial(cx.rng);
            (s, s, Tables::Earlier)
        }
        State::AfterReset { built } => (serial(cx.rng), 0, if built { Tables::Earlier } else { Tables::None }),
        State::Invalidated { built: true } => (0, 0, Tables::Earlier),
        State::Invalidated { built: false } => {
            // A new palette's entries are the heap's zeros until slot 0x04 sets them.
            data.put(ENTRIES, &vec![0; 4 * COUNT]);
            (0, 0, Tables::None)
        }
    };
    match tables_of {
        Tables::Current => tables(&mut data, &now),
        // An earlier build's, of other entries; a palette never built holds what the heap
        // gave the object, zeros.
        Tables::Earlier => tables(&mut data, &entries(cx.rng)),
        Tables::None => data.put(RGB555, &vec![0; HOLDER - RGB555]),
    }
    data.put_u32(SERIAL, new);
    data.put_u32(TABLES_SERIAL, old);
    data.put_u32(HOLDER, engine_palette(cx, a)?);
    cx.st.write_sparse(a, &data);
    live(cx, a);
    Ok(a)
}

/// The pixel of `index` that slot 0x18 (the RGB555 table) gives for the palette at
/// `palette` of the state: of its entries where the tables are rebuilt (the serial numbers
/// differ), else of the tables it has; None where the state has neither.
pub fn rgb555(cx: &mut Cx, palette: i64, index: i64) -> Option<i64> {
    let serial = cx.st.read_word32(palette + SERIAL as i64)?;
    let built = cx.st.read_word32(palette + TABLES_SERIAL as i64)?;
    if serial == built {
        let t = cx.st.read_written(palette + (RGB555 as i64) + 2 * index, 2)?;
        return Some(i64::from(u16::from_le_bytes([t[0], t[1]])));
    }
    let e = cx.st.read_written(palette + (ENTRIES as i64) + 4 * index, 3)?;
    let [red, green, blue] = [e[0], e[1], e[2]].map(i64::from);
    Some((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3)
}

/// The entries' getter's and setter's first entries and counts that real games give (the
/// record, ranges.bin), within the 256 entries.
const FIRSTS: [i64; 2] = [0, 0x40];
const COUNTS: [i64; 4] = [2, 0x10, 0x40, 0x100];

/// jgl-index and jgl-count of a state: the first entry, then the count from it.
#[derive(Clone, Copy)]
struct Range {
    first: i64,
    count: i64,
}

fn range(cx: &mut Cx) -> Range {
    if let Some(r) = cx.ctx.get::<Range>() {
        return *r;
    }
    let first = cx.rng.choice(&FIRSTS);
    let counts: Vec<i64> = COUNTS.into_iter().filter(|n| first + n <= 0x100).collect();
    let r = Range { first, count: cx.rng.choice(&counts) };
    cx.ctx.set(r);
    r
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match base {
        "jgl-palette" => palette(cx, edge)?,
        "jgl-palette-or-null" => match edge {
            Some(0) => 0,
            Some(_) => palette(cx, None)?,
            None if cx.rng.random() < 0.25 => 0,
            None => palette(cx, None)?,
        },
        "jgl-palette-memory" => {
            let a = block(cx, SIZE)?;
            cx.st.write(a, &vec![0; SIZE as usize]);
            a
        }
        "jgl-holder" => block(cx, ENGINE_PALETTE)?,
        "jgl-index" => {
            if let Some(e) = edge {
                cx.ctx.set([Range { first: 0, count: 0x100 }, Range { first: 0x40, count: 2 }, Range { first: 0, count: 2 }][e]);
            }
            range(cx).first
        }
        "jgl-count" => {
            if let Some(e) = edge {
                let first = range(cx).first;
                cx.ctx.set(Range { first, count: [0x100 - first, 2, 0x10][e] });
            }
            range(cx).count
        }
        "jgl-rgb-out" => {
            let n = 3 * range(cx).count;
            block(cx, n.max(1))?
        }
        "jgl-rgb-in" => {
            let n = 3 * range(cx).count;
            let a = block(cx, n.max(1))?;
            let bytes = cx.rng.randbytes(n as usize);
            cx.st.write(a, &bytes);
            a
        }
        "jgl-quads" => block(cx, 4 * COUNT as i64)?,
        "jgl-seed" => {
            let a = block(cx, 4)?;
            let v = match edge {
                Some(e) => [0, 0xFFFFFFFF, 0x80000000][e],
                None => cx.rng.getrandbits(32),
            };
            cx.st.write32(a, v);
            a
        }
        "jgl-random-limit" => 0xFFFF,
        "jgl-gdi-palette" => match edge {
            Some(e) => GDI_PALETTES[e],
            None => cx.rng.choice(&GDI_PALETTES),
        },
        other => unreachable!("no jgl palette kind {other}"),
    }))
}
