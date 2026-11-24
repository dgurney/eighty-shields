//! A phase-player's world: what a player's production phase, its money, its government, the world's
//! turn and the game's end read, over a turn-city's world (phase_world and money,
//! with the small worlds they call).

use civ3_gen::state::Placed;
use super::*;
use civ3_gen::harness::{DATA_SIZE, M32};
use civ3_gen_checks::{invariants, real_biq};
use civ3_gen_world::world;
use std::sync::LazyLock;

/// A completed wonder tests the screen player's spy at 0x004b98c1, including slots
/// beyond the four populated by make_world. Player start clears the flags
/// (0x00567c80); keep any missions a fixture has already established.
pub(super) fn settle_spies(st: &mut civ3_gen::state::State, players: i64) {
    for player in cq::PLAYERS..invariants::PLAYERS as i64 {
        let spies = players + player * cq::PLAYER_SIZE + PLAYER_SPY;
        if !(0..invariants::PLAYERS as i64).any(|target| st.contains_write(spies + target)) {
            st.write(spies, &[0; invariants::PLAYERS]);
        } else {
            for target in 0..invariants::PLAYERS as i64 {
                if !st.contains_write(spies + target) {
                    st.write(spies + target, &[0]);
                }
            }
        }
    }
}

/// The production world can generate citizens of any of its three civilizations.
/// The population loss at 0x004ba230 uses the result of race_player
/// (0x00539d60) as a player index. Each of those races needs a started slot;
/// game_start_players (0x005a0050) starts the barbarians in slot 0 with race 0,
/// and the lookup includes eliminated players. Keep the first assignment for
/// each civilization and use duplicate slots for the unrepresented ones.
fn settle_citizen_nations(
    st: &mut civ3_gen::state::State,
    places: &civ3_gen_world::cx::Places,
    civilizations: i64,
) {
    use civ3_gen_stubs::marks::map_scenario::{RACE_ID, RACE_SEARCH_AT, RACE_SEARCH_MARK};
    let players = places["players"];
    let mut missing = ((1 << cq::PLAYERS) - 1) & !1;
    let mut unassigned = Vec::new();
    for slot in 1..cq::PLAYERS {
        let at = players + cq::PLAYER_SIZE * slot + PLAYER_RACE;
        match st.read_word32(at) {
            Some(race) if (1..cq::PLAYERS).contains(&race) && missing & (1 << race) != 0 => {
                missing &= !(1 << race);
            }
            _ => unassigned.push(slot),
        }
    }
    st.write32(players + PLAYER_RACE, 0);
    for (slot, race) in unassigned.into_iter().zip((1..cq::PLAYERS).filter(|race| missing & (1 << race) != 0)) {
        st.write32(players + cq::PLAYER_SIZE * slot + PLAYER_RACE, race);
    }
    // scenario_read_civilizations (0x005961f0) puts records at their own IDs.
    for slot in 0..cq::PLAYERS {
        let id = civilizations + CIV_SIZE * slot + RACE_ID;
        if st.read_word32(id).is_none() {
            st.write32(id, slot);
        }
        if let Some(&races) = places.get("players_race") {
            let race = read32(st, players + cq::PLAYER_SIZE * slot + PLAYER_RACE);
            st.write32(races + cq::PLAYER_SIZE * slot, race);
        }
    }
    st.write32(RACE_SEARCH_AT, RACE_SEARCH_MARK);
}

