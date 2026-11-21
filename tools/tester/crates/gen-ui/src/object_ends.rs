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
//!   callback, as the node's own deleting destructor is tested apart;
//! - end-list: one of the game's static lists by id, at its global, as the exit's destroyer of the list
//!   (civ3/game/object_lifetimes.cpp) finds it: its own vtable, and no slots (the static constructor's
//!   none, civ3/game/game_statics.cpp, where the main menu's quit ends the program before a game) or
//!   the slots of the capacity a list starts with (id_list.cpp's start_capacity, 100), the first few
//!   used, each an object's list item (0x1c into it) whose id is its slot and whose owner is a player,
//!   as every list's (invariants::id_list), its item's vtable's slot 0 a callback, as the objects'
//!   deleting destructors are tested apart.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;
use civ3_gen::harness::SLOT_POPUP_CHOICES;
use civ3_gen_stubs::consts::{POPUP_CHOICES_AT, POPUP_CHOICES_LIST};
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen::state::{Placed, Sparse, Where};
use civ3_gen_checks::ranges;
use civ3_gen_world::objects::{ID_LIST_ITEM, ID_LIST_OWNERS};

const ID_SLOTS: i64 = 6;
// The capacity a list by id starts with (id_list.cpp's start_capacity).
const LIST_CAPACITY: i64 = 100;

fn block(cx: &mut Cx, size: i64) -> R<i64> {
    let bytes = cx.rng.randbytes(size as usize);
    place_bytes(cx, &bytes)
}

/// A block of zeros: an array whose values are none yet, as a cleared player's are.
fn zeros(cx: &mut Cx, size: i64) -> R<i64> {
    place_bytes(cx, &vec![0u8; size as usize])
}

fn id_list_words(cx: &mut Cx, edge: Option<usize>) -> R<Vec<i64>> {
    let item = table(cx, &[(0, "thiscall1")])?;
    let none = edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.15);
    let (_, capacity, items) = if none {
        (0, 0, Vec::new())
    } else {
        let capacity = cx.rng.randrange(1, ID_SLOTS + 1);
        let mut items = Vec::new();
        for _ in 0..capacity {
            items.push(if cx.rng.random() < 0.3 { 0 } else { place_bytes(cx, &d(item))? });
        }
        (0, capacity, items)
    };
    // As id_list.h has them: a slot in use none's next free, and the free slots below the last in use chained
    // from the free head; the slots past it on no chain.
    let last = items.iter().rposition(|i| *i != 0).map_or(M32, |k| k as i64);
    let free: Vec<i64> = (0..items.len() as i64).filter(|k| last != M32 && *k < last && items[*k as usize] == 0).collect();
    let mut pairs = Vec::new();
    for (k, object) in items.iter().enumerate() {
        let next = match free.iter().position(|f| *f == k as i64) {
            Some(p) => free.get(p + 1).copied().unwrap_or(M32),
            None => M32,
        };
        pairs.extend([next & M32, *object]);
    }
    let slots = if none { 0 } else { place_bytes(cx, &words(&pairs))? };
    let vtable = cx.rng.getrandbits(32);
    Ok(vec![vtable, slots, free.first().copied().unwrap_or(M32), free.len() as i64, last, capacity])
}

/// The list's global and its vtable's, by the destroyer's name.
fn end_list_names(function: &str) -> (&'static str, &'static str) {
    match function {
        "city_list_destroy" => ("city_list", "city_id_list_vtable"),
        "colony_list_destroy" => ("colony_list", "colony_id_list_vtable"),
        "airbase_list_destroy" => ("airbase_list", "airbase_id_list_vtable"),
        "radar_tower_list_destroy" => ("radar_tower_list", "radar_tower_id_list_vtable"),
        "outpost_list_destroy" => ("outpost_list", "outpost_id_list_vtable"),
        "victory_location_list_destroy" => ("victory_location_list", "victory_location_id_list_vtable"),
        _ => ("unit_list", "unit_id_list_vtable"),
    }
}

