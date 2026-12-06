//! A city's pollution, what its population and its buildings make, and the
//! pollution that may appear on a tile of its area each turn.
//!
//! The original inlines the tests of its buildings in the total, and the
//! tiles' index as tile_at's; neighbor_offset's offsets are locals whose
//! addresses it passes, which stay locals here.

use civ3_base::string;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{City, CityRef};
use crate::map::Tile;
use crate::map::map::neighbor_offset;
use crate::player::Player;
use crate::state::{Cx, GameState, scenario};

string!(str_pollution = b"POLLUTION");

// The tiles of a city's area besides its own, from which the pollution's
// tile is taken, the chance in a hundred of pollution, and the message's
// pause.
const area_tiles: i32 = 20;
const percent: i32 = 100;
const message_pause: u32 = 1;

/// The city's largest size (RULE city_level_max_size[1]), above which its
/// citizens pollute.
fn city_max_size(gs: &GameState) -> i32 {
	gs.scenario.rules.city_level_max_size[1]
}

/// Whether one of its improvements that is not obsolete for its owner has
/// the flag.
fn any_with(gs: &GameState, city: CityRef, flag: u32) -> bool {
	let owner = i32::from(gs.cities[city].owner);
	let mut count = 0;
	let mut b = 0;
	while b < gs.scenario.building_count {
		if City::has_improvement(gs, city, b, true) {
			let tech = scenario::building(gs, b).obsolete_by;
			if !(tech >= 0 && Player::has_tech(gs, owner, tech))
				&& scenario::building(gs, b).flags & flag != 0
			{
				count += 1;
			}
		}
		b += 1;
	}
	count != 0
}

/// Its citizens' over the city's largest size, 1 with mass transit
/// [likely] (a building that removes the population's pollution).
fn from_population(gs: &GameState, city: CityRef) -> i32 {
	let size = gs.cities[city].population.size;
	let largest = city_max_size(gs);
	if size <= largest {
		return 0;
	}
	let mut p = size - largest;
	if p > 0 && any_with(gs, city, Building::removes_population_pollution) {
		p = 1;
	}
	p.max(0)
}

/// Its improvements', 1 with a building that reduces it [likely: a
/// recycling centre].
fn from_buildings(gs: &GameState, city: CityRef) -> i32 {
	let mut p = gs.cities[city].pollution;
	if p > 0 && any_with(gs, city, Building::reduces_buildings_pollution) {
		p = 1;
	}
	p.max(0)
}

impl City {
	/// Its citizens' pollution, of those over the city's largest size.
	pub fn pollution_from_population(gs: &mut GameState, city: CityRef) -> i32 {
		from_population(gs, city)
	}

	/// Its buildings', 1 with a building that reduces it.
	pub fn pollution_from_buildings(gs: &mut GameState, city: CityRef) -> i32 {
		from_buildings(gs, city)
	}

	/// Their sum.
	pub fn total_pollution(gs: &GameState, city: CityRef) -> i32 {
		let population = from_population(gs, city);
		from_buildings(gs, city) + population
	}

	/// With a chance of the pollution in a hundred, of the game's random
	/// numbers, pollution on the first tile in the city's area, from a random
	/// one of the 20 round, that is on the map, the city's and not water;
	/// and the message for the screen's player.
	pub fn spawn_pollution(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let buildings = City::pollution_from_buildings(gs, city);
		let total = buildings + City::pollution_from_population(gs, city);
		if total <= 0 {
			return;
		}
		if gs.game.random.draw(percent as u32) & 0xFFFF >= total {
			return;
		}
		let start = gs.game.random.draw(area_tiles as u32) & 0xFFFF;
		let (mut dx, mut dy) = (0, 0);
		for i in 1..=area_tiles {
			neighbor_offset((i + start) % area_tiles + 1, &mut dx, &mut dy);
			let gs = &*cx.gs;
			let m = &gs.scenario.map;
			let c = &gs.cities[city];
			let x = m.wrap_x(i32::from(c.x) + dx);
			let y = m.wrap_y(i32::from(c.y) + dy);
			if x < 0 || x >= m.width || y < 0 || y >= m.height {
				continue;
			}
			let index = ((((m.width >> 1) as u32).wrapping_mul(y as u32)
				+ ((x as u32 & 0xFFFF) >> 1))
				& 0xFFFF) as i32;
			let tile = m.tile(gs, index);
			if i32::from(gs.tiles[tile].city_area) != c.id {
				continue;
			}
			if gs.tiles[tile].is_water() != 0 {
				continue;
			}
			Tile::set_flags(cx, tile, Tile::overlays as i32, Tile::pollution, x, y);
			let c = &cx.gs.cities[city];
			if i32::from(c.owner) != cx.ui.screen_player() {
				return;
			}
			let (cx_, cy_, name) = (i32::from(c.x), i32::from(c.y), c.name.view().to_vec());
			text_param_string(cx.es, 0, &name, -1, -1);
			cx.ui.map_message(
				cx.gs,
				cx.es,
				cx_,
				cy_,
				str_pollution.get(),
				message_pause as i32,
			);
			return;
		}
	}
}
