//! The interface's objects (civ3/ui/): popups with their text's list and their list of
//! choices, context menus, name lists, text fields, list boxes, forms, the main screen and its
//! interface, the tile's info form, the text labels' table, keys. The list box, its fonts and the
//! choices' layout are in gen-controls' ui_parts, as the controls below this crate take them too.

use std::sync::OnceLock;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{game_place, GenError, GenResult};
use civ3_gen::random::Random;
use civ3_gen::pack::choice_bytes;
use civ3_gen::state::{M32, Placed, Sparse};
use civ3_gen_checks::invariants;
use civ3_gen_checks::memory::Memory;
use civ3_gen_checks::real_biq;
use civ3_gen_controls::ui_parts::{self, begin, font, list_box, list_box_parent, CHOICES_SIZE, CHOICES_VBTABLE, CHOICE_KINDS, LIST_NAMES};
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Module, Phase};
use crate::interface_art::text_file;
use civ3_gen_engine::common::{self, kind, *};
use civ3_gen_files::scenario_list;
use civ3_gen_rules::rules;
use civ3_gen_units::place as place_bytes;
use civ3_gen_stubs::consts::{POPUP_FORM, SPAWNED_UNIT};
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_stubs::marks::ui::{MEASURED_MAGIC, MEASURED_MARK, TEXT_BUFFER_MAGIC, TEXT_BUFFER_MARK};
use civ3_gen_stubs::marks::unit_move::HUT_CITY;
use civ3_gen_stubs::marks::city_turn::NEAREST_CITY;
use civ3_gen_stubs::marks::civilopedia::LINK_COPIES;
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::player_queries as pq;
use civ3_gen_units::unit_queries::{Query, UnitRules, FULL_UNIT_SIZE, NEIGHBOURS, TYPE_BOMBARD_STRENGTH, UNIT_OWNER, UNIT_TYPE};
use civ3_gen_units::{ljust, pick, read32, unit_commands};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::{WorldMap, ARENA_BUFFER, ARENA_BYTES, ARENA_FLAGS, ARENA_FREE, ARENA_NEXT, ARENA_SIZE, ID_LIST_ITEM, ID_SLOTS};
use civ3_gen_world::world::{self, INT_LIST, TILE, UNIT_TYPE as UNIT_TYPE_STRUCT, UNIT_TYPE_LISTS};

const POPUP_SIZE: i64 = 0x2134;
// Where the resolver finds text\tutorial.txt (tutorial-file), short enough for a file system's name.
const TUTORIAL_PATH: &[u8] = b"t\\tut.txt";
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
const DIRECTIVE_LINES: [&[u8]; 17] = [
    b"advisor domestic happy",
    // The directives are compared without case (_strnicmp, 0x0064cfc0).
    b"ADVISOR Trade Happy",
    b"Map_Center 1",
    b"POPUP_CENTER",
    b"advisor  Science Sad",
    b"civ 3",
    b"power 1",
    b"mood angry",
    b"random 4",
    b"popup_center",
    b"map_center 2",
    b"map_center  x",
    b"timer 30",
    b"advisor",
    b"Some text",
    b"  advisor x",
    b"",
];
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

/// The main interface's status panel.
struct Gui([i64; 4]);
// The interface main-gui made, whose own surface main-gui-own-surface gives.
#[derive(Clone)]
struct GuiAt(i64);
// The players' panel's corner, and the point a click on it chose.
#[derive(Clone)]
struct PlayersBox(i64, i64);
#[derive(Clone)]
struct PlayersClick(i64, i64);
/// The controls of the window made in this state, which only window-control reads, and its one
/// function has a window before it.
struct WindowControls(Vec<i64>);
/// The same of main-screen-units, for main-screen-unit.
pub(crate) struct ScreenUnits(pub(crate) Vec<i64>);
/// Where the labels' text is, and how long.
struct TextLabels(i64, i64);

/// What the state holds now, which later writes don't change.
/// The run's screen, once a state: 1024 by 768 mostly, else a video mode's or a desktop's that KeepRes keeps
/// (g:screen_width's limit: WinMain, 0x0056c2d3..0x0056c3f0), at the globals where the state has them.
#[derive(Clone, Copy)]
pub struct Screen(pub i64, pub i64);

pub fn screen(cx: &mut Cx) -> Screen {
    if let Some(s) = cx.ctx.get::<Screen>() {
        return *s;
    }
    let (w, h) = cx.rng.choice(&[(1024, 768), (1024, 768), (1152, 864), (1280, 1024), (1600, 1200), (1920, 1080)]);
    for (name, v) in [("screen_width", w), ("screen_height", h)] {
        if let Some(&at) = cx.places.get(name) {
            cx.st.write32(at, v);
        }
    }
    cx.ctx.set(Screen(w, h));
    Screen(w, h)
}

pub fn snapshot(cx: &Cx) -> Memory {
    let mut mem = Memory::default();
    mem.sync(cx.st);
    mem
}

/// The signed dword at `a`.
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

/// A game popup as its destructors find it: its members are destroyed by stubs (consts::POPUP_PARTS)
/// but for its two name lists' vbtables, which the inlined destructors read the lists' virtual
/// bases by, as the constructor (name_list_construct) sets them, and their arena parts' arenas,
/// which the destructors give back to object_arena: none, as the constructor takes object_arena,
/// which no popup's construction holds; and the stubs' anchor of the popup made.
fn popup_destructed(cx: &mut Cx) -> R<i64> {
    popup_destructed_sized(cx, 0x26B4)
}

/// The notice popup (screen_statics.cpp's notice_popup): a game popup with its timer at 0x26b4
/// and a byte of flags at 0x26e4, of 0x26e8 bytes.
const NOTICE_SIZE: i64 = 0x26E8;
const NOTICE_TIMER: i64 = 0x26B4;
const NOTICE_FLAGS: i64 = 0x26E4;

fn notice_timer(cx: &mut Cx, a: i64) -> R<()> {
    civ3_gen_engine::engine_windows::timer_at(cx, a + NOTICE_TIMER, "engine-timer", None)?;
    let flags = cx.rng.getrandbits(8);
    cx.st.write(a + NOTICE_FLAGS, &[flags as u8]);
    Ok(())
}

fn popup_destructed_sized(cx: &mut Cx, size: i64) -> R<i64> {
    let a = place(cx, size)?;
    let bytes = cx.rng.randbytes(size as usize);
    cx.st.write(a, &bytes);
    for list in [0x13E8, 0x1418] {
        cx.st.write(a + list + 4, &d(cx.places["name_list_vbtable"]));
        cx.st.write32(a + list + 0x2C, 0);
    }
    // The popup the stub of its constructor anchors (helpers::DROP_POPUP), which the destructors'
    // stubs drop.
    cx.st.write32(civ3_gen_stubs::consts::POPUP_ANCHOR, a);
    Ok(a)
}

pub fn game_popup(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    game_popup_sized(cx, edge, 0x26B4)
}

/// A game popup whose slots (civ3/ui/game_popup_slots.cpp) look at its buttons' and links'
/// region maps (0x328, 0x4c8), as its layout leaves them, of `size` bytes.
fn game_popup_with_regions(cx: &mut Cx, edge: Option<usize>, size: i64) -> R<i64> {
    let a = game_popup_sized(cx, edge, size)?;
    for at in [0x328, 0x4C8] {
        let map = civ3_gen_engine::engine_regions::regions(cx, None, civ3_gen_engine::engine_regions::Regions::Plain)?;
        let bytes = snapshot(cx).read(cx.st, map, 0x60).expect("the region map was just made");
        cx.st.write(a + at, &bytes);
    }
    // Its own and its head's slots that the slots call: the close (8), the head's open (4) and
    // the popup's 0x184.
    let own = table(cx, &[(0x8, "thiscall0"), (0x184, "thiscall0")])?;
    cx.st.write(a, &d(own));
    let head = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x128, "thiscall0")])?;
    cx.st.write(a + 0x2138, &d(head));
    // The surfaces' jgl objects whose sizes the slots ask (0xd8 width, 0xdc height), or none
    // where a surface was never made: the popup's (0x278) and the head's (0x23b0).
    for at in [0x278, 0x23B0] {
        let jgl = if cx.rng.randrange_to(4) == 0 {
            0
        } else {
            let o = place(cx, 8)?;
            let t = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
            cx.st.write(o, &d(t));
            o
        };
        cx.st.write(a + at, &d(jgl));
    }
    // The text's rows (0x2090), whose line height is at 0x18, or none.
    let rows = if cx.rng.randrange_to(3) == 0 {
        0
    } else {
        let r = place(cx, 0x1C)?;
        cx.st.write(r + 0x18, &d(*cx.rng.choice_ref(&[12, 14, 16, 20])));
        r
    };
    cx.st.write(a + 0x2090, &d(rows));
    // The head's window: shown or not (0x21d8's bit 0), and its rect (0x22e4).
    cx.st.write(a + 0x21D8, &[cx.rng.getrandbits(8) as u8]);
    let (left, top) = (cx.rng.randrange(0, 700), cx.rng.randrange(0, 500));
    let (w, h) = (cx.rng.randrange(50, 300), cx.rng.randrange(50, 300));
    cx.st.write(a + 0x22E4, &words(&[left, top, left + w, top + h]));
    // The window's button pressed (0x208) and held (0x214), mostly neither, and its cursor
    // (0x218): the hand (IDC_HAND) or the arrow (IDC_ARROW).
    for at in [0x208, 0x214] {
        let v = if cx.rng.randrange_to(4) == 0 { 1 } else { 0 };
        cx.st.write(a + at, &d(v));
    }
    let cursor = *cx.rng.choice_ref(&[0x7F89, 0x7F00]);
    cx.st.write(a + 0x218, &d(cursor));
    // Its title (0x5c8), which a new one's setter frees: none, or a block of the heap.
    let title = if cx.rng.randrange_to(2) == 0 { 0 } else { place(cx, 8)? };
    cx.st.write(a + 0x5C8, &d(title));
    // The modal window: this popup, another or none.
    if let Some(&modal) = cx.places.get("modal_window") {
        let other = place(cx, 4)?;
        let v = *cx.rng.choice_ref(&[a, a, other, 0]);
        cx.st.write(modal, &d(v));
    }
    Ok(a)
}

fn game_popup_sized(cx: &mut Cx, edge: Option<usize>, size: i64) -> R<i64> {
    let a = place(cx, size)?;
    let mut obj = Sparse::new(size as usize);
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
    if matches!(cx.ctx.function.as_str(), "name_list_add" | "picture_list_add") {
        civ3_gen_engine::drawing::list_add_arenas(cx, &mut b, 0x18, 0x2C)?;
    }
    let a = place(cx, b.len() as i64)?;
    cx.st.write(a, &b);
    Ok(a)
}


/// A control of a window's list, whose slot 0xf0 is a callback.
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
    // Its style: made and not open, open, or any (-1).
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
    bytes.resize(0x10, 0);
    cx.st.write(cx.places["modal_windows"], &bytes);
    let others = cx.rng.randbytes(0x10);
    cx.st.write(cx.places["modal_others"], &others);
    let bits = cx.rng.getrandbits(32);
    cx.st.write(cx.places["ui_defaults"] + 0x88, &d(bits));
    cx.st.write(cx.places["ui_defaults"] + 0x8C, &d(stack.last().copied().unwrap_or(0)));
    cx.st.write(cx.places["ui_defaults"] + 0x90, &d(count));
    Ok(a)
}

/// The main screen at its global (globals::main_screen) rather than a place of its own, for the
/// functions that reach it there (the network game's, net.rs).
pub struct MainScreenAtGlobal;

pub(crate) fn main_screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // Random bytes but the fields below: the driver's fill's, as the object is too large to write
    // whole into every state.
    let a = if cx.ctx.get::<MainScreenAtGlobal>().is_some() { cx.places["main_screen"] } else { place(cx, MAIN_SCREEN_SIZE)? };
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
    // A unit's step refreshes the units' control, whose vtable the screen's interface holds (at 0x5450).
    if cx.ctx.function == "main_screen_move_unit" {
        write_table(cx, a + 0x5450, &[(0x124, "thiscall0")])?;
    }
    // The unit that main_screen_unit_at's stub gives, at 0x5000: none, or one of random bytes but its
    // place (x at 0x24, y at 0x28) at 0x5004.
    let v = if cx.rng.random() < 0.5 { a + 0x5004 } else { 0 };
    cx.st.write(a + 0x5000, &d(v));
    let x = cx.rng.choice(&[-1, 0, 1, 5, 9]);
    let y = cx.rng.choice(&[-1, 0, 1, 5, 9]);
    cx.st.write(a + 0x5028, &words(&[x, y]));
    if cx.ctx.function == "main_screen_hut_message" {
        // The screen's player, a person's, never the barbarians, as the hut's player is not.
        let v = cx.rng.choice(&[1, 2, 3]);
        cx.st.write(a + 0x4DBC, &d(v));
        hut_world(cx)?;
    }
    Ok(a)
}

/// A unit type's icon's world (unit_screens.cpp's icon_index): three unit types (PRTO, 0x138 bytes) and
/// four eras (ERAS, 0x10c bytes) as real scenarios have them, with their Civilopedia entries, and each
/// player's era; the type's index.
fn icon_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut all = Vec::new();
    let mut telepads = Vec::new();
    for k in 0..3 {
        // Their lists of any shape (rules' unit_type); a telepad list with a block is a scenario's,
        // which the sessions' default rules never have.
        let t = rules::unit_type(cx.rng, cx.lay, cx.st, None)?;
        for at in [UNIT_TYPE_LISTS[0], UNIT_TYPE_LISTS[2]] {
            if t.get_u32((at + INT_LIST.offset("first", 0)) as usize) != 0 {
                telepads.push(UNIT_TYPE_STRUCT.size * k + at);
            }
        }
        all.extend_from_slice(t.get(0, t.len()));
    }
    let types = place_bytes(cx, &all)?;
    for at in telepads {
        reached_bytes(cx, types + at, civ3_gen_units::unit_commands::TELEPADS, INT_LIST.size);
    }
    cx.st.write(cx.places["scenario_unit_types"], &d(types));
    let records = real_biq::records(cx.rng, "ERAS", 4).unwrap_or_else(|| vec![vec![0u8; 0x10C]; 4]);
    let eras = place_bytes(cx, &records.concat())?;
    cx.st.write(cx.places["scenario_eras"], &d(eras));
    let players = cx.places["players"];
    for k in 0..invariants::PLAYERS as i64 {
        let era = cx.rng.randrange_to(4);
        cx.st.write(players + invariants::PLAYER_SIZE * k + 0xF4, &d(era));
    }
    Ok(edge.map_or_else(|| cx.rng.randrange_to(3), |e| e as i64))
}

/// The barbarians' tribes (their civilization's city names, 24 bytes each), the techs' names and the
/// Civilopedia's entries of them, which a goody hut's message names.
const HUT_TRIBES: [&[u8]; 4] = [b"Huns", b"Vandals", b"Goths", b"Celts"];
const HUT_TECHS: [&[u8]; 3] = [b"Bronze Working", b"Pottery", b"Alphabet"];
/// The kind of a hut's outcome (hut_outcome's, 0 to 7), which its value follows.
struct HutKind(i64);

