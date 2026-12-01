// Tile line-of-sight masks and per-player visibility/exploration.

#include "civ3/game/audio.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_sight.h"
#include "civ3/game/sight.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"

namespace {

using civ3::Map;
using civ3::Player;
using civ3::Tile;

constexpr int32_t mountains = 6;
constexpr int32_t closing_counts[] = {35, 55, 75};
constexpr int32_t within_1 = 9, within_2 = 25, within_3 = 49, searched = 81;
constexpr int32_t first_ring_end = 9, around = 25;

CIV3_LITERAL(ring2_between, int32_t[32], {8, 1, 0, 1, 1, 2, 2, 3, 0, 3, 3, 4, 4, 5, 0, 5, 5, 6, 6, 7, 0, 7, 7, 8, 8, 0, 2, 0, 4, 0, 6, 0});

bool on_screen(Player* p) {
	return p->id == civ3::game::the_interface().screen_player();
}

void redraw(int32_t x, int32_t y) {
	civ3::game::the_interface().redraw_tile(x, y);
}

void remember(civ3::GameState& rules_state, Player* p, int32_t x, int32_t y) {
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	t->seen_overlays[static_cast<uint32_t>(p->id) & 0xFF] = static_cast<uint8_t>(t->get_overlays(0));
}

template <class Word> void see(civ3::GameState& rules_state, Player* p, int32_t x, int32_t y, Word word) {
	word(civ3::map::tile_at(rules_state, x, y)) |= civ3::bit(p->id);
	p->reveal_tile(rules_state, x, y);
}
template <class Word> void unsee(civ3::GameState& rules_state, Player* p, int32_t x, int32_t y, Word word) {
	if (on_screen(p)) redraw(x, y);
	word(civ3::map::tile_at(rules_state, x, y)) &= ~civ3::bit(p->id);
	remember(rules_state, p, x, y);
}

uint32_t& by_units(Tile* t) { return t->visible[0]; }
uint32_t& by_buildings(Tile* t) { return t->visible[1]; }
uint32_t& by_territory(Tile* t) { return t->visible[2]; }
uint32_t& by_air_recon(Tile* t) { return t->visible_by_recon; }

bool owns_building(civ3::GameState& rules_state, Player* p, Tile* t) {
	return static_cast<int32_t>(t->building_owner(rules_state)) == p->id;
}

struct Place {
	int32_t x, y;
	bool operator==(const Place&) const = default;
};

Place step(Map* map, Place from, int32_t d) {
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	civ3::map::neighbor_offset(d, &dx, &dy);
	int32_t x = dx + from.x;
	if (map->wrap_flags & Map::wraps_x) {
		if (x < 0) x = map->width + x;
		else if (x >= map->width) x = x - map->width;
	}
	int32_t y = dy + from.y;
	if (map->wrap_flags & Map::wraps_y) {
		if (y < 0) y = map->height + y;
		else if (y >= map->height) y = y - map->height;
	}
	return {x, y};
}

bool on_map(Map* map, Place p) { return p.x >= 0 && p.x < map->width && p.y >= 0 && p.y < map->height; }

int32_t terrain(Map* map, Place p) { return map->tile_xy(p.x, p.y)->terrain_type(); }

// Pairs ordered by second-ring tile indices (9 to 24).
int32_t between(int32_t n, uint32_t k) { return ring2_between.get()[(static_cast<uint32_t>(n) - 9) * 2 + k]; }

} // namespace

// Computes the 25-tile line-of-sight mask around (x, y).
void civ3::Map::refresh_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = this;
	using T = Tile::Terrain;
	civ3::map::tile_at(rules_state, x, y)->sight_mask = 0;
	const Place centre{x, y};
	for (int32_t n = 0; n < around; ++n) {
		const Place target = step(map, centre, n);
		if (!on_map(map, target)) continue;
		const auto beyond = [&](Place a, int32_t d) {
			return step(map, a, d) == target || step(map, a, civ3::source_literals::direction_previous.get()[d]) == target ||
			       step(map, a, civ3::source_literals::direction_next.get()[d]) == target;
		};
		const auto sees = [&] {
			if (n < first_ring_end) return true;
			for (int32_t d = 1; d < first_ring_end; ++d) {
				const Place a = step(map, centre, d);
				if (!on_map(map, a)) continue;
				Tile* t = map->tile_xy(a.x, a.y);
				if (t->is_water() && beyond(a, d)) return true;
			}
			if (terrain(map, centre) == T::mountains || terrain(map, centre) == T::volcano) {
				for (int32_t d = 1; d < first_ring_end; ++d) {
					const Place a = step(map, centre, d);
					if (!on_map(map, a) || terrain(map, a) == T::mountains || terrain(map, a) == T::volcano) continue;
					if (beyond(a, d)) return true;
				}
			}
			if (terrain(map, centre) == T::hills) {
				for (int32_t d = 1; d < first_ring_end; ++d) {
					const Place a = step(map, centre, d);
					if (!on_map(map, a) || terrain(map, a) == T::mountains || terrain(map, a) == T::volcano ||
					    terrain(map, a) == T::hills || terrain(map, a) == T::forest || terrain(map, a) == T::jungle)
						continue;
					if (beyond(a, d)) return true;
				}
			}
			if (terrain(map, target) == T::mountains || terrain(map, target) == T::volcano) {
				for (uint32_t k = 0; k < 2; ++k) {
					const Place a = step(map, centre, between(n, k));
					if (!on_map(map, a) || a == centre || terrain(map, a) == T::mountains) continue;
					if (terrain(map, a) != T::volcano) return true;
				}
			}
			if (terrain(map, target) != T::hills) return false;
			for (uint32_t k = 0; k < 2; ++k) {
				const Place a = step(map, centre, between(n, k));
				if (!on_map(map, a) || a == centre || terrain(map, a) == T::mountains || terrain(map, a) == T::hills ||
				    terrain(map, a) == T::volcano || terrain(map, a) == T::forest)
					continue;
				if (terrain(map, a) != T::jungle) return true;
			}
			return false;
		};
		if (sees()) civ3::map::tile_at(rules_state, x, y)->sight_mask |= 1u << n;
	}
}

