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

/// A sound of a kind (step_sound's): its slot 0 deletes it; of no mixer's channel (16), which the
/// mixer's removal leaves.
fn sound(cx: &mut Cx) -> R<i64> {
    step_sound(cx)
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
        // The sounds' load asks unit_type_art_has, whose stub answers either way: there every kind has its
        // FLC, so that each answer is one of a real art's.
        let has = k == 1 || cx.ctx.function == "animation_load_sounds" || match edge {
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
            // Its data and header, as its open leaves them (a frame's milliseconds a direction, its frames
            // in each, at least one), or none, as its close leaves them.
            if cx.rng.random() < 0.8 {
                let mut header = vec![0u8; 0x80];
                let frames = cx.rng.randrange(1, 21) as u16;
                header[0x62..0x64].copy_from_slice(&frames.to_le_bytes());
                let ms = (cx.rng.choice(&[33, 50, 100]) * i64::from(frames)) as u32;
                header[0x6C..0x70].copy_from_slice(&ms.to_le_bytes());
                let h = place_bytes(cx, &header)?;
                cx.st.write(flc + 0x44, &d(h));
                cx.st.write(flc + 0x58, &d(h));
            } else {
                cx.st.write(flc + 0x44, &d(0));
                cx.st.write(flc + 0x58, &d(0));
            }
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
    animation_with(cx, edge, with_art, None)
}

/// An animation (animation-object's), its art `art` where given.
fn animation_with(cx: &mut Cx, edge: Option<usize>, with_art: bool, art: Option<i64>) -> R<i64> {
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
    let art = match art {
        Some(a) => a,
        None if with_art || cx.rng.random() < 0.7 => unit_type_art(cx, edge)?,
        None => 0,
    };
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
    // The arts it loaded (a unit type's art each: its slot 0 deletes it, its slot 0x18 gives the INI's
    // path at its 4, as method_dword_at_4 does), each with its users; one that no animation holds is
    // also in the released list, with the refreshes left before it is freed.
    let n = if edge == Some(0) { 0 } else { cx.rng.randrange_to(4) };
    let mut arts = Vec::with_capacity(n as usize);
    let mut names = Vec::with_capacity(n as usize);
    let mut released = Vec::new();
    for k in 0..n {
        let art = place(cx, ART_SIZE)?;
        let bytes = cx.rng.randbytes(ART_SIZE as usize);
        cx.st.write(art, &bytes);
        write_table(cx, art, &[(0, "thiscall1"), (0x18, "sprite_palette_part")])?;
        let name = format!("Art\\Units\\Unit{k}\\Unit{k}.INI").into_bytes();
        let path = string(cx, &name)?;
        cx.st.write(art + 4, &d(path));
        // Its FLCs by kind none (a table of nulls, its sounds' paths none).
        cx.st.write(art + 0x188, &vec![0u8; 4 * KINDS as usize]);
        cx.st.write(art + 0x138, &words(&[cx.places["unit_art_flcs_vtable"], art + 0x188, KINDS, KINDS]));
        let held = cx.rng.random() < 0.6;
        let (users, countdown) = if held { (cx.rng.randrange(1, 4), 0) } else { (0, cx.rng.randrange(1, 11)) };
        cx.st.write(art + 0x20C, &words(&[users, countdown]));
        if !held {
            released.push(art);
        }
        arts.push(art);
        names.push(name);
    }
    list_at(cx, at + 0x90, &released)?;
    list_at(cx, at + 0x9C, &arts)?;
    cx.ctx.set(UnitsArtWorld { arts, names });
    let palettes = art_list(cx, true)?;
    cx.st.write(cx.places["unit_art_palettes"], &d(palettes));
    let sheets = art_list(cx, false)?;
    cx.st.write(cx.places["unit_art_sheets"], &d(sheets));
    let shades = if cx.rng.random() < 0.2 { 0 } else { place(cx, 0x40)? };
    cx.st.write(cx.places["resource_shade"], &d(shades));
    Ok(at)
}

/// A kind's sound as the step plays it: deleted (slot 0), played (0x1c), stopped (0x20), asked
/// whether it plays (0x5c) and moved to a frame (0x130) where its flags (0x44) ask (0x20); of no
/// mixer's channel.
fn step_sound(cx: &mut Cx) -> R<i64> {
    let s = place(cx, 0x60)?;
    write_table(cx, s, &[(0, "thiscall1"), (0x1C, "thiscall0"), (0x20, "thiscall0"), (0x5C, "sound_playing"), (0x130, "thiscall1")])?;
    cx.st.write(s + 0x3C, &d(16));
    cx.st.write(s + 0x44, &d(cx.rng.choice(&[0, 0x20, 0x28])));
    Ok(s)
}

/// A float's bits.
fn fbits(v: f32) -> i64 {
    i64::from(v.to_bits())
}

/// An animation as the animator steps it (animation_update's `this`, and its step's parts'): its art a
/// unit type's art whose frames' counts and seconds its kinds' FLCs give, with its sounds; its kind and
/// direction, those it faces and where it goes (where it is, or a few tiles off), the seconds left of its
/// frame, of its step and of its move on each axis, its speed, its idle wait (run out now and then), the
/// kinds noted by its last step, and its unit: a unit of one of the scenario's types or none (an effect's).
/// The kinds' tables (unit_art_actions, unit_art_directions) give a kind (or none) and a direction each.
fn step_animation(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = animation_with(cx, edge, true, None)?;
    let art = word(cx, a + 0xE4);
    // The art's sounds by kind, none or one each.
    let mut sounds = Vec::with_capacity(KINDS as usize);
    for _ in 0..KINDS {
        sounds.push(if cx.rng.random() < 0.5 { 0 } else { step_sound(cx)? });
    }
    let table = place_bytes(cx, &words(&sounds))?;
    cx.st.write(art + 0x178, &words(&[cx.places["unit_art_sounds_vtable"], table, 0x14, KINDS]));
    for k in 0..KINDS {
        let s = if cx.rng.random() < 0.5 { 0 } else { step_sound(cx)? };
        cx.st.write(a + 0x138 + 4 * k, &d(s));
    }
    // A kind its art has (one it lacks never plays: animation_update plays the idle kind instead, and
    // animation_play falls back to it, 0x0040288f).
    let flcs = word(cx, art + 0x13C);
    let mut kinds = Vec::new();
    for k in 0..KINDS {
        if word(cx, flcs + 4 * k) != 0 {
            kinds.push(k);
        }
    }
    // Now and then, for its update, a kind it lacks, which a worker's job sets unasked
    // (unit_set_worker_animation, 0x00406955).
    let lacking: Vec<i64> = (0..KINDS).filter(|k| !kinds.contains(k)).collect();
    let kind = if cx.ctx.function == "animation_update" && !lacking.is_empty() && cx.rng.random() < 0.3 {
        *cx.rng.choice_ref(&lacking)
    } else {
        *cx.rng.choice_ref(&kinds)
    };
    let direction = cx.rng.randrange(1, 9);
    // Its second player attached where it draws it (animation_draw_extra's art of version 0), as the
    // first.
    if cx.ctx.function == "animation_draw_extra" {
        player_at(cx, a + 0x58, true)?;
        player_at(cx, a + 0x9C, true)?;
    }
    let facing = if cx.rng.random() < 0.7 { direction } else { cx.rng.randrange(1, 9) };
    let (x, y) = (cx.rng.randrange(0, 360) * 64 + 64, cx.rng.randrange(0, 360) * 32 + 32);
    let (to_x, to_y) = match edge_or_randrange(cx, edge, 4) {
        0 | 1 => (x, y),
        2 => (x + cx.rng.choice(&[-64, 64, 0]), y + cx.rng.choice(&[-32, 32, 0])),
        _ => (x + cx.rng.randrange(-200, 201), y + cx.rng.randrange(-100, 101)),
    };
    let queued = if cx.rng.random() < 0.6 { 0 } else { cx.rng.randrange_to(KINDS) };
    cx.st.write(a + 0x8, &words(&[direction, queued]));
    cx.st.write(a + 0x18, &words(&[x, y, facing, kind, to_x, to_y]));
    let counts = word(cx, art + 0x1E8);
    let count = word(cx, counts + 4 * kind);
    let frame = cx.rng.randrange(0, count.max(1) + 1);
    let lengths = word(cx, art + 0x1D8);
    let length = f32::from_bits(word(cx, lengths + 4 * kind) as u32);
    let speed = *cx.rng.choice_ref(&[1.0f32, 1.0, 0.5, 2.0]);
    let floats = [
        fbits(*cx.rng.choice_ref(&[0.0f32, 0.016, 0.033, 0.1, 0.25, 0.5])),
        fbits(length * *cx.rng.choice_ref(&[0.0f32, 0.3, 0.9, 1.0])),
        fbits(*cx.rng.choice_ref(&[0.0f32, 0.1, 0.5, 2.0])),
        fbits(*cx.rng.choice_ref(&[0.0f32, 0.1, 0.5, 2.0])),
    ];
    cx.st.write(a + 0xEC, &words(&floats));
    cx.st.write(a + 0xFC, &words(&[frame, fbits(length / speed), fbits(speed), 2]));
    let flags = [cx.rng.choice(&[0u8, 0, 1]), 1];
    cx.st.write(a + 0x110, &flags);
    let noted = [cx.rng.randrange_to(KINDS), if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange_to(KINDS) },
        cx.rng.randrange(1, 9), cx.rng.randrange(1, 9)];
    cx.st.write(a + 0x114, &words(&noted));
    cx.st.write(a + 0x124, &[0u8, cx.rng.choice(&[0u8, 1]), 1]);
    let wait = *cx.rng.choice_ref(&[-1.0f32, -0.01, 0.0, 5.0, 120.0]);
    cx.st.write(a + 0x130, &d(fbits(wait)));
    cx.st.write(a + 0x185, &[cx.rng.choice(&[0u8, 1]), cx.rng.choice(&[0u8, 0, 1])]);
    // Its unit: of one of the scenario's types, whose class the step asks (an aircraft's flight), or none.
    let unit = if cx.rng.random() < 0.3 {
        0
    } else {
        // The scenario's unit types as the rules' worlds make them (unit_queries::rules), of each class.
        let rules = civ3_gen_units::unit_queries::rules(cx, None)?;
        let u = place(cx, 0x404)?;
        cx.st.write(u + 0x40, &d(cx.rng.randrange_to(rules.n)));
        u
    };
    cx.st.write(a + 0x134, &d(unit));
    let current = if unit != 0 && cx.rng.random() < 0.5 { unit } else { 0 };
    cx.st.write(cx.places["current_unit"], &d(current));
    // The kinds' tables, by kind and direction (unit_art_init_tables's): a kind of the 19 or none, a direction.
    let n = (KINDS * 9) as usize;
    let mut actions = Vec::with_capacity(n);
    let mut directions = Vec::with_capacity(n);
    for _ in 0..n {
        actions.push(if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange_to(KINDS) });
        directions.push(cx.rng.randrange(1, 9));
    }
    cx.st.write(cx.places["unit_art_actions"], &words(&actions));
    cx.st.write(cx.places["unit_art_directions"], &words(&directions));
    Ok(a)
}

