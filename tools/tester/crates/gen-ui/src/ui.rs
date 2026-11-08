//! ui.py: the interface's objects (civ3/ui/): popups with their text's list and their list of
//! choices, context menus, name lists, text fields, list boxes, forms, the main screen and its
//! interface, the tile's info form, the text labels' table, keys. Its module docstring says what
//! each kind holds. The list box, its fonts and the choices' layout are in gen-controls' ui_parts,
//! as the controls below this crate take them too.

use std::sync::OnceLock;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::pack::choice_bytes;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_checks::invariants;
use civ3_gen_checks::memory::Memory;
use civ3_gen_controls::ui_parts::{self, begin, font, list_box, list_box_parent, CHOICES_SIZE, CHOICES_VBTABLE, CHOICE_KINDS, LIST_NAMES};
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Module, Phase};
use civ3_gen_engine::common::{self, kind, *};
use civ3_gen_files::scenario_list;
use civ3_gen_rules::rules;
use civ3_gen_stubs::consts::{POPUP_FORM, SPAWNED_UNIT};
use civ3_gen_stubs::marks::ui::{TEXT_BUFFER_MAGIC, TEXT_BUFFER_MARK};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::player_queries as pq;
use civ3_gen_units::unit_queries::{Query, UnitRules, FULL_UNIT_SIZE, TYPE_BOMBARD_STRENGTH, UNIT_OWNER, UNIT_TYPE};
use civ3_gen_units::{ljust, pick, read32, unit_commands};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::{WorldMap, ARENA_BUFFER, ARENA_BYTES, ARENA_FLAGS, ARENA_FREE, ARENA_NEXT, ARENA_SIZE, ID_LIST_ITEM, ID_SLOTS};
use civ3_gen_world::world::{self, INT_LIST, TILE, UNIT_TYPE as UNIT_TYPE_STRUCT, UNIT_TYPE_LISTS};

const POPUP_SIZE: i64 = 0x2134;
const TEXTS: i64 = 0x1418;
const CHOICES: i64 = 0x1468;
// The text labels the label table has, as far as the bombard's message (0xd88) and beyond.
const LABELS: i64 = 0x400;
// The engine's text buffer (text_buffer), its start at 8 and its size at 0x10.
const TEXT_BUFFER_SIZE: usize = 0x24;
const CHOICES_FIRST: i64 = 4 + CHOICES_VBTABLE[1];
const CHOICES_SECOND: i64 = 4 + CHOICES_VBTABLE[2];

const MENU_SIZE: i64 = 0x21A0;
const MENU_ITEMS: i64 = 0x578;
const MENU_ITEM_SIZE: i64 = 0x1C;
const MENU_CAPACITY: i64 = 0x100;
const MENU_COUNT: i64 = 0x2184;
// The menus' edge states: their used slots, and whether a slot has the id -1, which a separator
// needs.
const MENU_EDGES: [(i64, bool); 6] = [(0, true), (1, true), (5, true), (255, true), (256, true), (3, false)];
const MENU_TEXTS: [&[u8]; 9] = [b"Plain", b"&File", b"Save|Ctrl+S", b"a&&b", b"x& y", b"|after", b"bar|", b"Ex&it|Alt+Q", b"&"];

// The flags of a shown popup's edge states: none, quiet, a Cancel button, hidden, no OK, its
// buttons hidden, not now, without its hook, and a mix.
const SHOW_FLAGS: [i64; 9] = [0, 0x8000, 0x40, 0x100, 0x10000, 0x80000, 0x4000, 0x400040, 0x1A00840];
// Its vtable's slots that popup_show calls, with the callbacks' arguments.
const SHOW_SLOTS: Slots = &[
    (0x4, "thiscall1"),
    (0x8, "thiscall0"),
    (0x58, "thiscall0"),
    (0x110, "window_run"),
    (0x124, "thiscall0"),
    (0x170, "thiscall0"),
    (0x174, "thiscall0"),
    (0x184, "thiscall0_ok"),
    (0x18C, "thiscall0"),
    (0x190, "thiscall0"),
    (0x198, "thiscall3"),
    (0x19C, "popup_can_show"),
];

// A line of a popup's text as the game's scripts give them: plain, or after the marks of a new
// paragraph (^), of an indented one (^^) or of a centred one (^^^), or the mark alone.
const POPUP_LINES: [&[u8]; 7] = [b"Some text", b"^A new paragraph", b"^^Indented", b"^^^Centred", b"^", b"^^", b""];

// The names its two calls look for, a found file's cFileName, never none (0x0062934a, 0x0062957a).
const LIST_BOX_TEXTS: [&[u8]; 5] = [b"apple", b"APPLE", b"Cherry", b"missing", b""];

const WINDOW_SIZE: i64 = 0x574;
const MAIN_SCREEN_SIZE: i64 = 0x2FAD0;
// The map's view on the main screen (main_screen.h): the tiles shown (0x4e70, x then y, from the
// least to the greatest) and the pixel the view is scrolled to (0x4e98), as its scroll
// (0x004e80e0) leaves them, and the map's area of the screen, the whole 1024x768 one.
const VIEW_TILES: i64 = 0x4E70;
const VIEW_CENTER: i64 = 0x4E98;
const VIEW_W: i64 = 1024;
const VIEW_H: i64 = 768;

const UNIT_SIZE: i64 = 0x270;
const UNIT_ITEM: i64 = 0x1C;
const UNIT_TYPE_SIZE: i64 = 0x138;
const CITY_SIZE: usize = 0x544;

const GUI_COMMANDS: i64 = 0x16CE4;
const GUI_TEXTS: i64 = 0x4258;
const GUI_LABELS: i64 = 0x1294;
const COMMAND_BUTTON_SIZE: i64 = 0x6DC;
const GUI_SIZE: i64 = GUI_COMMANDS + 42 * COMMAND_BUTTON_SIZE;
// The status panel's rectangles: the game's at 1024 by 768 and another, and a small one.
const GUI_STATUS: [[i64; 4]; 3] = [[700, 560, 1024, 768], [690, 600, 1000, 740], [0, 0, 40, 30]];
const GUI_SCREEN: [i64; 2] = [1024, 768];

// `KEY_CODES`' groups: the named keys, the F keys, the arrows and the keypad's, the space and the
// punctuation, and the letters.
const KEY_NAMED: [i64; 6] = [0x0D, 0x1B, 0x08, 0x2E, 0x12, 0];
const KEY_MARKS: [i64; 3] = [0x20, 0xBC, 0xBE];

/// `ctx["gui"]`: the main interface's status panel.
struct Gui([i64; 4]);
/// `_window_controls`: the controls of the window made in this state. A module global in Python,
/// which only window-control reads, and its one function has a window before it.
struct WindowControls(Vec<i64>);
/// `_screen_units`: the same of main-screen-units, for main-screen-unit.
struct ScreenUnits(Vec<i64>);
/// `ctx["text-labels"]`: where the labels' text is, and how long.
struct TextLabels(i64, i64);

/// `invariants.Memory(st.writes)`: what the state holds now, which later writes don't change.
pub fn snapshot(cx: &Cx) -> Memory {
    let mut mem = Memory::default();
    mem.sync(cx.st);
    mem
}

/// `Memory.s32`.
fn s32(mem: &Memory, cx: &Cx, a: i64) -> Option<i64> {
    mem.read(cx.st, a, 4).map(|b| i32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64)
}

fn choices_vbtable(cx: &mut Cx) -> R<i64> {
    // A class's bases are where its layout has them, and other bases' fields would overlap its own.
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&CHOICES_VBTABLE));
    Ok(t)
}

fn texts(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let n = match edge {
        Some(e) => [0, 1, 3][e],
        None => cx.rng.choice(&[0, 1, 2, 3, 4]),
    };
    let mut names = Vec::with_capacity(n as usize);
    for _ in 0..n {
        let len = cx.rng.randrange(1, 9) as usize;
        let population: Vec<i64> = b"abcXYZ ^".iter().map(|c| *c as i64).collect();
        names.push(choice_bytes(cx.rng, 1, &population, len));
    }
    let entries: Vec<(i64, &[u8], i64)> = names.iter().enumerate().map(|(k, name)| (k as i64, name.as_slice(), 0)).collect();
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    let a = place(cx, TEXTS + scenario_list::LIST_SIZE as i64)?;
    cx.st.write(a + TEXTS, &b);
    Ok(a)
}

fn choices(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, CHOICES_SIZE)?;
    let t = choices_vbtable(cx)?;
    cx.st.write(a + 4, &d(t));
    let kind = edge_or_choice(cx, edge, &CHOICE_KINDS);
    cx.st.write(a + 0x204, &d(kind));
    Ok(a)
}

fn popup(cx: &mut Cx) -> R<i64> {
    // A popup before its constructor runs: one of the game's static ones, of the loader's zeros
    // (the constructors set some bits of words they keep the rest of).
    let a = place(cx, POPUP_SIZE)?;
    cx.st.write_zeros(a, POPUP_SIZE);
    let t = choices_vbtable(cx)?;
    cx.st.write(a + CHOICES + 4, &d(t));
    Ok(a)
}

