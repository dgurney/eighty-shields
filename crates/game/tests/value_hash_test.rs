//! Tests object registration, field dispatch, and value-hash walks for each
//! game object type against the expected dumps in `value_hash_test/`.
//!
//! Each fixture in `value_hash_test/` captures the expected walk of an object
//! built from its constructor with all listed fields zeroed (except vtables
//! set by constructors) and the test fields below populated; its last line
//! holds the walk's hash and its count of unwalked markers. The objects hold
//! no game install data.

use civ3_base::hash::{Hasher, ObjectKey};
use civ3_base::{Arena, F32, FixedString, Handle, Vtable, original_offset, vtable};
use civ3_engine::animation::AnimationObject;
use civ3_engine::state::EngineState;
use civ3_game::biq;
use civ3_game::city::{BuildingEntry, Citizen, City, CityWalk};
use civ3_game::engine::dataio::{BlockBound, BlockOwner};
use civ3_game::id_list::IdSlot;
use civ3_game::int_vector::IntVector;
use civ3_game::map::{Map, Tile};
use civ3_game::player::{Player, PlayerHashBucket, TripleList, TripleNode};
use civ3_game::replay::{ListNode, ReplayArenas, ReplayEntry, ReplayTurn};
use civ3_game::state::value_hash::{first_difference, value_hash};
use civ3_game::state::{GameState, WalkCounts};
use civ3_game::trade_net::PathStep;
use civ3_game::unit::{TileUnitSlot, Unit};

fn state() -> (Box<EngineState>, Box<GameState>) {
	let mut es = Box::new(EngineState::new());
	let gs = GameState::new(&mut es);
	(es, gs)
}

fn checkpoint(gs: &GameState, es: &EngineState) -> u64 {
	value_hash(gs, es, None).hash
}

fn text<const N: usize>(s: &[u8]) -> FixedString<N> {
	let mut t = FixedString::new();
	t.assign_truncated(s);
	t
}

fn f32_bits(bits: u32) -> F32 {
	F32::from_stored(bits)
}

// A handle that names nothing the walk registers.
fn loose<T>(index: u32) -> Handle<T> {
	Handle::from_parts(0x4000_0000 + index, 0)
}

fn within<T: 'static>(object: Handle<T>, offset: u32) -> Option<BlockBound> {
	Some(BlockBound {
		owner: BlockOwner::object(object),
		offset,
	})
}

fn global(symbol: u32, offset: u32) -> Option<BlockBound> {
	Some(BlockBound {
		owner: BlockOwner::Global(symbol),
		offset,
	})
}

fn intvector(items: &[i32], last: u32) -> IntVector {
	IntVector {
		allocator: 0,
		first: Some(items.to_vec()),
		last,
		end: items.len() as u32,
	}
}

