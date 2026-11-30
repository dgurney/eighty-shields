// A list of unit ids (C3X's UnitIDList) and its nodes
// (civ3/game/unit/unit_id_list.cpp): the main screen's units that cycle,
// and a network game's attacks.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A list of unit ids (C3X's UnitIDList), 0x10 bytes, and its nodes, 0x10
// bytes, which the list's add (unit_id_list_append) makes with operator new
// and whose slot 0 deletes one.
struct UnitIdNode {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// Slot 0, its scalar deleting destructor.
	virtual UnitIdNode* delete_with(uint32_t flags);
	int32_t id;                        // 0x04
	struct UnitIdNode* next; // 0x08
	struct UnitIdNode* prev; // 0x0c
	CIV3_FIELDS(vtable, id, next, prev)
};

struct UnitIdList {
	// Its vtable's one slot, its scalar deleting destructor, is called by
	// nothing.
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t count;                     // 0x04
	UnitIdNode* first;           // 0x08
	UnitIdNode* last;            // 0x0c
	CIV3_FIELDS(vtable, count, first, last)

	// A node of `id` at the list's end (0x0047a780); gives the count.
	int32_t append(int32_t id);
	// A node of `id` before the node `before`, or at the front where it is none
	// or the first (0x004edd40); gives the count.
	int32_t insert(int32_t id, UnitIdNode* before);
	// A node of `id` after `after`, where that has a next node, else at the
	// end; gives the count.
	int32_t insert_after(int32_t id, UnitIdNode* after);
	UnitIdList* delete_with(uint32_t flags);
};

} // namespace civ3

