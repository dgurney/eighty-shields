//! What every state of the overrides suite must keep of the game's own
//! invariants, checked as each state is made (make_args): a state that breaks
//! one is one that no game makes, which the original runs into the ground or
//! past what the test meant to check (the tester's README, "Reachable
//! states"). A violation is an error in the generator that made it, raised
//! with the invariant's name and what it broke, rather than a trapped or wild
//! state found later in the driver.
//!
//! The checks read the state's own writes. A byte the state does not write is
//! the driver's fill, which a check takes as unknown: it holds only what the
//! generators set. They read the game's objects at the named globals (the
//! scenario, the game, the players, the map and the lists by id) and what those
//! point to, and the objects that a world places elsewhere for the code under
//! test to read as a player, a unit, a city or a tile, which it names
//! (`register`). Invariants of one world's objects that only that world knows
//! for what they are stay with it (a unit's army chain ends:
//! unit_queries::make_world); these hold for every state.
//!
//! The layouts are the typed views' (civ3/include/civ3/game/).

use std::collections::HashMap;
use std::fmt::Arguments;

use civ3_gen::harness::{
    GenError, GenResult, ABS, ABS_SIZE, BIG, BIG_SIZE, CODE_BASE, DATA, DATA_SIZE, DEEP_STACK, DEEP_STACK_SIZE, JGL, JGL_SIZE, OUT,
    OUT_SIZE, STACK, STACK_SIZE,
};
use civ3_gen::random::Random;
use civ3_gen::state::{State, M32};

use crate::memory::Memory;

// game.h's Game.
pub const GAME_DIFFICULTY: i64 = 0x2C;
pub const GAME_HUMAN_PLAYERS: i64 = 0x64;
pub const GAME_PLAYER_BITS: i64 = 0x68;
// player.h's Player.
pub const PLAYER_SIZE: i64 = 0x20E4;
pub const PLAYER_ID: i64 = 0x1C;
pub const PLAYER_RACE: i64 = 0x20;
pub const PLAYER_CAPITAL: i64 = 0x2C;
pub const PLAYER_DIFFICULTY: i64 = 0x30;
pub const PLAYER_GOLD_KEY: i64 = 0x44;
pub const PLAYER_GOVERNMENT: i64 = 0xA0;
pub const PLAYER_RESEARCH: i64 = 0xFC;
pub const PLAYER_CITY_COUNT: i64 = 0x194;
pub const PLAYER_AT_WAR: i64 = 0xD30;
pub const PLAYER_CONTACT: i64 = 0xEB0;
pub const PLAYER_TREATIES: i64 = 0xF30;
// Contact bit 1, which player_make_contact sets both ways and nothing clears
// one way; the treaties' bits, which a deal's items set and its end clears on
// both sides (bit 4 only a save brings, of a game that kept the others both
// ways too).
pub const CONTACT: i64 = 1;
pub const TREATY_BITS: i64 = 0x7;
pub const PLAYERS: usize = 32;

/// scenario.h's Scenario: each section's name, count, its array and its
/// records' size (biq/*.h), the array the count's records or null.
pub const SECTIONS: [(&str, i64, i64, i64); 20] = [
    ("BLDG", 0x878, 0xBA4, 0x110), ("CITY", 0x87C, 0xBAC, 0x48), ("CTZN", 0x880, 0xBA8, 0x80),
    ("CLNY", 0x884, 0xBB0, 0x14), ("CULT", 0x888, 0xBB4, 0x5C), ("DIFF", 0x88C, 0xBB8, 0x7C),
    ("ERAS", 0x890, 0xBBC, 0x10C), ("ESPN", 0x894, 0xBC0, 0xEC), ("EXPR", 0x898, 0xBC4, 0x2C),
    ("GOOD", 0x89C, 0x3CCC, 0x5C), ("GOVT", 0x8A0, 0x3CD0, 0x1E8), ("LEAD", 0x8A4, 0x3CD4, 0x6C),
    ("PRTO", 0x8A8, 0x3CD8, 0x138), ("RACE", 0x8AC, 0x3CC8, 0x974), ("SLOC", 0x8B0, 0x3E14, 0x10),
    ("TECH", 0x8B4, 0x3E18, 0x74), ("TFRM", 0x8B8, 0x3E1C, 0x74), ("TERR", 0x8BC, 0x3E20, 0xF0),
    ("UNIT", 0x8C0, 0x3E24, 0x7C), ("WSIZ", 0x8C4, 0x3E28, 0x54),
];
const DIFF: usize = 5;
const GOOD: usize = 9;
const GOVT: usize = 10;
const PRTO: usize = 12;
const RACE: usize = 13;
const TECH: usize = 15;

// map.h's Map (the scenario's from 0x3e64, the global `map`) and Tile.
pub const MAP_TILE_COUNT: i64 = 0x40;
pub const MAP_TILES: i64 = 0x148;
pub const TILE_TERRITORY: i64 = 0x05;
pub const TILE_RESOURCE: i64 = 0x08;

