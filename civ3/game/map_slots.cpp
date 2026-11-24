// The map's vtable's small slots and those of its base (0x006707d0) that the
// map keeps: its tiles' allocation, making and freeing, its count of each
// resource, the generation's preparation, and the slots that only pass a
// call on.

#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/native/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/scenario_life.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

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
			map.tile_unchecked(c, static_cast<int32_t>(i)).reset(c, ocean);
		return true;
	}
	map.free_tiles(c);
	map.tile_count() = n;
	map.unknown_160() = static_cast<int32_t>(direct<engine::integer_square_root>(c, static_cast<int32_t>(n)));
	if (!map.tile_count()) return false;
	map.tiles().set(direct<crt::operator_new>(c, u32(map.tile_count()) * 4).addr);
	const bool made = static_cast<uint8_t>(map.make_tiles(c, gaddr<gaddr<Tile>>(map.tiles().get()))) != 0;
	if (!made) map.free_tiles(c);
	return made;
}

// Half the map's width times its height, halved towards zero.
uint32_t allocate_tiles_for_size(Cpu& c, Map map) {
	const int32_t area = static_cast<int32_t>(u32(map.height()) * u32(map.width()));
	return map.allocate_tiles(c, u32(area / 2));
}

int32_t city_site_value(Cpu& c, Map, int32_t x, int32_t y) {
	return direct<ai::city_site_value>(c, the_game(c), x, y, no_player, true, gaddr<int32_t>(0));
}

uint32_t progress_step(Cpu& c, Map) { return (civ3::direct<civ3::ui::message_log_progress>(c,
	civ3::the_main_gui(c), 1, 0), civ3::previous_result(c)); }

// Each tile deleted through its vtable, then the array; no tiles either way.
void free_tiles(Cpu& c, Map map) {
	if (map.tiles()) {
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			if (const uint32_t t = map.tiles()[i].get()) {
				::civ3::Tile(c, t).scalar_deleting_destructor(c, 1);
				map.tiles()[i] = nullptr;
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(map.tiles().get()));
		map.tiles().set(0);
	}
	map.tile_count() = 0;
}

uint8_t zoomed(Cpu& c, Map) { return civ3::the_scenario(c).map_zoomed().get(); }

uint32_t tile_xy_forward(Cpu& c, Map map, int32_t x, int32_t y) {
	return map.tile_xy(c, x, y).addr;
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
			civ3::direct<civ3::game::tile_base_construct>(c, civ3::Tile(c, t.addr));
			civ3::direct<civ3::engine::dataio_construct>(c, t.io());
			t.vtable() = CIV3_VTABLE(tile_vtable);
			t.io().vtable() = CIV3_VTABLE(tile_dataio_vtable).addr;
			t.effect() = 0;
			t.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_tile.get()), true);
			made = t.addr;
		}
		failed |= made == 0;
		civ3::elements(c, tiles)[i] = made;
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
				made = civ3::direct<civ3::game::tile_base_construct>(c, civ3::Tile(c, block)).addr;
			civ3::elements(c, tiles)[i] = made;
			failed |= made == 0;
		}
	}
	return failed ? 0 : 1;
}

// The resources' counts made anew, one per GOOD record, all 0; the tiles
// made for the map's size (slot 0x4) and its wraps set to 5 (both ways,
// and bit 2 [what: not known]). True where the tiles' allocation failed.
uint8_t base_prepare_generation(Cpu& c, Map map) {
	const uint32_t goods = map.scenario_record(c, good_tag, static_cast<int32_t>(0xffffffffu), 0);
	if (map.resource_counts()) {
		direct<crt::operator_delete>(c, gaddr<void>(map.resource_counts().get()));
		map.resource_counts().set(0);
	}
	if (goods) {
		map.resource_counts().set(direct<crt::operator_new>(c, goods * 4).addr);
		for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	}
	const auto made = static_cast<uint8_t>(map.allocate_tiles_for_size(c));
	map.wrap_flags() = 5;
	return made == 0 ? 1 : 0;
}

uint8_t prepare_generation(Cpu& c, Map map) {
	const uint8_t ok = direct<base_prepare_generation>(c, map);
	civ3::direct<civ3::trade_net::set_up>(c, civ3::the_trade_net(c));
	return ok;
}

int32_t resource_count(Cpu&, Map map, int32_t resource) { return map.resource_counts()[u32(resource)]; }

void set_resource_count(Cpu&, Map map, int32_t resource, int32_t count) {
	map.resource_counts()[u32(resource)] = count;
}

// The counts made anew, one per GOOD record, of the tiles' resources that
// are below the count; the original clears the new array twice.
void alloc_resource_counts(Cpu& c, Map map) {
	const uint32_t goods = map.scenario_record(c, good_tag, static_cast<int32_t>(0xffffffffu), 0);
	if (map.resource_counts()) {
		direct<crt::operator_delete>(c, gaddr<void>(map.resource_counts().get()));
		map.resource_counts().set(0);
	}
	if (goods) map.resource_counts().set(direct<crt::operator_new>(c, goods * 4).addr);
	for (uint32_t k = 0; k < goods; ++k) map.resource_counts()[k] = 0;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t(c, map.tile_unchecked(c, static_cast<int32_t>(i)).addr);
		const int32_t r = static_cast<int32_t>(::civ3::Tile(c, t.addr).get_resource(c));
		if (r != -1 && r < static_cast<int32_t>(goods)) ++map.resource_counts()[u32(r)];
	}
}

int32_t continent_count_of(Cpu&, Map map) { return continent_count(map); }

// The scenario's record lookup, whichever map it is asked of.
uint32_t scenario_record_of(Cpu& c, Map, uint32_t tag, int32_t index, gaddr<uint32_t> out) {
	return u32(direct<scenario::record>(c, civ3::the_scenario(c), tag, index, out));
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
