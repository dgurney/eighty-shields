// The base of jgl.dll's objects and the list that tracks them
// (jgl/include/jgl/object.h).

#include "jgl/crt.h"
#include "jgl/object.h"

namespace jgl::object {

namespace {

constexpr uint32_t node_size = sizeof(jgl::ObjectNodeLayout);

} // namespace

Object construct(rc::Cpu& c, Object self) {
	self.vtable() = JGL_VTABLE(object_vtable);
	civ3::direct<list_add>(c, the_object_list(c), self, uint8_t{0});
	return self;
}

// The node of `self` is looked for from the head backwards. One that is not
// found leaves the cursor's node to be taken out in its place; and with a
// single node in the ring, that node goes whichever object it holds.
void destruct(rc::Cpu& c, Object self) {
	self.vtable() = JGL_VTABLE(object_vtable);
	const ObjectList list = the_object_list(c);
	const ObjectNode head(c, list.head().get());
	if (!head) return;
	ObjectNode node = head;
	bool found = false;
	do {
		if (node.object().get() == self) {
			found = true;
			break;
		}
		node = ObjectNode(c, node.prev().get());
	} while (node != head);
	if (found) {
		list.cursor() = node;
		list.current() = self;
		list.current_flag() = node.flag().get();
	} else {
		node = ObjectNode(c, list.cursor().get());
	}
	const ObjectNode last(c, head.prev().get());
	if (last == head) {
		head.delete_object(c, 1);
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
	node.delete_object(c, 1);
	--list.count();
}

// The original takes the new node for there even where operator new gives
// none, and so would write through null; its debug heap gives none only
// when the process is out of memory.
civ3::gaddr<ObjectNode> list_add(rc::Cpu& c, ObjectList list, Object object, uint8_t flag) {
	const ObjectNode node = ObjectNode(c, civ3::direct<jgl::crt::operator_new>(c, node_size).as<ObjectNode>());
	if (node) {
		node.vtable() = JGL_VTABLE(object_node_vtable);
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
	return node.ptr();
}

// Each object's destructor takes its node out, which moves `current` to the
// object before it. The original tests the object it read last for null
// before each call, and reads it again only after one: with none there and
// objects left it never stops.
int32_t list_delete_all(rc::Cpu& c) {
	const ObjectList list = the_object_list(c);
	if (list.count() == 0) return 0;
	Object object = *list.current();
	for (;;) {
		if (object) {
			object.delete_object(c, 1);
			object = *list.current();
		}
		if (list.count() == 0) return 0;
	}
}

// The node's vtable, which the original sets again first, is its own already.
ObjectNode node_scalar_deleting_destructor(rc::Cpu& c, ObjectNode node, uint32_t flags) {
	node.next() = nullptr;
	node.prev() = nullptr;
	if (flags & 1) civ3::direct<jgl::crt::operator_delete>(c, node.ptr());
	return node;
}

} // namespace jgl::object

JGL_ADAPTER(object_construct, jgl::object::construct);
JGL_ADAPTER(object_destruct, jgl::object::destruct);
JGL_ADAPTER(object_list_add, jgl::object::list_add);
JGL_ADAPTER(object_list_delete_all, jgl::object::list_delete_all);
JGL_ADAPTER(object_node_delete, jgl::object::node_scalar_deleting_destructor);
