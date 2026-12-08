//! The AI's city sites and its settlers: a tile's value as a site for a
//! player's city, whether a landmass has a site, whether a site is clear of
//! another unit's claim, and the settlers' move function (the dispatcher's
//! strategy bit 13).

use std::ops::Range;

use civ3_base::x86::wrapping_abs;

use crate::ai::ai_movement::path_turns;
use crate::ai::map_tile_xy;
use crate::city::City;
use crate::game::Game;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::map::{Map, Tile, wrap_coord};
use crate::player::Player;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::trade_net::TradeNet;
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
// The path search's flags of the settlers (trade_net::set_unit_path): to
// measure a site, to set off for it, to measure a transport and to set off
// for it.
const PATH_MEASURE: u32 = 0x601;
const PATH_GO: u32 = 0x701;
const PATH_TRANSPORT: u32 = 0x21;
const PATH_GO_TRANSPORT: u32 = 0x121;
// The enemy scan's flags: the settler's and the escort's.
const SCAN_SETTLER: i32 = 0x51;
const SCAN_ESCORT: i32 = 0x31;
// The unit's states: fortified, and the escort's two waits [guess].
const STATE_FORTIFY: i32 = 1;
const STATE_WAIT_ESCORT: i32 = 0x1c;
const STATE_WAIT: i32 = 0x1d;
// The game's flag of a player that its cities may be founded far apart
// [guess: player+0x40 bit 2].
const PLAYER_FLAG_EXPANDS: u32 = 4;

