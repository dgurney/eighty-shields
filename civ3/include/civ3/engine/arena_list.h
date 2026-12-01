// The engine's list template, of which the name, picture and palette lists
// are instances: a circle of nodes, each holding an item. The lists, their
// nodes and their items are all made in an arena, or on the heap, and have
// the arena object as their virtual base.
#pragma once

#include "civ3/engine/arena.h"
#include "civ3/classes.h"

namespace civ3 {

// The virtual base of the objects that an arena can hold: its vtable, whose
// slot 0 is the object's scalar deleting destructor, and the arena it was
// made in, which its destructor makes the one being deleted (object_arena).
struct ArenaVirtualBase {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void destroy(uint32_t flags);
	Arena* arena;
	CIV3_FIELDS(vtable, arena)

	// The arena of the object being made (object_arena, then cleared), and
	// at the end that arena made the one being deleted.
	ArenaVirtualBase();
	virtual ~ArenaVirtualBase();
};

// The scalar deleting destructors' last part, once the object's destructor
// has run: the block, `object`, freed for bit 0 of `flags` where it is the
// heap's, that is where the arena its virtual base's destructor left in
// object_arena is none.
void* delete_arena_object(void* object, uint32_t flags, bool may_be_null);

// A node, in a circle through `next` and `prev`. Every list's nodes share
// one vtable (name_node_vtable).
template <class Item> struct ArenaListNode : virtual ArenaVirtualBase {
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	int32_t id; // add's argument
	Item* item;
	ArenaListNode* next;
	ArenaListNode* prev;
	CIV3_FIELDS(vtable, id, item, next, prev)
};

// The list, with a cursor. Its add (list_template::add) makes a node with
// the id it is given and an item, which the list's slot 0 fills from the
// derived list's staged fields, and appends it; slot 4 frees what the fill
// gave an item. The template's own slots fill nothing and free nothing.
template <class Item> struct ArenaList : virtual ArenaVirtualBase {
	virtual Vtable list_class() const;
	Vtable vtable() const { return list_class(); }
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	virtual uint32_t fill_item(Item* item);
	virtual void free_item(Item* item);
	ArenaListNode<Item>* first; // or null
	ArenaListNode<Item>* cursor;
	int32_t count;
	int32_t index; // the cursor's
	Arena* arena;  // that the nodes and items are made in, or null
	CIV3_FIELDS(vtable, first, cursor, count, index, arena)

	ArenaList() : first(nullptr), cursor(nullptr), count(0), index(0), arena(nullptr) {}
	// The template's clear, which frees no item.
	~ArenaList() {
		clear(true);
		index = 0;
	}

	// The arena of its virtual base, which nodes and items are made in when
	// the list has none of its own.
	Arena*& base_arena() { return ArenaVirtualBase::arena; }
	ArenaListNode<Item>* at_cursor() { return cursor; }
	// The cursor's item, which a list with nodes has.
	Item* current() { return cursor->item; }
	// The cursor at the first node, where the list has one.
	void rewind() {
		if (count - 1 >= 0) {
			index = 0;
			cursor = first;
		}
	}
	// The cursor at the next node, its index back to 0 past the last.
	void advance() {
		if (!first) return;
		cursor = cursor->next;
		index += 1;
		if (index == count) index = 0;
	}
	// The clear: each node's item given to slot 4, then each item and node
	// deleted through its virtual base; the list then empty. A list with no
	// first node is left as it is. `as_base` gives the items to the
	// template's own slot 4, which frees nothing: the destructors clear the
	// list once they have made it the template's.
	void clear(bool as_base = false) {
		if (!first) return;
		for (int32_t i = 0; i < count; ++i) {
			ArenaListNode<Item>* node = first;
			cursor = node->next;
			Item* item = node->item;
			if (as_base) ArenaList::free_item(item);
			else free_item(item);
			if (item) item->destroy(1);
			first->item = nullptr;
			if (first) first->destroy(1);
			first = cursor;
		}
		first = nullptr;
		index = 0;
		count = 0;
	}
};

} // namespace civ3
