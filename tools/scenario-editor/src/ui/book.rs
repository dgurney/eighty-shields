mod keyboard;
mod players;
mod search;
use super::*;
use crate::{
	biq::Biq,
	catalog::{Catalog, Choices},
	forms::{
		self, Control, Preview, Setting, TextMode, Topic, Value,
		map::{self, Key},
	},
	gallery::{Gallery, Suggestion},
	input::TextField,
	links,
	links::category::{Category, Replacement},
	records, roster,
	scenario::{self, resize_players, validate_players},
};
use anyhow::{Context as _, Result};
use gpui::ScrollHandle;
use players::OverrideSource;
use std::cell::Cell;

pub(crate) struct Book {
	draft_gallery: std::cell::OnceCell<Gallery>,
	opened_at: usize,
	baseline: Biq,
	draft: Biq,
	topic: Topic,
	id: usize,
	fields: Vec<Setting>,
	records: Choices,
	scroll: ScrollHandle,
	nav: ScrollHandle,
	nav_row: Cell<Option<usize>>,
	combos: Vec<Rc<Cell<Bounds<Pixels>>>>,
	manual_scroll: bool,
	picker: Option<Picker>,
	message: String,
	confirm: Option<Command>,
	changes: ScrollHandle,
}

#[derive(Clone, Copy, PartialEq)]
pub(crate) enum Creation {
	New,
	Copy,
}

#[derive(Clone, Copy, PartialEq)]
pub(crate) enum Command {
	Page(Topic),
	Add(Creation),
	Create(Creation),
	Delete,
	Remove(i32),
	Transfer(usize, i32, usize),
	CopyDefaults(usize),
	KeepOverrides(usize),
	Reclassify(usize, Category, i32),
	Jump(usize),
	Previous,
	Next,
	Records,
	Record(usize),
	Field(usize),
	Step(usize, i32),
	Select(i32),
	SelectAll(bool),
	FillArtwork,
	Back,
	Done,
	Revert,
	Apply,
	Ok,
	Players,
	Reset,
}

struct Reduction {
	index: usize,
	n: usize,
	total: usize,
}
impl Reduction {
	fn range(&self, item: &str) -> String {
		if self.total == self.n + 1 {
			format!("{item} {}", self.total)
		} else {
			format!("{item}s {}–{}", self.n + 1, self.total)
		}
	}
}

struct Picker {
	return_to: Field,
	requirements: Vec<String>,
	suggestions: Option<Vec<Suggestion>>,
	replacements: Option<Choices>,
	filter: Replacement,
	field: Option<usize>,
	original: Option<Value>,
	scroll: ScrollHandle,
	active: usize,
}
impl Picker {
	fn requirement(&self, id: i32) -> &str {
		self.requirements
			.get(id as usize)
			.map_or("", String::as_str)
	}
}
impl Book {
	fn draft(view: &ScenarioView, topic: Topic) -> Biq {
		let mut draft = view.document.data().clone();
		for tag in std::iter::once(b"GAME")
			.chain(forms::rule_tags().filter(|_| matches!(topic, Topic::Rule(_))))
		{
			if !draft.has(tag) {
				draft.copy_section(&view.defaults, tag);
			}
		}
		draft
	}
	fn new(view: &ScenarioView, topic: Topic) -> Self {
		let draft = Self::draft(view, topic);
		Self {
			draft_gallery: Default::default(),
			opened_at: view.document.history_position(),
			baseline: draft.clone(),
			draft,
			topic,
			id: 0,
			fields: Vec::new(),
			records: Vec::new(),
			scroll: ScrollHandle::new(),
			nav: ScrollHandle::new(),
			nav_row: Cell::new(None),
			combos: Vec::new(),
			manual_scroll: false,
			picker: None,
			message: String::new(),
			confirm: None,
			changes: ScrollHandle::new(),
		}
	}
	fn load(&mut self, defaults: &Biq, inputs: &mut Inputs, at: usize) {
		self.draft_gallery.take();
		self.records = self.topic.records(&Catalog {
			data: &self.draft,
			defaults,
		});
		self.id = at.min(self.records.len().saturating_sub(1));
		self.fields = self.topic.fields(&self.draft, defaults, self.record_id());
		self.nav_row.set(None);
		self.combos = (0..=self.fields.len()).map(|_| Rc::default()).collect();
		self.manual_scroll = false;
		*inputs = Inputs::default();
		for setting in &self.fields {
			let mut field = TextField::new(setting.value.field_text());
			if let Control::Text(mode) = setting.control {
				field.mode = mode;
			}
			inputs.fields.push(field);
		}
		inputs.focus(if self.fields.is_empty() {
			self.record_actions()
				.first()
				.map_or(Field::Accept, |a| Field::Book(a.0))
		} else {
			Field::Property(0)
		});
		self.scroll = ScrollHandle::new();
		self.message.clear();
		self.picker = None;
		self.confirm = None;
	}
	fn reload(&mut self, defaults: &Biq, inputs: &mut Inputs) {
		let offset = self.scroll.offset();
		let active = inputs.active;
		let filter = std::mem::take(&mut inputs.fields[Field::Name.index()]);
		self.load(defaults, inputs, self.id);
		if self.fields.is_empty() {
			return;
		}
		inputs.fields[Field::Name.index()] = filter;
		let mut visible = self.visible(inputs);
		if visible.is_empty() {
			inputs.fields[Field::Name.index()] = TextField::default();
			visible = self.visible(inputs);
		}
		match active {
			Field::Name => inputs.active = Field::Name,
			Field::Property(i) if visible.contains(&i) => inputs.focus(active),
			_ => inputs.focus(Field::Property(visible[0])),
		}
		self.scroll.set_offset(offset);
	}
	fn revert(&mut self, root: &Path, view: &mut ScenarioView, inputs: &mut Inputs) -> Result<()> {
		view.restore(root, self.opened_at)?;
		self.draft = Self::draft(view, self.topic);
		self.baseline = self.draft.clone();
		self.reload(&view.defaults, inputs);
		Ok(())
	}
	fn apply(&mut self, root: &Path, view: &mut ScenarioView, mut draft: Biq) -> Result<()> {
		if !matches!(self.topic, Topic::Rule(_) | Topic::Units(_))
			|| draft.rows(b"LEAD") != view.document.data().rows(b"LEAD")
		{
			validate_players(&draft)?;
		}
		roster::validate(&draft)?;
		let complete = draft.clone();
		transfer::finish_draft(&mut draft, view.document.data(), &view.defaults, |_| false);
		view.apply(root, draft)?;
		self.baseline = complete.clone();
		self.draft = complete;
		Ok(())
	}
	pub(crate) fn topic(&self) -> Topic {
		self.topic
	}
	pub(super) fn choosing_artwork(&self) -> bool {
		self.picker.as_ref().is_some_and(|p| {
			p.suggestions.is_some()
				&& p.field
					.is_none_or(|i| self.fields[i].preview != Preview::Leaders)
		})
	}
	pub(crate) fn edited(&self, inputs: &Inputs) -> bool {
		self.draft != self.baseline
			|| self
				.fields
				.iter()
				.enumerate()
				.any(|(i, f)| f.edited(&inputs.field(Field::Property(i)).text))
			|| matches!(self.confirm, Some(Command::Create(_)))
				&& !inputs.field(Field::Search).text.is_empty()
	}
	pub(crate) fn text_focused(&self, field: Field) -> bool {
		if self.nested() {
			return field == Field::Search
				&& (self.picker.is_some() || matches!(self.confirm, Some(Command::Create(_))));
		}
		match field {
			Field::Name => !self.fields.is_empty(),
			Field::Property(i) => matches!(
				self.fields[i].control,
				Control::Number(_) | Control::Text(_)
			),
			_ => false,
		}
	}
	pub(crate) fn nested(&self) -> bool {
		self.picker.is_some() || self.confirm.is_some()
	}
	pub(crate) fn can_apply(&self) -> bool {
		!self.nested() && !matches!(self.topic, Topic::Map(_))
	}
	fn can_revert(&self, view: &ScenarioView, inputs: &Inputs) -> bool {
		self.can_apply()
			&& (self.opened_at != view.document.history_position() || self.edited(inputs))
	}
	fn record_id(&self) -> usize {
		self.records.get(self.id).map_or(0, |p| p.0 as usize)
	}
	fn record_position(&self, id: i32) -> usize {
		self.records.iter().position(|p| p.0 == id).unwrap_or(0)
	}
	fn reduction(&self, inputs: &Inputs) -> Option<Reduction> {
		let (label, min, total) = match self.topic {
			Topic::Scenario => (forms::PLAYER_SLOTS, 1, self.draft.rows(b"LEAD").len()),
			Topic::Rule(b"RULE") => (
				forms::SHIP_PARTS,
				0,
				crate::biq::number(self.draft.row(b"RULE", 0), 96) as usize,
			),
			_ => return None,
		};
		let index = self.fields.iter().position(|f| f.label == label)?;
		let n = inputs
			.field(Field::Property(index))
			.text
			.trim()
			.parse()
			.ok()?;
		(min..total)
			.contains(&n)
			.then_some(Reduction { index, n, total })
	}
	fn deletion_summary(&self, defaults: &Biq) -> Result<String> {
		let Topic::Rule(tag) = self.topic else {
			unreachable!()
		};
		let catalog = Catalog {
			data: &self.draft,
			defaults,
		};
		let mut lines = Vec::new();
		for (source, ids) in links::references(&self.draft, tag, self.record_id())? {
			let category = match source {
				b"GAME" => "Playable civilizations and alliances",
				b"LEAD" => "Players",
				b"WMAP" => "Resource totals",
				b"WCHR" => "Map preset",
				b"CITY" => "Cities",
				b"SLOC" => "Starting locations",
				b"CLNY" => "Colonies and installations",
				b"UNIT" => "Placed units",
				b"TILE" if tag == b"RACE" => "Territory tiles",
				b"TILE" => "Resource tiles",
				b"PRTO" if tag == b"RACE" => "Unit availability",
				b"GOVT" if tag == b"GOVT" => "Government modifiers",
				_ => Topic::Rule(source).title(),
			};
			if matches!(source, b"GAME" | b"RULE" | b"WMAP" | b"WCHR") {
				lines.push(category.to_owned());
				continue;
			}
			let count = ids.len();
			let mut line = format!("{category} ({count})");
			if source != b"TILE" {
				let names = ids
					.iter()
					.take(10)
					.map(|&id| {
						let row = self.draft.row(source, id);
						if crate::layout::OBJECTS.contains(&source) {
							let name = Object { tag: source, id }.name(&catalog);
							let (x, y) = crate::layout::position(source, row);
							format!("{name} ({x}, {y})")
						} else {
							crate::catalog::record_name(source, id, row)
						}
					})
					.collect::<Vec<_>>();
				line.push_str(" · ");
				line.push_str(&names.join(", "));
				if count > names.len() {
					line.push_str(&format!(", and {} more", count - names.len()));
				}
			}
			lines.push(line);
		}
		Ok(lines.join("\n"))
	}

