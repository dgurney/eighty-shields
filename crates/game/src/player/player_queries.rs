//! The players' queries of techs, wonders and sight. The original inlines
//! the test of a known tech and the city list's lookup in each.

use civ3_base::x86::bit;

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{Citizen, City, CityRef};
use crate::player::Leader;
use crate::state::{GameState, find_city, scenario};
use crate::tile::MapBuildingRef;
use crate::trash_array::TrashArray;
use crate::unit::{Unit, UnitRef};

/// The cities of the player of id `id`, in the city list's order.
pub(crate) fn cities_of(gs: &GameState, id: i32) -> impl Iterator<Item = CityRef> + '_ {
	(0..=gs.city_list.last)
		.filter_map(move |i| find_city(gs, i))
		.filter(move |&city| i32::from(gs.cities[city].owner) == id)
}

/// The units in the unit list, in its order.
pub(crate) fn units(gs: &GameState) -> impl Iterator<Item = &Unit> {
	(0..=gs.unit_list.last)
		.filter_map(|i| gs.unit_list.object(i))
		.map(|u| &gs.units[u])
}

/// The game's mask of the players that know a tech, which nothing in the
/// original checks the index of. A tech past the game's masks, which only
/// an edited scenario's or save's record names, is known by no one, where
/// the original reads past them.
pub(crate) fn tech_mask(gs: &GameState, tech: i32) -> u32 {
	gs.game
		.players_with_tech
		.as_deref()
		.and_then(|masks| masks.get(usize::try_from(tech).ok()?))
		.map_or(0, |&mask| mask as u32)
}

/// Whether the players of `mask` know the tech, by the game's masks.
pub(crate) fn knows(gs: &GameState, mask: u32, tech: i32) -> bool {
	tech_mask(gs, tech) & mask != 0
}

/// An entry of one of a player's arrays by a building, a unit type, a
/// resource, a spaceship part or a landmass: none where the array is absent
/// or does not reach it, where the original reads past it or through its
/// null.
pub(crate) fn array_at<T: Copy>(array: Option<&[T]>, i: i32) -> Option<T> {
	array?.get(usize::try_from(i).ok()?).copied()
}

/// The same entry to write, which goes nowhere where the array does not
/// reach it.
pub(crate) fn array_at_mut<T>(array: Option<&mut [T]>, i: i32) -> Option<&mut T> {
	array?.get_mut(usize::try_from(i).ok()?)
}

/// A great wonder is obsolete for a player that knows its obsolete_by tech,
/// which the tech count is never.
fn obsolete(gs: &GameState, leader: &Leader, building: &Building) -> bool {
	let tech = building.obsolete_by;
	tech != -1 && tech != gs.scenario.tech_count && knows(gs, bit(leader.id), tech)
}

/// The building's government is any, or the player's.
fn allowed(leader: &Leader, building: &Building) -> bool {
	let required = building.required_government;
	required == -1 || required == leader.government
}

fn great_wonder_city(gs: &GameState, building: i32) -> Option<CityRef> {
	find_city(gs, gs.game.wonder_location(building))
}

/// The city of the player's small wonder; a player without the array has it
/// in none.
fn small_wonder_city(gs: &GameState, leader: &Leader, building: i32) -> Option<CityRef> {
	find_city(
		gs,
		array_at(leader.small_wonder_cities.as_deref(), building).unwrap_or(-1),
	)
}

/// Whether a wonder's city counts: the player's (its owner's byte against
/// the whole id), and `only` unless that is none.
fn counts(gs: &GameState, leader: &Leader, city: Option<CityRef>, only: Option<CityRef>) -> bool {
	city.is_some_and(|c| {
		(only.is_none() || Some(c) == only) && u32::from(gs.cities[c].owner) == leader.id as u32
	})
}

/// The landmass of (x, y), whose tile the original finds by tile_at's
/// index, inlined, from coordinates that are words.
pub(crate) fn landmass_at(gs: &GameState, x: i32, y: i32) -> i16 {
	let map = &gs.scenario.map;
	let t = map.tile(gs, map.tile_index(x, y));
	gs.tiles[t].continent()
}

