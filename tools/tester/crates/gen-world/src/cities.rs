//! The overrides suite's cities (the city and city-records kinds): a city
//! (world::CITY) whose parts and citizens have the same vtable of callbacks for their
//! record methods, and the records its read reads, which the callbacks of the parts
//! step over by their size and copy into the parts' blocks (the population's size,
//! which the citizens are read by, and the improvements' bits, which the read copies),
//! and the citizens' read takes the index from.
//!
//! The read's course depends on the saved game's format and the record's version,
//! which the records are made for: their generator writes the format's globals, the
//! scenario's building count (the timers' before version 2) and the capacity the
//! citizens' list starts with, as the game has them. The edge cases go through the
//! versions and formats, the orders the citizens come in (each new, reversed, into
//! occupied slots, beyond the list's capacity, with free slots between), and a
//! failure at each record.

use crate::cx::Places;
use crate::world::{CITY, CITY_CITIZEN_INDEX, CITY_CITIZEN_RECORD, CITY_FOURCC, CITY_HEAD_BLOCKS, DATAIO, Field, ID_LIST, put_le};
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{M32, Placed, Sparse, State, Where};

/// A citizens' list slot of the edge cities: an empty one, a citizen, or an item
/// whose object is at 0.
pub const SLOT_EMPTY: u8 = 0;
pub const SLOT_CITIZEN: u8 = 1;
pub const SLOT_BASE: u8 = 2;

/// The lists of the edge cities: the slots of their citizens' list (None for none),
/// its last slot, the timers (None for no storage) and the city's size.
pub const CITY_EDGES: [(Option<&[u8]>, i64, Option<i64>, i64); 6] = [
    (Some(&[1, 1, 1, 0, 0, 0, 0, 0]), 2, Some(83), 3),
    (None, -1, None, 0),
    (Some(&[0, 0, 0, 0]), -1, Some(0), 1),
    (Some(&[1, 0, SLOT_BASE, 1]), 3, Some(1), 5),
    (Some(&[1; 8]), 7, Some(2), 9),
    (Some(&[1, 1]), 1, Some(5), -1),
];

/// The citizens' orders of the records (their indices).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Order {
    Each,
    Reversed,
    Occupied,
    Far,
    Free,
}
pub const ORDERS: [Order; 5] = [Order::Each, Order::Reversed, Order::Occupied, Order::Far, Order::Free];

/// The record that fails: a FOURCC of the city's blocks, or a part's or citizen's
/// callback returning 0.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Failure {
    Block(i64),
    Version,
    Count,
    Timer,
    Extra,
    Population,
    Citizen,
    Buildings,
    Improvements,
    Founded,
    Ctpg,
}
pub const FAILURES: [Failure; 15] = [
    Failure::Block(0), Failure::Block(1), Failure::Block(2), Failure::Block(3), Failure::Block(4), Failure::Version,
    Failure::Count, Failure::Timer, Failure::Extra, Failure::Population, Failure::Citizen, Failure::Buildings,
    Failure::Improvements, Failure::Founded, Failure::Ctpg,
];

/// An edge record: the saved game's major and minor, the record's version, the order,
/// the record that fails and the scenario's building count, which the timers are
/// resized to before version 2 (fewer than a city's, and more).
pub type RecordEdge = (i64, i64, i64, Order, Option<Failure>, i64);
const fn each(v: i64, buildings: i64) -> RecordEdge {
    (0x18, 0x0A, v, Order::Each, None, buildings)
}
const fn order(o: Order) -> RecordEdge {
    (0x18, 0x0A, 4, o, None, 83)
}
const fn fails(f: Failure) -> RecordEdge {
    (0x18, 0x0A, 4, Order::Each, Some(f), 83)
}
pub const CITY_RECORD_EDGES: [RecordEdge; 31] = [
    each(4, 83), each(3, 83), each(2, 83), each(1, 83), each(0, 83), each(5, 83), each(-1, 83),
    each(1, 0), each(0, 1),
    (0x13, 0x0A, 4, Order::Each, None, 83), (0x18, 3, 4, Order::Each, None, 83), (0x0E, 0, 0, Order::Each, None, 100),
    order(Order::Reversed), order(Order::Occupied), order(Order::Far), order(Order::Free),
    fails(FAILURES[0]), fails(FAILURES[1]), fails(FAILURES[2]), fails(FAILURES[3]), fails(FAILURES[4]),
    fails(FAILURES[5]), fails(FAILURES[6]), fails(FAILURES[7]), fails(FAILURES[8]), fails(FAILURES[9]),
    fails(FAILURES[10]), fails(FAILURES[11]), fails(FAILURES[12]), fails(FAILURES[13]), fails(FAILURES[14]),
];
/// The bytes the records are given at least: room for what the write writes.
pub const RECORDS_ROOM: i64 = 0x1000;

