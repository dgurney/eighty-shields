//! The worlds over a phase-player's: what its government, plague, diplomacy, deals, units, attitude,
//! espionage and the value of a deal read.

use civ3_gen::state::Placed;
use super::*;
use civ3_gen::harness::M32;
use civ3_gen_checks::{invariants, real_biq};
use civ3_gen_rules::biq::{FLAVOR_RELATIONS, FLAVOR_SIZE};
use civ3_gen_units::ljust;
use civ3_gen_world::world;

// What its government reads (#195): the GOVT records' resettlement and tech, the scenario's count of them and
// the RULE's golden age, the player's mobilization, weariness by player, at_war, treaties, relations (the 14th
// by player), scientific age and turns of a lost capital, its vtable's best government, the airbases' list and
// its objects (unit_commands').
pub const GOV_RESETTLE: i64 = 0x28;
pub const GOV_TECH: i64 = 0x1B8;
pub const SCENARIO_GOVERNMENTS: i64 = 0x8A0;
pub const RULES_GOLDEN_AGE: i64 = 0x3CDC + 0x124;
pub const PLAYER_WEARINESS: i64 = 0xCB0;
pub const PLAYER_AT_WAR: i64 = 0xD30;
pub const PLAYER_TREATIES: i64 = 0xF30;
pub const PLAYER_15D0: i64 = 0x15D0;
pub const PLAYER_15D4: i64 = 0x15D4;
pub const PLAYER_CAPITAL_LOSS: i64 = 0x15C8;
pub const PLAYER_BEST_GOVERNMENT: i64 = 0x1C;
pub const AIRBASES: i64 = 4;
pub const AIRBASE_SIZE: i64 = 0x34;
pub const AIRBASE_OWNER: i64 = 0x2C;
// The PRTO abilities of an army and of invisibility, which have the war weariness's queries of a unit walk the
// stacks of its tile and those around (random in the map-world) without end: the world's types seldom have them.
pub const TYPE_ABILITIES: i64 = 0x88;
pub const ARMY_INVISIBLE: i64 = 1 << 0x12 | 1 << 7;
// A city's animation of the plague (world_turn.cpp, plague_animation).
pub const PLAGUE_ANIMATION: i64 = 0xB;
// What the world's turn reads (#196): the GAME section's plague fields (by their offsets in game_setup_plague:
// whether permitted, the earliest start, the variation, duration, strength, grace period, most occurrences and
// the variation drawn), the game's plague (its occurrences and its dates' years), a city's plague (city.h's
// CityCtpg) and animation, and the map's vtable of its tile lookups and a resource's site.
pub const SETUP_PERMIT: i64 = 0x104;
pub const SETUP_FIELDS: i64 = 0x105;
pub const GAME_OCCURRENCES: i64 = 0x400;
pub const GAME_START_YEAR: i64 = 0x408 + 0x68;
pub const GAME_CHECKED_YEAR: i64 = 0x478 + 0x68;
pub const CITY_INFECTED: i64 = 0x3B0;
pub const CITY_LOSSES: i64 = 0x3B4;
pub const CITY_ANIMATION: i64 = 0xA4;
pub const GAME_OFFLINE_MP: i64 = 0x339;
pub const GAME_PBEM: i64 = 0x15C;
pub const GAME_HOTSEAT_PLAYER: i64 = 0x158;
pub const GAME_MASTER_PASSWORD: i64 = 0x15D;
pub const PLAYER_PASSWORD: i64 = 0x1204;
pub const GAME_DATE_UNIT: i64 = 0x370 + 0x5C;
pub const GAME_DATE_YEAR: i64 = 0x370 + 0x68;
pub const GAME_UNKNOWN_040: i64 = 0x40;
pub const TILE_STAGE: i64 = 0x34;
pub const TILE_TERRAIN_FLAGS: i64 = 0x2C;
pub const MAP_VTABLE_SLOTS: i64 = 0x21;
pub const MAP_TILE_XY: i64 = 0x30;
pub const MAP_TILE_UNCHECKED: i64 = 0x34;
pub const MAP_RESOURCE_SITE: i64 = 0x44;
// The terrain's fixes (map::fix_terrain), which a change of a tile's base terrain calls.
pub const MAP_FIX_TERRAIN: i64 = 0x80;
// And the resources: a tile's resource and unit, the GOOD records' chance of running out and tech, and the map's
// count of each.
pub const TILE_RESOURCE: i64 = 0x08;
pub const TILE_UNIT: i64 = 0x0C;
pub const GOOD_CHANCE: i64 = 0x44;
pub const GOOD_TECH: i64 = 0x4C;
pub const MAP_RESOURCE_COUNTS: i64 = 0x14C;
// The diplomacy's fields (player.h): embassies, spies, alliances and embargoes by player, the cities by landmass
// and the resources traded; the TECH flags that allow a treaty or a trade.
pub const PLAYER_EMBASSY: i64 = 0xD50;
pub const PLAYER_SPY: i64 = 0xD70;
pub const PLAYER_ALLIANCES: i64 = 0xFB0;
pub const PLAYER_EMBARGOES: i64 = 0x1030;
pub const PLAYER_LANDMASSES: i64 = 0x19C;
pub const PLAYER_CITIES_ON_LANDMASS: i64 = 0x1610;
pub const PLAYER_TRADES: i64 = 0x1614;
pub const TRADE_BY_GOOD: i64 = 0x60;
pub const DIPLOMACY_FLAGS: [i64; 6] = [0x100, 0x200, 0x400, 0x800, 0x8000, 0x10000];
// The deals' (civ3/game/diplomacy_deals.cpp): a player's lists of deals by other player (TripleList, 0x10 bytes)
// and its spare resources by GOOD record; relations' second field; the TripleList's fields and its nodes' (0x18
// bytes: a vtable, three dwords, the next and the previous); the kinds of items, whose last is 10, and the edges
// of the kinds and sub-kinds.
pub const PLAYER_LISTS: i64 = 0x161C;
pub const PLAYER_SPARE: i64 = 0x1618;
pub const RELATION_BROKEN: i64 = 0x04;
pub const PLAYER_HOTSEAT_OFFERS: i64 = 0x1CD0;
pub const PLAYER_LISTS_1ED0: i64 = 0x1ED0;
pub const LIST_SIZE: i64 = 0x10;
pub const NODE_SIZE: i64 = 0x18;
pub const DEAL_KINDS: i64 = 11;
pub const DEAL_KIND_EDGES: i64 = 2;
pub const DEAL_SUB_EDGES: i64 = 2;
pub const DEAL_GOOD_EDGES: i64 = 1;
// What the review of a player's units reads (player_turn.cpp): the units' fields, their vtable's slots 0x44 (an
// upgrade) and 0x68 (clear_orders), their types' AI strategies, the cities' slots 0x1c, 0x24 and 0x5c, the
// player's units by strategy (offence and naval power) and cities, the game's preferences, and the map's
// continents.
pub const FULL_UNIT_SIZE: i64 = 0x404;
pub const UNIT_ID: i64 = 0x20;
pub const UNIT_STATUS: i64 = 0x48;
pub const UNIT_STATE: i64 = 0x64;
pub const UNIT_AUTOMATED: i64 = 0x68;
pub const UNIT_ESCORTEE: i64 = 0x1C4;
pub const UNIT_UPGRADE_SLOT: i64 = 0x44;
pub const UNIT_CLEAR_ORDERS_SLOT: i64 = 0x68;
pub const FULL_UNIT_SLOTS: i64 = 0x70 / 4;
pub const TYPE_STRATEGIES: i64 = 0x8C;
/// The AI player's functions that read more of the reviewer's units (ai_player.cpp).
pub const UNIT_READERS: &[&str] =
    &["player_best_target_city", "player_weakest_target_city", "player_recompute_landmasses", "player_unit_to_disband", "player_run_unit_orders"];
pub const STRATEGY_CHOICES: [i64; 9] = [0, 1, 2, 3, 0x100, 0x400, 0x800, 0x20000, 0x101];
pub const CITY_UNIT_TYPE_SLOT: i64 = 0x24;
pub const PLAYER_UNITS_BY_STRATEGY: i64 = 0x108;
pub const PLAYER_CITY_COUNT: i64 = 0x194;
pub const PLAYER_SCIENCE_RATE: i64 = 0x1A8;
pub const GAME_PREFERENCES: i64 = 0x20;
pub const CONTINENT_SIZE: i64 = 0x28;
pub const CONTINENT_TILES: i64 = 0x24;
pub const CONTINENTS: i64 = 13;
pub const CIV_FULL_SLOTS: i64 = 9;
pub const CIV_AGGRESSION: i64 = 0x20;
pub const PLAYER_RACE: i64 = 0x20;
// A civilization's vtable's slot of its leader's title, which player_leader_title asks where the
// leader has no custom name.
pub const CIV_LEADER_TITLE: i64 = 0x14;
pub const PLAYER_B30: i64 = 0xB30;
pub const PLAYER_DB0: i64 = 0xDB0;
// What the AI's attitude and war plans read beyond that (attitude.cpp): the player's waits and grudges, its fields
// by name with the globals the original reads them at, the RACE records' culture group, shunned and favourite
// governments and flavours, the scenario's flavours, and the game's players by power rank and its 0x144.
pub const PLAYER_BB0: i64 = 0xBB0;
pub const PLAYER_C30: i64 = 0xC30;
pub const CIV_CULTURE_GROUP: i64 = 0x90C;
pub const CIV_SHUNNED: i64 = 0x920;
pub const CIV_FLAVOURS: i64 = 0x960;
/// A TECH record's flavours, a bit per flavour (biq::Tech).
pub const TECH_FLAVOURS: i64 = 0x6C;
/// A read record's format: the file's, any but 0, which the reader makes 3 (biq_civilization_read,
/// civ3/game/biq/civilization.cpp).
pub const CIV_FORMAT: i64 = 0x964;
pub const CIV_LEADER_GENDER: i64 = 0x910;
pub const CIV_TEXTS: [(i64, [&[u8]; 2]); 5] =
    [(0x1C, [b"Caesar", b"Cleopatra"]), (0x3C, [b"Emperor", b"Queen"]), (0x74, [b"Roman", b"Egyptian"]), (0x9C, [b"Rome", b"Egypt"]), (0xC4, [b"Romans", b"Egyptians"])];
pub const SCENARIO_FLAVORS: i64 = 0x3E2C;
pub const GAME_BY_RANK: i64 = 0xBC;
pub const GAME_UNKNOWN_144: i64 = 0x144;
// What espionage reads (espionage_missions.cpp): the scenario's ESPN records (0xec bytes: performed_by, base_cost)
// and CULT records (0x5c bytes: the propaganda chance), the GOVT records' immunity and levels, the player's
// espionage objects and fields by name with the globals the original reads them at, the game's people, and the
// distance find_nearest_city leaves.
pub const SCENARIO_ESPIONAGE: i64 = 0xBC0;
pub const ESPN_SIZE: i64 = 0xEC;
pub const SCENARIO_EXPERIENCE: i64 = 0xBC4;
pub const EXPR_SIZE: i64 = 0x2C;
pub const EXPR_BASE_HIT_POINTS: i64 = 0x24;
pub const ESPN_PERFORMED_BY: i64 = 0xE4;
pub const ESPN_BASE_COST: i64 = 0xE8;
pub const SCENARIO_CULTURES: i64 = 0xBB4;
pub const CULT_SIZE: i64 = 0x5C;
pub const CULT_PROPAGANDA: i64 = 0x44;
pub const CULTS: i64 = 6;
pub const ESPNS: i64 = 9;
pub const GOV_IMMUNE_TO: i64 = 0x190;
pub const GOV_DIPLOMAT_LEVEL: i64 = 0x194;
pub const GOV_SPY_LEVEL: i64 = 0x198;
pub const GOV_RELATIONS: i64 = 0x19C;
pub const PLAYER_ESPIONAGE: i64 = 0x1848;
pub const ESPIONAGE_SIZE: i64 = 0x3C;
pub const PLAYER_LEADER_TITLE: i64 = 0x111C;
pub const GAME_HUMAN_PLAYERS: i64 = 0x64;
// What the AI's value of a deal reads (#205): the BLDG and PRTO records' techs, a player's cities by landmass,
// count of techs, power rank, capital, resources it may trade, relations 1 to 3 and 13 toward the others, the
// game's highest player (last_player), and the distance the nearest city's search leaves.
pub const BUILDING_TECH: i64 = 0xDC;
pub const TYPE_TECH: i64 = 0x74;
pub const BUILDING_FLAVOURS: i64 = 0x100;
pub const TYPE_AVAILABLE_TO: i64 = 0x90;
pub const DEALER_RELATIONS: [i64; 4] = [1, 2, 3, 13];

