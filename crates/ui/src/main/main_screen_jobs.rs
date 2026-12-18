//! The main screen's mode of a worker's job to a tile and its production
//! menu of a city.

use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::city::{City, CityRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};

use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::engine::form::Window;
use crate::main_screen::Console;
use crate::popup::popup::popup_form;
use crate::screen_statics::Civ3PullDown;
use crate::state::UiCx;

/// The worker job's tech (TFRM's 3: a road, 4: a railroad).
fn job_tech(cx: &UiCx<'_>, job: i32) -> i32 {
	scenario::record(cx.gs.scenario.worker_jobs.as_deref(), job).required_tech
}

impl Console {
	/// A worker's job to a tile (0x004e2c30): the mode of a road (0x11, its
	/// cursor 2), a railroad (0x12, cursor 3) or a colony that either leads
	/// to (0x13, cursor 0xe), where `unit`'s type and its owner's techs and
	/// resources allow it, with its cursor and the target under the mouse
	/// where it is off the map. A worker by the AI's strategy (bit 12) does
	/// every job; else the road's and railroad's by the type's worker
	/// actions.
	pub fn road_or_colony_to(cx: &mut UiCx<'_>, id: WindowId, unit: Option<UnitRef>, orders: i32) {
		popup_form(cx);
		let Some(unit) = unit else {
			return;
		};
		let r#type = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type);
		let worker = (r#type.ai_strategies >> UnitPrototype::TERRAFORM) & 1 != 0;
		let actions = r#type.actions[UnitPrototype::WORKER_ACTIONS as usize];
		let railroad = worker || (actions >> 3) & 1 != 0;
		let road = worker || (actions >> 2) & 1 != 0;
		if !railroad && !road {
			return;
		}
		let (owner, x, y) = (
			cx.gs.units[unit].owner,
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
		);
		let can = |cx: &mut UiCx<'_>, job: i32| {
			let tech = job_tech(cx, job);
			Leader::has_tech(cx.gs, owner, tech)
				&& Leader::has_terraforming_resources_at(cx.gs, owner, job, x, y)
		};
		let cursor = match orders {
			Unit::ROAD_TO => {
				if !road || !can(cx, TerraformImprovement::ROAD) {
					return;
				}
				2
			}
			Unit::RAILROAD_TO => {
				if !railroad || !can(cx, TerraformImprovement::RAILROAD) {
					return;
				}
				3
			}
			Unit::COLONY => {
				if !worker {
					return;
				}
				if !can(cx, TerraformImprovement::ROAD) && !can(cx, TerraformImprovement::RAILROAD)
				{
					return;
				}
				0xe
			}
			_ => return,
		};
		Console::set_mode(cx, id, cursor, -1);
	}

	/// The production menu of `city` at (sx, sy) on the screen, on the
	/// right-click menu split into pages of 0x16 where it is longer, its
	/// choice the city's production (in a network game sent): the item's
	/// link, a unit type's (kind 9, order kind 2) or an improvement's (1).
	pub fn production_menu(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, sx: i32, sy: i32) {
		let (mut px, mut py) = (sx, sy);
		let menu = cx.ui.right_click_menu.id;
		crate::city::city_production_menu::city_production_menu(cx, city, menu);
		Window::to_screen(cx, id, &mut px, &mut py);
		let count = cx.ui.windows.part::<PullDown>(menu).count;
		if count > 0x16 {
			PullDown::split(cx, menu, 0, count - 1, 0x16);
		}
		PullDown::show(cx, menu, px, py, None);
		let chosen = PullDown::selected(cx, menu);
		let item = (0..0x100)
			.contains(&chosen)
			.then(|| cx.ui.windows.part::<PullDown>(menu).items[chosen as usize].id);
		cx.ui.windows.part_mut::<Civ3PullDown>(menu).scroll.reset();
		let Some(item) = item.filter(|&item| item >= 0) else {
			return;
		};
		let pedia = cx.ui.civilopedia.id;
		let record = Civilopedia::link_record(cx, pedia, item);
		let kind = if Civilopedia::link_kind(cx, pedia, item) != 9 {
			1
		} else {
			2
		};
		if is_multiplayer(cx.gs) {
			crate::net::senders::send_city_production(cx, city, kind, record);
			return;
		}
		City::set_production(&mut cx.rules(), city, kind, record, 1);
		cx.ui.windows.part_mut::<Console>(id).render.map_redraw = 1;
	}
}
