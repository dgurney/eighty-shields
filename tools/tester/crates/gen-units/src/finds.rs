//! What a unit's move and a goody hut read (civ3/game/unit_move.cpp's move, and unit_finds.cpp's
//! players::take_goody_hut, hut_kind, hut_outcome, hut_tribe and hut_unit_type) where the worlds left it unset, in the
//! tests that copy the hut's taking (HUT_COPY). A unit that moves onto a tile with a hut takes it (unit_move.cpp's
//! move), and so does a player whose territory comes to hold one (territory.cpp's give_tile), so the worlds of the
//! moves, the borders, the commands and the cities' new units meet huts as games do. The moves' world makes its own
//! (gen-moves' finds); this fills in only what no world wrote, after them all (slot map_cities), so that the worlds'
//! own draws stay as they were: the civilizations' traits, culture groups and tribes' names, the techs and who knows
//! them, the unit types' fields, the players' AI methods, races, difficulties, eras, research and counts, the game's
//! flags, cities, turn, players, races and tribes in use, the RULE's units and money, the nearest city's distances,
//! the stubs' new unit and city, the tiles' stacks of units, the network's queue of moves, the units' animations'
//! byte, the label of no city and the cities' methods. Each value is one the game's readers or its own code give.

use crate::unit_queries::{self as uq, CIVS, CIV_SIZE, DIFFS, PLAYER_SIZE, TYPE_SIZE};
use crate::{le_words, ljust, place};
use civ3_gen::harness::{GenResult, M32};
use civ3_gen::pack::choice_bytes;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::Phase;
use civ3_gen_stubs::marks::city_turn::SPAWNED_UNIT;
use civ3_gen_stubs::marks::unit_move::{CITY_MADE, CITY_MADE_MARK, HUT_CITY, HUT_COPY};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::world;

// A civilization's (biq/civilization.h): its head as far as the barbarian tribes' names (the first record's), and its
// culture group, whose 15 tribes a hut's message names from; the tribes (Game's tribes in use, 0x4c).
const CIV_HEAD: i64 = 0x18;
const CIV_NAMES: i64 = 0x14;
const CIV_GROUP: i64 = 0x90C;
const TRIBE_COUNT: i64 = 0x4C;
// A player's (player.h): its vtable, race, difficulty, treasury, era, research, units by AI strategy and in
// production, its military units, cities and units by type.
const PLAYER_VTABLE_SLOTS: i64 = 0x40;
const PLAYER_TECH_LIKING: i64 = 0x54;
const PLAYER_ATTITUDE: i64 = 0x84;
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_RESEARCH: i64 = 0xFC;
const PLAYER_BY_STRATEGY: i64 = 0x108;
const PLAYER_IN_PRODUCTION: i64 = 0x148;
const PLAYER_MILITARY_UNITS: i64 = 0x190;
const PLAYER_CITY_COUNT: i64 = 0x194;
const PLAYER_TYPE_COUNTS: i64 = 0x15F0;
// The game's (game.h): its flags, cities, turn, unknown_060, players played by a person and in the game, races in it,
// tribes in use and the techs' masks of who knows each.
const GAME_FLAGS: i64 = 0x24;
const GAME_CITIES: i64 = 0x38;
const GAME_TURN: i64 = 0x54;
const GAME_60: i64 = 0x60;
const GAME_HUMANS: i64 = 0x64;
const GAME_PLAYERS: i64 = 0x68;
const GAME_RACES: i64 = 0x6C;
const GAME_TRIBES: i64 = 0x70;
const TRIBES: usize = 0x4C;
const GAME_KNOWN: i64 = 0x4F4;
// A TECH record (biq/tech.h): its era, prerequisites and flags.
const TECH_SIZE: i64 = 0x74;
const TECH_ERA: i64 = 0x48;
const TECH_PREREQS: i64 = 0x58;
const TECH_FLAGS: i64 = 0x68;
const TECHS: i64 = 8;
// The hut's city as the stubs give it (player_create_city's): its id, owner, status and size, and the cities' methods
// that a hut's people joining it and a move call (city_add_population, unit_move.cpp's police: city_turn's
// CITY_METHODS).
const CITY_ROOM: usize = 0x3C0;
const CITY_SLOTS: i64 = 0x40;
const CITY_METHODS: [(i64, &str); 4] = [(0x38, "thiscall1"), (0x50, "thiscall0"), (0x54, "thiscall0"), (0x58, "thiscall1")];
// The text labels' offset of "no city" (labels.h), and the first that a world's table of them holds (unit_queries',
// select_transport's room): a table that holds both in one placement holds every label between.
const NO_CITY_LABEL: i64 = 0x7EC;
const FIRST_LABEL: i64 = 0x314;

