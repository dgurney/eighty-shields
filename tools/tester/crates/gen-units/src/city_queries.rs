//! The cities' queries (civ3/game/city_queries.cpp). Core registers the
//! kinds among its combined ones, whose edge cases combine:
//!
//! - city-world: the address of a city of a world, which the kind writes to the named globals the
//!   queries read: the scenario's BLDG records (as many as a scenario's, CITY_WORLDS),
//!   with the flags, characteristics and wonders' flags the queries test, the techs that make them
//!   obsolete, their resources, governments and required buildings; its TECH count, GOOD count and
//!   PRTO records (whose upgrades are chains to later types, and whose abilities include the army's
//!   and the golden age's); the RULE's city levels' sizes and defence bonuses and the fortress's;
//!   the map's landmasses (CONT records whose tile counts are around 20); the game's masks of who
//!   knows a tech, its great wonders' cities, the players in the game and the turn; and the first
//!   four players' ids, governments, capitals, golden ages, science ages, small wonders' cities and
//!   tables of improvements without building them, whose buckets hold buildings' keys of all cities
//!   and of the two landmasses (none in some), with one past their end, and whose key_index is the
//!   callback hash_key_index. In some worlds the buildings need nothing but their resources on the
//!   city's tiles. The city list holds a few cities of those players on the map-world's tiles, whose
//!   tiles have their ids and mostly their owners' territory; the city is one of them, each on a
//!   tile of its own. Its improvements are a few of the world's buildings, its resources some of the
//!   GOODs', its size around the levels' and its yields small;
//! - city-world-units: the cities of such a world, around the unit of a units' world
//!   (unit_queries' query-unit), with its rules and players, for the tiles a city controls;
//! - city-building: a BLDG record of the world, the first, the last or any (a world that asks of one
//!   has one at least); city-building-or-none: such a record, or none (-1) where real games' callers
//!   pass it;
//! - city-resource: a GOOD record of the world, the first, the last or any, or its count, and -1 and
//!   0x80000000 where real games' callers pass them; city-unit-type: a PRTO record of the world, the
//!   first, the last or any;
//! - city-neighbor: neighbor_offset's index of one of the 21 tiles of a city, 0 its own;
//! - city-at-x, city-at-y: a city-world's (which the first makes), and a place of it, mostly its
//!   city's, else around it or another of the map;
//! - city-player: a player whose sight of a tile counts: mostly one of the world's owners, else -1,
//!   0, 1, 31 or any of the 32;
//! - city-unbuilt: the bytes of a city before its constructor, whose allocations then do not fail;
//! - city-bitmap, city-bit: a bitmap (city.h) of 256 random bits and their counts, with room around
//!   it, and a bit of it, a building's index as the game's callers pass;
//! - city-hash: the owner's table of improvements without building them of a city-world that it makes.
//!
//! The kinds but the first of each pair need it first among the arguments (ecx, or x).

use crate::unit_queries::{self, Query, UnitRules};
use crate::{get_u32, le_words, pick, place, place_sparse, put32, read32, slots};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects::WorldMap;

// A city (civ3/include/civ3/game/city.h), as far as the queries and the city's turn (city_turn)
// read it (up to its extra shields), the rest random bytes.
pub const CITY_SIZE: i64 = 0x3C0;
pub const CITY_ITEM: i64 = 0x1C;
// The whole object, as operator new gives it to the constructor.
pub const CITY_OBJECT_SIZE: i64 = 0x544;
pub const CITY_ID: i64 = 0x20;
pub const CITY_X: i64 = 0x24;
pub const CITY_Y: i64 = 0x26;
pub const CITY_OWNER: i64 = 0x28;
pub const CITY_STATUS: i64 = 0x30;
pub const CITY_BUILD_NEVER: i64 = 0x38;
pub const CITY_BUILD_OFTEN: i64 = 0x3C;
pub const CITY_SHIELDS: i64 = 0x44;
pub const CITY_RESOURCES: i64 = 0x9C;
// Its teleports this turn, which the upkeep clears (0x004be999).
pub const CITY_TELEPORTS: i64 = 0x36C;
pub const CITY_CITIZENS: i64 = 0x138;
pub const CITY_YIELDS: i64 = 0x244;
pub const CITY_IMPROVEMENTS: i64 = 0x274 + 0x1C;
pub const CITY_IMPROVEMENTS_TOO: i64 = 0x2B8 + 0x1C;
// A player's fields (player.h), and their named globals, which hold the first player's: the code
// reads each player's at that one plus its index times the size, where the tester keeps them apart
// from `players`.
pub const PLAYER_SIZE: i64 = 0x20E4;
pub const PLAYER_ID: (i64, &str) = (0x1C, "players_id");
pub const PLAYER_CAPITAL: (i64, &str) = (0x2C, "players_capital");
pub const PLAYER_GOLDEN_AGE_END: (i64, &str) = (0x3C, "players_golden_age_end");
pub const PLAYER_GOVERNMENT: (i64, &str) = (0xA0, "players_government");
pub const PLAYER_UNKNOWN_15D0: (i64, &str) = (0x15D0, "");
pub const PLAYER_UNKNOWN_15D4: (i64, &str) = (0x15D4, "");
pub const PLAYER_SMALL_WONDER_CITIES: (i64, &str) = (0x15E8, "");
// A player's counts of the improvements and units its cities order and their weights, a word by BLDG or
// PRTO record (player.h), which a city's change of order moves (city_set_production): small, as real
// games' are. The worlds of the functions that change a city's order give them (ORDER_CHANGERS).
pub const ORDER_ARRAYS: [((i64, &str), &[i64]); 4] = [
    ((0x15E0, "players_improvements_ordered"), &[0, 0, 1, 2]),
    ((0x15E4, "players_improvement_weights"), &[0, 0, 1, 0x40, -0x40]),
    ((0x15F4, "players_units_ordered"), &[0, 0, 1, 2]),
    ((0x15F8, "players_unit_weights"), &[0, 0, 1, 0x40, -0x40]),
];
pub const PLAYER_HASH: i64 = 0x20D0;
// The player's culture (player.h's Culture, its player at 0x28) and whether it is mobilized.
pub const PLAYER_CULTURE: i64 = 0x181C;
pub const CULTURE_PLAYER: i64 = 0x28;
pub const PLAYER_MOBILIZED: i64 = 0xA4;
pub const HASH_SIZE: i64 = 0x14;
pub const PLAYERS: i64 = 4;
// A BLDG record (biq/building.h) and the fields the queries read.
pub const BUILDING_SIZE: i64 = 0x110;
pub const BUILDING_DOUBLES_HAPPINESS_OF: i64 = 0x84;
pub const BUILDING_GAIN_IN_EVERY_CITY: i64 = 0x88;
pub const BUILDING_GAIN_ON_CONTINENT: i64 = 0x8C;
pub const BUILDING_REQUIRED_BUILDING: i64 = 0x90;
pub const BUILDING_COST: i64 = 0x94;
pub const BUILDING_CULTURE: i64 = 0x98;
pub const BUILDING_BOMBARD_DEFENCE: i64 = 0x9C;
pub const BUILDING_NAVAL_BOMBARD_DEFENCE: i64 = 0xA0;
pub const BUILDING_DEFENCE_BONUS: i64 = 0xA4;
pub const BUILDING_NAVAL_DEFENCE_BONUS: i64 = 0xA8;
pub const BUILDING_MAINTENANCE: i64 = 0xAC;
pub const BUILDING_HAPPY_ALL_CITIES: i64 = 0xB0;
pub const BUILDING_HAPPY: i64 = 0xB4;
pub const BUILDING_UNHAPPY_ALL_CITIES: i64 = 0xB8;
pub const BUILDING_UNHAPPY: i64 = 0xBC;
pub const BUILDING_REQUIRED_BUILDING_COUNT: i64 = 0xC0;
pub const BUILDING_AIR_POWER: i64 = 0xC4;
pub const BUILDING_NAVAL_POWER: i64 = 0xC8;
pub const BUILDING_POLLUTION: i64 = 0xCC;
pub const BUILDING_PRODUCTION: i64 = 0xD0;
pub const BUILDING_REQUIRED_GOVERNMENT: i64 = 0xD4;
pub const BUILDING_SPACESHIP_PART: i64 = 0xD8;
pub const BUILDING_REQUIRED_TECH: i64 = 0xDC;
pub const BUILDING_OBSOLETE_BY: i64 = 0xE0;
pub const BUILDING_REQUIRED_RESOURCES: i64 = 0xE4;
pub const BUILDING_FLAGS: i64 = 0xEC;
pub const BUILDING_CHARACTERISTICS: i64 = 0xF0;
pub const BUILDING_SMALL_WONDER_FLAGS: i64 = 0xF4;
pub const BUILDING_WONDER_FLAGS: i64 = 0xF8;
pub const BUILDING_ARMIES_REQUIRED: i64 = 0xFC;
pub const BUILDING_UNIT_PRODUCED: i64 = 0x108;
pub const BUILDING_UNIT_FREQUENCY: i64 = 0x10C;
// The bits of those that the queries and what they call test.
pub const FLAGS: [i64; 12] = [0, 5, 6, 11, 12, 13, 14, 15, 19, 20, 21, 31];
pub const CHARACTERISTICS: [i64; 4] = [0, 2, 3, 6];
// The flags that only these functions test (biq/building.h's Flag): a special bombard's target, the stealth
// attack's barrier and a unit telepad, which the other tests' records leave clear.
const BARRIER_TESTS: [&str; 3] = ["city_takes_special_bombard", "city_stops_stealth_attack", "city_can_teleport"];
const BARRIER_FLAGS: [i64; 3] = [26, 27, 28];