// id_list.h's IdList, and the objects' fields: the list's slots hold their
// list-item base; an object's id is its slot (unit.h, city.h).
pub const LIST_SLOTS: i64 = 0x04;
pub const LIST_FREE_HEAD: i64 = 0x08;
pub const LIST_FREE_COUNT: i64 = 0x0C;
pub const LIST_LAST: i64 = 0x10;
pub const LIST_CAPACITY: i64 = 0x14;
pub const ITEM_BASE: i64 = 0x1C;
pub const OBJECT_ID: i64 = 0x20;
pub const UNIT_OWNER: i64 = 0x34;
pub const UNIT_RACE: i64 = 0x38;
pub const UNIT_TYPE: i64 = 0x40;
pub const CITY_OWNER: i64 = 0x28;

// The regions whose bytes only placements and writes give: a pointer into one
// that neither gave points to the driver's fill. The images (ABS, JGL), the code, the
// output region and the stacks hold what the game and the tester put there; any
// other address is mapped by none.
const PLACED_REGIONS: [(i64, i64); 2] = [(DATA, DATA + DATA_SIZE), (BIG, BIG + BIG_SIZE)];
const KNOWN_REGIONS: [(i64, i64); 6] = [
    (ABS, ABS + ABS_SIZE),
    (JGL, JGL + JGL_SIZE),
    (CODE_BASE, CODE_BASE + 0x1000000),
    (OUT, OUT + OUT_SIZE),
    (STACK, STACK + STACK_SIZE),
    (DEEP_STACK, DEEP_STACK + DEEP_STACK_SIZE),
];

/// The named globals the checks read, resolved once for a test. `any`: whether the test
/// has any; the checks do nothing for a test with no globals.
#[derive(Clone, Copy, Debug, Default)]
pub struct Places {
    pub any: bool,
    pub scenario: Option<i64>,
    pub game: Option<i64>,
    pub players: Option<i64>,
    pub players_gold_key: Option<i64>,
    pub map: Option<i64>,
    pub unit_list: Option<i64>,
    pub city_list: Option<i64>,
}

impl Places {
    pub fn new(places: &HashMap<String, i64>) -> Places {
        let at = |name: &str| places.get(name).copied();
        Places {
            any: !places.is_empty(),
            scenario: at("scenario"),
            game: at("game"),
            players: at("players"),
            players_gold_key: at("players_gold_key"),
            map: at("map"),
            unit_list: at("unit_list"),
            city_list: at("city_list"),
        }
    }
}

fn invalid(invariant: &str, what: Arguments) -> GenError {
    GenError::Invalid(format!("{invariant}: {what}"))
}

/// Buffers `settle_cities` and `cities` keep from state to state.
#[derive(Default)]
pub(crate) struct Scratch {
    objects: Vec<i64>,
    owners: Vec<(i64, i16)>,
    listed: Vec<i64>,
    cities: Vec<i64>,
}

struct World<'a> {
    st: &'a State,
    mem: &'a mut Memory,
    places: &'a Places,
    counts: [Option<i64>; SECTIONS.len()],
    bits: Option<i64>,
}

impl World<'_> {
    #[inline]
    fn read32(&self, a: i64) -> Option<i64> {
        self.mem.all.word(self.st, a, 4).map(|v| v as i64)
    }

    #[inline]
    fn s32(&self, a: i64) -> Option<i64> {
        self.mem.all.word(self.st, a, 4).map(|v| v as i32 as i64)
    }

    #[inline]
    fn u16(&self, a: i64) -> Option<i64> {
        self.mem.all.word(self.st, a, 2).map(|v| v as i64)
    }

    #[inline]
    fn u8(&self, a: i64) -> Option<i64> {
        self.mem.all.word(self.st, a, 1).map(|v| v as i64)
    }

    // Whether the n bytes at a hold some of an object the state placed or
    // wrote, or lie outside the regions that only those give. A record of
    // which the code reads some fields can be those fields alone, at places
    // of their own (unit_queries::place_strided).
    fn placed(&mut self, a: i64, n: i64) -> bool {
        if !PLACED_REGIONS.iter().any(|(lo, hi)| *lo <= a && a < *hi) {
            return KNOWN_REGIONS.iter().any(|(lo, hi)| *lo <= a && a < *hi);
        }
        self.mem.in_a_placement(a, n) || self.mem.all.byte_written(a)
    }

    // The pointer `p`, to `n` records `stride` bytes apart (one object for 1):
    // each record has bytes in what the state placed.
    fn pointer(&mut self, invariant: &str, what: Arguments, p: i64, n: i64, stride: i64) -> GenResult {
        for k in 0..n {
            let at = (p + k * stride) & M32;
            if !self.placed(at, stride.max(1)) {
                return Err(if n > 1 {
                    invalid(invariant, format_args!("{what} ({p:#x}) points to its record {k} at {at:#x}"))
                } else {
                    invalid(invariant, format_args!("{what} ({p:#x}) points to nothing the state placed"))
                });
            }
        }
        Ok(())
    }

    /// The players in the game as bits, all of them where the state leaves
    /// its bits to the fill.
    #[inline]
    fn in_game(&self, k: usize) -> bool {
        self.bits.is_none_or(|bits| bits >> k & 1 != 0)
    }

    // `v`, the field, indexes one of `section`'s records, or is -1 with `none`,
    // or the count with `past`.
    #[inline]
    fn index(&self, invariant: &str, what: Arguments, v: Option<i64>, section: usize, none: bool, past: bool) -> GenResult {
        let (Some(v), Some(n)) = (v, self.counts[section]) else { return Ok(()) };
        if none && v == -1 || past && v == n || (0..n).contains(&v) {
            return Ok(());
        }
        let name = SECTIONS[section].0;
        Err(invalid(invariant, format_args!("{what} is {v}, not one of the {n} {name} records")))
    }
}

