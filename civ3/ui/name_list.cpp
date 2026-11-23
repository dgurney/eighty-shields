// The name list (civ3/include/civ3/ui/name_list.h): its constructor and its
// base's destructor, its cursor, its staged add and sort, and its vtable's
// fill and free of an item. The sort inlines strcmp and the swap of two
// nodes.

#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/list_template.h"
#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"

#include <cstring>
#include <strings.h>

CIV3_HAND_WRITTEN(name_list_add);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(arena_list_destruct);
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

// An object deleted through its virtual base's slot 0 (its scalar deleting
// destructor, with 1).
void delete_through_base(rc::Cpu& c, uint32_t object) {
	call_virtual(c, object + rc::rd32(c.mem, rc::rd32(c.mem, object) + 4), 0, {1});
}

// The scalar deleting destructor of an arena object (the virtual base of
// the lists, their nodes and their items) at `base` in `object`: its
// vtable, and its arena made the one being deleted (object_arena); then,
// where `flags` asks, the block freed if malloc made it and object_arena
// cleared. A null `object` frees nothing where `may_be_null`. `object`.
uint32_t delete_arena_object(rc::Cpu& c, uint32_t object, uint32_t base, uint32_t flags, bool may_be_null) {
	const uint32_t arena = rc::rd32(c.mem, base + 4);
	rc::wr32(c.mem, base, globals::arena_object_vtable);
	rc::wr32(c.mem, globals::object_arena, arena);
	if ((flags & 1) && (object || !may_be_null)) {
		if (!arena) direct<crt::free>(c, gaddr<void>(object));
		rc::wr32(c.mem, globals::object_arena, 0);
	}
	return object;
}

// The base's vtables (its own and its virtual base's), as its constructor
// and destructor set them: the name list's, or those of the template's other
// instances, whose bases are laid out the same.
void set_base_vtables(rc::Cpu& c, NameList self, uint32_t vtable = globals::name_list_base_vtable,
                      uint32_t vbase_vtable = globals::name_list_base_vbase_vtable) {
	self.vtable() = vtable;
	rc::wr32(c.mem, self.addr + 4 + rc::rd32(c.mem, self.vbtable() + 4), vbase_vtable);
}

} // namespace

void name_list_clear(rc::Cpu& c, NameList self) {
	if (!self.first()) return;
	for (int32_t i = 0; i < self.count(); ++i) {
		const NameNode node(c, self.first().get());
		self.cursor() = node.next().get();
		const uint32_t item = node.item().get();
		call_virtual(c, self.addr, 4, {item});
		if (item) delete_through_base(c, item);
		NameNode(c, self.first().get()).item() = nullptr;
		if (self.first()) delete_through_base(c, self.first().get());
		self.first() = self.cursor().get();
	}
	self.first() = 0;
	self.index() = 0;
	self.count() = 0;
}

// (0x00401540) The node at the cursor taken out of the circle, the first
// moved on where it was the first, the cursor on to its next; its item
// given to slot 4 and deleted, the node deleted; the count one less, the
// list emptied at none, and the index kept below the count.
void name_list_remove_cursor(rc::Cpu& c, NameList self) {
	if (!self.first()) return;
	const NameNode at = self.at_cursor();
	NameNode(c, at.next().get()).prev() = at.prev().get();
	NameNode(c, at.prev().get()).next() = at.next().get();
	const NameNode node = self.at_cursor();
	if (node.addr == self.first()) self.first() = node.next().get();
	self.cursor() = node.next().get();
	const uint32_t item = node.item().get();
	call_virtual(c, self.addr, 4, {item});
	if (item) delete_through_base(c, item);
	node.item() = nullptr;
	delete_through_base(c, node.addr);
	const int32_t count = self.count() - 1;
	self.count() = count;
	if (count == 0) self.first() = 0;
	if (self.index() > count - 1) self.index() = count - 1;
}

NameList name_list_base_construct(rc::Cpu& c, NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = globals::name_list_base_vbtable;
		rc::wr32(c.mem, self.addr + NameList::base_size, globals::arena_object_vtable);
		rc::wr32(c.mem, self.addr + NameList::base_size + 4, rc::rd32(c.mem, globals::object_arena));
		rc::wr32(c.mem, globals::object_arena, 0);
	}
	set_base_vtables(c, self);
	self.first() = 0;
	self.cursor() = 0;
	self.count() = 0;
	self.index() = 0;
	self.arena() = 0;
	return self;
}

void name_list_base_destruct(rc::Cpu& c, NameList self) {
	set_base_vtables(c, self);
	name_list_clear(c, self);
	self.index() = 0;
}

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
                            uint32_t tag, uint32_t depth) {
	self.name().set(name.addr);
	self.unknown_20() = unknown_20;
	self.tag() = tag;
	return static_cast<int32_t>(method_at(c, depth, civ3_name_list_add, self.addr, {u32(id)}));
}

