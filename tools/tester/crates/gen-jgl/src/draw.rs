//! jgl.dll's sprites' draws (jgl/sprite_draw.cpp, sprite_blit_effects.cpp, sprite_blit_more.cpp;
//! jgl/include/jgl/sprite.h): what the draws take beyond the sprite and surface kinds, and how
//! those kinds are made for them. The exe calls the slots through its engine sprites
//! (civ3/engine/sprites.cpp): sprite_draw and its variants pass their callers' surfaces, places
//! and palettes, and the sprites' scale (globals 0x1006c0fc to 0x1006c104) is what graphsy
//! slot 0x9c last set (jgl-scale's).
//!
//! - jgl-sprite, for a draw: a made sprite of the bits the draw takes (a kernel's, `sprite_bits`;
//!   either for a slot, which tests them, or one without pixels), its pixels as the game's
//!   sprites have them (`indices`): an 8-bit sprite's palette indices with its transparent
//!   0xff (and 0xfe, which slot 0x5c draws) where its picture is not; a 16-bit sprite's pixels
//!   with its key's pixel where it has none (`hook`); the alpha draw's second sprite an alpha
//!   sprite of the first's size (0 opaque, 0xff not drawn, and between). No sprite is trimmed.
//! - jgl-surface, for a draw: a surface of the bits the draw takes (`surface_bits`).
//! - jgl-surface-drawn: surface slot 0x84's surface (0x10002410), which it draws through a
//!   sprite of its own pixels (sprite slot 0x44): a surface whose test copies the sprite's
//!   methods.
//! - jgl-pixel-table: the shaded and filtered draws' table (slots 0x7c and 0x84) of 0x8000
//!   16-bit pixels a level, the level the sprite's index gives (the shaded draw's index plus 8,
//!   the filtered one's index less 1) and the pixel the surface's: the exe's shade tables
//!   (civ3/engine/shade_tables.cpp, 0x10000 bytes a table). In the BIG region, as large as it
//!   is, its entries those of the state's sprites' levels and surfaces' pixels; for a 16-bit
//!   sprite (0x1000a740, and slot 0x7c's) the entry at the byte offset of the sprite's pixel
//!   above the surface's, whose reach, the region's 16 MB, keeps the sprite's pixels below 0x100
//!   (the shaded draws' 16-bit sprites have no key's pixels, `hooked`).
//! - jgl-shades: the blended draws' shades (slots 0x88 and 0x8c), as jgl-pixel-table's, of the
//!   levels 0 to 0x1e that the sprite's indices from 0xe0 on give (the draw blends what is there
//!   or `under`'s pixel where `onto` has the key colour).
//! - jgl-scale, jgl-scale-unit: the sprites' scale's x and y, 1, and its unit, 1 or 2 (which
//!   halves), the globals at 0x1006c0fc to 0x1006c104. Their image's 1, 1 and 1, and their one
//!   writer, graphsy slot 0x9c (sprite_scale_set, 0x1003c0e0), whose callers are all the exe's
//!   (no other code of either binary writes them), and pass x and y the same and above 0: 1 by
//!   1 (civ3/engine/*.cpp and civ3/ui/*.cpp's {1, 1, 1}; the choice grid's and the popup's
//!   scale, choice_grid.cpp and popup_layout.cpp, from popup_defaults' first two words, 1 and
//!   1 in the image and written by no code: only 0x00730160, the third, is), or what
//!   sprite_draw_scaled and its variants (civ3/engine/sprites.cpp) are given and restore after
//!   (slot 0xa0's): 1 by 1 over 1, 2 or the map's zoom (map_renderer.cpp, main_screen_*.cpp,
//!   unit_draw.cpp, animator.cpp, advisor_wonders.cpp, city_queries.cpp's draw_framed from
//!   map_renderer.cpp and advisor_demographics.cpp; animation_draw_extra's 1, 1, 2 at
//!   0x004032fb), or the Civilopedia's icons' 0x80 or 0x20 by the same over their larger side
//!   (civilopedia_page.h's draw_scaled). So no draw mirrors (the blits' walks for a scale below
//!   0 are coverage exceptions). The unit is 1, or 2, by the slot (`units`).
//! - jgl-masked-x, jgl-masked-y: slot 0x58's point (0x10009b20), where its sprite lies within
//!   its surface (`surface.rs` makes the surface at least the sprite's size). Its one caller,
//!   the exe's sprite_draw_masked (civ3/engine/sprites.cpp), draws the network game's player
//!   list's arrows, of the art's 0x28 by 0x1e (civ3/ui/interface_art.cpp), at 0x11e right of
//!   its box (civ3/ui/main_gui.cpp), interface_box_layout's fifth, 300 by 300 at 0 and 100
//!   from the screen's top left in the image, which only main_gui_place_boxes reads
//!   (0x0055772e): at 286 and 100, on the interface window's surface of the screen's size
//!   (main_gui.cpp's window_create, at least 1024 by 768). So the draw, unclipped, never runs
//!   on into the next rows nor reaches the surface's last pixel (past which the original
//!   writes one more and stops with 0x1b).
//! - jgl-level: slot 0x94's level, a float's bits: the sixteenths that pick each of the 15
//!   kernels and their edges, and the levels outside 0 to 1 that the slot draws nothing for.
//!   sprite_draw_tinted's callers (civ3/engine/sprites.cpp) give the era splash's share (0 to
//!   0.9375, era_splash.cpp), the wonder splash's fade (sixteenths, city_wonders.cpp's idle),
//!   the spaceship's parts' (advisor_spaceship.cpp: shields over cost, which the code does not
//!   bound above) and the recompiled callers' 0.3, 0.5 and 0.75 (0x0048101c, 0x005898d7,
//!   0x0057c23d), 1 - v/256 (0x0058a46e) and 1 - t/1024 (0x005cf0f0), and the credits' fade-in
//!   (sub_004f7d80, 0x004f7ee9: (now - start - 0x800)/2048 from credits_run's start, 0x004f8a86,
//!   so from -1 for its first 2048 ms): -1 to 1.1 here.

