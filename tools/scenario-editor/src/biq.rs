//! Keep the authored sections in their original order and encoding. Rewriting
//! the resolved scenario would bake inherited rules and loader fixups into it.
use anyhow::{Context, Result, ensure};
use civ3_base::dcl;
use civ3_io::cp1252;
use std::{io::Read, rc::Rc};

struct Buffers<'a> {
	input: &'a [u8],
	output: Vec<u8>,
}
impl dcl::Io for Buffers<'_> {
	fn read(&mut self, buf: &mut [u8]) -> u32 {
		self.input.read(buf).unwrap() as u32
	}
	fn write(&mut self, buf: &[u8]) {
		self.output.extend_from_slice(buf);
	}
}

pub fn uncompressed(bytes: &[u8]) -> bool {
	matches!(bytes.get(..4), Some(b"BICQ" | b"BICX" | b"BIC "))
}
pub fn decompress(bytes: &[u8]) -> Result<Vec<u8>> {
	if uncompressed(bytes) {
		return Ok(bytes.to_vec());
	}
	let mut io = Buffers {
		input: bytes,
		output: Vec::new(),
	};
	ensure!(
		dcl::explode(&mut io, &mut dcl::ExplodeWork::new()) == dcl::OK && uncompressed(&io.output),
		"Expected a Civilization III scenario."
	);
	Ok(io.output)
}

pub fn compress(bytes: &[u8]) -> Result<Vec<u8>> {
	let mut io = Buffers {
		input: bytes,
		output: Vec::new(),
	};
	ensure!(
		dcl::implode(&mut io, &mut dcl::ImplodeWork::new(), dcl::BINARY, 4096) == dcl::OK,
		"Could not compress scenario"
	);
	Ok(io.output)
}

// Record order is independent of the tile and of the owner's player slot.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CityId(pub usize);

