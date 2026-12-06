//! What map generation places on the finished map, and the map's checks of a
//! site: the resources, the goody huts and the start locations, and where a
//! city, a barbarian camp and a goody hut may be.
//!
//! The steps seed a random generator of their own from the map's seed and
//! draw from it in the original's order. The records the map's lookup (slot
//! 0x8c) finds are named by their index in their section.

use civ3_base::x86::{ftol, wrapping_abs};
use civ3_engine::text::text_helpers::sort_by_values;

use crate::biq::resource::Resource;
use crate::biq::terrain::Terrain;
use crate::map::map::neighbor_offset;
use crate::map::{Map, Tile, TileCoords, TileRef};
use crate::map_placement::site_blocked;
use crate::random::Random;
use crate::state::{Cx, GameState, scenario};

/// A signed halving towards zero (cdq, sub, sar).
fn half_of(v: i32) -> i32 {
	((v as u32).wrapping_sub((v >> 31) as u32) as i32) >> 1
}

// The tiles' methods that the checks ask, through the tile's vtable.
fn landmass_of(gs: &GameState, t: TileRef) -> i32 {
	i32::from(gs.tiles[t].get_landmass())
}

fn resource_of(gs: &GameState, t: TileRef) -> i32 {
	gs.tiles[t].get_resource()
}

/// tile_has_units: a unit's id on it.
fn has_units(gs: &GameState, t: TileRef) -> bool {
	gs.tiles[t].get_unit() != -1
}

fn is_water(gs: &GameState, t: TileRef) -> bool {
	gs.tiles[t].is_water() != 0
}

fn give_resource(gs: &mut GameState, t: TileRef, good: i32) {
	Tile::set_resource(gs, t, good);
}

fn tile_at_xy(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_xy(x, y)
}

/// The map's lookup of the scenario's records (slot 0x8c): the index of the
/// record of an index, none where it has none.
fn record_index(gs: &GameState, tag: u32, index: i32) -> Option<i32> {
	let mut out = None;
	Map::scenario_record(gs, tag, index, Some(&mut out));
	out
}

/// The section's count, the lookup's for an index of -1.
fn record_count(gs: &GameState, tag: u32) -> i32 {
	Map::scenario_record(gs, tag, -1, None) as i32
}

fn resource_rule(gs: &GameState, good: i32) -> Option<&Resource> {
	record_index(gs, good_tag, good).map(|i| scenario::resource(gs, i))
}

fn terrain_index(gs: &GameState, terrain: i32) -> Option<i32> {
	record_index(gs, terrain_tag, terrain)
}

/// The record of a GOOD index the caller has from the section's count.
fn resource_at(gs: &GameState, good: i32) -> &Resource {
	resource_rule(gs, good).expect("a GOOD record of the section's count")
}

/// Whether the terrain's bits allow the resource.
fn allows(terrain: &Terrain, good: i32) -> bool {
	terrain
		.resource_bits
		.as_ref()
		.and_then(|bits| bits.get((good >> 3) as usize))
		.is_some_and(|&byte| u32::from(byte) & (1u32 << (good & 7)) != 0)
}

fn draw(rng: &mut Random, limit: u32) -> i32 {
	rng.draw(limit) & 0xffff
}

/// A tile's place by its index: rows of width / 2 tiles, whose x are even in
/// even rows and odd in odd ones (idiv).
type Place = TileCoords;

/// The place (x + dx, y + dy), wrapped once where the map wraps that way, and
/// whether it is on the map; the original inlines it.
fn neighbor(map: &Map, x: i32, y: i32, dx: i32, dy: i32, to: &mut Place) -> bool {
	let wraps = map.wrap_flags;
	let mut nx = x + dx;
	let mut ny = y + dy;
	if wraps & Map::wraps_x != 0 {
		let width = map.width;
		if nx < 0 {
			nx += width;
		} else if nx >= width {
			nx -= width;
		}
	}
	if wraps & Map::wraps_y != 0 {
		let height = map.height;
		if ny < 0 {
			ny += height;
		} else if ny >= height {
			ny -= height;
		}
	}
	*to = Place { x: nx, y: ny };
	nx >= 0 && nx < map.width && ny >= 0 && ny < map.height
}

