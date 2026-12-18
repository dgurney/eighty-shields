use crate::{
	biq::{Biq, number, put},
	catalog::{
		Catalog, after, array, encode, leader_tail, race_head, record_name, set_array, string,
	},
};
use anyhow::{Result, ensure};
use civ3_game::biq::{
	map_records::{MAP_OPTIONS_VERSION, RANDOMIZE_RESOURCES},
	world_size::WorldSize,
};
use std::rc::Rc;

pub fn extra_sizes(data: &Biq) -> bool {
	data.rows(b"WSIZ").len() > WorldSize::LEGACY_COUNT as usize
}

pub fn map_options(data: &Biq) -> Option<u32> {
	let map = data.rows(b"WMAP").first()?;
	let version = data.rows(b"VER#").first()?;
	if version.len() < 16
		|| (number(version, 8) as u32, number(version, 12) as u32) != MAP_OPTIONS_VERSION
	{
		return None;
	}
	let at = after(map, 0, 4) + 164;
	Some(number(map, at) as u32)
}

pub fn randomize_resources(data: &Biq) -> bool {
	map_options(data).unwrap_or_default() & RANDOMIZE_RESOURCES != 0
}

pub fn set_randomize_resources(data: &mut Biq, enabled: bool) {
	let stored = map_options(data);
	let options = stored.unwrap_or_default();
	if (options & RANDOMIZE_RESOURCES != 0) == enabled {
		return;
	}
	let new = options ^ RANDOMIZE_RESOURCES;
	let map = data.edit(b"WMAP", 0);
	let at = after(map, 0, 4) + 164;
	if new == 0 {
		map.drain(at..at + 4);
	} else if stored.is_some() {
		put(map, at, new as i32);
	} else {
		map.splice(at..at, new.to_le_bytes());
	}
	set_format(data, new != 0);
}

pub fn update_format(data: &mut Biq) {
	set_format(data, map_options(data).is_some());
}

// BIQ 13.00 requires XCIV. BIQ 13.02 can carry a map with either roster.
pub fn set_format(data: &mut Biq, map_options: bool) {
	let (major, minor) = if map_options {
		MAP_OPTIONS_VERSION
	} else if data.has(b"XCIV") {
		(13, 0)
	} else if extra_sizes(data) {
		WorldSize::BIQ_VERSION
	} else if number(data.row(b"VER#", 0), 8) == 13 {
		(12, 8)
	} else {
		return;
	};
	if major == 13 && data.has(b"GAME") {
		upgrade_timers(data);
	}
	let version = data.edit(b"VER#", 0);
	put(version, 8, major as i32);
	put(version, 12, minor as i32);
}

// These parallel arrays are separated by the clock, search folders, and
// rules. Changing the playable list must carry alliances by civilization.
pub fn alliances_offset(game: &[u8]) -> usize {
	after(game, 8, 4) + 104 + 5200
}
pub fn victory_offset(game: &[u8]) -> usize {
	alliances_offset(game) + number(game, 8) as usize * 4
}
pub fn playables(game: &[u8]) -> Vec<(i32, i32)> {
	let start = alliances_offset(game);
	array(game, 8)
		.into_iter()
		.enumerate()
		.map(|(i, id)| (id, number(game, start + i * 4)))
		.collect()
}
pub fn set_playables(game: &mut Vec<u8>, pairs: &[(i32, i32)]) {
	let start = alliances_offset(game);
	game.splice(
		start..victory_offset(game),
		pairs.iter().flat_map(|p| p.1.to_le_bytes()),
	);
	set_array(game, 8, &pairs.iter().map(|p| p.0).collect::<Vec<_>>());
}