fn end_list(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let (list, vtable) = end_list_names(&cx.ctx.function.clone());
    let owner = ID_LIST_OWNERS.iter().find(|(o, _)| *o == list).map(|(_, o)| *o);
    let size = (ID_LIST_ITEM + 8).max(owner.map_or(0, |o| o.0 + o.1));
    let vtable = cx.places[vtable];
    let none = edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.15);
    if none {
        ranges::reached(cx.st, Where::Address(cx.places[list] + 4), Placed("list-at-exit-unstarted"), 4);
        ranges::reached(cx.st, Where::Address(cx.places[list] + 0x14), Placed("list-at-exit-unstarted"), 4);
        return Ok(Val::Words(vec![vtable, 0, M32, 0, M32, 0]));
    }
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let used = cx.rng.randrange(1, ID_SLOTS + 1);
    let mut pairs = Vec::new();
    let mut last = M32;
    for i in 0..LIST_CAPACITY {
        if i >= used || cx.rng.random() < 0.3 {
            pairs.extend([M32, 0]);
            continue;
        }
        let mut object = Sparse::new(size as usize);
        object.put_u32(ID_LIST_ITEM as usize, item_vtable);
        object.put_u32(ID_LIST_ITEM as usize + 4, i);
        if let Some((at, n)) = owner {
            let p = cx.rng.randrange_to(32);
            object.put_le(at as usize, p, n as usize);
        }
        let a = cx.lay.place(cx.rng, size, 0)?;
        cx.st.write_sparse(a, &object);
        pairs.extend([M32, a + ID_LIST_ITEM]);
        last = i;
    }
    let slots = place_bytes(cx, &words(&pairs))?;
    Ok(Val::Words(vec![vtable, slots, M32, 0, last, LIST_CAPACITY]))
}

fn id_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let w = id_list_words(cx, edge)?;
    place_bytes(cx, &words(&w))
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
            reached_bytes(cx, p + at, Placed("player-array-unallocated"), 4);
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

/// A FOURCC as mmioStringToFOURCC makes it of a record's name.
fn fourcc(name: &[u8; 4]) -> i64 {
    u32::from_le_bytes(*name) as i64
}

/// A city's plague (city.h's CityCtpg) as its constructor and the plague's turns leave it: set up, or
/// infected since a year with some turns' losses.
fn ctpg(cx: &mut Cx) -> R<i64> {
    let at = zeros(cx, 0x30)?;
    let vtable = cx.places["city_ctpg_vtable"];
    data_io(cx, at, vtable, b"CTPG", 0, 0);
    let infected = cx.rng.random() < 0.3;
    let year = cx.rng.choice(&[1, -4000, -2000, 1000, 1850]);
    let losses = if infected { cx.rng.randrange(0, 12) } else { 0 };
    cx.st.write(at + 0x1C, &words(&[1, 0, year]));
    cx.st.write(at + 0x28, &[infected as u8]);
    cx.st.write(at + 0x2C, &d(losses));
    Ok(at)
}

/// A city's buildings' record (city.h's CityBuildings): its count, the scenario's, and its entries, of
/// none or of culture earned since a year by a civ.
fn buildings(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = zeros(cx, 0x24)?;
    let vtable = cx.places["city_buildings_vtable"];
    data_io(cx, at, vtable, b"BINF", 0x20, 0x20);
    // The scenario's building count, as city_base_construct sizes them (0x004ac5f1), any the BLDG reader
    // takes from the file (scenario|building_count): mostly the install's 20 to 83, now and then any up to
    // what the tester's heap holds.
    let count = match edge {
        Some(0) => 20,
        _ if cx.rng.random() < 0.7 => cx.rng.randrange(20, 84),
        _ => cx.rng.randrange(0, 512),
    };
    let entries = building_entries(cx, count)?;
    cx.st.write(at + 0x1C, &words(&[entries, count]));
    Ok(at)
}

fn entry_words(cx: &mut Cx, count: i64) -> Vec<i64> {
    let mut w = Vec::new();
    for _ in 0..count {
        if cx.rng.random() < 0.6 {
            w.extend([0, M32, 0]);
        } else {
            w.extend([cx.rng.randrange(0, 400), cx.rng.randrange(1, 32), cx.rng.randrange(0, 2000)]);
        }
    }
    w
}

fn building_entries(cx: &mut Cx, count: i64) -> R<i64> {
    let w = entry_words(cx, count);
    place_bytes(cx, &words(&w))
}

/// A DATE's DataIO as its set_block (0x1c to 0x6c) leaves it, or none set yet.
fn date(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = zeros(cx, 0x70)?;
    let vtable = cx.places["date_vtable"];
    if edge == Some(0) || cx.rng.random() < 0.15 {
        data_io(cx, at, vtable, b"DATE", 0, 0);
    } else {
        data_io(cx, at, vtable, b"DATE", 0x1C, 0x6C);
    }
    Ok(at)
}