// A section's count is never negative (RACE's at most 32), and its array is
// null or holds the count's records.
fn scenario_sections(w: &mut World, scenario: i64) -> GenResult {
    for (k, (name, _, array, size)) in SECTIONS.iter().enumerate() {
        let Some(n) = w.counts[k] else { continue };
        let most = if k == RACE { PLAYERS as i64 } else { 0x7FFFFFFF };
        if !(0..=most).contains(&n) {
            return Err(invalid("section-count", format_args!("the scenario's {name} count is {n}")));
        }
        if let Some(p) = w.read32(scenario + array).filter(|p| *p != 0) {
            w.pointer("section-array", format_args!("the scenario's {name} array of {n}"), p, n, *size)?;
        }
    }
    Ok(())
}

// A player in the game has its index as its id, by which the code tests its
// bit, and a player played by a person is in the game. Its civilization,
// government and difficulty are records' indices, its research a tech's, the
// future techs' (the tech count) or none.
fn players(w: &mut World, base: i64) -> GenResult {
    if let Some(bits) = w.bits {
        for k in 0..PLAYERS as i64 {
            if bits >> k & 1 != 0 && w.read32(base + PLAYER_SIZE * k + PLAYER_ID).is_some_and(|id| id != k) {
                return Err(invalid("player-id", format_args!("player {k} is in the game, but its id is not {k}")));
            }
        }
    }
    if let Some(game) = w.places.game {
        if let (Some(humans), Some(bits)) = (w.read32(game + GAME_HUMAN_PLAYERS), w.bits) {
            if humans & !bits != 0 {
                let other = humans & !bits;
                return Err(invalid(
                    "people-in-game",
                    format_args!("players {other:#x} are played by people, but not in the game ({bits:#x})"),
                ));
            }
        }
    }
    if w.bits.is_none() {
        return Ok(());
    }
    for k in 0..PLAYERS {
        if w.in_game(k) {
            player_record(w, base + PLAYER_SIZE * k as i64, format_args!("player {k}"))?;
        }
    }
    Ok(())
}

fn player_record(w: &World, a: i64, who: Arguments) -> GenResult {
    if let Some(pid) = w.s32(a + PLAYER_ID) {
        if !(0..PLAYERS as i64).contains(&pid) {
            return Err(invalid("player-id", format_args!("{who}'s id is {pid}")));
        }
    }
    // A race of -1 is none (player.h).
    w.index("player-race", format_args!("{who}'s civilization"), w.s32(a + PLAYER_RACE), RACE, true, false)?;
    w.index("player-government", format_args!("{who}'s government"), w.s32(a + PLAYER_GOVERNMENT), GOVT, false, false)?;
    w.index("player-difficulty", format_args!("{who}'s difficulty"), w.s32(a + PLAYER_DIFFICULTY), DIFF, false, false)?;
    // A research of the tech count is the future techs' (score::turn_score,
    // the AI's production compares it with the count).
    w.index("player-research", format_args!("{who}'s research"), w.s32(a + PLAYER_RESEARCH), TECH, true, true)
}

// No player is at war with itself, and wars, contact and treaties are the same
// both ways.
fn relations(w: &World, base: i64) -> GenResult {
    // Read each row in address order once. Alternating between both players
    // and all three arrays otherwise searches the entire write index per field.
    let rows: [Relations; PLAYERS] = std::array::from_fn(|p| Relations::read(w, base, p));
    for p in 0..PLAYERS {
        if !w.in_game(p) {
            continue;
        }
        if rows[p].war[p].is_some_and(|v| v != 0) {
            return Err(invalid("war-with-itself", format_args!("player {p} is at war with itself")));
        }
        if let Some(t) = rows[p].treaties[p] {
            if t & TREATY_BITS != 0 {
                return Err(invalid("treaty-with-itself", format_args!("player {p} has treaties {t:#x} with itself")));
            }
        }
        for q in p + 1..PLAYERS {
            if !w.in_game(q) {
                continue;
            }
            let (a, b) = (rows[p].war[q], rows[q].war[p]);
            if let (Some(a), Some(b)) = (a, b) {
                if (a != 0) != (b != 0) {
                    return Err(invalid("war-mutual", format_args!("player {p}'s war with {q} is {a}, {q}'s with {p} {b}")));
                }
            }
            let (a, b) = (rows[p].contact[q], rows[q].contact[p]);
            if let (Some(a), Some(b)) = (a, b) {
                if (a ^ b) & CONTACT != 0 {
                    return Err(invalid(
                        "contact-mutual",
                        format_args!("player {p}'s contact with {q} is {a:#x}, {q}'s with {p} {b:#x}"),
                    ));
                }
            }
            let (a, b) = (rows[p].treaties[q], rows[q].treaties[p]);
            if let (Some(a), Some(b)) = (a, b) {
                if (a ^ b) & TREATY_BITS != 0 {
                    return Err(invalid(
                        "treaty-mutual",
                        format_args!("player {p}'s treaties with {q} are {a:#x}, {q}'s with {p} {b:#x}"),
                    ));
                }
            }
        }
    }
    Ok(())
}

