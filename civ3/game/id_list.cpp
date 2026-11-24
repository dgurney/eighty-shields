// The game's lists of objects by id (civ3/include/civ3/game/id_list.h):
// the lookup, the insert its makers inline, the reset, growth and clear,
// and the deferred deletion's list.

#include "civ3/game/native/id_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/override.h"


namespace {

CIV3_GLOBAL(the_deferred_deletions, deferred_deletions, civ3::IdList);

} // namespace

namespace civ3::id_list {

namespace {

// The capacity a list without slots starts with.
constexpr uint32_t start_capacity = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

uint32_t object(rc::Cpu&, IdList list, int32_t id) { return list.object(id); }

namespace {

// No free slots and none in use.
void empty(IdList list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
}

} // namespace

void reset(rc::Cpu& c, IdList list, int32_t capacity) {
	if (list.slots().get()) {
		empty(list);
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			if (list.slots()[u32(i)].item()) direct<deferred_delete>(c, list.slots()[u32(i)].item());
			list.slots()[u32(i)].item() = 0;
		}
		direct<crt::operator_delete>(c, gaddr<void>(list.slots().get()));
		list.slots().set(0);
	}
	list.capacity() = capacity;
	list.slots().set(direct<crt::operator_new>(c, u32(capacity) * sizeof(IdSlot::Layout)).addr);
	empty(list);
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		list.slots()[u32(i)].item() = 0;
	}
}

void grow(rc::Cpu& c, IdList list) {
	const int32_t old = list.capacity();
	const uint32_t slots = list.slots().get();
	list.capacity() = old * 2;
	list.slots().set(direct<crt::operator_new>(c, u32(old) * 2 * sizeof(IdSlot::Layout)).addr);
	for (int32_t i = 0; i < list.capacity(); ++i) {
		const IdSlot to = list.slots()[u32(i)];
		if (i < old) {
			const IdSlot from(c, slots + u32(i) * sizeof(IdSlot::Layout));
			to.next_free() = from.next_free().get();
			to.item() = from.item().get();
		} else {
			to.next_free() = -1;
			list.slots()[u32(i)].item() = 0;
		}
	}
	direct<crt::operator_delete>(c, gaddr<void>(slots));
}

void clear(rc::Cpu& c, IdList list, bool deferred) {
	empty(list);
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const uint32_t item = list.slots()[u32(i)].item()) {
			if (deferred) direct<deferred_delete>(c, item);
			else IdItem(c, item).delete_with(c, 1u);
		}
		list.slots()[u32(i)].item() = 0;
	}
}

void deferred_delete(rc::Cpu& c, uint32_t item) {
	if (!item) return;
	const IdList list = the_deferred_deletions(c);
	if (!list.slots().get()) {
		list.capacity() = start_capacity;
		list.slots().set(direct<crt::operator_new>(c, start_capacity * sizeof(IdSlot::Layout)).addr);
		empty(list);
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			list.slots()[u32(i)].item() = 0;
		}
	}
	if (list.last() == list.capacity() - 1 && list.free_count() == 0) grow(c, list);
	int32_t id;
	if (list.free_count() <= 0) {
		id = list.last() += 1;
	} else {
		list.free_count() -= 1;
		id = list.free_head();
		list.free_head() = list.slots()[u32(id)].next_free();
	}
	list.slots()[u32(id)].item() = item;
	list.slots()[u32(id)].next_free() = -1;
}

uint32_t insert(rc::Cpu& c, uint32_t depth, IdList list, int32_t& id, const std::function<uint32_t()>& make) {
	const auto reset = [&] {
		if (!list.slots().get()) civ3::direct_at<civ3::id_list::reset>(c, depth, civ3::IdList(c, list.addr),
			static_cast<int32_t>(start_capacity));
	};
	if (id < 0) {
		reset();
		if (list.last() == list.capacity() - 1 && list.free_count() == 0)
			civ3::direct_at<civ3::id_list::grow>(c, depth, civ3::IdList(c, list.addr));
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
	if (!list.slots().get()) civ3::direct_at<civ3::id_list::reset>(c, depth, civ3::IdList(c, list.addr),
		static_cast<int32_t>(start_capacity));
	const uint32_t item = obj + IdList::item_base;
	if (id <= list.last() && list.slots()[u32(id)].item()) {
		civ3::direct_at<civ3::id_list::deferred_delete>(c, depth, list.slots()[u32(id)].item());
		list.slots()[u32(id)].item() = item;
		return;
	}
	while (id > list.capacity() - 1) civ3::direct_at<civ3::id_list::grow>(c, depth, civ3::IdList(c, list.addr));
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
CIV3_ADAPTER(id_list_reset, civ3::id_list::reset);
CIV3_ADAPTER(id_list_grow, civ3::id_list::grow);
CIV3_ADAPTER(id_list_clear, civ3::id_list::clear);
// deferred_deletions_flush(): each object handed to the deferred deletion
// deleted (its slot 0 with 1, from its list-item base), its slot freed
// first, as the turns and the saves' loads do between their steps.
void civ3::game::deferred_deletions_flush(rc::Cpu& c) {
	const civ3::IdList list = the_deferred_deletions(c);
	for (int32_t i = 0; i <= list.last(); ++i) {
		if (!list.slots().get()) continue;
		const civ3::IdSlot slot = list.slots()[static_cast<uint32_t>(i)];
		const uint32_t item = slot.item();
		if (!item) continue;
		slot.item() = 0;
		slot.next_free() = list.free_head().get();
		list.free_head() = i;
		list.free_count() = list.free_count() + 1;
		civ3::IdItem(c, item).delete_with_at(c, 4, 1u);
	}
}
CIV3_ADAPTER(deferred_deletions_flush, civ3::game::deferred_deletions_flush);

CIV3_ADAPTER(deferred_delete, civ3::id_list::deferred_delete);