/// The flags of BARRIER_FLAGS that a building of `function`'s states has: none outside BARRIER_TESTS, which
/// draws nothing.
pub fn barrier_bits(rng: &mut Random, function: &str) -> i64 {
    if BARRIER_TESTS.contains(&function) { unit_queries::few(rng, &BARRIER_FLAGS, 0.3) } else { 0 }
}
pub const SMALL_WONDER_FLAGS: [i64; 3] = [1, 2, 5];
pub const WONDER_FLAGS: [i64; 3] = [7, 10, 12];
// A PRTO record (biq/unit_type.h): its upgrade, resources, abilities and class.
pub const TYPE_SIZE: i64 = 0x138;
pub const TYPE_POPULATION_COST: i64 = 0x68;
pub const TYPE_UPGRADE_TO: i64 = 0x78;
pub const TYPE_REQUIRED_RESOURCES: i64 = 0x7C;
pub const TYPE_ABILITIES: i64 = 0x88;
pub const TYPE_UNIT_CLASS: i64 = 0x9C;
pub const TYPE_MORE_ABILITIES: i64 = 0x130;
pub const ABILITIES: [i64; 2] = [0x0F, 0x12];
// The game's (game.h): the players in it, its turn, who knows each tech and its great wonders'
// cities.
pub const GAME_PLAYER_BITS: i64 = 0x68;
pub const GAME_TURN: i64 = 0x54;
pub const GAME_KNOWN: i64 = 0x4F4;
pub const GAME_WONDER_CITIES: i64 = 0x4F8;
pub const KNOWN: i64 = 20;
// The map's landmasses (map.h's Continent) as many as the stubs of the largest adjacent sea give
// (OWNER), and their tile counts.
pub const CONTINENT_SIZE: i64 = 0x28;
pub const CONTINENT_TILES: i64 = 0x24;
pub const CONTINENTS: i64 = 8;
// The city list's slots and last (id_list.h).
pub const LIST_SLOTS: i64 = 0x04;
pub const LIST_LAST: i64 = 0x10;
pub const LIST_FREE_HEAD: i64 = 0x08;
pub const LIST_FREE_COUNT: i64 = 0x0C;
pub const LIST_CAPACITY: i64 = 0x14;
pub const CITIES: i64 = 6;
// The buckets of a player's table that real games have, and its mask, the constructor's (player.h).
pub const HASH_BUCKETS: i64 = 32;
pub const HASH_MASK: i64 = 0x1F;
// A city's status flags as real games' cities have them.
pub const CITY_STATUSES: [i64; 15] = [0, 0, 1, 2, 8, 10, 16, 18, 20, 24, 32, 33, 34, 40, 42];
// The bitmap's room before it, its bytes with those a bit index of 0x800 reaches, and its own 256
// bits after its DataIO, which the state draws, with their counts (city.h's Bitmap; the room and the
// DataIO are the driver's fill).
const BITMAP_BEFORE: i64 = 0x40;
const BITMAP_ROOM: i64 = 0x140;
const BITMAP_BYTES: i64 = 0x20;
const BITMAP_BITS: i64 = 0x1C;

/// The owner's capital in an edge state: none, the city or another.
#[derive(Clone, Copy)]
enum Capital {
    Absent,
    City,
    Other,
}

