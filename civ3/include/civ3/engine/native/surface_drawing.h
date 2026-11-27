#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void surface_reset_links(civ3::Surface s);
void surface_reset_dropdowns(civ3::Surface s);

uint32_t surface_copy_at(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y);
uint32_t surface_copy_keyed(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t key);
uint32_t surface_copy_blended(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t alpha);
uint32_t surface_copy_filtered(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t filter);
uint32_t surface_copy_shaded(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t shade);
uint32_t surface_copy_area(Surface self, Surface onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h);
uint32_t surface_copy_same_area(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_copy_same_rect(civ3::Surface s, civ3::Surface onto, civ3::Clip rectangle);
uint32_t surface_copy_scaled(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height);
uint32_t surface_copy_rects(civ3::Surface s, civ3::Surface onto, civ3::Clip from, civ3::Clip to);
uint32_t surface_outline(civ3::Surface s, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom, uint32_t colour);
uint32_t surface_replace_colour(civ3::Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to);
void surface_draw_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark);
uint32_t surface_draw_frame_rect(Surface self, civ3::Clip r, uint32_t light, uint32_t dark);
void surface_draw_dotted_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color);
uint32_t surface_draw_dotted_frame_rect(Surface self, civ3::Clip r, uint32_t colour);
gaddr<uint8_t> surface_pixel_address(civ3::Surface s, uint32_t x, uint32_t y);
uint32_t surface_get_pixel(civ3::Surface s, uint32_t x, uint32_t y);

} // namespace civ3::engine

