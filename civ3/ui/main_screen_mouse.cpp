// The main screen's mouse (civ3/include/civ3/ui/main_screen.h): its
// buttons' presses, releases and double clicks and its moves, which choose
// a tile's unit, open a city or a unit's report, carry out a mode's command
// on a tile or start the go-to that a held button drags.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/native.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/ui/native/main_menu.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_consoledrag, "consoledrag");

} // namespace source_literals
} // namespace

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
CIV3_GLOBAL(espionage_screen_surface, espionage_screen, Surface);

// The interface's input shut off: by a task (keys_off) or the main menu.
bool input_off(const rc::Cpu& c) {
	return main_screen_input_disabled(c) || main_menu_shown(c);
}

// The go-to's command of a dragged unit, the command whose unit redraws the
// map; the modes: what a mode 5 cursor counts as, the go-to's, the like
// units' go-to's, and the arrow's cursor that says none.
constexpr uint32_t command_go_to = 0x10, can_redraw = 0x20000002;
constexpr int32_t mode_5 = 5, go_to = 1, like_go_to = 0x12, no_cursor = 0x7f00;
// The drag's and the click's timers: the hold that starts a drag and the
// wait for a double click, in milliseconds, of the windows' timer mode.
constexpr uint32_t hold_wait = 500, click_wait = 250, timer_mode = 5;
// The parts of a city's box under the mouse (main_screen_city_box_at): none,
// the espionage icon, the name [guess], the embassies' icon.
constexpr int32_t no_box = -1, box_name = 1, box_embassies = 2, box_espionage = 0;
// The debug mode's show-all copy, which a network game clears.
constexpr uint32_t reveal_all = 8, network_cleared = 0xc;

// The screen's mode, or 5 where its cursor says mode 5.
int32_t mode(MainScreen self) { return self.mode_5() ? mode_5 : self.mode().get(); }

bool reveals_all(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~network_cleared;
	return (game.debug_bits() & reveal_all) == reveal_all;
}

// The map's index of the tile (x, y), as the inlined map_tile callers make
// it: half a row per y.
uint32_t tile_index(const rc::Cpu& c, int32_t x, int32_t y) {
	return (u32((the_map(c).width() >> 1) * y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}
uint32_t tile_at_index(rc::Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile>(c, depth, the_map(c),
		static_cast<int32_t>(tile_index(c, x, y))).addr;
}

// A packed tile of a timer's context, and back: y half rows and x's half.
uint32_t pack(const rc::Cpu& c, int32_t x, int32_t y) { return tile_index(c, x, y); }
void unpack(const rc::Cpu& c, uint32_t packed, int32_t& x, int32_t& y) {
	const int32_t row = the_map(c).width() >> 1;
	const int32_t q = static_cast<int32_t>(packed & 0xffff) / row, r = static_cast<int32_t>(packed & 0xffff) % row;
	y = q & 0xffff;
	x = ((q & 1) + r * 2) & 0xffff;
}

// The tile's map brought to (x, y) and its top unit selected, where it is
// the screen player's and not the selected one's tile. `tail` says the
// selection is the caller's tail call, at its entry's depth.
void select_tile(rc::Cpu& c, uint32_t depth, MainScreen self, int32_t x, int32_t y, bool tail) {
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, civ3::EngineTimer(c, self.click_timer().addr));
	self.clicked_box_part() = no_box;
	self.clicked_city() = 0;
	civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::MainScreen(c, self.addr), x, y, 1, 0, 0);
	int32_t id = -1;
	if (civ3::direct_at<civ3::map::in_bounds>(c, depth, the_map(c), x, y)) {
		const uint32_t tile = tile_at_index(c, depth, x, y);
		// The list's second argument, none, pushed before the tile is asked.
		const uint32_t first = static_cast<uint32_t>(::civ3::Tile(c, tile).get_unit_at(c, depth + 4));
		id = civ3::direct_at<civ3::tile_units::get>(c, depth,
			the_tile_units(c), static_cast<int32_t>(first), 0);
	}
	const Unit top(c, find_unit(the_unit_list(c), id).addr);
	if (!top || top.owner() != self.screen_player()) return;
	if (const Unit current{c, self.current_unit()}; current && current.x() == x && current.y() == y) return;
	const uint32_t unit = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth, civ3::MainScreen(c, self.addr),
		x, y, 0);
	if (unit) civ3::direct_at<civ3::units::select>(c, tail ? 0 : depth, civ3::Unit(c, unit));
}

void clear_drag(MainScreen self) {
	for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
}

