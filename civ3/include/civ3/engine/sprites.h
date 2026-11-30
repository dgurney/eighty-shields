#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/engine/pcx.h"

namespace civ3::engine {

uint32_t engine_check_box_sprite_first_initialize();
Sprite* engine_check_box_sprite_first_construct();
uint32_t engine_check_box_sprite_first_register();
uint32_t engine_check_box_sprite_first_destroy();
uint32_t engine_check_box_sprite_second_initialize();
Sprite* engine_check_box_sprite_second_construct();
uint32_t engine_check_box_sprite_second_register();
uint32_t engine_check_box_sprite_second_destroy();
uint32_t engine_check_box_sprite_third_initialize();
Sprite* engine_check_box_sprite_third_construct();
uint32_t engine_check_box_sprite_third_register();
uint32_t engine_check_box_sprite_third_destroy();

} // namespace civ3::engine

namespace civ3::engine {

void palette_manager_shutdown();
uint32_t palette_manager_init();
uint32_t palette_primary_initialize();
Palette* palette_primary_construct();
uint32_t palette_primary_register();
void palette_primary_destruct();
uint32_t palette_secondary_initialize();
Palette* palette_secondary_construct();
uint32_t palette_secondary_register();
void palette_secondary_destruct();
uint32_t palette_list_global_initialize();
PaletteList* palette_list_global_construct();
uint32_t palette_list_global_register();
void palette_list_global_destruct();
uint32_t sprite_global_initialize();
Sprite* sprite_global_construct();
uint32_t sprite_global_register();
void sprite_global_destruct();
uint32_t palette_list_fill_item(civ3::PaletteList* list, civ3::PaletteListItem* item);
void palette_list_free_item(PaletteList* list, civ3::PaletteListItem* item);

uint32_t palette_list_add(PaletteList* list, uint32_t id);

PaletteList* palette_list_construct(PaletteList* list, uint32_t construct_base);

PaletteListNode* palette_list_node_construct(PaletteListNode* node, uint32_t construct_base);
PaletteListItem* palette_list_item_construct(PaletteListItem* item, uint32_t construct_base);
void palette_list_destruct(ArenaVirtualBase* base);
PaletteList* palette_list_delete(ArenaVirtualBase* base, uint32_t flags);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_radio_sprites_shutdown();

} // namespace civ3::engine

namespace civ3::engine {

void shade_tables_make(gaddr<gaddr<uint8_t>> tables, gaddr<const char> path);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t text_sprite_first_initialize();
Sprite* text_sprite_first_construct();
uint32_t text_sprite_first_register();
void text_sprite_first_destroy();
uint32_t text_sprite_third_initialize();
Sprite* text_sprite_third_construct();
uint32_t text_sprite_third_register();
void text_sprite_third_destroy();
uint32_t text_sprite_second_initialize();
Sprite* text_sprite_second_construct();
uint32_t text_sprite_second_register();
void text_sprite_second_destroy();

} // namespace civ3::engine

namespace civ3::engine {

civ3::Sprite* sprite_construct(civ3::Sprite* s);
void sprite_destruct(civ3::Sprite* s);
void sprite_release(civ3::Sprite* s);
civ3::FlcPlayer* flc_player_construct(civ3::FlcPlayer* p);
void flc_player_release(civ3::FlcPlayer* p);
Sprite* flc_player_sprite(civ3::FlcPlayer* p);
uint32_t flc_player_attach(civ3::FlcPlayer* p, civ3::Flc* flc, uint32_t cache);

void sprite_copy(Sprite* s, Sprite* source);

uint32_t sprite_draw(Sprite* s, Surface* dest, uint32_t x, uint32_t y, Palette* pal);

gaddr<void> sprite_vector_delete(Sprite* s, uint32_t flags);
uint32_t sprite_defer_file(Sprite* s, gaddr<const char> path, uint32_t w, uint32_t h);
uint32_t sprite_from_surface(Sprite* s, Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
uint32_t sprite_from_surface_scaled(Sprite* s, Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
void sprite_copy_surface(Sprite* s, Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
void sprite_copy_surface_scaled(Sprite* s, Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
uint32_t sprite_draw_direct(Sprite* s, Surface* dest, uint32_t x, uint32_t y, Palette* pal);
uint32_t sprite_draw_shaded(Sprite* s, Surface* dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, Palette* pal);
uint32_t sprite_draw_filtered(Sprite* s, Surface* dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, Palette* pal);
uint32_t sprite_draw_keyed(Sprite* s, Surface* dest, uint32_t x, uint32_t y, uint32_t key, Palette* pal);
uint32_t sprite_draw_keyed_scaled(Sprite* s, Surface* dest, uint32_t x, uint32_t y, uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
uint32_t sprite_draw_shaded_scaled(Sprite* s, Surface* dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
uint32_t sprite_draw_filtered_scaled(Sprite* s, Surface* dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
uint32_t sprite_draw_for_hud(Sprite* s, Sprite* alpha, Surface* under, Surface* onto, uint32_t x, uint32_t y, Palette* pal);
uint32_t sprite_draw_masked(Sprite* s, Sprite* mask, Surface* dest, uint32_t x, uint32_t y, Palette* pal);
uint32_t sprite_draw_blended(Sprite* s, Surface* under, Surface* onto, uint32_t x, uint32_t y, gaddr<const uint8_t> mode, Palette* pal);
uint32_t sprite_draw_tinted(Sprite* s, Surface* dest, uint32_t x, uint32_t y, uint32_t amount, Palette* pal, uint32_t tint);
uint32_t sprite_create8(Sprite* s, uint32_t w, uint32_t h);
uint32_t sprite_create_screen(Sprite* s, uint32_t w, uint32_t h);
Sprite* flc_player_decode(FlcPlayer* p, uint32_t direction, uint32_t frame, Sprite* target);
uint32_t sprite_draw_scaled(Sprite* s, Surface* dest, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal);
uint32_t sprite_draw_blended_scaled(Sprite* s, Surface* under, Surface* onto, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, gaddr<const uint8_t> mode, Palette* pal);

uint32_t sprite_capture8(Sprite* sprite, Surface* source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags, uint32_t trim);
uint32_t sprite_capture_scaled8(Sprite* sprite, Surface* source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);

} // namespace civ3::engine