fn menu(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let (used, free) = match edge {
        Some(e) => MENU_EDGES[e],
        None => {
            let used = cx.rng.choice(&[0, 1, 2, 3, 8, 40]);
            (used, cx.rng.random() < 0.95)
        }
    };
    let a = place(cx, MENU_SIZE)?;
    let mut obj = Sparse::new(MENU_SIZE as usize);
    obj.put(0, &d(table(cx, &[(0x10, "thiscall0"), (0x110, "menu_run")])?));
    let mut surface = 0;
    if cx.rng.random() < 0.9 {
        let sv = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
        surface = place(cx, 8)?;
        cx.st.write(surface, &d(sv));
    }
    obj.put(0x278, &d(surface));
    let parent = if cx.rng.random() < 0.5 { 0 } else { cx.rng.getrandbits(32) | 1 };
    obj.put(0x130, &d(parent));
    obj.put(0x574, &d(cx.rng.choice(&[0, 2, 0xFFFFFFFD, 0xFFFFFFFF])));
    let mut text_at = Vec::new();
    for _ in 0..used.min(8) {
        text_at.push(place(cx, 8)?);
    }
    let population: Vec<i64> = b"abcXYZ".iter().map(|c| *c as i64).collect();
    for t in &text_at {
        let mut bytes = choice_bytes(cx.rng, 1, &population, 7);
        bytes.push(0);
        cx.st.write(*t, &bytes);
    }
    for k in 0..MENU_CAPACITY {
        let at = (MENU_ITEMS + MENU_ITEM_SIZE * k) as usize;
        let item = if k < used {
            let bits = cx.rng.getrandbits(32);
            let word = cx.rng.choice(&[0, bits]);
            let flags = cx.rng.choice(&[1, 3, 5, 7]);
            words(&[text_at[k as usize % text_at.len()], word, k + 1, flags])
        } else {
            // A random word between the text and the id, set so that they are one write.
            let word = cx.rng.getrandbits(32);
            let id = if free && (k == used || cx.rng.random() < 0.9) { -1 } else { k + 0x1000 };
            words(&[0, word, id, 0])
        };
        obj.put(at, &item);
    }
    obj.put(MENU_COUNT as usize, &d(used));
    obj.put(0x2188, &d(cx.rng.choice(&[0, 1, 40, 41, 300])));
    obj.put(0x218C, &d(cx.rng.choice(&[0, 8, 20])));
    obj.put(0x2194, &d(cx.rng.choice(&[used, 0, used + 1])));
    let owner = if cx.rng.random() < 0.4 { 0 } else { cx.rng.getrandbits(32) | 1 };
    obj.put(0x2198, &d(owner));
    obj.put(0x219C, &[cx.rng.choice(&[0, 1])]);
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

fn menu_text(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, MENU_TEXTS.len() as i64 + 1);
    if e == MENU_TEXTS.len() {
        return Ok(0);
    }
    let s = MENU_TEXTS[e];
    let align = cx.rng.randrange_to(4);
    let a = cx.lay.place(cx.rng, s.len() as i64 + 1, align)?;
    cx.st.write(a, &[s, &[0]].concat());
    Ok(a)
}

fn sprite(cx: &mut Cx) -> R<i64> {
    // A sprite, a picture of a popup or a button, as far as the interface reads it: its width at
    // +0x18 and its height at +0x1c.
    let a = place(cx, 0x20)?;
    let width = cx.rng.randrange(1, 200);
    let height = cx.rng.randrange(1, 100);
    cx.st.write(a + 0x18, &words(&[width, height]));
    Ok(a)
}

fn show_surface(cx: &mut Cx) -> R<i64> {
    let sv = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
    let surface = place(cx, 8)?;
    cx.st.write(surface, &words(&[sv, 0]));
    Ok(if cx.rng.random() < 0.9 { surface } else { 0 })
}

fn colour(cx: &mut Cx) -> i64 {
    let low = cx.rng.getrandbits(15);
    cx.rng.choice(&[0, 0x7FFF, 0x2108, low])
}

fn show(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, POPUP_SIZE)?;
    let mut obj = Sparse::new(POPUP_SIZE as usize);
    obj.put(0, &d(table(cx, SHOW_SLOTS)?));
    let button_slots: Slots = &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x170, "thiscall0")];
    // Its two buttons (0x6d4 bytes each), and their settings (controls.h, 0x5fc to 0x610), which
    // the showing swaps for its own.
    for at in [0x5DC, 0xCB0] {
        obj.put(at, &d(table(cx, button_slots)?));
        let bits = cx.rng.getrandbits(32) | 1;
        obj.put(at + 0x130, &d(cx.rng.choice(&[0, bits])));
        obj.put(at + 0x5FC, &ui_parts::button_settings(cx));
    }
    obj.put(0x278, &d(show_surface(cx)?));
    let bits = cx.rng.getrandbits(32);
    obj.put(0x0A0, &d(cx.rng.choice(&[0, 2, bits])));
    let owner = if cx.rng.random() < 0.3 {
        let owner = place(cx, 0x20)?;
        write_table(cx, owner, &[(0x110, "window_run")])?;
        owner
    } else {
        0
    };
    obj.put(0x590, &d(owner));
    // The owner's rectangle (0x594: x, y, width, height), the defaults' with their owner.
    if owner != 0 {
        let x = cx.rng.randrange(0, 200);
        let y = cx.rng.randrange(0, 200);
        let w = cx.rng.choice(&[640, 824]);
        let h = cx.rng.choice(&[480, 568]);
        obj.put(0x594, &words(&[x, y, w, h]));
    } else {
        obj.put(0x594, &[0; 16]);
    }
    // Its frame: itself, or another form it is drawn in, with its jgl surface, style and rectangle.
    let frame = if cx.rng.random() < 0.85 {
        a
    } else {
        let frame = place(cx, 0x274 + 0x2B8)?;
        let jgl = show_surface(cx)?;
        cx.st.write(frame + 0x278, &d(jgl));
        cx.st.write(frame + 0x0A0, &d(cx.rng.choice(&[0, 2])));
        let fx = cx.rng.randrange(0, 400);
        let fy = cx.rng.randrange(0, 300);
        let right = fx + cx.rng.choice(&[400, 600]);
        let bottom = fy + cx.rng.choice(&[300, 450]);
        cx.st.write(frame + 0x1BC, &words(&[fx, fy, right, bottom]));
        frame
    };
    obj.put(0x5BC, &d(frame));
    // Where it is on the screen (0x1bc, its window's rectangle: left, top, right and bottom), which
    // the showing sizes its lines by.
    let x = cx.rng.randrange(0, 600);
    let y = cx.rng.randrange(0, 400);
    let right = x + cx.rng.choice(&[200, 320, 424]);
    let bottom = y + cx.rng.choice(&[100, 180, 360]);
    obj.put(0x1BC, &words(&[x, y, right, bottom]));
    // The choice its window's run leaves (0x5c0), which the showing returns: the run's stub chooses
    // none, so as a run ends, by a choice or none.
    obj.put(0x5C0, &d(cx.rng.choice(&[-1, 0, 0, 1, 2])));
    // The frame's sizes from the window's defaults (controls.h: its width, top and bottom at 0x180,
    // its margin at 0x194), which the showing lays its lines out by.
    let frames: &[i64] = if frame == a { &[a] } else { &[a, frame] };
    for at in frames {
        let width = cx.rng.choice(&[0, 2, 4]);
        let top = cx.rng.choice(&[0, 16, 24]);
        let foot = cx.rng.choice(&[0, 2, 4]);
        let sizes = words(&[width, top, foot]);
        let margin = d(cx.rng.choice(&[0, 4, 8]));
        if *at == a {
            obj.put(0x180, &sizes);
            obj.put(0x194, &margin);
        } else {
            cx.st.write(*at + 0x180, &sizes);
            cx.st.write(*at + 0x194, &margin);
        }
    }
    // The buttons of its choices of an earlier showing, which a showing that makes none draws:
    // buttons whose vtables' slots are callbacks.
    for k in 0..8 {
        let mut btn = Sparse::new(0x6D4);
        btn.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
        btn.put(0x5FC, &ui_parts::button_settings(cx));
        let at = place(cx, btn.len() as i64)?;
        cx.st.write_sparse(at, &btn);
        obj.put(0x1388 + 4 * k, &d(at));
    }
    obj.put(0x5C8, &d(0));
    let flags = match edge {
        Some(e) => SHOW_FLAGS[e],
        None => {
            let bits = cx.rng.getrandbits(32);
            bits & cx.rng.choice(&[0x1FF0FFF, 0x4140, 0])
        }
    };
    obj.put(0x1F80, &d(flags));
    let picture = if cx.rng.random() < 0.3 { sprite(cx)? } else { 0 };
    obj.put(0x13D4, &d(picture));
    for at in [0x2090, 0x209C] {
        let whole = cx.rng.random() < 0.3;
        for k in 0..3 {
            let chance = if whole { 1.0 } else { 0.2 };
            let v = if cx.rng.random() < chance { sprite(cx)? } else { 0 };
            obj.put(at + 4 * k, &d(v));
        }
    }
    for at in [0x2120, 0x2124, 0x2128, 0x212C] {
        let mut text = 0;
        if cx.rng.random() < 0.3 {
            text = place(cx, 6)?;
            cx.st.write(text, b"Abcde\0");
        }
        obj.put(at, &d(text));
    }
    // Its fonts and its buttons', as the start-up sets them: the font table's, the first of each
    // always (surface_set_font takes none for an error), the others now and then none.
    for at in [0x1FE8, 0x1FEC, 0x1FF0, 0x1FF4, 0x2044, 0x2048, 0x204C] {
        let first = at == 0x1FE8 || at == 0x2044;
        let chance = if first { 1.0 } else { 0.8 };
        let v = if cx.rng.random() < chance { font(cx)? } else { 0 };
        obj.put(at, &d(v));
    }
    for at in (0x1F88..0x1FD0).step_by(4) {
        obj.put(at, &d(cx.rng.choice(&[0, 1, 2, 30, -5])));
    }
    // Its texts' shadows (popup.h, 0x2008): four colours and their offsets, as the start-up's style
    // sets them, and the three words after them.
    for k in 0..4 {
        obj.put(0x2008 + 4 * k, &d(colour(cx)));
        obj.put(0x2018 + 4 * k, &d(cx.rng.choice(&[0, 1, 2, -1])));
        obj.put(0x2028 + 4 * k, &d(cx.rng.choice(&[0, 1, 2, -1])));
    }
    for k in 0..3 {
        obj.put(0x2038 + 4 * k, &d(cx.rng.choice(&[0, 0, 1])));
    }
    // Its text's styles' colours (0x1ff8), the words after where it wants to be (0x1fd8 to 0x1fe8)
    // and its flags' neighbour (0x1f84), from the defaults; its buttons' text colours (palette
    // indexes, 0x2050) and their shadows' colours and offsets (0x2054 to 0x2078).
    obj.put(0x1F84, &d(cx.rng.choice(&[0, 0, 1])));
    for k in 0..4 {
        obj.put(0x1FD8 + 4 * k, &d(cx.rng.choice(&[0, 0, 1, 4])));
    }
    for k in 0..4 {
        obj.put(0x1FF8 + 4 * k, &d(colour(cx)));
    }
    let mut palette = choice_bytes(cx.rng, 1, &[0, 15, 72, 255], 3);
    palette.push(0);
    obj.put(0x2050, &palette);
    for k in 0..3 {
        obj.put(0x2054 + 4 * k, &d(colour(cx)));
        obj.put(0x2060 + 4 * k, &d(cx.rng.choice(&[0, 1, 2, -1])));
        obj.put(0x206C + 4 * k, &d(cx.rng.choice(&[0, 1, 2, -1])));
    }
    // Its buttons' colours (0x20a8: ten of three each, popup_button_colors).
    for k in 0..30 {
        obj.put(0x20A8 + 4 * k, &d(colour(cx)));
    }
    obj.put(0x1FD0, &d(cx.rng.choice(&[0x1000, -40, 0, 70])));
    obj.put(0x1FD4, &d(cx.rng.choice(&[0x1000, -40, 0, 70])));
    obj.put(0x1464, &d(cx.rng.choice(&[-1, 0, 3])));
    // The choices' list: its kind, and its bases, the first with a vtable whose slot 4 is a
    // callback, the second with its lines' count.
    let mut kinds = CHOICE_KINDS.to_vec();
    kinds.push(-1);
    obj.put(0x1468 + 0x204, &d(cx.rng.choice(&kinds)));
    obj.put(0x146C, &d(choices_vbtable(cx)?));
    let (first, second) = ((CHOICES + CHOICES_FIRST) as usize, (CHOICES + CHOICES_SECOND) as usize);
    obj.put(first, &d(table(cx, &[(0x4, "thiscall1")])?));
    obj.put(second + 0xD0, &d(cx.rng.choice(&[0, 1, 3])));
    // The second base's window flags (0x24), whose first bit the showing sets or clears.
    obj.put(second + 0x24, &d(cx.rng.choice(&[0, 1])));
    obj.put(0x1468 + 0xA0 + 0x88, &d(cx.rng.choice(&[0, 1, 2])));
    let hook = if cx.rng.random() < 0.5 { entry(cx, "cdecl2") } else { 0 };
    obj.put(0x1F18, &d(hook));
    // Its window's style, from popup_style, which the game only ever sets to 0; the settings its
    // buttons get (popup.h, 0x2078 and 0x207c to 0x208c); and its parent by default (0x2130,
    // popup_parent's), which it is shown in where it has no owner: none, or a window.
    obj.put(0x1F7C, &d(0));
    obj.put(0x2078, &ui_parts::button_settings(cx));
    let mut parent = 0;
    if cx.rng.random() < 0.5 {
        parent = place(cx, 0x20)?;
        write_table(cx, parent, &[(0x110, "window_run")])?;
    }
    obj.put(0x2130, &d(parent));
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let n = cx.rng.choice(&[0, 0, 1, 2, 3]);
    let entries: Vec<(i64, &[u8], i64)> = (0..n).map(|k| (k, &b"Choice"[..], 0)).collect();
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    obj.put(0x13E8, &b);
    // The choices added (0x1384), which each one's adding (0x0062cf10) counts from the constructor's 0.
    obj.put(0x1384, &d(n));
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