struct Relations {
    war: [Option<i64>; PLAYERS],
    contact: [Option<i64>; PLAYERS],
    treaties: [Option<i64>; PLAYERS],
}

impl Relations {
    fn read(w: &World, base: i64, p: usize) -> Self {
        let row = base + PLAYER_SIZE * p as i64;
        let active = |q| w.in_game(p) && w.in_game(q);
        Self {
            war: std::array::from_fn(|q| active(q).then(|| w.u8(row + PLAYER_AT_WAR + q as i64)).flatten()),
            contact: std::array::from_fn(|q| (active(q) && p != q).then(|| w.read32(row + PLAYER_CONTACT + 4 * q as i64)).flatten()),
            treaties: std::array::from_fn(|q| active(q).then(|| w.read32(row + PLAYER_TREATIES + 4 * q as i64)).flatten()),
        }
    }
}

// A player's treasury (the sum of its two words, at the players' or at their
// named globals) is never negative. overrides.toml makes the two places one (players
// is 0x00a52e98, players_gold_key 0x00a52edc), which is checked once.
fn treasuries(w: &World) -> GenResult {
    let a = w.places.players.map(|p| p + PLAYER_GOLD_KEY);
    let b = w.places.players_gold_key.filter(|g| Some(*g) != a);
    for first in [a, b].into_iter().flatten() {
        for k in 0..PLAYERS as i64 {
            let word = first + PLAYER_SIZE * k;
            if let (Some(key), Some(rest)) = (w.read32(word), w.read32(word + 4)) {
                if (key + rest) & 0x80000000 != 0 {
                    let sum = (key + rest) & M32;
                    return Err(invalid("treasury", format_args!("player {k}'s treasury is negative ({sum:#x})")));
                }
            }
        }
    }
    Ok(())
}

// The map's tiles are its tile count's, each placed, its resource a GOOD
// record's or none and its territory a player's.
fn the_map(w: &mut World, m: i64) -> GenResult {
    let (Some(n), Some(tiles)) = (w.u16(m + MAP_TILE_COUNT), w.read32(m + MAP_TILES).filter(|t| *t != 0)) else {
        return Ok(());
    };
    w.pointer("map-tiles", format_args!("the map's array of {n} tiles"), tiles, n, 4)?;
    for k in 0..n {
        let Some(t) = w.read32(tiles + 4 * k) else { continue };
        w.pointer("map-tile", format_args!("the map's tile {k}"), t, 1, 0)?;
        tile(w, t, format_args!("the map's tile {k}"))?;
    }
    Ok(())
}

fn tile(w: &World, t: i64, who: Arguments) -> GenResult {
    w.index("tile-resource", format_args!("{who}'s resource"), w.s32(t + TILE_RESOURCE), GOOD, true, false)?;
    if let Some(owner) = w.u8(t + TILE_TERRITORY) {
        if owner >= PLAYERS as i64 {
            return Err(invalid("tile-territory", format_args!("{who}'s territory is player {owner}")));
        }
    }
    Ok(())
}

// A list by id holds its slots up to `last`, each empty or the list-item base
// of a placed object whose id is its slot.
fn id_list(
    w: &mut World,
    name: &str,
    a: i64,
    each: &mut dyn FnMut(&mut World, i64, Arguments) -> GenResult,
) -> GenResult {
    let (slots, last, capacity) = (w.read32(a + LIST_SLOTS), w.s32(a + LIST_LAST), w.s32(a + LIST_CAPACITY));
    let Some(last) = last else { return Ok(()) };
    if last < -1 {
        return Err(invalid("list-last", format_args!("the {name}'s last slot is {last}")));
    }
    // Without slots, which the lookup tests first, the rest is unread.
    let Some(slots) = slots.filter(|s| *s != 0) else { return Ok(()) };
    if let Some(capacity) = capacity {
        if last >= capacity {
            return Err(invalid("list-last", format_args!("the {name}'s last slot {last} is past its capacity {capacity}")));
        }
    }
    let count = last + 1;
    w.pointer("list-slots", format_args!("the {name}'s {count} slots"), slots, count, 8)?;
    for k in 0..count {
        let Some(item) = w.read32(slots + 8 * k + 4).filter(|i| *i != 0) else { continue };
        // A slot that holds the base's address alone names an object at 0,
        // which no game has (the lookup takes it for none, but not every
        // caller of it checks).
        let obj = (item - ITEM_BASE) & M32;
        w.pointer("list-object", format_args!("the {name}'s slot {k}"), obj, 1, 0)?;
        if let Some(v) = w.s32(obj + OBJECT_ID) {
            if v != k {
                return Err(invalid("list-id", format_args!("the {name}'s object in slot {k} has the id {v}")));
            }
        }
        each(w, obj, format_args!("the {name}'s object {k}"))?;
    }
    Ok(())
}

