//! The wonders screen and the wonder splash (civ3/ui/advisor_wonders.cpp).
//!
//! - wonders-screen: the screen of a city-world: its vtable's slots, its surface's jgl surface or none,
//!   its scroll bar's, its texts, its page's boxes and the wonders they show, the row it is at and the
//!   first row shown; the world's cities with what their rows read (a name, an order, the years they built
//!   each building in), the players' eras, races and contacts, and the buildings' art (improvement_art);
//! - wonders-splash: the splash of such a world, its fade from none to whole and past it, its picture, its
//!   text and its building;
//! - wonders-part: the same screen's surface, which its second vtable's methods are called on;
//! - wonders-player, wonders-building: a player of the world, and a BLDG record of it, as the screen's fill
//!   passes them;
//! - wonders-x, wonders-y: a place on the screen, mostly in one of its boxes.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::consts::ART_SIZE;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::city_queries::{CityQuery, PLAYERS};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_world::files::one_file;
use crate::advisors::LABELS_PATH;

use crate::city_screen::small_numbers;

// The screen's button at 0x1f54 is its last member, 0x6d4 bytes.
const FORM_SIZE: usize = 0x2640;
const SURFACE: usize = 0x274;
const SCROLL: usize = 0x5F8;
const BOXES: usize = 0x19B8;
const TEXTS: [usize; 5] = [0x1A18, 0x1B1C, 0x1C20, 0x1D24, 0x1E28];
const TOP: usize = 0x1F2C;
const COUNT: usize = 0x1F30;
const SHOWN: usize = 0x1F34;
const HAND: usize = 0x1F50;

const SPLASH_SIZE: usize = 0x1B70;
const SPLASH_BACK: usize = 0x574;
const SPLASH_PICTURE: usize = 0x578;
const SPLASH_TEXT: usize = 0x600;
const SPLASH_BUILDING: usize = 0x700;
const SPLASH_DONE: usize = 0x708;
const SPLASH_FADE: usize = 0x70C;
const SPLASH_BOX: usize = 0x1B5C;

const CITY_ORDER: i64 = 0x4C;
const CITY_BUILT: i64 = 0xC4;
const CITY_NAME: i64 = 0x1E0;
const PLAYER_ERA: i64 = 0xF4;
const LIST_LAST: i64 = 0x10;

/// Where the form's page's boxes are, for the places.
struct Boxes(Vec<[i64; 4]>);

fn q(cx: &Cx) -> CityQuery {
    cx.ctx.get::<CityQuery>().expect("the wonders' kinds need a city-world").clone()
}

/// What the screen's rows read of the world: each city's name, order and the years it built each building
/// in; the players' eras, races and contacts, and the buildings' art, read by the art's path. The list's
/// last slot holds a city, as the row's walk may end on it.
fn world(cx: &mut Cx) -> R<()> {
    let w = q(cx);
    small_numbers(cx, &w);
    // A row needs a city to name: its two calls (0x005d0be5, 0x005d0c56) follow player_has_wonder and
    // player_building_wonder, which each found a city in the list.
    if w.listed.is_empty() {
        return Err(GenError::NoRoom("a world with no city".to_owned()));
    }
    for (k, city) in w.cities.clone().iter().enumerate() {
        let name = format!("City{k}\0");
        cx.st.write(*city + CITY_NAME, name.as_bytes());
        let building = cx.rng.randrange_to(w.n);
        let order = cx.rng.choice(&[0, 1, 1, 2]);
        let id = if order == 1 { building } else { 0 };
        cx.st.write(*city + CITY_ORDER, &words(&[id, order]));
        let mut years = Vec::with_capacity(12 * w.n as usize);
        for _ in 0..w.n {
            let year = cx.rng.choice(&[-4000, -1, 0, 1, 950, 2050]);
            years.extend_from_slice(&words(&[year, 0, 0]));
        }
        let at = place_bytes(cx, &years)?;
        cx.st.write(*city + CITY_BUILT, &d(at));
    }
    cx.st.write(cx.places["city_list"] + LIST_LAST, &d(*w.listed.last().unwrap()));
    let players = cx.places["players"];
    let m = invariants::contacts(cx.rng, &mut |_| 0, 0.75, invariants::PLAYERS);
    for (p, row) in m.iter().enumerate() {
        cx.st.write(players + invariants::PLAYER_SIZE * p as i64 + invariants::PLAYER_CONTACT, &words(row));
    }
    for p in 0..PLAYERS {
        let era = cx.rng.randrange_to(4);
        cx.st.write(players + invariants::PLAYER_SIZE * p + PLAYER_ERA, &d(era));
        let race = cx.rng.randrange_to(8);
        cx.st.write(players + invariants::PLAYER_SIZE * p + invariants::PLAYER_RACE, &d(race));
    }
    // The art's records, 0x40 bytes each: its kind at 0, its names by era at 0x38 and 0x3c.
    let name = string(cx, b"art\\wonder.pcx")?;
    let names = place_bytes(cx, &words(&[name, name, name, name]))?;
    let mut art = Sparse::new(0x40 * w.n as usize);
    for b in 0..w.n as usize {
        art.put(0x40 * b, &d(cx.rng.randrange_to(2)));
        art.put(0x40 * b + 0x38, &words(&[names, names]));
    }
    let at = place_sparse(cx, &art)?;
    cx.st.write(cx.places["improvement_art"], &d(at));
    // The picture that pcx_read's stub gives.
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[22, 50, 100, 200])));
    Ok(())
}

