//! Tests object registration, field dispatch, and value-hash walks for each
//! game object type against the expected dumps in `value_hash_test/`.
//!
//! Each fixture in `value_hash_test/` captures the expected walk of an object
//! built from its constructor with all listed fields zeroed (except vtables
//! set by constructors) and the test fields below populated; its last line
//! holds the walk's hash and its count of unwalked markers. The objects hold
//! no game install data.

use civ3_base::hash::{Hasher, ObjectKey};
use civ3_base::{Arena, F32, FixedString, Handle, original_offset, vtable};
use civ3_engine::animation::AnimationObject;
use civ3_engine::state::EngineState;
use civ3_game::biq;
use civ3_game::city::{BuildingEntry, Citizen, City, CityWalk};
use civ3_game::engine::dataio::{BlockBound, BlockOwner};
use civ3_game::int_vector::IntVector;
use civ3_game::map::{Civ3World, Tile};
use civ3_game::path_manager::PathStep;
use civ3_game::player::{Leader, OfferList, OfferNode, PlayerHashBucket};
use civ3_game::replay::{ListNode, ReplayArenas, ReplayEvent, ReplayTurn};
use civ3_game::state::value_hash::{first_difference, value_hash};
use civ3_game::state::{GameState, WalkCounts};
use civ3_game::trash_array::TrashSlot;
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
	let mut dump = format!("{dump}\n");
	// The dumps' NaNs are x86's text of the stored bits; ARM64 prints a
	// float's value in arithmetic, whose NaN has the other sign.
	if cfg!(target_arch = "aarch64") {
		dump = dump
			.lines()
			.map(|line| match line.strip_suffix(" = -nan") {
				Some(path) => format!("{path} = nan\n"),
				None => match line.strip_suffix(" = nan") {
					Some(path) => format!("{path} = -nan\n"),
					None => format!("{line}\n"),
				},
			})
			.collect();
	}
	let out = String::from_utf8(out).unwrap();
	if let Some((line, c, rust)) = first_difference(&dump, &out) {
		panic!("line {line}:\n  expected: {c}\n  got:      {rust}");
	}
	assert_eq!(format!("# {hash:016x} {elsewhere}"), last);
}

