//! The players' queries of techs, wonders and sight. The original inlines
//! the test of a known tech and the city list's lookup in each.

use civ3_base::x86::bit;

use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::{Citizen, City, CityRef};
use crate::id_list::IdList;
use crate::player::Player;
use crate::state::{GameState, find_city, scenario};
use crate::tile::MapBuildingRef;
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
		.per_tech_1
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
fn obsolete(gs: &GameState, p: &Player, b: &Building) -> bool {
	let tech = b.obsolete_by;
	tech != -1 && tech != gs.scenario.tech_count && knows(gs, bit(p.id), tech)
}

/// The building's government is any, or the player's.
fn allowed(p: &Player, b: &Building) -> bool {
	let required = b.required_government;
	required == -1 || required == p.government
}

fn great_wonder_city(gs: &GameState, building: i32) -> Option<CityRef> {
	find_city(gs, gs.game.wonder_city(building))
}

/// The city of the player's small wonder; a player without the array has it
/// in none.
fn small_wonder_city(gs: &GameState, p: &Player, building: i32) -> Option<CityRef> {
	find_city(
		gs,
		array_at(p.small_wonder_cities.as_deref(), building).unwrap_or(-1),
	)
}

/// Whether a wonder's city counts: the player's (its owner's byte against
/// the whole id), and `only` unless that is none.
fn counts(gs: &GameState, p: &Player, city: Option<CityRef>, only: Option<CityRef>) -> bool {
	city.is_some_and(|c| {
		(only.is_none() || Some(c) == only) && u32::from(gs.cities[c].owner) == p.id as u32
	})
}

/// The landmass of (x, y), whose tile the original finds by tile_at's
/// index, inlined, from coordinates that are words.
pub(crate) fn landmass_at(gs: &GameState, x: i32, y: i32) -> i16 {
	let map = &gs.scenario.map;
	let t = map.tile(gs, map.tile_index(x, y));
	gs.tiles[t].get_landmass()
}

/// The player's colonies, airbases or radar towers on a landmass: their
/// list's objects of its own (the owner's byte against the whole id).
fn buildings_on(
	gs: &GameState,
	p: &Player,
	buildings: &IdList<MapBuildingRef>,
	landmass: i32,
) -> i32 {
	(0..=buildings.last)
		.filter_map(|i| buildings.object(i))
		.filter(|&b| {
			let b = &gs.map_buildings[b];
			u32::from(b.owner()) == p.id as u32
				&& i32::from(landmass_at(gs, i32::from(b.x()), i32::from(b.y()))) == landmass
		})
		.count() as i32
}

/// The owner of a unit as a player sees it (units::owner_seen_by): the
/// barbarians for one of hidden nationality where the player is a
/// civilization other than the owner.
pub(crate) fn owner_seen_by(gs: &GameState, id: i32, u: UnitRef) -> i32 {
	let owner = gs.units[u].owner;
	if Unit::has_ability(gs, u, UnitType::HIDDEN_NATIONALITY as i32)
		&& id != -1
		&& id != 0
		&& id != owner
	{
		0
	} else {
		owner
	}
}

impl Player {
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
		let o = &mut gs.players[other as usize];
		if o.id == 0 || other == id {
			return;
		}
		o.relations[id as usize][Player::AGGRESSION as usize] += n;
		o.relations[id as usize][Player::AGGRESSION_NOW as usize] += n;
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

	/// Whether it knows a tech whose flags include all of `flags`. The tech
	/// count and the records are read once, before the loop.
	pub fn knows_tech_with_flags(gs: &GameState, player: i32, flags: u32) -> bool {
		let id = gs.players[player as usize].id;
		(0..gs.scenario.tech_count)
			.any(|i| scenario::tech(gs, i).flags & flags == flags && knows(gs, bit(id), i))
	}

