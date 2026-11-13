//! The military advisor's screen (civ3/ui/advisor_military.cpp, advisor_military_draw.cpp).
//!
//! - military-form: its form as its constructor (0x0056da90) and show leave it: a window's vtable with
//!   the slots its methods call, its labels, its panels' rectangles, the scroll bars' places, the lists'
//!   choices and scrolls, and its map's view;
//! - military-form-surface: the same form's surface, 0x274 into it, as the surface's vtable's
//!   destructor takes it;
//! - military-rows: one of its two tables of rows, each row a text, two numbers and a flag;
//! - military-city: a city of the query world (the trader-screen's) in the list's panel's row;
//! - military-player: the player a list is of: the person on the screen or the one the form shows.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, ESP0};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::consts::{ART_SIZE, SPAWNED_UNIT};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::unit_queries::{UnitRules, FULL_UNIT_SIZE, TYPE_ABILITIES};
use civ3_gen_world::world::unit_init;
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

const FORM_SIZE: usize = 0x28E00;
const SURFACE: i64 = 0x274;
const ROW: i64 = 0x1C;
const SURFACE_SIZE: usize = 0x340;
const WINDOW_FLAGS: usize = 0x9C;
const WINDOW_AREA: usize = 0x1AC;
const WINDOW_PLACE: usize = 0x1BC;
const PLAYER_RACE: i64 = 0x20;
const TYPE_MOVEMENT: i64 = 0x70;
const PLAYER_GOVERNMENT: i64 = 0xA0;
const PLAYER_TYPE_COUNTS: i64 = 0x15F0;
const LEADER: usize = 0x5F0;
const CLOSING: usize = 0x28D35;
// Its labels (#MILITARY_ADVISOR's 38 lines, of 0x104 bytes, and the buttons' eight).
const LABELS: usize = 0x5F8;
const LABEL_SIZE: usize = 0x104;
const LABEL_COUNT: usize = 46;
const SHOWN: usize = 0x35C4;
const MAP: usize = 0x3600;
// A bar's slots: shown at 4, hidden at 8.
const BARS: [usize; 2] = [0x150E4, 0x1C764];
const BAR_STRIDE: usize = 0x13C0;
const BAR_ROWS: usize = 6;
// Which of a list's two views is chosen, and the tab the pointer is on (none is -1).
const VIEWS: [usize; 2] = [0x35F2, 0x35F3];
const POINTED: usize = 0x35F4;
// The rows' scrolls, by city and by type, and the pages' first.
const SCROLLS: [usize; 4] = [0x3CD8, 0x3CF0, 0x3D08, 0x3D20];
const PAGES: [usize; 4] = [0x35C8, 0x35CC, 0x35D8, 0x35DC];
// The region map (0x60f240's) of its hot areas: tabs 0 to 3, the player's name 4, and 6 and 7 of the leaders'.
const REGIONS: usize = 0x100A8;
const REGION_RECTS: [(i64, i64, i64, i64, i64); 7] = [
    (0, 0x9D, 0x141, 0x18, 0xC),
    (1, 0xC2, 0x141, 0x18, 0xC),
    (2, 0x25A, 0x141, 0x18, 0xC),
    (3, 0x27F, 0x141, 0x18, 0xC),
    (4, 0x230, 0xF9, 0x18B, 0x28),
    (6, 0x184, 0x5C, 0x96, 0x2E),
    (7, 0x224, 0x6E, 0xFC, 0x62),
];
// Two tables of rows (0x5b8, 0x5d4) and the frame's menus: the chosen item (0x2190) and the items'
// ids and flags, which the menu's own functions make and which their stubs leave to the state.
const ROWS: [usize; 2] = [0x5B8, 0x5D4];
const ROW_COUNT: i64 = 24;
const MENU_ITEM: i64 = 0x578;
const MENU_COUNT: i64 = 0x2184;
const MENU_CHOSEN: i64 = 0x2190;
const MENU_ITEM_IDS: [i64; 5] = [0, 1, 2, 3, 8];

// The first unit of the world's unit list, or none.
fn first_unit(cx: &mut Cx) -> i64 {
    let Some(&list) = cx.places.get("unit_list") else { return 0 };
    let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return 0 };
    for id in 0..=(last as u32 as i32 as i64).clamp(-1, 256) {
        if let Some(object) = cx.st.read_word32(slots + 8 * id + 4) {
            if object != 0 {
                return object - 0x1C;
            }
        }
    }
    0
}

fn map_size(cx: &Cx) -> (i64, i64) {
    cx.ctx.world_map.as_ref().map_or((0, 0), |m| (m.width, m.height))
}

fn on_map(cx: &Cx, x: i64, y: i64) -> bool {
    let (width, height) = map_size(cx);
    x >= 0 && x < width && y >= 0 && y < height
}

