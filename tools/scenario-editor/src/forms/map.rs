//! A map action is a single transaction. Its parameters stay in the
//! dialog until the user accepts them, including changes to a size preset.
mod tiles;
use super::{Binding, Control, Preview, Setting, Value, options};
use crate::paint::{Brush as PaintBrush, Overlay};
use crate::{
	biq::{Biq, Owner, number},
	catalog::{Catalog, Choices},
	generation::{self, Distribution, Setup},
	layout::{self, Grid},
	objects::{self, Placement, Target, UnitSpec},
};
use anyhow::{Result, ensure};
use std::{
	ops::RangeInclusive,
	path::Path,
	time::{SystemTime, UNIX_EPOCH},
};
pub use tiles::linked;

pub const START_HINT: &str = "If a player or civilization has several starts, the game picks one at random. Player starts take priority over civilization starts.";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Task {
	Paint(PaintBrush),
	Tile(usize),
	Active(Owner),
	Overview(Owner),
	Place(Placement, Owner, Option<usize>),
	Assign(Target),
	Generate,
	Blank,
	Configure,
	Crop,
	Redistribute(Distribution),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Key {
	Resource,
	Feature(Overlay),
	Edge(i32),
	Kind,
	StartOwner,
	Tribe,
	Diameter,
	Erase,
	Revealed,
	BuildingOwner,
	Holder,
	CitySize,
	Prototype,
	Experience,
	Strategy,
	King,
	Structure,
	Size,
	Width,
	Height,
	Distance,
	Players,
	Seed,
	WrapX,
	WrapY,
	Ice,
	RandomizeResources,
	Base,
	Scatter,
	Land,
	Water,
	Age,
	Climate,
	Temperature,
	Barbarians,
	Left,
	Top,
	Right,
	Bottom,
	Count,
}

#[derive(Default)]
struct Parameters {
	heading: &'static str,
	fields: Vec<Setting>,
}
impl Parameters {
	fn group(&mut self, heading: &'static str) {
		self.heading = heading;
	}
	fn field(&mut self, key: Key, label: &str, control: Control, value: Value) {
		self.fields.push(Setting {
			preview: match key {
				Key::Resource => Preview::Record(b"GOOD"),
				Key::Prototype => Preview::Record(b"PRTO"),
				_ => Preview::None,
			},
			group: self.heading.to_owned(),
			label: label.to_owned(),
			hint: String::new(),
			keywords: "",
			control,
			original: value.clone(),
			value,
			binding: Binding::Parameter(key),
		});
	}
	fn number(&mut self, key: Key, label: &str, n: i32, range: RangeInclusive<i32>) {
		self.field(key, label, Control::Number(range), Value::Int(n));
	}
	fn toggle(&mut self, key: Key, label: &str, on: bool) {
		self.field(key, label, Control::Check, Value::Int(on as i32));
	}
	fn choose(&mut self, key: Key, label: &str, n: i32, items: Choices) {
		self.field(key, label, Control::Pick(items), Value::Int(n));
	}
	fn hint(&mut self, s: impl Into<String>) {
		let hint = &mut self.fields.last_mut().unwrap().hint;
		if !hint.is_empty() {
			hint.push('\n');
		}
		hint.push_str(&s.into());
	}
}

impl Setting {
	pub fn parameter(&self) -> Option<Key> {
		if let Binding::Parameter(key) = self.binding {
			Some(key)
		} else {
			None
		}
	}
}
struct Answers<'a>(&'a [Setting]);
impl Answers<'_> {
	fn get(&self, key: Key) -> Option<&Value> {
		self.0
			.iter()
			.find(|f| f.parameter() == Some(key))
			.map(|f| &f.value)
	}
	fn int(&self, key: Key) -> i32 {
		self.get(key).unwrap().int()
	}
	fn on(&self, key: Key) -> bool {
		self.int(key) != 0
	}
}

