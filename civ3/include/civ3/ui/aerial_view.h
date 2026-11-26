// The City View (the global aerial_view, the window of class 0x00665538): a
// city drawn from above, which the city screen's button, the tile's menu, the
// cultural advisor and the domestic advisor open (aerial_view_open). Its art
// is loaded as it opens (civ3/ui/aerial_view_art.cpp) and drawn as it paints
// (civ3/ui/aerial_view_draw.cpp); its window's methods are in
// civ3/ui/aerial_view.cpp.
//
// The city is drawn on a grid of 13 rows of 17 lots, read from the layouts'
// table (aerial_view_lots) by the city's size: a building's index of the
// scenario's, or a Lot code. Lots are drawn back to front in three passes
// (aerial_view_lot_layers), each from the top right's diagonal to the
// bottom left's. A building is drawn with its art: which of the art files'
// pictures it takes is its "art", an index of the original game's buildings
// (Art below, -6 for none), which aerial_view_art_key names by its
// Civilopedia key.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/city.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The view, 0x2954 bytes as far as its code reads it: a form, its close
// button, the surface its buildings are drawn on by index for the mouse
// (hit_map), its art and its city's plan.
struct AerialViewLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<Button> close_button;        // 0x0574
	// The towers' storeys drawn so far (aerial_view_draw_lot), each the
	// next of its pictures: the lower's and the upper's.
	int32_t low_towers_drawn;          // 0x0c48
	int32_t high_towers_drawn;         // 0x0c4c
	// 1 where a tile in the city's radius has a river (aerial_view_read_site).
	int32_t near_river;                // 0x0c50
	// Each building's index drawn in its pixels' colour, 255 elsewhere.
	embed<Surface> hit_map;            // 0x0c54
	int32_t hovered;                   // 0x0f0c, the building under the mouse, -1 for none
	int32_t last_hovered;              // 0x0f10, the one the mouse was last told of
	int32_t close_box[4];              // 0x0f14, left, top, right, bottom
	// The backgrounds (aerial_view_load_background) loaded, by terrain and
	// layout: never read.
	uint8_t backgrounds_loaded[12];    // 0x0f24
	// The flood plain's river (Water::flood_plain) meets water next to the
	// city (aerial_view_read_site).
	uint8_t river_mouth;               // 0x0f30
	uint8_t cursor_set;                // 0x0f31, the city cursor shown over a building
	uint8_t pad0[0xf34 - 0xf32];
	embed<Sprite> background;          // 0x0f34
	// By the scenario's building index (or 0x4f + art for an art no
	// building's key names): whether a building took an art, and which.
	uint8_t art_taken[0x9e];           // 0x0f60
	uint8_t pad1[0x1000 - 0xffe];
	int32_t art_of[0x9e];              // 0x1000, -6 for none
	// The buildings' pictures and their shadows, each an object of the
	// heap that its vtable's slot 0 deletes, or null.
	gaddr<Sprite> building_sprites[0x9e]; // 0x1278
	gaddr<Sprite> building_shadows[0x9e]; // 0x14f0
	// The houses (Lot::houses' and the lots no building of the city stands
	// on), by their 12 kinds, and their shadows.
	gaddr<Sprite> house_sprites[12];   // 0x1768
	gaddr<Sprite> house_shadows[12];   // 0x1798
	// The roads, by the mask of the four ways they leave a corner (1 to 15)
	// less one, then the pictures of the lots of the main road: its lots
	// (Lot::road_main), its ends' (road_end) and the third kind (road_piece).
	gaddr<Sprite> road_sprites[18];    // 0x17c8
	// The walls', palisade's, trees' and harbour's pieces, each a sprite of
	// the heap or null (aerial_view_load_walls, aerial_view_load_wonders,
	// aerial_view_load_cultures; their order in aerial_view_draw.cpp). The
	// constructor makes a sprite in place at 0x1820, the fifth's place,
	// whose first field the start-up's zeroing of these 14 clears
	// (aerial_view_init), so that it is a sprite of the heap there too;
	// the destructor releases what is left there as a sprite.
	gaddr<Sprite> pieces[14];          // 0x1810
	uint32_t unknown_1848;             // 0x1848
	// A sprite that the constructor makes and the destructor releases,
	// which nothing else uses.
	embed<Sprite> spare_sprite;        // 0x184c
	// By the terrain: the river in front of the city, the river behind it,
	// no river, the coast to the right, the coast behind, the island to the
	// left and the harbour (aerial_view_load_terrain).
	embed<Sprite> terrain_sprites[4][7]; // 0x1878
	// The towers' storeys of the industrial and modern eras (Lot::tower_low
	// and tower_high), each drawn in turn, and their shadows.
	gaddr<Sprite> low_tower_sprites[6];  // 0x1d48
	gaddr<Sprite> high_tower_sprites[4]; // 0x1d60
	gaddr<Sprite> low_tower_shadows[6];  // 0x1d70
	gaddr<Sprite> high_tower_shadows[4]; // 0x1d88
	// The empty plots of a building that the city built and lacks, by the
	// shape of its art (aerial_view_art_shapes, 0 to 5), then the ruins of
	// a landmark (small_ruins, large_ruins); and their shadows.
	gaddr<Sprite> plot_sprites[8];     // 0x1d98
	gaddr<Sprite> plot_shadows[8];     // 0x1db8
	// By lot: what to draw it as instead of choosing (a house's kind,
	// negated, or the lot's building), which is always -8, none: the
	// start-up, the open and the keys that close it fill it, and nothing
	// else writes it.
	int32_t lot_override[13 * 17];     // 0x1dd8
	// By building index: aerial_view_draw_landmark draws a building twice
	// where it is positive, which it never is: the start-up and the open
	// fill it with -1, and nothing else writes it.
	int32_t landmark_twice[0xff];      // 0x214c
	gaddr<City> city;                  // 0x2548
	int32_t era;                       // 0x254c, the city's owner's
	int32_t culture;                   // 0x2550, its civilization's culture group
	int32_t layout;                    // 0x2554, the size of the plan: 0 to 2
	// The roads' grid, 14 rows of 18 corners around the lots: -1 where no
	// road may run, 0 where none does, 1 where one does.
	int32_t roads[14 * 18];            // 0x2558
	int32_t unknown_2948;              // 0x2948, 0 from aerial_view_set_city
	int32_t terrain;                   // 0x294c, Terrain: the background's
	int32_t water;                     // 0x2950, Water: the river and the coast
};
static_assert(offsetof(AerialViewLayout, close_button) == 0x574);
static_assert(offsetof(AerialViewLayout, low_towers_drawn) == 0xc48);
static_assert(offsetof(AerialViewLayout, near_river) == 0xc50);
static_assert(offsetof(AerialViewLayout, hit_map) == 0xc54);
static_assert(offsetof(AerialViewLayout, hovered) == 0xf0c);
static_assert(offsetof(AerialViewLayout, close_box) == 0xf14);
static_assert(offsetof(AerialViewLayout, backgrounds_loaded) == 0xf24);
static_assert(offsetof(AerialViewLayout, river_mouth) == 0xf30);
static_assert(offsetof(AerialViewLayout, cursor_set) == 0xf31);
static_assert(offsetof(AerialViewLayout, background) == 0xf34);
static_assert(offsetof(AerialViewLayout, art_taken) == 0xf60);
static_assert(offsetof(AerialViewLayout, art_of) == 0x1000);
static_assert(offsetof(AerialViewLayout, building_sprites) == 0x1278);
static_assert(offsetof(AerialViewLayout, building_shadows) == 0x14f0);
static_assert(offsetof(AerialViewLayout, house_sprites) == 0x1768);
static_assert(offsetof(AerialViewLayout, house_shadows) == 0x1798);
static_assert(offsetof(AerialViewLayout, road_sprites) == 0x17c8);
static_assert(offsetof(AerialViewLayout, pieces) == 0x1810);
static_assert(offsetof(AerialViewLayout, spare_sprite) == 0x184c);
static_assert(offsetof(AerialViewLayout, terrain_sprites) == 0x1878);
static_assert(offsetof(AerialViewLayout, low_tower_sprites) == 0x1d48);
static_assert(offsetof(AerialViewLayout, high_tower_sprites) == 0x1d60);
static_assert(offsetof(AerialViewLayout, low_tower_shadows) == 0x1d70);
static_assert(offsetof(AerialViewLayout, high_tower_shadows) == 0x1d88);
static_assert(offsetof(AerialViewLayout, plot_sprites) == 0x1d98);
static_assert(offsetof(AerialViewLayout, plot_shadows) == 0x1db8);
static_assert(offsetof(AerialViewLayout, lot_override) == 0x1dd8);
static_assert(offsetof(AerialViewLayout, landmark_twice) == 0x214c);
static_assert(offsetof(AerialViewLayout, city) == 0x2548);
static_assert(offsetof(AerialViewLayout, era) == 0x254c);
static_assert(offsetof(AerialViewLayout, culture) == 0x2550);
static_assert(offsetof(AerialViewLayout, layout) == 0x2554);
static_assert(offsetof(AerialViewLayout, roads) == 0x2558);
static_assert(offsetof(AerialViewLayout, unknown_2948) == 0x2948);
static_assert(offsetof(AerialViewLayout, terrain) == 0x294c);
static_assert(offsetof(AerialViewLayout, water) == 0x2950);
static_assert(sizeof(AerialViewLayout) == 0x2954);

