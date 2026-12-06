//! The AI's city sites and its settlers: a tile's value as a site for a
//! player's city, whether a landmass has a site, whether a site is clear of
//! another unit's claim, and the settlers' move function (the dispatcher's
//! strategy bit 13).

use civ3_base::x86::{checked_div, divide_error, wrapping_abs};

use crate::city::City;
use crate::game::{Game, clamp_int};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::map::{Map, Tile, wrap_coord};
use crate::player::Player;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

mod site_literals {
	civ3_base::string!(pub ansi_empty = b"");
}

// The tiles around a site: the 48 within three tiles, of which the 21 of a
// city's area, the 9 of the site and its neighbours; a city in the 25
// within two tiles rules it out.
const ring_3: i32 = 49;
const area: i32 = 21;
const ring_1: i32 = 9;
const ring_2: i32 = 25;
const ring_45: i32 = 45;
// The most foreign tiles (in the area but the first ring) and tiles of
// cities' areas (the features' bit) a site may have.
const most_foreign: i32 = 4;
const most_in_areas: i32 = 10;
const feature_city_area: u32 = 1 << 17;
// What the site's own features, its sea and its fresh water add.
const site_chokepoint: i32 = 4;
const site_sea: i32 = 8;
const site_fresh_water: i32 = 4;
// The value every site starts from, and the distance from the nearest city
// it likes (find_nearest_city's, nearest_city_distance).
const site_base: i32 = 1_000_000;
const best_distance: i32 = 5;
// A sea of more than 20 tiles is no lake.
const lake_most: i32 = 20;
// The fresh water's reach of the fussy value: a river within 45 tiles, a
// lake within 77 [guess: map_river_within's and map_lake_within's counts].
const river_reach: i32 = 0x2d;
const lake_reach: i32 = 0x4d;
// The details' dwords (City_site_details [guess]).
const detail_count: usize = 11;
// The units whose target counts as a claim on a site: naval transports
// with a settler aboard, and settlers; the count's filter.
const strategy_naval_transport: u32 = 1 << 10;
const strategy_settle: u32 = 1 << 13;
const filter_carries: u32 = 0xb;
const filter_carries_a: i32 = 0xd;
// The nearest a claimed target may be.
const claim_distance: i32 = 5;
// The path search's flags of the settlers (trade_net::set_unit_path): to
// measure a site, to set off for it, to measure a transport and to set off
// for it.
const path_measure: u32 = 0x601;
const path_go: u32 = 0x701;
const path_transport: u32 = 0x21;
const path_go_transport: u32 = 0x121;
// The enemy scan's flags: the settler's and the escort's.
const scan_settler: i32 = 0x51;
const scan_escort: i32 = 0x31;
// The unit's states: fortified, and the escort's two waits [guess].
const state_fortify: i32 = 1;
const state_wait_escort: i32 = 0x1c;
const state_wait: i32 = 0x1d;
// The game's flag of a player that its cities may be founded far apart
// [guess: player+0x40 bit 2].
const player_flag_expands: u32 = 4;

