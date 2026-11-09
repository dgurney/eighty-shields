//! The save's body (civ3/game/save_body.cpp): the game's objects whose records serialize_game_data
//! writes and reads, the buffer of a save's records that a load reads, and what a load resets.
//!
//! The objects' record methods are callbacks (gen-stubs' callbacks.rs): every static object's vtable
//! (the scenario's, the game's, the console's, the map's world's, the players', FAXX's, the replay's
//! and the network object's) writes nothing and gives 4 to 0x40 bytes (save_record_write), as no
//! object's write fails, and reads by stepping over the record at its argument (save_record_skip);
//! the network queue's serialize does either (save_record_serialize). The lists' objects, written,
//! are the same; those a load makes are the game's constructors' (the unit's and the colony's and the
//! victory location's copied, the city's and the buildings' stubs, which set their vtables), whose
//! vtables' reads (overrides.toml's globals) take the object's id from its record (save_object_read),
//! and a unit's the fields it is placed by (save_unit_read). The palaces and the tutorial are read and
//! written by DataIO's own methods, so their DataIO is a game's (their FOURCCs and sizes, their blocks
//! their fields) and their records hold their FOURCCs; the history's record is its stubs'.
//!
//! - save-body-way: the second argument, 1 to write, 0 to read; the other kinds go by it.
//! - save-body: the buffer, a write's room or a load's records, and the world around it: the save's
//!   format (the current one for a write; for a load one the loader accepts, 0x0e.0 and up, with a
//!   minor from 0x11 on, but never 1), the static objects, the game's counts, the players' (whose
//!   unit counts a corrupt save leaves below 0 now and then, by as many units as the game's count
//!   lacks of the records it holds, which the body's fix gives back), the lists by id (a write's, of
//!   objects; a load's, with the objects of the game it replaces), the units on each tile, the
//!   palaces, the animator, the tutorial, the main screen's fonts, and for a load the records of each
//!   object, in the order the body reads them, of which one is cut short (a size of -8, or for a
//!   palace's or the tutorial's another FOURCC) in a load of every edge but the first: the lists'
//!   ids in the order the writer writes them, by slot, with gaps, past the lists' capacity now and
//!   then, and in a corrupt save out of order or repeated; the units on the map's tiles.
//! - save-animator: the animator (its global), as a game leaves it: its units (unit_count of 0 to 4,
//!   each a unit), its vector of waiting units and of animations, empty, null or of a few.
//! - save-tutorial: the tutorial (its global): off with no texts, or on with its four; its DataIO
//!   the game's.
//! - save-players (a global): the players, each with its index as its id and an era.

use crate::d;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::{Sparse, Where};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects;

type R<T> = Result<T, GenError>;