/// Globals choose the final player mask after the phase world shrinks its GOVT
/// count. All GOVS records are placed already (government_world); expose the ones
/// active players need, leaving every valid state and every random draw alone (#345).
pub(super) fn settle_governments(st: &mut civ3_gen::state::State, places: &civ3_gen_world::cx::Places) {
    let (players, game, scenario) = (places["players"], places["game"], places["scenario"]);
    let at = scenario + SCENARIO_GOVERNMENTS;
    let count = st.read_word32(at).expect("the phase world's GOVT count");
    let bits = st.read_word32(game + invariants::GAME_PLAYER_BITS);
    let needed = (0..32).filter(|j| bits.is_none_or(|b| b >> j & 1 != 0))
        .filter_map(|j| st.read_word32(players + cq::PLAYER_SIZE * j + PLAYER_GOVERNMENT))
        .max().map_or(0, |g| g + 1);
    if needed > count {
        assert!(needed <= GOVS, "the phase world places GOVS records");
        st.write32(at, needed);
        if let Some(&alias) = places.get("scenario_government_count") {
            st.write32(alias, needed);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn screen_player_seven_has_initialized_spy_flags() {
        let mut st = civ3_gen::state::State::default();
        let players = 0x20000000;
        let spies = players + 7 * cq::PLAYER_SIZE + PLAYER_SPY;
        st.write(spies + 3, &[1]);
        settle_spies(&mut st, players);
        assert_eq!(st.read_written(spies + 2, 1), Some(&[0][..]));
        assert_eq!(st.read_written(spies + 3, 1), Some(&[1][..]));
    }

    #[test]
    fn four_citizen_nations_have_started_player_slots() {
        use civ3_gen_stubs::marks::map_scenario::{RACE_ID, RACE_SEARCH_AT, RACE_SEARCH_MARK};
        let mut st = civ3_gen::state::State::default();
        let players = 0x21000000;
        let civilizations = 0x23000000;
        let places = civ3_gen_world::cx::Places::from([
            ("players".into(), players),
            ("players_race".into(), players + PLAYER_RACE),
        ]);
        for (sample, expected) in [([0, 3, 1, 2], [0, 3, 1, 2]), ([2, 3, 1, 3], [0, 3, 1, 2])] {
            for (slot, race) in sample.into_iter().enumerate() {
                st.write32(players + slot as i64 * cq::PLAYER_SIZE + PLAYER_RACE, race);
            }
            settle_citizen_nations(&mut st, &places, civilizations);
            assert_eq!(st.read_word32(RACE_SEARCH_AT), Some(RACE_SEARCH_MARK));
            for (slot, race) in expected.into_iter().enumerate() {
                let slot = slot as i64;
                assert_eq!(st.read_word32(civilizations + slot * CIV_SIZE + RACE_ID), Some(slot));
                assert_eq!(st.read_word32(players + slot * cq::PLAYER_SIZE + PLAYER_RACE), Some(race));
            }
        }
    }

    #[test]
    fn government_count_follows_the_final_active_players() {
        let mut st = civ3_gen::state::State::default();
        let places = civ3_gen_world::cx::Places::from([("players".into(), 0x20000000), ("game".into(), 0x21000000), ("scenario".into(), 0x22000000)]);
        st.write32(places["scenario"] + SCENARIO_GOVERNMENTS, 2);
        st.write32(places["players"] + 5 * cq::PLAYER_SIZE + PLAYER_GOVERNMENT, 3);
        st.write32(places["players"] + 31 * cq::PLAYER_SIZE + PLAYER_GOVERNMENT, 3);
        st.write32(places["game"] + invariants::GAME_PLAYER_BITS, 0xf);
        let before = st.write_count();
        settle_governments(&mut st, &places);
        assert_eq!(st.write_count(), before, "inactive players do not grow the count");
        st.write32(places["game"] + invariants::GAME_PLAYER_BITS, 0xf | 1 << 5);
        settle_governments(&mut st, &places);
        assert_eq!(st.read_word32(places["scenario"] + SCENARIO_GOVERNMENTS), Some(4));
        let before = st.write_count();
        settle_governments(&mut st, &places);
        assert_eq!(st.write_count(), before, "valid states stay byte-for-byte unchanged");
    }
}

// A player's fields that the production phase reads (player.h), its vtable and the methods the phase
// calls (slots 0x24 to 0x30); the map's barbarian activity, the game's city count, and the scenario's
// transition government, barbarian unit types (the RULE's 0x6c to 0x74) and GAME's 0x1a72.
pub const PHASE_GOLDEN_AGE_END: i64 = 0x3C;
pub const PHASE_GOLD_KEY: i64 = 0x44;
pub const PHASE_GOLD_REST: i64 = 0x48;
pub const PHASE_UNKNOWN_9C: i64 = 0x9C;
pub const PHASE_UNIT_TYPE_COUNTS: i64 = 0x15F0;
pub const PHASE_GOLD_KEY_NAMED: &str = "players_gold_key";
pub const PHASE_GOLD_REST_NAMED: &str = "players_gold_rest";
pub const PLAYER_E30: i64 = 0xE30;
pub const PLAYER_CONTACT: i64 = 0xEB0;
pub const PLAYER_D90: i64 = 0xD90;
pub const PLAYER_SLOTS: i64 = 0x2B;
pub const PLAYER_METHODS: [i64; 4] = [0x24, 0x28, 0x2C, 0x30];
// What the money reads beyond that: the player's unit count and tax rate, its vtable's choice of a unit to
// disband, the PRTO records' need of support, and the units' owner, race and type (unit.h).
pub const PLAYER_UNIT_COUNT: i64 = 0x18C;
pub const PLAYER_TAX_RATE: i64 = 0x1AC;
pub const PLAYER_DISBAND: i64 = 0x34;
pub const PLAYER_CHOOSE_RESEARCH: i64 = 0x58;
// The slots 0x44 (of the review of its units), 0x70, 0x74, 0x78 and attitude_toward (0x84, of the start of
// its turn), 0xa8, and those war and peace call, 0x48, mood_toward (0x88), relation_score (0x98) and 0x9c,
// and the value of a deal's, tech_value (0x54), the maps' value (0x5c) and 0xa4, by their arguments; those
// that the AI's negotiations call (ai_diplomacy.cpp): whether a deal ends, negotiate_with, consider_trade
// and the alliances' peace; roll_to_declare_war, which a spy caught calls (espionage_outcomes.cpp); and the
// AI's slot 0x20, which a new tech calls where it allows a government.
pub const PLAYER_TURN_SLOTS: [(i64, &str); 20] = [
    // The weakest target city on a landmass (players::weakest_target_city), which the landmasses' recompute asks.
    (0x4C, "player_weakest_target_city"),
    (0x44, "thiscall1"),
    (0x48, "thiscall0"),
    (0x70, "thiscall0"),
    (0x74, "thiscall2"),
    (0x78, "thiscall1"),
    (0x84, "player_attitude"),
    (0x88, "player_mood"),
    (0x98, "player_relation_score"),
    (0x9C, "player_eight"),
    (0xA8, "player_compare_races"),
    (0x54, "player_tech_value"),
    (0x5C, "player_map_value"),
    (0xA4, "thiscall2"),
    (0x38, "thiscall3"),
    (0x7C, "thiscall1"),
    (0x94, "player_consider_trade"),
    (0xA0, "thiscall1"),
    (0x8C, "thiscall1"),
    (0x20, "thiscall0"),
];
pub const TYPE_SIZE: i64 = 0x138;
pub const TYPE_REQUIRES_SUPPORT: i64 = 0xD0;
// A PRTO record's bombard strength, defence and attack, and values of the real scenarios'.
pub const TYPE_STRENGTHS: [(i64, &[i64]); 3] = [(0x48, &[0, 0, 0, 1, 2, 4, 8, 12, 18]), (0x58, &[0, 1, 1, 2, 3, 4, 6, 10, 18]), (0x60, &[0, 0, 1, 2, 3, 4, 6, 12, 24])];
pub const UNIT_OWNER: i64 = 0x34;
pub const UNIT_RACE: i64 = 0x38;
pub const UNIT_ITEM: i64 = 0x1C;
pub const UNIT_READ: i64 = 0x64;
pub const UNIT_X: i64 = 0x24;
pub const UNIT_CONTAINER: i64 = 0x60;
pub const UNIT_1ED: i64 = 0x1ED;
pub const UNIT_NAME: i64 = 0x74;
pub const LIST_SLOTS: i64 = 0x04;
pub const LIST_LAST: i64 = 0x10;
// What its research reads: the TECH records' cost, era and prerequisites, the RULE's future tech's cost and
// turns of research (the scenario's Rules at 0x3cdc), and the player's era, research, its bulbs and turns.
pub const TECH_NAME: i64 = 0x04;
pub const TECH_COST: i64 = 0x44;
pub const TECH_ERA: i64 = 0x48;
pub const TECH_PREREQUISITES: i64 = 0x58;
pub const PHASE_TECHS: i64 = 5;
pub const PLAYER_LIBRARY: i64 = 0xAC;
pub const PLAYER_LIBRARY_TECH: i64 = 0xF0;
pub const RULES_FUTURE_COST: i64 = 0x3CDC + 0x120;
pub const RULES_MAX_TURNS: i64 = 0x3CDC + 0x128;
pub const RULES_MIN_TURNS: i64 = 0x3CDC + 0x12C;
pub const PLAYER_ERA: i64 = 0xF4;
pub const PLAYER_BULBS: i64 = 0xF8;
pub const PLAYER_RESEARCH: i64 = 0xFC;
pub const PLAYER_RESEARCH_TURNS: i64 = 0x100;
pub const PLAYER_RING_START: i64 = 0x18C8;
pub const PLAYER_RING_COUNT: i64 = 0x18CC;
pub const PLAYER_RING_ITEMS: i64 = 0x18D0;
pub const LABELS_FIRST: i64 = 0x360;
pub const LABELS_AROUND: i64 = 0x20;
// The end of the labels that the end of the game reads, past the embarrassing defeats' (labels.h); and of
// those that the turns and the United Nations' vote read, past the vote's "votes for".
pub const END_LABELS: i64 = 0x960;
pub const TURN_LABELS: i64 = 0x5A0;
pub const MAIN_SCREEN_PLAYER: i64 = 0x4DBC;
pub const PLAYER_SCORE: i64 = 0x4C;
pub const PLAYER_SCORE_PARTS: i64 = 0x11B8;
pub const PLAYER_TILES_DISCOVERED: i64 = 0xA8;
pub const PLAYER_GOVERNMENT_TIMER: i64 = 0x34;
// The players' arrays by landmass and their count (player.h), of a map's few.
pub const PLAYER_LANDMASS_ARRAYS: i64 = 0x1600;
pub const PLAYER_LANDMASS_COUNT: i64 = 0x19C;
pub const LANDMASS_ARRAY: i64 = 8;
pub const PLAYER_15EC: i64 = 0x15EC;
pub const PLAYER_CUSTOM_NAME: i64 = 0x10FC;
pub const PLAYER_CUSTOM_NOUN: i64 = 0x115C;
pub const PLAYER_CUSTOM_ADJECTIVE: i64 = 0x1184;
pub const PLAYER_CUSTOM_GENDER: i64 = 0x11AC;
// Retirement's popup, below its entry esp, and the table of virtual bases of the popup's list at 0x1418,
// which its inlined destructor follows: the place of the list's and its offset of the list's virtual base.
pub const RETIRE_POPUP: i64 = 0x26C0;
pub const POPUP_LIST_VBPTR: i64 = 0x141C;
pub const NAME_LIST_VBASE: i64 = 0x18;
pub const TFRM_JOB_TECH: i64 = 0x218;
pub const CIV_SLOTS: i64 = 8;
pub const CIV_FREE_TECH: i64 = 0x1C;
pub const SCENARIO_LEAD_COUNT: i64 = 0x8A4;
pub const SCENARIO_FIRST_HUMAN: i64 = 0x86C;
pub const SCENARIO_LEADS: i64 = 0x3CD4;
pub const LEAD_SIZE: i64 = 0x6C;
pub const LEAD_CUSTOM: i64 = 0x04;
pub const LEAD_TECHS: i64 = 0x3C;
pub const LEAD_TECH_COUNT: i64 = 0x50;
pub const LEAD_UNITS: i64 = 0x34;
pub const LEAD_GOVERNMENT: i64 = 0x4C;
pub const LEAD_CIV: i64 = 0x58;
pub const MAP_BARBARIANS: i64 = 0x10;
pub const GAME_CITY_COUNT: i64 = 0x38;
pub const SCENARIO_TRANSITION: i64 = 0x8C8;
pub const SCENARIO_BARBARIANS: i64 = 0x3D48;
pub const SCENARIO_1A72: i64 = 0x263A;
// A player's flags, and the values real games' players have; its government; and the game's United Nations'
// votes by player (game.h).
pub const PLAYER_FLAGS: i64 = 0x40;
pub const PLAYER_FLAG_VALUES: [i64; 14] = [0, 0, 4, 6, 100, 204, 248, 249, 252, 256, 260, 488, 493, 508];
pub const PLAYER_GOVERNMENT: i64 = 0xA0;
pub const GAME_UN_VOTED: i64 = 0x278;
// The game's unknown_060 and its table of tribes used (unit_move's).
pub const GAME_60: i64 = 0x60;
pub const GAME_RACES: i64 = 0x6C;
pub const GAME_TRIBES: i64 = 0x70;
pub const TRIBES: usize = 0x4C;
// The setup's flags (game.h's flags, 19 bits).
pub const GAME_FLAGS: i64 = 0x24;
// A city's mobilization and the people lost, the players' fields that make_world sets of its worlds'.
pub const PLAYER_MOBILIZED: i64 = 0xA4;
pub const PLAYER_RELATIONS: i64 = 0x1B0;
pub const RELATION_SIZE: i64 = 0x4C;
pub const RELATION_WEARINESS: i64 = 0x38;
pub const UNITS_LOST: i64 = 17;
pub const PLAYER_1608: i64 = 0x1608;
pub const PLAYER_1618: i64 = 0x1618;
pub const PLAYER_1A0: i64 = 0x1A0;
pub const PLAYER_RANK: i64 = 0x24;
pub const PLAYER_CAPITAL: i64 = 0x2C;
pub const NEAREST_DISTANCE: &str = "nearest_city_distance";
// RULE's array of the spaceship's parts needed of each kind (biq/game_rules.h).
pub const SCENARIO_SPACESHIP_PARTS: i64 = 0x3CDC + 0x68;
// A victory location (tile.h's MapBuilding): its size, id, place and holder (a dword the score's averages
// set, of which they read the low word).
pub const VICTORY_SIZE: i64 = 0x30;
pub const VICTORY_ID: i64 = 0x20;
pub const VICTORY_X: i64 = 0x24;
pub const VICTORY_Y: i64 = 0x28;
pub const VICTORY_HOLDER: i64 = 0x2C;
// The players' future techs learned and victory points (player.h).
pub const PLAYER_FUTURE_TECHS: i64 = 0x104;
pub const PLAYER_VICTORY_POINTS: i64 = 0x11CC;
// A BLDG record's great wonder bit (biq::Building::wonder) and the Great Library's wonder flag
// (player_research.cpp's great_library).
pub const BLDG_GREAT_WONDER: i64 = 1 << 2;
pub const WONDER_GREAT_LIBRARY: i64 = 2;
// The worker jobs (TFRM, 13 of them: their tech and resources).
pub const JOBS: i64 = 13;
pub const JOB_SIZE: i64 = 0x74;
pub const JOB_TECH: i64 = 0x48;
pub const JOB_RESOURCES: i64 = 0x4C;

/// The GAME section's start date and time scale, a real scenario's, which a turn's date reads.
pub(super) fn real_time_scale(cx: &mut Cx) {
    if GAMES.is_empty() {
        return;
    }
    let g = cx.rng.choice_ref(&GAMES);
    for (name, off, size) in [("game_setup_start_month", 0x30, 0xC), ("game_setup_time_units", 0x60, 0x1C)] {
        if let Some(&at) = cx.places.get(name) {
            cx.st.write(at, &g[off..off + size]);
        }
    }
    if let Some(&at) = cx.places.get("game_setup_time_units") {
        cx.st.write(at - 0x1C, &g[0x44..0x60]);
    }
}

/// A real GAME record's object, each file's (real_biq::game_setup), once.
static GAMES: LazyLock<Vec<Vec<u8>>> = LazyLock::new(|| real_biq::file_records("GAME").iter().filter_map(|b| real_biq::game_setup(b)).map(|g| g.0).collect());
/// The real TECH records in memory, and those of them with flags (a few techs of a scenario's have each
/// one), once.
static TECHS_REAL: LazyLock<(Vec<Vec<u8>>, Vec<Vec<u8>>)> = LazyLock::new(|| {
    let real: Vec<Vec<u8>> = real_biq::file_records("TECH").iter().map(|b| real_biq::memory("TECH", b)).collect();
    let flagged = real.iter().filter(|m| m[TECH_FLAGS as usize..TECH_FLAGS as usize + 4].iter().any(|b| *b != 0)).cloned().collect();
    (real, flagged)
});
/// The real LEAD records' objects, start units and start techs, once.
static LEADS: LazyLock<Vec<(Vec<u8>, Vec<u8>, Vec<u8>)>> = LazyLock::new(|| real_biq::file_records("LEAD").iter().filter_map(|b| real_biq::leader(b)).collect());
/// The first real RULE record's spaceship parts, where it has any.
static RULE_PARTS: LazyLock<Vec<i64>> = LazyLock::new(|| real_biq::file_records("RULE").first().and_then(|b| real_biq::rules(b)).map_or(Vec::new(), |r| r.1));

/// A phase-player's vtable, whose methods that the phase and the start of its turn call are callbacks.
pub fn player_vtable(cx: &mut Cx) -> R<i64> {
    let mut words: Vec<i64> = (0..PLAYER_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for slot in PLAYER_METHODS {
        words[(slot / 4) as usize] = cx.guests["thiscall0"].entry();
    }
    words[(PLAYER_DISBAND / 4) as usize] = cx.guests["player_unit_to_disband"].entry();
    words[(PLAYER_CHOOSE_RESEARCH / 4) as usize] = cx.guests["player_choice_of_research"].entry();
    words[(PLAYER_BEST_GOVERNMENT / 4) as usize] = cx.guests["player_best_government"].entry();
    // The slots that the start of its turn and the review of its units call.
    for (slot, guest) in PLAYER_TURN_SLOTS {
        words[(slot / 4) as usize] = cx.guests[guest].entry();
    }
    place(cx, &le_words(words))
}

/// `phase_world`'s reached marks of what the game's callers pass, for the functions that ask.
fn phase_marks(cx: &mut Cx) {
    let name = |s: &str| Where::Name(s.to_owned());
    match cx.ctx.function.as_str() {
        "player_ai_propose_map_0" | "player_ai_propose_map_1" | "player_ai_propose_communications" => {
            ranges::reached(cx.st, name("s4"), Placed("propose-by-attitude"), 4);
        }
        "player_unlock_technology" => {
            ranges::reached(cx.st, name("s2"), Placed("great-library-gift"), 4);
        }
        "game_check_victory" => {
            ranges::reached(cx.st, name("g:game+0x339"), Placed("victory-not-offline"), 4);
            ranges::reached(cx.st, name("s0"), Placed("victory-from-network"), 4);
        }
        _ => {}
    }
}

/// A phase-player's world (the module's doc), and the player: made once per state, so that a second kind of
/// it (the screen player of the phase's world, phase-id) keeps what the first's added (a reviewer's units).
pub fn phase_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(p) = cx.ctx.get::<PhasePlayer>() {
        return Ok(p.0);
    }
    phase_marks(cx);
    // The code of a player's turn allocates unchecked (the deals' nodes, a turn's arrays, the C runtime's
    // data of the thread at the first rand), as the game's does, which only running out of memory fails: no
    // allocation fails.
    cx.ctx.allocations_hold = true;
    make_world(cx, None, false)?;
    let production = cx.ctx.function == "player_do_production_phase";
    if production {
        // The units made below inherit their owners' races.
        let civilizations = turn(cx.ctx).civ;
        settle_citizen_nations(cx.st, cx.places, civilizations);
    }
    let q = query(cx.ctx).clone();
    let players = cx.places["players"];
    let game = cx.places["game"];
    // A new game's GAME victory settings come from its scenario. The city-query world does not need them, but
    // phases read these thresholds and point awards, including national culture after no city wins.
    cx.st.write(game + 0x340, &le_words([1, 20000, 100000, 66, 66, 10, 10, 5, 100, 25, 1000]));
    // The cities' culture, a turn's and by player, which the turn's marks of the culture leaders compare:
    // small, as real games' cities have it. From each city's place rather than the generator, whose draws the
    // states of the worlds over this one keep as they were.
    for city in &q.cities {
        let mix = *city as i128 * 0x9E3779B1 >> 7;
        cx.st.write32(city + CITY_CULTURE_INCOME, [0, 1, 2, 3, 5, 10, 25][(mix % 7) as usize]);
        let by: Vec<i64> = (0..32).map(|p| [0, 0, 0, 5, 40, 300][((mix >> (3 + p)) % 6) as usize]).collect();
        cx.st.write(city + CITY_CULTURE, &le_words(by));
    }
    // The GAME section's start date and time scale, which a turn's date reads (the history's turns).
    real_time_scale(cx);
    // The barbarians, now and then, else the city's owner; but a spy's is a civilization's, as the barbarians
    // have none. In a world of deals now and then only, as the barbarians make none.
    let civilization = cx.ctx.get::<SpyWorld>().is_some() || cx.ctx.civ_world;
    let barbarians = !civilization
        && match edge {
            Some(e) => e == 0,
            None => cx.rng.random() < if cx.ctx.get::<DealsWorld>().is_some() { 0.05 } else { 0.4 },
        };
    let k = if barbarians {
        0
    } else if q.owner != 0 {
        q.owner
    } else if civilization {
        cx.rng.randrange(1, cq::PLAYERS)
    } else {
        0
    };
    let player = players + cq::PLAYER_SIZE * k;
    let first_four: Vec<usize> = (0..cq::PLAYERS as usize).collect();
    // Contact (bit 1, invariants::contacts) and now and then the other bit a game's have (0x40, a military map
    // seen; real games' are 0 to 0x41).
    let contacts = invariants::contacts(cx.rng, &mut |rng| rng.choice(&[0, 0, 0x40]), 0.75, invariants::PLAYERS);
    invariants::toward(cx.st, players, PLAYER_CONTACT, &contacts, &first_four, 4);
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        treasury(cx, j);
        // Its relations toward each (player.h's 19 dwords by other) and the four arrays by other after them
        // (0xb30 to 0xcb0), small as a game's (the worlds below set the fields their code compares); never
        // negative.
        let rows = choice_bytes(cx.rng, 4, &[0, 0, 0, 1, 3, 10, 40], 32 * 19);
        cx.st.write(base + PLAYER_RELATIONS, &rows);
        if let Some(&g) = cx.places.get("players_relations") {
            cx.st.write(g + cq::PLAYER_SIZE * j, &rows);
        }
        // (unknown_bb0, by which the AI waits toward another before peace, mostly 0.)
        let mut after = Vec::with_capacity(4 * 4 * 32);
        for a in 0..4 {
            let population: &[i64] = if a == 1 { &[0, 0, 0, 0, 0, 1, 3] } else { &[0, 0, 1, 2, 5] };
            after.extend_from_slice(&choice_bytes(cx.rng, 4, population, 32));
        }
        cx.st.write(base + PLAYER_RELATIONS + 4 * 32 * 19, &after);
        let paid = choice_bytes(cx.rng, 4, &[0, 0, 0, 3, 50], 32);
        cx.st.write(base + PLAYER_E30, &paid);
        cx.st.write(cx.places["players_unknown_e30"] + cq::PLAYER_SIZE * j, &paid);
        // Contact is both ways (invariants::relations): bit 1 of `contacts`.
        cx.st.write(base + PLAYER_CONTACT, &le_words(contacts[j as usize].iter().copied()));
        let d90 = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
        cx.st.write(base + PLAYER_D90, &d90);
        // Its score, a float of a number the game sums from integers (the end of the game adds the turns left
        // times the difficulty to it), and the averages of its parts (game_update_score_averages': happy and
        // content citizens, territory, future techs), as small as a game's.
        let score = cx.rng.choice(&[0.0f32, 0.0, 1.0, 12.5, 250.75, 1830.0, 5000.0]).to_le_bytes();
        cx.st.write(base + PLAYER_SCORE, &score);
        cx.st.write(cx.places["players_score"] + cq::PLAYER_SIZE * j, &score);
        let parts = float_bytes(cx.rng, &[0.0, 0.0, 1.0, 3.5, 40.25, 300.0], 4);
        cx.st.write(base + PLAYER_SCORE_PARTS, &parts);
    }
    // Every player's tiles discovered, which a map's reveal counts on, the AI's government timer, its era and
    // its count of techs known (which a tech's unlock counts on), as a game's.
    for j in 0..32 {
        let base = players + cq::PLAYER_SIZE * j;
        // The constructor's victory-point breakdown. Research adds its award to index 2 even when the player
        // has earned none yet.
        cx.st.write(base + 0x15B8, &[0; 16]);
        let v = cx.rng.choice(&[0, 3, 20, 60, 83]);
        cx.st.write32(base + PLAYER_1A0, v);
        // Its custom leader's name, noun and adjective (none, mostly, as the civilization's are taken then) and
        // the leader's gender.
        let custom = cx.rng.random() < 0.2;
        for (off, size, text) in [(PLAYER_CUSTOM_NAME, 0x20, &b"Bob"[..]), (PLAYER_CUSTOM_NOUN, 0x28, &b"Bobs"[..]), (PLAYER_CUSTOM_ADJECTIVE, 0x28, &b"Bobbish"[..])] {
            let mut data = vec![0u8; size];
            if custom {
                data[..text.len()].copy_from_slice(text);
            }
            cx.st.write(base + off, &data);
        }
        let v = cx.rng.choice(&[0, 1]);
        cx.st.write32(base + PLAYER_CUSTOM_GENDER, v);
        if let Some(&g) = cx.places.get("players_tech_count") {
            let v = read32(cx.st, base + PLAYER_1A0);
            cx.st.write32(g + cq::PLAYER_SIZE * j, v);
        }
        let v = cx.rng.choice(&[0, 10, 150, 800, 3000]);
        cx.st.write32(base + PLAYER_TILES_DISCOVERED, v);
        // Its flags (0x40), real games' values: the review of its units sets and clears bit 2 and keeps the
        // others, the main screen asks them.
        let v = cx.rng.choice(&PLAYER_FLAG_VALUES);
        cx.st.write32(base + PLAYER_FLAGS, v);
        // The government of a player the world sets no other of (the screen player can be any), one of the
        // world's records; and the gold it pays each other a turn, none, as it makes no deals (the phase sums
        // what every player pays the phase's).
        if j >= cq::PLAYERS {
            let v = cx.rng.randrange_to(GOVS);
            cx.st.write32(base + PLAYER_GOVERNMENT, v);
            cx.st.write(base + PLAYER_E30, &[0; 4 * 32]);
            cx.st.write(cx.places["players_unknown_e30"] + cq::PLAYER_SIZE * j, &[0; 4 * 32]);
            if let Some(&g) = cx.places.get("players_government") {
                let v = read32(cx.st, base + PLAYER_GOVERNMENT);
                cx.st.write32(g + cq::PLAYER_SIZE * j, v);
            }
        }
        let v = cx.rng.choice(&[0, 0, 3, 10, 21]);
        cx.st.write32(base + PLAYER_GOVERNMENT_TIMER, v);
        let v = cx.rng.randrange_to(4);
        cx.st.write32(base + PLAYER_ERA, v);
        // Its culture, which the history's turns sum (0 to some 140000 in the games).
        let (a, b, c) = (cx.rng.randrange_to(500), cx.rng.randrange_to(140000), cx.rng.randrange(100000, 140000));
        let v = cx.rng.choice(&[0, a, b, c]);
        cx.st.write32(base + 0x183C, v);
        // And its culture a turn (0x1840, 0 to 625 in the games), which the power ranking weighs.
        let (a, b) = (cx.rng.randrange_to(20), cx.rng.randrange_to(626));
        let v = cx.rng.choice(&[0, a, b]);
        cx.st.write32(base + 0x1840, v);
        // Its unknown_28, which the history's turns sum (0 to some 700000 in the games).
        let (a, b) = (cx.rng.randrange_to(100), cx.rng.randrange_to(700000));
        let v = cx.rng.choice(&[0, a, b]);
        cx.st.write32(base + 0x28, v);
        if let Some(&g) = cx.places.get("players_unknown_28") {
            let v = read32(cx.st, base + 0x28);
            cx.st.write32(g + cq::PLAYER_SIZE * j, v);
        }
        if let Some(&g) = cx.places.get("players_era") {
            let v = read32(cx.st, base + PLAYER_ERA);
            cx.st.write32(g + cq::PLAYER_SIZE * j, v);
        }
    }
    // The cities' culture by player, which the history's ranking compares and a city's culture victory counts:
    // mostly none, some of their owners' and others', now and then past the stock 20000 of a victory.
    for a in &q.cities {
        let mut words = Vec::with_capacity(32);
        for _ in 0..32 {
            let (x, y, z) = (cx.rng.randrange_to(50), cx.rng.randrange_to(5000), cx.rng.randrange(19000, 30000));
            words.push(cx.rng.choice(&[0, 0, 0, x, y, z]));
        }
        cx.st.write(a + 0x140, &le_words(words));
    }
    // Every player's vtable, which the others' queries of it call (its mood toward one, which the United
    // Nations' election asks), the phase's too.
    let vtable = player_vtable(cx)?;
    for j in 0..cq::PLAYERS {
        cx.st.write32(players + cq::PLAYER_SIZE * j, vtable);
    }
    // The United Nations' votes by player: whether a person cast its vote in a hotseat game (mostly not), the
    // votes (0 in every game), and the candidates of the last election (two of the world's players, or none).
    let picks = if cx.rng.random() < 0.7 { [cx.rng.randrange(1, cq::PLAYERS), cx.rng.randrange(1, cq::PLAYERS)] } else { [-1, -1] };
    let mut votes = choice_bytes(cx.rng, 1, &[0, 0, 0, 1], 32);
    votes.extend_from_slice(&[0; 4 * 32]);
    votes.extend((0..32).map(|j| u8::from(picks.contains(&j))));
    cx.st.write(game + GAME_UN_VOTED, &votes);
    // The first hotseat turn sets its players' passwords. Sampling it only one time in a hundred seldom combines
    // with a human's offline turn.
    let this_turn = if cx.ctx.function == "game_people_turns" {
        let any = cx.rng.randrange_to(100);
        cx.rng.choice(&[0, any])
    } else {
        cx.rng.randrange_to(100)
    };
    cx.st.write32(game + cq::GAME_TURN, this_turn);
    turn(cx.ctx).turn = this_turn;
    let golden = if cx.rng.random() < 0.4 { this_turn } else { cx.rng.choice(&[M32, this_turn + 1]) };
    cq::set_player(cx, k, cq::PLAYER_GOLDEN_AGE_END, golden);
    let v = cx.rng.choice(&[0, 1, 2, 6]);
    cx.st.write32(player + PHASE_UNKNOWN_9C, v);
    // Every player's units by type, one per PRTO record: the players' in the game have theirs (the world's are
    // of the first).
    for j in 0..cq::PLAYERS {
        let counts = choice_bytes(cx.rng, 2, &[0, 0, 1, 3], q.types.max(1) as usize);
        let at = place(cx, &counts)?;
        cx.st.write32(players + cq::PLAYER_SIZE * j + PHASE_UNIT_TYPE_COUNTS, at);
    }
    let governments = turn(cx.ctx).governments;
    for i in 0..GOVS {
        let v = cx.rng.choice(&[0, 1, 2, 2]);
        cx.st.write32(governments + GOV_SIZE * i + GOV_WAR_WEARINESS, v);
    }
    let government = if barbarians { cx.rng.randrange_to(GOVS) } else { q.government };
    cq::set_player(cx, k, cq::PLAYER_GOVERNMENT, government);
    cx.ctx.phase_id = Some(k);
    // The world's unit (SPAWNED_UNIT) is the player's: the one it spawns, and the one it would disband.
    let spawned = read32(cx.st, SPAWNED_UNIT);
    cx.st.write32(spawned + UNIT_OWNER, k);
    if production {
        let race = read32(cx.st, player + PLAYER_RACE);
        cx.st.write32(spawned + UNIT_RACE, race);
    }
    turn(cx.ctx).phase_government = government;
    let scenario = cx.places["scenario"];
    // The transition government (anarchy): the scenario's, its first GOVT record in the stock rules, or none.
    let v = cx.rng.choice(&[0, 0, 0, -1]);
    cx.st.write32(scenario + SCENARIO_TRANSITION, v);
    for i in 0..3 {
        let v = cx.rng.randrange_to(q.types.max(1));
        cx.st.write32(scenario + SCENARIO_BARBARIANS + 4 * i, v);
    }
    let v = cx.rng.choice(&[0u8, 0, 1]);
    cx.st.write(scenario + SCENARIO_1A72, &[v]);
    let v = cx.rng.choice(&[0, 1, 2, 3, -1]);
    cx.st.write32(cx.places["map"] + MAP_BARBARIANS, v);
    // The players in the game, of those the world sets up (as the game's are), with the phase's and the
    // barbarians, and a civilization at least where the phase's is the barbarians: no game has only them (the
    // cost of a tech divides by 7 for each player in it but the first, less 7).
    let bits_of = cq::PLAYERS as u32;
    let some = if cx.rng.random() < 0.5 { cx.rng.getrandbits(bits_of) } else { cx.rng.getrandbits(bits_of) & cx.rng.getrandbits(bits_of) };
    let mut bits = some | 1 << k | 1;
    if bits & !1 == 0 {
        bits |= 1 << cx.rng.randrange(1, cq::PLAYERS);
    }
    cx.st.write32(game + cq::GAME_PLAYER_BITS, bits);
    let n = bits.count_ones() as i64;
    if production {
        // All four slots started at 0x005a0050. Elimination (0x00568950) clears active bits but keeps the slots.
        cx.st.write32(game + GAME_UNKNOWN_144, cq::PLAYERS - 1);
    } else {
        players_less_one(cx);
    }
    let v = cx.rng.choice(&[0, 2 * n - 3, 2 * n - 2, 4 * n - 4, 4 * n - 3, 200]);
    cx.st.write32(game + GAME_CITY_COUNT, v);
    // The players' power ranks (player.h's 0x24) as the game's ranking leaves them (game_power_ranking): the
    // civilizations in the game 31 for the most down, the others 0 (the barbarians the ranks left, of which the
    // last is 1), which the start of a turn divides by 33 less.
    let mut ranked: Vec<i64> = (1..cq::PLAYERS).filter(|j| bits >> j & 1 != 0).collect();
    cx.rng.shuffle(&mut ranked);
    let mut ranks = vec![0; cq::PLAYERS as usize];
    for (i, j) in ranked.iter().enumerate() {
        ranks[*j as usize] = 31 - i as i64;
    }
    ranks[0] = cx.rng.choice(&[0, 1]);
    for (j, rank) in ranks.iter().enumerate() {
        cx.st.write32(players + cq::PLAYER_SIZE * j as i64 + PLAYER_RANK, *rank);
        if let Some(&g) = cx.places.get("players_unknown_24") {
            cx.st.write32(g + cq::PLAYER_SIZE * j as i64, *rank);
        }
    }
    money(cx, &q, k, player)?;
    // The players' two lists by other player (0x1cd0 and 0x1ed0), empty, as a player's start leaves them (the
    // deals' worlds keep them so), which the people's turns walk.
    let list_vtable = cx.lay.place(cx.rng, 4, 0)?;
    for j in 0..cq::PLAYERS {
        for other in [PLAYER_HOTSEAT_OFFERS, PLAYER_LISTS_1ED0] {
            for o in 0..32 {
                write_list(cx, players + cq::PLAYER_SIZE * j + other + LIST_SIZE * o, 0, 0, 0, list_vtable);
            }
        }
    }
    // Now and then no unit around the tiles the stub of a tile's occupier is asked of (NO_OCCUPIERS), as on most
    // of a map (a barbarian camp's site).
    let v = i64::from(cx.rng.random() < 0.3);
    cx.st.write32(NO_OCCUPIERS, v);
    // The game's tribes of each culture group used (a byte each, 0 or 1), which a camp's barbarians are named
    // by, and unknown_060 (0 in every game) before them.
    cx.st.write32(game + GAME_60, 0);
    let tribes = choice_bytes(cx.rng, 1, &[0, 0, 1], TRIBES);
    cx.st.write(game + GAME_TRIBES, &tribes);
    // And its bit per RACE record of a player (game.h's races), which a civilization of culture group -1 reads
    // as tribes too.
    let mut races = 0;
    for j in 0..cq::PLAYERS {
        // Elimination (0x00568950) also clears the player's race bit.
        if production && bits & (1 << j) == 0 {
            continue;
        }
        if let Some(race) = cx.st.read_word32(players + cq::PLAYER_SIZE * j + PLAYER_RACE) {
            races |= 1 << race;
        }
    }
    cx.st.write32(game + GAME_RACES, races);
    // The PRTO records' strengths, which the power ranking sums by their class, as the scenarios have them.
    if q.types_at != 0 {
        for i in 0..q.types {
            let at = q.types_at + TYPE_SIZE * i;
            for (off, values) in TYPE_STRENGTHS {
                let v = cx.rng.choice(values);
                cx.st.write32(at + off, v);
            }
        }
    }
    game_setup_list(cx)?;
    government_world(cx, k, player)?;
    plague_world(cx, &q)?;
    // The map's start tiles by player (map.h), which a player's start reads: a tile of the map, or none (-1).
    if let Some(&at) = cx.places.get("map_start_locations") {
        let count = cx.ctx.world_map.as_ref().expect("a world's map").tiles.len() as i64;
        let tiles: Vec<i64> = (0..32).map(|_| if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(count) }).collect();
        cx.st.write(at, &le_words(tiles));
    }
    // No resources' imports allowed to the stub (IMPORTS_MARK_AT), but where the negotiations' world says so.
    cx.st.write32(IMPORTS_MARK_AT, 0);
    // Every player's units by AI strategy (two arrays of 32 words).
    for j in 0..cq::PLAYERS {
        let counts = choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5], 64);
        cx.st.write(players + cq::PLAYER_SIZE * j + PLAYER_UNITS_BY_STRATEGY, &counts);
    }
    // The players' arrays by landmass (0x1600 to 0x1610, of landmass_count each, which a player's start frees
    // and makes anew), the worlds below setting those their code reads.
    let mut choices = q.listed.clone();
    choices.extend([-1, -1]);
    for j in 0..cq::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j;
        // And its array by building at 0x15ec, which its start frees too.
        let at = place(cx, &vec![0; (4 * q.n.max(1)) as usize])?;
        cx.st.write32(base + PLAYER_15EC, at);
        cx.st.write32(base + PLAYER_LANDMASS_COUNT, LANDMASS_ARRAY);
        for off in (PLAYER_LANDMASS_ARRAYS..PLAYER_LANDMASS_ARRAYS + 20).step_by(4) {
            // Its city on each landmass (0x1608, an id of the list's or -1), the others counts and flags.
            let words: Vec<i64> = (0..LANDMASS_ARRAY).map(|_| if off == PLAYER_1608 { cx.rng.choice(&choices) } else { 0 }).collect();
            let at = place(cx, &le_words(words))?;
            cx.st.write32(base + off, at);
        }
    }
    // Each player's capital, one of its listed cities, mostly, or none.
    for j in 0..cq::PLAYERS {
        let own: Vec<i64> = q.listed.iter().copied().filter(|c| q.city_owners[*c as usize] == j).collect();
        let cap = if !own.is_empty() && cx.rng.random() < 0.85 { cx.rng.choice(&own) } else { -1 };
        cx.st.write32(players + cq::PLAYER_SIZE * j + PLAYER_CAPITAL, cap);
        if let Some(&g) = cx.places.get("players_capital") {
            cx.st.write32(g + cq::PLAYER_SIZE * j, cap);
        }
    }
    // Where the test has the RACE getters' copies (CIV_COPYING), whole records with their names, which they read
    // (the Great Library's gift notes its civilizations' nouns), their getters the game's.
    if cx.guests.contains_key(&format!("copy:{}", CIV_COPIED[4].1)) && cx.ctx.get::<UnitRules>().is_none() {
        let rec = match cx.lay.place(cx.rng, CIV_SIZE * CIVS, 0) {
            Ok(a) => a,
            Err(GenError::NoRoom(_)) => 0,
            Err(e) => return Err(e),
        };
        if rec != 0 {
            let civ = turn(cx.ctx).civ;
            let vtable = read32(cx.st, civ);
            for (slot, name) in CIV_COPIED {
                let entry = cx.guests[&format!("copy:{name}")].entry();
                cx.st.write32(vtable + slot, entry);
            }
            let mut data = Sparse::new(CIV_SIZE as usize);
            data.put_u32(0, vtable);
            let group = read32(cx.st, civ + CIV_CULTURE_GROUP);
            data.put_u32(CIV_CULTURE_GROUP as usize, group);
            let gender = cx.rng.randrange_to(2);
            data.put_u32(CIV_LEADER_GENDER as usize, gender);
            // The derived name/noun getters also publish these grammar fields. Both start at zero in the RACE
            // constructor.
            data.put_u32(0x914, 0);
            data.put_u32(0x958, 0);
            let shunned = cx.rng.choice(&[-1, 0, 1, 2]);
            data.put_u32(CIV_SHUNNED as usize, shunned);
            let favourite = cx.rng.choice(&[-1, 0, 1, 3]);
            data.put_u32(CIV_SHUNNED as usize + 4, favourite);
            for (off, text) in CIV_TEXTS {
                let mut t = cx.rng.choice(&text).to_vec();
                t.push(0);
                data.put(off as usize, &t);
            }
            for i in 0..CIVS {
                cx.st.write_sparse(rec + CIV_SIZE * i, &data);
            }
            let t = turn(cx.ctx);
            t.civ = rec;
            t.civ_count = CIVS;
            uq::scenario_array(cx, "civilizations", rec, CIVS);
        }
    }
    // The distance and steps to the nearest city that find_nearest_city's stub gives, at least 1, the steps no
    // more than it.
    if let Some(&at) = cx.places.get("nearest_city_steps") {
        let steps = cx.rng.choice(&[1, 1, 2, 3, 7]);
        cx.st.write32(at, steps);
        if let Some(&d) = cx.places.get(NEAREST_DISTANCE) {
            let more = cx.rng.choice(&[0, 0, 1, 3]);
            cx.st.write32(d, steps + more);
        }
    }
    great_library(cx, &q, k)?;
    if cx.ctx.function == "player_unlock_technology" {
        // Technologies start unknown to everyone. Include first discoveries often enough to exercise Philosophy's
        // gift and scientific leaders, instead of almost every sampled tech already having another knower.
        let known = read32(cx.st, game + cq::GAME_KNOWN);
        let techs = turn(cx.ctx).techs;
        for tech in 0..techs {
            if cx.rng.random() < 0.5 {
                cx.st.write32(known + 4 * tech, 0);
            }
        }
        for who in 0..cq::PLAYERS {
            let count: i64 = (0..techs).map(|tech| read32(cx.st, known + 4 * tech) >> who & 1).sum();
            cx.st.write32(players + cq::PLAYER_SIZE * who + PLAYER_1A0, count);
            if let Some(&g) = cx.places.get("players_tech_count") {
                cx.st.write32(g + cq::PLAYER_SIZE * who, count);
            }
        }
    }
    if cx.ctx.function == "game_check_victory" {
        victory_civilizations(cx)?;
        election_wonder(cx, &q);
        if cx.rng.random() < 0.5 {
            // Civilization culture can win while no individual city has reached 20000. A high-culture city
            // otherwise ends the check before its national/alliance totals are compared.
            for city in &q.cities {
                let words: Vec<i64> = (0..32).map(|_| cx.rng.randrange_to(5000)).collect();
                cx.st.write(city + CITY_CULTURE, &le_words(words));
            }
        }
        // Turn limits are a scenario/editor setting. A world always on turn 0..99 with the default limit 540
        // never warns or scores.
        let this_turn = turn(cx.ctx).turn;
        let v = cx.rng.choice(&[540, this_turn.max(1), this_turn + 20, this_turn + 1]);
        cx.st.write32(game + 0x26C, v);
    }
    victory_locations(cx)?;
    spaceship_parts(cx)?;
    cx.ctx.set(PhasePlayer(player));
    Ok(player)
}

