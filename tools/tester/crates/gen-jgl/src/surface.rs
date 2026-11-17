//! jgl.dll's surfaces (jgl/include/jgl/surface.h, vtable 0x10068238, 0x4d4 bytes,
//! jgl/surface.cpp, jgl/surface_draw.cpp):
//!
//! - jgl-surface: a live surface that slot 0x04 (0x10001800) made: graphsy's slot 0x7c
//!   (0x1003bff0) makes it for the exe's engine surface, whose jgl_surface (+4) keeps it, and
//!   its constructor (0x100015f0) an 8-bit BITMAPINFO of 256 colours; create a DIB section of
//!   `width` by `height` of 8 or 16 bits with rows top down, its pixels the DIB's, the pitch
//!   the width rounded to 4 bytes (`(w + 3) & ~3` and `(w + 1) & ~1` pixels), the bounds
//!   (0, 0, width, height), RGB555's shifts and masks whatever the bits (every surface is
//!   RGB555: SurfaceFormat), its DC with the DIB selected and what it held before, and the
//!   clip its bounds (slot 0x34). Slot 0x34 then sets the clip to a rectangle within the
//!   bounds, with a region where it is not the bounds; the locks (slot 0x10's) and the DC's
//!   holds (slot 0x28's) count up and back to none (slots 0x24 and 0x2c), the pixels kept as
//!   locked while they are; the palette is none or a palette (slot 0xec's, of the exe's
//!   engine palette's jgl palette); the clear colour RGB555's magenta with bit 31 set. The
//!   DIB section's colours are those of the palette they were set from (slot 0xec), or none
//!   yet: the constructor's serial number 0xffffffff, which no palette's is (jgl/surface.cpp),
//!   and the bytes jgl's heap gave, zeroed (docs/re/departures.md).
//!   For the destructors and create (whose callers are graphsy slot 0x7c's: the exe's
//!   surface_init, civ3/engine/surface.cpp), a surface just constructed is one too, of no DC,
//!   pixels or palette yet, its other bytes the heap's zeros.
//!   Slot 0x54's other surface is at least as large as the one it shades (the exe's
//!   surface_fill_pattern gives the main screen's, civ3/ui/map_messages.cpp and main_gui.cpp).
//!   A 16-bit surface's pixels are any, most often with a rectangle of the clear colour,
//!   where the game cleared it (the exe's surface_clear, civ3/engine/drawing.cpp), which the
//!   shade and the draws read as their key.
//! - jgl-surface-or-null: that, or none (slots 0x38, 0x40 test theirs).
//! - jgl-surface-memory: the new block of 0x4d4 bytes that the constructor (0x100015f0) is
//!   called on, operator new's in graphsy's slot 0x7c (0x1003bff0), its only caller: zeroed,
//!   as jgl's heap gives it.
//! - jgl-global-palette: the global palette holder (0x10070f48), the exe's primary engine
//!   palette that graphsy's global palette set (0x1003d220) is given at the start-up, before
//!   any draw (civ3/engine/drawing.cpp): its jgl palette (+4) one the start-up made.
//! - jgl-rect, jgl-rect-or-null: a RECT that a draw is given, about the surface: within its
//!   bounds, across their sides, outside them, empty or crossed (the exe's callers pass their
//!   windows' and controls' rectangles, which it clips, as these do); the fills and tints
//!   take none for the whole surface.
//! - jgl-rect-out: the 16 bytes of a RECT that slots 0xc8 and 0xd0 copy out.
//! - jgl-x, jgl-y, jgl-extent: a point's coordinates and a width or height about the
//!   surface, as the rectangles' sides, within the range of their parameter (`jgl-x:lo,hi`):
//!   the range the function's callers pass, where it is narrower than the surface's (the
//!   record of real games' values, ranges.bin, which the overrides suite checks them
//!   against); jgl-count-locks the locks or holds undone, the exe's and jgl's 1 or a count of
//!   those taken.
//! - jgl-colour: a colour, a 16-bit RGB555 pixel where it is below 0 (bit 31 set, as the
//!   clear colour has) or a palette index (its low byte) where it is 0 or more: of the range
//!   of its parameter (`jgl-colour:lo,hi`), indexes only where it is 0 or more, pixels only
//!   where its end is below 0.
//! - jgl-percent: a tint's share of the colour, 0 to 100.
//! - jgl-create-size: create's width or height (slot 0x04), of the range of its parameter
//!   (`jgl-create-size:lo,hi`): the exe's surface_init passes its callers' unchecked
//!   (civ3/engine/surface.cpp), the PCX read a file's (civ3/engine/pcx.cpp, width_of), 0
//!   often (a 0 by 0 surface, which a new one is), below 0 at times.
//! - jgl-key: the index that slot 0x38's draws behind (0x10001e20, 0x10006a90, 0x10007340)
//!   draw the surface behind where the other one's pixels are it (an 8-bit one's) or its
//!   pixel in the drawn surface's palette, or the global holder's where it has none (a 16-bit
//!   one's): of the range of its parameter (`jgl-key:lo,hi`). Most often the other surface
//!   has it in a rectangle of its pixels, as where the game drew its background in it.
//! - jgl-byte-table-or-null: the 256 bytes that slot 0x5c remaps each 8-bit pixel through, or
//!   none (which it refuses).
//! - jgl-shade-table: slot 0x54's table of 16-bit pixels by level and pixel, the exe's
//!   explosion shades (civ3/engine/shade_tables.cpp: 0x8000 pixels a level, from operator
//!   new), in the BIG region, as large as it is: of the level the exe's two callers give (40,
//!   civ3/ui/map_messages.cpp and main_gui.cpp, through surface_fill_pattern), whose entries
//!   are the shade's 0x50000 on (`(15 - ftol(40 * 0.01f * 15.0f)) << 15`, 0x10004ec0), the
//!   entries of each pixel of the state's surfaces, any pixels.
//! - jgl-pixels, jgl-row-count: the 16-bit row that the fill's row kernel (0x10002700)
//!   fills, and its count of pixels, a row's.

