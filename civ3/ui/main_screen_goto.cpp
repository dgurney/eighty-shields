// The go-to the mouse drags (civ3/include/civ3/ui/main_screen.h): its path
// drawn on the map from the unit to the drag's tile, the tile's marker and
// the turns the go-to takes.

#include "civ3/game/map.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(main_screen_tile_to_point);
CIV3_HAND_WRITTEN(trade_net_set_unit_path);
CIV3_HAND_WRITTEN(trade_net_back_direction);
CIV3_HAND_WRITTEN(neighbor_offset);
CIV3_HAND_WRITTEN(surface_draw_line);
CIV3_HAND_WRITTEN(surface_draw_text_area_with_font);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(unit_max_move_points);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(animation_player_palette);
CIV3_RECOMPILED(animation_advance);
CIV3_HAND_WRITTEN(flc_player_sprite);
CIV3_HAND_WRITTEN(sprite_draw_blended);
CIV3_HAND_WRITTEN(sprite_draw_blended_scaled);
CIV3_RECOMPILED(_itoa);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t rd(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

bool zoomed(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; }
// Half a tile's width and height on the screen, each asking the map whether
// it is zoomed out.
int32_t half_width(rc::Cpu& c, uint32_t depth) { return (zoomed(c, depth) ? 0x40 : 0x80) / 2; }
int32_t half_height(rc::Cpu& c, uint32_t depth) { return (zoomed(c, depth) ? 0x20 : 0x40) / 2; }

// The path's colour: red, in jgl's pixel format (RGB 565 or 555).
uint32_t path_color(rc::Cpu& c, uint32_t depth) {
	return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1 ? 0x8000f800u : 0x80007c00u;
}

// The search's flags of a dragged go-to's path, and the command whose unit
// asks for the map drawn anew.
constexpr uint32_t path_flags = 0x2001, can_redraw = 0x20000002;
constexpr int32_t like_go_to = 0x12;

// A line on the turn window's surface between the middles of two points'
// tiles, (x1, y1)'s and (x2, y2)'s, the points at the slots given, which
// are made the middles.
void draw_step(rc::Cpu& c, uint32_t depth, MainScreen self, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) {
	rc::wr32(c.mem, x1, u32(rd(c, x1) + half_width(c, depth)));
	rc::wr32(c.mem, y1, u32(rd(c, y1) + half_height(c, depth)));
	rc::wr32(c.mem, x2, u32(rd(c, x2) + half_width(c, depth)));
	rc::wr32(c.mem, y2, u32(rd(c, y2) + half_height(c, depth)));
	const uint32_t color = path_color(c, depth);
	method_at(c, depth, civ3_surface_draw_line, self.turn_window().addr + Form::surface_at,
	          {rc::rd32(c.mem, x1), rc::rd32(c.mem, y1), rc::rd32(c.mem, x2), rc::rd32(c.mem, y2), color});
}

} // namespace

