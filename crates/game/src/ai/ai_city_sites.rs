//! The AI's city sites and its settlers: a tile's value as a site for a
//! player's city, whether a landmass has a site, whether a site is clear of
//! another unit's claim, and the settlers' move function (the dispatcher's
//! strategy bit 13).

use std::ops::Range;

use crate::ai::ai_movement::path_turns;
use crate::ai::map_tile_xy;
use crate::city::City;
use crate::game::Game;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::map::{Civ3World, Tile, wrap_coord};
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};

mod site_literals {
	civ3_base::string!(pub ANSI_EMPTY = b"");
}

// The tiles around a site: the 48 within three tiles, of which the 21 of a
// city's area, the 9 of the site and its neighbours; a city in the 25
// within two tiles rules it out.
const RING_3: i32 = 49;
const AREA: i32 = 21;
const RING_1: i32 = 9;
const RING_2: i32 = 25;
const RING_45: i32 = 45;
// The most foreign tiles (in the area but the first ring) and tiles of
// cities' areas (the features' bit) a site may have.
const MOST_FOREIGN: i32 = 4;
const MOST_IN_AREAS: i32 = 10;
const FEATURE_CITY_AREA: u32 = 1 << 17;
// What the site's own features, its sea and its fresh water add.
const SITE_CHOKEPOINT: i32 = 4;
const SITE_SEA: i32 = 8;
const SITE_FRESH_WATER: i32 = 4;
// The value every site starts from, and the distance from the nearest city
// it likes (find_nearest_city's, nearest_city_distance).
const SITE_BASE: i32 = 1_000_000;
const BEST_DISTANCE: i32 = 5;
// A sea of more than 20 tiles is no lake.
const LAKE_MOST: i32 = 20;
// The fresh water's reach of the fussy value: a river within 45 tiles, a
// lake within 77 [guess: map_river_within's and map_lake_within's counts].
const RIVER_REACH: i32 = 0x2d;
const LAKE_REACH: i32 = 0x4d;
// The details' dwords (City_site_details [guess]).
const DETAIL_COUNT: usize = 11;
// The units whose target counts as a claim on a site: naval transports
// with a settler aboard, and settlers; the count's filter.
const STRATEGY_NAVAL_TRANSPORT: u32 = 1 << 10;
const STRATEGY_SETTLE: u32 = 1 << 13;
const FILTER_CARRIES: u32 = 0xb;
const FILTER_CARRIES_A: i32 = 0xd;
// The nearest a claimed target may be.
const CLAIM_DISTANCE: i32 = 5;
// The path search's flags of the settlers (PathManager::compute_path): to
// measure a site, to set off for it, to measure a transport and to set off
// for it.
const PATH_MEASURE: u32 = 0x601;
const PATH_GO: u32 = 0x701;
const PATH_TRANSPORT: u32 = 0x21;
const PATH_GO_TRANSPORT: u32 = 0x121;
// The enemy scan's flags: the settler's and the escort's.
const SCAN_SETTLER: i32 = 0x51;
const SCAN_ESCORT: i32 = 0x31;
// The game's flag of a player that its cities may be founded far apart
// [guess: player+0x40 bit 2].
const PLAYER_FLAG_EXPANDS: u32 = 4;

/// The tiles of neighbor_offset's `ring` around (x, y) that are on the map,
/// wrapped where the map wraps.
fn ring_tiles(
	map: &Civ3World,
	x: i32,
	y: i32,
	ring: Range<i32>,
) -> impl Iterator<Item = (i32, i32)> + '_ {
	let wraps_x = map.wrap_flags & Civ3World::WRAPS_X != 0;
	let wraps_y = map.wrap_flags & Civ3World::WRAPS_Y != 0;
	ring.map(move |n| {
		let (dx, dy) = neighbor_offset(n);
		(
			wrap_coord(dx + x, map.width, wraps_x),
			wrap_coord(dy + y, map.height, wraps_y),
		)
	})
	.filter(move |&(tx, ty)| map.in_bounds(tx, ty))
}