// The walk of `f` against its recorded dump: the text line by line, then the
// hash and the count of markers for what it could not see.
fn compare(expected: &str, f: impl FnOnce(&mut Hasher<'_>)) {
	let mut out = Vec::new();
	let (hash, elsewhere) = {
		let mut h = Hasher::with_dump(&mut out);
		f(&mut h);
		(h.value(), h.elsewhere())
	};
	let (dump, last) = expected
		.trim_end_matches('\n')
		.rsplit_once('\n')
		.expect("a dump and its hash");
	let mut dump = dump.as_bytes().to_vec();
	dump.push(b'\n');
	// The dumps' NaNs are x86's text of the stored bits; ARM64 prints a
	// float's value in arithmetic, whose NaN has the other sign.
	if cfg!(target_arch = "aarch64") {
		dump = String::from_utf8(dump)
			.unwrap()
			.lines()
			.map(|line| match line.strip_suffix(" = -nan") {
				Some(path) => format!("{path} = nan\n"),
				None => match line.strip_suffix(" = nan") {
					Some(path) => format!("{path} = -nan\n"),
					None => format!("{line}\n"),
				},
			})
			.collect::<String>()
			.into_bytes();
	}
	if let Some((line, c, rust)) = first_difference(&dump, &out) {
		panic!(
			"line {line}:\n  expected: {}\n  got:      {}",
			String::from_utf8_lossy(c),
			String::from_utf8_lossy(rust)
		);
	}
	assert_eq!(format!("# {hash:016x} {elsewhere}"), last);
}

fn check_fighter(attacker: bool) {
	let (es, mut gs) = state();
	let a = gs.units.insert(Unit::default());
	let b = gs.units.insert(Unit::default());
	gs.unit_list.reset(&mut gs.deferred_deletions, 2);
	gs.unit_list.last = 0;
	let set = |gs: &mut GameState, unit: Option<Handle<Unit>>| {
		let fighter = &mut gs.scenario.fighter;
		if attacker {
			fighter.attacker = unit;
		} else {
			fighter.defender = unit;
		}
	};
	let slot = |gs: &mut GameState, unit| gs.unit_list.slots.as_mut().unwrap()[0].item = Some(unit);
	slot(&mut gs, a);
	set(&mut gs, None);
	let empty = checkpoint(&gs, &es);
	set(&mut gs, Some(a));
	let registered = checkpoint(&gs, &es);
	// The same id and otherwise identical unit is now b. The old battle
	// record still names a, as after a deferred deletion.
	slot(&mut gs, b);
	let unregistered = checkpoint(&gs, &es);
	set(&mut gs, Some(b));
	let other = checkpoint(&gs, &es);
	set(&mut gs, None);
	assert_eq!(
		registered, unregistered,
		"the battle's unit changed with its registration"
	);
	assert_eq!(
		registered, other,
		"the battle's unit changed with which unit it is"
	);
	assert_ne!(registered, empty, "the battle's unit was ignored");
	assert_eq!(checkpoint(&gs, &es), empty);
}

#[test]
fn the_battles_units_count_only_as_present() {
	check_fighter(true);
	check_fighter(false);
}

#[test]
fn an_animations_art_counts_only_as_present() {
	// release_animation leaves info set, and the art it named may be gone.
	let (es, mut gs) = state();
	let a = gs.units.insert(Unit::default());
	gs.unit_list.reset(&mut gs.deferred_deletions, 2);
	gs.unit_list.last = 0;
	gs.unit_list.slots.as_mut().unwrap()[0].item = Some(a);
	gs.units[a].animation.info = Some(loose(1));
	let reused = checkpoint(&gs, &es);
	gs.units[a].animation.info = Some(loose(2));
	let released = checkpoint(&gs, &es);
	gs.units[a].animation.info = None;
	assert_eq!(reused, released, "the animation's art was followed");
	assert_ne!(released, checkpoint(&gs, &es));
}

#[test]
fn the_kept_search_key_counts_only_a_live_unit() {
	let (es, mut gs) = state();
	let a = gs.units.insert(Unit::default());
	let b = gs.units.insert(Unit::default());
	gs.unit_list.reset(&mut gs.deferred_deletions, 2);
	gs.unit_list.last = 1;
	gs.unit_list.slots.as_mut().unwrap()[0].item = Some(a);
	gs.unit_list.slots.as_mut().unwrap()[1].item = Some(b);
	gs.trade_net.key_unit = Some(a);
	let first = checkpoint(&gs, &es);
	gs.trade_net.key_unit = Some(b);
	let second = checkpoint(&gs, &es);
	gs.unit_list.slots.as_mut().unwrap()[1].item = None;
	// b has lost its slot, but deferred deletion has yet to release it.
	let detached = checkpoint(&gs, &es);
	gs.trade_net.key_unit = Some(loose(3));
	let unknown = checkpoint(&gs, &es);
	gs.trade_net.key_unit = None;
	assert_ne!(first, second, "the key lost its unit's identity");
	assert_eq!(detached, unknown, "the key followed a unit no list holds");
	assert_ne!(detached, checkpoint(&gs, &es));
}

#[test]
fn the_dump_keeps_the_pointer_markers_and_the_hash() {
	// Two arrays without storage: one has no elements, the other promises
	// one the walk cannot read.
	let (es, mut gs) = state();
	let a = gs.units.insert(Unit::default());
	gs.scenario.fighter.attacker = Some(a);
	gs.game.continent_count = 1;
	let mut out = Vec::new();
	let with_dump = value_hash(&gs, &es, Some(&mut out));
	assert_eq!(with_dump, value_hash(&gs, &es, None));
	let dump = String::from_utf8(out).unwrap();
	for line in [
		"game.wonder_cities = empty buffer (null)",
		"game.per_continent = unreadable buffer (null)",
		"scenario.fighter.attacker = present",
	] {
		assert!(dump.lines().any(|l| l == line), "the dump lacks {line}");
	}
}

#[test]
fn the_unit_arts_palettes_have_their_own_symbol() {
	// UnitArt starts at 0x0073da40, and its palettes have their own symbol
	// at 0x0073da44, after its vtable.
	use civ3_base::symbols::globals::{player_palettes, unit_art};
	assert_eq!(
		unit_art + original_offset!(civ3_engine::unit_art::UnitArt, "palettes"),
		player_palettes
	);
}

#[test]
fn the_walk_registers_its_objects_first() {
	let (es, mut gs) = state();
	let tile = gs.tiles.insert(Tile::default());
	gs.scenario.map.tile_count = 1;
	gs.scenario.map.tiles = Some(vec![tile]);
	gs.tiles[tile].io.block_begin = within(tile, original_offset!(Tile, "explored"));
	let unit = gs.units.insert(Unit::default());
	gs.unit_list.reset(&mut gs.deferred_deletions, 4);
	gs.unit_list.last = 3;
	gs.unit_list.slots.as_mut().unwrap()[3].item = Some(unit);
	let city = gs.cities.insert(City::default());
	gs.city_list.reset(&mut gs.deferred_deletions, 2);
	gs.city_list.last = 1;
	gs.city_list.slots.as_mut().unwrap()[1].item = Some(city);
	let citizen = gs.citizens.insert(Citizen::default());
	let citizens = &mut gs.cities[city].citizens;
	citizens.last = 0;
	citizens.capacity = 1;
	citizens.slots = Some(vec![IdSlot {
		next_free: -1,
		item: Some(citizen),
	}]);
	gs.scenario.building_count = 2;
	gs.scenario.buildings = Some(vec![Default::default(), Default::default()]);
	gs.game.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Object {
			kind: std::any::TypeId::of::<biq::building::Building>(),
			index: 1,
			generation: 0,
			key: ObjectKey::place::<biq::building::Building>(1),
		},
		offset: 0x10,
	});
	// A reference that the walk meets before the unit itself.
	gs.scenario.fighter.attacker = Some(unit);
	gs.units[unit].animation.object = Some(AnimationObject::of(unit));
	let mut out = Vec::new();
	value_hash(&gs, &es, Some(&mut out));
	let dump = String::from_utf8(out).unwrap();
	for line in [
		"game.io.block_begin = BLDG[1]+0x10",
		"scenario.map.tiles[0].io.block_begin = tile[0]+0x58",
		"unit_list.slots[3].item = unit[3]+0x1c",
		"units[3].animation.object = unit[3]+0",
		"city_list.slots[1].item = city[1]+0x1c",
		"cities[1].citizens.slots[0].item = citizen[1][0]+0x1c",
		"holdrand = 0x1",
	] {
		assert!(dump.lines().any(|l| l == line), "the dump lacks {line}");
	}
	// The walk's fields in order.
	let mut tops: Vec<&str> = dump
		.lines()
		.map(|l| l.split(['.', ' ', '[']).next().unwrap())
		.collect();
	tops.dedup();
	assert_eq!(
		tops,
		[
			"game",
			"scenario",
			"players",
			"unit_list",
			"units",
			"city_list",
			"cities",
			"tile_units",
			"trade_net",
			"replay",
			"holdrand"
		]
	);
}

