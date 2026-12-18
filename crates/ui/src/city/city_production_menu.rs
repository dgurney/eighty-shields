//! A city's production menu, and its picker of the next build.

use civ3_engine::regions::WindowId;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityOrder, CityRef};
use civ3_game::labels;
use civ3_game::state::scenario;
use civ3_game::unit::unit_screens::icon_index;

use crate::city::city_form_methods::{
	city_form, each_improvement, labels_text, player_palette, recolour_icon, screen_player,
};
use crate::city_form::CityManagementWindow;
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::state::UiCx;

/// The Civilopedia's link kind of a unit's entry.
const UNIT_LINK: i32 = 9;
/// What a city that makes no shields takes to build anything.
const NEVER: i32 = 9999;

/// An item's text: its name, then its turns where the city makes shields:
/// " (3turns)", or " (3 turns)" with a space after the digits, which the
/// picker has in its order's unit's item and its improvements' (not in its
/// order's improvement's or its units').
fn item_text(cx: &mut UiCx<'_>, name: &[u8]) {
	cx.es.temp_str.data_mut()[0] = 0;
	cx.es.temp_append(name);
}

fn item_turns(cx: &mut UiCx<'_>, turns: i32, spaced: bool) {
	if turns == NEVER {
		return;
	}
	let space = civ3_base::literals::source::STR_SPACE.get();
	cx.es.temp_append(space);
	cx.es
		.temp_append(civ3_base::literals::source::STR_OPEN_PAREN.get());
	cx.es.temp_append(turns.to_string().as_bytes());
	if spaced {
		cx.es.temp_append(space);
	}
	let label = if turns != 1 {
		labels::TURNS
	} else {
		labels::TURN
	};
	let text = labels_text(cx, label).unwrap_or_default();
	cx.es.temp_append(&text);
	cx.es
		.temp_append(civ3_base::literals::source::STR_CLOSE_PAREN.get());
}

/// The unit types in the menus' order: by era (of their tech; none's the
/// first), land, sea and air in each, each offered to `offer`.
fn each_unit_type(cx: &mut UiCx<'_>, mut offer: impl FnMut(&mut UiCx<'_>, i32)) {
	for era in 0..4 {
		for kind in [UnitPrototype::LAND, UnitPrototype::SEA, UnitPrototype::AIR] {
			for unit_type in 0..cx.gs.scenario.unit_type_count as u32 as i32 {
				let (class, tech) = {
					let prototype = scenario::unit_type(cx.gs, unit_type);
					(prototype.unit_class, prototype.required_tech)
				};
				if class != kind {
					continue;
				}
				let tech_era = if tech == -1 {
					0
				} else {
					scenario::tech(cx.gs, tech).era
				};
				if tech_era != era {
					continue;
				}
				offer(cx, unit_type);
			}
		}
	}
}

/// The menu being made: the city, the menu, and the city's order.
struct Menu {
	city: CityRef,
	menu: WindowId,
	order_type: i32,
	order_id: i32,
}

impl Menu {
	fn add(&self, cx: &mut UiCx<'_>, link: i32, icon: Option<civ3_engine::flc::SpriteRef>) {
		let text = cx.es.temp_str.view().to_vec();
		PullDown::add_item(cx, self.menu, link, Some(&text), false, icon);
	}

	/// A unit's item: its icon of the city's owner's kind in the screen
	/// player's colours.
	fn unit(&self, cx: &mut UiCx<'_>, unit_type: i32) {
		let name = scenario::unit_type(cx.gs, unit_type).name.view().to_vec();
		item_text(cx, &name);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, pedia, unit_type, UNIT_LINK);
		let turns = City::turns_to_build(cx.gs, self.city, City::UNIT, unit_type, true);
		item_turns(cx, turns, false);
		let owner = i32::from(cx.gs.cities[self.city].owner);
		let index = icon_index(&mut cx.rules(), unit_type, owner, 0);
		let icon = crate::city::city_form_methods::unit_icon(cx, index);
		let scheme = cx.gs.players[screen_player(cx) as u32 as usize].colour;
		let mut colours = [0u8; 0x300];
		let palette = player_palette(cx, scheme);
		recolour_icon(cx, palette, icon, &mut colours);
		self.add(cx, link, icon);
	}

	fn building(&self, cx: &mut UiCx<'_>, building_id: i32) {
		let name = scenario::building(cx.gs, building_id).name.view().to_vec();
		item_text(cx, &name);
		let kind = civilopedia_kind(cx.gs, building_id as u32);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, pedia, building_id, kind as i32);
		let turns = City::turns_to_build(cx.gs, self.city, City::IMPROVEMENT, building_id, true);
		item_turns(cx, turns, false);
		let screen = city_form(cx);
		let icon = CityManagementWindow::sprite_for_improvement(cx, screen, building_id, false);
		self.add(cx, link, Some(icon));
	}

	/// Whether `id` of `type` is the city's order, which comes first.
	fn is_order(&self, r#type: i32, id: i32) -> bool {
		self.order_type == r#type && id == self.order_id
	}
}