/// A unit's INI as the art's reader reads it (Art\Units\<unit>\<unit>.INI), in the stdio world's
/// files: its sections and keys as the install's INIs have them, each line of a key and its value now
/// and then missing, spaced around its '=', without its '=' or its value, or after a key that its own
/// name starts (ATTACK before ATTACK1), with comments and empty lines; its numbers within an int's.
fn ini_text(cx: &mut Cx) -> Vec<u8> {
    let mut text = Vec::new();
    // A key without its value only where the reader reads a string (a number's malformed line is
    // docs/re/departures.md's "An INI's number that is no number").
    let numbers = ["Normal Speed", "Fast Speed", "VERSION", "ShowLaunch"];
    let line = |cx: &mut Cx, text: &mut Vec<u8>, key: &str, value: &str| {
        if cx.rng.random() < 0.1 {
            return;
        }
        let sep = *cx.rng.choice_ref(&["=", " = ", "= ", "=", "="]);
        text.extend_from_slice(key.as_bytes());
        if !numbers.contains(&key) && cx.rng.random() < 0.05 {
            text.extend_from_slice(b"\r\n");
            return;
        }
        text.extend_from_slice(sep.as_bytes());
        text.extend_from_slice(value.as_bytes());
        text.extend_from_slice(b"\r\n");
    };
    text.extend_from_slice(b"; a unit's animations\r\n\r\n[Speed]\r\n");
    let normal = cx.rng.choice(&[100, 225, 50, 0, -3]).to_string();
    line(cx, &mut text, "Normal Speed", &normal);
    let fast = cx.rng.choice(&[150, 200, 1]).to_string();
    line(cx, &mut text, "Fast Speed", &fast);
    if cx.rng.random() < 0.5 {
        text.extend_from_slice(b"\r\n[Version]\r\n");
        let v = cx.rng.choice(&[0, 1, 2]).to_string();
        line(cx, &mut text, "VERSION", &v);
    }
    text.extend_from_slice(b"\r\n[Palette]\r\n");
    let pal = *cx.rng.choice_ref(&["", "Palette.pcx", "..\\Palettes\\ntp00.pcx"]);
    line(cx, &mut text, "PALETTE", pal);
    text.extend_from_slice(b"\r\n[Animations]\r\n");
    let names = ["BLANK", "DEFAULT", "RUN", "ATTACK1", "ATTACK2", "ATTACK3", "DEATH", "FORTIFY", "FIDGET", "VICTORY"];
    for (k, name) in names.iter().enumerate() {
        if *name == "ATTACK1" && cx.rng.random() < 0.2 {
            line(cx, &mut text, "ATTACK", "Prefix.flc");
        }
        let value = if k == 0 { String::new() } else { format!("Unit{}.flc", cx.rng.randrange_to(3)) };
        line(cx, &mut text, name, &value);
    }
    let show = cx.rng.choice(&[0, 1]).to_string();
    line(cx, &mut text, "ShowLaunch", &show);
    text.extend_from_slice(b"\r\n[Timing]\r\n");
    for name in &names[1..] {
        let v = *cx.rng.choice_ref(&["0.5", "1.25", "0", "-2.5", "1e3", "abc"]);
        line(cx, &mut text, name, v);
    }
    text.extend_from_slice(b"\r\n[Sound Effects]\r\n");
    for name in &names[1..] {
        let v = *cx.rng.choice_ref(&["", "UnitAttack.wav", "UnitRun.amb", "CINIError"]);
        line(cx, &mut text, name, v);
    }
    text
}

