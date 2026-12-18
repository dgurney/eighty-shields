//! Index changes apply to the references as a group. The same translation
//! is used when a category is replaced by an import, or an entry is removed.
pub mod category;
use crate::{
	biq::{Biq, Tag, number, put},
	catalog::{after, array, leader_tail, race_head, set_array},
	roster::{availability, set_availability},
	scenario::{playables, rules_tail, set_playables, set_start_units, start_units},
};
use anyhow::{Result, bail, ensure};
use std::{cell::Cell, collections::BTreeSet, rc::Rc};

pub fn removed_parts(data: &Biq, n: i32) -> impl Iterator<Item = (usize, i32)> + '_ {
	data.rows(b"BLDG")
		.iter()
		.enumerate()
		.filter_map(move |(i, r)| {
			let part = number(r, 212);
			(part >= n).then_some((i, part))
		})
}

pub fn resize_parts(data: &mut Biq, n: i32) {
	let rule = data.edit(b"RULE", 0);
	let mut parts = array(rule, 96);
	let old = parts.len();
	parts.resize(n as usize, 0);
	set_array(rule, 96, &parts);
	if n < old as i32 {
		let buildings: Vec<_> = removed_parts(data, n).collect();
		for (i, _) in buildings {
			put(data.edit(b"BLDG", i), 212, -1);
		}
	}
}

pub enum Unmatched<'a> {
	Clear,
	Reject,
	Import(&'a Biq),
	Trace(&'a Cell<bool>),
}

pub struct Reindex<'a> {
	pub target: Tag,
	pub ids: Vec<i32>,
	pub count: usize,
	pub unmatched: Unmatched<'a>,
}

