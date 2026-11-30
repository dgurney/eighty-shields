// The map's and its tiles' classes: each class's identity, its original
// vtable, and the methods called through it, each the function its vtable's
// slot holds.
#include "civ3/game/continents.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_life.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/tile.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// tile_base_vtable, 0x00670690
civ3::Vtable civ3::TileBase::class_vtable() const { return CIV3_VTABLE(tile_base_vtable); }
void civ3::TileBase::clear_rivers(uint8_t a0) { return civ3::tile::clear_rivers(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_art(int32_t a0) { return civ3::tile::set_art(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::add_rivers(uint8_t a0) { return civ3::tile::add_rivers(static_cast<civ3::Tile*>(this), a0); }
int32_t civ3::TileBase::base_terrain() { return civ3::tile::base_terrain(static_cast<civ3::Tile*>(this)); }
int32_t civ3::TileBase::building_owner() { return civ3::tile::base::building_owner(this); }
int32_t civ3::TileBase::city_owner() { return civ3::tile::base::city_owner(this); }
void civ3::TileBase::clear_flags(int32_t a0, uint32_t a1, int32_t a2, int32_t a3) { return civ3::tile::base::clear_flags(this, a0, a1, a2, a3); }
int32_t civ3::TileBase::get_art() { return civ3::tile::get_art(static_cast<civ3::Tile*>(this)); }
uint32_t civ3::TileBase::get_barbarian_tribe() { return static_cast<uint32_t>(civ3::tile::get_barbarian_tribe(static_cast<civ3::Tile*>(this))); }
int16_t civ3::TileBase::get_building() { return civ3::tile::get_building(static_cast<civ3::Tile*>(this)); }
uint32_t civ3::TileBase::get_city() { return static_cast<uint32_t>(civ3::tile::get_city(static_cast<civ3::Tile*>(this))); }
uint32_t civ3::TileBase::get_features() { return civ3::tile::get_features(static_cast<civ3::Tile*>(this)); }
int16_t civ3::TileBase::get_landmass() { return civ3::tile::get_landmass(static_cast<civ3::Tile*>(this)); }
uint32_t civ3::TileBase::get_overlays(uint32_t a0) { return civ3::tile::base::get_overlays(this, a0); }
// The slot is a function the animation info's palette shares (method_dword_at_8).
int32_t civ3::TileBase::get_resource() { return resource; }
uint8_t civ3::TileBase::get_rivers() { return civ3::tile::get_rivers(static_cast<civ3::Tile*>(this)); }
uint8_t civ3::TileBase::get_territory() { return civ3::tile::get_territory(static_cast<civ3::Tile*>(this)); }
// The slot is DataIO's size getter, folded with it (dataio_size).
int32_t civ3::TileBase::get_unit() { return unit; }
int32_t civ3::TileBase::get_unknown_24() { return civ3::tile::get_unknown_24(static_cast<civ3::Tile*>(this)); }
int32_t civ3::TileBase::get_unknown_34() { return civ3::tile::get_unknown_34(static_cast<civ3::Tile*>(this)); }
int16_t civ3::TileBase::get_victory_location() { return civ3::tile::get_victory_location(static_cast<civ3::Tile*>(this)); }
uint8_t civ3::TileBase::has_airfield(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_airfield(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_building() { return static_cast<uint8_t>(civ3::tile::has_building(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::has_camp(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_camp(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_feature_15() { return static_cast<uint8_t>(civ3::tile::has_feature_15(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::has_feature_16() { return static_cast<uint8_t>(civ3::tile::has_feature_16(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::has_feature_19() { return static_cast<uint8_t>(civ3::tile::has_feature_19(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::has_fortress(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_fortress(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_goody_hut(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_goody_hut(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_irrigation(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_irrigation(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_mine(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_mine(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_pollution_or_craters(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_pollution_or_craters(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_radar(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_radar(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_railroad(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::base::has_railroad(this, a0)); }
uint8_t civ3::TileBase::has_river() { return static_cast<uint8_t>(civ3::tile::has_river(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::has_outpost(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_outpost(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_barricade(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_barricade(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_craters(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_craters(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_pollution(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_pollution(static_cast<civ3::Tile*>(this), a0)); }
uint8_t civ3::TileBase::has_road(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::base::has_road(this, a0)); }
uint8_t civ3::TileBase::has_victory_location() { return static_cast<uint8_t>(civ3::tile::has_victory_location(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::is_chokepoint() { return static_cast<uint8_t>(civ3::tile::is_chokepoint(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::is_hills_or_mountains() { return static_cast<uint8_t>(civ3::tile::is_hills_or_mountains(static_cast<civ3::Tile*>(this))); }
uint32_t civ3::TileBase::is_landmark() { return static_cast<uint32_t>(civ3::tile::is_landmark(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::is_pine_forest() { return static_cast<uint8_t>(civ3::tile::is_pine_forest(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::is_snowcapped() { return static_cast<uint8_t>(civ3::tile::is_snowcapped(static_cast<civ3::Tile*>(this))); }
uint8_t civ3::TileBase::is_water() { return static_cast<uint8_t>(civ3::tile::is_water(static_cast<civ3::Tile*>(this))); }
void civ3::TileBase::remove_river() { return civ3::tile::remove_river(static_cast<civ3::Tile*>(this)); }
void civ3::TileBase::reset(int32_t a0) { return civ3::tile::base::reset(this, a0); }
civ3::Tile* civ3::TileBase::scalar_deleting_destructor(uint32_t a0) { return static_cast<civ3::Tile*>(civ3::tile::base::scalar_deleting_destructor(this, a0)); }
void civ3::TileBase::set_barbarian_tribe(int16_t a0) { return civ3::tile::set_barbarian_tribe(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_building(int16_t a0) { return civ3::tile::set_building(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_city(int16_t a0) { return civ3::tile::set_city(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_flags(int32_t a0, uint32_t a1, int32_t a2, int32_t a3) { return civ3::tile::base::set_flags(this, a0, a1, a2, a3); }
void civ3::TileBase::set_land_base(int32_t a0) { return civ3::tile::set_land_base(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_landmark(bool a0) { return civ3::tile::set_landmark(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_landmass(int16_t a0) { return civ3::tile::set_landmass(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_resource(int32_t a0) { return civ3::tile::base::set_resource(this, a0); }
void civ3::TileBase::set_stage(int32_t a0) { return civ3::tile::set_stage(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_terrain(int32_t a0) { return civ3::tile::set_terrain(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_terrain_at(int32_t a0, int32_t a1, int32_t a2) { return civ3::tile::base::set_terrain_at(this, a0, a1, a2); }
void civ3::TileBase::set_territory(uint8_t a0) { return civ3::tile::set_territory(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_unit(int32_t a0) { return civ3::tile::set_unit(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_unknown_24(int32_t a0) { return civ3::tile::set_unknown_24(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_unknown_34(int32_t a0) { return civ3::tile::set_unknown_34(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_victory_location(int16_t a0) { return civ3::tile::set_victory_location(static_cast<civ3::Tile*>(this), a0); }
void civ3::TileBase::set_water_base(int32_t a0) { return civ3::tile::set_water_base(static_cast<civ3::Tile*>(this), a0); }
uint32_t civ3::TileBase::terrain_flags() { return civ3::tile::terrain_flags(static_cast<civ3::Tile*>(this)); }
int32_t civ3::TileBase::terrain_rule_70() { return civ3::tile::terrain_rule_70(static_cast<civ3::Tile*>(this)); }
int32_t civ3::TileBase::terrain_rule_74() { return civ3::tile::terrain_rule_74(static_cast<civ3::Tile*>(this)); }
int32_t civ3::TileBase::terrain_type() { return civ3::tile::terrain_type(static_cast<civ3::Tile*>(this)); }
void civ3::TileBase::upgrade(bool a0) { return civ3::tile::upgrade(static_cast<civ3::Tile*>(this), a0); }

// tile_vtable, 0x006701c8
civ3::Vtable civ3::Tile::class_vtable() const { return CIV3_VTABLE(tile_vtable); }
int32_t civ3::Tile::building_owner() { return civ3::tile::building_owner(this); }
int32_t civ3::Tile::city_owner() { return civ3::tile::city_owner(this); }
void civ3::Tile::clear_flags(int32_t a0, uint32_t a1, int32_t a2, int32_t a3) { return civ3::tile::clear_flags(this, a0, a1, a2, a3); }
uint32_t civ3::Tile::get_overlays(uint32_t a0) { return civ3::tile::get_overlays(this, a0); }
uint8_t civ3::Tile::has_railroad(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_railroad(this, a0)); }
uint8_t civ3::Tile::has_road(uint32_t a0) { return static_cast<uint8_t>(civ3::tile::has_road(this, a0)); }
void civ3::Tile::reset(int32_t a0) { return civ3::tile::reset(this, a0); }
civ3::Tile* civ3::Tile::scalar_deleting_destructor(uint32_t a0) { return civ3::tile::scalar_deleting_destructor(this, a0); }
void civ3::Tile::set_flags(int32_t a0, uint32_t a1, int32_t a2, int32_t a3) { return civ3::tile::set_flags(this, a0, a1, a2, a3); }
void civ3::Tile::set_resource(int32_t a0) { return civ3::tile::set_resource(this, a0); }
void civ3::Tile::set_terrain_at(int32_t a0, int32_t a1, int32_t a2) { return civ3::tile::set_terrain_at(this, a0, a1, a2); }

// map_base_vtable, 0x006707d0
civ3::Vtable civ3::MapBase::class_vtable() const { return CIV3_VTABLE(map_base_vtable); }
int32_t civ3::MapBase::city_site_value(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x8, "_purecall"); }
uint8_t civ3::MapBase::resource_site_ok(int32_t a0, int32_t a1, int32_t a2, uint8_t a3) { return static_cast<uint8_t>(civ3::map::resource_site_ok(static_cast<civ3::Map*>(this), a0, a1, a2, a3)); }
uint8_t civ3::MapBase::hut_site_ok(int32_t a0, int32_t a1) { return static_cast<uint8_t>(civ3::map::hut_site_ok(static_cast<civ3::Map*>(this), a0, a1)); }
void civ3::MapBase::progress() { civ3::engine::biq_record_destruct(); }
void civ3::MapBase::tile_changed(int32_t a0, int32_t a1) { return civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
uint8_t civ3::MapBase::make_tiles(Tile** a0) { return static_cast<uint8_t>(civ3::map::base_make_tiles(static_cast<civ3::Map*>(this), a0)); }
void civ3::MapBase::reset_terrain(int32_t a0, bool a1) { return civ3::map::reset_terrain(static_cast<civ3::Map*>(this), a0, a1); }
void civ3::MapBase::reorder_continents(const int32_t*) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x20, "_purecall"); }
// The slot is the one many classes share that answers no (slot_answers_no).
bool civ3::MapBase::zoomed() { return false; }
civ3::Tile* civ3::MapBase::tile_xy(int32_t a0, int32_t a1) { return civ3::map::tile_xy(static_cast<civ3::Map*>(this), a0, a1); }
civ3::Tile* civ3::MapBase::tile_unchecked(int32_t a0) { return civ3::map::tile_unchecked(static_cast<civ3::Map*>(this), a0); }
civ3::Continent* civ3::MapBase::continent(int32_t) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x84, "_purecall"); }
int32_t civ3::MapBase::continent_count() { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x88, "_purecall"); }
civ3::Continent* civ3::MapBase::add_continent(Continent*) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x18, "_purecall"); }
uint32_t civ3::MapBase::allocate_tiles_for_size() { return civ3::map::allocate_tiles_for_size(static_cast<civ3::Map*>(this)); }
uint32_t civ3::MapBase::allocate_tiles(uint32_t a0) { return static_cast<uint32_t>(civ3::map::allocate_tiles(static_cast<civ3::Map*>(this), a0)); }
void civ3::MapBase::clear_continents() { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x1c, "_purecall"); }
int32_t civ3::MapBase::colony_block(Tile* a0, int32_t a1, bool a2) { return civ3::map::colony_block(static_cast<civ3::Map*>(this), a0, a1, a2); }
void civ3::MapBase::find_landmasses() { return civ3::map::find_landmasses(static_cast<civ3::Map*>(this)); }
void civ3::MapBase::finish_sorted_continents() { return civ3::map::sort_continents(static_cast<civ3::Map*>(this)); }
void civ3::MapBase::fix_terrain() { return civ3::map::fix_terrain(static_cast<civ3::Map*>(this)); }
void civ3::MapBase::free_tiles() { return civ3::map::free_tiles(static_cast<civ3::Map*>(this)); }
uint8_t civ3::MapBase::has_fresh_water(int32_t a0, int32_t a1) { return static_cast<uint8_t>(civ3::map::has_fresh_water(static_cast<civ3::Map*>(this), a0, a1)); }
uint8_t civ3::MapBase::lake_within(int32_t a0, int32_t a1, int32_t a2) { return static_cast<uint8_t>(civ3::map::lake_within(static_cast<civ3::Map*>(this), a0, a1, a2)); }
int32_t civ3::MapBase::neighbor_index(int32_t a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4) { return civ3::map::neighbor_index(static_cast<civ3::Map*>(this), a0, a1, a2, a3, a4); }
uint8_t civ3::MapBase::prepare_generation() { return civ3::map::base_prepare_generation(static_cast<civ3::Map*>(this)); }
uint32_t civ3::MapBase::scenario_record(uint32_t, int32_t, void**) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x8c, "_purecall"); }

// map_vtable, 0x00670120
civ3::Vtable civ3::Map::class_vtable() const { return CIV3_VTABLE(map_vtable); }
int32_t civ3::Map::city_site_value(int32_t a0, int32_t a1) { return civ3::map::city_site_value(this, a0, a1); }
void civ3::Map::progress() { civ3::map::progress_step(this); }
uint8_t civ3::Map::make_tiles(Tile** a0) { return static_cast<uint8_t>(civ3::map::make_tiles(this, a0)); }
void civ3::Map::reorder_continents(const int32_t* a0) { return civ3::map::reorder_continents(this, const_cast<int32_t*>(a0)); }
bool civ3::Map::zoomed() { return (static_cast<uint8_t>(civ3::map::zoomed(this)) != 0); }
civ3::Continent* civ3::Map::continent(int32_t a0) { return civ3::map::continent_at(this, a0); }
int32_t civ3::Map::continent_count() { return civ3::map::continent_count_of(this); }
civ3::Continent* civ3::Map::add_continent(Continent* a0) { return civ3::map::add_continent(this, a0); }
void civ3::Map::clear_continents() { return civ3::map::clear_continents(this); }
void civ3::Map::finish_sorted_continents() { return civ3::map::finish_sorted_continents(this); }
uint8_t civ3::Map::prepare_generation() { return civ3::map::prepare_generation(this); }
uint32_t civ3::Map::scenario_record(uint32_t a0, int32_t a1, void** a2) { return civ3::map::scenario_record_of(this, a0, a1, a2); }
