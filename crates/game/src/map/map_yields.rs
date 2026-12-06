//! A tile's yields of food, shields and commerce for a player (the map's
//! map_food_yield_at, map_shield_yield_at and map_commerce_yield_at): its
//! terrain's, a landmark's own, with its improvements, the resource the
//! player sees, a city's tile, the sea, the government's penalty and bonus
//! and the civilization's traits; and whether a city's production counts
//! toward a mobilized player's shield more.
//!
//! The yields read the tile through the map's vtable (tile_xy) for what they
//! ask of it, and by tile_at's index on the game's map for its terrain and
//! its resource, as the original does; `assume_improved` (the AI's view of a
//! tile it would improve) counts the irrigation, mine or road it lacks.

use crate::biq::government::Government;
use crate::biq::terrain::Terrain;
use crate::biq::unit_type::UnitType;
use crate::biq::worker_job::WorkerJob;
use crate::city::{City, CityRef, find_city};
use crate::map::{Map, Tile, TileRef};
use crate::player::Player;
use crate::player::player_queries::viewer_has_tech;
use crate::state::{GameState, scenario};

// The civilizations' traits that the yields ask: commercial (more commerce
// in a city's tile), industrious (more shields there), agricultural (more
// food in a city's and an irrigated desert's) and seafaring (more commerce
// in a city on a large sea's coast).
const commercial: i32 = 1;
const industrious: i32 = 5;
const agricultural: i32 = 6;
const seafaring: i32 = 7;
// The flags of the improvements that a sea tile of a city's area counts (a
// harbour's food, an offshore platform's shields, a commercial dock's
// commerce) [guess: which improvements have them].
const sea_food: u32 = 0x100_0000;
const sea_shields: u32 = 0x80_0000;
const sea_commerce: u32 = 0x200_0000;
/// The small wonders' flag that adds commerce to every tile of a city's
/// area with commerce [guess: Colossus-like].
const wonder_commerce: u32 = 0x20;
/// A sea of more than so many tiles is no lake.
const lake_tiles: i32 = 20;
/// The government's penalty takes one from a yield above this.
const penalty_above: i32 = 2;
/// A city's production order of a unit (City::OrderType).
const order_unit: i32 = 2;

/// The game's map's tile at (x, y) by tile_at's index.
fn game_tile(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}

/// The tile through the map's vtable (tile_xy).
fn tile_xy(gs: &GameState, x: i32, y: i32) -> &Tile {
	&gs.tiles[gs.scenario.map.tile_xy(x, y)]
}

/// A field of the tile's TERR record, or of its landmark's: is_landmark
/// asked first, then the terrain's type.
fn terrain_value(
	gs: &GameState,
	t: TileRef,
	plain: fn(&Terrain) -> i32,
	landmark: fn(&Terrain) -> i32,
) -> i32 {
	let is_landmark = gs.tiles[t].is_landmark() != 0;
	let r#type = gs.tiles[t].terrain_type();
	let rec = scenario::terrain(gs, r#type);
	if is_landmark {
		landmark(rec)
	} else {
		plain(rec)
	}
}

fn has_tech(gs: &GameState, player: i32, tech: i32) -> bool {
	viewer_has_tech(gs, player, tech)
}

/// The tile's resource where the player knows its tech, else -1.
fn resource_seen(gs: &GameState, t: TileRef, player: i32) -> i32 {
	let resource = gs.tiles[t].resource;
	if resource == -1 || !has_tech(gs, player, scenario::resource(gs, resource).required_tech) {
		return -1;
	}
	gs.tiles[t].resource
}

/// The player's civilization's trait, through its record's vtable. A city's
/// tile whose city the list lacks, which only an edited save gives, has no
/// owner (-1) and so no trait, where the original reads the player before
/// the players.
fn r#trait(gs: &GameState, player: i32, which: i32) -> bool {
	let Some(p) = gs.players.get(player as u32 as usize) else {
		return false;
	};
	scenario::civilization(gs, p.race).has_trait(which) as u8 != 0
}

fn government_of(gs: &GameState, player: i32) -> &Government {
	scenario::government(gs, gs.players[player as usize].government)
}

/// The railroad's tech, which an irrigated or mined tile with a railroad
/// needs for its yield more.
fn railroad_tech(gs: &GameState) -> i32 {
	scenario::record(&gs.scenario.worker_jobs, WorkerJob::railroad).required_tech
}

/// A sea tile's landmass, of the game's map's tile there, is a large sea.
fn large_sea(gs: &GameState, x: i32, y: i32) -> bool {
	let landmass = gs.tiles[game_tile(gs, x, y)].get_landmass();
	gs.continents[gs.scenario.map.continent(i32::from(landmass))].tile_count > lake_tiles
}

/// The city on the tile at (x, y), by the city list.
fn city_there(gs: &GameState, x: i32, y: i32) -> Option<CityRef> {
	find_city(
		&gs.city_list,
		i32::from(tile_xy(gs, x, y).get_city() as i16),
	)
}

