//! The network game's poll and its per-step work (civ3/net/poll.cpp): the network object and
//! the players' side of its steps as a network game leaves them.
//!
//! - mp-players-state: the players' side (globals::mp_players_state, poll.h's MpPlayers) with the
//!   network game around it (`session`), as the poll's host part and its handlers of a go
//!   and of a turn's end take it;
//! - mp-poll-object: the network object (globals::mp_object) with the same game around it,
//!   its fields that the step's functions read: the step, whether it runs, the steps since
//!   the reset, the interval and its factors, the step they were weighed at, and its queue
//!   (net_queue.rs's, now and then of a few messages);
//! - mp-game-poll: the network object with the players' side too, and the layer's messages that
//!   the receive's stub answers (net_received.rs's): none to a few of the session's kinds and
//!   of those the poll holds.
//!
//! The game around them (`session`): the kind of game (globals::mp_game_type: 0, 1 or a
//! PBEM's 2, the setup's choices), its count of machines (1 to 8), the setup's timer (-1 to
//! 2), the screen player one of the machines' players, the players 0 to 8 with their index
//! as their id (the invariants'), some of them people, the records of the machines that play
//! them (net.rs's), the turns' ends, the diplomacy's byte, and the game's generator.

use civ3_gen::args::{Kind, Val};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

/// MpPlayers' fields (poll.h).
const GOS: i64 = 0x00;
const TURN_PLAYER: i64 = 0x14;
const TURN_BEGUN: i64 = 0x18;
const TURN_ENDED: i64 = 0x1c;
/// MpObject's (mp_object.h).
const STEP: i64 = 0x20;
const CLOCK: i64 = 0x24;
const RUNNING: i64 = 0x38;
const STEP_BEGAN: i64 = 0x2054;
const LATENCY: i64 = 0x2058;
const STEPS_SINCE_RESET: i64 = 0x2060;
const CLOCK_STARTED: i64 = 0x2078;
const MOST_IDLE_UNITS: i64 = 0x2080;
const MOST_CITIES: i64 = 0x2084;
const WEIGHED_STEP: i64 = 0x2088;
const INTERVAL: i64 = 0x211c;
const QUEUE_HEAD: i64 = 0x216c + 0x1c;
const PROGRESS_FROM: i64 = 0x30;
const PROGRESS_TO: i64 = 0x34;
const TURN_BEGUN_BYTE: i64 = 0x39;
const FOUGHT: i64 = 0x3a;
const GO_REPLIED: i64 = 0x3b;
const DRAW_KEPT: i64 = 0x3bf;
const DROPPED: i64 = 0x424;
const GO_REPLIED_AT: i64 = 0x430;
const DRAWS: i64 = 0x1240;
const GO_AT: i64 = 0x2050;
const LATENCY_STEP: i64 = 0x205c;
const ELIMINATION_STEP: i64 = 0x2120;
const END_TURN_STEP: i64 = 0x2124;
const UNKNOWN_2128: i64 = 0x2128;
const RESYNCHING: i64 = 0x213e;
const UNKNOWN_213F: i64 = 0x213f;
const FIGHTING: i64 = 0x2168;
const ANIMATING: i64 = 0x2169;
/// The game's preferences and turn (game.h); the wait dialog's player (poll.cpp).
const GAME_PREFERENCES: i64 = 0x20;
const GAME_TURN: i64 = 0x54;
/// The wait dialog's (poll.h's MpWaitDialog): its button, the button's pictures and the player.
const WAIT_DIALOG_DROP: i64 = 0x574;
const WAIT_DIALOG_IMAGES: i64 = 0xc48;
const WAIT_DIALOG_PLAYER: i64 = 0xccc;
const SPRITE_SIZE: i64 = 0x2c;
const SPRITE_WIDTH: i64 = 0x18;
/// MpObject's audience's (mp_object.h): the turns before each player may ask again, and the
/// byte of an audience under way; its deferred popup; and its pending deal (meetings.h).
const AUDIENCE_WAIT: i64 = 0x209c;
const IN_AUDIENCE: i64 = 0x423;
const DEFERRED_POPUP: i64 = 0x2064;
const PENDING_DEAL: i64 = 0x7a3a0;
const MEETINGS: i64 = 0x7a26c;
/// The main interface's message log (main_screen.h's MainGui): its next slot.
const GUI_NEXT_MESSAGE: i64 = 0x10630;
/// A player's government (player.h).
const PLAYER_GOVERNMENT: i64 = 0xa0;
/// The players' records (player.h): their size and id; the game's (game.h) generator and
/// bits of human players and of players in the game.
const PLAYER_SIZE: i64 = 0x20e4;
const PLAYER_ID: i64 = 0x1c;
const GAME_RANDOM: i64 = 0x5c;
const GAME_HUMANS: i64 = 0x64;
const GAME_PLAYERS: i64 = 0x68;
/// The machines' records (mp_player.h).
const RECORD_SIZE: i64 = 0x63c;
const RECORD_PLAYER: i64 = 0x62c;
const RECORD_SLOT: i64 = 0x61c;

