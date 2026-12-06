//! The main screen's interface (C3X's Main_GUI;
//! `crate::main_screen::MainGui`): its unit command buttons, set up for
//! the selected unit, what its buttons do, a click on the unit's status
//! panel, its boxes, its players' panel, its log's messages, its
//! navigator, and its life.
//!
//! Its colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
//! for each, even for black, which answers 0.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source as literals;
use civ3_base::x86::ftol;
use civ3_core::timer::milliseconds;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Clip, Surface};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::biq::unit_type::UnitType;
use civ3_game::game::clamp_int;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_unit, scenario, units::Stack};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_espionage::EspionageState;
use crate::advisor_spaceship::Spaceship;
use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::{window_close, window_open};
use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::ProgressWindow;
use crate::engine::window::message_pump::flush_paint_messages;
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::game_menu::GameMenu;
use crate::main::main_screen::{label_at, reset_gui_timer};
use crate::main_screen::{CommandButton, MainGui, MainScreen, NoticeAction};
use crate::map_view::MapView;
use crate::palace_view::PalaceView;
use crate::popup::{GamePopup, Popup};
use crate::state::{EngineCalls, InterfaceState, UiCx};
use crate::victory_status::VictoryStatus;

mod source_literals {
	civ3_base::literal!(pub interface_box_layout: [i32; 49] = [
		-5, 0, 294, 276, 2, 2, 0, 5, 0, 281, 131, 0,
		2, 0, 0, -50, 440, 64, 1, 2, 0, -25, 0, 64,
		440, 2, 1, 0, 0, 100, 300, 300, 0, 0, 0, 0,
		12, 470, 224, 2, 0, 0, 0, 0, 284, 121, 0, 0,
		1111490560
	]);
	civ3_base::string!(pub str_captive = b"!!!");
	civ3_base::string!(pub str_dashes = b" -- ");
	civ3_base::string!(pub str_dot_space = b". ");
	civ3_base::string!(pub str_ellipsis_close_paren = b"...)");
	civ3_base::string!(pub str_ellipsis_colon = b"...: ");
	civ3_base::string!(pub str_menu_main = b"MENU_Main");
	civ3_base::string!(pub str_space_open_paren = b" (");
}

/// The commands that a network game's button issues as it does outside
/// one, those whose target the player picks on the map and such.
const issued_alike: [u32; 17] = [
	0x10, 0x10000010, 0x10000020, 0x40000008, 0x40000010, 0x40000004, 0x40000002, 0x40001000,
	0x40002000, 0x30000002, 0x30000008, 0x40010000, 0x40008000, 0x30000001, 0x10000004, 0x30000010,
	0x10000001,
];

fn gui<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainGui {
	cx.ui.windows.part::<MainGui>(id)
}

fn gui_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainGui {
	cx.ui.windows.part_mut::<MainGui>(id)
}

fn screen_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.current_unit_holder
		.current_unit
}

/// The main screen's own surface (MainScreen::surface).
fn screen_surface(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Form(cx.ui.main_screen.id)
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
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_clear_colour(),
		None => 0xff,
	}
}

/// `f` given the surface at `at` to read beside the engine's calls: an
/// engine surface lent out of its arena, or a form's own.
fn lend<T>(
	calls: &mut EngineCalls<'_>,
	ui: &InterfaceState,
	at: SurfaceAt,
	f: impl FnOnce(&mut EngineCalls<'_>, &Surface) -> T,
) -> T {
	match at {
		SurfaceAt::Engine(surface) => calls.with_surface(surface, |calls, s| f(calls, s)),
		SurfaceAt::Form(form) => f(calls, &ui.windows.part::<Form>(form).surface),
	}
}

/// `f` given the sprite, lent out of the engine's arena, and the surface at
/// `dest` to draw it onto.
pub(crate) fn sprite_onto<T>(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	dest: SurfaceAt,
	f: impl FnOnce(&mut EngineCalls<'_>, &mut Sprite, &Surface) -> T,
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
/// `under`'s pixels (Sprite::draw_for_hud).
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
						let es = civ3_engine::pcx::SurfaceOwner::es(calls);
						s.draw_for_hud(es, Some(a), Some(u), Some(o), x as u32, y as u32, None)
					})
				})
			})
		})
	});
}

/// A sprite drawn through `mask` (Sprite::draw_masked).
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
					let es = civ3_engine::pcx::SurfaceOwner::es(calls);
					s.draw_masked(es, Some(m), Some(d), x as u32, y as u32, None)
				})
			})
		})
	});
}

/// A surface's fonts set (Surface::set_font).
fn set_font(
	cx: &mut UiCx<'_>,
	at: SurfaceAt,
	font: Option<DrawingFontRef>,
	braces: Option<DrawingFontRef>,
	brackets: Option<DrawingFontRef>,
) {
	cx.with_surface(at, |calls, s| {
		s.set_font(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			font,
			braces,
			brackets,
			None,
		)
	});
}

fn set_style0(cx: &mut UiCx<'_>, at: SurfaceAt, colour: u32, shadow: u32) {
	at.get(cx).set_style0(colour, shadow, 2, 2);
}

fn text_width(cx: &mut UiCx<'_>, at: SurfaceAt, text: &[u8]) -> i32 {
	Surface::text_width(cx, at, Some(text)) as i32
}

/// A button's pictures, the interface's sprites of `first` and the two
/// after it, and its alpha's.
fn set_images(cx: &mut UiCx<'_>, id: WindowId, b: WindowId, first: u32, alpha: u32) {
	let images: [SpriteRef; 3] = std::array::from_fn(|k| gui(cx, id).image(first + k as u32));
	let alpha = gui(cx, id).image(alpha);
	let button = cx.ui.windows.part_mut::<Button>(b);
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

/// Its panel's box filled with its surface's clear colour (0xff without a
/// jgl surface); and its command buttons set up again where it is open or
/// the first byte of the seventh dword of interface_box_layout's record 1
/// + its mode (not read by MainGui::place_boxes) is set [what: not known].
fn clear_panel(cx: &mut UiCx<'_>, id: WindowId) {
	let colour = clear_colour(cx, SurfaceAt::Form(id));
	let mut rect = as_rect(&panel_box(cx, id));
	Form::fill_area(cx, id, &mut rect, colour);
	let mode = gui(cx, id).units_control as u32;
	let layout = source_literals::interface_box_layout.get();
	if gui(cx, id).open != 0 || layout[(7 * (1 + mode) + 6) as usize] as u8 != 0 {
		MainGui::set_up_command_buttons(cx, id);
	}
}

/// A hand cursor of the system's (0x7f89, and no image) made the arrow
/// (0x7f00) again, the players' panel drawn and the window blitted.
fn drop_hand_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	let w = cx.ui.windows.window(id);
	if w.cursor_214.is_some() || w.cursor_image.is_some() || w.system_cursor != 0x7f89 {
		return;
	}
	Window::set_cursor(cx, id, 0x7f00);
	MainGui::draw_players_panel(cx, id);
	Form::blit(cx, id);
}

/// What each of its mouse's slots does first: its tooltip hidden and its
/// timer reset.
fn quiet(cx: &mut UiCx<'_>, id: WindowId) {
	tooltip_hide(cx);
	reset_gui_timer(cx, id);
}

