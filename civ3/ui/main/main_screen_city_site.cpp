#include "civ3/globals.h"
#include "civ3/engine/state.h"
#include "civ3/source_literals.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

constexpr uint32_t build_city = 0x20000002;

// Center tile + 8 inner ring + 12 outer ring.
constexpr int32_t site_tiles = 21, near_tiles = 9;

// Negated sign of non-zero offset (-v / |v|).
int32_t away(int32_t v) { return -(v / (v < 0 ? -v : v)); }

} // namespace

} // namespace civ3::ui

// 0x004dd800
void civ3::MainScreen::draw_city_site() {
	MainScreen* self = this;
	if (self->city_site_drawn) return;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	int32_t point_y_storage{};
	int32_t point_x_storage{};
	int32_t& point_x = point_x_storage, &point_y = point_y_storage;
	Map* map = &the_map();
	const auto unit = [&] { return static_cast<Unit*>(self->current_unit_holder.current_unit); };
	int32_t x = -1, y = -1;
	if (static_cast<uint8_t>(unit()->can_perform_command(civ3::game_state, ui::build_city))) {
		const int32_t tx = self->drag[2], ty = self->drag[3];
		if (!map->in_bounds(tx, ty)) {
			y = unit()->y;
			x = unit()->x;
		} else {
			const int32_t viewer = self->screen_player;
			Tile* t = map->tile_at(civ3::game_state, tx, ty);
			if (t->explored & (1u << (civ3::player(civ3::game_state, viewer)->id & 31))) {
				y = self->drag[3];
				x = self->drag[2];
			}
		}
	}
	LineRenderer* lines = &the_line_renderer();
	lines->init(self->surface());
	const uint32_t colour = civ3::player(civ3::game_state, unit()->owner)->civ_color(civ3::game_state);
	lines->set_color(colour);
	lines->set_line_width(2);
	lines->set_opacity(0x80);
	if (x >= 0 && x < map->width && y >= 0 && y < map->height) {
		if (self->site_unit != unit()->id || self->site_x != x || self->site_y != y) {
			self->site_unit = unit()->id;
			self->site_x = x;
			self->site_y = y;
			for (int32_t row = 0; row < ui::site_tiles; ++row)
				for (int32_t side = 0; side < 4; ++side) self->site_sides[row][side] = 0;
			if (!map->city_site_blocked(civ3::game_state, x, y, self->screen_player, true)) {
				// True if tile at neighbor index n would belong to the founded city.
				const auto would_be = [&](int32_t n, int32_t tx, int32_t ty, int32_t claimant) {
					if (n < ui::near_tiles) return claimant == unit()->owner || claimant == 0;
					if (n >= ui::site_tiles) return false;
					Tile* t = map->tile_at(civ3::game_state, tx, ty);
					if ((static_cast<uint32_t>(t->get_territory()) & 0xff) == static_cast<uint32_t>(unit()->owner)) return true;
					const int32_t owner = unit()->owner;
					const auto hole = static_cast<int32_t>(
					    static_cast<uint32_t>(civ3::map::neighbor_index_of_offset(ui::away(dx), ui::away(dy), 9)));
					return map->hole_owner(civ3::game_state, tx, ty, hole, owner) == owner;
				};
				for (int32_t k = 0; k < ui::site_tiles; ++k) {
					map::neighbor_offset(k, &dx, &dy);
					const int32_t nx = map->wrap_x(dx + x);
					const int32_t ny = map->wrap_y(dy + y);
					if (!map->in_bounds(nx, ny)) continue;
					if (!would_be(k, nx, ny, map->claimant_at(civ3::game_state, nx, ny))) continue;
					for (int32_t j = 0; j < 4; ++j) {
						const int32_t mx = map->wrap_x(::civ3::source_literals::diagonal_dx.get()[j] + nx);
						const int32_t my = map->wrap_y(::civ3::source_literals::diagonal_dy.get()[j] + ny);
						if (!map->in_bounds(mx, my)) continue;
						const int32_t claimant = map->claimant_at(civ3::game_state, mx, my);
						const int32_t n = map->neighbor_index(x, y, mx, my, 0x31);
						map::neighbor_offset(n, &dx, &dy);
						if (!would_be(n, mx, my, claimant)) self->site_sides[k][j] = 1;
					}
				}
			}
		}
		// Draw border edges along tile boundaries (original's unused bounds tracking omitted).
		const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
			if (!(map->wrap_flags & flag)) return v;
			return v < 0 ? v + size : v >= size ? v - size : v;
		};
for (int32_t k = 0; k < ui::site_tiles; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t sx = wrap(dx + x, map->width, Map::wraps_x);
			const int32_t sy = wrap(dy + y, map->height, Map::wraps_y);
			if (!map->in_bounds(sx, sy)) continue;
			for (int32_t j = 0; j < 4; ++j) {
				const int32_t ox = ::civ3::source_literals::diagonal_dx.get()[j], oy = ::civ3::source_literals::diagonal_dy.get()[j];
				if (!map->in_bounds(wrap(ox + sx, map->width, Map::wraps_x), wrap(oy + sy, map->height, Map::wraps_y))) continue;
				if (!self->site_sides[k][j]) continue;
				the_main_screen().tile_to_point(sx, sy, &point_x, &point_y);
				const bool zoom = map->zoomed(civ3::game_state);
				const int32_t across = (zoom ? 0x40 : 0x80) >> 1, down = (zoom ? 0x20 : 0x40) >> 1;
				const int32_t px = point_x + across, py = point_y + down;
				lines->draw_line(ox * across + px, py, px, down * oy + py);
			}
		}
	}
	self->city_site_drawn = 1;
	self->animator.present_all = 1;
}

