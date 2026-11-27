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

CIV3_GLOBAL_INIT(lot_table, aerial_view_lots, int32_t[0xa5c / 4], {
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, 56, -7, 3, 74, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, 12, -7, -7, -7, -6, 2, -6, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -8, -8, -8,
	-8, -8, -8, -7, -7, 76, -6, -4, 43, -7, -6, -7, 21, -6, -8, -8, -8,
	-8, -8, -8, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -8, -8, -8,
	-8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, -6, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, 44, -7, 75, -7, 28, -6, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -7, -7, -7, -7, -6, 57, -7, -8, -8, -8, -8, -8,
	-8, -8, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -8, -8, -8,
	-8, -8, 10, -8, 12, -7, -7, -7, -6, 2, -6, -8, -7, -7, -8, -8, -8,
	-8, -8, -6, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -6, -8, -8, -8,
	-8, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -8, -8,
	-8, -7, -7, -7, -7, 76, -6, -4, 43, -7, -6, -7, 21, -6, -10, -8, -8,
	-8, -8, -6, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -9, -8, -8,
	-8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, -6, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -6, 66, 21, -6, 19, -6, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, 51, -6, -6, -6, -6, -6, 63, -6, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, 44, -7, 75, -7, 28, -6, 22, 65, 62, -7, -8, -8,
	-8, -6, -6, -6, -6, -7, -7, -7, -7, -6, 57, -7, 46, -6, 20, -6, -8,
	70, 15, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -6, -6, -8,
	-6, -6, 10, -8, 12, -7, -7, -7, -6, 2, 67, -8, -7, -7, 16, 64, -8,
	-8, -6, -6, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -6, 14, 13, -8,
	69, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -10, -8,
	21, -7, -7, -7, -7, 76, -6, -4, 43, -7, 68, -7, 21, -6, -10, -9, -9,
	-6, -6, 72, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -9, -10, -10,
	-8, -8, 73, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, 71, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8
});
CIV3_GLOBAL_INIT(lot_layers, aerial_view_lot_layers, int32_t[13 * 17], {
	2, 2, 2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 0, 3, 3, 1, 1, 1, 1, 3, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
});
CIV3_GLOBAL_INIT(grid_x, aerial_view_corner_x, int32_t[14 * 18], {
	-141, -102, -63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522,
	-102, -63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561,
	-63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600,
	-24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639,
	15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678,
	54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717,
	93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756,
	132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795,
	171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834,
	210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873,
	249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912,
	288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951,
	327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951, 990,
	366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951, 990, 1029
});
CIV3_GLOBAL_INIT(grid_y, aerial_view_corner_y, int32_t[14 * 18], {
	366, 351, 336, 321, 306, 291, 276, 261, 246, 231, 216, 201, 186, 171, 156, 141, 126, 111,
	382, 367, 352, 337, 322, 307, 292, 277, 262, 247, 232, 217, 202, 187, 172, 157, 142, 127,
	398, 383, 368, 353, 338, 323, 308, 293, 278, 263, 248, 233, 218, 203, 188, 173, 158, 143,
	414, 399, 384, 369, 354, 339, 324, 309, 294, 279, 264, 249, 234, 219, 204, 189, 174, 159,
	430, 415, 400, 385, 370, 355, 340, 325, 310, 295, 280, 265, 250, 235, 220, 205, 190, 175,
	446, 431, 416, 401, 386, 371, 356, 341, 326, 311, 296, 281, 266, 251, 236, 221, 206, 191,
	462, 447, 432, 417, 402, 387, 372, 357, 342, 327, 312, 297, 282, 267, 252, 237, 222, 207,
	478, 463, 448, 433, 418, 403, 388, 373, 358, 343, 328, 313, 298, 283, 268, 253, 238, 223,
	494, 479, 464, 449, 434, 419, 404, 389, 374, 359, 344, 329, 314, 299, 284, 269, 254, 239,
	510, 495, 480, 465, 450, 435, 420, 405, 390, 375, 360, 345, 330, 315, 300, 285, 270, 255,
	526, 511, 496, 481, 466, 451, 436, 421, 406, 391, 376, 361, 346, 331, 316, 301, 286, 271,
	542, 527, 512, 497, 482, 467, 452, 437, 422, 407, 392, 377, 362, 347, 332, 317, 302, 287,
	558, 543, 528, 513, 498, 483, 468, 453, 438, 423, 408, 393, 378, 363, 348, 333, 318, 303,
	574, 559, 544, 529, 514, 499, 484, 469, 454, 439, 424, 409, 394, 439, 364, 349, 334, 319
});
CIV3_GLOBAL_INIT(art_shapes, aerial_view_art_shapes, int32_t[0x13c / 4], {
	2, 1, 0, 0, 1, 0, 0, -1, -1, 0, 0, 4, 4, 0, 0, 0,
	0, -1, -1, 0, 0, 0, 0, -1, -1, -1, -1, -1, 0, -1, -1, -1,
	-1, -1, 5, -1, -1, 0, 1, 0, 0, 4, 4, 4, 4, -1, 0, -1,
	0, 3, 0, 0, 0, 3, 0, 3, 4, 1, -1, 3, -1, 0, 1, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 4, 0
});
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
	const int32_t i = (layout * AerialView::rows + row) * AerialView::columns + column;
	constexpr int32_t count = decltype(lot_table(c))::count;
	// The last layout's neighbours continue through the zero word at
	// 0x00683bac into the art shapes. The layers precede the first layout.
	if (i >= count) return i == count ? 0 : art_shapes(c)[u32(i - count - 1)].get();
	if (i < 0) return i == -1 ? 0 : lot_layers(c)[decltype(lot_layers(c))::count + i + 1].get();
	return lot_table(c)[u32(i)].get();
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
	// Art -11 through -2 selects one of the final ten lots.
	if (art < 0) return art == -1 ? 0 : lot_table(c)[decltype(lot_table(c))::count + art + 1].get();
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