use crate::common::{block, live, vtable};
use crate::palette;
use civ3_gen::args::Val;
use civ3_gen::harness::{image_place, GenError, BIG};
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_world::cx::Cx;

pub const SIZE: i64 = 0x4d4;
pub const VTABLE: i64 = 0x10068238;
/// The global palette holder.
pub const GLOBAL_PALETTE_HOLDER: i64 = 0x10070f48;
const BITS: usize = 0x24;
const RGB565: usize = 0x28;
const SHIFTS: usize = 0x2c;
const WIDTH: usize = 0x38;
const HEIGHT: usize = 0x3c;
const PITCH: usize = 0x40;
const CLIP: usize = 0x44;
const BOUNDS: usize = 0x54;
const UNKNOWN_74: usize = 0x74;
const COLOURS_SERIAL: usize = 0x78;
const PALETTE: usize = 0x7c;
const HOLDER: usize = 0x80;
const INFO: usize = 0x84;
const COLOURS: usize = 0xac;
const CLIP_REGION: usize = 0x4ac;
const OLD_BITMAP: usize = 0x4b0;
const BITMAP: usize = 0x4b4;
const DC_HELD: usize = 0x4b8;
const DC: usize = 0x4bc;
const PIXELS: usize = 0x4c0;
const DC_HOLDS: usize = 0x4c4;
const LOCKS: usize = 0x4c8;
const LOCKED: usize = 0x4cc;
const CLEAR_COLOUR: usize = 0x4d0;
/// The constructor's colours serial number, which no palette's is.
const NO_SERIAL: i64 = 0xffffffff;
/// RGB555's magenta with bit 31 set.
const CLEAR_RGB555: i64 = 0x80007c1f;
/// The most of a side of a surface of the states, whose pixels the data region holds.
const SIDE_MOST: i64 = 40;
/// How far about the surface the coordinates go.
const AROUND: i64 = 12;

