#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Palette palette_construct(rc::Cpu& c, civ3::Palette p);
void palette_assign(rc::Cpu& c, Palette unused_self, Palette unused_arg_0);
void palette_release(rc::Cpu& c, civ3::Palette p);
uint32_t palette_make(rc::Cpu& c, civ3::Palette p);
uint32_t palette_present(rc::Cpu& c, civ3::Palette p);
uint32_t surface_set_palette(rc::Cpu& c, civ3::Surface s, civ3::Palette p);

void palette_destruct(rc::Cpu& c, Palette p);

uint32_t palette_set_quads(rc::Cpu& c, Palette p, BitmapInfo info, uint32_t first, uint32_t count);
uint32_t surface_set_font(rc::Cpu& c, Surface s, DrawingFont font, DrawingFont braces, DrawingFont brackets, DrawingFont link);
uint32_t surface_set_clip(rc::Cpu& c, Surface s, Clip clip);
uint32_t surface_set_clip_size(rc::Cpu& c, Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

void surface_draw_line(rc::Cpu& c, Surface s, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour);

void surface_hline(rc::Cpu& c, Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_vline(rc::Cpu& c, Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_dotted_hline(rc::Cpu& c, Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);

void surface_dotted_vline(rc::Cpu& c, Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

void surface_set_style0(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy);
void surface_set_style_braces(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy);
void surface_set_style_brackets(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy);
void surface_set_style1(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy);
uint32_t surface_set_transparent(rc::Cpu& c, Surface s, uint32_t colour, uint32_t mode);
uint32_t surface_fill_rect(rc::Cpu& c, Surface s, Clip rect, uint32_t colour);
uint32_t surface_fill(rc::Cpu& c, Surface s, uint32_t x, uint32_t y, uint32_t width,
                                   uint32_t height, uint32_t colour);
void surface_clear(rc::Cpu& c, Surface s, uint32_t colour);
uint32_t surface_fill_pattern(rc::Cpu& c, Surface s, Clip rect, Surface pattern,
                                           uint32_t percent, gaddr<const uint8_t> lookup);
civ3::ResultInAl surface_pixel_format_set(rc::Cpu& c, Surface s);
civ3::ResultInAl surface_set_pixel_format_set(rc::Cpu& c, Surface s, uint8_t format_set);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::palette_construct, palette_construct);
CIV3_NATIVE(thiscall, civ3::engine::palette_assign, palette_assign);
CIV3_NATIVE(thiscall, civ3::engine::palette_release, palette_release);
CIV3_NATIVE(thiscall, civ3::engine::palette_make, palette_make);
CIV3_NATIVE(thiscall, civ3::engine::palette_present, palette_present);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_palette, surface_set_palette);
CIV3_NATIVE(thiscall, civ3::engine::palette_destruct, palette_destruct);
CIV3_NATIVE(thiscall, civ3::engine::palette_set_quads, palette_set_quads);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_font, surface_set_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_clip, surface_set_clip);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_clip_size, surface_set_clip_size);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_line, surface_draw_line);
CIV3_NATIVE(thiscall, civ3::engine::surface_hline, surface_hline);
CIV3_NATIVE(thiscall, civ3::engine::surface_vline, surface_vline);
CIV3_NATIVE(thiscall, civ3::engine::surface_dotted_hline, surface_dotted_hline);
CIV3_NATIVE(thiscall, civ3::engine::surface_dotted_vline, surface_dotted_vline);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_style0, surface_set_style0);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_style_braces, surface_set_style_braces);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_style_brackets, surface_set_style_brackets);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_style1, surface_set_style1);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_transparent, surface_set_transparent);
CIV3_NATIVE(thiscall, civ3::engine::surface_fill_rect, surface_fill_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_fill, surface_fill);
CIV3_NATIVE(thiscall, civ3::engine::surface_clear, surface_clear);
CIV3_NATIVE(thiscall, civ3::engine::surface_fill_pattern, surface_fill_pattern);
CIV3_NATIVE(thiscall, civ3::engine::surface_pixel_format_set, surface_pixel_format_set);
CIV3_NATIVE(thiscall, civ3::engine::surface_set_pixel_format_set, surface_set_pixel_format_set);