// The parts' records, as their callbacks step over them: their bytes.
const POPULATION_SIZE: i64 = 8;
const BUILDINGS_SIZE: i64 = 4 + 12 * 3;
const IMPROVEMENTS_SIZE: i64 = 0x28;
const FOUNDED_SIZE: i64 = 0x54;
const CTPG_SIZE: i64 = 0x1C;

/// The parts, with their blocks as the constructor sets them up, which the read
/// callback copies a record into: the first field's offset in the part and the bytes.
const PARTS: [(Field, i64, i64); 5] = [
    (CITY.f("population"), 0x1C, 8),
    (CITY.f("buildings"), 0x20, 4),
    (CITY.f("improvements"), 0x1C, 0x28),
    (CITY.f("founded"), 0x1C, 0x54),
    (CITY.f("ctpg"), 0x20, 0x10),
];

/// A city placed in the data region, its parts' and citizens' vtable `vtable`, and
/// for each of `record_edges` (CITY_RECORD_EDGES, or random) its records, with the
/// globals they are read with.
pub fn city_object(
    rng: &mut Random,
    lay: &mut Layout,
    st: &mut State,
    vtable: i64,
    edge: Option<usize>,
    record_edges: &[Option<usize>],
    places: &Places,
) -> Result<(i64, Vec<i64>), GenError> {
    const IO_SIZE: i64 = DATAIO.offset("size", 0) / 4;
    const IO_BEGIN: i64 = DATAIO.offset("block_begin", 0) / 4;
    const IO_END: i64 = DATAIO.offset("block_end", 0) / 4;
    let mut data = Sparse::new(CITY.size as usize);
    let obj = lay.place(rng, CITY.size, 0)?;
    // Its DataIO's FOURCC, which its constructor sets.
    const { CITY.f("io") }.set_at(&mut data, CITY_FOURCC, const { DATAIO.offset("fourcc", 0) / 4 });
    for (part, first, n) in PARTS {
        part.set(&mut data, vtable);
        part.set_at(&mut data, n, IO_SIZE);
        part.set_at(&mut data, obj + part.off + first, IO_BEGIN);
        part.set_at(&mut data, obj + part.off + first + n - 4, IO_END);
    }
    // The founding date as a city's has it (game.h's Date): its text empty, as the
    // set-up leaves it, a time unit, the month, the week and the year.
    let at = const { CITY.offset("founded", 0) } as usize;
    data.put(at + 0x1C, &[0; 0x40]);
    let date = [rng.randrange_to(3), rng.randrange_to(12), rng.randrange_to(52), rng.randrange(-4000, 2051), 0];
    data.pack_into("<iiiii", at + 0x5C, &date);
    let made_slots: Option<Vec<u8>>;
    let (slots, last, timers, size): (Option<&[u8]>, i64, Option<i64>, i64) = match edge {
        Some(e) => CITY_EDGES[e],
        None => {
            let n = rng.randrange_to(13);
            made_slots = if rng.random() < 0.15 {
                None
            } else {
                Some((0..n).map(|_| rng.choice(&[SLOT_CITIZEN, SLOT_CITIZEN, SLOT_EMPTY, SLOT_BASE])).collect())
            };
            let last = match &made_slots {
                Some(s) => rng.randrange(-1, s.len() as i64),
                None => rng.choice(&[-1, 2]),
            };
            let timers = if rng.random() < 0.15 {
                None
            } else {
                let any = rng.randrange_to(100);
                Some(rng.choice(&[0, 1, 83, any]))
            };
            let any = rng.randrange_to(10);
            (made_slots.as_deref(), last, timers, rng.choice(&[-1, 0, 1, 2, any]))
        }
    };
    let capacity = match slots {
        Some(s) => s.len() as i64,
        None => rng.randrange_to(9),
    };
    let mut slots_at = 0;
    if let Some(slots) = slots {
        let mut table = Vec::with_capacity(8 * slots.len());
        for item in slots {
            let mut citizen = 0;
            if *item == SLOT_CITIZEN {
                citizen = lay.place(rng, 0x20, 0)?;
                st.write32(citizen, vtable);
            }
            let id = if rng.random() < 0.7 { -1 } else { rng.randrange(-1, 8) };
            let object = match *item {
                SLOT_CITIZEN => citizen + 0x1C,
                SLOT_BASE => 0x1C,
                _ => 0,
            };
            table.extend_from_slice(&(id as u32).to_le_bytes());
            table.extend_from_slice(&(object as u32).to_le_bytes());
        }
        slots_at = lay.place(rng, (table.len() as i64).max(4), 0)?;
        if !table.is_empty() {
            st.write(slots_at, &table);
        }
    }
    let base = const { CITY.offset("citizens", 0) };
    let list = [
        (const { ID_LIST.offset("slots", 0) }, slots_at),
        (const { ID_LIST.offset("free_head", 0) }, -1),
        (const { ID_LIST.offset("free_count", 0) }, 0),
        (const { ID_LIST.offset("last", 0) }, last),
        (const { ID_LIST.offset("capacity", 0) }, capacity),
    ];
    for (off, v) in list {
        data.put_u32((base + off) as usize, v & M32);
    }
    match timers {
        // No storage: a vector's three pointers are null together.
        None => {
            const { CITY.f("timers") }.set(&mut data, 0);
            const { CITY.f("timers_last") }.set(&mut data, 0);
            const { CITY.f("timers_end") }.set(&mut data, 0);
        }
        Some(timers) => {
            let first = lay.place(rng, 4 * timers + 0x10, 0)?;
            const { CITY.f("timers") }.set(&mut data, first);
            const { CITY.f("timers_last") }.set(&mut data, first + 4 * timers);
            const { CITY.f("timers_end") }.set(&mut data, first + 4 * timers + 4 * rng.randrange_to(4));
        }
    }
    // The size before the read, which the read's POPD replaces.
    let population = if rng.random() < 0.2 {
        size
    } else {
        let any = rng.randrange_to(10);
        rng.choice(&[-1, 0, 1, size + 1, any])
    };
    const { CITY.f("population_size") }.set(&mut data, population);
    // None (-1), 0 as the founding and the capture set, or an id of the map's
    // animations.
    let any = rng.randrange_to(1 << 20);
    const { CITY.f("animation_id") }.set(&mut data, rng.choice(&[-1, 0, 0, 1, 2, any]));
    // Its animation (at 0x3bc) as the constructor leaves it, which a read's set-up of the animation reads
    // (city_animation_setup): no info (0xe4) and its byte at 0x111 clear (animation_construct, 0x004022c7,
    // 0x0040232c).
    const ANIMATION: usize = 0x3BC;
    data.put_u32(ANIMATION + 0xE4, 0);
    data.put(ANIMATION + 0x111, &[0]);
    st.write_sparse(obj, &data);
    if timers.is_none() {
        st.mark_reached(
            Where::Address(obj + const { CITY.offset("timers", 0) }),
            Placed("city-timers-empty"),
            4,
        );
    }
    let mut records = Vec::with_capacity(record_edges.len());
    let mut out = Vec::new();
    for e in record_edges {
        out.clear();
        city_records(rng, *e, size, timers.unwrap_or(0), places, st, &mut out);
        // With room after them for what the write writes.
        let align = rng.randrange_to(4);
        let at = lay.place(rng, (out.len() as i64 + 0x10).max(RECORDS_ROOM), align)?;
        records.push(at);
        st.write(at, &out);
    }
    Ok((obj, records))
}

