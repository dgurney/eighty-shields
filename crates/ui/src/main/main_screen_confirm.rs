//! The commands that ask first or show what they did: the fortification
//! (its animation, or in a network game the queue's), the screen player's
//! confirmations of a disband, a sacrifice and an upgrade (whether to go
//! on), and the selected unit's founding of a city with the name the player
//! gives it, which must be no other city's.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_core::timer::milliseconds;
use civ3_engine::files::string_trim;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::city::City;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{GameState, map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::Animator;
use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::source_literals::str_bad_city_name;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_disband = b"DISBAND");
	civ3_base::string!(pub str_disband_noncom = b"DISBAND_NONCOM");
	civ3_base::string!(pub str_sacrifice = b"SACRIFICE");
	civ3_base::string!(pub str_upgrade = b"UPGRADE");
}

const none: u32 = 0xffff_ffff;

/// A unit's name, or its type's where it has none.
pub(crate) fn name_of(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name.data()[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// The popup's text from the game's script, through its vtable's slot.
pub(crate) fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8]) {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(cx, popup, &script, key, none as i32, None, 0, None);
}

impl MainScreen {
	/// The fortification: off the screen the fortify animation (7) queued
	/// facing 3 where the unit holds its art; on it played, or in a network
	/// game queued for the other players; then the unit fortified.
	pub fn fortify(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		const fortify_kind: i32 = 7;
		const facing: i32 = 3;
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let shown = cx
			.ui
			.windows
			.part::<MainScreen>(id)
			.tile_on_screen(cx.gs, x, y, 0, 0)
			!= 0;
		let a = &mut cx.gs.units[u].animation;
		if !shown {
			if a.holds_art != 0 {
				a.direction = facing;
				a.queued_kind = fortify_kind;
			}
		} else if a.holds_art != 0 {
			a.direction = facing;
			if !is_multiplayer(cx.gs) {
				cx.gs.units[u].unknown_1dc = 1;
				Animator::play_unit(cx, u, fortify_kind, 0);
				cx.gs.units[u].unknown_1dc = 0;
			} else {
				// Other players see it via the multiplayer animation queue.
				let unit_id = cx.gs.units[u].id;
				civ3_game::unit::animation_queue::queue_animation(
					cx.gs,
					unit_id,
					fortify_kind,
					-1,
					milliseconds(),
					!0,
					!0,
					!0,
					0,
				);
			}
		}
		Unit::set_state(&mut cx.rules(), u, Unit::fortified);
	}