/// The bytes of a reviewer world's block of n units.
pub fn reviewer_size(n: i64) -> i64 {
    4 * FULL_UNIT_SLOTS + FULL_UNIT_SIZE * n + 8 * uq::capacity(n) + CONTINENT_SIZE * CONTINENTS
}

/// What the review of a phase-reviewer's units reads (the module's doc): a unit list of units (up to their armies'
/// fields), mostly the player's, with a vtable of callbacks, in states, statuses and escorts of their own; its types'
/// AI strategies; the cities' slots that name a unit type or a count; the player's units by strategy and cities, and
/// its rates; the game's preferences; and the map's continents, as many as the stubs' small results reach.
pub fn reviewer_world(cx: &mut Cx, k: i64, player: i64, base: i64, n: i64) -> R<()> {
    let q = query(cx.ctx).clone();
    // One block at `base`, of n units: the vtable, the units, the list's slots and the continents.
    let at_units = 4 * FULL_UNIT_SLOTS;
    let at_slots = at_units + FULL_UNIT_SIZE * n;
    let at_continents = at_slots + 8 * uq::capacity(n);
    let mut block = Sparse::new(reviewer_size(n) as usize);
    let mut words: Vec<i64> = (0..FULL_UNIT_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(UNIT_UPGRADE_SLOT / 4) as usize] = cx.guests["thiscall0"].entry();
    words[(UNIT_CLEAR_ORDERS_SLOT / 4) as usize] = cx.guests["thiscall0"].entry();
    // The AI player's functions that weigh its units (ai_player.cpp) read more of them: their race and experience,
    // and for the standing orders the unit's turn (0x54) and a pass of its orders (0x58).
    let weighs = UNIT_READERS.contains(&cx.ctx.function.as_str());
    if weighs {
        words[0x54 / 4] = cx.guests["thiscall0"].entry();
        words[0x58 / 4] = cx.guests["thiscall1"].entry();
    }
    block.put(0, &le_words(words));
    // A unit's despawn reads its race too, of a disbanded unit (unit_despawn's race_player, 0x005bbcd3).
    let raced = weighs || cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::DESPAWN_COPY);
    let types = q.types.max(1);
    let rng = &mut *cx.rng;
    for i in 0..n {
        let u = at_units + FULL_UNIT_SIZE * i;
        for (off, width, v) in world::UNIT_INIT {
            block.put_le((u + off) as usize, v, width as usize);
        }
        let at = |off: i64| (u + off) as usize;
        block.put_u32(at(0), base);
        block.put_u32(at(UNIT_ID), i);
        block.put_u32(at(UNIT_ID + 4), q.x + rng.randrange(-1, 2));
        block.put_u32(at(UNIT_ID + 8), q.y + rng.randrange(-1, 2));
        let owner = if rng.random() < 0.8 { k } else { rng.randrange_to(cq::PLAYERS) };
        block.put_u32(at(UNIT_OWNER), owner);
        let unit_type = rng.randrange_to(types);
        block.put_u32(at(UNIT_TYPE), unit_type);
        let status = rng.getrandbits(32) & rng.choice(&[0, 0x80, 0x100, 0x180]);
        block.put_u32(at(UNIT_STATUS), status);
        block.put_u32(at(UNIT_CONTAINER), -1);
        block.put_u32(at(UNIT_STATE), rng.choice(&[0, 1, 1, 0xF, 0xF, 2, 0x10, 0x11]));
        block.put(at(UNIT_AUTOMATED), &[rng.choice(&[0u8, 0, 1])]);
        block.put_u32(at(UNIT_ESCORTEE), rng.choice(&[-1, -1, 0, 1]));
        if raced {
            // Its race, its owner's mostly (a unit of another's is a captured or a converted one's).
            let owner_race = read32(cx.st, cx.places["players"] + cq::PLAYER_SIZE * owner + 0x20);
            let race = if rng.random() < 0.9 { owner_race } else { rng.randrange_to(2) };
            block.put_u32(at(0x38), race);
        }
        if weighs {
            // And its experience, an EXPR record's index (the game has four), which a unit's hit points read.
            block.put_u32(at(0x44), rng.randrange_to(4));
        }
        block.put_u32((at_slots + 8 * i) as usize, -1);
        block.put_u32((at_slots + 8 * i + 4) as usize, base + u + UNIT_ITEM);
    }
    for i in 0..CONTINENTS {
        block.put_u32((at_continents + CONTINENT_SIZE * i + CONTINENT_TILES) as usize, rng.choice(&[0, 20, 21, 100]));
    }
    block.put((at_slots + 8 * n) as usize, &uq::spare_slots(n));
    cx.st.write_sparse(base, &block);
    let list = cx.places["unit_list"];
    cx.st.write32(list + LIST_SLOTS, base + at_slots);
    cx.st.write32(list + LIST_LAST, n - 1);
    uq::list_room(cx.st, list, n);
    if let Some(&at) = cx.places.get("map_continents") {
        cx.st.write32(at, base + at_continents);
    }
    if q.types_at != 0 {
        for i in 0..q.types {
            let v = cx.rng.choice(&STRATEGY_CHOICES);
            cx.st.write32(q.types_at + TYPE_SIZE * i + TYPE_STRATEGIES, v);
            if matches!(cx.ctx.function.as_str(), "player_unit_to_disband" | "player_run_unit_orders") {
                // Its strategies, one of the 18 (of the units it weighs) or two, and its moves, one to three as
                // the land units' are: what the choice of a unit to disband and the standing orders read.
                let one = 1 << cx.rng.randrange_to(18);
                let two = one | 1 << cx.rng.randrange_to(18);
                let v = cx.rng.choice(&[one, one, two]);
                cx.st.write32(q.types_at + TYPE_SIZE * i + TYPE_STRATEGIES, v);
                let moves = cx.rng.choice(&[1, 1, 2, 3]);
                cx.st.write32(q.types_at + TYPE_SIZE * i + 0x70, moves);
            }
        }
        if matches!(cx.ctx.function.as_str(), "player_unit_to_disband" | "player_run_unit_orders") {
            // The units' moves used this turn, in thirds: none, some, or all of a unit of one move.
            for i in 0..n {
                let used = cx.rng.choice(&[0, 0, 1, 3]);
                cx.st.write32(base + at_units + FULL_UNIT_SIZE * i + 0x50, used);
            }
        }
    }
    let (city_vtable, civ, civ_count, has_trait, free_tech) = {
        let t = turn(cx.ctx);
        (t.city_vtable, t.civ, t.civ_count, t.civ_has_trait, t.civ_free_tech)
    };
    // Its best attacker (a type of the world's first three, or none) and the defenders it wants (city.h's slots 0x1c
    // and 0x5c).
    cx.st.write32(city_vtable + 0x1C, cx.guests["thiscall0_type"].entry());
    if cx.ctx.function == "player_unit_to_disband" {
        // And its best defender (slot 0x20), which the choice of a unit to disband weighs its defenders by.
        cx.st.write32(city_vtable + 0x20, cx.guests["thiscall2_type"].entry());
    }
    cx.st.write32(city_vtable + 0x5C, cx.guests["city_defenders_wanted"].entry());
    // Its slot 0x24 names a unit type of the world's, or none.
    cx.st.write32(city_vtable + CITY_UNIT_TYPE_SLOT, cx.guests["city_unit_type_choice"].entry());
    let v = cx.rng.choice(&[0, 1, 2, 5, 9]);
    cx.st.write_le(player + PLAYER_UNITS_BY_STRATEGY, v, 2);
    let v = cx.rng.choice(&[0, 1, 2, 5, 9]);
    cx.st.write_le(player + PLAYER_UNITS_BY_STRATEGY + 16, v, 2);
    let v = cx.rng.choice(&[0, 1, 4, 8]);
    cx.st.write32(player + PLAYER_CITY_COUNT, v);
    let v = cx.rng.choice(&[3, 5, 7]);
    cx.st.write32(player + PLAYER_TAX_RATE, v);
    let v = cx.rng.choice(&[3, 5, 7]);
    cx.st.write32(player + PLAYER_SCIENCE_RATE, v);
    // The meetings' world: people among the others (the AI mostly not one), its contact with most of them and no wait,
    // threats' sums near the bound of 0x200 now and then, and a hotseat game now and then.
    let mut humans = 0;
    for j in 0..cq::PLAYERS {
        if j != k && cx.rng.random() < 0.6 {
            humans |= 1 << j;
        }
    }
    if cx.rng.random() < 0.1 {
        humans |= 1 << k;
    }
    let game = cx.places["game"];
    cx.st.write32(game + GAME_HUMANS, humans);
    let v = cx.rng.choice(&[0u8, 0, 0, 1]);
    cx.st.write(game + GAME_OFFLINE_MP, &[v]);
    // Its contact with each is the other's with it (invariants::relations).
    let row: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[1, 1, 1, 0, 0x21, 3, 5, 0x11])).collect();
    let rng = &mut *cx.rng;
    invariants::row_both_ways(cx.st, cx.places["players"], k as usize, PLAYER_CONTACT, &row, &mut || rng.choice(&[0, 0, 0x20, 8]), invariants::CONTACT, 4);
    for j in 0..32 {
        let v = cx.rng.choice(&[0, 0, 0, 1, 0x20]);
        cx.st.write32(player + PLAYER_B30 + 4 * j, v);
        let v = cx.rng.choice(&[0, 0, 0x1F0, 0x1FF, 0x200, 0x60]);
        cx.st.write32(player + PLAYER_DB0 + 4 * j, v);
    }
    // The civilizations' vtable with its effective aggression (slot 0x20), the player's race the world's first
    // civilization (1). And its free techs (slot 0x1c), which a player's start asks, as the world's vtable before has
    // them.
    let mut words = vec![has_trait];
    words.extend((1..CIV_FULL_SLOTS).map(|_| cx.rng.getrandbits(32)));
    words[(CIV_AGGRESSION / 4) as usize] = cx.guests["civ_aggression"].entry();
    if free_tech != 0 {
        words[(CIV_FREE_TECH / 4) as usize] = free_tech;
    }
    let civ_vtable = place(cx, &le_words(words))?;
    for i in 0..civ_count {
        cx.st.write32(civ + CIV_SIZE * i, civ_vtable);
    }
    cx.st.write32(player + PLAYER_RACE, 1);
    let v = world::preferences(cx.rng, &world::PREFERENCE_BITS);
    cx.st.write32(game + GAME_PREFERENCES, v);
    Ok(())
}