/// A player's table of improvements without building them: none, empty, or with keys.
#[derive(Clone, Copy)]
pub enum Table {
    Absent,
    Empty,
    Keys,
}

// A city's buildings are as many as the scenario's BLDG records, which every scenario file of the
// install has 20 to 83 of (real_biq::counts): the world has the fewest of them, as the cities' arrays
// and the tables have room for.
const CITY_WORLDS: [(i64, Capital, Table); 6] = [
    (20, Capital::Other, Table::Keys),
    (25, Capital::City, Table::Keys),
    (20, Capital::Absent, Table::Absent),
    (27, Capital::City, Table::Empty),
    (20, Capital::Other, Table::Keys),
    (25, Capital::Absent, Table::Keys),
];
pub const BUILDING_COUNTS: [i64; 4] = [20, 20, 25, 27];
const BUILDING_EDGES: i64 = 2;
const RESOURCE_EDGES: i64 = 5;
const TYPE_EDGES: i64 = 2;
const NEIGHBOR_EDGES: i64 = 7;
const PLAYER_EDGES: i64 = 6;
const BIT_EDGES: i64 = 8;
// The callbacks the kinds' worlds use: the tables' key_index, and the civilizations' has_trait of a
// units' world.
pub const TABLE_GUEST: &[(&str, Option<i64>)] = &[("hash_key_index", None)];
pub const BOTH_GUESTS: &[(&str, Option<i64>)] = &[("hash_key_index", None), ("thiscall1", None)];
// The kinds that make a world, before those that take from it.
const FIRST: &[&str] = &["city-world", "city-world-units", "city-at-x", "city-bitmap", "city-hash"];

#[derive(Clone, Default)]
pub struct CityQuery {
    pub n: i64,
    pub goods: i64,
    pub types: i64,
    pub x: i64,
    pub y: i64,
    pub owners: Vec<i64>,
    pub cities: Vec<i64>,
    pub city_owners: Vec<i64>,
    pub city_tiles: Vec<i64>,
    pub own: i64,
    pub owner: i64,
    /// 0 in a units' world, whose rules are its own.
    pub types_at: i64,
    /// 0 in a units' world.
    pub buildings_at: i64,
    pub listed: Vec<i64>,
    /// The city owner's government (not in a units' world).
    pub government: i64,
}

/// A world whose kinds need a city the list has (a spy's target's capital),
/// which a kind above sets before the world is made.
pub struct CitiesNeeded;

/// A world whose cities are whole, their animation (0x3bc, 0x188 bytes) too: the upkeep's, which sets it up
/// (city_animation_setup) and reads its art and flags.
pub struct WholeCities;
/// A city with its animation.
pub const WHOLE_CITY_SIZE: usize = 0x544;

/// n BLDG records of random bytes but for the fields the queries read, and those that name other
/// records, which name ones the world has (of its `types` PRTO records); `plain` ones need nothing but
/// their resources on the city's tiles.
pub fn buildings(rng: &mut Random, n: i64, techs: i64, goods: i64, plain: bool, types: i64) -> Sparse {
    use unit_queries::few;
    let mut data = Sparse::new((BUILDING_SIZE * n.max(1)) as usize);
    for i in 0..n {
        let at = BUILDING_SIZE * i;
        let mut set = |field: i64, v: i64| put32(&mut data, at + field, v);
        // The improvement it doubles the happiness of, or none, one of the first 20, as the install's
        // scenarios name.
        set(BUILDING_DOUBLES_HAPPINESS_OF, rng.randrange(-1, n.min(20).max(1)));
        set(BUILDING_REQUIRED_BUILDING, if rng.random() < 0.6 { M32 } else { rng.randrange_to(n) });
        set(BUILDING_BOMBARD_DEFENCE, rng.choice(&[0, 0, 0, 1, 2, 8]));
        set(BUILDING_DEFENCE_BONUS, rng.choice(&[0, 25, 50, 100]));
        set(BUILDING_MAINTENANCE, rng.randrange_to(5));
        set(BUILDING_REQUIRED_BUILDING_COUNT, rng.choice(&[1, 1, 2, 5]));
        set(BUILDING_REQUIRED_GOVERNMENT, if rng.random() < 0.7 { M32 } else { rng.randrange_to(4) });
        set(BUILDING_SPACESHIP_PART, if rng.random() < 0.8 { M32 } else { rng.randrange_to(3) });
        set(BUILDING_OBSOLETE_BY, if rng.random() < 0.5 || techs == 0 { M32 } else { rng.randrange_to(techs) });
        // Bit 31 of its flags, which the reader moves (from_wonder_bit_15, civ3/game/biq/building.cpp), on
        // its own as real games' records have it.
        set(BUILDING_FLAGS, if rng.random() < 0.9 { few(rng, &FLAGS[..FLAGS.len() - 1], 0.25) } else { 1 << 31 });
        set(BUILDING_CHARACTERISTICS, few(rng, &CHARACTERISTICS, 0.25));
        set(BUILDING_SMALL_WONDER_FLAGS, few(rng, &SMALL_WONDER_FLAGS, 0.3));
        set(BUILDING_WONDER_FLAGS, few(rng, &WONDER_FLAGS, 0.4));
        // The records it names (an improvement it gives each city or each of the landmass's, the tech it
        // needs and the unit it makes), a cost and the armies it needs, as the editor allows them. The
        // stock rules' (all real games' records): a wonder's gift is the improvement 3 in every city, or
        // one of a few on its landmass.
        set(BUILDING_GAIN_IN_EVERY_CITY, if rng.random() < 0.85 || n <= 3 { M32 } else { 3 });
        let on_continent = if rng.random() < 0.85 {
            M32
        } else {
            let gains: Vec<i64> = [1, 2, 3, 7, 15, 17, 20].into_iter().filter(|g| *g < n).collect();
            if gains.is_empty() { rng.choice(&[M32]) } else { rng.choice(&gains) }
        };
        set(BUILDING_GAIN_ON_CONTINENT, on_continent);
        set(BUILDING_REQUIRED_TECH, if rng.random() < 0.5 || techs == 0 { M32 } else { rng.randrange_to(techs) });
        set(BUILDING_UNIT_PRODUCED, if rng.random() < 0.8 || types == 0 { M32 } else { rng.randrange_to(types) });
        set(BUILDING_COST, rng.choice(&[1, 4, 10, 30]));
        set(BUILDING_ARMIES_REQUIRED, rng.choice(&[0, 0, 0, 1, 2]));
        // And its effects, small as the editor's are (the city screen draws an icon for each).
        for field in [
            BUILDING_CULTURE,
            BUILDING_HAPPY_ALL_CITIES,
            BUILDING_HAPPY,
            BUILDING_UNHAPPY_ALL_CITIES,
            BUILDING_UNHAPPY,
            BUILDING_AIR_POWER,
            BUILDING_NAVAL_POWER,
            BUILDING_POLLUTION,
            BUILDING_PRODUCTION,
        ] {
            set(field, rng.choice(&[0, 0, 1, 2, 3]));
        }
        set(BUILDING_NAVAL_BOMBARD_DEFENCE, rng.choice(&[0, 0, 25, 50]));
        set(BUILDING_NAVAL_DEFENCE_BONUS, rng.choice(&[0, 0, 25, 50]));
        set(BUILDING_UNIT_FREQUENCY, rng.choice(&[1, 1, 2, 5]));
        for k in 0..2 {
            let r = if rng.random() < 0.5 || goods == 0 { M32 } else { rng.randrange_to(goods) };
            set(BUILDING_REQUIRED_RESOURCES + 4 * k, r);
        }
        if plain {
            for (field, v) in [
                (BUILDING_REQUIRED_BUILDING, M32),
                (BUILDING_BOMBARD_DEFENCE, 0),
                (BUILDING_REQUIRED_GOVERNMENT, M32),
                (BUILDING_OBSOLETE_BY, M32),
                (BUILDING_FLAGS, 1 << 31),
                (BUILDING_CHARACTERISTICS, 0),
                (BUILDING_SMALL_WONDER_FLAGS, 0),
            ] {
                set(field, v);
            }
        }
    }
    data
}

