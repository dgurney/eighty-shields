// Continents (CONT records), landmass lists, and sorting.

#include "civ3/crt/runtime.h"
#include "civ3/net/state.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cont, "CONT");

} // namespace source_literals
} // namespace

namespace {

using civ3::Continent;
using civ3::IdList;
using civ3::IdSlot;
using civ3::Map;
using civ3::Tile;

CIV3_GLOBAL(landmass_sort_map, landmass_sort_map, civ3::gaddr<Map>);

constexpr int32_t first_capacity = 100;
constexpr uint32_t delete_array = 3;

void clear_slots(const IdList& list) {
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[i].next_free() = -1;
		list.slots()[i].item() = 0;
	}
}

void release_slots(const IdList& list) {
	for (int32_t i = 0; i < list.capacity(); ++i) {
		const IdSlot slot = list.slots()[i];
		slot.next_free() = -1;
		if (const civ3::gaddr<civ3::IdItem> item = slot.item().get()) civ3::id_list::deferred_delete(item);
		slot.item() = 0;
	}
}

void reset_counts(const IdList& list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
}

// Header count preceding Continent[] allocations (new[] cookie).
struct ContinentArrayLayout {
	int32_t count;
	civ3::embed<Continent> first;
};

struct ContinentArray : civ3::View<ContinentArray, ContinentArrayLayout> {
	using View::View;
	CIV3_FIELDS(count, first)

	static ContinentArray containing(Continent first) {
		return civ3::containing<ContinentArray>(first, static_cast<uint32_t>(offsetof(Layout, first)));
	}
};

Continent new_continents(uint32_t count) {
	using namespace civ3;
	const auto block = crt::operator_new(count * sizeof(Continent::Layout) + offsetof(ContinentArrayLayout, first));
	if (!block) return Continent::none();
	const ContinentArray array = ContinentArray(block.as<ContinentArray>());
	array.count() = static_cast<int32_t>(count);
	const Continent first = array.first();
	crt::eh_vector_constructor_iterator(first.ptr(), sizeof(Continent::Layout), static_cast<int32_t>(count), code_of<&continent::construct>(), code_of<&map_object::destruct>());
	return first;
}

void copy_landmass(const Continent& to, const Continent& from) {
	to.tile_count() = from.tile_count();
	to.is_land() = from.is_land() != 0 ? 1 : 0;
}

} // namespace

namespace civ3::continent {

Continent construct(Continent self) {
	civ3::engine::dataio_construct(self.io());
	self.item_vtable() = CIV3_VTABLE(list_item_vtable);
	self.io().vtable() = CIV3_VTABLE(continent_vtable);
	self.item_vtable() = CIV3_VTABLE(continent_item_vtable);
	self.is_land() = 1;
	self.tile_count() = 0;
	self.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cont.get()), true);
	self.io().set_block(self, civ3::continent_block);
	return self;
}

void reset(Continent self, int32_t water) {
	self.is_land() = water == 0 ? 1 : 0;
	self.tile_count() = 0;
}

// Reads fields byte-by-byte; defaults to land with 0 tiles if truncated.
int32_t read(Continent self, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> length_at_storage{};
	civ3::Local<uint32_t> length_at = civ3::local_view<uint32_t>(length_at_storage);
	crt::fread(length_at.ptr(), 4, 1, file);
	self.is_land() = 1;
	self.tile_count() = 0;
	uint32_t left = length_at.get();
	for (const Field<int32_t>& field : {self.is_land(), self.tile_count()}) {
		if (left < 4) break;
		left -= crt::fread(field.ptr(), 1, 4, file);
		length_at = left;
	}
	return crt::fseek(file, static_cast<int32_t>(left), 1);
}

} // namespace civ3::continent

