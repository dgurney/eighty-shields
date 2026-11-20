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
//! - unit-type-art: a unit type's art as its INI's reader leaves it (its FLCs loaded, each once, their
//!   second ones, its sounds and their paths, its INI's path and its users): an FLC or none for each of the 19
//!   kinds (the reader's names, 0x00680758 to 0x006807a4), each FLC's player's sprite with the sizes
//!   and origin that its attach gives, the seconds of a frame of each kind (a frame's milliseconds of the
//!   FLC's header * 0.001, or 0 without one) and the frames of each (1 without an FLC), and its INI's
//!   ShowLaunch, ShowDrop and ShowAttackAnimOnce;
//! - flc-player: an FLC player alone as its constructor leaves it or attached;
//! - move-summary: an animation's summary (its 0x4, animation_complete's `this`) as a move leaves it:
//!   ended (where it goes, facing as its kind plays, nothing queued, as animation_arrive leaves it) or
//!   not, by any one of those;
//! - art-memory: a unit type's art's 0x220 bytes before its constructor;
//! - units-art: the units' art at its global as its constructor and the game leave it (its palettes,
//!   the arts it loaded and those released, the palettes' and sheets' lists and the dimmed colour
//!   tables), and units-art-memory, its bytes before its constructor;
//! - ptr-list, ptr-list-element and ptr-list-iterator: a std::list of a few nodes, one of its nodes,
//!   and an iterator of one;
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

/// An object of its own whose vtable's slots are `slots`' callbacks.
fn object(cx: &mut Cx, slots: Slots) -> R<i64> {
    let at = place(cx, 0x10)?;
    write_table(cx, at, slots)?;
    Ok(at)
}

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
            // Deleted through its slot 0 by the art's end.
            write_table(cx, flc, &[(0, "thiscall1")])?;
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
    // The FLCs it loaded, each once (the reader reuses one that two kinds name), and their second
    // ones, the same as the first where the version is not 0 (0x00404e2c), else others of its own.
    let mut loaded: Vec<i64> = Vec::new();
    for f in &flcs {
        if *f != 0 && !loaded.contains(f) {
            loaded.push(*f);
        }
    }
    let version = if cx.rng.random() < 0.8 { 0 } else { 1 };
    let mut loaded2 = Vec::with_capacity(loaded.len());
    for _ in 0..loaded.len() {
        let second = if version != 0 || cx.rng.random() < 0.5 { 0 } else { object(cx, &[(0, "thiscall1")])? };
        loaded2.push(second);
    }
    let room = |n: usize| if n == 0 { 0 } else { 0x14.max(n as i64) };
    let loaded_array = if loaded.is_empty() { 0 } else { place_bytes(cx, &words(&loaded))? };
    let loaded2_array = if loaded2.is_empty() { 0 } else { place_bytes(cx, &words(&loaded2))? };
    cx.st.write(art + 0x158, &words(&[cx.places["unit_art_flcs_vtable"], loaded_array, room(loaded.len()), loaded.len() as i64]));
    cx.st.write(art + 0x168, &words(&[cx.places["unit_art_flcs_vtable"], loaded2_array, room(loaded2.len()), loaded2.len() as i64]));
    let flcs2 = place_bytes(cx, &words(&vec![0; KINDS as usize]))?;
    cx.st.write(art + 0x148, &words(&[cx.places["unit_art_flcs_vtable"], flcs2, 0x14, KINDS]));
    // Its kinds' sounds: a WAV's sound or none, and a path where a kind's sound is not a WAV.
    let mut sounds = Vec::with_capacity(KINDS as usize);
    for k in 0..KINDS {
        let (snd, path) = match cx.rng.randrange_to(4) {
            0 => (sound(cx)?, 0),
            1 => (0, string(cx, b"Art\\Units\\Warrior\\attack.amb")?),
            _ => (0, 0),
        };
        sounds.push(snd);
        cx.st.write(art + 0x188 + 4 * k, &d(path));
    }
    let sound_array = place_bytes(cx, &words(&sounds))?;
    cx.st.write(art + 0x178, &words(&[cx.places["unit_art_sounds_vtable"], sound_array, 0x14, KINDS]));
    let path = if cx.rng.random() < 0.2 { 0 } else { string(cx, b"Art\\Units\\Warrior\\Warrior.INI")? };
    cx.st.write(art + 4, &d(path));
    cx.st.write(art + 0x134, &d(version));
    let users = cx.rng.randrange_to(4);
    cx.st.write(art + 0x20C, &words(&[users, if users == 0 { cx.rng.randrange(0, 11) } else { 0 }]));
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
    cx.st.write(art + 0x12C, &words(&[normal, fast]));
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

/// A palette of the engine's (0x58 bytes) as unit_art_load_palettes leaves one: its jgl palette made
/// or not yet, no effects running.
fn palette(cx: &mut Cx) -> R<i64> {
    let at = place(cx, 0x58)?;
    let jgl_palette = if cx.rng.random() < 0.5 { 0 } else { place(cx, 0x10)? };
    let vtable = table(cx, &[(0, "thiscall0")])?;
    cx.st.write(at, &words(&[vtable, jgl_palette]));
    for k in 0..5 {
        cx.st.write(at + 8 + 16 * k, &words(&[-1, 0, 0, 0]));
    }
    Ok(at)
}

