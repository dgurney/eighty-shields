#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Sprite sprite_construct(civ3::Sprite s);
void sprite_destruct(civ3::Sprite s);
void sprite_release(civ3::Sprite s);
civ3::FlcPlayer flc_player_construct(civ3::FlcPlayer p);
void flc_player_release(civ3::FlcPlayer p);
Sprite flc_player_sprite(civ3::FlcPlayer p);
uint32_t flc_player_attach(civ3::FlcPlayer p, civ3::Flc flc, uint32_t cache);

void sprite_copy(Sprite s, Sprite source);

uint32_t sprite_draw(Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal);

gaddr<void> sprite_vector_delete(Sprite s, uint32_t flags);
uint32_t sprite_defer_file(Sprite s, gaddr<const char> path, uint32_t w, uint32_t h);
uint32_t sprite_from_surface(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
uint32_t sprite_from_surface_scaled(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
void sprite_copy_surface(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim);
void sprite_copy_surface_scaled(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);
uint32_t sprite_draw_direct(Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_shaded(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, Palette pal);
uint32_t sprite_draw_filtered(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, Palette pal);
uint32_t sprite_draw_keyed(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, Palette pal);
uint32_t sprite_draw_keyed_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_shaded_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_filtered_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_for_hud(Sprite s, Sprite alpha, Surface under, Surface onto, uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_masked(Sprite s, Sprite mask, Surface dest, uint32_t x, uint32_t y, Palette pal);
uint32_t sprite_draw_blended(Sprite s, Surface under, Surface onto, uint32_t x, uint32_t y, gaddr<const uint8_t> mode, Palette pal);
uint32_t sprite_draw_tinted(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t amount, Palette pal, uint32_t tint);
uint32_t sprite_create8(Sprite s, uint32_t w, uint32_t h);
uint32_t sprite_create_screen(Sprite s, uint32_t w, uint32_t h);
Sprite flc_player_decode(FlcPlayer p, uint32_t direction, uint32_t frame, Sprite target);
uint32_t sprite_draw_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, Palette pal);
uint32_t sprite_draw_blended_scaled(Sprite s, Surface under, Surface onto, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, gaddr<const uint8_t> mode, Palette pal);

uint32_t sprite_capture8(Sprite sprite, Surface source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags, uint32_t trim);
uint32_t sprite_capture_scaled8(Sprite sprite, Surface source, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim);

} // namespace civ3::engine

