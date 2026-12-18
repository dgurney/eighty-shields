//! The main screen's keys in a network game, which Console::handle_key_click
//! hands to the network object once it finds the game is one: most of a
//! unit's orders sent as commands to the other players rather than
//! issued, the turn's end sent to the host, and the network game's own
//! keys (the chat, the pause, the save and the run of the orders).

use civ3_base::literals::source as literals;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::net::message::{MessageKind, TO_HOST};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::animation_queue as mp;
use civ3_game::unit::{Unit, UnitRef};

use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::controls::window::{window_hide, window_redraw, window_show};
use crate::engine::form::Window;
use crate::game_popup::AdvisorMessagePopup;
use crate::main_screen::{Console, GameInterface};
use crate::net::messages::MoveAutomatedUnitsMessage;
use crate::net::mp_setup;
use crate::net::poll::{game_type, made, send_message_to_all, send_to};
use crate::net::session_messages::{DialogMessage, EndTurnMessage};
use crate::popup::{BasePopup, GamePopup};
use crate::screen_statics::Civ3PullDown;
use crate::state::UiCx;

const STR_MP_DIALOG: &[u8] = b"MP_DIALOG";

/// The keys' bits of Shift and Ctrl, which mp_key_down's callers or in.
const SHIFT_BIT: u32 = 0x10000;
const CTRL_BIT: u32 = 0x20000;
/// The debug bits that a network game clears at Esc, and the one that a
/// press of it clears first (Game::debug_bits).
const NETWORK_CLEARED: u32 = 0x0c;
const DEBUG_ESC: u32 = 1;
/// VK_SHIFT.
const SHIFT_KEY: u32 = 0x10;

fn shift_down(cx: &mut UiCx<'_>) -> bool {
	civ3_window::input::is_key_down(cx, SHIFT_KEY)
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	crate::net::mp_queries::current_unit(cx)
}