struct AerialView : View<AerialView, AerialViewLayout> {
	using View::View;
	CIV3_FIELDS(form, close_button, low_towers_drawn, high_towers_drawn, near_river, hit_map, hovered, last_hovered,
	            close_box, backgrounds_loaded, river_mouth, cursor_set, background, art_taken, art_of,
	            building_sprites, building_shadows, house_sprites, house_shadows, road_sprites, pieces,
	            unknown_1848, spare_sprite, terrain_sprites, low_tower_sprites, high_tower_sprites,
	            low_tower_shadows, high_tower_shadows, plot_sprites, plot_shadows, lot_override, landmark_twice,
	            city, era, culture, layout, roads, unknown_2948, terrain, water)

	static constexpr uint32_t surface_at = Form::surface_at;
	static constexpr int32_t rows = 13, columns = 17;
	// The pictures by building index: the scenario's first 0x4f, then
	// 0x4f + art.
	static constexpr int32_t art_slots = 0x9e;
	// What art_of holds for a building that took none.
	static constexpr int32_t no_art = -6;
	// The ruins' places among plot_sprites.
	static constexpr uint32_t small_ruins = 6, large_ruins = 7;

	// The background's terrain: grassland, desert, tundra, plains.
	enum Terrain : int32_t { grassland = 0, desert = 1, tundra = 2, plains = 3 };

