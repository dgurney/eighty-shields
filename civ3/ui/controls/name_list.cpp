#include "civ3/crt/runtime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/list_template.h"
#include "civ3/text.h"
#include "civ3/ui/name_list.h"

#include <cstring>
#include <strings.h>

namespace civ3::ui {

namespace {

// Matches original cdq/xor/sub magnitude where INT32_MIN stays negative.

bool seek_index(NameList* list, int32_t k) {
	const int32_t count = list->count;
	if (k > count - 1) return false;
	list->cursor = list->first;
	if (k >= 0) {
		for (int32_t n = k; n > 0; --n) list->cursor = list->at_cursor()->next;
		list->index = k;
		return true;
	}
	const int32_t back = -k;
	if (back > count) return false;
	for (int32_t n = back; n > 0; --n) list->cursor = list->at_cursor()->prev;
	list->index = count + k;
	return true;
}

int32_t swap(NameList* self, int32_t a, int32_t b) {
	if (!name_list_seek(self, a)) return 0;
	NameNode* x = self->at_cursor();
	if (!name_list_seek(self, b)) return 0;
	NameNode* y = self->at_cursor();
	// Matches original XOR swap (zeros id if a == b).
	x->id ^= y->id;
	y->id ^= x->id;
	x->id ^= y->id;
	NameItem* item = x->item;
	x->item = y->item;
	y->item = item;
	return 1;
}

template <class V> void delete_through_base(V* object) {
	civ3::virtual_base<ArenaVirtualBase*>(&object->vbtable, 1)->destroy(1u);
}

gaddr<void> delete_arena_object(gaddr<void> object, ArenaVirtualBase* base, uint32_t flags, bool may_be_null) {
	Arena* arena = base->arena;
	base->vtable = CIV3_VTABLE(arena_object_vtable);
	object_arena() = arena;
	if ((flags & 1) && (object || !may_be_null)) {
		if (!arena) crt::free(object);
		object_arena() = nullptr;
	}
	return object;
}

ArenaVirtualBase* virtual_base(NameList* self) {
	return civ3::virtual_base<ArenaVirtualBase*>(&self->vbtable, 1);
}

void set_base_vtables(NameList* self, Vtable table = CIV3_VTABLE(name_list_base_vtable), Vtable base = CIV3_VTABLE(name_list_base_vbase_vtable)) {
	self->vtable = table;
	virtual_base(self)->vtable = base;
}

gaddr<void> delete_list_base(ArenaVirtualBase* base, uint32_t flags, Vtable vtable, Vtable vbase_vtable) {
	NameList* self = civ3::containing<NameList*>(base, NameList::base_size);
	set_base_vtables(self, vtable, vbase_vtable);
	name_list_clear(self);
	self->index = 0;
	return delete_arena_object(self, base, flags, true);
}

} // namespace

void name_list_clear(NameList* self) {
	if (!self->first) return;
	for (int32_t i = 0; i < self->count; ++i) {
		NameNode* node(self->first);
		self->cursor = node->next;
		NameItem* item = &*node->item;
		self->free_item(item);
		if (item) delete_through_base(item);
		civ3::cast<NameNode*>(self->first)->item = nullptr;
		if (self->first) delete_through_base(civ3::cast<NameNode*>(self->first));
		self->first = self->cursor;
	}
	self->first = 0;
	self->index = 0;
	self->count = 0;
}

// 0x00401540
void name_list_remove_cursor(NameList* self) {
	if (!self->first) return;
	NameNode* at = self->at_cursor();
	civ3::cast<NameNode*>(at->next)->prev = at->prev;
	civ3::cast<NameNode*>(at->prev)->next = at->next;
	NameNode* node = self->at_cursor();
	if (node == self->first) self->first = node->next;
	self->cursor = node->next;
	NameItem* item = &*node->item;
	self->free_item(item);
	if (item) delete_through_base(item);
	node->item = nullptr;
	delete_through_base(node);
	const int32_t count = self->count - 1;
	self->count = count;
	if (count == 0) self->first = 0;
	if (self->index > count - 1) self->index = count - 1;
}

NameList* name_list_base_construct(NameList* self, int32_t complete) {
	if (complete) {
		self->vbtable = CIV3_VTABLE(name_list_base_vbtable);
		ArenaVirtualBase* base = civ3::member_at<ArenaVirtualBase*>(self, NameList::base_size);
		base->vtable = CIV3_VTABLE(arena_object_vtable);
		base->arena = object_arena();
		object_arena() = nullptr;
	}
	set_base_vtables(self);
	self->first = 0;
	self->cursor = 0;
	self->count = 0;
	self->index = 0;
	self->arena = 0;
	return self;
}

void name_list_base_destruct(NameList* self) {
	set_base_vtables(self);
	name_list_clear(self);
	self->index = 0;
}

NameList* name_list_construct(NameList* self, int32_t complete) {
	if (complete) {
		self->vbtable = CIV3_VTABLE(name_list_vbtable);
		self->base_vtable = CIV3_VTABLE(arena_object_vtable);
		self->base_arena = object_arena();
		object_arena() = nullptr;
	}
	ArenaVirtualBase* base = virtual_base(self);
	self->vtable = CIV3_VTABLE(name_list_base_vtable);
	base->vtable = CIV3_VTABLE(name_list_base_vbase_vtable);
	self->first = 0;
	self->cursor = 0;
	self->count = 0;
	self->index = 0;
	self->arena = 0;
	self->vtable = CIV3_VTABLE(name_list_vtable);
	base->vtable = CIV3_VTABLE(name_list_vbase_vtable);
	return self;
}

void name_list_destruct_base(NameList* self) {
	arena_list_destruct(&self->base_vtable);
	self->base_vtable = CIV3_VTABLE(arena_object_vtable);
	object_arena() = self->base_arena;
}

int32_t name_list_count(NameList* self) { return self->count; }

int32_t name_list_seek(NameList* self, int32_t at) {
	const int32_t count = self->count;
	if (at > count - 1) return 0;
	self->cursor = self->first;
	if (at < 0) {
		const int32_t back = civ3::wrapping_abs(at);
		if (back > count) return 0;
		for (int32_t k = 0; k < back; ++k) self->cursor = self->at_cursor()->prev;
		self->index = at + count;
	} else {
		for (int32_t k = 0; k < at; ++k) self->cursor = self->at_cursor()->next;
		self->index = at;
	}
	return 1;
}

NameItem* name_list_next(NameList* self) {
	if (!self->first) return nullptr;
	self->advance();
	return self->at_cursor()->item;
}

int32_t name_list_cursor_id(NameList* self) { return self->first ? self->at_cursor()->id : 0; }

gaddr<char> name_list_cursor_name(NameList* self) {
	return self->first ? self->current()->name.as<char>() : nullptr;
}

int32_t name_list_add_named(NameList* self, gaddr<const char> name, int32_t id, uint32_t unknown_20, uint32_t tag) {
	self->name = name.as<int8_t>();
	self->unknown_20 = unknown_20;
	self->tag = tag;
	return static_cast<int32_t>(name_list_add(self, id));
}

// 0x0061b850
uint32_t name_list_add_first(NameList* list, gaddr<const char> name, int32_t id, uint32_t metadata, uint32_t tag) {
	list->name = name.as<int8_t>();
	list->unknown_20 = metadata;
	list->tag = tag;
	const uint32_t result = name_list_add(list, id);
	if (result) return result;
	int32_t slot = list->count;
	for (int32_t i = list->count - 1; i > 0; --i, --slot) {
		if (!seek_index(list, i)) continue;
		const int32_t count = list->count;
		const int32_t j = slot % count;
		NameNode* a(list->cursor);
		if (!seek_index(list, j)) continue;
		NameNode* b(list->cursor);
		a->id = a->id ^ b->id;
		b->id = b->id ^ a->id;
		a->id = a->id ^ b->id;
		NameItem* item = a->item;
		a->item = b->item;
		b->item = item;
	}
	return 0;
}

void name_list_sort(NameList* self, int32_t mode) {
	for (int32_t i = 0; i < self->count - 1; ++i) {
		name_list_seek(self, i);
		gaddr<char> best = name_list_cursor_name(self);
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self->count; ++j) {
			const gaddr<int8_t> name = name_list_next(self) ? self->current()->name : 0;
			const char* const left = chars(name.as<const char>());
			const char* const right = chars(best);
			const int order = mode == 1 ? strcasecmp(left, right) : std::strcmp(left, right);
			if (order < 0) {
				best = name_list_cursor_name(self);
				best_at = self->index;
			}
		}
		if (best_at != i) swap(self, best_at, i);
	}
}