fn in_map(map: &Map, x: i32, y: i32) -> bool {
	x >= 0 && x < map.width && y >= 0 && y < map.height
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
		// The last tile's yields, which the details take: the original's
		// locals, unset where no tile of the area reaches its yields. That
		// takes every one in a city's area, which the count of them refuses
		// but near a corner of the map, and only the interface's advice reads
		// the details.
		let mut food: i32 = 0;
		let mut shields: i32 = 0;
		let mut commerce: i32 = 0;
		let mut dy: i32 = 0;
		let mut dx: i32 = 0;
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
		let mut around = |gs: &GameState, n: i32| {
			let map = &gs.scenario.map;
			neighbor_offset(n, &mut dx, &mut dy);
			(map.wrap_x(dx + x), map.wrap_y(dy + y))
		};
		let (mut foreign, mut in_areas) = (0, 0);
		for i in 0..ring_3 {
			let (tx, ty) = around(gs, i);
			if !in_map(&gs.scenario.map, tx, ty) {
				continue;
			}
			let t = &gs.tiles[tile(gs, tx, ty)];
			if t.has_city() && i < ring_2 {
				return 0;
			}
			if i >= area {
				continue;
			}
			if i >= ring_1 {
				let owner = u32::from(t.get_territory());
				if owner != 0 && owner != player as u32 {
					foreign += 1;
				}
			}
			if t.get_features() & feature_city_area != 0 {
				in_areas += 1;
			}
		}
		if foreign >= most_foreign || in_areas >= most_in_areas {
			return 0;
		}

		let (mut chokepoint, mut sea, mut fresh_water, mut rivers, mut resources, mut luxuries) =
			(0, 0, 0, 0, 0, 0);
		let (
			mut food_shields,
			mut food_commerce,
			mut rich,
			mut some,
			mut barren,
			mut taken,
			mut occupied,
		) = (0, 0, 0, 0, 0, 0, 0);
		if gs.tiles[tile(gs, x, y)].is_chokepoint() != 0 && !fussy {
			chokepoint = site_chokepoint;
		}
		if Map::sea_direction(gs, x, y, -1, None, None) && !fussy {
			sea = site_sea;
		}
		if Map::has_fresh_water(gs, x, y) != 0 {
			fresh_water = site_fresh_water;
		}
		for i in 0..area {
			let (tx, ty) = around(gs, i);
			if !in_map(&gs.scenario.map, tx, ty) {
				continue;
			}
			if player != -1 {
				let holder = combat_occupier_at(gs, tx, ty, player, true);
				if holder != -1 && holder != player {
					occupied += 1;
				}
			}
			let t = tile(gs, tx, ty);
			if gs.tiles[t].get_features() & feature_city_area != 0 {
				taken += 1;
				continue;
			}
			let resource = gs.tiles[t].get_resource();
			if resource != -1 {
				if !scenario::resource(gs, resource).is_tradable() {
					resources += 1;
				} else {
					// A resource the capital lacks counts twice as much.
					let mut wanted = false;
					if player != -1 {
						let capital = gs
							.city_list
							.object(crate::state::player(gs, player as u32).capital);
						if let Some(capital) = capital
							&& !City::has_resource(gs, capital, resource)
						{
							wanted = true;
						}
					}
					resources += if i < ring_1 {
						if wanted { 8 } else { 4 }
					} else if wanted {
						4
					} else {
						2
					};
					if scenario::resource(gs, resource).is_luxury() {
						luxuries += 1;
					}
				}
			}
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
			if i < 1 {
				food = 2;
			} else {
				food = r.food;
				if resource != -1 {
					food += scenario::resource(gs, resource).food;
				}
				food += r.irrigation_bonus;
				if water {
					food += 1;
				}
			}
			shields = r.shields;
			if resource != -1 {
				shields += scenario::resource(gs, resource).shields;
			}
			shields += r.mining_bonus;
			if water && landmass_tiles(gs, gs.tiles[t].get_landmass()) > lake_most {
				shields += 1;
			}
			if gs.tiles[t].terrain_type() == Tile::grassland && gs.tiles[t].has_feature_16() != 0 {
				shields += 1;
			}
			commerce = r.commerce;
			if resource != -1 {
				commerce += scenario::resource(gs, resource).commerce;
			}
			commerce += r.road_bonus;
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
		let mut v = site_base;
		v += some / 3;
		v += (food_shields - taken) * 2;
		v += rich / 2;
		v = v - occupied - barren;
		v = v + food_commerce + luxuries + resources;
		v = v + fresh_water + rivers + sea + chokepoint;
		if let Some(nearest) = nearest_city(gs, x, y, -1, -1, -1, -1, None) {
			if player != -1 && u32::from(gs.cities[nearest].owner) != player as u32 {
				v -= 4;
			}
			let off = gs.nearest_city_distance - best_distance;
			v += (if off < 0 { -off } else { off }) * -8;
		}
		if fussy {
			if gs.tiles[tile(gs, x, y)].irrigation_bonus(gs) == 0 {
				return 0;
			}
			let map = &gs.scenario.map;
			let wraps_x = map.wrap_flags & Map::wraps_x != 0;
			let wraps_y = map.wrap_flags & Map::wraps_y != 0;
			let mut near = |gs: &GameState, n: i32| {
				let map = &gs.scenario.map;
				neighbor_offset(n, &mut dx, &mut dy);
				(
					wrap_coord(dx + x, map.width, wraps_x),
					wrap_coord(dy + y, map.height, wraps_y),
				)
			};
			let mut land = 0;
			for i in 1..ring_1 {
				let (tx, ty) = near(gs, i);
				if in_map(&gs.scenario.map, tx, ty) && gs.tiles[tile(gs, tx, ty)].is_water() == 0 {
					land += 1;
				}
			}
			let mut f = v / (ring_1 - land);
			let mut luxury = false;
			let mut i = 0;
			while i < ring_45 && !luxury {
				let (tx, ty) = near(gs, i);
				i += 1;
				if !in_map(&gs.scenario.map, tx, ty) {
					continue;
				}
				let resource = gs.tiles[tile(gs, tx, ty)].get_resource();
				if resource != -1 && scenario::resource(gs, resource).is_luxury() {
					luxury = true;
				}
			}
			if !luxury {
				f /= 16;
			}
			let mut jungle_tiles = 0;
			for i in 1..area {
				let (tx, ty) = near(gs, i);
				if in_map(&gs.scenario.map, tx, ty)
					&& gs.tiles[tile(gs, tx, ty)].terrain_type() == Tile::jungle
				{
					jungle_tiles += 1;
				}
			}
			v = f / ((jungle_tiles * 32) / 20 + 1);
			let (mut good_tiles, mut strong) = (0, 0);
			for i in 1..ring_1 {
				let (tx, ty) = near(gs, i);
				if !in_map(&gs.scenario.map, tx, ty) {
					continue;
				}
				let t = &gs.tiles[tile(gs, tx, ty)];
				let mut yield_ = scenario::terrain(gs, t.terrain_type()).food;
				if t.is_water() != 0 && landmass_tiles(gs, t.get_landmass()) <= lake_most {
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
					|| (t.terrain_type() == Tile::grassland && t.has_feature_16() != 0)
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
				if Map::river_within(gs, x, y, river_reach)
					|| Map::lake_within(gs, x, y, lake_reach) != 0
				{
					v /= 256;
				} else {
					v /= 512;
				}
			}
			let terrain = gs.tiles[tile(gs, x, y)].terrain_type();
			if terrain == Tile::jungle {
				v /= 1024;
			}
			if terrain == Tile::desert {
				v /= 2048;
			}
			if terrain == Tile::tundra {
				v /= 4096;
			}
		}
		if let Some(details) = details {
			let values: [i32; detail_count] = [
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
			details[..detail_count].copy_from_slice(&values);
		}
		if v < 1 { 1 } else { v }
	}
}

impl Player {
	/// Whether a tile of the landmass is a site for the player's city
	/// (city_site_value above 0), the first found.
	pub fn landmass_has_site(gs: &mut GameState, player: i32, landmass: i32) -> bool {
		let count = i32::from(gs.scenario.map.tile_count);
		for i in 0..count {
			let map = &gs.scenario.map;
			let half = map.width >> 1;
			if half == 0 {
				divide_error("Player::landmass_has_site");
			}
			let y = (i64::from(i) / i64::from(half)) as i32;
			let x = ((i64::from(i) % i64::from(half)) * 2 + i64::from(y & 1)) as i32;
			let index = ((half * y) as u32).wrapping_add((x as u32 >> 1) & 0x7FFF) & 0xFFFF;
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
			let mut claims = false;
			if strategies & strategy_naval_transport != 0 {
				claims = count_units_at(gs, ox, oy, filter_carries, filter_carries_a, id, -1) > 0;
			}
			if !claims && strategies & strategy_settle == 0 {
				continue;
			}
			let map = &gs.scenario.map;
			if !in_map(map, tx, ty) {
				continue;
			}
			let mut ddx = wrapping_abs(x - tx);
			if map.wrap_flags & Map::wraps_x != 0 && map.width / 2 < ddx {
				ddx = map.width - ddx;
			}
			ddx = wrapping_abs(ddx);
			let mut ddy = wrapping_abs(y - ty);
			if map.wrap_flags & Map::wraps_y != 0 && map.height / 2 < ddy {
				ddy = map.height - ddy;
			}
			ddy = wrapping_abs(ddy);
			let longer = if ddx > ddy { ddx } else { ddy };
			let shorter = if ddy < ddx { ddy } else { ddx };
			if longer - ((ddy + ddx) / 2 - shorter + 1) / 2 < claim_distance {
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
		// The escorts' query may leave these outputs unset; initialize them
		// to zero.
		let mut hold: u8 = 0;
		let mut proceed: u8 = 0;
		let mut length: i32 = 0;
		let mut dy: i32 = 0;
		let mut dx: i32 = 0;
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
			Unit::found_city(cx, u, site_literals::ansi_empty.get(), -1);
		};
		let escortee_none = |cx: &mut Cx<'_>| Unit::set_escortee(cx, u, -1);
		let path = |cx: &mut Cx<'_>, tx: i32, ty: i32, flags: u32, len: Option<&mut i32>| {
			let (x, y) = at(cx.gs);
			TradeNet::set_unit_path(cx, x, y, tx, ty, Some(u), owner, flags, len)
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
		// No move: it waits, and where that leaves it idle it fortifies.
		let wait = |cx: &mut Cx<'_>, state: i32| {
			escortee_none(cx);
			Unit::set_state(cx, u, state);
			if Unit::carry_out_orders(cx, u) != 0 || cx.gs.units[u].state != 0 {
				none(cx.gs);
				return;
			}
			none(cx.gs);
			escortee_none(cx);
			Unit::set_state(cx, u, state_fortify);
		};
		let cities = player(cx.gs, owner as u32).city_count;
		if cities == 0 && Map::city_site_blocked(cx.gs, ux, uy, owner, true) == 0 {
			found(cx);
			return;
		}
		let optimal = Player::optimal_city_count(cx.gs, owner);
		if player(cx.gs, owner as u32).city_count >= optimal * 2
			|| player(cx.gs, owner as u32).flags & player_flag_expands == 0
		{
			let (x, y) = at(cx.gs);
			if let Some(city) = city_at(cx.gs, x, y) {
				if City::not_capped_or_starving(cx.gs, city) {
					none(cx.gs);
					Unit::join_city(cx, u, city);
				} else {
					none(cx.gs);
					Unit::disband(cx, u);
				}
				return;
			}
			escortee_none(cx);
			Unit::set_state(cx, u, state_wait);
			if Unit::carry_out_orders(cx, u) != 0 || cx.gs.units[u].state != 0 {
				none(cx.gs);
				return;
			}
			none(cx.gs);
			Unit::disband(cx, u);
			return;
		}

		// The best site in reach, by its value.
		let (mut best_x, mut best_y, mut best) = (-1, -1, 0);
		let (ux, uy) = at(cx.gs);
		let territory =
			u32::from(cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].get_territory());
		let reach = if territory != owner as u32 { 3 } else { 4 };
		let tiles = (2 * reach + 1) * (2 * reach + 1);
		for k in 0..tiles {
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
				if path(cx, tx, ty, path_measure, Some(&mut length)) <= 0 {
					continue;
				}
				let mut moves = length;
				let mut turns = 0;
				if moves >= 1 {
					let used = cx.gs.units[u].moves_used;
					let left = clamp_int(Unit::max_move_points(cx.gs, u) - used, 0, 9999);
					moves = moves + Unit::max_move_points(cx.gs, u) - left - 1;
					turns = checked_div(
						moves,
						Unit::max_move_points(cx.gs, u),
						"Unit::ai_move_settler",
					) + 1;
				}
				if turns > reach {
					continue;
				}
			}
			best = v;
			best_x = tx;
			best_y = ty;
		}
		let here = |gs: &GameState, x: i32, y: i32| at(gs) == (x, y);
		if in_map(&cx.gs.scenario.map, best_x, best_y)
			&& here(cx.gs, best_x, best_y)
			&& !enemy_near(cx.gs, false, false, scan_settler)
		{
			found(cx);
			return;
		}

		if enemy_near(cx.gs, true, true, scan_settler) {
			Unit::escorts_with_it(cx.gs, u, &mut hold, &mut proceed);
			if proceed == 0 {
				if hold == 0 && enemy_near(cx.gs, true, true, scan_escort) {
					wait(cx, state_wait_escort);
					return;
				}
				none(cx.gs);
				escortee_none(cx);
				Unit::set_state(cx, u, state_fortify);
				return;
			}
		}
		let next = i32::from(Unit::pop_next_move(cx, u) as i8);
		if next > 0 {
			Unit::step(cx, u, next, false);
			return;
		}
		if next < 0 {
			wait(cx, state_wait);
			return;
		}
		if Unit::ai_wait_for_escorts(cx, u) {
			return;
		}
		if in_map(&cx.gs.scenario.map, best_x, best_y) {
			if here(cx.gs, best_x, best_y) {
				found(cx);
				return;
			}
			cx.gs.units[u].target_y = best_y;
			cx.gs.units[u].target_x = best_x;
			let d = path(cx, best_x, best_y, path_go, None);
			if d != 0 {
				if d > 0 {
					step(cx, d);
				} else {
					wait(cx, state_wait);
				}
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
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let city_at_ = i;
			i += 1;
			let Some(city) = find_city(cx.gs, city_at_) else {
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
			if path(cx, tx, ty, path_transport, Some(&mut length)) > 0 && length < nearest {
				nearest = length;
				ship = Some(t);
			}
		}
		if let Some(ship) = ship {
			none(cx.gs);
			let (tx, ty) = at_unit(cx.gs, ship);
			let d = path(cx, tx, ty, path_go_transport, None);
			if d != 0 {
				if d > 0 {
					step(cx, d);
				} else {
					wait(cx, state_wait);
				}
				return;
			}
		}
		// The nearest site of its landmass, the best of the nearest.
		best = 0;
		nearest = 9999;
		best_x = -1;
		best_y = -1;
		let count = i32::from(cx.gs.scenario.map.tile_count);
		for i in 0..count {
			let map = &cx.gs.scenario.map;
			let half = map.width >> 1;
			if half == 0 {
				divide_error("Unit::ai_move_settler");
			}
			let y = (i64::from(i) / i64::from(half)) as i32;
			let x = ((i64::from(i) % i64::from(half)) * 2 + i64::from(y & 1)) as i32;
			if cx.gs.tiles[map.tile_at(cx.gs, x, y)].get_landmass() != home {
				continue;
			}
			let (tx, ty) = (x & 0xFFFF, y & 0xFFFF);
			if !Unit::site_unclaimed(cx.gs, u, tx, ty) {
				continue;
			}
			let v = site(cx.gs, tx, ty);
			if v <= 0 || path(cx, tx, ty, path_measure, Some(&mut length)) <= 0 {
				continue;
			}
			let moves = length;
			if moves < nearest || (moves == nearest && v > best) {
				best = v;
				nearest = moves;
				best_x = tx;
				best_y = ty;
			}
		}
		if in_map(&cx.gs.scenario.map, best_x, best_y) {
			cx.gs.units[u].target_x = best_x;
			cx.gs.units[u].target_y = best_y;
			let d = path(cx, best_x, best_y, path_go, None);
			if d > 0 {
				step(cx, d);
				return;
			}
		}
		wait(cx, state_wait);
	}
}

fn at_unit(gs: &GameState, u: UnitRef) -> (i32, i32) {
	(gs.units[u].x, gs.units[u].y)
}

#[cfg(test)]
mod tests;