const PLAYERS: i64 = 32;
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_ID: i64 = 0x1C;
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_UNIT_COUNT: i64 = 0x18C;
// The game's counts of the objects a save holds, its flags (keep_random_state) and its players.
const GAME_UNITS: i64 = 0x34;
const GAME_CITIES: i64 = 0x38;
const GAME_COLONIES: i64 = 0x3C;
const GAME_FLAGS: i64 = 0x24;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_AIRBASES: i64 = 0x148;
const KEEP_RANDOM_STATE: i64 = 0x100;
// A list by id (id_list.h) and the capacity its reset gives it.
const LIST_SLOTS: i64 = 4;
const LIST_FREE_HEAD: i64 = 8;
const LIST_FREE_COUNT: i64 = 0xC;
const LIST_LAST: i64 = 0x10;
const LIST_CAPACITY: i64 = 0x14;
const START_CAPACITY: i64 = 100;
const ITEM_BASE: i64 = 0x1C;
// DataIO's fields.
const IO_FOURCC: i64 = 8;
const IO_SIZE: i64 = 0xC;
const IO_BLOCK_BEGIN: i64 = 0x14;
const IO_BLOCK_END: i64 = 0x18;
// The palaces' and the tutorial's records (saves/benchmark_civ3complete.SAV's: PALV 0x94, TUTR
// 0x5c), their blocks from 0x1c on.
const PALACE_SIZE: i64 = 0xB0;
const PALV_SIZE: i64 = 0x94;
const TUTR_SIZE: i64 = 0x5C;
const TUTORIAL_TEXTS: i64 = 0x2784;
// The map's world's DataIO, the network object's queue and its dword a load lowers, the main
// screen's cities' font.
const MAP_WORLD: i64 = 0x1F4;
const MP_QUEUE: i64 = 0x216C;
const MAIN_SCREEN_CITY_FONT: i64 = 0x4EB0;
// The animator's fields (animator.h).
const ANIMATOR_TIMERS: i64 = 8;
const ANIMATOR_TIMER_COUNT: i64 = 0x1008;
const ANIMATOR_ANIMATIONS: i64 = 0x18DC;
const ANIMATOR_WAITING: i64 = 0x18FC;
// The animator's units as far as its reset writes them (their 0x24d and their animation's 0x12c,
// 0x3a8), and its waiting units as far as their 0x24e.
const TIMER_UNIT_SIZE: i64 = 0x3AC;
const WAITING_UNIT_SIZE: i64 = 0x250;
// A unit's record as save_unit_read takes it: its fields from 0x20 on, of which the place, the
// owner, `selected` and `state`.
const UNIT_FIELDS: usize = 0x48;
const UNIT_X: usize = 0x24 - 0x20;
const UNIT_OWNER: usize = 0x34 - 0x20;
const UNIT_SELECTED: usize = 0x5C - 0x20;
const UNIT_STATE: usize = 0x64 - 0x20;
// The lists' objects as far as their owners (objects::ID_LIST_OWNERS).
const OBJECT_SIZE: i64 = 0x38;
const SCENARIO_BYTES: usize = 0x100;
const WRITE_ROOM: i64 = 0x3000;

const fn fourcc(s: &[u8; 4]) -> i64 {
    (s[0] as i64) | (s[1] as i64) << 8 | (s[2] as i64) << 16 | (s[3] as i64) << 24
}

/// What the save-body-way kind chose: a write.
struct Way(bool);

/// The formats a load meets: (major, minor), the loader's own (save.h) and a corrupt save's minor
/// below 0, which it accepts (it refuses only 1).
const FORMATS: [(i64, i64); 9] =
    [(0x18, 0x0A), (0x18, 9), (0x16, 8), (0x14, 4), (0x12, 3), (0x11, 2), (0x10, 0), (0x0E, 0), (0x18, -5)];

/// The lists the body writes and reads, by their globals, and the game's count of each (a load's),
/// in the order the body takes them.
const LISTS: [(&str, i64); 7] = [
    ("unit_list", GAME_UNITS), ("city_list", GAME_CITIES), ("colony_list", GAME_COLONIES),
    ("airbase_list", GAME_AIRBASES), ("victory_location_list", GAME_AIRBASES + 4),
    ("radar_tower_list", GAME_AIRBASES + 8), ("outpost_list", GAME_AIRBASES + 0xC),
];
const FOURCCS: [&[u8; 4]; 7] = [b"UNIT", b"CITY", b"CLNY", b"AIBS", b"VLOC", b"RADT", b"OUTP"];
/// The counts of each list's records a load reads, within what real games' have (ranges.bin's
/// GAME counts).
const COUNTS: [&[i64]; 7] = [&[0, 1, 2, 3, 5], &[0, 1, 2, 4], &[0, 1], &[0, 1, 2, 3], &[0, 1, 2], &[0, 1, 2], &[0, 1, 2]];

fn place(cx: &mut Cx, n: i64) -> R<i64> {
    cx.lay.place(cx.rng, n, 0)
}

fn words(cx: &mut Cx, vals: &[i64]) -> R<i64> {
    let a = place(cx, 4 * vals.len().max(1) as i64)?;
    for (k, v) in vals.iter().enumerate() {
        cx.st.write32(a + 4 * k as i64, *v);
    }
    Ok(a)
}

