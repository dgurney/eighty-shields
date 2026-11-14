// The landmasses (CONT records) and the map's two lists of them: the list by
// id (the map's `landmasses`) that the search for landmasses and the CONT
// section's reader fill, and the array by a tile's `landmass` (`continents`)
// that the list is copied into when it is complete. And what the landmass
// shares with the map's buildings and victory locations, which are laid out
// as it is (a DataIO and a list item at 0x1c): the destructor, the deleting
// destructor and the record's size.

#include "civ3/crt/runtime.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(deferred_delete);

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
		if (const uint32_t item = slot.item()) civ3::call_method(c, civ3_deferred_delete, item);
		slot.item() = 0;
	}
}

void reset_counts(const IdList& list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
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
	call_method(c, civ3_dataio_construct, self.addr);
	self.item_vtable() = globals::list_item_vtable;
	self.io().vtable() = globals::continent_vtable;
	self.item_vtable() = globals::continent_item_vtable;
	self.is_land() = 1;
	self.tile_count() = 0;
	self.io().fourcc() = call_import(c, imports::mmioStringToFOURCCA, {globals::str_cont, DataIO::mmio_toupper});
	self.io().set_block(c, self.addr + static_cast<uint32_t>(offsetof(Continent::Layout, is_land)),
	                    self.addr + static_cast<uint32_t>(offsetof(Continent::Layout, tile_count)), 4);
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
	const uint32_t length_at = c.esp + 4;
	direct<crt::fread>(c, gaddr<void>(length_at), 4, 1, file);
	self.is_land() = 1;
	self.tile_count() = 0;
	uint32_t left = rc::rd32(c.mem, length_at);
	for (const uint32_t field : {offsetof(Continent::Layout, is_land), offsetof(Continent::Layout, tile_count)}) {
		if (left < 4) break;
		left -= direct<crt::fread>(c, gaddr<void>(self.addr + field), 1, 4, file);
		rc::wr32(c.mem, length_at, left);
	}
	return direct<crt::fseek>(c, file, static_cast<int32_t>(left), 1);
}

} // namespace civ3::continent

namespace civ3::map_object {

// A null object's base is no 0x1c past it but at 0, where the original writes
// the vtable then; its callers never pass one.
void destruct(Cpu& c, Continent self) {
	self.item_vtable() = globals::list_item_vtable;
	call_method(c, civ3_dataio_destruct, self.addr);
}

Continent scalar_deleting_destructor(Cpu& c, Continent self, uint32_t flags) {
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

// The landmass's vector deleting destructor (its DataIO's slot 0): with bit
// 1 of `flags`, the array it starts, of the count before it, taken down and
// deleted where bit 0 is set; else the landmass alone.
Continent vector_deleting_destructor(Cpu& c, Continent self, uint32_t flags) {
	if (flags & 2) {
		const uint32_t block = self.addr - 4;
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr), sizeof(Continent::Layout),
		                                           static_cast<int32_t>(rc::rd32(c.mem, block)), entries::map_object_destruct);
		if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(block));
		return {c, block};
	}
	direct<destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

// The landmass's list item's slot 0: its vector deleting destructor.
Continent continent_item_delete(Cpu& c, uint32_t item, uint32_t flags) {
	return direct<vector_deleting_destructor>(c, Continent(c, item - IdList::item_base), flags);
}

// The list item's slot 0 of each other class: the deleting destructor of
// the object the item is part of.
Continent item_delete(Cpu& c, uint32_t item, uint32_t flags) {
	return direct<scalar_deleting_destructor>(c, Continent(c, item - IdList::item_base), flags);
}

int32_t record_size(Cpu& c, Continent self) {
	return static_cast<int32_t>(call_method(c, civ3_dataio_record_size, self.addr));
}

} // namespace civ3::map_object

