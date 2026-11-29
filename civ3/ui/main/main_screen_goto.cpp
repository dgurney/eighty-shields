// The go-to the mouse drags (civ3/include/civ3/ui/main_screen.h): its path
// drawn on the map from the unit to the drag's tile, the tile's marker and
// the turns the go-to takes.

#include "civ3/guest/bytes.h"
#include "civ3/engine/state.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/text.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_plus, "+");

} // namespace source_literals
} // namespace

#include "civ3/crt/strings.h"
#include "civ3/game/map.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(last_goto_x, goto_redrawn_x, int32_t, -1);
CIV3_GLOBAL_INIT(last_goto_y, goto_redrawn_y, int32_t, -1);

// Half a tile's width and height on the screen, each asking the map whether
// it is zoomed out.
int32_t half_width() { return (civ3::the_map().zoomed() ? 0x40 : 0x80) / 2; }
int32_t half_height() { return (civ3::the_map().zoomed() ? 0x20 : 0x40) / 2; }

// The path's colour: red, RGB555's. The original asks jgl's IsRGB565 (slot
// 0xb4) for it, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t path_color = 0x80007c00u;

// The search's flags of a dragged go-to's path, and the command whose unit
// asks for the map drawn anew.
constexpr uint32_t path_flags = 0x2001, can_redraw = 0x20000002;
constexpr int32_t like_go_to = 0x12;

// A line on the turn window's surface between the middles of two points'
// tiles, (x1, y1)'s and (x2, y2)'s, the points at the slots given, which
// are made the middles.
void draw_step(MainScreen self, Local<int32_t> x1, Local<int32_t> y1, Local<int32_t> x2, Local<int32_t> y2) {
	x1 = x1.get() + half_width();
	y1 = y1.get() + half_height();
	x2 = x2.get() + half_width();
	y2 = y2.get() + half_height();
	const uint32_t color = path_color;
	civ3::engine::surface_draw_line(self.turn_window().surface(), static_cast<uint32_t>(x1.get()), static_cast<uint32_t>(y1.get()), static_cast<uint32_t>(x2.get()), static_cast<uint32_t>(y2.get()), color);
}

} // namespace

int32_t main_screen_draw_goto_path(MainScreen self, int32_t to_x, int32_t to_y) {
	civ3::storage_t<int32_t> cost_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> prev_x_storage{};
	civ3::storage_t<int32_t> prev_y_storage{};
	civ3::storage_t<int32_t> next_x_storage = static_cast<int32_t>(to_x);
	civ3::storage_t<int32_t> next_y_storage{};
	civ3::storage_t<int32_t> px1_storage{};
	civ3::storage_t<int32_t> py1_storage{};
	civ3::storage_t<int32_t> px2_storage = static_cast<int32_t>(to_y);
	civ3::storage_t<int32_t> py2_storage{};
	civ3::storage_t<int32_t> walked_storage{};
	// The frame of the original, whose slots the callees write: the path's
	// cost; the step's offsets; the tiles walked back, and the points, in
	// the locals and the arguments' slots where the original keeps them.

	Local<int32_t> cost = civ3::local_view<int32_t>(cost_storage);
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	Local<int32_t> prev_x = civ3::local_view<int32_t>(prev_x_storage), prev_y = civ3::local_view<int32_t>(prev_y_storage);
	Local<int32_t> next_x = civ3::local_view<int32_t>(next_x_storage), next_y = civ3::local_view<int32_t>(next_y_storage);
	Local<int32_t> px1 = civ3::local_view<int32_t>(px1_storage), py1 = civ3::local_view<int32_t>(py1_storage);
	Local<int32_t> px2 = civ3::local_view<int32_t>(px2_storage), py2 = civ3::local_view<int32_t>(py2_storage);
	Local<int32_t> walked = civ3::local_view<int32_t>(walked_storage);
	cost = -1;
	if (to_x == self.drag()[0] && to_y == self.drag()[1]) return -1;
	if (!self.current_unit()) return -1;
	const uint32_t first = static_cast<uint32_t>(civ3::trade_net::set_unit_path(the_trade_net(), self.drag()[0], self.drag()[1], to_x, to_y, civ3::Unit(self.current_unit()), self.screen_player(), path_flags, cost.ptr()));
	if (static_cast<int32_t>(first) <= 0) return cost.get();
	// Back from the drag's tile, a step's line where either tile is on the
	// screen, until the unit's tile. At a tile without a step back, which a
	// search that found the path never leaves (path_search.cpp's walk back),
	// a line from the unit's tile to it ends the path.
	const Map map = the_map();
	int32_t x = to_x, y = to_y;
	for (;;) {
		const int32_t step = civ3::trade_net::back_direction(the_trade_net(), x, y, 1);
		if (step <= 0) {
			// Only the second point's x is kept in its slot.
			civ3::ui::main_screen_tile_to_point(self, self.drag()[0], self.drag()[1], px2.ptr(), prev_x.ptr());
			civ3::ui::main_screen_tile_to_point(self, x, y, next_x.ptr(), next_y.ptr());
			const int32_t x1 = px2.get() + half_width(), y1 = prev_x.get() + half_height();
			next_x = next_x.get() + half_width();
			const int32_t y2 = next_y.get() + half_height();
			const uint32_t color = path_color;
			civ3::engine::surface_draw_line(self.turn_window().surface(), static_cast<uint32_t>(x1), static_cast<uint32_t>(y1), static_cast<uint32_t>(next_x.get()), static_cast<uint32_t>(y2), color);
			return cost.get();
		}
		prev_x = x;
		prev_y = y;
		civ3::map::neighbor_offset(step, dx.ptr(), dy.ptr());
		int32_t nx = x + dx.get(), ny = y + dy.get();
		if (map.wrap_flags() & Map::wraps_x) {
			if (nx < 0) nx += map.width();
			else if (nx >= map.width()) nx -= map.width();
		}
		next_x = nx;
		walked = nx;
		if (map.wrap_flags() & Map::wraps_y) {
			if (ny < 0) ny += map.height();
			else if (ny >= map.height()) ny -= map.height();
		}
		next_y = ny;
		if (civ3::ui::main_screen_tile_on_screen(self, x, prev_y.get(), 0, 0) ||
		    civ3::ui::main_screen_tile_on_screen(self, nx, ny, 0, 0)) {
			civ3::ui::main_screen_tile_to_point(self, prev_x.get(), prev_y.get(), px1.ptr(), py1.ptr());
			civ3::ui::main_screen_tile_to_point(self, nx, ny, px2.ptr(), py2.ptr());
			draw_step(self, px1, py1, px2, py2);
		}
		x = walked.get();
		y = ny;
		if (next_x.get() == self.drag()[0] && ny == self.drag()[1]) return cost.get();
	}
}

