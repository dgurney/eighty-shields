//! The commands that ask first or show what they did: the fortification
//! (its animation, or in a network game the queue's), the screen player's
//! confirmations of a disband, a sacrifice and an upgrade (whether to go
//! on), and the selected unit's founding of a city with the name the player
//! gives it, which must be no other city's.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_core::timer::milliseconds;
use civ3_engine::animation::Animation;
use civ3_engine::files::string_trim;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::city::City;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::ConsoleRender;
use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main_screen::Console;
use crate::popup::BasePopup;
use crate::popup::popup::popup_form;
use crate::source_literals::STR_BAD_CITY_NAME;
use crate::state::UiCx;

mod source_literals {
	pub const STR_DISBAND: &[u8] = b"DISBAND";
	pub const STR_DISBAND_NONCOM: &[u8] = b"DISBAND_NONCOM";
	pub const STR_SACRIFICE: &[u8] = b"SACRIFICE";
	pub const STR_UPGRADE: &[u8] = b"UPGRADE";
}

const NONE: u32 = 0xffff_ffff;

/// A unit's name, or its type's where it has none.
pub(crate) fn name_of(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name.data()[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// The popup's text from the game's script, through its vtable's slot.
pub(crate) fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8]) {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, NONE as i32, None, 0, None);
}

impl Console {
	/// The fortification: off the screen the fortify animation (7) queued
	/// facing 3 where the unit holds its art; on it played, or in a network
	/// game queued for the other players; then the unit fortified.
	pub fn fortify(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		const FACING: i32 = 3;
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let shown = cx
			.ui
			.windows
			.part::<Console>(id)
			.tile_on_screen(cx.gs, x, y, 0, 0);
		let animation = &mut cx.gs.units[unit].animation;
		if !shown {
			if animation.holds_art != 0 {
				animation.status.required_direction = FACING;
				animation.status.set_required_animation(Animation::FORTIFY);
			}
		} else if animation.holds_art != 0 {
			animation.status.required_direction = FACING;
			if !is_multiplayer(cx.gs) {
				cx.gs.units[unit].animating_action = 1;
				ConsoleRender::wait_draw_unit(cx, unit, Animation::FORTIFY, 0);
				cx.gs.units[unit].animating_action = 0;
			} else {
				// Other players see it via the multiplayer animation queue.
				let unit_id = cx.gs.units[unit].id;
				civ3_game::unit::animation_queue::queue_animation(
					cx.gs,
					unit_id,
					Animation::FORTIFY,
					-1,
					milliseconds(),
					!0,
					!0,
					!0,
					0,
				);
			}
		}
		Unit::set_orders(&mut cx.rules(), unit, Unit::FORTIFIED);
	}

	/// The screen player's confirmation of a disband, on a popup on the
	/// stack: combat, bombard, and ability-0x10 units ask DISBAND, others
	/// DISBAND_NONCOM; whether its first choice was taken (0 for another
	/// player's unit).
	pub fn confirm_disband(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) -> u8 {
		if cx.gs.units[unit].owner != cx.ui.windows.part::<Console>(id).screen_player {
			return 0;
		}
		frame_popup(cx, |cx, popup| {
			let name = name_of(cx.gs, unit);
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			let bombard = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_strength > 0;
			let combat = Unit::attack_strength(cx.gs, unit) > 0
				|| Unit::defence_strength(cx.gs, unit) > 0
				|| bombard
				|| Unit::has_ability(cx.gs, unit, 0x10);
			let key = if combat {
				source_literals::STR_DISBAND
			} else {
				source_literals::STR_DISBAND_NONCOM
			};
			set_text(cx, popup, key);
			u8::from(BasePopup::exec(cx, popup, 0, None) == 0)
		})
	}

	/// The screen player's confirmation of a sacrifice, with its sounds:
	/// whether its first choice was taken (false for another player's
	/// unit).
	pub fn confirm_sacrifice(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) -> bool {
		if cx.gs.units[unit].owner != cx.ui.windows.part::<Console>(id).screen_player {
			return false;
		}
		frame_popup(cx, |cx, popup| {
			play_civ_sound(&mut cx.rules(), 0x31);
			let name = name_of(cx.gs, unit);
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			let culture = Unit::sacrifice_value(cx.gs, unit);
			text_param_int(cx.es, 1, culture);
			set_text(cx, popup, source_literals::STR_SACRIFICE);
			let chosen = BasePopup::exec(cx, popup, 0, None) == 0;
			play_civ_sound(&mut cx.rules(), if chosen { 0x33 } else { 0x32 });
			chosen
		})
	}

