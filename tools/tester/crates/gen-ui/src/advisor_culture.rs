//! The cultural advisor's screen (civ3/ui/advisor_culture.cpp), and the city list both it and the
//! domestic advisor's walk.
//!
//! - culture-form: the screen over a city-world (city_queries), whose hook makes it: the player it shows,
//!   a few more of that player's cities (a list past the eight rows, as a large empire has), the rows as
//!   its list function leaves them (the cities' ids, -1 after them), scrolled or not; its sort's state, its
//!   hover's, its labels' lines, its row and building boxes and its map of the mouse's regions as its init
//!   lays them; its sprites and bars; its map (the sizes the mini map's setup gives it); the advisors' common
//!   background; and the advisors' window that its right click goes back to;
//! - culture-surface: the same screen's surface's place, where the second vtable's thunk is called;
//! - culture-x, culture-y: a place on the screen, mostly on a row, a building's line, a header or the help;
//! - culture-city: one of the world's cities; culture-row: a row of the eight;
//! - culture-player: a player's culture object (players_culture), the player the screen shows;
//! - culture-points-out: a dword for an output of a city's points; culture-date, culture-date-other: dates as
//!   a city's founding holds them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, ESP0};
use civ3_gen::state::Sparse;
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{Hook, KindDecl, Module, Phase};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

const FORM_SIZE: usize = 0x8000;
const HOVERED: usize = 0x5B4;
const TOP: usize = 0x2948;
const COUNT: usize = 0x294C;
const SLOTS: usize = 0x2950;
const SELECTED: usize = 0x3150;
const BUILDINGS: usize = 0x3154;
const BUILDINGS_TOP: usize = 0x3158;
const SHOWN_BUILDINGS: usize = 0x315C;
const LAST_TOP: usize = 0x3178;
const LAST_BUILDING_TOP: usize = 0x317C;
const HOVER_ROW: usize = 0x3180;
const ASCENDING: usize = 0x3188;
const SORTED: usize = 0x31A4;
const COLUMN: usize = 0x31C0;
const CURSOR_SET: usize = 0x31C8;
const KEEPS_ART: usize = 0x31C9;
const ROW_BOXES: usize = 0x5AE4;
const BUILDING_BOXES: usize = 0x5B64;
const REGIONS: usize = 0x5BD4;
const ARROW: usize = 0x5C34;
const METER: usize = 0x5C38;
const ICONS: usize = 0x5C3C;
const MAP: usize = 0x5C40;
// Its labels' lines: what its show reads into 0x5b8 (30 of 0x104 bytes) and its advisor's word.
const LABELS: [usize; 13] = [0x5B8, 0x6BC, 0x7C0, 0x8C4, 0x9C8, 0xACC, 0xCD4, 0x10E4, 0x11E8, 0x1A08, 0x1C10, 0x1F1C, 0x2124];
const LABEL_LAST: usize = 0x2020;
const CONTROLS: [usize; 4] = [0x4D1C, 0x53F0, 0x5C44, 0x7004];
const SURFACE: usize = 0x274;

const PLAYER_SIZE: i64 = 0x20E4;
pub const ROWS_MOST: i64 = 14;
const CITY_CULTURE: i64 = 0x140;

/// The sort's local of the row it marks taken, below the esp the function is entered with:
/// its frame's 0x418. The stray index that departures.md's "The advisors' sorts past their bounds" names, past the list and
/// inside the form (`known::KNOWN`'s entries have its ranges), or one in the list, whose mark the final copy overwrites.
pub fn stale_row(cx: &mut Cx) {
    let row = cx.rng.choice(&[1, 0x300]);
    cx.st.write(ESP0 - ESP_SHIFT - 0x418, &d(row));
}

pub struct Screen {
    pub form: i64,
    pub player: i64,
}

/// The screen's rectangles: its rows', then its buildings', as its init lays them.
pub fn row_box(k: i64) -> [i64; 4] {
    [0x72, 0x13A + 0x2D * k, 0x29E, 0x13A + 0x2D * (k + 1)]
}

