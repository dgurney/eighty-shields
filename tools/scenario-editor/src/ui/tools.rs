use super::*;
use crate::{
	biq::{Biq, Owner},
	catalog::{Catalog, string},
	objects::{self, Object, Placement, Target, UnitSpec},
};
use anyhow::Result;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) enum Pane {
	#[default]
	Map,
	Mini,
	Inspector,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Mode {
	Select,
	Paint(Brush),
	Place(Placement),
	Move(Target),
}
#[derive(Clone, Copy)]
pub(crate) enum Command {
	Select,
	Paint(Kind),
	Diameter(i32),
	SelectAll,
	Cut,
	Copy,
	CutStack,
	CopyStack,
	ChooseUnit,
	Paste,
	Fill,
	ConfirmPaint,
	Clear,
	Tile,
	Active,
	Place(Placement, bool),
	Edit(Object),
	Move(Target),
	Delete(Target),
	RemoveOverlay(Option<Overlay>),
	RemoveResource,
	Camp,
}
pub(crate) const CITY: Placement = Placement::City(0);
pub(crate) const UNIT: Placement = Placement::Unit(UnitSpec {
	prototype: 0,
	experience: 1,
	strategy: -1,
	king: false,
	count: 1,
});
pub(crate) const STRUCTURE: Placement = Placement::Structure(0);

/// Arrow navigation prefers the first object. Choosing the terrain in
/// the inspector or search results must keep targeting the tile itself.
#[derive(Clone, Copy, Default)]
pub(crate) enum Selection {
	#[default]
	Automatic,
	Tile,
	Object(Object),
}
impl Selection {
	pub fn exact(object: Option<Object>) -> Self {
		object.map_or(Self::Tile, Self::Object)
	}
}

pub(crate) struct Tools {
	pub mode: Mode,
	pub pane: Pane,
	pub diameter: i32,
	pub stroke: Option<Stroke>,
	pub pending: Option<paint::Edit>,
	pub region: Tiles,
	pub anchor: Option<usize>,
	pub selecting: bool,
	pub hit: Option<Hit>,
	pub owner: Owner,
	pub selection: Selection,
	pub message: String,
}
impl Default for Tools {
	fn default() -> Self {
		Self {
			mode: Mode::Select,
			pane: Pane::Map,
			diameter: 1,
			stroke: None,
			pending: None,
			region: Tiles::new(),
			anchor: None,
			selecting: false,
			hit: None,
			owner: Owner::ANY,
			selection: Selection::Automatic,
			message: String::new(),
		}
	}
}
impl Tools {
	pub fn selection_summary(&self) -> String {
		let count = self.region.len();
		let unit = if count == 1 { "tile" } else { "tiles" };
		format!("{count} {unit} selected")
	}
	pub fn can_fill(&self) -> bool {
		!self.region.is_empty()
			&& matches!(self.mode, Mode::Paint(brush) if brush.kind != Kind::Overlay(Overlay::River))
	}
	pub fn reconcile(&mut self, before: &Biq, after: &Catalog<'_>) {
		if before == after.data {
			return;
		}
		let old = Catalog {
			data: before,
			defaults: after.defaults,
		};
		let unchanged = |tag| old.source(tag).rows(tag) == after.source(tag).rows(tag);
		let owner_ok = self.owner.matches_after_edit(&old, after);
		let mode = self.mode;
		// Only keep tools whose references still mean the same thing. A
		// move, for example, refers to a particular object in the old map.
		let keep_tool = match mode {
			Mode::Paint(brush) => match brush.kind {
				Kind::Resource(_) => unchanged(b"GOOD"),
				_ if brush.uses_owner() => brush.owner.matches_after_edit(&old, after),
				_ => true,
			},
			Mode::Place(Placement::Unit(_)) => owner_ok && unchanged(b"PRTO") && unchanged(b"EXPR"),
			Mode::Place(_) => owner_ok,
			Mode::Select | Mode::Move(_) => false,
		};
		let selection = match self.selection {
			Selection::Object(object)
				if before.rows(object.tag).get(object.id)
					!= after.data.rows(object.tag).get(object.id) =>
			{
				Selection::Automatic
			}
			other => other,
		};
		let region = std::mem::take(&mut self.region);
		let anchor = self.anchor;
		self.reset();
		if !owner_ok {
			self.owner = Owner::ANY;
		}
		if !after.data.has(b"WMAP") {
			return;
		}
		if keep_tool {
			self.mode = mode;
		}
		self.selection = selection;
		if before.rows(b"TILE") == after.data.rows(b"TILE") {
			self.anchor = anchor;
			self.region = region;
		}
	}
	pub fn set_owner(&mut self, catalog: &Catalog<'_>, owner: Owner) {
		self.owner = owner;
		self.message.clear();
		let allowed = match self.mode {
			Mode::Place(choice) => objects::ensure_owner(catalog, choice.tag(), owner).is_ok(),
			Mode::Paint(ref mut brush) if brush.uses_owner() => {
				let ok = match brush.kind {
					Kind::Overlay(Overlay::Camp) => owner.kind == 1,
					Kind::Ownership | Kind::Overlay(Overlay::Start) => owner.kind != 1,
					_ => owner.kind > 1,
				};
				if ok {
					brush.owner = owner;
				}
				ok
			}
			_ => true,
		};
		if !allowed {
			self.mode = Mode::Select;
			self.message =
				"Switched to Select because the previous tool cannot use this owner.".into();
		}
	}
	pub fn deselect(&mut self) {
		self.anchor = None;
		self.region.clear();
		self.selecting = false;
	}
	pub fn cancel(&mut self) {
		let selection = self.selection;
		self.reset();
		self.selection = selection;
	}
	pub fn reset(&mut self) {
		self.deselect();
		self.stroke = None;
		self.pending = None;
		self.hit = None;
		self.mode = Mode::Select;
		self.pane = Pane::Map;
		self.selection = Selection::Automatic;
		self.message.clear();
	}
	pub fn label(&self, view: &ScenarioView) -> String {
		let catalog = view.catalog();
		match self.mode {
			Mode::Select => "Select".into(),
			Mode::Paint(brush) => brush.label(&catalog),
			Mode::Move(target) => format!("Move {}", target.label(&catalog)),
			Mode::Place(placement) => match placement {
				Placement::City(level) => string(
					catalog.source(b"RULE").row(b"RULE", 0),
					level as usize * 32,
					32,
				),
				Placement::Unit(spec) => {
					let name =
						objects::unit_type_name(&catalog, self.owner, spec.prototype, spec.king);
					if spec.count > 1 {
						format!("{} × {name}", spec.count)
					} else {
						name
					}
				}
				Placement::Start => "Starting location".into(),
				Placement::Structure(kind) => objects::structure_name(kind).into(),
			},
		}
	}
}
impl ScenarioView {
	pub(crate) fn catalog(&self) -> Catalog<'_> {
		Catalog {
			data: self.document.data(),
			defaults: &self.defaults,
		}
	}
}
pub(super) type Item = (&'static str, &'static str, Action);