/// RULE's parts of each kind that the space race needs, as many as its count: a real scenario's where the
/// install has one, else a few each.
pub fn spaceship_parts(cx: &mut Cx) -> R<()> {
    let Some(n) = global_word(cx, "scenario_spaceship_part_count", 0) else {
        return Ok(());
    };
    // conquests.biq's (the first file read), whose counts are those of the rules most games play.
    let ones = vec![1; n.max(1) as usize];
    let base: &[i64] = if RULE_PARTS.is_empty() { &ones } else { &RULE_PARTS };
    let parts: Vec<i64> = (0..n as usize).map(|i| base[i % base.len()]).collect();
    let bytes = if parts.is_empty() { vec![0; 4] } else { le_words(parts) };
    let at = place(cx, &bytes)?;
    cx.st.write32(cx.places["scenario"] + SCENARIO_SPACESHIP_PARTS, at);
    Ok(())
}

/// The victory locations (none to three, each in its slot of the list, on a tile of the map, held by a player
/// or none), and the players' future techs and victory points, which the score counts.
pub fn victory_locations(cx: &mut Cx) -> R<()> {
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let half = m.width >> 1;
    let list = cx.places["victory_location_list"];
    let mut items = Vec::new();
    for i in 0..cx.rng.randrange_to(4) {
        let t = cx.rng.randrange_to(m.tiles.len() as i64);
        let mut obj = Sparse::new(VICTORY_SIZE as usize);
        obj.put_u32(VICTORY_ID as usize, i);
        obj.put(VICTORY_X as usize, &[0; 8]);
        obj.put_le(VICTORY_X as usize, (t % half) * 2 + (t / half) % 2, 2);
        obj.put_le(VICTORY_Y as usize, t / half, 2);
        let holder = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(cq::PLAYERS) };
        obj.put_u32(VICTORY_HOLDER as usize, holder);
        items.push(if cx.rng.random() < 0.9 { place_sparse(cx, &obj)? + UNIT_ITEM } else { 0 });
    }
    let slots = if items.is_empty() { 0 } else { place(cx, &le_words(items.iter().flat_map(|i| [-1, *i])))? };
    cx.st.write32(list + LIST_SLOTS, slots);
    cx.st.write32(list + LIST_LAST, items.len() as i64 - 1);
    for j in 0..32 {
        let base = cx.places["players"] + cq::PLAYER_SIZE * j;
        let future = cx.rng.choice(&[0, 0, 0, 1, 3]);
        cx.st.write32(base + PLAYER_FUTURE_TECHS, future);
        if future != 0 {
            ranges::reached(cx.st, Where::Address(base + PLAYER_FUTURE_TECHS), Placed("future-techs"), 4);
        }
        let points = cx.rng.choice(&[0, 0, 10, 300, 3000]);
        let second = cx.rng.choice(&[0, 0, 1]);
        let third = if cx.rng.random() < 0.5 { points / 2 } else { 0 };
        cx.st.write(base + PLAYER_VICTORY_POINTS, &le_words([points, second, third, 0]));
    }
    Ok(())
}