#[test]
fn a_unit() {
	let mut units: Arena<Unit> = Arena::new();
	let me = units.insert(Unit::default());
	let u = &mut units[me];
	u.io.vtable = vtable!(unit_vtable);
	u.item_vtable = vtable!(unit_item_vtable);
	u.escorters.io.vtable = vtable!(unit_escorters_vtable);
	u.animation.vtable = vtable!(animation_vtable);
	u.animation.summary_vtable = vtable!(animation_summary_vtable);
	u.animation.list.vtable = vtable!(animation_list_vtable);
	(u.id, u.x, u.y, u.owner, u.r#type, u.status, u.damage) = (7, 10, -3, 2, 5, 0x8000_0001, 1);
	u.name = text(b"Sp\"q\\r\xe9");
	u.path_length = 3;
	u.path[..4].copy_from_slice(&[1, -2, 7, 99]);
	(
		u.unknown_1cc,
		u.screen_rect[0],
		u.captive_race,
		u.captive_type,
	) = (55, 9, -1, -2);
	u.io.block_begin = within(me, original_offset!(Unit, "x"));
	u.io.block_end = within(me, original_offset!(Unit, "leader_kind"));
	u.escorters.ids = intvector(&[5, -1, 9, 0], 2);
	u.escorters.count = 2;
	u.escorters.io.block_begin = within(me, original_offset!(Unit, "escorters.unknown_1c"));
	u.escorters.io.block_end = within(me, original_offset!(Unit, "escorters.count"));
	u.animation.info = Some(loose(1));
	u.animation.object = Some(AnimationObject::of(me));
	u.animation.speed = f32_bits(0xffc0_0000);
	u.animation.idle_countdown = f32_bits(2.5f32.to_bits());
	u.animation.frame = -4;
	u.animation.list.array = Some(Vec::new());
	compare(include_str!("value_hash_test/unit.txt"), |h| {
		h.object(ObjectKey::of(me), "unit", -1, 7);
		h.field("unit", &units[me]);
	});
}

#[test]
fn a_city_and_its_citizens() {
	let mut cities: Arena<City> = Arena::new();
	let mut citizens: Arena<Citizen> = Arena::new();
	let me = cities.insert(City::default());
	let a = citizens.insert(Citizen::default());
	let b = citizens.insert(Citizen::default());
	let c = &mut cities[me];
	c.io.vtable = vtable!(city_vtable);
	c.item_vtable = vtable!(city_item_vtable);
	c.buildings.io.vtable = vtable!(city_buildings_vtable);
	c.citizens.vtable = vtable!(citizens_list_vtable);
	c.ctpg.io.vtable = vtable!(city_ctpg_vtable);
	c.founded.io.vtable = vtable!(date_vtable);
	c.improvements.io.vtable = vtable!(bitmap_vtable);
	c.improvements_too.io.vtable = vtable!(bitmap_vtable);
	c.population.io.vtable = vtable!(city_population_vtable);
	c.animation.vtable = vtable!(animation_vtable);
	c.animation.summary_vtable = vtable!(animation_summary_vtable);
	c.animation.list.vtable = vtable!(animation_list_vtable);
	(c.id, c.x, c.y, c.owner, c.food, c.status) = (4, 3, -5, 1, -2, 0x10);
	c.name = text(b"Ur\x01");
	(c.unknown_29[0], c.teleports, c.old_founding_year) = (7, 3, 9);
	c.io.block_begin = within(me, original_offset!(City, "id"));
	c.io.block_end = within(me, original_offset!(City, "extra_shields"));
	c.buildings.count = 2;
	c.buildings.entries = Some(vec![
		BuildingEntry {
			year: -4000,
			civ: 1,
			culture: 3,
		},
		BuildingEntry {
			year: 0,
			civ: -1,
			culture: 0,
		},
	]);
	c.timer_count = 1;
	c.timer_vector = intvector(&[12, 0], 1);
	(c.founded.year, c.founded.unit) = (-3000, 1);
	c.citizens.slots = Some(vec![
		IdSlot {
			next_free: -1,
			item: Some(a),
		},
		IdSlot {
			next_free: -1,
			item: None,
		},
		IdSlot {
			next_free: -1,
			item: Some(b),
		},
	]);
	(
		c.citizens.capacity,
		c.citizens.last,
		c.citizens.free_head,
		c.citizens.free_count,
	) = (3, 2, 1, 1);
	for (z, index) in [(a, 0), (b, 2)] {
		let z = &mut citizens[z];
		z.io.vtable = vtable!(citizen_vtable);
		z.list_item.vtable = vtable!(citizen_item_vtable);
		(z.index, z.city_id) = (index, 4);
	}
	citizens[a].io.block_begin = within(a, original_offset!(Citizen, "status"));
	citizens[b].io.block_begin = within(me, original_offset!(City, "food"));
	citizens[b].tip = text(b"tip");
	compare(include_str!("value_hash_test/city.txt"), |h| {
		h.object(ObjectKey::of(me), "city", -1, 4);
		h.object(ObjectKey::of(a), "citizen", 4, 0);
		h.object(ObjectKey::of(b), "citizen", 4, 2);
		h.group("cities", |h| {
			h.at(
				4,
				&CityWalk {
					city: &cities[me],
					citizens: &citizens,
				},
			)
		});
	});
}

fn triple_list(nodes: &[[i32; 3]], count: i32, head: bool) -> TripleList {
	let mut list = TripleList {
		vtable: vtable!(triple_list_vtable),
		count,
		..Default::default()
	};
	let handles: Vec<_> = nodes
		.iter()
		.map(|&item| {
			list.nodes.insert(TripleNode {
				item,
				..Default::default()
			})
		})
		.collect();
	for pair in handles.windows(2) {
		list.nodes[pair[0]].next = Some(pair[1]);
	}
	list.head = if head { handles.first().copied() } else { None };
	list.tail = handles.last().copied();
	list
}

#[test]
fn a_player() {
	let mut p = Box::new(Player::default());
	p.io.vtable = vtable!(player_vtable);
	p.culture.io.vtable = vtable!(culture_vtable);
	p.diplomat_espionage.io.vtable = vtable!(espionage_vtable_1);
	p.spy_espionage.io.vtable = vtable!(espionage_vtable_2);
	p.hash.vtable = vtable!(player_hash_vtable);
	p.research_goals.vtable = vtable!(ring_vtable);
	for list in p
		.lists
		.iter_mut()
		.chain(p.hotseat_offers.iter_mut())
		.chain(p.lists_1ed0.iter_mut())
	{
		list.vtable = vtable!(triple_list_vtable);
	}
	p.arrays_allocated = 1;
	p.building_counts = Some(vec![3, -1]);
	p.improvements_ordered = Some(vec![0, 2]);
	p.improvement_weights = Some(vec![-7, 8]);
	p.small_wonder_cities = Some(vec![-1, 4]);
	p.small_wonders_announced = Some(vec![1, 0]);
	p.unit_type_counts = Some(vec![6]);
	p.units_ordered = Some(vec![-1]);
	p.unit_weights = Some(vec![2]);
	p.spaceship_parts = Some(vec![1]);
	let mut traded = vec![0; 96];
	traded[5] = 0xff;
	p.unknown_1614 = Some(traded);
	p.spare_resources = Some(vec![2]);
	p.landmass_count = 2;
	p.unknown_1600 = Some(vec![1, 2]);
	p.unknown_1604 = Some(vec![-3, 4]);
	p.unknown_1608 = Some(vec![5, -6]);
	p.unknown_160c = Some(vec![7, 8]);
	// Not one of the game's objects: its block resolves to nothing.
	p.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Frame,
		offset: original_offset!(Player, "landmass_count"),
	});
	let nodes = [[1, -2, 3], [4, 5, -6]];
	p.lists[3] = triple_list(&nodes, 2, true);
	// A head with no count, and a count past the chain.
	p.lists[4] = triple_list(&nodes, 0, true);
	p.lists[5] = triple_list(&nodes, 3, true);
	p.hash.buckets = Some(vec![PlayerHashBucket::default(); 2]);
	(p.hash.count, p.hash.bucket_count, p.hash.mask) = (1, 2, 0x1f);
	p.culture.total = 33;
	compare(include_str!("value_hash_test/player.txt"), |h| {
		h.set_context(WalkCounts {
			building_count: 2,
			unit_type_count: 1,
			resource_count: 1,
			spaceship_part_count: 1,
			tech_count: 1,
			tile_count: 0,
		});
		h.field("player", &*p);
	});
}

