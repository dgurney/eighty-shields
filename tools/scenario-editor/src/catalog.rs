//! Offsets after counted lists belong to the authored record. A resolved
//! scenario can have different counts, even when nobody edited those lists.
use crate::biq::{Biq, Tag, number, put};
use anyhow::{Context, Result, ensure};
use civ3_io::cp1252;

pub type Choices = Vec<(i32, String)>;

pub fn string(record: &[u8], at: usize, len: usize) -> String {
	cp1252::to_utf8(civ3_base::text::cstr::view(&record[at..at + len]))
}

pub fn encode(text: &str, len: usize) -> Result<Vec<u8>> {
	let mut bytes = vec![0; len];
	for (i, c) in text.chars().enumerate() {
		ensure!(i + 1 < len, "Use at most {} characters.", len - 1);
		ensure!(
			!c.is_control() || matches!(c, '\n' | '\r' | '\t'),
			"Remove control characters."
		);
		bytes[i] = cp1252::from_unicode(c)
			.with_context(|| format!("“{c}” is unavailable in Windows-1252."))?;
	}
	Ok(bytes)
}
pub fn after(record: &[u8], count: usize, stride: usize) -> usize {
	count + 4 + number(record, count) as usize * stride
}
pub fn array(record: &[u8], count: usize) -> Vec<i32> {
	(count + 4..after(record, count, 4))
		.step_by(4)
		.map(|p| number(record, p))
		.collect()
}
pub fn set_array(record: &mut Vec<u8>, count: usize, entries: &[i32]) {
	let end = after(record, count, 4);
	put(record, count, entries.len() as i32);
	record.splice(count + 4..end, entries.iter().flat_map(|i| i.to_le_bytes()));
}

pub fn race_head(record: &[u8]) -> usize {
	after(record, after(record, 0, 24), 32)
}
pub fn leader_tail(record: &[u8]) -> usize {
	after(record, after(record, 48, 8) + 4, 4)
}

pub fn names(tag: Tag, record: &[u8]) -> (usize, usize) {
	match tag {
		b"RACE" => (race_head(record) + 128, 40),
		b"LEAD" => (8, 40),
		b"BLDG" => (64, 32),
		b"CTZN" | b"PRTO" => (4, 32),
		b"GOOD" => (0, 24),
		b"GOVT" => (24, 64),
		b"ESPN" => (128, 64),
		b"CULT" | b"DIFF" | b"ERAS" => (0, 64),
		b"TERR" => (4 + (number(record, 0) as usize).div_ceil(8), 32),
		b"WSIZ" => (32, 32),
		b"FLAV" => (4, 256),
		_ => (0, 32),
	}
}

pub fn record_name(tag: Tag, id: usize, record: &[u8]) -> String {
	if tag == b"LEAD" {
		return format!("Player {}", id + 1);
	}
	let (at, len) = names(tag, record);
	let s = string(record, at, len);
	if s.trim().is_empty() {
		format!("Unnamed {}", id + 1)
	} else {
		s
	}
}

pub struct Catalog<'a> {
	pub data: &'a Biq,
	pub defaults: &'a Biq,
}
impl Catalog<'_> {
	pub fn source(&self, tag: Tag) -> &Biq {
		if self.data.has(tag) {
			self.data
		} else {
			self.defaults
		}
	}
	pub fn choices(&self, tag: Tag) -> Choices {
		self.source(tag)
			.rows(tag)
			.iter()
			.enumerate()
			.filter(|(_, r)| tag != b"PRTO" || number(r, 156) < 0)
			.map(|(i, r)| (i as i32, record_name(tag, i, r)))
			.collect()
	}
	pub fn civilizations(&self) -> Choices {
		self.choices(b"RACE").into_iter().skip(1).collect()
	}
	pub fn slots(&self) -> usize {
		if self.data.has(b"LEAD") {
			self.data.rows(b"LEAD").len()
		} else if let Some(map) = self.data.rows(b"WMAP").first() {
			(number(map, after(map, 0, 4) + 12) as usize).min(31)
		} else {
			8.min(
				crate::scenario::playable_count(self.data)
					.unwrap_or_else(|| self.civilizations().len()),
			)
		}
	}
}