/// The records a read of the function's object takes, as a save holds them: the CTPG's two, the
/// population's (two bytes before major 0x0b, the save's major set to match), the buildings' count
/// and entries, a DATE's.
fn records(cx: &mut Cx) -> R<Val> {
    let f = cx.ctx.function.clone();
    // A save's records, of the FOURCCs the game writes.
    let tag = |name: &[u8; 4]| fourcc(name);
    let mut w: Vec<i64> = Vec::new();
    match f.as_str() {
        "city_ctpg_read" => {
            w.extend([tag(b"CTPG"), 4, 1, fourcc(b"CTPG"), 0x10, 0]);
            let year = cx.rng.choice(&[1, -4000, 1000]);
            w.extend([year, cx.rng.choice(&[0, 1]), cx.rng.randrange(0, 12)]);
        }
        "city_population_read" => {
            let size = cx.rng.randrange(1, 21);
            let specialists = cx.rng.randrange(0, size.min(17) + 1);
            // A save's of major 0x0b on, or an older one's two bytes, by the save's major.
            let major = cx.rng.choice(&[0x18, 0x16, 0xA, 0x8]);
            cx.st.write32(cx.places["save_major"], major);
            if major >= 0xB {
                w.extend([tag(b"POPD"), 8, specialists, size]);
            } else {
                w.extend([tag(b"POPD"), 2, specialists | (size << 8)]);
            }
        }
        "city_buildings_read" => {
            let count = cx.rng.randrange(0, 25);
            w.extend([tag(b"BINF"), 4, count]);
            w.extend(entry_words(cx, count));
        }
        _ => {
            w.extend([tag(b"DATE"), 0x54]);
            let mut fields = vec![0i64; 0x15];
            fields[0x10] = cx.rng.choice(&[0, 1, 2]);
            fields[0x11] = cx.rng.randrange(0, 12);
            fields[0x12] = cx.rng.randrange(0, 52);
            fields[0x13] = cx.rng.choice(&[-4000, -2000, 1, 1000, 1850]);
            w.extend(fields);
        }
    }
    int(place_bytes(cx, &words(&w))?)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    if k.base == "arrays-player" {
        hold_allocations(cx);
        return int(arrays_player(cx, edge)?);
    }
    if k.base == "end-list" {
        return end_list(cx, edge);
    }
    if k.base == "end-records" {
        return records(cx);
    }
    if k.base == "main-screen-memory" {
        // The main screen's global as its static initialiser constructs it (main_screen_construct): the image's
        // zeros, as the game starts.
        let at = cx.places["main_screen"];
        cx.st.write(at, &vec![0u8; 0x2FCA8]);
        return int(at);
    }
    if k.base == "game-menu-key" {
        // A key's character: the menus' letters in either case, and others.
        return int(cx.rng.choice(&[0x43, 0x47, 0x4C, 0x4D, 0x4E, 0x50, 0x51, 0x52, 0x53, 0x5A, 0x63, 0x6C, 0x71, 0x7A, 0x41, 0x20, 0x31]));
    }
    if k.base != "end-object" {
        // Deleted only with 1: a deal's node by its list's calls (0x00441c76, 0x00441cb0, 0x00441dea, 0x00441e04,
        // 0x00441e22, 0x00441e3c, 0x00441e66), a citizen through its item by its list's end (0x004c2015) and
        // the citizens' removal (0x004c2285); the item's slot passes its flags on to the citizen's.
        // A replay's turn and entry only with 1: the log's clear deletes them so (0x0058b309, 0x0058b34a).
        if matches!(cx.ctx.function.as_str(), "triple_node_delete" | "citizen_delete" | "citizen_item_delete" | "replay_turn_delete" | "replay_entry_delete") {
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
        "dataio_delete" => block(cx, 0x1C)?,
        // Their destructors are the tester's stubs: blocks of their sizes.
        "campaign_screen_delete" | "game_menu_delete" => block(cx, 0x300)?,
        "campaign_screen_part_delete" | "game_menu_part_delete" => block(cx, 0x300)? + 0x274,
        "game_menu_show" | "game_menu_show_map" => {
            // Its vtable's text slot (0x170), its list's vbtable (at 0x146c, as popup_construct's), and the
            // game's popup form that get_popup_form's stub gives (POPUP_FORM), with its text slot.
            let at = block(cx, 0x26C8)?;
            let vtable = table(cx, &[(0x170, "game_menu_script")])?;
            cx.st.write(at, &d(vtable));
            let vbtable = place_bytes(cx, &words(&[-4, 0x5C, 0x784]))?;
            cx.st.write(at + 0x146C, &d(vbtable));
            let popup = block(cx, 0x26B4)?;
            let popup_vtable = table(cx, &[(0x170, "thiscall6")])?;
            cx.st.write(popup, &d(popup_vtable));
            cx.st.write32(civ3_gen_stubs::marks::city_turn::POPUP_FORM, popup);
            at
        }
        "game_menu_key" => {
            let at = block(cx, 0x26C0)?;
            let screen = edge_or_choice(cx, edge, &[0, 7, 0, 7, 3]);
            let flags = cx.rng.choice(&[0, 0x80, 0x81, 0x1]);
            cx.st.write(at + 0x26B4, &words(&[screen, flags]));
            let vtable = table(cx, &[(8, "thiscall0")])?;
            cx.st.write(at, &d(vtable));
            at
        }
        // The constructors' objects are unset memory, as `new` gives it; the citizens' art is a static.
        "citizen_art_construct" | "citizen_art_destruct" | "citizen_art_delete" => zeros(cx, 0x69A4)?,
        "campaign_screen_construct" => zeros(cx, 0x1BAC)?,
        "game_menu_construct" => zeros(cx, 0x26C0)?,
        // The victory status screen at the exit (its global, 0x8a18 bytes): its members' destructors are
        // the stubs, its two backgrounds sprites as constructed.
        "victory_status_destruct" | "victory_status_delete" => {
            let at = block(cx, 0x8A18)?;
            constructed_sprites(cx, at + 0x588, 2);
            at
        }
        "victory_status_delete_from_surface" => {
            let at = block(cx, 0x8A18)?;
            constructed_sprites(cx, at + 0x588, 2);
            at + 0x274
        }
        // A picker of the victory status screen's array, which its constructor's iterator constructs.
        "victory_status_picker_construct" => zeros(cx, 0x34C4)?,
        "player_hash_destruct" | "player_hash_delete" => {
            let at = block(cx, 0x1C)?;
            let held = if edge == Some(0) || cx.rng.random() < 0.2 { 0 } else { block(cx, 8)? };
            cx.st.write(at + 4, &d(held));
            at
        }
        "espionage_destruct" | "espionage_delete" => block(cx, 0x3C)?,
        "unit_item_delete" => block(cx, 0x1E0)? + 0x1C,
        "city_ctpg_init" | "city_ctpg_read" | "city_ctpg_write" | "city_ctpg_record_size" => ctpg(cx)?,
        "city_population_read" => population(cx)?,
        "city_buildings_read" | "city_buildings_write" | "city_buildings_record_size" | "city_buildings_resize" => {
            buildings(cx, edge)?
        }
        "date_copy_record" => date(cx, edge)?,
        "main_screen_destruct" => main_screen(cx, edge)?,
        "main_gui_destruct" => main_gui(cx)?,
        "animator_destruct" => animator(cx, edge)?,
        // Their members' destructors are the tester's stubs.
        "command_button_destruct" => block(cx, 0x6DC)?,
        // The animation's base (its 0x188 bytes, animation.h), its list's array none or a block.
        "animation_base_destruct" => {
            let at = block(cx, 0x188)?;
            let array = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x10)? };
            cx.st.write(at + 0x48, &d(array));
            at
        }
        "animation_summary_destruct" => block(cx, 0x30)?,
        "check_box_complete_destruct" => block(cx, 0x694)?,
        // The campaigns' record at the exit: its entries (0x348 bytes each) none, or a block of a few
        // whose slot 0 (their deleting destructor, tested apart) is a callback.
        "campaign_record_destruct" => {
            let at = block(cx, 0x34)?;
            let n = edge_or_choice(cx, edge, &[0, 1, 3]);
            let first = if n == 0 && cx.rng.random() < 0.5 { 0 } else { block(cx, 0x348 * n.max(1))? };
            let entry = table(cx, &[(0, "thiscall1")])?;
            for k in 0..n {
                cx.st.write(first + 0x348 * k, &d(entry));
            }
            cx.st.write(at + 0x24, &words(&[cx.rng.getrandbits(8), first, first + 0x348 * n, first + 0x348 * n.max(1)]));
            at
        }
        // The Campaigns screen at the exit: its members' destructors are the stubs.
        "campaign_screen_destruct" => {
            let at = block(cx, 0x1BAC)?;
            constructed_sprites(cx, at + 0x1348, 3);
            at
        }
        // The era's splash and the unused form at the exit: their members' destructors are the
        // stubs.
        // Its choices (0x694) a radio list whose vbtable places its virtual bases.
        // The palace's view at the exit, or deleted: as its constructor left it, its unload (none of its
        // arrays) or a load that failed part way (palace_view_load leaves what it read): each style's
        // sprites a new[]'s array of them, its count before it, whose first's vtable's slot 0 (their vector
        // deleting destructor, sprite.cpp's) is a callback, and its places to build first and the parts'
        // places blocks of the heap. Its members' destructors are the stubs.
        "palace_view_destruct" | "palace_view_delete" => palace_view_end(cx, edge)?,
        "palace_view_delete_from_surface" => palace_view_end(cx, edge)? + 0x274,
        // The credits' screen at the exit, or deleted: its members' destructors are the stubs, and its
        // timer's reset (timer_destruct's) too.
        "credits_destruct" | "credits_delete" => block(cx, 0x23F8)?,
        "credits_delete_from_surface" => block(cx, 0x23F8)? + 0x274,
        // A palace (and the other objects of the classes that are DataIO alone), deleted.
        "dataio_only_delete" => block(cx, 0x1C)?,
        "era_splash_destruct" => {
            let at = block(cx, 0x1AE0)?;
            cx.st.write(at + 0x694, &d(cx.places["radio_list_vbtable"]));
            at
        }
        "unused_form_destruct" => block(cx, 0x5AC)?,
        "tile_info_destruct" => block(cx, 0xC74)?,
        // The INI file (0x468 bytes) as its callers leave it: its folder and name none or blocks, and
        // its text reader (at 0x24c) closed, where nothing was read or the open failed, or open on a
        // stream of the stdio world, as its reads leave it (they open it, 0x00427b21 and 0x00427d11,
        // and only the destructor closes it, 0x00427ad3).
        "ini_file_destruct" | "ini_file_delete" => {
            let at = block(cx, 0x468)?;
            for field in [4, 8] {
                let held = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x20)? };
                cx.st.write(at + field, &d(held));
            }
            let open = edge_or_choice(cx, edge, &[0, 1]) != 0;
            let stream = if open {
                let w = cx.world.as_deref_mut().expect("the INI file's kind has the stdio world");
                let text: &[u8] = cx.rng.choice(&[&b"[Section]\r\nKey=1\r\n"[..], b"[Section]\r\n", b""]);
                civ3_gen_world::files::read_stream(cx.rng, cx.lay, cx.st, w, text, None)?
            } else {
                0
            };
            cx.st.write32(at + 0x24C + 0x210, stream);
            at
        }
        // The victory status screen (its global, 0x8a18 bytes) as its key and button slots find it:
        // its list's vbtable (at 0x4e4c) placing its list part, and its flag at 0x208d.
        "victory_status_reset" => {
            let at = cx.places["victory_status"];
            let bytes = cx.rng.randbytes(0x8A18);
            cx.st.write(at, &bytes);
            let vbtable = block(cx, 0xC)?;
            cx.st.write(vbtable, &words(&[0, 0x28, 0x5A0]));
            cx.st.write(at + 0x4E4C, &d(vbtable));
            let shown = edge_or_choice(cx, edge, &[0, 1]) as u8;
            cx.st.write(at + 0x208D, &[shown]);
            // Its two sprites as constructed, and the players' contacts (0xeb0 of each player, a
            // dword by other, whose bit 0 is the contact), mutual as the game keeps them.
            constructed_sprites(cx, at + 0x588, 2);
            let players = cx.places["players"];
            for player in 0..32 {
                for other in player..32 {
                    let contact = if player == other { 0 } else { *cx.rng.choice_ref(&[0, 0, 1]) };
                    cx.st.write32(players + 0x20E4 * player + 0xEB0 + 4 * other, contact);
                    cx.st.write32(players + 0x20E4 * other + 0xEB0 + 4 * player, contact);
                }
            }
            at
        }
        "improvement_art_destruct" => improvement_art(cx, edge)?,
        "history_book_destruct" | "history_book_delete" => history_book(cx, edge)?,
        "game_menu_destruct" => game_popup_end(cx, 0x26C0)?,
        // The tutorial (0x2794 bytes): its popup at 0xd0 as a game popup's end, its byte `on` and its
        // four dwords' blocks none or of the heap.
        "tutorial_destruct" => {
            let at = block(cx, 0x2794)?;
            popup_lists_at(cx, at + 0xD0);
            let on = edge_or_choice(cx, edge, &[0, 1]) as u8;
            cx.st.write(at + 0x1C, &[on]);
            for k in 0..4 {
                let held = if cx.rng.random() < 0.3 { 0 } else { block(cx, 0x10)? };
                cx.st.write(at + 0x2784 + 4 * k, &d(held));
            }
            at
        }
        // The wonder's movie (0x1b6c bytes): its choices (0x714) a radio list whose vbtable places its
        // virtual bases.
        "wonder_movie_destruct" => {
            let at = block(cx, 0x1B6C)?;
            cx.st.write(at + 0x714, &d(cx.places["radio_list_vbtable"]));
            constructed_sprites(cx, at + 0x57C, 3);
            at
        }
        "history_book_surface_delete" => history_book(cx, edge)? + 0x274,
        // An entry of the history book's lists: its block none or one of the heap.
        "history_book_entry_destruct" => {
            let at = block(cx, 8)?;
            let held = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x10)? };
            cx.st.write(at, &d(held));
            at
        }
        // A record that map_view_lay_out's new[] gives its constructor: a block of what the heap held.
        "map_view_tile_construct" => block(cx, 0x18)?,
        // A map view's memory before its constructor: what the heap or the image held.
        "map_view_construct" => block(cx, 0xB1C)?,
        "map_view_tile_destruct" => {
            let at = block(cx, 0x18)?;
            let storage = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x20)? };
            cx.st.write(at + 8, &d(storage));
            at
        }
        "animation_info_base_destruct" | "animation_info_base_delete" => block(cx, 0x28)?,
        // The animation whole (animations.rs), its parts' ends being its destructor's callees.
        "animation_destruct" | "animation_delete" => crate::animations::animation_object(cx, edge, false)?,
        "flc_player_delete" => {
            let at = block(cx, 0x44)?;
            let flc = if edge == Some(0) || cx.rng.random() < 0.5 { 0 } else { block(cx, 0x84)? };
            cx.st.write(at, &words(&[cx.places["flc_player_vtable"], flc]));
            cx.st.write(at + 8, &words(&[cx.places["sprite_vtable"], 0, 0, 0]));
            cx.st.write(at + 0x34, &words(&[0, 0, 0, -1]));
            at
        }
        "animation_base_delete" => {
            let at = block(cx, 0x188)?;
            let array = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x10)? };
            cx.st.write(at + 0x48, &d(array));
            at
        }
        "animation_summary_delete" => block(cx, 0x30)?,
        // The dword lists (the animation's own, the units' art's palettes and sheets), their arrays
        // none or a block.
        "animation_list_delete" | "unit_art_palettes_delete" | "unit_art_sheets_delete" => {
            let at = block(cx, 0x10)?;
            let array = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x14 * 4)? };
            cx.st.write(at + 4, &d(array));
            at
        }
        // An animation's info at its end: its block at 0x4 none or one of the heap.
        "animation_info_destruct" | "animation_info_delete" => {
            let at = block(cx, 0x28)?;
            let held = if edge == Some(0) || cx.rng.random() < 0.3 { 0 } else { block(cx, 0x40)? };
            cx.st.write(at + 4, &d(held));
            at
        }
        // A map message (0x170 bytes) and its timer at 0x38, made in place.
        "map_message_destruct" | "map_message_delete" => {
            let at = block(cx, 0x170)?;
            timer_at(cx, at + 0x38)?;
            at
        }
        "progress_window_destruct" => block(cx, 0x574)?,
        _ => id_list(cx, edge)?,
    };
    int(v)
}