/// The slots of a surface's vtable that jgl's code calls through it (and the exe's,
/// civ3/include/civ3/engine/pcx.h's jgl_surface).
pub const SLOTS: [(i64, &str); 20] = [
    (0x08, "jgl_surface_destroy"), (0x0c, "jgl_surface_pixel"), (0x10, "jgl_surface_lock"), (0x14, "jgl_surface_pixel_sized"),
    (0x18, "jgl_surface_lock_sized"), (0x1c, "jgl_surface_pixel_sized"), (0x20, "jgl_surface_lock_sized"),
    (0x24, "jgl_surface_unlock"), (0x28, "jgl_surface_hold_dc"), (0x2c, "jgl_surface_release_dc"),
    (0x34, "jgl_surface_set_clip"), (0x44, "jgl_surface_fill"), (0xc8, "jgl_surface_get_clip"), (0xcc, "jgl_surface_clip"),
    (0xd4, "jgl_surface_bounds"), (0xd8, "jgl_surface_width"), (0xdc, "jgl_surface_height"), (0xe0, "jgl_surface_pitch"),
    (0xe4, "jgl_surface_format"), (0xe8, "jgl_surface_palette"),
];

/// The kinds and their edge cases. jgl-surface's: 8 bits, 16 bits, clipped, locked, one just
/// constructed (only for the lifecycle's functions, else made).
pub const KINDS: [(&str, i64); 18] = [ // jgl-x, jgl-y, jgl-extent, jgl-colour and jgl-key take ranges.
    ("jgl-surface", 5), ("jgl-surface-or-null", 2), ("jgl-surface-memory", 1), ("jgl-global-palette", 1), ("jgl-rect", 6),
    ("jgl-rect-or-null", 3), ("jgl-rect-out", 1), ("jgl-x", 4), ("jgl-y", 4), ("jgl-extent", 4), ("jgl-count-locks", 2),
    ("jgl-colour", 4), ("jgl-percent", 3), ("jgl-key", 2), ("jgl-byte-table-or-null", 2), ("jgl-shade-table", 1),
    ("jgl-pixels", 1), ("jgl-create-size", 4),
];
pub const ROW_KINDS: [(&str, i64); 1] = [("jgl-row-count", 3)];

/// The size of the last surface made, which the coordinates and rectangles are about.
#[derive(Clone, Copy)]
struct Size {
    w: i64,
    h: i64,
}

fn size(cx: &Cx) -> Size {
    cx.ctx.get::<Size>().copied().unwrap_or(Size { w: 16, h: 16 })
}

fn handle(rng: &mut Random) -> i64 {
    0x04010000 + 4 * rng.randrange(8, 0x4000)
}

/// The bits that `function`'s `nth` surface has: a kernel of one pixel size is called only
/// for surfaces of it (by slots 0x44 to 0x64 and 0x38 of the format's bits), and the
/// shade's only for 16-bit ones (slot 0x54); else either.
fn bits_of(function: &str, nth: usize) -> Option<i64> {
    match function {
        // The sprites' draws onto it (draw.rs); surface slot 0x84 draws either.
        "jgl_surface_draw" => None,
        f if crate::draw::is_draw(f) => crate::draw::surface_bits(f),
        "jgl_surface_draw_behind_8_to_16" => Some(if nth == 0 { 8 } else { 16 }),
        "jgl_surface_draw_behind_8_to_8" => Some(8),
        "jgl_surface_shade_16" => Some(16),
        f if f.ends_with("_16") => Some(16),
        f if f.ends_with("_8") => Some(8),
        _ => None,
    }
}

/// The surfaces the state made so far (but those just constructed), in turn.
#[derive(Default)]
struct Made(Vec<Made1>);

#[derive(Clone, Copy)]
pub struct Made1 {
    pub bits: i64,
    pub w: i64,
    pub h: i64,
    pub pitch: i64,
    pub pixels: i64,
    pub palette: i64,
}

/// The surfaces the state made so far, in turn.
pub fn made(cx: &Cx) -> Vec<Made1> {
    cx.ctx.get::<Made>().map(|m| m.0.clone()).unwrap_or_default()
}