impl Reindex<'_> {
	fn lookup(&self, old: i32) -> Result<i32> {
		if old < 0 {
			return Ok(old);
		}
		let new = self.ids.get(old as usize).copied().unwrap_or(-1);
		if new < 0 {
			match self.unmatched {
				Unmatched::Trace(found) => {
					if (old as usize) < self.ids.len() {
						found.set(true);
					}
					return Ok(old);
				}
				Unmatched::Clear => {}
				Unmatched::Reject => {
					bail!("A reference points outside the list. Choose another entry first.")
				}
				Unmatched::Import(from) => {
					let id = old as usize;
					let name = from
						.rows(self.target)
						.get(id)
						.map(|row| crate::catalog::record_name(self.target, id, row))
						.unwrap_or_else(|| format!("Entry {}", id + 1));
					bail!(
						"“{name}” has no unique match. Include the related categories, or match by position if the lists have the same order."
					);
				}
			}
		}
		Ok(new)
	}
	fn word(&self, r: &mut Rc<Vec<u8>>, at: usize, required: bool) -> Result<()> {
		let old = number(r, at);
		let new = self.lookup(old)?;
		if new != old {
			ensure!(
				!required || new >= 0,
				"Select a replacement for this entry. A placed object or a required rule uses it."
			);
			put(Rc::make_mut(r).as_mut_slice(), at, new);
		}
		Ok(())
	}
	fn list(&self, r: &mut Rc<Vec<u8>>, at: usize) -> Result<()> {
		let old = array(r, at);
		let mut next = Vec::new();
		// Different entries can merge on replacement. Preserve repeated
		// uses of the same original entry when another index changes.
		let mut sources = std::collections::BTreeMap::new();
		for &v in &old {
			let new = self.lookup(v)?;
			if v < 0 || new >= 0 && *sources.entry(new).or_insert(v) == v {
				next.push(new);
			}
		}
		if old != next {
			set_array(Rc::make_mut(r), at, &next);
		}
		Ok(())
	}
	fn set(&self, bits: u64) -> Result<u64> {
		let used = |n: usize| u64::MAX.checked_shl(n as u32).unwrap_or(0);
		let mut value = bits & used(self.ids.len().max(self.count));
		for old in 0..self.ids.len() {
			if bits & 1 << old != 0 {
				let new = self.lookup(old as i32)?;
				if new >= 0 {
					value |= 1 << new;
				}
			}
		}
		Ok(value)
	}

	fn sources(&self) -> impl Iterator<Item = Tag> {
		[
			b"GAME", b"LEAD", b"UNIT", b"CITY", b"CLNY", b"SLOC", b"RULE", b"BLDG", b"RACE",
			b"CTZN", b"GOOD", b"GOVT", b"PRTO", b"TECH", b"TFRM", b"WMAP", b"WCHR", b"TERR",
			b"TILE",
		]
		.into_iter()
		.filter(|&source| source != b"TILE" || matches!(self.target, b"GOOD" | b"RACE"))
	}

	pub fn apply(&self, data: &mut Biq, include: impl Fn(Tag) -> bool) -> Result<()> {
		if self.target == b"RACE" && include(b"PRTO") {
			for rows in 0..data.rows(b"PRTO").len() {
				let old = availability(data, rows);
				let next = self.set(old)?;
				if old != next {
					set_availability(data, rows, next);
				}
			}
			if data.has(b"XCIV") {
				let edit = data.edit(b"XCIV", 0);
				let old = number(edit, 4) as u32;
				put(edit, 4, (self.set(u64::from(old) << 32)? >> 32) as i32);
			}
		}
		for source in self.sources() {
			if !data.has(source) || !include(source) {
				continue;
			}
			for r in data.rows_mut(source) {
				self.record(source, r)?;
			}
		}
		Ok(())
	}

	fn record(&self, source: Tag, record: &mut Rc<Vec<u8>>) -> Result<()> {
		let mut fields = Vec::new();
		match (source, self.target) {
			(b"GAME", b"RACE") => {
				let old = playables(record);
				let mut next: Vec<(i32, i32)> = Vec::new();
				for &(civ, alliance) in &old {
					let mapped = self.lookup(civ)?;
					if mapped < 0 {
						continue;
					}
					if let Some(pair) = next.iter_mut().find(|p| p.0 == mapped) {
						ensure!(
							alliance == 0 || pair.1 == 0 || alliance == pair.1,
							"The civilizations belong to different locked alliances. Adjust alliances first."
						);
						if pair.1 == 0 {
							pair.1 = alliance;
						}
					} else {
						next.push((mapped, alliance));
					}
				}
				if next != old {
					ensure!(
						!next.is_empty(),
						"Choose another playable civilization first."
					);
					set_playables(Rc::make_mut(record), &next);
				}
			}
			(b"LEAD", b"RACE") => {
				let p = leader_tail(record) + 16;
				let old = number(record, p);
				let new = if old == self.ids.len() as i32 {
					-2
				} else {
					self.lookup(old)?
				};
				if new != old {
					put(
						Rc::make_mut(record).as_mut_slice(),
						p,
						if new < 0 && old >= 0 && new != -2 {
							-3
						} else {
							new
						},
					);
				}
			}
			(b"LEAD", b"GOVT") => fields.push(leader_tail(record) + 12),
			(b"LEAD", b"DIFF") => fields.push(leader_tail(record)),
			(b"LEAD", b"TECH") => self.list(record, after(record, 48, 8) + 4)?,
			(b"LEAD", b"PRTO") => {
				let old = start_units(record);
				let mut next: Vec<(i32, i32)> = Vec::new();
				for &(id, n) in &old {
					let new = self.lookup(id)?;
					if new < 0 && id >= 0 {
						continue;
					}
					next.push((new, n));
				}
				if next != old {
					set_start_units(Rc::make_mut(record), &next);
				}
			}
			(b"UNIT", b"RACE") if number(record, 32) == 2 => self.word(record, 40, true)?,
			(b"CITY", b"RACE") if number(record, 26) == 2 => {
				self.word(record, after(record, 30, 4) + 4, true)?
			}
			(b"CLNY" | b"SLOC", b"RACE") if number(record, 0) == 2 => self.word(record, 4, true)?,
			(b"CITY", b"BLDG") => self.list(record, 30)?,
			(b"UNIT", b"PRTO") => self.word(record, 44, true)?,
			(b"RULE", b"PRTO") => {
				fields.extend(category::default_units(record).map(|(_, at, _)| at));
			}
			(b"RULE", b"DIFF") => self.word(record, rules_tail(record) + 56, true)?,
			(b"RULE", b"GOOD") => fields.push(rules_tail(record) + 76),
			(b"BLDG", b"BLDG") => fields.extend([128, 132, 136, 140]),
			(b"BLDG", b"PRTO") => {
				self.word(record, 260, number(record, 232) & (1 << 30) != 0)?;
			}
			(b"BLDG", b"GOVT") => fields.push(208),
			(b"BLDG", b"TECH") => fields.extend([216, 220]),
			(b"BLDG", b"GOOD") => fields.extend([224, 228]),
			(b"RACE", b"GOVT") => fields.extend([20, 24].map(|p| p + race_head(record) + 2288)),
			(b"RACE", b"PRTO") => fields.push(race_head(record) + 2288 + 72),
			(b"RACE", b"TECH") => {
				fields.extend([36, 40, 44, 48].map(|p| p + race_head(record) + 2288))
			}
			(b"CTZN", b"TECH") => fields.push(100),
			(b"GOOD", b"TECH") => fields.push(72),
			(b"GOVT", b"TECH") => fields.push(after(record, 392, 12) + 20),
			(b"GOVT", b"GOVT") => {
				let end = after(record, 392, 12);
				let mut rows = vec![0; self.count * 12];
				for (i, p) in (396..end).step_by(12).enumerate() {
					let Some(&j) = self.ids.get(i) else {
						continue;
					};
					if j >= 0 {
						let j = j as usize * 12;
						rows[j..j + 12].copy_from_slice(&record[p..p + 12]);
					}
				}
				let row = Rc::make_mut(record);
				put(row, 392, self.count as i32);
				row.splice(396..end, rows);
			}
			(b"PRTO", b"TECH") => fields.push(112),
			(b"PRTO", b"GOOD") => fields.extend([120, 124, 128]),
			(b"PRTO", b"PRTO") => {
				let a = after(record, 218, 4);
				self.list(record, a + 8)?;
				self.word(record, a, number(record, 168) & (1 << 18) != 0)?;
				self.list(record, 218)?;
				self.word(record, 156, true)?;
				fields.push(116);
			}
			(b"PRTO", b"BLDG") => {
				self.list(record, after(record, after(record, 218, 4) + 8, 4) + 4)?
			}
			(b"TECH", b"TECH") => fields.extend([84, 88, 92, 96]),
			(b"TFRM", b"TECH") => fields.push(68),
			(b"TFRM", b"GOOD") => fields.extend([72, 76]),
			(b"TILE", b"GOOD") => fields.push(2),
			(b"TILE", b"RACE") if record[1] >= 34 => {
				let old = (record[1] - 33) as i32;
				let new = self.lookup(old)?;
				if old != new {
					Rc::make_mut(record)[1] = if new < 0 { 0 } else { (new + 33) as u8 };
				}
			}
			(b"WCHR", b"WSIZ") => return self.word(record, 48, true),
			(b"WMAP", b"GOOD") => {
				let mut counts = vec![0; self.count];
				for (i, v) in array(record, 0).into_iter().enumerate() {
					if v != 0 {
						let j = self.lookup(i as i32)?;
						if j >= 0 {
							counts[j as usize] += v;
						}
					}
				}
				set_array(Rc::make_mut(record), 0, &counts);
			}
			(b"TERR", b"GOOD") => {
				let count = number(record, 0) as usize;
				let mut bits = vec![0u8; self.count.div_ceil(8)];
				// Padding survives until a new resource takes its place. A removed
				// permission must never become padding and reappear on a later add.
				let used = count.max(self.count);
				if count.div_ceil(8) == bits.len() && !used.is_multiple_of(8) {
					bits[used / 8] = record[4 + used / 8] & (u8::MAX << (used % 8));
				}
				for i in 0..count {
					if record[4 + i / 8] & (1 << (i % 8)) != 0 {
						let j = self.lookup(i as i32)?;
						if j >= 0 {
							bits[j as usize / 8] |= 1 << (j % 8);
						}
					}
				}
				let row = Rc::make_mut(record);
				row.splice(4..4 + count.div_ceil(8), bits);
				put(row, 0, self.count as i32);
			}
			_ => return Ok(()),
		}
		for p in fields {
			self.word(record, p, false)?;
		}
		Ok(())
	}
}

