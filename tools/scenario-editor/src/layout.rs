//! Coordinates in scenario files use the staggered grid. Packed TILE rows
//! contain either the even or the odd columns, depending on the row.
use crate::{
	biq::{Biq, Owner, Tag, number, put},
	catalog::after,
};
use anyhow::{Context, Result, ensure};
use std::rc::Rc;

pub const WORLD: [Tag; 4] = [b"WCHR", b"WMAP", b"TILE", b"CONT"];
pub const OBJECTS: [Tag; 4] = [b"CITY", b"CLNY", b"SLOC", b"UNIT"];
pub const WORKS: usize = 29;
pub const SATELLITES: u32 = 0xe0000000;
pub fn short(r: &[u8], at: usize) -> i16 {
	i16::from_le_bytes(r[at..at + 2].try_into().unwrap())
}
pub fn put_short(r: &mut [u8], at: usize, value: i16) {
	r[at..at + 2].copy_from_slice(&value.to_le_bytes());
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Grid {
	pub width: i32,
	pub height: i32,
	pub wrap: i32,
}
impl Grid {
	pub fn from(data: &Biq) -> Self {
		let map = data.row(b"WMAP", 0);
		let t = after(map, 0, 4);
		Self {
			width: number(map, t + 24),
			height: number(map, t + 4),
			wrap: number(map, t + 160),
		}
	}
	// Both columns of a pair address the same tile in the game's lookup.
	// Some starting locations in shipped scenarios use the other column.
	pub fn index(self, x: i32, y: i32) -> Option<usize> {
		((0..self.width).contains(&x) && (0..self.height).contains(&y))
			.then(|| ((y * self.width + x) / 2) as usize)
	}
}

pub fn position_at(tag: Tag, row: &[u8]) -> usize {
	match tag {
		b"CITY" => after(row, 30, 4) + 12,
		b"UNIT" => 52,
		b"CLNY" | b"SLOC" => 8,
		_ => unreachable!(),
	}
}
pub fn position(tag: Tag, row: &[u8]) -> (i32, i32) {
	let p = position_at(tag, row);
	(number(row, p), number(row, p + 4))
}
fn owner_at(tag: Tag, row: &[u8]) -> (usize, usize) {
	match tag {
		b"CITY" => (26, after(row, 30, 4) + 4),
		b"UNIT" => (32, 40),
		b"CLNY" | b"SLOC" => (0, 4),
		_ => unreachable!(),
	}
}
pub fn owner(tag: Tag, row: &[u8]) -> Owner {
	let (a, b) = owner_at(tag, row);
	Owner {
		kind: number(row, a),
		id: number(row, b),
	}
}

pub fn drop_map(data: &mut Biq) {
	for tag in WORLD.into_iter().chain(OBJECTS) {
		data.remove_section(tag);
	}
	crate::scenario::update_format(data);
}
pub fn validate_slot_count(data: &Biq, slots: usize) -> Result<()> {
	for tag in OBJECTS {
		for rows in data.rows(tag) {
			let holder = owner(tag, rows);
			if holder.kind == 3 && holder.id as usize >= slots {
				let (x, y) = position(tag, rows);
				anyhow::bail!(
					"Reassign the object at ({x}, {y}) owned by Player {} first, or keep that player slot.",
					holder.id + 1
				);
			}
		}
	}
	// The owner brush can mark territory even when that player has no city.
	for (i, tile) in data.rows(b"TILE").iter().enumerate() {
		let player = tile[1] as usize;
		if (1..=31).contains(&player) && player > slots {
			let (x, y) = Grid::from(data).coords(i);
			anyhow::bail!(
				"Player {player} owns territory at ({x}, {y}). Repaint the tile ownership first, or keep that player slot."
			);
		}
	}
	Ok(())
}

pub fn validate_objects(data: &Biq) -> Result<()> {
	let world = data.has(b"WMAP").then(|| Grid::from(data));
	let slots = if data.has(b"LEAD") {
		data.rows(b"LEAD").len()
	} else if let Some(map) = data.rows(b"WMAP").first() {
		number(map, after(map, 0, 4) + 12) as usize
	} else {
		0
	};
	validate_slot_count(data, slots)?;
	for tag in OBJECTS {
		for rows in data.rows(tag) {
			let (x, y) = position(tag, rows);
			let owner = owner(tag, rows);
			let grid = world.context(
				"Include the world map to import objects into a scenario without a map.",
			)?;
			ensure!(
				grid.index(x, y).is_some(),
				"An object at ({x}, {y}) is outside this map. Include its world map and objects together."
			);
			ensure!(
				owner.kind != 2 || (owner.id as usize) < data.rows(b"RACE").len(),
				"An object at ({x}, {y}) needs another civilization. Include the civilization rules."
			);
		}
	}
	Ok(())
}

pub fn refresh_indices(data: &mut Biq) -> Result<()> {
	if !data.has(b"WMAP") {
		return Ok(());
	}
	let grid = Grid::from(data);
	let mut placed = vec![(-1i16, -1i16, 0u32); data.rows(b"TILE").len()];
	for tag in [b"CITY", b"CLNY"] {
		for (rows, r) in data.rows(tag).iter().enumerate() {
			let (x, y) = position(tag, r);
			let at = grid
				.index(x, y)
				.context("A city or improvement falls outside the map.")?;
			let item = &mut placed[at];
			ensure!(
				item.0 == -1 && item.1 == -1,
				"A city and another object overlap at ({x}, {y})."
			);
			let id = i16::try_from(rows).context("Too many objects on the map.")?;
			if tag == b"CITY" {
				item.0 = id;
			} else {
				item.1 = id;
				item.2 = match number(r, 16) {
					1 => 1 << 29,
					2 => 1 << 30,
					3 => 1 << 31,
					_ => 0,
				};
			}
		}
	}
	for (r, (city, structure, flags)) in data.rows_mut(b"TILE").iter_mut().zip(placed) {
		let old = number(r, WORKS) as u32;
		let new = (old & !SATELLITES) | flags;
		if short(r, 16) != city || short(r, 18) != structure || old != new {
			let r = Rc::make_mut(r);
			put_short(r, 16, city);
			put_short(r, 18, structure);
			put(r, WORKS, new as i32);
		}
	}
	Ok(())
}

pub const FEATURES: usize = 37;

impl Grid {
	pub fn coords(self, i: usize) -> (i32, i32) {
		let y = 2 * i as i32 / self.width;
		(2 * i as i32 % self.width + y % 2, y)
	}
	pub fn validate_size(self) -> Result<()> {
		for (name, n) in [("Width", self.width), ("Height", self.height)] {
			ensure!(
				(16..=362).contains(&n) && n % 2 == 0,
				"{name} must be an even number from 16 to 362."
			);
		}
		Ok(())
	}
}

pub fn count_resources(data: &mut Biq, n: usize) -> Result<()> {
	let mut counts = vec![0; n];
	for r in data.rows(b"TILE") {
		let id = number(r, 2);
		if id >= 0 {
			*counts
				.get_mut(id as usize)
				.context("A resource on the map is missing from the rules.")? += 1;
		}
	}
	crate::catalog::set_array(data.edit(b"WMAP", 0), 0, &counts);
	Ok(())
}

pub fn mark_starts(data: &mut Biq) {
	use civ3_game::map::Tile;
	let grid = Grid::from(data);
	let mut marks = vec![false; data.rows(b"TILE").len()];
	for r in data.rows(b"SLOC") {
		let (x, y) = position(b"SLOC", r);
		if let Some(i) = grid.index(x, y) {
			marks[i] = true;
		}
	}
	for (r, marked) in data.rows_mut(b"TILE").iter_mut().zip(marks) {
		let value = number(r, FEATURES) as u32;
		if (value & Tile::START_LOCATION != 0) != marked {
			put(
				Rc::make_mut(r).as_mut_slice(),
				FEATURES,
				(value ^ Tile::START_LOCATION) as i32,
			);
		}
	}
}

/// Keep the generated slot order when it is still meaningful. Hand-placed
/// starts can have explicit owners and needn't be in slot order.
pub fn sync_starts(data: &mut Biq) {
	mark_starts(data);
	let grid = Grid::from(data);
	let mut remaining = std::collections::BTreeSet::new();
	for row in data.rows(b"SLOC") {
		let (x, y) = position(b"SLOC", row);
		if let Some(i) = grid.index(x, y) {
			remaining.insert(i as i32);
		}
	}
	let map = data.edit(b"WMAP", 0);
	let t = after(map, 0, 4) + 28;
	put(map, t, -1);
	let mut free = Vec::new();
	for i in 1..32 {
		let p = t + i * 4;
		if !remaining.remove(&number(map, p)) {
			free.push(p);
		}
	}
	let mut next = remaining.into_iter();
	for p in free {
		put(map, p, next.next().unwrap_or(-1));
	}
}

pub fn move_to(tag: Tag, row: &mut [u8], x: i32, y: i32) {
	let at = position_at(tag, row);
	put(row, at, x);
	put(row, at + 4, y);
}

impl Grid {
	pub fn wrapped(self, mut x: i32, mut y: i32) -> Option<usize> {
		if self.wrap & 1 != 0 {
			x = x.rem_euclid(self.width);
		}
		if self.wrap & 2 != 0 {
			y = y.rem_euclid(self.height);
		}
		self.index(x, y)
	}
}

pub fn set_owner(tag: Tag, row: &mut [u8], owner: Owner) {
	let (a, b) = owner_at(tag, row);
	put(row, a, owner.kind);
	put(row, b, owner.id);
}

pub fn tile_of(data: &Biq, tag: Tag, row: &[u8]) -> Option<usize> {
	let (x, y) = position(tag, row);
	Grid::from(data).index(x, y)
}

pub fn at(data: &Biq, tag: Tag, tile: usize) -> impl Iterator<Item = usize> + '_ {
	let grid = Grid::from(data);
	data.rows(tag)
		.iter()
		.enumerate()
		.filter_map(move |(id, r)| {
			let (x, y) = position(tag, r);
			(grid.index(x, y) == Some(tile)).then_some(id)
		})
}

