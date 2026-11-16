// The base of jgl.dll's objects and the list that tracks them
// (jgl/include/jgl/object.h).

#include "jgl/object.h"

JGL_RECOMPILED(crt_operator_new);
JGL_RECOMPILED(crt_operator_delete);

namespace jgl::object {

namespace {

constexpr uint32_t node_size = 0x14;

// A node's or an object's scalar deleting destructor, through its vtable's
// slot 0, with 1: deleted.
void delete_through_vtable(rc::Cpu& c, uint32_t self) { civ3::call_virtual(c, self, 0, {1}); }

ObjectList the_list(rc::Cpu& c) { return ObjectList(c, globals::object_list); }

} // namespace

Object construct(rc::Cpu& c, Object self) {
	self.vtable() = globals::object_vtable;
	civ3::direct<list_add>(c, the_list(c), self, uint8_t{0});
	return self;
}

// The node of `self` is looked for from the head backwards. One that is not
// found leaves the cursor's node to be taken out in its place; and with a
// single node in the ring, that node goes whichever object it holds.
void destruct(rc::Cpu& c, Object self) {
	self.vtable() = globals::object_vtable;
	const ObjectList list = the_list(c);
	const ObjectNode head(c, list.head().get());
	if (!head) return;
	ObjectNode node(c, head.addr);
	bool found = false;
	do {
		if (node.object().get() == self.addr) {
			found = true;
			break;
		}
		node = ObjectNode(c, node.prev().get());
	} while (node != head);
	if (found) {
		list.cursor() = node;
		list.current() = Object(c, self.addr);
		list.current_flag() = node.flag().get();
	} else {
		node = ObjectNode(c, list.cursor().get());
	}
	const ObjectNode last(c, head.prev().get());
	if (last == head) {
		delete_through_vtable(c, head.addr);
		list.head() = nullptr;
		list.cursor() = nullptr;
		list.count() = 0;
		return;
	}
	if (head == node) list.head() = last;
	const ObjectNode before(c, node.prev().get());
	list.cursor() = before;
	list.current() = Object(c, before.object().get());
	list.current_flag() = before.flag().get();
	node.next()->prev() = before;
	before.next() = ObjectNode(c, node.next().get());
	delete_through_vtable(c, node.addr);
	--list.count();
}

Object scalar_deleting_destructor(rc::Cpu& c, Object self, uint32_t flags) {
	civ3::direct<destruct>(c, self);
	if (flags & 1) civ3::call(c, jgl_crt_operator_delete, {self.addr});
	return self;
}

// The original takes the new node for there even where operator new gives
// none, and so would write through null; its debug heap gives none only
// when the process is out of memory.
civ3::gaddr<ObjectNode> list_add(rc::Cpu& c, ObjectList list, Object object, uint8_t flag) {
	const ObjectNode node(c, civ3::call(c, jgl_crt_operator_new, {node_size}));
	if (node) {
		node.vtable() = globals::object_node_vtable;
		node.object() = object;
		node.flag() = flag;
	}
	if (const ObjectNode head(c, list.head().get()); head) {
		node.prev() = ObjectNode(c, head.prev().get());
		node.next() = head;
		head.prev() = node;
		node.prev()->next() = node;
	} else {
		list.head() = node;
		node.prev() = node;
		node.next() = node;
	}
	list.cursor() = node;
	++list.count();
	list.current() = object;
	list.current_flag() = node.flag().get();
	return node.addr;
}

// Each object's destructor takes its node out, which moves `current` to the
// object before it. The original tests the object it read last for null
// before each call, and reads it again only after one: with none there and
// objects left it never stops.
int32_t list_delete_all(rc::Cpu& c) {
	const ObjectList list = the_list(c);
	if (list.count() == 0) return 0;
	uint32_t object = list.current().get();
	for (;;) {
		if (object) {
			delete_through_vtable(c, object);
			object = list.current().get();
		}
		if (list.count() == 0) return 0;
	}
}

// Deletes the nodes after the head's next one, then the head, and leaves the
// list empty: with three or more nodes, the head's next one is never deleted.
// The list's vtable, which the original sets again first, is its own already.
ObjectList list_scalar_deleting_destructor(rc::Cpu& c, ObjectList list, uint32_t flags) {
	if (const ObjectNode head(c, list.head().get()); head) {
		const ObjectNode kept(c, head.next().get());
		for (ObjectNode n(c, kept.next().get()); n.addr != list.head().get(); n = ObjectNode(c, kept.next().get())) {
			kept.next() = ObjectNode(c, n.next().get());
			delete_through_vtable(c, n.addr);
		}
		if (const uint32_t last = list.head().get()) delete_through_vtable(c, last);
		list.unknown_18() = 0;
		list.count() = 0;
		list.head() = nullptr;
		list.cursor() = nullptr;
	}
	if (flags & 1) civ3::call(c, jgl_crt_operator_delete, {list.addr});
	return list;
}

// The node's vtable, which the original sets again first, is its own already.
ObjectNode node_scalar_deleting_destructor(rc::Cpu& c, ObjectNode node, uint32_t flags) {
	node.next() = nullptr;
	node.prev() = nullptr;
	if (flags & 1) civ3::call(c, jgl_crt_operator_delete, {node.addr});
	return node;
}

} // namespace jgl::object

JGL_ADAPTER(object_construct, jgl::object::construct);
JGL_ADAPTER(object_destruct, jgl::object::destruct);
JGL_ADAPTER(object_delete, jgl::object::scalar_deleting_destructor);
JGL_ADAPTER(object_list_add, jgl::object::list_add);
JGL_ADAPTER(object_list_delete_all, jgl::object::list_delete_all);
JGL_ADAPTER(object_list_delete, jgl::object::list_scalar_deleting_destructor);
JGL_ADAPTER(object_node_delete, jgl::object::node_scalar_deleting_destructor);
