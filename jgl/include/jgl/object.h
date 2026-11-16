// The base of every jgl.dll object (vtable 0x1006821c: surfaces, sprites,
// palettes and graphsy's other objects), and the list that tracks them all
// (jgl::globals::object_list, vtable 0x10068218): the base constructor adds
// each object to it, the base destructor takes it out, and graphsy's slot 0x0c
// (0x1003b2c0) deletes every object still in it. The list is a ring of nodes
// (vtable 0x10068220), linked both ways, from its head; new nodes go in before
// the head, at the ring's end.
//
// The list's start-up and its destruction at exit (0x10001250 to 0x10001290,
// which set its vtable and clear it, then walk its nodes) stay recompiled:
// they are the C runtime's static initialisers (#379).
#pragma once

#include "jgl/override.h"
#include "civ3/native.h"
#include "civ3/view.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// The base: its vtable alone, whose slot 0 is the scalar deleting destructor.
// The objects' fields from 0x04 on are their own classes' (the base
// constructor and destructor touch none of them).
struct ObjectLayout {
	static constexpr bool partial = true;

	uint32_t vtable;
};
static_assert(sizeof(ObjectLayout) == 4);

struct Object : civ3::View<Object, ObjectLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
};

struct ObjectNode;

// A node of the list (0x14 bytes, from jgl's operator new).
struct ObjectNodeLayout {
	uint32_t vtable; // 1 slot: its scalar deleting destructor
	civ3::gaddr<ObjectNode> prev;
	civ3::gaddr<ObjectNode> next;
	civ3::gaddr<Object> object;
	// What the list's add is given, 0 from the base constructor, its only
	// caller. Nothing reads it but the copies into the list's current_flag.
	uint8_t flag;
	uint8_t pad_11[3];
};
static_assert(offsetof(ObjectNodeLayout, prev) == 0x4);
static_assert(offsetof(ObjectNodeLayout, next) == 0x8);
static_assert(offsetof(ObjectNodeLayout, object) == 0xc);
static_assert(offsetof(ObjectNodeLayout, flag) == 0x10);
static_assert(sizeof(ObjectNodeLayout) == 0x14);

struct ObjectNode : civ3::View<ObjectNode, ObjectNodeLayout> {
	using View::View;
	CIV3_FIELDS(vtable, prev, next, object, flag)
};

// The list (0x1c bytes, a static of jgl's .data).
struct ObjectListLayout {
	uint32_t vtable; // 1 slot: its scalar deleting destructor
	// The object of the node at the cursor and that node's flag: the add
	// sets them to the new node's, and the base destructor to those of the
	// node before the one it removes. Only object_list_delete_all reads the
	// object; nothing reads the flag.
	civ3::gaddr<Object> current;
	uint8_t current_flag;
	uint8_t pad_09[3];
	int32_t count;
	civ3::gaddr<ObjectNode> head;
	civ3::gaddr<ObjectNode> cursor; // the node last added, or before the one last removed
	// Cleared by the list's destructors (0x10001440 and the exit's
	// 0x10001290); nothing else writes or reads it.
	uint32_t unknown_18;
};
static_assert(offsetof(ObjectListLayout, current) == 0x4);
static_assert(offsetof(ObjectListLayout, current_flag) == 0x8);
static_assert(offsetof(ObjectListLayout, count) == 0xc);
static_assert(offsetof(ObjectListLayout, head) == 0x10);
static_assert(offsetof(ObjectListLayout, cursor) == 0x14);
static_assert(offsetof(ObjectListLayout, unknown_18) == 0x18);
static_assert(sizeof(ObjectListLayout) == 0x1c);

struct ObjectList : civ3::View<ObjectList, ObjectListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, current, current_flag, count, head, cursor, unknown_18)
};

namespace object {

// The base constructor (0x10001310): the base's vtable, and the object added
// to the list.
Object construct(rc::Cpu& c, Object self);

// The base destructor (0x10001350): the base's vtable, and the object's node
// taken out of the list and deleted.
void destruct(rc::Cpu& c, Object self);

// The base's scalar deleting destructor (0x10001330, its vtable's slot 0).
Object scalar_deleting_destructor(rc::Cpu& c, Object self, uint32_t flags);

// The list's add (0x100014b0): a new node of `object` at the ring's end,
// which becomes the cursor. Returns the node.
civ3::gaddr<ObjectNode> list_add(rc::Cpu& c, ObjectList list, Object object, uint8_t flag);

// Deletes each object of the list in turn (0x10001410, which graphsy's
// slot 0x0c calls), through its own scalar deleting destructor, until none
// is left. Returns the count, 0.
int32_t list_delete_all(rc::Cpu& c);

// The list's scalar deleting destructor (0x10001440, its vtable's slot 0),
// and the node's (0x10001530).
ObjectList list_scalar_deleting_destructor(rc::Cpu& c, ObjectList list, uint32_t flags);
ObjectNode node_scalar_deleting_destructor(rc::Cpu& c, ObjectNode node, uint32_t flags);

} // namespace object

} // namespace jgl

JGL_NATIVE(thiscall, jgl::object::construct, object_construct);
JGL_NATIVE(thiscall, jgl::object::destruct, object_destruct);
JGL_NATIVE(thiscall, jgl::object::scalar_deleting_destructor, object_delete);
JGL_NATIVE(thiscall, jgl::object::list_add, object_list_add);
JGL_NATIVE(cdecl, jgl::object::list_delete_all, object_list_delete_all);
JGL_NATIVE(thiscall, jgl::object::list_scalar_deleting_destructor, object_list_delete);
JGL_NATIVE(thiscall, jgl::object::node_scalar_deleting_destructor, object_node_delete);
