//! The values make_args writes, over the edge states and some random ones.

mod common;

use civ3_gen::args::{Kind, Val, Where};
use civ3_gen::harness::{BIG, BIG_SIZE, DATA, DATA_SIZE, ECX, IndexedCon, M32, Snippet};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{State, X87};
use civ3_gen_core::kinds::{ARRAY_MAX, LIMIT_EDGES, RANDOM_INCREMENT, RANDOM_MULTIPLIER, ROUNDING_EDGES, combined, double_edges, random_state_edges};
use civ3_gen_core::make_args::{Spec, make_args};
use civ3_gen_core::registry::{KindDecl, Module, Registry};
use civ3_gen_stubs::consts::{ALLOC_LEFT, NO_OCCUPIERS, PTD_SIZE, TEXT_LINES, THREAD_EDGES, THREAD_STATES, TLS, TLS_FAILS, UNITS_COUNTED};
use civ3_gen_stubs::marks;
use civ3_gen_world::cx::{Ctx, Cx, Guests};
use civ3_gen_world::objects::{
    ARENA_BYTES, ARENA_EDGES, ARENA_FLAGS, ARENA_FREE, MAP_EDGES, MAP_HEIGHT, MAP_TILE_COUNT, MAP_TILES, MAP_WIDTH, arg_addr, map_world_object,
};
use common::{G, kinds, registry};
use std::collections::{BTreeSet, HashMap, HashSet};
use std::sync::Arc;
use std::sync::atomic::{AtomicI64, Ordering};

fn spec(args: Vec<(Where, Kind)>) -> Spec {
    Spec::new(args, Arc::default())
}

fn made(s: Spec) -> (IndexedCon, i64) {
    make_args(registry(), s)
}

fn state(f: &IndexedCon, rng: &mut Random, index: i64) -> State {
    let mut st = State::default();
    f(rng, &mut st, index as usize).unwrap();
    st
}

/// The byte's value after all of the state's writes; panics on one it leaves to the fill.
fn byte(st: &State, a: i64) -> u8 {
    for k in (0..st.write_count()).rev() {
        let (at, data) = st.write_at(k);
        let off = a - at as i64;
        if off >= 0 && (off as usize) < data.len() {
            return data[off as usize];
        }
    }
    panic!("no write of {a:#x}");
}

fn rd_n(st: &State, a: i64, n: i64) -> i64 {
    (0..n).fold(0, |v, k| v | (byte(st, a + k) as i64) << (8 * k))
}

fn rd(st: &State, a: i64) -> i64 {
    rd_n(st, a, 4)
}

/// The latest write at each address, in the order of the first.
fn writes(st: &State) -> Vec<(i64, Vec<u8>)> {
    let mut out: Vec<(i64, Vec<u8>)> = Vec::new();
    for (at, data) in st.writes() {
        match out.iter_mut().find(|(a, _)| *a == at as i64) {
            Some((_, d)) => *d = data.to_vec(),
            None => out.push((at as i64, data.to_vec())),
        }
    }
    out
}

fn at_write(all: &[(i64, Vec<u8>)], a: i64) -> i64 {
    let d = &all.iter().find(|(x, _)| *x == a).unwrap_or_else(|| panic!("no write at {a:#x}")).1;
    d.iter().enumerate().fold(0, |v, (k, b)| v | (*b as i64) << (8 * k))
}

fn guests_of(names: &[&str]) -> Arc<Guests> {
    let entry = |k: usize| {
        let s = Snippet::new(Vec::new()).share();
        s.set_entry(0x30000000 + 0x100 * k as i64);
        s
    };
    Arc::new(names.iter().enumerate().map(|(k, n)| ((*n).to_owned(), entry(k))).collect())
}

