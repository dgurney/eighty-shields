//! The meaning of an index depends on the category of the referenced
//! record. Check these links before switching categories, as well as when
//! lists from different scenarios are combined.
use super::{Biq, Tag, after, number, put, rules_tail, set_start_units, start_units};
use crate::{
	catalog::{Catalog, record_name},
	layout, objects, records, strategy,
};
use anyhow::{Result, ensure};
use civ3_game::biq::{resource::Resource, unit_type::UnitPrototype as Unit};

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Category {
	Era,
	Building,
	Part,
	Resource,
	Unit,
}

impl Category {
	pub fn apply(self, data: &mut Biq, id: usize, value: i32) -> Result<Vec<String>> {
		match self {
			Self::Era => Ok(super::move_advance(data, id, value)),
			Self::Building | Self::Part => Ok(building(data, id, self, value)),
			Self::Resource => Ok(resource(data, id, value)),
			Self::Unit => unit(data, id, value),
		}
	}
}

pub fn default_units(rule: &[u8]) -> [(&'static str, usize, Option<i32>); 10] {
	let t = rules_tail(rule);
	let land = Some(Unit::LAND);
	[
		("Captured unit", t + 112, None),
		("First starting unit", t + 120, land),
		("Second starting unit", t + 124, land),
		("Scout", t + 108, land),
		("Battle-created unit", t + 60, land),
		("Build-army unit", t + 64, None),
		("Basic barbarian", t + 4, land),
		("Advanced barbarian", t, land),
		("Barbarian sea unit", t + 8, Some(Unit::SEA)),
		("Flag unit", after(rule, t + 160, 64) + 24, land),
	]
}

pub fn trades(row: &[u8]) -> bool {
	matches!(number(row, 56), Resource::STRATEGIC | Resource::LUXURY)
}

const REQUIREMENTS: [(Tag, &[usize]); 3] = [
	(b"PRTO", &[120, 124, 128]),
	(b"BLDG", &[224, 228]),
	(b"TFRM", &[72, 76]),
];

pub enum Replacement {
	Any,
	Unit(i32),
	Resource,
}

impl Replacement {
	pub fn for_record(data: &Biq, tag: Tag, id: usize) -> Self {
		match tag {
			b"PRTO" => Self::Unit(number(data.row(tag, id), 152)),
			b"GOOD"
				if REQUIREMENTS.iter().any(|&(t, positions)| {
					data.rows(t)
						.iter()
						.any(|r| positions.iter().any(|&at| number(r, at) == id as i32))
				}) =>
			{
				Self::Resource
			}
			_ => Self::Any,
		}
	}
	pub fn allows(&self, row: &[u8]) -> bool {
		match self {
			Self::Any => true,
			Self::Unit(class) => number(row, 152) == *class && number(row, 156) < 0,
			Self::Resource => trades(row),
		}
	}
	pub fn hint(&self) -> &'static str {
		match self {
			Self::Any => "",
			Self::Unit(Unit::LAND) => "Choose another land unit.",
			Self::Unit(Unit::SEA) => "Choose another sea unit.",
			Self::Unit(_) => "Choose another air unit.",
			Self::Resource => {
				"Choose a strategic or luxury resource to keep existing requirements."
			}
		}
	}
}

pub const WONDER_LINKS: [(usize, &str); 3] = [
	(128, "Doubles happiness of"),
	(132, "Gain in every city"),
	(136, "Gain in every city on continent"),
];

fn building(data: &mut Biq, id: usize, field: Category, value: i32) -> Vec<String> {
	let mut changes = Vec::new();
	let row = data.edit(b"BLDG", id);
	let flags = number(row, 236);
	let kind = if field == Category::Part {
		put(row, 212, value);
		if value < 0 {
			return changes;
		}
		if flags & 12 != 0 {
			changes.push("Change the category to Improvement.".into());
		}
		0
	} else {
		let part = number(row, 212);
		if value != 0 && part >= 0 {
			changes.push(format!(
				"Clear the assignment to spaceship part {}.",
				part + 1
			));
			put(row, 212, -1);
		}
		value
	};
	put(row, 236, (flags & !12) | kind << 2);
	// The separate effects words survive a category change. Only the
	// three grants to other buildings are exclusive to great wonders.
	if kind != 1 {
		for (at, label) in WONDER_LINKS {
			let other = number(data.row(b"BLDG", id), at);
			if other >= 0 {
				let i = other as usize;
				let name = record_name(b"BLDG", i, data.row(b"BLDG", i));
				changes.push(format!("Clear “{label}” for {name}."));
				put(data.edit(b"BLDG", id), at, -1);
			}
		}
	}
	changes
}

fn resource(data: &mut Biq, id: usize, kind: i32) -> Vec<String> {
	let mut changes = Vec::new();
	let row = data.edit(b"GOOD", id);
	put(row, 56, kind);
	if kind != Resource::BONUS {
		return changes;
	}
	if number(row, 60) != 0 || number(row, 64) != 0 {
		changes.push("Reset the appearance ratio and disappearance chance to zero.".into());
		put(row, 60, 0);
		put(row, 64, 0);
	}
	for (tag, positions) in REQUIREMENTS {
		let mut names = Vec::new();
		for rows in 0..data.rows(tag).len() {
			for &at in positions {
				let row_data = data.row(tag, rows);
				if number(row_data, at) == id as i32 {
					let name = record_name(tag, rows, row_data);
					if !names.contains(&name) {
						names.push(name);
					}
					put(data.edit(tag, rows), at, -1);
				}
			}
		}
		if !names.is_empty() {
			changes.push(format!("Remove the requirement from {}.", names.join(", ")));
		}
	}
	changes
}

