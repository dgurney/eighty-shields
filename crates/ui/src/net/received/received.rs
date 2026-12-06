//! The held messages' switch (`net::received`): a held message handed to
//! its kind's handler once its step has come, or handled here where the
//! original's switch (0x0046f8b0, its jump table at 0x0047055c) does it
//! inline.
//!
//! A message is read from its bytes into its kind's layout
//! (`Message::from_bytes`), zeros past a short message's bytes. A player
//! that another machine's message names past the 32 players is none: its
//! case does nothing.

use civ3_base::FixedString;
use civ3_base::string;
use civ3_game::city::City;
use civ3_game::fighter::Fighter;
use civ3_game::net::message::MessageKind;
use civ3_game::net::mp_object::MpObject;
use civ3_game::object_lifetimes::save_load;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit};
use civ3_game::unit::{Unit, UnitRef};

use crate::controls::window::window_refresh;
use crate::engine::form::Window;
use crate::governor::Governor;
use crate::main_screen::MainScreen;
use crate::net::messages::{self, Message};
use crate::net::poll::message_kind;
use crate::net::received::{
	self as layouts, received_cities, received_city_orders, received_combat,
};
use crate::net::received::{
	received_deals, received_players, received_step, received_un, received_units,
};
use crate::state::UiCx;

string!(str_saves_folder = b"\\Saves\\");

/// The bytes of a city name message's name that its handler copies, as
/// lstrcpynA takes them (its count, 0x0046fa9e).
const city_name_copied: usize = 0x18;

/// The save's path's room: the longest folder GetCurrentDirectoryA gives
/// (0x103 characters), "\Saves\" (7) and the message's whole name (0x100
/// bytes, which need not end in a NUL), and a NUL. A folder and a name of
/// over 0x103 characters together run the original's on over the governor's
/// production array above its 0x104 bytes, which this case leaves unused,
/// and past that over its caller's frame.
const save_path_room: usize = 0x103 + 7 + 0x100 + 1;

/// A player of the 32 that a message names, or none.
pub(crate) fn player_index(player: i32) -> Option<i32> {
	(0..32).contains(&player).then_some(player)
}

/// The city screen redrawn where it is shown.
pub(crate) fn refresh_city_form(cx: &mut UiCx<'_>) {
	let form = cx.ui.city_form.id;
	if Window::shown(cx, form) != 0 {
		window_refresh(cx, form);
	}
}

/// The unit moved to (x, y), where it is elsewhere.
pub(crate) fn move_to(cx: &mut UiCx<'_>, u: UnitRef, x: i32, y: i32) {
	if cx.gs.units[u].x != x || cx.gs.units[u].y != y {
		Unit::r#move(&mut cx.rules(), u, x, y);
	}
}

fn refresh_main_screen(cx: &mut UiCx<'_>) {
	let screen = cx.ui.main_screen.id;
	window_refresh(cx, screen);
}

/// The save's path (0x29): the current folder, "\Saves\" and the
/// message's name, as GetCurrentDirectoryA (0x104 bytes at most, else
/// nothing), the original's inlined strcat of the string at 0x00684c64
/// and its strcat of the name give it.
fn save_path(path: &mut FixedString<save_path_room>, name: &[u8]) {
	path.data_mut()[0] = 0;
	let folder = civ3_io::vfs::current_directory();
	if folder.len() < 0x104 {
		path.assign(&folder);
	}
	path.append(str_saves_folder.get());
	path.append(name);
}

/// The end of a meeting (0x22, end_audience): the diplomacy screen left
/// where it is open, and the marks of a deal's acceptance set.
fn end_audience(cx: &mut UiCx<'_>) {
	let form = cx.ui.diplomacy_form.id;
	if cx
		.ui
		.windows
		.part::<crate::diplomacy_form::DiplomacyForm>(form)
		.is_open
		!= 0
	{
		crate::dispatch::leave(cx, form, 0);
	}
	let mp = &mut cx.gs.mp_object;
	mp.in_audience = 0;
	mp.we_have_not_accepted = 1;
	mp.they_have_not_accepted = 1;
}

