//! A page binds named controls to the authored records. A field that was
//! never changed must not rewrite a string's padding, a default, or a flag.
pub mod alliances;
mod civilizations;
pub mod map;
pub mod placed;
mod rules;
mod setup;
pub use setup::{link_options, player_civs, player_hint};
mod units;

use crate::{
	biq::{Biq, Tag, number, put},
	catalog::{Catalog, Choices, encode, string},
};
use anyhow::{Context, Result, ensure};
use std::ops::RangeInclusive;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Topic {
	Map(map::Task),
	Units(usize),
	Rule(Tag),
	Scenario,
	Calendar,
	Victory,
	Alliances,
	Players,
	Disasters,
}
pub const SHIP_PARTS: &str = "Number of different parts";
pub const STARTING_UNIT_TYPES: &str = "Unit types";
pub const PLAYER_OVERRIDES: &str = "Override civilization defaults";
pub const PLAYER_SLOTS: &str = "Player slots";
pub const PLAYABLE_CIVS: &str = "Playable civilizations";
pub const HUMAN_PLAYER: &str = "Human player";
pub const SETUP: &[(Topic, &str)] = &[
	(Topic::Scenario, "Scenario"),
	(Topic::Calendar, "Calendar and timers"),
	(Topic::Victory, "Victory and scoring"),
	(Topic::Alliances, "Locked alliances"),
	(Topic::Players, "Players"),
	(Topic::Disasters, "Disasters"),
];

pub const RULES: &[(Topic, &str)] = &[
	(Topic::Rule(b"RULE"), "General settings"),
	(Topic::Rule(b"CTZN"), "Citizens"),
	(Topic::Rule(b"RACE"), "Civilizations"),
	(Topic::Rule(b"TECH"), "Civilization advances"),
	(Topic::Rule(b"EXPR"), "Combat experience"),
	(Topic::Rule(b"CULT"), "Culture"),
	(Topic::Rule(b"DIFF"), "Difficulty levels"),
	(Topic::Rule(b"ESPN"), "Diplomats and spies"),
	(Topic::Rule(b"ERAS"), "Eras"),
	(Topic::Rule(b"FLAV"), "Flavors"),
	(Topic::Rule(b"GOVT"), "Governments"),
	(Topic::Rule(b"BLDG"), "Improvements and wonders"),
	(Topic::Rule(b"GOOD"), "Natural resources"),
	(Topic::Rule(b"TERR"), "Terrain"),
	(Topic::Rule(b"PRTO"), "Units"),
	(Topic::Rule(b"TFRM"), "Worker jobs"),
	(Topic::Rule(b"WSIZ"), "World sizes"),
];

pub fn rule_tags() -> impl Iterator<Item = Tag> {
	RULES.iter().map(|(topic, _)| match topic {
		Topic::Rule(tag) => *tag,
		_ => unreachable!(),
	})
}

impl Topic {
	pub fn pages(self) -> &'static [(Topic, &'static str)] {
		if matches!(self, Self::Map(_) | Self::Units(_)) {
			&[]
		} else if matches!(self, Self::Rule(_)) {
			RULES
		} else {
			SETUP
		}
	}
	pub fn title(self) -> &'static str {
		if let Self::Units(_) = self {
			return "Unit properties";
		}
		if let Self::Map(task) = self {
			return task.title();
		}
		self.pages().iter().find(|p| p.0 == self).unwrap().1
	}
	pub fn records(self, catalog: &Catalog<'_>) -> Choices {
		match self {
			Self::Units(tile) => crate::layout::at(catalog.data, b"UNIT", tile)
				.enumerate()
				.map(|(i, id)| {
					let name = crate::objects::unit_name(catalog, id);
					let owner =
						crate::layout::owner(b"UNIT", catalog.data.row(b"UNIT", id)).label(catalog);
					(id as i32, format!("{}. {name} · {owner}", i + 1))
				})
				.collect(),
			Self::Players => catalog.choices(b"LEAD"),
			Self::Rule(tag) if tag != b"RULE" => catalog.choices(tag),
			_ => Vec::new(),
		}
	}
	pub fn fields(self, data: &Biq, defaults: &Biq, id: usize) -> Vec<Setting> {
		if let Self::Map(task) = self {
			return task.fields(&Catalog { data, defaults });
		}
		let mut f = Builder {
			catalog: Catalog { data, defaults },
			tag: b"GAME",
			id: 0,
			group: String::new(),
			fields: Vec::new(),
		};
		if let Self::Units(_) = self {
			placed::fields(&mut f, id);
		} else if let Self::Rule(tag) = self {
			f.record(tag, id);
			if id < data.rows(tag).len() {
				rules::fields(&mut f);
			}
		} else {
			setup::fields(&mut f, self, id);
		}
		f.fields
	}
}