/// `game_popup`.
pub fn game_popup(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, 0x26B4)?;
    let mut obj = Sparse::new(0x26B4);
    obj.put(0, &d(table(cx, &[(0x184, "thiscall0")])?));
    // The edge states: not now, or with an advisor, centred, or neither.
    let e = edge_or_randrange(cx, edge, 4);
    let bits = cx.rng.getrandbits(32);
    obj.put(0x1F80, &d((if e == 0 { 0x4000 } else { 0 }) | bits & 0x00FF3FFF));
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let n = cx.rng.choice(&[0, 1, 2, 3]);
    let entries: Vec<(i64, &[u8], i64)> = (0..n).map(|k| (k, &b"Line of text"[..], 0)).collect();
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    obj.put(0x1418, &b);
    obj.put(0x146C, &d(choices_vbtable(cx)?));
    let advisor = if e == 1 {
        1
    } else if e != 0 {
        0
    } else {
        cx.rng.randrange_to(2)
    };
    obj.put(0x2134, &[advisor as u8]);
    let centred = if e == 2 {
        1
    } else if e != 0 {
        0
    } else {
        cx.rng.randrange_to(2)
    };
    obj.put(0x2135, &[centred as u8]);
    obj.put(0x2138, &d(table(cx, &[(0x4, "thiscall1"), (0x128, "thiscall0")])?));
    obj.put(0x26AC, &d(cx.rng.randrange_to(7)));
    obj.put(0x26B0, &d(cx.rng.randrange_to(4)));
    // Its size (popup.h, 0x1f94), which the showing centres it by.
    let w = cx.rng.choice(&[300, 400, 512]);
    let h = cx.rng.choice(&[120, 200, 300]);
    obj.put(0x1F94, &words(&[w, h]));
    cx.st.write_sparse(a, &obj);
    // The players' eras, whose art the popup's background is of, where nothing else sets them.
    if let Some(players) = cx.places.get("players").copied() {
        let mem = snapshot(cx);
        for k in 0..invariants::PLAYERS as i64 {
            let at = players + invariants::PLAYER_SIZE * k + 0xF4;
            if mem.read(cx.st, at, 4).is_none() {
                let era = cx.rng.randrange_to(4);
                cx.st.write(at, &d(era));
            }
        }
    }
    Ok(a)
}

fn name_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(e) => [0, 1, 2, 5, 6][e],
        None => cx.rng.randrange_to(7),
    };
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let mut entries: Vec<(i64, &[u8], i64)> = Vec::with_capacity(n as usize);
    for k in 0..n {
        entries.push((k, cx.rng.choice(&LIST_NAMES), 0));
    }
    let cursor = if n != 0 { Some(cx.rng.randrange_to(n) as usize) } else { None };
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, cursor)?;
    // An empty list's cursor is none, as its constructor leaves it (0x005aa820): with a cursor and
    // no first node, the next name is read through a null item. (A clear leaves its last node's next
    // there, but the game asks no name of a list it emptied.)
    if n == 0 {
        b[scenario_list::L_CURSOR..scenario_list::L_CURSOR + 4].copy_from_slice(&d(0));
    }
    let mut staged = 0;
    if cx.rng.random() < 0.7 {
        staged = place(cx, 8)?;
        cx.st.write(staged, b"Staged\0");
    }
    b[0x1C..0x20].copy_from_slice(&d(staged));
    // Its arena (0x18), which its names are copied into where it has one (a list made in an arena, as
    // the game's object_arena lists are): of a buffer of the state, some of it used; else none, the
    // heap's.
    let mut arena = 0;
    if cx.rng.random() < 0.3 {
        let size = 0x400;
        // Room for the names (the game's arenas are made for their lists; one too full to take a name
        // ends the game, out of memory).
        let used = cx.rng.choice(&[0, 0x40, 0x200]);
        let buffer = place(cx, size)?;
        let mut obj = vec![0u8; ARENA_SIZE as usize];
        obj[ARENA_FLAGS as usize] = cx.rng.choice(&[0, 1]);
        for (off, v) in [(ARENA_BUFFER, buffer), (ARENA_NEXT, buffer + used), (ARENA_BYTES, size), (ARENA_FREE, size - used)] {
            obj[off as usize..off as usize + 4].copy_from_slice(&d(v));
        }
        arena = place(cx, ARENA_SIZE)?;
        cx.st.write(arena, &obj);
    }
    b[0x18..0x1C].copy_from_slice(&d(arena));
    let a = place(cx, b.len() as i64)?;
    cx.st.write(a, &b);
    Ok(a)
}

/// `control`: a control of a window's list, whose slot 0xf0 is a callback.
pub fn control(cx: &mut Cx) -> R<i64> {
    let a = place(cx, 4)?;
    write_table(cx, a, &[(0xF0, "thiscall1")])?;
    Ok(a)
}

fn hook(cx: &mut Cx, slot: i64) -> R<i64> {
    let h = place(cx, 4)?;
    write_table(cx, h, &[(slot, "thiscall0")])?;
    Ok(h)
}