	/// The screen player's confirmation of a disband, on a popup on the
	/// stack: combat, bombard, and ability-0x10 units ask DISBAND, others
	/// DISBAND_NONCOM; whether its first choice was taken (0 for another
	/// player's unit).
	pub fn confirm_disband(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) -> u8 {
		if cx.gs.units[u].owner != cx.ui.windows.part::<MainScreen>(id).screen_player {
			return 0;
		}
		frame_popup(cx, |cx, popup| {
			let name = name_of(cx.gs, u);
			text_param_string(cx.es, 0, &name, none as i32, none as i32);
			let has = |gs: &GameState, ability: i32| Unit::has_ability(gs, u, ability);
			let bombard = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).bombard_strength > 0;
			let key = if Unit::attack_strength(cx.gs, u) > 0 || Unit::defence_strength(cx.gs, u) > 0
			{
				source_literals::str_disband.get()
			} else if bombard && !has(cx.gs, 3) {
				source_literals::str_disband.get()
			} else if has(cx.gs, 0x10) {
				source_literals::str_disband.get()
			} else if bombard && has(cx.gs, 3) {
				source_literals::str_disband.get()
			} else {
				source_literals::str_disband_noncom.get()
			};
			set_text(cx, popup, key);
			u8::from(Popup::show(cx, popup, 0, None) as u32 == 0)
		})
	}

	/// The screen player's confirmation of a sacrifice, with its sounds:
	/// whether its first choice was taken (0 for another player's unit).
	pub fn confirm_sacrifice(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) -> u8 {
		if cx.gs.units[u].owner != cx.ui.windows.part::<MainScreen>(id).screen_player {
			return 0;
		}
		frame_popup(cx, |cx, popup| {
			play_sound_effect(&mut cx.rules(), 0x31);
			let name = name_of(cx.gs, u);
			text_param_string(cx.es, 0, &name, none as i32, none as i32);
			let culture = Unit::sacrifice_culture(cx.gs, u);
			text_param_int(cx.es, 1, culture);
			set_text(cx, popup, source_literals::str_sacrifice.get());
			let chosen = Popup::show(cx, popup, 0, None) as u32 == 0;
			play_sound_effect(&mut cx.rules(), if chosen { 0x33 } else { 0x32 });
			u8::from(chosen)
		})
	}

	/// The screen player's confirmation of an upgrade, its type, the type
	/// it becomes and the cost: 0 where its second choice was taken.
	pub fn confirm_upgrade(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) -> u8 {
		frame_popup(cx, |cx, popup| {
			let name = scenario::unit_type(cx.gs, cx.gs.units[u].r#type)
				.name
				.view()
				.to_vec();
			text_param_string(cx.es, 0, &name, none as i32, none as i32);
			let to = Unit::upgrade_type(cx.gs, u);
			let to_name = scenario::unit_type(cx.gs, to).name.view().to_vec();
			text_param_string(cx.es, 1, &to_name, none as i32, none as i32);
			let cost = Unit::upgrade_cost(cx.gs, u);
			text_param_int(cx.es, 0, cost);
			set_text(cx, popup, source_literals::str_upgrade.get());
			u8::from(Popup::show(cx, popup, 0, None) as u32 != 1)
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
		name.data_mut()[0] = 0;
		let u = cx
			.ui
			.windows
			.part::<MainScreen>(id)
			.current_unit_holder
			.current_unit
			.expect("a selected unit to found a city");
		let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
		if cx.gs.units[u].owner == screen_player {
			let cancelled = frame_popup(cx, |cx, popup| {
				loop {
					let form = get_popup_form(cx);
					Player::name_next_city(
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
						Popup::set_text_key(
							cx,
							form,
							&script,
							literals::str_newcity.get(),
							0x17,
							Some(offered.view()),
							0x44,
						);
						if Popup::show(cx, form, 0, None) as u32 != 0 {
							return true;
						}
					}
					name.assign(cx.es.entered_text[0].view());
					string_trim(name.data_mut());
					// Reject empty or duplicate city names.
					let mut ok = name.data()[0] != 0;
					let mut k = 0;
					while ok && k <= cx.gs.city_list.last {
						if let Some(city) = cx.gs.city_list.object(k)
							&& cx.gs.cities[city].name.view() == name.view()
						{
							ok = false;
						}
						k += 1;
					}
					if ok {
						return false;
					}
					set_text(cx, popup, str_bad_city_name.get());
					Popup::show(cx, popup, 0, None);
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
		civ3_game::dates::date_append_text(&mut cx.rules());
		let city_name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 0, &city_name, none as i32, none as i32);
		let date = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 1, &date, none as i32, none as i32);
		let main = cx.ui.main_screen.id;
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		MainScreen::map_message(cx, main, x, y, literals::str_settlement_founded.get(), 1);
		City::zoom_to(&mut cx.rules(), city, 0);
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		if cx
			.ui
			.windows
			.part::<MainScreen>(main)
			.tile_on_screen(cx.gs, x, y, 0, 0)
			== 0
		{
			return;
		}
		let tile = map::tile_at(cx.gs, x, y);
		let seer =
			cx.gs.players[cx.ui.windows.part::<MainScreen>(main).screen_player as usize].id as u32;
		if cx.gs.tiles[tile].explored & (1u32 << (seer & 31)) != 0 {
			cx.ui
				.windows
				.part_mut::<MainScreen>(main)
				.animator
				.map_redraw = 1;
		}
	}
}
