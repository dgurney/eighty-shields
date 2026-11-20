//! Territory (civ3/game/territory.cpp). Core registers the kinds among its combined ones, whose
//! edge cases combine:
//!
//! - claim-map: the game's map, a world's (map-world, which the test's globals make first), with the map's vtable of
//!   copies of the game's tile lookups of slots 0x30 and 0x34 (COPIED), the rest random; a few cities of the first
//!   players (0, the barbarians, among them) on its tiles, in the city list, whose tiles have their ids; each city's
//!   culture per player, mostly small, and its founding date in years, months or weeks (now and then another unit), of a
//!   few years and months; the tiles' territory, mostly none or a city's owner, now and then another of the first 32
//!   players, their terrain now and then ocean, and the mark of tiles no city claims any more (bit 18 of the features)
//!   now and then, the cities' cultural levels 1 to 6; and the players' culture totals, small. In the edge states the
//!   first two cities tie: not at all, on their owners' culture, on that and their founding (of each unit), on those and
//!   their owners' totals, or with the same owner; and the map wraps as map-world's edge state has it;
//! - claim-city: a city of the claim-map, the first, then the second, then any (the same now and then);
//! - claim-x, claim-y: a tile's place (x + y even), mostly a city's or one around it, else any, a corner of the map or
//!   one on its edge: the lookups check none, and the game's callers pass the places of tiles;
//! - claim-tile-index: an index of the map's tiles, mostly any, else the first or the last;
//! - claim-neighbor: neighbor_offset's index of one of the 8 around a tile: 0 mostly (the borders' recomputation's), else
//!   one of the four diagonals the hole-filling pass looks at, as its two other calls pass (0x004ddb24, 0x004ddc8a): the
//!   index among the first nine of the signs of a move's differences, each divided by its magnitude (0x005e6d20), which
//!   are the diagonals 1, 3, 5 and 7;
//! - claim-owner: a player: 0, one of the cities' owners, or another of the first 32;
//! - claim-map also makes what a tile's change of hands and the borders' recomputation read: the tiles' vtable with copies
//!   of the game's set_flags, clear_flags and set_territory (TILE_COPIED), their camps, goody huts, airfields, radar
//!   towers, outposts, colonies' ids and resources now and then; the lists of colonies, airbases, radar towers and
//!   outposts, a colony and one or two of the others, each on a tile of a player's, and the players' and the game's counts
//!   of them; a few units on the tiles, some of an air type; the scenario's worker jobs (real scenarios' records, each of a
//!   tech of a few or none), resources and their techs, and the players that know each tech; the players' ids, wars and
//!   tiles discovered, the game's players and the main screen's player; and the city nearest a tile, which
//!   find_nearest_city's stub gives (none or one of the cities), with the distance it leaves;
//! - bounce-player, bounce-other: the player of a unit of a world of units (unit_queries' query-unit), which stands in
//!   the territory of bounce-other, another civilization (never the barbarians, as a deal's other side is), the tiles'
//!   territory mostly none, the player's or that one's; and that civilization, else another of the first or any; the city
//!   nearest a tile is one of that world's.
//!
//! The kinds but the first need it first among the arguments (ecx).

use crate::city_turn::{NEAREST_CITY, R};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::M32;
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_checks::{invariants, real_biq};
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_units::unit_queries::{self as uq, Query};
use civ3_gen_units::{le_words, pick, place, place_sparse, read32};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::WorldMap;

// The game's tile lookups that the map's vtable holds, and the tile methods a claim-map's tiles hold, by slot, whose
// copies the tests that make a claim-map need.
pub const MAP_COPIED: [(i64, &str); 2] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked")];
pub const TILE_COPIED: [(i64, &str); 3] = [(0xCC, "tile_clear_flags"), (0xE0, "tile_set_flags"), (0x108, "tile_set_territory")];
pub const COPIED: &[&str] = &[MAP_COPIED[0].1, MAP_COPIED[1].1, TILE_COPIED[0].1, TILE_COPIED[1].1, TILE_COPIED[2].1];
pub const COPYING: &[&str] = &["claim-map"];
pub const MAP_VTABLE_SLOTS: i64 = 0x38 / 4;

