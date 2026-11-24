// The main screen's mouse (civ3/include/civ3/ui/main_screen.h): its
// buttons' presses, releases and double clicks and its moves, which choose
// a tile's unit, open a city or a unit's report, carry out a mode's command
// on a tile or start the go-to that a held button drags.

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(main_screen_set_mode);
CIV3_HAND_WRITTEN(main_screen_mode_cursor);
CIV3_HAND_WRITTEN(main_screen_mode_target);
CIV3_HAND_WRITTEN(main_screen_mode_path);
CIV3_HAND_WRITTEN(main_screen_mode_reset);
CIV3_HAND_WRITTEN(main_screen_perform_action);
CIV3_HAND_WRITTEN(main_screen_right_click_tile);
CIV3_HAND_WRITTEN(main_screen_unit_at);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_issue_command);
CIV3_HAND_WRITTEN(main_screen_other_unit);
CIV3_HAND_WRITTEN(main_menu_pick);
CIV3_HAND_WRITTEN(main_menu_click);
CIV3_HAND_WRITTEN(player_has_explored_tile);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(city_at);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(map_in_bounds);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(tile_units_get);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(timer_set_window);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(cursor_update);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(espionage_screen_open);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t rd(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

// The interface's input shut off: by a task (keys_off) or the main menu.
bool input_off(const rc::Cpu& c) {
	return rc::rd8(c.mem, globals::keys_off) || rc::rd8(c.mem, globals::main_menu_shown);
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
// The interface's slot of the mouse's move.
constexpr uint32_t mouse_move_slot = 0x6c;

// The screen's mode, or 5 where its cursor says mode 5.
int32_t mode(MainScreen self) { return self.mode_5() ? mode_5 : self.mode().get(); }

bool reveals_all(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~network_cleared;
	return (game.debug_bits() & reveal_all) == reveal_all;
}

// The map's index of the tile (x, y), as the inlined map_tile callers make
// it: half a row per y.
uint32_t tile_index(const rc::Cpu& c, int32_t x, int32_t y) {
	return (u32((the_map(c).width() >> 1) * y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}
uint32_t tile_at_index(rc::Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return method_at(c, depth, civ3_map_tile, globals::map, {tile_index(c, x, y)});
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
	method_at(c, depth, civ3_timer_reset, self.click_timer().addr);
	self.clicked_box_part() = no_box;
	self.clicked_city() = 0;
	method_at(c, depth, civ3_main_screen_center_on, self.addr, {u32(x), u32(y), 1, 0, 0});
	int32_t id = -1;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_map_in_bounds, globals::map, {u32(x), u32(y)}))) {
		const uint32_t tile = tile_at_index(c, depth, x, y);
		// The list's second argument, none, pushed before the tile is asked.
		const uint32_t first = virtual_at(c, depth + 4, tile, Tile::get_unit_slot);
		id = static_cast<int32_t>(method_at(c, depth, civ3_tile_units_get, globals::tile_units, {first, 0}));
	}
	const Unit top(c, find_unit(the_unit_list(c), id).addr);
	if (!top || top.owner() != self.screen_player()) return;
	if (const Unit current{c, self.current_unit()}; current && current.x() == x && current.y() == y) return;
	const uint32_t unit = method_at(c, depth, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
	if (unit) method_at(c, tail ? 0 : depth, civ3_unit_select, unit);
}

void clear_drag(MainScreen self) {
	for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
}

// A drag ended, the cursor kept as it is.
void end_drag(rc::Cpu& c, MainScreen self) {
	if (!self.dragging()) return;
	self.dragging() = 0;
	Field<uint8_t>(c.mem, globals::keep_cursor) = 1;
}

// A drag's go-to aimed at (x, y), where the unit's tile is on the map: the
// go-to's command given where no mode is, the drag's end moved, and the
// drag's sound.
void drag_to(rc::Cpu& c, uint32_t depth, MainScreen self, int32_t x, int32_t y) {
	if (!self.mode()) method_at(c, depth, civ3_main_screen_issue_command, self.addr, {command_go_to, 0});
	self.drag()[2] = x;
	self.drag()[3] = y;
	if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_consoledrag});
}

