//! jgl.dll's sprite object (jgl/include/jgl/sprite.h, vtable 0x10068440, 0x50 bytes,
//! jgl/sprite.cpp):
//!
//! - jgl-sprite: a live sprite. The exe makes each one for an engine sprite
//!   (civ3/engine/sprites.cpp: graphsy slot 0x80 of the engine sprite's jgl_sprite field
//!   (+4), which keeps it, then slot 0x18's key 0xff and slot 0x04's make): its constructor
//!   (0x10007e80) leaves no pixels, bits, sizes, flags or runs and the key 0xff; a make
//!   (slots 0x04's 0x1000aa60 and 0x10009f50) the pixels of `width` by `height` of 8 or 16
//!   bits, a byte or two each, malloc's, their count in `bytes`, the pitch the width; and the
//!   free (slot 0x08) no pixels and no sizes, flags, pitch or bytes, the bits as they were.
//!   Its palette is none or a palette (slot 0x10's), its key any (slot 0x18's caller's). No
//!   sprite is trimmed (jgl::sprite_flag::trimmed): its flags are 0 and its runs none. The
//!   sprites' count of pixels (0x10070d98) holds at least each live sprite's.
//! - jgl-sprite-new: the sprite that slot 0x0c's copy (0x10009eb0) is called on, which its
//!   only caller, the exe's sprite_copy (civ3/engine/sprites.cpp), has just had graphsy's slot
//!   0x80 make and slot 0x18 give the key 0xff: as the constructor leaves it. The copy uses
//!   malloc's pixels unchecked (a failed allocation crashes the game), so its states have
//!   none (`allocations_hold`).
//! - jgl-sprite-memory: the new block of 0x50 bytes that the constructor is called on, zeros, as
//!   jgl's heap gives them.
//! - jgl-size: a make's width and height, of the engine sprite's (positive; the exe's
//!   sprite_create8 and sprite_create_screen take them from their callers).
//! - jgl-bits: slot 0x04's bits, 8 or 16 (the exe's 8, or the screen's format's).
//! - jgl-pixels-or-null: the pixels slot 0x04 copies from, none (the exe's creates' 0) or as
//!   many bytes as the make copies, a byte for each pixel.
//! - jgl-make-flag: slot 0x04's fifth argument, which nothing reads: the exe's 1.

use crate::common::{block, live, vtable};
use crate::palette;
use civ3_gen::args::Val;
use civ3_gen::harness::{image_place, GenError};
use civ3_gen::state::Sparse;
use civ3_gen_world::cx::Cx;

pub const SIZE: i64 = 0x50;
pub const VTABLE: i64 = 0x10068440;
/// The sprites' count of pixels.
pub const SPRITE_PIXELS: i64 = 0x10070d98;
const HOLDER: usize = 0xc;
const PALETTE: usize = 0x10;
const PIXELS: usize = 0x14;
const FLAGS: usize = 0x18;
const RUNS: usize = 0x1c;
const BITS: usize = 0x20;
const BYTES: usize = 0x24;
const KEY: usize = 0x28;
const PITCH: usize = 0x2c;
const WIDTH: usize = 0x30;
const HEIGHT: usize = 0x34;
/// The most of a side of a sprite of the states, whose pixels the data region holds.
const SIDE_MOST: i64 = 40;

/// The slots of a sprite's vtable that its own methods call and the draws read it through.
pub const SLOTS: [(i64, &str); 13] = [
    (0x00, "sprite_object_delete"), (0x04, "sprite_object_create"), (0x08, "sprite_object_free"), (0x0c, "sprite_object_copy"),
    (0x10, "sprite_object_set_palette"), (0x14, "sprite_object_palette"), (0x18, "sprite_object_set_key"),
    (0x20, "sprite_object_pixels"), (0x24, "ignored_1"), (0x28, "sprite_object_bits"), (0x2c, "sprite_object_pitch"),
    (0x30, "sprite_object_width"), (0x34, "sprite_object_height"),
];

/// The kinds and their edge cases. jgl-sprite's: just made, of 8 bits, of 16, freed.
pub const KINDS: [(&str, i64); 7] = [
    ("jgl-sprite", 4), ("jgl-sprite-new", 1), ("jgl-sprite-memory", 1), ("jgl-size", 3), ("jgl-bits", 2), ("jgl-pixels-or-null", 2),
    ("jgl-make-flag", 1),
];

/// The sizes of a state's make: its width and height, in turn.
#[derive(Default)]
struct Sizes {
    drawn: Vec<i64>,
    taken: usize,
}

fn side(cx: &mut Cx, edge: Option<usize>) -> i64 {
    match edge {
        Some(e) => [1, SIDE_MOST, 7][e],
        None => cx.rng.randint(1, SIDE_MOST),
    }
}

