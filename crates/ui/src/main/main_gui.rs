//! The main screen's interface (C3X's Main_GUI;
//! `crate::main_screen::GameInterface`): its unit command buttons, set up for
//! the selected unit, what its buttons do, a click on the unit's status
//! panel, its boxes, its players' panel, its log's messages, its
//! navigator, and its life.
//!
//! Its colours are RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
//! for each, even for black, which answers 0.

use crate::engine::auto_sound::event;
use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source as literals;
use civ3_base::x86::ftol;
use civ3_core::timer::milliseconds;
use civ3_engine::drawing::FontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, Clip};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::Game;
use civ3_game::game::clamp_int;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_unit, scenario, units::Stack};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_espionage::EspionageWindow;
use crate::advisor_spaceship::SpaceShipView;
use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_hide, window_show};
use crate::diplomacy_form::DiplomacyWindow;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::ProgressBar;
use crate::engine::window::message_pump::flush_paint_messages;
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::game_menu::MainMenu;
use crate::main::main_screen::{label_at, reset_gui_timer};
use crate::main_screen::{CommandButton, Console, GameInterface, NoticeAction};
use crate::map_view::MiniMap;
use crate::palace_view::PalaceView;
use crate::popup::{BasePopup, GamePopup};
use crate::state::{EngineCalls, InterfaceState, UiCx};
use crate::victory_status::HistographView;

mod source_literals {
	pub const INTERFACE_BOX_LAYOUT: [i32; 49] = [
		-5, 0, 294, 276, 2, 2, 0, 5, 0, 281, 131, 0, 2, 0, 0, -50, 440, 64, 1, 2, 0, -25, 0, 64,
		440, 2, 1, 0, 0, 100, 300, 300, 0, 0, 0, 0, 12, 470, 224, 2, 0, 0, 0, 0, 284, 121, 0, 0,
		1111490560,
	];
	pub const STR_CAPTIVE: &[u8] = b"!!!";
	pub const STR_DASHES: &[u8] = b" -- ";
	pub const STR_DOT_SPACE: &[u8] = b". ";
	pub const STR_ELLIPSIS_CLOSE_PAREN: &[u8] = b"...)";
	pub const STR_ELLIPSIS_COLON: &[u8] = b"...: ";
	pub const STR_MENU_MAIN: &[u8] = b"MENU_Main";
	pub const STR_SPACE_OPEN_PAREN: &[u8] = b" (";
}

/// The commands that a network game's button issues as it does outside
/// one, those whose target the player picks on the map and such.
const ISSUED_ALIKE: [u32; 17] = [
	0x10,
	UnitPrototype::BOMBARD_ACTION,
	UnitPrototype::AIRDROP_ACTION,
	0x40000008,
	0x40000010,
	0x40000004,
	0x40000002,
	0x40001000,
	0x40002000,
	UnitPrototype::RECON_MISSION,
	UnitPrototype::REBASE_MISSION,
	0x40010000,
	0x40008000,
	UnitPrototype::BOMBING_MISSION,
	UnitPrototype::AIRLIFT_ACTION,
	UnitPrototype::PRECISION_STRIKE_MISSION,
	UnitPrototype::LOAD_ACTION,
];

fn gui<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a GameInterface {
	cx.ui.windows.part::<GameInterface>(id)
}

fn gui_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GameInterface {
	cx.ui.windows.part_mut::<GameInterface>(id)
}

fn screen_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit
}

/// The main screen's own surface (Console::surface).
fn screen_surface(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Form(cx.ui.console.id)
}

/// The command of the command button of `index`, the original's index of
/// the 42 unchecked.
fn button_command(cx: &UiCx<'_>, id: WindowId, index: i32) -> u32 {
	let button = gui(cx, id).command_buttons[index as usize].id;
	cx.ui.windows.part::<CommandButton>(button).command
}

/// A surface's clear colour, its jgl surface's, or 0xff without one.
pub(crate) fn clear_colour(cx: &mut UiCx<'_>, at: SurfaceAt) -> u32 {
	match jgl_surface_of(cx, at) {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
		None => 0xff,
	}
}

/// `f` given the surface at `at` to read beside the engine's calls: an
/// engine surface lent out of its arena, or a form's own.
fn lend<T>(
	calls: &mut EngineCalls<'_>,
	ui: &InterfaceState,
	at: SurfaceAt,
	f: impl FnOnce(&mut EngineCalls<'_>, &Buffer) -> T,
) -> T {
	match at {
		SurfaceAt::Engine(surface) => calls.with_surface(surface, |calls, s| f(calls, s)),
		SurfaceAt::Form(form) => f(calls, &ui.windows.part::<GraphicWindow>(form).surface),
	}
}

/// `f` given the sprite, lent out of the engine's arena, and the surface at
/// `dest` to draw it onto.
pub(crate) fn sprite_onto<T>(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	dest: SurfaceAt,
	f: impl FnOnce(&mut EngineCalls<'_>, &mut Sprite, &Buffer) -> T,
) -> T {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			lend(calls, ui, dest, |calls, d| f(calls, s, d))
		})
	})
}

/// A sprite drawn at (x, y) of `dest` (Sprite::draw).
fn draw(cx: &mut UiCx<'_>, sprite: SpriteRef, dest: SurfaceAt, x: i32, y: i32) {
	sprite_onto(cx, sprite, dest, |calls, s, d| {
		s.draw(calls, Some(d), x as u32, y as u32, None)
	});
}

/// A sprite drawn onto `onto` through the alpha sprite, lightened by
/// `under`'s pixels (Sprite::draw_antialiased).
fn draw_for_hud(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	alpha: SpriteRef,
	under: SurfaceAt,
	onto: SurfaceAt,
	x: i32,
	y: i32,
) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			calls.with_sprite(alpha, |calls, a| {
				lend(calls, ui, under, |calls, u| {
					lend(calls, ui, onto, |calls, o| {
						let es = civ3_engine::pcx::BufferOwner::es(calls);
						s.draw_antialiased(es, Some(a), Some(u), Some(o), x as u32, y as u32, None)
					})
				})
			})
		})
	});
}

/// A sprite drawn through `mask` (Sprite::draw_with_alpha).
fn draw_masked(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	mask: SpriteRef,
	dest: SurfaceAt,
	x: i32,
	y: i32,
) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			calls.with_sprite(mask, |calls, m| {
				lend(calls, ui, dest, |calls, d| {
					let es = civ3_engine::pcx::BufferOwner::es(calls);
					s.draw_with_alpha(es, Some(m), Some(d), x as u32, y as u32, None)
				})
			})
		})
	});
}

/// A surface's fonts set (Buffer::set_font).
fn set_font(
	cx: &mut UiCx<'_>,
	at: SurfaceAt,
	font: Option<FontRef>,
	braces: Option<FontRef>,
	brackets: Option<FontRef>,
) {
	cx.with_surface(at, |calls, s| {
		s.set_font(
			civ3_engine::pcx::BufferOwner::es(calls),
			font,
			braces,
			brackets,
			None,
		)
	});
}

fn set_style0(cx: &mut UiCx<'_>, at: SurfaceAt, colour: u32, shadow: u32) {
	at.get(cx).set_text_color(colour, shadow, 2, 2);
}

fn text_width(cx: &mut UiCx<'_>, at: SurfaceAt, text: &[u8]) -> i32 {
	Buffer::text_width(cx, at, Some(text)) as i32
}

/// A button's pictures, the interface's sprites of `first` and the two
/// after it, and its alpha's.
fn set_images(cx: &mut UiCx<'_>, id: WindowId, b: WindowId, first: u32, alpha: u32) {
	let images: [SpriteRef; 3] = std::array::from_fn(|k| gui(cx, id).image(first + k as u32));
	let alpha = gui(cx, id).image(alpha);
	let button = cx.ui.windows.part_mut::<FlatButton>(b);
	button.images = images.map(Some);
	button.alpha = Some(alpha);
}

/// A box (left, top, right, bottom) holds (x, y).
fn within(rect: &[i32; 4], x: i32, y: i32) -> bool {
	x >= rect[0] && x <= rect[2] && y <= rect[3] && y >= rect[1]
}

fn as_rect(r: &[i32; 4]) -> UiRect {
	UiRect {
		left: r[0],
		top: r[1],
		right: r[2],
		bottom: r[3],
	}
}

/// Its `boxes`, by index: the map's 0; the panel's 1 or 2 by its command
/// buttons' layout (units_control, unchecked as the original adds it); the
/// turn window's 3; its multiplayer players' panel 4; and 5 [what: not
/// known].
fn gui_box(cx: &UiCx<'_>, id: WindowId, k: u32) -> [i32; 4] {
	gui(cx, id).boxes[k as usize]
}

fn panel_box(cx: &UiCx<'_>, id: WindowId) -> [i32; 4] {
	gui_box(cx, id, 1 + gui(cx, id).units_control as u32)
}

/// Even with the panel closed, a layout can request a command button
/// refresh in the low byte of its seventh word.
fn clear_panel(cx: &mut UiCx<'_>, id: WindowId) {
	let colour = clear_colour(cx, SurfaceAt::Form(id));
	let mut rect = as_rect(&panel_box(cx, id));
	GraphicWindow::fill_area(cx, id, &mut rect, colour);
	let mode = gui(cx, id).units_control as u32;
	let layout = &source_literals::INTERFACE_BOX_LAYOUT;
	if gui(cx, id).open != 0 || layout[(7 * (1 + mode) + 6) as usize] as u8 != 0 {
		GameInterface::determine_visible_buttons(cx, id);
	}
}

/// A hand cursor of the system's (0x7f89, and no image) made the arrow
/// (0x7f00) again, the players' panel drawn and the window blitted.
fn drop_hand_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	let window = cx.ui.windows.window(id);
	if window.cursor_handle.is_some()
		|| window.cursor_image.is_some()
		|| window.system_cursor != Window::HAND_CURSOR as u32
	{
		return;
	}
	Window::set_cursor(cx, id, Window::ARROW_CURSOR);
	GameInterface::draw_players_panel(cx, id);
	GraphicWindow::blit(cx, id);
}

/// What each of its mouse's slots does first: its tooltip hidden and its
/// timer reset.
fn quiet(cx: &mut UiCx<'_>, id: WindowId) {
	tooltip_hide(cx);
	reset_gui_timer(cx, id);
}

impl GameInterface {
	/// A button of the main screen's interface pressed (0x005577f0, C3X's
	/// Main_GUI_handle_button_press): below 0x2a a command button, whose
	/// command is issued (in a network game sent for the commands that need
	/// no tile); above, the interface's own (GameInterface::first_button on): the
	/// map's navigator, the diplomacy, espionage, palace, victory,
	/// and spaceship screens, the scenario introduction, the menu, the
	/// Civilopedia, the advisors, the navigator's cities and units and their
	/// modes, and the group's moves.
	pub fn button_press(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		let screen = cx.ui.console.id;
		if button < GameInterface::FIRST_BUTTON {
			tooltip_hide(cx);
			reset_gui_timer(cx, id);
			if !is_multiplayer(cx.gs) {
				let command = button_command(cx, id, button);
				Console::issue_command(cx, screen, command, None);
				return;
			}
			let Some(unit) = screen_unit(cx) else {
				return;
			};
			let command = button_command(cx, id, button);
			if ISSUED_ALIKE.contains(&command) {
				Console::issue_command(cx, screen, command, Some(unit));
				return;
			}
			let unit_id = cx.gs.units[unit].id;
			if command == 8 {
				if Console::confirm_disband(cx, screen, unit) != 0 {
					crate::net::senders::send_unit_action(cx, unit_id, command);
				}
			} else if command == UnitPrototype::BUILD_CITY_ACTION {
				crate::net::mp_queries::queue_build_city(cx);
			} else if command == 2 {
				crate::net::mp_screens::get_next_unit(cx);
			} else {
				crate::net::senders::send_unit_action(cx, unit_id, command);
			}
			return;
		}
		match button - GameInterface::FIRST_BUTTON {
			0 => {
				// Switch the minimap between geography and territory and offer
				// the other view on the button.
				let mut rect = as_rect(&gui(cx, id).navigator_rect);
				MiniMap::switch_mode(cx, id);
				MiniMap::redraw(cx, id, SurfaceAt::Form(id), &rect, 1);
				GraphicWindow::redraw_rect(cx, id, Some(&mut rect));
				let g = gui(cx, id);
				let first = g.navigator.shown == Some(g.navigator.territory.0);
				let b = g.map_button.id;
				let text = g.labels[usize::from(!first)];
				let tooltip = g.labels[if first { 8 } else { 9 }];
				FlatButton::set_text(cx, b, Some(text.view()));
				FlatButton::set_bubble_text(cx, b, Some(tooltip.view()));
				dispatch::redraw(cx, b);
			}
			1 => {
				let form = cx.ui.diplomacy_window.id;
				DiplomacyWindow::start_diplomacy(cx, form, -1, 0, -1, 1, 0, 0, None, None);
			}
			2 => {
				let espionage = cx.ui.espionage_window.id;
				EspionageWindow::open_on(cx, espionage, -1);
			}
			3 => {
				if cx.gs.scenario.game_setup.is_scenario == 0 {
					let view = cx.ui.palace_view.id;
					let player = cx.ui.screen_player();
					PalaceView::show(cx, view, player);
				}
			}
			4 => {
				let status = cx.ui.histograph_view.id;
				HistographView::show(cx, status);
			}
			5 => {
				let spaceship = cx.ui.spaceship_screen.id;
				SpaceShipView::update(cx, spaceship, 0);
			}
			6 => civ3_game::game_start::show_game_introduction(&mut cx.rules()),
			7 => {
				let menu = cx.ui.main_menu.id;
				MainMenu::show(cx, menu);
			}
			8 => {
				let civilopedia = cx.ui.civilopedia.id;
				Civilopedia::view_entry_by_key(
					cx,
					civilopedia,
					source_literals::STR_MENU_MAIN,
					true,
				);
			}
			9 => {
				// The advisors, modal; a key they ended with is posted to the
				// window again.
				let advisors = cx.ui.advisors.id;
				cx.ui.windows.part_mut::<AdvisorWindow>(advisors).key_after = 0;
				window_show(cx, advisors, 0);
				AdvisorWindow::refresh_shown(cx, advisors);
				crate::popup::popup_reset::close_popups(cx, false);
				dispatch::set_modal(cx, advisors, 0, None, None);
				let key = cx.ui.windows.part::<AdvisorWindow>(advisors).key_after as u32;
				if key != 0 {
					civ3_window::post_key_down(key);
					cx.ui.windows.part_mut::<AdvisorWindow>(advisors).key_after = 0;
				}
			}
			10 => {
				let mode = gui(cx, id).city_mode;
				Console::zoom_key(cx, screen, 1, mode);
			}
			11 => {
				let mode = gui(cx, id).city_mode;
				gui_mut(cx, id).city_mode = i32::from(mode == 0);
				let mode = gui(cx, id).city_mode;
				let b = gui(cx, id).navigator_buttons[1].id;
				set_images(
					cx,
					id,
					b,
					if mode != 0 { 27 } else { 23 },
					if mode != 0 { 30 } else { 26 },
				);
				let tooltip = gui(cx, id).labels[if mode != 0 { 0x17 } else { 0x16 }];
				FlatButton::set_bubble_text(cx, b, Some(tooltip.view()));
				dispatch::redraw(cx, b);
			}
			12 => {
				let mode = gui(cx, id).city_mode;
				Console::zoom_key(cx, screen, 0, mode);
			}
			13 => {
				let mode = gui(cx, id).unit_mode;
				Console::bracket_key(cx, screen, 1, mode);
			}
			14 => {
				let mode = gui(cx, id).unit_mode;
				gui_mut(cx, id).unit_mode = i32::from(mode == 0);
				let mode = gui(cx, id).unit_mode;
				let b = gui(cx, id).navigator_buttons[4].id;
				set_images(
					cx,
					id,
					b,
					if mode != 0 { 35 } else { 31 },
					if mode != 0 { 38 } else { 34 },
				);
				let tooltip = gui(cx, id).labels[if mode != 0 { 0x13 } else { 0x12 }];
				FlatButton::set_bubble_text(cx, b, Some(tooltip.view()));
				dispatch::redraw(cx, b);
			}
			15 => {
				let mode = gui(cx, id).unit_mode;
				Console::bracket_key(cx, screen, 0, mode);
			}
			16 | 17 => {
				// The group's move, of all its units or of those like the
				// unit only: the two buttons' pictures show which.
				let Some(unit) = screen_unit(cx) else {
					return;
				};
				let like = button - GameInterface::FIRST_BUTTON == 17;
				gui_mut(cx, id).like_units = i32::from(like);
				let g = gui(cx, id);
				let (group, same) = (g.navigator_buttons[6].id, g.navigator_buttons[7].id);
				let group_images: [SpriteRef; 3] =
					std::array::from_fn(|k| g.image(if like { 15 + k as u32 } else { 17 }));
				let group_alpha = g.image(18);
				let same_images: [SpriteRef; 3] =
					std::array::from_fn(|k| g.image(if like { 21 } else { 19 + k as u32 }));
				let same_alpha = g.image(22);
				let b = cx.ui.windows.part_mut::<FlatButton>(group);
				b.images = group_images.map(Some);
				b.alpha = Some(group_alpha);
				dispatch::redraw(cx, group);
				let b = cx.ui.windows.part_mut::<FlatButton>(same);
				b.images = same_images.map(Some);
				b.alpha = Some(same_alpha);
				dispatch::redraw(cx, same);
				Console::group_move(cx, screen, unit, u8::from(like));
			}
			_ => {}
		}
	}

