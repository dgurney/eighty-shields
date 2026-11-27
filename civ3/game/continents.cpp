// The landmasses (CONT records) and the map's two lists of them: the list by
// id (the map's `landmasses`) that the search for landmasses and the CONT
// section's reader fill, and the array by a tile's `landmass` (`continents`)
// that the list is copied into when it is complete. And what the landmass
// shares with the map's buildings and victory locations, which are laid out
// as it is (a DataIO and a list item at 0x1c): the destructor, the deleting
// destructor and the record's size.

#include "civ3/engine/native/dataio.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"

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
using rc::Cpu;

// The landmass list's slots that an empty list gets on its first addition,
// and on its first addition after the map's addition finds it empty.
constexpr int32_t first_capacity = 100;
// The vector deleting destructor's flag for an array (the map's array of
// landmasses), with the delete's.
constexpr uint32_t delete_array = 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// Each slot free of the free list and empty, as the list's resets leave
// them.
void clear_slots(const IdList& list) {
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		list.slots()[u32(i)].item() = 0;
	}
}

// What the map's addition and completion inline: the list emptied, each
// item it holds handed to the deferred deletion.
void release_slots(Cpu& c, const IdList& list) {
	for (int32_t i = 0; i < list.capacity(); ++i) {
		const IdSlot slot = list.slots()[u32(i)];
		slot.next_free() = -1;
		if (const civ3::gaddr<civ3::IdItem> item = slot.item().get()) civ3::direct<civ3::id_list::deferred_delete>(c, item);
		slot.item() = 0;
	}
}

void reset_counts(const IdList& list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
}

// The count written by new[] is immediately before the first Continent.
struct ContinentArrayLayout {
	int32_t count;
	civ3::embed<Continent> first;
};
// The original count occupies the first four bytes.

struct ContinentArray : civ3::View<ContinentArray, ContinentArrayLayout> {
	using View::View;
	CIV3_FIELDS(count, first)

	static ContinentArray containing(const Cpu&, Continent first) {
		return civ3::containing<ContinentArray>(first, static_cast<uint32_t>(offsetof(Layout, first)));
	}
};

Continent new_continents(Cpu& c, uint32_t count) {
	using namespace civ3;
	const auto block = direct<crt::operator_new>(c, count * sizeof(Continent::Layout) + offsetof(ContinentArrayLayout, first));
	if (!block) return {c, 0};
	const ContinentArray array = ContinentArray(c, block.as<ContinentArray>());
	array.count() = static_cast<int32_t>(count);
	const Continent first = array.first();
	direct<crt::eh_vector_constructor_iterator>(c, first.ptr(), sizeof(Continent::Layout),
	                                           static_cast<int32_t>(count), code_of<&continent::construct>(),
	                                           code_of<&map_object::destruct>());
	return first;
}

// A copy of what makes a landmass a landmass: its tiles, and whether it is
// land (1 for any value but 0).
void copy_landmass(const Continent& to, const Continent& from) {
	to.tile_count() = from.tile_count();
	to.is_land() = from.is_land() != 0 ? 1 : 0;
}

} // namespace

namespace civ3::continent {

Continent construct(Cpu& c, Continent self) {
	civ3::direct<civ3::engine::dataio_construct>(c, self.io());
	self.item_vtable() = CIV3_VTABLE(list_item_vtable);
	self.io().vtable() = CIV3_VTABLE(continent_vtable);
	self.item_vtable() = CIV3_VTABLE(continent_item_vtable);
	self.is_land() = 1;
	self.tile_count() = 0;
	self.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cont.get()), true);
	self.io().set_block(c, self, civ3::continent_block);
	return self;
}

void reset(Cpu&, Continent self, int32_t water) {
	self.is_land() = water == 0 ? 1 : 0;
	self.tile_count() = 0;
}

// The fields are read a byte at a time, `fread(field, 1, 4, f)`, the record's
// length kept in the argument's slot; land and no tiles where the record is
// too short for them.
int32_t read(Cpu& c, Continent self, gaddr<CrtFile> file) {
	civ3::storage_t<uint32_t> length_at_storage{};
	civ3::Local<uint32_t> length_at = civ3::local_view<uint32_t>(length_at_storage);
	direct<crt::fread>(c, length_at.ptr(), 4, 1, file);
	self.is_land() = 1;
	self.tile_count() = 0;
	uint32_t left = length_at.get();
	for (const Field<int32_t>& field : {self.is_land(), self.tile_count()}) {
		if (left < 4) break;
		left -= direct<crt::fread>(c, field.ptr(), 1, 4, file);
		length_at = left;
	}
	return direct<crt::fseek>(c, file, static_cast<int32_t>(left), 1);
}

} // namespace civ3::continent

