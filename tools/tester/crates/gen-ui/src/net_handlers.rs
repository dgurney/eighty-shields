//! The received messages of the handlers of civ3/net/received_{combat,city_orders,deals,step,un}.cpp,
//! civ3/net/received.cpp's switch and civ3/ui/diplomacy_network.cpp (net_received.rs's
//! `mp-received:<kind>` for these kinds), and the kinds of the diplomacy screen's table in a network
//! game (`mp-offer-*`).
//!
//! A handler that looks its objects up by id takes the world of its callees' own tests, which its
//! overrides.toml entry names (`world`): the message names that world's objects by id (now and then
//! one the lists no longer hold, as a message's step can come after the object's loss), and its other
//! fields are what the sender writes, in the ranges its callers give. Without such a world (the switch's
//! test) the commands' world's objects are named.

use civ3_gen::args::Val;
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::Sparse;
use civ3_gen_engine::common::R;
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::unit_queries::Query;
use civ3_gen_units::{place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::diplomacy_screen::{LastForm, ITEM_COUNTS};

const PLAYER_SIZE: i64 = 0x20E4;
const OBJECT_ID: i64 = 0x20;
/// A list's item: an object's address past its first 0x1c bytes (the lists' items, 0x00477523).
const LIST_ITEM: i64 = 0x1C;
const UNIT_X: i64 = 0x24;
const UNIT_Y: i64 = 0x28;
const UNIT_OWNER: i64 = 0x34;
const UNIT_STATUS: i64 = 0x48;
const UNIT_OPPONENT: i64 = 0x22C + 0x1C;
const CITY_X: i64 = 0x24;
const CITY_Y: i64 = 0x26;
const CITY_OWNER: i64 = 0x28;
const CITY_CITIZENS: i64 = 0xDC;
const CITIZEN_ITEM: i64 = 0x1C;
const CITIZEN_INDEX: i64 = 0x138;
const PLAYER_ESPIONAGE: i64 = 0x1848;
const ESPIONAGE_SIZE: i64 = 0x3C;
const MAIN_SCREEN_CURRENT_UNIT: i64 = 0x4D74;
const GAME_PREFERENCES: i64 = 0x20;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_HUMANS: i64 = 0x64;
const PLAYER_ID: i64 = 0x1C;
/// The network object's (mp_object.h): the marks of the deal's acceptance (globals'), the
/// election's votes, voters and candidates, the abandonments' queue and the audiences' waits.
const MP_UN_VOTES: i64 = 0x21A8;
const MP_UN_VOTED: i64 = 0x2228;
const MP_UN_CANDIDATES: i64 = 0x2248;
const MP_AUDIENCE_WAITS: i64 = 0x209C;
const MP_INTERVAL: i64 = 0x211C;
const MP_MOST_UNITS: i64 = 0x2080;
const MP_MOST_CITIES: i64 = 0x2084;
/// The diplomacy form's (diplomacy_form.h): the other party, its lists of offers and items.
const FORM_OTHER: i64 = 0xE98;
const FORM_THEIR_OFFERS: i64 = 0xF80;
const FORM_OUR_OFFERS: i64 = 0x1180;
const FORM_ITEMS: i64 = 0x13A0;
/// The espionage screen's bytes that the handler of a mission reads (advisor_espionage.h).
const ESPIONAGE_RESTART: i64 = 0x4099;
const ESPIONAGE_SELECTED: i64 = 0x4084;

/// The kinds of this file and their sizes, mp_message_make's as each sender gives them (the
/// binary's `push size; push kind` before each call of 0x0047b420).
pub fn size_of(kind: i64) -> Option<i64> {
    Some(match kind {
        0x0B => 0x14C,
        0x0C | 0x5E => 0x30,
        0x0D | 0x5C | 0x2D | 0x67 | 0x49 | 0x6E => 0x44,
        0x0E | 0x0F | 0x48 | 0x4B | 0x63 | 0x36 => 0x40,
        0x14 => 0x444,
        0x15 | 0x1C | 0x46 | 0x5D | 0x32 | 0x3D | 0x3F | 0x40 | 0x42 | 0x43 => 0x3C,
        0x1A => 0x134,
        0x19 | 0x26 => 0x4C,
        0x22 | 0x23 | 0x2A | 0x2C | 0x2E | 0x3C | 0x50 | 0x5A => 0x34,
        0x24 | 0x34 | 0x65 => 0x48,
        0x25 => 0x3998,
        0x29 => 0x140,
        0x2B | 0x2F | 0x30 | 0x37 | 0x38 | 0x39 | 0x44 | 0x47 | 0x56 | 0x6C | 0x72 => 0x38,
        0x33 => 0xE8,
        0x3A => 0x44,
        0x3B => 0x54,
        0x41 => 0x70,
        0x55 => 0x50,
        _ => return None,
    })
}

/// The kinds of the switch's table (0x0046f8b0's, the kinds 0x0b to 0x73) whose cases it has, and
/// some it has none of, which its default leaves: a message of any of them, as the poll keeps them.
/// A revolution's (0x2a) case runs player_start_revolution (0x0046fc89) on the commands' world, its
/// player's vtable answering the AI's choice of government (`revolution`).
pub const SWITCH_KINDS: &[i64] = &[
    0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E,
    0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x34, 0x36, 0x37,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B,
    0x4E, 0x4F, 0x50, 0x53, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x64,
    0x65, 0x66, 0x67, 0x6B, 0x6C, 0x6D, 0x6E, 0x71, 0x72, 0x73,
];

/// The id of an object that the list holds, as the handlers look it up (the index of its slot): the
/// object's where the list holds it, else another's the list holds. A world whose list holds none (its
/// object made for a test that passes it) gets the list the game has, holding the object at its id.
fn held_id(cx: &mut Cx, object: i64, list: &str) -> R<i64> {
    let held = civ3_gen_units::finds::list_items(cx, list);
    let slots = civ3_gen_units::finds::list_slots(cx, list);
    if let Some(k) = held.iter().position(|o| *o == object && object != 0) {
        return Ok(slots[k]);
    }
    if !slots.is_empty() || object == 0 {
        return Ok(if slots.is_empty() { M32 } else { cx.rng.choice(&slots) });
    }
    let id = cx.st.read_word32(object + OBJECT_ID).filter(|v| (0..0x100).contains(v)).unwrap_or(0);
    cx.st.write32(object + OBJECT_ID, id);
    let items = (0..=id).map(|k| if k == id { (-1, object + LIST_ITEM) } else { (-1, 0) });
    let at = civ3_gen_units::place(cx, &civ3_gen_units::slots(items))?;
    let l = cx.places[list];
    cx.st.write32(l + civ3_gen_units::unit_queries::LIST_SLOTS, at);
    cx.st.write32(l + civ3_gen_units::unit_queries::LIST_LAST, id);
    civ3_gen_units::unit_queries::list_room(cx.st, l, id + 1);
    Ok(id)
}

/// The kinds whose cases the switch has inline.
const INLINE_KINDS: &[i64] = &[
    0x0E, 0x15, 0x1A, 0x1C, 0x22, 0x29, 0x2A, 0x2B, 0x2C, 0x2E, 0x2F, 0x30, 0x32, 0x36, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D,
    0x3F, 0x40, 0x41, 0x42, 0x43, 0x47, 0x5A, 0x6E,
];

/// A world's value (overrides.toml's `world`), the `n`th of its kind.
fn world(cx: &Cx, base: &str, n: usize) -> Option<i64> {
    cx.ctx.world_args.iter().filter(|(b, _)| *b == base).nth(n).map(|(_, v)| v.int())
}

fn wint(cx: &Cx, base: &str) -> i64 {
    world(cx, base, 0).unwrap_or_else(|| panic!("mp-received: the entry's world needs a {base}"))
}

/// An object's id, or now and then one its list no longer holds (above its last, or -1).
fn id_or_lost(cx: &mut Cx, object: i64, list: &str) -> i64 {
    if object != 0 && cx.rng.random() < 0.85 {
        read32(cx.st, object + OBJECT_ID)
    } else {
        let last = read32(cx.st, cx.places[list] + 0x10);
        cx.rng.choice(&[-1, last + 1]) & M32
    }
}

/// The commands' world's unit (unit_commands::make_world), where the test has it.
fn command_unit(cx: &Cx) -> i64 {
    cx.ctx.get::<Query>().map_or(0, |q| q.unit)
}

fn command_city(cx: &mut Cx) -> i64 {
    let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
    if cities.is_empty() { 0 } else { cx.rng.choice(&cities) }
}

/// A player's index of its record's address.
fn index_of(cx: &Cx, player: i64) -> i64 {
    (player - cx.places["players"]) / PLAYER_SIZE
}

/// The player of a world's player (its record's address), or one of the game's.
fn player_of(cx: &mut Cx, base: &str) -> i64 {
    match world(cx, base, 0) {
        Some(p) => index_of(cx, p),
        None => a_player(cx),
    }
}


/// The players' vtable's slot that an AI's choice of government after its anarchy calls
/// (player_choose_government's best_government_slot, 0x0055cbdd), the AI's answer: a government of
/// the scenario's or none (answers.rs), as the phase's world has it. Where the commands' world gave the
/// players their vtable (finds.rs) its slot is set; else every player gets one of random slots but that
/// one, which the revolution alone calls.
fn revolution(cx: &mut Cx) -> R<()> {
    const PLAYER_BEST_GOVERNMENT: i64 = 0x1C;
    const PLAYER_VTABLE_SLOTS: i64 = 0x40;
    const PLAYERS: i64 = 32;
    let players = cx.places["players"];
    let answer = cx.guests["player_best_government"].entry();
    let vtable = match cx.st.read_word32(players).filter(|v| *v != 0) {
        Some(v) => v,
        None => {
            let words: Vec<u8> = (0..PLAYER_VTABLE_SLOTS).flat_map(|_| (cx.rng.getrandbits(32) as u32).to_le_bytes()).collect();
            let v = civ3_gen_units::place(cx, &words)?;
            for k in 0..PLAYERS {
                cx.st.write32(players + PLAYER_SIZE * k, v);
            }
            v
        }
    };
    cx.st.write32(vtable + PLAYER_BEST_GOVERNMENT, answer);
    Ok(())
}

/// A player of the game: the people's 1 to 8 mostly.
fn a_player(cx: &mut Cx) -> i64 {
    if cx.rng.random() < 0.8 { cx.rng.randrange(1, 9) } else { cx.rng.choice(&[0, 9, 31]) }
}

/// The network game's session (multiplayer_state's host or client, 4 or 5, as a received message's)
/// and type (mp_game_type, the setup's 0 to 2).
fn session(cx: &mut Cx) {
    if let Some(a) = cx.places.get("multiplayer_state").copied() {
        let s = cx.rng.choice(&[4, 5]);
        cx.st.write32(a, s);
    }
    let t = cx.rng.randrange_to(3);
    cx.st.write32(cx.places["mp_game_type"], t);
}

/// The main screen's selected unit (the unit, another or none) and the preference that the next unit
/// is selected, which the handlers of a unit's command end with.
fn selection(cx: &mut Cx, unit: i64) {
    let other = command_unit(cx);
    let current = cx.rng.choice(&[unit, unit, 0, other]);
    cx.st.write32(cx.places["main_screen"] + MAIN_SCREEN_CURRENT_UNIT, current);
    let prefs = cx.st.read_word32(cx.places["game"] + GAME_PREFERENCES).unwrap_or(0) & !0x4000_0000;
    let pick = if cx.rng.random() < 0.5 { 0x4000_0000 } else { 0 };
    cx.st.write32(cx.places["game"] + GAME_PREFERENCES, prefs | pick);
}

/// Where the sender had the unit: mostly where it is, else a tile next to it.
fn sender_place(cx: &mut Cx, unit: i64) -> (i64, i64) {
    if unit == 0 {
        return (cx.rng.randrange_to(8), cx.rng.randrange_to(8));
    }
    let (x, y) = (read32(cx.st, unit + UNIT_X), read32(cx.st, unit + UNIT_Y));
    if cx.rng.random() < 0.8 {
        (x, y)
    } else {
        let (dx, dy) = cx.rng.choice(&[(1, 1), (-1, 1), (1, -1), (-1, -1)]);
        (x + dx, y + dy)
    }
}

/// The unit of the move worlds (move-unit, strike-unit) or the commands' world.
fn the_unit(cx: &Cx) -> i64 {
    ["move-unit", "strike-unit"].iter().find_map(|b| world(cx, b, 0)).unwrap_or_else(|| command_unit(cx))
}

/// The tile of a move world (move-x, move-y), or near the unit.
fn the_tile(cx: &mut Cx, unit: i64) -> (i64, i64) {
    match (world(cx, "move-x", 0), world(cx, "move-y", 0)) {
        (Some(x), Some(y)) => (x, y),
        _ => sender_place(cx, unit),
    }
}

/// The battle's flags of the cities (mp_city_flags, by id): set or not.
fn city_flags(cx: &mut Cx) {
    let at = cx.places["mp_city_flags"];
    let flags: Vec<u8> = (0..0x200).map(|_| u8::from(cx.rng.random() < 0.5)).collect();
    cx.st.write(at, &flags);
}

/// A unit's opponent in a network game's battle: mostly none.
fn opponent(cx: &mut Cx, unit: i64) {
    if unit != 0 {
        let o = if cx.rng.random() < 0.85 { -1 } else { read32(cx.st, unit + OBJECT_ID) };
        cx.st.write32(unit + UNIT_OPPONENT, o & M32);
    }
}

/// The screen player: mostly the player, else another.
fn screen_is(cx: &mut Cx, player: i64) {
    let screen = if cx.rng.random() < 0.6 { player } else { a_player(cx) };
    cx.st.write32(cx.places["screen_player"], screen);
}

/// A city's citizen's index in its list, of one the list holds.
fn citizen_indices(cx: &mut Cx, city: i64) -> Vec<i64> {
    let slots = read32(cx.st, city + CITY_CITIZENS + 4);
    let last = read32(cx.st, city + CITY_CITIZENS + 0x10);
    if slots == 0 {
        return Vec::new();
    }
    (0..=last).filter(|i| read32(cx.st, slots + 8 * i + 4) != 0).collect()
}

/// A short name, of the bytes a person types.
fn name(cx: &mut Cx, m: &mut Sparse, at: usize, most: usize) {
    let n = cx.rng.randrange(1, most as i64) as usize;
    let text: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcdefghijklmnopqrstuvwxyz ABCDEF")).collect();
    m.put(at, &text);
    m.put(at + n, &[0]);
}

/// The message of a kind of this file, its fields past the head; false for another kind.
pub fn fill(cx: &mut Cx, kind: i64, m: &mut Sparse, edge: Option<usize>) -> R<bool> {
    session(cx);
    match kind {
        // 0x00470ee0: the screen player, the unit, the tile, the city's name and the governor's
        // settings; and the unit's flag of its sent founding (0x200), which the sender set.
        0x0B => {
            let unit = the_unit(cx);
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, id_or_lost(cx, unit, "unit_list"));
            let (x, y) = the_tile(cx, unit);
            m.put_u32(0x38, x & M32);
            m.put_u32(0x3C, y & M32);
            name(cx, m, 0x40, 0x18);
            for at in [0x140, 0x144, 0x148] {
                m.put_u32(at, cx.rng.choice(&[0, 1, 0x10, 0x33, 0xFF]));
            }
            // The city the founding's stub gives (HUT_CITY), whose AI's choice of production (its vtable's
            // slot 0x58) the handler calls.
            let hut = read32(cx.st, civ3_gen_stubs::marks::unit_move::HUT_CITY);
            if hut != 0 {
                let vtable = civ3_gen_engine::common::table(cx, &[(0x58, "thiscall1")])?;
                cx.st.write32(hut, vtable);
            }
            if unit != 0 {
                let s = read32(cx.st, unit + UNIT_STATUS) | 0x200;
                cx.st.write32(unit + UNIT_STATUS, s);
                let owner = read32(cx.st, unit + UNIT_OWNER);
                screen_is(cx, owner);
            }
            selection(cx, unit);
        }
        // The host's step: the head alone; and the network object's state that the step reads: the
        // abandonments' queue, the audiences' waits, the interval and the timer.
        0x0C => {
            step_state(cx);
            cx.st.write32(cx.places["mp_waiting"], 0);
        }
        // mp_send_battle and mp_send_capture: the screen player, the unit, a direction and where the
        // unit was; the cities' battle flags, the unit's opponent and the selection.
        0x0D | 0x5C => {
            let unit = the_unit(cx);
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, id_or_lost(cx, unit, "unit_list"));
            let direction = world(cx, "move-direction", 0).unwrap_or_else(|| cx.rng.randrange(1, 9));
            m.put_u32(0x38, direction);
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x3C, x & M32);
            m.put_u32(0x40, y & M32);
            city_flags(cx);
            opponent(cx, unit);
            selection(cx, unit);
        }
        // mp_send_air_action: the unit, a tile, a mission (the eight, and now and then none of them)
        // and where it was.
        0x34 => {
            let unit = the_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            let (x, y) = the_tile(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            let action = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(9),
            };
            m.put_u32(0x3C, action);
            let (ux, uy) = sender_place(cx, unit);
            m.put_u32(0x40, ux & M32);
            m.put_u32(0x44, uy & M32);
            selection(cx, unit);
        }
        // 0x0046bf10's airdrop's end: the unit, the tile and whether it drops its passengers.
        0x4B => {
            let unit = the_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            let (x, y) = the_tile(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            m.put(0x3C, &[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
        }
        // mp_send_defensive_bombard: the bombarder and the attacker of the world.
        0x44 => {
            let bombarder = world(cx, "query-bombarder", 0).unwrap_or_else(|| command_unit(cx));
            let attacker = world(cx, "query-near", 0).unwrap_or(0);
            m.put_u32(0x30, id_or_lost(cx, bombarder, "unit_list"));
            m.put_u32(0x34, id_or_lost(cx, attacker, "unit_list"));
        }
        // mp_send_missile_tile: the missile and the tile.
        0x46 => {
            let unit = the_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            let (x, y) = the_tile(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
        }
        // mp_send_interception and 0x0046bf10's outcome: the interceptor, the bomber, the tile, and
        // whether the interceptor won.
        0x48 | 0x49 => {
            let interceptor = world(cx, "air-unit", 0).unwrap_or_else(|| command_unit(cx));
            let bomber = world(cx, "air-rival", 0).unwrap_or(0);
            m.put_u32(0x30, id_or_lost(cx, interceptor, "unit_list"));
            m.put_u32(0x34, id_or_lost(cx, bomber, "unit_list"));
            let x = world(cx, "air-x", 0).unwrap_or(0);
            let y = world(cx, "air-y", 0).unwrap_or(0);
            m.put_u32(0x38, x);
            m.put_u32(0x3C, y);
            if kind == 0x49 {
                m.put(0x40, &[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
            }
        }
        // mp_send_unit_experience: the unit, its new level (of the four EXPR records) and where it was.
        0x63 => {
            let unit = the_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            m.put_u32(0x34, edge.map_or_else(|| cx.rng.randrange_to(4), |e| e as i64 % 4));
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x38, x & M32);
            m.put_u32(0x3C, y & M32);
            if unit != 0 {
                let owner = read32(cx.st, unit + UNIT_OWNER);
                screen_is(cx, owner);
                // Its name of its own or none, and whether its animation holds its art (0x38d), which the
                // promotion's animation asks.
                let named: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"Gilgamesh\0"[..]]);
                cx.st.write(unit + 0x74, named);
                cx.st.write(unit + 0x38D, &[u8::from(cx.rng.random() < 0.6)]);
            }
        }
        // mp_send_production: the city's owner, the order's id, the city and its type (City::OrderType).
        0x0F => {
            let city = world(cx, "turn-city", 0).unwrap_or_else(|| command_city(cx));
            m.put_u32(0x30, if city != 0 { i64::from(cx.st.read_written(city + CITY_OWNER, 1).map_or(0, |b| b[0])) } else { 0 });
            let id = world(cx, "turn-order-id", 0).unwrap_or(0);
            m.put_u32(0x34, id);
            m.put_u32(0x38, id_or_lost(cx, city, "city_list"));
            m.put_u32(0x3C, cx.rng.choice(&[1, 2, 2, 0]));
            city_form(cx, city);
        }
        // mp_send_queue_set: the city's owner, the city, the type, the id, the index, the operation
        // and the row of the screen's list.
        0x19 => {
            let city = world(cx, "turn-city", 0).unwrap_or_else(|| command_city(cx));
            // A city the list holds: of one it no longer holds the handler reads the owner at address
            // 0x28 (0x00477550), where the original faults, which the rewrite keeps (overrides.toml's
            // entry) and a test cannot compare (a read fault of the original's is inconclusive).
            m.put_u32(0x30, 0);
            m.put_u32(0x34, held_id(cx, city, "city_list")?);
            m.put_u32(0x38, cx.rng.choice(&[1, 2]));
            m.put_u32(0x3C, world(cx, "turn-order-id", 0).unwrap_or(0));
            m.put_u32(0x40, cx.rng.randrange_to(9));
            m.put_u32(0x44, cx.rng.randrange_to(2));
            m.put_u32(0x48, cx.rng.randrange_to(9));
            if city != 0 {
                let owner = i64::from(cx.st.read_written(city + CITY_OWNER, 1).map_or(0, |b| b[0]));
                screen_is(cx, owner);
            }
        }
        // mp_send_city_citizens: the city, a specialist's kind, the citizen made one and the one whose
        // tile it takes, by their indices (-1 for none).
        0x2D => {
            let city = world(cx, "turn-own-city", 0).unwrap_or_else(|| command_city(cx));
            m.put_u32(0x30, id_or_lost(cx, city, "city_list"));
            m.put_u32(0x34, cx.rng.choice(&[M32, 0, 1, 2]));
            let held = if city != 0 { citizen_indices(cx, city) } else { Vec::new() };
            let pick = |cx: &mut Cx| if held.is_empty() { -1 } else { cx.rng.choice(&held) };
            let shape = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
            let (a, b) = match shape % 4 {
                0 => (-1, -1),
                1 => (-1, pick(cx)),
                2 => (pick(cx), -1),
                _ => (pick(cx), pick(cx)),
            };
            if held.is_empty() && (a != -1 || b != -1) {
                return Err(GenError::NoRoom("a city without citizens for a citizen's message".into()));
            }
            m.put_u32(0x38, a & M32);
            m.put_u32(0x3C, b & M32);
            cx.st.write32(cx.places["scenario_default_citizen"], 0);
        }
        // mp_send_clear_queue: the city.
        0x50 => {
            let city = world(cx, "turn-city", 0).unwrap_or_else(|| command_city(cx));
            m.put_u32(0x30, id_or_lost(cx, city, "city_list"));
        }
        // mp_send_spaceship_choice: the city, another (or none), the entry of its queue and one (0 its
        // production), the part, the choice (and now and then none) and the player.
        0x65 => {
            let city = world(cx, "turn-city", 0).unwrap_or_else(|| command_city(cx));
            m.put_u32(0x30, id_or_lost(cx, city, "city_list"));
            let other = if cx.rng.random() < 0.3 { M32 } else { id_or_lost(cx, city, "city_list") };
            m.put_u32(0x34, other);
            m.put_u32(0x38, cx.rng.randrange_to(4));
            m.put_u32(0x3C, world(cx, "turn-order-id", 0).unwrap_or(0));
            m.put_u32(0x40, edge.map_or_else(|| cx.rng.randrange_to(5), |e| e as i64));
            let player = a_player(cx);
            m.put_u32(0x44, player);
            screen_is(cx, player);
        }
        // 0x0046cf40's culture flip: the player and the city.
        0x6C => {
            let owner = player_of(cx, "capture-owner");
            let city = world(cx, "capture-city", 0).unwrap_or_else(|| command_city(cx));
            m.put_u32(0x30, owner);
            m.put_u32(0x34, id_or_lost(cx, city, "city_list"));
        }
        // mp_send_goals: the player and its ring of goals: a start, a count and techs.
        0x14 => {
            let player = player_of(cx, "phase-player");
            m.put_u32(0x30, player);
            let tech = world(cx, "phase-tech-known", 0).unwrap_or(0);
            let ring = 0x34;
            m.put_u32(ring, cx.places["ring_vtable"]);
            m.put(ring + 4, &[1]);
            let start = cx.rng.choice(&[0, 1, 200, 255]);
            let count = edge.map_or_else(|| cx.rng.randrange_to(5), |e| e as i64);
            m.put_u32(ring + 8, start);
            m.put_u32(ring + 0xC, count);
            for k in 0..256 {
                m.put_u32(ring + 0x10 + 4 * k, if cx.rng.random() < 0.5 { tech } else { cx.rng.randrange_to(4) });
            }
        }
        // mp_unlock_technology: the player, the tech and the unlock's three flags.
        0x5D => {
            let player = player_of(cx, "phase-player");
            m.put_u32(0x30, player);
            m.put_u32(0x34, world(cx, "phase-tech-known", 0).unwrap_or(0));
            let flags: Vec<u8> = (0..3).map(|_| u8::from(cx.rng.random() < 0.5)).collect();
            m.put(0x38, &flags);
            m.put(0x3B, &[0]);
            let flags_at = cx.places["mp_tech_flags"];
            let marks: Vec<u8> = (0..0x200).map(|_| u8::from(cx.rng.random() < 0.3)).collect();
            cx.st.write(flags_at, &marks);
        }
        // mp_send_alliance_peace: the player and the other.
        0x72 => {
            let p = player_of(cx, "phase-trader");
            m.put_u32(0x30, p);
            m.put_u32(0x34, world(cx, "phase-other", 0).unwrap_or_else(|| a_player(cx)));
        }
        // mp_send_end_deal_item: the player, the other and the deal's item.
        0x67 => {
            let p = player_of(cx, "phase-dealer");
            m.put_u32(0x30, p);
            m.put_u32(0x34, world(cx, "phase-other", 0).unwrap_or_else(|| a_player(cx)));
            m.put_u32(0x38, world(cx, "deal-kind", 0).unwrap_or(0));
            m.put_u32(0x3C, world(cx, "deal-sub", 0).unwrap_or(0));
            m.put_u32(0x40, cx.rng.choice(&[0, 1, 5, 16, 35, 75, 120, 195, 322, 634]));
        }
        // mp_send_end_deals: the screen player or the other party of the screen, and another.
        0x37 => {
            let me = cx.ctx.screen_player.unwrap_or(1);
            let other = cx.ctx.phase_id.unwrap_or(2);
            let (a, b) = if cx.rng.random() < 0.5 { (me, other) } else { (other, cx.rng.choice(&[me, 3])) };
            m.put_u32(0x30, a);
            m.put_u32(0x34, b);
        }
        // mp_send_espionage: the player, the mission's chance, city, unknown_34 (-1), cost, mission and
        // the agent's kind (1 or 2, now and then another); and the espionage screen's restart and row.
        0x26 => {
            let spy = wint(cx, "phase-spy");
            let base = cx.places["players"];
            let off = (spy - base).rem_euclid(PLAYER_SIZE);
            let player = (spy - base) / PLAYER_SIZE;
            let agent = (off - PLAYER_ESPIONAGE) / ESPIONAGE_SIZE + 1;
            m.put_u32(0x30, player);
            m.put_u32(0x34, cx.rng.choice(&[25, 50, 60, 75, 95, 100]));
            m.put_u32(0x38, wint(cx, "spy-city-id"));
            m.put_u32(0x3C, M32);
            m.put_u32(0x40, cx.rng.choice(&[87, 100, 160, 2596, 5290]));
            m.put_u32(0x44, wint(cx, "espionage-mission"));
            m.put_u32(0x48, if cx.rng.random() < 0.9 { agent } else { 3 });
            let screen = cx.places["espionage_screen"];
            cx.st.write(screen + ESPIONAGE_RESTART, &[u8::from(cx.rng.random() < 0.5)]);
            cx.st.write32(screen + ESPIONAGE_SELECTED, cx.rng.choice(&[M32, 0, 1, 2]));
        }
        // mp_send_accept_deal: the player who accepts, the screen player or the other; and the marks.
        0x23 => {
            let me = cx.ctx.screen_player.unwrap_or(1);
            m.put_u32(0x30, if cx.rng.random() < 0.5 { me } else { cx.ctx.phase_id.unwrap_or(2) });
            marks(cx);
        }
        // mp_send_offer: the player who makes it, the index of the offer, the offer and the change.
        0x24 => {
            let me = cx.ctx.screen_player.unwrap_or(1);
            m.put_u32(0x30, if cx.rng.random() < 0.5 { me } else { cx.ctx.phase_id.unwrap_or(2) });
            m.put_u32(0x34, cx.rng.randrange_to(4));
            let category = cx.rng.randrange_to(11);
            m.put_u32(0x38, category);
            m.put_u32(0x3C, cx.rng.randrange_to(ITEM_COUNTS[category as usize].min(3)));
            m.put_u32(0x40, cx.rng.choice(&[0, 10, 1000]));
            m.put_u32(0x44, edge.map_or_else(|| cx.rng.randrange_to(3), |e| e as i64));
            marks(cx);
        }
        // mp_send_deal: the two players and each one's offers, those of two deal lists of the world,
        // the rest -1.
        0x25 => {
            cx.st.write32(cx.places["screen_player"], cx.rng.randrange(1, 4));
            let p = index_of(cx, wint(cx, "phase-dealer"));
            let q = wint(cx, "phase-other");
            m.put_u32(0x30, p);
            m.put_u32(0x34, q);
            for (k, at) in [0x38usize, 0x1CE8].into_iter().enumerate() {
                for i in 0..0x264 * 3 {
                    m.put_u32(at + 4 * i, M32);
                }
                let list = world(cx, "deal-list", k).expect("a deal's two lists");
                let mut node = read32(cx.st, list + 8);
                let mut i = 0;
                while node != 0 && i < 0x264 {
                    for w in 0..3 {
                        let v = read32(cx.st, node + 4 + 4 * w as i64);
                        m.put_u32(at + 12 * i + 4 * w, v & M32);
                    }
                    node = read32(cx.st, node + 0x10);
                    i += 1;
                }
            }
        }
        // mp_send_clear_deal: the head alone.
        0x5E => {}
        // mp_un_election: the candidates, of the people's players mostly.
        0x55 => {
            for p in 0..32 {
                m.put(0x30 + p, &[u8::from(p > 0 && cx.rng.random() < 0.4)]);
            }
            election(cx);
        }
        // 0x00478fe0's vote: a voter, one of the game's, and a candidate or 0 to abstain; and the
        // election's votes so far.
        0x56 => {
            let voter = cx.rng.randrange(1, 9);
            m.put_u32(0x30, voter);
            m.put_u32(0x34, cx.rng.choice(&[0, 1, 2, 3]));
            election(cx);
        }
        // The switch's own kinds: the commands' world's units and cities.
        0x0E => {
            let unit = command_unit(cx);
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, id_or_lost(cx, unit, "unit_list"));
            opponent(cx, unit);
            if unit != 0 {
                take_turn(cx, unit);
            }
        }
        0x15 => {
            let city = command_city(cx);
            m.put_u32(0x34, cx.rng.randrange(1, 21));
            m.put_u32(0x38, id_or_lost(cx, city, "city_list"));
        }
        0x1A => {
            let city = command_city(cx);
            m.put_u32(0x30, id_or_lost(cx, city, "city_list"));
            name(cx, m, 0x34, 0x30);
        }
        0x1C => {
            let city = command_city(cx);
            // Its shields beyond its production's toward an improvement, which the hurry's price counts
            // (city_shields_toward_order, 0x004acd59), as the city turns' worlds have them.
            use civ3_gen_cities::city_turn::CITY_EXTRA_SHIELDS;
            if city != 0 && cx.st.read_word32(city + CITY_EXTRA_SHIELDS).is_none() {
                let v = cx.rng.choice(&[0, 0, 3, 10]);
                cx.st.write32(city + CITY_EXTRA_SHIELDS, v);
            }
            m.put_u32(0x30, if cx.rng.random() < 0.2 { id_or_lost(cx, city, "city_list") } else { M32 });
            m.put_u32(0x34, a_player(cx));
            m.put_u32(0x38, cx.rng.randrange_to(9));
        }
        0x22 => cx.st.write(cx.places["diplomacy_form_is_open"], &[0]),
        0x29 => {
            name(cx, m, 0x30, 0x20);
            for k in 0..0x10 {
                m.put(0x130 + k, &[cx.rng.randrange_to(0x100) as u8]);
            }
        }
        0x2A | 0x2C | 0x2E | 0x3C => {
            if kind == 0x2A {
                revolution(cx)?;
            }
            let id = match kind {
                0x2A | 0x3C => a_player(cx),
                _ => {
                    let city = command_city(cx);
                    if kind == 0x2E { M32 } else { id_or_lost(cx, city, "city_list") }
                }
            };
            m.put_u32(0x30, id);
        }
        0x2B | 0x2F | 0x30 | 0x38 | 0x39 => {
            let p = a_player(cx);
            m.put_u32(0x30, p);
            let v = match kind {
                0x2B => cx.rng.randrange_to(4),
                0x2F => cx.rng.randrange_to(4),
                0x30 => cx.rng.randrange_to(2),
                _ => a_player(cx),
            };
            m.put_u32(0x34, v);
        }
        0x32 | 0x3F | 0x40 => {
            let unit = command_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
        }
        0x36 => {
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, a_player(cx));
            m.put_u32(0x38, cx.rng.randrange_to(4));
            m.put_u32(0x3C, cx.rng.randrange_to(2));
        }
        0x3A => {
            for at in [0x30, 0x34] {
                m.put_u32(at, cx.rng.randrange_to(8));
            }
            m.put_u32(0x38, a_player(cx));
            m.put_u32(0x3C, cx.rng.randrange_to(4));
            m.put_u32(0x40, cx.rng.randrange_to(4));
        }
        0x3B => {
            let unit = command_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            for at in [0x34, 0x38, 0x3C, 0x44, 0x48, 0x50] {
                m.put_u32(at, cx.rng.randrange_to(8));
            }
            m.put(0x40, &[u8::from(cx.rng.random() < 0.5)]);
            m.put(0x4C, &[u8::from(cx.rng.random() < 0.5)]);
        }
        0x3D => {
            let unit = command_unit(cx);
            m.put_u32(0x30, if cx.rng.random() < 0.2 { id_or_lost(cx, unit, "unit_list") } else { M32 });
            m.put_u32(0x34, cx.rng.randrange_to(4));
            m.put(0x38, &[0, 0, 0, 0]);
        }
        0x41 => {
            let unit = command_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            name(cx, m, 0x34, 0x3B);
        }
        0x42 => {
            let city = command_city(cx);
            m.put_u32(0x30, id_or_lost(cx, city, "city_list"));
            m.put(0x34, &(cx.rng.randrange_to(20) as u16).to_le_bytes());
            m.put(0x38, &(cx.rng.randrange_to(20) as u16).to_le_bytes());
        }
        0x43 => {
            m.put_u32(0x30, M32);
            m.put_u32(0x34, cx.rng.randrange_to(4));
            m.put(0x38, &[1, 0, 0, 0]);
        }
        0x47 => {
            let unit = command_unit(cx);
            m.put_u32(0x30, id_or_lost(cx, unit, "unit_list"));
            m.put_u32(0x34, cx.rng.randrange(1, 9));
        }
        0x5A => m.put_u32(0x30, cx.rng.randrange(1, 100)),
        0x6E => {}
        _ => return Ok(false),
    }
    Ok(true)
}