impl Editor {
	pub(crate) fn select_tile(&mut self, tile: Option<usize>, selection: Selection) {
		if tile != self.selected {
			self.inspector_scroll = Default::default();
		}
		self.selected = tile;
		self.tools.selection = selection;
		self.tools.message.clear();
	}
	pub(crate) fn selected_object(&self) -> Option<Object> {
		let tile = self.selected?;
		let view = self.view.as_ref()?;
		let cell = view.world.as_ref()?.cells.get(tile)?;
		match self.tools.selection {
			Selection::Tile => return None,
			Selection::Object(object) => {
				let data = view.document.data();
				let row = data.rows(object.tag).get(object.id)?;
				return (crate::layout::tile_of(data, object.tag, row) == Some(tile))
					.then_some(object);
			}
			Selection::Automatic => {}
		}
		cell.city
			.map(|id| Object {
				tag: b"CITY",
				id: id.0,
			})
			.or_else(|| {
				cell.units.first().map(|u| Object {
					tag: b"UNIT",
					id: u.id,
				})
			})
			.or(cell.start_object())
			.or(cell.structure)
	}
	pub(super) fn stack_selection(&self) -> Option<(String, String)> {
		let object = self.selected_object()?;
		if object.tag != b"UNIT" {
			return None;
		}
		let units = &self.view.as_ref()?.world.as_ref()?.cells[self.selected?].units;
		if units.len() < 2 {
			return None;
		}
		let pos = units.iter().position(|u| u.id == object.id)?;
		let unit = &units[pos];
		Some((
			format!("{} of {} · {}", pos + 1, units.len(), unit.name),
			format!("{} · {}", unit.owner, unit.experience),
		))
	}
	pub(super) fn stack_items(&self) -> Vec<Item> {
		let stack = Target::Stack(self.selected.unwrap());
		vec![
			("Move", "", Action::Tool(Command::Move(stack))),
			("Copy", "Ctrl+Shift+C", Action::Tool(Command::CopyStack)),
			("Cut", "Ctrl+Shift+X", Action::Tool(Command::CutStack)),
			(
				"Change owner…",
				"",
				Action::Settings(Topic::Map(Task::Assign(stack))),
			),
			("Delete", "", Action::Tool(Command::Delete(stack))),
		]
	}
	pub(super) fn remove_items(&self) -> Vec<Item> {
		let tile = self.selected.unwrap();
		let view = self.view.as_ref().unwrap();
		let cell = &view.world.as_ref().unwrap().cells[tile];
		let mut entries: Vec<Item> = Vec::new();
		let row = view.document.data().row(b"TILE", tile);
		if cell.resource.is_some() {
			entries.push(("Remove resource", "", Action::Tool(Command::RemoveResource)));
		}
		let mut overlays =
			usize::from(cell.structure.is_some()) + usize::from(cell.start.is_some());
		for overlay in Overlay::ALL {
			if overlay == Overlay::Start || !overlay.present(row) {
				continue;
			}
			entries.push((
				overlay.name(),
				"",
				Action::Tool(Command::RemoveOverlay(Some(overlay))),
			));
			overlays += 1;
		}
		if overlays > 1 {
			entries.push((
				"Remove all overlays",
				"",
				Action::Tool(Command::RemoveOverlay(None)),
			));
		}
		entries
	}
	pub(super) fn place_items(&self) -> Vec<Item> {
		let mut entries: Vec<Item> = Vec::new();
		let tile = self.selected.unwrap();
		let catalog = self.view.as_ref().unwrap().catalog();
		if objects::check_city_site(&catalog, tile).is_ok() {
			entries.push((
				"Place city here…",
				"",
				Action::Tool(Command::Place(CITY, true)),
			));
		}
		if !objects::structure_choices(&catalog, Some(tile)).is_empty() {
			entries.push((
				"Place structure here…",
				"",
				Action::Tool(Command::Place(STRUCTURE, true)),
			));
		}
		if !objects::unit_choices(&catalog, tile).is_empty() {
			entries.push((
				"Add units here…",
				"",
				Action::Tool(Command::Place(UNIT, true)),
			));
		}
		if objects::check_start_site(catalog.data, tile).is_ok() {
			entries.push((
				"Place start here…",
				"",
				Action::Tool(Command::Place(Placement::Start, true)),
			));
		}
		entries
	}
	pub(super) fn context_items(&self, at: Point<Pixels>) -> Vec<Item> {
		let tile = self.selected.unwrap();
		let view = self.view.as_ref().unwrap();
		let catalog = view.catalog();
		let m = view.world.as_ref().unwrap();
		let cell = &m.cells[tile];
		let mut entries: Vec<Item> = Vec::new();
		let city = cell.city.map(|id| Object {
			tag: b"CITY",
			id: id.0,
		});
		let unit = cell.units.first().map(|u| Object {
			tag: b"UNIT",
			id: u.id,
		});
		let chosen = self.selected_object();
		let region = !self.tools.region.is_empty();
		if region {
			if self.tools.can_fill() {
				entries.push(("Paint selected tiles", "Enter", Action::Tool(Command::Fill)));
			}
			entries.extend([
				("Copy selected tiles", "Ctrl+C", Action::Tool(Command::Copy)),
				("Cut selected tiles", "Ctrl+X", Action::Tool(Command::Cut)),
				("Clear selected tiles…", "Del", Action::Tool(Command::Clear)),
			]);
		}
		let properties = ("Tile properties…", "P", Action::Tool(Command::Tile));
		if let Some(object) = chosen {
			let target = Target::One(object);
			let (edit, move_label, delete) = match object.tag {
				b"CITY" if !target.docked(&catalog).is_empty() => (
					"City properties…",
					"Move city and ships",
					"Delete city and ships…",
				),
				b"CITY" => ("City properties…", "Move city", "Delete city"),
				b"UNIT" => ("Unit properties…", "Move unit", "Delete unit"),
				b"SLOC" => ("Starting location…", "Move start", "Delete start"),
				_ => ("Structure owner…", "Move structure", "Delete structure"),
			};
			entries.push((edit, "F2", Action::Tool(Command::Edit(object))));
			entries.push((move_label, "", Action::Tool(Command::Move(target))));
			if matches!(object.tag, b"CITY" | b"UNIT") {
				entries.push((
					"Change owner…",
					"",
					Action::Settings(Topic::Map(Task::Assign(target))),
				));
			}
			let key = if region { "" } else { "Del" };
			entries.push((delete, key, Action::Tool(Command::Delete(target))));
		} else {
			entries.push(properties);
		}
		for (object, label) in [
			(city, "City properties…"),
			(unit, "Unit properties…"),
			(cell.start_object(), "Starting location…"),
			(cell.structure, "Structure owner…"),
		] {
			if let Some(o) = object
				&& chosen.is_none_or(|c| c.tag != o.tag)
			{
				entries.push((label, "", Action::Tool(Command::Edit(o))));
			}
		}
		if cell.units.len() > 1 {
			entries.push((
				"Choose unit in stack…",
				"Ctrl+L",
				Action::Tool(Command::ChooseUnit),
			));
			entries.push((
				"Unit stack",
				"",
				Action::OpenSubmenu(Submenu::Stack(at, entries.len())),
			));
		}
		if Overlay::Camp.present(catalog.data.row(b"TILE", tile)) {
			entries.push(("Reassign barbarian camp…", "", Action::Tool(Command::Camp)));
		}
		let removals = self.remove_items();
		if removals.len() > 1 {
			entries.push((
				"Remove from tile",
				"",
				Action::OpenSubmenu(Submenu::Remove(at, entries.len())),
			));
		} else {
			entries.extend(removals);
		}
		let places = self.place_items();
		if places.len() > 1 {
			entries.push((
				"Place here",
				"",
				Action::OpenSubmenu(Submenu::Place(at, entries.len())),
			));
		} else {
			entries.extend(places);
		}
		if [unit, city, cell.structure, cell.start_object()]
			.iter()
			.flatten()
			.count()
			> 1
		{
			entries.push((
				"Reassign all objects…",
				"",
				Action::Settings(Topic::Map(Task::Assign(Target::Contents(tile)))),
			));
			entries.push((
				"Delete all objects here",
				"",
				Action::Tool(Command::Delete(Target::Contents(tile))),
			));
		}
		if !region {
			let (copy, cut) = match chosen.map(|o| o.tag) {
				Some(b"CITY") => ("Copy city", "Cut city"),
				Some(b"UNIT") => ("Copy unit", "Cut unit"),
				Some(b"CLNY") => ("Copy structure", "Cut structure"),
				Some(b"SLOC") => ("Copy start", "Cut start"),
				_ => ("Copy tile", "Cut tile contents"),
			};
			entries.push((copy, "Ctrl+C", Action::Tool(Command::Copy)));
			entries.push((cut, "Ctrl+X", Action::Tool(Command::Cut)));
		}
		if self.clipboard.is_some() {
			entries.push(("Paste here", "Ctrl+V", Action::Tool(Command::Paste)));
		}
		if chosen.is_some() {
			entries.push(properties);
		}
		if !region {
			entries.push(("Clear tile contents…", "", Action::Tool(Command::Clear)));
		}
		entries.extend([
			("Center on tile", "", Action::Locate),
			("Grid", "Ctrl+G", Action::Toggle(GRID)),
			("Zoom in", "+", Action::ZoomIn),
			("Zoom out", "−", Action::ZoomOut),
		]);
		entries
	}
	pub(crate) fn tool_command(&mut self, command: Command, cx: &mut Context<Self>) {
		self.tools.message.clear();
		match command {
			Command::Select => self.tools.cancel(),
			Command::ChooseUnit => self.find_on_map(self.selected),
			Command::Tile => {
				if let Some(tile) = self.selected {
					self.edit_settings(Topic::Map(Task::Tile(tile)));
				}
			}
			Command::Camp => self.edit_camp(self.selected.unwrap()),
			Command::RemoveOverlay(which) => {
				let view = self.view.as_ref().unwrap();
				let result = paint::remove_overlays(&view.catalog(), self.selected.unwrap(), which);
				let name = which.map_or("all overlays", Overlay::name);
				self.finish_map_edit(result, None, format!("Removed {name}"));
			}
			Command::RemoveResource => {
				let mut brush = Brush::new(Kind::Resource(0));
				brush.erase = true;
				let mut stroke = Stroke::new(brush);
				stroke.tiles.insert(self.selected.unwrap());
				self.paint_stroke(stroke);
			}
			Command::Paint(kind) => {
				let mut brush = Brush::new(kind);
				brush.owner = self.tools.owner;
				brush.diameter = self.tools.diameter;
				brush.scatter = self.preferences.options.random_grass;
				if let Mode::Paint(active) = self.tools.mode
					&& std::mem::discriminant(&active.kind) == std::mem::discriminant(&kind)
				{
					brush = active;
				}
				self.edit_settings(Topic::Map(Task::Paint(brush)));
			}
			Command::Copy | Command::Cut | Command::CopyStack | Command::CutStack => {
				let cut = matches!(command, Command::Cut | Command::CutStack);
				let stack = matches!(command, Command::CopyStack | Command::CutStack);
				self.copy_selection(cut, stack);
			}
			Command::Paste => {
				let view = self.view.as_ref().unwrap();
				let clipboard = self.clipboard.as_ref().unwrap();
				let result = clipboard.paste(&self.root, &view.catalog(), self.selected.unwrap());
				self.review_map_edit(result);
			}
			Command::SelectAll => {
				let view = self.view.as_ref().unwrap();
				self.tools.pane = Pane::Map;
				if !matches!(self.tools.mode, Mode::Paint(_)) {
					self.tools.mode = Mode::Select;
				}
				self.tools.selection = Selection::Tile;
				self.tools.region = (0..view.document.data().rows(b"TILE").len()).collect();
				self.tools.anchor = Some(0);
				self.tools.message = self.tools.selection_summary();
			}
			Command::Diameter(n) => {
				if matches!(self.tools.mode, Mode::Paint(b) if b.kind == Kind::Overlay(Overlay::River))
				{
					return;
				}
				self.tools.diameter = n;
				if let Mode::Paint(ref mut brush) = self.tools.mode {
					brush.diameter = n;
				}
				self.tools.message = format!("Brush size {n} × {n}");
			}
			Command::Fill => {
				if let Mode::Paint(b) = self.tools.mode {
					self.paint_selection(b);
				}
			}
			Command::Clear => self.paint_selection(Brush::new(Kind::Clear)),
			Command::ConfirmPaint => {
				if let Some(edit) = self.tools.pending.take() {
					self.commit_edit(edit);
				}
			}
			Command::Active => self.edit_settings(Topic::Map(Task::Active(self.tools.owner))),
			Command::Place(choice, here) => {
				let selected = if let Mode::Place(current) = self.tools.mode
					&& std::mem::discriminant(&current) == std::mem::discriminant(&choice)
				{
					current
				} else {
					choice
				};
				self.edit_settings(Topic::Map(Task::Place(
					selected,
					self.tools.owner,
					if here { self.selected } else { None },
				)));
			}
			Command::Edit(o) => {
				let i = o.tile(self.view.as_ref().unwrap().document.data());
				self.select_tile(Some(i), Selection::Object(o));
				match o.tag {
					b"CITY" => self.act(Action::Properties, cx),
					b"UNIT" => self.edit_settings(Topic::Units(i)),
					_ => self.edit_settings(Topic::Map(Task::Assign(Target::One(o)))),
				}
			}
			Command::Move(target) => {
				self.tools.pane = Pane::Map;
				self.tools.mode = Mode::Move(target);
			}
			Command::Delete(target) => {
				let view = self.view.as_ref().unwrap();
				let edit = paint::Edit::delete(&view.catalog(), target);
				self.tools.mode = Mode::Select;
				self.review_map_edit(edit);
			}
		}
	}
	fn finish_map_edit(&mut self, draft: Result<Biq>, focus: Option<Object>, success: String) {
		let view = self.view.as_mut().unwrap();
		let before = view.document.data().clone();
		match draft.and_then(|data| view.apply(&self.root, data)) {
			Ok(()) => {
				self.tools.message = if before == *view.document.data() {
					"No change".into()
				} else {
					success
				};
				self.tools.selection = focus.map_or(Selection::Automatic, Selection::Object);
				self.changed_world(false);
			}
			Err(e) => {
				self.tools.message = format!("{e:#}");
			}
		}
	}
	pub(crate) fn activate_tile(
		&mut self,
		tile: usize,
		selection: Selection,
		double: bool,
		cx: &mut Context<Self>,
	) {
		self.select_tile(Some(tile), selection);
		let view = self.view.as_ref().unwrap();
		match self.tools.mode {
			Mode::Select => {
				self.tools.deselect();
				if double {
					self.tool_command(
						self.selected_object().map_or(Command::Tile, Command::Edit),
						cx,
					);
				}
			}
			Mode::Paint(brush) => self.paint_selection(brush),
			Mode::Move(target) => {
				let result = objects::relocate(&view.catalog(), target, tile);
				if result.is_ok() {
					self.tools.mode = Mode::Select;
				}
				let focus = target.first_object(view.document.data());
				self.finish_map_edit(result, focus, "Moved".into());
			}
			Mode::Place(placement) => {
				let result = objects::place(&view.catalog(), tile, self.tools.owner, placement);
				self.finish_map_edit(
					result,
					Some(placement.first_new_object(view.document.data())),
					"Placed".into(),
				);
			}
		}
		cx.notify();
	}