fn building_box(k: i64) -> [i64; 4] {
    [0x2D4, 0x136 + 0x37 * k, 0x3F1, 0x136 + 0x37 * (k + 1)]
}

/// The player shown and more cities of theirs, to `most` in the list, so that a list can pass the eight rows:
/// each a city of the world's kind, on a tile of its own, its slot the list's next. The world's own cities stay
/// where they are. The cities the player has, by id.
pub fn shown_cities(cx: &mut Cx, q: &CityQuery, most: i64) -> R<(i64, Vec<i64>, Vec<i64>)> {
    let player = cx.rng.choice(&q.city_owners);
    let m = cx.ctx.world_map.clone().expect("a city-world has a map");
    let extra = if cx.rng.random() < 0.5 { cx.rng.randrange(0, most - q.cities.len() as i64 + 1) } else { 0 };
    let mut cities = q.cities.clone();
    let mut slots = Vec::new();
    for at in &cities {
        slots.extend_from_slice(&words(&[0, at + 0x1C]));
    }
    // (A world's list holds some of its cities: the others' slots are empty.)
    for k in 0..q.cities.len() as i64 {
        if !q.listed.contains(&k) {
            slots[(8 * k + 4) as usize..(8 * k + 8) as usize].copy_from_slice(&[0; 4]);
        }
    }
    let mut taken: Vec<i64> = q.city_tiles.clone();
    for _ in 0..extra {
        let cid = cities.len() as i64;
        // A tile no city has; a small map may have none left, as a game's has no room for more cities.
        let free = (0..64).find_map(|_| {
            let y = cx.rng.randrange_to(m.height);
            let x = (cx.rng.randrange_to(m.width >> 1) << 1) | (y & 1);
            let t = uq::tile_of(&m, x, y);
            (!taken.contains(&t)).then_some((x, y, t))
        });
        let Some((x, y, t)) = free else { break };
        taken.push(t);
        let data = cq::city_object(cx.rng, cid, x, y, player, q.n, q.goods);
        let at = place_sparse(cx, &data)?;
        cx.st.write_le(t + 0x1A, cid, 2);
        cities.push(at);
        slots.extend_from_slice(&words(&[0, at + 0x1C]));
    }
    if cities.len() != q.cities.len() {
        let at = place_bytes(cx, &slots)?;
        let list = cx.places["city_list"];
        cx.st.write(list + 4, &d(at));
        cx.st.write(list + 0x10, &d(cities.len() as i64 - 1));
    }
    let mine: Vec<i64> = (0..cities.len() as i64).filter(|k| *k >= q.cities.len() as i64 || (q.listed.contains(k) && q.city_owners[*k as usize] == player)).collect();
    Ok((player, cities, mine))
}

