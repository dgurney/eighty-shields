//! The palace's view (civ3/ui/palace_view.cpp, civ3/include/civ3/game/palace.h's PalaceView).
//!
//! - palace-view-loaded: the global palace_view as its load (palace_view_load, 0x0057b550) leaves it while it shows:
//!   its window's vtable (close, 8; run, 0x110; refresh, 0x124), the screen player's palace (its places built in
//!   their styles, its levels to build and built), its close button's place at the picture's top right, its buttons
//!   (their vtables' slots that it calls: close, refresh and reset), its pictures (sprites of the sizes their files
//!   give), each style's parts (sprites, how many, at most 32, and the places each needs built first, of the places
//!   before it), the parts' places on the picture, its surface of the parts to choose (eight-bit pixels, each the
//!   index of the part drawn there or 0xff), the style shown, the most parts of a style, the part under the mouse
//!   (one of those, or none) and whether its load succeeded (now and then not: its paint closes it); the screen's
//!   size (1024 by 768, or 1280 by 1024) and the screen player (a phase player's world, city_turn::phase_world), its
//!   flag of the instructions shown or not.
//! - palace-view-unloaded: the same view as its constructor or its unload leaves it for its load or its showing
//!   (no style's arrays, its style none or kept, its surface of the parts without a jgl surface or with an old one),
//!   with what its load reads: Text\PalaceView.txt's sections, in the order the load opens them, as the global text
//!   reader's stub gives their lines (consts::TEXT_LINES: each style's PVFNAME_, its count, at most 32 but now and
//!   then more, and a picture's name a part; its PVRULES_, a string of 0 and 1 a part, now and then of another
//!   length or with another character; its PVICONS_, three names; then PV_SPRITE_XLOCS and _YLOCS, a place's x and y
//!   a line of the most parts of a style, now and then one below 0), the reader's line and field buffers, the pictures
//!   pcx_read's stub reads (marks::hall_of_fame::HOF_IMAGE: a jgl surface of a picture's size, or none) and the stubs'
//!   answers, all of success but where one fails (Ctx::first_results).
//! - palace-view-palace: the palace that the view's showing is called with, the screen player's (palace_view_show's
//!   callers: player_production.cpp, main_screen.cpp, main_gui.cpp, 0x0046a3e0).
//! - palace-view-x, palace-view-y: the pointer's place on the screen, over the surface of the parts to choose mostly.
//! - palace-view-button: the id of one of its buttons (the close button's, 5, and the styles', 0 to 4).
//! - palace-view-places: the most parts of a style that the global view's load left, 0 before any load.
//! - screen-key-char: the sign-extended character of a key a screen's slot 0x8c is called with.
//! - palace-network and its arguments: the network object at its global (mp_object) as a network game's
//!   connection leaves it (its state at 0x2060, 0 to 4), and the screen player's palace that the view's click sends.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_cities::city_turn::{phase_world, PHASE_GUESTS};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::{place as place_bytes, read32};
use civ3_gen_world::cx::Cx;

