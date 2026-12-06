//! The main screen's reports of a city or unit, the disorder's report and
//! its choices, another player's unit double-clicked, a unit's name, and
//! the popup of an improvement a city needs to grow.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::player::player_names::leader_title;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};

use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::main::main_screen::frame_popup;
use crate::main::main_screen_start::tile_seen;
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_enemy_unit_doubleclick = b"ENEMY_UNIT_DOUBLECLICK");
	civ3_base::string!(pub str_rename_unit = b"RENAME_UNIT");
	civ3_base::string!(pub str_unit_produced_leader = b"UNIT_PRODUCED_LEADER");
}

const none: u32 = 0xffff_ffff;
/// The preference that keeps the screen's player from hearing that a city
/// needs an improvement to grow, which its popup's fourth choice sets.
const no_growth_reports: u32 = 0x40_0000;
/// The multiplayer request of that popup (mp_deferred_popup's kind).
const mp_request_population_limit: u32 = 0x100;
/// The multiplayer request of a disorder's report.
const mp_request_disorder: u32 = 0x80;

/// The popup's text from the game's script, through its vtable's slot.
fn set_script_text(
	cx: &mut UiCx<'_>,
	popup: WindowId,
	key: &[u8],
	choice: i32,
	text: Option<&[u8]>,
	flags: u32,
) {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(cx, popup, &script, key, choice, text, flags, None);
}