/// What the screens read of each city: its name, what it earned, its players' culture and the entries of its
/// buildings (the year each was built, its civilization and the culture it has earned), its founding's date.
pub fn city_fields(cx: &mut Cx, cities: &[i64], buildings: i64) -> R<()> {
    for at in cities {
        let name: &[u8] = cx.rng.choice(&[&b"Rome"[..], b"Oz", b"Tenochtitlan on the La", b"Athens"]);
        let mut bytes = name.to_vec();
        bytes.resize(24, 0);
        cx.st.write(at + 0x1E0, &bytes);
        let income = cx.rng.choice(&[0, 0, 1, 3, 20]);
        cx.st.write(at + 0x13C, &d(income));
        let total = cx.rng.choice(&[0, 5, 10, 99, 100, 1500]);
        cx.st.write(at + 0x5C, &d(total));
        for k in 0..32 {
            let v = cx.rng.choice(&[0, 5, 10, 99, 100, 1500]);
            cx.st.write(at + CITY_CULTURE + 4 * k, &d(v));
        }
        let mut entries = Vec::new();
        for _ in 0..buildings.max(1) {
            let year = cx.rng.choice(&[-4000, -30, 0, 100, 1850]);
            let civ = cx.rng.randrange_to(4);
            let culture = cx.rng.choice(&[0, 2, 50, 1000]);
            entries.extend_from_slice(&words(&[year, civ, culture]));
        }
        let list = place_bytes(cx, &entries)?;
        cx.st.write(at + 0xC4, &d(list));
        // The sort's other columns: its shields' waste, size, and what it builds is the world's.
        let waste = cx.rng.choice(&[0, 1, 5, 30]);
        cx.st.write(at + 0x2C, &d(waste));
        let size = cx.rng.choice(&[1, 3, 7, 12, 20]);
        cx.st.write(at + 0x138, &d(size));
        // (A kind of improvement, whose record is of the world: units' are domestic_advisor's to set.)
        let order = [cx.rng.randrange_to(buildings.max(1)), cx.rng.randrange_to(2)];
        cx.st.write(at + 0x4C, &words(&order));
        // What the turns to build it are of: its food, its shields, its pollution and the shields toward an
        // improvement beyond the order's, as a city's turn leaves them.
        for (field, values) in [(0x40, [0, 5, 20, 60]), (0x44, [0, 10, 95, 300]), (0x48, [0, 0, 1, 2]), (0x3B8, [0, 0, 10, 24]), (0x25C, [0, 1, 5, 30]), (0x260, [0, 1, 5, 30])] {
            let v = cx.rng.choice(&values);
            cx.st.write(at + field, &d(v));
        }
        let flags = cx.rng.choice(&[0, 1, 0x10, 0x11]);
        cx.st.write(at + 0x34, &d(flags));
        let calendar = cx.rng.randrange_to(3);
        cx.st.write(at + 0x2FC + 0x5C, &words(&[calendar, cx.rng.randrange_to(12), cx.rng.randrange_to(52), cx.rng.choice(&[0, 1, 5])]));
    }
    Ok(())
}

/// A building's fields that the screens read: its name, its culture and its kind's flags (the wonder's 4,
/// small wonder's 8, of a record's flags as the editor gives them).
pub fn building_fields(cx: &mut Cx, q: &CityQuery) {
    for b in 0..q.n {
        let at = q.buildings_at + 0x110 * b;
        cx.st.write(at + 0x44, b"Temple\0");
        let culture = cx.rng.choice(&[0, 0, 1, 2, 3]);
        cx.st.write(at + 0x98, &d(culture));
    }
}

/// The culture the player has in all and its civilization's number, which a building's points are of.
pub fn player_culture(cx: &mut Cx, player: i64) {
    let at = cx.places["players_culture"] + PLAYER_SIZE * player;
    let total = cx.rng.choice(&[0, 40, 900, 12000]);
    cx.st.write(at + 0x20, &d(total));
    let civ = cx.rng.randrange_to(4);
    cx.st.write(at + 0x28, &d(civ));
}

/// A sprite with its vtable's deleting destructor, or none where its art isn't loaded.
fn art(cx: &mut Cx, none: f64) -> R<i64> {
    if cx.rng.random() < none {
        return Ok(0);
    }
    let t = table(cx, &[(0, "thiscall1")])?;
    let mut bytes = d(t).to_vec();
    bytes.resize(0x2C, 0);
    place_bytes(cx, &bytes)
}

/// A surface's jgl surface: its colour key (0xc0), its width (0xd8) and height (0xdc); none now and then, as a
/// surface before its load.
pub fn jgl_surface(cx: &mut Cx, none: f64) -> R<i64> {
    if cx.rng.random() < none {
        return Ok(0);
    }
    let t = table(cx, &[(0xC0, "surface_color_key"), (0xD8, "surface_width"), (0xDC, "surface_height"), (0x40, "thiscall3")])?;
    let mut bytes = d(t).to_vec();
    bytes.resize(0x40, 0);
    place_bytes(cx, &bytes)
}