/// A vtable of guests at slots (offsets), the other slots' words the driver's fill.
fn vtable(cx: &mut Cx, slots: &[(i64, &str)], n: i64) -> R<i64> {
    let a = place(cx, 4 * n)?;
    for (at, name) in slots {
        cx.st.write32(a + at, cx.guests[*name].entry());
    }
    Ok(a)
}

/// The players: each its index as its id and an era, the four the game has.
fn players(cx: &mut Cx) -> Sparse {
    let mut data = Sparse::new((PLAYERS * PLAYER_SIZE) as usize);
    for i in 0..PLAYERS {
        data.put_u32((i * PLAYER_SIZE + PLAYER_ID) as usize, i);
        data.put_u32((i * PLAYER_SIZE + PLAYER_ERA) as usize, cx.rng.randrange_to(4));
    }
    data
}

/// The animator as a game leaves it (save-animator), at its global.
fn animator(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["animator"];
    let units = match edge {
        Some(e) => [0, 1, 4][e],
        None => cx.rng.randrange_to(5),
    };
    for k in 0..units {
        let u = place(cx, TIMER_UNIT_SIZE)?;
        cx.st.write32(at + ANIMATOR_TIMERS + 4 * k, u);
    }
    cx.st.write32(at + ANIMATOR_TIMER_COUNT, units);
    // A vector: none (null), empty, or a few, with room for more now and then.
    for (vector, pointers) in [(ANIMATOR_WAITING, true), (ANIMATOR_ANIMATIONS, false)] {
        let (first, last, end) = match cx.rng.randrange_to(3) {
            0 => (0, 0, 0),
            _ => {
                let n = cx.rng.randrange_to(4);
                let room = n + cx.rng.randrange_to(3);
                let mut items = Vec::new();
                for _ in 0..n {
                    // The animations' are only held, never read.
                    items.push(if pointers { place(cx, WAITING_UNIT_SIZE)? } else { place(cx, 4)? });
                }
                let first = place(cx, 4 * room.max(1))?;
                for (k, v) in items.iter().enumerate() {
                    cx.st.write32(first + 4 * k as i64, *v);
                }
                (first, first + 4 * n, first + 4 * room)
            }
        };
        cx.st.write32(at + vector + 4, first);
        cx.st.write32(at + vector + 8, last);
        cx.st.write32(at + vector + 0xC, end);
    }
    Ok(at)
}

/// The tutorial (save-tutorial), at its global: off with none of its texts, or on with all four;
/// its DataIO the game's, of its TUTR record.
fn tutorial(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["tutorial"];
    let on = match edge {
        Some(e) => e as i64,
        None => cx.rng.randrange_to(2),
    };
    cx.st.write(at + 0x1C, &[on as u8]);
    for k in 0..4 {
        let text = if on == 1 { place(cx, 0x40)? } else { 0 };
        cx.st.write32(at + TUTORIAL_TEXTS + 4 * k, text);
    }
    dataio(cx, at, fourcc(b"TUTR"), TUTR_SIZE);
    Ok(at)
}

/// A DataIO whose block is the object's fields from 0x1c on, `size` bytes of them.
fn dataio(cx: &mut Cx, at: i64, tag: i64, size: i64) {
    cx.st.write32(at + IO_FOURCC, tag);
    cx.st.write32(at + IO_SIZE, size);
    cx.st.write32(at + IO_BLOCK_BEGIN, at + 0x1C);
    cx.st.write32(at + IO_BLOCK_END, at + 0x1C + size - 4);
}

/// The ids a list's records give, by slot as the writer writes them, with gaps; now and then past
/// the list's capacity (100), which makes it grow; and in a corrupt save (`corrupt`) one repeated
/// and their order shuffled.
fn ids(cx: &mut Cx, n: i64, corrupt: bool) -> Vec<i64> {
    let mut out: Vec<i64> = Vec::new();
    let mut id = if cx.rng.random() < 0.2 { cx.rng.randrange(START_CAPACITY - 4, START_CAPACITY + 30) } else { -1 };
    while (out.len() as i64) < n {
        id += cx.rng.randrange(1, 4);
        out.push(id);
    }
    if corrupt && !out.is_empty() {
        let k = cx.rng.randrange_to(out.len() as i64) as usize;
        let j = cx.rng.randrange_to(out.len() as i64) as usize;
        out[k] = out[j];
        for i in (1..out.len()).rev() {
            let j = cx.rng.randrange_to(i as i64 + 1) as usize;
            out.swap(i, j);
        }
    }
    out
}