// PalaceView's fields (civ3/include/civ3/game/palace.h).
const SIZE: usize = 0x344C;
const SURFACE_PART: usize = 0x274;
const PALACE: usize = 0x574;
const CLOSE_BOX: usize = 0x578;
const CLOSE_BUTTON: usize = 0x588;
const STYLE_BUTTONS: usize = 0xC5C;
const BUTTON_SIZE: usize = 0x6D4;
const STYLE_PICTURES: usize = 0x2E80;
const PICTURE: usize = 0x3114;
const STYLE_SPRITES: usize = 0x3140;
const SURFACE: usize = 0x3154;
const PLACES: usize = 0x340C;
const STYLE: usize = 0x3410;
const PART_COUNTS: usize = 0x3414;
const PART_NEEDS: usize = 0x3428;
const MOST_PARTS: usize = 0x343C;
const HOVER: usize = 0x3440;
const PENDING_KEY: usize = 0x3444;
const LOADED: usize = 0x3448;
// The key that the run's callback leaves as the one to post on (callbacks), in the object's padding.
const RUN_KEY: usize = 0x3449;
const SPRITE: i64 = 0x2C;
const STYLES: i64 = 5;
// A palace's fields (palace.h's Palace).
const PALACE_SIZE: i64 = 0xB0;
const ACHIEVEMENTS: i64 = 0x1C;
const PARTS: i64 = 0x20;
const LEVELS_OFFERED: i64 = 0xA0;
// A player's flags (player.h's 0x40) and the flag of the instructions shown.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_FLAGS: i64 = 0x40;
const INSTRUCTIONS_SHOWN: i64 = 0x80;
// The surface of the parts to choose: its pixels' side, which the pointer's places mostly fall in.
const PARTS_SIDE: i64 = 8;
// The stubs' answers that the load's world gives (Ctx::first_results): the queue's whole length.
const QUEUE: usize = 64;
// The interface's sound of a part under the mouse, the sounds' size (SoundProxy's) and their inner object.
const HOVER_SOUND: i64 = 0x12;
const SOUND_SIZE: i64 = 0x6C;
const SOUND_INNER: i64 = 0x40;
// The network object's state of its connection.
const CONNECTION: i64 = 0x2060;

/// The kinds' guests: a window's, a drawing surface's and the phase world's.
fn guests() -> Vec<&'static str> {
    let phase: Vec<&'static str> = PHASE_GUESTS.iter().map(|g| g.0).collect();
    common::distinct(&[&["thiscall0", "thiscall1", "thiscall3", "window_run", "palace_view_run", "sound_loaded"][..], drawing::GUEST_NAMES, &phase[..]].concat())
}

/// The screen's size: the game's (1024 by 768), or a larger one's.
fn screen(cx: &mut Cx) -> (i64, i64) {
    let (w, h) = *cx.rng.choice_ref(&[(1024, 768), (1024, 768), (1280, 1024)]);
    cx.st.write32(cx.places["screen_width"], w);
    cx.st.write32(cx.places["screen_height"], h);
    (w, h)
}

/// The screen player, a phase world's player, with its flag of the instructions shown or not.
fn screen_player(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    cx.ctx.civ_world = true;
    phase_world(cx, edge)?;
    let id = cx.ctx.phase_id.expect("phase_world sets its player");
    cx.st.write32(cx.places["screen_player"], id);
    cx.ctx.screen_player = Some(id);
    let flags_at = cx.places["players"] + PLAYER_SIZE * id + PLAYER_FLAGS;
    let flags = read32(cx.st, flags_at);
    let shown = if cx.rng.random() < 0.5 { INSTRUCTIONS_SHOWN } else { 0 };
    cx.st.write32(flags_at, (flags & !INSTRUCTIONS_SHOWN) | shown);
    Ok(id)
}

/// The screen player's palace, as its rules and the view's builds leave it: its places built (those that the
/// most parts of a style give), each in a style, the levels built at least those places, those to build and
/// offered.
fn palace(cx: &mut Cx, id: i64, most: i64) -> R<i64> {
    let at = cx.places["palaces"] + PALACE_SIZE * id;
    let p = cx.rng.choice(&[0.0, 0.2, 0.6]);
    let built = (0..most).filter(|_| cx.rng.random() < p).fold(0i64, |b, k| b | 1 << k);
    let placed = (built as u64).count_ones() as i64;
    let levels_built = (placed + cx.rng.randrange(0, 3)).min(32);
    let levels_to_build = if cx.rng.random() < 0.25 { 0 } else { cx.rng.randrange(1, (33 - levels_built).max(2)) }.min(32 - levels_built);
    let parts: Vec<i64> = (0..32).map(|k| if built & (1 << k) != 0 { cx.rng.randrange_to(STYLES) } else { -1 }).collect();
    let achievements = cx.rng.getrandbits(32) & cx.rng.choice(&[0, 0xFFFF0, 0x7FFF_FFF0]);
    cx.st.write32(at + ACHIEVEMENTS, achievements);
    cx.st.write(at + PARTS, &words(&parts));
    let offered = cx.rng.randrange(0, levels_built + levels_to_build + 1);
    cx.st.write(at + LEVELS_OFFERED, &words(&[offered, levels_built, built, levels_to_build]));
    Ok(at)
}