int32_t main_screen_draw_goto_path(rc::Cpu& c, MainScreen self, int32_t to_x, int32_t to_y) {
	// The frame of the original, whose slots the callees write: the path's
	// cost; the step's offsets; the tiles walked back, and the points, in
	// the locals and the arguments' slots where the original keeps them.
	constexpr uint32_t depth = 0x38;
	const uint32_t cost = c.esp - 0x10, dx = c.esp - 0xc, dy = c.esp - 8;
	const uint32_t prev_x = c.esp - 4, prev_y = c.esp - 0x24, next_x = c.esp + 4, next_y = c.esp - 0x14;
	const uint32_t px1 = c.esp - 0x20, py1 = c.esp - 0x28, px2 = c.esp + 8, py2 = c.esp - 0x1c;
	rc::wr32(c.mem, cost, 0xffffffff);
	if (to_x == self.drag()[0] && to_y == self.drag()[1]) return -1;
	if (!self.current_unit()) return -1;
	const uint32_t first = method_at(c, depth, civ3_trade_net_set_unit_path, globals::trade_net,
	                                 {u32(self.drag()[0]), u32(self.drag()[1]), u32(to_x), u32(to_y), self.current_unit(),
	                                  u32(self.screen_player()), path_flags, cost});
	if (static_cast<int32_t>(first) <= 0) return rd(c, cost);
	// Back from the drag's tile, a step's line where either tile is on the
	// screen, until the unit's tile. At a tile without a step back, which a
	// search that found the path never leaves (path_search.cpp's walk back),
	// a line from the unit's tile to it ends the path.
	const Map map = the_map(c);
	int32_t x = to_x, y = to_y;
	for (;;) {
		const int32_t step = static_cast<int32_t>(method_at(c, depth, civ3_trade_net_back_direction, globals::trade_net, {u32(x), u32(y), 1}));
		if (step <= 0) {
			// Only the second point's x is kept in its slot.
			method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {u32(self.drag()[0]), u32(self.drag()[1]), px2, prev_x});
			method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {u32(x), u32(y), next_x, next_y});
			const int32_t x1 = rd(c, px2) + half_width(c, depth), y1 = rd(c, prev_x) + half_height(c, depth);
			rc::wr32(c.mem, next_x, u32(rd(c, next_x) + half_width(c, depth)));
			const int32_t y2 = rd(c, next_y) + half_height(c, depth);
			const uint32_t color = path_color(c, depth);
			method_at(c, depth, civ3_surface_draw_line, self.turn_window().addr + Form::surface_at,
			          {u32(x1), u32(y1), rc::rd32(c.mem, next_x), u32(y2), color});
			return rd(c, cost);
		}
		rc::wr32(c.mem, prev_x, u32(x));
		rc::wr32(c.mem, prev_y, u32(y));
		call_at(c, depth, civ3_neighbor_offset, {u32(step), dx, dy});
		int32_t nx = x + rd(c, dx), ny = y + rd(c, dy);
		if (map.wrap_flags() & Map::wraps_x) {
			if (nx < 0) nx += map.width();
			else if (nx >= map.width()) nx -= map.width();
		}
		rc::wr32(c.mem, next_x, u32(nx));
		const uint32_t walked = c.esp - 0x18;
		rc::wr32(c.mem, walked, u32(nx));
		if (map.wrap_flags() & Map::wraps_y) {
			if (ny < 0) ny += map.height();
			else if (ny >= map.height()) ny -= map.height();
		}
		rc::wr32(c.mem, next_y, u32(ny));
		if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, self.addr, {u32(x), rc::rd32(c.mem, prev_y), 0, 0})) ||
		    static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, self.addr, {u32(nx), u32(ny), 0, 0}))) {
			method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {rc::rd32(c.mem, prev_x), rc::rd32(c.mem, prev_y), px1, py1});
			method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {u32(nx), u32(ny), px2, py2});
			draw_step(c, depth, self, px1, py1, px2, py2);
		}
		x = rd(c, walked);
		y = ny;
		if (rd(c, next_x) == self.drag()[0] && ny == self.drag()[1]) return rd(c, cost);
	}
}

void main_screen_draw_goto_marker(rc::Cpu& c, MainScreen, int32_t x, int32_t y) {
	// The animated marker of the screen's player's colours, centred on
	// (x, y), shaded onto the screen from the turn window's surface; half
	// as large zoomed out.
	constexpr uint32_t depth = 8;
	const uint32_t animation = the_animator(c).marker().addr, flc = animation + Animation::flc_at;
	const uint32_t palette = method_at(c, depth, civ3_animation_player_palette, animation, {rc::rd32(c.mem, globals::screen_player)});
	method_at(c, depth, civ3_animation_advance, animation, {5, 1});
	const MainScreen self = the_main_screen(c);
	const uint32_t screen = self.addr + Form::surface_at, turn = self.turn_window().addr + Form::surface_at;
	const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
	const auto sprite = [&] { return Sprite(c, method_at(c, depth, civ3_flc_player_sprite, flc)); };
	const int32_t height = sprite().height(), width = sprite().width();
	if (!rc::rd8(c.mem, globals::map_zoomed)) {
		method_at(c, depth, civ3_sprite_draw_blended, sprite().addr, {screen, turn, u32(x - (width >> 1)), u32(y - (height >> 1)), shades, palette});
	} else {
		method_at(c, depth, civ3_sprite_draw_blended_scaled, sprite().addr,
		          {screen, turn, u32(x - (width >> 2)), u32(y - (height >> 2)), 1, 1, 2, shades, palette});
	}
}