#[test]
fn a_map_and_its_tiles() {
	let mut tiles: Arena<Tile> = Arena::new();
	let t0 = tiles.insert(Tile::default());
	let t2 = tiles.insert(Tile::default());
	for t in [t0, t2] {
		tiles[t].vtable = vtable!(tile_vtable);
		tiles[t].io.vtable = vtable!(tile_dataio_vtable);
	}
	let t = &mut tiles[t0];
	t.effect = Some(loose(1));
	(t.unknown_06, t.resource, t.city, t.connected_city[31]) = (5, -1, 4, -1);
	t.io.block_begin = within(t0, original_offset!(Tile, "rivers"));
	t.io.block_end = within(t0, original_offset!(Tile, "unknown_34"));
	let t = &mut tiles[t2];
	(t.flags[1], t.explored, t.seen_overlays[0]) = (0x2200, 0x8000_0000, 0xff);
	t.io.block_begin = within(t0, original_offset!(Tile, "flags"));
	let mut m = Box::new(Map::default());
	m.vtable = vtable!(map_vtable);
	m.world_record.vtable = vtable!(map_io_vtable);
	m.landmasses.vtable = vtable!(landmass_list_vtable);
	m.renderer.surface.surface_vtable.vtable = vtable!(map_renderer_vtable);
	m.tile_count = 3;
	// The table's second tile is null.
	m.tiles = Some(vec![t0, loose(2), t2]);
	(m.width, m.height, m.seed, m.wrap_flags) = (4, 2, -1, 1);
	m.landmass_regions = Some(vec![0]);
	m.continents = Some(Vec::new());
	m.landmasses.slots = Some(vec![
		IdSlot {
			next_free: -1,
			item: Some(loose(3)),
		},
		IdSlot {
			next_free: -1,
			item: None,
		},
	]);
	(m.landmasses.capacity, m.landmasses.last) = (2, 0);
	compare(include_str!("value_hash_test/map.txt"), |h| {
		h.object(ObjectKey::of(t0), "tile", -1, 0);
		h.object(ObjectKey::of(t2), "tile", -1, 2);
		h.group("map", |h| m.visit_in(h, &tiles));
	});
}

