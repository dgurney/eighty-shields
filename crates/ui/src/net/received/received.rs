//! The held messages' switch (`net::received`): a held message handed to
//! its kind's handler once its step has come, or handled here where the
//! original's switch (0x0046f8b0, its jump table at 0x0047055c) does it
//! inline.
//!
//! A message is read from its bytes into its kind's layout
//! (`Message::from_bytes`), zeros past a short message's bytes. A player
//! that another machine's message names past the 32 players is none: its
//! case does nothing.

use std::path::Path;

use civ3_game::battle_manager::BattleManager;
use civ3_game::city::City;
use civ3_game::net::civ3_peer::Civ3Peer;
use civ3_game::net::message::MessageKind;
use civ3_game::object_lifetimes::save_load;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit};
use civ3_game::unit::{Unit, UnitRef};

use crate::controls::window::window_redraw;
use crate::engine::form::Window;
use crate::governor::Governor;
use crate::main_screen::Console;
use crate::net::messages::{self, Message};
use crate::net::mp_setup;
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

/// A player of the 32 that a message names, or none.
pub(crate) fn player_index(player: i32) -> Option<i32> {
	(0..32).contains(&player).then_some(player)
}

/// The city screen redrawn where it is shown.
pub(crate) fn refresh_city_form(cx: &mut UiCx<'_>) {
	let form = cx.ui.city_management.id;
	if Window::shown(cx, form) != 0 {
		window_redraw(cx, form);
	}
}

/// The unit moved to (x, y), where it is elsewhere.
pub(crate) fn move_to(cx: &mut UiCx<'_>, u: UnitRef, x: i32, y: i32) {
	if cx.gs.units[u].x != x || cx.gs.units[u].y != y {
		Unit::r#move(&mut cx.rules(), u, x, y);
	}
}

fn refresh_main_screen(cx: &mut UiCx<'_>) {
	let screen = cx.ui.console.id;
	window_redraw(cx, screen);
}

