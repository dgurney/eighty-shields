//! What the main screen's menu of a tile carries out: the units of a
//! transport's tile or of a tile woken, the tile's idle units fortified, a
//! city abandoned, and the city box's icons' actions.

use civ3_core::timer::milliseconds;
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityRef};
use civ3_game::interface::Network;
use civ3_game::map::map::first_unit_at;
use civ3_game::net::mp_object::MpObject;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit, map, units};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_espionage::EspionageState;
use crate::civilopedia::Civilopedia;
use crate::main::main_screen::{frame_popup, label_at};
use crate::main::main_screen_start::tile_seen;
use crate::main_screen::MainScreen;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::source_literals::{str_gcon_embassies, str_gcon_espionage};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_whichicon = b"WHICHICON");
}

const no_orders: i32 = 0;
const fortified: i32 = 1;
/// A unit's message of its move, the network game's code of the menu's
/// actions, and its fortification's animation.
const moved_code: i32 = 0x42d;
const fortify_animation: i32 = 7;
/// A city box's icons (City::hud_icons' kinds): the spy's, the capital's
/// and the embassy's; the mouse's buttons of an action on one.
const spy_icon: i32 = 0;
const capital_icon: i32 = 1;
const embassy_icon: i32 = 2;
const left_button: i32 = 0;
const right_button: i32 = 2;
/// The labels of the icons' choices: the espionage's and the embassy's, of
/// the screen's player's own city and of another's (Text\labels.txt).
const espionage_own: u32 = 0x2ec;
const embassy_own: u32 = 0x2f0;
const espionage_other: u32 = 0x2f4;
const embassy_other: u32 = 0x2f8;

/// Whether a network battle holds the unit: its opponent is still a unit,
/// or a battle goes on at its tile.
fn in_battle(cx: &mut UiCx<'_>, u: UnitRef) -> bool {
	if find_unit(cx.gs, cx.gs.units[u].opponent).is_some() {
		return true;
	}
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	cx.ui.check_current_combat(cx.gs, cx.es, x, y)
}

