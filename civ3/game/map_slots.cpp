// The map's vtable's small slots and those of its base (0x006707d0) that the
// map keeps: its tiles' allocation, making and freeing, its count of each
// resource, the generation's preparation, and the slots that only pass a
// call on.

#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(integer_square_root);
CIV3_HAND_WRITTEN(tile_base_construct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(trade_net_set_up);

namespace {

using civ3::Map;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The FOURCC of the GOOD section, which the record lookup takes.
constexpr uint32_t good_tag = 0x444f4f47;
// The terrain that the allocation resets the tiles it keeps to.
constexpr uint32_t ocean = Tile::ocean;
// A city site's test as the map asks it: of no player, fussy, no details.
constexpr int32_t no_player = -1;

} // namespace

namespace civ3::map {

// The tiles kept and reset to ocean where the count is the map's; else the
// old ones freed and `count` new ones made by slot 0x4c, all freed again
// where that fails. The count is kept to 16 bits, and the map's unknown_160
// is its square root. A count of 0 frees the tiles and answers false.
bool allocate_tiles(Cpu& c, Map map, uint32_t count) {
	const uint16_t n = static_cast<uint16_t>(count);
	if (n == map.tile_count()) {
		for (uint32_t i = 0; i < map.tile_count(); ++i)
			civ3::call_virtual(c, map.call_virtual(c, Map::tile_unchecked_slot, {i}), Tile::reset_slot, {ocean});
		return true;
	}
	map.call_virtual(c, Map::free_tiles_slot);
	map.tile_count() = n;
	map.unknown_160() = static_cast<int32_t>(call(c, civ3_integer_square_root, {n}));
	if (!map.tile_count()) return false;
	map.tiles().set(direct<crt::operator_new>(c, u32(map.tile_count()) * 4).addr);
	const bool made = static_cast<uint8_t>(map.call_virtual(c, Map::make_tiles_slot, {map.tiles().get()})) != 0;
	if (!made) map.call_virtual(c, Map::free_tiles_slot);
	return made;
}

// Half the map's width times its height, halved towards zero.
uint32_t allocate_tiles_for_size(Cpu& c, Map map) {
	const int32_t area = static_cast<int32_t>(u32(map.height()) * u32(map.width()));
	return map.call_virtual(c, Map::allocate_tiles_slot, {u32(area / 2)});
}

int32_t city_site_value(Cpu& c, Map, int32_t x, int32_t y) {
	return direct<ai::city_site_value>(c, the_game(c), x, y, no_player, true, gaddr<int32_t>(0));
}

uint32_t progress_step(Cpu& c, Map) { return call_method(c, civ3_message_log_progress, globals::main_gui, {1, 0}); }

// Each tile deleted through its vtable, then the array; no tiles either way.
void free_tiles(Cpu& c, Map map) {
	if (map.tiles()) {
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			if (const uint32_t t = rc::rd32(c.mem, map.tiles().get() + 4 * i)) {
				civ3::call_virtual(c, t, Tile::scalar_deleting_destructor_slot, {1});
				rc::wr32(c.mem, map.tiles().get() + 4 * i, 0);
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(map.tiles().get()));
		map.tiles().set(0);
	}
	map.tile_count() = 0;
}

uint8_t zoomed(Cpu& c, Map) { return rc::rd8(c.mem, globals::map_zoomed); }

uint32_t tile_xy_forward(Cpu& c, Map map, int32_t x, int32_t y) {
	return map.call_virtual(c, Map::tile_xy_slot, {u32(x), u32(y)});
}

// A tile constructed in each of `count` new blocks of the heap, the tile's
// constructor inlined; a block that fails is a null tile. Answers false for
// no array or where a block failed.
bool make_tiles(Cpu& c, Map map, gaddr<uint32_t> tiles) {
	bool failed = !tiles.addr;
	if (failed) return false;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		uint32_t made = 0;
		if (const uint32_t block = direct<crt::operator_new>(c, sizeof(Tile::Layout)).addr) {
			const Tile t(c, block);
			call_method(c, civ3_tile_base_construct, t.addr);
			call_method(c, civ3_dataio_construct, t.io().addr);
			t.vtable() = globals::tile_vtable;
			t.io().vtable() = globals::tile_dataio_vtable;
			t.effect() = 0;
			t.io().fourcc() = civ3::record_code(c.mem + globals::str_tile, true);
			made = t.addr;
		}
		failed |= made == 0;
		rc::wr32(c.mem, tiles.addr + 4 * i, made);
	}
	return !failed;
}

// The base's: a tile's base in each block. Answers 1 for all made, else 0.
uint32_t base_make_tiles(Cpu& c, Map map, gaddr<uint32_t> tiles) {
	bool failed = !tiles.addr;
	if (!failed) {
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			uint32_t made = 0;
			if (const uint32_t block = direct<crt::operator_new>(c, 0x3c).addr)
				made = call_method(c, civ3_tile_base_construct, block);
			rc::wr32(c.mem, tiles.addr + 4 * i, made);
			failed |= made == 0;
		}
	}
	return failed ? 0 : 1;
}