impl MainScreen {
	/// The screen player's city in disorder, its report's popup, whose
	/// choices restore order or open the city (with `deferred` after the
	/// turn's update); in a network game asked of the host. The script's
	/// key: the report with entertainers to restore order or not, and of
	/// war weariness where the war's and the aggression's unhappy are at
	/// least half the city's unhappy citizens.
	pub fn disorder_report(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, deferred: u8) {
		let form = get_popup_form(cx);
		let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
		if cx.gs.cities[city].status & 1 == 0
			|| screen_player != i32::from(cx.gs.cities[city].owner)
		{
			return;
		}
		// A network game's report is the host's to ask for.
		if is_multiplayer(cx.gs) {
			let city_id = cx.gs.cities[city].id;
			let network = &mut cx.gs.mp_object;
			network.deferred_popup = mp_request_disorder;
			network.deferred_args[1] = city_id;
			network.deferred_args[0] = i32::from(deferred);
			network.deferred_args[2] = -1;
			network.deferred_args[3] = -1;
			return;
		}
		let government = cx.gs.players[screen_player as usize].government;
		let gender = Player::leader_gender(cx.gs, screen_player);
		let title = leader_title(&mut cx.rules(), government, gender).to_vec();
		text_param_string(cx.es, 0, &title, none as i32, none as i32);
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 1, &name, none as i32, none as i32);
		let entertainers = City::can_add_specialist(cx.gs, city, false);
		cx.es.temp_str.data_mut()[0] = 0;
		cx.es.temp_str.append(if entertainers {
			b"DISORDER_REPORT_ENTERTAINERS"
		} else {
			b"DISORDER_REPORT"
		});
		let c = &cx.gs.cities[city];
		let war = i32::from(c.unhappiness[City::unhappy_aggression as usize])
			+ i32::from(c.unhappiness[City::unhappy_war_weariness as usize]);
		if war > 0 {
			let unhappy = City::citizens_in_mood(cx.gs, city, 2) / 2;
			if war >= unhappy {
				cx.es.temp_str.append(b"_WAR");
			}
		}
		let key = cx.es.temp_str.view().to_vec();
		set_script_text(cx, form, &key, none as i32, None, 0);
		match Popup::show(cx, form, 0, None) {
			1 => City::restore_order(cx.gs, city),
			2 => {
				if deferred != 0 {
					cx.gs.zoom_to_city = 1;
				} else {
					City::zoom_to(&mut cx.rules(), city, 0);
				}
			}
			_ => {}
		}
	}

	/// Another player's unit double-clicked on a tile the player sees: not
	/// the barbarians' (player 0), nor of ability 0x11 [guess: one that
	/// hides its owner] but to its own player; the popup that offers to
	/// talk to its player (but with `no_ask`) and the talk.
	pub fn other_unit(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, no_ask: u8) {
		let screen = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let owner = cx.gs.units[u].owner;
		if Unit::has_ability(cx.gs, u, 0x11) && screen != -1 && screen != 0 && screen != owner {
			return;
		}
		if owner == 0 {
			return;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let seen = tile_seen(cx.gs, x, y);
		if seen & (1u32 << (cx.gs.players[screen as usize].id as u32 & 31)) == 0 {
			return;
		}
		// The popup that offers to talk to its player, but with `no_ask`.
		if no_ask == 0 {
			let declined = frame_popup(cx, |cx, popup| {
				let adjective = Player::civ_adjective(cx.gs, owner);
				text_param_string(cx.es, 0, &adjective, -1, -1);
				let r#type = scenario::unit_type(cx.gs, cx.gs.units[u].r#type)
					.name
					.view()
					.to_vec();
				text_param_string(cx.es, 1, &r#type, none as i32, none as i32);
				set_script_text(
					cx,
					popup,
					source_literals::str_enemy_unit_doubleclick.get(),
					none as i32,
					None,
					0,
				);
				Popup::show(cx, popup, 0, None) as u32 == 1
			});
			if declined {
				return;
			}
		}
		let form = cx.ui.diplomacy_form.id;
		DiplomacyForm::do_diplomacy(cx, form, -1, 0, owner, 1, 0, 0, None, None);
	}

	/// The name of `u` the player gives, as a rename or a new great
	/// leader's (`leader`): the name offered, the unit's or its type's, in
	/// the frame where the original has it for the popup's edit field, 0x38
	/// characters, padded; in a network game the name sent.
	pub fn name_unit(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, leader: u8) {
		let mut offered = FixedString::<0x39>::new();
		frame_popup(cx, |cx, popup| {
			let unit = &cx.gs.units[u];
			let name: Vec<u8> = if unit.name.data()[0] != 0 {
				unit.name.data()[..0x38].to_vec()
			} else {
				scenario::unit_type(cx.gs, unit.r#type).name.view().to_vec()
			};
			offered.assign_n(&name, 0x38);
			offered.data_mut()[0x38] = 0;
			// A great leader's name (`leader`), or a rename of the unit.
			let mut key = source_literals::str_unit_produced_leader.get();
			if leader == 0 {
				text_param_string(cx.es, 0, offered.view(), none as i32, none as i32);
				key = source_literals::str_rename_unit.get();
			}
			set_script_text(cx, popup, key, 0x38, Some(offered.view()), 0x44);
			if Popup::show(cx, popup, 0, None) as u32 == 0 {
				if is_multiplayer(cx.gs) {
					let unit_id = cx.gs.units[u].id;
					let entered = cx.es.entered_text[0].view().to_vec();
					crate::net::senders::send_unit_name(cx, unit_id, &entered);
				} else {
					let entered = cx.es.entered_text[0].view().to_vec();
					cx.gs.units[u].name.assign(&entered);
				}
			}
		});
	}

	/// The screen's player's popup that `city` needs `building` to grow
	/// (0x004dd530): POPULATION_LIMIT, with the leader's title, the city's
	/// and the building's names and what it builds, where it can build it
	/// and has it neither queued nor as its order: build it now, queue it
	/// first, or (the fourth choice) no more such reports, which the
	/// preferences keep. A network game's request instead.
	pub fn needs_improvement(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, building: i32) {
		if is_multiplayer(cx.gs) {
			let city_id = cx.gs.cities[city].id;
			let mp = &mut cx.gs.mp_object;
			mp.deferred_popup = mp_request_population_limit;
			mp.deferred_args[0] = building;
			mp.deferred_args[1] = city_id;
			mp.deferred_args[2] = -1;
			mp.deferred_args[3] = -1;
			return;
		}
		let popup = get_popup_form(cx);
		if !City::can_build_improvement(cx.gs, city, building, 1) {
			return;
		}
		let (order, order_type) = {
			let c = &cx.gs.cities[city];
			(c.order.id, c.order.r#type)
		};
		if cx.gs.cities[city].queue_has(City::improvement, building) {
			return;
		}
		if order_type == City::improvement && order == building {
			return;
		}
		let screen = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let government = cx.gs.players[screen as usize].government;
		let gender = Player::leader_gender(cx.gs, screen);
		let title = leader_title(&mut cx.rules(), government, gender).to_vec();
		text_param_string(cx.es, 0, &title, none as i32, none as i32);
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 1, &name, none as i32, none as i32);
		let building_name = scenario::building(cx.gs, building).name.view().to_vec();
		text_param_string(cx.es, 2, &building_name, none as i32, none as i32);
		if order_type == City::improvement {
			let built = scenario::building(cx.gs, order).name.view().to_vec();
			text_param_string(cx.es, 3, &built, none as i32, none as i32);
		} else if order_type == City::unit {
			let built = scenario::unit_type(cx.gs, order).name.view().to_vec();
			text_param_string(cx.es, 3, &built, none as i32, none as i32);
		}
		set_script_text(cx, popup, literals::str_population_limit.get(), -1, None, 0);
		match Popup::show(cx, popup, 0, None) as u32 {
			0 => City::set_production(&mut cx.rules(), city, City::improvement, building, 1),
			1 => {
				cx.gs.cities[city].queue_add(City::improvement, building, 0, true);
			}
			3 => {
				cx.gs.game.preferences |= no_growth_reports;
				civ3_game::prefs::write_setup(&mut cx.rules());
			}
			_ => {}
		}
	}
}