bool drag_from_on_map(const rc::Cpu& c, MainScreen self) {
	const Map map = the_map(c);
	return self.drag()[0] >= 0 && self.drag()[0] < map.width() && self.drag()[1] >= 0 && self.drag()[1] < map.height();
}

// The mode's command ended, with the range it showed, the screen refreshed
// where it showed one.
void end_mode(rc::Cpu& c, uint32_t set_depth, uint32_t depth, MainScreen self) {
	const int32_t shown = rd(c, globals::map_range_shown);
	method_at(c, set_depth, civ3_main_screen_set_mode, self.addr, {0, 0xffffffff});
	Field<int32_t>(c.mem, globals::map_range_shown) = 0;
	if (shown) virtual_at(c, depth, self.addr, Window::refresh_slot);
}

} // namespace

void main_screen_left_released(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point, written in the arguments' slots as the
	// original has it.
	constexpr uint32_t depth = 0xc;
	const uint32_t tx = c.esp + 4, ty = c.esp + 8;
	if (rc::rd8(c.mem, globals::keys_off) || rc::rd8(c.mem, globals::main_menu_shown) || rc::rd8(c.mem, globals::key_swallowed)) return;
	if (self.double_clicked()) self.double_clicked() = 0;
	const MainGui gui(c, self.addr + MainScreen::main_gui_at);
	if (gui.unknown_587()) gui.unknown_587() = 0;
	// A mode's command ended; a go-to's carried out on the tile.
	const int32_t m = mode(self);
	if (m) end_mode(c, depth + 4, depth, self);
	if (m != go_to && m != like_go_to) return;
	self.left_held() = 0;
	method_at(c, depth, civ3_timer_reset, self.hold_timer().addr);
	end_drag(c, self);
	clear_drag(self);
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	if (!self.current_unit()) return;
	Field<uint8_t>(c.mem, globals::keep_cursor) = 1;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_perform_command, self.current_unit(), {can_redraw})))
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	method_at(c, depth, civ3_main_screen_perform_action, self.addr, {u32(m), rc::rd32(c.mem, tx), rc::rd32(c.mem, ty)});
}

void main_screen_left_down(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	constexpr uint32_t depth = 4;
	const uint32_t tx = c.esp + 4, ty = c.esp + 8;
	if (input_off(c)) return;
	// The press that ends a double click does nothing else.
	if (self.double_clicked()) {
		self.double_clicked() = 0;
		return;
	}
	if (self.mode()) return;
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	if (!self.current_unit()) return;
	// Held on the tile, the selected unit's go-to can be dragged from it.
	self.left_held() = 1;
	const int32_t x = rd(c, tx), y = rd(c, ty);
	method_at(c, depth + 8, civ3_timer_set_window, self.hold_timer().addr,
	          {entries::main_screen_hold_timer, self.addr, pack(c, x, y), hold_wait, timer_mode});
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
	const uint32_t tx = c.esp + 4, ty = c.esp + 8;
	if (!screen) return 0;
	const MainScreen self(c, screen);
	if (!self.left_held()) return 0;
	int32_t x, y;
	unpack(c, packed, x, y);
	method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(self.mouse_x()), u32(self.mouse_y()), tx, ty});
	if (rd(c, tx) != x || rd(c, ty) != y || !drag_from_on_map(c, self)) return 0;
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
	const uint32_t tx = c.esp - 4, ty = c.esp + 8;
	Field<int32_t>(c.mem, globals::zoom_city) = -1;
	if (rc::rd8(c.mem, globals::key_swallowed)) {
		Field<uint8_t>(c.mem, globals::key_swallowed) = 0;
		return;
	}
	if (rc::rd8(c.mem, globals::main_menu_shown)) {
		call_at(c, depth, civ3_main_menu_click, {u32(sx), u32(sy)});
		return;
	}
	if (rc::rd8(c.mem, globals::keys_off)) return;
	self.left_held() = 0;
	method_at(c, depth, civ3_timer_reset, self.hold_timer().addr);
	end_drag(c, self);
	clear_drag(self);
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	// A mode's command carried out on the tile.
	const int32_t m = mode(self);
	if (m) end_mode(c, depth, depth, self);
	if (m == mode_5) return;
	if (m) {
		Field<uint8_t>(c.mem, globals::keep_cursor) = 1;
		method_at(c, depth, civ3_main_screen_perform_action, self.addr, {u32(m), rc::rd32(c.mem, tx), rc::rd32(c.mem, ty)});
		return;
	}
	// Else what the click came on: a city's box, else a city's tile, and the
	// unit there; with neither, the tile selected now, else after the wait
	// for a double click.
	self.clicked_box_part() = static_cast<int32_t>(
		method_at(c, depth, civ3_main_screen_city_box_at, self.addr, {u32(sx), u32(sy), self.clicked_city().addr}));
	const int32_t x = rd(c, tx), y = rd(c, ty);
	if (self.clicked_box_part() == no_box) self.clicked_city() = call_at(c, depth, civ3_city_at, {u32(x), u32(y)});
	self.clicked_unit() = method_at(c, depth, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
	if (!self.clicked_city() && self.clicked_box_part() == no_box) {
		select_tile(c, depth, self, x, y, false);
		return;
	}
	method_at(c, depth, civ3_timer_set_window, self.click_timer().addr,
	          {entries::main_screen_click_timer, self.addr, pack(c, x, y), click_wait, timer_mode});
}

