//! The front end (civ3/ui/front_end.cpp, civ3/ui/civilopedia.cpp).
//!
//! - world-setup: the world setup screen: its vtable's run (0x110) and redraw (0x124), its two buttons
//!   and the seed's text field (shown, 4; hidden, 8; and others), the seed's text and the choices;
//!   for its drawing also its surface, fonts, hit map and the spot under the mouse.
//! - world-setup-surface: the same at its surface (0x274), where its surface's vtable's deleting destructor is
//!   called.
//! - world-setup-memory: its place before its constructor.
//! - player-setup: the player setup screen: its vtable, controls and the scenario's civilizations' list
//!   (none); for its lists, run and placing, and for its drawing and input, as they find it.
//! - player-setup-picker: a picker of its other players', on such a screen.
//! - civilopedia: the Civilopedia: its vtable's run (0x110) and redraw (0x124), the entry shown, the
//!   kinds' tables of entries, the history's step, whether it opened, and its entries (a vtable whose
//!   0x14 leaves a page, a key of KEYS, a kind and its page); and for the three, the picture that
//!   pcx_read's stub gives (marks::hall_of_fame::HOF_IMAGE); and its two scroll bars' vtables (8).
//! - pedia-row, pedia-kind: an index of the kinds' tables of entries (their rows, 8 each, and the 0x11
//!   kinds), which a link looks up: the game's links name only those.
//! - setup-leaders, setup-human-leader: a scenario's LEAD record (one, as the player setup reads only
//!   the human's: whether it has its own name, the name, its gender and its difficulty, -2 for any) and
//!   the human's index among them, none (-1) or the first.
//! - main-loop: quit_game, mostly 0 (now and then 1, a quit before the loop shows the menu again), and
//!   the remaining menu visits and cancellations of a new game's set-up (consts::GAME_QUIT_MARK), none to three
//!   more, so that the main loop of a quick start and the world setup's loop end as the game's do; and
//!   the game's popup (get_popup_form's stub's, marks::city_turn::POPUP_FORM), in which the loop shows its
//!   messages (its text, 0x170, and its showing's slot, 0x184); and where a pending join is
//!   (consts::GAME_JOIN_AT), which the session's run ends.
//! - title-art: the popups' background surface that the title's art set last (popup_13dc's, none or
//!   popup_background_surface), and the picture that pcx_read's stub gives the art's surface.
//! - pedia-key: one of KEYS, or another.
//! - pedia-name: one of NAMES, or another.
//! - pedia-file: the file the Civilopedia read last, so that its reading returns early:
//!   Text\Civilopedia.txt's hundreds of concepts would fill the tester's heap. The golden master's menus
//!   and interface sessions check the whole reading, by the pages it draws.
//! - pedia-<kind>: the scenario's records that the Civilopedia's reading makes entries of, as many as a
//!   scenario file with the fewest has (14 terrains, as the game's), with their count (COUNTS), each with
//!   a name and a key or none, at their sizes and offsets.

use std::path::Path;
use std::sync::{Arc, OnceLock};

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, BIG};
use civ3_gen::layout::WIDE_ROOM;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_checks::real_biq;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::consts::{ART_SIZE, GAME_JOIN_AT, GAME_QUIT_AT, GAME_QUIT_MAGIC, GAME_QUIT_MARK, POPUP_FORM};
use civ3_gen_stubs::files_stubs::{FS_PROFILE, FS_PTR, PROFILE_ENTRY, PROFILE_KEY, PROFILE_VALUE};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::{ljust, pick, place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::one_file;

use crate::ui;

// The text files' key indexes (text's): how many, their size and count.
const TEXT_INDEXES: i64 = 4;
const TEXT_INDEX_SIZE: i64 = 0x124;
const TEXT_INDEX_COUNT: i64 = 0x108;
// The records' sizes and their names' and keys' offsets.
const RECORDS: [(&str, usize, usize, usize); 8] = [
    ("pedia-techs", 0x74, 4, 0x24),
    ("pedia-buildings", 0x110, 0x44, 0x64),
    ("pedia-goods", 0x5c, 4, 0x1c),
    ("pedia-units", 0x138, 8, 0x28),
    ("pedia-jobs", 0x74, 4, 0x24),
    ("pedia-terrains", 0xf0, 0xc, 0x2c),
    ("pedia-governments", 0x1e8, 0x2c, 0x6c),
    ("pedia-civilizations", 0x974, 0x9c, 0x54),
];
const LEAD_SIZE: usize = 0x6c;
const PEDIA_AT: i64 = 0x200000;
const PEDIA_TEXTS: &[u8] = b"c.txt";
const PEDIA_ROWS: [i64; 4] = [0, 1, 2, 7];
const PEDIA_KINDS: [i64; 5] = [0, 1, 6, 0xd, 0x10];
// NewGame's world seed's name (game.h), 10 bytes.
const NEW_GAME_SEED_NAME: i64 = 0x1BC;
const KEYS: [&[u8]; 4] = [b"TECH_Bronze_Working", b"PRTO_Warrior", b"GCON_Cities", b"BLDG_Palace"];
// The entries' names (CivilopediaEntry::name, 0x04), each key's, which a hut's message of a tech looks up
// (civilopedia_find).
const NAMES: [&[u8]; 4] = [b"Bronze Working", b"Warrior", b"Cities", b"Palace"];
// The scenario's count of each kind's records (a global the read sums entries by) and its section,
// whose counts in the install's scenario files are the real ones.
const COUNTS: [(&str, &str, &str); 7] = [
    ("pedia-techs", "scenario_tech_count", "TECH"),
    ("pedia-buildings", "scenario_building_count", "BLDG"),
    ("pedia-goods", "scenario_good_count", "GOOD"),
    ("pedia-units", "scenario_unit_type_count", "PRTO"),
    ("pedia-jobs", "scenario_worker_job_count", "TFRM"),
    ("pedia-governments", "scenario_government_count", "GOVT"),
    ("pedia-civilizations", "scenario_civilization_count", "RACE"),
];

/// The install's Civilopedia.txt (Conquests\Text), which civilopedia_read's states read where
/// `pedia_text` found it: its name under the build's data folder (whose path has no white space, for
/// the driver) and its bytes.
struct Pedia {
    link: String,
    text: Arc<[u8]>,
}
static PEDIA: OnceLock<Option<Pedia>> = OnceLock::new();

/// Finds the install's Civilopedia.txt for the reading's states. The driver takes the bytes held here,
/// so `link` is no more than a name on the wire.
fn pedia_text(game_dir: &Path, data_dir: &Path) {
    let path = game_dir.join("Conquests").join("Text").join("Civilopedia.txt");
    let found = std::fs::read(path).ok().map(|text| Pedia { link: data_dir.join("civilopedia.txt").to_str().unwrap().to_owned(), text: text.into() });
    PEDIA.set(found).ok().expect("one generation a run");
}

/// Whether this state reads the file's texts.
struct PediaRead(bool);

fn controls(cx: &mut Cx) -> R<i64> {
    table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xf0, "thiscall1"), (0x124, "thiscall0")])
}