/// The editor's territory byte uses separate ranges for player slots and
/// civilizations. The game makes its own claims again after assigning seats.
pub fn territory(owner: Owner) -> u8 {
	match owner.kind {
		2 => (owner.id + 33) as u8,
		3 => (owner.id + 1) as u8,
		_ => 0,
	}
}

fn claims(data: &Biq) -> Vec<u8> {
	use civ3_game::map::{Tile, map::neighbor_offset};
	const RADII: [i32; 7] = [0, 4, 10, 20, 36, 52, 82];
	let grid = Grid::from(data);
	let mut claims = vec![None; data.rows(b"TILE").len()];
	for (id, row) in data.rows(b"CITY").iter().enumerate() {
		let c = data.city(crate::biq::CityId(id));
		let owner = territory(c.owner);
		let (x, y) = position(b"CITY", row);
		let reach = RADII[c.border_level.clamp(1, 6) as usize];
		for n in 0..169 {
			let (dx, dy) = neighbor_offset(n);
			let d = dx * dx + dy * dy;
			if d > reach {
				continue;
			}
			// The editor looks out from each disputed tile. The last city
			// it encounters wins an equal claim, regardless of record order.
			let Some(i) = grid.wrapped(x - dx, y - dy) else {
				continue;
			};
			if n >= 21 && data.row(b"TILE", i)[34] >> 4 == Tile::OCEAN as u8 {
				continue;
			}
			let ring = RADII.iter().position(|&max| d <= max).unwrap();
			let rank = (ring, std::cmp::Reverse(c.culture), std::cmp::Reverse(n));
			if claims[i].is_none_or(|(best, _)| rank < best) {
				claims[i] = Some((rank, owner));
			}
		}
	}
	claims
		.into_iter()
		.map(|c| c.map_or(0, |(_, owner)| owner))
		.collect()
}

/// Preserve hand-authored bytes outside the cities whose claims changed.
pub fn refresh_territory(before: &Biq, after: &mut Biq) {
	if !after.has(b"WMAP") {
		return;
	}
	let current = claims(after);
	let previous = if before.has(b"WMAP") && Grid::from(before) == Grid::from(after) {
		Some(claims(before))
	} else {
		None
	};
	for (i, (tile, owner)) in after.rows_mut(b"TILE").iter_mut().zip(current).enumerate() {
		if tile[1] != owner && previous.as_ref().is_none_or(|p| p[i] != owner) {
			Rc::make_mut(tile)[1] = owner;
		}
	}
}