int32_t name_list_fill_item(NameList* self, NameItem* item) {
	if (self->name) {
		const uint32_t size = static_cast<uint32_t>(std::strlen(chars(self->name.as<const char>()))) + 1;
		const gaddr<void> copy = self->arena ? engine::arena_alloc(civ3::cast<Arena*>(self->arena), static_cast<int32_t>(size))
		                                      : crt::malloc(size);
		item->name = copy.as<int8_t>();
		if (!copy) return 4;
		cstr::copy(chars(copy.as<char>()), chars(self->name.as<const char>()));
	}
	item->unknown_8 = self->unknown_20.integer();
	item->tag = self->tag;
	return 0;
}

void name_list_free_item(NameList* self, NameItem* item) {
	if (item->name && !self->arena) {
		crt::free(gaddr<void>(item->name));
		item->name = nullptr;
	}
}

uint32_t name_list_add(NameList* self, int32_t id) {
	return list_template::add(reinterpret_cast<list_template::Links*>(self), static_cast<uint32_t>(id),
	                          sizeof(NameItem), CIV3_VTABLE(name_item_vbtable), CIV3_VTABLE(name_item_vtable));
}

uint32_t picture_list_add(NameList* self, uint32_t id) {
	return list_template::add(reinterpret_cast<list_template::Links*>(self), id, sizeof(PictureItem),
	                          CIV3_VTABLE(picture_item_vbtable), CIV3_VTABLE(picture_item_vtable));
}