/// The picture that pcx_read's stub gives the art (marks::hall_of_fame::HOF_IMAGE): its width and height (slots
/// 0xd8 and 0xdc), of a size from ART_SIZE.
pub fn picture(cx: &mut Cx) -> R<()> {
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 22, 50, 300, 800])));
    Ok(())
}

/// The screen's own surfaces (surface.h), which its constructor made and its art fills: without a jgl
/// surface (+4) as constructed, or with the one an earlier showing left, whose fill (slot 0x44) a
/// callback is. surface_init's stub makes none, so this is what the fill finds.
fn surfaces(cx: &mut Cx, data: &mut Sparse, offsets: &[usize]) -> R<()> {
    for at in offsets {
        let jgl = if cx.rng.random() < 0.5 {
            0
        } else {
            let t = table(cx, &[(0x44, "thiscall2")])?;
            place_bytes(cx, &d(t))?
        };
        data.put(at + 4, &d(jgl));
    }
    Ok(())
}

fn world_setup(cx: &mut Cx) -> R<i64> {
    picture(cx)?;
    let mut data = Sparse::new(0x3d40);
    data.put(0, &d(table(cx, &[(0x110, "window_run"), (0x124, "thiscall0")])?));
    let control = controls(cx)?;
    for at in [0x120c, 0x2bb0, 0x3284] {
        data.put(at, &d(control));
    }
    let seed: &[u8] = cx.rng.choice(&[&b"0\0"[..], b"1234\0", b"abc\0", b"\0", b"007\0"]);
    data.put(0x2b40, &d(place_bytes(cx, seed)?));
    data.put(0x3c10, &d(cx.rng.choice(&[0, 2, 4, 5, 7])));
    for at in (0x3c14..0x3c2c).step_by(4) {
        data.put(at, &d(cx.rng.choice(&[-1, 0, 1, 2, 3, 5])));
    }
    data.put(0x3c30, &d(cx.rng.choice(&[-1, 0, 1])));
    if WORLD_SETUP_INPUT.contains(&cx.ctx.function.as_str()) {
        // Its input's: the window's close (8) too, the spot under the mouse, and its hit map, an 8-bit
        // surface whose pixels are the spots of its choices (0 to 33, as its art's hit map has them), or 255
        // off them.
        data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0")])?));
        data.put(0x3c2c, &d(cx.rng.choice(&[-1, 0, 5, 12, 21, 25, 33])));
        let hit = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
        let spots = world_setup_spots();
        let (x, y) = if cx.rng.random() < 0.8 {
            let (sx, sy, w, h, _) = cx.rng.choice_ref(&spots).clone();
            (sx + cx.rng.randrange_to(w), sy + cx.rng.randrange_to(h))
        } else {
            (cx.rng.randrange_to(SETUP_SCREEN.0), cx.rng.randrange_to(SETUP_SCREEN.1))
        };
        let spot = spots.iter().rev().find(|r| (r.0..r.0 + r.2).contains(&x) && (r.1..r.1 + r.3).contains(&y)).map_or(0xFF, |r| r.4);
        hit_point(cx, hit, x, y, spot)?;
        data.put(0x3958, &read(cx, hit, SURFACE_SIZE));
    } else if WORLD_SETUP_DRAW.contains(&cx.ctx.function.as_str()) {
        // Its drawing's: its surface, one of drawing's with its font, its three fonts, the spot under the
        // mouse (any of the hit map's 34, or none) and its hit map, which the drawing fills.
        let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
        let mut bytes = read(cx, surface, SURFACE_SIZE);
        bytes[0x5C..0x60].copy_from_slice(&d(font_with(cx, false)?));
        data.put(0x274, &bytes);
        for at in [0x574, 0x578, 0x57C] {
            data.put(at, &d(drawing::value_int(cx, "drawing-font", None)?));
        }
        data.put(0x3c2c, &d(cx.rng.randrange(-1, 34)));
        let hit = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
        data.put(0x3958, &read(cx, hit, SURFACE_SIZE));
    } else {
        surfaces(cx, &mut data, &[0x3958])?;
    }
    place_sparse(cx, &data)
}

/// The world setup screen's drawing (civ3/ui/world_setup.cpp), whose screen has a surface, fonts and a hit
/// map that it draws on.
const WORLD_SETUP_DRAW: &[&str] = &["world_setup_draw", "world_setup_draw_sizes", "world_setup_draw_barbarians",
    "world_setup_draw_landmass", "world_setup_draw_climate", "world_setup_draw_temperature", "world_setup_draw_age"];

/// A surface's bytes (as drawing's surfaces have them).
const SURFACE_SIZE: usize = 0x2B8;

