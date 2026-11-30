// The common links of the engine's name, palette and popup picture lists.
#pragma once

#include "civ3/engine/arena.h"
#include "civ3/engine/state.h"
#include "civ3/engine/flc.h"
#include "civ3/raw.h"
#include "civ3/ui/name_list.h"

namespace civ3 {

struct ListItemKind {
	uint32_t size;
	Vtable vbtable, vtable;
};

namespace list_template {

struct Links {
	vptr vtable, vbtable;
	PaletteListNode *head, *cursor;
	int32_t count, index;
	Arena* arena;
	CIV3_FIELDS(vtable, vbtable, head, cursor, count, index, arena)
	CIV3_VIRTUAL(fill_item, 0, void(gaddr<void>))
};
// Original Links.head = offsetof(NameList, first).
// Original Links.cursor = offsetof(NameList, cursor).
// Original Links.index = offsetof(NameList, index).
// Original Links.arena = offsetof(NameList, arena).
// Original Links.head = offsetof(PaletteList, head).
// Original Links.cursor = offsetof(PaletteList, current).
// Original Links.index = offsetof(PaletteList, last).
// Original Links.arena = offsetof(PaletteList, arena).

// The item and node constructors inlined by add (0x004017e0 and
// 0x00401130). Each item's virtual base is the last field of its layout.
inline gaddr<void> make(uint32_t size, Arena* arena, Vtable vbtable, Vtable vtable) {
	const gaddr<void> object = new_in_arena(size, arena);
	if (!object) return object;
	uint8_t* const bytes = raw_bytes(object);
	Vtable* table = reinterpret_cast<Vtable*>(bytes);
	*table = vbtable;
	ArenaVirtualBase* base = reinterpret_cast<ArenaVirtualBase*>(bytes + size - sizeof(ArenaVirtualBase));
	base->vtable = CIV3_VTABLE(arena_object_vtable);
	base->arena = object_arena();
	object_arena() = nullptr;
	civ3::virtual_base<ArenaVirtualBase*>(table, 1)->vtable = vtable;
	return object;
}

// If allocating a node or an item fails, add leaves the list as far as it
// got. In particular, the old tail's next is written before the null check.
inline uint32_t add(Links* list, uint32_t id, uint32_t item_size, Vtable item_vbtable, Vtable item_vtable) {
	constexpr uint32_t out_of_memory = 4;
	const auto arena = [&] {
		if (list->arena) return list->arena;
		return civ3::virtual_base<ArenaVirtualBase*>(&list->vbtable, 1)->arena;
	};
	const auto new_node = [&] {
		return civ3::cast<PaletteListNode*>(make(PaletteListNode::size, arena(), CIV3_VTABLE(name_node_vbtable), CIV3_VTABLE(name_node_vtable)));
	};
	const bool empty = !list->count;
	PaletteListNode* first = &*list->head;
	PaletteListNode* node = new_node();
	if (empty) {
		list->head = node;
		if (!node) return out_of_memory;
		node->key = id;
		node->next = node;
		node->prev = node;
	} else {
		PaletteListNode* last = &*first->prev;
		last->next = node;
		if (!node) return out_of_memory;
		node->prev = last;
		node->next = first;
		first->prev = node;
		list->cursor = node;
		node->key = id;
	}
	const gaddr<void> item = make(item_size, arena(), item_vbtable, item_vtable);
	node->item = civ3::cast<PaletteListItem*>(item);
	if (!item) return out_of_memory;
	list->fill_item(item);
	if (empty) list->cursor = node;
	list->index = list->count;
	list->count += 1;
	return 0;
}

// The name and picture list callers still expose their original signatures.
inline uint32_t add(Links* self, uint32_t id, const ListItemKind& kind) {
	return add(self, id, kind.size, kind.vbtable, kind.vtable);
}

} // namespace list_template
} // namespace civ3