	/// The screen player's confirmation of an upgrade, its type, the type
	/// it becomes and the cost: 0 where its second choice was taken.
	pub fn confirm_upgrade(cx: &mut UiCx<'_>, unit: UnitRef) -> u8 {
		frame_popup(cx, |cx, popup| {
			let name = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type)
				.name
				.view()
				.to_vec();
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			let to = Unit::upgrade_type(cx.gs, unit);
			let to_name = scenario::unit_type(cx.gs, to).name.view().to_vec();
			text_param_string(cx.es, 1, &to_name, NONE as i32, NONE as i32);
			let cost = Unit::upgrade_cost(cx.gs, unit);
			text_param_int(cx.es, 0, cost);
			set_text(cx, popup, source_literals::STR_UPGRADE);
			u8::from(BasePopup::exec(cx, popup, 0, None) != 1)
		})
	}

	/// The selected unit's founding of a city with the name the player
	/// gives it (the screen player's next city's name offered; in a network
	/// game that name taken as it is), which must be neither empty nor any
	/// other city's: BADCITYNAME shown and the name asked again. The
	/// founding noticed on the map with its date, the city opened, and the
	/// map drawn anew where the screen player has explored its tile.
	pub fn found_city(cx: &mut UiCx<'_>, id: WindowId) {
		let mut offered = FixedString::<0x104>::new();
		let mut name = FixedString::<0x100>::new();
		let u = cx
			.ui
			.windows
			.part::<Console>(id)
			.current_unit_holder
			.current_unit
			.expect("a selected unit to found a city");
		let screen_player = cx.ui.windows.part::<Console>(id).screen_player;
		if cx.gs.units[u].owner == screen_player {
			let cancelled = frame_popup(cx, |cx, popup| {
				loop {
					let form = popup_form(cx);
					Leader::name_next_city(
						&mut cx.rules(),
						screen_player,
						offered.data_mut(),
						None,
					);
					if is_multiplayer(cx.gs) {
						// Multiplayer automatically uses the suggested city name.
						cx.es.entered_text[0].assign(offered.view());
					} else {
						let script = cx.ui.script_path.view().to_vec();
						BasePopup::set_text_key(
							cx,
							form,
							&script,
							literals::STR_NEWCITY,
							0x17,
							Some(offered.view()),
							0x44,
						);
						if BasePopup::exec(cx, form, 0, None) != 0 {
							return true;
						}
					}
					name.assign(cx.es.entered_text[0].view());
					string_trim(name.data_mut());
					// Reject empty or duplicate city names.
					let ok = !name.is_empty()
						&& !(0..=cx.gs.city_list.last).any(|k| {
							cx.gs
								.city_list
								.object(k)
								.is_some_and(|city| cx.gs.cities[city].name.view() == name.view())
						});
					if ok {
						return false;
					}
					set_text(cx, popup, STR_BAD_CITY_NAME);
					BasePopup::exec(cx, popup, 0, None);
				}
			});
			if cancelled {
				return;
			}
		}
		let Some(city) = Unit::found_city(&mut cx.rules(), u, name.view(), -1) else {
			return;
		};
		cx.es.temp_str.data_mut()[0] = 0;
		civ3_game::dates::append_current_date(&mut cx.rules());
		let city_name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 0, &city_name, NONE as i32, NONE as i32);
		let date = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 1, &date, NONE as i32, NONE as i32);
		let main = cx.ui.console.id;
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		Console::set_message(cx, main, x, y, literals::STR_SETTLEMENT_FOUNDED, 1);
		City::zoom_to(&mut cx.rules(), city, 0);
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		if !cx
			.ui
			.windows
			.part::<Console>(main)
			.tile_on_screen(cx.gs, x, y, 0, 0)
		{
			return;
		}
		let tile = map::tile_at(cx.gs, x, y);
		let seer =
			cx.gs.players[cx.ui.windows.part::<Console>(main).screen_player as usize].id as u32;
		if cx.gs.tiles[tile].explored & (1u32 << (seer & 31)) != 0 {
			cx.ui.windows.part_mut::<Console>(main).render.map_redraw = 1;
		}
	}
}