/// A sprite (0x2c bytes) as its copy from a picture leaves it, of the picture's size.
fn sprite(cx: &mut Cx, w: i64, h: i64) -> R<Vec<u8>> {
    let s = drawing::value_int(cx, "drawing-sprite", None)?;
    let mut bytes = read(cx, s, SPRITE as usize);
    bytes[0x18..0x20].copy_from_slice(&words(&[w, h]));
    Ok(bytes)
}

/// The places each part needs built first, of those before it (as the file's rules, 0x0057bb65 to 0x0057bb92).
fn needs_of(cx: &mut Cx, count: i64) -> Vec<i64> {
    (0..count)
        .map(|i| if i == 0 { 0 } else { cx.rng.getrandbits(32) & ((1i64 << i.min(31)) - 1) & cx.rng.choice(&[0, 0, 0x3, 0xFFFF_FFFF]) })
        .collect()
}

/// The loaded view.
fn loaded(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["palace_view"];
    let (sw, sh) = screen(cx);
    // The paint reads the screen player's flags; the others only its id and its palace.
    let id = if cx.ctx.function == "palace_view_paint" {
        screen_player(cx, edge)?
    } else {
        let id = cx.rng.randrange(1, 32);
        cx.st.write32(cx.places["screen_player"], id);
        cx.ctx.screen_player = Some(id);
        id
    };
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0")])?));
    data.put(SURFACE_PART, &civ3_gen_controls::engine_choice_draw::surface_bytes(cx, None)?);
    let (pw, ph) = *cx.rng.choice_ref(&[(1024, 768), (1024, 768), (800, 600)]);
    let (ox, oy) = ((sw - pw) / 2, (sh - ph) / 2);
    data.put(PICTURE, &sprite(cx, pw, ph)?);
    data.put(CLOSE_BOX, &words(&[ox + 0x3CC, oy + 0xF, ox + 0x3CC + 0x2A, oy + 0xF + 0x2A]));
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x170, "thiscall0")])?;
    data.put(CLOSE_BUTTON, &d(control));
    for k in 0..STYLES as usize {
        data.put(STYLE_BUTTONS + BUTTON_SIZE * k, &d(control));
    }
    for k in 0..3 * STYLES as usize {
        let (w, h) = *cx.rng.choice_ref(&[(0x6C, 0x40), (0x60, 0x38)]);
        data.put(STYLE_PICTURES + SPRITE as usize * k, &sprite(cx, w, h)?);
    }
    // Each style's parts: the game's file has 17 a style.
    let counts: Vec<i64> = (0..STYLES).map(|_| cx.rng.choice(&[17, 17, 3, 1, 6])).collect();
    let most = *counts.iter().max().unwrap();
    let element = table(cx, &[(0, "thiscall1")])?;
    for (k, count) in counts.iter().enumerate() {
        let mut array = d(*count).to_vec();
        for _ in 0..*count {
            let mut s = sprite(cx, 0x40, 0x40)?;
            s[..4].copy_from_slice(&d(element));
            array.extend_from_slice(&s);
        }
        let sprites = place_bytes(cx, &array)? + 4;
        let needs = needs_of(cx, *count);
        let needs = place_bytes(cx, &words(&needs))?;
        data.put(STYLE_SPRITES + 4 * k, &d(sprites));
        data.put(PART_COUNTS + 4 * k, &d(*count));
        data.put(PART_NEEDS + 4 * k, &d(needs));
    }
    let places: Vec<i64> = (0..most).flat_map(|_| [cx.rng.randrange(0, 900), cx.rng.randrange(0, 650)]).collect();
    data.put(PLACES, &d(place_bytes(cx, &words(&places))?));
    let style = cx.rng.randrange_to(STYLES);
    data.put(STYLE, &d(style));
    data.put(MOST_PARTS, &d(most));
    // The parts to choose as their drawing left them: each available part's pixels its index, 0xff elsewhere.
    let count = counts[style as usize];
    let pixels: Vec<u8> = (0..PARTS_SIDE * PARTS_SIDE)
        .map(|_| if cx.rng.random() < 0.4 { 0xFF } else { cx.rng.randrange_to(count) as u8 })
        .collect();
    data.put(SURFACE, &parts_surface(cx, &pixels)?);
    let hover = if cx.rng.random() < 0.3 { -1 } else { cx.rng.randrange_to(count) };
    data.put(HOVER, &words(&[hover, 0]));
    let ok = edge != Some(1) && cx.rng.random() < 0.9;
    data.put(LOADED, &[u8::from(ok), 0, 0, 0]);
    let palace = palace(cx, id, most)?;
    data.put(PALACE, &d(palace));
    cx.st.write_sparse(at, &data);
    if cx.ctx.function == "palace_view_click" {
        // The network object's state of its connection, which the click's message to the others in a network
        // game tests (mp_send_palace).
        let state = cx.rng.randrange(0, 5);
        cx.st.write32(cx.places["mp_object"] + CONNECTION, state);
    }
    if cx.ctx.function == "palace_view_hover" {
        // The interface's sound of a part under the mouse (0x12): its inner object, which the sounds' set-up
        // makes where its file loads, and whose slot 0x60 says whether it is ready (0x0057cabe to 0x0057cacf).
        let inner = if cx.rng.random() < 0.15 { 0 } else { table(cx, &[(0x60, "sound_loaded")]).and_then(|t| place_bytes(cx, &d(t)))? };
        cx.st.write32(cx.places["interface_sounds"] + HOVER_SOUND * SOUND_SIZE + SOUND_INNER, inner);
    }
    Ok(at)
}