/// n PRTO records: upgrades to later ones (so that the recursion over them ends), resources, abilities,
/// classes and population costs, the rest random.
pub fn unit_types(rng: &mut Random, n: i64, goods: i64) -> Sparse {
    let mut data = Sparse::new((TYPE_SIZE * n) as usize);
    for i in 0..n {
        let at = TYPE_SIZE * i;
        let later: Vec<i64> = (i + 1..n).collect();
        let upgrade = if !later.is_empty() && rng.random() < 0.6 { rng.choice(&later) } else { M32 };
        put32(&mut data, at + TYPE_UPGRADE_TO, upgrade);
        // Only an ability from 32 on reads more_abilities, which no caller asks for
        // (coverage_table::EXCEPTIONS, unit_type_has_ability).
        let abilities = unit_queries::few(rng, &ABILITIES, 0.3);
        put32(&mut data, at + TYPE_ABILITIES, abilities);
        put32(&mut data, at + TYPE_MORE_ABILITIES, 0);
        let class = rng.choice(&[0, 0, 1, 1, 2]);
        put32(&mut data, at + TYPE_UNIT_CLASS, class);
        let cost = rng.choice(&[0, 0, 0, 1, 2]);
        put32(&mut data, at + TYPE_POPULATION_COST, cost);
        for k in 0..3 {
            let r = if rng.random() < 0.6 {
                M32
            } else if goods != 0 && rng.random() < 0.9 {
                rng.randrange_to(goods)
            } else {
                goods
            };
            put32(&mut data, at + TYPE_REQUIRED_RESOURCES + 4 * k, r);
        }
    }
    data
}

/// A player's table of improvements without building them (player.h's PlayerHash): its vtable, and none
/// (`Absent`, as the constructor leaves it, with its mask 0x1f) or the 32 buckets that real games' tables
/// have, of which a few hold keys (`Keys`: a building's for all cities, or of one of the two landmasses,
/// as many as real games' have, up to 2), the others free (-1), as `Empty`'s all are.
pub fn hash_table(cx: &mut Cx, kind: Table, n: i64, vtable: i64) -> Result<Vec<u8>, GenError> {
    let count = if matches!(kind, Table::Absent) { 0 } else { HASH_BUCKETS };
    let (mut buckets, mut used) = (0, 0);
    if !matches!(kind, Table::Absent) {
        let rng = &mut *cx.rng;
        let mut keys = vec![M32; count as usize];
        if matches!(kind, Table::Keys) {
            let many = rng.randrange(1, 3);
            for i in rng.sample_indices(count as usize, many as usize) {
                keys[i] = if rng.random() < 0.5 {
                    rng.randrange_to(n.max(1))
                } else {
                    let landmass = rng.randrange(1, 3);
                    landmass * n + rng.randrange_to(n.max(1))
                };
                used += 1;
            }
        }
        // And a bucket past the end with a building's key, which a look-up that probes one too far finds.
        keys.push(rng.randrange_to(n.max(1)));
        let pairs: Vec<(i64, i64)> = keys.into_iter().map(|k| (k, rng.getrandbits(32))).collect();
        buckets = place(cx, &slots(pairs))?;
    }
    Ok(le_words([vtable, buckets, used, count, HASH_MASK]))
}

/// A city of random bytes but for the fields the queries read: its improvements a few of the n buildings,
/// its resources a few of the GOODs' and its size around the city levels' (3 to 12).
pub fn city_object(rng: &mut Random, cid: i64, x: i64, y: i64, owner: i64, n: i64, goods: i64) -> Sparse {
    let mut data = Sparse::new(CITY_SIZE as usize);
    data.put_le(CITY_ID as usize, cid, 4);
    data.put_le(CITY_X as usize, x, 2);
    data.put_le(CITY_Y as usize, y, 2);
    data.put_le(CITY_OWNER as usize, owner, 1);
    let status = rng.choice(&CITY_STATUSES);
    put32(&mut data, CITY_STATUS, status);
    let shields = rng.choice(&[0, 1, 2, 10]);
    put32(&mut data, CITY_SHIELDS, shields);
    // The governor's kinds of builds it never makes and makes often, mostly none.
    let never = rng.choice(&[0, 0, 0, 1, 2, 3]);
    put32(&mut data, CITY_BUILD_NEVER, never);
    let often = rng.choice(&[0, 0, 0, 1, 4, 0x10]);
    put32(&mut data, CITY_BUILD_OFTEN, often);
    let resources: i64 = (0..goods.min(32)).filter(|_| rng.random() < 0.4).map(|g| 1 << g).sum();
    put32(&mut data, CITY_RESOURCES, resources);
    let size = if rng.random() < 0.95 { rng.choice(&[1, 3, 4, 7, 8, 12, 13]) } else { rng.choice(&[0, 30, 35]) };
    put32(&mut data, CITY_CITIZENS, size);
    for k in 0..12 {
        let v = if rng.random() < 0.95 { rng.randrange(-2, 40) } else { rng.choice(&[0, 200, 1000]) };
        put32(&mut data, CITY_YIELDS + 4 * k, v);
    }
    let mut bits = if rng.random() < 0.1 { rng.randbytes(32) } else { vec![0; 32] };
    for b in 0..n {
        if rng.random() < 0.5 {
            bits[(b >> 3) as usize] |= 1 << (b & 7);
        }
    }
    data.put(CITY_IMPROVEMENTS as usize, &bits);
    // And its copy, which the game sets with it (city.h's improvements_too).
    data.put(CITY_IMPROVEMENTS_TOO as usize, &bits);
    data
}