fn check_battle_manager(attacker: bool) {
	let (es, mut gs) = state();
	let a = gs.units.insert(Unit::default());
	let b = gs.units.insert(Unit::default());
	gs.unit_list.reset(&mut gs.deferred_deletions, 2);
	gs.unit_list.last = 0;
	let set = |gs: &mut GameState, unit: Option<Handle<Unit>>| {
		let battle = &mut gs.scenario.battle_manager;
		if attacker {
			battle.attacker = unit;
		} else {
			battle.defender = unit;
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
	check_battle_manager(true);
	check_battle_manager(false);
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
	gs.path_manager.key_unit = Some(a);
	let first = checkpoint(&gs, &es);
	gs.path_manager.key_unit = Some(b);
	let second = checkpoint(&gs, &es);
	gs.unit_list.slots.as_mut().unwrap()[1].item = None;
	// b has lost its slot, but deferred deletion has yet to release it.
	let detached = checkpoint(&gs, &es);
	gs.path_manager.key_unit = Some(loose(3));
	let unknown = checkpoint(&gs, &es);
	gs.path_manager.key_unit = None;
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
	gs.scenario.battle_manager.attacker = Some(a);
	gs.game.continent_count = 1;
	let mut out = Vec::new();
	let with_dump = value_hash(&gs, &es, Some(&mut out));
	assert_eq!(with_dump, value_hash(&gs, &es, None));
	let dump = String::from_utf8(out).unwrap();
	for line in [
		"game.wonder_cities = empty buffer (null)",
		"game.cities_per_continent = unreadable buffer (null)",
		"scenario.battle_manager.attacker = present",
	] {
		assert!(dump.lines().any(|l| l == line), "the dump lacks {line}");
	}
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
	citizens.slots = Some(vec![TrashSlot {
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
	gs.scenario.battle_manager.attacker = Some(unit);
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
			"path_manager",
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
	u.io.vtable = vtable!(UNIT_VTABLE);
	u.item_vtable = vtable!(UNIT_ITEM_VTABLE);
	u.protectors.io.vtable = vtable!(ID_LIST_VTABLE);
	u.animation.vtable = vtable!(ANIMATION_VTABLE);
	u.animation.status.vtable = vtable!(ANIMATION_STATUS_VTABLE);
	u.animation.flags.vtable = vtable!(ANIMATION_FLAGS_VTABLE);
	(u.id, u.x, u.y, u.owner, u.r#type, u.status, u.damage) = (7, 10, -3, 2, 5, 0x8000_0001, 1);
	u.name = text(b"Sp\"q\\r\xe9");
	u.path_length = 3;
	u.path[..4].copy_from_slice(&[1, -2, 7, 99]);
	(
		u.unused_saved_word,
		u.screen_rect[0],
		u.princess_race,
		u.princess_type,
	) = (55, 9, -1, -2);
	u.io.block_begin = within(me, original_offset!(Unit, "x"));
	u.io.block_end = within(me, original_offset!(Unit, "leader_kind"));
	u.protectors.ids = intvector(&[5, -1, 9, 0], 2);
	u.protectors.count = 2;
	u.protectors.io.block_begin = within(me, original_offset!(Unit, "protectors.list_header"));
	u.protectors.io.block_end = within(me, original_offset!(Unit, "protectors.count"));
	u.animation.info = Some(loose(1));
	u.animation.object = Some(AnimationObject::of(me));
	u.animation.speed = f32_bits(0xffc0_0000);
	u.animation.fidget_countdown = f32_bits(2.5f32.to_bits());
	u.animation.frame = -4;
	u.animation.flags.array = Some(Vec::new());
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
	let city = &mut cities[me];
	city.io.vtable = vtable!(CITY_VTABLE);
	city.item_vtable = vtable!(CITY_ITEM_VTABLE);
	city.buildings.io.vtable = vtable!(BUILDING_INFO_VTABLE);
	city.citizens.vtable = vtable!(CITIZEN_TRASH_ARRAY_VTABLE);
	city.plague.io.vtable = vtable!(CITY_PLAGUE_VTABLE);
	city.founded.io.vtable = vtable!(GAME_DATE_VTABLE);
	city.improvements.io.vtable = vtable!(BITMAP_VTABLE);
	city.improvements_too.io.vtable = vtable!(BITMAP_VTABLE);
	city.population.io.vtable = vtable!(POPULATION_DATA_VTABLE);
	city.animation.vtable = vtable!(ANIMATION_VTABLE);
	city.animation.status.vtable = vtable!(ANIMATION_STATUS_VTABLE);
	city.animation.flags.vtable = vtable!(ANIMATION_FLAGS_VTABLE);
	(city.id, city.x, city.y, city.owner, city.food, city.status) = (4, 3, -5, 1, -2, 0x10);
	city.name = text(b"Ur\x01");
	(
		city.owner_padding[0],
		city.teleports,
		city.old_founding_year,
	) = (7, 3, 9);
	city.io.block_begin = within(me, original_offset!(City, "id"));
	city.io.block_end = within(me, original_offset!(City, "extra_shields"));
	city.buildings.count = 2;
	city.buildings.entries = Some(vec![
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
	city.timer_count = 1;
	city.timer_vector = intvector(&[12, 0], 1);
	(city.founded.year, city.founded.unit) = (-3000, 1);
	city.citizens.slots = Some(vec![
		TrashSlot {
			next_free: -1,
			item: Some(a),
		},
		TrashSlot {
			next_free: -1,
			item: None,
		},
		TrashSlot {
			next_free: -1,
			item: Some(b),
		},
	]);
	(
		city.citizens.capacity,
		city.citizens.last,
		city.citizens.free_head,
		city.citizens.free_count,
	) = (3, 2, 1, 1);
	for (z, index) in [(a, 0), (b, 2)] {
		let z = &mut citizens[z];
		z.io.vtable = vtable!(CITIZEN_VTABLE);
		z.list_item.vtable = vtable!(CITIZEN_ITEM_VTABLE);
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

fn offer_list(nodes: &[civ3_game::player::OfferRecord], count: i32, head: bool) -> OfferList {
	let mut list = OfferList {
		vtable: vtable!(OFFER_LIST_VTABLE),
		count,
		..Default::default()
	};
	let handles: Vec<_> = nodes
		.iter()
		.map(|&item| {
			list.nodes.insert(OfferNode {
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
	let mut p = Box::new(Leader::default());
	p.io.vtable = vtable!(LEADER_VTABLE);
	p.culture.io.vtable = vtable!(CULTURE_VTABLE);
	p.diplomat_espionage.io.vtable = vtable!(DIPLOMAT_VTABLE);
	p.spy_espionage.io.vtable = vtable!(SPY_VTABLE);
	p.hash.vtable = vtable!(PLAYER_HASH_VTABLE);
	p.research_goals.vtable = vtable!(TECH_QUEUE_VTABLE);
	for list in p
		.active_deals
		.iter_mut()
		.chain(p.hotseat_their_offers.iter_mut())
		.chain(p.hotseat_our_offers.iter_mut())
	{
		list.vtable = vtable!(OFFER_LIST_VTABLE);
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
	p.resource_trades = Some(traded);
	p.spare_resources = Some(vec![2]);
	p.landmass_count = 2;
	p.landmass_flags = Some(vec![1, 2]);
	p.exploration_flags = Some(vec![-3, 4]);
	p.target_city_by_landmass = Some(vec![5, -6]);
	p.weakest_target_by_landmass = Some(vec![7, 8]);
	// Not one of the game's objects: its block resolves to nothing.
	p.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Frame,
		offset: original_offset!(Leader, "landmass_count"),
	});
	let nodes = [[1, -2, 3], [4, 5, -6]];
	p.active_deals[3] = offer_list(&nodes, 2, true);
	// A head with no count, and a count past the chain.
	p.active_deals[4] = offer_list(&nodes, 0, true);
	p.active_deals[5] = offer_list(&nodes, 3, true);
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
		tiles[t].vtable = vtable!(TILE_VTABLE);
		tiles[t].io.vtable = vtable!(TILE_DATAIO_VTABLE);
	}
	let tile = &mut tiles[t0];
	tile.effect = Some(loose(1));
	(
		tile.territory_padding,
		tile.resource,
		tile.city_index,
		tile.connected_city[31],
	) = (5, -1, 4, -1);
	tile.io.block_begin = within(t0, original_offset!(Tile, "rivers"));
	tile.io.block_end = within(t0, original_offset!(Tile, "volcano_state"));
	let tile = &mut tiles[t2];
	(tile.flags[1], tile.explored, tile.seen_overlays[0]) = (0x2200, 0x8000_0000, 0xff);
	tile.io.block_begin = within(t0, original_offset!(Tile, "flags"));
	let mut m = Box::new(Civ3World::default());
	m.vtable = vtable!(CIV3_WORLD_VTABLE);
	m.world_record.vtable = vtable!(MAP_IO_VTABLE);
	m.landmasses.vtable = vtable!(CONTINENT_TRASH_ARRAY_VTABLE);
	m.renderer.surface.buffer_vtable.vtable = vtable!(CIV3_PAINTER_VTABLE);
	m.tile_count = 3;
	// The table's second tile is null.
	m.tiles = Some(vec![t0, loose(2), t2]);
	(m.width, m.height, m.seed, m.wrap_flags) = (4, 2, -1, 1);
	m.landmass_regions = Some(vec![0]);
	m.continents = Some(Vec::new());
	m.landmasses.slots = Some(vec![
		TrashSlot {
			next_free: -1,
			item: Some(loose(3)),
		},
		TrashSlot {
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
	use civ3_base::symbols::globals::GAME;
	use civ3_game::game::Game;
	let (es, mut gs) = state();
	let game = &mut gs.game;
	game.io.vtable = vtable!(GAME_VTABLE);
	game.date.io.vtable = vtable!(GAME_DATE_VTABLE);
	game.plague.io.vtable = vtable!(PLAGUE_INFO_VTABLE);
	game.plague.start.io.vtable = vtable!(GAME_DATE_VTABLE);
	game.plague.checked.io.vtable = vtable!(GAME_DATE_VTABLE);
	(
		game.turn,
		game.difficulty,
		game.human_players,
		game.random.state,
	) = (12, -1, 2, 0xdead_beef);
	game.password = text(b"pw");
	game.io.block_begin = global(GAME, original_offset!(Game, "save_id"));
	game.io.block_end = global(GAME, original_offset!(Game, "gold_for_capture"));
	game.date.io.block_begin = global(GAME, original_offset!(Game, "date.text"));
	game.date.io.block_end = global(GAME, original_offset!(Game, "date.date_marker"));
	(game.date.year, game.date.date_marker) = (-4000, 77);
	game.plague.start.io.block_begin = global(GAME, original_offset!(Game, "plague.start.text"));
	game.plague.io.block_begin = global(GAME, original_offset!(Game, "plague.record_version"));
	game.continent_count = 2;
	game.cities_per_continent = Some(vec![1, -1]);
	game.players_with_tech = Some(vec![3]);
	game.wonder_cities = Some(vec![-1, 9]);
	game.wonders_built = Some(vec![0, 1]);
	game.building_governor_flags = Some(vec![4, 5]);
	game.unit_governor_flags = Some(vec![6]);
	game.unit_governor_flags_often = Some(vec![0]);
	game.tech_governor_flags = Some(vec![-8]);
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
		civ3_base::symbols::globals::GAME,
		original_offset!(civ3_game::game::Game, "date.year"),
	);
	compare(include_str!("value_hash_test/game_copied_date.txt"), |h| {
		game_counts(h);
		h.field("game", &gs.game);
	});
}

#[test]
fn the_scenario() {
	use civ3_base::symbols::globals::SCENARIO;
	use civ3_game::scenario::Scenario;
	let (_es, mut gs) = state();
	let scenario = &mut *gs.scenario;
	scenario.io.vtable = vtable!(SCENARIO_VTABLE);
	scenario.map.vtable = vtable!(CIV3_WORLD_VTABLE);
	scenario.map.world_record.vtable = vtable!(MAP_IO_VTABLE);
	scenario.map.landmasses.vtable = vtable!(CONTINENT_TRASH_ARRAY_VTABLE);
	scenario.map.renderer.surface.buffer_vtable.vtable = vtable!(CIV3_PAINTER_VTABLE);
	scenario.rules.vtable = vtable!(RULES_VTABLE);
	scenario.rules_kind = 1;
	scenario.path = text(b"Conquests\\Scenarios\\x");
	scenario.building_count = 2;
	let mut buildings = vec![biq::building::Building::default(); 2];
	buildings[1].cost = 30;
	scenario.buildings = Some(buildings);
	scenario.government_count = 1;
	let mut government = biq::government::GovernmentType {
		vtable: vtable!(GOVERNMENT_TYPE_VTABLE),
		relation_count: 2,
		..Default::default()
	};
	government.relations = Some(vec![
		biq::government::GovernmentRelation {
			legacy_can_bribe: 1,
			bribery_modifier: 2,
			resistance_modifier: 3,
		},
		biq::government::GovernmentRelation {
			legacy_can_bribe: -1,
			bribery_modifier: -2,
			resistance_modifier: -3,
		},
	]);
	scenario.governments = Some(vec![government]);
	scenario.civilization_count = 1;
	let mut civ = biq::civilization::GameRace {
		vtable: vtable!(GAME_RACE_VTABLE),
		city_name_count: 2,
		scientific_leader_count: 1,
		..Default::default()
	};
	civ.city_names = Some(vec![
		biq::civilization::CityName { text: text(b"Ur") },
		Default::default(),
	]);
	civ.scientific_leaders = Some(vec![Default::default()]);
	scenario.civilizations = Some(vec![civ]);
	scenario.leader_count = 1;
	let mut leader = biq::leader::LeaderInfo {
		start_unit_count: 1,
		start_tech_count: 0,
		..Default::default()
	};
	leader.start_units = Some(vec![biq::leader::StartUnit {
		count: 2,
		unit_type: 7,
	}]);
	leader.start_techs = Some(vec![0]);
	scenario.leaders = Some(vec![leader]);
	scenario.terrain_count = 1;
	let mut terrain = biq::terrain::TerrainInfo {
		resource_count: 9,
		..Default::default()
	};
	terrain.resource_bits = Some(vec![0x81, 0x01]);
	scenario.terrains = Some(vec![terrain]);
	// A count below 0 reads none of what the array holds.
	scenario.rules.spaceship_part_count = -1;
	scenario.rules.spaceship_parts = Some(Vec::new());
	scenario.rules.culture_level_count = 1;
	scenario.rules.culture_level_names = Some(vec![Default::default()]);
	scenario.game_setup.playable_civ_count = 2;
	scenario.game_setup.playable_civs = Some(vec![1, 2]);
	// More records counted than the table holds.
	scenario.tech_count = 3;
	scenario.techs = Some(vec![Default::default()]);
	scenario.unit_type_count = 1;
	scenario.unit_types = Some(vec![Default::default()]);
	scenario.era_count = -1;
	scenario.flavors = Some(Box::default());
	scenario.battle_manager.attacker = Some(loose(1));
	scenario.battle_manager.attacker_x = -1;
	scenario.io.block_begin = global(SCENARIO, original_offset!(Scenario, "biq_size"));
	scenario.io.block_end = global(SCENARIO, original_offset!(Scenario, "file"));
	compare(include_str!("value_hash_test/scenario.txt"), |h| {
		h.group("scenario", |h| gs.scenario.visit_in(h, &gs.tiles));
	});
}

#[test]
fn the_trade_network() {
	let (_es, mut gs) = state();
	let unit = gs.units.insert(Unit::default());
	let t = &mut gs.path_manager;
	t.vtable = vtable!(PATH_MANAGER_VTABLE);
	t.key_unit = Some(unit);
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
	compare(include_str!("value_hash_test/path_manager.txt"), |h| {
		h.set_context(WalkCounts {
			tile_count: 2,
			..Default::default()
		});
		h.object(ObjectKey::of(unit), "unit", -1, 12);
		h.field("path_manager", &gs.path_manager);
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
	let mut e1 = ReplayEvent {
		kind: 5,
		player: 3,
		x: -2,
		y: 7,
		text: Some(b"Hi\\\x7fx\0".to_vec()),
		..Default::default()
	};
	e1.io.vtable = vtable!(REPLAY_EVENT_VTABLE);
	// Not one of the game's objects: its block resolves to nothing.
	e1.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Frame,
		offset: 0x1c,
	});
	let e1 = gs.replay_entries.insert(e1);
	let e2 = gs.replay_entries.insert(ReplayEvent::default());
	gs.replay_entries[e2].io.vtable = vtable!(REPLAY_EVENT_VTABLE);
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
		t.io.vtable = vtable!(REPLAY_TURN_VTABLE);
	}
	let t1 = gs.replay_turns.insert(t1);
	let t2 = gs.replay_turns.insert(t2);
	let r = &mut gs.replay;
	r.io.vtable = vtable!(REPLAY_SYSTEM_VTABLE);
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
	tu.vtable = vtable!(TILE_UNITS_VTABLE);
	tu.slots = Some(vec![
		TileUnitSlot { next: -1, unit: 3 },
		TileUnitSlot { next: 0, unit: 5 },
	]);
	(tu.capacity, tu.last, tu.no_unit) = (2, 1, -1);
	let unit_ref = gs.units.insert(Unit::default());
	let units = &mut gs.unit_list;
	units.vtable = vtable!(UNIT_TRASH_ARRAY_VTABLE);
	units.slots = Some(vec![
		TrashSlot {
			next_free: -1,
			item: Some(unit_ref),
		},
		TrashSlot {
			next_free: 2,
			item: None,
		},
		// A slot past `last` that holds what the list no longer names.
		TrashSlot {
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
		h.object(ObjectKey::of(unit_ref), "unit", -1, 0);
		h.field("unit_list", &gs.unit_list);
	});
}
