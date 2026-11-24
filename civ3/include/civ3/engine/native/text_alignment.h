#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<const char> text_scan_draw_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_link_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_dropdown_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left);
uint32_t surface_baseline_height(rc::Cpu& c, Surface self);
uint32_t surface_line_height(rc::Cpu& c, Surface self);
uint32_t surface_draw_text(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_centered(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_centered_at(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_in_width(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_right_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_at(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_centered_in(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_area_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_centered_at_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_width_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
uint32_t surface_draw_text_lines(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_scan_draw_boundary, text_scan_draw_boundary);
CIV3_NATIVE(cdecl, civ3::engine::text_scan_link_boundary, text_scan_link_boundary);
CIV3_NATIVE(cdecl, civ3::engine::text_scan_dropdown_boundary, text_scan_dropdown_boundary);
CIV3_NATIVE(thiscall, civ3::engine::surface_baseline_height, surface_baseline_height);
CIV3_NATIVE(thiscall, civ3::engine::surface_line_height, surface_line_height);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text, surface_draw_text);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_centered, surface_draw_text_centered);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_centered_at, surface_draw_text_centered_at);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right_in_width, surface_draw_text_right_in_width);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right, surface_draw_text_right);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_left_in_rect, surface_draw_text_left_in_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right_in_rect, surface_draw_text_right_in_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_at, surface_draw_text_at);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_left_rect_with_font, surface_draw_text_left_rect_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_centered_in, surface_draw_text_centered_in);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_rect_with_font, surface_draw_text_rect_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_area_with_font, surface_draw_text_area_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_centered_at_with_font, surface_draw_text_centered_at_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right_width_with_font, surface_draw_text_right_width_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right_with_font, surface_draw_text_right_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_right_rect_with_font, surface_draw_text_right_rect_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_wrapped_text_with_font, surface_draw_wrapped_text_with_font);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_lines, surface_draw_text_lines);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_fit_rect_with_font, surface_draw_text_fit_rect_with_font);