// A city (civ3/include/civ3/game/city.h): what the claims read.
pub const CITY_SIZE: i64 = 0x544;
pub const CITY_ITEM: i64 = 0x1C;
pub const CITY_ID: i64 = 0x20;
pub const CITY_X: i64 = 0x24;
pub const CITY_Y: i64 = 0x26;
pub const CITY_OWNER: i64 = 0x28;
pub const CITY_CULTURE: i64 = 0x140;
pub const CITY_FOUNDED: i64 = 0x2FC;
pub const CITY_LEVEL: i64 = 0x5C;
// The founding date's unit, month, week and year (game.h's Date).
pub const DATE_UNIT: i64 = 0x5C;
pub const DATE_MONTH: i64 = 0x60;
pub const DATE_WEEK: i64 = 0x64;
pub const DATE_YEAR: i64 = 0x68;
// The players' culture totals (player.h's Culture at 0x181c, its total at 0x20).
pub const PLAYER_SIZE: i64 = 0x20E4;
pub const PLAYER_UNITS_BY_STRATEGY: i64 = 0x108;
pub const PLAYER_CULTURE_TOTAL: i64 = 0x183C;
pub const PLAYERS: i64 = 4;
// The city list's slots and last (id_list.h).
pub const LIST_SLOTS: i64 = 0x04;
pub const LIST_LAST: i64 = 0x10;
pub const CITIES: i64 = 6;
// A tile's territory, terrain (flags[1] bits 12 to 15) and features (flags[2]), and the mark and the ocean.
pub const TILE_TERRITORY: i64 = 0x05;
pub const TILE_CITY: i64 = 0x1A;
pub const TILE_TERRAIN: i64 = 0x2C;
pub const TILE_FEATURES: i64 = 0x30;
pub const MARK: i64 = 1 << 18;
pub const OCEAN: i64 = 13;

/// What the first two cities of an edge state tie on.
#[derive(Clone, Copy, PartialEq)]
enum Tie {
    Absent,
    Culture,
    Founded,
    Total,
    Owner,
}

// The edge states' ties of the first two cities, and the founding date's unit for a tie on it.
const TIES: [(Tie, i64); 8] =
    [(Tie::Absent, 0), (Tie::Culture, 0), (Tie::Founded, 0), (Tie::Founded, 1), (Tie::Founded, 2), (Tie::Total, 0), (Tie::Total, 1), (Tie::Owner, 0)];
pub const TILE_INDEX_EDGES: i64 = 3;
pub const NEIGHBOR_EDGES: i64 = 5;
pub const OWNER_EDGES: i64 = 4;
pub const PLACE_EDGES: i64 = 6;
pub const FIRST: &[&str] = &["claim-map", "bounce-player"];

// The overlays' bits of what goes with a tile that changes hands, and the tile's building, resource and victory_location, whose
// low bits the world's building_owner answers (tile_building_owner_guest).
pub const TILE_OVERLAYS: i64 = 0x28;
pub const TILE_RESOURCE: i64 = 0x08;
pub const TILE_BUILDING: i64 = 0x1C;
pub const TILE_VICTORY_LOCATION: i64 = 0x22;
pub const CAMP: i64 = 1 << 7;
pub const HUT: i64 = 1 << 5;
pub const AIRFIELD: i64 = 1 << 29;
pub const RADAR: i64 = 1 << 30;
pub const OUTPOST: i64 = 1 << 31;
// The building lists by their globals, their slots and last (id_list.h), and a building's size.
pub const LISTS: [&str; 4] = ["colony_list", "airbase_list", "radar_tower_list", "outpost_list"];
pub const BUILDINGS: i64 = 2;
pub const BUILDING_SIZE: i64 = 0x40;
// A building's id (tile.h's MapBuilding, its place and owner after it), and the players' and the game's counts of each
// kind (player.h, game.h).
pub const BUILDING_ID: i64 = 0x20;
pub const BUILDING_COUNTS: [(&str, i64, i64); 4] = [("colony_list", 0x198, 0x3C), ("airbase_list", 0x11C8, 0x148), ("radar_tower_list", 0x11DC, 0x150), ("outpost_list", 0x11E0, 0x154)];
pub const PLAYER_TILES_DISCOVERED: i64 = 0xA8;
// The units: their id, place, owner and type (unit.h), and the unit types' class (biq/unit_type.h).
pub const UNIT_SIZE: i64 = 0x404;
pub const UNIT_ID: i64 = 0x20;
pub const UNIT_X: i64 = 0x24;
pub const UNIT_Y: i64 = 0x28;
pub const UNIT_OWNER: i64 = 0x34;
pub const UNIT_TYPE: i64 = 0x40;
pub const UNITS: i64 = 6;
pub const TYPE_SIZE: i64 = 0x138;
pub const TYPE_STRATEGIES: i64 = 0x8C;
pub const TYPE_CLASS: i64 = 0x9C;
pub const TYPES: i64 = 4;
// The worker jobs (13 of 0x74, the airfield's the 9th, its tech at 0x48), the resources (0x5c each, their tech at 0x4c),
// the techs, and the game's mask of who knows each.
pub const JOB_SIZE: i64 = 0x74;
pub const JOBS: i64 = 13;
pub const JOB_TECH: i64 = 0x48;
pub const AIRFIELD_JOB: i64 = 9;
pub const GOOD_SIZE: i64 = 0x5C;
pub const GOODS: i64 = 4;
pub const GOOD_TECH: i64 = 0x4C;
pub const TECHS: i64 = 8;
pub const GAME_KNOWN: i64 = 0x4F4;
pub const GAME_PLAYER_BITS: i64 = 0x68;
pub const PLAYER_ID: i64 = 0x1C;
pub const PLAYER_AT_WAR: i64 = 0xD30;

struct Claim {
    cities: Vec<i64>,
    owners: Vec<i64>,
    places: Vec<(i64, i64)>,
    picked: usize,
    y: Option<i64>,
}

struct Bounce(i64);