fn game_state_game() -> (Box<EngineState>, Box<GameState>) {
	use civ3_base::symbols::globals::game;
	use civ3_game::game::Game;
	let (es, mut gs) = state();
	let g = &mut gs.game;
	g.io.vtable = vtable!(game_vtable);
	g.date.io.vtable = vtable!(date_vtable);
	g.plague.io.vtable = vtable!(plague_vtable);
	g.plague.start.io.vtable = vtable!(date_vtable);
	g.plague.checked.io.vtable = vtable!(date_vtable);
	(g.turn, g.difficulty, g.human_players, g.random.state) = (12, -1, 2, 0xdead_beef);
	g.password = text(b"pw");
	g.io.block_begin = global(game, original_offset!(Game, "save_nonce"));
	g.io.block_end = global(game, original_offset!(Game, "gold_for_capture"));
	g.date.io.block_begin = global(game, original_offset!(Game, "date.text"));
	g.date.io.block_end = global(game, original_offset!(Game, "date.unknown_6c"));
	(g.date.year, g.date.unknown_6c) = (-4000, 77);
	g.plague.start.io.block_begin = global(game, original_offset!(Game, "plague.start.text"));
	g.plague.io.block_begin = global(game, original_offset!(Game, "plague.unknown_1c"));
	g.continent_count = 2;
	g.per_continent = Some(vec![1, -1]);
	g.per_tech_1 = Some(vec![3]);
	g.wonder_cities = Some(vec![-1, 9]);
	g.wonders_built = Some(vec![0, 1]);
	g.building_kinds = Some(vec![4, 5]);
	g.unit_type_kinds = Some(vec![6]);
	g.unit_type_kinds_often = Some(vec![0]);
	g.tech_kinds = Some(vec![-8]);
	(es, gs)
}

