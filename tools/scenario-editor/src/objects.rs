//! Placed objects are independent records. A stack is a group at a
//! coordinate, never a range of consecutive unit IDs.
use crate::{
	biq::{Biq, CityId, Owner, Tag, number, put},
	catalog::{Catalog, Choices, encode, leader_tail, names, race_head, record_name, string},
	layout::{self, Grid, WORKS},
	records,
	scenario::rules_tail,
};
use anyhow::{Result, ensure};
use civ3_game::{
	biq::unit_type::UnitPrototype,
	map::{Tile, map::neighbor_offset},
};
use std::rc::Rc;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Object {
	pub tag: Tag,
	pub id: usize,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Target {
	One(Object),
	Stack(usize),
	Contents(usize),
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Placement {
	City(i32),
	Unit(UnitSpec),
	Start,
	Structure(i32),
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct UnitSpec {
	pub prototype: usize,
	pub experience: i32,
	pub strategy: i32,
	pub king: bool,
	pub count: usize,
}
impl Default for UnitSpec {
	fn default() -> Self {
		Self {
			prototype: 0,
			experience: 1,
			strategy: -1,
			king: false,
			count: 1,
		}
	}
}
impl Owner {
	pub const ANY: Self = Self { kind: 0, id: 0 };
	pub const FIRST: Self = Self { kind: 3, id: 0 };

	// One choice list can contain both Player 1 and civilization 1.
	pub fn key(self) -> i32 {
		(self.kind << 16) | self.id
	}
	pub fn from_key(key: i32) -> Self {
		Self {
			kind: key >> 16,
			id: key & 0xffff,
		}
	}
	pub fn civilization(self, catalog: &Catalog<'_>) -> Option<usize> {
		let id = match self.kind {
			2 => self.id,
			3 => {
				let leader = catalog.data.rows(b"LEAD").get(self.id as usize)?;
				number(leader, leader_tail(leader) + 16)
			}
			_ => return None,
		};
		// Older files also encode Random as the first ID past the roster.
		(id > 0 && (id as usize) < catalog.source(b"RACE").rows(b"RACE").len())
			.then_some(id as usize)
	}
	pub fn matches_after_edit(self, before: &Catalog<'_>, after: &Catalog<'_>) -> bool {
		// Slots follow the seat. A renumbered civilization or tribe must
		// never inherit a brush or filter just because its index is valid.
		after.data.has(b"WMAP")
			&& match self.kind {
				3 => (self.id as usize) < after.slots(),
				2 | 1 => {
					ensure_owner(after, b"UNIT", self).is_ok()
						&& self.label(before) == self.label(after)
				}
				_ => true,
			}
	}
	pub fn label(self, catalog: &Catalog<'_>) -> String {
		let races = catalog.source(b"RACE");
		match self.kind {
			1 => {
				let row_data = races.row(b"RACE", 0);
				if (0..number(row_data, 0)).contains(&self.id) {
					let name = string(row_data, 4 + self.id as usize * 24, 24);
					if !name.is_empty() {
						return format!("Barbarians · {name}");
					}
				}
				"Barbarians".into()
			}
			2 => races.rows(b"RACE").get(self.id as usize).map_or_else(
				|| "Unknown civilization".into(),
				|r| record_name(b"RACE", self.id as usize, r),
			),
			3 => {
				let player = format!("Player {}", self.id + 1);
				if let Some(row) = catalog.data.rows(b"LEAD").get(self.id as usize) {
					let id = number(row, leader_tail(row) + 16);
					let name = if id < 0 {
						if id == -2 {
							"Random".into()
						} else {
							"Unassigned".into()
						}
					} else if id as usize >= races.rows(b"RACE").len() {
						"Random".into()
					} else {
						record_name(b"RACE", id as usize, races.row(b"RACE", id as usize))
					};
					format!("{player} · {name}")
				} else {
					player
				}
			}
			_ => "Any civilization".into(),
		}
	}
}

pub fn owners(catalog: &Catalog<'_>, any: bool, barbarians: bool) -> Choices {
	let mut list = Vec::new();
	if any {
		list.push(Owner::ANY);
	}
	list.extend((0..catalog.slots() as i32).map(|id| Owner { kind: 3, id }));
	list.extend(
		catalog
			.civilizations()
			.into_iter()
			.map(|(id, _)| Owner { kind: 2, id }),
	);
	if barbarians {
		let count = number(catalog.source(b"RACE").row(b"RACE", 0), 0);
		list.extend((0..count).rev().map(|id| Owner { kind: 1, id }));
	}
	list.into_iter()
		.map(|o| (o.key(), o.label(catalog)))
		.collect()
}

pub fn city_names(catalog: &Catalog<'_>, owner: Owner) -> Vec<String> {
	let Some(civ) = owner.civilization(catalog) else {
		return Vec::new();
	};
	let row = catalog.source(b"RACE").row(b"RACE", civ);
	(0..number(row, 0) as usize)
		.map(|i| string(row, 4 + i * 24, 24))
		.filter(|n| !n.is_empty())
		.collect()
}
pub fn available_city_names(catalog: &Catalog<'_>, owner: Owner) -> Vec<String> {
	let data = catalog.data;
	let used = (0..data.city_count())
		.map(|i| data.name(CityId(i)).text().to_lowercase())
		.collect::<std::collections::HashSet<_>>();
	city_names(catalog, owner)
		.into_iter()
		.filter(|name| !used.contains(&name.to_lowercase()))
		.collect()
}
pub fn unit_type(
	catalog: &Catalog<'_>,
	owner: Owner,
	prototype: usize,
	king: bool,
) -> Option<usize> {
	if !king {
		return Some(prototype);
	}
	let civ = owner.civilization(catalog)?;
	let row = catalog.source(b"RACE").row(b"RACE", civ);
	number(row, race_head(row) + 2288 + 72).try_into().ok()
}

pub fn unit_type_name(catalog: &Catalog<'_>, owner: Owner, prototype: usize, king: bool) -> String {
	unit_type(catalog, owner, prototype, king)
		.and_then(|kind| {
			catalog
				.source(b"PRTO")
				.rows(b"PRTO")
				.get(kind)
				.map(|p| record_name(b"PRTO", kind, p))
		})
		.unwrap_or_else(|| "Civilization-specific king".into())
}

pub fn unit_name(catalog: &Catalog<'_>, id: usize) -> String {
	let row = catalog.data.row(b"UNIT", id);
	let kind = number(row, 44) as usize;
	let custom = if row.len() >= 117 {
		string(row, 60, 57)
	} else {
		String::new()
	};
	let name = unit_type_name(
		catalog,
		layout::owner(b"UNIT", row),
		kind,
		row.len() >= 121 && number(row, 117) != 0,
	);
	if custom.is_empty() {
		name
	} else {
		format!("{custom} ({name})")
	}
}

impl Object {
	pub fn fits_terrain(self, catalog: &Catalog<'_>, tile: usize) -> bool {
		let row = catalog.data.row(self.tag, self.id);
		let rule = terrain_rule(catalog, tile);
		let row_data = catalog.data.row(b"TILE", tile);
		match self.tag {
			b"CITY" => rule[104] != 0,
			b"CLNY" => rule[structure_flag(number(row, 16))] != 0,
			b"SLOC" => row_data[34] >> 4 < Tile::COAST as u8,
			b"UNIT" => {
				let kind = number(row, 44) as usize;
				let class = number(catalog.source(b"PRTO").row(b"PRTO", kind), 152);
				unit_allowed(
					class,
					row_data,
					rule[104] != 0 && layout::short(row_data, 16) >= 0,
				)
			}
			_ => unreachable!(),
		}
	}
	pub fn tile(self, data: &Biq) -> usize {
		layout::tile_of(data, self.tag, data.row(self.tag, self.id)).unwrap()
	}
	pub fn owner(self, data: &Biq) -> Owner {
		layout::owner(self.tag, data.row(self.tag, self.id))
	}
	pub fn name(self, catalog: &Catalog<'_>) -> String {
		let data = catalog.data;
		match self.tag {
			b"CITY" => {
				let n = data.name(CityId(self.id));
				if !n.automatic() && !n.text().is_empty() {
					n.text()
				} else {
					"city".into()
				}
			}
			b"UNIT" => unit_name(catalog, self.id),
			b"SLOC" => "starting location".into(),
			b"CLNY" => structure_name(number(data.row(self.tag, self.id), 16)).into(),
			_ => unreachable!(),
		}
	}
}
pub fn structure_name(kind: i32) -> &'static str {
	["Colony", "Airfield", "Radar tower", "Outpost"][kind as usize]
}
impl Target {
	pub fn first_object(self, data: &Biq) -> Option<Object> {
		self.objects(data).into_iter().next()
	}
	pub fn objects(self, data: &Biq) -> Vec<Object> {
		let tile = match self {
			Self::One(object) => return vec![object],
			Self::Stack(tile) | Self::Contents(tile) => tile,
		};
		layout::OBJECTS
			.into_iter()
			.filter(|&t| t == b"UNIT" || matches!(self, Self::Contents(_)))
			.flat_map(|tag| layout::at(data, tag, tile).map(move |id| Object { tag, id }))
			.collect()
	}
	// A ship can be on dry land only while the tile contains a city.
	// Keep docked ships with the city on moves, cuts, and copies.
	pub fn docked(self, catalog: &Catalog<'_>) -> Vec<Object> {
		let Self::One(city @ Object { tag: b"CITY", .. }) = self else {
			return Vec::new();
		};
		let data = catalog.data;
		let tile = city.tile(data);
		let units = catalog.source(b"PRTO");
		layout::at(data, b"UNIT", tile)
			.filter_map(|id| {
				let kind = number(data.row(b"UNIT", id), 44) as usize;
				let class = number(units.row(b"PRTO", kind), 152);
				(!unit_allowed(class, data.row(b"TILE", tile), false))
					.then_some(Object { tag: b"UNIT", id })
			})
			.collect()
	}
	pub fn label(self, catalog: &Catalog<'_>) -> String {
		match self {
			Self::One(object) => object.name(catalog),
			Self::Stack(_) => format!("all {} units", self.objects(catalog.data).len()),
			Self::Contents(_) => "all objects here".into(),
		}
	}
}

pub fn ensure_owner(catalog: &Catalog<'_>, tag: Tag, owner: Owner) -> Result<()> {
	let ok = match owner.kind {
		0 => tag == b"SLOC",
		1 => {
			tag == b"UNIT"
				&& (0..number(catalog.source(b"RACE").row(b"RACE", 0), 0)).contains(&owner.id)
		}
		2 => owner.id > 0 && (owner.id as usize) < catalog.source(b"RACE").rows(b"RACE").len(),
		3 => (owner.id as usize) < catalog.slots(),
		_ => false,
	};
	ensure!(ok, "Choose a civilization or player slot as the owner.");
	Ok(())
}

pub fn terrain_rule<'a>(catalog: &Catalog<'a>, tile: usize) -> &'a [u8] {
	let id = catalog.data.row(b"TILE", tile)[34] as usize >> 4;
	let source = if catalog.data.has(b"TERR") {
		catalog.data
	} else {
		catalog.defaults
	};
	let row = source.row(b"TERR", id);
	&row[names(b"TERR", row).0..]
}

