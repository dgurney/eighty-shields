// The map views: the main GUI's small map of the world (globals::map_view)
// and the advisors' (globals::advisor_map_view), each its pixels by tile.

#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A point of two words, x then y: a map view's pixel (MapView::points) or
// a tile's place on the map (the main screen's list to redraw, map_list).
struct Point16Layout {
	uint16_t x;                        // 0x00
	uint16_t y;                        // 0x02
};
static_assert(offsetof(Point16Layout, y) == 0x02);
static_assert(sizeof(Point16Layout) == 0x04);

struct Point16 : View<Point16, Point16Layout> {
	using View::View;
	CIV3_FIELDS(x, y)
};

// A tile's record in a map view: its place on the map and the view's
// pixels that show it, a vector of the addresses of their points (x and y
// words, in MapView::points), and whether they are to be drawn anew.
struct MapViewTileLayout {
	uint16_t x;                        // 0x00
	uint16_t y;                        // 0x02
	uint8_t allocator;                 // 0x04, the vector's
	uint8_t allocator_padding[3];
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
	// The surface it is drawn on, the main interface's (map_view_lay_out
	// sets it, for the advisors' view too).
	uint32_t target;                   // 0x00
	uint32_t shown;                    // 0x04, the surface whose pixels are drawn: one of its own
	// Its place on the target: the navigator's box (main_gui.h's), its left
	// or its top moved in by half the margin its map's shape leaves (its
	// right and bottom the box's).
	int32_t place[4];                  // 0x08, left, top, right, bottom
	embed<Surface> terrain;            // 0x18, a Surface
	embed<Surface> territory;          // 0x2d0, a Surface
	embed<Surface> shaded;             // 0x588, a Surface
	gaddr<Point16> points;            // 0x840, by pixel (row by row): its x and y words
	// By map tile (row by row, every place of the map's width), new[]'s
	// with its count the dword before it.
	gaddr<MapViewTile> tiles;    // 0x844
	int32_t tile_pixels;               // 0x848, its width over the map's: the pixels across of a tile
	// The map's width over its height, whole (map_view_lay_out's), and the
	// size it was laid out at, of which its own (width, height) is the
	// part the map's shape fills.
	int32_t aspect;                    // 0x84c
	int32_t box_width;                 // 0x850
	int32_t box_height;                // 0x854
	embed<Surface> drawn;              // 0x858, a Surface
	int32_t width;                     // 0xb10
	int32_t height;                    // 0xb14
	int32_t laid_out;                  // 0xb18, 1 once map_view_lay_out ran
};
static_assert(offsetof(MapViewLayout, terrain) == 0x18);
static_assert(offsetof(MapViewLayout, territory) == 0x2d0);
static_assert(offsetof(MapViewLayout, shaded) == 0x588);
static_assert(offsetof(MapViewLayout, points) == 0x840);
static_assert(offsetof(MapViewLayout, aspect) == 0x84c);
static_assert(offsetof(MapViewLayout, drawn) == 0x858);
static_assert(offsetof(MapViewLayout, width) == 0xb10);
static_assert(offsetof(MapViewLayout, place) == 0x08);
static_assert(offsetof(MapViewLayout, tile_pixels) == 0x848);
static_assert(offsetof(MapViewLayout, laid_out) == 0xb18);

struct MapView : View<MapView, MapViewLayout> {
	using View::View;
	CIV3_FIELDS(target, shown, place, terrain, territory, shaded, points, tiles, tile_pixels, aspect, box_width, box_height, drawn,
	            width, height, laid_out)
};