/// What the AI's negotiations read beyond the attitude (ai_diplomacy.cpp): the vtable of the nodes that they add to
/// their deals' lists, whose deletion (as the lists are emptied) is a callback, as the game's is its node's
/// destructor; the network's pending deal, with its two lists empty or of a few items as the game leaves them (a flag
/// that a deal waits), and the game setup's playable civilizations and their alliances (of the world's races,
/// alliances 0 to 2).
pub fn negotiations_world(cx: &mut Cx) -> R<()> {
    if let Some(&at) = cx.places.get("triple_node_vtable") {
        cx.st.write32(at, cx.guests["thiscall1"].entry());
    }
    // The resources the players can import of each other before none is left that the other lacks, which the trades'
    // loops end at.
    let v = cx.rng.choice(&[0, 1, 2, 4, 8]);
    cx.st.write32(IMPORTS_LEFT, v);
    cx.st.write32(IMPORTS_MARK_AT, IMPORTS_MARK);
    if let Some(&pending) = cx.places.get("mp_pending_deal") {
        let v = cx.rng.choice(&[0u8, 0, 1]);
        cx.st.write(pending, &[v]);
        for at in [0x14, 0x24] {
            let word = cx.rng.getrandbits(32);
            cx.st.write(pending + at, &le_words([word, 0, 0, 0]));
        }
    }
    game_setup_list(cx)
}

/// The game setup's playable civilizations and their alliances (of the world's races, alliances 0 to 2), a count with
/// its arrays.
pub fn game_setup_list(cx: &mut Cx) -> R<()> {
    if let Some(&setup) = cx.places.get("game_setup") {
        let n = cx.rng.choice(&[0, 1, 2, 3, 3]);
        let civs: Vec<i64> = (0..n).map(|_| cx.rng.randrange(1, CIVS)).collect();
        let bytes = if civs.is_empty() { vec![0; 4] } else { le_words(civs) };
        let civs = place(cx, &bytes)?;
        let bytes = choice_bytes(cx.rng, 4, &[0, 1, 2], n.max(1) as usize);
        let alliances = place(cx, &bytes)?;
        cx.st.write(setup + 8, &le_words([civs, alliances, n]));
    }
    Ok(())
}

/// The scenario's flavours as its reader leaves them (biq's FLAV object): up to 7, each with a relation to every
/// one, a value up to 100, which the affinities read without checks.
pub fn game_flavors(cx: &mut Cx) -> R<i64> {
    let n = cx.rng.choice(&[0, 3, 7, 7]);
    let first = cx.lay.place(cx.rng, FLAVOR_SIZE * n.max(1), 0)?;
    for i in 0..n {
        let bytes = choice_bytes(cx.rng, 4, &[0, 25, 50, 75, 100], n.max(1) as usize);
        let rel = place(cx, &bytes)?;
        let mut flav = vec![0u8; FLAVOR_SIZE as usize];
        flav[0..4].copy_from_slice(&1u32.to_le_bytes());
        flav[0x104..0x108].copy_from_slice(&(n as u32).to_le_bytes());
        flav[FLAVOR_RELATIONS + 4..FLAVOR_RELATIONS + 16].copy_from_slice(&le_words([rel, rel + 4 * n, rel + 4 * n]));
        cx.st.write(first + FLAVOR_SIZE * i, &flav);
    }
    let end = first + FLAVOR_SIZE * n;
    let word = cx.rng.getrandbits(32);
    place(cx, &le_words([word, 1, n, 0, first, end, end]))
}

/// What the AI's tech proposals weigh (ai_diplomacy.cpp's propose_tech): the scenario's flavours (game_flavors), and
/// the flavours of the TECH records and the civilizations that the world leaves unset, a bit per flavour of the
/// seven (the reader's old formats keep seven: biq::Tech's and biq::Civilization's old_flavours), any of which the
/// editor gives a record. The affinity reads only the bits below the flavours' count.
pub fn proposal_flavours(cx: &mut Cx) -> R<()> {
    if let Some(&s) = cx.places.get("scenario") {
        let flavors = game_flavors(cx)?;
        cx.st.write32(s + SCENARIO_FLAVORS, flavors);
    }
    let (records, count, civs, civ_count) = {
        let t = turn(cx.ctx);
        (t.tech_records, t.tech_records_count, t.civ, t.civ_count)
    };
    let records = (0..count).map(|t| records + TECH_SIZE * t + TECH_FLAVOURS);
    let civs = (0..civ_count).map(|i| civs + CIV_SIZE * i + CIV_FLAVOURS);
    for at in records.chain(civs).collect::<Vec<_>>() {
        if at != 0 && cx.st.read_written(at, 4).is_none() {
            let one = 1 << cx.rng.randrange_to(7);
            let some = cx.rng.getrandbits(7);
            let v = cx.rng.choice(&[0, one, some]);
            cx.st.write32(at, v);
        }
    }
    Ok(())
}

/// What the AI's attitude and war plans read of a phase-negotiator's world beyond a reviewer's (the module's doc): the
/// players' relations (small, now and then large), waits, grudges, cultures, power ranks and points, city counts,
/// units by strategy and races, by player and at their named globals; three RACE records with the aggression's
/// callback, culture groups, favourite and shunned governments and flavours; the units' races; the game's players by
/// rank and its 0x144; and the scenario's flavours (game_flavors).
pub fn negotiator_world(cx: &mut Cx, k: i64, units: &[i64]) -> R<()> {
    let players = cx.places["players"];
    let scenario = cx.places.get("scenario").copied();
    // Of the GOVT records the world has (government_world's count, which the governments index: invariants::players).
    let govs = match scenario.and_then(|s| cx.st.read_word32(s + SCENARIO_GOVERNMENTS)) {
        Some(v) => GOVS.min(v),
        None => GOVS,
    };
    let first_four: Vec<usize> = (0..cq::PLAYERS as usize).collect();
    // Contact both ways (invariants::relations), the other bits each side's.
    let contacts = invariants::contacts(cx.rng, &mut |rng| rng.choice(&[0, 0, 8, 0x10, 0x20, 0x30]), 5. / 8., invariants::PLAYERS);
    invariants::toward(cx.st, players, PLAYER_CONTACT, &contacts, &first_four, 4);
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        let mut rows = Vec::with_capacity(4 * 32 * 19);
        for _ in 0..32 * 19 {
            let v = if cx.rng.random() < 0.97 { cx.rng.choice(&[0, 0, 0, 1, 1, 2, 3, 5, 9, 10, 11, 17, 20]) } else { cx.rng.choice(&[1000, 100000, 492795]) };
            rows.extend_from_slice(&(v as i32).to_le_bytes());
        }
        cx.st.write(base + PLAYER_RELATIONS, &rows);
        if let Some(&g) = cx.places.get("players_relations") {
            cx.st.write(g + cq::PLAYER_SIZE * j, &rows);
        }
        for off in [PLAYER_BB0, PLAYER_C30] {
            let bytes = choice_bytes(cx.rng, 4, &[0, 0, 0, 1, 3, 4, 5, 6, 20], 32);
            cx.st.write(base + off, &bytes);
        }
        // Its cities, never a negative count, and of the others one at least: a rival whose peace the AI weighs has
        // cities, the sum of both players' divides it.
        let race = cx.rng.randrange(1, 3);
        let unknown_24 = cx.rng.choice(&[0, 1, 27, 30, 31, 31]);
        let unknown_28 = cx.rng.choice(&[0, 10, 100, 1000, 30000]);
        let cities: &[i64] = if j == k { &[0, 1, 3, 8] } else { &[1, 3, 8] };
        let city_count = cx.rng.choice(cities);
        let government = cx.rng.randrange_to(govs);
        let culture = cx.rng.choice(&[0, 1, 50, 100, 201, 5000]);
        for (off, named, extra, v) in [
            (0x20, "players_race", 0, race),
            (0x24, "players_unknown_24", 0, unknown_24),
            (0x28, "players_unknown_28", 0, unknown_28),
            (0x194, "players_city_count", 0, city_count),
            (0xA0, "players_government", 0, government),
            (0x181C + 0x20, "players_culture", 0x20, culture),
        ] {
            cx.st.write32(base + off, v);
            if let Some(&g) = cx.places.get(named) {
                cx.st.write32(g + extra + cq::PLAYER_SIZE * j, v);
            }
        }
        let strength = choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5, 9], 2);
        cx.st.write(base + PLAYER_UNITS_BY_STRATEGY, &strength);
        if let Some(&g) = cx.places.get("players_units_by_strategy") {
            cx.st.write(g + cq::PLAYER_SIZE * j, &strength);
        }
        let contact = le_words(contacts[j as usize].iter().copied());
        cx.st.write(base + PLAYER_CONTACT, &contact);
        if let Some(&g) = cx.places.get("players_contact") {
            cx.st.write(g + cq::PLAYER_SIZE * j, &contact);
        }
        let mut embargoes = Vec::with_capacity(32);
        for _ in 0..32 {
            let bit = 1 << cx.rng.randrange(1, 5);
            let some = cx.rng.getrandbits(16) & !1;
            embargoes.push(cx.rng.choice(&[0, 0, 0, bit, some]));
        }
        let embargoes = le_words(embargoes);
        cx.st.write(base + PLAYER_EMBARGOES, &embargoes);
        if let Some(&g) = cx.places.get("players_embargoes") {
            cx.st.write(g + cq::PLAYER_SIZE * j, &embargoes);
        }
    }
    // Three RACE records whose vtables answer the aggression (slot 0x20): the barbarians' and two civilizations', the
    // players' races.
    let mut words = vec![cx.guests["civ_has_trait"].entry()];
    words.extend((1..CIV_FULL_SLOTS).map(|_| cx.rng.getrandbits(32)));
    words[(CIV_AGGRESSION / 4) as usize] = cx.guests["civ_aggression"].entry();
    let vtable = place(cx, &le_words(words))?;
    turn(cx.ctx).civ_vtable = vtable;
    let mut civs = vec![0u8; (3 * CIV_SIZE) as usize];
    for i in 0..3 {
        let at = (CIV_SIZE * i) as usize;
        let mut put = |off: i64, v: i64| civs[at + off as usize..at + off as usize + 4].copy_from_slice(&(v as u32).to_le_bytes());
        put(0, vtable);
        put(CIV_CULTURE_GROUP, cx.rng.choice(&[0, 0, 1, -1]));
        put(CIV_SHUNNED, cx.rng.choice(&[-1, 0, 1, 2]));
        put(CIV_SHUNNED + 4, cx.rng.choice(&[-1, 0, 1, 3]));
        put(CIV_FLAVOURS, cx.rng.choice(&[0, 1, 2, 3, 0x41]));
        put(CIV_FORMAT, 3);
    }
    let civs_at = place(cx, &civs)?;
    turn(cx.ctx).civs_at = civs_at;
    // The records and their count.
    uq::scenario_array(cx, "civilizations", civs_at, 3);
    if let Some(s) = scenario {
        let flavors = game_flavors(cx)?;
        cx.st.write32(s + SCENARIO_FLAVORS, flavors);
    }
    for u in units {
        // Its race, its owner's, of the civilizations' records.
        let owner = read32(cx.st, u + UNIT_OWNER);
        let race = if (0..cq::PLAYERS).contains(&owner) { read32(cx.st, players + cq::PLAYER_SIZE * owner + PLAYER_RACE) } else { 1 };
        cx.st.write32(u + UNIT_RACE, race);
    }
    let game = cx.places["game"];
    let ranks: Vec<i64> = (0..32).map(|_| cx.rng.randrange_to(cq::PLAYERS)).collect();
    cx.st.write(game + GAME_BY_RANK, &le_words(ranks));
    players_less_one(cx);
    Ok(())
}