pub fn unit_allowed(class: i32, tile: &[u8], city: bool) -> bool {
	let water = tile[34] >> 4 >= Tile::COAST as u8;
	city || match class {
		UnitPrototype::LAND => !water,
		UnitPrototype::SEA => water,
		_ => true,
	}
}

pub fn unit_choices(catalog: &Catalog<'_>, tile: usize) -> Choices {
	let units = catalog.source(b"PRTO");
	let mut choices = catalog.choices(b"PRTO");
	choices.retain(|(id, _)| {
		let row = units.row(b"PRTO", *id as usize);
		check_unit_site(catalog.data, tile, number(row, 152)).is_ok()
	});
	choices
}

pub fn check_unit_site(data: &Biq, tile: usize, class: i32) -> Result<()> {
	let row = data.row(b"TILE", tile);
	ensure!(
		unit_allowed(class, row, layout::short(row, 16) >= 0),
		"{}",
		if class == UnitPrototype::SEA {
			"Place sea units on water or in a city."
		} else {
			"Place land units on land."
		}
	);
	Ok(())
}

fn structure_flag(kind: i32) -> usize {
	[105, 108, 111, 110][kind as usize]
}

fn check_building_site(data: &Biq, tile: usize) -> Result<()> {
	ensure!(
		layout::at(data, b"CITY", tile).next().is_none()
			&& layout::at(data, b"CLNY", tile).next().is_none(),
		"A city or structure already occupies this tile."
	);
	let overlay = number(data.row(b"TILE", tile), WORKS) as u32;
	ensure!(
		overlay & (Tile::GOODY_HUT | Tile::CAMP) == 0,
		"Remove the hut or camp before building here."
	);
	Ok(())
}

