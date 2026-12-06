//! A palace's stage, and the levels a player's achievements earn it at its
//! turn.

use civ3_base::x86::bit;

use crate::biq::building::Building;
use crate::city::City;
use crate::palace::Palace;
use crate::player::Player;
use crate::player::player_queries::array_at;
use crate::state::{Cx, GameState, game, player, scenario};

// The most levels a palace has, built and to build.
const most_levels: i32 = 32;
// The achievements (Palace::achievements), a bit each, as this checks them.
/// A GNP above 500.
const rich: u32 = 0x10;
/// Every luxury imported, with a capital.
const capital_luxuries: u32 = 0x20;
/// Every luxury in its capital.
const capital_has_luxuries: u32 = 0x40;
/// All of a tradable resource's on the map (palace_earn_upgrade).
const resource_cornered: u32 = 0x80;
/// Every strategic resource imported.
const capital_strategics: u32 = 0x100;
/// Every strategic resource in its capital.
const capital_has_strategics: u32 = 0x200;
const capital_size_10: u32 = 0x400;
const capital_size_20: u32 = 0x800;
const capital_size_30: u32 = 0x1000;
/// Five wonders in its capital.
const capital_wonders: u32 = 0x2000;
/// Its capital celebrating (City::celebrating).
const capital_celebrating: u32 = 0x4000;
const city_size_10: u32 = 0x8000;
const city_size_20: u32 = 0x10000;
const city_size_30: u32 = 0x20000;
/// Five wonders in another city.
const city_wonders: u32 = 0x40000;
/// More than ten great wonders.
const many_wonders: u32 = 0x80000;
/// More than five cities, all celebrating.
const all_celebrating: u32 = 0x100000;
/// Its capital of culture level 4 or more (City::culture_level).
const capital_level_4: u32 = 0x200000;
/// More than twenty cities of culture level 2 or more.
const cities_level_2: u32 = 0x400000;
/// More than ten of level 3 or more.
const cities_level_3: u32 = 0x800000;
/// More than ten of level 4 or more.
const cities_level_4: u32 = 0x1000000;
const culture_5000: u32 = 0x2000000;
/// (Also, with two cities, at the difficulty 2.)
const culture_10000: u32 = 0x4000000;
/// Every tile of the map discovered.
const world_discovered: u32 = 0x20000000;
/// An alliance with a player in the game (palace_earn_upgrade).
const allied: u32 = 0x40000000;
/// A treaty of bit 0 or 2 with one (palace_earn_upgrade).
const at_peace: u32 = 0x80000000;

impl Palace {
	/// 0x0057d6c0
	pub fn stage(&mut self) -> i32 {
		let built = self.built;
		// Places 1 to 16; the original tests them one by one from 16 down.
		const all: u32 = 0x1fffe;
		if built & all == all {
			return 3;
		}
		const some: u32 = 1 << 3 | 1 << 4 | 1 << 7 | 1 << 8 | 1 << 11 | 1 << 14;
		if built & some != 0 {
			return 2;
		}
		// The original adds them as the machine's integers wrap.
		let earned = (self.levels_to_build as u32).wrapping_add(self.levels_built as u32) as i32;
		if earned > 0 { 1 } else { 0 }
	}

	/// 0x0057ccd0: a level earned for achievement `a` (a bit), once, and
	/// while the levels built and to build are fewer than 32.
	pub fn earn_upgrade(&mut self, a: u32) {
		if self.achievements & a != 0 {
			return;
		}
		if self.levels_built + self.levels_to_build >= most_levels {
			return;
		}
		self.levels_to_build += 1;
		self.achievements |= a;
	}

