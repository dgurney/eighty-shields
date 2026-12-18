use crate::{
	art::{Art, Sprite},
	biq::{self, CityId, CityProperties, Owner},
	document::Document,
	objects::Object,
	terrain::Terrain,
};
use anyhow::{Context, Result, ensure};
use civ3_engine::state::EngineState;
use civ3_game::{
	biq::building::Building,
	map::Tile,
	player::Leader,
	scenario::Scenario,
	state::{Cx, GameState},
	testing::{Headless, files},
};
use civ3_io::{cp1252::to_utf8, vfs};
use std::{fs, path::Path, rc::Rc};

pub struct OwnerChoice {
	pub value: Owner,
	pub label: String,
	pub color: u32,
	sprites: [Sprite; 4],
}
pub struct CityRules {
	pub owners: Vec<OwnerChoice>,
	pub buildings: Vec<String>,
	pub palace: Option<i32>,
	pub wall_buildings: Vec<i32>,
	limits: [i32; 3],
	pub level_names: [String; 3],
	border_factor: i32,
}
impl CityRules {
	pub fn owner(&self, value: Owner) -> &OwnerChoice {
		self.owners.iter().find(|o| o.value == value).unwrap()
	}
	pub fn matching_owners(&self, kind: i32, query: &str) -> Vec<&OwnerChoice> {
		let query = query.trim().to_lowercase();
		let mut owners: Vec<_> = self
			.owners
			.iter()
			.filter(|o| o.value.kind == kind && o.label.to_lowercase().contains(&query))
			.collect();
		if kind == 2 {
			owners.sort_by_key(|o| o.label.to_lowercase());
		}
		owners
	}
	pub fn level(&self, size: i32) -> i32 {
		if size > self.limits[1] {
			2
		} else if size > self.limits[0] {
			1
		} else {
			0
		}
	}
	pub fn border(&self, culture: i32) -> i32 {
		border_level(culture, self.border_factor)
	}
	pub fn set_capital(&self, c: &mut CityProperties, capital: bool) {
		c.capital = capital;
		if let Some(id) = self.palace {
			self.set_building(c, id, capital);
		}
	}
	pub fn set_building(&self, c: &mut CityProperties, id: i32, on: bool) {
		c.set_building(id, on);
		if self.wall_buildings.contains(&id) {
			c.walls = self
				.wall_buildings
				.iter()
				.any(|id| c.buildings.contains(id));
		}
	}
	pub fn sprite(&self, c: &CityProperties) -> &Sprite {
		let level = self.level(c.size);
		let column = if level == 0 && c.walls {
			3
		} else {
			level as usize
		};
		&self.owner(c.owner).sprites[column]
	}
	fn preview(&self, id: CityId, c: CityProperties) -> City {
		let owner = self.owner(c.owner);
		City {
			id,
			owner: owner.label.clone(),
			size: c.size,
			capital: c.capital,
			color: owner.color,
			sprite: self.sprite(&c).clone(),
			buildings: c
				.buildings
				.iter()
				.filter_map(|&id| self.buildings.get(id as usize).cloned())
				.collect(),
		}
	}
}

pub struct City {
	pub id: CityId,
	pub size: i32,
	pub capital: bool,
	pub owner: String,
	pub color: u32,
	pub sprite: Sprite,
	pub buildings: Vec<String>,
}
pub struct Unit {
	pub id: usize,
	pub name: String,
	pub owner: String,
	pub color: u32,
	pub sprite: Option<Sprite>,
	pub experience: String,
}
pub struct Start {
	pub object: Object,
	pub owner: String,
	pub color: Option<u32>,
}
#[derive(Default)]
pub struct Cell {
	pub name: String,
	pub resource: Option<String>,
	pub missing_icon: bool,
	pub items: Vec<String>,
	pub city: Option<CityId>,
	pub units: Vec<Unit>,
	pub start: Option<Start>,
	pub structure: Option<Object>,
	pub vp: bool,
}
impl Cell {
	pub fn start_object(&self) -> Option<Object> {
		self.start.as_ref().map(|start| start.object)
	}

