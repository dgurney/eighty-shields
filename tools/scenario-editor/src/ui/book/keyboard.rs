use super::*;

impl Book {
	pub(crate) fn focus_filter(&mut self, inputs: &mut Inputs) -> bool {
		match inputs.active {
			Field::List if self.picker.is_some() => inputs.focus(Field::Search),
			Field::Book(Command::Records) if !self.nested() => self.choose(None, inputs),
			Field::Property(i)
				if !self.nested() && matches!(self.fields[i].control, Control::Pick(_)) =>
			{
				self.choose(Some(i), inputs);
			}
			_ => return false,
		}
		true
	}
	fn step_choice(&mut self, inputs: &mut Inputs, key: &str) -> Option<Command> {
		let (index, current, choices) = match inputs.active {
			Field::Book(Command::Records) => (None, Some(self.id), &self.records),
			Field::Property(i) if let Control::Pick(items) = &self.fields[i].control => (
				Some(i),
				items
					.iter()
					.position(|&(id, _)| self.fields[i].selected(id)),
				items,
			),
			_ => return None,
		};
		let next = match current {
			Some(i) => list_target(key, i, choices.len(), 6)?,
			None if matches!(key, "up" | "pageup" | "end") => choices.len().checked_sub(1)?,
			None => 0,
		};
		if current == Some(next) {
			return None;
		}
		let id = choices.get(next)?.0;
		// Use the same validation, linked fields, and confirmations as a click.
		self.choose(index, inputs);
		Some(Command::Select(id))
	}
	pub(super) fn compact(&self) -> bool {
		self.topic.pages().is_empty() && self.fields.len() <= 6
	}
	pub(super) fn show_find(&self, inputs: &Inputs) -> bool {
		!self.fields.is_empty()
			&& (!self.compact()
				|| inputs.active == Field::Name
				|| !inputs.field(Field::Name).text.is_empty())
	}
	pub(super) fn sections(&self) -> Vec<(&str, Command)> {
		let mut sections = Vec::new();
		let pages = self.topic.pages();
		if pages.is_empty() && self.fields.len() <= 12 {
			return sections;
		}
		let single = pages.is_empty().then_some((self.topic, self.topic.title()));
		for (topic, label) in pages.iter().copied().chain(single) {
			if single.is_none() {
				sections.push((label, Command::Page(topic)));
			}
			if topic == self.topic {
				let mut i = 0;
				for group in self.fields.chunk_by(|a, b| a.group == b.group) {
					if !group[0].group.is_empty()
						&& (single.is_some() || group.len() != self.fields.len())
					{
						sections.push((&group[0].group, Command::Jump(i)));
					}
					i += group.len();
				}
			}
		}
		sections
	}
	pub(super) fn current_section(&self, inputs: &Inputs, visible: &[usize]) -> usize {
		if let Field::Section(i) = inputs.active {
			return i;
		}
		let current = self.current_field(inputs, visible);
		self.sections()
			.iter()
			.rposition(|(_, cmd)| match cmd {
				Command::Page(t) => *t == self.topic,
				Command::Jump(i) => current.is_some_and(|field| field >= *i),
				_ => false,
			})
			.unwrap_or_default()
	}
	pub(super) fn record_actions(&self) -> Vec<(Command, &'static str, &'static str)> {
		let mut actions = Vec::new();
		match self.topic {
			Topic::Rule(tag) if records::can_add(tag) => {
				actions.push((Command::Add(Creation::New), "Add…", "Add entry (Insert)"));
				if !self.records.is_empty() {
					actions.push((
						Command::Add(Creation::Copy),
						"Add copy…",
						"Add a copy (Ctrl+D)",
					));
					if records::can_delete(tag, self.record_id()) {
						actions.push((
							Command::Delete,
							"Delete…",
							"Delete entry (Ctrl+Shift+Delete)",
						));
					}
				}
			}
			Topic::Players if self.draft.has(b"LEAD") => {
				actions.push((
					Command::Players,
					"Use defaults…",
					"Let the game assign players",
				));
				actions.push((Command::Reset, "Reset…", "Reset player settings"));
			}
			Topic::Players => {
				actions.push((Command::Players, "Customize players", "Set up player slots"))
			}
			_ => {}
		}
		actions
	}
	pub(super) fn apply_enabled(&self, view: &ScenarioView, inputs: &Inputs) -> bool {
		self.can_apply()
			&& (self.edited(inputs)
				|| matches!(self.topic, Topic::Rule(_))
					&& transfer::partial_rules(view.document.data()))
	}
	pub(super) fn has_chooser(&self, view: &ScenarioView, root: &Path, preview: Preview) -> bool {
		preview.suggestions()
			&& (preview != Preview::Leaders || !self.suggestions(view, root, preview).is_empty())
	}
	fn tab(&mut self, view: &ScenarioView, root: &Path, inputs: &mut Inputs, back: bool) {
		let visible = self.visible(inputs);
		let mut stops = vec![];
		if !self.sections().is_empty() {
			stops.push(Field::Section(self.current_section(inputs, &visible)));
		}
		if self.records.len() > 1 {
			stops.push(Field::Book(Command::Previous));
		}
		if !self.records.is_empty() {
			stops.push(Field::Book(Command::Records));
		}
		if self.records.len() > 1 {
			stops.push(Field::Book(Command::Next));
		}
		stops.extend(
			self.record_actions()
				.into_iter()
				.map(|(cmd, _, _)| Field::Book(cmd)),
		);
		if self.show_find(inputs) {
			stops.push(Field::Name);
		}
		let mut group = "";
		for &i in &visible {
			let f = &self.fields[i];
			if group != f.group && matches!(f.preview, Preview::Embedded(..)) {
				stops.push(Field::Book(Command::FillArtwork));
			}
			group = &f.group;
			stops.push(Field::Property(i));
			if self.has_chooser(view, root, f.preview) {
				stops.push(Field::Book(Command::Field(i)));
			}
		}
		if self.can_revert(view, inputs) {
			stops.push(Field::Book(Command::Revert));
		}
		stops.push(Field::Cancel);
		if self.apply_enabled(view, inputs) {
			stops.push(Field::Book(Command::Apply));
		}
		stops.push(Field::Accept);
		let next = tab_target(&stops, inputs.active, back);
		let field = match next {
			Field::Property(i) | Field::Book(Command::Field(i)) => Some(i),
			Field::Book(Command::FillArtwork) => visible
				.iter()
				.copied()
				.find(|&i| matches!(self.fields[i].preview, Preview::Embedded(..))),
			_ => None,
		};
		if let Some(i) = field
			&& let Some(row) = visible.iter().position(|&n| n == i)
		{
			self.manual_scroll = false;
			self.scroll.scroll_to_item(row);
		}
		inputs.focus(next);
	}
}

