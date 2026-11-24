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
//! - city-form-lists-unopened: city-form-lists's screen whose production list's window its first attach
//!   has not made yet, now and then;
//! - city-form-lists-any-units: city-form-lists's screen whose city's tile has no units now and then;
//! - city-form-unit-art: the screen at its global with its unit's animation and the planes' sprites;
//! - city-form-art-button: the production button the production's picture is drawn on;
//! - city-form-closing: city-form-lists's screen with the main screen's objects that its close shows
//!   again (the turn's panels and the main GUI);
//! - city-form-order-type, city-form-order-id: an order that the production queue's changes are given:
//!   none (-1, taking a row off), or an improvement or a unit of the city-world's records;
//! - city-form-tile-x, city-form-tile-y, city-form-tile-n: one of its city's 21 tiles on the map, its
//!   place and its n;
//! - city-form-luxury-list, city-form-luxury-vector, city-form-luxury-entry, city-form-luxury-good: the
//!   luxuries' list (placed, or the bytes of its global), an entry of it and a GOOD record of it;
//! - city-form-governments: the scenario's four GOVT records of the world's players' governments;
//! - city-form-improvement-art: the buildings' art records of the city-world's buildings;
//! - city-form-own-citizen: a citizen of its city, or of another city;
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
use civ3_gen::state::{M32, Placed, Sparse};
use civ3_gen_checks::real_biq;
use civ3_gen_cities::city_turn::{citizens, ctzn_records, CITY_CITIZENS, CTZNS};
use civ3_gen_stubs::marks::list_rows::{ROWS_MAGIC, ROWS_MARK};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{ART_SIZE, POPUP_FORM};
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::marks::map_scenario::{RACE_SEARCH_AT, RACE_SEARCH_MARK};
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{ljust, pick, place as place_bytes, place_sparse, read32, slots};
use civ3_gen_world::cx::Cx;

use crate::ui::snapshot;

const FORM_SIZE: usize = 0x99E0;
const SURFACE: usize = 0x274;
const OPEN: usize = 0x19CD;
const ADDING_TO_QUEUE: usize = 0x19CE;
const UNKNOWN_19CF: usize = 0x19CF;
const HOVER_TILE: usize = 0x19E8;
const CITY: usize = 0x19EC;
const ICONS: usize = 0x5C84;
const SURPLUS_ICON: usize = 0x5D8C;
const EATEN_ICON: usize = 0x5DB8;
const SURPLUS_BOX: usize = 0x66EC;
const EATEN_BOX: usize = 0x66FC;
const CITIZENS_SIZE: usize = 0x577C;
const CITIZENS_BOX: usize = 0x66BC;
const TURNS_TEXTS: usize = 0x9878;
const TEXTS: usize = 0x9850;
const TEXTS_END: usize = 0x98D0;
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

/// neighbor_offset's offsets of a city's 21 tiles (civ3/game/map.cpp), n 0 to 20.
const NEIGHBORS: [(i64, i64); 21] = [
    (0, 0), (1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2), (1, -3), (2, -2),
    (3, -1), (3, 1), (2, 2), (1, 3), (-1, 3), (-2, 2), (-3, 1), (-3, -1), (-2, -2), (-1, -3),
];

/// The city's tile may have no units (city-form-lists-any-units).
struct AnyUnits;
/// The box of city-draw-rect: left, top, right and bottom.
#[derive(Clone)]
struct DrawRect([i64; 4]);

/// The tile that city-form-tile-x chose: its n and its y (the x is that input's own value).
struct TileN(i64, i64);

/// The type of the order that city-form-order-type gave.
struct OrderType(i64);