/// What a goody hut's message reads (main_screen_hut.cpp): the barbarians' names (civilization 0's city
/// names), the governments' names and the players' governments, the techs' icons, the game's popup
/// form, and the Civilopedia's entries, techs (kind 6) and others, which its tech's link looks up.
fn hut_world(cx: &mut Cx) -> R<()> {
    let names: Vec<u8> = HUT_TRIBES.iter().flat_map(|n| { let mut b = n.to_vec(); b.resize(24, 0); b }).collect();
    let list = place_bytes(cx, &names)?;
    // Its vtable, an address as each record's is, and the barbarians' names.
    let civ_vtable = place_bytes(cx, &[0u8; 0x24])?;
    let mut civ = vec![0u8; 0x18];
    civ[0..4].copy_from_slice(&d(civ_vtable));
    civ[0x14..0x18].copy_from_slice(&d(list));
    let civs = place_bytes(cx, &civ)?;
    cx.st.write(cx.places["scenario_civilizations"], &d(civs));
    // Their names and vtables, which the message reads, and their diplomats' and spies' levels and
    // workers' rate, which it does not: the GOVT reader takes those from the file unclamped
    // (limits.toml), mostly the install's values and now and then any.
    let gov_vtable = place_bytes(cx, &[0u8; 0x14])?;
    let mut governments = vec![0u8; 4 * 0x1E8];
    for (k, name) in [&b"Despotism"[..], b"Monarchy", b"Republic", b"Democracy"].iter().enumerate() {
        let at = k * 0x1E8;
        governments[at..at + 4].copy_from_slice(&d(gov_vtable));
        governments[at + 0x2C..at + 0x2C + name.len()].copy_from_slice(name);
        let real = [1, cx.rng.randrange(1, 3), cx.rng.randrange(1, 5)];
        for (field, v) in [0x194, 0x198, 0x1C0].into_iter().zip(real) {
            let v = if cx.rng.random() < 0.15 { cx.rng.randrange(i32::MIN as i64, i32::MAX as i64 + 1) } else { v };
            governments[at + field..at + field + 4].copy_from_slice(&d(v));
        }
    }
    let governments = place_bytes(cx, &governments)?;
    cx.st.write(cx.places["scenario_governments"], &d(governments));
    let players = cx.places["players"];
    for k in 0..invariants::PLAYERS as i64 {
        let g = cx.rng.randrange_to(4);
        cx.st.write(players + invariants::PLAYER_SIZE * k + 0xA0, &d(g));
    }
    let icons = place_bytes(cx, &vec![0u8; 0x2C * HUT_TECHS.len()])?;
    cx.st.write(cx.places["tech_icons"], &d(icons));
    // The game's popup form, which get_popup_form always gives (its stub's, POPUP_FORM): its vtable, the
    // popups' (whose text slot, 0x170, the test's globals make a callback), and its flag of no image
    // (0x1590), which decides whether the tech's icon is its picture.
    let popup = place(cx, 0x2140)?;
    let v = cx.places["popup_vtable"];
    cx.st.write(popup, &d(v));
    cx.st.write(popup + 0x1590, &d(if cx.rng.random() < 0.3 { 1 } else { 0 }));
    cx.st.write(POPUP_FORM, &d(popup));
    // The Civilopedia's entries (name at 4, kind at 0x10c), as its read makes them (civilopedia_read): the
    // sections' heads (kinds 0xd to 0xf), and the techs', each of its name, or now and then the invalid one
    // (kind 0x10, "INVALID") of a tech whose key the scenario left empty, which the search of its name finds not.
    let pedia = cx.places["civilopedia"];
    let mut entries = Vec::new();
    for k in 0..17 {
        let mut e = vec![0u8; 0x110];
        e[4..4 + 7].copy_from_slice(b"Section");
        let kind = if k == 0 { 0xF } else if k >= 13 { 0xE } else { 0xD };
        e[0x10C..0x110].copy_from_slice(&d(kind));
        entries.extend(d(place_bytes(cx, &e)?));
    }
    for name in HUT_TECHS {
        let mut e = vec![0u8; 0x110];
        let (name, kind) = if cx.rng.random() < 0.8 { (name, 6) } else { (&b"INVALID"[..], 0x10) };
        e[4..4 + name.len()].copy_from_slice(name);
        e[0x10C..0x110].copy_from_slice(&d(kind));
        entries.extend(d(place_bytes(cx, &e)?));
    }
    let count = entries.len() as i64 / 4;
    let entries = place_bytes(cx, &entries)?;
    cx.st.write(pedia + 0x9070, &d(count));
    cx.st.write(pedia + 0x9178, &d(entries));
    Ok(())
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

pub(crate) fn main_screen_units(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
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
    let ids: Vec<i64> = (0..n).collect();
    screen_over_units(cx, a, &units, &ids, n + 1)?;
    Ok(a)
}

/// The screen's parts over its units (`units`, the list's, whose ids are `ids`), of main-screen-units
/// and of the network game's screen over a unit world (net.rs): its list of selectable units, ids of
/// its units and now and then `absent`, an id of none; nodes whose slot 0 (their deleting destructor)
/// is a callback; the selected unit, its tiles and selection, and its interface's refresh.
pub(crate) fn screen_over_units(cx: &mut Cx, a: i64, units: &[i64], ids: &[i64], absent: i64) -> R<()> {
    let mut ids: Vec<i64> = ids.iter().copied().filter(|_| cx.rng.random() < 0.8).collect();
    if cx.rng.random() < 0.2 {
        ids.push(absent);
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
        let mut any = units.to_vec();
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
    Ok(())
}

/// The screen of a person's turn (main_screen_end_human_turn, civ3/ui/main_screen.cpp): the keys' screen over the
/// command unit's world, the unit selected or none, whose turn the screen plays (Unit::take_turn_slot, its vtable's 0x54).
/// The cycle's list stays empty, as the stub of its append adds no unit (main_screen_assemble_units'
/// unit_id_list_append), and the selection stays, whose stub selects none (main_screen_select_unit): the cycle's going
/// round (0x004dfc70) and the turn's end without a unit after one moved (0x004dfd2f) are the golden sessions'. Its caller clears the screen's
/// `loading` just before (game_people_turns, 0x004f5d94), and its hotseat victory check and vote may have ended the
/// game then (0x004f5d0c, 0x004f5d18). No unit's move is being animated, on the screen's animator or the global's,
/// as the animator's run's stub ends none; outside a network game the waits at 0x004dfd06 and 0x004dfd80 find none
/// either: what adds a moving unit (animator_add_moving, 0x004f0290, called at 0x005bac55, 0x005baf99, 0x005bb30f,
/// 0x005bb406, 0x005cba12 and by unit_set_moving at 0x005ccb79, itself called to set at 0x004a4baf and 0x004a4cb1) drops
/// it or waits the list out before it returns, but at a network game's caps, and no golden session enters them with one; the
/// tutorial is off, whose lessons are tutorial_unit_lessons' own tests'; the debug bits without the one the function
/// sets and clears (0x004dfcf3, 0x004dfe11); the turns still to end without a moved unit none, as only the function's
/// decrement writes them (0x004dfd3f); and the person's end of the turn at the first frame of the message pump
/// (PUMP_CLEARS), as the key's handler that a frame runs ends it.
fn turn_screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen_keys(cx, edge)?;
    let unit = cx.ctx.get::<Query>().map_or(0, |q| q.unit);
    if unit != 0 {
        write_table(cx, unit, &[(0x2C, "unit_count_2c"), (0x50, "thiscall3"), (0x54, "thiscall0")])?;
    }
    cx.st.write(a + 0x2E199, &[0]);
    cx.st.write(a + 0x2F9C4, &d(0));
    cx.st.write(cx.places["animator"] + 0x180C, &d(0));
    cx.ctx.pump_clears = a + 0x2E198;
    cx.st.write(cx.places["tutorial_on"], &[0]);
    cx.st.write(cx.places["turns_ended_unmoved"], &d(0));
    let quit = i64::from(cx.rng.random() < 0.1);
    cx.st.write(cx.places["quit_game"], &d(quit));
    let game = cx.places["game"];
    let preferences = cx.rng.getrandbits(31);
    cx.st.write(game + 0x20, &d(preferences));
    let debug = cx.rng.choice(&[0, 0, 1, 4, 8, 0xC, 0xD]);
    cx.st.write(game + 0x28, &d(debug));
    let turn = cx.rng.randrange(0, 8);
    cx.st.write(game + 0x54, &d(turn));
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

/// The screen's mouse's handlers and timers (civ3/ui/main_screen_mouse.cpp).
const MOUSE: [&str; 8] = [
    "main_screen_left_released", "main_screen_left_down", "main_screen_left_up", "main_screen_right_up",
    "main_screen_mouse_move", "main_screen_left_double_click", "main_screen_hold_timer", "main_screen_click_timer",
];

/// What the mouse's earlier presses left: a double click's flag, the click's city's box part (none, or one
/// of its three), its city and unit (none, or the world's), the left button held, and the drag's tiles (-1s
/// where none is, else the selected unit's and a tile near it).
fn mouse_state(cx: &mut Cx, a: i64) -> R<()> {
    let q = cx.ctx.get::<Query>().cloned();
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4D78, &[v]);
    let part = cx.rng.choice(&[-1, -1, 0, 1, 2]);
    cx.st.write(a + 0x4D80, &d(part));
    let city = if cx.rng.random() < 0.5 { 0 } else { cx.ctx.get::<CityQuery>().map_or(0, |c| c.cities.first().copied().unwrap_or(0)) };
    cx.st.write(a + 0x4D7C, &d(city));
    let unit = match &q {
        Some(q) if cx.rng.random() < 0.6 => {
            let mut all = vec![q.unit];
            all.extend_from_slice(&q.near);
            cx.rng.choice(&all)
        }
        _ => 0,
    };
    cx.st.write(a + 0x4D84, &d(unit));
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E21, &[v]);
    let drag = match &q {
        Some(q) if cx.rng.random() < 0.6 => [q.x, q.y, q.x + cx.rng.choice(&[0, 1, 2]), q.y + cx.rng.choice(&[0, 1, 3])],
        _ => [-1; 4],
    };
    cx.st.write(a + 0x4E84, &words(&drag));
    // The click's and the hold's timers (0x4d88, 0x4e24), as the screen's constructor makes them
    // (timer_construct): stopped, of resolution 5.
    let timer = cx.places["timer_vtable"];
    for at in [0x4D88, 0x4E24] {
        cx.st.write(a + at, &words(&[timer, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0]));
    }
    // The interface's mouse move (its slot 0x6c), which the screen's passes the mouse on to.
    write_table(cx, a + 0x5450, &[(0x124, "thiscall0"), (0x6C, "thiscall2")])
}

/// The end of a dragged go-to (main_screen_goto), which main_screen_draw_goto_path's caller passes it.
#[derive(Clone, Copy)]
struct GotoEnd(i64, i64);

/// A dragged go-to (civ3/ui/main_screen_goto.cpp), as the go-to's command starts it at the selected unit's tile
/// (main_commands.cpp, its 0x10) and the drag moves its end: in a mode whose drag the animator draws (animator.cpp:
/// the go-to's 1, the like units' 0x12). The path search's kept steps (trade_net.h, the search's flags 0x2001) as
/// set_unit_path leaves them where its stub answers a path: a walk from the start to the end that never crosses
/// itself, each tile reached with its direction back, the start too (its direction none, 0), the others untouched;
/// a search that finds the end reached it from the start (path_search.cpp's walk back). The go-to's marker
/// (the animator's 0x193c) as the start-up loads it: its art's palette object, which animation_player_palette's
/// stub answers, and its FLC player (its 0x58) with its frame's sprite, of a size.
fn main_screen_goto(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen_keys(cx, None)?;
    let m = cx.ctx.world_map.clone().expect("a go-to's world needs a map-world");
    let q = cx.ctx.get::<Query>().cloned();
    // The go-to's turns divide by the unit's move points, which an army without units has none of at a road
    // rate of 1 (max_move_points): as in the moves' worlds (unit_queries.rs), the game's armies that move have
    // a unit, so an army's road rate is more than 1 here.
    let rate_at = cx.places["scenario_road_movement_rate"];
    if q.as_ref().is_some_and(|q| q.army) && read32(cx.st, rate_at) == 1 {
        let rate = cx.rng.choice(&[2, 3]);
        cx.st.write(rate_at, &d(rate));
    }
    let mode = cx.rng.choice(&[1, 0x12]);
    cx.st.write(a + 0x4ECC, &d(mode));
    cx.st.write(a + 0x4E80, &[1]);
    let on = |x: i64, y: i64| 0 <= x && x < m.width && 0 <= y && y < m.height;
    let start = match &q {
        Some(q) if on(q.x, q.y) => (q.x, q.y),
        _ => {
            let y = cx.rng.randrange_to(m.height);
            ((cx.rng.randrange_to(m.width) & !1) | (y & 1), y)
        }
    };
    let length = match edge {
        Some(0) => 0,
        Some(_) => cx.rng.randrange(1, 12),
        None => if cx.rng.random() < 0.15 { 0 } else { cx.rng.randrange(1, 12) },
    };
    let w = m.width;
    let index = |x: i64, y: i64| (w / 2) * y + x / 2;
    let mut steps = Sparse::new((0x10 * (w / 2) * m.height) as usize);
    steps.put((0x10 * index(start.0, start.1) + 3) as usize, &[0xC0]);
    let mut walked = vec![start];
    let mut at = start;
    for _ in 0..length {
        let next: Vec<(i64, (i64, i64))> = (0..8)
            .filter_map(|k| {
                let (dx, dy) = NEIGHBOURS[k as usize];
                let (mut x, mut y) = (at.0 + dx, at.1 + dy);
                if m.flags & 1 != 0 {
                    x = x.rem_euclid(m.width);
                }
                if m.flags & 2 != 0 {
                    y = y.rem_euclid(m.height);
                }
                (on(x, y) && !walked.contains(&(x, y))).then_some((k, (x, y)))
            })
            .collect();
        if next.is_empty() {
            break;
        }
        let (k, to) = next[cx.rng.randrange_to(next.len() as i64) as usize];
        // Its direction back is the step's opposite (neighbor_offset's numbering, less 1).
        steps.put((0x10 * index(to.0, to.1) + 3) as usize, &[0xC0 | ((k + 4) % 8) as u8]);
        walked.push(to);
        at = to;
    }
    let kept = civ3_gen_units::place_sparse(cx, &steps)?;
    let net = cx.places["trade_net"];
    cx.st.write(net + 4, &d(m.width));
    cx.st.write(net + 0x20, &d(kept));
    cx.st.write(a + 0x4E84, &words(&[start.0, start.1, at.0, at.1]));
    cx.ctx.set(GotoEnd(at.0, at.1));
    let marker = cx.places["animator"] + 0x193C;
    let info = place(cx, 0x80)?;
    let palette = place(cx, 4)?;
    cx.st.write(info + 0x78 + 4, &d(palette));
    cx.st.write(marker + 0xE4, &d(info));
    cx.st.write(marker + 0x58 + 4, &d(1));
    let (sw, sh) = (cx.rng.choice(&[32, 64, 96]), cx.rng.choice(&[32, 48, 64]));
    cx.st.write(marker + 0x58 + 8, &[0u8; 0x2C]);
    cx.st.write(marker + 0x58 + 8 + 0x10, &words(&[sw, sh, sw, sh, 0, 0]));
    // The frame's jgl sprite, which draws it blended (its slot 0x8c) and scaled (0x88).
    let frame = table(cx, &[(0x8C, "drawing_ok6"), (0x88, "drawing_ok9")])?;
    let object = place(cx, 4)?;
    cx.st.write(object, &d(frame));
    cx.st.write(marker + 0x58 + 8 + 4, &d(object));
    // The screen's surface (0x274) and its turn window's (0x514c), each with its jgl surface as the start-up
    // makes them: this screen's, which the path and the turns are drawn onto, and the global screen's, which
    // the marker is drawn onto and shaded from.
    for screen in [a, cx.places["main_screen"]] {
        for at in [0x274, 0x514C] {
            let jgl = place(cx, 4)?;
            cx.st.write(screen + at + 4, &d(jgl));
        }
    }
    Ok(a)
}

/// The colonies' labels' world (civ3/ui/main_screen_colonies.cpp): the screen with its cities' font and its
/// surface's jgl surface; colonies (colony_list's MapBuilding objects) at tiles of the map, which the tiles'
/// building words name, as a colony's placing leaves them (map_buildings.cpp), and other tiles of none or of
/// another kind's building (an airfield's, a radar tower's or an outpost's overlay); the tiles' resources, the
/// scenario's GOOD records with their icons and the techs they need, which the players know or not; and the
/// map's resource icons and their shade table.
fn main_screen_colonies(cx: &mut Cx) -> R<i64> {
    use civ3_gen_cities::territory::{AIRFIELD, BUILDING_ID, BUILDING_SIZE, LIST_LAST, LIST_SLOTS, OUTPOST, RADAR, TILE_BUILDING, TILE_OVERLAYS, TILE_RESOURCE};
    const ICONS: i64 = 24;
    const TECHS: i64 = 8;
    let a = main_screen(cx, None)?;
    let font = civ3_gen_engine::drawing::value_int(cx, "drawing-font", None)?;
    cx.st.write(a + 0x4EB0, &d(font));
    let surface = civ3_gen_engine::drawing::value_int(cx, "drawing-surface", None)?;
    let jgl = read32(cx.st, surface + 4);
    cx.st.write(a + 0x274 + 4, &d(jgl));
    let m = cx.ctx.world_map.clone().expect("the colonies' world needs a map-world");
    // The techs and who knows them (player_queries.rs's).
    cx.st.write(cx.places["scenario_tech_count"], &d(TECHS));
    let known: Vec<i64> = (0..TECHS).map(|_| cx.rng.getrandbits(32)).collect();
    let at = place_bytes(cx, &words(&known))?;
    cx.st.write(cx.places["game"] + civ3_gen_units::player_queries::GAME_KNOWN, &d(at));
    let n_goods = cx.rng.choice(&[1, 4, 26]);
    let mut goods = Sparse::new((0x5C * n_goods) as usize);
    for k in 0..n_goods {
        let mut record = vec![0; 0x5C];
        let name = cx.rng.choice(&[&b"Iron"[..], b"Horses", b"Spices"]);
        record[4..4 + name.len()].copy_from_slice(name);
        record[0x48..0x4C].copy_from_slice(&d(k % ICONS));
        let tech = if cx.rng.random() < 0.3 { -1 } else { cx.rng.randrange_to(TECHS) };
        record[0x4C..0x50].copy_from_slice(&d(tech));
        goods.put((0x5C * k) as usize, &record);
    }
    let goods_at = civ3_gen_units::place_sparse(cx, &goods)?;
    cx.st.write(cx.places["scenario_goods"], &d(goods_at));
    cx.st.write(cx.places["scenario_good_count"], &d(n_goods));
    let grid = cx.places["map_renderer"];
    for at in [0x3EAC, 0x3EB0] {
        let mut sprites = Vec::new();
        for _ in 0..ICONS {
            let sprite = civ3_gen_engine::drawing::value_int(cx, "drawing-sprite", None)?;
            sprites.extend_from_slice(&read(cx, sprite, 0x2C));
        }
        let placed = place_bytes(cx, &sprites)?;
        cx.st.write(grid + at, &d(placed));
    }
    let shade = civ3_gen_engine::drawing::value_int(cx, "drawing-lut-handle", None)?;
    cx.st.write(cx.places["resource_shade"], &d(shade));
    // The colonies, each at a tile of the map (x and y of the same parity), of a player.
    let n = cx.rng.randrange(1, 5);
    let mut objects = Vec::new();
    for id in 0..n {
        let mut data = Sparse::new(BUILDING_SIZE as usize);
        let y = cx.rng.randrange_to(m.height);
        let x = (cx.rng.randrange_to(m.width) & !1) | (y & 1);
        data.pack_into("<iHHHHB", BUILDING_ID as usize, &[id, x & 0xFFFF, 0, y, 0, cx.rng.randrange_to(8)]);
        objects.push(civ3_gen_units::place_sparse(cx, &data)?);
    }
    let slots: Vec<i64> = objects.iter().flat_map(|o| [-1, o + 0x1C]).collect();
    let at = place_bytes(cx, &words(&slots))?;
    let list = cx.places["colony_list"];
    cx.st.write(list + LIST_SLOTS, &d(at));
    cx.st.write(list + LIST_LAST, &d(n - 1));
    for t in m.pool.iter().chain([&m.dummy]) {
        let building = if cx.rng.random() < 0.4 { -1 } else { cx.rng.randrange_to(n) };
        cx.st.write(t + TILE_BUILDING, &(building as i16).to_le_bytes());
        let other = if building != -1 && cx.rng.random() < 0.2 { cx.rng.choice(&[AIRFIELD, RADAR, OUTPOST]) } else { 0 };
        let overlays = read32(cx.st, t + TILE_OVERLAYS) & !(AIRFIELD | RADAR | OUTPOST) | other;
        cx.st.write(t + TILE_OVERLAYS, &d(overlays));
        let good = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(n_goods) };
        cx.st.write(t + TILE_RESOURCE, &d(good));
    }
    Ok(a)
}

/// The credits' screen as its loading leaves it (credits.h, 0x004f77b0): its stack's blocks, of malloc's, below
/// its count, the rest none; its four sprites, each made or none, deleted by their slot 0; its entries, a list
/// by their 0xac, each with a sprite at 0x80 that the loading copies from its surface (sprite_copy_surface,
/// 0x004f7c35 to 0x004f7c3b), which its release (sprite_release) frees.
fn credits_entry(cx: &mut Cx) -> R<i64> {
    let e = place(cx, 0xB0)?;
    let sprite = civ3_gen_engine::drawing::value_int(cx, "drawing-sprite", None)?;
    let bytes = civ3_gen_engine::common::read(cx, sprite, 0x2C);
    cx.st.write(e + 0x80, &bytes);
    Ok(e)
}

