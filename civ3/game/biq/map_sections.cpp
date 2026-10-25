// The readers of the map's sections, WCHR, WMAP, TILE and CONT
// (civ3/include/civ3/game/biq/section_readers.h, docs/re/bic.md, "Loading and
// writing"), which the loader calls for a scenario with a map. They read into
// the game's map, whatever scenario the loader reads into, as the originals
// do, and give each record to its reader, which is the map's, a tile's or a
// landmass's and stays recompiled. The code is the same in both releases but
// for the test of TILE's version, which differs for a NaN only.
//
// Each reads the tag and the count with `fread(&x, 4, 1, file)` into the
// original's frame or its argument's slot, and calls below them.

#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/map.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_RECOMPILED(world_characteristics_read);
CIV3_RECOMPILED(world_map_reset);
CIV3_RECOMPILED(world_map_read);
CIV3_RECOMPILED(map_allocate_tiles);
CIV3_RECOMPILED(tile_read_biq);
CIV3_RECOMPILED(continent_construct);
CIV3_RECOMPILED(continent_reset);
CIV3_RECOMPILED(continent_read);
CIV3_RECOMPILED(map_clear_continents);
CIV3_RECOMPILED(map_add_continent);
CIV3_RECOMPILED(map_finish_continents);

namespace {

using civ3::Continent;
using civ3::Map;
using civ3::Scenario;
using civ3::Tile;
using rc::Cpu;

// The tag and the count, the second into `count_at`, from `depth` below the
// entry.
void read_header(Cpu& c, uint32_t depth, uint32_t file, uint32_t tag_at, uint32_t count_at) {
	civ3::direct_at<civ3::crt::fread>(c, depth, tag_at, 4u, 1u, file);
	civ3::direct_at<civ3::crt::fread>(c, depth, count_at, 4u, 1u, file);
}

// The version before which a tile's record is of the older format, which
// its reader is told.
constexpr float tile_format_below = 12.0f;

} // namespace

// WCHR: the world's settings reset to 1 and its size to 2 (a standard world
// [guess]), then the record read into them.
void civ3::biq::read_world_characteristics(Cpu& c, Scenario, gaddr<CrtFile> file) {
	// The tag goes to the argument's slot, the count to the frame.
	constexpr uint32_t depth = 4;
	read_header(c, depth, file.addr, c.esp + 4, c.esp - depth);
	const Map map = the_map(c);
	for (const Field<int32_t>& f : {map.aridity(), map.final_aridity(), map.chosen_barbarian_activity(),
	                               map.barbarian_activity(), map.landmass(), map.final_landmass(),
	                               map.ocean_coverage(), map.final_ocean_coverage(), map.temperature(),
	                               map.final_temperature(), map.age(), map.final_age()})
		f.set(1);
	map.world_size() = 2;
	method_at(c, depth, civ3_world_characteristics_read, map.aridity().addr, {file.addr});
}

// WMAP: the map's size, wrapping and the rest of the record reset, then read.
void civ3::biq::read_world_map(Cpu& c, Scenario, gaddr<CrtFile> file) {
	// As WCHR's.
	constexpr uint32_t depth = 4;
	read_header(c, depth, file.addr, c.esp + 4, c.esp - depth);
	const Map map = the_map(c);
	method_at(c, depth, civ3_world_map_reset, map.addr);
	method_at(c, depth, civ3_world_map_read, map.addr, {file.addr});
}

// TILE: the map's tiles allocated for the count, then each of the map's tiles
// (as many as the allocation leaves) reset to stage 0 and its record read,
// with the scenario's old format and whether its version is below 12.00, and
// then emptied of a city, a building, a unit and a territory, which the
// scenario's other sections give it.
void civ3::biq::read_tiles(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	// The tag goes to the frame, the count to the argument's slot.
	constexpr uint32_t depth = 0x14;
	const uint32_t count = c.esp + 4;
	read_header(c, depth, file.addr, c.esp - depth, count);
	const Map map = the_map(c);
	method_at(c, depth, civ3_map_allocate_tiles, map.addr, {rc::rd32(c.mem, count)});
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct_at<map::tile>(c, depth, map, i);
		virtual_at(c, depth, t.addr, Tile::set_stage, {0});
		uint32_t eax = 0;
		const bool old_version = Version(c, s).unrounded_below(eax, tile_format_below);
		method_at(c, depth, civ3_tile_read_biq, t.addr, {file.addr, s.old_format(), old_version});
		virtual_at(c, depth, t.addr, Tile::set_city, {0xffffffff});
		virtual_at(c, depth, t.addr, Tile::set_building, {0xffffffff});
		virtual_at(c, depth, t.addr, Tile::set_unit, {0xffffffff});
		virtual_at(c, depth, t.addr, Tile::set_territory, {0});
	}
}

// CONT: the map's landmasses cleared (but its unknown_150, which the clear
// sets to -1, kept), then each record reset, read into a local
// landmass and added to the map, and the map told that they are all there.
// The local one is destroyed as its DataIO.
void civ3::biq::read_continents(Cpu& c, Scenario, gaddr<CrtFile> file) {
	// The local landmass, the tag and the count are in the frame, and the
	// calls below them.
	constexpr uint32_t depth = 0x3c;
	const Continent local(c, c.esp - 0x34);
	const uint32_t count = c.esp - depth;
	method_at(c, depth, civ3_continent_construct, local.addr);
	read_header(c, depth, file.addr, c.esp - 0x38, count);
	const Map map = the_map(c);
	const int32_t kept = map.unknown_150();
	method_at(c, depth, civ3_map_clear_continents, map.addr);
	map.unknown_150() = kept;
	for (int32_t i = 0; i < static_cast<int32_t>(rc::rd32(c.mem, count)); ++i) {
		method_at(c, depth, civ3_continent_reset, local.addr, {0});
		method_at(c, depth, civ3_continent_read, local.addr, {file.addr});
		method_at(c, depth, civ3_map_add_continent, map.addr, {local.addr});
	}
	method_at(c, depth, civ3_map_finish_continents, map.addr);
	local.item_vtable() = globals::list_item_vtable;
	method_at(c, depth, civ3_dataio_destruct, local.addr);
}

CIV3_ADAPTER(scenario_read_world_characteristics, civ3::biq::read_world_characteristics);
CIV3_ADAPTER(scenario_read_world_map, civ3::biq::read_world_map);
CIV3_ADAPTER(scenario_read_tiles, civ3::biq::read_tiles);
CIV3_ADAPTER(scenario_read_continents, civ3::biq::read_continents);
