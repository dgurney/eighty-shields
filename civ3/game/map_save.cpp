// The map's WRLD record of a save: its DataIO's (the map's world_record's)
// slots that write and read it, part by part, through the DataIO's block.

#include "civ3/guest/bytes.h"
#include "civ3/game/save.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/native/tile.h"
#include "civ3/ui/animator.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"


namespace {

using civ3::DataIO;
using civ3::Map;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Map map_of(Cpu& c, const DataIO& io) { return {c, io.addr - static_cast<uint32_t>(offsetof(Map::Layout, world_record))}; }

// The map's parts as the record has them: the landmasses' count, the WMAP
// fields from largest_sea to wrap_flags, and the map's own, its WCHR
// record's fields.
constexpr civ3::SavedRange<Map> count_part = CIV3_SAVED(Map, stored_continent_count, stored_continent_count);
constexpr civ3::SavedRange<Map> wmap_part = CIV3_SAVED(Map, largest_sea, wrap_flags);
constexpr civ3::SavedRange<Map> own_part = CIV3_SAVED(Map, world.value.aridity, world.value.world_size);

// The tile by its index, or the dummy tile beyond the map's tiles.
Tile tile_of(Cpu& c, const Map& m, uint16_t index) {
	if (!m.tiles() || index >= m.tile_count()) return civ3::dummy_tile(c);
	return {c, m.tiles()[index].get()};
}

uint32_t good_count(const Cpu& c) { return u32(civ3::the_scenario(c).resource_count()); }

} // namespace

namespace civ3::map {

uint32_t world_write(Cpu& c, DataIO io, gaddr<void> bytes) {
	const Map m = map_of(c, io);
	io.set_block(c, m, count_part);
	uint32_t n = civ3::direct<civ3::engine::dataio_write>(c, io, bytes);
	if (!n) return 0;
	for (const civ3::SavedRange<Map>& part : {wmap_part, own_part}) {
		io.set_block(c, m, part);
		const uint32_t k = civ3::direct<civ3::engine::dataio_write>(c, io, (Bytes(c, bytes) + n).ptr());
		if (!k) return 0;
		n += k;
	}
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t k = ::civ3::DataIO(c, tile_of(c, m, i).io().addr).write(c, (Bytes(c, bytes) + n).ptr());
		if (!k) return 0;
		n += k;
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.continent_count(c)); k = (k + 1) & 0xffff) {
		const Continent landmass(c, m.continent(c, k).addr);
		const uint32_t r = ::civ3::DataIO(c, landmass.io().addr).write(c, (Bytes(c, bytes) + n).ptr());
		if (!r) return 0;
		n += r;
	}
	const gaddr<int32_t> resource_counts(m.resource_counts().get());
	if (resource_counts.addr) {
		const uint32_t size = good_count(c) * 4;
		for (uint32_t b = 0; b < size; b += 4) (Bytes(c, bytes) + n).at<int32_t>(b) = elements(c, resource_counts)[b / 4];
		n += size;
	}
	return n;
}