	// The water around the city (aerial_view_read_site): none; a river in
	// its 21 tiles; water tiles next to it, 1 or 2, 3 or 4, or more; a
	// river, and sea within the 21 but none next to it; a river through a
	// flood plain that the city stands in or by. One more where the city
	// trades over water (water_trade).
	enum Water : int32_t {
		inland = 0, by_river = 1, narrow_coast = 2, coast = 4, wide_coast = 6, river_and_sea = 8, flood_plain = 9,
	};
	static constexpr int32_t water_trade = 1;

	// What a lot of the layouts' table holds that is no building's index.
	enum Lot : int32_t {
		// The main road's lots, of its own pictures (AerialView::road_sprites
		// 15 to 17). The city's roads lead to its ends and to its other lots
		// (aerial_view_nearest_road); no road joins those from above or below,
		// nor the third kind, and none an end from below (aerial_view_draw_roads).
		road_piece = -3,
		road_end = -4,
		road_main = -5,
		houses = -6,            // houses, drawn on lots of the fill
		park = -7,              // a park, or the Wall Street's place
		empty = -8,             // nothing
		tower_high = -9,        // a tall block's upper part
		tower_low = -10,        // its lower part
		// What aerial_view_draw_lot draws besides these and buildings: a
		// house, and a building's empty plot.
		house = -1,
		empty_plot = -11,
	};
};

CIV3_GLOBAL(the_aerial_view, aerial_view, AerialView);

