//! Civilization IDs occupy the two halves of one availability mask. Player
//! slots are a different set of indices, including for expanded scenarios.
use crate::biq::{Biq, number, put};

pub fn availability(data: &Biq, unit: usize) -> u64 {
	let low = number(data.row(b"PRTO", unit), 140) as u32;
	let high = data
		.rows(b"XCIV")
		.first()
		.map_or(0, |r| number(r, 12 + unit * 4) as u32);
	u64::from(low) | (u64::from(high) << 32)
}

pub fn set_availability(data: &mut Biq, unit: usize, mask: u64) {
	put(data.edit(b"PRTO", unit), 140, mask as i32);
	if data.has(b"XCIV") {
		put(data.edit(b"XCIV", 0), 12 + unit * 4, (mask >> 32) as i32);
	}
}

use crate::{
	catalog::{after, array, race_head, set_array},
	scenario::{playables, set_playables, upgrade_timers},
};
use anyhow::{Result, ensure};

pub const STANDARD: usize = 32;
pub const MAX: usize = 64;

pub fn needs_expansion(data: &Biq) -> bool {
	!data.has(b"XCIV") && data.rows(b"RACE").len() > STANDARD
}

pub fn expand(data: &mut Biq) -> Result<()> {
	ensure!(
		!data.has(b"XCIV"),
		"This scenario already supports an expanded roster."
	);
	ensure!(
		data.has(b"PRTO") && data.has(b"RACE"),
		"The scenario needs unit and civilization rules."
	);
	upgrade_timers(data);
	let version = data.edit(b"VER#", 0);
	put(version, 8, 13);
	put(version, 12, 0);
	let n = data.rows(b"PRTO").len();
	let mut extension = vec![0; 12 + n * 4];
	put(&mut extension, 0, 1);
	put(&mut extension, 8, n as i32);
	// ConquestsEdit can save one extra civilization in a 12.08 file.
	// Its 32-bit shift wraps that civilization's availability to bit zero.
	// Give it a separate bit without changing the original low word.
	if data.rows(b"RACE").len() == STANDARD + 1 {
		for (i, row) in data.rows(b"PRTO").iter().enumerate() {
			put(&mut extension, 12 + i * 4, number(row, 140) & 1);
		}
	}
	data.set_rows(b"XCIV", [extension]);
	Ok(())
}

pub fn use_ordinary_format(data: &mut Biq) -> Result<()> {
	ensure!(
		data.rows(b"RACE").len() <= STANDARD,
		"Reduce the roster to 31 civilizations plus the barbarians before converting to Conquests."
	);
	let x = data.row(b"XCIV", 0);
	ensure!(
		number(x, 4) == 0 && array(x, 8).iter().all(|&m| m == 0),
		"This scenario still has expanded unit availability. Keep it in Eighty Shields format."
	);
	ensure!(
		icon_text(data).is_empty(),
		"This scenario has embedded artwork. Move the entries to PediaIcons.txt and clear them in General settings before converting."
	);
	data.remove_section(b"XCIV");
	let version = data.edit(b"VER#", 0);
	put(version, 8, 12);
	put(version, 12, 8);
	Ok(())
}

pub fn validate(data: &Biq) -> Result<()> {
	let v = data.row(b"VER#", 0);
	let expanded = (number(v, 8), number(v, 12)) == (13, 0);
	ensure!(
		expanded == data.has(b"XCIV"),
		"Expanded artwork and rosters require the Eighty Shields format."
	);
	let n = data.rows(b"RACE").len();
	ensure!(
		n <= if expanded { MAX } else { STANDARD },
		"Too many civilizations for this format. Choose Scenario → Expanded roster, or reduce the roster."
	);
	if expanded {
		let r = data.row(b"XCIV", 0);
		ensure!(
			number(r, 0) == 1 && number(r, 8) as usize == data.rows(b"PRTO").len(),
			"Expanded availability must match the unit list."
		);
	}
	Ok(())
}

pub fn dialogue(row: &[u8], id: usize) -> i32 {
	let group = number(row, race_head(row) + 2288 + 84);
	if group < 0 { id as i32 - 1 } else { group }
}

pub fn move_civilization(row: &mut [u8], old: usize, new: usize) {
	// Diplomacy.txt starts at Rome. A negative group follows the record's
	// position, so moving a civilization would silently change its replies.
	let group = dialogue(row, old);
	let t = race_head(row) + 2288;
	put(row, t + 16, new as i32);
	put(row, t + 84, group);
}

