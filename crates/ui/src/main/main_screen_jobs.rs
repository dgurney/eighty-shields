//! The main screen's mode of a worker's job to a tile and its production
//! menu of a city.

use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::city::{City, CityRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::scenario;
use civ3_game::unit::UnitRef;

use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::engine::form::Window;
use crate::main_screen::MainScreen;
use crate::popup::popup::get_popup_form;
use crate::screen_statics::RightClickMenu;
use crate::state::UiCx;

/// The worker job's tech (TFRM's 3: a road, 4: a railroad).
fn job_tech(cx: &UiCx<'_>, job: i32) -> i32 {
	scenario::record(&cx.gs.scenario.worker_jobs, job).required_tech
}

impl MainScreen {
	/// A worker's job to a tile (0x004e2c30): the mode of a road (0x11, its
	/// cursor 2), a railroad (0x12, cursor 3) or a colony that either leads
	/// to (0x13, cursor 0xe), where `u`'s type and its owner's techs and
	/// resources allow it, with its cursor and the target under the mouse
	/// where it is off the map. A worker by the AI's strategy (bit 12) does
	/// every job; else the road's and railroad's by the type's worker
	/// actions.
	pub fn job_to_tile(cx: &mut UiCx<'_>, id: WindowId, u: Option<UnitRef>, mode: i32) {
		get_popup_form(cx);
		let Some(u) = u else {
			return;
		};
		let r#type = scenario::unit_type(cx.gs, cx.gs.units[u].r#type);
		let worker = (r#type.ai_strategies >> 12) & 1 != 0;
		let actions = r#type.actions[UnitType::WORKER_ACTIONS as usize];
		let railroad = worker || (actions >> 3) & 1 != 0;
		let road = worker || (actions >> 2) & 1 != 0;
		if !railroad && !road && !worker {
			return;
		}
		let (owner, x, y) = (cx.gs.units[u].owner, cx.gs.units[u].x, cx.gs.units[u].y);
		let can = |cx: &mut UiCx<'_>, job: i32| {
			let tech = job_tech(cx, job);
			Player::has_tech(cx.gs, owner, tech)
				&& Player::has_resources_for_job(cx.gs, owner, job, x, y)
		};
		let cursor = match mode {
			0x11 => {
				if !road || !can(cx, 3) {
					return;
				}
				2
			}
			0x12 => {
				if !railroad || !can(cx, 4) {
					return;
				}
				3
			}
			0x13 => {
				if !worker {
					return;
				}
				if !can(cx, 3) && !can(cx, 4) {
					return;
				}
				0xe
			}
			_ => return,
		};
		if cx.ui.windows.part::<MainScreen>(id).mode != cursor {
			let (hot_x, hot_y) = (
				cx.ui.cursor_hot_x[cursor as usize],
				cx.ui.cursor_hot_y[cursor as usize],
			);
			MainScreen::mode_cursor(cx, id, cursor, hot_x, hot_y);
		}
		cx.ui.windows.part_mut::<MainScreen>(id).unknown_4ed4 = -1;
		// The target is set only where the tile under the mouse is off the
		// map, where the callee answers 1.
		let (mut tile_x, mut tile_y) = (mode, 0);
		let s = cx.ui.windows.part::<MainScreen>(id);
		let (mouse_x, mouse_y) = (s.mouse_x, s.mouse_y);
		if MainScreen::tile_from_point(cx, id, mouse_x, mouse_y, &mut tile_x, &mut tile_y) as u32
			== 0
		{
			return;
		}
		MainScreen::mode_target(cx, id, tile_x, tile_y);
		let mode = cx.ui.windows.part::<MainScreen>(id).mode;
		if mode != 0 && mode != MainScreen::MODE_7F00 {
			MainScreen::mode_path(cx, id);
		}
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
		let count = cx.ui.windows.part::<ContextMenu>(menu).count;
		if count > 0x16 {
			ContextMenu::split(cx, menu, 0, count - 1, 0x16);
		}
		ContextMenu::run_at(cx, menu, px, py, None);
		let chosen = ContextMenu::get_chosen(cx, menu);
		let item = if (0..0x100).contains(&chosen) {
			cx.ui.windows.part::<ContextMenu>(menu).items[chosen as usize].id
		} else {
			-1
		};
		cx.ui
			.windows
			.part_mut::<RightClickMenu>(menu)
			.scroll
			.reset();
		if item < 0 {
			return;
		}
		let pedia = cx.ui.civilopedia.id;
		let record = Civilopedia::link_record(cx, pedia, item);
		let kind = if Civilopedia::link_kind(cx, pedia, item) != 9 {
			1
		} else {
			2
		};
		if is_multiplayer(cx.gs) {
			crate::net::senders::send_production(cx, city, kind, record);
			return;
		}
		City::set_production(&mut cx.rules(), city, kind, record, 1);
		cx.ui.windows.part_mut::<MainScreen>(id).animator.map_redraw = 1;
	}
}
