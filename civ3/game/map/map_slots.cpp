// The map's vtable's small slots and those of its base (0x006707d0) that the
// map keeps: its tiles' allocation, making and freeing, its count of each
// resource, the generation's preparation, and the slots that only pass a
// call on.

#include "civ3/engine/drawing.h"
#include "civ3/globals.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/interface.h"
#include "civ3/game/source_literals.h"
#include "civ3/classes.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/scenario_life.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <limits>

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

// The tiles kept and reset to ocean where the count is the map's; else the
// old ones freed and `count` new ones made by slot 0x4c, all freed again
// where that fails. The count is kept to 16 bits, and the map's unknown_160
// is its square root. A count of 0 frees the tiles and answers false.
uint32_t civ3::MapBase::allocate_tiles(civ3::GameState& rules_state, uint32_t count) {
	Map* map = static_cast<civ3::Map*>(this);
	const uint16_t n = static_cast<uint16_t>(count);
	if (n == map->tile_count) {
		for (uint32_t i = 0; i < map->tile_count; ++i)
			map->tile_unchecked(static_cast<int32_t>(i))->reset(rules_state, ocean);
		return true;
	}
	map->free_tiles();
	map->tile_count = n;
	map->unknown_160 = static_cast<int32_t>(engine::integer_square_root(static_cast<int32_t>(n)));
	if (!map->tile_count) return false;
	map->tiles = static_cast<Tile**>(crt::operator_new(static_cast<uint32_t>(map->tile_count) * sizeof(Tile*)));
	const bool made = static_cast<uint8_t>(map->make_tiles(rules_state, map->tiles)) != 0;
	if (!made) map->free_tiles();
	return made;
}

// Half the map's width times its height, halved towards zero.
uint32_t civ3::MapBase::allocate_tiles_for_size(civ3::GameState& rules_state) {
	Map* map = static_cast<civ3::Map*>(this);
	const int32_t area = static_cast<int32_t>(static_cast<uint32_t>(map->height) * static_cast<uint32_t>(map->width));
	return map->allocate_tiles(rules_state, static_cast<uint32_t>(area / 2));
}

uint16_t civ3::MapBase::tile_count_for_dimensions() const {
	if (width <= 0 || height <= 0 || (width & 1)) return 0;
	const int64_t count = int64_t{width / 2} * height;
	if (count > std::numeric_limits<uint16_t>::max()) return 0;
	return static_cast<uint16_t>(count);
}

int32_t civ3::Map::city_site_value(civ3::GameState& rules_state, int32_t x, int32_t y) {
	return rules_state.game.city_site_value(rules_state, x, y, no_player, true, static_cast<int32_t*>(nullptr));
}

void civ3::Map::progress() {
	civ3::game::the_interface().progress(1, nullptr);
}

// Each tile deleted through its vtable, then the array; no tiles either way.
void civ3::MapBase::free_tiles() {
	MapBase* map = this;
	if (map->tiles) {
		for (uint32_t i = 0; i < map->tile_count; ++i) {
			if (Tile* t = map->tiles[i]) {
				t->scalar_deleting_destructor(1);
				map->tiles[i] = nullptr;
			}
		}
		crt::operator_delete(map->tiles);
		map->tiles = nullptr;
	}
	map->tile_count = 0;
}

bool civ3::Map::zoomed(civ3::GameState& rules_state) {
	return rules_state.scenario.map_zoomed != 0;
}

Tile* civ3::Map::tile_xy_forward(int32_t x, int32_t y) {
	Map* map = this;
	return map->tile_xy(x, y);
}

// A tile constructed in each of `count` new blocks of the heap, the tile's
// constructor inlined; a block that fails is a null tile. Answers false for
// no array or where a block failed.
uint8_t civ3::Map::make_tiles(civ3::GameState& rules_state, Tile** tiles) {
	Map* map = this;
	bool failed = !tiles;
	if (failed) return false;
	for (uint32_t i = 0; i < map->tile_count; ++i) {
		Tile* made = nullptr;
		if (Tile* block{static_cast<Tile*>(crt::operator_new(sizeof(Tile)))}) {
			made = new (block) Tile(rules_state);
		}
		failed |= !made;
		tiles[i] = made;
	}
	return !failed;
}