fn landmass_tiles(gs: &GameState, landmass: i16) -> i32 {
	gs.continents[gs.scenario.map.continent(i32::from(landmass))].tile_count
}

impl Game {
	/// A tile's value as a site for the player's city (-1 for none), above 0
	/// for a site: 0 where the site is blocked (map_city_site_blocked), in
	/// another's territory, within two tiles of a city, with 4 or more
	/// foreign tiles or 10 or more tiles of cities' areas around it. Else a
	/// million plus what its 21 tiles yield and hold, less 8 for each tile
	/// its distance from the nearest city is off 5. `fussy` (the start's and
	/// the new game's sites [guess]) divides it by its land, the luxuries
	/// around it, its good tiles and its terrain. `details`, when given,
	/// takes the 11 dwords of the last tile's yields and the counts.
	pub fn ai_site_value(
		gs: &mut GameState,
		x: i32,
		y: i32,
		player: i32,
		fussy: bool,
		details: Option<&mut [i32]>,
	) -> i32 {
		if Civ3World::city_site_blocked(gs, x, y, player, true) != 0 {
			return 0;
		}
		let tile = |gs: &GameState, tx: i32, ty: i32| gs.scenario.map.tile_at(gs, tx, ty);
		if player != -1 {
			let owner = u32::from(gs.tiles[tile(gs, x, y)].territory());
			if owner != 0 && owner != player as u32 {
				return 0;
			}
		}
		let around = |gs: &GameState, n: i32| {
			let map = &gs.scenario.map;
			let (dx, dy) = neighbor_offset(n);
			(map.wrap_x(dx + x), map.wrap_y(dy + y))
		};
		let (mut foreign, mut in_areas) = (0, 0);
		for i in 0..RING_3 {
			let (tx, ty) = around(gs, i);
			if !gs.scenario.map.in_bounds(tx, ty) {
				continue;
			}
			let tile_data = &gs.tiles[tile(gs, tx, ty)];
			if tile_data.has_city() && i < RING_2 {
				return 0;
			}
			if i >= AREA {
				continue;
			}
			if i >= RING_1 {
				let owner = u32::from(tile_data.territory());
				if owner != 0 && owner != player as u32 {
					foreign += 1;
				}
			}
			if tile_data.features() & FEATURE_CITY_AREA != 0 {
				in_areas += 1;
			}
		}
		if foreign >= MOST_FOREIGN || in_areas >= MOST_IN_AREAS {
			return 0;
		}

		let chokepoint = if gs.tiles[tile(gs, x, y)].is_chokepoint() && !fussy {
			SITE_CHOKEPOINT
		} else {
			0
		};
		let sea = if Civ3World::sea_direction(gs, x, y, -1, None, None) && !fussy {
			SITE_SEA
		} else {
			0
		};
		let fresh_water = if Civ3World::on_lake_or_river(gs, x, y) {
			SITE_FRESH_WATER
		} else {
			0
		};
		let (mut rivers, mut resources, mut luxuries) = (0, 0, 0);
		let (
			mut food_shields,
			mut food_commerce,
			mut rich,
			mut some,
			mut barren,
			mut taken,
			mut occupied,
		) = (0, 0, 0, 0, 0, 0, 0);
		// The last tile's yields, which the details take: the original's
		// locals, unset where no tile of the area reaches its yields. That
		// takes every one in a city's area, which the count of them refuses
		// but near a corner of the map, and only the interface's advice reads
		// the details.
		let (mut food, mut shields, mut commerce) = (0, 0, 0);
		for i in 0..AREA {
			let (tx, ty) = around(gs, i);
			if !gs.scenario.map.in_bounds(tx, ty) {
				continue;
			}
			if player != -1 {
				let holder = combat_occupier_at(gs, tx, ty, player, true);
				if holder != -1 && holder != player {
					occupied += 1;
				}
			}
			let tile_ref = tile(gs, tx, ty);
			if gs.tiles[tile_ref].features() & FEATURE_CITY_AREA != 0 {
				taken += 1;
				continue;
			}
			// The resource's food, shields and commerce.
			let resource = gs.tiles[tile_ref].resource();
			let [good_food, good_shields, good_commerce] = if resource == -1 {
				[0; 3]
			} else {
				let good = scenario::resource(gs, resource);
				let (tradable, luxury) = (good.is_tradable(), good.is_luxury());
				let yields = [good.food, good.shields, good.commerce];
				if tradable {
					// A resource the capital lacks counts twice as much.
					let wanted = player != -1
						&& gs
							.city_list
							.object(crate::state::player(gs, player as u32).capital)
							.is_some_and(|capital| !City::has_resource(gs, capital, resource));
					resources += match (i < RING_1, wanted) {
						(true, true) => 8,
						(true, false) | (false, true) => 4,
						(false, false) => 2,
					};
					if luxury {
						luxuries += 1;
					}
				} else {
					resources += 1;
				}
				yields
			};
			if gs.tiles[tile_ref].has_river() {
				rivers += 1;
			}
			let kind = if i == 0 && gs.tiles[tile_ref].terrain_after_worker_job(gs) != -1 {
				gs.tiles[tile_ref].base_terrain()
			} else {
				gs.tiles[tile_ref].terrain_type()
			};
			let r = scenario::terrain(gs, kind);
			let water = gs.tiles[tile_ref].is_water();
			food = if i < 1 {
				2
			} else {
				r.food + good_food + r.irrigation_bonus + i32::from(water)
			};
			shields = r.shields + good_shields + r.mining_bonus;
			if water && landmass_tiles(gs, gs.tiles[tile_ref].continent()) > LAKE_MOST {
				shields += 1;
			}
			if gs.tiles[tile_ref].terrain_type() == Tile::GRASSLAND
				&& gs.tiles[tile_ref].has_bonus_shield()
			{
				shields += 1;
			}
			commerce = r.commerce + good_commerce + r.road_bonus;
			if food > 2 && shields > 0 {
				food_shields += 1;
			} else if food > 2 && commerce > 0 {
				food_commerce += 1;
			} else if food > 1 && (shields > 0 || commerce > 0) {
				rich += 1;
			} else if food > 0 && (shields > 0 || commerce > 0) {
				some += 1;
			} else if food == 0 {
				barren += 1;
			}
		}
		let mut score =
			SITE_BASE + some / 3 + (food_shields - taken) * 2 + rich / 2 - occupied - barren
				+ food_commerce
				+ luxuries
				+ resources
				+ fresh_water
				+ rivers
				+ sea
				+ chokepoint;
		if let Some(nearest) = nearest_city(gs, x, y, -1, -1, -1, -1, None) {
			if player != -1 && u32::from(gs.cities[nearest].owner) != player as u32 {
				score -= 4;
			}
			score -= (gs.nearest_city_distance - BEST_DISTANCE).abs() * 8;
		}
		if fussy {
			if gs.tiles[tile(gs, x, y)].irrigation_bonus(gs) == 0 {
				return 0;
			}
			let land = ring_tiles(&gs.scenario.map, x, y, 1..RING_1)
				.filter(|&(tx, ty)| !gs.tiles[tile(gs, tx, ty)].is_water())
				.count() as i32;
			let mut f = score / (RING_1 - land);
			let luxury = ring_tiles(&gs.scenario.map, x, y, 0..RING_45).any(|(tx, ty)| {
				let resource = gs.tiles[tile(gs, tx, ty)].resource();
				resource != -1 && scenario::resource(gs, resource).is_luxury()
			});
			if !luxury {
				f /= 16;
			}
			let jungle_tiles = ring_tiles(&gs.scenario.map, x, y, 1..AREA)
				.filter(|&(tx, ty)| gs.tiles[tile(gs, tx, ty)].terrain_type() == Tile::JUNGLE)
				.count() as i32;
			score = f / ((jungle_tiles * 32) / 20 + 1);
			let (mut good_tiles, mut strong) = (0, 0);
			for (tx, ty) in ring_tiles(&gs.scenario.map, x, y, 1..RING_1) {
				let tile_data = &gs.tiles[tile(gs, tx, ty)];
				let mut yield_ = scenario::terrain(gs, tile_data.terrain_type()).food;
				if tile_data.is_water() && landmass_tiles(gs, tile_data.continent()) <= LAKE_MOST {
					yield_ += 1;
				}
				let resource = tile_data.resource();
				let free_resource =
					resource != -1 && scenario::resource(gs, resource).required_tech == -1;
				if free_resource {
					yield_ += scenario::resource(gs, resource).food;
				}
				if yield_ <= 1 {
					continue;
				}
				good_tiles += 1;
				if tile_data.base_shields(gs) > 0
					|| (tile_data.terrain_type() == Tile::GRASSLAND && tile_data.has_bonus_shield())
					|| (free_resource && scenario::resource(gs, resource).shields > 0)
				{
					strong += 1;
				}
			}
			if good_tiles == 0 {
				return 0;
			}
			if good_tiles == 1 {
				score /= 64;
			}
			if strong < 2 {
				score /= 128;
			}
			if !Civ3World::on_lake_or_river(gs, x, y) {
				if Civ3World::is_river_in_radius(gs, x, y, RIVER_REACH)
					|| Civ3World::is_lake_in_radius(gs, x, y, LAKE_REACH)
				{
					score /= 256;
				} else {
					score /= 512;
				}
			}
			let terrain = gs.tiles[tile(gs, x, y)].terrain_type();
			if terrain == Tile::JUNGLE {
				score /= 1024;
			}
			if terrain == Tile::DESERT {
				score /= 2048;
			}
			if terrain == Tile::TUNDRA {
				score /= 4096;
			}
		}
		if let Some(details) = details {
			let values: [i32; DETAIL_COUNT] = [
				food,
				shields,
				commerce,
				fresh_water,
				sea,
				luxuries,
				food_shields,
				food_commerce,
				rich,
				some,
				barren,
			];
			details[..DETAIL_COUNT].copy_from_slice(&values);
		}
		score.max(1)
	}
}

