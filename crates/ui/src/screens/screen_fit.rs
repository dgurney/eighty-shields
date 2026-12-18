//! The screen following the window. New code with no original address:
//! the original chooses its resolution once, as it starts.
//!
//! A new resolution is taken only where the game waits with nothing open
//! over the main menu or the main map, and leaves every screen as a fresh
//! start at that size would: what the start-up places by the screen's size
//! is placed again by the original's own code where that only places
//! things (popup_set_owner, Civ3Painter::init, GameInterface::place_boxes,
//! MiniMap::init and the start-ups' placing halves); screen-sized forms
//! are resized, not made again, which would reset them and their children;
//! what the start-up placed around the screen's middle with code that also
//! makes controls or loads art is moved by the change of that middle's
//! corner; and only what the original itself makes again mid-game is made
//! again (the command buttons, as GameInterface::toggle_units_control makes
//! them).
//!
//! Left alone: the Civilopedia's hit surface, screen-sized but read only
//! inside its fixed-size form; a unit's copy of the screen's size, which
//! nothing reads; and the fonts the start-up picks, which differ only for a
//! screen 800 wide, below the least resolution.

use civ3_engine::regions::WindowId;
use civ3_jgl::graphsy::JglSystem;
use civ3_window::display;

use crate::advisor_military::MilitaryAdvisor;
use crate::advisors_form::AdvisorWindow;
use crate::city_form::CityManagementWindow;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_manager::windows_update;
use crate::engine::window::window_routing::engine_input_target;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main::main_screen_view::request_redraw;
use crate::main_screen::{Console, GameInterface};
use crate::map_view::MiniMap;
use crate::popup::popup_setters::popup_set_owner;
use crate::screens::main_menu::{main_menu_draw, main_menu_style};
use crate::screens::screens_start_up::{centred_block_corner, map_renderer_init};
use crate::state::UiCx;

/// The game's depth, which it asks of the display as it starts.
const DEPTH_BITS: i32 = 16;

/// The window moved by (dx, dy), its frame's corner where it has one, else
/// its client area's, as Window::move takes it.
fn shift(cx: &mut UiCx<'_>, window: WindowId, dx: i32, dy: i32) {
	let window_data = cx.ui.windows.window(window);
	let framed = window_data.style & Window::CHILD != 0;
	let x = if framed {
		window_data.left
	} else {
		window_data.area_left
	};
	let y = if framed {
		window_data.top
	} else {
		window_data.area_top
	};
	Window::r#move(cx, window, (x + dx) as u32, (y + dy) as u32);
}

fn shift_box(b: &mut [i32; 4], dx: i32, dy: i32) {
	b[0] += dx;
	b[1] += dy;
	b[2] += dx;
	b[3] += dy;
}

/// A frameless form over the whole screen given the new size as
/// GraphicWindow::init gives it to a new one: its client area and its surface, in
/// the windows' palette. GraphicWindow::resize would leave the palette out and paint
/// the form, which a fresh start never asks of these (the diplomacy
/// screen's paint draws a partner who is not there).
fn resize(cx: &mut UiCx<'_>, form: WindowId, width: u32, height: u32) {
	let w = cx.ui.windows.window_mut(form);
	w.area_right = w.area_left + width as i32;
	w.area_bottom = w.area_top + height as i32;
	w.initial_area.right = w.area_right;
	w.initial_area.bottom = w.area_bottom;
	let flags = w.flags;
	GraphicWindow::make_surface(cx, form, width as i32, height as i32, flags);
}

/// The advisors' form and its screens, which take its place, moved to its
/// new place.
fn fit_advisors(cx: &mut UiCx<'_>, advisors: WindowId) {
	let (left, top) = {
		let f = cx.ui.windows.part::<AdvisorWindow>(advisors);
		(f.area_left, f.area_top)
	};
	AdvisorWindow::place_area(cx, advisors);
	let (dx, dy) = {
		let f = cx.ui.windows.part::<AdvisorWindow>(advisors);
		(f.area_left - left, f.area_top - top)
	};
	shift(cx, advisors, dx, dy);
	let screens = cx.ui.windows.part::<AdvisorWindow>(advisors).screens;
	for screen in screens.into_iter().flatten() {
		shift(cx, screen, dx, dy);
	}
	let military = cx.ui.military_advisor.id;
	let m = cx.ui.windows.part_mut::<MilitaryAdvisor>(military);
	m.screen_left += dx;
	m.screen_top += dy;
}

