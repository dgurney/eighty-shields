//! The network game's received messages, for the tests of the code that takes them (the
//! poll, 0x00468b70, the handlers of the held ones, 0x0046f8b0, and each kind's handler,
//! civ3/net/received*.cpp, civ3/include/civ3/net/received.h): a message as the layer hands it
//! over, a block whose head mp_message_make and mp_message_send filled on the sender's machine
//! and the layer's send stamped (civ3/include/civ3/net/message.h), and the layer's queue that the
//! stub of its receive answers from (gen-stubs' messages.rs).
//!
//! - `mp-received:<kind>`: one message of a kind (net/message.h's MessageKind; `any`: of any
//!   kind past the setup's) as 0x0046f8b0 hands it to the kind's handler, with what the handler
//!   reads besides (`message`), or as the poll takes it from the layer (`body`);
//! - `received` and `queue_received`: the same for a module's own worlds, and the table of
//!   messages that the receive's stub answers in turn.
//!
//! A message's fields are what its sender writes (each kind's comment names the sender), so its
//! players are the game's (0 to 31, the barbarians' 0 among them), its units and cities are the
//! world's or ones the lists no longer hold (a unit lost or a city taken on this machine before
//! the message's step came, as the game's lists change between a message's sending and its
//! handling), and its numbers are in the ranges that the senders' callers give. A handler that
//! looks a unit or a city up takes the commands' world (unit_commands::make_world: a unit, its
//! stack and the units near, the cities of city_queries' world), whose objects the lists hold,
//! which make_args' COMMAND_WORLDS has its hook make for it. The kinds the poll acts on at once
//! and those its functions make have their fields in `body`, with their senders' code; the
//! others' fields are their sender's random bytes.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::unit_commands::{COMMANDS, COMMAND_GUESTS};
use civ3_gen_units::unit_queries::Query;
use civ3_gen_stubs::marks::net::{RECEIVED_AT, RECEIVED_MARK, RECEIVED_MARK_AT};
use civ3_gen_units::place as place_bytes;
use civ3_gen_units::{place_sparse, read32};
use civ3_gen_world::cx::Cx;

/// The head's fields (message.h's MessageHeadLayout).
pub const SIZE: usize = 0x00;
pub const KIND: usize = 0x04;
pub const SEND_FLAGS: usize = 0x08;
pub const TO: usize = 0x0c;
pub const FROM: usize = 0x10;
pub const SEQUENCE: usize = 0x14;
pub const SENT_AT: usize = 0x18;
pub const TO_ID: usize = 0x1c;
pub const BUFFER: usize = 0x20;
pub const DUE_STEP: usize = 0x28;
pub const TIME: usize = 0x2c;
pub const HEAD: usize = 0x30;
/// DPNSEND_GUARANTEED, the flags of every sender's send (message.h's `guaranteed`).
const GUARANTEED: i64 = 8;

/// Who a message came from and when: the sender's slot (mp_local_player_slot, 0x00495ab0: a
/// record's, 1 to 8, or the screen player, 1 to 31), the sender's step, of which the head's
/// due step is two on (net::message_make), and where it was sent to.
#[derive(Clone, Copy)]
pub struct Sender {
    pub from: i64,
    pub step: i64,
    /// mp_message_send's destination (net::Destination): 0 for every player, -1 the host, -2
    /// the sender's own machine, 1 to 8 a record's.
    pub to: i64,
    /// The DirectPlay id it wrote to the head's to_id: none for every player
    /// (DPNID_ALL_PLAYERS_GROUP), else the destination's (0x0047b4c6).
    pub to_id: i64,
}

/// The size and the fields of a message of `kind` from its sender (the module's doc), at
/// `step` of the receiver's: for the kinds the poll acts on at once.
pub fn body(cx: &mut Cx, kind: i64, s: &Sender) -> (usize, Vec<(usize, i64)>) {
    match kind {
        // The go reply (0x00467f00's and the poll's, 0x00468d9a): the sender's player, its
        // step, and a draw of the game's generator below 0x400.
        0x0a => (0x3c, vec![(0x30, s.from), (0x34, s.step), (0x38, cx.rng.randrange_to(0x400))]),
        // The turn's end (0x00469233): the player whose turn ended.
        0x12 => (0x34, vec![(0x30, s.from)]),
        // The turn's begin (the host's 0x00467e1e): due three steps on rather than two
        // (0x00467e3d), and the player whose turn begins.
        0x13 => (0x34, vec![(DUE_STEP, s.step + 3), (0x30, cx.rng.randrange(1, 9))]),
        // The latency (0x0046eced..0x0046eeb9): the ms to add, 10, -10 or 20, and -1.
        0x1d => (0x38, vec![(0x30, cx.rng.choice(&[10, -10, 20])), (0x34, -1)]),
        // A chat (0x00472410): the player, then the text, to its NUL.
        0x1f => {
            let n = cx.rng.randrange_to(0x40);
            let mut f = vec![(0x30, s.from)];
            for i in 0..(n + 4) / 4 {
                let mut w = 0i64;
                for b in 0..4 {
                    if i * 4 + b < n {
                        w |= cx.rng.randrange(0x20, 0x7f) << (8 * b);
                    }
                }
                f.push((0x34 + 4 * i as usize, w));
            }
            (0x134, f)
        }
        // An audience (mp_send_audience, 0x004726a0): the player who asks, the one asked.
        0x20 => (0x38, vec![(0x30, s.from), (0x34, cx.rng.randrange(1, 9))]),
        // Its reply (0x0047798e): the one asked, the one who asked, and the answer (0 to 4).
        0x21 => (0x3c, vec![(0x30, cx.rng.randrange(1, 9)), (0x34, s.from), (0x38, cx.rng.randrange_to(5))]),
        // 0x52 (0x00474f20): a player or -1, and a count.
        0x52 => (0x38, vec![(0x30, cx.rng.choice(&[-1, s.from])), (0x34, cx.rng.randrange_to(100))]),
        // A slot joined (0x00475de0): the slot.
        0x68 => (0x34, vec![(0x30, cx.rng.randrange(1, 9))]),
        // The others: a head alone, or the sender's words.
        _ => (HEAD + 4 * cx.rng.choice(&[0, 0, 1, 3]) as usize, Vec::new()),
    }
}