/// A global's dword as the state's last write of it leaves it; none where the test has no such global or no
/// write holds it.
fn global_word(cx: &mut Cx, name: &str, off: i64) -> Option<i64> {
    let at = *cx.places.get(name)?;
    cx.st.read_word32(at + off)
}

/// Now and then the Great Library in a city of the phase's player: a great wonder of the scenario's buildings
/// of its wonder flag, of any government and obsolete by none (as the stock scenario's is till Education is
/// known), and the game's cities of the wonders (one per BLDG record) with the player's listed city at it, as a
/// wonder's completion leaves it, the others' as they were or none.
pub fn great_library(cx: &mut Cx, q: &CityQuery, k: i64) -> R<()> {
    let mine: Vec<i64> = q.listed.iter().copied().filter(|c| q.city_owners[*c as usize] == k).collect();
    let n = global_word(cx, "scenario_building_count", 0);
    let buildings = n.and_then(|_| global_word(cx, "scenario_buildings", 0));
    let cities = buildings.and_then(|_| global_word(cx, "game", cq::GAME_WONDER_CITIES));
    let (Some(n), Some(buildings), Some(cities)) = (n, buildings, cities) else {
        return Ok(());
    };
    if !(0 < n && n <= 0x40) || buildings == 0 || mine.is_empty() || cx.rng.random() < 0.5 {
        return Ok(());
    }
    let b = cx.rng.randrange_to(n);
    let at = buildings + cq::BUILDING_SIZE * b;
    cx.st.write32(at + cq::BUILDING_CHARACTERISTICS, BLDG_GREAT_WONDER);
    let flags = cx.st.read_word32(at + cq::BUILDING_WONDER_FLAGS).unwrap_or(0);
    cx.st.write32(at + cq::BUILDING_WONDER_FLAGS, flags | WONDER_GREAT_LIBRARY);
    cx.st.write32(at + cq::BUILDING_OBSOLETE_BY, M32);
    cx.st.write32(at + cq::BUILDING_REQUIRED_GOVERNMENT, M32);
    // The array the world has is as long as the buildings it was made for, which a later world's records can
    // outnumber: one of the count's, with the world's cities where it was made for these.
    let mut ids: Vec<i64> = (0..n).map(|i| if n == q.n { cx.st.read_word32(cities + 4 * i).unwrap_or(M32) } else { M32 }).collect();
    ids[b as usize] = cx.rng.choice(&mine);
    let at = place(cx, &le_words(ids))?;
    cx.st.write32(cx.places["game"] + cq::GAME_WONDER_CITIES, at);
    if cx.rng.random() < 0.5 {
        library_gift(cx, k);
    }
    Ok(())
}