/// The unit's turn, a callback (its vtable's slot 0x54), as each unit's vtable is the class's.
fn take_turn(cx: &mut Cx, unit: i64) {
    let vtable = read32(cx.st, unit);
    let turn = cx.guests["thiscall0"].entry();
    cx.st.write32(vtable + 0x54, turn);
}

/// The marks of a network game's deal's acceptance: each side's.
fn marks(cx: &mut Cx) {
    for g in ["mp_we_have_not_accepted", "mp_they_have_not_accepted"] {
        let v = cx.rng.randrange_to(2);
        cx.st.write32(cx.places[g], v);
    }
}

/// The city screen's city, the message's or another, which the production's handler reads where the
/// screen is shown.
fn city_form(cx: &mut Cx, city: i64) {
    let shown = if city != 0 && cx.rng.random() < 0.7 { city } else { command_city(cx) };
    if shown != 0 {
        cx.st.write32(cx.places["city_form_city"], shown);
    }
}

/// The election's state of the network object: the votes so far (none, or a candidate), the voters
/// so far and the candidates; the players in the game and the people (the game's bits, the players'
/// ids their indices), and the game's end before none.
fn election(cx: &mut Cx) {
    let mp = cx.places["mp_object"];
    for p in 0..32 {
        let voted = u8::from(p > 0 && p < 9 && cx.rng.random() < 0.6);
        cx.st.write(mp + MP_UN_VOTED + p, &[voted]);
        cx.st.write32(mp + MP_UN_VOTES + 4 * p, cx.rng.choice(&[0, 1, 2, 3]));
        cx.st.write(mp + MP_UN_CANDIDATES + p, &[u8::from(p > 0 && p < 5 && cx.rng.random() < 0.5)]);
    }
    let players = cx.places["players"];
    // The AI of the world (phase-negotiator), the one player in the game that the people's are not.
    let ai = world(cx, "phase-negotiator", 0).map(|p| index_of(cx, p));
    let mut bits = 1;
    let mut humans = 0;
    for p in 0..32 {
        cx.st.write32(players + PLAYER_SIZE * p + PLAYER_ID, p);
        if Some(p) == ai {
            bits |= 1 << p;
        } else if (1..9).contains(&p) && cx.rng.random() < 0.7 {
            bits |= 1 << p;
            humans |= 1 << p;
        }
    }
    cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
    cx.st.write32(cx.places["game"] + GAME_HUMANS, humans);
    let end = cx.places["game"] + 0x48;
    cx.st.write32(end, if cx.rng.random() < 0.9 { M32 } else { 3 });
    cx.st.write32(cx.places["screen_player"], cx.rng.randrange(1, 9));
}