/// A founding date: its unit (years, months or weeks), a month, a week and a year, each of a few.
pub fn date(rng: &mut Random, unit: Option<i64>) -> Vec<u8> {
    let unit = match unit {
        Some(u) => u,
        None => rng.choice(&[0, 0, 1, 2]),
    };
    let year = if rng.random() < 0.9 { rng.choice(&[0, 0, 1, 2, -1, -4000]) } else { rng.randrange(-4000, 2050) };
    let month = rng.randrange_to(3);
    let week = rng.randrange_to(3);
    le_words([unit, month, week, year])
}

/// A city of random bytes but for its id, place, owner, culture per player and founding date.
fn city_object(rng: &mut Random, cid: i64, x: i64, y: i64, owner: i64) -> Sparse {
    let mut data = Sparse::new(CITY_SIZE as usize);
    data.put_u32(CITY_ID as usize, cid);
    data.put_le(CITY_X as usize, x, 2);
    data.put_le(CITY_Y as usize, y, 2);
    data.put_le(CITY_OWNER as usize, owner, 1);
    // Its cultural level, which indexes the claims' reach: 1 to 6.
    data.put_u32(CITY_LEVEL as usize, rng.randrange(1, 7));
    for p in 0..32 {
        let v = if rng.random() < 0.9 { rng.choice(&[0, 0, 1, 5, 10]) } else { rng.randrange_to(5000) };
        data.put_u32((CITY_CULTURE + 4 * p) as usize, v);
    }
    data.put((CITY_FOUNDED + DATE_UNIT) as usize, &date(rng, None));
    data
}

fn dword(b: &[u8], at: usize) -> i64 {
    i32::from_le_bytes([b[at], b[at + 1], b[at + 2], b[at + 3]]) as i64
}

fn map_of(cx: &Cx, base: &str) -> WorldMap {
    cx.ctx.world_map.clone().unwrap_or_else(|| panic!("a {base} needs a map-world for its map"))
}

/// What the borders' recompute calls through vtables where a test's copies run it (BORDERS_COPY) in another world than a
/// claim-map, as the claim-map has them: the map's tile lookups (its vtable's 0x30 and 0x34; a vtable of the map's own
/// where a world gave it none, its other slots none of the test's calls) and the tiles' setters of their flags and
/// territory, the game's methods (generate's territory copies); the cities' culture levels and cultures, their owners in
/// the game, and the players' wars and culture.
fn borders_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::BORDERS_COPY) || cx.ctx.get::<Claim>().is_some() {
        return Ok(());
    }
    let Some(m) = cx.ctx.world_map.clone() else { return Ok(()) };
    for (slot, name) in TILE_COPIED {
        let entry = cx.guests[&format!("copy:{name}")].entry();
        cx.st.write32(m.vtable + slot, entry);
    }
    let held = cx.ctx.map_words.iter().find(|w| w.0 == 0).map(|w| w.1);
    let own = held.filter(|v| cx.lay.used().iter().any(|(lo, hi)| *lo <= *v && *v + 4 * MAP_VTABLE_SLOTS <= *hi));
    let vtable = match own {
        Some(v) => v,
        None => {
            // A world's shorter one keeps what it held.
            let words: Vec<i64> = (0..MAP_VTABLE_SLOTS)
                .map(|k| held.and_then(|v| cx.st.read_word32(v + 4 * k)).unwrap_or_else(|| cx.rng.getrandbits(32)))
                .collect();
            let v = place(cx, &le_words(words))?;
            match cx.ctx.map_words.iter_mut().find(|w| w.0 == 0) {
                Some(w) => w.1 = v,
                None => cx.ctx.map_words.push((0, v)),
            }
            v
        }
    };
    for (slot, name) in MAP_COPIED {
        let entry = cx.guests[&format!("copy:{name}")].entry();
        cx.st.write32(vtable + slot, entry);
    }
    // And each city's culture level, which picks its claim's radius (claim_radii's, 1 to 6: a new city's 1 and the
    // recompute's levels, city_founding.cpp, city_culture.cpp), and its culture by player, which a claim weighs (its
    // owner's, the others' none as its set-up clears them), where its own placement holds them and no world gave them;
    // its founding date, which a claim of equal culture weighs next (stronger_claim, game.cpp's compare_founding), a
    // date as a city's (date); its owner in the game (a player that leaves the game has its cities razed: player_end.cpp's
    // check_elimination), which a goody hut on a tile the recompute gives it divides by (player_hut_outcome, 0x0055ba17).
    let game = cx.places["game"];
    let mut owners = 0;
    for city in civ3_gen_units::finds::list_items(cx, "city_list") {
        let own = |cx: &Cx, at: i64, n: i64| cx.lay.used().iter().any(|(lo, hi)| *lo <= city && at + n <= *hi);
        let at = city + CITY_LEVEL;
        if own(cx, at, 4) && !cx.st.contains_write(at) {
            let v = cx.rng.choice(&[1, 1, 2, 3, 4, 6]);
            cx.st.write32(at, v);
        }
        let at = city + CITY_FOUNDED + DATE_UNIT;
        if own(cx, at, 16) && (0..16).all(|k| !cx.st.contains_write(at + k)) {
            let d = date(cx.rng, None);
            cx.st.write(at, &d);
        }
        let owner = cx.st.read_written(city + CITY_OWNER, 1).map(|b| i64::from(b[0]));
        if let Some(o) = owner.filter(|o| *o < 32) {
            owners |= 1 << o;
            for k in 0..32 {
                let at = city + CITY_CULTURE + 4 * k;
                if own(cx, at, 4) && !cx.st.contains_write(at) {
                    let v = if k == o { cx.rng.choice(&[0, 3, 10, 100, 1000]) } else { 0 };
                    cx.st.write32(at, v);
                }
            }
        }
    }
    if let Some(bits) = cx.st.read_word32(game + invariants::GAME_PLAYER_BITS) {
        cx.st.write32(game + invariants::GAME_PLAYER_BITS, bits | owners | 1);
    }
    // And every player's wars, which the recompute asks of each player in the game (player.h's at_war, 0xd30): as its
    // start leaves them where no world gave them, at war only between the barbarians and the others
    // (player_start.cpp's reset_relations), at the players and their copy.
    let players = cx.places["players"];
    let war_copy = cx.places.get("players_at_war").copied();
    for i in 0..32 {
        for j in 0..32 {
            let at = players + invariants::PLAYER_SIZE * i + 0xD30 + j;
            if !cx.st.contains_write(at) {
                let v = u8::from((i == 0 || j == 0) && i != j);
                cx.st.write(at, &[v]);
                if let Some(g) = war_copy {
                    cx.st.write(g + invariants::PLAYER_SIZE * i + j, &[v]);
                }
            }
        }
    }
    // And every player's culture total, which the claims and the holes compare (the players' culture at 0x181c).
    for k in 0..32 {
        let at = players + invariants::PLAYER_SIZE * k + 0x181C + 0x20;
        if !cx.st.contains_write(at) {
            let v = cx.rng.choice(&[0, 3, 100, 1000]);
            cx.st.write32(at, v);
            if let Some(&g) = cx.places.get("players_culture") {
                cx.st.write32(g + invariants::PLAYER_SIZE * k + 0x20, v);
            }
        }
    }
    Ok(())
}