fn credits_loaded(cx: &mut Cx) -> R<i64> {
    let at = cx.places["credits"];
    let count = cx.rng.choice(&[0, 1, 5, 0x20]);
    let mut stack = vec![0i64; 0x200];
    for slot in stack.iter_mut().take(count as usize) {
        *slot = place(cx, 0x20)?;
    }
    cx.st.write(at + 0xC74, &d(count));
    cx.st.write(at + 0xC78, &words(&stack));
    for k in 0..4 {
        let sprite = if cx.rng.random() < 0.7 { write_new_object(cx)? } else { 0 };
        cx.st.write(at + 0x574 + 4 * k, &d(sprite));
    }
    let n = cx.rng.randrange_to(4);
    let mut next = 0;
    for _ in 0..n {
        let e = credits_entry(cx)?;
        cx.st.write(e + 0xAC, &d(next));
        next = e;
    }
    cx.st.write(at + 0x598, &d(next));
    Ok(at)
}

fn write_new_object(cx: &mut Cx) -> R<i64> {
    let o = place(cx, 0x2C)?;
    let vtable = table(cx, &[(0, "thiscall1")])?;
    cx.st.write(o, &d(vtable));
    Ok(o)
}

/// The screen as the L key's popup of the cities finds it: the world's cities each with its name as the city's
/// record holds it (24 bytes, a text within), which the popup lists and sorts.
fn main_screen_cities(cx: &mut Cx) -> R<i64> {
    let a = main_screen_keys(cx, None)?;
    let list = cx.places["city_list"];
    let (slots, last) = (read32(cx.st, list + 4), read32(cx.st, list + 0x10) as i32 as i64);
    let names = [&b"Rome"[..], b"Athens", b"Babylon", b"Thebes", b"Memphis"];
    for id in 0..=last.max(-1) {
        if slots == 0 {
            break;
        }
        let item = read32(cx.st, slots + 8 * id + 4);
        if item == 0 || item == 0x1C {
            continue;
        }
        let mut name = [0u8; 24];
        let n = cx.rng.choice(&names);
        name[..n.len()].copy_from_slice(n);
        cx.st.write(item - 0x1C + 0x1E0, &name);
    }
    // The map's first sea of its landmasses (map.h's largest_sea): none (-1, the landmasses' clear's) or one of the
    // first, which a sea unit's landmass, a harbour's land under it, can be below.
    let sea = cx.rng.choice(&[-1, 0, 1, 2, 4]);
    cx.st.write(cx.places["map"] + 0x150, &d(sea));
    Ok(a)
}

pub(crate) fn main_screen_keys(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = main_screen(cx, None)?;
    // The map's renderer (map_renderer, a global object), whose redraw of the whole map (its slot
    // 0x110) a key asks for.
    write_table(cx, cx.places["map_renderer"], &[(0x110, "thiscall0")])?;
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
    // The flag that selecting a unit clears (main_screen.h, dragging), which a key's path reads.
    let v = cx.rng.randrange_to(2) as u8;
    cx.st.write(a + 0x4E80, &[v]);
    if MOUSE.contains(&cx.ctx.function.as_str()) {
        mouse_state(cx, a)?;
    }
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
    // The unit that a player's new unit's stub gives (marks::city_turn::SPAWNED_UNIT, an upgrade's or a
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
    // A city is founded by the selected unit: the command's button and key are the selected unit's
    // (main_gui_set_up_command_buttons, main_screen_key_down's B), whose founding reads it (0x004d9caf).
    let keep = match edge {
        _ if cx.ctx.function == "main_screen_found_city" => true,
        Some(e) => [true, false][e],
        None => cx.rng.random() < 0.85,
    };
    cx.st.write(a + 0x4D74, &d(if keep { unit } else { 0 }));
    // The main screen's right-click menu, with the items of its menus.
    if cx.places.contains_key("right_click_menu") {
        let n = cx.rng.randrange(1, 13);
        right_click_menu(cx, n)?;
    }
    for k in 0..50 {
        cx.st.write(a + 0x590 + 0x170 * k + 4, &[0]);
    }
    if cx.ctx.function == "main_screen_found_city" {
        found_city(cx, unit)?;
    }
    // The modes' cursors and targets: a mode its commands set (main_screen_mode_cursor's callers' and the
    // helpers' constants, 0x14 by the city's menu at 0x004e9da6), with mode 5's cursor over it or not, its target
    // shown or not and its range (main_screen_set_mode's -1, or a type's range).
    if matches!(cx.ctx.function.as_str(), "main_screen_mode_target" | "main_screen_mode_path" | "main_screen_mode_reset" | "main_screen_end_mode") {
        let mode = cx.rng.choice(&[0, 1, 3, 4, 5, 6, 7, 8, 9, 0xA, 0xB, 0xC, 0xE, 0xF, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16]);
        let mode_5 = cx.rng.randrange_to(2) as u8;
        cx.st.write(a + 0x4ECC, &d(mode));
        cx.st.write(a + 0x4ED0, &[mode_5]);
        let range = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(8) };
        cx.st.write(a + 0x4ED4, &d(range & M32));
        let shown = cx.rng.randrange_to(2) as u8;
        cx.st.write(a + 0x2E1AC, &[shown]);
    }
    // A group's go-to has its leader take its turn (Unit::take_turn_slot, the unit's vtable's 0x54).
    if cx.ctx.function == "main_screen_join" && unit != 0 {
        write_table(cx, unit, &[(0x2C, "unit_count_2c"), (0x50, "thiscall3"), (0x54, "thiscall0")])?;
    }
    // A unit's new name, as the popup's edit field leaves it in entered_text: empty, or a name.
    if cx.ctx.function == "main_screen_name_unit" {
        let typed: &[u8] = cx.rng.choice(&[b"\0".as_slice(), b"Hannibal\0".as_slice(), b"First Legion\0".as_slice()]);
        cx.st.write(cx.places["entered_text"], typed);
    }
    // The debug key's new unit: of a player and type of the world, at an experience level (its popup's choices,
    // main_screen_debug_key).
    if cx.ctx.function == "main_screen_create_unit" {
        let n = cx.ctx.get::<UnitRules>().map_or(1, |r| r.n);
        let (p, t, e) = (cx.rng.randrange_to(4), cx.rng.randrange_to(n), cx.rng.randrange_to(4));
        cx.st.write(a + 0x4EA0, &words(&[p, t, e]));
    }
    // The cities' keys go round the list from the nearest city, which find_nearest_city's stub gives
    // (marks::city_turn::NEAREST_CITY): the world's cities whole with their places and states, and one of them.
    if cx.ctx.function == "main_screen_zoom_key" {
        let cities = whole_cities(cx)?;
        let nearest = if cities.is_empty() { 0 } else { cx.rng.choice_ref(&cities).0 };
        cx.st.write(NEAREST_CITY, &d(nearest));
    }
    // A fortification in a network game queues its animation for the others (animation_queue.cpp).
    if cx.ctx.function == "main_screen_fortify" {
        civ3_gen_moves::bombard::queue(cx, None, false);
    }
    Ok(a)
}

/// The founding of a city: the world's cities whole with their names, which the name typed must be none of; the
/// name typed (entered_text, the popup's edit field's), now and then empty, blank or a city's; and the city that
/// the founding's stub gives (HUT_CITY), on the unit's tile with a name of its own.
fn found_city(cx: &mut Cx, unit: i64) -> R<()> {
    let names = whole_cities(cx)?;
    let mut typed: Vec<u8> = match cx.rng.randrange_to(5) {
        0 => b"".to_vec(),
        1 => b"  ".to_vec(),
        2 if !names.is_empty() => cx.rng.choice_ref(&names).1.clone(),
        _ => b"New Town".to_vec(),
    };
    typed.push(0);
    cx.st.write(cx.places["entered_text"], &typed);
    let mem = snapshot(cx);
    let (Some(x), Some(y)) = (s32(&mem, cx, unit + 0x24), s32(&mem, cx, unit + 0x28)) else { return Ok(()) };
    let mut city = Sparse::new(CITY_SIZE);
    city.put_le(0x24, x as i64, 2);
    city.put_le(0x26, y as i64, 2);
    city.put(0x1E0, &ljust(b"Founded", 24));
    let at = place(cx, CITY_SIZE as i64)?;
    cx.st.write_sparse(at, &city);
    cx.st.write(HUT_CITY, &d(at));
    Ok(())
}

/// The game's popup (get_popup_form's stub's), as main-screen-keys and main-loop make it.
pub fn popup_form(cx: &mut Cx) -> R<()> {
    let form = game_popup(cx, None)?;
    write_table(cx, form, &[(0x170, "popup_text"), (0x184, "thiscall0")])?;
    cx.st.write(POPUP_FORM, &d(form));
    Ok(())
}

/// The right-click menu (context_menu.h) with `n` items, as its adds leave them: each a text
/// of the heap, an id of its own (the drag's item -2 among them now and then) and flags, the free
/// slots after them without a text and of id -1, as the menu's clear leaves them.
fn right_click_menu(cx: &mut Cx, n: i64) -> R<()> {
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
    cx.st.write(cx.places["right_click_menu"] + MENU_ITEMS, &items);
    cx.st.write(cx.places["right_click_menu"] + MENU_COUNT, &d(n));
    Ok(())
}

/// The great wonders of conquests.biq's BLDG records (biq-records:BLDG): their indexes.
fn great_wonders() -> Vec<i64> {
    real_biq::first_file_records("BLDG")
        .iter()
        .enumerate()
        .filter(|(_, body)| {
            let m = real_biq::memory("BLDG", body);
            u32::from_le_bytes(m[0xF0..0xF4].try_into().unwrap()) & 0x4 != 0
        })
        .map(|(i, _)| i as i64)
        .collect()
}

/// The Civilopedia's entry kinds (Civilopedia::Kind, civ3/ui/civilopedia.h) that the tables of links hold.
pub const PEDIA_GOVERNMENT: i64 = 4;
pub const PEDIA_IMPROVEMENT: i64 = 5;
pub const PEDIA_TECH: i64 = 6;
pub const PEDIA_UNIT: i64 = 9;
pub const PEDIA_GREAT_WONDER: i64 = 0xA;
pub const PEDIA_SMALL_WONDER: i64 = 0xB;

/// The Civilopedia's entries as `civilopedia` made them: by place, each its address, kind and record.
#[derive(Clone)]
pub struct Pedia {
    pub entries: Vec<(i64, i64, i64)>,
}

impl Pedia {
    /// The places of the entries of `kinds`.
    pub fn of(&self, kinds: &[i64]) -> Vec<i64> {
        (0..self.entries.len() as i64).filter(|k| kinds.contains(&self.entries[*k as usize].1)).collect()
    }
}

/// The Civilopedia as the scenario's load makes it of the scenario's records (civilopedia_read,
/// civ3/ui/civilopedia.cpp), which every game has: scenario_load.cpp reads it with the rules. Its entries
/// (0x9178, their count at 0x9070): the 17 sections' heads (each its number as its record), and one of each tech,
/// building, good, unit type that is no other's, worker job and the colony's, terrain and the game's own up to 17,
/// government, and civilization but the barbarians'; each of its kind (0x10c), record (0x110) and place (0x108),
/// and a name: its record's where the world wrote one, else one of its own. And the kinds' tables of their
/// records' entries (0x3618), -1 for none, those of the unit types that are another's (0xa0) that one's, each
/// followed by any bytes, as a block of the heap is. A building's entry, of the kind of its wonder
/// flags (civilopedia_buildings.cpp), is under the three buildings' kinds, as building_civilopedia_kind's stub
/// answers any of them; a good's of its type's (civilopedia_goods.cpp). The concepts' entries are left out: no
/// table links them. A count the world left unset leaves its kind's table unset too, which the fill check finds
/// a read of. Made once a state, where the world made no Civilopedia of its own.
pub fn civilopedia(cx: &mut Cx) -> R<Pedia> {
    if let Some(p) = cx.ctx.get::<Pedia>() {
        return Ok(p.clone());
    }
    let pedia = cx.places["civilopedia"];
    let count = |cx: &mut Cx, name: &str| cx.st.read_word32(cx.places[name]).map(|v| (v as i32 as i64).max(0));
    let array = |cx: &mut Cx, name: &str| cx.st.read_word32(cx.places[name]).filter(|a| *a != 0);
    let field = |cx: &mut Cx, at: i64| cx.st.read_word32(at).map(|v| v as i32 as i64);
    // A record's name as the entry copies it (cut to 0x3f bytes), where the world wrote it whole.
    let name = |cx: &mut Cx, at: i64| -> Option<Vec<u8>> {
        let mut out = Vec::new();
        for k in 0..0x3F {
            let b = *cx.st.read_written(at + k, 1)?.first()?;
            if b == 0 {
                break;
            }
            out.push(b);
        }
        Some(out)
    };
    // Each entry's kind, record, and its record's address and name's offset. First the sections' heads, in the
    // read's order: each its number (Civilopedia::Section) and kind.
    const SECTIONS: [(i64, i64); 17] = [(0, 0xF), (0xB, 0xD), (6, 0xD), (5, 0xD), (2, 0xD), (0xA, 0xD), (8, 0xD), (9, 0xD), (7, 0xD),
        (3, 0xD), (4, 0xD), (1, 0xD), (0xC, 0xD), (0xD, 0xE), (0xE, 0xE), (0xF, 0xE), (0x10, 0xE)];
    let mut made: Vec<(i64, i64, Option<(i64, i64)>)> = SECTIONS.iter().map(|(number, kind)| (*kind, *number, None)).collect();
    let techs = count(cx, "scenario_tech_count");
    let techs_at = array(cx, "scenario_techs");
    for i in 0..techs.unwrap_or(0) {
        made.push((PEDIA_TECH, i, techs_at.map(|a| (a + 0x74 * i, 4))));
    }
    let buildings = count(cx, "scenario_building_count");
    let buildings_at = array(cx, "scenario_buildings");
    for i in 0..buildings.unwrap_or(0) {
        let rec = buildings_at.map(|a| a + 0x110 * i);
        let traits = match rec {
            Some(r) => field(cx, r + 0xF0).unwrap_or(0),
            None => 0,
        };
        let kind = if traits & 4 != 0 { PEDIA_GREAT_WONDER } else if traits & 8 != 0 { PEDIA_SMALL_WONDER } else { PEDIA_IMPROVEMENT };
        made.push((kind, i, rec.map(|r| (r, 0x44))));
    }
    let goods = count(cx, "scenario_good_count");
    let goods_at = array(cx, "scenario_goods");
    for i in 0..goods.unwrap_or(0) {
        let rec = goods_at.map(|a| a + 0x5C * i);
        let kind = match rec {
            Some(r) => field(cx, r + 0x3C).filter(|t| (0..3).contains(t)).map_or(1, |t| t + 1),
            None => 1,
        };
        made.push((kind, i, rec.map(|r| (r, 4))));
    }
    let types = count(cx, "scenario_unit_type_count");
    let types_at = array(cx, "scenario_unit_types");
    let mut others = Vec::new();
    for i in 0..types.unwrap_or(0) {
        let rec = types_at.map(|a| a + UNIT_TYPE_SIZE * i);
        let other = match rec {
            Some(r) => field(cx, r + 0xA0).unwrap_or(-1),
            None => -1,
        };
        if other != -1 && (0..types.unwrap_or(0)).contains(&other) {
            others.push((i, other));
            continue;
        }
        made.push((PEDIA_UNIT, i, rec.map(|r| (r, 8))));
    }
    let jobs = count(cx, "scenario_worker_job_count");
    for i in 0..=jobs.unwrap_or(0) {
        made.push((7, i, None));
    }
    let terrains = count(cx, "scenario_terrain_count");
    for i in 0..terrains.unwrap_or(0).max(17) {
        made.push((8, i, None));
    }
    let governments = count(cx, "scenario_government_count");
    let governments_at = array(cx, "scenario_governments");
    for i in 0..governments.unwrap_or(0) {
        made.push((PEDIA_GOVERNMENT, i, governments_at.map(|a| (a + 0x1E8 * i, 0x2C))));
    }
    let civs = count(cx, "scenario_civilization_count");
    for i in 1..civs.unwrap_or(0) {
        made.push((0xC, i, None));
    }
    let mut entries = Vec::with_capacity(made.len());
    for (place, (kind, record, named)) in made.iter().enumerate() {
        let mut e = Sparse::new(0x134);
        let text = match named {
            Some((rec, at)) => name(cx, rec + at),
            None => None,
        };
        e.put(4, &ljust(&text.unwrap_or_else(|| format!("Entry{place}").into_bytes()), 0x40));
        e.put(0x108, &words(&[place as i64, *kind, *record, 0, -1, 0, -1, 0, 0]));
        if let Some((rec, _)) = named {
            e.put(0x12C, &d(*rec));
        }
        entries.push((civ3_gen_units::place_sparse(cx, &e)?, *kind, *record));
    }
    let table = place_bytes(cx, &words(&entries.iter().map(|e| e.0).collect::<Vec<_>>()))?;
    cx.st.write(pedia + 0x9070, &d(entries.len() as i64));
    cx.st.write(pedia + 0x9178, &d(table));
    // The tables: each its kind, its length, and the kinds of the entries it holds; the concepts' (kind 0) none.
    cx.st.write(pedia + 0x3618, &d(0));
    let buildings_kinds = [PEDIA_IMPROVEMENT, PEDIA_GREAT_WONDER, PEDIA_SMALL_WONDER];
    let tables: [(i64, Option<i64>, &[i64]); 13] = [
        (1, goods, &[1]),
        (2, goods, &[2]),
        (3, goods, &[3]),
        (PEDIA_GOVERNMENT, governments, &[PEDIA_GOVERNMENT]),
        (PEDIA_IMPROVEMENT, buildings, &buildings_kinds),
        (PEDIA_TECH, techs, &[PEDIA_TECH]),
        (7, jobs.map(|n| n + 1), &[7]),
        (8, terrains.map(|n| n + 3), &[8]),
        (PEDIA_UNIT, types, &[PEDIA_UNIT]),
        (PEDIA_GREAT_WONDER, buildings, &buildings_kinds),
        (PEDIA_SMALL_WONDER, buildings, &buildings_kinds),
        (0xC, civs, &[0xC]),
        (0xD, Some(17), &[0xD, 0xE, 0xF]),
    ];
    for (kind, n, holds) in tables {
        let Some(n) = n else { continue };
        let mut slots = vec![-1; n as usize];
        for (place, (_, k, record)) in entries.iter().enumerate() {
            if holds.contains(k) && (0..n).contains(record) {
                slots[*record as usize] = place as i64;
            }
        }
        if kind == PEDIA_UNIT {
            for (i, other) in &others {
                slots[*i as usize] = slots[*other as usize];
            }
        }
        // The read allocates a table of none only for the worker jobs', the terrains' and the sections'. Each a
        // block of the heap, after which the heap holds what it holds: any bytes, which a link of the count
        // reads (a person's future techs as the goal reached, player_research.cpp's choice).
        let at = if n > 0 {
            let mut bytes = words(&slots);
            bytes.extend(cx.rng.randbytes(8));
            place_bytes(cx, &bytes)?
        } else {
            0
        };
        cx.st.write(pedia + 0x3618 + 4 * kind, &d(at));
    }
    let made = Pedia { entries };
    cx.ctx.set(made.clone());
    Ok(made)
}