pub fn rules_tail(rule: &[u8]) -> usize {
	after(rule, 96, 4)
}
pub fn new_player(catalog: &Catalog<'_>, human: bool) -> Vec<u8> {
	let rules = catalog.source(b"RULE").row(b"RULE", 0);
	let at = rules_tail(rules);
	let government = catalog
		.source(b"GOVT")
		.rows(b"GOVT")
		.iter()
		.position(|g| number(g, 0) != 0)
		.unwrap_or(0) as i32;
	let mut player = vec![0; 93];
	put(&mut player, 4, human as i32);
	for (i, value) in [-2, 0, number(rules, at + 88), government, -3, 0, 0, 1]
		.into_iter()
		.enumerate()
	{
		put(&mut player, 60 + i * 4, value);
	}
	let units: Vec<_> = [number(rules, at + 120), number(rules, at + 124)]
		.into_iter()
		.filter(|&id| id >= 0)
		.collect();
	set_start_units(
		&mut player,
		&units.iter().map(|&u| (u, 1)).collect::<Vec<_>>(),
	);
	player
}

pub fn assigned_player(data: &Biq, except: usize, civ: i32) -> Option<usize> {
	if civ <= 0 {
		return None;
	}
	data.rows(b"LEAD").iter().enumerate().find_map(|(id, row)| {
		(id != except && number(row, leader_tail(row) + 16) == civ).then_some(id)
	})
}

pub fn unassign(data: &mut Biq, id: usize) {
	let row = data.edit(b"LEAD", id);
	let at = leader_tail(row) + 16;
	put(row, at, -3);
}

#[derive(Default, Debug, PartialEq)]
pub struct PlayerOverrides {
	name: String,
	gender: i32,
	color: i32,
	advances: Vec<i32>,
}

impl PlayerOverrides {
	pub fn stored(player: &[u8]) -> Self {
		let gender = after(player, 48, 8);
		Self {
			name: string(player, 8, 40),
			gender: number(player, gender),
			color: number(player, leader_tail(player) + 20),
			advances: array(player, gender + 4),
		}
	}
	pub fn inherited(catalog: &Catalog<'_>, civ: i32) -> Option<Self> {
		let race = catalog.source(b"RACE").rows(b"RACE").get(civ as usize)?;
		let h = race_head(race);
		let t = h + 2288;
		let mut advances: Vec<_> = (36..52)
			.step_by(4)
			.map(|p| number(race, t + p))
			.filter(|&id| id >= 0)
			.collect();
		// Copy the list in advance order, as if selected in the player's list.
		advances.sort_unstable();
		advances.dedup();
		Some(Self {
			name: string(race, h, 32),
			gender: number(race, t + 4),
			color: number(race, t + 28),
			advances,
		})
	}
	pub fn describe(&self, catalog: &Catalog<'_>) -> String {
		let techs = catalog.source(b"TECH").rows(b"TECH");
		let advances = self
			.advances
			.iter()
			.filter_map(|&id| {
				let i = id as usize;
				techs.get(i).map(|row| record_name(b"TECH", i, row))
			})
			.collect::<Vec<_>>();
		let leader = if self.name.is_empty() {
			"No leader name"
		} else {
			&self.name
		};
		let gender = if self.gender == 0 { "male" } else { "female" };
		let techs = if advances.is_empty() {
			"no free advances".to_owned()
		} else {
			advances.join(", ")
		};
		format!("{leader} ({gender}) · Team color {} · {techs}", self.color)
	}
	pub fn apply(&self, player: &mut Vec<u8>) -> Result<()> {
		let gender = after(player, 48, 8);
		let color = leader_tail(player) + 20;
		if string(player, 8, 40) != self.name {
			player[8..48].copy_from_slice(&encode(&self.name, 40)?);
		}
		put(player, gender, self.gender);
		put(player, color, self.color);
		set_array(player, gender + 4, &self.advances);
		Ok(())
	}
}

pub fn start_units(player: &[u8]) -> Vec<(i32, i32)> {
	(52..after(player, 48, 8))
		.step_by(8)
		.map(|p| (number(player, p + 4), number(player, p)))
		.collect()
}
pub fn set_start_units(player: &mut Vec<u8>, units: &[(i32, i32)]) {
	let end = after(player, 48, 8);
	put(player, 48, units.len() as i32);
	player.splice(
		52..end,
		units
			.iter()
			.flat_map(|&(id, n)| [n, id])
			.flat_map(i32::to_le_bytes),
	);
}