pub fn add_civilization(
	data: &mut Biq,
	template: Option<usize>,
	mut row: Vec<u8>,
	allow_expansion: bool,
) -> Result<usize> {
	let id = data.rows(b"RACE").len();
	ensure!(
		template != Some(0),
		"Select a playable civilization to use as a starting point."
	);
	ensure!(
		id < MAX,
		"The roster already includes 63 civilizations and the barbarians."
	);
	if id >= STANDARD && !data.has(b"XCIV") {
		ensure!(
			allow_expansion,
			"Adding this civilization needs the Eighty Shields format."
		);
		expand(data)?;
	}
	if let Some(template) = template {
		move_civilization(&mut row, template, id);
	} else {
		let t = race_head(&row) + 2288;
		put(&mut row, t + 16, id as i32);
	}
	data.rows_mut(b"RACE").push(row.into());
	for unit in 0..data.rows(b"PRTO").len() {
		let mask = availability(data, unit);
		let available = template.map_or(1, |source| (mask >> source) & 1);
		let new = (mask & !(1 << id)) | (available << id);
		if mask != new {
			set_availability(data, unit, new);
		}
	}
	let r = data.edit(b"GAME", 0);
	let mut civs = playables(r);
	if !civs.is_empty() {
		civs.push((id as i32, 0));
		set_playables(r, &civs);
	}
	if data.has(b"LEAD") {
		for p in data.rows_mut(b"LEAD") {
			let at = crate::catalog::leader_tail(p) + 16;
			if number(p, at) == id as i32 {
				put(std::rc::Rc::make_mut(p).as_mut_slice(), at, -2);
			}
		}
	}
	Ok(id)
}

pub fn insert_unit(data: &mut Biq, at: usize, high: i32) {
	if data.has(b"XCIV") {
		let x = data.edit(b"XCIV", 0);
		let mut words = array(x, 8);
		words.insert(at, high);
		set_array(x, 8, &words);
	}
}
pub fn retain_units(data: &mut Biq, keep: &[bool]) {
	if data.has(b"XCIV") {
		let x = data.edit(b"XCIV", 0);
		let words: Vec<_> = array(x, 8)
			.into_iter()
			.zip(keep)
			.filter(|p| *p.1)
			.map(|p| p.0)
			.collect();
		set_array(x, 8, &words);
	}
}

pub const PORTRAITS: &[(&str, &str, usize)] = &[
	("Leader portrait", "", 0),
	("Advisor portrait", "", 1),
	("Large Civilopedia icon", "ICON_", 0),
	("Small Civilopedia icon", "ICON_", 1),
	("Happy · large", "HAPPY_", 0),
	("Happy · small", "SHAPP_", 0),
	("Kiss · large", "LKISS_", 0),
	("Kiss · small", "SKISS_", 0),
	("Angry", "ANGRY_", 0),
	("Heart · small", "ILOVE_", 0),
	("Heart · tiny", "LOVED_", 0),
	("Defeated · large", "LHURT_", 0),
	("Defeated · small", "HURTN_", 0),
];

pub const UNIT_ART: &[(&str, &str, usize)] = &[
	("Animation folder", "ANIMNAME_", 0),
	("Large Civilopedia icon", "ICON_", 0),
	("Small Civilopedia icon", "ICON_", 1),
];

pub fn icon_text(data: &Biq) -> &[u8] {
	let x = data.row(b"XCIV", 0);
	&x[after(x, 8, 4)..]
}

use civ3_io::cp1252;

// Locate only the requested line of the first matching block, as the
// game's supplemental icon lookup does. Preserve the spelling of the key,
// surrounding comments, and the original line endings everywhere else.
fn block<'a>(text: &'a [u8], key: &[u8]) -> Option<(usize, Vec<&'a [u8]>)> {
	let mut at = 0;
	let mut start = None;
	let mut values = Vec::new();
	for line in text.split_inclusive(|&b| b == b'\n') {
		at += line.len();
		if let Some(k) = line.trim_ascii().strip_prefix(b"#") {
			if start.is_some() {
				break;
			}
			if k.eq_ignore_ascii_case(key) {
				start = Some(at);
			}
		} else if start.is_some() {
			values.push(line);
		}
	}
	start.map(|start| (start, values))
}
pub fn icon(data: &Biq, key: &[u8], index: usize) -> String {
	block(icon_text(data), key)
		.and_then(|p| p.1.get(index).copied())
		.map_or_else(String::new, |s| cp1252::to_utf8(s.trim_ascii()))
}

