//! The handlers of the network game's received messages of cities'
//! production, queues and citizens (`net::received`).

use civ3_game::city::{CitizenRef, City, CityRef};
use civ3_game::player::Leader;
use civ3_game::state::find_city;

use crate::city_form::CityManagementWindow;
use crate::controls::window::window_redraw;
use crate::engine::form::Window;
use crate::net::messages::{
	CityProductionMessage, CityQueueChangeMessage, RightClickCitizenMessage,
};
use crate::net::received::received::player_index;
use crate::net::received::{
	AcquireCityMessage, DeleteQueueAllMessage, SpaceshipPopupMessage, spaceship_choice,
};
use crate::state::UiCx;

/// A citizen of the city by its index in the city's citizens, or none.
fn citizen_of(cx: &UiCx<'_>, city: CityRef, index: i32) -> Option<CitizenRef> {
	cx.gs.cities[city].citizens.object(index)
}

/// (0x00476d80, mp_receive_city_production) A city's production set where it may
/// build it; the City View's list and art redrawn where it is shown, else
/// the map.
pub fn receive_city_production(cx: &mut UiCx<'_>, message: &CityProductionMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	let (r#type, id) = (message.r#type, message.id);
	if (r#type == City::UNIT && City::can_build_unit(cx.gs, city, id, true, false))
		|| (r#type == City::IMPROVEMENT && City::can_build_improvement(cx.gs, city, id, true))
	{
		City::set_production(&mut cx.rules(), city, r#type, id, 1);
	}
	let form = cx.ui.city_management.id;
	if Window::shown(cx, form) == 0 {
		cx.ui.animator_mut().map_redraw = 1;
		return;
	}
	let list = cx
		.ui
		.windows
		.part::<CityManagementWindow>(form)
		.production_list
		.id;
	crate::list_box::ClickOnlyListBox::city_refresh(cx, list);
	// The shown city, which the form has while it is shown.
	if let Some(shown) = cx.ui.windows.part::<CityManagementWindow>(form).city {
		let order = cx.gs.cities[shown].order;
		if order.r#type == City::UNIT {
			CityManagementWindow::load_unit_art(cx, form, order.id);
		}
	}
	window_redraw(cx, form);
}

/// (0x00477500, mp_receive_city_queue_change) A city's queue's row set; the City
/// View told where it is shown with this machine's player's city.
pub fn receive_city_queue_change(cx: &mut UiCx<'_>, message: &CityQueueChangeMessage) {
	// The original reads the city's owner whether or not the city is found
	// (0x00477548), through the list's null where it is not; the rewrite
	// takes no city as no change.
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	cx.gs.cities[city].queue_set(message.r#type, message.id, message.row, message.add);
	if i32::from(cx.gs.cities[city].owner) != cx.ui.screen_player() {
		return;
	}
	let form = cx.ui.city_management.id;
	if Window::shown(cx, form) != 0 {
		CityManagementWindow::queue_changed(
			cx,
			form,
			message.r#type,
			message.id,
			message.add as u32,
			message.selected,
		);
	}
}

/// (0x00478350, mp_receive_right_click_citizen) A city's citizens changed: with
/// no citizen, a draft (no worker) or a worker made a specialist; with no
/// worker, the citizen made of the kind; else the citizen made a
/// specialist and the worker's tile taken over by it.
pub fn receive_right_click_citizen(cx: &mut UiCx<'_>, message: &RightClickCitizenMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	let kind = message.specialist;
	if message.citizen == -1 {
		if message.worker == -1 {
			City::draft_citizen(&mut cx.rules(), city);
		} else {
			let z = citizen_of(cx, city, message.worker);
			City::promote_to_specialist(cx.gs, city, z, kind);
		}
		return;
	}
	// A citizen or worker that the city does not have, which another
	// machine's message can name, is no change: the original writes through
	// the list's null.
	if message.worker == -1 {
		let Some(z) = citizen_of(cx, city, message.citizen) else {
			return;
		};
		cx.gs.citizens[z].worker_type = kind;
		if kind != cx.gs.scenario.default_citizen {
			cx.gs.citizens[z].mood = 4;
		}
		City::base_compute(cx.gs, city);
		return;
	}
	let (Some(z), Some(other)) = (
		citizen_of(cx, city, message.citizen),
		citizen_of(cx, city, message.worker),
	) else {
		return;
	};
	let tile = i32::from(cx.gs.citizens[z].tile);
	City::remove_working_tile(cx.gs, city, tile);
	City::promote_to_specialist(cx.gs, city, Some(z), message.specialist);
	let other_tile = i32::from(cx.gs.citizens[other].tile);
	City::remove_working_tile(cx.gs, city, other_tile);
	City::add_working_tile(cx.gs, city, tile);
}

/// (0x00478c00, mp_receive_delete_queue_all) A city's queue emptied.
pub fn receive_delete_queue_all(cx: &mut UiCx<'_>, message: &DeleteQueueAllMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	while cx.gs.cities[city].queue_count > 0 {
		cx.gs.cities[city].queue_set(0, -1, 0, 0);
	}
}

/// (0x0047a230, mp_receive_spaceship_popup) A choice of the spaceship
/// screen: the city shown, or the part built in it now, next or last,
/// taken from the other city's queue or production.
pub fn receive_spaceship_popup(cx: &mut UiCx<'_>, message: &SpaceshipPopupMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	let choice = message.choice;
	if choice == spaceship_choice::SHOW_CITY {
		if message.player != cx.ui.screen_player() {
			return;
		}
		let spaceship = cx.ui.spaceship_screen.id;
		crate::advisor_spaceship::SpaceShipView::close_screen(cx, spaceship);
		let screen = cx.ui.console.id;
		Window::set_default_focus(cx, screen);
		City::zoom_to(&mut cx.rules(), city, 0);
		return;
	}
	if choice != spaceship_choice::BUILD_NOW
		&& choice != spaceship_choice::BUILD_NEXT
		&& choice != spaceship_choice::BUILD_LAST
	{
		return;
	}
	let part = message.part;
	// The part built in this city, by the choice.
	let build = |cx: &mut UiCx<'_>| {
		if choice == spaceship_choice::BUILD_NOW {
			City::set_production(&mut cx.rules(), city, City::IMPROVEMENT, part, 1);
		} else {
			let index = if choice == spaceship_choice::BUILD_NEXT {
				0
			} else {
				-1
			};
			cx.gs.cities[city].queue_add(City::IMPROVEMENT, part, index, true);
		}
	};
	// The part taken from the other city: out of its queue's entry, or for
	// entry 0 from its production, which the next of its queue takes over,
	// or the AI's choice where its queue is empty. The list's look-up gives
	// none for -1 as the original's test of it does.
	if let Some(other) = find_city(cx.gs, message.other) {
		let entry = message.entry;
		if entry != 0 {
			cx.gs.cities[other].queue_set(City::IMPROVEMENT, part, entry - 1, 0);
		} else if !City::next_in_queue(&mut cx.rules(), other) {
			City::ai_base_reset(&mut cx.rules(), other, false);
			if choice != spaceship_choice::BUILD_LAST {
				build(cx);
				return;
			}
		}
	}
	build(cx);
}

/// (0x0047a530, mp_receive_acquire_city) A city that converts captured by
/// the player.
pub fn receive_acquire_city(cx: &mut UiCx<'_>, message: &AcquireCityMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	if let Some(player) = player_index(message.player) {
		Leader::do_post_acquire_city(&mut cx.rules(), player, city, false, true);
	}
}
