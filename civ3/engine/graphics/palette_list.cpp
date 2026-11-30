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
} // namespace

uint32_t civ3::engine::palette_list_add(PaletteList* list, uint32_t id) { return list_template::add(list, id); }
PaletteList* civ3::engine::palette_list_construct(PaletteList* list) {
	new (list) PaletteList;
	list->base_arena() = object_arena();
	object_arena() = nullptr;
	list->first = 0;
	list->cursor = 0;
	list->count = 0;
	list->index = 0;
	list->arena = 0;
	return list;
}
void civ3::engine::palette_list_destruct(PaletteList* list) {
	list->clear();
	list->index = 0;
}
PaletteList* civ3::engine::palette_list_delete(PaletteList* list, uint32_t flags) {
	palette_list_destruct(list);
	civ3::Arena* arena = list->base_arena();
	object_arena() = arena;
	if (flags & 1) {
		if (!arena) civ3::crt::free(list);
		object_arena() = nullptr;
	}
	return list;
}
void civ3::engine::palette_manager_shutdown() {
	the_palette_list().clear();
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
	return palette_list_construct(&the_palette_list());
}
uint32_t civ3::engine::palette_list_global_register() {
	return platform::lifetime::on_exit(&palette_list_global_destruct);
}
void civ3::engine::palette_list_global_destruct() {
	if (!(palette_list_destroyed() & 1)) {
		palette_list_destroyed() |= 1;
		PaletteList* list = &the_palette_list();
		palette_list_destruct(list);
		object_arena() = list->base_arena();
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
		sprite_release(sprite);
	}
}
uint32_t civ3::engine::palette_list_fill_item(civ3::PaletteList* list, civ3::PaletteListItem* item) {
	void* const block = civ3::crt::operator_new(Palette::size);
	Palette* storage = static_cast<Palette*>(block);
	Palette* palette = storage ? palette_construct(storage) : storage;
	item->palette = palette;
	if (!palette) return 4;
	list->made = palette;
	return 0;
}
void civ3::engine::palette_list_free_item(PaletteList*, civ3::PaletteListItem* item) {
	if (Palette* palette = item->palette; palette) {
		palette_destruct(palette);
		civ3::crt::operator_delete(palette);
		item->palette = nullptr;
	}
}