/// The surface of the parts to choose: a drawing surface of eight-bit pixels of PARTS_SIDE square.
fn parts_surface(cx: &mut Cx, pixels: &[u8]) -> R<Vec<u8>> {
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let jgl = read32(cx.st, surface + 4);
    let fmt = read32(cx.st, jgl + 0x18);
    cx.st.write(fmt, &words(&[8, 0]));
    let at = read32(cx.st, jgl + 0x20);
    cx.st.write(at, pixels);
    Ok(read(cx, surface, 0x2B8))
}

/// The unloaded view, and what its load reads.
fn unloaded(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["palace_view"];
    screen(cx);
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "palace_view_run"), (0x124, "thiscall0")])?));
    data.put(SURFACE_PART, &civ3_gen_controls::engine_choice_draw::surface_bytes(cx, None)?);
    // Its surface of the parts: released (no jgl surface), or as an earlier showing left it.
    let mut surface = civ3_gen_controls::engine_choice_draw::surface_bytes(cx, None)?;
    if cx.rng.random() < 0.5 {
        surface[4..8].copy_from_slice(&[0; 4]);
    }
    data.put(SURFACE, &surface);
    for k in 0..STYLES as usize {
        data.put(STYLE_SPRITES + 4 * k, &d(0));
        data.put(PART_COUNTS + 4 * k, &d(0));
        data.put(PART_NEEDS + 4 * k, &d(0));
    }
    // The style: none as the start-up and the reset leave it, or the one an earlier showing left.
    let style = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(STYLES) };
    data.put(STYLE, &d(style));
    data.put(PLACES, &d(0));
    // The part under the mouse none, and no key to post on, which the showing clears after posting it
    // (0x0057c97c).
    data.put(HOVER, &words(&[-1, 0, 0]));
    data.put(MOST_PARTS, &d(0));
    // The key that closes the view in its run, now and then one it posts on: F1 to F8, F10 or F11.
    let key = if cx.rng.random() < 0.6 { 0 } else { cx.rng.choice(&[0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x79, 0x7A]) };
    data.put(RUN_KEY, &[key as u8]);
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x170, "thiscall0")])?;
    data.put(CLOSE_BUTTON, &d(control));
    // Its pictures as the constructor (sprite_construct) or the unload (sprite_release, 0x0057c03c to
    // 0x0057c0a6) leaves them: no jgl sprite, path or palette, of no size; the rest of their bytes the
    // loader's zeros of the static object.
    let mut released = d(cx.places["sprite_vtable"]).to_vec();
    released.resize(SPRITE as usize, 0);
    data.put(PICTURE, &released);
    for k in 0..3 * STYLES as usize {
        data.put(STYLE_PICTURES + SPRITE as usize * k, &released);
    }
    cx.st.write_sparse(at, &data);
    text_world(cx, edge)?;
    if cx.ctx.function == "palace_view_show" {
        let id = screen_player(cx, edge)?;
        cx.ctx.set(ShowPalace(id));
    }
    Ok(at)
}