/// A std::list's head at `head_at` of nodes of `values`, as ptr_list_insert links them.
fn list_at(cx: &mut Cx, head_at: i64, values: &[i64]) -> R<i64> {
    let head = place(cx, 0xC)?;
    let mut nodes = Vec::with_capacity(values.len());
    for _ in values {
        nodes.push(place(cx, 0xC)?);
    }
    let all: Vec<i64> = std::iter::once(head).chain(nodes.iter().copied()).collect();
    let n = all.len();
    for (i, at) in all.iter().enumerate() {
        let value = if i == 0 { cx.rng.getrandbits(32) } else { values[i - 1] };
        cx.st.write(*at, &words(&[all[(i + 1) % n], all[(i + n - 1) % n], value]));
    }
    cx.st.write(head_at, &words(&[head, values.len() as i64]));
    Ok(head)
}

/// A dword list of the units' art's (the palettes', the sheets'): none, or one whose slot 0 deletes
/// it, of palettes or of sheets (deleted through their slot 0), some null.
fn art_list(cx: &mut Cx, palettes: bool) -> R<i64> {
    if cx.rng.random() < 0.2 {
        return Ok(0);
    }
    let n = cx.rng.randrange_to(5);
    let mut items = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let item = if cx.rng.random() < 0.2 {
            0
        } else if palettes {
            palette(cx)?
        } else {
            object(cx, &[(0, "thiscall1")])?
        };
        items.push(item);
    }
    let array = if n == 0 { 0 } else { place_bytes(cx, &words(&items))? };
    let list = place(cx, 0x10)?;
    let vtable = table(cx, &[(0, "thiscall1")])?;
    cx.st.write(list, &words(&[vtable, array, n.max(0x14), n]));
    Ok(list)
}

/// The units' art at its global, as its constructor and the game leave it: its palettes made or not,
/// the arts it loaded (each deleted through its slot 0) and those no animation holds (of those), and
/// the palettes' and sheets' lists and the dimmed colour tables (globals::resource_shade).
fn units_art(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["unit_art"];
    let bytes = cx.rng.randbytes(0xA4);
    cx.st.write(at, &bytes);
    cx.st.write(at, &d(cx.places["unit_art_vtable"]));
    for k in 0..32 {
        let p = if edge == Some(0) || cx.rng.random() < 0.4 { 0 } else { palette(cx)? };
        cx.st.write(at + 4 + 4 * k, &d(p));
    }
    let n = if edge == Some(0) { 0 } else { cx.rng.randrange_to(4) };
    let mut arts = Vec::with_capacity(n as usize);
    for _ in 0..n {
        arts.push(object(cx, &[(0, "thiscall1")])?);
    }
    let released: Vec<i64> = arts.iter().copied().filter(|_| cx.rng.random() < 0.5).collect();
    list_at(cx, at + 0x90, &released)?;
    list_at(cx, at + 0x9C, &arts)?;
    let palettes = art_list(cx, true)?;
    cx.st.write(cx.places["unit_art_palettes"], &d(palettes));
    let sheets = art_list(cx, false)?;
    cx.st.write(cx.places["unit_art_sheets"], &d(sheets));
    let shades = if cx.rng.random() < 0.2 { 0 } else { place(cx, 0x40)? };
    cx.st.write(cx.places["resource_shade"], &d(shades));
    Ok(at)
}

#[derive(Clone)]
struct ListNodes(Vec<i64>);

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
        "art-memory" => {
            let bytes = cx.rng.randbytes(ART_SIZE as usize);
            place_bytes(cx, &bytes)?
        }
        "units-art" => units_art(cx, edge)?,
        "units-art-memory" => {
            let at = cx.places["unit_art"];
            let bytes = cx.rng.randbytes(0xA4);
            cx.st.write(at, &bytes);
            at
        }
        // A std::list's holder (its 0x4 the head, its 0x8 the size) of one to three nodes, and one of its
        // nodes, which ptr_list_erase's callers erase (never the head).
        "ptr-list" => {
            let n = cx.rng.randrange(1, 4);
            let values: Vec<i64> = (0..n).map(|_| cx.rng.getrandbits(32)).collect();
            let at = place(cx, 0xC)?;
            let head = list_at(cx, at + 4, &values)?;
            let mut nodes = Vec::new();
            let mut node = word(cx, head);
            while node != head {
                nodes.push(node);
                node = word(cx, node);
            }
            cx.ctx.set(ListNodes(nodes));
            at
        }
        "ptr-list-element" => {
            let ListNodes(nodes) = cx.ctx.get::<ListNodes>().cloned().expect("a ptr-list-element needs a ptr-list before it");
            let i = match edge {
                Some(e) => e % nodes.len(),
                None => cx.rng.randrange_to(nodes.len() as i64) as usize,
            };
            nodes[i]
        }
        // An iterator (a dword holding a node) of a list of none to two nodes, at its head or a node.
        "ptr-list-iterator" => {
            let n = edge_or_randrange(cx, edge, 3) as i64;
            let values: Vec<i64> = (0..n).map(|_| cx.rng.getrandbits(32)).collect();
            let holder = place(cx, 0xC)?;
            let head = list_at(cx, holder + 4, &values)?;
            let node = if n == 0 || cx.rng.random() < 0.3 { head } else { word(cx, head) };
            let it = place(cx, 4)?;
            cx.st.write(it, &d(node));
            it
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
        kind("unit-type-art", 2, &["thiscall1"]),
        KindDecl::new("flc-player", 1),
        kind("move-summary", 5, &["thiscall1"]),
        KindDecl::new("art-memory", 1),
        kind("units-art", 1, &["thiscall0", "thiscall1"]),
        KindDecl::new("units-art-memory", 1),
        KindDecl::new("ptr-list", 1),
        KindDecl::new("ptr-list-element", 3),
        KindDecl::new("ptr-list-iterator", 3),
        KindDecl::new("animation-kind", KINDS),
    ];
    common::module("animations", kinds, value)
}
