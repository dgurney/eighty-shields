// The game's lists of objects by id: a growable array of slots, each free
// (on a list of the free ones) or holding an object. The cities, the units
// and each city's citizens are kept in one; an object's id is its slot. The
// objects derive from a base with only a vptr, whose address the slot holds:
// it is at `item_base` in each of them.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"

#include <functional>

namespace civ3 {
struct Unit;
}

namespace civ3 {

// The common list-item base at IdList::item_base.
struct IdItemLayout {
	vptr vtable;
};

struct IdItem : View<IdItem, IdItemLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
	enum Slot : uint32_t { deleting_destructor_slot = 0 };
	CIV3_VIRTUAL(delete_with, deleting_destructor_slot, void(uint32_t))
};

// A slot: in use with next_free -1, else the next free slot or -1.
struct IdSlotLayout {
	int32_t next_free;                 // 0x0
	gaddr<IdItem> item;                // 0x4, the object's list-item base, or 0
};
static_assert(offsetof(IdSlotLayout, item) == 0x4);
static_assert(sizeof(IdSlotLayout) == 0x8);

struct IdSlot : View<IdSlot, IdSlotLayout> {
	using View::View;
	CIV3_FIELDS(next_free, item)

	// The common base's offset in every object an IdList holds.
	static constexpr uint32_t item_base = 0x1c;
	gaddr<void> object_address() const {
		const Ptr<IdItem> base = item();
		return base ? (base.get().as<uint8_t>() - static_cast<int32_t>(item_base)).as<void>() : nullptr;
	}
};

// The list.
struct IdListLayout {
	vptr vtable;                       // 0x00, one slot: the scalar deleting destructor
	gaddr<IdSlot> slots;               // 0x04, `capacity` of them, or null
	int32_t free_head;                 // 0x08, the first free slot below `last`, or -1
	int32_t free_count;                // 0x0c
	int32_t last;                      // 0x10, the highest slot in use, or -1
	int32_t capacity;                  // 0x14
};
static_assert(offsetof(IdListLayout, slots) == 0x04);
static_assert(offsetof(IdListLayout, free_head) == 0x08);
static_assert(offsetof(IdListLayout, free_count) == 0x0c);
static_assert(offsetof(IdListLayout, last) == 0x10);
static_assert(offsetof(IdListLayout, capacity) == 0x14);
static_assert(sizeof(IdListLayout) == 0x18);

struct IdList : View<IdList, IdListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, slots, free_head, free_count, last, capacity)

	// Where the objects' list-item base is, whose address a slot holds.
	static constexpr uint32_t item_base = IdSlot::item_base;

	// The object with the id, or 0, as the game's lookup does it (id_list::object,
	// and inlined at hundreds of places): none without slots, below 0, above
	// `last` or in an empty slot.
	gaddr<void> object(int32_t id) const {
		if (!slots().get() || id < 0 || id > last()) return nullptr;
		return slots()[static_cast<uint32_t>(id)].object_address();
	}
};

namespace id_list {

// The game's lookup (0x00437870): IdList::object.
gaddr<void> object(rc::Cpu& c, IdList list, int32_t id);

// The list made of `capacity` free slots, its objects handed to the
// deferred deletion and its old slots given back first.
void reset(rc::Cpu& c, IdList list, int32_t capacity);

// Its capacity doubled: the slots copied into new ones, the rest free and
// empty, the old given back.
void grow(rc::Cpu& c, IdList list);

// Every slot emptied, its object deleted (its vtable's slot 0, with 1) or,
// where `deferred`, handed to the deferred deletion; no free list.
void clear(rc::Cpu& c, IdList list, bool deferred);

// An object's list-item base put in the list that deferred_deletions_flush deletes
// later (deferred_deletions): in a free slot, else after the last, the list
// made at its first use and grown where it is full. None for null.
void deferred_delete(rc::Cpu& c, gaddr<IdItem> item);

// An object put in the list as the game's makers inline the list's insert
// (the airbases', radar towers' and outposts' and a player's new city): at
// `id`, or for -1 in the first free slot or a new one, which `id` then is.
// None where `id` names an object already or where `make`, which
// allocates and constructs it, gives none (no memory). A slot at or below
// `last` that holds the base's address alone (an object at 0) has it
// handed to the deferred deletion. The list's calls are `depth` below
// c.esp.
gaddr<void> insert(rc::Cpu& c, uint32_t depth, IdList list, int32_t& id, const std::function<gaddr<void>()>& make);
// An object put in the list at `id`, as insert does for an id and the
// save's reader inlines it for each object it reads (civ3/game/save_body.cpp):
// the list's slots made where it has none; where the slot is at or below
// `last` and holds an item, that item handed to the deferred deletion and
// the object put in its place; else the list grown to hold `id`, the slots
// between its last and `id` made free, and the slot taken off the free list.
// The list's calls are `depth` below c.esp.
void put(rc::Cpu& c, uint32_t depth, IdList list, int32_t id, gaddr<void> obj);

} // namespace id_list

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::id_list::object, id_list_object);
CIV3_NATIVE(thiscall, civ3::id_list::reset, id_list_reset);
CIV3_NATIVE(thiscall, civ3::id_list::grow, id_list_grow);
CIV3_NATIVE(thiscall, civ3::id_list::clear, id_list_clear);
CIV3_NATIVE(thiscall, civ3::id_list::deferred_delete, deferred_delete);