/// The city screen: its boxes placed again; its scroll bar, which its
/// start-up places by the 1024 by 768 block's corner, and its queue's
/// window, buttons and tips, placed by its background's, moved with them.
pub(crate) fn fit_city_form(
	cx: &mut UiCx<'_>,
	city: WindowId,
	block_before: (i32, i32),
	before: (i32, i32),
	width: u32,
	height: u32,
) {
	resize(cx, city, width, height);
	CityManagementWindow::place_boxes(cx, city);
	let (block_x, block_y) = centred_block_corner(cx);
	let units = cx
		.ui
		.windows
		.part::<CityManagementWindow>(city)
		.units_scroll_bar
		.id;
	shift(
		cx,
		units,
		block_x - block_before.0,
		block_y - block_before.1,
	);
	let (x, y) = CityManagementWindow::background_corner(cx, city);
	let (dx, dy) = (x - before.0, y - before.1);
	let queue = cx
		.ui
		.windows
		.part::<CityManagementWindow>(city)
		.queue_window
		.id;
	shift(cx, queue, dx, dy);
	type Pick = fn(&mut CityManagementWindow) -> (WindowId, &mut [i32; 4]);
	let buttons: [Pick; 9] = [
		|f| (f.previous_button.id, &mut f.previous_box),
		|f| (f.next_button.id, &mut f.next_box),
		|f| (f.city_view_button.id, &mut f.city_view_box),
		|f| (f.close_button.id, &mut f.close_box),
		|f| (f.hurry_button.id, &mut f.hurry_box),
		|f| (f.resources_button.id, &mut f.resources_box),
		|f| (f.governor_button.id, &mut f.governor_box),
		|f| (f.draft_button.id, &mut f.draft_box),
		|f| (f.production_button.id, &mut f.production_box),
	];
	for pick in buttons {
		let (button, b) = pick(cx.ui.windows.part_mut::<CityManagementWindow>(city));
		shift_box(b, dx, dy);
		if cx.ui.windows.window(button).style & Window::MADE != 0 {
			shift(cx, button, dx, dy);
		}
	}
	let tips = &mut cx.ui.windows.window_mut(city).regions;
	let count = tips.count;
	if let Some(entries) = tips.entries.as_mut() {
		for entry in entries.iter_mut().take(count.max(0) as usize) {
			let rect = &mut entry.rect;
			rect.left += dx;
			rect.top += dy;
			rect.right += dx;
			rect.bottom += dy;
		}
	}
}

/// The main map's interface, which each game makes again at its start: its
/// boxes placed again, its form resized and cleared, its command buttons
/// made again, its other buttons moved with their boxes, its players' panel
/// laid out again (keeping whether it lists its rows) and its maps' views
/// laid out again.
fn fit_game_interface(cx: &mut UiCx<'_>, gui: WindowId, width: u32, height: u32) {
	let interface = cx.ui.windows.part::<GameInterface>(gui);
	let (status_x, status_y) = (interface.status_left, interface.status_top);
	let (map_x, map_y) = (interface.boxes[0][0], interface.boxes[0][1]);
	GameInterface::place_boxes(cx, gui);
	resize(cx, gui, width, height);
	GameInterface::clear(cx, gui);
	GameInterface::remake_command_buttons(cx, gui);
	let interface = cx.ui.windows.part::<GameInterface>(gui);
	let (map_button, map_box) = (interface.map_button.id, interface.boxes[0]);
	shift(cx, map_button, map_box[0] - map_x, map_box[1] - map_y);
	let interface = cx.ui.windows.part::<GameInterface>(gui);
	let (dx, dy) = (
		interface.status_left - status_x,
		interface.status_top - status_y,
	);
	let others: Vec<WindowId> = interface
		.screen_buttons
		.iter()
		.chain(std::iter::once(&interface.spare_screen_button))
		.chain(interface.navigator_buttons.iter())
		.map(|b| b.id)
		.collect();
	for button in others {
		shift(cx, button, dx, dy);
	}
	let interface = cx.ui.windows.part::<GameInterface>(gui);
	let (expanded, hovered) = (interface.players_expanded, interface.toggle_hovered);
	GameInterface::init_player_list(cx, gui);
	let interface = cx.ui.windows.part_mut::<GameInterface>(gui);
	interface.players_expanded = expanded;
	interface.toggle_hovered = hovered;
	// As a game's start lays them out (GameInterface::init, control_game). A load
	// in a game (views_steps) also draws them again, which a fresh start
	// does not: the cities' marks would come out otherwise.
	MiniMap::init(cx, gui, -1, -1, 1);
	let advisors = cx.ui.advisors.id;
	MiniMap::init(cx, advisors, 0x12c, 0x91, 1);
}

