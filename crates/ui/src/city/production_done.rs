//! The popup of a city's build done and its picker of the next build.

use civ3_engine::graphics::snippets::{text_param_link, text_param_list, text_param_string};
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::city::{City, CityRef};
use civ3_game::interface::BuildChoice;
use civ3_game::player::Leader;
use civ3_game::player::player_names::leader_title;
use civ3_game::state::scenario;
use civ3_game::unit::unit_screens::icon_index;

use crate::choice_grid::SpriteBoxState;
use crate::city::city_production_menu::city_production_picker;
use crate::civilopedia::Civilopedia;
use crate::controls::picker_classes::class_vtable;
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::dispatch;
use crate::picker::{ComboBox, ComboBoxClass, ComboBoxRef};
use crate::popup::{BasePopup, GamePopup};
use crate::state::UiCx;

const STR_IMPROVEMENT_COMPLETE: &[u8] = b"IMPROVEMENT_COMPLETE";

const NONE: u32 = 0xFFFFFFFF;

/// A Civilopedia's picker made (`make_owned_window`'s zero-filled storage
/// and its constructor: the picker's, then its vtable).
fn make_picker(cx: &mut UiCx<'_>) -> ComboBoxRef {
	let picker = cx
		.ui
		.windows
		.make_picker(cx.es, ComboBoxClass::LinkedComboBox);
	ComboBox::construct(cx, picker);
	cx.ui.windows.pickers[picker].picker.vtable = class_vtable(&ComboBoxClass::LinkedComboBox);
	picker
}

/// The picker deleted (its destructor: its vtable, then the picker's), and
/// its storage freed.
fn delete_picker(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
	cx.ui.windows.pickers[picker].picker.vtable = class_vtable(&ComboBoxClass::LinkedComboBox);
	ComboBox::destruct(cx, picker);
	cx.ui.windows.free_picker(cx.es, picker);
}

/// The popup made in zero-filled storage, then constructed.
fn make_popup(cx: &mut UiCx<'_>) -> civ3_engine::regions::WindowId {
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	popup
}

/// The popup deleted: its destructor, and its storage freed.
fn delete_popup(cx: &mut UiCx<'_>, popup: civ3_engine::regions::WindowId) {
	GamePopup::destruct(cx, popup);
	cx.ui.windows.free(cx.es, popup);
}

/// The popup of the city's (type, id) done (IMPROVEMENT_COMPLETE, with the
/// owner's leader's title, the city's name and a link to what it built) and
/// its picture, a unit's icon or an improvement's small one, over the map
/// centred on the city; its picker of the city's next production
/// (`city_production_picker`), whose choice the city takes as the person
/// leaves it (0x004b8740): the popup's answer and the build chosen. The
/// popup and the picker, at their places in the original's frame, last
/// until the city has taken the choice (`production_done_end`).
pub fn production_done_popup(
	cx: &mut UiCx<'_>,
	city: CityRef,
	r#type: i32,
	id: i32,
) -> BuildChoice {
	const UNIT_LINK: i32 = 9;

	let picker = make_picker(cx);
	if let Some(old) = cx.ui.production_done_picker.replace(picker) {
		delete_picker(cx, old);
	}
	let popup = make_popup(cx);
	if let Some(old) = cx.ui.production_done_popup.replace(popup) {
		delete_popup(cx, old);
	}
	let main = cx.ui.console.id;
	ComboBox::set_list_overlap(cx, picker, Some(main));
	city_production_picker(cx, city, picker);
	let own = cx.gs.cities[city].owner;
	let government = cx.gs.players[own as usize].government;
	let gender = Leader::leader_gender(cx.gs, i32::from(own));
	let title = leader_title(&mut cx.rules(), government, gender).to_vec();
	text_param_string(cx.es, 0, &title, NONE as i32, NONE as i32);
	let name = cx.gs.cities[city].name.view().to_vec();
	text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
	let pedia = cx.ui.civilopedia.id;
	let link = |cx: &mut UiCx<'_>, unit_type: i32, k: i32| {
		Civilopedia::entry_index(cx.ui, pedia, unit_type, k)
	};
	let improvement_link = |cx: &mut UiCx<'_>, building_id: i32| {
		let kind = civilopedia_kind(cx.gs, building_id as u32) as i32;
		link(cx, building_id, kind)
	};
	let unit_name =
		(r#type == City::UNIT).then(|| scenario::unit_type(cx.gs, id).name.view().to_vec());
	if r#type == City::IMPROVEMENT {
		let name = scenario::building(cx.gs, id).name.view().to_vec();
		let target = improvement_link(cx, id);
		text_param_link(cx.es, 0, &name, target);
	} else if r#type == City::UNIT {
		let target = link(cx, id, UNIT_LINK);
		text_param_link(cx.es, 0, &unit_name.unwrap_or_default(), target);
	}
	let (next_type, next) = {
		let city_data = &cx.gs.cities[city];
		(city_data.order.r#type, city_data.order.id)
	};
	if next_type == City::IMPROVEMENT {
		let target = improvement_link(cx, next);
		text_param_list(cx.es, 0, Some(picker), target);
	} else if next_type == City::UNIT {
		let target = link(cx, next, UNIT_LINK);
		text_param_list(cx.es, 0, Some(picker), target);
	}
	scroll_bar_defaults_large(cx);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(
		cx,
		popup,
		&script,
		STR_IMPROVEMENT_COMPLETE,
		-1,
		None,
		0,
		None,
	);
	let picture = |cx: &mut UiCx<'_>, icon: Option<civ3_engine::flc::SpriteRef>| {
		let grid = BasePopup::choices(cx, popup);
		let count = SpriteBoxState::of(&cx.ui.windows, grid).pictures.list.count;
		cx.ui.windows.part_mut::<BasePopup>(popup).inline_picture =
			if count == 0 { icon } else { None };
		crate::controls::choice_grid::popup_picture_set(cx, grid, icon, None, 0);
	};
	if r#type == City::IMPROVEMENT {
		let icon = crate::interface_art::BuildingIcon::get_sprite(cx, id, i32::from(own), false);
		picture(cx, Some(icon));
	} else if r#type == City::UNIT {
		let index = icon_index(&mut cx.rules(), id, i32::from(own), 0);
		let icon = crate::city::city_form_methods::unit_icon(cx, index);
		picture(cx, icon);
	}
	let (x, y) = {
		let city_data = &cx.gs.cities[city];
		(i32::from(city_data.x), i32::from(city_data.y))
	};
	crate::main_screen::Console::show_tile(cx, main, x, y);
	let shown = BasePopup::exec(cx, popup, 0, None) as u32;
	let chosen = cx.ui.windows.pickers[picker].picker.selected_id;
	let record = Civilopedia::link_record(cx, pedia, chosen);
	let kind = Civilopedia::link_kind(cx, pedia, chosen);
	BuildChoice {
		answer: shown as i32,
		r#type: if kind == UNIT_LINK {
			City::UNIT
		} else {
			City::IMPROVEMENT
		},
		id: record,
	}
}

/// The popup and the picker let go (0x004b8a22's part): the first text
/// parameter's list, the picker, dropped, then the popup and the picker
/// deleted.
pub fn production_done_end(cx: &mut UiCx<'_>) {
	cx.es.text_param_lists[0].picker = None;
	if let Some(popup) = cx.ui.production_done_popup.take() {
		delete_popup(cx, popup);
	}
	if let Some(picker) = cx.ui.production_done_picker.take() {
		delete_picker(cx, picker);
	}
}
