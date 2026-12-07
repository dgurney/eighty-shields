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

const STR_SAVES_FOLDER: &[u8] = b"\\Saves\\";

/// The bytes of a city name message's name that its handler copies, as
/// lstrcpynA takes them (its count, 0x0046fa9e).
const CITY_NAME_COPIED: usize = 0x18;

/// The save's path's room: the longest folder GetCurrentDirectoryA gives
/// (0x103 characters), "\Saves\" (7) and the message's whole name (0x100
/// bytes, which need not end in a NUL), and a NUL. A folder and a name of
/// over 0x103 characters together run the original's on over the governor's
/// production array above its 0x104 bytes, which this case leaves unused,
/// and past that over its caller's frame.
const SAVE_PATH_ROOM: usize = 0x103 + 7 + 0x100 + 1;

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
fn save_path(path: &mut FixedString<SAVE_PATH_ROOM>, name: &[u8]) {
	path.data_mut()[0] = 0;
	let folder = civ3_io::vfs::current_directory();
	if folder.len() < 0x104 {
		path.assign(&folder);
	}
	path.append(STR_SAVES_FOLDER);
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
	let mut path = FixedString::<SAVE_PATH_ROOM>::new();
	let screen = cx.ui.main_screen.id;
	let kind: u32 = save_load(m, 0x04);
	let Some(kind) = message_kind(kind) else {
		return;
	};
	match kind {
		MessageKind::BuildCity => received_combat::receive_found_city(cx, &read(m)),
		MessageKind::Step => received_step::receive_step(cx),
		MessageKind::Battle => received_combat::receive_battle(cx, &read(m)),
		MessageKind::UnitMoved => {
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
		MessageKind::Production => received_city_orders::receive_production(cx, &read(m)),
		MessageKind::UnitCommand => received_units::receive_unit_command(cx, &read(m)),
		MessageKind::Unit => received_units::receive_unit(cx, &read(m)),
		MessageKind::Goals => received_deals::receive_goals(cx, &read(m)),
		MessageKind::WorkTile => {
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
		MessageKind::UnitWake => received_units::receive_unit_wake(cx, &read(m)),
		MessageKind::GoTo => received_units::receive_go_to(cx, &read(m)),
		MessageKind::RateChange => received_cities::receive_rate_change(cx, &read(m)),
		MessageKind::QueueSet => received_city_orders::receive_queue_set(cx, &read(m)),
		MessageKind::CityName => {
			let n: messages::CityNameMessage = read(m);
			let Some(city) = find_city(cx.gs, n.city) else {
				return;
			};
			// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
			cx.gs.cities[city]
				.name
				.assign_capped(n.name.data(), CITY_NAME_COPIED);
			refresh_main_screen(cx);
		}
		MessageKind::UnitSetState => received_units::receive_unit_set_state(cx, &read(m)),
		MessageKind::Hurry => {
			let h: messages::HurryMessage = read(m);
			let Some(city) = find_city(cx.gs, h.city) else {
				return;
			};
			City::pay_hurry(&mut cx.rules(), city, h.reason);
			refresh_city_form(cx);
		}
		MessageKind::SpecialistType => received_cities::receive_specialist_type(cx, &read(m)),
		MessageKind::EndAudience => end_audience(cx),
		MessageKind::AcceptDeal => received_deals::receive_accept_deal(cx, &read(m)),
		MessageKind::Offer => received_deals::receive_offer(cx, &read(m)),
		MessageKind::Deal => received_deals::receive_deal(cx, &read(m)),
		MessageKind::Espionage => received_deals::receive_espionage(cx, &read(m)),
		MessageKind::UnitTarget => received_units::receive_unit_target(cx, &read(m)),
		MessageKind::UnitOrder => received_units::receive_unit_order(cx, &read(m)),
		MessageKind::SaveGame => {
			let s: messages::SaveGameMessage = read(m);
			save_path(&mut path, s.name.view());
			civ3_game::save::save::save_game(&mut cx.rules(), path.view(), true, Some(&s.guid));
		}
		MessageKind::StartRevolution => {
			let s: messages::StartRevolutionMessage = read(m);
			if let Some(player) = player_index(s.player) {
				Player::start_revolution(&mut cx.rules(), player);
			}
		}
		MessageKind::Government => {
			let g: messages::GovernmentMessage = read(m);
			if let Some(player) = player_index(g.player) {
				Player::set_government(&mut cx.rules(), player, g.government);
			}
		}
		MessageKind::CityRestoreOrder => {
			let r: layouts::CityRestoreOrderMessage = read(m);
			if let Some(city) = find_city(cx.gs, r.city) {
				City::restore_order(cx.gs, city);
			}
		}
		MessageKind::CityCitizens => received_city_orders::receive_city_citizens(cx, &read(m)),
		MessageKind::City => {
			let c: messages::CityMessage = read(m);
			let Some(city) = find_city(cx.gs, c.city) else {
				return;
			};
			City::do_upkeep(&mut cx.rules(), city);
			refresh_main_screen(cx);
			let id = cx.gs.cities[city].id;
			crate::net::senders::send_city(cx, id, 0);
		}
		MessageKind::UpgradeAll => {
			let u: messages::UpgradeAllMessage = read(m);
			if let Some(player) = player_index(u.player) {
				crate::net::poll::player_upgrade_all(cx, player, u.unit_type);
			}
		}
		MessageKind::Mobilization => {
			let v: messages::MobilizationMessage = read(m);
			if let Some(player) = player_index(v.player) {
				cx.gs.players[player as usize].mobilized = v.mobilized;
				Player::recompute_gains(cx.gs, player);
			}
		}
		MessageKind::Join => received_units::receive_join(cx, &read(m)),
		MessageKind::LeaveGroup => {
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
		MessageKind::Governor => {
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
		MessageKind::AirAction => received_combat::receive_air_action(cx, &read(m)),
		MessageKind::Relation => {
			let r: messages::RelationMessage = read(m);
			if let Some(from) = player_index(r.from) {
				cx.gs.players[from as usize].set_relation(r.to as u32, r.which as u32, r.value);
			}
		}
		MessageKind::EndDeals => received_deals::receive_end_deals(cx, &read(m)),
		MessageKind::War => {
			let w: messages::WarMessage = read(m);
			if let Some(player) = player_index(w.player) {
				Player::declare_war(&mut cx.rules(), player, w.other, 0);
			}
		}
		MessageKind::BounceTrespassers => {
			let b: layouts::BounceTrespassersMessage = read(m);
			if let (Some(player), Some(other)) = (player_index(b.player), player_index(b.other)) {
				Player::bounce_trespassers(&mut cx.rules(), player, other);
				cx.gs.players[other as usize].unknown_db0[player as usize] = 0;
			}
		}
		MessageKind::CreateUnit => {
			let u: messages::CreateUnitMessage = read(m);
			MainScreen::set_debug_unit(cx, screen, u.player, u.r#type, u.experience);
			MainScreen::create_unit(cx, screen, u.x, u.y);
			*crate::animator::keep_cursor(cx) = 1;
		}
		MessageKind::UnitAction => {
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
		MessageKind::StepDelay => {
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
		MessageKind::Despawn => {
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
		MessageKind::AbandonCity => received_players::receive_abandon_city(cx, &read(m)),
		MessageKind::FortifyAll => {
			let f: messages::FortifyAllMessage = read(m);
			if let Some(u) = find_unit(cx.gs, f.unit) {
				move_to(cx, u, f.x, f.y);
			}
			MainScreen::fortify_all(cx, screen, f.unit);
		}
		MessageKind::WakeAll => {
			let w: messages::WakeAllMessage = read(m);
			if let Some(u) = find_unit(cx.gs, w.unit) {
				move_to(cx, u, w.x, w.y);
			}
			MainScreen::wake_all(cx, screen, w.unit);
		}
		MessageKind::UnitName => {
			let n: messages::UnitNameMessage = read(m);
			let Some(u) = find_unit(cx.gs, n.unit) else {
				return;
			};
			// The sender's rename field takes 0x38 characters.
			cx.gs.units[u].name.assign(n.name.view());
			refresh_main_screen(cx);
		}
		MessageKind::CityRally => {
			let r: messages::CityRallyMessage = read(m);
			let Some(city) = find_city(cx.gs, r.city) else {
				return;
			};
			// The tile's words, sign-extended (0x004701df, 0x004701ea).
			cx.gs.cities[city].rally_x = i32::from(r.x as i16);
			cx.gs.cities[city].rally_y = i32::from(r.y as i16);
		}
		MessageKind::SellImprovement => {
			let s: layouts::SellImprovementMessage = read(m);
			if let Some(city) = find_city(cx.gs, s.city) {
				City::sell_improvement(&mut cx.rules(), city, s.building, u32::from(s.set_status));
			}
		}
		MessageKind::DefensiveBombard => received_combat::receive_defensive_bombard(cx, &read(m)),
		MessageKind::Nuke => received_units::receive_nuke(cx, &read(m)),
		MessageKind::MissileTile => received_combat::receive_missile_tile(cx, &read(m)),
		MessageKind::MissileBombard => {
			let b: messages::MissileBombardMessage = read(m);
			if let Some(u) = find_unit(cx.gs, b.unit) {
				Fighter::missile_bombard(&mut cx.rules(), u, b.direction);
			}
		}
		MessageKind::Interception => received_combat::receive_interception(cx, &read(m)),
		MessageKind::Intercepted => received_combat::receive_intercepted(cx, &read(m)),
		MessageKind::AirBombard => received_units::receive_air_bombard(cx, &read(m)),
		MessageKind::Airdrop => received_combat::receive_airdrop(cx, &read(m)),
		MessageKind::QueueAdd => received_players::receive_queue_add(cx, &read(m)),
		MessageKind::Expression => received_cities::receive_expression(cx, &read(m)),
		MessageKind::ClearQueue => received_city_orders::receive_clear_queue(cx, &read(m)),
		MessageKind::Preferences => received_players::receive_preferences(cx, &read(m)),
		MessageKind::UnElection => received_un::receive_un_election(cx, &read(m)),
		MessageKind::UnVote => received_un::receive_un_vote(cx, &read(m)),
		MessageKind::WakeTransported => received_players::receive_wake_transported(cx, &read(m)),
		MessageKind::RunGame => received_players::receive_run_game(cx, &read(m)),
		MessageKind::CityOwner => received_cities::receive_city_owner(cx, &read(m)),
		MessageKind::Interval => {
			cx.gs.mp_object.interval = read::<layouts::IntervalMessage>(m).interval;
		}
		MessageKind::Research => received_players::receive_research(cx, &read(m)),
		MessageKind::Capture => received_combat::receive_capture(cx, &read(m)),
		MessageKind::UnlockTechnology => received_deals::receive_unlock_technology(cx, &read(m)),
		MessageKind::ClearDeal => received_deals::receive_clear_deal(cx),
		MessageKind::CheckElimination => received_players::receive_check_elimination(cx, &read(m)),
		MessageKind::Diplomacy => received_players::receive_diplomacy(cx, &read(m)),
		MessageKind::Pillage => received_units::receive_pillage(cx, &read(m)),
		MessageKind::Palace => received_players::receive_palace(cx, &read(m)),
		MessageKind::UnitExperience => received_combat::receive_unit_experience(cx, &read(m)),
		MessageKind::UnitStatus => received_players::receive_unit_status(cx, &read(m)),
		MessageKind::SpaceshipChoice => {
			received_city_orders::receive_spaceship_choice(cx, &read(m))
		}
		MessageKind::Attack => received_units::receive_attack(cx, &read(m)),
		MessageKind::EndDealItem => received_deals::receive_end_deal_item(cx, &read(m)),
		MessageKind::RequestEnd => received_players::receive_request_end(cx),
		MessageKind::CaptureCity => received_city_orders::receive_capture_city(cx, &read(m)),
		MessageKind::Contacts => received_players::receive_contacts(cx, &read(m)),
		// engine_noop_argument: nothing.
		MessageKind::Teleport => {}
		MessageKind::LandmassRally => received_players::receive_landmass_rally(cx, &read(m)),
		MessageKind::AlliancePeace => received_deals::receive_alliance_peace(cx, &read(m)),
		MessageKind::Rebase => received_units::receive_rebase(cx, &read(m)),
		_ => {}
	}
}

#[cfg(test)]
mod save_tests;