impl MainGui {
	/// A button of the main screen's interface pressed (0x005577f0, C3X's
	/// Main_GUI_handle_button_press): below 0x2a a command button, whose
	/// command is issued (in a network game sent for the commands that need
	/// no tile); above, the interface's own (MainGui::first_button on): the
	/// map's navigator, the diplomacy, espionage [guess], palace, victory,
	/// spaceship screens, 0x558700 [guess: the game's menu], the menu, the
	/// Civilopedia, the advisors, the navigator's cities and units and their
	/// modes, and the group's moves.
	pub fn button_press(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		let screen = cx.ui.main_screen.id;
		if button < MainGui::first_button {
			tooltip_hide(cx);
			reset_gui_timer(cx, id);
			if !is_multiplayer(cx.gs) {
				let command = button_command(cx, id, button);
				MainScreen::issue_command(cx, screen, command, None);
				return;
			}
			let Some(unit) = screen_unit(cx) else {
				return;
			};
			let command = button_command(cx, id, button);
			if issued_alike.contains(&command) {
				MainScreen::issue_command(cx, screen, command, Some(unit));
				return;
			}
			let unit_id = cx.gs.units[unit].id;
			if command == 8 {
				if MainScreen::confirm_disband(cx, screen, unit) != 0 {
					crate::net::senders::send_unit_command(cx, unit_id, command);
				}
			} else if command == 0x20000002 {
				crate::net::mp_queries::queue_build_city(cx);
			} else if command == 2 {
				crate::net::mp_screens::unit_wait(cx);
			} else {
				crate::net::senders::send_unit_command(cx, unit_id, command);
			}
			return;
		}
		match button - MainGui::first_button {
			0 => {
				// The map's navigator between its two kinds [guess:
				// political and physical], redrawn, and its button's text and
				// tooltip.
				let mut rect = as_rect(&gui(cx, id).navigator_rect);
				MapView::toggle_navigator(cx, id);
				MapView::draw(cx, id, SurfaceAt::Form(id), &mut rect, 1);
				Form::redraw_rect(cx, id, Some(&mut rect), 0);
				let g = gui(cx, id);
				let first = g.navigator.shown == Some(g.navigator.territory.0);
				let b = g.map_button.id;
				let text = g.labels[if first { 0 } else { 1 }];
				let tooltip = g.labels[if first { 8 } else { 9 }];
				Button::set_text(cx, b, Some(text.view()));
				Button::set_tooltip(cx, b, Some(tooltip.view()));
				dispatch::refresh(cx, b);
			}
			1 => {
				let form = cx.ui.diplomacy_form.id;
				DiplomacyForm::do_diplomacy(cx, form, -1, 0, -1, 1, 0, 0, None, None);
			}
			2 => {
				let espionage = cx.ui.espionage_screen.id;
				EspionageState::open_on(cx, espionage, -1);
			}
			3 => {
				if cx.gs.scenario.game_setup.unknown_1a72 == 0 {
					let view = cx.ui.palace_view.id;
					let player = cx.ui.screen_player();
					PalaceView::show(cx, view, player);
				}
			}
			4 => {
				let status = cx.ui.victory_status.id;
				VictoryStatus::show(cx, status);
			}
			5 => {
				let spaceship = cx.ui.spaceship_screen.id;
				Spaceship::update(cx, spaceship, 0);
			}
			6 => civ3_game::game_start::game_start_single(&mut cx.rules()),
			7 => {
				let menu = cx.ui.game_menu.id;
				GameMenu::show(cx, menu);
			}
			8 => {
				let civilopedia = cx.ui.civilopedia.id;
				Civilopedia::open_entry(cx, civilopedia, source_literals::str_menu_main.get(), 1);
			}
			9 => {
				// The advisors, modal; a key they ended with is posted to the
				// window again.
				let advisors = cx.ui.advisors.id;
				cx.ui.windows.part_mut::<AdvisorsForm>(advisors).key_after = 0;
				window_open(cx, advisors, 0);
				AdvisorsForm::refresh_shown(cx, advisors);
				crate::popup::popup_reset::close_popups(cx, false);
				dispatch::run(cx, advisors, 0, None, None);
				let key = cx.ui.windows.part::<AdvisorsForm>(advisors).key_after as u32;
				if key != 0 {
					civ3_window::post_key_down(key);
					cx.ui.windows.part_mut::<AdvisorsForm>(advisors).key_after = 0;
				}
			}
			10 => {
				let mode = gui(cx, id).city_mode;
				MainScreen::zoom_key(cx, screen, 1, mode);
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
				Button::set_tooltip(cx, b, Some(tooltip.view()));
				dispatch::refresh(cx, b);
			}
			12 => {
				let mode = gui(cx, id).city_mode;
				MainScreen::zoom_key(cx, screen, 0, mode);
			}
			13 => {
				let mode = gui(cx, id).unit_mode;
				MainScreen::bracket_key(cx, screen, 1, mode);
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
				Button::set_tooltip(cx, b, Some(tooltip.view()));
				dispatch::refresh(cx, b);
			}
			15 => {
				let mode = gui(cx, id).unit_mode;
				MainScreen::bracket_key(cx, screen, 0, mode);
			}
			16 | 17 => {
				// The group's move, of all its units or of those like the
				// unit only: the two buttons' pictures show which.
				let Some(unit) = screen_unit(cx) else {
					return;
				};
				let like = button - MainGui::first_button == 17;
				gui_mut(cx, id).like_units = i32::from(like);
				let g = gui(cx, id);
				let (group, same) = (g.navigator_buttons[6].id, g.navigator_buttons[7].id);
				let group_images: [SpriteRef; 3] =
					std::array::from_fn(|k| g.image(if like { 15 + k as u32 } else { 17 }));
				let group_alpha = g.image(18);
				let same_images: [SpriteRef; 3] =
					std::array::from_fn(|k| g.image(if like { 21 } else { 19 + k as u32 }));
				let same_alpha = g.image(22);
				let b = cx.ui.windows.part_mut::<Button>(group);
				b.images = group_images.map(Some);
				b.alpha = Some(group_alpha);
				dispatch::refresh(cx, group);
				let b = cx.ui.windows.part_mut::<Button>(same);
				b.images = same_images.map(Some);
				b.alpha = Some(same_alpha);
				dispatch::refresh(cx, same);
				MainScreen::group_move(cx, screen, unit, u8::from(like));
			}
			_ => {}
		}
	}

