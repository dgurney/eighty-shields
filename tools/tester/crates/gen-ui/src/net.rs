//! The network game's senders and their messages (civ3/net/, civ3/include/civ3/net/): the
//! network object and the records of the players' machines as the senders read them. These
//! are the kinds for the multiplayer code's tests to share.
//!
//! - mp-object: the network object (globals::mp_object), with its steps (mp-steps), as the
//!   senders' `this`.
//! - mp-object-diplomacy: the network object with the diplomacy form at its global.
//! - mp-object-screen: the network object with the main screen and its units at their globals.
//! - mp-upgrade-player: a player of a command's world, whose units of a type the U key upgrades.
//! - mp-object-save: the network object and a file system of the saved game's name, for its save.
//! - mp-object-chat: the network object, the players and their machines, and the line typed, for the chat.
//! - mp-object-keys: the network object with the keys' main screen at its global over a command's world.
//! - mp-steps: the same fields as the bytes of the global mp_object, for a function that reads
//!   them of mp_object without being given it (mp_message_make).
//! - mp-message: a buffer for a message's head.
//! - mp-machine-player: a player, with the records of the players' machines
//!   (globals::mp_player_records) of which none, one or several play it.
//! - mp-unit-name: a unit's name as main_screen_name_unit's popup takes it.
//! - mp-election: the network object with cities and players in the game for the election.
//! - mp-lists (a global): the network object's lists that its destructor and reset empty.
//! - mp-founder: a unit of the screen player's, or none, and the preference for the capital's governor.
//! - mp-unit, mp-unit-or-null, mp-unit-id: a unit of unit_queries' world (its make_world), which
//!   the unit list holds, or none, or its id: the units that the senders' callers pass.
//! - mp-city: a city as the senders read it, its id and owner.
//! - mp-city-name: a city's name as the senders' callers pass it.
//! - mp-player: a player of the game's, its id and the game's players in it.
//! - mp-dwords-8, mp-dwords-14, mp-dwords-30, mp-dwords-1836: the arrays that the senders copy whole.
//! - mp-tech: a tech's index.
//! - mp-queued-unit: a unit's id in the network object's queues.
//! - mp-record: a machine's record with its id and name.
//! - mp-battles: the battles the network object shows, of a unit world's units.
//! - mp-popup: the popup that runs, with its flags, or none.
//! - mp-held, mp-held-list: the network object's held messages, as its bytes or as the list.
//! - mp-abandonments: the pending abandonments of cities.
//! - mp-named-city: a city's id that the held messages or the abandonments name.
//! - mp-pause-player: the screen player with its era, every player's id and the game's
//!   players and people.
//! - mp-human-players: the game's players played by people.
//! - mp-capital-city: a city of city_queries' world (its make_world), with the screen player one
//!   of its owners, whose capital the world gives.
//! - mp-animation-ids: the ids of the animations' queue, as the global's bytes.
//! - mp-players-state, mp-session-at, mp-setup-at: the globals that the setup's resets are given
//!   (the players' side of the steps, the staging screen and the setup).

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, read32};
use civ3_gen_units::city_queries::{self, CityQuery};
use civ3_gen_units::unit_queries::{make_world, Query, CIV_GUEST};
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::one_file;
use civ3_gen_world::objects::MAP_CONTINENTS_MAX;

/// MpObject's fields (civ3/include/civ3/net/mp_object.h).
const STEP: i64 = 0x20;
const STEP_BEGAN: i64 = 0x2054;
const STEPS_SINCE_RESET: i64 = 0x2060;
const HELD: i64 = 0x216C;
/// A city's fields that the senders read (civ3/include/civ3/game/city.h).
const CITY_ID: i64 = 0x20;
const CITY_OWNER: i64 = 0x28;
/// The players' (civ3/include/civ3/game/player.h) and the game's bits of the players in it
/// (civ3/include/civ3/game/game.h).
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_ID: i64 = 0x1C;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_HUMAN_PLAYERS: i64 = 0x64;
const GAME_PREFERENCES: i64 = 0x20;
const PLAYER_ERA: i64 = 0xF4;
/// The record of a player's machine (civ3/include/civ3/net/mp_player.h).
const RECORD_SIZE: i64 = 0x63c;
const RECORD_PLAYER: i64 = 0x62c;
const RECORD_ID_BEFORE: i64 = 4;
/// A player's targets by landmass (player.h's unknown_1608), and the window's slot that ends its
/// modal loop (civ3/include/civ3/ui/controls.h's Window::end_modal_slot).
const PLAYER_TARGETS: i64 = 0x1608;
/// A player's contacts by other and its count of cities (player.h).
const PLAYER_CONTACT: i64 = 0xEB0;
const PLAYER_CITY_COUNT: i64 = 0x194;
const PLAYER_CAPITAL: i64 = 0x2C;
/// A unit's orders and the unit it escorts (unit.h).
const UNIT_STATE: i64 = 0x64;
const UNIT_ESCORTEE: i64 = 0x1C4;
/// The byte that marks a unit as taken by the rebuild of the main screen's list (unit.h's unknown_24c).
const UNIT_ASSEMBLED: i64 = 0x24C;
const ADVISORS_END_MODAL: i64 = 0x114;
/// MpObject's step of the turn's last end sent and its players' runs sent (mp_object.h), and a
/// window's companion and its slot that closes it (controls.h).
const END_TURN_STEP: i64 = 0x2124;
const PLAYER_MARKS: i64 = 0x2132;
/// The animations' queue's ids (animation_queue.cpp), at the network object's 0x4268.
const ANIMATION_IDS: i64 = 0x4268;
const GAME_END_RUNNING: i64 = 0x2140;
const RUN_SENT: i64 = 0x2141;
const WINDOW_COMPANION: i64 = 0x12C;
const WINDOW_CLOSE: i64 = 0x8;

/// The steps since the reset: from 0, which mp_reset (0x00468377) and 0x004686bf clear,
/// each step's end adds one (0x00469439), so any count; the senders' test is `> 2`
/// (0x004722c7), whose sides the edges take.
const STEPS_EDGES: [i64; 6] = [0, 1, 2, 3, 4, 0x7fff_ffff];