/// An MSVC vector of 4-byte elements (main_screen.h's map_list, animator.h's): its allocator, then
/// no storage, or a block with some elements and room past them.
fn vector_words(cx: &mut Cx, edge: Option<usize>) -> R<Vec<i64>> {
    if edge == Some(0) || cx.rng.random() < 0.2 {
        return Ok(vec![cx.rng.getrandbits(8), 0, 0, 0]);
    }
    let room = cx.rng.randrange(1, 6);
    let n = cx.rng.randrange_to(room + 1);
    let first = block(cx, 4 * room)?;
    Ok(vec![cx.rng.getrandbits(8), first, first + 4 * n, first + 4 * room])
}

/// The main screen's global (main_screen, a static) from `offset`, `size` bytes of it as the game
/// left them: the screen and its interface are only ever that object, too large for the data region.
fn global_block(cx: &mut Cx, offset: i64, size: i64) -> i64 {
    let at = cx.places["main_screen"] + offset;
    let bytes = cx.rng.randbytes(size as usize);
    cx.st.write(at, &bytes);
    at
}

/// An engine timer made in place at `at` (the main screen's and the interface's), whose destructor
/// runs as it is.
fn timer_at(cx: &mut Cx, at: i64) -> R<()> {
    civ3_gen_engine::engine_windows::timer_at(cx, at, "engine-timer", None)
}