fn window(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, WINDOW_SIZE)?;
    let mut obj = Sparse::new(WINDOW_SIZE as usize);
    obj.put(0, &d(table(cx, &[(0x10, "thiscall0"), (0x58, "thiscall0"), (0xF8, "thiscall0"), (0xFC, "thiscall0"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    for at in [0x0C, 0x10] {
        let v = if cx.rng.random() < 0.6 { hook(cx, 0x1C)? } else { 0 };
        obj.put(at, &d(v));
    }
    let bits = cx.rng.getrandbits(32);
    obj.put(0x9C, &d(cx.rng.choice(&[0, 2, bits])));
    // Its style: made and not open, open, or any (-1 here, Python's None).
    let style = match edge {
        Some(e) => [4, 1, -1][e],
        None => cx.rng.choice(&[4, 5, 6, 7, -1]),
    };
    let bits = cx.rng.getrandbits(32);
    let low = if style < 0 { cx.rng.randrange_to(8) } else { style };
    obj.put(0xA0, &d(bits & !7 | low));
    let v = if cx.rng.random() < 0.5 { hook(cx, 0x124)? } else { 0 };
    obj.put(0x15C, &d(v));
    for at in (0x1AC..0x1CC).step_by(4) {
        obj.put(at, &d(cx.rng.randrange(-100, 900)));
    }
    let bits = cx.rng.getrandbits(32);
    obj.put(0x220, &d(bits & !3 | cx.rng.randrange_to(4)));
    let v = if cx.rng.random() < 0.5 { entry(cx, "cdecl0") } else { 0 };
    obj.put(0x570, &d(v));
    let n = cx.rng.randrange_to(4);
    let mut controls = Vec::with_capacity(n as usize);
    for _ in 0..n {
        controls.push(control(cx)?);
    }
    let mut nodes = Vec::with_capacity(n as usize);
    for _ in 0..n {
        nodes.push(place(cx, 0x10)?);
    }
    for (k, node) in nodes.iter().enumerate() {
        let first = cx.rng.getrandbits(32);
        let third = cx.rng.getrandbits(32);
        cx.st.write(*node, &words(&[first, controls[k], third, nodes[(k + 1) % n as usize]]));
    }
    let k = if n != 0 { cx.rng.randrange_to(n) } else { 0 };
    let head = cx.rng.getrandbits(32);
    let (first, cursor) = if n != 0 { (nodes[0], nodes[k as usize]) } else { (0, cx.rng.getrandbits(32)) };
    obj.put(0x134, &words(&[head, first, cursor, n, k]));
    cx.st.write_sparse(a, &obj);
    cx.ctx.set(WindowControls(controls));
    // The window system's state, on this window now and then.
    fn other(cx: &mut Cx) -> i64 {
        let bits = cx.rng.getrandbits(32) & !3;
        cx.rng.choice(&[0, 0, bits])
    }
    fn on_it(cx: &mut Cx, a: i64) -> i64 {
        if cx.rng.random() < 0.3 {
            a
        } else {
            other(cx)
        }
    }
    let v = on_it(cx, a);
    cx.st.write(cx.places["window_captured"], &d(v));
    let v = on_it(cx, a);
    cx.st.write(cx.places["tooltip_owner"], &d(v));
    for off in [0x68, 0x6C, 0x78, 0x7C] {
        let v = on_it(cx, a);
        cx.st.write(cx.places["ui_defaults"] + off, &d(v));
    }
    let count = cx.rng.randrange_to(5);
    let mut stack: Vec<i64> = (0..count).map(|_| cx.rng.getrandbits(32) & !3).collect();
    if count != 0 && cx.rng.random() < 0.7 {
        let anywhere = cx.rng.randrange_to(count);
        stack[cx.rng.choice(&[count - 1, anywhere]) as usize] = a;
    }
    let mut bytes = words(&stack);
    bytes.resize(0x20, 0);
    cx.st.write(cx.places["modal_windows"], &bytes);
    let others = cx.rng.randbytes(0x10);
    cx.st.write(cx.places["modal_others"], &others);
    let bits = cx.rng.getrandbits(32);
    cx.st.write(cx.places["ui_defaults"] + 0x88, &d(bits));
    cx.st.write(cx.places["ui_defaults"] + 0x8C, &d(stack.last().copied().unwrap_or(0)));
    cx.st.write(cx.places["ui_defaults"] + 0x90, &d(count));
    Ok(a)
}

/// `main_screen`.
fn main_screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // Random bytes but the fields below: the driver's fill's, as the object is too large to write
    // whole into every state.
    let a = place(cx, MAIN_SCREEN_SIZE)?;
    let m = cx.ctx.world_map.clone();
    main_screen_view(cx, a, m.as_ref());
    // Whether J or X is issuing its command and with Ctrl (0x4e95, set and cleared by the keys), the
    // units' control's toggle that Backspace flips (0x59dc), and the mouse's place on the screen
    // (0x2e1b0).
    let j = cx.rng.randrange_to(2) as u8;
    let ctrl = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E95, &[j, ctrl]);
    // The animator's flags (0x2facc, its 0x1914's copy): 1 while it waits.
    let v = cx.rng.choice(&[0, 0, 1]);
    cx.st.write(a + 0x2FACC, &d(v));
    let v = cx.rng.randrange_to(2);
    cx.st.write(a + 0x59DC, &d(v));
    let x = cx.rng.randrange_to(1024);
    let y = cx.rng.randrange_to(768);
    cx.st.write(a + 0x2E1B0, &words(&[x, y]));
    let shown = match edge {
        Some(e) => [0.0, 1.0, 0.7][e],
        None => cx.rng.random(),
    };
    for k in 0..50 {
        let m = a + 0x590 + 0x170 * k;
        let flag = u8::from(cx.rng.random() < shown);
        cx.st.write(m + 0x26, &[flag]);
        let when = cx.rng.getrandbits(32);
        let long = cx.rng.choice(&[0, 3000, 0x80000000, M32]);
        cx.st.write(m + 0x168, &words(&[when, long]));
    }
    let v = cx.rng.randrange_to(3);
    cx.st.write(a + 0x4DBC, &d(v));
    // The unit that main_screen_unit_at's stub gives, at 0x5000: none, or one of random bytes but its
    // place (x at 0x24, y at 0x28) at 0x5004.
    let v = if cx.rng.random() < 0.5 { a + 0x5004 } else { 0 };
    cx.st.write(a + 0x5000, &d(v));
    let x = cx.rng.choice(&[-1, 0, 1, 5, 9]);
    let y = cx.rng.choice(&[-1, 0, 1, 5, 9]);
    cx.st.write(a + 0x5028, &words(&[x, y]));
    Ok(a)
}

/// The view of a main screen at `a` centred on a tile of the map `m` (or of a map of the standard
/// size where the state has none yet), at the zoom of the game's start (tiles of 128x64, steps of
/// half a tile).
fn main_screen_view(cx: &mut Cx, a: i64, m: Option<&WorldMap>) {
    let (width, height) = m.map_or((100, 100), |m| (m.width, m.height));
    let mut tx = cx.rng.randrange_to(width);
    let ty = cx.rng.randrange_to(height);
    if (tx ^ ty) & 1 != 0 {
        tx = if tx & 1 != 0 { tx - 1 } else { tx + 1 };
    }
    let mut px = (tx + 1) * 64 - VIEW_W.div_euclid(2);
    let mut py = (ty + 1) * 32 - VIEW_H.div_euclid(2);
    // Scrolled within the map where it does not wrap, by the scroll's clamp.
    let flags = m.map_or(1, |m| m.flags);
    let (span_x, span_y) = (width * 64 - VIEW_W, height * 32 - VIEW_H);
    if flags & 1 == 0 {
        if !(64 <= px && px <= span_x) {
            px = if px < 64 || span_x < 64 { 64 } else { span_x };
        }
    } else if px < 0 {
        px += width * 64;
    }
    if flags & 2 == 0 {
        if !(32 <= py && py <= span_y) {
            py = if py < 32 || span_y < 32 { 32 } else { span_y };
        }
    } else if py < 0 {
        py += height * 32;
    }
    let tiles = [px.div_euclid(64) - 1, (px + VIEW_W).div_euclid(64) + 1, py.div_euclid(32) - 1, (py + VIEW_H).div_euclid(32) + 1];
    cx.st.write(a + VIEW_TILES, &words(&tiles));
    cx.st.write(a + VIEW_CENTER, &words(&[px, py]));
}

fn main_screen_units(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen(cx, None)?;
    let n = match edge {
        Some(e) => [0, 1, 8][e],
        None => cx.rng.randrange_to(9),
    };
    let at_types = place(cx, UNIT_TYPE_SIZE * 3)?;
    for t in 0..3 {
        let v = cx.rng.choice(&[0, 0, 1, 3]);
        cx.st.write(at_types + UNIT_TYPE_SIZE * t + 0x48, &d(v));
    }
    cx.st.write(cx.places["scenario_unit_types"], &d(at_types));
    let mut units = Vec::with_capacity(n as usize);
    // The units in the list (a slot of an item), which escort only each other.
    let listed: Vec<i64> = (0..n).filter(|_| cx.rng.random() < 0.95).collect();
    for i in 0..n {
        let mut u = Sparse::new(UNIT_SIZE as usize);
        let x = cx.rng.choice(&[0, 1, 2, 5, 9, -1]);
        let y = cx.rng.choice(&[0, 1, 3, 5, 9]);
        let owner = cx.rng.randrange_to(3);
        let kind = cx.rng.randrange_to(3);
        let escorted: Vec<i64> = if listed.contains(&i) { [-1, -1].into_iter().chain(listed.iter().copied().filter(|j| *j < i)).collect() } else { vec![-1] };
        let escortee = cx.rng.choice(&escorted);
        for (at, v) in [(0x20, i), (0x24, x), (0x28, y), (0x34, owner), (0x40, kind), (0x1C4, escortee)] {
            u.put(at, &d(v));
        }
        u.put(0x5C, &[0]);
        u.put(0x1E8, &[cx.rng.choice(&[0, 0, 1])]);
        u.put(0x24C, &[cx.rng.choice(&[0, 0, 1])]);
        let at = place(cx, UNIT_SIZE)?;
        units.push(at);
        cx.st.write_sparse(at, &u);
    }
    let mut slots = Vec::with_capacity(8 * (n as usize + 2));
    for i in 0..n + 2 {
        let item = if listed.contains(&i) { units[i as usize] + UNIT_ITEM } else { 0 };
        slots.extend_from_slice(&words(&[-1, item]));
    }
    let at_slots = place(cx, slots.len() as i64)?;
    cx.st.write(at_slots, &slots);
    cx.st.write(cx.places["unit_list"] + 0x04, &d(at_slots));
    let last = if cx.rng.random() < 0.9 { n - 1 } else { n + 1 };
    cx.st.write(cx.places["unit_list"] + 0x10, &d(last));
    cx.ctx.set(ScreenUnits(units.clone()));
    // The screen's list of selectable units: ids of its units, and now and then of none; nodes whose
    // slot 0 (their deleting destructor) is a callback.
    let mut ids: Vec<i64> = (0..n).filter(|_| cx.rng.random() < 0.8).collect();
    if cx.rng.random() < 0.2 {
        ids.push(n + 1);
    }
    cx.rng.shuffle(&mut ids);
    let node_vtable = table(cx, &[(0, "thiscall1")])?;
    let mut nodes = Vec::with_capacity(ids.len());
    for _ in &ids {
        nodes.push(place(cx, 0x10)?);
    }
    for (k, (node, i)) in nodes.iter().zip(&ids).enumerate() {
        let next = nodes.get(k + 1).copied().unwrap_or(0);
        let previous = if k != 0 { nodes[k - 1] } else { 0 };
        cx.st.write(*node, &words(&[node_vtable, *i, next, previous]));
    }
    let bits = cx.rng.getrandbits(32);
    let cursor = if nodes.is_empty() {
        0
    } else {
        let mut any = nodes.clone();
        any.push(0);
        cx.rng.choice(&any)
    };
    let (first, end) = (nodes.first().copied().unwrap_or(0), nodes.last().copied().unwrap_or(0));
    cx.st.write(a + 0x2E150, &words(&[bits, nodes.len() as i64, first, end, cursor]));
    let current = if units.is_empty() {
        0
    } else {
        let mut any = units.clone();
        any.push(0);
        cx.rng.choice(&any)
    };
    if current != 0 {
        cx.st.write(current + 0x5C, &[1]);
    }
    cx.st.write(a + 0x4D74, &d(current));
    let tiles = [cx.rng.randrange(0, 4), cx.rng.randrange(4, 12), cx.rng.randrange(0, 4), cx.rng.randrange(4, 12)];
    cx.st.write(a + 0x4E70, &words(&tiles));
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E80, &[v]);
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E94, &[v]);
    selection(cx, a);
    write_table(cx, a + 0x5450, &[(0x124, "thiscall0")])?;
    let v = cx.rng.choice(&[0, 0, 1]);
    cx.st.write(a + 0x2E199, &[v]);
    let x = cx.rng.randrange_to(1024);
    let y = cx.rng.randrange_to(768);
    cx.st.write(a + 0x2E1B0, &words(&[x, y]));
    for k in 0..50 {
        cx.st.write(a + 0x590 + 0x170 * k + 4, &[0]);
    }
    Ok(a)
}

