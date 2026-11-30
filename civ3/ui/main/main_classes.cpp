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
void civ3::MapRenderer::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::map_renderer_delete, void>(static_cast<civ3::Surface*>(this), a0); }
void civ3::MapRenderer::border(int32_t a0, int32_t a1, bool a2, int32_t a3, int32_t a4, Surface* a5, int32_t a6, int32_t a7) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_border, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::camp(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_camp, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
uint8_t civ3::MapRenderer::clean_map() { return civ3::detail::call_slot<&civ3::ui::map_renderer_clean_map, uint8_t>(static_cast<civ3::Surface*>(this)); }
void civ3::MapRenderer::draw_area(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t* a4, int32_t a5, int32_t a6) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_view, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6); }
void civ3::MapRenderer::draw_info_tile(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_info_tile, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::load_images() { return civ3::detail::call_slot<&civ3::ui::map_renderer_load_images, void>(static_cast<civ3::Surface*>(this)); }
void civ3::MapRenderer::draw_screen(int32_t a0, Surface* a1, int32_t* a2) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_screen, void>(static_cast<civ3::Surface*>(this), a0, a1, a2); }
void civ3::MapRenderer::flood_plains(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_flood_plains, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::mine(Surface* a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_mine, void>(static_cast<civ3::Surface*>(this), a0, a1, a2); }
void civ3::MapRenderer::railroads_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_railroads_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::rivers_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_rivers_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::roads_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_roads_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::tiles(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t* a4, int32_t a5, int32_t a6, uint32_t a7) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_tiles, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::toggle_grid() { return civ3::detail::call_slot<&civ3::ui::map_renderer_toggle_grid, void>(static_cast<civ3::Surface*>(this)); }
void civ3::MapRenderer::volcano(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_volcano, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_city_and_victory(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_city_and_victory, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_resources(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_resources, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_irrigation(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_irrigation, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_buildings(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_buildings, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_pollution(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_pollution, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_railroads(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_railroads, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_roads(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_roads, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_airfield(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_airfield, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_city_image(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_city, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_colony(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_colony, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_fortress(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_fortress, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_barricade(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_barricade, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_outpost(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_outpost, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_radar(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_radar, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_victory_point(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_victory_point, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_layer_10000(int32_t a0, int32_t a1, int32_t a2, Surface* a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_layer_10000, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_forests(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_forests, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_territory(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_territory, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_yields(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_grid_outline(Surface* a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_grid, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_range_outline(Surface* a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_range, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_mountains(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_mountains, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_rivers(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_rivers, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_terrain(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_terrain, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_units(int32_t a0, Surface* a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_none, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_fog(int32_t a0, Surface* a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_none, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_tile(int32_t a0, int32_t a1, int32_t a2, Surface* a3, uint32_t a4, int32_t a5, int32_t a6, uint32_t a7) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_tile, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6, a7); }
void civ3::MapRenderer::draw_terrain_images(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5, uint32_t a6) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_terrain_images, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6); }
void civ3::MapRenderer::draw_forests_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_forests_large, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_forests_pines(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_forests_pines, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_forests_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_forests_small, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_hills(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_hills, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_mountains_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_mountains_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5); }
void civ3::MapRenderer::draw_jungles_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_jungles_small, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_jungles_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_jungles_large, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_marsh_small(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_marsh_small, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_marsh_large(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_marsh_large, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_irrigation_picture(int32_t a0, int32_t a1, Surface* a2, int32_t a3, int32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_irrigation_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_polar_icecaps(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_polar_icecaps, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_goody_hut(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_goody_hut, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_pollution_picture(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_pollution_picture, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_craters(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_craters, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_ruins(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_ruins, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_landmark_terrain(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_landmark_terrain, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_flood_plain(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_flood_plain, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_tundra(int32_t a0, Surface* a1, int32_t a2, int32_t a3) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_tundra, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3); }
void civ3::MapRenderer::draw_yields_desert(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_desert, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_yields_plains(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_plains, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_yields_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_grassland, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_yields_shield_grassland(int32_t a0, Surface* a1, int32_t a2, int32_t a3, uint32_t a4) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_yields_shield_grassland, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4); }
void civ3::MapRenderer::draw_resource_icon(int32_t a0, int32_t a1, int32_t a2, int32_t a3, Surface* a4, int32_t a5, int32_t a6) { return civ3::detail::call_slot<&civ3::ui::map_renderer_draw_resource, void>(static_cast<civ3::Surface*>(this), a0, a1, a2, a3, a4, a5, a6); }

// GameMenu: game_menu_vtable, 0x0066dd80, game_menu_part_vtable, 0x0066dd6c
civ3::Vtable civ3::ui::GameMenu::class_vtable() const { return CIV3_VTABLE(game_menu_vtable); }
civ3::Vtable civ3::ui::GameMenu::surface_class() const { return CIV3_VTABLE(game_menu_part_vtable); }
void civ3::ui::GameMenu::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::game_menu_delete, void>(this, a0); }
uint32_t civ3::ui::GameMenu::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::game_menu_key, uint32_t>(this, a0, a1); }
void civ3::ui::GameMenu::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::game_menu_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// TutorialPopup: tutorial_popup_vtable, 0x0066f910, tutorial_popup_part_vtable, 0x0066f8fc
civ3::Vtable civ3::TutorialPopup::class_vtable() const { return CIV3_VTABLE(tutorial_popup_vtable); }
civ3::Vtable civ3::TutorialPopup::surface_class() const { return CIV3_VTABLE(tutorial_popup_part_vtable); }
void civ3::TutorialPopup::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tutorial_popup_delete, void>(this, a0); }
void civ3::TutorialPopup::paint() { return civ3::detail::call_slot<&civ3::ui::tutorial_popup_paint, void>(this); }
void civ3::TutorialPopup::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tutorial_popup_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }
void civ3::TutorialPopup::reset_contents() { return civ3::detail::call_slot<&civ3::ui::tutorial_popup_close, void>(this); }

// MainGui: main_gui_vtable, 0x0066b570, main_gui_part_vtable, 0x0066b558
civ3::Vtable civ3::MainGui::class_vtable() const { return CIV3_VTABLE(main_gui_vtable); }
civ3::Vtable civ3::MainGui::surface_class() const { return CIV3_VTABLE(main_gui_part_vtable); }
void civ3::MainGui::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_gui_delete, void>(this, a0); }
void civ3::MainGui::input_leave(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_drop_hand_cursor, void>(this, a0, a1); }
uint32_t civ3::MainGui::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_gui_button_press, uint32_t>(this, a0); }
void civ3::MainGui::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_mouse_move, void>(this, a0, a1); }
uint32_t civ3::MainGui::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::MainGui::left_button_down(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_left_down, uint32_t>(this, a0, a1); }
void civ3::MainGui::paint() { return civ3::detail::call_slot<&civ3::ui::main_gui_paint, void>(this); }
uint32_t civ3::MainGui::left_released(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_left_released, uint32_t>(this, a0, a1); }
void civ3::MainGui::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_gui_right_up, void>(this, a0, a1); }
void civ3::MainGui::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_gui_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MainScreen: main_screen_vtable, 0x0066b3d8, main_screen_part_vtable, 0x0066b3c4
civ3::Vtable civ3::MainScreen::class_vtable() const { return CIV3_VTABLE(main_screen_vtable); }
civ3::Vtable civ3::MainScreen::surface_class() const { return CIV3_VTABLE(main_screen_part_vtable); }
void civ3::MainScreen::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_screen_delete, void>(this, a0); }
uint32_t civ3::MainScreen::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::main_screen_wheel, uint32_t>(this, a0, a1, a2); }
void civ3::MainScreen::input_key(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_route_key, void>(this, a0, a1); }
void civ3::MainScreen::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_mouse_move, void>(this, a0, a1); }
uint32_t civ3::MainScreen::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::MainScreen::left_button_down(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_left_down, uint32_t>(this, a0, a1); }
uint32_t civ3::MainScreen::left_double_click(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_left_double_click, uint32_t>(this, a0, a1); }
uint32_t civ3::MainScreen::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_key_down, uint32_t>(this, a0, a1); }
void civ3::MainScreen::paint() { return civ3::detail::call_slot<&civ3::ui::main_screen_paint, void>(this); }
uint32_t civ3::MainScreen::left_released(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_left_released, uint32_t>(this, a0, a1); }
void civ3::MainScreen::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::main_screen_right_up, void>(this, a0, a1); }
void civ3::MainScreen::right_down(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::engine_noop_2, void>(this, a0, a1); }
void civ3::MainScreen::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::main_screen_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// TileInfo: tile_info_vtable, 0x0066f5c8, tile_info_part_vtable, 0x0066f5b4
civ3::Vtable civ3::ui::TileInfo::class_vtable() const { return CIV3_VTABLE(tile_info_vtable); }
civ3::Vtable civ3::ui::TileInfo::surface_class() const { return CIV3_VTABLE(tile_info_part_vtable); }
void civ3::ui::TileInfo::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tile_info_delete, void>(this, a0); }
uint32_t civ3::ui::TileInfo::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::ui::TileInfo::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::tile_info_command, uint32_t>(this, a0); }
uint32_t civ3::ui::TileInfo::left_button_down(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::tile_info_click, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::TileInfo::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::tile_info_key_down, uint32_t>(this, a0, a1); }
void civ3::ui::TileInfo::right_down(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::tile_info_click, void>(this, a0, a1); }
void civ3::ui::TileInfo::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tile_info_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// current_unit_holder_vtable, 0x0066b548
civ3::Vtable civ3::CurrentUnitHolder::class_vtable() const { return CIV3_VTABLE(current_unit_holder_vtable); }
void civ3::CurrentUnitHolder::delete_with(uint32_t flags) { civ3::ui::current_unit_holder_delete(this, flags); }
