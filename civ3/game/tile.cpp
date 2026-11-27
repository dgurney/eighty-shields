// The tile's constructor, its base's constructor and reset, its own reset
// (the vtable's), and its records' write, read and size. The vtable's other
// methods are in civ3/game/tile_methods.cpp.
//
// The record functions are the DataIO's methods, so they get the DataIO at
// 0x3c in ecx.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/native/tile.h"
#include "civ3/ui/animator.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/game/map.h"
#include "civ3/game/save.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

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
Tile tile_of(const Cpu&, civ3::DataIO io) {
	return civ3::containing<Tile>(io, offsetof(Tile::Layout, io));
}

// The blocks of the four records.
constexpr civ3::SavedRange<Tile> blocks[4] = {
	CIV3_SAVED(Tile, rivers, unknown_24),
	CIV3_SAVED(Tile, flags, flags),
	CIV3_SAVED(Tile, unknown_34, unknown_34),
	CIV3_SAVED(Tile, explored, radar_cover),
};

void set_block(Cpu& c, const Tile& t, int k) { t.io().set_block(c, t, blocks[k]); }

} // namespace

// The constructor: the base's (with the ocean's terrain), the DataIO's, the
// vtables, no effect, and the FOURCC "TILE".
civ3::Tile civ3::game::tile_construct(rc::Cpu& c, const civ3::Tile t) {
	civ3::direct<civ3::game::tile_base_construct>(c, t);
	civ3::direct<civ3::engine::dataio_construct>(c, t.io());
	t.vtable() = CIV3_VTABLE(tile_vtable);
	t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	t.effect() = 0;
	t.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
	return t;
}
CIV3_ADAPTER(tile_construct, civ3::game::tile_construct);

// The base's constructor: its vtable, and reset to ocean.
civ3::Tile civ3::game::tile_base_construct(rc::Cpu& c, const civ3::Tile t) {
	t.vtable() = CIV3_VTABLE(tile_base_vtable);
	// Reset checks for flood plain before it clears these flags. In the
	// base constructor its terrain setter only writes that same word.
	t.flags()[Tile::terrain] = 0;
	civ3::direct<civ3::tile::base::reset>(c, t, ocean);
	return t;
}
CIV3_ADAPTER(tile_base_construct, civ3::game::tile_base_construct);

namespace civ3::tile {

// The base's: no rivers, the base's fields cleared (a flood plain becomes
// desert first), the record's version, and the terrain set to `type`,
// through the vtable as the original calls it.
void base::reset(Cpu& c, Tile t, int32_t type) {
	// 6, which set_stage stores as 0, as it does any value but 2 to 4.
	t.set_stage(c, 6);
	t.rivers() = 0;
	t.clear_flags(c, static_cast<int32_t>(Tile::features), river_features, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
	if (static_cast<uint32_t>(t.terrain_type(c)) == Tile::flood_plain)
		t.set_terrain(c, static_cast<int32_t>(Tile::desert));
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
	t.set_unknown_34(c, 0);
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
	if (const gaddr<TileEffect> effect = t.effect())
		civ3::direct<civ3::ui::animator_remove_animation>(c, civ3::the_animator(c), civ3::TileEffect(c, effect), 1);
	t.effect() = 0;
	civ3::direct<base::reset>(c, t, type);
}

void destruct(Cpu& c, Tile t) {
	t.vtable() = CIV3_VTABLE(tile_vtable);
	t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	if (const gaddr<TileEffect> effect = t.effect())
		civ3::direct<civ3::ui::animator_remove_animation>(c, civ3::the_animator(c), civ3::TileEffect(c, effect), 1);
	t.effect() = 0;
	civ3::direct<civ3::engine::dataio_destruct>(c, t.io());
	civ3::direct<civ3::tile::base::destruct>(c, t);
}

} // namespace civ3::tile

CIV3_ADAPTER(tile_base_reset, civ3::tile::base::reset);
CIV3_ADAPTER(tile_destruct, civ3::tile::destruct);
CIV3_ADAPTER(tile_reset, civ3::tile::reset);

// The records' size, each record's with its header.
uint32_t civ3::game::tile_record_size(rc::Cpu& c, DataIO io) {
	const Tile t = tile_of(c, io);
	uint32_t total = 0;
	for (int k = 0; k < 4; ++k) {
		set_block(c, t, k);
		total += civ3::direct<civ3::engine::dataio_record_size>(c, t.io());
	}
	return total;
}
CIV3_ADAPTER(tile_record_size, civ3::game::tile_record_size);

// write(bytes): the four records, one after the other. Returns the bytes
// written, as far as the first record that fails: 0 if the first does.
uint32_t civ3::game::tile_write(rc::Cpu& c, DataIO io, gaddr<void> bytes) {
	const Tile t = tile_of(c, io);
	uint32_t written = 0;
	for (int k = 0; k < 4; ++k) {
		const uint32_t n = civ3::write_saved_record(c, io, t, blocks[k], Bytes(c, bytes + written));
		if (!n) return written;
		written += n;
	}
	return written;
}

CIV3_ADAPTER(tile_write, civ3::game::tile_write);

// read(bytes): the four records, the second from version 3 on and the third
// from 5 (a tile read before the save format 0x16 is version 0). The first
// tile read sets the version that the others are read as (a negative one
// as 0), tile_record_version, unless it is set. Then the effect released,
// the upgrade from an older version, the fourth record, and no unit, which
// the game puts back later. Returns the bytes read, or 0 if a record fails.
uint32_t civ3::game::tile_read(rc::Cpu& c, DataIO io, gaddr<void> bytes) {
	const Tile t = tile_of(c, io);
	const uint32_t n = civ3::read_saved_record(c, io, t, blocks[0], Bytes(c, bytes));
	if (!n) return 0;
	if (civ3::save_major(c) < first_major_with_version) t.version() = 0;
	Field<int32_t> known = tile_record_version(c);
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
		const uint32_t r = civ3::read_saved_record(c, io, t, blocks[1], Bytes(c, bytes + n));
		if (!r) return 0;
		offset += r;
	}
	if (t.version() >= 5) {
		const uint32_t r = civ3::read_saved_record(c, io, t, blocks[2], Bytes(c, bytes + offset));
		if (!r) return 0;
		offset += r;
	}
	if (const civ3::gaddr<civ3::TileEffect> effect = t.effect())
		civ3::direct<civ3::ui::animator_remove_animation>(c, civ3::the_animator(c), civ3::TileEffect(c, effect), 1);
	t.effect() = 0;
	if (t.version() >= Tile::current_version && civ3::save_minor(c) < first_minor_without_gap)
		offset += gap_before_view;
	// The scenario's old_format, by its own name, which the tester needs.
	civ3::direct<civ3::tile::upgrade>(c, t, civ3::the_scenario(c).old_format().get() != 0);
	const uint32_t r = civ3::read_saved_record(c, io, t, blocks[3], Bytes(c, bytes + offset));
	if (!r) return 0;
	t.unit() = -1;
	return r + offset;
}

CIV3_ADAPTER(tile_read, civ3::game::tile_read);
