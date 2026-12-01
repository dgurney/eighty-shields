#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"
#include <functional>

// The game's lists of objects by id: a growable array of slots, each free
// (on a list of the free ones) or holding an object. The cities, the units
// and each city's citizens are kept in one; an object's id is its slot. The
// objects derive from a base with only a vptr, whose address the slot holds:
// it is at `item_base` in each of them.
namespace civ3 {

struct GameState;
struct Unit;
struct Citizen;
struct Continent;
}

namespace civ3 {

// The common list-item base at IdList::item_base (list_item_vtable).
struct IdItem {
	// The original's vtable of the item's class, its identity.
	virtual Vtable item_class() const;
	Vtable vtable() const { return item_class(); }
	CIV3_FIELDS(vtable)
	// Slot 0, the scalar deleting destructor of the object it is in.
	virtual void delete_with(uint32_t flags);

};

// A slot: in use with next_free -1, else the next free slot or -1.
struct IdSlot {
	int32_t next_free;                 // 0x0
	IdItem* item;                // 0x4, the object's list-item base, or 0
	CIV3_FIELDS(next_free, item)

	// The common base's offset in every object an IdList holds.
	static constexpr uint32_t item_base = sizeof(DataIO);
	void* object_address() const {
		IdItem* base = item;
		return base ? static_cast<void*>(static_cast<void*>(reinterpret_cast<uint8_t*>(base) - static_cast<int32_t>(item_base))) : nullptr;
	}
};

// The list. Each kind of list is a class of its own, whose vtable's one
// slot is its scalar deleting destructor.
struct IdList {
	// Empty, with no slots.
	IdList();
	// The base's destructor does nothing; each kind's is its own.
	virtual ~IdList();
	virtual Vtable list_class() const = 0;
	Vtable vtable() const { return list_class(); }
	virtual void delete_with(uint32_t flags) = 0;
	IdSlot* slots;               // 0x04, `capacity` of them, or null
	int32_t free_head;                 // 0x08, the first free slot below `last`, or -1
	int32_t free_count;                // 0x0c
	int32_t last;                      // 0x10, the highest slot in use, or -1
	int32_t capacity;                  // 0x14
	CIV3_FIELDS(vtable, slots, free_head, free_count, last, capacity)

	// Where the objects' list-item base is, whose address a slot holds.
	static constexpr uint32_t item_base = IdSlot::item_base;

	// The end of the lists that own their objects (their destructors): where
	// it has slots, its last and free ones none and its count 0, each slot's
	// id none and object deleted (its slot 0 with 1) and cleared, and the
	// slots freed.
	void delete_items();

	// The object with the id, or 0, as the game's lookup does it (id_list::object,
	// and inlined at hundreds of places): none without slots, below 0, above
	// `last` or in an empty slot.
	void* object(int32_t id) const {
		if (!slots || id < 0 || id > last) return nullptr;
		return slots[id].object_address();
	}

	// The list made of `capacity` free slots, its objects handed to the
	// deferred deletion and its old slots given back first.
	void reset(GameState&, int32_t capacity);
	// Its capacity doubled: the slots copied into new ones, the rest free and
	// empty, the old given back.
	void grow();
	// Every slot emptied, its object deleted (its vtable's slot 0, with 1) or,
	// where `deferred`, handed to the deferred deletion; no free list.
	void clear(GameState&, bool deferred);
	// An object put in the list as the game's makers inline the list's insert
	// (the airbases', radar towers' and outposts' and a player's new city): at
	// `id`, or for -1 in the first free slot or a new one, which `id` then is.
	// None where `id` names an object already or where `make`, which
	// allocates and constructs it, gives none (no memory). A slot at or below
	// `last` that holds the base's address alone (an object at 0) has it
	// handed to the deferred deletion. The list's calls are `depth` below
	// c.esp.
	void* insert(GameState&, int32_t& id, const std::function<void*()>& make);
	// An object put in the list at `id`, as insert does for an id and the
	// save's reader inlines it for each object it reads (civ3/game/save_body.cpp):
	// the list's slots made where it has none; where the slot is at or below
	// `last` and holds an item, that item handed to the deferred deletion and
	// the object put in its place; else the list grown to hold `id`, the slots
	// between its last and `id` made free, and the slot taken off the free list.
	void put(GameState&, int32_t id, void* obj);
};

// The lists of each kind: a city's citizens, the map's landmasses, the
// game's cities, colonies, airbases, radar towers, outposts, victory
// locations and units, and the objects whose deletion waits.
struct CitizensList : IdList {
	~CitizensList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;

	Citizen* add(int32_t* id);
};
struct LandmassList : IdList {
	~LandmassList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;

	Continent* add(int32_t* id_out);
};
struct CityIdList : IdList {
	~CityIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct ColonyIdList : IdList {
	~ColonyIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct AirbaseIdList : IdList {
	~AirbaseIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct RadarTowerIdList : IdList {
	~RadarTowerIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct OutpostIdList : IdList {
	~OutpostIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct VictoryLocationIdList : IdList {
	~VictoryLocationIdList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct UnitList : IdList {
	~UnitList() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};
struct DeferredDeletions : IdList {
	~DeferredDeletions() override;
	Vtable list_class() const override;
	void delete_with(uint32_t flags) override;
};

namespace id_list {

// An object's list-item base put in the list that deferred_deletions_flush deletes
// later (deferred_deletions): in a free slot, else after the last, the list
// made at its first use and grown where it is full. None for null.
void deferred_delete(GameState&, IdItem* item);

// The game's lookup (0x00437870): IdList::object.
void* object(IdList* list, int32_t id);

} // namespace id_list

} // namespace civ3

namespace civ3::game {

void deferred_deletions_flush(GameState&);

} // namespace civ3::game