void name_list_sort(rc::Cpu& c, NameList self, int32_t mode) {
	for (int32_t i = 0; i < self.count() - 1; ++i) {
		direct<name_list_seek>(c, self, i);
		uint32_t best = name_list_cursor_name(c, self).addr;
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self.count(); ++j) {
			const uint32_t name = direct<name_list_next>(c, self).addr ? self.current().name().get() : 0;
			const int order = mode == 1 ? strcasecmp(ptr(c, name), ptr(c, best)) : std::strcmp(ptr(c, name), ptr(c, best));
			if (order < 0) {
				best = name_list_cursor_name(c, self).addr;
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

// The template's add for the name lists' items and the choice grid's
// pictures' (civ3/include/civ3/engine/list_template.h).
CIV3_THISCALL(name_list_add, 1) {
	return civ3::list_template::add(c, c.ecx, A(0),
	                                {sizeof(civ3::NameItemLayout), civ3::globals::name_item_vbtable, civ3::globals::name_item_vtable});
}
CIV3_THISCALL(picture_list_add, 1) {
	return civ3::list_template::add(c, c.ecx, A(0), {0x20, civ3::globals::picture_item_vbtable, civ3::globals::picture_item_vtable});
}

// The base's destructor and its scalar deleting destructor, as its virtual
// base's: `this` is the base's at its own virtual base (NameList::base_size
// into it).
CIV3_THISCALL(name_list_base_destruct, 0) {
	civ3::ui::name_list_base_destruct(c, civ3::NameList(c, c.ecx - civ3::NameList::base_size));
	return c.eax;
}
// The deleting destructor calls the clear, which the destructor inlines.
// The palette lists' base (palette_list_base_vtable) and the choice grid's
// pictures' (name_list_base_vtable2) are the template's other instances,
// whose deleting destructors are the same but for their vtables.
namespace {
uint32_t delete_list_base(rc::Cpu& c, uint32_t at_base, uint32_t flags, uint32_t vtable, uint32_t vbase_vtable) {
	const civ3::NameList self(c, at_base - civ3::NameList::base_size);
	civ3::ui::set_base_vtables(c, self, vtable, vbase_vtable);
	civ3::call_method(c, civ3_name_list_clear, self.addr);
	self.index() = 0;
	return civ3::ui::delete_arena_object(c, self.addr, self.addr + civ3::NameList::base_size, flags, true);
}
} // namespace
CIV3_THISCALL(name_list_base_delete, 1) {
	return delete_list_base(c, c.ecx, A(0), civ3::globals::name_list_base_vtable, civ3::globals::name_list_base_vbase_vtable);
}
CIV3_THISCALL(palette_list_base_delete, 1) {
	return delete_list_base(c, c.ecx, A(0), civ3::globals::palette_list_base_vtable,
	                        civ3::globals::palette_list_base_virtual_vtable);
}
CIV3_THISCALL(name_list_base2_delete, 1) {
	return delete_list_base(c, c.ecx, A(0), civ3::globals::name_list_base_vtable2,
	                        civ3::globals::name_list_base_vbase_vtable2);
}

// The arena objects' scalar deleting destructors: of one made alone (slot
// 0 of arena_object_vtable), and of the nodes' and the items' virtual bases
// (their vtables' slot 0), `this` at the base.
CIV3_THISCALL(arena_object_delete, 1) { return civ3::ui::delete_arena_object(c, c.ecx, c.ecx, A(0), false); }
CIV3_THISCALL(name_node_delete, 1) {
	return civ3::ui::delete_arena_object(c, c.ecx - offsetof(civ3::NameNodeLayout, base_vtable), c.ecx, A(0), true);
}
CIV3_THISCALL(name_item_delete, 1) {
	return civ3::ui::delete_arena_object(c, c.ecx - offsetof(civ3::NameItemLayout, base_vtable), c.ecx, A(0), true);
}
// The palette lists' items' and the choice grid's pictures' virtual bases
// (palette_item_virtual_vtable's and picture_item_vtable's slot 0), at 8 and
// 0x18 into their items (PaletteListItemLayout; picture_list_add's items of 0x20).
CIV3_THISCALL(palette_item_delete, 1) {
	return civ3::ui::delete_arena_object(c, c.ecx - offsetof(civ3::PaletteListItemLayout, base), c.ecx, A(0), true);
}
CIV3_THISCALL(picture_item_delete, 1) { return civ3::ui::delete_arena_object(c, c.ecx - 0x18, c.ecx, A(0), true); }

CIV3_ADAPTER(name_list_clear, civ3::ui::name_list_clear);
CIV3_ADAPTER(name_list_remove_cursor, civ3::ui::name_list_remove_cursor);
CIV3_ADAPTER(name_list_base_construct, civ3::ui::name_list_base_construct);

// The destructor of a list's arena part (its virtual base, `this`): the
// list's own destructor and its base's, each its vtables, the clear and the
// index 0, all inlined.
CIV3_THISCALL(arena_list_destruct, 0) {
	const civ3::NameList list(c, c.ecx - offsetof(civ3::NameListLayout, base_vtable));
	list.vtable() = civ3::globals::name_list_vtable;
	rc::wr32(c.mem, list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4), civ3::globals::name_list_vbase_vtable);
	civ3::ui::name_list_clear(c, list);
	list.index() = 0;
	civ3::ui::set_base_vtables(c, list);
	civ3::ui::name_list_clear(c, list);
	list.index() = 0;
	return c.eax;
}

// The list's deleting destructor through its virtual base (that base's
// slot 0): the arena part's destructor, then the arena object's.
CIV3_THISCALL(name_list_vbase_delete, 1) {
	const uint32_t base = c.ecx, list = base - offsetof(civ3::NameListLayout, base_vtable);
	civ3::call_method(c, civ3_arena_list_destruct, base);
	return civ3::ui::delete_arena_object(c, list, base, A(0), true);
}
CIV3_ADAPTER(name_list_construct, civ3::ui::name_list_construct);
CIV3_ADAPTER(popup_list_destruct, civ3::ui::name_list_destruct_base);
CIV3_ADAPTER(name_list_seek, civ3::ui::name_list_seek);
CIV3_ADAPTER(name_list_next, civ3::ui::name_list_next);
CIV3_ADAPTER(name_list_sort, civ3::ui::name_list_sort);
CIV3_ADAPTER(name_list_fill_item, civ3::ui::name_list_fill_item);
CIV3_ADAPTER(name_list_free_item, civ3::ui::name_list_free_item);
