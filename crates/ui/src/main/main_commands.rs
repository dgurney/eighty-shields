//! What a unit command does (Console::issue_command) and the upgrade
//! of all the screen player's units of a type.

use civ3_base::literals::source as literals;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::interface::{Network, Popup as RulesPopup};
use civ3_game::map::map::city_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_unit, map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main_screen::Console;
use crate::popup::BasePopup;
use crate::state::UiCx;

/// Console::mode values for tile-targeting commands.
const GOTO_MODE: i32 = 1;
const AIRDROP_MODE: i32 = 4;
const BOMBARD_MODE: i32 = 6;
const AIRLIFT_MODE: i32 = 8;
const GROUP_GOTO_MODE: i32 = 0x12;
const TELEPORT_MODE: i32 = 0x16;

/// Building a railroad requests ROAD immediately. Building a road leaves
/// the current animation alone.
#[derive(Clone, Copy)]
struct Job {
	job: i32,
	animation: i32,
}

impl Job {
	const fn orders(self) -> i32 {
		Unit::orders_for_job(self.job)
	}
}

const ROAD: Job = Job {
	job: TerraformImprovement::ROAD,
	animation: Animation::BLANK,
};
const RAILROAD: Job = Job {
	job: TerraformImprovement::RAILROAD,
	animation: Animation::ROAD,
};
const FORTRESS: Job = Job {
	job: TerraformImprovement::FORTRESS,
	animation: Animation::BLANK,
};
const BARRICADE: Job = Job {
	job: TerraformImprovement::BARRICADE,
	animation: Animation::BLANK,
};
const MINE: Job = Job {
	job: TerraformImprovement::MINE,
	animation: Animation::MINE,
};
const CLEAR_FOREST: Job = Job {
	job: TerraformImprovement::CLEAR_FOREST,
	animation: Animation::FOREST,
};
const CLEAR_WETLANDS: Job = Job {
	job: TerraformImprovement::CLEAR_WETLANDS,
	animation: Animation::JUNGLE,
};
const PLANT_FOREST: Job = Job {
	job: TerraformImprovement::PLANT_FOREST,
	animation: Animation::BLANK,
};
const CLEAR_POLLUTION: Job = Job {
	job: TerraformImprovement::CLEAR_DAMAGE,
	animation: Animation::BLANK,
};

const NONE: u32 = 0xffff_ffff;