/// A tech that the Great Library gives the player k, which it researches: of the first era, needing none, and
/// known by two other players in the game that have contact with it both ways (player_research.cpp,
/// update_great_library).
fn library_gift(cx: &mut Cx, k: i64) {
    let techs = global_word(cx, "scenario_techs", 0);
    let n = techs.and_then(|_| global_word(cx, "scenario_tech_count", 0));
    let known = n.and_then(|_| global_word(cx, "game", cq::GAME_KNOWN));
    let (Some(techs), Some(n), Some(known)) = (techs, n, known) else {
        return;
    };
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != k).collect();
    if techs == 0 || known == 0 || !(0 < n && n <= 0x100) || others.len() < 2 {
        return;
    }
    let t = cx.rng.randrange_to(n);
    let at = techs + TECH_SIZE * t;
    cx.st.write32(at + TECH_ERA, 0);
    cx.st.write(at + TECH_PREREQUISITES, &le_words([-1, -1, -1, -1]));
    let knowers = cx.rng.sample(&others, 2);
    let mask: i64 = knowers.iter().map(|j| 1 << j).sum();
    cx.st.write32(known + 4 * t, mask);
    let game_bits = cx.places["game"] + cq::GAME_PLAYER_BITS;
    let v = read32(cx.st, game_bits) | mask | 1 << k;
    cx.st.write32(game_bits, v);
    let players = cx.places["players"];
    let named = cx.places.get("players_contact").copied();
    for j in knowers {
        for (a, b) in [(j, k), (k, j)] {
            for base in [Some(players + PLAYER_CONTACT), named].into_iter().flatten() {
                let at = base + cq::PLAYER_SIZE * a + 4 * b;
                let v = cx.st.read_word32(at).unwrap_or(0);
                cx.st.write32(at, v | 1);
            }
        }
    }
    cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_RESEARCH, t);
}

