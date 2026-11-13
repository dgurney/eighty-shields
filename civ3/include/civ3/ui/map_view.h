// The map views: the main GUI's small map of the world (globals::map_view)
// and the advisors' (globals::advisor_map_view), each its pixels by tile.

#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A tile's record in a map view: its place on the map and the view's
// pixels that show it, a vector of the addresses of their points (x and y
// words, in MapView::points), and whether they are to be drawn anew.
struct MapViewTileLayout {
	uint16_t x;                        // 0x00
	uint16_t y;                        // 0x02
	uint32_t allocator;                // 0x04, the vector's
	gaddr<uint32_t> first;             // 0x08
	gaddr<uint32_t> last;              // 0x0c
	gaddr<uint32_t> end;               // 0x10
	uint8_t dirty;                     // 0x14
	uint8_t pad0[0x18 - 0x15];
};
static_assert(offsetof(MapViewTileLayout, first) == 0x08);
static_assert(offsetof(MapViewTileLayout, dirty) == 0x14);
static_assert(sizeof(MapViewTileLayout) == 0x18);

struct MapViewTile : View<MapViewTile, MapViewTileLayout> {
	using View::View;
	CIV3_FIELDS(x, y, allocator, first, last, end, dirty)
};

// A map view: its surfaces of the terrain (minimap_draw's), of the
// territory over it, of the terrain shaded and the one drawn on the
// screen, the one shown (one of its own), its pixels' points and its
// tiles' records, and its size in pixels.
struct MapViewLayout {
	uint32_t unknown_00;               // 0x00
	uint32_t shown;                    // 0x04, the surface whose pixels are drawn: one of its own
	uint8_t pad0[0x18 - 0x08];
	uint8_t terrain[0x2b8];            // 0x18, a Surface
	uint8_t territory[0x2b8];          // 0x2d0, a Surface
	uint8_t shaded[0x2b8];             // 0x588, a Surface
	gaddr<uint32_t> points;            // 0x840, by pixel (row by row): its x and y words
	gaddr<MapViewTileLayout> tiles;    // 0x844, by map tile (row by row, every place of the map's width)
	uint8_t pad1[0x84c - 0x848];
	// The map's width over its height, whole (map_view_lay_out's), and the
	// size it was laid out at, of which its own (width, height) is the
	// part the map's shape fills.
	int32_t aspect;                    // 0x84c
	int32_t box_width;                 // 0x850
	int32_t box_height;                // 0x854
	uint8_t drawn[0x2b8];              // 0x858, a Surface
	int32_t width;                     // 0xb10
	int32_t height;                    // 0xb14
};
static_assert(offsetof(MapViewLayout, terrain) == 0x18);
static_assert(offsetof(MapViewLayout, territory) == 0x2d0);
static_assert(offsetof(MapViewLayout, shaded) == 0x588);
static_assert(offsetof(MapViewLayout, points) == 0x840);
static_assert(offsetof(MapViewLayout, aspect) == 0x84c);
static_assert(offsetof(MapViewLayout, drawn) == 0x858);
static_assert(offsetof(MapViewLayout, width) == 0xb10);

struct MapView : View<MapView, MapViewLayout> {
	using View::View;
	CIV3_FIELDS(unknown_00, shown, terrain, territory, shaded, points, tiles, aspect, box_width, box_height, drawn, width, height)
};

namespace ui {

// The view drawn anew: its terrain, shaded half toward grey, the territory
// over it, its pixels listed by the tiles they show, and its tiles drawn.
void map_view_update(rc::Cpu& c, MapView self);
// Its tiles that the screen's player has explored drawn: all, or those to
// be drawn anew.
void map_view_redraw_tiles(rc::Cpu& c, MapView self, uint8_t all);
// The territory of the tiles within 2 * `level` of (x, y) drawn anew.
void map_view_refresh(rc::Cpu& c, MapView self, int32_t x, int32_t y, int32_t level);
// The main screen centred on the tile at a pixel of the view, if any.
void map_view_click(rc::Cpu& c, MapView self, int32_t x, int32_t y);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::map_view_update, map_view_update);
CIV3_NATIVE(thiscall, civ3::ui::map_view_redraw_tiles, map_view_redraw_tiles);
CIV3_NATIVE(thiscall, civ3::ui::map_view_refresh, map_view_refresh);
CIV3_NATIVE(thiscall, civ3::ui::map_view_click, map_view_click);