/// A list by id (its global) as the game leaves it: the reset's 100 slots, with objects in some,
/// each the list's (its id its slot), of the vtable `obj_vtable` and the list item's `item_vtable`,
/// the free slots below its last on its free list. A game has its players' units: the unit list's
/// last is 8 and up (save_size's states). The start-up gives the units', cities', colonies',
/// airbases' and radar towers' lists their slots (0x004c8da0); the victory locations' and the
/// outposts' have none until a game makes one (their static constructors, 0x00537b30 and the one
/// before it), as at a load from the main menu.
fn list(cx: &mut Cx, name: &str, obj_vtable: i64, item_vtable: i64) -> R<()> {
    let at = cx.places[name];
    if matches!(name, "victory_location_list" | "outpost_list") && cx.rng.random() < 0.3 {
        for (o, v) in [(LIST_SLOTS, 0), (LIST_FREE_HEAD, M32), (LIST_FREE_COUNT, 0), (LIST_LAST, M32), (LIST_CAPACITY, 0)] {
            cx.st.write32(at + o, v);
        }
        return Ok(());
    }
    let used = if name == "unit_list" { cx.rng.randrange(9, 14) } else { cx.rng.randrange_to(6) };
    let owner = objects::ID_LIST_OWNERS.iter().find(|(n, _)| *n == name).map(|(_, o)| *o);
    let mut words_ = vec![0i64; 2 * START_CAPACITY as usize];
    for s in 0..START_CAPACITY as usize {
        words_[2 * s] = M32;
    }
    let mut last = -1;
    let mut free: Vec<i64> = Vec::new();
    for s in 0..used {
        if s + 1 < used && cx.rng.random() < 0.25 {
            free.push(s);
            continue;
        }
        let obj = place(cx, OBJECT_SIZE)?;
        cx.st.write32(obj, obj_vtable);
        cx.st.write32(obj + ITEM_BASE, item_vtable);
        cx.st.write32(obj + ITEM_BASE + 4, s);
        if let Some((at, n)) = owner {
            cx.st.write_le(obj + at, cx.rng.randrange_to(PLAYERS), n as usize);
        }
        words_[2 * s as usize + 1] = obj + ITEM_BASE;
        last = s;
    }
    free.retain(|s| *s < last);
    // The free list from its head, each slot the next's.
    let mut head = M32;
    for s in &free {
        words_[2 * *s as usize] = head;
        head = *s;
    }
    let slots_at = words(cx, &words_)?;
    for (o, v) in [(LIST_SLOTS, slots_at), (LIST_FREE_HEAD, if free.is_empty() { M32 } else { head }),
                   (LIST_FREE_COUNT, free.len() as i64), (LIST_LAST, last & M32), (LIST_CAPACITY, START_CAPACITY)] {
        cx.st.write32(at + o, v);
    }
    Ok(())
}

/// The units on each tile (unit.h's TileUnits), as the reset leaves them: 100 slots, some of a unit.
fn tile_units(cx: &mut Cx) -> R<()> {
    let at = cx.places["tile_units"];
    let mut slots = Vec::with_capacity(2 * START_CAPACITY as usize);
    let used = cx.rng.randrange_to(8);
    for s in 0..START_CAPACITY {
        if s < used {
            let next = if s + 1 < used && cx.rng.random() < 0.5 { s + 1 } else { M32 };
            slots.extend([next, cx.rng.randrange_to(0x20)]);
        } else {
            slots.extend([M32, 0]);
        }
    }
    let slots_at = words(cx, &slots)?;
    for (o, v) in [(LIST_SLOTS, slots_at), (LIST_FREE_HEAD, M32), (LIST_FREE_COUNT, 0), (LIST_LAST, (used - 1) & M32),
                   (LIST_CAPACITY, START_CAPACITY), (0x18, M32)] {
        cx.st.write32(at + o, v);
    }
    Ok(())
}

