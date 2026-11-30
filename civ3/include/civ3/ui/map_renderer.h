// The map's renderer (C3X's Map_Renderer): the object that draws the map a
// tile at a time, a layer of the tile at a time, through its virtual table
// of 73 slots.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Surface;

struct MapRenderer : MapRendererStorage {
	Vtable surface_class() const override;
	void delete_owned(uint32_t) override;
	virtual void border(int32_t, int32_t, bool, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void camp(int32_t, Surface*, int32_t, int32_t);
	virtual uint8_t clean_map();
	virtual void draw_area(int32_t, int32_t, int32_t, Surface*, int32_t*, int32_t, int32_t);
	virtual void draw_info_tile(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void load_images();
	virtual void draw_screen(int32_t, Surface*, int32_t*);
	virtual void flood_plains(int32_t, Surface*, int32_t, int32_t);
	virtual void mine(Surface*, int32_t, int32_t);
	virtual void railroads_picture(int32_t, Surface*, int32_t, int32_t);
	virtual void rivers_picture(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void roads_picture(int32_t, Surface*, int32_t, int32_t);
	virtual void tiles(int32_t, int32_t, int32_t, Surface*, int32_t*, int32_t, int32_t, uint32_t);
	virtual void toggle_grid();
	virtual void volcano(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_city_and_victory(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_resources(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_irrigation(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_buildings(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_pollution(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_railroads(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_roads(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_airfield(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_city_image(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_colony(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_fortress(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_barricade(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_outpost(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_radar(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_victory_point(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_layer_10000(int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_forests(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_territory(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_yields(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_grid_outline(Surface*, int32_t, int32_t, int32_t, int32_t);
	virtual void draw_range_outline(Surface*, int32_t, int32_t, int32_t, int32_t);
	virtual void draw_mountains(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_rivers(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_terrain(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_units(int32_t, Surface*, int32_t, int32_t, int32_t, int32_t);
	virtual void draw_fog(int32_t, Surface*, int32_t, int32_t, int32_t, int32_t);
	virtual void draw_tile(int32_t, int32_t, int32_t, Surface*, uint32_t, int32_t, int32_t, uint32_t);
	virtual void draw_terrain_images(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t, uint32_t);
	virtual void draw_forests_large(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_forests_pines(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_forests_small(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_hills(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_mountains_picture(int32_t, int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_jungles_small(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_jungles_large(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_marsh_small(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_marsh_large(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_irrigation_picture(int32_t, int32_t, Surface*, int32_t, int32_t);
	virtual void draw_polar_icecaps(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_goody_hut(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_pollution_picture(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_craters(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_ruins(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_landmark_terrain(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_yields_flood_plain(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_yields_tundra(int32_t, Surface*, int32_t, int32_t);
	virtual void draw_yields_desert(int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_yields_plains(int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_yields_grassland(int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_yields_shield_grassland(int32_t, Surface*, int32_t, int32_t, uint32_t);
	virtual void draw_resource_icon(int32_t, int32_t, int32_t, int32_t, Surface*, int32_t, int32_t);
	CIV3_FIELDS(grid, range_shown, grid_color, unknown_2c4, range_color, unknown_2cc, range, range_x, range_y, flags, map_at,
	            city, unknown_3e98, area_left, area_top, area_right, area_bottom, resource_sprites, resource_shadow_sprites,
	            cached_art_paths, cached_river_paths, cached_terrain_paths, camp_sprite, mine_sprite,
	            victory_sprite, flood_plain_tiles, fog_tiles, polar_icecap_tiles, railroad_tiles,
	            road_tiles, airfields, airfield_shadows, colonies, fortresses,
	            barricades, goody_huts, outpost_sprites, outpost_shadows, pollution_tiles,
	            crater_tiles, radar_sprites, radar_shadows, desert_yields, flood_plain_yields,
	            grassland_yields, shield_grassland_yields, plains_yields, tundra_yields, waterfall_tiles,
	            landmark_markers, large_marsh, small_marsh, volcano_tiles, large_forests,
	            small_forests, pine_forests, irrigation_tiles, large_jungles, small_jungles,
	            mountain_tiles, hill_sprites, terrain_sprites, river_sprites, border_sprites,
	            landmark_mountains, landmark_large_forests, landmark_small_forests, landmark_pines, landmark_hills,
	            landmark_terrain_sprites)

	Surface* surface() { return this; }
	Clip* area() { return reinterpret_cast<Clip*>(&area_left); }
	Map* map() const { return map_at; }

	// The vtable's slots (thiscall), by C3X's names where it has them. The
	// tile's layers take the player who looks, the tile, the surface and the
	// tile's place on it; the pictures' slots the surface, the place and
	// what to draw.
	enum Slot : uint32_t {
		clean_map_slot = 0x014,             // 5 () -> bool in al: the clean map is shown (MapRenderer::shows_clean_map)
		terrain = 0x018,               // 6 (x, y, surface, px, py, neighbours)
		city_and_victory = 0x01c,      // 7 (player, x, y, surface, px, py)
		forests = 0x020,               // 8 (x, y, surface, px, py)
		resources = 0x024,             // 9 (player, x, y, surface, px, py)
		mountains = 0x028,             // 10 (x, y, surface, px, py, layers)
		irrigation = 0x02c,            // 11 (player, x, y, surface, px, py)
		buildings = 0x030,             // 12 (player, x, y, surface, px, py)
		pollution = 0x034,             // 13 (player, x, y, surface, px, py)
		railroads = 0x038,             // 14 (player, x, y, surface, px, py)
		rivers = 0x03c,                // 15 (x, y, surface, px, py, layers)
		roads = 0x040,                 // 16 (player, x, y, surface, px, py)
		territory = 0x044,             // 17 (x, y, surface, px, py)
		tnt = 0x048,                   // 18 (x, y, surface, px, py)
		tile = 0x04c,                  // 19 (player, px, py, surface, neighbours, x, y, layers)
		draw_area_slot = 0x050,             // 20 (player, px, py, surface, rect, x, y): the layers' passes, the player cleared where the debug bits show everything
		tiles_slot = 0x054,                 // 21 (player, px, py, surface, rect, x, y, layers)
		terrain_images_slot = 0x060,        // 24 (art's high bits, art's low byte, surface, px, py, neighbours, landmark)
		flood_plains_slot = 0x06c,          // 27 (sides, surface, px, py)
		forests_large_slot = 0x070,         // 28 (kind, picture, surface, px, py, landmark)
		forests_pines_slot = 0x074,         // 29
		forests_small_slot = 0x078,         // 30
		grid_outline = 0x08c,          // 35 (surface, x, y, px, py)
		range_outline = 0x090,         // 36 (surface, x, y, px, py)
		hills_slot = 0x094,                 // 37 (kind, corners, surface, px, py, landmark)
		irrigation_picture = 0x098,    // 38 (base terrain, corners, surface, px, py)
		jungles_large = 0x09c,         // 39 (kind, picture, surface, px, py)
		jungles_small = 0x0a0,         // 40
		mountains_picture_slot = 0x0a8,     // 42 (kind, corners, surface, px, py, landmark)
		marsh_large = 0x0ac,           // 43 (kind, picture, surface, px, py)
		marsh_small = 0x0b0,           // 44
		volcano_slot = 0x0b4,               // 45 (kind, corners, surface, px, py)
		polar_icecaps = 0x0bc,         // 47 (picture, surface, px, py)
		rivers_picture_slot = 0x0cc,        // 51 (sides, picture, surface, px, py)
		units = 0x0d8,                 // 54 (player, surface, x, y, px, py)
		fog = 0x0e0,                   // 56 (player, surface, x, y, px, py)
		landmark_terrain = 0x0e8,      // 58 (terrain, surface, px, py)
		layer_10000 = 0x104,           // 65 (player, x, y, surface, px, py)
		toggle_grid_slot = 0x110,           // 68 (): the grid flipped (0x004c39a0) and its preference written
		set_map_slot = 0x114,               // 69 (map): the grid's and the range's colours by jgl's pixels, and the map
		airfield = 0x058,              // 22 (player, x, y, surface, px, py)
		camp_slot = 0x05c,                  // 23 (tribe, surface, px, py)
		city_image = 0x064,            // 25 (player, x, y, surface, px, py)
		colony = 0x068,                // 26 (player, x, y, surface, px, py)
		fortress = 0x07c,              // 31 (player, x, y, surface, px, py)
		barricade = 0x080,             // 32 (player, x, y, surface, px, py)
		resource_icon = 0x084,         // 33 (icon, player, x, y, surface, px, py)
		goody_hut = 0x088,             // 34 (picture, surface, px, py)
		mine_slot = 0x0a4,                  // 41 (surface, px, py)
		outpost = 0x0b8,               // 46 (player, x, y, surface, px, py)
		pollution_picture = 0x0c0,     // 48 (picture, surface, px, py)
		craters = 0x0c4,               // 49 (picture, surface, px, py)
		railroads_picture_slot = 0x0c8,     // 50 (picture, surface, px, py)
		roads_picture_slot = 0x0d0,         // 52 (picture, surface, px, py)
		ruins = 0x0d4,                 // 53 (picture, surface, px, py)
		border_slot = 0x0dc,                // 55 (player, side, outer, x, y, surface, px, py)
		radar = 0x0e4,                 // 57 (player, x, y, surface, px, py)
		yields_desert_slot = 0x0ec,         // 59 (picture, surface, px, py, landmark)
		yields_flood_plain = 0x0f0,    // 60 (picture, surface, px, py)
		yields_grassland_slot = 0x0f4,      // 61 (picture, surface, px, py, landmark)
		yields_shield_grassland_slot = 0x0f8, // 62
		yields_plains_slot = 0x0fc,         // 63
		yields_tundra = 0x100,         // 64 (picture, surface, px, py)
		victory_point = 0x108,         // 66 (player, x, y, surface, px, py)
		draw_info_tile_slot = 0x118,  // 70 (player, px, py, surface, x, y)
		load_images_slot = 0x120,     // 72 (): MapRenderer::load_images
		draw_screen_slot = 0x11c,           // 71 (player, surface, 0): the tiles the screen shows (C3X's Draw_Tiles)
	};
	// Where the renderer's own surface (it derives from one) keeps its jgl
	// surface, and its area's rectangle.
	// The tile's layers (the `layers` of slots 19 and 21), of which tiles of
	// an odd x + y take the first four and those of an even one the rest
	// [guess: the two halves of a tile's diamond].
	static constexpr uint32_t odd_layers = 0xfffe000f, even_layers = 0xfffffff0;

	// The map's renderer (0x004c3080): a surface of `width` by `height` at 16
	// bits, its place on the screen from (left, top), the map it draws
	// (MapRenderer::set_map, its slot 0x114), and its 0x3e94 cleared.
	void init(int32_t left, int32_t top, int32_t width, int32_t height, Map* map);

	// The sprite of a resource's icon, or of its shadow where `shadow` is set;
	// unchecked.
	Sprite* resource_sprite(int32_t icon, bool shadow);
	// The arrays of the resources' sprites deleted (the map's destructor).
	void free_resource_sprites();
	void base_destruct();
	// Base renderer vtable slots 0x110 and 0x0c.
	void base_toggle();
	MapRenderer* base_delete(uint32_t flags);
	// Slot 5: whether the clean map (Game::debug_bits' 1) is shown, after a
	// network game clears its debug bits 4 and 8.
	bool shows_clean_map();
	// Slot 24: the terrain's art: of the landmark's file or the plain one, of
	// the file `file` the picture `picture` (81 a file); clipped to the tile
	// unless `neighbours`' bit 0.
	void terrain_images(int32_t file, int32_t picture, Surface* surface, int32_t px, int32_t py, uint32_t neighbours, bool landmark);
	void draw_waterfall(int32_t picture, Surface* surface, int32_t px, int32_t py);
	// Slots 28 to 30: the forests' pictures of a kind (grassland, plains,
	// tundra), or the landmark's.
	void forests_large(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark);
	void forests_pines(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark);
	void forests_small(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark);
	// Slots 37, 42 and 45: the hills', mountains' and volcanoes' pictures of a
	// kind by the corners joined; the landmark's for the first two.
	void hills(int32_t kind, int32_t corners, Surface* surface, int32_t px, int32_t py, bool landmark);
	void mountains_picture(int32_t kind, int32_t corners, Surface* surface, int32_t px, int32_t py, bool landmark);
	// Slots 59 to 64: a picture of the yields (tnt.pcx's) of a terrain, by
	// the yields' layer (0x005f5f80): desert's (row 3), flood plains' (5),
	// grassland's (0), with its shield (1), plains' (2) and tundra's (4), where
	// the map shows them (Game::yields_shown); with the shield's slot drawing
	// desert's where it does not. `landmark` is whether the tile is one, which
	// they do not read.
	void yields_desert(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t landmark);
	void yields_grassland(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t landmark);
	void yields_shield_grassland(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t landmark);
	void yields_plains(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t landmark);
	// The animator's redraw of the tiles on the main screen's list to redraw
	// (0x004c4c50): with the debug bits showing everything, the whole of the
	// renderer copied to `surface`; else, where the list holds a tile, the
	// bounding rectangle of its tiles (starting from an empty rect instead of an
	// unset stack rect), within the renderer's surface, copied and fogged.
	void draw_changed(int32_t player, Surface* surface);
	// The fog over the tiles under `rect` on the main screen, or the screen's
	// tiles for none (0x004c4ef0), unless the debug bits show everything: each
	// tile of an odd x + y by its four neighbours' corners, explored and lit
	// (seen now, or explored under the clean map; with a city screen open, the
	// city's worked tiles alone lit); then the surface's jgl surface's slot
	// 0xc4.
	void draw_screen_fog(int32_t player, Surface* surface, int32_t* rect);
	// A tile's fog (0x004c4e40) by its corners (top, left, right and bottom,
	// bits 0 to 3): a picture of FogOfWar.pcx's 81 by each corner's 0
	// (unexplored), 1 (explored) or 2 (lit), none for all lit.
	void draw_fog_tile(int32_t player, int32_t px, int32_t py, Surface* surface, uint32_t explored, uint32_t lit, int32_t x, int32_t y);
	// The renderer base's slot 20's body (0x005f4570): where the map has its
	// tiles, slot 21 for the layers 9, 4, 0x1fef0 and 2 in turn, each less the
	// renderer's flags where the clean map is shown, then 0x100 (the units).
	void base_draw_layers(int32_t player, int32_t px, int32_t py, Surface* surface, int32_t* rect, int32_t x, int32_t y);
	// Slot 20 for all the tiles the screen shows (0x005f4550): no place, no
	// tile, -1s.
	void base_forward(int32_t player, Surface* surface, int32_t* a2);
	// Slot 69 (0x005f44b0): the grid's and the range's colours by jgl's pixel
	// format (its slot 0xb4), each with its 1, and the map.
	void set_map(Map* map);
	void destruct();
	void destroy_sprites();
};

namespace ui {

// The constructor of the renderer's base class, which the renderer's own
// calls first.
MapRenderer* map_renderer_base_construct(MapRenderer* self);

// The slots that draw one of the renderer's pictures (C3X's names by slot
// number), at (px, py) on `surface`, scaled by map_zoomed, each where the
// original reads it: the picture's index and the cuts it indexes
// (MapRenderer::load_images) are the callers'. The arguments the original
// takes and does not read are kept for its stack.

// The renderer made (0x004c2980): its base, its sprites and arrays of
// sprites, no city, its area empty, no resources' arrays and the names of
// the art it read last emptied; and destroyed (0x004c7ae0): the resources'
// arrays deleted, its sprites destroyed in reverse, then its surface.
MapRenderer* map_renderer_construct(MapRenderer* self);

} // namespace ui
} // namespace civ3