	fn confirmation(&self, action: Command) -> Vec<(&'static str, Action)> {
		if let Command::CopyDefaults(index) = action {
			return vec![
				("Copy defaults", Action::Book(action)),
				(
					"Keep saved values",
					Action::Book(Command::KeepOverrides(index)),
				),
				("Cancel", Action::Book(Command::Back)),
			];
		}
		let label = match action {
			Command::Create(_) if self.needs_expansion() => "Expand and add",
			Command::Create(Creation::New) => "Add",
			Command::Create(Creation::Copy) => "Add copy",
			Command::Reclassify(_, kind, _) => match kind {
				Category::Era => "Change era",
				Category::Unit => "Change class",
				Category::Resource => "Change type",
				Category::Building => "Change category",
				Category::Part => "Assign part",
			},
			Command::Remove(_) => "Delete",
			Command::Transfer(..) => "Move civilization",
			Command::Ok | Command::Apply | Command::Page(_)
				if self.topic == Topic::Rule(b"RULE") =>
			{
				"Remove parts"
			}
			Command::Ok | Command::Apply | Command::Page(_) | Command::Record(_)
				if self.topic == Topic::Rule(b"TERR") =>
			{
				"Change terrain rules"
			}
			Command::Ok | Command::Apply | Command::Page(_) => "Remove slots",
			Command::Reset => "Reset players",
			Command::Players => "Remove custom players",
			_ => "Continue",
		};
		vec![
			(label, Action::Book(action)),
			("Cancel", Action::Book(Command::Back)),
		]
	}
	fn template(&self) -> usize {
		if self.topic == Topic::Rule(b"RACE") {
			self.record_id().max(1)
		} else {
			self.record_id()
		}
	}
	fn needs_expansion(&self) -> bool {
		self.topic == Topic::Rule(b"RACE")
			&& self.draft.rows(b"RACE").len() >= roster::STANDARD
			&& !self.draft.has(b"XCIV")
	}
	fn flush(&mut self, inputs: &mut Inputs) -> Result<()> {
		self.draft = self.updated(inputs)?;
		Ok(())
	}
	fn read_inputs(&mut self, inputs: &mut Inputs) -> Result<()> {
		for (i, setting) in self.fields.iter_mut().enumerate() {
			if let Err(error) = setting.read_input(&inputs.field(Field::Property(i)).text) {
				inputs.focus(Field::Property(i));
				inputs.fields[0] = TextField::default();
				self.manual_scroll = false;
				self.scroll.scroll_to_item(i);
				return Err(error).context(setting.label.clone());
			}
		}
		Ok(())
	}
	fn updated(&mut self, inputs: &mut Inputs) -> Result<Biq> {
		self.read_inputs(inputs)?;
		let draft = forms::write(&self.draft, &self.fields)?;
		if let Topic::Rule(tag) = self.topic
			&& self.fields.iter().any(Setting::changed)
		{
			if tag == b"PRTO"
				&& let Some(message) = strategy::conflict(&self.draft, &draft, self.record_id())
			{
				inputs.fields[0] = TextField::default();
				let i = self
					.fields
					.iter()
					.position(|f| f.preview == Preview::Strategies)
					.unwrap();
				self.focus(inputs, i);
				anyhow::bail!(message);
			}
			records::validate_record(&draft, tag, self.record_id())?;
			links::check_graph(&draft, tag)?;
		}
		Ok(draft)
	}
	pub(crate) fn filter_changed(&mut self, field: Field) {
		if matches!(self.confirm, Some(Command::Create(_))) {
			self.message.clear();
		} else if field == Field::Name {
			self.scroll.set_offset(Default::default());
		} else if let Some(p) = &mut self.picker {
			self.message.clear();
			p.active = 0;
			p.scroll.scroll_to_item(0);
		}
	}
	fn matching(&self, inputs: &Inputs) -> Vec<(i32, &str)> {
		let picker = self.picker.as_ref().unwrap();
		let choices: Vec<_> = if let Some(items) = &picker.suggestions {
			items
				.iter()
				.enumerate()
				.map(|(i, s)| (i as i32, s.label.as_str()))
				.collect()
		} else {
			match picker.field.map(|i| &self.fields[i].control) {
				None => picker.replacements.as_ref().unwrap_or(&self.records),
				Some(Control::Many(c) | Control::Pick(c)) => c,
				_ => unreachable!(),
			}
			.iter()
			.map(|(id, name)| (*id, name.as_str()))
			.collect()
		};
		let query = inputs.field(Field::Search).text.trim().to_lowercase();
		let mut matched: Vec<_> = choices
			.into_iter()
			.filter_map(|(id, name)| Some((rank(name, &query)?, id, name)))
			.collect();
		matched.sort_by_key(|r| r.0);
		matched
			.into_iter()
			.map(|(_, id, name)| (id, name))
			.collect()
	}
	fn catalog<'a>(&'a self, view: &'a ScenarioView) -> Catalog<'a> {
		Catalog {
			data: &self.draft,
			defaults: &view.defaults,
		}
	}
	fn gallery<'a>(&'a self, view: &'a ScenarioView, root: &Path) -> &'a Gallery {
		if self.draft.rows(b"XCIV") != view.document.data().rows(b"XCIV") {
			self.draft_gallery
				.get_or_init(|| Gallery::for_data(root, &self.draft, view.document.path()))
		} else {
			view.gallery(root)
		}
	}
	fn suggestions(&self, view: &ScenarioView, root: &Path, preview: Preview) -> Vec<Suggestion> {
		let catalog = self.catalog(view);
		match preview {
			Preview::Leaders => forms::placed::leader_names(&self.fields, &catalog)
				.into_iter()
				.map(|(_, name)| Suggestion {
					value: name.clone(),
					label: name,
					picture: String::new(),
				})
				.collect(),
			Preview::Icon(tag) => self
				.gallery(view, root)
				.labels(&catalog, tag)
				.into_iter()
				.map(|(id, label)| Suggestion {
					label,
					value: id.to_string(),
					picture: String::new(),
				})
				.collect(),
			Preview::Animation(_) | Preview::Pedia | Preview::Embedded(..) => {
				let Topic::Rule(tag) = self.topic else {
					unreachable!()
				};
				self.gallery(view, root).files_for(&catalog, tag, preview)
			}
			_ => Vec::new(),
		}
	}
	pub(crate) fn text_changed(&mut self, inputs: &mut Inputs, i: usize) {
		self.message.clear();
		if self.topic == Topic::Alliances {
			let names = std::array::from_fn(|j| inputs.field(Field::Property(j)).text.as_str());
			forms::alliances::rename(&mut self.fields, names);
			return;
		}
		if self.fields[i].preview != Preview::Pedia || !self.draft.has(b"XCIV") {
			return;
		}
		let key = inputs.field(Field::Property(i)).text.clone();
		for (j, f) in self.fields.iter_mut().enumerate() {
			let field = Field::Property(j);
			if let Some(path) = f.follow_artwork(&self.draft, &key, &inputs.field(field).text) {
				inputs.fields[field.index()] = TextField::new(path);
			}
		}
	}
	fn artwork_fields(
		&self,
		inputs: &Inputs,
		gallery: &Gallery,
	) -> Vec<(usize, &'static str, usize)> {
		let Some(i) = self.fields.iter().position(|f| f.preview == Preview::Pedia) else {
			return Vec::new();
		};
		let destination = &inputs.field(Field::Property(i)).text;
		if destination.trim().is_empty() {
			return Vec::new();
		}
		self.fields
			.iter()
			.enumerate()
			.filter_map(|(i, f)| {
				let Preview::Embedded(prefix, line) = f.preview else {
					return None;
				};
				(inputs.field(Field::Property(i)).text.is_empty()
					&& !gallery.installed(&format!("{prefix}{destination}")))
				.then_some((i, prefix, line))
			})
			.collect()
	}
	fn fill_artwork(&self, inputs: &mut Inputs, gallery: &Gallery, source: &str) -> usize {
		let mut count = 0;
		for (i, prefix, line) in self.artwork_fields(inputs, gallery) {
			if let Some(path) = gallery.file(&format!("{prefix}{source}"), line) {
				inputs.set_value(Field::Property(i), path);
				count += 1;
			}
		}
		count
	}
	fn multiple(&self) -> bool {
		self.picker
			.as_ref()
			.and_then(|p| p.field)
			.is_some_and(|i| matches!(self.fields[i].control, Control::Many(_)))
	}
	fn measure_combo(&self, field: Option<usize>) -> impl IntoElement + use<> {
		let slot = self.combos[field.unwrap_or(self.fields.len())].clone();
		gpui::canvas(move |b, _, _| slot.set(b), |_, _, _, _| {})
			.absolute()
			.inset_0()
	}
	pub(crate) fn combo(&self) -> Option<Bounds<Pixels>> {
		let picker = self.picker.as_ref()?;
		if self.multiple() || picker.suggestions.is_some() || picker.replacements.is_some() {
			return None;
		}
		let bounds = self.combos[picker.field.unwrap_or(self.fields.len())].get();
		(bounds.size.width > px(0.)).then_some(bounds.dilate(px(1.)))
	}
	fn choose(&mut self, index: Option<usize>, inputs: &mut Inputs) {
		let mut picker = Picker {
			return_to: inputs.active,
			requirements: Vec::new(),
			suggestions: None,
			replacements: None,
			filter: Replacement::Any,
			field: index,
			original: index.map(|i| self.fields[i].value.clone()),
			scroll: ScrollHandle::new(),
			active: 0,
		};
		let selected = match index.map(|i| &self.fields[i]) {
			None => Some(self.id),
			Some(f) => {
				if let Some(option) = search::choice(f, inputs) {
					Some(option)
				} else if let Control::Pick(options) = &f.control {
					options.iter().position(|(id, _)| f.selected(*id))
				} else {
					None
				}
			}
		};
		if let Some(i) = selected {
			picker.active = i;
			picker.scroll.scroll_to_item(i);
		}
		self.picker = Some(picker);
		inputs.fields[Field::Search.index()] = TextField::default();
		inputs.focus(Field::Search);
	}
	fn close_picker(&mut self, inputs: &mut Inputs, cancel: bool) {
		if !cancel && self.unmet_playable_minimum(inputs).is_some() {
			return;
		}
		let p = self.picker.take().unwrap();
		if let Some(i) = p.field {
			if cancel {
				self.fields[i].value = p.original.unwrap();
			} else if self.topic == Topic::Scenario && self.fields[i].label == forms::PLAYABLE_CIVS
			{
				self.update_slot_limit(inputs, self.fields[i].value.list().len());
			} else if self.topic == Topic::Alliances {
				forms::alliances::assign(&mut self.fields, i);
			}
			inputs.focus(Field::Property(i));
		} else {
			inputs.active = p.return_to;
		}
	}
	fn focus(&mut self, inputs: &mut Inputs, i: usize) {
		self.manual_scroll = false;
		inputs.focus(Field::Property(i));
		if let Some(index) = self.visible(inputs).iter().position(|&n| n == i) {
			self.scroll.scroll_to_item(index);
		}
	}