namespace ui {

// The view's life (civ3/ui/aerial_view.cpp): the global view's constructor,
// which the C runtime's table of initialisers runs (aerial_view_static_init,
// 0x00406df0, which also gives atexit the destructor's call), and its
// destructor: its form, close button, hit map, the three sprites of its
// own, the terrain's sprites and its vtables. Its art freed (the
// scenario's run, as the game ends, and the destructor): every sprite of
// the heap deleted but the one at the walls' fifth place, which the
// destructor releases in place, and no building's art taken. Its art
// released (the start-up, and the close button and keys as it closes): the
// hit map's surface, the roads', buildings', houses' and walls' sprites,
// and no building hovered; the plots' and towers' stay.
AerialView aerial_view_construct(rc::Cpu& c, AerialView self);
void aerial_view_destruct(rc::Cpu& c, AerialView self);
void aerial_view_free_art(rc::Cpu& c, AerialView self);
void aerial_view_release(rc::Cpu& c, AerialView self);
// The size of the plan (AerialView::layout): the one the city's size gives
// (0 to the first city level's maximum, 1 to the second's, 2 above), or a
// larger one where the city has a building that the largest plan has a lot
// for and its own has none (its search reads one row and one lot past the
// plan, into the next plan's table and, for the largest, what follows it).
void aerial_view_choose_layout(rc::Cpu& c, AerialView self);
// The background of the terrain and the plan's size read into its sprite
// (none for a terrain other than the four), and the roads' grid made anew
// from the plan unless `keep_roads`; the plan's size it read first. The era
// is never read.
int32_t aerial_view_load_background(rc::Cpu& c, AerialView self, int32_t era, uint8_t keep_roads);

// The Civilopedia key of the original game's building `art` ("BLDG_Palace"
// for 0 and 0x4e, BLDG_Empty for one it has no name for, unsigned, so a
// negative one too), the string of the image; `this` is never read.
gaddr<const char> aerial_view_art_key(rc::Cpu& c, int32_t art);
// The scenario's first building whose Civilopedia key is `key`, case
// ignored, else 0x4f + art.
int32_t aerial_view_building_of_key(rc::Cpu& c, gaddr<const char> key, int32_t art);
// The scenario's building that has the original game's building `art`'s
// picture: the one that took the art (art_of) first, else the first of its
// key (aerial_view_building_of_key).
int32_t aerial_view_building_of(rc::Cpu& c, AerialView self, int32_t art);
// Whether the city has the art slot `building`: a building of the scenario's
// that may stand here (one that must be near a river only by water), or for
// the second palace's 0x4e the palace, the building that took art 0 or else
// the first of its key.
bool aerial_view_city_has(rc::Cpu& c, AerialView self, int32_t building);

// The view's art, by the Civilopedia key of the original game's building
// `art` (aerial_view_art_key), and the scenario's building of that key: the
// one that took the art (art_of) first, else the first of the key, else
// 0x4f + art.
int32_t aerial_view_art_of(rc::Cpu& c, AerialView self, int32_t building);
bool aerial_view_claim_art(rc::Cpu& c, AerialView self, int32_t building, int32_t art);
bool aerial_view_has_art(rc::Cpu& c, AerialView self, int32_t art);

// The window's methods: its scalar deleting destructor (slot 0), and from
// its surface's place (the second vtable's slot 3); its paint (0x58); the
// mouse moved over it (0x6c), with the building under it named; a click
// (0x74) and a right click (0x80) on a building, its Civilopedia page; the
// close button (0xd4, id 2); Escape and Return close it (0x8c).
AerialView aerial_view_delete(rc::Cpu& c, AerialView self, int32_t flags);
AerialView aerial_view_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);
void aerial_view_paint(rc::Cpu& c, AerialView self);
void aerial_view_mouse_move(rc::Cpu& c, AerialView self, int32_t x, int32_t y);
void aerial_view_left_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y);
void aerial_view_right_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y);
void aerial_view_command(rc::Cpu& c, AerialView self, int32_t id);
uint32_t aerial_view_key(rc::Cpu& c, AerialView self, int32_t character, int32_t key);

// Opens the view on `city` (none, or a game set up for the scenario's
// editor, does nothing): its era, its art, its window over the middle of
// the screen, run until it closes.
void aerial_view_open(rc::Cpu& c, AerialView self, gaddr<City> city);
// The city's site and art: its plan's size, its culture's art, its
// terrain and water, the roads' and the buildings' art.
void aerial_view_set_city(rc::Cpu& c, AerialView self, gaddr<City> city);
// The terrain and water around the city (Water), and whether the
// terrain changed; `initial` reloads the background whatever it was.
uint8_t aerial_view_read_site(rc::Cpu& c, AerialView self, gaddr<City> city, uint8_t initial);

// The art (civ3/ui/aerial_view_art.cpp): the terrain's river, coast and
// harbour (by its water); the roads (of the era); the buildings' (all their
// sprites made, and the culture's houses, the ages', monuments' and empty
// plots' sheets), then the harbour's and towers', the walls' and the
// Conquests' landmarks', the wonders' and the culture's; and two
// forwarders, to pcx_read and scenario_resolve, that its later sheets
// read through.
void aerial_view_load_terrain(rc::Cpu& c, AerialView self);
void aerial_view_load_roads(rc::Cpu& c, AerialView self);
void aerial_view_load_buildings(rc::Cpu& c, AerialView self);
void aerial_view_load_harbor_towers(rc::Cpu& c, AerialView self);
void aerial_view_load_walls(rc::Cpu& c, AerialView self);
void aerial_view_load_wonders(rc::Cpu& c, AerialView self);
void aerial_view_load_cultures(rc::Cpu& c, AerialView self);
int32_t aerial_view_pcx_read(rc::Cpu& c, Surface surface, gaddr<const char> path, int32_t first, int32_t count,
                             int32_t flags);