	pub(crate) fn navigate(&mut self, dx: i32, dy: i32) {
		let Some(m) = self.view.as_ref().and_then(|v| v.world.as_ref()) else {
			return;
		};
		let (x, y) = m.coords(self.selected.unwrap_or(m.cells.len() / 2));
		let y = (y + dy).clamp(0, m.height - 1);
		let x = (x + dx).clamp(0, m.width - 1) & !1 | y & 1;
		let tile = m.index(x, y).unwrap();
		self.camera.reveal(m.center(tile));
		self.select_tile(Some(tile), Selection::Automatic);
	}
}

impl Editor {
	fn copy_selection(&mut self, cut: bool, stack: bool) {
		let view = self.view.as_ref().unwrap();
		let catalog = view.catalog();
		let mut tiles = self.tools.region.clone();
		let target = if stack {
			Some(Target::Stack(self.selected.unwrap()))
		} else if tiles.is_empty() {
			self.selected_object().map(Target::One)
		} else {
			None
		};
		if target.is_none() && tiles.is_empty() {
			tiles.insert(self.selected.unwrap());
		}
		let clip = paint::MapClip::capture(&catalog, tiles.clone(), target);
		let label = &clip.label;
		self.tools.mode = Mode::Select;
		if cut {
			let result = if let Some(target) = target {
				objects::delete(&catalog, target)
			} else {
				let mut stroke = Stroke::new(Brush::new(Kind::Clear));
				stroke.tiles = tiles;
				paint::apply(&self.root, &catalog, &stroke).map(|edit| edit.data)
			};
			self.finish_map_edit(result, None, format!("Cut {label}"));
		} else {
			self.tools.message = format!("Copied {label}");
		}
		self.clipboard = Some(clip);
	}

