// The tile's constructor, its base's constructor and reset, its own reset
// (the vtable's), and its records' write, read and size. The vtable's other
// methods are in civ3/game/tile_methods.cpp.
//
// The record functions are the DataIO's methods, so they get the DataIO at
// 0x3c in ecx.

#include "civ3/game/map.h"
#include "civ3/game/save.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(tile_base_construct);
CIV3_HAND_WRITTEN(animator_remove_animation);
CIV3_HAND_WRITTEN(tile_base_destruct);

namespace {

using civ3::Tile;
using rc::Cpu;

// The terrain type the base's constructor gives, as the map's allocator
// resets its tiles.
constexpr uint32_t ocean = Tile::ocean;
// The features of the rivers, which the base's reset clears.
constexpr uint32_t river_features = 0x0f000000;
// No coordinates, for the flag methods and set_terrain_at: nothing on the
// map's display to update.
constexpr uint32_t nowhere = 0xFFFFFFFFu;
// The save format from which a tile's first record has its version; before
// it, the version is 0.
constexpr int32_t first_major_with_version = 0x16;
// The saved games before this minor have 12 bytes more before the tile's
// fourth record, from version 6 on.
constexpr int32_t first_minor_without_gap = 8;
constexpr uint32_t gap_before_view = 12;

// The record functions' DataIO, and its tile.
Tile tile_of(const Cpu& c) { return {c, c.ecx - static_cast<uint32_t>(offsetof(Tile::Layout, io))}; }

// The blocks of the four records.
constexpr civ3::DataIO::Block blocks[4] = {
	{offsetof(Tile::Layout, rivers), offsetof(Tile::Layout, unknown_24), 4},
	{offsetof(Tile::Layout, flags), offsetof(Tile::Layout, flags), 0xc},
	{offsetof(Tile::Layout, unknown_34), offsetof(Tile::Layout, unknown_34), 4},
	{offsetof(Tile::Layout, explored), offsetof(Tile::Layout, radar_cover), 4},
};

void set_block(Cpu& c, const Tile& t, int k) { t.io().set_block(c, t.addr, blocks[k]); }

} // namespace

// The constructor: the base's (with the ocean's terrain), the DataIO's, the
// vtables, no effect, and the FOURCC "TILE".
CIV3_THISCALL(tile_construct, 0) {
	const Tile t(c, c.ecx);
	civ3::call_method(c, civ3_tile_base_construct, t.addr);
	civ3::call_method(c, civ3_dataio_construct, t.io().addr);
	t.vtable() = civ3::globals::tile_vtable;
	t.io().vtable() = civ3::globals::tile_dataio_vtable;
	t.effect() = 0;
	t.io().fourcc() = civ3::call_import(c, civ3::imports::mmioStringToFOURCCA,
	                                    {civ3::globals::str_tile, civ3::DataIO::mmio_toupper});
	return t.addr;
}

// The base's constructor: its vtable, and reset to ocean.
CIV3_THISCALL(tile_base_construct, 0) {
	const Tile t(c, c.ecx);
	t.vtable() = civ3::globals::tile_base_vtable;
	civ3::direct<civ3::tile::base::reset>(c, t, ocean);
	return t.addr;
}

namespace civ3::tile {

// The base's: no rivers, the base's fields cleared (a flood plain becomes
// desert first), the record's version, and the terrain set to `type`,
// through the vtable as the original calls it.
void base::reset(Cpu& c, Tile t, int32_t type) {
	// 6, which set_stage stores as 0, as it does any value but 2 to 4.
	civ3::call_virtual(c, t.addr, Tile::set_stage, {6});
	t.rivers() = 0;
	civ3::call_virtual(c, t.addr, Tile::clear_flags, {Tile::features, river_features, nowhere, nowhere});
	if (civ3::call_virtual(c, t.addr, Tile::terrain_type) == Tile::flood_plain)
		civ3::call_virtual(c, t.addr, Tile::set_terrain, {Tile::desert});
	t.territory() = 0;
	t.resource() = -1;
	t.unit() = -1;
	t.art() = 0;
	t.old_flags() = 0;
	for (uint32_t k = 0; k < 3; ++k) t.flags()[k] = 0;
	t.barbarian_tribe() = -1;
	t.city() = -1;
	t.building() = -1;
	t.landmass() = -1;
	t.victory_location() = -1;
	t.unknown_24() = 0;
	t.version() = Tile::current_version;
	civ3::direct<base::set_terrain_at>(c, t, type, -1, -1);
	civ3::call_virtual(c, t.addr, Tile::set_unknown_34, {0});
	t.shake() = 0;
}

// The tile's: the players' view of the tile cleared, its effect released,
// then the base's reset.
void reset(Cpu& c, Tile t, int32_t type) {
	t.explored() = 0;
	for (uint32_t k = 0; k < 3; ++k) t.visible()[k] = 0;
	t.sight_mask() = 0;
	t.visible_by_recon() = 0;
	t.radar_cover() = 0;
	for (uint32_t k = 0; k < 32; ++k) t.seen_overlays()[k] = 0;
	t.city_area() = -1;
	for (uint32_t k = 0; k < 32; ++k) t.connected_city()[k] = -1;
	if (const uint32_t effect = t.effect())
		civ3::call_method(c, civ3_animator_remove_animation, civ3::globals::animator, {effect, 1});
	t.effect() = 0;
	civ3::direct<base::reset>(c, t, type);
}

void destruct(Cpu& c, Tile t) {
	t.vtable() = civ3::globals::tile_vtable;
	t.io().vtable() = civ3::globals::tile_dataio_vtable;
	if (const uint32_t effect = t.effect())
		civ3::call_method(c, civ3_animator_remove_animation, civ3::globals::animator, {effect, 1});
	t.effect() = 0;
	civ3::call_method(c, civ3_dataio_destruct, t.io().addr);
	civ3::call_method(c, civ3_tile_base_destruct, t.addr);
}

} // namespace civ3::tile

