// The palette list's template instance and static drawing resources.
#include "civ3/engine/arena.h"
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/sprites.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/list_template.h"
#include "civ3/guest/override.h"

namespace {
using civ3::ArenaVirtualBase;
using civ3::Palette;
using civ3::PaletteList;
using civ3::PaletteListItem;
using civ3::PaletteListNode;
using civ3::Sprite;

CIV3_GLOBAL(secondary_palette, palette_secondary, Palette);

CIV3_GLOBAL(palette_list_destroyed, palette_list_destroyed, uint8_t);
CIV3_GLOBAL(global_sprite, sprite_global, civ3::Sprite);
CIV3_GLOBAL(sprite_global_destroyed, sprite_global_destroyed, uint8_t);
// A node's or an item's virtual base, by its vbptr (at 0 in both).
ArenaVirtualBase* base_of(const civ3::Vtable& vbptr) {
	return civ3::virtual_base<ArenaVirtualBase*>(&vbptr, 1);
}

void clear(PaletteList* list) {
	if (!list->head) return;
	for (int32_t i = 0; i < list->count; ++i) {
		PaletteListNode* node = &*list->head;
		list->current = node->next;
		PaletteListItem* item = &*node->item;
		list->free_item(item);
		if (item) base_of(item->vbtable)->destroy(1);
		node->item = nullptr;
		if (list->head) base_of(list->head->vbtable)->destroy(1);
		list->head = list->current;
	}
	list->head = nullptr;
	list->last = 0;
	list->count = 0;
}
} // namespace

