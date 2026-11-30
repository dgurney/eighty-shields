// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/new_game.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_gui.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/tutorial_popup.h"

// MapRenderer: map_renderer_vtable, 0x0066a508
civ3::Vtable civ3::MapRenderer::surface_class() const { return CIV3_VTABLE(map_renderer_vtable); }
void civ3::MapRenderer::delete_owned(uint32_t a0) { civ3::ui::map_renderer_delete(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0); }
void civ3::MapRenderer::border(int32_t a0, int32_t a1, bool a2, int32_t a3, int32_t a4, Surface* a5, int32_t a6, int32_t a7) { return civ3::ui::map_renderer_draw_border(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::camp(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_camp(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
uint8_t civ3::MapRenderer::clean_map() { return static_cast<uint8_t>(civ3::ui::map_renderer_clean_map(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)))); }
void civ3::MapRenderer::draw_area(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t* a4, int32_t a5, int32_t a6) { return civ3::ui::map_renderer_draw_view(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, a6); }
void civ3::MapRenderer::draw_info_tile(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_info_tile(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::load_images() { return civ3::ui::map_renderer_load_images(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this))); }
void civ3::MapRenderer::draw_screen(int32_t a0, Surface* a1, int32_t* a2) { return civ3::ui::map_renderer_draw_screen(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2); }
void civ3::MapRenderer::flood_plains(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_flood_plains(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::mine(Surface* a0, int32_t a1, int32_t a2) { return civ3::ui::map_renderer_draw_mine(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2); }
void civ3::MapRenderer::railroads_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_railroads_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::rivers_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_rivers_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::roads_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_roads_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::tiles(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t* a4, int32_t a5, int32_t a6, uint32_t a7) { return civ3::ui::map_renderer_draw_tiles(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::toggle_grid() { return civ3::ui::map_renderer_toggle_grid(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this))); }
void civ3::MapRenderer::volcano(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_volcano(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_city_and_victory(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_city_and_victory(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_resources(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_resources(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_irrigation(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_irrigation(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_buildings(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_buildings(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_pollution(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_pollution(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_railroads(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_railroads(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_roads(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_roads(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_airfield(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_airfield(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_city_image(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_city(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_colony(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_colony(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_fortress(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_fortress(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_barricade(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_barricade(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_outpost(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_outpost(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_radar(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_radar(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_victory_point(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_victory_point(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_layer_10000(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_layer_10000(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, static_cast<int32_t>(reinterpret_cast<uintptr_t>(a3)), a4, a5); }
void civ3::MapRenderer::draw_forests(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_forests(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_territory(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_territory(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_yields(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_yields(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_grid_outline(Surface* a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_grid(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_range_outline(Surface* a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_range(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_mountains(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_mountains(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_rivers(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_rivers(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_terrain(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_terrain(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_units(int32_t a0, Surface* a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_none(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, static_cast<int32_t>(reinterpret_cast<uintptr_t>(a1)), a2, a3, a4, a5); }
void civ3::MapRenderer::draw_fog(int32_t a0, Surface* a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5) { return civ3::ui::map_renderer_draw_none(this, a0, static_cast<int32_t>(reinterpret_cast<uintptr_t>(a1)), a2, a3, a4, a5); }
void civ3::MapRenderer::draw_tile(int32_t a0, int32_t a1, int32_t a2, Surface* a3, uint32_t a4, int32_t a5, int32_t a6, uint32_t a7) { return civ3::ui::map_renderer_draw_tile(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::draw_terrain_images(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5, uint32_t a6) { return civ3::ui::map_renderer_draw_terrain_images(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, (static_cast<uint8_t>(a6) != 0)); }
void civ3::MapRenderer::draw_forests_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_forests_large(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_forests_pines(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_forests_pines(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_forests_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_forests_small(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_hills(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_hills(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_mountains_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::ui::map_renderer_draw_mountains_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, (static_cast<uint8_t>(a5) != 0)); }
void civ3::MapRenderer::draw_jungles_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_jungles_small(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_jungles_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_jungles_large(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_marsh_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_marsh_small(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_marsh_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_marsh_large(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_irrigation_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::ui::map_renderer_draw_irrigation_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_polar_icecaps(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_polar_icecaps(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_goody_hut(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_goody_hut(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_pollution_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_pollution_picture(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_craters(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_craters(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_ruins(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_ruins(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_landmark_terrain(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_landmark_terrain(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_flood_plain(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_yields_flood_plain(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_tundra(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::ui::map_renderer_draw_yields_tundra(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_desert(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::ui::map_renderer_draw_yields_desert(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_plains(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::ui::map_renderer_draw_yields_plains(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::ui::map_renderer_draw_yields_grassland(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_yields_shield_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::ui::map_renderer_draw_yields_shield_grassland(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, static_cast<int32_t>(a4)); }
void civ3::MapRenderer::draw_resource_icon(int32_t a0, int32_t a1, int32_t a2, int32_t a3, Surface* a4, int32_t a5, int32_t a6) { return civ3::ui::map_renderer_draw_resource(static_cast<civ3::MapRenderer*>(static_cast<civ3::Surface*>(this)), a0, a1, a2, a3, a4, a5, a6); }

// GameMenu: game_menu_vtable, 0x0066dd80, game_menu_part_vtable, 0x0066dd6c
civ3::Vtable civ3::ui::GameMenu::class_vtable() const { return CIV3_VTABLE(game_menu_vtable); }
civ3::Vtable civ3::ui::GameMenu::surface_class() const { return CIV3_VTABLE(game_menu_part_vtable); }
void civ3::ui::GameMenu::delete_instance(uint32_t a0) { civ3::ui::game_menu_delete(static_cast<civ3::GamePopup*>(this), a0); }
uint32_t civ3::ui::GameMenu::key_down(uint32_t a0, int32_t a1) { return civ3::ui::game_menu_key(this, a0, static_cast<uint32_t>(a1)); }
void civ3::ui::GameMenu::delete_owned(uint32_t a0) { civ3::ui::game_menu_part_delete(static_cast<civ3::Surface*>(this), a0); }

// TutorialPopup: tutorial_popup_vtable, 0x0066f910, tutorial_popup_part_vtable, 0x0066f8fc
civ3::Vtable civ3::TutorialPopup::class_vtable() const { return CIV3_VTABLE(tutorial_popup_vtable); }
civ3::Vtable civ3::TutorialPopup::surface_class() const { return CIV3_VTABLE(tutorial_popup_part_vtable); }
void civ3::TutorialPopup::delete_instance(uint32_t a0) { civ3::ui::tutorial_popup_delete(static_cast<civ3::GamePopup*>(this), a0); }
void civ3::TutorialPopup::paint() { return civ3::ui::tutorial_popup_paint(static_cast<civ3::Popup*>(this)); }
void civ3::TutorialPopup::delete_owned(uint32_t a0) { civ3::ui::tutorial_popup_part_delete(static_cast<civ3::Surface*>(this), a0); }
void civ3::TutorialPopup::reset_contents() { return civ3::ui::tutorial_popup_close(static_cast<civ3::Window*>(this)); }

// MainGui: main_gui_vtable, 0x0066b570, main_gui_part_vtable, 0x0066b558
civ3::Vtable civ3::MainGui::class_vtable() const { return CIV3_VTABLE(main_gui_vtable); }
civ3::Vtable civ3::MainGui::surface_class() const { return CIV3_VTABLE(main_gui_part_vtable); }
void civ3::MainGui::delete_instance(uint32_t a0) { civ3::ui::main_gui_delete(this, a0); }
void civ3::MainGui::input_leave(int32_t a0, int32_t a1) { return civ3::ui::main_gui_drop_hand_cursor(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::MainGui::invoke_button(int32_t a0) { civ3::ui::main_gui_button_press(this, a0); return 0; }
void civ3::MainGui::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::main_gui_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::MainGui::left_button_up(int32_t a0, int32_t a1) { civ3::ui::main_gui_left_up(this, a0, a1); return 0; }
uint32_t civ3::MainGui::left_button_down(int32_t a0, int32_t a1) { civ3::ui::main_gui_left_down(this, a0, a1); return 0; }
void civ3::MainGui::paint() { return civ3::ui::main_gui_paint(this); }
uint32_t civ3::MainGui::left_released(int32_t a0, int32_t a1) { civ3::ui::main_gui_left_released(this, a0, a1); return 0; }
void civ3::MainGui::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::main_gui_right_up(this, a0, a1); }
void civ3::MainGui::delete_owned(uint32_t a0) { civ3::ui::main_gui_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// MainScreen: main_screen_vtable, 0x0066b3d8, main_screen_part_vtable, 0x0066b3c4
civ3::Vtable civ3::MainScreen::class_vtable() const { return CIV3_VTABLE(main_screen_vtable); }
civ3::Vtable civ3::MainScreen::surface_class() const { return CIV3_VTABLE(main_screen_part_vtable); }
void civ3::MainScreen::delete_instance(uint32_t a0) { civ3::ui::main_screen_delete(this, a0); }
uint32_t civ3::MainScreen::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::main_screen_wheel(this, a0, a1, a2); return 0; }
void civ3::MainScreen::input_key(uint32_t a0, uint32_t a1) { return civ3::ui::main_screen_route_key(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::MainScreen::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::main_screen_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::MainScreen::left_button_up(int32_t a0, int32_t a1) { civ3::ui::main_screen_left_up(this, a0, a1); return 0; }
uint32_t civ3::MainScreen::left_button_down(int32_t a0, int32_t a1) { civ3::ui::main_screen_left_down(this, a0, a1); return 0; }
uint32_t civ3::MainScreen::left_double_click(int32_t a0, int32_t a1) { civ3::ui::main_screen_left_double_click(this, a0, a1); return 0; }
uint32_t civ3::MainScreen::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::main_screen_key_down(this, static_cast<int32_t>(a0), a1)); }
void civ3::MainScreen::paint() { return civ3::ui::main_screen_paint(this); }
uint32_t civ3::MainScreen::left_released(int32_t a0, int32_t a1) { civ3::ui::main_screen_left_released(this, a0, a1); return 0; }
void civ3::MainScreen::right_up(uint32_t a0, uint32_t a1) { return civ3::ui::main_screen_right_up(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::MainScreen::right_down(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), a0, a1); }
void civ3::MainScreen::delete_owned(uint32_t a0) { civ3::ui::main_screen_part_delete(static_cast<civ3::Surface*>(this), a0); }

// TileInfo: tile_info_vtable, 0x0066f5c8, tile_info_part_vtable, 0x0066f5b4
civ3::Vtable civ3::ui::TileInfo::class_vtable() const { return CIV3_VTABLE(tile_info_vtable); }
civ3::Vtable civ3::ui::TileInfo::surface_class() const { return CIV3_VTABLE(tile_info_part_vtable); }
void civ3::ui::TileInfo::delete_instance(uint32_t a0) { civ3::ui::tile_info_delete(this, a0); }
uint32_t civ3::ui::TileInfo::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::TileInfo::invoke_button(int32_t a0) { return civ3::ui::tile_info_command(this, a0); }
uint32_t civ3::ui::TileInfo::left_button_down(int32_t a0, int32_t a1) { civ3::ui::tile_info_click(this, a0, a1); return 0; }
uint32_t civ3::ui::TileInfo::key_down(uint32_t a0, int32_t a1) { return civ3::ui::tile_info_key_down(this, a0, static_cast<uint32_t>(a1)); }
void civ3::ui::TileInfo::right_down(uint32_t a0, uint32_t a1) { return civ3::ui::tile_info_click(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::TileInfo::delete_owned(uint32_t a0) { civ3::ui::tile_info_delete_from_surface(static_cast<civ3::Surface*>(this), a0); }

// current_unit_holder_vtable, 0x0066b548
civ3::Vtable civ3::CurrentUnitHolder::class_vtable() const { return CIV3_VTABLE(current_unit_holder_vtable); }
void civ3::CurrentUnitHolder::delete_with(uint32_t flags) { civ3::ui::current_unit_holder_delete(this, flags); }
