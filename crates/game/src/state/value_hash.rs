//! The value hash's walk of the game.
//!
//! The walk hashes the game's state by value: the game, the scenario with
//! its map and tiles, the players, the units, the cities and their
//! citizens, the units on each tile, the trade network, the replay log and
//! the C runtime's rand state, field by field in a fixed order, so that the
//! hash is independent of where anything lives and leaves out padding,
//! unset fields and the interface's and media's state. With a dump it
//! writes each visited path and value (`CIV3R_VALUE_DUMP`), so two builds'
//! dumps of one state diff line by line.
//!
//! The objects that references resolve to are registered first (tiles,
//! units, cities, citizens and the scenario's records by section), then
//! the walk hashes each top-level field. The interface's part of the hash
//! (the received chat, Summary Replay's events, the lobby filters) follows
//! the walk in the interface's entry (`civ3_ui::state::value_hash`), on the
//! same hasher.

use std::io::Write;

use civ3_base::hash::{Hasher, ObjectKey};
use civ3_engine::state::EngineState;

use crate::biq;
use crate::city::CityWalk;
use crate::replay::ReplayArenas;
use crate::state::{GameState, WalkCounts};
use crate::trash_array::{ListItem, TrashArray};

/// A walk's hash, and how many of its markers stood for something present
/// that the hash does not see (presence, unresolved references, buffers it
/// could not read).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ValueHash {
	pub hash: u64,
	pub elsewhere: u64,
}

// Occupied slots retain the list-item base until unlink. Use the same
// membership for registering identities and walking the owned records.
fn list_objects<H: ListItem>(list: &TrashArray<H>, mut f: impl FnMut(i32, H)) {
	for id in 0..=list.last {
		if let Some(item) = list.object(id) {
			f(id, item);
		}
	}
}

// The scenario's records of a section, as objects that references resolve
// to: a reference to one names it by its place, ObjectKey::place::<T>(index).
// A table that does not hold its count registers none.
fn sections<T: 'static>(h: &mut Hasher<'_>, kind: &'static str, records: Option<&[T]>, count: i32) {
	let Some(records) = records else {
		return;
	};
	if count < 0 || count as usize > records.len() {
		return;
	}
	for i in 0..count {
		h.object(ObjectKey::place::<T>(i as u64), kind, -1, i);
	}
}