/// The network object's steps: the step, which a save's network record gives back (the
/// object's DataIO, save_body.cpp) and each step's end moves on (0x00469436), any dword; the
/// time the step began, timeGetTime's (0x00469428); and the steps since the reset.
fn steps(cx: &mut Cx, edge: Option<usize>) -> Sparse {
    let mut s = Sparse::new((STEPS_SINCE_RESET + 4) as usize);
    let since = match edge {
        Some(e) => STEPS_EDGES[e % STEPS_EDGES.len()],
        None if cx.rng.random() < 0.5 => cx.rng.choice(&STEPS_EDGES),
        None => cx.rng.randrange(0, 0x1_0000),
    };
    let step = match cx.rng.randrange_to(4) {
        0 => cx.rng.choice(&[0, 1, 0x7fff_fffe, 0x7fff_ffff, -1]),
        _ => cx.rng.randrange(0, 0x1_0000),
    };
    s.put_u32(STEP as usize, step);
    s.put_u32(STEP_BEGAN as usize, cx.rng.randrange(0, 0x1_0000_0000));
    s.put_u32(STEPS_SINCE_RESET as usize, since);
    s
}

/// The players' machines: each record's DirectPlay id, none (0) or one, and its player, one of
/// the few the states' players are, so that a player is played by none, one or several of
/// them, or none (-1) [guess: a free slot's]. The ids are DirectPlay's DPNIDs, which the layer takes from its peers' infos
/// (0x0049b8b0), any dword but none.
pub(crate) fn machines(cx: &mut Cx) {
    let records = cx.places["mp_player_records"];
    for slot in 1..9 {
        let record = records + RECORD_SIZE * slot;
        let id = if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
        cx.st.write32(record - RECORD_ID_BEFORE, id);
        cx.st.write32(record + RECORD_PLAYER, cx.rng.choice(&[-1, 1, 2, 3, 4]));
    }
}

/// A unit's name as the popup's field takes it: at most 0x38 characters (its limit,
/// main_screen_name_unit's 0x004da82a and 0x004da84f), none a NUL.
fn unit_name(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(0) => 0,
        Some(_) => 0x38,
        None => cx.rng.randrange(0, 0x39),
    };
    let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(1, 0x100) as u8).collect();
    text.push(0);
    place_bytes(cx, &text)
}

/// A city's name as the senders' callers pass it: the name the person entered, which
/// main_screen_rename_city's field limits to 0x17 characters and a NUL (its lstrcpynA,
/// main_screen.cpp), or a city's own name of 0x18 bytes, none a NUL.
fn city_name(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(0) => 0,
        Some(_) => 0x17,
        None => cx.rng.randrange(0, 0x18),
    };
    let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(1, 0x100) as u8).collect();
    text.push(0);
    place_bytes(cx, &text)
}

/// The unit of unit_queries' world, whose fields and rules the world gives in full (its
/// query-unit's).
/// With the players' treaties and wars (unit_commands' relations), which a sender's confirmation of
/// a war reads (unit_confirm_war, 0x005b57d3), and their cities.
fn world_unit(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let u = make_world(cx, edge)?;
    civ3_gen_units::unit_commands::relations(cx);
    // Every player's cities (player.h's city_count, 0x194), as the command world's, which a
    // command's test asks (units::can_perform_command, 0x005c2291).
    let cities_at = cx.places["players_city_count"];
    for k in 0..32 {
        let cities = cx.rng.choice(&[0, 1, 2, 5, 9]);
        cx.st.write32(cities_at + PLAYER_SIZE * k, cities);
    }
    Ok(u)
}

/// The id of one of unit_queries' world's units: its own, or one of its stack and its
/// neighbours, which the list holds.
fn world_unit_id(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let u = world_unit(cx, edge)?;
    let q = cx.ctx.get::<Query>().expect("the world just made").clone();
    let mut units = vec![u];
    units.extend_from_slice(&q.stack);
    units.extend_from_slice(&q.near);
    // Their network_ready bytes (unit.h, 0x258), 1 from a unit's start and cleared while its
    // strike is sent (unit_strikes.cpp), which mp_unit_busy reads.
    // A record the world packs with others (unit_queries' place_strided) may have another's
    // fields there, which keep theirs.
    for &v in &units {
        if cx.st.contains_write(v + 0x258) {
            continue;
        }
        let ready = u8::from(cx.rng.random() < 0.7);
        cx.st.write(v + 0x258, &[ready]);
    }
    let u = cx.rng.choice(&units);
    Ok(read32(cx.st, u + 0x20))
}

/// The game's preferences (Game::preferences, game.h): bits the setup's are or'ed into, below
/// the highest that games set, with the capital's governor (1 << 20) or not, which
/// mp_send_city_owner tests (0x00475269).
fn preferences(cx: &mut Cx) -> i64 {
    let bits = cx.rng.randrange(0, 0x1000_0000);
    if cx.rng.random() < 0.5 { bits | 1 << 20 } else { bits & !(1 << 20) }
}

/// The ids of the cities that a held-messages or abandonments world names, for the kinds after it
/// to pick from.
struct NamedCities(Vec<i64>);

fn name_city(cx: &mut Cx, id: i64) {
    let mut v = cx.ctx.get::<NamedCities>().map(|n| n.0.clone()).unwrap_or_default();
    v.push(id);
    cx.ctx.set(NamedCities(v));
}

