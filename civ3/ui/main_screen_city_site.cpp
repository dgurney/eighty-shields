// The city site that a unit that can found a city shows on the main screen:
// the border its new city's tiles would have.

#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

#include <cstring>

CIV3_HAND_WRITTEN(main_screen_draw_city_site);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(map_city_site_blocked);
CIV3_HAND_WRITTEN(neighbor_offset);
CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(territory_claimant_at);
CIV3_HAND_WRITTEN(territory_hole_owner);
CIV3_HAND_WRITTEN(main_screen_tile_to_point);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_RECOMPILED(neighbor_index_of_offset);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The command that founds a city.
constexpr uint32_t build_city = 0x20000002;

// The site's tiles, by neighbour index: its own, the eight around it and
// the twelve past those.
constexpr int32_t site_tiles = 21, near_tiles = 9;

// A tile's index on the map, as the original inlines it.
uint32_t index_of(Map map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}

// A tile within the map.
bool on_map(Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

// -1, 0 or 1 by the sign of v, negated: -v / |v|, which the site asks only
// of offsets past the eight around it, none of which has a 0.
int32_t away(int32_t v) { return -(v / (v < 0 ? -v : v)); }

} // namespace

// The site's border (0x004dd800), once since the map was last drawn anew:
// for a selected unit that can found a city, at the tile a dragged go-to
// ends on where the screen's player has explored it, else at the unit's;
// drawn in its owner's colour with the screen's lines, half opaque. Its
// sides are worked out anew for another unit or tile, none where a city
// may not be founded there: of each of the site's tiles that would be the
// new city's (the eight around it held by none or by the unit's owner, the
// twelve past those by its owner, or a hole in its territory that would be
// its owner's), each diagonal neighbour that would not be, by the same
// tests from the site.
void main_screen_draw_city_site(rc::Cpu& c, MainScreen self) {
	if (self.city_site_drawn()) return;
	// The neighbour's offsets and the point of a tile on the screen, where
	// the original's frame has them, as their addresses are passed on; its
	// calls below 0x44 bytes of frame, 0x48 from the sides on.
	constexpr uint32_t depth = 0x44, sides_depth = 0x48;
	const uint32_t dx_at = c.esp - 0x20, dy_at = c.esp - 0x1c, px_at = c.esp - 0x34, py_at = c.esp - 0x38;
	const auto rd = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); };
	const Map map = the_map(c);
	const auto unit = [&] { return Unit(c, self.current_unit()); };
	int32_t x = -1, y = -1;
	if (static_cast<uint8_t>(direct_at<units::can_perform_command>(c, depth, unit(), build_city))) {
		const int32_t tx = self.drag()[2], ty = self.drag()[3];
		if (!on_map(map, tx, ty)) {
			y = unit().y();
			x = unit().x();
		} else {
			const int32_t viewer = self.screen_player();
			const Tile t = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index_of(map, tx, ty)));
			if (t.explored() & (1u << (civ3::player(c, u32(viewer)).id() & 31))) {
				y = self.drag()[3];
				x = self.drag()[2];
			}
		}
	}
	const uint32_t lines = globals::opengl_renderer;
	method_at(c, depth, civ3_opengl_init, lines, {self.addr + Form::surface_at});
	const uint32_t colour = method_at(c, depth, civ3_player_civ_color, civ3::player(c, u32(unit().owner())).addr);
	method_at(c, depth, civ3_opengl_set_color, lines, {colour});
	method_at(c, depth, civ3_opengl_set_line_width, lines, {2});
	method_at(c, depth, civ3_opengl_set_opacity, lines, {0x80});
	if (x >= 0 && x < map.width() && y >= 0 && y < map.height()) {
		if (self.site_unit() != unit().id() || self.site_x() != x || self.site_y() != y) {
			self.site_unit() = unit().id();
			self.site_x() = x;
			self.site_y() = y;
			std::memset(c.mem + self.site_sides().addr, 0, sizeof(MainScreenLayout::site_sides));
			if (!direct_at<map::city_site_blocked>(c, sides_depth, map, x, y, self.screen_player(), true)) {
				// Whether a tile the site reaches by neighbour index n, at the
				// offsets dx_at and dy_at hold, would be its owner's.
				const auto would_be = [&](int32_t n, int32_t tx, int32_t ty, int32_t claimant) {
					if (n < near_tiles) return claimant == unit().owner() || claimant == 0;
					if (n >= site_tiles) return false;
					const Tile t = direct_at<map::tile>(c, sides_depth, map, static_cast<int32_t>(index_of(map, tx, ty)));
					if ((t.call_virtual(c, Tile::get_territory) & 0xff) == u32(unit().owner())) return true;
					const int32_t owner = unit().owner();
					const auto hole = static_cast<int32_t>(
					    call_at(c, sides_depth + 4, civ3_neighbor_index_of_offset, {u32(away(rd(dx_at))), u32(away(rd(dy_at))), 9}));
					return direct_at<territory::hole_owner>(c, sides_depth, map, tx, ty, hole, owner) == owner;
				};
				for (int32_t k = 0; k < site_tiles; ++k) {
					direct_at<map::neighbor_offset>(c, sides_depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
					const int32_t nx = direct_at<map::wrap_x>(c, sides_depth, map, rd(dx_at) + x);
					const int32_t ny = direct_at<map::wrap_y>(c, sides_depth, map, rd(dy_at) + y);
					if (!on_map(map, nx, ny)) continue;
					if (!would_be(k, nx, ny, direct_at<territory::claimant_at>(c, sides_depth, map, nx, ny))) continue;
					for (int32_t j = 0; j < 4; ++j) {
						const int32_t mx = direct_at<map::wrap_x>(c, sides_depth, map, rd(globals::diagonal_dx + 4 * u32(j)) + nx);
						const int32_t my = direct_at<map::wrap_y>(c, sides_depth, map, rd(globals::diagonal_dy + 4 * u32(j)) + ny);
						if (!on_map(map, mx, my)) continue;
						const int32_t claimant = direct_at<territory::claimant_at>(c, sides_depth, map, mx, my);
						const int32_t n = direct_at<map::neighbor_index>(c, sides_depth, map, x, y, mx, my, 0x31);
						direct_at<map::neighbor_offset>(c, sides_depth, n, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
						if (!would_be(n, mx, my, claimant)) self.site_sides()[k][j] = 1;
					}
				}
			}
		}
		// Each side a line along the tile's edge toward its neighbour, from
		// the middle of the tile's point (the tiles wrapped once, as the
		// map's flags say). The original also keeps the lines' bounds, which
		// nothing reads, in min and max macros that ask the map's zoom anew
		// for each operand they take (its slot 0x28); the bounds are kept so
		// that the zoom is asked as often.
		const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
			if (!(map.wrap_flags() & flag)) return v;
			return v < 0 ? v + size : v >= size ? v - size : v;
		};
		const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, sides_depth, globals::map, Map::zoomed_slot)) != 0; };
		const auto half_width = [&] { return (zoomed() ? 0x40 : 0x80) >> 1; };
		const auto half_height = [&] { return (zoomed() ? 0x20 : 0x40) >> 1; };
		int32_t least_x = rd(globals::map_screen_rect + 8) - rd(globals::map_screen_rect);
		int32_t least_y = rd(globals::map_screen_rect + 12) - rd(globals::map_screen_rect + 4);
		int32_t most_x = 0, most_y = 0;
		// min(bound, min(at, end())) and max(bound, max(at, end())) as the
		// macros take them: an operand chosen is asked again.
		const auto least = [&](int32_t& bound, int32_t at, const auto& end) {
			const auto inner = [&] { return at < end() ? at : end(); };
			if (!(bound < inner())) bound = inner();
		};
		const auto most = [&](int32_t& bound, int32_t at, const auto& end) {
			const auto inner = [&] { return at > end() ? at : end(); };
			if (!(bound > inner())) bound = inner();
		};
		for (int32_t k = 0; k < site_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, sides_depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
			const int32_t sx = wrap(rd(dx_at) + x, map.width(), Map::wraps_x);
			const int32_t sy = wrap(rd(dy_at) + y, map.height(), Map::wraps_y);
			if (!on_map(map, sx, sy)) continue;
			for (int32_t j = 0; j < 4; ++j) {
				const int32_t ox = rd(globals::diagonal_dx + 4 * u32(j)), oy = rd(globals::diagonal_dy + 4 * u32(j));
				if (!on_map(map, wrap(ox + sx, map.width(), Map::wraps_x), wrap(oy + sy, map.height(), Map::wraps_y))) continue;
				if (!self.site_sides()[k][j]) continue;
				direct_at<main_screen_tile_to_point>(c, sides_depth, the_main_screen(c), sx, sy, gaddr<int32_t>(px_at),
				                                     gaddr<int32_t>(py_at));
				rc::wr32(c.mem, px_at, u32(rd(px_at) + half_width()));
				rc::wr32(c.mem, py_at, u32(rd(py_at) + half_height()));
				const int32_t px = rd(px_at), py = rd(py_at);
				const auto end_x = [&] { return half_width() * ox + px; };
				const auto end_y = [&] { return half_height() * oy + py; };
				least(least_x, px, end_x);
				most(most_x, px, end_x);
				least(least_y, py, end_y);
				most(most_y, py, end_y);
				const int32_t across = half_width(), down = half_height();
				method_at(c, sides_depth, civ3_opengl_draw_line, lines, {u32(ox * across + px), u32(py), u32(px), u32(down * oy + py)});
			}
		}
	}
	self.city_site_drawn() = 1;
	Animator(c, self.addr + MainScreen::animator_at).present_all() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_draw_city_site, civ3::ui::main_screen_draw_city_site);