use crate::{palette, sprite, surface};
use civ3_gen::args::Val;
use civ3_gen::harness::{GenError, GenResult, BIG};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::Phase;
use civ3_gen_world::cx::Cx;

pub const KINDS: [(&str, i64); 8] = [
    ("jgl-surface-drawn", 5), ("jgl-pixel-table", 1), ("jgl-shades", 1), ("jgl-level", LEVELS.len() as i64),
    ("jgl-scale", 1), ("jgl-scale-unit", 2), ("jgl-masked-x", 2), ("jgl-masked-y", 2),
];

/// The levels' edge cases: the credits' least and a sixteenth below none, none, each
/// sixteenth, all of it, and past it.
const LEVELS: [f32; 20] = [
    -1.0, -0.0625, 0.0, 0.0625, 0.125, 0.1875, 0.25, 0.3125, 0.375, 0.4375, 0.5, 0.5625, 0.625, 0.6875, 0.75, 0.8125, 0.875, 0.9375,
    1.0, 1.1,
];

/// The scale's units that `function` draws under (the kinds' doc, jgl-scale-unit): graphsy slot
/// 0x9c's callers give 1 but within the exe's scaled draws (civ3/engine/sprites.cpp), which set
/// their callers' unit for their one slot call and set the old one back. Slot 0x88's one caller,
/// sprite_draw_blended_scaled, is given 2 by all its callers; sprite_draw_scaled, the keyed, the
/// shaded and the filtered scaled draws (slots 0x44, 0x74, 0x7c and 0x84) 1 or 2 (the map's zoom,
/// and the units' ovals zoomed out), and the Civilopedia's icons their larger side, which the
/// states leave out. The other slots and surface slot 0x84 draw under 1.
fn units(function: &str) -> &'static [i64] {
    match function {
        "sprite_blit_blended_scaled" | "sprite_blit_blended_scaled_8_to_16" => &[2],
        "sprite_blit" | "sprite_blit_16" | "sprite_blit_8_to_16" | "sprite_blit_8_to_8" | "sprite_blit_keyed"
        | "sprite_blit_keyed_8_to_16" | "sprite_blit_keyed_8_to_8" | "sprite_blit_shaded" | "sprite_blit_shaded_8_to_16"
        | "sprite_blit_shaded_16" | "sprite_blit_filtered" | "sprite_blit_filtered_8_to_16" | "sprite_blit_unsupported_16" => {
            &[1, 2]
        }
        _ => &[1],
    }
}