#[test]
fn states() {
    let args = kinds(&["array", "elements", "element-size", "callback:compare"], &[("g", "table:4:object:thiscall0@0,cdecl1@8")], &[(0x18, "pointer-or-null")]);
    let guests = guests_of(&["compare", "thiscall0", "cdecl1"]);
    let entry = |n: &str| guests[n].entry();
    // (qsort's arguments, whose element sizes its callers' are.)
    let mut s = spec(args);
    s.thread = true;
    s.recorded = true;
    s.guests = guests.clone();
    s.name = "qsort".to_owned();
    let (f, enumerated) = made(s);
    let mut rng = Random::from_int(1);
    let (mut tokens, mut nulls) = (BTreeSet::new(), 0);
    for index in 0..enumerated + 64 {
        let st = state(&f, &mut rng, index);
        let (array, elements, size, compare) = (rd(&st, arg_addr(1)), rd(&st, arg_addr(2)), rd(&st, arg_addr(3)), rd(&st, arg_addr(4)));
        assert_eq!(compare, entry("compare"));
        assert!(elements * size <= ARRAY_MAX);
        assert!(DATA <= array && array + elements * size <= DATA + DATA_SIZE);
        for k in 0..4 {
            let obj = rd(&st, G + 4 * k);
            if obj == 0 {
                nulls += 1;
            } else {
                assert_eq!((rd(&st, rd(&st, obj)), rd(&st, rd(&st, obj) + 8)), (entry("thiscall0"), entry("cdecl1")));
            }
        }
        let tls = rd(&st, TLS);
        if tls != 0 {
            assert!(DATA <= tls && tls + PTD_SIZE <= DATA + DATA_SIZE);
            tokens.insert(rd(&st, tls + 0x18) != 0);
        }
    }
    assert_eq!(tokens, BTreeSet::from([false, true]));
    assert_eq!(nulls, 0); // an object is never null
    let (f, _) = made(spec(kinds(&[], &[("g", "table:0x20:pointer-or-null")], &[])));
    let all = writes(&state(&f, &mut rng, 0));
    let entries = &all.iter().find(|(a, _)| *a == G).unwrap().1;
    assert_eq!(entries.len(), 0x80);
    let zero: HashSet<bool> = entries.chunks(4).map(|w| w == [0; 4]).collect();
    assert_eq!(zero, HashSet::from([false, true]));
    // The edge states go through an enum's values, and no other.
    let (f, enumerated) = made(spec(kinds(&["enum:3"], &[], &[])));
    let values: Vec<i64> = (0..enumerated).map(|index| at_write(&writes(&state(&f, &mut rng, index)), arg_addr(1))).collect();
    assert_eq!(values, [0, 1, 2]);
}

#[test]
fn random_states() {
    // ecx points to the generator's state; the edge states go through every pair of edge
    // state and limit, among them those whose next step gives each edge result.
    let edges = random_state_edges();
    let (f, enumerated) = made(spec(kinds(&["ecx=random-state", "limit"], &[], &[])));
    assert_eq!(enumerated as usize, edges.len() * LIMIT_EDGES.len());
    let mut rng = Random::from_int(4);
    let mut pairs = HashSet::new();
    for index in 0..enumerated {
        let st = state(&f, &mut rng, index);
        let all = writes(&st);
        pairs.insert((at_write(&all, st.regs[ECX]), at_write(&all, arg_addr(1))));
    }
    let want: HashSet<(i64, i64)> = edges.iter().flat_map(|s| LIMIT_EDGES.iter().map(|n| (*s, *n))).collect();
    assert_eq!(pairs, want);
    let steps: HashSet<i64> = edges.iter().map(|s| (((s * RANDOM_MULTIPLIER + RANDOM_INCREMENT) & M32) >> 16) & 0x7FFF).collect();
    assert!(HashSet::from([0, 1, 0x4001, 0x7FFF]).is_subset(&steps));
}