/// The entries of the Civilopedia (`civilopedia`), each its vtable of `slots`, which the screens that draw them
/// call.
pub fn entry_slots(cx: &mut Cx, slots: Slots) -> R<()> {
    let vtable = table(cx, slots)?;
    for (e, _, _) in civilopedia(cx)?.entries {
        cx.st.write(e, &d(vtable));
    }
    Ok(())
}

/// The scenario's arrays of records whose counts its load sets with them (biq/section_readers.h), each with
/// its record's size.
const SCENARIO_ARRAYS: [(&str, &str, i64); 14] = [
    ("scenario_buildings", "scenario_building_count", 0x110),
    ("scenario_citizens", "scenario_citizen_count", 0x80),
    ("scenario_civilizations", "scenario_civilization_count", 0x974),
    ("scenario_cultures", "scenario_culture_count", 0x5C),
    ("scenario_difficulties", "scenario_difficulty_count", 0x7C),
    ("scenario_eras", "scenario_era_count", 0x10C),
    ("scenario_goods", "scenario_good_count", 0x5C),
    ("scenario_governments", "scenario_government_count", 0x1E8),
    ("scenario_leaders", "scenario_leader_count", 0x6C),
    ("scenario_spaceship_parts", "scenario_spaceship_part_count", 4),
    ("scenario_techs", "scenario_tech_count", 0x74),
    ("scenario_terrains", "scenario_terrain_count", 0xF0),
    ("scenario_unit_types", "scenario_unit_type_count", 0x138),
    ("scenario_worker_jobs", "scenario_worker_job_count", 0x74),
];

/// The count of each of the scenario's arrays that a world placed but gave no count, as the scenario's load
/// sets both: the records its placement holds. What reads the records by their count (the Civilopedia's
/// tables, `civilopedia`) finds them.
fn scenario_counts(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    for (array, count, size) in SCENARIO_ARRAYS {
        let (Some(&at), Some(&n)) = (cx.places.get(array), cx.places.get(count)) else { continue };
        if cx.st.contains_write(n) {
            continue;
        }
        let Some(records) = cx.st.read_word32(at).filter(|a| *a != 0) else { continue };
        if let Some(&(lo, hi)) = cx.lay.used().iter().find(|(lo, _)| *lo == records) {
            cx.st.write32(n, (hi - lo) / size);
        }
    }
    Ok(())
}

/// The Civilopedia (`civilopedia`) of a test whose copies read its links (marks::civilopedia::LINK_COPIES), but
/// their own tests', whose worlds give them one, where no world made it or one of its own: with a generator of its
/// own, so that the rest of the world stays as it was.
fn civilopedia_hook(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !LINK_COPIES.iter().any(|n| cx.guests.contains_key(&format!("copy:{n}")))
        || LINK_COPIES.contains(&cx.ctx.function.as_str())
        || cx.ctx.get::<Pedia>().is_some()
    {
        return Ok(());
    }
    let pedia = cx.places["civilopedia"];
    if [0x3618 + 4 * PEDIA_TECH, 0x9070, 0x9178].iter().any(|at| cx.st.contains_write(pedia + at)) {
        return Ok(());
    }
    let mut seed = Vec::new();
    seed.extend(cx.st.read_word32(cx.places["scenario_tech_count"]).unwrap_or(-1).to_le_bytes());
    let mut own = Random::from_bytes(&seed);
    std::mem::swap(cx.rng, &mut own);
    let made = civilopedia(cx).map(|_| ());
    std::mem::swap(cx.rng, &mut own);
    made
}

/// The production menu's items: links of the Civilopedia's entries of the improvements and unit types
/// (`civilopedia`), as city_production_menu adds them; its stub leaves the menu as the world has it.
fn production_menu(cx: &mut Cx, screen: i64) -> R<()> {
    // The menu opens at the click's place on the screen (window_to_screen): the main screen is the game's top
    // window over the whole screen, at 0 and scrolled by none (0x1ac to 0x1c0), and without a parent (its flag
    // 0x20 clear).
    cx.st.write(screen + 0x9C, &d(0));
    for at in [0x1AC, 0x1B0, 0x1BC, 0x1C0] {
        cx.st.write(screen + at, &d(0));
    }
    let links = civilopedia(cx)?.of(&[PEDIA_IMPROVEMENT, PEDIA_GREAT_WONDER, PEDIA_SMALL_WONDER, PEDIA_UNIT]);
    let n = if links.is_empty() { 0 } else { cx.rng.choice(&[0, 1, 5, 23, 30]) };
    right_click_menu(cx, n)?;
    let menu = cx.places["right_click_menu"];
    for k in 0..n {
        let id = cx.rng.choice(&links);
        cx.st.write(menu + MENU_ITEMS + MENU_ITEM_SIZE * k + 8, &d(id));
    }
    Ok(())
}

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
    // The menu empty, as its clear leaves it, for the stubs to add to; but for the production menu, whose
    // items city_production_menu's stub leaves as they are: some, more than the 22 a page shows now and then.
    // A disorder's report counts the city's unhappy citizens: the world's cities each with their citizens' list
    // (city.h's citizens, at 0xdc), as a city has one.
    if cx.ctx.function == "main_screen_disorder_report" {
        let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
        for city in cities {
            let list = civ3_gen_cities::city_turn::citizens(cx, 8, city)?;
            cx.st.write(city + 0xDC, &list);
            // Its unhappy faces by cause (0xcc, 9 of them), as the happiness's recompute leaves them: war
            // weariness's and aggression's (0xce, 0xcf) the report weighs.
            let faces: Vec<u8> = (0..9).map(|_| cx.rng.choice(&[0, 0, 0, 1, 2, 4]) as u8).collect();
            cx.st.write(city + 0xCC, &faces);
        }
    }
    if cx.ctx.function == "main_screen_production_menu" {
        production_menu(cx, a)?;
    } else {
        right_click_menu(cx, 0)?;
    }
    // The units' own names (unit.h, 0x74), which the menu sorts them by: empty, as their init leaves
    // them, or one the player gave.
    let mem = snapshot(cx);
    let mut members = vec![q.unit];
    members.extend_from_slice(&q.stack);
    members.extend_from_slice(&q.near);
    members.sort_unstable();
    members.dedup();
    for u in members {
        if mem.read(cx.st, u + 0x74, 1).is_none() {
            let name: &[u8] = cx.rng.choice(&[b"\0".as_slice(), b"\0".as_slice(), b"Explorer\0".as_slice()]);
            cx.st.write(u + 0x74, name);
        }
    }
    whole_cities(cx)?;
    Ok(a)
}