/// The city screen.
struct Form {
    boxes: [usize; 3],
    data: Sparse,
    regions: Vec<[i64; 4]>,
    fixed_point: Option<[i64; 2]>,
    boxes_all: Option<Vec<[i64; 4]>>,
    region: Option<usize>,
    // The units on the city's tile that its chain of tile_units holds, ids 0 to `chain` - 1, where the
    // screen made the chain.
    chain: i64,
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

fn q_cities(cx: &Cx) -> Vec<i64> {
    cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default()
}

/// The screen with its lists of their real shape (city_life's), its queue's window and its surface's
/// jgl surface, which its production list's and queue's functions work on; at `at` (the global, whose
/// methods the lists' callbacks call) or placed.
fn with_lists(cx: &mut Cx, edge: Option<usize>, at: Option<i64>) -> R<i64> {
    let a = form_at(cx, edge, at)?;
    for list in [0x7C7C, 0x8364, 0x8A4C] {
        crate::city_life::list_at(cx, a + list, None, Some(a), true)?;
    }
    // The production list's rows are orders: each item's tag (its 0x8) a unit's (2) or an improvement's
    // (1), which the list's add gives it, and its node's id the BLDG or PRTO record's. The queue's rows
    // are its orders and its empty row, numbered from 0 as its fill adds them (tag 0).
    let q = cx.ctx.get::<CityQuery>().expect("a city-form needs a city-world before it").clone();
    for (list, queue) in [(0x7C7C, false), (0x8364, true)] {
        let part = a + list + 0x5EC;
        let mut node = word(cx, part + 0xC8);
        let n = word(cx, part + 0xD0);
        for k in 0..n.max(0) {
            if node == 0 {
                break;
            }
            let item = word(cx, node + 8);
            let (tag, id) = if queue {
                (0, k)
            } else {
                let tag = cx.rng.choice(&[1, 2]);
                (tag, if tag == 1 && q.n != 0 { cx.rng.randrange_to(q.n) } else { cx.rng.randrange_to(q.types.max(1)) })
            };
            cx.st.write(item + 8, &d(tag));
            cx.st.write(node + 4, &d(id));
            if k + 1 < n {
                node = word(cx, node + 0xC);
            }
        }
    }
    // Each list's part's vtable, whose attach (4) puts it in its window, and its rows' cursor at the first,
    // where the rows' walk leaves it.
    for list in [0x7C7C, 0x8364, 0x8A4C] {
        let part = a + list + 0x5EC;
        write_table(cx, part, &[(0x4, "thiscall4")])?;
        let first = word(cx, part + 0xC8);
        cx.st.write(part + 0xCC, &words(&[first]));
        cx.st.write(part + 0xD4, &d(0));
    }
    // The units of the city's tile's chain in the list of units (the city's, its owner's), which the menu
    // of a unit's commands finds: a game's units on the tile the chain holds and count_units_at counts.
    let chain = cx.ctx.get::<Form>().map(|f| f.chain).unwrap_or(0);
    if chain > 0 {
        let q = cx.ctx.get::<CityQuery>().unwrap().clone();
        let city = word(cx, a + CITY as i64);
        let xy = read(cx, city + 0x24, 4);
        let (x, y) = (i16::from_le_bytes([xy[0], xy[1]]) as i64, i16::from_le_bytes([xy[2], xy[3]]) as i64);
        let owner = read(cx, city + 0x28, 1)[0] as i64;
        let mut items = Vec::new();
        for id in 0..chain {
            let unit = uq::unit_object(cx.rng, id, x, y, owner, q.types.max(1), -1, false, uq::UNIT_SIZE);
            let at = place_sparse(cx, &unit)?;
            uq::escorters(cx, at)?;
            items.push((-1, at + uq::UNIT_ITEM));
        }
        let mut bytes = slots(items);
        bytes.extend_from_slice(&uq::spare_slots(chain));
        let at = place_bytes(cx, &bytes)?;
        let list = cx.places["unit_list"];
        cx.st.write(list + uq::LIST_SLOTS, &d(at));
        cx.st.write(list + uq::LIST_LAST, &d(chain - 1));
        uq::list_room(cx.st, list, chain);
    }
    // The civilizations (RACE records) of the players' races, whose has_trait (their slot 0) a unit's
    // moves ask: three, the barbarians' race player 0's alone, where the world placed none.
    let mem = snapshot(cx);
    if mem.read(cx.st, cx.places["scenario_civilizations"], 4).is_none_or(|v| v == [0; 4]) {
        // Each with its culture group (0x90c, one of the five), which the improvements' art is of, and its
        // index (0x91c, as the reader stores it), which race_player looks the players' races up by. Where the
        // test's copies unlock a tech (gen-moves' unlock_world, which made its records before these), its free
        // techs too (get_free_tech, 0x1c), which a new era asks (player_enter_new_era, 0x0055e2e9).
        let unlocks = cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::UNLOCK_COPY) && cx.guests.contains_key("civ_free_tech");
        let vtable = if unlocks { table(cx, &[(0, "civ_has_trait"), (0x1C, "civ_free_tech")])? } else { table(cx, &[(0, "civ_has_trait")])? };
        let mut records = Vec::new();
        for k in 0..3 {
            let group = cx.rng.choice(&[0, 1, 2, 3, 4]);
            records.push(vec![(0, d(vtable).to_vec()), (0x90C, d(group).to_vec()), (0x91C, d(k).to_vec())]);
        }
        let at = uq::place_records(cx, &records, uq::CIV_SIZE, "scenario.civilizations[]")?;
        uq::scenario_array(cx, "civilizations", at, 3);
        let race_at = cx.places["players_race"];
        for k in 0..32 {
            let race = if k == 0 { 0 } else { cx.rng.randrange(1, 3) };
            cx.st.write(race_at + cq::PLAYER_SIZE * k, &d(race));
        }
    }
    // The improvements list's rows, of the city's improvements: each row's id a BLDG record's.
    let q = cx.ctx.get::<CityQuery>().unwrap().clone();
    let part = a + 0x8A4C + 0x5EC;
    let mut node = word(cx, part + 0xC8);
    let n = word(cx, part + 0xD0);
    for k in 0..n.max(0) {
        if node == 0 {
            break;
        }
        cx.st.write(node + 4, &d(cx.rng.randrange_to(q.n.max(1))));
        if k + 1 < n {
            node = word(cx, node + 0xC);
        }
    }
    // The Civilopedia, whose entries an improvement's menu names by their keys (civilopedia_find_key).
    crate::ui::civilopedia(cx)?;
    // Each list's window's area (its 0x1ac to 0x1b8), as its window's creation sets it, below which the
    // production list is laid out in the queue's window.
    for list in [0x7C7C, 0x8364, 0x8A4C] {
        let w = cx.rng.choice(&[0x100, 0x120]);
        let h = cx.rng.choice(&[0x22, 0x99, 0x120]);
        cx.st.write(a + list + 0x74 + 0x1AC, &words(&[0, 0, w, h]));
    }
    // The cities' chosen rows of their queues (city.h's queue_row): 0 to 9, a row of a queue of nine and
    // its empty one, as the queue's choice and fill set it.
    for city in q_cities(cx) {
        cx.st.write(city + 0x1D4, &d(cx.rng.randrange_to(10)));
    }
    // The TECH records' eras (0x48, 0 to 3, as the reader gives them), which the production list's units
    // are ordered by, and the advance each unit type needs (0x74, a record's or none).
    let q = cx.ctx.get::<CityQuery>().expect("a city-form needs a city-world before it").clone();
    let techs = read32(cx.st, cx.places["scenario_tech_count"]);
    let mut records = Sparse::new((0x74 * techs.max(1)) as usize);
    for k in 0..techs {
        records.put((0x74 * k + 0x48) as usize, &d(cx.rng.randrange_to(4)));
        // Its flags (0x68), which the queries of advances with a flag ask.
        records.put((0x74 * k + 0x68) as usize, &d(cx.rng.choice(&[0, 0, 0x20])));
    }
    let at = place_sparse(cx, &records)?;
    cx.st.write(cx.places["scenario_techs"], &d(at));
    if q.types_at != 0 {
        for t in 0..q.types {
            let tech = if techs == 0 || cx.rng.random() < 0.3 { -1 } else { cx.rng.randrange_to(techs) };
            cx.st.write(q.types_at + 0x138 * t + 0x74, &d(tech));
        }
    }
    // The PRTO records moved on by one, with a record before them that the stub of a unit's upgrade's type
    // gives as -1 (the type of none, which the game asks of only a unit that can upgrade), named as the
    // others.
    let mut q = q;
    if q.types_at != 0 {
        let size = (0x138 * (q.types + 1)) as usize;
        let mut types = Sparse::new(size);
        let mem = snapshot(cx);
        for k in 0..0x138 * q.types {
            if let Some(b) = mem.read(cx.st, q.types_at + k, 1) {
                types.put(0x138 + k as usize, &b);
            }
        }
        types.put(8, &ljust(b"No Unit", 32));
        let at = place_sparse(cx, &types)? + 0x138;
        cx.st.write(cx.places["scenario_unit_types"], &d(at));
        q.types_at = at;
        cx.ctx.get_mut::<CityQuery>().unwrap().types_at = at;
    }
    // The unit types' moves (0x70, the editor's 1 and up), defence and attack, and actions (0xa8, five words of a bit per
    // action, of the game's 28 bits), which the units' commands ask, where the city world leaves them unset; and the players'
    // treasuries (player.h's gold_key and gold_rest), which a sale adds to.
    let mem = snapshot(cx);
    if q.types_at != 0 {
        for t in 0..q.types {
            let at = q.types_at + 0x138 * t;
            if mem.read(cx.st, at + 0x70, 4).is_none() {
                cx.st.write(at + 0x70, &d(cx.rng.choice(&[1, 1, 2, 3])));
            }
            // Its bombard strength, defence and attack (0x48, 0x58, 0x60), which a tile's control weighs its
            // units by and the production list's rows show.
            for off in [0x48, 0x58, 0x60] {
                if mem.read(cx.st, at + off, 4).is_none() {
                    cx.st.write(at + off, &d(cx.rng.choice(&[0, 1, 2, 4, 10])));
                }
            }
            for k in 0..5 {
                if mem.read(cx.st, at + 0xA8 + 4 * k, 4).is_none() {
                    // The game's bits of a word: 28, its top nibble the word's index.
                    let bits = cx.rng.getrandbits(28);
                    cx.st.write(at + 0xA8 + 4 * k, &d(bits));
                }
            }
        }
    }
    let players = cx.places["players"];
    for k in 0..32 {
        let p = players + cq::PLAYER_SIZE * k;
        if mem.read(cx.st, p + 0x44, 8).is_none() {
            let gold = cx.rng.choice(&[0, 10, 150, 2000]);
            cx.st.write(p + 0x44, &words(&[0, gold]));
        }
    }
    // The rules' shield cost in gold, by which an improvement's sale divides: 1 at least, as the editor
    // allows.
    cx.st.write(cx.places["scenario_shield_cost_in_gold"], &d(cx.rng.choice(&[1, 2, 3, 4])));
    // The rules' road movement rate, by which a unit's moves are shown: 1 at least.
    cx.st.write(cx.places["scenario_road_movement_rate"], &d(cx.rng.choice(&[3, 3, 1, 2])));
    // The players' colours and their schemes' palettes, which a unit's icon takes.
    let players = cx.places["players"];
    let mem = snapshot(cx);
    for k in 0..32 {
        let p = players + cq::PLAYER_SIZE * k;
        if mem.read(cx.st, p + 0x10F8, 4).is_none() {
            cx.st.write(p + 0x10F8, &d(cx.rng.randrange_to(31)));
        }
    }
    let palettes = cx.places["player_palettes"];
    for k in 0..32 {
        let palette = place(cx, 8)?;
        let jgl = if cx.rng.random() < 0.8 { table(cx, &[(0x10, "thiscall3")])? } else { 0 };
        if jgl != 0 {
            let object = place(cx, 4)?;
            cx.st.write(object, &d(jgl));
            cx.st.write(palette + 4, &d(object));
        } else {
            cx.st.write(palette + 4, &d(0));
        }
        cx.st.write(palettes + 4 * k, &d(palette));
    }
    Ok(a)
}