/// The point in a setup screen's window that a mouse event gives (setup-point-x and -y), which the event
/// sink gives the window under the pointer in its own coordinates (civ3/engine/event_sink.cpp).
#[derive(Clone, Copy)]
struct SetupPoint(i64, i64);

/// The screen's size, which the setup screens' art's load makes their hit maps (front_end.cpp's
/// world_setup_load_art and player_setup_load_art), and the install's backgrounds' and so their windows'.
const SETUP_SCREEN: (i64, i64) = (1024, 768);

/// The world setup screen's spots as its drawing fills them into its hit map in the window's
/// coordinates (civ3/ui/world_setup.cpp: draw_list, draw_row and the landmass's and the climate's
/// buttons), in its order: (x, y, width, height, spot).
fn world_setup_spots() -> Vec<(i64, i64, i64, i64, i64)> {
    let mut out = Vec::new();
    for k in 0..6 {
        out.push((0x70, 0x7E + 0x16 * k, 0xA6, 0x16, k));
    }
    for k in 0..6 {
        out.push((0x2E5, 0x7E + 0x16 * k, 0xA6, 0x16, 6 + k));
    }
    for k in 0..9 {
        out.push((0x96 + 0x51 * k, 0x122, 0x4B, 0x32, 12 + k));
    }
    out.push((0x95, 0x16D, 0x2D5, 0x14, 21));
    for k in 0..3 {
        out.push((0x55 + 0x51 * k, 0x254, 0x4B, 0x32, 22 + k));
    }
    out.push((0x53, 0x2A1, 0x354, 0x14, 25));
    for (first_x, first) in [(0x187, 26), (0x2B9, 30)] {
        for k in 0..3 {
            out.push((first_x + 0x51 * k, 0x254, 0x4B, 0x32, first + k));
        }
    }
    out
}

/// A setup screen's hit map (a drawing-surface-pixels surface at `hit`) made the screen's size, of 8 bits a
/// pixel, its art's load's fill of 255 under its drawing's spots, and the point (x, y) of the event, whose
/// pixel holds `spot`: the input reads only that pixel (surface_get_pixel), so only it is the state's,
/// the map's pixels placed so that it lands on it.
fn hit_point(cx: &mut Cx, hit: i64, x: i64, y: i64, spot: i64) -> R<()> {
    let (w, h) = SETUP_SCREEN;
    let jgl = word(cx, hit + 4);
    cx.st.write(jgl + 0xC, &words(&[w, h, w]));
    let clip = word(cx, jgl + 8);
    cx.st.write(clip, &words(&[0, 0, w, h]));
    let fmt = word(cx, jgl + 0x18);
    cx.st.write(fmt, &d(8));
    // In the BIG region (the screens are wide kinds), so that the map's start stays in the state's memory as
    // its pixels' address (drawing_pixels' answer) has to.
    let pixel = cx.lay.first_fit(BIG, BIG + 2 * WIDE_ROOM, 1, 1).ok_or_else(|| GenError::NoRoom("a hit map's pixel".into()))?;
    cx.lay.push_span((pixel, pixel + 1));
    cx.st.write(pixel, &[spot as u8]);
    cx.st.write(jgl + 0x20, &d(pixel - (y * w + x)));
    cx.ctx.set(SetupPoint(x, y));
    Ok(())
}

/// The world setup screen's input methods (civ3/ui/front_end.cpp), whose screen has a hit map.
const WORLD_SETUP_INPUT: &[&str] = &["world_setup_mouse_move", "world_setup_left_down", "world_setup_key", "world_setup_command"];