/// The world's cities are records of the few fields the units' queries read
/// (player_queries::CITY_SIZE); the menus of a city's tile and the founding of a city read more: each city
/// whole, its owner kept, with its name. Their names.
fn whole_cities(cx: &mut Cx) -> R<Vec<(i64, Vec<u8>)>> {
    let mem = snapshot(cx);
    let mut names = Vec::new();
    // The menu of a city's tile reads its rally point too (city.h, 0x1d8 and 0x1dc), which it offers to
    // clear: -1, as a new city has and an improvement's order leaves, or a tile of the map.
    let Some(lst) = cx.places.get("city_list").copied() else { return Ok(names) };
    let (Some(slots), Some(last)) = (mem.read(cx.st, lst + pq::CITY_LIST_SLOTS, 4), mem.read(cx.st, lst + pq::CITY_LIST_LAST, 4)) else { return Ok(names) };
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
        let named = format!("City {k}").into_bytes();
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
        names.push((c, named));
    }
    Ok(names)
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
    // Its advisors', menu's, map's and civilopedia's buttons and the navigator's; and its screens' and the one at
    // 0xff44 where it opens or closes them.
    let buttons = if ["main_gui_open_buttons", "main_gui_close", "main_gui_make_navigator_buttons", "main_gui_start"].contains(&cx.ctx.function.as_str()) {
        19
    } else {
        12
    };
    for k in 0..buttons {
        button_at(cx, a + 0x845C + 0x6D4 * k)?;
    }
    for k in 0..42 {
        let b = a + GUI_COMMANDS + COMMAND_BUTTON_SIZE * k;
        button_at(cx, b)?;
        // A command it shows for the unit: the tooltips' world has no upgrade, as a unit that cannot upgrade
        // has no upgrade's button (main_gui_set_up_command_buttons offers what it can perform).
        let mut command = cx.rng.choice(&unit_commands::COMMANDS[..]);
        while cx.ctx.function == "main_gui_command_tooltip" && command == 0x10000100 {
            command = cx.rng.choice(&unit_commands::COMMANDS[..]);
        }
        let text = cx.rng.randrange_to(65);
        cx.st.write(b + 0x6D4, &words(&[command, text]));
    }
    for k in 0..29 {
        cx.st.write(a + GUI_LABELS + 0x104 * k, format!("Label {k}\0").as_bytes());
    }
    for k in 0..65 {
        cx.st.write(a + GUI_TEXTS + 0x104 * k, format!("Command {k}\0").as_bytes());
    }
    if matches!(cx.ctx.function.as_str(), "main_gui_left_up" | "main_gui_left_down" | "main_gui_right_up" | "main_gui_drop_hand_cursor") {
        // Its boxes on the screen, which its mouse's slots test the pointer against: the status panel's (0x13fe8),
        // the map's (0x13ff8), the panel's three (0x14008, by its mode at 0x58c, 0 to 2) and its 0x14038's and
        // 0x14048's, each somewhere on the 1024 by 768 screen; and its cursor, the system's hand now and then.
        let mut boxes = Vec::new();
        for _ in 0..7 {
            let (l, t) = (cx.rng.randrange_to(900), cx.rng.randrange_to(700));
            boxes.extend([l, t, l + cx.rng.randrange(20, 400), t + cx.rng.randrange(20, 300)]);
        }
        cx.st.write(a + 0x13FE8, &words(&boxes));
        cx.st.write32(a + 0x58C, cx.rng.randrange_to(3));
        let image = if cx.rng.random() < 0.8 { 0 } else { cx.rng.getrandbits(32) };
        let c214 = if cx.rng.random() < 0.8 { 0 } else { 1 };
        let system = *cx.rng.choice_ref(&[0x7F89, 0x7F89, 0x7F00]);
        cx.st.write32(a + 0x208, image);
        cx.st.write32(a + 0x214, c214);
        cx.st.write32(a + 0x218, system);
    }
    if cx.ctx.function.starts_with("message_log_") {
        // The message log (main_screen.h's MainGui): its thirteen slots' texts, of a message or none, the next
        // slot (0 to 11), the places, on the world's map or off it (-1), newest first, the jump's next, 0 to 12
        // (it starts again past the twelfth), and its progress window shown or not.
        for k in 0..13 {
            let text: &[u8] = cx.rng.choice(&[&b"A city grows\0"[..], &b"A unit moves\0"[..], &b"\0"[..]]);
            cx.st.write(a + 0x590 + 0x100 * k, text);
        }
        cx.st.write32(a + 0x10630, cx.rng.randrange_to(12));
        let (w, h) = cx.ctx.world_map.as_ref().map_or((16, 16), |m| (m.width, m.height));
        for k in 0..12 {
            let (x, y) = if cx.rng.random() < 0.8 { (cx.rng.randrange_to(w), cx.rng.randrange_to(h)) } else { (-1, -1) };
            cx.st.write32(a + 0x1065C + 4 * k, x);
            cx.st.write32(a + 0x1068C + 4 * k, y);
        }
        cx.st.write32(a + 0x106BC, cx.rng.randrange_to(13));
        cx.st.write(a + 0x580, &[cx.rng.randrange_to(2) as u8]);
    }
    if cx.ctx.function == "main_gui_draw_passengers" {
        // The picture's unit (-1 for the selected unit's own, set again), the players' colour schemes and the
        // palettes by scheme, each its jgl palette at 4 or none, whose slot 0x10 gives the entries asked for
        // (as framed-unit's world has them).
        cx.st.write32(a + 0x10644, *cx.rng.choice_ref(&[-1, -1, 0, 3]));
        let get = table(cx, &[(0x10, "thiscall3")])?;
        let jgl_palette = place_bytes(cx, &d(get))?;
        let with = place_bytes(cx, &words(&[0, jgl_palette]))?;
        let without = place_bytes(cx, &words(&[0, 0]))?;
        let palettes: Vec<i64> = (0..32).map(|_| *cx.rng.choice_ref(&[with, with, with, without])).collect();
        cx.st.write(cx.places["player_palettes"], &words(&palettes));
        let players = cx.places["players"];
        for p in 0..32 {
            cx.st.write32(players + 0x20E4 * p + 0x10F8, cx.rng.randrange_to(31));
        }
    }
    if cx.ctx.function == "main_gui_draw_messages" {
        // Its panel's third box, open or not with its 16-point font or none; its surface's and the turn window's
        // jgl surfaces (their clear colours, its clip); the log: its thirteen slots' texts, the next slot, each
        // message's time (small, as the queue's times often are, near the clock's or not) and its sender (a
        // player) or colour (negative) or none; and the senders' palettes (each its jgl palette's entries, as
        // diplomacy-colours' world).
        let (bx, by) = (cx.rng.randrange_to(600), cx.rng.randrange_to(400));
        cx.st.write(a + 0x14028, &words(&[bx, by, bx + 0x130, by + cx.rng.choice(&[40, 120, 300])]));
        cx.st.write(a + 0x585, &[u8::from(cx.rng.random() < 0.85)]);
        let font = if cx.rng.random() < 0.9 { civ3_gen_controls::ui_parts::font(cx)? } else { 0 };
        cx.st.write32(a + 0x1061C, font);
        // Its surface's font, which it puts back after, a font or none.
        let own = if cx.rng.random() < 0.8 { civ3_gen_controls::ui_parts::font(cx)? } else { 0 };
        cx.st.write32(a + 0x274 + 0x5C, own);
        // Their jgl surfaces: the clear colour (0xc0), the clip copied out (0xc8) and the turn window's shading
        // of its backing with the main screen's (0x54, surface_fill_pattern's), which has one too.
        for at in [a + 0x278, cx.places["turn_window"] + 0x278, cx.places["main_screen"] + 0x278] {
            let jgl = if cx.rng.random() < 0.85 {
                let t = table(cx, &[(0x54, "thiscall4"), (0xC0, "surface_color_key"), (0xC8, "drawing_get_clip")])?;
                // Its clip, which slot 0xc8 copies out from where its third word points (drawing_get_clip).
                let clip = place_bytes(cx, &words(&[0, 0, 1024, 768]))?;
                place_bytes(cx, &words(&[t, 0, clip]))?
            } else {
                0
            };
            cx.st.write32(at, jgl);
        }
        for k in 0..13 {
            let text: &[u8] = cx.rng.choice(&[&b"A city grows\0"[..], &b"A unit moves a long way across the map\0"[..], &b"\0"[..]]);
            cx.st.write(a + 0x590 + 0x100 * k, text);
        }
        cx.st.write32(a + 0x10630, cx.rng.randrange_to(12));
        for k in 0..12 {
            let time = *cx.rng.choice_ref(&[0, 1, 5, 12, 0x5000, 0x7FFF_0000]);
            cx.st.write32(a + 0x106C0 + 4 * k, time);
            // A colour is message_log_add's white, RGB555's (civ3/ui/message_log.cpp).
            let from = if cx.rng.random() < 0.5 { cx.rng.randrange(1, 9) } else { *cx.rng.choice_ref(&[-1, 0x80007FFF_u32 as i32 as i64]) };
            cx.st.write32(a + 0x106F0 + 4 * k, from);
        }
        let slots = table(cx, &[(0x20, "palette_entry")])?;
        let mut palettes = Vec::with_capacity(32);
        for _ in 0..32 {
            let rgb: Vec<u8> = (0..3).map(|_| cx.rng.choice(&[0, 0x7F, 0xFF]) as u8).collect();
            let entry = place_bytes(cx, &rgb)?;
            let jgl_palette = place_bytes(cx, &words(&[slots, entry]))?;
            palettes.push(place_bytes(cx, &words(&[0, jgl_palette]))?);
        }
        cx.st.write(cx.places["player_palettes"], &words(&palettes));
        // The senders' colour schemes, and the leader's name player_leader_name's stub gives (HOF_LEADER):
        // short, or long past the 90 pixels the name is cut to.
        let players = cx.places["players"];
        for p in 0..9 {
            cx.st.write32(players + 0x20E4 * p + 0x10F8, cx.rng.randrange_to(31));
        }
        let name: &[u8] = *cx.rng.choice_ref(&[&b"Bob\0"[..], b"Abraham Lincoln of the United States\0"]);
        let leader = place_bytes(cx, name)?;
        cx.st.write32(civ3_gen_stubs::marks::hall_of_fame::HOF_LEADER, leader);
    }
    if cx.ctx.function == "main_gui_draw_players_panel" {
        // The players' panel's box on the 1024 by 768 screen, its rows' boxes and its clock's as its lay-out places them
        // (main_gui_lay_out_players_panel); open or not yet, its rows shown or not, its toggle under the pointer
        // or not; a notice shown or not with one of the six advisors (or none, 6) and a mood; its surface's and
        // the main screen's jgl surfaces (the clear colour, the copy of a rectangle) or none.
        let (bx, by) = (cx.rng.randrange_to(600), cx.rng.randrange(0x40, 500));
        cx.st.write(a + 0x14038, &words(&[bx, by, bx + 0x1C8, by + 0x108]));
        for k in 0..8 {
            let row = by + 0x15 + 0x1C * k;
            cx.st.write(a + 0x14058 + 0x10 * k, &words(&[bx + 0xD, row - 0x11, bx + 0x26, row]));
        }
        cx.st.write(a + 0x13F28, &words(&[bx + 0x194, by + 3, bx + 0x1C4, by + 0x15]));
        cx.st.write(a + 0x585, &[u8::from(cx.rng.random() < 0.85)]);
        cx.st.write(a + 0x586, &[u8::from(cx.rng.random() < 0.5)]);
        cx.st.write(a + 0x582, &[u8::from(cx.rng.random() < 0.5)]);
        cx.st.write(a + 0x581, &[u8::from(cx.rng.random() < 0.3)]);
        cx.st.write(a + 0x578, &words(&[cx.rng.randrange_to(4), cx.rng.randrange_to(7)]));
        for at in [a + 0x278, cx.places["main_screen"] + 0x278] {
            let jgl = if cx.rng.random() < 0.85 {
                let t = table(cx, &[(0x40, "thiscall3"), (0xC0, "surface_color_key")])?;
                place_bytes(cx, &d(t))?
            } else {
                0
            };
            cx.st.write32(at, jgl);
        }
        // The screen player, one of 1 to 8; the game's players 1 to 8 (their indexes their ids, as a game's setup
        // gives them), those in the game (the barbarians, the screen player and a few others) and the people
        // among them; their scores and eras.
        let sp = cx.rng.randrange(1, 9);
        cx.st.write32(cx.places["screen_player"], sp);
        let players = cx.places["players"];
        let mut bits = 1 | 1 << sp;
        let mut human = 1 << sp;
        for k in 1..9 {
            cx.st.write32(players + 0x20E4 * k + 0x1C, k);
            let score = cx.rng.randrange_to(4000) as f32 + *cx.rng.choice_ref(&[0.0f32, 0.5, 0.75]);
            cx.st.write(players + 0x20E4 * k + 0x4C, &score.to_le_bytes());
            if cx.rng.random() < 0.5 {
                bits |= 1 << k;
                if cx.rng.random() < 0.4 {
                    human |= 1 << k;
                }
            }
        }
        for k in 1..9 {
            cx.st.write32(players + 0x20E4 * k + 0xF4, cx.rng.randrange_to(4));
        }
        let game = cx.places["game"];
        cx.st.write(game + 0x64, &words(&[human, bits]));
        // The network game's state: whose turn it is, the players' turns ended, its wait, the marks, a
        // diplomacy waiting; its object's turn progress (none in a span of none), clock (running or not) and
        // the players it shows dropped.
        let other = cx.rng.randrange(1, 9);
        cx.st.write32(cx.places["mp_turn_player"], *cx.rng.choice_ref(&[sp, sp, other]));
        let done: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.4)).collect();
        cx.st.write(cx.places["mp_turn_done"], &done);
        let marks: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.3)).collect();
        cx.st.write(cx.places["mp_player_marks"], &marks);
        cx.st.write(cx.places["mp_waiting"], &[u8::from(cx.rng.random() < 0.3)]);
        cx.st.write(cx.places["mp_paused"], &[u8::from(cx.rng.random() < 0.2)]);
        let mp = cx.places["mp_object"];
        let from = cx.rng.randrange_to(1000);
        let to = from + *cx.rng.choice_ref(&[0, 1, 30, 1000]);
        let now = from + cx.rng.randrange_to(to - from + 1);
        cx.st.write32(mp + 0x20, now);
        cx.st.write32(mp + 0x24, *cx.rng.choice_ref(&[0, 5000, 61000, 3_725_000, 40_000_000]));
        cx.st.write(mp + 0x30, &words(&[from, to]));
        cx.st.write(mp + 0x39, &[u8::from(cx.rng.random() < 0.5)]);
        let dropped: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.2)).collect();
        cx.st.write(mp + 0x424, &dropped);
        cx.st.write32(mp + 0x2078, *cx.rng.choice_ref(&[0, 0, 1000]));
        // Its pictures of the panel (images 240 to 251) and the bar's divider as its art's load leaves them,
        // each its jgl sprite, whose masked drawing (slot 0x58) is a callback, or none; its texts' widths 8 pixels
        // a letter (MEASURED_MARK), and the leader's name player_leader_name's stub gives (HOF_LEADER), short or
        // long past what the row has room for.
        for at in (0..12).map(|k| a + 0x14130 + 0x2C * (240 + k)).chain([a + 0x14104]) {
            let jgl = if cx.rng.random() < 0.8 {
                let t = table(cx, &[(0x58, "thiscall5")])?;
                place_bytes(cx, &d(t))?
            } else {
                0
            };
            cx.st.write32(at + 4, jgl);
        }
        cx.st.write32(MEASURED_MARK, MEASURED_MAGIC);
        let name: &[u8] = *cx.rng.choice_ref(&[&b"Bob\0"[..], b"Abraham Lincoln of the United States\0"]);
        let leader = place_bytes(cx, name)?;
        cx.st.write32(civ3_gen_stubs::marks::hall_of_fame::HOF_LEADER, leader);
    }
    if cx.ctx.function == "main_gui_draw_unit_box" {
        // The status panel's box and the map's somewhere on the 1024 by 768 screen; open or not yet; the unit its
        // picture is of, the selected one's own (-1) or its id as the picture drew it (main_gui_draw_unit_picture);
        // the end of the turn's prompts so far and its picture; its fonts of 12 points (font_12, and fonts_12's
        // first and third, as main_gui_start makes them); and its surface's jgl surface, whose clear colour
        // (slot 0xc0) clears the boxes, or none. Its texts' widths are 8 pixels a letter (MEASURED_MARK).
        let (sx, sy) = (cx.rng.randrange_to(700), cx.rng.randrange(20, 600));
        cx.st.write(a + 0x13FE8, &words(&[sx, sy, sx + 0x13A, sy + 0x8C]));
        let (mx, my) = (cx.rng.randrange_to(800), cx.rng.randrange(0x40, 600));
        cx.st.write(a + 0x13FF8, &words(&[mx, my, mx + 0xE6, my + 0xA4]));
        let open = cx.rng.random() < 0.85;
        cx.st.write(a + 0x585, &[u8::from(open)]);
        let unit = cx.ctx.get::<Query>().map_or(0, |q| q.unit);
        // The unit's id where the unit list holds it (its slot's object, 0x1c into the unit).
        let list = cx.places["unit_list"];
        let held = |cx: &mut Cx, id: i64| {
            let slots = read32(cx.st, list + 4);
            id >= 0 && id <= read32(cx.st, list + 0x10) && slots != 0 && read32(cx.st, slots + 8 * id + 4) == unit + 0x1C
        };
        let own = if unit != 0 { read32(cx.st, unit + 0x20) } else { -1 };
        // Never one the list no longer holds: the box reads such a unit through null (0x00554a37).
        let id = if unit != 0 && held(cx, own) && cx.rng.random() < 0.5 { own } else { -1 };
        cx.st.write32(a + 0x10644, id);
        // In a network game whose turn it is, the players' turns ended and whether it waits; and the selected
        // unit's blink.
        let sp = read32(cx.st, cx.places["screen_player"]);
        cx.st.write32(cx.places["mp_turn_player"], *cx.rng.choice_ref(&[sp, sp, 3]));
        let done: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.4)).collect();
        cx.st.write(cx.places["mp_turn_done"], &done);
        cx.st.write(cx.places["mp_waiting"], &[u8::from(cx.rng.random() < 0.3)]);
        cx.st.write32(cx.places["main_screen"] + 0x4EC8, cx.rng.randrange_to(2));
        cx.st.write32(a + 0x10634, *cx.rng.choice_ref(&[0, 1, 2, 3, 7]));
        cx.st.write32(a + 0x10654, cx.rng.randrange_to(3));
        for at in [0x10618, 0x10620, 0x10628] {
            let font = civ3_gen_controls::ui_parts::font(cx)?;
            cx.st.write32(a + at, font);
        }
        let jgl = if cx.rng.random() < 0.85 {
            let t = table(cx, &[(0xC0, "surface_color_key")])?;
            place_bytes(cx, &d(t))?
        } else {
            0
        };
        cx.st.write32(a + 0x278, jgl);
        cx.st.write32(MEASURED_MARK, MEASURED_MAGIC);
    }
    if cx.ctx.function == "main_gui_start" {
        // Its map's and players' panel's boxes, as its boxes' layout (main_gui_place_boxes, stubbed) places
        // them on the screen, and whether it was open already.
        let Screen(w, h) = screen(cx);
        let (mx, my) = (cx.rng.randrange_to(w - 0xE6), cx.rng.randrange_to(h - 0xA4));
        cx.st.write(a + 0x13FF8, &words(&[mx, my, mx + 0xE6, my + 0xA4]));
        let (px, py) = (cx.rng.randrange_to(w - 0x1D0), cx.rng.randrange_to(h - 0x100));
        cx.st.write(a + 0x14038, &words(&[px, py, px + 0x1D0, py + 0x100]));
        cx.st.write(a + 0x585, &[cx.rng.randrange_to(2) as u8]);
    }
    if cx.ctx.function == "main_gui_mouse_move" {
        // The navigator's box (the map click's drag while it holds, its 0x587), the end of the turn's box hovered
        // or not as it was last, its toggle and mark hovered or not, and its cursor, the system's hand now and
        // then (as main_gui_drop_hand_cursor's world).
        cx.st.write(a + 0x13F38, &words(&[400, 300, 600, 450]));
        cx.st.write(a + 0x587, &[cx.rng.randrange_to(2) as u8]);
        cx.st.write(a + 0x581, &[cx.rng.randrange_to(2) as u8]);
        cx.st.write(a + 0x588, &[cx.rng.randrange_to(2) as u8]);
        cx.st.write32(a + 0x1064C, cx.rng.randrange_to(2));
        let image = if cx.rng.random() < 0.8 { 0 } else { cx.rng.getrandbits(32) };
        cx.st.write32(a + 0x208, image);
        cx.st.write32(a + 0x214, if cx.rng.random() < 0.8 { 0 } else { 1 });
        cx.st.write32(a + 0x218, *cx.rng.choice_ref(&[0x7F89, 0x7F89, 0x7F00]));
        // The players in the game, for the rows' marks.
        let game = cx.places["game"];
        cx.st.write32(game + 0x68, cx.rng.getrandbits(32) | 1);
        let players = cx.places["players"];
        for k in 0..32 {
            cx.st.write32(players + 0x20E4 * k + 0x1C, k);
        }
    }
    if ["main_gui_click_players_panel", "main_gui_lay_out_players_panel", "main_gui_mouse_move"].contains(&cx.ctx.function.as_str()) {
        // The players' panel's corner, and its boxes as its layout makes them (main_gui_lay_out_players_panel);
        // its rows shown or not; the notice shown or not, its advisor (6 for none) and mood (0 to 3, the
        // advisors' pictures' per era), the notice window or none, and its action: none or a function of one
        // argument (main_gui_show_notice's callers'), which the notice window's showing is passed to.
        let Screen(w, h) = screen(cx);
        let (x, y) = (cx.rng.randrange_to(w - 0x1D0), cx.rng.randrange_to(h - 0x100));
        cx.ctx.set(PlayersBox(x, y));
        cx.st.write(a + 0x14038, &words(&[x, y, x + 0x1d0, y + 0x100]));
        cx.st.write(a + 0x13F28, &words(&[x + 0x194, y + 3, x + 0x1C4, y + 0x15]));
        cx.st.write(a + 0x13F18, &words(&[x + 0x124, y + 7, x + 0x14C, y + 0x25]));
        for k in 0..8 {
            let row = y + 0x15 + 0x1C * k;
            cx.st.write(a + 0x13F68 + 0x10 * k, &words(&[x + 0x102, row - 0x10, x + 0x114, row + 1]));
            cx.st.write(a + 0x14058 + 0x10 * k, &words(&[x + 0xD, row - 0x11, x + 0x26, row]));
        }
        cx.st.write(a + 0x582, &[cx.rng.randrange_to(2) as u8]);
        cx.st.write(a + 0x586, &[u8::from(cx.rng.random() < 0.5)]);
        cx.st.write32(a + 0x578, cx.rng.randrange_to(4));
        cx.st.write32(a + 0x57C, *cx.rng.choice_ref(&[0, 2, 5, 6]));
        let notice = if cx.rng.random() < 0.7 { place(cx, 0x2134)? } else { 0 };
        cx.st.write32(a + 0x574, notice);
        let action = if cx.rng.random() < 0.6 { entry(cx, "cdecl1") } else { 0 };
        cx.st.write32(a + 0x16CE0, action);
        // The players' marks, each set or not.
        let marks: Vec<u8> = (0..9).map(|_| cx.rng.randrange_to(2) as u8).collect();
        cx.st.write(cx.places["mp_player_marks"], &marks);
        // The players' eras (the screen player's picks the advisors' pictures) and the pictures' heights, as
        // the advisors' art cuts them.
        let players = cx.places["players"];
        for p in 1..9 {
            cx.st.write32(players + 0x20E4 * p + 0xF4, cx.rng.randrange_to(4));
        }
        for k in 0..0x60 {
            cx.st.write32(cx.places["advisor_sprites"] + 0x2C * k + 0x1C, cx.rng.randrange(100, 400));
        }
    }
    if cx.ctx.function == "main_gui_click_map" {
        // Its navigator's box on the screen and its view laid out in it (map_view_lay_out, 0x005780e0): the
        // box's size, the map's width over its height, whole, and the part the map's shape fills (its height
        // divided by that where it is above 1, its width by the height over the width where it is 0), its width
        // made even.
        let (bw, bh) = (cx.rng.randrange(20, 240), cx.rng.randrange(20, 180));
        let (l, t) = (cx.rng.randrange_to(1024 - bw), cx.rng.randrange_to(768 - bh));
        cx.st.write(a + 0x13F38, &words(&[l, t, l + bw, t + bh]));
        let aspect = *cx.rng.choice_ref(&[0, 1, 1, 2, 3]);
        let (mut w, mut h) = (bw, bh);
        if aspect > 1 {
            h /= aspect;
        } else if aspect < 1 {
            w /= cx.rng.randrange(2, 4);
        }
        w += w & 1;
        let view = a + 0x10720;
        cx.st.write(view + 0x84C, &words(&[aspect, bw, bh]));
        cx.st.write(view + 0xB10, &words(&[w, h]));
    }
    if cx.ctx.function == "main_gui_close" {
        // The turn window's surface's jgl surface, whose slot 0xc0 gives the colour it clears its box with, or
        // none.
        let jgl = if cx.rng.random() < 0.8 {
            let t = table(cx, &[(0xC0, "surface_color_key")])?;
            place_bytes(cx, &d(t))?
        } else {
            0
        };
        cx.st.write32(cx.places["turn_window"] + 0x278, jgl);
    }
    if cx.ctx.function == "main_gui_draw_navigator" {
        // Its navigator's view laid out (as main_gui_click_map's world) and the jgl surface of its own surface,
        // whose slot 0xc0 gives the colour it clears with, or none.
        let aspect = *cx.rng.choice_ref(&[0, 1, 1, 2, 3]);
        let (bw, bh) = (cx.rng.randrange(20, 240), cx.rng.randrange(20, 180));
        let (mut w, mut h) = (bw, bh);
        if aspect > 1 {
            h /= aspect;
        } else if aspect < 1 {
            w /= cx.rng.randrange(2, 4);
        }
        w += w & 1;
        cx.st.write(a + 0x10720 + 0x84C, &words(&[aspect, bw, bh]));
        cx.st.write(a + 0x10720 + 0xB10, &words(&[w, h]));
        let jgl = if cx.rng.random() < 0.8 {
            let t = table(cx, &[(0xC0, "surface_color_key")])?;
            place_bytes(cx, &d(t))?
        } else {
            0
        };
        cx.st.write32(a + 0x278, jgl);
        let (l, t) = (cx.rng.randrange_to(800), cx.rng.randrange_to(600));
        cx.st.write(a + 0x13FF8, &words(&[l, t, l + bw + 0x34, t + bh + 0x17]));
    }
    if cx.ctx.function == "main_gui_paint" {
        // The selected unit's id as it last painted, the world's unit's or another's (none, -1, among them),
        // the picture's unit, its map's box (the navigator's corner) and what clear_panel reads (below).
        let id = *cx.rng.choice_ref(&[-1, 0, 3, 7]);
        cx.st.write32(a + 0x1063C, id);
        cx.st.write32(a + 0x10644, *cx.rng.choice_ref(&[-1, 2]));
        let (l, t) = (cx.rng.randrange_to(800), cx.rng.randrange_to(600));
        cx.st.write(a + 0x13FF8, &words(&[l, t, l + 200, t + 150]));
    }
    if ["main_gui_clear_panel", "main_gui_paint", "main_gui_start"].contains(&cx.ctx.function.as_str()) {
        // Its panel's mode (0 to 2, its boxes at 0x14008 by it) and its surface's jgl surface, whose slot 0xc0
        // gives the colour it clears with, or none.
        cx.st.write32(a + 0x58C, cx.rng.randrange_to(3));
        let jgl = if cx.rng.random() < 0.8 {
            let t = table(cx, &[(0xC0, "surface_color_key")])?;
            place_bytes(cx, &d(t))?
        } else {
            0
        };
        cx.st.write32(a + 0x278, jgl);
    }
    if cx.ctx.function == "main_gui_open_buttons" {
        // What its buttons open by: the players in the game (a bit each, the barbarians' 0 among them) and their
        // own indexes; the screen's player's contacts and wars (both mutual), embassies and spies with the others; the
        // scenario's techs (the install's TECH records, their flags kept) and who knows each (game.h's
        // per_tech_1); its palace's levels built and to build (at most 32 together, palace.h); the turn; and the
        // buildings (the install's BLDG records), of which the spaceship's parts, the rules' count of them
        // (none in a scenario without one).
        let sp = cx.rng.randrange(1, 32);
        cx.st.write32(cx.places["screen_player"], sp);
        let game = cx.places["game"];
        let bits = cx.rng.getrandbits(32) | 1 | (1 << sp);
        cx.st.write32(game + 0x68, bits);
        cx.st.write32(game + 0x54, cx.rng.choice(&[0, 5, 9, 10, 11, 200]));
        let players = cx.places["players"];
        for k in 0..32 {
            cx.st.write32(players + 0x20E4 * k + 0x1C, k);
            let met = if k != sp && cx.rng.random() < 0.3 { 1 } else { 0 };
            cx.st.write32(players + 0x20E4 * sp + 0xEB0 + 4 * k, met);
            cx.st.write32(players + 0x20E4 * k + 0xEB0 + 4 * sp, met);
            let mine = players + 0x20E4 * sp;
            // War is mutual too.
            let war = [u8::from(k != sp && cx.rng.random() < 0.2)];
            cx.st.write(mine + 0xD30 + k, &war);
            cx.st.write(players + 0x20E4 * k + 0xD30 + sp, &war);
            cx.st.write(mine + 0xD50 + k, &[u8::from(cx.rng.random() < 0.2)]);
            cx.st.write(mine + 0xD70 + k, &[u8::from(cx.rng.random() < 0.1)]);
        }
        let techs: Vec<Vec<u8>> = real_biq::first_file_records("TECH").iter().map(|b| real_biq::memory("TECH", b)).collect();
        let at = place_bytes(cx, &techs.concat())?;
        cx.st.write32(cx.places["scenario_techs"], at);
        cx.st.write32(cx.places["scenario_tech_count"], techs.len() as i64);
        let share = *cx.rng.choice_ref(&[0.0, 0.1, 0.5, 0.9]);
        let known: Vec<i64> = (0..techs.len()).map(|_| if cx.rng.random() < share { 1 << sp } else { 0 }).collect();
        let known = place_bytes(cx, &words(&known))?;
        cx.st.write32(game + 0x4F4, known);
        let built = *cx.rng.choice_ref(&[0, 0, 1, 5]);
        let to_build = *cx.rng.choice_ref(&[0, 0, 1, 2]);
        cx.st.write32(cx.places["palaces"] + 0xB0 * sp + 0xA4, built);
        cx.st.write32(cx.places["palaces"] + 0xB0 * sp + 0xAC, to_build);
        cx.st.write(cx.places["game_setup_unknown_1a72"], &[u8::from(cx.rng.random() < 0.3)]);
        let spaceship = cx.rng.random() < 0.8;
        let mut buildings: Vec<Vec<u8>> = real_biq::first_file_records("BLDG").iter().map(|b| real_biq::memory("BLDG", b)).collect();
        let mut parts = 0;
        for b in buildings.iter_mut() {
            if !spaceship {
                b[0xD8..0xDC].copy_from_slice(&d(-1));
            }
            if i32::from_le_bytes(b[0xD8..0xDC].try_into().unwrap()) != -1 {
                parts += 1;
            }
        }
        let at = place_bytes(cx, &buildings.concat())?;
        cx.st.write32(cx.places["scenario_buildings"], at);
        cx.st.write32(cx.places["scenario_building_count"], buildings.len() as i64);
        cx.st.write32(cx.places["scenario_spaceship_part_count"], parts);
    }
    if cx.ctx.function == "main_gui_draw_unit_picture" {
        // Its 12-point font, which main_gui_start gets before the panel is drawn.
        let font = civ3_gen_controls::ui_parts::font(cx)?;
        cx.st.write32(a + 0x10618, font);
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
    cx.ctx.set(GuiAt(a));
    Ok(a)
}