// A drag ended, the cursor kept as it is.
void end_drag(rc::Cpu& c, MainScreen self) {
	if (!self.dragging()) return;
	self.dragging() = 0;
	civ3::the_animator(c).keep_cursor() = 1;
}

// A drag's go-to aimed at (x, y), where the unit's tile is on the map: the
// go-to's command given where no mode is, the drag's end moved, and the
// drag's sound.
void drag_to(rc::Cpu& c, uint32_t depth, MainScreen self, int32_t x, int32_t y) {
	if (!self.mode()) civ3::direct_at<civ3::ui::main_screen_issue_command>(c, depth, civ3::MainScreen(c, self.addr),
		command_go_to, civ3::Unit(c, 0));
	self.drag()[2] = x;
	self.drag()[3] = y;
	if (direct_at<engine::feedback_on>(c, depth)) direct_at<engine::feedback_play>(c, depth, ::source_literals::str_consoledrag.ptr());
}

bool drag_from_on_map(const rc::Cpu& c, MainScreen self) {
	const Map map = the_map(c);
	return self.drag()[0] >= 0 && self.drag()[0] < map.width() && self.drag()[1] >= 0 && self.drag()[1] < map.height();
}

// The mode's command ended, with the range it showed, the screen refreshed
// where it showed one.
void end_mode(rc::Cpu& c, uint32_t set_depth, uint32_t depth, MainScreen self) {
	const int32_t shown = map_range_shown(c).get();
	civ3::direct_at<civ3::ui::main_screen_set_mode>(c, set_depth, civ3::MainScreen(c, self.addr), 0,
		static_cast<int32_t>(0xffffffff));
	map_range_shown(c) = 0;
	if (shown) ::civ3::Window(c, self.addr).refresh_at(c, depth);
}

} // namespace

void main_screen_left_released(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point, written in the arguments' slots as the
	// original has it.
	constexpr uint32_t depth = 0xc;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(0), ty = frame.arg<int32_t>(1);
	if (main_screen_input_disabled(c) || main_menu_shown(c) || key_swallowed(c).get()) return;
	if (self.double_clicked()) self.double_clicked() = 0;
	const MainGui gui(c, self.main_gui().addr);
	if (gui.unknown_587()) gui.unknown_587() = 0;
	// A mode's command ended; a go-to's carried out on the tile.
	const int32_t m = mode(self);
	if (m) end_mode(c, depth + 4, depth, self);
	if (m != go_to && m != like_go_to) return;
	self.left_held() = 0;
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, civ3::EngineTimer(c, self.hold_timer().addr));
	end_drag(c, self);
	clear_drag(self);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	if (!self.current_unit()) return;
	civ3::the_animator(c).keep_cursor() = 1;
	if (civ3::direct_at<civ3::units::can_perform_command>(c, depth,
		civ3::Unit(c, self.current_unit()), can_redraw))
		civ3::the_animator(c).map_redraw() = 1;
	civ3::direct_at<civ3::ui::main_screen_perform_action>(c, depth, civ3::MainScreen(c, self.addr), m,
		tx.get(), ty.get());
}

void main_screen_left_down(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	constexpr uint32_t depth = 4;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(0), ty = frame.arg<int32_t>(1);
	if (input_off(c)) return;
	// The press that ends a double click does nothing else.
	if (self.double_clicked()) {
		self.double_clicked() = 0;
		return;
	}
	if (self.mode()) return;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	if (!self.current_unit()) return;
	// Held on the tile, the selected unit's go-to can be dragged from it.
	self.left_held() = 1;
	const int32_t x = tx.get(), y = ty.get();
	civ3::direct_at<civ3::engine::timer_set_window>(c, depth + 8, civ3::EngineTimer(c, self.hold_timer().addr),
		code_of<&main_screen_hold_timer>(), self.addr, pack(c, x, y), hold_wait, timer_mode);
	const Unit u(c, self.current_unit());
	self.drag()[0] = u.x().get();
	self.drag()[1] = u.y().get();
	self.drag()[3] = y;
	self.drag()[2] = x;
	self.dragging() = 0;
}

uint32_t main_screen_hold_timer(rc::Cpu& c, uint32_t screen, uint32_t packed) {
	// The mouse's tile, written in the arguments' slots as the original has
	// it; the drag starts where the mouse is still on the held tile.
	constexpr uint32_t depth = 0xc;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(0), ty = frame.arg<int32_t>(1);
	if (!screen) return 0;
	const MainScreen self(c, screen);
	if (!self.left_held()) return 0;
	int32_t x, y;
	unpack(c, packed, x, y);
	civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), self.mouse_x(),
		self.mouse_y(), tx.ptr(), ty.ptr());
	if (tx.get() != x || ty.get() != y || !drag_from_on_map(c, self)) return 0;
	drag_to(c, depth, self, x, y);
	return 0;
}

