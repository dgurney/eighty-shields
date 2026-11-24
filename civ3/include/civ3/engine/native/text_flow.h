#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/ui/name_list.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_draw_text_in_rect(rc::Cpu&, Surface, gaddr<const char> text, Clip, int32_t count);
uint32_t surface_draw_text_centered(rc::Cpu&, Surface, gaddr<const char> text, uint32_t x, uint32_t y,
                                    uint32_t width, int32_t count);
uint32_t surface_baseline_height(rc::Cpu&, Surface);
uint32_t surface_line_height(rc::Cpu&, Surface);

uint32_t surface_end_text_measure(rc::Cpu& c, civ3::Surface surface);
uint32_t surface_end_text_flow(rc::Cpu& c, civ3::Surface surface);

uint32_t surface_draw_text_in(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
uint32_t surface_draw_wrapped_at(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect);
uint32_t surface_draw_wrapped_right(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_begin_text_measure(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t width);
uint32_t surface_append_text_measure(rc::Cpu& c, Surface self, gaddr<const char> text);
uint32_t surface_begin_text_flow(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_append_text_flow(rc::Cpu& c, Surface self, gaddr<const char> text);
uint32_t surface_draw_paragraphs(rc::Cpu& c, Surface self, NameList list, uint32_t x, int32_t y, uint32_t width, uint32_t flags);
uint32_t surface_add_dropdown_spot(rc::Cpu& c, Surface self, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height);
} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_end_text_measure, surface_end_text_measure);
CIV3_NATIVE(thiscall, civ3::engine::surface_end_text_flow, surface_end_text_flow);

CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_in, surface_draw_text_in);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_in_rect, surface_draw_text_in_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_wrapped_text, surface_draw_wrapped_text);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_wrapped_at, surface_draw_wrapped_at);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_fit, surface_draw_text_fit);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_text_fit_in_rect, surface_draw_text_fit_in_rect);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_wrapped_right, surface_draw_wrapped_right);
CIV3_NATIVE(thiscall, civ3::engine::surface_begin_text_measure, surface_begin_text_measure);
CIV3_NATIVE(thiscall, civ3::engine::surface_append_text_measure, surface_append_text_measure);
CIV3_NATIVE(thiscall, civ3::engine::surface_begin_text_flow, surface_begin_text_flow);
CIV3_NATIVE(thiscall, civ3::engine::surface_append_text_flow, surface_append_text_flow);
CIV3_NATIVE(thiscall, civ3::engine::surface_draw_paragraphs, surface_draw_paragraphs);
CIV3_NATIVE(thiscall, civ3::engine::surface_add_dropdown_spot, surface_add_dropdown_spot);