fn jgl_surface(cx: &mut Cx) -> R<i64> {
    let t = table(cx, &[(0x48, "thiscall3"), (0xC0, "surface_color_key")])?;
    let mut bytes = d(t).to_vec();
    bytes.resize(0x40, 0);
    place_bytes(cx, &bytes)
}

fn screen(cx: &mut Cx) -> R<i64> {
    world(cx)?;
    let w = q(cx);
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    let jgl = if cx.rng.random() < 0.1 { 0 } else { jgl_surface(cx)? };
    data.put(SURFACE + 4, &d(jgl));
    data.put(SCROLL, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
    if ["wonders_screen_show", "wonders_screen_set_up"].contains(&cx.ctx.function.as_str()) {
        // Its modal loop, which keeps a key now and then (wonders_run); its button's vtable (its opening and
        // closing); and the right-click menu as the game made it (a window whose slot 0x114 ends its modal
        // run), which the show dismisses in a network game.
        data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x110, "wonders_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
        data.put(0x1F54, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
        // Its window's place, as the advisors' form's (advisor_form.rs's window_place).
        let left = cx.rng.choice(&[0, 0, 88, 288]);
        let top = cx.rng.choice(&[0, 0, 48, 216]);
        data.put(0x1AC, &words(&[left, top, left + 1024, top + 768]));
        data.put(0x1BC, &words(&[0, 0, 1024, 768]));
        data.put(0x9C, &d(0));
        data.put(0x130, &d(0));
        let menu = table(cx, &[(0x114, "thiscall0")])?;
        cx.st.write32(cx.places["right_click_menu"], menu);
        // The labels' file, its #WONDER_WIN with the screen's five lines mostly, or a mod's without it.
        let mut labels = b"#OTHER
Not these
".to_vec();
        if cx.rng.random() < 0.8 {
            labels.extend_from_slice(b"#WONDER_WIN
");
            for k in 0..5 {
                labels.extend_from_slice(format!("Label{k}\r\n").as_bytes());
            }
        }
        let text = place_bytes(cx, &labels)?;
        let fs = place_bytes(cx, &one_file(LABELS_PATH, text, labels.len() as i64, true, false, false))?;
        cx.st.write(FS_PTR, &d(fs));
        // Its text reader reads the file through the stdio world, whose code allocates its buffers unchecked:
        // no allocation fails (make_args, "Nor in the states of a kind that says the game would crash on one").
        cx.ctx.allocations_hold = true;
    }
    for (k, at) in TEXTS.into_iter().enumerate() {
        data.put(at, format!("Text{k}\0").as_bytes());
    }
    // The page's boxes, as the art's load lays them, and the wonders of those it shows: none (-1) past the
    // list, or a building, the first (0) among them, which no click opens.
    let mut boxes = Vec::new();
    for k in 0..6i64 {
        let (x, y) = (0x68 + 0x192 * (k % 2), 0x64 + 0xCA * (k / 2));
        let b = [x, y, x + 0x172, y + 0xBC];
        data.put(BOXES + 16 * k as usize, &words(&b));
        boxes.push(b);
        let building = cx.rng.randrange_to(w.n);
        let shown = cx.rng.choice(&[-1, 0, building, building]);
        data.put(SHOWN + 4 * k as usize, &d(shown));
    }
    cx.ctx.set(Boxes(boxes));
    // The rows so far, and the first of the page, up to its last.
    let count = cx.rng.choice(&[0, 1, 5, 6, 7, 8, 13, 20]);
    let top = if count > 6 { cx.rng.randrange_to((count - 7) / 2 + 2) } else { 0 };
    data.put(COUNT, &d(count));
    data.put(TOP, &d(top));
    data.put(HAND, &[cx.rng.randrange_to(2) as u8]);
    place_sparse(cx, &data)
}

fn splash(cx: &mut Cx) -> R<i64> {
    let w = q(cx);
    small_numbers(cx, &w);
    let mut data = Sparse::new(SPLASH_SIZE);
    let jgl = if cx.rng.random() < 0.1 { 0 } else { jgl_surface(cx)? };
    data.put(SURFACE + 4, &d(jgl));
    // Its two sprites, which it draws by their pointers.
    let back = place(cx, 0x2C)?;
    let picture = place(cx, 0x2C)?;
    data.put(SPLASH_BACK, &d(back));
    data.put(SPLASH_PICTURE, &d(picture));
    data.put(SPLASH_TEXT, b"A wonder.\0");
    data.put(SPLASH_BUILDING, &d(cx.rng.randrange_to(w.n)));
    // Its poll adds 1/16 at a time from 0 (0x005d0186) until it is whole, so at most 16/16 and a last step
    // past it where nothing stops it first.
    let fade: f32 = (cx.rng.randrange_to(19) as f32) / 16.0;
    data.put(SPLASH_FADE, &fade.to_le_bytes());
    data.put(SPLASH_DONE, &[u8::from(fade >= 1.0 && cx.rng.random() < 0.5)]);
    data.put(SPLASH_BOX, &words(&[0x14, 0x20, 0x214, 0x1A0]));
    place_sparse(cx, &data)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "wonders-screen" => int(screen(cx)?),
        "wonders-splash" => int(splash(cx)?),
        "wonders-part" => int(screen(cx)? + SURFACE as i64),
        "wonders-player" => {
            let p = cx.rng.randrange_to(PLAYERS);
            int(p)
        }
        "wonders-player-object" => {
            let w = q(cx);
            let p = cx.rng.choice(&w.owners);
            int(cx.places["players"] + invariants::PLAYER_SIZE * p)
        }
        "wonders-building" => {
            let w = q(cx);
            int(cx.rng.randrange_to(w.n))
        }
        "wonders-x" | "wonders-y" => {
            let axis = usize::from(base == "wonders-y");
            let boxes = cx.ctx.get::<Boxes>().expect("a wonders-x needs a wonders-screen before it").0.clone();
            let b = boxes[edge.unwrap_or_else(|| cx.rng.randrange_to(6) as usize) % 6];
            let v = match cx.rng.randrange_to(5) {
                0 => b[axis],
                1 => b[axis + 2],
                2 => b[axis] - 1,
                3 => b[axis + 2] + 1,
                _ => cx.rng.randrange(b[axis], b[axis + 2]),
            };
            int(v)
        }
        _ => panic!("advisor_wonders: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("wonders-screen", 1, &["thiscall0", "thiscall1", "thiscall3", "art_size", "hash_key_index", "wonders_run"]).wide(),
        kind("wonders-splash", 1, &["thiscall0", "thiscall3", "art_size", "hash_key_index"]).wide(),
        kind("wonders-part", 1, &["thiscall0", "thiscall1", "thiscall3", "art_size", "hash_key_index"]).wide(),
        KindDecl::new("wonders-player", 1),
        kind("wonders-player-object", 1, &["hash_key_index"]).wide(),
        KindDecl::new("wonders-building", 1),
        KindDecl::new("wonders-x", 6),
        KindDecl::new("wonders-y", 1),
    ];
    common::module("advisor_wonders", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