/// The global palette holder's palette, where the state made it.
pub fn global_palette_of(cx: &Cx) -> Option<i64> {
    cx.ctx.get::<GlobalPalette>().map(|g| g.0)
}

/// The global palette holder's palette, where the state made it.
#[derive(Clone, Copy)]
struct GlobalPalette(i64);

/// The functions that a surface just constructed reaches: its lifecycle's, and create.
fn takes_constructed(function: &str) -> bool {
    matches!(function, "jgl_surface_destroy" | "jgl_surface_destruct" | "jgl_surface_delete" | "jgl_surface_set_clip" | "jgl_surface_create")
}

/// The engine surface that keeps a jgl surface at its jgl_surface (+4).
fn engine_surface(cx: &mut Cx, surface: i64) -> Result<i64, GenError> {
    let holder = block(cx, 8)?;
    cx.st.write32(holder + 4, surface);
    Ok(holder)
}

/// A live surface (the module's doc): 0 of 8 bits, 1 of 16, 2 clipped, 3 locked and held, 4
/// just constructed.
pub fn surface(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    vtable(cx, VTABLE, &SLOTS);
    let function = cx.ctx.function.clone();
    let state = match edge {
        Some(4) if !takes_constructed(&function) => 1,
        Some(e) => e,
        None => match cx.rng.randrange_to(10) {
            0 if takes_constructed(&function) => 4,
            0..=2 => 0,
            3 | 4 => 2,
            5 => 3,
            _ => 1,
        },
    };
    let a = block(cx, SIZE)?;
    let mut data = Sparse::new(SIZE as usize);
    if state == 4 {
        // What the constructor leaves as jgl's heap gave it: zeros (its bits, shifts, clip,
        // colours and the like; docs/re/departures.md, "jgl.dll's new blocks").
        data.put(0, &vec![0; SIZE as usize]);
        data.put_u32(COLOURS_SERIAL, NO_SERIAL);
    }
    data.put_u32(0, image_place(VTABLE));
    data.put_u32(8, 0);
    data.put_u32(RGB565, 0);
    data.put(UNKNOWN_74, &[0]);
    let palette = if state == 4 || cx.rng.random() < 0.3 { 0 } else { palette::palette(cx, None)? };
    data.put_u32(PALETTE, palette);
    data.put_u32(HOLDER, engine_surface(cx, a)?);
    data.put_u32(CLEAR_COLOUR, CLEAR_RGB555);
    // The constructor's BITMAPINFO header, which create makes the DIB's.
    for (at, v, n) in [(0, 0x28, 4), (0xc, 1, 2), (0x10, 0, 4), (0x14, 0, 4), (0x18, 0, 4), (0x1c, 0, 4), (0x24, 0, 4)] {
        data.put_le(INFO + at, v, n);
    }
    if state == 4 {
        let unset = [WIDTH, HEIGHT, PITCH, BOUNDS, BOUNDS + 4, BOUNDS + 8, BOUNDS + 12, CLIP_REGION, OLD_BITMAP, BITMAP];
        for at in unset.into_iter().chain([DC_HELD, DC, PIXELS, DC_HOLDS, LOCKS]) {
            data.put_u32(at, 0);
        }
        for (at, v, n) in [(4, 0, 4), (8, 0, 4), (0xe, 8, 2), (0x20, 256, 4)] {
            data.put_le(INFO + at, v, n);
        }
        cx.st.write_sparse(a, &data);
        live(cx, a);
        return Ok(a);
    }
    let nth = cx.ctx.get::<Made>().map_or(0, |m| m.0.len());
    // Slot 0x84 draws a 16-bit surface onto its destination with 16-bit pixels at the
    // destination's pitch (draw_16), past the end of an 8-bit one's: the exe copies its
    // windows', forms' and leaders' surfaces onto the screen and its forms
    // (civ3/engine/surface_drawing.cpp's surface_copy_at and its callers), of the display's bits.
    // The destination is made first (ORDER), so an 8-bit one's source is of 8 bits.
    let onto_8 = function == "jgl_surface_draw" && nth == 1 && cx.ctx.get::<Made>().and_then(|m| m.0.first()).is_some_and(|f| f.bits == 8);
    let bits = match (bits_of(&function, nth), state) {
        _ if onto_8 => 8,
        (Some(b), _) => b,
        (_, 0) => 8,
        (_, 1) => 16,
        _ if cx.rng.random() < 0.25 => 8,
        _ => 16,
    };
    // Slot 0x54 reads the other surface where it shades this one, by this one's bounds and
    // pitch (0x10004ec0): the exe's only caller (surface_fill_pattern) gives the main screen.
    let least = match cx.ctx.get::<Made>().map(|m| m.0.as_slice()) {
        Some([shaded]) if matches!(function.as_str(), "jgl_surface_shade" | "jgl_surface_shade_16") => (shaded.w, shaded.h),
        // The masked draw's sprite lies within its surface (draw.rs, jgl-masked-x).
        None if function == "sprite_blit_masked" => {
            crate::sprite::drawn(cx).first().map_or((1, 1), |s| (s.w.max(1), s.h.max(1)))
        }
        _ => (1, 1),
    };
    let mut w = cx.rng.randint(least.0, SIDE_MOST);
    let mut h = cx.rng.randint(least.1, SIDE_MOST);
    // The blended and alpha draws walk `onto` with `under`'s pitch (jgl/sprite_blit_more.cpp):
    // the exe's two are the same size, the screen's.
    if let Some([under]) = cx.ctx.get::<Made>().map(|m| m.0.as_slice()) {
        if function.starts_with("sprite_blit_blended") || function.starts_with("sprite_blit_alpha") {
            (w, h) = (under.w, under.h);
        }
    }
    let pitch = if bits == 8 { (w + 3) & !3 } else { (w + 1) & !1 };
    data.put_u32(BITS, bits);
    for (k, v) in [10, 5, 0, 0x7c00, 0x3e0, 0x1f].into_iter().enumerate() {
        data.put_le(SHIFTS + 2 * k, v, 2);
    }
    data.put_u32(WIDTH, w);
    data.put_u32(HEIGHT, h);
    data.put_u32(PITCH, pitch);
    for (k, v) in [0, 0, w, h].into_iter().enumerate() {
        data.put_u32(BOUNDS + 4 * k, v);
    }
    // The clip: the bounds, or a rectangle within them (slot 0x34's), with its region.
    let clip = if state == 2 || cx.rng.random() < 0.2 {
        let (l, t) = (cx.rng.randrange(0, w), cx.rng.randrange(0, h));
        [l, t, cx.rng.randint(l + 1, w), cx.rng.randint(t + 1, h)]
    } else {
        [0, 0, w, h]
    };
    for (k, v) in clip.into_iter().enumerate() {
        data.put_u32(CLIP + 4 * k, v);
    }
    let region = if clip == [0, 0, w, h] { 0 } else { handle(cx.rng) };
    data.put_u32(CLIP_REGION, region);
    for (at, v, n) in [(4, w, 4), (8, -h, 4), (0xe, bits, 2), (0x20, 0, 4)] {
        data.put_le(INFO + at, v, n);
    }
    let dc = handle(cx.rng);
    data.put_u32(DC, dc);
    data.put_u32(BITMAP, handle(cx.rng));
    data.put_u32(OLD_BITMAP, handle(cx.rng));
    let bytes = pitch * h * bits / 8;
    let pixels = block(cx, bytes)?;
    let mut raw = cx.rng.randbytes(bytes as usize);
    if bits == 16 && cx.rng.random() < 0.5 {
        let (l, t) = (cx.rng.randrange(0, w), cx.rng.randrange(0, h));
        let (r, b) = (cx.rng.randint(l + 1, w), cx.rng.randint(t + 1, h));
        for y in t..b {
            for x in l..r {
                let at = (2 * (y * pitch + x)) as usize;
                raw[at..at + 2].copy_from_slice(&((CLEAR_RGB555 & 0xffff) as u16).to_le_bytes());
            }
        }
    }
    cx.st.write(pixels, &raw);
    data.put_u32(PIXELS, pixels);
    let (locks, holds) = if state == 3 { (cx.rng.randint(1, 2), cx.rng.randint(1, 2)) } else { (0, 0) };
    data.put_u32(LOCKS, locks);
    data.put_u32(LOCKED, if locks > 0 { pixels } else { 0 });
    data.put_u32(DC_HOLDS, holds);
    data.put_u32(DC_HELD, if holds > 0 { dc } else { 0 });
    // The DIB's colours: a palette's set (slot 0xec), or none yet: the constructor's serial
    // that no palette has, and jgl's heap's zeroed bytes.
    if cx.rng.random() < 0.5 {
        data.put_u32(COLOURS_SERIAL, NO_SERIAL);
        data.put(COLOURS, &[0; 0x400]);
    } else {
        data.put_u32(COLOURS_SERIAL, 2 * cx.rng.randint(1, 0x7FFF) - 1);
        let quads = cx.rng.randbytes(0x400);
        data.put(COLOURS, &quads);
    }
    cx.st.write_sparse(a, &data);
    cx.ctx.set(Size { w, h });
    cx.ctx.get_or_insert_with(Made::default).0.push(Made1 { bits, w, h, pitch, pixels, palette });
    live(cx, a);
    Ok(a)
}

