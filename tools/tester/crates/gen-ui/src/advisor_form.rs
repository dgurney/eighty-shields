//! The advisors' form with its tabs (civ3/ui/advisors_form.cpp) and the class the advisors derive
//! from (civ3/ui/advisor_base.cpp).
//!
//! - advisors-window: the form as its constructor (0x0049ddf0) makes it: the six screens and two empty
//!   places, the one shown of the six, as nothing but advisors_open (constants 0 to 5), the tabs and
//!   F1 to F6 set it; a tab under the mouse or none; a key left for later;
//! - advisor-self: an advisor's screen: its fade by steps of 0x33 from 0 (advisor_poll), and the
//!   advisor it is, the same at each call as a class's slot is;
//! - advisors-map-view: the form's map view (0x41e0), its buffers as its drawing leaves them;
//! - tab-x, tab-y, box-x, box-y: the mouse, over the tabs or the word box or elsewhere.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::game_place;
use civ3_gen::state::Sparse;
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_world::files::one_file;
use crate::advisors::LABELS_PATH;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

const ADVISORS: i64 = 0x009AFD98;
const ADVISOR_WORDS: i64 = 0x0074A810;
const PLAYERS_ERA: i64 = 0x00A52F8C;
const PLAYER_SIZE: i64 = 0x20E4;
const PEDIA_ENTRIES: i64 = 0x009F1768;

const SCREENS: usize = 0x574;
const TAB_NAMES: i64 = 0x594;
const CURRENT: usize = 0x2510;
const HOVERED: usize = 0x2514;
const MOOD: usize = 0x2518;
const KEY_AFTER: usize = 0x251C;
const MAP_VIEW: usize = 0x41E0;
const FORM_SIZE: usize = MAP_VIEW + 0x900;

const FADE: usize = 0x578;
const FADING: usize = 0x57C;
const FADED_AT: usize = 0x574;
const SAID_AT: usize = 0x5AC;
const MOUSE_AWAY: usize = 0x5B4;
// Where the callback advisor_own_kind holds the advisor it is, past the base class's members.
const OWN_KIND: usize = 0x5BC;
const ADVISOR_SIZE: usize = 0x5C0;

// What a window's frame leaves in it, by window_create's arguments (0x0049dba1): its place on the
// screen centred at 1024 by 768.
fn window_place(cx: &mut Cx, data: &mut Sparse) -> (i64, i64) {
    let left = cx.rng.choice(&[0, 0, 88, 288]);
    let top = cx.rng.choice(&[0, 0, 48, 216]);
    data.put(0x1AC, &words(&[left, top, left + 1024, top + 768]));
    data.put(0x1BC, &words(&[0, 0, 1024, 768]));
    data.put(0x9C, &d(0));
    data.put(0x130, &d(0));
    (left, top)
}

fn window(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "thiscall3"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    let (left, top) = window_place(cx, &mut data);
    let screen = table(cx, &[
        (0x4, "thiscall1"),
        (0x8, "thiscall0"),
        (0x64, "thiscall3"),
        (0x6C, "thiscall2"),
        (0x74, "thiscall2"),
        (0x80, "thiscall2"),
        (0x8C, "advisor_screen_key"),
        (0x118, "thiscall0"),
        (0x124, "thiscall0"),
        (0x178, "thiscall0"),
        (0x17C, "thiscall0"),
    ])?;
    for k in 0..6 {
        let at = place_bytes(cx, &[0; 0x280])?;
        cx.st.write(at, &d(screen));
        // The form gives its screens its rectangle (0x0049dc4a).
        cx.st.write(at + 0x1AC, &words(&[left, top, left + 1024, top + 768]));
        data.put(SCREENS + 4 * k, &d(at));
    }
    // The constructor leaves the last two empty (0x0049df06, 0x0049df3e), and nothing fills them.
    data.put(SCREENS + 24, &words(&[0, 0]));
    data.put(CURRENT, &d(cx.rng.randrange_to(6)));
    data.put(HOVERED, &d(cx.rng.randrange(-1, 6)));
    data.put(MOOD, &d(cx.rng.randrange_to(4)));
    data.put(KEY_AFTER, &d(cx.rng.choice(&[0, 0, 0x76, 0x7A])));
    // Its map view's tile buffers, none until it first draws (0x00578000 frees them).
    data.put(MAP_VIEW + 0x840, &words(&[0, 0]));
    let at = place_sparse(cx, &data)?;
    // The tooltips' words are the global form's own (0x009b032c, 0x009b0944), and what picks its
    // pictures: the science advisor's page (the entry's global) and the era.
    for k in 0..7 {
        let name = format!("Tab{k}\0");
        cx.st.write(game_place(ADVISORS + TAB_NAMES + 0x104 * k), name.as_bytes());
    }
    for p in 0..32 {
        let era = cx.rng.randrange_to(4);
        cx.st.write(game_place(PLAYERS_ERA + PLAYER_SIZE * p), &d(era));
    }
    Ok(at)
}