/// A load's records in turn: (FOURCC, payload, read by DataIO's read), or bytes of no record
/// (FOURCC 0).
#[derive(Default)]
struct Records {
    items: Vec<(i64, Vec<u8>, bool)>,
}

/// The records a load can find cut short, by FOURCC: every one the body reads.
const CUTS: [&[u8; 4]; 19] = [
    b"BIC ", b"GAME", b"CNSL", b"WRLD", b"LEAD", b"UNIT", b"CITY", b"CLNY", b"PALV", b"HIST", b"TUTR", b"FAXX", b"RPLY",
    b"NETQ", b"PEER", b"AIBS", b"VLOC", b"RADT", b"OUTP",
];

impl Records {
    fn record(&mut self, tag: &[u8; 4], payload: Vec<u8>) {
        self.items.push((fourcc(tag), payload, false));
    }
    fn dataio(&mut self, tag: &[u8; 4], payload: Vec<u8>) {
        self.items.push((fourcc(tag), payload, true));
    }
    /// The bytes, with one of the records of `cut` cut short where it has some: its size -8, or for
    /// one that DataIO's read reads another FOURCC (a record out of step).
    fn bytes(&self, cx: &mut Cx, cut: Option<&[u8; 4]>) -> Vec<u8> {
        let of: Vec<usize> = match cut {
            Some(tag) => (0..self.items.len()).filter(|k| self.items[*k].0 == fourcc(tag)).collect(),
            None => Vec::new(),
        };
        let cut = if of.is_empty() { None } else { Some(cx.rng.choice(&of)) };
        let mut out = Vec::new();
        for (k, (tag, payload, dataio)) in self.items.iter().enumerate() {
            if *tag == 0 {
                out.extend(payload);
                continue;
            }
            let here = cut == Some(k);
            out.extend(d(if here && *dataio { tag ^ 0x20 } else { *tag }));
            if here && !*dataio {
                out.extend(d(-8));
                continue;
            }
            out.extend(d(payload.len() as i64));
            out.extend(payload);
        }
        out
    }
}