/// The screen player's id, for palace-view-palace.
#[derive(Clone, Copy)]
struct ShowPalace(i64);

/// A picture's name in the art's folder, as the file's names are.
fn picture_name(style: usize, k: i64) -> String {
    const FOLDERS: [&str; 5] = ["american", "european", "mediterranean", "mideast", "asian"];
    format!("{}\\PALACE{k:02}.pcx", FOLDERS[style])
}

/// Text\PalaceView.txt's lines in the order the load reads them, the reader's buffers and the stubs' answers.
fn text_world(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    let mut lines: Vec<Vec<u8>> = Vec::new();
    let mut most = 0;
    // The file's own: 17 parts a style. Some states' counts are above the 32 the load takes at most.
    let counts: Vec<i64> = (0..STYLES).map(|_| cx.rng.choice(&[17, 17, 1, 3, 6])).collect();
    let over = if cx.rng.random() < 0.05 { Some(cx.rng.randrange_to(STYLES) as usize) } else { None };
    for (k, count) in counts.iter().enumerate() {
        let shown = if over == Some(k) { 40 } else { *count };
        let count = shown.min(32);
        most = most.max(count);
        lines.push(shown.to_string().into_bytes());
        for i in 0..count {
            lines.push(picture_name(k, i).into_bytes());
        }
        let needs = needs_of(cx, count);
        for (i, need) in needs.iter().enumerate() {
            let mut rule: Vec<u8> = (0..count).map(|j| if need & (1 << j) != 0 { b'1' } else { b'0' }).collect();
            if cx.rng.random() < 0.01 {
                rule.pop();
            } else if cx.rng.random() < 0.01 && i > 0 {
                rule[0] = b'x';
            }
            lines.push(rule);
        }
        for name in ["regamer", "orgamer", "bluamer"] {
            lines.push(format!("buttons\\{name}{k}.pcx").into_bytes());
        }
    }
    for axis in 0..2 {
        for _ in 0..most {
            let v = if cx.rng.random() < 0.004 { -1 } else { cx.rng.randrange(0, if axis == 0 { 900 } else { 650 }) };
            lines.push(v.to_string().into_bytes());
        }
    }
    let data: Vec<u8> = lines.iter().flat_map(|l| [&l[..], &[0]].concat()).collect();
    let text = place_bytes(cx, &data)?;
    cx.st.write(TEXT_LINES, &d(text));
    cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
    // The global reader's line (where the stub copies each) and its field reader's buffer, blocks of the heap
    // (the reader's init allocates them) after their heads, whose last byte, 0, ends the trim of an empty field
    // (string_trim_end, which goes back past the string's start while it finds white space).
    let mut buffer = || -> R<i64> {
        let block = place(cx, 0x204)?;
        cx.st.write(block, &d(0x209));
        cx.st.write(block + 4, &[0]);
        Ok(block + 4)
    };
    let line = buffer()?;
    let field = buffer()?;
    cx.st.write(TEXT_LINE_AT, &d(line));
    let reader = cx.places["text_reader"];
    cx.st.write(reader + 0x20C, &words(&[line, 0, line, field]));
    // The pictures read: a jgl surface of a picture's size, or none.
    let image = if cx.rng.random() < 0.8 {
        let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
        read32(cx.st, surface + 4)
    } else {
        0
    };
    cx.st.write(HOF_IMAGE, &d(image));
    // The stubs' answers: all success, but where one call fails (its window, a section's open or a picture's
    // read, by where it falls).
    let mut answers = vec![0i64; QUEUE];
    if edge == Some(0) || cx.rng.random() < 0.3 {
        answers[cx.rng.randrange_to(QUEUE as i64) as usize] = 1;
    }
    if cx.ctx.function == "palace_view_show" && cx.rng.random() < 0.4 {
        // The showing's first answer, which in a network game is whether the right-click menu shows (window_shown,
        // 0x0057c8b1), else the load's first.
        answers[0] = 1;
    }
    cx.ctx.first_results = answers;
    Ok(())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "palace-view-loaded" => int(loaded(cx, edge)?),
        "palace-view-unloaded" => int(unloaded(cx, edge)?),
        "palace-view-palace" => {
            let ShowPalace(id) = cx.ctx.get::<ShowPalace>().copied().expect("a palace-view-palace needs a palace-view-unloaded");
            int(palace(cx, id, 17)?)
        }
        "palace-view-x" | "palace-view-y" => {
            // Mostly over the surface of the parts to choose, else anywhere on the screen.
            let v = if cx.rng.random() < 0.85 { cx.rng.randrange_to(PARTS_SIDE) } else { cx.rng.randrange(0, 768) };
            int(v)
        }
        "palace-view-button" => int(edge_or_choice(cx, edge, &[5, 0, 1, 2, 3, 4])),
        "palace-view-places" => int(edge_or_choice(cx, edge, &[0, 17, 17, 24, 32])),
        // The key slot's character: a typed byte sign-extended (window_character, 0x00608a15), 0 for none.
        "screen-key-char" => int(cx.rng.randrange(-128, 128)),
        "palace-network" => {
            let at = cx.places["mp_object"];
            let state = edge_or_choice(cx, edge, &[0, 1, 2, 3, 4]);
            cx.st.write32(at + CONNECTION, state);
            int(at)
        }
        "palace-network-player" => int(cx.rng.randrange(1, 32)),
        "palace-network-achievements" => int(cx.rng.getrandbits(32) & cx.rng.choice(&[0, 0xFFFF0, 0x7FFF_FFF0])),
        "palace-network-parts" => {
            let parts: Vec<i64> = (0..32).map(|_| if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(STYLES) }).collect();
            int(place_bytes(cx, &words(&parts))?)
        }
        "palace-network-offered" | "palace-network-built-levels" => int(cx.rng.randrange(0, 33)),
        "palace-network-built" => int(cx.rng.getrandbits(32) & cx.rng.choice(&[0, 0x1FFFF, 0xFFFF_FFFF])),
        _ => unreachable!(),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = guests();
    vec![
        kind("palace-view-loaded", 2, &g).wide(),
        kind("palace-view-unloaded", 1, &g).wide(),
        KindDecl::new("palace-view-palace", 1),
        KindDecl::new("palace-view-x", 1),
        KindDecl::new("palace-view-y", 1),
        KindDecl::new("palace-view-button", 6),
        KindDecl::new("palace-view-places", 5),
        KindDecl::new("screen-key-char", 1),
        KindDecl::new("palace-network", 5),
        KindDecl::new("palace-network-player", 1),
        KindDecl::new("palace-network-achievements", 1),
        KindDecl::new("palace-network-parts", 1),
        KindDecl::new("palace-network-offered", 1),
        KindDecl::new("palace-network-built-levels", 1),
        KindDecl::new("palace-network-built", 1),
    ]
}

/// The view's modal loop (its window's slot 0x110, window_run), which leaves the key that closed it where its key
/// handler keeps one to post on (palace_view_key, 0x0057c805): the world's choice (RUN_KEY, a byte of the object's
/// padding, which nothing of the game reads), 0 for none.
fn callbacks() -> Vec<(String, Guest)> {
    let run = [format!("movzx eax, byte ptr [ecx+{RUN_KEY:#x}]"), format!("mov dword ptr [ecx+{PENDING_KEY:#x}], eax"), "ret 12".to_owned()];
    let run: Vec<&str> = run.iter().map(String::as_str).collect();
    vec![("palace_view_run".to_owned(), g(3, l(&run)).this())]
}

pub fn module() -> Module {
    let mut m = common::module("palace_view", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.palace_view", callbacks: callbacks(), ..Contribution::default() });
    m
}