/// The step's state of the network object: the abandonments' queue (entries free, or of cities with
/// their steps, 0 to 2, and players), the audiences' waits (0 to 20), the interval and the most units
/// and cities, the setup's timer and what the game starts from (mp_game_kind, 0 to 3).
fn step_state(cx: &mut Cx) {
    // Each unit's turn, a callback of its vtable's.
    let units: Vec<i64> = cx.ctx.get::<Query>().map(|q| q.ids.iter().map(|(a, _)| *a).collect()).unwrap_or_default();
    for u in units {
        take_turn(cx, u);
    }
    let queue = cx.places["mp_abandons"];
    let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
    for k in 0..0x200 {
        let (id, steps, player) = if k < 4 && !cities.is_empty() && cx.rng.random() < 0.5 {
            let city = cx.rng.choice(&cities);
            let owner = i64::from(cx.st.read_written(city + CITY_OWNER, 1).map_or(0, |b| b[0]));
            let by = if cx.rng.random() < 0.7 { owner } else { a_player(cx) };
            (read32(cx.st, city + OBJECT_ID), cx.rng.randrange_to(3), by)
        } else {
            (-1, -1, -1)
        };
        cx.st.write32(queue + 4 * k, id & M32);
        cx.st.write32(queue + 0x800 + 4 * k, steps & M32);
        cx.st.write32(queue + 0x1000 + 4 * k, player & M32);
    }
    let mp = cx.places["mp_object"];
    for p in 0..32 {
        cx.st.write32(mp + MP_AUDIENCE_WAITS + 4 * p, cx.rng.choice(&[0, 0, 1, 20]));
    }
    // The held messages' list (mp_object's at 0x216c, its first at 0x2188), which the step's send walks:
    // none held.
    cx.st.write32(mp + 0x2188, 0);
    // The main screen's list of its units and its view, which its units' assembly reads (0x004dc014,
    // 0x004dc051): none listed yet, the view of the map's corner, and the screen player's.
    let screen = cx.places["main_screen"];
    for at in [0x2E154, 0x2E158, 0x2E15C] {
        cx.st.write32(screen + at, 0);
    }
    for (at, v) in [(0x4E70, 0), (0x4E74, 10), (0x4E78, 0), (0x4E7C, 10)] {
        cx.st.write32(screen + at, v);
    }
    let me = match cx.st.read_word32(cx.places["screen_player"]) {
        Some(p) => p,
        None => {
            let p = cx.rng.randrange(1, 9);
            cx.st.write32(cx.places["screen_player"], p);
            p
        }
    };
    cx.st.write32(screen + 0x4DBC, me);
    cx.st.write32(mp + MP_INTERVAL, cx.rng.randrange(1, 100));
    cx.st.write32(mp + MP_MOST_UNITS, cx.rng.randrange_to(50));
    cx.st.write32(mp + MP_MOST_CITIES, cx.rng.randrange_to(20));
    cx.st.write32(cx.places["mp_turn_timer"], cx.rng.choice(&[M32, 0, 1, 2]));
    cx.st.write32(cx.places["mp_game_kind"], cx.rng.randrange_to(4));
    cx.st.write32(cx.places["quit_game"], u32::from(cx.rng.random() < 0.1) as i64);
}