fn game_counts(h: &mut Hasher<'_>) {
	h.set_context(WalkCounts {
		building_count: 2,
		unit_type_count: 1,
		tech_count: 1,
		..Default::default()
	});
}

#[test]
fn the_game() {
	let (_es, gs) = game_state_game();
	compare(include_str!("value_hash_test/game.txt"), |h| {
		game_counts(h);
		h.field("game", &gs.game);
	});
}

#[test]
fn the_games_date_with_a_copied_block() {
	// The climate copies a frame's date's block into the game's: its
	// bounds then name nothing the walk can read.
	let (_es, mut gs) = game_state_game();
	gs.game.date.io.block_begin = global(
		civ3_base::symbols::globals::game,
		original_offset!(civ3_game::game::Game, "date.year"),
	);
	compare(include_str!("value_hash_test/game_copied_date.txt"), |h| {
		game_counts(h);
		h.field("game", &gs.game);
	});
}

#[test]
fn the_scenario() {
	use civ3_base::symbols::globals::scenario;
	use civ3_game::scenario::Scenario;
	let (_es, mut gs) = state();
	let s = &mut *gs.scenario;
	s.io.vtable = vtable!(scenario_vtable);
	s.map.vtable = vtable!(map_vtable);
	s.map.world_record.vtable = vtable!(map_io_vtable);
	s.map.landmasses.vtable = vtable!(landmass_list_vtable);
	s.map.renderer.surface.surface_vtable.vtable = vtable!(map_renderer_vtable);
	s.rules.vtable = vtable!(rules_vtable);
	s.rules_kind = 1;
	s.path = text(b"Conquests\\Scenarios\\x");
	s.building_count = 2;
	let mut buildings = vec![biq::building::Building::default(); 2];
	buildings[1].cost = 30;
	s.buildings = Some(buildings);
	s.government_count = 1;
	let mut government = biq::government::Government {
		vtable: vtable!(government_vtable),
		relation_count: 2,
		..Default::default()
	};
	government.relations = Some(vec![
		biq::government::GovernmentRelation {
			unknown_0: 1,
			bribery_modifier: 2,
			resistance_modifier: 3,
		},
		biq::government::GovernmentRelation {
			unknown_0: -1,
			bribery_modifier: -2,
			resistance_modifier: -3,
		},
	]);
	s.governments = Some(vec![government]);
	s.civilization_count = 1;
	let mut civ = biq::civilization::Civilization {
		vtable: vtable!(civilization_vtable),
		city_name_count: 2,
		scientific_leader_count: 1,
		..Default::default()
	};
	civ.city_names = Some(vec![
		biq::civilization::CityName { text: text(b"Ur") },
		Default::default(),
	]);
	civ.scientific_leaders = Some(vec![Default::default()]);
	s.civilizations = Some(vec![civ]);
	s.leader_count = 1;
	let mut leader = biq::leader::Leader {
		start_unit_count: 1,
		start_tech_count: 0,
		..Default::default()
	};
	leader.start_units = Some(vec![biq::leader::StartUnit {
		count: 2,
		unit_type: 7,
	}]);
	leader.start_techs = Some(vec![0]);
	s.leaders = Some(vec![leader]);
	s.terrain_count = 1;
	let mut terrain = biq::terrain::Terrain {
		resource_count: 9,
		..Default::default()
	};
	terrain.resource_bits = Some(vec![0x81, 0x01]);
	s.terrains = Some(vec![terrain]);
	// A count below 0 reads none of what the array holds.
	s.rules.spaceship_part_count = -1;
	s.rules.spaceship_parts = Some(Vec::new());
	s.rules.culture_level_count = 1;
	s.rules.culture_level_names = Some(vec![Default::default()]);
	s.game_setup.playable_civ_count = 2;
	s.game_setup.playable_civs = Some(vec![1, 2]);
	// More records counted than the table holds.
	s.tech_count = 3;
	s.techs = Some(vec![Default::default()]);
	s.unit_type_count = 1;
	s.unit_types = Some(vec![Default::default()]);
	s.era_count = -1;
	s.flavors = Some(Box::default());
	s.fighter.attacker = Some(loose(1));
	s.fighter.attacker_x = -1;
	s.io.block_begin = global(scenario, original_offset!(Scenario, "biq_size"));
	s.io.block_end = global(scenario, original_offset!(Scenario, "file"));
	compare(include_str!("value_hash_test/scenario.txt"), |h| {
		h.group("scenario", |h| gs.scenario.visit_in(h, &gs.tiles));
	});
}