/// The claim-map (the module's doc): the map's address.
pub fn make_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let m = map_of(cx, "claim-map");
    let (w, h) = (m.width, m.height);
    let mut words: Vec<i64> = (0..MAP_VTABLE_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for (slot, name) in MAP_COPIED {
        words[(slot / 4) as usize] = cx.guests[&format!("copy:{name}")].entry();
    }
    for (slot, name) in TILE_COPIED {
        cx.st.write32(m.vtable + slot, cx.guests[&format!("copy:{name}")].entry());
    }
    let vtable = place(cx, &le_words(words))?;

    // The cities, at places of their own, but now and then two at one.
    let count = cx.rng.randrange(2, CITIES + 1);
    let mut spots: Vec<(i64, i64)> = (0..h).flat_map(|y| (0..w).filter(move |x| (x + y) % 2 == 0).map(move |x| (x, y))).collect();
    cx.rng.shuffle(&mut spots);
    let (mut cities, mut owners) = (Vec::new(), Vec::new());
    for cid in 0..count {
        let (x, y) = if cx.rng.random() < 0.95 { spots[cid as usize % spots.len()] } else { spots[0] };
        let owner = cx.rng.randrange_to(PLAYERS);
        let data = city_object(cx.rng, cid, x, y, owner);
        cities.push(place_sparse(cx, &data)?);
        owners.push(owner);
        cx.st.write_le(m.tiles[((w >> 1) * y + (x >> 1)) as usize] + TILE_CITY, cid, 2);
    }
    let (tie, unit) = match edge {
        Some(e) => TIES[e],
        None => cx.rng.choice(&TIES),
    };
    let (a, b) = (cities[0], cities[1]);
    if tie == Tie::Owner {
        cx.st.write(b + CITY_OWNER, &[owners[0] as u8]);
        owners[1] = owners[0];
    }
    if tie != Tie::Absent {
        let culture = cx.rng.choice(&[0, 1, 7, 400]);
        cx.st.write32(a + CITY_CULTURE + 4 * owners[0], culture);
        cx.st.write32(b + CITY_CULTURE + 4 * owners[1], culture);
    }
    if matches!(tie, Tie::Founded | Tie::Total | Tie::Owner) {
        let founded = date(cx.rng, Some(unit));
        cx.st.write(a + CITY_FOUNDED + DATE_UNIT, &founded);
        // The same date, or one that the original's comparison takes for the same by its unit, or that ties on it in
        // months but not weeks.
        let mut other = founded;
        if cx.rng.random() < 0.3 {
            let k = (cx.rng.choice(&[DATE_MONTH, DATE_WEEK]) - DATE_UNIT) as usize;
            // A step the other way at 0, as a date's month and week are never negative.
            let v = dword(&other, k);
            let step = if v == 0 { 1 } else { cx.rng.choice(&[1, -1]) };
            other[k..k + 4].copy_from_slice(&((v + step) as i32).to_le_bytes());
        }
        if cx.rng.random() < 0.2 && matches!(dword(&other, 12), 0 | 1) {
            let v = 1 - dword(&other, 12);
            other[12..16].copy_from_slice(&(v as i32).to_le_bytes());
        }
        cx.st.write(b + CITY_FOUNDED + DATE_UNIT, &other);
    }
    let items: Vec<i64> = cities.iter().map(|c| if cx.rng.random() < 0.03 { 0 } else { c + CITY_ITEM }).collect();
    let at = place(cx, &le_words(items.iter().flat_map(|i| [-1, *i])))?;
    let list = cx.places["city_list"];
    cx.st.write32(list + LIST_SLOTS, at);
    let last = if cx.rng.random() < 0.95 { count - 1 } else { cx.rng.randrange(-1, count) };
    cx.st.write32(list + LIST_LAST, last);

    // The tiles' territory, terrain and mark.
    let mut known = owners.clone();
    known.sort_unstable();
    known.dedup();
    for t in m.pool.iter().chain([&m.dummy]) {
        let r = cx.rng.random();
        let owner = if r < 0.3 {
            0
        } else if r < 0.9 {
            cx.rng.choice(&known)
        } else {
            cx.rng.randrange_to(32)
        };
        cx.st.write(t + TILE_TERRITORY, &[owner as u8]);
        let kind = if cx.rng.random() < 0.15 { OCEAN } else { cx.rng.choice(&[0, 1, 2, 11, 12, 14]) };
        let v = cx.rng.getrandbits(32) & !0xF000 | kind << 12;
        cx.st.write32(t + TILE_TERRAIN, v);
        let bits = cx.rng.getrandbits(32) & !MARK;
        let v = bits | if cx.rng.random() < 0.35 { MARK } else { 0 };
        cx.st.write32(t + TILE_FEATURES, v);
    }

    // The players' culture totals: small, with ties.
    let players = cx.places["players"];
    for p in 0..32 {
        let total = if cx.rng.random() < 0.9 { cx.rng.choice(&[0, 0, 3, 10, 100]) } else { cx.rng.randrange_to(100000) };
        cx.st.write32(players + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total);
    }
    if matches!(tie, Tie::Total | Tie::Owner) {
        let total = cx.rng.choice(&[0, 5]);
        for p in [owners[0], owners[1]] {
            cx.st.write32(players + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total);
        }
    }
    extras(cx, &m)?;
    // The city nearest an airfield's tile, whose stub gives none or this one: find_nearest_city gives a city of the list.
    let nearest = cx.rng.choice(&cities);
    cx.st.write32(NEAREST_CITY, nearest);
    cx.ctx.claim_vtable = Some(vtable);
    let places = (0..count).map(|k| spots[k as usize % spots.len()]).collect();
    cx.ctx.set(Claim { cities, owners: known, places, picked: 0, y: None });
    Ok(cx.places["map"])
}