namespace ui {

uint32_t map_view_tint_land(rc::Cpu& c, MapView self, Surface target, MapViewTile tile, int32_t colour);
uint32_t minimap_draw(rc::Cpu& c, Surface surface, int32_t width, int32_t height);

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
// The view laid out at `width` by `height` (the navigator's box's size
// where either is negative), its shape the map's, in the navigator's box:
// its points, its tile records, its surfaces and pixels made, and with
// `draw` its territory and tiles drawn.
void map_view_lay_out(rc::Cpu& c, MapView self, int32_t width, int32_t height, uint8_t draw);
// (0x005784c0) Its four surfaces made at its size and its pixels listed by
// their tiles: as map_view_update, but for the territory and the tiles.
void map_view_make_surfaces(rc::Cpu& c, MapView self);
// (0x005784a0) A tile record made: its vector empty, its allocator 0.
MapViewTile map_view_tile_construct(rc::Cpu& c, MapViewTile self);
// A city's mark at its tile's place: a square of white pixels on the
// territory's surface, copied to the drawn one where the territory shows.
void map_view_draw_city(rc::Cpu& c, MapView self, MapViewTile tile);
// A city's mark on the replay's map view at tile (tx, ty): as
// map_view_draw_city, looking up the tile record from its coordinates and
// checking every pixel of the square against the territory surface's size.
void replay_mark_city(rc::Cpu& c, MapView self, int32_t tx, int32_t ty);
// The owned tiles' territory drawn in their owners' colours.
void map_view_draw_territory(rc::Cpu& c, MapView self);

// What map_view_draw is asked: no box of the main screen's view, and the
// surface shown whole rather than its explored tiles.
inline constexpr uint32_t map_view_no_view_box = 0x1, map_view_draw_whole = 0x10;
// (0x0057ad70) The view put on `target` in `box`, its left or top moved in
// by half the margin its map's shape leaves (its place): where it was laid
// out since it was last drawn, the tiles of the main screen's list to redraw
// (map_list) that are dirty presented as map_view_redraw_tiles presents
// them; its explored tiles (the drawn surface) copied there, or with
// map_view_draw_whole or the debug bit that shows everything its shown
// surface whole; and but with map_view_no_view_box, the box of the main
// screen's view drawn over it. Whether it had been laid out, which the
// draw clears.
bool map_view_draw(rc::Cpu& c, MapView self, uint32_t target, UiRect box, uint32_t flags);
// (0x00579fb0) The box of the main screen's view (its tiles from
// screen_tile_left to screen_tile_bottom) drawn in white on the view's target,
// its corners' tiles wrapped onto the map, in two or four parts where the
// view runs across the map's edge; nothing where a corner is off the map.
void map_view_draw_view_box(rc::Cpu& c, MapView self);
// (0x00579f00) The other of its terrain and its territory shown, and the
// drawn surface's lit pixels (those not 0) taken from it anew.
void navigator_toggle(rc::Cpu& c, MapView self);
// (0x00553780) The rectangle made smaller by dx at its sides and dy above and
// below.
void rect_deflate(rc::Cpu& c, UiRect rect, int32_t dx, int32_t dy);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::map_view_update, map_view_update);
CIV3_NATIVE(thiscall, civ3::ui::map_view_redraw_tiles, map_view_redraw_tiles);
CIV3_NATIVE(thiscall, civ3::ui::map_view_refresh, map_view_refresh);
CIV3_NATIVE(thiscall, civ3::ui::map_view_click, map_view_click);
CIV3_NATIVE(thiscall, civ3::ui::map_view_lay_out, map_view_lay_out);
CIV3_NATIVE(thiscall, civ3::ui::map_view_make_surfaces, map_view_make_surfaces);
CIV3_NATIVE(thiscall, civ3::ui::map_view_tile_construct, map_view_tile_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_view_draw_city, map_view_draw_city);
CIV3_NATIVE(thiscall, civ3::ui::replay_mark_city, replay_mark_city);
CIV3_NATIVE(thiscall, civ3::ui::map_view_draw_territory, map_view_draw_territory);
CIV3_NATIVE(thiscall, civ3::ui::map_view_draw, map_view_draw);
CIV3_NATIVE(thiscall, civ3::ui::map_view_draw_view_box, map_view_draw_view_box);
CIV3_NATIVE(thiscall, civ3::ui::navigator_toggle, navigator_toggle);
CIV3_NATIVE(cdecl, civ3::ui::rect_deflate, rect_deflate);

CIV3_NATIVE(thiscall, civ3::ui::map_view_tint_land, map_view_tint_land);
CIV3_NATIVE(cdecl, civ3::ui::minimap_draw, minimap_draw);