	/// 0x0057cda0: the levels a player's achievements earn its palace at its
	/// turn, each once and up to 32 levels in all, as palace_earn_upgrade
	/// earns them (the original inlines it but for the last three). Its
	/// cities' are counted over the city list: its capital's luxuries and
	/// strategic resources (imported, and in the capital), sizes, level and
	/// status, and the others' sizes and status, their levels and their
	/// wonders. The original keeps the count of a resource's holders in the
	/// player's argument slot.
	pub fn add_levels(gs: &mut GameState, palace: i32, player: i32) {
		let earn = |gs: &mut GameState, a: u32| gs.palaces[palace as usize].earn_upgrade(a);

		if Player::gnp(gs, player) > 500 {
			earn(gs, rich);
		}
		let culture = gs.players[player as usize].culture.total;
		if culture >= 5000 {
			earn(gs, culture_5000);
		}
		if culture >= 10000 {
			earn(gs, culture_10000);
		}

		let (mut cities, mut great, mut level_2, mut level_3, mut level_4) = (0, 0, 0, 0, 0);
		let mut all_celebrate = true;
		let mut id = 0;
		while id <= gs.city_list.last {
			let city = gs.city_list.object(id);
			id += 1;
			let Some(city) = city else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != player {
				continue;
			}
			cities += 1;
			let (size, level) = (
				gs.cities[city].population.size,
				gs.cities[city].culture_level,
			);
			let capital_of = |gs: &GameState| {
				let c = &gs.cities[city];
				c.id == crate::state::player(gs, u32::from(c.owner)).capital
			};
			let celebrating = gs.cities[city].status & City::celebrating != 0;
			if capital_of(gs) {
				let (mut luxuries, mut has_luxuries) = (true, true);
				let (mut strategics, mut has_strategics) = (true, true);
				let mut g = 0;
				while g < gs.scenario.resource_count {
					let good = scenario::resource(gs, g);
					let luxury = good.is_luxury();
					if !luxury && !good.is_strategic() {
						g += 1;
						continue;
					}
					if !Player::imports_resource(gs, player, g) {
						if luxury {
							luxuries = false;
						} else {
							strategics = false;
						}
					}
					if gs.cities[city].resources & bit(g) == 0 {
						if luxury {
							has_luxuries = false;
						} else {
							has_strategics = false;
						}
					}
					g += 1;
				}
				if luxuries {
					earn(gs, capital_luxuries);
				}
				if has_luxuries {
					earn(gs, capital_has_luxuries);
				}
				if strategics {
					earn(gs, capital_strategics);
				}
				if has_strategics {
					earn(gs, capital_has_strategics);
				}
				if size >= 10 {
					earn(gs, capital_size_10);
				}
				if size >= 20 {
					earn(gs, capital_size_20);
				}
				if size >= 30 {
					earn(gs, capital_size_30);
				}
				if level >= 4 {
					earn(gs, capital_level_4);
				}
				if celebrating {
					earn(gs, capital_celebrating);
				}
			} else {
				if size >= 10 {
					earn(gs, city_size_10);
				}
				if size >= 20 {
					earn(gs, city_size_20);
				}
				if size >= 30 {
					earn(gs, city_size_30);
				}
			}
			if !celebrating {
				all_celebrate = false;
			}
			if level >= 2 {
				level_2 += 1;
			}
			if level >= 3 {
				level_3 += 1;
			}
			if level >= 4 {
				level_4 += 1;
			}
			let mut wonders = 0;
			for b in 0..gs.scenario.building_count {
				if !City::has_improvement(gs, city, b, true) {
					continue;
				}
				let kind = scenario::building(gs, b).characteristics;
				if kind & Building::wonder == Building::wonder {
					wonders += 1;
					great += 1;
				} else if kind & Building::small_wonder == Building::small_wonder {
					wonders += 1;
				}
			}
			if wonders >= 5 {
				let a = if capital_of(gs) {
					capital_wonders
				} else {
					city_wonders
				};
				earn(gs, a);
			}
		}
		let p = &gs.players[player as usize];
		if cities >= 2 && p.difficulty == 2 {
			earn(gs, culture_10000);
		}
		if great > 10 {
			earn(gs, many_wonders);
		}
		if all_celebrate && cities > 5 {
			earn(gs, all_celebrating);
		}
		if level_2 > 20 {
			earn(gs, cities_level_2);
		}
		if level_3 > 10 {
			earn(gs, cities_level_3);
		}
		if level_4 > 10 {
			earn(gs, cities_level_4);
		}
		if gs.players[player as usize].tiles_discovered == i32::from(gs.scenario.map.tile_count) {
			earn(gs, world_discovered);
		}

		for q in 0..Player::count as i32 {
			let id = gs.players[q as usize].id;
			if gs.game.player_bits & bit(id) == 0 || q == player || id == 0 {
				continue;
			}
			let p = &gs.players[player as usize];
			let (treaty, alliance) = (p.treaties[q as usize], p.alliances[q as usize]);
			if treaty & 4 != 0 || treaty & 1 != 0 {
				earn(gs, at_peace);
			}
			if alliance != 0 {
				earn(gs, allied);
			}
		}

		let mut g = 0;
		while g < gs.scenario.resource_count {
			if !scenario::resource(gs, g).is_tradable() {
				g += 1;
				continue;
			}
			let mut slot = 0;
			if Player::count_resource_spare(gs, player, g) != 0 {
				g += 1;
				continue;
			}
			if Player::imports_resource(gs, player, g) {
				slot = 1;
			}
			let p = &gs.players[player as usize];
			slot = (slot as u32)
				.wrapping_add(u32::from(array_at(&p.spare_resources, g).unwrap_or(0)))
				as i32;
			if Player::count_resource_offers(gs, player, g) != 0 {
				for q in 0..Player::count as i32 {
					if !game::player_in_game(gs, player_id(gs, q)) {
						continue;
					}
					let at = ((g * 32 + q) as u32).wrapping_mul(3) as i32;
					let p = &gs.players[player as usize];
					if array_at(&p.unknown_1614, at).unwrap_or(0) != 0 {
						slot += 1;
					}
				}
			}
			let held = slot;
			if held != 0 && held == gs.scenario.map.resource_count(g) {
				earn(gs, resource_cornered);
			}
			g += 1;
		}
	}