void main_screen_draw_goto_marker(MainScreen, int32_t x, int32_t y) {
	// The animated marker of the screen's player's colours, centred on
	// (x, y), shaded onto the screen from the turn window's surface; half
	// as large zoomed out.
	const Animation animation = the_animator().marker();
	const MainScreen self = the_main_screen();
	const Palette palette = engine::animation_player_palette(animation, self.screen_player().get());
	engine::animation_decode_frame(animation, 5, 1);
	const Surface screen = self.surface(), turn = self.turn_window().surface();
	const gaddr<uint8_t> shades = civ3::the_scenario().explosion_palette().get();
	const auto sprite = [&] { return (civ3::engine::flc_player_sprite(animation.player())); };
	const int32_t height = sprite().height(), width = sprite().width();
	if (!civ3::the_scenario().map_zoomed().get()) {
		civ3::engine::sprite_draw_blended(sprite(), screen, turn, static_cast<uint32_t>(x - (width >> 1)), static_cast<uint32_t>(y - (height >> 1)), shades, palette);
	} else {
		civ3::engine::sprite_draw_blended_scaled(sprite(), screen, turn, static_cast<uint32_t>(x - (width >> 2)), static_cast<uint32_t>(y - (height >> 2)), 1, 1, 2, shades, palette);
	}
}

void main_screen_goto_path(MainScreen self) {
	civ3::storage_t<int32_t> px_storage{};
	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<char[4]> digits_storage{};
	// The drag's path, the marker on its tile and the go-to's turns there;
	// the point and the number's text where the original has them.

	const Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	const gaddr<char> digits = civ3::local_view<char[4]>(digits_storage).ptr();
	const int32_t to_x = self.drag()[2], to_y = self.drag()[3];
	int32_t cost = main_screen_draw_goto_path(self, to_x, to_y);
	civ3::ui::main_screen_tile_to_point(self, to_x, to_y, px.ptr(), py.ptr());
	const int32_t hw = half_width(), hh = half_height();
	civ3::ui::main_screen_draw_goto_marker(civ3::the_main_screen(), px.get() + hw, py.get() + hh);
	if (cost < 0) return;
	// The map drawn anew where the drag reached another tile.
	if ((last_goto_x().get() != self.drag()[2] || last_goto_y().get() != self.drag()[3]) &&
	    static_cast<uint8_t>(civ3::units::can_perform_command(civ3::Unit(self.current_unit()), can_redraw))) {
		last_goto_x() = self.drag()[2];
		last_goto_y() = self.drag()[3];
		civ3::cast<Animator>(self.animator()).map_redraw() = 1;
	}
	civ3::temp_str().bytes()[0] = 0;
	// The turns: the cost less the moves left this turn, in whole turns of
	// the unit's moves, and one.
	const Unit u(self.current_unit());
	int32_t turns = 0;
	if (cost > 0) {
		const int32_t used = u.moves_used();
		const int32_t left = civ3::units::max_move_points(u) - used;
		const int32_t now = left < 0 ? 0 : left > 9999 ? 9999 : left;
		cost = civ3::units::max_move_points(u) + (cost - now) - 1;
		const auto moves = civ3::units::max_move_points(u);
		// An army without units under a road rate of 1 has none
		// (units::max_move_points), which the original divides by.
		if (moves == 0 || (cost == INT32_MIN && moves == -1)) civ3::divide_error("main_screen_goto_path");
		turns = cost / moves + 1;
	}
	crt::write_decimal(digits.as<char>(), turns);
	const Bytes turns_text = civ3::bytes_of(temp_str());
	turns_text.strcat(Bytes(digits));
	if (self.mode() == like_go_to) turns_text.strcat(::source_literals::str_plus.get());
	const int32_t width = civ3::the_map().zoomed() ? 0x40 : 0x80, height = civ3::the_map().zoomed() ? 0x20 : 0x40;
	const DrawingFont font = font_get(0x10, 1);
	engine::surface_draw_text_area_with_font(self.turn_window().surface(), font, turns_text.ptr<const char>(), static_cast<uint32_t>(px.get()), static_cast<uint32_t>(py.get()), static_cast<uint32_t>(width), static_cast<uint32_t>(height), static_cast<int32_t>(turns_text.str().size()));
}

} // namespace civ3::ui

