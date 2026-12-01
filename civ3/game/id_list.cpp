// The game's lists of objects by id (civ3/include/civ3/game/id_list.h):
// the lookup, the insert its makers inline, the reset, growth and clear,
// and the deferred deletion's list.

#include "civ3/game/id_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace civ3::id_list {

namespace {

// The capacity a list without slots starts with.
constexpr uint32_t start_capacity = 100;

// An object's list-item base, at item_base in each object a list holds.
IdItem* item_of(void* obj) {
	return reinterpret_cast<IdItem*>((static_cast<uint8_t*>(obj) + static_cast<int32_t>(IdList::item_base)));
}

} // namespace

void* object(IdList* list, int32_t id) { return list->object(id); }

namespace {

// No free slots and none in use.
void empty(IdList* list) {
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
}

} // namespace

} // namespace civ3::id_list

civ3::IdList::IdList() {
	slots = nullptr;
	free_head = -1;
	free_count = 0;
	last = -1;
	capacity = 0;
}
civ3::IdList::~IdList() = default;

void civ3::IdList::delete_items() {
	IdList* list = this;
	if (!list->slots) return;
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		if (IdItem* object = list->slots[i].item) object->delete_with(1u);
		list->slots[i].item = nullptr;
	}
	crt::operator_delete(list->slots);
	list->slots = nullptr;
}

void civ3::IdList::reset(civ3::GameState& rules_state, int32_t capacity) {
	IdList* list = this;
	if (list->slots) {
		id_list::empty(list);
		for (int32_t i = 0; i < list->capacity; ++i) {
			list->slots[i].next_free = -1;
			if (list->slots[i].item) id_list::deferred_delete(rules_state, list->slots[i].item);
			list->slots[i].item = nullptr;
		}
		crt::operator_delete(list->slots);
		list->slots = nullptr;
	}
	list->capacity = capacity;
	list->slots = static_cast<IdSlot*>(crt::operator_new(static_cast<uint32_t>(capacity) * sizeof(IdSlot)));
	id_list::empty(list);
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		list->slots[i].item = nullptr;
	}
}

void civ3::IdList::grow() {
	IdList* list = this;
	const int32_t old = list->capacity;
	IdSlot* slots = list->slots;
	list->capacity = old * 2;
	list->slots = static_cast<IdSlot*>(crt::operator_new(static_cast<uint32_t>(old) * 2 * sizeof(IdSlot)));
	for (int32_t i = 0; i < list->capacity; ++i) {
		IdSlot* to = &list->slots[i];
		if (i < old) {
			IdSlot* from((slots + i));
			to->next_free = from->next_free;
			to->item = from->item;
		} else {
			to->next_free = -1;
			list->slots[i].item = nullptr;
		}
	}
	crt::operator_delete(slots);
}

void civ3::IdList::clear(civ3::GameState& rules_state, bool deferred) {
	IdList* list = this;
	id_list::empty(list);
	if (!list->slots) return;
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		if (IdItem* item = list->slots[i].item) {
			if (deferred) id_list::deferred_delete(rules_state, item);
			else item->delete_with(1u);
		}
		list->slots[i].item = nullptr;
	}
}

void civ3::id_list::deferred_delete(civ3::GameState& rules_state, IdItem* item) {
	if (!item) return;
	IdList* list = &rules_state.deferred_deletions;
	if (!list->slots) {
		list->capacity = id_list::start_capacity;
		list->slots = static_cast<IdSlot*>(crt::operator_new(id_list::start_capacity * sizeof(IdSlot)));
		id_list::empty(list);
		for (int32_t i = 0; i < list->capacity; ++i) {
			list->slots[i].next_free = -1;
			list->slots[i].item = nullptr;
		}
	}
	if (list->last == list->capacity - 1 && list->free_count == 0) list->grow();
	int32_t id;
	if (list->free_count <= 0) {
		id = list->last += 1;
	} else {
		list->free_count -= 1;
		id = list->free_head;
		list->free_head = list->slots[id].next_free;
	}
	list->slots[id].item = item;
	list->slots[id].next_free = -1;
}

void* civ3::IdList::insert(civ3::GameState& rules_state, int32_t& id, const std::function<void*()>& make) {
	IdList* list = this;
	const auto reset = [&] {
		if (!list->slots) list->reset(rules_state, static_cast<int32_t>(id_list::start_capacity));
	};
	if (id < 0) {
		reset();
		if (list->last == list->capacity - 1 && list->free_count == 0)
			list->grow();
		if (list->free_count > 0) {
			id = list->free_head;
			list->free_head = list->slots[id].next_free;
			list->free_count -= 1;
		} else {
			id = list->last += 1;
		}
		void* const obj = make();
		list->slots[id].item = obj ? id_list::item_of(obj) : nullptr;
		list->slots[id].next_free = -1;
		IdItem* item = list->slots[id].item;
		if (!item) return nullptr;
	return reinterpret_cast<uint8_t*>(item) - static_cast<int32_t>(IdList::item_base);
	}
	if (list->object(id)) return nullptr;
	void* const obj = make();
	if (!obj) return nullptr;
	list->put(rules_state, id, obj);
	return obj;
}

void civ3::IdList::put(civ3::GameState& rules_state, int32_t id, void* obj) {
	IdList* list = this;
	if (!list->slots) list->reset(rules_state, static_cast<int32_t>(id_list::start_capacity));
	IdItem* item = id_list::item_of(obj);
	if (id <= list->last && list->slots[id].item) {
		id_list::deferred_delete(rules_state, list->slots[id].item);
		list->slots[id].item = item;
		return;
	}
	while (id > list->capacity - 1) list->grow();
	// The slots between the last and this one become free.
	if (id > list->last) {
		for (int32_t free = list->last + 1; free != id; ++free) {
			list->last = free;
			list->slots[free].next_free = list->free_head;
			list->free_count += 1;
			list->free_head = free;
		}
		list->last = id;
	}
	IdSlot* slot = &list->slots[id];
	slot->item = item;
	// Taken off the free list if it is on it.
	if (list->free_head != -1) {
		if (list->free_head == id) {
			list->free_head = slot->next_free;
			list->free_count -= 1;
		} else {
			for (int32_t at = list->free_head; at != -1;) {
				IdSlot* before = &list->slots[at];
				if (before->next_free == id) {
					before->next_free = slot->next_free;
					list->free_count -= 1;
					break;
				}
				at = before->next_free;
			}
		}
	}
	slot->next_free = -1;
}

// deferred_deletions_flush(): each object handed to the deferred deletion
// deleted (its slot 0 with 1, from its list-item base), its slot freed
// first, as the turns and the saves' loads do between their steps.
void civ3::game::deferred_deletions_flush(civ3::GameState& rules_state) {
	civ3::IdList* list = &rules_state.deferred_deletions;
	for (int32_t i = 0; i <= list->last; ++i) {
		if (!list->slots) continue;
		civ3::IdSlot* slot = &list->slots[i];
		civ3::IdItem* item = slot->item;
		if (!item) continue;
		slot->item = nullptr;
		slot->next_free = list->free_head;
		list->free_head = i;
		list->free_count = list->free_count + 1;
		item->delete_with(1u);
	}
}
