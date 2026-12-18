use crate::{
	biq::{Biq, Tag, number, put},
	catalog::{after, encode, names, race_head, record_name},
	links::{Reindex, Unmatched, check_graph},
	roster,
	scenario::validate_players,
};
use anyhow::{Result, ensure};
use civ3_game::biq::world_size::WorldSize;
use std::rc::Rc;

pub fn can_add(tag: Tag) -> bool {
	matches!(
		tag,
		b"CTZN"
			| b"RACE"
			| b"TECH"
			| b"CULT"
			| b"DIFF"
			| b"GOVT"
			| b"BLDG"
			| b"GOOD"
			| b"PRTO"
			| b"WSIZ"
	)
}

pub fn can_delete(tag: Tag, id: usize) -> bool {
	can_add(tag)
		&& tag != b"DIFF"
		&& !(tag == b"RACE" && id == 0)
		&& !(tag == b"WSIZ" && id < WorldSize::LEGACY_COUNT as usize)
}

pub fn create(
	root: &std::path::Path,
	data: &mut Biq,
	tag: Tag,
	name: &str,
	expand: bool,
) -> Result<usize> {
	use civ3_game::{
		biq::{
			building::Building, citizen::CitizenType, civilization::GameRace,
			government::GovernmentType, resource::Resource, tech::Tech, unit_type::UnitPrototype,
		},
		scenario::Scenario,
	};
	let mut row = crate::world::new_record(root, |file| {
		match tag {
			b"BLDG" => {
				let mut building = Building::new();
				building.format = Building::CURRENT_FORMAT;
				building.write(file);
			}
			b"CTZN" => CitizenType::new().write(file),
			b"CULT" => {
				let mut s = Scenario::default();
				s.resize_cultures(1);
				s.cultures.unwrap()[0].write(file);
			}
			b"WSIZ" => WorldSize::new().write(file),
			b"DIFF" => {
				let mut s = Scenario::default();
				s.resize_difficulties(1);
				s.difficulties.unwrap()[0].write(file);
			}
			b"GOOD" => Resource::new().write(file),
			b"GOVT" => GovernmentType::new().write(file),
			b"PRTO" => {
				let mut unit = UnitPrototype::new();
				// The seven standard orders have matching group commands.
				unit.actions[UnitPrototype::ORDERS as usize] = 0x7f;
				unit.actions[UnitPrototype::ACTIONS_MIX as usize] = 0x18001;
				unit.write(file);
			}
			b"RACE" => {
				let mut race = GameRace::new();
				race.format = GameRace::CURRENT_FORMAT;
				race.write(file);
			}
			b"TECH" => {
				let mut advance = Tech::new();
				advance.format = Tech::CURRENT_FORMAT;
				advance.write(file);
			}
			_ => anyhow::bail!("This list has a fixed number of entries."),
		}
		Ok(())
	})?;
	if tag == b"RACE" {
		// Give automatic naming a first city until the author supplies a list.
		let capital = name.trim();
		let city = if capital.chars().count() < 24 {
			capital
		} else {
			"Capital"
		};
		put(&mut row, 0, 1);
		row.splice(4..4, encode(city, 24)?);
	}
	append(data, tag, None, row, name, expand)
}

pub fn duplicate(
	data: &mut Biq,
	tag: Tag,
	template: usize,
	name: &str,
	expand: bool,
) -> Result<usize> {
	let row = data.row(tag, template).to_vec();
	append(data, tag, Some(template), row, name, expand)
}

