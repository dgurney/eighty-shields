// The arena's objects' and the list template's classes: each class's
// identity, its original vtable, and the methods called through it, each the
// function its vtable's slot holds.
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/name_list.h"

// arena_object_vtable, 0x006653c8
civ3::Vtable civ3::ArenaVirtualBase::class_vtable() const { return CIV3_VTABLE(arena_object_vtable); }
void civ3::ArenaVirtualBase::destroy(uint32_t flags) { civ3::ui::arena_object_delete(this, flags); }

// name_node_vtable, 0x006653e0, which every list's nodes share
template <class Item> civ3::Vtable civ3::ArenaListNode<Item>::class_vtable() const { return CIV3_VTABLE(name_node_vtable); }
template <class Item> void civ3::ArenaListNode<Item>::destroy(uint32_t flags) {
	civ3::ui::delete_arena_object(this, this, flags, true);
}

// The template's own slots, which every list's base vtable holds (its
// vtable, and its virtual base's below): its fill makes nothing of an item,
// and its free frees nothing. Its virtual base's slot 0 deletes the list
// with its clear, which frees no item.
template <class Item> uint32_t civ3::ArenaList<Item>::fill_item(Item* a0) {
	return civ3::detail::call_slot_no_this<&civ3::game::method_zero_1, uint32_t>(a0);
}
template <class Item> void civ3::ArenaList<Item>::free_item(Item* a0) {
	civ3::detail::call_slot_no_this<&civ3::game::method_noop_1, void>(a0);
}
template <class Item> void civ3::ArenaList<Item>::destroy(uint32_t flags) {
	clear(true);
	index = 0;
	civ3::ui::delete_arena_object(this, this, flags, true);
}

// name_list_base_vtable, 0x006653c0, and name_list_base_vbase_vtable,
// 0x006653bc
template <> civ3::Vtable civ3::ArenaList<civ3::NameItem>::list_class() const { return CIV3_VTABLE(name_list_base_vtable); }
template <> civ3::Vtable civ3::ArenaList<civ3::NameItem>::class_vtable() const { return CIV3_VTABLE(name_list_base_vbase_vtable); }

// name_list_base_vtable2, 0x00665424, and name_list_base_vbase_vtable2,
// 0x00665420
template <> civ3::Vtable civ3::ArenaList<civ3::PictureItem>::list_class() const { return CIV3_VTABLE(name_list_base_vtable2); }
template <> civ3::Vtable civ3::ArenaList<civ3::PictureItem>::class_vtable() const { return CIV3_VTABLE(name_list_base_vbase_vtable2); }

// palette_list_base_vtable, 0x0066540c, and
// palette_list_base_virtual_vtable, 0x00665408
template <> civ3::Vtable civ3::ArenaList<civ3::PaletteListItem>::list_class() const { return CIV3_VTABLE(palette_list_base_vtable); }
template <> civ3::Vtable civ3::ArenaList<civ3::PaletteListItem>::class_vtable() const { return CIV3_VTABLE(palette_list_base_virtual_vtable); }

template struct civ3::ArenaListNode<civ3::NameItem>;
template struct civ3::ArenaListNode<civ3::PictureItem>;
template struct civ3::ArenaListNode<civ3::PaletteListItem>;
template struct civ3::ArenaList<civ3::NameItem>;
template struct civ3::ArenaList<civ3::PictureItem>;
template struct civ3::ArenaList<civ3::PaletteListItem>;

// name_item_vtable, 0x006653d4
civ3::Vtable civ3::NameItem::class_vtable() const { return CIV3_VTABLE(name_item_vtable); }
void civ3::NameItem::destroy(uint32_t flags) { civ3::ui::name_item_delete(this, flags); }

// picture_item_vtable, 0x0066542c
civ3::Vtable civ3::PictureItem::class_vtable() const { return CIV3_VTABLE(picture_item_vtable); }
void civ3::PictureItem::destroy(uint32_t flags) { civ3::ui::picture_item_delete(this, flags); }

// palette_item_virtual_vtable, 0x00665414
civ3::Vtable civ3::PaletteListItem::class_vtable() const { return CIV3_VTABLE(palette_item_virtual_vtable); }
void civ3::PaletteListItem::destroy(uint32_t flags) { civ3::ui::palette_item_delete(this, flags); }

// name_list_vtable, 0x00666224, and name_list_vbase_vtable, 0x00666220
civ3::Vtable civ3::NameList::list_class() const { return CIV3_VTABLE(name_list_vtable); }
civ3::Vtable civ3::NameList::class_vtable() const { return CIV3_VTABLE(name_list_vbase_vtable); }
void civ3::NameList::destroy(uint32_t flags) { civ3::ui::name_list_vbase_delete(this, flags); }
uint32_t civ3::NameList::fill_item(NameItem* item) { return civ3::ui::name_list_fill_item(this, item); }
void civ3::NameList::free_item(NameItem* item) { civ3::ui::name_list_free_item(this, item); }

// choice_grid_names_vtable, 0x006718a4, and choice_grid_names_vbase_vtable,
// 0x006718a0
civ3::Vtable civ3::PictureList::list_class() const { return CIV3_VTABLE(choice_grid_names_vtable); }
civ3::Vtable civ3::PictureList::class_vtable() const { return CIV3_VTABLE(choice_grid_names_vbase_vtable); }
void civ3::PictureList::destroy(uint32_t flags) { civ3::ui::choice_grid_names_delete(this, flags); }
uint32_t civ3::PictureList::fill_item(PictureItem* item) { return civ3::engine::text_list_fill_item(this, item); }
void civ3::PictureList::free_item(PictureItem* item) { civ3::engine::text_list_free_item(this, item); }

// palette_list_vtable, 0x006711b8, and palette_list_virtual_vtable,
// 0x006711b4
civ3::Vtable civ3::PaletteList::list_class() const { return CIV3_VTABLE(palette_list_vtable); }
civ3::Vtable civ3::PaletteList::class_vtable() const { return CIV3_VTABLE(palette_list_virtual_vtable); }
void civ3::PaletteList::destroy(uint32_t flags) { civ3::engine::palette_list_delete(this, flags); }
uint32_t civ3::PaletteList::fill_item(PaletteListItem* item) { return civ3::engine::palette_list_fill_item(this, item); }
void civ3::PaletteList::free_item(PaletteListItem* item) { civ3::engine::palette_list_free_item(this, item); }