pub fn check_city_site(catalog: &Catalog<'_>, tile: usize) -> Result<()> {
	let data = catalog.data;
	check_building_site(data, tile)?;
	let rule = terrain_rule(catalog, tile);
	ensure!(
		rule[104] != 0,
		"The terrain rules do not allow cities on {}.",
		string(rule, 0, 32)
	);
	let grid = Grid::from(data);
	let (x, y) = grid.coords(tile);
	for k in 1..=8 {
		let (dx, dy) = neighbor_offset(k);
		if let Some(i) = grid.wrapped(x + dx, y + dy) {
			ensure!(
				layout::short(data.row(b"TILE", i), 16) < 0,
				"Leave at least one tile between cities."
			);
		}
	}
	Ok(())
}

fn check_structure_site(catalog: &Catalog<'_>, tile: usize, kind: i32) -> Result<()> {
	check_building_site(catalog.data, tile)?;
	let rule = terrain_rule(catalog, tile);
	ensure!(
		rule[structure_flag(kind)] != 0,
		"The terrain rules do not allow this structure on {}.",
		string(rule, 0, 32)
	);
	let overlay = number(catalog.data.row(b"TILE", tile), WORKS) as u32;
	ensure!(
		kind == 0 || overlay & (Tile::FORTRESS | Tile::BARRICADE) == 0,
		"Remove the fort or barricade before building here."
	);
	Ok(())
}

