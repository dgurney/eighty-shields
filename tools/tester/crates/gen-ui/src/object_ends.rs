//! The ends of the game's objects (civ3/game/object_lifetimes.cpp): end-object, the object a
//! destructor or deleting destructor of the function under test ends, as the game holds one:
//!
//! - a list item (4 bytes, its vtable), a culture or a city's population (DataIO records of 0x2c and
//!   0x24 bytes), a citizen (0x14c bytes, whose item is 0x1c into it: the item's slot 0 takes the
//!   item);
//! - a city's buildings' record (0x20 bytes), its block at 0x1c a block of its own or none;
//! - an IdList (the citizens', the radar towers', the victory locations' and the units' lists, of 0x18
//!   bytes): no slots before its first allocation, or slots of a capacity with ids and objects (none in
//!   some), each object's slot 0 its deleting destructor, a callback here, as the objects' classes are
//!   tested apart; the tiles' units' list (0x1c bytes), its block or none;
//! - a player's table's base (PlayerHash), its buckets or none;
//! - a list of deals' nodes (TripleList), its nodes chained by their next pointers, each node's slot 0 a
//!   callback, as the node's own deleting destructor is tested apart.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

const ID_SLOTS: i64 = 6;

fn block(cx: &mut Cx, size: i64) -> R<i64> {
    let bytes = cx.rng.randbytes(size as usize);
    place_bytes(cx, &bytes)
}

/// A block of zeros: an array whose values are none yet, as a cleared player's are.
fn zeros(cx: &mut Cx, size: i64) -> R<i64> {
    place_bytes(cx, &vec![0u8; size as usize])
}

fn id_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let item = table(cx, &[(0, "thiscall1")])?;
    let none = edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.15);
    let (slots, capacity) = if none {
        (0, 0)
    } else {
        let capacity = cx.rng.randrange(1, ID_SLOTS + 1);
        let mut pairs = Vec::new();
        for i in 0..capacity {
            if cx.rng.random() < 0.3 {
                pairs.extend([M32, 0]);
            } else {
                let object = place_bytes(cx, &d(item))?;
                pairs.extend([i, object]);
            }
        }
        (place_bytes(cx, &words(&pairs))?, capacity)
    };
    let last = if capacity == 0 { M32 } else { capacity - 1 };
    let vtable = cx.rng.getrandbits(32);
    place_bytes(cx, &words(&[vtable, slots, last, capacity, M32, capacity]))
}

/// A DataIO's header (dataio.h) at `at`: its vtable, its record's fourcc, and its block from `begin` to
/// `end`, as DataIO's set_block (0x004fcad0) leaves it, of `end` + 4 - `begin` bytes.
fn data_io(cx: &mut Cx, at: i64, vtable: i64, fourcc: &[u8; 4], begin: i64, end: i64) {
    let fourcc = u32::from_le_bytes(*fourcc) as i64;
    let size = if begin == 0 { 0 } else { end + 4 - begin };
    let (begin, end) = if begin == 0 { (0, 0) } else { (at + begin, at + end) };
    cx.st.write(at, &words(&[vtable, 0, fourcc, size, 0, begin, end]));
}