/// A player's field where `players` has it, and at its named global.
pub fn set_player(cx: &mut Cx, k: i64, field: (i64, &str), v: i64) {
    cx.st.write32(cx.places["players"] + PLAYER_SIZE * k + field.0, v);
    if let Some(&g) = cx.places.get(field.1) {
        cx.st.write32(g + PLAYER_SIZE * k, v);
    }
}

/// The functions whose tests change a city's order (city_set_production) in a city world: the city screen's
/// choices, the production's popup, the spaceship screen's parts, the production menu, the AI's wonder.
pub const ORDER_CHANGERS: [&str; 8] = [
    "city_form_choose_order", "city_form_production_choose", "city_show_production_done", "spaceship_screen_click",
    "main_screen_production_menu", "city_ai_take_wonder", "map_place_scenario_city", "map_place_scenario_cities",
];

/// A player's ORDER_ARRAYS, of `records` words each, where its world's function changes an order.
pub fn order_arrays(cx: &mut Cx, k: i64, records: i64) -> Result<(), GenError> {
    if !ORDER_CHANGERS.contains(&cx.ctx.function.as_str()) {
        return Ok(());
    }
    for (field, values) in ORDER_ARRAYS {
        let words = civ3_gen::pack::choice_bytes(cx.rng, 2, values, records.max(1) as usize);
        let at = place(cx, &words)?;
        set_player(cx, k, field, at);
    }
    Ok(())
}

/// A city is on a tile of the map: one whose coordinates' sum is even.
fn on_map(m: &WorldMap, x: i64, y: i64) -> (i64, i64) {
    let (w, h) = (m.width, m.height);
    let (x, y) = (x.max(0).min(w - 1), y.max(0).min(h - 1));
    let x = if (x + y).rem_euclid(2) == 0 {
        x
    } else if x + 1 < w {
        x + 1
    } else {
        x - 1
    };
    (x, y)
}