pub fn set_icon(data: &mut Biq, key: &[u8], index: usize, value: &str) -> Result<()> {
	ensure!(
		!key.is_empty() && !key.contains(&b'#'),
		"Enter a Civilopedia key first."
	);
	ensure!(
		!value.trim_start().starts_with('#'),
		"Enter a path or folder name."
	);
	let mut path = crate::catalog::encode(value.trim(), 261)?;
	path.truncate(value.trim().chars().count());
	let x = data.edit(b"XCIV", 0);
	let at = after(x, 8, 4);
	let newline: &[u8] = if x[at..].windows(2).any(|p| p == b"\r\n") {
		b"\r\n"
	} else {
		b"\n"
	};
	let start = if let Some((start, lines)) = block(&x[at..], key) {
		let pos = at + start + lines.iter().take(index).map(|p| p.len()).sum::<usize>();
		if let Some(line) = lines.get(index) {
			let end = pos + line.len();
			if line.ends_with(b"\r\n") {
				path.extend(b"\r\n");
			} else if line.ends_with(b"\n") {
				path.push(b'\n');
			}
			x.splice(pos..end, path);
			return Ok(());
		}
		let mut line = Vec::new();
		if x[pos - 1] != b'\n' {
			line.extend(newline);
		}
		for _ in lines.len()..index {
			line.extend(newline);
		}
		line.extend(path);
		line.extend(newline);
		x.splice(pos..pos, line);
		return Ok(());
	} else {
		x.len()
	};
	if start != at && x[start - 1] != b'\n' {
		x.extend(newline);
	}
	x.push(b'#');
	x.extend(key);
	for _ in 0..=index {
		x.extend(newline);
	}
	x.extend(path);
	x.extend(newline);
	Ok(())
}

// Keep whole blocks so merging a new portrait does not rewrite line
// endings, comments, or the spelling of unrelated keys.
fn icon_blocks(text: &[u8]) -> Vec<(&[u8], &[u8])> {
	let mut result = Vec::new();
	let mut key = &text[..0];
	let mut start = 0;
	let mut pos = 0;
	for line in text.split_inclusive(|&b| b == b'\n') {
		if let Some(next) = line.trim_ascii().strip_prefix(b"#") {
			if start != pos {
				result.push((key, &text[start..pos]));
			}
			start = pos;
			key = next;
		}
		pos += line.len();
	}
	if start != pos {
		result.push((key, &text[start..]));
	}
	result
}

pub struct MergedArtwork {
	pub text: Vec<u8>,
	pub conflicts: Vec<String>,
}

pub fn merge_artwork(current: &[u8], incoming: &[u8], prefer_incoming: bool) -> MergedArtwork {
	let mut blocks = icon_blocks(current);
	let mut conflicts = Vec::new();
	let mut seen = std::collections::HashSet::new();
	let mut additions = Vec::new();
	for (key, entry) in icon_blocks(incoming) {
		if key.is_empty() {
			if !current.windows(entry.len()).any(|part| part == entry) {
				let at = usize::from(blocks.first().is_some_and(|p| p.0.is_empty()));
				blocks.insert(at, (key, entry));
			}
			continue;
		}
		let Some((_, old)) = blocks.iter_mut().find(|(k, _)| k.eq_ignore_ascii_case(key)) else {
			additions.push((key, entry));
			continue;
		};
		// The first occurrence wins. Later copies of an imported block
		// cannot override it or trigger another conflict.
		if !seen.insert(key.to_ascii_uppercase()) {
			continue;
		}
		let lines = |s: &[u8]| {
			s.trim_ascii()
				.split(|&c| c == b'\n')
				.skip(1)
				.map(|l| l.trim_ascii().to_ascii_uppercase())
				.collect::<Vec<_>>()
		};
		if lines(old) != lines(entry) {
			conflicts.push(cp1252::to_utf8(key));
			if prefer_incoming {
				*old = entry;
			}
		}
	}
	let mut text = Vec::new();
	for (_, block) in blocks.into_iter().chain(additions) {
		if !text.is_empty() && !text.ends_with(b"\n") {
			text.push(b'\n');
		}
		text.extend(block);
	}
	MergedArtwork { text, conflicts }
}
