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

use crate::biq::building::Building;
use crate::biq::civilization::GameRace;
use crate::biq::government::GovernmentType;
use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::{City, CityRef, find_city};
use crate::map::{Civ3World, Tile, TileRef};
use crate::player::Leader;
use crate::player::player_queries::viewer_has_tech;
use crate::state::{GameState, scenario};

/// A sea of more than so many tiles is no lake.
const LAKE_TILES: i32 = 20;
/// The government's penalty takes one from a yield above this.
const PENALTY_ABOVE: i32 = 2;
/// A city's production order of a unit (City::OrderType).
const ORDER_UNIT: i32 = 2;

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
	tile: TileRef,
	plain: fn(&TerrainInfo) -> i32,
	landmark: fn(&TerrainInfo) -> i32,
) -> i32 {
	let is_landmark = gs.tiles[tile].is_landmark() != 0;
	let r#type = gs.tiles[tile].terrain_type();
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
fn resource_seen(gs: &GameState, tile: TileRef, player: i32) -> i32 {
	let resource = gs.tiles[tile].resource;
	if resource == -1 || !has_tech(gs, player, scenario::resource(gs, resource).required_tech) {
		return -1;
	}
	gs.tiles[tile].resource
}

/// The player's civilization's trait, through its record's vtable.
fn has_civ_bonus(gs: &GameState, player: i32, which: i32) -> bool {
	let race = gs.players[player as usize].race;
	scenario::civilization(gs, race).has_civ_bonus(which)
}

fn government_of(gs: &GameState, player: i32) -> &GovernmentType {
	scenario::government(gs, gs.players[player as usize].government)
}

/// The railroad's tech, which an irrigated or mined tile with a railroad
/// needs for its yield more.
fn railroad_tech(gs: &GameState) -> i32 {
	scenario::record(
		gs.scenario.worker_jobs.as_deref(),
		TerraformImprovement::RAILROAD,
	)
	.required_tech
}

/// A sea tile's landmass, of the game's map's tile there, is a large sea.
fn large_sea(gs: &GameState, x: i32, y: i32) -> bool {
	let landmass = gs.tiles[game_tile(gs, x, y)].continent();
	gs.continents[gs.scenario.map.continent(i32::from(landmass))].tile_count > LAKE_TILES
}

/// The city on the tile at (x, y), by the city list.
fn city_there(gs: &GameState, x: i32, y: i32) -> Option<CityRef> {
	find_city(
		&gs.city_list,
		i32::from(tile_xy(gs, x, y).city_index() as i16),
	)
}

/// The city's level by its size: 0 a town, 1 a city, 2 a metropolis.
fn level_of(gs: &GameState, city: CityRef) -> i32 {
	let size = gs.cities[city].population.size;
	if size > gs.scenario.rules.city_level_max_size[1] {
		return 2;
	}
	i32::from(size > gs.scenario.rules.city_level_max_size[0])
}

fn golden_age(gs: &GameState, player: i32) -> bool {
	gs.game.turn < gs.players[player as usize].golden_age_end
}

/// Whether the city builds a unit that a mobilized owner's yield counts,
/// which builds_for_mobilization gives; the shields ask it here, holding the
/// game's state only for reading.
fn mobilization_build(gs: &GameState, city: CityRef) -> bool {
	let city_data = &gs.cities[city];
	if gs.players[usize::from(city_data.owner)].mobilized != 1 {
		return false;
	}
	if city_data.order.r#type != ORDER_UNIT {
		return false;
	}
	let prototype = scenario::unit_type(gs, city_data.order.id);
	if prototype.capacity > 0
		&& !prototype.has_ability(UnitPrototype::CARRIES_ONLY_AIRCRAFT as i32)
		&& !prototype.has_ability(UnitPrototype::CARRIES_ONLY_TACTICAL_MISSILES as i32)
	{
		return false;
	}
	if prototype.attack > 0 || prototype.defence > 0 || prototype.bombard_strength > 0 {
		return true;
	}
	prototype.has_ability(UnitPrototype::NUCLEAR as i32)
}

impl City {
	/// Whether the city builds a unit that a mobilized owner's yield counts:
	/// of an attack, a defence or a bombardment, or of ability 0x10, but a
	/// transport (of a capacity) only of ability 8 or 0x18.
	pub fn builds_for_mobilization(gs: &mut GameState, city: CityRef) -> bool {
		mobilization_build(gs, city)
	}
}