fn unit_record(w: &World, u: i64, who: Arguments) -> GenResult {
    if let Some(owner) = w.s32(u + UNIT_OWNER) {
        if !(0..PLAYERS as i64).contains(&owner) {
            return Err(invalid("unit-owner", format_args!("{who}'s owner is {owner}")));
        }
    }
    w.index("unit-type", format_args!("{who}'s type"), w.s32(u + UNIT_TYPE), PRTO, false, false)?;
    w.index("unit-race", format_args!("{who}'s civilization"), w.s32(u + UNIT_RACE), RACE, false, false)
}

fn city_record(w: &World, c: i64, who: Arguments) -> GenResult {
    if let Some(owner) = w.u8(c + CITY_OWNER) {
        // The barbarians hold no city (no_barbarian_cities).
        if owner == 0 || owner >= PLAYERS as i64 {
            return Err(invalid("city-owner", format_args!("{who}'s owner is {owner}")));
        }
    }
    Ok(())
}

// The city list's cities, and the players' cities: a player has at least the
// cities the list holds of it and those a world names (`register`), and its
// capital is none or a city of its own in the list.
fn cities(w: &mut World, a: i64) -> GenResult {
    let mut owned = [0i64; PLAYERS];
    let mut listed = std::mem::take(&mut w.mem.scratch.listed);
    listed.clear();
    id_list(w, "city_list", a, &mut |w, c, who| {
        city_record(w, c, who)?;
        listed.push(c);
        if let Some(owner) = w.u8(c + CITY_OWNER) {
            owned[owner as usize] += 1;
        }
        Ok(())
    })?;
    listed.sort_unstable();
    let mut named = std::mem::take(&mut w.mem.scratch.cities);
    named.clear();
    named.extend(w.st.objects.iter().filter(|(kind, _)| *kind == "city").map(|(_, c)| *c));
    named.sort_unstable();
    named.dedup();
    for c in &named {
        if let Some(owner) = w.u8(c + CITY_OWNER) {
            if listed.binary_search(c).is_err() && owner < PLAYERS as i64 {
                owned[owner as usize] += 1;
            }
        }
    }
    w.mem.scratch.listed = listed;
    w.mem.scratch.cities = named;
    let Some(players) = w.places.players else { return Ok(()) };
    let (slots, last) = (w.read32(a + LIST_SLOTS), w.s32(a + LIST_LAST));
    for p in 0..PLAYERS {
        if !w.in_game(p) {
            continue;
        }
        let base = players + PLAYER_SIZE * p as i64;
        if let Some(n) = w.s32(base + PLAYER_CITY_COUNT) {
            let held = owned[p];
            if n < held {
                return Err(invalid(
                    "player-city-count",
                    format_args!("player {p} has {held} cities in the list, but a city count of {n}"),
                ));
            }
        }
        let Some(capital) = w.s32(base + PLAYER_CAPITAL).filter(|c| *c != -1) else { continue };
        let (Some(slots), Some(last)) = (slots.filter(|s| *s != 0), last) else { continue };
        let item = if (0..=last).contains(&capital) { w.read32(slots + 8 * capital + 4) } else { Some(0) };
        if item == Some(0) {
            return Err(invalid("player-capital", format_args!("player {p}'s capital is {capital}, no city of the list")));
        }
        if let Some(owner) = item.and_then(|i| w.u8((i - ITEM_BASE + CITY_OWNER) & M32)) {
            if owner != p as i64 {
                return Err(invalid("player-capital", format_args!("player {p}'s capital {capital} is player {owner}'s")));
            }
        }
    }
    Ok(())
}

/// Names the object at `a`, which a world placed for the code under test to
/// read as a `kind` of OBJECTS, for the checks.
pub fn register(st: &mut State, kind: &'static str, a: i64) {
    assert!(matches!(kind, "player" | "unit" | "city" | "tile"), "no checks for objects of kind {kind:?}");
    st.objects.push((kind, a));
}

/// A field by other player of `players` players as the game keeps one both
/// ways (`relations`): `draw()` for each pair, the same seen from either side,
/// `itself` toward itself. With `own`, only `bits` are the pair's, the other
/// bits `own()` for each side.
pub fn mutual(
    rng: &mut Random,
    draw: &mut dyn FnMut(&mut Random) -> i64,
    players: usize,
    itself: i64,
    mut own: Option<&mut dyn FnMut(&mut Random) -> i64>,
    bits: i64,
) -> Vec<Vec<i64>> {
    let mut m = vec![vec![itself; players]; players];
    for p in 0..players {
        for q in p + 1..players {
            let v = draw(rng);
            m[p][q] = v;
            m[q][p] = v;
            if let Some(own) = own.as_mut() {
                m[p][q] = own(rng) & !bits | v & bits;
                m[q][p] = own(rng) & !bits | v & bits;
            }
        }
    }
    m
}

/// The players' `at_war` rows: each pair at war both ways with a chance of
/// `share`, none with itself, and every player at
/// war with the barbarians (player 0), as reset_relations makes them
/// (civ3/game/player_start.cpp).
pub fn wars(rng: &mut Random, share: f64, players: usize) -> Vec<Vec<u8>> {
    let mut rows = mutual(rng, &mut |rng| (rng.random() < share) as i64, players, 0, None, 0);
    for p in 1..players {
        rows[p][0] = 1;
        rows[0][p] = 1;
    }
    rows.iter().map(|r| r.iter().map(|v| *v as u8).collect()).collect()
}