/// The game's last_player: one less than the players in the game (its player bits' count, as the game's start
/// sets it, game_start.cpp), which the AI's negotiations divide the turn by and the score's averages count to;
/// at least 1, as a game has the barbarians and a civilization.
pub fn players_less_one(cx: &mut Cx) {
    let bits = read32(cx.st, cx.places["game"] + cq::GAME_PLAYER_BITS);
    cx.st.write32(cx.places["game"] + GAME_UNKNOWN_144, bits.count_ones() as i64 - 1);
}

/// A completed United Nations, whose owner's election the victory check otherwise never reaches: the city's id
/// in the game's wonders, as completion records it (player_queries.cpp).
fn election_wonder(cx: &mut Cx, q: &CityQuery) {
    if q.n == 0 || cx.rng.random() < 0.5 {
        return;
    }
    let bits = read32(cx.st, cx.places["game"] + cq::GAME_PLAYER_BITS);
    let cities: Vec<i64> = q
        .listed
        .iter()
        .copied()
        .filter(|c| {
            let owner = q.city_owners[*c as usize];
            owner != 0 && bits >> owner & 1 != 0
        })
        .collect();
    if cities.is_empty() {
        return;
    }
    let b = cx.rng.randrange_to(q.n);
    let cid = cx.rng.choice(&cities);
    let at = q.buildings_at + cq::BUILDING_SIZE * b;
    for (field, v) in [(cq::BUILDING_CHARACTERISTICS, BLDG_GREAT_WONDER), (cq::BUILDING_WONDER_FLAGS, 0x2000), (cq::BUILDING_OBSOLETE_BY, M32), (cq::BUILDING_REQUIRED_GOVERNMENT, M32)] {
        cx.st.write32(at + field, v);
    }
    let wonders = read32(cx.st, cx.places["game"] + cq::GAME_WONDER_CITIES);
    cx.st.write32(wonders + 4 * b, cid);
}

/// The scenario's array as `scenario_array(st, places, {}, ...)` makes it: of no record, so a count only where a
/// global names it.
pub fn scenario_array_named(cx: &mut Cx, name: &str, count_global: &str, address: i64, n: i64) {
    cx.st.write32(cx.places[&format!("scenario_{name}")], address);
    if let Some(&count) = cx.places.get(count_global) {
        cx.st.write32(count, n);
    }
}

/// Distinct civilizations, so a scenario's fixed alliances can have members and outsiders rather than every
/// player sharing race zero.
pub fn victory_civilizations(cx: &mut Cx) -> R<()> {
    let mut data = Sparse::new((CIV_SIZE * cq::PLAYERS) as usize);
    let vtable = read32(cx.st, turn(cx.ctx).civ);
    let players = cx.places["players"];
    for k in 0..cq::PLAYERS {
        let at = (CIV_SIZE * k) as usize;
        data.put_u32(at, vtable);
        data.put_u32(at + CIV_CULTURE_GROUP as usize, 0);
        data.put_u32(at + CIV_CULTURE_GROUP as usize + 4, 0);
        data.put_u32(at + CIV_SHUNNED as usize, -1);
        data.put_u32(at + CIV_SHUNNED as usize + 4, -1);
        data.put_u32(at + CIV_FLAVOURS as usize, 0);
        let text = format!("Civilization {k}\0");
        for (off, _) in CIV_TEXTS {
            data.put(at + off as usize, text.as_bytes());
        }
        cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_RACE, k);
        if let Some(&g) = cx.places.get("players_race") {
            cx.st.write32(g + cq::PLAYER_SIZE * k, k);
        }
    }
    let at = place_sparse(cx, &data)?;
    let t = turn(cx.ctx);
    t.civ = at;
    t.civ_count = cq::PLAYERS;
    scenario_array_named(cx, "civilizations", "scenario_civilization_count", at, cq::PLAYERS);
    cx.st.write32(cx.places["game"] + GAME_RACES, (1 << cq::PLAYERS) - 1);
    Ok(())
}

