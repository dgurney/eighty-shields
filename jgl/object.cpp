// Base jgl.dll object and doubly-linked object tracking ring.

#include "jgl/crt.h"
#include "jgl/object.h"

namespace jgl::object {

namespace {

constexpr uint32_t node_size = sizeof(jgl::ObjectNode);

JGL_GLOBAL(the_object_list, object_list, ObjectList);

} // namespace

Object* construct(Object* self) {
	self->vtable = JGL_VTABLE(object_vtable);
	list_add(&the_object_list(), self, uint8_t{0});
	return self;
}

// The node of `self` is looked for from the head backwards. One that is not
// found leaves the cursor's node to be taken out in its place; and with a
// single node in the ring, that node goes whichever object it holds.
void destruct(Object* self) {
	self->vtable = JGL_VTABLE(object_vtable);
	ObjectList* list = &the_object_list();
	ObjectNode* head(list->head);
	if (!head) return;
	ObjectNode* node = head;
	bool found = false;
	do {
		if (node->object == self) {
			found = true;
			break;
		}
		node = civ3::cast<ObjectNode*>(node->prev);
	} while (node != head);
	if (found) {
		list->cursor = node;
		list->current = self;
		list->current_flag = node->flag;
	} else {
		node = civ3::cast<ObjectNode*>(list->cursor);
	}
	ObjectNode* last(head->prev);
	if (last == head) {
		head->delete_object(1);
		list->head = nullptr;
		list->cursor = nullptr;
		list->count = 0;
		return;
	}
	if (head == node) list->head = last;
	ObjectNode* before(node->prev);
	list->cursor = before;
	list->current = civ3::cast<Object*>(before->object);
	list->current_flag = before->flag;
	node->next->prev = before;
	before->next = civ3::cast<ObjectNode*>(node->next);
	node->delete_object(1);
	--list->count;
}

// The original takes the new node for there even where operator new gives
// none, and so would write through null; its debug heap gives none only
// when the process is out of memory.
ObjectNode* list_add(ObjectList* list, Object* object, uint8_t flag) {
	ObjectNode* node = civ3::cast<ObjectNode*>(jgl::crt::operator_new(node_size));
	if (node) {
		node->vtable = JGL_VTABLE(object_node_vtable);
		node->object = object;
		node->flag = flag;
	}
	if (ObjectNode* head(list->head); head) {
		node->prev = civ3::cast<ObjectNode*>(head->prev);
		node->next = head;
		head->prev = node;
		node->prev->next = node;
	} else {
		list->head = node;
		node->prev = node;
		node->next = node;
	}
	list->cursor = node;
	++list->count;
	list->current = object;
	list->current_flag = node->flag;
	return node;
}

// Each object's destructor takes its node out, which moves `current` to the
// object before it. The original tests the object it read last for null
// before each call, and reads it again only after one: with none there and
// objects left it never stops.
int32_t list_delete_all() {
	ObjectList* list = &the_object_list();
	if (list->count == 0) return 0;
	Object* object = &*list->current;
	for (;;) {
		if (object) {
			object->delete_object(1);
			object = list->current;
		}
		if (list->count == 0) return 0;
	}
}

// The node's vtable, which the original sets again first, is its own already.
ObjectNode* node_scalar_deleting_destructor(ObjectNode* node, uint32_t flags) {
	node->next = nullptr;
	node->prev = nullptr;
	if (flags & 1) jgl::crt::operator_delete(node);
	return node;
}

} // namespace jgl::object

