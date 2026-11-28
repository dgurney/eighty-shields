// The game window's close handler: opens the quit confirmation popup when the main
// screen holds input in-game, exits directly on the main menu or when no game
// is running, and ignores close requests while another screen, popup, or
// non-interactive turn phase is active.

#include "civ3/engine/window.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "platform/host/game_window.h"

namespace civ3::state {

namespace {

CIV3_GLOBAL(no_game_running, no_game_running, uint32_t);

// Returns true if the close was handled or ignored, false to exit at once.
bool handle_window_close() {
	if (civ3::main_menu_shown().get() || no_game_running().get()) return false;
	if (civ3::quit_game().get() || civ3::main_screen_input_disabled().get()) return true;
	const MainScreen screen = civ3::the_main_screen();
	if (!screen.turn_waiting() && !civ3::net::is_multiplayer()) return true;
	if (civ3::engine::engine_pump_mask().get()) return true;
	if (civ3::engine::window_shown(civ3::the_city_form().as<civ3::Window>())) return true;
	if (civ3::engine::engine_input_target() != screen.as<civ3::Window>()) return true;
	screen.as<civ3::Window>().refresh();
	civ3::cast<civ3::Window>(screen.main_gui()).refresh();
	civ3::ui::main_screen_cancel(screen);
	return true;
}

[[maybe_unused]] const bool registered = (platform::host::game_window::set_close_handler(handle_window_close), true);

} // namespace

} // namespace civ3::state