	/// How many of its cities, or `city` alone unless it is none, have a
	/// wonder or a small wonder whose wonder_flags have one of `flags`, of
	/// the buildings its government may have. A building that is a great
	/// wonder takes the first branch, whatever its small wonder bit, and
	/// only there do obsolete wonders not count; the original tests the
	/// government a second time there, against the same value.
	pub fn count_wonders_with_flag(
		gs: &GameState,
		player: i32,
		flags: u32,
		city: Option<CityRef>,
	) -> i32 {
		let p = &gs.players[player as usize];
		let mut count = 0;
		for b in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, b);
			if !allowed(p, bldg) || bldg.wonder_flags & flags == 0 {
				continue;
			}
			let at = if bldg.characteristics & Building::WONDER != 0 {
				if obsolete(gs, p, bldg) {
					continue;
				}
				great_wonder_city(gs, b)
			} else if bldg.characteristics & Building::SMALL_WONDER != 0 {
				small_wonder_city(gs, p, b)
			} else {
				continue;
			};
			if counts(gs, p, at, city) {
				count += 1;
			}
		}
		count
	}

	/// The same of small_wonder_flags: here a small wonder's bit takes the
	/// first branch, and obsolete great wonders count too.
	pub fn count_wonders_with_small_flag(
		gs: &GameState,
		player: i32,
		flags: u32,
		city: Option<CityRef>,
	) -> i32 {
		let p = &gs.players[player as usize];
		let mut count = 0;
		for b in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, b);
			if !allowed(p, bldg) || bldg.small_wonder_flags & flags == 0 {
				continue;
			}
			let at = if bldg.characteristics & Building::SMALL_WONDER != 0 {
				small_wonder_city(gs, p, b)
			} else if bldg.characteristics & Building::WONDER != 0 {
				great_wonder_city(gs, b)
			} else {
				continue;
			};
			if counts(gs, p, at, city) {
				count += 1;
			}
		}
		count
	}

	/// Whether one of its cities has a great wonder, not obsolete for it and
	/// of a building its government may have, that doubles the happiness of
	/// `building`.
	pub fn has_wonder_doubling_happiness_of(gs: &GameState, player: i32, building: i32) -> bool {
		let p = &gs.players[player as usize];
		(0..gs.scenario.building_count).any(|b| {
			let bldg = scenario::building(gs, b);
			bldg.characteristics & Building::WONDER != 0
				&& bldg.doubles_happiness_of == building
				&& allowed(p, bldg)
				&& !obsolete(gs, p, bldg)
				&& counts(gs, p, great_wonder_city(gs, b), None)
		})
	}

	/// Whether it sees (x, y) now, on the game's map. The original inlines
	/// tile_at's index, unchecked, and looks the tile up once for each of the
	/// four masks, the same tile each time.
	pub fn sees_tile(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
		let id = gs.players[player as usize].id;
		let map = &gs.scenario.map;
		let t = &gs.tiles[map.tile(gs, map.tile_index(x, y))];
		let seen = t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon;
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

	/// Its units in a state (Unit::State) at (x, y).
	pub fn units_in_state_at(gs: &GameState, player: i32, state: i32, x: i32, y: i32) -> i32 {
		let id = gs.players[player as usize].id;
		units(gs)
			.filter(|u| u.owner == id && u.x == x && u.y == y && u.state == state)
			.count() as i32
	}

	/// Its units in a state on a landmass.
	pub fn units_in_state_on(gs: &GameState, player: i32, state: i32, landmass: i32) -> i32 {
		let id = gs.players[player as usize].id;
		units(gs)
			.filter(|u| {
				u.owner == id
					&& i32::from(landmass_at(gs, u.x, u.y)) == landmass
					&& u.state == state
			})
			.count() as i32
	}

	/// The landmass of its capital, -1 for none.
	pub fn capital_landmass(gs: &GameState, player: i32) -> i32 {
		let capital = gs.players[player as usize].capital;
		find_city(gs, capital).map_or(-1, |c| {
			let c = &gs.cities[c];
			i32::from(landmass_at(gs, i32::from(c.x), i32::from(c.y)))
		})
	}

	/// The players 1 to 31 in the game, but itself, with cities on a
	/// landmass. Its own index stands for it, not its id.
	pub fn rivals_on_landmass(gs: &GameState, player: i32, landmass: i32) -> i32 {
		let in_game = gs.game.player_bits;
		(1..Player::COUNT as i32)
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
	pub fn is_hostile_unit(gs: &GameState, player: i32, u: UnitRef) -> bool {
		let p = &gs.players[player as usize];
		if p.at_war[owner_seen_by(gs, p.id, u) as usize] != 0 {
			return true;
		}
		p.contact[owner_seen_by(gs, p.id, u) as usize] & Player::WAR_PLOTTED != 0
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
		return Player::has_tech(gs, viewer, tech);
	}
	const SOUND_PROPERTIES_5: u32 = 0;
	has_tech_for_mask(gs, tech, || 1u32 << (SOUND_PROPERTIES_5 & 31))
}
