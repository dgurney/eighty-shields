// The name list (civ3/include/civ3/ui/name_list.h, docs/re/interface.md, "The
// name list"): its constructor and its base's destructor, its cursor, its
// staged add and sort, and its vtable's fill and free of an item. The list
// template's code is the same in both releases but for the compilers':
// Steam's interface methods are compiled without optimisation, and GOG's
// sort inlines strcmp and the swap of two nodes (Steam 0x00401730).

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/name_list.h"

#include <cstring>
#include <strings.h>

CIV3_RECOMPILED(name_list_add);
CIV3_RECOMPILED(arena_list_destruct);
CIV3_HAND_WRITTEN(arena_alloc);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The magnitude the list's seek takes of a negative index, as the
// original's cdq, xor and sub make it: INT32_MIN stays itself.
int32_t magnitude(int32_t at) {
	const uint32_t sign = at < 0 ? 0xffffffffu : 0;
	return static_cast<int32_t>((u32(at) ^ sign) - sign);
}

// The nodes at two indices swapped in place: their ids (exchanged with
// xors, which leave 0 where both are the same node) and their items. 1, or 0
// where either index is out of the list.
int32_t swap(rc::Cpu& c, NameList self, int32_t a, int32_t b) {
	if (!direct<name_list_seek>(c, self, a)) return 0;
	const NameNode x = self.at_cursor();
	if (!direct<name_list_seek>(c, self, b)) return 0;
	const NameNode y = self.at_cursor();
	x.id() ^= y.id();
	y.id() ^= x.id();
	x.id() ^= y.id();
	const uint32_t item = x.item().get();
	x.item().set(y.item().get());
	y.item().set(item);
	return 1;
}

} // namespace

NameList name_list_construct(rc::Cpu& c, NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = globals::name_list_vbtable;
		self.base_vtable() = globals::arena_object_vtable;
		self.base_arena() = rc::rd32(c.mem, globals::object_arena);
		rc::wr32(c.mem, globals::object_arena, 0);
	}
	// Its virtual base, by the vbtable's second entry.
	const uint32_t base = self.addr + 4 + rc::rd32(c.mem, self.vbtable() + 4);
	self.vtable() = globals::name_list_base_vtable;
	rc::wr32(c.mem, base, globals::name_list_base_vbase_vtable);
	self.first() = 0;
	self.cursor() = 0;
	self.count() = 0;
	self.index() = 0;
	self.arena() = 0;
	self.vtable() = globals::name_list_vtable;
	rc::wr32(c.mem, base, globals::name_list_vbase_vtable);
	return self;
}

void name_list_destruct_base(rc::Cpu& c, NameList self) {
	const uint32_t base = self.addr + offsetof(NameListLayout, base_vtable);
	call_method(c, civ3_arena_list_destruct, base);
	self.base_vtable() = globals::arena_object_vtable;
	rc::wr32(c.mem, globals::object_arena, self.base_arena());
}

int32_t name_list_count(rc::Cpu&, NameList self) { return self.count(); }

int32_t name_list_seek(rc::Cpu&, NameList self, int32_t at) {
	const int32_t count = self.count();
	if (at > count - 1) return 0;
	self.cursor() = self.first().get();
	if (at < 0) {
		const int32_t back = magnitude(at);
		if (back > count) return 0;
		for (int32_t k = 0; k < back; ++k) self.cursor() = self.at_cursor().prev().get();
		self.index() = at + count;
	} else {
		for (int32_t k = 0; k < at; ++k) self.cursor() = self.at_cursor().next().get();
		self.index() = at;
	}
	return 1;
}

gaddr<NameItem> name_list_next(rc::Cpu&, NameList self) {
	if (!self.first()) return gaddr<NameItem>(0);
	self.advance();
	return gaddr<NameItem>(self.at_cursor().item().get());
}

int32_t name_list_cursor_id(rc::Cpu&, NameList self) { return self.first() ? self.at_cursor().id().get() : 0; }

gaddr<char> name_list_cursor_name(rc::Cpu&, NameList self) {
	return gaddr<char>(self.first() ? self.current().name().get() : 0);
}

int32_t name_list_add_named(rc::Cpu& c, NameList self, gaddr<const char> name, int32_t id, uint32_t unknown_20,
                            uint32_t tag) {
	self.name().set(name.addr);
	self.unknown_20() = unknown_20;
	self.tag() = tag;
	return static_cast<int32_t>(call_method(c, civ3_name_list_add, self.addr, {u32(id)}));
}

void name_list_sort(rc::Cpu& c, NameList self, int32_t mode) {
	for (int32_t i = 0; i < self.count() - 1; ++i) {
		direct<name_list_seek>(c, self, i);
		uint32_t best = direct<name_list_cursor_name>(c, self).addr;
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self.count(); ++j) {
			const uint32_t name = direct<name_list_next>(c, self).addr ? self.current().name().get() : 0;
			const int order = mode == 1 ? strcasecmp(ptr(c, name), ptr(c, best)) : std::strcmp(ptr(c, name), ptr(c, best));
			if (order < 0) {
				best = direct<name_list_cursor_name>(c, self).addr;
				best_at = self.index();
			}
		}
		if (best_at != i) swap(c, self, best_at, i);
	}
}

int32_t name_list_fill_item(rc::Cpu& c, NameList self, NameItem item) {
	if (self.name()) {
		const uint32_t size = static_cast<uint32_t>(std::strlen(ptr(c, self.name().get()))) + 1;
		const uint32_t copy = self.arena() ? call_method(c, civ3_arena_alloc, self.arena(), {size})
		                                   : direct<crt::malloc>(c, size).addr;
		item.name().set(copy);
		if (!copy) return 4;
		copy_str(c, copy, self.name().get());
	}
	item.unknown_8() = self.unknown_20();
	item.tag() = self.tag();
	return 0;
}

void name_list_free_item(rc::Cpu& c, NameList self, NameItem item) {
	if (item.name() && !self.arena()) {
		direct<crt::free>(c, gaddr<void>(item.name().get()));
		item.name() = nullptr;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(name_list_construct, civ3::ui::name_list_construct);
CIV3_ADAPTER(popup_list_destruct, civ3::ui::name_list_destruct_base);
CIV3_ADAPTER(name_list_count, civ3::ui::name_list_count);
CIV3_ADAPTER(name_list_seek, civ3::ui::name_list_seek);
CIV3_ADAPTER(name_list_next, civ3::ui::name_list_next);
CIV3_ADAPTER(name_list_cursor_id, civ3::ui::name_list_cursor_id);
CIV3_ADAPTER(name_list_cursor_name, civ3::ui::name_list_cursor_name);
CIV3_ADAPTER(name_list_add_named, civ3::ui::name_list_add_named);
CIV3_ADAPTER(name_list_sort, civ3::ui::name_list_sort);
CIV3_ADAPTER(name_list_fill_item, civ3::ui::name_list_fill_item);
CIV3_ADAPTER(name_list_free_item, civ3::ui::name_list_free_item);