fn append(
	data: &mut Biq,
	tag: Tag,
	template: Option<usize>,
	mut row: Vec<u8>,
	name: &str,
	expand: bool,
) -> Result<usize> {
	ensure!(can_add(tag), "This list has a fixed number of entries.");
	ensure!(
		tag != b"BLDG" || data.rows(tag).len() < 256,
		"Cities can hold at most 256 types of improvements and wonders."
	);
	let name = name.trim();
	ensure!(!name.is_empty(), "Enter a name.");
	ensure!(
		!data
			.rows(tag)
			.iter()
			.enumerate()
			.any(|(i, r)| record_name(tag, i, r).eq_ignore_ascii_case(name)),
		"This name is already in use."
	);
	let (at, len) = names(tag, &row);
	row[at..at + len].copy_from_slice(&encode(name, len)?);
	let mut id = data.rows(tag).len();
	match tag {
		b"RACE" => {
			let h = race_head(&row);
			for p in [h + 88, h + 168] {
				row[p..p + 40].copy_from_slice(&encode(name, 40)?);
			}
			return roster::add_civilization(data, template, row, expand);
		}
		b"PRTO" => {
			let high = template.map_or(0, |source| {
				(roster::availability(data, source) >> 32) as i32
			});
			let roles = template.map_or(0, |source| strategies(data, source));
			id = data
				.rows(tag)
				.iter()
				.rposition(|r| number(r, 156) < 0)
				.map_or(0, |i| i + 1);
			let rows = data.rows(tag).len();
			data.rows_mut(tag).insert(id, row.into());
			roster::insert_unit(data, id, high);
			if id < rows {
				let ids = (0..rows)
					.map(|i| (i + usize::from(i >= id)) as i32)
					.collect();
				Reindex {
					target: tag,
					ids,
					count: rows + 1,
					unmatched: Unmatched::Reject,
				}
				.apply(data, |_| true)?;
			}
			set_strategies(data, id, roles)?;
			return Ok(id);
		}
		b"GOOD" | b"GOVT" => {
			if tag == b"GOVT" {
				put(&mut row, 0, 0);
				put(&mut row, 4, 0);
			}
			data.rows_mut(tag).push(row.into());
			let ids = (0..id as i32).collect();
			Reindex {
				target: tag,
				ids,
				count: id + 1,
				unmatched: Unmatched::Reject,
			}
			.apply(data, |_| true)?;
			if tag == b"GOOD"
				&& let Some(template) = template
			{
				for terrain in data.rows_mut(b"TERR") {
					if terrain[4 + template / 8] & (1 << (template % 8)) != 0 {
						Rc::make_mut(terrain)[4 + id / 8] |= 1 << (id % 8);
					}
				}
			}
			return Ok(id);
		}
		b"CTZN" => put(&mut row, 0, 0),
		b"BLDG" => {
			let flags = number(&row, 232);
			put(&mut row, 232, flags & !1);
		}
		_ => {}
	}
	data.rows_mut(tag).push(row.into());
	if tag == b"WSIZ" {
		crate::scenario::update_format(data);
	}
	Ok(id)
}

fn filter(data: &mut Biq, tag: Tag, keep: &[bool], replacement: Option<usize>) -> Result<()> {
	let count = keep.iter().filter(|&&b| b).count();
	let mut next = 0;
	let mut ids: Vec<_> = keep
		.iter()
		.map(|&ok| {
			if ok {
				next += 1;
				next - 1
			} else {
				-1
			}
		})
		.collect();
	let to = replacement.map_or(-1, |i| ids[i]);
	if tag == b"PRTO" {
		roster::retain_units(data, keep);
	}
	for (i, &ok) in keep.iter().enumerate() {
		if !ok {
			ids[i] = to;
		}
	}
	let previous = data.clone();
	let mut i = 0;
	data.rows_mut(tag).retain(|_| {
		i += 1;
		keep[i - 1]
	});
	let map = Reindex {
		target: tag,
		ids,
		count,
		unmatched: Unmatched::Clear,
	};
	if tag == b"GOVT" {
		// A replacement may take over references, but it keeps its own
		// column of propaganda and resistance modifiers.
		let mut columns = map.ids.clone();
		for (i, &ok) in keep.iter().enumerate() {
			if !ok {
				columns[i] = -1;
			}
		}
		Reindex {
			target: tag,
			ids: columns,
			count,
			unmatched: Unmatched::Clear,
		}
		.apply(data, |source| source == b"GOVT")?;
		map.apply(data, |source| source != b"GOVT")?;
	} else {
		map.apply(data, |_| true)?;
	}
	if tag == b"BLDG" {
		let palace = data.rows(tag).iter().position(|r| number(r, 232) & 1 != 0);
		for id in 0..data.city_count() {
			let key = crate::biq::CityId(id);
			let city = data.city(key);
			if let Some(palace) = palace {
				ensure!(
					city.capital || !city.buildings.contains(&(palace as i32)),
					"A replacement would give a palace to a non-capital. Choose another building."
				);
			}
		}
		refresh_walls(&previous, data);
	}
	Ok(())
}