/// What the start-up sets by the screen's size, set again for the new
/// size, but for the main interface, which only a game has.
fn fit_screens(cx: &mut UiCx<'_>, width: u32, height: u32) {
	let screen = cx.ui.console.id;
	let city_form = cx.ui.city_management.id;
	let block_before = centred_block_corner(cx);
	let city_before = CityManagementWindow::background_corner(cx, city_form);
	tooltip_hide(cx);
	cx.gs.scenario.screen_width = width as i32;
	cx.gs.scenario.screen_height = height as i32;
	// jgl.dll 0x1003b810: the screen surface made anew at the size, the
	// display left as it is.
	if let Some(graphics) = cx.es.window_graphics() {
		JglSystem::init_display_keep_resolution(
			cx,
			graphics,
			width as i32,
			height as i32,
			DEPTH_BITS,
			true,
		);
	}
	// The host window's resize reaches the main screen's form through
	// WindowEventSink::set_size, as the start-up's set_main_window does; the
	// line renderer then takes the form's new surface, as Console::init
	// does.
	JglSystem::set_window_pos(cx, 0, 0, width, height);
	cx.with_surface(SurfaceAt::Form(screen), |calls, s| {
		let es = civ3_engine::pcx::BufferOwner::es(calls);
		let mut renderer = std::mem::take(&mut es.opengl_renderer);
		renderer.set_draw_surface(es, Some(s));
		civ3_engine::pcx::BufferOwner::es(calls).opengl_renderer = renderer;
	});
	popup_set_owner(cx, Some(screen), 0, 0, width as i32, height as i32);
	let turn_window = cx.ui.windows.part::<Console>(screen).turn_window.id;
	resize(cx, turn_window, width, height);
	Console::restyle_turn_window(cx, screen);
	map_renderer_init(cx, 0, 0, width as i32, height as i32);
	let advisors = cx.ui.advisors.id;
	fit_advisors(cx, advisors);
	fit_city_form(cx, city_form, block_before, city_before, width, height);
	let diplomacy = cx.ui.diplomacy_window.id;
	resize(cx, diplomacy, width, height);
}

/// A new resolution taken at the main menu, where nothing open keeps the
/// old size: called each round of the main menu's wait.
pub fn screen_fit_at_menu(cx: &mut UiCx<'_>) {
	if !display::fit_wanted() || cx.ui.window_system.modal_count != 0 {
		return;
	}
	let Some(size) = display::refit() else {
		return;
	};
	fit_screens(cx, size.width, size.height);
	let gui = cx.ui.game_interface();
	if cx.ui.windows.part::<GameInterface>(gui).boxes_placed != 0 {
		GameInterface::place_boxes(cx, gui);
	}
	windows_update(cx);
	main_menu_style(cx);
	main_menu_draw(cx);
}

/// A new resolution taken on the main map, where nothing open keeps the
/// old size: called each round of the main map's waits for the person's
/// turn and of the network game.
pub fn screen_fit_on_map(cx: &mut UiCx<'_>) {
	if !display::fit_wanted() {
		return;
	}
	let screen = cx.ui.console.id;
	let city_form = cx.ui.city_management.id;
	if cx.ui.window_system.modal_count != 0
		|| engine_input_target(cx) != Some(screen)
		|| Window::shown(cx, city_form) != 0
		|| cx.ui.engine_pump_mask != 0
		|| cx.gs.quit_game != 0
	{
		return;
	}
	let Some(size) = display::refit() else {
		return;
	};
	// The map pixel in the screen's middle, which stays there. Centring on
	// the middle tile instead would move the map a tile at every resize.
	let console = cx.ui.windows.part::<Console>(screen);
	let middle_x = console.scroll_x + cx.gs.scenario.screen_width / 2;
	let middle_y = console.scroll_y + cx.gs.scenario.screen_height / 2;
	fit_screens(cx, size.width, size.height);
	let gui = cx.ui.game_interface();
	fit_game_interface(cx, gui, size.width, size.height);
	windows_update(cx);
	// The map and the interface drawn again, as Console::debug_start
	// asks for them.
	Console::set_scroll_position(
		cx,
		screen,
		middle_x - size.width as i32 / 2,
		middle_y - size.height as i32 / 2,
		1,
	);
	request_redraw(cx.ui);
	cx.ui.windows.part_mut::<Console>(screen).render.map_redraw = 1;
	dispatch::redraw(cx, gui);
}
