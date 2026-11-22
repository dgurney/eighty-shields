//! A scenario's map at a new game (civ3/game/map_scenario.cpp).

use crate::unit_move::continent_records;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen_checks::{ranges, real_biq};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_stubs::marks::city_turn::{POPUP_FORM, SPAWNED_UNIT};
use civ3_gen_cities::city_turn::POPUP_SHOWN;
use civ3_gen_stubs::marks::map_scenario::{PLAYABLE_SETUP, RACE_ID, RACE_SEARCH_AT, RACE_SEARCH_MARK, SETUP_CHOICES};
use civ3_gen_stubs::marks::unit_move::HUT_CITY;
use civ3_gen_units::{le_words, ljust, pick, place, place_sparse, put32, read32, slots};
use civ3_gen_world::cx::Cx;

// The scenario's fields (scenario.h): the sections' counts and arrays.
const SC_BUILDING_COUNT: i64 = 0x878;
const SC_CITY_COUNT: i64 = 0x87C;
const SC_COLONY_COUNT: i64 = 0x884;
const SC_UNIT_TYPE_COUNT: i64 = 0x8A8;
const SC_CIV_COUNT: i64 = 0x8AC;
const SC_SLOC_COUNT: i64 = 0x8B0;
const SC_UNIT_COUNT: i64 = 0x8C0;
const SC_BUILDINGS: i64 = 0xBA4;
const SC_CITIES: i64 = 0xBAC;
const SC_COLONIES: i64 = 0xBB0;
const SC_CIVS: i64 = 0x3CC8;
const SC_UNIT_TYPES: i64 = 0x3CD8;
const SC_SLOCS: i64 = 0x3E14;
const SC_UNITS: i64 = 0x3E24;
// The scenario's fields that have names of their own (overrides.toml).
const SCENARIO_NAMES: [(i64, &str); 5] = [
    (SC_BUILDING_COUNT, "scenario_building_count"),
    (SC_UNIT_TYPE_COUNT, "scenario_unit_type_count"),
    (SC_BUILDINGS, "scenario_buildings"),
    (SC_UNIT_TYPES, "scenario_unit_types"),
    (SC_CIVS, "scenario_civilizations"),
];
// The records' sizes and fields (biq/*.h).
const CLNY_SIZE: i64 = 0x14;
const CITY_SIZE: i64 = 0x48;
const UNIT_SIZE: i64 = 0x7C;
const BLDG_SIZE: usize = 0x110;
const BLDG_FLAGS: usize = 0xEC;
const BLDG_CHARACTERISTICS: usize = 0xF0;
const BLDG_WONDER_FLAGS: usize = 0xF8;
const PRTO_SIZE: usize = 0x138;
const PRTO_STRATEGIES: usize = 0x8C;
const PRTO_BASE: usize = 0xA0;
const PRTO_UPGRADE_TO: usize = 0x78;
// The start world's GOVT, TECH and RULE fields (biq/government.h, tech.h, game_rules.h) and its
// counts of governments, techs and eras.
const SC_DEFAULT_GOVERNMENT: i64 = 0x868;
const SC_GOVERNMENT_COUNT: i64 = 0x8A0;
const SC_TECH_COUNT: i64 = 0x8B4;
const SC_GOVERNMENTS: i64 = 0x3CD0;
const SC_RULES: i64 = 0x3CDC;
const SC_TECHS: i64 = 0x3E18;
const GOVT_SIZE: usize = 0x1E8;
const GOVT_IS_DEFAULT: usize = 0xC;
const TECH_SIZE: usize = 0x74;
const TECH_ERA: usize = 0x48;
const TECH_PREREQS: usize = 0x58;
const RULES_DEFAULT_DIFFICULTY: i64 = 0xA4;
const RULES_START_GOLD: i64 = 0xC8;
const RULES_SCOUT: i64 = 0xDC;
const RULES_START_UNIT_1: i64 = 0xE8;
const RULES_START_UNIT_2: i64 = 0xEC;
const RULES_FLAG_UNIT: i64 = 0x130;
const GAME_KNOWN: i64 = 0x4F4;
const START_GOVERNMENTS: i64 = 4;
const START_TECHS: i64 = 6;
const START_ERAS: i64 = 4;
const RACE_SIZE: usize = 0x974;
const RACE_NAMES: usize = 0x14;
const RACE_NAME_COUNT: usize = 0x928;
const RACE_KING: usize = 0x95C;
const RACE_SLOTS: i64 = 9;
const RACE_COLOURS: usize = 0x930;
// NewGame's custom leader (new_game.h).
const NEW_GAME_LEADER: i64 = 0xE4;
const NEW_GAME_LEADER_SIZE: usize = 0xB8;
// The map's start tiles (map.h's start_locations).
const MAP_START_TILES: i64 = 0x16C;
// Its landmasses' count and range (map.h).
const MAP_LANDMASS_LOW: i64 = 0x224;
const MAP_LANDMASS_HIGH: i64 = 0x228;
const MAP_LANDMASS_COUNT: i64 = 0x230;
// The players (player.h): their size and the fields read.
const PLAYER_SIZE: i64 = 0x20E4;
// Its arrays by record and by landmass (0x15DC to 0x1618), its count of landmasses, its three
// arrays of 32 deals' lists and its hash (player.h's PlayerHash).
const PLAYER_ARRAYS: i64 = 0x15DC;
const PLAYER_ARRAYS_END: i64 = 0x161C;
const PLAYER_LANDMASSES: i64 = 0x19C;
const PLAYER_LISTS: i64 = 0x161C;
const PLAYER_HOTSEAT_OFFERS: i64 = 0x1CD0;
const PLAYER_LISTS_1ED0: i64 = 0x1ED0;
const PLAYER_HASH: i64 = 0x20D0;
// Its DataIO's FOURCC, its culture's and two espionages' records (player.h) and its ring.
const DATAIO_FOURCC: i64 = 0x08;
const PLAYER_CULTURE_IO: i64 = 0x181C;
const PLAYER_ESPIONAGE: i64 = 0x1848;
const ESPIONAGE_SIZE: i64 = 0x3C;
const ESPIONAGE_KIND: i64 = 0x28;
const PLAYER_RING: i64 = 0x18C0;
const PLAYER_ID: i64 = 0x1C;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_TILES: i64 = 0xA8;
const PLAYER_NEXT_NAME: i64 = 0x1308;
const PLAYER_SMALL_WONDERS: i64 = 0x15E8;
const PLAYER_CULTURE: i64 = 0x183C;
const PLAYER_ERA: i64 = 0xF4;
// Its capital, none at a new game's start, before its first city.
const PLAYER_CAPITAL: i64 = 0x2C;
// The game's (game.h): its generator, players, civilizations and last player.
const GAME_RANDOM: i64 = 0x5C;
const GAME_TURN: i64 = 0x54;
const GAME_HUMANS: i64 = 0x64;
const GAME_PLAYERS: i64 = 0x68;
const GAME_RACES: i64 = 0x6C;
const GAME_LAST_PLAYER: i64 = 0x144;
// The cities (city.h) and their vtable's guests.
const CITY_OBJECT: usize = 0x544;
const CITY_ID: usize = 0x20;
const CITY_X: usize = 0x24;
const CITY_NAME: usize = 0x1E0;
const CITY_LEVEL: usize = 0x5C;
const CITY_CULTURE: usize = 0x140;
const CITY_STATUS: i64 = 0x30;
const CITY_SHIELDS: i64 = 0x44;
const CITY_ORDER_TYPE: i64 = 0x50;
const CITY_RALLY: usize = 0x1D8;
const CITY_POPULATION: i64 = 0x138;
const CITY_SLOTS: i64 = 0x70 / 4;
// A victory location (a map building, tile.h): its x and y.
const VICTORY_SIZE: usize = 0x30;
const VICTORY_X: usize = 0x24;
// The tile's fields (world::TILE) and the bits the code asks.
const TILE_TRIBE: i64 = 0x18;
const TILE_CITY: i64 = 0x1A;
const TILE_VICTORY_LOCATION: i64 = 0x22;
const TILE_OVERLAYS: i64 = 0x28;
const TILE_FEATURES: i64 = 0x30;
const CAMP: i64 = 1 << 7;
const FEATURE_15: i64 = 1 << 15;
const FEATURE_19: i64 = 1 << 19;
// The id lists' slots and last.
const LIST_SLOTS: i64 = 0x04;
const LIST_LAST: i64 = 0x10;
// The text labels the code reads: "New" and the dword after it, and the progress dialog's and the
// new game's start's steps (civ3/include/civ3/game/labels.h).
const LABELS_NEW: [usize; 2] = [0x350, 0x34C];
const LABELS_PROGRESS: [usize; 9] = [0xADC, 0xAE0, 0xAE4, 0xAE8, 0xAEC, 0xAF0, 0xAF4, 0xAF8, 0xAFC];
const LABELS_END: usize = 0xB00;
// The map's own slots and the tiles' copied methods.
const MAP_SLOTS: i64 = 0x8C / 4 + 1;
const MAP_COPIED: [(i64, &str); 2] = [(0x30, "copy:map_tile_xy"), (0x34, "copy:map_tile_unchecked")];
const MAP_GUESTS: [(i64, &str); 2] = [(0x0C, "thiscall0"), (0x88, "map_continent_count")];
const TILE_COPIED: [(i64, &str); 4] = [
    (0x70, "copy:tile_has_feature_15"),
    (0x80, "copy:tile_has_feature_19"),
    (0x88, "copy:tile_has_victory_location"),
    (0xC0, "copy:tile_get_victory_location"),
];
// And the deals' nodes' deletion (their vtable's slot 0), which the players' start calls as it empties the lists
// that its pass over every player filled (player_start.cpp's reset_relations).
const COPIED: &[&str] = &[
    "map_tile_xy",
    "map_tile_unchecked",
    "tile_has_feature_15",
    "tile_has_feature_19",
    "tile_has_victory_location",
    "tile_get_victory_location",
    "triple_node_delete",
];
const WORLDS: &[&str] = &["scen-map", "scen-scenario", "scen-barbarians"];
const PLAYERS: i64 = 8;
const NAMES: [&[u8]; 6] = [b"Aa", b"Bbb", b"Cc", b"Tokyo", b"Dd", b"Ee"];
const CITY_NAMES: [&[u8]; 8] = [b"Aa", b"Bbb", b"Cc", b"Tokyo", b"Dd", b"Ee", b"Ff", b"Gg"];
// NewGame's factions (game.h), 31 of them.
const NEW_GAME_FACTIONS: i64 = 0x10;
// The map's grid object (globals::map_renderer) and its slot that turns its grid on.
const GRID_SLOTS: i64 = 0x114 / 4 + 1;
const GRID_ON: i64 = 0x110;
// The network game's player records (civ3/include/civ3/net/mp_player.h), nine of them, and their
// fields that the start reads, from the global (each record's name, its id the dword before): the
// custom leader's texts, the gender, the civilization and the kind of player (2 an AI, 3 a person, 4
// a machine's).
const MP_RECORDS: usize = 9;
const MP_RECORD: usize = 0x63C;
const MP_TEXTS: [usize; 5] = [0x000, 0x104, 0x208, 0x30C, 0x410];
const MP_GENDER: usize = 0x514;
const MP_CIV: usize = 0x628;
const MP_KIND: usize = 0x630;
// The rest that the start's caller reads (mp_setup_screen): the player, the slot, the byte at 0x638,
// which the start copies to the player's 0x130c (the id before each record, written apart); and the
// constructor's values (0x00495fa0) of the records past the machines' (9 to 32).
const MP_SLOT: usize = 0x61C;
const MP_UNKNOWN_628: usize = 0x624;
const MP_PLAYER: usize = 0x62C;
const MP_UNKNOWN_638: usize = 0x634;
const MP_ALL_RECORDS: usize = 33;
const WORLD_GUESTS: &[(&str, Option<i64>)] = &[("thiscall0", None), ("thiscall1", None), ("thiscall4", None), ("map_continent_count", None)];

