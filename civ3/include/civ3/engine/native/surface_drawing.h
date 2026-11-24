#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void surface_reset_links(rc::Cpu& c, civ3::Surface s);
void surface_reset_dropdowns(rc::Cpu& c, civ3::Surface s);

uint32_t surface_copy_at(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y);
uint32_t surface_copy_keyed(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t key);
uint32_t surface_copy_blended(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t alpha);
uint32_t surface_copy_filtered(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t filter);
uint32_t surface_copy_shaded(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t shade);
uint32_t surface_copy_area(rc::Cpu& c, uint32_t self, uint32_t onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h);
uint32_t surface_copy_same_area(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_copy_same_rect(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, civ3::Clip rectangle);
uint32_t surface_copy_scaled(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height);
uint32_t surface_copy_rects(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, civ3::Clip from, civ3::Clip to);
uint32_t surface_outline(rc::Cpu& c, civ3::Surface s, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom, uint32_t colour);
uint32_t surface_replace_colour(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to);
uint32_t surface_draw_frame(rc::Cpu& c, uint32_t self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark);
uint32_t surface_draw_frame_rect(rc::Cpu& c, uint32_t self, civ3::Clip r, uint32_t light, uint32_t dark);
uint32_t surface_draw_dotted_frame(rc::Cpu& c, uint32_t self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color);
uint32_t surface_draw_dotted_frame_rect(rc::Cpu& c, uint32_t self, civ3::Clip r, uint32_t colour);
uint32_t surface_pixel_address(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y);
uint32_t surface_get_pixel(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_reset_links, surface_reset_links);
CIV3_NATIVE(thiscall, civ3::engine::surface_reset_dropdowns, surface_reset_dropdowns);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_at, surface_copy_at);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_keyed, surface_copy_keyed);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_blended, surface_copy_blended);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_filtered, surface_copy_filtered);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_shaded, surface_copy_shaded);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_area, surface_copy_area);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_same_area, surface_copy_same_area);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_same_rect, surface_copy_same_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_scaled, surface_copy_scaled);
CIV3_NATIVE(thiscall, civ3::engine::surface_copy_rects, surface_copy_rects);
CIV3_NATIVE(thiscall, civ3::engine::surface_outline, surface_outline);
CIV3_NATIVE(thiscall, civ3::engine::surface_replace_colour, surface_replace_colour);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_frame, surface_draw_frame);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_frame_rect, surface_draw_frame_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_dotted_frame, surface_draw_dotted_frame);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_dotted_frame_rect, surface_draw_dotted_frame_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_pixel_address, surface_pixel_address);
CIV3_NATIVE(thiscall, civ3::engine::surface_get_pixel, surface_get_pixel);
