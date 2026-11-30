#pragma once

#include "civ3/engine/arena_list.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

// The name list: the list template's instance that the interface's controls
// keep their rows and lines in, 0x30 bytes with a cursor, its nodes and its
// items, and its methods. The compiler inlines some of them (the count, the
// staged add, the cursor's id and name), whose callers here call them as
// functions.
namespace civ3 {

// A name list's item: its text, and what the list's other staged fields
// gave it.
struct NameItem : virtual ArenaVirtualBase {
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	int8_t* name;                // a copy of the list's `name`
	uint32_t unknown_8;          // the list's unknown_20
	uint32_t tag;                // the list's tag
	CIV3_FIELDS(vtable, name, unknown_8, tag)
};

// A picture list's item: the choice grid's picture and its caption.
struct PictureItem : virtual ArenaVirtualBase {
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	struct Sprite* picture;
	char* text;
	uint32_t kind;
	uint32_t values[2];
	CIV3_FIELDS(vtable, picture, text, kind, values)
};

using NameNode = ArenaListNode<NameItem>;

// The name list, whose add's item takes `name` (copied), unknown_20 and
// `tag`; slot 4 frees an item's name.
struct NameList : ArenaList<NameItem> {
	Vtable list_class() const override;
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	uint32_t fill_item(NameItem* item) override;
	void free_item(NameItem* item) override;
	int8_t* name;                // what add's item takes
	Word unknown_20;
	uint32_t tag;
	CIV3_FIELDS(vtable, first, cursor, count, index, arena, name, unknown_20, tag)
};

// The choice grid's list of pictures, whose add's item takes the picture,
// a copy of its caption, and its kind.
struct PictureList : ArenaList<PictureItem> {
	Vtable list_class() const override;
	Vtable class_vtable() const override;
	void destroy(uint32_t flags) override;
	uint32_t fill_item(PictureItem* item) override;
	void free_item(PictureItem* item) override;
	struct Sprite* picture;
	const char* text;
	uint32_t kind;
	CIV3_FIELDS(vtable, first, cursor, count, index, arena, picture, text, kind)
};

template <> Vtable ArenaList<NameItem>::list_class() const;
template <> Vtable ArenaList<NameItem>::class_vtable() const;
template <> Vtable ArenaList<PictureItem>::list_class() const;
template <> Vtable ArenaList<PictureItem>::class_vtable() const;
extern template struct ArenaListNode<NameItem>;
extern template struct ArenaListNode<PictureItem>;
extern template struct ArenaList<NameItem>;
extern template struct ArenaList<PictureItem>;

namespace ui {

// The constructor of a complete list, whose virtual base takes the arena
// of the object being made (object_arena, then cleared). Its `this`.
NameList* name_list_construct(NameList* self);

// The clear: each node's item given to the list's slot 4 (its free), then
// each item and node deleted through its virtual base; the list then
// empty. A list with no first node is left as it is.
void name_list_clear(NameList* self);

// The cursor's node taken out: its item given to the list's slot 4 and
// deleted, the node deleted, the cursor on to the next node.
void name_list_remove_cursor(NameList* self);

// The destructor, but its virtual base's: the list's clear, then its
// template's, which frees no item.
void name_list_destruct(NameList* self);

// The destructor of a complete list: the list's, then its virtual base's,
// which makes the arena it held the one being deleted (object_arena).
void name_list_destruct_base(NameList* self);

// The count.
int32_t name_list_count(NameList* self);

// The cursor at index `at` (from the end for a negative one), with the
// index of its node: 1, or 0 where the list is too short.
int32_t name_list_seek(NameList* self, int32_t at);

// The cursor on to the next node (back to index 0 past the last), and that
// node's item; none for an empty list.
NameItem* name_list_next(NameList* self);

// The cursor's id, or 0 for an empty list.
int32_t name_list_cursor_id(NameList* self);

// The cursor's name, or none for an empty list.
char* name_list_cursor_name(NameList* self);

// An item of `name`, `value`'s id, `unknown_20` and `tag` added, as the
// staged fields take it: add's result. Inlined in the original: add is
// called from `depth` bytes below c.esp, below the caller's frame
// (civ3::call_at).
int32_t name_list_add_named(NameList* self, const char* name, int32_t id, uint32_t unknown_20, uint32_t tag);

// The list sorted by name, a selection sort that swaps nodes' places
// (name_list_swap): without case for `mode` 1, else by strcmp.
void name_list_sort(NameList* self, int32_t mode);

// The vtable's slots: the item's fill from the staged fields (its name a
// copy, in the list's arena if it has one; 4 if none is made), and the free
// of an item's name where the list has no arena.
uint32_t name_list_fill_item(NameList* self, NameItem* item);
void name_list_free_item(NameList* self, NameItem* item);

uint32_t name_list_add(NameList* self, int32_t id);

uint32_t name_list_add_first(NameList* list, const char* text, int32_t id, uint32_t metadata, uint32_t tag);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

// The deleting destructors' last part, the arena object's (`object` the
// block it is in): the arena it was made in made the one being deleted
// (object_arena), and the block freed for bit 0 of `flags` where it is the
// heap's.
void* delete_arena_object(void* object, ArenaVirtualBase* base, uint32_t flags, bool may_be_null);

uint32_t picture_list_add(PictureList* self, uint32_t id);
void* arena_object_delete(ArenaVirtualBase* self, uint32_t flags);
void* name_item_delete(NameItem* self, uint32_t flags);
void* palette_item_delete(PaletteListItem* self, uint32_t flags);
void* picture_item_delete(PictureItem* self, uint32_t flags);
void* name_list_vbase_delete(NameList* self, uint32_t flags);

} // namespace civ3::ui