	pub(crate) fn select_region(&mut self, a: usize, b: usize) {
		let grid = crate::layout::Grid::from(self.view.as_ref().unwrap().document.data());
		self.select_tile(Some(b), Selection::Tile);
		self.tools.anchor = Some(a);
		self.tools.region = paint::rectangle(grid, a, b);
		self.tools.message = self.tools.selection_summary();
	}
	pub(crate) fn paint_selection(&mut self, brush: Brush) {
		let mut stroke = Stroke::new(brush);
		if self.tools.region.is_empty() {
			let Some(tile) = self.selected else { return };
			let grid = crate::layout::Grid::from(self.view.as_ref().unwrap().document.data());
			stroke.add(grid, Hit { tile, side: 1 });
		} else if brush.kind == Kind::Overlay(paint::Overlay::River) {
			self.tools.message =
				"Drag along the river’s course or use Tile properties to edit edges.".into();
			return;
		} else {
			stroke.tiles = self.tools.region.clone();
		}
		self.paint_stroke(stroke);
	}
	pub(crate) fn paint_stroke(&mut self, stroke: Stroke) {
		let view = self.view.as_ref().unwrap();
		self.review_map_edit(paint::apply(&self.root, &view.catalog(), &stroke));
	}
	fn commit_edit(&mut self, edit: paint::Edit) {
		if edit.paste {
			self.tools.reset();
		}
		self.finish_map_edit(Ok(edit.data), None, edit.message);
	}
	fn review_map_edit(&mut self, result: Result<paint::Edit>) {
		match result {
			Ok(edit) if !edit.losses.summary().is_empty() => {
				self.tools.pending = Some(edit);
				self.confirm_choice = 1;
				self.popup = Some(Popup::Paint);
			}
			Ok(edit) => self.commit_edit(edit),
			Err(e) => self.tools.message = format!("{e:#}"),
		}
	}
}

