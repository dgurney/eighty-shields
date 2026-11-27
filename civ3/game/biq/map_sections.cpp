// The readers of the map's sections, WCHR, WMAP, TILE and CONT
// (civ3/include/civ3/game/biq/section_readers.h), which the loader calls for
// a scenario with a map. They read into the game's map, whatever scenario the
// loader reads into, as the originals do, and give each record to its reader,
// which is the map's, a tile's or a landmass's.
//
// Each reads the tag and the count with `fread(&x, 4, 1, file)` into the
// original's frame or its argument's slot, and calls below them.

#include "civ3/guest/frame.h"
#include "civ3/game/biq/map_records.h"
#include "civ3/game/continents.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/map_slots.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"


namespace {

using civ3::Continent;
using civ3::Map;
using civ3::Local;
using civ3::Scenario;
using civ3::Tile;
using rc::Cpu;

// The tag and the count, the second into `count_at`, from `depth` below the
// entry.
void read_header(Cpu& c, uint32_t depth, civ3::gaddr<civ3::CrtFile> file, Local<uint32_t> tag, Local<uint32_t> count) {
	civ3::direct_at<civ3::crt::fread>(c, depth, tag.ptr(), 4u, 1u, file);
	civ3::direct_at<civ3::crt::fread>(c, depth, count.ptr(), 4u, 1u, file);
}

// The version before which a tile's record is of the older format, which
// its reader is told.
constexpr float tile_format_below = 12.0f;

} // namespace

// WCHR: the world's settings reset to 1 and its size to 2 (a standard world
// [guess]), then the record read into them.
void civ3::biq::read_world_characteristics(Cpu& c, Scenario, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	civ3::storage_t<uint32_t> result_value{};
	// The tag goes to the argument's slot, the count to the frame.
	constexpr uint32_t depth = 4;

	read_header(c, depth, file, civ3::local_view<uint32_t>(result_storage), civ3::local_view<uint32_t>(result_value));
	const WorldCharacteristics w = the_map(c).world();
	for (const Field<int32_t>& f : {w.aridity(), w.final_aridity(), w.chosen_barbarian_activity(),
	                               w.barbarian_activity(), w.landmass(), w.final_landmass(), w.ocean_coverage(),
	                               w.final_ocean_coverage(), w.temperature(), w.final_temperature(), w.age(),
	                               w.final_age()})
		f.set(1);
	w.world_size() = 2;
	civ3::direct_at<civ3::biq::world_characteristics::read>(c, depth, w, file);
}

// WMAP: the map's size, wrapping and the rest of the record reset, then read.
void civ3::biq::read_world_map(Cpu& c, Scenario, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	civ3::storage_t<uint32_t> result_value{};
	// As WCHR's.
	constexpr uint32_t depth = 4;

	read_header(c, depth, file, civ3::local_view<uint32_t>(result_storage), civ3::local_view<uint32_t>(result_value));
	const Map map = the_map(c);
	civ3::direct_at<civ3::biq::world_map::reset>(c, depth, map);
	civ3::direct_at<civ3::biq::world_map::read>(c, depth, map, file);
}

// TILE: the map's tiles allocated for the count, then each of the map's tiles
// (as many as the allocation leaves) reset to stage 0 and its record read,
// with the scenario's old format and whether its version is below 12.00, and
// then emptied of a city, a building, a unit and a territory, which the
// scenario's other sections give it.
void civ3::biq::read_tiles(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> count_storage{};
	civ3::storage_t<uint32_t> result_storage{};
	// The tag goes to the frame, the count to the argument's slot.
	constexpr uint32_t depth = 0x14;

	const Local<uint32_t> count = civ3::local_view<uint32_t>(count_storage);
	read_header(c, depth, file, civ3::local_view<uint32_t>(result_storage), count);
	const Map map = the_map(c);
	civ3::direct_at<civ3::map::allocate_tiles>(c, depth, map, count.get());
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct_at<map::tile>(c, depth, map, i);
		t.set_stage_at(c, depth, 0);
		const bool old_version = Version(s).unrounded_below(tile_format_below);
		direct_at<tile::read>(c, depth, t, file, s.old_format().get(), old_version);
		t.set_city_at(c, depth, -1);
		t.set_building_at(c, depth, -1);
		t.set_unit_at(c, depth, -1);
		t.set_territory_at(c, depth, 0);
	}
}

// CONT: the map's landmasses cleared (but its largest_sea, which the clear
// sets to -1, kept), then each record reset, read into a local
// landmass and added to the map, and the map told that they are all there.
// The local one is destroyed as its DataIO.
void civ3::biq::read_continents(Cpu& c, Scenario, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> result_storage{};
	// The local landmass, the tag and the count are in the frame, and the
	// calls below them.
	constexpr uint32_t depth = 0x3c;

	civ3::storage_t<Continent> local_storage{};
	const Continent local = civ3::local_view<Continent>(local_storage);
	civ3::storage_t<uint32_t> count_storage{};
	const Local<uint32_t> count = civ3::local_view<uint32_t>(count_storage);
	civ3::direct_at<civ3::continent::construct>(c, depth, local);
	read_header(c, depth, file, civ3::local_view<uint32_t>(result_storage), count);
	const Map map = the_map(c);
	const int32_t kept = map.largest_sea();
	civ3::direct_at<civ3::map::clear_continents>(c, depth, map);
	map.largest_sea() = kept;
	for (int32_t i = 0; i < static_cast<int32_t>(count.get()); ++i) {
		civ3::direct_at<civ3::continent::reset>(c, depth, local, 0);
		civ3::direct_at<civ3::continent::read>(c, depth, local, file);
		civ3::direct_at<civ3::map::add_continent>(c, depth, map, local);
	}
	civ3::direct_at<civ3::map::finish_continents>(c, depth, map);
	local.item_vtable() = CIV3_VTABLE(list_item_vtable);
	direct_at<engine::dataio_destruct>(c, depth, local.io());
}

CIV3_ADAPTER(scenario_read_world_characteristics, civ3::biq::read_world_characteristics);
CIV3_ADAPTER(scenario_read_world_map, civ3::biq::read_world_map);
CIV3_ADAPTER(scenario_read_tiles, civ3::biq::read_tiles);
CIV3_ADAPTER(scenario_read_continents, civ3::biq::read_continents);