namespace civ3::map {

// The list grown by doubling where it is full and has no free slot, and the
// new landmass put in the first free slot or the next. The object is the
// heap's, and the slot holds no item where its allocation fails.
Continent landmass_list_add(Cpu& c, IdList list, gaddr<int32_t> id_out) {
	if (!list.slots()) {
		list.capacity() = first_capacity;
		list.slots().set(direct<crt::operator_new>(c, u32(first_capacity) * sizeof(IdSlot::Layout)).addr);
		reset_counts(list);
		clear_slots(list);
	}
	const int32_t capacity = list.capacity();
	if (list.last() == capacity - 1 && list.free_count() == 0) {
		const uint32_t old = list.slots().get();
		list.capacity() = capacity * 2;
		list.slots().set(direct<crt::operator_new>(c, u32(list.capacity()) * sizeof(IdSlot::Layout)).addr);
		for (int32_t i = 0; i < list.capacity(); ++i) {
			const IdSlot slot = list.slots()[u32(i)];
			if (i < capacity) {
				const IdSlot from(c, old + u32(i) * sizeof(IdSlot::Layout));
				slot.next_free() = from.next_free();
				slot.item() = from.item();
			} else {
				slot.next_free() = -1;
				slot.item() = 0;
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(old));
	}
	int32_t id;
	if (list.free_count() > 0) {
		id = list.free_head();
		--list.free_count();
		list.free_head() = list.slots()[u32(id)].next_free();
	} else {
		id = ++list.last();
	}
	uint32_t item = 0;
	if (const uint32_t block = direct<crt::operator_new>(c, sizeof(Continent::Layout)).addr)
		if (const Continent made = direct<continent::construct>(c, Continent(c, block))) item = made.addr + IdList::item_base;
	list.slots()[u32(id)].item() = item;
	list.slots()[u32(id)].next_free() = -1;
	if (id_out.addr) rc::wr32(c.mem, id_out.addr, u32(id));
	const uint32_t held = list.slots()[u32(id)].item();
	return {c, held ? held - IdList::item_base : 0};
}

// The array is the heap's, with its count before it, as `new Continent[n]`
// makes one; none for none, or where its allocation fails.
void make_continents(Cpu& c, Map map, int32_t count) {
	if (const uint32_t old = map.continents().get()) {
		call_virtual(c, old, 0, {delete_array});
		map.continents().set(0);
	}
	map.unknown_230() = static_cast<uint16_t>(count);
	if (!map.call_virtual(c, Map::continent_count_slot)) return;
	const uint32_t n = map.call_virtual(c, Map::continent_count_slot);
	uint32_t array = 0;
	if (const uint32_t block = direct<crt::operator_new>(c, n * sizeof(Continent::Layout) + 4).addr) {
		rc::wr32(c.mem, block, n);
		array = block + 4;
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(array), sizeof(Continent::Layout),
		                                            static_cast<int32_t>(n), entries::continent_construct,
		                                            entries::map_object_destruct);
	}
	map.continents().set(array);
}

void clear_continents(Cpu& c, Map map) {
	direct<make_continents>(c, map, 0);
	map.largest_sea() = -1;
}

// A copy of `from` added to the list; where the map counts no landmass, the
// list made anew first with a slot.
Continent add_continent(Cpu& c, Map map, Continent from) {
	const IdList list = map.landmasses();
	if (!map.call_virtual(c, Map::continent_count_slot)) {
		if (list.slots()) {
			reset_counts(list);
			release_slots(c, list);
			direct<crt::operator_delete>(c, gaddr<void>(list.slots().get()));
			list.slots().set(0);
		}
		list.capacity() = 1;
		list.slots().set(direct<crt::operator_new>(c, sizeof(IdSlot::Layout)).addr);
		reset_counts(list);
		clear_slots(list);
	}
	const Continent made = direct<landmass_list_add>(c, list, gaddr<int32_t>(0));
	copy_landmass(made, from);
	return made;
}

// The list copied into a new array, in the order of its slots, and emptied.
void finish_continents(Cpu& c, Map map) {
	direct<make_continents>(c, map, static_cast<int32_t>(map.call_virtual(c, Map::continent_count_slot)));
	const IdList list = map.landmasses();
	uint32_t k = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		if (const uint32_t at = list.object(i)) copy_landmass(map.continents()[k++], Continent(c, at));
	}
	reset_counts(list);
	if (list.slots()) release_slots(c, list);
}

// Slot 0x20: the landmasses put in the order of `order` (the new index's
// old one), through a copy of them in a new array, and the first sea of the
// new order kept as the largest where the map has none.
void reorder_continents(Cpu& c, Map map, gaddr<int32_t> order) {
	const auto count = [&] { return static_cast<int32_t>(map.call_virtual(c, Map::continent_count_slot)); };
	const uint32_t n = u32(count());
	uint32_t copy = 0;
	if (const uint32_t block = direct<crt::operator_new>(c, n * sizeof(Continent::Layout) + 4).addr) {
		rc::wr32(c.mem, block, n);
		copy = block + 4;
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(copy), sizeof(Continent::Layout), static_cast<int32_t>(n),
		                                            entries::continent_construct, entries::map_object_destruct);
	}
	const auto copies = [&](uint32_t i) { return Continent(c, copy + i * sizeof(Continent::Layout)); };
	for (int32_t i = 0; i < count(); ++i)
		copy_landmass(copies(u32(i)), Continent(c, map.call_virtual(c, Map::continent_slot, {u32(i)})));
	for (int32_t i = 0; i < count(); ++i) {
		copy_landmass(map.continents()[u32(i)], copies(rc::rd32(c.mem, order.addr + u32(i) * 4)));
		if (map.largest_sea() == -1 && !map.continents()[u32(i)].is_land()) map.largest_sea() = i;
	}
	if (copy) call_virtual(c, copy, 0, {delete_array});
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
	if (count) game.per_continent().set(direct<crt::operator_new>(c, u32(count) * 4).addr);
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