#[test]
fn x87_states() {
    // ST(0) holds the double, in use, and the control word has the rounding control; the
    // edge states go through every edge double under each rounding control, the stack's
    // other registers and the control word's other bits as they were. A double on the
    // stack is two dwords.
    let doubles = double_edges();
    let (f, enumerated) = made(spec(kinds(&["st0=double", "cw=rounding"], &[], &[])));
    assert_eq!(enumerated as usize, doubles.len() * ROUNDING_EDGES.len());
    let mut rng = Random::from_int(6);
    let mut seen = HashSet::new();
    for index in 0..enumerated + 64 {
        let regs: [u64; 8] = std::array::from_fn(|k| 0x1111 * k as u64);
        let top = (index % 8) as usize;
        let mut st = State::default();
        st.x87 = Some(X87 { cw: 0x027F, sw: (top as i64) << 11, tag: 0xFFFF, regs });
        f(&mut rng, &mut st, index as usize).unwrap();
        let x = st.x87.unwrap();
        assert_eq!((x.cw & !0xC00, x.sw, x.tag), (0x027F, (top as i64) << 11, 0xFFFF & !(3 << (2 * top))));
        for k in (0..8).filter(|k| *k != top) {
            assert_eq!(x.regs[k], regs[k]);
        }
        if index < enumerated {
            seen.insert((x.regs[top] as i64, x.cw >> 10 & 3));
        }
    }
    let want: HashSet<(i64, i64)> = doubles.iter().flat_map(|d| ROUNDING_EDGES.iter().map(|r| (*d, *r))).collect();
    assert_eq!(seen, want);
    // On the stack a signalling NaN is quieted.
    let quiet: HashSet<i64> = doubles
        .iter()
        .map(|d| if d >> 52 & 0x7FF == 0x7FF && d & ((1 << 52) - 1) != 0 { d | 1 << 51 } else { *d })
        .collect();
    let (f, enumerated) = made(spec(kinds(&["double"], &[], &[])));
    assert_eq!(enumerated as usize, doubles.len());
    let mut values = HashSet::new();
    for index in 0..enumerated {
        let all = writes(&state(&f, &mut rng, index));
        values.insert(at_write(&all, arg_addr(1)) | at_write(&all, arg_addr(2)) << 32);
    }
    assert_eq!(values, quiet);
}

fn wide(args: Vec<(Where, Kind)>) -> Spec {
    let mut s = spec(args);
    s.wide = true;
    s
}

#[test]
fn map_states() {
    // A map argument points to a map whose fields are those the coordinates are around; a
    // map global is the map itself. The edge states go through every edge map with every
    // coordinate. A map's states are wide: the largest map's tiles take more than the data
    // region.
    let c = |b: &str| combined(registry(), b).unwrap();
    let (f, enumerated) = made(wide(kinds(&["ecx=map", "map-x", "map-y"], &[], &[])));
    assert_eq!(enumerated, c("map") * c("map-x") * c("map-y"));
    let mut rng = Random::from_int(5);
    let (mut shapes, mut xs) = (HashSet::new(), HashSet::new());
    for index in 0..enumerated + 64 {
        let st = state(&f, &mut rng, index);
        let m = st.regs[ECX];
        let (width, height, count, tiles) = (rd(&st, m + MAP_WIDTH), rd(&st, m + MAP_HEIGHT), rd_n(&st, m + MAP_TILE_COUNT, 2), rd(&st, m + MAP_TILES));
        if tiles != 0 {
            // The tiles are placed, as many as the map's size gives, their words the
            // driver's fill.
            let span = 4 * count.max(1);
            assert!([(DATA, DATA_SIZE), (BIG, BIG_SIZE)].iter().any(|(lo, size)| *lo <= tiles && tiles + span <= lo + size));
        }
        if index < enumerated {
            shapes.insert((width, height, count, tiles != 0));
            xs.insert((rd(&st, arg_addr(1)) - width) & M32);
        }
    }
    let want: HashSet<(i64, i64, i64, bool)> = MAP_EDGES.iter().map(|(w, h, _)| (*w, *h, (w >> 1) * h, true)).collect();
    assert_eq!(shapes, want);
    // On the map (width - 1 the last), and with map-x:off just off it too (width, width + 1).
    assert!(xs.contains(&M32));
    assert!(xs.iter().all(|v| *v >= 1 << 31), "{xs:?}");
    let (f, _) = made(wide(kinds(&["ecx=map", "map-x:off", "map-y"], &[], &[])));
    let mut off = HashSet::new();
    for index in 0..enumerated + 64 {
        let st = state(&f, &mut rng, index);
        if index < enumerated {
            off.insert((rd(&st, arg_addr(1)) - rd(&st, st.regs[ECX] + MAP_WIDTH)) & M32);
        }
    }
    assert!(HashSet::from([M32, 0, 1]).is_subset(&off));
    let (f, _) = made(spec(kinds(&["map-x"], &[("g", "map")], &[])));
    let st = state(&f, &mut rng, 0);
    assert_eq!((rd(&st, G + MAP_WIDTH), rd(&st, G + MAP_HEIGHT)), (MAP_EDGES[0].0, MAP_EDGES[0].1));
}