/// What the diplomacy's queries read of a phase-diplomat's world (the module's doc): each player's embassies, spies,
/// wars, treaties, alliances and embargoes by player, with the by-player copies the original reads of another's, its
/// cities on each of the map's landmasses (as many as the map's count gives, which the landmass fields' globals hold)
/// and its resources traded; and the TECH records' flags among those that allow a treaty or a trade.
pub fn diplomacy_world(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx).clone();
    let players = cx.places["players"];
    // As many landmasses as the map's tiles are on (world::world_tile's two), or more.
    let landmasses = cx.rng.choice(&[2, 2, 3]);
    turn(cx.ctx).landmasses = landmasses;
    if let Some(&at) = cx.places.get("map_landmass_count") {
        let by_count = cx.rng.random() < 0.5;
        cx.st.write_le(at, if by_count { landmasses } else { 0 }, 2);
        // Or as its lowest and highest index, the lowest 0 in every game (map.h, landmasses.free_count).
        cx.st.write32(cx.places["map_landmass_free_count"], 0);
        cx.st.write32(cx.places["map_landmass_last"], landmasses - 1);
    }
    let goods = q.goods.max(1);
    let wars = invariants::wars(cx.rng, 1. / 3., invariants::PLAYERS);
    // Include games with few treaties: the AI proposes a pact only where both signers have fewer than two, which dense
    // rows seldom leave.
    let treaty_chance = cx.rng.choice(&[0.0, 0.03, 0.1, 0.4]);
    let treaties = invariants::mutual(cx.rng, &mut |rng| if rng.random() < treaty_chance { rng.choice(&[1, 2, 4, 5, 6]) } else { 0 }, invariants::PLAYERS, 0, None, 0);
    // Early games have few embassies; later games can have all of them. Include both so a rare treaty draw need not also
    // find a rare embassy.
    let embassy_chance = cx.rng.choice(&[0.0, 1. / 3., 1.0]);
    let first_four: Vec<usize> = (0..cq::PLAYERS as usize).collect();
    let war_rows: Vec<Vec<i64>> = wars.iter().map(|r| r.iter().map(|v| *v as i64).collect()).collect();
    invariants::toward(cx.st, players, PLAYER_AT_WAR, &war_rows, &first_four, 1);
    invariants::toward(cx.st, players, PLAYER_TREATIES, &treaties, &first_four, 4);
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        let embassy: Vec<u8> = (0..32).map(|o| u8::from(j != 0 && o != 0 && o != j && cx.rng.random() < embassy_chance)).collect();
        let spy = choice_bytes(cx.rng, 1, &[0, 0, 0, 1], 32);
        let db0 = choice_bytes(cx.rng, 4, &[0, 0, 0x1FF, 0x200, 0x240], 32);
        // Wars and treaties both ways, none with itself (invariants::relations).
        let at_war = &wars[j as usize];
        let treaty = le_words(treaties[j as usize].iter().copied());
        // Alliances and embargoes against each, by the players' bits.
        let bit_row = |rng: &mut Random| -> Vec<u8> {
            let mut words = Vec::with_capacity(32);
            for _ in 0..32 {
                let bit = 1 << rng.randrange_to(cq::PLAYERS);
                words.push(rng.choice(&[0, 0, bit]));
            }
            le_words(words)
        };
        let alliances = bit_row(cx.rng);
        let embargoes = bit_row(cx.rng);
        cx.st.write(base + PLAYER_EMBASSY, &embassy);
        cx.st.write(base + PLAYER_SPY, &spy);
        cx.st.write(base + PLAYER_DB0, &db0);
        cx.st.write(base + PLAYER_AT_WAR, at_war);
        cx.st.write(base + PLAYER_TREATIES, &treaty);
        cx.st.write(base + PLAYER_ALLIANCES, &alliances);
        cx.st.write(base + PLAYER_EMBARGOES, &embargoes);
        for (name, data) in [
            ("players_at_war", &at_war[..]),
            ("players_embassy", &embassy[..]),
            ("players_spy", &spy[..]),
            ("players_alliances", &alliances[..]),
            ("players_embargoes", &embargoes[..]),
        ] {
            if let Some(&g) = cx.places.get(name) {
                cx.st.write(g + cq::PLAYER_SIZE * j, data);
            }
        }
        cx.st.write32(base + PLAYER_LANDMASSES, landmasses);
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 2, 5], landmasses.max(1) as usize);
        let cities = place(cx, &bytes)?;
        cx.st.write32(base + PLAYER_CITIES_ON_LANDMASS, cities);
        if let Some(&g) = cx.places.get("players_cities_on_landmass") {
            cx.st.write32(g + cq::PLAYER_SIZE * j, cities);
        }
        // And a city's id on each landmass (its 0x1608), none or the count now and then (value_world's).
        let count = q.cities.len() as i64;
        let mut ids = Vec::with_capacity(landmasses as usize);
        for _ in 0..landmasses {
            let any = cx.rng.randrange_to(count);
            ids.push(cx.rng.choice(&[-1, count, any]));
        }
        let ids = place(cx, &le_words(ids))?;
        cx.st.write32(base + PLAYER_1608, ids);
        if let Some(&g) = cx.places.get("players_unknown_1608") {
            cx.st.write32(g + cq::PLAYER_SIZE * j, ids);
        }
        let mut trades = vec![0u8; (TRADE_BY_GOOD * goods) as usize];
        for i in 0..goods {
            for o in 0..cq::PLAYERS {
                if cx.rng.random() < 0.15 {
                    trades[(TRADE_BY_GOOD * i + 3 * o) as usize] = 1;
                }
            }
        }
        let at = place(cx, &trades)?;
        cx.st.write32(base + PLAYER_TRADES, at);
    }
    let (count, records) = {
        let t = turn(cx.ctx);
        (t.tech_records_count, t.tech_records)
    };
    if count != 0 {
        let all: i64 = DIPLOMACY_FLAGS.iter().sum();
        for i in 0..count {
            let at = records + TECH_SIZE * i + TECH_FLAGS;
            // Vary the treaty/trade switches without erasing the sampled tech's other abilities, including
            // mobilization.
            let flags = read32(cx.st, at) & !all;
            let v = flags | cx.rng.choice(&[0, 0x100, 0x200, 0x400, 0x800, 0x8000, 0x10000]);
            cx.st.write32(at, v);
        }
    }
    Ok(())
}

/// A real scenario's field of the section, as bytes.
fn real_field(rng: &mut Random, tag: &'static str, off: i64) -> R<Vec<u8>> {
    Ok(le_words([real_biq::field_value(rng, tag, off as usize, 4, true, None)?]))
}

/// The scenario's EXPR records, four as the game has (always 4: Scenario's experience_count), their base hit points
/// as the install's scenarios have them: what a unit's hit points (unit_max_hit_points) read.
pub fn experience_world(cx: &mut Cx) -> R<()> {
    let scenario = cx.places["scenario"];
    let mut recs = Vec::with_capacity(4);
    for _ in 0..4 {
        recs.push(vec![(EXPR_BASE_HIT_POINTS, real_field(cx.rng, "EXPR", EXPR_BASE_HIT_POINTS)?)]);
    }
    let at = uq::place_records(cx, &recs, EXPR_SIZE, "scenario.experience[]")?;
    cx.st.write32(scenario + SCENARIO_EXPERIENCE, at);
    if let Some(at) = ranges::static_field(ranges::record(), "scenario", "experience_count") {
        cx.st.write32(at, 4);
    }
    Ok(())
}