/// Whether `function` is a draw of a sprite (the kinds' doc).
pub fn is_draw(function: &str) -> bool {
    function.starts_with("sprite_blit") || function == "jgl_surface_draw"
}

/// The bits of the sprite a draw takes: a kernel's, or none for a slot, which tests them.
pub fn sprite_bits(function: &str) -> Option<i64> {
    match function {
        "sprite_blit" | "sprite_blit_direct" | "sprite_blit_keyed" | "sprite_blit_shaded" | "sprite_blit_filtered"
        | "sprite_blit_translucent" | "sprite_blit_alpha" | "sprite_blit_masked" | "jgl_surface_draw" => None,
        f if f.ends_with("_16") && !f.ends_with("_8_to_16") => Some(16),
        _ => Some(8),
    }
}

/// The bits of a draw's surface: a kernel's, or none for a slot.
pub fn surface_bits(function: &str) -> Option<i64> {
    match function {
        "sprite_blit" | "sprite_blit_direct" | "sprite_blit_keyed" | "sprite_blit_shaded" | "sprite_blit_filtered"
        | "sprite_blit_translucent" | "sprite_blit_alpha" | "sprite_blit_masked" | "jgl_surface_draw" => None,
        f if f.ends_with("_8_to_8") => Some(8),
        _ => Some(16),
    }
}

/// An 8-bit sprite's indices for `function`'s draw: `n` of them, of rows of `width`, with a
/// rectangle of the transparent 0xff (and some 0xfe).
pub fn indices(cx: &mut Cx, function: &str, nth: usize, width: i64, n: usize) -> Vec<u8> {
    let alpha = (function.starts_with("sprite_blit_alpha") || function == "sprite_blit_masked") && nth == 1;
    let pick = |cx: &mut Cx| -> u8 {
        if alpha {
            return match cx.rng.randrange_to(4) {
                0 => 0,
                1 => 0xff,
                _ => cx.rng.randint(1, 0xfe) as u8,
            };
        }
        match function {
            // The levels 8 to 15 of the table: indices 0 to 7.
            f if f.starts_with("sprite_blit_shaded") => cx.rng.randint(0, 7) as u8,
            // Black, the levels 0 to 14, and others the filter leaves.
            f if f.starts_with("sprite_blit_filtered") => match cx.rng.randrange_to(8) {
                0 => 0,
                1 => cx.rng.randint(0x10, 0xfd) as u8,
                _ => cx.rng.randint(1, 15) as u8,
            },
            // Palette indices below 0xe0 and the shades' 0xe0 to 0xfe.
            f if f.starts_with("sprite_blit_blended") => {
                if cx.rng.random() < 0.5 { cx.rng.randint(0, 0xdf) as u8 } else { cx.rng.randint(0xe0, 0xfe) as u8 }
            }
            _ => match cx.rng.randrange_to(16) {
                0 => 0xfe,
                1 => cx.rng.randint(0xf8, 0xfd) as u8,
                _ => cx.rng.randint(0, 0xfd) as u8,
            },
        }
    };
    let mut out: Vec<u8> = (0..n).map(|_| pick(cx)).collect();
    let height = n as i64 / width.max(1);
    if !alpha && width > 0 && height > 0 && cx.rng.random() < 0.75 {
        let (l, t) = (cx.rng.randrange(0, width), cx.rng.randrange(0, height));
        let (r, b) = (cx.rng.randint(l + 1, width), cx.rng.randint(t + 1, height));
        for y in t..b {
            for x in l..r {
                out[(y * width + x) as usize] = 0xff;
            }
        }
    }
    out
}