/// jgl-key's index, and the surface drawn behind (the second made) holding it in a
/// rectangle of its pixels (the module's doc).
fn key(cx: &mut Cx, text: &str, edge: Option<usize>) -> i64 {
    let (lo, hi) = range_of(text).unwrap_or((0, 0xff));
    let k = match edge {
        Some(0) => lo,
        Some(_) => hi,
        None => cx.rng.randint(lo, hi),
    };
    let made = cx.ctx.get::<Made>().map(|m| m.0.clone()).unwrap_or_default();
    let [drawn, behind, ..] = made[..] else { return k };
    let pixel = if behind.bits == 8 {
        Some(k)
    } else {
        let global = cx.ctx.get::<GlobalPalette>().map(|g| g.0);
        let palette = if drawn.palette != 0 { Some(drawn.palette) } else { global };
        palette.and_then(|p| palette::rgb555(cx, p, k))
    };
    let Some(pixel) = pixel else { return k };
    if cx.rng.random() < 0.2 {
        return k;
    }
    let size = behind.bits / 8;
    let (l, t) = (cx.rng.randrange(0, behind.w), cx.rng.randrange(0, behind.h));
    let (r, b) = (cx.rng.randint(l + 1, behind.w), cx.rng.randint(t + 1, behind.h));
    let row: Vec<u8> = (l..r).flat_map(|_| pixel.to_le_bytes()[..size as usize].to_vec()).collect();
    for y in t..b {
        cx.st.write(behind.pixels + size * (y * behind.pitch + l), &row);
    }
    k
}