/// The tiles of neighbor_offset's `ring` around (x, y) that are on the map,
/// wrapped where the map wraps.
fn ring_tiles(
	map: &Map,
	x: i32,
	y: i32,
	ring: Range<i32>,
) -> impl Iterator<Item = (i32, i32)> + '_ {
	let wraps_x = map.wrap_flags & Map::WRAPS_X != 0;
	let wraps_y = map.wrap_flags & Map::WRAPS_Y != 0;
	ring.map(move |n| {
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(n, &mut dx, &mut dy);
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
	pub fn city_site_value(
		gs: &mut GameState,
		x: i32,
		y: i32,
		player: i32,
		fussy: bool,
		details: Option<&mut [i32]>,
	) -> i32 {
		if Map::city_site_blocked(gs, x, y, player, true) != 0 {
			return 0;
		}
		let tile = |gs: &GameState, tx: i32, ty: i32| gs.scenario.map.tile_at(gs, tx, ty);
		if player != -1 {
			let owner = u32::from(gs.tiles[tile(gs, x, y)].get_territory());
			if owner != 0 && owner != player as u32 {
				return 0;
			}
		}
		let around = |gs: &GameState, n: i32| {
			let map = &gs.scenario.map;
			let (mut dx, mut dy) = (0, 0);
			neighbor_offset(n, &mut dx, &mut dy);
			(map.wrap_x(dx + x), map.wrap_y(dy + y))
		};
		let (mut foreign, mut in_areas) = (0, 0);
		for i in 0..RING_3 {
			let (tx, ty) = around(gs, i);
			if !gs.scenario.map.in_bounds(tx, ty) {
				continue;
			}
			let t = &gs.tiles[tile(gs, tx, ty)];
			if t.has_city() && i < RING_2 {
				return 0;
			}
			if i >= AREA {
				continue;
			}
			if i >= RING_1 {
				let owner = u32::from(t.get_territory());
				if owner != 0 && owner != player as u32 {
					foreign += 1;
				}
			}
			if t.get_features() & FEATURE_CITY_AREA != 0 {
				in_areas += 1;
			}
		}
		if foreign >= MOST_FOREIGN || in_areas >= MOST_IN_AREAS {
			return 0;
		}

		let chokepoint = if gs.tiles[tile(gs, x, y)].is_chokepoint() != 0 && !fussy {
			SITE_CHOKEPOINT
		} else {
			0
		};
		let sea = if Map::sea_direction(gs, x, y, -1, None, None) && !fussy {
			SITE_SEA
		} else {
			0
		};
		let fresh_water = if Map::has_fresh_water(gs, x, y) != 0 {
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
			let t = tile(gs, tx, ty);
			if gs.tiles[t].get_features() & FEATURE_CITY_AREA != 0 {
				taken += 1;
				continue;
			}
			// The resource's food, shields and commerce.
			let resource = gs.tiles[t].get_resource();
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
			if gs.tiles[t].has_river() != 0 {
				rivers += 1;
			}
			let kind = if i == 0 && gs.tiles[t].terrain_rule_70(gs) != -1 {
				gs.tiles[t].base_terrain()
			} else {
				gs.tiles[t].terrain_type()
			};
			let r = scenario::terrain(gs, kind);
			let water = gs.tiles[t].is_water() != 0;
			food = if i < 1 {
				2
			} else {
				r.food + good_food + r.irrigation_bonus + i32::from(water)
			};
			shields = r.shields + good_shields + r.mining_bonus;
			if water && landmass_tiles(gs, gs.tiles[t].get_landmass()) > LAKE_MOST {
				shields += 1;
			}
			if gs.tiles[t].terrain_type() == Tile::GRASSLAND && gs.tiles[t].has_feature_16() != 0 {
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
		let mut v =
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
				v -= 4;
			}
			v -= (gs.nearest_city_distance - BEST_DISTANCE).abs() * 8;
		}
		if fussy {
			if gs.tiles[tile(gs, x, y)].irrigation_bonus(gs) == 0 {
				return 0;
			}
			let land = ring_tiles(&gs.scenario.map, x, y, 1..RING_1)
				.filter(|&(tx, ty)| gs.tiles[tile(gs, tx, ty)].is_water() == 0)
				.count() as i32;
			let mut f = v / (RING_1 - land);
			let luxury = ring_tiles(&gs.scenario.map, x, y, 0..RING_45).any(|(tx, ty)| {
				let resource = gs.tiles[tile(gs, tx, ty)].get_resource();
				resource != -1 && scenario::resource(gs, resource).is_luxury()
			});
			if !luxury {
				f /= 16;
			}
			let jungle_tiles = ring_tiles(&gs.scenario.map, x, y, 1..AREA)
				.filter(|&(tx, ty)| gs.tiles[tile(gs, tx, ty)].terrain_type() == Tile::JUNGLE)
				.count() as i32;
			v = f / ((jungle_tiles * 32) / 20 + 1);
			let (mut good_tiles, mut strong) = (0, 0);
			for (tx, ty) in ring_tiles(&gs.scenario.map, x, y, 1..RING_1) {
				let t = &gs.tiles[tile(gs, tx, ty)];
				let mut yield_ = scenario::terrain(gs, t.terrain_type()).food;
				if t.is_water() != 0 && landmass_tiles(gs, t.get_landmass()) <= LAKE_MOST {
					yield_ += 1;
				}
				let resource = t.get_resource();
				let free_resource =
					resource != -1 && scenario::resource(gs, resource).required_tech == -1;
				if free_resource {
					yield_ += scenario::resource(gs, resource).food;
				}
				if yield_ <= 1 {
					continue;
				}
				good_tiles += 1;
				if t.base_shields(gs) > 0
					|| (t.terrain_type() == Tile::GRASSLAND && t.has_feature_16() != 0)
					|| (free_resource && scenario::resource(gs, resource).shields > 0)
				{
					strong += 1;
				}
			}
			if good_tiles == 0 {
				return 0;
			}
			if good_tiles == 1 {
				v /= 64;
			}
			if strong < 2 {
				v /= 128;
			}
			if Map::has_fresh_water(gs, x, y) == 0 {
				if Map::river_within(gs, x, y, RIVER_REACH)
					|| Map::lake_within(gs, x, y, LAKE_REACH) != 0
				{
					v /= 256;
				} else {
					v /= 512;
				}
			}
			let terrain = gs.tiles[tile(gs, x, y)].terrain_type();
			if terrain == Tile::JUNGLE {
				v /= 1024;
			}
			if terrain == Tile::DESERT {
				v /= 2048;
			}
			if terrain == Tile::TUNDRA {
				v /= 4096;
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
		v.max(1)
	}
}

impl Player {
	/// Whether a tile of the landmass is a site for the player's city
	/// (city_site_value above 0), the first found.
	pub fn landmass_has_site(gs: &mut GameState, player: i32, landmass: i32) -> bool {
		let count = i32::from(gs.scenario.map.tile_count);
		for i in 0..count {
			let map = &gs.scenario.map;
			let (x, y) = map_tile_xy(map, i, "Player::landmass_has_site");
			let index = ((map.width >> 1) * y) as u32;
			let index = index.wrapping_add((x as u32 >> 1) & 0x7FFF) & 0xFFFF;
			let t = map.tile(gs, index as i32);
			if i32::from(gs.tiles[t].get_landmass()) != landmass {
				continue;
			}
			let id = crate::state::player(gs, player as u32).id;
			if Game::city_site_value(gs, x & 0xFFFF, y & 0xFFFF, id, false, None) > 0 {
				return true;
			}
		}
		false
	}
}

impl Unit {
	/// Whether no other unit of its owner that founds cities, or carries one
	/// that does, has a target within 5 tiles of (x, y), by the distance that
	/// counts a diagonal step as one and a half.
	pub fn site_unclaimed(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let owner = gs.units[unit].owner;
		for i in 0..=gs.unit_list.last {
			let Some(other) = find_unit(gs, i) else {
				continue;
			};
			if other == unit || gs.units[other].owner != owner {
				continue;
			}
			let o = &gs.units[other];
			let (ox, oy, id, tx, ty) = (o.x, o.y, o.id, o.target_x, o.target_y);
			let strategies = scenario::unit_type(gs, o.r#type).ai_strategies;
			let claims = strategies & STRATEGY_NAVAL_TRANSPORT != 0
				&& count_units_at(gs, ox, oy, FILTER_CARRIES, FILTER_CARRIES_A, id, -1) > 0;
			if !claims && strategies & STRATEGY_SETTLE == 0 {
				continue;
			}
			let map = &gs.scenario.map;
			if !map.in_bounds(tx, ty) {
				continue;
			}
			let mut ddx = wrapping_abs(x - tx);
			if map.wrap_flags & Map::WRAPS_X != 0 && map.width / 2 < ddx {
				ddx = map.width - ddx;
			}
			ddx = wrapping_abs(ddx);
			let mut ddy = wrapping_abs(y - ty);
			if map.wrap_flags & Map::WRAPS_Y != 0 && map.height / 2 < ddy {
				ddy = map.height - ddy;
			}
			ddy = wrapping_abs(ddy);
			let longer = ddx.max(ddy);
			let shorter = ddx.min(ddy);
			if longer - ((ddy + ddx) / 2 - shorter + 1) / 2 < CLAIM_DISTANCE {
				return false;
			}
		}
		true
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
	/// waits for one; with nothing to do it waits (state 0x1d) and fortifies
	/// where that leaves it idle.
	pub fn ai_move_settler(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let at = |gs: &GameState| (gs.units[u].x, gs.units[u].y);
		let (ux, uy) = at(cx.gs);
		let home = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].get_landmass();
		let owner = cx.gs.units[u].owner;
		let none = |gs: &mut GameState| {
			gs.units[u].target_x = -1;
			gs.units[u].target_y = -1;
		};
		let found = |cx: &mut Cx<'_>| {
			none(cx.gs);
			Unit::found_city(cx, u, site_literals::ANSI_EMPTY.get(), -1);
		};
		let escortee_none = |cx: &mut Cx<'_>| Unit::set_escortee(cx, u, -1);
		let path = |cx: &mut Cx<'_>, tx: i32, ty: i32, flags: u32| {
			let (x, y) = at(cx.gs);
			TradeNet::set_unit_path(cx, x, y, tx, ty, Some(u), owner, flags, None)
		};
		// The path's direction and length.
		let measure = |cx: &mut Cx<'_>, tx: i32, ty: i32, flags: u32| {
			let (x, y) = at(cx.gs);
			let mut length = 0;
			let d =
				TradeNet::set_unit_path(cx, x, y, tx, ty, Some(u), owner, flags, Some(&mut length));
			(d, length)
		};
		let enemy_near = |gs: &mut GameState, a: bool, b: bool, neighbours: i32| {
			let (x, y) = at(gs);
			let mut found = 0;
			Player::find_enemy_near(
				gs, owner, x as u32, y as u32, true, false, false, a, b, neighbours, &mut found,
			) as u8
				!= 0
		};
		let site = |gs: &mut GameState, x: i32, y: i32| {
			Game::city_site_value(gs, x, y, owner, false, None)
		};
		let step = |cx: &mut Cx<'_>, d: i32| {
			escortee_none(cx);
			Unit::step(cx, u, d, false);
		};
		// Whether its orders or state carried it on from `state`.
		let carried_on = |cx: &mut Cx<'_>, state: i32| {
			escortee_none(cx);
			Unit::set_state(cx, u, state);
			Unit::carry_out_orders(cx, u) != 0 || cx.gs.units[u].state != 0
		};
		// No move: it waits, and where that leaves it idle it fortifies.
		let wait = |cx: &mut Cx<'_>, state: i32| {
			let carried = carried_on(cx, state);
			none(cx.gs);
			if !carried {
				escortee_none(cx);
				Unit::set_state(cx, u, STATE_FORTIFY);
			}
		};
		// A path that leads somewhere is stepped on, one that leads nowhere
		// waited out; whether there was one.
		let go = |cx: &mut Cx<'_>, d: i32| {
			if d > 0 {
				step(cx, d);
			} else if d < 0 {
				wait(cx, STATE_WAIT);
			}
			d != 0
		};
		let cities = player(cx.gs, owner as u32).city_count;
		if cities == 0 && Map::city_site_blocked(cx.gs, ux, uy, owner, true) == 0 {
			found(cx);
			return;
		}
		let optimal = Player::optimal_city_count(cx.gs, owner);
		if player(cx.gs, owner as u32).city_count >= optimal * 2
			|| player(cx.gs, owner as u32).flags & PLAYER_FLAG_EXPANDS == 0
		{
			let (x, y) = at(cx.gs);
			if let Some(city) = city_at(cx.gs, x, y) {
				let joins = City::not_capped_or_starving(cx.gs, city);
				none(cx.gs);
				if joins {
					Unit::join_city(cx, u, city);
				} else {
					Unit::disband(cx, u);
				}
				return;
			}
			let carried = carried_on(cx, STATE_WAIT);
			none(cx.gs);
			if !carried {
				Unit::disband(cx, u);
			}
			return;
		}

		// The best site in reach, by its value.
		let mut best = 0;
		let mut best_site = None;
		let (ux, uy) = at(cx.gs);
		let territory =
			u32::from(cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].get_territory());
		let reach = if territory == owner as u32 { 4 } else { 3 };
		let tiles = (2 * reach + 1) * (2 * reach + 1);
		for k in 0..tiles {
			let (mut dx, mut dy) = (0, 0);
			neighbor_offset(k, &mut dx, &mut dy);
			let (ux, uy) = at(cx.gs);
			let map = &cx.gs.scenario.map;
			let wx = map.wrap_x(ux + dx);
			let wy = map.wrap_y(dy + uy);
			let (tx, ty) = (wx & 0xFFFF, wy & 0xFFFF);
			if tx >= map.width || ty >= map.height {
				continue;
			}
			if cx.gs.tiles[map.tile_at(cx.gs, wx, wy)].get_landmass() != home {
				continue;
			}
			if !Unit::site_unclaimed(cx.gs, u, tx, ty) {
				continue;
			}
			let v = site(cx.gs, tx, ty);
			if v <= best {
				continue;
			}
			if ux != tx || uy != ty {
				let (d, length) = measure(cx, tx, ty, PATH_MEASURE);
				if d <= 0 || path_turns(cx.gs, u, length, "Unit::ai_move_settler") > reach {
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
			Unit::escorts_with_it(cx.gs, u, &mut hold, &mut proceed);
			if proceed == 0 {
				if hold == 0 && enemy_near(cx.gs, true, true, SCAN_ESCORT) {
					wait(cx, STATE_WAIT_ESCORT);
					return;
				}
				none(cx.gs);
				escortee_none(cx);
				Unit::set_state(cx, u, STATE_FORTIFY);
				return;
			}
		}
		let next = i32::from(Unit::pop_next_move(cx, u) as i8);
		if next > 0 {
			Unit::step(cx, u, next, false);
			return;
		}
		if next < 0 {
			wait(cx, STATE_WAIT);
			return;
		}
		if Unit::ai_wait_for_escorts(cx, u) {
			return;
		}
		if let Some((best_x, best_y)) = best_site {
			if here(cx.gs, (best_x, best_y)) {
				found(cx);
				return;
			}
			cx.gs.units[u].target_y = best_y;
			cx.gs.units[u].target_x = best_x;
			let d = path(cx, best_x, best_y, PATH_GO);
			if go(cx, d) {
				return;
			}
		}
		let (ux, uy) = at(cx.gs);
		if let Some(transport) = Unit::find_transport(cx.gs, u, ux, uy) {
			none(cx.gs);
			escortee_none(cx);
			Unit::load(cx, u, transport);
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
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, kx, ky)].get_landmass() != home {
				continue;
			}
			let Some(t) = Unit::find_transport(cx.gs, u, kx, ky) else {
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
		let mut best = 0;
		let mut nearest = 9999;
		let mut best_site = None;
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let map = &cx.gs.scenario.map;
			let (x, y) = map_tile_xy(map, i, "Unit::ai_move_settler");
			if cx.gs.tiles[map.tile_at(cx.gs, x, y)].get_landmass() != home {
				continue;
			}
			let (tx, ty) = (x & 0xFFFF, y & 0xFFFF);
			if !Unit::site_unclaimed(cx.gs, u, tx, ty) {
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
			cx.gs.units[u].target_x = best_x;
			cx.gs.units[u].target_y = best_y;
			let d = path(cx, best_x, best_y, PATH_GO);
			if d > 0 {
				step(cx, d);
				return;
			}
		}
		wait(cx, STATE_WAIT);
	}
}

fn at_unit(gs: &GameState, u: UnitRef) -> (i32, i32) {
	(gs.units[u].x, gs.units[u].y)
}

#[cfg(test)]
mod tests;