// Zeros in the bytes of a record that no write holds.
fn zero_unset(cx: &mut Cx, at: i64, size: i64) {
    for o in 0..size {
        if cx.st.read_written(at + o, 1).is_none() {
            cx.st.write(at + o, &[0]);
        }
    }
}

fn rect_of(data: &mut Sparse, at: usize, left: i64, top: i64, right: i64, bottom: i64) {
    data.put(at, &words(&[left, top, right, bottom]));
}

// What the screen's texts and lists read of the world, which its maker leaves: the governments',
// types', cities' and units' names; each type a family of its own (0xa0 -1) but some kin of the first,
// with the players' counts of them; and some units taken from another civilization, of the person
// on the screen and of the others, and some of the person's own.
fn world(cx: &mut Cx) -> R<()> {
    let Some(q) = cx.ctx.get::<CityQuery>().cloned() else { return Ok(()) };
    let players = cx.places["players"];
    // Below the players, what a player of none (no one shown, a race no one plays) finds there, which
    // is another global's.
    cx.st.write(players - invariants::PLAYER_SIZE + PLAYER_RACE, &d(-1));
    cx.st.write(players - invariants::PLAYER_SIZE + 0x10F8, &d(0));
    let me = cx.ctx.screen_player.unwrap_or(1);
    if let Some(&governments) = cx.places.get("scenario_governments") {
        if let Some(base) = cx.st.read_word32(governments) {
            for p in 0..invariants::PLAYERS as i64 {
                if let Some(g) = cx.st.read_word32(players + invariants::PLAYER_SIZE * p + PLAYER_GOVERNMENT) {
                    cx.st.write(base + 0x1E8 * g + 0x2C, b"Monarchy\0");
                }
            }
        }
    }
    let types = q.types.max(1);
    // The unit that a player's new unit's stub gives (SPAWNED_UNIT), an upgrade's, whole: the upgrade
    // reads it (0x005c082b) past what the cities' world's smaller one holds.
    let mut spawned = Sparse::new(FULL_UNIT_SIZE as usize);
    unit_init(&mut spawned);
    spawned.put(0x38D, &[0]);
    spawned.put_u32(0x40, cx.rng.randrange_to(types));
    spawned.put_u32(0x34, me);
    spawned.put_u32(0x20, 0x1FF);
    spawned.put(0x74, &[0]);
    let spawned = place_sparse(cx, &spawned)?;
    cx.st.write(SPAWNED_UNIT, &d(spawned));
    let rules = cx.ctx.get::<UnitRules>().copied();
    let types_at = rules.map_or(q.types_at, |r| r.types);
    let types = rules.map_or(types, |r| r.n.max(types));
    if types_at != 0 {
        // Where the upgrade type's stub answers none, which the game's menu doesn't ask (its item needs a
        // type to upgrade to), the name it reads before the first.
        if rules.is_some() {
            // Other things of the state may lie there: the name ends at the first byte none of them holds.
            let mut at = types_at - 0x138 + 8;
            while let Some(byte) = cx.st.read_written(at, 1) {
                if byte[0] == 0 {
                    break;
                }
                at += 1;
            }
            if cx.st.read_written(at, 1).is_none() {
                cx.st.write(at, b"\0");
            }
        }
        for t in 0..types {
            let record = types_at + 0x138 * t;
            cx.st.write(record + 8, b"Spearman\0");
            let family = if t > 0 && cx.rng.random() < 0.2 { 0 } else { -1 };
            cx.st.write(record + 0xA0, &d(family));
            cx.st.write(record + 0x48, &d(cx.rng.choice(&[0, 0, 2])));
            // Some are leaders (ability 0x13), whom the leaders' panel lists.
            if cx.rng.random() < 0.4 {
                let abilities = cx.st.read_word32(record + TYPE_ABILITIES).unwrap_or(0) | 1 << 0x13;
                cx.st.write32(record + TYPE_ABILITIES, abilities);
            }
            // The stats a unit's menu shows (attack, defence, moves): a record's own, whatever its world
            // has not set.
            zero_unset(cx, record + 0x3C, 0x10);
            if cx.st.read_written(record + TYPE_MOVEMENT, 4).is_none() {
                cx.st.write32(record + TYPE_MOVEMENT, cx.rng.randrange(1, 9));
            }
        }
    }
    // Each player's units of each type, which its units' creation and loss keep (none of some), and what
    // its cities build: an improvement, or a unit of a type.
    for p in 0..invariants::PLAYERS as i64 {
        let held: Vec<u8> = (0..types).flat_map(|_| (cx.rng.choice(&[0i16, 0, 1, 1, 2, 5])).to_le_bytes()).collect();
        let counts = place_bytes(cx, &held)?;
        cx.st.write(players + invariants::PLAYER_SIZE * p + PLAYER_TYPE_COUNTS, &d(counts));
    }
    for city in &q.cities {
        cx.st.write(city + 0x1E0, b"Rome\0");
        let kind = cx.rng.choice(&[1, 2, 2]);
        let id = cx.rng.randrange_to(types.max(1));
        cx.st.write(city + 0x4C, &words(&[id, kind]));
    }
    if let Some(&list) = cx.places.get("unit_list") {
        let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return Ok(()) };
        for id in 0..=(last as u32 as i32 as i64).clamp(-1, 256) {
            let Some(object) = cx.st.read_word32(slots + 8 * id + 4) else { continue };
            if object == 0 {
                continue;
            }
            let unit = object - 0x1C;
            // Its moves and state, which a new unit's constructor clears.
            zero_unset(cx, unit + 0x44, 0x2C);
            // Fortified or not, which the menu's first label tells.
            cx.st.write32(unit + 0x64, cx.rng.choice(&[0, 0, 1]));
            cx.st.write(unit + 0x74, if cx.rng.random() < 0.5 { &b"Alexander\0"[..] } else { &b"\0"[..] });
            if cx.rng.random() < 0.4 {
                cx.st.write32(unit + 0x34, me);
            }
            if cx.rng.random() < 0.5 {
                let other = cx.rng.randrange_to(invariants::PLAYERS as i64);
                if let Some(race) = cx.st.read_word32(players + invariants::PLAYER_SIZE * other + PLAYER_RACE) {
                    cx.st.write32(unit + 0x38, race);
                }
            }
        }
    }
    Ok(())
}

