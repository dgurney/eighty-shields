// The map's WRLD record of a save: its DataIO's (the map's world_record's)
// slots that write and read it, part by part, through the DataIO's block.

#include "civ3/guest/view.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_save.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(tile_base_construct);
CIV3_HAND_WRITTEN(tile_record_size);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(animator_remove_animation);
CIV3_HAND_WRITTEN(tile_base_destruct);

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
constexpr civ3::SavedRange<Map> count_part = CIV3_SAVED(Map, unknown_230, unknown_230);
constexpr civ3::SavedRange<Map> wmap_part = CIV3_SAVED(Map, largest_sea, wrap_flags);
constexpr civ3::SavedRange<Map> own_part = CIV3_SAVED(Map, world.value.aridity, world.value.world_size);

// The tile by its index, or the dummy tile beyond the map's tiles.
Tile tile_of(Cpu& c, const Map& m, uint16_t index) {
	if (!m.tiles() || index >= m.tile_count()) return civ3::dummy_tile(c);
	return {c, m.tiles()[index].get()};
}

uint32_t good_count(const Cpu& c) { return u32(civ3::Field<int32_t>(c.mem, civ3::globals::scenario_good_count)); }

} // namespace

namespace civ3::map {

uint32_t world_write(Cpu& c, DataIO io, uint32_t bytes) {
	const Map m = map_of(c, io);
	io.set_block(c, m, count_part);
	uint32_t n = call_method(c, civ3_dataio_write, io.addr, {bytes});
	if (!n) return 0;
	for (const civ3::SavedRange<Map>& part : {wmap_part, own_part}) {
		io.set_block(c, m, part);
		const uint32_t k = call_method(c, civ3_dataio_write, io.addr, {bytes + n});
		if (!k) return 0;
		n += k;
	}
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t k = tile_of(c, m, i).io().call_virtual(c, DataIO::write_slot, {bytes + n});
		if (!k) return 0;
		n += k;
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.call_virtual(c, Map::continent_count_slot)); k = (k + 1) & 0xffff) {
		const Continent landmass(c, m.call_virtual(c, Map::continent_slot, {u32(k)}));
		const uint32_t r = landmass.io().call_virtual(c, DataIO::write_slot, {bytes + n});
		if (!r) return 0;
		n += r;
	}
	if (const uint32_t counts = m.resource_counts().get()) {
		const uint32_t size = good_count(c) * 4;
		for (uint32_t b = 0; b < size; b += 4) rc::wr32(c.mem, bytes + n + b, rc::rd32(c.mem, counts + b));
		n += size;
	}
	return n;
}

uint32_t world_read(Cpu& c, DataIO io, uint32_t bytes) {
	const Map m = map_of(c, io);
	io.set_block(c, m, count_part);
	uint32_t n = call_method(c, civ3_dataio_read, io.addr, {bytes});
	if (!n) return 0;
	io.set_block(c, m, wmap_part);
	const uint32_t k = call_method(c, civ3_dataio_read, io.addr, {bytes + n});
	if (!k) return 0;
	n += k;
	if (Field<int32_t>(c.mem, globals::save_major) >= 13) {
		io.set_block(c, m, own_part);
		const uint32_t r = call_method(c, civ3_dataio_read, io.addr, {bytes + n});
		if (!r) return 0;
		n += r;
	}
	const uint32_t wraps = m.wrap_flags();
	if (static_cast<uint8_t>(m.call_virtual(c, Map::prepare_generation_slot))) return n;
	m.wrap_flags() = wraps;
	Field<int32_t>(c.mem, globals::tile_record_version) = -1;
	for (uint16_t i = 0; i < m.tile_count(); ++i) {
		const uint32_t r = tile_of(c, m, i).io().call_virtual(c, DataIO::read_slot, {bytes + n});
		if (!r) return 0;
		n += r;
	}
	direct<make_continents>(c, m, static_cast<int32_t>(m.call_virtual(c, Map::continent_count_slot)));
	for (int32_t k2 = 0; k2 < static_cast<int32_t>(m.call_virtual(c, Map::continent_count_slot)); k2 = (k2 + 1) & 0xffff) {
		const Continent landmass(c, m.call_virtual(c, Map::continent_slot, {u32(k2)}));
		const uint32_t r = landmass.io().call_virtual(c, DataIO::read_slot, {bytes + n});
		if (!r) return 0;
		n += r;
	}
	if (const uint32_t counts = m.resource_counts().get()) {
		const uint32_t size = good_count(c) * 4;
		for (uint32_t b = 0; b < size; b += 4) rc::wr32(c.mem, counts + b, rc::rd32(c.mem, bytes + n + b));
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
		n += call_method(c, civ3_dataio_record_size, io.addr);
	}
	c.esp -= frame;
	const Tile copy(c, c.esp + copy_at);
	call_method(c, civ3_tile_base_construct, copy.addr);
	call_method(c, civ3_dataio_construct, copy.io().addr);
	copy.vtable() = globals::tile_vtable;
	copy.io().vtable() = globals::tile_dataio_vtable;
	copy.effect() = 0;
	copy.io().fourcc() = civ3::record_code(c.mem + globals::str_tile, true);
	if (const uint16_t count = m.tile_count()) {
		copy.effect() = tile_of(c, m, static_cast<uint16_t>(count - 1)).effect().get();
		n += count * call_method(c, civ3_tile_record_size, copy.io().addr);
	}
	for (int32_t k = 0; k < static_cast<int32_t>(m.call_virtual(c, Map::continent_count_slot)); ++k) {
		const Continent landmass(c, m.call_virtual(c, Map::continent_slot, {u32(k)}));
		n += landmass.io().call_virtual(c, DataIO::record_size_slot);
	}
	if (m.resource_counts()) n += good_count(c) * 4;
	// The tile's destructor, inlined as the original's.
	copy.vtable() = globals::tile_vtable;
	copy.io().vtable() = globals::tile_dataio_vtable;
	if (const uint32_t effect = copy.effect())
		call_method(c, civ3_animator_remove_animation, globals::animator, {effect, 1});
	copy.effect() = 0;
	call_method(c, civ3_dataio_destruct, copy.io().addr);
	call_method(c, civ3_tile_base_destruct, copy.addr);
	c.esp += frame;
	return n;
}

} // namespace civ3::map

CIV3_ADAPTER(map_world_write, civ3::map::world_write);
CIV3_ADAPTER(map_world_read, civ3::map::world_read);
CIV3_ADAPTER(map_world_record_size, civ3::map::world_record_size);