// The selection's fields, of main-screen-units and main-screen-keys.
fn selection(cx: &mut Cx, a: i64) {
    let word = cx.rng.choice(&[0, 0, 1, 0x7F00]);
    let byte = cx.rng.choice(&[0, 0, 1]);
    let mut bytes = d(word).to_vec();
    bytes.push(byte);
    cx.st.write(a + 0x4ECC, &bytes);
}

/// A bombard's odds divide by the bombarder's strength plus the city's defence, the RULE's citizen
/// or building bonus times its tiles' bonuses: a rules file whose bombarding unit has no strength
/// and whose city no defence is one in which the game cannot bombard a city. Where the unit's type
/// has none, the city's defence is the standard rules' (16).
fn bombard_defence(cx: &mut Cx, unit: i64, rules: UnitRules) {
    let mem = snapshot(cx);
    let Some(kind) = s32(&mem, cx, unit + UNIT_TYPE) else { return };
    if 0 <= kind && kind < rules.n && s32(&mem, cx, rules.types + UNIT_TYPE_SIZE * kind + TYPE_BOMBARD_STRENGTH).unwrap_or(0) == 0 {
        for name in ["scenario_citizen_defence_bonus", "scenario_building_defence_bonus"] {
            if let Some(at) = cx.places.get(name).copied() {
                cx.st.write(at, &d(16));
            }
        }
    }
}

/// `main_screen_keys`.
fn main_screen_keys(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen(cx, None)?;
    // The map's renderer (map_grid_object, a global object), whose redraw of the whole map (its slot
    // 0x110) a key asks for.
    write_table(cx, cx.places["map_grid_object"], &[(0x110, "thiscall0")])?;
    // The flak units' vector (a std::vector of unit ids, which an air action's flight over a tile
    // resizes): empty, as each flight leaves it, with its storage or none yet.
    let first = if cx.rng.random() < 0.7 { place(cx, 0x10)? } else { 0 };
    cx.st.write(cx.places["flak_units"] + 4, &words(&[first, first, if first != 0 { first + 0x10 } else { 0 }]));
    write_table(cx, a, &[(0x124, "thiscall0")])?;
    let control = a + 0x5450;
    write_table(cx, control, &[(0x124, "thiscall0")])?;
    for part in [0x98D8, 0x8B30, 0x845C] {
        write_table(cx, control + part, &[(0x4, "thiscall1")])?;
    }
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x59D5, &[v]);
    let v = cx.rng.choice(&[-1, 0, 1, 2, 3]);
    cx.st.write(a + 0x4DB8, &d(v));
    let v = cx.rng.randrange_to(11);
    cx.st.write(a + 0x2E194, &d(v));
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x2E198, &[v]);
    selection(cx, a);
    let x = cx.rng.randrange_to(20);
    let y = cx.rng.randrange_to(20);
    cx.st.write(a + 0x4E98, &words(&[x, y]));
    // The flag that selecting a unit clears (main_screen.h, unknown_4e80), which a key's path reads.
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E80, &[v]);
    cx.st.write(a + 0x2E150, &[0; 0x14]);
    let unit = cx.ctx.get::<Query>().map_or(0, |q| q.unit);
    // The unit's vtable: its AI's liking of a telepad (0x2c, as the commands' world has it) and its
    // teleport by a pad (0x50), which an action calls, callbacks.
    if unit != 0 {
        write_table(cx, unit, &[(0x2C, "unit_count_2c"), (0x50, "thiscall3")])?;
    }
    let rules = cx.ctx.get::<UnitRules>().copied();
    if let (true, Some(r)) = (unit != 0, rules) {
        bombard_defence(cx, unit, r);
    }
    // The unit that a player's new unit's stub gives (city_turn.SPAWNED_UNIT, an upgrade's or a
    // rescued captive's): of a type of a units' world.
    if let Some(r) = rules {
        let mut spawned = Sparse::new(FULL_UNIT_SIZE as usize);
        world::unit_init(&mut spawned);
        spawned.put(0x38D, &[0]);
        spawned.put_u32(UNIT_TYPE as usize, cx.rng.randrange_to(r.n));
        spawned.put_u32(UNIT_OWNER as usize, cx.rng.randrange_to(4));
        let at = place(cx, spawned.len() as i64)?;
        cx.st.write_sparse(at, &spawned);
        cx.st.write(SPAWNED_UNIT, &d(at));
    }
    // The game's popup (get_popup_form's stub's), in which a command asks (its text, 0x170, and its
    // showing's slot, 0x184).
    popup_form(cx)?;
    // The city screen not shown (window_shown's first result), most of the time, where the key would
    // end.
    if cx.rng.random() < 0.85 {
        cx.ctx.first_results = vec![0];
    }
    // The city of the modes of a city: one the city list has.
    let listed = cx.ctx.get::<CityQuery>().map(|q| q.listed.clone()).unwrap_or_default();
    if !listed.is_empty() {
        let city = cx.rng.choice(&listed);
        cx.st.write(a + 0x4EAC, &d(city));
    }
    let keep = match edge {
        Some(e) => [true, false][e],
        None => cx.rng.random() < 0.85,
    };
    cx.st.write(a + 0x4D74, &d(if keep { unit } else { 0 }));
    // The menu bar of the main screen, with the game's menu's items.
    if cx.places.contains_key("menu_bar") {
        let n = cx.rng.randrange(1, 13);
        menu_bar(cx, n)?;
    }
    for k in 0..50 {
        cx.st.write(a + 0x590 + 0x170 * k + 4, &[0]);
    }
    Ok(a)
}

/// The game's popup (get_popup_form's stub's), as main-screen-keys and main-loop make it.
pub fn popup_form(cx: &mut Cx) -> R<()> {
    let form = game_popup(cx, None)?;
    write_table(cx, form, &[(0x170, "popup_text"), (0x184, "thiscall0")])?;
    cx.st.write(POPUP_FORM, &d(form));
    Ok(())
}

/// The menu bar's context menu (context_menu.h) with `n` items, as its adds leave them: each a text
/// of the heap, an id of its own (the drag's item -2 among them now and then) and flags, the free
/// slots after them without a text and of id -1, as the menu's clear leaves them.
fn menu_bar(cx: &mut Cx, n: i64) -> R<()> {
    let population: Vec<i64> = (0x100..0x200).collect();
    let mut ids = cx.rng.sample(&population, n as usize);
    if n != 0 && cx.rng.random() < 0.5 {
        ids[cx.rng.randrange_to(n) as usize] = -2;
    }
    let mut items = Vec::with_capacity(0x100 * MENU_ITEM_SIZE as usize);
    for k in 0..0x100 {
        if k < n {
            let text = place(cx, 8)?;
            cx.st.write(text, format!("Item{k:02x}\0").as_bytes());
            let flags = cx.rng.choice(&[0, 0, 1, 2]);
            items.extend_from_slice(&words(&[text, 0, ids[k as usize], flags, 0, 0, 0]));
        } else {
            items.extend_from_slice(&words(&[0, 0, -1, 0, 0, 0, 0]));
        }
    }
    cx.st.write(cx.places["menu_bar"] + MENU_ITEMS, &items);
    cx.st.write(cx.places["menu_bar"] + MENU_COUNT, &d(n));
    Ok(())
}

/// CPython's iteration order of a set of ints built by adding `items` in turn: the order that
/// Python's `for u in {...}` draws in, which depends on their values and how the table grew.
/// (setobject.c: set_add_entry, set_table_resize and set_insert_clean.) The items are addresses, so
/// never 0, which marks a free slot here, and each is its own hash.
fn set_order(items: &[i64]) -> Vec<i64> {
    const LINEAR_PROBES: u64 = 9;
    const PERTURB_SHIFT: u32 = 5;
    // A clean insertion: no dummies exist in a set that only grows.
    fn slot(table: &[u64], hash: u64) -> usize {
        let mask = table.len() as u64 - 1;
        let mut perturb = hash;
        let mut i = hash & mask;
        loop {
            let probes = if i + LINEAR_PROBES <= mask { LINEAR_PROBES } else { 0 };
            for j in 0..=probes {
                if table[(i + j) as usize] == 0 || table[(i + j) as usize] == hash {
                    return (i + j) as usize;
                }
            }
            perturb >>= PERTURB_SHIFT;
            i = i.wrapping_mul(5).wrapping_add(1).wrapping_add(perturb) & mask;
        }
    }
    let mut table = vec![0u64; 8];
    let mut used = 0u64;
    for item in items {
        let hash = *item as u64;
        let k = slot(&table, hash);
        if table[k] == hash {
            continue;
        }
        table[k] = hash;
        used += 1;
        let mask = table.len() as u64 - 1;
        if used * 5 >= mask * 3 {
            let minused = if used > 50000 { used * 2 } else { used * 4 };
            let mut size = 8;
            while size <= minused {
                size <<= 1;
            }
            let mut grown = vec![0u64; size as usize];
            for h in table.iter().filter(|h| **h != 0) {
                let k = slot(&grown, *h);
                grown[k] = *h;
            }
            table = grown;
        }
    }
    table.into_iter().filter(|h| *h != 0).map(|h| h as i64).collect()
}

