use crate::{
	biq::{Biq, CityId, CityProperties},
	input::{Field, Inputs, TextField},
	world::{CityRules, ScenarioView},
};
use anyhow::{Context, Result, ensure};

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum List {
	Buildings,
	Owners(i32),
	Names,
}
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Button {
	Automatic,
	Names,
	Owner,
	Item,
	Revert,
	KeepCapitals,
	Cancel,
	Accept,
}
pub struct CityForm {
	pub value: CityProperties,
	pub automatic: bool,
	pub keep_capitals: Option<bool>,
	pub list: List,
	pub index: usize,
	pub scroll: gpui::ScrollHandle,
}

pub fn describe(data: &Biq, id: CityId) -> String {
	let name = data.name(id);
	if name.automatic() || name.text().is_empty() {
		let (x, y) = crate::layout::position(b"CITY", data.record(id));
		format!("the city at {x}, {y}")
	} else {
		name.text()
	}
}

impl Inputs {
	pub fn new_city(value: &CityProperties) -> Self {
		Self {
			fields: vec![
				TextField::new(value.name.text()),
				TextField::new(value.size.to_string()),
				TextField::new(value.culture.to_string()),
				TextField::default(),
			],
			menu: None,
			active: if value.name.automatic() {
				Field::Population
			} else {
				Field::Name
			},
		}
	}
}

impl CityForm {
	pub fn new(value: CityProperties) -> Self {
		Self {
			automatic: value.name.automatic(),
			keep_capitals: None,
			value,
			list: List::Buildings,
			index: 0,
			scroll: Default::default(),
		}
	}
	pub fn show_list(&mut self, list: List, inputs: &mut Inputs) {
		self.list = list;
		self.index = 0;
		inputs.fields[Field::Search.index()] = TextField::default();
		inputs.focus(Field::Search);
		self.scroll = Default::default();
	}
	pub fn tab(&self, id: CityId, inputs: &mut Inputs, view: &ScenarioView, back: bool) {
		use Button::*;
		use Field::{Button as B, Culture, Name, Population, Search};
		let list = [
			Name,
			B(Names),
			B(Automatic),
			B(Owner),
			Population,
			Culture,
			Search,
			B(Item),
			B(Revert),
			B(KeepCapitals),
			B(Cancel),
			B(Accept),
		];
		let i = list.iter().position(|f| *f == inputs.active).unwrap();
		let step = if back { list.len() - 1 } else { 1 };
		let mut next = (i + step) % list.len();
		while list[next] == Name && self.automatic
			|| list[next] == B(Revert) && !self.edited(id, inputs, view)
			|| list[next] == B(KeepCapitals) && self.other_capitals(id, view).is_empty()
			|| list[next] == B(Accept)
				&& self
					.properties(inputs, &view.world.as_ref().unwrap().rules)
					.is_err()
		{
			next = (next + step) % list.len();
		}
		inputs.focus(list[next]);
	}
	pub fn toggle_building(&mut self, rules: &CityRules, id: i32) {
		let on = !self.value.buildings.contains(&id);
		if Some(id) == rules.palace {
			rules.set_capital(&mut self.value, on);
			self.keep_capitals = None;
		} else {
			rules.set_building(&mut self.value, id, on);
		}
	}
	pub fn properties(&self, inputs: &Inputs, rules: &CityRules) -> Result<CityProperties> {
		let mut c = self.value.clone();
		let name = &inputs.field(Field::Name).text;
		ensure!(
			self.automatic || !name.trim().is_empty(),
			"Enter a city name or use automatic naming."
		);
		c.set_name(name, self.automatic)?;
		let size = inputs
			.field(Field::Population)
			.text
			.parse::<i32>()
			.ok()
			.filter(|n| (1..=255).contains(n))
			.context("Population must be between 1 and 255.")?;
		let culture = inputs
			.field(Field::Culture)
			.text
			.parse::<i32>()
			.ok()
			.filter(|&n| n >= 0)
			.context("Culture must be between 0 and 2,147,483,647.")?;
		if c.size != size {
			c.size = size;
			c.city_level = rules.level(size);
		}
		if c.culture != culture {
			c.culture = culture;
			c.border_level = rules.border(culture);
		}
		Ok(c)
	}
	pub fn other_capitals(&self, id: CityId, view: &ScenarioView) -> Vec<CityId> {
		if !self.value.capital {
			return Vec::new();
		}
		view.document
			.data()
			.rows(b"CITY")
			.iter()
			.enumerate()
			.filter(|(i, row)| {
				*i != id.0 && row[1] != 0 && crate::layout::owner(b"CITY", row) == self.value.owner
			})
			.map(|(i, _)| CityId(i))
			.collect()
	}

	pub fn keeps_other_capitals(&self, id: CityId, view: &ScenarioView) -> bool {
		// A scenario may deliberately offer several sites. Preserve those
		// choices unless the author explicitly consolidates them.
		self.keep_capitals.unwrap_or_else(|| {
			let before = view.document.data().city(id);
			before.capital && before.owner == self.value.owner
		})
	}

	pub fn edited(&self, id: CityId, inputs: &Inputs, view: &ScenarioView) -> bool {
		!self
			.changes(id, inputs, view)
			.is_ok_and(|edits| edits.len() == 1 && edits[0].1 == view.document.data().city(id))
	}
	pub fn changes(
		&self,
		id: CityId,
		inputs: &Inputs,
		view: &ScenarioView,
	) -> Result<Vec<(CityId, CityProperties)>> {
		let rules = &view.world.as_ref().unwrap().rules;
		let data = view.document.data();
		let value = self.properties(inputs, rules)?;
		let mut edits = Vec::new();
		if !self.keeps_other_capitals(id, view) {
			for other in self.other_capitals(id, view) {
				let mut city = data.city(other);
				rules.set_capital(&mut city, false);
				edits.push((other, city));
			}
		}
		edits.push((id, value));
		Ok(edits)
	}
}