#[derive(Clone, Copy, PartialEq, Eq)]
pub struct CityName {
	bytes: [u8; 24],
	auto: u32,
}
impl CityName {
	fn read(record: &[u8]) -> Self {
		let offset = BUILDINGS + number(record, 30) as usize * 4 + 28;
		CityName {
			bytes: record[2..26].try_into().unwrap(),
			auto: if record.len() >= offset + 4 {
				number(record, offset) as u32
			} else {
				0
			},
		}
	}
	pub fn explicit(text: &str) -> Result<Self> {
		ensure!(!text.trim().is_empty(), "Enter a city name.");
		let mut bytes = [0; 24];
		for (i, ch) in text.chars().enumerate() {
			ensure!(i < bytes.len() - 1, "Use at most 23 characters.");
			ensure!(
				!ch.is_control(),
				"Use a single line without control characters."
			);
			bytes[i] = cp1252::from_unicode(ch)
				.with_context(|| format!("“{ch}” is unavailable in Windows-1252."))?;
		}
		Ok(Self { bytes, auto: 0 })
	}
	pub fn text(&self) -> String {
		cp1252::to_utf8(civ3_base::text::cstr::view(&self.bytes))
	}
	pub fn automatic(&self) -> bool {
		self.auto != 0
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Owner {
	pub kind: i32,
	pub id: i32,
}

#[derive(Clone, PartialEq, Eq)]
pub struct CityProperties {
	pub name: CityName,
	pub owner: Owner,
	pub size: i32,
	pub culture: i32,
	pub capital: bool,
	pub walls: bool,
	pub buildings: Vec<i32>,
	pub city_level: i32,
	pub border_level: i32,
}
impl CityProperties {
	pub fn set_name(&mut self, text: &str, automatic: bool) -> Result<()> {
		if automatic {
			if !self.name.automatic() {
				self.name.auto = 1;
			}
		} else if self.name.text() != text || self.name.automatic() {
			self.name = CityName::explicit(text)?;
		}
		Ok(())
	}
	pub fn set_building(&mut self, id: i32, present: bool) {
		if !present {
			self.buildings.retain(|&b| b != id);
		} else if !self.buildings.contains(&id) {
			// Toggling a building off and back on should keep the order of
			// a sorted list without reordering custom lists.
			if self.buildings.is_sorted() {
				let at = self.buildings.partition_point(|&b| b < id);
				self.buildings.insert(at, id);
			} else {
				self.buildings.push(id);
			}
		}
	}
}

// The building array splits each CITY record. Keep the rest of the record,
// including unused padding, coordinates and any extensions, as authored.
const BUILDINGS: usize = 34;
pub fn number(bytes: &[u8], offset: usize) -> i32 {
	i32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap())
}
pub fn put(bytes: &mut [u8], offset: usize, value: i32) {
	bytes[offset..offset + 4].copy_from_slice(&value.to_le_bytes());
}
impl CityProperties {
	fn read(record: &[u8]) -> Self {
		let end = BUILDINGS + number(record, 30) as usize * 4;
		let tail = &record[end..];
		let optional = |offset, default| {
			if tail.len() >= offset + 4 {
				number(tail, offset)
			} else {
				default
			}
		};
		Self {
			name: CityName::read(record),
			owner: Owner {
				kind: number(record, 26),
				id: number(tail, 4),
			},
			size: number(tail, 8),
			culture: number(tail, 0),
			capital: record[1] != 0,
			walls: record[0] != 0,
			buildings: record[BUILDINGS..end]
				.as_chunks::<4>()
				.0
				.iter()
				.map(|b| i32::from_le_bytes(*b))
				.collect(),
			city_level: optional(20, 0),
			border_level: optional(24, 1),
		}
	}
	pub fn encode(&self, original: &[u8]) -> Vec<u8> {
		let mut bytes = original[..BUILDINGS].to_vec();
		for (i, flag) in [self.walls, self.capital].into_iter().enumerate() {
			if (bytes[i] != 0) != flag {
				bytes[i] = u8::from(flag);
			}
		}
		bytes[2..26].copy_from_slice(&self.name.bytes);
		put(&mut bytes, 26, self.owner.kind);
		put(&mut bytes, 30, self.buildings.len() as i32);
		for id in &self.buildings {
			bytes.extend(id.to_le_bytes());
		}
		let end = bytes.len();
		bytes.extend_from_slice(&original[BUILDINGS + number(original, 30) as usize * 4..]);
		put(&mut bytes, end, self.culture);
		put(&mut bytes, end + 4, self.owner.id);
		put(&mut bytes, end + 8, self.size);
		// Older records may end after the coordinates. Extend only through
		// the last non-default field that needs to be stored.
		let optional = [self.city_level, self.border_level, self.name.auto as i32];
		for (i, default) in [0, 1, 0].into_iter().enumerate().rev() {
			let offset = end + 20 + i * 4;
			if bytes.len() >= offset + 4 || optional[i] != default {
				if bytes.len() < offset + 4 {
					bytes.resize(offset + 4, 0);
				}
				put(&mut bytes, offset, optional[i]);
			}
		}
		bytes
	}
}

// A draft or undo step shares the unaffected sections and individual
// records. In particular, changing one tile needn't copy the entire map.
#[derive(Clone, PartialEq, Eq)]
struct Section {
	tag: [u8; 4],
	flavor_version: Option<u32>,
	rows: Rc<Vec<Rc<Vec<u8>>>>,
}

#[derive(Clone, PartialEq, Eq)]
pub struct Biq {
	pub compressed: bool,
	header: [u8; 4],
	sections: Vec<Section>,
}

fn take<'a>(input: &mut &'a [u8], n: usize) -> Result<&'a [u8]> {
	let (head, rest) = input.split_at_checked(n).context("Truncated BIQ record")?;
	*input = rest;
	Ok(head)
}
fn word(input: &mut &[u8]) -> Result<usize> {
	Ok(u32::from_le_bytes(take(input, 4)?.try_into().unwrap()) as usize)
}

pub type Tag = &'static [u8; 4];

impl Biq {
	pub fn extended_format(&self) -> bool {
		self.has(b"XCIV")
			|| crate::scenario::extra_sizes(self)
			|| crate::scenario::map_options(self).is_some()
	}
	pub fn has(&self, tag: Tag) -> bool {
		self.sections.iter().any(|s| &s.tag == tag)
	}
	pub fn copy_section(&mut self, from: &Self, tag: Tag) {
		if let Some(section) = from.sections.iter().find(|s| &s.tag == tag) {
			self.set_section(section.clone());
		} else {
			self.remove_section(tag);
		}
	}
	pub fn remove_section(&mut self, tag: Tag) {
		self.sections.retain(|s| &s.tag != tag);
	}
	pub fn row(&self, tag: Tag, id: usize) -> &[u8] {
		&self.rows(tag)[id]
	}

