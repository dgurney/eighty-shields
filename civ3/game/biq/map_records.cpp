// The writes of the map's records (civ3/include/civ3/game/biq/map_records.h,
// docs/re/bic.md, "Loading and writing"), each its fields in the order and
// sizes its reader reads them (world_characteristics_read, world_map_read,
// tile_read_biq and continent_read, which stay recompiled). The code is the
// same in both releases but for scheduling.

#include "civ3/game/biq/map_records.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/writer.h"
#include "civ3/override.h"

int32_t civ3::biq::world_characteristics::write(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file) {
	RecordWriter r(c, file);
	r.fields(w.aridity(), w.final_aridity(), w.chosen_barbarian_activity(), w.barbarian_activity(), w.landmass(),
	         w.final_landmass(), w.ocean_coverage(), w.final_ocean_coverage(), w.temperature(),
	         w.final_temperature(), w.age(), w.final_age(), w.world_size());
	return r.finish();
}

// The count comes from the map's virtual lookup (Map::scenario_record), as
// the original asks it: the map's method hands it to the game's scenario's
// accessor, which for GOOD and an index of -1 gives resource_count. The
// counts are written where the count is not 0 and the map has them,
// count * 4 bytes (wrapping) whatever their block holds; the reader
// allocates them for the count it reads.
int32_t civ3::biq::world_map::write(rc::Cpu& c, Map map, gaddr<CrtFile> file) {
	// The count is in the frame's dword below the entry, which fwrite reads,
	// and the calls below it.
	constexpr uint32_t depth = 4;
	const uint32_t count = c.esp - depth;
	RecordWriter w(c, file, c.esp + 4, depth);
	rc::wr32(c.mem, count, virtual_at(c, depth, map.addr, Map::scenario_record, {Resource::tag, 0xffffffff, 0}));
	w.field(count, 4);
	if (const uint32_t n = rc::rd32(c.mem, count); n && map.resource_counts())
		w.field(map.resource_counts().get(), n * 4);
	w.fields(map.unknown_150(), map.height(), map.civ_distance(), map.civ_count(), map.unknown_160(),
	         map.unknown_164(), map.width(), map.start_locations(), map.seed(), map.wrap_flags());
	return w.finish();
}

// Its city, building and territory too, which the TILE section's reader
// clears after reading the record; not its unit (0x0c), unknown_06 or
// unknown_21, which the record does not hold.
int32_t civ3::biq::tile::write(rc::Cpu& c, Tile t, gaddr<CrtFile> file) {
	t.version() = Tile::current_version;
	RecordWriter w(c, file);
	w.fields(t.rivers(), t.territory(), t.resource(), t.art(), t.old_flags(), t.barbarian_tribe(), t.city(),
	         t.building(), t.landmass(), t.version(), t.unknown_22(), t.unknown_24(), t.flags(), t.unknown_34());
	return w.finish();
}

int32_t civ3::biq::continent::write(rc::Cpu& c, Continent l, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(l.unknown_20(), l.tile_count());
	return w.finish();
}

CIV3_ADAPTER(world_characteristics_write, civ3::biq::world_characteristics::write);
CIV3_ADAPTER(world_map_write, civ3::biq::world_map::write);
CIV3_ADAPTER(tile_write_biq, civ3::biq::tile::write);
CIV3_ADAPTER(continent_write, civ3::biq::continent::write);
