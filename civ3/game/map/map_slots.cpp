// The map's vtable's small slots and those of its base (0x006707d0) that the
// map keeps: its tiles' allocation, making and freeing, its count of each
// resource, the generation's preparation, and the slots that only pass a
// call on.

#include "civ3/engine/drawing.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/interface.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/scenario_life.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace {

using civ3::Map;
using civ3::Tile;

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
bool allocate_tiles(Map map, uint32_t count) {
	const uint16_t n = static_cast<uint16_t>(count);
	if (n == map.tile_count()) {
		for (uint32_t i = 0; i < map.tile_count(); ++i)
			map.tile_unchecked(static_cast<int32_t>(i)).reset(ocean);
		return true;
	}
	map.free_tiles();
	map.tile_count() = n;
	map.unknown_160() = static_cast<int32_t>(engine::integer_square_root(static_cast<int32_t>(n)));
	if (!map.tile_count()) return false;
	map.tiles().set(crt::operator_new(static_cast<uint32_t>(map.tile_count()) * sizeof(gaddr<Tile>)).as<gaddr<Tile>>());
	const bool made = static_cast<uint8_t>(map.make_tiles(map.tiles().get())) != 0;
	if (!made) map.free_tiles();
	return made;
}

// Half the map's width times its height, halved towards zero.
uint32_t allocate_tiles_for_size(Map map) {
	const int32_t area = static_cast<int32_t>(static_cast<uint32_t>(map.height()) * static_cast<uint32_t>(map.width()));
	return map.allocate_tiles(static_cast<uint32_t>(area / 2));
}

int32_t city_site_value(Map, int32_t x, int32_t y) {
	return ai::city_site_value(the_game(), x, y, no_player, true, gaddr<int32_t>(nullptr));
}

uint32_t progress_step(Map) { return (civ3::game::the_interface().progress(1, nullptr), 0u); }

// Each tile deleted through its vtable, then the array; no tiles either way.
void free_tiles(Map map) {
	if (map.tiles()) {
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			if (const Tile t = *map.tiles()[i]) {
				t.scalar_deleting_destructor(1);
				map.tiles()[i] = nullptr;
			}
		}
		crt::operator_delete(map.tiles().get());
		map.tiles().set(nullptr);
	}
	map.tile_count() = 0;
}

uint8_t zoomed(Map) { return civ3::the_scenario().map_zoomed().get(); }

Tile tile_xy_forward(Map map, int32_t x, int32_t y) {
	return map.tile_xy(x, y);
}

// A tile constructed in each of `count` new blocks of the heap, the tile's
// constructor inlined; a block that fails is a null tile. Answers false for
// no array or where a block failed.
bool make_tiles(Map map, gaddr<gaddr<Tile>> tiles) {
	bool failed = !tiles;
	if (failed) return false;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		Tile made = Tile::none();
		if (const Tile block{crt::operator_new(sizeof(Tile::Layout)).as<Tile>()}) {
			const Tile t = block;
			civ3::game::tile_base_construct(t);
			civ3::engine::dataio_construct(t.io());
			t.vtable() = CIV3_VTABLE(tile_vtable);
			t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable);
			t.effect() = nullptr;
			t.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
			made = t;
		}
		failed |= !made;
		civ3::elements(tiles)[i] = made;
	}
	return !failed;
}

// The base's: a tile's base in each block. Answers 1 for all made, else 0.
uint32_t base_make_tiles(Map map, gaddr<gaddr<Tile>> tiles) {
	bool failed = !tiles;
	if (!failed) {
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			Tile made = Tile::none();
			if (const Tile block{crt::operator_new(sizeof(Tile::Layout)).as<Tile>()})
				made = civ3::game::tile_base_construct(block);
			civ3::elements(tiles)[i] = made;
			failed |= !made;
		}
	}
	return failed ? 0 : 1;
}

// The resources' counts made anew, one per GOOD record, all 0; the tiles
// made for the map's size (slot 0x4) and its wraps set to 5 (both ways,
// and bit 2 [what: not known]). True where the tiles' allocation failed.
uint8_t base_prepare_generation(Map map) {
	const uint32_t goods = map.scenario_record(good_tag, static_cast<int32_t>(0xffffffffu), nullptr);
	if (map.resource_counts()) {
		crt::operator_delete(map.resource_counts().get());
		map.resource_counts().set(nullptr);
	}
	if (goods) {
		map.resource_counts().set(crt::operator_new(goods * 4).as<int32_t>());
		for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	}
	const auto made = static_cast<uint8_t>(map.allocate_tiles_for_size());
	map.wrap_flags() = 5;
	return made == 0 ? 1 : 0;
}

uint8_t prepare_generation(Map map) {
	const uint8_t ok = base_prepare_generation(map);
	civ3::trade_net::set_up(civ3::the_trade_net());
	return ok;
}

int32_t resource_count(Map map, int32_t resource) { return map.resource_counts()[resource]; }

void set_resource_count(Map map, int32_t resource, int32_t count) {
	map.resource_counts()[resource] = count;
}

// The counts made anew, one per GOOD record, of the tiles' resources that
// are below the count; the original clears the new array twice.
void alloc_resource_counts(Map map) {
	const uint32_t goods = map.scenario_record(good_tag, static_cast<int32_t>(0xffffffffu), nullptr);
	if (map.resource_counts()) {
		crt::operator_delete(map.resource_counts().get());
		map.resource_counts().set(nullptr);
	}
	if (goods) map.resource_counts().set(crt::operator_new(goods * 4).as<int32_t>());
	for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t = map.tile_unchecked(static_cast<int32_t>(i));
		const int32_t r = static_cast<int32_t>(t.get_resource());
		if (r != -1 && r < static_cast<int32_t>(goods)) ++map.resource_counts()[r];
	}
}

int32_t continent_count_of(Map map) { return continent_count(map); }

// The scenario's record lookup, whichever map it is asked of.
uint32_t scenario_record_of(Map, uint32_t tag, int32_t index, gaddr<gaddr<void>> out) {
	return static_cast<uint32_t>(scenario::record(civ3::the_scenario(), tag, index, out));
}

} // namespace civ3::map

