//! The game window's close handler: the quit confirmation where the main
//! screen holds the input in a game, the exit at once on the main menu or
//! with no game running, and the close ignored while another screen, popup
//! or a turn's phase without input is active.

use crate::engine::form::Window;
use crate::main_screen::MainScreen;
use crate::state::UiCx;

/// The game window's close: true where it was handled or ignored, false to
/// exit at once.
pub fn handle_window_close(cx: &mut UiCx<'_>) -> bool {
	if cx.ui.main_menu_shown != 0 || cx.gs.no_game_running != 0 {
		return false;
	}
	if cx.gs.quit_game != 0 || cx.ui.keys_off != 0 {
		return true;
	}
	let screen = cx.ui.main_screen.id;
	if cx.ui.windows.part::<MainScreen>(screen).turn_waiting == 0
		&& !civ3_game::net::multiplayer::is_multiplayer(cx.gs)
	{
		return true;
	}
	if cx.ui.engine_pump_mask != 0 {
		return true;
	}
	let city = cx.ui.city_form.id;
	if Window::shown(cx, city) != 0 {
		return true;
	}
	if crate::engine::window::window_routing::engine_input_target(cx) != Some(screen) {
		return true;
	}
	crate::dispatch::refresh(cx, screen);
	let gui = cx.ui.windows.part::<MainScreen>(screen).main_gui.id;
	crate::dispatch::refresh(cx, gui);
	MainScreen::cancel(cx, screen);
	true
}
