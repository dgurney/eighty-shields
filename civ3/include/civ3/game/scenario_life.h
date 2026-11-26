// The game's global object's life (civ3/game/scenario_life.cpp): the
// scenario at 0x009c3508, which is the BIQ data with the game's own fields
// after it, the battle and the map. Its static constructor builds it before
// WinMain and gives atexit its destructor; WinMain's run starts the game up,
// plays it and frees the interface's art at its end. The original is a class
// with a base (the BIQ data, 0x0000 to 0x3e2f) and two members (the battle
// and the map), whose constructors and destructors are laid out flat here.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/main_screen.h"

namespace civ3 {

namespace fighter {
// The battle cleared (0x004a0ea0): no units, no animations, no directions,
// and every place -1. It gives it back.
Fighter construct(rc::Cpu& c, Fighter f);
} // namespace fighter

namespace map {
// A worker job's record (0x005e89d0), by the job's index (-1 for none):
// what it adds, takes off and needs of a tile's overlays, and the terrain it
// changes to (Tile::forest for clearing a jungle or a marsh, Tile::any for
// clearing a forest or a jungle's), as biq::WorkerJob::Job numbers the jobs.
// Its callers read nothing of eax, which the original leaves at the index.
void construct_job(rc::Cpu& c, MapJob job, int32_t index);
// The map the tiles' methods ask (globals::tile_map, 0x005ea600). It gives
// the map back.
Map set_tile_map(rc::Cpu& c, Map map);
// The map's base built (0x005f3a80): every world setting 1 and the world's
// size 2, no tiles, regions or resource counts, a 100 by 100 map, a
// civilization distance of 1 and 8 civilizations (each through clamp_int to
// the setup's bounds), the wrap flags 5, no start locations, the worker
// jobs' records, and the tiles' map set to it. It gives it back.
Map construct_base(rc::Cpu& c, Map map);
// The map built (0x005d8990): its base, its DataIO ("WRLD"), its list of
// landmasses empty, its renderer and no landmasses. It gives it back.
Map construct(rc::Cpu& c, Map map);
} // namespace map

namespace scenario {

int32_t static_init(rc::Cpu& c);
void static_destroy(rc::Cpu& c);
// VER#'s title (0x0059b5a0), as strncpy keeps its first 63 bytes.
void set_title(rc::Cpu& c, BiqVersion version, gaddr<const char> title);
// The BIQ data built (0x00593f40): its DataIO ("BIC "), no sections loaded,
// an empty VER# of version 12.8, GAME and RULE built, the scenario's
// temporary files removed, no folder, file, path or rules file, every
// section's array null, and then reset by scenario_set_up. It gives it back.
Scenario construct_base(rc::Cpu& c, Scenario s);
// The global object built (0x004c92d0): the BIQ data, the battle and the
// map, the whole object's vtable and no explosions' palette. It gives it
// back.
Scenario construct(rc::Cpu& c, Scenario s);
// Its destructor (0x004c9500), which only the game's own exit reaches
// (static_destroy, through atexit): the map's renderer, landmasses, DataIO
// and base, then the BIQ data's reset, its temporary files removed, RULE's
// and GAME's ends and its DataIO's.
void destruct(rc::Cpu& c, Scenario s);
// The BIQ data's destructor (0x004c9340), which the destructor inlines: the
// BIQ data's reset, its temporary files removed, RULE's and GAME's ends and
// its DataIO's; and the deleting destructors of the BIQ data (0x004c94c0)
// and of the whole object (0x004c94e0), slot 0 of their vtables.
void base_destruct(rc::Cpu& c, Scenario s);
Scenario base_delete(rc::Cpu& c, Scenario s, uint32_t flags);
Scenario scalar_deleting_destructor(rc::Cpu& c, Scenario s, uint32_t flags);
// The game's run (0x004c9170), WinMain's once the engine is up: the screen's
// size kept, the start-up (scenario_start_up) and, unless it failed, the
// game's loop from `quick_start`; then the interface's art and texts freed,
// the main screen's scroll speed saved, the map emptied and the explosions'
// palette freed.
void run(rc::Cpu& c, Scenario s, int32_t width, int32_t height, int32_t quick_start);
// A section's record by its tag and index (civ3/game/scenario_records.cpp):
// its address to `out` (none past the count or for an index below 0), and
// the section's count (1 for a section of one record, -1 for an unknown
// tag).
int32_t record(rc::Cpu& c, Scenario s, uint32_t tag, int32_t index, gaddr<gaddr<void>> out);
// A start location added at the end of the scenario's, a copy of `from`.
void add_start_location(rc::Cpu& c, Scenario s, gaddr<biq::StartLocation> from);
} // namespace scenario

namespace ui {
// The advisors' pictures and backgrounds released, each screen's rows and
// sprites freed through its slot 0x180 and its cursor refreshed, and the
// form reset (0x0049dad0, the run's).
void advisors_free_art(rc::Cpu& c, AdvisorsForm advisors);
// The main screen's scroll speed written to the preferences' ScrollSpeed
// (0x004e2ae0).
void main_screen_save_scroll_speed(rc::Cpu& c, MainScreen screen);
// The combo boxes' top bars' and buttons' sprites freed (0x0054a540).
void combo_art_free(rc::Cpu& c);
// The improvements' art (an array that operator new[] made, its count
// before it) destroyed and freed, then the units' icons deleted through
// their vector deleting destructor (0x0054ba70).
void interface_art_free(rc::Cpu& c);
// The improvements' art alone (0x0054c5c0).
void improvement_art_free(rc::Cpu& c);
} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::fighter::construct, fighter_construct);
CIV3_NATIVE(thiscall, civ3::map::construct_job, map_job_construct);
CIV3_NATIVE(cdecl, civ3::map::set_tile_map, tile_set_map);
CIV3_NATIVE(thiscall, civ3::map::construct_base, map_base_construct);
CIV3_NATIVE(thiscall, civ3::map::construct, map_construct);
CIV3_NATIVE(thiscall, civ3::scenario::set_title, biq_version_set_title);
CIV3_NATIVE(thiscall, civ3::scenario::construct_base, scenario_base_construct);
CIV3_NATIVE(thiscall, civ3::scenario::construct, scenario_construct);
CIV3_NATIVE(thiscall, civ3::scenario::destruct, scenario_destruct);
CIV3_NATIVE(thiscall, civ3::scenario::base_destruct, scenario_base_destruct);
CIV3_NATIVE(thiscall, civ3::scenario::base_delete, scenario_base_delete);
CIV3_NATIVE(thiscall, civ3::scenario::scalar_deleting_destructor, scenario_delete);
CIV3_NATIVE(thiscall, civ3::scenario::run, scenario_run);
CIV3_NATIVE(thiscall, civ3::ui::advisors_free_art, advisors_free_art);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_save_scroll_speed, main_screen_save_scroll_speed);
CIV3_NATIVE(cdecl, civ3::ui::combo_art_free, combo_art_free);
CIV3_NATIVE(cdecl, civ3::ui::interface_art_free, interface_art_free);
CIV3_NATIVE(cdecl, civ3::ui::improvement_art_free, improvement_art_free);
CIV3_NATIVE(thiscall, civ3::scenario::record, scenario_record);
CIV3_NATIVE(thiscall, civ3::scenario::add_start_location, scenario_add_start_location);

CIV3_NATIVE(cdecl, civ3::scenario::static_init, scenario_static_init);
CIV3_NATIVE(cdecl, civ3::scenario::static_destroy, scenario_static_destroy);