/// A click's x (axis 0) or y about the status panel: its edges and its boxes' (the turn's end at its
/// left, 0x2f by 0x1c, from its middle; the units' picture 0x1b in), inside, outside, or anywhere.
fn gui_point(cx: &mut Cx, axis: usize, edge: Option<usize>) -> i64 {
    let [left, top, right, bottom] = cx.ctx.get::<Gui>().expect("a gui-x or gui-y needs a main-gui before it").0;
    if cx.ctx.function == "main_gui_click_status_panel" && cx.rng.random() < 0.5 {
        // Click the unit picture as well as the panel's unrelated boxes: inside the icons' band, as the icons are
        // 32 pixels high (gui-icons).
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
    let v = match e {
        0 => cx.rng.choice(&edges) + cx.rng.choice(&[-1, 0, 0, 1]),
        1 => cx.rng.randrange(lo, hi + 1),
        2 => lo - cx.rng.randrange(1, 50),
        3 => hi + cx.rng.randrange(1, 50),
        _ => cx.rng.randrange_to(GUI_SCREEN[axis]),
    };
    // A click is on the screen (1024 by 768, as GUI_STATUS's).
    v.max(0).min(GUI_SCREEN[axis] - 1)
}

/// Put a listed city on an on-map lookup's tile, as founding does.
/// The main screen's city of its city modes (main_screen.h's mode_city) one the city list holds after the worlds, as a
/// game's is, where a world gave none or chose it of its query's cities, of which a later world's list may hold fewer (unit_move's
/// found), and a network game's action looks it up unchecked (main_screen_perform_action, 0x004e738c).
fn mode_city(p: &mut Phase) -> Result<(), GenError> {
    let Some(j) = p.args.iter().position(|(_, k)| k.base == "main-screen-keys") else { return Ok(()) };
    let screen = p.vals[j].int();
    let cx = &mut *p.cx;
    let list = cx.places["city_list"];
    let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return Ok(()) };
    let room = civ3_gen_units::finds::slot_room(cx, slots);
    let ids: Vec<i64> = (0..=(last as i32 as i64).min(room - 1)).filter(|i| cx.st.read_word32(slots + 8 * i + 4).is_some_and(|v| v != 0)).collect();
    let at = screen + 0x4EAC;
    let city = cx.st.read_word32(at).map(|v| v as i32 as i64);
    if !ids.is_empty() && city.is_none_or(|c| !ids.contains(&c)) {
        let k = city.map_or(0, |c| c.unsigned_abs() as usize) % ids.len();
        cx.st.write(at, &d(ids[k]));
    }
    Ok(())
}