/// The main screen at the game's exit (main_screen_destruct): its redraw list a vector of points,
/// its animator's and interface's ends the stubs', its timers made, its selectable units' nodes
/// chained by their next pointers, each node's slot 0 (its deleting destructor) a callback.
fn main_screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = global_block(cx, 0, 0x2FCA8);
    let list = vector_words(cx, edge)?;
    cx.st.write(at + 0x2E19C, &words(&list));
    for timer in [0x2E164, 0x4E24, 0x4D88] {
        timer_at(cx, at + timer)?;
    }
    let node = table(cx, &[(0, "thiscall1")])?;
    let n = edge_or_choice(cx, edge, &[0, 1, 3]);
    let mut next = 0;
    for _ in 0..n {
        let id = cx.rng.randrange_to(16);
        next = place_bytes(cx, &words(&[node, id, next, 0]))?;
    }
    cx.st.write(at + 0x2E158, &d(next));
    Ok(at)
}

/// The main interface at its end (main_gui_destruct): its popup none or one of the reset's stub,
/// its two timers made, and its game popup's name lists (0x1123c + 0x1418 and 0x13e8) as
/// popup-destructed's, their destructor's run; the rest its members' stubs'.
fn main_gui(cx: &mut Cx) -> R<i64> {
    let at = global_block(cx, 0x5450, 0x28BFC);
    let popup = if cx.rng.random() < 0.3 { 0 } else { block(cx, 0x40)? };
    cx.st.write(at + 0x574, &d(popup));
    for timer in [0x16CB0, 0x16C80] {
        timer_at(cx, at + timer)?;
    }
    let game_popup = at + 0x1123C;
    for list in [0x13E8, 0x1418] {
        cx.st.write(game_popup + list + 4, &d(cx.places["name_list_vbtable"]));
        cx.st.write32(game_popup + list + 0x2C, 0);
    }
    cx.st.write32(civ3_gen_stubs::consts::POPUP_ANCHOR, game_popup);
    Ok(at)
}