/// `main_screen_menu`.
fn main_screen_menu(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen_keys(cx, edge)?;
    let q = cx.ctx.get::<Query>().expect("a unit's world").clone();
    let r = *cx.ctx.get::<UnitRules>().expect("a unit's rules");
    let tile_unit = if cx.rng.random() < 0.9 { q.unit } else { 0 };
    cx.st.write(a + 0x5000, &d(tile_unit));
    cx.st.write(cx.places["scenario_unit_type_count"], &d(r.n));
    // Each type its own, or a strategy of another (base_type), and a name.
    for t in 0..r.n {
        cx.st.write(r.types + UNIT_TYPE_SIZE * t + 8, format!("Type{t}\0").as_bytes());
        let base = if cx.rng.random() < 0.8 { -1 } else { cx.rng.randrange_to(r.n) };
        cx.st.write(r.types + UNIT_TYPE_SIZE * t + 0xA0, &d(base));
    }
    cx.st.write(cx.places["menu_unit_items"], &[0; 0x10]);
    // The menu empty, as its clear leaves it, for the stubs to add to.
    menu_bar(cx, 0)?;
    // The units' own names (unit.h, 0x74), which the menu sorts them by: empty, as their init leaves
    // them, or one the player gave.
    let mem = snapshot(cx);
    let mut members = vec![q.unit];
    members.extend_from_slice(&q.stack);
    members.extend_from_slice(&q.near);
    for u in set_order(&members) {
        if mem.read(cx.st, u + 0x74, 1).is_none() {
            let name: &[u8] = cx.rng.choice(&[b"\0".as_slice(), b"\0".as_slice(), b"Explorer\0".as_slice()]);
            cx.st.write(u + 0x74, name);
        }
    }
    // The world's cities are records of the few fields the units' queries read
    // (player_queries.CITY_SIZE); the menu of a city's tile reads its rally point too (city.h, 0x1d8
    // and 0x1dc), which it offers to clear: each city whole, its owner kept, and its rally point -1,
    // as a new city has and an improvement's order leaves, or a tile of the map.
    let Some(lst) = cx.places.get("city_list").copied() else { return Ok(a) };
    let (Some(slots), Some(last)) = (mem.read(cx.st, lst + pq::CITY_LIST_SLOTS, 4), mem.read(cx.st, lst + pq::CITY_LIST_LAST, 4)) else { return Ok(a) };
    let slots = u32::from_le_bytes(slots.try_into().unwrap()) as i64;
    let last = i32::from_le_bytes(last.try_into().unwrap()) as i64;
    for k in 0..last + 1 {
        let Some(item) = mem.read(cx.st, slots + 8 * k + 4, 4) else { continue };
        let item = u32::from_le_bytes(item.try_into().unwrap()) as i64;
        let Some(owner) = mem.read(cx.st, item - pq::CITY_ITEM + pq::CITY_OWNER, 1) else { continue };
        let mut city = Sparse::new(CITY_SIZE);
        city.put(pq::CITY_OWNER as usize, &owner);
        // Its slot (0x20), place (0x24), status (0x30: disorder, celebration) and name (0x1e0), which
        // the menu's lines show.
        let x = cx.rng.randrange_to(8);
        let y = cx.rng.randrange_to(8);
        city.put(0x20, &d(k));
        city.put_le(0x24, x, 2);
        city.put_le(0x26, y, 2);
        let mood = cx.rng.choice(&[0, 0, 0, 1, 2]);
        city.put(0x30, &d(mood | cx.rng.choice(&[0, 0, 0x100, 0x10000])));
        city.put(0x1E0, &ljust(format!("City {k}").as_bytes(), 24));
        let at = if cx.rng.random() < 0.6 {
            [-1, -1]
        } else {
            let x = cx.rng.randrange_to(8);
            [x, cx.rng.randrange_to(8)]
        };
        city.put(0x1D8, &words(&at));
        let c = place(cx, CITY_SIZE as i64)?;
        cx.st.write_sparse(c, &city);
        cx.st.write(slots + 8 * k + 4, &d(c + pq::CITY_ITEM));
    }
    Ok(a)
}

/// A button's vtable (open, close and refresh callbacks) and tooltip, none or a string of the heap,
/// which the setter frees.
fn button_at(cx: &mut Cx, a: i64) -> R<()> {
    write_table(cx, a, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    let mut tip = 0;
    if cx.rng.random() < 0.5 {
        tip = place(cx, 8)?;
        cx.st.write(tip, b"Tooltip\0");
    }
    cx.st.write(a + 0x5F8, &d(tip));
    Ok(())
}

fn main_gui(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // The advisors (a global object, its vtable its first word), whose run (slot 0x110) a button opens.
    write_table(cx, cx.places["advisors"], &[(0x110, "window_run")])?;
    let a = place(cx, GUI_SIZE)?;
    write_table(cx, a, &[(0x124, "thiscall0")])?;
    for k in 0..12 {
        button_at(cx, a + 0x845C + 0x6D4 * k)?;
    }
    for k in 0..42 {
        let b = a + GUI_COMMANDS + COMMAND_BUTTON_SIZE * k;
        button_at(cx, b)?;
        let command = cx.rng.choice(&unit_commands::COMMANDS[..]);
        let text = cx.rng.randrange_to(65);
        cx.st.write(b + 0x6D4, &words(&[command, text]));
    }
    for k in 0..29 {
        cx.st.write(a + GUI_LABELS + 0x104 * k, format!("Label {k}\0").as_bytes());
    }
    for k in 0..65 {
        cx.st.write(a + GUI_TEXTS + 0x104 * k, format!("Command {k}\0").as_bytes());
    }
    let nav = a + 0x10720;
    let point = nav + cx.rng.choice(&[0x18, 0x2D0]);
    cx.st.write(nav + 4, &d(point));
    for at in [0x10638, 0x10648, 0x10658] {
        let v = cx.rng.randrange_to(2);
        cx.st.write(a + at, &d(v));
    }
    let open = cx.rng.randrange_to(2) as u8;
    let end = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x584, &[open, end]);
    let rect = match edge {
        Some(e) => GUI_STATUS[e],
        None => {
            let [g, o, s] = GUI_STATUS;
            cx.rng.choice(&[g, o, g, o, g, o, g, o, s])
        }
    };
    cx.st.write(a + 0x13FE8, &words(&rect));
    cx.ctx.set(Gui(rect));
    Ok(a)
}

/// A click's x (axis 0) or y about the status panel: its edges and its boxes' (the turn's end at its
/// left, 0x2f by 0x1c, from its middle; the units' picture 0x1b in), inside, outside, or anywhere.
fn gui_point(cx: &mut Cx, axis: usize, edge: Option<usize>) -> i64 {
    let [left, top, right, bottom] = cx.ctx.get::<Gui>().expect("a gui-x or gui-y needs a main-gui before it").0;
    if cx.ctx.function == "main_gui_click_status_panel" && cx.rng.random() < 0.5 {
        // Click the unit picture as well as the panel's unrelated boxes. All generated icons are 32..64
        // pixels high, so the middle of the smallest one's visible band also lies inside each larger one.
        let v = if axis == 0 { left + 0x1B + cx.rng.randrange_to(32) } else { top + (bottom - top).div_euclid(4) - 0x14 - 4 };
        return v.max(0).min(GUI_SCREEN[axis] - 1);
    }
    let (lo, hi) = if axis == 0 { (left, right) } else { (top, bottom) };
    let middle = (bottom - top).div_euclid(2) + top;
    let edges = if axis == 0 {
        [left, left + 0x2F, left + 0x30, left + 0x1B, right - 0x1B]
    } else {
        [middle, middle + 1, middle + 0x1C, middle + 0x1D, top + (bottom - top).div_euclid(4) - 0x14]
    };
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[3.0, 6.0, 1.0, 1.0, 1.0]),
    };
    // All of them are drawn, as Python's list is made before it is indexed.
    let on_edge = cx.rng.choice(&edges);
    let on_edge = on_edge + cx.rng.choice(&[-1, 0, 0, 1]);
    let inside = cx.rng.randrange(lo, hi + 1);
    let before = lo - cx.rng.randrange(1, 50);
    let after = hi + cx.rng.randrange(1, 50);
    let anywhere = cx.rng.randrange_to(GUI_SCREEN[axis]);
    let v = [on_edge, inside, before, after, anywhere][e];
    // A click is on the screen (1024 by 768, as GUI_STATUS's).
    v.max(0).min(GUI_SCREEN[axis] - 1)
}

