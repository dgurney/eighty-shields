// The map's WRLD record of a save: its DataIO's (the map's world_record's)
// slots that write and read it, part by part, through the DataIO's block.

#include "civ3/engine/saved_fields.h"
#include "civ3/guest/frame.h"
#include "civ3/game/save.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/interface.h"
#include "civ3/raw.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace {

using civ3::DataIO;
using civ3::Map;
using civ3::Tile;

Map map_of(const DataIO& io) { return civ3::containing<Map>(io, offsetof(Map::Layout, world_record)); }

// The map's parts as the record has them: the landmasses' count, the WMAP
// fields from largest_sea to wrap_flags, and the map's own, its WCHR
// record's fields.
constexpr civ3::SavedRange<Map> count_part = CIV3_SAVED(Map, stored_continent_count, stored_continent_count);
constexpr civ3::SavedRange<Map> wmap_part = CIV3_SAVED(Map, largest_sea, wrap_flags);
constexpr civ3::SavedRange<Map> own_part = CIV3_SAVED(Map, world.value.aridity, world.value.world_size);

// The tile by its index, or the dummy tile beyond the map's tiles.
Tile tile_of(const Map& m, uint16_t index) {
	if (!m.tiles() || index >= m.tile_count()) return civ3::dummy_tile();
	return {m.tiles()[index].get()};
}

uint32_t good_count() { return static_cast<uint32_t>(civ3::the_scenario().resource_count()); }

} // namespace

namespace civ3::map {

uint32_t world_write(DataIO io, gaddr<void> bytes) {
	const Map m = map_of(io);
	uint32_t n = civ3::write_saved_record(io, m, count_part, civ3::raw_bytes(bytes));
	if (!n) return 0;
	for (const civ3::SavedRange<Map>& part : {wmap_part, own_part}) {
		const uint32_t k = civ3::write_saved_record(io, m, part, civ3::raw_bytes(bytes) + n);
		if (!k) return 0;
		n += k;
	}
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t k = tile_of(m, i).io().write(bytes + static_cast<int32_t>(n));
		if (!k) return 0;
		n += k;
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.continent_count()); k = (k + 1) & 0xffff) {
		const Continent landmass = m.continent(k);
		const uint32_t r = landmass.io().write(bytes + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	const gaddr<int32_t> resource_counts(m.resource_counts().get());
	if (resource_counts) {
		const uint32_t size = good_count() * 4;
		for (uint32_t b = 0; b < size; b += 4) civ3::store(civ3::raw_bytes(bytes) + n + b, elements(resource_counts)[b / 4].get());
		n += size;
	}
	return n;
}

uint32_t world_read(DataIO io, gaddr<void> bytes) {
	const Map m = map_of(io);
	uint32_t n = civ3::read_saved_record(io, m, count_part, civ3::raw_bytes(bytes));
	if (!n) return 0;
	const uint32_t k = civ3::read_saved_record(io, m, wmap_part, civ3::raw_bytes(bytes) + n);
	if (!k) return 0;
	n += k;
	if (save_major() >= 13) {
		const uint32_t r = civ3::read_saved_record(io, m, own_part, civ3::raw_bytes(bytes) + n);
		if (!r) return 0;
		n += r;
	}
	const uint32_t wraps = m.wrap_flags();
	if (static_cast<uint8_t>(m.prepare_generation())) return n;
	m.wrap_flags() = wraps;
	tile_record_version() = -1;
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t r = tile_of(m, i).io().read(bytes + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	make_continents(m, static_cast<int32_t>(m.continent_count()));
	for (int32_t k2 = 0; k2 < static_cast<int32_t>(m.continent_count()); k2 = (k2 + 1) & 0xffff) {
		const Continent landmass = m.continent(k2);
		const uint32_t r = landmass.io().read(bytes + static_cast<int32_t>(n));
		if (!r) return 0;
		n += r;
	}
	const gaddr<int32_t> resource_counts(m.resource_counts().get());
	if (resource_counts) {
		const uint32_t size = good_count() * 4;
		for (uint32_t b = 0; b < size; b += 4) elements(resource_counts)[b / 4] = civ3::load<int32_t>(civ3::raw_bytes(bytes) + n + b);
		n += size;
		alloc_resource_counts(m);
	}
	return n;
}

// Each tile's records are sized on a tile the original makes in its frame,
// 0xe8 bytes above the entry's esp less its 0x100 of frame, into which it
// copies each tile in turn; the tile's destructor at the end (inlined) releases the
// effect it copied, the last tile's, which that tile still holds. Its size
// does not depend on what the tile holds (its blocks' extents are fixed),
// and nothing reads the rest of the copy.
uint32_t world_record_size(DataIO io) {
	const Map m = map_of(io);
	uint32_t n = 0;
	for (const civ3::SavedRange<Map>& part : {count_part, wmap_part, own_part}) {
		io.set_block(m, part);
		n += civ3::engine::dataio_record_size(io);
	}
	civ3::storage_t<Tile> copy_storage{};
	const Tile copy = civ3::local_view<Tile>(copy_storage);
	civ3::game::tile_base_construct(copy);
	civ3::engine::dataio_construct(copy.io());
	copy.vtable() = CIV3_VTABLE(tile_vtable);
	copy.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	copy.effect() = 0;
	copy.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
	if (const uint16_t count = m.tile_count()) {
		copy.effect() = tile_of(m, static_cast<uint16_t>(count - 1)).effect().get();
		n += count * civ3::game::tile_record_size(copy.io());
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.continent_count()); ++k) {
		const Continent landmass = m.continent(k);
		n += landmass.io().record_size();
	}
	if (m.resource_counts()) n += good_count() * 4;
	// The tile's destructor, inlined as the original's.
	copy.vtable() = CIV3_VTABLE(tile_vtable);
	copy.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	if (const gaddr<TileEffect> effect = copy.effect())
		civ3::game::the_interface().remove_tile_effect(civ3::TileEffect(effect));
	copy.effect() = 0;
	civ3::engine::dataio_destruct(copy.io());
	civ3::tile::base::destruct(copy);
	return n;
}

} // namespace civ3::map