uint32_t main_screen_click_timer(rc::Cpu& c, uint32_t screen, uint32_t packed) {
	// No double click came: the tile of the click selected.
	if (!screen) return 0;
	int32_t x, y;
	unpack(c, packed, x, y);
	select_tile(c, 0xc, MainScreen(c, screen), x, y, true);
	return 0;
}

void main_screen_left_up(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point, x below the frame and y in the argument's
	// slot, as the original has them.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	const Local<int32_t> tx = frame.local<int32_t>(4), ty = frame.arg<int32_t>(1);
	last_zoom_city(c) = -1;
	if (key_swallowed(c).get()) {
		key_swallowed(c) = 0;
		return;
	}
	if (main_menu_shown(c)) {
		civ3::direct_at<civ3::ui::main_menu_click>(c, depth, sx, sy);
		return;
	}
	if (main_screen_input_disabled(c)) return;
	self.left_held() = 0;
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, civ3::EngineTimer(c, self.hold_timer().addr));
	end_drag(c, self);
	clear_drag(self);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	// A mode's command carried out on the tile.
	const int32_t m = mode(self);
	if (m) end_mode(c, depth, depth, self);
	if (m == mode_5) return;
	if (m) {
		civ3::the_animator(c).keep_cursor() = 1;
		civ3::direct_at<civ3::ui::main_screen_perform_action>(c, depth, civ3::MainScreen(c, self.addr), m,
			tx.get(), ty.get());
		return;
	}
	// Else what the click came on: a city's box, else a city's tile, and the
	// unit there; with neither, the tile selected now, else after the wait
	// for a double click.
	self.clicked_box_part() = static_cast<int32_t>(
		static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_city_box_at>(c, depth, civ3::MainScreen(c, self.addr), sx, sy,
			self.clicked_city().addr)));
	const int32_t x = tx.get(), y = ty.get();
	if (self.clicked_box_part() == no_box) self.clicked_city() = civ3::direct_at<civ3::map::city_at>(c, depth, x, y).addr;
	self.clicked_unit() = civ3::direct_at<civ3::ui::main_screen_unit_at>(c, depth, civ3::MainScreen(c, self.addr),
		x, y, 0);
	if (!self.clicked_city() && self.clicked_box_part() == no_box) {
		select_tile(c, depth, self, x, y, false);
		return;
	}
	civ3::direct_at<civ3::engine::timer_set_window>(c, depth, civ3::EngineTimer(c, self.click_timer().addr),
		code_of<&main_screen_click_timer>(), self.addr, pack(c, x, y), click_wait, timer_mode);
}

void main_screen_right_up(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point in the arguments' slots, and the mouse's tile
	// below the frame and in x's slot, as the original has them.
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(0), ty = frame.arg<int32_t>(1), mx = frame.local<int32_t>(4), my = frame.arg<int32_t>(0);
	last_zoom_city(c) = -1;
	if (input_off(c)) return;
	end_drag(c, self);
	clear_drag(self);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	if (mode(self)) {
		// A mode cancelled: the arrow back, and the mode's target and path
		// worked out again for the mouse's tile where it is off the map.
		const bool shown = map_range_shown(c).get() != 0;
		if (self.mode())
			civ3::direct_at<civ3::ui::main_screen_mode_cursor>(c, depth, civ3::MainScreen(c, self.addr), 0,
				cursor_hot_x(c)[0].get(),
				cursor_hot_y(c)[0].get());
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
			self.mouse_x(), self.mouse_y(), mx.ptr(), my.ptr()))) {
			civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
				mx.get(), my.get());
			if (self.mode() && self.mode() != no_cursor) civ3::direct_at<civ3::ui::main_screen_mode_path>(c, depth,
				civ3::MainScreen(c, self.addr));
		}
		map_range_shown(c) = 0;
		if (shown) ::civ3::Window(c, self.addr).refresh_at(c, depth);
		return;
	}
	// A city's box's icons open their Civilopedia pages; elsewhere the tile's
	// menu.
	const int32_t part = civ3::direct_at<civ3::ui::main_screen_city_box_at>(c, depth,
		civ3::MainScreen(c, self.addr), sx, sy, mx.ptr().as<uint32_t>());
	if (part == no_box)
		civ3::direct_at<civ3::ui::main_screen_right_click_tile>(c, depth, civ3::MainScreen(c, self.addr),
			tx.get(), ty.get(), sx, sy);
	else if (part == box_embassies)
		civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
			::civ3::source_literals::str_gcon_embassies.ptr().addr, 1);
	else if (part == box_espionage)
		civ3::direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::the_civilopedia(c),
			::civ3::source_literals::str_gcon_espionage.ptr().addr, 1);
}