/// The kinds of the diplomacy screen's table, on the last diplomacy-form: an offer (its category, sub
/// and amount, of one of its lists' or another), the side of the party (the screen player or the
/// other), the category's items, a node of the side's list and an index in it.
#[derive(Clone, Copy)]
struct Offer {
    category: i64,
    sub: i64,
    amount: i64,
    side: i64,
    node: i64,
}

fn form_at(cx: &Cx) -> i64 {
    cx.ctx.get::<LastForm>().expect("an mp-offer needs a diplomacy-form before it").0
}

/// The nodes of a list of the form's to the other party: theirs or ours.
fn nodes(cx: &mut Cx, theirs: bool) -> Vec<i64> {
    let at = form_at(cx);
    let other = read32(cx.st, at + FORM_OTHER);
    let list = at + if theirs { FORM_THEIR_OFFERS } else { FORM_OUR_OFFERS } + 0x10 * other;
    let mut out = Vec::new();
    let mut n = read32(cx.st, list + 8);
    while n != 0 && out.len() < 16 {
        out.push(n);
        n = read32(cx.st, n + 0x10);
    }
    out
}

fn offer(cx: &mut Cx, mutual: bool) -> R<Offer> {
    if let Some(o) = cx.ctx.get::<Offer>() {
        return Ok(*o);
    }
    if cx.ctx.function == "diplomacy_form_receive_clear" {
        clear_lists(cx);
    }
    let me = cx.ctx.screen_player.unwrap_or(1);
    let at = form_at(cx);
    let other = read32(cx.st, at + FORM_OTHER);
    let side = if cx.rng.random() < 0.5 { me } else { other };
    // The side's list: the party's own offers, which the received changes take from (theirs for a message
    // of the screen player's, whose machine sent its offers from the other side).
    let own = nodes(cx, side == me);
    let pool: Vec<i64> = own.iter().copied().filter(|n| !mutual || read32(cx.st, n + 4) < 3).collect();
    let (category, sub, amount, node) = if !pool.is_empty() && cx.rng.random() < 0.6 {
        let n = cx.rng.choice(&pool);
        (read32(cx.st, n + 4), read32(cx.st, n + 8), read32(cx.st, n + 0xC), n)
    } else {
        let category = if mutual { cx.rng.randrange_to(3) } else { cx.rng.randrange_to(11) };
        let most = ITEM_COUNTS[category as usize].min(3);
        (category, cx.rng.randrange_to(most), cx.rng.choice(&[0, 10, 1000]), pool.first().copied().unwrap_or(0))
    };
    let o = Offer { category, sub, amount, side, node };
    cx.ctx.set(o);
    Ok(o)
}

