//! The animation class and a unit type's art (civ3/engine/animation.cpp, animation_ends.cpp,
//! civ3/include/civ3/engine/animation.h):
//!
//! - animation-memory: an animation's 0x188 bytes before its constructor, as operator new or a unit's
//!   or a city's block leaves them;
//! - animation-object: an animation as its constructor and the game leave it: its vtables, its summary's
//!   place, kind and direction, its kinds' sounds none or sounds of no mixer's channel (16, as one that
//!   is not playing), its FLC players as their constructor leaves them or attached to an FLC (a live
//!   sprite of jgl's), its list's array none or a block, and its art none or a unit type's art;
//! - animation-with-art: one whose art is a unit type's art;
//! - unit-type-art: a unit type's art as its INI's reader leaves it: an FLC or none for each of the 19
//!   kinds (the reader's names, 0x00680758 to 0x006807a4), each FLC's player's sprite with the sizes
//!   and origin that its attach gives, the seconds of a frame of each kind (a frame's milliseconds of the
//!   FLC's header * 0.001, or 0 without one) and the frames of each (1 without an FLC), and its INI's
//!   ShowLaunch, ShowDrop and ShowAttackAnimOnce;
//! - flc-player: an FLC player alone as its constructor leaves it or attached;
//! - move-summary: an animation's summary (its 0x4, animation_complete's `this`) as a move leaves it:
//!   ended (where it goes, facing as its kind plays, nothing queued, as animation_arrive leaves it) or
//!   not, by any one of those;
//! - animation-kind: one of the 19 kinds.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, kind, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

pub const ANIMATION_SIZE: i64 = 0x188;
pub const ART_SIZE: i64 = 0x220;
pub const KINDS: i64 = 19;
const PLAYER_SIZE: i64 = 0x44;

fn f32w(v: f32) -> [u8; 4] {
    v.to_le_bytes()
}

/// A sound of a kind: its slot 0 deletes it; of no mixer's channel (16), as one not playing, which
/// the mixer's removal leaves.
fn sound(cx: &mut Cx) -> R<i64> {
    let s = place(cx, 0x60)?;
    write_table(cx, s, &[(0, "thiscall1")])?;
    cx.st.write(s + 0x3C, &d(16));
    Ok(s)
}

