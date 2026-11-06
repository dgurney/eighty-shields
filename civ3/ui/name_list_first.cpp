// The name list's add at the front (0x0061b850, docs/re/interface.md, "The
// name list"): the list's add, then the new last node's id and item swapped
// down to the first node, a pair at a time, by the list's inlined seek by
// index, as the original does.

#include "civ3/override.h"
#include "civ3/ui/name_list.h"

CIV3_RECOMPILED(name_list_add);

namespace {

using civ3::NameList;
using civ3::NameNode;

// The cursor on the node of index `k` (negative from the end), the index
// field the seek's; false, and nothing moved, for an index out of the list.
bool seek(NameList list, int32_t k) {
	const int32_t count = list.count();
	if (k > count - 1) return false;
	list.cursor() = list.first();
	if (k >= 0) {
		for (int32_t n = k; n > 0; --n) list.cursor() = NameNode(list.mem, list.cursor()).next();
		list.index() = k;
		return true;
	}
	const int32_t back = -k;
	if (back > count) return false;
	for (int32_t n = back; n > 0; --n) list.cursor() = NameNode(list.mem, list.cursor()).prev();
	list.index() = count + k;
	return true;
}

} // namespace

CIV3_THISCALL(name_list_add_first, 4) {
	const NameList list(c, c.ecx);
	list.name().set(A(0));
	list.unknown_20() = A(2);
	list.tag() = A(3);
	const uint32_t result = civ3::call_method(c, civ3_name_list_add, list.addr, {A(1)});
	if (result) return result;
	int32_t slot = list.count();
	for (int32_t i = list.count() - 1; i > 0; --i, --slot) {
		if (!seek(list, i)) continue;
		const int32_t count = list.count();
		const int32_t j = slot % count;
		const NameNode a(c, list.cursor());
		if (!seek(list, j)) continue;
		const NameNode b(c, list.cursor());
		// The original's xor swap of the ids, then the items.
		a.id() = a.id() ^ b.id();
		b.id() = b.id() ^ a.id();
		a.id() = a.id() ^ b.id();
		const uint32_t item = a.item().get();
		a.item().set(b.item().get());
		b.item().set(item);
	}
	return 0;
}