/// The network object's held messages (MpObject::held, mp_object.h): none to four nodes, each a
/// message of the heap's of kind city (0x2e, its id after the head), step (0xc) or a unit's move
/// (0xe), due at a step around the object's, and the cursor at none or one of the nodes, as the
/// walks leave it. Its bytes from the list's start, the nodes and messages placed apart.
fn held(cx: &mut Cx, edge: Option<usize>) -> R<Sparse> {
    let n = match edge {
        Some(e) => [0, 1, 4][e % 3],
        None => cx.rng.randrange(0, 5),
    };
    let mut nodes = Vec::new();
    for _ in 0..n {
        let kind = cx.rng.choice(&[0x2E, 0x2E, 0xC, 0xE]);
        let mut m = Sparse::new(0x34);
        m.put_u32(0, 0x34);
        m.put_u32(4, kind);
        m.put_u32(0x28, cx.rng.choice(&[0, 1, 2, 0x100, 0x7fff_ffff, -1]));
        if kind == 0x2E {
            let id = cx.rng.randrange(0, 8);
            m.put_u32(0x30, id);
            name_city(cx, id);
        }
        let at = place(cx, 0x34)?;
        cx.st.write_sparse(at, &m);
        nodes.push(place(cx, 8)?);
        let node = *nodes.last().expect("just pushed");
        cx.st.write32(node, at);
    }
    for k in 0..nodes.len() {
        let next = if k + 1 < nodes.len() { nodes[k + 1] } else { 0 };
        cx.st.write32(nodes[k] + 4, next);
    }
    let mut list = Sparse::new(0x24);
    list.put_u32(0x1C, nodes.first().copied().unwrap_or(0));
    let current = if nodes.is_empty() || cx.rng.random() < 0.2 { 0 } else { cx.rng.choice(&nodes) };
    list.put_u32(0x20, current);
    Ok(list)
}