/// `n` sprites at `at` as their constructor leaves them (their vtable, the rest 0), which the array
/// iterator's stub hands to their destructor (sprite_destruct).
fn constructed_sprites(cx: &mut Cx, at: i64, n: i64) {
    for k in 0..n {
        let mut sprite = vec![0u8; 0x2C];
        sprite[..4].copy_from_slice(&d(cx.places["sprite_vtable"]));
        cx.st.write(at + 0x2C * k, &sprite);
    }
}

/// The palace's view as palace_view_destruct finds it (object_ends' end-object).
fn palace_view_end(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = block(cx, 0x344C)?;
    let loaded = edge == Some(1) || (edge.is_none() && cx.rng.random() < 0.4);
    let element = table(cx, &[(0, "thiscall1")])?;
    for k in 0..5 {
        let held = loaded && cx.rng.random() < 0.7;
        let (sprites, needs) = if held {
            let n = cx.rng.randrange(1, 4);
            let array = block(cx, 4 + 0x2C * n)?;
            cx.st.write(array, &d(n));
            cx.st.write(array + 4, &d(element));
            (array + 4, block(cx, 4 * n)?)
        } else {
            (0, 0)
        };
        cx.st.write(at + 0x3140 + 4 * k, &d(sprites));
        cx.st.write(at + 0x3428 + 4 * k, &d(needs));
    }
    let places = if loaded && cx.rng.random() < 0.8 { block(cx, 8 * 17)? } else { 0 };
    cx.st.write(at + 0x340C, &d(places));
    Ok(at)
}

