// The screen following the window (civ3/include/civ3/ui/screen_fit.h). New
// code with no original address: the original chooses its resolution once,
// as it starts.
//
// A new resolution is taken only where the game waits with nothing open
// over the main menu or the main map, and leaves every screen as a fresh
// start at that size would: what the start-up places by the screen's size is
// placed again by the original's own code where that only places things
// (popup_set_owner, map_renderer_init, main_gui_place_boxes, map_view_lay_out
// and the start-ups' placing halves); screen-sized forms are resized, not
// made again, which would reset them and their children; what the start-up
// placed around the screen's middle with code that also makes controls or
// loads art is moved by the change of that middle's corner; and only what
// the original itself makes again mid-game is made again (the command
// buttons, as units_control_toggle makes them).
//
// Left alone: the Civilopedia's hit surface, screen-sized but read only
// inside its fixed-size form; a unit's copy of the screen's size, which
// nothing reads; and the fonts the start-up picks, which differ only for a
// screen 800 wide, below the least resolution.
#include "civ3/ui/screen_fit.h"
#include "civ3/engine/state.h"

#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_menu.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screens_start_up.h"
#include "platform/display.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The game's depth, which it asks of the display as it starts.
constexpr uint32_t depth_bits = 16;

// The window moved by (dx, dy), its frame's corner where it has one, else its
// client area's, as window_move takes it.
void shift(Window window, int32_t dx, int32_t dy) {
	const bool framed = window.style() & Window::child;
	const int32_t x = framed ? window.left() : window.area_left();
	const int32_t y = framed ? window.top() : window.area_top();
	engine::window_move(window, static_cast<uint32_t>(x + dx), static_cast<uint32_t>(y + dy));
}

template <class Box> void shift_box(Box box, int32_t dx, int32_t dy) {
	box[0] = box[0] + dx;
	box[1] = box[1] + dy;
	box[2] = box[2] + dx;
	box[3] = box[3] + dy;
}

// A frameless form over the whole screen given the new size as
// window_create gives it to a new one: its client area and its surface, in
// the windows' palette. window_resize would leave the palette out and paint
// the form, which a fresh start never asks of these (the diplomacy screen's
// paint draws a partner who is not there).
void resize(Form form, uint32_t width, uint32_t height) {
	const Window window = form.window();
	window.area_right() = window.area_left() + static_cast<int32_t>(width);
	window.area_bottom() = window.area_top() + static_cast<int32_t>(height);
	window.initial_area().right() = window.area_right();
	window.initial_area().bottom() = window.area_bottom();
	engine::form_make_surface(form, static_cast<int32_t>(width), static_cast<int32_t>(height), window.flags());
}

// The advisors' form and its screens, which take its place, moved to its
// new place.
void fit_advisors(AdvisorsForm advisors) {
	const int32_t left = advisors.area_left(), top = advisors.area_top();
	advisors_place_area(advisors);
	const int32_t dx = advisors.area_left() - left, dy = advisors.area_top() - top;
	shift(advisors.form().window(), dx, dy);
	for (uint32_t k = 0; k < 8; ++k)
		if (const Form screen{advisors.screens()[k].get().as<Form>()}) shift(screen.window(), dx, dy);
	const MilitaryAdvisor military = the_military_advisor();
	military.screen_left() = military.screen_left() + dx;
	military.screen_top() = military.screen_top() + dy;
}

// The city screen: its boxes placed again; its scroll bar, which its
// start-up places by the 1024 by 768 block's corner, and its queue's window,
// buttons and tips, placed by its background's, moved with them.
void fit_city_form(CityForm city, std::pair<int32_t, int32_t> block_before, std::pair<int32_t, int32_t> before,
                   uint32_t width, uint32_t height) {
	resize(city.form(), width, height);
	city_form_place_boxes(city);
	const auto [block_x, block_y] = centred_block_corner();
	shift(city.units_scroll_bar().as<Window>(), block_x - block_before.first, block_y - block_before.second);
	const auto [x, y] = city_form_background_corner(city);
	const int32_t dx = x - before.first, dy = y - before.second;
	shift(city.queue_window().window(), dx, dy);
	const auto button = [&](Button b, auto box) {
		shift_box(box, dx, dy);
		if (b.as<Window>().style() & Window::made) shift(b.as<Window>(), dx, dy);
	};
	button(city.previous_button(), city.previous_box());
	button(city.next_button(), city.next_box());
	button(city.city_view_button(), city.city_view_box());
	button(city.close_button(), city.close_box());
	button(city.hurry_button(), city.hurry_box());
	button(city.resources_button(), city.resources_box());
	button(city.governor_button(), city.governor_box());
	button(city.draft_button(), city.draft_box());
	button(city.production_button(), city.production_box());
	const RegionMap tips = city.window().regions();
	for (int32_t k = 0; k < tips.count(); ++k) {
		const UiRect rect = tips.entries()[k].rect();
		rect.left() = rect.left() + dx;
		rect.top() = rect.top() + dy;
		rect.right() = rect.right() + dx;
		rect.bottom() = rect.bottom() + dy;
	}
}