/// What espionage reads of a phase-spy's world (the module's doc), and the espionage object.
pub fn espionage_world(cx: &mut Cx, k: i64, player: i64) -> R<i64> {
    let mut q = query(cx.ctx).clone();
    let scenario = cx.places["scenario"];
    let players = cx.places["players"];
    // The ESPN records' missions and costs and the CULT records' propaganda chances (only those fields, each record's at
    // a place of its own), and the governments' immunity and levels, as the install's scenarios have them, which have 9
    // ESPN and 6 CULT records each.
    let mut recs = Vec::with_capacity(ESPNS as usize);
    for _ in 0..ESPNS {
        let mut bytes = real_field(cx.rng, "ESPN", ESPN_PERFORMED_BY)?;
        bytes.extend_from_slice(&real_field(cx.rng, "ESPN", ESPN_BASE_COST)?);
        recs.push(vec![(ESPN_PERFORMED_BY, bytes)]);
    }
    let at = uq::place_records(cx, &recs, ESPN_SIZE, "scenario.espionage[]")?;
    cx.st.write32(scenario + SCENARIO_ESPIONAGE, at);
    let mut recs = Vec::with_capacity(CULTS as usize);
    for _ in 0..CULTS {
        recs.push(vec![(CULT_PROPAGANDA, real_field(cx.rng, "CULT", CULT_PROPAGANDA)?)]);
    }
    let at = uq::place_records(cx, &recs, CULT_SIZE, "scenario.cultures[]")?;
    cx.st.write32(scenario + SCENARIO_CULTURES, at);
    for (count, n) in [("espionage_count", ESPNS), ("culture_count", CULTS)] {
        if let Some(at) = ranges::static_field(ranges::record(), "scenario", count) {
            cx.st.write32(at, n);
        }
    }
    let governments = turn(cx.ctx).governments;
    for i in 0..GOVS {
        let g = governments + GOV_SIZE * i;
        // Its immunity, none mostly, else any of the missions (an ESPN record's index).
        let any = cx.rng.randrange_to(ESPNS);
        let v = cx.rng.choice(&[-1, -1, -1, any]);
        cx.st.write32(g + GOV_IMMUNE_TO, v);
        for off in [GOV_DIPLOMAT_LEVEL, GOV_SPY_LEVEL] {
            let v = real_biq::field_value(cx.rng, "GOVT", off as usize, 4, true, None)?;
            cx.st.write32(g + off, v);
        }
        // Its relations to each government, whose bribery modifier propaganda reads.
        let mut words = Vec::with_capacity(3 * GOVS as usize);
        for _ in 0..GOVS {
            words.push(0xCDCDCDCD);
            words.push(cx.rng.choice(&[-30, -10, 0, 10, 35]));
            words.push(cx.rng.choice(&[-5, 0, 5]));
        }
        let at = place(cx, &le_words(words))?;
        cx.st.write32(g + GOV_RELATIONS, at);
        cx.st.write32(g + 0x1B0, GOVS);
    }
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        // The spy's owner has culture, which its palace has given it every turn since its first city; another may have
        // none yet.
        let techs = cx.rng.choice(&[0, 3, 10, 40]);
        let unit_count = cx.rng.choice(&[0, 1, 5, 40]);
        let culture = if j == k || cx.rng.random() < 0.97 { cx.rng.choice(&[1, 100, 2000, 30000]) } else { 0 };
        for (off, named, extra, v) in [
            (0x1A0, "players_tech_count", 0, techs),
            (0x18C, "players_unit_count", 0, unit_count),
            (0x20, "players_race", 0, 1),
            (0x181C + 0x20, "players_culture", 0x20, culture),
        ] {
            cx.st.write32(base + off, v);
            if let Some(&g) = cx.places.get(named) {
                cx.st.write32(g + extra + cq::PLAYER_SIZE * j, v);
            }
        }
        // Its leader's title of its own, mostly none (its civilization's then), which a mission's message names.
        let title: &[u8] = if cx.rng.random() < 0.9 { b"" } else { b"Chief" };
        cx.st.write(base + PLAYER_LEADER_TITLE, &ljust(title, 0x18));
    }
    // The spy's owner has gold: the game starts no mission for a player without any. Its treasury is the sum of its two
    // words.
    let gold = cx.rng.choice(&[1, 50, 400, 3000, 30000]);
    let key = cx.rng.choice(&[0, 5, -0x8235, 0x3039]);
    let base = players + cq::PLAYER_SIZE * k;
    cx.st.write32(base + PHASE_GOLD_KEY, key);
    cx.st.write32(cx.places[PHASE_GOLD_KEY_NAMED] + cq::PLAYER_SIZE * k, key);
    cx.st.write32(base + PHASE_GOLD_REST, gold - key);
    cx.st.write32(cx.places[PHASE_GOLD_REST_NAMED] + cq::PLAYER_SIZE * k, gold - key);
    // The cities' names and citizens, whom propaganda courts, as many as their size (a spy caught calls its victim's
    // roll_to_declare_war, through the vtable the phase's world gives every player).
    for (n, a) in q.cities.iter().enumerate() {
        let data = citizens(cx, 4, *a)?;
        cx.st.write(a + CITY_CITIZENS, &data);
        // Its name, which a mission's messages name it by.
        cx.st.write(a + CITY_NAME, &ljust(format!("City {n}").as_bytes(), CITY_NAME_SIZE));
        cx.st.write32(a + cq::CITY_CITIZENS, (last_citizen(&data) + 1).max(1));
    }
    // The others' capitals, which the starts set missions up against: one of the player's own cities that the city list
    // has (invariants::cities), or none for a player without cities, out of the game. A start's target is another that
    // has one (spy-target), as the game offers no other: a world whose cities are all the spy's owner's or the
    // barbarians' gives one that is not its own city another player.
    let listed: Vec<i64> = if q.listed.is_empty() { vec![0] } else { q.listed.clone() };
    if !q.listed.iter().any(|c| {
        let o = q.city_owners[*c as usize];
        o != 0 && o != k
    }) {
        let c = q.listed.iter().copied().find(|c| *c != q.own).expect("another city in the list");
        let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != k).collect();
        let owner = cx.rng.choice(&others);
        q.city_owners[c as usize] = owner;
        cx.st.write(q.cities[c as usize] + cq::CITY_OWNER, &[owner as u8]);
        cx.st.write(q.city_tiles[c as usize] + 0x21, &[owner as u8]);
        let mut owners = q.city_owners.clone();
        owners.sort_unstable();
        owners.dedup();
        q.owners = owners;
    }
    let mut targets: Vec<i64> = q.listed.iter().map(|c| q.city_owners[*c as usize]).filter(|o| *o != 0 && *o != k).collect();
    targets.sort_unstable();
    targets.dedup();
    let bits = cx.places["game"] + cq::GAME_PLAYER_BITS;
    let (owners_now, listed_now) = (q.city_owners.clone(), q.listed.clone());
    cx.ctx.set(q);
    turn(cx.ctx).spy_targets = targets;
    for j in 0..cq::PLAYERS {
        if j != k {
            let own: Vec<i64> = listed_now.iter().copied().filter(|c| owners_now[*c as usize] == j).collect();
            let cap = if own.is_empty() { -1 } else { cx.rng.choice(&own) };
            cq::set_player(cx, j, cq::PLAYER_CAPITAL, cap);
            // The exposure's choice of a player in the game reads its capital unchecked.
            if own.is_empty() && j != 0 {
                let v = read32(cx.st, bits) & !(1 << j);
                cx.st.write32(bits, v);
            }
        }
    }
    let mut spy = vec![listed_now.len() as i64];
    for cid in &listed_now {
        spy.push(*cid);
        spy.push(owners_now[*cid as usize]);
    }
    let at = place(cx, &le_words(spy))?;
    cx.st.write32(SPY_CITIES, at);
    let any = cx.rng.getrandbits(32) & cx.rng.choice(&[0, 0xF, M32]);
    let humans = any | if cx.rng.random() < 0.6 { 1 << k } else { 0 };
    cx.st.write32(cx.places["game"] + GAME_HUMAN_PLAYERS, humans);
    if let Some(at) = cx.places.get("map").map(|m| m + 0x34) {
        let v = cx.rng.randrange_to(WSIZES);
        cx.st.write32(at, v);
    }
    if let Some(&at) = cx.places.get("nearest_city_distance") {
        let v = cx.rng.choice(&[1, 3, 10, 100]);
        cx.st.write32(at, v);
    }
    // The players' civilization (race 0, above), whole: a mission's message names a leader by its title
    // (player_leader_title), its vtable's slot 0x14, and a custom title's gender by the record's leader_gender; a caught
    // spy's victim asks its aggression (slot 0x20).
    let (has_trait, free_tech) = {
        let t = turn(cx.ctx);
        (t.civ_has_trait, t.civ_free_tech)
    };
    let mut words = vec![has_trait];
    words.extend((1..CIV_FULL_SLOTS).map(|_| cx.rng.getrandbits(32)));
    if free_tech != 0 {
        words[(CIV_FREE_TECH / 4) as usize] = free_tech;
    }
    words[(CIV_LEADER_TITLE / 4) as usize] = cx.guests["thiscall0"].entry();
    words[(CIV_AGGRESSION / 4) as usize] = cx.guests["thiscall0"].entry();
    let mut civ = Sparse::new((CIV_SIZE * 2) as usize);
    let vtable = place(cx, &le_words(words))?;
    for i in 0..2 {
        let at = CIV_SIZE * i;
        civ.put_u32(at as usize, vtable);
        let gender = cx.rng.randrange_to(2);
        civ.put_u32((at + CIV_LEADER_GENDER) as usize, gender);
    }
    // The barbarians' record and the civilization's, which the players' race 1 is of, and their count.
    let at = place_sparse(cx, &civ)?;
    scenario_array_named(cx, "civilizations", "scenario_civilization_count", at, 2);
    let kind = cx.rng.choice(&[1, 2]);
    let e = player + PLAYER_ESPIONAGE + ESPIONAGE_SIZE * cx.rng.randrange_to(2);
    let chance = cx.rng.choice(&[0u8, 50, 75, 95, 100]);
    let mission = cx.rng.randrange_to(9);
    let city = cx.rng.choice(&listed);
    let target = cx.rng.randrange_to(cq::PLAYERS);
    let cost = cx.rng.choice(&[0, 10, 100, 1000, 5290]);
    let mut object = le_words([k]);
    object.extend_from_slice(&[chance, 0, 0, 0]);
    object.extend_from_slice(&le_words([mission, kind, city, target, -1, cost]));
    cx.st.write(e + 0x1C, &object);
    Ok(e)
}

/// Nodes of a TripleList of the items (three dwords each), linked both ways, with the vtable: the first, the last and
/// all of them.
pub fn deal_nodes(cx: &mut Cx, vtable: i64, items: &[Item]) -> R<(i64, i64, Vec<i64>)> {
    let mut nodes = Vec::with_capacity(items.len());
    for _ in items {
        nodes.push(cx.lay.place(cx.rng, NODE_SIZE, 0)?);
    }
    for (i, (a, item)) in nodes.iter().zip(items).enumerate() {
        let next = nodes.get(i + 1).copied().unwrap_or(0);
        let previous = if i != 0 { nodes[i - 1] } else { 0 };
        cx.st.write(*a, &le_words([vtable, item.0, item.1, item.2, next, previous]));
    }
    Ok((nodes.first().copied().unwrap_or(0), nodes.last().copied().unwrap_or(0), nodes))
}

pub fn write_list(cx: &mut Cx, at: i64, head: i64, tail: i64, count: i64, vtable: i64) {
    cx.st.write(at, &le_words([vtable, count, head, tail]));
}

/// A deal's item: a kind of those the deals know and a sub-kind that fits it (a deal's making gives no other: its items
/// come from the diplomacy screen's and the AI's offers of what the players have), and an amount.
pub fn deal_item(rng: &mut Random, goods: i64, techs: i64) -> Item {
    let kind = rng.randrange_to(DEAL_KINDS);
    let sub = deal_sub(rng, goods, techs, Some(kind));
    (kind, sub, rng.choice(&[0, 1, 5, 100, -1, 0x7FFFFFFF]))
}

/// A sub-kind for the kind (any where None): a treaty's or gold's, a civilization of the world, a resource or a tech of
/// the scenario's, a city's or a unit's id.
pub fn deal_sub(rng: &mut Random, goods: i64, techs: i64, kind: Option<i64>) -> i64 {
    let kind = match kind {
        Some(k) => k,
        None => rng.randrange_to(DEAL_KINDS),
    };
    match kind {
        0 => rng.choice(&[0, 0, 1, 2]),
        3 | 7 => rng.choice(&[0, 0, 1]),
        // A civilization's: the barbarians make no deals.
        1 | 2 | 4 => rng.randrange(1, cq::PLAYERS),
        5 | 6 => rng.randrange_to(goods.max(1)),
        8 => rng.randrange_to(techs),
        _ => rng.choice(&[0, 1, 2, 3]),
    }
}

/// The least (edge 0) or the most (1) sub-kind of the kind (deal_sub's).
pub fn deal_sub_edge(goods: i64, techs: i64, kind: Option<i64>, edge: usize) -> i64 {
    match kind {
        Some(1 | 2 | 4) => [1, cq::PLAYERS - 1][edge],
        Some(5 | 6) => [0, goods.max(1) - 1][edge],
        Some(8) => [0, techs - 1][edge],
        Some(0) => [0, 2][edge],
        Some(3 | 7) => [0, 1][edge],
        _ => [0, 3][edge],
    }
}