fn check_capitals(data: &Biq, old: usize, new: usize) -> Result<()> {
	let capital = |id: usize| {
		let owner = crate::biq::Owner {
			kind: 2,
			id: id as i32,
		};
		data.rows(b"CITY").iter().enumerate().find_map(|(i, row)| {
			if row[1] == 0 || crate::layout::owner(b"CITY", row) != owner {
				return None;
			}
			Some(crate::city::describe(data, crate::biq::CityId(i)))
		})
	};
	if let (Some(a), Some(b)) = (capital(old), capital(new)) {
		anyhow::bail!(
			"Both {a} and {b} would be capitals. Remove one palace in City properties or choose another civilization."
		);
	}
	Ok(())
}

pub fn delete(data: &mut Biq, tag: Tag, id: usize, replacement: Option<usize>) -> Result<()> {
	ensure!(can_delete(tag, id), "This entry is required by the game.");
	let rows = data.rows(tag).len();
	ensure!(
		rows > if tag == b"RACE" { 2 } else { 1 },
		"Keep at least one entry."
	);
	ensure!(
		replacement.is_none_or(|i| i < rows && i != id && (tag != b"RACE" || i > 0)),
		"Choose a different entry."
	);
	if let Some(next) = replacement {
		let filter = crate::links::category::Replacement::for_record(data, tag, id);
		ensure!(filter.allows(data.row(tag, next)), "{}", filter.hint());
		if tag == b"TECH" {
			crate::links::check_advance_replacement(data, id, next)?;
		} else if tag == b"RACE" {
			check_capitals(data, id, next)?;
		}
	}
	let row = data.row(tag, id);
	if tag == b"GOVT" {
		ensure!(
			number(row, 0) == 0 && number(row, 4) == 0,
			"Choose a different default or transition government first."
		);
	}
	if tag == b"CTZN" {
		ensure!(
			number(row, 0) == 0,
			"Choose a different default citizen first."
		);
	}
	if tag == b"BLDG" {
		ensure!(
			number(row, 232) & 1 == 0,
			"Choose a different center of empire first."
		);
	}
	let keep: Vec<_> = data
		.rows(tag)
		.iter()
		.enumerate()
		.map(|(i, r)| i != id && (tag != b"PRTO" || number(r, 156) != id as i32))
		.collect();
	if tag == b"PRTO" {
		ensure!(
			data.rows(tag)
				.iter()
				.zip(&keep)
				.any(|(r, &k)| k && number(r, 156) < 0),
			"Keep at least one unit."
		);
	}
	filter(data, tag, &keep, replacement)?;
	if tag == b"WSIZ" {
		crate::scenario::update_format(data);
	}
	if tag == b"RACE" {
		for (i, r) in data.rows_mut(tag).iter_mut().enumerate().skip(id) {
			roster::move_civilization(Rc::make_mut(r).as_mut_slice(), i + 1, i);
		}
		validate_players(data)?;
	}
	if tag == b"PRTO"
		&& let Some(i) = replacement
	{
		// A deleted unit's extra strategy records may precede the
		// replacement when the scenario gained units after those records.
		let position = keep[..i].iter().filter(|&&retained| retained).count();
		update_placed_strategies(data, position);
	}
	check_graph(data, tag)
}