struct Scen {
    ncivs: i64,
    colonies: Vec<Sparse>,
    cities: Vec<Sparse>,
    units: Vec<Sparse>,
    arrays: [i64; 3],
}

/// The bytes of a whole record, as a Sparse of them all.
fn whole(bytes: &[u8]) -> Sparse {
    let mut data = Sparse::new(bytes.len());
    data.put(0, bytes);
    data
}

fn put_words(d: &mut Sparse, at: usize, words: &[i64]) {
    for (k, w) in words.iter().enumerate() {
        put32(d, (at + 4 * k) as i64, *w);
    }
}

/// The records, of one size, one after another (after `before`).
fn array(cx: &mut Cx, records: &[Sparse], before: &Sparse) -> Result<i64, GenError> {
    let size = before.len() + records.iter().map(Sparse::len).sum::<usize>();
    let a = cx.lay.place(cx.rng, size as i64, 0)?;
    cx.st.write_sparse(a, before);
    let mut at = a + before.len() as i64;
    for r in records {
        cx.st.write_sparse(at, r);
        at += r.len() as i64;
    }
    Ok(a)
}

/// An array of records with its count before it, as new[] makes it, or 0 for none now and then.
fn counted(cx: &mut Cx, records: &[Sparse]) -> Result<i64, GenError> {
    if records.is_empty() {
        return Ok(0);
    }
    Ok(array(cx, records, &whole(&le_words([records.len() as i64])))? + 4)
}

/// A vtable of `slots` slots, `entries` at theirs (offset: entry), random words, the driver's fill,
/// at the others.
fn vtable(cx: &mut Cx, slots: i64, entries: &[(i64, &str)]) -> Result<i64, GenError> {
    let mut data = Sparse::new(4 * slots as usize);
    for (slot, name) in entries {
        put32(&mut data, *slot, cx.guests[*name].entry());
    }
    place_sparse(cx, &data)
}

fn name_field(name: &[u8], size: usize) -> Vec<u8> {
    let n = name.len().min(size - 1);
    ljust(&name[..n], size)
}

fn w16(st: &mut State, a: i64, v: i64) {
    st.write_le(a, v & 0xFFFF, 2);
}

/// A player's 1 to the game's eight, now and then beyond them as far as the 31st (the placements
/// index the players by it), never the barbarians' or below, as none of the install's scenarios
/// has them. A civilization's is one of the RACE records past the barbarians', which the placements
/// index by it unchecked.
fn owner(rng: &mut Random, kind: i64, ncivs: i64) -> i64 {
    if kind == 2 {
        return if ncivs > 1 { rng.randrange(1, ncivs) } else { 0 };
    }
    if rng.random() < 0.97 {
        rng.randrange(1, PLAYERS + 1)
    } else {
        rng.randrange(1, 31)
    }
}

/// A record's place is on the map, as the install's files' are, mostly at a city.
fn where_(rng: &mut Random, city_spots: &[(i64, i64)], width: i64, count: i64) -> (i64, i64) {
    let r = rng.random();
    if r < 0.5 && !city_spots.is_empty() {
        return rng.choice(city_spots);
    }
    let i = rng.randrange_to(count);
    spot(width, i)
}

fn spot(width: i64, i: i64) -> (i64, i64) {
    let half = width >> 1;
    ((i % half) * 2 + (i / half) % 2, i / half)
}