/// The city's level by its size: 0 a town, 1 a city, 2 a metropolis.
fn level_of(gs: &GameState, city: CityRef) -> i32 {
	let size = gs.cities[city].population.size;
	if size > gs.scenario.rules.city_level_max_size[1] {
		return 2;
	}
	if size > gs.scenario.rules.city_level_max_size[0] {
		1
	} else {
		0
	}
}

fn golden_age(gs: &GameState, player: i32) -> bool {
	gs.game.turn < gs.players[player as usize].golden_age_end
}

/// Whether the city builds a unit that a mobilized owner's yield counts,
/// which builds_for_mobilization gives; the shields ask it here, holding the
/// game's state only for reading.
fn mobilization_build(gs: &GameState, city: CityRef) -> bool {
	let c = &gs.cities[city];
	if gs.players[usize::from(c.owner)].mobilized != 1 {
		return false;
	}
	if c.order.r#type != order_unit {
		return false;
	}
	let t = scenario::unit_type(gs, c.order.id);
	if t.capacity > 0
		&& !t.has_ability(UnitType::carries_only_aircraft as i32)
		&& !t.has_ability(UnitType::carries_only_tactical_missiles as i32)
	{
		return false;
	}
	if t.attack > 0 || t.defence > 0 || t.bombard_strength > 0 {
		return true;
	}
	t.has_ability(UnitType::nuclear as i32)
}

impl City {
	/// Whether the city builds a unit that a mobilized owner's yield counts:
	/// of an attack, a defence or a bombardment, or of ability 0x10, but a
	/// transport (of a capacity) only of ability 8 or 0x18.
	pub fn builds_for_mobilization(gs: &mut GameState, city: CityRef) -> bool {
		mobilization_build(gs, city)
	}
}