uint32_t civ3::engine::palette_list_add(PaletteList* list, uint32_t id) {
	return list_template::add(reinterpret_cast<list_template::Links*>(list), id, sizeof(PaletteListItem),
	                          CIV3_VTABLE(palette_item_vbtable), CIV3_VTABLE(palette_item_virtual_vtable));
}
PaletteList* civ3::engine::palette_list_construct(PaletteList* list, uint32_t construct_base) {
	if (construct_base) {
		list->vbtable = CIV3_VTABLE(palette_list_vbtable);
		ArenaVirtualBase* base = list->complete_base();
		base->vtable = CIV3_VTABLE(arena_object_vtable);
		base->arena = object_arena();
		object_arena() = nullptr;
	}
	list->vtable = CIV3_VTABLE(palette_list_base_vtable);
	list->base()->vtable = CIV3_VTABLE(palette_list_base_virtual_vtable);
	list->head = 0;
	list->current = 0;
	list->count = 0;
	list->last = 0;
	list->arena = 0;
	list->vtable = CIV3_VTABLE(palette_list_vtable);
	list->base()->vtable = CIV3_VTABLE(palette_list_virtual_vtable);
	return list;
}
PaletteListNode* civ3::engine::palette_list_node_construct(PaletteListNode* node, uint32_t construct_base) {
	if (construct_base) {
		node->vbtable = CIV3_VTABLE(palette_node_vbtable);
		node->base_vtable = CIV3_VTABLE(arena_object_vtable);
		node->base_arena = object_arena();
		object_arena() = nullptr;
	}
	base_of(node->vbtable)->vtable = CIV3_VTABLE(palette_node_virtual_vtable);
	return node;
}
PaletteListItem* civ3::engine::palette_list_item_construct(PaletteListItem* item, uint32_t construct_base) {
	if (construct_base) {
		item->vbtable = CIV3_VTABLE(palette_item_vbtable);
		item->base.vtable = CIV3_VTABLE(arena_object_vtable);
		item->base.arena = object_arena();
		object_arena() = nullptr;
	}
	base_of(item->vbtable)->vtable = CIV3_VTABLE(palette_item_virtual_vtable);
	return item;
}
void civ3::engine::palette_list_destruct(ArenaVirtualBase* base) {
	PaletteList* list = PaletteList::from_base(base);
	list->vtable = CIV3_VTABLE(palette_list_vtable);
	list->base()->vtable = CIV3_VTABLE(palette_list_virtual_vtable);
	clear(list);
	list->last = 0;
	list->vtable = CIV3_VTABLE(palette_list_base_vtable);
	list->base()->vtable = CIV3_VTABLE(palette_list_base_virtual_vtable);
}
PaletteList* civ3::engine::palette_list_delete(ArenaVirtualBase* base, uint32_t flags) {
	PaletteList* list = PaletteList::from_base(base);
	palette_list_destruct(base);
	base->vtable = CIV3_VTABLE(arena_object_vtable);
	civ3::Arena* arena = &*base->arena;
	object_arena() = arena;
	if ((flags & 1) && list) {
		if (!arena) civ3::crt::free(list);
		object_arena() = nullptr;
	}
	return list;
}
void civ3::engine::palette_manager_shutdown() {
	clear(&the_palette_list());
	if (the_jgl()) the_jgl()->release_global_palette();
}
uint32_t civ3::engine::palette_manager_init() {
	palette_manager_shutdown();
	return the_jgl()->init_global_palette(&primary_palette(), &secondary_palette());
}
uint32_t civ3::engine::palette_primary_initialize() {
	palette_primary_construct();
	return palette_primary_register();
}
civ3::Palette* civ3::engine::palette_primary_construct() {
	return palette_construct(&primary_palette());
}
uint32_t civ3::engine::palette_primary_register() {
	return platform::lifetime::on_exit(&palette_primary_destruct);
}
void civ3::engine::palette_primary_destruct() {
	palette_destruct(&primary_palette());
}
uint32_t civ3::engine::palette_secondary_initialize() {
	palette_secondary_construct();
	return palette_secondary_register();
}
civ3::Palette* civ3::engine::palette_secondary_construct() {
	return palette_construct(&secondary_palette());
}
uint32_t civ3::engine::palette_secondary_register() {
	return platform::lifetime::on_exit(&palette_secondary_destruct);
}
void civ3::engine::palette_secondary_destruct() {
	palette_destruct(&secondary_palette());
}
uint32_t civ3::engine::palette_list_global_initialize() {
	palette_list_global_construct();
	return palette_list_global_register();
}
civ3::PaletteList* civ3::engine::palette_list_global_construct() {
	return palette_list_construct(&the_palette_list(), 1);
}
uint32_t civ3::engine::palette_list_global_register() {
	return platform::lifetime::on_exit(&palette_list_global_destruct);
}
void civ3::engine::palette_list_global_destruct() {
	if (!(palette_list_destroyed() & 1)) {
		palette_list_destroyed() |= 1;
		ArenaVirtualBase* base = the_palette_list().complete_base();
		palette_list_destruct(base);
		base->vtable = CIV3_VTABLE(arena_object_vtable);
		object_arena() = base->arena;
	}
}
uint32_t civ3::engine::sprite_global_initialize() {
	sprite_global_construct();
	return sprite_global_register();
}
civ3::Sprite* civ3::engine::sprite_global_construct() {
	return sprite_construct(&global_sprite());
}
uint32_t civ3::engine::sprite_global_register() {
	return platform::lifetime::on_exit(&sprite_global_destruct);
}
void civ3::engine::sprite_global_destruct() {
	if (!(sprite_global_destroyed() & 1)) {
		sprite_global_destroyed() |= 1;
		Sprite* sprite = &global_sprite();
		sprite->vtable = CIV3_VTABLE(sprite_vtable);
		sprite_release(sprite);
	}
}
uint32_t civ3::engine::palette_list_fill_item(civ3::PaletteList* list, civ3::PaletteListItem* item) {
	const gaddr<void> block = civ3::crt::operator_new(Palette::size);
	Palette* storage = civ3::cast<Palette*>(block);
	Palette* palette = storage ? palette_construct(storage) : storage;
	item->palette = palette;
	if (!palette) return 4;
	list->made = palette;
	return 0;
}
void civ3::engine::palette_list_free_item(PaletteList*, civ3::PaletteListItem* item) {
	if (Palette* palette = &*item->palette; palette) {
		palette_destruct(palette);
		civ3::crt::operator_delete(palette);
		item->palette = nullptr;
	}
}