/// A city's world (the module's doc), and the city.
pub fn make_world(cx: &mut Cx, edge: Option<usize>, units: bool) -> Result<i64, GenError> {
    let m = cx.ctx.world_map.clone().expect("a city-world needs a map-world for its map");
    if units {
        unit_queries::make_world(cx, None)?;
    }
    let (mut n, capital, table) = match edge {
        Some(e) => CITY_WORLDS[e],
        None => {
            let rng = &mut *cx.rng;
            // One of BUILDING_COUNTS, by a draw of 0 to 9.
            let draw = if rng.random() < 0.9 { rng.randrange(1, 10) } else { rng.choice(&[0, 1]) };
            let capital = rng.choice(&[Capital::Absent, Capital::City, Capital::Other]);
            let table = rng.choice(&[Table::Absent, Table::Empty, Table::Keys, Table::Keys, Table::Keys]);
            (BUILDING_COUNTS[draw as usize % BUILDING_COUNTS.len()], capital, table)
        }
    };
    // A world whose kinds need a city the list has (a spy's target's capital): its own city and the next
    // in their slots, the list whole.
    let needed = cx.ctx.get::<CitiesNeeded>().is_some();
    let techs = cx.rng.randrange(KNOWN - 4, KNOWN + 1);
    let goods = cx.rng.randrange(1, 8);
    let mut ntypes = cx.rng.randrange(2, 7);
    if units {
        // A units' world's own rules: its PRTO records, and its BLDG records (unit_queries::wonders'), which
        // the cities' improvements are of.
        ntypes = cx.ctx.get::<UnitRules>().expect("the units' world's rules").n;
        n = read32(cx.st, cx.places["scenario_building_count"]);
    }
    let (w, h) = (m.width, m.height);

    // The rules, the largest objects first; a units' world keeps its own, as the tiles a city controls need
    // no more.
    let (mut buildings_at, mut types_at) = (0, 0);
    // The GOOD records' count, of the goods the world's records and tiles name (invariants::tile).
    cx.st.write32(cx.places["scenario_good_count"], goods);
    if !units {
        cx.st.write32(cx.places["scenario_building_count"], n);
        let plain = cx.rng.random() < 0.3;
        let mut data = buildings(cx.rng, n, techs, goods, plain, ntypes);
        for i in 0..n {
            let bits = barrier_bits(cx.rng, &cx.ctx.function);
            let flags = get_u32(&data, BUILDING_SIZE * i + BUILDING_FLAGS) | bits;
            put32(&mut data, BUILDING_SIZE * i + BUILDING_FLAGS, flags);
        }
        buildings_at = place_sparse(cx, &data)?;
        cx.st.write32(cx.places["scenario_buildings"], buildings_at);
        cx.st.write32(cx.places["scenario_tech_count"], techs);
        let data = unit_types(cx.rng, ntypes, goods);
        types_at = place_sparse(cx, &data)?;
        cx.st.write32(cx.places["scenario_unit_types"], types_at);
        cx.st.write32(cx.places["scenario_unit_type_count"], ntypes);
    }
    // The cities, of the first players, on tiles of the map: the city near the units' unit for a units'
    // world.
    let (city_x, city_y) = if units {
        let (ux, uy) = cx.ctx.get::<Query>().map(|q| (q.x, q.y)).expect("the world just made");
        let x = ux + cx.rng.randrange(-2, 3);
        let y = uy + cx.rng.randrange(-2, 3);
        // A city's flags count the units on its tile (ai_city_slots.cpp's ai_flags): now and then the unit's own,
        // its stack the city's garrison.
        if cx.ctx.function == "city_ai_flags" && cx.rng.random() < 0.5 { on_map(&m, ux, uy) } else { on_map(&m, x, y) }
    } else {
        let x = cx.rng.randrange_to(w);
        let y = cx.rng.randrange_to(h);
        on_map(&m, x, y)
    };
    let count = cx.rng.randrange(2, CITIES + 1).min((w >> 1) * h);
    let own = cx.rng.randrange_to(count);
    let (mut addresses, mut owners, mut tiles) = (Vec::new(), Vec::new(), Vec::new());
    // Each city on a tile of its own, as the game founds none on another's.
    let mut taken = vec![(w >> 1) * city_y + (city_x >> 1)];
    for cid in 0..count {
        let (x, y) = if cid == own {
            (city_x, city_y)
        } else {
            let (x, y) = loop {
                let x = cx.rng.randrange_to(w);
                let y = cx.rng.randrange_to(h);
                let (x, y) = on_map(&m, x, y);
                if !taken.contains(&((w >> 1) * y + (x >> 1))) {
                    break (x, y);
                }
            };
            taken.push((w >> 1) * y + (x >> 1));
            (x, y)
        };
        // Never the barbarians (player 0), who raid a city rather than take it (player_capture_city,
        // 0x00563410) and own none in any of the install's scenarios.
        let owner = cx.rng.randrange(1, PLAYERS);
        let mut data = city_object(cx.rng, cid, x, y, owner, n, goods);
        if cx.ctx.get::<WholeCities>().is_some() {
            data.data.resize(WHOLE_CITY_SIZE, 0);
            data.set.resize(WHOLE_CITY_SIZE, 0);
        }
        addresses.push(place_sparse(cx, &data)?);
        owners.push(owner);
        // (on_map's place is always a tile: the maps are 16 wide at least.)
        let t = unit_queries::tile_of(&m, x, y);
        tiles.push(t);
        cx.st.write_le(t + 0x1A, cid, 2);
        // And its owner, the byte its city_owner's guest answers by.
        cx.st.write(t + 0x21, &[owner as u8]);
    }
    let mut items = Vec::with_capacity(count as usize);
    for cid in 0..count {
        let empty = cx.rng.random() < 0.05 && !(needed && (cid == own || cid == (own + 1) % count));
        items.push(if empty { 0 } else { addresses[cid as usize] + CITY_ITEM });
    }
    // The last slot in use, none below a city's.
    let top = (0..count).filter(|c| items[*c as usize] != 0).max().unwrap_or(-1);
    let last = if cx.rng.random() < 0.95 || needed { count - 1 } else { cx.rng.randrange(top, count) };
    // The free slots below the last chained, each to the next (id_list.h), and the list's room past its
    // slots (unit_queries::capacity).
    let free: Vec<i64> = (0..last).filter(|c| items[*c as usize] == 0).collect();
    let next_free = |cid: i64| match free.iter().position(|f| *f == cid) {
        Some(k) if k + 1 < free.len() => free[k + 1],
        _ => -1,
    };
    let mut bytes = slots(items.iter().enumerate().map(|(cid, i)| (next_free(cid as i64), *i)));
    bytes.extend_from_slice(&unit_queries::spare_slots(count));
    let at = place(cx, &bytes)?;
    let list = cx.places["city_list"];
    cx.st.write32(list + LIST_SLOTS, at);
    cx.st.write32(list + LIST_LAST, last);
    cx.st.write32(list + LIST_FREE_HEAD, free.first().copied().unwrap_or(-1));
    cx.st.write32(list + LIST_FREE_COUNT, free.len() as i64);
    cx.st.write32(list + LIST_CAPACITY, unit_queries::capacity(count));
    // The tiles' territory: mostly the city's owner's.
    let city_owner = owners[own as usize];
    for t in m.pool.iter().chain([&m.dummy]) {
        let v = if cx.rng.random() < 0.6 { city_owner } else { cx.rng.randrange_to(32) };
        cx.st.write(t + 0x05, &[v as u8]);
    }

    let mut owners_set = owners.clone();
    owners_set.sort_unstable();
    owners_set.dedup();
    let listed: Vec<i64> = (0..count).filter(|c| items[*c as usize] != 0 && *c <= last).collect();
    let city = addresses[own as usize];
    let query = CityQuery {
        n,
        goods,
        types: ntypes,
        x: city_x,
        y: city_y,
        owners: owners_set,
        cities: addresses,
        city_owners: owners.clone(),
        city_tiles: tiles,
        own,
        owner: city_owner,
        types_at,
        buildings_at,
        listed,
        government: 0,
    };
    cx.ctx.set(query);
    // The map's landmasses (CONT records whose tile counts are around 20), which a city's landmass indexes,
    // a units' world's too.
    let continents = cx.lay.place(cx.rng, CONTINENT_SIZE * CONTINENTS, 0)?;
    for i in 0..CONTINENTS {
        let tiles = cx.rng.choice(&[1, 20, 21, 300]);
        cx.st.write32(continents + CONTINENT_SIZE * i + CONTINENT_TILES, tiles);
    }
    cx.st.write32(cx.places["map_continents"], continents);
    let mine = |k: i64| -> Vec<i64> { (0..count).filter(|c| owners[*c as usize] == k && items[*c as usize] != 0 && *c <= last).collect() };
    if units {
        // Each player's capital, its first city in the list or none, as a player has one where it has cities
        // (invariants::cities).
        for k in 0..PLAYERS {
            let capital = mine(k).first().copied().unwrap_or(-1);
            set_player(cx, k, PLAYER_CAPITAL, capital);
            order_arrays(cx, k, n.max(ntypes))?;
        }
        return Ok(city);
    }
    // The city levels' largest sizes (RULE's, which the editor gives 0 to 1000; the rules' 6 and 12), small
    // now and then, as a scenario's, so that a city's citizens are over them.
    let small_levels = cx.rng.random() < 0.4;
    let sizes = if small_levels {
        let a = cx.rng.choice(&[2, 3]);
        [a, cx.rng.choice(&[4, 5]), 1000]
    } else {
        let a = cx.rng.choice(&[4, 6, 8]);
        [a, cx.rng.choice(&[8, 12, 16]), 1000]
    };
    let (max_size, bonus) = (cx.places["scenario_city_level_max_size"], cx.places["scenario_city_level_defence_bonus"]);
    for (k, v) in sizes.into_iter().enumerate() {
        cx.st.write32(max_size + 4 * k as i64, v);
        let b = cx.rng.choice(&[0, 50, 100]);
        cx.st.write32(bonus + 4 * k as i64, b);
    }
    let fortress = cx.rng.choice(&[0, 50, 100]);
    cx.st.write32(cx.places["scenario_fortress_defence_bonus"], fortress);
    let game = cx.places["game"];
    // Who knows each tech, a bit per player (game.h's per_tech_1), of the world's players.
    let masks: Vec<i64> = (0..KNOWN).map(|_| cx.rng.getrandbits(PLAYERS as u32)).collect();
    let at = place(cx, &le_words(masks))?;
    cx.st.write32(game + GAME_KNOWN, at);
    let ids = unit_queries::city_ids(cx.rng, n);
    let at = place(cx, &ids)?;
    cx.st.write32(game + GAME_WONDER_CITIES, at);
    // The players in the game: of the first, which the world sets up, as the game's are; the city's owner
    // mostly among them, and the barbarians always, whom a game's start puts in (game_start.cpp's
    // game.player_bits() |= 1) and no elimination takes out (players::check_elimination).
    let in_game = if cx.rng.random() < 0.7 { cx.rng.getrandbits(PLAYERS as u32) | 1 << city_owner } else { cx.rng.getrandbits(PLAYERS as u32) };
    let in_game = in_game | 1;
    cx.st.write32(game + GAME_PLAYER_BITS, in_game);
    let turn = cx.rng.randrange_to(100);
    cx.st.write32(game + GAME_TURN, turn);

    // The first players.
    let entry = cx.guests["hash_key_index"].entry();
    let words: Vec<i64> = (0..7).map(|k| if k == 6 { entry } else { cx.rng.getrandbits(32) }).collect();
    let vtable = place(cx, &le_words(words))?;
    unit_queries::player_ids(cx);
    for k in 0..PLAYERS {
        let government = cx.rng.randrange_to(4);
        set_player(cx, k, PLAYER_GOVERNMENT, government);
        if k == city_owner {
            cx.ctx.get_mut::<CityQuery>().expect("set above").government = government;
        }
        // A capital is none or a city of the player's own (invariants::cities).
        let mine = mine(k);
        let cap = if k == city_owner {
            match capital {
                Capital::Absent => -1,
                Capital::City => own,
                Capital::Other => {
                    let others: Vec<i64> = mine.iter().copied().filter(|c| *c != own).collect();
                    if others.is_empty() { -1 } else { cx.rng.choice(&others) }
                }
            }
        } else {
            let choices: Vec<i64> = mine.iter().copied().chain([-1]).collect();
            cx.rng.choice(&choices)
        };
        set_player(cx, k, PLAYER_CAPITAL, cap);
        let golden = if cx.rng.random() < 0.5 { M32 } else { cx.rng.randrange_to(100) };
        set_player(cx, k, PLAYER_GOLDEN_AGE_END, golden);
        // A bool and a small count, as real games' players have them.
        let age = cx.rng.randrange_to(2);
        set_player(cx, k, PLAYER_UNKNOWN_15D0, age);
        let turns = cx.rng.randrange_to(26);
        set_player(cx, k, PLAYER_UNKNOWN_15D4, turns);
        let ids = unit_queries::city_ids(cx.rng, n);
        let small = place(cx, &ids)?;
        set_player(cx, k, PLAYER_SMALL_WONDER_CITIES, small);
        order_arrays(cx, k, n.max(ntypes))?;
        // Not mobilized, which a city's change of order asks (city_set_production): a mobilized owner's puts
        // the city's citizens to work again through its vtable, which these cities have none of.
        set_player(cx, k, (PLAYER_MOBILIZED, "players_mobilized"), 0);
        let kind = if k == city_owner { table } else { cx.rng.choice(&[Table::Absent, Table::Keys]) };
        let data = hash_table(cx, kind, n, vtable)?;
        cx.st.write(cx.places["players"] + PLAYER_SIZE * k + PLAYER_HASH, &data);
        cx.st.write(cx.places["players_hash"] + PLAYER_SIZE * k, &data);
    }
    Ok(city)
}

