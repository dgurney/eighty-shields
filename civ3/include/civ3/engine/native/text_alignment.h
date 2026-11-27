#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<const char> text_scan_draw_boundary(gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_link_boundary(gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_dropdown_boundary(gaddr<const char> text, gaddr<uint32_t> left);
uint32_t surface_baseline_height(Surface self);
uint32_t surface_line_height(Surface self);
uint32_t surface_draw_text(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_centered(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_centered_at(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_in_width(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_right_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_at(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_centered_in(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_area_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_centered_at_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_width_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
uint32_t surface_draw_text_lines(Surface self, DrawingFont font, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
} // namespace civ3::engine

