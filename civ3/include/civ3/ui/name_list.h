// The name list: the list template's instance that the interface's controls
// keep their rows and lines in, 0x30 bytes with a cursor, its nodes and its
// items, and its methods. The compiler inlines some of them (the count, the
// staged add, the cursor's id and name), whose callers here call them as
// functions.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

namespace civ3 {

// An MSVC vbtable, which an object with a virtual base points to (its
// vbptr): the vbptr's offset back to the object's start and the virtual
// base's offset from the vbptr.
struct VbtableLayout {
	int32_t own;                       // 0x0, 0 for the lists, their nodes and items, whose vbptr is their first dword
	int32_t base;                      // 0x4
};
static_assert(offsetof(VbtableLayout, base) == 0x4);
static_assert(sizeof(VbtableLayout) == 0x8);

struct Vbtable : View<Vbtable, VbtableLayout> {
	using View::View;
	CIV3_FIELDS(own, base)
};

// A name list's item, 0x18 bytes: its virtual base at +0x10, whose slot 0
// deletes the item.
struct NameItemLayout {
	vptr vbtable;                      // 0x00, globals::name_item_vbtable: [1] is the base's offset, 0x10
	gaddr<int8_t> name;                // 0x04, a copy of the list's `name`
	uint32_t unknown_8;                // 0x08, the list's unknown_20
	uint32_t tag;                      // 0x0c, the list's tag
	vptr base_vtable;                  // 0x10, globals::name_item_vtable
	gaddr<Arena> base_arena;           // 0x14
};
// Original NameItemLayout.name = 0x04.
// Original NameItemLayout.unknown_8 = 0x08.
// Original NameItemLayout.tag = 0x0c.
// Original NameItemLayout.base_vtable = 0x10.
// Original NameItemLayout.base_arena = 0x14.
// Original NameItemLayout size = 0x18.
struct NameItem : View<NameItem, NameItemLayout> {
	using View::View;
	static NameItem from_arena_base(ArenaVirtualBase base) {
		return civ3::containing<NameItem>(base, static_cast<uint32_t>(offsetof(NameItemLayout, base_vtable)));
	}
	CIV3_FIELDS(vbtable, name, unknown_8, tag, base_vtable, base_arena)
};

// The choice grid reads its picture through NameItem::name. The list's
// deleting destructor (0x00402230) receives the virtual base at original +0x18.
struct PictureItemLayout {
	vptr vbtable;
	gaddr<struct Sprite> picture;
	gaddr<void> text;
	uint32_t kind;
	uint32_t values[2];
	embed<ArenaVirtualBase> base;
};

struct PictureItem : View<PictureItem, PictureItemLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, picture, text, kind, values, base)
};

// A node, 0x1c bytes, in a circle through `next` and `prev`; its virtual
// base at +0x14, whose slot 0 deletes the node.
struct NameNodeLayout {
	vptr vbtable;                      // 0x00, globals::name_node_vbtable: [1] is the base's offset, 0x14
	int32_t id;                        // 0x04, add's argument
	gaddr<NameItem> item;              // 0x08
	gaddr<struct NameNode> next;       // 0x0c
	gaddr<struct NameNode> prev;       // 0x10
	vptr base_vtable;                  // 0x14, globals::name_node_vtable
	gaddr<Arena> base_arena;           // 0x18
};
// Original NameNodeLayout.id = 0x04.
// Original NameNodeLayout.item = 0x08.
// Original NameNodeLayout.next = 0x0c.
// Original NameNodeLayout.prev = 0x10.
// Original NameNodeLayout.base_vtable = 0x14.
// Original NameNodeLayout.base_arena = 0x18.
// Original NameNodeLayout size = 0x1c.
struct NameNode : View<NameNode, NameNodeLayout> {
	using View::View;
	static NameNode from_arena_base(ArenaVirtualBase base) {
		return civ3::containing<NameNode>(base, static_cast<uint32_t>(offsetof(NameNodeLayout, base_vtable)));
	}
	CIV3_FIELDS(vbtable, id, item, next, prev, base_vtable, base_arena)
};

