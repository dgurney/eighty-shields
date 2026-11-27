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

// An object's list-item base, at item_base in each object a list holds.
gaddr<IdItem> item_of(gaddr<void> obj) {
	return (obj.as<uint8_t>() + static_cast<int32_t>(IdList::item_base)).as<IdItem>();
}

} // namespace

gaddr<void> object(IdList list, int32_t id) { return list.object(id); }

namespace {

// No free slots and none in use.
void empty(IdList list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
}

} // namespace

void reset(IdList list, int32_t capacity) {
	if (list.slots().get()) {
		empty(list);
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			if (list.slots()[u32(i)].item()) deferred_delete(list.slots()[u32(i)].item());
			list.slots()[u32(i)].item() = nullptr;
		}
		crt::operator_delete(list.slots().get());
		list.slots().set(nullptr);
	}
	list.capacity() = capacity;
	list.slots().set(crt::operator_new(u32(capacity) * sizeof(IdSlot::Layout)).as<IdSlot>());
	empty(list);
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		list.slots()[u32(i)].item() = nullptr;
	}
}

void grow(IdList list) {
	const int32_t old = list.capacity();
	const gaddr<IdSlot> slots = list.slots().get();
	list.capacity() = old * 2;
	list.slots().set(crt::operator_new(u32(old) * 2 * sizeof(IdSlot::Layout)).as<IdSlot>());
	for (int32_t i = 0; i < list.capacity(); ++i) {
		const IdSlot to = list.slots()[u32(i)];
		if (i < old) {
			const IdSlot from(slots.plus(i));
			to.next_free() = from.next_free().get();
			to.item() = from.item().get();
		} else {
			to.next_free() = -1;
			list.slots()[u32(i)].item() = nullptr;
		}
	}
	crt::operator_delete(slots);
}

void clear(IdList list, bool deferred) {
	empty(list);
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const IdItem item = *list.slots()[u32(i)].item()) {
			if (deferred) deferred_delete(item.ptr());
			else item.delete_with(1u);
		}
		list.slots()[u32(i)].item() = nullptr;
	}
}

void deferred_delete(gaddr<IdItem> item) {
	if (!item) return;
	const IdList list = the_deferred_deletions();
	if (!list.slots().get()) {
		list.capacity() = start_capacity;
		list.slots().set(crt::operator_new(start_capacity * sizeof(IdSlot::Layout)).as<IdSlot>());
		empty(list);
		for (int32_t i = 0; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next_free() = -1;
			list.slots()[u32(i)].item() = nullptr;
		}
	}
	if (list.last() == list.capacity() - 1 && list.free_count() == 0) grow(list);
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

gaddr<void> insert(IdList list, int32_t& id, const std::function<gaddr<void>()>& make) {
	const auto reset = [&] {
		if (!list.slots().get()) civ3::id_list::reset(list, static_cast<int32_t>(start_capacity));
	};
	if (id < 0) {
		reset();
		if (list.last() == list.capacity() - 1 && list.free_count() == 0)
			civ3::id_list::grow(list);
		if (list.free_count() > 0) {
			id = list.free_head();
			list.free_head() = list.slots()[u32(id)].next_free();
			list.free_count() -= 1;
		} else {
			id = list.last() += 1;
		}
		const gaddr<void> obj = make();
		list.slots()[u32(id)].item() = obj ? item_of(obj) : nullptr;
		list.slots()[u32(id)].next_free() = -1;
		const gaddr<IdItem> item = list.slots()[u32(id)].item();
		return item ? (item.as<uint8_t>() - static_cast<int32_t>(IdList::item_base)).as<void>() : nullptr;
	}
	if (list.object(id)) return nullptr;
	const gaddr<void> obj = make();
	if (!obj) return nullptr;
	put(list, id, obj);
	return obj;
}

void put(IdList list, int32_t id, gaddr<void> obj) {
	if (!list.slots().get()) civ3::id_list::reset(list, static_cast<int32_t>(start_capacity));
	const gaddr<IdItem> item = item_of(obj);
	if (id <= list.last() && list.slots()[u32(id)].item()) {
		civ3::id_list::deferred_delete(list.slots()[u32(id)].item());
		list.slots()[u32(id)].item() = item;
		return;
	}
	while (id > list.capacity() - 1) civ3::id_list::grow(list);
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

// deferred_deletions_flush(): each object handed to the deferred deletion
// deleted (its slot 0 with 1, from its list-item base), its slot freed
// first, as the turns and the saves' loads do between their steps.
void civ3::game::deferred_deletions_flush() {
	const civ3::IdList list = the_deferred_deletions();
	for (int32_t i = 0; i <= list.last(); ++i) {
		if (!list.slots().get()) continue;
		const civ3::IdSlot slot = list.slots()[static_cast<uint32_t>(i)];
		const civ3::IdItem item = *slot.item();
		if (!item) continue;
		slot.item() = nullptr;
		slot.next_free() = list.free_head().get();
		list.free_head() = i;
		list.free_count() = list.free_count() + 1;
		item.delete_with(1u);
	}
}