	pub fn selected_start_color(&self, selected: Option<Object>) -> Option<u32> {
		self.start
			.as_ref()
			.filter(|s| Some(s.object) == selected)?
			.color
	}
}
pub struct ScenarioView {
	pub overview: crate::territory::Overview,
	pub document: Document,
	pub defaults: biq::Biq,
	pub gallery: std::cell::OnceCell<crate::gallery::Gallery>,
	pub world: Option<World>,
	pub version: String,
	pub civs: usize,
}
#[derive(Clone)]
pub struct World {
	pub width: i32,
	pub height: i32,
	pub cities: Rc<Vec<City>>,
	pub city_tiles: Rc<Vec<(usize, CityId)>>,
	pub rules: Rc<CityRules>,
	pub units: usize,
	pub cells: Rc<Vec<Cell>>,
	pub terrain: Rc<Terrain>,
	pub territory: Rc<crate::territory::Territory>,
}
impl World {
	pub fn city(&self, cell: &Cell) -> Option<&City> {
		cell.city.map(|id| &self.cities[id.0])
	}
	pub fn index(&self, x: i32, y: i32) -> Option<usize> {
		((0..self.width).contains(&x) && (0..self.height).contains(&y) && (x + y) % 2 == 0)
			.then(|| ((y * self.width + x) / 2) as usize)
	}
	pub fn coords(&self, i: usize) -> (i32, i32) {
		let y = 2 * i as i32 / self.width;
		((2 * i as i32) % self.width + y % 2, y)
	}
	pub fn center(&self, i: usize) -> (f32, f32) {
		let (x, y) = self.coords(i);
		(x as f32 * 64. + 64., y as f32 * 32. + 32.)
	}
}
impl ScenarioView {
	pub fn save(&mut self, root: &Path, path: &Path) -> Result<()> {
		ensure!(
			!crate::transfer::partial_rules(self.document.data()),
			"This scenario is missing rule categories. Open Edit rules and choose Apply to complete them before saving."
		);
		if self.document.dirty() {
			crate::roster::validate(self.document.data())?;
		}
		let path = self.document.destination(path)?;
		// Artwork can depend on the scenario folder and the file stem.
		let preview = (path != self.document.path())
			.then(|| self.preview_at(root, self.document.data(), &path))
			.transpose()?;
		self.document.save_to(path)?;
		if let Some(mut updated) = preview {
			std::mem::swap(&mut self.document, &mut updated.document);
			*self = updated;
		}
		Ok(())
	}
	fn preview(&self, root: &Path, draft: &biq::Biq) -> Result<Self> {
		self.preview_at(root, draft, self.document.path())
	}
	fn preview_at(&self, root: &Path, draft: &biq::Biq, path: &Path) -> Result<Self> {
		let mut document = Document::new(draft.clone());
		document.set_preview_path(path);
		let mut next =
			std::panic::catch_unwind(|| Self::resolve(root, document)).map_err(|_| {
				anyhow::anyhow!(
					"The game could not load these changes. Check the scenario data and artwork."
				)
			})??;
		next.overview = self.overview;
		next.overview
			.reconcile(self.document.data(), draft, &self.defaults);
		Ok(next)
	}
	pub fn apply(&mut self, root: &Path, draft: biq::Biq) -> Result<()> {
		if &draft == self.document.data() {
			return Ok(());
		}
		let mut updated = self.preview(root, &draft)?;
		self.document.commit(draft);
		std::mem::swap(&mut self.document, &mut updated.document);
		*self = updated;
		Ok(())
	}
	pub fn history(&mut self, root: &Path, redo: bool) -> Result<()> {
		let current = self.document.history_position();
		self.restore(root, if redo { current + 1 } else { current - 1 })
	}
	pub fn restore(&mut self, root: &Path, position: usize) -> Result<()> {
		let current = self.document.history_position();
		if position == current {
			return Ok(());
		}
		// Reverting several applications of a dialog should load only the
		// destination, and leave the document intact if that preview fails.
		let mut updated = self.preview(root, self.document.history_state(position))?;
		for _ in position..current {
			self.document.undo();
		}
		for _ in current..position {
			self.document.redo();
		}
		std::mem::swap(&mut self.document, &mut updated.document);
		*self = updated;
		Ok(())
	}

