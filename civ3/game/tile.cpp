// The tile's constructor, its base's constructor and reset, its own reset
// (the vtable's), and its records' write, read and size (docs/re/map.md,
// "Tiles"). The code is the same in both releases but for the constructor's
// scheduling.
//
// The record functions are the DataIO's methods, so they get the DataIO at
// 0x3c in ecx. They leave below the stack what later code reads of the
// original's frames (tools/recomp/data/kept.json), and call at the
// original's depths with the callee-saved registers the original holds
// there, which the callees save.

#include "civ3/game/map.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(tile_base_construct);
CIV3_HAND_WRITTEN(tile_base_reset);
CIV3_RECOMPILED(tile_base_set_terrain_at);
CIV3_RECOMPILED(tile_upgrade);
CIV3_RECOMPILED(tile_effects_remove);

namespace {

using civ3::Holding;
using civ3::Tile;
using rc::Cpu;

// MMIO_TOUPPER, which the FOURCC is made with.
constexpr uint32_t mmio_toupper = 0x10;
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

uint32_t field(const Tile& t, uint32_t offset) { return t.addr + offset; }

// The blocks of the four records, as set_block takes them: the first and
// the last field, and the last's size.
struct Block {
	uint32_t first, last, last_size;
};
constexpr Block blocks[4] = {
	{offsetof(Tile::Layout, rivers), offsetof(Tile::Layout, unknown_24), 4},
	{offsetof(Tile::Layout, flags), offsetof(Tile::Layout, flags), 0xc},
	{offsetof(Tile::Layout, unknown_34), offsetof(Tile::Layout, unknown_34), 4},
	{offsetof(Tile::Layout, explored), offsetof(Tile::Layout, unknown_d4), 4},
};

void set_block(Cpu& c, uint32_t depth, const Tile& t, int k) {
	civ3::method_at(c, depth, civ3_dataio_set_block, t.io().addr,
	                {field(t, blocks[k].first), field(t, blocks[k].last), blocks[k].last_size});
}

} // namespace

// The constructor: the base's (with the ocean's terrain), the DataIO's, the
// vtables, no effect, and the FOURCC "TILE".
CIV3_THISCALL(tile_construct, 0) {
	constexpr uint32_t depth = 0x18;
	const Tile t(c, c.ecx);
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::tile_construct_unwind);
	const Holding esi(c, &Cpu::esi, t.addr);
	civ3::method_at(c, depth, civ3_tile_base_construct, t.addr);
	registration.state(0);
	const Holding edi(c, &Cpu::edi, t.io().addr);
	civ3::method_at(c, depth, civ3_dataio_construct, t.io().addr);
	t.vtable() = civ3::globals::tile_vtable;
	t.io().vtable() = civ3::globals::tile_dataio_vtable;
	t.effect() = 0;
	t.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_tile, mmio_toupper});
	return t.addr;
}

// The base's constructor: its vtable, and reset to ocean.
CIV3_THISCALL(tile_base_construct, 0) {
	const Tile t(c, c.ecx);
	const Holding esi(c, &Cpu::esi, t.addr);
	t.vtable() = civ3::globals::tile_base_vtable;
	civ3::method_at(c, 4, civ3_tile_base_reset, t.addr, {ocean});
	return t.addr;
}

// The base's reset(type): no rivers, the base's fields cleared (a flood
// plain becomes desert first), the record's version, and the terrain set to
// `type`, through the vtable as the original calls it. Returns what the last
// method returns.
CIV3_THISCALL(tile_base_reset, 1) {
	constexpr uint32_t depth = 0xc;
	const Tile t(c, c.ecx);
	const uint32_t type = A(0);
	const Holding esi(c, &Cpu::esi, t.addr);
	// 6, which set_stage stores as 0, as it does any value but 2 to 4.
	civ3::virtual_at(c, depth, t.addr, Tile::set_stage, {6});
	const Holding edi(c, &Cpu::edi, 0xFFFFFFFFu), ebx(c, &Cpu::ebx, 0);
	t.rivers() = 0;
	civ3::virtual_at(c, depth, t.addr, Tile::clear_flags, {Tile::features, river_features, nowhere, nowhere});
	if (civ3::virtual_at(c, depth, t.addr, Tile::terrain_type) == Tile::flood_plain)
		civ3::virtual_at(c, depth, t.addr, Tile::set_terrain, {Tile::desert});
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
	t.unknown_22() = -1;
	t.unknown_24() = 0;
	t.version() = Tile::current_version;
	civ3::method_at(c, depth, civ3_tile_base_set_terrain_at, t.addr, {type, nowhere, nowhere});
	const uint32_t result = civ3::virtual_at(c, depth, t.addr, Tile::set_unknown_34, {0});
	t.unknown_38() = 0;
	return result;
}