	/// The group's moves' two buttons back to their own pictures, the like
	/// units' first, each refreshed (the group's a tail call), and the
	/// group's move of a type undone (-1).
	pub fn deactivate_stack_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		gui_mut(cx, id).like_units = -1;
		let g = gui(cx, id);
		let (group, same) = (g.navigator_buttons[6].id, g.navigator_buttons[7].id);
		set_images(cx, id, same, 19, 22);
		dispatch::redraw(cx, same);
		set_images(cx, id, group, 15, 18);
		dispatch::redraw(cx, group);
	}

	/// (0x00550930) The command of word `w` (its top four bits) and of bit
	/// index `k` in it, as its buttons are set up: 7 of word 0, 13 of word
	/// 1, 17 of words 2 and 4 and 5 of word 3, each its own bit but word 1's
	/// last three (0x8000, 0x100000 and 0x200000); 0 past them or for
	/// another word. Its callers count k up from 0.
	pub fn unit_action_flag(w: u32, k: i32) -> u32 {
		const SPECIAL_ACTION_BUTTONS: [u32; 13] = [
			UnitPrototype::LOAD_ACTION,
			UnitPrototype::UNLOAD_ACTION,
			UnitPrototype::AIRLIFT_ACTION,
			UnitPrototype::PILLAGE_ACTION,
			UnitPrototype::BOMBARD_ACTION,
			UnitPrototype::AIRDROP_ACTION,
			UnitPrototype::BUILD_ARMY_ACTION,
			UnitPrototype::HURRY_PRODUCTION_ACTION,
			UnitPrototype::UPGRADE_ACTION,
			UnitPrototype::RESCUE_CAPTIVE_ACTION,
			UnitPrototype::TELEPORT_ACTION,
			UnitPrototype::SACRIFICE_ACTION,
			UnitPrototype::SCIENTIFIC_GOLDEN_AGE_ACTION,
		];
		const COUNT: [u32; 5] = [7, 13, 17, 5, 17];
		if w > 4 || k as u32 >= COUNT[w as usize] {
			return 0;
		}
		if w == 1 {
			SPECIAL_ACTION_BUTTONS[k as usize]
		} else {
			w << 28 | 1u32 << k
		}
	}

	/// (0x005559e0) The tooltip of the command button of `slot`, in
	/// temp_str: its text (its text's index among the texts from 0x4258);
	/// the upgrade's with " ", a label (0xf7), " " and the name of the type
	/// the selected unit would upgrade to; a worker job's with " (", the
	/// turns the selected unit would take on it and "turn" or "turns"
	/// (labels 0xdb and 0xdc), and ")".
	pub fn button_text(cx: &mut UiCx<'_>, id: WindowId, slot: i32) -> Vec<u8> {
		let button = gui(cx, id).command_buttons[slot as usize].id;
		let (command, text) = {
			let cb = cx.ui.windows.part::<CommandButton>(button);
			(cb.command, cb.text)
		};
		let mut s = gui(cx, id).command_text(text).view().to_vec();
		let label = |cx: &UiCx<'_>, k: u32| label_at(cx, k * 4);
		let done = |cx: &mut UiCx<'_>, s: &[u8]| {
			cx.es.temp_str.assign(s);
			cx.es.temp_str.view().to_vec()
		};
		if command == UnitPrototype::UPGRADE_ACTION {
			s.push(b' ');
			s.extend_from_slice(&label(cx, 0xf7));
			s.push(b' ');
			let unit = screen_unit(cx).expect("the selected unit's buttons");
			let r#type = Unit::upgrade_type(cx.gs, unit);
			s.extend_from_slice(scenario::unit_type(cx.gs, r#type).name.view());
			return done(cx, &s);
		}
		// The worker jobs' commands, by the job their turns are of.
		const JOBS: [(u32, i32); 13] = [
			(0x20000020, 0),
			(0x20000040, 1),
			(0x20000010, 2),
			(0x20000004, 3),
			(0x20000008, 4),
			(0x20000200, 5),
			(0x20000080, 6),
			(0x20000100, 7),
			(0x20000400, 8),
			(0x20002000, 9),
			(0x20004000, 10),
			(0x20008000, 11),
			(0x20010000, 12),
		];
		let Some(&(_, job)) = JOBS.iter().find(|j| j.0 == command) else {
			return done(cx, &s);
		};
		s.extend_from_slice(b" (");
		let unit = screen_unit(cx).expect("the selected unit's buttons");
		let turns = Unit::job_turns_left(&mut cx.rules(), unit, job);
		s.extend_from_slice(&sprintf(b"%d", &[Arg::Int(turns as u32)]));
		s.extend_from_slice(&label(cx, if turns != 1 { 0xdc } else { 0xdb }));
		s.push(b')');
		done(cx, &s)
	}

	/// The command buttons set up for the selected unit (0x00550bb0, C3X's
	/// Main_GUI_set_up_unit_command_buttons): all 42 closed, then those of
	/// its type's commands that it can carry out now, in three rows of 14,
	/// each centred: the orders at the bottom, the special actions, workers'
	/// actions and air missions above, and with the preferences' bit
	/// 0x10000000 the automatic orders at the top; each with its command,
	/// text, pictures and tooltip, opened.
	pub fn determine_visible_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let buttons: [WindowId; 42] = std::array::from_fn(|k| gui(cx, id).command_buttons[k].id);
		for b in buttons {
			dispatch::hide(cx, b);
		}
		let Some(unit) = screen_unit(cx) else {
			return;
		};
		let r#type = cx.gs.units[unit].r#type;
		let actions = scenario::unit_type(cx.gs, r#type).actions;
		let word = |w: u32| actions[w as usize] & UnitPrototype::ACTION_BITS;
		// The unit's type has the command and the unit can carry it out now.
		let offered = |cx: &mut UiCx<'_>, command: u32| {
			let w = actions[(command >> 28) as usize];
			w & command & UnitPrototype::ACTION_BITS != 0
				&& Unit::can_perform_action(&mut cx.rules(), unit, command)
		};
		let all_orders = cx.gs.game.preferences & Game::ADVANCED_UNIT_ACTION_BUTTONS != 0;
		let mix = |bit: u32| all_orders && actions[UnitPrototype::ACTIONS_MIX as usize] & bit != 0;
		let can = |cx: &mut UiCx<'_>, command: u32| {
			Unit::can_perform_action(&mut cx.rules(), unit, command)
		};
		// The buttons go in three rows of 14, the bottom one's from 0x1c,
		// each row's centred; a command's text and pictures are by its index
		// among all 59 (CommandButton::text).
		let place = |cx: &mut UiCx<'_>, slot: i32, command: u32, index: u32| {
			let b = gui(cx, id).command_buttons[slot as usize].id;
			let images = {
				let g = gui(cx, id);
				[
					g.image(GameInterface::COMMAND_IMAGES + index),
					g.image(GameInterface::COMMAND_IMAGES + GameInterface::COMMAND_ROW + index),
					g.image(GameInterface::COMMAND_IMAGES + 2 * GameInterface::COMMAND_ROW + index),
				]
			};
			let alpha = gui(cx, id).image(GameInterface::ALPHA_IMAGE);
			let under = screen_surface(cx);
			let cb = cx.ui.windows.part_mut::<CommandButton>(b);
			cb.command = command;
			cb.text = (index + 6) as i32;
			cb.button.images = images.map(Some);
			cb.button.alpha = Some(alpha);
			cb.button.alpha_background = Some(under);
			let tip = GameInterface::button_text(cx, id, slot);
			FlatButton::set_bubble_text(cx, b, Some(&tip));
			cx.ui.windows.part_mut::<FlatButton>(b).tooltip_delay_ms = 0;
			dispatch::show(cx, b, 0);
		};
		let start = |n: i32, row: i32| {
			let at = (0xe - n) / 2 + row;
			if at < row + 1 { row } else { at }
		};
		// The enemy-only sentry button shares the bottom row with the basic orders.
		let mut n = 0;
		if word(UnitPrototype::ORDERS) != 0 {
			for k in 0..7 {
				if offered(cx, 1u32 << k) {
					n += 1;
				}
			}
		}
		if mix(1) && can(cx, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION) {
			n += 1;
		}
		let mut slot = start(n, 0x1c);
		if word(UnitPrototype::ORDERS) != 0 {
			for k in 0..7u32 {
				if offered(cx, 1u32 << k) {
					place(cx, slot, 1u32 << k, k);
					slot += 1;
				}
			}
		}
		if mix(1) && can(cx, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION) {
			place(cx, slot, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION, 42);
		}
		// The middle row: the special actions with the mix's automatic
		// bombard, the workers' actions, the air missions, and the mix's
		// automatic air bombing and its 0x2000.
		struct Group {
			word: u32,
			count: i32,
			index: u32,
		}
		let special = Group {
			word: UnitPrototype::SPECIAL_ACTIONS,
			count: 13,
			index: 7,
		};
		let workers = Group {
			word: UnitPrototype::WORKER_ACTIONS,
			count: 17,
			index: 20,
		};
		let air = Group {
			word: UnitPrototype::AIR_MISSIONS,
			count: 5,
			index: 37,
		};
		let mixed = Group {
			word: UnitPrototype::ACTIONS_MIX,
			count: 17,
			index: 42,
		};
		let count = |cx: &mut UiCx<'_>, g: &Group, left_out: fn(u32) -> bool| {
			let mut m = 0;
			if word(g.word) != 0 {
				for k in 0..g.count {
					let command = GameInterface::unit_action_flag(g.word, k);
					if !left_out(command) && offered(cx, command) {
						m += 1;
					}
				}
			}
			m
		};
		let place_group =
			|cx: &mut UiCx<'_>, g: &Group, left_out: fn(u32) -> bool, slot: &mut i32| {
				if word(g.word) == 0 {
					return;
				}
				for k in 0..g.count {
					let command = GameInterface::unit_action_flag(g.word, k);
					if !left_out(command) && offered(cx, command) {
						place(cx, *slot, command, g.index + k as u32);
						*slot += 1;
					}
				}
			};
		fn none_left_out(_: u32) -> bool {
			false
		}
		n = count(cx, &special, none_left_out);
		if mix(2) && can(cx, 0x40000002) {
			n += 1;
		}
		n += count(cx, &workers, none_left_out);
		n += count(cx, &air, none_left_out);
		if all_orders {
			if mix(0x1000) && can(cx, 0x40001000) {
				n += 1;
			}
			if mix(0x2000) && can(cx, 0x40002000) {
				n += 1;
			}
		}
		slot = start(n, 0xe);
		place_group(cx, &special, none_left_out, &mut slot);
		if mix(2) && can(cx, 0x40000002) {
			place(cx, slot, 0x40000002, 43);
			slot += 1;
		}
		place_group(cx, &workers, none_left_out, &mut slot);
		place_group(cx, &air, none_left_out, &mut slot);
		if !all_orders {
			return;
		}
		if mix(0x1000) && can(cx, 0x40001000) {
			place(cx, slot, 0x40001000, 54);
			slot += 1;
		}
		if mix(0x2000) && can(cx, 0x40002000) {
			place(cx, slot, 0x40002000, 55);
		}
		// The top row: the rest of the mix.
		fn placed(command: u32) -> bool {
			command == UnitPrototype::SENTRY_ENEMY_ONLY_ACTION
				|| command == 0x40000002
				|| command == 0x40001000
				|| command == 0x40002000
		}
		n = count(cx, &mixed, placed);
		slot = (0xe - n) / 2;
		if slot < 1 {
			slot = 0;
		}
		place_group(cx, &mixed, placed, &mut slot);
	}

	/// A click at (`x`, `y`) in the unit's status panel (0x00555f80, C3X's
	/// Main_GUI_handle_click_in_status_panel): in its upper half, on the
	/// selected unit's picture or one of the units it carries, that one
	/// woken and selected where it has moves left and is in no army; in its
	/// lower half, the box of the turn's end (drawn pressed) ends the turn
	/// where the turn waits for it or in a network game, and a click
	/// elsewhere centres the map on the selected unit.
	pub fn clicked_on_unit_info(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		// The tile's next unit's slot, which the walk of its units keeps
		// where the original's frame has it.
		let mut next = 0i32;
		let screen = cx.ui.console.id;
		let middle = |cx: &UiCx<'_>| {
			let g = gui(cx, id);
			(g.status_bottom - g.status_top) / 2 + g.status_top
		};
		if y > middle(cx) {
			// The end of the turn's box, at the panel's left in its lower
			// half.
			let (left, top) = (gui(cx, id).status_left, middle(cx));
			let in_box = x >= left && x <= left + 0x2f && y <= top + 0x1c && y >= top;
			let end_turn = |cx: &mut UiCx<'_>, sent: bool| {
				if gui(cx, id).open != 0 {
					let (picture, alpha) = (gui(cx, id).image(41), gui(cx, id).image(44));
					let under = screen_surface(cx);
					let (sx, sy) = (gui(cx, id).status_left, middle(cx));
					draw_for_hud(cx, picture, alpha, under, SurfaceAt::Form(id), sx, sy);
				}
				Console::set_active_unit(cx, screen, None, 0);
				if sent || is_multiplayer(cx.gs) {
					crate::net::senders::send_end_turn(cx);
				} else {
					cx.ui.windows.part_mut::<Console>(screen).turn_waiting = 0;
				}
			};
			if let Some(unit) = screen_unit(cx) {
				if in_box {
					end_turn(cx, false);
				} else {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					Console::center_on(cx, screen, ux, uy, 0, 0);
				}
				return;
			}
			let waiting = cx.ui.windows.part::<Console>(screen).turn_waiting != 0;
			if gui(cx, id).end_turn_prompt_active != 0 && waiting {
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !0x0c;
				}
				if cx.gs.game.debug_bits & 2 == 2 {
					end_turn(cx, false);
					return;
				}
			}
			if waiting && in_box {
				end_turn(cx, false);
				return;
			}
			if is_multiplayer(cx.gs) && in_box {
				end_turn(cx, true);
			}
			return;
		}
		// The upper half: the unit's picture and the units it carries, side
		// by side, whose click selects the one under it.
		let Some(unit) = screen_unit(cx) else {
			return;
		};
		let screen_player = cx.ui.screen_player();
		let r#type = cx.gs.units[unit].r#type;
		let icon =
			civ3_game::unit::unit_screens::icon_index(&mut cx.rules(), r#type, screen_player, 0);
		let left = gui(cx, id).status_left + 0x1b;
		let sprite = unit_icon(cx, icon);
		let height = cx.es.sprites[sprite].height;
		let g = gui(cx, id);
		let top = (g.status_bottom - g.status_top) / 4 - height / 2 - 0x14 + g.status_top;
		let right = g.status_right - 0x1b;
		if x < left || x > right || y > height + top - 0xb || y < top {
			return;
		}
		let width = cx.es.sprites[sprite].width;
		let carried = |cx: &UiCx<'_>| Unit::current_cargo(cx.gs, unit);
		let shown = carried(cx) + 1;
		let span = right - left;
		let mut step = width;
		if shown > 1 && shown * width > span {
			let fit = civ3_base::x86::checked_div(
				span - width,
				shown - 1,
				"GameInterface::clicked_on_unit_info",
			);
			step = fit.min(width).max(1);
		}
		let mut k =
			civ3_base::x86::checked_div(x - left, step, "GameInterface::clicked_on_unit_info");
		if k == carried(cx) + 1 {
			k -= 1;
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(ux, uy) {
			return;
		}
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(uy as u32)
			.wrapping_add(((ux as u32) & 0xffff) >> 1)
			& 0xffff;
		let tile = map.tile(cx.gs, index as i32);
		let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
		while unit_id != -1 {
			let v = find_unit(cx.gs, unit_id);
			let listed = v.filter(|&v| {
				cx.gs.units[v].id == cx.gs.units[unit].id
					|| cx.gs.units[v].container == cx.gs.units[unit].id
			});
			if let Some(v) = listed {
				let was = k;
				k -= 1;
				if was == 0 {
					let left_moves = Unit::max_move_points(cx.gs, v) - cx.gs.units[v].moves_used;
					if left_moves > 0 && Unit::containing_army(cx.gs, v).is_none() {
						Unit::wake(&mut cx.rules(), v);
						Console::set_active_unit(cx, screen, Some(v), 0);
					}
					dispatch::redraw(cx, id);
					return;
				}
			}
			unit_id = Stack { next: &mut next }.after(cx.gs);
		}
	}

	/// (0x00553830) The selected unit and the units it carries in a row on
	/// its status panel, from 0x2a in from its left to 0x2a short of its
	/// right, by the selected unit's icon (its height centring the row on
	/// the panel's upper quarter), squeezed together (each at least a pixel)
	/// where they do not fit: each in the screen player's colours, the one
	/// the picture shows framed (the selected unit, unless its picture's
	/// unit was kept); with the row's backing drawn at the screen's bottom
	/// right first.
	pub fn draw_cargo(cx: &mut UiCx<'_>, id: WindowId) {
		// The tile's next unit's slot and the colours, where the original's
		// frame has them, as their addresses are passed on.
		let mut next = 0i32;
		let mut colours = [0u8; 512];
		let unit = screen_unit(cx).expect("the selected unit's passengers");
		if gui(cx, id).picture_unit == -1 {
			gui_mut(cx, id).picture_unit = cx.gs.units[unit].id;
		}
		let icon_of = |cx: &mut UiCx<'_>, unit_ref: UnitRef, owner: i32| {
			let r#type = cx.gs.units[unit_ref].r#type;
			let k = civ3_game::unit::unit_screens::icon_index(&mut cx.rules(), r#type, owner, 0);
			unit_icon(cx, k)
		};
		let screen_player = cx.ui.screen_player();
		let own = icon_of(cx, unit, screen_player);
		let mut x = gui(cx, id).status_left + 0x2a;
		let right = gui(cx, id).status_right - 0x2a;
		let g = gui(cx, id);
		let top = (g.status_bottom - g.status_top) / 4 - cx.es.sprites[own].height / 2 - 0x14
			+ g.status_top;
		let surface = SurfaceAt::Form(id);
		let (backing, alpha) = (gui(cx, id).image(58), gui(cx, id).image(59));
		let under = screen_surface(cx);
		let (screen_width, screen_height) =
			(cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		draw_for_hud(
			cx,
			backing,
			alpha,
			under,
			surface,
			(screen_width as u32 - 0x126) as i32,
			(screen_height as u32 - 0x11f) as i32,
		);
		let span = right - x;
		let w = cx.es.sprites[own].width;
		let shown = Unit::current_cargo(cx.gs, unit) + 1;
		let mut step = w;
		if shown > 1 && shown * w > span {
			step = clamp_int((span - w) / (shown - 1), 1, w);
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(ux, uy) {
			return;
		}
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(uy as u32)
			.wrapping_add(((ux as u32) & 0xffff) >> 1)
			& 0xffff;
		let tile = map.tile(cx.gs, index as i32);
		let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
		while unit_id != -1 {
			if let Some(other_unit) = find_unit(cx.gs, unit_id)
				&& (cx.gs.units[other_unit].id == cx.gs.units[unit].id
					|| cx.gs.units[other_unit].container == cx.gs.units[unit].id)
			{
				let owner = cx.gs.units[other_unit].owner;
				let sprite = icon_of(cx, other_unit, owner);
				let colour = cx.gs.players[screen_player as usize].colour;
				// The scenario's art loads every colour's scheme before a
				// turn, and each unit icon has its palette, so the checks
				// of the scheme and of the icon's palette, which the
				// original lacks, never skip a copy.
				let scheme = cx.es.unit_art.palettes[colour as usize];
				if let Some(scheme) = scheme
					&& let Some(jgl) = cx.es.palettes[scheme].jgl_palette
				{
					cx.es.jgl_state.palettes[jgl].get_entries(&mut colours, 0, 0x40);
				}
				if let Some(jgl) = cx.es.sprites[sprite].jgl_sprite {
					let palette = cx.es.jgl_state.sprites[jgl].palette();
					if let Some(palette) = palette {
						cx.es.jgl_state.palettes[palette].set_entries(&colours, 0, 0x40);
					}
				}
				draw(cx, sprite, surface, x, top);
				if cx.gs.units[other_unit].id == gui(cx, id).picture_unit {
					let (mw, mh) = (cx.es.sprites[own].width, cx.es.sprites[own].height);
					cx.with_surface(surface, |calls, s| {
						s.draw_box(
							civ3_engine::pcx::BufferOwner::es(calls),
							x as u32,
							top as u32,
							(x + mw - 1) as u32,
							(top + mh - 1) as u32,
							0x8000001f,
							0x8000001f,
						)
					});
				}
				x += step;
			}
			unit_id = Stack { next: &mut next }.after(cx.gs);
		}
	}

	/// (0x00554280) The selected unit's picture on its status panel, in a
	/// box from the panel's left to 0x1b short of its right, from 0xb under
	/// its middle to 0x1b and twice the 12-point font's baseline height
	/// above its bottom: `unit` drawn still where its animation holds its
	/// art, else the selected unit's icon centred in the box; after the
	/// units it carries (GameInterface::draw_cargo), where it carries any.
	pub fn draw_interface_unit(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		let selected = screen_unit(cx).expect("the selected unit's picture");
		if Unit::current_cargo(cx.gs, selected) as u32 != 0 {
			GameInterface::draw_cargo(cx, id);
		}
		let g = gui(cx, id);
		let (left, top) = (g.status_left, g.status_top);
		let right = g.status_right - 0x1b;
		let middle = (g.status_bottom - top) / 2 + top + 0xb;
		let font = g.font_12.expect("the 12-point font, which the start opens");
		let bottom = g.status_bottom - 2 * cx.es.fonts[font].baseline_height - 0x1b;
		// The box, where the original's frame has it, as its address is
		// passed on.
		let rect = UiRect {
			left,
			top: middle,
			right,
			bottom,
		};
		let surface = SurfaceAt::Form(id);
		if cx.gs.units[unit].animation.holds_art != 0 {
			// Its sprite, which nothing reads.
			cx.gs.units[unit].animation.player.current_sprite();
			crate::map::unit_draw::unit_draw_on_interface(cx, unit, surface, &rect);
			return;
		}
		let screen_player = cx.ui.screen_player();
		let r#type = cx.gs.units[selected].r#type;
		let icon =
			civ3_game::unit::unit_screens::icon_index(&mut cx.rules(), r#type, screen_player, 0);
		let sprite = unit_icon(cx, icon);
		let s = &cx.es.sprites[sprite];
		let x = (right - left) / 2 - s.origin_x - s.trimmed_width / 2 + left;
		let y = (bottom - middle) / 2 - s.origin_y - s.trimmed_height / 2 + middle;
		draw(cx, sprite, surface, x, y);
	}

	/// (0x005543b0) A unit's strengths as the status panel shows them: its
	/// attack, its type's bombard in brackets where it has one, a dot and
	/// its defence; and but for an immobile unit a dot, its moves left (0 to
	/// 9999 points, rounded up to whole moves) and its whole moves.
	pub fn calculate_combat_info(cx: &UiCx<'_>, unit: UnitRef) -> Vec<u8> {
		let attack = Unit::attack_strength(cx.gs, unit);
		let bombard = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_strength;
		let defence = Unit::defence_strength(cx.gs, unit);
		let number = |v: i32| sprintf(b"%d", &[Arg::Int(v as u32)]);
		let mut s = number(attack);
		if bombard > 0 {
			s.push(b'(');
			s.extend_from_slice(&number(bombard));
			s.push(b')');
		}
		s.push(b'.');
		s.extend_from_slice(&number(defence));
		if !Unit::has_ability(cx.gs, unit, UnitPrototype::IMMOBILE as i32) {
			let used = cx.gs.units[unit].moves_used;
			let left = (Unit::max_move_points(cx.gs, unit) - used).clamp(0, 9999);
			// A move's points (the rules' road movement rate), by which the
			// original's idiv traps.
			let rate = cx.gs.scenario.rules.road_movement_rate;
			let whole = |points: i32| {
				civ3_base::x86::checked_div(points, rate, "GameInterface::calculate_combat_info")
			};
			s.push(b'.');
			s.extend_from_slice(&number(whole(rate - 1 + left)));
			s.push(b'/');
			s.extend_from_slice(&number(whole(Unit::max_move_points(cx.gs, unit))));
		}
		s
	}
}

/// The units' icon of `index` (unit_icons, an array of the heap).
fn unit_icon(cx: &UiCx<'_>, index: i32) -> SpriteRef {
	cx.ui
		.unit_icons
		.as_ref()
		.expect("the units' icons, which the art loads")[index as u32 as usize]
}

/// The temporary string's text (temp_str), as the drawing calls are given
/// it.
fn temp(cx: &UiCx<'_>) -> Vec<u8> {
	cx.es.temp_str.view().to_vec()
}

fn temp_clear(cx: &mut UiCx<'_>) {
	cx.es.temp_str.chars[0] = 0;
}

fn temp_append(cx: &mut UiCx<'_>, text: &[u8]) {
	cx.es.temp_str.append(text);
}

/// A number appended to the temporary string, in decimal.
fn temp_number(cx: &mut UiCx<'_>, v: i32) {
	let digits = sprintf(b"%d", &[Arg::Int(v as u32)]);
	temp_append(cx, &digits);
}

fn temp_width(cx: &mut UiCx<'_>, at: SurfaceAt) -> i32 {
	let text = temp(cx);
	text_width(cx, at, &text)
}

/// The advisor's picture by its mood and the screen player's era
/// (advisor_sprites, the advisors' screen's).
fn advisor_picture(cx: &UiCx<'_>, id: WindowId) -> SpriteRef {
	let g = gui(cx, id);
	let era = cx.gs.players[cx.ui.screen_player() as usize].era as u32;
	let index = (g.notice_mood as u32).wrapping_add(
		(era.wrapping_add((g.notice_advisor as u32).wrapping_mul(4))).wrapping_mul(4),
	);
	cx.ui
		.windows
		.part::<AdvisorWindow>(cx.ui.advisors.id)
		.advisor_pictures[index as usize]
		.0
}

impl GameInterface {
	/// `Interface::drawAdvisorMessage` also paints the multiplayer scoreboard.
	/// (0x00552340) Its multiplayer players' panel: the box cleared; with
	/// the notice shown and its advisor one of six, the advisor's picture by
	/// the screen player's era and its mood. In a network or hotseat game,
	/// once it is open: the panel's corner from the main screen's surface
	/// and its frame; its rows (a row of each of players 1 to 8 in the game,
	/// in their colours) or the screen player's alone; then the turn's
	/// progress bar and, but in hotseat, the game's clock (or, while a
	/// diplomacy waits, its label) in its box. A row: its score
	/// right-aligned, marked ready (picture 241) by the game's kind
	/// (mp_game_type) and the player's state; its number, leader and
	/// civilization, cut to fit before the score with "...)", in red where
	/// the player is dropped; and its mark (picture 242) where
	/// mp_player_marks has the player's.
	pub fn draw_players_panel(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let screen = screen_surface(cx);
		let player_list =
			|cx: &UiCx<'_>, k: u32| gui(cx, id).image(GameInterface::PLAYER_LIST_IMAGES + k);
		let players_panel = gui(cx, id).boxes[4];
		let colour = clear_colour(cx, surface);
		GraphicWindow::fill_area(cx, id, &mut as_rect(&players_panel), colour);
		let font = font_get(cx, 0xc, 0);
		set_font(cx, surface, font, None, None);
		let g = gui(cx, id);
		if g.open != 0 && g.notice_shown != 0 && g.notice_advisor < 6 {
			let picture = advisor_picture(cx, id);
			draw(cx, picture, surface, 0x352, 0);
		}
		let (x, y) = (players_panel[0], players_panel[1]);
		// The left of the score's text, which a row's name must stop short
		// of; the original's register keeps it from row to row.
		let mut name_end = x + 0xdb;
		if !is_multiplayer(cx.gs) && cx.gs.game.is_offline_mp == 0 {
			return;
		}
		if gui(cx, id).open == 0 {
			return;
		}
		let corner = Clip {
			left: x + 0x11e,
			top: y,
			right: x + 0x146,
			bottom: y + 0x28,
		};
		cx.with_surfaces(screen, surface, |calls, from, onto| {
			from.copy_same_rect(
				civ3_engine::pcx::BufferOwner::es(calls),
				Some(onto),
				Some(&corner),
			)
		});
		let frame = player_list(cx, 0);
		draw(cx, frame, surface, x, y);
		// A row's score right-aligned at its right, ready (picture 241 to
		// its right) or not, and where its name ends.
		let score = |cx: &mut UiCx<'_>,
		             player: i32,
		             row_y: i32,
		             ready: bool,
		             mark_y: i32,
		             name_end: &mut i32| {
			let right = if ready { x + 0xdd } else { x + 0xf8 };
			if ready {
				let mark = player_list(cx, 1);
				draw(cx, mark, surface, x + 0xe0, mark_y);
			}
			// A score truncated as _ftol does it.
			let score = ftol(f64::from(cx.gs.players[player as usize].score.get()));
			if let Some(phone) = &mut cx.ui.phone {
				let row = &mut phone.players.rows[player as usize];
				row.score = score;
				row.moving = ready;
			}
			temp_number(cx, score);
			let text = temp(cx);
			Buffer::draw_text_right(
				cx,
				surface,
				&text,
				right as u32,
				row_y as u32,
				text.len() as i32,
			);
			*name_end = x - temp_width(cx, surface) + if ready { 0xdb } else { 0xf6 };
		};
		// "<n>. <leader> (<civilization>)", cut to end before the score with
		// "...)" in place of its last characters.
		let name = |cx: &mut UiCx<'_>, k: i32, player: i32, name_end: i32| {
			temp_clear(cx);
			temp_number(cx, k);
			temp_append(cx, source_literals::STR_DOT_SPACE);
			let leader = Leader::leader_name(&mut cx.rules(), player);
			temp_append(cx, &leader);
			temp_append(cx, source_literals::STR_SPACE_OPEN_PAREN);
			let noun = Leader::civ_noun(&mut cx.rules(), player);
			if let Some(phone) = &mut cx.ui.phone {
				let row = &mut phone.players.rows[player as usize];
				row.name = crate::labels::text(&leader);
				row.civ = crate::labels::text(&noun);
			}
			temp_append(cx, &noun);
			temp_append(cx, literals::STR_CLOSE_PAREN.get());
			let room = name_end - x - 0x2e;
			if temp_width(cx, surface) <= room {
				return;
			}
			let cut = source_literals::STR_ELLIPSIS_CLOSE_PAREN;
			// The cut's place, `back` bytes before the text's end. The
			// score's width leaves a room of more than 0x7d pixels, which
			// "...)" alone never fills, so the cut stops before the text's
			// start.
			let cut_at = |cx: &mut UiCx<'_>, back: usize| {
				let at = cx.es.temp_str.size() - back;
				civ3_base::text::cstr::copy(&mut cx.es.temp_str.chars[at..], cut);
			};
			cut_at(cx, 1);
			while temp_width(cx, surface) > room {
				cut_at(cx, 5);
			}
		};
		let in_game = |cx: &UiCx<'_>, player: i32| {
			cx.gs.game.active_players & (1u32 << (cx.gs.players[player as usize].id as u32 & 31))
				!= 0
		};
		// The player's mark where mp_player_marks has it: its place among
		// the players in the game, from 1, of players 1 to 8.
		let mark = |cx: &mut UiCx<'_>, k: i32, row_y: i32| {
			let mut n = 1usize;
			for i in 0..8 {
				if !in_game(cx, i + 1) {
					continue;
				}
				if k == i + 1 {
					if cx.gs.mp_peer.player_marks[n] != 0 {
						let sprite = player_list(cx, 2);
						draw(cx, sprite, surface, x + 0x102, row_y);
					}
					return;
				}
				n += 1;
			}
		};
		let human = |cx: &UiCx<'_>, player: i32| {
			cx.gs.game.human_players & (1u32 << (cx.gs.players[player as usize].id as u32 & 31))
				!= 0
		};
		let kind = civ3_game::interface::Network::game_type(cx.ui);
		let waiting = cx.gs.mp_peer.waiting != 0;
		let bar_y = y + 5;
		let screen_player = cx.ui.screen_player();
		if gui(cx, id).players_expanded != 0 {
			let mut row_y = y + 5;
			let mut row = 0usize;
			for k in 1..=8 {
				if !in_game(cx, k) {
					continue;
				}
				if k != 1 {
					cx.with_surfaces(screen, surface, |calls, from, onto| {
						from.copy_same_area(
							civ3_engine::pcx::BufferOwner::es(calls),
							Some(onto),
							(x + 8) as u32,
							(row_y - 5) as u32,
							0x111,
							0x18,
						)
					});
					let divider = player_list(cx, 11);
					draw(cx, divider, surface, x + 8, row_y - 5);
				}
				let colour = Leader::color(&mut cx.rules(), k);
				if let Some(phone) = &mut cx.ui.phone {
					phone.players.rows[k as usize].colour = colour as u16;
				}
				let mut row_box = as_rect(&gui(cx, id).player_color_boxes[row]);
				GraphicWindow::fill_area(cx, id, &mut row_box, colour);
				let plain = |cx: &mut UiCx<'_>, name_end: &mut i32| {
					temp_clear(cx);
					score(cx, k, row_y, false, 0, name_end);
				};
				let ready = |cx: &mut UiCx<'_>, name_end: &mut i32| {
					temp_clear(cx);
					score(cx, k, row_y, true, row_y + 1, name_end);
				};
				match kind {
					1 => {
						let turn = cx.gs.mp_peer.turn_player == k;
						if turn && !waiting {
							if human(cx, k) {
								ready(cx, &mut name_end)
							} else {
								plain(cx, &mut name_end)
							}
						} else if !waiting || human(cx, k) {
							plain(cx, &mut name_end);
						} else {
							ready(cx, &mut name_end);
						}
					}
					0 => {
						let done = cx.gs.mp_peer.turn_done[k as usize] != 0;
						if (!done && human(cx, k) && !waiting) || (waiting && !human(cx, k)) {
							ready(cx, &mut name_end);
						} else {
							plain(cx, &mut name_end);
						}
					}
					3 | 4 => {
						if k == screen_player {
							ready(cx, &mut name_end)
						} else {
							plain(cx, &mut name_end)
						}
					}
					2 => plain(cx, &mut name_end),
					_ => {}
				}
				name(cx, k, k, name_end);
				let dropped = cx.gs.mp_peer.dropped[k as usize] != 0;
				set_style0(
					cx,
					surface,
					if dropped { 0x80007c00 } else { 0x80000000 },
					0xffffffff,
				);
				let text = temp(cx);
				Buffer::draw_text(
					cx,
					surface,
					&text,
					(x + 0x2e) as u32,
					row_y as u32,
					text.len() as i32,
				);
				temp_clear(cx);
				set_style0(cx, surface, 0x80000000, 0xffffffff);
				mark(cx, k, row_y);
				row += 1;
				row_y += 0x1c;
			}
			let hovered = gui(cx, id).toggle_hovered != 0;
			let (sprite, mask) = (
				player_list(cx, if hovered { 4 } else { 3 }),
				player_list(cx, 9),
			);
			draw_masked(cx, sprite, mask, surface, x + 0x11e, y);
		} else {
			let colour = Leader::color(&mut cx.rules(), screen_player);
			let mut row_box = as_rect(&gui(cx, id).player_color_boxes[0]);
			GraphicWindow::fill_area(cx, id, &mut row_box, colour);
			let row_y = y + 5;
			let plain = |cx: &mut UiCx<'_>, name_end: &mut i32| {
				temp_clear(cx);
				score(cx, screen_player, row_y, false, 0, name_end);
			};
			let ready = |cx: &mut UiCx<'_>, name_end: &mut i32| {
				temp_clear(cx);
				score(cx, screen_player, row_y, true, y + 6, name_end);
			};
			match kind {
				1 => {
					if cx.gs.mp_peer.turn_begun != 0 {
						ready(cx, &mut name_end)
					} else {
						plain(cx, &mut name_end)
					}
				}
				0 => {
					if cx.gs.mp_peer.turn_done[screen_player as usize] != 0 {
						plain(cx, &mut name_end)
					} else {
						ready(cx, &mut name_end)
					}
				}
				3 | 4 => ready(cx, &mut name_end),
				2 => plain(cx, &mut name_end),
				_ => {}
			}
			name(cx, screen_player, screen_player, name_end);
			let text = temp(cx);
			Buffer::draw_text(
				cx,
				surface,
				&text,
				(x + 0x2e) as u32,
				row_y as u32,
				text.len() as i32,
			);
			temp_clear(cx);
			mark(cx, screen_player, row_y);
			let hovered = gui(cx, id).toggle_hovered != 0;
			let (sprite, mask) = (
				player_list(cx, if hovered { 7 } else { 6 }),
				player_list(cx, 10),
			);
			draw_masked(cx, sprite, mask, surface, x + 0x11e, y);
		}
		// The bar: the progress's share of 48 pixels, none where it has no
		// span.
		let mp = &cx.gs.mp_peer;
		let span = mp.progress_to - mp.progress_from;
		let mut bar = ftol(if span != 0 {
			f64::from(mp.turn_slice - mp.progress_from) / f64::from(span) * 48.0
		} else {
			0.0
		});
		if bar > 0x30 {
			bar = 0x30;
		}
		if let Some(phone) = &mut cx.ui.phone {
			phone.players.progress = bar.clamp(0, 48);
		}
		let divider = gui(cx, id).player_list_divider.0;
		for i in 0..bar {
			draw(cx, divider, surface, x + 0x151 + i, bar_y);
		}
		if cx.gs.game.is_offline_mp != 0 {
			return;
		}
		temp_clear(cx);
		if cx.gs.mp_peer.paused != 0 {
			let text = label_at(cx, 0x88);
			temp_append(cx, &text);
		} else {
			let mp = &mut cx.gs.mp_peer;
			if mp.clock_started != 0 {
				mp.clock += milliseconds().wrapping_sub(mp.clock_started) as i32;
				mp.clock_started = milliseconds();
			}
			let total = mp.clock / 1000;
			let (seconds, hours, minutes) = (total % 60, total / 60 / 60, total / 60 % 60);
			if hours != 0 || minutes != 0 {
				if hours != 0 {
					temp_number(cx, hours);
					temp_append(cx, crate::source_literals::STR_COLON_SHORT);
				}
				if minutes < 10 && hours > 0 {
					temp_number(cx, 0);
				}
				temp_number(cx, minutes);
			}
			temp_append(cx, crate::source_literals::STR_COLON_SHORT);
			if seconds < 10 {
				temp_number(cx, 0);
			}
			temp_number(cx, seconds);
		}
		let font = font_get(cx, 0xa, 0);
		set_font(cx, surface, font, None, None);
		let mut rect = as_rect(&gui(cx, id).multiplayer_clock_box);
		let text = temp(cx);
		if let Some(phone) = &mut cx.ui.phone {
			phone.players.clock = crate::labels::text(&text);
		}
		Buffer::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
	}

	/// (0x00554860) The status panel's unit and turn box: the panel (from
	/// 10 above its top) cleared; with the interface open, its frame
	/// (picture 54, its alpha 55), the buttons (GameInterface::check_for_new_buttons) and
	/// the global warming's picture (237 to 239 by its level). With a unit
	/// selected, the unit's picture (GameInterface::draw_interface_unit) of the unit
	/// the picture is of (picture_unit, else the selected one), and its
	/// lines in the 12-point font: its name (its own, else its type's) with
	/// its nation's formal name in brackets where it is not its owner's; its
	/// experience, with "*" where it made a leader and "!!!" where it holds
	/// a captive, where it has an attack or a defence; its strengths
	/// (GameInterface::calculate_combat_info); and the city or terrain (or landmark) of
	/// its tile on the map; and the box's picture 39. Without one, the end
	/// of the turn's line: "Please wait..." (picture 39), or where the turn
	/// waits for its end (the game's debug bit 2, or in a network game its
	/// player's turn not ended) the prompt (picture 41, the first three
	/// times with sound 0x1b), off while the selected unit's blink is
	/// (picture 40). Then the date alone where no person plays, else the
	/// screen player's nation, government and rates, the date and its gold
	/// and income, and its golden age or war-time and research (cut to 0xd2
	/// pixels with "..."); and with the turns left of the game's limit 1 to
	/// 20, "Turns Left:" and them on the map's box.
	pub fn draw_leader_and_unit_info(cx: &mut UiCx<'_>, id: WindowId) {
		// Reflow the actual status lines on phones, including scenario names,
		// modifiers, and translated turn counts, without querying the rules twice.
		if let Some(phone) = &mut cx.ui.phone {
			phone.status.clear();
		}
		let surface = SurfaceAt::Form(id);
		let part = screen_surface(cx);
		let fill = |cx: &mut UiCx<'_>, l: i32, t: i32, r: i32, b: i32| {
			let mut rect = UiRect {
				left: l,
				top: t,
				right: r,
				bottom: b,
			};
			let colour = clear_colour(cx, surface);
			GraphicWindow::fill_area(cx, id, &mut rect, colour);
		};
		// The surface's font set, and its baseline's height.
		let font = |cx: &mut UiCx<'_>, f: Option<FontRef>| {
			set_font(cx, surface, f, None, None);
			cx.es.fonts[f.expect("the interface's fonts, which its start opens")].baseline_height
		};
		let middle = |cx: &UiCx<'_>| {
			let g = gui(cx, id);
			(g.status_bottom - g.status_top) / 2 + g.status_top
		};
		let hud = |cx: &mut UiCx<'_>, k: u32| {
			let (picture, alpha) = (gui(cx, id).image(k), gui(cx, id).image(k + 3));
			let (left, top) = (gui(cx, id).status_left, middle(cx));
			draw_for_hud(cx, picture, alpha, part, surface, left, top);
		};
		let right_in = |cx: &mut UiCx<'_>, y: i32| {
			let text = temp(cx);
			if let Some(phone) = &mut cx.ui.phone {
				phone.status.unit.push(crate::labels::text(&text));
				// The portrait is sampled separately. Long names would otherwise
				// be baked into the right edge of the unit's animation.
				return;
			}
			let left = gui(cx, id).status_left;
			Buffer::draw_text_right_in_width(
				cx,
				surface,
				&text,
				(left + 0x1b) as u32,
				y as u32,
				0xe6,
				text.len() as i32,
			);
		};
		let centred = |cx: &mut UiCx<'_>, y: i32| {
			let text = temp(cx);
			if let Some(phone) = &mut cx.ui.phone {
				phone.status.empire.push(crate::labels::text(&text));
			}
			let left = gui(cx, id).status_left;
			Buffer::draw_text_centered(
				cx,
				surface,
				&text,
				(left + 0x20) as u32,
				y as u32,
				0xf0,
				text.len() as i32,
			);
		};
		let g = gui(cx, id);
		let (left, top, right, bottom) =
			(g.status_left, g.status_top, g.status_right, g.status_bottom);
		fill(cx, left, top - 10, right, bottom);
		let mut unit = screen_unit(cx);
		let picture_unit = gui(cx, id).picture_unit;
		if picture_unit != -1 {
			unit = find_unit(cx.gs, picture_unit);
		}
		if gui(cx, id).open != 0 {
			let middle_y = middle(cx);
			let (frame, alpha) = (gui(cx, id).image(54), gui(cx, id).image(55));
			draw_for_hud(cx, frame, alpha, part, surface, left, middle_y);
			GameInterface::check_for_new_buttons(cx, id);
			let warming = cx.gs.game.warming_level;
			if (1..=3).contains(&warming) {
				let picture = gui(cx, id).image((236 + warming) as u32);
				draw(cx, picture, surface, left + 0x25, middle_y + 0xe);
			}
			let font_12 = gui(cx, id).font_12;
			let mut height = font(cx, font_12);
			set_style0(cx, surface, 0x80000000, 0xffffffff);
			let y = middle_y + 0x1b;
			let me = cx.ui.screen_player();
			if let Some(selected) = screen_unit(cx) {
				let unit = unit.expect("the unit the picture is of");
				GameInterface::draw_interface_unit(cx, id, unit);
				temp_clear(cx);
				let mut lines = 0;
				let r#type = cx.gs.units[unit].r#type;
				let name = if cx.gs.units[unit].name.chars[0] != 0 {
					cx.gs.units[unit].name.view().to_vec()
				} else {
					scenario::unit_type(cx.gs, r#type).name.view().to_vec()
				};
				temp_append(cx, &name);
				let owner = cx.gs.units[unit].owner;
				let race = cx.gs.units[unit].race;
				if cx.gs.players[owner as usize].race != race {
					temp_append(cx, literals::STR_SPACE.get());
					temp_append(cx, literals::STR_OPEN_PAREN.get());
					let p = scenario::civilization(cx.gs, race).player(cx.gs) as u32;
					let formal = Leader::civ_formal_name(&mut cx.rules(), p as i32);
					temp_append(cx, &formal);
					temp_append(cx, literals::STR_CLOSE_PAREN.get());
				}
				right_in(cx, y - 7);
				if Unit::attack_strength(cx.gs, selected) > 0
					|| Unit::defence_strength(cx.gs, selected) > 0
				{
					temp_clear(cx);
					lines = 1;
					let experience = cx.gs.units[unit].experience;
					let name = scenario::record(cx.gs.scenario.experience.as_deref(), experience)
						.name
						.view()
						.to_vec();
					temp_append(cx, &name);
					if cx.gs.units[unit].status & Unit::MADE_LEADER == Unit::MADE_LEADER {
						temp_append(cx, crate::source_literals::STR_STAR.get());
					}
					if cx.gs.units[unit].princess_race != -1 {
						temp_append(cx, source_literals::STR_CAPTIVE);
					}
					right_in(cx, y - 1 + height);
				}
				let strengths = GameInterface::calculate_combat_info(cx, unit);
				cx.es.temp_str.chars[0] = 0;
				civ3_base::text::cstr::copy(&mut cx.es.temp_str.chars, &strengths);
				height += 6;
				right_in(cx, height * (lines + 1) + y - 7);
				let cur = screen_unit(cx).expect("the selected unit");
				let (cur_x, cur_y) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
				if cx.gs.scenario.map.in_bounds(cur_x, cur_y) {
					temp_clear(cx);
					lines += 2;
					if let Some(city) = civ3_game::map::map::city_at(cx.gs, cur_x, cur_y) {
						let name = cx.gs.cities[city].name.view().to_vec();
						temp_append(cx, &name);
					} else {
						let map = &cx.gs.scenario.map;
						let index = (((map.width >> 1) * cur_y) as u32)
							.wrapping_add(((cur_x as u32) & 0xffff) >> 1)
							& 0xffff;
						let tile = map.tile(cx.gs, index as i32);
						let landmark = cx.gs.tiles[tile].is_landmark() & 0xff != 0;
						let terrain = scenario::terrain(cx.gs, cx.gs.tiles[tile].terrain_type());
						let text = if landmark {
							terrain.landmark_name().to_vec()
						} else {
							terrain.name().to_vec()
						};
						temp_append(cx, &text);
					}
					right_in(cx, height * lines + y - 0xa);
				}
				if gui(cx, id).open != 0 {
					hud(cx, 39);
				}
				gui_mut(cx, id).end_turn_alerts = 0;
			} else {
				temp_clear(cx);
				// The prompt to end the turn, its first three times with
				// sound.
				let prompt = |cx: &mut UiCx<'_>| {
					let alerts = gui(cx, id).end_turn_alerts;
					if (0..=2).contains(&alerts) {
						civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), 0x1b);
					}
					gui_mut(cx, id).end_turn_alerts += 1;
					let text = label_at(cx, 0x35c);
					temp_append(cx, &text);
					gui_mut(cx, id).end_turn_picture = 2;
				};
				let blink = cx.ui.windows.part::<Console>(cx.ui.console.id).blink;
				let mut shown = true;
				if is_multiplayer(cx.gs) {
					let r#type = civ3_game::interface::Network::game_type(cx.ui);
					let sp = me as u32;
					shown = if r#type == 1 {
						cx.gs.mp_peer.turn_player == sp as i32
					} else {
						r#type == 0 && cx.gs.mp_peer.turn_done[sp as usize] == 0
					};
					if shown {
						gui_mut(cx, id).end_turn_prompt_active = 1;
						if cx.gs.mp_peer.waiting != 0 {
							let text = label_at(cx, 0x358);
							temp_append(cx, &text);
						} else if blink == 0 {
							gui_mut(cx, id).end_turn_picture = 1;
						} else {
							prompt(cx);
						}
					}
				} else {
					if is_multiplayer(cx.gs) {
						cx.gs.game.debug_bits &= !0xc;
					}
					if cx.gs.game.debug_bits & 2 == 2 {
						gui_mut(cx, id).end_turn_prompt_active = 1;
						if blink == 0 {
							gui_mut(cx, id).end_turn_picture = 1;
						} else {
							prompt(cx);
						}
					} else {
						let g = gui_mut(cx, id);
						g.end_turn_alerts = 0;
						g.end_turn_prompt_active = 0;
						let text = label_at(cx, 0x358);
						temp_append(cx, &text);
						gui_mut(cx, id).end_turn_picture = 0;
					}
				}
				if shown {
					right_in(cx, y);
					if gui(cx, id).open != 0 {
						let picture = 39 + gui(cx, id).end_turn_picture as u32;
						hud(cx, picture);
					}
				}
			}
			if cx.gs.game.human_players == 0 {
				let status_fonts = gui(cx, id).status_fonts;
				let h = font(cx, status_fonts[0]);
				temp_clear(cx);
				civ3_game::dates::append_current_date(&mut cx.rules());
				centred(cx, y + 0x18 + h * 4);
			} else {
				let status_fonts = gui(cx, id).status_fonts;
				let mut font_ref = font(cx, status_fonts[0]);
				temp_clear(cx);
				let formal = Leader::civ_formal_name(&mut cx.rules(), me);
				temp_append(cx, &formal);
				temp_append(cx, literals::STR_SPACE.get());
				temp_append(cx, crate::source_literals::STR_HYPHEN);
				temp_append(cx, literals::STR_SPACE.get());
				let leader = &cx.gs.players[me as usize];
				let (government, tax, science, luxury) = (
					leader.government,
					leader.tax_rate,
					leader.science_rate,
					leader.luxury_rate,
				);
				let name = scenario::government(cx.gs, government).name.view().to_vec();
				temp_append(cx, &name);
				temp_append(cx, literals::STR_SPACE.get());
				temp_append(cx, literals::STR_OPEN_PAREN.get());
				temp_number(cx, tax);
				temp_append(cx, literals::STR_DOT.get());
				temp_number(cx, science);
				temp_append(cx, literals::STR_DOT.get());
				temp_number(cx, luxury);
				temp_append(cx, literals::STR_CLOSE_PAREN.get());
				centred(cx, y + 0x18 + font_ref * 4);
				font_ref = font(cx, status_fonts[2]);
				temp_clear(cx);
				civ3_game::dates::append_current_date(&mut cx.rules());
				temp_append(cx, crate::source_literals::STR_INDENT.get());
				let leader = &cx.gs.players[me as usize];
				let gold = leader.gold_rest + leader.gold_key;
				temp_number(cx, gold);
				temp_append(cx, literals::STR_SPACE.get());
				let text = label_at(cx, 0x360);
				temp_append(cx, &text);
				temp_append(cx, literals::STR_SPACE.get());
				temp_append(cx, literals::STR_OPEN_PAREN.get());
				let income = Leader::net_gold_per_turn(cx.gs, me);
				if income >= 0 {
					let text = label_at(cx, 0x7b8);
					temp_append(cx, &text);
				}
				temp_number(cx, income);
				temp_append(cx, literals::STR_SPACE.get());
				let text = label_at(cx, 0x384);
				temp_append(cx, &text);
				temp_append(cx, literals::STR_CLOSE_PAREN.get());
				centred(cx, y + font_ref * 5 + 0x1c);
				font_ref = font(cx, status_fonts[0]);
				temp_clear(cx);
				let leader = &cx.gs.players[me as usize];
				let golden = cx.gs.game.turn < leader.golden_age_end;
				let mobilized = leader.mobilized == 1;
				if golden {
					let text = label_at(cx, 0x7c4);
					temp_append(cx, &text);
				} else if mobilized {
					let text = label_at(cx, 0x30c);
					temp_append(cx, &text);
				}
				let research = cx.gs.players[me as usize].research;
				if research != -1 {
					if golden || mobilized {
						temp_append(cx, source_literals::STR_DASHES);
					}
					let mut text = cx.es.temp_str.chars;
					Leader::researching_tech_name(&mut cx.rules(), me, &mut text);
					cx.es.temp_str.chars = text;
					temp_append(cx, literals::STR_SPACE.get());
					temp_append(cx, literals::STR_OPEN_PAREN.get());
					let mut text = cx.es.temp_str.chars;
					Leader::tech_turns_left_string(&mut cx.rules(), me, &mut text, research, true);
					cx.es.temp_str.chars = text;
					temp_append(cx, literals::STR_CLOSE_PAREN.get());
				}
				let n = cx.es.temp_str.size();
				// The handset also uses this line in the full-width Empire
				// panel. Leave its fitting to the actual display width.
				if cx.ui.phone.is_none() && temp_width(cx, surface) > 0xd2 {
					let mut at = n;
					loop {
						cx.es.temp_str.chars[at] = 0;
						at -= 1;
						if temp_width(cx, surface) <= 0xd2 {
							break;
						}
					}
					temp_append(cx, literals::STR_ELLIPSIS);
				}
				centred(cx, y + font_ref * 6 + 0x20);
			}
		}
		// The turns left before the game's limit, on the map's box.
		let (x, top) = (gui(cx, id).boxes[0][0] + 10, gui(cx, id).boxes[0][1] - 0x3c);
		let left = cx.gs.game.turn_limit - cx.gs.game.turn;
		fill(cx, x, top, x + 0xff, top + 0x2e);
		if gui(cx, id).open != 0 && left <= 0x14 && left > 0 {
			temp_clear(cx);
			let text = label_at(cx, 0x680);
			temp_append(cx, &text);
			temp_append(cx, literals::STR_SPACE.get());
			temp_number(cx, left);
			let image = gui(cx, id).game_end_image.0;
			draw(cx, image, surface, x, top);
			let status_fonts = gui(cx, id).status_fonts;
			font(cx, status_fonts[2]);
			let text = temp(cx);
			if let Some(phone) = &mut cx.ui.phone {
				phone.status.turns_left = crate::labels::text(&text);
			}
			Buffer::draw_text_in(
				cx,
				surface,
				&text,
				x as u32,
				top as u32,
				0xff,
				0x2e,
				text.len() as i32,
			);
			cx.ui.turns_left_shown = 1;
		}
	}

	/// (0x005545d0) Its buttons opened where they are not shown and the
	/// game has their screens for the screen's player: diplomacy for each
	/// other player in the game it has met, espionage for each it has an
	/// embassy or a spy with (or for all where it knows a tech of flag 1),
	/// its palace when it has built or can build a level, victory status
	/// from turn 10, and the spaceship once it knows the tech for a part.
	/// Scenarios show the introduction button in place of the palace button.
	pub fn check_for_new_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let shown = |cx: &mut UiCx<'_>, b: WindowId| Window::shown(cx, b) != 0;
		let in_game = |cx: &UiCx<'_>, player: i32| {
			cx.gs.game.active_players & (1u32 << (cx.gs.players[player as usize].id as u32 & 0x1f))
				!= 0
		};
		let me = cx.ui.screen_player();
		let buttons = gui(cx, id).screen_buttons.map(|b| b.id);
		let (diplomacy, espionage) = (buttons[0], buttons[1]);
		if !shown(cx, diplomacy) {
			for k in 0..32 {
				if in_game(cx, k)
					&& k != me
					&& cx.gs.players[k as usize].id != 0
					&& cx.gs.players[me as usize].contact[k as usize] & 1 != 0
				{
					dispatch::show(cx, diplomacy, 0);
				}
			}
		}
		if !shown(cx, espionage) {
			for k in 0..32 {
				if k == me || !in_game(cx, k) || cx.gs.players[k as usize].id == 0 {
					continue;
				}
				if Leader::has_tech_flag(cx.gs, me, 1)
					|| cx.gs.players[me as usize].has_diplomatic_connection_with(k)
					|| cx.gs.players[me as usize].spy[k as usize] != 0
				{
					dispatch::show(cx, espionage, 0);
				}
			}
		}
		let palace = buttons[2];
		if !shown(cx, palace) && cx.gs.scenario.game_setup.is_scenario == 0 {
			let own = &cx.gs.palaces[me as usize];
			if own.levels_built > 0 || own.levels_to_build > 0 {
				dispatch::show(cx, palace, 0);
			}
		}
		let victory = buttons[3];
		if !shown(cx, victory) && cx.gs.game.turn >= 10 {
			dispatch::show(cx, victory, 0);
		}
		let spaceship = buttons[4];
		if !shown(cx, spaceship) && cx.gs.scenario.rules.spaceship_part_count == 10 {
			for k in 0..cx.gs.scenario.building_count {
				let building = scenario::building(cx.gs, k);
				if building.spaceship_part == -1 {
					continue;
				}
				let tech = building.required_tech;
				if Leader::has_tech(cx.gs, me, tech) {
					dispatch::show(cx, spaceship, 0);
					break;
				}
			}
		}
		let introduction = buttons[5];
		if !shown(cx, introduction) && cx.gs.scenario.game_setup.is_scenario != 0 {
			dispatch::show(cx, introduction, 0);
		}
		let navigator = gui(cx, id).navigator_buttons.map(|b| b.id);
		for b in navigator {
			if !shown(cx, b) {
				dispatch::show(cx, b, 0);
			}
		}
	}

	/// The sprite of a worker job's (a TFRM record's) command button
	/// (0x00558720), or none past the thirteen: the order of the jobs'
	/// sprites among its command buttons' differs from the TFRM records'.
	pub fn terraform_icon(&self, job: i32) -> Option<SpriteRef> {
		const IMAGES: [u32; 13] = [85, 86, 84, 82, 83, 89, 87, 88, 90, 93, 94, 95, 96];
		(0..13)
			.contains(&job)
			.then(|| self.image(IMAGES[job as usize]))
	}

	/// All 42 command buttons reset (0x00551890).
	pub fn close_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let buttons: [WindowId; 42] = std::array::from_fn(|k| gui(cx, id).command_buttons[k].id);
		for b in buttons {
			dispatch::reset(cx, b);
		}
	}

	/// The command bar's layout toggled (0x0047a880): its box cleared, the
	/// layout set, the buttons made again, and the form blitted.
	pub fn toggle_units_control(cx: &mut UiCx<'_>, id: WindowId, mode: i32) {
		if mode == gui(cx, id).units_control {
			return;
		}
		let colour = clear_colour(cx, SurfaceAt::Form(id));
		let control = gui(cx, id).units_control;
		let mut rect = as_rect(&gui(cx, id).boxes[(control + 1) as usize]);
		GraphicWindow::fill_area(cx, id, &mut rect, colour);
		gui_mut(cx, id).units_control = mode;
		GameInterface::remake_command_buttons(cx, id);
		GraphicWindow::blit(cx, id);
	}

	/// Its 42 command buttons reset, made again for its layout and set up
	/// for the selected unit, as GameInterface::toggle_units_control makes them.
	pub fn remake_command_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		GameInterface::close_buttons(cx, id);
		GameInterface::init_buttons(cx, id);
		GameInterface::clear_panel(cx, id);
	}

	/// (0x005518c0) The interface's 42 command buttons made, each closed,
	/// by its layout (units_control): 0 in rows of 14 from its third box's
	/// corner, 1 in three columns of 14 ending at its fourth box's right;
	/// each of the size of its picture 60, with its parent's event hook 27
	/// the interface's fifth sound. Then the square of 25 pixels in its
	/// second box's corner and its 0x10640.
	pub fn init_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let g = gui(cx, id);
		let (second, third, fourth) = (g.boxes[0], g.boxes[1], g.boxes[2]);
		let sprite = g.image(60);
		let (w, h) = (cx.es.sprites[sprite].width, cx.es.sprites[sprite].height);
		// The columns' shift: the fourth box's width less a button's.
		let mut shift = 0;
		if gui(cx, id).units_control == 1 {
			shift = fourth[2] - w - fourth[0];
		}
		for i in 0..42 {
			let button = gui(cx, id).command_buttons[i as usize].id;
			let mode = gui(cx, id).units_control;
			if mode != 0 && mode != 1 {
				continue;
			}
			let (row, column) = (i / 14, i % 14);
			let (x, y) = if mode == 1 {
				(
					fourth[0] - (2 - row) * w + shift - 1,
					h * column + fourth[1],
				)
			} else {
				(w * column + third[0], h * row + third[1] + shift)
			};
			FlatButton::create_button(cx, button, None, i, x, y, w, h, Some(id), 0);
			let parent = cx
				.ui
				.windows
				.window(button)
				.parent
				.expect("the button's parent");
			let sound = cx.gs.interface_sounds[4];
			cx.ui.windows.window_mut(parent).event_hooks[event::BUTTON_CLICKED] = Some(sound);
			dispatch::hide(cx, button);
		}
		let (left, top) = (second[0] + 1, second[1] + 0x19);
		let g = gui_mut(cx, id);
		g.command_corner_box = [left, top, left + 0x19, top + 0x19];
		g.unused_button_state = -1;
	}

	/// (0x00557720) The interface's seven boxes placed on the screen, the
	/// status panel's first, from interface_box_layout's records of seven
	/// dwords: x and y, the width and height, and the anchor of each axis (0
	/// the screen's left or top, 1 its middle, 2 its right or bottom); the
	/// seventh is unread. An anchor of none of those keeps the last box's
	/// place, the first's `this`, as the original's registers do; the
	/// table, the image's, has none.
	pub fn place_boxes(cx: &mut UiCx<'_>, id: WindowId) {
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let layout = &source_literals::INTERFACE_BOX_LAYOUT;
		let (mut x, mut y) = (0, 0);
		let place = |anchor: i32, screen: i32, size: i32, at: &mut i32| match anchor {
			0 => *at = 0,
			1 => *at = screen / 2 - size / 2,
			2 => *at = screen - size,
			_ => {}
		};
		for k in 0..7usize {
			let field = |i: usize| layout[7 * k + i];
			place(field(4), width, field(2), &mut x);
			x += field(0);
			place(field(5), height, field(3), &mut y);
			y += field(1);
			let rect = [x, y, field(2) + x, field(3) + y];
			let gui = gui_mut(cx, id);
			if k == 0 {
				gui.status_left = rect[0];
				gui.status_top = rect[1];
				gui.status_right = rect[2];
				gui.status_bottom = rect[3];
			} else {
				gui.boxes[k - 1] = rect;
			}
		}
		gui_mut(cx, id).boxes_placed = 1;
	}

	/// (0x005584f0) The interface's progress window opened over `rect` of
	/// the main screen, of `steps` steps, in `font` (0 for font 12's): the
	/// wait cursor shown, the one before kept; the boxes placed first where
	/// they are not; the window's text, bar, fill and frame colours, no
	/// border or margin, the interface's frame; and the paint messages let
	/// through.
	pub fn begin_progress_in_rect(
		cx: &mut UiCx<'_>,
		id: WindowId,
		steps: i32,
		rect: Option<&mut UiRect>,
		font: Option<FontRef>,
	) {
		gui_mut(cx, id).saved_cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(32514);
		if gui(cx, id).boxes_placed == 0 {
			GameInterface::place_boxes(cx, id);
		}
		let font = font.or_else(|| font_get(cx, 0xc, 1));
		let progress = gui(cx, id).progress.id;
		let screen = cx.ui.console.id;
		ProgressBar::open_progress(cx, progress, rect, Some(screen), steps, font);
		let p = cx.ui.windows.part_mut::<ProgressBar>(progress);
		p.text_colour = 0x80007fff;
		p.bar_colour = 0x80005b36;
		p.background_colour = 0x80007fdb;
		Window::set_border(cx, progress, 0);
		Window::set_bottom_border(cx, progress, 0);
		Window::set_margin(cx, progress, 0);
		let w = cx.ui.windows.window_mut(progress);
		w.frame_dark = 0x800056b2;
		w.frame_light = 0x800056b2;
		let frame = cx.ui.interface_frame;
		cx.ui.windows.part_mut::<ProgressBar>(progress).frame = Some(frame);
		dispatch::show(cx, progress, 0);
		flush_paint_messages(cx);
		gui_mut(cx, id).progress_open = 1;
	}

	/// A left release ends a navigator drag before testing the status and
	/// players' panels (slot 0x74, 0x00557f00). The status panel accepts
	/// clicks up to 0x14 pixels above its drawn top.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		gui_mut(cx, id).dragging_navigator = 0;
		quiet(cx, id);
		if within(&panel_box(cx, id), x, y) {
			return;
		}
		let g = gui(cx, id);
		if x >= g.status_left
			&& x <= g.status_right
			&& y <= g.status_bottom
			&& y >= g.status_top - 0x14
		{
			GameInterface::clicked_on_unit_info(cx, id, x, y);
			return;
		}
		if within(&gui_box(cx, id, 5), x, y) {
			return;
		}
		if within(&gui_box(cx, id, 4), x, y) {
			GameInterface::click_players_panel(cx, id, x, y);
		}
	}

	/// (0x005565b0) The notice of script entry `key` shown without waiting:
	/// the notice popup (the_notice_popup) loaded with it (flag 0x4000 in a
	/// network game), placed at (900, 700) and shown, then kept with
	/// `action` and marked shown, the text parameters saved; and a popup
	/// that runs, shown, modal and not the notice nor of flag 0x4000,
	/// registered again [guess: so that it stays above the notice].
	pub fn show_advisor_message(
		cx: &mut UiCx<'_>,
		id: WindowId,
		key: &[u8],
		action: Option<NoticeAction>,
	) {
		let popup = cx.ui.advisor_message_popup.id;
		let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
		let script = cx.ui.script_path.view().to_vec();
		if dispatch::start_popup(cx, popup, &script, key, -1, None, flags, None) != 0 {
			return;
		}
		BasePopup::set_position(cx, popup, 0x384, 0x2bc);
		BasePopup::exec(cx, popup, 0, None);
		let gui = gui_mut(cx, id);
		gui.notice = Some(popup);
		gui.notice_shown = 1;
		gui.notice_action = action;
		civ3_engine::graphics::snippets::text_params_save(cx.es);
		let Some(running) = cx.ui.popup_running else {
			return;
		};
		if Window::shown(cx, running) == 0 {
			return;
		}
		if cx.ui.windows.part::<BasePopup>(running).flags & 0x4000 != 0 {
			return;
		}
		if Some(running) != cx.ui.window_system.modal_window || running == popup {
			return;
		}
		Window::register_window(cx, running);
	}

	/// (0x005564b0) The turn window's box (its `boxes`' 3) filled with the
	/// turn window's clear colour (0xff without a jgl surface); then, with
	/// `whole`, the interface closed (window_hide), else marked closed, its
	/// tooltip hidden, its timer reset, each of its buttons closed (the 42
	/// command buttons, the navigator's, the screens', the one at 0xff44,
	/// and the map's, Civilopedia's, menu's and advisors'), and it
	/// refreshed.
	pub fn hide_interface(cx: &mut UiCx<'_>, id: WindowId, whole: u8) {
		let turn_window = cx.ui.turn_window();
		let colour = clear_colour(cx, SurfaceAt::Form(turn_window));
		let mut rect = as_rect(&gui_box(cx, id, 3));
		GraphicWindow::fill_area(cx, turn_window, &mut rect, colour);
		if whole != 0 {
			window_hide(cx, id);
			return;
		}
		gui_mut(cx, id).open = 0;
		quiet(cx, id);
		let g = gui(cx, id);
		let mut buttons: Vec<WindowId> = g.command_buttons.iter().map(|b| b.id).collect();
		buttons.extend(g.navigator_buttons.iter().map(|b| b.id));
		buttons.extend(g.screen_buttons.iter().map(|b| b.id));
		buttons.push(g.spare_screen_button.id);
		buttons.extend([
			g.map_button.id,
			g.civilopedia_button.id,
			g.menu_button.id,
			g.advisors_button.id,
		]);
		for b in buttons {
			dispatch::hide(cx, b);
		}
		dispatch::redraw(cx, id);
	}

	/// (0x00553b40) Its log's messages drawn in its panel's third box, where
	/// it is open and has its 16-point font: the box cleared and clipped to,
	/// then from the oldest each message still visible (14 seconds for chat
	/// and map events, two seconds for save confirmations), below
	/// the one before (8 apart) from the box's top and 10 in from its left:
	/// a chat message's sender's leader name and ": " in the sender's
	/// colours (cut to "...: " within 90 pixels), then the message in
	/// yellow; and, where it ends above the box's bottom, the turn window's
	/// backing of it filled and shaded. Expired messages lose their slots
	/// and backing. The font, style, and clip are restored afterward.
	pub fn draw_chat(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let turn_window = cx.ui.turn_window();
		let turn_surface = SurfaceAt::Form(turn_window);
		let bounds = gui_box(cx, id, 3);
		let mut y = bounds[1] + 2;
		let turn_clear = clear_colour(cx, turn_surface);
		cx.with_surface(surface, |calls, s| s.clear_links(calls));
		let own_clear = clear_colour(cx, surface);
		GraphicWindow::fill_area(cx, id, &mut as_rect(&bounds), own_clear);
		let clip = jgl_surface_of(cx, surface).map_or_else(Clip::default, |jgl| {
			*cx.es.jgl_state.surfaces[jgl].clip_rect()
		});
		cx.with_surface(surface, |calls, s| {
			s.set_clip(
				civ3_engine::pcx::BufferOwner::es(calls),
				Some(&as_rect(&bounds)),
			)
		});
		if gui(cx, id).open != 0 && gui(cx, id).font_16.is_some() {
			let font = surface.get(cx).fonts[0];
			let bold = font_get(cx, 0x10, 2);
			let italic = font_get(cx, 0x10, 1);
			let font_16 = gui(cx, id).font_16;
			set_font(cx, surface, font_16, italic, bold);
			let line = |cx: &mut UiCx<'_>| Buffer::line_height(cx, surface) as i32;
			let backing = |cx: &mut UiCx<'_>, top: i32, right: i32, bottom: i32| {
				let mut at = UiRect {
					left: 0xa,
					top,
					right,
					bottom,
				};
				GraphicWindow::fill_area(cx, turn_window, &mut at, turn_clear);
				let palette: Vec<u16> =
					cx.gs.scenario.explosion_palette.clone().unwrap_or_default();
				let screen = screen_surface(cx);
				cx.with_surfaces(turn_surface, screen, |calls, s, pattern| {
					s.fill_shadow_over_underlay(
						civ3_engine::pcx::BufferOwner::es(calls),
						Some(&at),
						Some(pattern),
						0x28,
						&palette,
					)
				});
			};
			let next = gui(cx, id).next_message;
			let mut k = if next == 0xb { 0 } else { next + 1 };
			while k != gui(cx, id).next_message {
				let time = gui(cx, id).message_time[k as usize];
				let from = gui(cx, id).message_from[k as usize];
				if Self::log_line_expired(from, milliseconds().wrapping_sub(time)) {
					// A save can expire before older lines. Keep their text
					// and shading intact when clearing the remaining backing.
					let mut remaining = as_rect(&bounds);
					remaining.top = y - 2;
					if time as i32 > 0 && remaining.top < remaining.bottom {
						GraphicWindow::fill_area(cx, turn_window, &mut remaining, turn_clear);
					}
					let g = gui_mut(cx, id);
					g.messages[k as usize].assign(literals::STR_NONE);
					g.message_time[k as usize] = 0;
					g.message_from[k as usize] = -1;
					k = if k == 0xb { 0 } else { k + 1 };
					continue;
				}
				let mut x = bounds[0] + 10;
				let top = y;
				temp_clear(cx);
				if from > -1 {
					let contrast = Leader::text_contrast_color(&mut cx.rules(), from);
					let text_colour = Leader::text_color(&mut cx.rules(), from);
					set_style0(cx, surface, text_colour, contrast);
					let mut s = Leader::leader_name(&mut cx.rules(), from);
					s.extend_from_slice(b": ");
					cx.es.temp_str.assign(&s);
					if temp_width(cx, surface) > 0x5a {
						// The width of "...: " is asked before the text's
						// each time.
						loop {
							let ellipsis =
								text_width(cx, surface, source_literals::STR_ELLIPSIS_COLON);
							if temp_width(cx, surface) <= 0x5a - ellipsis {
								break;
							}
							let end = cx.es.temp_str.size() - 1;
							cx.es.temp_str.chars[end] = 0;
						}
						temp_append(cx, source_literals::STR_ELLIPSIS_COLON);
					}
					let text = temp(cx);
					Buffer::draw_wrapped_at(cx, surface, Some(&text), x, y, 0x5a);
					let width = temp_width(cx, surface);
					x += if width < 0x5a { width } else { 0x5a };
				}
				set_style0(cx, surface, 0x80007fff, !0);
				let message = gui(cx, id).messages[k as usize];
				let width = 0x118 - temp_width(cx, surface);
				let bottom =
					Buffer::draw_wrapped_at(cx, surface, Some(message.view()), x, y, width) as i32;
				// The message shadows live on the turn window, separate
				// from the HUD. A phone draws its own message strip, so
				// these would leave empty bars on the terrain.
				if cx.ui.phone.is_none() && bottom < line(cx) + bounds[3] {
					if top < bottom - line(cx) {
						let from_top = top - 2;
						let height = bottom - top - line(cx) + 2;
						backing(cx, from_top, 0x122, from_top + height);
					}
					let tall = line(cx) + 2;
					let right = cx.es.last_text_x as i32 + 0xa;
					let last = bottom - line(cx) - 2;
					backing(cx, last, right, last + tall);
				}
				y = bottom + 8;
				k = if k == 0xb { 0 } else { k + 1 };
			}
			set_font(cx, surface, font, None, None);
			set_style0(cx, surface, 0x80000000, !0);
		}
		cx.with_surface(surface, |calls, s| {
			s.set_clip(civ3_engine::pcx::BufferOwner::es(calls), Some(&clip))
		});
	}

	/// (0x005587e0) Its constructor: its form; its advisors', menu's, map's
	/// and Civilopedia's buttons, the navigator's eight and the screens'
	/// seven (the last its spare_screen_button); the navigator's map view; the
	/// notice window (a popup and a form after it, of the popup's vtables);
	/// the progress window; its sprites; its two timers; its 42 command
	/// buttons (each its button alone, its command and text left as they
	/// are); its vtables; and its fields as a game finds them: no unit
	/// painted or pictured (-1), no notice (its advisor 6), open, its
	/// panel's mode 0, and its art's loaded paths empty.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let g = gui(cx, id);
		let mut buttons = vec![
			g.advisors_button.id,
			g.menu_button.id,
			g.map_button.id,
			g.civilopedia_button.id,
		];
		buttons.extend(g.navigator_buttons.iter().map(|b| b.id));
		buttons.extend(g.screen_buttons.iter().map(|b| b.id));
		buttons.push(g.spare_screen_button.id);
		for b in buttons {
			FlatButton::construct(cx, b);
		}
		MiniMap::construct(cx, id);
		let (notice, progress) = (gui(cx, id).notice_window.id, gui(cx, id).progress.id);
		GamePopup::construct(cx, notice);
		ProgressBar::construct(cx, progress);
		let sprites: Vec<SpriteRef> = {
			let g = gui(cx, id);
			[g.game_end_image.0, g.player_list_divider.0]
				.into_iter()
				.chain(g.images.iter().map(|s| s.0))
				.collect()
		};
		for s in sprites {
			cx.es.sprites[s] = Sprite::new();
		}
		let g = gui_mut(cx, id);
		g.timer = civ3_engine::timer::EngineTimer::new();
		g.second_timer = civ3_engine::timer::EngineTimer::new();
		let commands: [WindowId; 42] = std::array::from_fn(|k| gui(cx, id).command_buttons[k].id);
		for b in commands {
			FlatButton::construct(cx, b);
		}
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(GAME_INTERFACE_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(GAME_INTERFACE_PART_VTABLE);
		let g = gui_mut(cx, id);
		g.painted_unit = -1;
		g.picture_unit = -1;
		g.notice_mood = 0;
		g.notice_advisor = 6;
		g.progress_open = 0;
		g.boxes_placed = 0;
		g.end_turn_prompt_active = 0;
		g.open = 1;
		g.notice_shown = 0;
		g.dragging_navigator = 0;
		g.units_control = 0;
		g.notice = None;
		// Its art's paths as loaded, so that its load reads every picture
		// anew (GameInterface::load_resources).
		for path in g
			.loaded_cycle_buttons
			.iter_mut()
			.chain(g.loaded_next_turn.iter_mut())
			.chain([&mut g.loaded_global_warming])
			.chain(g.loaded_boxes.iter_mut())
			.chain(g.loaded_menu_buttons.iter_mut())
			.chain(g.loaded_player_list_arrows.iter_mut())
			.chain([
				&mut g.loaded_player_list_bar,
				&mut g.loaded_player_list_parts,
				&mut g.loaded_labels,
			])
			.chain(g.loaded_buttons.iter_mut())
		{
			path.chars[0] = 0;
		}
	}

	/// (0x005574d0) It started for a game: its fonts (12 points, 16, and
	/// three more of 12), its window the screen's size (of the main screen)
	/// cleared, its boxes and command buttons laid out, its log emptied, its
	/// menu's buttons made, the map's button made at its box's corner (7,
	/// 0x3a; id 0x2a, labels 0 and 8) and closed, its navigator's buttons
	/// and players' panel made, the navigator laid out in its box; then the
	/// menu's buttons opened, and it opened (refreshed where it was not
	/// yet), twice where it was not open.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let font = |cx: &UiCx<'_>, size: i32| font_get(cx, size, 0);
		let (f12, f16) = (font(cx, 0xc), font(cx, 0x10));
		gui_mut(cx, id).font_12 = f12;
		gui_mut(cx, id).font_16 = f16;
		for k in 0..3 {
			let f = font(cx, 0xc);
			gui_mut(cx, id).status_fonts[k] = f;
		}
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let screen = cx.ui.console.id;
		GraphicWindow::init(
			cx,
			id,
			0,
			0,
			width,
			height,
			None,
			0x1000020,
			Some(screen),
			None,
			None,
		);
		GameInterface::clear(cx, id);
		GameInterface::place_boxes(cx, id);
		GameInterface::init_buttons(cx, id);
		let g = gui_mut(cx, id);
		g.next_message = 0;
		g.jump_at = 0;
		for k in 0..12 {
			g.message_time[k] = 0;
			g.message_from[k] = -1;
			g.messages[k].assign(literals::STR_NONE);
			g.message_x[k] = -1;
			g.message_y[k] = -1;
		}
		GameInterface::init_menu(cx, id);
		gui_mut(cx, id).dragging_navigator = 0;
		let map = gui(cx, id).map_button.id;
		let label = gui(cx, id).labels[0];
		let (left, top) = (gui(cx, id).boxes[0][0], gui(cx, id).boxes[0][1]);
		FlatButton::create_button(
			cx,
			map,
			Some(label.view()),
			0x2a,
			left + 7,
			top + 0x3a,
			0xf,
			0xf,
			Some(id),
			0,
		);
		let images: [SpriteRef; 3] = std::array::from_fn(|k| gui(cx, id).image(4 + k as u32));
		cx.ui.windows.part_mut::<FlatButton>(map).images = images.map(Some);
		let tooltip = gui(cx, id).labels[8];
		FlatButton::set_bubble_text(cx, map, Some(tooltip.view()));
		cx.ui.windows.part_mut::<FlatButton>(map).tooltip_delay_ms = 0;
		dispatch::hide(cx, map);
		GameInterface::init_unit_info(cx, id);
		GameInterface::init_player_list(cx, id);
		MiniMap::init(cx, id, -1, -1, 1);
		let open = |cx: &mut UiCx<'_>| {
			let g = gui(cx, id);
			let buttons = [
				g.civilopedia_button.id,
				g.menu_button.id,
				g.advisors_button.id,
			];
			for b in buttons {
				dispatch::show(cx, b, 0);
			}
			if gui(cx, id).open == 0 {
				gui_mut(cx, id).open = 1;
				dispatch::redraw(cx, id);
			} else {
				window_show(cx, id, 0);
			}
		};
		if gui(cx, id).open == 0 {
			open(cx);
		}
		open(cx);
	}

	/// Its form cleared to its surface's clear colour, as GameInterface::init
	/// clears it.
	pub fn clear(cx: &mut UiCx<'_>, id: WindowId) {
		let colour = clear_colour(cx, SurfaceAt::Form(id));
		GraphicWindow::fill(cx, id, colour);
	}

	/// (0x00551a30) Its menu's, Civilopedia's and advisors' buttons made at
	/// its top left (ids 0x31 to 0x33, 0x15, 0x39 and 0x5e across, 0xc
	/// down, 0x24 or 0x22 by 0x1e), each with three of its images, a fourth
	/// and the main screen's surface, and a label as its tooltip, kept in a
	/// buffer of its own (the advisors' in the log's thirteenth slot, which
	/// no message takes), and closed.
	pub fn init_menu(cx: &mut UiCx<'_>, id: WindowId) {
		#[derive(Clone, Copy)]
		enum ButtonArt {
			Menu,
			Civilopedia,
			Thirteenth,
		}
		let make = |cx: &mut UiCx<'_>,
		            button: WindowId,
		            button_id: i32,
		            x: i32,
		            width: i32,
		            first: u32,
		            fourth: u32,
		            buffer: ButtonArt,
		            label: u32| {
			FlatButton::create_button(
				cx,
				button,
				None,
				button_id,
				x,
				0xc,
				width,
				0x1e,
				Some(id),
				0,
			);
			let images: [SpriteRef; 3] =
				std::array::from_fn(|k| gui(cx, id).image(first + k as u32));
			let alpha = gui(cx, id).image(fourth);
			let under = screen_surface(cx);
			let b = cx.ui.windows.part_mut::<FlatButton>(button);
			b.images = images.map(Some);
			b.alpha = Some(alpha);
			b.alpha_background = Some(under);
			let text = label_at(cx, label);
			let g = gui_mut(cx, id);
			let slot: &mut [u8] = match buffer {
				ButtonArt::Menu => &mut g.menu_tooltip.chars,
				ButtonArt::Civilopedia => &mut g.civilopedia_tooltip.chars,
				ButtonArt::Thirteenth => &mut g.messages[12].chars,
			};
			slot[0] = 0;
			cx.es.temp_str.chars[0] = 0;
			civ3_base::text::cstr::copy(&mut cx.es.temp_str.chars, &text);
			let copied = cx.es.temp_str.view().to_vec();
			let g = gui_mut(cx, id);
			let slot: &mut [u8] = match buffer {
				ButtonArt::Menu => &mut g.menu_tooltip.chars,
				ButtonArt::Civilopedia => &mut g.civilopedia_tooltip.chars,
				ButtonArt::Thirteenth => &mut g.messages[12].chars,
			};
			civ3_base::text::cstr::copy(slot, &copied);
			FlatButton::set_bubble_text(cx, button, Some(&copied));
			cx.ui
				.windows
				.part_mut::<FlatButton>(button)
				.tooltip_delay_ms = 0;
			dispatch::hide(cx, button);
		};
		let g = gui(cx, id);
		let (menu, civilopedia, advisors) = (
			g.menu_button.id,
			g.civilopedia_button.id,
			g.advisors_button.id,
		);
		make(cx, menu, 0x31, 0x15, 0x24, 48, 45, ButtonArt::Menu, 0x7cc);
		make(
			cx,
			civilopedia,
			0x32,
			0x39,
			0x24,
			51,
			46,
			ButtonArt::Civilopedia,
			0x514,
		);
		make(
			cx,
			advisors,
			0x33,
			0x5e,
			0x22,
			1,
			47,
			ButtonArt::Thirteenth,
			0x7c8,
		);
	}

	/// (0x00551de0) Its screens' buttons and its navigator's made by its
	/// status panel, closed, with its navigator's modes reset (the cities'
	/// and the units' 0, the like units' -1) and the end of the turn's box
	/// unhovered (-1): the screens' seven, 0xf square, at 0x10e across and
	/// from 0x1e below the panel's middle 0x11 apart (ids 0x2b on, their
	/// labels 2 on as their text and 10 on as their tooltips); and the
	/// navigator's, ids 0x34 to 0x3b, along the panel's middle, each with
	/// its images (by its mode for the modes' buttons and the group's
	/// moves) and its label as its tooltip.
	pub fn init_unit_info(cx: &mut UiCx<'_>, id: WindowId) {
		let left = gui(cx, id).status_left;
		let g = gui_mut(cx, id);
		g.end_turn_hovered = -1;
		g.end_turn_hover = -1;
		g.end_turn_picture = 1;
		g.city_mode = 0;
		g.unit_mode = 0;
		g.like_units = -1;
		let g = gui(cx, id);
		let middle = (g.status_bottom - g.status_top) / 2 + g.status_top;
		let label = |cx: &UiCx<'_>, k: u32| gui(cx, id).labels[k as usize];
		let make = |cx: &mut UiCx<'_>,
		            button: WindowId,
		            text: Option<FixedString<0x104>>,
		            button_id: u32,
		            x: i32,
		            y: i32,
		            w: i32,
		            h: i32,
		            images: &[SpriteRef],
		            tooltip: FixedString<0x104>| {
			FlatButton::create_button(
				cx,
				button,
				text.as_ref().map(|t| t.view()),
				button_id as i32,
				x,
				y,
				w,
				h,
				Some(id),
				0,
			);
			let b = cx.ui.windows.part_mut::<FlatButton>(button);
			for (slot, &image) in images.iter().enumerate() {
				if slot < 3 {
					b.images[slot] = Some(image);
				} else {
					b.alpha = Some(image);
				}
			}
			FlatButton::set_bubble_text(cx, button, Some(tooltip.view()));
			cx.ui
				.windows
				.part_mut::<FlatButton>(button)
				.tooltip_delay_ms = 0;
			dispatch::hide(cx, button);
		};
		let image = |cx: &UiCx<'_>, k: u32| gui(cx, id).image(k);
		for k in 0..7u32 {
			let button = if k < 6 {
				gui(cx, id).screen_buttons[k as usize].id
			} else {
				gui(cx, id).spare_screen_button.id
			};
			let images = [image(cx, 4), image(cx, 5), image(cx, 6)];
			let (text, tooltip) = (label(cx, 2 + k), label(cx, 10 + k));
			make(
				cx,
				button,
				Some(text),
				0x2b + k,
				left + 0x10e,
				middle + 0x1e + 0x11 * k as i32,
				0xf,
				0xf,
				&images,
				tooltip,
			);
		}
		let nav = |cx: &UiCx<'_>, k: usize| gui(cx, id).navigator_buttons[k].id;
		let four = |cx: &UiCx<'_>, first: u32| {
			[
				image(cx, first),
				image(cx, first + 1),
				image(cx, first + 2),
				image(cx, first + 3),
			]
		};
		let city_mode = u32::from(gui(cx, id).city_mode != 0);
		let unit_mode = u32::from(gui(cx, id).unit_mode != 0);
		let (b, images, tip) = (nav(cx, 0), four(cx, 7), label(cx, 20));
		make(
			cx,
			b,
			None,
			0x34,
			left + 0x3c,
			middle - 0x10,
			0xe,
			0x1c,
			&images,
			tip,
		);
		let (b, images, tip) = (
			nav(cx, 1),
			four(cx, 7 + 4 * (city_mode + 4)),
			label(cx, 0x16 + city_mode),
		);
		make(
			cx,
			b,
			None,
			0x35,
			left + 0x4b,
			middle - 0x11,
			0x1c,
			0x1c,
			&images,
			tip,
		);
		let (b, images, tip) = (nav(cx, 2), four(cx, 11), label(cx, 21));
		make(
			cx,
			b,
			None,
			0x36,
			left + 0x68,
			middle - 0x11,
			0xe,
			0x1c,
			&images,
			tip,
		);
		// The group's moves, lit where the like units' move is on.
		let like = gui(cx, id).like_units == 1;
		let images = [
			image(cx, if like { 17 } else { 15 }),
			image(cx, if like { 17 } else { 16 }),
			image(cx, 17),
			image(cx, 18),
		];
		let (b, tip) = (nav(cx, 6), label(cx, 24));
		make(
			cx,
			b,
			None,
			0x3a,
			left + 0x80,
			middle - 0x11,
			0x1c,
			0x1c,
			&images,
			tip,
		);
		let images = [
			image(cx, if like { 21 } else { 19 }),
			image(cx, if like { 21 } else { 20 }),
			image(cx, 21),
			image(cx, 22),
		];
		let (b, tip) = (nav(cx, 7), label(cx, 25));
		make(
			cx,
			b,
			None,
			0x3b,
			left + 0x9d,
			middle - 0x11,
			0x1c,
			0x1c,
			&images,
			tip,
		);
		let (b, images, tip) = (nav(cx, 3), four(cx, 7), label(cx, 16));
		make(
			cx,
			b,
			None,
			0x37,
			left + 0xc3,
			middle - 0x10,
			0xe,
			0x1c,
			&images,
			tip,
		);
		let (b, images, tip) = (
			nav(cx, 4),
			four(cx, 7 + 4 * (unit_mode + 6)),
			label(cx, 0x12 + unit_mode),
		);
		make(
			cx,
			b,
			None,
			0x38,
			left + 0xd2,
			middle - 0x11,
			0x1c,
			0x1c,
			&images,
			tip,
		);
		let (b, images, tip) = (nav(cx, 5), four(cx, 11), label(cx, 17));
		make(
			cx,
			b,
			None,
			0x39,
			left + 0xef,
			middle - 0x11,
			0xe,
			0x1c,
			&images,
			tip,
		);
	}

	/// (0x00551d10) Its multiplayer players' panel laid out at its box's
	/// corner (x, y), its rows shown: its toggle (0x124 to 0x14c across, 7
	/// to 0x25 down), the box beside it (0x194 to 0x1c4, 3 to 0x15) and each
	/// of its eight rows 0x1c apart, a mark (0x102 to 0x114) and a box (0xd
	/// to 0x26).
	pub fn init_player_list(cx: &mut UiCx<'_>, id: WindowId) {
		let gui = gui_mut(cx, id);
		let (x, y) = (gui.boxes[4][0], gui.boxes[4][1]);
		gui.players_expanded = 1;
		gui.toggle_hovered = 0;
		gui.multiplayer_clock_box = [x + 0x194, y + 3, x + 0x1c4, y + 0x15];
		gui.players_toggle = [x + 0x124, y + 7, x + 0x14c, y + 0x25];
		for k in 0..8 {
			let row = y + 0x15 + 0x1c * k as i32;
			gui.players_marks[k] = [x + 0x102, row - 0x10, x + 0x114, row + 1];
			gui.player_color_boxes[k] = [x + 0xd, row - 0x11, x + 0x26, row];
		}
	}

	/// `Interface::clickedOnAdvisorMessage` handles both the notice and player rows.
	/// (0x00555cc0) A click at (x, y) on its players' panel. A notice shown
	/// with an advisor's picture is dismissed: below the picture its action
	/// (if any) is run with what the notice window's showing gives, the text
	/// parameters restored first; on the picture that advisor's screen
	/// opens. Then the toggle shows or hides the rows (and the panel is
	/// refreshed); without the rows the first row's mark marks the screen
	/// player, with them each row's mark its player's (from player 1).
	pub fn click_players_panel(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let g = gui(cx, id);
		if g.notice_shown != 0 && g.notice_advisor < 6 {
			let picture = advisor_picture(cx, id);
			let height = cx.es.sprites[picture].height;
			gui_mut(cx, id).notice_shown = 0;
			if let Some(notice) = gui(cx, id).notice {
				BasePopup::reset_popup(cx, notice);
				gui_mut(cx, id).notice = None;
			}
			if y > height {
				if let Some(action) = gui(cx, id).notice_action {
					civ3_engine::graphics::snippets::text_params_restore(cx.es);
					let window = gui(cx, id).notice_window.id;
					let popup_result = BasePopup::exec(cx, window, 0, None);
					action.call(cx, popup_result);
				}
			} else {
				let advisor = gui(cx, id).notice_advisor;
				let advisors = cx.ui.advisors.id;
				AdvisorWindow::open_advisor(cx, advisors, advisor);
			}
		}
		let toggle = |cx: &mut UiCx<'_>, index: usize| {
			let marks = &mut cx.gs.mp_peer.player_marks;
			marks[index] = u8::from(marks[index] == 0);
		};
		if within(&gui(cx, id).players_toggle, x, y) {
			let g = gui_mut(cx, id);
			g.players_expanded = u8::from(g.players_expanded == 0);
			dispatch::redraw(cx, id);
			return;
		}
		if gui(cx, id).players_expanded == 0 {
			if within(&gui(cx, id).players_marks[0], x, y) {
				let player = cx.ui.screen_player() as u32 as usize;
				toggle(cx, player);
				dispatch::redraw(cx, id);
			}
			return;
		}
		for k in 0..8 {
			if within(&gui(cx, id).players_marks[k], x, y) {
				toggle(cx, 1 + k);
				dispatch::redraw(cx, id);
				return;
			}
		}
	}

	/// Only a click inside the map starts a navigator drag (0x00555ed0).
	/// Subtract the margins left by the map's aspect ratio before passing
	/// the point to MiniMap::click.
	pub fn clicked_on_minimap(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let g = gui(cx, id);
		let view = &g.navigator;
		let (mut dx, mut dy) = (0, 0);
		if view.aspect > 1 {
			dy = (view.box_height - view.height) / 2;
		} else if view.aspect < 1 {
			dx = (view.box_width - view.width) / 2;
		}
		let r = g.navigator_rect;
		let (left, top, right, bottom) = (r[0] + dx, r[1] + dy, r[2] - dx, r[3] - dy);
		if x < left || x > right || y > bottom || y < top {
			return;
		}
		gui_mut(cx, id).dragging_navigator = 1;
		MiniMap::click(cx, id, x - left, y - top);
	}

	/// Its slot 0x78 (0x00557fe0), the left button pressed at (x, y): the
	/// map's click (GameInterface::clicked_on_minimap) on the map's box.
	pub fn left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		quiet(cx, id);
		if within(&gui_box(cx, id, 0), x, y) {
			GameInterface::clicked_on_minimap(cx, id, x, y);
		}
	}

	/// A right release also ends the navigator drag (slot 0x80, 0x00558030).
	/// The original goes on to compare (x, y) with the
	/// map's and the panel's boxes and, on the panel's, writes the box's top
	/// over its x argument, which its `ret` pops: nothing reads that slot
	/// after (its one caller, Window::right_click_event's pointer_event, is
	/// hand-written), so the rewrite stops here.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId) {
		gui_mut(cx, id).dragging_navigator = 0;
		quiet(cx, id);
	}

	/// Its slot 0x70 (0x005580a0), as the mouse leaves [guess]: a hand
	/// cursor of the system's (0x7f89, and no image) made the arrow (0x7f00)
	/// again, the players' panel drawn and the window blitted.
	pub fn drop_hand_cursor(cx: &mut UiCx<'_>, id: WindowId) {
		quiet(cx, id);
		drop_hand_cursor(cx, id);
	}

	/// While dragging on the navigator, each mouse move acts as another map
	/// click (slot 0x6c, 0x00558100). All moves update the end-turn button,
	/// player panel highlights, hover sounds, and cursor.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if gui(cx, id).dragging_navigator != 0 && within(&gui(cx, id).navigator_rect, x, y) {
			quiet(cx, id);
			GameInterface::clicked_on_minimap(cx, id, x, y);
		}
		{
			let g = gui(cx, id);
			let (left, top) = (
				g.status_left,
				(g.status_bottom - g.status_top) / 2 + g.status_top,
			);
			let on = x >= left && x <= left + 0x2f && y <= top + 0x1c && y >= top;
			gui_mut(cx, id).end_turn_hover = i32::from(on);
			if gui(cx, id).end_turn_hovered != gui(cx, id).end_turn_hover {
				if gui(cx, id).open != 0 {
					let (picture, alpha) = (
						gui(cx, id).image(if on { 40 } else { 39 }),
						gui(cx, id).image(if on { 43 } else { 42 }),
					);
					let under = screen_surface(cx);
					draw_for_hud(cx, picture, alpha, under, SurfaceAt::Form(id), left, top);
				}
				let g = gui_mut(cx, id);
				g.end_turn_hovered = g.end_turn_hover;
			}
		}
		if within(&gui(cx, id).players_toggle, x, y) {
			if gui(cx, id).toggle_hovered == 0 {
				gui_mut(cx, id).toggle_hovered = 1;
				dispatch::redraw(cx, id);
			}
		} else if gui(cx, id).toggle_hovered != 0 {
			gui_mut(cx, id).toggle_hovered = 0;
			dispatch::redraw(cx, id);
		}
		drop_hand_cursor(cx, id);
	}

	/// (0x005534c0) Its navigator drawn on `surface` with its corner at (x,
	/// y): the map's box cleared first where `surface` is its own; then,
	/// where it is open (and the map redrawn first with `redo`), the
	/// navigator's box the map's less 0x1a at the sides and 0xc above and
	/// below (and a pixel lower), a frame of its size at (x + 0x1a, y +
	/// 0xc) filled black, the lines that end the map's shape (above and
	/// below a map wider than high, at the sides of one higher than wide) in
	/// yellow, the navigator (MiniMap::redraw, with `mode`) in it and its
	/// border's sprites over it, the map's button opened and the players'
	/// panel drawn; the sight drawn again where the navigator asks.
	pub fn draw_minimap(
		cx: &mut UiCx<'_>,
		id: WindowId,
		surface: SurfaceAt,
		x: i32,
		y: i32,
		mode: u32,
		redraw: u8,
	) {
		let own = SurfaceAt::Form(id);
		if surface == own {
			let colour = clear_colour(cx, own);
			GraphicWindow::fill_area(cx, id, &mut as_rect(&gui_box(cx, id, 0)), colour);
		}
		if gui(cx, id).open == 0 {
			return;
		}
		if redraw != 0 {
			crate::main::main_screen_view::request_redraw(cx.ui);
		}
		let map_box = gui_box(cx, id, 0);
		let nav = [
			map_box[0] + 0x1a,
			map_box[1] + 0xc,
			map_box[2] - 0x1a,
			map_box[3] - 0xc + 1,
		];
		gui_mut(cx, id).navigator_rect = nav;
		let (left, top) = (x + 0x1a, y + 0xc);
		let right = (nav[2] - nav[0]) + left;
		let bottom = (nav[3] - nav[1]) + top;
		// The frame, where the original's frame has it, as its address is
		// passed on.
		let mut frame = UiRect {
			left,
			top,
			right,
			bottom,
		};
		GraphicWindow::fill_area(cx, id, &mut frame, 0x8000_0000);
		let line = |cx: &mut UiCx<'_>, x1: i32, y1: i32, x2: i32, y2: i32| {
			cx.with_surface(own, |calls, s| {
				s.line(
					civ3_engine::pcx::BufferOwner::es(calls),
					x1 as u32,
					y1 as u32,
					x2 as u32,
					y2 as u32,
					0x80007fff,
				)
			});
		};
		let view = &gui(cx, id).navigator;
		let (aspect, box_width, box_height, width, height) = (
			view.aspect,
			view.box_width,
			view.box_height,
			view.width,
			view.height,
		);
		if aspect > 1 {
			let dy = (box_height - height) / 2;
			line(cx, left, top + dy - 1, right, top + dy - 1);
			line(cx, left, bottom - dy, right, bottom - dy);
		} else if aspect < 1 {
			let dx = (box_width - width) / 2;
			line(cx, left + dx - 1, top, left + dx - 1, bottom);
			line(cx, right - dx, top, right - dx, bottom);
		}
		let asks = MiniMap::redraw(cx, id, surface, &frame, mode);
		let (border, alpha) = (gui(cx, id).image(56), gui(cx, id).image(57));
		let under = screen_surface(cx);
		draw_for_hud(cx, border, alpha, under, own, x, y);
		let map = gui(cx, id).map_button.id;
		dispatch::show(cx, map, 0);
		if asks {
			cx.ui.animator_mut().sight_redraw = 1;
		}
		GameInterface::draw_players_panel(cx, id);
	}

	/// (0x00553450) Its panel cleared (clear_panel).
	pub fn clear_panel(cx: &mut UiCx<'_>, id: WindowId) {
		clear_panel(cx, id);
	}

	/// Its slot 0x58 (0x00558400), its paint, where it shows: the selected
	/// unit's id kept (and the picture's unit forgotten where it changed),
	/// the menu's buttons opened, its animation and players' panel drawn in
	/// a network game or a hotseat one, the unit box drawn, the panel
	/// cleared (as GameInterface::clear_panel) and the navigator drawn in the
	/// map's box.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		let unit = screen_unit(cx);
		let unit_id = unit.map_or(-1, |u| cx.gs.units[u].id);
		if unit_id != gui(cx, id).painted_unit {
			let g = gui_mut(cx, id);
			g.painted_unit = unit_id;
			g.picture_unit = -1;
		}
		GameInterface::draw_menu(cx, id);
		if is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0 {
			GameInterface::draw_chat(cx, id);
			GameInterface::draw_players_panel(cx, id);
		}
		GameInterface::draw_leader_and_unit_info(cx, id);
		clear_panel(cx, id);
		let (left, top) = (gui(cx, id).boxes[0][0], gui(cx, id).boxes[0][1]);
		GameInterface::draw_minimap(cx, id, SurfaceAt::Form(id), left, top, 0, 0);
	}

	/// (0x005537b0) Where it is open, its menu's, Civilopedia's and
	/// advisors' buttons each opened where not shown, else refreshed.
	pub fn draw_menu(cx: &mut UiCx<'_>, id: WindowId) {
		if gui(cx, id).open == 0 {
			return;
		}
		let g = gui(cx, id);
		let buttons = [
			g.menu_button.id,
			g.civilopedia_button.id,
			g.advisors_button.id,
		];
		for b in buttons {
			if Window::shown(cx, b) == 0 {
				dispatch::show(cx, b, 0);
			} else {
				dispatch::redraw(cx, b);
			}
		}
	}

	/// End the drag even if the pointer left the navigator (slot 0x7c).
	pub fn handle_left_up(cx: &mut UiCx<'_>, id: WindowId) {
		gui_mut(cx, id).dragging_navigator = 0;
	}

	/// Its deleting destructor (its vtable's slot 0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		GameInterface::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// Its surface part's (0x0066b558's slot 0xc), of the interface the
	/// part (at its 0x274) is of.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		GameInterface::delete_instance(cx, id, free);
	}
}