uint32_t world_read(Cpu& c, DataIO io, gaddr<void> bytes) {
	const Map m = map_of(c, io);
	io.set_block(c, m, count_part);
	uint32_t n = civ3::direct<civ3::engine::dataio_read>(c, io, bytes);
	if (!n) return 0;
	io.set_block(c, m, wmap_part);
	const uint32_t k = civ3::direct<civ3::engine::dataio_read>(c, io, (Bytes(c, bytes) + n).ptr());
	if (!k) return 0;
	n += k;
	if (save_major(c) >= 13) {
		io.set_block(c, m, own_part);
		const uint32_t r = civ3::direct<civ3::engine::dataio_read>(c, io, (Bytes(c, bytes) + n).ptr());
		if (!r) return 0;
		n += r;
	}
	const uint32_t wraps = m.wrap_flags();
	if (static_cast<uint8_t>(m.prepare_generation(c))) return n;
	m.wrap_flags() = wraps;
	tile_record_version(c) = -1;
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t r = ::civ3::DataIO(c, tile_of(c, m, i).io().addr).read(c, (Bytes(c, bytes) + n).ptr());
		if (!r) return 0;
		n += r;
	}
	direct<make_continents>(c, m, static_cast<int32_t>(m.continent_count(c)));
	for (int32_t k2 = 0; k2 < static_cast<int32_t>(m.continent_count(c)); k2 = (k2 + 1) & 0xffff) {
		const Continent landmass(c, m.continent(c, k2).addr);
		const uint32_t r = ::civ3::DataIO(c, landmass.io().addr).read(c, (Bytes(c, bytes) + n).ptr());
		if (!r) return 0;
		n += r;
	}
	const gaddr<int32_t> resource_counts(m.resource_counts().get());
	if (resource_counts.addr) {
		const uint32_t size = good_count(c) * 4;
		for (uint32_t b = 0; b < size; b += 4) elements(c, resource_counts)[b / 4] = (Bytes(c, bytes) + n).at<int32_t>(b).get();
		n += size;
		direct<alloc_resource_counts>(c, m);
	}
	return n;
}

// Each tile's records are sized on a tile the original makes in its frame,
// 0xe8 bytes above the entry's esp less its 0x100 of frame, into which it
// copies each tile in turn; the tile's destructor at the end (inlined) releases the
// effect it copied, the last tile's, which that tile still holds. Its size
// does not depend on what the tile holds (its blocks' extents are fixed),
// and nothing reads the rest of the copy.
uint32_t world_record_size(Cpu& c, DataIO io) {
	constexpr uint32_t frame = 0x100, copy_at = 0x18;
	const Map m = map_of(c, io);
	uint32_t n = 0;
	for (const civ3::SavedRange<Map>& part : {count_part, wmap_part, own_part}) {
		io.set_block(c, m, part);
		n += civ3::direct<civ3::engine::dataio_record_size>(c, io);
	}
	const Tile copy = Frame(c).local<Tile>(frame - copy_at);
	civ3::direct_at<civ3::game::tile_base_construct>(c, frame, civ3::Tile(c, copy.addr));
	civ3::direct_at<civ3::engine::dataio_construct>(c, frame, copy.io());
	copy.vtable() = CIV3_VTABLE(tile_vtable);
	copy.io().vtable() = CIV3_VTABLE(tile_dataio_vtable).addr;
	copy.effect() = 0;
	copy.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
	if (const uint16_t count = m.tile_count()) {
		copy.effect() = tile_of(c, m, static_cast<uint16_t>(count - 1)).effect().get();
		n += count * civ3::direct_at<civ3::game::tile_record_size>(c, frame, copy.io());
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.continent_count_at(c, frame)); ++k) {
		const Continent landmass(c, m.continent_at(c, frame, k).addr);
		n += ::civ3::DataIO(c, landmass.io().addr).record_size_at(c, frame);
	}
	if (m.resource_counts()) n += good_count(c) * 4;
	// The tile's destructor, inlined as the original's.
	copy.vtable() = CIV3_VTABLE(tile_vtable);
	copy.io().vtable() = CIV3_VTABLE(tile_dataio_vtable).addr;
	if (const uint32_t effect = copy.effect())
		civ3::direct_at<civ3::ui::animator_remove_animation>(c, frame, civ3::the_animator(c), effect, 1);
	copy.effect() = 0;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, frame, copy.io());
	civ3::direct_at<civ3::tile::base::destruct>(c, frame, civ3::Tile(c, copy.addr));
	return n;
}

} // namespace civ3::map

CIV3_ADAPTER(map_world_write, civ3::map::world_write);
CIV3_ADAPTER(map_world_read, civ3::map::world_read);
CIV3_ADAPTER(map_world_record_size, civ3::map::world_record_size);
