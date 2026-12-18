//! The scenario editor ranks a start by the full workable area around
//! it. The game also considers which tiles a particular player can work.
use civ3_game::{
	map::{Civ3World, Tile, map::neighbor_offset},
	random::Civ3Random,
	state::{Cx, GameState, scenario},
};

/// An editor map gets the first inland lake on each large landmass in
/// shuffled order, even when it already has irrigable land by fresh water.
pub(super) fn lakes(cx: &mut Cx<'_>) {
	let map = &cx.gs.scenario.map;
	let mut rng = Civ3Random {
		state: (map.seed as u32).wrapping_add(0x7c0),
	};
	for _ in 0..3 {
		rng.step();
	}
	let mut order: Vec<_> = (0..i32::from(map.tile_count)).collect();
	for i in 0..order.len() {
		let next = i + rng.draw((order.len() - i) as u32) as usize;
		order.swap(i, next);
	}
	let mut needs_lake = (0..map.continent_count())
		.map(|i| cx.gs.continents[map.continent(i)].tile_count >= 75)
		.collect::<Vec<_>>();
	for index in order {
		let map = &cx.gs.scenario.map;
		let tile = map.tile_unchecked(index);
		let tile_data = &cx.gs.tiles[tile];
		let wanted = &mut needs_lake[tile_data.continent() as usize];
		if !*wanted || tile_data.rivers() != 0 || tile_data.is_water() {
			continue;
		}
		let coords = map.tile_coords(index, "lake");
		if !Civ3World::is_water_in_radius(cx.gs, coords.x, coords.y, 9) {
			Tile::change_terrain(cx, tile, Tile::COAST, -1, -1);
			*wanted = false;
		}
	}
	Civ3World::find_continents(cx.gs);
}

fn nearby(gs: &GameState, x: i32, y: i32, count: i32) -> impl Iterator<Item = (i32, &Tile)> {
	let map = &gs.scenario.map;
	(0..count).filter_map(move |i| {
		let (dx, dy) = neighbor_offset(i);
		let (tx, ty) = (map.wrap_x(x + dx), map.wrap_y(y + dy));
		map.in_bounds(tx, ty)
			.then(|| (i, &gs.tiles[map.tile_xy(tx, ty)]))
	})
}

pub(super) fn value(gs: &mut GameState, x: i32, y: i32) -> i32 {
	let map = &gs.scenario.map;
	let site = &gs.tiles[map.tile_xy(x, y)];
	// Even a poor site remains available as a last resort on small maps.
	if site.has_satellite()
		|| Civ3World::city_site_blocked(gs, x, y, 0, true) != 0
		|| scenario::terrain(gs, site.base_terrain()).irrigation_bonus == 0
		|| nearby(gs, x, y, 25).any(|(_, t)| t.has_city())
	{
		return 1;
	}
	let fresh = Civ3World::on_lake_or_river(gs, x, y);
	let mut value = if fresh { 1_000_004 } else { 1_000_000 };
	let (mut good, mut strong, mut rich, mut some) = (0, 0, 0, 0);
	let (mut adjacent_land, mut jungle) = (0, 0);
	for (i, t) in nearby(gs, x, y, 21) {
		let kind = t.terrain_type();
		let rule = scenario::terrain(gs, kind);
		let resource = (t.resource() >= 0).then(|| scenario::resource(gs, t.resource()));
		let lake =
			t.is_water() && gs.continents[map.continent(t.continent() as i32)].tile_count <= 20;
		let bonus = kind == Tile::GRASSLAND && t.has_bonus_shield();
		if i > 0 {
			adjacent_land += i32::from(i < 9 && !t.is_water());
			jungle += i32::from(kind == Tile::JUNGLE);
			// Only resources available at the outset count toward a viable
			// food supply. The long-term evaluation below includes all goods.
			let early = resource.filter(|r| r.required_tech == -1);
			if rule.food + i32::from(lake) + early.map_or(0, |r| r.food) > 1 {
				good += 1;
				strong +=
					i32::from(rule.shields > 0 || bonus || early.is_some_and(|r| r.shields > 0));
			}
		}
		if let Some(r) = resource {
			value += if !r.is_tradable() {
				1
			} else if i < 9 {
				4
			} else {
				2
			};
			value += i32::from(r.is_luxury());
		}
		value += i32::from(t.has_river());
		let rule = if i == 0 && t.terrain_after_worker_job(gs) != -1 {
			scenario::terrain(gs, t.base_terrain())
		} else {
			rule
		};
		let food = if i == 0 {
			2
		} else {
			rule.food
				+ rule.irrigation_bonus
				+ resource.map_or(0, |r| r.food)
				+ i32::from(t.is_water())
		};
		let shields = rule.shields
			+ rule.mining_bonus
			+ resource.map_or(0, |r| r.shields)
			+ i32::from(t.is_water() && !lake || bonus);
		let commerce =
			rule.commerce + rule.road_bonus + resource.map_or(0, |r| r.commerce + rule.road_bonus);
		let rating = if food > 2 && shields > 0 {
			value += 2;
			5
		} else if food > 2 && commerce > 0 {
			value += 1;
			4
		} else if food > 1 && (shields > 0 || commerce > 0) {
			rich += 1;
			3
		} else if food > 0 && (shields > 0 || commerce > 0) {
			some += 1;
			2
		} else if food > 0 {
			1
		} else {
			value -= 1;
			0
		};
		if i == 0 {
			value += rating;
		}
	}
	if good == 0 {
		return 1;
	}
	value = (value + rich / 2 + some / 3) / (9 - adjacent_land);
	if !nearby(gs, x, y, 45)
		.any(|(_, t)| t.resource() >= 0 && scenario::resource(gs, t.resource()).is_luxury())
	{
		value /= 16;
	}
	value /= jungle * 32 / 20 + 1;
	if good == 1 {
		value /= 64;
	}
	if strong < 2 {
		value /= 128;
	}
	if !fresh {
		value /= if Civ3World::is_river_in_radius(gs, x, y, 45)
			|| Civ3World::is_lake_in_radius(gs, x, y, 77)
		{
			256
		} else {
			512
		};
	}
	value /= match site.terrain_type() {
		Tile::JUNGLE => 1024,
		Tile::DESERT => 2048,
		Tile::TUNDRA => 4096,
		_ => 1,
	};
	value.max(1)
}