/// A game popup of `size` bytes at its end, as popup-destructed's: its name lists' vbtables, their nodes
/// none, and the stubs' popup anchor.
fn game_popup_end(cx: &mut Cx, size: i64) -> R<i64> {
    let at = block(cx, size)?;
    popup_lists_at(cx, at);
    Ok(at)
}

/// The popup at `at`'s name lists as popup-destructed's, and the stubs' popup anchor at it.
fn popup_lists_at(cx: &mut Cx, at: i64) {
    for list in [0x13E8, 0x1418] {
        cx.st.write(at + list + 4, &d(cx.places["name_list_vbtable"]));
        cx.st.write32(at + list + 0x2C, 0);
    }
    cx.st.write32(civ3_gen_stubs::consts::POPUP_ANCHOR, at);
}

/// The history book at its end (0x2890 bytes): a game popup as popup-destructed's (its name lists'
/// vbtables, their nodes none, the stubs' popup anchor), its entries' and lines' blocks none or of
/// the heap.
fn history_book(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = game_popup_end(cx, 0x2890)?;
    let mut cells: Vec<i64> = (0..11).map(|k| 0x26B8 + 8 * k).chain((0..5).map(|k| 0x2710 + 8 * k)).collect();
    cells.extend((0..8).map(|k| 0x2738 + 4 * k));
    for cell in cells {
        let held = if edge == Some(0) || cx.rng.random() < 0.5 { 0 } else { block(cx, 0x10)? };
        cx.st.write(at + cell, &d(held));
    }
    Ok(at)
}