/// The players' `contact` dwords by other: contact (bit 1) both ways with a
/// chance of `share`, the other bits each side's
/// `own()`, none toward itself.
pub fn contacts(
    rng: &mut Random,
    own: &mut dyn FnMut(&mut Random) -> i64,
    share: f64,
    players: usize,
) -> Vec<Vec<i64>> {
    mutual(rng, &mut |rng| (rng.random() < share) as i64, players, 0, Some(own), CONTACT)
}

/// Writes player p's field by other `row` (of `size`-byte entries) in the
/// players' array at `players`, and each other player's toward p with the same
/// `bits` (`relations`), its other bits `own()`: for a world that sets up one
/// player's relations alone.
#[allow(clippy::too_many_arguments)]
pub fn row_both_ways(
    st: &mut State,
    players: i64,
    p: usize,
    field: i64,
    row: &[i64],
    own: &mut dyn FnMut() -> i64,
    bits: i64,
    size: usize,
) {
    for (q, v) in row.iter().enumerate() {
        if q == p {
            continue;
        }
        st.write_le(players + PLAYER_SIZE * p as i64 + field + (size * q) as i64, *v, size);
        let back = own() & !bits | v & bits;
        st.write_le(players + PLAYER_SIZE * q as i64 + field + (size * p) as i64, back, size);
    }
}

/// Writes the other players' entries toward the players `rows` of the by-other
/// field `m` (a `mutual` one) in the players' array at `players`: for a world
/// that writes those players' rows alone, as another world may have set the
/// others' before it. `rows` ascending.
pub fn toward(st: &mut State, players: i64, field: i64, m: &[Vec<i64>], rows: &[usize], size: usize) {
    for o in 0..m.len() {
        if rows.contains(&o) {
            continue;
        }
        for j in rows {
            st.write_le(players + PLAYER_SIZE * o as i64 + field + (size * j) as i64, m[o][*j], size);
        }
    }
}

/// Makes the state keep the invariants that its kinds write the parts of
/// apart, in whatever order they come: the players played by people, which a
/// world or an entry's globals choose, are among those in the game, which
/// another world sets up (a choice of all of them is of all in the game); and
/// the players' cities (settle_cities). Leaves `mem` holding the state's
/// writes, for `check` and `ranges::check` after it.
pub fn settle(st: &mut State, places: &Places, mem: &mut Memory) {
    mem.clear();
    if !places.any {
        return;
    }
    mem.sync(st);
    // Every player's id is its index, all 32 of them, those a state leaves
    // unwritten too: the start-up's loop at 0x004c914d sets them, and a saved
    // game's player record holds what it set.
    if let Some(players) = places.players {
        for k in 0..PLAYERS as i64 {
            let at = players + PLAYER_SIZE * k + PLAYER_ID;
            if mem.all.word(st, at, 4).is_none() {
                st.write_le(at, k, 4);
            }
        }
    }
    let Some(game) = places.game else {
        mem.sync(st);
        return;
    };
    mem.sync(st);
    let bits = written32(st, mem, game + GAME_PLAYER_BITS);
    let humans = written32(st, mem, game + GAME_HUMAN_PLAYERS);
    // People among the players in the game, never the barbarians (player 0).
    if let (Some(bits), Some(humans)) = (bits, humans) {
        if humans & !(bits & !1) != 0 {
            st.write_le(game + GAME_HUMAN_PLAYERS, humans & bits & !1, 4);
        }
    }
    // The city list's capacity at least its slots up to the last (id_list.h: its room grows before its last
    // does), and its free slots' chain empty, where a world laid out the slots without them: a founding's insert past
    // the last then grows the list, and its count of cities (last less the free count) is the game's.
    if let Some(list) = places.city_list {
        mem.sync(st);
        let slots = mem.all.word(st, list + LIST_SLOTS, 4).filter(|s| *s != 0);
        let last = mem.all.word(st, list + LIST_LAST, 4).map(|v| v as i32 as i64);
        let capacity = mem.all.word(st, list + LIST_CAPACITY, 4).map(|v| v as i32 as i64);
        if let (Some(_), Some(last)) = (slots, last) {
            if capacity.is_none_or(|n| n <= last) {
                st.write_le(list + LIST_CAPACITY, last + 1, 4);
            }
            if mem.all.word(st, list + LIST_FREE_HEAD, 4).is_none() && mem.all.word(st, list + LIST_FREE_COUNT, 4).is_none() {
                st.write_le(list + LIST_FREE_HEAD, -1, 4);
                st.write_le(list + LIST_FREE_COUNT, 0, 4);
            }
        }
    }
    if let Some(list) = places.city_list {
        mem.sync(st);
        let bits = written32(st, mem, game + GAME_PLAYER_BITS);
        no_barbarian_cities(st, list, bits, mem);
    }
    if let (Some(players), Some(list)) = (places.players, places.city_list) {
        mem.sync(st);
        settle_cities(st, players, list, mem);
    }
    mem.sync(st);
}