	pub fn fresh(root: &Path, compressed: bool) -> Result<Self> {
		use civ3_game::biq::game_rules::ScenarioGameInfo;
		let game = new_record(root, |file| {
			let rules = vfs::resolve(b"conquests.biq").context("Cannot find Conquests rules")?;
			let defaults = biq::Biq::read(&fs::read(rules)?)?;
			let mut info = ScenarioGameInfo::new();
			let count = defaults.rows(b"RACE").len() - 1;
			info.set_playable_civ_count(count as u32);
			info.playable_civs = Some((1..=count as i32).collect());
			info.write(file);
			Ok(())
		})?;
		Self::resolve(root, Document::new(biq::Biq::blank(game, compressed)))
	}

	pub fn refresh_cities(&mut self) {
		if let Some(world) = &mut self.world {
			world.territory = Rc::new(crate::territory::Territory::new(
				self.document.data(),
				&world.rules,
			));
			world.cities = Rc::new(
				(0..self.document.data().city_count())
					.map(|i| {
						let id = CityId(i);
						world.rules.preview(id, self.document.data().city(id))
					})
					.collect(),
			);
		}
	}
	pub fn load(root: &Path, path: &Path) -> Result<Self> {
		Self::resolve(root, Document::read_source(root, path)?)
	}
	fn resolve(root: &Path, document: Document) -> Result<Self> {
		let (defaults, world, version, civs) =
			with_scenario(root, document.data(), document.path(), |cx, defaults, _| {
				let scenario = &cx.gs.scenario;
				let version = format!("{}.{:02}", scenario.version.major, scenario.version.minor);
				let civs = (scenario.civilization_count - 1).max(0) as usize;
				let cities = scenario.cities.as_deref().unwrap_or_default();
				ensure!(
					cities.len() == document.data().city_count(),
					"City list differs from the scenario"
				);
				for (i, c) in cities.iter().enumerate() {
					let city = document.data().city(CityId(i));
					let name = city.name;
					ensure!(
						name.text() == to_utf8(c.name.view())
							&& name.automatic() == (c.use_auto_name != 0)
							&& city.buildings == c.buildings.as_deref().unwrap_or_default()
							&& (city.owner.kind, city.owner.id, city.size, city.culture)
								== (c.owner_type, c.owner, c.size, c.culture)
							&& (city.walls, city.capital) == (c.has_walls != 0, c.has_palace != 0)
							&& (city.city_level, city.border_level)
								== (c.city_level, c.border_level),
						"Cannot match city {} to its BIQ record",
						i + 1
					);
				}
				let world = if scenario.map.tile_count == 0 {
					None
				} else {
					Some(World::resolve(
						cx,
						&crate::catalog::Catalog {
							data: document.data(),
							defaults: &defaults,
						},
					)?)
				};
				Ok((defaults, world, version, civs))
			})?;
		let mut view = Self {
			overview: Default::default(),
			gallery: Default::default(),
			document,
			defaults,
			world,
			version,
			civs,
		};
		view.refresh_cities();
		Ok(view)
	}
}
impl World {
	fn resolve(cx: Cx<'_>, catalog: &crate::catalog::Catalog<'_>) -> Result<Self> {
		let scenario = &cx.gs.scenario;
		let (width, height) = (scenario.map.width, scenario.map.height);
		let tile_count = scenario.map.tile_count as usize;
		ensure!(
			width * height == tile_count as i32 * 2,
			"Inconsistent map dimensions"
		);
		let mut cells: Vec<Cell> = (0..tile_count)
			.map(|i| {
				let tile = &cx.gs.tiles[scenario.map.tile_unchecked(i as i32)];
				let terrain = |id: i32| scenario.terrains.as_ref().and_then(|v| v.get(id as usize));
				let mut name = terrain(tile.terrain_type())
					.map(|r| to_utf8(r.name()))
					.unwrap_or_default();
				let resource = scenario
					.resources
					.as_ref()
					.and_then(|v| v.get(tile.resource as usize))
					.map(|r| to_utf8(r.name.view()));
				let mut items = Vec::new();
				for (bit, name) in [
					(Tile::ROAD, "Road"),
					(Tile::RAILROAD, "Railroad"),
					(Tile::IRRIGATION, "Irrigation"),
					(Tile::MINE, "Mine"),
					(Tile::FORTRESS, "Fortress"),
					(Tile::BARRICADE, "Barricade"),
					(Tile::GOODY_HUT, "Tribal village"),
					(Tile::POLLUTION, "Pollution"),
					(Tile::AIRFIELD, "Airfield"),
					(Tile::RADAR, "Radar tower"),
					(Tile::OUTPOST, "Outpost"),
					(Tile::CRATERS, "Craters"),
				] {
					if tile.base_get_overlays() & bit != 0 {
						items.push(name.into());
					}
				}
				if tile.has_barbarian_camp(0) {
					let owner = Owner {
						kind: 1,
						id: crate::layout::short(catalog.data.row(b"TILE", i), 14) as i32,
					};
					items.push(format!("Camp · {}", owner.label(catalog)));
				}
				if tile.has_bonus_shield() && tile.terrain_type() == Tile::GRASSLAND {
					items.push("Bonus shield".into());
				}
				if tile.is_snowy_mountain() {
					items.push("Snow".into());
				}
				if tile.is_evergreen_forest() {
					items.push("Evergreen".into());
				}
				if tile.features() & Tile::INITIALLY_REVEALED != 0 {
					items.push("Revealed".into());
				}
				if tile.ruins() != 0 {
					items.push("Ruins".into());
				}
				if crate::paint::Overlay::River.present(catalog.data.row(b"TILE", i)) {
					items.push("River".into())
				}
				if tile.is_landmark() != 0 {
					let landmark = terrain(tile.terrain_type())
						.map(|r| to_utf8(r.landmark_name()))
						.unwrap_or_default();
					if !landmark.trim().is_empty() && landmark != name {
						items.push(format!("Landmark · {name}"));
						name = landmark;
					} else {
						items.push("Landmark".into());
					}
				}
				if tile.terrain_type() == Tile::FOREST
					&& let Some(base) = terrain(tile.base_terrain())
				{
					items.push(format!("Ground · {}", to_utf8(base.name())));
				}
				Cell {
					name,
					resource,
					items,
					vp: tile.has_victory_location(),
					..Default::default()
				}
			})
			.collect();
		let index = |x: i32, y: i32| {
			((0..width).contains(&x) && (0..height).contains(&y))
				.then(|| ((y * width + x) / 2) as usize)
		};
		let races = scenario
			.civilizations
			.as_deref()
			.unwrap_or_default()
			.iter()
			.map(|r| (to_utf8(r.name.view()), r.default_colour, r.culture_group))
			.collect::<Vec<_>>();
		let leaders = scenario.leaders.clone().unwrap_or_default();
		let city_list = scenario.cities.clone().unwrap_or_default();
		let unit_list = scenario.units.clone().unwrap_or_default();
		let eras = scenario.era_count;
		let limits = scenario.rules.city_level_max_size;
		let level_names = scenario
			.rules
			.city_level_names
			.each_ref()
			.map(|name| to_utf8(name.view()));
		let border_factor = scenario.rules.border_factor;
		let definitions = scenario.buildings.as_deref().unwrap_or_default();
		let palace = definitions
			.iter()
			.position(|b| b.flags & Building::CENTER_OF_EMPIRE != 0)
			.map(|id| id as i32);
		let wall_buildings = definitions
			.iter()
			.enumerate()
			.filter(|(_, b)| b.bombard_defence > 0)
			.map(|(i, _)| i as i32)
			.collect();
		let buildings = definitions.iter().map(|b| to_utf8(b.name.view())).collect();
		// The expanded roster adds civilization IDs. Slot zero is still
		// reserved for barbarians in the game's fixed player array.
		let slots = if leaders.is_empty() {
			scenario.map.civ_count
		} else {
			scenario.leader_count
		}
		.min(Leader::COUNT as i32 - 1);
		let mut structures = vec![None; tile_count];
		for (id, c) in scenario.colonies.iter().flatten().enumerate() {
			if let Some(i) = index(c.x, c.y) {
				structures[i] = Some(c.improvement);
				cells[i].structure = Some(Object { tag: b"CLNY", id });
				cells[i]
					.items
					.retain(|name| name != crate::objects::structure_name(c.improvement));
			}
		}
		let starts = scenario.start_locations.clone().unwrap_or_default();
		let mut art = Art::new(cx);
		let owner = |ty: i32, id: i32| {
			let leader = match ty {
				3 => leaders.get(id as usize),
				2 => leaders.iter().find(|p| p.civ == id),
				_ => None,
			};
			let race = match ty {
				1 => 0,
				2 => id,
				3 => leader.map_or(-1, |p| p.civ),
				_ => -1,
			};
			let r = races.get(race as usize);
			let name = Owner { kind: ty, id }.label(catalog);
			let team = leader
				.filter(|p| p.custom_civ_data != 0 && p.color >= 0)
				.map(|p| p.color)
				.unwrap_or_else(|| r.map_or(if ty == 3 { id + 1 } else { 0 }, |r| r.1));
			let era = leader
				.map_or(0, |p| p.initial_era)
				.clamp(0, (eras - 1).max(0));
			(name, team, era, r.map_or(1, |r| r.2))
		};
		let colors = art.colors();
		let color = |k: i32| colors.get(k as usize).copied().unwrap_or(0xd0c8aa);
		for (id, start) in starts.into_iter().enumerate() {
			if let Some(i) = index(start.x, start.y) {
				let value = Owner {
					kind: start.owner_type,
					id: start.owner,
				};
				let (name, team, _, _) = owner(value.kind, value.id);
				cells[i].start = Some(Start {
					object: Object { tag: b"SLOC", id },
					owner: name,
					color: value.civilization(catalog).map(|_| color(team)),
				});
			}
		}
		let mut owners: Vec<OwnerChoice> = Vec::new();
		let choices = (1..races.len() as i32)
			.map(|id| Owner { kind: 2, id })
			.chain((0..slots).map(|id| Owner { kind: 3, id }))
			.chain(city_list.iter().map(|c| Owner {
				kind: c.owner_type,
				id: c.owner,
			}));
		for value in choices {
			if owners.iter().any(|o| o.value == value) {
				continue;
			}
			let (name, team, era, group) = owner(value.kind, value.id);
			let label = name;
			let mut sprite = |level| art.city(group, era.min(3), level);
			let town = sprite(0)?;
			let walled = sprite(3).unwrap_or_else(|_| town.clone());
			owners.push(OwnerChoice {
				value,
				label,
				color: color(team),
				sprites: [town, sprite(1)?, sprite(2)?, walled],
			});
		}
		let rules = Rc::new(CityRules {
			owners,
			buildings,
			palace,
			wall_buildings,
			limits,
			level_names,
			border_factor,
		});
		for (id, c) in city_list.iter().enumerate() {
			if let Some(i) = index(c.x, c.y) {
				cells[i].city = Some(CityId(id));
			}
		}
		for (id, u) in unit_list.iter().enumerate() {
			let Some(i) = index(u.x, u.y) else { continue };
			let (owner, team, era, _) = owner(u.owner_type, u.owner);
			let kind = crate::objects::unit_type(
				catalog,
				Owner {
					kind: u.owner_type,
					id: u.owner,
				},
				u.unit_type as usize,
				u.use_civ_king != 0,
			)
			.map_or(u.unit_type, |id| id as i32);
			let Some(proto) = art
				.cx
				.gs
				.scenario
				.unit_types
				.as_ref()
				.and_then(|v| v.get(kind as usize))
			else {
				continue;
			};
			let name = crate::objects::unit_name(catalog, id);
			let icon = proto.icon;
			let experience = art
				.cx
				.gs
				.scenario
				.experience
				.as_ref()
				.and_then(|v| v.get(u.experience as usize))
				.map(|r| to_utf8(r.name.view()))
				.unwrap_or_default();
			let sprite = art.unit(kind, era, team, icon);
			cells[i].units.push(Unit {
				id,
				name,
				owner,
				color: color(team),
				sprite,
				experience,
			});
		}

		let units = cells.iter().map(|c| c.units.len()).sum::<usize>();
		let terrain = Terrain::load(&mut art, &mut cells, &structures)?;
		Ok(Self {
			width,
			height,
			rules,
			cities: Default::default(),
			city_tiles: Rc::new(
				cells
					.iter()
					.enumerate()
					.filter_map(|(i, c)| Some((i, c.city?)))
					.collect(),
			),
			units,
			cells: Rc::new(cells),
			terrain: Rc::new(terrain),
			territory: Default::default(),
		})
	}
}