fn advisor(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(ADVISOR_SIZE);
    data.put(0, &d(table(cx, &[(0x124, "thiscall0"), (0x170, "advisor_own_kind")])?));
    data.put(FADED_AT, &d(cx.rng.choice(&[0, 1000, 0x7000_0000])));
    data.put(FADE, &d(0x33 * cx.rng.randrange_to(5)));
    data.put(FADING, &[cx.rng.randrange_to(2) as u8]);
    data.put(SAID_AT, &d(cx.rng.choice(&[0, 1000, 0x7000_0000])));
    data.put(MOUSE_AWAY, &d(cx.rng.choice(&[0, -1])));
    data.put(OWN_KIND, &d(cx.rng.randrange_to(7)));
    let at = place_sparse(cx, &data)?;
    for k in 0..6 {
        let word = format!("Word of advisor {k}\0");
        cx.st.write(game_place(ADVISOR_WORDS + 0x108 + 0x100 * k), word.as_bytes());
    }
    Ok(at)
}

// A science advisor (0x005a3070's class): the base class's, and its arrows, the players listed and
// the first of them shown, as its show lists them (at most 31) and its arrows turn them by one.
fn science(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(0x2620);
    data.put(0, &d(table(cx, &[(0x124, "thiscall0"), (0x170, "advisor_own_kind")])?));
    let arrow = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    data.put(0x1800, &d(arrow));
    data.put(0x1ED4, &d(arrow));
    data.put(FADED_AT, &d(0));
    data.put(FADE, &d(0));
    data.put(FADING, &[0]);
    data.put(OWN_KIND, &d(5));
    // Its form's jgl surface: its colour key, its size and its lines.
    let surface = table(cx, &[(0x64, "thiscall6"), (0xC0, "surface_color_key"), (0xD8, "surface_width"), (0xDC, "surface_height")])?;
    let jgl = place_bytes(cx, &[0; 0x10])?;
    cx.st.write(jgl, &d(surface));
    data.put(0x278, &d(if cx.rng.random() < 0.9 { jgl } else { 0 }));
    let count = cx.rng.randrange_to(32);
    let first = cx.rng.randrange_to((count - 7).max(1));
    data.put(0x25B4, &d(0x8000_24A5u32 as i64));
    data.put(0x25DC, &[first as u8, 0, count as u8, 0]);
    for k in 0..4 {
        let text = format!("Arrow {k}\0");
        data.put(0x13F0 + 0x104 * k, text.as_bytes());
    }
    let at = place_sparse(cx, &data)?;
    for k in 0..6 {
        let word = format!("Word of advisor {k}\0");
        cx.st.write(game_place(ADVISOR_WORDS + 0x108 + 0x100 * k), word.as_bytes());
    }
    Ok(at)
}

