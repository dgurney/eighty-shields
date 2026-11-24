// What the City View's files share (civ3/include/civ3/ui/aerial_view.h): its
// tables of the image, and the lookups of a building's art that its code
// repeats.
#pragma once

#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/aerial_view.h"

namespace civ3::ui::aerial {

// Keep these at their image addresses: signed indices can run across the
// boundaries of the original tables. Art -11 through -2 reads the final
// ten lots, and art -1 reads the intervening word at 0x00683bac.
CIV3_GLOBAL(lot_table, aerial_view_lots, int32_t[0xa5c / 4]);
CIV3_GLOBAL(lot_layers, aerial_view_lot_layers, int32_t[13 * 17]);
CIV3_GLOBAL(grid_x, aerial_view_corner_x, int32_t[14 * 18]);
CIV3_GLOBAL(grid_y, aerial_view_corner_y, int32_t[14 * 18]);
CIV3_GLOBAL(art_shapes, aerial_view_art_shapes, int32_t[0x13c / 4]);
CIV3_GLOBAL(city_level_max_sizes, scenario_city_level_max_size, int32_t[3]);
CIV3_GLOBAL(the_aerial_view, aerial_view, AerialView);

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

inline int32_t building_count(const rc::Cpu& c) { return the_scenario(c).building_count().get(); }
inline biq::Building building(const rc::Cpu& c, int32_t b) {
	return the_scenario(c).buildings()[u32(b)];
}

// The layouts' table: by layout, row and column, what stands on a lot (a
// building's index or an AerialView::Lot). Indices past a row's end run on
// into the next row, as the original's do (a lot's right neighbour of the
// last column is the next row's first).
inline int32_t lot(const rc::Cpu& c, int32_t layout, int32_t row, int32_t column) {
	return lot_table(c)[u32((layout * AerialView::rows + row) * AerialView::columns + column)].get();
}
inline int32_t lot(const rc::Cpu& c, AerialView self, int32_t row, int32_t column) {
	return lot(c, self.layout(), row, column);
}
// The pass (0 to 2) that draws a lot, by row and column of every layout.
inline int32_t lot_layer(const rc::Cpu& c, int32_t row, int32_t column) {
	return lot_layers(c)[u32(row * AerialView::columns + column)].get();
}
// A corner's place on the screen, by row and column of the roads' grid
// (14 rows of 18), which is a lot's too: a lot is drawn at its top left
// corner's place.
inline int32_t corner_x(const rc::Cpu& c, int32_t row, int32_t column) {
	return grid_x(c)[u32(row * 18 + column)].get();
}
inline int32_t corner_y(const rc::Cpu& c, int32_t row, int32_t column) {
	return grid_y(c)[u32(row * 18 + column)].get();
}
// The shape of a building's art (aerial_view_art_of's: -0xb to 0x4e, the
// table's first entries lying before it, in the layouts'): the lots it
// takes from its own, 0 the lot alone, 1 and 2 one and two more across, 3
// one more down, 4 two by two, 5 two more down.
inline int32_t shape_of_art(const rc::Cpu& c, int32_t art) {
	return art_shapes(c)[u32(art)].get();
}

// The scenario's building that has the original game's building `art`'s
// picture (aerial_view_building_of), and whether the city has it
// (aerial_view_city_has), called `depth` below the caller's esp, under the
// locals of its frame.
inline int32_t building_of(rc::Cpu& c, uint32_t depth, AerialView self, int32_t art) {
	return direct_at<aerial_view_building_of>(c, depth, self, art);
}
inline bool city_has(rc::Cpu& c, uint32_t depth, AerialView self, int32_t b) {
	return direct_at<aerial_view_city_has>(c, depth, self, b);
}
inline bool has_art(rc::Cpu& c, uint32_t depth, AerialView self, int32_t art) {
	return city_has(c, depth, self, building_of(c, depth, self, art));
}

// The city's owner's era.
inline int32_t owner_era(rc::Cpu& c, AerialView self) { return player(c, self.city()->owner()).era(); }

} // namespace civ3::ui::aerial