// The main map's interface, which each game makes again at its start: its
// boxes placed again, its form resized and cleared, its command buttons made
// again, its other buttons moved with their boxes, its players' panel laid
// out again (keeping whether it lists its rows) and its maps' views laid out
// again.
void fit_main_gui(MainGui gui, uint32_t width, uint32_t height) {
	const int32_t status_x = gui.status_left(), status_y = gui.status_top();
	const UiRect map_box = civ3::cast<UiRect>(gui.boxes()[0]);
	const int32_t map_x = map_box.left(), map_y = map_box.top();
	main_gui_place_boxes(gui);
	resize(gui.form(), width, height);
	main_gui_clear(gui);
	main_gui_remake_command_buttons(gui);
	shift(gui.map_button().as<Window>(), map_box.left() - map_x, map_box.top() - map_y);
	const int32_t dx = gui.status_left() - status_x, dy = gui.status_top() - status_y;
	for (uint32_t k = 0; k < 6; ++k) shift(gui.screen_buttons()[k].as<Window>(), dx, dy);
	shift(gui.button_ff44().as<Window>(), dx, dy);
	for (uint32_t k = 0; k < 8; ++k) shift(gui.navigator_buttons()[k].as<Window>(), dx, dy);
	const uint8_t expanded = gui.players_expanded(), hovered = gui.toggle_hovered();
	main_gui_lay_out_players_panel(gui);
	gui.players_expanded() = expanded;
	gui.toggle_hovered() = hovered;
	// As a game's start lays them out (main_gui_start, game_loop). A load
	// in a game (views_steps) also draws them again, which a fresh start
	// does not: the cities' marks would come out otherwise.
	map_view_lay_out(civ3::cast<MapView>(gui.navigator()), -1, -1, 1);
	map_view_lay_out(the_advisor_map_view(), 0x12c, 0x91, 1);
}

// What the start-up sets by the screen's size, set again for the new size,
// but for the main interface, which only a game has.
void fit_screens(uint32_t width, uint32_t height) {
	const MainScreen screen = the_main_screen();
	const auto block_before = centred_block_corner();
	const auto city_before = city_form_background_corner(the_city_form());
	engine::tooltip_hide();
	the_scenario().screen_width() = static_cast<int32_t>(width);
	the_scenario().screen_height() = static_cast<int32_t>(height);
	// jgl.dll 0x1003b810: the screen surface made anew at the size, the
	// display left as it is.
	engine::window_graphics().keep_mode(width, height, depth_bits, 1);
	// The host window's resize reaches the main screen's form through
	// engine_sink_size, as the start-up's window_set_host does; the line
	// renderer then takes the form's new surface, as main_screen_init does.
	engine::window_graphics().place_window(0, 0, width, height);
	engine::opengl_init(the_line_renderer(), screen.surface());
	popup_set_owner(screen.as<Window>().ptr(), 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height));
	resize(screen.turn_window(), width, height);
	turn_window_restyle(screen);
	const Map map = the_scenario().map();
	map_renderer_init(civ3::cast<MapRenderer>(map.renderer()), 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), map);
	fit_advisors(the_advisors());
	fit_city_form(the_city_form(), block_before, city_before, width, height);
	resize(the_diplomacy_form().form(), width, height);
}

} // namespace

void screen_fit_at_menu() {
	if (!platform::display::fit_wanted() || engine::window_system().modal_count() != 0) return;
	const std::optional<platform::display::Size> size = platform::display::refit();
	if (!size) return;
	fit_screens(size->width, size->height);
	const MainGui gui = civ3::cast<MainGui>(the_main_screen().main_gui());
	if (gui.boxes_placed()) main_gui_place_boxes(gui);
	engine::windows_update();
	main_menu_style();
	main_menu_draw();
}

void screen_fit_on_map() {
	if (!platform::display::fit_wanted()) return;
	const MainScreen screen = the_main_screen();
	if (engine::window_system().modal_count() != 0 || engine::engine_input_target() != screen.as<Window>() ||
	    engine::window_shown(the_city_form().as<Window>()) || engine::engine_pump_mask() != 0 || quit_game() != 0)
		return;
	const std::optional<platform::display::Size> size = platform::display::refit();
	if (!size) return;
	// The map pixel in the screen's middle, which stays there. Centring on
	// the middle tile instead would move the map a tile at every resize.
	const int32_t middle_x = screen.scroll_x() + the_scenario().screen_width() / 2;
	const int32_t middle_y = screen.scroll_y() + the_scenario().screen_height() / 2;
	fit_screens(size->width, size->height);
	const MainGui gui = civ3::cast<MainGui>(screen.main_gui());
	fit_main_gui(gui, size->width, size->height);
	engine::windows_update();
	// The map and the interface drawn again, as main_screen_debug_start
	// asks for them.
	main_screen_scroll_to(screen, middle_x - static_cast<int32_t>(size->width) / 2, middle_y - static_cast<int32_t>(size->height) / 2, 0, 1);
	request_redraw();
	civ3::cast<Animator>(screen.animator()).map_redraw() = 1;
	gui.as<Window>().refresh();
}

} // namespace civ3::ui