pub fn terrain_choices(catalog: &Catalog<'_>) -> Choices {
	let mut choices = catalog.choices(b"TERR");
	for (i, label) in ["Bonus grassland", "Snow-capped mountains", "Pine forest"]
		.iter()
		.enumerate()
	{
		choices.push((14 + i as i32, label.to_string()));
	}
	for (i, base) in [0, 1, 2, 5, 6, 7, 12].into_iter().enumerate() {
		let row = catalog.source(b"TERR").row(b"TERR", base);
		let (at, _) = crate::catalog::names(b"TERR", row);
		let name = crate::catalog::string(row, at + 149, 32);
		let ground = &choices[base].1;
		let label = if name.trim().is_empty() || &name == ground || name == format!("LM {ground}") {
			format!("Landmark · {ground}")
		} else {
			format!("{name} · Landmark · {ground}")
		};
		choices.push((17 + i as i32, label));
	}
	choices
}

fn next_seed() -> i32 {
	(SystemTime::now()
		.duration_since(UNIX_EPOCH)
		.unwrap_or_default()
		.as_nanos() as i32)
		& i32::MAX
}

impl Task {
	pub fn creates(self) -> bool {
		matches!(self, Self::Generate | Self::Blank)
	}
	pub fn title(self) -> &'static str {
		match self {
			Self::Paint(brush) => tiles::title(brush.kind),
			Self::Tile(_) => "Tile properties",
			Self::Active(_) => "Active player",
			Self::Overview(_) => "Minimap owner",
			Self::Place(Placement::City(_), ..) => "Place a city",
			Self::Place(Placement::Unit(_), ..) => "Place units",
			Self::Place(Placement::Start, ..) => "Starting location",
			Self::Place(Placement::Structure(_), ..) => "Place a structure",
			Self::Assign(_) => "Change owner",
			Self::Generate => "Generate map",
			Self::Blank => "Create blank map",
			Self::Configure => "Map settings",
			Self::Crop => "Crop map",
			Self::Redistribute(Distribution::Starts) => "Redistribute starts",
			Self::Redistribute(Distribution::Resources) => "Redistribute resources",
			Self::Redistribute(Distribution::Huts) => "Redistribute goody huts",
			Self::Redistribute(Distribution::Grass) => "Redistribute bonus grassland",
		}
	}
	pub fn accept(self) -> &'static str {
		match self {
			Self::Paint(_) => "Use brush",
			Self::Tile(_) | Self::Overview(_) | Self::Active(_) | Self::Assign(_) => "OK",
			Self::Place(_, _, Some(_)) => "Place",
			Self::Place(_, _, None) => "Use brush",
			Self::Generate => "Generate",
			Self::Blank => "Create blank map",
			Self::Configure => "OK",
			Self::Crop => "Crop",
			Self::Redistribute(_) => "Redistribute",
		}
	}
	pub fn fields(self, catalog: &Catalog<'_>) -> Vec<Setting> {
		use Key::*;
		let setup = Setup::from(catalog);
		let mut fields = Parameters::default();
		if let Self::Paint(brush) = self {
			tiles::brush_fields(&mut fields, catalog, brush);
		} else if let Self::Tile(i) = self {
			tiles::fields(&mut fields, catalog, i);
		} else if let Self::Overview(owner) = self {
			fields.group("Highlight on the minimap");
			fields.choose(
				Holder,
				"Owner",
				owner.key(),
				objects::owners(catalog, true, true),
			);
			fields.hint("White marks this owner’s cities, units, structures, camps, and starts. Their territory appears in team color.");
		} else if let Self::Active(owner) = self {
			fields.group("Ownership");
			fields.choose(
				Holder,
				"Owner",
				owner.key(),
				objects::owners(catalog, true, true),
			);
			fields.hint("A player slot follows whoever takes that seat. A civilization keeps its objects only if it joins the game. Barbarians can own units and camps.");
		} else if let Self::Assign(target) = self {
			let items = target.objects(catalog.data);
			let owner = items[0].owner(catalog.data);
			let any = items.iter().all(|o| o.tag == b"SLOC");
			let tribes = items.iter().all(|o| o.tag == b"UNIT");
			fields.group("Ownership");
			fields.choose(
				Holder,
				"New owner",
				owner.key(),
				objects::owners(catalog, any, tribes),
			);
			if items.iter().any(|o| o.tag == b"SLOC") {
				fields.hint(START_HINT);
			}
		} else if let Self::Place(placement, owner, tile) = self {
			fields.group("Placement");
			match placement {
				Placement::City(level) => {
					let rules = catalog.source(b"RULE").row(b"RULE", 0);
					let sizes = (0..3)
						.map(|i| (i, crate::catalog::string(rules, i as usize * 32, 32)))
						.collect();
					fields.choose(CitySize, "City size", level, sizes);
					fields.hint(
						"Cities assigned to a player slot receive a name when the game starts.",
					);
				}
				Placement::Unit(spec) => {
					let choices = match tile {
						Some(i) => objects::unit_choices(catalog, i),
						None => catalog.choices(b"PRTO"),
					};
					let mut kind = spec.prototype as i32;
					let mut strategy = spec.strategy;
					if !choices.iter().any(|p| p.0 == kind) {
						kind = choices.first().map_or(-1, |p| p.0);
						strategy = -1;
					}
					fields.choose(Prototype, "Unit type", kind, choices);
					fields.hint(
						"Ships can start on water or in cities. Aircraft can start on any tile.",
					);
					fields.choose(
						Experience,
						"Experience",
						spec.experience,
						catalog.choices(b"EXPR"),
					);
					fields.number(Count, "Units per tile", spec.count as i32, 1..=1000);
					fields.choose(
						Strategy,
						"AI strategy",
						strategy,
						super::placed::strategies(catalog, kind, spec.king),
					);
					fields.toggle(King, "Use civilization-specific king", spec.king);
					fields
						.hint("The owner’s king replaces the selected unit type when play begins.");
				}
				Placement::Start => {}
				Placement::Structure(kind) => {
					let choices = objects::structure_choices(catalog, tile);
					let selected = if choices.iter().any(|p| p.0 == kind) {
						kind
					} else {
						choices[0].0
					};
					fields.choose(Structure, "Structure", selected, choices);
				}
			}
			let choices = objects::owners(
				catalog,
				placement == Placement::Start,
				matches!(placement, Placement::Unit(_)),
			);
			let value = if choices.iter().any(|(id, _)| *id == owner.key()) {
				owner.key()
			} else {
				Owner::FIRST.key()
			};
			fields.choose(Holder, "Owner", value, choices);
			if placement == Placement::Start {
				fields.hint(START_HINT);
			}
		} else if let Self::Redistribute(what) = self {
			fields.group("Placement");
			fields.number(Seed, "Random seed", next_seed(), i32::MIN..=i32::MAX);
			fields.hint(match what {
				Distribution::Starts => {
					"New starts are unassigned. Civilization and player settings stay unchanged."
				}
				Distribution::Huts => {
					"This replaces all goody huts and keeps existing cities, units, and starting locations."
				}
				Distribution::Resources => {
					"This replaces all resources using the scenario’s terrain and resource rules."
				}
				Distribution::Grass => {
					"This replaces bonus shields on grassland and keeps existing resources."
				}
			});
			if what == Distribution::Starts {
				fields.number(Count, "Starting locations", catalog.slots() as i32, 1..=31);
				fields.hint("The game will place as many starts as the available land allows.");
			}
		} else if self == Self::Crop {
			fields.group("Area to keep");
			fields.number(Left, "First column (X)", 0, 0..=setup.grid.width - 16);
			fields.hint(
				"All four boundaries must be even. Objects outside the crop will be removed.",
			);
			fields.number(Right, "End column", setup.grid.width, 16..=setup.grid.width);
			fields.hint("The end column and row are excluded. The map must be at least 16 × 16.");
			fields.number(Top, "First row (Y)", 0, 0..=setup.grid.height - 16);
			fields.number(Bottom, "End row", setup.grid.height, 16..=setup.grid.height);
		} else {
			fields.group("World size");
			fields.choose(Size, "Preset", setup.size, catalog.choices(b"WSIZ"));
			if self.creates() {
				if catalog.data.has(b"WMAP") {
					fields.hint(
						"This replaces the map and all its cities, units, and starting locations.",
					);
				}
				fields.number(Width, "Width", setup.grid.width, 16..=362);
				fields.number(Height, "Height", setup.grid.height, 16..=362);
				fields.hint(
					"Width and height must be even. Each row has half as many tiles as the width.",
				);
			} else {
				fields.hint(format!(
					"The map stays {} × {} when you change the preset.",
					setup.grid.width, setup.grid.height
				));
			}
			if !catalog.data.has(b"LEAD") {
				fields.number(Players, "Player slots", setup.players, 1..=31);
			} else {
				fields.hint(format!(
					"Change the number of custom player slots ({}) in Scenario properties.",
					catalog.slots()
				));
			}
			fields.number(
				Distance,
				"Distance between civilizations",
				setup.distance,
				0..=362,
			);
			if self == Self::Blank {
				fields.group("Base terrain");
				fields.choose(Base, "Fill the map with", 13, terrain_choices(catalog));
				fields.toggle(Scatter, "Randomize bonus grassland", true);
			}
			if self == Self::Generate {
				fields.group("Geography");
				fields.choose(
					Land,
					"Land form",
					setup.land,
					options(0, &["Archipelago", "Continents", "Pangaea", "Random"]),
				);
				fields.choose(
					Water,
					"Ocean coverage",
					setup.water,
					options(0, &["80%", "70%", "60%", "Random"]),
				);
				fields.choose(
					Climate,
					"Climate",
					setup.climate,
					options(0, &["Arid", "Normal", "Wet", "Random"]),
				);
				fields.choose(
					Temperature,
					"Temperature",
					setup.temperature,
					options(0, &["Cool", "Temperate", "Warm", "Random"]),
				);
				fields.choose(
					Age,
					"Age",
					setup.age,
					options(
						0,
						&[
							"3 billion years",
							"4 billion years",
							"5 billion years",
							"Random",
						],
					),
				);
			}
			fields.group("Map options");
			fields.choose(
				Barbarians,
				"Barbarian activity",
				setup.barbarians,
				options(
					-1,
					&[
						"None",
						"Sedentary",
						"Roaming",
						"Restless",
						"Raging",
						"Random",
					],
				),
			);
			fields.toggle(Ice, "Polar ice caps", setup.grid.wrap & 4 != 0);
			fields.toggle(WrapX, "Wrap east to west", setup.grid.wrap & 1 != 0);
			fields.toggle(WrapY, "Wrap north to south", setup.grid.wrap & 2 != 0);
			fields.hint("Vertical wrapping hides polar ice.");
			fields.number(
				Seed,
				"World seed",
				if self.creates() {
					next_seed()
				} else {
					setup.seed
				},
				i32::MIN..=i32::MAX,
			);
			if self.creates() {
				let old = if catalog.data.has(b"WMAP") {
					format!(" The current map uses {}.", setup.seed)
				} else {
					String::new()
				};
				fields.hint(format!(
					"Use the same seed and settings to repeat a map.{old}"
				));
			} else {
				fields.hint("Changing the seed here keeps the existing terrain.");
				fields.toggle(
					RandomizeResources,
					"Randomize resources when starting a new game",
					crate::scenario::randomize_resources(catalog.data),
				);
				fields.hint("Each game replaces all resources. The editor keeps the stored layout. Requires Eighty Shields (BIQ 13.02).");
			}
		}
		fields.fields
	}

	pub fn apply(self, root: &Path, catalog: &Catalog<'_>, fields: &[Setting]) -> Result<Outcome> {
		use Key::*;
		let answers = Answers(fields);
		let int = |k| answers.int(k);
		let owner = || Owner::from_key(int(Holder));
		match self {
			Self::Paint(brush) => tiles::brush(brush, &answers).map(Outcome::Paint),
			Self::Tile(i) => tiles::apply(root, catalog, i, &answers).map(Outcome::Document),
			Self::Active(_) => Ok(Outcome::Active(owner())),
			Self::Overview(_) => Ok(Outcome::Overview(owner())),
			Self::Assign(target) => {
				objects::reassign(catalog, target, owner()).map(Outcome::Document)
			}
			Self::Place(choice, _, tile) => {
				let placement = match choice {
					Placement::Start => Placement::Start,
					Placement::City(_) => Placement::City(int(CitySize)),
					Placement::Structure(_) => Placement::Structure(int(Structure)),
					Placement::Unit(_) => Placement::Unit(UnitSpec {
						prototype: int(Prototype) as usize,
						experience: int(Experience),
						strategy: int(Strategy),
						king: answers.on(King),
						count: int(Count) as usize,
					}),
				};
				if let Some(tile) = tile {
					objects::place(catalog, tile, owner(), placement).map(Outcome::Document)
				} else {
					Ok(Outcome::Brush(placement, owner()))
				}
			}
			_ => self
				.apply_world(root, catalog, fields)
				.map(Outcome::Document),
		}
	}

	fn apply_world(self, root: &Path, catalog: &Catalog<'_>, fields: &[Setting]) -> Result<Biq> {
		use Key::*;
		let answers = Answers(fields);
		let int = |k| answers.int(k);
		let data = catalog.data;
		match self {
			Self::Paint(_)
			| Self::Tile(_)
			| Self::Place(..)
			| Self::Overview(..)
			| Self::Active(..)
			| Self::Assign(..) => unreachable!(),
			Self::Crop => generation::crop(
				root,
				data,
				catalog.source(b"GOOD").rows(b"GOOD").len(),
				[int(Left), int(Top), int(Right), int(Bottom)],
			),
			Self::Redistribute(what) => generation::redistribute(
				root,
				data,
				what,
				int(Seed),
				answers.get(Count).map_or(0, Value::int),
			),
			Self::Generate | Self::Blank | Self::Configure => {
				let mut s = Setup::from(catalog);
				s.size = int(Size);
				s.seed = int(Seed);
				s.distance = int(Distance);
				s.barbarians = int(Barbarians);
				s.players = answers
					.get(Players)
					.map_or(catalog.slots() as i32, Value::int);
				ensure!(
					s.players as usize <= catalog.civilizations().len(),
					"Choose no more players than there are civilizations."
				);
				crate::scenario::validate_capacity(data, s.players as usize)?;
				s.grid.wrap = (s.grid.wrap & !7) | int(WrapX) | int(WrapY) << 1 | int(Ice) << 2;
				if self == Self::Configure {
					let mut result = generation::configure(root, data, s)?;
					crate::scenario::set_randomize_resources(
						&mut result,
						answers.on(RandomizeResources),
					);
					let resolved = crate::transfer::resolved(&result, catalog.defaults);
					layout::validate_objects(&resolved)?;
					return Ok(result);
				}
				s.grid = Grid {
					width: int(Width),
					height: int(Height),
					..s.grid
				};
				if self == Self::Blank {
					s.scatter_grass = answers.on(Scatter);
					return s.create(root, data, Some(int(Base)));
				}
				s.climate = int(Climate);
				s.temperature = int(Temperature);
				s.land = int(Land);
				s.water = int(Water);
				s.age = int(Age);
				s.create(root, data, None)
			}
		}
	}
}
pub fn preset(catalog: &Catalog<'_>, size: i32) -> [(Key, i32); 4] {
	let r = catalog.source(b"WSIZ").row(b"WSIZ", size as usize);
	[
		(Key::Width, number(r, 76)),
		(Key::Height, number(r, 64)),
		(Key::Distance, number(r, 68)),
		(Key::Players, number(r, 72)),
	]
}

pub enum Outcome {
	Paint(PaintBrush),
	Active(Owner),
	Overview(Owner),
	Brush(Placement, Owner),
	Document(Biq),
}
