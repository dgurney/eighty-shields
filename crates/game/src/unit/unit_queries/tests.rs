//! Tests unit queries against expected outputs in `expected.txt` and
//! `expected_armies.txt` on deterministic pseudo-random worlds. The first world
//! exercises unit types, experience levels, terrains, players, map tiles,
//! standalone units and escorts, great leader names (including non-NUL-terminated
//! fixed fields), and setting/clearing orders. The second world exercises armies
//! and a transport with cargo on tile unit chains.

use std::fmt::Write;

use civ3_base::FixedString;
use civ3_engine::state::EngineState;

use crate::biq::civilization::{GameRace, LeaderName};
use crate::biq::experience::ExperienceLevel;
use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile};
use crate::player::Leader;
use crate::state::{Cx, GameState};
use crate::testing::Headless;
use crate::unit::{DestinationInfo, TileUnitSlot, Unit, UnitRef};

const EXPECTED: &str = include_str!("expected.txt");

/// Deterministic LCG (matching the C runtime) used to populate test worlds.
struct Draw(u32);

impl Draw {
	fn bits(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0
	}
	fn next(&mut self, n: i32) -> i32 {
		((self.bits() >> 16) % n as u32) as i32
	}
}

const TYPES: i32 = 16;
const UNITS: i32 = 24;
const PLAYERS: i32 = 4;
const TERRAINS: i32 = 14;

