//! The city screen (civ3/ui/city_form.cpp).
//!
//! - city-form: the screen (city_form.h) of a city-world (city_queries), which it needs before it:
//!   its vtable's slots that the hand-written methods call callbacks, its city one of the world's (its
//!   name, order, queue and yields the world's, small), shown or not, its surface's jgl surface a
//!   callback object or none, its food's sprites and boxes, its citizens' panel, its texts of the turns,
//!   the production queue's box (a virtual base whose vbtable gives its window and list), the draft
//!   button, the mouse's state (the region it was over, the cursor, the tip, the rows) and its boxes on
//!   the screen; and what its methods reach of the game: the advisors' and the map renderer's slots that
//!   it calls, the game's popup form (marks::city_turn::POPUP_FORM) with its set-up, the improvements' icons (a
//!   sprite a BLDG record, of a small size) and the small icons' sizes;
//! - city-form-key: a key of the screen's (its cases, others now and then), with Shift or Ctrl now and
//!   then;
//! - city-form-city: a city of that screen's world, whose orders and yields the screen's setup has
//!   initialized;
//! - city-form-x, city-form-y: a place on the screen, mostly in one of its boxes;
//! - city-form-building: a building of the improvements' list, whose icons it draws: one of the
//!   city-world's BLDG records (the world made one where it had none, as the list has no rows then), with
//!   the culture and contentment of the editor's range;
//! - city-form-goods, city-form-good-count: the scenario's GOOD records whose names, kinds (bonus, luxury
//!   or strategic) and icons the screen shows (GOODS of them), and how many there are: as many as the
//!   install's scenarios have (17 to 26).

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_checks::real_biq;
use civ3_gen_cities::city_turn::{citizens, ctzn_records, CITY_CITIZENS, CTZNS};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::consts::{ART_SIZE, POPUP_FORM};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{ljust, pick, place as place_bytes, place_sparse, slots};
use civ3_gen_world::cx::Cx;

use crate::ui::snapshot;

const FORM_SIZE: usize = 0x99E0;
const SURFACE: usize = 0x274;
const OPEN: usize = 0x19CD;
const UNKNOWN_19CF: usize = 0x19CF;
const CITY: usize = 0x19EC;
const SURPLUS_ICON: usize = 0x5D8C;
const EATEN_ICON: usize = 0x5DB8;
const SURPLUS_BOX: usize = 0x66EC;
const EATEN_BOX: usize = 0x66FC;
const CITIZENS_SIZE: usize = 0x577C;
const CITIZENS_BOX: usize = 0x66BC;
const TURNS_TEXTS: usize = 0x9878;
const TEXTS: usize = 0x9850;
const TEXTS_END: usize = 0x98C0;
const HEADINGS: [usize; 9] = [0x9850, 0x9854, 0x9858, 0x985C, 0x9860, 0x9868, 0x986C, 0x9890, 0x98BC];
const CONTROLS: [usize; 10] = [0x19F0, 0x2798, 0x2E6C, 0x3540, 0x3C14, 0x42E8, 0x49BC, 0x5090, 0x20C4, 0x68BC];
const PRODUCTION_LIST: usize = 0x7C80;
const LIST_SHOWN: usize = 0x19C5;
const QUEUE_SHOWN: usize = 0x19CC;
const ICON_WIDTHS: [usize; 2] = [0x5CF4, 0x5E80];
const OLD_ARRAYS: [usize; 4] = [0x6548, 0x654C, 0x6550, 0x98D0];
const BOXES: usize = 0x66CC;
const BOXES_END: usize = 0x68BC;
// The sprites the art's load reads the sizes of after cutting them (the city view's, the strategic
// resources', the production's), by their place in the form, with the sizes it cuts them at.
const CUT_SPRITES: [(usize, [i64; 2]); 4] = [(0x6338, [0x48, 0x2A]), (0x63BC, [0x25, 0x2D]), (0x61AC, [0x48, 0x2A]), (0x591C, [0x73, 0x5F])];
const LABELS_PATH: usize = 0x16B8;
const REGIONS: usize = 0xBC;
const ART_PATHS: [usize; 19] = [0x574, 0x678, 0x77C, 0x880, 0x984, 0xA88, 0xB8C, 0xC90, 0xD94, 0xE98, 0xF9C, 0x10A0, 0x11A4, 0x12A8, 0x13AC, 0x14B0, 0x15B4, 0x17BC, 0x18C0];
const QUEUE_BOX: usize = 0x8368;
const QUEUE_COUNT: usize = 0x8438;
const QUEUE_SELECTED: usize = 0x8458;
const HOVER: usize = 0x96C0;
const CURSOR_SET: usize = 0x96C4;
const TIP_SHOWN: usize = 0x96B4;
const CITIZENS_DUE: usize = 0x96B5;
const HOVER_CITIZEN: usize = 0x96B8;
const LIST_BOX: usize = 0x684C;
const PANEL_BOX: usize = 0x683C;
const MODEL_BOX: usize = 0x670C;
const SCROLL: usize = 0x96AC;
const BUILDING_CULTURE: i64 = 0x98;
const BUILDING_HAPPY: i64 = 0xB4;
const PLAYER_QUEUE: i64 = 0x10B0;
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_RATES: i64 = 0x1A4;
const GOOD_SIZE: usize = 0x5C;
const GOOD_TYPE: usize = 0x3C;
const GOODS: usize = 26;
const GOOD_COUNTS: [i64; 3] = [17, 18, 26];
const KEYS: [i64; 16] = [0x2E, 0x1B, 0x0D, 0x25, 0x64, 0x70, 0x75, 0x27, 0x66, b'G' as i64, b'Q' as i64, b'S' as i64, b'A' as i64, b'B' as i64, b'H' as i64, b'X' as i64];