/// The body's world and its buffer (save-body).
fn body(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let write = cx.ctx.get::<Way>().is_some_and(|w| w.0);
    // The objects' code and the reader's allocate unchecked: the game would crash where an
    // allocation failed.
    cx.ctx.allocations_hold = true;
    let (major, minor) = if write {
        (0x18, 0x0A)
    } else {
        let k = match edge {
            // The edges' cuts (CUTS) meet the formats whose records they cut: the early world's
            // (edge 4) a minor of 9 and up.
            Some(e) => (2 * e) % (FORMATS.len() - 1),
            None => {
                let weights = [6.0, 2.0, 1.0, 2.0, 1.0, 1.0, 1.0, 1.0, 0.5];
                cx.rng.choices_weighted(&(0..FORMATS.len()).collect::<Vec<_>>(), &weights, 1)[0]
            }
        };
        FORMATS[k]
    };
    cx.st.write32(cx.places["save_major"], major);
    cx.st.write32(cx.places["save_minor"], minor & M32);
    if minor < 0 {
        cx.st.mark_reached(Where::Name("g:save_minor".to_owned()),
            "a corrupt save's minor below 0, which the loader takes (it refuses only 1, load_game 0x005920e0)", 4);
    }
    // The static objects' vtable: their records' write and read; and the network queue's.
    let statics = vtable(cx, &[(8, "save_record_write"), (0xC, "save_record_skip")], 5)?;
    let queue = vtable(cx, &[(4, "save_record_serialize")], 5)?;
    for name in ["scenario", "game", "cnsl", "faxx", "replay", "mp_object"] {
        cx.st.write32(cx.places[name], statics);
    }
    // The map's world's DataIO, past the map's bytes that map-world sets.
    cx.st.write32(cx.places["map"] + MAP_WORLD, statics);
    cx.st.write32(cx.places["mp_object"] + MP_QUEUE, queue);
    if !write {
        let mp = cx.rng.choice(&[0, 3, 5, 0x40]);
        cx.st.write32(cx.places["mp_object"] + 0x20, mp);
    }
    // The players: each its id and era, its unit count (below 0 now and then in a load: a corrupt save's,
    // which the body sets right).
    let p0 = cx.places["players"];
    let corrupt_counts = !write && cx.rng.random() < 0.15;
    // What the body's fix of the players' counts adds to the game's: the units whose records the
    // save holds beyond the game's count.
    let mut fixed = 0;
    for i in 0..PLAYERS {
        let p = p0 + i * PLAYER_SIZE;
        cx.st.write32(p, statics);
        cx.st.write32(p + PLAYER_ID, i);
        cx.st.write32(p + PLAYER_ERA, cx.rng.randrange_to(4));
        let n = if corrupt_counts && cx.rng.random() < 0.2 { -cx.rng.randrange(1, 6) } else { cx.rng.randrange_to(40) };
        cx.st.write32(p + PLAYER_UNIT_COUNT, n & M32);
        if n < 0 {
            fixed -= n;
            cx.st.mark_reached(Where::Address(p + PLAYER_UNIT_COUNT),
                "a corrupt save's player's unit count below 0, which the body moves to the game's (0x005901fb)", 4);
        }
    }
    let game = cx.places["game"];
    let flags = if cx.rng.random() < 0.5 { KEEP_RANDOM_STATE } else { 0 };
    cx.st.write32(game + GAME_FLAGS, flags | cx.rng.choice(&[0, 0x8000, 0x26000]));
    cx.st.write32(game + GAME_PLAYER_BITS, cx.rng.choice(&[0x3, 0xF, 0x1F, 0xFF, 0x80000003]));
    cx.st.write(cx.places["main_screen"] + MAIN_SCREEN_CITY_FONT, &d(cx.rng.choice(&[0, 0x30])));
    // The palaces, by DataIO's own methods.
    let palaces = cx.places["palaces"];
    for i in 0..PLAYERS {
        dataio(cx, palaces + i * PALACE_SIZE, fourcc(b"PALV"), PALV_SIZE);
    }
    tile_units(cx)?;
    animator(cx, None)?;
    tutorial(cx, None)?;
    // The lists: a write's objects; a load's of the game it replaces (or none, from the main menu).
    let objects = vtable(cx, &[(0, "thiscall1"), (8, "save_record_write")], 5)?;
    let items = vtable(cx, &[(0, "thiscall1")], 1)?;
    for (name, _) in LISTS {
        list(cx, name, objects, items)?;
    }
    if write {
        return place(cx, WRITE_ROOM);
    }
    // A load's records, one of which is cut short where the edge asks it (all but the first edge,
    // a kind of record each), or now and then.
    let corrupt = cx.rng.random() < 0.25;
    let mut counts: Vec<i64> = COUNTS.iter().map(|c| cx.rng.choice(c)).collect();
    for ((_, at), n) in LISTS.iter().zip(&counts) {
        cx.st.write32(game + at, *n);
    }
    // A corrupt save's players' counts below 0 are the units the game's count lacks (the fix's
    // message, "Fixing corrupt saved game"): the save holds their records too.
    counts[0] += fixed;
    let world = cx.ctx.world_map.clone();
    let cut = match edge {
        Some(0) => None,
        Some(e) => Some(CUTS[(e - 1) % CUTS.len()]),
        None if cx.rng.random() < 0.5 => Some(cx.rng.choice(&CUTS)),
        None => None,
    };
    let mut r = Records::default();
    let small = |cx: &mut Cx| {
        let n = cx.rng.randrange_to(0x20) as usize;
        cx.rng.randbytes(n)
    };
    for tag in [b"BIC ", b"GAME", b"CNSL"] {
        let p = small(cx);
        r.record(tag, p);
    }
    let early = minor >= 9;
    if early {
        let p = small(cx);
        r.record(b"WRLD", p);
    }
    for _ in 0..PLAYERS {
        let p = small(cx);
        r.record(b"LEAD", p);
    }
    if !early {
        let p = small(cx);
        r.record(b"WRLD", p);
    }
    let lists = |cx: &mut Cx, r: &mut Records, from: usize, to: usize| {
        for k in from..to {
            for id in ids(cx, counts[k], corrupt) {
                if k == 0 {
                    let mut u = vec![0u8; UNIT_FIELDS];
                    u.copy_from_slice(&cx.rng.randbytes(UNIT_FIELDS));
                    u[..4].copy_from_slice(&d(id));
                    // On the map: a tile of its rows, x + y even.
                    let (w, h) = world.as_ref().map_or((20, 20), |m| (m.width, m.height));
                    let y = cx.rng.randrange_to(h.max(1));
                    let x = 2 * cx.rng.randrange_to((w / 2).max(1)) + (y & 1);
                    u[UNIT_X..UNIT_X + 4].copy_from_slice(&d(x));
                    u[UNIT_X + 4..UNIT_X + 8].copy_from_slice(&d(y));
                    u[UNIT_OWNER..UNIT_OWNER + 4].copy_from_slice(&d(cx.rng.randrange_to(PLAYERS)));
                    u[UNIT_SELECTED] = (cx.rng.random() < 0.2) as u8;
                    u[UNIT_STATE..UNIT_STATE + 4].copy_from_slice(&d(cx.rng.choice(&[0, 1, 0xA, 0xB, 0x10, 0x1A])));
                    r.record(FOURCCS[k], u);
                } else {
                    let mut p = d(id).to_vec();
                    let n = cx.rng.randrange_to(0x10) as usize;
                    p.extend(cx.rng.randbytes(n));
                    r.record(FOURCCS[k], p);
                }
            }
        }
    };
    lists(cx, &mut r, 0, 3);
    let scenario = cx.rng.randbytes(SCENARIO_BYTES + if minor < 4 { 8 } else { 0 });
    r.items.push((0, scenario, false));
    for _ in 0..PLAYERS {
        let p = cx.rng.randbytes(PALV_SIZE as usize);
        r.dataio(b"PALV", p);
    }
    let p = small(cx);
    r.record(b"HIST", p);
    let mut t = cx.rng.randbytes(TUTR_SIZE as usize);
    t[0] = cx.rng.randrange_to(2) as u8;
    r.dataio(b"TUTR", t);
    for tag in [b"FAXX", b"RPLY"] {
        let p = small(cx);
        r.record(tag, p);
    }
    if minor >= 1 {
        for tag in [b"NETQ", b"PEER"] {
            let p = small(cx);
            r.record(tag, p);
        }
    }
    lists(cx, &mut r, 3, 7);
    let bytes = r.bytes(cx, cut);
    let a = place(cx, bytes.len() as i64)?;
    cx.st.write(a, &bytes);
    Ok(a)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let v = match k.base {
        "save-body-way" => {
            let write = match edge {
                Some(e) => e == 1,
                None => cx.rng.random() < 0.4,
            };
            cx.ctx.set(Way(write));
            write as i64
        }
        "save-animator" => animator(cx, edge)?,
        "save-tutorial" => tutorial(cx, edge)?,
        "save-players" => return Ok(Val::Bytes(players(cx))),
        _ => body(cx, edge)?,
    };
    Ok(Val::Int(v))
}

pub fn module() -> Module {
    Module {
        name: "save_body",
        slot: Some("saves"),
        kinds: vec![
            KindDecl::new("save-body-way", 2),
            KindDecl::new("save-animator", 3),
            KindDecl::new("save-tutorial", 2),
            KindDecl::new("save-players", 1),
            KindDecl::new("save-body", 24).wide().guests(&[
                ("save_record_write", None), ("save_record_skip", None), ("save_record_serialize", None), ("thiscall1", None),
            ]),
        ],
        // Made in the saves module's order (saves.rs), whose slot it shares.
        looping: None,
        value: Some(value),
        ..Module::default()
    }
}