void main_screen_mouse_move(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point in the arguments' slots, x in y's and y in
	// x's, as the original has them.
	constexpr uint32_t depth = 0xc;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(1), ty = frame.arg<int32_t>(0);
	self.mouse_x() = sx;
	self.mouse_y() = sy;
	if (input_off(c)) return;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	// A drag's go-to follows the mouse onto another tile.
	if (drag_from_on_map(c, self)) {
		const int32_t x = tx.get(), y = ty.get();
		if (x != self.drag()[2] || y != self.drag()[3]) drag_to(c, depth, self, x, y);
		return;
	}
	// Else the mode's target for the tile; where it has none the mode ends,
	// and the target and path are worked out for the mouse's tile where it is
	// off the map.
	if (!civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth,
		civ3::MainScreen(c, self.addr), tx.get(),
		ty.get())) {
		if (self.mode()) {
			self.mode() = 0;
			self.mode_5() = 0;
			civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, civ3::Window(c, self.addr),
				static_cast<int32_t>(no_cursor));
			civ3::direct_at<civ3::engine::cursor_update>(c, depth);
		}
		self.unknown_4ed4() = -1;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
			self.mouse_x(), self.mouse_y(), tx.ptr(), ty.ptr()))) {
			civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
				tx.get(), ty.get());
			if (self.mode() && self.mode() != no_cursor) civ3::direct_at<civ3::ui::main_screen_mode_path>(c, depth,
				civ3::MainScreen(c, self.addr));
		}
	}
	Window(c, self.main_gui().addr).mouse_move_at(c, depth, u32(sx), u32(sy));
}

void main_screen_left_double_click(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	constexpr uint32_t depth = 8, inner = 0x10;
	const Frame frame(c);
	const Local<int32_t> tx = frame.arg<int32_t>(0), ty = frame.arg<int32_t>(1);
	if (main_menu_shown(c)) {
		civ3::direct_at<civ3::ui::main_menu_pick>(c, depth, static_cast<int32_t>(0xffffffff));
		return;
	}
	if (main_screen_input_disabled(c)) return;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy, tx.ptr(),
		ty.ptr()))) return;
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, civ3::EngineTimer(c, self.click_timer().addr));
	end_drag(c, self);
	clear_drag(self);
	const int32_t screen = self.screen_player();
	if (mode(self)) {
		civ3::direct_at<civ3::ui::main_screen_mode_reset>(c, inner, civ3::MainScreen(c, self.addr));
	} else if (self.clicked_box_part() != no_box) {
		// A city's box: its espionage, but on its name.
		if (self.clicked_box_part() != box_name)
			civ3::direct_at<civ3::ui::espionage_screen_open>(c, inner, espionage_screen_surface(c).addr,
				static_cast<int32_t>(0xffffffff));
	} else {
		// The clicked city opened: the screen player's where it has explored
		// the city's tile, another's only with the debug mode's show-all.
		if (const City city{c, self.clicked_city()}) {
			bool open = false;
			if (city.owner() == screen || reveals_all(c, inner)) {
				if (reveals_all(c, inner)) {
					open = true;
				} else {
					const uint32_t p = player(c, u32(screen)).addr;
					open = static_cast<uint8_t>(civ3::direct_at<civ3::ui::player_has_explored_tile>(c, inner,
						civ3::Player(c, p), u32(int32_t{city.x()}), int32_t{city.y()})) ||
					       reveals_all(c, inner);
				}
			}
			if (open) civ3::direct_at<civ3::cities::zoom_to>(c, inner, civ3::City(c, city.addr), 0);
		}
		// Another player's unit there: its report, where the screen player
		// sees its tile.
		if (const Unit u{c, self.clicked_unit()}; u && u.owner() != screen) {
			const int32_t x = u.x(), y = u.y();
			const Tile t0(c, tile_at_index(c, inner + 4, x, y));
			const uint32_t a = t0.visible()[0];
			const uint32_t b = Tile(c, tile_at_index(c, inner + 4, x, y)).visible()[1];
			const uint32_t d = Tile(c, tile_at_index(c, inner + 4, x, y)).visible()[2];
			const uint32_t recon = Tile(c, tile_at_index(c, inner + 4, x, y)).visible_by_recon();
			const uint32_t id = u32(player(c, u32(screen)).id());
			if (((recon | d) | b | a) & 1u << (id & 31) || reveals_all(c, inner))
				civ3::direct_at<civ3::ui::main_screen_other_unit>(c, inner, civ3::MainScreen(c, self.addr),
					civ3::Unit(c, self.clicked_unit()), 0);
		}
	}
	self.clicked_box_part() = no_box;
	self.clicked_city() = 0;
	self.double_clicked() = 1;
}

