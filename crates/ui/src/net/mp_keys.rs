//! The main screen's keys in a network game, which MainScreen::on_key
//! hands to the network object once it finds the game is one: most of a
//! unit's orders sent as commands to the other players rather than
//! issued, the turn's end sent to the host, and the network game's own
//! keys (the chat, the pause, the save and the run of the orders).

use civ3_base::literals::source as literals;
use civ3_base::string;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::net::message::{MessageKind, to_host};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::animation_queue as mp;
use civ3_game::unit::{Unit, UnitRef};

use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::controls::window::{window_close, window_open, window_refresh};
use crate::engine::form::Window;
use crate::game_popup::NoticePopup;
use crate::main_screen::{MainGui, MainScreen};
use crate::net::messages::RunGameMessage;
use crate::net::poll::{game_type, made, send_message_to_all, send_to};
use crate::net::session_messages::{ChatMessage, EndTurnMessage};
use crate::popup::{GamePopup, Popup};
use crate::screen_statics::RightClickMenu;
use crate::state::UiCx;

string!(str_mp_dialog = b"MP_DIALOG");

/// The keys' bits of Shift and Ctrl, which mp_key_down's callers or in.
const shift_bit: u32 = 0x10000;
const ctrl_bit: u32 = 0x20000;
/// The debug bits that a network game clears at Esc, and the one that a
/// press of it clears first (Game::debug_bits).
const network_cleared: u32 = 0x0c;
const debug_esc: u32 = 1;
/// The AI's strategies of a unit's type that its keys tell apart
/// (UnitType::ai_strategies' bits: 12 a settler's, 13 the one that builds
/// a city with its animation, 14 a worker's [guess: from the keys'
/// commands]).
const settler_strategy: u32 = 12;
const founder_strategy: u32 = 13;
const worker_strategy: u32 = 14;
/// A unit's type's class of air units (UnitType::unit_class), whose keys
/// issue its air missions.
const air_class: i32 = 2;
/// The ability of a unit to carry one more (unit_has_ability's 0x12) where
/// its owner has a wonder of the small flag 4 [guess: the Magellan's-like
/// bonus], as the original's `l` reads it.
const extra_capacity_ability: i32 = 0x12;
/// A city's founding's animation, as mp_queue_build_city queues it.
const build_city_animation: i32 = 0xc;
/// VK_SHIFT.
const shift_key: u32 = 0x10;

fn shift_down(cx: &mut UiCx<'_>) -> bool {
	civ3_window::input::is_key_down(cx, shift_key)
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	crate::net::mp_queries::current_unit(cx)
}