/// The game's walk: the scenario's counts that bound the
/// game's arrays as the hasher's context, the objects that references
/// resolve to, then the game's state in order.
pub fn walk(h: &mut Hasher<'_>, gs: &GameState, es: &EngineState) {
	let scenario = &*gs.scenario;
	let map = &scenario.map;

	// Counts read from the active scenario bound the game-owned arrays.
	h.set_context(WalkCounts {
		building_count: scenario.building_count,
		unit_type_count: scenario.unit_type_count,
		resource_count: scenario.resource_count,
		spaceship_part_count: scenario.rules.spaceship_part_count,
		tech_count: scenario.tech_count,
		tile_count: u32::from(map.tile_count),
	});

	// The objects, first: a pointer resolves to one that is hashed later.
	if let Some(table) = map.tiles.as_deref()
		&& table.len() >= usize::from(map.tile_count)
	{
		for (i, &tile) in table[..usize::from(map.tile_count)].iter().enumerate() {
			if gs.tiles.contains(tile) {
				h.object(ObjectKey::of(tile), "tile", -1, i as i32);
			}
		}
	}
	list_objects(&gs.unit_list, |id, unit| {
		h.object(ObjectKey::of(unit), "unit", -1, id);
	});
	list_objects(&gs.city_list, |id, city| {
		h.object(ObjectKey::of(city), "city", -1, id);
		list_objects(&gs.cities[city].citizens, |k, citizen| {
			h.object(ObjectKey::of(citizen), "citizen", id, k);
		});
	});
	sections::<biq::building::Building>(
		h,
		"BLDG",
		scenario.buildings.as_deref(),
		scenario.building_count,
	);
	sections::<biq::citizen::CitizenType>(
		h,
		"CTZN",
		scenario.citizens.as_deref(),
		scenario.citizen_count,
	);
	sections::<biq::map_objects::CityInfo>(
		h,
		"CITY",
		scenario.cities.as_deref(),
		scenario.city_count,
	);
	sections::<biq::map_objects::ColonyInfo>(
		h,
		"CLNY",
		scenario.colonies.as_deref(),
		scenario.colony_count,
	);
	sections::<biq::culture::CulturalOpinion>(
		h,
		"CULT",
		scenario.cultures.as_deref(),
		scenario.culture_count,
	);
	sections::<biq::difficulty::DifficultyLevel>(
		h,
		"DIFF",
		scenario.difficulties.as_deref(),
		scenario.difficulty_count,
	);
	sections::<biq::era::Era>(h, "ERAS", scenario.eras.as_deref(), scenario.era_count);
	sections::<biq::espionage::EspionageMission>(
		h,
		"ESPN",
		scenario.espionage.as_deref(),
		scenario.espionage_count,
	);
	sections::<biq::experience::ExperienceLevel>(
		h,
		"EXPR",
		scenario.experience.as_deref(),
		scenario.experience_count,
	);
	sections::<biq::civilization::GameRace>(
		h,
		"RACE",
		scenario.civilizations.as_deref(),
		scenario.civilization_count,
	);
	sections::<biq::resource::Resource>(
		h,
		"GOOD",
		scenario.resources.as_deref(),
		scenario.resource_count,
	);
	sections::<biq::government::GovernmentType>(
		h,
		"GOVT",
		scenario.governments.as_deref(),
		scenario.government_count,
	);
	sections::<biq::leader::LeaderInfo>(
		h,
		"LEAD",
		scenario.leaders.as_deref(),
		scenario.leader_count,
	);
	sections::<biq::unit_type::UnitPrototype>(
		h,
		"PRTO",
		scenario.unit_types.as_deref(),
		scenario.unit_type_count,
	);
	sections::<biq::map_objects::StartLocationInfo>(
		h,
		"SLOC",
		scenario.start_locations.as_deref(),
		scenario.start_location_count,
	);
	sections::<biq::tech::Tech>(h, "TECH", scenario.techs.as_deref(), scenario.tech_count);
	sections::<biq::worker_job::TerraformImprovement>(
		h,
		"TFRM",
		scenario.worker_jobs.as_deref(),
		scenario.worker_job_count,
	);
	sections::<biq::terrain::TerrainInfo>(
		h,
		"TERR",
		scenario.terrains.as_deref(),
		scenario.terrain_count,
	);
	sections::<biq::map_objects::UnitInfo>(
		h,
		"UNIT",
		scenario.units.as_deref(),
		scenario.unit_count,
	);
	sections::<biq::world_size::WorldSize>(
		h,
		"WSIZ",
		scenario.world_sizes.as_deref(),
		scenario.world_size_count,
	);

	h.field("game", &gs.game);
	h.group("scenario", |h| scenario.visit_in(h, &gs.tiles));
	if gs.map_options != 0 {
		h.field("map_options", &gs.map_options);
	}
	if let Some(extra) = &gs.expanded_civs {
		h.field("races_high", &extra.in_play);
		h.array(
			"unit_masks_high",
			Some(&extra.unit_masks),
			extra.unit_masks.len() as i64,
		);
	}
	h.field("players", &*gs.players);
	h.field("unit_list", &gs.unit_list);
	h.group("units", |h| {
		list_objects(&gs.unit_list, |id, unit| {
			h.at(i64::from(id), &gs.units[unit])
		});
	});
	h.field("city_list", &gs.city_list);
	h.group("cities", |h| {
		list_objects(&gs.city_list, |id, city| {
			let walk = CityWalk {
				city: &gs.cities[city],
				citizens: &gs.citizens,
			};
			h.at(i64::from(id), &walk);
		});
	});
	h.field("tile_units", &gs.tile_units);
	h.field("path_manager", &gs.path_manager);
	h.group("replay", |h| {
		gs.replay.visit_in(
			h,
			ReplayArenas {
				turn_nodes: &gs.replay_turn_nodes,
				entry_nodes: &gs.replay_entry_nodes,
				turns: &gs.replay_turns,
				entries: &gs.replay_entries,
			},
		);
	});
	// The C runtime's rand state, registered at the game's start.
	h.host_dword("holdrand", es.rand.holdrand);
}

/// The game's value hash (the walk alone): what the hash step gives while
/// the interface adds nothing (no CIV3R_HASH_CHAT, neither Summary Replay
/// nor the lobby's Filters open), with each value written to `dump` where
/// given.
pub fn value_hash(gs: &GameState, es: &EngineState, dump: Option<&mut dyn Write>) -> ValueHash {
	let mut h = match dump {
		Some(dump) => Hasher::with_dump(dump),
		None => Hasher::new(),
	};
	walk(&mut h, gs, es);
	ValueHash {
		hash: h.value(),
		elsewhere: h.elsewhere(),
	}
}

/// The first line where two dumps differ, counted from 1, with each dump's
/// line (empty past its end), or none where they are the same.
pub fn first_difference<'a>(a: &'a str, b: &'a str) -> Option<(usize, &'a str, &'a str)> {
	let mut lines_a = a.split('\n');
	let mut lines_b = b.split('\n');
	let mut line = 1;
	loop {
		match (lines_a.next(), lines_b.next()) {
			(None, None) => return None,
			(x, y) if x != y => return Some((line, x.unwrap_or_default(), y.unwrap_or_default())),
			_ => line += 1,
		}
	}
}