/// A 16-bit sprite's pixels for `function`'s draw: any, but below 0x100 for the shaded draw,
/// whose table the pixel's high byte steps 0x10000 bytes through.
pub fn pixels_16(cx: &mut Cx, function: &str, n: usize) -> Vec<u8> {
    let shaded = function.starts_with("sprite_blit_shaded");
    (0..n).flat_map(|_| {
        let v = if shaded { cx.rng.randint(0, 0xfe) } else { cx.rng.getrandbits(16) };
        (v as u16).to_le_bytes()
    }).collect()
}

/// The hook: a 16-bit sprite's key pixel in a rectangle of its pixels, as the draw sees its key
/// (the surface's palette's pixel of the key's low byte, or the global holder's palette's: the
/// 16-bit draw, 0x1000a1d0), now that the palettes are made.
pub fn hook(p: &mut Phase) -> GenResult {
    let cx = &mut *p.cx;
    let sprites = sprite::drawn(cx);
    let Some(onto) = surface::made(cx).first().copied() else { return Ok(()) };
    for s in sprites.iter().filter(|s| s.bits == 16 && s.pixels != 0 && s.key >= 0) {
        let palette = if onto.palette != 0 { Some(onto.palette) } else { surface::global_palette_of(cx) };
        let Some(pixel) = palette.and_then(|pal| palette::rgb555(cx, pal, s.key & 0xff)) else { continue };
        if cx.rng.random() < 0.25 {
            continue;
        }
        let (l, t) = (cx.rng.randrange(0, s.w), cx.rng.randrange(0, s.h));
        let (r, b) = (cx.rng.randint(l + 1, s.w), cx.rng.randint(t + 1, s.h));
        let row: Vec<u8> = (l..r).flat_map(|_| (pixel as u16).to_le_bytes()).collect();
        for y in t..b {
            cx.st.write(s.pixels + 2 * (y * s.pitch + l), &row);
        }
    }
    Ok(())
}