/// The world, once per state.
fn make_world(cx: &mut Cx, edge: Option<usize>) -> Result<(), GenError> {
    if cx.ctx.get::<Scen>().is_some() {
        return Ok(());
    }
    let m = cx.ctx.world_map.clone().expect("a scen- world needs a map-world for its map");
    let width = m.width;
    let tiles = m.tiles.clone();
    let count = tiles.len() as i64;
    // 0: the usual; 1: no SLOC records and few of the others; 2: a busy one.
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 1.0, 2.0]));
    let many = |rng: &mut Random, n: i64| match e {
        0 => rng.randrange_to(n + 1),
        1 => 0,
        _ => n,
    };
    let map = cx.places["map"];

    // The map's vtable and the tiles' slots.
    let map_vtable = vtable(cx, MAP_SLOTS, &[MAP_COPIED[0], MAP_COPIED[1], MAP_GUESTS[0], MAP_GUESTS[1]])?;
    match cx.ctx.map_words.iter_mut().find(|w| w.0 == 0) {
        Some(w) => w.1 = map_vtable,
        None => cx.ctx.map_words.push((0, map_vtable)),
    }
    for (slot, name) in TILE_COPIED {
        cx.st.write32(m.vtable + slot, cx.guests[name].entry());
    }
    cx.st.write32(m.vtable + 0x10C, cx.guests["thiscall1"].entry());

    // The map's start tiles by player, which its generation or a scenario's map gives and the
    // players' start reads: a tile of the map each, or none (-1, from WMAP's reset) for a player
    // without one.
    let start_tiles: Vec<i64> = (0..32).map(|_| if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(count) }).collect();
    cx.st.write(map + MAP_START_TILES, &le_words(start_tiles));

    // The map's landmasses (CONT records), of which the tiles' are, with their counts of tiles,
    // which the players' start compares with 20.
    if cx.places.contains_key("map_continents") {
        let records = continent_records(cx.rng, &[1, 20, 21, 300]);
        let a = place_sparse(cx, &records)?;
        cx.st.write32(cx.places["map_continents"], a);
        // Their count and range, the map's own and at the globals the tester places them apart at.
        let n = crate::unit_move::CONTINENTS;
        cx.st.write_le(map + MAP_LANDMASS_COUNT, n, 2);
        cx.st.write32(map + MAP_LANDMASS_LOW, 0);
        cx.st.write32(map + MAP_LANDMASS_HIGH, n - 1);
        if let Some(at) = cx.places.get("map_landmass_count") {
            cx.st.write_le(*at, n, 2);
        }
        if let Some(at) = cx.places.get("map_landmass_free_count") {
            cx.st.write32(*at, 0);
        }
        if let Some(at) = cx.places.get("map_landmass_last") {
            cx.st.write32(*at, n - 1);
        }
    }

    // The victory locations, one of them at a tile with its id.
    let mut victories = Vec::new();
    let mut victory_spots = Vec::new();
    for _ in 0..cx.rng.randrange_to(4) {
        let mut data = Sparse::new(VICTORY_SIZE);
        let i = cx.rng.randrange_to(count);
        let (x, y) = spot(width, i);
        put_words(&mut data, VICTORY_X, &[x, y]);
        victories.push(place_sparse(cx, &data)?);
        victory_spots.push((x, y));
    }
    let items: Vec<i64> = victories.iter().map(|v| if cx.rng.random() < 0.1 { 0 } else { v + 0x1C }).collect();
    let list = if items.is_empty() { 0 } else { place(cx, &slots(items.iter().map(|i| (-1, *i))))? };
    let victory_list = cx.places["victory_location_list"];
    cx.st.write32(victory_list + LIST_SLOTS, list);
    cx.st.write32(victory_list + LIST_LAST, items.len() as i64 - 1);
    let nvictories = victories.len() as i64;
    let mut pool = m.pool.clone();
    pool.push(m.dummy);
    for t in &pool {
        let t = *t;
        let rng = &mut *cx.rng;
        let r = rng.random();
        let tribe = if r < 0.4 {
            -1
        } else if r < 0.5 {
            0x4B
        } else {
            rng.randrange_to(4)
        };
        w16(cx.st, t + TILE_TRIBE, tribe);
        let v = if rng.random() < 0.7 { -1 } else { rng.randrange(-1, nvictories + 1) };
        w16(cx.st, t + TILE_VICTORY_LOCATION, v);
        let mut features = rng.getrandbits(32) & !(FEATURE_15 | FEATURE_19);
        if rng.random() < 0.4 {
            features |= FEATURE_15;
        }
        if rng.random() < 0.3 {
            features |= FEATURE_19;
        }
        cx.st.write32(t + TILE_FEATURES, features);
        let overlays = read32(cx.st, t + TILE_OVERLAYS) & !CAMP;
        cx.st.write32(t + TILE_OVERLAYS, overlays | if cx.rng.random() < 0.3 { CAMP } else { 0 });
        w16(cx.st, t + TILE_CITY, -1);
    }
    if !victories.is_empty() && cx.rng.random() < 0.7 {
        let k = cx.rng.randrange_to(nvictories);
        let (x, y) = victory_spots[k as usize];
        w16(cx.st, tiles[((width >> 1) * y + (x >> 1)) as usize] + TILE_VICTORY_LOCATION, k);
    }

    // The cities, on tiles, with names of their own.
    let city_vtable = vtable(cx, CITY_SLOTS, &[(0x38, "thiscall1"), (0x58, "thiscall1")])?;
    let mut cities = Vec::new();
    let mut city_spots = Vec::new();
    let mut city_tiles = Vec::new();
    for cid in 0..cx.rng.randrange(1, 5) {
        let i = cx.rng.randrange_to(count);
        let (x, y) = spot(width, i);
        let mut data = Sparse::new(CITY_OBJECT);
        put32(&mut data, 0, city_vtable);
        put32(&mut data, CITY_ID as i64, cid);
        data.put_le(CITY_X, x, 2);
        data.put_le(CITY_X + 2, y, 2);
        let owner = cx.rng.randrange_to(PLAYERS + 1);
        data.put(CITY_X + 4, &[owner as u8]);
        // Its culture level (City::culture_level), which the map view's refresh of its tile takes: 1 to 6, a
        // new city's 1 (city_founding.cpp) and the recompute's 1 to its 6 levels (city_culture.cpp).
        put32(&mut data, CITY_LEVEL as i64, cx.rng.choice(&[1, 1, 2, 4, 6]));
        // Its culture by player, which the placed cities' recompute of their level reads of the owner's
        // (city_recompute_cultural_level): none but the owner's, a scenario record's (place_scenario_city),
        // as a city's set-up clears the others (city_founding.cpp).
        if cx.ctx.function == "map_place_scenario_cities" {
            let mut culture = vec![0; 32];
            culture[owner as usize] = cx.rng.choice(&[0, 0, 3, 10, 100, 1000]);
            put_words(&mut data, CITY_CULTURE, &culture);
        }
        data.put(CITY_NAME, &name_field(cx.rng.choice(&CITY_NAMES), 24));
        cities.push(place_sparse(cx, &data)?);
        city_spots.push((x, y));
        city_tiles.push(tiles[i as usize]);
        w16(cx.st, tiles[i as usize] + TILE_CITY, cid);
    }
    let city_items: Vec<(i64, i64)> = cities.iter().map(|a| (-1, if cx.rng.random() < 0.05 { 0 } else { a + 0x1C })).collect();
    let list = place(cx, &slots(city_items))?;
    let city_list = cx.places["city_list"];
    cx.st.write32(city_list + LIST_SLOTS, list);
    cx.st.write32(city_list + LIST_LAST, cities.len() as i64 - 1);
    // The city that the stub of a new city gives: as player_create_city leaves it, the next slot of
    // the list, on a tile, named, of a new city's culture level (city_set_up's 1, city_founding.cpp),
    // its status, shields, order and rally point as the set-up clears them, which a scenario city's order of a
    // building reads (city_set_production), and its size, the one citizen the set-up gives it, which the
    // record's larger size adds to (city_add_population).
    let mut hut = Sparse::new(CITY_OBJECT);
    put32(&mut hut, 0, city_vtable);
    put32(&mut hut, CITY_ID as i64, cities.len() as i64);
    put32(&mut hut, CITY_LEVEL as i64, 1);
    put32(&mut hut, CITY_STATUS, 0);
    put32(&mut hut, CITY_SHIELDS, 0);
    put32(&mut hut, CITY_ORDER_TYPE, 0);
    put_words(&mut hut, CITY_RALLY, &[-1, -1]);
    put32(&mut hut, CITY_POPULATION, 1);
    let i = cx.rng.randrange_to(count);
    let (x, y) = spot(width, i);
    hut.put_le(CITY_X, x, 2);
    hut.put_le(CITY_X + 2, y, 2);
    hut.put(CITY_X + 4, &[cx.rng.randrange_to(32) as u8]);
    hut.put(CITY_NAME, &name_field(cx.rng.choice(&NAMES), 24));
    let a = place_sparse(cx, &hut)?;
    cx.st.write32(HUT_CITY, a);
    // The game's popup form, which the scenario cities' recompute of their cultural level takes
    // (city_recompute_cultural_level's get_popup_form) and, quiet, shows nothing in.
    if cx.ctx.function == "map_place_scenario_cities" {
        let popup = cx.lay.place(cx.rng, POPUP_SHOWN, 0)?;
        cx.st.write32(POPUP_FORM, popup);
    }
    let a = cx.lay.place(cx.rng, 0x404, 0)?;
    cx.st.write32(SPAWNED_UNIT, a);

    let scenario = cx.places["scenario"];
    // The RACE, PRTO and BLDG records. A new game's setup draws civilizations among those past the
    // barbarians: every scenario has one at least (setup-mode).
    let setup = cx.ctx.unit_kinds.contains("setup-mode");
    // The custom leader that the setup's screens and conquests.ini give the screen player (new_game.h's
    // CustomLeader, NewGame 0xe4 to 0x19b): none, mostly (its texts empty), else a leader's, its gender
    // 0 or 1.
    if setup {
        if let Some(new_game) = cx.places.get("new_game").copied() {
            let custom = cx.rng.random() < 0.2;
            let mut leader = Sparse::new(NEW_GAME_LEADER_SIZE);
            for (off, size, text) in [
                (0x00, 0x20, b"Bob" as &[u8]),
                (0x20, 0x18, b"Chief"),
                (0x38, 0x28, b"Bobland"),
                (0x60, 0x28, b"Bobs"),
                (0x88, 0x28, b"Bobbish"),
            ] {
                leader.put(off, &ljust(if custom { text } else { b"" }, size));
            }
            put_words(&mut leader, 0xB0, &[cx.rng.choice(&[0, 1]), 0]);
            cx.st.write_sparse(new_game + NEW_GAME_LEADER, &leader);
        }
    }
    let starting = matches!(cx.ctx.function.as_str(), "game_start_players" | "mp_start_players");
    // The barbarians and a civilization at least, as every scenario has (the install's files have 6
    // RACE records or more); for a start, as many as the flags' and capitals' world keeps whole
    // (gen-units' finds, unit_queries::CIVS), whose records the start's unlocks reach.
    let ncivs = if starting { cx.rng.randrange(civ3_gen_units::unit_queries::CIVS, 9) } else { cx.rng.randrange(2, 5) };
    // A started game's scenario has unit types, the default rules' at least, which the players'
    // start spawns (player_start.cpp).
    let ntypes = if starting { many(cx.rng, 6).max(2) } else { many(cx.rng, 6) };
    let nbuildings = many(cx.rng, 5);
    // The civilizations' vtable, whose has_trait (slot 0) the new game's setup and start ask.
    // And their free techs (slot 0x1c), which a started player's era asks (player_start.cpp), where its
    // copies unlock one.
    let race_vtable = if cx.guests.contains_key("civ_free_tech") {
        vtable(cx, RACE_SLOTS, &[(0, "thiscall1"), (0x1C, "civ_free_tech")])?
    } else {
        vtable(cx, RACE_SLOTS, &[(0, "thiscall1")])?
    };
    let mut civs = Vec::new();
    for k in 0..ncivs {
        let mut data = Sparse::new(RACE_SIZE);
        put32(&mut data, 0, race_vtable);
        let n = cx.rng.randrange(1, 4);
        let names: Vec<&[u8]> = (0..n).map(|_| cx.rng.choice(&NAMES)).collect();
        let joined: Vec<u8> = names.iter().flat_map(|n| name_field(n, 24)).collect();
        put32(&mut data, RACE_NAMES as i64, place(cx, &joined)?);
        put32(&mut data, RACE_NAME_COUNT as i64, n);
        // Its id the index the section's reader stores it at, its king a PRTO record or none, and its
        // colours (the PLTE's 32), which the start gives its player.
        put32(&mut data, RACE_ID, k);
        if starting {
            put32(&mut data, 0x90C, cx.rng.randrange_to(5));
        }
        let rng = &mut *cx.rng;
        let king = if rng.random() < 0.2 || ntypes == 0 { -1 } else { rng.randrange_to(ntypes) };
        put32(&mut data, RACE_KING as i64, king);
        let colours = [rng.randrange_to(28), rng.randrange_to(32)];
        put_words(&mut data, RACE_COLOURS, &colours);
        civs.push(data);
    }
    let civ_array = if starting {
        ranges::reached(cx.st, Where::Name("g:cursor_busy_flag".into()), Placed("progress-log"), 4);
        // The cultural-neighbours search reads the culture group of RACE -1 while the other players are
        // not started yet (game_start.cpp), and the colours' choice the default and unique colours of a
        // player the start left without one (race -1): the heap's bytes before the array.
        let mut before = whole(&cx.rng.randbytes(RACE_SIZE));
        put32(&mut before, 0x90C, cx.rng.randrange(-1, 5));
        put32(&mut before, RACE_SIZE as i64 - 4, civs.len() as i64);
        array(cx, &civs, &before)? + RACE_SIZE as i64
    } else {
        counted(cx, &civs)?
    };
    if starting {
        // Scenarios with LEAD records choose custom names, colours and starting embassies. An ordinary
        // generated map has no records.
        let custom = cx.rng.random() < 0.6;
        let mut leaders = Vec::new();
        for k in 0..PLAYERS {
            let rng = &mut *cx.rng;
            let mut record = Sparse::new(0x6C);
            put_words(&mut record, 4, &[rng.randrange_to(2), i64::from(k == 0)]);
            record.put(0x0C, &name_field(rng.choice(&[b"" as &[u8], b"Leader"]), 40));
            put32(&mut record, 0x38, rng.randrange_to(2));
            put32(&mut record, 0x5C, rng.randrange_to(4));
            record.put(0x68, &[rng.randrange_to(2) as u8]);
            leader_start(cx, &mut record, ntypes)?;
            leaders.push(record);
        }
        // The barbarian slot's start_embassies is LEAD[-1]+0x68, exactly the new[] count four bytes
        // before the first record.
        let mut before = vec![0u8; 0x6C];
        before[0x68..0x6C].copy_from_slice(&(leaders.len() as u32).to_le_bytes());
        let at = array(cx, &leaders, &whole(&before))? + before.len() as i64;
        cx.st.write32(scenario + 0x86C, if custom { 0 } else { M32 });
        cx.st.write32(scenario + 0x8A4, if custom { leaders.len() as i64 } else { 0 });
        cx.st.write32(scenario + 0x3CD4, if custom { at } else { 0 });
    }
    // The players' races, the game's players and its last player's index, which the start sets before
    // the placements (game_start.cpp): the count of the players' bits less one, as far as which the
    // lookup of a civilization's player goes (race_player).
    let races: Vec<i64> = (0..32).map(|_| if cx.rng.random() < 0.95 { cx.rng.randrange_to(ncivs) } else { 0 }).collect();
    let player_bits = if cx.rng.random() < 0.8 { cx.rng.getrandbits(32) } else { M32 };
    let last_player = i64::from(player_bits.count_ones()) - 1;
    let in_play = &races[..(last_player + 1) as usize];
    // A civilization's id is its index (RACE_ID above).
    let has_player = |civ: i64| in_play.contains(&civ);
    let mut types = Vec::new();
    for _ in 0..ntypes {
        let rng = &mut *cx.rng;
        let mut data = Sparse::new(PRTO_SIZE);
        let mut bits = 0;
        for b in 0..6 {
            if rng.random() < 0.3 {
                bits += 1 << b;
            }
        }
        put32(&mut data, PRTO_STRATEGIES as i64, bits);
        let base = if rng.random() < 0.5 { -1 } else { rng.randrange_to(ntypes) };
        put32(&mut data, PRTO_BASE as i64, base);
        if starting {
            // The type it upgrades to, a later one or none: the start follows the upgrades until none
            // (best_upgrade, player_start.cpp), which a cycle would never end.
            let i = types.len() as i64;
            let up = if i + 1 < ntypes && rng.random() < 0.5 { rng.randrange(i + 1, ntypes) } else { -1 };
            put32(&mut data, PRTO_UPGRADE_TO as i64, up);
        }
        types.push(data);
    }
    let mut buildings = Vec::new();
    for _ in 0..nbuildings {
        let rng = &mut *cx.rng;
        let mut data = Sparse::new(BLDG_SIZE);
        // A real scenario's flags and characteristics (real_biq), with the bits the placements test set
        // or not.
        let mut flags = real_biq::field_value(rng, "BLDG", BLDG_FLAGS, 4, false, Some(0))? & !(1 | 0x80000);
        if rng.random() < 0.4 {
            flags |= 1;
        }
        if rng.random() < 0.3 {
            flags |= 0x80000;
        }
        put32(&mut data, BLDG_FLAGS as i64, flags);
        let mut chars = real_biq::field_value(rng, "BLDG", BLDG_CHARACTERISTICS, 4, false, Some(0))? & !0xC;
        chars |= rng.choice(&[0, 0, 4, 8, 0xC]);
        put32(&mut data, BLDG_CHARACTERISTICS as i64, chars);
        // And its wonder flags, which an improvement's adding reads (city_add_or_remove_improvement's two free
        // advances).
        let wonder_flags = real_biq::field_value(rng, "BLDG", BLDG_WONDER_FLAGS, 4, false, Some(0))?;
        put32(&mut data, BLDG_WONDER_FLAGS as i64, wonder_flags);
        buildings.push(data);
    }
    let types_at = if types.is_empty() { 0 } else { array(cx, &types, &Sparse::new(0))? };
    let buildings_at = if buildings.is_empty() { 0 } else { array(cx, &buildings, &Sparse::new(0))? };
    for (off, v) in [
        (SC_CIV_COUNT, ncivs),
        (SC_CIVS, civ_array),
        (SC_UNIT_TYPE_COUNT, ntypes),
        (SC_UNIT_TYPES, types_at),
        (SC_BUILDING_COUNT, nbuildings),
        (SC_BUILDINGS, buildings_at),
    ] {
        cx.st.write32(scenario + off, v);
        // The copies reach a named global of the scenario's at its own place where the tester gives it
        // one (gen-core's relocation), the hand-written code through the scenario: both have the
        // value.
        if let Some((_, name)) = SCENARIO_NAMES.iter().find(|(o, _)| *o == off) {
            if let Some(at) = cx.places.get(*name).copied() {
                if at != scenario + off {
                    cx.st.write32(at, v);
                }
            }
        }
    }
    let a = cx.rng.randrange_to(ntypes.max(1));
    cx.st.write32(cx.places["scenario_basic_barbarian"], a);
    if starting {
        start_world(cx, scenario, ntypes)?;
    }
    if setup {
        let grid = vtable(cx, GRID_SLOTS, &[(GRID_ON, "thiscall0")])?;
        cx.st.write32(cx.places["map_renderer"], grid);
    }

    // The owner types that the readers' resets and the install's scenario files give each record
    // (biq_city_read, biq_unit_read, biq_colony_read and biq_start_location_read; real_biq).
    let sloc_count = if e == 1 || cx.rng.random() < 0.15 { 0 } else { many(cx.rng, 8) };
    let mut locations = Vec::new();
    for _ in 0..sloc_count {
        let rng = &mut *cx.rng;
        let k = rng.choice(&[0, 0, 2, 3, 3]);
        let (x, y) = where_(rng, &city_spots, width, count);
        // The start locations take any record's owner but anyone's for a civilization where a player
        // may have any, indexing the bytes of those taken unchecked: the real scenarios' owners are
        // below their count of civilizations, which their 31 RACE records always keep.
        let o = if k == 0 { 0 } else { owner(rng, 2, ncivs) };
        locations.push(whole(&le_words([k, o, x, y])));
    }
    let mut colonies = Vec::new();
    for _ in 0..many(cx.rng, 6) {
        let rng = &mut *cx.rng;
        // A civilization's, as the install's scenarios have them, or a player's (3), as their cities and
        // units have.
        let k = rng.choice(&[2, 3, 3]);
        // On the map: a colony's placement takes its tile unchecked, and the editor places one on a tile.
        // Its improvement as the scenarios', or an outpost (3), which the placement adds as one.
        let (x, y) = where_(rng, &city_spots, width, count);
        let o = owner(rng, k, ncivs);
        colonies.push(whole(&le_words([k, o, x, y, rng.choice(&[0, 1, 2, 3])])));
    }
    let mut city_records = Vec::new();
    for _ in 0..many(cx.rng, 6) {
        let mut data = Sparse::new(CITY_SIZE as usize);
        let rng = &mut *cx.rng;
        let k = rng.choice(&[2, 3, 3]);
        let (mut x, mut y) = where_(rng, &city_spots, width, count);
        let mut o = owner(rng, k, ncivs);
        // A record of a civilization without a player, which the start does not place, is on a tile
        // without a city (the tiles are a pool's): the cities on the map at a new game are those that
        // records of players in play placed, and the wonders' placement takes the player of a record at
        // a city's tile unchecked.
        let on_city = city_tiles.contains(&tiles[((width >> 1) * y + (x >> 1)) as usize]);
        if k == 2 && !has_player(o) && on_city {
            let free: Vec<i64> = (0..count).filter(|i| !city_tiles.contains(&tiles[*i as usize])).collect();
            if !free.is_empty() {
                (x, y) = spot(width, rng.choice(&free));
            } else {
                o = (0..ncivs).find(|c| has_player(*c)).unwrap_or(o);
            }
        }
        data.put(2, &name_field(rng.choice(&NAMES), 24));
        let listed: Vec<i64> = if nbuildings != 0 {
            (0..rng.randrange_to(4)).map(|_| rng.randrange_to(nbuildings)).collect()
        } else {
            Vec::new()
        };
        // (The reader reallocates the block for the count, so a record without buildings has one too.)
        let built = if listed.is_empty() { place(cx, &le_words([-1]))? } else { place(cx, &le_words(listed.iter().copied()))? };
        let rng = &mut *cx.rng;
        let culture = if rng.random() < 0.9 { rng.choice(&[0, 1, 10, 150]) } else { rng.randrange_to(1000) };
        let size = rng.choice(&[1, 1, 2, 5]);
        put_words(&mut data, 0x1C, &[k, built, culture, listed.len() as i64, o, size, x, y]);
        put32(&mut data, 0x44, rng.choice(&[0, 0, 1]));
        city_records.push(data);
    }
    let mut units = Vec::new();
    for _ in 0..many(cx.rng, 8) {
        let rng = &mut *cx.rng;
        let mut data = Sparse::new(UNIT_SIZE as usize);
        let k = rng.choice(&[1, 2, 3, 3]);
        let (x, y) = where_(rng, &city_spots, width, count);
        let unit_type = rng.randrange_to(ntypes.max(1));
        let strategy = if rng.random() < 0.6 { -1 } else { rng.choice(&[0, 1, 2, 5, 19]) };
        let experience = rng.randrange_to(4);
        let o = if k != 1 { owner(rng, k, ncivs) } else { rng.randrange_to(5) };
        put_words(&mut data, 0x20, &[k, experience, o, unit_type, strategy, x, y]);
        data.put(0x3C, &name_field(if rng.random() < 0.6 { b"" } else { b"Custom" }, 57));
        put32(&mut data, 0x78, rng.choice(&[0, 0, 0, 1]));
        units.push(data);
    }
    let mut arrays = [0; 3];
    for (off, coff, recs) in [
        (SC_SLOCS, SC_SLOC_COUNT, &locations),
        (SC_COLONIES, SC_COLONY_COUNT, &colonies),
        (SC_CITIES, SC_CITY_COUNT, &city_records),
        (SC_UNITS, SC_UNIT_COUNT, &units),
    ] {
        let at = counted(cx, recs)?;
        cx.st.write32(scenario + off, at);
        cx.st.write32(scenario + coff, recs.len() as i64);
        if off == SC_COLONIES {
            arrays[0] = at;
            for (i, record) in recs.iter().enumerate() {
                let i = i as i64;
                if record.get_u32(0) == 3 {
                    ranges::reached(
                        cx.st,
                        Where::Address(at + CLNY_SIZE * i),
                        Placed("player-colony"),
                        4,
                    );
                }
                if record.get_u32(0x10) == 3 {
                    ranges::reached(
                        cx.st,
                        Where::Address(at + CLNY_SIZE * i + 0x10),
                        Placed("scenario-outpost"),
                        4,
                    );
                }
            }
        }
        if off == SC_CITIES {
            arrays[1] = at;
        }
        if off == SC_UNITS {
            arrays[2] = at;
        }
    }

    // The players, the game and the labels.
    let players = cx.places["players"];
    for p in 0..32 {
        let at = players + PLAYER_SIZE * p;
        if starting {
            constructed_player(cx, at);
        }
        // A player's id is its index (invariants::players), and its race one of the scenario's
        // civilizations, whose city names the placements take (the new game gives every player one).
        let rng = &mut *cx.rng;
        let tiles_explored = rng.randrange_to(80);
        let next_name = rng.randrange_to(4);
        let culture = rng.choice(&[0, 3, 100]);
        // Its era, one of the four, which the setup reads of the screen's player after the players' start
        // (a new game's player keeps the last game's until its start sets it).
        let era = rng.randrange_to(4);
        let wonders: Vec<i64> = (0..nbuildings.max(1)).map(|_| rng.choice(&[-1, -1, 0, 2])).collect();
        // None where the start allocates them, as the constructor leaves them (constructed_player).
        let wonders = if starting { 0 } else { place(cx, &le_words(wonders))? };
        for (off, v, named) in [
            (PLAYER_ID, p, "players_id"),
            (PLAYER_RACE, races[p as usize], "players_race"),
            (PLAYER_TILES, tiles_explored, ""),
            (PLAYER_NEXT_NAME, next_name, ""),
            (PLAYER_CULTURE, culture, ""),
            (PLAYER_ERA, era, "players_era"),
            (PLAYER_CAPITAL, -1, "players_capital"),
            (PLAYER_SMALL_WONDERS, wonders, "players_small_wonder_cities"),
            // Not mobilized (0xa4), as no player is while the game is set up, which a city's production
            // given by its record reads (city_set_production).
            (0xA4, 0, ""),
        ] {
            cx.st.write32(at + off, v);
            if let Some(a) = cx.places.get(named).copied() {
                if a != players + off {
                    cx.st.write32(a + PLAYER_SIZE * p, v);
                }
            }
        }
        civ3_gen_units::city_queries::order_arrays(cx, p, nbuildings.max(ntypes))?;
    }
    let game = cx.places["game"];
    if starting {
        // Random civilization selection reads the culturally-linked start setting before the player's
        // start stubs have changed anything.
        let v = cx.rng.choice(&[0x4801F, 0x4805F]);
        cx.st.write32(game + 0x24, v);
    }
    let v = cx.rng.getrandbits(32);
    cx.st.write32(game + GAME_RANDOM, v);
    cx.st.write32(game + GAME_PLAYERS, player_bits);
    cx.st.write32(game + GAME_LAST_PLAYER, last_player);
    // The races in play, those of the players up to the last, as the start sets them.
    let mut played = 0;
    for r in in_play {
        played |= 1 << (r & 31);
    }
    cx.st.write32(game + GAME_RACES, played);
    if starting {
        reset_game(cx, game);
    }
    cx.st.write32(RACE_SEARCH_AT, RACE_SEARCH_MARK);
    // The game's tribes random bytes, the driver's fill.
    let label = place(cx, b"New\0")?;
    let progress = place(cx, b"Placing\0")?;
    let mut table = Sparse::new(LABELS_END);
    for o in LABELS_NEW {
        put32(&mut table, o as i64, label);
    }
    for o in LABELS_PROGRESS {
        put32(&mut table, o as i64, progress);
    }
    let a = place_sparse(cx, &table)?;
    cx.st.write32(cx.places["text_labels"], a);
    let v = cx.rng.choice(&[0, 1, 2, 31]);
    cx.st.write32(cx.places["screen_player"], v);
    cx.ctx.set(Scen { ncivs, colonies, cities: city_records, units, arrays });
    Ok(())
}