/// x wrapped once where the map wraps east to west, inline as the original
/// has it.
fn wrap_x_once(map: &Map, x: i32) -> i32 {
	if map.wrap_flags & Map::wraps_x == 0 {
		return x;
	}
	if x < 0 {
		map.width + x
	} else if x >= map.width {
		x - map.width
	} else {
		x
	}
}

/// The offset of the n-th tile around one (neighbor_offset), through the
/// dwords at dx and dy, which it writes.
fn offset_of(n: i32, dx: &mut i32, dy: &mut i32) -> Place {
	neighbor_offset(n, dx, dy);
	Place { x: *dx, y: *dy }
}

/// The tiles' indices in a block of dwords, shuffled: each in turn swapped
/// with one drawn from it to the last.
fn shuffle(map: &Map, rng: &mut Random, order: &mut [u32]) {
	let count = u32::from(map.tile_count);
	for i in 0..count {
		order[i as usize] = i;
	}
	for i in 0..count {
		let j = draw(rng, count - i) as u32 + i;
		if j == i {
			continue;
		}
		order.swap(i as usize, j as usize);
	}
}

const good_tag: u32 = Resource::tag;
const terrain_tag: u32 = Terrain::tag;
/// The features' bit of a start location, which the checks refuse a site of.
const feature_start: u32 = 1 << 19;
/// The TERR records from this one on (water) count five times in a
/// resource's share of the terrains.
const water_terrains: i32 = 11;
// The landmasses a camp, a start location and a coastal start want: 75
// tiles, or 37 in the passes from the third; a sea of more than 20.
const camp_landmass: i32 = 75;
const start_landmass: i32 = 75;
const small_start_landmass: i32 = 37;
const coastal_sea: i32 = 20;

/// The resources' step's state: the generator, the order of the tiles, and
/// the resources placed, of every kind.
struct Resources {
	rng: Random,
	dx: i32,
	dy: i32,
	dx2: i32,
	dy2: i32,
	order: Vec<u32>,
	total: i32,
}

impl Resources {
	/// The terrains that the resource may be on, five for each of water.
	fn share(&self, gs: &GameState, good: i32) -> i32 {
		let terrains = record_count(gs, terrain_tag);
		let mut n = 0;
		for t in 0..terrains {
			let Some(rule) = terrain_index(gs, t) else {
				continue;
			};
			if !allows(scenario::terrain(gs, rule), good) {
				continue;
			}
			n += 1;
			if t >= water_terrains {
				n += 4;
			}
		}
		n
	}

	/// The resource's count on the map: its appearance ratio (50 to 100
	/// drawn for 0) of the map's civ_count, in percent; halved for a share
	/// of 1 or less, three quarters for 2 or 3 (the x87's product,
	/// truncated), at least 1, or 2 for a share of 4 and more.
	fn count(&mut self, gs: &GameState, good: i32, n: &mut i32) -> i32 {
		let mut ratio = resource_at(gs, good).appearance_ratio;
		if ratio == 0 {
			let a = draw(&mut self.rng, 26);
			ratio = a + draw(&mut self.rng, 26) + 50;
		}
		let mut k = gs.scenario.map.civ_count * ratio / 100;
		*n = self.share(gs, good);
		if *n == 0 {
			return k;
		}
		let mut least = 1;
		if *n < 4 {
			k = ftol(f64::from(k) * if *n < 2 { 0.5 } else { 0.75 });
		} else {
			least = 2;
		}
		if least > k { least } else { k }
	}

	fn at(&self, gs: &GameState, i: u32) -> Place {
		gs.scenario
			.map
			.tile_coords(self.order[i as usize] as i32, "map_place_resources")
	}

	fn accepts(gs: &mut GameState, x: i32, y: i32, good: i32, early: bool) -> bool {
		Map::resource_site_ok(
			gs,
			(x as u32 & 0xffff) as i32,
			(y as u32 & 0xffff) as i32,
			good,
			u8::from(early),
		) != 0
	}

