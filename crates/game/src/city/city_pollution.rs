//! A city's pollution, what its population and its buildings make, and the
//! pollution that may appear on a tile of its area each turn.
//!
//! The original inlines the tests of its buildings in the total.

use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{City, CityRef};
use crate::map::Tile;
use crate::map::map::neighbor_offset;
use crate::player::Leader;
use crate::state::{Cx, GameState, scenario};

const STR_POLLUTION: &[u8] = b"POLLUTION";

// The tiles of a city's area besides its own, from which the pollution's
// tile is taken, the chance in a hundred of pollution, and the message's
// pause.
const AREA_TILES: i32 = 20;
const PERCENT: i32 = 100;
const MESSAGE_PAUSE: i32 = 1;

/// The city's largest size (RULE city_level_max_size[1]), above which its
/// citizens pollute.
fn city_max_size(gs: &GameState) -> i32 {
	gs.scenario.rules.city_level_max_size[1]
}

/// Whether one of its improvements that is not obsolete for its owner has
/// the flag.
fn any_with(gs: &GameState, city: CityRef, flag: u32) -> bool {
	let owner = i32::from(gs.cities[city].owner);
	(0..gs.scenario.building_count).any(|b| {
		if !City::has_improvement(gs, city, b, true) {
			return false;
		}
		let tech = scenario::building(gs, b).obsolete_by;
		!(tech >= 0 && Leader::has_tech(gs, owner, tech))
			&& scenario::building(gs, b).flags & flag != 0
	})
}

/// The population pollution removal flag leaves one point when the city
/// exceeds the size limit.
fn from_population(gs: &GameState, city: CityRef) -> i32 {
	let size = gs.cities[city].population.size;
	let largest = city_max_size(gs);
	if size <= largest {
		return 0;
	}
	let mut p = size - largest;
	if p > 0 && any_with(gs, city, Building::REMOVES_POPULATION_POLLUTION) {
		p = 1;
	}
	p.max(0)
}

/// The building pollution reduction flag likewise leaves one point.
fn from_buildings(gs: &GameState, city: CityRef) -> i32 {
	let mut p = gs.cities[city].pollution;
	if p > 0 && any_with(gs, city, Building::REDUCES_BUILDINGS_POLLUTION) {
		p = 1;
	}
	p.max(0)
}

impl City {
	/// Its citizens' pollution, of those over the city's largest size.
	pub fn population_pollution_probability(gs: &GameState, city: CityRef) -> i32 {
		from_population(gs, city)
	}

	/// Its buildings', 1 with a building that reduces it.
	pub fn building_pollution_probability(gs: &GameState, city: CityRef) -> i32 {
		from_buildings(gs, city)
	}

	/// Their sum.
	pub fn total_pollution_probability(gs: &GameState, city: CityRef) -> i32 {
		let population = from_population(gs, city);
		from_buildings(gs, city) + population
	}

	/// With a chance of the pollution in a hundred, of the game's random
	/// numbers, pollution on the first tile in the city's area, from a random
	/// one of the 20 round, that is on the map, the city's and not water;
	/// and the message for the screen's player.
	pub fn pollution_check(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let buildings = City::building_pollution_probability(gs, city);
		let total = buildings + City::population_pollution_probability(gs, city);
		if total <= 0 {
			return;
		}
		if gs.game.random.draw(PERCENT as u32) & 0xFFFF >= total {
			return;
		}
		let start = gs.game.random.draw(AREA_TILES as u32) & 0xFFFF;
		for i in 1..=AREA_TILES {
			let (dx, dy) = neighbor_offset((i + start) % AREA_TILES + 1);
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let city_data = &gs.cities[city];
			let x = map.wrap_x(i32::from(city_data.x) + dx);
			let y = map.wrap_y(i32::from(city_data.y) + dy);
			if !map.in_bounds(x, y) {
				continue;
			}
			let tile = map.tile_at(gs, x, y);
			if i32::from(gs.tiles[tile].city_area) != city_data.id || gs.tiles[tile].is_water() {
				continue;
			}
			Tile::set_flags(cx, tile, Tile::OVERLAYS as i32, Tile::POLLUTION, x, y);
			let city_data = &cx.gs.cities[city];
			if i32::from(city_data.owner) != cx.ui.screen_player() {
				return;
			}
			let (city_x, city_y, name) = (
				i32::from(city_data.x),
				i32::from(city_data.y),
				city_data.name.view().to_vec(),
			);
			text_param_string(cx.es, 0, &name, -1, -1);
			cx.ui
				.map_message(cx.gs, cx.es, city_x, city_y, STR_POLLUTION, MESSAGE_PAUSE);
			return;
		}
	}
}