#[derive(Clone, Copy, PartialEq, Eq, Default)]
pub enum TextMode {
	#[default]
	Line,
	Paragraph,
	Lines,
}

pub enum Control {
	Number(RangeInclusive<i32>),
	Text(TextMode),
	Check,
	Pick(Choices),
	Many(Choices),
}

#[derive(Clone, Debug, PartialEq)]
pub enum Value {
	Int(i32),
	Text(String),
	List(Vec<i32>),
}
impl Value {
	pub fn int(&self) -> i32 {
		match self {
			Self::Int(n) => *n,
			_ => unreachable!(),
		}
	}
	pub fn text(&self) -> &str {
		match self {
			Self::Text(t) => t,
			_ => unreachable!(),
		}
	}
	pub fn list(&self) -> &[i32] {
		match self {
			Self::List(v) => v,
			_ => unreachable!(),
		}
	}
	pub fn field_text(&self) -> String {
		match self {
			Self::Int(n) => n.to_string(),
			Self::Text(t) => t.clone(),
			Self::List(_) => String::new(),
		}
	}
}

#[derive(Clone, Copy)]
struct Location {
	tag: Tag,
	id: usize,
	offset: usize,
}

type Update = Box<dyn Fn(&mut Biq, &Value) -> Result<()>>;
enum Binding {
	Record(Location, Update),
	Members(i32),
	Parameter(map::Key),
}
#[derive(Clone, Copy, PartialEq, Eq, Default)]
pub enum Preview {
	#[default]
	None,
	Team,
	Strategies,
	Record(Tag),
	Icon(Tag),
	Leaders,
	Pedia,
	Animation(usize),
	Embedded(&'static str, usize),
}
impl Preview {
	pub fn suggestions(self) -> bool {
		matches!(
			self,
			Self::Icon(_) | Self::Pedia | Self::Leaders | Self::Animation(_) | Self::Embedded(..)
		)
	}
}
pub struct Setting {
	pub preview: Preview,
	pub group: String,
	pub label: String,
	pub hint: String,
	pub keywords: &'static str,
	pub control: Control,
	pub value: Value,
	original: Value,
	binding: Binding,
}
impl Setting {
	fn location(&self) -> Location {
		let Binding::Record(loc, _) = self.binding else {
			unreachable!()
		};
		loc
	}
	fn update(&self, draft: &mut Biq, value: &Value) -> Result<()> {
		let Binding::Record(_, write) = &self.binding else {
			unreachable!()
		};
		write(draft, value)
	}
	// The grid alternates even and odd columns on successive rows.
	// Spinners and typed values must keep the same pairs of rows and columns.
	fn requires_even(&self) -> bool {
		matches!(
			self.binding,
			Binding::Parameter(
				map::Key::Width
					| map::Key::Height
					| map::Key::Left
					| map::Key::Top
					| map::Key::Right
					| map::Key::Bottom
			) | Binding::Record(
				Location {
					tag: b"WSIZ",
					offset: 64 | 76,
					..
				},
				_
			)
		)
	}
	pub fn step(&self, text: &str, change: i32) -> Result<i32> {
		let Control::Number(range) = &self.control else {
			unreachable!()
		};
		let old = text
			.trim()
			.parse::<i32>()
			.context("Enter a whole number.")?;
		let delta = if self.requires_even() {
			change * 2 - old.rem_euclid(2) * change.signum()
		} else {
			change
		};
		Ok(old
			.saturating_add(delta)
			.clamp(*range.start(), *range.end()))
	}
	pub fn category(&self) -> Option<crate::links::category::Category> {
		use crate::links::category::Category;
		let Binding::Record(loc, _) = self.binding else {
			return None;
		};
		match (loc.tag, loc.offset) {
			(b"TECH", 68) => Some(Category::Era),
			(b"GOOD", 56) => Some(Category::Resource),
			(b"BLDG", 236) if matches!(self.control, Control::Pick(_)) => Some(Category::Building),
			(b"BLDG", 212) => Some(Category::Part),
			(b"PRTO", 152) => Some(Category::Unit),
			_ => None,
		}
	}
	pub fn dependency_hint(&self) -> Option<&'static str> {
		let Binding::Record(loc, _) = self.binding else {
			return None;
		};
		Some(match (loc.tag, loc.offset) {
			(b"TECH", 84 | 88 | 92 | 96) => {
				"No matching prerequisites. Choose an advance in this era or one with no era. Choices that would create a loop are hidden."
			}
			(b"PRTO", 116) => {
				"No matching upgrades. Choose a unit in the same class. Choices that would create a loop are hidden."
			}
			(b"BLDG", 140) => "No matching buildings. Choices that would create a loop are hidden.",
			_ => return None,
		})
	}
	pub fn selected(&self, id: i32) -> bool {
		match &self.value {
			Value::List(ids) => ids.contains(&id),
			Value::Int(n) => *n == id,
			_ => false,
		}
	}
	pub fn toggle(&mut self, id: i32) {
		let Value::List(ids) = &mut self.value else {
			unreachable!()
		};
		if ids.contains(&id) {
			ids.retain(|&v| v != id);
		} else {
			ids.push(id);
		}
	}
	pub fn read_input(&mut self, text: &str) -> Result<()> {
		match &self.control {
			Control::Number(range) => {
				let value = text
					.trim()
					.parse::<i32>()
					.context("Enter a whole number.")?;
				// A new playable list can put the original slot count outside the range.
				if self.original != Value::Int(value) || self.label == PLAYER_SLOTS {
					let even = self.requires_even();
					ensure!(
						range.contains(&value) && (!even || value % 2 == 0),
						"Enter {} from {} to {}.",
						if even { "an even number" } else { "a number" },
						range.start(),
						range.end()
					);
				}
				self.value = Value::Int(value);
			}
			Control::Text(mode) => {
				let value = Value::Text(text.to_owned());
				if value != self.original && *mode == TextMode::Paragraph {
					ensure!(
						!text.contains(['\n', '\r', '\t']),
						"Use spaces for line breaks and tabs. The game wraps the text automatically."
					);
				}
				self.value = value;
			}
			_ => {}
		}
		Ok(())
	}
	pub fn follow_artwork(&mut self, data: &Biq, key: &str, text: &str) -> Option<String> {
		let Preview::Embedded(prefix, line) = self.preview else {
			return None;
		};
		let bytes: Vec<_> = format!("{prefix}{key}")
			.chars()
			.filter_map(civ3_io::cp1252::from_unicode)
			.collect();
		let path = crate::roster::icon(data, &bytes, line);
		let edited = self.edited(text);
		if self.original.text() == path {
			return None;
		}
		// Unchanged pictures belong to the previous key. A path the author
		// explicitly typed should follow the new key instead.
		self.original = Value::Text(path.clone());
		self.value = self.original.clone();
		(!edited).then_some(path)
	}
	pub fn edited(&self, text: &str) -> bool {
		match self.control {
			Control::Number(_) | Control::Text(_) => self.original.field_text() != text,
			_ => self.changed(),
		}
	}
	pub fn changed(&self) -> bool {
		self.value != self.original
	}
}

