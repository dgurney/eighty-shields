// The map's WRLD record of a save: its DataIO's (the map's WorldRecord's)
// slots that write and read it, part by part, through the DataIO's block.

#include "civ3/engine/saved_fields.h"
#include "civ3/globals.h"
#include "civ3/game/save.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/interface.h"
#include "civ3/raw.h"
#include "civ3/game/source_literals.h"
#include "civ3/classes.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::DataIO;
using civ3::Map;
using civ3::Tile;

Map* map_of(DataIO* io) { return static_cast<Map*>(static_cast<civ3::WorldRecord*>(io)); }

// The map's parts as the record has them: the landmasses' count, the WMAP
// fields from largest_sea to wrap_flags, and the map's own, its WCHR
// record's fields.
constexpr civ3::SavedRange<Map> count_part = CIV3_SAVED(Map, stored_continent_count, stored_continent_count);
constexpr civ3::SavedRange<Map> wmap_part = CIV3_SAVED(Map, largest_sea, wrap_flags);
constexpr civ3::SavedRange<Map> own_part = CIV3_SAVED(Map, world.aridity, world.world_size);

// The tile by its index, or the dummy tile beyond the map's tiles.
Tile* tile_of(civ3::GameState& rules_state, Map* m, uint16_t index) {
	if (!m->tiles || index >= m->tile_count) return &rules_state.dummy_tile;
	return m->tiles[index];
}

uint32_t good_count(civ3::GameState& rules_state) { return static_cast<uint32_t>(rules_state.scenario.resource_count); }

} // namespace

uint32_t civ3::WorldRecord::write(civ3::GameState& rules_state, void* bytes) {
	DataIO* io = static_cast<civ3::DataIO*>(this);
	Map* m = map_of(io);
	uint32_t n = civ3::write_saved_record(io, m, count_part, civ3::raw_bytes(bytes));
	if (!n) return 0;
	for (const civ3::SavedRange<Map>& part : {wmap_part, own_part}) {
		const uint32_t k = civ3::write_saved_record(io, m, part, civ3::raw_bytes(bytes) + n);
		if (!k) return 0;
		n += k;
	}
	for (uint16_t i = 0; i < m->tile_count; ++i) {
		const uint32_t k = tile_of(rules_state, m, i)->write(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
		if (!k) return 0;
		n += k;
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m->continent_count()); k = (k + 1) & 0xffff) {
		Continent* landmass = m->continent(k);
		const uint32_t r = landmass->write(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	int32_t* const resource_counts(m->resource_counts);
	if (resource_counts) {
		const uint32_t size = good_count(rules_state) * 4;
		for (uint32_t b = 0; b < size; b += 4) civ3::store(civ3::raw_bytes(bytes) + n + b, resource_counts[static_cast<int32_t>(b / 4)]);
		n += size;
	}
	return n;
}

uint32_t civ3::WorldRecord::read(civ3::GameState& rules_state, void* bytes) {
	DataIO* io = static_cast<civ3::DataIO*>(this);
	Map* m = map_of(io);
	const int32_t previous_width = m->width, previous_height = m->height;
	const uint32_t previous_wraps = m->wrap_flags;
	const uint16_t previous_continents = m->stored_continent_count;
	uint32_t n = civ3::read_saved_record(io, m, count_part, civ3::raw_bytes(bytes));
	if (!n) return 0;
	const uint32_t k = civ3::read_saved_record(io, m, wmap_part, civ3::raw_bytes(bytes) + n);
	if (!k) return 0;
	// WRLD derives its tile count from the dimensions before allocating the map and path arrays.
	if (!m->tile_count_for_dimensions()) {
		m->width = previous_width;
		m->height = previous_height;
		m->wrap_flags = previous_wraps;
		m->stored_continent_count = previous_continents;
		return 0;
	}
	n += k;
	if (rules_state.save_major >= 13) {
		const uint32_t r = civ3::read_saved_record(io, m, own_part, civ3::raw_bytes(bytes) + n);
		if (!r) return 0;
		n += r;
	}
	const uint32_t wraps = m->wrap_flags;
	if (static_cast<uint8_t>(m->prepare_generation(rules_state))) return 0;
	m->wrap_flags = wraps;
	rules_state.tile_record_version = -1;
	for (uint16_t i = 0; i < m->tile_count; ++i) {
		const uint32_t r = tile_of(rules_state, m, i)->read(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	m->make_continents(static_cast<int32_t>(m->continent_count()));
	for (int32_t k2 = 0; k2 < static_cast<int32_t>(m->continent_count()); k2 = (k2 + 1) & 0xffff) {
		Continent* landmass = m->continent(k2);
		const uint32_t r = landmass->read(rules_state, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	int32_t* const resource_counts(m->resource_counts);
	if (resource_counts) {
		const uint32_t size = good_count(rules_state) * 4;
		for (uint32_t b = 0; b < size; b += 4) resource_counts[static_cast<int32_t>(b / 4)] = civ3::load<int32_t>(civ3::raw_bytes(bytes) + n + b);
		n += size;
		m->alloc_resource_counts(rules_state);
	}
	return n;
}

// Each tile's records are sized on a tile the original makes in its frame,
// 0xe8 bytes above the entry's esp less its 0x100 of frame, into which it
// copies each tile in turn; the tile's destructor at the end (inlined) releases the
// effect it copied, the last tile's, which that tile still holds. Its size
// does not depend on what the tile holds (its blocks' extents are fixed),
// and nothing reads the rest of the copy.
uint32_t civ3::WorldRecord::record_size(civ3::GameState& rules_state) {
	DataIO* io = static_cast<civ3::DataIO*>(this);
	Map* m = map_of(io);
	uint32_t n = 0;
	for (const civ3::SavedRange<Map>& part : {count_part, wmap_part, own_part}) {
		io->set_block(m, part);
		n += io->DataIO::block_record_size();
	}
	Tile copy_storage(rules_state);
	Tile* copy = &copy_storage;
	if (const uint16_t count = m->tile_count) {
		copy->effect = tile_of(rules_state, m, static_cast<uint16_t>(count - 1))->effect;
		n += count * civ3::game::tile_record_size(static_cast<civ3::TileIO*>(copy));
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m->continent_count()); ++k) {
		Continent* landmass = m->continent(k);
		n += landmass->record_size(rules_state);
	}
	if (m->resource_counts) n += good_count(rules_state) * 4;
	return n;
}