// Follow the same references as a deletion, leaving their values in place
// so required links and unrelated changes in row lengths don't hide uses.
pub fn references(data: &Biq, target: Tag, id: usize) -> Result<Vec<(Tag, Vec<usize>)>> {
	let count = data.rows(target).len();
	let mut ids: Vec<_> = (0..count as i32).collect();
	ids[id] = -1;
	if target == b"PRTO" {
		for variant in crate::records::variants(data, id) {
			ids[variant] = -1;
		}
	}
	let found = Cell::new(false);
	let map = Reindex {
		target,
		ids,
		count,
		unmatched: Unmatched::Trace(&found),
	};
	let mut groups = Vec::new();
	for source in map.sources() {
		let mut group = BTreeSet::new();
		for (rows, row) in data.rows(source).iter().enumerate() {
			if source == target && map.ids[rows] < 0 {
				continue;
			}
			if source == b"PRTO" && target == b"RACE" {
				map.set(availability(data, rows))?;
			} else if source == b"GOVT" && target == b"GOVT" {
				// Every government has a column for the others' modifiers.
				found.set(true);
			} else {
				map.record(source, &mut row.clone())?;
			}
			if found.take() {
				let base = (source == b"PRTO").then(|| number(row, 156));
				group.insert(base.and_then(|n| usize::try_from(n).ok()).unwrap_or(rows));
			}
		}
		if !group.is_empty() {
			groups.push((source, group.into_iter().collect()));
		}
	}
	Ok(groups)
}