// `st.maybe_written32`: the latest write that holds all four bytes, not those
// bytes' latest writes. Mostly the same, which the segments tell without
// indexing the state's writes by page: the latest write over the first byte,
// if it holds the rest, is the latest that holds them all.
fn written32(st: &mut State, mem: &Memory, a: i64) -> Option<i64> {
    if !mem.all.byte_written(a) {
        return None;
    }
    mem.all.whole_write32(st, a).or_else(|| st.read_word32(a))
}

// No city is the barbarians' (player 0's): their captures are raids that leave
// the city its owner's (city_capture.cpp's capture, its p.id() == 0 branch),
// their units move by the barbarians' AI alone, which founds none (ai_units.cpp's
// ai_dispatch and ai_barbarian), and they take no huts (unit_finds.cpp's
// take_goody_hut). A city a world gave them, listed or named (`register`), is
// the first other player's in the game instead, or player 1's.
fn no_barbarian_cities(st: &mut State, a: i64, bits: Option<i64>, mem: &mut Memory) {
    let owner = (1..PLAYERS as i64).find(|p| bits.is_some_and(|b| b >> p & 1 != 0)).unwrap_or(1);
    let mut cities = Vec::new();
    let slots = mem.all.word(st, a + LIST_SLOTS, 4).map(|v| v as i64).filter(|s| *s != 0);
    let last = mem.all.word(st, a + LIST_LAST, 4).map(|v| v as i32 as i64);
    if let (Some(slots), Some(last)) = (slots, last) {
        for k in 0..(last + 1).min(0x10000) {
            if let Some(item) = mem.all.word(st, slots + 8 * k + 4, 4).map(|v| v as i64).filter(|i| *i != 0) {
                cities.push((item - ITEM_BASE) & M32);
            }
        }
    }
    cities.extend(st.objects.iter().filter(|(kind, _)| *kind == "city").map(|(_, c)| *c));
    for c in cities {
        if mem.all.word(st, c + CITY_OWNER, 1) == Some(0) {
            st.write(c + CITY_OWNER, &[owner as u8]);
        }
    }
}

// The players' cities (`cities`), which a world of cities lists and the worlds
// over it count and choose capitals among: a player's count is at least the
// cities the list holds of it, and a capital that is no city of its own in the
// list becomes its first one there, or none; a player of cities in the list
// without a capital, or whose capital the worlds left unset, has that first city
// as its capital. A count or a capital that keeps the invariant stays the world's.
fn settle_cities(st: &mut State, players: i64, a: i64, mem: &mut Memory) {
    const NO_OWNER: i16 = -1;
    let slots = mem.all.word(st, a + LIST_SLOTS, 4).map(|v| v as i64);
    let last = mem.all.word(st, a + LIST_LAST, 4).map(|v| v as i32 as i64);
    let whole = slots.is_some_and(|s| s != 0) && last.is_some();
    let mut owners = std::mem::take(&mut mem.scratch.owners);
    let mut objects = std::mem::take(&mut mem.scratch.objects);
    owners.clear();
    objects.clear();
    // Each player's cities in the list, and the first of them.
    let mut held = [0i64; PLAYERS];
    let mut first = [-1i64; PLAYERS];
    if whole {
        let slots = slots.expect("whole");
        for k in 0..(last.expect("whole") + 1).min(0x10000) {
            let item = mem.all.word(st, slots + 8 * k + 4, 4).map(|v| v as i64);
            if let Some(item) = item.filter(|i| *i != 0) {
                let owner = mem.all.word(st, (item - ITEM_BASE + CITY_OWNER) & M32, 1);
                owners.push((k, owner.map_or(NO_OWNER, |o| o as i16)));
                objects.push((item - ITEM_BASE) & M32);
                if let Some(o) = owner.map(|o| o as usize).filter(|o| *o < PLAYERS) {
                    if first[o] == -1 {
                        first[o] = k;
                    }
                    held[o] += 1;
                }
            }
        }
    }
    let has_named = st.objects.iter().any(|(kind, _)| *kind == "city");
    let mut named = [0i64; PLAYERS];
    if has_named {
        objects.sort_unstable();
        for (kind, c) in &st.objects {
            if *kind == "city" && objects.binary_search(c).is_err() {
                if let Some(o) = mem.all.word(st, c + CITY_OWNER, 1).map(|o| o as usize).filter(|o| *o < PLAYERS) {
                    named[o] += 1;
                }
            }
        }
    }
    for p in 0..PLAYERS {
        let base = players + PLAYER_SIZE * p as i64;
        // The barbarians, who hold none (no_barbarian_cities), count none and have no capital.
        if p == 0 {
            if mem.all.word(st, base + PLAYER_CITY_COUNT, 4).is_some_and(|v| v != 0) {
                st.write_le(base + PLAYER_CITY_COUNT, 0, 4);
            }
            if mem.all.word(st, base + PLAYER_CAPITAL, 4).is_some_and(|v| v != u32::MAX) {
                st.write_le(base + PLAYER_CAPITAL, -1, 4);
            }
            continue;
        }
        let n = mem.all.word(st, base + PLAYER_CITY_COUNT, 4).map(|v| v as i32 as i64);
        if let Some(n) = n {
            if n < held[p] + named[p] {
                st.write_le(base + PLAYER_CITY_COUNT, held[p] + named[p], 4);
            }
        }
        let capital = mem.all.word(st, base + PLAYER_CAPITAL, 4).map(|v| v as i32 as i64);
        // A player of cities in the list has a capital, whatever count the
        // world gave it: a player's first city becomes its capital, a found or
        // a capture alike (city_founding.cpp's set_up, city_capture.cpp's
        // capture: "the taker's first city"), and the game moves the palace
        // where a player loses its capital to its best city left (a unit's
        // spawn at its capital reads it whenever the player has cities).
        if whole && capital == Some(-1) && first[p] != -1 {
            st.write_le(base + PLAYER_CAPITAL, first[p], 4);
            continue;
        }
        // Nor does a player of cities in the list go without one where the world left its capital unset.
        if whole && capital.is_none() && first[p] != -1 {
            st.write_le(base + PLAYER_CAPITAL, first[p], 4);
            continue;
        }
        let Some(capital) = capital.filter(|c| whole && *c != -1) else { continue };
        if let Ok(at) = owners.binary_search_by_key(&capital, |o| o.0) {
            let owner = owners[at].1;
            if owner == p as i16 || owner == NO_OWNER {
                continue;
            }
        }
        st.write_le(base + PLAYER_CAPITAL, first[p], 4);
    }
    mem.scratch.owners = owners;
    mem.scratch.objects = objects;
}