// reset(type), the vtable's: the players' view of the tile cleared, its
// effect released, then the base's reset.
CIV3_THISCALL(tile_reset, 1) {
	constexpr uint32_t depth = 0xc;
	const Tile t(c, c.ecx);
	const uint32_t type = A(0);
	t.explored() = 0;
	for (uint32_t k = 0; k < 3; ++k) t.visible()[k] = 0;
	t.unknown_68() = 0;
	t.visible_too() = 0;
	t.unknown_d4() = 0;
	for (uint32_t k = 0; k < 32; ++k) t.seen_overlays()[k] = 0;
	t.city_area() = -1;
	for (uint32_t k = 0; k < 32; ++k) t.connected_city()[k] = -1;
	// What the string stores leave in edi.
	const Holding esi(c, &Cpu::esi, t.addr), ebx(c, &Cpu::ebx, 0),
		edi(c, &Cpu::edi, t.seen_overlays().addr);
	if (const uint32_t effect = t.effect())
		civ3::method_at(c, depth, civ3_tile_effects_remove, civ3::globals::tile_effects, {effect, 1});
	t.effect() = 0;
	return civ3::method_at(c, depth, civ3_tile_base_reset, t.addr, {type});
}

// The records' size, each record's with its header.
CIV3_THISCALL(tile_record_size, 0) {
	constexpr uint32_t depth = 8;
	const Tile t = tile_of(c);
	const Holding esi(c, &Cpu::esi, t.io().addr);
	uint32_t total = 0;
	for (int k = 0; k < 4; ++k) {
		// edi holds the sum of the records before.
		const Holding edi(c, &Cpu::edi, k ? total : c.edi);
		set_block(c, depth, t, k);
		total += civ3::method_at(c, depth, civ3_dataio_record_size, t.io().addr);
	}
	return total;
}

// write(bytes): the four records, one after the other. Returns the bytes
// written, as far as the first record that fails: 0 if the first does.
CIV3_THISCALL(tile_write, 1) {
	constexpr uint32_t depth = 0x10;
	const Tile t = tile_of(c);
	const uint32_t bytes = A(0);
	const Holding esi(c, &Cpu::esi, t.io().addr), ebp(c, &Cpu::ebp, 0);
	uint32_t written = 0;
	for (int k = 0; k < 4; ++k) {
		// ebx holds `bytes` from the first write on, and edi what is written.
		const Holding ebx(c, &Cpu::ebx, k ? bytes : c.ebx), edi(c, &Cpu::edi, k ? written : c.edi);
		set_block(c, depth, t, k);
		const Holding ebx_write(c, &Cpu::ebx, bytes);
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, t.io().addr, {bytes + written});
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
	constexpr uint32_t depth = 0x10;
	const Tile t = tile_of(c);
	const uint32_t bytes = A(0);
	const Holding esi(c, &Cpu::esi, t.io().addr);
	set_block(c, depth, t, 0);
	uint32_t n;
	{
		const Holding ebx(c, &Cpu::ebx, bytes);
		n = civ3::method_at(c, depth, civ3_dataio_read, t.io().addr, {bytes});
	}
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
	// ebx holds `bytes`, ebp the offset of the next record, and edi what
	// the second record's read leaves in it.
	const Holding ebx(c, &Cpu::ebx, bytes), ebp(c, &Cpu::ebp, n);
	uint32_t offset = n, edi = n;
	if (t.version() >= 3) {
		const Holding hold(c, &Cpu::edi, edi);
		set_block(c, depth, t, 1);
		c.edi = edi = bytes + n;
		const uint32_t r = civ3::method_at(c, depth, civ3_dataio_read, t.io().addr, {edi});
		if (!r) return 0;
		c.ebp = offset += r;
	}
	if (t.version() >= 5) {
		const Holding hold(c, &Cpu::edi, edi);
		set_block(c, depth, t, 2);
		const uint32_t r = civ3::method_at(c, depth, civ3_dataio_read, t.io().addr, {bytes + offset});
		if (!r) return 0;
		c.ebp = offset += r;
	}
	const Holding hold(c, &Cpu::edi, t.addr);
	if (const uint32_t effect = t.effect())
		civ3::method_at(c, depth, civ3_tile_effects_remove, civ3::globals::tile_effects, {effect, 1});
	t.effect() = 0;
	if (t.version() >= Tile::current_version && civ3::save_minor(c) < first_minor_without_gap)
		c.ebp = offset += gap_before_view;
	// The scenario's old_format, by its own name, which the tester needs.
	civ3::method_at(c, depth, civ3_tile_upgrade, t.addr, {rc::rd8(c.mem, civ3::globals::scenario_old_format)});
	set_block(c, depth, t, 3);
	const uint32_t r = civ3::method_at(c, depth, civ3_dataio_read, t.io().addr, {bytes + offset});
	if (!r) return 0;
	t.unit() = -1;
	return r + offset;
}