void main_screen_right_up(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point in the arguments' slots, and the mouse's tile
	// below the frame and in x's slot, as the original has them.
	constexpr uint32_t depth = 0x14;
	const uint32_t tx = c.esp + 4, ty = c.esp + 8, mx = c.esp - 4, my = c.esp + 4;
	Field<int32_t>(c.mem, globals::zoom_city) = -1;
	if (input_off(c)) return;
	end_drag(c, self);
	clear_drag(self);
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	if (mode(self)) {
		// A mode cancelled: the arrow back, and the mode's target and path
		// worked out again for the mouse's tile where it is off the map.
		const bool shown = rd(c, globals::map_range_shown) != 0;
		if (self.mode())
			method_at(c, depth, civ3_main_screen_mode_cursor, self.addr,
			          {0, rc::rd32(c.mem, globals::cursor_hot_x), rc::rd32(c.mem, globals::cursor_hot_y)});
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(self.mouse_x()), u32(self.mouse_y()), mx, my})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr, {rc::rd32(c.mem, mx), rc::rd32(c.mem, my)});
			if (self.mode() && self.mode() != no_cursor) method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
		Field<int32_t>(c.mem, globals::map_range_shown) = 0;
		if (shown) virtual_at(c, depth, self.addr, Window::refresh_slot);
		return;
	}
	// A city's box's icons open their Civilopedia pages; elsewhere the tile's
	// menu.
	const int32_t part = static_cast<int32_t>(method_at(c, depth, civ3_main_screen_city_box_at, self.addr, {u32(sx), u32(sy), mx}));
	if (part == no_box)
		method_at(c, depth, civ3_main_screen_right_click_tile, self.addr, {rc::rd32(c.mem, tx), rc::rd32(c.mem, ty), u32(sx), u32(sy)});
	else if (part == box_embassies)
		method_at(c, depth, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_embassies, 1});
	else if (part == box_espionage)
		method_at(c, depth, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_espionage, 1});
}