fn form(cx: &mut Cx) -> R<i64> {
    art(cx)?;
    world(cx)?;
    let mut data = Sparse::new(FORM_SIZE);
    // What the make (0x0056da90) clears: its pointer's state, its lists' pages and scrolls, the bars'
    // ranges, the cursor's flag (0x28d34, which the pointer's kind sets), and its rectangles.
    data.put(0x5B4, &[0xFF; 4]);
    data.put(0x35B4, &[0; 0x50]);
    data.put(0x3CD8, &[0; 0x70]);
    data.put(0xFD58, &[0; 0x350]);
    data.put(0x28CE4, &[0; 0x58]);
    // The bars' ranges, as the draw leaves them.
    data.put(0x28CE4, &words(&[3, 3, 3, 3]));
    data.put(0x28CF4, &words(&[0, 2, 0, 5, 1, 0, 2, 0, 5, 1, 0, 0]));
    data.put(0x28D24, &words(&[2, 2, 1, 2]));
    // The unit or the city the pointer last lit, by the draw's choice.
    // One on the map: the game's are, and the map's offset leaves its outputs unset off it (0x0057a7b1).
    let mut pointed = if cx.rng.random() < 0.5 { first_unit(cx) } else { 0 };
    if pointed != 0 {
        let x = cx.st.read_word32(pointed + 0x24).unwrap_or(-1) as u32 as i32 as i64;
        let y = cx.st.read_word32(pointed + 0x28).unwrap_or(-1) as u32 as i32 as i64;
        if !on_map(cx, x, y) {
            pointed = 0;
        }
    }
    data.put(0x35B4, &d(pointed));
    if pointed == 0 && cx.rng.random() < 0.6 {
        if let Some(q) = cx.ctx.get::<CityQuery>().cloned() {
            let city = q.cities[0];
            let place = cx.st.read_word32(city + 0x24).unwrap_or(-1) as u32;
            if on_map(cx, (place & 0xFFFF) as u16 as i16 as i64, (place >> 16) as u16 as i16 as i64) {
                data.put(0x35BC, &d(city));
            }
        }
    }
    data.put(0x35B8, &d(pointed & -2 * cx.rng.randrange_to(2)));
    let slots = [(0x8, "thiscall0"), (0x124, "thiscall0"), (0xD4, "thiscall1")];
    data.put(0, &d(table(cx, &slots)?));
    data.put(CLOSING, &[cx.rng.randrange_to(2) as u8]);
    for k in 0..LABEL_COUNT {
        data.put(LABELS + LABEL_SIZE * k, format!("L{k}\0").as_bytes());
    }
    // The window it is in, as the advisors' form is.
    let mut parent = Sparse::new(0x1D0);
    parent.put(0, &d(table(cx, &[(0xD4, "thiscall1")])?));
    parent.put(WINDOW_FLAGS, &d(0));
    parent.put(WINDOW_AREA, &words(&[0, 0]));
    parent.put(WINDOW_PLACE, &words(&[0, 0]));
    data.put(0x130, &d(place_sparse(cx, &parent)?));
    // Its place in that window, which a menu opens by (window_to_screen): inside it, or by its own.
    data.put(WINDOW_FLAGS, &d(cx.rng.choice(&[0, 0x20, 0x8020])));
    data.put(WINDOW_AREA, &words(&[0, 0]));
    data.put(WINDOW_PLACE, &words(&[0, 0]));
    // The surface as the form's constructor leaves it, with no font of its own yet.
    data.put(SURFACE as usize, &vec![0; SURFACE_SIZE]);
    // The first leader it remembers, one of the list's units, or none (as its constructor and a new list).
    let leader = if cx.rng.random() < 0.5 { first_unit(cx) } else { 0 };
    data.put(LEADER, &d(leader));
    data.put(LEADER + 4, &d(cx.rng.choice(&[0, 1, 3, 30])));
    let bar = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
    // The bars and buttons the draw hides and the make makes.
    for k in 0..BAR_ROWS {
        for at in [0x3D48, 0x8F98, 0x6670, 0xB8C0] {
            data.put(at + 0x6D4 * k, &d(bar));
        }
    }
    for k in 0..2 {
        for at in [0xE1E8, 0xEFA0] {
            data.put(at + 0x6D4 * k, &d(bar));
        }
    }
    for at in [0x23DE4, 0x251A4, 0x26564, 0x27924, 0x3604, 0x101E4, 0x115A4, 0x12964, 0x13D24] {
        data.put(at, &d(bar));
    }
    for at in BARS {
        for k in 0..BAR_ROWS {
            data.put(at + BAR_STRIDE * k, &d(bar));
        }
    }
    for at in VIEWS {
        data.put(at, &[cx.rng.randrange_to(2) as u8]);
    }
    data.put(0x35F0, &[cx.rng.randrange_to(2) as u8]);
    data.put(POINTED, &d(cx.rng.randrange(-1, 4)));
    for at in SCROLLS {
        for k in 0..BAR_ROWS {
            data.put(at + 4 * k, &d(cx.rng.choice(&[0, 0, 1, 7])));
        }
    }
    let mut pages = [0i64; 4];
    for (k, at) in PAGES.iter().enumerate() {
        pages[k] = cx.rng.choice(&[0, 0, 1, 6]);
        data.put(*at, &d(pages[k]));
    }
    // Where the city list's last slot is empty, a row one past a player's last city would have the hit read
    // through null (military_advisor_city_row_hit, 0x0057080d), as the original does: the lists' pages are
    // their first, from which a row on the page never reaches past the cities (the hit's bound, 0x0057055f).
    if !last_slot_held(cx) {
        for k in [2, 3] {
            pages[k] = 0;
            data.put(PAGES[k], &d(0));
        }
    }
    let shown = cx.rng.choice(&[-1, 0, 1, 2, 3]);
    data.put(SHOWN, &d(shown));
    // The rows the draw last counted of each list (0x35d0 and 0x35d4 by type, 0x35e0 and 0x35e4 by city):
    // military_advisor_draw_cities (0x00572190) writes the cities it counted from the list's first, or the
    // player's city count (0x194) where it stopped past its page's six.
    if let Some(q) = cx.ctx.get::<CityQuery>().cloned() {
        let me = cx.ctx.screen_player.unwrap_or(1);
        let owners = listed_owners(cx, &q);
        let count = |p: i64| owners.iter().filter(|o| **o == p).count() as i64;
        let players = cx.places["players"];
        let total = |cx: &mut Cx, p: i64, page: i64| {
            let n = count(p);
            if n > page + 6 { cx.st.read_word32(players + invariants::PLAYER_SIZE * p + 0x194).unwrap_or(n as u32 as i64) } else { n }
        };
        let mine = total(cx, me, pages[2]);
        data.put(0x35E0, &d(mine));
        let theirs = if shown < 0 { 0 } else { total(cx, shown, pages[3]) };
        data.put(0x35E4, &d(theirs));
    }
    for at in [0x35D0, 0x35D4] {
        data.put(at, &d(cx.rng.randrange(0, 7)));
    }
    data.put(0x10018, &words(&[0x26E, 0x90, 0x322, 0xC5]));
    for (rect, right) in [(0xFF98, 0xB5), (0xFFA8, 0xDA), (0xFFB8, 0x272), (0xFFC8, 0x297)] {
        rect_of(&mut data, rect, right - 0x18, 0x141, right, 0x14D);
    }
    rect_of(&mut data, 0xFFD8, 0x4F, 0xF9, 0x211, 0x121);
    rect_of(&mut data, 0x10068, 0x184, 0x5C, 0x21A, 0x8A);
    rect_of(&mut data, 0x10078, 0x184, 0x8E, 0x21A, 0xBC);
    rect_of(&mut data, 0x10088, 0x224, 0x6E, 0x320, 0xD0);
    rect_of(&mut data, 0x10028, 0x9C, 0x2A9, 0x136, 0x2C9);
    rect_of(&mut data, 0x10038, 0x154, 0x2A9, 0x1AC, 0x2C9);
    rect_of(&mut data, 0x10048, 0x262, 0x2A9, 0x2FC, 0x2C9);
    rect_of(&mut data, 0x10058, 0x31A, 0x2A9, 0x372, 0x2C9);
    data.put(0xFFF8, &words(&[0x24C, 0x104, 0x260, 0x118]));
    rect_of(&mut data, 0xFFE8, 0x230, 0xF9, 0x3BB, 0x121);
    // The rows' rectangles the wheel reads (0xfd58, 0xfe78 for the other's), as the make leaves them.
    for (at, left, right) in [(0xFD58, 0x67, 0x211), (0xFE78, 0x225, 0x3B0)] {
        for k in 0..BAR_ROWS as i64 {
            let top = 0x165 + 0x2D * k;
            rect_of(&mut data, at + 0x10 * k as usize, left, top, right, top + 0x2D);
        }
    }
    // The rows' names and the rest of them, the player's and the other's, as the make leaves them
    // (0x0056da90).
    for (at, left, right) in [(0xFDB8, 0x67, 0xB7), (0xFE18, 0xB7, 0x211), (0xFED8, 0x22C, 0x27C), (0xFF38, 0x27C, 0x3B0)] {
        for k in 0..BAR_ROWS as i64 {
            let top = 0x165 + 0x2D * k;
            // The last column's narrow rows have no room for a unit's picture (0x00572340).
            let right = if cx.rng.random() < 0.15 { left + 0x29 } else { right };
            rect_of(&mut data, at + 0x10 * k as usize, left, top, right, top + 0x2D);
        }
    }
    let hit_rects = {
        let mut bytes = Vec::new();
        for (id, left, top, w, h) in REGION_RECTS {
            bytes.extend_from_slice(&words(&[0, left, top, left + w, top + h, 0, id, 0]));
        }
        place_bytes(cx, &bytes)?
    };
    // None yet where the make adds them.
    if cx.ctx.function == "military_advisor_reset" {
        data.put(REGIONS + 0x50, &words(&[0, 0, 0]));
    } else {
        data.put(REGIONS + 0x50, &words(&[hit_rects, REGION_RECTS.len() as i64, REGION_RECTS.len() as i64]));
    }
    for at in ROWS {
        let table = list_rows(cx)?;
        let made = cx.rng.randrange_to(2);
        let me = cx.ctx.screen_player.unwrap_or(1);
        data.put(at, &words(&[0, table, table + ROW * ROW_COUNT, table + ROW * ROW_COUNT, made, if made != 0 { 3 } else { 0 }, if made != 0 { me } else { -1 }]));
    }
    menus(cx)?;
    tile_marks(cx);
    // The advisors' form, which the leaders and the menus close: its slot 0x114.
    if let Some(&advisors) = cx.places.get("advisors") {
        let slots = table(cx, &[(0x114, "thiscall0")])?;
        cx.st.write(advisors, &d(slots));
    }
    // The map's view: how it fits (0x84c), the room it has (0x850) and its picture's size (0xb10).
    let mut view = Sparse::new(0xB20);
    view.put(0x84C, &d(cx.rng.choice(&[0, 1, 2])));
    // Its surface (0x858), whose copy to the form's goes through its image's slot 0x40, or none.
    view.put(0x858 + 4, &d(0));
    view.put(0x850, &words(&[0x2C0, 0x90]));
    view.put(0xB10, &words(&[0x200, 0x70]));
    data.put(MAP, &d(place_sparse(cx, &view)?));
    // The surface's image, whose slot 0xc0 is its transparent colour, or none as it opens.
    let image = if cx.rng.random() < 0.8 {
        let slots = table(cx, &[(0x40, "thiscall3"), (0xC0, "art_size")])?;
        place_bytes(cx, &d(slots))?
    } else {
        0
    };
    data.put(SURFACE as usize + 4, &d(image));
    place_sparse(cx, &data)
}