/// The mouse's regions, as an init adds them: ids in order, each its box.
pub fn regions_of(cx: &mut Cx, boxes: &[[i64; 4]]) -> R<Vec<u8>> {
    // With room for what an init adds, which never grows it here.
    const ROOM: usize = 32;
    let mut entries = vec![0u8; 0x20 * ROOM];
    for (k, b) in boxes.iter().enumerate() {
        let at = 0x20 * k;
        entries[at + 4..at + 0x14].copy_from_slice(&words(b));
        entries[at + 0x18..at + 0x1C].copy_from_slice(&d(k as i64));
        entries[at + 0x1C..at + 0x20].copy_from_slice(&d(k as i64));
    }
    let table = place_bytes(cx, &entries)?;
    Ok(words(&[table, ROOM as i64, boxes.len() as i64]))
}

/// The advisors' window (the global's object itself): its vtable, its screen shown and what its right click
/// asks of it.
pub fn advisors_window(cx: &mut Cx) -> R<()> {
    let window = cx.places["advisors"];
    let t = table(cx, &[(0x124, "thiscall0")])?;
    cx.st.write(window, &d(t));
    let screen_table = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x178, "thiscall0"), (0x17C, "thiscall0")])?;
    let mut screen = d(screen_table).to_vec();
    screen.resize(0x280, 0);
    let at = place_bytes(cx, &screen)?;
    let current = cx.rng.randrange_to(6);
    cx.st.write(window + 0x2510, &d(current));
    for k in 0..8 {
        cx.st.write(window + 0x574 + 4 * k, &d(if k == current { at } else { 0 }));
    }
    cx.st.write(cx.places["map_redraw"], &[0]);
    Ok(())
}

