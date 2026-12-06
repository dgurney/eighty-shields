//! What a unit command does (MainScreen::issue_command) and the upgrade
//! of all the screen player's units of a type.

use civ3_base::literals::source as literals;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::interface::{Network, Popup as RulesPopup};
use civ3_game::map::map::city_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_unit, map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::state::UiCx;

/// MainScreen::mode values for tile-targeting commands.
const goto_mode: i32 = 1;
const airdrop_mode: i32 = 4;
const bombard_mode: i32 = 6;
const airlift_mode: i32 = 8;
const group_goto_mode: i32 = 0x12;
const teleport_mode: i32 = 0x16;

/// Worker job parameters: job index, Unit::State, and Animation::Kind (0 =
/// none).
#[derive(Clone, Copy)]
struct Job {
	job: i32,
	state: i32,
	animation: i32,
}

// Worker jobs by UnitType::worker_actions bit.
const road: Job = Job {
	job: 3,
	state: 5,
	animation: 0,
};
const railroad: Job = Job {
	job: 4,
	state: 6,
	animation: 0xd,
};
const fortress: Job = Job {
	job: 2,
	state: 4,
	animation: 0,
};
const barricade: Job = Job {
	job: 0xc,
	state: 0xe,
	animation: 0,
};
const mine: Job = Job {
	job: 0,
	state: 2,
	animation: 0xe,
};
const clear_forest: Job = Job {
	job: 6,
	state: 8,
	animation: 0x11,
};
const clear_jungle: Job = Job {
	job: 7,
	state: 9,
	animation: 0x10,
};
const plant_forest: Job = Job {
	job: 5,
	state: 7,
	animation: 0,
};
const clear_pollution: Job = Job {
	job: 8,
	state: 0xa,
	animation: 0,
};

const none: u32 = 0xffff_ffff;