/// `record`: a header and a body of `body`, or of random bytes for None.
#[inline]
fn record(rng: &mut Random, out: &mut Vec<u8>, fourcc: i64, n: i64, body: Option<&[u8]>) {
    out.extend_from_slice(&(fourcc as u32).to_le_bytes());
    out.extend_from_slice(&(n as u32).to_le_bytes());
    match body {
        Some(b) => out.extend_from_slice(b),
        None => rng.randbytes_into(n.max(0) as usize, out),
    }
}

/// `part`: a callback steps over a record by its size, and fails on -8. `body` has
/// been drawn by the caller, as an argument is.
#[inline]
fn part(rng: &mut Random, out: &mut Vec<u8>, failed: bool, n: i64, body: Option<&[u8]>) {
    let fourcc = rng.getrandbits(32);
    if failed {
        record(rng, out, fourcc, -8, Some(b""));
    } else {
        record(rng, out, fourcc, n, body);
    }
}

/// The records the read of a city of `size` citizens and `timers` timers reads, for
/// one of CITY_RECORD_EDGES or at random, appended to `out`; writes the globals the
/// read is made for.
pub fn city_records(rng: &mut Random, edge: Option<usize>, size: i64, timers: i64, places: &Places, st: &mut State, out: &mut Vec<u8>) {
    let (major, minor, version, order, fail, buildings, count, capacity);
    match edge {
        Some(e) => {
            (major, minor, version, order, fail, buildings) = CITY_RECORD_EDGES[e];
            (count, capacity) = (timers, 8);
        }
        None => {
            major = if rng.random() < 0.7 { 0x18 } else { rng.choice(&[0x0E, 0x13, 0x14, 0x17]) };
            minor = if rng.random() < 0.7 { 0x0A } else { rng.randrange_to(0x0B) };
            version = if rng.random() < 0.6 { 4 } else { rng.choice(&[0, 1, 2, 3, 5, -1]) };
            order = rng.choice(&ORDERS);
            fail = if rng.random() < 0.2 { Some(rng.choice(&FAILURES)) } else { None };
            // As many timers as the city's vector holds, which the save wrote (the
            // read writes its count's into the vector as it is).
            count = timers;
            capacity = if rng.random() < 0.7 { 8 } else { rng.randrange(1, 11) };
            let any = rng.randrange_to(100);
            buildings = rng.choice(&[0, 1, 83, any]);
        }
    }
    st.write32(places["save_major"], major);
    st.write32(places["save_minor"], minor);
    st.write32(places["citizen_list_capacity"], capacity);
    st.write32(places["scenario_building_count"], buildings);
    for (k, n) in CITY_HEAD_BLOCKS.into_iter().enumerate() {
        let mut n = n;
        if edge.is_none() && rng.random() < 0.05 {
            n += rng.choice(&[-1, 1, 4]);
        }
        let fourcc = CITY_FOURCC ^ i64::from(fail == Some(Failure::Block(k as i64)));
        record(rng, out, fourcc, n, None);
    }
    let mut body = [0u8; 8];
    crate::world::fill_random(rng, &mut body[..4]);
    put_le(&mut body, 4, size, 4);
    part(rng, out, fail == Some(Failure::Population), POPULATION_SIZE, Some(&body));
    let index = |i: i64| match order {
        Order::Each => i,
        Order::Reversed => size - 1 - i,
        Order::Occupied => i.div_euclid(2),
        Order::Far => 3 * i + 7,
        Order::Free => [5, 2, 9, 0, 3, 12, 1, 7, 4][i.rem_euclid(9) as usize],
    };
    let mut citizen = [0u8; CITY_CITIZEN_RECORD as usize];
    for i in 0..size.max(0) {
        crate::world::fill_random(rng, &mut citizen);
        put_le(&mut citizen, CITY_CITIZEN_INDEX, index(i), 4);
        let fails = fail == Some(Failure::Citizen) && i == size - 1;
        let fourcc = rng.getrandbits(32);
        if fails {
            record(rng, out, fourcc, -8, Some(b""));
        } else {
            record(rng, out, fourcc, CITY_CITIZEN_RECORD, Some(&citizen));
        }
    }
    part(rng, out, fail == Some(Failure::Buildings), BUILDINGS_SIZE, None);
    part(rng, out, fail == Some(Failure::Improvements), IMPROVEMENTS_SIZE, None);
    if minor >= 4 {
        part(rng, out, fail == Some(Failure::Founded), FOUNDED_SIZE, None);
    }
    let mut saved = 0;
    if major >= 0x14 {
        let mut body = [0u8; 8];
        crate::world::fill_random(rng, &mut body[..4]);
        put_le(&mut body, 4, version, 4);
        let fourcc = CITY_FOURCC ^ i64::from(fail == Some(Failure::Version));
        record(rng, out, fourcc, 8, Some(&body));
        saved = version;
    }
    if saved >= 2 {
        let fourcc = CITY_FOURCC ^ i64::from(fail == Some(Failure::Count));
        record(rng, out, fourcc, 4, Some(&(count as u32).to_le_bytes()));
        for k in 0..count {
            let fourcc = CITY_FOURCC ^ i64::from(fail == Some(Failure::Timer) && k == count - 1);
            record(rng, out, fourcc, 4, None);
        }
    }
    if saved >= 3 {
        part(rng, out, fail == Some(Failure::Ctpg), CTPG_SIZE, None);
    }
    if saved >= 4 {
        let fourcc = CITY_FOURCC ^ i64::from(fail == Some(Failure::Extra));
        record(rng, out, fourcc, 4, None);
    }
}