/// The engine sprite's field that keeps a jgl sprite (jgl-holder's, for a sprite).
fn engine_field(cx: &mut Cx, sprite: i64) -> Result<i64, GenError> {
    let field = block(cx, 4)?;
    cx.st.write32(field, sprite);
    Ok(field)
}

/// A live sprite at a place of the state: 0 just made, 1 of 8 bits, 2 of 16, 3 freed.
pub fn sprite(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    made(cx, edge, false)
}

/// The same; `new` as the constructor leaves it (jgl-sprite-new's).
fn made(cx: &mut Cx, edge: Option<usize>, new: bool) -> Result<i64, GenError> {
    vtable(cx, VTABLE, &SLOTS);
    let state = match edge {
        _ if new => 0,
        Some(e) => e,
        None => match cx.rng.randrange_to(8) {
            0 => 0,
            1 => 3,
            2..=4 => 1,
            _ => 2,
        },
    };
    let a = block(cx, SIZE)?;
    let mut data = Sparse::new(SIZE as usize);
    data.put_u32(0, image_place(VTABLE));
    data.put_u32(8, 0);
    data.put_u32(HOLDER, engine_field(cx, a)?);
    let palette = if new || cx.rng.random() < 0.3 { 0 } else { palette::palette(cx, None)? };
    data.put_u32(PALETTE, palette);
    data.put_u32(FLAGS, 0);
    data.put_u32(RUNS, 0);
    let key = match cx.rng.randrange_to(4) {
        _ if new => 0xff,
        0 | 1 => 0xff,
        2 => cx.rng.randrange(0, 0x100),
        _ => cx.rng.randrange(0, 0x10000),
    };
    data.put_u32(KEY, key);
    let (bits, w, h) = match state {
        1 => (8, side(cx, None), side(cx, None)),
        2 => (16, side(cx, None), side(cx, None)),
        3 => (if cx.rng.random() < 0.5 { 8 } else { 16 }, 0, 0),
        _ => (0, 0, 0),
    };
    let made = state == 1 || state == 2;
    data.put_u32(BITS, bits);
    data.put_u32(WIDTH, w);
    data.put_u32(HEIGHT, h);
    data.put_u32(PITCH, w);
    let bytes = if made { w * h * bits / 8 } else { 0 };
    data.put_u32(BYTES, bytes);
    let pixels = if made {
        let p = block(cx, bytes)?;
        let raw = cx.rng.randbytes(bytes as usize);
        cx.st.write(p, &raw);
        p
    } else {
        0
    };
    data.put_u32(PIXELS, pixels);
    cx.st.write_sparse(a, &data);
    // The count holds this sprite's pixels and others'.
    let others = cx.rng.randrange(0, 0x100000);
    let count = cx.ctx.get_or_insert_with(|| Count(0));
    count.0 += if made { w * h } else { 0 };
    let total = count.0 + others;
    cx.st.write32(image_place(SPRITE_PIXELS), total);
    live(cx, a);
    Ok(a)
}

/// The live sprites' pixels so far.
struct Count(i64);

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match base {
        "jgl-sprite" => sprite(cx, edge)?,
        "jgl-sprite-new" => {
            cx.ctx.allocations_hold = true;
            made(cx, None, true)?
        }
        "jgl-sprite-memory" => {
            vtable(cx, VTABLE, &SLOTS);
            cx.st.write32(image_place(SPRITE_PIXELS), cx.rng.randrange(0, 0x100000));
            let a = block(cx, SIZE)?;
            cx.st.write(a, &vec![0; SIZE as usize]);
            a
        }
        "jgl-size" => {
            let v = side(cx, edge);
            cx.ctx.get_or_insert_with(Sizes::default).drawn.push(v);
            v
        }
        // The makes' fourth argument, which slot 0x04 passes as 8 to the 8-bit one and 0x10
        // to the 16-bit one (0x1000800a, 0x10008018).
        "jgl-bits" if cx.ctx.function == "sprite_object_make_8" => 8,
        "jgl-bits" if cx.ctx.function == "sprite_object_make_16" => 16,
        "jgl-bits" => match edge {
            Some(e) => [8, 16][e],
            None => cx.rng.choice(&[8, 16]),
        },
        "jgl-pixels-or-null" => {
            let sizes = cx.ctx.get_or_insert_with(Sizes::default);
            let n: i64 = sizes.drawn.iter().take(2).product::<i64>().max(1);
            sizes.taken += 1;
            match edge {
                Some(0) => 0,
                _ if edge.is_none() && cx.rng.random() < 0.5 => 0,
                _ => {
                    let p = block(cx, n)?;
                    let raw = cx.rng.randbytes(n as usize);
                    cx.st.write(p, &raw);
                    p
                }
            }
        }
        "jgl-make-flag" => 1,
        other => unreachable!("no jgl sprite kind {other}"),
    }))
}