/// The player's colonies, airbases or radar towers on a landmass: their
/// list's objects of its own (the owner's byte against the whole id).
fn buildings_on(
	gs: &GameState,
	leader: &Leader,
	buildings: &TrashArray<MapBuildingRef>,
	landmass: i32,
) -> i32 {
	(0..=buildings.last)
		.filter_map(|i| buildings.object(i))
		.filter(|&b| {
			let b = &gs.map_buildings[b];
			u32::from(b.owner()) == leader.id as u32
				&& i32::from(landmass_at(gs, i32::from(b.x()), i32::from(b.y()))) == landmass
		})
		.count() as i32
}

/// The owner of a unit as a player sees it (units::owner_seen_by): the
/// barbarians for one of hidden nationality where the player is a
/// civilization other than the owner.
pub(crate) fn owner_seen_by(gs: &GameState, id: i32, unit: UnitRef) -> i32 {
	let owner = gs.units[unit].owner;
	if Unit::has_ability(gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
		&& id != -1
		&& id != 0
		&& id != owner
	{
		0
	} else {
		owner
	}
}

impl Leader {
	/// Whether it knows a tech: -1, no tech, it does, and the tech count,
	/// none, it does not.
	pub fn has_tech(gs: &GameState, player: i32, tech: i32) -> bool {
		let id = gs.players[player as usize].id;
		has_tech_for_mask(gs, tech, || bit(id))
	}

	/// Its aggression against another player, n more in the other's
	/// relations toward it (aggression and aggression_now), but for the
	/// barbarians and itself. The original reads the other's relations from
	/// the first player's.
	pub fn count_aggression(gs: &mut GameState, player: i32, other: i32, n: i32) {
		let id = gs.players[player as usize].id;
		if id == 0 {
			return;
		}
		let owner_data = &mut gs.players[other as usize];
		if owner_data.id == 0 || other == id {
			return;
		}
		owner_data.relations[id as usize][Leader::AGGRESSION as usize] += n;
		owner_data.relations[id as usize][Leader::AGGRESSION_NOW as usize] += n;
	}

	/// n units of a type lost: its count of each of the first twenty
	/// strategies that the type has, less n and not below 0.
	pub fn unit_type_lost(gs: &mut GameState, player: i32, r#type: i32, n: i32) {
		const STRATEGIES: usize = 20;
		let strategies = scenario::unit_type(gs, r#type).ai_strategies;
		let counts = &mut gs.players[player as usize].units_by_strategy;
		for (k, count) in counts.iter_mut().take(STRATEGIES).enumerate() {
			if strategies & 1 << k != 0 {
				*count = (i32::from(*count) - n).max(0) as i16;
			}
		}
	}

	/// `Leader::has_tech_flag` requires all the bits on a single known tech.
	pub fn has_tech_flag(gs: &GameState, player: i32, flags: u32) -> bool {
		let id = gs.players[player as usize].id;
		(0..gs.scenario.tech_count)
			.any(|i| scenario::tech(gs, i).flags & flags == flags && knows(gs, bit(id), i))
	}

	/// `Leader::hasWonderAbility` counts matching wonders, optionally in
	/// one city. A building flagged as both a great and a small wonder
	/// follows the great wonder branch, which excludes obsolete wonders.
	pub fn count_wonders_with_flag(
		gs: &GameState,
		player: i32,
		flags: u32,
		city: Option<CityRef>,
	) -> i32 {
		let leader = &gs.players[player as usize];
		let mut count = 0;
		for building_id in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, building_id);
			if !allowed(leader, bldg) || bldg.wonder_flags & flags == 0 {
				continue;
			}
			let at = if bldg.characteristics & Building::WONDER != 0 {
				if obsolete(gs, leader, bldg) {
					continue;
				}
				great_wonder_city(gs, building_id)
			} else if bldg.characteristics & Building::SMALL_WONDER != 0 {
				small_wonder_city(gs, leader, building_id)
			} else {
				continue;
			};
			if counts(gs, leader, at, city) {
				count += 1;
			}
		}
		count
	}

	/// `Leader::hasSmallWonderAbility` checks `small_wonder_flags`, gives
	/// the small wonder bit priority, and counts obsolete great wonders too.
	pub fn count_wonders_with_small_flag(
		gs: &GameState,
		player: i32,
		flags: u32,
		city: Option<CityRef>,
	) -> i32 {
		let leader = &gs.players[player as usize];
		let mut count = 0;
		for building_id in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, building_id);
			if !allowed(leader, bldg) || bldg.small_wonder_flags & flags == 0 {
				continue;
			}
			let at = if bldg.characteristics & Building::SMALL_WONDER != 0 {
				small_wonder_city(gs, leader, building_id)
			} else if bldg.characteristics & Building::WONDER != 0 {
				great_wonder_city(gs, building_id)
			} else {
				continue;
			};
			if counts(gs, leader, at, city) {
				count += 1;
			}
		}
		count
	}

	/// Whether one of its cities has a great wonder, not obsolete for it and
	/// of a building its government may have, that doubles the happiness of
	/// `building`.
	pub fn has_wonder_doubling_happiness_of(gs: &GameState, player: i32, building: i32) -> bool {
		let leader = &gs.players[player as usize];
		(0..gs.scenario.building_count).any(|b| {
			let bldg = scenario::building(gs, b);
			bldg.characteristics & Building::WONDER != 0
				&& bldg.doubles_happiness_of == building
				&& allowed(leader, bldg)
				&& !obsolete(gs, leader, bldg)
				&& counts(gs, leader, great_wonder_city(gs, b), None)
		})
	}

	/// Whether it sees (x, y) now, on the game's map. The original inlines
	/// tile_at's index, unchecked, and looks the tile up once for each of the
	/// four masks, the same tile each time.
	pub fn sees_tile(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
		let id = gs.players[player as usize].id;
		let map = &gs.scenario.map;
		let tile = &gs.tiles[map.tile(gs, map.tile_index(x, y))];
		let seen = tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
		seen & bit(id) != 0
	}

	/// Whether one of its cities has the great wonder: the game's city of
	/// it, owned by it.
	pub fn has_wonder(gs: &GameState, player: i32, building: i32) -> bool {
		let id = gs.players[player as usize].id;
		great_wonder_city(gs, building).is_some_and(|c| i32::from(gs.cities[c].owner) == id)
	}

	/// Its happiness, the history book's happiest page's measure: over its
	/// cities, the happy citizens less the unhappy and the resisting ones.
	pub fn happiness(gs: &GameState, player: i32) -> i32 {
		let id = gs.players[player as usize].id;
		let mut total = 0;
		for city in cities_of(gs, id) {
			total -= City::citizens_in_mood(gs, city, Citizen::RESISTING);
			total -= City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
			total += City::citizens_in_mood(gs, city, Citizen::HAPPY);
		}
		total
	}

	/// LeaderAI::AI_getNumUnitsWithOrdersAt checks both coordinates.
	pub fn ai_num_units_with_orders_at(
		gs: &GameState,
		player: i32,
		orders: i32,
		x: i32,
		y: i32,
	) -> i32 {
		let id = gs.players[player as usize].id;
		units(gs)
			.filter(|u| u.owner == id && u.x == x && u.y == y && u.orders == orders)
			.count() as i32
	}

	/// LeaderAI::AI_getNumUnitsWithOrdersOnCont also counts units at sea.
	pub fn ai_num_units_with_orders_on_continent(
		gs: &GameState,
		player: i32,
		orders: i32,
		landmass: i32,
	) -> i32 {
		let id = gs.players[player as usize].id;
		units(gs)
			.filter(|u| {
				u.owner == id
					&& i32::from(landmass_at(gs, u.x, u.y)) == landmass
					&& u.orders == orders
			})
			.count() as i32
	}

	/// The landmass of its capital, -1 for none.
	pub fn capital_landmass(gs: &GameState, player: i32) -> i32 {
		let capital = gs.players[player as usize].capital;
		find_city(gs, capital).map_or(-1, |c| {
			let city = &gs.cities[c];
			i32::from(landmass_at(gs, i32::from(city.x), i32::from(city.y)))
		})
	}

	/// The players 1 to 31 in the game, but itself, with cities on a
	/// landmass. Its own index stands for it, not its id.
	pub fn rivals_on_landmass(gs: &GameState, player: i32, landmass: i32) -> i32 {
		let in_game = gs.game.active_players;
		(1..Leader::COUNT as i32)
			.filter(|&q| {
				let other = &gs.players[q as usize];
				in_game & bit(other.id) != 0
					&& q != player
					&& array_at(other.cities_on_landmass.as_deref(), landmass).unwrap_or(0) > 0
			})
			.count() as i32
	}

	/// Of the other players' cities, those city_on_sea says are on the sea
	/// (the owner's byte against the whole id).
	pub fn foreign_cities_on(gs: &GameState, player: i32, sea: i32) -> i32 {
		let id = gs.players[player as usize].id;
		(0..=gs.city_list.last)
			.filter_map(|i| find_city(gs, i))
			.filter(|&city| {
				u32::from(gs.cities[city].owner) != id as u32 && City::on_sea(gs, city, sea)
			})
			.count() as i32
	}

	/// Its colonies on a landmass.
	pub fn colonies_on_landmass(gs: &GameState, player: i32, landmass: i32) -> i32 {
		buildings_on(gs, &gs.players[player as usize], &gs.colony_list, landmass)
	}

	/// Its airbases on a landmass.
	pub fn airbases_on_landmass(gs: &GameState, player: i32, landmass: i32) -> i32 {
		buildings_on(gs, &gs.players[player as usize], &gs.airbase_list, landmass)
	}

	/// Its radar towers on a landmass.
	pub fn radar_towers_on_landmass(gs: &GameState, player: i32, landmass: i32) -> i32 {
		buildings_on(
			gs,
			&gs.players[player as usize],
			&gs.radar_tower_list,
			landmass,
		)
	}

	/// Whether a unit is hostile to it: it is at war with the unit's owner as
	/// it sees it, or has contact bit 0x20 with them. The original inlines
	/// the owner as it sees it twice, asking the ability each time.
	pub fn at_war_or_surprise_attack_unit(gs: &GameState, player: i32, unit: UnitRef) -> bool {
		let leader = &gs.players[player as usize];
		if leader.at_war[owner_seen_by(gs, leader.id, unit) as usize] != 0 {
			return true;
		}
		leader.contact[owner_seen_by(gs, leader.id, unit) as usize] & Leader::WAR_PLOTTED != 0
	}
}

fn has_tech_for_mask(gs: &GameState, tech: i32, mask: impl FnOnce() -> u32) -> bool {
	if tech == -1 {
		return true;
	}
	if tech == gs.scenario.tech_count {
		return false;
	}
	knows(gs, mask(), tech)
}

/// Whether `viewer` knows a tech, for -1 too. ai_airdrop_value (0x0044b870)
/// asks resource_visible_to for the holder of an empty tile. For player -1,
/// has_tech (0x00561440) gets its bit from 0xa52e98 - 0x20e4 + 0x1c,
/// interface_sounds[26] + 0x20: the sound's properties[5], which only the
/// sounds' constructor writes, with 0 (SoundBase, `civ3_engine::audio`),
/// so the bit is always the barbarians'.
pub fn viewer_has_tech(gs: &GameState, viewer: i32, tech: i32) -> bool {
	if viewer != -1 {
		return Leader::has_tech(gs, viewer, tech);
	}
	const SOUND_PROPERTIES_5: u32 = 0;
	has_tech_for_mask(gs, tech, || 1u32 << (SOUND_PROPERTIES_5 & 31))
}