/// What the deals read of a phase-dealer's world (the module's doc): each player's lists of deals with each other, now
/// and then of the same deals both ways, as a deal leaves them, with the by-player copies that the original reads of
/// another's, and its lists at 0x1cd0 and 0x1ed0 by player, empty; the resources traded and spare, the second relation,
/// the GOOD records' techs and the game's mask of who knows them, and a TripleList's node vtable whose deletion is a
/// callback.
pub fn dealer_world(cx: &mut Cx, k: i64) -> R<()> {
    let thiscall1 = cx.guests["thiscall1"].entry();
    let vtable = place(cx, &le_words([thiscall1]))?;
    let goods_count = query(cx.ctx).goods;
    let (this_turn, techs, goods_at) = {
        let t = turn(cx.ctx);
        t.node_vtable = vtable;
        (t.turn, t.techs, t.goods_at)
    };
    // The game's own node vtable too, of the nodes that the code adds to its lists (as the negotiations' world has it).
    if let Some(&at) = cx.places.get("triple_node_vtable") {
        cx.st.write32(at, thiscall1);
    }
    let list_vtable = cx.lay.place(cx.rng, 4, 0)?;
    let mut deals: Deals = HashMap::new();
    let rng = &mut *cx.rng;
    for j in 0..cq::PLAYERS {
        for o in 0..cq::PLAYERS {
            let made: Vec<(i64, Vec<Item>)> = if o == j || j == 0 || o == 0 {
                // None with itself, nor with the barbarians, who make none.
                Vec::new()
            } else if o < j {
                // The same deals as o's with j (a deal is both players'), but for some items.
                deals[&(o, j)]
                    .iter()
                    .map(|(end, items)| (*end, items.iter().map(|it| if rng.random() < 0.2 { deal_item(rng, goods_count, techs) } else { *it }).collect()))
                    .collect()
            } else {
                // Deals due now and then this turn (their end), or later, or past (the AI's renewals), of a few items or
                // none.
                let count = rng.choice(&[0, 0, 1, 1, 2]);
                (0..count)
                    .map(|_| {
                        let end = this_turn + rng.choice(&[-5, 0, 0, 1, 20]);
                        let items = rng.choice(&[0, 1, 1, 2]);
                        (end, (0..items).map(|_| deal_item(rng, goods_count, techs)).collect())
                    })
                    .collect()
            };
            deals.insert((j, o), made);
        }
    }
    // A deal's peace (a treaty of peace, kind 0 and sub-kind 0) is its last item, one at most: an ending deal's walk
    // stops at its peace, which stays (player_expire_deals).
    for ds in deals.values_mut() {
        for (_, items) in ds.iter_mut() {
            let peace = items.iter().copied().find(|it| it.0 == 0 && it.1 == 0);
            items.retain(|it| !(it.0 == 0 && it.1 == 0));
            items.extend(peace);
        }
    }
    let players = cx.places["players"];
    let lists_global = cx.places.get("players_lists").copied();
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        for o in 0..32 {
            let mut items = Vec::new();
            if let Some(ds) = deals.get(&(j, o)) {
                for (end, its) in ds {
                    // Its header, of the count of its items, which a deal's making gives (the code walks that many nodes
                    // after it).
                    items.push((-1, its.len() as i64, *end));
                    items.extend_from_slice(its);
                }
            }
            let (head, tail, nodes) = deal_nodes(cx, vtable, &items)?;
            let count = nodes.len() as i64;
            write_list(cx, base + PLAYER_LISTS + LIST_SIZE * o, head, tail, count, list_vtable);
            if let Some(g) = lists_global {
                write_list(cx, g + cq::PLAYER_SIZE * j + LIST_SIZE * o, head, tail, count, list_vtable);
            }
            // Its two other lists by player (0x1cd0 and 0x1ed0), which a player's start empties: empty (nodes for them
            // all would not fit in the data region).
            for other in [PLAYER_HOTSEAT_OFFERS, PLAYER_LISTS_1ED0] {
                write_list(cx, base + other + LIST_SIZE * o, 0, 0, 0, list_vtable);
            }
        }
        // The resources traded, by GOOD record and player: a trade, and whether it is the one that receives it; and its
        // spare ones.
        let goods = goods_count.max(1);
        let mut trades = vec![0u8; (TRADE_BY_GOOD * goods) as usize];
        for i in 0..goods {
            for o in 0..cq::PLAYERS {
                if cx.rng.random() < 0.35 {
                    let at = (TRADE_BY_GOOD * i + 3 * o) as usize;
                    trades[at] = 1;
                    trades[at + 1] = cx.rng.choice(&[0, 1]);
                }
            }
        }
        let at = place(cx, &trades)?;
        cx.st.write32(base + PLAYER_TRADES, at);
        if let Some(&g) = cx.places.get("players_unknown_1614") {
            cx.st.write32(g + cq::PLAYER_SIZE * j, at);
        }
        let spare = choice_bytes(cx.rng, 1, &[0, 0, 1, 2], goods as usize);
        let at = place(cx, &spare)?;
        cx.st.write32(base + PLAYER_SPARE, at);
        for o in 0..cq::PLAYERS {
            let v = cx.rng.choice(&[0, 0, 1, 3]);
            cx.st.write32(base + PLAYER_RELATIONS + RELATION_SIZE * o + RELATION_BROKEN, v);
            if let Some(g) = cx.places.get("players_relations").map(|r| r + 4) {
                cx.st.write32(g + cq::PLAYER_SIZE * j + RELATION_SIZE * o, v);
            }
        }
        let research = if cx.rng.random() < 0.7 { cx.rng.randrange_to(techs) } else { M32 };
        cx.st.write32(base + PLAYER_RESEARCH, research);
        // Its research the first of its goals, as money() has them.
        if research != M32 {
            let start = if j == k { read32(cx.st, base + PLAYER_RING_START) } else { 0 };
            cx.st.write32(base + PLAYER_RING_START, start);
            cx.st.write32(base + PLAYER_RING_ITEMS + 4 * (start % 256), research);
            if j != k || read32(cx.st, base + PLAYER_RING_COUNT) == 0 {
                cx.st.write32(base + PLAYER_RING_COUNT, 1);
            }
        }
    }
    turn(cx.ctx).deals = deals;
    for i in 0..goods_count.max(1) {
        let v = if cx.rng.random() < 0.5 {
            M32
        } else if cx.rng.random() < 0.9 {
            cx.rng.randrange_to(techs)
        } else {
            techs
        };
        cx.st.write32(goods_at + GOOD_SIZE * i + GOOD_TECH, v);
    }
    let bits = cq::PLAYERS as u32;
    let known: Vec<i64> = (0..techs + 1).map(|_| if cx.rng.random() < 0.8 { cx.rng.getrandbits(bits) } else { M32 }).collect();
    let known = place(cx, &le_words(known))?;
    let game = cx.places["game"];
    cx.st.write32(game + cq::GAME_KNOWN, known);
    // The people in the game: one, mostly, or none, as a game's (a hotseat game's several now and then).
    let (a, b, c) = (1 << cx.rng.randrange(1, cq::PLAYERS), 1 << cx.rng.randrange(1, cq::PLAYERS), cx.rng.getrandbits(bits) & !1);
    let v = cx.rng.choice(&[0, a, b, c]);
    cx.st.write32(game + GAME_HUMANS, v);
    Ok(())
}

/// What the AI's value of a deal reads of a phase-valuer's world (the module's doc).
pub fn value_world(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx).clone();
    let techs = turn(cx.ctx).techs;
    let (goods, count) = (q.goods.max(1), q.cities.len() as i64);
    let tech = |rng: &mut Random| if rng.random() < 0.3 { M32 } else { rng.randrange_to(techs) };
    let good = |rng: &mut Random| if rng.random() < 0.4 { M32 } else { rng.randrange_to(goods) };
    let mut jobs = Sparse::new((JOB_SIZE * JOBS) as usize);
    for i in 0..JOBS {
        let (a, b, c) = (tech(cx.rng), good(cx.rng), good(cx.rng));
        jobs.put((JOB_SIZE * i + JOB_TECH) as usize, &le_words([a, b, c]));
    }
    let at = place_sparse(cx, &jobs)?;
    cx.st.write32(cx.places["scenario_worker_jobs"], at);
    // The records' techs, and what a tech's value weighs them by: the buildings' flavours (a bit per flavour, few) and
    // the civilizations a unit type is available to (a bit per RACE record, mostly all but the barbarians').
    if q.buildings_at != 0 {
        for i in 0..q.n {
            let at = q.buildings_at + cq::BUILDING_SIZE * i;
            let v = tech(cx.rng);
            cx.st.write32(at + BUILDING_TECH, v);
            // This world's smaller TECH array replaces the city's original one; an old obsolescence index must still
            // name a tech in it.
            if read32(cx.st, at + cq::BUILDING_OBSOLETE_BY) >= techs {
                cx.st.write32(at + cq::BUILDING_OBSOLETE_BY, M32);
            }
            let v = cx.rng.choice(&[0, 0, 1, 2, 4, 0x41]);
            cx.st.write32(at + BUILDING_FLAVOURS, v);
        }
    }
    if q.types_at != 0 {
        for i in 0..q.types {
            let at = q.types_at + TYPE_SIZE * i;
            let v = tech(cx.rng);
            cx.st.write32(at + TYPE_TECH, v);
            let some = cx.rng.getrandbits(32) & !1;
            let v = cx.rng.choice(&[M32 - 1, M32 - 1, some]);
            cx.st.write32(at + TYPE_AVAILABLE_TO, v);
        }
        if let Some(&at) = cx.places.get("scenario_unit_type_count") {
            cx.st.write32(at, q.types);
        }
    }
    let landmasses = turn(cx.ctx).landmasses.max(1);
    let players = cx.places["players"];
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        let mut ids = Vec::with_capacity(landmasses as usize);
        for _ in 0..landmasses {
            let (a, b) = (cx.rng.randrange_to(count), cx.rng.randrange_to(count));
            ids.push(cx.rng.choice(&[-1, count, a, b]));
        }
        let ids = place(cx, &le_words(ids))?;
        let techs_known = cx.rng.choice(&[0, 5, 20, 40]);
        let rank = cx.rng.choice(&[0, 15, 28, 30, 31]);
        let (a, b) = (cx.rng.randrange_to(count), cx.rng.randrange_to(count));
        let capital = cx.rng.choice(&[-1, a, b]);
        for (off, name, v) in [
            (PLAYER_1608, "players_unknown_1608", ids),
            (PLAYER_1A0, "players_tech_count", techs_known),
            (PLAYER_RANK, "players_unknown_24", rank),
            (PLAYER_CAPITAL, "players_capital", capital),
        ] {
            cx.st.write32(base + off, v);
            if let Some(&g) = cx.places.get(name) {
                cx.st.write32(g + cq::PLAYER_SIZE * j, v);
            }
        }
        let bytes = choice_bytes(cx.rng, 1, &[0, 0, 1], goods as usize);
        let at = place(cx, &bytes)?;
        cx.st.write32(base + PLAYER_1618, at);
        for f in DEALER_RELATIONS {
            for o in 0..32 {
                let v = cx.rng.choice(&[0, 0, 1, 3, 10, 40, 1000]);
                cx.st.write32(base + PLAYER_RELATIONS + RELATION_SIZE * o + 4 * f, v);
                if let Some(&g) = cx.places.get("players_relations") {
                    cx.st.write32(g + cq::PLAYER_SIZE * j + RELATION_SIZE * o + 4 * f, v);
                }
            }
        }
    }
    players_less_one(cx);
    // The game's masks per tech (Game+0x510), which a tech's value tests against the civilization's build_often
    // (player_ai.cpp), of its 15 bits, one past the techs for a tech of the count.
    let masks: Vec<i64> = (0..techs + 1)
        .map(|_| {
            let bits = cx.rng.getrandbits(15);
            bits & cx.rng.choice(&[0, 0, 1, 0x7FFF])
        })
        .collect();
    let at = place(cx, &le_words(masks))?;
    cx.st.write32(cx.places["game"] + GAME_TECH_MASKS, at);
    if let Some(&at) = cx.places.get(NEAREST_DISTANCE) {
        let v = cx.rng.choice(&[1, 2, 3, 7]);
        cx.st.write32(at, v);
    }
    Ok(())
}