/// A sender of a message to this machine: its slot, its step near `step`, and where it was
/// sent.
pub fn sender(cx: &mut Cx, step: i64, local_id: i64) -> Sender {
    let from = if cx.rng.random() < 0.8 { cx.rng.randrange(1, 9) } else { cx.rng.randrange(1, 32) };
    let (to, to_id) = match cx.rng.randrange_to(3) {
        0 => (0, 0),
        1 => (-1, local_id),
        _ => (cx.rng.randrange(1, 9), local_id),
    };
    Sender { from, step: (step + cx.rng.randrange(-2, 3)) & 0xffff_ffff, to, to_id }
}

/// The message's bytes: the head as its sender's send left it, then the fields (which may
/// set the head's due step otherwise), the rest of the body the sender's bytes.
pub fn received(cx: &mut Cx, kind: i64, s: &Sender) -> R<i64> {
    let (size, fields) = body(cx, kind, s);
    let mut bytes: Vec<u8> = (0..size).map(|_| cx.rng.randrange_to(256) as u8).collect();
    let mut put = |at: usize, v: i64| bytes[at..at + 4].copy_from_slice(&d(v));
    put(SIZE, size as i64);
    put(KIND, kind);
    put(SEND_FLAGS, GUARANTEED);
    put(TO, s.to);
    put(FROM, s.from);
    put(TO_ID, s.to_id);
    // mp_message_make's label, cleared (0x0047b451); its buffer the layer's handle of the
    // DirectPlay buffer it received the message in, which its free hands back (0x0049b27b).
    put(0x24, 0);
    put(DUE_STEP, s.step + 2);
    for (at, v) in fields {
        put(at, v);
    }
    let buffer = cx.rng.randrange(1, 0x1_0000_0000);
    let sequence = cx.rng.randrange(0, 0x1_0000);
    let sent_at = cx.rng.randrange(0, 0x1_0000_0000);
    let time = if cx.rng.random() < 0.5 { cx.rng.choice(&[0, 0, 7, 50]) } else { cx.rng.randrange(0, 2000) };
    let mut put = |at: usize, v: i64| bytes[at..at + 4].copy_from_slice(&d(v));
    put(BUFFER, buffer);
    put(SEQUENCE, sequence);
    put(SENT_AT, sent_at);
    put(TIME, time);
    place_bytes(cx, &bytes)
}

/// The table that the receive's stub answers from: the messages in turn, then none.
pub fn queue_received(cx: &mut Cx, messages: &[i64]) -> R<()> {
    let mut table = messages.to_vec();
    table.push(0);
    let at = place_bytes(cx, &words(&table))?;
    cx.st.write32(RECEIVED_AT, at);
    cx.st.write32(RECEIVED_MARK_AT, RECEIVED_MARK);
    Ok(())
}

/// The players' records (civ3/include/civ3/game/player.h): their stride, id and contact.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_ID: i64 = 0x1C;
const PLAYER_CONTACT: i64 = 0xEB0;
/// The game's player bits (game.h).
const GAME_PLAYER_BITS: i64 = 0x68;
/// The network object's (mp_object.h): the request to end the game noted.
const MP_END_REQUESTED: i64 = 0x216B;
/// The abandonments' queue (received.h's MpAbandons): its entries and its arrays' places.
const ABANDONS: i64 = 0x200;
const ABANDON_STEPS: i64 = 0x800;
const ABANDON_PLAYERS: i64 = 0x1000;
/// A unit's and a city's id (unit.h, city.h).
const OBJECT_ID: i64 = 0x20;