// Apply the tail before the head. A variable-length list can move every
// subsequent field in its record when the user changes its length.
pub fn write(data: &Biq, fields: &[Setting]) -> Result<Biq> {
	let mut draft = data.clone();
	let mut changes: Vec<_> = fields
		.iter()
		.filter(|s| matches!(s.binding, Binding::Record(..)) && s.changed())
		.collect();
	changes.sort_by_key(|s| {
		std::cmp::Reverse((s.location().tag, s.location().id, s.location().offset))
	});
	if let Some(Location {
		tag: b"PRTO", id, ..
	}) = changes.first().map(|s| s.location())
	{
		let variants = crate::records::variants(data, id);
		for variant in variants {
			let other = Topic::Rule(b"PRTO").fields(data, data, variant);
			for setting in &changes {
				if setting.location().offset != 136 {
					let field = other.iter().find(|f| f.label == setting.label).unwrap();
					field
						.update(&mut draft, &setting.value)
						.with_context(|| setting.label.clone())?;
				}
			}
		}
		// Split or remove strategy records only after all prototype fields
		// and their counted lists have reached their final state.
		changes.sort_by_key(|s| s.location().offset == 136);
	}
	let first = changes.first().map(|s| s.location());
	for setting in changes {
		setting
			.update(&mut draft, &setting.value)
			.with_context(|| setting.label.clone())?;
	}
	if let Some(Location { tag, id, .. }) = first {
		match tag {
			b"PRTO" => crate::strategy::update_orders(data, &mut draft, id),
			b"RULE" | b"BLDG" => crate::records::refresh_cities(data, &mut draft, tag),
			_ => {}
		}
	}
	Ok(draft)
}