/// The city screen.
struct Form {
    boxes: [usize; 3],
    data: Sparse,
    regions: Vec<[i64; 4]>,
    fixed_point: Option<[i64; 2]>,
    boxes_all: Option<Vec<[i64; 4]>>,
    region: Option<usize>,
}

fn field(data: &Sparse, at: usize) -> i64 {
    data.get_u32(at) as u32 as i32 as i64
}

fn rect_of(data: &Sparse, at: usize) -> [i64; 4] {
    [field(data, at), field(data, at + 4), field(data, at + 8), field(data, at + 0xC)]
}

fn boxed(cx: &mut Cx) -> Vec<u8> {
    let left = cx.rng.randrange(0, 600);
    let top = cx.rng.randrange(0, 500);
    let right = left + cx.rng.choice(&[0, 30, 120, 300]);
    let bottom = top + cx.rng.choice(&[0, 20, 60]);
    words(&[left, top, right, bottom])
}

/// An order of a record the world has: an improvement only where it has buildings (type 1), else a unit
/// (2) or none (0).
fn order(cx: &mut Cx, q: &CityQuery, types: &[i64]) -> Vec<u8> {
    let allowed: Vec<i64> = types.iter().copied().filter(|t| *t != 1 || q.n != 0).collect();
    let t = cx.rng.choice(&allowed);
    let record = match t {
        1 => cx.rng.randrange_to(q.n),
        2 => cx.rng.randrange_to(q.types),
        _ => 0,
    };
    words(&[record, t])
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a city-form needs a city-world before it").clone();
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6.0, 2.0, 1.0]),
    };
    data.put(OPEN, &[u8::from(e == 2)]);
    data.put(UNKNOWN_19CF, &[cx.rng.randrange_to(2) as u8]);
    // Its city one on the map, as every city of the world is.
    let own = q.own as usize;
    let city = if e != 1 { q.cities[own] } else { cx.rng.choice(&q.cities) };
    data.put(CITY, &d(city));
    // The tiles about the city's own (tile.h's city_area, 0x6c): mostly in its area, now and then in
    // another city's or in none (-1), where the world leaves them in none.
    // The tiles' lists of units (unit_queries' tile_units), which a city's world without units leaves as
    // the image has it, unconstructed (zeros): as a game's, its slots to its capacity, its last and its
    // no-unit -1 where it is empty, so that a tile's walk of its units ends at once rather than at none.
    if let Some(tile_units) = cx.places.get("tile_units").copied() {
        let no_unit = snapshot(cx).read(cx.st, tile_units + uq::NO_UNIT, 4);
        if no_unit.is_none_or(|v| v == [0; 4]) {
            // The city's own tile has a stack of a few (whose units the screen's list counts,
            // count_units_at's stub answering a few): a chain of slots (the next's index, the unit's id) from
            // the tile's head.
            let tile = q.city_tiles[q.cities.iter().position(|c| *c == city).unwrap()];
            let n = cx.rng.randrange(1, 5);
            let mut chain = slots((0..n).map(|k| (if k + 1 < n { k + 1 } else { -1 }, k)));
            chain.extend_from_slice(&uq::spare_slots(n));
            let at = place_bytes(cx, &chain)?;
            for (off, v) in [(uq::LIST_SLOTS, at), (uq::LIST_LAST, n - 1), (uq::NO_UNIT, -1)] {
                cx.st.write(tile_units + off, &d(v));
            }
            uq::list_room(cx.st, tile_units, n);
            cx.st.write(tile + uq::TILE_UNIT, &d(0));
        }
    }
    if let (Some(m), true) = (cx.ctx.world_map.clone(), e != 1) {
        let (cid, x, y) = (q.own, q.x, q.y);
        for dy in -4i64..5 {
            for dx in -4i64..5 {
                if (dx + dy) & 1 != 0 || dx.abs() + dy.abs() > 4 || (dx == 0 && dy == 0) {
                    continue;
                }
                if 0 <= x + dx && x + dx < m.width && 0 <= y + dy && y + dy < m.height {
                    let t = uq::tile_of(&m, x + dx, y + dy);
                    let other = cx.rng.randrange_to(q.cities.len() as i64);
                    let area = [cid, other, -1][pick(cx.rng, &[6.0, 1.0, 2.0])];
                    cx.st.write_le(t + 0x6C, area, 2);
                }
            }
        }
    }
    // The city's order and its queue's orders of the world's records, its yields small.
    let v = order(cx, &q, &[0, 1, 2, 2]);
    cx.st.write(city + 0x4C, &v);
    // And the other cities' of the world, which the screen opens on too.
    let mem = snapshot(cx);
    for other in &q.cities {
        if *other != city && mem.read(cx.st, *other + 0x4C, 8).is_none() {
            let v = order(cx, &q, &[0, 1, 2, 2]);
            cx.st.write(*other + 0x4C, &v);
        }
    }
    // The shields toward an improvement beyond the order's (city.h, 0x3b8), which the production's cost
    // adds, of each city where unset.
    for other in &q.cities {
        if mem.read(cx.st, *other + 0x3B8, 4).is_none() {
            let v = cx.rng.choice(&[0, 0, 0, 10, 24, 48]);
            cx.st.write(*other + 0x3B8, &d(v));
        }
    }
    for k in 0..12 {
        let v = cx.rng.choice(&[0, 1, 2, 3, 5, 9, -1]);
        cx.st.write(city + 0x244 + 4 * k, &d(v));
    }
    let v = cx.rng.choice(&[0, 10, 95, 300]);
    cx.st.write(city + 0x44, &d(v));
    // Its improvements' pollution and its size, which the screen draws an icon for each of
    // (city_total_pollution, the citizens): what a city's turn leaves, not the world's random bytes (a size
    // of billions now and then), on which the drawing loops never end.
    let v = cx.rng.choice(&[0, 0, 1, 2, 5, 12, 40]);
    cx.st.write(city + 0x48, &d(v));
    let v = cx.rng.choice(&[1, 3, 4, 7, 8, 12, 13, 20, 31]);
    cx.st.write(city + 0x138, &d(v));
    // Its citizens, whose specialists' shields the turns to build a unit add (city_turns_to_build), and the
    // CTZN records they are of.
    let list = citizens(cx, 6, city)?;
    cx.st.write(city + CITY_CITIZENS, &list);
    let records = ctzn_records(cx.rng);
    let at = place_sparse(cx, &records)?;
    uq::scenario_array(cx, "citizens", at, CTZNS);
    small_numbers(cx, &q);
    // The world's PRTO records' count, which the city-world leaves alone: what the production's checks go
    // through.
    cx.st.write(cx.places["scenario_unit_type_count"], &d(q.types));
    // Its food stored, the culture it earns and its players' culture in it.
    let v = cx.rng.choice(&[0, 5, 20, 60]);
    cx.st.write(city + 0x40, &d(v));
    let v = cx.rng.choice(&[0, 0, 1, 3, 20]);
    cx.st.write(city + 0x13C, &d(v));
    for k in 0..32 {
        let v = cx.rng.choice(&[0, 5, 10, 99, 100, 1500]);
        cx.st.write(city + 0x140 + 4 * k, &d(v));
    }
    let count = cx.rng.randrange_to(10);
    cx.st.write(city + 0x1F8, &d(count));
    for k in 0..9 {
        let v = order(cx, &q, &[1, 2]);
        cx.st.write(city + 0x1FC + 8 * k, &v);
    }
    // The players' copied queues (player.h, 0x10b0), which a paste puts in the city: orders of the world's
    // records, as a copy leaves them.
    let players = cx.places["players"];
    for p in 0..3 {
        for k in 0..9 {
            let v = order(cx, &q, &[1, 2]);
            cx.st.write(players + cq::PLAYER_SIZE * p + PLAYER_QUEUE + 8 * k, &v);
        }
        reached_bytes(cx, players + cq::PLAYER_SIZE * p + PLAYER_QUEUE, "a production queue copied from the city screen's list (unknown_10b0; 0x0041f9b2, 0x0041f9b9)", 9 * 8);
    }
    // The surface's jgl surface: its state (slot 0xc0), clip's reset (0xc4) and width (0xd8), or none.
    let jgl = if cx.rng.random() < 0.1 {
        0
    } else {
        let t = table(cx, &[(0xC0, "surface_color_key"), (0xC4, "thiscall0"), (0xD8, "surface_width")])?;
        let mut bytes = d(t).to_vec();
        bytes.resize(0x40, 0);
        place_bytes(cx, &bytes)?
    };
    data.put(SURFACE + 4, &d(jgl));
    // The food's sprites (their width and height) and boxes.
    for sprite in [SURPLUS_ICON, EATEN_ICON] {
        let w = cx.rng.choice(&[0, 8, 16, 40]);
        let h = cx.rng.choice(&[8, 16]);
        data.put(sprite + 0x18, &words(&[w, h]));
    }
    data.put(SURPLUS_BOX, &boxed(cx));
    data.put(EATEN_BOX, &boxed(cx));
    let w = cx.rng.choice(&[800, 1024]);
    let h = cx.rng.choice(&[600, 768]);
    data.put(CITIZENS_SIZE, &words(&[w, h]));
    data.put(CITIZENS_BOX, &boxed(cx));
    for k in 0..3 {
        let text: &[u8] = cx.rng.choice(&[&b"Turns:"[..], b"", b"turn"]);
        data.put(TURNS_TEXTS + 4 * k, &d(string(cx, text)?));
    }
    // The production queue's box, a virtual base: its vbtable's 4 its window, its 8 its list's fields, both
    // inside the screen.
    let window_offset = 0x40;
    let list_offset = cx.rng.choice(&[0, 0x10]);
    data.put(QUEUE_BOX, &d(place_bytes(cx, &words(&[0, window_offset as i64, list_offset as i64]))?));
    // Below 2, which taking all but the first off would loop on, as the stub of the queue's change leaves it.
    data.put(QUEUE_COUNT + list_offset, &d(cx.rng.choice(&[0, 1])));
    data.put(QUEUE_SELECTED + list_offset, &d(cx.rng.randrange(-1, 5)));
    // Its controls: shown (4, with 0), hidden (8) and redrawn (0x124); the draft button among them.
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for at in CONTROLS {
        data.put(at, &d(control));
    }
    // The production list's virtual base, its window past it, and whether it and the queue are shown.
    data.put(PRODUCTION_LIST, &d(place_bytes(cx, &words(&[0, 0x20]))?));
    data.put(PRODUCTION_LIST + 0x20, &d(control));
    data.put(QUEUE_BOX + window_offset, &d(control));
    data.put(LIST_SHOWN, &[cx.rng.randrange_to(2) as u8]);
    data.put(QUEUE_SHOWN, &[cx.rng.randrange_to(2) as u8]);
    // The texts it draws, the headings now and then none.
    for at in (TEXTS..TEXTS_END).step_by(4) {
        if HEADINGS.contains(&at) && cx.rng.random() < 0.2 {
            data.put(at, &d(0));
            continue;
        }
        let text: &[u8] = cx.rng.choice(&[&b"Food"[..], b"%", b"", b"per turn"]);
        data.put(at, &d(string(cx, text)?));
    }
    // The widths of the commerce's and the pollution's icons, and the boxes of the screen's panels, which
    // its layout sets (0x66cc up to the controls at 0x68bc, 16 bytes each).
    for at in ICON_WIDTHS {
        data.put(at, &d(cx.rng.choice(&[0, 4, 12, 30])));
    }
    for at in (BOXES..BOXES_END).step_by(16) {
        data.put(at, &boxed(cx));
    }
    // The sizes of the sprites the art's load cuts and then lays its buttons out by (their width and height
    // at 0x18), which a failed cut leaves as the form had them: none yet, or those of an earlier load.
    for (at, size) in CUT_SPRITES {
        let size = if cx.rng.random() < 0.5 { [0, 0] } else { size };
        data.put(at + 0x18, &words(&size));
    }
    // Its map of the mouse's regions (0xbc): their array of 0x20-byte entries (0x50), its room (0x54) and the
    // regions in it (0x58), which the art's load adds to (region_map_add, 0x0062ad20) and grows when full;
    // none yet, or the screen's own thirteen, each without its text. It grows by ten (0x0062a830), into an
    // array of new[] whose count is before it. The thirteen are where the load lays them
    // (city_form_load_art): the food's two boxes, the halves of another, six boxes and the icons beside three
    // of them (0x20 bytes each: the rectangle at 4, the id at 0x18 and a copy of its line at 0x1c).
    let room: i64 = cx.rng.choice(&[10, 20, 30]);
    let thirteen = if room > 13 { 13 } else { 0 };
    let used = cx.rng.choice(&[0, 0, thirteen]);
    let mut entries = vec![0u8; 0x20 * room as usize];
    let mut rects: Vec<[i64; 4]> = Vec::new();
    if used != 0 {
        let [l, t, r, b] = rect_of(&data, 0x66CC);
        let mid = if r >= l { (r - l) / 2 + l } else { -((l - r) / 2) + l };
        rects.push(rect_of(&data, 0x66FC));
        rects.push(rect_of(&data, 0x66EC));
        rects.push([mid, t, r, b]);
        rects.push([l, t, mid, b]);
        for k in 0..6 {
            rects.push(rect_of(&data, 0x671C + 0x10 * k));
        }
        for at in [0x671C, 0x672C, 0x673C] {
            let x = field(&data, at + 8) + 0xF;
            let [w, h] = cx.rng.choice(&[[0x1E, 0x1E], [0x12, 0x14]]);
            rects.push([x, field(&data, at + 4), x + w, field(&data, at + 4) + h]);
        }
        for (k, rc) in rects.iter().enumerate() {
            let text = if cx.rng.random() < 0.8 { string(cx, b"Region tip")? } else { 0 };
            let mut entry = words(rc);
            entry.extend_from_slice(&words(&[0, k as i64, text]));
            entries[0x20 * k + 4..0x20 * k + 0x20].copy_from_slice(&entry);
        }
    }
    let mut bytes = d(room).to_vec();
    bytes.extend_from_slice(&entries);
    let regions = place_bytes(cx, &bytes)? + 4;
    data.put(REGIONS + 0x50, &words(&[regions, room, used]));
    // The files it read its art and its texts from last (0x104-byte paths), which its art's load reads anew
    // where the scenario's resolves to another: none yet, as the form's first load finds them, or another
    // scenario's.
    let other = cx.rng.random() < 0.3;
    for at in ART_PATHS.into_iter().chain([LABELS_PATH]) {
        let path = if other && cx.rng.random() < 0.7 { format!("C:\\Civ3\\Conquests\\Scenarios\\X\\Art\\{at:x}.pcx") } else { String::new() };
        data.put(at, path.as_bytes());
        data.put(at + path.len(), &[0]);
    }
    // The mouse's state and the boxes it tests.
    data.put(HOVER, &d(cx.rng.choice(&[-1, 0, 0x10, 0x17])));
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    data.put(TIP_SHOWN, &[cx.rng.randrange_to(2) as u8]);
    data.put(CITIZENS_DUE, &[cx.rng.randrange_to(2) as u8]);
    let citizen = cx.rng.choice(&[-1, 0, 1]);
    let row = cx.rng.choice(&[-1, 0, 2]);
    data.put(HOVER_CITIZEN, &words(&[citizen, row]));
    data.put(SCROLL, &d(cx.rng.choice(&[0, 1])));
    for at in [LIST_BOX, PANEL_BOX, MODEL_BOX] {
        data.put(at, &boxed(cx));
    }
    // What the methods reach of the game.
    let advisors = cx.places["advisors"];
    write_table(cx, advisors, &[(0x114, "thiscall0")])?;
    let grid = cx.places["map_grid_object"];
    write_table(cx, grid, &[(0x110, "thiscall0")])?;
    // Its sprites of the resources (map_resource_sprite, 0x004cd290: those of the map at 0x3eac, the small
    // ones at 0x3eb0), one of each GOOD record, their widths and heights at 0x18 as cut.
    for (at, size) in [(0x3EAC, 0x32), (0x3EB0, 0x18)] {
        let mut sprites = Sparse::new(0x2C * GOODS);
        for k in 0..GOODS {
            sprites.put(0x2C * k + 0x18, &words(&[size, size]));
        }
        let placed = place_sparse(cx, &sprites)?;
        cx.st.write(grid + at, &d(placed));
    }
    let mut popup = Sparse::new(0x2140);
    popup.put(0, &d(table(cx, &[(0x170, "thiscall6")])?));
    let at = place_sparse(cx, &popup)?;
    cx.st.write(POPUP_FORM, &d(at));
    let icons_n = q.n.max(1) as usize;
    let mut icons = Sparse::new(0x2C * icons_n);
    for b in 0..icons_n {
        let w = cx.rng.choice(&[16, 32]);
        let h = cx.rng.choice(&[16, 32]);
        icons.put(0x2C * b + 0x18, &words(&[w, h]));
    }
    let at = place_sparse(cx, &icons)?;
    cx.st.write(cx.places["building_icons"], &d(at));
    for name in ["maintenance_icon", "tourism_icon", "culture_icon", "happy_icon"] {
        let v = cx.rng.choice(&[0, 4, 12]);
        cx.st.write(cx.places[name] + 0x10, &d(v));
        let v = cx.rng.choice(&[0, 6]);
        cx.st.write(cx.places[name] + 0x24, &d(v));
    }
    // The difficulty levels' cost factors (their 0x68), which the owner's food cost factor reads by the
    // game's level (its 0x2c).
    let mut levels = Sparse::new(0x7C * 8);
    for k in 0..8 {
        levels.put(0x7C * k + 0x68, &d(cx.rng.choice(&[1, 4, 10, 20])));
    }
    let at = place_sparse(cx, &levels)?;
    uq::scenario_array(cx, "difficulties", at, 8);
    let v = cx.rng.randrange_to(8);
    cx.st.write(cx.places["game"] + 0x2C, &d(v));
    // The players' spare copies of each resource (their 0x1618), which the strategic resources' counts show.
    let spare: Vec<u8> = (0..64).map(|_| cx.rng.randrange_to(4) as u8).collect();
    let spare = place_bytes(cx, &spare)?;
    for k in 0..32 {
        cx.st.write(players + cq::PLAYER_SIZE * k + 0x1618, &d(spare));
    }
    // Their eras, which the screen's art is of, and their rates of luxury, science and tax in tenths, which
    // add up to ten, where the city world leaves them unset.
    let mem = snapshot(cx);
    for k in 0..32 {
        let p = players + cq::PLAYER_SIZE * k;
        if mem.read(cx.st, p + PLAYER_ERA, 4).is_none() {
            let v = cx.rng.randrange_to(4);
            cx.st.write(p + PLAYER_ERA, &d(v));
        }
        if mem.read(cx.st, p + PLAYER_RATES, 12).is_none() {
            let lux = cx.rng.choice(&[0, 0, 1, 2, 4]);
            let sci = cx.rng.randrange_to(11 - lux);
            cx.st.write(p + PLAYER_RATES, &words(&[lux, sci, 10 - lux - sci]));
        }
    }
    // The picture that pcx_read's stub gives its art (marks::hall_of_fame::HOF_IMAGE): its width and height (slots
    // 0xd8 and 0xdc), of a size from ART_SIZE.
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 22, 50, 100, 200])));
    // The arrays of sprites its art deletes and makes anew: none, or one of a deleting destructor (slot 0).
    let old = table(cx, &[(0, "thiscall1")])?;
    for at in OLD_ARRAYS {
        let v = if cx.rng.random() < 0.5 { 0 } else { place_bytes(cx, &d(old))? };
        data.put(at, &d(v));
    }
    let a = place_sparse(cx, &data)?;
    cx.ctx.set(Form { boxes: [CITIZENS_BOX, LIST_BOX, PANEL_BOX], data, regions: rects, fixed_point: None, boxes_all: None, region: None });
    Ok(a)
}