impl Editor {
	pub(crate) fn cycle_pane(&mut self, back: bool) {
		let prefs = self.preferences.options;
		if !prefs.panel || self.view.as_ref().and_then(|v| v.world.as_ref()).is_none() {
			return;
		}
		let mut panes = vec![Pane::Map];
		if prefs.minimap {
			panes.push(Pane::Mini);
		}
		if self.selected.is_some() {
			panes.push(Pane::Inspector);
		}
		let i = panes
			.iter()
			.position(|&p| p == self.tools.pane)
			.unwrap_or_default();
		self.tools.message.clear();
		let pane = panes[(i + if back { panes.len() - 1 } else { 1 }) % panes.len()];
		self.tools.pane = pane;
		if pane == Pane::Inspector {
			self.inspect_object(0);
		}
	}

	fn inspector_items(&self, cell: &world::Cell) -> Vec<Option<Object>> {
		let mut items = Vec::new();
		if let Some(city) = cell.city {
			items.push(Some(Object {
				tag: b"CITY",
				id: city.0,
			}));
		}
		items.push(None);
		items.extend(
			[cell.start_object(), cell.structure]
				.into_iter()
				.flatten()
				.map(Some),
		);
		items.extend(cell.units.iter().map(|u| {
			Some(Object {
				tag: b"UNIT",
				id: u.id,
			})
		}));
		items
	}
	fn inspector_row(index: usize, target: Option<Object>) -> usize {
		// A divider and the unit count precede the stack.
		index
			+ if matches!(target, Some(Object { tag: b"UNIT", .. })) {
				2
			} else {
				0
			}
	}
	pub(crate) fn reveal_inspector(&self) {
		let Some(i) = self.selected else { return };
		let Some(world) = self.view.as_ref().and_then(|v| v.world.as_ref()) else {
			return;
		};
		let target = self.selected_object();
		if let Some(index) = self
			.inspector_items(&world.cells[i])
			.iter()
			.position(|&o| o == target)
		{
			self.inspector_scroll
				.scroll_to_item(Self::inspector_row(index, target));
		}
	}
	pub(crate) fn inspector_position(
		&self,
		cell: &world::Cell,
		object: Option<Object>,
	) -> Option<Point<Pixels>> {
		if self.tools.pane != Pane::Inspector {
			return None;
		}
		let index = self
			.inspector_items(cell)
			.iter()
			.position(|&o| o == object)?;
		let list = &self.inspector_scroll;
		let row = list.bounds_for_item(Self::inspector_row(index, object))?;
		let y =
			(row.center().y + list.offset().y).clamp(list.bounds().top(), list.bounds().bottom());
		Some(gpui::point(row.left(), y))
	}
	pub(crate) fn inspect_object(&mut self, delta: isize) {
		let Some(i) = self.selected else { return };
		let Some(view) = self.view.as_ref() else {
			return;
		};
		let Some(world) = &view.world else { return };
		let cell = &world.cells[i];
		let items = self.inspector_items(cell);
		if items.is_empty() {
			return;
		}
		let current = self.selected_object();
		let at = items.iter().position(|&o| o == current).unwrap_or_default();
		let index = (at as isize + delta).rem_euclid(items.len() as isize) as usize;
		let target = items[index];
		if delta != 0 {
			if self.tools.pane == Pane::Mini {
				self.tools.pane = Pane::Map;
			}
			self.tools.deselect();
			self.tools.mode = Mode::Select;
		}
		self.tools.selection = Selection::exact(target);
		self.camera.reveal(world.center(i));
		self.hover = None;
		if self.preferences.options.panel {
			self.inspector_scroll
				.scroll_to_item(Self::inspector_row(index, target));
		}
		self.tools.message = if self.preferences.options.panel {
			String::new()
		} else {
			target.map_or_else(|| "Tile".into(), |object| object.name(&view.catalog()))
		};
	}
	pub(crate) fn pane_key(&mut self, key: &str, shift: bool, cx: &mut Context<Self>) -> bool {
		let Some(m) = self.view.as_ref().and_then(|v| v.world.as_ref()) else {
			return self.home_key(key, shift, cx);
		};
		match (self.tools.pane, key) {
			(_, "tab" | "f6") => self.cycle_pane(shift),
			(Pane::Mini | Pane::Inspector, "escape") => {
				self.tools.pane = Pane::Map;
				self.tools.message.clear();
			}
			(Pane::Mini, "up" | "down" | "left" | "right" | "pageup" | "pagedown") => {
				let cam = &mut self.camera;
				let step = if shift { 0.8 } else { 0.25 };
				match key {
					"up" => cam.y -= step * cam.height / cam.zoom,
					"down" => cam.y += step * cam.height / cam.zoom,
					"left" => cam.x -= step * cam.width / cam.zoom,
					"right" => cam.x += step * cam.width / cam.zoom,
					"pageup" => cam.y -= cam.height / cam.zoom,
					_ => cam.y += cam.height / cam.zoom,
				}
			}
			(Pane::Mini, "enter" | "space") => {
				let p = gpui::point(
					px(self.camera.width / 2.),
					px(self.camera.top + self.camera.height / 2.),
				);
				let tile = self.camera.hit(m, p);
				self.tools.pane = Pane::Map;
				self.tools.deselect();
				self.select_tile(tile, Selection::Automatic);
			}
			(Pane::Inspector, "up" | "down" | "left" | "right") => {
				self.inspect_object(if matches!(key, "up" | "left") { -1 } else { 1 });
			}
			(Pane::Inspector, "enter" | "space") => {
				self.act(Action::EditSelection, cx);
			}
			_ => return false,
		}
		self.hover = None;
		cx.notify();
		true
	}
}
