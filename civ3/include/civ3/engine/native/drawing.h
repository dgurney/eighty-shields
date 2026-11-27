#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Palette palette_construct(civ3::Palette p);
void palette_assign(Palette unused_self, Palette unused_arg_0);
void palette_release(civ3::Palette p);
uint32_t palette_make(civ3::Palette p);
uint32_t palette_present(civ3::Palette p);
uint32_t surface_set_palette(civ3::Surface s, civ3::Palette p);

void palette_destruct(Palette p);

uint32_t palette_set_quads(Palette p, BitmapInfo info, uint32_t first, uint32_t count);
uint32_t surface_set_font(Surface s, DrawingFont font, DrawingFont braces, DrawingFont brackets, DrawingFont link);
uint32_t surface_set_clip(Surface s, Clip clip);
uint32_t surface_set_clip_size(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

void surface_draw_line(Surface s, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour);

void surface_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_dotted_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_dotted_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_set_style0(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style_braces(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style_brackets(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
void surface_set_style1(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
uint32_t surface_set_transparent(Surface s, uint32_t colour, uint32_t mode);
uint32_t surface_fill_rect(Surface s, Clip rect, uint32_t colour);
uint32_t surface_fill(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);
void surface_clear(Surface s, uint32_t colour);
uint32_t surface_fill_pattern(Surface s, Clip rect, Surface pattern, uint32_t percent, gaddr<const uint8_t> lookup);
uint8_t surface_pixel_format_set(Surface s);
uint8_t surface_set_pixel_format_set(Surface s, uint8_t format_set);

} // namespace civ3::engine