// The demographics screen over a world's cities (a trader-screen before it, as an advisor's quip's): what the
// statistics read of those, and the screen's own, as its open leaves them (0x004fd030, 0x004fd3f0).
fn demographics(cx: &mut Cx) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("demographics needs a trader-screen before it").clone();
    for city in &q.cities {
        let size = cx.rng.randrange(1, 30);
        cx.st.write(*city + 0x138, &d(size));
        let food = cx.rng.randrange_to(40);
        cx.st.write(*city + 0x40, &d(food));
        let yields = [cx.rng.randrange(-6, 30), cx.rng.randrange(0, 80), cx.rng.randrange(0, 200)];
        cx.st.write(*city + 0x250, &words(&yields));
        let resources = cx.rng.randrange_to(0x100);
        cx.st.write(*city + 0x9C, &d(resources));
        cx.st.write(*city + 0x1E0, b"Carthage\0");
    }
    // The players' military units (player.h, 0x190), and buildings that teach and that heal: the BLDG
    // records' characteristics' 0x20, with 4 or 8 or neither, and flags' 0x200, 0x800 and 0x1000 and
    // wonder flags' 0x200, each now and then.
    for p in 0..32 {
        let v = cx.rng.choice(&[0, 1, 4, 12, 40, 150]);
        cx.st.write(cx.places["players"] + invariants::PLAYER_SIZE * p + 0x190, &d(v));
    }
    if q.buildings_at != 0 {
        for b in 0..q.n {
            let rec = q.buildings_at + 0x110 * b;
            let characteristics = read32(cx.st, rec + 0xF0) & !0x2C | cx.rng.choice(&[0, 0x20, 0x24, 0x28]);
            cx.st.write(rec + 0xF0, &d(characteristics));
            let flags = read32(cx.st, rec + 0xEC) & !0x1A00 | cx.rng.choice(&[0, 0x200, 0x800, 0x1000]);
            cx.st.write(rec + 0xEC, &d(flags));
            let wonder = read32(cx.st, rec + 0xF8) & !0x200 | cx.rng.choice(&[0, 0x200]);
            cx.st.write(rec + 0xF8, &d(wonder));
        }
    }
    // The Civilopedia's entries (its 0x9178), each wonder's icon drawn through its slot 0x10 (0x004fda9e): as
    // many as civilopedia_link's stub answers.
    let icon = place_bytes(cx, &[0; 0x10])?;
    write_table(cx, icon, &[(0x10, "thiscall3")])?;
    let icons: Vec<i64> = vec![icon; 0x400];
    let table_at = place_bytes(cx, &words(&icons))?;
    cx.st.write(game_place(PEDIA_ENTRIES), &d(table_at));
    let mut data = Sparse::new(0x2630);
    if cx.ctx.function == "demographics_show" {
        // Its window's slots and place, as the advisors' form's (window): the modal loop (0x110) that its
        // show runs, and the labels' file with its #DEMO_WIN, which its show reads.
        data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "thiscall3"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
        window_place(cx, &mut data);
        let mut labels = b"#DEMO_WIN\r\n".to_vec();
        for k in 0..25 {
            labels.extend_from_slice(format!("Label{k}\r\n").as_bytes());
        }
        let text = place_bytes(cx, &labels)?;
        let fs = place_bytes(cx, &one_file(LABELS_PATH, text, labels.len() as i64, true, false, false))?;
        cx.st.write(FS_PTR, &d(fs));
        // The right-click menu, which the show dismisses in a network game where it is open (its style's
        // bit 1, of a window of its own): the end of its modal run, then its close.
        let menu = cx.places["right_click_menu"];
        write_table(cx, menu, &[(0x114, "thiscall0")])?;
        cx.st.write(menu + 0xA0, &d(cx.rng.choice(&[0, 1])));
        cx.st.write(menu + 0x130, &d(0));
    } else {
        data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x114, "thiscall0")])?));
    }
    // Its background, which a key deletes (slot 0), and which is there unless the heap ran out.
    let sprite = place_bytes(cx, &[0; 0x2C])?;
    write_table(cx, sprite, &[(0, "thiscall1")])?;
    data.put(0x574, &d(if cx.rng.random() < 0.9 { sprite } else { 0 }));
    for k in 0..25 {
        let text = format!("Label{k}\0");
        data.put(0x578 + 0x104 * k, text.as_bytes());
    }
    // The five largest cities' ids, or -1 where there are fewer.
    for k in 0..5 {
        let id = if cx.rng.random() < 0.8 { q.listed.get(k).copied().unwrap_or(-1) } else { -1 };
        data.put(0x1EDC + 4 * k, &d(id));
    }
    let button = table(cx, &[(0x124, "thiscall0")])?;
    data.put(0x1F5C, &d(button));
    let surface = table(cx, &[(0x48, "thiscall3")])?;
    let jgl = place_bytes(cx, &[0; 0x10])?;
    cx.st.write(jgl, &d(surface));
    data.put(0x278, &d(if cx.rng.random() < 0.9 { jgl } else { 0 }));
    place_sparse(cx, &data)
}