/// An FLC player at `at`, as its constructor leaves it (no FLC, its sprite empty, no frame, direction
/// -1) or attached to an FLC, its sprite then live: jgl's sprite, the sizes and origin the header gave.
fn player_at(cx: &mut Cx, at: i64, attached: bool) -> R<()> {
    let mut words_ = vec![cx.places["flc_player_vtable"], 0, cx.places["sprite_vtable"], 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    if attached {
        let flc = place(cx, 0x84)?;
        words_[1] = flc;
        let jgl_sprite = place(cx, 0x10)?;
        words_[4] = jgl_sprite;
        let w = cx.rng.randrange(8, 241);
        let h = cx.rng.randrange(8, 241);
        let (tw, th) = (cx.rng.randrange(1, w + 1), cx.rng.randrange(1, h + 1));
        words_[6] = tw;
        words_[7] = th;
        words_[8] = w;
        words_[9] = h;
        words_[10] = cx.rng.randrange(-w, 1);
        words_[11] = cx.rng.randrange(-h, 1);
        words_[12] = 1;
    }
    // The cache (0x34), the next frame's chunk (0x38), the frame (0x3c) and the direction (0x40).
    words_[13] = 0;
    words_[14] = 0;
    words_[15] = if attached { cx.rng.randrange_to(20) } else { 0 };
    words_[16] = if attached { cx.rng.randrange(-1, 8) } else { -1 };
    cx.st.write(at, &words(&words_));
    Ok(())
}

pub fn unit_type_art(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let art = place(cx, ART_SIZE)?;
    let bytes = cx.rng.randbytes(ART_SIZE as usize);
    cx.st.write(art, &bytes);
    cx.st.write(art, &d(cx.places["unit_type_art_vtable"]));
    let mut flcs = Vec::with_capacity(KINDS as usize);
    let mut lengths = Vec::with_capacity(KINDS as usize);
    let mut counts = Vec::with_capacity(KINDS as usize);
    for k in 0..KINDS {
        // The idle kind (1) always has its FLC, as every unit's INI names one; the others mostly.
        let has = k == 1 || match edge {
            Some(0) => false,
            Some(1) => true,
            _ => cx.rng.random() < 0.6,
        };
        if has {
            let flc = place(cx, 0x84)?;
            let p = cx.rng.random() < 0.8;
            player_at(cx, flc, p)?;
            flcs.push(flc);
            let ms = cx.rng.choice(&[33, 50, 66, 100, 125, 200]);
            lengths.push(ms as f32 * 0.001f32);
            counts.push(cx.rng.randrange(1, 40));
        } else {
            flcs.push(0);
            lengths.push(0.0);
            counts.push(1);
        }
    }
    let table = place_bytes(cx, &words(&flcs))?;
    let length_bytes: Vec<u8> = lengths.iter().flat_map(|v| f32w(*v)).collect();
    let length_table = place_bytes(cx, &length_bytes)?;
    let count_table = place_bytes(cx, &words(&counts))?;
    let list = |vtable: i64, array: i64| words(&[vtable, array, 0x14, KINDS]);
    cx.st.write(art + 0x138, &list(cx.places["unit_art_flcs_vtable"], table));
    cx.st.write(art + 0x1D4, &list(cx.places["unit_art_lengths_vtable"], length_table));
    cx.st.write(art + 0x1E4, &list(cx.places["unit_art_counts_vtable"], count_table));
    let normal = cx.rng.choice(&[100, 75, 125]);
    let fast = cx.rng.choice(&[150, 100, 200]);
    cx.st.write(art + 0x12C, &words(&[normal, fast, 0]));
    let flag = |cx: &mut Cx, default: i64| if cx.rng.random() < 0.7 { default } else { 1 - default };
    let flags = [flag(cx, 1), flag(cx, 1), flag(cx, 0)];
    cx.st.write(art + 0x214, &words(&flags));
    Ok(art)
}

pub fn animation_object(cx: &mut Cx, edge: Option<usize>, with_art: bool) -> R<i64> {
    let a = place(cx, ANIMATION_SIZE)?;
    let bytes = cx.rng.randbytes(ANIMATION_SIZE as usize);
    cx.st.write(a, &bytes);
    let direction = cx.rng.randrange(1, 9);
    let kind = cx.rng.randrange_to(KINDS);
    let (x, y) = (cx.rng.randrange(0, 362) * 64 + 64, cx.rng.randrange(0, 362) * 32 + 32);
    let summary = [
        cx.places["animation_vtable"],
        cx.places["animation_summary_vtable"],
        direction,
        cx.rng.choice(&[0, 0, 1, 3, 6]),
        0,
        0,
        x,
        y,
        cx.rng.randrange(1, 9),
        kind,
        x,
        y,
    ];
    cx.st.write(a, &words(&summary));
    cx.st.write(a + 0x30, &f32w(0.5));
    cx.st.write(a + 0x34, &d(-1));
    let array = if edge == Some(0) || cx.rng.random() < 0.6 { 0 } else { place(cx, 0x10)? };
    cx.st.write(a + 0x44, &words(&[cx.places["animation_list_vtable"], array, if array != 0 { 4 } else { 0 }, 0]));
    let attached = !matches!(edge, Some(0)) && cx.rng.random() < 0.7;
    player_at(cx, a + 0x58, attached)?;
    player_at(cx, a + 0x9C, false)?;
    let art = if with_art || cx.rng.random() < 0.7 { unit_type_art(cx, edge)? } else { 0 };
    cx.st.write(a + 0xE4, &d(art));
    for k in 0..KINDS {
        let s = if edge == Some(0) || cx.rng.random() < 0.6 { 0 } else { sound(cx)? };
        cx.st.write(a + 0x138 + 4 * k, &d(s));
    }
    Ok(a)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    let v = match &*k.base {
        "animation-memory" => {
            let bytes = cx.rng.randbytes(ANIMATION_SIZE as usize);
            place_bytes(cx, &bytes)?
        }
        "animation-object" => animation_object(cx, edge, false)?,
        "animation-with-art" => animation_object(cx, edge, true)?,
        "unit-type-art" => unit_type_art(cx, edge)?,
        "flc-player" => {
            let at = place(cx, PLAYER_SIZE)?;
            let attached = edge != Some(0) && cx.rng.random() < 0.6;
            player_at(cx, at, attached)?;
            at
        }
        "move-summary" => {
            let a = animation_object(cx, edge, false)?;
            let (x, y) = (cx.rng.randrange(0, 362) * 64 + 64, cx.rng.randrange(0, 362) * 32 + 32);
            let direction = cx.rng.randrange(1, 9);
            let mut words_ = [direction, 0, x, y, direction, x, y];
            match edge_or_randrange(cx, edge, 5) {
                0 => {}
                1 => words_[5] = x + cx.rng.choice(&[-64, 64, 32]),
                2 => words_[6] = y + cx.rng.choice(&[-32, 32, 16]),
                3 => words_[4] = direction % 8 + 1,
                _ => words_[1] = cx.rng.choice(&[1, 3, 6, 7]),
            }
            cx.st.write(a + 0x8, &words(&words_[0..2]));
            cx.st.write(a + 0x18, &words(&words_[2..5]));
            cx.st.write(a + 0x28, &words(&words_[5..7]));
            a + 4
        }
        "animation-kind" => edge_or_randrange(cx, edge, KINDS) as i64,
        _ => unreachable!("animations: {}", k.base),
    };
    int(v)
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("animation-memory", 1),
        kind("animation-object", 2, &["thiscall1"]),
        kind("animation-with-art", 2, &["thiscall1"]),
        KindDecl::new("unit-type-art", 2),
        KindDecl::new("flc-player", 1),
        kind("move-summary", 5, &["thiscall1"]),
        KindDecl::new("animation-kind", KINDS),
    ];
    common::module("animations", kinds, value)
}