// What a unit's picture and its title's background read of the game: each player's colour scheme
// (0x10f8) with its palette object in the table (none as the art loads), the icons (made with no
// surface of their own here, which the palette's setting skips), and the advisors' background with
// its image's width.
fn art(cx: &mut Cx) -> R<()> {
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[22, 50, 100, 200])));
    if let (Some(&players), Some(&schemes)) = (cx.places.get("players"), cx.places.get("player_palettes")) {
        let palette = table(cx, &[(0x10, "thiscall3")])?;
        let palette = place_bytes(cx, &d(palette))?;
        for k in 0..8 {
            let with = if cx.rng.random() < 0.8 { palette } else { 0 };
            let scheme = place_bytes(cx, &words(&[0, with]))?;
            cx.st.write(schemes + 4 * k, &d(scheme));
        }
        for p in 0..invariants::PLAYERS as i64 {
            let scheme = cx.rng.randrange_to(8);
            cx.st.write(players + invariants::PLAYER_SIZE * p + 0x10F8, &d(scheme));
        }
    }
    if let Some(&icons) = cx.places.get("unit_icons") {
        let at = place_bytes(cx, &vec![0; 8 * 0x2C])?;
        cx.st.write(icons, &d(at));
    }
    if let Some(&back) = cx.places.get("advisor_background") {
        let image = table(cx, &[(0x40, "thiscall3"), (0xD8, "art_size"), (0xDC, "art_size")])?;
        let image = place_bytes(cx, &d(image))?;
        cx.st.write(back + 4, &d(if cx.rng.random() < 0.8 { image } else { 0 }));
    }
    Ok(())
}

