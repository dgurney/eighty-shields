// The game's lookup of an object in a list by id and the insert its makers
// inline (civ3/include/civ3/game/id_list.h).

#include "civ3/game/id_list.h"
#include "civ3/override.h"

CIV3_RECOMPILED(id_list_reset);
CIV3_RECOMPILED(id_list_grow);
CIV3_RECOMPILED(deferred_delete);

namespace civ3::id_list {

namespace {

// The capacity a list without slots starts with.
constexpr uint32_t start_capacity = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

uint32_t object(rc::Cpu&, IdList list, int32_t id) { return list.object(id); }

uint32_t insert(rc::Cpu& c, uint32_t depth, IdList list, int32_t& id, const std::function<uint32_t()>& make) {
	const auto reset = [&] {
		if (!list.slots().get()) method_at(c, depth, civ3_id_list_reset, list.addr, {start_capacity});
	};
	if (id < 0) {
		reset();
		if (list.last() == list.capacity() - 1 && list.free_count() == 0)
			method_at(c, depth, civ3_id_list_grow, list.addr);
		if (list.free_count() > 0) {
			id = list.free_head();
			list.free_head() = list.slots()[u32(id)].next_free();
			list.free_count() -= 1;
		} else {
			id = list.last() += 1;
		}
		const uint32_t obj = make();
		list.slots()[u32(id)].item() = obj ? obj + IdList::item_base : 0;
		list.slots()[u32(id)].next_free() = -1;
		const uint32_t item = list.slots()[u32(id)].item();
		return item ? item - IdList::item_base : 0;
	}
	if (list.object(id)) return 0;
	const uint32_t obj = make();
	if (!obj) return 0;
	put(c, depth, list, id, obj);
	return obj;
}

void put(rc::Cpu& c, uint32_t depth, IdList list, int32_t id, uint32_t obj) {
	if (!list.slots().get()) method_at(c, depth, civ3_id_list_reset, list.addr, {start_capacity});
	const uint32_t item = obj + IdList::item_base;
	if (id <= list.last() && list.slots()[u32(id)].item()) {
		method_at(c, depth, civ3_deferred_delete, list.slots()[u32(id)].item());
		list.slots()[u32(id)].item() = item;
		return;
	}
	while (id > list.capacity() - 1) method_at(c, depth, civ3_id_list_grow, list.addr);
	// The slots between the last and this one become free.
	if (id > list.last()) {
		for (int32_t free = list.last() + 1; free != id; ++free) {
			list.last() = free;
			list.slots()[u32(free)].next_free() = list.free_head();
			list.free_count() += 1;
			list.free_head() = free;
		}
		list.last() = id;
	}
	const IdSlot slot = list.slots()[u32(id)];
	slot.item() = item;
	// Taken off the free list if it is on it.
	if (list.free_head() != -1) {
		if (list.free_head() == id) {
			list.free_head() = slot.next_free();
			list.free_count() -= 1;
		} else {
			for (int32_t at = list.free_head(); at != -1;) {
				const IdSlot before = list.slots()[u32(at)];
				if (before.next_free() == id) {
					before.next_free() = slot.next_free();
					list.free_count() -= 1;
					break;
				}
				at = before.next_free();
			}
		}
	}
	slot.next_free() = -1;
}

} // namespace civ3::id_list

CIV3_ADAPTER(id_list_object, civ3::id_list::object);