/// What a change of the shown city's citizens reads beyond the screen's world: a citizen at least in
/// its list, as a city has; the scenario's default kind of citizen (the first, as the citizens' kinds
/// are made), each kind's advance, one of the world's or none, and its yields where a worker is made a
/// specialist; the game's masks of the players that know each advance and its owner's id; and the
/// city's methods of the tile it gives up first and of its citizens' reassignment.
fn citizens_world(cx: &mut Cx, city: i64) -> R<()> {
    loop {
        let list = citizens(cx, 6, city)?;
        let (slots, last) = (i32::from_le_bytes(list[4..8].try_into().unwrap()) as i64, i32::from_le_bytes(list[0x10..0x14].try_into().unwrap()) as i64);
        if (0..=last).any(|k| word(cx, slots + 8 * k + 4) != 0) {
            cx.st.write(city + CITY_CITIZENS, &list);
            break;
        }
    }
    cx.st.write(cx.places["scenario"] + 0x85C, &d(0));
    let techs = read32(cx.st, cx.places["scenario_tech_count"]);
    let records = word(cx, cx.places["scenario_citizens"]);
    for k in 0..CTZNS {
        let tech = if techs > 0 && cx.rng.random() < 0.6 { cx.rng.randrange_to(techs) } else { -1 };
        cx.st.write(records + 0x80 * k + 0x68, &d(tech));
        // Its luxury, science and tax, which the best specialist of a yield weighs where a worker is made one
        // (city_make_specialist, city_best_specialist), as the rules give them (real games' 0 to 1, 0 to 3 and
        // 0 to 2).
        if matches!(cx.ctx.function.as_str(), "city_toggle_tile" | "city_citizen_menu") {
            for (off, most) in [(0x6C, 1), (0x70, 3), (0x74, 2)] {
                cx.st.write(records + 0x80 * k + off, &d(cx.rng.randrange(0, most + 1)));
            }
        }
    }
    // The food, shields and commerce of the tiles it works (0x1c8), which a tile put to work or let go adds to
    // or takes from (city_start_working_tile, city_make_specialist).
    if matches!(cx.ctx.function.as_str(), "city_toggle_tile" | "city_citizen_menu") {
        let yields: Vec<i64> = (0..3).map(|_| cx.rng.randrange(0, 30)).collect();
        cx.st.write(city + 0x1C8, &words(&yields));
    }
    let masks: Vec<i64> = (0..techs.max(1)).map(|_| cx.rng.choice(&[0, 0xF, 0xFFFF_FFFF_i64, 0x2])).collect();
    let at = place_bytes(cx, &words(&masks))?;
    cx.st.write(cx.places["game"] + 0x4F4, &d(at));
    let owner = read(cx, city + 0x28, 1)[0] as i64;
    cx.st.write(cx.places["players"] + cq::PLAYER_SIZE * owner + 0x1C, &d(owner));
    write_table(cx, city, &[(0x34, "city_tile_to_give_up"), (0x38, "thiscall1")])?;
    Ok(())
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    form_at(cx, edge, None)
}