void main_screen_goto_path(rc::Cpu& c, MainScreen self) {
	// The drag's path, the marker on its tile and the go-to's turns there;
	// the point and the number's text where the original has them.
	constexpr uint32_t depth = 0x68;
	const uint32_t px = c.esp - 0x54, py = c.esp - 0x58, digits = c.esp - 0x50;
	const int32_t to_x = self.drag()[2], to_y = self.drag()[3];
	int32_t cost = direct_at<main_screen_draw_goto_path>(c, depth, self, to_x, to_y);
	method_at(c, depth, civ3_main_screen_tile_to_point, self.addr, {u32(to_x), u32(to_y), px, py});
	const int32_t hw = half_width(c, depth), hh = half_height(c, depth);
	method_at(c, depth, civ3_main_screen_draw_goto_marker, globals::main_screen, {u32(rd(c, px) + hw), u32(rd(c, py) + hh)});
	if (cost < 0) return;
	// The map drawn anew where the drag reached another tile.
	if ((rd(c, globals::goto_redrawn_x) != self.drag()[2] || rd(c, globals::goto_redrawn_y) != self.drag()[3]) &&
	    static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_perform_command, self.current_unit(), {can_redraw}))) {
		Field<int32_t>(c.mem, globals::goto_redrawn_x) = self.drag()[2];
		Field<int32_t>(c.mem, globals::goto_redrawn_y) = self.drag()[3];
		Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
	}
	rc::wr8(c.mem, globals::temp_str, 0);
	// The turns: the cost less the moves left this turn, in whole turns of
	// the unit's moves, and one.
	const Unit u(c, self.current_unit());
	int32_t turns = 0;
	if (cost > 0) {
		const int32_t used = u.moves_used();
		const int32_t left = static_cast<int32_t>(method_at(c, depth, civ3_unit_max_move_points, u.addr)) - used;
		const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
		cost = static_cast<int32_t>(method_at(c, depth, civ3_unit_max_move_points, u.addr)) + (cost - now) - 1;
		const auto moves = static_cast<int32_t>(method_at(c, depth, civ3_unit_max_move_points, u.addr));
		// An army without units under a road rate of 1 has none
		// (units::max_move_points), which the original divides by.
		if (moves == 0 || (cost == INT32_MIN && moves == -1)) civ3::divide_error(c, "main_screen_goto_path");
		turns = cost / moves + 1;
	}
	call_at(c, depth, civ3__itoa, {u32(turns), digits, 10});
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	for (uint32_t from = digits;; ++from, ++end) {
		const uint8_t b = rc::rd8(c.mem, from);
		rc::wr8(c.mem, end, b);
		if (!b) break;
	}
	// A "+" after them for the like units' go-to.
	if (self.mode() == like_go_to) {
		uint32_t at = globals::temp_str;
		while (rc::rd8(c.mem, at)) ++at;
		rc::wr8(c.mem, at, rc::rd8(c.mem, globals::str_plus));
		rc::wr8(c.mem, at + 1, rc::rd8(c.mem, globals::str_plus + 1));
	}
	const int32_t width = zoomed(c, depth) ? 0x40 : 0x80, height = zoomed(c, depth) ? 0x20 : 0x40;
	const uint32_t font = call_at(c, depth, civ3_font_get, {0x10, 1, 0});
	uint32_t n = 0;
	while (rc::rd8(c.mem, globals::temp_str + n)) ++n;
	method_at(c, depth, civ3_surface_draw_text_area_with_font, self.turn_window().addr + Form::surface_at,
	          {font, globals::temp_str, rc::rd32(c.mem, px), rc::rd32(c.mem, py), u32(width), u32(height), n});
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_draw_goto_path, civ3::ui::main_screen_draw_goto_path);
CIV3_ADAPTER(main_screen_draw_goto_marker, civ3::ui::main_screen_draw_goto_marker);
CIV3_ADAPTER(main_screen_goto_path, civ3::ui::main_screen_goto_path);