impl Leader {
	/// Whether a tile of the landmass is a site for the player's city
	/// (ai_site_value above 0), the first found.
	pub fn ai_is_city_site_on_continent(gs: &mut GameState, player: i32, landmass: i32) -> bool {
		let count = i32::from(gs.scenario.map.tile_count);
		for i in 0..count {
			let map = &gs.scenario.map;
			let (x, y) = map_tile_xy(map, i, "Leader::ai_is_city_site_on_continent");
			let index = ((map.width >> 1) * y) as u32;
			let index = index.wrapping_add((x as u32 >> 1) & 0x7FFF) & 0xFFFF;
			let t = map.tile(gs, index as i32);
			if i32::from(gs.tiles[t].continent()) != landmass {
				continue;
			}
			let id = crate::state::player(gs, player as u32).id;
			if Game::ai_site_value(gs, x & 0xFFFF, y & 0xFFFF, id, false, None) > 0 {
				return true;
			}
		}
		false
	}
}

fn claimed_sites(gs: &GameState, unit: UnitRef) -> impl Iterator<Item = (i32, i32)> + '_ {
	let owner = gs.units[unit].owner;
	(0..=gs.unit_list.last).filter_map(move |i| {
		let other = find_unit(gs, i)?;
		let other_unit = &gs.units[other];
		if other == unit
			|| other_unit.owner != owner
			|| !gs
				.scenario
				.map
				.in_bounds(other_unit.ai_target_x, other_unit.ai_target_y)
		{
			return None;
		}
		let strategies = scenario::unit_type(gs, other_unit.r#type).ai_strategies;
		let claims = strategies & STRATEGY_SETTLE != 0
			|| (strategies & STRATEGY_NAVAL_TRANSPORT != 0
				&& count_units_at(
					gs,
					other_unit.x,
					other_unit.y,
					FILTER_CARRIES,
					FILTER_CARRIES_A,
					other_unit.id,
					-1,
				) > 0);
		claims.then_some((other_unit.ai_target_x, other_unit.ai_target_y))
	})
}