fn read<M: Message>(m: &[u8]) -> M {
	M::from_bytes(m)
}

/// (0x0046f8b0, mp_handle_message) The held message handed to its kind's
/// handler.
pub fn handle_message(cx: &mut UiCx<'_>, m: &[u8]) {
	// The save's path, a local of the original's frame.
	let mut path = FixedString::<save_path_room>::new();
	let screen = cx.ui.main_screen.id;
	let kind: u32 = save_load(m, 0x04);
	let Some(kind) = message_kind(kind) else {
		return;
	};
	match kind {
		MessageKind::build_city => received_combat::receive_found_city(cx, &read(m)),
		MessageKind::step => received_step::receive_step(cx),
		MessageKind::battle => received_combat::receive_battle(cx, &read(m)),
		MessageKind::unit_moved => {
			let message: messages::UnitMovedMessage = read(m);
			let Some(u) = find_unit(cx.gs, message.unit) else {
				return;
			};
			if Unit::get_opponent(cx.gs, u).is_some() {
				return;
			}
			Unit::start_turn(&mut cx.rules(), u);
			Unit::take_turn(&mut cx.rules(), u);
			if cx.gs.units[u].damage > 0
				&& cx.ui.net.mp_setup.game_type == 2
				&& cx.gs.units[u].group_move == 0
			{
				crate::net::senders::send_unit_moved(cx, u, 0);
			}
		}
		MessageKind::production => received_city_orders::receive_production(cx, &read(m)),
		MessageKind::unit_command => received_units::receive_unit_command(cx, &read(m)),
		MessageKind::unit => received_units::receive_unit(cx, &read(m)),
		MessageKind::goals => received_deals::receive_goals(cx, &read(m)),
		MessageKind::work_tile => {
			let w: layouts::WorkTileMessage = read(m);
			let Some(city) = find_city(cx.gs, w.city) else {
				return;
			};
			crate::city::city_citizens::city_toggle_tile(cx, city, w.tile);
			if i32::from(cx.gs.cities[city].owner) != cx.ui.screen_player() {
				return;
			}
			refresh_city_form(cx);
		}
		MessageKind::unit_wake => received_units::receive_unit_wake(cx, &read(m)),
		MessageKind::go_to => received_units::receive_go_to(cx, &read(m)),
		MessageKind::rate_change => received_cities::receive_rate_change(cx, &read(m)),
		MessageKind::queue_set => received_city_orders::receive_queue_set(cx, &read(m)),
		MessageKind::city_name => {
			let n: messages::CityNameMessage = read(m);
			let Some(city) = find_city(cx.gs, n.city) else {
				return;
			};
			// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
			cx.gs.cities[city]
				.name
				.assign_capped(n.name.data(), city_name_copied);
			refresh_main_screen(cx);
		}
		MessageKind::unit_set_state => received_units::receive_unit_set_state(cx, &read(m)),
		MessageKind::hurry => {
			let h: messages::HurryMessage = read(m);
			let Some(city) = find_city(cx.gs, h.city) else {
				return;
			};
			City::pay_hurry(&mut cx.rules(), city, h.reason);
			refresh_city_form(cx);
		}
		MessageKind::specialist_type => received_cities::receive_specialist_type(cx, &read(m)),
		MessageKind::end_audience => end_audience(cx),
		MessageKind::accept_deal => received_deals::receive_accept_deal(cx, &read(m)),
		MessageKind::offer => received_deals::receive_offer(cx, &read(m)),
		MessageKind::deal => received_deals::receive_deal(cx, &read(m)),
		MessageKind::espionage => received_deals::receive_espionage(cx, &read(m)),
		MessageKind::unit_target => received_units::receive_unit_target(cx, &read(m)),
		MessageKind::unit_order => received_units::receive_unit_order(cx, &read(m)),
		MessageKind::save_game => {
			let s: messages::SaveGameMessage = read(m);
			save_path(&mut path, s.name.view());
			civ3_game::save::save::save_game(&mut cx.rules(), path.view(), true, Some(&s.guid));
		}
		MessageKind::start_revolution => {
			let s: messages::StartRevolutionMessage = read(m);
			if let Some(player) = player_index(s.player) {
				Player::start_revolution(&mut cx.rules(), player);
			}
		}
		MessageKind::government => {
			let g: messages::GovernmentMessage = read(m);
			if let Some(player) = player_index(g.player) {
				Player::set_government(&mut cx.rules(), player, g.government);
			}
		}
		MessageKind::city_restore_order => {
			let r: layouts::CityRestoreOrderMessage = read(m);
			if let Some(city) = find_city(cx.gs, r.city) {
				City::restore_order(cx.gs, city);
			}
		}
		MessageKind::city_citizens => received_city_orders::receive_city_citizens(cx, &read(m)),
		MessageKind::city => {
			let c: messages::CityMessage = read(m);
			let Some(city) = find_city(cx.gs, c.city) else {
				return;
			};
			City::do_upkeep(&mut cx.rules(), city);
			refresh_main_screen(cx);
			let id = cx.gs.cities[city].id;
			crate::net::senders::send_city(cx, id, 0);
		}
		MessageKind::upgrade_all => {
			let u: messages::UpgradeAllMessage = read(m);
			if let Some(player) = player_index(u.player) {
				crate::net::poll::player_upgrade_all(cx, player, u.unit_type);
			}
		}
		MessageKind::mobilization => {
			let v: messages::MobilizationMessage = read(m);
			if let Some(player) = player_index(v.player) {
				cx.gs.players[player as usize].mobilized = v.mobilized;
				Player::recompute_gains(cx.gs, player);
			}
		}
		MessageKind::join => received_units::receive_join(cx, &read(m)),
		MessageKind::leave_group => {
			let l: messages::LeaveGroupMessage = read(m);
			let Some(u) = find_unit(cx.gs, l.unit) else {
				return;
			};
			if cx.gs.units[u].group_move == 0 {
				return;
			}
			move_to(cx, u, l.x, l.y);
			Unit::leave_group(&mut cx.rules(), u);
		}
		MessageKind::governor => {
			let g: messages::GovernorMessage = read(m);
			// Its two arrays copied into the frame, as Governor::apply takes
			// them.
			let mut general = [0i32; 14];
			let mut production = [0i32; 30];
			production.copy_from_slice(&g.production);
			general.copy_from_slice(&g.general);
			let governor = cx.ui.governor.id;
			Governor::apply(cx, governor, g.city, g.player, &general, &production);
		}
		MessageKind::air_action => received_combat::receive_air_action(cx, &read(m)),
		MessageKind::relation => {
			let r: messages::RelationMessage = read(m);
			if let Some(from) = player_index(r.from) {
				cx.gs.players[from as usize].set_relation(r.to as u32, r.which as u32, r.value);
			}
		}
		MessageKind::end_deals => received_deals::receive_end_deals(cx, &read(m)),
		MessageKind::war => {
			let w: messages::WarMessage = read(m);
			if let Some(player) = player_index(w.player) {
				Player::declare_war(&mut cx.rules(), player, w.other, 0);
			}
		}
		MessageKind::bounce_trespassers => {
			let b: layouts::BounceTrespassersMessage = read(m);
			if let (Some(player), Some(other)) = (player_index(b.player), player_index(b.other)) {
				Player::bounce_trespassers(&mut cx.rules(), player, other);
				cx.gs.players[other as usize].unknown_db0[player as usize] = 0;
			}
		}
		MessageKind::create_unit => {
			let u: messages::CreateUnitMessage = read(m);
			MainScreen::set_debug_unit(cx, screen, u.player, u.r#type, u.experience);
			MainScreen::create_unit(cx, screen, u.x, u.y);
			*crate::animator::keep_cursor(cx) = 1;
		}
		MessageKind::unit_action => {
			let a: messages::UnitActionMessage = read(m);
			let Some(u) = find_unit(cx.gs, a.unit) else {
				return;
			};
			let now = civ3_core::timer::milliseconds();
			crate::net::mp_queries::queue_animation(
				cx,
				Some(u),
				a.unknown_34,
				a.other,
				a.flag,
				a.action,
				a.x,
				a.y,
				a.flag_b,
				now,
				a.target,
			);
		}
		MessageKind::step_delay => {
			let r#type = cx.ui.net.mp_setup.game_type;
			let who = read::<messages::StepDelayMessage>(m).player;
			if r#type == 1 {
				let step = cx.gs.mp_object.step;
				cx.gs.mp_object.turn_player = who;
				cx.gs.mp_object.progress_from = step;
				let interval = crate::net::poll::step_interval(cx, 0);
				cx.gs.mp_object.progress_to =
					(step as u32).wrapping_add((interval as u32).wrapping_mul(2)) as i32;
			} else if r#type == 0 {
				// The player's byte of the turns done, which a player past
				// them does not have.
				if let Some(done) = cx.gs.mp_object.turn_done.get_mut(who as u32 as usize) {
					*done = 1;
				}
			}
		}
		MessageKind::despawn => {
			let x: crate::net::battles::DespawnMessage = read(m);
			let Some(u) = find_unit(cx.gs, x.unit) else {
				return;
			};
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if !cx.gs.scenario.map.in_bounds(ux, uy) {
				return;
			}
			let id = cx.gs.units[u].id;
			MpObject::forget_unit(cx.gs, id);
			Unit::despawn(
				&mut cx.rules(),
				u,
				x.player,
				x.count_loss != 0,
				x.lose_aircraft_passengers != 0,
				x.keep_landmass != 0,
				x.keep_landmass_too != 0,
				false,
				false,
			);
		}
		MessageKind::abandon_city => received_players::receive_abandon_city(cx, &read(m)),
		MessageKind::fortify_all => {
			let f: messages::FortifyAllMessage = read(m);
			if let Some(u) = find_unit(cx.gs, f.unit) {
				move_to(cx, u, f.x, f.y);
			}
			MainScreen::fortify_all(cx, screen, f.unit);
		}
		MessageKind::wake_all => {
			let w: messages::WakeAllMessage = read(m);
			if let Some(u) = find_unit(cx.gs, w.unit) {
				move_to(cx, u, w.x, w.y);
			}
			MainScreen::wake_all(cx, screen, w.unit);
		}
		MessageKind::unit_name => {
			let n: messages::UnitNameMessage = read(m);
			let Some(u) = find_unit(cx.gs, n.unit) else {
				return;
			};
			// The sender's rename field takes 0x38 characters.
			cx.gs.units[u].name.assign(n.name.view());
			refresh_main_screen(cx);
		}
		MessageKind::city_rally => {
			let r: messages::CityRallyMessage = read(m);
			let Some(city) = find_city(cx.gs, r.city) else {
				return;
			};
			// The tile's words, sign-extended (0x004701df, 0x004701ea).
			cx.gs.cities[city].rally_x = i32::from(r.x as i16);
			cx.gs.cities[city].rally_y = i32::from(r.y as i16);
		}
		MessageKind::sell_improvement => {
			let s: layouts::SellImprovementMessage = read(m);
			if let Some(city) = find_city(cx.gs, s.city) {
				City::sell_improvement(&mut cx.rules(), city, s.building, u32::from(s.set_status));
			}
		}
		MessageKind::defensive_bombard => received_combat::receive_defensive_bombard(cx, &read(m)),
		MessageKind::nuke => received_units::receive_nuke(cx, &read(m)),
		MessageKind::missile_tile => received_combat::receive_missile_tile(cx, &read(m)),
		MessageKind::missile_bombard => {
			let b: messages::MissileBombardMessage = read(m);
			if let Some(u) = find_unit(cx.gs, b.unit) {
				Fighter::missile_bombard(&mut cx.rules(), u, b.direction);
			}
		}
		MessageKind::interception => received_combat::receive_interception(cx, &read(m)),
		MessageKind::intercepted => received_combat::receive_intercepted(cx, &read(m)),
		MessageKind::air_bombard => received_units::receive_air_bombard(cx, &read(m)),
		MessageKind::airdrop => received_combat::receive_airdrop(cx, &read(m)),
		MessageKind::queue_add => received_players::receive_queue_add(cx, &read(m)),
		MessageKind::expression => received_cities::receive_expression(cx, &read(m)),
		MessageKind::clear_queue => received_city_orders::receive_clear_queue(cx, &read(m)),
		MessageKind::preferences => received_players::receive_preferences(cx, &read(m)),
		MessageKind::un_election => received_un::receive_un_election(cx, &read(m)),
		MessageKind::un_vote => received_un::receive_un_vote(cx, &read(m)),
		MessageKind::wake_transported => received_players::receive_wake_transported(cx, &read(m)),
		MessageKind::run_game => received_players::receive_run_game(cx, &read(m)),
		MessageKind::city_owner => received_cities::receive_city_owner(cx, &read(m)),
		MessageKind::interval => {
			cx.gs.mp_object.interval = read::<layouts::IntervalMessage>(m).interval;
		}
		MessageKind::research => received_players::receive_research(cx, &read(m)),
		MessageKind::capture => received_combat::receive_capture(cx, &read(m)),
		MessageKind::unlock_technology => received_deals::receive_unlock_technology(cx, &read(m)),
		MessageKind::clear_deal => received_deals::receive_clear_deal(cx),
		MessageKind::check_elimination => received_players::receive_check_elimination(cx, &read(m)),
		MessageKind::diplomacy => received_players::receive_diplomacy(cx, &read(m)),
		MessageKind::pillage => received_units::receive_pillage(cx, &read(m)),
		MessageKind::palace => received_players::receive_palace(cx, &read(m)),
		MessageKind::unit_experience => received_combat::receive_unit_experience(cx, &read(m)),
		MessageKind::unit_status => received_players::receive_unit_status(cx, &read(m)),
		MessageKind::spaceship_choice => {
			received_city_orders::receive_spaceship_choice(cx, &read(m))
		}
		MessageKind::attack => received_units::receive_attack(cx, &read(m)),
		MessageKind::end_deal_item => received_deals::receive_end_deal_item(cx, &read(m)),
		MessageKind::request_end => received_players::receive_request_end(cx),
		MessageKind::capture_city => received_city_orders::receive_capture_city(cx, &read(m)),
		MessageKind::contacts => received_players::receive_contacts(cx, &read(m)),
		// engine_noop_argument: nothing.
		MessageKind::teleport => {}
		MessageKind::landmass_rally => received_players::receive_landmass_rally(cx, &read(m)),
		MessageKind::alliance_peace => received_deals::receive_alliance_peace(cx, &read(m)),
		MessageKind::rebase => received_units::receive_rebase(cx, &read(m)),
		_ => {}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn players() {
		assert_eq!(player_index(-1), None);
		assert_eq!(player_index(0), Some(0));
		assert_eq!(player_index(31), Some(31));
		assert_eq!(player_index(32), None);
	}

	#[test]
	fn save_path_room_holds_the_longest() {
		let mut path = FixedString::<save_path_room>::new();
		path.assign(&[b'a'; 0x103]);
		path.append(str_saves_folder.get());
		path.append(&[b'b'; 0x100]);
		assert_eq!(path.view().len(), save_path_room - 1);
	}
}

#[cfg(test)]
mod save_tests;
