use super::*;

/// A flag such as Blitz is inside a list. A field search should tell the
/// author where it lives and take them to that choice without toggling it.
enum Found {
	Field,
	Choice(usize),
	Hint,
}

fn find(field: &Setting, query: &str) -> Option<Found> {
	if query.is_empty() {
		return Some(Found::Field);
	}
	let heading = format!("{} {} {}", field.group, field.label, field.keywords).to_lowercase();
	let remaining = query.split_whitespace().filter(|w| !heading.contains(w));
	if remaining.clone().next().is_none() {
		return Some(Found::Field);
	}
	let matches = |s: &str| {
		let text = s.to_lowercase();
		remaining.clone().all(|word| text.contains(word))
	};
	if let Control::Many(items) | Control::Pick(items) = &field.control
		&& let Some(i) = items.iter().position(|(_, name)| matches(name))
	{
		return Some(Found::Choice(i));
	}
	matches(&field.hint).then_some(Found::Hint)
}

pub(super) fn choice(field: &Setting, inputs: &Inputs) -> Option<usize> {
	let query = inputs.field(Field::Name).text.trim().to_lowercase();
	match find(field, &query)? {
		Found::Choice(i) => Some(i),
		_ => None,
	}
}

impl Book {
	pub(super) fn visible(&self, inputs: &Inputs) -> Vec<usize> {
		let filter = inputs.field(Field::Name).text.trim().to_lowercase();
		let overlay = self
			.fields
			.iter()
			.find(|f| f.parameter() == Some(Key::Kind))
			.map(|f| Overlay::ALL[f.value.int() as usize]);
		let base = self
			.fields
			.iter()
			.find(|f| f.parameter() == Some(Key::Base));
		let inherited = (self.topic == Topic::Players)
			.then(|| {
				self.fields
					.iter()
					.find(|f| f.label == forms::PLAYER_OVERRIDES && f.value.int() == 0)
			})
			.flatten();
		let mut fields = Vec::new();
		let mut others = Vec::new();
		for (i, f) in self.fields.iter().enumerate() {
			if f.parameter() == Some(Key::Scatter)
				&& base.is_some_and(|field| !paint::can_scatter_grass(field.value.int()))
			{
				continue;
			}
			if let Some(overlay) = overlay {
				match f.parameter() {
					Some(Key::Holder)
						if overlay != Overlay::Start && overlay.structure().is_none() =>
					{
						continue;
					}
					Some(Key::Tribe) if overlay != Overlay::Camp => continue,
					Some(Key::Diameter) if overlay == Overlay::River => continue,
					_ => {}
				}
			}
			if let Some(toggle) = inherited
				&& toggle.group == f.group
			{
				if f.label == forms::PLAYER_OVERRIDES
					&& (filter.is_empty()
						|| self
							.fields
							.iter()
							.any(|s| s.group == f.group && find(s, &filter).is_some()))
				{
					fields.push(i);
				}
				continue;
			}
			match find(f, &filter) {
				Some(Found::Field) => fields.push(i),
				Some(_) => others.push(i),
				None => {}
			}
		}
		fields.extend(others);
		fields
	}
}

#[test]
fn match_the_name_owner_and_experience_of_a_unit() {
	let unit = "3. Royal Guard • Rome • Veteran";
	assert!(rank(unit, "rome guard").is_some());
	assert!(rank(unit, "elite guard").is_none());
	assert!(rank("Rome", "rome").unwrap() < rank("Romans of Rome", "rome").unwrap());
}

#[test]
#[ignore = "requires Conquests rules"]
fn find_an_ability_and_open_the_list_at_its_button() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut inputs = Inputs::default();
	let mut book = Book::new(&view, Topic::Rule(b"PRTO"));
	book.load(&view.defaults, &mut inputs, 0);
	for (query, label) in [
		("availability", "Available to"),
		("civilizations build", "Available to"),
		("combat defense", "Defense"),
		("blitz", "Unit abilities"),
	] {
		inputs.fields[Field::Name.index()] = TextField::new(query.into());
		let i = book.visible(&inputs)[0];
		assert_eq!(book.fields[i].label, label);
	}
	let i = book.visible(&inputs)[0];
	book.choose(Some(i), &mut inputs);
	let row = book.picker.as_ref().unwrap().active;
	assert_eq!(book.matching(&inputs)[row].1, "Blitz");
	assert!(!book.edited(&inputs));
	book.close_picker(&mut inputs, true);
	assert!(inputs.active == Field::Property(i));
	assert_eq!(inputs.field(Field::Name).text, "blitz");
	book.choose(None, &mut inputs);
	book.close_picker(&mut inputs, true);
	assert!(inputs.active == Field::Property(i));
	assert_eq!(book.visible(&inputs)[0], i);
}

#[test]
#[ignore = "requires Conquests rules"]
fn random_bonus_shields_only_apply_to_ordinary_and_landmark_grassland() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	for task in [Task::Blank, Task::Paint(Brush::new(Kind::Terrain(2)))] {
		let mut inputs = Inputs::default();
		let mut book = Book::new(&view, Topic::Map(task));
		book.load(&view.defaults, &mut inputs, 0);
		let field = |key| {
			book.fields
				.iter()
				.position(|f| f.parameter() == Some(key))
				.unwrap()
		};
		let base = field(Key::Base);
		let scatter = field(Key::Scatter);
		for id in 0..=23 {
			book.fields[base].value = Value::Int(id);
			assert_eq!(
				book.visible(&inputs).contains(&scatter),
				matches!(id, 2 | 19)
			);
		}
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn overlay_brush_only_shows_parameters_that_apply() {
	let view = ScenarioView::fresh(&crate::tests::install(), true).unwrap();
	let mut inputs = Inputs::default();
	let brush = Brush::new(Kind::Overlay(Overlay::River));
	let mut book = Book::new(&view, Topic::Map(Task::Paint(brush)));
	book.load(&view.defaults, &mut inputs, 0);
	let kind = book
		.fields
		.iter()
		.position(|f| f.parameter() == Some(Key::Kind))
		.unwrap();
	for overlay in Overlay::ALL {
		book.fields[kind].value = Value::Int(overlay as i32);
		map::linked(&mut book.fields, kind, &view.catalog());
		let owner = book
			.fields
			.iter()
			.find(|f| f.parameter() == Some(Key::Holder))
			.unwrap();
		assert_eq!(owner.hint == map::START_HINT, overlay == Overlay::Start);
		let visible = book.visible(&inputs);
		let shows = |key| {
			visible
				.iter()
				.any(|&i| book.fields[i].parameter() == Some(key))
		};
		assert_eq!(shows(Key::Diameter), overlay != Overlay::River);
		assert_eq!(
			shows(Key::Holder),
			overlay == Overlay::Start || overlay.structure().is_some()
		);
		assert_eq!(shows(Key::Tribe), overlay == Overlay::Camp);
	}
}