	/// (0x0057cd10) All the levels earned taken as offered.
	pub fn upgrade(&mut self) {
		self.levels_offered =
			(self.levels_to_build as u32).wrapping_add(self.levels_built as u32) as i32;
	}

	/// (0x0057cd30) Whether a level earned is still to be offered: fewer
	/// offered than earned, and than the places of the view's styles (at
	/// least 17).
	pub fn can_upgrade(cx: &mut Cx<'_>, palace: i32) -> bool {
		let pal = &cx.gs.palaces[palace as usize];
		// The original adds them as the machine's integers wrap.
		let earned = (pal.levels_to_build as u32).wrapping_add(pal.levels_built as u32) as i32;
		if pal.levels_offered >= earned {
			return false;
		}
		// The view's places, the most parts of a style its last load read,
		// but at least 17: they are 0 until it first loads (PalaceView::init,
		// 0x0057b524), and the game's Text\PalaceView.txt has 17 of each
		// style.
		const least_places: i32 = 0x11;
		let mut places = cx.ui.palace_view_parts();
		if places <= least_places {
			places = least_places;
		}
		cx.gs.palaces[palace as usize].levels_offered < places
	}

	/// (0x0057cd70) As a new game finds it: no achievements, no parts built
	/// and no levels; the levels offered are left.
	pub fn reset(&mut self) {
		self.achievements = 0;
		for k in 0..Palace::count as usize {
			self.parts[k] = -1;
		}
		self.levels_built = 0;
		self.levels_to_build = 0;
		self.built = 0;
	}
}

fn player_id(gs: &GameState, q: i32) -> i32 {
	player(gs, q as u32).id
}