/// The tile of the unit, by map_tile's index.
fn tile_of(cx: &UiCx<'_>, u: UnitRef) -> civ3_game::map::TileRef {
	let map = &cx.gs.scenario.map;
	let unit = &cx.gs.units[u];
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
fn strategy(cx: &UiCx<'_>, u: UnitRef, bit: u32) -> bool {
	let r#type = cx.gs.units[u].r#type;
	(scenario::unit_type(cx.gs, r#type).ai_strategies >> bit) & 1 != 0
}

fn unit_class(cx: &UiCx<'_>, u: UnitRef) -> i32 {
	scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class
}

/// The selected unit's command sent to the others (mp_send_unit_command).
fn send_command(cx: &mut UiCx<'_>, command: u32) {
	if let Some(u) = current_unit(cx) {
		let id = cx.gs.units[u].id;
		crate::net::senders::send_unit_command(cx, id, command);
	}
}

/// The command issued at once on the main screen.
fn issue(cx: &mut UiCx<'_>, command: u32, unit: Option<UnitRef>) {
	let screen = cx.ui.main_screen.id;
	MainScreen::issue_command(cx, screen, command, unit);
}

/// The turn's end sent to the host, as mp_send_end_turn sends it, where
/// this machine's player may end it: in its turn, or always in a game of
/// type 0. The Enter key's (`enter`) asks Shift or no unit selected too,
/// once the first test holds.
fn end_turn(cx: &mut UiCx<'_>, enter: bool) {
	let r#type = game_type(cx);
	let turn_begun = cx.gs.mp_object.turn_begun != 0;
	if !turn_begun && r#type != 0 {
		return;
	}
	if enter && !shift_down(cx) && current_unit(cx).is_some() {
		return;
	}
	if !((r#type != 2 && turn_begun) || r#type == 0) {
		return;
	}
	let mp = &cx.gs.mp_object;
	if mp.waiting != 0 || mp.step - mp.end_turn_step <= 2 {
		return;
	}
	cx.gs.mp_object.turn_begun = 0;
	let mut message = made::<EndTurnMessage>(cx, MessageKind::end_turn);
	message.player = screen_player(cx);
	send_to(cx, to_host, &mut message);
	cx.gs.mp_object.end_turn_step = cx.gs.mp_object.step;
	if game_type(cx) == 1 {
		let screen = cx.ui.main_screen.id;
		MainScreen::select_unit(cx, screen, None, 0);
	}
}

/// The Civilopedia's first entry of the kind 0xd shown.
fn civilopedia(cx: &mut UiCx<'_>) {
	let pedia = cx.ui.civilopedia.id;
	let entry = Civilopedia::linked_entry(cx.ui, pedia, 0, 0xd);
	Civilopedia::show_entry(cx, pedia, entry, 1);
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
	let vk = (key as u32 & !(shift_bit | ctrl_bit)) as i32;
	if vk == 0x12 || vk == 0 {
		return;
	}
	let ctrl = key as u32 & ctrl_bit != 0;
	let shift = key as u32 & shift_bit != 0;
	let mut character = if (b'A' as i32..=b'Z' as i32).contains(&vk) {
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
	if shift_down(cx) && cx.ui.windows.part::<RightClickMenu>(menu).scroll.split != 0 {
		RightClickMenu::flip_scroll(cx, menu);
	}
	let screen = cx.ui.main_screen.id;
	let gui = cx.ui.main_gui();
	if vk == 0x1b {
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !network_cleared;
		}
		if cx.gs.game.debug_bits & debug_esc != debug_esc {
			window_refresh(cx, screen);
			window_refresh(cx, gui);
			MainScreen::cancel(cx, screen);
			return;
		}
		cx.gs.game.debug_bits &= !debug_esc;
		window_refresh(cx, screen);
		return;
	}
	if cx.gs.mp_object.steps_since_reset < 2 {
		return;
	}
	let mut direction = 0;
	match vk {
		0x08 => {
			let control = cx.ui.windows.part::<MainGui>(gui).units_control;
			MainGui::toggle_units_control(cx, gui, control ^ 1);
		}
		0x0d => {
			let notice = cx.ui.notice_popup.id;
			if Window::shown(cx, notice) != 0 {
				stop_notice_timer(cx, notice);
				window_close(cx, notice);
				if let Some(companion) = cx.ui.windows.window(notice).companion {
					crate::dispatch::close(cx, companion);
				}
				cx.ui.windows.part_mut::<NoticePopup>(notice).flags |= 1;
			} else {
				let active = crate::popup::popup::get_popup_form(cx);
				if Window::shown(cx, active) != 0 {
					Popup::reset_popup(cx, active);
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
			if cx.ui.windows.part::<MainGui>(gui).open != 0 {
				MainGui::close_gui(cx, gui, 0);
			} else {
				let g = cx.ui.windows.part::<MainGui>(gui);
				let panels = [
					g.civilopedia_button.id,
					g.menu_button.id,
					g.advisors_button.id,
				];
				for panel in panels {
					crate::dispatch::open(cx, panel, 0);
				}
				if cx.ui.windows.part::<MainGui>(gui).open == 0 {
					cx.ui.windows.part_mut::<MainGui>(gui).open = 1;
					crate::dispatch::refresh(cx, gui);
				} else {
					window_open(cx, gui, 0);
				}
			}
		}
		0x70..=0x75 => {
			let advisors = cx.ui.advisors.id;
			AdvisorsForm::open_advisor(cx, advisors, vk - 0x70);
		}
		0x76 => {
			let wonders = cx.ui.wonders_screen.id;
			crate::advisor_wonders::WondersScreen::show(cx, wonders);
		}
		0x77 => {
			let status = cx.ui.victory_status.id;
			crate::victory_status::VictoryStatus::show(cx, status);
		}
		0x78 => {
			let palace = cx.ui.palace_view.id;
			let me = screen_player(cx);
			crate::palace_view::PalaceView::show(cx, palace, me);
		}
		0x79 => {
			let spaceship = cx.ui.spaceship_screen.id;
			crate::advisor_spaceship::Spaceship::update(cx, spaceship, 0);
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
		crate::net::senders::send_battle(cx, u, direction);
	}
}

/// The notice popup's timer stopped.
fn stop_notice_timer(cx: &mut UiCx<'_>, notice: WindowId) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		ui.windows
			.part_mut::<NoticePopup>(notice)
			.timer
			.stop(graphics, calls);
	});
}

/// The characters' orders of mp_key_down's second switch.
fn characters(cx: &mut UiCx<'_>, character: i32, ctrl: bool, screen: WindowId, gui: WindowId) {
	let cur = current_unit(cx);
	match character as u8 {
		b' ' => {
			if MainScreen::end_mode(cx, screen) != 0 {
				MainScreen::set_mode(cx, screen, 0, -1);
				cx.ui.animator_mut().map_redraw = 1;
			}
			if current_unit(cx).is_some() {
				send_command(cx, 1);
			} else {
				end_turn(cx, false);
			}
		}
		b'+' | b'=' | b'-' | b'_' => {
			let up = character == b'+' as i32 || character == b'=' as i32;
			let s = cx.ui.windows.part_mut::<MainScreen>(screen);
			let speed = s.scroll_speed + if up { 1 } else { -1 };
			s.scroll_speed = speed.clamp(0, 2);
		}
		b',' => MainScreen::zoom_key(cx, screen, 1, 0),
		b'.' => MainScreen::zoom_key(cx, screen, 0, 0),
		b'<' => MainScreen::zoom_key(cx, screen, 1, 1),
		b'>' => MainScreen::zoom_key(cx, screen, 0, 1),
		b'A' => {
			if let Some(u) = cur
				&& strategy(cx, u, settler_strategy)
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
			if (strategies >> founder_strategy) & 1 != 0 {
				let tile = tile_of(cx, u);
				if cx.gs.tiles[tile].has_city() {
					send_command(cx, 0x2000_1000);
				} else if crate::net::mp_screens::may_act(cx)
					&& cx.gs.mp_object.paused == 0
					&& cx.gs.mp_object.steps_since_reset > 3
					&& !mp::animation_queued(cx.gs, cx.gs.units[u].id)
					&& Unit::can_perform_command(&mut cx.rules(), u, 0x2000_0002)
				{
					let now = civ3_core::timer::milliseconds();
					crate::net::mp_queries::queue_animation(
						cx,
						Some(u),
						build_city_animation,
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
			} else if (strategies >> settler_strategy) & 1 != 0 {
				let tile = tile_of(cx, u);
				let command = if cx.gs.tiles[tile].has_city() {
					0x2000_1000
				} else {
					0x2000_0001
				};
				send_command(cx, command);
			} else if (strategies >> worker_strategy) & 1 != 0 {
				send_command(cx, 0x1000_0040);
			} else if unit_class(cx, u) == air_class {
				issue(
					cx,
					if character == b'b' as i32 {
						0x3000_0001
					} else {
						0x4000_1000
					},
					None,
				);
			} else {
				issue(
					cx,
					if character == b'b' as i32 {
						0x1000_0010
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
			if tile.has_pollution_or_craters(0) != 0 {
				send_command(cx, 0x2000_0400);
			} else if tile.terrain_type() as u32 == 7 {
				send_command(cx, 0x2000_0080);
			} else if tile.terrain_type() as u32 == 8 || tile.terrain_type() as u32 == 9 {
				send_command(cx, 0x2000_0100);
			}
		}
		b'D' => {
			if ctrl || cur.is_none_or(|u| !strategy(cx, u, settler_strategy)) {
				let form = cx.ui.diplomacy_form.id;
				crate::diplomacy_form::DiplomacyForm::do_diplomacy(
					cx, form, -1, 0, -1, 1, 0, 0, None, None,
				);
			} else {
				send_command(cx, 0x4000_0200);
			}
		}
		b'E' => {
			if capital(cx).is_some() {
				let espionage = cx.ui.espionage_screen.id;
				crate::advisor_espionage::EspionageState::open_on(cx, espionage, -1);
			}
		}
		b'F' => {
			if let Some(u) = cur
				&& strategy(cx, u, settler_strategy)
			{
				send_command(cx, 0x4000_0080);
			}
		}
		b'G' => {
			if ctrl {
				issue(cx, 0x4000_8000, None);
			} else {
				MainScreen::confirm_revolution(cx, screen);
			}
		}
		b'H' | b'h' => {
			if ctrl {
				if cur.is_some() {
					send_command(cx, 0x1000_0080);
				}
			} else if let Some(city) = capital(cx) {
				let (x, y) = (cx.gs.cities[city].x, cx.gs.cities[city].y);
				MainScreen::center_on(cx, screen, i32::from(x), i32::from(y), 0, 0, 0);
			}
		}
		b'I' => {
			if cur.is_some() {
				send_command(cx, if ctrl { 0x4000_4000 } else { 0x4000_0400 });
			}
		}
		b'L' => MainScreen::cities_popup(cx, screen),
		b'M' => {
			if ctrl {
				MainScreen::toggle_clean_map(cx, screen);
			} else {
				MainScreen::m_key(cx, screen);
			}
		}
		b'N' => {
			if ctrl {
				MainScreen::clean_map_popup(cx, screen);
			} else {
				issue(cx, 0x4001_0000, None);
			}
		}
		b'P' => {
			let Some(u) = cur else {
				return;
			};
			if strategy(cx, u, settler_strategy) {
				send_command(cx, 0x4000_0200);
			} else if unit_class(cx, u) == air_class {
				issue(cx, 0x4000_2000, None);
			} else {
				send_command(cx, 0x1000_0008);
			}
		}
		b'Q' => {
			if ctrl {
				MainScreen::leave(cx, screen);
			}
		}
		b'R' => {
			if ctrl {
				if cur.is_some() {
					issue(cx, 0x4000_0010, None);
				}
			} else if let Some(u) = cur {
				if unit_class(cx, u) == air_class {
					issue(cx, 0x3000_0008, None);
				} else {
					send_command(cx, 0x2000_0008);
				}
			}
		}
		b'S' => {
			if cur.is_some() {
				send_command(cx, 0x1000_0200);
			}
		}
		b'T' => {
			if cur.is_some() {
				issue(cx, 0x1000_0004, None);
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
				&& strategy(cx, u, settler_strategy)
			{
				send_command(cx, 0x4000_0100);
			}
		}
		b'X' => MainGui::log_jump(cx, gui),
		b'Y' => {
			if cur.is_some() {
				send_command(cx, 0x4000_0001);
			}
		}
		b'Z' | b'z' => MainScreen::toggle_zoom(cx, screen),
		b'[' => MainScreen::bracket_key(cx, screen, 1, 0),
		b']' => MainScreen::bracket_key(cx, screen, 0, 0),
		b'{' => MainScreen::bracket_key(cx, screen, 1, 1),
		b'}' => MainScreen::bracket_key(cx, screen, 0, 1),
		b'`' | b'~' => chat(cx),
		b'a' => {
			let Some(u) = cur else {
				return;
			};
			if strategy(cx, u, settler_strategy) {
				send_command(cx, 0x2000_0800);
			} else {
				issue(cx, 0x1000_0020, None);
			}
		}
		b'c' => {
			if ctrl {
				civilopedia(cx);
			} else if let Some(u) = cur {
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				MainScreen::center_on(cx, screen, x, y, 0, 0, 0);
			}
		}
		b'd' => {
			if let Some(u) = cur
				&& MainScreen::confirm_disband(cx, screen, u) != 0
			{
				let id = cx.gs.units[u].id;
				crate::net::senders::send_unit_command(cx, id, 8);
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
				window_refresh(cx, screen);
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
				MainScreen::group_move(cx, screen, cur, u8::from(ctrl));
			}
		}
		b'k' | b'l' => {
			let Some(u) = cur else {
				return;
			};
			let r#type = cx.gs.units[u].r#type;
			let mut capacity = scenario::unit_type(cx.gs, r#type).capacity;
			let owner = cx.gs.units[u].owner;
			if Unit::has_ability(cx.gs, u, extra_capacity_ability)
				&& Player::count_wonders_with_small_flag(cx.gs, owner, 4, None) > 0
			{
				capacity =
					(scenario::unit_type(cx.gs, r#type).capacity as u32).wrapping_add(1) as i32;
			}
			if capacity < 1 || Unit::has_ability(cx.gs, u, extra_capacity_ability) {
				issue(cx, 0x1000_0001, Some(u));
			} else {
				send_command(cx, 0x1000_0002);
			}
		}
		b'm' => {
			if ctrl {
				let menu = cx.ui.game_menu.id;
				crate::game_menu::GameMenu::show(cx, menu);
			} else if cur.is_some() {
				send_command(cx, 0x2000_0020);
			}
		}
		b'n' => {
			if ctrl {
				if let Some(u) = cur
					&& strategy(cx, u, settler_strategy)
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
				MainScreen::preferences(cx, screen);
			} else if let Some(u) = cur {
				if unit_class(cx, u) == air_class {
					issue(cx, 0x3000_0010, None);
				} else {
					send_command(cx, 0x1000_0020);
				}
			}
		}
		b'q' => {
			if ctrl {
				MainScreen::retire(cx, screen);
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
			if unit_class(cx, u) == air_class {
				issue(cx, 0x3000_0002, None);
				return;
			}
			let tile = tile_of(cx, u);
			let road = cx.gs.tiles[tile].has_road(cx.gs, 0) != 0;
			send_command(cx, if road { 0x2000_0008 } else { 0x2000_0004 });
		}
		b's' => {
			if ctrl {
				crate::net::senders::save_game(cx);
			} else if let Some(u) = cur
				&& unit_class(cx, u) == air_class
			{
				send_command(cx, 0x3000_0004);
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
					send_command(cx, 0x1000_0100);
				}
				return;
			}
			// The run of the player's orders asked of the others, once a
			// turn, as mp_run_game asks it.
			let me = screen_player(cx);
			let sent = cx
				.gs
				.mp_object
				.run_sent
				.get(me as u32 as usize)
				.is_some_and(|&sent| sent != 0);
			if (game_type(cx) == 0 || game_type(cx) == 1) && !sent {
				let mut message = made::<RunGameMessage>(cx, MessageKind::run_game);
				message.player = me;
				// The head's time overwritten with the player's mark
				// (0x0046b466).
				message.head.time = ((screen_player(cx) * 5 + 0x20d) * 2) as u32;
				send_message_to_all(cx, &mut message);
				if let Some(sent) = cx.gs.mp_object.run_sent.get_mut(me as u32 as usize) {
					*sent = 1;
				}
			}
		}
		b'w' => crate::net::mp_screens::unit_wait(cx),
		b'y' => {
			if cur.is_some() {
				send_command(cx, 0x40);
			}
		}
		_ => {}
	}
}

/// (0x00472410, mp_chat) The chat's line asked on a popup of the heap
/// (`mp_popup`) and sent to the machine of each player in the game that
/// is marked.
pub fn chat(cx: &mut UiCx<'_>) {
	// The field takes this many characters, so the line fits the message.
	const line_limit: i32 = 200;
	if cx.gs.mp_object.game_end_running != 0 {
		return;
	}
	let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, popup);
	cx.ui.mp_popup = Some(popup);
	cx.es.entered_text[0].data_mut()[0] = 0;
	let script = cx.ui.script_path.view().to_vec();
	Popup::form_set_text(
		cx,
		popup,
		&script,
		str_mp_dialog.get(),
		line_limit,
		None,
		0x44,
		None,
	);
	if Popup::show(cx, popup, 0, None) == 0 && cx.es.entered_text[0].data()[0] != 0 {
		let line = cx.es.entered_text[0].view().to_vec();
		let mut in_game = cx.gs.game.player_bits;
		for slot in 1..=mp_player::machines as i32 {
			// The slot's place among players 1 to 8 in the game, from 1,
			// and whether the slot's player is in it.
			let mut place = 1usize;
			let mut listed = false;
			for k in 1..=mp_player::machines {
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
			if !listed || cx.gs.mp_object.player_marks[place] == 0 {
				continue;
			}
			let machine = cx.ui.net.machine_of(slot);
			if machine > mp_player::machines as i32 {
				continue;
			}
			if cx.ui.net.record(machine as u32).id == 0 {
				continue;
			}
			let player = screen_player(cx);
			let mut message = made::<ChatMessage>(cx, MessageKind::chat);
			message.text.assign(&line);
			message.player = player;
			send_to(cx, machine, &mut message);
			in_game = cx.gs.game.player_bits;
		}
	}
	crate::dispatch::delete_instance(cx, popup, 1);
	cx.ui.mp_popup = None;
}

/// (0x0056aae0, player_upgrade_all_units) The player's units of `type`
/// that can upgrade, by the unit list's ids: none or too little gold told,
/// else their count and cost asked and, where the answer is yes, the
/// upgrade sent to the other players in a network game
/// (mp_send_upgrade_all), else done (player_upgrade_all). The `U` key's in
/// a network game.
pub fn player_upgrade_all_units(cx: &mut UiCx<'_>, player: i32, r#type: i32) {
	const upgrade_command: u32 = 0x1000_0100;
	let form = crate::popup::popup::get_popup_form(cx);
	let self_id = cx.gs.players[player as u32 as usize].id;
	// The player's units of the type that can upgrade, by the unit list's
	// ids.
	let mut upgradable = Vec::new();
	for id in 0..=cx.gs.unit_list.last {
		let Some(u) = find_unit(cx.gs, id) else {
			continue;
		};
		let unit = &cx.gs.units[u];
		if unit.owner == self_id
			&& unit.r#type == r#type
			&& Unit::can_perform_command(&mut cx.rules(), u, upgrade_command)
		{
			upgradable.push(u);
		}
	}
	let mut count = 0;
	let mut cost = 0u32;
	for &u in &upgradable {
		count += 1;
		cost = cost.wrapping_add(Unit::upgrade_cost(cx.gs, u) as u32);
	}
	let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
	let not_now = if is_multiplayer(cx.gs) {
		Popup::not_now
	} else {
		0
	};
	let script = cx.ui.script_path.view().to_vec();
	if count == 0 {
		text_param_string(cx.es, 0, &name, -1, -1);
		Popup::form_set_text(
			cx,
			form,
			&script,
			literals::str_no_units_to_upgrade_all.get(),
			-1,
			None,
			not_now,
			None,
		);
		Popup::show(cx, form, 0, None);
		return;
	}
	let p = &cx.gs.players[player as u32 as usize];
	if cost as i32 > (p.gold_rest as u32).wrapping_add(p.gold_key as u32) as i32 {
		text_param_int(cx.es, 0, cost as i32);
		crate::dispatch::set_script_text(
			cx,
			form,
			&script,
			literals::str_no_gold_to_upgrade_all.get(),
			-1,
			None,
			not_now,
			None,
		);
		Popup::show(cx, form, 0, None);
		return;
	}
	crate::main::main_screen::frame_popup(cx, |cx, popup| {
		text_param_string(cx.es, 0, &name, -1, -1);
		text_param_int(cx.es, 0, count);
		text_param_int(cx.es, 1, cost as i32);
		crate::dispatch::set_script_text(
			cx,
			popup,
			&script,
			literals::str_upgrade_all.get(),
			-1,
			None,
			0,
			None,
		);
		if Popup::show(cx, popup, 0, None) == 0 {
			if is_multiplayer(cx.gs) {
				crate::net::senders::send_upgrade_all(cx, self_id, r#type);
			} else {
				crate::net::poll::player_upgrade_all(cx, player, r#type);
			}
		}
	});
}