impl MainScreen {
	/// What the unit command `command` does for `u`, or for none the
	/// selected unit (0x004daa70, C3X's Main_Screen_Form_issue_command):
	/// nothing in a network game for a unit whose 0x248 names one or that a
	/// battle holds (0); nothing where the unit cannot carry it out (0);
	/// else by the command's word, an order, a special action, a worker's
	/// job, an air mission or an automatic order, carried out at once or
	/// its mode for a tile entered. 1 but for a command of a word it does
	/// not know (0).
	pub fn issue_command(cx: &mut UiCx<'_>, id: WindowId, command: u32, u: Option<UnitRef>) -> u8 {
		let u = match u.or(cx
			.ui
			.windows
			.part::<MainScreen>(id)
			.current_unit_holder
			.current_unit)
		{
			Some(u) => u,
			None => return 1,
		};
		if is_multiplayer(cx.gs) {
			let opponent = cx.gs.units[u].opponent;
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if find_unit(cx.gs, opponent).is_some()
				|| cx.ui.check_current_combat(cx.gs, cx.es, x, y)
			{
				return 0;
			}
		}
		if !Unit::can_perform_command(&mut cx.rules(), u, command) {
			return 0;
		}
		let can = |cx: &mut UiCx<'_>, command: u32| {
			Unit::can_perform_command(&mut cx.rules(), u, command)
		};
		let mine_screen = |cx: &UiCx<'_>| {
			cx.gs.units[u].owner == cx.ui.windows.part::<MainScreen>(id).screen_player
		};
		let set_mode =
			|cx: &mut UiCx<'_>, mode: i32| MainScreen::set_mode(cx, id, mode, none as i32);
		let job = |cx: &mut UiCx<'_>, j: Job| {
			let (owner, x, y) = (cx.gs.units[u].owner, cx.gs.units[u].x, cx.gs.units[u].y);
			Player::can_do_worker_job(&mut cx.rules(), owner, j.job, x, y, true)
		};
		let begin = |cx: &mut UiCx<'_>, j: Job| {
			let shown = cx
				.ui
				.windows
				.part::<MainScreen>(id)
				.unit_on_screen(cx.gs, u, 0, 0)
				!= 0;
			let a = &mut cx.gs.units[u].animation;
			if j.animation != 0 && shown && a.holds_art != 0 {
				a.queued_kind = j.animation;
				a.direction = a.playing_direction;
			}
			Unit::set_state(&mut cx.rules(), u, j.state);
		};
		match command >> 28 {
			UnitType::orders => match command {
				1 => {
					Unit::skip_turn(cx.gs, u);
					1
				}
				2 => {
					if !is_multiplayer(cx.gs) {
						MainScreen::select_unit(cx, id, None, 0);
					}
					1
				}
				4 => {
					MainScreen::fortify(cx, id, u);
					1
				}
				8 => {
					if is_multiplayer(cx.gs) || MainScreen::confirm_disband(cx, id, u) != 0 {
						Unit::disband(&mut cx.rules(), u);
					}
					1
				}
				0x10 => {
					// Reset pathfinder cache so goto searches fresh.
					let net = &mut cx.gs.trade_net;
					net.key_x = -1;
					net.key_y = -1;
					net.key_unit = None;
					net.key_player = -1;
					net.key_flags = 0;
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					let s = cx.ui.windows.part_mut::<MainScreen>(id);
					s.drag = [x, y, x, y];
					let mode = if s.joining != 0 {
						group_goto_mode
					} else {
						goto_mode
					};
					s.dragging = 1;
					set_mode(cx, mode);
					let s = cx.ui.windows.part_mut::<MainScreen>(id);
					s.goto_shown =
						u8::from(s.current_unit_holder.current_unit.is_some() && s.mode == mode);
					1
				}
				0x20 => {
					Unit::set_state(&mut cx.rules(), u, Unit::explore);
					1
				}
				0x40 => {
					// Sentry: set status bit 7, then fortify.
					cx.gs.units[u].status |= 0x80;
					MainScreen::issue_command(cx, id, 4, Some(u));
					1
				}
				_ => 0,
			},
			UnitType::special_actions => match command {
				0x10000001 => {
					MainScreen::load(cx, id, u);
					1
				}
				0x10000002 => {
					if !can(cx, command) {
						return 1;
					}
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					Unit::disembark_passengers(&mut cx.rules(), u, x, y);
					if mine_screen(cx) {
						let gui = cx.ui.main_gui();
						dispatch::refresh(cx, gui);
					}
					1
				}
				0x10000004 => {
					if can(cx, command) {
						set_mode(cx, airlift_mode);
					}
					1
				}
				0x10000008 => {
					if !can(cx, command) {
						return 1;
					}
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					let tile = map::tile_at(cx.gs, x, y);
					cx.gs.tiles[tile].is_water();
					if cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_city() {
						return 1;
					}
					if cx.gs.tiles[map::tile_at(cx.gs, x, y)].get_overlays(0) & 0x1000001f != 0 {
						let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
						Unit::attack_tile(&mut cx.rules(), u, ux, uy, false);
					}
					1
				}
				0x10000010 => {
					if !can(cx, command) {
						return 1;
					}
					if Unit::has_ability(cx.gs, u, 0x14) {
						set_mode(cx, bombard_mode);
					} else {
						let range = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).bombard_range;
						let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
						MainScreen::set_mode_range(cx, id, bombard_mode, range, x, y);
					}
					1
				}
				0x10000020 => {
					if can(cx, command) {
						let range =
							scenario::unit_type(cx.gs, cx.gs.units[u].r#type).operational_range;
						let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
						MainScreen::set_mode_range(cx, id, airdrop_mode, range, x, y);
					}
					1
				}
				0x10000040 => {
					if !can(cx, command) {
						return 1;
					}
					let army = Unit::form_army(&mut cx.rules(), u);
					if let Some(army) = army
						&& cx.gs.units[u].owner == cx.ui.screen_player()
					{
						MainScreen::select_unit(cx, id, Some(army), 0);
					}
					1
				}
				0x10000080 => {
					if can(cx, command)
						&& city_at(cx.gs, cx.gs.units[u].x, cx.gs.units[u].y).is_some()
					{
						Unit::hurry_production(&mut cx.rules(), u);
					}
					1
				}
				0x10000100 => {
					if !can(cx, command) {
						return 1;
					}
					if mine_screen(cx)
						&& !is_multiplayer(cx.gs)
						&& MainScreen::confirm_upgrade(cx, id, u) == 0
					{
						return 1;
					}
					// The game at its most units makes no new unit, whose
					// owner the original reads through null.
					let upgraded = Unit::upgrade(&mut cx.rules(), u, false);
					if let Some(upgraded) = upgraded
						&& cx.ui.screen_player() == cx.gs.units[upgraded].owner
						&& !is_multiplayer(cx.gs)
					{
						MainScreen::select_unit(cx, id, Some(upgraded), 0);
					}
					1
				}
				0x10000200 => {
					if can(cx, command) {
						Unit::rescue_captive(&mut cx.rules(), u);
					}
					1
				}
				0x10008000 => {
					if can(cx, command) {
						set_mode(cx, teleport_mode);
					}
					1
				}
				0x10100000 => {
					if !can(cx, command) {
						return 1;
					}
					if is_multiplayer(cx.gs) || MainScreen::confirm_sacrifice(cx, id, u) != 0 {
						Unit::sacrifice(&mut cx.rules(), u);
					}
					1
				}
				0x10200000 => {
					if can(cx, command) {
						Unit::start_science_age(&mut cx.rules(), u);
					}
					1
				}
				_ => 0,
			},
			UnitType::worker_actions => match command {
				0x20000001 => {
					let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
					if can(cx, command)
						&& civ3_game::map::Map::colony_blocked(cx.gs, x, y, owner) as u32 == 0
					{
						Unit::build_colony(&mut cx.rules(), u);
					}
					1
				}
				0x20000002 => {
					let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
					if can(cx, command)
						&& civ3_game::map::Map::city_site_blocked(cx.gs, x, y, owner, true) == 0
						&& (is_multiplayer(cx.gs) || {
							let territory =
								i32::from(cx.gs.tiles[map::tile_at(cx.gs, x, y)].get_territory());
							Unit::confirm_war(&mut cx.rules(), u, territory, true)
						}) {
						if mine_screen(cx) {
							civ3_game::audio_policy::map_music_next_track(&mut cx.rules());
						}
						MainScreen::found_city(cx, id);
					}
					// Every attempt at founding a city counts toward tutorial
					// achievements.
					if mine_screen(cx) && !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
						cx.gs.tutorial.given[5] += 1;
					}
					1
				}
				0x20000004 => {
					if can(cx, command) && job(cx, road) {
						begin(cx, road);
						if mine_screen(cx) {
							civ3_game::audio_policy::map_music_next_track(&mut cx.rules());
						}
					}
					1
				}
				0x20000008 => {
					if can(cx, command) && job(cx, railroad) {
						begin(cx, railroad);
					}
					1
				}
				0x20000010 => {
					if can(cx, command) {
						if job(cx, fortress) {
							Unit::set_state(&mut cx.rules(), u, fortress.state);
						}
					} else if can(cx, 0x20010000) && job(cx, barricade) {
						Unit::set_state(&mut cx.rules(), u, barricade.state);
					}
					1
				}
				0x20000020 => {
					if can(cx, command) && job(cx, mine) {
						begin(cx, mine);
					}
					1
				}
				0x20000040 => {
					MainScreen::irrigate(cx, id, u);
					1
				}
				0x20000080 => {
					if can(cx, command) && job(cx, clear_forest) {
						begin(cx, clear_forest);
					}
					1
				}
				0x20000100 => {
					if can(cx, command) && job(cx, clear_jungle) {
						begin(cx, clear_jungle);
					}
					1
				}
				0x20000200 => {
					if can(cx, command) && job(cx, plant_forest) {
						Unit::set_state(&mut cx.rules(), u, plant_forest.state);
					}
					1
				}
				0x20000400 => {
					if can(cx, command) && job(cx, clear_pollution) {
						Unit::set_state(&mut cx.rules(), u, clear_pollution.state);
					}
					1
				}
				0x20000800 => {
					MainScreen::automate(cx, id, u);
					1
				}
				0x20001000 => {
					MainScreen::join_city(cx, id, u);
					1
				}
				0x20002000 => {
					MainScreen::build_airfield(cx, id, u);
					1
				}
				0x20004000 => {
					MainScreen::build_radar_tower(cx, id, u);
					1
				}
				0x20008000 => {
					MainScreen::build_outpost(cx, id, u);
					1
				}
				0x20010000 => {
					MainScreen::build_barricade(cx, id, u);
					1
				}
				_ => 0,
			},
			UnitType::air_missions => match command {
				0x30000001 => {
					MainScreen::bombing(cx, id, u);
					1
				}
				0x30000002 => {
					MainScreen::recon(cx, id, u);
					1
				}
				0x30000004 => {
					MainScreen::intercept(cx, id, u);
					1
				}
				0x30000008 => {
					MainScreen::rebase(cx, id, u);
					1
				}
				0x30000010 => {
					MainScreen::precision_strike(cx, id, u);
					1
				}
				_ => 0,
			},
			UnitType::actions_mix => {
				let order: fn(&mut UiCx<'_>, WindowId, UnitRef) = match command {
					0x40000001 => MainScreen::sentry_wait,
					0x40000002 => MainScreen::auto_bombard,
					0x40000004 => {
						// Build colony at target tile (mode 0x13).
						if can(cx, command) {
							MainScreen::job_to_tile(cx, id, Some(u), 0x13);
						}
						return 1;
					}
					0x40000008 => MainScreen::road_to_tile,
					0x40000010 => MainScreen::railroad_to_tile,
					0x40000020 => MainScreen::auto_trade_routes,
					0x40000040 => MainScreen::auto_irrigate,
					0x40000080 => MainScreen::auto_clear_forest,
					0x40000100 => MainScreen::auto_clear_swamp,
					0x40000200 => MainScreen::auto_clear_pollution,
					0x40000400 => MainScreen::auto_city_actions,
					0x40000800 => MainScreen::auto_save_tiles,
					0x40001000 => MainScreen::auto_air_bombard,
					0x40002000 => MainScreen::auto_precision_strike,
					0x40004000 => MainScreen::auto_save_city_tiles,
					0x40008000 => MainScreen::go_to_city,
					0x40010000 => MainScreen::rename_unit,
					_ => return 0,
				};
				order(cx, id, u);
				1
			}
			_ => 1,
		}
	}

	/// The upgrade of all the screen player's units of `type` that can
	/// upgrade (0x004de8b0, C3X's Main_Screen_Form_upgrade_all_units): the
	/// game's popup's NO_UNITS_TO_UPGRADE_ALL where none can, its
	/// NO_GOLD_TO_UPGRADE_ALL where they cost more than the treasury, else
	/// the script's UPGRADE_ALL (the type, how many and the cost) on a popup
	/// on the stack, whose first choice upgrades each, the selected one
	/// selected again outside a network game.
	pub fn upgrade_all_units(cx: &mut UiCx<'_>, id: WindowId, r#type: i32) {
		let form = crate::popup::popup::get_popup_form(cx);
		// Each of the screen player's units of the type that can upgrade, as
		// the walk of the list reaches it: an upgrade spends the treasury
		// and makes and ends units, which the walk's later tests see.
		let each = |cx: &mut UiCx<'_>, f: &mut dyn FnMut(&mut UiCx<'_>, UnitRef)| {
			let mut unit_id = 0;
			while unit_id <= cx.gs.unit_list.last {
				let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
				if let Some(u) = find_unit(cx.gs, unit_id)
					&& cx.gs.units[u].owner == screen_player
					&& cx.gs.units[u].r#type == r#type
					&& Unit::can_perform_command(&mut cx.rules(), u, 0x10000100)
				{
					f(cx, u);
				}
				unit_id += 1;
			}
		};
		let mut count = 0;
		let mut cost = 0u32;
		each(cx, &mut |cx, u| {
			count += 1;
			cost = cost.wrapping_add(Unit::upgrade_cost(cx.gs, u) as u32);
		});
		let tell = |cx: &mut UiCx<'_>, key: &[u8]| {
			let flags = if is_multiplayer(cx.gs) {
				RulesPopup::not_now
			} else {
				0
			};
			let script = cx.ui.script_path.view().to_vec();
			Popup::form_set_text(cx, form, &script, key, none as i32, None, flags, None);
			Popup::show(cx, form, 0, None);
		};
		let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
		if count == 0 {
			text_param_string(cx.es, 0, &name, -1, -1);
			tell(cx, literals::str_no_units_to_upgrade_all.get());
			return;
		}
		let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let owner = &cx.gs.players[screen_player as usize];
		if cost as i32 > (owner.gold_rest as u32).wrapping_add(owner.gold_key as u32) as i32 {
			text_param_int(cx.es, 0, cost as i32);
			tell(cx, literals::str_no_gold_to_upgrade_all.get());
			return;
		}
		frame_popup(cx, |cx, popup| {
			text_param_string(cx.es, 0, &name, -1, -1);
			text_param_int(cx.es, 0, count);
			text_param_int(cx.es, 1, cost as i32);
			let script = cx.ui.script_path.view().to_vec();
			dispatch::set_script_text(
				cx,
				popup,
				&script,
				literals::str_upgrade_all.get(),
				-1,
				None,
				0,
				None,
			);
			if Popup::show(cx, popup, 0, None) as u32 == 0 {
				each(cx, &mut |cx, u| {
					let selected = cx
						.ui
						.windows
						.part::<MainScreen>(id)
						.current_unit_holder
						.current_unit;
					if Some(u) == selected && !is_multiplayer(cx.gs) {
						let upgraded = Unit::upgrade(&mut cx.rules(), u, false);
						MainScreen::select_unit(cx, id, upgraded, 0);
					} else {
						Unit::upgrade(&mut cx.rules(), u, false);
					}
				});
			}
		});
	}
}
