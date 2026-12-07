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
const MOST_LEVELS: i32 = 32;
// The achievements (Palace::achievements), a bit each, as this checks them.
/// A GNP above 500.
const RICH: u32 = 0x10;
/// Every luxury imported, with a capital.
const CAPITAL_LUXURIES: u32 = 0x20;
/// Every luxury in its capital.
const CAPITAL_HAS_LUXURIES: u32 = 0x40;
/// All of a tradable resource's on the map (palace_earn_upgrade).
const RESOURCE_CORNERED: u32 = 0x80;
/// Every strategic resource imported.
const CAPITAL_STRATEGICS: u32 = 0x100;
/// Every strategic resource in its capital.
const CAPITAL_HAS_STRATEGICS: u32 = 0x200;
const CAPITAL_SIZE_10: u32 = 0x400;
const CAPITAL_SIZE_20: u32 = 0x800;
const CAPITAL_SIZE_30: u32 = 0x1000;
/// Five wonders in its capital.
const CAPITAL_WONDERS: u32 = 0x2000;
/// Its capital celebrating (City::celebrating).
const CAPITAL_CELEBRATING: u32 = 0x4000;
const CITY_SIZE_10: u32 = 0x8000;
const CITY_SIZE_20: u32 = 0x10000;
const CITY_SIZE_30: u32 = 0x20000;
/// Five wonders in another city.
const CITY_WONDERS: u32 = 0x40000;
/// More than ten great wonders.
const MANY_WONDERS: u32 = 0x80000;
/// More than five cities, all celebrating.
const ALL_CELEBRATING: u32 = 0x100000;
/// Its capital of culture level 4 or more (City::culture_level).
const CAPITAL_LEVEL_4: u32 = 0x200000;
/// More than twenty cities of culture level 2 or more.
const CITIES_LEVEL_2: u32 = 0x400000;
/// More than ten of level 3 or more.
const CITIES_LEVEL_3: u32 = 0x800000;
/// More than ten of level 4 or more.
const CITIES_LEVEL_4: u32 = 0x1000000;
const CULTURE_5000: u32 = 0x2000000;
/// (Also, with two cities, at the difficulty 2.)
const CULTURE_10000: u32 = 0x4000000;
/// Every tile of the map discovered.
const WORLD_DISCOVERED: u32 = 0x20000000;
/// An alliance with a player in the game (palace_earn_upgrade).
const ALLIED: u32 = 0x40000000;
/// A treaty of bit 0 or 2 with one (palace_earn_upgrade).
const AT_PEACE: u32 = 0x80000000;

impl Palace {
	/// 0x0057d6c0
	pub fn stage(&mut self) -> i32 {
		let built = self.built;
		// Places 1 to 16; the original tests them one by one from 16 down.
		const ALL: u32 = 0x1fffe;
		if built & ALL == ALL {
			return 3;
		}
		const SOME: u32 = 1 << 3 | 1 << 4 | 1 << 7 | 1 << 8 | 1 << 11 | 1 << 14;
		if built & SOME != 0 {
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
		if self.levels_built + self.levels_to_build >= MOST_LEVELS {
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
			earn(gs, RICH);
		}
		let culture = gs.players[player as usize].culture.total;
		if culture >= 5000 {
			earn(gs, CULTURE_5000);
		}
		if culture >= 10000 {
			earn(gs, CULTURE_10000);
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
			let celebrating = gs.cities[city].status & City::CELEBRATING != 0;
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
					earn(gs, CAPITAL_LUXURIES);
				}
				if has_luxuries {
					earn(gs, CAPITAL_HAS_LUXURIES);
				}
				if strategics {
					earn(gs, CAPITAL_STRATEGICS);
				}
				if has_strategics {
					earn(gs, CAPITAL_HAS_STRATEGICS);
				}
				if size >= 10 {
					earn(gs, CAPITAL_SIZE_10);
				}
				if size >= 20 {
					earn(gs, CAPITAL_SIZE_20);
				}
				if size >= 30 {
					earn(gs, CAPITAL_SIZE_30);
				}
				if level >= 4 {
					earn(gs, CAPITAL_LEVEL_4);
				}
				if celebrating {
					earn(gs, CAPITAL_CELEBRATING);
				}
			} else {
				if size >= 10 {
					earn(gs, CITY_SIZE_10);
				}
				if size >= 20 {
					earn(gs, CITY_SIZE_20);
				}
				if size >= 30 {
					earn(gs, CITY_SIZE_30);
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
				if kind & Building::WONDER == Building::WONDER {
					wonders += 1;
					great += 1;
				} else if kind & Building::SMALL_WONDER == Building::SMALL_WONDER {
					wonders += 1;
				}
			}
			if wonders >= 5 {
				let a = if capital_of(gs) {
					CAPITAL_WONDERS
				} else {
					CITY_WONDERS
				};
				earn(gs, a);
			}
		}
		let p = &gs.players[player as usize];
		if cities >= 2 && p.difficulty == 2 {
			earn(gs, CULTURE_10000);
		}
		if great > 10 {
			earn(gs, MANY_WONDERS);
		}
		if all_celebrate && cities > 5 {
			earn(gs, ALL_CELEBRATING);
		}
		if level_2 > 20 {
			earn(gs, CITIES_LEVEL_2);
		}
		if level_3 > 10 {
			earn(gs, CITIES_LEVEL_3);
		}
		if level_4 > 10 {
			earn(gs, CITIES_LEVEL_4);
		}
		if gs.players[player as usize].tiles_discovered == i32::from(gs.scenario.map.tile_count) {
			earn(gs, WORLD_DISCOVERED);
		}

		for q in 0..Player::COUNT as i32 {
			let id = gs.players[q as usize].id;
			if gs.game.player_bits & bit(id) == 0 || q == player || id == 0 {
				continue;
			}
			let p = &gs.players[player as usize];
			let (treaty, alliance) = (p.treaties[q as usize], p.alliances[q as usize]);
			if treaty & 4 != 0 || treaty & 1 != 0 {
				earn(gs, AT_PEACE);
			}
			if alliance != 0 {
				earn(gs, ALLIED);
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
				for q in 0..Player::COUNT as i32 {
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
				earn(gs, RESOURCE_CORNERED);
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
		const LEAST_PLACES: i32 = 0x11;
		let mut places = cx.ui.palace_view_parts();
		if places <= LEAST_PLACES {
			places = LEAST_PLACES;
		}
		cx.gs.palaces[palace as usize].levels_offered < places
	}

	/// (0x0057cd70) As a new game finds it: no achievements, no parts built
	/// and no levels; the levels offered are left.
	pub fn reset(&mut self) {
		self.achievements = 0;
		for k in 0..Palace::COUNT as usize {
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
