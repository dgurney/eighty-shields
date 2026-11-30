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
	if (!self->seek(a)) return 0;
	NameNode* x = self->at_cursor();
	if (!self->seek(b)) return 0;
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

} // namespace

void* delete_arena_object(void* object, ArenaVirtualBase* base, uint32_t flags, bool may_be_null) {
	Arena* arena = base->arena;
	object_arena() = arena;
	if ((flags & 1) && (object || !may_be_null)) {
		if (!arena) crt::free(object);
		object_arena() = nullptr;
	}
	return object;
}

} // namespace civ3::ui

void civ3::NameList::clear_names() {
	NameList* self = this;
	self->clear();
}

// 0x00401540
void civ3::NameList::remove_cursor() {
	NameList* self = this;
	if (!self->first) return;
	NameNode* at = self->at_cursor();
	at->next->prev = at->prev;
	at->prev->next = at->next;
	NameNode* node = self->at_cursor();
	if (node == self->first) self->first = node->next;
	self->cursor = node->next;
	NameItem* item = node->item;
	self->free_item(item);
	if (item) item->destroy(1);
	node->item = nullptr;
	node->destroy(1);
	const int32_t count = self->count - 1;
	self->count = count;
	if (count == 0) self->first = 0;
	if (self->index > count - 1) self->index = count - 1;
}

namespace civ3::ui {

NameList* name_list_construct(NameList* self) {
	new (self) NameList;
	self->base_arena() = object_arena();
	object_arena() = nullptr;
	self->first = 0;
	self->cursor = 0;
	self->count = 0;
	self->index = 0;
	self->arena = 0;
	return self;
}

} // namespace civ3::ui

void civ3::NameList::destruct() {
	NameList* self = this;
	self->clear();
	self->index = 0;
	self->clear(true);
	self->index = 0;
}

void civ3::NameList::destruct_base() {
	NameList* self = this;
	self->destruct();
	object_arena() = self->base_arena();
}

int32_t civ3::NameList::item_count() {
	NameList* self = this;
	return self->count;
}

int32_t civ3::NameList::seek(int32_t at) {
	NameList* self = this;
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

civ3::NameItem* civ3::NameList::next() {
	NameList* self = this;
	if (!self->first) return nullptr;
	self->advance();
	return self->at_cursor()->item;
}

int32_t civ3::NameList::cursor_id() {
	NameList* self = this;
	return self->first ? self->at_cursor()->id : 0;
}

char* civ3::NameList::cursor_name() {
	NameList* self = this;
	return self->first ? reinterpret_cast<char*>(self->current()->name) : nullptr;
}

int32_t civ3::NameList::add_named(const char* name, int32_t id, uint32_t unknown_20, uint32_t tag) {
	NameList* self = this;
	self->name = reinterpret_cast<int8_t*>(const_cast<char*>(name));
	self->unknown_20 = unknown_20;
	self->tag = tag;
	return static_cast<int32_t>(self->add(id));
}

// 0x0061b850
uint32_t civ3::NameList::add_first(const char* name, int32_t id, uint32_t metadata, uint32_t tag) {
	NameList* list = this;
	list->name = reinterpret_cast<int8_t*>(const_cast<char*>(name));
	list->unknown_20 = metadata;
	list->tag = tag;
	const uint32_t result = list->add(id);
	if (result) return result;
	int32_t slot = list->count;
	for (int32_t i = list->count - 1; i > 0; --i, --slot) {
		if (!ui::seek_index(list, i)) continue;
		const int32_t count = list->count;
		const int32_t j = slot % count;
		NameNode* a(list->cursor);
		if (!ui::seek_index(list, j)) continue;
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

void civ3::NameList::sort(int32_t mode) {
	NameList* self = this;
	for (int32_t i = 0; i < self->count - 1; ++i) {
		self->seek(i);
		char* best = self->cursor_name();
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self->count; ++j) {
			int8_t* const name = self->next() ? self->current()->name : 0;
			const char* const left = (reinterpret_cast<const char*>(name));
			const char* const right = best;
			const int order = mode == 1 ? strcasecmp(left, right) : std::strcmp(left, right);
			if (order < 0) {
				best = self->cursor_name();
				best_at = self->index;
			}
		}
		if (best_at != i) ui::swap(self, best_at, i);
	}
}

uint32_t civ3::NameList::fill_item(NameItem* item) {
	NameList* self = this;
	if (self->name) {
		const uint32_t size = static_cast<uint32_t>(std::strlen((reinterpret_cast<const char*>(self->name)))) + 1;
		void* const copy = self->arena ? engine::arena_alloc(static_cast<Arena*>(self->arena), static_cast<int32_t>(size))
		                                      : crt::malloc(size);
		item->name = static_cast<int8_t*>(copy);
		if (!copy) return 4;
		cstr::copy((static_cast<char*>(copy)), (reinterpret_cast<const char*>(self->name)));
	}
	item->unknown_8 = self->unknown_20.integer();
	item->tag = self->tag;
	return 0;
}

void civ3::NameList::free_item(NameItem* item) {
	NameList* self = this;
	if (item->name && !self->arena) {
		crt::free(static_cast<void*>(item->name));
		item->name = nullptr;
	}
}

uint32_t civ3::NameList::add(int32_t id) {
	NameList* self = this;
	return list_template::add(self, static_cast<uint32_t>(id));
}

uint32_t civ3::PictureList::add(uint32_t id) {
	PictureList* self = this;
	return list_template::add(self, id);
}

namespace civ3::ui {

} // namespace civ3::ui

void civ3::ArenaVirtualBase::destroy(uint32_t flags) { ui::delete_arena_object(this, this, flags, false); }

void civ3::NameItem::destroy(uint32_t flags) { ui::delete_arena_object(this, this, flags, true); }

void civ3::PictureItem::destroy(uint32_t flags) { ui::delete_arena_object(this, this, flags, true); }

void civ3::PaletteListItem::destroy(uint32_t flags) { ui::delete_arena_object(this, this, flags, true); }

void civ3::NameList::destroy(uint32_t flags) {
	NameList* self = this;
	self->NameList::destruct();
	ui::delete_arena_object(self, self, flags, true);
}