void main_screen_mouse_move(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	// The tile under the point in the arguments' slots, x in y's and y in
	// x's, as the original has them.
	constexpr uint32_t depth = 0xc;
	const uint32_t tx = c.esp + 8, ty = c.esp + 4;
	self.mouse_x() = sx;
	self.mouse_y() = sy;
	if (input_off(c)) return;
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	// A drag's go-to follows the mouse onto another tile.
	if (drag_from_on_map(c, self)) {
		const int32_t x = rd(c, tx), y = rd(c, ty);
		if (x != self.drag()[2] || y != self.drag()[3]) drag_to(c, depth, self, x, y);
		return;
	}
	// Else the mode's target for the tile; where it has none the mode ends,
	// and the target and path are worked out for the mouse's tile where it is
	// off the map.
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_mode_target, self.addr, {rc::rd32(c.mem, tx), rc::rd32(c.mem, ty)}))) {
		if (self.mode()) {
			self.mode() = 0;
			self.mode_5() = 0;
			method_at(c, depth, civ3_window_set_cursor, self.addr, {no_cursor});
			call_at(c, depth, civ3_cursor_update);
		}
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(self.mouse_x()), u32(self.mouse_y()), tx, ty})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr, {rc::rd32(c.mem, tx), rc::rd32(c.mem, ty)});
			if (self.mode() && self.mode() != no_cursor) method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
	}
	virtual_at(c, depth, self.addr + MainScreen::main_gui_at, mouse_move_slot, {u32(sx), u32(sy)});
}

void main_screen_left_double_click(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy) {
	constexpr uint32_t depth = 8, inner = 0x10;
	const uint32_t tx = c.esp + 4, ty = c.esp + 8;
	if (rc::rd8(c.mem, globals::main_menu_shown)) {
		call_at(c, depth, civ3_main_menu_pick, {0xffffffff});
		return;
	}
	if (rc::rd8(c.mem, globals::keys_off)) return;
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx, ty})) return;
	method_at(c, depth, civ3_timer_reset, self.click_timer().addr);
	end_drag(c, self);
	clear_drag(self);
	const int32_t screen = self.screen_player();
	if (mode(self)) {
		method_at(c, inner, civ3_main_screen_mode_reset, self.addr);
	} else if (self.clicked_box_part() != no_box) {
		// A city's box: its espionage, but on its name.
		if (self.clicked_box_part() != box_name)
			method_at(c, inner, civ3_espionage_screen_open, globals::espionage_screen, {0xffffffff});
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
					open = static_cast<uint8_t>(method_at(c, inner, civ3_player_has_explored_tile, p,
					                                      {u32(int32_t{city.x()}), u32(int32_t{city.y()})})) ||
					       reveals_all(c, inner);
				}
			}
			if (open) method_at(c, inner, civ3_city_zoom_to, city.addr, {0});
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
				method_at(c, inner, civ3_main_screen_other_unit, self.addr, {self.clicked_unit(), 0});
		}
	}
	self.clicked_box_part() = no_box;
	self.clicked_city() = 0;
	self.double_clicked() = 1;
}

uint32_t player_has_explored_tile(rc::Cpu& c, Player self, uint32_t x, int32_t y) {
	const uint32_t tile = method_at(c, 4, civ3_map_tile, globals::map, {tile_index(c, int32_t(x & 0xffff), y)});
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
	const gaddr<int32_t> tx(c.esp - 0x10), ty(c.esp - 4);
	const auto none = [&] {
		rc::wr32(c.mem, city.addr, 0);
		return -1;
	};
	if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(sx), u32(sy), tx.addr, ty.addr})) return none();
	const Map map = the_map(c);
	const IdList cities = the_city_list(c);
	const int32_t x = Field<int32_t>(c.mem, tx.addr);
	int32_t found = -1;
	for (int32_t i = 0; i <= cities.last(); ++i) {
		uint32_t at = 0;
		if (cities.slots().get() && i >= 0) {
			const uint32_t item = cities.slots()[u32(i)].item();
			at = item ? item - IdList::item_base : 0;
		}
		rc::wr32(c.mem, city.addr, at);
		if (!at) continue;
		const auto city_x = [&] { return static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, rc::rd32(c.mem, city.addr) + 0x24))); };
		const auto city_y = [&] { return static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, rc::rd32(c.mem, city.addr) + 0x26))); };
		bool across = false;
		for (int32_t d = 3; d >= -3 && !across; --d) across = city_x() == direct_at<map::wrap_x>(c, depth, map, x + d);
		if (!across) continue;
		const int32_t y = Field<int32_t>(c.mem, ty.addr);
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
		const City hit(c, rc::rd32(c.mem, city.addr));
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