/// What the kinds after the session's read of it.
#[derive(Clone, Copy)]
pub struct Session {
    pub machines: i64,
    pub humans: i64,
    pub step: i64,
}

/// The network game around the poll (the module's doc).
pub fn session(cx: &mut Cx, edge: Option<usize>) -> Session {
    let places = |cx: &Cx, name: &str| cx.places[name];
    let game_type = match edge {
        Some(e) => e as i64 % 3,
        None => cx.rng.choice(&[0, 0, 1, 2]),
    };
    cx.st.write32(places(cx, "mp_game_type"), game_type);
    let machines = cx.rng.randrange(1, 9);
    cx.st.write32(places(cx, "mp_machine_count"), machines);
    cx.st.write32(places(cx, "mp_turn_timer"), cx.rng.randrange(-1, 3));
    // The people: the machines' players, from 1.
    let mut humans = 0i64;
    for p in 1..=machines {
        humans |= 1 << p;
    }
    if cx.rng.random() < 0.2 {
        humans &= !(1 << cx.rng.randrange(1, machines + 1));
    }
    // Every player's id its index (the invariants'), and its government: the session's
    // handlers look players up by any index a message names (0x00477740's, 0x00478d7b's).
    let players = places(cx, "players");
    for i in 0..32 {
        cx.st.write32(players + PLAYER_SIZE * i + PLAYER_ID, i);
        cx.st.write32(players + PLAYER_SIZE * i + PLAYER_GOVERNMENT, cx.rng.randrange_to(4));
    }
    let game = places(cx, "game");
    cx.st.write32(game + GAME_HUMANS, humans);
    cx.st.write32(game + GAME_PLAYERS, humans | 1 | (cx.rng.randrange_to(0x200) & !humans));
    cx.st.write32(game + GAME_RANDOM, cx.rng.randrange(0, 0x1_0000_0000));
    cx.st.write32(places(cx, "screen_player"), cx.rng.randrange(1, machines + 1));
    // The machines' records: those of the session's machines with an id and their player,
    // the others free.
    let records = places(cx, "mp_player_records");
    for slot in 1..9 {
        let record = records + RECORD_SIZE * slot;
        let here = slot <= machines;
        let id = if here && cx.rng.random() < 0.9 { cx.rng.randrange(1, 0x1_0000_0000) } else { 0 };
        cx.st.write32(record - 4, id);
        // Its player's name, from the record's start, which a slot joined copies (0x00468fd5).
        cx.st.write(record, format!("Player {slot}\0").as_bytes());
        cx.st.write32(record + RECORD_PLAYER, if here { slot } else { -1 });
        // The record's slot (its dword at 0x61c, which the reply check looks the slots up by,
        // 0x0046e95e), the setup's, as its player.
        cx.st.write32(record + RECORD_SLOT, if here { slot } else { 0 });
    }
    // The setup's slots (globals::mp_slot_words): by slot the DirectPlay id of a machine that
    // joined, or none for a free one, then its flag of having joined, which a slot joined fills
    // (0x00468f99..).
    let slots = places(cx, "mp_slot_words");
    for k in 0..8 {
        let taken = k < machines && cx.rng.random() < 0.8;
        let id = if taken { cx.rng.randrange(1, 0x1_0000_0000) } else { 0 };
        cx.st.write32(slots + 4 * k, id);
        cx.st.write32(slots + 0x20 + 4 * k, taken as i64);
    }
    let done = places(cx, "mp_turn_done");
    for k in 0..9 {
        cx.st.write(done + k, &[(cx.rng.random() < 0.6) as u8]);
    }
    cx.st.write(places(cx, "mp_paused"), &[(cx.rng.random() < 0.2) as u8]);
    cx.st.write(places(cx, "mp_waiting"), &[(cx.rng.random() < 0.15) as u8]);
    cx.st.write(places(cx, "game_end_running"), &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write32(places(cx, "mp_turn_player"), cx.rng.randrange(0, machines + 1));
    cx.st.write32(places(cx, "quit_game"), (cx.rng.random() < 0.03) as i64);
    cx.st.write(places(cx, "main_gui_open"), &[(cx.rng.random() < 0.5) as u8]);
    // The diplomacy screen open or not, which an audience's handlers test (0x004777b0,
    // 0x00477a89).
    cx.st.write(places(cx, "diplomacy_form_is_open"), &[(cx.rng.random() < 0.25) as u8]);
    cx.st.write(places(cx, "turn_waiting"), &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write32(game + GAME_TURN, cx.rng.choice(&[0, 1, 5, 100]));
    // The preferences a game holds: any of the preferences dialog's bits (limits.toml's
    // game|preferences: bits 0 to 30, its table at 0x0066e480).
    cx.st.write32(game + GAME_PREFERENCES, cx.rng.randrange(0, 0x8000_0000));
    let step = match cx.rng.randrange_to(4) {
        0 => cx.rng.choice(&[0, 1, 2]),
        _ => cx.rng.randrange(0, 0x1_0000),
    };
    Session { machines, humans, step }
}

/// The network object's fields of the step (the module's doc).
fn object(cx: &mut Cx, s: &Session) -> R<()> {
    let at = cx.places["mp_object"];
    cx.st.write32(at + STEP, s.step);
    cx.st.write(at + RUNNING, &[(cx.rng.random() < 0.8) as u8]);
    cx.st.write32(at + LATENCY, cx.rng.choice(&[50, 50, 120, 500]));
    cx.st.write32(at + STEPS_SINCE_RESET, cx.rng.choice(&[0, 1, 2, 3, 4, 5, 100]));
    let clock = if cx.rng.random() < 0.3 { 0 } else { cx.rng.randrange(1, 0x1_0000_0000) };
    cx.st.write32(at + CLOCK_STARTED, clock);
    // The game's clock in ms, which a pause adds the time since clock_started to (0x00478c92).
    cx.st.write32(at + CLOCK, cx.rng.randrange(0, 0x1_0000_0000));
    cx.st.write32(at + MOST_IDLE_UNITS, cx.rng.randrange_to(60));
    cx.st.write32(at + MOST_CITIES, cx.rng.randrange_to(30));
    cx.st.write32(at + WEIGHED_STEP, if cx.rng.random() < 0.3 { s.step } else { s.step - 1 });
    cx.st.write32(at + INTERVAL, cx.rng.randrange(0, 400));
    // The step's marks of the go replies come and their times and draws, by the step modulo 100
    // and the player (0x00468f0c, 0x00468f2f, 0x0046f020): mostly come for the steps before,
    // now and then not.
    let now = cx.rng.randrange(0x1_0000, 0x1_0000_0000);
    let mut replied = vec![0u8; 900];
    let mut times = Vec::with_capacity(900);
    let mut draws = Vec::with_capacity(900);
    for r in replied.iter_mut() {
        *r = (cx.rng.random() < 0.7) as u8;
        times.push(now - cx.rng.choice(&[0, 100, 4000, 6000, 70000]));
        draws.push(if cx.rng.random() < 0.2 { -1 } else { cx.rng.randrange_to(0x400) });
    }
    cx.st.write(at + GO_REPLIED, &replied);
    cx.st.write(at + GO_REPLIED_AT, &words(&times));
    cx.st.write(at + DRAWS, &words(&draws));
    let kept: Vec<u8> = (0..100).map(|_| (cx.rng.random() < 0.5) as u8).collect();
    cx.st.write(at + DRAW_KEPT, &kept);
    let dropped: Vec<u8> = (0..9).map(|_| (cx.rng.random() < 0.2) as u8).collect();
    cx.st.write(at + DROPPED, &dropped);
    let from = s.step - cx.rng.randrange_to(6);
    cx.st.write32(at + PROGRESS_FROM, from);
    cx.st.write32(at + PROGRESS_TO, if cx.rng.random() < 0.4 { s.step } else { s.step + cx.rng.randrange(1, 40) });
    cx.st.write(at + TURN_BEGUN_BYTE, &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write(at + FOUGHT, &[(cx.rng.random() < 0.3) as u8]);
    cx.st.write32(at + GO_AT, now - cx.rng.randrange_to(10000));
    cx.st.write32(at + LATENCY_STEP, s.step - cx.rng.randrange_to(12));
    cx.st.write32(at + ELIMINATION_STEP, s.step - cx.rng.randrange_to(8));
    cx.st.write32(at + END_TURN_STEP, s.step - cx.rng.randrange_to(6));
    cx.st.write(at + UNKNOWN_2128, &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write(at + RESYNCHING, &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write(at + FIGHTING, &[(cx.rng.random() < 0.05) as u8]);
    cx.st.write(at + ANIMATING, &[(cx.rng.random() < 0.05) as u8]);
    // The audiences: the turns before each player may ask again (0x004778f6 sets 20), mostly
    // none, and whether one is under way; no deferred popup waits, or one of a kind.
    for p in 0..32 {
        let wait = if cx.rng.random() < 0.8 { 0 } else { cx.rng.randrange(1, 21) };
        cx.st.write32(at + AUDIENCE_WAIT + 4 * p, wait);
    }
    cx.st.write(at + IN_AUDIENCE, &[(cx.rng.random() < 0.3) as u8]);
    let deferred = if cx.rng.random() < 0.6 { 0 } else { 1 << cx.rng.randrange_to(11) };
    cx.st.write32(at + DEFERRED_POPUP, deferred);
    // No AI asks this machine's person for a meeting (meetings.h's MpMeetings), and its pending
    // deal is the start of an AI's turn's (pending_deal).
    cx.st.write(at + MEETINGS, &[0u8; 0xc]);
    pending_deal(cx)?;
    // The step's clock against the reading's: now and then past the steps' delay.
    cx.st.write32(at + STEP_BEGAN, now - cx.rng.choice(&[0, 30, 60, 600]));
    if cx.rng.random() < 0.5 {
        crate::net_queue::held(cx, s.step as u32)?;
    } else {
        cx.st.write32(at + QUEUE_HEAD, 0);
        cx.st.write32(at + QUEUE_HEAD + 4, 0);
    }
    Ok(())
}

/// The wait dialog (globals::mp_wait_dialog), a window whose vtable's slots 0x08, 0x110 and 0x114
/// its open and close call (0x0047db1c, 0x0047de72, 0x0047de7d): callbacks of the window's own
/// conventions; its Drop Player button, whose refresh (0x124) and slot 0x08 its build calls
/// (0x0047daa8, 0x0047dab2), and the button's pictures as the dialog's constructor leaves them,
/// of no size, or as an earlier build cut them; and the player it waits for: -1 or a record's
/// player (mp_check_replies' opens, 0x0046eaba..0x0046eaf9), which nothing bounds.
fn wait_dialog(cx: &mut Cx) -> R<()> {
    let at = cx.places["mp_wait_dialog"];
    let mut slots = vec![0i64; 0x118 / 4];
    for (slot, guest) in [(0x08, "thiscall0"), (0x110, "thiscall3"), (0x114, "thiscall0")] {
        slots[slot / 4] = entry(cx, guest);
    }
    let vtable = civ3_gen_units::place(cx, &words(&slots))?;
    cx.st.write32(at, vtable);
    write_table(cx, at + WAIT_DIALOG_DROP, &[(0x08, "thiscall0"), (0x124, "thiscall0")])?;
    for k in 0..3 {
        let (w, h) = if cx.rng.random() < 0.5 { (0, 0) } else { (0x66, 0x11) };
        cx.st.write(at + WAIT_DIALOG_IMAGES + SPRITE_SIZE * k + SPRITE_WIDTH, &words(&[w, h]));
    }
    let player = match cx.rng.randrange_to(4) {
        0 => -1,
        1 => cx.rng.randrange(1, 9),
        2 => cx.rng.randrange_to(32),
        _ => cx.rng.randrange(-0x8000_0000, 0x8000_0000),
    };
    cx.st.write32(at + WAIT_DIALOG_PLAYER, player & 0xffff_ffff);
    Ok(())
}

/// An AI's pending deal (meetings.h's MpPendingDeal) as the start of an AI's turn leaves it
/// (civ3/game/player_turn.cpp's, ai_diplomacy.cpp's): none, or a diplomacy message, its
/// argument and the AI, its three flags and the deal's two lists, empty or of a few nodes.
fn pending_deal(cx: &mut Cx) -> R<()> {
    let at = cx.places["mp_object"] + PENDING_DEAL;
    let open = cx.rng.random() < 0.7;
    cx.st.write(at, &[open as u8, 0, 0, 0]);
    let message = *cx.rng.choice_ref(&[-1, 0, 2, 0x18, 0x1a, 0x1d, 0x1e]);
    let arg = cx.rng.choice(&[-1, 0, 1, 5, 100]);
    let civ = cx.rng.randrange(1, 9);
    cx.st.write(at + 4, &words(&[message, arg, civ]));
    let flags: Vec<u8> = (0..3).map(|_| (cx.rng.random() < 0.5) as u8).collect();
    cx.st.write(at + 0x10, &flags);
    // The lists' vtable, of their one slot, a destructor that nothing here calls.
    let vtable = civ3_gen_units::place(cx, &words(&[entry(cx, "thiscall0")]))?;
    for list in [at + 0x14, at + 0x24] {
        let n = cx.rng.choice(&[0, 0, 1, 2]);
        let mut head = 0;
        let mut nodes = Vec::new();
        for _ in 0..n {
            nodes.push(civ3_gen_units::place(cx, &words(&[0, 0, 0, 0, 0]))?);
        }
        for (i, node) in nodes.iter().enumerate() {
            let next = nodes.get(i + 1).copied().unwrap_or(0);
            cx.st.write32(node + 0xc, next);
        }
        if let Some(first) = nodes.first() {
            head = *first;
        }
        let tail = nodes.last().copied().unwrap_or(0);
        cx.st.write(list, &words(&[vtable, n, head, tail]));
    }
    Ok(())
}

/// The popup that waits for the screens to be free (mp_show_deferred_popup, civ3/net/deferred_popup.cpp), in the
/// commands' world (its cities, players, governments and rules): the network object's deferred popup, one of the
/// kinds its requesters set (a bit of 0x1 to 0x1000, as city_disasters.cpp, city_growth.cpp, city_raze.cpp and
/// main_screen_disorder_report set them), now and then none or two, and its four dwords as each kind's requester
/// writes them: a city of the world's (now and then one gone since), a building, a unit type, a production's kind,
/// a tech that a government needs, players; whether the poll has shown one already (+0x2128); and the steps since the
/// reset, by which its messages go out.
fn deferred(cx: &mut Cx) -> R<i64> {
    let at = cx.places["mp_object"];
    let cities = cx.ctx.get::<civ3_gen_units::city_queries::CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
    let mut ids: Vec<i64> = cities.iter().map(|c| civ3_gen_units::read32(cx.st, c + 0x20)).collect();
    if ids.is_empty() {
        ids.push(0);
    }
    let gone = ids.iter().copied().max().unwrap_or(0) + 1;
    let city = |cx: &mut Cx| if cx.rng.random() < 0.9 { cx.rng.choice(&ids) } else { gone };
    let count = |cx: &mut Cx, name: &str| civ3_gen_units::read32(cx.st, cx.places[name]).max(1);
    let buildings = count(cx, "scenario_building_count");
    let types = count(cx, "scenario_unit_type_count");
    let governments = civ3_gen_units::read32(cx.st, cx.places["scenario_government_count"]);
    let records = civ3_gen_units::read32(cx.st, cx.places["scenario_governments"]);
    let mut techs = Vec::new();
    for g in 0..governments {
        techs.push(civ3_gen_units::read32(cx.st, records + 0x1E8 * g + 0x1B8));
    }
    let kind: i64 = match cx.rng.randrange_to(16) {
        0 => 0,
        1 => 0x80 | 0x100,
        2 => 0x2000,
        k => 1 << (k - 3),
    };
    // A disorder's report is of the commands' world's city, whose citizens the war's share of them counts
    // (city_citizens_in_mood), as main_screen_disorder_report's states take it.
    let own = cx.ctx.get::<civ3_gen_units::unit_commands::Command>().map(|c| c.city).unwrap_or(0);
    let own_id = if own != 0 { civ3_gen_units::read32(cx.st, own + 0x20) } else { ids[0] };
    // Its unhappiness of aggression and of war weariness (City::unhappiness[2], [3]) none, as the commands' world
    // holds no citizens that city_citizens_in_mood would count.
    if kind & 0xff == 0x80 && own != 0 {
        cx.st.write(own + 0xCE, &[0, 0]);
    }
    cx.st.write32(at + DEFERRED_POPUP, kind);
    // The kinds of a building need the rules' buildings, whose required building (+0x90) a population limit's
    // check of the building asks (city_can_build_improvement, 0x004c00ba): none, as most BLDG records hold.
    let real_buildings = civ3_gen_units::read32(cx.st, cx.places["scenario_building_count"]);
    let kind = if real_buildings <= 0 && kind & 0x130 != 0 { 0x80 } else { kind };
    cx.st.write32(at + DEFERRED_POPUP, kind);
    let records_at = civ3_gen_units::read32(cx.st, cx.places["scenario_buildings"]);
    for b in 0..real_buildings.max(0) {
        cx.st.write32(records_at + 0x110 * b + 0x90, -1);
    }
    // The cities' production queues (City::queue_count and queue, 0 to 9 orders of a building or a unit type),
    // which a population limit's check of the queue reads (city_queue_has, 0x004b31e1).
    for c in &cities {
        let n = cx.rng.choice(&[0, 0, 1, 3]);
        cx.st.write32(c + 0x1F8, n);
        for k in 0..n {
            let order = if cx.rng.random() < 0.5 { [1, cx.rng.randrange_to(buildings)] } else { [2, cx.rng.randrange_to(types)] };
            cx.st.write(c + 0x1FC + 8 * k, &words(&[order[1], order[0]]));
        }
    }
    let low = kind & kind.wrapping_neg();
    let args: [i64; 4] = match low {
        0x4 | 0x8 => [city(cx), -1, -1, -1],
        0x10 => [cx.rng.randrange_to(buildings.max(types)), cx.rng.choice(&[0, 1, 1, 2]), cx.rng.randrange_to(buildings), city(cx)],
        0x20 | 0x100 => [cx.rng.randrange_to(buildings), city(cx), -1, -1],
        0x40 => [if techs.is_empty() || cx.rng.random() < 0.2 { cx.rng.randrange(-1, 80) } else { cx.rng.choice(&techs) }, -1, -1, -1],
        0x80 => [cx.rng.randrange_to(2), if cx.rng.random() < 0.9 { own_id } else { gone }, -1, -1],
        // Players of the commands' world, whose records it sets up (unit_queries' first four).
        0x400 => [-1, -1, cx.rng.randrange(1, 4), -1],
        0x800 | 0x1000 => [city(cx), cx.rng.randrange(0, 4), cx.rng.randrange(1, 4), -1],
        _ => [-1, -1, -1, -1],
    };
    // A wonder change's earlier order is a building's or a unit type's index by its kind.
    let mut args = args;
    if low == 0x10 {
        args[0] = match args[1] {
            1 => cx.rng.randrange_to(buildings),
            2 => cx.rng.randrange_to(types),
            _ => -1,
        };
    }
    cx.st.write(at + DEFERRED_POPUP + 4, &words(&args));
    // A converted city's relation that its message raises: the new owner's toward the old (Player::relations[from][15],
    // player.h), small as a game's.
    if low == 0x800 || low == 0x1000 {
        let relation = cx.places["players"] + PLAYER_SIZE * args[2] + 0x1B0 + 0x4C * args[1] + 0x3C;
        let v = cx.rng.choice(&[0, 1, 5, 40]);
        cx.st.write32(relation, v);
    }
    // An AI's pending deal as the start of its turn leaves it, which the diplomacy's kind opens
    // (mp_open_pending_diplomacy).
    pending_deal(cx)?;
    cx.st.write(at + UNKNOWN_2128, &[(cx.rng.random() < 0.1) as u8]);
    cx.st.write(at + UNKNOWN_213F, &[(cx.rng.random() < 0.5) as u8]);
    cx.st.write32(at + STEPS_SINCE_RESET, cx.rng.choice(&[0, 2, 3, 100]));
    Ok(at)
}

/// A chat's text as its sender's popup gives it (0x00472410, MP_DIALOG's field): none to 0xff
/// characters to its NUL, within the message's 0x100 bytes.
fn chat_text(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(0) => 0,
        Some(_) => 0xff,
        None => cx.rng.choice(&[0, 1, 10, 0x40, 0xc7, 0xff]),
    };
    let mut text: Vec<u8> = (0..n).map(|_| cx.rng.randrange(0x20, 0x7f) as u8).collect();
    text.push(0);
    civ3_gen_units::place(cx, &text)
}

/// The players' side of the steps (MpPlayers): the gos come so far, the turn's players and
/// the turns' ends.
fn players(cx: &mut Cx, s: &Session) -> i64 {
    let at = cx.places["mp_players_state"];
    cx.st.write32(at + GOS, cx.rng.randrange(0, s.machines));
    let turn = cx.rng.randrange(-1, 10);
    cx.st.write32(at + TURN_PLAYER, turn);
    cx.st.write32(at + TURN_BEGUN, if cx.rng.random() < 0.3 { turn } else { cx.rng.randrange(-1, 10) });
    for k in 0..9 {
        cx.st.write(at + TURN_ENDED + k, &[(cx.rng.random() < 0.6) as u8]);
    }
    // The bytes past them that a turn's end of a player past 8 reads as its flag (0x004680ad:
    // the sender's player, up to 31), the players' side's other fields and the network
    // object's first: what the game left there.
    for k in 9..32 {
        let b = cx.rng.randrange_to(0x100) as u8;
        cx.st.write(at + TURN_ENDED + k, &[b]);
    }
    at
}

/// The kinds of the messages that the game poll receives: the session's, which it acts on at
/// once, and some of those it holds.
const RECEIVED: [i64; 18] = [9, 0x0a, 0x0a, 0x12, 0x13, 0x1d, 0x1f, 0x20, 0x21, 0x51, 0x52, 0x54, 0x68, 0x0c, 0x5f, 0x0e, 0x2e, 0x41];

/// The layer's messages for the poll: none to a few, from the session's machines.
fn received(cx: &mut Cx, s: &Session) -> R<()> {
    let n = cx.rng.choice(&[0, 1, 1, 2, 3, 5]);
    let local_id = cx.rng.randrange(1, 0x1_0000_0000);
    let mut messages = Vec::new();
    for _ in 0..n {
        let kind = cx.rng.choice(&RECEIVED);
        let from = crate::net_received::sender(cx, s.step, local_id);
        messages.push(crate::net_received::received(cx, kind, &from)?);
    }
    cx.st.write32(cx.places["mp_local_id"], local_id);
    // The main interface whose message log a chat goes to (message_log_add_chat): its refresh
    // and its next slot.
    write_table(cx, cx.places["main_gui"], &[(0x124, "thiscall0")])?;
    cx.st.write32(cx.places["main_gui"] + GUI_NEXT_MESSAGE, cx.rng.randrange_to(12));
    crate::net_received::queue_received(cx, &messages)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    if base != "mp-go-reply" {
        wait_dialog(cx)?;
    }
    match base {
        "mp-players-state" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            let at = players(cx, &s);
            cx.ctx.set(s);
            int(at)
        }
        "mp-poll-object" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        "mp-game-poll" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            players(cx, &s);
            received(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        "mp-go-reply" => {
            // A go reply from another machine of the session (session's), of a step about the
            // host's own latest reply's (mp_send_latency's search, 0x0046ec37..0x0046ec7d: the
            // step's hundreds and its index modulo 100), before, at or after it.
            let s = cx.ctx.get::<Session>().copied().unwrap_or(Session { machines: 2, humans: 6, step: 10 });
            let ours = s.step / 100 + (s.step + cx.rng.randrange(-3, 6)).rem_euclid(100);
            let player = cx.rng.randrange(1, s.machines + 1);
            let step = ours + cx.rng.randrange(-3, 4);
            let draw = cx.rng.randrange_to(0x400);
            let mut bytes: Vec<u8> = (0..0x3c).map(|_| cx.rng.randrange_to(256) as u8).collect();
            for (at, v) in [(0, 0x3c), (4, 0x0a), (8, 8), (0x10, player), (0x20, cx.rng.randrange(1, 0x1_0000)), (0x24, 0),
                            (0x28, s.step + 2), (0x30, player), (0x34, step), (0x38, draw)] {
                bytes[at..at + 4].copy_from_slice(&d(v));
            }
            int(civ3_gen_units::place(cx, &bytes)?)
        }
        "mp-wait-dialog" => {
            int(cx.places["mp_wait_dialog"])
        }
        "mp-pending-deal-object" => {
            let s = session(cx, edge);
            object(cx, &s)?;
            cx.ctx.set(s);
            int(cx.places["mp_object"])
        }
        "mp-chat-text" => int(chat_text(cx, edge)?),
        "mp-deferred-object" => int(deferred(cx)?),
        // A go reply's step, draw and player as the poll hands them to mp_check_draws (0x00468f4b):
        // the sender's step about the session's, a draw of the game's generator below 0x400 (the
        // reply's low word of random_int, 0x00468dd0) or one of the step's kept, and the sender's
        // player (net_received.rs's Sender: a record's, 1 to 8, or the screen player, 1 to 31).
        "mp-draw-step" => {
            let step = cx.ctx.get::<Session>().map_or(10, |s| s.step);
            int((step + cx.rng.randrange(-2, 3)).max(0))
        }
        "mp-draw" => int(match edge {
            Some(0) => 0,
            Some(_) => 0x3ff,
            None => cx.rng.randrange_to(0x400),
        }),
        "mp-draw-player" => int(if cx.rng.random() < 0.85 { cx.rng.randrange(1, 9) } else { cx.rng.randrange(1, 32) }),
        _ => panic!("net_poll: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("mp-players-state", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-poll-object", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-game-poll", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-go-reply", 1),
        KindDecl::new("mp-wait-dialog", 1).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-pending-deal-object", 3).guests(&[("thiscall0", None), ("thiscall3", None)]),
        KindDecl::new("mp-chat-text", 2),
        KindDecl::new("mp-deferred-object", 1).wide(),
        KindDecl::new("mp-draw-step", 1),
        KindDecl::new("mp-draw", 2),
        KindDecl::new("mp-draw-player", 1),
    ];
    common::module("net_poll", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