	fn current_field(&self, inputs: &Inputs, visible: &[usize]) -> Option<usize> {
		// Different jumps can land at the same offset near the end of a page.
		// Follow focus until the user scrolls the form themselves.
		if !self.manual_scroll
			&& let Field::Property(i) = inputs.active
		{
			return Some(i);
		}
		let max = self.scroll.max_offset().y;
		if max > px(0.) && -self.scroll.offset().y >= max {
			return visible.last().copied();
		}
		visible.get(self.scroll.top_item()).copied()
	}
}
impl Editor {
	pub(crate) fn edit_settings(&mut self, topic: Topic) {
		let view = self.view.as_ref().unwrap();
		let mut book = Book::new(view, topic);
		let at = if let (Topic::Units(_), Some(Object { tag: b"UNIT", id })) =
			(topic, self.selected_object())
		{
			topic
				.records(&view.catalog())
				.iter()
				.position(|p| p.0 == id as i32)
				.unwrap_or(0)
		} else {
			0
		};
		book.load(&view.defaults, &mut self.inputs, at);
		self.book = Some(book);
		self.popup = Some(Popup::Book);
	}
	pub(crate) fn edit_asset_rule(&mut self, finding: crate::gallery::check::Finding) {
		let topic = Topic::Rule(finding.tag);
		let view = self.view.as_ref().unwrap();
		let mut book = Book::new(view, topic);
		let at = topic
			.records(&view.catalog())
			.iter()
			.position(|p| p.0 == finding.id as i32)
			.unwrap();
		book.load(&view.defaults, &mut self.inputs, at);
		let field = book
			.fields
			.iter()
			.position(|f| f.preview == finding.field)
			.unwrap();
		book.focus(&mut self.inputs, field);
		book.message = finding.message;
		self.book = Some(book);
		self.popup = Some(Popup::Book);
	}
	pub(crate) fn edit_camp(&mut self, tile: usize) {
		self.edit_settings(Topic::Map(Task::Tile(tile)));
		let book = self.book.as_ref().unwrap();
		let i = book
			.fields
			.iter()
			.position(|f| f.parameter() == Some(Key::Tribe))
			.unwrap();
		self.book_command(Command::Jump(i));
		self.book_command(Command::Field(i));
	}
	pub(crate) fn changed_world(&mut self, replaced: bool) {
		if replaced {
			self.selected = None;
			self.inspector_scroll = Default::default();
			self.tools.reset();
		}
		self.hover = None;
		self.drag = None;
		let world = self.view.as_ref().and_then(|v| v.world.as_ref());
		if self.tools.owner != crate::biq::Owner::ANY
			&& self.view.as_ref().is_none_or(|v| {
				crate::objects::ensure_owner(&v.catalog(), b"UNIT", self.tools.owner).is_err()
			}) {
			self.tools.owner = crate::biq::Owner::ANY;
		}
		if replaced
			|| self
				.selected
				.is_some_and(|i| world.is_none_or(|m| i >= m.cells.len()))
		{
			self.selected = world.map(|m| {
				m.cells
					.iter()
					.position(|c| c.city.is_some() || !c.units.is_empty() || c.start.is_some())
					.unwrap_or(m.cells.len() / 2 + m.width as usize / 4)
			});
			if let (Some(m), Some(i)) = (world, self.selected) {
				(self.camera.x, self.camera.y) = m.center(i);
			}
		}
		if replaced {
			self.fit_map();
		}
	}
	pub(crate) fn book_command(&mut self, cmd: Command) {
		self.popup = Some(Popup::Book);
		self.confirm_choice = 0;
		if let Err(e) = self.update_book(cmd) {
			self.book.as_mut().unwrap().message = format!("{e:#}");
		}
	}
	fn update_book(&mut self, cmd: Command) -> Result<()> {
		let book = self.book.as_mut().unwrap();
		let view = self.view.as_mut().unwrap();
		let inputs = &mut self.inputs;
		book.message.clear();
		if matches!(cmd, Command::Apply | Command::Ok | Command::Page(_))
			&& let Some(reduction) = book.reduction(inputs)
			&& book.confirm.take() != Some(cmd)
		{
			if book.topic == Topic::Scenario {
				crate::layout::validate_slot_count(&book.draft, reduction.n)?;
			} else {
				let mut removed =
					links::removed_parts(&book.draft, reduction.n as i32).collect::<Vec<_>>();
				removed.sort_by_key(|p| p.1);
				book.message = removed
					.into_iter()
					.map(|(i, part)| {
						let name =
							crate::catalog::record_name(b"BLDG", i, book.draft.row(b"BLDG", i));
						format!("Part {} · {name}", part + 1)
					})
					.collect::<Vec<_>>()
					.join("\n");
				book.changes = ScrollHandle::new();
			}
			book.confirm = Some(cmd);
			self.confirm_choice = 1;
			return Ok(());
		}
		match cmd {
			Command::Step(i, change) => {
				book.focus(inputs, i);
				let n = book.fields[i].step(&inputs.field(Field::Property(i)).text, change)?;
				inputs.set_number(n);
			}
			Command::Add(_) | Command::Delete => {
				let Topic::Rule(tag) = book.topic else {
					return Ok(());
				};
				if !records::can_add(tag) {
					return Ok(());
				}
				if (book.records.is_empty() && cmd != Command::Add(Creation::New))
					|| (cmd == Command::Delete && !records::can_delete(tag, book.record_id()))
				{
					return Ok(());
				}
				book.flush(inputs)?;
				book.reload(&view.defaults, inputs);
				if let Command::Add(how) = cmd {
					if tag == b"RACE" {
						anyhow::ensure!(
							book.records.len() < roster::MAX,
							"The roster already includes 63 civilizations and the barbarians."
						);
						anyhow::ensure!(
							how == Creation::New || book.records.len() > 1,
							"The scenario needs a playable civilization to copy."
						);
					}
					book.confirm = Some(Command::Create(how));
					inputs.fields[Field::Search.index()] = TextField::default();
					inputs.focus(Field::Search);
				} else {
					let mut choices =
						vec![(-1, "Remove from lists and clear optional uses".to_string())];
					let filter = Replacement::for_record(&book.draft, tag, book.record_id());
					choices.extend(
						book.records
							.iter()
							.filter(|p| {
								p.0 != book.record_id() as i32
									&& !(tag == b"RACE" && p.0 == 0)
									&& filter.allows(book.draft.row(tag, p.0 as usize))
							})
							.cloned(),
					);
					book.choose(None, inputs);
					let p = book.picker.as_mut().unwrap();
					p.replacements = Some(choices);
					p.filter = filter;
					p.active = 0;
					p.scroll = ScrollHandle::new();
				}
			}
			Command::Create(how) => {
				let Topic::Rule(tag) = book.topic else {
					unreachable!()
				};
				let mut draft = book.draft.clone();
				let name = &inputs.field(Field::Search).text;
				let expand = book.needs_expansion();
				let id = match how {
					Creation::Copy => {
						records::duplicate(&mut draft, tag, book.template(), name, expand)?
					}
					Creation::New => records::create(&self.root, &mut draft, tag, name, expand)?,
				};
				book.draft = draft;
				let choices = book.topic.records(&Catalog {
					data: &book.draft,
					defaults: &view.defaults,
				});
				let at = choices.iter().position(|p| p.0 as usize == id).unwrap();
				book.load(&view.defaults, inputs, at);
				book.message = match (how, tag) {
					(Creation::New, b"RACE") => {
						"Choose a leader, portraits, and animations. All units are available initially."
					}
					(Creation::New, b"PRTO") => {
						"Choose artwork, unit access, costs, and AI strategies before playing."
					}
					_ => "",
				}
				.into();
			}
			Command::Remove(id) => {
				let Topic::Rule(tag) = book.topic else {
					unreachable!()
				};
				let mut draft = book.draft.clone();
				let confirmed = book.confirm.take() == Some(cmd);
				if !confirmed {
					inputs.focus(Field::Search);
				}
				records::delete(&mut draft, tag, book.record_id(), usize::try_from(id).ok())?;
				if !confirmed {
					book.message = book.deletion_summary(&view.defaults)?;
					book.close_picker(inputs, false);
					book.changes = ScrollHandle::new();
					book.confirm = Some(cmd);
					self.confirm_choice = 1;
					return Ok(());
				}
				book.draft = draft;
				book.load(&view.defaults, inputs, book.id);
			}
			Command::Transfer(index, civ, from) => {
				scenario::unassign(&mut book.draft, from);
				book.assign_player(index, civ, &view.defaults);
				book.confirm = None;
				book.focus(inputs, index);
			}
			Command::CopyDefaults(index) | Command::KeepOverrides(index) => {
				book.player_overrides(
					index,
					inputs,
					&view.defaults,
					if cmd == Command::CopyDefaults(index) {
						OverrideSource::Civilization
					} else {
						OverrideSource::Saved
					},
				)?;
			}
			Command::Reclassify(index, kind, value) => {
				let confirmed = book.confirm.take() == Some(cmd);
				let mut draft = book.updated(inputs)?;
				let changes = kind.apply(&mut draft, book.record_id(), value)?;
				if !confirmed && !changes.is_empty() {
					book.message = changes.join("\n");
					book.changes = ScrollHandle::new();
					book.confirm = Some(cmd);
					self.confirm_choice = 1;
					return Ok(());
				}
				book.draft = draft;
				book.load(&view.defaults, inputs, book.id);
				book.focus(inputs, index);
			}
			Command::Page(topic) if book.topic == topic && !book.fields.is_empty() => {
				return self.update_book(Command::Jump(0));
			}
			Command::Page(_) | Command::Record(_) => return self.leave_page(cmd),
			Command::Jump(i) => {
				book.manual_scroll = false;
				inputs.fields[0] = TextField::default();
				inputs.focus(Field::Property(i));
				if let Some(row) = book.visible(inputs).iter().position(|&n| n == i) {
					book.scroll.scroll_to_top_of_item(row);
				}
			}
			Command::Previous | Command::Next if book.records.len() > 1 => {
				let n = book.records.len();
				let id = if cmd == Command::Next {
					(book.id + 1) % n
				} else {
					(book.id + n - 1) % n
				};
				return self.leave_page(Command::Record(id));
			}
			Command::Records if !book.records.is_empty() => book.choose(None, inputs),
			Command::Records | Command::Previous | Command::Next => {}
			Command::FillArtwork => {
				let gallery = book.gallery(view, &self.root);
				let available = book.artwork_fields(inputs, gallery);
				anyhow::ensure!(
					!available.is_empty(),
					"Choose a new Civilopedia entry first. Installed artwork and filled paths take priority."
				);
				let mut items = book.suggestions(view, &self.root, Preview::Pedia);
				items.retain(|item| {
					available.iter().any(|(_, prefix, line)| {
						gallery
							.file(&format!("{prefix}{}", item.value), *line)
							.is_some()
					})
				});
				anyhow::ensure!(
					!items.is_empty(),
					"No matching files were found for the empty artwork fields."
				);
				book.choose(None, inputs);
				let picker = book.picker.as_mut().unwrap();
				picker.suggestions = Some(items);
				picker.active = 0;
				picker.scroll = ScrollHandle::new();
			}
			Command::Field(index) => {
				book.manual_scroll = false;
				inputs.focus(Field::Property(index));
				let preview = book.fields[index].preview;
				if preview == Preview::Strategies {
					book.read_inputs(inputs)?;
					let data = forms::write(&book.draft, &book.fields)?;
					let row = data.row(b"PRTO", book.record_id());
					book.choose(Some(index), inputs);
					book.picker.as_mut().unwrap().requirements = (0..strategy::NAMES.len())
						.map(|role| strategy::missing(row, role).join(", "))
						.collect();
					return Ok(());
				}
				if preview.suggestions() {
					let options = book.suggestions(view, &self.root, preview);
					if options.is_empty() {
						book.message = if preview == Preview::Leaders {
							"Choose a military leader and a specific civilization to see its names."
						} else {
							"No matching artwork was found. You can enter a custom value in the field."
						}
						.into();
						return Ok(());
					}
					let current = &inputs.field(Field::Property(index)).text;
					let selected = options
						.iter()
						.position(|s| s.value.eq_ignore_ascii_case(current))
						.unwrap_or(0);
					book.choose(Some(index), inputs);
					let p = book.picker.as_mut().unwrap();
					p.suggestions = Some(options);
					p.active = selected;
					p.scroll.scroll_to_item(selected);
					return Ok(());
				}
				if book.topic == Topic::Players
					&& matches!(book.fields[index].control, Control::Check)
					&& book.fields[index].label == forms::PLAYER_OVERRIDES
				{
					book.player_overrides(index, inputs, &view.defaults, OverrideSource::Ask)?;
					if book.confirm.is_some() {
						self.confirm_choice = 1;
					}
					return Ok(());
				}
				let field = &mut book.fields[index];
				match field.control {
					Control::Check => {
						field.value = Value::Int((field.value.int() == 0) as i32);
						if book.topic == Topic::Players && field.label == forms::HUMAN_PLAYER {
							let human = field.value.int() != 0;
							book.refresh_player_civs(&view.defaults, human);
							return Ok(());
						}
						if let Some(message) =
							forms::link_options(book.topic, &mut book.fields, index)
						{
							book.message = message;
						}
						map::linked(
							&mut book.fields,
							index,
							&Catalog {
								data: &book.draft,
								defaults: &view.defaults,
							},
						);
						forms::placed::refresh_strategy(
							&mut book.fields,
							index,
							&Catalog {
								data: &book.draft,
								defaults: &view.defaults,
							},
						);
					}
					Control::Pick(_) | Control::Many(_) => book.choose(Some(index), inputs),
					_ => {}
				}
			}
			Command::Select(id) => {
				let p = book.picker.as_ref().unwrap();
				if let Some(items) = &p.suggestions {
					let value = items[id as usize].value.clone();
					let field = p.field;
					book.close_picker(inputs, false);
					if let Some(i) = field {
						inputs.set_value(Field::Property(i), &value);
						book.text_changed(inputs, i);
						inputs.focus(Field::Property(i));
					} else {
						let count =
							book.fill_artwork(inputs, book.gallery(view, &self.root), &value);
						book.message = format!(
							"Filled {count} missing artwork paths from {value}. Review them before applying."
						);
						let i = book
							.fields
							.iter()
							.position(|f| matches!(f.preview, Preview::Embedded(..)))
							.unwrap();
						inputs.fields[0] = TextField::default();
						book.focus(inputs, i);
					}
				} else if p.replacements.is_some() {
					return self.update_book(Command::Remove(id));
				} else if let Some(i) = book.picker.as_ref().unwrap().field {
					if book.multiple() {
						let allowed = book.fields[i].selected(id) || p.requirement(id).is_empty();
						if let Some(index) =
							book.matching(inputs).iter().position(|&(k, _)| k == id)
						{
							book.picker.as_mut().unwrap().active = index;
						}
						if allowed {
							book.fields[i].toggle(id);
						}
					} else {
						if book.topic == Topic::Players
							&& book.fields[i].preview == Preview::Record(b"RACE")
						{
							book.close_picker(inputs, false);
							if let Some(from) =
								scenario::assigned_player(&book.draft, book.record_id(), id)
							{
								book.confirm = Some(Command::Transfer(i, id, from));
								self.confirm_choice = 1;
							} else {
								book.assign_player(i, id, &view.defaults);
							}
							return Ok(());
						}
						if let Some(kind) = book.fields[i].category() {
							let same = book.fields[i].selected(id);
							book.close_picker(inputs, false);
							if !same {
								return self.update_book(Command::Reclassify(i, kind, id));
							}
							return Ok(());
						}
						book.fields[i].value = Value::Int(id);
						map::linked(
							&mut book.fields,
							i,
							&Catalog {
								data: &book.draft,
								defaults: &view.defaults,
							},
						);
						forms::placed::refresh_strategy(
							&mut book.fields,
							i,
							&Catalog {
								data: &book.draft,
								defaults: &view.defaults,
							},
						);
						if book.fields[i].parameter() == Some(Key::Size) {
							let catalog = Catalog {
								data: &book.draft,
								defaults: &view.defaults,
							};
							for (key, n) in map::preset(&catalog, id) {
								if let Some(j) =
									book.fields.iter().position(|f| f.parameter() == Some(key))
								{
									inputs.set_value(Field::Property(j), &n.to_string());
								}
							}
						}
						book.close_picker(inputs, false);
					}
				} else {
					book.close_picker(inputs, false);
					let index = book.record_position(id);
					return self.leave_page(Command::Record(index));
				}
			}
			Command::SelectAll(selected) => {
				let i = book.picker.as_ref().unwrap().field.unwrap();
				let ids: Vec<_> = book.matching(inputs).iter().map(|p| p.0).collect();
				for id in ids {
					if book.fields[i].selected(id) != selected
						&& (!selected || book.picker.as_ref().unwrap().requirement(id).is_empty())
					{
						book.fields[i].toggle(id);
					}
				}
			}
			Command::Back | Command::Done => {
				let confirmation = book.confirm.take();
				if confirmation.is_none() {
					let units_changed = cmd == Command::Done
						&& book.topic == Topic::Players
						&& book.picker.as_ref().and_then(|p| p.field).is_some_and(|i| {
							let field = &book.fields[i];
							field.label == forms::STARTING_UNIT_TYPES && field.changed()
						});
					book.close_picker(inputs, cmd == Command::Back);
					if units_changed {
						book.refresh_starting_units(inputs, &view.defaults)?;
					}
				} else if let Some(Command::Create(how)) = confirmation {
					inputs.focus(Field::Book(Command::Add(how)));
				} else if matches!(confirmation, Some(Command::Remove(_))) {
					inputs.focus(Field::Book(Command::Delete));
				} else if let Some(action @ (Command::Reset | Command::Players)) = confirmation {
					inputs.focus(Field::Book(action));
				} else if let Some(
					Command::Reclassify(index, ..)
					| Command::Transfer(index, ..)
					| Command::CopyDefaults(index),
				) = confirmation
				{
					inputs.focus(Field::Property(index));
				} else if book.topic == Topic::Rule(b"TERR") {
					if let Some(i) = book.fields.iter().position(Setting::changed) {
						inputs.fields[0] = TextField::default();
						book.focus(inputs, i);
					}
				} else if let Some(reduction) = book.reduction(inputs) {
					book.focus(inputs, reduction.index);
				} else if let Some(&first) = book.visible(inputs).first() {
					book.focus(inputs, first);
				}
			}
			Command::Players | Command::Reset => {
				let customized = book.draft.has(b"LEAD");
				if customized && book.confirm.is_none() {
					book.confirm = Some(cmd);
					self.confirm_choice = 1;
					return Ok(());
				}
				book.confirm = None;
				if customized && cmd == Command::Players {
					book.draft.remove_section(b"LEAD");
				} else {
					let n = Catalog {
						data: &book.draft,
						defaults: &view.defaults,
					}
					.slots();
					resize_players(&mut book.draft, &view.defaults, n, true)?;
				}
				book.load(&view.defaults, inputs, 0);
			}
			Command::Revert => {
				let before = view.document.data().clone();
				book.revert(&self.root, view, inputs)?;
				self.finish_settings(cmd, &before);
			}
			Command::Apply | Command::Ok => {
				if let Topic::Map(task) = book.topic {
					book.read_inputs(inputs)?;
					let catalog = Catalog {
						data: view.document.data(),
						defaults: &view.defaults,
					};
					match task.apply(&self.root, &catalog, &book.fields)? {
						map::Outcome::Paint(brush) => {
							self.tools.pane = Pane::Map;
							self.tools.diameter = brush.diameter;
							self.tools.mode = Mode::Paint(brush);
							if brush.uses_owner() {
								self.tools.owner = brush.owner;
							}
							if matches!(brush.kind, Kind::Terrain(_)) {
								self.preferences.options.random_grass = brush.scatter;
								self.preferences.save()?;
							}
							self.tools.message = shortcut_label(if self.tools.can_fill() {
								"Press Enter to paint the selection. Escape cancels."
							} else if brush.kind == Kind::Overlay(Overlay::River) {
								"Drag along edges. Shift reverses the brush. Alt+Arrow picks a corner."
							} else {
								"1–4 change brush size. Ctrl+drag pans."
							});
						}
						map::Outcome::Overview(owner) => {
							view.overview = Overview::Owner(owner);
							self.preferences.options.panel = true;
							self.preferences.options.minimap = true;
							self.preferences.save()?;
						}
						map::Outcome::Active(owner) => {
							self.tools.set_owner(&catalog, owner);
						}
						map::Outcome::Brush(placement, owner) => {
							self.tools.pane = Pane::Map;
							self.tools.mode = Mode::Place(placement);
							self.tools.deselect();
							self.tools.owner = owner;
							self.tools.message = "Click a tile or press Enter to place.".into();
						}
						map::Outcome::Document(draft) => {
							let focus = match task {
								Task::Assign(target) => target.first_object(catalog.data),
								Task::Place(placement, _, Some(_)) => {
									Some(placement.first_new_object(catalog.data))
								}
								_ => None,
							};
							view.apply(&self.root, draft)?;
							self.tools.reset();
							self.tools.selection =
								focus.map_or(Selection::Automatic, Selection::Object);
						}
					}
					self.book = None;
					self.popup = None;
					self.changed_world(task.creates() || task == Task::Crop);
					return Ok(());
				}
				return self.leave_page(cmd);
			}
		}
		Ok(())
	}

