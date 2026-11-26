// The writes and reads of the map's records
// (civ3/include/civ3/game/biq/map_records.h), each write its fields in the
// order and sizes its reader reads them.

#include "civ3/game/biq/map_records.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

int32_t civ3::biq::world_characteristics::write(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file) {
	RecordWriter r(c, file);
	r.fields(w.aridity(), w.final_aridity(), w.chosen_barbarian_activity(), w.barbarian_activity(), w.landmass(),
	         w.final_landmass(), w.ocean_coverage(), w.final_ocean_coverage(), w.temperature(),
	         w.final_temperature(), w.age(), w.final_age(), w.world_size());
	return r.finish();
}

// The count comes from the map's virtual lookup (Map::scenario_record_slot), as
// the original asks it: the map's method hands it to the game's scenario's
// accessor, which for GOOD and an index of -1 gives resource_count. The
// counts are written where the count is not 0 and the map has them,
// count * 4 bytes (wrapping) whatever their block holds; the reader
// allocates them for the count it reads.
int32_t civ3::biq::world_map::write(rc::Cpu& c, Map map, gaddr<CrtFile> file) {
	// The count is in the frame's dword below the entry, which fwrite reads,
	// and the calls below it.
	constexpr uint32_t depth = 4;
	const Frame frame(c);
	Local<uint32_t> count = frame.local<uint32_t>(depth);
	RecordWriter w(c, file, frame.arg<uint32_t>(0).ptr(), depth);
	count = map.scenario_record_at(c, depth, Resource::tag, -1, gaddr<gaddr<void>>{});
	w.field(count.ptr().as<int32_t>(), 4);
	if (const uint32_t n = count.get(); n && map.resource_counts())
		w.field(map.resource_counts().get(), n * 4);
	w.fields(map.largest_sea(), map.height(), map.civ_distance(), map.civ_count(), map.unknown_160(),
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
	         t.building(), t.landmass(), t.version(), t.victory_location(), t.unknown_24(), t.flags(), t.unknown_34());
	return w.finish();
}

int32_t civ3::biq::continent::write(rc::Cpu& c, Continent l, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(l.is_land(), l.tile_count());
	return w.finish();
}

// The length in the argument's slot, and the calls below the two saved
// registers.
int32_t civ3::biq::world_characteristics::read(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file) {
	RecordReader r(c, file, Frame(c).arg<uint32_t>(0).ptr(), 8);
	r.read_length();
	r.fields(w.aridity(), w.final_aridity(), w.chosen_barbarian_activity(), w.barbarian_activity(),
	         w.landmass(), w.final_landmass(), w.ocean_coverage(), w.final_ocean_coverage(), w.temperature(),
	         w.final_temperature(), w.age(), w.final_age(), w.world_size());
	return static_cast<int32_t>(r.finish());
}

void civ3::biq::world_map::reset(rc::Cpu&, Map map) {
	map.width() = 100;
	map.height() = 100;
	map.civ_distance() = 1;
	map.civ_count() = 8;
	map.wrap_flags() = 5;
	map.unknown_164() = 0;
	map.seed() = 0;
	for (uint32_t i = 0; i < 32; ++i) map.start_locations()[i] = -1;
}

// The length is in the argument's slot and the count in the frame's dword
// below the entry, which the original's push of ecx sets to the map's
// address (0x005f41b0): where the file ends inside the count, its bytes the
// file lacks are the address's. The calls are below five saved dwords.
int32_t civ3::biq::world_map::read(rc::Cpu& c, Map map, gaddr<CrtFile> file) {
	constexpr uint32_t depth = 0x14;
	const Frame frame(c);
	Local<uint32_t> count = frame.local<uint32_t>(4);
	// The push of ecx leaves the map's address in the slot.
	frame.local<gaddr<Map>>(4) = map;
	RecordReader r(c, file, Frame(c).arg<uint32_t>(0).ptr(), depth);
	r.read_length();
	if (r.field(count.ptr(), 4)) {
		const uint32_t n = count.get();
		if (const gaddr<int32_t> old = map.resource_counts().get()) {
			direct_at<crt::operator_delete>(c, depth, old);
			map.resource_counts().set(nullptr);
		}
		if (n) {
			const civ3::gaddr<void> counts = direct_at<crt::operator_new>(c, depth, n * 4);
			map.resource_counts().set(counts.as<int32_t>());
			const Bytes resource_counts(c, counts);
			for (uint32_t b = 0; b < n * 4; ++b) resource_counts.at<uint8_t>(b) = 0;
		}
	}
	const uint32_t n = count.get();
	const gaddr<int32_t> counts = map.resource_counts().get();
	if (n && counts && r.left() >= n * 4) r.read(counts, n * 4);
	r.fields(map.largest_sea(), map.height(), map.civ_distance(), map.civ_count(),
	         map.unknown_160(), map.unknown_164(), map.width());
	r.field(map.start_locations());
	r.fields(map.seed(), map.wrap_flags());
	return static_cast<int32_t>(r.finish());
}

// The length in the file argument's slot, the calls below three saved
// registers.
int32_t civ3::biq::tile::read(rc::Cpu& c, Tile t, gaddr<CrtFile> file, int32_t old_format, bool old_version) {
	constexpr uint32_t depth = 0xc;
	// The reset's type: ocean.
	constexpr uint32_t ocean = 0xd;
	RecordReader r(c, file, Frame(c).arg<uint32_t>(0).ptr(), depth);
	r.read_length();
	t.reset_at(c, depth, ocean);
	r.fields(t.rivers(), t.territory());
	r.fields(t.resource(), t.art(), t.old_flags());
	r.fields(t.barbarian_tribe(), t.city(), t.building(), t.landmass());
	if (!r.field(t.version()) || old_version) t.version() = 2;
	r.field(t.victory_location());
	r.field(t.unknown_24());
	r.field(t.flags());
	r.field(t.unknown_34());
	t.upgrade_at(c, depth, old_format != 0);
	t.version() = int8_t{Tile::current_version};
	return static_cast<int32_t>(r.finish());
}

CIV3_ADAPTER(world_characteristics_read, civ3::biq::world_characteristics::read);
CIV3_ADAPTER(world_map_reset, civ3::biq::world_map::reset);
CIV3_ADAPTER(world_map_read, civ3::biq::world_map::read);
CIV3_ADAPTER(tile_read_biq, civ3::biq::tile::read);
CIV3_ADAPTER(world_characteristics_write, civ3::biq::world_characteristics::write);
CIV3_ADAPTER(world_map_write, civ3::biq::world_map::write);
CIV3_ADAPTER(tile_write_biq, civ3::biq::tile::write);
CIV3_ADAPTER(continent_write, civ3::biq::continent::write);
