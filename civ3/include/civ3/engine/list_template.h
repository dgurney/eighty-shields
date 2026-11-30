// The list template's add, which the name, picture and palette lists share.
#pragma once

#include "civ3/engine/arena.h"
#include "civ3/engine/arena_list.h"
#include "civ3/engine/state.h"

#include <new>

namespace civ3::list_template {

// The item and node constructors inlined by add (0x004017e0 and
// 0x00401130): an object made in `arena` (the heap for none), whose arena
// object takes the arena it was made in (object_arena, then cleared).
template <class T> T* make(Arena* arena) {
	void* const block = new_in_arena(sizeof(T), arena);
	if (!block) return nullptr;
	T* const object = new (block) T;
	object->ArenaVirtualBase::arena = object_arena();
	object_arena() = nullptr;
	return object;
}

// A node of `id` and an item, made in the list's arena or else its virtual
// base's, the node appended, and the item filled by the list's slot 0. If
// making a node or an item fails, add leaves the list as far as it got. In
// particular, the old tail's next is written before the null check.
template <class Item> uint32_t add(ArenaList<Item>* list, uint32_t id) {
	constexpr uint32_t out_of_memory = 4;
	const auto arena = [&] { return list->arena ? list->arena : list->base_arena(); };
	const bool empty = !list->count;
	ArenaListNode<Item>* first = list->first;
	ArenaListNode<Item>* node = make<ArenaListNode<Item>>(arena());
	if (empty) {
		list->first = node;
		if (!node) return out_of_memory;
		node->id = static_cast<int32_t>(id);
		node->next = node;
		node->prev = node;
	} else {
		ArenaListNode<Item>* last = first->prev;
		last->next = node;
		if (!node) return out_of_memory;
		node->prev = last;
		node->next = first;
		first->prev = node;
		list->cursor = node;
		node->id = static_cast<int32_t>(id);
	}
	Item* const item = make<Item>(arena());
	node->item = item;
	if (!item) return out_of_memory;
	list->fill_item(item);
	if (empty) list->cursor = node;
	list->index = list->count;
	list->count += 1;
	return 0;
}

} // namespace civ3::list_template