pub fn structure_choices(catalog: &Catalog<'_>, tile: Option<usize>) -> Choices {
	(0..=3)
		.filter(|&k| tile.is_none_or(|i| check_structure_site(catalog, i, k).is_ok()))
		.map(|k| (k, structure_name(k).to_string()))
		.collect()
}

pub fn check_start_site(data: &Biq, tile: usize) -> Result<()> {
	let target = data.row(b"TILE", tile);
	ensure!(
		target[34] >> 4 < Tile::COAST as u8,
		"Place a start on land."
	);
	let overlay = number(target, WORKS) as u32;
	ensure!(
		overlay & (Tile::GOODY_HUT | Tile::CAMP) == 0,
		"A start cannot share a tile with a hut or camp."
	);
	ensure!(
		layout::at(data, b"SLOC", tile).next().is_none(),
		"A starting location already occupies this tile."
	);
	Ok(())
}

pub fn check_location(catalog: &Catalog<'_>, tile: usize, tag: Tag, row: &[u8]) -> Result<()> {
	match tag {
		b"CITY" => check_city_site(catalog, tile),
		b"CLNY" => check_structure_site(catalog, tile, number(row, 16)),
		b"SLOC" => check_start_site(catalog.data, tile),
		b"UNIT" => {
			let prototype = number(row, 44) as usize;
			let class = number(catalog.source(b"PRTO").row(b"PRTO", prototype), 152);
			check_unit_site(catalog.data, tile, class)
		}
		_ => unreachable!(),
	}
}