uint32_t player_has_explored_tile(rc::Cpu& c, Player self, uint32_t x, int32_t y) {
	const uint32_t tile = civ3::direct_at<civ3::map::tile>(c, 4, the_map(c),
		static_cast<int32_t>(tile_index(c, int32_t(x & 0xffff), y))).addr;
	return (1u << (u32(self.id()) & 31) & Tile(c, tile).explored()) != 0;
}

// The part of a city's box under the screen's point (sx, sy) of the tile
// it is on, and the city in `city`: for each city of the list in order, it
// held in `city`, where it is within three tiles of the tile across and its
// y three below to three above it (its first three by map_wrap_y, the rest
// wrapped where the map wraps vertically), the HUD's icon under the point
// where its HUD was drawn; the first icon found, else -1 and no city (none
// for a point on no tile). The tile is locals 0x10 and 4 below the entry
// esp, as the original's.
int32_t main_screen_city_box_at(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy, gaddr<uint32_t> city) {
	constexpr uint32_t depth = 0x1c;
	const gaddr<int32_t> tx = civ3::Frame(c).local<int32_t>(0x10).ptr(), ty = civ3::Frame(c).local<int32_t>(4).ptr();
	const auto none = [&] {
		deref(c, city) = 0;
		return -1;
	};
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), sx, sy,
		tx.addr, ty.addr))) return none();
	const Map map = the_map(c);
	const IdList cities = the_city_list(c);
	const int32_t x = deref(c, tx);
	int32_t found = -1;
	for (int32_t i = 0; i <= cities.last(); ++i) {
		uint32_t at = 0;
		if (cities.slots().get() && i >= 0) {
			const uint32_t item = cities.slots()[u32(i)].item();
			at = item ? item - IdList::item_base : 0;
		}
		deref(c, city) = at;
		if (!at) continue;
		const auto city_x = [&] { return int32_t{City(c, deref(c, city).get()).x()}; };
		const auto city_y = [&] { return int32_t{City(c, deref(c, city).get()).y()}; };
		bool across = false;
		for (int32_t d = 3; d >= -3 && !across; --d) across = city_x() == direct_at<map::wrap_x>(c, depth, map, x + d);
		if (!across) continue;
		const int32_t y = deref(c, ty);
		bool down = false;
		for (int32_t d = 3; d >= 1 && !down; --d) down = city_y() == direct_at<map::wrap_y>(c, depth, map, y + d);
		if (!down) {
			const int32_t cy = city_y();
			const bool wraps = (map.wrap_flags() & Map::wraps_y) != 0;
			for (int32_t d = 0; d >= -3 && !down; --d) {
				int32_t v = y + d;
				if (wraps) v = v < 0 ? v + map.height() : v >= map.height() ? v - map.height() : v;
				down = cy == v;
			}
			if (!down) continue;
		}
		const City hit(c, deref(c, city).get());
		if (found == -1 && hit.hud_drawn()) found = direct_at<cities::hud_icon_at>(c, depth, hit, sx, sy, hit.addr);
		if (found != -1) return found;
	}
	return none();
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_left_released, civ3::ui::main_screen_left_released);
CIV3_ADAPTER(main_screen_city_box_at, civ3::ui::main_screen_city_box_at);
CIV3_ADAPTER(main_screen_left_down, civ3::ui::main_screen_left_down);
CIV3_ADAPTER(main_screen_hold_timer, civ3::ui::main_screen_hold_timer);
CIV3_ADAPTER(main_screen_click_timer, civ3::ui::main_screen_click_timer);
CIV3_ADAPTER(main_screen_left_up, civ3::ui::main_screen_left_up);
CIV3_ADAPTER(main_screen_right_up, civ3::ui::main_screen_right_up);
CIV3_ADAPTER(main_screen_mouse_move, civ3::ui::main_screen_mouse_move);
CIV3_ADAPTER(main_screen_left_double_click, civ3::ui::main_screen_left_double_click);
CIV3_ADAPTER(player_has_explored_tile, civ3::ui::player_has_explored_tile);