const INI_FILE: &[u8] = b"u\\a.ini";
const INI_SIZE: i64 = 0x468;

/// The INI file of a unit type's art's read (civ3/engine/ini_file.cpp's reads): its folder and name of a
/// unit's INI of the stdio world's files, its section one of the INI's or another, its path as path()
/// leaves it, and its text reader as its constructor and init leave it (a line and a field of 0x104, no
/// stream), now and then with the INI's name from an earlier read.
fn ini_reading(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let text = ini_text(cx);
    crate::interface_art::text_files(cx, &[(INI_FILE, &text)])?;
    let at = place(cx, INI_SIZE)?;
    let bytes = cx.rng.randbytes(INI_SIZE as usize);
    cx.st.write(at, &bytes);
    let folder = string(cx, b"u")?;
    let name = string(cx, b"a.ini")?;
    cx.st.write(at, &words(&[cx.places["ini_file_vtable"], folder, name]));
    let mut path = INI_FILE.to_vec();
    path.push(0);
    cx.st.write(at + 0xC, &path);
    let sections = ["Speed", "Version", "Palette", "Animations", "Timing", "Sound Effects", "Missing", "Anim"];
    let section = match edge {
        Some(e) => sections[e % sections.len()],
        None => *cx.rng.choice_ref(&sections),
    };
    let mut sec = section.as_bytes().to_vec();
    sec.push(0);
    cx.st.write(at + 0x20C, &sec);
    let reader = at + 0x24C;
    cx.st.write(reader, &d(cx.places["text_reader_vtable"]));
    let mut own = if cx.rng.random() < 0.3 { INI_FILE.to_vec() } else { Vec::new() };
    own.push(0);
    cx.st.write(reader + 4, &own);
    // Each a heap block, with its header before it, which the trim of an empty line reads.
    let block = |cx: &mut Cx| -> R<i64> {
        let at = place(cx, 0x108)? + 4;
        cx.st.write(at - 4, &[0x11, 0x01, 0x00, 0x00]);
        Ok(at)
    };
    let line = block(cx)?;
    let field = block(cx)?;
    cx.st.write(reader + 0x20C, &words(&[0, 0, line, field]));
    cx.ctx.set(IniWorld(at));
    Ok(at)
}