fn city(catalog: &Catalog<'_>, owner: Owner, level: i32) -> Result<Vec<u8>> {
	let rules = catalog.source(b"RULE").row(b"RULE", 0);
	let t = rules_tail(rules);
	let size = [1, number(rules, t + 144) + 1, number(rules, t + 148) + 1][level as usize];
	ensure!(
		(1..=255).contains(&size),
		"Change the population limits in General settings first."
	);
	let mut row = vec![0; 66];
	let data = catalog.data;
	let next = available_city_names(catalog, owner).into_iter().next();
	if let Some(name) = next {
		row[2..26].copy_from_slice(&encode(&name, 24)?);
	} else {
		put(&mut row, 62, 1);
		let count = data
			.rows(b"CITY")
			.iter()
			.filter(|r| layout::owner(b"CITY", r) == owner)
			.count()
			+ 1;
		let name = if owner.kind == 3 {
			format!("City {count} (Player {})", owner.id + 1)
		} else {
			format!("City {count}")
		};
		row[2..26].copy_from_slice(&encode(&name, 24)?);
	}
	put(&mut row, 42, size);
	put(&mut row, 54, level);
	put(&mut row, 58, 1);
	Ok(row)
}

pub fn validate_unit(catalog: &Catalog<'_>, row: &[u8]) -> Result<()> {
	let prototype = number(row, 44) as usize;
	let source = catalog.source(b"PRTO");
	ensure!(
		prototype < source.rows(b"PRTO").len(),
		"Choose a unit type."
	);
	let role = number(row, 48);
	ensure!(
		role == -1
			|| (0..32).contains(&role) && records::strategies(source, prototype) & (1 << role) != 0,
		"Choose an AI strategy available to this unit type."
	);
	ensure!(
		(number(row, 36) as usize) < catalog.source(b"EXPR").rows(b"EXPR").len(),
		"Choose an experience level."
	);
	ensure_owner(catalog, b"UNIT", layout::owner(b"UNIT", row))
}

impl Placement {
	pub fn tag(self) -> Tag {
		match self {
			Self::City(_) => b"CITY",
			Self::Unit(_) => b"UNIT",
			Self::Start => b"SLOC",
			Self::Structure(_) => b"CLNY",
		}
	}

	// New objects are appended, even when placed on an existing stack.
	pub fn first_new_object(self, before: &Biq) -> Object {
		let tag = self.tag();
		Object {
			tag,
			id: before.rows(tag).len(),
		}
	}
}

pub fn check_capacity(data: &Biq, tag: Tag, count: usize) -> Result<()> {
	let (limit, label) = match tag {
		b"UNIT" => (8192, "units"),
		b"CITY" => (512, "cities"),
		_ => return Ok(()),
	};
	let used = data.rows(tag).len();
	ensure!(
		used + count <= limit,
		"The game supports at most {limit} {label}. The map already has {used}. Reduce the number added or remove some first."
	);
	Ok(())
}

