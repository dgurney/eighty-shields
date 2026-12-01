// Base of every jgl.dll object (vtable 0x1006821c) and the doubly-linked ring
// tracking live instances (object_list, vtable 0x10068218).
#pragma once

#include "civ3/jgl_names.h"
#include "civ3/by_value.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// The base: its vtable alone, whose slot 0 is the scalar deleting destructor.
// The objects' fields from 0x04 on are their own classes' (the base
// constructor and destructor touch none of them).
struct Object {
	// The base constructor (0x10001310): the base's vtable, and the object
	// added to the list.
	Object();
	// The base destructor (0x10001350): the base's vtable, and the object's
	// node taken out of the list and deleted. Virtual, so that a deleting
	// destructor ends the whole object.
	virtual ~Object();
	virtual civ3::Vtable class_vtable() const;
	civ3::Vtable vtable() const { return class_vtable(); }
	virtual uint32_t delete_object(uint32_t);
	static constexpr bool partial = true;

	CIV3_FIELDS(vtable)
};
// Original Object* size = 4.

struct ObjectNode;

// A node of the list (0x14 bytes, from jgl's operator new).
struct ObjectNode {
	virtual civ3::Vtable class_vtable() const;
	civ3::Vtable vtable() const { return class_vtable(); }
	virtual uint32_t delete_object(uint32_t);
	ObjectNode* prev;
	ObjectNode* next;
	Object* object;
	// What the list's add is given, 0 from the base constructor, its only
	// caller. Nothing reads it but the copies into the list's current_flag.
	uint8_t flag;
	uint8_t pad_11[3];
	CIV3_FIELDS(vtable, prev, next, object, flag)

	// The node's destructor unlinks nothing but clears its links.
	virtual ~ObjectNode();
	// The node's scalar deleting destructor (0x10001530).
	ObjectNode* scalar_deleting_destructor(uint32_t flags);
};

// The list (0x1c bytes, a static of jgl's .data). Its first word is its
// vtable (0x10068218), whose one slot is its scalar deleting destructor:
// nothing calls it, and the port leaves the static's constructor out.
struct ObjectList {
	// The object of the node at the cursor and that node's flag: the add
	// sets them to the new node's, and the base destructor to those of the
	// node before the one it removes. Only object_list_delete_all reads the
	// object; nothing reads the flag.
	Object* current;
	uint8_t current_flag;
	uint8_t pad_09[3];
	int32_t count;
	ObjectNode* head;
	ObjectNode* cursor; // the node last added, or before the one last removed
	// Cleared by the list's destructors (0x10001440 and the exit's
	// 0x10001290); nothing else writes or reads it.
	uint32_t unknown_18;
	CIV3_FIELDS(current, current_flag, count, head, cursor, unknown_18)

	// The list's add (0x100014b0): a new node of `object` at the ring's end,
	// which becomes the cursor. Returns the node.
	ObjectNode* add(Object* object, uint8_t flag);
};

namespace object {

// Deletes each object of the list in turn (0x10001410, which graphsy's
// slot 0x0c calls), through its own scalar deleting destructor, until none
// is left. Returns the count, 0.
int32_t list_delete_all();

} // namespace object

} // namespace jgl