#[cfg(test)]
mod tests {
	use std::fmt::Write;

	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	use super::*;
	use crate::state::InterfaceState;

	/// Checks `GameInterface::place_boxes`, `init_player_list`, and `unit_action_flag`
	/// across eight screen sizes (and command words 0..=6 at bits -1..=19) on
	/// zeroed storage against their expected rectangles, flags, and command bits.
	#[test]
	fn boxes_players_panel_and_commands() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let gui = cx.ui.game_interface();
		let sizes = [
			(640, 480),
			(800, 600),
			(1024, 768),
			(1152, 864),
			(1280, 1024),
			(1600, 1200),
			(1920, 1080),
			(2560, 1440),
		];
		let mut out = String::new();
		for (width, height) in sizes {
			let g = gui_mut(cx, gui);
			g.boxes_placed = 0;
			g.players_expanded = 0;
			g.toggle_hovered = 0;
			cx.gs.scenario.screen_width = width;
			cx.gs.scenario.screen_height = height;
			GameInterface::place_boxes(cx, gui);
			GameInterface::init_player_list(cx, gui);
			let interface = cx.ui.windows.part::<GameInterface>(gui);
			let four = |out: &mut String, name: &str, v: &[i32; 4]| {
				writeln!(out, "{name} {} {} {} {}", v[0], v[1], v[2], v[3]).unwrap();
			};
			writeln!(out, "{width} {height}").unwrap();
			let status = [
				interface.status_left,
				interface.status_top,
				interface.status_right,
				interface.status_bottom,
			];
			four(&mut out, "status", &status);
			for b in &interface.boxes {
				four(&mut out, "box", b);
			}
			four(&mut out, "toggle", &interface.players_toggle);
			four(
				&mut out,
				"multiplayer_clock_box",
				&interface.multiplayer_clock_box,
			);
			for m in &interface.players_marks {
				four(&mut out, "mark", m);
			}
			for r in &interface.player_color_boxes {
				four(&mut out, "row", r);
			}
			writeln!(
				out,
				"flags {} {} {}",
				interface.players_expanded, interface.toggle_hovered, interface.boxes_placed
			)
			.unwrap();
			if (width, height) == (1024, 768) {
				assert_eq!(status, [725, 492, 1019, 768]);
				assert_eq!(interface.boxes[1], [292, 654, 732, 718]);
				assert_eq!(interface.players_toggle, [846, 19, 886, 49]);
			}
		}
		for w in 0..7u32 {
			for k in -1..20 {
				writeln!(
					out,
					"command {w} {k} {:08x}",
					GameInterface::unit_action_flag(w, k)
				)
				.unwrap();
			}
		}
		civ3_game::testing::assert_expected(
			"main_gui_expected.txt",
			&out,
			include_str!("main_gui_expected.txt"),
		);
	}
}