pub fn offer_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    if let Some(a) = cx.places.get("multiplayer_state").copied() {
        let s = cx.rng.choice(&[0, 4, 5]);
        cx.st.write32(a, s);
    }
    let v = match base {
        "mp-offer-mutual" => offer(cx, true)?.category,
        "mp-offer-category" => offer(cx, false)?.category,
        "mp-offer-sub" => offer(cx, false)?.sub,
        "mp-offer-amount" => offer(cx, false)?.amount,
        "mp-offer-side" => offer(cx, false)?.side,
        "mp-offer-items" => {
            let o = offer(cx, false)?;
            read32(cx.st, form_at(cx) + FORM_ITEMS + 4 * o.category)
        }
        "mp-offer-node" => {
            let o = offer(cx, true)?;
            if o.node == 0 {
                return Err(GenError::NoRoom("a side without offers for a withdrawn one".into()));
            }
            o.node
        }
        "mp-offer-index" => {
            let o = offer(cx, false)?;
            let me = cx.ctx.screen_player.unwrap_or(1);
            let n = nodes(cx, o.side == me).len() as i64;
            match edge {
                Some(e) => [0, n][e],
                None => cx.rng.randrange_to(n + 1),
            }
        }
        _ => unreachable!(),
    };
    Ok(Val::Int(v & M32))
}

