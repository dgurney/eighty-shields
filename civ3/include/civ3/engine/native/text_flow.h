#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/ui/name_list.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_draw_text_in_rect(Surface, gaddr<const char> text, Clip, int32_t count);
uint32_t surface_draw_text_centered(Surface, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t count);
uint32_t surface_baseline_height(Surface);
uint32_t surface_line_height(Surface);

uint32_t surface_end_text_measure(civ3::Surface surface);
uint32_t surface_end_text_flow(civ3::Surface surface);

uint32_t surface_draw_text_in(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text(Surface self, gaddr<const char> text, Clip rect, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
uint32_t surface_draw_wrapped_at(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_in_rect(Surface self, gaddr<const char> text, Clip rect);
uint32_t surface_draw_wrapped_right(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_begin_text_measure(Surface self, gaddr<const char> text, int32_t width);
uint32_t surface_append_text_measure(Surface self, gaddr<const char> text);
uint32_t surface_begin_text_flow(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_append_text_flow(Surface self, gaddr<const char> text);
uint32_t surface_draw_paragraphs(Surface self, NameList list, uint32_t x, int32_t y, uint32_t width, uint32_t flags);
uint32_t surface_add_dropdown_spot(Surface self, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height);
} // namespace civ3::engine