/// The tile of the unit, by map_tile's index.
fn tile_of(cx: &UiCx<'_>, unit_ref: UnitRef) -> civ3_game::map::TileRef {
	let map = &cx.gs.scenario.map;
	let unit = &cx.gs.units[unit_ref];
	let index = ((map.width >> 1) as u32)
		.wrapping_mul(unit.y as u32)
		.wrapping_add((unit.x as u32 & 0xffff) >> 1)
		& 0xffff;
	map.tile(cx.gs, index as i32)
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

/// The unit type's AI strategy `bit` of the selected unit.
fn strategy(cx: &UiCx<'_>, unit: UnitRef, bit: u32) -> bool {
	let r#type = cx.gs.units[unit].r#type;
	(scenario::unit_type(cx.gs, r#type).ai_strategies >> bit) & 1 != 0
}

fn unit_class(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
}

/// The selected unit's command sent to the others (mp_send_unit_action).
fn send_command(cx: &mut UiCx<'_>, command: u32) {
	if let Some(u) = current_unit(cx) {
		let id = cx.gs.units[u].id;
		crate::net::senders::send_unit_action(cx, id, command);
	}
}

/// The command issued at once on the main screen.
fn issue(cx: &mut UiCx<'_>, command: u32, unit: Option<UnitRef>) {
	let screen = cx.ui.console.id;
	Console::issue_command(cx, screen, command, unit);
}

/// The turn's end sent to the host, as mp_send_end_turn sends it, where
/// this machine's player may end it. In simultaneous moves games the player
/// can end the turn at any time. Enter also requires Shift or no selection.
fn end_turn(cx: &mut UiCx<'_>, enter: bool) {
	let mode = game_type(cx);
	let turn_begun = cx.gs.mp_peer.turn_begun != 0;
	if !turn_begun && mode != mp_setup::SIMULTANEOUS_MOVES {
		return;
	}
	if enter && !shift_down(cx) && current_unit(cx).is_some() {
		return;
	}
	if !((mode != mp_setup::TURNLESS && turn_begun) || mode == mp_setup::SIMULTANEOUS_MOVES) {
		return;
	}
	let mp = &cx.gs.mp_peer;
	if mp.waiting != 0 || mp.turn_slice - mp.end_turn_slice <= 2 {
		return;
	}
	cx.gs.mp_peer.turn_begun = 0;
	let mut message = made::<EndTurnMessage>(cx, MessageKind::EndTurn);
	message.player = screen_player(cx);
	send_to(cx, TO_HOST, &mut message);
	cx.gs.mp_peer.end_turn_slice = cx.gs.mp_peer.turn_slice;
	if game_type(cx) == mp_setup::TURN_BASED {
		let screen = cx.ui.console.id;
		Console::set_active_unit(cx, screen, None, 0);
	}
}

/// The Civilopedia's first entry of the kind 0xd shown.
fn civilopedia(cx: &mut UiCx<'_>) {
	let pedia = cx.ui.civilopedia.id;
	let entry = Civilopedia::entry_index(cx.ui, pedia, 0, 0xd);
	Civilopedia::view_entry(cx, pedia, entry, true);
}

/// The screen player's capital.
fn capital(cx: &UiCx<'_>) -> Option<civ3_game::city::CityRef> {
	let capital = cx.gs.players[screen_player(cx) as u32 as usize].capital;
	find_city(cx.gs, capital)
}

/// (0x0046a3e0, mp_key_down) A key of a network game: Esc the main
/// screen's cancel; past the game's first steps, the keys of the screens
/// and the turn, and the characters' orders, most of a unit's sent to the
/// others as its command; then a direction's battle.
pub fn key_down(cx: &mut UiCx<'_>, ch: i32, key: i32) {
	let vk = (key as u32 & !(SHIFT_BIT | CTRL_BIT)) as i32;
	if vk == 0x12 || vk == 0 {
		return;
	}
	let ctrl = key as u32 & CTRL_BIT != 0;
	let shift = key as u32 & SHIFT_BIT != 0;
	let mut character = if (i32::from(b'A')..=i32::from(b'Z')).contains(&vk) {
		vk
	} else {
		ch
	};
	if let Ok(b) = u8::try_from(character) {
		character = i32::from(if shift {
			b.to_ascii_uppercase()
		} else {
			b.to_ascii_lowercase()
		});
	}
	let menu = cx.ui.right_click_menu.id;
	if shift_down(cx) && cx.ui.windows.part::<Civ3PullDown>(menu).scroll.split != 0 {
		Civ3PullDown::flip_scroll(cx, menu);
	}
	let screen = cx.ui.console.id;
	let gui = cx.ui.game_interface();
	if vk == 0x1b {
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !NETWORK_CLEARED;
		}
		if cx.gs.game.debug_bits & DEBUG_ESC != DEBUG_ESC {
			window_redraw(cx, screen);
			window_redraw(cx, gui);
			Console::cancel(cx, screen);
			return;
		}
		cx.gs.game.debug_bits &= !DEBUG_ESC;
		window_redraw(cx, screen);
		return;
	}
	if cx.gs.mp_peer.turn_slices_since_reset < 2 {
		return;
	}
	let mut direction = 0;
	match vk {
		0x08 => {
			let control = cx.ui.windows.part::<GameInterface>(gui).units_control;
			GameInterface::toggle_units_control(cx, gui, control ^ 1);
		}
		0x0d => {
			let notice = cx.ui.advisor_message_popup.id;
			if Window::shown(cx, notice) != 0 {
				stop_notice_timer(cx, notice);
				window_hide(cx, notice);
				if let Some(companion) = cx.ui.windows.window(notice).companion {
					crate::dispatch::hide(cx, companion);
				}
				cx.ui.windows.part_mut::<AdvisorMessagePopup>(notice).flags |= 1;
			} else {
				let active = crate::popup::popup::popup_form(cx);
				if Window::shown(cx, active) != 0 {
					BasePopup::reset_popup(cx, active);
				} else {
					end_turn(cx, true);
				}
			}
		}
		0x13 => {
			let me = screen_player(cx);
			crate::net::senders::send_pause(cx, me);
		}
		0x21 | 0x69 => direction = 1,
		0x22 | 0x63 => direction = 3,
		0x23 | 0x61 => direction = 5,
		0x24 | 0x67 => direction = 7,
		0x25 | 0x64 => direction = 6,
		0x26 | 0x68 => direction = 8,
		0x27 | 0x66 => direction = 2,
		0x28 | 0x62 => direction = 4,
		0x2e => {
			if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
				GameInterface::hide_interface(cx, gui, 0);
			} else {
				let interface = cx.ui.windows.part::<GameInterface>(gui);
				let panels = [
					interface.civilopedia_button.id,
					interface.menu_button.id,
					interface.advisors_button.id,
				];
				for panel in panels {
					crate::dispatch::show(cx, panel, 0);
				}
				if cx.ui.windows.part::<GameInterface>(gui).open == 0 {
					cx.ui.windows.part_mut::<GameInterface>(gui).open = 1;
					crate::dispatch::redraw(cx, gui);
				} else {
					window_show(cx, gui, 0);
				}
			}
		}
		0x70..=0x75 => {
			let advisors = cx.ui.advisors.id;
			AdvisorWindow::open_advisor(cx, advisors, vk - 0x70);
		}
		0x76 => {
			let wonders = cx.ui.wonders_screen.id;
			crate::advisor_wonders::WonderWindow::show(cx, wonders);
		}
		0x77 => {
			let status = cx.ui.histograph_view.id;
			crate::victory_status::HistographView::show(cx, status);
		}
		0x78 => {
			let palace = cx.ui.palace_view.id;
			let me = screen_player(cx);
			crate::palace_view::PalaceView::show(cx, palace, me);
		}
		0x79 => {
			let spaceship = cx.ui.spaceship_screen.id;
			crate::advisor_spaceship::SpaceShipView::update(cx, spaceship, 0);
		}
		0x7a => {
			let demographics = cx.ui.demographics.id;
			crate::advisor_demographics::Demographics::show(cx, demographics);
		}
		_ => {}
	}
	characters(cx, character, ctrl, screen, gui);
	if direction > 0 {
		let u = current_unit(cx);
		crate::net::senders::send_move_unit(cx, u, direction);
	}
}

/// The notice popup's timer stopped.
fn stop_notice_timer(cx: &mut UiCx<'_>, notice: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		ui.windows
			.part_mut::<AdvisorMessagePopup>(notice)
			.timer
			.stop(graphics, calls);
	});
}