/// A list by id of `objects` (none now and then a slot), its last mostly theirs.
fn id_slots(cx: &mut Cx, name: &str, objects: &[i64]) -> R<()> {
    let items: Vec<i64> = objects.iter().map(|o| if cx.rng.random() < 0.05 { 0 } else { o + 0x1C }).collect();
    let at = place(cx, &le_words(items.iter().flat_map(|i| [-1, *i])))?;
    let list = cx.places[name];
    cx.st.write32(list + LIST_SLOTS, at);
    let n = objects.len() as i64;
    let last = if cx.rng.random() < 0.95 { n - 1 } else { cx.rng.randrange(-1, n) };
    cx.st.write32(list + LIST_LAST, last);
    Ok(())
}

/// What a tile's change of hands and the borders' recomputation read beyond the claims (the module's doc).
fn extras(cx: &mut Cx, m: &WorldMap) -> R<()> {
    let (w, h) = (m.width, m.height);
    for t in m.pool.iter().chain([&m.dummy]) {
        let bits: i64 = [CAMP, HUT, AIRFIELD, RADAR, OUTPOST].into_iter().filter(|_| cx.rng.random() < 0.25).sum();
        let v = cx.rng.getrandbits(32) & !(CAMP | HUT | AIRFIELD | RADAR | OUTPOST) | bits;
        cx.st.write32(t + TILE_OVERLAYS, v);
        let v = if cx.rng.random() < 0.4 { -1 } else { cx.rng.randrange_to(BUILDINGS) };
        cx.st.write_le(t + TILE_BUILDING, v, 2);
        let v = cx.rng.getrandbits(8);
        cx.st.write(t + TILE_VICTORY_LOCATION, &[v as u8]);
        let v = if cx.rng.random() < 0.5 { M32 } else { cx.rng.randrange_to(GOODS) };
        cx.st.write32(t + TILE_RESOURCE, v);
    }
    // The buildings, each at a tile of the map, mostly of the world's players; the players' and the game's counts of each
    // kind are those of the lists, as the makers and the removals keep them: a colony, one or two of the others, as many
    // as the real games have.
    let mut owned: Vec<Vec<i64>> = Vec::with_capacity(LISTS.len());
    for name in LISTS {
        let mut objs = Vec::new();
        let mut owners = Vec::new();
        let many = if name == "colony_list" { 1 } else { cx.rng.randrange(1, BUILDINGS + 1) };
        for bid in 0..many {
            let mut data = Sparse::new(BUILDING_SIZE as usize);
            let (x, y) = (cx.rng.randrange_to(w), cx.rng.randrange_to(h));
            let owner = if cx.rng.random() < 0.9 { cx.rng.randrange_to(PLAYERS) } else { cx.rng.randrange_to(32) };
            data.pack_into("<iHHHHB", BUILDING_ID as usize, &[bid, (x - (x + y) % 2) & 0xFFFF, 0, y, 0, owner]);
            objs.push(place_sparse(cx, &data)?);
            owners.push(owner);
        }
        id_slots(cx, name, &objs)?;
        owned.push(owners);
    }
    let players = cx.places["players"];
    let game = cx.places["game"];
    for ((_, player_off, game_off), owners) in BUILDING_COUNTS.into_iter().zip(&owned) {
        for p in 0..32 {
            cx.st.write32(players + PLAYER_SIZE * p + player_off, owners.iter().filter(|o| **o == p).count() as i64);
        }
        cx.st.write32(game + game_off, owners.len() as i64);
    }
    // The units, some of an air type, mostly on the tiles of buildings.
    let mut types = Sparse::new((TYPE_SIZE * TYPES) as usize);
    for k in 0..TYPES {
        types.put_u32((TYPE_SIZE * k + TYPE_CLASS) as usize, [0, 1, 2, 2][k as usize]);
        // Its AI strategies, which a despawn takes from its owner's counts: offence or defence.
        types.put_u32((TYPE_SIZE * k + TYPE_STRATEGIES) as usize, [1, 2, 1, 2][k as usize]);
    }
    let at = place_sparse(cx, &types)?;
    uq::scenario_array(cx, "unit_types", at, TYPES);
    let mut units = Vec::new();
    for uid in 0..cx.rng.randrange(1, UNITS + 1) {
        let mut data = Sparse::new(UNIT_SIZE as usize);
        let (x, y) = (cx.rng.randrange_to(w), cx.rng.randrange_to(h));
        data.put_u32(UNIT_ID as usize, uid);
        data.put_u32(UNIT_X as usize, x - (x + y) % 2);
        data.put_u32(UNIT_Y as usize, y);
        data.put_u32(UNIT_OWNER as usize, cx.rng.randrange_to(PLAYERS));
        data.put_u32(UNIT_TYPE as usize, cx.rng.randrange_to(TYPES));
        // In no army or transport, which a tile's holder asks of each unit on it (holder_at, army_type).
        data.put_u32(uq::UNIT_CONTAINER as usize, M32);
        units.push(place_sparse(cx, &data)?);
    }
    id_slots(cx, "unit_list", &units)?;
    // The tiles' stacks, each a chain of the tile list's slots of its units, as the game keeps them, which a tile's
    // holder walks (holder_at: a goody hut's barbarians ask it of the tiles around).
    if let Some(&tile_units) = cx.places.get("tile_units") {
        let mut entries: Vec<(i64, i64)> = Vec::new();
        for t in m.pool.iter().chain([&m.dummy]) {
            let on: Vec<i64> = (0..units.len() as i64)
                .filter(|k| {
                    let u = units[*k as usize];
                    uq::tile_of(m, read32(cx.st, u + UNIT_X), read32(cx.st, u + UNIT_Y)) == *t
                })
                .collect();
            let mut head = -1;
            for k in on.iter().rev() {
                entries.push((head, *k));
                head = entries.len() as i64 - 1;
            }
            cx.st.write32(t + uq::TILE_UNIT, head);
        }
        let count = entries.len() as i64;
        let mut bytes = civ3_gen_units::slots(entries);
        bytes.extend_from_slice(&uq::spare_slots(count));
        let at = place(cx, &bytes)?;
        cx.st.write32(tile_units + uq::LIST_SLOTS, at);
        cx.st.write32(tile_units + uq::LIST_LAST, count - 1);
        cx.st.write32(tile_units + uq::NO_UNIT, M32);
        uq::list_room(cx.st, tile_units, count.max(1));
    }
    // The rules: the worker jobs, the resources and the techs. The jobs are the real scenarios' records (their turns and
    // names), of the world's techs and resources: a few or none.
    let real = real_biq::records(cx.rng, "TFRM", JOBS as usize).unwrap_or_else(|| vec![vec![0; JOB_SIZE as usize]; JOBS as usize]);
    let mut jobs = Sparse::new((JOB_SIZE * JOBS) as usize);
    for (k, record) in real.iter().enumerate() {
        let at = JOB_SIZE as usize * k;
        jobs.put(at, record);
        let tech = if cx.rng.random() < 0.2 { cx.rng.choice(&[-1, TECHS]) } else { cx.rng.randrange_to(TECHS) };
        let mut good = || if cx.rng.random() < 0.7 { -1 } else { cx.rng.randrange_to(GOODS) };
        let (a, b) = (good(), good());
        jobs.put(at + JOB_TECH as usize, &le_words([tech, a, b]));
    }
    let at = place_sparse(cx, &jobs)?;
    uq::scenario_array(cx, "worker_jobs", at, JOBS);
    let mut goods = Sparse::new((GOOD_SIZE * GOODS) as usize);
    for k in 0..GOODS {
        let v = if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(TECHS) };
        goods.put_u32((GOOD_SIZE * k + GOOD_TECH) as usize, v);
    }
    let at = place_sparse(cx, &goods)?;
    cx.st.write32(cx.places["scenario_goods"], at);
    // Their count, of which the tiles' resources are (the tiles above).
    if let Some(&count) = cx.places.get("scenario_good_count") {
        cx.st.write32(count, GOODS);
    }
    cx.st.write32(cx.places["scenario_tech_count"], TECHS);
    // Who knows each tech: a few of the players, as a game's of up to 10 civilizations has them.
    let known: Vec<i64> = (0..TECHS).map(|_| (1..11).filter(|_| cx.rng.random() < 0.3).map(|p| 1i64 << p).sum::<i64>()).collect();
    let at = place(cx, &le_words(known))?;
    cx.st.write32(game + GAME_KNOWN, at);
    // The players: their ids, wars (both ways, none with itself), the game's players and the main screen's.
    let wars = invariants::wars(cx.rng, 1. / 3., invariants::PLAYERS);
    for p in 0..32 {
        let base = players + PLAYER_SIZE * p;
        cx.st.write32(base + PLAYER_ID, p);
        cx.st.write(base + PLAYER_AT_WAR, &wars[p as usize]);
        let v = tiles_discovered(cx.rng, m);
        cx.st.write32(base + PLAYER_TILES_DISCOVERED, v);
        // Its units by AI strategy (player.h's units_by_strategy), few, which a despawn of a
        // trespasser lowers.
        let by: Vec<u8> = (0..32).flat_map(|_| (cx.rng.choice(&[0, 0, 0, 1, 2, 5]) as i16).to_le_bytes()).collect();
        cx.st.write(base + PLAYER_UNITS_BY_STRATEGY, &by);
    }
    let v = if cx.rng.random() < 0.8 { cx.rng.getrandbits(32) } else { M32 };
    cx.st.write32(game + GAME_PLAYER_BITS, v);
    let v = cx.rng.choice(&[0, 1, 2, 31]);
    cx.st.write32(cx.places["screen_player"], v);
    nearest_distance(cx);
    Ok(())
}

