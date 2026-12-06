//! The AI's city sites: their values, claims and the settlers that found
//! them.

use civ3_game::biq::terrain::Terrain;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::map::map::city_at;
use civ3_game::map::occupancy::{combat_occupier_at, count_units_at};
use civ3_game::map::{Map, Tile};
use civ3_game::player::Player;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit};
use civ3_game::unit::Unit;

use super::{city_xy, neighbor, owner, seed, type_named, unit_named, xy};
use crate::harness::{Harness, Record, RuleEdits};

fn site_value(gs: &mut GameState, x: i32, y: i32, player: i32) -> i32 {
	Game::city_site_value(gs, x, y, player, false, None)
}

pub fn test_city_sites(h: &mut Harness) {
	h.load_save("saves/rome_borders_buildings.SAV");
	let (mut own_city, mut foreign, mut open) = (false, false, false);
	let height = h.gs.scenario.map.height;
	let mut y = 0;
	while y < height && !(own_city && foreign && open) {
		let mut x = y & 1;
		while x < h.gs.scenario.map.width && !(own_city && foreign && open) {
			let (cx, cy) = (x, y);
			x += 2;
			let gs = &*h.gs;
			let tile = &gs.tiles[tile_at(gs, cx, cy)];
			if tile.is_water() != 0 {
				continue;
			}
			let o = i32::from(tile.get_territory());
			let has_city = tile.has_city();
			let name;
			if !own_city && o == 1 && has_city {
				name = "occupied_city";
				own_city = true;
			} else if !foreign && o > 1 && !has_city {
				name = "foreign_territory";
				foreign = true;
			} else if !open
				&& o == 0
				&& !has_city
				&& tile.unit == -1
				&& Map::city_site_blocked(gs, cx, cy, 1, true) == 0
			{
				name = "open_land";
				open = true;
			} else {
				continue;
			}
			// Settlers score a site for their owner. The separate map
			// slot scores starting sites without a player (0x005d3830).
			h.set_game_rng(seed);
			let value = site_value(&mut h.gs, cx, cy, 1);
			let r = Record::new()
				.add("x", cx)
				.add("y", cy)
				.add("value", value)
				.hex("rng", h.game_rng());
			h.check(name, r);
		}
		y += 1;
	}
	h.require(
		own_city && foreign && open,
		"Saved map has all three site types",
	);
}

pub fn test_site_radius(h: &mut Harness) {
	let score = |h: &mut Harness, name: &str, x: i32, y: i32, o: i32| {
		h.set_game_rng(seed);
		let value = site_value(&mut h.gs, x, y, o);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("owner", o)
			.add("value", value)
			.hex("rng", h.game_rng());
		h.check(name, r);
	};
	// 0x0044258c excludes sites with a city in the first 25 tiles.
	// 0x0044262d excludes four foreign tiles outside the first ring.
	h.load_save("saves/rome_borders_buildings.SAV");
	score(h, "city_in_radius", 48, 52, 5);
	score(h, "three_foreign_tiles", 46, 60, 5);
	score(h, "four_foreign_tiles", 48, 62, 5);
	// 0x00442640 excludes sites that overlap ten or more tiles of
	// other cities' workable areas, even without a city in the radius.
	h.load_save("saves/benchmark_civ3complete.SAV");
	score(h, "nine_city_area_tiles", 98, 36, 1);
	score(h, "ten_city_area_tiles", 117, 29, 1);
}

pub fn test_site_advice_details(h: &mut Harness) {
	h.load_save("saves/persia_before_first_city.SAV");
	for id in 0..=h.gs.unit_list.last {
		let Some(settler) = find_unit(&h.gs, id) else {
			continue;
		};
		if h.gs.units[settler].owner != 1 || !unit_named(&h.gs, settler, "Settler") {
			continue;
		}
		// The tutorial asks for the score and details at the settler's
		// own position using a zeroed eleven-word buffer (0x005b1050).
		let mut values = [0i32; 11];
		h.set_game_rng(seed);
		let (x, y) = xy(&h.gs, settler);
		let o = h.gs.units[settler].owner;
		let value = Game::city_site_value(&mut h.gs, x, y, o, false, Some(&mut values));
		h.require(
			value > 0,
			"The settler's starting tile is a valid city site",
		);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("value", value)
			.add("food", values[0])
			.add("shields", values[1])
			.add("commerce", values[2])
			.add("fresh_water", values[3])
			.add("sea", values[4])
			.add("luxuries", values[5])
			.add("food_shields", values[6])
			.add("food_commerce", values[7])
			.add("rich", values[8])
			.add("some", values[9])
			.add("barren", values[10])
			.hex("rng", h.game_rng());
		h.check("tutorial_settler_details", r);
		return;
	}
	h.require(false, "Persia has a settler before its first city");
}