	pub fn blank(game: Vec<u8>, compressed: bool) -> Self {
		let mut version = vec![0; 720];
		put(&mut version, 8, 12);
		put(&mut version, 12, 8);
		let mut data = Self {
			compressed,
			header: *b"BICX",
			sections: Vec::new(),
		};
		data.set_rows(b"VER#", [version]);
		data.set_rows(b"GAME", [game]);
		data
	}
	pub fn set_rows(&mut self, tag: &[u8; 4], rows: impl IntoIterator<Item = Vec<u8>>) {
		let section = Section {
			tag: *tag,
			flavor_version: None,
			rows: Rc::new(rows.into_iter().map(Rc::new).collect()),
		};
		self.set_section(section);
	}
	fn set_section(&mut self, section: Section) {
		// Insert missing sections in loader order. Some files put FLAV
		// before GOOD instead of after WSIZ. Leave that order intact.
		const ORDER: [&[u8; 4]; 29] = [
			b"VER#", b"BLDG", b"CTZN", b"CULT", b"DIFF", b"ERAS", b"ESPN", b"EXPR", b"GOOD",
			b"GOVT", b"RULE", b"PRTO", b"XCIV", b"RACE", b"TECH", b"TFRM", b"TERR", b"WSIZ",
			b"FLAV", b"WCHR", b"WMAP", b"TILE", b"CONT", b"SLOC", b"CITY", b"UNIT", b"CLNY",
			b"GAME", b"LEAD",
		];
		if let Some(existing) = self.sections.iter_mut().find(|s| s.tag == section.tag) {
			*existing = section;
			return;
		}
		let index = ORDER.iter().position(|t| **t == section.tag).unwrap();
		let before = self
			.sections
			.iter()
			.rposition(|s| ORDER[..index].contains(&&s.tag));
		self.sections.insert(before.map_or(0, |i| i + 1), section);
	}

	pub fn read(file: &[u8]) -> Result<Self> {
		let bytes = decompress(file)?;
		let mut input = &bytes[4..];
		let mut sections = Vec::new();
		while !input.is_empty() {
			let tag: [u8; 4] = take(&mut input, 4)?.try_into().unwrap();
			let flavor_version = if &tag == b"FLAV" {
				Some(word(&mut input)? as u32)
			} else {
				None
			};
			let mut rows = Vec::new();
			for _ in 0..word(&mut input)? {
				let record = if flavor_version.is_some() {
					// Flavor records omit the length and carry a variable relationship table.
					let start = input;
					take(&mut input, 4 + 256)?;
					let relations = word(&mut input)?;
					take(&mut input, relations * 4)?;
					&start[..start.len() - input.len()]
				} else {
					let len = word(&mut input)?;
					take(&mut input, len)?
				};
				if &tag == b"CITY" {
					let mut fields = record;
					take(&mut fields, 30)?;
					let buildings = word(&mut fields)?;
					take(&mut fields, buildings * 4 + 20)?;
				}
				rows.push(Rc::new(record.to_vec()));
			}
			sections.push(Section {
				tag,
				flavor_version,
				rows: Rc::new(rows),
			});
		}
		Ok(Self {
			compressed: !uncompressed(file),
			header: bytes[..4].try_into().unwrap(),
			sections,
		})
	}

	pub fn bytes(&self) -> Vec<u8> {
		let mut bytes = self.header.to_vec();
		for section in &self.sections {
			bytes.extend(section.tag);
			if let Some(version) = section.flavor_version {
				bytes.extend(version.to_le_bytes());
			}
			bytes.extend((section.rows.len() as u32).to_le_bytes());
			for row in section.rows.iter() {
				if section.flavor_version.is_none() {
					bytes.extend((row.len() as u32).to_le_bytes());
				}
				bytes.extend_from_slice(row);
			}
		}
		bytes
	}
	pub fn rows(&self, tag: &[u8; 4]) -> &[Rc<Vec<u8>>] {
		self.sections
			.iter()
			.find(|s| &s.tag == tag)
			.map_or(&[], |s| s.rows.as_slice())
	}
	pub fn rows_mut(&mut self, tag: &[u8; 4]) -> &mut Vec<Rc<Vec<u8>>> {
		let section = self
			.sections
			.iter_mut()
			.find(|s| &s.tag == tag)
			.expect("missing BIQ section");
		Rc::make_mut(&mut section.rows)
	}
	pub fn edit(&mut self, tag: &[u8; 4], id: usize) -> &mut Vec<u8> {
		Rc::make_mut(&mut self.rows_mut(tag)[id])
	}
	pub fn city_count(&self) -> usize {
		self.rows(b"CITY").len()
	}
	pub fn record(&self, id: CityId) -> &[u8] {
		&self.rows(b"CITY")[id.0]
	}
	pub fn name(&self, id: CityId) -> CityName {
		CityName::read(self.record(id))
	}
	pub fn city(&self, id: CityId) -> CityProperties {
		CityProperties::read(self.record(id))
	}
}
