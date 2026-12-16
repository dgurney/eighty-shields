use super::*;
use crate::scenario::{PlayerOverrides, start_units};

#[derive(Clone, Copy, PartialEq, Eq)]
pub(super) enum OverrideSource {
	Ask,
	Saved,
	Civilization,
}

impl Book {
	fn slot_field(&self) -> usize {
		self.fields
			.iter()
			.position(|f| f.label == forms::PLAYER_SLOTS)
			.unwrap()
	}

	pub(super) fn unmet_playable_minimum(&self, inputs: &Inputs) -> Option<usize> {
		let field = &self.fields[self.picker.as_ref()?.field?];
		if self.topic != Topic::Scenario || field.label != forms::PLAYABLE_CIVS {
			return None;
		}
		let slot = self.slot_field();
		let text = &inputs.field(Field::Property(slot)).text;
		let minimum = if self.fields[slot].automatic_slots(&self.draft, text) {
			1
		} else {
			text.trim()
				.parse()
				.ok()
				.filter(|n| (1..=31).contains(n))
				.unwrap_or(1)
		};
		(field.value.list().len() < minimum).then_some(minimum)
	}

	pub(super) fn update_slot_limit(&mut self, inputs: &mut Inputs, playable: usize) {
		let slot = self.slot_field();
		let field = Field::Property(slot);
		let automatic = self.fields[slot].automatic_slots(&self.draft, &inputs.field(field).text);
		self.fields[slot].limit_slots(playable, automatic);
		if automatic {
			inputs.fields[field.index()] = TextField::new(self.fields[slot].value.field_text());
		}
	}

	pub(super) fn refresh_player_civs(&mut self, defaults: &Biq, human: bool) {
		let catalog = Catalog {
			data: &self.draft,
			defaults,
		};
		let civ = self
			.fields
			.iter_mut()
			.find(|f| f.preview == Preview::Record(b"RACE"))
			.unwrap();
		civ.control = Control::Pick(forms::player_civs(&catalog, human));
	}

	pub(super) fn assign_player(&mut self, field: usize, civ: i32, defaults: &Biq) {
		self.fields[field].value = Value::Int(civ);
		let toggle = self
			.fields
			.iter_mut()
			.find(|f| f.label == forms::PLAYER_OVERRIDES)
			.unwrap();
		toggle.hint = forms::player_hint(
			&Catalog {
				data: &self.draft,
				defaults,
			},
			civ,
			toggle.value.int() != 0,
		);
	}

	pub(super) fn player_overrides(
		&mut self,
		index: usize,
		inputs: &mut Inputs,
		defaults: &Biq,
		choice: OverrideSource,
	) -> Result<()> {
		let mut draft = self.updated(inputs)?;
		let player = self.record_id();
		let row = draft.row(b"LEAD", player);
		let enable = crate::biq::number(row, 0) == 0;
		let civ = crate::biq::number(row, crate::catalog::leader_tail(row) + 16);
		let catalog = Catalog {
			data: &draft,
			defaults,
		};
		if enable
			&& choice != OverrideSource::Saved
			&& let Some(inherited) = PlayerOverrides::inherited(&catalog, civ)
		{
			let stored = PlayerOverrides::stored(row);
			if choice == OverrideSource::Ask
				&& stored != PlayerOverrides::default()
				&& stored != inherited
			{
				self.message = format!(
					"Saved values\n{}\n\nCivilization defaults\n{}",
					stored.describe(&catalog),
					inherited.describe(&catalog)
				);
				self.changes = ScrollHandle::new();
				self.confirm = Some(Command::CopyDefaults(index));
				return Ok(());
			}
			inherited.apply(draft.edit(b"LEAD", player))?;
		}
		crate::biq::put(draft.edit(b"LEAD", player), 0, enable as i32);
		self.draft = draft;
		self.load(defaults, inputs, self.id);
		inputs.focus(Field::Property(index));
		// Keep the newly revealed controls in view, even on a short window.
		self.scroll.scroll_to_top_of_item(index);
		Ok(())
	}