void civ3::Player::reveal_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	if (on_screen(p)) {
		const auto marks = [&] {
			if (civ3::map::tile_at(rules_state, x, y)->has_city()) return true;
			return civ3::map::tile_at(rules_state, x, y)->has_goody_hut(0) || civ3::map::tile_at(rules_state, x, y)->has_camp(0) ||
			       civ3::map::tile_at(rules_state, x, y)->has_road(rules_state, 0) || civ3::map::tile_at(rules_state, x, y)->has_railroad(rules_state, 0);
		};
		if (marks()) civ3::game::the_interface().redraw_map();
		redraw(x, y);
		civ3::game::the_interface().extend_dirty(x, y);
	}
	if (!(civ3::map::tile_at(rules_state, x, y)->explored & civ3::bit(p->id))) {
		civ3::map::tile_at(rules_state, x, y)->explored |= civ3::bit(p->id);
		++p->tiles_discovered;
		if (on_screen(p)) {
			civ3::game::the_interface().refresh_map_view(1);
			for (const int32_t n : closing_counts)
				if (p->tiles_discovered == n) civ3::game::map_music_next_track(rules_state);
		}
	}
	remember(rules_state, p, x, y);
}

void civ3::Player::see_by_units(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	see(rules_state, p, x, y, by_units);
}

void civ3::Player::unsee_by_units(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	unsee(rules_state, p, x, y, by_units);
}

void civ3::Player::see_by_buildings(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	see(rules_state, p, x, y, by_buildings);
}

void civ3::Player::unsee_by_buildings(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	unsee(rules_state, p, x, y, by_buildings);
}

void civ3::Player::see_by_territory(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	see(rules_state, p, x, y, by_territory);
}

void civ3::Player::unsee_by_territory(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	unsee(rules_state, p, x, y, by_territory);
}

void civ3::Player::see_by_air_recon(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	see(rules_state, p, x, y, by_air_recon);
}

void civ3::Player::unsee_by_air_recon(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	unsee(rules_state, p, x, y, by_air_recon);
}

void civ3::Player::set_radar_cover(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	civ3::map::tile_at(rules_state, x, y)->radar_cover |= civ3::bit(p->id);
}

void civ3::Player::clear_radar_cover(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	civ3::map::tile_at(rules_state, x, y)->radar_cover &= ~civ3::bit(p->id);
}

bool civ3::Player::building_sees_tile(civ3::GameState& rules_state, int32_t x, int32_t y, bool radar_only) {
	Player* p = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	for (int32_t n = 0; n < searched; ++n) {
		map::neighbor_offset(n, dx, dy);
		Map* map = &rules_state.scenario.map;
		const uint32_t wraps = map->wrap_flags;
		const int32_t nx = civ3::map::wrap_coord((*dx) + x, map->width, wraps & Map::wraps_x);
		const int32_t ny = civ3::map::wrap_coord((*dy) + y, map->height, wraps & Map::wraps_y);
		if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
		Tile* t = civ3::map::tile_at(rules_state, nx, ny);
		if (n < within_2 && t->has_radar(0) && owns_building(rules_state, p, t)) return true;
		if (radar_only) continue;
		if (n < within_1 && (t->has_colony() || t->has_airfield(0)) &&
		    owns_building(rules_state, p, t))
			return true;
		if (t->has_outpost(0) && owns_building(rules_state, p, t)) {
			if (t->terrain_type() == mountains) {
				if (n < within_3) return true;
			} else if (n < within_2) {
				return true;
			}
		}
	}
	return false;
}

// Re-read units.last() each iteration since update_sight can modify the list.
void civ3::Player::refresh_unit_sight(civ3::GameState& rules_state) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (u && u->owner == p->id) u->update_sight(rules_state, false, false, false);
	}
	if (!on_screen(p)) return;
	if (rules_state.game.player_bits & civ3::bit(p->id)) civ3::game::the_interface().refresh(civ3::game::Screen::main_gui);
}