/// A new record of a kind where the world has none: as the editor makes them, of the first
/// civilization's, a city of size 1 and a unit of the first type.
fn new_city(cx: &mut Cx) -> Result<Vec<u8>, GenError> {
    let mut data = vec![0u8; CITY_SIZE as usize];
    data[2..26].copy_from_slice(&name_field(NAMES[0], 24));
    // (Its buildings' block, which the reader reallocates for no count.)
    let built = place(cx, &le_words([-1]))?;
    for (k, v) in [2, built, 0, 0, 1, 1, 2, 2].into_iter().enumerate() {
        data[0x1C + 4 * k..0x20 + 4 * k].copy_from_slice(&(v as u32).to_le_bytes());
    }
    data[0x40..0x44].copy_from_slice(&1u32.to_le_bytes());
    Ok(data)
}

fn new_unit() -> Vec<u8> {
    let mut data = vec![0u8; UNIT_SIZE as usize];
    for (k, v) in [1i64, 0, 0, 0, -1, 2, 2].into_iter().enumerate() {
        data[0x20 + 4 * k..0x24 + 4 * k].copy_from_slice(&(v as i32).to_le_bytes());
    }
    data
}

/// A value of one of KINDS, with the edge'th case in edge states.
/// A scenario's field at `off`, and at its named global where the tester places that apart (gen-core's
/// relocation).
fn scenario_field(cx: &mut Cx, scenario: i64, off: i64, name: &str, v: i64) {
    cx.st.write32(scenario + off, v);
    if let Some(at) = cx.places.get(name).copied().filter(|a| *a != scenario + off) {
        cx.st.write32(at, v);
    }
}