// The resources' counts made anew, one per GOOD record, all 0; the tiles
// made for the map's size (slot 0x4) and its wraps set to 5 (both ways,
// and bit 2 [what: not known]). True where the tiles' allocation failed.
uint8_t base_prepare_generation(Cpu& c, Map map) {
	const uint32_t goods = map.call_virtual(c, Map::scenario_record_slot, {good_tag, 0xffffffffu, 0});
	if (map.resource_counts()) {
		direct<crt::operator_delete>(c, gaddr<void>(map.resource_counts().get()));
		map.resource_counts().set(0);
	}
	if (goods) {
		map.resource_counts().set(direct<crt::operator_new>(c, goods * 4).addr);
		for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	}
	const auto made = static_cast<uint8_t>(map.call_virtual(c, Map::allocate_tiles_for_size_slot));
	map.wrap_flags() = 5;
	return made == 0 ? 1 : 0;
}

uint8_t prepare_generation(Cpu& c, Map map) {
	const uint8_t ok = direct<base_prepare_generation>(c, map);
	call_method(c, civ3_trade_net_set_up, globals::trade_net);
	return ok;
}

int32_t resource_count(Cpu&, Map map, int32_t resource) { return map.resource_counts()[u32(resource)]; }

void set_resource_count(Cpu&, Map map, int32_t resource, int32_t count) {
	map.resource_counts()[u32(resource)] = count;
}

// The counts made anew, one per GOOD record, of the tiles' resources that
// are below the count; the original clears the new array twice.
void alloc_resource_counts(Cpu& c, Map map) {
	const uint32_t goods = map.call_virtual(c, Map::scenario_record_slot, {good_tag, 0xffffffffu, 0});
	if (map.resource_counts()) {
		direct<crt::operator_delete>(c, gaddr<void>(map.resource_counts().get()));
		map.resource_counts().set(0);
	}
	if (goods) map.resource_counts().set(direct<crt::operator_new>(c, goods * 4).addr);
	for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t(c, map.call_virtual(c, Map::tile_unchecked_slot, {i}));
		const int32_t r = static_cast<int32_t>(t.call_virtual(c, Tile::get_resource_slot));
		if (r != -1 && r < static_cast<int32_t>(goods)) ++map.resource_counts()[u32(r)];
	}
}

int32_t continent_count_of(Cpu&, Map map) { return continent_count(map); }

// The scenario's record lookup, whichever map it is asked of.
uint32_t scenario_record_of(Cpu& c, Map, uint32_t tag, int32_t index, gaddr<uint32_t> out) {
	return u32(direct<scenario::record>(c, Scenario(c, globals::scenario), tag, index, out));
}

} // namespace civ3::map

CIV3_ADAPTER(map_allocate_tiles, civ3::map::allocate_tiles);
CIV3_ADAPTER(map_allocate_tiles_for_size, civ3::map::allocate_tiles_for_size);
CIV3_ADAPTER(map_city_site_value, civ3::map::city_site_value);
CIV3_ADAPTER(map_progress_step, civ3::map::progress_step);
CIV3_ADAPTER(map_free_tiles, civ3::map::free_tiles);
CIV3_ADAPTER(map_zoomed_slot, civ3::map::zoomed);
CIV3_ADAPTER(map_tile_xy_forward, civ3::map::tile_xy_forward);
CIV3_ADAPTER(map_make_tiles, civ3::map::make_tiles);
CIV3_ADAPTER(map_base_make_tiles, civ3::map::base_make_tiles);
CIV3_ADAPTER(map_base_prepare_generation, civ3::map::base_prepare_generation);
CIV3_ADAPTER(map_prepare_generation, civ3::map::prepare_generation);
CIV3_ADAPTER(map_resource_count, civ3::map::resource_count);
CIV3_ADAPTER(map_set_resource_count, civ3::map::set_resource_count);
CIV3_ADAPTER(map_alloc_resource_counts, civ3::map::alloc_resource_counts);
CIV3_ADAPTER(map_continent_count, civ3::map::continent_count_of);
CIV3_ADAPTER(map_scenario_record, civ3::map::scenario_record_of);
