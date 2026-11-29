// A list of unit ids (civ3/include/civ3/game/unit_id_list.h): its adds and
// its deleting destructors.

#include "civ3/crt/runtime.h"
#include "civ3/game/unit_id_list.h"
#include "civ3/guest/override.h"

using civ3::UnitIdList;
using civ3::UnitIdNode;

namespace civ3::game {

int32_t unit_id_list_insert(UnitIdList list, int32_t id, UnitIdNode before) {
	// A node of `id` before `before`, or at the front where `before` is none
	// or the first.
	const auto node = [&] {
		const UnitIdNode at(civ3::crt::operator_new(uint32_t{sizeof(UnitIdNode::Layout)}).as<UnitIdNode>());
		if (!at) return at;
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
		return at;
	};
	if (before && before.prev()) {
		const UnitIdNode after = before;
		const UnitIdNode at = node();
		const UnitIdNode n = at;
		after.prev()->next() = at;
		n.prev() = after.prev();
		after.prev() = at;
		n.next() = before;
	} else {
		const UnitIdNode at = node();
		if (const UnitIdNode first = *list.first()) {
			first.prev() = at;
			at.next() = list.first();
			list.first() = at;
		} else {
			list.last() = at;
			list.first() = at;
		}
	}
	return list.count() += 1;
}

int32_t unit_id_list_insert_after(UnitIdList list, int32_t id, UnitIdNode after) {
	const auto node = [&] {
		const UnitIdNode at(civ3::crt::operator_new(uint32_t{sizeof(UnitIdNode::Layout)}).as<UnitIdNode>());
		if (!at) return at;
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
		return at;
	};
	if (after && after.next()) {
		const UnitIdNode before = after;
		const UnitIdNode at = node();
		const UnitIdNode n = at;
		before.next()->prev() = at;
		n.next() = before.next();
		before.next() = at;
		n.prev() = after;
	} else {
		const UnitIdNode at = node();
		if (const UnitIdNode last = *list.last()) {
			last.next() = at;
			at.prev() = list.last();
			list.last() = at;
		} else {
			list.first() = at;
			list.last() = at;
		}
	}
	return list.count() += 1;
}

} // namespace civ3::game

int32_t civ3::game::unit_id_list_append(UnitIdList list, int32_t id) {
	const UnitIdNode at(civ3::crt::operator_new(sizeof(UnitIdNode::Layout)).as<UnitIdNode>());
	if (at) {
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
	}
	if (const UnitIdNode last = *list.last()) {
		last.next() = at;
		at.prev() = list.last();
		list.last() = at;
	} else {
		list.first() = at;
		list.last() = at;
	}
	return list.count() += 1;
}

civ3::UnitIdNode civ3::game::unit_id_node_delete(UnitIdNode node, uint32_t flags) {
	node.vtable() = CIV3_VTABLE(unit_id_node_vtable);
	if (flags & 1) civ3::crt::operator_delete(node.ptr());
	return node;
}

civ3::UnitIdList civ3::game::unit_id_list_delete(UnitIdList list, uint32_t flags) {
	list.vtable() = CIV3_VTABLE(unit_ids_vtable);
	for (UnitIdNode cur = *list.first(); cur;) {
		const UnitIdNode next = *cur.next();
		cur.delete_with(1);
		cur = next;
	}
	list.first() = nullptr;
	list.last() = nullptr;
	list.count() = 0;
	if (flags & 1) civ3::crt::operator_delete(list.ptr());
	return list;
}