/// Put a listed city on an on-map lookup's tile, as founding does.
fn map_cities(p: &mut Phase) -> Result<(), GenError> {
    let coordinate = |base: &str| p.args.iter().zip(p.vals.iter()).filter(|((_, k), _)| k.base == base).last().unwrap().1.int();
    let (x, y) = (coordinate("map-x"), coordinate("map-y"));
    let cx = &mut *p.cx;
    let m = cx.ctx.world_map.as_ref().expect("a map-world");
    let (width, height, vtable, array) = (m.width, m.height, m.vtable, m.array);
    if !(0 <= x && x < width) || !(0 <= y && y < height) || (x + y) & 1 != 0 || cx.rng.random() < 0.3 {
        return Ok(());
    }
    let list = cx.places["city_list"];
    let slots = read32(cx.st, list + 4);
    let last = read32(cx.st, list + 0x10);
    if last == M32 {
        return Ok(());
    }
    let cities: Vec<i64> = (0..ID_SLOTS).filter(|i| *i <= last && read32(cx.st, slots + 8 * i + 4) != 0).collect();
    if cities.is_empty() {
        return Ok(());
    }
    let cid = cx.rng.choice(&cities);
    let item = read32(cx.st, slots + 8 * cid + 4);
    let mut place_at = [0u8; 4];
    place_at[..2].copy_from_slice(&(x as u16).to_le_bytes());
    place_at[2..].copy_from_slice(&(y as u16).to_le_bytes());
    cx.st.write(item - ID_LIST_ITEM + 0x24, &place_at);
    let owner = cx.st.read_written(item - ID_LIST_ITEM + 0x28, 1).expect("a city's owner")[0];
    let index = width.div_euclid(2) * y + x.div_euclid(2);
    let mut data = world::world_tile(cx.rng, vtable);
    let flags = TILE.f("flags").get(&data, 1);
    TILE.set_at(&mut data, "flags", flags & !0xFF00 | 2 << 12 | 2 << 8, 1);
    let tile = place(cx, data.len() as i64)?;
    cx.st.write_sparse(tile, &data);
    cx.ctx.world_map.as_mut().unwrap().tiles[index as usize] = tile;
    cx.st.write(array + 4 * index, &d(tile));
    cx.st.write(tile + TILE.offset("city", 0), &(cid as i16).to_le_bytes());
    cx.st.write(tile + TILE.offset("territory", 0), &[owner]);
    cx.st.write(tile + 0x21, &[owner]);
    Ok(())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "popup-texts" => int(texts(cx, edge)?),
        "popup-choices" => int(choices(cx, edge)?),
        "popup-object" => int(popup(cx)?),
        "context-menu" => int(menu(cx, edge)?),
        "menu-text" => int(menu_text(cx, edge)?),
        "popup-show" => int(show(cx, edge)?),
        "ui-font" => int(font(cx)?),
        "name-list" => int(name_list(cx, edge)?),
        "list-box" => int(list_box(cx, edge)?),
        "list-box-base" => int(list_box(cx, edge)? + ui_parts::LIST_BOX_BASE as i64),
        "window" => int(window(cx, edge)?),
        "main-screen" => int(main_screen(cx, edge)?),
        "main-screen-keys" => int(main_screen_keys(cx, edge)?),
        "main-screen-menu" => int(main_screen_menu(cx, edge)?),
        "main-gui" => int(main_gui(cx, edge)?),
        "debug-unit-types" => {
            // The scenario's unit types (PRTO), three, as their reader leaves real scenarios'
            // (rules.unit_type).
            let mut records = Vec::with_capacity(3);
            for _ in 0..3 {
                records.push(rules::unit_type(cx.rng, cx.lay, cx.st, None)?);
            }
            let size = UNIT_TYPE_STRUCT.size;
            let a = place(cx, size * records.len() as i64)?;
            let all: Vec<u8> = records.iter().flat_map(|r| r.get(0, r.len()).to_vec()).collect();
            cx.st.write(a, &all);
            let first = INT_LIST.offset("first", 0);
            for (k, r) in records.iter().enumerate() {
                for at in [UNIT_TYPE_LISTS[0], UNIT_TYPE_LISTS[2]] {
                    if r.get_u32((at + first) as usize) != 0 {
                        reached_bytes(
                            cx,
                            a + size * k as i64 + at + first,
                            "a telepad list the PRTO reader allocated for a count the file gives (unit_type_read, 0x005e54b0), which the teleport reads",
                            4,
                        );
                    }
                }
            }
            int(a)
        }
        "debug-experience" => {
            // The scenario's experience levels (EXPR, 0x2c bytes, its name at 4), as many as the debug
            // menu lists at most, each its name.
            let (size, name_at, n) = (0x2C, 4, 4);
            let mut data = Sparse::new(size * n);
            for k in 0..n {
                data.put(size * k + name_at, &ljust(format!("Level {k}").as_bytes(), 32));
            }
            let a = place(cx, data.len() as i64)?;
            cx.st.write_sparse(a, &data);
            int(a)
        }
        "gui-button" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[12.0, 6.0, 1.0, 1.0]),
            };
            // The buttons pass their own ids, never a negative one, which the original would take for a
            // command button before the first.
            let command = cx.rng.randrange_to(42);
            let own = cx.rng.randrange(0x2A, 0x3C);
            int([command, own, 0x3B, 41][e])
        }
        "gui-x" => int(gui_point(cx, 0, edge)),
        "gui-y" => int(gui_point(cx, 1, edge)),
        "gui-unit" => {
            let unit = cx.ctx.get::<Query>().map_or(0, |q| q.unit);
            let keep = match edge {
                Some(e) => e != 0,
                None => cx.rng.random() < 0.85,
            };
            int(if keep { unit } else { 0 })
        }
        "gui-icons" => {
            // Eight sprites, of which unit_icon_index's stub gives one: their widths at 0x18 and heights at
            // 0x1c, never 0 (the icons' art cuts them at their size, which the panel's click divides by).
            let a = place(cx, 8 * 0x2C)?;
            for k in 0..8 {
                let w = cx.rng.choice(&[32, 40, 48, 64]);
                let h = cx.rng.choice(&[32, 40, 48, 64]);
                cx.st.write(a + 0x2C * k + 0x18, &words(&[w, h]));
            }
            int(a)
        }
        "tile-info" => {
            let a = place(cx, 0xC74)?;
            write_table(cx, a, &[(0x4, "thiscall1"), (0x110, "window_run")])?;
            write_table(cx, a + 0x5A0, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
            // The map's vtable, whose slot 0x28 the box asks [guess: whether the map is zoomed out]: the
            // map world leaves it random bytes.
            let t = table(cx, &[(0x28, "thiscall0")])?;
            set_map_word(cx, 0, t);
            // The map's grid object, a global object whose vtable's slot 0x118 draws the tile.
            write_table(cx, cx.places["map_grid_object"], &[(0x118, "thiscall6")])?;
            int(a)
        }
        "popup-line" => {
            let e = edge_or_randrange(cx, edge, POPUP_LINES.len() as i64 + 1);
            if e == POPUP_LINES.len() {
                return int(0);
            }
            let align = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, POPUP_LINES[e].len() as i64 + 1, align)?;
            cx.st.write(a, &[POPUP_LINES[e], &[0]].concat());
            int(a)
        }
        "short-names" => {
            let a = place(cx, 0x1000)?;
            let names: Vec<u8> = b"Name\0".iter().copied().cycle().take(0x1000).collect();
            cx.st.write(a, &names);
            int(a)
        }
        "label-table" => {
            // Each label its own text, its offset in the table.
            let labels = place(cx, 8 * LABELS)?;
            let text: Vec<u8> = (0..LABELS).flat_map(|k| format!("L{:03x}:\0\0", 4 * k).into_bytes()).collect();
            cx.st.write(labels, &text);
            let a = place(cx, 4 * LABELS)?;
            let pointers: Vec<i64> = (0..LABELS).map(|k| labels + 8 * k).collect();
            cx.st.write(a, &words(&pointers));
            cx.ctx.set(TextLabels(labels, 8 * LABELS));
            int(a)
        }
        "text-buffer" => {
            // The labels' text is the text buffer's, whose check of a label's pointer keeps it within
            // (text_buffer_check_ptr).
            let TextLabels(start, size) = *cx.ctx.get::<TextLabels>().expect("a text-buffer global needs a label-table before it");
            // Marked as a world's buffer, which text_buffer_check_ptr's stub checks labels against
            // (gen_overrides.TEXT_BUFFER_MARK).
            cx.st.write(TEXT_BUFFER_MARK, &d(TEXT_BUFFER_MAGIC));
            let mut buf = Sparse::new(TEXT_BUFFER_SIZE);
            buf.put(8, &d(start));
            buf.put(0x10, &d(size));
            Ok(Val::Bytes(buf))
        }
        "key-code" => {
            // Letters half the time, as most keys are.
            let group = match edge {
                Some(e) => e % 5,
                None => cx.rng.choice(&[0, 1, 2, 3, 4, 4, 4, 4]),
            };
            let codes: Vec<i64> = match group {
                0 => KEY_NAMED.to_vec(),
                1 => (0x70..0x7B).collect(),
                2 => (0x21..0x29).chain(0x61..0x6A).collect(),
                3 => KEY_MARKS.to_vec(),
                _ => (0x41..0x5B).collect(),
            };
            let mods = cx.rng.choice(&[0, 0, 0x10000, 0x20000, 0x30000]);
            int(cx.rng.choice(&codes) | mods)
        }
        "key-char" => {
            static CHARS: OnceLock<Vec<i64>> = OnceLock::new();
            let chars = CHARS.get_or_init(|| b" ,.<>[]{}-_+=$".iter().map(|c| *c as i64).chain(0x61..0x7B).collect());
            let e = edge_or_randrange(cx, edge, 4);
            int(if e == 0 {
                cx.rng.randrange_to(256)
            } else if e > 1 {
                cx.rng.choice(&chars[..14])
            } else {
                cx.rng.choice(chars)
            })
        }
        "main-screen-units" => int(main_screen_units(cx, edge)?),
        "main-screen-unit" => {
            let e = edge_or_randrange(cx, edge, 3);
            let units = cx.ctx.get::<ScreenUnits>().map(|u| u.0.clone()).unwrap_or_default();
            int(if e == 1 || units.is_empty() { 0 } else { cx.rng.choice(&units) })
        }
        "window-control" => {
            let e = edge_or_randrange(cx, edge, 3);
            let controls = cx.ctx.get::<WindowControls>().map(|c| c.0.clone()).unwrap_or_default();
            if e == 0 && !controls.is_empty() {
                return int(cx.rng.choice(&controls));
            }
            int(if e < 2 { control(cx)? } else { 0 })
        }
        // A list box always has its window, as the callers attach it.
        "list-box-parent" => int(list_box_parent(cx)?),
        "list-box-text" => {
            let e = edge_or_randrange(cx, edge, LIST_BOX_TEXTS.len() as i64);
            let a = string(cx, LIST_BOX_TEXTS[e])?;
            int(a)
        }
        "text-field" | "text-field-made" => {
            let a = place(cx, 0x1970)?;
            write_table(cx, a, &[(0x124, "thiscall0")])?;
            let mut e = edge_or_randrange(cx, edge, 3);
            if base == "text-field-made" {
                e += 1;
            }
            let mut buffer = 0;
            if e != 0 {
                buffer = place(cx, 0x40)?;
                cx.st.write(buffer, b"Old text\0");
            }
            cx.st.write(a + 0x1934, &d(buffer));
            let v = cx.rng.choice(&[0, 1, 4, 12, 0x3F]);
            cx.st.write(a + 0x193C, &d(v));
            int(a)
        }
        "control-list" => {
            let n = edge_or_randrange(cx, edge, 4);
            let mut nodes = Vec::with_capacity(n);
            for _ in 0..n {
                nodes.push(place(cx, 0x10)?);
            }
            for (k, node) in nodes.iter().enumerate() {
                let first = cx.rng.getrandbits(32);
                let third = cx.rng.getrandbits(32);
                cx.st.write(*node, &words(&[first, 0x11 + k as i64, third, nodes[(k + 1) % n]]));
            }
            let a = place(cx, 0x14)?;
            let k = if n != 0 { cx.rng.randrange_to(n as i64) } else { 0 };
            let head = cx.rng.getrandbits(32);
            let (first, cursor) = if n != 0 { (nodes[0], nodes[k as usize]) } else { (0, cx.rng.getrandbits(32)) };
            cx.st.write(a, &words(&[head, first, cursor, n as i64, k]));
            int(a)
        }
        "name-list-memory" => {
            let a = place(cx, 0x30)?;
            cx.st.write(a + 4, &d(cx.places["name_list_vbtable"]));
            int(a)
        }
        "name-item" => {
            let a = place(cx, 0x18)?;
            let mut name = 0;
            if edge_or_randrange(cx, edge, 2) != 0 {
                name = place(cx, 6)?;
                cx.st.write(name, b"Name!\0");
            }
            cx.st.write(a, &words(&[cx.places["name_item_vbtable"], name]));
            cx.st.write(a + 0x10, &words(&[cx.places["name_item_vtable"], 0]));
            int(a)
        }
        "game-popup" => int(game_popup(cx, edge)?),
        "button-tooltip" => {
            let a = place(cx, 0x6D4)?;
            let mut tip = 0;
            if edge_or_randrange(cx, edge, 2) != 0 {
                tip = place(cx, 8)?;
                cx.st.write(tip, b"Tooltip\0");
            }
            cx.st.write(a + 0x5F8, &d(tip));
            int(a)
        }
        _ => panic!("ui: no kind {base}"),
    }
}