fn world(es: &mut EngineState) -> (Box<GameState>, Vec<UnitRef>) {
	let mut gs = GameState::new(es);
	let mut rng = Draw(0x1234567);
	let mut unit_types = vec![UnitPrototype::default(); TYPES as usize];
	for r in &mut unit_types {
		r.unit_class = rng.next(3);
		r.abilities = rng.bits() & !(1 << 18);
		r.more_abilities = 0;
		r.attack = rng.next(8);
		r.defence = rng.next(8);
		r.capacity = if rng.next(4) == 0 { rng.next(5) } else { 0 };
		r.movement = 1 + rng.next(3);
		r.hit_point_bonus = rng.next(7) - 4;
		r.shield_cost = 10 * rng.next(40);
		r.ai_strategies = rng.bits();
		let mut a = 0;
		for f in [
			0x1002_0000,
			UnitPrototype::ENSLAVE_ACTION,
			UnitPrototype::STEALTH_ATTACK_ACTION,
			UnitPrototype::TELEPORT_ACTION,
			UnitPrototype::TELEPAD_ACTION,
			0x8000,
		] {
			if rng.next(2) != 0 {
				a |= f;
			}
		}
		r.actions[1] = a;
		for cost in &mut r.ignore_movement_cost {
			*cost = rng.next(2) as u8;
		}
		r.base_type = -1;
	}
	for (t, r) in unit_types.iter_mut().enumerate() {
		r.icon = t as i32;
	}
	let mut experience = vec![ExperienceLevel::default(); 4];
	for e in &mut experience {
		e.base_hit_points = 1 + rng.next(5);
	}
	let mut terrain = vec![TerrainInfo::default(); TERRAINS as usize];
	for t in &mut terrain {
		t.impassable = u8::from(rng.next(4) == 0);
		t.impassable_by_wheeled = rng.next(2) as u8;
	}
	let scenario = &mut gs.scenario;
	scenario.unit_types = Some(unit_types);
	scenario.unit_type_count = TYPES;
	scenario.experience = Some(experience);
	scenario.experience_count = 4;
	scenario.terrains = Some(terrain);
	scenario.rules.road_movement_rate = 3;
	scenario.rules.fortification_defence_bonus = 25 + rng.next(50);
	for player in 0..PLAYERS as usize {
		let pl = &mut gs.players[player];
		pl.race = player as i32;
		pl.id = player as i32;
		for other in 0..PLAYERS as usize {
			pl.contact[other] = rng.bits();
			pl.at_war[other] = rng.next(2) as u8;
		}
	}
	gs.game.human_players = rng.bits() & 0xf;
	let mut tiles = Vec::new();
	for _ in 0..32 {
		let r#type = rng.next(14) as u32;
		let base = rng.next(14) as u32;
		let tile = Tile {
			flags: [0, r#type << 12 | base << 8, 0],
			sight_mask: rng.bits(),
			..Tile::default()
		};
		tiles.push(gs.tiles.insert(tile));
	}
	let map = &mut gs.scenario.map;
	map.width = 8;
	map.height = 8;
	map.tile_count = 32;
	map.tiles = Some(tiles);
	let mut all = Vec::new();
	for id in 0..UNITS {
		let unit_ref = gs.units.insert(Unit::default());
		gs.units[unit_ref] = Unit::new(es, unit_ref);
		all.push(unit_ref);
		let r#type = rng.next(TYPES);
		let mut owner = rng.next(PLAYERS);
		if gs.scenario.unit_types.as_ref().unwrap()[r#type as usize].unit_class
			== UnitPrototype::SEA
		{
			owner = 0;
		}
		let unit = &mut gs.units[unit_ref];
		unit.id = id;
		unit.r#type = r#type;
		unit.owner = owner;
		unit.x = rng.next(8);
		unit.y = rng.next(8);
		unit.orders = [0, 1, 0xf, 0x10, 0x1c][rng.next(5) as usize];
		unit.damage = rng.next(6);
		unit.moves_used = rng.next(12) - 2;
		unit.experience = rng.next(4);
		unit.charmed = rng.next(2) as u8;
		unit.automated = u8::from(rng.next(3) == 0);
		unit.stack_move = u8::from(rng.next(4) == 0);
		unit.leader_kind = rng.next(4);
		unit.status = rng.bits() & 0x1ff;
		unit.container = -1;
		unit.protected_unit_id = -1;
		unit.battle.enemy_id = rng.next(25) - 1;
		gs.unit_list.put(&mut gs.deferred_deletions, id, unit_ref);
		if id > 0 && rng.next(3) == 0 {
			let e = rng.next(id);
			gs.units[all[e as usize]].protectors.add_id(id);
			gs.units[unit_ref].protected_unit_id = e;
		}
	}
	(gs, all)
}

#[test]
fn unit_queries_match_expected() {
	let mut es = EngineState::new();
	let (mut gs, all) = world(&mut es);
	let mut out = String::new();
	for t in 0..TYPES {
		let mmp = gs.scenario.unit_types.as_ref().unwrap()[t as usize].max_move_points(&gs, 0);
		writeln!(out, "type {t} {mmp}").unwrap();
	}
	for id in 0..UNITS {
		let unit_ref = all[id as usize];
		let gs = &mut *gs;
		let (mut has, mut ign, mut imp, mut mil, mut esc) = (0u32, 0u32, 0u32, 0u32, 0u32);
		for k in 0..32 {
			if Unit::has_ability(gs, unit_ref, k) {
				has |= 1 << k;
			}
		}
		for k in 0..TERRAINS {
			if Unit::ignores_movement_cost(gs, unit_ref, k) != 0 {
				ign |= 1 << k;
			}
			if Unit::terrain_impassable(gs, unit_ref, k) {
				imp |= 1 << k;
			}
		}
		for player in 0..PLAYERS {
			if Unit::owner_on_military_map_of(gs, unit_ref, player) {
				mil |= 1 << player;
			}
		}
		for k in -1..UNITS {
			if gs.units[unit_ref].is_protected_by(k) {
				esc |= 1 << (k + 1);
			}
		}
		let mut walk = String::new();
		let mut cursor = 0;
		let mut e = gs.units[unit_ref].next_protector(&mut cursor, true);
		while e != -1 {
			write!(walk, "{e}@{cursor},").unwrap();
			e = gs.units[unit_ref].next_protector(&mut cursor, false);
		}
		let next = all[((id + 1) % UNITS) as usize];
		let seventh = all[((id + 7) % UNITS) as usize];
		writeln!(
			out,
			"unit {id} has={has:08x} mmp={} mhp={} att={} def={} ml={} move={} leader={} sci={} cost={},{} tele={} \
			 ashore={},{} fort={} escn={},{} walk={walk} esc={esc:08x} ign={ign:04x} imp={imp:04x} cap={} mil={mil:x} \
			 tgt={},{} escd={} army={} at={}",
			Unit::max_move_points(gs, unit_ref),
			Unit::max_hit_points(gs, unit_ref),
			Unit::attack_strength(gs, unit_ref),
			Unit::defence_strength(gs, unit_ref),
			Unit::moves_left(gs, unit_ref),
			i32::from(Unit::can_move(gs, unit_ref)),
			i32::from(Unit::is_leader(gs, unit_ref)),
			i32::from(Unit::is_scientific_leader(gs, unit_ref)),
			Unit::shield_cost(gs, unit_ref, false),
			Unit::shield_cost(gs, unit_ref, true),
			i32::from(Unit::can_teleport_at_all(gs, unit_ref)),
			i32::from(Unit::can_amphibious_assault(gs, unit_ref, false)),
			i32::from(Unit::can_amphibious_assault(gs, unit_ref, true)),
			Unit::fortification_bonus(gs, unit_ref),
			Unit::protector_count(gs, unit_ref, false),
			Unit::protector_count(gs, unit_ref, true),
			Unit::cargo_capacity(gs, unit_ref),
			Unit::ai_assassin_target_value(gs, unit_ref, next),
			Unit::ai_assassin_target_value(gs, unit_ref, seventh),
			gs.units[unit_ref].protected_unit(),
			i32::from(Unit::containing_army(gs, unit_ref).is_some()),
			i32::from(gs.units[unit_ref].is_at(3, 4)),
		)
		.unwrap();
	}
	for id in 0..UNITS {
		let unit_ref = all[id as usize];
		let other = (id % 5 != 0).then(|| all[((id * 7) % UNITS) as usize]);
		let set = Unit::set_enemy(&mut gs, unit_ref, other);
		let got = Unit::enemy(&gs, unit_ref).map_or(-1, |g| gs.units[g].id);
		Unit::skip_turn(&mut gs, unit_ref);
		let unit = &gs.units[unit_ref];
		writeln!(
			out,
			"after {id} set={set} opp={} got={got} used={} status={:x}",
			unit.battle.enemy_id, unit.moves_used, unit.status
		)
		.unwrap();
	}
	let mut civs = vec![GameRace::default(); 4];
	for (p, civ) in civs.iter_mut().enumerate() {
		let (mc, sc) = (3 + p % 2, if p == 3 { 0 } else { 2 });
		let name = |text: String| LeaderName {
			text: FixedString::from_text(text.as_bytes()),
		};
		let mut military: Vec<LeaderName> = (0..mc).map(|k| name(format!("Mil{p}{k}"))).collect();
		if p == 1 {
			military[0].text.chars = [b'X'; 32];
		}
		civ.military_leader_count = mc as i32;
		civ.military_leaders = Some(military);
		let mut scientific: Vec<LeaderName> = (0..sc).map(|k| name(format!("Sci{p}{k}"))).collect();
		if p == 2 {
			scientific[0].text.chars = [b'S'; 32];
		}
		civ.scientific_leader_count = sc;
		civ.scientific_leaders = (sc != 0).then_some(scientific);
		gs.players[p].next_military_leader = ((p + 2) % 3) as i32;
		gs.players[p].next_scientific_leader = (p % 2) as i32;
	}
	gs.scenario.civilizations = Some(civs);
	let mut ui = Headless::default();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	for id in 0..UNITS {
		let unit_ref = all[id as usize];
		let owner = cx.gs.units[unit_ref].owner;
		Leader::name_leader(&mut cx, owner, unit_ref);
		let leader = &cx.gs.players[owner as usize];
		writeln!(
			out,
			"leader {id} name={} next={},{}",
			String::from_utf8_lossy(cx.gs.units[unit_ref].name.view()),
			leader.next_military_leader,
			leader.next_scientific_leader
		)
		.unwrap();
	}
	for id in 0..UNITS {
		let unit_ref = all[id as usize];
		cx.gs.units[unit_ref].has_animation_focus = u8::from(id % 3 == 0);
		if cx.gs.units[unit_ref].orders == Unit::GO_TO {
			continue;
		}
		let unit = &mut cx.gs.units[unit_ref];
		unit.goto_x = 7;
		unit.goto_y = 6;
		unit.path_length = 3;
		unit.job = 4;
		unit.job_progress = 9;
		unit.animation.status.current_animation = 7;
		unit.animation.status.required_animation = 8;
		Unit::set_orders(
			&mut cx,
			unit_ref,
			[0, 1, 0x1f, 0x20, 0x22, 5][(id % 6) as usize],
		);
		let unit = &cx.gs.units[unit_ref];
		writeln!(
			out,
			"state {id} state={} goto={},{} path={} job={},{} anim={},{}",
			unit.orders,
			unit.goto_x,
			unit.goto_y,
			unit.path_length,
			unit.job,
			unit.job_progress,
			unit.animation.status.current_animation,
			unit.animation.status.required_animation
		)
		.unwrap();
	}
	for id in 0..UNITS {
		let unit_ref = all[id as usize];
		if cx.gs.units[unit_ref].orders == Unit::GO_TO || cx.gs.units[unit_ref].stack_move != 0 {
			continue;
		}
		cx.gs.units[unit_ref].ai_target_x = 5;
		cx.gs.units[unit_ref].worker_city_id = 2;
		Unit::ai_wake(&mut cx, unit_ref);
		let unit = &cx.gs.units[unit_ref];
		writeln!(
			out,
			"clear {id} state={} auto={} status={:x} target={},{} city={} escd={}",
			unit.orders,
			unit.automated,
			unit.status,
			unit.ai_target_x,
			unit.ai_target_y,
			unit.worker_city_id,
			unit.protected_unit_id
		)
		.unwrap();
	}
	for id in 0..UNITS {
		let mut walk = String::new();
		let mut cursor = 0;
		let unit = &mut cx.gs.units[all[id as usize]];
		let mut e = unit.next_protector(&mut cursor, true);
		while e != -1 {
			write!(walk, "{e},").unwrap();
			e = unit.next_protector(&mut cursor, false);
		}
		writeln!(out, "protectors {id} ids={walk}").unwrap();
	}
	for (line, (got, want)) in out.lines().zip(EXPECTED.lines()).enumerate() {
		assert_eq!(got, want, "line {}", line + 1);
	}
	assert_eq!(out.lines().count(), EXPECTED.lines().count());
}

const EXPECTED_ARMIES: &str = include_str!("expected_armies.txt");

/// Builds a second test world with multi-type armies, a loaded transport on
/// growing tile unit chains (initial capacity 8), and an east-west wrapping map
/// with land, water, landmasses, and territory to test tile chain walks, 25-tile
/// sight, per-player visibility, amphibious unloading, neighbour ownership, and
/// corner base terrains.
fn army_world(es: &mut EngineState) -> (Box<GameState>, Vec<UnitRef>) {
	const ARMY_TYPES: i32 = 10;
	let mut gs = GameState::new(es);
	let mut rng = Draw(0x2468ace);
	let mut unit_types = vec![UnitPrototype::default(); ARMY_TYPES as usize];
	for (t, r) in unit_types.iter_mut().enumerate() {
		let abilities = rng.bits() & !(1 << 18);
		r.abilities = if t == 6 || t == 7 {
			abilities | 1 << 18
		} else {
			abilities
		};
		r.unit_class = if t == 8 {
			UnitPrototype::SEA
		} else {
			UnitPrototype::LAND
		};
		r.attack = rng.next(8);
		r.defence = rng.next(8);
		r.capacity = if t == 8 || t == 6 || t == 7 { 3 } else { 0 };
		r.movement = 1 + rng.next(3);
		r.hit_point_bonus = rng.next(4);
		r.shield_cost = 10 * rng.next(40);
		r.ai_strategies = rng.bits();
		for cost in &mut r.ignore_movement_cost {
			*cost = rng.next(2) as u8;
		}
		r.base_type = -1;
	}
	let mut experience = vec![ExperienceLevel::default(); 4];
	for e in &mut experience {
		e.base_hit_points = 1 + rng.next(5);
	}
	let mut terrain = vec![TerrainInfo::default(); TERRAINS as usize];
	for t in &mut terrain {
		t.impassable = u8::from(rng.next(5) == 0);
		t.impassable_by_wheeled = rng.next(2) as u8;
	}
	let scenario = &mut gs.scenario;
	scenario.unit_types = Some(unit_types);
	scenario.unit_type_count = ARMY_TYPES;
	scenario.experience = Some(experience);
	scenario.experience_count = 4;
	scenario.terrains = Some(terrain);
	scenario.terrain_count = TERRAINS;
	scenario.rules.road_movement_rate = 3;
	scenario.rules.fortification_defence_bonus = 50;
	for player in 0..PLAYERS as usize {
		let pl = &mut gs.players[player];
		pl.race = player as i32;
		pl.id = player as i32;
		for other in 0..PLAYERS as usize {
			pl.contact[other] = rng.bits();
			pl.at_war[other] = rng.next(2) as u8;
		}
	}
	let dummy = gs.dummy_tile;
	Tile::construct(&mut gs, dummy);
	let mut tiles = Vec::new();
	for _ in 0..32 {
		let tile = gs.tiles.insert(Tile::default());
		Tile::construct(&mut gs, tile);
		let r#type = rng.next(14) as u32;
		let base = rng.next(14) as u32;
		let tile_data = &mut gs.tiles[tile];
		tile_data.flags[Tile::TERRAIN] = r#type << 12 | base << 8;
		tile_data.continent = rng.next(3) as i16;
		tile_data.territory = rng.next(4) as u8;
		tile_data.sight_mask = rng.bits();
		tile_data.stack_index = -1;
		tiles.push(tile);
	}
	let map = &mut gs.scenario.map;
	map.width = 8;
	map.height = 8;
	map.wrap_flags = Civ3World::WRAPS_X;
	map.tile_count = 32;
	map.tiles = Some(tiles);
	let list = &mut gs.tile_units;
	list.capacity = 8;
	list.slots = Some(vec![TileUnitSlot { next: -1, unit: 0 }; 8]);
	list.free_head = -1;
	list.free_count = 0;
	list.last = -1;
	list.no_unit = -1;
	let mut all: Vec<UnitRef> = Vec::new();
	for id in 0..30 {
		let unit_ref = gs.units.insert(Unit::default());
		gs.units[unit_ref] = Unit::new(es, unit_ref);
		let r#type = rng.next(ARMY_TYPES);
		let class = gs.scenario.unit_types.as_ref().unwrap()[r#type as usize].unit_class;
		let owner = if class == UnitPrototype::SEA {
			0
		} else {
			rng.next(PLAYERS)
		};
		let unit = &mut gs.units[unit_ref];
		unit.id = id;
		unit.r#type = r#type;
		unit.owner = owner;
		unit.x = rng.next(8);
		unit.y = rng.next(8);
		unit.orders = [0, 1, 0xf][rng.next(3) as usize];
		unit.damage = rng.next(6);
		unit.moves_used = rng.next(12) - 2;
		unit.experience = rng.next(4);
		unit.charmed = rng.next(2) as u8;
		unit.status = rng.bits() & 0x1ff;
		unit.container = -1;
		unit.protected_unit_id = -1;
		let land = class == UnitPrototype::LAND && r#type != 6 && r#type != 7;
		if land && rng.next(2) == 0 {
			for (c, &holder) in all.iter().enumerate() {
				let h = &gs.units[holder];
				let army = h.r#type == 6 || h.r#type == 7;
				if (army && h.owner == owner) || (h.r#type == 8 && owner == 0) {
					let (hx, hy) = (h.x, h.y);
					let unit = &mut gs.units[unit_ref];
					unit.container = c as i32;
					unit.x = hx;
					unit.y = hy;
					break;
				}
			}
		}
		all.push(unit_ref);
		gs.unit_list.put(&mut gs.deferred_deletions, id, unit_ref);
		let (x, y) = (gs.units[unit_ref].x, gs.units[unit_ref].y);
		let t = gs.scenario.map.tile_at(&gs, x, y);
		Unit::enter(&mut gs, unit_ref, t);
	}
	(gs, all)
}

#[test]
fn army_queries_match_expected() {
	let mut es = EngineState::new();
	let (mut gs, all) = army_world(&mut es);
	let gs = &mut *gs;
	let mut out = String::new();
	let list = &gs.tile_units;
	writeln!(
		out,
		"list free={} count={} last={} capacity={}",
		list.free_head, list.free_count, list.last, list.capacity
	)
	.unwrap();
	for (k, &t) in gs.scenario.map.tiles.as_ref().unwrap().iter().enumerate() {
		writeln!(out, "tile {k} unit={}", gs.tiles[t].stack_index).unwrap();
	}
	for (id, &u) in all.iter().enumerate() {
		let (mut has, mut ign, mut imp, mut see, mut vis, mut ashore) =
			(0u32, 0u32, 0u32, 0u32, 0u32, 0u32);
		for k in 0..32 {
			if Unit::has_ability(gs, u, k) {
				has |= 1 << k;
			}
		}
		for k in 0..TERRAINS {
			if Unit::ignores_movement_cost(gs, u, k) != 0 {
				ign |= 1 << k;
			}
			if Unit::terrain_impassable(gs, u, k) {
				imp |= 1 << k;
			}
		}
		let (ux, uy) = (gs.units[u].x, gs.units[u].y);
		for k in 0..25 {
			let (dx, dy) = neighbor_offset(k);
			if Unit::can_see_tile(gs, u, ux + dx, uy + dy) {
				see |= 1 << k;
			}
		}
		for p in -1..PLAYERS {
			if Unit::is_visible_to(gs, u, p, 1) {
				vis |= 1 << (p + 1);
			}
		}
		for k in 0..9 {
			let (dx, dy) = neighbor_offset(k);
			if Unit::can_unload_transport(gs, u, ux + dx, uy + dy) {
				ashore |= 1 << k;
			}
		}
		let mut h = DestinationInfo::default();
		let off = i32::from(Unit::destination_info_toward(gs, u, 3, &mut h));
		let army = Unit::has_ability(gs, u, 18);
		let inside = Unit::containing_army(gs, u).map_or(-1, |a| gs.units[a].id);
		writeln!(
			out,
			"unit {id} army={} has={has:08x} mmp={} mhp={} att={} def={} ml={} leader={} bonus={},{} fort={} \
			 in={inside} carried={} ign={ign:04x} imp={imp:04x} ashore={},{} see={see:07x} vis={vis:x} \
			 land={ashore:03x} hold={off}:{},{},{},{},{} cap={}",
			Unit::army_type(gs, u),
			Unit::max_move_points(gs, u),
			Unit::max_hit_points(gs, u),
			Unit::attack_strength(gs, u),
			Unit::defence_strength(gs, u),
			Unit::moves_left(gs, u),
			i32::from(Unit::is_leader(gs, u)),
			Unit::army_bonus(gs, u, false),
			Unit::army_bonus(gs, u, true),
			Unit::fortification_bonus(gs, u),
			Unit::current_cargo(gs, u),
			i32::from(Unit::can_amphibious_assault(gs, u, false)),
			i32::from(Unit::can_amphibious_assault(gs, u, true)),
			h.x,
			h.y,
			h.occupier,
			h.owner,
			h.holder,
			if army { -1 } else { Unit::cargo_capacity(gs, u) },
		)
		.unwrap();
	}
	for y in -1..9 {
		write!(out, "corners {y}").unwrap();
		for x in -1..9 {
			write!(out, " {}", Civ3World::corner_base_terrains(gs, x, y)).unwrap();
		}
		writeln!(out).unwrap();
	}
	for (line, (got, want)) in out.lines().zip(EXPECTED_ARMIES.lines()).enumerate() {
		assert_eq!(got, want, "line {}", line + 1);
	}
	assert_eq!(out.lines().count(), EXPECTED_ARMIES.lines().count());
}