/// A coordinate about a side of `n` pixels: within it, at its ends, and past them.
fn coordinate(rng: &mut Random, n: i64, edge: Option<usize>) -> i64 {
    match edge {
        Some(e) => [0, n - 1, n, -1][e],
        None => match rng.randrange_to(5) {
            0 => rng.randrange(-AROUND, 0),
            1 => rng.randrange(n, n + AROUND),
            _ => rng.randrange(0, n.max(1)),
        },
    }
}

/// A RECT about the surface (the module's doc), at a new place: 0 the bounds, 1 within, 2
/// across the top left, 3 outside, 4 empty, 5 crossed.
fn rect(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let Size { w, h } = size(cx);
    let r = match edge.unwrap_or_else(|| cx.rng.randrange_to(8) as usize) {
        0 => [0, 0, w, h],
        2 => [-cx.rng.randint(1, AROUND), -cx.rng.randint(1, AROUND), cx.rng.randint(1, w), cx.rng.randint(1, h)],
        3 => {
            let (l, t) = (w + cx.rng.randrange(0, AROUND), cx.rng.randrange(0, h));
            [l, t, l + cx.rng.randint(1, AROUND), t + cx.rng.randint(1, AROUND)]
        }
        4 => {
            let (l, t) = (cx.rng.randrange(0, w), cx.rng.randrange(0, h));
            [l, t, l, t + cx.rng.randrange(0, AROUND)]
        }
        5 => {
            let (l, t) = (cx.rng.randrange(1, w + 1), cx.rng.randrange(1, h + 1));
            [l, t, l - cx.rng.randint(1, l), t - cx.rng.randint(1, t)]
        }
        6 => [cx.rng.randrange(0, w), cx.rng.randrange(0, h), w + cx.rng.randrange(0, AROUND), h + cx.rng.randrange(0, AROUND)],
        _ => {
            let (l, t) = (cx.rng.randrange(0, w), cx.rng.randrange(0, h));
            [l, t, cx.rng.randint(l + 1, w), cx.rng.randint(t + 1, h)]
        }
    };
    let a = block(cx, 16)?;
    for (k, v) in r.into_iter().enumerate() {
        cx.st.write32(a + 4 * k as i64, v);
    }
    Ok(a)
}

