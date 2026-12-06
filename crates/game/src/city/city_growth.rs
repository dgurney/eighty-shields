//! A city's growth each turn, the food it stores, its starvation, and the
//! citizens it gains.

use civ3_base::string;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{Citizen, City, CityRef};
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::state::{Cx, GameState, map, player, scenario};

string!(str_starve = b"STARVE");

const none: u32 = 0xFFFF_FFFF;
// The largest city, and the area's tiles (neighbor_offset's 0 to 20).
const largest_size: i32 = 0xff;
const area_tiles: i32 = 21;
// The wonders that grow every city of their owner (count_wonders_with_flag's
// flag 0x200).
const grows_cities: u32 = 0x200;
// The preference that keeps the screen's player from hearing that a city
// needs an improvement to grow, which its popup's fourth choice sets.
const no_growth_reports: u32 = 0x40_0000;

fn saturated_plus_one(v: i32) -> i32 {
	if ((v as u32).wrapping_add(1) as i32) >= i32::MAX {
		i32::MAX
	} else {
		v + 1
	}
}

/// A new citizen of its owner's race in its list, its slot into `id_at`,
/// its size one more and its tiles' yields none; none where the list gives
/// none.
fn add_citizen(gs: &mut GameState, city: CityRef, id_at: &mut i32) -> bool {
	let c = &mut gs.cities[city];
	let Some(z) = c.citizens.add(&mut gs.citizens, Some(id_at)) else {
		return false;
	};
	let race = player(gs, u32::from(gs.cities[city].owner)).race;
	let id = gs.cities[city].id;
	Citizen::init(gs, z, *id_at, id, race);
	let c = &mut gs.cities[city];
	c.population.size = saturated_plus_one(c.population.size);
	c.tile_yields = [0; 3];
	true
}