/// Near the range half the time, on its edges now and then, else anywhere on a screen.
fn coordinate(cx: &mut Cx, lo: i64, hi: i64, most: i64) -> i64 {
    match cx.rng.randrange_to(8) {
        0 => cx.rng.choice(&[lo - 1, lo, hi, hi + 1]),
        1 | 2 | 3 => cx.rng.randrange(lo, hi + 1),
        4 => -1,
        _ => cx.rng.randrange(0, most),
    }
}

/// The form's map view as its drawing leaves it (0x005782c8 to 0x005783da): its tiles' buffer
/// (0x840), a dword per tile, or none, and its array of rows (0x844), one of 0x18 bytes per tile
/// with new[]'s count before it, each row's block at 8 or none, or none. The map's tiles are its
/// width times its height, of even sizes from the new game's set-up's 16 up; the smaller maps'
/// here, which keep each state's calls of the rows' destructor few.
fn map_view(cx: &mut Cx) -> R<i64> {
    let at = window(cx)? + MAP_VIEW as i64;
    let tiles = 2 * cx.rng.randrange(8, 17) * 2 * cx.rng.randrange(8, 17);
    let buffer = if cx.rng.random() < 0.8 { place_bytes(cx, &[0; 16])? } else { 0 };
    let rows = if cx.rng.random() < 0.8 {
        let array = place_bytes(cx, &vec![0; 4 + 0x18 * tiles as usize])?;
        cx.st.write(array, &d(tiles));
        for k in 0..tiles {
            let block = if cx.rng.random() < 0.5 { place_bytes(cx, &[0; 8])? } else { 0 };
            cx.st.write(array + 4 + 0x18 * k + 8, &d(block));
        }
        array + 4
    } else {
        0
    };
    cx.st.write(at + 0x840, &words(&[buffer, rows]));
    Ok(at)
}

fn value(cx: &mut Cx, base: &str) -> R<Val> {
    match base {
        "advisors-window" => int(window(cx)?),
        "advisor-self" => int(advisor(cx)?),
        // The thunks' this, the form's surface (0x274).
        "advisors-surface" => int(window(cx)? + 0x274),
        "advisor-surface" => int(advisor(cx)? + 0x274),
        "advisors-map-view" => int(map_view(cx)?),
        "science-self" => int(science(cx)?),
        "science-surface" => int(science(cx)? + 0x274),
        "demographics-self" => int(demographics(cx)?),
        "demographics-surface" => int(demographics(cx)? + 0x274),
        "tab-x" => int(coordinate(cx, 4, 0x44, 1024)),
        "tab-y" => int(coordinate(cx, 0xF2, 0x266, 768)),
        "box-x" => int(coordinate(cx, 0x32C, 0x3EA, 1024)),
        "box-y" => int(coordinate(cx, 0x75, 0xEF, 768)),
        _ => panic!("advisor_form: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("advisors-window", 1, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "advisor_screen_key"]).wide(),
        kind("advisor-self", 1, &["thiscall0", "advisor_own_kind"]),
        kind("advisors-surface", 1, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "advisor_screen_key"]).wide(),
        kind("advisor-surface", 1, &["thiscall0", "advisor_own_kind"]),
        kind("advisors-map-view", 1, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "advisor_screen_key"]).wide(),
        kind("science-self", 1, &["thiscall0", "thiscall1", "thiscall6", "advisor_own_kind"]),
        kind("science-surface", 1, &["thiscall0", "thiscall1", "thiscall6", "advisor_own_kind"]),
        kind("demographics-self", 1, &["thiscall0", "thiscall1", "thiscall3"]).wide(),
        kind("demographics-surface", 1, &["thiscall0", "thiscall1", "thiscall3"]).wide(),
        KindDecl::new("tab-x", 1),
        KindDecl::new("tab-y", 1),
        KindDecl::new("box-x", 1),
        KindDecl::new("box-y", 1),
    ];
    common::module("advisor_form", kinds, |cx, k: &Kind, _| {
        begin(cx, k);
        value(cx, k.base)
    })
}