/// A city's production menu (0x004b6050), which the main screen opens on a
/// city into `menu`: the city's order first, then the units it can build,
/// by era (that of the advance each needs, the first's for none) and in
/// each by land, sea and air, then the improvements: the plain ones, those
/// of the capitalization's kind, the wonders, the small wonders and the
/// spaceship's parts. Each item is its name with its turns at the city's
/// production (none where it makes no shields), its id the Civilopedia's
/// link of its entry and its icon: a unit's, in the screen player's
/// colours, or an improvement's of the city screen. The rows are those of
/// the city screen's production list (`CityManagementWindow::open_production_picker`), but for
/// the order, which comes first here.
pub fn city_production_menu(cx: &mut UiCx<'_>, city: CityRef, menu: WindowId) {
	let mut m = Menu {
		city,
		menu,
		order_type: 0,
		order_id: 0,
	};
	PullDown::init(cx, m.menu, None);
	(m.order_type, m.order_id) = (cx.gs.cities[city].order.r#type, cx.gs.cities[city].order.id);
	if m.order_type == City::UNIT {
		m.unit(cx, m.order_id);
	} else if m.order_type == City::IMPROVEMENT {
		m.building(cx, m.order_id);
	}
	each_unit_type(cx, |cx, t| {
		if m.is_order(City::UNIT, t) {
			return;
		}
		if !City::can_build_unit(cx.gs, m.city, t, true, false) {
			return;
		}
		m.unit(cx, t);
	});
	each_improvement(cx, |cx, b| {
		if m.is_order(City::IMPROVEMENT, b) {
			return;
		}
		if !City::can_build_improvement(cx.gs, m.city, b, true) {
			return;
		}
		m.building(cx, b);
	});
}

/// The same items without icons in `picker` (0x004b74d0), the order chosen:
/// the choices of the production-done popup (`production_done_popup`). A
/// city with no order (the AI's choice for one that can build none of what
/// it looks at: ai_base_reset) chooses none, where the original passes
/// ComboBox::set_selected_id an unset stack local.
pub fn city_production_picker(cx: &mut UiCx<'_>, city: CityRef, picker: ComboBoxRef) {
	let CityOrder { r#type, id } = cx.gs.cities[city].order;
	let pedia = cx.ui.civilopedia.id;
	let add = |cx: &mut UiCx<'_>, link: i32| {
		let text = cx.es.temp_str.view().to_vec();
		ComboBox::add_item(cx, picker, Some(&text), link);
	};
	let unit = |cx: &mut UiCx<'_>, unit_type: i32, spaced: bool| {
		let name = scenario::unit_type(cx.gs, unit_type).name.view().to_vec();
		item_text(cx, &name);
		let link = Civilopedia::entry_index(cx.ui, pedia, unit_type, UNIT_LINK);
		let turns = City::turns_to_build(cx.gs, city, City::UNIT, unit_type, true);
		item_turns(cx, turns, spaced);
		add(cx, link);
		link
	};
	let building = |cx: &mut UiCx<'_>, building_id: i32, spaced: bool| {
		let name = scenario::building(cx.gs, building_id).name.view().to_vec();
		item_text(cx, &name);
		let kind = civilopedia_kind(cx.gs, building_id as u32);
		let link = Civilopedia::entry_index(cx.ui, pedia, building_id, kind as i32);
		let turns = City::turns_to_build(cx.gs, city, City::IMPROVEMENT, building_id, true);
		item_turns(cx, turns, spaced);
		add(cx, link);
		link
	};
	// The order's item first, and chosen; no order chooses none.
	let mut chosen = -1;
	if r#type == City::UNIT {
		chosen = unit(cx, id, true);
	} else if r#type == City::IMPROVEMENT {
		chosen = building(cx, id, false);
	}
	ComboBox::set_selected_id(cx, picker, chosen);
	each_unit_type(cx, |cx, t| {
		if r#type == City::UNIT && t == id {
			return;
		}
		if !City::can_build_unit(cx.gs, city, t, true, false) {
			return;
		}
		unit(cx, t, false);
	});
	each_improvement(cx, |cx, b| {
		if r#type == City::IMPROVEMENT && b == id {
			return;
		}
		if !City::can_build_improvement(cx.gs, city, b, true) {
			return;
		}
		building(cx, b, true);
	});
}