/// The units of a tile walked from its first, the walk's cursor at `next`,
/// until `each` says to stop.
fn walk(
	cx: &mut UiCx<'_>,
	next: &mut i32,
	first: i32,
	mut each: impl FnMut(&mut UiCx<'_>, UnitRef) -> bool,
) {
	let mut id = first;
	while id != -1 {
		if let Some(u) = find_unit(cx.gs, id)
			&& !each(cx, u)
		{
			return;
		}
		id = units::Stack { next: &mut *next }.after(cx.gs);
	}
}

/// The first unit of the tile (x, y), the cursor at `next`, or -1 off the
/// map.
fn first_unit(cx: &UiCx<'_>, next: &mut i32, x: i32, y: i32) -> i32 {
	if !cx.gs.scenario.map.in_bounds(x, y) {
		return -1;
	}
	let tile = map::tile_at(cx.gs, x, y);
	units::Stack { next }.first(cx.gs, tile)
}

fn screen_player(cx: &UiCx<'_>, id: WindowId) -> i32 {
	cx.ui.windows.part::<MainScreen>(id).screen_player
}

impl MainScreen {
	/// The units loaded on the tile of the unit of id `transport` woken
	/// (0x004ea400): any loaded unit there, not only the transport's, but
	/// those in armies; the walk's cursor in the argument's slot, as the
	/// original has it.
	pub fn wake_transported(cx: &mut UiCx<'_>, id: WindowId, transport: i32) {
		let mut next = transport;
		let Some(t) = find_unit(cx.gs, transport) else {
			return;
		};
		let (x, y) = (cx.gs.units[t].x, cx.gs.units[t].y);
		let first = first_unit_at(cx.gs, x, y, &mut next);
		walk(cx, &mut next, first, |cx, u| {
			let loaded = |cx: &UiCx<'_>| {
				let unit = &cx.gs.units[u];
				if unit.state == 0 || unit.container == -1 {
					return false;
				}
				find_unit(cx.gs, unit.container)
					.is_some_and(|holder| !Unit::has_ability(cx.gs, holder, 0x12))
			};
			if is_multiplayer(cx.gs) {
				if loaded(cx) {
					Unit::activate(&mut cx.rules(), u);
				}
			} else if cx.gs.units[u].owner == screen_player(cx, id) && loaded(cx) {
				Unit::select(&mut cx.rules(), u);
			}
			true
		});
	}

	/// The tile's units with orders outside transports and armies woken,
	/// of the unit of id `of` (0x004ea590); in a network game each sent,
	/// and the walk stops at a unit a battle holds.
	pub fn wake_all(cx: &mut UiCx<'_>, id: WindowId, of: i32) {
		let mut next = of;
		let Some(unit) = find_unit(cx.gs, of) else {
			return;
		};
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let first = first_unit(cx, &mut next, x, y);
		walk(cx, &mut next, first, |cx, u| {
			if is_multiplayer(cx.gs) {
				if cx.gs.units[u].state == 0 || cx.gs.units[u].container != -1 {
					return true;
				}
				if in_battle(cx, u) {
					return false;
				}
				Unit::activate(&mut cx.rules(), u);
				let mark = cx.gs.units[u].id + moved_code;
				cx.ui.send_unit_moved(cx.gs, cx.es, u, mark);
			} else if cx.gs.units[u].owner == screen_player(cx, id)
				&& cx.gs.units[u].state != 0
				&& cx.gs.units[u].container == -1
			{
				Unit::select(&mut cx.rules(), u);
			}
			true
		});
	}

	/// The tile's idle units fortified, of the unit of id `of`
	/// (0x004ea710); in a network game each one's animation and move sent,
	/// the selected one selected again, and the walk stops at a unit a
	/// battle holds.
	pub fn fortify_all(cx: &mut UiCx<'_>, id: WindowId, of: i32) {
		let mut next = of;
		let Some(unit) = find_unit(cx.gs, of) else {
			return;
		};
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let first = first_unit(cx, &mut next, x, y);
		walk(cx, &mut next, first, |cx, u| {
			if is_multiplayer(cx.gs) {
				if cx.gs.units[u].state != no_orders {
					return true;
				}
				if in_battle(cx, u) {
					return false;
				}
				// The animation's time, taken with -1 already pushed as its
				// last argument, as the original has it.
				let now = milliseconds();
				MpObject::queue_animation(
					cx.gs,
					Some(u),
					fortify_animation,
					-1,
					0,
					-1,
					-1,
					-1,
					0,
					now,
					-1,
				);
				Unit::set_state(&mut cx.rules(), u, fortified);
				let mark = cx.gs.units[u].id + moved_code;
				cx.ui.send_unit_moved(cx.gs, cx.es, u, mark);
				let main = cx.ui.main_screen.id;
				if cx
					.ui
					.windows
					.part::<MainScreen>(main)
					.current_unit_holder
					.current_unit
					== Some(u)
				{
					MainScreen::select_unit(cx, main, None, 0);
				}
			} else if cx.gs.units[u].owner == screen_player(cx, id)
				&& cx.gs.units[u].state == no_orders
			{
				Unit::set_state(&mut cx.rules(), u, fortified);
			}
			true
		});
	}

	/// The city of id `city_id` abandoned by player `by` (0x004ea8e0): the
	/// player of the most of its citizens' race (the last of a tie) counts
	/// the abandonment against the abandoning player; the city razed, and
	/// the map drawn anew where the screen's player sees the tile.
	pub fn abandon_city(cx: &mut UiCx<'_>, id: WindowId, city_id: i32, by: i32) {
		let Some(city) = find_city(cx.gs, city_id) else {
			return;
		};
		let (mut most, mut people) = (0, 0);
		for k in 1..32 {
			let p = &cx.gs.players[k as usize];
			if cx.gs.game.player_bits & (1u32 << (p.id as u32 & 31)) == 0 {
				continue;
			}
			let n = City::count_citizens_of_race(cx.gs, city, p.race);
			if n >= most {
				most = n;
				people = k;
			}
		}
		if people != by {
			cx.gs.players[people as usize].relations[by as usize]
				[Player::abandoned_cities as usize] += 1;
		}
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let owner = i32::from(cx.gs.cities[city].owner);
		City::raze(&mut cx.rules(), city, owner, false);
		if cx
			.ui
			.windows
			.part::<MainScreen>(id)
			.tile_on_screen(cx.gs, x, y, 0, 0)
			== 0
		{
			return;
		}
		let seen = tile_seen(cx.gs, x, y);
		let race = cx.gs.players[screen_player(cx, id) as usize].id as u32;
		if seen & (1u32 << (race & 31)) != 0 {
			cx.ui.windows.part_mut::<MainScreen>(id).animator.map_redraw = 1;
		}
	}

	/// An action on the city box's icon `icon` by the mouse's `button`
	/// (0x004eaab0): the right button opens the icon's Civilopedia page;
	/// the left the espionage screen, but on the capital's icon.
	pub fn box_action(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, icon: i32, button: i32) {
		let pedia = cx.ui.civilopedia.id;
		if button == right_button {
			if icon == embassy_icon {
				Civilopedia::open_entry(cx, pedia, str_gcon_embassies.get(), 1);
			} else if icon == spy_icon {
				Civilopedia::open_entry(cx, pedia, str_gcon_espionage.get(), 1);
			}
		} else if button == left_button && icon != -1 && icon != capital_icon {
			let espionage = cx.ui.espionage_screen.id;
			EspionageState::open_on(cx, espionage, 0xffff_ffffu32 as i32);
		}
	}
}