impl Civ3World {
	/// Tile yields for the player and city; assume_improved counts missing
	/// irrigation, mine, or road.
	pub fn food_yield_at(
		gs: &GameState,
		x: i32,
		y: i32,
		player: i32,
		assume_improved: i32,
		city: Option<CityRef>,
	) -> i32 {
		if tile_xy(gs, x, y).has_pollution(0) {
			return 0;
		}
		let t = game_tile(gs, x, y);
		let resource = resource_seen(gs, t, player);
		let mut food = terrain_value(gs, t, |r| r.food, |r| r.landmark_food);
		if food > 0 && tile_xy(gs, x, y).has_craters(0) {
			food -= 1;
		}
		if tile_xy(gs, x, y).has_irrigation(0) || assume_improved != 0 {
			let bonus = terrain_value(
				gs,
				t,
				|r| r.irrigation_bonus,
				|r| r.landmark_irrigation_bonus,
			);
			food += bonus;
			if bonus > 0
				&& (tile_xy(gs, x, y).has_railroad(gs, 0) || assume_improved != 0)
				&& has_tech(gs, player, railroad_tech(gs))
			{
				food += 1;
			}
			if tile_xy(gs, x, y).terrain_type() == Tile::DESERT
				&& has_civ_bonus(gs, player, GameRace::AGRICULTURAL)
			{
				food += 1;
			}
		}
		if resource != -1 {
			food += scenario::resource(gs, resource).food;
		}
		if tile_xy(gs, x, y).is_water() {
			if !large_sea(gs, x, y) {
				food += 1;
			} else if let Some(city) = city {
				food += City::count_improvements_with_flag(gs, city, Building::WATER_FOOD);
			}
		}
		if tile_xy(gs, x, y).has_city() {
			// A city's tile gives the food a citizen eats, whatever it had.
			food = gs.scenario.rules.food_per_citizen;
			let owner = tile_xy(gs, x, y).city_owner(gs);
			if has_civ_bonus(gs, owner, GameRace::AGRICULTURAL) {
				food += 1;
			}
			tile_xy(gs, x, y).city_index();
		}
		if government_of(gs, player).tile_penalty != 0 {
			// An agricultural civilization's city with fresh water keeps its
			// food.
			let spared = has_civ_bonus(gs, player, GameRace::AGRICULTURAL)
				&& tile_xy(gs, x, y).has_city()
				&& Civ3World::on_lake_or_river(gs, x, y);
			if !spared && food > PENALTY_ABOVE {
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
		if tile_xy(gs, x, y).has_pollution(0) {
			return 0;
		}
		let resource = resource_seen(gs, game_tile(gs, x, y), player);
		let mut shields = terrain_value(
			gs,
			game_tile(gs, x, y),
			|r| r.shields,
			|r| r.landmark_shields,
		);
		if shields > 0 && tile_xy(gs, x, y).has_craters(0) {
			shields -= 1;
		}
		if tile_xy(gs, x, y).has_mine(0) || assume_improved != 0 {
			let bonus = terrain_value(
				gs,
				game_tile(gs, x, y),
				|r| r.mining_bonus,
				|r| r.landmark_mining_bonus,
			);
			shields += bonus;
			if bonus > 0
				&& (tile_xy(gs, x, y).has_railroad(gs, 0) || assume_improved != 0)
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
		if terrain == Tile::GRASSLAND && tile_xy(gs, x, y).has_bonus_shield() {
			shields += 1;
		}
		if tile_xy(gs, x, y).is_water()
			&& large_sea(gs, x, y)
			&& let Some(city) = city
		{
			shields += City::count_improvements_with_flag(gs, city, Building::WATER_SHIELDS);
		}
		if let Some(here) = city_there(gs, x, y) {
			match level_of(gs, here) {
				1 => {
					has_civ_bonus(gs, player, GameRace::INDUSTRIOUS);
					shields += 1;
				}
				2 => {
					shields += if has_civ_bonus(gs, player, GameRace::INDUSTRIOUS) {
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
			&& gs.cities[city].order.r#type == ORDER_UNIT
			&& scenario::unit_type(gs, gs.cities[city].order.id).attack != 0
		{
			shields += 1;
		}
		if government_of(gs, player).tile_penalty != 0 && shields > PENALTY_ABOVE {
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
		player: i32,
		assume_improved: i32,
		city: Option<CityRef>,
	) -> i32 {
		if tile_xy(gs, x, y).has_pollution(0) {
			return 0;
		}
		let resource = resource_seen(gs, game_tile(gs, x, y), player);
		let mut commerce = terrain_value(
			gs,
			game_tile(gs, x, y),
			|r| r.commerce,
			|r| r.landmark_commerce,
		);
		if commerce > 0 && tile_xy(gs, x, y).has_craters(0) {
			commerce -= 1;
		}
		if tile_xy(gs, x, y).has_road(gs, 0) || assume_improved != 0 {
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
		if tile_xy(gs, x, y).has_river() {
			commerce += 1;
		}
		if tile_xy(gs, x, y).is_water()
			&& large_sea(gs, x, y)
			&& let Some(city) = city
		{
			commerce += City::count_improvements_with_flag(gs, city, Building::WATER_COMMERCE);
		}
		if let Some(here) = city_there(gs, x, y) {
			match level_of(gs, here) {
				1 => {
					commerce += if has_civ_bonus(gs, player, GameRace::COMMERCIAL) {
						3
					} else {
						1
					}
				}
				2 => {
					commerce += if has_civ_bonus(gs, player, GameRace::COMMERCIAL) {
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
			if sea != -1 && landmass_tiles(gs, sea) > LAKE_TILES {
				let owner = tile_xy(gs, x, y).city_owner(gs);
				if has_civ_bonus(gs, owner, GameRace::SEAFARING) {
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
			commerce +=
				Leader::count_wonders_with_flag(gs, player, Building::TRADE_IN_TILES, Some(city));
		}
		let gov = government_of(gs, player);
		let (trade_bonus, tile_penalty) = (gov.trade_bonus, gov.tile_penalty);
		if trade_bonus != 0 && commerce > 0 {
			commerce += 1;
		}
		if tile_penalty != 0 && commerce > PENALTY_ABOVE {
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