/// Raises InvalidState (GenError::Invalid) for the first invariant the state
/// breaks, of its writes and its layout's placements (`placed`, Layout.used).
/// `mem` is as `settle` left it, or cleared for a state not settled.
pub fn check(st: &State, places: &Places, placed: &[(i64, i64)], mem: &mut Memory) -> GenResult {
    if !places.any {
        return Ok(());
    }
    mem.sync(st);
    mem.set_placed(placed);
    let mut counts = [None; SECTIONS.len()];
    if let Some(scenario) = places.scenario {
        for (k, (_, count, _, _)) in SECTIONS.iter().enumerate() {
            counts[k] = mem.all.word(st, scenario + count, 4).map(|v| v as i32 as i64);
        }
    }
    let bits = places.game.and_then(|g| mem.all.word(st, g + GAME_PLAYER_BITS, 4)).map(|v| v as i64);
    let mut w = World { st, mem, places, counts, bits };
    if let Some(scenario) = places.scenario {
        scenario_sections(&mut w, scenario)?;
    }
    if let Some(base) = places.players {
        players(&mut w, base)?;
        relations(&w, base)?;
    }
    treasuries(&w)?;
    if let Some(game) = places.game {
        let a = game + GAME_DIFFICULTY;
        w.index("game-difficulty", format_args!("the game's difficulty"), w.s32(a), DIFF, false, false)?;
    }
    if let Some(map) = places.map {
        the_map(&mut w, map)?;
    }
    if let Some(list) = places.unit_list {
        id_list(&mut w, "unit_list", list, &mut |w, u, who| unit_record(w, u, who))?;
    }
    if let Some(list) = places.city_list {
        cities(&mut w, list)?;
    }
    for (kind, a) in &st.objects {
        let a = *a;
        match *kind {
            "player" => player_record(&w, a, format_args!("the player at {a:#x}"))?,
            "unit" => unit_record(&w, a, format_args!("the unit at {a:#x}"))?,
            "city" => city_record(&w, a, format_args!("the city at {a:#x}"))?,
            "tile" => tile(&w, a, format_args!("the tile at {a:#x}"))?,
            other => panic!("no checks for objects of kind {other:?}"),
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn relation_rows_preserve_partial_overlapping_writes() {
        let mut rng = Random::from_int(361);
        let base = 0x21000000;
        let places = Places::new(&HashMap::new());
        for _ in 0..40 {
            let mut st = State::default();
            for _ in 0..500 {
                let p = rng.randrange_to(PLAYERS as i64);
                let field = rng.choice(&[PLAYER_AT_WAR, PLAYER_CONTACT, PLAYER_TREATIES]);
                let q = rng.randrange_to(PLAYERS as i64);
                let at = base + PLAYER_SIZE * p + field + q * if field == PLAYER_AT_WAR { 1 } else { 4 };
                let n = rng.randrange(1, 7) as usize;
                st.write(at, &rng.randbytes(n));
            }
            let mut mem = Memory::default();
            mem.sync(&st);
            let bits = Some(rng.getrandbits(32));
            let w = World { st: &st, mem: &mut mem, places: &places, counts: [None; SECTIONS.len()], bits };
            for p in 0..PLAYERS {
                let row = Relations::read(&w, base, p);
                for q in 0..PLAYERS {
                    let active = w.in_game(p) && w.in_game(q);
                    let at = base + PLAYER_SIZE * p as i64;
                    assert_eq!(row.war[q], active.then(|| w.u8(at + PLAYER_AT_WAR + q as i64)).flatten());
                    assert_eq!(row.contact[q], (active && p != q).then(|| w.read32(at + PLAYER_CONTACT + 4 * q as i64)).flatten());
                    assert_eq!(row.treaties[q], active.then(|| w.read32(at + PLAYER_TREATIES + 4 * q as i64)).flatten());
                }
            }
        }
    }
}