pub fn hooked(function: &str, _: &[&'static str]) -> bool {
    // The shaded draw of a 16-bit sprite (0x1000a740) has no key: it skips the pixels whose
    // low byte is 0xff and looks the others up in its table.
    is_draw(function) && !function.starts_with("sprite_blit_shaded")
}

/// The 16-bit pixels of the state's 16-bit surfaces.
fn surface_pixels(cx: &mut Cx) -> Vec<i64> {
    let mut out = Vec::new();
    for s in surface::made(cx).into_iter().filter(|s| s.bits == 16) {
        let Some(raw) = cx.st.read_written(s.pixels, (2 * s.pitch * s.h) as usize).map(<[u8]>::to_vec) else { continue };
        out.extend(raw.chunks_exact(2).map(|p| i64::from(u16::from_le_bytes([p[0], p[1]]))));
    }
    out.sort_unstable();
    out.dedup();
    out
}

/// A table of the levels `levels` (0x8000 pixels each) at the start of BIG, of the entries of
/// the state's surfaces' pixels.
fn table(cx: &mut Cx, levels: &[i64]) -> i64 {
    let pixels = surface_pixels(cx);
    let mut entries = Sparse::new(0x100_0000);
    for &level in levels {
        for &p in &pixels {
            let v = cx.rng.getrandbits(16);
            entries.put_le((2 * (level << 15 | p)) as usize, v, 2);
        }
    }
    cx.st.write_sparse(BIG, &entries);
    BIG
}

/// The levels a draw's sprites' indices give (the kinds' doc).
fn levels(cx: &mut Cx, function: &str) -> Vec<i64> {
    let mut out: Vec<i64> = Vec::new();
    for s in sprite::drawn(cx).into_iter().filter(|s| s.bits == 8 && s.pixels != 0) {
        let Some(raw) = cx.st.read_written(s.pixels, (s.pitch * s.h) as usize).map(<[u8]>::to_vec) else { continue };
        for i in raw.into_iter().map(i64::from) {
            let level = match function {
                f if f.starts_with("sprite_blit_shaded") && i < 0xfe => (i + 8) & 0xff,
                f if f.starts_with("sprite_blit_filtered") && (1..16).contains(&i) => i - 1,
                f if f.starts_with("sprite_blit_blended") && (0xe0..0xff).contains(&i) => {
                    if i < 0xf0 { i - 0xd1 } else { i - 0xf0 }
                }
                _ => continue,
            };
            out.push(level);
        }
    }
    out.sort_unstable();
    out.dedup();
    out
}

/// The 16-bit shaded draw's table: the entries at its sprite's pixel's byte offset above the
/// surface's pixel's (0x1000a740).
fn table_16(cx: &mut Cx) -> i64 {
    let pixels = surface_pixels(cx);
    let mut entries = Sparse::new(0x100_0000);
    for s in sprite::drawn(cx).into_iter().filter(|s| s.bits == 16 && s.pixels != 0) {
        let Some(raw) = cx.st.read_written(s.pixels, (2 * s.pitch * s.h) as usize).map(<[u8]>::to_vec) else { continue };
        let mut highs: Vec<i64> = raw.chunks_exact(2).filter(|p| p[0] != 0xff).map(|p| i64::from(u16::from_le_bytes([p[0], p[1]]))).collect();
        highs.sort_unstable();
        highs.dedup();
        for sp in highs {
            for &tp in &pixels {
                let v = cx.rng.getrandbits(16);
                entries.put_le((sp << 16 | tp) as usize, v, 2);
            }
        }
    }
    cx.st.write_sparse(BIG, &entries);
    BIG
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    let function = cx.ctx.function.clone();
    Ok(Val::Int(match base {
        "jgl-surface-drawn" => {
            crate::common::vtable(cx, sprite::VTABLE, &sprite::DRAW_SLOTS);
            surface::surface(cx, edge)?
        }
        // The 16-bit kernel's table, for it and for slot 0x7c's 16-bit sprite (0x10008ee0).
        "jgl-pixel-table"
            if function == "sprite_blit_shaded_16"
                || function == "sprite_blit_shaded" && sprite::drawn(cx).first().is_some_and(|s| s.bits == 16) =>
        {
            table_16(cx)
        }
        "jgl-pixel-table" | "jgl-shades" => {
            let levels = levels(cx, &function);
            table(cx, &levels)
        }
        "jgl-scale" => 1,
        "jgl-masked-x" | "jgl-masked-y" => {
            let Some(onto) = surface::made(cx).first().copied() else { return Ok(Val::Int(0)) };
            let drawn = sprite::drawn(cx).first().map_or((0, 0), |s| (s.w, s.h));
            let x = base == "jgl-masked-x";
            let most = if x { onto.w - drawn.0 } else { onto.h - drawn.1 }.max(0);
            match edge {
                Some(0) => 0,
                Some(_) => most,
                None => cx.rng.randint(0, most),
            }
        }
        "jgl-scale-unit" => {
            let units = units(&function);
            match edge {
                Some(e) => units[e % units.len()],
                None => cx.rng.choice(units),
            }
        }
        "jgl-level" => {
            let level = match edge {
                Some(e) => LEVELS[e],
                None if cx.rng.random() < 0.5 => cx.rng.choice(&LEVELS),
                None if cx.rng.random() < 0.1 => -cx.rng.random() as f32,
                None => (cx.rng.random() * 1.1) as f32,
            };
            i64::from(level.to_bits())
        }
        other => unreachable!("no jgl draw kind {other}"),
    }))
}