pub fn variants(data: &Biq, id: usize) -> Vec<usize> {
	data.rows(b"PRTO")
		.iter()
		.enumerate()
		.filter(|(_, r)| number(r, 156) == id as i32)
		.map(|p| p.0)
		.collect()
}
pub fn strategies(data: &Biq, id: usize) -> u32 {
	std::iter::once(id)
		.chain(variants(data, id))
		.fold(0, |v, i| v | number(data.row(b"PRTO", i), 136) as u32)
}

fn update_placed_strategies(data: &mut Biq, id: usize) {
	if !data.has(b"UNIT") {
		return;
	}
	let choices = strategies(data, id);
	let default = if choices == 0 {
		-1
	} else {
		choices.trailing_zeros() as i32
	};
	for r in data.rows_mut(b"UNIT") {
		let role = number(r, 48);
		if number(r, 44) == id as i32 && role >= 0 && choices & (1 << role) == 0 {
			put(Rc::make_mut(r).as_mut_slice(), 48, default);
		}
	}
}

// Conquests stores one prototype per AI strategy. The primary record is
// the only one in the editor's unit list. Keep existing copies in place so
// their other references, extra bytes, and expanded availability survive.
pub fn set_strategies(data: &mut Biq, id: usize, roles: u32) -> Result<()> {
	let old = variants(data, id);
	let mut choices: Vec<_> = (0..32)
		.filter(|i| roles & (1 << i) != 0)
		.map(|i| 1i32 << i)
		.collect();
	if choices.is_empty() {
		choices.push(0);
	}
	let count = choices.len();
	let base = number(data.row(b"PRTO", id), 136);
	if let Some(i) = choices.iter().position(|&s| s == base) {
		choices.swap(0, i);
	}
	put(data.edit(b"PRTO", id), 136, choices.remove(0));
	for &i in &old {
		if choices.is_empty() {
			break;
		}
		let current = number(data.row(b"PRTO", i), 136);
		let at = choices.iter().position(|&s| s == current).unwrap_or(0);
		put(data.edit(b"PRTO", i), 136, choices.remove(at));
	}
	if old.len() + 1 > count {
		let mut keep = vec![true; data.rows(b"PRTO").len()];
		for &i in old.iter().skip(count - 1) {
			keep[i] = false;
		}
		filter(data, b"PRTO", &keep, Some(id))?;
	}
	let high = (roster::availability(data, id) >> 32) as i32;
	for role in choices {
		let mut row = data.row(b"PRTO", id).to_vec();
		put(&mut row, 136, role);
		put(&mut row, 156, id as i32);
		let at = data.rows(b"PRTO").len();
		data.rows_mut(b"PRTO").push(row.into());
		roster::insert_unit(data, at, high);
	}
	update_placed_strategies(data, id);
	Ok(())
}

pub fn validate_record(data: &Biq, tag: Tag, id: usize) -> Result<()> {
	let row = data.row(tag, id);
	if tag != b"RULE" {
		let (at, len) = names(tag, row);
		ensure!(
			!crate::catalog::string(row, at, len).trim().is_empty(),
			"Enter a name."
		);
	}
	match tag {
		b"RULE" => {
			let t = after(row, 96, 4);
			let u = after(row, t + 160, 64);
			ensure!(
				number(row, t + 144) < number(row, t + 148),
				"The maximum town size must be smaller than the maximum city size."
			);
			ensure!(
				number(row, u + 20) <= number(row, u + 16),
				"Minimum research time cannot exceed the maximum."
			);
		}
		b"RACE" => {
			let t = race_head(row) + 2288;
			ensure!(
				number(row, t + 60) & number(row, t + 64) == 0,
				"A governor cannot both favor and avoid the same item. Check Build often and Never build."
			);
		}
		b"WSIZ" => ensure!(
			number(row, 76) % 2 == 0 && number(row, 64) % 2 == 0,
			"Map dimensions must both be even."
		),
		b"BLDG" => {
			ensure!(
				number(row, 232) & (1 << 30) == 0 || number(row, 260) >= 0,
				"Choose a unit to produce."
			);
		}
		b"PRTO" => {
			let a = after(row, 218, 4);
			ensure!(
				number(row, 168) & (1 << 18) == 0 || number(row, a) >= 0,
				"Choose which unit results from enslavement."
			);
		}
		_ => {}
	}
	Ok(())
}