pub fn resize_players(data: &mut Biq, defaults: &Biq, count: usize, reset: bool) -> Result<()> {
	let catalog = Catalog { data, defaults };
	ensure!(
		(1..=31).contains(&count),
		"Choose between 1 and 31 players."
	);
	ensure!(
		count <= catalog.civilizations().len(),
		"There must be a different civilization for each player."
	);
	validate_capacity(data, count)?;
	let mut slots = if reset {
		Vec::new()
	} else {
		data.rows(b"LEAD").to_vec()
	};
	crate::layout::validate_slot_count(data, count)?;
	slots.truncate(count);
	while slots.len() < count {
		slots.push(Rc::new(new_player(&catalog, slots.is_empty())));
	}
	if !data.has(b"LEAD") {
		data.set_rows(b"LEAD", []);
	}
	*data.rows_mut(b"LEAD") = slots;
	if data.has(b"WMAP") {
		let map = data.edit(b"WMAP", 0);
		let at = after(map, 0, 4);
		put(map, at + 12, count as i32);
	}
	Ok(())
}

pub fn playable_count(data: &Biq) -> Option<usize> {
	data.rows(b"GAME")
		.first()
		.map(|r| number(r, 8) as usize)
		.filter(|&count| count > 0)
}

pub fn validate_capacity(data: &Biq, slots: usize) -> Result<()> {
	let count = playable_count(data).unwrap_or_else(|| data.rows(b"RACE").len().saturating_sub(1));
	ensure!(
		count == 0 || slots <= count,
		"Select at least {slots} playable civilizations or reduce the number of player slots."
	);
	Ok(())
}

pub fn validate_players(data: &Biq) -> Result<()> {
	let players = data.rows(b"LEAD");
	if players.is_empty() {
		if let Some(map) = data.rows(b"WMAP").first() {
			validate_capacity(data, number(map, after(map, 0, 4) + 12) as usize)?;
		}
		return Ok(());
	}
	ensure!(
		players.iter().any(|p| number(p, 4) != 0),
		"Allow at least one human player."
	);
	let playable = data
		.rows(b"GAME")
		.first()
		.map(|r| array(r, 8))
		.unwrap_or_default();
	validate_capacity(data, players.len())?;
	let mut fixed = Vec::new();
	let random = if data.has(b"RACE") {
		data.rows(b"RACE").len()
	} else {
		crate::roster::STANDARD
	};
	for (i, player) in players.iter().enumerate() {
		let civ = number(player, leader_tail(player) + 16);
		if civ > 0 && civ as usize != random {
			ensure!(
				playable.is_empty() || playable.contains(&civ),
				"Player {} needs a playable civilization. Change the assignment or include it on the Scenario page.",
				i + 1
			);
			ensure!(
				!fixed.contains(&civ),
				"Player {} has the same civilization as another player. Choose a different civilization, Random, or Unassigned.",
				i + 1
			);
			fixed.push(civ);
		}
	}
	Ok(())
}

// Older scenarios omit multiplayer timers and always enable scientific
// leaders. Materialize those two defaults only when the author edits them.
pub fn upgrade_timers(data: &mut Biq) {
	let version = data.edit(b"VER#", 0);
	if (number(version, 8), number(version, 12)) < (12, 8) {
		put(version, 8, 12);
		put(version, 12, 8);
		let game = data.edit(b"GAME", 0);
		let t = after(game, 8, 4);
		let flags = number(game, t);
		put(game, t, flags | 0x40000);
	}
	let game = data.edit(b"GAME", 0);
	let at = victory_offset(game) + 2005;
	if game.len() == at {
		game.extend([24i32, 3, 1].into_iter().flat_map(i32::to_le_bytes));
	}
}
