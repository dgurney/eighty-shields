// A tile's yields drawn as the city screen draws them (civ3/include/civ3/ui/city_draw.h):
// the icons of its food, shields and commerce for a player, side by side
// or squeezed into the tile.

#include "civ3/engine/sprites.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/map_yields.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
#include "civ3/ui/city_draw.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <utility>

namespace civ3::ui {

// The yields' icons, among the domestic advisor's: none, shields, commerce
// and food, and the three highlighted.
namespace {
constexpr uint32_t no_yield_icon = 4, shield_icon = 12, commerce_icon = 13, food_icon = 14, highlighted = 7;

Sprite* yield_icon(uint32_t k) { return &domestic_icons()[static_cast<int32_t>(k)]; }
} // namespace

// 0x005d7ff0
void draw_tile_yields(Map* map, Surface* surface, int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t player, bool highlight) {
	using Yield = int32_t (Map::*)(GameState&, int32_t, int32_t, int32_t, int32_t, int32_t, City*);
	// The city whose area the tile is in, of the game's map (which every
	// caller passes).
	const auto worker = [&] {
		Map* world = &the_map();
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(world->width >> 1) * static_cast<uint32_t>(y) +
		                                            ((static_cast<uint32_t>(x) & 0xffff) >> 1)) &
		                                           0xffff);
		return find_city(&the_city_list(), world->tile(civ3::game_state, index)->city_area);
	};
	// Each yield of the tile for the player, as the city that works it gets it.
	const auto yield = [&]<Yield fn>() {
		City* city = worker();
		Tile* t = map->tile_xy(x, y);
		const auto terrain = static_cast<int32_t>(t->terrain_type());
		return (map->*fn)(civ3::game_state, x, y, terrain, player, 0, city);
	};
	const int32_t food = yield.operator()<&Map::food_yield_at>();
	const int32_t shields = yield.operator()<&Map::shield_yield_at>();
	const int32_t commerce = yield.operator()<&Map::commerce_yield_at>();
	const int32_t total = food + shields + commerce;
	Sprite* food_sprite = yield_icon(food_icon), *shield_sprite = yield_icon(shield_icon),
	             *commerce_sprite = yield_icon(commerce_icon);
	int32_t width = yield_icon(no_yield_icon)->width;
	if (total) {
		width = 0;
		// The icons' trimmed widths (the no-yield icon's is its cut one).
		if (food > 0) width = food_sprite->trimmed_width * food;
		if (shields > 0) width += shield_sprite->trimmed_width * shields;
		if (commerce > 0) width += commerce_sprite->trimmed_width * commerce;
	}
	const int32_t half = width >> 1;
	// Half a tile on the screen, zoomed out or not.
	const auto half_tile = [&] { return (static_cast<uint8_t>(map->zoomed(civ3::game_state)) ? 0x40 : 0x80) >> 1; };
	int32_t at = sx - (half < half_tile() - 5 ? half : half_tile() - 5);
	const int32_t top = sy - (food_sprite->height >> 1);
	const auto draw = [&](uint32_t k, int32_t px) {
		yield_icon(highlight ? k + highlighted : k)->draw(surface, px, top, nullptr);
	};
	const std::pair<uint32_t, int32_t> rows[] = {{food_icon, food}, {shield_icon, shields}, {commerce_icon, commerce}};
	if (half_tile() >= half) {
		// Each icon at its origin, next to the last.
		for (const auto& [k, n] : rows) {
			Sprite* icon = yield_icon(k);
			for (int32_t i = 0; i < n; ++i) {
				at -= icon->origin_x;
				draw(k, at);
				at += icon->origin_x + icon->trimmed_width;
			}
		}
	} else {
		// Squeezed into the tile less 10, overlapping by up to 16 a step.
		const int32_t room = (static_cast<uint8_t>(map->zoomed(civ3::game_state)) ? 0x40 : 0x80) - 10;
		int32_t step = 0x10;
		if (total > 1 && total * 0x10 > room) {
			step = (room - 0x10) / (total - 1);
			step = step < 1 ? 1 : step > 0x10 ? 0x10 : step;
		}
		for (const auto& [k, n] : rows)
			for (int32_t i = 0; i < n; ++i, at += step) draw(k, at);
	}
	if (!total) yield_icon(no_yield_icon)->draw(surface, at, top, nullptr);
}

} // namespace civ3::ui