namespace civ3::map_object {

void destruct(Continent self) {
	self.item_vtable() = CIV3_VTABLE(list_item_vtable);
	civ3::engine::dataio_destruct(self.io());
}

Continent scalar_deleting_destructor(Continent self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Continent vector_deleting_destructor(Continent self, uint32_t flags) {
	if (flags & 2) {
		const ContinentArray array = ContinentArray::containing(self);
		crt::eh_vector_destructor_iterator(self.ptr(), sizeof(Continent::Layout), array.count(), code_of<&map_object::destruct>());
		if (flags & 1) crt::operator_delete(array.ptr());
		return array.as<Continent>();
	}
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Continent continent_item_delete(IdItem item, uint32_t flags) {
	return vector_deleting_destructor(civ3::containing<Continent>(item, IdList::item_base), flags);
}

Continent item_delete(IdItem item, uint32_t flags) {
	return scalar_deleting_destructor(civ3::containing<Continent>(item, IdList::item_base), flags);
}

int32_t record_size(Continent self) {
	return static_cast<int32_t>(civ3::engine::dataio_record_size(self.io()));
}

} // namespace civ3::map_object

namespace civ3::map {

Continent landmass_list_add(IdList list, gaddr<int32_t> id_out) {
	if (!list.slots()) {
		list.capacity() = first_capacity;
		list.slots().set(crt::operator_new(static_cast<uint32_t>(first_capacity) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		reset_counts(list);
		clear_slots(list);
	}
	const int32_t capacity = list.capacity();
	if (list.last() == capacity - 1 && list.free_count() == 0) {
		const gaddr<IdSlot> old = list.slots().get();
		list.capacity() = capacity * 2;
		list.slots().set(crt::operator_new(static_cast<uint32_t>(list.capacity()) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		for (int32_t i = 0; i < list.capacity(); ++i) {
			const IdSlot slot = list.slots()[i];
			if (i < capacity) {
				const IdSlot from(old.plus(i));
				slot.next_free() = from.next_free();
				slot.item() = from.item();
			} else {
				slot.next_free() = -1;
				slot.item() = nullptr;
			}
		}
		crt::operator_delete(old);
	}
	int32_t id;
	if (list.free_count() > 0) {
		id = list.free_head();
		--list.free_count();
		list.free_head() = list.slots()[id].next_free();
	} else {
		id = ++list.last();
	}
	gaddr<IdItem> item = nullptr;
	if (const Continent block{crt::operator_new(sizeof(Continent::Layout)).as<Continent>()})
		if (const Continent made = continent::construct(block))
			item = (civ3::bytes_of(made) + IdList::item_base).ptr<IdItem>();
	list.slots()[id].item() = item;
	list.slots()[id].next_free() = -1;
	if (id_out) civ3::deref(id_out) = static_cast<uint32_t>(id);
	const gaddr<IdItem> held = list.slots()[id].item().get();
	return held ? civ3::containing<Continent>(IdItem(held), IdList::item_base) : Continent::none();
}

void make_continents(Map map, int32_t count) {
	if (map.continents()) {
		map.continents()->delete_vector(delete_array);
		map.continents().set(0);
	}
	map.stored_continent_count() = static_cast<uint16_t>(count);
	if (!static_cast<uint32_t>(map.continent_count())) return;
	const uint32_t n = static_cast<uint32_t>(map.continent_count());
	map.continents() = new_continents(n);
}

void clear_continents(Map map) {
	make_continents(map, 0);
	map.largest_sea() = -1;
}

Continent add_continent(Map map, Continent from) {
	const IdList list = map.landmasses();
	if (!static_cast<uint32_t>(map.continent_count())) {
		if (list.slots()) {
			reset_counts(list);
			release_slots(list);
			crt::operator_delete(gaddr<void>(list.slots().get()));
			list.slots().set(0);
		}
		list.capacity() = 1;
		list.slots().set(crt::operator_new(sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		reset_counts(list);
		clear_slots(list);
	}
	const Continent made = landmass_list_add(list, gaddr<int32_t>(nullptr));
	copy_landmass(made, from);
	return made;
}

void finish_continents(Map map) {
	make_continents(map, static_cast<int32_t>(map.continent_count()));
	const IdList list = map.landmasses();
	uint32_t k = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		if (const Continent at = list.at_address<Continent>(list.object(i))) copy_landmass(map.continents()[k++], at);
	}
	reset_counts(list);
	if (list.slots()) release_slots(list);
}

void finish_sorted_continents(Map map) {
	finish_continents(map);
	sort_continents(map);
}

void sort_continents(Map map) {
	const auto count = [&] { return map.continent_count(); };
	const Bytes order(crt::operator_new(static_cast<uint32_t>(count()) * 4));
	for (int32_t i = 0; i < count(); ++i) order.at<int32_t>(4 * static_cast<uint32_t>(i)) = i;
	landmass_sort_map() = map;
	crt::qsort(order.ptr(), static_cast<uint32_t>(count()), 4, code_of<&compare_continents>());
	map.reorder_continents(order.ptr<const int32_t>());
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		for (int32_t j = 0; j < count(); ++j) {
			const Tile tile = map.tile_unchecked(t);
			const auto landmass = static_cast<int16_t>(tile.get_landmass());
			if (int32_t{landmass} != order.at<int32_t>(4 * static_cast<uint32_t>(j))) continue;
			const Tile again = map.tile_unchecked(t);
			again.set_landmass(static_cast<uint32_t>(j));
			break;
		}
	}
	crt::operator_delete(order.ptr());
}

int32_t compare_continents(gaddr<const void> a, gaddr<const void> b) {
	const auto continent = [&](gaddr<const void> number) {
		const Map map = *landmass_sort_map();
		return map.continent(deref(number.as<const int32_t>()));
	};
	const Continent x = continent(a), y = continent(b);
	if (y.is_land() < x.is_land() || (y.is_land() == x.is_land() && y.tile_count() < x.tile_count())) return -1;
	if (y.is_land() > x.is_land() || (y.is_land() == x.is_land() && y.tile_count() > x.tile_count())) return 1;
	return 0;
}

void reorder_continents(Map map, gaddr<int32_t> order) {
	const auto count = [&] { return static_cast<int32_t>(map.continent_count()); };
	const uint32_t n = static_cast<uint32_t>(count());
	const Continent copy = new_continents(n);
	const auto copies = civ3::elements(copy.ptr().as<Continent>());
	for (int32_t i = 0; i < count(); ++i)
		copy_landmass(copies[i], map.continent(i));
	for (int32_t i = 0; i < count(); ++i) {
		copy_landmass(map.continents()[i], copies[civ3::elements(order)[i]]);
		if (map.largest_sea() == -1 && !map.continents()[i].is_land()) map.largest_sea() = i;
	}
	if (copy) copy.delete_vector(delete_array);
}

} // namespace civ3::map

namespace civ3::game {

void resize_continents(Game game, int32_t count) {
	if (game.per_continent()) {
		crt::operator_delete(gaddr<void>(game.per_continent().get()));
		game.per_continent().set(0);
		game.continent_count() = 0;
	}
	game.continent_count() = count;
	if (count) game.per_continent().set(crt::operator_new(static_cast<uint32_t>(count) * 4).as<int32_t>());
	for (int32_t i = 0; i < count; ++i) game.per_continent()[i] = 0;
}

} // namespace civ3::game