	fn put(&mut self, gs: &mut GameState, x: i32, y: i32, good: i32) {
		let t = tile_at_xy(gs, x, y);
		give_resource(gs, t, good);
		let counts = gs
			.scenario
			.map
			.resource_counts
			.as_mut()
			.expect("the map's resource counts");
		counts[good as usize] += 1;
		self.total += 1;
	}

	/// The first tile in the shuffled order from the first that `wants`, its
	/// place in `p` and its position after it in `i`, which `wants` is given;
	/// false where none does.
	fn scan(
		&self,
		gs: &mut GameState,
		p: &mut Place,
		i: &mut i32,
		wants: &mut dyn FnMut(&mut GameState, Place, i32) -> bool,
	) -> bool {
		*i = 0;
		loop {
			*p = self.at(gs, *i as u32);
			*i += 1;
			if wants(gs, *p, *i) {
				return true;
			}
			if *i >= i32::from(gs.scenario.map.tile_count) {
				return false;
			}
		}
	}

	/// A luxury: its first tile on any landmass, the rest of its rounds on
	/// that one, each round's first tile from the start of the order (the
	/// first two thirds of the order "early" to the site check), and around
	/// it, while a draw of 2 gives 0, the first of the 8 neighbours with
	/// fewer than 3 of the luxury around it that the check accepts. A round
	/// that finds no tile counts as one.
	fn luxury(&mut self, gs: &mut GameState, good: i32, count: i32, landmasses: &mut [i32]) {
		let early_end = ((u32::from(gs.scenario.map.tile_count) & 0xffff) << 1) as i32 / 3;
		let mut placed = 0;
		loop {
			let mut p = Place::default();
			let mut i = 0;
			let want = landmasses[good as usize];
			let found = self.scan(gs, &mut p, &mut i, &mut |gs, q, i| {
				(want == -1 || want == landmass_of(gs, tile_at_xy(gs, q.x, q.y)))
					&& Resources::accepts(gs, q.x, q.y, good, i < early_end)
			});
			if found {
				landmasses[good as usize] = landmass_of(gs, tile_at_xy(gs, p.x, p.y));
				self.put(gs, p.x, p.y, good);
				let cx = (p.x as u32 & 0xffff) as i32;
				let cy = (p.y as u32 & 0xffff) as i32;
				while placed < count && draw(&mut self.rng, 2) == 0 {
					for k in 1..9 {
						let d = offset_of(k, &mut self.dx, &mut self.dy);
						let mut q = Place::default();
						if !neighbor(&gs.scenario.map, cx, cy, d.x, d.y, &mut q) {
							continue;
						}
						let mut same = 0;
						for j in 1..9 {
							let e = offset_of(j, &mut self.dx2, &mut self.dy2);
							let map = &gs.scenario.map;
							let rx = wrap_x_once(map, e.x + q.x);
							let ry = map.wrap_y(e.y + q.y);
							if map.in_bounds(rx, ry)
								&& resource_of(gs, tile_at_xy(gs, rx, ry)) == good
							{
								same += 1;
							}
						}
						if same >= 3
							|| Map::resource_site_ok(gs, q.x, q.y, good, u8::from(i < early_end))
								== 0
						{
							continue;
						}
						self.put(gs, q.x, q.y, good);
						placed += 1;
						break;
					}
				}
			}
			placed += 1;
			if placed >= count {
				break;
			}
		}
	}

	/// A strategic resource: `count` rounds, each the first tile in the
	/// order that the check accepts.
	fn strategic(&mut self, gs: &mut GameState, good: i32, count: i32) {
		let mut left = count;
		while left != 0 {
			let mut p = Place::default();
			let mut i = 0;
			if self.scan(gs, &mut p, &mut i, &mut |gs, q, _| {
				Resources::accepts(gs, q.x, q.y, good, true)
			}) {
				self.put(gs, p.x, p.y, good);
			}
			left -= 1;
		}
	}