/// An AI's war that it would have a person join (players::ai_offer_alliance, 0x0043dbc0), in half of
/// player_begin_turn's states: a person that the AI `k` has met, is at peace with and has no wait toward (what its
/// meetings ask, player_turn.cpp's ai_begin_turn); the AI at war with a third civilization that every other has met
/// and is at peace with; no alliance against that one yet and no pact with it; the AI's embassy with each other; a
/// tech it knows of the alliance's flag (0x400, players::can_sign_alliance at 0x00501a60); and no relation 2 toward
/// another of its own or of those at peace with it (the regard that player_third_of_relation_2, 0x005011a0, weighs
/// for the one it asks). Each is a game's: a war (player_declare_war, 0x00501f20) makes contact both ways and ends
/// the deals and their treaties (player_cancel_deals, 0x00500830); the editor gives any TECH record the flag; and
/// every relation is 0 from the start (player_start, 0x00567c80) and falls back to it once raised, by one in 0x200
/// turns (player_begin_turn's decay). The draws come from a generator seeded by the state's relations, which leaves
/// the world's own draws, and so its other states, as they were.
pub fn alliance_war(cx: &mut Cx, k: i64, player: i64) -> R<()> {
    let relations = cx.st.read_written(player + PLAYER_RELATIONS, (RELATION_SIZE * 32) as usize);
    let seed = relations.map(<[u8]>::to_vec).unwrap_or_default();
    let mut rng = Random::from_bytes(&seed);
    if k == 0 || rng.random() < 0.5 {
        return Ok(());
    }
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != k).collect();
    let enemy = rng.choice(&others);
    let peaceful: Vec<i64> = others.iter().copied().filter(|j| *j != enemy).collect();
    let ally = rng.choice(&peaceful);
    let players = cx.places["players"];
    let game = cx.places["game"];
    let bits = read32(cx.st, game + cq::GAME_PLAYER_BITS) | 1 << enemy | 1 << ally;
    cx.st.write32(game + cq::GAME_PLAYER_BITS, bits);
    let humans = read32(cx.st, game + GAME_HUMANS) | 1 << ally;
    cx.st.write32(game + GAME_HUMANS, humans);
    cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_B30 + 4 * ally, 0);
    let regard = PLAYER_RELATIONS + 4 * 2;
    let named = |cx: &Cx, name: &str| cx.places.get(name).copied();
    // Each field's global copy where the test has one, its size and its stride by other player.
    let fields = [
        (PLAYER_AT_WAR, named(cx, "players_at_war"), 1, 1),
        (PLAYER_CONTACT, named(cx, "players_contact"), 4, 4),
        (PLAYER_TREATIES, named(cx, "players_treaties"), 4, 4),
        (PLAYER_ALLIANCES, named(cx, "players_alliances"), 4, 4),
        (PLAYER_EMBASSY, named(cx, "players_embassy"), 1, 1),
        (regard, named(cx, "players_relations").map(|g| g + 4 * 2), 4, RELATION_SIZE),
    ];
    // Player a's field toward b, at the player and at the copy.
    let set = |cx: &mut Cx, field: i64, a: i64, b: i64, f: &dyn Fn(i64) -> i64| {
        let (_, copy, size, stride) = *fields.iter().find(|g| g.0 == field).expect("a field of the list");
        for base in [Some(players + field), copy].into_iter().flatten() {
            let at = base + cq::PLAYER_SIZE * a + stride * b;
            let v = cx.st.read_written(at, size).map_or(0, |b| b.iter().rev().fold(0, |v, x| v << 8 | *x as i64));
            cx.st.write_le(at, f(v), size);
        }
    };
    for (a, b) in [(k, ally), (ally, k)] {
        set(cx, PLAYER_CONTACT, a, b, &|v| v | 1);
        set(cx, PLAYER_AT_WAR, a, b, &|_| 0);
    }
    for j in 1..cq::PLAYERS {
        for (a, b) in [(j, enemy), (enemy, j)] {
            if a == b {
                continue;
            }
            set(cx, PLAYER_CONTACT, a, b, &|v| v | 1);
            set(cx, PLAYER_AT_WAR, a, b, &|_| i64::from(j == k));
            set(cx, PLAYER_TREATIES, a, b, &|v| if j == k { 0 } else { v & !5 });
        }
        if j != k {
            set(cx, PLAYER_EMBASSY, k, j, &|_| 1);
            set(cx, PLAYER_ALLIANCES, j, k, &|v| v & !(1 << enemy));
            set(cx, PLAYER_ALLIANCES, k, j, &|v| v & !(1 << enemy));
        }
    }
    set(cx, PLAYER_ALLIANCES, k, enemy, &|_| 0);
    // The regard toward each the AI could ask, its own and that of each other at peace with it.
    for j in (1..cq::PLAYERS).filter(|j| *j != enemy) {
        for q in (1..cq::PLAYERS).filter(|q| ![j, k, enemy].contains(q)) {
            set(cx, regard, j, q, &|_| 0);
        }
    }
    players_less_one(cx);
    let (count, records) = {
        let t = turn(cx.ctx);
        (t.tech_records_count, t.tech_records)
    };
    let known = read32(cx.st, game + cq::GAME_KNOWN);
    if count != 0 && known != 0 {
        let t = rng.randrange_to(count);
        let at = records + TECH_SIZE * t + TECH_FLAGS;
        let v = read32(cx.st, at) | 0x400;
        cx.st.write32(at, v);
        let v = read32(cx.st, known + 4 * t) | 1 << k;
        cx.st.write32(known + 4 * t, v);
    }
    Ok(())
}

/// A deal's list of items (the module's doc): each item's kind, mostly one of the eleven, and a sub-kind and amount of
/// its kind's.
pub fn trade_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let q = query(cx.ctx);
    let (goods, count) = (q.goods.max(1), q.cities.len() as i64);
    let (paired, map_order, techs, units) = {
        let t = turn(cx.ctx);
        (t.paired_maps, t.map_order, t.techs, t.units)
    };
    // Never none: player_consider_trade's one caller (0x00440ee0's wrapper) returns before the call where either list
    // is null.
    let paired_maps = paired && edge != Some(0);
    let n = if paired_maps {
        2
    } else if edge == Some(0) {
        0
    } else {
        cx.rng.choice(&[0, 1, 1, 2, 3, 4])
    };
    let rng = &mut *cx.rng;
    let mut nodes = Vec::with_capacity(n as usize);
    for i in 0..n {
        let mut kind = if rng.random() < 0.95 { rng.randrange_to(11) } else { rng.choice(&[11, -1]) };
        let other = rng.randrange_to(cq::PLAYERS);
        let mut sub = match kind {
            0 => rng.choice(&[0, 1, 2, 2, 3]),
            1 | 2 | 4 => other,
            3 | 7 => rng.choice(&[0, 1, 1, 2]),
            5 | 6 => rng.randrange_to(goods),
            8 => rng.randrange_to(techs),
            9 => {
                if rng.randrange_to(3) == 2 { -1 } else { rng.randrange_to(count) }
            }
            10 => {
                if rng.randrange_to(2) == 1 { -1 } else { rng.randrange_to(units.max(1)) }
            }
            _ => rng.randrange_to(4),
        };
        let mut amount = rng.choice(&[0, 1, 5, 50, 1000]);
        if paired_maps {
            // Both map entries can be offered. Their value counts a territory map only once, whichever entry was added
            // first.
            (kind, sub, amount) = (3, (i + map_order) % 2, 0);
        }
        let at = cx.lay.place(rng, NODE_SIZE, 0)?;
        nodes.push((at, kind, sub, amount));
    }
    for (i, (a, kind, sub, amount)) in nodes.iter().enumerate() {
        let next = nodes.get(i + 1).map_or(0, |n| n.0);
        let previous = if i != 0 { nodes[i - 1].0 } else { 0 };
        let word = cx.rng.getrandbits(32);
        cx.st.write(*a, &le_words([word, *kind, *sub, *amount, next, previous]));
    }
    let head = nodes.first().map_or(0, |n| n.0);
    let tail = nodes.last().map_or(0, |n| n.0);
    let field = if cx.rng.random() < 0.95 { nodes.len() as i64 } else { cx.rng.choice(&[0, 1, 2, 5]) };
    let word = cx.rng.getrandbits(32);
    place(cx, &le_words([word, field, head, tail]))
}

/// What a phase-player's government reads beyond its money (the module's doc).
pub fn government_world(cx: &mut Cx, k: i64, player: i64) -> R<()> {
    let q = query(cx.ctx).clone();
    let scenario = cx.places["scenario"];
    let players = cx.places["players"];
    // The GOVT records, now and then only as many as the players' governments need (invariants::players: a player's
    // government is a record's).
    let held = 1 + (0..cq::PLAYERS).map(|j| read32(cx.st, players + cq::PLAYER_SIZE * j + cq::PLAYER_GOVERNMENT.0)).max().expect("players");
    let v = if cx.rng.random() < 0.9 { GOVS } else { held };
    cx.st.write32(scenario + SCENARIO_GOVERNMENTS, v);
    let v = cx.rng.choice(&[0, 20, 20, 1]);
    cx.st.write32(scenario + RULES_GOLDEN_AGE, v);
    let (techs, governments, this_turn) = {
        let t = turn(cx.ctx);
        (t.techs, t.governments, t.turn)
    };
    for i in 0..GOVS {
        let g = governments + GOV_SIZE * i;
        let v = cx.rng.choice(&[0, 0, 1]);
        cx.st.write32(g + GOV_RESETTLE, v);
        let any = cx.rng.randrange_to(techs);
        let v = cx.rng.choice(&[M32, M32, techs, any]);
        cx.st.write32(g + GOV_TECH, v);
    }
    if q.types_at != 0 {
        for i in 0..q.types {
            let a = q.types_at + TYPE_SIZE * i + TYPE_ABILITIES;
            // A real scenario's unit type's abilities, mostly without those of an invisible army.
            let default = cx.rng.getrandbits(31);
            let v = real_biq::field_value(cx.rng, "PRTO", TYPE_ABILITIES as usize, 4, false, Some(default))?;
            let clear = if cx.rng.random() < 0.95 { ARMY_INVISIBLE } else { 0 };
            cx.st.write32(a, v & !clear);
        }
    }
    // The players' races at their named global too, as at `players`.
    if let Some(&g) = cx.places.get("players_race") {
        for j in 0..cq::PLAYERS {
            let v = read32(cx.st, players + cq::PLAYER_SIZE * j + PLAYER_RACE);
            cx.st.write32(g + cq::PLAYER_SIZE * j, v);
        }
    }
    let v = cx.rng.choice(&[0, 0, 1]);
    cx.st.write32(player + PLAYER_MOBILIZED, v);
    // A scientific age (bit 0) and its last turn, which its start sets to the turn plus 20 (player_government.cpp): one
    // under way, ended or none yet (0, the constructor's).
    let age = cx.rng.choice(&[0, 1, 1]);
    let end = if age != 0 || cx.rng.random() < 0.5 { (this_turn + cx.rng.choice(&[-1, 0, 0, 1, 20])).max(0) } else { 0 };
    cx.st.write32(player + PLAYER_15D0, age);
    cx.st.write32(player + PLAYER_15D4, end);
    if end > 25 {
        ranges::reached(cx.st, Where::Address(player + PLAYER_15D4), Placed("science-age-end"), 4);
    }
    // 1 once another takes its capital, then 0 after its cities' turns.
    let v = cx.rng.choice(&[0, 0, 1]);
    cx.st.write32(player + PLAYER_CAPITAL_LOSS, v);
    let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 19, 30, 31, 100, -1, 2000], 32);
    cx.st.write(player + PLAYER_WEARINESS, &bytes);
    // Its treaties with each are the other's with it, and wars are both ways, none with itself (invariants::relations).
    let row: Vec<i64> = (0..32)
        .map(|_| {
            let word = cx.rng.getrandbits(32);
            word & cx.rng.choice(&[0, 1, 4, 5])
        })
        .collect();
    invariants::row_both_ways(cx.st, players, k as usize, PLAYER_TREATIES, &row, &mut || 0, invariants::TREATY_BITS, 4);
    let wars = invariants::wars(cx.rng, 1. / 3., invariants::PLAYERS);
    let war_rows: Vec<Vec<i64>> = wars.iter().map(|r| r.iter().map(|v| *v as i64).collect()).collect();
    let first_four: Vec<usize> = (0..cq::PLAYERS as usize).collect();
    invariants::toward(cx.st, players, PLAYER_AT_WAR, &war_rows, &first_four, 1);
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        cx.st.write(base + PLAYER_AT_WAR, &wars[j as usize]);
        for o in 0..cq::PLAYERS {
            let v = cx.rng.choice(&[0, 0, 1, 2, 5]);
            cx.st.write32(base + PLAYER_RELATIONS + RELATION_SIZE * o + RELATION_WEARINESS, v);
        }
    }
    let mut items = Vec::new();
    for _ in 0..cx.rng.randrange_to(AIRBASES + 1) {
        let mut obj = Sparse::new(AIRBASE_SIZE as usize);
        let owner = if cx.rng.random() < 0.6 { k } else { cx.rng.randrange_to(cq::PLAYERS) };
        obj.put(AIRBASE_OWNER as usize, &[owner as u8]);
        items.push(if cx.rng.random() < 0.1 { 0 } else { place_sparse(cx, &obj)? + UNIT_ITEM });
    }
    list_of(cx, "airbase_list", &items)
}