#[test]
fn arena_states() {
    // An arena argument points to an arena, whose free bytes the sizes are around; the edge
    // states go through every edge arena with every size, and arena-or-null is null once
    // after them.
    let c = |b: &str| combined(registry(), b).unwrap();
    let (f, enumerated) = made(spec(kinds(&["ecx=arena", "arena-size"], &[], &[])));
    assert_eq!(enumerated, c("arena") * c("arena-size"));
    let mut rng = Random::from_int(5);
    let (mut arenas, mut beyond) = (HashSet::new(), HashSet::new());
    for index in 0..enumerated + 64 {
        let st = state(&f, &mut rng, index);
        let a = st.regs[ECX];
        let free = rd(&st, a + ARENA_FREE);
        if index < enumerated {
            arenas.insert((rd(&st, a + ARENA_BYTES), free, rd_n(&st, a + ARENA_FLAGS, 1)));
            beyond.insert((rd(&st, arg_addr(1)) - free) & M32);
        }
    }
    assert_eq!(arenas, ARENA_EDGES.iter().copied().collect());
    assert!(HashSet::from([M32, 0, 1, 0x400]).is_subset(&beyond)); // free - 1, free, free + 1, a growth more
    let (f, enumerated) = made(spec(kinds(&["arena-size", "arena-or-null"], &[], &[])));
    let nulls = (0..enumerated).filter(|index| at_write(&writes(&state(&f, &mut rng, *index)), arg_addr(2)) == 0).count();
    assert_eq!(nulls as i64, c("arena-size"));
}

#[test]
fn array_states() {
    // last-element points to the array's last element (or the one before an empty array),
    // element to one of its elements.
    let mut rng = Random::from_int(2);
    let cases: [&[&str]; 3] = [&["array", "last-element", "element-size"], &["array", "element", "element-size"], &["element", "element", "element-size"]];
    for names in cases {
        let (f, enumerated) = made(spec(kinds(names, &[], &[])));
        let mut seen: HashSet<String> = HashSet::new();
        for index in 0..enumerated + 64 {
            let all = writes(&state(&f, &mut rng, index));
            let word = |k: i64| at_write(&all, arg_addr(k));
            let (mut array, at, size) = (word(1), word(2), word(3));
            if names[0] == "element" {
                // The tester's own array, the one placement that is not an argument (nor
                // the stubs' globals every state clears).
                let skip = [arg_addr(1), arg_addr(2), arg_addr(3), TEXT_LINES, UNITS_COUNTED, marks::ui::TEXT_BUFFER_MARK, marks::map_scenario::RACE_SEARCH_AT, NO_OCCUPIERS, marks::unit_queries::BATTLE_PREFS_MARK];
                array = all.iter().find(|(a, _)| !skip.contains(a)).unwrap().0;
            }
            let bytes = all.iter().find(|(a, _)| *a == array).unwrap().1.len() as i64;
            let n = if size != 0 { bytes / size } else { 0 };
            assert!(n * size <= ARRAY_MAX);
            if names[1] == "last-element" {
                assert_eq!(at, (array + (n - 1) * size) & M32);
                seen.insert(n.to_string());
            } else {
                assert!(if n == 0 { at == array } else { array <= at && at < array + n * size });
                // An element, or a byte inside the first, overlapping it.
                if size != 0 && (at - array) % size != 0 {
                    assert!(at - array < size);
                    seen.insert("inside".to_owned());
                } else {
                    seen.insert(if size != 0 { (at - array) / size } else { 0 }.to_string());
                }
            }
        }
        assert!(seen.contains("0") && seen.contains("1"), "{names:?}: {seen:?}");
        if names[1] == "element" {
            assert!(seen.contains("inside"), "{names:?}: {seen:?}");
        }
    }
    // Two elements combine their edge cases: the second, or one inside the first, comes
    // before the other too.
    let (f, enumerated) = made(spec(kinds(&["element", "element", "element-size"], &[], &[])));
    let mut before = HashSet::new();
    for index in 0..enumerated {
        let all = writes(&state(&f, &mut rng, index));
        let (a, b, size) = (at_write(&all, arg_addr(1)), at_write(&all, arg_addr(2)), at_write(&all, arg_addr(3)));
        if b < a {
            before.insert(if a - b < size { "overlapping" } else { "apart" });
        }
    }
    assert_eq!(before, HashSet::from(["overlapping", "apart"]));
}

static BUDGET: AtomicI64 = AtomicI64::new(0);