void name_list_virtual_base_destruct(gaddr<void> base) {
	name_list_base_destruct(civ3::cast<NameList*>((base - static_cast<int32_t>(NameList::base_size))));
}

gaddr<void> name_list_base_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(name_list_base_vtable), CIV3_VTABLE(name_list_base_vbase_vtable));
}

gaddr<void> palette_list_base_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(palette_list_base_vtable), CIV3_VTABLE(palette_list_base_virtual_vtable));
}

gaddr<void> name_list_base2_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
}

gaddr<void> arena_object_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_arena_object(base, base, flags, false);
}

gaddr<void> name_node_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_arena_object(NameNode::from_arena_base(base), base, flags, true);
}

gaddr<void> name_item_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_arena_object(NameItem::from_arena_base(base), base, flags, true);
}

gaddr<void> palette_item_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_arena_object(PaletteListItem::from_arena_base(base), base, flags, true);
}

gaddr<void> picture_item_delete(ArenaVirtualBase* base, uint32_t flags) {
	return delete_arena_object(civ3::containing<PictureItem*>(base, offsetof(PictureItem, base)), base, flags, true);
}

void arena_list_destruct(gaddr<void> arena_base) {
	NameList* list = NameList::from_arena_base(civ3::cast<ArenaVirtualBase*>(arena_base));
	list->vtable = CIV3_VTABLE(name_list_vtable);
	virtual_base(list)->vtable = CIV3_VTABLE(name_list_vbase_vtable);
	name_list_clear(list);
	list->index = 0;
	set_base_vtables(list);
	name_list_clear(list);
	list->index = 0;
}

gaddr<void> name_list_vbase_delete(ArenaVirtualBase* base, uint32_t flags) {
	const gaddr<void> list = reinterpret_cast<void*>(NameList::from_arena_base(base));
	arena_list_destruct(base);
	return delete_arena_object(list, base, flags, true);
}

} // namespace civ3::ui