/// The world's buildings' culture and contentment (BLDG's 0x98 and 0xb4), an icon each on the improvements'
/// list: the editor's small numbers, not the world's random bytes; and the names of the buildings and unit
/// types (BLDG's 0x44, PRTO's 0x8), which the production's line copies, where the world leaves them unnamed.
pub(crate) fn small_numbers(cx: &mut Cx, q: &CityQuery) {
    let mem = snapshot(cx);
    if q.types_at != 0 {
        for t in 0..q.types {
            let at = q.types_at + 0x138 * t + 8;
            if mem.read(cx.st, at, 1).is_none() {
                cx.st.write(at, &ljust(format!("Unit {t}").as_bytes(), 32));
            }
        }
    }
    if q.buildings_at == 0 {
        return;
    }
    for b in 0..q.n {
        let v = cx.rng.choice(&[0, 0, 1, 2, 3, 5]);
        cx.st.write(q.buildings_at + BUILDING_CULTURE + 0x110 * b, &d(v));
        let v = cx.rng.choice(&[0, 0, 1, 2, 3]);
        cx.st.write(q.buildings_at + BUILDING_HAPPY + 0x110 * b, &d(v));
        let at = q.buildings_at + 0x110 * b + 0x44;
        if mem.read(cx.st, at, 1).is_none() {
            cx.st.write(at, &ljust(format!("Building {b}").as_bytes(), 32));
        }
    }
}