fn unit(data: &mut Biq, id: usize, class: i32) -> Result<Vec<String>> {
	let mut changes = Vec::new();
	let before = data.clone();
	let name = record_name(b"PRTO", id, data.row(b"PRTO", id));
	let mut prototypes = records::variants(data, id);
	prototypes.push(id);
	let affected = |k: i32| prototypes.contains(&(k as usize));
	for &i in &prototypes {
		put(data.edit(b"PRTO", i), 152, class);
	}
	let mut upgrades = Vec::new();
	for rows in 0..data.rows(b"PRTO").len() {
		let row = data.row(b"PRTO", rows);
		let to = number(row, 116);
		if to >= 0
			&& (affected(rows as i32) || affected(to))
			&& number(row, 152) != number(data.row(b"PRTO", to as usize), 152)
		{
			let from = record_name(b"PRTO", rows, row);
			if !upgrades.contains(&from) {
				upgrades.push(from);
			}
			put(data.edit(b"PRTO", rows), 116, -1);
		}
	}
	if !upgrades.is_empty() {
		changes.push(format!(
			"Remove the upgrade paths from {}.",
			upgrades.join(", ")
		));
	}
	for (label, at, expected) in default_units(data.row(b"RULE", 0)) {
		if expected.is_some_and(|c| c != class) && affected(number(data.row(b"RULE", 0), at)) {
			put(data.edit(b"RULE", 0), at, -1);
			changes.push(format!("Clear “{label}” in General settings."));
		}
	}
	if class != Unit::LAND {
		let mut players = Vec::new();
		for rows in 0..data.rows(b"LEAD").len() {
			let mut entries = start_units(data.row(b"LEAD", rows));
			let n = entries.len();
			entries.retain(|&(k, _)| !affected(k));
			if n != entries.len() {
				set_start_units(data.edit(b"LEAD", rows), &entries);
				players.push((rows + 1).to_string());
			}
		}
		if !players.is_empty() {
			let which = if players.len() == 1 {
				format!("Player {}", players[0])
			} else if players.len() == data.rows(b"LEAD").len() {
				format!("all {} players", players.len())
			} else {
				format!("Players {}", players.join(", "))
			};
			changes.push(format!(
				"Remove {name} from the starting units for {which}."
			));
		}
	}
	let mut removed = Vec::new();
	for (rows, row) in data.rows(b"UNIT").iter().enumerate() {
		if affected(number(row, 44)) {
			let tile = layout::tile_of(data, b"UNIT", row).unwrap();
			if objects::check_unit_site(data, tile, class).is_err() {
				let (x, y) = layout::position(b"UNIT", row);
				let catalog = Catalog {
					data,
					defaults: data,
				};
				let placed = objects::unit_name(&catalog, rows);
				changes.push(format!("Remove {placed} at ({x}, {y})."));
				removed.push(rows);
			}
		}
	}
	for i in removed.into_iter().rev() {
		data.rows_mut(b"UNIT").remove(i);
	}
	let old = records::strategies(data, id);
	let mut keep = old;
	for (role, label) in strategy::NAMES.iter().enumerate() {
		if old & (1 << role) != 0 && strategy::class(role) != class {
			keep &= !(1 << role);
			changes.push(format!("Remove the {label} AI strategy."));
		}
	}
	if keep != old {
		records::set_strategies(data, id, keep)?;
		strategy::update_orders(&before, data, id);
	}
	Ok(changes)
}

// Only check dependencies which cross the boundary of an import.
// An author can import a complete set, including existing exceptions.
pub fn check_import(data: &Biq, chosen: impl Fn(Tag) -> bool) -> Result<()> {
	for (tag, positions) in REQUIREMENTS {
		if chosen(tag) == chosen(b"GOOD") {
			continue;
		}
		for (rows, row) in data.rows(tag).iter().enumerate() {
			for &at in positions {
				let k = number(row, at);
				if k >= 0 {
					let good = data.row(b"GOOD", k as usize);
					ensure!(
						trades(good),
						"{} requires {}, which would be a bonus resource. Import the related rules together or change the requirement first.",
						record_name(tag, rows, row),
						record_name(b"GOOD", k as usize, good)
					);
				}
			}
		}
	}
	if chosen(b"BLDG") != chosen(b"RULE")
		&& let Some((id, part)) =
			super::removed_parts(data, number(data.row(b"RULE", 0), 96)).next()
	{
		let building = record_name(b"BLDG", id, data.row(b"BLDG", id));
		anyhow::bail!(
			"{building} would need spaceship part {}, which is missing. Import General settings and Improvements and wonders together.",
			part + 1
		);
	}
	let unit = |k: i32| data.row(b"PRTO", k as usize);
	if chosen(b"RULE") != chosen(b"PRTO") {
		let row_data = data.row(b"RULE", 0);
		for (label, at, class) in default_units(row_data) {
			let k = number(row_data, at);
			ensure!(
				k < 0 || class.is_none_or(|c| number(unit(k), 152) == c),
				"“{label}” would have the wrong unit class. Import General settings and Units together."
			);
		}
	}
	if chosen(b"LEAD") != chosen(b"PRTO") {
		for (i, player) in data.rows(b"LEAD").iter().enumerate() {
			for (k, _) in start_units(player) {
				ensure!(
					k < 0 || number(unit(k), 152) == Unit::LAND,
					"Player {} would start with a sea or air unit. Import player data and unit rules together.",
					i + 1
				);
			}
		}
	}
	Ok(())
}