/// The characters' orders of mp_key_down's second switch.
fn characters(cx: &mut UiCx<'_>, character: i32, ctrl: bool, screen: WindowId, gui: WindowId) {
	let cur = current_unit(cx);
	match character as u8 {
		b' ' => {
			if Console::end_mode(cx, screen) != 0 {
				Console::set_mode(cx, screen, 0, -1);
				cx.ui.animator_mut().map_redraw = 1;
			}
			if current_unit(cx).is_some() {
				send_command(cx, 1);
			} else {
				end_turn(cx, false);
			}
		}
		b'+' | b'=' | b'-' | b'_' => {
			let up = character == i32::from(b'+') || character == i32::from(b'=');
			let console = cx.ui.windows.part_mut::<Console>(screen);
			let speed = console.scroll_speed + if up { 1 } else { -1 };
			console.scroll_speed = speed.clamp(0, 2);
		}
		b',' => Console::zoom_key(cx, screen, 1, 0),
		b'.' => Console::zoom_key(cx, screen, 0, 0),
		b'<' => Console::zoom_key(cx, screen, 1, 1),
		b'>' => Console::zoom_key(cx, screen, 0, 1),
		b'A' => {
			if let Some(u) = cur
				&& strategy(cx, u, UnitPrototype::TERRAFORM)
			{
				send_command(cx, if ctrl { 0x2000_2000 } else { 0x4000_0800 });
			}
		}
		b'B' | b'b' => {
			if ctrl {
				issue(cx, 0x4000_0004, None);
				return;
			}
			let Some(u) = cur else {
				return;
			};
			let strategies = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).ai_strategies;
			if (strategies >> UnitPrototype::SETTLE) & 1 != 0 {
				let tile = tile_of(cx, u);
				if cx.gs.tiles[tile].has_city() {
					send_command(cx, UnitPrototype::JOIN_CITY_ACTION);
				} else if crate::net::mp_screens::may_act(cx)
					&& cx.gs.mp_peer.paused == 0
					&& cx.gs.mp_peer.turn_slices_since_reset > 3
					&& !mp::animation_queued(cx.gs, cx.gs.units[u].id)
					&& Unit::can_perform_action(
						&mut cx.rules(),
						u,
						UnitPrototype::BUILD_CITY_ACTION,
					) {
					let now = civ3_core::timer::milliseconds();
					crate::net::mp_queries::add_animation(
						cx,
						Some(u),
						Animation::BUILD,
						-1,
						0,
						0,
						-1,
						-1,
						0,
						now,
						-1,
					);
				}
			} else if (strategies >> UnitPrototype::TERRAFORM) & 1 != 0 {
				let tile = tile_of(cx, u);
				let command = if cx.gs.tiles[tile].has_city() {
					UnitPrototype::JOIN_CITY_ACTION
				} else {
					UnitPrototype::BUILD_COLONY_ACTION
				};
				send_command(cx, command);
			} else if (strategies >> UnitPrototype::LEADER_STRATEGY) & 1 != 0 {
				send_command(cx, UnitPrototype::BUILD_ARMY_ACTION);
			} else if unit_class(cx, u) == UnitPrototype::AIR {
				issue(
					cx,
					if character == i32::from(b'b') {
						UnitPrototype::BOMBING_MISSION
					} else {
						0x4000_1000
					},
					None,
				);
			} else {
				issue(
					cx,
					if character == i32::from(b'b') {
						UnitPrototype::BOMBARD_ACTION
					} else {
						0x4000_0002
					},
					None,
				);
			}
		}
		b'C' => {
			if ctrl {
				civilopedia(cx);
				return;
			}
			let Some(u) = cur else {
				return;
			};
			let tile = &cx.gs.tiles[tile_of(cx, u)];
			if tile.can_be_cleaned_up(0) {
				send_command(cx, 0x2000_0400);
			} else if tile.terrain_type() as u32 == 7 {
				send_command(cx, 0x2000_0080);
			} else if tile.terrain_type() as u32 == 8 || tile.terrain_type() as u32 == 9 {
				send_command(cx, 0x2000_0100);
			}
		}
		b'D' => {
			if ctrl || cur.is_none_or(|u| !strategy(cx, u, UnitPrototype::TERRAFORM)) {
				let form = cx.ui.diplomacy_window.id;
				crate::diplomacy_form::DiplomacyWindow::start_diplomacy(
					cx, form, -1, 0, -1, 1, 0, 0, None, None,
				);
			} else {
				send_command(cx, 0x4000_0200);
			}
		}
		b'E' => {
			if capital(cx).is_some() {
				let espionage = cx.ui.espionage_window.id;
				crate::advisor_espionage::EspionageWindow::open_on(cx, espionage, -1);
			}
		}
		b'F' => {
			if let Some(u) = cur
				&& strategy(cx, u, UnitPrototype::TERRAFORM)
			{
				send_command(cx, 0x4000_0080);
			}
		}
		b'G' => {
			if ctrl {
				issue(cx, 0x4000_8000, None);
			} else {
				Console::confirm_revolution(cx, screen);
			}
		}
		b'H' | b'h' => {
			if ctrl {
				if cur.is_some() {
					send_command(cx, UnitPrototype::HURRY_PRODUCTION_ACTION);
				}
			} else if let Some(city) = capital(cx) {
				let (x, y) = (cx.gs.cities[city].x, cx.gs.cities[city].y);
				Console::center_on(cx, screen, i32::from(x), i32::from(y), 0, 0);
			}
		}
		b'I' => {
			if cur.is_some() {
				send_command(cx, if ctrl { 0x4000_4000 } else { 0x4000_0400 });
			}
		}
		b'L' => Console::locate_city(cx, screen),
		b'M' => {
			if ctrl {
				Console::toggle_clean_map(cx, screen);
			} else {
				Console::m_key(cx, screen);
			}
		}
		b'N' => {
			if ctrl {
				Console::set_map_clean_prefs(cx, screen);
			} else {
				issue(cx, 0x4001_0000, None);
			}
		}
		b'P' => {
			let Some(u) = cur else {
				return;
			};
			if strategy(cx, u, UnitPrototype::TERRAFORM) {
				send_command(cx, 0x4000_0200);
			} else if unit_class(cx, u) == UnitPrototype::AIR {
				issue(cx, 0x4000_2000, None);
			} else {
				send_command(cx, UnitPrototype::PILLAGE_ACTION);
			}
		}
		b'Q' => {
			if ctrl {
				Console::leave(cx, screen);
			}
		}
		b'R' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, 0x4000_0010, None);
				}
			} else if let Some(u) = cur {
				if unit_class(cx, u) == UnitPrototype::AIR {
					issue(cx, UnitPrototype::REBASE_MISSION, None);
				} else {
					send_command(cx, 0x2000_0008);
				}
			}
		}
		b'S' => {
			if cur.is_some() {
				send_command(cx, UnitPrototype::RESCUE_CAPTIVE_ACTION);
			}
		}
		b'T' => {
			if cur.is_some() {
				issue(cx, UnitPrototype::AIRLIFT_ACTION, None);
			}
		}
		b'U' => {
			if let Some(u) = cur {
				let (me, r#type) = (screen_player(cx), cx.gs.units[u].r#type);
				player_upgrade_all_units(cx, me, r#type);
			}
		}
		b'W' => {
			if let Some(u) = cur
				&& strategy(cx, u, UnitPrototype::TERRAFORM)
			{
				send_command(cx, 0x4000_0100);
			}
		}
		b'X' => GameInterface::goto_next_event(cx, gui),
		b'Y' => {
			if cur.is_some() {
				send_command(cx, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION);
			}
		}
		b'Z' | b'z' => Console::toggle_zoom(cx, screen),
		b'[' => Console::bracket_key(cx, screen, 1, 0),
		b']' => Console::bracket_key(cx, screen, 0, 0),
		b'{' => Console::bracket_key(cx, screen, 1, 1),
		b'}' => Console::bracket_key(cx, screen, 0, 1),
		b'`' | b'~' => chat(cx),
		b'a' => {
			let Some(u) = cur else {
				return;
			};
			if strategy(cx, u, UnitPrototype::TERRAFORM) {
				send_command(cx, 0x2000_0800);
			} else {
				issue(cx, UnitPrototype::AIRDROP_ACTION, None);
			}
		}
		b'c' => {
			if ctrl {
				civilopedia(cx);
			} else if let Some(u) = cur {
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				Console::center_on(cx, screen, x, y, 0, 0);
			}
		}
		b'd' => {
			if let Some(u) = cur
				&& Console::confirm_disband(cx, screen, u) != 0
			{
				let id = cx.gs.units[u].id;
				crate::net::senders::send_unit_action(cx, id, 8);
			}
		}
		b'e' => {
			if cur.is_some() {
				send_command(cx, 0x20);
			}
		}
		b'f' => {
			if cur.is_some() {
				send_command(cx, if ctrl { 0x2000_0010 } else { 4 });
			}
		}
		b'g' => {
			if ctrl {
				crate::map::map_renderer::toggle_grid(cx);
				window_redraw(cx, screen);
			} else if cur.is_some() {
				issue(cx, 0x10, None);
			}
		}
		b'i' => {
			if cur.is_some() {
				send_command(cx, if ctrl { 0x4000_0040 } else { 0x2000_0040 });
			}
		}
		b'j' | b'x' => {
			if let Some(cur) = cur {
				Console::group_move(cx, screen, cur, u8::from(ctrl));
			}
		}
		b'k' | b'l' => {
			let Some(u) = cur else {
				return;
			};
			let r#type = cx.gs.units[u].r#type;
			let mut capacity = scenario::unit_type(cx.gs, r#type).capacity;
			let owner = cx.gs.units[u].owner;
			if Unit::has_ability(cx.gs, u, UnitPrototype::ARMY as i32)
				&& Leader::count_wonders_with_small_flag(cx.gs, owner, 4, None) > 0
			{
				capacity =
					(scenario::unit_type(cx.gs, r#type).capacity as u32).wrapping_add(1) as i32;
			}
			if capacity < 1 || Unit::has_ability(cx.gs, u, UnitPrototype::ARMY as i32) {
				issue(cx, UnitPrototype::LOAD_ACTION, Some(u));
			} else {
				send_command(cx, UnitPrototype::UNLOAD_ACTION);
			}
		}
		b'm' => {
			if ctrl {
				let menu = cx.ui.main_menu.id;
				crate::game_menu::MainMenu::show(cx, menu);
			} else if cur.is_some() {
				send_command(cx, 0x2000_0020);
			}
		}
		b'n' => {
			if ctrl {
				if let Some(u) = cur
					&& strategy(cx, u, UnitPrototype::TERRAFORM)
				{
					send_command(cx, 0x4000_0020);
				}
			} else if cur.is_some() {
				send_command(cx, 0x2000_0200);
			}
		}
		b'o' => {
			if ctrl && cur.is_some() {
				send_command(cx, 0x2000_8000);
			}
		}
		b'p' => {
			if ctrl {
				Console::preferences(cx, screen);
			} else if let Some(u) = cur {
				if unit_class(cx, u) == UnitPrototype::AIR {
					issue(cx, UnitPrototype::PRECISION_STRIKE_MISSION, None);
				} else {
					send_command(cx, UnitPrototype::AIRDROP_ACTION);
				}
			}
		}
		b'q' => {
			if ctrl {
				Console::retire(cx);
			}
		}
		b'r' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, 0x4000_0008, None);
				}
				return;
			}
			let Some(u) = cur else {
				return;
			};
			if unit_class(cx, u) == UnitPrototype::AIR {
				issue(cx, UnitPrototype::RECON_MISSION, None);
				return;
			}
			let tile = tile_of(cx, u);
			let road = cx.gs.tiles[tile].has_road(cx.gs, 0);
			send_command(cx, if road { 0x2000_0008 } else { 0x2000_0004 });
		}
		b's' => {
			if ctrl {
				crate::net::senders::save_game(cx);
			} else if let Some(u) = cur
				&& unit_class(cx, u) == UnitPrototype::AIR
			{
				send_command(cx, UnitPrototype::AIR_SUPERIORITY_MISSION);
			}
		}
		b't' => {
			if ctrl && cur.is_some() {
				send_command(cx, 0x2000_4000);
			}
		}
		b'u' => {
			if !ctrl {
				if cur.is_some() {
					send_command(cx, UnitPrototype::UPGRADE_ACTION);
				}
				return;
			}
			// The run of the player's orders asked of the others, once a
			// turn, as mp_move_automated_units asks it.
			let me = screen_player(cx);
			let sent = cx
				.gs
				.mp_peer
				.run_sent
				.get(me as u32 as usize)
				.is_some_and(|&sent| sent != 0);
			if (game_type(cx) == mp_setup::SIMULTANEOUS_MOVES
				|| game_type(cx) == mp_setup::TURN_BASED)
				&& !sent
			{
				let mut message =
					made::<MoveAutomatedUnitsMessage>(cx, MessageKind::MoveAutomatedUnits);
				message.player = me;
				// The head's time overwritten with the player's mark
				// (0x0046b466).
				message.head.turn_slice_elapsed_ms = ((screen_player(cx) * 5 + 0x20d) * 2) as u32;
				send_message_to_all(cx, &mut message);
				if let Some(sent) = cx.gs.mp_peer.run_sent.get_mut(me as u32 as usize) {
					*sent = 1;
				}
			}
		}
		b'w' => crate::net::mp_screens::get_next_unit(cx),
		b'y' if cur.is_some() => {
			send_command(cx, 0x40);
		}
		_ => {}
	}
}