/// The kinds of a world's objects that the other functions of these files take.
pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let v = match base {
        // A city of the world (main_screen_city_founded's): the move world's, as the founding's.
        "city-of-world" => {
            let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
            if cities.is_empty() {
                return Err(GenError::NoRoom("a world without cities".into()));
            }
            cx.rng.choice(&cities)
        }
        "mp-spy-chance" => cx.rng.choice(&[25, 50, 60, 75, 95, 100]),
        "mp-spy-cost" => cx.rng.choice(&[87, 100, 160, 2596, 5290]),
        // The agent's kind, 1 or 2 (Player::espionage's), now and then another, which the function skips.
        "mp-spy-agent" => {
            let spy = wint(cx, "phase-spy");
            let off = (spy - cx.places["players"]).rem_euclid(PLAYER_SIZE);
            let agent = (off - PLAYER_ESPIONAGE) / ESPIONAGE_SIZE + 1;
            match edge {
                Some(e) => [agent, 0, 3][e],
                None => if cx.rng.random() < 0.85 { agent } else { cx.rng.choice(&[0, 3]) },
            }
        }
        // The steps' interval's inputs (mp_step_interval_of's): the setup's timer (-1 for none, 0 to 2),
        // the game's type and the most units and cities; and whether the interval is kept.
        "mp-step-set" => {
            session(cx);
            step_state(cx);
            u32::from(cx.rng.random() < 0.5) as i64
        }
        _ => unreachable!(),
    };
    Ok(Val::Int(v & M32))
}