// A table of ROW_COUNT rows: its vector of what a type lists, the type and whether it is one.
fn list_rows(cx: &mut Cx) -> R<i64> {
    let unit = first_unit(cx);
    let types = cx.ctx.get::<CityQuery>().map_or(1, |q| q.types.max(1));
    let mut bytes = Vec::new();
    for _ in 0..ROW_COUNT {
        let used = cx.rng.choice(&[0, 0, 1, 3]);
        let units = vec![unit; 10];
        let list = place_bytes(cx, &words(&units))?;
        let row_type = cx.rng.randrange_to(types);
        bytes.extend_from_slice(&words(&[0, list, list + 40, list + 40, used, row_type, 1]));
    }
    place_bytes(cx, &bytes)
}

fn tile_marks(cx: &mut Cx) {
    // And what city_draw_units' stub would have written of how far it drew, in a city row's frame.
    let row = match cx.ctx.function.as_str() {
        "military_advisor_draw_city_row" => Some(0),
        "military_advisor_draw_cities" => Some(0x30),
        "military_advisor_draw" => Some(0x18 + 0x30),
        _ => return,
    };
    if let Some(depth) = row {
        let drawn = cx.rng.choice(&[0, 0x40, 0x180, 0x1C0]);
        cx.st.write(ESP0 - ESP_SHIFT - depth - 0x38C + 0x2C, &d(drawn));
    }
}