	/// A bonus resource: where a draw of 6 (a share of 1 or less), 4 (2 or
	/// 3) or 2 gives 0 or 1, the first tile in the order that the check
	/// accepts.
	fn bonus(&mut self, gs: &mut GameState, good: i32) {
		let n = self.share(gs, good);
		if n == 0 {
			return;
		}
		if draw(
			&mut self.rng,
			if n < 2 {
				6
			} else if n < 4 {
				4
			} else {
				2
			},
		) > 1
		{
			return;
		}
		let mut p = Place::default();
		let mut i = 0;
		if self.scan(gs, &mut p, &mut i, &mut |gs, q, _| {
			Resources::accepts(gs, q.x, q.y, good, true)
		}) {
			self.put(gs, p.x, p.y, good);
		}
	}
}

/// How far apart two places are as the start locations measure it, by their
/// coordinates' low words: the larger of the distances across and down (the
/// short way round where the map wraps) less half of half their sum less the
/// smaller, plus one, each half towards zero.
fn start_distance(map: &Map, x1: i32, y1: i32, x2: i32, y2: i32) -> i32 {
	let across = |a: i32, b: i32, wraps: bool, size: i32| {
		let mut d = wrapping_abs((a & 0xffff) - (b & 0xffff));
		if wraps && d > half_of(size) {
			d = size - d;
		}
		wrapping_abs(d)
	};
	let wraps = map.wrap_flags;
	let dx = across(x1, x2, wraps & Map::wraps_x != 0, map.width);
	let dy = across(y1, y2, wraps & Map::wraps_y != 0, map.height);
	let big = if dx > dy { dx } else { dy };
	let small = if dx < dy { dx } else { dy };
	big - half_of(half_of(dy + dx) - small + 1)
}

impl Map {
	/// The map table at 0x00670120 reaches map_hut_site_ok (0x005f2c60) at
	/// this slot. The original keeps dx in the x argument's slot and dy 4
	/// below the entry esp.
	pub fn hut_site_ok(gs: &GameState, x: i32, y: i32) -> u8 {
		let mut x_slot = x;
		let mut dy = 0;
		let here = tile_at_xy(gs, x, y);
		let tile = &gs.tiles[here];
		if tile.is_water() != 0
			|| tile.has_feature_19() != 0
			|| tile.has_camp(0) != 0
			|| tile.has_city()
			|| tile.has_colony()
			|| has_units(gs, here)
			|| resource_of(gs, here) != -1
		{
			return 0;
		}
		for n in 0..49 {
			let d = offset_of(n, &mut x_slot, &mut dy);
			let mut q = Place::default();
			if neighbor(&gs.scenario.map, x, y, d.x, d.y, &mut q)
				&& gs.tiles[tile_at_xy(gs, q.x, q.y)].has_goody_hut(0) != 0
			{
				return 0;
			}
		}
		1
	}