fn safe_basename(name: &[u8]) -> bool {
	if name.is_empty()
		|| matches!(name.last(), Some(b' ' | b'.'))
		|| name.iter().any(|&b| b < 32 || br#"\/:*?"<>|"#.contains(&b))
	{
		return false;
	}
	// Windows device names also work with an extension or spaces before it.
	let stem = name
		.split(|&b| b == b'.')
		.next()
		.unwrap()
		.trim_ascii_end()
		.to_ascii_uppercase();
	!matches!(
		stem.as_slice(),
		b"CON" | b"PRN" | b"AUX" | b"NUL" | b"CONIN$" | b"CONOUT$"
	) && !(stem.len() == 4
		&& matches!(&stem[..3], b"COM" | b"LPT")
		&& matches!(stem[3], b'0'..=b'9' | 0xb9 | 0xb2 | 0xb3))
}

fn contained_save(folder: &Path, file: &Path) -> bool {
	if file.parent() != Some(folder) || !folder.is_dir() {
		return false;
	}
	match file.symlink_metadata() {
		Ok(meta) => {
			#[cfg(unix)]
			if std::os::unix::fs::MetadataExt::nlink(&meta) != 1 {
				return false;
			}
			meta.is_file()
		}
		Err(e) => e.kind() == std::io::ErrorKind::NotFound,
	}
}

fn save_path(name: &[u8], extension: &[u8]) -> Option<Vec<u8>> {
	if !safe_basename(name) {
		return None;
	}
	// Resolve exactly what save_game will open, including its default
	// extension, without truncation in its 260-byte path buffer.
	let mut path = civ3_io::vfs::GAME_FOLDER.to_vec();
	path.extend_from_slice(STR_SAVES_FOLDER);
	let folder = civ3_io::vfs::resolve_write(&path, false)?;
	path.extend_from_slice(name);
	if !name.contains(&b'.') {
		path.push(b'.');
		path.extend_from_slice(extension);
	}
	if path.len() >= 0x104 {
		return None;
	}
	let file = civ3_io::vfs::resolve_write(&path, false)?;
	contained_save(&folder, &file).then_some(path)
}

#[test]
fn received_save_names() {
	for name in [
		b"".as_slice(),
		b".",
		b"..",
		br"..\other",
		b"../other",
		br"C:\file",
		br"\\server\share",
		b"/file",
		b"x:stream",
		b"CON.sav",
		b"lpt1 .sav",
		b"name.",
		b"name ",
		b"nul\0.sav",
	] {
		assert!(!safe_basename(name), "{name:?}");
	}
	assert!(safe_basename(b"Player.. 4000 BC.SAV"));
	assert!(safe_basename(b"R\xe9publique"));
}

#[cfg(unix)]
#[test]
fn received_saves_cannot_follow_links() {
	use std::fs;
	let root = std::env::temp_dir().join(format!("civ3-save-{}", std::process::id()));
	fs::create_dir(&root).unwrap();
	let saves = root.join("Saves");
	fs::create_dir(&saves).unwrap();
	let file = saves.join("game.sav");
	let outside = root.join("outside");
	assert!(contained_save(&saves, &file));
	assert!(!contained_save(&saves, &outside));
	fs::write(&outside, b"original").unwrap();
	std::os::unix::fs::symlink(&outside, &file).unwrap();
	assert!(!contained_save(&saves, &file));
	fs::remove_file(&file).unwrap();
	fs::hard_link(&outside, &file).unwrap();
	assert!(!contained_save(&saves, &file));
	fs::remove_dir_all(root).unwrap();
}

/// The end of a meeting (0x22, end_audience): the diplomacy screen left
/// where it is open, and the marks of a deal's acceptance set.
fn end_audience(cx: &mut UiCx<'_>) {
	let form = cx.ui.diplomacy_window.id;
	if cx
		.ui
		.windows
		.part::<crate::diplomacy_form::DiplomacyWindow>(form)
		.is_open
		!= 0
	{
		crate::dispatch::leave(cx, form, 0);
	}
	let mp = &mut cx.gs.mp_peer;
	mp.in_audience = 0;
	mp.we_have_not_accepted = 1;
	mp.they_have_not_accepted = 1;
}

fn read<M: Message>(m: &[u8]) -> M {
	M::from_bytes(m)
}

/// (0x0046f8b0, mp_execute_command) The held message handed to its kind's
/// handler.
pub fn execute_command(cx: &mut UiCx<'_>, m: &[u8]) {
	let screen = cx.ui.console.id;
	let kind: u32 = save_load(m, 0x04);
	let Some(kind) = message_kind(kind) else {
		return;
	};
	match kind {
		MessageKind::BuildCity => received_combat::receive_build_city(cx, &read(m)),
		MessageKind::FactionUpkeep => received_step::receive_faction_upkeep(cx),
		MessageKind::MoveUnit => received_combat::receive_move_unit(cx, &read(m)),
		MessageKind::UnitUpkeep => {
			let message: messages::UnitUpkeepMessage = read(m);
			let Some(u) = find_unit(cx.gs, message.unit) else {
				return;
			};
			if Unit::enemy(cx.gs, u).is_some() {
				return;
			}
			Unit::upkeep(&mut cx.rules(), u);
			Unit::ai_take_turn(&mut cx.rules(), u);
			if cx.gs.units[u].damage > 0
				&& cx.ui.net.mp_setup.game_type == mp_setup::TURNLESS
				&& cx.gs.units[u].stack_move == 0
			{
				crate::net::senders::send_unit_upkeep(cx, u, 0);
			}
		}
		MessageKind::CityProduction => received_city_orders::receive_city_production(cx, &read(m)),
		MessageKind::UnitAction => received_units::receive_unit_action(cx, &read(m)),
		MessageKind::AiAction => received_units::receive_ai_action(cx, &read(m)),
		MessageKind::TechQueueChange => received_deals::receive_tech_queue_change(cx, &read(m)),
		MessageKind::CityMinimapClicked => {
			let w: layouts::CityMinimapClickedMessage = read(m);
			let Some(city) = find_city(cx.gs, w.city) else {
				return;
			};
			crate::city::city_citizens::city_tile_in_radius_clicked(cx, city, w.tile);
			if i32::from(cx.gs.cities[city].owner) != cx.ui.screen_player() {
				return;
			}
			refresh_city_form(cx);
		}
		MessageKind::UnitActivate => received_units::receive_unit_activate(cx, &read(m)),
		MessageKind::GoTo => received_units::receive_go_to(cx, &read(m)),
		MessageKind::TaxChange => received_cities::receive_tax_change(cx, &read(m)),
		MessageKind::CityQueueChange => {
			received_city_orders::receive_city_queue_change(cx, &read(m))
		}
		MessageKind::CityRename => {
			let n: messages::CityRenameMessage = read(m);
			let Some(city) = find_city(cx.gs, n.city) else {
				return;
			};
			// lstrcpynA's: at most 0x17 bytes, a byte at a time, and a NUL.
			cx.gs.cities[city]
				.name
				.assign_capped(n.name.data(), CITY_NAME_COPIED);
			refresh_main_screen(cx);
		}
		MessageKind::ChangeOrder => received_units::receive_change_order(cx, &read(m)),
		MessageKind::HurryProduction => {
			let h: messages::HurryProductionMessage = read(m);
			let Some(city) = find_city(cx.gs, h.city) else {
				return;
			};
			City::do_hurry_production(&mut cx.rules(), city, h.reason);
			refresh_city_form(cx);
		}
		MessageKind::CitizenClick => received_cities::receive_citizen_click(cx, &read(m)),
		MessageKind::DiploExit => end_audience(cx),
		MessageKind::AcceptTrade => received_deals::receive_accept_trade(cx, &read(m)),
		MessageKind::TradeUpdate => received_deals::receive_trade_update(cx, &read(m)),
		MessageKind::NewDeal => received_deals::receive_new_deal(cx, &read(m)),
		MessageKind::EspionageMission => received_deals::receive_espionage_mission(cx, &read(m)),
		MessageKind::ConstructTo => received_units::receive_construct_to(cx, &read(m)),
		MessageKind::Bombard => received_units::receive_bombard(cx, &read(m)),
		MessageKind::SaveGame => {
			let s: messages::SaveGameMessage = read(m);
			let Some(path) = save_path(s.name.view(), cx.gs.save_extension.get()) else {
				return;
			};
			civ3_game::save::save::save_game(&mut cx.rules(), &path, true, Some(&s.guid));
		}
		MessageKind::Revolution => {
			let s: messages::RevolutionMessage = read(m);
			if let Some(player) = player_index(s.player) {
				Leader::revolution(&mut cx.rules(), player);
			}
		}
		MessageKind::NewGovernment => {
			let g: messages::NewGovernmentMessage = read(m);
			if let Some(player) = player_index(g.player) {
				Leader::set_government_type(&mut cx.rules(), player, g.government);
			}
		}
		MessageKind::FixDisorder => {
			let r: layouts::FixDisorderMessage = read(m);
			if let Some(city) = find_city(cx.gs, r.city) {
				City::restore_order(cx.gs, city);
			}
		}
		MessageKind::RightClickCitizen => {
			received_city_orders::receive_right_click_citizen(cx, &read(m))
		}
		MessageKind::CityUpkeep => {
			let c: messages::CityUpkeepMessage = read(m);
			let Some(city) = find_city(cx.gs, c.city) else {
				return;
			};
			City::base_upkeep(&mut cx.rules(), city);
			refresh_main_screen(cx);
			let id = cx.gs.cities[city].id;
			crate::net::senders::send_city_upkeep(cx, id);
		}
		MessageKind::UpgradeAll => {
			let u: messages::UpgradeAllMessage = read(m);
			if let Some(player) = player_index(u.player) {
				crate::net::poll::player_upgrade_all(cx, player, u.unit_type);
			}
		}
		MessageKind::MobilizationLevel => {
			let v: messages::MobilizationLevelMessage = read(m);
			if let Some(player) = player_index(v.player) {
				cx.gs.players[player as usize].mobilized = v.mobilized;
				Leader::all_city_yield(cx.gs, player);
			}
		}
		MessageKind::StackMovement => received_units::receive_stack_movement(cx, &read(m)),
		MessageKind::StackRemove => {
			let l: messages::StackRemoveMessage = read(m);
			let Some(u) = find_unit(cx.gs, l.unit) else {
				return;
			};
			if cx.gs.units[u].stack_move == 0 {
				return;
			}
			move_to(cx, u, l.x, l.y);
			Unit::remove_from_stack(&mut cx.rules(), u);
		}
		MessageKind::ChangeGovernor => {
			let g: messages::ChangeGovernorMessage = read(m);
			// Its two arrays copied into the frame, as Governor::apply takes
			// them.
			let mut general = [0i32; 14];
			let mut production = [0i32; 30];
			production.copy_from_slice(&g.production);
			general.copy_from_slice(&g.general);
			let governor = cx.ui.governor.id;
			Governor::apply(cx, governor, g.city, g.player, &general, &production);
		}
		MessageKind::CursorAction => received_combat::receive_cursor_action(cx, &read(m)),
		MessageKind::SetMemory => {
			let r: messages::SetMemoryMessage = read(m);
			if let Some(from) = player_index(r.from) {
				cx.gs.players[from as usize].set_relation(r.to as u32, r.which as u32, r.value);
			}
		}
		MessageKind::CancelPeace => received_deals::receive_cancel_peace(cx, &read(m)),
		MessageKind::DeclareWar => {
			let w: messages::DeclareWarMessage = read(m);
			if let Some(player) = player_index(w.player) {
				Leader::declare_war(&mut cx.rules(), player, w.other, 0);
			}
		}
		MessageKind::ReturnUnits => {
			let b: layouts::ReturnUnitsMessage = read(m);
			if let (Some(player), Some(other)) = (player_index(b.player), player_index(b.other)) {
				Leader::return_units_home_from(&mut cx.rules(), player, other);
				cx.gs.players[other as usize].intruder_threat[player as usize] = 0;
			}
		}
		MessageKind::CreateUnit => {
			let u: messages::CreateUnitMessage = read(m);
			Console::set_debug_unit(cx, screen, u.player, u.r#type, u.experience);
			Console::create_unit(cx, screen, u.x, u.y);
			*crate::animator::keep_cursor(cx) = 1;
		}
		MessageKind::Animation => {
			let a: messages::AnimationMessage = read(m);
			let Some(u) = find_unit(cx.gs, a.unit) else {
				return;
			};
			let now = civ3_core::timer::milliseconds();
			crate::net::mp_queries::add_animation(
				cx,
				Some(u),
				a.animation_kind,
				a.despawn_player,
				a.interceptor_won,
				a.action,
				a.x,
				a.y,
				a.auto_bombard,
				now,
				a.bomber,
			);
		}
		MessageKind::WhoseTurn => {
			let mode = cx.ui.net.mp_setup.game_type;
			let who = read::<messages::WhoseTurnMessage>(m).player;
			if mode == mp_setup::TURN_BASED {
				let step = cx.gs.mp_peer.turn_slice;
				cx.gs.mp_peer.turn_player = who;
				cx.gs.mp_peer.progress_from = step;
				let interval = crate::net::poll::turn_slices_between_faction_upkeep(cx);
				cx.gs.mp_peer.progress_to =
					(step as u32).wrapping_add((interval as u32).wrapping_mul(2)) as i32;
			} else if mode == mp_setup::SIMULTANEOUS_MOVES {
				// The player's byte of the turns done, which a player past
				// them does not have.
				if let Some(done) = cx.gs.mp_peer.turn_done.get_mut(who as u32 as usize) {
					*done = 1;
				}
			}
		}
		MessageKind::KillUnit => {
			let x: crate::net::battles::KillUnitMessage = read(m);
			let Some(u) = find_unit(cx.gs, x.unit) else {
				return;
			};
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if !cx.gs.scenario.map.in_bounds(ux, uy) {
				return;
			}
			let id = cx.gs.units[u].id;
			Civ3Peer::clean_unit_for_animation_queue(cx.gs, id);
			Unit::kill(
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
			Console::fortify_all(cx, screen, f.unit);
		}
		MessageKind::WakeAll => {
			let w: messages::WakeAllMessage = read(m);
			if let Some(u) = find_unit(cx.gs, w.unit) {
				move_to(cx, u, w.x, w.y);
			}
			Console::wake_all(cx, screen, w.unit);
		}
		MessageKind::RenameUnit => {
			let n: messages::RenameUnitMessage = read(m);
			let Some(u) = find_unit(cx.gs, n.unit) else {
				return;
			};
			// The sender's rename field takes 0x38 characters.
			cx.gs.units[u].name.assign(n.name.view());
			refresh_main_screen(cx);
		}
		MessageKind::SetRallyPoint => {
			let r: messages::SetRallyPointMessage = read(m);
			let Some(city) = find_city(cx.gs, r.city) else {
				return;
			};
			// The tile's words, sign-extended (0x004701df, 0x004701ea).
			cx.gs.cities[city].rally_x = i32::from(r.x as i16);
			cx.gs.cities[city].rally_y = i32::from(r.y as i16);
		}
		MessageKind::ScrapImprovement => {
			let s: layouts::ScrapImprovementMessage = read(m);
			if let Some(city) = find_city(cx.gs, s.city) {
				City::sell_improvement(&mut cx.rules(), city, s.building, u32::from(s.set_status));
			}
		}
		MessageKind::BombardDefend => received_combat::receive_bombard_defend(cx, &read(m)),
		MessageKind::NukeDetonate => received_units::receive_nuke_detonate(cx, &read(m)),
		MessageKind::CruiseCleanup => received_combat::receive_cruise_cleanup(cx, &read(m)),
		MessageKind::CruiseDetonate => {
			let b: messages::CruiseDetonateMessage = read(m);
			if let Some(u) = find_unit(cx.gs, b.unit) {
				BattleManager::cruise_attack(&mut cx.rules(), u, b.direction);
			}
		}
		MessageKind::Interception => received_combat::receive_interception(cx, &read(m)),
		MessageKind::AirAttack => received_combat::receive_air_attack(cx, &read(m)),
		MessageKind::BombingRun => received_units::receive_bombing_run(cx, &read(m)),
		MessageKind::Airdrop => received_combat::receive_airdrop(cx, &read(m)),
		MessageKind::AppendQueue => received_players::receive_append_queue(cx, &read(m)),
		MessageKind::DiploAdjustMood => received_cities::receive_diplo_adjust_mood(cx, &read(m)),
		MessageKind::DeleteQueueAll => received_city_orders::receive_delete_queue_all(cx, &read(m)),
		MessageKind::BuildLastUnit => received_players::receive_build_last_unit(cx, &read(m)),
		MessageKind::CallDiploVote => received_un::receive_call_diplo_vote(cx, &read(m)),
		MessageKind::CastDiploVote => received_un::receive_cast_diplo_vote(cx, &read(m)),
		MessageKind::WakeTransported => received_players::receive_wake_transported(cx, &read(m)),
		MessageKind::MoveAutomatedUnits => {
			received_players::receive_move_automated_units(cx, &read(m))
		}
		MessageKind::GovernorSettings => received_cities::receive_governor_settings(cx, &read(m)),
		MessageKind::TurnSlices => {
			cx.gs.mp_peer.turn_slices_between_faction_upkeep =
				read::<layouts::TurnSlicesMessage>(m).interval;
		}
		MessageKind::SetResearching => received_players::receive_set_researching(cx, &read(m)),
		MessageKind::MoveIgnoreBlitz => received_combat::receive_move_ignore_blitz(cx, &read(m)),
		MessageKind::TechAchieved => received_deals::receive_tech_achieved(cx, &read(m)),
		MessageKind::EndDeals => received_deals::receive_end_deals(cx),
		MessageKind::EliminatePlayer => received_players::receive_eliminate_player(cx, &read(m)),
		MessageKind::SetHistory => received_players::receive_set_history(cx, &read(m)),
		MessageKind::CompleteBombard => received_units::receive_complete_bombard(cx, &read(m)),
		MessageKind::PalaceUpgrade => received_players::receive_palace_upgrade(cx, &read(m)),
		MessageKind::Promote => received_combat::receive_promote(cx, &read(m)),
		MessageKind::SetFlags => received_players::receive_set_flags(cx, &read(m)),
		MessageKind::SpaceshipPopup => received_city_orders::receive_spaceship_popup(cx, &read(m)),
		MessageKind::AddUnitBattle => received_units::receive_add_unit_battle(cx, &read(m)),
		MessageKind::StopDeal => received_deals::receive_stop_deal(cx, &read(m)),
		MessageKind::EndOfGame => received_players::receive_end_of_game(cx),
		MessageKind::AcquireCity => received_city_orders::receive_acquire_city(cx, &read(m)),
		MessageKind::UpdateFlags => received_players::receive_update_flags(cx, &read(m)),
		// engine_noop_argument: nothing.
		MessageKind::Teleport => {}
		MessageKind::SetContinentRallyPoint => {
			received_players::receive_set_continent_rally_point(cx, &read(m))
		}
		MessageKind::LockedAlliancePeace => {
			received_deals::receive_locked_alliance_peace(cx, &read(m))
		}
		MessageKind::LoadTransport => received_units::receive_load_transport(cx, &read(m)),
		_ => {}
	}
}

#[cfg(test)]
mod save_tests;