// The military advisor's menus, in the frames where the function under test has them: the chosen item
// and the items, which the stubs of the menu's constructor and add leave to the state. Both sides'
// frames hold them at the same place.
fn menus(cx: &mut Cx) -> R<()> {
    let entries: &[i64] = match cx.ctx.function.as_str() {
        "military_advisor_choose_player" => &[0x21C0],
        "military_advisor_left_click" => &[0x1C + 0x21C0],
        "military_advisor_unit_menu" => &[0x224C - 0x8C],
        "military_advisor_right_click" => &[0x14 + 0x10 + 0x224C - 0x8C],
        _ => &[],
    };
    for below in entries {
        let menu = ESP0 - ESP_SHIFT - below;
        // The count, of which the open's stub chooses (late.rs), or none where no open comes.
        cx.st.write(menu + MENU_CHOSEN, &d(-1));
        cx.st.write(menu + MENU_COUNT, &d(MENU_ITEM_IDS.len() as i64));
        for (k, id) in MENU_ITEM_IDS.iter().enumerate() {
            let at = menu + MENU_ITEM + 0x1C * k as i64;
            cx.st.write(at + 8, &d(*id));
            cx.st.write(at + 0xC, &d(1));
        }
    }
    Ok(())
}

// A std::vector of rows (military_advisor_show's): empty or a few rows, with its storage or none yet,
// each row's own vector at 4 to 0xc, empty.
fn rows(cx: &mut Cx) -> R<i64> {
    let n = cx.rng.choice(&[0, 1, 3, 17]);
    let first = if n == 0 && cx.rng.random() < 0.5 {
        0
    } else {
        place_bytes(cx, &vec![0; (ROW * n.max(1)) as usize])?
    };
    let end = if first != 0 { first + ROW * n } else { 0 };
    place_bytes(cx, &words(&[0, first, end, end]))
}