	fn leave_page(&mut self, cmd: Command) -> Result<()> {
		let book = self.book.as_mut().unwrap();
		let view = self.view.as_mut().unwrap();
		let inputs = &mut self.inputs;
		if cmd == Command::Ok && !book.edited(inputs) {
			let before = view.document.data().clone();
			self.finish_settings(cmd, &before);
			return Ok(());
		}
		let mut draft = book.updated(inputs)?;
		if book.topic == Topic::Rule(b"TERR") && !book.records.is_empty() {
			let effects =
				crate::paint::apply_terrain_rules(&book.draft, &mut draft, book.record_id())?;
			if book.confirm.take() != Some(cmd) && !effects.is_empty() {
				book.message = effects;
				book.changes = ScrollHandle::new();
				book.confirm = Some(cmd);
				self.confirm_choice = 1;
				return Ok(());
			}
		}
		let next = match cmd {
			Command::Page(topic) => {
				book.topic = topic;
				Some(0)
			}
			Command::Record(index) => Some(index),
			Command::Ok | Command::Apply => None,
			_ => unreachable!(),
		};
		if let Some(index) = next {
			let retain_record_focus =
				inputs.active == Field::Book(Command::Records) && matches!(cmd, Command::Record(_));
			book.draft = draft;
			book.load(&view.defaults, inputs, index);
			if retain_record_focus {
				inputs.focus(Field::Book(Command::Records));
			}
			return Ok(());
		}
		let before = view.document.data().clone();
		book.apply(&self.root, view, draft)?;
		if cmd == Command::Apply {
			book.reload(&view.defaults, inputs);
		}
		self.finish_settings(cmd, &before);
		Ok(())
	}
	fn finish_settings(&mut self, cmd: Command, before: &Biq) {
		let book = self.book.as_ref().unwrap();
		if matches!(book.topic, Topic::Units(_)) {
			self.tools.selection = Selection::Object(Object {
				tag: b"UNIT",
				id: book.record_id(),
			});
		} else {
			self.tools
				.reconcile(before, &self.view.as_ref().unwrap().catalog());
		}
		if cmd == Command::Ok {
			self.book = None;
			self.popup = None;
		}
		self.changed_world(false);
	}
}