	/// The group's moves' two buttons back to their own pictures, the like
	/// units' first, each refreshed (the group's a tail call), and the
	/// group's move of a type undone (-1).
	pub fn reset_group_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		gui_mut(cx, id).like_units = -1;
		let g = gui(cx, id);
		let (group, same) = (g.navigator_buttons[6].id, g.navigator_buttons[7].id);
		set_images(cx, id, same, 19, 22);
		dispatch::refresh(cx, same);
		set_images(cx, id, group, 15, 18);
		dispatch::refresh(cx, group);
	}

	/// (0x00550930) The command of word `w` (its top four bits) and of bit
	/// index `k` in it, as its buttons are set up: 7 of word 0, 13 of word
	/// 1, 17 of words 2 and 4 and 5 of word 3, each its own bit but word 1's
	/// last three (0x8000, 0x100000 and 0x200000); 0 past them or for
	/// another word. Its callers count k up from 0.
	pub fn command_at(w: u32, k: i32) -> u32 {
		const word1: [u32; 13] = [
			0x10000001, 0x10000002, 0x10000004, 0x10000008, 0x10000010, 0x10000020, 0x10000040,
			0x10000080, 0x10000100, 0x10000200, 0x10008000, 0x10100000, 0x10200000,
		];
		const count: [u32; 5] = [7, 13, 17, 5, 17];
		if w > 4 || k as u32 >= count[w as usize] {
			return 0;
		}
		if w == 1 {
			word1[k as usize]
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
	pub fn command_tooltip(cx: &mut UiCx<'_>, id: WindowId, slot: i32) -> Vec<u8> {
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
		if command == 0x10000100 {
			s.push(b' ');
			s.extend_from_slice(&label(cx, 0xf7));
			s.push(b' ');
			let unit = screen_unit(cx).expect("the selected unit's buttons");
			let r#type = Unit::upgrade_type(cx.gs, unit);
			s.extend_from_slice(scenario::unit_type(cx.gs, r#type).name.view());
			return done(cx, &s);
		}
		// The worker jobs' commands, by the job their turns are of.
		const jobs: [(u32, i32); 13] = [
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
		let Some(&(_, job)) = jobs.iter().find(|j| j.0 == command) else {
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
	pub fn set_up_command_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let buttons: [WindowId; 42] = std::array::from_fn(|k| gui(cx, id).command_buttons[k].id);
		for b in buttons {
			dispatch::close(cx, b);
		}
		let Some(unit) = screen_unit(cx) else {
			return;
		};
		let r#type = cx.gs.units[unit].r#type;
		let actions = scenario::unit_type(cx.gs, r#type).actions;
		let word = |w: u32| actions[w as usize] & UnitType::action_bits;
		// The unit's type has the command and the unit can carry it out now.
		let offered = |cx: &mut UiCx<'_>, command: u32| {
			let w = actions[(command >> 28) as usize];
			w & command & UnitType::action_bits != 0
				&& Unit::can_perform_command(&mut cx.rules(), unit, command)
		};
		let all_orders = cx.gs.game.preferences & 0x10000000 != 0;
		let mix = |bit: u32| all_orders && actions[UnitType::actions_mix as usize] & bit != 0;
		let can = |cx: &mut UiCx<'_>, command: u32| {
			Unit::can_perform_command(&mut cx.rules(), unit, command)
		};
		// The buttons go in three rows of 14, the bottom one's from 0x1c,
		// each row's centred; a command's text and pictures are by its index
		// among all 59 (CommandButton::text).
		let place = |cx: &mut UiCx<'_>, slot: i32, command: u32, index: u32| {
			let b = gui(cx, id).command_buttons[slot as usize].id;
			let images = {
				let g = gui(cx, id);
				[
					g.image(MainGui::command_images + index),
					g.image(MainGui::command_images + MainGui::command_row + index),
					g.image(MainGui::command_images + 2 * MainGui::command_row + index),
				]
			};
			let alpha = gui(cx, id).image(MainGui::alpha_image);
			let under = screen_surface(cx);
			let cb = cx.ui.windows.part_mut::<CommandButton>(b);
			cb.command = command;
			cb.text = (index + 6) as i32;
			cb.button.images = images.map(Some);
			cb.button.alpha = Some(alpha);
			cb.button.unknown_664 = Some(under);
			let tip = MainGui::command_tooltip(cx, id, slot);
			Button::set_tooltip(cx, b, Some(&tip));
			cx.ui.windows.part_mut::<Button>(b).unknown_630 = 0;
			dispatch::open(cx, b, 0);
		};
		let start = |n: i32, row: i32| {
			let at = (0xe - n) / 2 + row;
			if at < row + 1 { row } else { at }
		};
		// The bottom row: the orders, and the sentry's wait of the mix.
		let mut n = 0;
		if word(UnitType::orders) != 0 {
			for k in 0..7 {
				if offered(cx, 1u32 << k) {
					n += 1;
				}
			}
		}
		if mix(1) && can(cx, 0x40000001) {
			n += 1;
		}
		let mut slot = start(n, 0x1c);
		if word(UnitType::orders) != 0 {
			for k in 0..7u32 {
				if offered(cx, 1u32 << k) {
					place(cx, slot, 1u32 << k, k);
					slot += 1;
				}
			}
		}
		if mix(1) && can(cx, 0x40000001) {
			place(cx, slot, 0x40000001, 42);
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
			word: UnitType::special_actions,
			count: 13,
			index: 7,
		};
		let workers = Group {
			word: UnitType::worker_actions,
			count: 17,
			index: 20,
		};
		let air = Group {
			word: UnitType::air_missions,
			count: 5,
			index: 37,
		};
		let mixed = Group {
			word: UnitType::actions_mix,
			count: 17,
			index: 42,
		};
		let count = |cx: &mut UiCx<'_>, g: &Group, left_out: fn(u32) -> bool| {
			let mut m = 0;
			if word(g.word) != 0 {
				for k in 0..g.count {
					let command = MainGui::command_at(g.word, k);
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
					let command = MainGui::command_at(g.word, k);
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
			command == 0x40000001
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
	pub fn click_status_panel(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		// The tile's next unit's slot, which the walk of its units keeps
		// where the original's frame has it.
		let mut next = 0i32;
		let screen = cx.ui.main_screen.id;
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
				MainScreen::select_unit(cx, screen, None, 0);
				if sent || is_multiplayer(cx.gs) {
					crate::net::senders::send_end_turn(cx);
				} else {
					cx.ui.windows.part_mut::<MainScreen>(screen).turn_waiting = 0;
				}
			};
			if let Some(unit) = screen_unit(cx) {
				if in_box {
					end_turn(cx, false);
				} else {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					MainScreen::center_on(cx, screen, ux, uy, 0, 0, 0);
				}
				return;
			}
			let waiting = cx.ui.windows.part::<MainScreen>(screen).turn_waiting != 0;
			if gui(cx, id).unknown_584 != 0 && waiting {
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
		let carried = |cx: &UiCx<'_>| Unit::carried_count(cx.gs, unit);
		let shown = carried(cx) + 1;
		let span = right - left;
		let mut step = width;
		if shown > 1 && shown * width > span {
			let fit =
				civ3_base::x86::checked_div(span - width, shown - 1, "MainGui::click_status_panel");
			step = if width < 1 {
				1
			} else if fit < 1 {
				1
			} else if fit > width {
				width
			} else {
				fit
			};
		}
		let mut k = civ3_base::x86::checked_div(x - left, step, "MainGui::click_status_panel");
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
					if left_moves >= 0
						&& left_moves != 0
						&& Unit::containing_army(cx.gs, v).is_none()
					{
						Unit::wake(&mut cx.rules(), v);
						MainScreen::select_unit(cx, screen, Some(v), 0);
					}
					dispatch::refresh(cx, id);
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
	pub fn draw_passengers(cx: &mut UiCx<'_>, id: WindowId) {
		// The tile's next unit's slot and the colours, where the original's
		// frame has them, as their addresses are passed on.
		let mut next = 0i32;
		let mut colours = [0u8; 512];
		let unit = screen_unit(cx).expect("the selected unit's passengers");
		if gui(cx, id).picture_unit == -1 {
			gui_mut(cx, id).picture_unit = cx.gs.units[unit].id;
		}
		let icon_of = |cx: &mut UiCx<'_>, u: UnitRef, owner: i32| {
			let r#type = cx.gs.units[u].r#type;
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
		let shown = Unit::carried_count(cx.gs, unit) + 1;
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
			if let Some(v) = find_unit(cx.gs, unit_id)
				&& (cx.gs.units[v].id == cx.gs.units[unit].id
					|| cx.gs.units[v].container == cx.gs.units[unit].id)
			{
				let owner = cx.gs.units[v].owner;
				let sprite = icon_of(cx, v, owner);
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
					let palette = cx.es.jgl_state.sprites[jgl].get_palette();
					if let Some(palette) = palette {
						cx.es.jgl_state.palettes[palette].set_entries(&colours, 0, 0x40);
					}
				}
				draw(cx, sprite, surface, x, top);
				if cx.gs.units[v].id == gui(cx, id).picture_unit {
					let (mw, mh) = (cx.es.sprites[own].width, cx.es.sprites[own].height);
					cx.with_surface(surface, |calls, s| {
						s.draw_frame_at(
							civ3_engine::pcx::SurfaceOwner::es(calls),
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
	/// units it carries (MainGui::draw_passengers), where it carries any.
	pub fn draw_unit_picture(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		let selected = screen_unit(cx).expect("the selected unit's picture");
		if Unit::carried_count(cx.gs, selected) as u32 != 0 {
			MainGui::draw_passengers(cx, id);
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
			cx.gs.units[unit].animation.player.loaded_sprite();
			crate::map::unit_draw::unit_draw_still(cx, unit, surface, &rect);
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
	pub fn unit_strengths(cx: &mut UiCx<'_>, unit: UnitRef) -> Vec<u8> {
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
		if !Unit::has_ability(cx.gs, unit, UnitType::immobile as i32) {
			let used = cx.gs.units[unit].moves_used;
			let left = (Unit::max_move_points(cx.gs, unit) - used).clamp(0, 9999);
			// A move's points (the rules' road movement rate), by which the
			// original's idiv traps.
			let rate = cx.gs.scenario.rules.road_movement_rate;
			let whole =
				|points: i32| civ3_base::x86::checked_div(points, rate, "MainGui::unit_strengths");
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
		.part::<AdvisorsForm>(cx.ui.advisors.id)
		.advisor_pictures[index as usize]
		.0
}

impl MainGui {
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
			|cx: &UiCx<'_>, k: u32| gui(cx, id).image(MainGui::player_list_images + k);
		let box4 = gui(cx, id).boxes[4];
		let colour = clear_colour(cx, surface);
		Form::fill_area(cx, id, &mut as_rect(&box4), colour);
		let font = font_get(cx, 0xc, 0);
		set_font(cx, surface, font, None, None);
		let g = gui(cx, id);
		if g.open != 0 && g.notice_shown != 0 && g.notice_advisor < 6 {
			let picture = advisor_picture(cx, id);
			draw(cx, picture, surface, 0x352, 0);
		}
		let (x, y) = (box4[0], box4[1]);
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
				civ3_engine::pcx::SurfaceOwner::es(calls),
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
			temp_number(cx, score);
			let text = temp(cx);
			Surface::draw_text_right(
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
			temp_append(cx, source_literals::str_dot_space.get());
			let leader = Player::leader_name(&mut cx.rules(), player);
			temp_append(cx, &leader);
			temp_append(cx, source_literals::str_space_open_paren.get());
			let noun = Player::civ_noun(&mut cx.rules(), player);
			temp_append(cx, &noun);
			temp_append(cx, literals::str_close_paren.get());
			let room = name_end - x - 0x2e;
			if temp_width(cx, surface) <= room {
				return;
			}
			let cut = source_literals::str_ellipsis_close_paren.get();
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
			cx.gs.game.player_bits & (1u32 << (cx.gs.players[player as usize].id as u32 & 31)) != 0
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
					if cx.gs.mp_object.player_marks[n] != 0 {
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
		let waiting = cx.gs.mp_object.waiting != 0;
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
							civ3_engine::pcx::SurfaceOwner::es(calls),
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
				let colour = Player::civ_color(&mut cx.rules(), k);
				let mut row_box = as_rect(&gui(cx, id).players_rows[row]);
				Form::fill_area(cx, id, &mut row_box, colour);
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
						let turn = cx.gs.mp_object.turn_player == k;
						if turn && !waiting {
							if human(cx, k) {
								ready(cx, &mut name_end)
							} else {
								plain(cx, &mut name_end)
							}
						} else if !waiting {
							plain(cx, &mut name_end);
						} else if human(cx, k) {
							plain(cx, &mut name_end);
						} else {
							ready(cx, &mut name_end);
						}
					}
					0 => {
						let done = cx.gs.mp_object.turn_done[k as usize] != 0;
						if !done && human(cx, k) && !waiting {
							ready(cx, &mut name_end);
						} else if waiting && !human(cx, k) {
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
				let dropped = cx.gs.mp_object.dropped[k as usize] != 0;
				set_style0(
					cx,
					surface,
					if dropped { 0x80007c00 } else { 0x80000000 },
					0xffffffff,
				);
				let text = temp(cx);
				Surface::draw_text(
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
			let colour = Player::civ_color(&mut cx.rules(), screen_player);
			let mut row_box = as_rect(&gui(cx, id).players_rows[0]);
			Form::fill_area(cx, id, &mut row_box, colour);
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
					if cx.gs.mp_object.turn_begun != 0 {
						ready(cx, &mut name_end)
					} else {
						plain(cx, &mut name_end)
					}
				}
				0 => {
					if cx.gs.mp_object.turn_done[screen_player as usize] != 0 {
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
			Surface::draw_text(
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
		let mp = &cx.gs.mp_object;
		let span = mp.progress_to - mp.progress_from;
		let mut bar = ftol(if span != 0 {
			f64::from(mp.step - mp.progress_from) / f64::from(span) * 48.0
		} else {
			0.0
		});
		if bar > 0x30 {
			bar = 0x30;
		}
		let divider = gui(cx, id).player_list_divider.0;
		for i in 0..bar {
			draw(cx, divider, surface, x + 0x151 + i, bar_y);
		}
		if cx.gs.game.is_offline_mp != 0 {
			return;
		}
		temp_clear(cx);
		if cx.gs.mp_object.paused != 0 {
			let text = label_at(cx, 0x88);
			temp_append(cx, &text);
		} else {
			let mp = &mut cx.gs.mp_object;
			if mp.clock_started != 0 {
				mp.clock = mp.clock + milliseconds().wrapping_sub(mp.clock_started) as i32;
				mp.clock_started = milliseconds();
			}
			let total = mp.clock / 1000;
			let (seconds, hours, minutes) = (total % 60, total / 60 / 60, total / 60 % 60);
			if hours != 0 || minutes != 0 {
				if hours != 0 {
					temp_number(cx, hours);
					temp_append(cx, crate::source_literals::str_colon_short.get());
				}
				if minutes < 10 && hours > 0 {
					temp_number(cx, 0);
				}
				temp_number(cx, minutes);
			}
			temp_append(cx, crate::source_literals::str_colon_short.get());
			if seconds < 10 {
				temp_number(cx, 0);
			}
			temp_number(cx, seconds);
		}
		let font = font_get(cx, 0xa, 0);
		set_font(cx, surface, font, None, None);
		let mut rect = as_rect(&gui(cx, id).players_box_13f28);
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
	}

	/// (0x00554860) The status panel's unit and turn box: the panel (from
	/// 10 above its top) cleared; with the interface open, its frame
	/// (picture 54, its alpha 55), the buttons (MainGui::open_buttons) and
	/// the global warming's picture (237 to 239 by its level). With a unit
	/// selected, the unit's picture (MainGui::draw_unit_picture) of the unit
	/// the picture is of (picture_unit, else the selected one), and its
	/// lines in the 12-point font: its name (its own, else its type's) with
	/// its nation's formal name in brackets where it is not its owner's; its
	/// experience, with "*" where it made a leader and "!!!" where it holds
	/// a captive, where it has an attack or a defence; its strengths
	/// (MainGui::unit_strengths); and the city or terrain (or landmark) of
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
	pub fn draw_unit_box(cx: &mut UiCx<'_>, id: WindowId) {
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
			Form::fill_area(cx, id, &mut rect, colour);
		};
		// The surface's font set, and its baseline's height.
		let font = |cx: &mut UiCx<'_>, f: Option<DrawingFontRef>| {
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
			let left = gui(cx, id).status_left;
			Surface::draw_text_right_in_width(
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
			let left = gui(cx, id).status_left;
			Surface::draw_text_centered(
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
			MainGui::open_buttons(cx, id);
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
				MainGui::draw_unit_picture(cx, id, unit);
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
					temp_append(cx, literals::str_space.get());
					temp_append(cx, literals::str_open_paren.get());
					let p = scenario::civilization(cx.gs, race).player(cx.gs) as u32;
					let formal = Player::civ_formal_name(&mut cx.rules(), p as i32);
					temp_append(cx, &formal);
					temp_append(cx, literals::str_close_paren.get());
				}
				right_in(cx, y - 7);
				if Unit::attack_strength(cx.gs, selected) > 0
					|| Unit::defence_strength(cx.gs, selected) > 0
				{
					temp_clear(cx);
					lines = 1;
					let experience = cx.gs.units[unit].experience;
					let name = scenario::record(&cx.gs.scenario.experience, experience)
						.name
						.view()
						.to_vec();
					temp_append(cx, &name);
					if cx.gs.units[unit].status & Unit::made_leader == Unit::made_leader {
						temp_append(cx, crate::source_literals::str_star.get());
					}
					if cx.gs.units[unit].captive_race != -1 {
						temp_append(cx, source_literals::str_captive.get());
					}
					right_in(cx, y - 1 + height);
				}
				let strengths = MainGui::unit_strengths(cx, unit);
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
							terrain.get_landmark_name().to_vec()
						} else {
							terrain.get_name().to_vec()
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
						civ3_game::audio_policy::play_sound_effect(&mut cx.rules(), 0x1b);
					}
					gui_mut(cx, id).end_turn_alerts += 1;
					let text = label_at(cx, 0x35c);
					temp_append(cx, &text);
					gui_mut(cx, id).end_turn_picture = 2;
				};
				let blink = cx.ui.windows.part::<MainScreen>(cx.ui.main_screen.id).blink;
				let mut shown = true;
				if is_multiplayer(cx.gs) {
					let r#type = civ3_game::interface::Network::game_type(cx.ui);
					let sp = me as u32;
					shown = if r#type == 1 {
						cx.gs.mp_object.turn_player == sp as i32
					} else {
						r#type == 0 && cx.gs.mp_object.turn_done[sp as usize] == 0
					};
					if shown {
						gui_mut(cx, id).unknown_584 = 1;
						if cx.gs.mp_object.waiting != 0 {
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
						gui_mut(cx, id).unknown_584 = 1;
						if blink == 0 {
							gui_mut(cx, id).end_turn_picture = 1;
						} else {
							prompt(cx);
						}
					} else {
						let g = gui_mut(cx, id);
						g.end_turn_alerts = 0;
						g.unknown_584 = 0;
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
				let fonts_12 = gui(cx, id).fonts_12;
				let h = font(cx, fonts_12[0]);
				temp_clear(cx);
				civ3_game::dates::date_append_text(&mut cx.rules());
				centred(cx, y + 0x18 + h * 4);
			} else {
				let fonts_12 = gui(cx, id).fonts_12;
				let mut h = font(cx, fonts_12[0]);
				temp_clear(cx);
				let formal = Player::civ_formal_name(&mut cx.rules(), me);
				temp_append(cx, &formal);
				temp_append(cx, literals::str_space.get());
				temp_append(cx, crate::source_literals::str_hyphen.get());
				temp_append(cx, literals::str_space.get());
				let p = &cx.gs.players[me as usize];
				let (government, tax, science, luxury) =
					(p.government, p.tax_rate, p.science_rate, p.luxury_rate);
				let name = scenario::government(cx.gs, government).name.view().to_vec();
				temp_append(cx, &name);
				temp_append(cx, literals::str_space.get());
				temp_append(cx, literals::str_open_paren.get());
				temp_number(cx, tax);
				temp_append(cx, literals::str_dot.get());
				temp_number(cx, science);
				temp_append(cx, literals::str_dot.get());
				temp_number(cx, luxury);
				temp_append(cx, literals::str_close_paren.get());
				centred(cx, y + 0x18 + h * 4);
				h = font(cx, fonts_12[2]);
				temp_clear(cx);
				civ3_game::dates::date_append_text(&mut cx.rules());
				temp_append(cx, crate::source_literals::str_indent.get());
				let p = &cx.gs.players[me as usize];
				let gold = p.gold_rest + p.gold_key;
				temp_number(cx, gold);
				temp_append(cx, literals::str_space.get());
				let text = label_at(cx, 0x360);
				temp_append(cx, &text);
				temp_append(cx, literals::str_space.get());
				temp_append(cx, literals::str_open_paren.get());
				let income = Player::compute_income(cx.gs, me);
				if income >= 0 {
					let text = label_at(cx, 0x7b8);
					temp_append(cx, &text);
				}
				temp_number(cx, income);
				temp_append(cx, literals::str_space.get());
				let text = label_at(cx, 0x384);
				temp_append(cx, &text);
				temp_append(cx, literals::str_close_paren.get());
				centred(cx, y + h * 5 + 0x1c);
				h = font(cx, fonts_12[0]);
				temp_clear(cx);
				let p = &cx.gs.players[me as usize];
				let golden = cx.gs.game.turn < p.golden_age_end;
				let mobilized = p.mobilized == 1;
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
						temp_append(cx, source_literals::str_dashes.get());
					}
					let mut text = cx.es.temp_str.chars;
					Player::research_name(&mut cx.rules(), me, &mut text);
					cx.es.temp_str.chars = text;
					temp_append(cx, literals::str_space.get());
					temp_append(cx, literals::str_open_paren.get());
					let mut text = cx.es.temp_str.chars;
					Player::research_turns_text(&mut cx.rules(), me, &mut text, research, true);
					cx.es.temp_str.chars = text;
					temp_append(cx, literals::str_close_paren.get());
				}
				let n = cx.es.temp_str.size();
				if temp_width(cx, surface) > 0xd2 {
					let mut at = n;
					loop {
						cx.es.temp_str.chars[at] = 0;
						at -= 1;
						if temp_width(cx, surface) <= 0xd2 {
							break;
						}
					}
					temp_append(cx, literals::str_ellipsis.get());
				}
				centred(cx, y + h * 6 + 0x20);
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
			temp_append(cx, literals::str_space.get());
			temp_number(cx, left);
			let image = gui(cx, id).game_end_image.0;
			draw(cx, image, surface, x, top);
			let fonts_12 = gui(cx, id).fonts_12;
			font(cx, fonts_12[2]);
			let text = temp(cx);
			Surface::draw_text_in(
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
	/// its palace where it has built or can build a level of it (not in a
	/// game of the set-up's 0x1a72), the victory status from turn 10, the
	/// spaceship where the rules have its ten parts and it knows the tech of
	/// one of them, and a new game's in a game of the set-up's 0x1a72; and
	/// the navigator's eight.
	pub fn open_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let shown = |cx: &mut UiCx<'_>, b: WindowId| Window::shown(cx, b) != 0;
		let in_game = |cx: &UiCx<'_>, p: i32| {
			cx.gs.game.player_bits & (1u32 << (cx.gs.players[p as usize].id as u32 & 0x1f)) != 0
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
					dispatch::open(cx, diplomacy, 0);
				}
			}
		}
		if !shown(cx, espionage) {
			for k in 0..32 {
				if k == me || !in_game(cx, k) || cx.gs.players[k as usize].id == 0 {
					continue;
				}
				if Player::knows_tech_with_flags(cx.gs, me, 1)
					|| cx.gs.players[me as usize].embassy_or_spy(k)
					|| cx.gs.players[me as usize].spy[k as usize] != 0
				{
					dispatch::open(cx, espionage, 0);
				}
			}
		}
		let palace = buttons[2];
		if !shown(cx, palace) && cx.gs.scenario.game_setup.unknown_1a72 == 0 {
			let own = &cx.gs.palaces[me as usize];
			if own.levels_built > 0 || own.levels_to_build > 0 {
				dispatch::open(cx, palace, 0);
			}
		}
		let victory = buttons[3];
		if !shown(cx, victory) && cx.gs.game.turn >= 10 {
			dispatch::open(cx, victory, 0);
		}
		let spaceship = buttons[4];
		if !shown(cx, spaceship) && cx.gs.scenario.rules.spaceship_part_count == 10 {
			for k in 0..cx.gs.scenario.building_count {
				let b = scenario::building(cx.gs, k);
				if b.spaceship_part == -1 {
					continue;
				}
				let tech = i32::from(b.required_tech);
				if Player::has_tech(cx.gs, me, tech) {
					dispatch::open(cx, spaceship, 0);
					break;
				}
			}
		}
		let new_game = buttons[5];
		if !shown(cx, new_game) && cx.gs.scenario.game_setup.unknown_1a72 != 0 {
			dispatch::open(cx, new_game, 0);
		}
		let navigator = gui(cx, id).navigator_buttons.map(|b| b.id);
		for b in navigator {
			if !shown(cx, b) {
				dispatch::open(cx, b, 0);
			}
		}
	}

	/// The sprite of a worker job's (a TFRM record's) command button
	/// (0x00558720), or none past the thirteen: the order of the jobs'
	/// sprites among its command buttons' differs from the TFRM records'.
	pub fn job_icon(&self, job: i32) -> Option<SpriteRef> {
		const images: [u32; 13] = [85, 86, 84, 82, 83, 89, 87, 88, 90, 93, 94, 95, 96];
		(0..13)
			.contains(&job)
			.then(|| self.image(images[job as usize]))
	}

	/// All 42 command buttons reset (0x00551890).
	pub fn reset_commands(cx: &mut UiCx<'_>, id: WindowId) {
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
		Form::fill_area(cx, id, &mut rect, colour);
		gui_mut(cx, id).units_control = mode;
		MainGui::remake_command_buttons(cx, id);
		Form::blit(cx, id);
	}

	/// Its 42 command buttons reset, made again for its layout and set up
	/// for the selected unit, as MainGui::toggle_units_control makes them.
	pub fn remake_command_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		MainGui::reset_commands(cx, id);
		MainGui::create_command_buttons(cx, id);
		MainGui::clear_panel(cx, id);
	}

	/// (0x005518c0) The interface's 42 command buttons made, each closed,
	/// by its layout (units_control): 0 in rows of 14 from its third box's
	/// corner, 1 in three columns of 14 ending at its fourth box's right;
	/// each of the size of its picture 60, with its parent's event hook 27
	/// the interface's fifth sound. Then the square of 25 pixels in its
	/// second box's corner and its 0x10640.
	pub fn create_command_buttons(cx: &mut UiCx<'_>, id: WindowId) {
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
			Button::create_button(cx, button, None, i, x, y, w, h, Some(id), 0);
			let parent = cx
				.ui
				.windows
				.window(button)
				.parent
				.expect("the button's parent");
			let sound = cx.gs.interface_sounds[4];
			cx.ui.windows.window_mut(parent).event_hooks[27] = Some(sound);
			dispatch::close(cx, button);
		}
		let (left, top) = (second[0] + 1, second[1] + 0x19);
		let g = gui_mut(cx, id);
		g.unknown_13f58 = [left, top, left + 0x19, top + 0x19];
		g.unknown_10640 = -1;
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
		let layout = source_literals::interface_box_layout.get();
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
			let g = gui_mut(cx, id);
			if k == 0 {
				g.status_left = rect[0];
				g.status_top = rect[1];
				g.status_right = rect[2];
				g.status_bottom = rect[3];
			} else {
				g.boxes[k - 1] = rect;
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
	pub fn open_progress(
		cx: &mut UiCx<'_>,
		id: WindowId,
		steps: i32,
		rect: Option<&mut UiRect>,
		font: Option<DrawingFontRef>,
	) {
		gui_mut(cx, id).saved_cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(32514);
		if gui(cx, id).boxes_placed == 0 {
			MainGui::place_boxes(cx, id);
		}
		let font = font.or_else(|| font_get(cx, 0xc, 1));
		let progress = gui(cx, id).progress.id;
		let screen = cx.ui.main_screen.id;
		ProgressWindow::open_progress(cx, progress, rect, Some(screen), steps, font);
		let p = cx.ui.windows.part_mut::<ProgressWindow>(progress);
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
		cx.ui.windows.part_mut::<ProgressWindow>(progress).frame = Some(frame);
		dispatch::open(cx, progress, 0);
		flush_paint_messages(cx);
		gui_mut(cx, id).progress_open = 1;
	}

	/// Its slot 0x74 (0x00557f00), the left button let go at (x, y):
	/// unknown_587 cleared; nothing on the panel's box or on its box 5; the
	/// status panel's click (MainGui::click_status_panel) on the status
	/// panel, whose top is taken 0x14 higher; the players' panel's click
	/// (MainGui::click_players_panel) on that.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		gui_mut(cx, id).unknown_587 = 0;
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
			MainGui::click_status_panel(cx, id, x, y);
			return;
		}
		if within(&gui_box(cx, id, 5), x, y) {
			return;
		}
		if within(&gui_box(cx, id, 4), x, y) {
			MainGui::click_players_panel(cx, id, x, y);
		}
	}

	/// (0x005565b0) The notice of script entry `key` shown without waiting:
	/// the notice popup (the_notice_popup) loaded with it (flag 0x4000 in a
	/// network game), placed at (900, 700) and shown, then kept with
	/// `action` and marked shown, the text parameters saved; and a popup
	/// that runs, shown, modal and not the notice nor of flag 0x4000,
	/// registered again [guess: so that it stays above the notice].
	pub fn show_notice(cx: &mut UiCx<'_>, id: WindowId, key: &[u8], action: Option<NoticeAction>) {
		let popup = cx.ui.notice_popup.id;
		let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
		let script = cx.ui.script_path.view().to_vec();
		if dispatch::set_script_text(cx, popup, &script, key, -1, None, flags, None) != 0 {
			return;
		}
		Popup::set_position(cx, popup, 0x384, 0x2bc);
		Popup::show(cx, popup, 0, None);
		let g = gui_mut(cx, id);
		g.notice = Some(popup);
		g.notice_shown = 1;
		g.notice_action = action;
		civ3_engine::graphics::snippets::text_params_save(cx.es);
		let Some(running) = cx.ui.popup_running else {
			return;
		};
		if Window::shown(cx, running) == 0 {
			return;
		}
		if cx.ui.windows.part::<Popup>(running).flags & 0x4000 != 0 {
			return;
		}
		if Some(running) != cx.ui.ui_defaults.modal_window || running == popup {
			return;
		}
		Window::register_window(cx, running);
	}

	/// (0x005564b0) The turn window's box (its `boxes`' 3) filled with the
	/// turn window's clear colour (0xff without a jgl surface); then, with
	/// `whole`, the interface closed (window_close), else marked closed, its
	/// tooltip hidden, its timer reset, each of its buttons closed (the 42
	/// command buttons, the navigator's, the screens', the one at 0xff44,
	/// and the map's, Civilopedia's, menu's and advisors'), and it
	/// refreshed.
	pub fn close_gui(cx: &mut UiCx<'_>, id: WindowId, whole: u8) {
		let turn_window = cx.ui.turn_window();
		let colour = clear_colour(cx, SurfaceAt::Form(turn_window));
		let mut rect = as_rect(&gui_box(cx, id, 3));
		Form::fill_area(cx, turn_window, &mut rect, colour);
		if whole != 0 {
			window_close(cx, id);
			return;
		}
		gui_mut(cx, id).open = 0;
		quiet(cx, id);
		let g = gui(cx, id);
		let mut buttons: Vec<WindowId> = g.command_buttons.iter().map(|b| b.id).collect();
		buttons.extend(g.navigator_buttons.iter().map(|b| b.id));
		buttons.extend(g.screen_buttons.iter().map(|b| b.id));
		buttons.push(g.button_ff44.id);
		buttons.extend([
			g.map_button.id,
			g.civilopedia_button.id,
			g.menu_button.id,
			g.advisors_button.id,
		]);
		for b in buttons {
			dispatch::close(cx, b);
		}
		dispatch::refresh(cx, id);
	}

	/// (0x00553b40) Its log's messages drawn in its panel's third box, where
	/// it is open and has its 16-point font: the box cleared and clipped to,
	/// then from the oldest each message added in the last 14 seconds, below
	/// the one before (8 apart) from the box's top and 10 in from its left:
	/// a chat message's sender's leader name and ": " in the sender's
	/// colours (cut to "...: " within 90 pixels), then the message in
	/// yellow; and, where it ends above the box's bottom, the turn window's
	/// backing of it filled and shaded. An older message is cleared from its
	/// slot (its box cleared on both, where it had a time). The font, the
	/// style and the clip after.
	pub fn draw_messages(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let turn_window = cx.ui.turn_window();
		let turn_surface = SurfaceAt::Form(turn_window);
		let bounds = gui_box(cx, id, 3);
		let mut y = bounds[1] + 2;
		let turn_clear = clear_colour(cx, turn_surface);
		cx.with_surface(surface, |calls, s| s.reset_links(calls));
		let own_clear = clear_colour(cx, surface);
		Form::fill_area(cx, id, &mut as_rect(&bounds), own_clear);
		let mut clip = Clip::default();
		if let Some(jgl) = jgl_surface_of(cx, surface) {
			cx.es.jgl_state.surfaces[jgl].get_clip(&mut clip);
		}
		cx.with_surface(surface, |calls, s| {
			s.set_clip(
				civ3_engine::pcx::SurfaceOwner::es(calls),
				Some(&as_rect(&bounds)),
			)
		});
		if gui(cx, id).open != 0 && gui(cx, id).font_16.is_some() {
			let font = surface.get(cx).fonts[0];
			let bold = font_get(cx, 0x10, 2);
			let italic = font_get(cx, 0x10, 1);
			let font_16 = gui(cx, id).font_16;
			set_font(cx, surface, font_16, italic, bold);
			let line = |cx: &mut UiCx<'_>| Surface::line_height(cx, surface) as i32;
			let backing = |cx: &mut UiCx<'_>, top: i32, right: i32, bottom: i32| {
				let mut at = UiRect {
					left: 0xa,
					top,
					right,
					bottom,
				};
				Form::fill_area(cx, turn_window, &mut at, turn_clear);
				let palette: Vec<u16> =
					cx.gs.scenario.explosion_palette.clone().unwrap_or_default();
				let screen = screen_surface(cx);
				cx.with_surfaces(turn_surface, screen, |calls, s, pattern| {
					s.fill_pattern(
						civ3_engine::pcx::SurfaceOwner::es(calls),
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
				if milliseconds().wrapping_sub(time) > 0x36b0 {
					if time as i32 > 0 {
						let own_clear = clear_colour(cx, surface);
						Form::fill_area(cx, id, &mut as_rect(&bounds), own_clear);
						Form::fill_area(cx, turn_window, &mut as_rect(&bounds), turn_clear);
					}
					let g = gui_mut(cx, id);
					g.messages[k as usize].assign(literals::str_none.get());
					g.message_time[k as usize] = 0;
					g.message_from[k as usize] = -1;
					k = if k == 0xb { 0 } else { k + 1 };
					continue;
				}
				let mut x = bounds[0] + 10;
				let top = y;
				temp_clear(cx);
				let from = gui(cx, id).message_from[k as usize];
				if from > -1 {
					let text_colour = Player::text_color(&mut cx.rules(), from);
					let dark = Player::dark_color(&mut cx.rules(), from);
					set_style0(cx, surface, dark, text_colour);
					let mut s = Player::leader_name(&mut cx.rules(), from);
					s.extend_from_slice(b": ");
					cx.es.temp_str.assign(&s);
					if temp_width(cx, surface) > 0x5a {
						// The width of "...: " is asked before the text's
						// each time.
						loop {
							let ellipsis =
								text_width(cx, surface, source_literals::str_ellipsis_colon.get());
							if temp_width(cx, surface) <= 0x5a - ellipsis {
								break;
							}
							let end = cx.es.temp_str.size() - 1;
							cx.es.temp_str.chars[end] = 0;
						}
						temp_append(cx, source_literals::str_ellipsis_colon.get());
					}
					let text = temp(cx);
					Surface::draw_wrapped_at(cx, surface, Some(&text), x, y, 0x5a);
					let width = temp_width(cx, surface);
					x += if width < 0x5a { width } else { 0x5a };
				}
				set_style0(cx, surface, 0x80007fff, !0);
				let message = gui(cx, id).messages[k as usize];
				let width = 0x118 - temp_width(cx, surface);
				let bottom =
					Surface::draw_wrapped_at(cx, surface, Some(message.view()), x, y, width) as i32;
				if bottom < line(cx) + bounds[3] {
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
			s.set_clip(civ3_engine::pcx::SurfaceOwner::es(calls), Some(&clip))
		});
	}

	/// (0x005587e0) Its constructor: its form; its advisors', menu's, map's
	/// and Civilopedia's buttons, the navigator's eight and the screens'
	/// seven (the last its button_ff44); the navigator's map view; the
	/// notice window (a popup and a form after it, of the popup's vtables);
	/// the progress window; its sprites; its two timers; its 42 command
	/// buttons (each its button alone, its command and text left as they
	/// are); its vtables; and its fields as a game finds them: no unit
	/// painted or pictured (-1), no notice (its advisor 6), open, its
	/// panel's mode 0, and its art's loaded paths empty.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let g = gui(cx, id);
		let mut buttons = vec![
			g.advisors_button.id,
			g.menu_button.id,
			g.map_button.id,
			g.civilopedia_button.id,
		];
		buttons.extend(g.navigator_buttons.iter().map(|b| b.id));
		buttons.extend(g.screen_buttons.iter().map(|b| b.id));
		buttons.push(g.button_ff44.id);
		for b in buttons {
			Button::construct(cx, b);
		}
		MapView::construct(cx, id);
		let (notice, progress) = (gui(cx, id).notice_window.id, gui(cx, id).progress.id);
		GamePopup::construct(cx, notice);
		ProgressWindow::construct(cx, progress);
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
			Button::construct(cx, b);
		}
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(main_gui_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(main_gui_part_vtable);
		let g = gui_mut(cx, id);
		g.painted_unit = -1;
		g.picture_unit = -1;
		g.notice_mood = 0;
		g.notice_advisor = 6;
		g.progress_open = 0;
		g.boxes_placed = 0;
		g.unknown_584 = 0;
		g.open = 1;
		g.notice_shown = 0;
		g.unknown_587 = 0;
		g.units_control = 0;
		g.notice = None;
		// Its art's paths as loaded, so that its load reads every picture
		// anew (MainGui::load_art).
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
	pub fn start(cx: &mut UiCx<'_>, id: WindowId) {
		let font = |cx: &UiCx<'_>, size: i32| font_get(cx, size, 0);
		let (f12, f16) = (font(cx, 0xc), font(cx, 0x10));
		gui_mut(cx, id).font_12 = f12;
		gui_mut(cx, id).font_16 = f16;
		for k in 0..3 {
			let f = font(cx, 0xc);
			gui_mut(cx, id).fonts_12[k] = f;
		}
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let screen = cx.ui.main_screen.id;
		Form::create(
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
		MainGui::clear(cx, id);
		MainGui::place_boxes(cx, id);
		MainGui::create_command_buttons(cx, id);
		let g = gui_mut(cx, id);
		g.next_message = 0;
		g.jump_at = 0;
		for k in 0..12 {
			g.message_time[k] = 0;
			g.message_from[k] = -1;
			g.messages[k].assign(literals::str_none.get());
			g.message_x[k] = -1;
			g.message_y[k] = -1;
		}
		MainGui::make_menu_buttons(cx, id);
		gui_mut(cx, id).unknown_587 = 0;
		let map = gui(cx, id).map_button.id;
		let label = gui(cx, id).labels[0];
		let (left, top) = (gui(cx, id).boxes[0][0], gui(cx, id).boxes[0][1]);
		Button::create_button(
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
		cx.ui.windows.part_mut::<Button>(map).images = images.map(Some);
		let tooltip = gui(cx, id).labels[8];
		Button::set_tooltip(cx, map, Some(tooltip.view()));
		cx.ui.windows.part_mut::<Button>(map).unknown_630 = 0;
		dispatch::close(cx, map);
		MainGui::make_navigator_buttons(cx, id);
		MainGui::lay_out_players_panel(cx, id);
		MapView::lay_out(cx, id, -1, -1, 1);
		let open = |cx: &mut UiCx<'_>| {
			let g = gui(cx, id);
			let buttons = [
				g.civilopedia_button.id,
				g.menu_button.id,
				g.advisors_button.id,
			];
			for b in buttons {
				dispatch::open(cx, b, 0);
			}
			if gui(cx, id).open == 0 {
				gui_mut(cx, id).open = 1;
				dispatch::refresh(cx, id);
			} else {
				window_open(cx, id, 0);
			}
		};
		if gui(cx, id).open == 0 {
			open(cx);
		}
		open(cx);
	}

	/// Its form cleared to its surface's clear colour, as MainGui::start
	/// clears it.
	pub fn clear(cx: &mut UiCx<'_>, id: WindowId) {
		let colour = clear_colour(cx, SurfaceAt::Form(id));
		Form::clear(cx, id, colour);
	}

	/// (0x00551a30) Its menu's, Civilopedia's and advisors' buttons made at
	/// its top left (ids 0x31 to 0x33, 0x15, 0x39 and 0x5e across, 0xc
	/// down, 0x24 or 0x22 by 0x1e), each with three of its images, a fourth
	/// and the main screen's surface, and a label as its tooltip, kept in a
	/// buffer of its own (the advisors' in the log's thirteenth slot, which
	/// no message takes), and closed.
	pub fn make_menu_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		#[derive(Clone, Copy)]
		enum Buffer {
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
		            buffer: Buffer,
		            label: u32| {
			Button::create_button(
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
			let b = cx.ui.windows.part_mut::<Button>(button);
			b.images = images.map(Some);
			b.alpha = Some(alpha);
			b.unknown_664 = Some(under);
			let text = label_at(cx, label);
			let g = gui_mut(cx, id);
			let slot: &mut [u8] = match buffer {
				Buffer::Menu => &mut g.menu_tooltip.chars,
				Buffer::Civilopedia => &mut g.civilopedia_tooltip.chars,
				Buffer::Thirteenth => &mut g.messages[12].chars,
			};
			slot[0] = 0;
			cx.es.temp_str.chars[0] = 0;
			civ3_base::text::cstr::copy(&mut cx.es.temp_str.chars, &text);
			let copied = cx.es.temp_str.view().to_vec();
			let g = gui_mut(cx, id);
			let slot: &mut [u8] = match buffer {
				Buffer::Menu => &mut g.menu_tooltip.chars,
				Buffer::Civilopedia => &mut g.civilopedia_tooltip.chars,
				Buffer::Thirteenth => &mut g.messages[12].chars,
			};
			civ3_base::text::cstr::copy(slot, &copied);
			Button::set_tooltip(cx, button, Some(&copied));
			cx.ui.windows.part_mut::<Button>(button).unknown_630 = 0;
			dispatch::close(cx, button);
		};
		let g = gui(cx, id);
		let (menu, civilopedia, advisors) = (
			g.menu_button.id,
			g.civilopedia_button.id,
			g.advisors_button.id,
		);
		make(cx, menu, 0x31, 0x15, 0x24, 48, 45, Buffer::Menu, 0x7cc);
		make(
			cx,
			civilopedia,
			0x32,
			0x39,
			0x24,
			51,
			46,
			Buffer::Civilopedia,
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
			Buffer::Thirteenth,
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
	pub fn make_navigator_buttons(cx: &mut UiCx<'_>, id: WindowId) {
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
			Button::create_button(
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
			let b = cx.ui.windows.part_mut::<Button>(button);
			for (slot, &image) in images.iter().enumerate() {
				if slot < 3 {
					b.images[slot] = Some(image);
				} else {
					b.alpha = Some(image);
				}
			}
			Button::set_tooltip(cx, button, Some(tooltip.view()));
			cx.ui.windows.part_mut::<Button>(button).unknown_630 = 0;
			dispatch::close(cx, button);
		};
		let image = |cx: &UiCx<'_>, k: u32| gui(cx, id).image(k);
		for k in 0..7u32 {
			let button = if k < 6 {
				gui(cx, id).screen_buttons[k as usize].id
			} else {
				gui(cx, id).button_ff44.id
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
	pub fn lay_out_players_panel(cx: &mut UiCx<'_>, id: WindowId) {
		let g = gui_mut(cx, id);
		let (x, y) = (g.boxes[4][0], g.boxes[4][1]);
		g.players_expanded = 1;
		g.toggle_hovered = 0;
		g.players_box_13f28 = [x + 0x194, y + 3, x + 0x1c4, y + 0x15];
		g.players_toggle = [x + 0x124, y + 7, x + 0x14c, y + 0x25];
		for k in 0..8 {
			let row = y + 0x15 + 0x1c * k as i32;
			g.players_marks[k] = [x + 0x102, row - 0x10, x + 0x114, row + 1];
			g.players_rows[k] = [x + 0xd, row - 0x11, x + 0x26, row];
		}
	}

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
				Popup::reset_popup(cx, notice);
				gui_mut(cx, id).notice = None;
			}
			if y > height {
				if let Some(action) = gui(cx, id).notice_action {
					civ3_engine::graphics::snippets::text_params_restore(cx.es);
					let window = gui(cx, id).notice_window.id;
					let shown = Popup::show(cx, window, 0, None);
					action.call(cx, shown);
				}
			} else {
				let advisor = gui(cx, id).notice_advisor;
				let advisors = cx.ui.advisors.id;
				AdvisorsForm::open_advisor(cx, advisors, advisor);
			}
		}
		let toggle = |cx: &mut UiCx<'_>, index: usize| {
			let marks = &mut cx.gs.mp_object.player_marks;
			marks[index] = u8::from(marks[index] == 0);
		};
		if within(&gui(cx, id).players_toggle, x, y) {
			let g = gui_mut(cx, id);
			g.players_expanded = u8::from(g.players_expanded == 0);
			dispatch::refresh(cx, id);
			return;
		}
		if gui(cx, id).players_expanded == 0 {
			if within(&gui(cx, id).players_marks[0], x, y) {
				let player = cx.ui.screen_player() as u32 as usize;
				toggle(cx, player);
				dispatch::refresh(cx, id);
			}
			return;
		}
		for k in 0..8 {
			if within(&gui(cx, id).players_marks[k], x, y) {
				toggle(cx, 1 + k);
				dispatch::refresh(cx, id);
				return;
			}
		}
	}

	/// (0x00555ed0) A click at (x, y) on its navigator: within the
	/// navigator's box less the margins the map's shape leaves (above and
	/// below a map wider than high, at the sides of one higher than wide),
	/// unknown_587 set and the navigator's view clicked (MapView::click) at
	/// the point within it.
	pub fn click_map(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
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
		gui_mut(cx, id).unknown_587 = 1;
		MapView::click(cx, id, x - left, y - top);
	}

	/// Its slot 0x78 (0x00557fe0), the left button pressed at (x, y): the
	/// map's click (MainGui::click_map) on the map's box.
	pub fn left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		quiet(cx, id);
		if within(&gui_box(cx, id, 0), x, y) {
			MainGui::click_map(cx, id, x, y);
		}
	}

	/// Its slot 0x80 (0x00558030), the right button let go at (x, y):
	/// unknown_587 cleared. The original goes on to compare (x, y) with the
	/// map's and the panel's boxes and, on the panel's, writes the box's top
	/// over its x argument, which its `ret` pops: nothing reads that slot
	/// after (its one caller, Window::dispatch_right_up's pointer_event, is
	/// hand-written), so the rewrite stops here.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		gui_mut(cx, id).unknown_587 = 0;
		quiet(cx, id);
	}

	/// Its slot 0x70 (0x005580a0), the mouse's at (x, y) [guess: as it
	/// leaves]: a hand cursor of the system's (0x7f89, and no image) made
	/// the arrow (0x7f00) again, the players' panel drawn and the window
	/// blitted.
	pub fn drop_hand_cursor(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		quiet(cx, id);
		drop_hand_cursor(cx, id);
	}

	/// Its slot 0x6c (0x00558100), the mouse moved to (x, y): a drag on the
	/// navigator while its click holds (unknown_587) the navigator's click
	/// again; the end of the turn's box drawn lit or not as the pointer
	/// comes onto it (with a sound) or leaves it, where it is open; the
	/// players' panel's toggle refreshed as the pointer comes onto it (with
	/// a sound) or leaves it; with sounds on, a sound as the pointer comes
	/// onto a mark of the panel (the first, without its rows; else a row's
	/// of a player in the game, players 1 to 8); and the system's hand
	/// cursor dropped.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if gui(cx, id).unknown_587 != 0 && within(&gui(cx, id).navigator_rect, x, y) {
			quiet(cx, id);
			MainGui::click_map(cx, id, x, y);
		}
		let sound = || {
			civ3_engine::feedback::feedback_play(literals::str_mouseoverleft.get());
		};
		let sounds = |cx: &UiCx<'_>| civ3_engine::feedback::feedback_on(cx.es) != 0;
		{
			let g = gui(cx, id);
			let (left, top) = (
				g.status_left,
				(g.status_bottom - g.status_top) / 2 + g.status_top,
			);
			let on = x >= left && x <= left + 0x2f && y <= top + 0x1c && y >= top;
			gui_mut(cx, id).end_turn_hover = i32::from(on);
			if gui(cx, id).end_turn_hovered != gui(cx, id).end_turn_hover {
				if on && sounds(cx) {
					sound();
				}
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
				if sounds(cx) {
					sound();
				}
				gui_mut(cx, id).toggle_hovered = 1;
				dispatch::refresh(cx, id);
			}
		} else if gui(cx, id).toggle_hovered != 0 {
			gui_mut(cx, id).toggle_hovered = 0;
			dispatch::refresh(cx, id);
		}
		if sounds(cx) {
			if gui(cx, id).players_expanded == 0 {
				if within(&gui(cx, id).players_marks[0], x, y) {
					if gui(cx, id).mark_hovered == 0 {
						gui_mut(cx, id).mark_hovered = 1;
						sound();
					}
				} else {
					gui_mut(cx, id).mark_hovered = 0;
				}
			} else {
				let mut k = 0;
				while k < 8 {
					let player_id = cx.gs.players[(k + 1) as usize].id as u32;
					if cx.gs.game.player_bits & (1u32 << (player_id & 0x1f)) != 0
						&& within(&gui(cx, id).players_marks[k as usize], x, y)
					{
						break;
					}
					k += 1;
				}
				if k < 8 && gui(cx, id).mark_hovered == 0 {
					sound();
				}
				gui_mut(cx, id).mark_hovered = u8::from(k < 8);
			}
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
	/// yellow, the navigator (MapView::draw, with `mode`) in it and its
	/// border's sprites over it, the map's button opened and the players'
	/// panel drawn; the sight drawn again where the navigator asks.
	pub fn draw_navigator(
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
			Form::fill_area(cx, id, &mut as_rect(&gui_box(cx, id, 0)), colour);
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
		Form::fill_area(cx, id, &mut frame, 0x8000_0000);
		let line = |cx: &mut UiCx<'_>, x1: i32, y1: i32, x2: i32, y2: i32| {
			cx.with_surface(own, |calls, s| {
				s.draw_line(
					civ3_engine::pcx::SurfaceOwner::es(calls),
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
		let asks = MapView::draw(cx, id, surface, &mut frame, mode);
		let (border, alpha) = (gui(cx, id).image(56), gui(cx, id).image(57));
		let under = screen_surface(cx);
		draw_for_hud(cx, border, alpha, under, own, x, y);
		let map = gui(cx, id).map_button.id;
		dispatch::open(cx, map, 0);
		if asks {
			cx.ui.animator_mut().sight_redraw = 1;
		}
		MainGui::draw_players_panel(cx, id);
	}

	/// (0x00553450) Its panel cleared (clear_panel).
	pub fn clear_panel(cx: &mut UiCx<'_>, id: WindowId) {
		clear_panel(cx, id);
	}

	/// Its slot 0x58 (0x00558400), its paint, where it shows: the selected
	/// unit's id kept (and the picture's unit forgotten where it changed),
	/// the menu's buttons opened, its animation and players' panel drawn in
	/// a network game or a hotseat one, the unit box drawn, the panel
	/// cleared (as MainGui::clear_panel) and the navigator drawn in the
	/// map's box.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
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
		MainGui::open_menu_buttons(cx, id);
		if is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0 {
			MainGui::draw_messages(cx, id);
			MainGui::draw_players_panel(cx, id);
		}
		MainGui::draw_unit_box(cx, id);
		clear_panel(cx, id);
		let (left, top) = (gui(cx, id).boxes[0][0], gui(cx, id).boxes[0][1]);
		MainGui::draw_navigator(cx, id, SurfaceAt::Form(id), left, top, 0, 0);
	}

	/// (0x005537b0) Where it is open, its menu's, Civilopedia's and
	/// advisors' buttons each opened where not shown, else refreshed.
	pub fn open_menu_buttons(cx: &mut UiCx<'_>, id: WindowId) {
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
				dispatch::open(cx, b, 0);
			} else {
				dispatch::refresh(cx, b);
			}
		}
	}

	/// Its vtable's (0x0066b570) slot 0x7c, the left button let go at (x,
	/// y), wherever it was pressed: unknown_587 cleared.
	pub fn on_left_released(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		gui_mut(cx, id).unknown_587 = 0;
	}

	/// Its deleting destructor (its vtable's slot 0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MainGui::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// Its surface part's (0x0066b558's slot 0xc), of the interface the
	/// part (at its 0x274) is of.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MainGui::delete_instance(cx, id, flags);
	}
}

#[cfg(test)]
mod tests {
	use std::fmt::Write;

	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	use super::*;
	use crate::state::InterfaceState;

	/// FNV-1a, 64 bits, of the text.
	fn digest(text: &str) -> u64 {
		text.bytes().fold(0xcbf2_9ce4_8422_2325, |h, b| {
			(h ^ u64::from(b)).wrapping_mul(0x0100_0000_01b3)
		})
	}

	/// Checks `MainGui::place_boxes`, `lay_out_players_panel`, and `command_at`
	/// across eight screen sizes (and command words 0..=6 at bits -1..=19) on
	/// zeroed storage against the expected line digest.
	#[test]
	fn boxes_players_panel_and_commands_match_the_cpp() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let gui = cx.ui.main_gui();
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
			MainGui::place_boxes(cx, gui);
			MainGui::lay_out_players_panel(cx, gui);
			let g = cx.ui.windows.part::<MainGui>(gui);
			let four = |out: &mut String, name: &str, v: &[i32; 4]| {
				writeln!(out, "{name} {} {} {} {}", v[0], v[1], v[2], v[3]).unwrap();
			};
			writeln!(out, "{width} {height}").unwrap();
			let status = [g.status_left, g.status_top, g.status_right, g.status_bottom];
			four(&mut out, "status", &status);
			for b in &g.boxes {
				four(&mut out, "box", b);
			}
			four(&mut out, "toggle", &g.players_toggle);
			four(&mut out, "box_13f28", &g.players_box_13f28);
			for m in &g.players_marks {
				four(&mut out, "mark", m);
			}
			for r in &g.players_rows {
				four(&mut out, "row", r);
			}
			writeln!(
				out,
				"flags {} {} {}",
				g.players_expanded, g.toggle_hovered, g.boxes_placed
			)
			.unwrap();
			if (width, height) == (1024, 768) {
				assert_eq!(status, [725, 492, 1019, 768]);
				assert_eq!(g.boxes[1], [292, 654, 732, 718]);
				assert_eq!(g.players_toggle, [846, 19, 886, 49]);
			}
		}
		for w in 0..7u32 {
			for k in -1..20 {
				writeln!(out, "command {w} {k} {:08x}", MainGui::command_at(w, k)).unwrap();
			}
		}
		assert_eq!(out.lines().count(), 363);
		assert_eq!(digest(&out), 0x7ef0_3e01_6dfd_23f4, "{out}");
	}
}