// Where the pointer is: on an area the screen answers to, or anywhere.
const SPOTS: [(i64, i64); 29] = [
    (0xA0, 0x145), (0xC8, 0x145), (0x260, 0x145), (0x285, 0x145), (0x240, 0x100), (0x200, 0x60), (0x280, 0x80),
    (0x100, 0x280), (0xA0, 0x2A0), (0x160, 0x2A0), (0x260, 0x2A0), (0x320, 0x2A0), (0x100, 0x170), (0x280, 0x170), (0x280, 0xA0),
    // The bottom panels' columns of icons, the taken's three and the lost's two, the player's and the
    // other's.
    (0xA0, 0x2B5), (0xDC, 0x2B5), (0x118, 0x2B5), (0x158, 0x2B5), (0x194, 0x2B5), (0x266, 0x2B5), (0x2A2, 0x2B5),
    (0x2DE, 0x2B5), (0x31E, 0x2B5), (0x35A, 0x2B5),
    // The lists' city names, the player's and the other's.
    (0x80, 0x170), (0x80, 0x1C8), (0x240, 0x170), (0x240, 0x1A0),
];
// The areas of the map (REGION_RECTS) that SPOTS begins with.
const SPOTS_ON_REGIONS: usize = 7;
// The mouse move's region local, below its entry's esp.
const REGION_LOCAL: i64 = 4;
struct Pointer(i64);
#[derive(Clone, Copy)]
struct CityRows(i64, i64);
#[derive(Clone, Copy)]
struct ListRow(i64);
#[derive(Clone)]
struct FormAt(i64);

fn pointer_x(cx: &mut Cx) -> i64 {
    let k = cx.rng.randrange_to(SPOTS.len() as i64 + 3) as usize;
    let (x, y) = if k < SPOTS.len() { SPOTS[k] } else { (cx.rng.randrange_to(1024), cx.rng.randrange_to(768)) };
    cx.ctx.set(Pointer(y));
    // The leaders' cursor, set while the pointer was over their areas (0x0056fc52), is still set when
    // it next moves, to anywhere. Off every region the original reads its region local unset, whatever
    // earlier code left: 6 or 7 keeps the cursor (docs/re/departures.md, "The military advisor's cursor").
    if cx.ctx.function == "military_advisor_mouse_move" {
        if let Some(form) = cx.ctx.get::<FormAt>().cloned() {
            let cursor = cx.rng.randrange_to(2) as u8;
            cx.st.write(form.0 + 0x28D34, &[cursor]);
            if k >= SPOTS_ON_REGIONS {
                let stale = cx.rng.choice(&[6, 7, 0, 3]);
                cx.st.write(ESP0 - ESP_SHIFT - REGION_LOCAL, &d(stale));
            }
        }
    }
    x
}

// Whether the city list's last slot holds an object, which a city row one past a player's last city takes.
fn last_slot_held(cx: &mut Cx) -> bool {
    let list = cx.places["city_list"];
    match (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) {
        (Some(slots), Some(last)) if (last as u32 as i32) >= 0 => cx.st.read_word32(slots + 8 * last + 4).is_some_and(|i| i != 0 && i != 0x1C),
        _ => false,
    }
}

// The owners of the cities in the city list (its slots' ids), which the lists count.
fn listed_owners(cx: &mut Cx, q: &CityQuery) -> Vec<i64> {
    let Some(slots) = cx.st.read_word32(cx.places["city_list"] + 4) else { return Vec::new() };
    let mut out = Vec::new();
    for id in &q.listed {
        let Some(item) = cx.st.read_word32(slots + 8 * id + 4) else { continue };
        let Some(owner) = cx.st.read_written(item - 0x1C + 0x28, 1).map(|b| b[0] as i64) else { continue };
        out.push(owner);
    }
    out
}

fn query(cx: &Cx) -> CityQuery {
    cx.ctx.get::<CityQuery>().expect("the military advisor's lists need a trader-screen before them").clone()
}

// The players' contact as the lists read it: some see others' cities (bit 0x40), which the callers'
// filter passes; the form's list only ever asks of those.
fn seen_city(cx: &mut Cx) -> R<i64> {
    let q = query(cx);
    let at = cx.rng.randrange_to(q.cities.len() as i64) as usize;
    let city = q.cities[at];
    // Half of them building a unit (0x50 the kind of order 2, 0x4c its type).
    if cx.rng.random() < 0.5 {
        let unit_type = cx.rng.randrange_to(q.types.max(1));
        cx.st.write32(city + 0x4C, unit_type);
        cx.st.write32(city + 0x50, 2);
    }
    // The list shows only rows of those the player sees (0x00572190): the row's owner's embassy, by
    // the bit it tests.
    let me = cx.ctx.screen_player.unwrap();
    let owner = q.city_owners[at];
    if owner != me {
        let players = cx.places["players"];
        let at = players + invariants::PLAYER_SIZE * me + invariants::PLAYER_CONTACT + 4 * owner;
        let v = cx.st.read_word32(at).unwrap_or(0) & 1 | 0x40;
        cx.st.write32(at, v);
    }
    Ok(city)
}