impl Map {
	/// Tile yields for the player and city; assume_improved counts missing
	/// irrigation, mine, or road.
	pub fn food_yield_at(
		gs: &GameState,
		x: i32,
		y: i32,
		_terrain: i32,
		player: i32,
		assume_improved: i32,
		city: Option<CityRef>,
	) -> i32 {
		if tile_xy(gs, x, y).has_pollution(0) != 0 {
			return 0;
		}
		let t = game_tile(gs, x, y);
		let resource = resource_seen(gs, t, player);
		let mut food = terrain_value(gs, t, |r| r.food, |r| r.landmark_food);
		if food > 0 && tile_xy(gs, x, y).has_craters(0) != 0 {
			food -= 1;
		}
		if tile_xy(gs, x, y).has_irrigation(0) != 0 || assume_improved != 0 {
			let bonus = terrain_value(
				gs,
				t,
				|r| r.irrigation_bonus,
				|r| r.landmark_irrigation_bonus,
			);
			food += bonus;
			if bonus > 0
				&& (tile_xy(gs, x, y).has_railroad(gs, 0) != 0 || assume_improved != 0)
				&& has_tech(gs, player, railroad_tech(gs))
			{
				food += 1;
			}
			if tile_xy(gs, x, y).terrain_type() == Tile::desert && r#trait(gs, player, agricultural)
			{
				food += 1;
			}
		}
		if resource != -1 {
			food += scenario::resource(gs, resource).food;
		}
		if tile_xy(gs, x, y).is_water() != 0 {
			if !large_sea(gs, x, y) {
				food += 1;
			} else if let Some(city) = city {
				food += City::count_improvements_with_flag(gs, city, sea_food);
			}
		}
		if tile_xy(gs, x, y).has_city() {
			// A city's tile gives the food a citizen eats, whatever it had.
			food = gs.scenario.rules.food_per_citizen;
			let owner = tile_xy(gs, x, y).city_owner(gs);
			if r#trait(gs, owner, agricultural) {
				food += 1;
			}
			tile_xy(gs, x, y).get_city();
		}
		if government_of(gs, player).tile_penalty != 0 {
			// An agricultural civilization's city with fresh water keeps its
			// food.
			let spared = r#trait(gs, player, agricultural)
				&& tile_xy(gs, x, y).has_city()
				&& Map::has_fresh_water(gs, x, y) != 0;
			if !spared && food > penalty_above {
				return (food - 1).max(0);
			}
		}
		food.max(0)
	}

	pub fn shield_yield_at(
		gs: &GameState,
		x: i32,
		y: i32,
		terrain: i32,
		player: i32,
		assume_improved: i32,
		city: Option<CityRef>,
	) -> i32 {
		if tile_xy(gs, x, y).has_pollution(0) != 0 {
			return 0;
		}
		let resource = resource_seen(gs, game_tile(gs, x, y), player);
		let mut shields = terrain_value(
			gs,
			game_tile(gs, x, y),
			|r| r.shields,
			|r| r.landmark_shields,
		);
		if shields > 0 && tile_xy(gs, x, y).has_craters(0) != 0 {
			shields -= 1;
		}
		if tile_xy(gs, x, y).has_mine(0) != 0 || assume_improved != 0 {
			let bonus = terrain_value(
				gs,
				game_tile(gs, x, y),
				|r| r.mining_bonus,
				|r| r.landmark_mining_bonus,
			);
			shields += bonus;
			if bonus > 0
				&& (tile_xy(gs, x, y).has_railroad(gs, 0) != 0 || assume_improved != 0)
				&& has_tech(gs, player, railroad_tech(gs))
			{
				shields += 1;
			}
		}
		if resource != -1 {
			shields += scenario::resource(gs, resource).shields;
		}
		// Grassland's shield: the terrain the caller gives, and the tile's
		// feature 16.
		if terrain == Tile::grassland && tile_xy(gs, x, y).has_feature_16() != 0 {
			shields += 1;
		}
		if tile_xy(gs, x, y).is_water() != 0
			&& large_sea(gs, x, y)
			&& let Some(city) = city
		{
			shields += City::count_improvements_with_flag(gs, city, sea_shields);
		}
		if let Some(here) = city_there(gs, x, y) {
			match level_of(gs, here) {
				1 => {
					r#trait(gs, player, industrious);
					shields += 1;
				}
				2 => {
					shields += if r#trait(gs, player, industrious) {
						3
					} else {
						2
					}
				}
				_ => {}
			}
			if shields < 1 {
				shields = 1;
			}
		}
		if golden_age(gs, player) && shields > 0 {
			shields += 1;
		}
		if let Some(city) = city
			&& shields > 0
			&& mobilization_build(gs, city)
			&& gs.cities[city].order.r#type == order_unit
			&& scenario::unit_type(gs, gs.cities[city].order.id).attack != 0
		{
			shields += 1;
		}
		if government_of(gs, player).tile_penalty != 0 && shields > penalty_above {
			shields -= 1;
		}
		shields.max(0)
	}

	/// The commerce; its capital's and a coastal city's tiles ask the city of
	/// its largest adjacent sea, which holds the game's state whole.
	pub fn commerce_yield_at(
		gs: &mut GameState,
		x: i32,
		y: i32,
		_terrain: i32,
		player: i32,
		assume_improved: i32,
		city: Option<CityRef>,
	) -> i32 {
		if tile_xy(gs, x, y).has_pollution(0) != 0 {
			return 0;
		}
		let resource = resource_seen(gs, game_tile(gs, x, y), player);
		let mut commerce = terrain_value(
			gs,
			game_tile(gs, x, y),
			|r| r.commerce,
			|r| r.landmark_commerce,
		);
		if commerce > 0 && tile_xy(gs, x, y).has_craters(0) != 0 {
			commerce -= 1;
		}
		if tile_xy(gs, x, y).has_road(gs, 0) != 0 || assume_improved != 0 {
			commerce += terrain_value(
				gs,
				game_tile(gs, x, y),
				|r| r.road_bonus,
				|r| r.landmark_road_bonus,
			);
		}
		if resource != -1 {
			commerce += scenario::resource(gs, resource).commerce;
		}
		if tile_xy(gs, x, y).has_river() != 0 {
			commerce += 1;
		}
		if tile_xy(gs, x, y).is_water() != 0
			&& large_sea(gs, x, y)
			&& let Some(city) = city
		{
			commerce += City::count_improvements_with_flag(gs, city, sea_commerce);
		}
		if let Some(here) = city_there(gs, x, y) {
			match level_of(gs, here) {
				1 => {
					commerce += if r#trait(gs, player, commercial) {
						3
					} else {
						1
					}
				}
				2 => {
					commerce += if r#trait(gs, player, commercial) {
						5
					} else {
						2
					}
				}
				_ => {}
			}
			// The capital's tile gives 4 at least, another city's 1.
			let (id, owner) = (gs.cities[here].id, gs.cities[here].owner);
			let least = if id == gs.players[usize::from(owner)].capital {
				4
			} else {
				1
			};
			if commerce < least {
				commerce = least;
			}
			let sea = City::largest_adjacent_sea(gs, here);
			if sea != -1 && landmass_tiles(gs, sea) > lake_tiles {
				let owner = tile_xy(gs, x, y).city_owner(gs);
				if r#trait(gs, owner, seafaring) {
					commerce += 1;
				}
			}
		}
		if golden_age(gs, player) && commerce > 0 {
			commerce += 1;
		}
		if let Some(city) = city
			&& commerce > 0
		{
			commerce += Player::count_wonders_with_flag(gs, player, wonder_commerce, Some(city));
		}
		let gov = government_of(gs, player);
		let (trade_bonus, tile_penalty) = (gov.trade_bonus, gov.tile_penalty);
		if trade_bonus != 0 && commerce > 0 {
			commerce += 1;
		}
		if tile_penalty != 0 && commerce > penalty_above {
			commerce -= 1;
		}
		commerce.max(0)
	}
}

/// The tiles of the map's landmass `index` (its `continents` entry).
fn landmass_tiles(gs: &GameState, index: i32) -> i32 {
	let continents = gs
		.scenario
		.map
		.continents
		.as_ref()
		.expect("the map's landmasses");
	gs.continents[continents[index as usize]].tile_count
}