/// The kinds whose handler takes a unit or a city of the commands' world.
const WORLD_KINDS: &[i64] = &[0x10, 0x11, 0x16, 0x17, 0x1B, 0x1E, 0x27, 0x28, 0x31, 0x3E, 0x45, 0x4A, 0x4E, 0x57, 0x59, 0x61, 0x64, 0x66, 0x71, 0x73];
/// The kinds whose handler runs the unit's turn (its vtable's slot 0x54, unit.h's take_turn).
const TURN_KINDS: &[i64] = &[0x10, 0x11, 0x17, 0x1B, 0x27];
/// The kinds whose handler ends with the selected unit's wait (received_units.cpp's after_command).
const COMMAND_KINDS: &[i64] = &[0x10, 0x11, 0x17, 0x1B, 0x27, 0x28, 0x31, 0x73];
/// A unit's (unit.h): its place, its opponent's id (the part at 0x22c's 0x1c) and its vtable's
/// take_turn.
const UNIT_X: i64 = 0x24;
const UNIT_Y: i64 = 0x28;
const UNIT_OPPONENT: i64 = 0x22C + 0x1C;
const TAKE_TURN_SLOT: i64 = 0x54;
/// The main screen's selected unit (main_screen.h) and the game's preferences (game.h).
const MAIN_SCREEN_CURRENT_UNIT: i64 = 0x4D74;
const GAME_PREFERENCES: i64 = 0x20;
/// A unit's damage, status, orders, automation and group move (unit.h).
const UNIT_DAMAGE: i64 = 0x4C;
const UNIT_STATUS: i64 = 0x48;
const UNIT_STATE: i64 = 0x64;
const UNIT_AUTOMATED: i64 = 0x68;
const UNIT_OWNER: i64 = 0x34;
const UNIT_GROUP_MOVE: i64 = 0x1E8;
/// The game's human players (game.h), the city screen's refresh (controls.h's Window::refresh)
/// and the main interface's flag of being open.
const GAME_HUMANS: i64 = 0x64;
/// A player's government and luxury rate, its science's and tax's after it (player.h).
const PLAYER_GOVERNMENT: i64 = 0xA0;
const PLAYER_LUXURY: i64 = 0x1A4;
/// A city's owner and its citizens' list (city.h).
const CITY_OWNER: i64 = 0x28;
const CITY_CITIZENS_LIST: i64 = 0xDC;
const WINDOW_REFRESH: i64 = 0x124;

/// The size of a message of a kind whose handler `message` makes it for (mp_message_make's, as
/// its sender gives it), or none for the others.
fn handled_size(kind: i64) -> Option<i64> {
    Some(match kind {
        0x3E | 0x53 | 0x5B | 0x64 => 0x38,
        0x1B | 0x18 | 0x1E | 0x4F => 0x3C,
        0x59 | 0x61 => 0x44,
        0x10 => 0x44,
        0x11 | 0x16 | 0x66 => 0x40,
        0x28 => 0x48,
        0x73 => 0x38,
        0x4A | 0x4E | 0x60 => 0x40,
        0x17 | 0x27 | 0x31 => 0x48,
        0x45 => 0x64,
        0x57 | 0x58 | 0x5F => 0x34,
        0x62 => 0xC4,
        0x6B => 0x30,
        0x6D => 0x1030,
        0x71 => 0x3C,
        _ => return None,
    })
}

/// The kind a `mp-received:<kind>` names.
fn kind_of(k: &Kind) -> i64 {
    let (_, param) = k.text.split_once(':').expect("mp-received:<kind>");
    i64::from_str_radix(param.trim_start_matches("0x"), 16).expect("a kind in hex")
}

/// A player of the game: mostly the people's 1 to 8 of a network game, now and then the
/// barbarians' 0 or another of the 32.
fn a_player(cx: &mut Cx) -> i64 {
    if cx.rng.random() < 0.8 { cx.rng.randrange(1, 9) } else { cx.rng.choice(&[0, 9, 31]) }
}

/// The id of a unit of the world, or one the list no longer holds (above its last, or -1).
fn a_unit_id(cx: &mut Cx) -> i64 {
    let q = cx.ctx.get::<Query>().expect("the commands' world").clone();
    let mut units = vec![q.unit];
    units.extend_from_slice(&q.stack);
    units.extend_from_slice(&q.near);
    if cx.rng.random() < 0.85 {
        let u = cx.rng.choice(&units);
        read32(cx.st, u + OBJECT_ID)
    } else {
        let last = read32(cx.st, cx.places["unit_list"] + 0x10);
        cx.rng.choice(&[-1, last + 1])
    }
}

/// The city of an id the list holds, or none.
fn held_city(cx: &mut Cx, id: i64) -> i64 {
    let list = cx.places["city_list"];
    let slots = read32(cx.st, list + 4);
    if slots == 0 || id < 0 || id > read32(cx.st, list + 0x10) {
        return 0;
    }
    let item = read32(cx.st, slots + 8 * id + 4);
    if item == 0 { 0 } else { item - 0x1C }
}

/// A city's owner, the byte its world wrote.
fn city_owner(cx: &mut Cx, city: i64) -> i64 {
    let b = cx.st.read_written(city + CITY_OWNER, 1).expect("a city's owner, which its world writes");
    i64::from(b[0])
}