/// (0x00472410, mp_dialog) The chat's line asked on a popup of the heap
/// (`mp_popup`) and sent to the machine of each player in the game that
/// is marked.
pub fn chat(cx: &mut UiCx<'_>) {
	// The field takes this many characters, so the line fits the message.
	const LINE_LIMIT: i32 = 200;
	if cx.gs.mp_peer.game_end_running != 0 {
		return;
	}
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	cx.ui.mp_popup = Some(popup);
	cx.es.entered_text[0].data_mut()[0] = 0;
	let script = cx.ui.script_path.view().to_vec();
	BasePopup::form_set_text(
		cx,
		popup,
		&script,
		STR_MP_DIALOG,
		LINE_LIMIT,
		None,
		0x44,
		None,
	);
	if BasePopup::exec(cx, popup, 0, None) == 0 && cx.es.entered_text[0].data()[0] != 0 {
		let line = cx.es.entered_text[0].view().to_vec();
		let mut in_game = cx.gs.game.active_players;
		for slot in 1..=mp_player::MACHINES as i32 {
			// The slot's place among players 1 to 8 in the game, from 1,
			// and whether the slot's player is in it.
			let mut place = 1usize;
			let mut listed = false;
			for k in 1..=mp_player::MACHINES {
				let id = cx.gs.players[k as usize].id as u32;
				if in_game & (1u32 << (id & 31)) == 0 {
					continue;
				}
				if k as i32 == slot {
					listed = true;
					break;
				}
				place += 1;
			}
			if !listed || cx.gs.mp_peer.player_marks[place] == 0 {
				continue;
			}
			let machine = cx.ui.net.machine_of(slot);
			if machine > mp_player::MACHINES as i32 {
				continue;
			}
			if cx.ui.net.record(machine as u32).id == 0 {
				continue;
			}
			let player = screen_player(cx);
			let mut message = made::<DialogMessage>(cx, MessageKind::Dialog);
			message.text.assign(&line);
			message.player = player;
			send_to(cx, machine, &mut message);
			in_game = cx.gs.game.active_players;
		}
	}
	crate::dispatch::delete_instance(cx, popup, true);
	cx.ui.mp_popup = None;
}

