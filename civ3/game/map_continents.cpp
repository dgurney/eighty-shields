// The map's landmasses put in order (civ3/include/civ3/game/map.h): the
// list's landmasses copied into the map's records and the list emptied,
// then their numbers sorted and the tiles renumbered.

#include "civ3/crt/runtime.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(map_make_continents);
CIV3_HAND_WRITTEN(map_compare_continents);
CIV3_HAND_WRITTEN(deferred_delete);
CIV3_HAND_WRITTEN(qsort);

namespace {

using civ3::Continent;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

namespace civ3::map {

// The records made anew for the landmasses' count (map_make_continents),
// each of the list's landmasses copied into the next, its land a bool;
// the list's slots freed, each landmass deleted (deferred_delete); then
// the base map's sort, which the original jumps to, its frame in place of
// this one's.
void finish_sorted_continents(rc::Cpu& c, Map map) {
	constexpr uint32_t depth = 0x0c;
	method_at(c, depth, civ3_map_make_continents, map.addr,
	          {virtual_at(c, depth, map.addr, Map::continent_count_slot)});
	const IdList list = map.landmasses();
	uint32_t record = 0;
	for (int32_t i = 0; list.last() >= 0 && i <= list.last(); ++i) {
		const uint32_t item = list.object(i);
		if (!item) continue;
		const Continent from{c.mem, item};
		const Continent to{c.mem, rc::rd32(c.mem, map.continents().addr) + record};
		record += sizeof(Continent::Layout);
		to.tile_count() = from.tile_count();
		to.is_land() = from.is_land() != 0 ? 1 : 0;
	}
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (list.slots().get()) {
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			if (const uint32_t item = list.slots()[u32(i)].item()) method_at(c, depth, civ3_deferred_delete, item);
			list.slots()[u32(i)].item() = 0;
		}
	}
	sort_continents(c, map);
}

// The base map's slot finish_sorted_continents_slot: the landmasses'
// numbers in the order map_compare_continents sorts them (by qsort, of the
// map it compares on, landmass_sort_map), and each tile's landmass
// renumbered to its place in that order.
void sort_continents(rc::Cpu& c, Map map) {
	constexpr uint32_t depth = 0x14;
	const auto count = [&] { return static_cast<int32_t>(virtual_at(c, depth, map.addr, Map::continent_count_slot)); };
	const uint32_t order = direct_at<crt::operator_new>(c, depth, u32(count()) * 4).addr;
	for (int32_t i = 0; i < count(); ++i) rc::wr32(c.mem, order + 4 * u32(i), u32(i));
	rc::wr32(c.mem, globals::landmass_sort_map, map.addr);
	call_at(c, depth, civ3_qsort, {order, u32(count()), 4, entries::map_compare_continents});
	virtual_at(c, depth, map.addr, Map::reorder_continents_slot, {order});
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		for (int32_t j = 0; j < count(); ++j) {
			const Tile tile{c.mem, virtual_at(c, depth, map.addr, Map::tile_unchecked_slot, {u32(t)})};
			const auto landmass = static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass));
			if (int32_t{landmass} != static_cast<int32_t>(rc::rd32(c.mem, order + 4 * u32(j)))) continue;
			const Tile again{c.mem, virtual_at(c, depth, map.addr, Map::tile_unchecked_slot, {u32(t)})};
			virtual_at(c, depth, again.addr, Tile::set_landmass, {u32(j)});
			break;
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));
}

} // namespace civ3::map

CIV3_ADAPTER(map_finish_sorted_continents, civ3::map::finish_sorted_continents);
CIV3_ADAPTER(map_sort_continents, civ3::map::sort_continents);

// map_compare_continents(a, b): qsort's comparison of two landmasses'
// numbers, of the map at landmass_sort_map (its slot continent_slot, asked
// anew for each test): -1 where a's comes first (land before water, then
// the larger), 1 where b's does, else 0.
CIV3_CDECL(map_compare_continents) {
	constexpr uint32_t depth = 0xc;
	const auto continent = [&](uint32_t number_at) {
		const uint32_t map = rc::rd32(c.mem, civ3::globals::landmass_sort_map);
		return civ3::Continent(c, civ3::virtual_at(c, depth, map, civ3::Map::continent_slot, {rc::rd32(c.mem, number_at)}));
	};
	const uint32_t a = A(0), b = A(1);
	{
		const civ3::Continent x = continent(a), y = continent(b);
		if (y.is_land() < x.is_land() || (y.is_land() == x.is_land() && y.tile_count() < x.tile_count())) return 0xffffffff;
	}
	const civ3::Continent x = continent(a), y = continent(b);
	if (y.is_land() > x.is_land() || (y.is_land() == x.is_land() && y.tile_count() > x.tile_count())) return 1;
	return 0;
}
