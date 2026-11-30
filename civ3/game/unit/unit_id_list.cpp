// A list of unit ids (civ3/include/civ3/game/unit_id_list.h): its adds and
// its deleting destructors.

#include "civ3/crt/runtime.h"
#include "civ3/game/unit_id_list.h"
#include "civ3/guest/override.h"

using civ3::UnitIdList;
using civ3::UnitIdNode;

int32_t civ3::UnitIdList::insert(int32_t id, UnitIdNode* before) {
	UnitIdList* list = this;
	// A node of `id` before `before`, or at the front where `before` is none
	// or the first.
	const auto node = [&] {
		UnitIdNode* at(static_cast<UnitIdNode*>(civ3::crt::operator_new(uint32_t{sizeof(UnitIdNode)})));
		if (!at) return at;
		UnitIdNode* n = at;
		new (n) civ3::UnitIdNode;
		n->id = id;
		n->next = nullptr;
		n->prev = nullptr;
		return at;
	};
	if (before && before->prev) {
		UnitIdNode* after = before;
		UnitIdNode* at = node();
		UnitIdNode* n = at;
		after->prev->next = at;
		n->prev = after->prev;
		after->prev = at;
		n->next = before;
	} else {
		UnitIdNode* at = node();
		if (UnitIdNode* first = list->first) {
			first->prev = at;
			at->next = list->first;
			list->first = at;
		} else {
			list->last = at;
			list->first = at;
		}
	}
	return list->count += 1;
}

int32_t civ3::UnitIdList::insert_after(int32_t id, UnitIdNode* after) {
	UnitIdList* list = this;
	const auto node = [&] {
		UnitIdNode* at(static_cast<UnitIdNode*>(civ3::crt::operator_new(uint32_t{sizeof(UnitIdNode)})));
		if (!at) return at;
		UnitIdNode* n = at;
		new (n) civ3::UnitIdNode;
		n->id = id;
		n->next = nullptr;
		n->prev = nullptr;
		return at;
	};
	if (after && after->next) {
		UnitIdNode* before = after;
		UnitIdNode* at = node();
		UnitIdNode* n = at;
		before->next->prev = at;
		n->next = before->next;
		before->next = at;
		n->prev = after;
	} else {
		UnitIdNode* at = node();
		if (UnitIdNode* last = list->last) {
			last->next = at;
			at->prev = list->last;
			list->last = at;
		} else {
			list->first = at;
			list->last = at;
		}
	}
	return list->count += 1;
}

int32_t civ3::UnitIdList::append(int32_t id) {
	UnitIdList* list = this;
	UnitIdNode* at(static_cast<UnitIdNode*>(civ3::crt::operator_new(sizeof(UnitIdNode))));
	if (at) {
		UnitIdNode* n = at;
		new (n) civ3::UnitIdNode;
		n->id = id;
		n->next = nullptr;
		n->prev = nullptr;
	}
	if (UnitIdNode* last = list->last) {
		last->next = at;
		at->prev = list->last;
		list->last = at;
	} else {
		list->first = at;
		list->last = at;
	}
	return list->count += 1;
}

civ3::UnitIdNode* civ3::UnitIdNode::delete_with(uint32_t flags) {
	UnitIdNode* node = this;
	if (flags & 1) civ3::crt::operator_delete(node);
	return node;
}

civ3::UnitIdList* civ3::UnitIdList::delete_with(uint32_t flags) {
	UnitIdList* list = this;
	for (UnitIdNode* cur = list->first; cur;) {
		UnitIdNode* next = cur->next;
		cur->delete_with(1);
		cur = next;
	}
	list->first = nullptr;
	list->last = nullptr;
	list->count = 0;
	if (flags & 1) civ3::crt::operator_delete(list);
	return list;
}