/// (0x0056aae0, player_upgrade_all_units) The player's units of `type`
/// that can upgrade, by the unit list's ids: none or too little gold told,
/// else their count and cost asked and, where the answer is yes, the
/// upgrade sent to the other players in a network game
/// (mp_send_upgrade_all), else done (player_upgrade_all). The `U` key's in
/// a network game.
pub fn player_upgrade_all_units(cx: &mut UiCx<'_>, player: i32, r#type: i32) {
	let form = crate::popup::popup::popup_form(cx);
	let self_id = cx.gs.players[player as u32 as usize].id;
	// The player's units of the type that can upgrade, by the unit list's
	// ids.
	let mut upgradable = Vec::new();
	for id in 0..=cx.gs.unit_list.last {
		let Some(unit_ref) = find_unit(cx.gs, id) else {
			continue;
		};
		let unit = &cx.gs.units[unit_ref];
		if unit.owner == self_id
			&& unit.r#type == r#type
			&& Unit::can_perform_action(&mut cx.rules(), unit_ref, UnitPrototype::UPGRADE_ACTION)
		{
			upgradable.push(unit_ref);
		}
	}
	let mut count = 0;
	let mut cost = 0u32;
	for &u in &upgradable {
		count += 1;
		cost = cost.wrapping_add(Unit::upgrade_cost(cx.gs, u) as u32);
	}
	let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
	let nonblocking = if is_multiplayer(cx.gs) {
		BasePopup::NONBLOCKING
	} else {
		0
	};
	let script = cx.ui.script_path.view().to_vec();
	if count == 0 {
		text_param_string(cx.es, 0, &name, -1, -1);
		BasePopup::form_set_text(
			cx,
			form,
			&script,
			literals::STR_NO_UNITS_TO_UPGRADE_ALL,
			-1,
			None,
			nonblocking,
			None,
		);
		BasePopup::exec(cx, form, 0, None);
		return;
	}
	let leader = &cx.gs.players[player as u32 as usize];
	if cost as i32 > (leader.gold_rest as u32).wrapping_add(leader.gold_key as u32) as i32 {
		text_param_int(cx.es, 0, cost as i32);
		crate::dispatch::start_popup(
			cx,
			form,
			&script,
			literals::STR_NO_GOLD_TO_UPGRADE_ALL,
			-1,
			None,
			nonblocking,
			None,
		);
		BasePopup::exec(cx, form, 0, None);
		return;
	}
	crate::main::main_screen::frame_popup(cx, |cx, popup| {
		text_param_string(cx.es, 0, &name, -1, -1);
		text_param_int(cx.es, 0, count);
		text_param_int(cx.es, 1, cost as i32);
		crate::dispatch::start_popup(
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
			if is_multiplayer(cx.gs) {
				crate::net::senders::send_upgrade_all(cx, self_id, r#type);
			} else {
				crate::net::poll::player_upgrade_all(cx, player, r#type);
			}
		}
	});
}