gaddr<char> aerial_view_resolve(rc::Cpu& c, Scenario scenario, gaddr<const char> name, uint32_t fatal);

// The drawing (civ3/ui/aerial_view_draw.cpp): the terrain's pieces; the
// water's lots; the city, lot by lot; the walls behind and in front; a
// landmark by its art; a lot of houses (`spread` 1 to 5, the lots around it
// that the houses spill onto); the roads; the roads to the city's lots;
// one road's lots from (row, column) by `shape`; a building or house on a
// lot; the road's nearest corner to a lot and the road's way to it; and
// whether a lot is drawn by its distance from the middle. A chance is a
// float's bits, as the stack holds it.
void aerial_view_draw_terrain(rc::Cpu& c, AerialView self, int32_t terrain, int32_t water);
void aerial_view_draw_water(rc::Cpu& c, AerialView self);
void aerial_view_draw_city(rc::Cpu& c, AerialView self);
void aerial_view_draw_walls_behind(rc::Cpu& c, AerialView self);
void aerial_view_draw_walls_front(rc::Cpu& c, AerialView self);
void aerial_view_draw_landmark(rc::Cpu& c, AerialView self, int32_t art);
void aerial_view_draw_houses(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t spread,
                             uint32_t chance, uint8_t roads);
void aerial_view_draw_roads(rc::Cpu& c, AerialView self);
void aerial_view_plan_roads(rc::Cpu& c, AerialView self);
void aerial_view_road_to(rc::Cpu& c, AerialView self, int32_t shape, int32_t row, int32_t column);
void aerial_view_draw_lot(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t what, uint32_t kind);
void aerial_view_nearest_road(rc::Cpu& c, AerialView self, int32_t row, int32_t column, gaddr<int32_t> road_row,
                              gaddr<int32_t> road_column);
uint32_t aerial_view_route(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t to_row,
                           int32_t to_column, int32_t from_row, int32_t from_column, int32_t row_done,
                           int32_t column_done);
uint8_t aerial_view_lot_drawn(rc::Cpu& c, AerialView self, int32_t row, int32_t column, uint32_t chance);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::aerial_view_construct, aerial_view_construct);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_destruct, aerial_view_destruct);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_free_art, aerial_view_free_art);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_release, aerial_view_release);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_choose_layout, aerial_view_choose_layout);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_background, aerial_view_load_background);
CIV3_NATIVE(stdcall, civ3::ui::aerial_view_art_key, aerial_view_art_key);
CIV3_NATIVE(stdcall, civ3::ui::aerial_view_building_of_key, aerial_view_building_of_key);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_building_of, aerial_view_building_of);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_city_has, aerial_view_city_has);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_art_of, aerial_view_art_of);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_claim_art, aerial_view_claim_art);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_has_art, aerial_view_has_art);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_delete, aerial_view_delete);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_delete_from_surface, aerial_view_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_paint, aerial_view_paint);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_mouse_move, aerial_view_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_left_up, aerial_view_left_up);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_right_up, aerial_view_right_up);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_command, aerial_view_command);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_key, aerial_view_key);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_open, aerial_view_open);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_set_city, aerial_view_set_city);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_read_site, aerial_view_read_site);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_terrain, aerial_view_load_terrain);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_roads, aerial_view_load_roads);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_buildings, aerial_view_load_buildings);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_harbor_towers, aerial_view_load_harbor_towers);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_walls, aerial_view_load_walls);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_wonders, aerial_view_load_wonders);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_load_cultures, aerial_view_load_cultures);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_pcx_read, aerial_view_pcx_read);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_resolve, aerial_view_resolve);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_terrain, aerial_view_draw_terrain);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_water, aerial_view_draw_water);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_city, aerial_view_draw_city);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_walls_behind, aerial_view_draw_walls_behind);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_walls_front, aerial_view_draw_walls_front);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_landmark, aerial_view_draw_landmark);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_houses, aerial_view_draw_houses);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_roads, aerial_view_draw_roads);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_plan_roads, aerial_view_plan_roads);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_road_to, aerial_view_road_to);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_draw_lot, aerial_view_draw_lot);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_nearest_road, aerial_view_nearest_road);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_route, aerial_view_route);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_lot_drawn, aerial_view_lot_drawn);