/// A kind's range parameter (`jgl-x:lo,hi`), if it has one.
pub fn range_of(text: &str) -> Option<(i64, i64)> {
    let (_, param) = text.split_once(':')?;
    let (lo, hi) = param.split_once(',').unwrap_or_else(|| panic!("{text}: a range is lo,hi"));
    let int = |v: &str| v.trim().parse::<i64>().unwrap_or_else(|_| panic!("{text}: {v} is no number"));
    Some((int(lo), int(hi)))
}

/// `v` within the kind's range.
fn within(text: &str, v: i64) -> i64 {
    range_of(text).map_or(v, |(lo, hi)| v.clamp(lo, hi))
}

/// A colour of the kind's range (the module's doc): an index, or a pixel with bit 31 set.
fn colour(rng: &mut Random, text: &str, edge: Option<usize>) -> i64 {
    let (lo, hi) = range_of(text).unwrap_or((-(1 << 31), 0xff));
    let indexes = (hi >= 0).then(|| (lo.max(0), hi.min(0xff)));
    let pixels = lo < 0;
    let pixel_most = if hi < 0 { (hi + (1 << 31)).min(0x7fff) } else { 0x7fff };
    let pixel = |_: &mut Random, p: i64| 0x80000000 | p.min(pixel_most);
    let index = |rng: &mut Random, p: Option<i64>| {
        let (a, b) = indexes.unwrap();
        p.unwrap_or_else(|| rng.randint(a, b)).clamp(a, b)
    };
    match (edge, indexes, pixels) {
        (Some(0), Some(_), _) => index(rng, Some(0)),
        (Some(1), Some(_), _) => index(rng, Some(0xff)),
        (Some(2), _, true) => pixel(rng, 0x7c1f),
        (Some(_), _, true) => pixel(rng, 0),
        (Some(_), Some(_), false) => index(rng, None),
        (None, Some(_), false) => index(rng, None),
        (None, Some(_), true) if rng.random() < 0.5 => index(rng, None),
        _ => {
            let p = rng.randrange(0, pixel_most + 1);
            pixel(rng, p)
        }
    }
}

/// jgl-shade-table's table (the module's doc), at the start of BIG.
fn shade_table(cx: &mut Cx) -> i64 {
    // The shade's index of level 40 (0x10004ec0's x87 at 53 bits: 5.99999986... truncated).
    let level = 15 - (40.0 * f64::from(0.01f32) * f64::from(15.0f32)) as i64;
    let first = level << 15;
    let made = cx.ctx.get::<Made>().map(|m| m.0.clone()).unwrap_or_default();
    let mut entries = Sparse::new(2 * 0x10000);
    for s in made.iter().filter(|s| s.bits == 16) {
        let bytes = (2 * s.pitch * s.h) as usize;
        let Some(raw) = cx.st.read_written(s.pixels, bytes).map(<[u8]>::to_vec) else { continue };
        for p in raw.chunks_exact(2).map(|p| i64::from(u16::from_le_bytes([p[0], p[1]]))) {
            let v = cx.rng.getrandbits(16);
            entries.put_le(2 * p as usize, v, 2);
        }
    }
    let at = BIG + 0x10000;
    cx.st.write_sparse(at + 2 * first, &entries);
    at
}