/// The advisors' common background (a surface, its jgl surface at +4).
pub fn background(cx: &mut Cx) -> R<()> {
    let jgl = jgl_surface(cx, 0.1)?;
    let at = cx.places["advisor_background"];
    cx.st.write(at + 4, &d(jgl));
    Ok(())
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a culture-form's hook makes its world").clone();
    let (player, cities, mine) = shown_cities(cx, &q, ROWS_MOST)?;
    cx.st.write(cx.places["screen_player"], &d(player));
    player_culture(cx, player);
    city_fields(cx, &cities, q.n)?;
    building_fields(cx, &q);
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
    for at in CONTROLS {
        data.put(at, &d(control));
    }
    data.put(SURFACE + 4, &d(jgl_surface(cx, 0.1)?));
    // The parent's slot that closes it.
    let parent = table(cx, &[(0xD4, "thiscall1")])?;
    let mut bytes = d(parent).to_vec();
    bytes.resize(0x10, 0);
    data.put(0x130, &d(place_bytes(cx, &bytes)?));
    // Its labels' lines.
    for at in LABELS.into_iter().chain([LABEL_LAST]) {
        let text: &[u8] = cx.rng.choice(&[&b"Culture\0"[..], b"\0", b"per turn\0"]);
        data.put(at, text);
    }
    // The rows as its list function leaves them.
    let count = mine.len() as i64;
    data.put(COUNT, &d(count));
    let e = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
    for (k, id) in mine.iter().enumerate() {
        data.put(SLOTS + 4 * k, &d(*id));
    }
    for k in count..count + 10 {
        data.put(SLOTS + 4 * k as usize, &d(-1));
    }
    // Scrolled within the list, or (a list that shrank, which the list function sets by count - 8) below it.
    let last = count - 8;
    let top = match e {
        0 => 0,
        1 if last > 0 => cx.rng.randrange(1, last + 1),
        _ => 0,
    };
    data.put(TOP, &d(top));
    data.put(LAST_TOP, &d(cx.rng.choice(&[-1, last])));
    let row = if count == 0 { 0 } else { cx.rng.randrange_to(count) };
    let selected = if count == 0 { -1 } else { cx.rng.choice(&[-1, row, top]) };
    data.put(SELECTED, &d(selected));
    let buildings_top = cx.rng.choice(&[0, 0, 1, 3]);
    data.put(BUILDINGS, &d(cx.rng.randrange_to(12)));
    data.put(BUILDINGS_TOP, &d(buildings_top));
    for k in 0..7 {
        let b = cx.rng.randrange_to(q.n.max(1));
        data.put(SHOWN_BUILDINGS + 4 * k, &d(cx.rng.choice(&[-1, b])));
    }
    data.put(LAST_BUILDING_TOP, &d(cx.rng.choice(&[-1, 2])));
    data.put(HOVER_ROW, &words(&[cx.rng.randrange(-1, 8), cx.rng.randrange(-1, 8)]));
    data.put(HOVERED, &d(cx.rng.choice(&[-1, 0, 3, 8, 11])));
    let column = cx.rng.randrange_to(7);
    data.put(COLUMN, &words(&[column, cx.rng.randrange_to(7)]));
    for k in 0..7 {
        data.put(ASCENDING + 4 * k, &d(cx.rng.randrange_to(2)));
        data.put(SORTED + 4 * k, &d(cx.rng.randrange_to(2)));
    }
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    data.put(KEEPS_ART, &[cx.rng.randrange_to(2) as u8]);
    let mut boxes = Vec::new();
    for k in 0..8 {
        let b = row_box(k);
        data.put(ROW_BOXES + 16 * k as usize, &words(&b));
        boxes.push(b);
    }
    for k in 0..7 {
        let b = building_box(k);
        data.put(BUILDING_BOXES + 16 * k as usize, &words(&b));
        boxes.push(b);
    }
    let regions = regions_of(cx, &boxes)?;
    data.put(REGIONS + 0x50, &regions);
    data.put(ARROW, &d(art(cx, 0.1)?));
    data.put(METER, &d(art(cx, 0.1)?));
    data.put(ICONS, &d(art(cx, 0.1)?));
    // Its map: how it fits its box, the box's and its own sizes, its surface's place.
    let mut view = Sparse::new(0xB20);
    view.put(0x84C, &d(cx.rng.randrange_to(3)));
    view.put(0x850, &words(&[0xF0, 0xB4]));
    view.put(0xB10, &words(&[cx.rng.choice(&[120, 0xF0]), cx.rng.choice(&[90, 0xB4])]));
    view.put(0x858 + 4, &d(jgl_surface(cx, 0.0)?));
    data.put(MAP, &d(place_sparse(cx, &view)?));
    // Every city of the list past the sort's bound (99999999, descending), which nothing in the game bounds: a
    // city's culture only saturates at the int32's top (city_update_culture, positive(plus)), adding its income every
    // turn, and the culture win that might end the game first has a limit the file gives unchecked (limits.toml).
    if cx.ctx.function == "culture_advisor_sort" && mine.len() >= 2 && cx.rng.random() < 0.25 {
        for id in &mine {
            let at = cities[*id as usize] + CITY_CULTURE + 4 * player;
            let v = cx.rng.randrange(100_000_000, 2_000_000_000);
            cx.st.write(at, &d(v));
            reached_bytes(cx, at, "a city's culture past 99999999: it only saturates at the int32's top (city_update_culture, civ3/game/city_culture.cpp)", 4);
        }
        data.put(COLUMN, &words(&[2, 2]));
        data.put(ASCENDING + 4 * 2, &d(0));
        stale_row(cx);
    }
    let at = place_sparse(cx, &data)?;
    background(cx)?;
    advisors_window(cx)?;
    cx.ctx.set(Screen { form: at, player });
    Ok(at)
}

/// A place: mostly one a handler tests (its rows, its buildings, a header, the help), else anywhere.
fn point(cx: &mut Cx, axis: usize, edge: Option<usize>) -> i64 {
    let spots: [[i64; 2]; 12] = [
        [0x80, 0x140], [0x200, 0x1A0], [0x2E0, 0x140], [0x2E0, 0x200], [0x90, 0x100], [0xF0, 0x100], [0x130, 0x100],
        [0x190, 0x100], [0x200, 0x100], [0x250, 0x100], [0x200, 0x70], [0x190, 0x200],
    ];
    let chosen = match cx.ctx.get::<Spot>() {
        Some(s) => s.0,
        None => {
            let p = match edge {
                Some(e) => spots[e % spots.len()],
                None if cx.rng.random() < 0.8 => cx.rng.choice(&spots),
                None => [cx.rng.randrange_to(1024), cx.rng.randrange_to(768)],
            };
            cx.ctx.set(Spot(p));
            p
        }
    };
    chosen[axis]
}