/// The city's menu of its espionage icons (0x004c18f0): the box's icons
/// but the capital's; one acted on at once; of more, the one the screen's
/// player chooses in a popup, on the stack where the original has it.
pub fn city_espionage_menu(cx: &mut UiCx<'_>, city: CityRef) {
	let (mut n, mut icon) = (0, -1);
	for k in 0..3 {
		let kind = cx.gs.cities[city].hud_icons[3 * k];
		if kind > -1 && kind != capital_icon {
			n += 1;
			icon = kind;
		}
	}
	if n == 0 {
		return;
	}
	if n > 1 {
		icon = frame_popup(cx, |cx, popup| {
			let script = cx.ui.script_path.view().to_vec();
			// The game popup's own slot, called explicitly rather than
			// virtually.
			GamePopup::set_script_text(
				cx,
				popup,
				&script,
				source_literals::str_whichicon.get(),
				-1,
				None,
				0,
				None,
			);
			let main = cx.ui.main_screen.id;
			let own = i32::from(cx.gs.cities[city].owner) == screen_player(cx, main);
			for k in 0..3 {
				let kind = cx.gs.cities[city].hud_icons[3 * k];
				if kind <= -1 || kind == capital_icon {
					continue;
				}
				cx.es.temp_str.data_mut()[0] = 0;
				if kind == spy_icon || kind == embassy_icon {
					let label = if kind == spy_icon {
						if own { espionage_own } else { espionage_other }
					} else if own {
						embassy_own
					} else {
						embassy_other
					};
					let text = label_at(cx, label);
					cx.es.temp_str.append(&text);
				}
				let text = cx.es.temp_str.view().to_vec();
				let choices = Popup::choices(cx, popup);
				PopupChoices::add_choice(cx, choices, Some(&text), kind);
			}
			Popup::show(cx, popup, 0, None)
		});
	}
	if icon != -1 {
		let main = cx.ui.main_screen.id;
		MainScreen::box_action(cx, main, city, icon, left_button);
	}
}