impl Console {
	/// What the unit command `command` does for `unit`, or for none the
	/// selected unit (0x004daa70, C3X's Main_Screen_Form_issue_command):
	/// nothing in a network game for a unit whose 0x248 names one or that a
	/// battle holds (0); nothing where the unit cannot carry it out (0);
	/// else by the command's word, an order, a special action, a worker's
	/// job, an air mission or an automatic order, carried out at once or
	/// its mode for a tile entered. 1 but for a command of a word it does
	/// not know (0).
	pub fn issue_command(
		cx: &mut UiCx<'_>,
		id: WindowId,
		command: u32,
		unit: Option<UnitRef>,
	) -> u8 {
		let selected = cx
			.ui
			.windows
			.part::<Console>(id)
			.current_unit_holder
			.current_unit;
		let Some(unit) = unit.or(selected) else {
			return 1;
		};
		if is_multiplayer(cx.gs) {
			let opponent = cx.gs.units[unit].battle.enemy_id;
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			if find_unit(cx.gs, opponent).is_some()
				|| cx.ui.check_for_battles_in_tile(cx.gs, cx.es, x, y)
			{
				return 0;
			}
		}
		if !Unit::can_perform_action(&mut cx.rules(), unit, command) {
			return 0;
		}
		let can = |cx: &mut UiCx<'_>, command: u32| {
			Unit::can_perform_action(&mut cx.rules(), unit, command)
		};
		let mine_screen = |cx: &UiCx<'_>| {
			cx.gs.units[unit].owner == cx.ui.windows.part::<Console>(id).screen_player
		};
		let set_mode = |cx: &mut UiCx<'_>, mode: i32| Console::set_mode(cx, id, mode, -1);
		let job = |cx: &mut UiCx<'_>, j: Job| {
			let (owner, x, y) = (
				cx.gs.units[unit].owner,
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Leader::can_terraform(&mut cx.rules(), owner, j.job, x, y, true)
		};
		let begin = |cx: &mut UiCx<'_>, j: Job| {
			let shown = cx
				.ui
				.windows
				.part::<Console>(id)
				.unit_on_screen(cx.gs, unit, 0, 0);
			let animation = &mut cx.gs.units[unit].animation;
			if j.animation != Animation::BLANK && shown && animation.holds_art != 0 {
				animation.status.set_required_animation(j.animation);
				animation.status.required_direction = animation.status.current_direction;
			}
			Unit::set_orders(&mut cx.rules(), unit, j.orders());
		};
		match command >> 28 {
			UnitPrototype::ORDERS => match command {
				1 => {
					Unit::skip_turn(cx.gs, unit);
					1
				}
				2 => {
					if !is_multiplayer(cx.gs) {
						Console::set_active_unit(cx, id, None, 0);
					}
					1
				}
				4 => {
					Console::fortify(cx, id, unit);
					1
				}
				8 => {
					if is_multiplayer(cx.gs) || Console::confirm_disband(cx, id, unit) != 0 {
						Unit::disband(&mut cx.rules(), unit);
					}
					1
				}
				0x10 => {
					// Reset pathfinder cache so goto searches fresh.
					let net = &mut cx.gs.path_manager;
					net.key_x = -1;
					net.key_y = -1;
					net.key_unit = None;
					net.key_player = -1;
					net.key_flags = 0;
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					let console = cx.ui.windows.part_mut::<Console>(id);
					console.drag = [x, y, x, y];
					let mode = if console.joining != 0 {
						GROUP_GOTO_MODE
					} else {
						GOTO_MODE
					};
					console.dragging = 1;
					set_mode(cx, mode);
					let console = cx.ui.windows.part_mut::<Console>(id);
					console.goto_shown = u8::from(
						console.current_unit_holder.current_unit.is_some() && console.mode == mode,
					);
					1
				}
				0x20 => {
					Unit::set_orders(&mut cx.rules(), unit, Unit::EXPLORE);
					1
				}
				0x40 => {
					cx.gs.units[unit].status |= Unit::SENTRY_ANY;
					Console::issue_command(cx, id, 4, Some(unit));
					1
				}
				_ => 0,
			},
			UnitPrototype::SPECIAL_ACTIONS => match command {
				UnitPrototype::LOAD_ACTION => {
					Console::load(cx, unit);
					1
				}
				UnitPrototype::UNLOAD_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					Unit::unload_transport(&mut cx.rules(), unit, x, y);
					if mine_screen(cx) {
						let gui = cx.ui.game_interface();
						dispatch::redraw(cx, gui);
					}
					1
				}
				UnitPrototype::AIRLIFT_ACTION => {
					if can(cx, command) {
						set_mode(cx, AIRLIFT_MODE);
					}
					1
				}
				UnitPrototype::PILLAGE_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					let tile = &cx.gs.tiles[map::tile_at(cx.gs, x, y)];
					if !tile.has_city() && tile.overlays(0) & 0x1000001f != 0 {
						Unit::attack_tile(&mut cx.rules(), unit, x, y, false);
					}
					1
				}
				UnitPrototype::BOMBARD_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					if Unit::has_ability(cx.gs, unit, UnitPrototype::INFINITE_BOMBARD_RANGE as i32)
					{
						set_mode(cx, BOMBARD_MODE);
					} else {
						let range =
							scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_range;
						let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
						Console::set_mode_range(cx, id, BOMBARD_MODE, range, x, y);
					}
					1
				}
				UnitPrototype::AIRDROP_ACTION => {
					if can(cx, command) {
						let range =
							scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).operational_range;
						let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
						Console::set_mode_range(cx, id, AIRDROP_MODE, range, x, y);
					}
					1
				}
				UnitPrototype::BUILD_ARMY_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					let army = Unit::create_army(&mut cx.rules(), unit);
					if let Some(army) = army
						&& cx.gs.units[unit].owner == cx.ui.screen_player()
					{
						Console::set_active_unit(cx, id, Some(army), 0);
					}
					1
				}
				UnitPrototype::HURRY_PRODUCTION_ACTION => {
					if can(cx, command)
						&& city_at(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y).is_some()
					{
						Unit::hurry_production(&mut cx.rules(), unit);
					}
					1
				}
				UnitPrototype::UPGRADE_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					if mine_screen(cx)
						&& !is_multiplayer(cx.gs)
						&& Console::confirm_upgrade(cx, unit) == 0
					{
						return 1;
					}
					// The game at its most units makes no new unit, whose
					// owner the original reads through null.
					let upgraded = Unit::upgrade(&mut cx.rules(), unit, false);
					if let Some(upgraded) = upgraded
						&& cx.ui.screen_player() == cx.gs.units[upgraded].owner
						&& !is_multiplayer(cx.gs)
					{
						Console::set_active_unit(cx, id, Some(upgraded), 0);
					}
					1
				}
				UnitPrototype::RESCUE_CAPTIVE_ACTION => {
					if can(cx, command) {
						Unit::capture_flag(&mut cx.rules(), unit);
					}
					1
				}
				UnitPrototype::TELEPORT_ACTION => {
					if can(cx, command) {
						set_mode(cx, TELEPORT_MODE);
					}
					1
				}
				UnitPrototype::SACRIFICE_ACTION => {
					if !can(cx, command) {
						return 1;
					}
					if is_multiplayer(cx.gs) || Console::confirm_sacrifice(cx, id, unit) {
						Unit::sacrifice_myself(&mut cx.rules(), unit);
					}
					1
				}
				UnitPrototype::SCIENTIFIC_GOLDEN_AGE_ACTION => {
					if can(cx, command) {
						Unit::increase_science(&mut cx.rules(), unit);
					}
					1
				}
				_ => 0,
			},
			UnitPrototype::WORKER_ACTIONS => match command {
				UnitPrototype::BUILD_COLONY_ACTION => {
					let (x, y, owner) = (
						cx.gs.units[unit].x,
						cx.gs.units[unit].y,
						cx.gs.units[unit].owner,
					);
					if can(cx, command)
						&& civ3_game::map::Civ3World::colony_blocked(cx.gs, x, y, owner) == 0
					{
						Unit::build_colony(&mut cx.rules(), unit);
					}
					1
				}
				UnitPrototype::BUILD_CITY_ACTION => {
					let (x, y, owner) = (
						cx.gs.units[unit].x,
						cx.gs.units[unit].y,
						cx.gs.units[unit].owner,
					);
					if can(cx, command)
						&& civ3_game::map::Civ3World::city_site_blocked(cx.gs, x, y, owner, true)
							== 0
						&& (is_multiplayer(cx.gs) || {
							let territory =
								i32::from(cx.gs.tiles[map::tile_at(cx.gs, x, y)].territory());
							Unit::act_of_aggression(&mut cx.rules(), unit, territory, true)
						}) {
						if mine_screen(cx) {
							civ3_game::audio_policy::update_build_music(&mut cx.rules());
						}
						Console::found_city(cx, id);
					}
					// Every attempt at founding a city counts toward tutorial
					// achievements.
					if mine_screen(cx) && !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
						cx.gs.tutorial.given[5] += 1;
					}
					1
				}
				0x20000004 => {
					if can(cx, command) && job(cx, ROAD) {
						begin(cx, ROAD);
						if mine_screen(cx) {
							civ3_game::audio_policy::update_build_music(&mut cx.rules());
						}
					}
					1
				}
				0x20000008 => {
					if can(cx, command) && job(cx, RAILROAD) {
						begin(cx, RAILROAD);
					}
					1
				}
				0x20000010 => {
					if can(cx, command) {
						if job(cx, FORTRESS) {
							Unit::set_orders(&mut cx.rules(), unit, FORTRESS.orders());
						}
					} else if can(cx, 0x20010000) && job(cx, BARRICADE) {
						Unit::set_orders(&mut cx.rules(), unit, BARRICADE.orders());
					}
					1
				}
				0x20000020 => {
					if can(cx, command) && job(cx, MINE) {
						begin(cx, MINE);
					}
					1
				}
				0x20000040 => {
					Console::irrigate(cx, id, unit);
					1
				}
				0x20000080 => {
					if can(cx, command) && job(cx, CLEAR_FOREST) {
						begin(cx, CLEAR_FOREST);
					}
					1
				}
				0x20000100 => {
					if can(cx, command) && job(cx, CLEAR_WETLANDS) {
						begin(cx, CLEAR_WETLANDS);
					}
					1
				}
				0x20000200 => {
					if can(cx, command) && job(cx, PLANT_FOREST) {
						Unit::set_orders(&mut cx.rules(), unit, PLANT_FOREST.orders());
					}
					1
				}
				0x20000400 => {
					if can(cx, command) && job(cx, CLEAR_POLLUTION) {
						Unit::set_orders(&mut cx.rules(), unit, CLEAR_POLLUTION.orders());
					}
					1
				}
				0x20000800 => {
					Console::automate(cx, unit);
					1
				}
				UnitPrototype::JOIN_CITY_ACTION => {
					Console::join_city(cx, unit);
					1
				}
				0x20002000 => {
					Console::build_airfield(cx, unit);
					1
				}
				0x20004000 => {
					Console::build_radar_tower(cx, unit);
					1
				}
				0x20008000 => {
					Console::build_outpost(cx, unit);
					1
				}
				0x20010000 => {
					Console::build_barricade(cx, unit);
					1
				}
				_ => 0,
			},
			UnitPrototype::AIR_MISSIONS => match command {
				UnitPrototype::BOMBING_MISSION => {
					Console::bombing(cx, id, unit);
					1
				}
				UnitPrototype::RECON_MISSION => {
					Console::recon(cx, id, unit);
					1
				}
				UnitPrototype::AIR_SUPERIORITY_MISSION => {
					Console::intercept(cx, unit);
					1
				}
				UnitPrototype::REBASE_MISSION => {
					Console::rebase(cx, id, unit);
					1
				}
				UnitPrototype::PRECISION_STRIKE_MISSION => {
					Console::precision_strike(cx, id, unit);
					1
				}
				_ => 0,
			},
			UnitPrototype::ACTIONS_MIX => {
				let order: fn(&mut UiCx<'_>, WindowId, UnitRef) = match command {
					UnitPrototype::SENTRY_ENEMY_ONLY_ACTION => Console::sentry_enemy_only,
					0x40000002 => Console::auto_bombard,
					0x40000004 => {
						// Build colony at target tile (mode 0x13).
						if can(cx, command) {
							Console::road_or_colony_to(cx, id, Some(unit), Unit::COLONY);
						}
						return 1;
					}
					0x40000008 => Console::road_to_tile,
					0x40000010 => Console::railroad_to_tile,
					0x40000020 => Console::auto_build_trade_network,
					0x40000040 => Console::auto_irrigate_city,
					0x40000080 => Console::auto_clear_forest,
					0x40000100 => Console::auto_clear_jungle,
					0x40000200 => Console::auto_clear_pollution,
					0x40000400 => Console::automate_this_city_only,
					0x40000800 => Console::automate_no_altering,
					0x40001000 => Console::auto_air_bombard,
					0x40002000 => Console::auto_precision_strike,
					0x40004000 => Console::automate_no_altering_this_city_only,
					0x40008000 => Console::go_to_city,
					0x40010000 => Console::rename_unit,
					_ => return 0,
				};
				order(cx, id, unit);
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
		let form = crate::popup::popup::popup_form(cx);
		// Each of the screen player's units of the type that can upgrade, as
		// the walk of the list reaches it: an upgrade spends the treasury
		// and makes and ends units, which the walk's later tests see.
		let each = |cx: &mut UiCx<'_>, f: &mut dyn FnMut(&mut UiCx<'_>, UnitRef)| {
			let mut unit_id = 0;
			while unit_id <= cx.gs.unit_list.last {
				let screen_player = cx.ui.windows.part::<Console>(id).screen_player;
				if let Some(unit) = find_unit(cx.gs, unit_id)
					&& cx.gs.units[unit].owner == screen_player
					&& cx.gs.units[unit].r#type == r#type
					&& Unit::can_perform_action(
						&mut cx.rules(),
						unit,
						UnitPrototype::UPGRADE_ACTION,
					) {
					f(cx, unit);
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
				RulesPopup::NONBLOCKING
			} else {
				0
			};
			let script = cx.ui.script_path.view().to_vec();
			BasePopup::form_set_text(cx, form, &script, key, NONE as i32, None, flags, None);
			BasePopup::exec(cx, form, 0, None);
		};
		let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
		if count == 0 {
			text_param_string(cx.es, 0, &name, -1, -1);
			tell(cx, literals::STR_NO_UNITS_TO_UPGRADE_ALL);
			return;
		}
		let screen_player = cx.ui.windows.part::<Console>(id).screen_player;
		let owner = &cx.gs.players[screen_player as usize];
		if cost as i32 > owner.gold_rest + owner.gold_key {
			text_param_int(cx.es, 0, cost as i32);
			tell(cx, literals::STR_NO_GOLD_TO_UPGRADE_ALL);
			return;
		}
		frame_popup(cx, |cx, popup| {
			text_param_string(cx.es, 0, &name, -1, -1);
			text_param_int(cx.es, 0, count);
			text_param_int(cx.es, 1, cost as i32);
			let script = cx.ui.script_path.view().to_vec();
			dispatch::start_popup(
				cx,
				popup,
				&script,
				literals::STR_UPGRADE_ALL,
				-1,
				None,
				0,
				None,
			);
			if BasePopup::exec(cx, popup, 0, None) == 0 {
				each(cx, &mut |cx, u| {
					let selected = cx
						.ui
						.windows
						.part::<Console>(id)
						.current_unit_holder
						.current_unit;
					if Some(u) == selected && !is_multiplayer(cx.gs) {
						let upgraded = Unit::upgrade(&mut cx.rules(), u, false);
						Console::set_active_unit(cx, id, upgraded, 0);
					} else {
						Unit::upgrade(&mut cx.rules(), u, false);
					}
				});
			}
		});
	}
}