fn player_setup(cx: &mut Cx) -> R<i64> {
    picture(cx)?;
    let mut data = Sparse::new(0x6ca40);
    data.put(0, &d(table(cx, &[(0x110, "window_run"), (0x124, "thiscall0")])?));
    let control = controls(cx)?;
    for at in [0x1010, 0x16e4, 0x1db8, 0x248c] {
        data.put(at, &d(control));
    }
    for at in [0xf20, 0xf24] {
        data.put(at, &d(cx.rng.choice(&[0x66, 0x11, 0])));
    }
    surfaces(cx, &mut data, &[0x778, 0x2b60])?;
    if PLAYER_SETUP_SCREEN.contains(&cx.ctx.function.as_str()) {
        player_setup_screen(cx, &mut data)?;
    } else if PLAYER_SETUP_LISTS.contains(&cx.ctx.function.as_str()) {
        // The screen as its art's load leaves it for its lists, run and placing (player_setup.rs's world):
        // the player's civilization (random the count), the other players' (the world's), the
        // civilizations a player may take (a byte each, none yet where the load has not made them) and the
        // players the scenario fixes.
        let w = crate::player_setup::world(cx);
        let civ = match cx.rng.randrange_to(4) {
            0 => w.count,
            _ => cx.rng.randrange(1, w.count),
        };
        data.put(0x2E18, &d(civ));
        data.put(0x2E64, &d(place_bytes(cx, &words(&w.civs))?));
        let free = if cx.rng.random() < 0.5 {
            0
        } else {
            let bytes: Vec<u8> = (0..=w.count).map(|_| u8::from(cx.rng.random() < 0.8)).collect();
            place_bytes(cx, &bytes)?
        };
        data.put(0x6CA2C, &words(&[free, cx.rng.randrange_to(0x8000_0000)]));
        data.put(0x6CA28, &d(cx.rng.randrange_to(2) - 1));
        // The time of the leader's last frame, timeGetTime's as the art's load and the last draw left it.
        data.put(0x574, &d(cx.rng.randrange_to(0x1000_0000)));
        // Its choices: the rules, the difficulty, the aggression, the turn limit (none 0) and the victory
        // conditions, as its art's load reads them and its controls set them.
        let rules = cx.rng.randrange_to(438794);
        data.put(0x2E1C, &words(&[rules, cx.rng.randrange_to(8), cx.rng.randrange_to(5), cx.rng.choice(&[0, 540, 1000])]));
        let victory = crate::player_setup::victory(cx);
        data.put(0x2E30, &words(&victory));
        if cx.ctx.function == "player_setup_fill_lists" {
            setup_pickers(cx, &mut data)?;
        }
        // Its vtable: its run, its refresh, its present (its idle work's) and its buttons' open.
        data.put(0, &d(table(cx, &[(0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
        if matches!(cx.ctx.function.as_str(), "player_setup_screen_destruct" | "player_setup_delete" | "player_setup_delete_from_surface") {
            // The engine's jgl global, live as the screen's run leaves it, which the release of its
            // sprites reads (drawing's sprite release).
            drawing::world(cx)?;
            let at = place_sparse(cx, &data)?;
            crate::leader_art::object_at(cx, None, at + 0xA30)?;
            return Ok(at);
        }
    } else {
        // Its list of the scenario's civilizations and their count (0x6ca2c and 0x6ca30), which the art's
        // load deletes and makes anew: none yet.
        data.put(0x6CA2C, &[0; 8]);
    }
    place_sparse(cx, &data)
}

/// The screen's 32 pickers as its constructor leaves them before its lists make them (the parts that
/// picker_reset, picker_enable and picker_field_close read): their field's and drop list's vtables, the
/// drop list's vbtable to its form and list part, its form's parent and jgl surface, no choices yet.
fn setup_pickers(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    const DROP_VBPTR: i64 = 0x2DBC;
    const DROP_FORM: i64 = DROP_VBPTR + 0x64;
    const DROP_PART: i64 = DROP_VBPTR + 0x5DC;
    let field = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let form = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let vbtable = place_bytes(cx, &words(&[-4, DROP_FORM - DROP_VBPTR, DROP_PART - DROP_VBPTR]))?;
    let parent = place(cx, 0x274)?;
    write_table(cx, parent, &[(0x130, "thiscall1")])?;
    // Its button's window, which picker_enable opens or closes.
    let button = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    for k in 0..32usize {
        // Enabled (1) and its button's window open and made, as the picker's constructor leaves them.
        data.put(0x2F28 + 0x34D8 * k + 4, &[1]);
        data.put(0x2F28 + 0x34D8 * k + 0x26E4, &d(button));
        data.put(0x2F28 + 0x34D8 * k + 0x26E4 + 0xA0, &d(cx.rng.choice(&[0, 5])));
        let at = 0x2F28 + 0x34D8 * k;
        data.put(at + 5, &[0]);
        data.put(at + 0x1C, &d(-1));
        data.put(at + 0x215C, &d(field));
        data.put(at + DROP_VBPTR as usize, &d(vbtable));
        data.put(at + DROP_FORM as usize, &d(form));
        data.put(at + (DROP_FORM + 0x130) as usize, &d(parent));
        data.put(at + (DROP_FORM + 0x274 + 4) as usize, &d(0));
        data.put(at + (DROP_PART + 0xC0 + 0x10) as usize, &d(0));
    }
    Ok(())
}

/// The player setup screen as its art's load and its input leave it for its drawing, its input and its
/// pickers' slots (civ3/ui/player_setup_draw.cpp, civ3/ui/player_setup_input.cpp, player_setup.rs's world).
fn player_setup_screen(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    let w = crate::player_setup::world(cx);
    // Its vtable: its close, its run, its refresh and its present.
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
    // Its surface, one of drawing's with its font, and its three fonts.
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0x5C..0x60].copy_from_slice(&d(font_with(cx, false)?));
    data.put(0x274, &bytes);
    for at in [0xEA4, 0xEA8, 0xEAC] {
        data.put(at, &d(drawing::value_int(cx, "drawing-font", None)?));
    }
    // Its hit map, an 8-bit surface that its art's load fills with 255 and its drawing with the spots of
    // its choices: the civilizations from 1 to the aggressions' last, the count + the difficulties + 0x1a.
    let last = w.count + w.difficulties + 0x1A;
    let hit = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    if matches!(cx.ctx.function.as_str(), "player_setup_mouse_move" | "player_setup_left_down") {
        // The event's point is any in the window; its spot one of the screen's or 255, which the lists'
        // layout by the counts (player_setup_draw.cpp) would decide and the state does not lay out.
        let (x, y) = (cx.rng.randrange_to(SETUP_SCREEN.0), cx.rng.randrange_to(SETUP_SCREEN.1));
        let spot = if cx.rng.random() < 0.2 { 0xFF } else { cx.rng.randrange(1, last + 1) };
        hit_point(cx, hit, x, y, spot)?;
    } else {
        let jgl = word(cx, hit + 4);
        let fmt = word(cx, jgl + 0x18);
        cx.st.write(fmt, &d(8));
        let pixels = word(cx, jgl + 0x20);
        let spots: Vec<u8> = (0..0x100).map(|_| if cx.rng.random() < 0.2 { 0xFF } else { cx.rng.randrange(1, last + 1) as u8 }).collect();
        cx.st.write(pixels, &spots);
    }
    data.put(0x2B60, &read(cx, hit, SURFACE_SIZE));
    // The spot under the mouse: none (-1), a spot, or 255 off them, which the clicks keep (0x005838d6).
    let hovered = match cx.rng.randrange_to(5) {
        0 => -1,
        1 => 0xFF,
        _ => cx.rng.randrange(1, last + 1),
    };
    data.put(0x2E68, &d(hovered));
    // The player's civilization (random the count, else one a click on its spot chose), its choices, the
    // other players' civilizations and the open picker (none, -1).
    let civ = match cx.rng.randrange_to(4) {
        0 => w.count,
        _ => cx.rng.randrange(1, w.count),
    };
    data.put(0x2E18, &d(civ));
    let rules = cx.rng.randrange_to(438794);
    data.put(0x2E1C, &words(&[rules, cx.rng.randrange_to(w.difficulties), cx.rng.randrange_to(5), cx.rng.choice(&[0, 540, 1000])]));
    let victory = crate::player_setup::victory(cx);
    data.put(0x2E30, &words(&victory));
    data.put(0x2E64, &d(place_bytes(cx, &words(&w.civs))?));
    let players = w.map.min(w.count - 1) - 1;
    let open = if players > 0 && cx.rng.random() < 0.4 { cx.rng.randrange_to(players) } else { -1 };
    data.put(0x2E6C, &d(open));
    // The custom leader: each name its own or none, its gender and its 0xb4.
    let names: [(usize, &[u8]); 5] = [(0, b"Leader\0"), (0x20, b"Chief\0"), (0x38, b"Republic\0"), (0x60, b"Noun\0"), (0x88, b"Adj\0")];
    for (at, name) in names {
        data.put(0x2E70 + at, if cx.rng.random() < 0.5 { name } else { b"\0" });
    }
    data.put(0x2E70 + 0xB0, &words(&[cx.rng.randrange_to(2), cx.rng.randrange_to(2)]));
    let free = if cx.rng.random() < 0.5 {
        0
    } else {
        let bytes: Vec<u8> = (0..=w.count).map(|_| u8::from(cx.rng.random() < 0.8)).collect();
        place_bytes(cx, &bytes)?
    };
    data.put(0x6CA2C, &words(&[free, cx.rng.randrange_to(0x8000_0000)]));
    data.put(0x6CA28, &d(cx.rng.randrange_to(2) - 1));
    data.put(0x574, &d(cx.rng.randrange_to(0x1000_0000)));
    // The game's popup (get_popup_form's stub's), of its custom leader's names and its limits: its text's
    // slot; popup_show's stub writes its 0x1fd8.
    let script = if cx.ctx.function == "player_setup_command" { "limits_script" } else { "popup_text" };
    let vtable = table(cx, &[(0x170, script)])?;
    let popup = place(cx, 0x26B4)?;
    cx.st.write(popup, &d(vtable));
    cx.st.write(POPUP_FORM, &d(popup));
    setup_pickers(cx, data)?;
    // Its pickers' fields' jgl surfaces, whose height the open picker's list adds to (none, 0, or one).
    for k in 0..32usize {
        let jgl = if cx.rng.random() < 0.3 {
            0
        } else {
            let vtable = table(cx, &[(0xDC, "surface_height")])?;
            place_bytes(cx, &d(vtable))?
        };
        data.put(0x2F28 + 0x34D8 * k + 0x23D4, &d(jgl));
    }
    Ok(())
}

/// A picker of the player setup screen's (player-setup-picker): one of its other players', as its lists
/// made it (player_setup_fill_lists): its screen, its player, its place and size, and its choice (none, -1,
/// or a civilization, random or none).
fn player_setup_picker(cx: &mut Cx) -> R<i64> {
    let screen = player_setup(cx)?;
    let w = crate::player_setup::world(cx);
    let players = (w.map.min(w.count - 1) - 1).max(1);
    let k = cx.rng.randrange_to(players);
    let columns = (players - 1) / 8 + 1;
    let per_column = (players - 1) / columns + 1;
    let width = 0x111 / columns;
    let at = screen + 0x2F28 + 0x34D8 * k;
    let x = k / per_column * width + 0x295;
    let y = k % per_column * (0x140 / per_column) + 0x77;
    cx.st.write(at + 0x34BC, &words(&[screen, k, 0, x, y, width, 100]));
    let chosen = if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(w.count + 1) };
    cx.st.write(at + 0x1C, &d(chosen));
    Ok(at)
}

/// The player setup screen's drawing, input and pickers' slots (civ3/ui/player_setup_draw.cpp,
/// civ3/ui/player_setup_input.cpp).
const PLAYER_SETUP_SCREEN: &[&str] = &["player_setup_draw", "player_setup_draw_civilizations",
    "player_setup_draw_leader_title", "player_setup_draw_aggression", "player_setup_draw_difficulty",
    "player_setup_draw_all_random", "player_setup_draw_rules", "player_setup_mouse_move", "player_setup_left_down",
    "player_setup_right_down", "player_setup_key_down", "player_setup_command", "player_setup_name_leader",
    "player_setup_picker_open", "player_setup_picker_chosen"];

/// The player setup screen's lists, run and placing (civ3/ui/player_setup.cpp).
const PLAYER_SETUP_LISTS: &[&str] = &["player_setup_list_civs", "player_setup_make_civ_list", "player_setup_count_civs",
    "player_setup_read_rules", "player_setup_fill_lists", "player_setup_place_players", "player_setup_screen_run",
    "player_setup_animate", "player_setup_screen_destruct", "player_setup_delete", "player_setup_delete_from_surface"];

fn civilopedia(cx: &mut Cx) -> R<i64> {
    picture(cx)?;
    // The text files' key indexes (text_indexes, four of 0x124 bytes): none made, their counts 0, so that
    // the reading of the Civilopedia's text seeks its keys line by line.
    if let Some(indexes) = cx.places.get("text_indexes").copied() {
        for k in 0..TEXT_INDEXES {
            cx.st.write(indexes + TEXT_INDEX_SIZE * k + TEXT_INDEX_COUNT, &d(0));
        }
    }
    // Its scroll bars, in place: their vtables' 8 that shows them.
    let bar = table(cx, &[(0x8, "thiscall0")])?;
    for g in ["civilopedia_row_scroll", "civilopedia_column_scroll"] {
        cx.st.write(cx.places[g], &d(bar));
    }
    let mut data = Sparse::new(0x9200);
    data.put(0, &d(table(cx, &[(0x110, "window_run"), (0x124, "thiscall0")])?));
    // Its arrows' sprites (back, next and up: 0x3480, 0x3504 and 0x3588, 0x2c bytes apart), whose sizes
    // (0x18) its buttons are laid out by and a failed cut leaves as they were: none yet, or as the art
    // cuts them.
    for (at, size) in [(0x3480, [0x10, 0x18]), (0x3504, [0x10, 0x18]), (0x3588, [0x18, 0x10])] {
        for k in 0..3 {
            let size = if cx.rng.random() < 0.6 { size } else { [0, 0] };
            data.put(at + 0x2C * k + 0x18, &words(&size));
        }
    }
    let count: i64 = cx.rng.choice(&[0, 1, 3, 5]);
    // Its slots: the deleting destructor (0), which the clear calls, and two the screen's own calls.
    let entry_vtable = table(cx, &[(0x0, "thiscall1"), (0x8, "thiscall0"), (0x14, "thiscall0")])?;
    let mut entries = Sparse::new(4 * (count as usize + 1));
    for k in 0..count as usize + 1 {
        let mut e = Sparse::new(0x134);
        e.put(0, &d(entry_vtable));
        let key = cx.rng.choice(&KEYS);
        e.put(0x44, &[key, &[0]].concat());
        let name = NAMES[KEYS.iter().position(|k| *k == key).expect("a key of KEYS")];
        e.put(4, &[name, &[0]].concat());
        e.put(0x10c, &d(cx.rng.choice(&[0, 5, 6, 0xd, 0xe, 0xf, 0x10])));
        e.put(0x130, &[cx.rng.choice(&[0, 1, 0xff])]);
        e.put(0x131, &[cx.rng.randrange_to(2) as u8]);
        entries.put(4 * k, &d(place_sparse(cx, &e)?));
    }
    data.put(0x9070, &d(count));
    data.put(0x9178, &d(place_sparse(cx, &entries)?));
    data.put(0x360c, &d(cx.rng.choice(&[-1, 0, count])));
    for k in 0..0x11 {
        let row: Vec<i64> = (0..8).map(|_| cx.rng.randrange(-1, 4)).collect();
        data.put(0x3618 + 4 * k, &d(place_bytes(cx, &words(&row))?));
    }
    // The history: a step, or a next one too. It is never none once the Civilopedia was opened (the first
    // entry shown makes it, closing it keeps it), and an entry shown in a shown one walks it unchecked
    // (window_shown's stub answers either way).
    let n = cx.rng.choice(&[1, 2]);
    let mut steps = Vec::with_capacity(n);
    for _ in 0..n {
        steps.push(place(cx, 0x10)?);
    }
    for (i, a) in steps.iter().enumerate() {
        let previous = if i != 0 { steps[i - 1] } else { 0 };
        let next = steps.get(i + 1).copied().unwrap_or(0);
        let entry = cx.rng.randrange(-1, 3);
        let page = cx.rng.randrange_to(3);
        cx.st.write(*a, &words(&[previous, next, entry, page]));
    }
    data.put(0x6628, &d(steps[0]));
    data.put(0x68e4, &[cx.rng.randrange_to(2) as u8]);
    // Its surface (0x662c), which its reading sets up and fills: its jgl surface, whose fill (slot 0x44)
    // is a callback, as the first opening's set-up left it.
    let t = table(cx, &[(0x44, "thiscall2")])?;
    let mut jgl = d(t).to_vec();
    jgl.resize(0x40, 0);
    data.put(0x662C + 4, &d(place_bytes(cx, &jgl)?));
    // The files it read last: those pedia-file gives, which its reading keeps.
    data.put(0x574, b"none\0");
    data.put(0x9074, b"none\0");
    place_sparse(cx, &data)
}

fn records(cx: &mut Cx, base: &str) -> R<i64> {
    let (_, size, name_at, key_at) = *RECORDS.iter().find(|r| r.0 == base).unwrap();
    // The terrains are the game's 14, which the count of the entries assumes (it makes those up to 17). The
    // others are as many as one of the scenario files with the fewest has (the reading's work grows with
    // them), and their count says so.
    let n: i64 = if base == "pedia-terrains" {
        14
    } else {
        let (_, name, tag) = *COUNTS.iter().find(|c| c.0 == base).unwrap();
        let mut fewest: Vec<i64> = real_biq::counts(tag).to_vec();
        fewest.sort_unstable();
        fewest.dedup();
        fewest.truncate(2);
        if fewest.is_empty() {
            fewest.push(3);
        }
        let n = cx.rng.choice(&fewest);
        cx.st.write(cx.places[name], &d(n));
        n
    };
    let n = n as usize;
    let mut data = Sparse::new(size * n);
    let vtable = if base == "pedia-civilizations" {
        let mut bytes = vec![0; 0xc];
        bytes.extend_from_slice(&d(entry(cx, "civilization_name")));
        place_bytes(cx, &bytes)?
    } else {
        0
    };
    let terrains = real_biq::first_file_records("TERR");
    for k in 0..n {
        // A terrain record whole, conquests.biq's k'th as its reader leaves it (real_biq::terrain), which the
        // Civilopedia's terrain entry copies, its resources' bits its own.
        if base == "pedia-terrains" && k < terrains.len() {
            if let Some((mut rec, bits)) = real_biq::terrain(&terrains[k]) {
                let at = if bits.is_empty() { 0 } else { place_bytes(cx, &bits)? };
                rec[..12].copy_from_slice(&words(&[0, 0, at]));
                data.put(size * k, &rec);
            }
        }
        let name: &[u8] = cx.rng.choice(&[&b"Bronze Working"[..], b"Warrior", b"x"]);
        data.put(size * k + name_at, &[name, &[0]].concat());
        // A key, or none (empty), which the reading takes the invalid entry of the record for.
        let key: &[u8] = if cx.rng.random() < 0.7 { cx.rng.choice(&KEYS) } else { b"" };
        data.put(size * k + key_at, &[key, &[0]].concat());
        if base == "pedia-units" {
            data.put(size * k + 0xa0, &d(cx.rng.choice(&[-1, -1, 0])));
        }
        if base == "pedia-civilizations" {
            // The reader skips the barbarian record, then asks each civilization's name through slot 0xc. A
            // world containing only the barbarians never exercises either entry kind.
            data.put(size * k, &d(vtable));
        }
    }
    place_sparse(cx, &data)
}

fn pedia_file(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // The texts' file, then the icons': the ones it read last (none), which its reading keeps, or the
    // install's Civilopedia (PEDIA, at the test's run, never committed) and another, which it reads.
    if let Some(read) = cx.ctx.get::<PediaRead>().map(|r| r.0) {
        return string(cx, if read { b"i.txt" } else { b"none" });
    }
    // Few states read it: a reading looks each concept up through the whole file, hundreds of millions of
    // blocks.
    let mut e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[60.0, 1.0, 10.0, 10.0, 10.0]),
    };
    if e == 1 && edge.is_some() && cx.rng.random() >= 0.05 {
        e = 0;
    }
    let pedia = PEDIA.get().and_then(|p| p.as_ref());
    let read = e == 1 && pedia.is_some();
    cx.ctx.set(PediaRead(read));
    if read {
        let pedia = pedia.unwrap();
        cx.st.write_file_shared(BIG + PEDIA_AT, &pedia.link, pedia.text.clone());
        let fs = one_file(PEDIA_TEXTS, BIG + PEDIA_AT, pedia.text.len() as i64, true, false, false);
        let at = place_bytes(cx, &fs)?;
        cx.st.write(FS_PTR, &d(at));
    }
    string(cx, if read { PEDIA_TEXTS } else { b"none" })
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "world-setup" => {
            // The world seed's name (conquests.ini's WorldSeedName, game.h's NewGame seed_name), which the
            // screen shows with a seed: none, or a short one.
            if let Some(new_game) = cx.places.get("new_game").copied() {
                let name: &[u8] = cx.rng.choice(&[&b""[..], b"", b"Pangaea", b"1234"]);
                cx.st.write(new_game + NEW_GAME_SEED_NAME, &ljust(name, 10));
            }
            int(world_setup(cx)?)
        }
        "world-setup-surface" => int(world_setup(cx)? + 0x274),
        "setup-point-x" | "setup-point-y" => {
            let p = cx.ctx.get::<SetupPoint>().copied().expect("a setup screen's point needs its screen before it");
            int(if base == "setup-point-x" { p.0 } else { p.1 })
        }
        // Its place on main_menu_new_game's stack before its constructor, which only that calls (0x0054ea95
        // in the original): what the stack held.
        "world-setup-memory" => int(place(cx, 0x3c34)?),
        "player-setup" => int(player_setup(cx)?),
        "player-setup-surface" => int(player_setup(cx)? + 0x274),
        "player-setup-picker" => int(player_setup_picker(cx)?),
        // Its history's steps are allocated unchecked, as the interface's hold of allocations says of all of these.
        "civilopedia" => int(civilopedia(cx)?),
        "setup-leaders" => {
            let mut lead = Sparse::new(LEAD_SIZE);
            lead.put(4, &d(edge_or_randrange(cx, edge, 2) as i64));
            let name: &[u8] = cx.rng.choice(&[&b"Abraham Lincoln"[..], b"x", b""]);
            lead.put(0xc, &[name, &[0]].concat());
            lead.put(0x38, &d(cx.rng.randrange_to(2)));
            lead.put(0x40, &d(cx.rng.choice(&[-2, -2, 0, 3, 7])));
            int(place_sparse(cx, &lead)?)
        }
        "setup-human-leader" => {
            let e = edge_or_randrange(cx, edge, 2);
            int([-1, 0][e] & M32)
        }
        "main-loop" => {
            reached(cx, "s0", "prepare_start passes loaded=1 after successfully loading a saved game (turn_loop.cpp)");
            reached(cx, "g:new_game+4", "the preferences screen can turn the credits/menu music bit 8 off");
            reached(cx, "g:mp_join_direct", "two adjacent bool bytes: direct join at byte 0, pending join at byte 1");
            ui::popup_form(cx)?;
            cx.st.write(GAME_QUIT_AT, &d(cx.places["quit_game"]));
            cx.st.write(GAME_JOIN_AT, &d(cx.places["mp_join_pending"]));
            let backs = cx.rng.randrange_to(4);
            cx.st.write(GAME_QUIT_MARK, &d(GAME_QUIT_MAGIC + backs));
            // WinMain's GameSpy Arcade +name/+room/+type options fill these zero-initialized globals before a
            // pending join copies them.
            for (name, address, text) in [("mp_join_name", 0xB42724, &b"Player"[..]), ("mp_join_address", 0xB42828, &b"Civilization game"[..])] {
                let at = cx.places.get(name).copied().unwrap_or(address);
                cx.st.write(at, &ljust(text, 0x104));
            }
            let at = cx.places.get("mp_join_type").copied().unwrap_or(0xB4292C);
            cx.st.write(at, &d(0));
            // These preferences select real startup paths absent from the general INI world's keys: the
            // default-rules choice and opening sound on entry to multiplayer.
            let profile = read32(cx.st, FS_PTR) + FS_PROFILE;
            if cx.rng.random() < 0.5 {
                let bytes = [ljust(b"GrandChoice", PROFILE_KEY as usize), ljust(b"3419", PROFILE_VALUE as usize)].concat();
                cx.st.write(profile, &bytes);
            }
            if cx.rng.random() < 0.5 {
                let bytes = [ljust(b"NoSound", PROFILE_KEY as usize), ljust(b"1", PROFILE_VALUE as usize)].concat();
                cx.st.write(profile + PROFILE_ENTRY, &bytes);
            }
            int(match edge {
                Some(e) => e as i64,
                None => i64::from(cx.rng.random() < 0.2),
            })
        }
        "title-art" => {
            picture(cx)?;
            let e = edge_or_randrange(cx, edge, 2);
            int(if e != 0 { cx.places["popup_background_surface"] } else { 0 })
        }
        "pedia-row" => int(match edge {
            Some(e) => PEDIA_ROWS[e],
            None => cx.rng.randrange_to(8),
        }),
        "pedia-kind" => int(match edge {
            Some(e) => PEDIA_KINDS[e],
            None => cx.rng.randrange_to(0x11),
        }),
        "pedia-name" => {
            let mut names = NAMES.to_vec();
            names.push(b"Iron Working");
            let name = cx.rng.choice(&names);
            int(string(cx, name)?)
        }
        // A place holding an entry, as qsort passes the order's comparison two of the entries' array: an
        // entry of its own, its name with the German letters the order spells out and an article it drops,
        // or not, and a key.
        "pedia-sort-entry" => {
            let names: [&[u8]; 9] = [
                b"Bronze Working", b"THE WHEEL", b"The Pyramids", b"Stra\xdfe", b"K\xe4se", b"K\xf6ln", b"M\xfcnchen",
                b"Kase", b"",
            ];
            let keys: [&[u8]; 4] = [b"TECH_Bronze_Working", b"PRTO_Warrior", b"tech_bronze_working", b""];
            let mut e = Sparse::new(0x134);
            let name = cx.rng.choice(&names);
            e.put(4, &[name, &[0]].concat());
            let key = cx.rng.choice(&keys);
            e.put(0x44, &[key, &[0]].concat());
            let entry = place_sparse(cx, &e)?;
            int(place_bytes(cx, &d(entry))?)
        }
        "pedia-key" => {
            let mut keys = KEYS.to_vec();
            keys.push(b"NONE");
            let key = cx.rng.choice(&keys);
            int(string(cx, key)?)
        }
        "pedia-file" => int(pedia_file(cx, edge)?),
        "pedia-entries" => int(pedia_entries(cx, edge)?),
        "pedia-link" => {
            // A link the game passes: none (-1, a picker's choice before one), or one of the entries, as
            // civilopedia_link gives them (its table holds entries' indexes).
            let count = cx.ctx.get::<PediaEntries>().expect("a pedia-link needs pedia-entries before it").0;
            int(match edge {
                Some(0) => -1,
                Some(_) => count - 1,
                None => cx.rng.randrange(-1, count),
            })
        }
        _ => int(records(cx, base)?),
    }
}