pub fn place(
	catalog: &Catalog<'_>,
	tile: usize,
	owner: Owner,
	placement: Placement,
) -> Result<Biq> {
	let tag = placement.tag();
	let (mut row, count) = match placement {
		Placement::City(level) => (city(catalog, owner, level)?, 1),
		Placement::Unit(spec) => {
			let mut r = vec![0; 121];
			put(&mut r, 36, spec.experience);
			put(&mut r, 44, spec.prototype as i32);
			put(&mut r, 48, if spec.king { -1 } else { spec.strategy });
			put(&mut r, 117, spec.king as i32);
			(r, spec.count)
		}
		Placement::Start => (vec![0; 16], 1),
		Placement::Structure(kind) => {
			let mut r = vec![0; 20];
			put(&mut r, 16, kind);
			(r, 1)
		}
	};
	check_capacity(catalog.data, tag, count)?;
	ensure_owner(catalog, tag, owner)?;
	layout::set_owner(tag, &mut row, owner);
	if tag == b"UNIT" {
		validate_unit(catalog, &row)?;
	}
	check_location(catalog, tile, tag, &row)?;
	let (x, y) = Grid::from(catalog.data).coords(tile);
	layout::move_to(tag, &mut row, x, y);
	let mut draft = catalog.data.clone();
	if !draft.has(tag) {
		draft.set_rows(tag, []);
	}
	draft
		.rows_mut(tag)
		.extend(std::iter::repeat_n(Rc::new(row), count));
	if matches!(tag, b"CITY" | b"CLNY") {
		put(draft.edit(b"TILE", tile), 25, 0);
	}
	finish(catalog.data, &mut draft, &[tag])?;
	Ok(draft)
}

fn finish(before: &Biq, draft: &mut Biq, changed: &[Tag]) -> Result<()> {
	if changed.contains(&b"SLOC") {
		layout::sync_starts(draft);
	}
	if changed.contains(&b"CITY") || changed.contains(&b"CLNY") {
		layout::refresh_indices(draft)?;
	}
	if changed.contains(&b"CITY") {
		layout::refresh_territory(before, draft);
	}
	Ok(())
}

pub fn delete(catalog: &Catalog<'_>, target: Target) -> Result<Biq> {
	let data = catalog.data;
	let mut draft = data.clone();
	let mut items = target.objects(data);
	items.extend(target.docked(catalog));
	let changed: Vec<_> = items.iter().map(|o| o.tag).collect();
	items.sort_by_key(|o| std::cmp::Reverse(o.id));
	for object in items {
		draft.rows_mut(object.tag).remove(object.id);
	}
	finish(data, &mut draft, &changed)?;
	Ok(draft)
}

pub fn relocate(catalog: &Catalog<'_>, target: Target, destination: usize) -> Result<Biq> {
	let data = catalog.data;
	let objects = target.objects(data);
	let mut draft = data.clone();
	let mut changed = Vec::new();
	let (x, y) = Grid::from(data).coords(destination);
	for o in objects {
		if o.tile(data) == destination {
			continue;
		}
		let row = data.row(o.tag, o.id);
		if o.tag == b"CITY" {
			layout::put_short(draft.edit(b"TILE", o.tile(data)), 16, -1);
		}
		check_location(
			&Catalog {
				data: &draft,
				defaults: catalog.defaults,
			},
			destination,
			o.tag,
			row,
		)?;
		layout::move_to(o.tag, draft.edit(o.tag, o.id), x, y);
		if matches!(o.tag, b"CITY" | b"CLNY") {
			put(draft.edit(b"TILE", destination), 25, 0);
		}
		changed.push(o.tag);
	}
	for ship in target.docked(catalog) {
		layout::move_to(b"UNIT", draft.edit(b"UNIT", ship.id), x, y);
	}
	finish(data, &mut draft, &changed)?;
	Ok(draft)
}

pub fn reassign(catalog: &Catalog<'_>, target: Target, owner: Owner) -> Result<Biq> {
	let data = catalog.data;
	let mut draft = data.clone();
	let mut city = false;
	for o in target.objects(data) {
		ensure_owner(catalog, o.tag, owner)?;
		if o.tag == b"CITY" {
			city = true;
			if data.city(CityId(o.id)).capital && o.owner(data) != owner {
				ensure!(
					!(0..data.city_count()).any(|id| {
						let c = data.city(CityId(id));
						c.owner == owner && c.capital
					}),
					"This owner already has a capital. Use City properties to move it or keep both sites."
				);
			}
		}
		layout::set_owner(o.tag, draft.edit(o.tag, o.id), owner);
	}
	if city {
		layout::refresh_territory(data, &mut draft);
	}
	Ok(draft)
}