fn form_at(cx: &mut Cx, edge: Option<usize>, place_at: Option<i64>) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a city-form needs a city-world before it").clone();
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x58, "thiscall0"), (0xE8, "thiscall2"), (0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6.0, 2.0, 1.0]),
    };
    data.put(OPEN, &[u8::from(e == 2)]);
    // Whether an order of the production list goes into the queue (0x19ce): 0 as each choice of an order
    // finds it, the only code that writes it (city_form_choose_order, 0x0041bee0), which sets it and
    // clears it again before it returns, of a global that starts zeroed.
    data.put(ADDING_TO_QUEUE, &[0]);
    data.put(UNKNOWN_19CF, &[cx.rng.randrange_to(2) as u8]);
    // Its city one on the map, as every city of the world is, and one the city list holds: the screen
    // opens on a city of the list (the main screen's city at a tile, the advisors' rows, the next and
    // previous city's walks of the list), and its walks of the list end only at the shown city's slot.
    let own = q.own as usize;
    let listed: Vec<i64> = q.listed.iter().map(|k| q.cities[*k as usize]).collect();
    let city = if e != 1 {
        if q.listed.contains(&q.own) || listed.is_empty() { q.cities[own] } else { listed[0] }
    } else if listed.is_empty() {
        cx.rng.choice(&q.cities)
    } else {
        cx.rng.choice(&listed)
    };
    data.put(CITY, &d(city));
    // The city's vtable, whose put to work of its citizens (slot 0x38, City::assign_citizens_slot) a citizen added
    // by the debug mode's 'A' calls (city_add_population): a callback, as that slot's own tests check it.
    // And its owner's race, a civilization past the barbarians', which the new citizen is of; and the count of
    // the queue's rows kept as its fill makes them (marks::list_rows), which Shift+Delete reads again.
    if cx.ctx.function == "city_form_key_down" {
        cx.st.write32(ROWS_MARK, ROWS_MAGIC);
        write_table(cx, city, &[(0x38, "thiscall1")])?;
        let owner = read(cx, city + 0x28, 1)[0] as i64;
        let race = cx.rng.randrange(1, 8);
        cq::set_player(cx, owner, (0x20, "players_race"), race);
    }
    // The tiles about the city's own (tile.h's city_area, 0x6c): mostly in its area, now and then in
    // another city's or in none (-1), where the world leaves them in none.
    // The tiles' lists of units (unit_queries' tile_units), which a city's world without units leaves as
    // the image has it, unconstructed (zeros): as a game's, its slots to its capacity, its last and its
    // no-unit -1 where it is empty, so that a tile's walk of its units ends at once rather than at none.
    let mut chain_units = 0;
    if let Some(tile_units) = cx.places.get("tile_units").copied() {
        let no_unit = snapshot(cx).read(cx.st, tile_units + uq::NO_UNIT, 4);
        if no_unit.is_none_or(|v| v == [0; 4]) {
            // The city's own tile has a stack of a few (whose units the screen's list counts,
            // count_units_at's stub answering a few): a chain of slots (the next's index, the unit's id) from
            // the tile's head.
            let tile = q.city_tiles[q.cities.iter().position(|c| *c == city).unwrap()];
            let n = cx.rng.randrange(1, 5);
            chain_units = n;
            let mut chain = slots((0..n).map(|k| (if k + 1 < n { k + 1 } else { -1 }, k)));
            chain.extend_from_slice(&uq::spare_slots(n));
            let at = place_bytes(cx, &chain)?;
            for (off, v) in [(uq::LIST_SLOTS, at), (uq::LIST_LAST, n - 1), (uq::NO_UNIT, -1)] {
                cx.st.write(tile_units + off, &d(v));
            }
            uq::list_room(cx.st, tile_units, n);
            // Now and then the city's tile has no unit (its head -1), as a city without units has, for the
            // kinds that allow it (city-form-lists-any-units): the menu of a unit's commands is only given a
            // row of a unit (its caller's, city_form_unit_row_at's).
            let empty = cx.ctx.get::<AnyUnits>().is_some() && cx.rng.random() < 0.15;
            let head = if empty { -1 } else { 0 };
            cx.st.write(tile + uq::TILE_UNIT, &d(head));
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
    // The tile of the city's area whose yields it highlighted last (0x19e8): none, as its show clears it,
    // or the tile of one of the city's 21 that city_form_hover_tile kept (its map_tile's).
    let mut hovered = 0;
    if let Some(m) = cx.ctx.world_map.clone() {
        if cx.rng.random() < 0.4 {
            let (dx, dy) = NEIGHBORS[cx.rng.randrange_to(21) as usize];
            let (x, y) = (q.x + dx, q.y + dy);
            if (0..m.width).contains(&x) && (0..m.height).contains(&y) {
                hovered = uq::tile_of(&m, x, y);
            }
        }
    }
    data.put(HOVER_TILE, &d(hovered));
    // The city's order and its queue's orders of the world's records, its yields small. The production's end
    // shows its popup of a city with a next order: without one, the popup's text ($DROPLINK0 with no list)
    // calls a method of the null choice before it opens (0x0061c379), in both games (docs/re/departures.md,
    // "The production picker's choice without an order"), so no game runs city_show_production_done's rest.
    let types: &[i64] = if cx.ctx.function == "city_show_production_done" { &[1, 2, 2] } else { &[0, 1, 2, 2] };
    let v = order(cx, &q, types);
    cx.st.write(city + 0x4C, &v);
    // And the other cities' of the world, which the screen opens on too.
    let mem = snapshot(cx);
    for other in &q.cities {
        if *other != city && mem.read(cx.st, *other + 0x4C, 8).is_none() {
            let v = order(cx, &q, &[0, 1, 2, 2]);
            cx.st.write(*other + 0x4C, &v);
        }
    }
    // The players' treasuries (player.h's gold_key and gold_rest), which the screen's header shows, where the
    // world leaves them unset.
    let players = cx.places["players"];
    for k in 0..32 {
        let p = players + cq::PLAYER_SIZE * k;
        if mem.read(cx.st, p + 0x44, 8).is_none() {
            let gold = cx.rng.choice(&[0, 10, 150, 2000]);
            cx.st.write(p + 0x44, &words(&[0, gold]));
        }
    }
    // The cities' names (city.h's name, 0x1e0, 24 bytes with its terminator), which a city always has
    // (its founding names it), where the world leaves them unset.
    for (k, other) in q.cities.iter().enumerate() {
        if mem.read(cx.st, *other + 0x1E0, 1).is_none() {
            cx.st.write(*other + 0x1E0, &ljust(format!("City {k}").as_bytes(), 24));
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
    // Whether the governor manages its citizens (its governor's bit 1), which a change of a tile or a
    // specialist asks the player to end.
    cx.st.write(city + 0x34, &d(cx.rng.choice(&[0, 0, 1])));
    let records = ctzn_records(cx.rng);
    let at = place_sparse(cx, &records)?;
    uq::scenario_array(cx, "citizens", at, CTZNS);
    small_numbers(cx, &q);
    // The world's PRTO records' count, which the city-world leaves alone: what the production's checks go
    // through.
    cx.st.write(cx.places["scenario_unit_type_count"], &d(q.types));
    // The causes of its unhappiness (city.h's unhappiness, 0xcc), as its happiness leaves them: each a
    // share of their sum truncated to a percent (city_recompute_happiness, city_yields.cpp), or none where
    // no citizen is unhappy.
    let mut shares = [0u8; 9];
    if cx.rng.random() < 0.7 {
        let n = cx.rng.randrange(1, 5) as usize;
        let mut left = 100;
        for k in 0..n {
            let cause = cx.rng.randrange_to(9) as usize;
            let v = if k + 1 == n { left } else { cx.rng.randrange_to(left + 1) };
            shares[cause] = shares[cause].saturating_add(v as u8).min(100);
            left -= v;
        }
    }
    cx.st.write(city + 0xCC, &shares);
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
        reached_bytes(cx, players + cq::PLAYER_SIZE * p + PLAYER_QUEUE, Placed("kept-queue"), 9 * 8);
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
    // Its 25 icons as the art's load cuts them (sprite_from_surface's dimensions: the trimmed size the
    // rectangle's, no origin), of the sizes chosen above where they were.
    for k in 0..25 {
        let at = ICONS + 0x2C * k;
        // The food's two (6 and 7) and the commerce's and the pollution's widths (2 and 11) were chosen.
        let (w, h) = match k {
            6 | 7 => (data.get_u32(at + 0x18), data.get_u32(at + 0x1C)),
            2 | 11 => (data.get_u32(at + 0x18), cx.rng.choice(&[8, 16])),
            _ => (cx.rng.choice(&[0, 8, 16, 30]), cx.rng.choice(&[8, 16])),
        };
        data.put(at + 0x10, &words(&[w, h, w, h, 0, 0]));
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
    let grid = cx.places["map_renderer"];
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
    // Its choices' list (0x1468): its vbptr's table, whose third entry places its part, of whose fields
    // the resources' popup sets the rows of a column (0x54).
    popup.put(0x146C, &d(place_bytes(cx, &words(&[-4, 0x70, 0x5E8]))?));
    popup.put(0x1590, &d(cx.rng.choice(&[0, 0, 1])));
    // Its title (0x5c8), a block of the heap that a new title frees, or none.
    let title = if cx.rng.random() < 0.5 { string(cx, b"Old title")? } else { 0 };
    popup.put(0x5C8, &d(title));
    let at = place_sparse(cx, &popup)?;
    cx.st.write(POPUP_FORM, &d(at));
    // The improvements' icons (city_form_load_improvement_art's arrays of new[], a sprite of each BLDG
    // record, the count before them; the small ones are building_icons, the global screen's 0x6548): their
    // vtables, whose slot 0 the next load deletes them by, and their sizes.
    let icons_n = q.n.max(1) as usize;
    let sprite = table(cx, &[(0, "thiscall1")])?;
    let mut icon_arrays = [0i64; 2];
    for array in &mut icon_arrays {
        let mut icons = Sparse::new(0x2C * icons_n + 4);
        icons.put(0, &d(icons_n as i64));
        for b in 0..icons_n {
            let w = cx.rng.choice(&[16, 32]);
            let h = cx.rng.choice(&[16, 32]);
            icons.put(4 + 0x2C * b, &d(sprite));
            icons.put(4 + 0x2C * b + 0x10, &words(&[w, h, w, h, 0, 0]));
        }
        *array = place_sparse(cx, &icons)? + 4;
    }
    cx.st.write(cx.places["building_icons"], &d(icon_arrays[0]));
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
    // The arrays of sprites its art deletes and makes anew: none, or those its loads made (the improvements'
    // icons above; the luxuries' and the last line's copy of one of a deleting destructor, slot 0).
    let old = table(cx, &[(0, "thiscall1")])?;
    // The global screen's improvements' icons are always made: the screen's callbacks that draw them load
    // them first (city_form_load_improvement_art, which the tests of others stub), and it is the screen
    // its callbacks are of.
    let global = place_at == Some(cx.places["city_form"]);
    for (k, at) in OLD_ARRAYS.into_iter().enumerate() {
        let v = if k < 2 && global {
            icon_arrays[k]
        } else if cx.rng.random() < 0.5 {
            0
        } else if k < 2 {
            icon_arrays[k]
        } else {
            place_bytes(cx, &d(old))?
        };
        data.put(at, &d(v));
    }
    // The global screen's small icons are building_icons itself.
    if global {
        let v = data.get_u32(OLD_ARRAYS[0]);
        cx.st.write(cx.places["building_icons"], &d(v));
    }
    // The production queue's window: its show (4), close (8), refresh (0x124) and layout (0x128), and its surface's jgl
    // surface, whose size the lists are laid out by and whose rectangle (0xd4, at its 0x24) its titles
    // are centred in; and the units' rows past those shown (0x96b0), which the draw sets.
    data.put(0x9134, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
    let jgl = place(cx, 0x40)?;
    write_table(cx, jgl, &[(0xD4, "menu_surface_area"), (0xD8, "surface_width"), (0xDC, "surface_height")])?;
    let w = cx.rng.choice(&[0x120, 0x1A0]);
    cx.st.write(jgl + 0x24, &words(&[0, 0, w, 0x200]));
    data.put(0x9134 + 0x278, &d(jgl));
    data.put(0x96B0, &d(cx.rng.choice(&[0, 1, 4])));
    // The network's connection (mp_object), which its messages go out on where it is up (its 0x2060
    // above 2).
    let mp = cx.places["mp_object"];
    cx.st.write(mp + 0x2060, &d(cx.rng.randrange_to(5)));
    // Its window's parent (0x130): none, as a screen of its own; its area and place on the screen
    // (0x1ac to 0x1c0), the screen's whole, which the pointer's place is taken from; and its flags (0x9c),
    // of no child window.
    data.put(0x130, &d(0));
    data.put(0x1AC, &words(&[0, 0, 1024, 768, 0, 0]));
    data.put(0x9C, &d(0));
    let a = match place_at {
        Some(at) => {
            cx.st.write_sparse(at, &data);
            at
        }
        None => place_sparse(cx, &data)?,
    };
    cx.ctx.set(Form { boxes: [CITIZENS_BOX, LIST_BOX, PANEL_BOX], data, regions: rects, fixed_point: None, boxes_all: None, region: None, chain: chain_units });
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
        "city-form-shown-city" => {
            let city = word(cx, cx.places["city_form"] + CITY as i64);
            citizens_world(cx, city)?;
            // The production's picker and its choice are links of the Civilopedia, whose record the city's
            // new order takes (city_show_production_done).
            if cx.ctx.function == "city_show_production_done" {
                crate::ui::civilopedia(cx)?;
            }
            int(city)
        }
        "city-form-citizen" => {
            // One of the shown city's citizens, as its screen and the domestic advisor find them in its list.
            let city = word(cx, cx.places["city_form"] + CITY as i64);
            let (slots, last) = (word(cx, city + 0xE0), word(cx, city + 0xEC));
            let found: Vec<i64> = (0..=last).map(|k| word(cx, slots + 8 * k + 4)).filter(|i| *i != 0).map(|i| i - 0x1C).collect();
            int(if found.is_empty() { 0 } else { found[edge_or_randrange(cx, edge, found.len() as i64).min(found.len() - 1)] })
        }
        "city-form-tile-x" => {
            // One of the city's 21 tiles on the map, as the hover over a tile (city_form_hover_tile's
            // neighbour index of the tile under the mouse) and the citizen's worked tile (city_form_mouse_move)
            // give it: its n (neighbor_offset's, NEIGHBORS) and its place.
            let f = cx.ctx.get::<Form>().expect("a city-form-tile needs a city-form before it");
            let city = f.data.get_u32(CITY) as u32 as i64;
            let xy = read(cx, city + 0x24, 4);
            let (x, y) = (i16::from_le_bytes([xy[0], xy[1]]) as i64, i16::from_le_bytes([xy[2], xy[3]]) as i64);
            let m = cx.ctx.world_map.clone().expect("a city-form-tile needs a map-world");
            let on: Vec<usize> = (0..21).filter(|k| {
                let (dx, dy) = NEIGHBORS[*k];
                (0..m.width).contains(&(x + dx)) && (0..m.height).contains(&(y + dy))
            }).collect();
            let n = on[edge_or_randrange(cx, edge, on.len() as i64).min(on.len() - 1)];
            cx.ctx.set(TileN(n as i64, y + NEIGHBORS[n].1));
            int(x + NEIGHBORS[n].0)
        }
        "city-form-tile-y" => int(cx.ctx.get::<TileN>().expect("a city-form-tile-y needs a city-form-tile-x").1),
        "city-form-tile-n" => int(cx.ctx.get::<TileN>().expect("a city-form-tile-n needs a city-form-tile-x").0),
        "city-form-luxury-list" | "city-form-luxury-vector" => {
            // The luxuries' list, a std::vector of {good, icon} pairs (city_form.h's LuxuryList): none yet,
            // as its static constructor leaves it, or the last draw's, of the city's goods' luxuries by their
            // icons, with room to spare.
            let mut bytes = vec![0u8; 0x10];
            // The subscript's caller indexes only a list with entries.
            let indexed = cx.ctx.function == "luxury_list_at";
            if indexed || edge == Some(1) || edge.is_none() && cx.rng.random() < 0.7 {
                let n = cx.rng.randrange(1, 9);
                if indexed {
                    cx.ctx.set(LuxuryCount(n));
                }
                let room = n + cx.rng.randrange_to(4);
                let mut entries = Vec::new();
                for _ in 0..room {
                    let good = cx.rng.randrange_to(17);
                    let other = cx.rng.randrange_to(26);
                    let icon = cx.rng.choice(&[good, other, 1000]);
                    entries.extend_from_slice(&words(&[good, icon]));
                }
                let first = place_bytes(cx, &entries)?;
                bytes = words(&[0, first, first + 8 * n, first + 8 * room]);
            }
            if base == "city-form-luxury-vector" {
                return Ok(Val::Bytes(whole(&bytes)));
            }
            int(place_bytes(cx, &bytes)?)
        }
        "city-form-luxury-entry" => int(place(cx, 8)?),
        // An index of the list's entries, below its count.
        "city-form-luxury-index" => {
            let n = cx.ctx.get::<LuxuryCount>().expect("a city-form-luxury-index needs a city-form-luxury-list before it").0;
            int(edge_or_randrange(cx, edge, n) as i64)
        }
        "city-form-luxury-memory" => {
            // The list's static as the C runtime's start-up finds it, zeros, where a failed allocation of its
            // constructor's would crash the game.
            hold_allocations(cx);
            Ok(Val::Bytes(whole(&[0; 0x10])))
        }
        "city-form-luxury-good" => {
            // A GOOD record's index of the fewest the install's scenarios have (city-form-good-count's 17).
            int(edge_or_randrange(cx, edge, 17) as i64)
        }
        "city-form-governments" => {
            // The scenario's GOVT records (0x1e8 bytes) of the four governments the world's players have
            // (city_queries' players' 0 to 3), by their names (0x2c), which the screen's header shows, and
            // their military police limits (0x1ac), which the units' draw counts the police to: the rules'
            // file gives them unbounded, here from 0 to 4.
            // Each with its vtable (government_vtable, as biq_government_construct gives it), which starts
            // the record where the array's pointer points.
            let vtable = cx.places["government_vtable"];
            let mut records = Vec::new();
            for k in 0..4 {
                let police = cx.rng.choice(&[0, 0, 1, 2, 3, 4]);
                records.push(vec![(0, d(vtable).to_vec()), (0x2C, ljust(format!("Government {k}").as_bytes(), 64)),
                                  (0x1AC, d(police).to_vec())]);
            }
            let at = uq::place_records(cx, &records, 0x1E8, "scenario.governments[]")?;
            uq::scenario_array(cx, "governments", at, 4);
            int(at)
        }
        "city-form-improvement-art" => {
            // The buildings' art records (improvement_art, an array of new[] of 0x40 bytes a building, as
            // improvement_art_load makes them, its count before it): each one's kind (0 the first column, 1
            // by era, 2 by culture group; improvement_art_init's) and its row in the pictures (its line's
            // number), of the city-world's buildings.
            // Its loads allocate unchecked (city_form_load_improvement_art reads its arrays through null on a
            // failed new[]), so a failed allocation would crash the game.
            hold_allocations(cx);
            let q = cx.ctx.get::<CityQuery>().expect("a city-form-improvement-art needs a city-world before it").clone();
            let n = q.n.max(1);
            let mut records = Sparse::new((0x40 * n + 4) as usize);
            records.put(0, &d(n));
            for b in 0..n as usize {
                let kind = cx.rng.randrange_to(3);
                let row = cx.rng.randrange_to(30);
                records.put(4 + 0x40 * b, &words(&[kind, row]));
            }
            int(place_sparse(cx, &records)? + 4)
        }
        "city-form-own-citizen" => {
            // One of its city's citizens, or now and then one of another city's (none of its own: the place
            // of none), as the screen's callers find them: the citizen under the mouse in its list.
            let f = cx.ctx.get::<Form>().expect("a city-form-own-citizen needs a city-form before it");
            let city = f.data.get_u32(CITY);
            let (slots, last) = (word(cx, city + 0xE0), word(cx, city + 0xEC));
            let found: Vec<i64> = (0..=last).map(|k| word(cx, slots + 8 * k + 4)).filter(|i| *i != 0 && *i != 0x1C).map(|i| i - 0x1C).collect();
            let e = edge_or_randrange(cx, edge, 3);
            if e == 2 || found.is_empty() {
                let other = place(cx, 0x14C)?;
                cx.st.write(other + 0x128, &d(cx.rng.randrange_to(5)));
                return int(other);
            }
            int(found[cx.rng.randrange_to(found.len() as i64) as usize])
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
        "city-production-button-id" => {
            // Its buttons' ids (CityForm::ButtonId) and the one between them that none has, and another
            // window's now and then.
            let ids = [0x21E, 0x21F, 0x220, 0x221, 0x222, 0x223, 0x224, 0x225, 0x226, 0x227, 0x21D, 0x228];
            int(edge_or_choice(cx, edge, &ids))
        }
        "city-form-lists" => int(with_lists(cx, edge, None)?),
        "city-form-unit-art" => {
            // The screen at its global with the unit it builds: its animation (0x96c8) loaded now and then
            // (its 0x111), its art (0xe4) with its kinds' table (its 0x134) or none, and its FLC player
            // (0x58) with its frame's sprite (the player's 8, as flc_player_sprite answers, of a size) where
            // it has a picture (its 4); and the planes' sprites as the start-up cuts them (planes.pcx's and
            // s_planes.pcx's six, sprite_from_surface's dimensions, without jgl sprites of the tests').
            let at = cx.places["city_form"];
            with_lists(cx, edge, Some(at))?;
            let anim = at + 0x96C8;
            cx.st.write(anim + 0x111, &[u8::from(cx.rng.random() < 0.8)]);
            let info = place(cx, 0x140)?;
            cx.st.write(info + 0x134, &d(cx.rng.choice(&[0, 1, 1, 1])));
            // The palette object animation_player_palette's stub answers (its 0x78) and its jgl palette.
            let palette = place(cx, 4)?;
            cx.st.write(info + 0x78 + 4, &d(palette));
            cx.st.write(anim + 0xE4, &d(info));
            // A loaded animation has its frame's picture.
            cx.st.write(anim + 0x58 + 4, &d(1));
            let (w, h) = (cx.rng.choice(&[40, 64, 128]), cx.rng.choice(&[40, 64, 96]));
            cx.st.write(anim + 0x58 + 8, &[0u8; 0x2C]);
            cx.st.write(anim + 0x58 + 8 + 0x10, &words(&[w, h, w, h, 0, 0]));
            // The frame's jgl sprite, which draws it blended (its slot 0x8c).
            let frame = table(cx, &[(0x8C, "drawing_ok6")])?;
            let object = place(cx, 4)?;
            cx.st.write(object, &d(frame));
            cx.st.write(anim + 0x58 + 8 + 4, &d(object));
            for base in ["plane_sprites", "small_plane_sprites"] {
                for k in 0..6 {
                    let sprite = cx.places[base] + 0x2C * k;
                    let (w, h) = (cx.rng.choice(&[48, 64]), cx.rng.choice(&[32, 48]));
                    cx.st.write(sprite, &[0u8; 0x2C]);
                    cx.st.write(sprite + 0x10, &words(&[w, h, w, h, 0, 0]));
                    // Its jgl sprite, whose palette (its slot 0x14, the object after its vtable) the picture's
                    // recolouring sets, and which draws it through a shade table (its slot 0x84: the shadow's
                    // sprite_draw_filtered).
                    let palette = place(cx, 4)?;
                    write_table(cx, palette, &[(0x14, "thiscall3")])?;
                    let j = place(cx, 8)?;
                    write_table(cx, j, &[(0x14, "sprite_palette_part"), (0x84, "drawing_ok5")])?;
                    cx.st.write(j + 4, &d(palette));
                    cx.st.write(sprite + 4, &d(j));
                }
            }
            let first = read(cx, at, 4);
            Ok(Val::Bytes(whole(&first)))
        }
        "city-draw-city" | "city-draw-units-city" => {
            // The screen's city at its global, as the city screen draws it, with its citizens, and what
            // its parts' draws read beyond the screen's world: the citizens' heads (citizen_art's 0x208
            // sprites from 0x1044, as citizen_head_sprite indexes them), each with its jgl sprite or none,
            // whose palette its owner's colours set; the CTZN records' luxury, science, tax, corruption
            // and construction, which the citizens' row draws an icon each of, as the rules give them (the
            // real games' luxury and corruption 0 to 1, science 0 to 3, tax and construction 0 to 2); and
            // domestic_icons' sizes (20 sprites). The units' city has
            // units on its tile now and then.
            if base == "city-draw-units-city" {
                cx.ctx.set(AnyUnits);
            }
            let at = cx.places["city_form"];
            with_lists(cx, edge, Some(at))?;
            let city = word(cx, at + CITY as i64);
            citizens_world(cx, city)?;
            // Each citizen of a race of the world's civilizations (but the barbarians'), and a player of
            // each race among the players to the game's last (Game::last_player), which race_player's stub
            // finds it of by the game's search (marks::map_scenario::RACE_SEARCH_AT).
            let n = read32(cx.st, cx.places["scenario_civilization_count"]).max(1);
            // The civilizations again with their indices (0x91c), where the world placed them without
            // (unit_queries' rules places only their vtables): each its vtable and its culture group as
            // the world has them.
            let civs = word(cx, cx.places["scenario_civilizations"]);
            let mut records = Vec::new();
            for k in 0..n {
                let at = civs + uq::CIV_SIZE * k;
                let vtable = cx.st.read_written(at, 4).map(|b| b.to_vec()).unwrap_or_else(|| d(0).to_vec());
                let group = cx.st.read_written(at + 0x90C, 4).map(|b| b.to_vec()).unwrap_or_else(|| d(cx.rng.randrange_to(5)).to_vec());
                records.push(vec![(0, vtable), (0x90C, group), (0x91C, d(k).to_vec())]);
            }
            let at = uq::place_records(cx, &records, uq::CIV_SIZE, "scenario.civilizations[]")?;
            uq::scenario_array(cx, "civilizations", at, n);
            let last = cq::PLAYERS - 1;
            cx.st.write(cx.places["game"] + 0x144, &d(last));
            let race_at = cx.places["players_race"];
            for k in 0..32 {
                cx.st.write(race_at + cq::PLAYER_SIZE * k, &d(k % n));
            }
            let n = n.min(last + 1);
            cx.st.write32(RACE_SEARCH_AT, RACE_SEARCH_MARK);
            let (slots, last) = (word(cx, city + 0xE0), word(cx, city + 0xEC));
            for k in 0..=last {
                let item = word(cx, slots + 8 * k + 4);
                if item != 0 {
                    let race = if n > 1 { cx.rng.randrange(1, n) } else { 0 };
                    cx.st.write(item - 0x1C + 0x140, &d(race));
                }
            }
            let records = word(cx, cx.places["scenario_citizens"]);
            for k in 0..CTZNS {
                for (off, most) in [(0x6C, 1), (0x70, 3), (0x74, 2), (0x78, 1), (0x7C, 2)] {
                    cx.st.write(records + 0x80 * k + off, &d(cx.rng.randrange(0, most + 1)));
                }
            }
            let palette = place(cx, 4)?;
            write_table(cx, palette, &[(0x14, "thiscall3")])?;
            let jgl = place(cx, 8)?;
            write_table(cx, jgl, &[(0x14, "sprite_palette_part")])?;
            cx.st.write(jgl + 4, &d(palette));
            let heads = cx.places["citizen_art"] + 0x1044;
            for k in 0..0x208 {
                let sprite = heads + 0x2C * k;
                cx.st.write(sprite, &[0u8; 0x2C]);
                cx.st.write(sprite + 4, &d(if cx.rng.random() < 0.8 { jgl } else { 0 }));
                cx.st.write(sprite + 0x18, &words(&[0x31, 0x31]));
            }
            for k in 0..20 {
                let (w, h) = (cx.rng.choice(&[8, 14, 20]), cx.rng.choice(&[8, 14, 20]));
                cx.st.write(cx.places["domestic_icons"] + 0x2C * k + 0x18, &words(&[w, h]));
            }
            int(city)
        }
        "city-draw-rect" => {
            // The box the city's part is drawn in: the city screen's citizens' (0x31 high), its
            // production's or its units' (0x20), the domestic advisor's and the military advisor's rows.
            let left = cx.rng.randrange(0, 600);
            let top = cx.rng.randrange(0, 600);
            let w = cx.rng.choice(&[0x40, 0xC0, 0x1A0, 0x200]);
            let h = cx.rng.choice(&[0x20, 0x31, 0x2A]);
            let a = place(cx, 16)?;
            cx.st.write(a, &words(&[left, top, left + w, top + h]));
            cx.ctx.set(DrawRect([left, top, left + w, top + h]));
            int(a)
        }
        "city-draw-x" | "city-draw-y" => {
            // A point in the box or past its edges.
            let r = cx.ctx.get::<DrawRect>().expect("a city-draw point needs a city-draw-rect before it").0;
            let (lo, hi) = if base == "city-draw-x" { (r[0], r[2]) } else { (r[1], r[3]) };
            int(match edge {
                Some(e) => [lo, hi, lo - 1, hi + 1][e % 4],
                None => cx.rng.randrange(lo - 4, hi + 5),
            })
        }
        "city-form-current-unit" => {
            // The main screen's selected unit (main_screen_select_unit's): none, or one of the world's units.
            let list = cx.places["unit_list"];
            let mem = snapshot(cx);
            let get = |cx: &mut Cx, at: i64| mem.read(cx.st, at, 4).map(|b| i32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64);
            let mut units = vec![0];
            if let (Some(slots), Some(last)) = (get(cx, list + 4), get(cx, list + 0x10)) {
                for k in 0..=last.max(-1) {
                    if let Some(item) = get(cx, slots + 8 * k + 4).filter(|i| *i != 0) {
                        units.push(item - 0x1C);
                    }
                }
            }
            int(match edge {
                Some(_) => 0,
                None => cx.rng.choice(&units),
            })
        }
        "city-form-unit-art-type" => {
            // The unit type the picture is of (city_form_draw_production_art's order id, a unit type of the
            // rules, whose count the rules' file gives unbounded): the draw indexes nothing by it but the
            // planes' sprites of types 41 to 46, so these a third of the time and their neighbours at the
            // edges.
            let edges = [0, 40, 41, 46, 47];
            int(match edge {
                Some(e) => edges[e as usize % edges.len()],
                None if cx.rng.random() < 0.34 => cx.rng.randrange(41, 47),
                None => cx.rng.randrange_to(0x200),
            })
        }
        "city-form-art-surface" => {
            // The production button's surface, which the picture's unit is drawn on.
            let a = value(cx, "city-form-art-button", edge)?.int();
            int(a + 0x274)
        }
        "city-form-art-button" => {
            // The production button the picture is drawn on (city_form.h's production_button), its surface's
            // jgl surface with its rectangle (0xd4 at its 0x24) and size.
            let a = place(cx, 0x6D4)?;
            let jgl = place(cx, 0x40)?;
            write_table(cx, jgl, &[(0xD4, "menu_surface_area"), (0xD8, "surface_width"), (0xDC, "surface_height")])?;
            cx.st.write(jgl + 0x24, &words(&[0, 0, 0x73, 0x5F]));
            cx.st.write(a + 0x274 + 4, &d(jgl));
            int(a)
        }
        "city-form-lists-any-units" => {
            // city-form-lists's screen, whose city's tile has no units now and then.
            cx.ctx.set(AnyUnits);
            int(with_lists(cx, edge, None)?)
        }
        "city-form-lists-unopened" => {
            // city-form-lists's screen, whose production list's window, now and then, its first attach
            // (city_form_production_open, the queue's open) has not made yet: no style and no jgl surface
            // (+0x278), as its constructor leaves it. The network's change of the queue (0x00477500)
            // shows it whenever the screen is shown, before the player ever opened the list.
            let a = with_lists(cx, edge, None)?;
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.3 {
                let form = a + 0x7C7C + 0x74;
                cx.st.write(form + 0xA0, &d(0));
                cx.st.write(form + 0x278, &d(0));
            }
            int(a)
        }
        "city-form-closing" => {
            // The screen as it closes, with what its close shows again of the main screen: the turn's
            // panels (their open, slot 4) and the main GUI (its open and its refresh, slot 0x124), global
            // objects whose vtables every game's start-up gives them.
            let a = with_lists(cx, edge, None)?;
            for name in ["turn_panel_1", "turn_panel_2", "turn_panel_3"] {
                write_table(cx, cx.places[name], &[(0x4, "thiscall1")])?;
            }
            // The main screen and the main GUI, forms that the start-up made and opened (style 5, opened in
            // state 2), of no parent, each its own drawing owner (+0xb0), with no controls, hook or
            // timers, whose vtables have the slots that the window system calls of a shown form
            // (Window::Slot), and whose surfaces' jgl surfaces (+0x278) give their clip (0xd4), their
            // rectangle copied out (0xd0) and their size (0xd8, 0xdc).
            for name in ["main_screen", "main_gui"] {
                let at = cx.places[name];
                cx.st.write(at, &[0u8; 0x574]);
                let mut slots = vec![(0x4, "thiscall1"), (0x8, "thiscall0"), (0x10, "thiscall0"), (0x58, "thiscall0"), (0xF0, "thiscall1"), (0xF8, "thiscall0"), (0xFC, "thiscall0"), (0x124, "thiscall0"), (0x128, "thiscall0"), (0x130, "thiscall1")];
                slots.sort();
                write_table(cx, at, &slots)?;
                cx.st.write(at + 0xA0, &d(5));
                cx.st.write(at + 0x220, &d(2));
                cx.st.write(at + 0xB0, &d(at));
                cx.st.write(at + 0x1AC, &words(&[0, 0, 1024, 768, 0, 0, 1024, 768]));
                let surface = place(cx, 0x40)?;
                write_table(cx, surface, &[(0xD0, "drawing_get_clip"), (0xD4, "menu_surface_area"), (0xD8, "surface_width"), (0xDC, "surface_height")])?;
                cx.st.write(surface + 0x24, &words(&[0, 0, 1024, 768]));
                cx.st.write(at + 0x278, &d(surface));
            }
            // What opened it (0x19e4): the show's argument, which its callers pass as 0, or the advisor's
            // key (F1 to F6, 0x70 to 0x75) that city_form_key_down puts there before it closes it.
            let opener = cx.rng.choice(&[0, 0, 0x70, 0x72, 0x75]);
            cx.st.write(a + 0x19E4, &d(opener));
            // The tile in the middle of the main screen's map (0x4e98), which its moves keep on the map.
            if let Some(m) = cx.ctx.world_map.clone() {
                let (x, y) = (cx.rng.randrange_to(m.width), cx.rng.randrange_to(m.height));
                cx.st.write(cx.places["main_screen"] + 0x4E98, &words(&[x, y]));
            }
            // jgl with the window system's slots (engine_window_parts::jgl) and its window, which the
            // key that closed the screen is posted to.
            let jgl = civ3_gen_engine::engine_window_parts::jgl(cx)?;
            let slots = civ3_gen_engine::engine_window_parts::jgl_slots_with(&[(0x20, "jgl_hwnd")]);
            let t = table(cx, &slots)?;
            cx.st.write(jgl, &d(t));
            int(a)
        }
        "city-form-near-corner" => {
            // The screen of a city near the map's corner, now and then, whose tiles about it are those that
            // main_screen_tile_from_point's stub gives (0 to 3, 1): a city's place of any map.
            let a = form(cx, edge)?;
            if cx.rng.random() < 0.6 {
                let city = word(cx, a + CITY as i64);
                let x = cx.rng.choice(&[1, 2, 3]);
                let y = if x == 2 { 3 } else { 2 };
                cx.st.write(city + 0x24, &[x as u8, 0, y as u8, 0]);
            }
            int(a)
        }
        "city-form-at-global-lists" => {
            let at = cx.places["city_form"];
            with_lists(cx, edge, Some(at))?;
            // The global is the screen, which the maker writes in place: its first dword as the
            // value, which it holds already.
            let first = read(cx, at, 4);
            Ok(Val::Bytes(whole(&first)))
        }
        "city-form-unit-type" => {
            // A unit type of the world's rules, the order of a city that builds a unit (0x00476d80's).
            let q = cx.ctx.get::<CityQuery>().expect("a city-form-unit-type needs a city-world before it").clone();
            int(edge_or_randrange(cx, edge, q.types.max(1)) as i64)
        }
        "city-form-row-type" => {
            // A production list's row's order type, its tag: an improvement's or a unit's, as the list's
            // fill adds them (city_form_production_open's add).
            let t = edge_or_choice(cx, edge, &[1, 2]);
            cx.ctx.set(OrderType(t));
            int(t)
        }
        "city-form-order-type" => {
            // An order's type as the queue's changes get it: none with an id of -1, which takes a row off
            // (city_form_key_down's Delete and Q, 0x0041f73d..), an improvement or a unit (the production
            // list's rows' tags, the player's copied queue).
            let t = edge_or_choice(cx, edge, &[0, 1, 2]);
            cx.ctx.set(OrderType(t));
            int(t)
        }
        "city-form-built-type" => {
            // What a city built, as its production's end tells it: an improvement or a unit (0x004b96fe,
            // 0x004b9113), for city-form-order-id.
            let t = edge_or_choice(cx, edge, &[1, 2]);
            cx.ctx.set(OrderType(t));
            int(t)
        }
        "city-form-order-id" => {
            let q = cx.ctx.get::<CityQuery>().expect("a city-form-order-id needs a city-world before it").clone();
            let t = cx.ctx.get::<OrderType>().map_or(0, |t| t.0);
            int(match t {
                1 if q.n != 0 => cx.rng.randrange_to(q.n),
                2 => cx.rng.randrange_to(q.types.max(1)),
                _ => M32,
            })
        }
        "city-form-production-list" => int(cx.places["city_form"] + 0x7C7C),
        "city-form-global" => int(cx.places["city_form"]),
        "city-form-unit-row" => {
            // A row of the units' list, of a unit on the city's tile, as the list shows them.
            let n = cx.ctx.get::<Form>().map(|f| f.chain).unwrap_or(0).max(1);
            int((edge_or_randrange(cx, edge, n) as i64).min(n - 1))
        }
        "city-form-improvements-form" => int(cx.places["city_form"] + 0x8A4C + 0x74),
        "city-form-production-form" => int(cx.places["city_form"] + 0x7C7C + 0x74),
        "city-form-orders-form" => {
            // The production list's form or the queue's, whose right press opens the Civilopedia.
            let list = if edge_or_randrange(cx, edge, 2) == 0 { 0x7C7C } else { 0x8364 };
            int(cx.places["city_form"] + list + 0x74)
        }
        "city-form-production-id" => {
            // An order of the row's type: the production list's cursor's item's tag.
            let part = cx.places["city_form"] + 0x7C7C + 0x5EC;
            let q = cx.ctx.get::<CityQuery>().expect("a city-form-production-id needs a city-world before it").clone();
            // The cursor is where the rows' walk left it: a node of the list, or none of an empty one.
            let mem = snapshot(cx);
            let get = |cx: &mut Cx, at: i64| mem.read(cx.st, at, 4).map(|b| i32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64);
            let kind = match get(cx, part + 0xCC) {
                Some(cursor) if cursor != 0 => get(cx, cursor + 8).and_then(|item| get(cx, item + 8)).unwrap_or(0),
                _ => 0,
            };
            int(match kind {
                1 if q.n != 0 => cx.rng.randrange_to(q.n),
                _ => cx.rng.randrange_to(q.types.max(1)),
            })
        }
        "city-form-row-box" => {
            let left = cx.rng.randrange(0, 40);
            let top = cx.rng.randrange(0, 200);
            let w = cx.rng.choice(&[60, 200, 400]);
            let a = place(cx, 16)?;
            cx.st.write(a, &words(&[left, top, left + w, top + 0x2A]));
            int(a)
        }
        "city-form-row-text" => {
            let text: &[u8] = cx.rng.choice(&[&b"Warrior|(3 turns)"[..], b"Granary|", b"|10", b"Temple", b"A long name of an order|(120 turns)"]);
            int(string(cx, text)?)
        }
        "city-form-unit-icons" => {
            // The units' icons (unit_icons): sprites of their art, each with its jgl sprite or none, whose
            // palette (its slot 0x14, the object after its vtable) the production list's row sets.
            let a = place(cx, 8 * 0x2C)?;
            for k in 0..8 {
                let jgl = if cx.rng.random() < 0.7 {
                    let palette = place(cx, 4)?;
                    write_table(cx, palette, &[(0x14, "thiscall3")])?;
                    let j = place(cx, 8)?;
                    write_table(cx, j, &[(0x14, "sprite_palette_part")])?;
                    cx.st.write(j + 4, &d(palette));
                    j
                } else {
                    0
                };
                cx.st.write(a + 0x2C * k + 4, &d(jgl));
                cx.st.write(a + 0x2C * k + 0x18, &words(&[32, 32]));
            }
            int(a)
        }
        "city-form-shift-key" => {
            let k = edge_or_choice(cx, edge, &[0x10010, 0x10, 0x10000, 0x41, 0x30010]);
            int(k)
        }
        "city-form-y" => int(point(cx, 1, edge)),
        _ => panic!("city_screen: no kind {base}"),
    }
}

/// The count of entries of the list that city-form-luxury-list made for the subscript's test.
struct LuxuryCount(i64);

pub fn module() -> Module {
    let mut lists = vec!["thiscall0", "thiscall1", "thiscall2", "thiscall3", "thiscall4", "thiscall6", "civ_has_trait", "art_size", "hash_key_index", "menu_surface_area", "surface_width", "surface_height"];
    lists.extend(civ3_gen_controls::engine_list_box::guests());
    let mut art = lists.clone();
    art.extend(["sprite_palette_part", "drawing_ok5", "drawing_ok6"]);
    let mut drawn = art.clone();
    drawn.extend(["city_tile_to_give_up", "thiscall1"]);
    let mut closing = lists.clone();
    closing.extend(civ3_gen_engine::engine_window_parts::guests());
    closing.extend(["jgl_hwnd", "menu_surface_area", "surface_width", "surface_height"]);
    let kinds = vec![
        kind("city-form", 3, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "thiscall6", "art_size", "hash_key_index", "menu_surface_area", "surface_width", "surface_height"]).wide(),
        KindDecl::new("city-form-key", 16),
        KindDecl::new("city-form-x", 10),
        KindDecl::new("city-form-y", 4),
        KindDecl::new("city-form-building", 1),
        KindDecl::new("city-form-goods", 1),
        KindDecl::new("city-form-good-count", 3),
        KindDecl::new("city-form-city", 2),
        kind("city-form-shown-city", 1, &["city_tile_to_give_up", "thiscall1"]),
        KindDecl::new("city-form-citizen", 2),
        KindDecl::new("city-form-own-citizen", 3),
        KindDecl::new("city-form-improvement-art", 1),
        KindDecl::new("city-form-governments", 1),
        KindDecl::new("city-form-luxury-list", 2),
        KindDecl::new("city-form-luxury-index", 1),
        KindDecl::new("city-form-luxury-vector", 2),
        KindDecl::new("city-form-luxury-entry", 1),
        KindDecl::new("city-form-luxury-memory", 1),
        KindDecl::new("city-form-luxury-good", 17),
        KindDecl::new("city-form-tile-x", 4),
        KindDecl::new("city-form-tile-y", 1),
        KindDecl::new("city-form-tile-n", 1),
        KindDecl::new("city-production-button-id", 12),
        kind("city-form-lists", 3, &lists).wide(),
        kind("city-form-closing", 3, &closing).wide(),
        kind("city-form-lists-unopened", 3, &lists).wide(),
        kind("city-form-lists-any-units", 3, &lists).wide(),
        kind("city-form-unit-art", 3, &art).wide(),
        kind("city-form-art-button", 1, &["menu_surface_area", "surface_width", "surface_height"]),
        kind("city-form-art-surface", 1, &["menu_surface_area", "surface_width", "surface_height"]),
        kind("city-form-at-global-lists", 3, &lists).wide(),
        kind("city-form-near-corner", 3, &["thiscall0", "thiscall1", "thiscall2", "thiscall3", "thiscall6", "art_size", "hash_key_index", "menu_surface_area", "surface_width", "surface_height"]).wide(),
        KindDecl::new("city-form-production-list", 1),
        KindDecl::new("city-form-global", 1),
        KindDecl::new("city-form-unit-row", 2),
        KindDecl::new("city-form-improvements-form", 1),
        KindDecl::new("city-form-production-form", 1),
        KindDecl::new("city-form-orders-form", 2),
        KindDecl::new("city-form-production-id", 1),
        KindDecl::new("city-form-order-type", 3),
        KindDecl::new("city-form-built-type", 2),
        KindDecl::new("city-form-order-id", 1),
        KindDecl::new("city-form-row-type", 2),
        KindDecl::new("city-form-unit-type", 1),
        KindDecl::new("city-form-unit-art-type", 5),
        KindDecl::new("city-form-current-unit", 1),
        kind("city-draw-city", 3, &drawn).wide(),
        kind("city-draw-units-city", 3, &drawn).wide(),
        KindDecl::new("city-draw-rect", 1),
        KindDecl::new("city-draw-x", 4),
        KindDecl::new("city-draw-y", 4),
        KindDecl::new("city-form-row-box", 1),
        KindDecl::new("city-form-row-text", 5),
        KindDecl::new("city-form-shift-key", 5),
        kind("city-form-unit-icons", 1, &["thiscall3", "sprite_palette_part"]),
    ];
    let mut m = common::module("city_screen", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.city_screen", callbacks: callbacks(), ..Contribution::default() });
    m
}

fn callbacks() -> Vec<(String, Guest)> {
    // The tile of its area a city gives up first: one of its 20 about it, or none (0).
    const TILES: [i64; 21] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20];
    vec![(
        "city_tile_to_give_up".to_owned(),
        g(0, rl(&["and eax, 0xf", "ret"])).this().returns(answers::one_of(&TILES, "a tile of the city's area, or none")),
    )]
}
