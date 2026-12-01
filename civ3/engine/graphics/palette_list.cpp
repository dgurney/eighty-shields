// The palette list's template instance and static drawing resources.
#include "civ3/engine/arena.h"
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/sprites.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/list_template.h"
#include "civ3/exe_names.h"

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

uint32_t civ3::PaletteList::add(uint32_t id) {
	PaletteList* list = this;
	return list_template::add(list, id);
}
civ3::PaletteList::~PaletteList() {
	clear();
	index = 0;
}
PaletteList* civ3::PaletteList::scalar_deleting_destructor(uint32_t flags) {
	PaletteList* list = this;
	list->~PaletteList();
	delete_arena_object(list, flags, false);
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
civ3::Palette* civ3::engine::palette_primary_construct() { return new (&primary_palette()) Palette; }
uint32_t civ3::engine::palette_primary_register() {
	return platform::lifetime::on_exit(&palette_primary_destruct);
}
void civ3::engine::palette_primary_destruct() { std::destroy_at(&primary_palette()); }
uint32_t civ3::engine::palette_secondary_initialize() {
	palette_secondary_construct();
	return palette_secondary_register();
}
civ3::Palette* civ3::engine::palette_secondary_construct() { return new (&secondary_palette()) Palette; }
uint32_t civ3::engine::palette_secondary_register() {
	return platform::lifetime::on_exit(&palette_secondary_destruct);
}
void civ3::engine::palette_secondary_destruct() { std::destroy_at(&secondary_palette()); }
uint32_t civ3::engine::palette_list_global_initialize() {
	palette_list_global_construct();
	return palette_list_global_register();
}
civ3::PaletteList* civ3::engine::palette_list_global_construct() { return new (&the_palette_list()) PaletteList; }
uint32_t civ3::engine::palette_list_global_register() {
	return platform::lifetime::on_exit(&palette_list_global_destruct);
}
void civ3::engine::palette_list_global_destruct() {
	if (!(palette_list_destroyed() & 1)) {
		palette_list_destroyed() |= 1;
		std::destroy_at(&the_palette_list());
	}
}
uint32_t civ3::engine::sprite_global_initialize() {
	sprite_global_construct();
	return sprite_global_register();
}
civ3::Sprite* civ3::engine::sprite_global_construct() { return new (&global_sprite()) Sprite; }
uint32_t civ3::engine::sprite_global_register() {
	return platform::lifetime::on_exit(&sprite_global_destruct);
}
void civ3::engine::sprite_global_destruct() {
	if (!(sprite_global_destroyed() & 1)) {
		sprite_global_destroyed() |= 1;
		std::destroy_at(&global_sprite());
	}
}
uint32_t civ3::PaletteList::fill_item(civ3::PaletteListItem* item) {
	PaletteList* list = this;
	void* const block = civ3::crt::operator_new(Palette::size);
	Palette* palette = block ? new (block) Palette : nullptr;
	item->palette = palette;
	if (!palette) return 4;
	list->made = palette;
	return 0;
}
void civ3::PaletteList::free_item(civ3::PaletteListItem* item) {
	if (Palette* palette = item->palette; palette) {
		std::destroy_at(palette);
		civ3::crt::operator_delete(palette);
		item->palette = nullptr;
	}
}