/// What the players' start takes of a LEAD record (player_start.cpp), as its reader leaves it
/// (biq/leader.cpp): its difficulty (a DIFF record's, or the game's, -2), initial era, cash and
/// government (a GOVT record's, or the reset's -1 where the record ends before it), and its start
/// techs and units, arrays of their counts.
fn leader_start(cx: &mut Cx, record: &mut Sparse, ntypes: i64) -> Result<(), GenError> {
    let rng = &mut *cx.rng;
    let difficulties = (real_biq::first_file_records("DIFF").len() as i64).max(1);
    let difficulty = if rng.random() < 0.3 { -2 } else { rng.randrange_to(difficulties) };
    let era = rng.randrange_to(START_ERAS);
    let cash = rng.choice(&[0, 0, 10, 100, 1000]);
    let government = if rng.random() < 0.1 { -1 } else { rng.randrange_to(START_GOVERNMENTS) };
    put_words(record, 0x40, &[difficulty, era, cash, government]);
    let n = rng.choice(&[0, 0, 1, 3]);
    let techs: Vec<i64> = (0..n).map(|_| rng.randrange_to(START_TECHS)).collect();
    let units: Vec<i64> = (0..rng.choice(&[0, 0, 1, 2])).flat_map(|_| [rng.randrange(1, 3), rng.randrange_to(ntypes)]).collect();
    let tech_at = if techs.is_empty() { 0 } else { place(cx, &le_words(techs.iter().copied()))? };
    let unit_at = if units.is_empty() { 0 } else { place(cx, &le_words(units.iter().copied()))? };
    put32(record, 0x34, unit_at);
    put32(record, 0x3C, tech_at);
    put32(record, 0x50, techs.len() as i64);
    put32(record, 0x54, units.len() as i64 / 2);
    Ok(())
}