/// An improvement's art record at its end (interface_art.h, 0x40 bytes): of a kind (single, by era,
/// by culture, or none, -1), its arrays of small and large pictures' names of one, the scenario's
/// eras' (scenario_era_count, which the globals set) or the five culture groups', each name none or a
/// block of the heap, or no arrays for none.
fn improvement_art(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = block(cx, 0x40)?;
    let kind = edge_or_choice(cx, edge, &[0, 1, 2, -1]);
    // The scenario's eras (four), which the record's by-era arrays are of.
    let eras = 4;
    cx.st.write(cx.places["scenario_era_count"], &d(eras));
    let n = match kind {
        0 => 1,
        1 => eras.max(0),
        2 => 5,
        _ => 0,
    };
    cx.st.write(at, &d(kind));
    for array_at in [0x38, 0x3C] {
        let array = if kind == -1 { 0 } else { block(cx, 4 * n.max(1))? };
        for k in 0..n {
            let name = if cx.rng.random() < 0.3 { 0 } else { block(cx, 0x10)? };
            cx.st.write(array + 4 * k, &d(name));
        }
        cx.st.write(at + array_at, &d(array));
    }
    Ok(at)
}

/// The animator at its end (animator_destruct): its three vectors (0x18dc, 0x18ec, 0x18fc).
fn animator(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = block(cx, 0x1AF0)?;
    for v in [0x18DC, 0x18EC, 0x18FC] {
        let w = vector_words(cx, edge)?;
        cx.st.write(at + v, &words(&w));
    }
    Ok(at)
}

/// The in-game menu's script (its slot 0x170, GMENU_MAIN): its seven items, 0 to 6, as popup_show's stub
/// answers from what a popup's list was given.
fn callbacks() -> Vec<(String, Guest)> {
    let mut lines = vec![
        format!("lea eax, [ecx+{POPUP_CHOICES_AT:#x}]"),
        format!("mov dword ptr [{POPUP_CHOICES_LIST:#x}], eax"),
        format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 7"),
    ];
    for k in 0..7 {
        lines.push(format!("mov dword ptr [{:#x}], {k}", SLOT_POPUP_CHOICES + 4 + 4 * k));
    }
    lines.push("ret 24".to_owned());
    let lines: Vec<&str> = lines.iter().map(String::as_str).collect();
    vec![("game_menu_script".to_owned(), g(6, rl(&lines)).this())]
}

pub fn module() -> Module {
    let kinds = vec![
        // cdecl1 and cdecl2: the engine timers' callbacks (engine_windows::timer_at).
        KindDecl::new("main-screen-memory", 1),
        KindDecl::new("end-object", 2).guests(&[("thiscall1", None), ("thiscall0", None), ("thiscall6", None), ("game_menu_script", None), ("cdecl1", None), ("cdecl2", None), ("sound_playing", None)]),
        KindDecl::new("end-flags", 2),
        KindDecl::new("end-records", 1),
        KindDecl::new("end-list", 2).guests(&[("thiscall1", None)]),
        KindDecl::new("game-menu-key", 1),
        KindDecl::new("arrays-player", 2),
    ];
    let mut m = common::module("object_ends", kinds, value);
    m.stubs = Some(|| Contribution { module: "ui.object_ends", callbacks: callbacks(), ..Contribution::default() });
    m
}