/// The count of the entries pedia-entries made, for pedia-link.
struct PediaEntries(i64);

/// The Civilopedia's entries as its reading makes them (civilopedia_read, 0x004c9930): each of a kind
/// (Civilopedia::Kind) and its record's index in the scenario, or -1 for a section's head and the invalid
/// entry; at least the 17 sections' heads.
fn pedia_entries(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let count: i64 = match edge {
        Some(_) => 17,
        None => cx.rng.choice(&[17, 18, 40, 300]),
    };
    let mut entries = Sparse::new(4 * count as usize);
    for k in 0..count as usize {
        let mut e = Sparse::new(0x134);
        let kind = if k < 17 { 0xD } else { cx.rng.choice(&[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xA, 0xB, 0xC, 0x10]) };
        let record = if matches!(kind, 0xD | 0x10) { -1 } else { cx.rng.randrange_to(83) };
        e.put(0x10C, &words(&[kind, record]));
        entries.put(4 * k, &d(place_sparse(cx, &e)?));
    }
    let mut data = Sparse::new(0x917C);
    data.put(0x9070, &d(count));
    data.put(0x9178, &d(place_sparse(cx, &entries)?));
    cx.ctx.set(PediaEntries(count));
    place_sparse(cx, &data)
}

fn kinds() -> Vec<KindDecl> {
    let screen = &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "art_size"];
    let mut out = vec![
        kind("world-setup", 5, &common::distinct(&[screen, drawing::GUEST_NAMES].concat())).wide(),
        KindDecl::new("world-setup-memory", 1).wide(),
        KindDecl::new("setup-point-x", 1),
        KindDecl::new("setup-point-y", 1),
        kind("world-setup-surface", 1, &common::distinct(&[screen, drawing::GUEST_NAMES].concat())).wide(),
        kind("player-setup", 5, &common::distinct(&[screen, drawing::GUEST_NAMES, &["surface_height", "popup_text", "limits_script", "window_run"]].concat())).wide(),
        kind("player-setup-surface", 1, &common::distinct(&[screen, drawing::GUEST_NAMES].concat())).wide(),
        kind("player-setup-picker", 5, &common::distinct(&[screen, drawing::GUEST_NAMES, &["surface_height", "popup_text", "limits_script", "window_run"]].concat())).wide(),
        kind("civilopedia", 5, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "art_size"]).wide(),
        KindDecl::new("pedia-key", 5),
        KindDecl::new("pedia-sort-entry", 1),
        KindDecl::new("pedia-name", 5),
        KindDecl::new("pedia-file", 5),
        KindDecl::new("pedia-row", PEDIA_ROWS.len() as i64),
        KindDecl::new("pedia-kind", PEDIA_KINDS.len() as i64),
        KindDecl::new("pedia-entries", 1).wide(),
        KindDecl::new("pedia-link", 2),
        KindDecl::new("setup-leaders", 2),
        KindDecl::new("setup-human-leader", 2),
        kind("main-loop", 2, &["thiscall0", "thiscall1", "popup_text"]),
        kind("title-art", 2, &["art_size"]),
    ];
    for (base, ..) in RECORDS {
        out.push(if base == "pedia-civilizations" { kind(base, 5, &["civilization_name"]) } else { KindDecl::new(base, 5) });
    }
    out
}

pub fn module() -> Module {
    let mut m = common::module("front_end", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.init = Some(pedia_text);
    m
}