// Conquests draws a town as walled if any of its improvements or
// wonders defends against bombardment, regardless of its name or icon.
pub fn walled(data: &Biq, city: &crate::biq::CityProperties) -> bool {
	city.buildings.iter().any(|&id| {
		data.rows(b"BLDG")
			.get(id as usize)
			.is_some_and(|row| number(row, 152) > 0)
	})
}

fn refresh_walls(before: &Biq, data: &mut Biq) {
	for id in 0..data.city_count() {
		let key = crate::biq::CityId(id);
		let had = walled(before, &before.city(key));
		let has = walled(data, &data.city(key));
		if had != has {
			data.edit(b"CITY", id)[0] = u8::from(has);
		}
	}
}

fn sizes(data: &Biq) -> [i32; 3] {
	let row = data.row(b"RULE", 0);
	let t = after(row, 96, 4);
	[
		number(row, t + 144),
		number(row, t + 148),
		number(row, after(row, t + 160, 64) + 4),
	]
}

pub fn refresh_cities(old: &Biq, data: &mut Biq, tag: Tag) {
	if data.city_count() == 0 {
		return;
	}
	if tag == b"BLDG" {
		refresh_walls(old, data);
		return;
	}
	let before = sizes(old);
	let [town, city_size, factor] = sizes(data);
	if before == [town, city_size, factor] {
		return;
	}
	let previous = data.clone();
	for i in 0..data.city_count() {
		let id = crate::biq::CityId(i);
		let mut city = data.city(id);
		if before[..2] != [town, city_size] {
			city.city_level = i32::from(city.size > town) + i32::from(city.size > city_size);
		}
		if before[2] != factor {
			city.border_level = crate::world::border_level(city.culture, factor);
		}
		let row = city.encode(data.record(id));
		if row != data.record(id) {
			*data.edit(b"CITY", i) = row;
		}
	}
	crate::layout::refresh_territory(&previous, data);
}

pub fn refresh_palaces(before: &Biq, draft: &mut Biq) -> Result<()> {
	let palace = |data: &Biq| {
		data.rows(b"BLDG")
			.iter()
			.position(|r| number(r, 232) & 1 != 0)
			.map(|id| id as i32)
	};
	let old = palace(before);
	let Some(id) = palace(draft) else {
		return Ok(());
	};
	for i in 0..draft.city_count() {
		let key = crate::biq::CityId(i);
		let mut city = draft.city(key);
		let has = city.buildings.contains(&id);
		let had = old.is_some_and(|p| before.city(key).buildings.contains(&p));
		if had == has {
			continue;
		}
		let (x, y) = crate::layout::position(b"CITY", draft.record(key));
		ensure!(
			city.capital || !has,
			"The city at ({x}, {y}) would gain a palace outside the capital. Remove that building first, or import cities and buildings together."
		);
		if city.capital && !has {
			city.set_building(id, true);
			*draft.edit(b"CITY", i) = city.encode(draft.record(key));
		}
	}
	Ok(())
}

pub fn set_palace(data: &mut Biq, id: usize) -> Result<()> {
	for i in 0..data.city_count() {
		let key = crate::biq::CityId(i);
		let mut city = data.city(key);
		ensure!(
			city.capital || !city.buildings.contains(&(id as i32)),
			"A city outside the capital already has this building. Remove it there first."
		);
		if city.capital {
			city.set_building(id as i32, true);
			*data.edit(b"CITY", i) = city.encode(data.record(key));
		}
	}
	for (i, r) in data.rows_mut(b"BLDG").iter_mut().enumerate() {
		let old = number(r, 232);
		if old & 1 != 0 || i == id {
			put(
				Rc::make_mut(r).as_mut_slice(),
				232,
				(old & !1) | i32::from(i == id),
			);
		}
	}
	Ok(())
}