impl Editor {
	fn picker_key(&mut self, event: &KeyDownEvent, window: &mut Window, cx: &mut Context<Self>) {
		let key = event.keystroke.key.as_str();
		let mods = event.keystroke.modifiers;
		let ctrl = mods.secondary(cx);
		let book = self.book.as_mut().unwrap();
		let inputs = &mut self.inputs;
		let many = book.multiple();
		let active = book.picker.as_ref().unwrap().active;
		let search = inputs.active == Field::Search;
		let empty = inputs.field(Field::Search).text.is_empty();
		let command = match key {
			"escape" => Command::Back,
			"up" | "f4"
				if (mods.alt && key == "up" || key == "f4" && !mods.alt)
					&& book.combo().is_some() =>
			{
				Command::Back
			}
			"enter" if ctrl && many => Command::Done,
			"a" if ctrl && many && (mods.shift || !search || empty) => {
				Command::SelectAll(!mods.shift)
			}
			"f" if ctrl => {
				inputs.focus(Field::Search);
				cx.notify();
				return;
			}
			"tab" if book.combo().is_some() => {
				book.close_picker(inputs, true);
				book.tab(self.view.as_ref().unwrap(), &self.root, inputs, mods.shift);
				window.notify_text_selection_changed(&self.focus);
				cx.notify();
				return;
			}
			"tab" => {
				let mut stops = vec![Field::Search];
				if !book.matching(inputs).is_empty() {
					stops.push(Field::List);
					if many {
						stops.extend([
							Field::Book(Command::SelectAll(true)),
							Field::Book(Command::SelectAll(false)),
						]);
					}
				}
				stops.push(Field::Cancel);
				if many || stops.contains(&Field::List) {
					stops.push(Field::Accept);
				}
				inputs.focus(tab_target(&stops, inputs.active, mods.shift));
				cx.notify();
				return;
			}
			"enter" | "space" if key == "enter" || !search || empty && many => {
				window.prevent_default();
				cx.stop_propagation();
				if key == "space" && search && many && !book.matching(inputs).is_empty() {
					inputs.focus(Field::List);
				}
				match inputs.active {
					Field::Cancel => Command::Back,
					Field::Accept if many => Command::Done,
					Field::Book(cmd) => cmd,
					_ => {
						let choices = book.matching(inputs);
						let Some(&(id, _)) = choices.get(active) else {
							return;
						};
						Command::Select(id)
					}
				}
			}
			"up" | "down" | "pageup" | "pagedown" | "home" | "end"
				if (search || inputs.active == Field::List)
					&& (!search || empty || !matches!(key, "home" | "end")) =>
			{
				let n = book.matching(inputs).len();
				let p = book.picker.as_mut().unwrap();
				let page = (f32::from(p.scroll.bounds().size.height) / 38.)
					.floor()
					.max(1.) as usize;
				if let Some(i) = list_target(key, active, n, page) {
					p.active = i;
					p.scroll.scroll_to_item(i);
					cx.notify();
				}
				return;
			}
			_ => {
				self.input_key(event, window, cx);
				return;
			}
		};
		self.act(Action::Book(command), cx);
	}
	pub(crate) fn book_key(
		&mut self,
		event: &KeyDownEvent,
		window: &mut Window,
		cx: &mut Context<Self>,
	) {
		let key = event.keystroke.key.as_str();
		let mods = event.keystroke.modifiers;
		let ctrl = mods.secondary(cx);
		let book = self.book.as_mut().unwrap();
		let inputs = &mut self.inputs;
		let cmd = if let Some(action) = book.confirm {
			if matches!(action, Command::Create(_)) {
				let can_add = !inputs.field(Field::Search).text.trim().is_empty();
				match key {
					"escape" => Command::Back,
					"tab" => {
						let stops: &[_] = if can_add {
							&[Field::Search, Field::Cancel, Field::Accept]
						} else {
							&[Field::Search, Field::Cancel]
						};
						inputs.focus(tab_target(stops, inputs.active, mods.shift));
						cx.notify();
						return;
					}
					"enter" | "space" if key == "enter" || inputs.active != Field::Search => {
						if inputs.active == Field::Cancel {
							Command::Back
						} else if can_add {
							action
						} else {
							return;
						}
					}
					_ => {
						self.input_key(event, window, cx);
						return;
					}
				}
			} else if key == "escape" {
				Command::Back
			} else if matches!(key, "pageup" | "pagedown") {
				scroll_page(&book.changes, key == "pageup");
				cx.notify();
				return;
			} else {
				let choices = book.confirmation(action);
				self.choice_key(key, mods.shift, &choices, cx);
				return;
			}
		} else if book.picker.is_some() {
			self.picker_key(event, window, cx);
			return;
		} else if key == "escape" {
			if !inputs.field(Field::Name).text.is_empty()
				|| inputs.active == Field::Name && book.compact()
			{
				inputs.fields[Field::Name.index()] = TextField::default();
				let i = match inputs.active {
					Field::Property(i) => i,
					_ => 0,
				};
				book.focus(inputs, i);
				cx.notify();
			} else {
				self.act(Action::Dismiss, cx);
			}
			return;
		} else if key == "r" && mods.alt && !ctrl {
			if !book.can_revert(self.view.as_ref().unwrap(), inputs) {
				return;
			}
			Command::Revert
		} else if key == "tab" && mods.control {
			let pages = book.topic.pages();
			if pages.is_empty() {
				return;
			}
			let i = pages.iter().position(|p| p.0 == book.topic).unwrap();
			Command::Page(pages[(i + if mods.shift { pages.len() - 1 } else { 1 }) % pages.len()].0)
		} else if key == "f" && ctrl && !book.fields.is_empty() {
			inputs.focus(Field::Name);
			cx.notify();
			return;
		} else if key == "k"
			&& ctrl
			&& mods.shift
			&& book
				.fields
				.iter()
				.any(|f| matches!(f.preview, Preview::Embedded(..)))
		{
			Command::FillArtwork
		} else if key == "insert" && !mods.shift && !ctrl {
			Command::Add(Creation::New)
		} else if key == "d" && ctrl {
			Command::Add(Creation::Copy)
		} else if key == "delete" && ctrl && mods.shift {
			Command::Delete
		} else if key == "l" && ctrl
			|| inputs.active == Field::Book(Command::Records)
				&& (key == "down" && mods.alt || key == "f4" && !mods.modified())
		{
			Command::Records
		} else if key == "enter" && ctrl {
			Command::Ok
		} else if key == "pageup" && ctrl {
			Command::Previous
		} else if key == "pagedown" && ctrl {
			Command::Next
		} else if key == "tab" {
			book.tab(self.view.as_ref().unwrap(), &self.root, inputs, mods.shift);
			window.notify_text_selection_changed(&self.focus);
			cx.notify();
			return;
		} else if !mods.modified()
			&& matches!(key, "up" | "down" | "home" | "end" | "pageup" | "pagedown")
			&& let Some(command) = book.step_choice(inputs, key)
		{
			command
		} else if let Field::Section(i) = inputs.active {
			let sections = book.sections();
			if let Some(next) = list_target(key, i, sections.len(), 10) {
				inputs.active = Field::Section(next);
				cx.notify();
				return;
			}
			if !matches!(key, "enter" | "space") {
				return;
			}
			sections[i].1
		} else if key == "enter" && inputs.active == Field::Name {
			if let Some(&first) = book.visible(inputs).first() {
				book.focus(inputs, first);
				cx.notify();
			}
			return;
		} else if let Field::Property(i) = inputs.active {
			match (&book.fields[i].control, key) {
				(control, "down" | "f4")
					if (mods.alt && key == "down" || !mods.alt && key == "f4")
						&& (matches!(control, Control::Pick(_) | Control::Many(_))
							|| book.fields[i].preview.suggestions()) =>
				{
					Command::Field(i)
				}
				(Control::Number(_), "up" | "down" | "pageup" | "pagedown")
					if !ctrl && !mods.alt =>
				{
					let amount = if mods.shift || key.starts_with("page") {
						10
					} else {
						1
					};
					Command::Step(
						i,
						if matches!(key, "up" | "pageup") {
							amount
						} else {
							-amount
						},
					)
				}
				(Control::Check | Control::Pick(_) | Control::Many(_), "enter" | "space") => {
					Command::Field(i)
				}
				(Control::Check | Control::Many(_), "up" | "down" | "pageup" | "pagedown") => {
					let visible = book.visible(inputs);
					if let Some(k) = visible.iter().position(|&id| i == id)
						&& let Some(next) = list_target(key, k, visible.len(), 6)
					{
						book.focus(inputs, visible[next]);
					}
					cx.notify();
					return;
				}
				(_, "enter") if inputs.field(Field::Property(i)).mode != TextMode::Lines => {
					Command::Ok
				}
				_ => {
					self.input_key(event, window, cx);
					return;
				}
			}
		} else if key == "enter" || key == "space" && inputs.active != Field::Name {
			match inputs.active {
				Field::Book(cmd) => cmd,
				Field::Accept => Command::Ok,
				Field::Cancel => {
					self.act(Action::Dismiss, cx);
					return;
				}
				_ => return,
			}
		} else {
			self.input_key(event, window, cx);
			return;
		};
		self.act(Action::Book(cmd), cx);
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn tab_follows_visible_controls_and_wraps_in_both_directions() {
	let root = crate::tests::install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let mut inputs = Inputs::default();
	let brush = Brush::new(Kind::Overlay(Overlay::River));
	let mut book = Book::new(&view, Topic::Map(Task::Paint(brush)));
	book.load(&view.defaults, &mut inputs, 0);
	assert!(inputs.active == Field::Property(0));
	for next in [
		Field::Property(1),
		Field::Cancel,
		Field::Accept,
		Field::Property(0),
	] {
		book.tab(&view, &root, &mut inputs, false);
		assert!(inputs.active == next);
	}
	book.tab(&view, &root, &mut inputs, true);
	assert!(inputs.active == Field::Accept);
	let mut book = Book::new(&view, Topic::Rule(b"TECH"));
	book.load(&view.defaults, &mut inputs, 0);
	inputs.set_value(Field::Name, "cost");
	inputs.focus(Field::Name);
	book.tab(&view, &root, &mut inputs, false);
	let Field::Property(i) = inputs.active else {
		panic!("expected a matching field")
	};
	assert_eq!(book.fields[i].label, "Cost");
	book.tab(&view, &root, &mut inputs, true);
	assert!(inputs.active == Field::Name);
}
#[test]
#[ignore = "requires Conquests rules"]
fn closed_lists_step_between_choices_and_filter_without_losing_focus() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut inputs = Inputs::default();
	let brush = Brush::new(Kind::Overlay(Overlay::River));
	let mut book = Book::new(&view, Topic::Map(Task::Paint(brush)));
	book.load(&view.defaults, &mut inputs, 0);
	assert!(book.step_choice(&mut inputs, "up").is_none());
	assert!(!book.nested());
	assert!(book.step_choice(&mut inputs, "down") == Some(Command::Select(Overlay::Hut as i32)));
	book.close_picker(&mut inputs, true);
	assert!(book.focus_filter(&mut inputs));
	assert!(inputs.active == Field::Search);
	inputs.set_value(Field::Search, "road");
	assert_eq!(book.matching(&inputs)[0].1, "Road");
	book.close_picker(&mut inputs, true);
	assert!(inputs.active == Field::Property(0));
	assert!(book.fields[0].selected(Overlay::River as i32));
	assert!(!book.edited(&inputs));
}