impl City {
	/// Its food's turn (0x004b2030): its surplus stored. Below none, it
	/// starves: its store emptied, a citizen lost (STARVE for the screen's
	/// player outside a network game), and a city of none left razed, the map
	/// redrawn where the screen's player sees it and its owner checked for
	/// elimination. At twice its owner's food factor times its size level and
	/// one, it grows, unless it needs an improvement to grow: then the store
	/// keeps that much, and the screen's player hears of it every 32 turns.
	/// Growing, it keeps half its box where it has a granary not obsolete,
	/// else none; it gains a citizen, and another where its owner has a wonder
	/// that grows cities and it needs no improvement.
	///
	/// Its locals share the original's frame slots: the first citizen's id
	/// with the own tile's y offset, the second citizen's id with the y
	/// offsets of the tiles around.
	pub fn grow(cx: &mut Cx<'_>, city: CityRef) {
		let mut first_id_and_own_dy = 0;
		let mut second_id_and_dy = 0;
		let mut dx = 0;
		let own = cx.gs.cities[city].owner;
		let x = i32::from(cx.gs.cities[city].x) as u32;
		let y = i32::from(cx.gs.cities[city].y) as u32;
		let c = &mut cx.gs.cities[city];
		c.food = (c.food as u32).wrapping_add(c.yields[City::food_surplus as usize] as u32) as i32;
		if c.food < 0 {
			c.food = 0;
			if i32::from(own) == cx.ui.screen_player() && !is_multiplayer(cx.gs) {
				let name = cx.gs.cities[city].name.view().to_vec();
				text_param_string(cx.es, 0, &name, none as i32, none as i32);
				cx.ui
					.map_message(cx.gs, cx.es, x as i32, y as i32, str_starve.get(), 1);
			}
			City::remove_population(cx, city, 1, -1, true);
			if cx.gs.cities[city].population.size == 0 {
				City::raze(cx, city, i32::from(own), false);
				if cx.ui.tile_on_screen(cx.gs, x as i32, y as i32, 0, 0) {
					let screen_id = player(cx.gs, cx.ui.screen_player() as u32).id;
					let c = &cx.gs.cities[city];
					let t = map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y));
					if cx.gs.tiles[t].explored & (1u32 << (screen_id as u32 & 31)) != 0 {
						cx.ui.redraw_map();
					}
				}
				let c = &cx.gs.cities[city];
				let t = map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y));
				let landmass = cx.gs.tiles[t].get_landmass();
				Player::check_elimination(cx, i32::from(own), i32::from(landmass), 0, false);
				return;
			}
			cx.ui.redraw_explored_tile(cx.gs, cx.es, x as i32, y as i32);
			return;
		}
		let r#box = |gs: &mut GameState| {
			let factor = Player::food_cost_factor(gs, i32::from(own), false);
			(factor as u32)
				.wrapping_mul((City::size_level(gs, city) + 1) as u32)
				.wrapping_mul(2) as i32
		};
		if cx.gs.cities[city].food < r#box(cx.gs) {
			return;
		}
		let needed = City::requires_improvement_to_grow(cx.gs, city);
		if needed != -1 {
			cx.gs.cities[city].food = r#box(cx.gs);
			if i32::from(own) != cx.ui.screen_player() {
				return;
			}
			if cx.gs.game.turn & 0x1f != 0 {
				return;
			}
			if cx.gs.game.preferences & no_growth_reports != 0 {
				return;
			}
			cx.ui.needs_improvement(cx.gs, cx.es, city, needed);
			return;
		}
		let gs = &mut *cx.gs;
		let mut granaries = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) {
				let obsolete = scenario::building(gs, b).obsolete_by;
				if !(obsolete >= 0
					&& Player::has_tech(gs, i32::from(gs.cities[city].owner), obsolete))
					&& scenario::building(gs, b).flags & Building::doubles_city_growth != 0
				{
					granaries += 1;
				}
			}
			b += 1;
		}
		if granaries > 0 {
			let size = gs.cities[city].population.size;
			let rules = &gs.scenario.rules;
			let level = if size > rules.city_level_max_size[1] {
				2
			} else if size > rules.city_level_max_size[0] {
				1
			} else {
				0
			};
			let factor = Player::food_cost_factor(gs, i32::from(gs.cities[city].owner), false);
			gs.cities[city].food = (factor as u32)
				.wrapping_mul((level + 1) as u32)
				.wrapping_mul(2) as i32
				/ 2;
		} else {
			gs.cities[city].food = 0;
		}
		if gs.cities[city].population.size < largest_size
			&& add_citizen(gs, city, &mut first_id_and_own_dy)
		{
			City::add_or_remove_tile_yield(gs, city, 0, true);
			for n in 1..area_tiles {
				neighbor_offset(n, &mut dx, &mut second_id_and_dy);
				let m = &gs.scenario.map;
				let tx = m.wrap_x(x.wrapping_add(dx as u32) as i32);
				let ty = m.wrap_y(y.wrapping_add(second_id_and_dy as u32) as i32);
				if !m.in_bounds(tx, ty) {
					continue;
				}
				if i32::from(gs.tiles[map::tile_at(gs, tx, ty)].city_area) != gs.cities[city].id {
					continue;
				}
				City::add_or_remove_tile_yield(gs, city, n, true);
			}
			City::recompute_food_and_yields(gs, city);
			City::assign_citizens(gs, city, 0);
		}
		let owner = i32::from(gs.cities[city].owner);
		if Player::count_wonders_with_flag(gs, owner, grows_cities, None) > 0
			&& City::requires_improvement_to_grow(gs, city) == -1
			&& gs.cities[city].population.size < largest_size
			&& add_citizen(gs, city, &mut second_id_and_dy)
		{
			neighbor_offset(0, &mut dx, &mut first_id_and_own_dy);
			let m = &gs.scenario.map;
			let tx = m.wrap_x(x.wrapping_add(dx as u32) as i32);
			// The original keeps ty in its frame (0x004b25d7), where only the
			// loop's argument reads it (0x004b25e6): nothing takes the slot's
			// address, and the function reads it no more before it returns.
			let ty = m.wrap_y(y.wrapping_add(first_id_and_own_dy as u32) as i32);
			if m.in_bounds(tx, ty) {
				for k in 0..3 {
					let v = City::tile_yield_at(gs, city, k, tx, ty);
					let t = &mut gs.cities[city].tile_yields[k as usize];
					*t = (*t as u32).wrapping_add(v as u32) as i32;
				}
			}
			for n in 1..area_tiles {
				if City::tile_in_area(gs, city, n) {
					City::add_or_remove_tile_yield(gs, city, n, true);
				}
			}
			City::update_food_consumption(gs, city);
			City::recompute_production(gs, city);
			City::recompute_commerce(gs, city);
			City::recompute_happiness(gs, city);
			City::assign_citizens(gs, city, 0);
		}
		cx.ui.redraw_explored_tile(cx.gs, cx.es, x as i32, y as i32);
	}
}