/// The id of a city of the world, or one the list no longer holds.
fn a_city_id(cx: &mut Cx) -> i64 {
    let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
    if !cities.is_empty() && cx.rng.random() < 0.85 {
        let city = cx.rng.choice(&cities);
        read32(cx.st, city + OBJECT_ID)
    } else {
        let last = read32(cx.st, cx.places["city_list"] + 0x10);
        cx.rng.choice(&[-1, last + 1])
    }
}

/// Bits of a player's contact (Player::Contact): those the diplomacy messages' senders set
/// and clear, one or a few.
fn contact_bits(cx: &mut Cx) -> i64 {
    let one = 1i64 << cx.rng.randrange_to(8);
    if cx.rng.random() < 0.7 { one } else { one | 1 << cx.rng.randrange_to(8) }
}

/// The unit of an id the list holds, or none.
fn held_unit(cx: &mut Cx, id: i64) -> i64 {
    let list = cx.places["unit_list"];
    let slots = read32(cx.st, list + 4);
    if slots == 0 || id < 0 || id > read32(cx.st, list + 0x10) {
        return 0;
    }
    let item = read32(cx.st, slots + 8 * id + 4);
    if item == 0 { 0 } else { item - 0x1C }
}

/// Where the sender had the unit: mostly where it is, else a tile next to it, which the
/// handler moves it to first (unit_move).
fn sender_place(cx: &mut Cx, unit: i64) -> (i64, i64) {
    if unit == 0 {
        return (cx.rng.randrange_to(8), cx.rng.randrange_to(8));
    }
    let (x, y) = (read32(cx.st, unit + UNIT_X), read32(cx.st, unit + UNIT_Y));
    if cx.rng.random() < 0.8 {
        (x, y)
    } else {
        let (dx, dy) = cx.rng.choice(&[(1, 1), (-1, 1), (1, -1), (-1, -1), (2, 0), (0, 2)]);
        (x + dx, y + dy)
    }
}

/// A tile of a unit's command: near the unit, or anywhere of the world's few rows.
fn target_place(cx: &mut Cx, unit: i64) -> (i64, i64) {
    let (x, y) = if unit != 0 { (read32(cx.st, unit + UNIT_X), read32(cx.st, unit + UNIT_Y)) } else { (2, 2) };
    let (dx, dy) = cx.rng.choice(&[(0, 0), (1, 1), (-1, 1), (2, 0), (3, 1)]);
    (x + dx, y + dy)
}

/// What the commands' handlers read of the game besides the unit: its turn's method a callback
/// (thiscall0, as each unit's vtable is the class's), its opponent none or another unit, the
/// main screen's selected unit (the unit, another or none), the preference of the next unit's
/// selection and the game type.
fn command_state(cx: &mut Cx, kind: i64, unit: i64) {
    if unit != 0 {
        if TURN_KINDS.contains(&kind) {
            let vtable = read32(cx.st, unit);
            let turn = cx.guests["thiscall0"].entry();
            cx.st.write32(vtable + TAKE_TURN_SLOT, turn);
        }
        let opponent = if cx.rng.random() < 0.8 { -1 } else { a_unit_id(cx) };
        cx.st.write32(unit + UNIT_OPPONENT, opponent & M32);
    }
    if COMMAND_KINDS.contains(&kind) {
        let other = cx.ctx.get::<Query>().map_or(0, |q| q.near.first().copied().unwrap_or(0));
        let current = cx.rng.choice(&[unit, unit, 0, other]);
        cx.st.write32(cx.places["main_screen"] + MAIN_SCREEN_CURRENT_UNIT, current);
        let prefs = read32(cx.st, cx.places["game"] + GAME_PREFERENCES) & !0x4000_0000;
        let pick = if cx.rng.random() < 0.5 { 0x4000_0000 } else { 0 };
        cx.st.write32(cx.places["game"] + GAME_PREFERENCES, prefs | pick);
    }
    // mp_game_type: the setup's 0 to 2 (mp_game_type_reset and the setup screen's choice).
    let t = cx.rng.randrange_to(3);
    cx.st.write32(cx.places["mp_game_type"], t);
}

/// The scenario's governments of the players' (GOVT records, 0x1e8 bytes), their rates' caps as
/// the install's records have them (real_biq), as many as `n`.
fn governments(cx: &mut Cx, n: i64) -> Result<(), GenError> {
    let mut records = Sparse::new(0x1E8 * n as usize);
    for k in 0..n {
        let cap = civ3_gen_checks::real_biq::field_value(cx.rng, "GOVT", 0x1BC, 4, true, None)?;
        records.put_u32((0x1E8 * k + 0x1BC) as usize, cap);
    }
    let at = place_sparse(cx, &records)?;
    cx.st.write32(cx.places["scenario_governments"], at);
    cx.st.write32(cx.places["scenario_government_count"], n);
    Ok(())
}