/// A citizen (city.h's Citizen) as a city's list holds one: made by city_add_citizen's constructor
/// (0x004c2184), its block the fields from its status to its owner's turn (0x004c21eb), then given its
/// city, slot, mood, kind and race as city_turn.rs's citizens gives them.
fn citizen(cx: &mut Cx) -> R<i64> {
    let at = zeros(cx, 0x14C)?;
    let vtable = cx.places["citizen_vtable"];
    data_io(cx, at, vtable, b"CTZN", 0x20, 0x148);
    cx.st.write(at + 0x1C, &d(cx.places["citizen_item_vtable"]));
    let status = if cx.rng.random() < 0.8 { 0 } else { 1 };
    let worker_type = if cx.rng.random() < 0.7 { 0 } else { cx.rng.randrange(1, 6) };
    let tile = if status != 0 || worker_type != 0 { 0 } else { cx.rng.randrange(1, 21) };
    cx.st.write(at + 0x20, &[status as u8, tile as u8]);
    let owner_race = if cx.rng.random() < 0.8 { M32 } else { cx.rng.randrange(1, 32) };
    let owner_turn = if owner_race == M32 { M32 } else { cx.rng.randrange(0, 540) };
    let fields = [
        cx.rng.choice(&[0, 1, 1, 2, 2]),
        0,
        cx.rng.choice(&[0, 0, 3, 40]),
        cx.rng.randrange(0, 280),
        cx.rng.randrange(0, 35),
        worker_type,
        cx.rng.randrange(1, 32),
        owner_race,
        owner_turn,
    ];
    cx.st.write(at + 0x128, &words(&fields));
    Ok(at)
}

/// A city's population (city.h's CityPopulation), its block its two counts as city_base_construct
/// (0x004ac65a) and its reads give it.
fn population(cx: &mut Cx) -> R<i64> {
    let at = zeros(cx, 0x24)?;
    let vtable = cx.places["city_population_vtable"];
    data_io(cx, at, vtable, b"POPD", 0x1C, 0x20);
    let size = cx.rng.randrange(1, 21);
    let specialists = cx.rng.randrange(0, size.min(17) + 1);
    cx.st.write(at + 0x1C, &words(&[specialists, size]));
    Ok(at)
}

