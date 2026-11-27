// The city site that a unit that can found a city shows on the main screen:
// the border its new city's tiles would have.

#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/engine/native/lines.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

#include <cstring>


namespace civ3::ui {

namespace {

CIV3_GLOBAL(site_line_renderer, opengl_renderer, LineRenderer);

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

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> point_y_storage{};
	civ3::storage_t<int32_t> point_x_storage{};
	const Local<int32_t> point_x = civ3::local_view<int32_t>(point_x_storage), point_y = civ3::local_view<int32_t>(point_y_storage);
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
	const LineRenderer lines = site_line_renderer(c);
	civ3::direct_at<civ3::engine::opengl_init>(c, depth, lines,
		self.surface());
	const uint32_t colour = civ3::direct_at<civ3::players::civ_color>(c, depth,
		civ3::player(c, u32(unit().owner())));
	civ3::direct_at<civ3::engine::opengl_set_color>(c, depth, lines, colour);
	civ3::direct_at<civ3::engine::opengl_set_line_width>(c, depth, lines, 2);
	civ3::direct_at<civ3::engine::opengl_set_opacity>(c, depth, lines, 0x80);
	if (x >= 0 && x < map.width() && y >= 0 && y < map.height()) {
		if (self.site_unit() != unit().id() || self.site_x() != x || self.site_y() != y) {
			self.site_unit() = unit().id();
			self.site_x() = x;
			self.site_y() = y;
			for (int32_t row = 0; row < site_tiles; ++row)
				for (int32_t side = 0; side < 4; ++side) self.site_sides()[row][side] = 0;
			if (!direct_at<map::city_site_blocked>(c, sides_depth, map, x, y, self.screen_player(), true)) {
				// Whether a tile the site reaches by neighbour index n, at the
				// offsets dx and dy hold, would be its owner's.
				const auto would_be = [&](int32_t n, int32_t tx, int32_t ty, int32_t claimant) {
					if (n < near_tiles) return claimant == unit().owner() || claimant == 0;
					if (n >= site_tiles) return false;
					const Tile t = direct_at<map::tile>(c, sides_depth, map, static_cast<int32_t>(index_of(map, tx, ty)));
					if ((static_cast<uint32_t>(t.get_territory_at(c, sides_depth)) & 0xff) == u32(unit().owner())) return true;
					const int32_t owner = unit().owner();
					const auto hole = static_cast<int32_t>(
					    static_cast<uint32_t>(civ3::direct_at<civ3::map::neighbor_index_of_offset>(c, sides_depth + 4, away(dx.get()),
					     away(dy.get()), 9)));
					return direct_at<territory::hole_owner>(c, sides_depth, map, tx, ty, hole, owner) == owner;
				};
				for (int32_t k = 0; k < site_tiles; ++k) {
					direct_at<map::neighbor_offset>(c, sides_depth, k, dx.ptr(), dy.ptr());
					const int32_t nx = direct_at<map::wrap_x>(c, sides_depth, map, dx.get() + x);
					const int32_t ny = direct_at<map::wrap_y>(c, sides_depth, map, dy.get() + y);
					if (!on_map(map, nx, ny)) continue;
					if (!would_be(k, nx, ny, direct_at<territory::claimant_at>(c, sides_depth, map, nx, ny))) continue;
					for (int32_t j = 0; j < 4; ++j) {
						const int32_t mx = direct_at<map::wrap_x>(c, sides_depth, map, ::civ3::source_literals::diagonal_dx.get()[j] + nx);
						const int32_t my = direct_at<map::wrap_y>(c, sides_depth, map, ::civ3::source_literals::diagonal_dy.get()[j] + ny);
						if (!on_map(map, mx, my)) continue;
						const int32_t claimant = direct_at<territory::claimant_at>(c, sides_depth, map, mx, my);
						const int32_t n = direct_at<map::neighbor_index>(c, sides_depth, map, x, y, mx, my, 0x31);
						direct_at<map::neighbor_offset>(c, sides_depth, n, dx.ptr(), dy.ptr());
						if (!would_be(n, mx, my, claimant)) self.site_sides()[k][j] = 1;
					}
				}
			}
		}
		// Each side a line along the tile's edge toward its neighbour, from
		// the middle of the tile's point (the tiles wrapped once, as the
		// map's flags say), by the tile's size at the map's zoom (its slot
		// 0x28). The original also keeps the lines' bounds, which nothing
		// reads, in min and max macros that ask the zoom anew for each
		// operand; the getter only reads the zoom, so the rewrite asks it
		// once a line.
		const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
			if (!(map.wrap_flags() & flag)) return v;
			return v < 0 ? v + size : v >= size ? v - size : v;
		};
		const auto zoomed = [&] { return static_cast<uint8_t>(map.zoomed_at(c, sides_depth)) != 0; };
		for (int32_t k = 0; k < site_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, sides_depth, k, dx.ptr(), dy.ptr());
			const int32_t sx = wrap(dx.get() + x, map.width(), Map::wraps_x);
			const int32_t sy = wrap(dy.get() + y, map.height(), Map::wraps_y);
			if (!on_map(map, sx, sy)) continue;
			for (int32_t j = 0; j < 4; ++j) {
				const int32_t ox = ::civ3::source_literals::diagonal_dx.get()[j], oy = ::civ3::source_literals::diagonal_dy.get()[j];
				if (!on_map(map, wrap(ox + sx, map.width(), Map::wraps_x), wrap(oy + sy, map.height(), Map::wraps_y))) continue;
				if (!self.site_sides()[k][j]) continue;
				direct_at<main_screen_tile_to_point>(c, sides_depth, the_main_screen(c), sx, sy, point_x.ptr(),
				                                     point_y.ptr());
				const bool zoom = zoomed();
				const int32_t across = (zoom ? 0x40 : 0x80) >> 1, down = (zoom ? 0x20 : 0x40) >> 1;
				const int32_t px = point_x.get() + across, py = point_y.get() + down;
				civ3::direct_at<civ3::engine::opengl_draw_line>(c, sides_depth, lines,
					ox * across + px, py, px, down * oy + py);
			}
		}
	}
	self.city_site_drawn() = 1;
	civ3::cast<Animator>(c, self.animator()).present_all() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_draw_city_site, civ3::ui::main_screen_draw_city_site);