fn value(cx: &mut Cx, base: &str) -> R<Val> {
    match base {
        "military-form" => {
            let at = form(cx)?;
            cx.ctx.set(FormAt(at));
            int(at)
        }
        "military-form-surface" => int(form(cx)? + SURFACE),
        "military-rows" => int(rows(cx)?),
        "military-city" => int(seen_city(cx)?),
        "military-unit" => int(first_unit(cx)),
        // The tile the map marks: a unit's or a city's, so on the map, or none as a draw with no point
        // passes (0x00573867): the map's offset leaves its outputs unset off the map (0x0057a7b1).
        "military-tile-x" => {
            let (width, height) = map_size(cx);
            let (width, height) = (width.max(1), height.max(1));
            let (x, y) = if cx.rng.random() < 0.2 { (-1, -1) } else { (cx.rng.randrange_to(width), cx.rng.randrange_to(height)) };
            cx.ctx.set(Pointer(y));
            int(x)
        }
        "military-x" => int(pointer_x(cx)),
        "military-y" | "military-tile-y" => int(cx.ctx.get::<Pointer>().expect("a y needs its x before it").0),
        "military-rect" => int(place_bytes(cx, &words(&[0x67, 0x165, 0x211, 0x192]))?),
        "military-player" => {
            let q = query(cx);
            int(cx.rng.choice(&q.owners))
        }
        // A city's row of a list, as the hit test asks of it (0x00570680): the row is one the draw drew,
        // so the page and the row are within the player's cities.
        "military-city-player" => {
            let q = query(cx);
            let owners = listed_owners(cx, &q);
            let with: Vec<i64> = q.owners.iter().copied().filter(|p| owners.contains(p)).collect();
            // A world whose list holds no city has no row to ask of: it is made again.
            if with.is_empty() {
                return Err(GenError::NoRoom("no player has a city in the list".to_owned()));
            }
            let p = cx.rng.choice(&with);
            let n = owners.iter().filter(|o| **o == p).count() as i64;
            cx.ctx.set(CityRows(n, 0));
            int(p)
        }
        "military-city-page" => {
            let CityRows(n, _) = *cx.ctx.get::<CityRows>().expect("a page needs its player");
            let page = cx.rng.randrange(0, n);
            cx.ctx.set(CityRows(n, page));
            int(page)
        }
        "military-city-row" => {
            // Up to one past the player's last city, which the hit's bound allows (0x0057055f), where the list's
            // last slot holds an object for the original to take; an empty last slot it would read through null.
            let CityRows(n, page) = *cx.ctx.get::<CityRows>().expect("a row needs its page");
            let past = i64::from(last_slot_held(cx));
            int(cx.rng.randrange(0, (n - page + past).min(6)))
        }
        // A row of the lists and the list, of the form: a city's list only where that row holds a city
        // (its page's first plus the row, of the player's or the shown player's cities).
        "military-list-row" => {
            let r = cx.rng.randrange(0, 6);
            cx.ctx.set(ListRow(r));
            int(r)
        }
        "military-list" => {
            let q = query(cx);
            let ListRow(r) = *cx.ctx.get::<ListRow>().expect("a list needs its row");
            let form = cx.ctx.get::<FormAt>().expect("a list needs its form").0;
            let field = |cx: &mut Cx, at: i64| cx.st.read_word32(form + at).unwrap_or(0) as u32 as i32 as i64;
            let owners = listed_owners(cx, &q);
            let count = |p: i64| owners.iter().filter(|o| **o == p).count() as i64;
            let me = cx.ctx.screen_player.unwrap_or(1);
            let shown = field(cx, SHOWN as i64);
            let mut lists = vec![2, 3];
            // Up to one past the last city, as the city's row lookup allows (military-city-row).
            let past = i64::from(last_slot_held(cx));
            if field(cx, 0x35D8) + r < count(me) + past {
                lists.push(0);
            }
            if shown >= 0 && field(cx, 0x35DC) + r < count(shown) + past {
                lists.push(1);
            }
            int(cx.rng.choice(&lists))
        }
        _ => panic!("advisor_military: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("military-form", 1, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        kind("military-form-surface", 1, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        kind("military-rows", 1, &["thiscall0"]),
        kind("military-city", 1, &["thiscall0"]),
        kind("military-player", 1, &["thiscall0"]),
        kind("military-unit", 1, &["thiscall0"]),
        kind("military-x", 1, &["thiscall0"]),
        kind("military-tile-x", 1, &["thiscall0"]),
        kind("military-tile-y", 1, &["thiscall0"]),
        kind("military-y", 1, &["thiscall0"]),
        kind("military-rect", 1, &["thiscall0"]),
        kind("military-city-player", 1, &["thiscall0"]),
        kind("military-city-page", 1, &["thiscall0"]),
        kind("military-city-row", 1, &["thiscall0"]),
        kind("military-list-row", 1, &["thiscall0"]),
        kind("military-list", 1, &["thiscall0"]),
    ];
    common::module("advisor_military", kinds, |cx, k: &Kind, _edge| {
        begin(cx, k);
        value(cx, k.base)
    })
}