fn weighted_edge(rng: &mut Random, edge: Option<usize>, weights: &[f64]) -> usize {
    match edge {
        Some(e) => e,
        None => pick(rng, weights),
    }
}

fn query(ctx: &Ctx) -> &CityQuery {
    ctx.get::<CityQuery>().expect("an argument of a city's world needs its city-world before it")
}

/// A city-building of a city_can_build_improvement: an unbuilt improvement with one requirement at a time.
/// Independent requirements usually reject it before the city checks its coast, water, size and worked
/// resources.
fn one_requirement(cx: &mut Cx, q: &CityQuery, b: i64) {
    let city = q.cities[q.own as usize];
    for off in [CITY_IMPROVEMENTS, CITY_IMPROVEMENTS_TOO] {
        let at = city + off + 4 * (b >> 5);
        let v = read32(cx.st, at) & !(1 << (b & 31));
        cx.st.write32(at, v);
    }
    let owner = cx.places["players"] + PLAYER_SIZE * q.owner + PLAYER_HASH;
    cx.st.write(owner + 4, &[0; 12]);
    if let Some(&g) = cx.places.get("players_hash") {
        cx.st.write(g + PLAYER_SIZE * q.owner + 4, &[0; 12]);
    }
    let at = q.buildings_at + BUILDING_SIZE * b;
    let mode = cx.rng.randrange_to(11);
    cx.st.write32(at + BUILDING_OBSOLETE_BY, M32);
    cx.st.write32(at + BUILDING_REQUIRED_GOVERNMENT, M32);
    let required = if mode == 10 && q.n > 1 { (b + 1) % q.n } else { M32 };
    cx.st.write32(at + BUILDING_REQUIRED_BUILDING, required);
    cx.st.write32(at + BUILDING_BOMBARD_DEFENCE, (mode == 8) as i64);
    cx.st.write32(at + BUILDING_SMALL_WONDER_FLAGS, if mode == 9 { 1 << 5 } else { 0 });
    cx.st.write32(at + BUILDING_CHARACTERISTICS, if mode == 9 { 8 } else { (mode == 7) as i64 });
    cx.st.write32(at + BUILDING_FLAGS, if mode < 7 { 1 << [0, 11, 12, 14, 15, 19, 31][mode as usize] } else { 0 });
    if mode == 10 && q.n > 1 {
        cx.st.write32(at + BUILDING_REQUIRED_BUILDING_COUNT, 1);
    }
    cx.st.write(at + BUILDING_REQUIRED_RESOURCES, &le_words([if mode == 6 { 0 } else { -1 }, -1]));
    if mode == 6 {
        let v = read32(cx.st, city + CITY_RESOURCES) | 1;
        cx.st.write32(city + CITY_RESOURCES, v);
    }
}

pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let v = match base {
        "city-world" | "city-world-units" => make_world(cx, edge, base == "city-world-units")?,
        "city-unbuilt" => {
            // The game's operator new gives a city its bytes and the constructor's allocations of its parts
            // are never checked, so none fails (make_args).
            cx.ctx.allocations_hold = true;
            cx.lay.place(cx.rng, CITY_OBJECT_SIZE, 0)?
        }
        "city-hash" => {
            // The owner's table of the improvements its cities have without building them, as the
            // maintenance looks it up (city_queries.cpp). It makes the world.
            make_world(cx, edge, false)?;
            let owner = query(cx.ctx).owner;
            match cx.places.get("players_hash") {
                Some(&g) => g + PLAYER_SIZE * owner,
                None => cx.places["players"] + PLAYER_SIZE * owner + PLAYER_HASH,
            }
        }
        "city-bitmap" => {
            let a = cx.lay.place(cx.rng, BITMAP_BEFORE + BITMAP_ROOM, 0)? + BITMAP_BEFORE;
            let mut data = cx.rng.randbytes(BITMAP_BYTES as usize);
            data.extend_from_slice(&le_words([8 * BITMAP_BYTES, BITMAP_BYTES]));
            cx.st.write(a + BITMAP_BITS, &data);
            a
        }
        "city-bit" => {
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 1., 1., 12.]);
            // A building's index, of the bitmap's 256 bits, as the game's callers pass (cities' improvements
            // are BLDG records).
            let any = cx.rng.randrange_to(0x100);
            [0, 7, 8, 0xFF, 1, 0x80, 0x7F, 0xF8, any][e]
        }
        "city-at-x" | "city-at-y" => {
            if base == "city-at-x" {
                make_world(cx, None, false)?;
            }
            let q = query(cx.ctx);
            let m = cx.ctx.world_map.as_ref().expect("a world's map");
            let (centre, size) = if base == "city-at-x" { (q.x, m.width) } else { (q.y, m.height) };
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.6 {
                centre & M32
            } else {
                // Else another tile of the map, as the callers pass (wrapped).
                let around = centre + cx.rng.randrange(-3, 4);
                cx.rng.choice(&[centre + 1, centre - 2, 0, size - 1, around]).rem_euclid(size)
            }
        }
        "city-building" => {
            let q = query(cx.ctx).clone();
            let e = weighted_edge(cx.rng, edge, &[1., 1., 10.]);
            // One the scenario has: the game asks of none past its count.
            let any = cx.rng.randrange_to(q.n);
            let b = [0, q.n - 1, any][e];
            if cx.ctx.function == "city_can_build_improvement" && cx.rng.random() < 0.7 {
                one_requirement(cx, &q, b);
            }
            b
        }
        "city-building-or-none" => {
            let q = query(cx.ctx);
            // Or none (-1), a BLDG record's requirement of none, which whether a city has an improvement
            // answers.
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 10.]);
            // None only where real games' callers pass it (ranges::recorded_outside).
            let none = if cx.ctx.negative_kinds.contains(base) { M32 } else { cx.rng.randrange_to(q.n) };
            let any = cx.rng.randrange_to(q.n);
            [none, 0, q.n - 1, any][e]
        }
        "city-resource" => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 10.]);
            // And past the GOODs only so where real games' callers pass it.
            let neg = cx.ctx.negative_kinds.contains(base);
            let fourth = if neg { 0x80000000 } else { cx.rng.randrange_to(q.goods) };
            let any = cx.rng.randrange_to(q.goods);
            [if neg { M32 } else { 0 }, 0, q.goods - 1, q.goods, fourth, any][e] & M32
        }
        "city-unit-type" => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[1., 1., 8.]);
            let any = cx.rng.randrange_to(q.types);
            [0, q.types - 1, any][e]
        }
        "city-neighbor" => {
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 1., 12.]);
            // One of the city's 21 tiles (0 its own), as the game's callers pass.
            let any = cx.rng.randrange(1, 21);
            [0, 1, 8, 20, 19, 10, 5, any][e]
        }
        // city-player
        _ => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 8.]);
            // A player, or none (-1).
            let (a, b) = (cx.rng.randrange_to(32), cx.rng.randrange_to(32));
            let own = cx.rng.choice(&q.owners);
            [M32, 0, 31, 1, a, b, own][e]
        }
    };
    Ok(Val::Int(v))
}

/// A city screen needs a world even when none of the function's inputs names a city. Do not store that
/// prerequisite in an unused game global, whose real value the range check also checks.
fn city_world(p: &mut Phase) -> Result<(), GenError> {
    if p.cx.ctx.get::<CityQuery>().is_none() {
        make_world(p.cx, None, false)?;
    }
    Ok(())
}

pub fn module() -> Module {
    let worlds = CITY_WORLDS.len() as i64;
    Module {
        name: "city_queries",
        kinds: vec![
            KindDecl::new("city-world", worlds).guests(TABLE_GUEST).wide(),
            KindDecl::new("city-world-units", worlds).guests(BOTH_GUESTS).wide(),
            KindDecl::new("city-building", BUILDING_EDGES).wide(),
            KindDecl::new("city-building-or-none", BUILDING_EDGES + 1).wide(),
            KindDecl::new("city-resource", RESOURCE_EDGES).wide(),
            KindDecl::new("city-unit-type", TYPE_EDGES).wide(),
            KindDecl::new("city-neighbor", NEIGHBOR_EDGES).wide(),
            KindDecl::new("city-unbuilt", 1).wide(),
            KindDecl::new("city-at-x", 2).guests(TABLE_GUEST).wide(),
            KindDecl::new("city-at-y", 2).wide(),
            KindDecl::new("city-player", PLAYER_EDGES).wide(),
            KindDecl::new("city-bitmap", 1).wide(),
            KindDecl::new("city-hash", worlds).guests(TABLE_GUEST).wide(),
            KindDecl::new("city-bit", BIT_EDGES).wide(),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        hooks: vec![Hook {
            slot: "city_world",
            when: |_, bases| bases.iter().any(|b| matches!(*b, "city-form" | "city-form-lists" | "city-form-closing" | "city-form-lists-unopened" | "city-form-lists-any-units" | "city-form-unit-art" | "city-draw-city" | "city-draw-units-city" | "city-form-unit-type" | "city-form-at-global-lists" | "city-form-near-corner")) || bases.contains(&"city-hud") || bases.iter().any(|b| b.starts_with("wonders-") || b.starts_with("spaceship-screen") || b.starts_with("spaceship-part")),
            run: city_world,
        }],
        ..Module::default()
    }
}