/// A list's slots and last, as an airbases' or colonies' (none for no items).
fn list_of(cx: &mut Cx, name: &str, items: &[i64]) -> R<()> {
    let at = cx.places[name];
    let slots = if items.is_empty() { 0 } else { place(cx, &le_words(items.iter().flat_map(|i| [-1, *i])))? };
    cx.st.write32(at + LIST_SLOTS, slots);
    cx.st.write32(at + LIST_LAST, items.len() as i64 - 1);
    Ok(())
}

/// What a phase-player's world's plague reads (the module's doc).
pub fn plague_world(cx: &mut Cx, q: &CityQuery) -> R<()> {
    // The GAME section's plague, as the scenarios have it (their editor's values); then the next start that an ended
    // plague sets, the year and its grace period with a spread (world_turn.cpp), which can be any later year.
    const PLAGUE_YEARS: [i64; 8] = [-700, -650, -1, 0, 1, 1000, 1324, 1374];
    let later = cx.rng.random() < 0.2;
    let most = if let Some(&setup) = cx.places.get("game_setup_plague") {
        let v = cx.rng.choice(&[0u8, 1, 1, 1]);
        cx.st.write(setup + SETUP_PERMIT, &[v]);
        let first = if later { cx.rng.choice(&[1500, 1900, 2050]) } else { cx.rng.choice(&PLAGUE_YEARS) };
        let variation = cx.rng.choice(&[0, 10, 20]);
        let duration = cx.rng.choice(&[0, 1, 50, 100]);
        let strength = cx.rng.choice(&[0, 20, 80]);
        let grace = cx.rng.choice(&[1, 10, 100, 1000]);
        let most = cx.rng.choice(&[1, 2, 4]);
        let drawn = if cx.rng.random() < 0.5 { M32 } else { cx.rng.choice(&[0, 7]) };
        cx.st.write(setup + SETUP_FIELDS, &le_words([first, variation, duration, strength, grace, most, drawn]));
        if later {
            ranges::reached(cx.st, Where::Address(setup + SETUP_FIELDS), Placed("plague-later-start"), 4);
        }
        most
    } else {
        4
    };
    let game = cx.places["game"];
    // The plagues ended, up to the setup's most, which each end counts.
    let any = cx.rng.randrange_to(most + 1);
    let occurrences = cx.rng.choice(&[0, 0, 1, any]);
    cx.st.write32(game + GAME_OCCURRENCES, occurrences);
    if occurrences > 1 {
        ranges::reached(cx.st, Where::Address(game + GAME_OCCURRENCES), Placed("plague-occurrences"), 4);
    }
    // The climate's: the game's date (its unit and year), the GAME section's eruption period, the volcanoes' stages
    // (Tile's unknown_34) and the vector of lava, at the size an eruption gives it (mostly).
    let v = cx.rng.choice(&[0, 0, 0, 1]);
    cx.st.write32(game + GAME_DATE_UNIT, v);
    let v = cx.rng.choice(&[-4000, -3950, -10, 0, 1, 1000]);
    cx.st.write32(game + GAME_DATE_YEAR, v);
    // Squared into the world's pollution; nothing the game does is known to set it but the new game, to 0 (new_game.cpp).
    cx.st.write32(game + GAME_UNKNOWN_040, 0);
    if let Some(&at) = cx.places.get("game_setup_eruption_period") {
        cx.st.write32(at, 5000);
    }
    // The people's turns' (#197): a hotseat or play-by-email game now and then (both of the new game's menu), its player,
    // the passwords (none, or in such a game one; the master's) and the text a popup's field gave, and whether a person's
    // turn was cut short (loading).
    let (offline, pbem) = (cx.rng.random() < 0.25, cx.rng.random() < 0.25);
    cx.st.write(game + GAME_OFFLINE_MP, &[offline as u8]);
    cx.st.write(game + GAME_PBEM, &[pbem as u8]);
    for (at, on, name) in [(game + GAME_OFFLINE_MP, offline, Placed("hotseat-game")), (game + GAME_PBEM, pbem, Placed("pbem-game"))] {
        if on {
            ranges::reached(cx.st, Where::Address(at), name, 1);
        }
    }
    let hotseat = offline || pbem;
    let v = if hotseat { cx.rng.randrange_to(cq::PLAYERS) } else { 0 };
    cx.st.write32(game + GAME_HOTSEAT_PLAYER, v);
    if hotseat {
        ranges::reached(cx.st, Where::Address(game + GAME_HOTSEAT_PLAYER), Placed("hotseat-player"), 4);
    }
    let words: &[&[u8]] = if hotseat { &[b"\0", b"pw\0", b"other\0"] } else { &[b"\0"] };
    let w = cx.rng.choice(words);
    cx.st.write(game + GAME_MASTER_PASSWORD, w);
    if hotseat {
        ranges::reached(cx.st, Where::Address(game + GAME_MASTER_PASSWORD), Placed("hotseat-master-password"), 8);
    }
    for j in 0..cq::PLAYERS {
        let base = cx.places["players"] + cq::PLAYER_SIZE * j;
        // No writer of these pending greeting/proposal flags is known beyond the constructor and begin_turn clearing them.
        for off in [0x130D, 0x1510] {
            cx.st.write(base + off, &[0; 32]);
        }
        let w = cx.rng.choice(words);
        cx.st.write(base + PLAYER_PASSWORD, w);
        if hotseat {
            ranges::reached(cx.st, Where::Address(base + PLAYER_PASSWORD), Placed("hotseat-password"), 8);
        }
    }
    if let Some(&at) = cx.places.get("entered_text") {
        let w = cx.rng.choice(words);
        cx.st.write(at, w);
    }
    if let Some(&at) = cx.places.get("loading") {
        let v = cx.rng.choice(&[0u8, 0, 1]);
        cx.st.write(at, &[v]);
    }
    // The colonies' list, which a resource gone asks for its tile's.
    if cx.places.contains_key("colony_list") {
        // Each colony with its owner (MapBuilding's byte at 0x2c), which the players' start compares with theirs.
        let mut items = Vec::new();
        for i in 0..cx.rng.randrange_to(5) {
            let mut obj = Sparse::new(AIRBASE_SIZE as usize);
            obj.put_u32((UNIT_ITEM + 4) as usize, i);
            let owner = cx.rng.randrange_to(cq::PLAYERS);
            obj.put(AIRBASE_OWNER as usize, &[owner as u8]);
            items.push(if cx.rng.random() < 0.1 { 0 } else { place_sparse(cx, &obj)? + UNIT_ITEM });
        }
        list_of(cx, "colony_list", &items)?;
    }
    if let Some(&at) = cx.places.get("lava") {
        let n = if cx.rng.random() < 0.9 { 3 } else { 2 };
        let buf = cx.lay.place(cx.rng, 8 * n, 0)?;
        cx.st.write(at, &le_words([0, buf, buf + 8 * n, buf + 8 * n]));
    }
    // The plague's dates: when it came and when it was last checked, years of the game's (the record's stopped short of
    // its end).
    for off in [GAME_START_YEAR, GAME_CHECKED_YEAR] {
        let year = if !later { cx.rng.choice(&[-4000, -3500, -1, 0, 1, 300]) } else { cx.rng.choice(&[1000, 1900, 2050]) };
        // set_turn dispatches on the destination date's unit; these dates use years, as their constructor leaves them.
        cx.st.write(game + off - 12, &[0; 12]);
        cx.st.write32(game + off, year);
        if later {
            ranges::reached(cx.st, Where::Address(game + off), Placed("plague-later-year"), 4);
        }
    }
    let (goods_at, techs) = {
        let t = turn(cx.ctx);
        (t.goods_at, t.techs)
    };
    let goods = q.goods.max(1);
    for i in 0..goods {
        let g = goods_at + GOOD_SIZE * i;
        let v = cx.rng.choice(&[0, 1, 2, 2]);
        cx.st.write32(g + GOOD_TYPE, v);
        let v = cx.rng.choice(&[0, 1, 1, 2, 100]);
        cx.st.write32(g + GOOD_CHANCE, v);
        let v = if cx.rng.random() < 0.4 { M32 } else { cx.rng.randrange_to(techs) };
        cx.st.write32(g + GOOD_TECH, v);
    }
    // Each tile's stack of units (unit_queries' tile_units): a chain of up to three slots of the unit list's.
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let mut entries: Vec<(i64, i64)> = Vec::new();
    let connected = world::TILE.f("connected_city");
    for t in m.pool.iter().chain([&m.dummy]) {
        let v = if cx.rng.random() < 0.4 { M32 } else { cx.rng.randrange_to(goods) };
        cx.st.write32(t + TILE_RESOURCE, v);
        let v = cx.rng.choice(&[0, 0, 1, 3, 4, 5, -1]);
        cx.st.write32(t + TILE_STAGE, v);
        // A connected resource tile has a city of each player's network, not only the reset's -1. Resource upkeep must get
        // past that check to draw for exhaustion, as it does on roads in a real game.
        for owner in &q.owners {
            let own: Vec<i64> = q.listed.iter().copied().filter(|c| q.city_owners[*c as usize] == *owner).collect();
            if !own.is_empty() && cx.rng.random() < 0.5 {
                let city = cx.rng.choice(&own);
                cx.st.write_le(t + connected.offset(*owner), city, 2);
            }
        }
        let mut head = -1;
        for _ in 0..cx.rng.choice(&[0, 0, 1, 2, 3]) {
            entries.push((head, cx.rng.randrange_to(6)));
            head = entries.len() as i64 - 1;
        }
        cx.st.write32(t + TILE_UNIT, head);
    }
    if let Some(&list) = cx.places.get("tile_units") {
        let used = entries.len() as i64;
        let mut data = le_words(entries.iter().flat_map(|(n, v)| [*n, *v]));
        data.extend_from_slice(&uq::spare_slots(used));
        let at = place(cx, &data)?;
        cx.st.write32(list + LIST_SLOTS, at);
        cx.st.write32(list + LIST_LAST, used - 1);
        uq::list_room(cx.st, list, used);
        cx.st.write32(list + 0x18, M32);
    }
    for a in &q.cities {
        let infected = cx.rng.choice(&[0u8, 0, 1]);
        cx.st.write(a + CITY_INFECTED, &[infected]);
        if infected != 0 {
            ranges::reached(cx.st, Where::Address(a + CITY_INFECTED), Placed("plague-infected"), 1);
        }
        // Its losses to the plague, which each unit the plague kills counts (world_turn.cpp), 0 where it has none.
        let losses = cx.rng.choice(&[0, 0, 1, 5, 25]);
        cx.st.write32(a + CITY_LOSSES, losses);
        if losses != 0 {
            ranges::reached(cx.st, Where::Address(a + CITY_LOSSES), Placed("plague-losses"), 4);
        }
        // Its animation's id, as real games' cities have it, or the plague's in an infected city.
        let animation = if infected != 0 && cx.rng.random() < 0.8 { PLAGUE_ANIMATION } else { cx.rng.choice(&[0, 0, 2, -1]) };
        cx.st.write32(a + CITY_ANIMATION, animation);
        if animation == PLAGUE_ANIMATION {
            ranges::reached(cx.st, Where::Address(a + CITY_ANIMATION), Placed("plague-animation"), 4);
        }
    }
    Ok(())
}