/// The message, placed: its head's size and kind, and its fields.
pub fn place_message(cx: &mut Cx, kind: i64, size: i64, edge: Option<usize>) -> R<i64> {
    let mut m = Sparse::new(size as usize);
    m.put_u32(0, size);
    m.put_u32(4, kind);
    fill(cx, kind, &mut m, edge)?;
    place_sparse(cx, &m)
}

/// A message of any kind of the switch's (mp-received:any), as its test takes it: the kinds the
/// switch hands to their handlers, which are stubs in its test, as their heads and fields; its own
/// kinds as their senders make them.
pub fn any_message(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let kind = match edge {
        Some(e) => SWITCH_KINDS[e % SWITCH_KINDS.len()],
        None => cx.rng.choice(SWITCH_KINDS),
    };
    let size = size_of(kind).or_else(|| crate::net_received::handled_size(kind)).unwrap_or(0x40);
    let mut m = Sparse::new(size as usize);
    m.put_u32(0, size);
    m.put_u32(4, kind);
    // The interval in steps that the step's set-up weighs (0x004684fa, 0x00468eb1) or a message gives
    // (0x004703b8), which mp_step_interval reads where the turn has a timer (0x0046f7bd).
    let interval = cx.rng.randrange(1, 100);
    cx.st.write32(cx.places["mp_object"] + MP_INTERVAL, interval);
    // The most turns of a government's transition of the commands' world's difficulties (unit_queries'
    // eight), which a revolution's length is held to (player_anarchy_length, 0x0053a93f; the scenarios'
    // 0 to 4).
    // The RULE's gold a rushed shield costs and shields a citizen gives, which a hurry's price divides by
    // (city_pay_hurry, 0x004b5e7f), at least 1 as the rules' reset leaves them (city_turn's own).
    for name in ["scenario_shield_value_in_gold", "scenario_citizen_value_in_shields"] {
        if let Some(&at) = cx.places.get(name) {
            let v = cx.rng.choice(&[1, 2, 4, 20]);
            cx.st.write32(at, v);
        }
    }
    use civ3_gen_cities::city_turn::DIFF_TRANSITION;
    use civ3_gen_units::unit_queries::{DIFFS, DIFF_SIZE};
    if let Some(diffs) = cx.places.get("scenario_difficulties").and_then(|a| cx.st.read_word32(*a)).filter(|a| *a != 0) {
        for i in 0..DIFFS {
            let v = cx.rng.choice(&[0, 1, 2, 2, 3, 4]);
            cx.st.write32(diffs + DIFF_SIZE * i + DIFF_TRANSITION, v);
        }
    }
    // The handlers' kinds, which the stubs take as they are; the switch's own as their senders make them.
    if INLINE_KINDS.contains(&kind) {
        fill(cx, kind, &mut m, None)?;
    } else {
        session(cx);
        for k in (0x30..size as usize).step_by(4) {
            m.put_u32(k, cx.rng.randrange_to(4));
        }
    }
    let _ = (UNIT_X, UNIT_Y, CITY_X, CITY_Y, CITIZEN_ITEM, CITIZEN_INDEX);
    place_sparse(cx, &m)
}

/// For a side's clearing: the offers of both lists of every category, as a network game's table holds
/// them, and the other side's like some of them (the mutual ones, which both have).
fn clear_lists(cx: &mut Cx) {
    let theirs = nodes(cx, true);
    let ours = nodes(cx, false);
    for n in theirs.iter().chain(ours.iter()) {
        let category = cx.rng.randrange_to(11);
        let sub = cx.rng.randrange_to(ITEM_COUNTS[category as usize].min(3));
        cx.st.write32(n + 4, category);
        cx.st.write32(n + 8, sub);
    }
    for t in &theirs {
        if !ours.is_empty() && cx.rng.random() < 0.5 {
            let o = cx.rng.choice(&ours);
            for w in [4, 8, 0xC] {
                let v = read32(cx.st, t + w);
                cx.st.write32(o + w, v);
            }
        }
    }
}