#[test]
fn the_trade_network() {
	let (_es, mut gs) = state();
	let u = gs.units.insert(Unit::default());
	let t = &mut gs.trade_net;
	t.vtable = vtable!(trade_net_vtable);
	t.key_unit = Some(u);
	(t.key_x, t.key_y, t.key_player) = (3, -4, 2);
	t.kept_count = 1;
	t.kept_steps = Some(vec![
		PathStep {
			flags: 1,
			cost: 2,
			estimate: 3,
			link: 4,
			next: 5,
		},
		PathStep::default(),
	]);
	t.kept_frontier = Some(vec![PathStep::default(); 2]);
	// A search's working storage, which the walk leaves out.
	t.per_tile = Some(vec![0; 2]);
	t.count = 9;
	t.connections.0[0][1] = 5;
	t.connections.0[3][4] = -1;
	compare(include_str!("value_hash_test/trade_net.txt"), |h| {
		h.set_context(WalkCounts {
			tile_count: 2,
			..Default::default()
		});
		h.object(ObjectKey::of(u), "unit", -1, 12);
		h.field("trade_net", &gs.trade_net);
	});
}

fn chain<T>(nodes: &mut Arena<ListNode<T>>, values: &[Option<Handle<T>>]) -> Handle<ListNode<T>> {
	let head = nodes.insert(ListNode::default());
	let mut prev = head;
	for &value in values {
		let node = nodes.insert(ListNode {
			next: None,
			prev: Some(prev),
			value,
		});
		nodes[prev].next = Some(node);
		prev = node;
	}
	nodes[prev].next = Some(head);
	head
}

