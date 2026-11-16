//! jgl.dll's palette object (jgl/include/jgl/palette.h, vtable 0x10068938), as the
//! tables' rebuild (palette_update_tables, 0x1003d010) finds it:
//!
//! - jgl-palette: a palette of 0x820 bytes. graphsy's slot 0x78 (0x1003bf80) makes it with
//!   operator new and the constructor (0x1003cee0), which sets its vtable, the dword at +8
//!   and the serial numbers to 0. Its only caller, the entries' change (0x1003cfb0, from the
//!   default palette, slot 4 (0x1003d090), and the entries' setter, slot 0x14
//!   (0x1003d1d0)), first draws a new serial number: the game's linear congruential step
//!   (0x10001580) of a seed from QueryPerformanceCounter, its 15 bits r scaled to 0xFFFF
//!   (0x100015b0) and truncated by _ftol, which is 2r - 1, drawn again while 0: an odd
//!   number from 1 to 65533. The tables were built for 0 (never since the constructor, or
//!   since slot 8's reset, 0x1003cfa0, which keeps the old tables) or for an earlier serial
//!   number, which the new draw can give again: then the tables are those of the entries of
//!   that earlier build, which the rebuild keeps. The entries' red, green and blue are any
//!   bytes (the setter copies its caller's); the rest of the object (the flags of each entry,
//!   its holder and the counter) is the fill, which the rebuild does not read.
//! - jgl-gdi-palette: the GDI palette global (0x10070f44), 0 or a handle: 0x1003d220 sets it
//!   to what CreatePalette gives (0 where that fails) and 0x1003d350 deletes it and sets 0.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{image_place, GenError};
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

// jgl/include/jgl/palette.h.
pub const SIZE: i64 = 0x820;
pub const VTABLE: i64 = 0x10068938;
const LOGPALETTE: usize = 0x8;
const ENTRIES: usize = 0xc;
const RGB555: usize = 0x40c;
const RGB565: usize = 0x60c;
const SERIAL: usize = 0x810;
const TABLES_SERIAL: usize = 0x814;
const COUNT: usize = 256;

/// The kind's edge cases (the module's doc): tables never built, with the first serial
/// number; the last serial number over another's tables; a serial number drawn again,
/// whose stale tables stay; and tables of 0 after slot 8's reset, which kept the old ones.
const EDGES: i64 = 4;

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

/// The palette at a place of the state, as the module's doc says the game leaves it.
fn palette(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let mut data = Sparse::new(SIZE as usize);
    data.put_u32(0, image_place(VTABLE));
    data.put_u32(LOGPALETTE, 0);
    let now = entries(cx.rng);
    for (k, e) in now.iter().enumerate() {
        data.put(ENTRIES + 4 * k, e);
    }
    // 0: never built; 1: another serial number's; 2: this one's, drawn again; 3: reset.
    let built = match edge {
        Some(e) => e,
        None => match cx.rng.randrange_to(20) {
            0..=2 => 0,
            3..=5 => 2,
            6 => 3,
            _ => 1,
        },
    };
    let new = match edge {
        Some(0) => 1,
        Some(1) => 0xFFFD,
        _ => serial(cx.rng),
    };
    let old = match built {
        0 | 3 => 0,
        2 => new,
        _ => loop {
            let s = serial(cx.rng);
            if s != new {
                break s;
            }
        },
    };
    // The entries of an earlier build, whose tables a draw of the same serial number or
    // slot 8's reset left; a palette that has none holds what the heap gave the object.
    if built != 0 {
        tables(&mut data, &entries(cx.rng));
    }
    data.put_u32(SERIAL, new);
    data.put_u32(TABLES_SERIAL, old);
    let a = cx.lay.place(cx.rng, SIZE, 4)?;
    cx.st.write_sparse(a, &data);
    Ok(a)
}

/// The GDI palette's handles: none, and two of the HLE's GDI objects', which count from
/// 0x04010000 by 4 (hle/src/gdi32.cpp, new_object), after its stock objects.
const GDI_PALETTES: [i64; 3] = [0, 0x04010014, 0x04010128];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    match k.base {
        "jgl-palette" => Ok(Val::Int(palette(cx, edge)?)),
        "jgl-gdi-palette" => Ok(Val::Int(match edge {
            Some(e) => GDI_PALETTES[e],
            None => cx.rng.choice(&GDI_PALETTES),
        })),
        other => unreachable!("no jgl kind {other}"),
    }
}

pub fn module() -> Module {
    Module {
        name: "jgl",
        kinds: vec![KindDecl::new("jgl-palette", EDGES), KindDecl::new("jgl-gdi-palette", GDI_PALETTES.len() as i64)],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