fn cmd(cx: &mut Context<Editor>, id: impl Into<String>, action: Command) -> Stateful<Div> {
	button(cx, id, Action::Book(action))
}
impl Editor {
	fn sample(&self, preview: Preview, id: i32, text: &str, side: f32) -> Option<Div> {
		let view = self.view.as_ref()?;
		let book = self.book.as_ref()?;
		let gallery = || book.gallery(view, &self.root);
		let picture = match preview {
			Preview::Team => {
				return gallery().colors.get(id as usize).map(|&c| dot(c, 15.));
			}
			Preview::Record(tag) => {
				if book.topic == Topic::Rule(tag)
					&& id == book.record_id() as i32
					&& let Some(i) = book.fields.iter().position(|f| {
						if matches!(tag, b"PRTO" | b"GOOD") {
							matches!(f.preview, Preview::Icon(_))
						} else {
							f.preview == Preview::Pedia
						}
					}) {
					let value = &self.inputs.field(Field::Property(i)).text;
					return self.sample(
						book.fields[i].preview,
						value.parse().unwrap_or(-1),
						value,
						side,
					);
				}
				gallery().record(&book.catalog(view), tag, id)?
			}
			Preview::Icon(tag) => gallery().icon(tag, id)?,
			Preview::Pedia => {
				let current = book
					.fields
					.iter()
					.position(|f| f.preview == Preview::Pedia)
					.is_some_and(|i| {
						self.inputs
							.field(Field::Property(i))
							.text
							.eq_ignore_ascii_case(text)
					});
				let custom = current
					.then(|| {
						let index = book
							.fields
							.iter()
							.position(|f| f.preview == Preview::Embedded("ICON_", 1))?;
						let path = &self.inputs.field(Field::Property(index)).text;
						if gallery().installed(&format!("ICON_{text}")) {
							return None;
						}
						gallery().picture_for_file(path)
					})
					.flatten();
				custom.or_else(|| gallery().pedia(text))?
			}
			_ => return None,
		};
		Some(
			div().size(px(side)).flex_none().child(
				img(picture)
					.size_full()
					.object_fit(gpui::ObjectFit::Contain),
			),
		)
	}
	pub(super) fn combo_overlay(
		&self,
		bounds: Bounds<Pixels>,
		height: f32,
		cx: &mut Context<Self>,
	) -> Div {
		use gpui::Anchor;
		let book = self.book.as_ref().unwrap();
		let (anchor, corner) = if book.picker.as_ref().unwrap().field.is_some() {
			(Anchor::TopRight, Anchor::BottomRight)
		} else {
			(Anchor::TopLeft, Anchor::BottomLeft)
		};
		let room = f32::from(bounds.top()).max(height - f32::from(bounds.bottom()));
		div()
			.absolute()
			.inset_0()
			.child(div().absolute().inset_0().occlude().on_any_mouse_down(
				cx.listener(|v, _, _, cx| v.act(Action::Book(Command::Back), cx)),
			))
			.child(
				gpui::anchored()
					.anchor(anchor)
					.attach(bounds, corner)
					.offset(gpui::point(px(0.), px(3.)))
					.snap_to_window_with_margin(px(5.))
					.child(
						self.settings_picker(book, room, Some(bounds.size.width), cx)
							.occlude(),
					),
			)
	}
	fn settings_picker(
		&self,
		book: &Book,
		height: f32,
		combo: Option<Pixels>,
		cx: &mut Context<Self>,
	) -> Div {
		let picker = book.picker.as_ref().unwrap();
		let field = picker.field.map(|i| &book.fields[i]);
		let many = book.multiple();
		let choices = book.matching(&self.inputs);
		let active = self.inputs.active;
		let current = choices.get(picker.active).map(|p| p.0);
		let mut list = col()
			.pr(px(14.))
			.gap(px(2.))
			.id("options")
			.track_scroll(&picker.scroll)
			.overflow_y_scroll()
			.min_h_0();
		if choices.is_empty() {
			let message = field
				.and_then(Setting::dependency_hint)
				.unwrap_or("No matching choices");
			list = list.child(muted(message).whitespace_normal().p(px(12.)));
		}
		let preview = field.map_or_else(
			|| match book.topic {
				Topic::Rule(tag) => Preview::Record(tag),
				_ => Preview::None,
			},
			|f| f.preview,
		);
		for (i, (id, name)) in choices.into_iter().enumerate() {
			let (selected, picture) = if let Some(items) = &picker.suggestions {
				let item = &items[id as usize];
				let selected = picker.field.is_some_and(|index| {
					self.inputs
						.field(Field::Property(index))
						.text
						.eq_ignore_ascii_case(&item.value)
				});
				let art = if item.picture.is_empty() {
					self.sample(preview, id, "", 29.)
				} else {
					self.sample(Preview::Pedia, id, &item.picture, 29.)
				};
				(selected, art)
			} else {
				(
					field.map_or(
						picker.replacements.is_none() && id == book.record_id() as i32,
						|f| f.selected(id),
					),
					self.sample(preview, id, "", 29.),
				)
			};
			let missing = picker.requirement(id);
			let item = if let Some(team) =
				field.and_then(|f| forms::alliances::other_team(&book.fields, f, id))
			{
				row()
					.flex_1()
					.min_w_0()
					.gap(px(8.))
					.child(div().flex_none().child(name.to_owned()))
					.child(div().flex_1())
					.child(
						muted(if selected {
							format!("Moves from {team}")
						} else {
							format!("In {team}")
						})
						.truncate()
						.when(selected, |b| b.text_color(rgb(accent(cx)))),
					)
			} else if missing.is_empty() {
				div()
					.flex_1()
					.min_w_0()
					.whitespace_normal()
					.child(name.to_owned())
			} else {
				col()
					.flex_1()
					.min_w_0()
					.whitespace_normal()
					.py(px(5.))
					.child(
						div()
							.text_color(rgb(if selected { accent(cx) } else { MUTED }))
							.child(name.to_owned()),
					)
					.child(muted(format!("Needs {missing}")).whitespace_normal())
			};
			list = list.child(
				control(format!("choice-{i}"))
					.relative()
					.on_click(cx.listener(move |v, e: &gpui::ClickEvent, _, cx| {
						if many {
							v.inputs.focus(Field::List);
						}
						if combo.is_some() || many || e.click_count() >= 2 {
							v.act(Action::Book(Command::Select(id)), cx);
						} else {
							v.book.as_mut().unwrap().picker.as_mut().unwrap().active = i;
							v.inputs.focus(Field::List);
							cx.notify();
						}
					}))
					.flex_none()
					.w_full()
					.justify_start()
					.h_auto()
					.min_h(px(34.))
					.py(px(4.))
					.gap(px(10.))
					.focus_ring(i == picker.active && active == Field::List, cx)
					.when(i == picker.active, |b| {
						b.bg(rgb(ACTIVE)).child(selection_marker(cx))
					})
					.when(many, |b| b.child(properties::mark(cx, selected)))
					.when_some(picture, |b, art| b.child(art))
					.child(item)
					.when(!many && selected, |b| {
						b.child(icon("check", 16., accent(cx)))
					}),
			);
		}
		let title = if picker.field.is_none() && picker.suggestions.is_some() {
			"Choose a source for missing artwork".into()
		} else if picker.replacements.is_some() {
			format!("Replace uses of {}", book.records[book.id].1)
		} else {
			field.map_or_else(|| book.topic.title().to_string(), |f| f.label.clone())
		};
		let search = row().gap(px(10.)).flex_none().child(muted("Find")).child(
			div()
				.flex_1()
				.min_w_0()
				.child(self.input_field(Field::Search, cx)),
		);
		let list = col()
			.relative()
			.min_h_0()
			.child(list)
			.child(scrollbar("choices-track", &picker.scroll));
		let panel = col()
			.bg(rgb(BG))
			.border_1()
			.border_color(rgb(LINE))
			.rounded(px(7.))
			.shadow_lg();
		if let Some(width) = combo {
			// Keep the filter in place while narrowing a list above its control.
			let rows = match field.map(|f| &f.control) {
				Some(Control::Pick(choices)) => choices.len(),
				_ => book.records.len(),
			};
			let item_height = if preview == Preview::None { 36. } else { 41. };
			let available = (height - 68.).min(410.);
			let count = (available / item_height).floor().min(rows.max(1) as f32);
			return panel
				.w(width.clamp(px(288.), px(540.)))
				.h(px(58. + count * item_height))
				.p(px(7.))
				.gap(px(6.))
				.border_color(rgb(OUTLINE))
				.child(search)
				.child(list.flex_1());
		}
		let filtered = !self.inputs.field(Field::Search).text.trim().is_empty();
		let mut buttons = row().flex_none().gap(px(8.));
		if many {
			for (select, id, label) in [
				(
					true,
					"all",
					if filtered {
						"Select matches"
					} else {
						"Select all"
					},
				),
				(
					false,
					"none",
					if filtered {
						"Clear matches"
					} else {
						"Clear all"
					},
				),
			] {
				let cmd = Command::SelectAll(select);
				buttons = buttons.child(
					dialog_button(cx, id, Action::Book(cmd), current.is_some())
						.focus_ring(active == Field::Book(cmd), cx)
						.tooltip(tip(format!(
							"{label} ({})",
							if select { "Ctrl+A" } else { "Ctrl+Shift+A" }
						)))
						.child(label),
				);
			}
		}
		let minimum = book.unmet_playable_minimum(&self.inputs);
		let accept = if many {
			minimum.is_none().then_some(Command::Done)
		} else {
			current.map(Command::Select)
		};
		panel
			.w(px(540.))
			.max_h(px(height - 42.))
			.p(px(16.))
			.gap(px(11.))
			.child(
				row()
					.gap(px(12.))
					.flex_none()
					.child(
						header(title)
							.flex_1()
							.min_w_0()
							.truncate()
							.text_size(px(17.)),
					)
					.when(many, |b| {
						let count = field.unwrap().value.list().len();
						if let Some(n) = minimum {
							b.child(
								muted(format!("{count} selected · {n} required"))
									.text_color(rgb(accent(cx))),
							)
						} else {
							b.child(muted(format!("{count} selected")))
						}
					})
					.child(help_button(cx)),
			)
			.when(!picker.filter.hint().is_empty(), |b| {
				b.child(muted(picker.filter.hint()).flex_none())
			})
			.when(
				picker.replacements.is_some() && !book.message.is_empty(),
				|b| b.child(div().flex_none().child(book.message.clone())),
			)
			.child(search)
			.child(list.h(px((height - 245.).clamp(160., 480.).min(
				match field.map(|f| &f.control) {
					Some(Control::Many(c)) if preview == Preview::None => {
						(c.len() as f32 * 36.).max(96.)
					}
					_ => 480.,
				},
			))))
			.child(rule())
			.child(
				buttons
					.child(div().flex_1())
					.child(
						dialog_button(cx, "back", Action::Book(Command::Back), true)
							.focus_ring(active == Field::Cancel, cx)
							.child("Cancel"),
					)
					.child(
						if let Some(cmd) = accept {
							primary(cx, "done", Action::Book(cmd))
								.primary_focus(active == Field::Accept)
						} else {
							dialog_button(cx, "done", Action::Dismiss, false)
						}
						.child(if many { "OK" } else { "Select" }),
					),
			)
	}
	fn setting(&self, i: usize, setting: &Setting, heading: bool, cx: &mut Context<Self>) -> Div {
		let active = self.inputs.active == Field::Property(i);
		let mut block = col().flex_none().w_full();
		let book = self.book.as_ref().unwrap();
		let focus = self.inputs.active;
		if heading {
			block = block.child(
				row()
					.px(px(6.))
					.py(px(7.))
					.child(header(setting.group.clone()).text_color(rgb(accent(cx))))
					.when(matches!(setting.preview, Preview::Embedded(..)), |b| {
						b.child(div().flex_1()).child(
							cmd(cx, "fill-art", Command::FillArtwork)
								.bg(rgb(BUTTON))
								.focus_ring(focus == Field::Book(Command::FillArtwork), cx)
								.tooltip(tip("Fill missing artwork (Ctrl+Shift+K)"))
								.child("Fill from…"),
						)
					}),
			);
		}
		let item = row()
			.gap(px(12.))
			.py(px(5.))
			.px(px(6.))
			.w_full()
			.rounded(px(4.))
			.when(active, |b| b.bg(rgb(BUTTON)));
		let label = div().flex_1().min_w_0().child(setting.label.clone());
		let item = match &setting.control {
			Control::Number(_) | Control::Text(_) => {
				let input = self
					.input_field(Field::Property(i), cx)
					.capture_any_mouse_down(
						cx.listener(|v, _, _, _| v.book.as_mut().unwrap().manual_scroll = false),
					);
				let line = matches!(
					setting.control,
					Control::Text(TextMode::Paragraph | TextMode::Lines)
				);
				if line {
					col()
						.gap(px(6.))
						.px(px(6.))
						.py(px(5.))
						.child(setting.label.clone())
						.child(input)
				} else {
					let text = &self.inputs.field(Field::Property(i)).text;
					let picture =
						self.sample(setting.preview, text.parse().unwrap_or(-1), text, 35.);
					let choose =
						book.has_chooser(self.view.as_ref().unwrap(), &self.root, setting.preview);
					let number = matches!(setting.control, Control::Number(_));
					let missing = picture.is_none() && matches!(setting.preview, Preview::Icon(_));
					let group = row()
						.w(px(if number && !choose { 176. } else { 288. }))
						.flex_none()
						.gap(px(5.))
						.child(div().flex_1().min_w_0().child(input))
						.when(number, |b| {
							b.child(spinner(cx, format!("step-{i}"), |step| {
								Action::Book(Command::Step(i, step))
							}))
						})
						.when(choose, |b| {
							b.child(
								cmd(cx, format!("browse-{i}"), Command::Field(i))
									.bg(rgb(BUTTON))
									.focus_ring(focus == Field::Book(Command::Field(i)), cx)
									.tooltip(tip("Choose from list (Alt+Down)"))
									.child("Choose…"),
							)
						});
					item.child(label)
						.when_some(picture, |b, art| b.child(art))
						.when(missing, |b| {
							b.child(muted("No image").text_color(rgb(TEXT)))
						})
						.child(group)
				}
			}
			Control::Check => div().child(
				item.relative()
					.id(("check", i))
					.min_h(px(34.))
					.px(px(9.))
					.hover(|b| b.bg(rgb(OVER)))
					.when(active, |b| b.child(selection_marker(cx)))
					.child(properties::mark(cx, setting.value.int() != 0))
					.child(label)
					.on_click(
						cx.listener(move |v, _, _, cx| v.act(Action::Book(Command::Field(i)), cx)),
					),
			),
			Control::Pick(choices) | Control::Many(choices) => {
				let name = match &setting.value {
					Value::List(ids) if ids.is_empty() => "None".into(),
					Value::List(ids) if ids.len() > 2 => format!("{} selected", ids.len()),
					Value::List(ids) => choices
						.iter()
						.filter(|(k, _)| ids.contains(k))
						.map(|(_, s)| s.as_str())
						.collect::<Vec<_>>()
						.join(", "),
					Value::Int(id) => match choices.iter().find(|(k, _)| k == id) {
						Some((_, name)) => name.clone(),
						None if book.topic == Topic::Players
							&& setting.preview == Preview::Record(b"RACE") =>
						{
							let catalog = self.view.as_ref().unwrap().catalog();
							let races = catalog.source(b"RACE").rows(b"RACE");
							races.get(*id as usize).map_or_else(
								|| "As stored".into(),
								|race| {
									let name =
										crate::catalog::record_name(b"RACE", *id as usize, race);
									format!("{name} (not playable)")
								},
							)
						}
						None => "As stored".into(),
					},
					_ => unreachable!(),
				};
				item.child(label).child(
					cmd(cx, format!("open-{i}"), Command::Field(i))
						.relative()
						.child(book.measure_combo(Some(i)))
						.bg(rgb(BAR))
						.h(px(38.))
						.w(px(288.))
						.flex_none()
						.tooltip(tip(name.clone()))
						.border_1()
						.border_color(rgb(
							if active || book.picker.as_ref().is_some_and(|p| p.field == Some(i)) {
								accent(cx)
							} else {
								OUTLINE
							},
						))
						.when_some(
							if let Value::Int(id) = setting.value {
								self.sample(setting.preview, id, "", 28.)
							} else {
								None
							},
							|b, art| b.child(art),
						)
						.child(div().flex_1().min_w_0().truncate().child(name))
						.when(matches!(setting.control, Control::Pick(_)), |b| {
							b.child(icon("down", 14., MUTED))
						})
						.when(matches!(setting.control, Control::Many(_)), |b| {
							b.child(muted("Select…"))
						}),
				)
			}
		};
		let mut block = block.child(item);
		if let Control::Pick(choices) | Control::Many(choices) = &setting.control
			&& let Some(index) = search::choice(setting, &self.inputs)
		{
			let (id, name) = &choices[index];
			let status = if setting.selected(*id) {
				"selected"
			} else {
				"not selected"
			};
			block = block.child(
				muted(format!("{name} · {status}"))
					.pt(px(3.))
					.px(px(6.))
					.pb(px(6.))
					.text_color(rgb(TEXT)),
			);
		}
		block.when(!setting.hint.is_empty(), |b| {
			b.child(muted(setting.hint.clone()).px(px(6.)).pt(px(3.)).pb(px(5.)))
		})
	}
	pub(super) fn book_window(&self, height: f32, cx: &mut Context<Self>) -> Div {
		let book = self.book.as_ref().unwrap();
		if book.picker.is_some() && book.combo().is_none() {
			return self.settings_picker(book, height, None, cx);
		}
		if let Some(action) = book.confirm {
			if let Command::Create(how) = action {
				let title = match how {
					Creation::New => format!("Add to {}", book.topic.title()),
					Creation::Copy => {
						let name = &book.records[book.record_position(book.template() as i32)].1;
						format!("Add a copy of {name}")
					}
				};
				let info = match (how, book.topic) {
					(_, Topic::Rule(b"WSIZ")) if !book.draft.extended_format() => {
						"Adding a sixth world size requires Eighty Shields (BIQ 13.01). Save will suggest a separate file."
					}
					(Creation::New, Topic::Rule(b"RACE")) => {
						"The new civilization starts with access to all units, a city named after it, and no leader or artwork. Use Add copy to start with another civilization’s settings."
					}
					(Creation::Copy, Topic::Rule(b"RACE")) => {
						"The new civilization will be playable. It starts with the same leader, artwork, unit access, city names, and traits."
					}
					_ => "",
				};
				let active = self.inputs.active;
				let can_add = !self.inputs.field(Field::Search).text.trim().is_empty();
				let (label, add) = book.confirmation(action)[0];
				return dialog_panel(530.)
					.child(dialog_title(title))
					.child(col().gap(px(6.)).child(muted("New name")).child(self.input_field(Field::Search, cx)))
					.when(!info.is_empty(), |b| b.child(muted(info)))
					.when(book.needs_expansion(), |b| {
						b.child("Adding a 32nd playable civilization converts this scenario to BIQ 13.00. The original game and editor cannot open it. Save will suggest a separate file.")
					})
					.when(!book.message.is_empty(), |b| b.child(book.message.clone()))
					.child(row().gap(px(8.)).justify_end()
						.child(dialog_button(cx, "cancel", Action::Book(Command::Back), true)
							.focus_ring(active == Field::Cancel, cx)
							.child("Cancel"))
						.child(if can_add {
							primary(cx, "add", add).primary_focus(active == Field::Accept)
						} else {
							dialog_button(cx, "add", add, false)
						}.child(label)));
			}
			let review = |question: String, why: &str, cx: &mut Context<Self>| {
				dialog_panel(525.)
					.child(dialog_title(question))
					.child(why.to_owned())
					.when(!book.message.is_empty(), |b| {
						b.child(
							div()
								.relative()
								.child(
									div()
										.id("affected-links")
										.track_scroll(&book.changes)
										.max_h(px(205.))
										.overflow_y_scroll()
										.pr(px(12.))
										.text_color(rgb(TEXT))
										.child(book.message.clone()),
								)
								.child(scrollbar("changes-track", &book.changes)),
						)
					})
					.child(self.choice_buttons(&book.confirmation(action), cx))
			};
			if let Command::Transfer(index, civ, from) = action {
				let Control::Pick(choices) = &book.fields[index].control else {
					unreachable!()
				};
				let name = &choices.iter().find(|p| p.0 == civ).unwrap().1;
				return review(
					format!("Move {name} to Player {}?", book.record_id() + 1),
					&format!(
						"Player {} will become Unassigned. Cities, units, and starts assigned to player slots stay with their slots. Those assigned to {name} will follow the civilization.",
						from + 1
					),
					cx,
				);
			}
			if let Command::CopyDefaults(_) = action {
				return review(
					"Which settings should this player start with?".to_owned(),
					"Copying the civilization’s defaults replaces the saved overrides. You can edit the values after choosing.",
					cx,
				);
			}
			if let Command::Reclassify(index, kind, value) = action {
				let name = &book.records[book.id].1;
				let Control::Pick(options) = &book.fields[index].control else {
					unreachable!()
				};
				let label = &options.iter().find(|p| p.0 == value).unwrap().1;
				let (question, why) = match kind {
					Category::Era => (
						format!("Move {name} to {label} and remove prerequisites?"),
						"Advances can only require others in their own era or advances with no era.",
					),
					Category::Building => (
						format!("Change {name} to the {label} category?"),
						if crate::biq::number(book.draft.row(b"BLDG", book.record_id()), 212) >= 0 {
							"A spaceship part cannot also be a wonder."
						} else {
							"Only great wonders can give buildings to other cities or double another building’s happiness."
						},
					),
					Category::Part => (
						format!("Assign {name} to spaceship part {}?", value + 1),
						"Spaceship parts are improvements. Other building effects are preserved.",
					),
					Category::Unit => (
						format!("Change {name} to the {label} class?"),
						"The new class changes which tiles, upgrades, and roles this unit can use.",
					),
					Category::Resource => (
						format!("Change {name} to a bonus resource?"),
						"Bonus resources cannot be traded or required for production.",
					),
				};
				return review(question, why, cx);
			}
			if let Command::Remove(id) = action {
				let message = if book.message.is_empty() {
					"No other entries refer to this rule.".into()
				} else if id < 0 {
					"The editor will remove this entry from lists and clear the following uses."
						.into()
				} else {
					format!(
						"References to this entry will use {} instead.",
						book.records[book.record_position(id)].1
					)
				};
				return review(format!("Delete {}?", book.records[book.id].1), &message, cx);
			}
			if book.topic == Topic::Rule(b"TERR") {
				let name = &book.records[book.id].1;
				return review(
					format!("Change the terrain rules for {name}?"),
					"These objects and features would no longer be allowed. Applying this change removes them from the map.",
					cx,
				);
			}
			if let Some(reduction) = book.reduction(&self.inputs) {
				if book.topic == Topic::Scenario {
					return review(
						format!("Remove {}?", reduction.range("Player")),
						"This removes their civilization assignments, starting units, and leader settings.",
						cx,
					);
				}
				let why = if book.message.is_empty() {
					"This removes the required quantities for these parts."
				} else {
					"This removes the required quantities and clears the following spaceship part assignments. The buildings stay in the scenario."
				};
				return review(
					format!("Remove spaceship {}?", reduction.range("part")),
					why,
					cx,
				);
			}
			return dialog_panel(490.)
				.child(dialog_title(if action == Command::Reset {
					"Reset players to scenario defaults?"
				} else {
					"Remove custom players?"
				}))
				.child("This replaces the current slot assignments, starting units, and leader settings when you apply your changes.")
				.child(self.choice_buttons(&book.confirmation(action), cx));
		}
		let standalone = book.topic.pages().is_empty();
		let view = self.view.as_ref().unwrap();
		let title = match book.topic {
			Topic::Units(i) | Topic::Map(Task::Tile(i) | Task::Place(_, _, Some(i))) => {
				let (x, y) = view.world.as_ref().unwrap().coords(i);
				format!("{} · {x}, {y}", book.topic.title())
			}
			Topic::Map(Task::Assign(target)) => {
				format!("Change owner · {}", target.label(&view.catalog()))
			}
			Topic::Rule(_) => "Edit rules".to_owned(),
			Topic::Map(task) => task.title().to_owned(),
			_ => "Scenario properties".to_owned(),
		};
		let compact = book.compact();
		let sections = book.sections();
		let navigation = !sections.is_empty();
		let mut nav = col()
			.id("sections")
			.w(px(224.))
			.flex_none()
			.h_full()
			.bg(rgb(BAR))
			.p(px(8.))
			.pr(px(14.))
			.gap(px(2.))
			.track_scroll(&book.nav)
			.overflow_y_scroll();
		let task = if let Topic::Map(task) = book.topic {
			Some(task)
		} else {
			None
		};
		let partial =
			matches!(book.topic, Topic::Rule(_)) && transfer::partial_rules(view.document.data());
		let visible = book.visible(&self.inputs);
		let current = book.current_section(&self.inputs, &visible);
		let active = self.inputs.active;
		for (index, (label, action)) in sections.into_iter().enumerate() {
			let page = matches!(action, Command::Page(_));
			let selected = action == Command::Page(book.topic) || index == current;
			let focused = active == Field::Section(index);
			nav = nav.child(
				cmd(cx, format!("section-{index}"), action)
					.relative()
					.flex_none()
					.justify_start()
					.focus_ring(focused, cx)
					.when(page && selected, |b| {
						b.bg(rgb(ACTIVE)).font_weight(FontWeight::SEMIBOLD)
					})
					.when(!page, |b| {
						b.h(px(28.))
							.text_size(px(12.))
							.when(!standalone, |b| b.ml(px(9.)))
							.text_color(rgb(if selected { accent(cx) } else { MUTED }))
							.hover(|b| b.text_color(rgb(TEXT)))
					})
					.when(index == current, |b| {
						b.bg(rgb(ACTIVE)).child(selection_marker(cx))
					})
					.child(div().truncate().child(label.to_owned()))
					.tooltip(tip(label.to_owned())),
			);
		}
		if navigation && book.nav_row.replace(Some(current)) != Some(current) {
			book.nav.scroll_to_item(current);
		}
		let mut body = col()
			.flex_1()
			.min_w_0()
			.min_h_0()
			.gap(px(10.))
			.py(px(12.))
			.pl(px(10.))
			.pr(px(4.))
			.when(!compact, |b| b.h_full());
		let mut bar = row().gap(px(6.)).flex_none().pl(px(6.)).pr(px(20.));
		let record_actions = book.record_actions();
		let show_bar = !record_actions.is_empty() || !book.records.is_empty();
		if !book.records.is_empty() {
			let name = if matches!(book.topic, Topic::Rule(_)) {
				let name = &self.inputs.field(Field::Property(0)).text;
				if name.is_empty() {
					"Unnamed".to_owned()
				} else {
					name.clone()
				}
			} else {
				book.records[book.id].1.clone()
			};
			let previous = Command::Previous;
			let next = Command::Next;
			bar = bar
				.when(book.records.len() > 1, |b| {
					b.child(
						cmd(cx, "prev", previous)
							.focus_ring(active == Field::Book(previous), cx)
							.tooltip(tip("Previous entry (Ctrl+Page Up)"))
							.child(icon("left", 15., TEXT)),
					)
				})
				.child(
					cmd(cx, "record", Command::Records)
						.relative()
						.child(book.measure_combo(None))
						.bg(rgb(BUTTON))
						.flex_1()
						.min_w_0()
						.h(px(36.))
						.gap(px(8.))
						.focus_ring(active == Field::Book(Command::Records), cx)
						.tooltip(tip(format!("{name} (Ctrl+L)")))
						.when_some(
							if let Topic::Rule(tag) = book.topic {
								self.sample(Preview::Record(tag), book.record_id() as i32, "", 26.)
							} else {
								None
							},
							|b, art| b.child(art),
						)
						.child(div().flex_1().min_w_0().truncate().child(name))
						.child(icon("down", 14., MUTED)),
				)
				.when(book.records.len() > 1, |b| {
					b.child(
						cmd(cx, "next", next)
							.focus_ring(active == Field::Book(next), cx)
							.tooltip(tip("Next entry (Ctrl+Page Down)"))
							.child(icon("right", 15., TEXT)),
					)
				});
		}
		for (action, label, help) in record_actions {
			bar = bar.child(
				cmd(cx, label, action)
					.bg(rgb(BUTTON))
					.focus_ring(active == Field::Book(action), cx)
					.tooltip(tip(help))
					.child(label),
			);
		}
		if book.fields.is_empty() {
			let message = if book.topic == Topic::Players {
				"The game assigns players at setup. Customize the slots to choose civilizations, human players, and starting conditions."
			} else {
				"This category has no entries."
			};
			body = body.child(div().px(px(6.)).child(message));
		}
		if show_bar {
			body = body.child(bar);
		}
		if !book.fields.is_empty() {
			if book.show_find(&self.inputs) {
				body = body.child(
					row()
						.gap(px(12.))
						.flex_none()
						.pl(px(6.))
						.pr(px(20.))
						.when(!standalone, |b| {
							b.child(header(book.topic.title()).text_size(px(16.)))
						})
						.child(div().flex_1())
						.child(muted("Find field"))
						.child(div().w(px(195.)).child(self.input_field(Field::Name, cx))),
				);
			}
			let mut list = col()
				.on_scroll(cx.listener(|v, _, _, _| {
					let book = v.book.as_mut().unwrap();
					book.manual_scroll = book.scroll.max_offset().y > px(0.);
				}))
				.id("values")
				.track_scroll(&book.scroll)
				.overflow_y_scroll()
				.min_h_0()
				.pr(px(14.))
				.gap(px(3.));
			let mut group = "";
			if visible.is_empty() {
				list = list.child(muted("No matching fields."));
			}
			let multiple_groups = book
				.fields
				.first()
				.is_some_and(|first| book.fields.iter().any(|other| other.group != first.group));
			for i in visible {
				let f = &book.fields[i];
				let heading = group != f.group
					&& f.group != book.topic.title()
					&& (matches!(f.preview, Preview::Embedded(..)) || multiple_groups);
				list = list.child(self.setting(i, f, heading, cx));
				group = &f.group;
			}
			let read = book.scroll.clone();
			let editor = cx.entity();
			let track = scrollbar::track(
				"settings-track",
				move |_| (-read.offset().y, read.max_offset().y),
				move |offset, cx| {
					editor.update(cx, |v, _| {
						let book = v.book.as_mut().unwrap();
						book.manual_scroll = true;
						book.scroll.set_offset(gpui::point(px(0.), -offset));
					})
				},
			);
			body = body.child(
				col()
					.relative()
					.when(!compact, |b| b.flex_1())
					.min_h_0()
					.child(list)
					.child(track),
			);
		}
		let panel = col()
			.w_full()
			.mx(px(18.))
			.max_w(px(if compact {
				620.
			} else if navigation {
				1010.
			} else {
				760.
			}))
			.max_h(px(height - 42.))
			.when(!compact, |b| b.h(px((height - 42.).min(864.))))
			.rounded(px(9.))
			.bg(rgb(BG))
			.shadow_lg()
			.border_1()
			.border_color(rgb(LINE))
			.overflow_hidden()
			.child(
				row()
					.flex_none()
					.h(px(47.))
					.px(px(16.))
					.child(dialog_title(title).flex_1().min_w_0().truncate())
					.gap(px(6.))
					.child(help_button(cx))
					.child(self.command(cx, "cross", Action::Dismiss)),
			)
			.child(rule())
			.child(
				row()
					.when(!compact, |b| b.flex_1())
					.min_h_0()
					.items_stretch()
					.when(navigation, |b| {
						b.child(
							div()
								.relative()
								.flex_none()
								.h_full()
								.child(nav)
								.child(scrollbar("sections-track", &book.nav)),
						)
					})
					.child(body),
			)
			.child(rule())
			.child(
				row()
					.flex_none()
					.min_h(px(55.))
					.px(px(15.))
					.py(px(9.))
					.gap(px(8.))
					.when(task.is_none(), |b| {
						b.child(
							dialog_button(
								cx,
								"revert",
								Action::Book(Command::Revert),
								book.can_revert(view, &self.inputs),
							)
							.focus_ring(active == Field::Book(Command::Revert), cx)
							.tooltip(tip("Revert all changes since opening this dialog (Alt+R)"))
							.child("Revert"),
						)
					})
					.child(
						if book.message.is_empty() && matches!(book.topic, Topic::Rule(_)) {
							muted(if transfer::inherited(view.document.data()) {
								"Editing a rule copies all installed rules into this scenario."
							} else if partial {
								"Apply to fill missing categories from the installed rules."
							} else {
								""
							})
							.flex_1()
						} else {
							muted(book.message.clone())
								.flex_1()
								.min_w_0()
								.text_color(rgb(TEXT))
						},
					)
					.child(
						dialog_button(cx, "cancel", Action::Dismiss, true)
							.focus_ring(active == Field::Cancel, cx)
							.child("Cancel"),
					)
					.when(task.is_none(), |b| {
						b.child(
							dialog_button(
								cx,
								"apply",
								Action::Book(Command::Apply),
								book.apply_enabled(view, &self.inputs),
							)
							.focus_ring(active == Field::Book(Command::Apply), cx)
							.child("Apply"),
						)
					})
					.child(
						primary(cx, "ok", Action::Book(Command::Ok))
							.primary_focus(active == Field::Accept)
							.tooltip(tip(format!(
								"{} (Ctrl+Enter)",
								task.map_or("OK", Task::accept)
							)))
							.child(task.map_or("OK", Task::accept)),
					),
			);
		if matches!(
			task,
			Some(Task::Paint(Brush {
				kind: Kind::Terrain(_) | Kind::Overlay(_),
				..
			}))
		) {
			// Keep the drop-down under the pointer as dependent controls appear and disappear.
			col().w_full().items_center().min_h(px(350.)).child(panel)
		} else {
			panel
		}
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn revert_restores_all_pages_after_apply_and_invalid_input() {
	let root = crate::tests::install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let original = view.document.data().bytes();
	let mut book = Book::new(&view, Topic::Scenario);
	let mut inputs = Inputs::default();
	book.load(&view.defaults, &mut inputs, 0);
	inputs.fields[Field::Name.index()] = TextField::new("title".into());
	assert!(!book.can_revert(&view, &inputs));
	inputs.fields[Field::Property(0).index()] = TextField::new("First draft".into());
	assert!(book.can_revert(&view, &inputs));
	book.revert(&root, &mut view, &mut inputs).unwrap();
	assert_eq!(inputs.field(Field::Name).text, "title");
	assert!(!book.edited(&inputs));
	assert!(!view.document.can_redo());

	inputs.fields[Field::Property(0).index()] = TextField::new("Revised".into());
	let draft = book.updated(&mut inputs).unwrap();
	book.apply(&root, &mut view, draft).unwrap();
	book.reload(&view.defaults, &mut inputs);
	assert!(book.can_revert(&view, &inputs));
	assert!(!book.edited(&inputs));
	let first = view.document.data().bytes();
	book.topic = Topic::Players;
	resize_players(&mut book.draft, &view.defaults, 4, true).unwrap();
	book.load(&view.defaults, &mut inputs, 3);
	let draft = book.updated(&mut inputs).unwrap();
	book.apply(&root, &mut view, draft).unwrap();
	book.reload(&view.defaults, &mut inputs);
	let second = view.document.data().bytes();
	let treasury = book
		.fields
		.iter()
		.position(|f| f.label == "Treasury")
		.unwrap();
	inputs.fields[Field::Property(treasury).index()] = TextField::new("invalid".into());
	assert!(book.updated(&mut inputs).is_err());
	book.revert(&root, &mut view, &mut inputs).unwrap();
	assert_eq!(book.topic, Topic::Players);
	assert!(book.fields.is_empty());
	assert!(!book.can_revert(&view, &inputs));
	assert!(!view.document.dirty());
	assert_eq!(view.document.data().bytes(), original);
	for expected in [first, second] {
		view.history(&root, true).unwrap();
		assert_eq!(view.document.data().bytes(), expected);
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn revert_expansion_keeps_prior_edits_and_inherited_rules() {
	let root = crate::tests::install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut earlier = view.document.data().clone();
	earlier.compressed = false;
	view.document.commit(earlier.clone());
	let mut book = Book::new(&view, Topic::Rule(b"RACE"));
	let mut inputs = Inputs::default();
	let id = records::duplicate(&mut book.draft, b"RACE", 1, "Helvetia", true).unwrap();
	book.load(&view.defaults, &mut inputs, id);
	let draft = book.updated(&mut inputs).unwrap();
	book.apply(&root, &mut view, draft).unwrap();
	book.reload(&view.defaults, &mut inputs);
	assert_eq!(view.version, "13.00");
	assert_eq!(view.civs, 32);
	book.revert(&root, &mut view, &mut inputs).unwrap();
	assert_eq!(view.version, "12.08");
	assert_eq!(view.civs, 31);
	assert_eq!(book.records.len(), 32);
	assert!(book.id < book.records.len());
	assert!(!book.can_revert(&view, &inputs));
	assert!(view.document.dirty());
	assert!(view.document.data() == &earlier);
	assert!(transfer::inherited(view.document.data()));
	view.history(&root, false).unwrap();
	assert!(!view.document.dirty());
	assert!(view.document.data().compressed);
}

#[test]
#[ignore = "requires Conquests rules"]
fn unapplied_edits_span_pages_and_invalid_input() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut inputs = Inputs::default();
	let mut book = Book::new(&view, Topic::Rule(b"RULE"));
	book.load(&view.defaults, &mut inputs, 0);
	inputs.fields[Field::Name.index()] = TextField::new("road".into());
	assert!(!book.edited(&inputs));
	let road = book
		.fields
		.iter()
		.position(|f| f.label == "Road movement rate")
		.unwrap();
	let index = Field::Property(road).index();
	let old = inputs.fields[index].text.clone();
	inputs.fields[index].text = "0".into();
	assert!(book.edited(&inputs));
	assert!(book.flush(&mut inputs).is_err());
	assert!(book.edited(&inputs));
	inputs.fields[index].text = old.clone();
	assert!(!book.edited(&inputs));
	inputs.fields[index].text = "6".into();
	book.flush(&mut inputs).unwrap();
	book.topic = Topic::Rule(b"CTZN");
	book.load(&view.defaults, &mut inputs, 0);
	assert!(book.edited(&inputs));
	book.topic = Topic::Rule(b"RULE");
	book.load(&view.defaults, &mut inputs, 0);
	inputs.fields[index].text = old;
	book.flush(&mut inputs).unwrap();
	book.load(&view.defaults, &mut inputs, 0);
	assert!(!book.edited(&inputs));
	assert!(!view.document.dirty());
}

#[test]
#[ignore = "requires Conquests art and rules"]
fn portraits_follow_the_entry_without_overwriting_manual_changes() {
	let root = crate::tests::install();
	let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq");
	let view = ScenarioView::load(&root, &path.canonicalize().unwrap()).unwrap();
	let mut inputs = Inputs::default();
	let mut book = Book::new(&view, Topic::Rule(b"RACE"));
	book.load(&view.defaults, &mut inputs, 32);
	let index = |preview| {
		book.fields
			.iter()
			.position(|f| f.preview == preview)
			.unwrap()
	};
	let entry = index(Preview::Pedia);
	let leader = Field::Property(index(Preview::Embedded("", 0)));
	let advisor = Field::Property(index(Preview::Embedded("", 1)));
	let original = inputs.field(leader).text.clone();
	assert!(!original.is_empty());
	let animation = book.suggestions(&view, &root, Preview::Animation(0));
	assert!(
		animation
			.iter()
			.any(|a| a.value.eq_ignore_ascii_case(r"Art\Flics\Cl_01.flc")
				&& a.label.contains("Cleopatra"))
	);
	let change = |book: &mut Book, inputs: &mut Inputs, key: &str| {
		inputs.fields[Field::Property(entry).index()] = TextField::new(key.into());
		book.text_changed(inputs, entry);
	};
	let old_entry = inputs.field(Field::Property(entry)).text.clone();
	change(&mut book, &mut inputs, "RACE_ROMANS");
	assert!(inputs.field(leader).text.is_empty());
	assert!(
		book.artwork_fields(&inputs, book.gallery(&view, &root))
			.is_empty()
	);
	change(&mut book, &mut inputs, &old_entry);
	assert_eq!(inputs.field(leader).text, original);
	let manual = r"Art\Advisors\Danube.pcx";
	inputs.fields[advisor.index()] = TextField::new(manual.into());
	change(&mut book, &mut inputs, "RACE_DANUBE");
	assert_eq!(inputs.field(advisor).text, manual);
	assert_eq!(
		book.fill_artwork(&mut inputs, book.gallery(&view, &root), "RACE_EGYPTIANS"),
		12
	);
	let data = book.updated(&mut inputs).unwrap();
	assert!(roster::icon(&data, b"RACE_DANUBE", 0).eq_ignore_ascii_case(r"art\leaderheads\CL.pcx"));
	assert_eq!(roster::icon(&data, b"RACE_DANUBE", 1), manual);
	assert!(roster::icon_text(&data).starts_with(roster::icon_text(view.document.data())));
	assert!(roster::icon(&data, b"ICON_RACE_DANUBE", 1).ends_with("egyptsmall.pcx"));
}

#[test]
#[ignore = "requires installed rules"]
fn alliances_follow_renames_and_group_edits_before_apply() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut book = Book::new(&view, Topic::Alliances);
	let mut inputs = Inputs::default();
	// Game order can differ from both numeric and alphabetical order.
	scenario::set_playables(book.draft.edit(b"GAME", 0), &[(2, 1), (6, 0), (1, 2)]);
	book.load(&view.defaults, &mut inputs, 0);
	let index = |book: &Book, name: &str| book.fields.iter().position(|f| f.label == name).unwrap();
	for (i, label) in ["West", "East"].into_iter().enumerate() {
		inputs.fields[Field::Property(i).index()].text = label.into();
		book.text_changed(&mut inputs, i);
	}
	let war = index(&book, "West vs. East");
	book.fields[war].value = Value::Int(1);
	let west = index(&book, "Members of West");
	let east = index(&book, "Members of East");
	let egypt = index(&book, "Egypt");
	let rome = index(&book, "Rome");
	assert_eq!(
		forms::alliances::other_team(&book.fields, &book.fields[west], 1),
		Some("East")
	);
	book.choose(Some(west), &mut inputs);
	book.fields[west].toggle(1);
	book.close_picker(&mut inputs, true);
	assert_eq!(book.fields[rome].value.int(), 2);
	assert_eq!(book.fields[west].value.list(), &[2]);
	book.choose(Some(west), &mut inputs);
	book.fields[west].toggle(1);
	book.fields[west].toggle(6);
	book.close_picker(&mut inputs, false);
	assert_eq!(book.fields[west].value.list(), &[2, 6, 1]);
	assert!(book.fields[east].value.list().is_empty());
	assert_eq!(book.fields[rome].value.int(), 1);
	book.choose(Some(egypt), &mut inputs);
	book.fields[egypt].value = Value::Int(2);
	book.close_picker(&mut inputs, false);
	assert_eq!(book.fields[east].value.list(), &[2]);
	book.choose(Some(west), &mut inputs);
	book.fields[west].toggle(6);
	book.close_picker(&mut inputs, false);
	let draft = book.updated(&mut inputs).unwrap();
	let game = draft.row(b"GAME", 0);
	assert_eq!(scenario::playables(game), [(2, 2), (6, 0), (1, 1)]);
	let at = scenario::victory_offset(game) + 53 + 1280;
	assert_eq!(crate::biq::number(game, at + 7 * 4), 1);
	assert_eq!(crate::biq::number(game, at + 11 * 4), 1);
}