struct Spot([i64; 2]);
struct MapSpot([i64; 2]);

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "culture-form" => int(form(cx, edge)?),
        "culture-surface" => int(form(cx, edge)? + SURFACE as i64),
        "culture-x" => int(point(cx, 0, edge)),
        "culture-y" => int(point(cx, 1, edge)),
        "culture-city" => {
            let q = cx.ctx.get::<CityQuery>().expect("a culture-city's hook makes its world").clone();
            city_fields(cx, &q.cities, q.n)?;
            building_fields(cx, &q);
            int(cx.rng.choice(&q.cities))
        }
        // The chosen city's place on the map, or none where no city is chosen (culture_advisor_paint): both -1.
        "culture-map-x" | "culture-map-y" => {
            let q = cx.ctx.get::<CityQuery>().expect("a culture-form's hook makes its world").clone();
            let spot = match cx.ctx.get::<MapSpot>() {
                Some(s) => s.0,
                None => {
                    let p = if cx.rng.random() < 0.2 { [-1, -1] } else { [q.x, q.y] };
                    cx.ctx.set(MapSpot(p));
                    p
                }
            };
            int(spot[usize::from(base == "culture-map-y")])
        }
        "culture-row" => int(edge_or_randrange(cx, edge, 8) as i64),
        "culture-player" => {
            let q = cx.ctx.get::<CityQuery>().expect("a culture-player's hook makes its world").clone();
            cx.st.write(cx.places["screen_player"], &d(q.owner));
            player_culture(cx, q.owner);
            int(cx.places["players_culture"] + PLAYER_SIZE * q.owner)
        }
        "culture-points-out" => int(place_bytes(cx, &[0; 4])?),
        "culture-date" | "culture-date-other" => {
            let mut date = Sparse::new(0x70);
            let e = edge.unwrap_or_else(|| cx.rng.randrange_to(5) as usize);
            // A Date's unit: years, months or weeks (limits.toml's cities[]|founded.unit).
            date.put(0x5C, &d((e % 3) as i64));
            date.put(0x60, &words(&[cx.rng.randrange_to(2), cx.rng.randrange_to(2), cx.rng.choice(&[0, 1, 2])]));
            int(place_sparse(cx, &date)?)
        }
        _ => panic!("advisor_culture: no kind {base}"),
    }
}

fn world(p: &mut Phase) -> Result<(), GenError> {
    if p.cx.ctx.get::<CityQuery>().is_none() {
        cq::make_world(p.cx, None, false)?;
    }
    Ok(())
}

pub fn module() -> Module {
    let kinds = vec![
        kind("culture-form", 4, &["thiscall0", "thiscall1", "thiscall3", "hash_key_index", "jgl_is_rgb565"]).wide(),
        kind("culture-surface", 1, &["thiscall0", "thiscall1", "thiscall3", "hash_key_index", "jgl_is_rgb565"]).wide(),
        KindDecl::new("culture-x", 12),
        KindDecl::new("culture-y", 1),
        kind("culture-city", 1, &["hash_key_index"]).wide(),
        KindDecl::new("culture-map-x", 1),
        KindDecl::new("culture-map-y", 1),
        KindDecl::new("culture-row", 8),
        kind("culture-player", 1, &["hash_key_index"]).wide(),
        KindDecl::new("culture-points-out", 1),
        KindDecl::new("culture-date", 5),
        KindDecl::new("culture-date-other", 3),
    ];
    let mut m = common::module("advisor_culture", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.hooks = vec![Hook {
        slot: "city_world",
        when: |_, bases| bases.iter().any(|b| matches!(*b, "culture-form" | "culture-surface" | "culture-city" | "culture-player")),
        run: world,
    }];
    m
}