fn budget_rect(cx: &mut Cx, _: &Kind, _: Option<usize>) -> Result<Val, civ3_gen::harness::GenError> {
    cx.ctx.allocation_limit = Some(BUDGET.load(Ordering::Relaxed));
    Ok(Val::Int(0))
}

// A kind that sets an allocation budget starts in the game's initialized thread: its budget
// fails neither _getptd nor TlsSetValue.
#[test]
fn explicit_allocation_budget_has_a_ready_thread() {
    let reg: &'static Registry = Box::leak(Box::new(Registry::new(vec![Module {
        name: "ui",
        kinds: vec![KindDecl::new("engine-rect", 8)],
        value: Some(budget_rect),
        ..Module::default()
    }])));
    for limit in [0, 1, 3, M32] {
        BUDGET.store(limit, Ordering::Relaxed);
        let mut s = spec(vec![(Where::Reg("eax"), Kind::new("engine-rect", "engine-rect"))]);
        s.thread = true;
        let (fill, _) = make_args(reg, s);
        for index in [0, THREAD_EDGES, THREAD_STATES - 1, THREAD_STATES + 7] {
            let st = state(&fill, &mut Random::from_int(27), index);
            let all = writes(&st);
            assert_eq!(at_write(&all, ALLOC_LEFT), limit);
            assert_ne!(at_write(&all, TLS), 0);
            assert_eq!(at_write(&all, TLS_FAILS), 0);
        }
    }
}

// What CompiledImports' programs asked of a generator's objects once its modules loaded:
// a map world's object is a Sparse of the tiles its size gives.
#[test]
fn map_world_object_counts_its_tiles() {
    let mut rng = Random::from_int(1);
    let mut lay = Layout::new(false, false);
    let mut st = State::default();
    let tile = civ3_gen_world::world::TILE.size;
    let places = HashMap::from([("dummy_tile".to_owned(), lay.place(&mut rng, tile, 0).unwrap())]);
    let mut names: Vec<&str> = civ3_gen_world::world::TILE_WORLD_SLOTS.iter().map(|(_, n)| *n).collect();
    names.extend(["tile_overlays", "tile_terrain_type", "tile_has_building_guest", "tile_city_owner_guest", "tile_building_owner_guest", "thiscall4", "thiscall1", "thiscall0", "tile_set_terrain", "tile_terrain_rule"]);
    let guests = guests_of(&names);
    let (_, width, height, count) = map_world_object(&mut rng, &mut lay, &mut st, Some(0), &guests, &places, &mut Ctx::default()).unwrap();
    assert_eq!(count, (width >> 1) * height);
    let mut wire = Vec::new();
    st.encode(&mut wire);
    assert!(wire.starts_with(b"S "));
}

fn first_fit_post_wide(cx: &mut Cx, _: &Kind, _: Option<usize>) -> Result<Val, civ3_gen::harness::GenError> {
    let n = 0x100038;
    let from = BIG + 2 * civ3_gen::layout::WIDE_ROOM;
    let a = cx
        .lay
        .first_fit(from, BIG + BIG_SIZE, n, 0)
        .ok_or_else(|| civ3_gen::harness::GenError::NoRoom("no room after wide heap".into()))?;
    cx.lay.push_span((a, a + n));
    Ok(Val::Int(a))
}

#[test]
fn wide_heap_is_disjoint_from_post_wide_room_placements() {
    let reg: &'static Registry = Box::leak(Box::new(Registry::new(vec![Module {
        name: "ui",
        kinds: vec![KindDecl::new("post-wide", 1).wide()],
        value: Some(first_fit_post_wide),
        ..Module::default()
    }])));
    let mut s = spec(vec![(Where::Reg("ecx"), Kind::new("post-wide", "post-wide"))]);
    s.thread = true;
    s.wide = true;
    s.heap_size = 0x40000;
    let (fill, _) = make_args(reg, s);
    let st = state(&fill, &mut Random::from_int(1), 0);
    let all = writes(&st);
    let heap_start = at_write(&all, civ3_gen_stubs::consts::HEAP_START);
    let heap_end = at_write(&all, civ3_gen_stubs::consts::HEAP_END);
    let ecx = st.regs[ECX];
    assert!(
        ecx + 0x100038 <= heap_start - 8 || ecx >= heap_end,
        "post-wide placement [{ecx:#x}..{:#x}) overlaps heap [{:#x}..{heap_end:#x})",
        ecx + 0x100038,
        heap_start - 8,
    );
}