/// The global palette holder's place: the primary engine palette, of a jgl palette.
fn global_palette(cx: &mut Cx) -> Result<Val, GenError> {
    let palette = palette::palette(cx, None)?;
    cx.ctx.set(GlobalPalette(palette));
    let holder = block(cx, 8)?;
    cx.st.write32(holder + 4, palette);
    Ok(Val::Int(holder))
}

pub fn value(cx: &mut Cx, text: &str, edge: Option<usize>) -> Result<Val, GenError> {
    let base = text.split(':').next().unwrap();
    Ok(Val::Int(match base {
        "jgl-surface" => surface(cx, edge)?,
        "jgl-surface-or-null" => match edge {
            Some(0) => 0,
            None if cx.rng.random() < 0.2 => 0,
            _ => surface(cx, None)?,
        },
        "jgl-global-palette" => return global_palette(cx),
        "jgl-rect" => rect(cx, edge)?,
        "jgl-rect-or-null" => match edge {
            Some(0) => 0,
            Some(e) => rect(cx, Some(e))?,
            None if cx.rng.random() < 0.2 => 0,
            None => rect(cx, None)?,
        },
        "jgl-rect-out" => block(cx, 16)?,
        "jgl-surface-memory" => {
            let a = block(cx, SIZE)?;
            cx.st.write(a, &vec![0; SIZE as usize]);
            a
        }
        "jgl-x" => within(text, coordinate(cx.rng, size(cx).w, edge)),
        "jgl-y" => within(text, coordinate(cx.rng, size(cx).h, edge)),
        "jgl-extent" => within(text, match edge {
            Some(e) => [0, 1, size(cx).w, size(cx).w + AROUND][e],
            None => cx.rng.randrange(0, size(cx).w + AROUND),
        }),
        "jgl-count-locks" => match edge {
            Some(e) => [1, 2][e],
            None if cx.rng.random() < 0.8 => 1,
            None => 2,
        },
        "jgl-colour" => colour(cx.rng, text, edge),
        "jgl-key" => key(cx, text, edge),
        "jgl-create-size" => {
            let (lo, hi) = range_of(text).unwrap_or((0, 0x800));
            match edge {
                Some(e) => [0, lo, 1, hi][e],
                None => match cx.rng.randrange_to(20) {
                    0..=2 => 0,
                    3 if lo < 0 => cx.rng.randint(lo, -1),
                    _ => cx.rng.randint(1, hi),
                },
            }
        }
        "jgl-percent" => match edge {
            Some(e) => [0, 50, 100][e],
            None => cx.rng.randrange(0, 101),
        },
        "jgl-byte-table-or-null" => match edge {
            Some(0) => 0,
            _ => {
                let a = block(cx, 0x100)?;
                let t = cx.rng.randbytes(0x100);
                cx.st.write(a, &t);
                a
            }
        },
        "jgl-shade-table" => shade_table(cx),
        "jgl-row-count" => {
            // A row of the clip, of one pixel or more (the fills' callers test it), or a
            // whole surface's (fill_all_16's).
            let n = match edge {
                Some(e) => [1, 2, 2 * SIDE_MOST][e],
                None => cx.rng.randrange(1, 2 * SIDE_MOST + 1),
            };
            cx.ctx.set(RowCount(n));
            n
        }
        "jgl-pixels" => {
            let n = cx.ctx.get::<RowCount>().map_or(1, |r| r.0).max(1);
            let a = block(cx, 2 * n)?;
            let raw = cx.rng.randbytes(2 * n as usize);
            cx.st.write(a, &raw);
            a
        }
        other => unreachable!("no jgl surface kind {other}"),
    }))
}

struct RowCount(i64);
