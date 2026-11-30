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

PaletteList* palette_list_construct(PaletteList* list);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_radio_sprites_shutdown();

} // namespace civ3::engine

namespace civ3::engine {

void shade_tables_make(uint8_t** tables, const char* path);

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
civ3::FlcPlayer* flc_player_construct(civ3::FlcPlayer* p);

} // namespace civ3::engine