fn dependencies(tag: Tag) -> Option<(&'static [usize], &'static str)> {
	match tag {
		b"TECH" => Some((&[84, 88, 92, 96], "advance prerequisites")),
		b"PRTO" => Some((&[116], "unit upgrades")),
		b"BLDG" => Some((&[140], "required buildings")),
		_ => None,
	}
}

fn era_allows(era: i32, prerequisite: i32) -> bool {
	prerequisite < 0 || era == prerequisite
}

// Follow links backward from the selected record. Anything that already
// depends on it would create a cycle if chosen as its prerequisite.
pub fn allowed_links(data: &Biq, tag: Tag, id: usize) -> Vec<bool> {
	let (keys, _) = dependencies(tag).unwrap();
	let rows = data.rows(tag);
	let mut reverse = vec![Vec::new(); rows.len()];
	let mut allowed = vec![true; rows.len()];
	for (i, r) in rows.iter().enumerate() {
		for &at in keys {
			if let Some(items) = reverse.get_mut(number(r, at) as usize) {
				items.push(i);
			}
		}
		if tag == b"TECH" {
			allowed[i] = era_allows(number(&rows[id], 68), number(r, 68));
		} else if tag == b"PRTO" {
			allowed[i] = number(&rows[id], 152) == number(r, 152);
		}
	}
	let mut stack = vec![id];
	while let Some(i) = stack.pop() {
		allowed[i] = false;
		stack.append(&mut reverse[i]);
	}
	allowed
}

// Advances with no era can be required in any era. Keep those links
// when moving an advance. Report both ends of each incompatible link
// so the editor can obtain confirmation before adopting this draft.
pub fn move_advance(data: &mut Biq, id: usize, era: i32) -> Vec<String> {
	let tag = b"TECH";
	let (keys, _) = dependencies(tag).unwrap();
	put(data.edit(tag, id), 68, era);
	let mut changes = Vec::new();
	for rows in 0..data.rows(tag).len() {
		for &at in keys {
			let row = data.row(tag, rows);
			let p = number(row, at);
			if p < 0 || (rows != id && p as usize != id) {
				continue;
			}
			let parent = data.row(tag, p as usize);
			if !era_allows(number(row, 68), number(parent, 68)) {
				let name = crate::catalog::record_name(tag, rows, row);
				let dependency = crate::catalog::record_name(tag, p as usize, parent);
				changes.push(format!("{name} would no longer require {dependency}."));
				put(data.edit(tag, rows), at, -1);
			}
		}
	}
	changes
}

pub fn check_advance_replacement(data: &Biq, id: usize, replacement: usize) -> Result<()> {
	let tag = b"TECH";
	let (keys, _) = dependencies(tag).unwrap();
	let next = data.row(tag, replacement);
	for (i, rows) in data.rows(tag).iter().enumerate() {
		if keys.iter().any(|&at| number(rows, at) == id as i32)
			&& !era_allows(number(rows, 68), number(next, 68))
		{
			let name = crate::catalog::record_name(tag, i, rows);
			let other = crate::catalog::record_name(tag, replacement, next);
			bail!(
				"{name} cannot require {other}. Choose an advance in the same era or one with no era."
			);
		}
	}
	Ok(())
}

pub fn check_graph(data: &Biq, tag: Tag) -> Result<()> {
	let Some((keys, description)) = dependencies(tag) else {
		return Ok(());
	};
	let rows = data.rows(tag);
	let mut state = vec![0; rows.len()];
	for start in 0..rows.len() {
		let mut stack = vec![(start, false)];
		while let Some((id, visited)) = stack.pop() {
			if visited {
				state[id] = 2;
				continue;
			}
			if state[id] == 2 {
				continue;
			}
			let name = crate::catalog::record_name(tag, id, &rows[id]);
			if state[id] == 1 {
				bail!("The {description} form a loop at {name}. Choose a different dependency.");
			}
			state[id] = 1;
			stack.push((id, true));
			for &at in keys {
				let next = number(&rows[id], at);
				if next >= 0 {
					ensure!(
						(next as usize) < rows.len(),
						"{name} refers to a missing entry. Check {description}."
					);
					stack.push((next as usize, false));
				}
			}
		}
	}
	Ok(())
}