	/// The map table at 0x00670120 reaches map_resource_site_ok
	/// (0x005f3320) at this slot. The terrain's record gets its bits of the
	/// resources where it has none. A neighbour's resource that names no
	/// GOOD record rules nothing out, where the original reads the lookup's
	/// null.
	pub fn resource_site_ok(gs: &mut GameState, x: i32, y: i32, resource: i32, strict: u8) -> u8 {
		let good = resource;
		let early = strict != 0;
		let mut dx = 0;
		let mut dy = 0;
		let landmass = landmass_of(gs, tile_at_xy(gs, x, y));
		let rule = resource_at(gs, good);
		let (luxury, tradable, strategic) =
			(rule.is_luxury(), rule.is_tradable(), rule.is_strategic());
		if luxury {
			let land = gs.scenario.map.continent(landmass);
			let least = if early {
				start_landmass
			} else {
				small_start_landmass
			};
			if gs.continents[land].tile_count < least {
				return 0;
			}
		}
		let mut result = 0u8;
		let terrain = gs.tiles[tile_at_xy(gs, x, y)].terrain_type();
		let ground = terrain_index(gs, terrain).expect("a TERR record of a tile's terrain");
		if !scenario::terrain(gs, ground).has_resource_bits() {
			let count = record_count(gs, good_tag);
			let terrains = gs
				.scenario
				.terrains
				.as_mut()
				.expect("the scenario's terrains");
			terrains[ground as u32 as usize].set_resource_count(count, 1);
		}
		if !allows(scenario::terrain(gs, ground), good) {
			return result;
		}
		if resource_of(gs, tile_at_xy(gs, x, y)) != -1 {
			return result;
		}
		if gs.tiles[tile_at_xy(gs, x, y)].has_feature_16() != 0 {
			return result;
		}
		let reach = if tradable {
			let map = &gs.scenario.map;
			let k = (half_of(map.width + map.height) / 50).min(4) * 2 + 5;
			k * k
		} else {
			9
		};
		let mut ruled_out = false;
		for n in 1..reach {
			let d = offset_of(n, &mut dx, &mut dy);
			let mut q = Place::default();
			if neighbor(&gs.scenario.map, x, y, d.x, d.y, &mut q)
				&& landmass_of(gs, tile_at_xy(gs, q.x, q.y)) == landmass
			{
				let there = resource_of(gs, tile_at_xy(gs, q.x, q.y));
				if there != -1 {
					if n < 9 {
						ruled_out = there != good || strategic;
					} else if strategic {
						ruled_out = there == good;
					} else if there != good {
						ruled_out = resource_rule(gs, there).is_some_and(Resource::is_luxury);
					}
				}
			}
			if ruled_out {
				return result;
			}
		}
		result = 1;
		if !is_water(gs, tile_at_xy(gs, x, y)) {
			return result;
		}
		// On water, land among the 20 tiles around.
		let mut all_water = true;
		let mut n = 1;
		while n < 21 && all_water {
			let d = offset_of(n, &mut dx, &mut dy);
			let mut q = Place::default();
			if neighbor(&gs.scenario.map, x, y, d.x, d.y, &mut q)
				&& !is_water(gs, tile_at_xy(gs, q.x, q.y))
			{
				all_water = false;
			}
			n += 1;
		}
		u8::from(!all_water)
	}

	/// The reaches are of the map's size, k = (width + height) / 2: no
	/// territory within (2 min(k / 100, 4) + 3)^2 tiles (the tile itself
	/// among them), no camp within (2 min(k / 25, 4) + 5)^2, each division
	/// towards zero.
	pub fn camp_site_ok(gs: &GameState, x: i32, y: i32) -> bool {
		let mut dy = 0;
		let mut dx = 0;
		let map = &gs.scenario.map;
		let here = tile_at_xy(gs, x, y);
		let tile = &gs.tiles[here];
		if tile.is_water() != 0
			|| tile.has_goody_hut(0) != 0
			|| tile.has_feature_19() != 0
			|| tile.has_city()
			|| tile.has_colony()
			|| has_units(gs, here)
		{
			return false;
		}
		if gs.continents[map.continent(landmass_of(gs, here))].tile_count < camp_landmass {
			return false;
		}
		let k = half_of(map.width + map.height);
		let near = (k / 100).min(4) * 2 + 3;
		let far = (k / 25).min(4) * 2 + 5;
		let territory_reach = near * near;
		let camp_reach = far * far;
		for n in 0..camp_reach {
			let d = offset_of(n, &mut dx, &mut dy);
			let mut q = Place::default();
			if !neighbor(map, x, y, d.x, d.y, &mut q) {
				continue;
			}
			if n < territory_reach && gs.tiles[tile_at_xy(gs, q.x, q.y)].get_territory() != 0 {
				return false;
			}
			if gs.tiles[tile_at_xy(gs, q.x, q.y)].has_camp(0) != 0 {
				return false;
			}
		}
		true
	}