namespace civ3::map_object {

// A null object's base is no 0x1c past it but at 0, where the original writes
// the vtable then; its callers never pass one.
void destruct(Cpu& c, Continent self) {
	self.item_vtable() = CIV3_VTABLE(list_item_vtable);
	civ3::direct<civ3::engine::dataio_destruct>(c, self.io());
}

Continent scalar_deleting_destructor(Cpu& c, Continent self, uint32_t flags) {
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

// The landmass's vector deleting destructor (its DataIO's slot 0): with bit
// 1 of `flags`, the array it starts, of the count before it, taken down and
// deleted where bit 0 is set; else the landmass alone.
Continent vector_deleting_destructor(Cpu& c, Continent self, uint32_t flags) {
	if (flags & 2) {
		const ContinentArray array = ContinentArray::containing(c, self);
		direct<crt::eh_vector_destructor_iterator>(c, self.ptr(), sizeof(Continent::Layout),
		                                           array.count(), code_of<&map_object::destruct>());
		if (flags & 1) direct<crt::operator_delete>(c, array.ptr());
		return array.as<Continent>();
	}
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

// The landmass's list item's slot 0: its vector deleting destructor.
Continent continent_item_delete(Cpu& c, IdItem item, uint32_t flags) {
	return direct<vector_deleting_destructor>(c, civ3::containing<Continent>(item, IdList::item_base), flags);
}

// The list item's slot 0 of each other class: the deleting destructor of
// the object the item is part of.
Continent item_delete(Cpu& c, IdItem item, uint32_t flags) {
	return direct<scalar_deleting_destructor>(c, civ3::containing<Continent>(item, IdList::item_base), flags);
}

int32_t record_size(Cpu& c, Continent self) {
	return static_cast<int32_t>(civ3::direct<civ3::engine::dataio_record_size>(c, self.io()));
}

} // namespace civ3::map_object

namespace civ3::map {

// The list grown by doubling where it is full and has no free slot, and the
// new landmass put in the first free slot or the next. The object is the
// heap's, and the slot holds no item where its allocation fails.
Continent landmass_list_add(Cpu& c, IdList list, gaddr<int32_t> id_out) {
	if (!list.slots()) {
		list.capacity() = first_capacity;
		list.slots().set(direct<crt::operator_new>(c, u32(first_capacity) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		reset_counts(list);
		clear_slots(list);
	}
	const int32_t capacity = list.capacity();
	if (list.last() == capacity - 1 && list.free_count() == 0) {
		const gaddr<IdSlot> old = list.slots().get();
		list.capacity() = capacity * 2;
		list.slots().set(direct<crt::operator_new>(c, u32(list.capacity()) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		for (int32_t i = 0; i < list.capacity(); ++i) {
			const IdSlot slot = list.slots()[u32(i)];
			if (i < capacity) {
				const IdSlot from(c, old.plus(i));
				slot.next_free() = from.next_free();
				slot.item() = from.item();
			} else {
				slot.next_free() = -1;
				slot.item() = nullptr;
			}
		}
		direct<crt::operator_delete>(c, old);
	}
	int32_t id;
	if (list.free_count() > 0) {
		id = list.free_head();
		--list.free_count();
		list.free_head() = list.slots()[u32(id)].next_free();
	} else {
		id = ++list.last();
	}
	gaddr<IdItem> item = nullptr;
	if (const Continent block{c, direct<crt::operator_new>(c, sizeof(Continent::Layout)).as<Continent>()})
		if (const Continent made = direct<continent::construct>(c, block))
			item = (civ3::bytes_of(made) + IdList::item_base).ptr<IdItem>();
	list.slots()[u32(id)].item() = item;
	list.slots()[u32(id)].next_free() = -1;
	if (id_out) civ3::deref(c, id_out) = u32(id);
	const gaddr<IdItem> held = list.slots()[u32(id)].item().get();
	return held ? civ3::containing<Continent>(IdItem(c, held), IdList::item_base) : Continent::none(c);
}

// The array is the heap's, with its count before it, as `new Continent[n]`
// makes one; none for none, or where its allocation fails.
void make_continents(Cpu& c, Map map, int32_t count) {
	if (map.continents()) {
		map.continents()->delete_vector(c, delete_array);
		map.continents().set(0);
	}
	map.stored_continent_count() = static_cast<uint16_t>(count);
	if (!static_cast<uint32_t>(map.continent_count(c))) return;
	const uint32_t n = static_cast<uint32_t>(map.continent_count(c));
	map.continents() = new_continents(c, n);
}

void clear_continents(Cpu& c, Map map) {
	direct<make_continents>(c, map, 0);
	map.largest_sea() = -1;
}

// A copy of `from` added to the list; where the map counts no landmass, the
// list made anew first with a slot.
Continent add_continent(Cpu& c, Map map, Continent from) {
	const IdList list = map.landmasses();
	if (!static_cast<uint32_t>(map.continent_count(c))) {
		if (list.slots()) {
			reset_counts(list);
			release_slots(c, list);
			direct<crt::operator_delete>(c, gaddr<void>(list.slots().get()));
			list.slots().set(0);
		}
		list.capacity() = 1;
		list.slots().set(direct<crt::operator_new>(c, sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		reset_counts(list);
		clear_slots(list);
	}
	const Continent made = direct<landmass_list_add>(c, list, gaddr<int32_t>(nullptr));
	copy_landmass(made, from);
	return made;
}

// The list copied into a new array, in the order of its slots, and emptied.
void finish_continents(Cpu& c, Map map) {
	direct<make_continents>(c, map, static_cast<int32_t>(map.continent_count(c)));
	const IdList list = map.landmasses();
	uint32_t k = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		if (const Continent at = list.at_address<Continent>(list.object(i))) copy_landmass(map.continents()[k++], at);
	}
	reset_counts(list);
	if (list.slots()) release_slots(c, list);
}

// Slot 0x20: the landmasses put in the order of `order` (the new index's
// old one), through a copy of them in a new array, and the first sea of the
// new order kept as the largest where the map has none.
void reorder_continents(Cpu& c, Map map, gaddr<int32_t> order) {
	const auto count = [&] { return static_cast<int32_t>(map.continent_count(c)); };
	const uint32_t n = u32(count());
	const Continent copy = new_continents(c, n);
	const auto copies = civ3::elements(c, copy.ptr().as<Continent>());
	for (int32_t i = 0; i < count(); ++i)
		copy_landmass(copies[u32(i)], map.continent(c, i));
	for (int32_t i = 0; i < count(); ++i) {
		copy_landmass(map.continents()[u32(i)], copies[u32(civ3::elements(c, order)[u32(i)])]);
		if (map.largest_sea() == -1 && !map.continents()[u32(i)].is_land()) map.largest_sea() = i;
	}
	if (copy) copy.delete_vector(c, delete_array);
}

} // namespace civ3::map

namespace civ3::game {

// The game's array of a value per landmass, made anew of `count` zeros.
void resize_continents(Cpu& c, Game game, int32_t count) {
	if (game.per_continent()) {
		direct<crt::operator_delete>(c, gaddr<void>(game.per_continent().get()));
		game.per_continent().set(0);
		game.continent_count() = 0;
	}
	game.continent_count() = count;
	if (count) game.per_continent().set(direct<crt::operator_new>(c, u32(count) * 4).as<int32_t>());
	for (int32_t i = 0; i < count; ++i) game.per_continent()[u32(i)] = 0;
}

} // namespace civ3::game

CIV3_ADAPTER(continent_construct, civ3::continent::construct);
CIV3_ADAPTER(continent_reset, civ3::continent::reset);
CIV3_ADAPTER(continent_read, civ3::continent::read);
CIV3_ADAPTER(map_object_destruct, civ3::map_object::destruct);
CIV3_ADAPTER(map_object_scalar_deleting_destructor, civ3::map_object::scalar_deleting_destructor);
CIV3_ADAPTER(map_object_record_size, civ3::map_object::record_size);
CIV3_ADAPTER(landmass_list_add, civ3::map::landmass_list_add);
CIV3_ADAPTER(map_make_continents, civ3::map::make_continents);
CIV3_ADAPTER(map_clear_continents, civ3::map::clear_continents);
CIV3_ADAPTER(map_add_continent, civ3::map::add_continent);
CIV3_ADAPTER(map_finish_continents, civ3::map::finish_continents);
CIV3_ADAPTER(map_reorder_continents, civ3::map::reorder_continents);
CIV3_ADAPTER(game_resize_continents, civ3::game::resize_continents);

// The item vtables' slot 0 of the victory location, the colony, the
// airfield, the outpost and the radar tower: each its own function of the
// same code.
CIV3_ADAPTER(continent_vector_deleting_destructor, civ3::map_object::vector_deleting_destructor);
CIV3_ADAPTER(continent_item_delete, civ3::map_object::continent_item_delete);
CIV3_ADAPTER(victory_location_item_delete, civ3::map_object::item_delete);
CIV3_ADAPTER(colony_item_delete, civ3::map_object::item_delete);
CIV3_ADAPTER(airfield_item_delete, civ3::map_object::item_delete);
CIV3_ADAPTER(outpost_item_delete, civ3::map_object::item_delete);
CIV3_ADAPTER(radar_tower_item_delete, civ3::map_object::item_delete);