	pub(super) fn refresh_starting_units(
		&mut self,
		inputs: &mut Inputs,
		defaults: &Biq,
	) -> Result<()> {
		let player = self.record_id();
		let old = start_units(self.draft.row(b"LEAD", player));
		self.flush(inputs)?;
		let new = start_units(self.draft.row(b"LEAD", player));
		self.load(defaults, inputs, self.id);
		let picker = self
			.fields
			.iter()
			.position(|f| {
				f.label == forms::STARTING_UNIT_TYPES && matches!(f.control, Control::Many(_))
			})
			.unwrap();
		// The quantity controls immediately precede the unit type picker,
		// in file order. Focus the first newly selected group.
		let index = new
			.iter()
			.position(|&(id, _)| !old.iter().any(|entry| entry.0 == id))
			.map_or(picker, |i| picker - new.len() + i);
		self.focus(inputs, index);
		Ok(())
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::{biq::number, catalog::leader_tail, tests::install};

	fn field(book: &Book, label: &str) -> usize {
		book.fields.iter().position(|f| f.label == label).unwrap()
	}

	#[test]
	#[ignore = "requires installed rules"]
	fn playable_selection_respects_pending_slots_and_cancel() {
		let view = ScenarioView::fresh(&install(), true).unwrap();
		let mut book = Book::new(&view, Topic::Scenario);
		let mut inputs = Inputs::default();
		resize_players(&mut book.draft, &view.defaults, 2, true).unwrap();
		book.load(&view.defaults, &mut inputs, 0);
		let list = field(&book, forms::PLAYABLE_CIVS);
		let slots = book.slot_field();
		let original = book.fields[list].value.clone();
		book.choose(Some(list), &mut inputs);
		book.fields[list].value = Value::List(vec![19]);
		book.close_picker(&mut inputs, false);
		assert_eq!(book.unmet_playable_minimum(&inputs), Some(2));
		book.close_picker(&mut inputs, true);
		assert_eq!(book.fields[list].value, original);

		inputs.set_value(Field::Property(slots), "1");
		book.choose(Some(list), &mut inputs);
		book.fields[list].value = Value::List(vec![19]);
		book.close_picker(&mut inputs, false);
		assert!(book.picker.is_none());
		assert_eq!(book.fields[slots].step("1", 1).unwrap(), 1);
		inputs.set_value(Field::Property(slots), "2");
		assert!(book.updated(&mut inputs).is_err());
		assert_eq!(book.draft.rows(b"LEAD").len(), 2);
		inputs.set_value(Field::Property(slots), "1");
		let draft = book.updated(&mut inputs).unwrap();
		assert_eq!(draft.rows(b"LEAD").len(), 1);
		assert_eq!(scenario::playables(draft.row(b"GAME", 0)), [(19, 0)]);
	}

	#[test]
	#[ignore = "requires installed rules"]
	fn automatic_slots_follow_playables_without_creating_players() {
		let view = ScenarioView::fresh(&install(), true).unwrap();
		let mut book = Book::new(&view, Topic::Scenario);
		let mut inputs = Inputs::default();
		book.load(&view.defaults, &mut inputs, 0);
		let list = field(&book, forms::PLAYABLE_CIVS);
		book.choose(Some(list), &mut inputs);
		book.fields[list].value = Value::List(vec![]);
		book.close_picker(&mut inputs, false);
		assert_eq!(book.unmet_playable_minimum(&inputs), Some(1));
		book.fields[list].toggle(19);
		book.close_picker(&mut inputs, false);
		assert_eq!(inputs.field(Field::Property(book.slot_field())).text, "1");
		book.flush(&mut inputs).unwrap();
		assert!(!book.draft.has(b"LEAD"));
		book.load(&view.defaults, &mut inputs, 0);
		assert_eq!(book.fields[book.slot_field()].value.int(), 1);
		assert!(resize_players(&mut book.draft, &view.defaults, 2, true).is_err());
	}

	#[test]
	#[ignore = "requires installed rules"]
	fn only_human_choices_follow_the_playable_list() {
		let view = ScenarioView::fresh(&install(), true).unwrap();
		let mut book = Book::new(&view, Topic::Players);
		let mut inputs = Inputs::default();
		resize_players(&mut book.draft, &view.defaults, 2, true).unwrap();
		scenario::set_playables(book.draft.edit(b"GAME", 0), &[(19, 0), (1, 0)]);
		let choices = |book: &Book| {
			let Control::Pick(items) = &book.fields[field(book, "Civilization")].control else {
				unreachable!()
			};
			items.iter().map(|p| p.0).collect::<Vec<_>>()
		};
		book.load(&view.defaults, &mut inputs, 0);
		assert_eq!(choices(&book), [-3, -2, 1, 19]);
		book.load(&view.defaults, &mut inputs, 1);
		let all = choices(&book);
		assert_eq!(all.len(), 33);
		book.refresh_player_civs(&view.defaults, true);
		assert_eq!(choices(&book), [-3, -2, 1, 19]);
		book.refresh_player_civs(&view.defaults, false);
		assert_eq!(choices(&book), all);
		scenario::set_playables(book.draft.edit(b"GAME", 0), &[]);
		book.load(&view.defaults, &mut inputs, 0);
		assert_eq!(choices(&book), all);
	}

	#[test]
	#[ignore = "requires installed rules"]
	fn move_a_civilization_and_choose_between_stored_and_inherited_values() {
		let view = ScenarioView::fresh(&install(), true).unwrap();
		let defaults = &view.defaults;
		let mut book = Book::new(&view, Topic::Players);
		resize_players(&mut book.draft, defaults, 4, true).unwrap();
		let mut inputs = Inputs::default();
		book.load(defaults, &mut inputs, 0);
		let civ = field(&book, "Civilization");
		let switch = field(&book, forms::PLAYER_OVERRIDES);
		book.assign_player(civ, 1, defaults);
		book.flush(&mut inputs).unwrap();
		book.load(defaults, &mut inputs, 1);
		let previous = scenario::assigned_player(&book.draft, 1, 1).unwrap();
		assert_eq!(previous, 0);
		assert_eq!(scenario::assigned_player(&book.draft, 1, -3), None);
		assert_eq!(scenario::assigned_player(&book.draft, 1, -2), None);
		scenario::unassign(&mut book.draft, previous);
		book.assign_player(civ, 1, defaults);
		assert!(book.fields[switch].hint.contains("Caesar"));
		let old = book.draft.row(b"LEAD", 0);
		assert_eq!(number(old, leader_tail(old) + 16), -3);
		let name = field(&book, "Leader name");
		assert!(!book.visible(&inputs).contains(&name));
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Ask)
			.unwrap();
		assert!(book.visible(&inputs).contains(&name));
		assert_eq!(inputs.field(Field::Property(name)).text, "Caesar");
		let techs = field(&book, "Free advances");
		assert_eq!(book.fields[techs].value.list(), &[2, 5]);
		let saved = PlayerOverrides::stored(book.draft.row(b"LEAD", 1));
		book.assign_player(civ, 2, defaults);
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Ask)
			.unwrap();
		assert!(book.fields[switch].hint.contains("Cleopatra"));
		assert_eq!(saved, PlayerOverrides::stored(book.draft.row(b"LEAD", 1)));
		let before = book.draft.bytes();
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Ask)
			.unwrap();
		assert!(book.confirm == Some(Command::CopyDefaults(switch)));
		assert_eq!(book.draft.bytes(), before);
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Saved)
			.unwrap();
		assert_eq!(book.fields[switch].value.int(), 1);
		assert_eq!(saved, PlayerOverrides::stored(book.draft.row(b"LEAD", 1)));
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Ask)
			.unwrap();
		book.player_overrides(switch, &mut inputs, defaults, OverrideSource::Civilization)
			.unwrap();
		assert_eq!(inputs.field(Field::Property(name)).text, "Cleopatra");
		assert_eq!(book.fields[techs].value.list(), &[1, 6]);
		assert_eq!(book.fields[field(&book, "Leader gender")].value.int(), 1);
		assert_eq!(book.fields[field(&book, "Team color")].value.int(), 3);
		validate_players(&book.draft).unwrap();
	}

	#[test]
	#[ignore = "requires installed rules"]
	fn newly_selected_units_have_editable_counts_before_apply() {
		let view = ScenarioView::fresh(&install(), true).unwrap();
		let mut book = Book::new(&view, Topic::Players);
		let mut inputs = Inputs::default();
		resize_players(&mut book.draft, &view.defaults, 3, true).unwrap();
		book.load(&view.defaults, &mut inputs, 0);
		let picker = field(&book, forms::STARTING_UNIT_TYPES);
		book.fields[picker].toggle(6);
		book.refresh_starting_units(&mut inputs, &view.defaults)
			.unwrap();
		let warrior = field(&book, "Warrior");
		assert!(inputs.active == Field::Property(warrior));
		inputs.set_number(12);
		let draft = book.updated(&mut inputs).unwrap();
		assert!(start_units(draft.row(b"LEAD", 0)).contains(&(6, 12)));
		assert!(!view.document.data().has(b"LEAD"));
	}
}