#[derive(Clone, Copy)]
struct IniWorld(i64);

#[derive(Clone)]
struct ListNodes(Vec<i64>);

/// The arts the units' art loaded, and their INIs' paths.
#[derive(Clone)]
struct UnitsArtWorld {
    arts: Vec<i64>,
    names: Vec<Vec<u8>>,
}

/// An animation that holds one of the units' art's arts (one whose users are not 0), or that holds
/// none, its art one of those or a unit type's art of its own.
fn held_animation(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let world = cx.ctx.get::<UnitsArtWorld>().cloned().expect("a held-animation needs a units-art before it");
    let mut held = Vec::new();
    for art in &world.arts {
        if word(cx, art + 0x20C) > 0 {
            held.push(*art);
        }
    }
    let holds = !held.is_empty() && edge != Some(0) && cx.rng.random() < 0.8;
    let art = if holds {
        *cx.rng.choice_ref(&held)
    } else if !world.arts.is_empty() && cx.rng.random() < 0.5 {
        *cx.rng.choice_ref(&world.arts)
    } else {
        unit_type_art(cx, None)?
    };
    let a = animation_with(cx, edge, false, Some(art))?;
    cx.st.write(a + 0x111, &[u8::from(holds)]);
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
        "held-animation" => held_animation(cx, edge)?,
        // An art's INI's path as the callers of unit_art_load_animation give it: one the units' art has
        // loaded, in a buffer of its own, or another.
        "art-path" => {
            let world = cx.ctx.get::<UnitsArtWorld>().cloned().expect("an art-path needs a units-art before it");
            let name = if !world.names.is_empty() && edge != Some(0) && cx.rng.random() < 0.6 {
                cx.rng.choice_ref(&world.names).clone()
            } else {
                b"Art\\Units\\Other\\Other.INI".to_vec()
            };
            string(cx, &name)?
        }
        "step-animation" => step_animation(cx, edge)?,
        "animation-direction" => cx.rng.randrange(1, 9),
        // An update's seconds, a float: the animator's step (animations_step's, at most half a second).
        "animation-seconds" => fbits(*cx.rng.choice_ref(&[0.0f32, 0.016, 0.033, 0.1, 0.25, 0.5])),
        "ini-reading" => ini_reading(cx, edge)?,
        // The reads' arguments: the INI's section and path, which its callers pass (its own fields), a key
        // of its sections or another, an output of the reads' room and the string reads' default
        // (the units' art's str_none).
        "ini-section" => cx.ctx.get::<IniWorld>().expect("an ini-section needs an ini-reading").0 + 0x20C,
        "ini-path" => cx.ctx.get::<IniWorld>().expect("an ini-path needs an ini-reading").0 + 0xC,
        // A key the reader reads a number of (its Speed's, VERSION and the Show... flags), whose values the
        // INIs give as numbers.
        "ini-int-key" => {
            let keys: [&[u8]; 6] = [b"Normal Speed", b"Fast Speed", b"VERSION", b"ShowLaunch", b"ShowDrop", b"Missing"];
            let k = match edge {
                Some(e) => keys[e % keys.len()],
                None => *cx.rng.choice_ref(&keys),
            };
            string(cx, k)?
        }
        "ini-key" => {
            let keys: [&[u8]; 12] = [b"Normal Speed", b"Fast Speed", b"VERSION", b"PALETTE", b"DEFAULT", b"RUN", b"ATTACK1",
                b"ATTACK", b"DEATH", b"FIDGET", b"ShowLaunch", b"Missing"];
            let k = match edge {
                Some(e) => keys[e % keys.len()],
                None => *cx.rng.choice_ref(&keys),
            };
            string(cx, k)?
        }
        // The output's bytes before it are no white space (a caller's buffer follows a local of its
        // frame, "NULL" in read_string's), which the trim of an empty value reads.
        "ini-out" => {
            let at = place(cx, 0x204)? + 4;
            cx.st.write(at - 4, &[0x4E, 0x55, 0x4C, 0x4C]);
            at
        }
        "ini-default-string" => cx.places["str_none"],
        "animation-kind" => edge_or_randrange(cx, edge, KINDS) as i64,
        _ => unreachable!("animations: {}", k.base),
    };
    int(v)
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("animation-memory", 1),
        kind("animation-object", 2, &["thiscall0", "thiscall1", "sound_playing"]),
        kind("animation-with-art", 2, &["thiscall0", "thiscall1", "sound_playing", "sound_amb_load", "sound_amb_type"]),
        kind("unit-type-art", 2, &["thiscall0", "thiscall1", "sound_playing"]),
        KindDecl::new("flc-player", 1),
        kind("move-summary", 5, &["thiscall0", "thiscall1", "sound_playing"]),
        KindDecl::new("art-memory", 1),
        kind("units-art", 1, &["thiscall0", "thiscall1", "sprite_palette_part"]).wide(),
        KindDecl::new("units-art-memory", 1),
        kind("held-animation", 2, &["thiscall0", "thiscall1", "sound_playing"]).wide(),
        KindDecl::new("art-path", 2),
        KindDecl::new("ptr-list", 1),
        KindDecl::new("ptr-list-element", 3),
        KindDecl::new("ptr-list-iterator", 3),
        kind("step-animation", 4, &["thiscall0", "thiscall1", "sound_playing"]).wide(),
        KindDecl::new("animation-direction", 1),
        KindDecl::new("animation-seconds", 1),
        KindDecl::new("ini-reading", 8).files().wide(),
        KindDecl::new("ini-section", 1),
        KindDecl::new("ini-path", 1),
        KindDecl::new("ini-int-key", 6),
        KindDecl::new("ini-key", 12),
        KindDecl::new("ini-out", 1),
        KindDecl::new("ini-default-string", 1),
        KindDecl::new("animation-kind", KINDS),
    ];
    common::module("animations", kinds, value)
}