/// `ctx.setdefault("map-words", {})[w] = v`.
pub fn set_map_word(cx: &mut Cx, w: i64, v: i64) {
    match cx.ctx.map_words.iter_mut().find(|e| e.0 == w) {
        Some(e) => e.1 = v,
        None => cx.ctx.map_words.push((w, v)),
    }
}

/// `GUESTS` of a list box's kinds, and the list of those on a window.
const LIST_GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall2", "cdecl1"];

fn kinds() -> Vec<KindDecl> {
    let main_gui_guests: Vec<&'static str> = unit_commands::COMMAND_GUESTS.iter().map(|g| g.0).chain(["thiscall0", "thiscall1", "thiscall3"]).collect();
    vec![
        KindDecl::new("popup-texts", 3),
        KindDecl::new("popup-choices", CHOICE_KINDS.len() as i64),
        KindDecl::new("popup-object", 1),
        kind("context-menu", MENU_EDGES.len() as i64, &["menu_run", "thiscall0"]),
        KindDecl::new("menu-text", MENU_TEXTS.len() as i64 + 1),
        kind("popup-show", SHOW_FLAGS.len() as i64, &["thiscall0", "thiscall0_ok", "thiscall1", "thiscall3", "cdecl2", "popup_can_show"]).wide(),
        KindDecl::new("ui-font", 1),
        KindDecl::new("button-tooltip", 2),
        kind("game-popup", 4, &["thiscall0", "thiscall1"]),
        KindDecl::new("name-list", 5),
        KindDecl::new("name-item", 2),
        KindDecl::new("name-list-memory", 1),
        kind("text-field", 3, &["thiscall0"]),
        KindDecl::new("control-list", 4),
        kind("text-field-made", 2, &["thiscall0"]),
        kind("list-box", 4, LIST_GUESTS),
        kind("list-box-base", 4, LIST_GUESTS),
        kind("list-box-parent", 1, &["thiscall0", "thiscall1", "thiscall2"]),
        KindDecl::new("list-box-text", 5),
        kind("window", 3, &["thiscall0", "thiscall1", "cdecl0"]),
        kind("window-control", 3, &["thiscall1"]),
        KindDecl::new("main-screen", 3).wide(),
        kind("main-screen-units", 3, &["thiscall0", "thiscall1"]).wide(),
        KindDecl::new("main-screen-unit", 3),
        kind("main-screen-keys", 2, &["thiscall0", "thiscall1", "popup_text", "thiscall3"]).wide(),
        kind("main-screen-menu", 2, &["thiscall0", "thiscall1", "popup_text", "thiscall3"]).wide(),
        kind("main-gui", 3, &main_gui_guests).wide(),
        KindDecl::new("gui-button", 4),
        KindDecl::new("gui-x", 5),
        KindDecl::new("gui-y", 5),
        KindDecl::new("gui-unit", 2),
        KindDecl::new("gui-icons", 1),
        KindDecl::new("key-code", 8),
        KindDecl::new("key-char", 4),
        kind("tile-info", 1, &["thiscall0", "thiscall1", "thiscall3", "thiscall6"]).wide(),
        KindDecl::new("label-table", 1).wide(),
        KindDecl::new("text-buffer", 1),
        KindDecl::new("short-names", 1),
        KindDecl::new("popup-line", POPUP_LINES.len() as i64 + 1),
        KindDecl::new("debug-unit-types", 1),
        KindDecl::new("debug-experience", 1),
    ]
}

pub fn module() -> Module {
    let mut m = common::module("ui", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    // The kinds whose lists the name lists' copies are in.
    m.copies = vec![CopyRule { slot: "scenario_list", names: &[], bases: &["popup-texts", "name-list", "list-box", "list-box-base"] }];
    m.hooks = vec![Hook { slot: "map_cities", when: |name, _| matches!(name, "city_at" | "main_screen_right_click_tile"), run: map_cities }];
    m
}

#[cfg(test)]
mod tests {
    use super::set_order;

    // Each list and the order CPython 3.14 iterates `{a[0], *a[1:k], *a[k:]}` in: tables of each size the
    // growth goes through, addresses that collide in them, and a repeat in the last.
    const CASES: &[(&[i64], &[i64])] = &[
        (&[553655540], &[553655540]),
        (&[553662168, 553663272, 553660928], &[553662168, 553660928, 553663272]),
        (&[553651156, 553661300, 553656516, 553655924, 553658448], &[553656516, 553658448, 553661300, 553655924, 553651156]),
        (&[553649104, 553648716, 553651248, 553662540, 553652092, 553657956, 553648624, 553660880, 553655732], &[553657956, 553648716, 553662540, 553649104, 553651248, 553648624, 553660880, 553655732, 553652092]),
        (&[562036736, 553725952, 564764672, 555077632, 561324032, 564637696, 558317568, 560476160, 562896896], &[562036736, 553725952, 555077632, 561324032, 564764672, 564637696, 558317568, 560476160, 562896896]),
        (&[569204736, 568922112, 554528768, 561537024, 559947776, 565542912, 560316416, 560693248, 554876928, 563150848, 564211712, 556982272, 566710272, 564973568], &[569204736, 568922112, 554528768, 561537024, 559947776, 565542912, 560316416, 560693248, 554876928, 563150848, 564211712, 566710272, 564973568, 556982272]),
        (&[567128064, 563593216, 558751744, 568496128, 553979904, 557187072, 556793856, 560263168, 567984128, 563748864, 564416512, 563331072, 555331584, 554356736, 556105728, 557228032, 561057792, 557981696, 553811968, 566611968, 563888128], &[567128064, 563593216, 568496128, 553979904, 558751744, 557187072, 556793856, 560263168, 567984128, 563748864, 564416512, 557981696, 563888128, 553811968, 557228032, 554356736, 561057792, 556105728, 555331584, 563331072, 566611968]),
        (&[553653520, 553661732, 553652984, 553654456, 553649332, 553649348, 553649608, 553651548, 553657676, 553658560, 553652112, 553648384, 553657980, 553654172, 553654220, 553658324, 553655556, 553650216, 553663844, 553657752, 553656056, 553661768, 553657544, 553650352, 553662328, 553654456, 553651124, 553658408, 553650656, 553653224, 553663012, 553651872, 553661528, 553658132, 553652216, 553660016, 553651240, 553650728, 553660244, 553658436], &[553648384, 553655556, 553653520, 553652112, 553662328, 553658132, 553657752, 553654172, 553651872, 553661732, 553663012, 553650216, 553658408, 553651240, 553650728, 553650352, 553649332, 553651124, 553654456, 553658560, 553649348, 553658436, 553649608, 553661768, 553657544, 553657676, 553654220, 553656056, 553658324, 553660244, 553661528, 553652216, 553651548, 553650656, 553663844, 553653224, 553660016, 553652984, 553657980]),
    ];

    #[test]
    fn sets_iterate_as_cpython_does() {
        for (items, order) in CASES {
            assert_eq!(set_order(items), *order);
        }
    }
}