CIV3_ADAPTER(tile_base_reset, civ3::tile::base::reset);
CIV3_ADAPTER(tile_destruct, civ3::tile::destruct);
CIV3_ADAPTER(tile_reset, civ3::tile::reset);

// The records' size, each record's with its header.
CIV3_THISCALL(tile_record_size, 0) {
	const Tile t = tile_of(c);
	uint32_t total = 0;
	for (int k = 0; k < 4; ++k) {
		set_block(c, t, k);
		total += civ3::call_method(c, civ3_dataio_record_size, t.io().addr);
	}
	return total;
}

// write(bytes): the four records, one after the other. Returns the bytes
// written, as far as the first record that fails: 0 if the first does.
CIV3_THISCALL(tile_write, 1) {
	const Tile t = tile_of(c);
	const uint32_t bytes = A(0);
	uint32_t written = 0;
	for (int k = 0; k < 4; ++k) {
		set_block(c, t, k);
		const uint32_t n = civ3::call_method(c, civ3_dataio_write, t.io().addr, {bytes + written});
		if (!n) return written;
		written += n;
	}
	return written;
}

// read(bytes): the four records, the second from version 3 on and the third
// from 5 (a tile read before the save format 0x16 is version 0). The first
// tile read sets the version that the others are read as (a negative one
// as 0), tile_record_version, unless it is set. Then the effect released,
// the upgrade from an older version, the fourth record, and no unit, which
// the game puts back later. Returns the bytes read, or 0 if a record fails.
CIV3_THISCALL(tile_read, 1) {
	const Tile t = tile_of(c);
	const uint32_t bytes = A(0);
	set_block(c, t, 0);
	const uint32_t n = civ3::call_method(c, civ3_dataio_read, t.io().addr, {bytes});
	if (!n) return 0;
	if (civ3::save_major(c) < first_major_with_version) t.version() = 0;
	civ3::Field<int32_t> known(c.mem, civ3::globals::tile_record_version);
	const int8_t version = t.version();
	if (version == known) {
		if (known == -1) known = 0;
	} else if (known != -1) {
		t.version() = static_cast<int8_t>(known.get());
	} else {
		known = version > 0 ? version : 0;
	}
	uint32_t offset = n;
	if (t.version() >= 3) {
		set_block(c, t, 1);
		const uint32_t r = civ3::call_method(c, civ3_dataio_read, t.io().addr, {bytes + n});
		if (!r) return 0;
		offset += r;
	}
	if (t.version() >= 5) {
		set_block(c, t, 2);
		const uint32_t r = civ3::call_method(c, civ3_dataio_read, t.io().addr, {bytes + offset});
		if (!r) return 0;
		offset += r;
	}
	if (const uint32_t effect = t.effect())
		civ3::call_method(c, civ3_animator_remove_animation, civ3::globals::animator, {effect, 1});
	t.effect() = 0;
	if (t.version() >= Tile::current_version && civ3::save_minor(c) < first_minor_without_gap)
		offset += gap_before_view;
	// The scenario's old_format, by its own name, which the tester needs.
	civ3::direct<civ3::tile::upgrade>(c, t, rc::rd8(c.mem, civ3::globals::scenario_old_format) != 0);
	set_block(c, t, 3);
	const uint32_t r = civ3::call_method(c, civ3_dataio_read, t.io().addr, {bytes + offset});
	if (!r) return 0;
	t.unit() = -1;
	return r + offset;
}