// The list, 0x30 bytes, with a cursor. Its add (name_list_add) makes a node
// with the id it is given and an item, which the list's slot 0 fills with
// `name` (copied), unknown_20 and `tag`, and appends it; slot 4 frees an
// item's name. Its virtual base at +0x28.
struct NameListLayout {
	vptr vtable;                       // 0x00, globals::name_list_vtable
	vptr vbtable;                      // 0x04
	gaddr<NameNode> first;             // 0x08, a NameNode, or 0
	gaddr<NameNode> cursor;            // 0x0c
	int32_t count;                     // 0x10
	int32_t index;                     // 0x14, the cursor's
	gaddr<Arena> arena;                // 0x18, that the nodes and items are made in, or 0
	gaddr<int8_t> name;                // 0x1c, what add's item takes
	Word unknown_20;                   // 0x20
	uint32_t tag;                      // 0x24
	vptr base_vtable;                  // 0x28
	gaddr<Arena> base_arena;           // 0x2c
};
// Original NameListLayout.first = 0x08.
// Original NameListLayout.cursor = 0x0c.
// Original NameListLayout.count = 0x10.
// Original NameListLayout.index = 0x14.
// Original NameListLayout.arena = 0x18.
// Original NameListLayout.name = 0x1c.
// Original NameListLayout.unknown_20 = 0x20.
// Original NameListLayout.tag = 0x24.
// Original NameListLayout.base_vtable = 0x28.
// Original NameListLayout.base_arena = 0x2c.
// Original NameListLayout size = 0x30.
struct NameList : View<NameList, NameListLayout> {
	using View::View;
	static NameList from_arena_base(ArenaVirtualBase base) {
		return civ3::containing<NameList>(base, static_cast<uint32_t>(offsetof(NameListLayout, base_vtable)));
	}
	CIV3_FIELDS(vtable, vbtable, first, cursor, count, index, arena, name, unknown_20, tag, base_vtable, base_arena)
	CIV3_VIRTUAL(free_item, 4, void(NameItem))

	// The base class (name_list_base_construct) ends here: a complete one
	// has its virtual base, an arena object, at this offset, where the list
	// has its staged fields.
	static constexpr uint32_t base_size = offsetof(Layout, name);
	gaddr<void> base_entry() const { return name().ptr(); }

	NameNode at_cursor() const { return at_address<NameNode>(cursor().get()); }
	// The cursor's item (name_list_current), which a list with nodes has.
	NameItem current() const { return *at_cursor().item(); }
	// The cursor at the first node, where the list has one.
	void rewind() const {
		if (count() - 1 >= 0) {
			index() = 0;
			cursor() = first().get();
		}
	}
	// The cursor at the next node, its index back to 0 past the last
	// (name_list_next).
	void advance() const {
		if (!first()) return;
		cursor() = at_cursor().next().get();
		index() += 1;
		if (index() == count()) index() = 0;
	}
};