pub fn test_start_sites(h: &mut Harness) {
	h.load_save("saves/rome_borders_buildings.SAV");
	// The original map slot uses the stricter rating, without a player.
	// Water on the tile skips the reductions at 0x004431c3/0x004431d3.
	// Desert adds a second reduction at 0x0044324c.
	for (name, x, y) in [
		("fresh_water", 24, 80),
		("near_water", 26, 68),
		("distant_water", 38, 62),
		("fresh_water_desert", 80, 56),
	] {
		h.set_game_rng(seed);
		let value = Map::city_site_value(&mut h.gs, x, y);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("value", value)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
	// These tiles are from a freshly generated world, before any city
	// occupies the land. The low score is still a valid site.
	h.load_save("saves/persia_before_first_city.SAV");
	// 0x00442c7c rejects unimprovable terrain. The original divides for
	// adjacent water (0x00442d51), missing luxury (0x00442e21), and
	// surrounding jungle (0x00442ef2), then checks food and shield
	// thresholds at 0x00443152 and 0x00443168.
	for (name, x, y) in [
		("unsettled_grassland", 27, 17),
		("unsettled_ocean", 4, 4),
		("jungle_cannot_irrigate", 20, 42),
		("coast_with_luxury", 26, 24),
		("inland_with_luxury", 27, 73),
		("inland_without_luxury", 70, 80),
		("surrounding_jungle", 19, 43),
		("no_good_food_tiles", 85, 69),
		("one_good_food_tile", 49, 37),
		("one_good_shield_tile", 78, 74),
		("two_good_shield_tiles", 84, 70),
	] {
		let tile = tile_at(&h.gs, x, y);
		h.set_game_rng(seed);
		let value = Map::city_site_value(&mut h.gs, x, y);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("value", value)
			.add("terrain", h.gs.tiles[tile].terrain_type())
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

pub fn test_irrigable_starting_terrain(h: &mut Harness) {
	h.load_save("saves/persia_before_first_city.SAV");
	for (name, terrain, x, y) in [
		("irrigable_jungle", Terrain::jungle, 20, 42),
		("irrigable_tundra", Terrain::tundra, 75, 85),
	] {
		let tile = tile_at(&h.gs, x, y);
		h.require(
			h.gs.tiles[tile].terrain_type() as u32 == terrain,
			"The saved tile has the expected terrain",
		);
		// The TERR reader accepts these yields at 0x00596490. Irrigation
		// passes 0x00442c7c, so the original scores Jungle and Tundra
		// with their reductions at 0x00443212 and 0x00443287.
		let at = terrain as usize;
		let rules = RuleEdits::new(h);
		rules.set(
			h,
			move |gs| &mut gs.scenario.terrains.as_mut().unwrap()[at].irrigation_bonus,
			1,
		);
		rules.set(
			h,
			move |gs| &mut gs.scenario.terrains.as_mut().unwrap()[at].food,
			2,
		);
		rules.set(
			h,
			move |gs| &mut gs.scenario.terrains.as_mut().unwrap()[at].shields,
			1,
		);
		h.require(
			h.gs.tiles[tile].irrigation_bonus(&h.gs) == 1,
			"The scenario permits irrigation here",
		);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		let score = Map::city_site_value(&mut h.gs, x, y);
		h.require(
			score > 1,
			"The site reaches the terrain reductions above the score floor",
		);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("terrain", terrain)
			.add("score", score)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
		rules.restore(h);
	}
}

pub fn test_island_without_site(h: &mut Harness) {
	h.load_save("saves/pacific_stealth_attack.SAV");
	// City production passes its own landmass (0x0042c8a0). The
	// island holding city 19 has no eligible second site for its owner.
	let city = find_city(&h.gs, 19);
	h.require(city.is_some(), "Saved island city is present");
	let city = city.unwrap();
	let (cx, cy) = city_xy(&h.gs, city);
	let landmass = i32::from(h.gs.tiles[tile_at(&h.gs, cx, cy)].get_landmass());
	let o = owner(&h.gs, city);
	h.set_game_rng(seed);
	let available = Player::landmass_has_site(&mut h.gs, o, landmass);
	let r = Record::new()
		.add("owner", h.gs.players[o as usize].id)
		.add("landmass", landmass)
		.add("available", available)
		.hex("rng", h.game_rng());
	h.check("occupied_island", r);
}

pub fn test_chokepoint_score(h: &mut Harness) {
	h.load_save("saves/persia_before_first_city.SAV");
	const cx: i32 = 62;
	const cy: i32 = 8;
	const x_radius: i32 = 14;
	const y_radius: i32 = 8;
	for y in cy - y_radius..=cy + y_radius {
		let mut x = cx - x_radius + (y & 1);
		while x <= cx + x_radius {
			let tile = tile_at(&h.gs, x, y);
			let clear = h.gs.tiles[tile].is_water() != 0
				&& h.gs.tiles[tile].get_resource() == -1
				&& count_units_at(&mut h.gs, x, y, 0, -1, -1, -1) == 0;
			h.require(clear, "The saved water around the custom island is clear");
			x += 2;
		}
	}
	// The tile's terrain slot (0x128) also paints the custom world's
	// terrain, then the original finds and marks its landmasses.
	for y in cy - 5..=cy + 5 {
		let mut x = cx - 12 + (y & 1);
		while x <= cx + 12 {
			if !(x > cx - 2 && x < cx + 2 && (x != cx || y != cy)) {
				let tile = tile_at(&h.gs, x, y);
				Tile::set_terrain_at(&mut h.cx(), tile, Tile::grassland, x, y);
			}
			x += 2;
		}
	}
	Map::find_landmasses(&mut h.gs);
	Map::mark_chokepoints(&mut h.cx());
	let bridge = &h.gs.tiles[tile_at(&h.gs, cx, cy)];
	h.require(
		bridge.is_water() == 0 && bridge.is_chokepoint() != 0,
		"The original marks the one-tile land bridge",
	);
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	// The settler's site scorer adds four for this path (0x004426c0).
	let value = site_value(&mut h.gs, cx, cy, 1);
	h.require(value > 0, "The bridge remains a legal city site");
	let r = Record::new()
		.add("x", cx)
		.add("y", cy)
		.add("value", value)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("land_chokepoint", r);
}

pub fn test_first_settler(h: &mut Harness) {
	h.load_save("saves/persia_before_first_city.SAV");
	for id in 0..=h.gs.unit_list.last {
		let Some(settler) = find_unit(&h.gs, id) else {
			continue;
		};
		let owner_id = h.gs.units[settler].owner as u32;
		if owner_id == 0 || h.gs.game.human_players & (1 << owner_id) != 0 {
			continue;
		}
		let o = owner_id as i32;
		if h.gs.players[o as usize].city_count != 0 || !unit_named(&h.gs, settler, "Settler") {
			continue;
		}
		let (x, y) = xy(&h.gs, settler);
		let settler_type = h.gs.units[settler].r#type;
		// The AI's first-city branch at 0x0045f630 checks that its
		// starting tile permits founding before the site search.
		h.require(
			Map::city_site_blocked(&h.gs, x, y, o, true) == 0,
			"Rival's first settler can found on its starting tile",
		);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		Unit::ai_move_settler(&mut h.cx(), settler);
		let city = city_at(&h.gs, x, y);
		let p = &h.gs.players[o as usize];
		let r = Record::new()
			.add("owner", owner_id)
			.add("x", x)
			.add("y", y)
			.add("cities", p.city_count)
			.add(
				"capital",
				city.is_some_and(|c| p.capital == h.gs.cities[c].id),
			)
			.add("settler_survives", find_unit(&h.gs, id).is_some())
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check("first_city", r);
		h.require(
			city.is_some() && h.gs.players[o as usize].flags & 4 != 0,
			"The rival founds its capital and can expand",
		);
		// A built settler starts at its own city. The debug unit creator
		// can supply it without taking more turns in the saved world.
		let second = Player::spawn_unit(&mut h.cx(), o, settler_type, x, y, -1, -1, 1, 0, -1);
		h.require(second.is_some(), "The next settler starts in the capital");
		let second_id = h.gs.units[second.unwrap()].id;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// 0x0045f630 scores nearby land that a path reaches in time,
		// then takes one step towards the chosen site.
		Unit::ai_move_settler(&mut h.cx(), second.unwrap());
		let after = find_unit(&h.gs, second_id);
		h.require(
			after.is_some_and(|a| xy(&h.gs, a) != (x, y)),
			"The second settler leaves the capital",
		);
		let a = &h.gs.units[after.unwrap()];
		let r = Record::new()
			.add("owner", owner_id)
			.add("capital_x", x)
			.add("capital_y", y)
			.add("step_x", a.x)
			.add("step_y", a.y)
			.add("target_x", a.target_x)
			.add("target_y", a.target_y)
			.add("cities", h.gs.players[o as usize].city_count)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check("leaves_for_next_city", r);
		return;
	}
	h.require(
		false,
		"Save has a rival's first settler before the first AI turn",
	);
}

pub fn test_settler_in_full_empire(h: &mut Harness) {
	for can_grow in [false, true] {
		h.load_save("saves/benchmark_civ3complete.SAV");
		let settler_type = type_named(&h.gs, "Settler");
		h.require(settler_type >= 0, "The default rules include a settler");
		let mut checked = false;
		for id in 0..=h.gs.city_list.last {
			let Some(city) = find_city(&h.gs, id) else {
				continue;
			};
			let o = owner(&h.gs, city);
			if h.gs.game.human_players & (1u32 << h.gs.players[o as usize].id) != 0 {
				continue;
			}
			let optimal = Player::optimal_city_count(&mut h.gs, o);
			let p = &h.gs.players[o as usize];
			if p.city_count < 2 * optimal && p.flags & 4 != 0 {
				continue;
			}
			if City::not_capped_or_starving(&mut h.gs, city) != can_grow {
				continue;
			}
			// A built settler starts in its owner's city. The city-count
			// and expansion checks at 0x0045f6ca/0x0045f6e4 send it to
			// the city's growth check instead of the site search.
			let (cx, cy) = city_xy(&h.gs, city);
			let settler =
				Player::spawn_unit(&mut h.cx(), o, settler_type, cx, cy, -1, -1, 1, 0, -1);
			h.require(settler.is_some(), "Settler is in an established rival city");
			let settler = settler.unwrap();
			let settler_id = h.gs.units[settler].id;
			let before = h.gs.cities[city].population.size;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			Unit::ai_move_settler(&mut h.cx(), settler);
			let r = Record::new()
				.add("city", id)
				.add(
					"population_added",
					h.gs.cities[city].population.size - before,
				)
				.add("settler_survives", find_unit(&h.gs, settler_id).is_some())
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(
				if can_grow {
					"join_city"
				} else {
					"disband_in_city"
				},
				r,
			);
			checked = true;
			break;
		}
		h.require(
			checked,
			"Saved rival city exercises the expected growth branch",
		);
	}
}

pub fn test_settler_claims(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let america = 5;
	let america_id = h.gs.players[america as usize].id;
	let settler = (0..=h.gs.unit_list.last)
		.filter_map(|id| find_unit(&h.gs, id))
		.find(|&u| h.gs.units[u].owner == america_id && unit_named(&h.gs, u, "Settler"));
	h.require(settler.is_some(), "America has a settler near Washington");
	let settler = settler.unwrap();
	let (sx, sy) = xy(&h.gs, settler);
	let home = i32::from(h.gs.tiles[tile_at(&h.gs, sx, sy)].get_landmass());
	h.set_game_rng(seed);
	let home_available = Player::landmass_has_site(&mut h.gs, america, home);
	let r = Record::new()
		.add("landmass", home)
		.add("available", home_available)
		.hex("rng", h.game_rng());
	h.check_in("player_landmass_has_site", "0x00449cf0", "settler_home", r);
	h.require(
		home_available,
		"The settler's landmass has a buildable site",
	);
	// The settler searches within three tiles outside its territory. This
	// site's claim therefore also lies inside the second settler's search.
	for n in 1..49 {
		let (x, y) = neighbor(&h.gs, sx, sy, n);
		if !h.gs.scenario.map.in_bounds(x, y) {
			continue;
		}
		let tile = &h.gs.tiles[tile_at(&h.gs, x, y)];
		if i32::from(tile.get_landmass()) != home || tile.unit != -1 {
			continue;
		}
		if site_value(&mut h.gs, x, y, america_id) <= 0
			|| !Unit::site_unclaimed(&mut h.gs, settler, x, y)
		{
			continue;
		}
		// The normal setter checks that the site is free before marking
		// the target (`civ3_game::unit::unit_slots`, unit_set_target).
		Unit::set_target(&mut h.gs, settler, x, y);
		let s = &h.gs.units[settler];
		h.require(
			s.target_x == x && s.target_y == y,
			"The first settler takes the site",
		);
		let stype = s.r#type;
		let second = Player::spawn_unit(&mut h.cx(), america, stype, sx, sy, -1, -1, 1, 0, -1);
		h.require(second.is_some(), "Another settler shares its tile");
		let second = second.unwrap();
		h.set_game_rng(seed);
		let own_claim = Unit::site_unclaimed(&mut h.gs, settler, x, y);
		let other_claim = Unit::site_unclaimed(&mut h.gs, second, x, y);
		Unit::set_target(&mut h.gs, second, x, y);
		let s2 = &h.gs.units[second];
		let r = Record::new()
			.add("own_claim_is_ignored", own_claim)
			.add("other_claim_is_ignored", other_claim)
			.add("second_x", s2.target_x)
			.add("second_y", s2.target_y)
			.hex("rng", h.game_rng());
		h.check("claimed_by_another_settler", r);

		// Dispatch the second settler from the same position. The
		// move's search must account for the first settler's claim.
		let second_id = h.gs.units[second].id;
		let old_city_count = h.gs.players[america as usize].city_count;
		h.gs.game.preferences = 0;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		Unit::ai_move_settler(&mut h.cx(), second);
		let after = find_unit(&h.gs, second_id);
		let gs = &*h.gs;
		let field = |f: fn(&Unit) -> i32| after.map_or(-1, |a| f(&gs.units[a]));
		let r = Record::new()
			.add("still_a_unit", after.is_some())
			.add("state", field(|u| u.state))
			.add("x", field(|u| u.x))
			.add("y", field(|u| u.y))
			.add("target_x", field(|u| u.target_x))
			.add("target_y", field(|u| u.target_y))
			.add(
				"cities_changed",
				gs.players[america as usize].city_count - old_city_count,
			)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in(
			"unit_ai_move_settler",
			"0x0045f630",
			"move_with_claimed_site",
			r,
		);
		return;
	}
	h.require(false, "A vacant, unclaimed city site exists");
}

/// The tile at (x, y) made grassland without a resource, as a custom map
/// can have it, by the generator's terrain setter.
fn make_grassland(h: &mut Harness, x: i32, y: i32) {
	let tile = tile_at(&h.gs, x, y);
	Tile::set_resource(&mut h.gs, tile, -1);
	Tile::set_terrain_at(&mut h.cx(), tile, Tile::grassland, -1, -1);
}

pub fn test_wrapped_site_claim(h: &mut Harness) {
	for wraps in [true, false] {
		h.load_save("saves/persia_before_first_city.SAV");
		let persia = 1;
		let persia_id = h.gs.players[persia as usize].id;
		let saved = find_unit(&h.gs, 0);
		h.require(
			saved.is_some_and(|s| h.gs.units[s].owner == persia_id),
			"The saved start has Persia's settler",
		);
		let saved = saved.unwrap();
		// The WMAP reader accepts the scenario's wrap flags (0x005d9580).
		let map = &mut h.gs.scenario.map;
		if wraps {
			map.wrap_flags |= Map::wraps_x;
		} else {
			map.wrap_flags &= !Map::wraps_x;
		}
		let (width, height) = (map.width, map.height);
		let y = height / 2;
		let west = y & 1;
		let east = width - 2 + west;
		// A custom map can have grassland on its east and west edges.
		// Use the generator's terrain setter before numbering the
		// landmasses (0x005eb7d0), keeping the saved units and starts.
		for row in y - 4..=y + 4 {
			let mut x = row & 1;
			while x < width {
				if !(x >= 8 && x < width - 8) {
					let tile = &h.gs.tiles[tile_at(&h.gs, x, row)];
					if tile.is_water() != 0 {
						h.require(tile.unit == -1, "The scenario's new grassland has no ship");
						make_grassland(h, x, row);
					}
				}
				x += 2;
			}
		}
		Map::find_landmasses(&mut h.gs);
		if wraps {
			let landmass = |x| h.gs.tiles[tile_at(&h.gs, x, y)].get_landmass();
			h.require(
				landmass(west) == landmass(east),
				"The west and east sites share land when wrapped",
			);
		}
		for x in [west, east] {
			let free = h.gs.tiles[tile_at(&h.gs, x, y)].unit == -1;
			let value = site_value(&mut h.gs, x, y, persia_id);
			h.require(free && value > 0, "Both ends of the map offer a legal site");
		}
		// The original debug creator (0x004e6cb0) supplies both
		// settlers. The normal target setter records the west claim.
		let stype = h.gs.units[saved].r#type;
		let claimant = Player::spawn_unit(&mut h.cx(), persia, stype, west, y, -1, -1, 1, 0, -1);
		let other = Player::spawn_unit(&mut h.cx(), persia, stype, east, y, -1, -1, 1, 0, -1);
		h.require(
			claimant.is_some() && other.is_some(),
			"Both settlers are on their city sites",
		);
		let (claimant, other) = (claimant.unwrap(), other.unwrap());
		h.set_game_rng(0x7fed_cba9);
		h.set_crt_rng(0x7fed_cba9);
		let before = Unit::site_unclaimed(&mut h.gs, other, east, y);
		Unit::set_target(&mut h.gs, claimant, west, y);
		let c = &h.gs.units[claimant];
		h.require(
			c.target_x == west && c.target_y == y,
			"The west settler claimed the site",
		);
		let east_free = Unit::site_unclaimed(&mut h.gs, other, east, y);
		let r = Record::new()
			.add("west", west)
			.add("east", east)
			.add("y", y)
			.add("free_before", before)
			.add("free_after", east_free)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if wraps {
				"across_wrapped_edge"
			} else {
				"across_flat_map"
			},
			r,
		);
	}
}

pub fn test_site_occupancy(h: &mut Harness) {
	const x: i32 = 46;
	const y: i32 = 60;
	const america: i32 = 5;
	const rome: i32 = 1;
	const rifleman: i32 = 124;
	for (name, occupant) in [
		("unoccupied_neighbour", -1),
		("friendly_neighbour", america),
		("foreign_neighbour", rome),
	] {
		h.load_save("saves/rome_borders_buildings.SAV");
		h.require(
			super::type_name_is(&h.gs, rifleman, "Rifleman"),
			"Rome and America have the stock Rifleman type",
		);
		// This is the existing American city-site case with three
		// foreign-owned tiles. Choose an empty neutral adjacent land
		// tile whose occupant can change without adding foreign land.
		let (mut nx, mut ny) = (-1, -1);
		for i in 1..9 {
			let (mut dx, mut dy) = (0, 0);
			civ3_game::map::map::neighbor_offset(i, &mut dx, &mut dy);
			let (tx, ty) = (x + dx, y + dy);
			h.require(
				h.gs.scenario.map.in_bounds(tx, ty),
				"The site is away from the map edge",
			);
			let tile = &h.gs.tiles[tile_at(&h.gs, tx, ty)];
			if tile.is_water() != 0
				|| tile.get_territory() != 0
				|| tile.unit != -1
				|| tile.city_area != -1
			{
				continue;
			}
			nx = tx;
			ny = ty;
			break;
		}
		h.require(nx >= 0, "An unoccupied neutral land tile adjoins the site");
		if occupant >= 0 {
			// The game's debug creator can place a Rifleman on neutral
			// land for either owner (0x004e6cb0).
			let unit =
				Player::spawn_unit(&mut h.cx(), occupant, rifleman, nx, ny, -1, -1, 0, 0, -1);
			h.require(unit.is_some(), "The Rifleman occupies the neutral tile");
		}
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The original site scorer asks 0x0056d340 for visible combat
		// occupants in the city area and subtracts foreign occupiers.
		let occupant_at = combat_occupier_at(&mut h.gs, nx, ny, america, true);
		let value = site_value(&mut h.gs, x, y, america);
		let r = Record::new()
			.add("neighbor_x", nx)
			.add("neighbor_y", ny)
			.add("occupant", occupant_at)
			.add("value", value)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

pub fn test_vertical_site_claim(h: &mut Harness) {
	for wraps in [true, false] {
		h.load_save("saves/persia_before_first_city.SAV");
		let persia = 1;
		let persia_id = h.gs.players[persia as usize].id;
		let saved = find_unit(&h.gs, 0);
		h.require(
			saved.is_some_and(|s| h.gs.units[s].owner == persia_id),
			"The saved start has Persia's settler",
		);
		let saved = saved.unwrap();
		// WMAP allows north-south wrapping independently of east-west
		// wrapping (0x005d9580). Add legal grassland at both ends via
		// the terrain setter and then renumber the landmasses (0x005eb7d0).
		let flat = h.gs.scenario.map.wrap_flags & !Map::wraps_y;
		let flags = RuleEdits::new(h);
		flags.set(
			h,
			|gs| &mut gs.scenario.map.wrap_flags,
			if wraps { flat | Map::wraps_y } else { flat },
		);
		let (width, height) = (h.gs.scenario.map.width, h.gs.scenario.map.height);
		let center = (width / 2) & !1;
		let south = height - 1;
		let south_x = center + (south & 1);
		for y in 0..=south {
			if y > 5 && y < south - 5 {
				continue;
			}
			let mut x = center - 8 + (y & 1);
			while x <= center + 8 {
				h.require(
					h.gs.tiles[tile_at(&h.gs, x, y)].unit == -1,
					"The custom terrain alters no saved unit's tile",
				);
				make_grassland(h, x, y);
				x += 2;
			}
		}
		Map::find_landmasses(&mut h.gs);
		for y in [0, south] {
			let x = center + (y & 1);
			let value = site_value(&mut h.gs, x, y, persia_id);
			h.require(value > 0, "Both ends of the map offer a legal site");
		}
		// The original debug creator at 0x004e6cb0 puts each settler on
		// its site. The target setter gives the northern one its claim.
		let r#type = h.gs.units[saved].r#type;
		let north = Player::spawn_unit(&mut h.cx(), persia, r#type, center, 0, -1, -1, 1, 0, -1);
		let other = Player::spawn_unit(
			&mut h.cx(),
			persia,
			r#type,
			south_x,
			south,
			-1,
			-1,
			1,
			0,
			-1,
		);
		h.require(
			north.is_some() && other.is_some(),
			"Both settlers start on their city sites",
		);
		let (north, other) = (north.unwrap(), other.unwrap());
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		let before = Unit::site_unclaimed(&mut h.gs, other, south_x, south);
		Unit::set_target(&mut h.gs, north, center, 0);
		let n = &h.gs.units[north];
		h.require(
			n.target_x == center && n.target_y == 0,
			"The northern settler claims its site",
		);
		let after = Unit::site_unclaimed(&mut h.gs, other, south_x, south);
		// The original's diagonal distance at 0x0044d450 puts these
		// two nearby sites on opposite sides of the five-tile cutoff.
		let four = Unit::site_unclaimed(&mut h.gs, other, center + 6, 0);
		let five = Unit::site_unclaimed(&mut h.gs, other, center + 7, 1);
		let r = Record::new()
			.add("north_x", center)
			.add("south_x", south_x)
			.add("south_y", south)
			.add("free_before", before)
			.add("free_after", after)
			.add("four_away_free", four)
			.add("five_away_free", five)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if wraps {
				"across_wrapped_poles"
			} else {
				"across_flat_poles"
			},
			r,
		);
		flags.restore(h);
	}
}