/// A unit's orders as kind 0x11's handler reads them: none or a few, automated or not, moving
/// with a group or not; the people's players, its owner among them or not, and the owner's id
/// its index.
fn unit_orders(cx: &mut Cx, unit: i64) {
    let state = cx.rng.choice(&[0, 0, 1, 0xF, 0x10]);
    cx.st.write32(unit + UNIT_STATE, state);
    cx.st.write(unit + UNIT_AUTOMATED, &[u8::from(cx.rng.random() < 0.3)]);
    cx.st.write(unit + UNIT_GROUP_MOVE, &[u8::from(cx.rng.random() < 0.3)]);
    let owner = read32(cx.st, unit + UNIT_OWNER);
    let players = cx.places["players"];
    cx.st.write32(players + owner * PLAYER_SIZE + PLAYER_ID, owner);
    // Player 1 a person's, and the owner now and then; never the barbarians, whom no person plays.
    let owner_bit = if owner != 0 && cx.rng.random() < 0.6 { 1 << owner } else { 0 };
    cx.st.write32(cx.places["game"] + GAME_HUMANS, owner_bit | 2);
}

fn message(cx: &mut Cx, kind: i64, edge: Option<usize>) -> Result<i64, GenError> {
    // The commands' world, which the hook of make_args' COMMAND_WORLDS made for these.
    if WORLD_KINDS.contains(&kind) {
        assert!(cx.ctx.get::<Query>().is_some(), "mp-received:{kind:#x}: its function needs COMMAND_WORLDS' world");
    }
    let size = handled_size(kind).expect("a kind with a handler's fields");
    let mut m = Sparse::new(size as usize);
    m.put_u32(0, size);
    m.put_u32(4, kind);
    let players = cx.places["players"];
    match kind {
        // mp_send_preferences: the screen player and the box's state.
        0x53 => {
            m.put_u32(0x30, a_player(cx));
            m.put(0x34, &[u8::from(cx.rng.random() < 0.5)]);
        }
        // mp_send_research: the player's bulbs, which research gathers from none up.
        0x5B => {
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, cx.rng.choice(&[0, 1, 37, 500, 4000]));
        }
        // mp_send_diplomacy: the player, the other, the bits and whether to clear them; and the
        // contact both ways as the game keeps it (the invariants' contact).
        0x60 => {
            let p = a_player(cx);
            let o = a_player(cx);
            m.put_u32(0x30, p);
            m.put_u32(0x34, o);
            m.put_u32(0x38, contact_bits(cx));
            m.put(0x3C, &[u8::from(cx.rng.random() < 0.5)]);
            let both = if p == o { 0 } else { cx.rng.choice(&[0, 1, 3, 0x41]) };
            cx.st.write32(players + p * PLAYER_SIZE + PLAYER_CONTACT + 4 * o, both);
            cx.st.write32(players + o * PLAYER_SIZE + PLAYER_CONTACT + 4 * p, both);
        }
        // mp_send_palace: the player's palace record's fields (palace.h): the achievements' bits,
        // the parts (-1 or a part of a style, 0 to 31), the levels offered and built and the
        // places built.
        0x62 => {
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, cx.rng.choice(&[0, 1, 5, 0x41]));
            for k in 0..32 {
                let part = if cx.rng.random() < 0.6 { -1 } else { cx.rng.randrange_to(32) };
                m.put_u32((0x38 + 4 * k) as usize, part & M32);
            }
            let built = cx.rng.randrange_to(8);
            m.put_u32(0xB8, built + cx.rng.randrange_to(3));
            m.put_u32(0xBC, built);
            m.put_u32(0xC0, (1 << built) - 1);
        }
        // mp_send_unit_status: the unit and a status bit of a combat's credit
        // (civ3/game/combat_credit.cpp).
        0x64 => {
            m.put_u32(0x30, a_unit_id(cx) & M32);
            m.put_u32(0x34, cx.rng.choice(&[1, 2, 4, 0x200]));
        }
        // The host's step: every player's contacts, as they hold them.
        0x6D => {
            for k in 0..32 * 32 {
                m.put_u32(HEAD + 4 * k as usize, cx.rng.choice(&[0, 0, 1, 3]));
            }
        }
        // mp_send_abandon_city: the city and its owner; and the queue as earlier messages left it,
        // entries free (-1) or of cities with their steps (1 to 3) and players.
        0x3E => {
            let city = a_city_id(cx);
            m.put_u32(0x30, city & M32);
            m.put_u32(0x34, a_player(cx));
            // The edges: the queue empty, full, and holding the city.
            let queue = cx.places["mp_abandons"];
            let used = match edge {
                Some(0) => 0,
                Some(1) => ABANDONS,
                _ => cx.rng.choice(&[0, 1, 1, 3]),
            };
            let held = used > 0 && (edge == Some(2) || edge.is_none() && cx.rng.random() < 0.3);
            let held_at = if held { cx.rng.randrange_to(used) } else { -1 };
            for k in 0..ABANDONS {
                let (id, steps, player) = if k < used {
                    let id = if k == held_at { city } else { cx.rng.randrange(0, 0x100) };
                    (id, cx.rng.randrange(1, 4), a_player(cx))
                } else {
                    (-1, cx.rng.choice(&[0, -1]), -1)
                };
                cx.st.write32(queue + 4 * k, id & M32);
                cx.st.write32(queue + ABANDON_STEPS + 4 * k, steps & M32);
                cx.st.write32(queue + ABANDON_PLAYERS + 4 * k, player & M32);
            }
            // The RULE's largest sizes of a town and a city (the editor's 1 to 100, the town's
            // the smaller).
            let town = cx.rng.choice(&[6, 6, 4, 8]);
            cx.st.write32(cx.places["scenario_city_level_max_size"], town);
            cx.st.write32(cx.places["scenario_city_level_max_size"] + 4, town * 2);
        }
        // mp_request_end: the head alone; and whether a request has come before.
        0x6B => {
            cx.st.write(cx.places["mp_object"] + MP_END_REQUESTED, &[u8::from(cx.rng.random() < 0.3)]);
        }
        // mp_run_game: the player whose units' orders run.
        0x58 => m.put_u32(0x30, a_player(cx)),
        // mp_send_wake_transported: the transport.
        0x57 => m.put_u32(0x30, a_unit_id(cx) & M32),
        // 0x00475590: a player, its id its index (the invariants'), in the game or not.
        0x5F => {
            let p = a_player(cx);
            m.put_u32(0x30, p);
            cx.st.write32(players + p * PLAYER_SIZE + PLAYER_ID, p);
            let bits = if cx.rng.random() < 0.7 { 1 << p | 1 } else { 1 };
            cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
        }
        // 0x0046cf40's: the city, then city_queue_add's index (-1 to 9), id and type (1 an
        // improvement, 2 a unit; city.h's CityOrder).
        0x4E => {
            m.put_u32(0x30, a_city_id(cx) & M32);
            m.put_u32(0x34, cx.rng.choice(&[-1, 0, 1, 4, 8, 9]) & M32);
            m.put_u32(0x38, cx.rng.randrange_to(8));
            m.put_u32(0x3C, cx.rng.choice(&[1, 2]));
        }
        // mp_send_landmass_rally: the city and a tile of the map, as words.
        0x71 => {
            m.put_u32(0x30, a_city_id(cx) & M32);
            let (x, y) = (cx.rng.randrange_to(20), cx.rng.randrange_to(20));
            m.put(0x34, &(x as u16).to_le_bytes());
            m.put(0x38, &(y as u16).to_le_bytes());
        }
        // mp_unit_set_state: the unit, a state of its orders (Unit::State, 0 to 0x22) and the
        // sender's screen player.
        0x1B => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, id & M32);
            m.put_u32(0x34, cx.rng.choice(&[0, 1, 0xF, 0x10, 0x14, 0x1A, 0x22]));
            m.put_u32(0x38, a_player(cx));
            command_state(cx, kind, unit);
        }
        // mp_send_goto: the unit, its destination and where it was.
        0x17 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x34, id & M32);
            let (gx, gy) = target_place(cx, unit);
            let (x, y) = sender_place(cx, unit);
            for (at, v) in [(0x38, gx), (0x3C, gy), (0x40, x), (0x44, y)] {
                m.put_u32(at, v & M32);
            }
            command_state(cx, kind, unit);
        }
        // mp_send_unit_target: the unit, the tile, the main screen's mode of the command
        // (main_screen_unit_target's callers' 0x1f to 0x21 and the go-to's 0) and where it was.
        0x27 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, id & M32);
            let (tx, ty) = target_place(cx, unit);
            let (x, y) = sender_place(cx, unit);
            let mode = cx.rng.choice(&[0, 0x1F, 0x20, 0x21]);
            for (at, v) in [(0x34, tx), (0x38, ty), (0x3C, mode), (0x40, x), (0x44, y)] {
                m.put_u32(at, v & M32);
            }
            command_state(cx, kind, unit);
        }
        // mp_send_join: the unit, the tile, the join's flag, by air or not, and where it was.
        0x31 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, id & M32);
            let (tx, ty) = target_place(cx, unit);
            let (x, y) = sender_place(cx, unit);
            for (at, v) in [(0x34, tx), (0x38, ty), (0x40, x), (0x44, y)] {
                m.put_u32(at, v & M32);
            }
            m.put(0x3C, &[u8::from(cx.rng.random() < 0.5), u8::from(cx.rng.random() < 0.4), 0, 0]);
            command_state(cx, kind, unit);
        }
        // mp_send_nuke: the unit, the tile, the unit that shot it down (-1 for none) and whether
        // it did, and the victims' bytes, a flag by player.
        0x45 => {
            let id = a_unit_id(cx);
            m.put_u32(0x30, id & M32);
            let unit = held_unit(cx, id);
            let (x, y) = target_place(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            let sdi = if cx.rng.random() < 0.5 { -1 } else { a_unit_id(cx) };
            m.put_u32(0x3C, sdi & M32);
            m.put_u32(0x40, cx.rng.randrange_to(2));
            for k in 0..0x20 {
                m.put(0x44 + k, &[u8::from(cx.rng.random() < 0.3)]);
            }
        }
        // mp_send_air_bombard: the unit, the tile and the direction of the bombardment (0 to 7).
        0x4A => {
            let id = a_unit_id(cx);
            m.put_u32(0x30, id & M32);
            let unit = held_unit(cx, id);
            let (x, y) = target_place(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            m.put_u32(0x3C, cx.rng.randrange_to(8));
        }
        // mp_send_unit: the sender's screen player, the unit and its tile; and the unit's orders,
        // automation and group move, and the people's players with its owner's id.
        0x11 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, id & M32);
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x38, x & M32);
            m.put_u32(0x3C, y & M32);
            if unit != 0 {
                unit_orders(cx, unit);
            } else {
                cx.st.write32(cx.places["game"] + GAME_HUMANS, 2);
            }
            command_state(cx, kind, unit);
        }
        // mp_send_unit_command and 0x0046bf10: the unit, a command of main_screen_issue_command's
        // (unit_commands' COMMANDS, the six it skips the turn of among them) and where it was;
        // and the city screen's refresh, which its units' scroll calls where it is shown.
        0x10 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x34, id & M32);
            let command = if cx.rng.random() < 0.5 {
                cx.rng.choice(&[8, 0x2000_0001, 0x2000_1000, 0x1000_0040, 0x1000_0080, 0x1000_0100])
            } else {
                cx.rng.choice(&COMMANDS)
            };
            m.put_u32(0x38, command);
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x3C, x & M32);
            m.put_u32(0x40, y & M32);
            write_table(cx, cx.places["city_form"], &[(WINDOW_REFRESH, "thiscall0")])?;
            command_state(cx, kind, unit);
        }
        // mp_unit_wake: the unit and where it was; its damage, of none to more than its hit
        // points, and the main interface's flag.
        0x16 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x34, id & M32);
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x38, x & M32);
            m.put_u32(0x3C, y & M32);
            if unit != 0 {
                let damage = cx.rng.choice(&[0, 0, 1, 2, 4, 9]);
                cx.st.write32(unit + UNIT_DAMAGE, damage);
            }
            cx.st.write(cx.places["main_gui_open"], &[u8::from(cx.rng.random() < 0.7)]);
        }
        // 0x0047a990's: the unit, the tile, whether by the main screen's command and where it was;
        // its damage and whether it attacked this turn (status bit 2).
        0x28 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, id & M32);
            let (tx, ty) = target_place(cx, unit);
            let (x, y) = sender_place(cx, unit);
            for (at, v) in [(0x34, tx), (0x38, ty), (0x40, x), (0x44, y)] {
                m.put_u32(at, v & M32);
            }
            m.put(0x3C, &[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
            if unit != 0 {
                let damage = cx.rng.choice(&[0, 0, 1, 2, 9]);
                cx.st.write32(unit + UNIT_DAMAGE, damage);
                let status = read32(cx.st, unit + UNIT_STATUS) & !4 | if cx.rng.random() < 0.3 { 4 } else { 0 };
                cx.st.write32(unit + UNIT_STATUS, status);
            }
            command_state(cx, kind, unit);
        }
        // mp_send_rebase: a unit the list holds (the handler reads its owner in any case,
        // 0x0047a6d1) and the carrier, held or not.
        0x73 => {
            let q = cx.ctx.get::<Query>().expect("the commands' world").clone();
            let unit = q.unit;
            m.put_u32(0x30, read32(cx.st, unit + OBJECT_ID));
            m.put_u32(0x34, a_unit_id(cx) & M32);
            command_state(cx, kind, unit);
        }
        // The move's attack (civ3/game/unit_move.cpp): the unit, its tile and its unknown_230,
        // -1 as constructed or another unit's id.
        0x66 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put_u32(0x30, id & M32);
            let (x, y) = sender_place(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            let other = if cx.rng.random() < 0.5 { -1 } else { a_unit_id(cx) };
            m.put_u32(0x3C, other & M32);
        }
        // mp_send_rate_change: the player, a slider's step or more (-10 to 10) and which rate;
        // the player's government and rates as the sliders leave them (ten in all, luxury and
        // science within the cap), and the screen player, the player or another.
        0x18 => {
            let p = a_player(cx);
            m.put_u32(0x30, p);
            m.put_u32(0x34, cx.rng.choice(&[-10, -3, -1, 0, 1, 2, 10]) & M32);
            m.put(0x38, &[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
            let n = 4;
            governments(cx, n)?;
            let g = cx.rng.randrange_to(n);
            let base = players + p * PLAYER_SIZE;
            cx.st.write32(base + PLAYER_GOVERNMENT, g);
            let lux = cx.rng.randrange_to(5);
            let sci = cx.rng.randrange_to(11 - lux).min(6);
            for (at, v) in [(PLAYER_LUXURY, lux), (PLAYER_LUXURY + 4, sci), (PLAYER_LUXURY + 8, 10 - lux - sci)] {
                cx.st.write32(base + at, v);
            }
            cx.st.write32(base + PLAYER_ID, p);
            let screen = if cx.rng.random() < 0.6 { p } else { a_player(cx) };
            cx.st.write32(cx.places["screen_player"], screen);
        }
        // mp_send_city_owner: the city, its owner as the sender saw it (the city's, or another
        // where the city has changed hands since) and the governor's settings, bits each.
        0x59 => {
            let id = a_city_id(cx);
            m.put_u32(0x30, id & M32);
            let city = held_city(cx, id);
            let owner = if city != 0 && cx.rng.random() < 0.7 { city_owner(cx, city) } else { a_player(cx) };
            m.put_u32(0x34, owner);
            for at in [0x38, 0x3C, 0x40] {
                m.put_u32(at, cx.rng.choice(&[0, 1, 0x10, 0x33, 0xFF]));
            }
        }
        // mp_send_specialist_type: a citizen's index in its city's list (or one past it), the
        // city, and a CTZN record; the city's citizens (city_turn's), the default citizen 0, and
        // the screen player.
        0x1E => {
            let id = a_city_id(cx);
            m.put_u32(0x34, id & M32);
            let city = held_city(cx, id);
            let mut index = cx.rng.randrange_to(3);
            if city != 0 {
                let list = civ3_gen_cities::city_turn::citizens(cx, 4, city)?;
                cx.st.write(city + CITY_CITIZENS_LIST, &list);
                let last = civ3_gen_cities::city_turn::last_citizen(&list);
                index = if cx.rng.random() < 0.85 { cx.rng.randrange_to(last + 1) } else { last + 1 };
                let owner = city_owner(cx, city);
                let screen = if cx.rng.random() < 0.6 { owner } else { a_player(cx) };
                cx.st.write32(cx.places["screen_player"], screen);
            }
            m.put_u32(0x30, index);
            m.put_u32(0x38, cx.rng.choice(&[0, 0, 1, 2]));
            cx.st.write32(cx.places["scenario_default_citizen"], 0);
        }
        // mp_send_expression: the screen player, the other party and the expression chosen, one
        // of the radio buttons' three (0x0050b5e0's division by their height).
        0x4F => {
            m.put_u32(0x30, a_player(cx));
            m.put_u32(0x34, a_player(cx));
            m.put_u32(0x38, cx.rng.randrange_to(3));
        }
        // mp_send_pillage: whether by a bombardment, a tile near the unit, the player and the unit.
        0x61 => {
            let id = a_unit_id(cx);
            let unit = held_unit(cx, id);
            m.put(0x30, &[u8::from(cx.rng.random() < 0.5), 0, 0, 0]);
            let (x, y) = target_place(cx, unit);
            m.put_u32(0x34, x & M32);
            m.put_u32(0x38, y & M32);
            let owner = if unit != 0 { read32(cx.st, unit + UNIT_OWNER) } else { a_player(cx) };
            m.put_u32(0x3C, owner);
            m.put_u32(0x40, id & M32);
        }
        _ => unreachable!(),
    }
    place_sparse(cx, &m)
}

/// A message of the kind `k` names: one a handler takes (`message`), or one as the layer hands
/// it to the poll, from a sender near a step, of `any` kind past the setup's as the senders
/// make them.
fn any_message(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<i64> {
    let (_, param) = k.text.split_once(':').expect("mp-received:<kind>");
    if param != "any" {
        let kind = kind_of(k);
        if handled_size(kind).is_some() {
            return message(cx, kind, edge);
        }
    }
    let kind = if param == "any" { cx.rng.randrange(9, 0x74) } else { kind_of(k) };
    let step = cx.rng.randrange(0, 0x1_0000);
    let local_id = cx.rng.randrange(1, 0x1_0000_0000);
    let s = sender(cx, step, local_id);
    received(cx, kind, &s)
}

fn value(cx: &mut Cx, base: &str, k: &Kind, edge: Option<usize>) -> R<Val> {
    match base {
        "mp-received" => int(any_message(cx, k, edge)?),
        // The main screen, the global, which the held messages' switch passes for the debug
        // mode's made unit (0x0046ff6f).
        "mp-main-screen" => int(cx.places["main_screen"]),
        // The diplomacy screen, the global, on which the received expression shows (0x00478be9).
        "mp-diplomacy-form" => int(cx.places["diplomacy_form"]),
        // An expression of the diplomacy screen's radio buttons, 0 to 2 (mp-received:0x4f's).
        "mp-expression" => int(match edge {
            Some(e) => e as i64,
            None => cx.rng.randrange_to(3),
        }),
        _ => panic!("net_received: no kind {base}"),
    }
}

/// A kind's guests: the commands' world's for the kinds that take it.
fn guests(text: &str) -> Vec<(&'static str, Option<i64>)> {
    let kind = text.split_once(':').map(|(_, p)| i64::from_str_radix(p.trim_start_matches("0x"), 16).unwrap_or(0));
    if kind.is_some_and(|k| WORLD_KINDS.contains(&k)) { COMMAND_GUESTS.to_vec() } else { Vec::new() }
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("mp-received", 4).param().wide(), KindDecl::new("mp-main-screen", 1), KindDecl::new("mp-diplomacy-form", 1), KindDecl::new("mp-expression", 3)];
    let mut m = common::module("net_received", kinds, |cx, k: &Kind, edge| {
        civ3_gen_controls::ui_parts::begin(cx, k);
        value(cx, k.base, k, edge)
    });
    m.kind_guests = Some(guests);
    m
}