pub fn options(first: i32, labels: &[&str]) -> Choices {
	labels
		.iter()
		.enumerate()
		.map(|(i, &s)| (i as i32 + first, s.to_string()))
		.collect()
}

struct Builder<'a> {
	catalog: Catalog<'a>,
	tag: Tag,
	id: usize,
	group: String,
	fields: Vec<Setting>,
}
impl Builder<'_> {
	fn record(&mut self, tag: Tag, id: usize) {
		self.tag = tag;
		self.id = id;
	}
	fn data(&self) -> &[u8] {
		self.catalog.data.row(self.tag, self.id)
	}
	fn group(&mut self, name: impl Into<String>) {
		self.group = name.into();
	}
	fn hint(&mut self, s: impl Into<String>) {
		self.fields.last_mut().unwrap().hint = s.into();
	}
	fn keywords(&mut self, keywords: &'static str) {
		self.fields.last_mut().unwrap().keywords = keywords;
	}
	fn preview(&mut self, preview: Preview) {
		self.fields.last_mut().unwrap().preview = preview;
	}
	fn field(
		&mut self,
		label: impl Into<String>,
		offset: usize,
		control: Control,
		value: Value,
		update: impl Fn(&mut Biq, &Value) -> Result<()> + 'static,
	) {
		self.fields.push(Setting {
			preview: Preview::None,
			group: self.group.clone(),
			label: label.into(),
			hint: String::new(),
			keywords: "",
			control,
			original: value.clone(),
			value,
			binding: Binding::Record(
				Location {
					tag: self.tag,
					id: self.id,
					offset,
				},
				Box::new(update),
			),
		});
	}
	fn word(&mut self, label: impl Into<String>, offset: usize, control: Control) {
		let (tag, id) = (self.tag, self.id);
		let value = number(self.data(), offset);
		self.field(label, offset, control, Value::Int(value), move |data, v| {
			put(data.edit(tag, id), offset, v.int());
			Ok(())
		});
	}
	fn num(&mut self, label: impl Into<String>, at: usize, range: RangeInclusive<i32>) {
		self.word(label, at, Control::Number(range));
	}
	fn pick(&mut self, label: impl Into<String>, at: usize, items: Choices) {
		self.word(label, at, Control::Pick(items));
	}
	fn check(&mut self, label: impl Into<String>, at: usize) {
		self.word(label, at, Control::Check);
	}
	fn byte(&mut self, label: impl Into<String>, offset: usize) {
		let (tag, id) = (self.tag, self.id);
		self.field(
			label,
			offset,
			Control::Check,
			Value::Int(self.data()[offset] as i32),
			move |data, v| {
				data.edit(tag, id)[offset] = v.int() as u8;
				Ok(())
			},
		);
	}
	fn flag(&mut self, label: impl Into<String>, offset: usize, mask: u32) {
		let (tag, id) = (self.tag, self.id);
		let checked = number(self.data(), offset) as u32 & mask != 0;
		self.field(
			label,
			offset,
			Control::Check,
			Value::Int(checked as i32),
			move |data, v| {
				let edit = data.edit(tag, id);
				let old = number(edit, offset) as u32;
				put(
					edit,
					offset,
					if v.int() != 0 {
						old | mask
					} else {
						old & !mask
					} as i32,
				);
				Ok(())
			},
		);
	}
	fn text(&mut self, label: impl Into<String>, offset: usize, len: usize) {
		self.text_mode(label, offset, len, TextMode::Line);
	}
	fn text_mode(&mut self, label: impl Into<String>, offset: usize, len: usize, mode: TextMode) {
		let (tag, id) = (self.tag, self.id);
		let value = string(self.data(), offset, len).replace("\r\n", "\n");
		self.field(
			label,
			offset,
			Control::Text(mode),
			Value::Text(value),
			move |data, v| {
				let text = v.text().replace('\n', "\r\n");
				data.edit(tag, id)[offset..offset + len].copy_from_slice(&encode(&text, len)?);
				Ok(())
			},
		);
	}
}
impl Builder<'_> {
	fn reference(&mut self, label: impl Into<String>, at: usize, target: Tag) {
		self.filtered_reference(label, at, target, |_, _| true);
	}
	fn filtered_reference(
		&mut self,
		label: impl Into<String>,
		at: usize,
		target: Tag,
		allowed: impl Fn(i32, &[u8]) -> bool,
	) {
		let mut items = options(-1, &["None"]);
		let current = number(self.data(), at);
		let source = self.catalog.source(target);
		items.extend(
			self.catalog
				.choices(target)
				.into_iter()
				.filter(|(k, _)| *k == current || allowed(*k, source.row(target, *k as usize))),
		);
		self.pick(label, at, items);
		self.preview(Preview::Record(target));
	}
	fn dependencies(&mut self, fields: impl IntoIterator<Item = (String, usize)>) {
		let allowed = crate::links::allowed_links(self.catalog.data, self.tag, self.id);
		let choices = self.catalog.choices(self.tag);
		for (name, at) in fields {
			let current = number(self.data(), at);
			let mut items = options(-1, &["None"]);
			items.extend(
				choices
					.iter()
					.filter(|(i, _)| *i == current || allowed[*i as usize])
					.cloned(),
			);
			self.pick(name, at, items);
			self.preview(Preview::Record(self.tag));
		}
	}
	fn flags(&mut self, at: usize, start: usize, labels: &[&str]) {
		for (i, label) in labels.iter().enumerate() {
			if !label.is_empty() {
				self.flag(*label, at, 1 << (i + start));
			}
		}
	}
	fn mask(&mut self, label: &str, at: usize, items: Choices) {
		let (tag, id) = (self.tag, self.id);
		let old = number(self.data(), at) as u32;
		let known = items.iter().fold(0u32, |v, (k, _)| v | 1 << k);
		let selected = items
			.iter()
			.map(|p| p.0)
			.filter(|k| old & (1 << k) != 0)
			.collect();
		self.field(
			label,
			at,
			Control::Many(items),
			Value::List(selected),
			move |data, v| {
				let edit = data.edit(tag, id);
				let other = number(edit, at) as u32 & !known;
				put(
					edit,
					at,
					v.list().iter().fold(other, |v, k| v | 1 << k) as i32,
				);
				Ok(())
			},
		);
	}
	fn unique(&mut self, label: &str, at: usize) {
		let (tag, id) = (self.tag, self.id);
		self.field(
			label,
			at,
			Control::Check,
			Value::Int(number(self.data(), at)),
			move |data, v| {
				ensure!(
					v.int() != 0,
					"Select another entry as {label} first.",
					label = if tag == b"CTZN" {
						"the default citizen"
					} else if at == 0 {
						"the default government"
					} else {
						"the transition government"
					}
				);
				for (i, r) in data.rows_mut(tag).iter_mut().enumerate() {
					if number(r, at) != 0 || id == i {
						put(
							std::rc::Rc::make_mut(r).as_mut_slice(),
							at,
							(i == id) as i32,
						);
					}
				}
				Ok(())
			},
		);
	}
	fn list(&mut self, label: &str, at: usize, target: Tag) {
		let (tag, id) = (self.tag, self.id);
		self.field(
			label,
			at,
			Control::Many(self.catalog.choices(target)),
			Value::List(crate::catalog::array(self.data(), at)),
			move |data, v| {
				crate::catalog::set_array(data.edit(tag, id), at, v.list());
				Ok(())
			},
		);
	}
	fn names(&mut self, label: &str, at: usize, len: usize, count: RangeInclusive<usize>) {
		use crate::catalog::after;
		let (tag, id) = (self.tag, self.id);
		let value = (at + 4..after(self.data(), at, len))
			.step_by(len)
			.map(|p| string(self.data(), p, len))
			.collect::<Vec<_>>()
			.join("\n");
		self.field(
			label,
			at,
			Control::Text(TextMode::Lines),
			Value::Text(value),
			move |data, v| {
				let record = data.edit(tag, id);
				let entries: Vec<_> = v
					.text()
					.lines()
					.map(str::trim)
					.filter(|n| !n.is_empty())
					.collect();
				ensure!(
					count.contains(&entries.len()),
					"Enter {} to {} names, one per line.",
					count.start(),
					count.end()
				);
				let end = after(record, at, len);
				let mut names = Vec::new();
				for (i, s) in entries.iter().enumerate() {
					let p = at + 4 + i * len;
					if p < end && string(record, p, len) == *s {
						names.extend_from_slice(&record[p..p + len]);
					} else {
						names.extend(encode(s, len).with_context(|| format!("Line {}", i + 1))?);
					}
				}
				put(record, at, entries.len() as i32);
				record.splice(at + 4..end, names);
				Ok(())
			},
		);
		self.hint(format!(
			"One name per line, up to {} characters each.",
			len - 1
		));
	}
	fn resources(&mut self, at: usize, count: usize) {
		for i in 0..count {
			self.filtered_reference(
				format!("Required resource {}", i + 1),
				at + 4 * i,
				b"GOOD",
				|_, row| crate::links::category::trades(row),
			);
		}
	}
	fn flavors(&mut self, at: usize) {
		self.mask("Flavors", at, self.catalog.choices(b"FLAV"));
	}
	fn bonuses(&mut self, at: usize, prefix: &str) {
		let min = if self.tag == b"GOOD" { -25 } else { 0 };
		for (i, label) in ["Food", "Shields", "Commerce"].iter().enumerate() {
			self.num(format!("{prefix}{label}"), at + 4 * i, min..=25);
		}
	}
}