/// A player of the players' array with its arrays by record as allocate_arrays makes them, of small
/// counts of the scenario's records (which the kind sets), or none where they are freed, by landmass, and
/// its table's buckets or none.
fn arrays_player(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let counts = [
        ("scenario_building_count", 6),
        ("scenario_unit_type_count", 5),
        ("scenario_spaceship_part_count", 3),
        ("scenario_good_count", 4),
    ];
    let mut n = [0i64; 4];
    for (i, (name, most)) in counts.iter().enumerate() {
        n[i] = if edge == Some(0) { 0 } else { cx.rng.randrange(0, most + 1) };
        cx.st.write(cx.places[*name], &d(n[i]));
    }
    let k = cx.rng.randrange(0, 32);
    let p = cx.places["players"] + 0x20E4 * k;
    // The player's start frees the arrays before it allocates them, and clears them after (player_start.cpp).
    let freed = match cx.ctx.function.as_str() {
        "player_allocate_arrays" | "player_allocate_landmass_arrays" => true,
        "player_clear_arrays" => false,
        _ => edge == Some(1) || (edge.is_none() && cx.rng.random() < 0.2),
    };
    let arrays: [(i64, i64); 11] = [
        (0x15DC, n[0] * 2),
        (0x15E0, n[0] * 2),
        (0x15E4, n[0] * 2),
        (0x15E8, n[0] * 4),
        (0x15EC, n[0]),
        (0x15F0, n[1] * 2),
        (0x15F4, n[1] * 2),
        (0x15F8, n[1] * 2),
        (0x15FC, n[2] * 2),
        (0x1614, n[3] * 96),
        (0x1618, n[3]),
    ];
    for (at, size) in arrays {
        let v = if freed || size == 0 { 0 } else { zeros(cx, size)? };
        cx.st.write(p + at, &d(v));
        if v == 0 {
            reached_bytes(
                cx,
                p + at,
                "a player's array by record before its allocation: the constructor leaves it null (player_base_construct, \
                 civ3/game/player.cpp), and the player's start frees it before it allocates it anew (player_start.cpp's \
                 player_free_arrays, then player_allocate_arrays); none for a count of none (0x0056796e)",
                4,
            );
        }
    }
    // Its three arrays of 32 deals' lists, empty, which its destructor's iterator ends.
    let list_vtable = cx.places["triple_list_vtable"];
    for at in [0x161C, 0x1CD0, 0x1ED0] {
        let lists: Vec<i64> = (0..32).flat_map(|_| [list_vtable, 0, 0, 0]).collect();
        cx.st.write(p + at, &words(&lists));
    }
    let landmasses = if freed { 0 } else { cx.rng.choice(&[0, 1, 3]) };
    cx.st.write(p + 0x19C, &d(landmasses));
    for at in [0x1600, 0x1604, 0x1608, 0x160C, 0x1610] {
        let v = if landmasses == 0 { 0 } else { zeros(cx, 4 * landmasses)? };
        cx.st.write(p + at, &d(v));
    }
    let buckets = if cx.rng.random() < 0.3 { 0 } else { block(cx, 0x100)? };
    cx.st.write(p + 0x20D4, &d(buckets));
    Ok(p)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    if k.base == "arrays-player" {
        hold_allocations(cx);
        return int(arrays_player(cx, edge)?);
    }
    if k.base != "end-object" {
        // Deleted only with 1: a deal's node by its list's calls (0x00441c76, 0x00441cb0, 0x00441dea, 0x00441e04,
        // 0x00441e22, 0x00441e3c, 0x00441e66), a citizen through its item by its list's end (0x004c2015) and
        // the citizens' removal (0x004c2285); the item's slot passes its flags on to the citizen's.
        if matches!(cx.ctx.function.as_str(), "triple_node_delete" | "citizen_delete" | "citizen_item_delete") {
            return int(1);
        }
        // A campaign entry only with 0: the entries are elements of the record's vector, which destroys each
        // in place (0x004a87e1, 0x004a8876, 0x004a8cb8, 0x004aabc1, 0x004aaeac, 0x004ab047, 0x004ab3e3).
        if cx.ctx.function == "campaign_entry_delete" {
            return int(0);
        }
        return int(edge_or_choice(cx, edge, &[0, 1]));
    }
    // The tests' functions allocate nothing but free what the objects hold.
    hold_allocations(cx);
    let f = cx.ctx.function.clone();
    let v = match f.as_str() {
        "list_item_destruct" | "list_item_delete" => block(cx, 4)?,
        "culture_destruct" | "culture_delete" => block(cx, 0x2C)?,
        "city_population_destruct" | "city_population_delete" | "city_population_record_size" | "city_population_write" => {
            population(cx)?
        }
        "citizen_destruct" | "citizen_delete" => citizen(cx)?,
        "citizen_item_delete" => citizen(cx)? + 0x1C,
        "city_buildings_destruct" | "city_buildings_delete" => {
            let at = block(cx, 0x20)?;
            let held = if edge == Some(0) || cx.rng.random() < 0.2 { 0 } else { block(cx, 8)? };
            cx.st.write(at + 0x1C, &d(held));
            at
        }
        "tile_units_delete" | "player_hash_base_delete" => {
            let at = block(cx, 0x1C)?;
            let held = if edge == Some(0) || cx.rng.random() < 0.2 { 0 } else { block(cx, 8)? };
            cx.st.write(at + 4, &d(held));
            at
        }
        "triple_list_delete" => {
            let node = table(cx, &[(0, "thiscall1")])?;
            let n = edge_or_choice(cx, edge, &[0, 1, 3]);
            let mut next = 0;
            for _ in 0..n {
                next = place_bytes(cx, &words(&[node, 0, 0, 0, next, 0]))?;
            }
            let vtable = cx.rng.getrandbits(32);
            place_bytes(cx, &words(&[vtable, n, next, 0]))?
        }
        "triple_node_delete" => block(cx, 0x18)?,
        _ => id_list(cx, edge)?,
    };
    int(v)
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("end-object", 2).guests(&[("thiscall1", None)]),
        KindDecl::new("end-flags", 2),
        KindDecl::new("arrays-player", 2),
    ];
    common::module("object_ends", kinds, value)
}