// The network object's queue of moves' units (animation_queue.cpp's, 0x2000 of them), cleared.
const MOVE_UNITS: i64 = 0x44268;
static MOVE_ZEROS: std::sync::LazyLock<std::sync::Arc<[u8]>> = std::sync::LazyLock::new(|| vec![0u8; 4 * 0x2000].into());

/// The bytes of `data` at `base` that no write holds yet, each run of them one write.
fn fill_unwritten(cx: &mut Cx, base: i64, data: &Sparse) {
    for (off, bytes) in data.runs() {
        let mut k = 0;
        while k < bytes.len() {
            if cx.st.contains_write(base + (off + k) as i64) {
                k += 1;
                continue;
            }
            let start = k;
            while k < bytes.len() && !cx.st.contains_write(base + (off + k) as i64) {
                k += 1;
            }
            cx.st.write(base + (off + start) as i64, &bytes[start..k]);
        }
    }
}

/// Whether one placement of the layout holds `lo..hi`.
fn same_span(cx: &Cx, lo: i64, hi: i64) -> bool {
    cx.lay.used().iter().any(|(a, b)| *a <= lo && hi <= *b)
}

/// Whether `at..at + size` lies within what the layout placed, so that the hook may write it.
fn placed(cx: &Cx, at: i64, size: i64) -> bool {
    cx.lay.used().iter().any(|(lo, hi)| *lo <= at && at + size <= *hi)
}

/// The dword at `at` where no write holds it yet.
fn unset32(cx: &mut Cx, at: i64, v: impl FnOnce(&mut Cx) -> i64) {
    if !cx.st.contains_write(at) {
        let v = v(cx);
        cx.st.write32(at, v);
    }
}

fn named(cx: &Cx, name: &str) -> Option<i64> {
    cx.places.get(name).copied()
}

/// A written dword, or none.
fn written32(cx: &mut Cx, at: i64) -> Option<i64> {
    cx.st.read_written(at, 4).map(|b| i32::from_le_bytes(b.try_into().unwrap()) as i64)
}

