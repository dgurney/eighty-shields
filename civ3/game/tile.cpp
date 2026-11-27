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
Tile tile_of(civ3::DataIO io) {
	return civ3::containing<Tile>(io, offsetof(Tile::Layout, io));
}

// The blocks of the four records.
constexpr civ3::SavedRange<Tile> blocks[4] = {
	CIV3_SAVED(Tile, rivers, unknown_24),
	CIV3_SAVED(Tile, flags, flags),
	CIV3_SAVED(Tile, unknown_34, unknown_34),
	CIV3_SAVED(Tile, explored, radar_cover),
};

void set_block(const Tile& t, int k) { t.io().set_block(t, blocks[k]); }

} // namespace

// The constructor: the base's (with the ocean's terrain), the DataIO's, the
// vtables, no effect, and the FOURCC "TILE".
civ3::Tile civ3::game::tile_construct(const civ3::Tile t) {
	civ3::game::tile_base_construct(t);
	civ3::engine::dataio_construct(t.io());
	t.vtable() = CIV3_VTABLE(tile_vtable);
	t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	t.effect() = 0;
	t.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
	return t;
}
// The base's constructor: its vtable, and reset to ocean.
civ3::Tile civ3::game::tile_base_construct(const civ3::Tile t) {
	t.vtable() = CIV3_VTABLE(tile_base_vtable);
	// Reset checks for flood plain before it clears these flags. In the
	// base constructor its terrain setter only writes that same word.
	t.flags()[Tile::terrain] = 0;
	civ3::tile::base::reset(t, ocean);
	return t;
}
namespace civ3::tile {

// The base's: no rivers, the base's fields cleared (a flood plain becomes
// desert first), the record's version, and the terrain set to `type`,
// through the vtable as the original calls it.
void base::reset(Tile t, int32_t type) {
	// 6, which set_stage stores as 0, as it does any value but 2 to 4.
	t.set_stage(6);
	t.rivers() = 0;
	t.clear_flags(static_cast<int32_t>(Tile::features), river_features, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
	if (static_cast<uint32_t>(t.terrain_type()) == Tile::flood_plain)
		t.set_terrain(static_cast<int32_t>(Tile::desert));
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
	base::set_terrain_at(t, type, -1, -1);
	t.set_unknown_34(0);
	t.shake() = 0;
}

// The tile's: the players' view of the tile cleared, its effect released,
// then the base's reset.
void reset(Tile t, int32_t type) {
	t.explored() = 0;
	for (uint32_t k = 0; k < 3; ++k) t.visible()[k] = 0;
	t.sight_mask() = 0;
	t.visible_by_recon() = 0;
	t.radar_cover() = 0;
	for (uint32_t k = 0; k < 32; ++k) t.seen_overlays()[k] = 0;
	t.city_area() = -1;
	for (uint32_t k = 0; k < 32; ++k) t.connected_city()[k] = -1;
	if (const gaddr<TileEffect> effect = t.effect())
		civ3::ui::animator_remove_animation(civ3::the_animator(), civ3::TileEffect(effect), 1);
	t.effect() = 0;
	base::reset(t, type);
}

void destruct(Tile t) {
	t.vtable() = CIV3_VTABLE(tile_vtable);
	t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
	if (const gaddr<TileEffect> effect = t.effect())
		civ3::ui::animator_remove_animation(civ3::the_animator(), civ3::TileEffect(effect), 1);
	t.effect() = 0;
	civ3::engine::dataio_destruct(t.io());
	civ3::tile::base::destruct(t);
}

} // namespace civ3::tile

// The records' size, each record's with its header.
uint32_t civ3::game::tile_record_size(DataIO io) {
	const Tile t = tile_of(io);
	uint32_t total = 0;
	for (int k = 0; k < 4; ++k) {
		set_block(t, k);
		total += civ3::engine::dataio_record_size(t.io());
	}
	return total;
}
// write(bytes): the four records, one after the other. Returns the bytes
// written, as far as the first record that fails: 0 if the first does.
uint32_t civ3::game::tile_write(DataIO io, gaddr<void> bytes) {
	const Tile t = tile_of(io);
	uint32_t written = 0;
	for (int k = 0; k < 4; ++k) {
		const uint32_t n = civ3::write_saved_record(io, t, blocks[k], Bytes(bytes + written));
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
uint32_t civ3::game::tile_read(DataIO io, gaddr<void> bytes) {
	const Tile t = tile_of(io);
	const uint32_t n = civ3::read_saved_record(io, t, blocks[0], Bytes(bytes));
	if (!n) return 0;
	if (civ3::save_major() < first_major_with_version) t.version() = 0;
	Field<int32_t> known = tile_record_version();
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
		const uint32_t r = civ3::read_saved_record(io, t, blocks[1], Bytes(bytes + n));
		if (!r) return 0;
		offset += r;
	}
	if (t.version() >= 5) {
		const uint32_t r = civ3::read_saved_record(io, t, blocks[2], Bytes(bytes + offset));
		if (!r) return 0;
		offset += r;
	}
	if (const civ3::gaddr<civ3::TileEffect> effect = t.effect())
		civ3::ui::animator_remove_animation(civ3::the_animator(), civ3::TileEffect(effect), 1);
	t.effect() = 0;
	if (t.version() >= Tile::current_version && civ3::save_minor() < first_minor_without_gap)
		offset += gap_before_view;
	// The scenario's old_format, by its own name, which the tester needs.
	civ3::tile::upgrade(t, civ3::the_scenario().old_format().get() != 0);
	const uint32_t r = civ3::read_saved_record(io, t, blocks[3], Bytes(bytes + offset));
	if (!r) return 0;
	t.unit() = -1;
	return r + offset;
}