	/// What keeps a city off (x, y): a city there (with `check_city`),
	/// another's building or a camp; the terrain's TERR record's ban of
	/// cities; a city next to it.
	pub fn city_site_blocked(gs: &GameState, x: i32, y: i32, player: i32, check_city: bool) -> i32 {
		let mut dx = x;
		let mut dy = 0;
		let here = tile_at_xy(gs, x, y);
		let tile = &gs.tiles[here];
		if check_city && tile.has_city() {
			return site_blocked::site_taken;
		}
		if tile.has_building() != 0 && tile.building_owner(gs) != player {
			return site_blocked::site_taken;
		}
		if tile.has_camp(0) != 0 {
			return site_blocked::site_taken;
		}
		let terrain = tile.terrain_type();
		let rule = terrain_index(gs, terrain).expect("a TERR record of a tile's terrain");
		if scenario::terrain(gs, rule).allow_cities == 0 {
			return if tile.is_water() != 0 {
				site_blocked::site_water
			} else {
				site_blocked::site_terrain
			};
		}
		for n in 1..9 {
			let d = offset_of(n, &mut dx, &mut dy);
			let mut q = Place::default();
			if neighbor(&gs.scenario.map, x, y, d.x, d.y, &mut q)
				&& gs.tiles[tile_at_xy(gs, q.x, q.y)].has_city()
			{
				return site_blocked::site_next_to_city;
			}
		}
		site_blocked::site_open
	}

	/// 0x005f21b0
	pub fn place_huts(cx: &mut Cx<'_>, multiplier: i32) {
		let mut rng = Random {
			state: cx
				.gs
				.scenario
				.map
				.seed
				.wrapping_add(0x8ace)
				.wrapping_mul(multiplier) as u32,
		};
		if cx.gs.scenario.map.world.barbarian_activity == -1 {
			return;
		}
		for _ in 0..i32::from(cx.gs.scenario.map.tile_count >> 5) {
			let index = draw(&mut rng, u32::from(cx.gs.scenario.map.tile_count)) as u32;
			let p = cx
				.gs
				.scenario
				.map
				.tile_coords(index as i32, "map_place_huts");
			if Map::hut_site_ok(
				cx.gs,
				(p.x as u32 & 0xffff) as i32,
				(p.y as u32 & 0xffff) as i32,
			) == 0
			{
				continue;
			}
			let t = cx.gs.scenario.map.tile_unchecked(index as i32);
			Tile::set_flags(cx, t, Tile::overlays as i32, Tile::goody_hut, -1, -1);
		}
	}