/// What the players' start reads of the scenario beyond the placements' (player_start.cpp), as a
/// loaded scenario has it: its GOVT records (the install's, their default government the last of
/// them that is the default, else 0, as the reader sets it: biq/government.cpp), the heap's bytes
/// before them, which a LEAD record's government of -1 reads; its TECH records (the install's first,
/// their eras of the four and their prerequisites earlier ones, of the start's count: the editor's
/// records), with the game's array of who knows each, which the new game's reset left empty
/// (game_reset_tech_array); and the RULE's start gold, start units, scout, flag unit and default
/// difficulty, a real scenario's.
fn start_world(cx: &mut Cx, scenario: i64, ntypes: i64) -> Result<(), GenError> {
    let mut governments = Vec::new();
    let mut default = 0;
    // Their vtable the image's, where the tester relocates it.
    let vtable = cx.places.get("government_vtable").copied().unwrap_or(0);
    for g in 0..START_GOVERNMENTS {
        let data = civ3_gen_rules::biq::government_bytes(cx.rng, cx.lay, cx.st, None, vtable)?;
        if data.get_u32(GOVT_IS_DEFAULT) != 0 {
            default = g;
        }
        governments.push(data);
    }
    let before = whole(&cx.rng.randbytes(GOVT_SIZE));
    let at = array(cx, &governments, &before)? + GOVT_SIZE as i64;
    scenario_field(cx, scenario, SC_GOVERNMENT_COUNT, "scenario_government_count", START_GOVERNMENTS);
    scenario_field(cx, scenario, SC_GOVERNMENTS, "scenario_governments", at);
    scenario_field(cx, scenario, SC_DEFAULT_GOVERNMENT, "", default);
    let real = real_biq::first_file_records("TECH");
    let mut techs = Vec::new();
    for t in 0..START_TECHS {
        let mut data = Sparse::new(TECH_SIZE);
        if !real.is_empty() {
            data.put(0, &real_biq::memory("TECH", &real[t as usize % real.len()]));
        }
        let rng = &mut *cx.rng;
        put32(&mut data, TECH_ERA as i64, rng.randrange_to(START_ERAS));
        for k in 0..4 {
            let p = if t > 0 && rng.random() < 0.3 { rng.randrange_to(t) } else { -1 };
            put32(&mut data, (TECH_PREREQS + 4 * k) as i64, p);
        }
        techs.push(data);
    }
    let at = array(cx, &techs, &Sparse::new(0))?;
    scenario_field(cx, scenario, SC_TECH_COUNT, "scenario_tech_count", START_TECHS);
    scenario_field(cx, scenario, SC_TECHS, "scenario_techs", at);
    let known = place(cx, &vec![0u8; 4 * START_TECHS as usize])?;
    cx.st.write32(cx.places["game"] + GAME_KNOWN, known);
    let rng = &mut *cx.rng;
    let gold = rng.choice(&[0, 10, 100]);
    let (one, two) = (rng.randrange_to(ntypes), rng.randrange_to(ntypes));
    let scout = if rng.random() < 0.2 { -1 } else { rng.randrange_to(ntypes) };
    let flag = rng.randrange_to(ntypes);
    let at = RULES_DEFAULT_DIFFICULTY as usize;
    let real: Vec<i64> = real_biq::file_records("RULE")
        .iter()
        .filter_map(|b| real_biq::rules(b))
        .map(|(m, _, _)| i64::from(i32::from_le_bytes([m[at], m[at + 1], m[at + 2], m[at + 3]])))
        .collect();
    let difficulty = if real.is_empty() { rng.randrange_to(3) } else { rng.choice(&real) };
    for (off, name, v) in [
        (RULES_START_GOLD, "scenario_start_gold", gold),
        (RULES_START_UNIT_1, "scenario_start_unit_1", one),
        (RULES_START_UNIT_2, "scenario_start_unit_2", two),
        (RULES_SCOUT, "", scout),
        (RULES_FLAG_UNIT, "scenario_flag_unit", flag),
        (RULES_DEFAULT_DIFFICULTY, "", difficulty),
    ] {
        scenario_field(cx, scenario, SC_RULES + off, name, v);
    }
    Ok(())
}