/// Other units' cargo and targets stay fixed while a settler or transport
/// scores candidate sites. Keep only the claims for that scan.
pub(super) struct SiteClaims(Vec<(i32, i32)>);

impl SiteClaims {
	pub(super) fn for_unit(gs: &GameState, unit: UnitRef) -> Self {
		Self(claimed_sites(gs, unit).collect())
	}

	pub(super) fn unclaimed(&self, map: &Civ3World, x: i32, y: i32) -> bool {
		self.0
			.iter()
			.all(|&(tx, ty)| map.distance(x, y, tx, ty) >= CLAIM_DISTANCE)
	}
}

impl Unit {
	/// Whether no other settler or transport carrying one for this player
	/// has a target within five tiles of (x, y).
	pub fn site_unclaimed(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		claimed_sites(gs, unit)
			.all(|(tx, ty)| gs.scenario.map.distance(x, y, tx, ty) >= CLAIM_DISTANCE)
	}

	/// The settlers' move function (strategy bit 13). Without cities, it
	/// founds one where it stands unless the spot is blocked. With twice the
	/// optimal number of cities, or without the player's flag 4, it joins the
	/// city it stands in or disbands. Else it takes the best site of its
	/// landmass within 4 tiles (3 outside its owner's territory) that it
	/// reaches in that many turns, founds a city where it stands if that is
	/// the best and no enemy is near, and otherwise, with no enemy in reach,
	/// follows its path, waits for its escorts, sets off for the site, boards
	/// a transport here or in one of its owner's cities on its landmass, or
	/// sets off for the nearest site of the landmass. Near an enemy it asks
	/// its slot 0x24 whether to go on or stay, and with no escort near it
	/// waits for one; with nothing to do it seeks shelter and fortifies
	/// where that leaves it idle.
	pub fn ai_settle_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let at = |gs: &GameState| (gs.units[unit].x, gs.units[unit].y);
		let (ux, uy) = at(cx.gs);
		let home = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].continent();
		let owner = cx.gs.units[unit].owner;
		let none = |gs: &mut GameState| {
			gs.units[unit].ai_target_x = -1;
			gs.units[unit].ai_target_y = -1;
		};
		let found = |cx: &mut Cx<'_>| {
			none(cx.gs);
			Unit::found_city(cx, unit, site_literals::ANSI_EMPTY.get(), -1);
		};
		let clear_protected_unit = |cx: &mut Cx<'_>| Unit::set_protected_unit(cx, unit, -1);
		let path = |cx: &mut Cx<'_>, tx: i32, ty: i32, flags: u32| {
			let (x, y) = at(cx.gs);
			PathManager::compute_path(cx, x, y, tx, ty, Some(unit), owner, flags, None)
		};
		// The path's direction and length.
		let measure = |cx: &mut Cx<'_>, tx: i32, ty: i32, flags: u32| {
			let (x, y) = at(cx.gs);
			let mut length = 0;
			let d = PathManager::compute_path(
				cx,
				x,
				y,
				tx,
				ty,
				Some(unit),
				owner,
				flags,
				Some(&mut length),
			);
			(d, length)
		};
		let enemy_near = |gs: &mut GameState, a: bool, b: bool, neighbours: i32| {
			let (x, y) = at(gs);
			let mut found = 0;
			Leader::ai_check_for_enemy(
				gs, owner, x as u32, y as u32, true, false, false, a, b, neighbours, &mut found,
			) as u8
				!= 0
		};
		let site =
			|gs: &mut GameState, x: i32, y: i32| Game::ai_site_value(gs, x, y, owner, false, None);
		let step = |cx: &mut Cx<'_>, d: i32| {
			clear_protected_unit(cx);
			Unit::ai_move_unit(cx, unit, d, false);
		};
		// The order can persist even if the unit takes no action this turn.
		let carried_on = |cx: &mut Cx<'_>, orders: i32| {
			clear_protected_unit(cx);
			Unit::set_orders(cx, unit, orders);
			Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS
		};
		// No move: it waits, and where that leaves it idle it fortifies.
		let wait = |cx: &mut Cx<'_>, orders: i32| {
			let carried = carried_on(cx, orders);
			none(cx.gs);
			if !carried {
				clear_protected_unit(cx);
				Unit::set_orders(cx, unit, Unit::FORTIFIED);
			}
		};
		// A path that leads somewhere is stepped on, one that leads nowhere
		// waited out; whether there was one.
		let go = |cx: &mut Cx<'_>, d: i32| {
			if d > 0 {
				step(cx, d);
			} else if d < 0 {
				wait(cx, Unit::GO_TO_NEAREST_CITY);
			}
			d != 0
		};
		let cities = player(cx.gs, owner as u32).city_count;
		if cities == 0 && Civ3World::city_site_blocked(cx.gs, ux, uy, owner, true) == 0 {
			found(cx);
			return;
		}
		let optimal = Leader::optimal_city_count(cx.gs, owner);
		if player(cx.gs, owner as u32).city_count >= optimal * 2
			|| player(cx.gs, owner as u32).flags & PLAYER_FLAG_EXPANDS == 0
		{
			let (x, y) = at(cx.gs);
			if let Some(city) = city_at(cx.gs, x, y) {
				let joins = City::not_capped_or_starving(cx.gs, city);
				none(cx.gs);
				if joins {
					Unit::join_city(cx, unit, city);
				} else {
					Unit::disband(cx, unit);
				}
				return;
			}
			let carried = carried_on(cx, Unit::GO_TO_NEAREST_CITY);
			none(cx.gs);
			if !carried {
				Unit::disband(cx, unit);
			}
			return;
		}

		// The best site in reach, by its value.
		let mut best = 0;
		let mut best_site = None;
		let (ux, uy) = at(cx.gs);
		let territory =
			u32::from(cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].territory());
		let reach = if territory == owner as u32 { 4 } else { 3 };
		let tiles = (2 * reach + 1) * (2 * reach + 1);
		let claims = SiteClaims::for_unit(cx.gs, unit);
		for k in 0..tiles {
			let (dx, dy) = neighbor_offset(k);
			let (ux, uy) = at(cx.gs);
			let map = &cx.gs.scenario.map;
			let wx = map.wrap_x(ux + dx);
			let wy = map.wrap_y(dy + uy);
			let (tx, ty) = (wx & 0xFFFF, wy & 0xFFFF);
			if tx >= map.width || ty >= map.height {
				continue;
			}
			if cx.gs.tiles[map.tile_at(cx.gs, wx, wy)].continent() != home {
				continue;
			}
			if !claims.unclaimed(map, tx, ty) {
				continue;
			}
			let v = site(cx.gs, tx, ty);
			if v <= best {
				continue;
			}
			if ux != tx || uy != ty {
				let (d, length) = measure(cx, tx, ty, PATH_MEASURE);
				if d <= 0 || path_turns(cx.gs, unit, length, "Unit::ai_settle_move") > reach {
					continue;
				}
			}
			best = v;
			best_site = Some((tx, ty));
		}
		let here = |gs: &GameState, site: (i32, i32)| at(gs) == site;
		if best_site.is_some_and(|site| here(cx.gs, site))
			&& !enemy_near(cx.gs, false, false, SCAN_SETTLER)
		{
			found(cx);
			return;
		}

		if enemy_near(cx.gs, true, true, SCAN_SETTLER) {
			let (mut hold, mut proceed) = (0, 0);
			Unit::ai_check_protector_status(cx.gs, unit, &mut hold, &mut proceed);
			if proceed == 0 {
				if hold == 0 && enemy_near(cx.gs, true, true, SCAN_ESCORT) {
					wait(cx, Unit::FIND_SAFETY);
					return;
				}
				none(cx.gs);
				clear_protected_unit(cx);
				Unit::set_orders(cx, unit, Unit::FORTIFIED);
				return;
			}
		}
		let next = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if next > 0 {
			Unit::ai_move_unit(cx, unit, next, false);
			return;
		}
		if next < 0 {
			wait(cx, Unit::GO_TO_NEAREST_CITY);
			return;
		}
		if Unit::ai_wait_for_protector_to_heal(cx, unit) {
			return;
		}
		if let Some((best_x, best_y)) = best_site {
			if here(cx.gs, (best_x, best_y)) {
				found(cx);
				return;
			}
			cx.gs.units[unit].ai_target_y = best_y;
			cx.gs.units[unit].ai_target_x = best_x;
			let d = path(cx, best_x, best_y, PATH_GO);
			if go(cx, d) {
				return;
			}
		}
		let (ux, uy) = at(cx.gs);
		if let Some(transport) = Unit::find_transport(cx.gs, unit, ux, uy) {
			none(cx.gs);
			clear_protected_unit(cx);
			Unit::board_transport(cx, unit, transport);
			return;
		}
		// A transport in one of its owner's cities on its landmass, the
		// nearest.
		let mut ship: Option<UnitRef> = None;
		let mut nearest = 9999;
		for id in 0..=cx.gs.city_list.last {
			let Some(city) = find_city(cx.gs, id) else {
				continue;
			};
			if u32::from(cx.gs.cities[city].owner) != owner as u32 {
				continue;
			}
			let (kx, ky) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, kx, ky)].continent() != home {
				continue;
			}
			let Some(t) = Unit::find_transport(cx.gs, unit, kx, ky) else {
				continue;
			};
			let (tx, ty) = at_unit(cx.gs, t);
			let (d, length) = measure(cx, tx, ty, PATH_TRANSPORT);
			if d > 0 && length < nearest {
				nearest = length;
				ship = Some(t);
			}
		}
		if let Some(ship) = ship {
			none(cx.gs);
			let (tx, ty) = at_unit(cx.gs, ship);
			let d = path(cx, tx, ty, PATH_GO_TRANSPORT);
			if go(cx, d) {
				return;
			}
		}
		// The nearest site of its landmass, the best of the nearest.
		let claims = SiteClaims::for_unit(cx.gs, unit);
		let mut best = 0;
		let mut nearest = 9999;
		let mut best_site = None;
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let map = &cx.gs.scenario.map;
			let (x, y) = map_tile_xy(map, i, "Unit::ai_settle_move");
			if cx.gs.tiles[map.tile_at(cx.gs, x, y)].continent() != home {
				continue;
			}
			let (tx, ty) = (x & 0xFFFF, y & 0xFFFF);
			if !claims.unclaimed(map, tx, ty) {
				continue;
			}
			let v = site(cx.gs, tx, ty);
			if v <= 0 {
				continue;
			}
			let (d, moves) = measure(cx, tx, ty, PATH_MEASURE);
			if d <= 0 {
				continue;
			}
			if moves < nearest || (moves == nearest && v > best) {
				best = v;
				nearest = moves;
				best_site = Some((tx, ty));
			}
		}
		if let Some((best_x, best_y)) = best_site
			&& cx.gs.scenario.map.in_bounds(best_x, best_y)
		{
			cx.gs.units[unit].ai_target_x = best_x;
			cx.gs.units[unit].ai_target_y = best_y;
			let d = path(cx, best_x, best_y, PATH_GO);
			if d > 0 {
				step(cx, d);
				return;
			}
		}
		wait(cx, Unit::GO_TO_NEAREST_CITY);
	}
}

fn at_unit(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}

#[cfg(test)]
mod tests;