/// A player's count of the tiles it has discovered (player.h), which a tile it comes to see adds to: up to the map's, now
/// and then one short of a count at which the game's advisor speaks.
pub fn tiles_discovered(rng: &mut Random, m: &WorldMap) -> i64 {
    if rng.random() < 0.3 {
        rng.choice(&[34, 54, 74])
    } else {
        rng.randrange_to(m.tiles.len() as i64 + 1)
    }
}

/// The distance and steps to the nearest city that find_nearest_city leaves, which its stub keeps where it gives a city: a
/// few tiles.
pub fn nearest_distance(cx: &mut Cx) {
    for name in ["nearest_city_steps", "nearest_city_distance"] {
        if let Some(&at) = cx.places.get(name) {
            let v = cx.rng.choice(&[1, 1, 2, 4, 9]);
            cx.st.write32(at, v);
        }
    }
}

/// The bounce's player and its world (the module's doc).
pub fn bounce_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    uq::make_world(cx, None)?;
    let q = cx.ctx.get::<Query>().expect("the world just made").clone();
    let m = map_of(cx, "bounce-player");
    let owner = q.owner & 31;
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6., 1., 1., 1.]),
    };
    // Another civilization: the deal's other side, never the barbarians nor the player itself.
    let mut near: Vec<i64> = (1..4).filter(|p| *p != owner).collect();
    if near.is_empty() {
        near.push(1);
    }
    let far: Vec<i64> = (1..32).filter(|p| *p != owner).collect();
    let (a, b) = (cx.rng.choice(&near), cx.rng.choice(&far));
    let other = [a, near[0], near[near.len() - 1], b][e];
    for t in m.pool.iter().chain([&m.dummy]) {
        let v = cx.rng.choice(&[0, 0, owner, other, other]);
        cx.st.write(t + TILE_TERRITORY, &[v as u8]);
    }
    if (0..m.width).contains(&q.x) && (0..m.height).contains(&q.y) {
        cx.st.write(m.tiles[((m.width >> 1) * q.y + (q.x >> 1)) as usize] + TILE_TERRITORY, &[other as u8]);
    }
    cx.ctx.set(Bounce(other));
    // The city that find_nearest_city's stub gives: one of the world's list (unit_queries::wonders).
    let slots = read32(cx.st, cx.places["city_list"] + LIST_SLOTS);
    let at = slots + 8 * cx.rng.randrange_to(uq::CITIES) + 4;
    let v = read32(cx.st, at) - CITY_ITEM;
    cx.st.write32(NEAREST_CITY, v);
    nearest_distance(cx);
    Ok(cx.places["players"] + PLAYER_SIZE * owner)
}