/// The game as its reset leaves it before the players' start (game_reset, new_game.cpp, which the
/// test stubs): no players, people or races in it, its turn 0, and the units', cities', colonies' and
/// airbases' lists empty, as their constructor leaves them before a first game.
fn reset_game(cx: &mut Cx, game: i64) {
    for off in [GAME_HUMANS, GAME_PLAYERS, GAME_RACES, GAME_TURN] {
        cx.st.write32(game + off, 0);
    }
    for name in ["unit_list", "city_list", "colony_list", "airbase_list"] {
        let at = cx.places[name];
        cx.st.write(at + LIST_SLOTS, &le_words([0, -1, 0, -1, 0]));
    }
    // The deals' nodes' vtable, the image's, its deletion the game's.
    let entry = cx.guests["copy:triple_node_delete"].entry();
    cx.st.write32(cx.places["triple_node_vtable"], entry);
}

/// A player of the game's static array as its constructor leaves it, which the start resets
/// (player_start.cpp): the image's zeros (the players are static) where no world wrote, with its three arrays of 32 deals'
/// lists empty with their vtable and its hash empty without buckets (player_base_construct,
/// player.cpp), and no arrays by record or by landmass, which the start frees and allocates.
fn constructed_player(cx: &mut Cx, at: i64) {
    for off in (0..PLAYER_SIZE).step_by(4) {
        if !cx.st.contains_write(at + off) {
            cx.st.write32(at + off, 0);
        }
    }
    let list_vtable = cx.places["triple_list_vtable"];
    for lists in [PLAYER_LISTS, PLAYER_HOTSEAT_OFFERS, PLAYER_LISTS_1ED0] {
        let words: Vec<i64> = (0..32).flat_map(|_| [list_vtable, 0, 0, 0]).collect();
        cx.st.write(at + lists, &le_words(words));
    }
    cx.st.write_zeros(at + PLAYER_ARRAYS, PLAYER_ARRAYS_END - PLAYER_ARRAYS);
    cx.st.write_zeros(at + PLAYER_LANDMASSES, 4);
    let hash_vtable = cx.places["player_hash_vtable"];
    cx.st.write(at + PLAYER_HASH, &le_words([hash_vtable, 0, 0, 0, 0x1F]));
    // Its DataIO records' heads as their constructors leave them (dataio_construct, culture's and
    // espionage_construct's set_block): the player's "LEAD", its culture's "CULT" of the level to
    // the owner (none, -1), and its two espionages' "ESPN" of the owner (none) to the cost, of
    // kinds 1 and 2; and its ring of research goals, empty and changed.
    let fourcc = |name: &[u8; 4]| i64::from(u32::from_le_bytes(*name));
    cx.st.write32(at, cx.places["player_vtable"]);
    cx.st.write32(at + DATAIO_FOURCC, fourcc(b"LEAD"));
    let culture = at + PLAYER_CULTURE_IO;
    let vtable = cx.places["culture_vtable"];
    cx.st.write(culture, &le_words([vtable, 0, fourcc(b"CULT"), 0x10, 0, culture + 0x1C, culture + 0x28, 0, 0, 0, -1]));
    for (k, name) in ["espionage_vtable_1", "espionage_vtable_2"].iter().enumerate() {
        let e = at + PLAYER_ESPIONAGE + ESPIONAGE_SIZE * k as i64;
        let vtable = cx.places[*name];
        cx.st.write(e, &le_words([vtable, 0, fourcc(b"ESPN"), 0x20, 0, e + 0x1C, e + 0x38, -1]));
        cx.st.write32(e + ESPIONAGE_KIND, k as i64 + 1);
    }
    cx.st.write(at + PLAYER_RING, &le_words([cx.places["ring_vtable"], 1, 0, 0]));
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    if WORLDS.contains(&base) {
        // The placements allocate the scenario's new arrays, cities and units unchecked: the game would
        // crash where an allocation failed.
        cx.ctx.allocations_hold = true;
        make_world(cx, if base == "scen-map" { edge } else { None })?;
        return Ok(Val::Int(cx.places[match base {
            "scen-map" => "map",
            "scen-scenario" => "scenario",
            _ => "players",
        }]));
    }
    let ncivs = cx.ctx.get::<Scen>().unwrap_or_else(|| panic!("a {base} argument needs a scen- world before it")).ncivs;
    let starting = matches!(cx.ctx.function.as_str(), "game_start_players" | "mp_start_players");
    let rng = &mut *cx.rng;
    let v = match base {
        "scen-count" => match edge {
            Some(e) => (if starting { [1, 1, PLAYERS] } else { [1, 2, PLAYERS] })[e],
            None => rng.randrange(1, PLAYERS + 1),
        },
        "scen-civs" => {
            // The players' start takes a civilization or the RACE count (the random one) of its caller's
            // players (game_set_up): the setup's factions, the screen's choices with their gaps moved up
            // (player_setup.cpp), or a scenario's with any (-2) made the random one (new_game.cpp's copy
            // back after map_set_up_scenario); its fill of -1 (new_game.cpp:174) only past the entries the
            // start reads.
            let mut civs: Vec<i64> = match edge {
                Some(0) if starting => vec![ncivs; 9],
                Some(1) if starting => (0..9).map(|k| 1 + k % (ncivs - 1)).collect(),
                _ if starting => (0..9).map(|_| if rng.random() < 0.8 { rng.randrange(1, ncivs) } else { ncivs }).collect(),
                Some(0) => vec![-2; 9],
                Some(1) => (0..9).map(|k| k % ncivs).collect(),
                _ => (0..9).map(|_| if rng.random() < 0.6 { rng.randrange_to(ncivs) } else { rng.choice(&[-2, -2, -1, ncivs]) }).collect(),
            };
            if cx.ctx.unit_kinds.contains("scen-mp-records") {
                // The setup resolves its random choice (the RACE count) at start, whereas -2 is the
                // scenario owner's "any" sentinel.
                for c in &mut civs {
                    if *c == -2 {
                        *c = ncivs;
                    }
                }
            }
            place(cx, &le_words(civs))?
        }
        "scen-player" => {
            // A player of the game: the placements' callers give one whose bit is in the game's, or the
            // civilization's player, never -1. The barbarians (0) only for a unit: the scenario files'
            // cities and colonies are civilizations' and players', their units the barbarians' too.
            let low = if cx.ctx.function == "map_place_scenario_unit" { 0 } else { 1 };
            match edge {
                Some(e) => [1, low, 2, 31][e],
                None if rng.random() < 0.9 => rng.randrange(1, PLAYERS + 1),
                None => rng.choice(&[low, 31]),
            }
        }
        "scen-civ" => {
            if starting {
                match edge {
                    Some(e) => [1, M32][e],
                    None if rng.random() < 0.9 => rng.randrange(1, ncivs),
                    None => M32,
                }
            } else {
                // A scenario city's: a civilization's, never the barbarians' nor none (the install's CITY
                // records' owners are 1 to 19).
                match edge {
                    Some(e) => [1, ncivs - 1][e],
                    None => rng.randrange(1, ncivs),
                }
            }
        }
        "scen-colony" | "scen-city" | "scen-unit" => return record_value(cx, base, edge),
        "scen-mp-records" => {
            let mut data = Sparse::new(MP_RECORD * MP_ALL_RECORDS - 4);
            for i in MP_RECORDS..MP_ALL_RECORDS {
                let at = MP_RECORD * i;
                for off in MP_TEXTS {
                    data.put(at + off, &[0; 0x104]);
                }
                put32(&mut data, (at + MP_SLOT) as i64, -1);
                put32(&mut data, (at + MP_UNKNOWN_628) as i64, 2);
                put32(&mut data, (at + MP_CIV) as i64, -1);
                put32(&mut data, (at + MP_PLAYER) as i64, 1);
                put32(&mut data, (at + MP_KIND) as i64, 0);
            }
            // The network game's start and its screen take the records as the setup's sort leaves them
            // (mp_sort_player_records, before both): the machines' played slots (the AI, a person or a
            // host) before the open ones.
            let network = matches!(cx.ctx.function.as_str(), "mp_start_players" | "mp_setup_screen");
            let mut open_seen = false;
            for i in 0..MP_RECORDS {
                let at = MP_RECORD * i;
                for off in MP_TEXTS {
                    let mut text = if rng.randrange_to(3) < 2 { Vec::new() } else { rng.choice(&NAMES).to_vec() };
                    text.resize(0x104, 0);
                    data.put(at + off, &text);
                }
                put32(&mut data, (at + MP_GENDER) as i64, rng.choice(&[0, 0, 1, 2]));
                // A chosen civilization: one past the world's (any), which the start resolves for an AI only
                // where it has a start location, and uses anyway, is the setup screen's to resolve before; and
                // so is none (-1) for an AI with a start location, which the start places and starts with
                // RACE[-1] (game_start.cpp's chosen civilizations' pass, which tests only for any).
                let mut kind = rng.choice(&[0, 2, 2, 3, 4]);
                if network && i != 0 {
                    if open_seen {
                        kind = 0;
                    }
                    open_seen |= kind == 0;
                }
                let mut civs: Vec<i64> = (1..ncivs).collect();
                let located = read32(cx.st, cx.places["map"] + MAP_START_TILES + 4 * i as i64) != M32;
                // The network game's start and its screen take no played slot's none: the setup screen's draw
                // makes a chosen civilization of 0 or less the random one on the AI's, a person's and a host's
                // rows (mp_session_draw_settings, civ3/ui/mp_setup_draw.cpp), and the start would give the
                // player RACE[-1].
                if (kind != 2 || !located) && !(network && located && kind >= 2) {
                    civs.push(-1);
                }
                if i != 0 && kind == 2 && located {
                    civs.push(ncivs);
                }
                put32(&mut data, (at + MP_CIV) as i64, rng.choice(&civs));
                put32(&mut data, (at + MP_KIND) as i64, kind);
                // A person's or a host's record has its machine (another's id), and each machine's slot
                // its own player, as the setup's reset and sort leave them (mp_session_reset, the sort's
                // numbering, civ3/ui/mp_setup_session.cpp).
                let id = if i != 0 && kind >= 3 { 0x4000_0000 + i as i64 } else { 0 };
                if at >= 4 {
                    put32(&mut data, (at - 4) as i64, id);
                }
                put32(&mut data, (at + MP_PLAYER) as i64, if i == 0 { 1 } else { i as i64 });
                put32(&mut data, (at + MP_SLOT) as i64, if i != 0 && rng.random() < 0.7 { i as i64 } else { -1 });
                put32(&mut data, (at + MP_UNKNOWN_628) as i64, 2);
                data.put(at + MP_UNKNOWN_638, &[if id != 0 { rng.randrange(0, 2) as u8 } else { 0 }, 0, 0, 0]);
            }
            return Ok(Val::Bytes(data));
        }
        "scen-alliance-count" => {
            let n = if edge == Some(0) { 0 } else { ncivs - 1 };
            let setup = cx.places["game_setup"];
            let civs = if n != 0 { place(cx, &le_words(1..=n))? } else { 0 };
            cx.st.write32(setup + 8, civs);
            let alliances = if n != 0 {
                let words: Vec<i64> = (0..n).map(|_| cx.rng.randrange_to(3)).collect();
                place(cx, &le_words(words))?
            } else {
                0
            };
            cx.st.write32(setup + 12, alliances);
            cx.st.write(setup + 0x1A04, &[0; 5 * 5 * 4]);
            n
        }
        "setup-mode" => return setup_mode(cx, edge, ncivs),
        // scen-tribe
        _ => match edge {
            Some(e) => [0x4B, 0][e],
            None if rng.random() < 0.8 => rng.randrange_to(4),
            None => 0x4B,
        },
    };
    Ok(Val::Int(v))
}