/// The hook (unit_queries' module's).
pub fn hut_defaults(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(HUT_COPY) {
        return Ok(());
    }
    let players = cx.places["players"];
    let game = cx.places["game"];

    // The civilizations: whole records where a world placed none or only their vtables (unit_queries' rules), each
    // with has_trait and a culture group, mostly one of the stock rules' five (-1 now and then, which reads the
    // game's unknown_060 as its tribes, 0 in every game).
    if let Some(civs_at) = named(cx, "scenario_civilizations") {
        let civs = written32(cx, civs_at).filter(|a| *a != 0);
        let n = named(cx, "scenario_civilization_count").and_then(|g| written32(cx, g)).unwrap_or(CIVS).max(CIVS);
        let whole = civs.is_some_and(|a| placed(cx, a, CIV_SIZE * n));
        let base = if whole {
            civs.unwrap()
        } else {
            // Anew, with what a world wrote of each record's head (its vtable, and the first's barbarian tribes' names:
            // unit_commands' records).
            let a = cx.lay.place(cx.rng, CIV_SIZE * n, 0)?;
            for k in 0..n {
                let Some(head) = civs.map(|c| c + CIV_SIZE * k) else { continue };
                // Only the words the record's own placement holds: the others are other objects'.
                let own = (0..CIV_HEAD / 4).take_while(|w| same_span(cx, head, head + 4 * w + 4)).count() as i64;
                for w in 0..own {
                    if let Some(v) = written32(cx, head + 4 * w) {
                        cx.st.write32(a + CIV_SIZE * k + 4 * w, v);
                    }
                }
            }
            uq::scenario_array(cx, "civilizations", a, n);
            a
        };
        let has_trait = place(cx, &le_words([cx.guests["thiscall1"].entry()]))?;
        for k in 0..n {
            unset32(cx, base + CIV_SIZE * k, |_| has_trait);
            unset32(cx, base + CIV_SIZE * k + CIV_GROUP, |cx| if cx.rng.random() < 0.95 { cx.rng.randrange_to(5) } else { -1 });
        }
        // The barbarians' tribes' names (the first record's, 0x18 bytes each), which a move that takes a colony from the
        // screen player names its taker's tribe by (unit_move.cpp's move, tribe_name).
        if written32(cx, base + CIV_NAMES).is_none_or(|a| a == 0) {
            let names: Vec<u8> = (0..TRIBE_COUNT).flat_map(|t| ljust(format!("Tribe {t}").as_bytes(), 0x18)).collect();
            let a = place(cx, &names)?;
            cx.st.write32(base + CIV_NAMES, a);
        }
        unset32(cx, game + GAME_60, |_| 0);
    }

    // The techs, whole, where a world made none or only the fields it reads (unit_commands' flags): a hut's tech asks
    // each one's era and prerequisites, which are records of the scenario's (the editor's choices), or none; where a
    // world placed whole records, the fields it left.
    let mut techs = named(cx, "scenario_tech_count").and_then(|g| written32(cx, g)).unwrap_or(0);
    if let Some(at) = named(cx, "scenario_techs") {
        let old = written32(cx, at).filter(|a| *a != 0);
        let n = if old.is_some() && techs > 0 { techs } else { TECHS };
        let records = match old.filter(|a| placed(cx, *a, TECH_SIZE * n)) {
            Some(a) => a,
            None => {
                let mut records = Sparse::new((TECH_SIZE * n) as usize);
                for t in 0..n {
                    let flags = old.and_then(|a| written32(cx, a + TECH_SIZE * t + TECH_FLAGS));
                    let flags = flags.unwrap_or_else(|| uq::few(cx.rng, &[1, 7, 20], 0.3));
                    records.put_u32((TECH_SIZE * t + TECH_FLAGS) as usize, flags);
                }
                let a = crate::place_sparse(cx, &records)?;
                uq::scenario_array(cx, "techs", a, n);
                techs = n;
                a
            }
        };
        for t in 0..techs {
            let at = records + TECH_SIZE * t;
            unset32(cx, at + TECH_ERA, |cx| cx.rng.choice(&[0, 0, 1, 2, -1]));
            for p in 0..4 {
                unset32(cx, at + TECH_PREREQS + 4 * p, |cx| {
                    let tech = cx.rng.randrange_to(techs);
                    cx.rng.choice(&[-1, -1, tech])
                });
            }
        }
    }
    // Who knows each: a few of the first players.
    if written32(cx, game + GAME_KNOWN).is_none_or(|a| a == 0) {
        let known: Vec<i64> = (0..techs.max(1)).map(|_| (1..8).filter(|_| cx.rng.random() < 0.3).map(|p| 1i64 << p).sum()).collect();
        let a = place(cx, &le_words(known))?;
        cx.st.write32(game + GAME_KNOWN, a);
    }

    // The unit types' fields where a world placed whole records and left some (territory's, of a class and strategies
    // alone): unit_queries' records' (a PRTO record's values as the editor allows them), which a hut's unit asks
    // (hut_unit_type) and a unit's move (its strengths, capacity and abilities: unit_move.cpp's police and move).
    let types = named(cx, "scenario_unit_types").and_then(|g| written32(cx, g)).filter(|a| *a != 0);
    let count = named(cx, "scenario_unit_type_count").and_then(|g| written32(cx, g)).unwrap_or(0);
    if let Some(types) = types.filter(|t| count > 0 && placed(cx, *t, TYPE_SIZE * count)) {
        let full = uq::unit_types(cx.rng, count);
        fill_unwritten(cx, types, &full);
    }

    // The players: their AI's liking of a tech and attitude, race, difficulty, era, research, treasury, units by
    // strategy and in production, military units, cities and units by type, where a world left them.
    let vtable = {
        let mut words: Vec<i64> = (0..PLAYER_VTABLE_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
        words[(PLAYER_TECH_LIKING / 4) as usize] = cx.guests["player_tech_value"].entry();
        words[(PLAYER_ATTITUDE / 4) as usize] = cx.guests["player_attitude"].entry();
        place(cx, &le_words(words))?
    };
    let (race_at, difficulty_at, key_at, rest_at, cities_at) = (
        named(cx, "players_race"),
        named(cx, "players_difficulty"),
        named(cx, "players_gold_key"),
        named(cx, "players_gold_rest"),
        named(cx, "players_city_count"),
    );
    for k in 0..32 {
        let off = PLAYER_SIZE * k;
        let at = players + off;
        unset32(cx, at, |_| vtable);
        let civs = named(cx, "scenario_civilization_count").and_then(|g| written32(cx, g)).unwrap_or(CIVS).max(CIVS);
        for (global, v) in [
            (race_at, if k == 0 { 0 } else { 1 + (k - 1) % (civs - 1) }),
            (difficulty_at, k % DIFFS),
        ] {
            if let Some(g) = global {
                unset32(cx, g + off, |_| v);
            }
        }
        unset32(cx, at + PLAYER_ERA, |cx| cx.rng.choice(&[0, 0, 0, 1]));
        unset32(cx, at + PLAYER_RESEARCH, |cx| if techs > 0 && cx.rng.random() < 0.5 { cx.rng.randrange_to(techs) } else { -1 });
        for (global, choices) in [(key_at, &[0i64, 0, 10, 100][..]), (rest_at, &[0, 25, 100, 1000][..]), (cities_at, &[0, 1, 2, 5][..])] {
            if let Some(g) = global {
                unset32(cx, g + off, |cx| cx.rng.choice(choices));
            }
        }
        unset32(cx, at + PLAYER_CITY_COUNT, |cx| cx.rng.choice(&[0, 1, 2, 5]));
        unset32(cx, at + PLAYER_MILITARY_UNITS, |cx| cx.rng.choice(&[0, 1, 3, 10]));
        for array in [PLAYER_BY_STRATEGY, PLAYER_IN_PRODUCTION] {
            if !cx.st.contains_write(at + array) {
                let counts = choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5], 32);
                cx.st.write(at + array, &counts);
            }
        }
        if count > 0 && written32(cx, at + PLAYER_TYPE_COUNTS).is_none_or(|a| a == 0) {
            let counts = choice_bytes(cx.rng, 2, &[0, 0, 0, 1, 3], count as usize);
            let a = place(cx, &counts)?;
            cx.st.write32(at + PLAYER_TYPE_COUNTS, a);
        }
    }

    // The game's: its flags, cities, turn, players and tribes in use.
    unset32(cx, game + GAME_FLAGS, |cx| cx.rng.choice(&[0, 0, 0x400]));
    unset32(cx, game + GAME_CITIES, |cx| cx.rng.choice(&[0, 1, 4, 9]));
    unset32(cx, game + GAME_TURN, |cx| cx.rng.choice(&[0, 10, 50, 51, 200]));
    unset32(cx, game + GAME_PLAYERS, |cx| cx.rng.choice(&[0xF, 0x7, 0x3, 0xB]));
    // Its players played by a person and its races in the game, a bit per RACE record of a player in it (game.h), which
    // a hut of a civilization of culture group -1 reads as tribes in use (hut_tribe's 15 bytes below them).
    unset32(cx, game + GAME_HUMANS, |cx| cx.rng.choice(&[0, 2, 2, 6]));
    if !cx.st.contains_write(game + GAME_RACES) {
        let bits = written32(cx, game + GAME_PLAYERS).unwrap_or(0);
        let mut races = 0;
        if let Some(g) = race_at {
            for k in 0..32 {
                if bits >> k & 1 != 0
                    && let Some(r) = written32(cx, g + PLAYER_SIZE * k).filter(|r| (0..32).contains(r))
                {
                    races |= 1 << r;
                }
            }
        }
        cx.st.write32(game + GAME_RACES, races);
    }
    if !cx.st.contains_write(game + GAME_TRIBES) {
        let tribes = choice_bytes(cx.rng, 1, &[0, 0, 1], TRIBES);
        cx.st.write(game + GAME_TRIBES, &tribes);
    }

    // The RULE's units and money resource, any of the records (biq_rules_read), and the nearest city's distances,
    // which find_nearest_city's stub leaves as it found them.
    for name in ["scenario_start_unit_1", "scenario_basic_barbarian"] {
        if let Some(a) = named(cx, name)
            && count > 0
        {
            unset32(cx, a, |cx| cx.rng.randrange_to(count));
        }
    }
    if let Some(a) = named(cx, "scenario_default_money_resource") {
        unset32(cx, a, |_| M32);
    }
    for name in ["nearest_city_steps", "nearest_city_distance"] {
        if let Some(a) = named(cx, name) {
            unset32(cx, a, |cx| cx.rng.choice(&[0, 1, 2, 4, 9]));
        }
    }

    // The unit a hut gives (player_spawn_unit's stub's), as the moves' world has it: a new unit of a type and owner.
    if !cx.st.contains_write(SPAWNED_UNIT) && count > 0 {
        let mut spawned = Sparse::new(uq::FULL_UNIT_SIZE as usize);
        world::unit_init(&mut spawned);
        spawned.put(0x38D, &[0]);
        spawned.put_u32(uq::UNIT_TYPE as usize, cx.rng.randrange_to(count));
        spawned.put_u32(uq::UNIT_OWNER as usize, cx.rng.randrange_to(4));
        let a = crate::place_sparse(cx, &spawned)?;
        cx.st.write32(SPAWNED_UNIT, a);
    }

    // The tiles' stacks of units, which a move takes a unit off and puts it on (unit_move.cpp's leave_tile,
    // tile_units::enter), where no world made them (the list unwritten, or cleared, whose no_unit of 0 a walk of a
    // tile's units never ends at: the game's list holds -1, unit.h's TileUnits): each tile's chain of the slots of the
    // units on it, as the game keeps them for every unit.
    if let Some(&list) = cx.places.get("tile_units")
        && written32(cx, list + uq::LIST_SLOTS).is_none_or(|a| a == 0)
        && let Some(m) = cx.ctx.world_map.clone()
    {
        let mut on: Vec<(i64, i64)> = Vec::new();
        if let Some(units) = named(cx, "unit_list")
            && let (Some(slots), Some(last)) = (written32(cx, units + 4), written32(cx, units + 0x10))
        {
            for k in 0..=last.max(-1) {
                let Some(item) = written32(cx, slots + 8 * k + 4).filter(|i| *i != 0) else { continue };
                let u = item - 0x1C;
                let place = (written32(cx, u + uq::UNIT_ID), written32(cx, u + uq::UNIT_X), written32(cx, u + uq::UNIT_Y));
                if let (Some(id), Some(x), Some(y)) = place {
                    on.push((uq::tile_of(&m, x, y), id));
                }
            }
        }
        let mut entries: Vec<(i64, i64)> = Vec::new();
        for t in m.pool.iter().chain([&m.dummy]) {
            let mut head = -1;
            for (_, id) in on.iter().rev().filter(|(at, _)| at == t) {
                entries.push((head, *id));
                head = entries.len() as i64 - 1;
            }
            cx.st.write32(t + uq::TILE_UNIT, head);
        }
        let count = entries.len() as i64;
        let mut bytes = crate::slots(entries);
        bytes.extend_from_slice(&uq::spare_slots(count));
        let at = place(cx, &bytes)?;
        cx.st.write32(list + uq::LIST_SLOTS, at);
        cx.st.write32(list + uq::LIST_LAST, count - 1);
        cx.st.write32(list + uq::NO_UNIT, M32);
        uq::list_room(cx.st, list, count.max(1));
    }

    // The network game's queue of moves, whose units' ids a move looks for in all its entries (animation_queue.cpp's
    // move_queued), where no world made one: cleared, as the object starts (mp_object, mp_init's).
    if let Some(&mp) = cx.places.get("mp_object")
        && !cx.st.contains_write(mp + MOVE_UNITS)
    {
        cx.st.write_shared(mp + MOVE_UNITS, MOVE_ZEROS.clone());
    }

    // The units' animations' byte that a move reads (unit_move.cpp's move: Animation+0x111, the unit's 0x38d) where a
    // world left it: clear as the constructor leaves it (animation_construct, 0x004022c7), or set, as it is once
    // the unit is drawn.
    if let Some(list) = named(cx, "unit_list")
        && let (Some(slots), Some(last)) = (written32(cx, list + 4), written32(cx, list + 0x10))
    {
        for k in 0..=last.max(-1) {
            let Some(item) = written32(cx, slots + 8 * k + 4).filter(|i| *i != 0) else { continue };
            let at = item - 0x1C + 0x38D;
            if same_span(cx, item - 0x1C, at + 1) && !cx.st.contains_write(at) {
                let v = cx.rng.choice(&[0, 1, 1]) as u8;
                cx.st.write(at, &[v]);
            }
        }
    }

    // The text label of no city (labels.h's no_city, 0x7ec), which a move that takes the screen player's colony names
    // where no city of its is near (unit_move.cpp's move), a text of its own, where a world's table of labels
    // reaches no further: the table anew, with the labels it held.
    if let Some(&labels) = cx.places.get("text_labels")
        && let Some(table) = written32(cx, labels).filter(|a| *a != 0)
        && !placed(cx, table + FIRST_LABEL, NO_CITY_LABEL + 4 - FIRST_LABEL)
    {
        // The labels the table held: those in one placement with its first (unit_queries' are two words of their own,
        // a battle's a table from the start).
        let mut words = Sparse::new((NO_CITY_LABEL + 4) as usize);
        let first = (0..=FIRST_LABEL / 4).find(|k| same_span(cx, table + 4 * k, table + FIRST_LABEL + 4)).unwrap_or(FIRST_LABEL / 4);
        for k in first..=NO_CITY_LABEL / 4 {
            if !same_span(cx, table + 4 * first, table + 4 * k + 4) {
                break;
            }
            if let Some(v) = written32(cx, table + 4 * k) {
                words.put_u32((4 * k) as usize, v & M32);
            }
        }
        let text = place(cx, b"no city\0")?;
        words.put_u32(NO_CITY_LABEL as usize, text);
        let a = crate::place_sparse(cx, &words)?;
        cx.st.write32(labels, a);
    }

    // The city a hut founds (player_create_city's stub's), which the game makes wherever the hut's site check passes
    // and the city list has room (city_founding.cpp:283-287, CITY_MADE): its id, owner, size and methods.
    let city_vtable = {
        let mut words: Vec<i64> = (0..CITY_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
        for (slot, guest) in CITY_METHODS {
            words[(slot / 4) as usize] = cx.guests[guest].entry();
        }
        place(cx, &le_words(words))?
    };
    if !cx.st.contains_write(HUT_CITY) {
        let mut city = Sparse::new(CITY_ROOM);
        city.put_u32(0x20, cx.rng.randrange_to(4));
        city.put(0x28, &[cx.rng.randrange_to(4) as u8]);
        city.put_u32(0x30, 0);
        city.put_u32(0x138, 1);
        let a = crate::place_sparse(cx, &city)?;
        cx.st.write32(HUT_CITY, a);
    }
    unset32(cx, CITY_MADE, |_| CITY_MADE_MARK);
    // The cities' methods, which a unit's move calls of a city on the tiles it leaves and enters (unit_move.cpp's
    // police and move: City's slot 0x38), where a world gave its cities none; the hut's city's too.
    let mut cities = Vec::new();
    if let Some(list) = named(cx, "city_list")
        && let (Some(slots), Some(last)) = (written32(cx, list + 4), written32(cx, list + 0x10))
    {
        for k in 0..=last.max(-1) {
            if let Some(item) = written32(cx, slots + 8 * k + 4).filter(|i| *i != 0) {
                cities.push(item - 0x1C);
            }
        }
    }
    if let Some(hut) = written32(cx, HUT_CITY) {
        cities.push(hut);
    }
    for city in cities {
        if placed(cx, city, 4) {
            unset32(cx, city, |_| city_vtable);
        }
    }
    Ok(())
}