	/// 0x005f22a0. The GOOD records' landmasses (the luxuries') are kept
	/// only where there are GOOD records.
	pub fn place_resources(cx: &mut Cx<'_>, multiplier: i32) {
		let goods = record_count(cx.gs, good_tag);
		let mut landmasses: Vec<i32> = if goods > 0 {
			vec![-1; goods as usize]
		} else {
			Vec::new()
		};
		let map = &cx.gs.scenario.map;
		let mut r = Resources {
			rng: Random {
				state: map.seed.wrapping_add(0x180e3).wrapping_mul(multiplier) as u32,
			},
			dx: 0,
			dy: 0,
			dx2: 0,
			dy2: 0,
			order: vec![0; usize::from(map.tile_count)],
			total: 0,
		};
		shuffle(map, &mut r.rng, &mut r.order);
		for g in 0..goods {
			cx.gs
				.scenario
				.map
				.resource_counts
				.as_mut()
				.expect("the map's resource counts")[g as usize] = 0;
		}

		for g in 0..goods {
			if resource_at(cx.gs, g).r#type != Resource::luxury {
				continue;
			}
			let mut share = 0;
			let count = r.count(cx.gs, g, &mut share);
			if share != 0 && count > 0 {
				r.luxury(cx.gs, g, count, &mut landmasses);
			}
		}
		Map::progress(cx);
		// The count starts again with the strategic resources: the bonus
		// resources' rounds end at one per 32 tiles of the two kinds after
		// the luxuries.
		r.total = 0;
		for g in 0..goods {
			if resource_at(cx.gs, g).r#type != Resource::strategic {
				continue;
			}
			let mut share = 0;
			let count = r.count(cx.gs, g, &mut share);
			if share != 0 && count > 0 {
				r.strategic(cx.gs, g, count);
			}
		}
		Map::progress(cx);
		if goods > 0 {
			loop {
				let before = r.total;
				for g in 0..goods {
					let kind = resource_at(cx.gs, g).r#type;
					if kind != Resource::luxury && kind != Resource::strategic {
						r.bonus(cx.gs, g);
					}
				}
				if r.total == before || r.total >= i32::from(cx.gs.scenario.map.tile_count >> 5) {
					break;
				}
			}
		}
		Map::progress(cx);
	}

	/// 0x005eeee0. The passes ask less of a site from pass 1 on: the
	/// luxuries' balance (each landmass as many starts as the luxuries whose
	/// first tile it holds, until there are more starts than luxuries) from
	/// pass 1; a landmass of 75 tiles, of 37 from pass 2 and any from 5; the
	/// distance from the starts on its landmass, more than the map's
	/// civ_distance, half of it from pass 3 and none from 6; a sea beside the
	/// first `coastal` placed until pass 4; and a site's value above 0 until
	/// pass 7. The tiles on the first and last rows are never sites. A start
	/// location past the map's tiles, which only a scenario's record gives,
	/// is on the dummy tile, as the map's checked lookup has it.
	pub fn place_start_locations(
		cx: &mut Cx<'_>,
		reset: bool,
		seed_offset: i32,
		middle_slot: i32,
		group_landmasses: bool,
		coastal: i32,
	) {
		let mut rng = Random::default();

		// The luxuries per landmass (each one's first tile in the tiles'
		// order) and the starts per landmass.
		let landmass_count = cx.gs.scenario.map.continent_count().max(0) as usize;
		let mut luxuries = vec![0i32; landmass_count];
		let mut starts = vec![0i32; landmass_count];
		let mut luxury_kinds = 0;
		let mut g = 0;
		while g < record_count(cx.gs, good_tag) {
			if resource_at(cx.gs, g).r#type == Resource::luxury {
				for t in 0..i32::from(cx.gs.scenario.map.tile_count) {
					let tile = cx.gs.scenario.map.tile_unchecked(t);
					if resource_of(cx.gs, tile) != g {
						continue;
					}
					luxuries[landmass_of(cx.gs, tile) as usize] += 1;
					luxury_kinds += 1;
					break;
				}
			}
			g += 1;
		}

		let count = usize::from(cx.gs.scenario.map.tile_count);
		let mut order = vec![0u32; count];
		let mut values = vec![0i32; count];
		rng.state = cx
			.gs
			.scenario
			.map
			.seed
			.wrapping_add(seed_offset)
			.wrapping_add(0x16062) as u32;
		// The next start's number in the order of placing, from 1.
		let mut next = 1;
		let civ_count = cx.gs.scenario.map.civ_count;
		if reset {
			for s in 0..32 {
				cx.gs.scenario.map.start_locations[s] = -1;
				rng.step();
			}
		} else {
			cx.gs.scenario.map.start_locations[0] = -1;
			for s in 1..=civ_count {
				if cx.gs.scenario.map.start_locations[s as usize] != -1 {
					next += 1;
				}
			}
			for _ in 0..4 {
				rng.step();
			}
		}
		shuffle(&cx.gs.scenario.map, &mut rng, &mut order);
		for i in 0..count {
			let p = cx
				.gs
				.scenario
				.map
				.tile_coords(order[i] as i32, "map_place_start_locations");
			values[i] = Map::city_site_value(
				cx.gs,
				(p.x as u32 & 0xffff) as i32,
				(p.y as u32 & 0xffff) as i32,
			);
		}
		sort_by_values(
			i32::from(cx.gs.scenario.map.tile_count),
			&mut order,
			&mut values,
			true,
		);

		// A start's tile, the dummy one past the map's tiles.
		let start_tile = |gs: &GameState, index: i32| gs.scenario.map.tile(gs, index);
		// The first slot without a start, where placed starts go.
		let mut slot = 1;
		while slot <= civ_count && cx.gs.scenario.map.start_locations[slot as usize] != -1 {
			slot += 1;
		}
		let mut placed = 0;
		for pass in 0..8 {
			let mut i = 0;
			while next <= civ_count && i < count {
				let index = order[i];
				let current = i;
				i += 1;
				let p = cx
					.gs
					.scenario
					.map
					.tile_coords(index as i32, "map_place_start_locations");
				if pass < 4 && placed < coastal {
					let sea = Map::largest_adjacent_sea(
						cx.gs,
						(p.x as u32 & 0xffff) as i32,
						(p.y as u32 & 0xffff) as i32,
					);
					if sea == -1
						|| cx.gs.continents[cx.gs.scenario.map.continent(sea)].tile_count
							<= coastal_sea
					{
						continue;
					}
				}
				let row = (p.y as u32 & 0xffff) as i32;
				if row == 0 || row >= cx.gs.scenario.map.height - 1 {
					continue;
				}
				let tile = cx.gs.scenario.map.tile_unchecked(index as i32);
				let t = &cx.gs.tiles[tile];
				if t.has_feature_19() != 0
					|| t.is_water() != 0
					|| t.has_goody_hut(0) != 0
					|| t.has_city()
					|| t.has_colony()
					|| has_units(cx.gs, tile)
					|| t.has_camp(0) != 0
				{
					continue;
				}
				let landmass = landmass_of(cx.gs, tile_at_xy(cx.gs, p.x, p.y));
				let lm = landmass as usize;
				if pass < 1 && next <= luxury_kinds && luxuries[lm] <= starts[lm] {
					continue;
				}
				let size = cx.gs.continents[cx.gs.scenario.map.continent(landmass)].tile_count;
				if size < start_landmass && (pass < 2 || size < small_start_landmass) && pass < 5 {
					continue;
				}
				if pass < 7 && values[current] <= 0 {
					continue;
				}
				let mut apart = true;
				for s in 1..=civ_count {
					let other = cx.gs.scenario.map.start_locations[s as usize];
					if other == -1 {
						continue;
					}
					let map = &cx.gs.scenario.map;
					let o = map.tile_coords(other, "map_place_start_locations");
					if landmass_of(cx.gs, start_tile(cx.gs, map.tile_index(o.x, o.y))) != landmass {
						continue;
					}
					let least = if pass < 3 {
						map.civ_distance
					} else {
						half_of(map.civ_distance)
					};
					if start_distance(map, p.x, p.y, o.x, o.y) <= least {
						apart = false;
						break;
					}
				}
				if pass < 6 && !apart {
					continue;
				}
				cx.gs.scenario.map.start_locations[slot as usize] = index as i32;
				Tile::set_flags(cx, tile, Tile::features as i32, feature_start, -1, -1);
				starts[lm] += 1;
				next += 1;
				placed += 1;
				if slot <= civ_count {
					while cx.gs.scenario.map.start_locations[slot as usize] != -1 {
						slot += 1;
						if slot > civ_count {
							break;
						}
					}
				}
			}
		}

		let map = &mut cx.gs.scenario.map;
		if reset {
			rng.state = rng.state.wrapping_add(seed_offset as u32);
			for s in 1..next {
				let j = if s == middle_slot {
					(next * 2 - 2) / 3 + 1
				} else {
					draw(&mut rng, (next - s) as u32) + s
				};
				if j == s {
					continue;
				}
				map.start_locations.swap(s as usize, j as usize);
			}
		}
		// Each start after the first brought next to the one before it from a
		// later one on the same landmass, where it is on another.
		if group_landmasses && reset && next > 1 {
			let tile_of = |gs: &GameState, s: i32| {
				let map = &gs.scenario.map;
				map.tile_unchecked(map.start_locations[s as usize])
			};
			for s in 2..next {
				for m in s..next {
					let t = tile_of(cx.gs, m);
					let before = tile_of(cx.gs, s - 1);
					if landmass_of(cx.gs, t) as i16 == landmass_of(cx.gs, before) as i16 {
						continue;
					}
					for r in m + 1..next {
						let u = tile_of(cx.gs, r);
						let b = tile_of(cx.gs, s - 1);
						if landmass_of(cx.gs, u) as i16 != landmass_of(cx.gs, b) as i16 {
							continue;
						}
						cx.gs
							.scenario
							.map
							.start_locations
							.swap(r as usize, m as usize);
						break;
					}
				}
			}
		}
	}
}
