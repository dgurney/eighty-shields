// The map's and its tiles' classes: each class's identity, its original
// vtable, and the methods called through it, each the function its vtable's
// slot holds.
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
#include "civ3/exe_names.h"
#include "civ3/vtable_traps.h"

// tile_base_vtable, 0x00670690
civ3::Vtable civ3::TileBase::class_vtable() const { return CIV3_VTABLE(tile_base_vtable); }
// The slot is a function the animation info's palette shares (method_dword_at_8).
int32_t civ3::TileBase::get_resource() { return resource; }
// The slot is DataIO's size getter, folded with it (DataIO::block_size).
int32_t civ3::TileBase::get_unit() { return unit; }

// tile_vtable, 0x006701c8
civ3::Vtable civ3::Tile::class_vtable() const { return CIV3_VTABLE(tile_vtable); }

// map_base_vtable, 0x006707d0
civ3::Vtable civ3::MapBase::class_vtable() const { return CIV3_VTABLE(map_base_vtable); }
int32_t civ3::MapBase::city_site_value(civ3::GameState&, int32_t, int32_t) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x8, "_purecall"); }
void civ3::MapBase::progress() { civ3::engine::biq_record_destruct(); }
void civ3::MapBase::tile_changed(int32_t a0, int32_t a1) { return civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
void civ3::MapBase::reorder_continents(const int32_t*) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x20, "_purecall"); }
// The slot is the one many classes share that answers no (slot_answers_no).
bool civ3::MapBase::zoomed(civ3::GameState&) { return false; }
civ3::Continent* civ3::MapBase::continent(int32_t) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x84, "_purecall"); }
int32_t civ3::MapBase::continent_count() { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x88, "_purecall"); }
civ3::Continent* civ3::MapBase::add_continent(civ3::GameState&, Continent*) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x18, "_purecall"); }
void civ3::MapBase::clear_continents() { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x1c, "_purecall"); }
uint32_t civ3::MapBase::scenario_record(civ3::GameState&, uint32_t, int32_t, void**) { civ3::detail::vtable_purecall_trap("map_base_vtable", 0x8c, "_purecall"); }

// map_vtable, 0x00670120
civ3::Vtable civ3::Map::class_vtable() const { return CIV3_VTABLE(map_vtable); }