/// What a phase-player's money reads beyond its production phase (the module's doc).
pub fn money(cx: &mut Cx, q: &CityQuery, k: i64, player: i64) -> R<()> {
    let players = cx.places["players"];
    let (governments, difficulties) = {
        let t = turn(cx.ctx);
        (t.governments, t.difficulties)
    };
    for i in 0..GOVS {
        let g = governments + GOV_SIZE * i;
        let v = cx.rng.choice(&[0, 1, 1]);
        cx.st.write32(g + GOV_MAINTENANCE, v);
        // The rate cap and the field before the free units as the install's scenarios have them (5 to 10, and -1
        // or 0), and for the odd governments' 6 a cap of 3 or 4, which a scenario can hold (the GOVT reader reads
        // it unclamped), where player_limit_rates raises the third rate.
        let cap = cx.rng.choice(&[5, 6, 8, 10]);
        cx.st.write32(g + GOV_RATE_CAP, if cap == 6 && i & 1 != 0 { 3 + (i >> 1 & 1) } else { cap });
        let v = cx.rng.choice(&[M32, 0]);
        cx.st.write32(g + GOV_FREE_UNITS, v);
        for j in 0..3 {
            let v = cx.rng.choice(&[0, 1, 2, 3]);
            cx.st.write32(g + GOV_FREE_UNITS + 4 + 4 * j, v);
        }
        let v = cx.rng.choice(&[0, 1, 2, 3]);
        cx.st.write32(g + GOV_UNIT_COST, v);
    }
    for i in 0..DIFFS {
        let v = cx.rng.choice(&[0, 4, 8, 24]);
        cx.st.write32(difficulties + DIFF_SIZE * i + DIFF_FREE_SUPPORT, v);
        let v = cx.rng.choice(&[0, 0, 1, 2]);
        cx.st.write32(difficulties + DIFF_SIZE * i + DIFF_PER_CITY, v);
    }
    if q.types_at != 0 {
        for i in 0..q.types {
            let at = q.types_at + TYPE_SIZE * i;
            let v = cx.rng.choice(&[0, 1, 1, 1]);
            cx.st.write32(at + TYPE_REQUIRES_SUPPORT, v);
            let strategies = cx.rng.choice(&[0, 1, 2, 1 << 12, 1 << 12]);
            cx.st.write32(at + TYPE_STRATEGIES, strategies);
            for off in &uq::TYPE_WORDS[1..] {
                cx.st.write32(at + off, 0);
            }
            if strategies & (1 << 12) != 0 {
                cx.st.write32(at + 0xB0, 4);
            }
        }
    }
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let mut items = Vec::new();
    let units = if cx.rng.random() < 0.9 { cx.rng.randrange_to(5) } else { 0 };
    // Whole where a test copies a unit's move or despawn, which read them to their animation (unit_move.cpp's move, its
    // byte at 0x38D, idle until its art is loaded) and their flags (unit_life.cpp's despawn).
    let whole = [civ3_gen_stubs::marks::unit_move::MOVE_COPY, civ3_gen_stubs::marks::unit_move::DESPAWN_COPY].iter().any(|k| cx.guests.contains_key(*k));
    for _ in 0..units {
        // As far as the units' queries read them: to unknown_1ed, which a unit's turn clears and the military
        // test reads.
        let mut u = Sparse::new(if whole { uq::FULL_UNIT_SIZE } else { UNIT_1ED + 1 } as usize);
        world::unit_init(&mut u);
        if whole {
            u.put(uq::UNIT_ANIMATION_111 as usize, &[0]);
        }
        // Its owner, its race (the owner's, as a player's units are; in a spy's world every player's is the first
        // civilization's, which espionage_world gives them after this) and 0.
        let owner = if cx.rng.random() < 0.6 { k } else { cx.rng.randrange_to(cq::PLAYERS) };
        let race = if cx.ctx.get::<SpyWorld>().is_some() { 1 } else { read32(cx.st, players + cq::PLAYER_SIZE * owner + PLAYER_RACE) };
        u.put_u32(UNIT_OWNER as usize, owner);
        u.put_u32(UNIT_OWNER as usize + 4, race);
        u.put_u32(UNIT_OWNER as usize + 8, 0);
        u.put(UNIT_1ED as usize, &[0]);
        // Its name, empty as init leaves it, and its id, its slot's.
        u.put(UNIT_NAME as usize, &[0]);
        u.put_u32(UNIT_ID as usize, items.len() as i64);
        let unit_type = cx.rng.randrange_to(q.types.max(1));
        u.put_u32(UNIT_TYPE as usize, unit_type);
        // Near the city, on the map.
        let x = (q.x + cx.rng.randrange(-2, 3)).max(0).min(m.width - 1);
        let y = (q.y + cx.rng.randrange(-2, 3)).max(0).min(m.height - 1);
        u.put_u32(UNIT_X as usize, x);
        u.put_u32(UNIT_X as usize + 4, y);
        u.put_u32(UNIT_CONTAINER as usize, -1);
        // Worker queries count units' pending routes as well as their current tiles; their state and destination
        // are game fields.
        let state = cx.rng.choice(&[0, 1, 0x10, 0x11, 0x12, 0x13, 0x15, 0x16, 0x17, 0x18, 0x19]);
        u.put_u32(UNIT_STATE as usize, state);
        u.put_u32(0xB0, q.x);
        u.put_u32(0xB4, q.y);
        if cx.ctx.function == "military_advisor_advice" {
            // Its experience, an EXPR record's index (the game has four), which the advisor's weighing of its hit
            // points reads.
            u.put_u32(0x44, cx.rng.randrange_to(4));
        }
        let a = place_sparse(cx, &u)?;
        items.push(if cx.rng.random() < 0.05 { 0 } else { a + UNIT_ITEM });
    }
    // Its slots to a game list's capacity (unit_queries::capacity), empty past the units, including when no units
    // remain.
    let freed: Vec<usize> = (0..items.len()).filter(|i| items[*i] == 0).collect();
    let next_free = |i: usize| match freed.iter().position(|f| *f == i) {
        Some(p) if p + 1 < freed.len() => freed[p + 1] as i64,
        _ => -1,
    };
    let count = items.len() as i64;
    let mut bytes = le_words(items.iter().enumerate().flat_map(|(i, item)| [next_free(i), *item]));
    bytes.extend_from_slice(&uq::spare_slots(count));
    let array = place(cx, &bytes)?;
    let first_free = freed.first().map_or(-1, |f| *f as i64);
    cx.st.write(cx.places["unit_list"] + LIST_SLOTS, &le_words([array, first_free, freed.len() as i64, count - 1, uq::capacity(count)]));
    turn(cx.ctx).units = count;
    // Its count of units, at least those the list holds of it (a list's unit of another player's counts for that
    // one).
    let held = count + cx.rng.choice(&[0, 0, 1, 5]);
    cx.st.write32(player + PLAYER_UNIT_COUNT, held);
    if let Some(&g) = cx.places.get("players_unit_count") {
        cx.st.write32(g + cq::PLAYER_SIZE * k, held);
    }
    // Its tax rate in tenths, of the rates the game sets (real games' 0 to 9; the government's cap of 5 to 10 keeps
    // one of 10 rare).
    let v = cx.rng.randrange_to(10);
    cx.st.write32(player + PLAYER_TAX_RATE, v);
    // The other players' too, and their counts of units, which a trade's value weighs (at least the list's units of
    // each, as the phase player's).
    for j in 0..cq::PLAYERS {
        if j == k {
            continue;
        }
        let base = players + cq::PLAYER_SIZE * j;
        let v = cx.rng.randrange_to(10);
        cx.st.write32(base + PLAYER_TAX_RATE, v);
        let n = count + cx.rng.choice(&[0, 0, 1, 5]);
        cx.st.write32(base + PLAYER_UNIT_COUNT, n);
        if let Some(&g) = cx.places.get("players_unit_count") {
            cx.st.write32(g + cq::PLAYER_SIZE * j, n);
        }
    }
    // The research: a few TECH records of eras around the player's, whose prerequisites are earlier ones or none (a
    // scenario's are its records, which the editor gives), and the game's masks of who knows them (cq's, which have
    // room for more).
    let techs = PHASE_TECHS;
    let mut data = Sparse::new((TECH_SIZE * techs) as usize);
    let (real, flagged) = &*TECHS_REAL;
    // Those with flags (a few techs of a scenario's have each one), half of this world's few, so that its techs
    // have the flags the code asks for.
    for i in 0..techs {
        let at = (TECH_SIZE * i) as usize;
        // A real scenario's tech (its flags and the fields after them, which the AI's value of a tech reads), where
        // the install has them, with this world's cost, era, name and prerequisites.
        if !real.is_empty() {
            let pool = if !flagged.is_empty() && cx.rng.random() < 0.5 { flagged } else { real };
            data.put(at, cx.rng.choice_ref(pool));
        }
        let cost = cx.rng.choice(&[1, 3, 10, 40]);
        data.put_u32(at + TECH_COST as usize, cost);
        let era = cx.rng.choice(&[0, 0, 1, 2, -1]);
        data.put_u32(at + TECH_ERA as usize, era);
        data.put(at + TECH_NAME as usize, format!("Tech {i}\0").as_bytes());
        for j in 0..4 {
            let pre = if i != 0 && cx.rng.random() < 0.4 { cx.rng.randrange_to(i) } else { M32 };
            data.put_u32(at + TECH_PREREQUISITES as usize + 4 * j, pre);
        }
        // Keep the scenario's flags: replacing them with only the passage flag makes maps, communications, alliances
        // and mobilization unavailable in every generated game.
        if real.is_empty() {
            let v = cx.rng.choice(&[0, 0, 1, 0x20, 0x40, 0x41, 0x100, 0x200, 0x400, 0x800, 0x8000, 0x10000]);
            data.put_u32(at + TECH_FLAGS as usize, v);
        }
    }
    let records_at = place_sparse(cx, &data)?;
    {
        let t = turn(cx.ctx);
        t.tech_records = records_at;
        t.tech_records_count = techs;
        t.techs = techs;
    }
    cx.st.write32(cx.places["scenario_techs"], records_at);
    cx.st.write32(cx.places["scenario_tech_count"], techs);
    // The buildings' techs are of these records, as a scenario's are (the editor offers its TECH records), which the
    // world's buildings were made for more of: the one each needs and the one that makes it obsolete, which a city's
    // culture asks of its owner (city_culture.cpp's earns), each its own or none.
    let buildings = cx.places.get("scenario_buildings").and_then(|a| cx.st.read_word32(*a));
    let count = cx.places.get("scenario_building_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    if let Some(buildings) = buildings.filter(|_| count > 0) {
        for b in 0..count {
            for field in [cq::BUILDING_REQUIRED_TECH, cq::BUILDING_OBSOLETE_BY] {
                let at = buildings + cq::BUILDING_SIZE * b + field;
                if let Some(t) = cx.st.read_word32(at).map(|v| v as i32 as i64).filter(|t| *t >= techs) {
                    cx.st.write32(at, t % techs);
                }
            }
        }
    }
    let world_sizes = turn(cx.ctx).world_sizes;
    for i in 0..WSIZES {
        let v = cx.rng.choice(&[160, 200, 240, 320, 400]);
        cx.st.write32(world_sizes + WSIZE_SIZE * i + WSIZE_TECH_RATE, v);
    }
    for i in 0..DIFFS {
        // The cost factor, which a tech's cost divides by (the scenarios' are 4 to 20).
        let v = cx.rng.choice(&[4, 6, 10, 12, 20]);
        cx.st.write32(difficulties + DIFF_SIZE * i + DIFF_COST_FACTOR, v);
        // And the most turns of a government's transition, which an anarchy's length is held to (the scenarios' 0
        // to 4).
        let v = cx.rng.choice(&[0, 1, 2, 2, 3, 4]);
        cx.st.write32(difficulties + DIFF_SIZE * i + DIFF_TRANSITION, v);
    }
    let scenario = cx.places["scenario"];
    // The RULE section's research turns and future techs' cost, as the scenarios have them.
    let v = cx.rng.choice(&[0, 40, 100, 400]);
    cx.st.write32(scenario + RULES_FUTURE_COST, v);
    let v = cx.rng.choice(&[40, 50, 1, 400]);
    cx.st.write32(scenario + RULES_MAX_TURNS, v);
    let v = cx.rng.choice(&[4, 1]);
    cx.st.write32(scenario + RULES_MIN_TURNS, v);
    let v = cx.rng.choice(&[0, 1, 2, 3]);
    cx.st.write32(player + PLAYER_ERA, v);
    let v = cx.rng.choice(&[0, 5, 100, 5000]);
    cx.st.write32(player + PLAYER_BULBS, v);
    let research = if cx.rng.random() < 0.7 { cx.rng.randrange_to(techs) } else { cx.rng.choice(&[M32, techs]) };
    cx.st.write32(player + PLAYER_RESEARCH, research);
    let v = cx.rng.choice(&[0, 1, 3, 40]);
    cx.st.write32(player + PLAYER_RESEARCH_TURNS, v);
    // The Great Library's gift it noted: whether, the two players' names and the tech.
    let mut library = vec![cx.rng.choice(&[0u8, 0, 1])];
    library.extend_from_slice(b"First\0");
    library.extend_from_slice(&[0; 26]);
    library.extend_from_slice(if cx.rng.random() < 0.5 { &b"Second\0"[..] } else { &b"\0"[..] });
    cx.st.write(player + PLAYER_LIBRARY, &library);
    let v = cx.rng.randrange_to(techs);
    cx.st.write32(player + PLAYER_LIBRARY_TECH, v);
    // Its research goals (player.h's Ring): a start of 0 or 1 (as far as the games show it: the ring's methods are
    // not known), a few goals among the techs; its research the first of them, as the choice of one leaves it, or
    // the future techs (the count). Every slot holds a goal that it had, or none (0, as the player was made), which
    // the ring's code reads where it takes a goal off an empty ring (a person's reached goal after a research of
    // none).
    let start = cx.rng.choice(&[0, 0, 1]);
    let count_of: &[i64] = if research != M32 { &[1, 1, 2, 3, 5] } else { &[0, 0, 1, 2] };
    let goals = cx.rng.choice(count_of);
    let goal = |rng: &mut Random| if rng.random() < 0.8 { rng.randrange_to(techs) } else { techs };
    let ring: Vec<i64> = (0..256).map(|_| if cx.rng.random() < 0.3 { goal(cx.rng) } else { 0 }).collect();
    cx.st.write(player + PLAYER_RING_ITEMS, &le_words(ring));
    let items_at = player + PLAYER_RING_ITEMS;
    for i in 0..goals {
        let v = if i == 0 && research != M32 { research } else { goal(cx.rng) };
        cx.st.write32(items_at + 4 * ((start + i) % 256), v);
    }
    cx.st.write32(player + PLAYER_RING_START, start);
    cx.st.write32(player + PLAYER_RING_COUNT, goals);
    // The labels "turn" and "turns" (the table has them at 0x36c and 0x370): every dword around them points to one.
    if let Some(&labels) = cx.places.get("text_labels") {
        let texts = place(cx, b"turns\0")?;
        let words: Vec<i64> = (0..LABELS_AROUND / 4).map(|_| texts + cx.rng.choice(&[0, 0, 4, 5])).collect();
        // The table's room from its start, so that its address is one in the region.
        let table = cx.lay.place(cx.rng, LABELS_FIRST + LABELS_AROUND, 0)?;
        cx.st.write(table + LABELS_FIRST, &le_words(words));
        cx.st.write32(labels, table);
    }
    // The game's popup, as its person's choice of research uses it: as far as its flag at 0x1590 that it shows no
    // image (Popup::no_image_at, 0 or 1), which decides whether the picture is the popup's; its picture's field at
    // 0x13d8 and its image at 0x1508 are written or passed, not read. It has the room of one that is shown, as
    // popup_show's stub writes its button. Where the region has no room for it, its vtable within the data region,
    // over whatever is there.
    let popup_vtable = turn(cx.ctx).popup_vtable;
    match cx.lay.place(cx.rng, POPUP_SHOWN, 0) {
        Ok(popup) => {
            cx.st.write32(popup, popup_vtable);
            let v = cx.rng.choice(&[0, 0, 1]);
            cx.st.write32(popup + POPUP_NO_IMAGE, v);
            cx.st.write32(POPUP_FORM, popup);
        }
        Err(GenError::NoRoom(_)) => {
            let mut end = DATA + 0x200 + POPUP_SIZE;
            while end < DATA + DATA_SIZE - POPUP_REACH - 0x100 {
                if cx.lay.free(end - POPUP_SIZE, end) {
                    let popup = cx.lay.place_at(cx.rng, POPUP_SIZE, 0, Some(end))?;
                    cx.st.write32(popup, popup_vtable);
                    cx.st.write32(POPUP_FORM, popup);
                    break;
                }
                end += 0x40;
            }
        }
        Err(e) => return Err(e),
    }
    // Each RACE record's leader's gender (0 or 1), which the choice's text asks the leader's title by where the
    // player has no custom leader, where the field's bytes are free (phase_world's whole record has its own).
    let (civ, civ_count) = {
        let t = turn(cx.ctx);
        (t.civ, t.civ_count)
    };
    for i in 0..civ_count {
        let at = civ + CIV_SIZE * i + CIV_LEADER_GENDER;
        if cx.lay.free(at, at + 4) {
            cx.lay.place_at(cx.rng, 4, 0, Some(at + 4))?;
            cx.st.parts.push(vec![at, at + 4, civ + CIV_SIZE * i]);
            let v = cx.rng.randrange_to(2);
            cx.st.write32(at, v);
        }
    }
    // What a new tech reads: the tech of the fifth worker job (TFRM's +0x218), the civilization's free techs (its
    // vtable's slot 0x1c, civ_free_tech: one of the scenario's techs or none), and the scenario's LEAD records, by a
    // player's id less one: none, or one for each player and one before them, with a few free techs. Research asks
    // for job 4's tech. A pointer before a lone dword is not a TFRM array: its base can fall inside another fixture
    // object.
    let road_tech = if cx.rng.random() < 0.8 { cx.rng.randrange_to(techs) } else { cx.rng.choice(&[-1, techs]) };
    let mut jobs = Sparse::new((JOB_SIZE * JOBS) as usize);
    for i in 0..JOBS {
        let at = JOB_SIZE * i;
        jobs.put_u32(at as usize, 0);
        let tech = if at + JOB_TECH == TFRM_JOB_TECH { road_tech } else { M32 };
        jobs.put((at + JOB_TECH - 4) as usize, &le_words([1, tech, M32, M32]));
    }
    let at = place_sparse(cx, &jobs)?;
    uq::scenario_array(cx, "worker_jobs", at, JOBS);
    let (has_trait, free_tech) = {
        let t = turn(cx.ctx);
        (t.civ_has_trait, t.civ_free_tech)
    };
    let mut words = vec![has_trait];
    words.extend((1..CIV_SLOTS).map(|_| cx.rng.getrandbits(32)));
    words[(CIV_FREE_TECH / 4) as usize] = free_tech;
    let civ_vtable = place(cx, &le_words(words))?;
    for i in 0..civ_count {
        cx.st.write32(civ + CIV_SIZE * i, civ_vtable);
    }
    let leads = cx.rng.choice(&[0, 0, cq::PLAYERS]);
    cx.st.write32(scenario + SCENARIO_LEAD_COUNT, leads);
    let v = cx.rng.choice(&[-1, 0, 0]);
    cx.st.write32(scenario + SCENARIO_FIRST_HUMAN, v);
    // A scenario's leaders are of its civilizations past the barbarians' (1 and up in every LEAD record of the
    // install's scenarios): a RACE record for each player.
    if leads != 0 && civ_count < 2 {
        victory_civilizations(cx)?;
    }
    if leads != 0 {
        // Real scenarios' LEAD records (real_biq::leader), their start techs and units this world's records; else a
        // few fields of their own.
        let civ_count = turn(cx.ctx).civ_count;
        let mut data = vec![0u8; (LEAD_SIZE * (leads + 1)) as usize];
        for i in 0..leads + 1 {
            let at = (LEAD_SIZE * i) as usize;
            if !LEADS.is_empty() {
                let (rec, units, start) = cx.rng.choice_ref(&LEADS);
                let mut rec = rec.clone();
                let n = start.len() / 4;
                let free: Vec<i64> = (0..n.max(1)).map(|_| cx.rng.randrange_to(techs)).collect();
                let free = place(cx, &le_words(free))?;
                let m_ = units.len() / 8;
                let mut kinds = Vec::with_capacity(2 * m_.max(1));
                for _ in 0..m_.max(1) {
                    kinds.push(1);
                    kinds.push(cx.rng.randrange_to(q.types.max(1)));
                }
                let kinds = place(cx, &le_words(kinds))?;
                let mut put = |off: i64, v: i64| rec[off as usize..off as usize + 4].copy_from_slice(&(v as u32).to_le_bytes());
                put(LEAD_UNITS, if m_ != 0 { kinds } else { 0 });
                put(LEAD_TECHS, if n != 0 { free } else { 0 });
                // Its civilization and government, of this world's records.
                put(LEAD_CIV, cx.rng.randrange(1, civ_count));
                put(LEAD_GOVERNMENT, cx.rng.randrange(1, GOVS));
                data[at..at + LEAD_SIZE as usize].copy_from_slice(&rec);
            } else {
                let free: Vec<i64> = (0..2).map(|_| cx.rng.randrange_to(techs)).collect();
                let free = place(cx, &le_words(free))?;
                let mut put = |off: i64, v: i64| data[at + off as usize..at + off as usize + 4].copy_from_slice(&(v as u32).to_le_bytes());
                put(LEAD_CUSTOM, cx.rng.choice(&[0, 1]));
                put(LEAD_TECHS, free);
                put(LEAD_TECHS + 4, 0);
                put(LEAD_TECH_COUNT, cx.rng.choice(&[0, 1, 2]));
            }
        }
        let records_at = place(cx, &data)?;
        cx.st.write32(scenario + SCENARIO_LEADS, records_at + LEAD_SIZE);
        for i in 1..leads + 1 {
            let at = (LEAD_SIZE * i + LEAD_TECH_COUNT) as usize;
            if data[at..at + 4] == [0; 4] {
                ranges::reached(cx.st, Where::Address(records_at + LEAD_SIZE * i + LEAD_TECHS), Placed("leader-without-techs"), 4);
            }
        }
    }
    // The city a player names in a message (its stub), and the name of a leader that the stub of a player's gives
    // (marks::hall_of_fame::HOF_LEADER).
    cx.st.write32(NEAREST_CITY, q.cities[q.own as usize]);
    let leader = place(cx, b"Leader\0")?;
    cx.st.write32(HOF_LEADER, leader);
    // The players' contacts where the original reads them by another player. Contact is both ways
    // (invariants::relations), the other bits each side's.
    let first_four: Vec<usize> = (0..cq::PLAYERS as usize).collect();
    let contacts = invariants::contacts(cx.rng, &mut |rng| rng.choice(&[0, 0, 0x40]), 1. / 2., invariants::PLAYERS);
    invariants::toward(cx.st, players, PLAYER_CONTACT, &contacts, &first_four, 4);
    for j in 0..cq::PLAYERS {
        cx.st.write(cx.places["players_contact"] + cq::PLAYER_SIZE * j, &le_words(contacts[j as usize].iter().copied()));
    }
    Ok(())
}