#[test]
fn the_replay() {
	let (_es, mut gs) = state();
	let mut e1 = ReplayEntry {
		kind: 5,
		player: 3,
		x: -2,
		y: 7,
		text: Some(b"Hi\\\x7fx\0".to_vec()),
		..Default::default()
	};
	e1.io.vtable = vtable!(replay_entry_vtable);
	// Not one of the game's objects: its block resolves to nothing.
	e1.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Frame,
		offset: 0x1c,
	});
	let e1 = gs.replay_entries.insert(e1);
	let e2 = gs.replay_entries.insert(ReplayEntry::default());
	gs.replay_entries[e2].io.vtable = vtable!(replay_entry_vtable);
	let mut t1 = ReplayTurn {
		turn: 1,
		entries_allocator: 9,
		entry_count: 2,
		..Default::default()
	};
	t1.entries = Some(chain(&mut gs.replay_entry_nodes, &[Some(e1), Some(e2)]));
	let mut t2 = ReplayTurn {
		turn: 2,
		..Default::default()
	};
	t2.entries = Some(chain(&mut gs.replay_entry_nodes, &[]));
	for t in [&mut t1, &mut t2] {
		t.io.vtable = vtable!(replay_turn_vtable);
	}
	let t1 = gs.replay_turns.insert(t1);
	let t2 = gs.replay_turns.insert(t2);
	let r = &mut gs.replay;
	r.io.vtable = vtable!(replay_vtable);
	r.turns = Some(chain(&mut gs.replay_turn_nodes, &[Some(t1), Some(t2)]));
	// One turn more than the list holds.
	(r.turn_count, r.turns_allocator) = (3, 4);
	compare(include_str!("value_hash_test/replay.txt"), |h| {
		h.group("replay", |h| {
			gs.replay.visit_in(
				h,
				ReplayArenas {
					turn_nodes: &gs.replay_turn_nodes,
					entry_nodes: &gs.replay_entry_nodes,
					turns: &gs.replay_turns,
					entries: &gs.replay_entries,
				},
			)
		});
	});
}

#[test]
fn the_tiles_units_and_the_unit_list() {
	let (_es, mut gs) = state();
	let tu = &mut gs.tile_units;
	tu.vtable = vtable!(tile_units_vtable);
	tu.slots = Some(vec![
		TileUnitSlot { next: -1, unit: 3 },
		TileUnitSlot { next: 0, unit: 5 },
	]);
	(tu.capacity, tu.last, tu.no_unit) = (2, 1, -1);
	let u = gs.units.insert(Unit::default());
	let units = &mut gs.unit_list;
	units.vtable = vtable!(unit_id_list_vtable);
	units.slots = Some(vec![
		IdSlot {
			next_free: -1,
			item: Some(u),
		},
		IdSlot {
			next_free: 2,
			item: None,
		},
		// A slot past `last` that holds what the list no longer names.
		IdSlot {
			next_free: -1,
			item: Some(loose(1)),
		},
	]);
	(
		units.capacity,
		units.last,
		units.free_head,
		units.free_count,
	) = (3, 0, 1, 1);
	compare(include_str!("value_hash_test/lists.txt"), |h| {
		h.field("tile_units", &gs.tile_units);
		h.object(ObjectKey::of(u), "unit", -1, 0);
		h.field("unit_list", &gs.unit_list);
	});
}

#[test]
fn a_vtable_hashes_as_its_address() {
	let mut out = Vec::new();
	let mut h = Hasher::with_dump(&mut out);
	h.field("v", &Vtable(0x0066_dcf0));
	drop(h);
	assert_eq!(out, b"v = 0x66dcf0\n");
}
