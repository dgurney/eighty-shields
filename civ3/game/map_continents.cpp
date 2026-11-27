// The map's landmasses put in order (civ3/include/civ3/game/map.h): the
// list's landmasses copied into the map's records and the list emptied,
// then their numbers sorted and the tiles renumbered.

#include "civ3/crt/runtime.h"
#include "civ3/game/continents.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Continent;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
CIV3_GLOBAL(landmass_sort_map, landmass_sort_map, civ3::gaddr<Map>);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

namespace civ3::map {

// The records made anew for the landmasses' count (map_make_continents),
// each of the list's landmasses copied into the next, its land a bool;
// the list's slots freed, each landmass deleted (deferred_delete); then
// the base map's sort, which the original jumps to, its frame in place of
// this one's.
void finish_sorted_continents(Map map) {
	civ3::map::make_continents(map, map.continent_count());
	const IdList list = map.landmasses();
	uint32_t record = 0;
	for (int32_t i = 0; list.last() >= 0 && i <= list.last(); ++i) {
		const Continent item = list.at_address<Continent>(list.object(i));
		if (!item) continue;
		const Continent from = item;
		const Continent to = map.continents()[record++];
		to.tile_count() = from.tile_count();
		to.is_land() = from.is_land() != 0 ? 1 : 0;
	}
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (list.slots().get()) {
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			if (const gaddr<IdItem> item = list.slots()[u32(i)].item()) civ3::id_list::deferred_delete(item);
			list.slots()[u32(i)].item() = 0;
		}
	}
	sort_continents(map);
}

// The base map's slot finish_sorted_continents_slot: the landmasses'
// numbers in the order compare_continents sorts them (by qsort, of the map
// it compares on, landmass_sort_map), and each tile's landmass renumbered to
// its place in that order.
void sort_continents(Map map) {
	const auto count = [&] { return map.continent_count(); };
	const Bytes order(crt::operator_new(u32(count()) * 4));
	for (int32_t i = 0; i < count(); ++i) order.at<int32_t>(4 * u32(i)) = i;
	landmass_sort_map() = map;
	crt::qsort(order.ptr(), u32(count()), 4, code_of<&compare_continents>());
	map.reorder_continents(order.ptr<const int32_t>());
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		for (int32_t j = 0; j < count(); ++j) {
			const Tile tile = map.tile_unchecked(t);
			const auto landmass = static_cast<int16_t>(tile.get_landmass());
			if (int32_t{landmass} != order.at<int32_t>(4 * u32(j))) continue;
			const Tile again = map.tile_unchecked(t);
			again.set_landmass(u32(j));
			break;
		}
	}
	crt::operator_delete(order.ptr());
}

// The map's slot continent_slot, asked anew for each test.
int32_t compare_continents(gaddr<const void> a, gaddr<const void> b) {
	const auto continent = [&](gaddr<const void> number) {
		const Map map = *landmass_sort_map();
		return map.continent(deref(number.as<const int32_t>()));
	};
	{
		const Continent x = continent(a), y = continent(b);
		if (y.is_land() < x.is_land() || (y.is_land() == x.is_land() && y.tile_count() < x.tile_count())) return -1;
	}
	const Continent x = continent(a), y = continent(b);
	if (y.is_land() > x.is_land() || (y.is_land() == x.is_land() && y.tile_count() > x.tile_count())) return 1;
	return 0;
}

} // namespace civ3::map