/// With no city, the screen is in neither rally point's mode (20, 21), which only a city's menu enters, of the city
/// (main_screen.cpp's city commands 14 and 15): a click on a tile carries out another of the test's modes. Before the
/// arguments are written (the slot of jgl, the last of the worlds').
fn mode_without_city(p: &mut Phase) -> Result<(), GenError> {
    if p.name != "main_screen_perform_action" {
        return Ok(());
    }
    let Some(Val::Int(mode)) = p.vals.get(1).cloned() else { return Ok(()) };
    if mode != 20 && mode != 21 {
        return Ok(());
    }
    let cx = &mut *p.cx;
    let list = cx.places["city_list"];
    let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return Ok(()) };
    let room = civ3_gen_units::finds::slot_room(cx, slots);
    let any = (0..=(last as i32 as i64).min(room - 1)).any(|i| cx.st.read_word32(slots + 8 * i + 4).is_some_and(|v| v != 0));
    if !any {
        p.vals[1] = Val::Int(1 + p.index.rem_euclid(19));
    }
    Ok(())
}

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
        "dawn-civilizations" => {
            // The scenario's civilizations (RACE records, 0x974 bytes), as far as the Dawn of Man's popup
            // asks them: each its vtable's trait test (0), adjective and noun (8, 0x18: the record itself,
            // whose first bytes are then the text) and free techs (0x1c), for any of the 32 players' races.
            const SIZE: i64 = 0x974;
            const COUNT: i64 = 32;
            let vtable = table(cx, &[(0x0, "civ_has_trait"), (0x8, "getter"), (0x18, "getter"), (0x1C, "civ_free_tech")])?;
            let first = place(cx, SIZE * COUNT)?;
            for k in 0..COUNT {
                cx.st.write(first + k * SIZE, &words(&[vtable, 0]));
            }
            int(first)
        }
        "popup-form-mark" => {
            // For a global's place: the game's popup that get_popup_form's stub gives (POPUP_FORM), with
            // its text slot (0x170) and its showing's (0x184).
            popup_form(cx)?;
            // Its title none, as its script's read leaves it before the title is set: the popup's reset
            // at each read without the kept flag (0x80) frees it (0x0060ffe6).
            if let Some(form) = cx.st.read_word32(POPUP_FORM) {
                cx.st.write32(form + 0x5C8, 0);
            }
            // The static form's own first dword, its vtable as its constructor gives it
            // (construct_game_popup: popup_vtable).
            int(cx.places["popup_vtable"])
        }
        "ui-font" => int(font(cx)?),
        "name-list" => int(name_list(cx, edge)?),
        // The base's virtual base's place in a list (name_list_base_destruct's `this`).
        "name-list-at-base" => int(name_list(cx, edge)? + 0x1C),
        // A complete base (name_list_base_construct's, 0x24 bytes), its virtual base an arena
        // object at 0x1c of the arena it was made in, given at that place.
        "name-list-base-alone" => {
            let a = name_list(cx, edge)?;
            cx.st.write(a + 4, &d(cx.places["name_list_base_vbtable"]));
            let arena = if cx.rng.randrange_to(2) == 0 { 0 } else { place(cx, ARENA_SIZE)? };
            cx.st.write(a + 0x1C, &words(&[cx.places["arena_object_vtable"], arena]));
            int(a + 0x1C)
        }
        // A list being made, of random bytes but the vbtable its derived class's constructor has
        // set (name_list_base_construct's callers, 0x004eb9f5).
        "name-list-being-made" => {
            let a = place(cx, 0x30)?;
            let bytes = cx.rng.randbytes(0x30);
            cx.st.write(a, &bytes);
            cx.st.write(a + 4, &d(cx.places["name_list_vbtable"]));
            int(a)
        }
        // An arena object (a list's, node's or item's virtual base: its vtable and the arena it
        // was made in, or none) at the end of the object it is part of.
        "arena-object" => {
            let a = place(cx, 0x20)? + 0x18;
            let arena = if cx.rng.randrange_to(2) == 0 { 0 } else { place(cx, ARENA_SIZE)? };
            cx.st.write(a, &words(&[cx.places["arena_object_vtable"], arena]));
            int(a)
        }
        // A list from its arena part, its virtual base (+0x28), which that part's destructor and the
        // list's deleting destructor through it are called with.
        "name-list-arena" => int(name_list(cx, edge)? + 0x28),
        "list-box" => int(list_box(cx, edge)?),
        "list-box-base" => int(list_box(cx, edge)? + ui_parts::LIST_BOX_BASE as i64),
        "window" => int(window(cx, edge)?),
        // A screen timer's context: the screen, which both its timers are set with (0x004eb45e, 0x004eb6cc).
        "timer-main-screen" => int(main_screen_keys(cx, edge.filter(|e| *e < 2))?),
        // A held tile as the screen's timers pack it (0x004eb6b0, 0x004eb445): its row of the map's half width
        // and its x halved, in 16 bits; the mouse, which the tile under the point's stub gives, on it or on
        // another tile.
        "held-tile" => {
            let (w, h) = cx.ctx.world_map.as_ref().map(|m| (m.width, m.height)).expect("a held tile needs the map's world before it");
            let tile = |cx: &mut Cx| {
                let y = cx.rng.randrange_to(h);
                let mut x = cx.rng.randrange_to(w);
                if (x ^ y) & 1 != 0 {
                    x ^= 1;
                }
                (x, y)
            };
            let (x, y) = tile(cx);
            let (mx, my) = if cx.rng.random() < 0.6 { (x, y) } else { tile(cx) };
            cx.ctx.point_tile = mx | my << 16;
            int(((w >> 1) * y + (x >> 1)) & 0xFFFF)
        }
        // The screen's surface part (0x274) and its DataIO part (0x574), whose vtables' slots take them.
        "main-screen-part" => int(main_screen(cx, edge)? + 0x274),
        // Its block's size, which the screen's constructor sets (dataio_set_block at 0x004df315: its 0x4dbc to its
        // 0x4e98 and 8 more).
        "main-screen-dataio" => {
            let part = main_screen(cx, edge)? + 0x574;
            cx.st.write32(part + 0xC, 0xE4);
            int(part)
        }
        "main-screen" => {
            let at = main_screen(cx, edge)?;
            if cx.ctx.function == "main_screen_victory_movie" {
                // Its show (0x128) before the movie, and the map's music, none or a playlist whose fade
                // (0x34) is a callback.
                write_table(cx, at, &[(0x128, "thiscall0")])?;
                let music = if cx.rng.random() < 0.3 {
                    0
                } else {
                    let m = place(cx, 4)?;
                    write_table(cx, m, &[(0x34, "thiscall3")])?;
                    m
                };
                cx.st.write32(cx.places["map_music"], music);
            }
            if cx.ctx.function == "main_screen_wonder_started" {
                // Its popup at 0x1668c, whose text slot (0x170) the report sets, a callback.
                let vtable = table(cx, &[(0x170, "thiscall6")])?;
                cx.st.write32(at + 0x1668C, vtable);
                // Whether the player's turn waits for its end (MainScreen::turn_waiting), mostly not.
                let waiting = if cx.rng.random() < 0.2 { 1 } else { 0 };
                cx.st.write(at + 0x2E198, &[waiting]);
                // The screen's player's contacts with the others (players_contact, a dword each), as a game
                // has them: none with itself.
                if let (Some(&contact), Some(screen)) = (cx.places.get("players_contact"), cx.st.read_word32(at + 0x4DBC)) {
                    for k in 0..32 {
                        let v = if k == screen || cx.rng.random() < 0.4 { 0 } else { 1 };
                        cx.st.write32(contact + 0x20E4 * screen + 4 * k, v);
                    }
                }
            }
            int(at)
        }
        "wonder-splash" => {
            // The wonder splash (wonder_movie, 0x00ca6160), as its static constructor (0x005cf560) leaves it,
            // or as an earlier splash left it: callbacks for its vtable's run (0x110) and its eye's and Close's
            // buttons' (0xdb0, 0x1484) show (0x8) and enable (0x4), which button_create's stub doesn't set.
            let at = cx.places["wonder_movie"];
            write_table(cx, at, &[(0x110, "thiscall3")])?;
            for button in [0xDB0, 0x1484] {
                write_table(cx, at + button, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
            }
            // The pictures pcx_read's stub reads (the background, the icon and the eye's): of the art's sizes,
            // or none where a read fails, as one does without the room for its jgl surface.
            let image = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
            let image = civ3_gen_units::place(cx, &d(image))?;
            cx.st.write(civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE, &d(image));
            cx.ctx.pcx_reads_hold = cx.rng.random() < 0.8;
            int(at)
        }
        "wonder-splash-shown" => {
            // The splash as its play leaves it while it runs: its vtable's close (8), slot 0x114 and refresh
            // (0x124); its pictures (the background at 0x574, the icon at 0x578), each a sprite of its own
            // that its slot 0 deletes, or none already; its wonder and city; the movie's rectangle as its
            // constructor sets it (0x1b5c); the eye's phase and time, and its flags.
            let at = cx.places["wonder_movie"];
            write_table(cx, at, &[(0x8, "thiscall0"), (0x114, "thiscall0"), (0x124, "thiscall0")])?;
            for picture in [0x574, 0x578] {
                let sprite = if cx.rng.random() < 0.8 {
                    let s = civ3_gen_units::place(cx, &[0; 0x2C])?;
                    write_table(cx, s, &[(0x0, "thiscall1")])?;
                    s
                } else {
                    0
                };
                cx.st.write(at + picture, &d(sprite));
            }
            // Its wonder: a great wonder of the scenario's, conquests.biq's BLDG records (of which the scenario's
            // count), whose Civilopedia entry a click on it opens.
            let wonder = *cx.rng.choice_ref(&great_wonders());
            let count = cx.places["scenario_building_count"];
            if !cx.st.contains_write(count) {
                cx.st.write32(count, real_biq::first_file_records("BLDG").len() as i64);
            }
            cx.st.write(at + 0x700, &d(wonder));
            cx.st.write(at + 0x704, &d(cx.rng.getrandbits(32)));
            cx.st.write(at + 0x708, &[u8::from(cx.rng.random() < 0.2)]);
            let phase = cx.rng.randrange_to(48) as f32 / 16.0;
            cx.st.write(at + 0x70C, &phase.to_le_bytes());
            cx.st.write(at + 0x710, &[cx.rng.randrange_to(2) as u8]);
            cx.st.write(at + 0x1B58, &d(cx.rng.randrange_to(16)));
            cx.st.write(at + 0x1B5C, &words(&[0x15F, 0x6D, 0x29F, 0x1AD]));
            int(at)
        }
        "splash-x" => {
            let any = cx.rng.randrange_to(1024);
            int(cx.rng.choice(&[0x15F, 0x200, 0x29F, 0x2A0, 0x10, any]))
        }
        "splash-y" => {
            let any = cx.rng.randrange_to(768);
            int(cx.rng.choice(&[0x6D, 0x100, 0x1AD, 0x1AE, 0x10, any]))
        }
        "splash-wonder" => int(splash_wonder(cx)?),
        "biq-great-wonder" => int(*cx.rng.choice_ref(&great_wonders())),
        "icon-unit-type" => int(icon_world(cx, edge)?),
        "hut-kind" => {
            let k = edge.map_or_else(|| cx.rng.randrange_to(8), |e| e as i64);
            cx.ctx.set(HutKind(k));
            int(k)
        }
        "hut-value" => {
            // Gold's amount (hut_outcome's 25, or 50 from the 50th turn: unit_finds.cpp), or a unit type's or a
            // tech's name.
            let kind = cx.ctx.get::<HutKind>().map_or(0, |k| k.0);
            if kind == 0 {
                int(cx.rng.choice(&[25, 50]))
            } else {
                let name = cx.rng.choice(&[HUT_TECHS[0], HUT_TECHS[1], HUT_TECHS[2], &b"Swordsman"[..]]);
                int(string(cx, name)?)
            }
        }
        "tutorial-unit" => {
            // The selected unit the tutorial's lessons are of: a units' world's unit, a settler (type 0), a worker
            // (1) or of another of the world's types; the selected unit (current_unit) mostly, none now and then;
            // its owner's cities, 0 to 3 (the lessons of one city and of connecting them).
            use civ3_gen_units::unit_queries::{self as uq, Query, UnitRules};
            if cx.ctx.get::<Query>().is_none() {
                uq::make_world(cx, None)?;
            }
            let q = cx.ctx.get::<Query>().cloned().expect("the world just made");
            let n = cx.ctx.get::<UnitRules>().map(|r| r.n).unwrap_or(2);
            let other = cx.rng.randrange(2.min(n - 1).max(0), n.max(1));
            let ty = *cx.rng.choice_ref(&[0, 1, 1, other]);
            cx.st.write32(q.unit + 0x40, ty);
            let selected = if cx.rng.random() < 0.9 { q.unit } else { 0 };
            cx.st.write32(cx.places["current_unit"], selected);
            let owner = civ3_gen_units::read32(cx.st, q.unit + 0x34);
            cx.st.write32(cx.places["players"] + 0x20E4 * owner + 0x194, cx.rng.randrange_to(4));
            // The counts of the unit's tile's site value (game_city_site_value's record), each 0 to 6, which
            // its stub writes (marks::tutorial::SITE_COUNTS), for the lesson of a good city site.
            let counts: Vec<i64> = (0..11).map(|_| cx.rng.randrange_to(7)).collect();
            let at = civ3_gen_units::place(cx, &words(&counts))?;
            cx.ctx.site_counts = at;
            // The city nearest the unit that find_nearest_city's stub gives (marks::city_turn::NEAREST_CITY), now
            // and then none: its name (0x1e0) and its citizens' list (0xdc: free slots 0x0c, last slot 0x10), of 1
            // to 8 citizens; and the distances the search leaves, which its stub keeps where they are above 0.
            let city = if cx.rng.random() < 0.8 {
                let mut c = Sparse::new(0x544);
                c.put(0x1E0, b"Rome\0");
                let last = cx.rng.randrange(0, 10);
                let free = cx.rng.randrange(0, 2.min(last + 1));
                c.put(0xDC + 0xC, &words(&[free, last]));
                civ3_gen_units::place_sparse(cx, &c)?
            } else {
                0
            };
            cx.st.write32(civ3_gen_stubs::marks::city_turn::NEAREST_CITY, city);
            for g in ["nearest_city_distance", "nearest_city_steps"] {
                cx.st.write32(cx.places[g], cx.rng.randrange(1, 20));
            }
            // The scenario's techs (the install's TECH records, which a GOOD record's tech is one of, or -1) and
            // who knows each, a bit per player (game.h's per_tech_1), which the lessons near a resource ask of
            // its tech.
            let techs = real_biq::counts("TECH").first().copied().unwrap_or(83);
            cx.st.write32(cx.places["scenario_tech_count"], techs);
            let masks: Vec<i64> = (0..techs).map(|_| cx.rng.getrandbits(32)).collect();
            let known = civ3_gen_units::place(cx, &words(&masks))?;
            cx.st.write32(cx.places["game"] + 0x4F4, known);
            // Resources on the map's tiles now and then (the strategic resource's and luxury's lessons near the
            // unit): one of the test's 26 GOOD records (invariants::the_map); and hills and mountains.
            if let Some(m) = cx.ctx.world_map.clone() {
                let flags = civ3_gen_world::world::TILE.f("flags");
                for t in m.pool.iter().chain([&m.dummy]) {
                    let r = if cx.rng.random() < 0.5 { cx.rng.randrange_to(26) } else { -1 };
                    cx.st.write32(t + 0x8, r);
                    // Hills (5) and mountains (6) now and then, a terrain and base of their own (the mine's lesson).
                    if cx.rng.random() < 0.4 {
                        let at = t + flags.off + 4;
                        let terrain = *cx.rng.choice_ref(&[5, 6]);
                        let v = civ3_gen_units::read32(cx.st, at) & !0xFF00 | terrain << 12 | terrain << 8;
                        cx.st.write32(at, v);
                    }
                }
            }
            // Of the selected unit's lessons (tutorial_unit_lessons, which reads it from current_unit, the global
            // this kind is given to), the selected unit or none; of the others the unit.
            int(if cx.ctx.function == "tutorial_unit_lessons" { selected } else { q.unit })
        }
        "tutorial-site" => {
            // A site's value's counts (game_city_site_value's record of 11), as the lessons of a good city site
            // read them: each 0 to 6.
            let counts: Vec<i64> = (0..11).map(|_| cx.rng.randrange_to(7)).collect();
            int(civ3_gen_units::place(cx, &words(&counts))?)
        }
        "tutorial-file" => {
            // The tutorial as its load finds it (tutorial_load): running, with its four texts (0), or not, with none
            // (as its unload leaves it), and its file, text\tutorial.txt as the resolver finds it
            // (marks::interface_art::RESOLVE_MARK): the game's, whose #Variables section has its four words (1), or
            // a player's own, whose words are any or whose section is missing, or no such file at all (2). A
            // section of fewer than four lines is left out: past its last line the read gives null, on which the
            // original faults (0x005b0c34).
            let at = cx.places["tutorial"];
            let case = match edge {
                Some(e) => e as i64,
                None => *cx.rng.choice_ref(&[0, 1, 1, 1, 2]),
            };
            cx.st.write(at + 0x1C, &[(case == 0) as u8]);
            let texts: Vec<i64> = if case == 0 {
                (0..4).map(|_| civ3_gen_units::place(cx, b"river\0")).collect::<R<_>>()?
            } else {
                vec![0; 4]
            };
            cx.st.write(at + 0x2784, &words(&texts));
            let words_of: [&[u8]; 6] = [b"river", b"lake", b"hill", b"mountain", b"", b"a much longer word"];
            let mut text: Vec<u8> = b"#TUT_FIRST_MOVE\r\nMove your settler.\r\n".to_vec();
            let (key, lines) = match case {
                2 => (*cx.rng.choice_ref(&[None, Some(&b"#Other"[..])]), 0),
                _ => (Some(*cx.rng.choice_ref(&[&b"#Variables"[..], b"#VARIABLES"])), 4),
            };
            let exists = case != 2 || key.is_some();
            if let Some(key) = key {
                text.extend_from_slice(key);
                text.extend_from_slice(b"\r\n");
                for k in 0..lines {
                    let w = if cx.rng.random() < 0.8 { words_of[k as usize] } else { *cx.rng.choice_ref(&words_of) };
                    text.extend_from_slice(w);
                    if k + 1 < lines || cx.rng.random() < 0.5 {
                        text.extend_from_slice(b"\r\n");
                    }
                }
            }
            if exists {
                let path = string(cx, TUTORIAL_PATH)?;
                cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
                cx.st.write(RESOLVE_NAME, &d(cx.places["str_tutorial_txt"]));
                cx.st.write(RESOLVE_PATH, &d(path));
                text_file(cx, TUTORIAL_PATH, &text)?;
            }
            int(at)
        }
        "tutorial-key" => {
            // A lesson's key as the unit's lessons pass it (0x005b0f72, 0x005b0fcb): an entry of
            // tutorial_keys (0x0072eb90), a string of the image's, the strategic resource's
            // (TUT_STRATEGIC_RESOURCE, 0x0072eccc) or the connecting cities' (TUT_CONNECT_CITIES,
            // 0x0072eca0), where the tester places the image.
            int(game_place(*cx.rng.choice_ref(&[0x0072_ECCC, 0x0072_ECA0])))
        }
        "tutorial-lessons" => {
            // The tutorial (0x00c9c440) as a game leaves it: running or not, its lesson of disorder given
            // or not yet, and its popup (0xd0), whose text slot (0x170) is a callback.
            let at = cx.places["tutorial"];
            cx.st.write(at + 0x1C, &[cx.rng.randrange_to(2) as u8]);
            cx.st.write32(at + 0x5C, *cx.rng.choice_ref(&[0, 0, 1, 3]));
            write_table(cx, at + 0xD0, &[(0x170, "thiscall6")])?;
            if cx.ctx.function.starts_with("tutorial_") && cx.ctx.function != "tutorial_city_screen_lessons"
                && cx.ctx.function != "tutorial_disorder_lesson"
            {
                // The unit's lessons' counts, each given once or not yet (their tests take them one at a time),
                // its four texts, which the lessons pass on, the city screen's lessons given or not and their
                // pointers shown, and its popup's place and flags.
                let given: Vec<i64> = (0..22).map(|_| *cx.rng.choice_ref(&[0, 0, 1])).collect();
                cx.st.write(at + 0x20, &words(&given));
                let texts: Vec<i64> = (0..4).map(|_| civ3_gen_units::place(cx, b"text\0")).collect::<R<_>>()?;
                cx.st.write(at + 0x2784, &words(&texts));
                cx.st.write(at + 0x1D, &[cx.rng.randrange_to(2) as u8]);
                let showing: Vec<i64> = (0..3).map(|_| cx.rng.randrange_to(2)).collect();
                cx.st.write(at + 0xC4, &words(&showing));
                let (x, y) = (cx.rng.randrange(0, 600), cx.rng.randrange(0, 400));
                cx.st.write(at + 0xD0 + 0x1FD0, &words(&[x, y]));
                cx.st.write32(at + 0xD0 + 0x1F80, cx.rng.getrandbits(32) & 0x00FF3FFF);
                // The screen's surface and the city screen's (their 0x274), whose jgl surfaces the pointers copy
                // between (their slot 0x40).
                let copy = table(cx, &[(0x40, "thiscall3")])?;
                for screen in ["main_screen", "city_form"] {
                    let jgl = civ3_gen_units::place(cx, &d(copy))?;
                    cx.st.write32(cx.places[screen] + 0x278, jgl);
                }
            }
            if cx.ctx.function == "tutorial_city_screen_lessons" {
                // The city screen's lessons: given or not yet, their counts and flags of what shows,
                // and its popup's place and flags, which the shields' lesson moves the screen's
                // window to and sets a bit of.
                let given = *cx.rng.choice_ref(&[0, 0, 1]);
                let counts = [given, given, given, given];
                cx.st.write(at + 0x68, &words(&counts));
                cx.st.write(at + 0xC4, &words(&[0, 0, 0]));
                let (x, y) = (cx.rng.randrange(0, 600), cx.rng.randrange(0, 400));
                cx.st.write(at + 0xD0 + 0x1FD0, &words(&[x, y]));
                cx.st.write32(at + 0xD0 + 0x1F80, cx.rng.getrandbits(32) & 0x00FF3FFF);
            }
            int(at)
        }
        "animation-info" => {
            // A unit's art (an animation's info, 0x0e4) as its INI's reader leaves it: its array at 0x1e4 (C3X's
            // Frame_Counts at 0x1e8) of a value for each of the 21 kinds, which the reader adds one by one: 1
            // (0x00404db6), or the kind's FLC header's frames_per_direction, a word of the file zero-extended
            // (0x00404ff1 to 0x0040500b), which neither flc_load nor flc_index checks, so 0 too.
            let values: Vec<i64> =
                (0..21).map(|_| if cx.rng.random() < 0.8 { cx.rng.randrange(1, 40) } else { cx.rng.randrange_to(0x10000) }).collect();
            let table = civ3_gen_units::place(cx, &words(&values))?;
            let mut art = Sparse::new(0x200);
            art.put(0x1E8, &words(&[table, table + 4 * 21, table + 4 * 21]));
            int(civ3_gen_units::place_sparse(cx, &art)?)
        }
        "main-screen-keys" => int(main_screen_keys(cx, edge)?),
        "main-screen-goto" => int(main_screen_goto(cx, edge)?),
        "main-screen-colonies" => int(main_screen_colonies(cx)?),
        "main-screen-cities" => int(main_screen_cities(cx)?),
        "credits-loaded" => int(credits_loaded(cx)?),
        "credits-entry" => int(credits_entry(cx)?),
        "goto-x" => int(cx.ctx.get::<GotoEnd>().expect("a go-to's end needs a main-screen-goto").0),
        "goto-y" => int(cx.ctx.get::<GotoEnd>().expect("a go-to's end needs a main-screen-goto").1),
        "goto-redrawn-x" | "goto-redrawn-y" => {
            // The tile the map was last drawn anew at for a drag: the drag's end, another, or none yet (-1,
            // as the game starts).
            let end = cx.ctx.get::<GotoEnd>().copied();
            let x = base == "goto-redrawn-x";
            let v = match end {
                Some(e) if cx.rng.random() < 0.4 => if x { e.0 } else { e.1 },
                _ if cx.rng.random() < 0.5 => -1,
                _ => cx.rng.randrange_to(20),
            };
            int(v & M32)
        }
        "main-screen-menu" => int(main_screen_menu(cx, edge)?),
        "main-gui" => int(main_gui(cx, edge)?),
        // The interface's memory before its constructor (main_gui_construct), as operator new leaves it.
        "main-gui-memory" => int(place(cx, GUI_SIZE)?),
        // Its surface part (its 0x274), whose vtable's slot 0xc deletes it.
        "main-gui-surface" => int(main_gui(cx, edge)? + 0x274),
        // A click on the players' panel (its left button's release, main_gui_left_up, within its box): in its
        // toggle, in a row's mark, or anywhere in the box; the y of the same point.
        "players-x" | "players-y" => {
            let PlayersBox(x, y) = cx.ctx.get::<PlayersBox>().cloned().expect("a players-x needs the main-gui's players' panel");
            if cx.ctx.get::<PlayersClick>().is_none() {
                // Its mouse's move goes anywhere: on its navigator too, and on the status panel's end of the turn's
                // box (main_gui_mouse_move).
                let moving = cx.ctx.function == "main_gui_mouse_move";
                let [sl, st, _, sb] = cx.ctx.get::<Gui>().map_or([0; 4], |g| g.0);
                let mid = (sb - st).div_euclid(2) + st;
                let (l, t, r, b) = match cx.rng.randrange_to(if moving { 6 } else { 3 }) {
                    0 => (x + 0x124, y + 7, x + 0x14C, y + 0x25),
                    1 => {
                        let row = y + 0x15 + 0x1C * cx.rng.randrange_to(8);
                        (x + 0x102, row - 0x10, x + 0x114, row + 1)
                    }
                    2 => (x, y, x + 0x1D0, y + 0x100),
                    3 => (sl, mid, sl + 0x2F, mid + 0x1C),
                    4 => (400, 300, 600, 450),
                    _ => (0, 0, 1023, 767),
                };
                let point = (cx.rng.randrange(l, r + 1), cx.rng.randrange(t, b + 1));
                cx.ctx.set(PlayersClick(point.0, point.1));
            }
            let PlayersClick(px, py) = cx.ctx.get::<PlayersClick>().cloned().unwrap();
            int(if base == "players-x" { px } else { py })
        }
        // The surface part of the interface the test's main-gui made: the navigator's drawing's one caller, the
        // paint (0x005584dd), passes its own.
        "main-gui-own-surface" => {
            let GuiAt(a) = cx.ctx.get::<GuiAt>().cloned().expect("a main-gui-own-surface needs a main-gui");
            int(a + 0x274)
        }
        "debug-unit-types" => {
            // The scenario's unit types (PRTO), three, as their reader leaves real scenarios'
            // (rules::unit_type).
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
                            Placed("telepad-list-read"),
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
        "sits-out-leaders" => {
            // The scenario's leaders (LEAD, 0x6c bytes), none or one for each of the eight players, and its human
            // leader, none without records and else one of them (scenario_read_leaders makes the first human, a
            // network game's load leaves it in place): the turns each sits out at the start (skip_first_turn, its
            // 0x60), mostly 0.
            let n = if cx.rng.random() < 0.3 { 0 } else { 8 };
            let human = if n == 0 { -1 } else { cx.rng.randrange_to(8) };
            let mut leaders = Sparse::new(0x6C * 8);
            for k in 0..8 {
                leaders.put(0x6C * k + 0x60, &d(cx.rng.choice(&[0, 0, 0, 1, 2, 10])));
            }
            let at = civ3_gen_units::place_sparse(cx, &leaders)?;
            cx.st.write(cx.places["scenario_leader_count"], &d(n));
            cx.st.write(cx.places["scenario_human_leader"], &d(human & M32));
            int(at)
        }
        "cursor-hot-spots" => {
            // The 23 cursors' hot spots, x then y, as cursors_load_art finds them: the column and row of the marker
            // pixel (0xfb) in their 32 by 32 pictures, or 0 (0x0054af5c to 0x0054af9e).
            // The global the kind is given is the x's first, which takes the value returned.
            let mut first = 0;
            for name in ["cursor_hot_x", "cursor_hot_y"] {
                let spots: Vec<i64> = (0..23).map(|_| if cx.rng.random() < 0.2 { 0 } else { cx.rng.randrange_to(32) }).collect();
                cx.st.write(cx.places[name], &words(&spots));
                if name == "cursor_hot_x" {
                    first = spots[0];
                }
            }
            int(first)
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
            if cx.ctx.function == "main_gui_draw_unit_box" {
                // Whether a person plays (the game's human_players), which picks the box's last lines: the screen
                // player and now and then another, both among the players in the game (its player_bits).
                let game = cx.places["game"];
                let sp = read32(cx.st, cx.places["screen_player"]);
                let humans = if cx.rng.random() < 0.15 { 0 } else { 1 << sp | if cx.rng.random() < 0.3 { 1 << 3 } else { 0 } };
                let bits = cx.st.read_word32(game + 0x68).unwrap_or(0) | humans | 1;
                cx.st.write32(game + 0x68, bits);
                cx.st.write32(game + 0x64, humans);
                // The screen player's lines: its government (one of the four records), its rates in tenths
                // (summing to ten), its gold, the turn its golden age ends (none, past, or to come), whether it
                // is mobilized, and its research (none, or one of the techs).
                let p = cx.places["players"] + 0x20E4 * sp;
                cx.st.write32(p + 0xA0, cx.rng.randrange_to(4));
                let lux = cx.rng.randrange_to(11);
                let sci = cx.rng.randrange_to(11 - lux);
                cx.st.write(p + 0x1A4, &words(&[lux, sci, 10 - lux - sci]));
                cx.st.write(p + 0x44, &words(&[cx.rng.randrange_to(2000), cx.rng.randrange_to(50)]));
                cx.st.write32(p + 0x3C, *cx.rng.choice_ref(&[-1, 0, 10, 300]));
                cx.st.write32(p + 0xA4, cx.rng.randrange_to(2));
                cx.st.write32(p + 0xFC, *cx.rng.choice_ref(&[-1, 0, 3, 7]));
                // The world's cities' names, one of which its tile's line shows.
                let list = cx.places["city_list"];
                if let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) {
                    for id in 0..=last.clamp(-1, 0x3FF) {
                        if let Some(slot) = cx.st.read_word32(slots + 8 * id + 4).filter(|s| *s != 0) {
                            let name: &[u8] = cx.rng.choice(&[&b"Rome\0"[..], b"Constantinople\0"]);
                            cx.st.write(slot - 0x1C + 0x1E0, name);
                        }
                    }
                }

            }
            // The passengers' row is drawn only for a selected unit (main_gui_draw_unit_picture, 0x0055428f).
            let keep = cx.ctx.function == "main_gui_draw_passengers"
                || match edge {
                    Some(e) => e != 0,
                    None => cx.rng.random() < 0.85,
                };
            int(if keep { unit } else { 0 })
        }
        "gui-icons" => {
            // Eight sprites, of which unit_icon_index's stub gives one, as the units' art cuts them: 32 by 32
            // untrimmed (interface_art.cpp's units_load_art, its sprite_from_surface's trim 0), so their trimmed
            // size the same and their origin none.
            // Each with its jgl sprite, whose palette (its slot 0x14) takes the colours it is drawn in (that palette's
            // slot 0x14).
            let set = table(cx, &[(0x14, "thiscall3")])?;
            let palette = place_bytes(cx, &d(set))?;
            let get = table(cx, &[(0x14, "sprite_palette_part")])?;
            let jgl = place_bytes(cx, &words(&[get, palette]))?;
            let a = place(cx, 8 * 0x2C)?;
            for k in 0..8 {
                cx.st.write32(a + 0x2C * k + 4, jgl);
                cx.st.write(a + 0x2C * k + 0x10, &words(&[32, 32, 32, 32, 0, 0]));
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
            write_table(cx, cx.places["map_renderer"], &[(0x118, "thiscall6")])?;
            int(a)
        }
        // A line of a popup's script (game_popup_read_directive, script_line_condition): each of
        // the eight directives (0x00685eb4) with what may follow it, a word that starts like one
        // without its space, and lines of none; the advisor directive's names are the
        // advisors' form's, at its global.
        "directive-line" | "directive-line-ref" => {
            let e = edge_or_randrange(cx, edge, DIRECTIVE_LINES.len() as i64);
            let text = DIRECTIVE_LINES[e];
            let align = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, text.len() as i64 + 1, align)?;
            cx.st.write(a, &[text, &[0]].concat());
            let long = cx.ctx.function == "game_popup_read_directive";
            crate::advisors::advisor_names_at_global(cx, long);
            // The main interface's surface's jgl surface (main_screen + 0x5450's form, its 0x278),
            // whose clear colour the advisor's head takes, or none.
            let jgl = if cx.rng.randrange_to(4) == 0 {
                0
            } else {
                let o = place(cx, 8)?;
                let t = table(cx, &[(0xC0, "surface_color_key")])?;
                cx.st.write(o, &d(t));
                o
            };
            cx.st.write(cx.places["main_screen"] + 0x56C8, &d(jgl));
            if base == "directive-line" {
                return int(a);
            }
            let cell = place(cx, 4)?;
            cx.st.write(cell, &d(a));
            int(cell)
        }
        // The number after a script's "map_center" (game_popup_center_on_city): an entered
        // text's index (entered_text, 0x1000 bytes each, ten of them), with spaces before it or
        // not, and that text a city's name of a world of cities (city_queries::make_world), each
        // named, another or empty; now and then an empty line, which a scenario's script may hold,
        // where the original reads the number's local unset (docs/re/departures.md, "A map_center
        // directive without a number", the known difference that it narrows to this line).
        "map-center-number" => {
            civ3_gen_units::city_queries::make_world(cx, None, false)?;
            let cities = cx.ctx.get::<CityQuery>().expect("make_world's query").cities.clone();
            let mut names = Vec::new();
            for (k, at) in cities.iter().enumerate() {
                let name = format!("City {k}").into_bytes();
                cx.st.write(at + 0x1E0, &ljust(&name, 24));
                names.push(name);
            }
            let n = cx.rng.randrange_to(10);
            let mut name: Vec<u8> = match cx.rng.randrange_to(4) {
                0 => b"".to_vec(),
                1 => b"Nowhere".to_vec(),
                _ if !names.is_empty() => cx.rng.choice_ref(&names).clone(),
                _ => b"City 0".to_vec(),
            };
            name.push(0);
            cx.st.write(cx.places["entered_text"] + 0x1000 * n, &name);
            let shape = match edge {
                Some(e) => e,
                None if cx.rng.random() < 0.1 => 2,
                None => cx.rng.randrange_to(2) as usize,
            };
            let text = match shape {
                0 => format!("{n}"),
                1 => format!("  {n} more"),
                _ => String::new(),
            };
            if shape == 2 {
                // The number that the C runtime's sscanf leaves for a line without one comes from what the
                // stack below the frame holds (docs/re/departures.md), which is the state's (make_args.rs's
                // STALE_STACK): here each dword of the 0x400 below the entry esp is an index of a text just
                // entered, so that whichever the original takes, it reads an entered text and runs to its end
                // as it does in a game where the stack holds a small number there; any other value is an
                // index past the entered texts, whose outcome the stack decides.
                let below = civ3_gen::harness::ESP0 - civ3_gen::templates::ESP_SHIFT - 0x400;
                for k in 0..0x100 {
                    cx.st.write32(below + 4 * k, n);
                }
            }
            let a = place(cx, text.len() as i64 + 1)?;
            cx.st.write(a, &[text.as_bytes(), &[0]].concat());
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
        "label-table" => {
            // Each label its own text, its offset in the table.
            let labels = place(cx, 8 * LABELS)?;
            let text: Vec<u8> = (0..LABELS).flat_map(|k| format!("L{:03x}:\0\0\0", 4 * k).into_bytes()).collect();
            cx.st.write(labels, &text);
            let a = place(cx, 4 * LABELS)?;
            let pointers: Vec<i64> = (0..LABELS).map(|k| labels + 8 * k).collect();
            cx.st.write(a, &words(&pointers));
            cx.ctx.set(TextLabels(labels, 8 * LABELS));
            int(a)
        }
        "password-player" => {
            // The screen player whose password Ctrl+P changes (player_change_password): its password, none or one,
            // the game's own, none or one, and what the prompt was answered with (entered_text), either of them or
            // another; its custom formal name, or none and its civilization's name (a record's slot 0xc); and the
            // popup form (get_popup_form's stub's), whose script reading is slot 0x170.
            let sp = cx.rng.randrange(1, 9);
            cx.st.write32(cx.places["screen_player"], sp);
            let p = cx.places["players"] + 0x20E4 * sp;
            let mine: &[u8] = *cx.rng.choice_ref(&[&b"\0"[..], b"secret\0"]);
            let game: &[u8] = *cx.rng.choice_ref(&[&b"\0"[..], b"master\0"]);
            let entered: &[u8] = *cx.rng.choice_ref(&[&b"secret\0"[..], b"master\0", b"wrong\0", b"\0"]);
            cx.st.write(p + 0x1204, mine);
            cx.st.write(cx.places["game"] + 0x15D, game);
            cx.st.write(cx.places["entered_text"], entered);
            let custom: &[u8] = *cx.rng.choice_ref(&[&b"\0"[..], b"Custom Name\0"]);
            cx.st.write(p + 0x1134, custom);
            let name_of = table(cx, &[(0xC, "civ_leader_title")])?;
            let race = cx.rng.randrange_to(3);
            let records = place(cx, 0x974 * 3)?;
            for k in 0..3 {
                cx.st.write32(records + 0x974 * k, name_of);
                cx.st.write(records + 0x974 * k + 0x3C, b"Civilization\0");
            }
            cx.st.write32(cx.places["scenario_civilizations"], records);
            cx.st.write32(p + 0x20, race);
            let popup = place(cx, 0x2134)?;
            let slots = table(cx, &[(0x170, "popup_text")])?;
            cx.st.write32(popup, slots);
            cx.st.write32(civ3_gen_stubs::consts::POPUP_FORM, popup);
            int(p)
        }
        "notice-vtable" => {
            // The notice popup's vtable (its first word), whose slot 0x170 loads a script entry into it: 0, or an
            // error the notice gives up on.
            int(table(cx, &[(0x170, "popup_text")])?)
        }
        "running-popup" => {
            // The popup that runs (popup_running), as main_gui_show_notice meets it: none, the notice itself, or
            // another, of flag 0x4000 or not (its 0x1f80); the modal window it, or another.
            let notice = cx.places["notice_popup"];
            let other = place(cx, 0x1F84)?;
            let flags = if cx.rng.random() < 0.3 { 0x4000 } else { 0 };
            cx.st.write32(other + 0x1F80, flags);
            let running = *cx.rng.choice_ref(&[0, notice, other, other, other]);
            let modal = if cx.rng.random() < 0.7 { running } else { place(cx, 4)? };
            cx.st.write32(cx.places["modal_window"], modal);
            int(running)
        }
        "text-buffer" => {
            // The labels' text is the text buffer's, whose check of a label's pointer keeps it within
            // (text_buffer_check_ptr).
            let TextLabels(start, size) = *cx.ctx.get::<TextLabels>().expect("a text-buffer global needs a label-table before it");
            // Marked as a world's buffer, which text_buffer_check_ptr's stub checks labels against
            // (TEXT_BUFFER_MARK).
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
        "turn-screen" => int(turn_screen(cx, edge)?),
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
        "text-field" => {
            let a = place(cx, 0x1970)?;
            write_table(cx, a, &[(0x124, "thiscall0")])?;
            let e = edge_or_randrange(cx, edge, 3);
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
        "game-popup-slots" => int(game_popup_with_regions(cx, edge, 0x26B4)?),
        "notice-popup" => {
            let a = game_popup_with_regions(cx, edge, NOTICE_SIZE)?;
            notice_timer(cx, a)?;
            int(a)
        }
        "notice-popup-destructed" | "notice-popup-destructed-surface" => {
            let a = popup_destructed_sized(cx, NOTICE_SIZE)?;
            notice_timer(cx, a)?;
            int(if base == "notice-popup-destructed" { a } else { a + 0x274 })
        }
        "popup-destructed" => int(popup_destructed(cx)?),
        // The game object with its debug bits, as the cheats' menu and a network game's clear leave
        // them: none, the reveal's 1, the sees-all 4 and 8, and combinations.
        "game-debug-bits" => {
            let at = civ3_gen_world::objects::game_object(cx.rng, cx.lay, cx.st)?;
            cx.st.write32(at + 0x28, *cx.rng.choice_ref(&[0, 1, 4, 8, 0xC, 0xD]));
            int(at)
        }
        "popup-destructed-surface" => int(popup_destructed(cx)? + 0x274),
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

/// A word of the map's, which make_args writes over the map global's.
pub fn set_map_word(cx: &mut Cx, w: i64, v: i64) {
    match cx.ctx.map_words.iter_mut().find(|e| e.0 == w) {
        Some(e) => e.1 = v,
        None => cx.ctx.map_words.push((w, v)),
    }
}

/// The guests of a list box's kinds, and the list of those on a window.
const LIST_GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall2", "cdecl1"];

fn kinds() -> Vec<KindDecl> {
    let main_gui_guests: Vec<&'static str> = unit_commands::COMMAND_GUESTS.iter().map(|g| g.0).chain(["thiscall0", "thiscall1", "thiscall3", "thiscall4", "thiscall5", "cdecl1", "palette_entry", "surface_color_key", "drawing_get_clip"]).collect();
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
        kind("game-popup-slots", 4, &["thiscall0", "thiscall1"]),
        // The notice popup's timer's callbacks (engine_windows::timer_at).
        kind("notice-popup", 4, &["thiscall0", "thiscall1", "cdecl1", "cdecl2"]),
        kind("notice-popup-destructed", 1, &["cdecl1", "cdecl2"]),
        kind("notice-popup-destructed-surface", 1, &["cdecl1", "cdecl2"]),
        KindDecl::new("popup-destructed", 1),
        KindDecl::new("game-debug-bits", 1),
        KindDecl::new("popup-destructed-surface", 1),
        kind("popup-form-mark", 1, &["thiscall0", "thiscall1", "popup_text"]),
        kind("dawn-civilizations", 1, &["civ_has_trait", "getter", "civ_free_tech"]).wide(),
        KindDecl::new("name-list", 5),
        KindDecl::new("name-list-at-base", 5),
        KindDecl::new("name-list-base-alone", 5),
        KindDecl::new("arena-object", 1),
        KindDecl::new("name-list-being-made", 1),
        KindDecl::new("name-list-arena", 5),
        KindDecl::new("name-item", 2),
        KindDecl::new("name-list-memory", 1),
        kind("text-field", 3, &["thiscall0"]),
        kind("list-box", 4, LIST_GUESTS),
        kind("list-box-base", 4, LIST_GUESTS),
        kind("list-box-parent", 1, &["thiscall0", "thiscall1", "thiscall2"]),
        KindDecl::new("list-box-text", 5),
        kind("window", 3, &["thiscall0", "thiscall1", "cdecl0"]),
        kind("window-control", 3, &["thiscall1"]),
        KindDecl::new("main-screen", 3).wide().guests(&[("thiscall6", None), ("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("main-screen-part", 3).wide(),
        KindDecl::new("held-tile", 1),
        kind("timer-main-screen", 3, &["thiscall0", "thiscall1", "thiscall2", "popup_text", "thiscall3"]).wide(),
        KindDecl::new("main-screen-dataio", 3).wide(),
        kind("wonder-splash", 1, &["thiscall0", "thiscall1", "thiscall3"]),
        // Wide: its scenario's Civilopedia (`civilopedia`) has an entry of each of the install's buildings.
        kind("wonder-splash-shown", 1, &["thiscall0", "thiscall1"]).wide(),
        KindDecl::new("splash-x", 1),
        KindDecl::new("splash-y", 1),
        KindDecl::new("splash-wonder", 1),
        KindDecl::new("biq-great-wonder", 1),
        KindDecl::new("hut-kind", 8),
        KindDecl::new("icon-unit-type", 3),
        KindDecl::new("hut-value", 1),
        KindDecl::new("animation-info", 1),
        kind("tutorial-lessons", 1, &["thiscall6", "thiscall3"]),
        KindDecl::new("tutorial-key", 1),
        KindDecl::new("tutorial-file", 3),
        KindDecl::new("tutorial-unit", 1).wide(),
        KindDecl::new("tutorial-site", 1),
        kind("main-screen-units", 3, &["thiscall0", "thiscall1"]).wide(),
        KindDecl::new("main-screen-unit", 3),
        kind("main-screen-keys", 2, &["thiscall0", "thiscall1", "thiscall2", "popup_text", "thiscall3"]).wide(),
        kind("turn-screen", 2, &["thiscall0", "thiscall1", "thiscall2", "popup_text", "thiscall3"]).wide(),
        kind("main-screen-goto", 2, &["thiscall0", "thiscall1", "thiscall2", "popup_text", "thiscall3", "drawing_ok6", "drawing_ok9"]).wide(),
        kind("main-screen-colonies", 1, &["drawing_ok0"]).wide(),
        kind("main-screen-cities", 2, &["thiscall0", "thiscall1", "thiscall2", "popup_text", "thiscall3"]).wide(),
        kind("credits-loaded", 1, &["thiscall1"]),
        KindDecl::new("credits-entry", 1),
        KindDecl::new("goto-x", 1),
        KindDecl::new("goto-y", 1),
        KindDecl::new("goto-redrawn-x", 1),
        KindDecl::new("goto-redrawn-y", 1),
        kind("main-screen-menu", 2, &["thiscall0", "thiscall1", "popup_text", "thiscall3"]).wide(),
        kind("main-gui", 3, &main_gui_guests).wide(),
        kind("main-gui-surface", 3, &main_gui_guests).wide(),
        KindDecl::new("main-gui-own-surface", 1),
        KindDecl::new("main-gui-memory", 1).wide(),
        KindDecl::new("players-x", 1),
        KindDecl::new("players-y", 1),
        KindDecl::new("gui-button", 4),
        KindDecl::new("gui-x", 5),
        KindDecl::new("gui-y", 5),
        KindDecl::new("gui-unit", 2),
        kind("gui-icons", 1, &["thiscall3", "sprite_palette_part"]),
        KindDecl::new("key-code", 8),
        KindDecl::new("key-char", 4),
        kind("tile-info", 1, &["thiscall0", "thiscall1", "thiscall3", "thiscall6"]).wide(),
        KindDecl::new("label-table", 1).wide(),
        kind("notice-vtable", 1, &["popup_text"]),
        kind("password-player", 1, &["popup_text", "civ_leader_title"]).wide(),
        KindDecl::new("running-popup", 1),
        KindDecl::new("text-buffer", 1),
        KindDecl::new("popup-line", POPUP_LINES.len() as i64 + 1),
        kind("directive-line", DIRECTIVE_LINES.len() as i64, &[]),
        KindDecl::new("map-center-number", 3).guests(civ3_gen_units::city_queries::TABLE_GUEST).wide(),
        kind("directive-line-ref", DIRECTIVE_LINES.len() as i64, &[]),
        KindDecl::new("debug-unit-types", 1),
        KindDecl::new("debug-experience", 1),
        KindDecl::new("cursor-hot-spots", 1),
        KindDecl::new("sits-out-leaders", 1),
    ]
}

/// A wonder that a city of the screen's player has built (the splash's only caller, 0x004ad4f8, plays it for
/// a great or small wonder): one of conquests.biq's BLDG records (biq-records:BLDG), with the splash's files as
/// the game's text has them, each now and then without its entry: Text\PediaIcons.txt with the wonder's
/// WON_SPLASH_ picture, which the resolver finds (marks::interface_art::RESOLVE_MARK), and the script with
/// WONDERSPLASH, at a path script_file names.
fn splash_wonder(cx: &mut Cx) -> R<i64> {
    const PEDIA_PATH: &[u8] = b"t\\icons.txt";
    const SCRIPT_PATH: &[u8] = b"t\\script.txt";
    let records = real_biq::first_file_records("BLDG");
    let wonders: Vec<(usize, Vec<u8>)> = records
        .iter()
        .enumerate()
        .filter_map(|(i, body)| {
            let m = real_biq::memory("BLDG", body);
            let kinds = u32::from_le_bytes(m[0xF0..0xF4].try_into().unwrap());
            (kinds & 0xC != 0).then(|| (i, m[0x64..0x84].split(|b| *b == 0).next().unwrap().to_vec()))
        })
        .collect();
    let (index, key) = cx.rng.choice_ref(&wonders).clone();
    let mut icons = b"; the civilopedia's icons\r\n".to_vec();
    if cx.rng.random() < 0.85 {
        icons.extend_from_slice(b"#WON_SPLASH_");
        icons.extend_from_slice(&key);
        icons.extend_from_slice(b"\r\nart\\wonder splash\\pyramid.pcx\r\n");
    }
    let mut script = b"; the script\r\n".to_vec();
    if cx.rng.random() < 0.85 {
        script.extend_from_slice(b"#WONDERSPLASH\r\n$RULER_TITLE0, we have completed $LINK0 in $CITY1.\r\n");
    }
    let path = string(cx, PEDIA_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    cx.st.write(RESOLVE_NAME, &d(cx.places["str_pedia_icons"]));
    cx.st.write(RESOLVE_PATH, &d(path));
    let name = string(cx, SCRIPT_PATH)?;
    cx.st.write(cx.places["script_file"], &d(name));
    crate::interface_art::text_files(cx, &[(PEDIA_PATH, &icons), (SCRIPT_PATH, &script)])?;
    Ok(index as i64)
}

pub fn module() -> Module {
    let mut m = common::module("ui", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    // The kinds whose lists the name lists' copies are in.
    m.copies = vec![CopyRule { slot: "scenario_list", names: &[], bases: &["popup-texts", "name-list", "name-list-arena", "list-box", "list-box-base"] }];
    m.hooks = vec![
        Hook { slot: "map_cities", when: |name, _| matches!(name, "city_at" | "main_screen_right_click_tile"), run: map_cities },
        Hook { slot: "map_cities", when: |_, _| true, run: mode_city },
        Hook { slot: "settle", when: |_, _| true, run: scenario_counts },
        Hook { slot: "settle", when: |_, _| true, run: civilopedia_hook },
        Hook { slot: "jgl", when: |name, _| name == "main_screen_perform_action", run: mode_without_city },
    ];
    m
}