/// A value of one of the kinds, with the edge'th case in edge states.
pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let base = k.base;
    let v = match base {
        "claim-map" => make_world(cx, edge)?,
        "bounce-player" => bounce_world(cx, edge)?,
        "bounce-other" => {
            let bounce = cx.ctx.get::<Bounce>().expect("a bounce-other argument needs a bounce-player before it").0;
            // A civilization, never the barbarians: the other side of a deal (the diplomacy's cases 0x4b and 0x47) or of a
            // network game's message.
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[8., 1., 1.]),
            };
            let owner = cx.ctx.get::<Query>().expect("a bounce-player's world").owner & 31;
            let mut near: Vec<i64> = (1..4).filter(|p| *p != owner).collect();
            if near.is_empty() {
                near.push(1);
            }
            let far: Vec<i64> = (1..32).filter(|p| *p != owner).collect();
            let (a, b) = (cx.rng.choice(&near), cx.rng.choice(&far));
            [bounce, a, b][e]
        }
        _ => claim_value(cx, base, edge),
    };
    Ok(Val::Int(v))
}

fn claim_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> i64 {
    let m = cx.ctx.world_map.as_ref().expect("a claim-map's map");
    let (w, h, flags, tiles) = (m.width, m.height, m.flags, m.tiles.len() as i64);
    let q = cx.ctx.get_mut::<Claim>().unwrap_or_else(|| panic!("a {base} argument needs a claim-map before it"));
    match base {
        "claim-city" => {
            let k = q.picked;
            q.picked += 1;
            if k < 2 && (edge.is_some() || cx.rng.random() < 0.8) {
                return q.cities[k];
            }
            cx.rng.choice(&q.cities)
        }
        "claim-x" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[8., 6., 4., 1., 1., 1.]),
            };
            let (cx_, cy) = cx.rng.choice(&q.places);
            // The game's callers pass the places of tiles (a tile index's, or a neighbour's that they wrapped and checked):
            // on the map, x + y even.
            let near_x = cx_ + cx.rng.randrange(-2, 3);
            let near_y = (cy + cx.rng.randrange(-2, 3)).max(0).min(h - 1);
            let near_x = if flags & 1 != 0 { near_x.rem_euclid(w) } else { near_x.max(0).min(w - 1) };
            let ry = cx.rng.randrange_to(h);
            let rx = cx.rng.randrange_to(w);
            let corner = cx.rng.choice(&[(w - 1, 0), (0, h - 1), (1, h - 1)]);
            let (mut x, y) = [(cx_, cy), (near_x, near_y), (rx, ry), (0, 0), (w - 1, h - 1), corner][e];
            if (x + y) % 2 != 0 {
                x = if x > 0 { x - 1 } else { x + 1 };
            }
            q.y = Some(y);
            x & M32
        }
        "claim-y" => match q.y.take() {
            Some(y) => y & M32,
            None => cx.rng.randrange_to(h) & M32,
        },
        "claim-tile-index" => {
            // An index of the map's tiles: its lookup checks none, and the game gives it only those (a tile's place's, or one
            // of its loops').
            let n = tiles;
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 10.]),
            };
            let any = cx.rng.randrange_to(n);
            [0, n - 1, any][e]
        }
        "claim-neighbor" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[12., 2., 2., 2., 2.]),
            };
            [0, 1, 3, 5, 7][e]
        }
        // claim-owner
        _ => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[2., 6., 1., 1.]),
            };
            let (a, b, c) = (cx.rng.choice(&q.owners), cx.rng.randrange_to(32), cx.rng.choice(&q.owners));
            [0, a, b, c][e]
        }
    }
}

pub fn module() -> Module {
    let plain = |base, edges| KindDecl::new(base, edges);
    Module {
        name: "territory",
        kinds: vec![
            // Wide: with what a goody hut that a tile's new owner takes reads (gen-units' finds), its world outgrows
            // the data region.
            plain("claim-map", TIES.len() as i64).wide(),
            plain("claim-city", 3),
            plain("claim-x", PLACE_EDGES),
            plain("claim-y", 2),
            plain("claim-tile-index", TILE_INDEX_EDGES),
            plain("claim-neighbor", NEIGHBOR_EDGES),
            plain("claim-owner", OWNER_EDGES),
            // Wide: with the scenario's governments, which a trespasser's move reads (unit_move.cpp's police), its
            // world outgrows the data region.
            plain("bounce-player", 4).guests(&[("thiscall1", None)]).wide(),
            plain("bounce-other", 3),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        copies: vec![CopyRule { slot: "territory", names: COPIED, bases: COPYING }],
        // Before the map global's words last go to its value (make_args' map_words, after file_browser).
        hooks: vec![Hook { slot: "file_browser", when: |_, _| true, run: borders_world }],
        ..Module::default()
    }
}