namespace ui {

// The constructor, with `complete` set for a complete object: then also its
// vbtable and the arena object of its virtual base, which takes the arena
// of the object being made (object_arena, then cleared). Its `this`.
NameList name_list_construct(rc::Cpu& c, NameList self, int32_t complete);

// The clear: each node's item given to the list's slot 4 (its free), then
// each item and node deleted through its virtual base; the list then
// empty. A list with no first node is left as it is.
void name_list_clear(rc::Cpu& c, NameList self);

// The cursor's node taken out: its item given to the list's slot 4 and
// deleted, the node deleted, the cursor on to the next node.
void name_list_remove_cursor(rc::Cpu& c, NameList self);

// The base class's constructor (the list's fields but the staged ones,
// and the base's vtables), with `complete` set for a complete object: then
// also its vbtable and the arena object of its virtual base (at base_size),
// which takes object_arena, then cleared. Its `this`.
NameList name_list_base_construct(rc::Cpu& c, NameList self, int32_t complete);

// The base's destructor: the base's vtables, the clear, and the index 0.
void name_list_base_destruct(rc::Cpu& c, NameList self);

// The destructor of its virtual base's arena object (popup_list_destruct):
// the arena list's, then the object's vtable, and the arena it held made
// the one being deleted (object_arena).
void name_list_destruct_base(rc::Cpu& c, NameList self);

// The count.
int32_t name_list_count(rc::Cpu& c, NameList self);

// The cursor at index `at` (from the end for a negative one), with the
// index of its node: 1, or 0 where the list is too short.
int32_t name_list_seek(rc::Cpu& c, NameList self, int32_t at);

// The cursor on to the next node (back to index 0 past the last), and that
// node's item; none for an empty list.
gaddr<NameItem> name_list_next(rc::Cpu& c, NameList self);

// The cursor's id, or 0 for an empty list.
int32_t name_list_cursor_id(rc::Cpu& c, NameList self);

// The cursor's name, or none for an empty list.
gaddr<char> name_list_cursor_name(rc::Cpu& c, NameList self);

// An item of `name`, `value`'s id, `unknown_20` and `tag` added, as the
// staged fields take it: add's result. Inlined in the original: add is
// called from `depth` bytes below c.esp, below the caller's frame
// (civ3::call_at).
int32_t name_list_add_named(rc::Cpu& c, NameList self, gaddr<const char> name, int32_t id, uint32_t unknown_20,
                            uint32_t tag, uint32_t depth = 0);

// The list sorted by name, a selection sort that swaps nodes' places
// (name_list_swap): without case for `mode` 1, else by strcmp.
void name_list_sort(rc::Cpu& c, NameList self, int32_t mode);

// The vtable's slots: the item's fill from the staged fields (its name a
// copy, in the list's arena if it has one; 4 if none is made), and the free
// of an item's name where the list has no arena.
int32_t name_list_fill_item(rc::Cpu& c, NameList self, NameItem item);
void name_list_free_item(rc::Cpu& c, NameList self, NameItem item);

uint32_t name_list_add(rc::Cpu& c, NameList self, int32_t id);

uint32_t name_list_add_first(rc::Cpu& c, NameList list, gaddr<const char> text, int32_t id, uint32_t metadata, uint32_t tag);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::name_list_clear, name_list_clear);
CIV3_NATIVE(thiscall, civ3::ui::name_list_remove_cursor, name_list_remove_cursor);
CIV3_NATIVE(thiscall, civ3::ui::name_list_base_construct, name_list_base_construct);
CIV3_NATIVE(thiscall, civ3::ui::name_list_construct, name_list_construct);
CIV3_NATIVE(thiscall, civ3::ui::name_list_destruct_base, popup_list_destruct);
CIV3_NATIVE(thiscall, civ3::ui::name_list_seek, name_list_seek);
CIV3_NATIVE(thiscall, civ3::ui::name_list_next, name_list_next);
CIV3_NATIVE(thiscall, civ3::ui::name_list_sort, name_list_sort);
CIV3_NATIVE(thiscall, civ3::ui::name_list_fill_item, name_list_fill_item);
CIV3_NATIVE(thiscall, civ3::ui::name_list_free_item, name_list_free_item);

CIV3_NATIVE(thiscall, civ3::ui::name_list_add, name_list_add);
namespace civ3::ui {
void arena_list_destruct(rc::Cpu& c, gaddr<void> arena_base);
} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::arena_list_destruct, arena_list_destruct);

namespace civ3::ui {
void name_list_virtual_base_destruct(rc::Cpu& c, gaddr<void> base);
} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::name_list_virtual_base_destruct, name_list_base_destruct);

CIV3_NATIVE(thiscall, civ3::ui::name_list_add_first, name_list_add_first);