fn record_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<Val, GenError> {
    let scen = cx.ctx.get::<Scen>().unwrap();
    let (count, first, at, size) = match base {
        "scen-colony" => (scen.colonies.len(), scen.colonies.first().cloned(), scen.arrays[0], CLNY_SIZE),
        "scen-city" => (scen.cities.len(), scen.cities.first().cloned(), scen.arrays[1], CITY_SIZE),
        _ => (scen.units.len(), scen.units.first().cloned(), scen.arrays[2], UNIT_SIZE),
    };
    if count != 0 && (edge == Some(0) || edge.is_none() && cx.rng.random() < 0.8) {
        return Ok(Val::Int(at + size * cx.rng.randrange_to(count as i64)));
    }
    let a = match (base, first) {
        (_, Some(record)) => place_sparse(cx, &record)?,
        ("scen-colony", None) => place(cx, &le_words([2, 1, 2, 2, 0]))?,
        ("scen-city", None) => {
            let record = new_city(cx)?;
            place(cx, &record)?
        }
        (_, None) => place(cx, &new_unit())?,
    };
    Ok(Val::Int(a))
}

fn setup_mode(cx: &mut Cx, edge: Option<usize>, n: i64) -> Result<Val, GenError> {
    let mode = match edge {
        Some(e) => [2, 0, 3][e],
        None => cx.rng.choice(&[2, 0, 3]),
    };
    // The C runtime's data of the thread, which rand allocates at its first draw, where a failure ends
    // the process (_amsg_exit, whose stub returns): the setup's draws have it.
    cx.ctx.allocations_hold = true;
    // The GAME section's playable civilizations, which the stub of their check answers by
    // (PLAYABLE_SETUP): none mostly, which makes every one playable, else a few of the world's past the
    // barbarians, with their alliances.
    let playable: Vec<i64> = if cx.rng.random() < 0.3 {
        let k = cx.rng.randrange(1, n) as usize;
        cx.rng.sample(&(1..n).collect::<Vec<i64>>(), k)
    } else {
        Vec::new()
    };
    let setup = cx.places["game_setup"];
    let civs = if playable.is_empty() { place(cx, &[0; 4])? } else { place(cx, &le_words(playable.iter().copied()))? };
    let alliances: Vec<i64> = playable.iter().map(|_| cx.rng.choice(&[0, 1, 2])).collect();
    let alliances = if alliances.is_empty() { place(cx, &[0; 4])? } else { place(cx, &le_words(alliances))? };
    cx.st.write(setup + 8, &le_words([civs, alliances, playable.len() as i64]));
    cx.st.write32(PLAYABLE_SETUP, setup);
    // The players' choices, the screen's or the setup's (NewGame's factions): a playable civilization of
    // the world's or the random one (their count) for the screen player and each other, or none, each of
    // the world's to one player at most, as the screen offers those not taken; and where the screen
    // player's is the random one, one is left for it to draw.
    let mut free = if playable.is_empty() { (1..n).collect() } else { playable };
    let rng = &mut *cx.rng;
    rng.shuffle(&mut free);
    let screen = if rng.random() < 0.6 { free.pop().unwrap() } else { n };
    let keep = usize::from(screen == n);
    let mut others = Vec::with_capacity(32);
    for _ in 0..32 {
        others.push(if rng.random() < 0.7 {
            if free.len() > keep && rng.random() < 0.6 {
                free.pop().unwrap()
            } else {
                n
            }
        } else {
            rng.choice(&[0, -1])
        });
    }
    if mode != 2 {
        let first = if rng.random() < 0.9 { 1 } else { M32 };
        let choices: Vec<i64> = [first, screen].into_iter().chain(others).collect();
        let a = place(cx, &le_words(choices))?;
        cx.st.write32(SETUP_CHOICES, a);
    } else {
        // NewGame's factions, -1 by default (conquests.ini's).
        let first = if rng.random() < 0.8 { screen } else { -1 };
        let factions: Vec<i64> = std::iter::once(first).chain(others[..30].iter().map(|c| if *c != 0 { *c } else { -1 })).collect();
        cx.st.write(cx.places["new_game"] + NEW_GAME_FACTIONS, &le_words(factions));
    }
    Ok(Val::Int(mode))
}

pub fn module() -> Module {
    Module {
        name: "map_scenario",
        kinds: vec![
            KindDecl::new("scen-map", 3).guests(WORLD_GUESTS).wide(),
            KindDecl::new("scen-scenario", 2).guests(WORLD_GUESTS).wide(),
            KindDecl::new("scen-barbarians", 1).guests(WORLD_GUESTS).wide(),
            KindDecl::new("scen-count", 3),
            KindDecl::new("scen-civs", 3),
            KindDecl::new("scen-player", 4),
            KindDecl::new("scen-civ", 2),
            KindDecl::new("scen-colony", 2),
            KindDecl::new("scen-city", 2),
            KindDecl::new("scen-unit", 2),
            KindDecl::new("scen-tribe", 2),
            KindDecl::new("scen-mp-records", 1),
            KindDecl::new("scen-alliance-count", 2),
            KindDecl::new("setup-mode", 3),
        ],
        looping: Some(Loop::First(WORLDS)),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_scenario", names: COPIED, bases: WORLDS }],
        ..Module::default()
    }
}
