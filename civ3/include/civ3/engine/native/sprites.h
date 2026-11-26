#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Sprite sprite_construct(rc::Cpu& c, civ3::Sprite s);
void sprite_destruct(rc::Cpu& c, civ3::Sprite s);
void sprite_release(rc::Cpu& c, civ3::Sprite s);
civ3::FlcPlayer flc_player_construct(rc::Cpu& c, civ3::FlcPlayer p);
void flc_player_release(rc::Cpu& c, civ3::FlcPlayer p);
Sprite flc_player_sprite(rc::Cpu& c, civ3::FlcPlayer p);
uint32_t flc_player_attach(rc::Cpu& c, civ3::FlcPlayer p, civ3::Flc flc, uint32_t cache);

void sprite_copy(rc::Cpu& c, Sprite s, Sprite source);

uint32_t sprite_draw(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal);

gaddr<void> sprite_vector_delete(rc::Cpu& c, Sprite s, uint32_t flags);
uint32_t sprite_defer_file(rc::Cpu& c, Sprite s, gaddr<const char> path, uint32_t w, uint32_t h);
uint32_t sprite_from_surface(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                          int32_t w, int32_t h, uint32_t flags, uint32_t trim);
uint32_t sprite_from_surface_scaled(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                                 int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high,
                                                 uint32_t flags, uint32_t trim);
void sprite_copy_surface(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                      int32_t w, int32_t h, uint32_t flags, uint32_t trim);
void sprite_copy_surface_scaled(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                             int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high,
                                             uint32_t flags, uint32_t trim);
uint32_t sprite_draw_direct(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_shaded(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        gaddr<const uint16_t> shade, Palette pal);
uint32_t sprite_draw_filtered(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                          gaddr<const uint8_t> filter, Palette pal);
uint32_t sprite_draw_keyed(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                       uint32_t key, Palette pal);
uint32_t sprite_draw_keyed_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                              uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_shaded_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                               gaddr<const uint16_t> shade, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_filtered_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                                 gaddr<const uint8_t> filter, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_for_hud(rc::Cpu& c, Sprite s, Sprite alpha, Surface under, Surface onto,
                                         uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_masked(rc::Cpu& c, Sprite s, Sprite mask, Surface dest,
                                        uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_blended(rc::Cpu& c, Sprite s, Surface under, Surface onto,
                                         uint32_t x, uint32_t y, gaddr<const uint8_t> mode, Palette pal);
uint32_t sprite_draw_tinted(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        uint32_t amount, Palette pal, uint32_t tint);
uint32_t sprite_create8(rc::Cpu& c, Sprite s, uint32_t w, uint32_t h);
uint32_t sprite_create_screen(rc::Cpu& c, Sprite s, uint32_t w, uint32_t h);
Sprite flc_player_decode(rc::Cpu& c, FlcPlayer p, uint32_t direction, uint32_t frame, Sprite target);
uint32_t sprite_draw_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_blended_scaled(rc::Cpu& c, Sprite s, Surface under, Surface onto,
                                                uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den,
                                                gaddr<const uint8_t> mode, Palette pal);

uint32_t sprite_capture8(rc::Cpu& c, Sprite sprite, Surface source, int32_t x, int32_t y,
                                       int32_t width, int32_t height, uint32_t flags, uint32_t trim);
uint32_t sprite_capture_scaled8(rc::Cpu& c, Sprite sprite, Surface source, int32_t x, int32_t y,
                                              int32_t width, int32_t height, uint32_t index, int32_t low,
                                              int32_t high, uint32_t flags, uint32_t trim);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::sprite_construct, sprite_construct);
CIV3_NATIVE(thiscall, civ3::engine::sprite_destruct, sprite_destruct);
CIV3_NATIVE(thiscall, civ3::engine::sprite_release, sprite_release);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_construct, flc_player_construct);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_release, flc_player_release);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_sprite, flc_player_sprite);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_attach, flc_player_attach);
CIV3_NATIVE(thiscall, civ3::engine::sprite_copy, sprite_copy);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw, sprite_draw);
CIV3_NATIVE(thiscall, civ3::engine::sprite_vector_delete, sprite_vector_delete);
CIV3_NATIVE(thiscall, civ3::engine::sprite_defer_file, sprite_defer_file);
CIV3_NATIVE(thiscall, civ3::engine::sprite_from_surface, sprite_from_surface);
CIV3_NATIVE(thiscall, civ3::engine::sprite_from_surface_scaled, sprite_from_surface_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_copy_surface, sprite_copy_surface);
CIV3_NATIVE(thiscall, civ3::engine::sprite_copy_surface_scaled, sprite_copy_surface_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_direct, sprite_draw_direct);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_shaded, sprite_draw_shaded);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_filtered, sprite_draw_filtered);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_keyed, sprite_draw_keyed);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_keyed_scaled, sprite_draw_keyed_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_shaded_scaled, sprite_draw_shaded_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_filtered_scaled, sprite_draw_filtered_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_for_hud, sprite_draw_for_hud);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_masked, sprite_draw_masked);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_blended, sprite_draw_blended);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_tinted, sprite_draw_tinted);
CIV3_NATIVE(thiscall, civ3::engine::sprite_create8, sprite_create8);
CIV3_NATIVE(thiscall, civ3::engine::sprite_create_screen, sprite_create_screen);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_decode, flc_player_decode);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_scaled, sprite_draw_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_draw_blended_scaled, sprite_draw_blended_scaled);
CIV3_NATIVE(thiscall, civ3::engine::sprite_capture8, sprite_capture8);
CIV3_NATIVE(thiscall, civ3::engine::sprite_capture_scaled8, sprite_capture_scaled8);