pub fn border_level(culture: i32, factor: i32) -> i32 {
	let mut level = 1;
	let mut threshold = factor;
	while level < 6 && culture >= threshold {
		level += 1;
		threshold = threshold.wrapping_mul(factor);
	}
	level
}

// Use the game's constructors and record writers only for new records.
// Existing records can include padding and version-specific overrides.
pub fn new_record(
	root: &Path,
	write: impl FnOnce(&mut civ3_base::crt::CrtFile) -> Result<()>,
) -> Result<Vec<u8>> {
	use civ3_base::crt::streams::{fclose, fopen};
	let overlay = tempfile::tempdir()?;
	let dir = overlay.path().join("Conquests");
	fs::create_dir(&dir)?;
	let _files = files(root, Some(overlay.path()));
	let mut file = fopen(b"record.bin", b"wb").context("Cannot create scenario record")?;
	write(&mut file)?;
	ensure!(fclose(file) == 0, "Could not write scenario record");
	let mut bytes = fs::read(dir.join("record.bin"))?;
	bytes.drain(..4);
	Ok(bytes)
}

pub fn with_scenario<T>(
	root: &Path,
	data: &biq::Biq,
	source_path: &Path,
	run: impl FnOnce(Cx<'_>, biq::Biq, &Path) -> Result<T>,
) -> Result<T> {
	// Keep all engine writes in an overlay, including temporary files made by
	// the game when generating terrain.
	let overlay = tempfile::tempdir()?;
	let dir = overlay.path().join("Conquests");
	fs::create_dir(&dir)?;
	let _files = files(root, Some(overlay.path()));
	let path = vfs::resolve(b"conquests.biq").context("Cannot find Conquests rules")?;
	let defaults = biq::Biq::read(&fs::read(path)?)?;
	fs::write(dir.join("defaults.biq"), defaults.bytes())?;
	fs::write(dir.join("input.biq"), data.bytes())?;
	let mut es = EngineState::new();
	civ3_engine::text::text_fields::text_reader_global_init(&mut es);
	civ3_engine::text::text_fields::text_buffer_init(&mut es);
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	Scenario::construct(&mut cx);
	// Only rules and GAME can be inherited. The higher-level game loader
	// also moves the first human player to slot zero.
	let defaults_mask = [u32::MAX, 0, 1, 0, 0];
	ensure!(
		Scenario::load(&mut cx, b"defaults.biq", &defaults_mask) == 0,
		"Failed to load Conquests rules"
	);
	let mut source = vfs::game_path(source_path).unwrap_or_else(|| b"input.biq".to_vec());
	// The scenario resolver finds sibling search folders by looking for a
	// backslash. The virtual filesystem needs the leading slash on Unix.
	for separator in source.iter_mut().skip(1) {
		if *separator == b'/' {
			*separator = b'\\';
		}
	}
	cx.gs.scenario.set_scenario_folder(&source);
	let r = Scenario::load(&mut cx, b"input.biq", &[u32::MAX; 5]);
	ensure!(r == 0, "Scenario loader returned {r}");
	run(cx, defaults, &dir)
}