fn building(cx: &mut Cx) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a city-form-building needs a city-world before it").clone();
    assert!(q.buildings_at != 0, "a city-form-building needs a city-world before it");
    let n = if q.n == 0 {
        // A world of one building, in the room the world left for it.
        let one = cq::buildings(cx.rng, 1, cq::KNOWN, q.goods, false, 0);
        cx.st.write_sparse(q.buildings_at, &one);
        cx.st.write(cx.places["scenario_building_count"], &d(1));
        cx.ctx.get_mut::<CityQuery>().unwrap().n = 1;
        let q = cx.ctx.get::<CityQuery>().unwrap().clone();
        small_numbers(cx, &q);
        1
    } else {
        q.n
    };
    Ok(cx.rng.randrange_to(n))
}

fn point(cx: &mut Cx, axis: usize, edge: Option<usize>) -> i64 {
    let f = cx.ctx.get_mut::<Form>().expect("a city-form point needs a city-form before it");
    if let (0, Some(e @ 4..)) = (axis, edge) {
        // The fixed panels are placed relative to the background picture, rather than any of the form's
        // stored boxes (mouse_move).
        let left = (1024 - f.data.get_u32(CITIZENS_SIZE)).div_euclid(2);
        let top = (768 - f.data.get_u32(CITIZENS_SIZE + 4)).div_euclid(2);
        let [x, y] = [[0xE0, 0x210], [0xA0, 0x210], [0x120, 0x210], [0x120, 0x240], [0xA0, 0x2D0], [1, 1]][e - 4];
        // On the screen, where the mouse is.
        f.fixed_point = Some([(left + x).max(0).min(1023), (top + y).max(0).min(767)]);
    }
    if let Some(p) = f.fixed_point {
        return p[axis] & M32;
    }
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[3.0, 2.0, 2.0, 1.0]),
    };
    if e == 3 {
        // Anywhere, or now and then in one of its mouse's regions (the same one for both axes, where the
        // state has them). Or in one of its controls' boxes (0x66cc to 0x68bc), which the mouse's moves test
        // one by one.
        if f.boxes_all.is_none() {
            f.boxes_all = Some((BOXES..BOXES_END).step_by(16).map(|at| rect_of(&f.data, at)).collect());
        }
        let regions: Vec<[i64; 4]> = f.regions.iter().chain(f.boxes_all.as_ref().unwrap()).copied().collect();
        if cx.rng.random() < 0.75 {
            if axis == 0 || f.region.is_none() {
                f.region = Some(cx.rng.randrange_to(regions.len() as i64) as usize);
            }
            let rc = regions[f.region.unwrap()];
            return cx.rng.randrange(rc[axis], rc[axis + 2].max(rc[axis] + 1)) & M32;
        }
        return cx.rng.randrange_to(if axis == 0 { 1024 } else { 768 });
    }
    let at = f.boxes[e];
    let lo = field(&f.data, at + 4 * axis);
    let hi = field(&f.data, at + 8 + 4 * axis);
    cx.rng.randrange(lo, hi.max(lo) + 1) & M32
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "city-form" => int(form(cx, edge)?),
        "city-form-city" => {
            let q = cx.ctx.get::<CityQuery>().expect("a city-form-city needs a city-world before it");
            if edge == Some(0) {
                return int(q.cities[q.own as usize]);
            }
            int(cx.rng.choice(&q.cities))
        }
        "city-form-key" => {
            let k = edge_or_choice(cx, edge, &KEYS);
            int(k | cx.rng.choice(&[0, 0, 0, 0x10000, 0x20000]))
        }
        "city-form-goods" => {
            // Each record's fields (biq/resource.h): its name and Civilopedia key, its type, its icon among the
            // map's sprites of the resources (one of each record, as the game's art has), the advance it needs
            // and its yields.
            let mut data = Sparse::new(GOOD_SIZE * GOODS);
            for g in 0..GOODS {
                let at = GOOD_SIZE * g;
                data.put(at, &d(0));
                data.put(at + 4, &ljust(format!("Good {g}").as_bytes(), 24));
                data.put(at + 0x1C, &ljust(format!("GOOD_{g}").as_bytes(), 32));
                data.put(at + GOOD_TYPE, &d(cx.rng.randrange_to(3)));
                // Its appearance and disappearance ratios, as the install's scenarios have them.
                let appear = real_biq::field_value(cx.rng, "GOOD", 0x40, 4, true, Some(160))?;
                let disappear = real_biq::field_value(cx.rng, "GOOD", 0x44, 4, true, Some(10))?;
                data.put(at + 0x40, &words(&[appear, disappear]));
                let other = cx.rng.randrange_to(GOODS as i64);
                data.put(at + 0x48, &d(cx.rng.choice(&[g as i64, other])));
                data.put(at + 0x4C, &d(cx.rng.choice(&[-1, -1, 3])));
                for f in [0x50, 0x54, 0x58] {
                    data.put(at + f, &d(cx.rng.choice(&[0, 0, 1, 2])));
                }
            }
            int(place_sparse(cx, &data)?)
        }
        "city-form-good-count" => {
            let e = edge_or_randrange(cx, edge, GOOD_COUNTS.len() as i64);
            int(GOOD_COUNTS[e])
        }
        "city-form-building" => int(building(cx)?),
        "city-form-x" => int(point(cx, 0, edge)),
        "city-form-y" => int(point(cx, 1, edge)),
        _ => panic!("city_screen: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("city-form", 3, &["thiscall0", "thiscall1", "thiscall3", "thiscall6", "art_size", "hash_key_index"]).wide(),
        KindDecl::new("city-form-key", 16),
        KindDecl::new("city-form-x", 10),
        KindDecl::new("city-form-y", 4),
        KindDecl::new("city-form-building", 1),
        KindDecl::new("city-form-goods", 1),
        KindDecl::new("city-form-good-count", 3),
        KindDecl::new("city-form-city", 2),
    ];
    common::module("city_screen", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