// The base's: a tile's base in each block. Answers 1 for all made, else 0.
uint8_t civ3::MapBase::make_tiles(civ3::GameState& rules_state, Tile** tiles) {
	Map* map = static_cast<civ3::Map*>(this);
	bool failed = !tiles;
	if (!failed) {
		for (uint32_t i = 0; i < map->tile_count; ++i) {
			Tile* made = nullptr;
			if (Tile* block{static_cast<Tile*>(crt::operator_new(sizeof(Tile)))})
				made = static_cast<Tile*>(new (block) TileBase(rules_state));
			tiles[i] = made;
			failed |= !made;
		}
	}
	return failed ? 0 : 1;
}

// The resources' counts made anew, one per GOOD record, all 0; the tiles
// made for the map's size (slot 0x4) and its wraps set to 5 (both ways,
// and bit 2 [what: not known]). True where the tiles' allocation failed.
uint8_t civ3::MapBase::prepare_generation(civ3::GameState& rules_state) {
	Map* map = static_cast<civ3::Map*>(this);
	const uint32_t goods = map->scenario_record(rules_state, good_tag, static_cast<int32_t>(0xffffffffu), nullptr);
	if (map->resource_counts) {
		crt::operator_delete(map->resource_counts);
		map->resource_counts = nullptr;
	}
	if (goods) {
		map->resource_counts = static_cast<int32_t*>(crt::operator_new(goods * 4));
		for (uint32_t k = 0; k < goods; ++k) map->resource_counts[k] = 0;
	}
	const auto made = static_cast<uint8_t>(map->allocate_tiles_for_size(rules_state));
	map->wrap_flags = 5;
	return made == 0 ? 1 : 0;
}

uint8_t civ3::Map::prepare_generation(civ3::GameState& rules_state) {
	Map* map = this;
	const uint8_t ok = map->MapBase::prepare_generation(rules_state);
	rules_state.trade_net.set_up(rules_state);
	return ok;
}

int32_t civ3::Map::resource_count(int32_t resource) {
	Map* map = this;
	return map->resource_counts[resource];
}

void civ3::Map::set_resource_count(int32_t resource, int32_t count) {
	Map* map = this;
	map->resource_counts[resource] = count;
}

// The counts made anew, one per GOOD record, of the tiles' resources that
// are below the count; the original clears the new array twice.
void civ3::Map::alloc_resource_counts(civ3::GameState& rules_state) {
	Map* map = this;
	const uint32_t goods = map->scenario_record(rules_state, good_tag, static_cast<int32_t>(0xffffffffu), nullptr);
	if (map->resource_counts) {
		crt::operator_delete(map->resource_counts);
		map->resource_counts = nullptr;
	}
	if (goods) map->resource_counts = static_cast<int32_t*>(crt::operator_new(goods * 4));
	for (uint32_t k = 0; k < goods; ++k) map->resource_counts[k] = 0;
	for (uint32_t i = 0; i < map->tile_count; ++i) {
		Tile* t = map->tile_unchecked(static_cast<int32_t>(i));
		const int32_t r = static_cast<int32_t>(t->get_resource());
		if (r != -1 && r < static_cast<int32_t>(goods)) ++map->resource_counts[r];
	}
}

// The count of the map's landmasses, compared signed by the original's callers.
int32_t civ3::Map::continent_count() {
	if (const uint16_t n = stored_continent_count) return n;
	const uint32_t free = static_cast<uint32_t>(landmasses.free_count);
	const uint32_t last = static_cast<uint32_t>(landmasses.last);
	return static_cast<int32_t>(last - free + 1);
}

// The scenario's record lookup, whichever map it is asked of.
uint32_t civ3::Map::scenario_record(civ3::GameState& rules_state, uint32_t tag, int32_t index, void** out) {
	return static_cast<uint32_t>(rules_state.scenario.record(rules_state, tag, index, out));
}