/// The pending abandonments (globals::mp_abandons, three arrays of 0x200):
/// mostly none (-1, as mp_reset leaves them), some a city's id, its steps and its player.
fn abandonments(cx: &mut Cx) -> Sparse {
    let mut a = Sparse::new(0x1800);
    for k in 0..0x200 {
        let (city, delay, player) = if cx.rng.random() < 0.95 {
            (-1, -1, -1)
        } else {
            let id = cx.rng.randrange(0, 8);
            name_city(cx, id);
            (id, cx.rng.randrange(0, 4), cx.rng.randrange(1, 9))
        };
        a.put_u32(4 * k, city);
        a.put_u32(0x800 + 4 * k, delay);
        a.put_u32(0x1000 + 4 * k, player);
    }
    a
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-object" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            int(at)
        }
        // The network object, with the cities of city_queries' world (their owners and sizes) and
        // the players' ids and those in the game, the barbarians always, which the United Nations'
        // election counts the citizens of and asks (mp_un_election, 0x0046e4b6, 0x0046e4fe).
        "mp-election" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            city_queries::make_world(cx, edge, false)?;
            civ3_gen_units::unit_queries::player_ids(cx);
            let bits = cx.rng.getrandbits(32) | 1;
            cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
            int(at)
        }
        "mp-steps" => Ok(Val::Bytes(steps(cx, edge))),
        // The network object, with the diplomacy form at its global (diplomacy_screen.rs's form),
        // open or not (globals::diplomacy_form_is_open), which mp_pump leaves there.
        "mp-object-diplomacy" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            let form = cx.places["diplomacy_form"];
            let data = crate::diplomacy_screen::form_data(cx, None, form)?;
            cx.st.write_sparse(form, &data);
            let open = u8::from(cx.rng.random() < 0.5);
            cx.st.write(cx.places["diplomacy_form_is_open"], &[open]);
            // The players' treaties and wars (unit_commands' relations) and governments (player.h's
            // 0xa0, of the standard rules' eight), which the screen's meeting reads (0x005166d4,
            // 0x0055aa19).
            civ3_gen_units::unit_commands::relations(cx);
            let players = cx.places["players"];
            for k in 0..32 {
                let government = cx.rng.randrange(0, 8);
                cx.st.write32(players + k * PLAYER_SIZE + 0xA0, government);
            }
            // Every player's treasury, as a key and the rest (player.h's 0x44 and 0x48), which the
            // screen's offers read (0x0050f943), as the command world's are (unit_commands.rs).
            let (key_at, rest_at) = (cx.places["players_gold_key"], cx.places["players_gold_rest"]);
            for k in 0..32 {
                let gold = if cx.rng.random() < 0.95 { cx.rng.choice(&[0, 10, 100, 1000, 20000]) } else { cx.rng.randrange_to(100000) };
                let key = cx.rng.randrange(-0x4000, 0x4000);
                cx.st.write32(key_at + PLAYER_SIZE * k, key);
                cx.st.write32(rest_at + PLAYER_SIZE * k, gold - key);
            }
            // Every player's targets by landmass (player.h's unknown_1608), none (-1) as a player's
            // record reads them, for the map's landmasses (at most MAP_CONTINENTS_MAX of map-world's),
            // which a meeting at war reads of the screen player (diplomacy_form_reset_our_message_choices,
            // 0x005164f1).
            for k in 0..32 {
                let targets = place_bytes(cx, &common::words(&[-1; MAP_CONTINENTS_MAX as usize]))?;
                cx.st.write32(players + k * PLAYER_SIZE + PLAYER_TARGETS, targets);
            }
            // Every player's contact with each other (player.h's contact, its bits 3 and 4 of an
            // embassy and of a deal that the meeting's choices test, 0x0051641e) both ways, as the
            // invariants hold them, and its cities (0x194), which a meeting's gold asks for
            // (0x00516306).
            let contacts = civ3_gen_checks::invariants::contacts(cx.rng, &mut |rng| rng.choice(&[0, 8, 0x10, 0x18]), 0.5, 32);
            for k in 0..32 {
                let row = common::words(&contacts[k as usize]);
                cx.st.write(players + k * PLAYER_SIZE + PLAYER_CONTACT, &row);
                let cities = cx.rng.choice(&[0, 1, 2, 5, 9]);
                cx.st.write32(players + k * PLAYER_SIZE + PLAYER_CITY_COUNT, cities);
            }
            // The advisors' form, which the game constructs at its start (its vtable), whose end of
            // its modal loop the step calls where it closes them (Window::end_modal_slot, 0x004698c9).
            let advisors_vtable = table(cx, &[(ADVISORS_END_MODAL, "thiscall0")])?;
            cx.st.write32(cx.places["advisors"], advisors_vtable);
            int(at)
        }
        // The network object, and the main screen at its global over the units of unit_queries' world
        // (its make_world, whose units' fields and rules the world gives in full: the unit, its stack
        // and its neighbours, which the list holds), as the network game's selection reaches them
        // there (mp_unit_wait): the screen's list of selectable units and its selected unit, one of
        // them or none (ui.rs's screen_over_units).
        "mp-object-screen" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            let progress = cx.rng.randrange(0, 0x1_0000);
            cx.st.write32(at + 0x30, progress);
            let u = make_world(cx, edge)?;
            let q = cx.ctx.get::<Query>().expect("the world just made").clone();
            let mut units = vec![u];
            units.extend_from_slice(&q.stack);
            units.extend_from_slice(&q.near);
            let ids: Vec<i64> = units.iter().map(|&v| read32(cx.st, v + 0x20)).collect();
            // Half of them without orders (unit.h's state 0, as a new unit or one woken has it) and
            // escorting none (its escortee -1), which the selection's next unit must be (0x00468a3e,
            // 0x00468a47): those whose record the layout placed whole, as a record the world packs
            // with others has their fields there.
            for &v in &units {
                let whole = cx.lay.used().iter().any(|&(lo, hi)| lo == v && v + UNIT_ESCORTEE + 4 <= hi);
                if whole && cx.rng.random() < 0.5 {
                    cx.st.write32(v + UNIT_STATE, 0);
                    cx.st.write32(v + UNIT_ESCORTEE, -1);
                }
            }
            // The byte that the rebuild of the screen's list clears of every unit of the list and sets
            // of those it takes (main_screen_assemble_units' 0x24c): where a record the world packs
            // with others has nothing there, it is placed and taken from the layout, so that no part
            // of the screen placed later lies there.
            for v in civ3_gen_units::finds::list_items(cx, "unit_list") {
                let at = v + UNIT_ASSEMBLED;
                let taken = cx.lay.used().iter().any(|&(lo, hi)| lo <= at && at < hi);
                if !taken && !cx.st.contains_write(at) {
                    cx.lay.push_span((at, at + 1));
                    cx.st.write(at, &[0]);
                }
            }
            // An id past the list's last, of none.
            let absent = read32(cx.st, cx.places["unit_list"] + 0x10) as i32 as i64 + 1;
            cx.ctx.set(crate::ui::MainScreenAtGlobal);
            let a = crate::ui::main_screen(cx, None)?;
            crate::ui::screen_over_units(cx, a, &units, &ids, absent)?;
            // The screen's player, the world's units' owner where a person can be it (the barbarians
            // are no screen's), whose units the screen's next unit is of (main_screen_next_unit).
            let screen_player = if (1..32).contains(&q.owner) { q.owner } else { cx.rng.randrange(1, 32) };
            cx.st.write32(cx.places["screen_player"], screen_player);
            // Room for the nodes that the screen's rebuilt list appends (APPEND_ROOM, which the stub
            // of unit_id_list_append appends in, main_screen_assemble_units): one per unit and more,
            // each a node whose deleting destructor (slot 0) is a callback.
            let room = place(cx, 0x10 * (units.len() as i64 + 4))?;
            let node_vtable = table(cx, &[(0, "thiscall1")])?;
            let slots = civ3_gen_stubs::consts::APPEND_ROOM;
            cx.st.write(slots, &common::words(&[room, room + 0x10 * (units.len() as i64 + 4), node_vtable]));
            // The selection's stub selects its unit (SELECT_SETS), which the wait reads back
            // (0x004689a6).
            cx.st.write32(civ3_gen_stubs::consts::SELECT_SETS, 1);
            int(at)
        }
        // The network object as its keys read it (mp_key_down), and the main screen at its global as
        // the keys' screen (ui.rs's main_screen_keys) over a command's world (unit_commands'
        // make_world, make_args' COMMAND_WORLDS: its unit, rules and players), with the unit selected or none: the network
        // object's steps; the step of the turn's last end sent, -2 from the reset (0x0046837b) or a
        // step before the object's (0x0046a73b); and the players whose run of their orders was sent
        // this turn (MpObject::run_sent, cleared by the step's end, 0x00468cba, set by the sends).
        "mp-object-keys" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            let step = s.get_u32(STEP as usize) as i32 as i64;
            let sent = match cx.rng.randrange_to(4) {
                0 => -2,
                1 => step,
                _ => step - cx.rng.choice(&[1, 2, 3, 10]),
            };
            cx.st.write32(at + END_TURN_STEP, sent);
            let run: Vec<u8> = (0..32).map(|_| u8::from(cx.rng.random() < 0.3)).collect();
            cx.st.write(at + RUN_SENT, &run);
            cx.ctx.set(crate::ui::MainScreenAtGlobal);
            crate::ui::main_screen_keys(cx, None)?;
            // Every player's capital (player.h's 0x2c) where the world gave none: none (-1), which the
            // E and H keys look up of the screen player's (0x0046ac83, 0x0046ae0c).
            let players = cx.places["players"];
            for k in 0..32 {
                let at = players + k * PLAYER_SIZE + PLAYER_CAPITAL;
                if !cx.st.contains_write(at) {
                    cx.st.write32(at, -1);
                }
            }
            // The notice popup's companion (Window::companion), none or a window whose close its
            // Enter calls (Window::close_slot, 0x0046a670).
            let companion = if cx.rng.random() < 0.5 {
                0
            } else {
                let vtable = table(cx, &[(WINDOW_CLOSE, "thiscall0")])?;
                place_bytes(cx, &common::words(&[vtable]))?
            };
            cx.st.write32(cx.places["notice_popup"] + WINDOW_COMPANION, companion);
            int(at)
        }
        // The network object as its chat reads it (mp_chat): the game's end running or not (its
        // 0x2140, set while game_end runs), the players' marks (MpObject::player_marks, 1 from the
        // reset, cleared and set by the steps' messages), every player's id, the game's players in
        // it, the records of the players' machines (machines()), and the line the person types into
        // the popup's field (POPUP_ENTERED, which popup_show's stub leaves in entered_text): none, or
        // up to the field's 200 characters (the chat's set_text, 0x0047249e), none a NUL.
        "mp-object-chat" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            let ending = u8::from(cx.rng.random() < 0.1);
            cx.st.write(at + GAME_END_RUNNING, &[ending]);
            let marks: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.7)).collect();
            cx.st.write(at + PLAYER_MARKS, &marks);
            civ3_gen_units::unit_queries::player_ids(cx);
            let bits = cx.rng.getrandbits(32) | 1;
            cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
            machines(cx);
            if cx.rng.random() < 0.85 {
                let n = match edge {
                    Some(0) => 200,
                    _ => cx.rng.randrange(1, 201),
                };
                let mut line: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x20, 0x7f) as u8).collect();
                line.push(0);
                let line_at = place_bytes(cx, &line)?;
                cx.st.write32(civ3_gen_stubs::consts::POPUP_ENTERED, line_at);
                cx.st.write32(civ3_gen_stubs::consts::POPUP_ENTERED + 4, cx.places["entered_text"]);
            }
            int(at)
        }
        // A player whose units of a type a network game's U key upgrades (player_upgrade_all_units):
        // of a command's world (unit_commands' make_world, make_args' COMMAND_WORLDS: its units, rules and
        // players' treasuries),
        // the world's unit's owner mostly, else another player of the game's 32.
        "mp-upgrade-player" => {
            let q = cx.ctx.get::<Query>().expect("a command's world (make_args' COMMAND_WORLDS)").clone();
            let k = if (0..32).contains(&q.owner) && cx.rng.random() < 0.8 { q.owner } else { cx.rng.randrange(0, 32) };
            // The network object's steps, which the upgrade's sender tests (mp_send_upgrade_all).
            let s = steps(cx, edge);
            cx.st.write_sparse(cx.places["mp_object"], &s);
            // Its id, its index, as every player's is (player.h's 0x1c), which picks its units.
            cx.st.write32(cx.places["players"] + PLAYER_SIZE * k + PLAYER_ID, k);
            int(cx.places["players"] + PLAYER_SIZE * k)
        }
        // The network object, and the file system of one file that the save's name finds or not
        // (mp_save_game's FindFirstFileA, 0x004730bb, on the name the save dialog's stub chooses,
        // "Saves\\Game1.SAV", once it is cut to the name after its last backslash): a saved game of
        // that name in the game's folder, which is the current one, there or not.
        "mp-object-save" => {
            let at = cx.places["mp_object"];
            let s = steps(cx, edge);
            cx.st.write_sparse(at, &s);
            let size = cx.rng.randrange(1, 0x100);
            let data = place(cx, size)?;
            let exists = cx.rng.random() < 0.5;
            let fs = place_bytes(cx, &one_file(b"Game1.SAV", data, size, exists, false, false))?;
            cx.st.write32(FS_PTR, fs);
            int(at)
        }
        // The selected unit (globals::current_unit) as the network game's loop finds it: a command's
        // world's unit (make_args' COMMAND_WORLDS), or none, as a selection of none leaves it.
        "mp-command-unit-or-null" => {
            let unit = cx.ctx.get::<Query>().map_or(0, |q| q.unit);
            int(if cx.rng.random() < 0.4 { 0 } else { unit })
        }
        "mp-message" => int(place(cx, 0x30)?),
        "mp-machine-player" => {
            // The diplomacy screen's other party (0x0051c3c3), a civilization.
            machines(cx);
            // Every player's government (player.h's 0xa0), a GOVT record of the standard rules' eight,
            // which an audience refused reads the screen player's of for its leader's title
            // (mp_send_audience, 0x0047282d).
            let players = cx.places["players"];
            for k in 0..32 {
                let government = cx.rng.randrange(0, 8);
                cx.st.write32(players + k * PLAYER_SIZE + 0xA0, government);
            }
            int(cx.rng.randrange(1, 5))
        }
        "mp-unit-name" => int(unit_name(cx, edge)?),
        "mp-unit" => int(world_unit(cx, edge)?),
        // The goto's and the teleport's unit, which their senders test for none: the main
        // screen's current unit, none where no unit is selected (main_screen.cpp's goto and
        // teleport take globals::current_unit as it is).
        "mp-unit-or-null" => {
            let u = world_unit(cx, edge)?;
            int(if cx.rng.random() < 0.25 { 0 } else { u })
        }
        "mp-unit-id" => int(world_unit_id(cx, edge)?),
        // The unit whose founding of a city the network game's queue sends (0x0046c475, which may
        // find none), with the screen's player its owner, as the main screen at its global names
        // it (main_screen.h's 0x4dbc), and the preferences' bit for the capital's governor (0x20).
        "mp-founder" => {
            let u = world_unit(cx, edge)?;
            let q = cx.ctx.get::<Query>().expect("the world just made").clone();
            // (The barbarians' units are no screen's: another player's screen then, which the
            // sender reads as the message's player, 0x00470ee8.)
            let screen_player = if (1..32).contains(&q.owner) { q.owner } else { cx.rng.randrange(1, 32) };
            cx.st.write32(cx.places["screen_player"], screen_player);
            let prefs = preferences(cx);
            cx.st.write32(cx.places["game"] + GAME_PREFERENCES, prefs);
            // The name the person typed, as the name's popup's field leaves it in entered_text: up to
            // its 0x17 characters (main_screen_ask_city_name's popup, 0x004da07e's 0x17), none a NUL,
            // which the sender copies into its message (0x00470ffd).
            let n = cx.rng.randrange(0, 0x18);
            let mut typed: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x20, 0x7f) as u8).collect();
            typed.push(0);
            cx.st.write(cx.places["entered_text"], &typed);
            // The governors' settings of the list's cities (city.h's governor, build_never and
            // build_often), bits of the setup's or a capital's, which a capital's give the message
            // (city_get_governor and the others, 0x0047107a..0x00471096): among the low bits that
            // the setup's and the civilizations' settings have, as mp-capital-city's.
            for city in civ3_gen_units::finds::list_items(cx, "city_list") {
                for (at, below) in [(0x34, 0x6000_0000), (0x38, 0x2000_0000), (0x3C, 0x2000_0000)] {
                    let bits = cx.rng.randrange(0, below);
                    cx.st.write32(city + at, bits);
                }
            }
            // Every player's capital (player.h's 0x2c), none but where the invariants' settling gives a
            // player one of its cities, which the governor's settings read where the preference asks for
            // the capital's (0x00471054).
            let players = cx.places["players"];
            for k in 0..32 {
                cx.st.write32(players + k * PLAYER_SIZE + 0x2C, -1);
            }
            int(if cx.rng.random() < 0.2 { 0 } else { u })
        }
        // A city's id, any of the list's, and its owner, a player.
        "mp-city" => {
            let at = place(cx, 0x2C)?;
            let id = cx.rng.randrange(0, 0x200);
            cx.st.write32(at + CITY_ID, id);
            let owner = cx.rng.randrange(0, 32) as u8;
            cx.st.write(at + CITY_OWNER, &[owner]);
            int(at)
        }
        "mp-city-name" => int(city_name(cx, edge)?),
        // A player (0 to 31), with its index as its id, as every player has, and the game's
        // players in it, of which it is one or not.
        "mp-player" => {
            let players = cx.places["players"];
            let k = cx.rng.randrange(0, 32);
            cx.st.write32(players + k * PLAYER_SIZE + PLAYER_ID, k);
            let mut bits = cx.rng.getrandbits(32) & !(1 << k);
            if cx.rng.random() < 0.6 {
                bits |= 1 << k;
            }
            cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
            int(k)
        }
        // A TECH record's index, of the scenario's, whose count the scenario's file gives
        // (limits.toml's scenario|tech_count): the bytes of globals::mp_tech_flags hold 0x200.
        "mp-tech" => int(cx.rng.randrange(0, 0x200)),
        // A city's id, and the screen player one of the world's owners (1 to 3 of its players),
        // whose capital the world gives (a city of theirs, another's or none).
        "mp-capital-city" => {
            city_queries::make_world(cx, edge, false)?;
            let q = cx.ctx.get::<CityQuery>().expect("the world just made").clone();
            // The cities' governors' settings, bits of the setup's or a capital's (city.h's
            // governor, build_never and build_often), which a new city takes: among the low bits
            // that the setup's and the civilizations' settings have.
            for &c in &q.cities {
                for (at, below) in [(0x34, 0x6000_0000), (0x38, 0x2000_0000), (0x3C, 0x2000_0000)] {
                    let bits = cx.rng.randrange(0, below);
                    cx.st.write32(c + at, bits);
                }
            }
            let prefs = preferences(cx);
            cx.st.write32(cx.places["game"] + GAME_PREFERENCES, prefs);
            let owners: Vec<i64> = q.owners.iter().copied().filter(|o| (1..32).contains(o)).collect();
            if let Some(&o) = owners.first() {
                let o = if owners.len() > 1 { cx.rng.choice(&owners) } else { o };
                cx.st.write32(cx.places["screen_player"], o);
            }
            let city = if q.cities.is_empty() { 0 } else { read32(cx.st, cx.rng.choice(&q.cities) + 0x20) };
            int(city)
        }
        // The screen player, whose pause mp_key_down sends (0x0046b0d8), with every player's id, its
        // era (0 to 3, Player::era) and the game's players in it and played by people: the
        // barbarians never a person's (no load makes them one, limits.toml's g:screen_player).
        "mp-pause-player" => {
            civ3_gen_units::unit_queries::player_ids(cx);
            let players = cx.places["players"];
            let k = cx.rng.randrange(1, 32);
            let era = cx.rng.randrange(0, 4);
            cx.st.write32(players + k * PLAYER_SIZE + PLAYER_ERA, era);
            let in_game = cx.rng.getrandbits(32) | 1 | 1 << k;
            let people = cx.rng.getrandbits(32) & in_game & !1;
            cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, in_game);
            cx.st.write32(cx.places["game"] + GAME_HUMAN_PLAYERS, people);
            cx.st.write32(cx.places["screen_player"], k);
            int(k)
        }
        // The game's players played by people, of those in the game (as the invariants hold them),
        // never the barbarians.
        "mp-human-players" => {
            let people = cx.rng.getrandbits(32) & !1;
            int(people)
        }
        // A unit's id and the two queues' ids of all 0x2000 entries (the animations' at 0x4268,
        // the moves' at 0x44268, animation_queue.cpp), which mp_forget_unit reads every one of:
        // none (-1, as mp_reset leaves an entry), another unit's, or the unit's in a few.
        "mp-queued-unit" => {
            let base = cx.places["mp_object"];
            let id = cx.rng.randrange(0, 0x100);
            for array in [0x4268, 0x44268] {
                let mut ids = vec![0xffu8; 0x8000];
                for _ in 0..cx.rng.randrange(0, 6) {
                    let k = cx.rng.randrange(0, 0x2000) as usize;
                    let v = if cx.rng.random() < 0.5 { id } else { cx.rng.randrange(0, 0x100) };
                    ids[4 * k..4 * k + 4].copy_from_slice(&(v as u32).to_le_bytes());
                }
                cx.st.write(base + array, &ids);
            }
            int(id)
        }
        // A machine's record (1 to 8, mp_player.h) with its DirectPlay id and its name, a C string
        // of the session's (at most 0x40 characters here), and the setup's slots' words, which
        // mp_slot_add looks for a free one among (globals::mp_slot_words).
        "mp-record" => {
            let k = cx.rng.randrange(1, 9);
            let record = cx.places["mp_player_records"] + RECORD_SIZE * k;
            let id = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
            cx.st.write32(record - RECORD_ID_BEFORE, id);
            let n = cx.rng.randrange(0, 0x41);
            let mut name: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x20, 0x7f) as u8).collect();
            name.push(0);
            cx.st.write(record, &name);
            let words = cx.places["mp_slot_words"];
            for slot in 0..8 {
                let w = if cx.rng.random() < 0.6 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
                cx.st.write32(words + 4 * slot, w);
            }
            int(k)
        }
        // The battles the network object shows (MpObject::battles): none to three nodes, each of a
        // unit of unit_queries' world (its own or its stack's and neighbours'), or of an id the
        // list no longer holds. The head, as the global's dword.
        "mp-battles" => {
            let u = make_world(cx, edge)?;
            let q = cx.ctx.get::<Query>().expect("the world just made").clone();
            let mut units = vec![u];
            units.extend_from_slice(&q.stack);
            units.extend_from_slice(&q.near);
            // Their attacks' fields past the world's records (unit.h): the direction of the attack
            // (0x230, which unit_move sets to the move's, 1 to 8, as it lists the attacker in
            // mp_attacks, civ3/game/unit_move.cpp) and the battle's other unit (0x248, which
            // unit_opponent reads through the battle's part at 0x22c), an id of the list's or -1.
            // A record the world packs with others may have another's fields there, which keep
            // theirs.
            let ids: Vec<i64> = units.iter().map(|&v| read32(cx.st, v + 0x20)).collect();
            // Each is written only where nothing of the world's lies and taken from its layout,
            // so that no record placed later takes those bytes.
            for &v in &units {
                for (at, value) in [(v + 0x230, cx.rng.randrange(1, 9)), (v + 0x248, if cx.rng.random() < 0.3 { -1 } else { cx.rng.choice(&ids) })] {
                    let taken = cx.lay.used().iter().any(|&(lo, hi)| lo < at + 4 && at < hi);
                    if !taken && !cx.st.contains_write(at) {
                        cx.lay.push_span((at, at + 4));
                        cx.st.write32(at, value);
                    }
                }
            }
            let n = cx.rng.randrange(0, 4);
            let mut next = 0;
            for _ in 0..n {
                let id = if cx.rng.random() < 0.85 { read32(cx.st, cx.rng.choice(&units) + 0x20) } else { -1 };
                let node = place(cx, 0xC)?;
                cx.st.write32(node, 0);
                cx.st.write32(node + 4, id);
                cx.st.write32(node + 8, next);
                next = node;
            }
            int(next)
        }
        // The popup that runs, or none (globals::popup_running): its flags (popup.h's Popup::Flag)
        // with not_now (0x4000) or not, which screens_free tests (0x0046bd2a).
        "mp-popup" => {
            if cx.rng.random() < 0.3 {
                return int(0);
            }
            let at = place(cx, 0x1F84)?;
            let flags = if cx.rng.random() < 0.5 { 0x4000 } else { 0 };
            cx.st.write32(at + 0x1F80, flags);
            int(at)
        }
        // The network object's lists that its destructor and reset empty, a few nodes each whose
        // vtable's slot 0 deletes one (unit_id_list_append's and the deal's, civ3/game/
        // diplomacy_deals.cpp): the attacks' unit ids (0x2190, nodes of 0x10, the next at 8) and
        // the pending deal's two lists (0x7a3b4 and 0x7a3c4, nodes of 0x18, the next at 0x10);
        // the held messages none (0x2188 and 0x218c). The value is the block at 0x2164, which
        // nothing of the object's makes: none.
        "mp-lists" => {
            let at = cx.places["mp_object"];
            let vtable = table(cx, &[(0, "thiscall1")])?;
            for (list, next_at, size) in [(at + 0x2190, 8, 0x10), (at + 0x7A3B4, 0x10, 0x18), (at + 0x7A3C4, 0x10, 0x18)] {
                let n = cx.rng.randrange(0, 4);
                let nodes: Vec<i64> = (0..n).map(|_| place(cx, size)).collect::<R<_>>()?;
                for (k, &node) in nodes.iter().enumerate() {
                    cx.st.write32(node, vtable);
                    cx.st.write32(node + 4, cx.rng.randrange(0, 0x100));
                    let next = nodes.get(k + 1).copied().unwrap_or(0);
                    cx.st.write32(node + next_at, next);
                    let prev = if k == 0 { 0 } else { nodes[k - 1] };
                    cx.st.write32(node + next_at + 4, prev);
                }
                cx.st.write32(list, vtable);
                cx.st.write32(list + 4, n);
                cx.st.write32(list + 8, nodes.first().copied().unwrap_or(0));
                cx.st.write32(list + 0xC, nodes.last().copied().unwrap_or(0));
            }
            cx.st.write32(at + HELD + 0x1C, 0);
            cx.st.write32(at + HELD + 0x20, 0);
            int(0)
        }
        "mp-held" => Ok(Val::Bytes(held(cx, edge)?)),
        // The list itself, as its methods' `this`.
        "mp-held-list" => {
            let at = cx.places["mp_object"] + HELD;
            let list = held(cx, edge)?;
            cx.st.write_sparse(at, &list);
            int(at)
        }
        "mp-abandonments" => Ok(Val::Bytes(abandonments(cx))),
        // A city's id that the worlds before it name, mostly, or another.
        "mp-named-city" => {
            let named = cx.ctx.get::<NamedCities>().map(|n| n.0.clone()).unwrap_or_default();
            int(if named.is_empty() || cx.rng.random() < 0.2 { cx.rng.randrange(0, 8) } else { cx.rng.choice(&named) })
        }
        // The ids of the animations' queue (MpObject's 0x4268, all 0x2000 entries, animation_queue.cpp),
        // which mp_holds_unit reads every one of: none (-1, as the queues' reset and a unit's
        // forgetting leave an entry), and in a few the id of a unit of the world before it (its
        // own, its stack's or its neighbours') or of another unit.
        // The entries that a queue's world (bombard.rs's mp-queue) wrote keep their ids.
        "mp-animation-ids" => {
            let ids: Vec<i64> = cx.ctx.get::<Query>().map(|q| q.ids.iter().map(|&(_, id)| id).collect()).unwrap_or_default();
            let mut bytes = vec![0xffu8; 0x8000];
            for _ in 0..cx.rng.randrange(0, 6) {
                let k = cx.rng.randrange(0, 0x2000) as usize;
                let v = if !ids.is_empty() && cx.rng.random() < 0.7 { cx.rng.choice(&ids) } else { cx.rng.randrange(0, 0x100) };
                bytes[4 * k..4 * k + 4].copy_from_slice(&(v as u32).to_le_bytes());
            }
            let base = cx.places["mp_object"] + ANIMATION_IDS;
            let mut s = Sparse::new(0x8000);
            for k in 0..0x2000usize {
                if !cx.st.contains_write(base + 4 * k as i64) {
                    s.put(4 * k, &bytes[4 * k..4 * k + 4]);
                }
            }
            Ok(Val::Bytes(s))
        }
        // The players' side of the steps (globals::mp_players_state, civ3/include/civ3/net/
        // poll.h) as a game left it, which its reset reads nothing of: the gos of a
        // step (0 to the eight machines), the turn's players (none, -1 and -2 from the reset, or
        // a player of the eight) and the flags of the turns ended.
        "mp-players-reset" => {
            let at = cx.places["mp_players_state"];
            cx.st.write32(at, cx.rng.randrange(0, 9));
            for k in 1..4 {
                cx.st.write32(at + 4 * k, cx.rng.choice(&[-1, 0]));
            }
            cx.st.write32(at + 0x10, cx.rng.randrange(0, 0x1_0000_0000));
            cx.st.write32(at + 0x14, cx.rng.randrange(-1, 9));
            cx.st.write32(at + 0x18, cx.rng.randrange(-2, 9));
            let ended: Vec<u8> = (0..9).map(|_| u8::from(cx.rng.random() < 0.5)).collect();
            cx.st.write(at + 0x1C, &ended);
            int(at)
        }
        // The staging screen's global, as the records' clear is given it: it reads nothing of
        // it.
        "mp-session-at" => int(cx.places["mp_session"]),
        // The setup's global (globals::mp_setup), whose reset writes its fields and reads none.
        "mp-setup-at" => int(cx.places["mp_setup"]),
        "mp-dwords-8" | "mp-dwords-14" | "mp-dwords-30" | "mp-dwords-1836" => {
            let n: i64 = base["mp-dwords-".len()..].parse().expect("a count");
            let words: Vec<i64> = (0..n).map(|_| cx.rng.getrandbits(32)).collect();
            int(place_bytes(cx, &common::words(&words))?)
        }
        _ => panic!("net: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("mp-object", STEPS_EDGES.len() as i64),
        KindDecl::new("mp-steps", STEPS_EDGES.len() as i64),
        // The screen's and its units' stubs (main-screen's and main-screen-units').
        common::kind("mp-object-screen", STEPS_EDGES.len() as i64, &["thiscall0", "thiscall1", "thiscall3", "thiscall6"])
            .wide(),
        // The form's own stubs (diplomacy-form's), whose tables it is made with.
        common::kind("mp-object-diplomacy", STEPS_EDGES.len() as i64, &["thiscall0", "thiscall1", "thiscall3", "art_size"])
            .wide(),
        // The command world's stubs (command-unit's) and the keys' screen's (main-screen-keys').
        common::kind(
            "mp-object-keys",
            STEPS_EDGES.len() as i64,
            &["hash_key_index", "thiscall1", "thiscall3", "thiscall0", "unit_count_2c", "thiscall6", "thiscall2", "popup_text"],
        )
        .wide(),
        KindDecl::new("mp-object-chat", STEPS_EDGES.len() as i64),
        KindDecl::new("mp-upgrade-player", 1),
        KindDecl::new("mp-object-save", STEPS_EDGES.len() as i64),
        KindDecl::new("mp-command-unit-or-null", 1),
        KindDecl::new("mp-election", STEPS_EDGES.len() as i64).guests(city_queries::TABLE_GUEST).wide(),
        KindDecl::new("mp-message", 1),
        common::kind("mp-lists", 4, &["thiscall1"]),
        KindDecl::new("mp-machine-player", 1),
        KindDecl::new("mp-unit-name", 2),
        KindDecl::new("mp-unit", 8).guests(CIV_GUEST).wide(),
        KindDecl::new("mp-unit-or-null", 8).guests(CIV_GUEST).wide(),
        KindDecl::new("mp-unit-id", 8).guests(CIV_GUEST).wide(),
        KindDecl::new("mp-founder", 8).guests(CIV_GUEST).wide(),
        KindDecl::new("mp-city", 1),
        KindDecl::new("mp-city-name", 2),
        KindDecl::new("mp-player", 1),
        KindDecl::new("mp-tech", 1),
        KindDecl::new("mp-queued-unit", 1),
        KindDecl::new("mp-record", 1),
        KindDecl::new("mp-battles", 8).guests(CIV_GUEST).wide(),
        KindDecl::new("mp-popup", 1),
        KindDecl::new("mp-held", 3),
        KindDecl::new("mp-held-list", 3),
        KindDecl::new("mp-abandonments", 1),
        KindDecl::new("mp-named-city", 1),
        KindDecl::new("mp-pause-player", 1),
        KindDecl::new("mp-human-players", 1),
        KindDecl::new("mp-capital-city", 6).guests(city_queries::TABLE_GUEST).wide(),
        KindDecl::new("mp-animation-ids", 1),
        KindDecl::new("mp-players-reset", 1),
        KindDecl::new("mp-session-at", 1),
        KindDecl::new("mp-setup-at", 1),
        KindDecl::new("mp-dwords-8", 1),
        KindDecl::new("mp-dwords-14", 1),
        KindDecl::new("mp-dwords-30", 1),
        KindDecl::new("mp-dwords-1836", 1),
    ];
    common::module("net", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
