#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t color_red_byte(rc::Cpu& c, int32_t pixel);
uint32_t color_green_byte(rc::Cpu& c, int32_t pixel);

uint32_t parse_engine_number(rc::Cpu& c, gaddr<char> text);
gaddr<const char> find_character_back(rc::Cpu& c, gaddr<const char> first, gaddr<const char> last, uint8_t ch);
uint32_t integer_square_root(rc::Cpu& c, int32_t value);
void fill16(rc::Cpu& c, gaddr<uint8_t> dest, uint16_t word, uint32_t count);
uint32_t parse_binary(rc::Cpu& c, gaddr<const char> text);
uint32_t parse_hexadecimal(rc::Cpu& c, gaddr<const char> text);

void swap_dwords(rc::Cpu& c, gaddr<uint32_t> first, gaddr<uint32_t> second);
void font_set_default(rc::Cpu& c, DrawingFont font);
UiRect rect_set(rc::Cpu& c, UiRect rect, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t color_from_rgb(rc::Cpu& c, uint32_t red, uint32_t green, uint32_t blue);
} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::parse_engine_number, parse_engine_number);
CIV3_NATIVE(cdecl, civ3::engine::find_character_back, find_character_back);
CIV3_NATIVE(cdecl, civ3::engine::integer_square_root, integer_square_root);
CIV3_NATIVE(cdecl, civ3::engine::fill16, fill16);
CIV3_NATIVE(cdecl, civ3::engine::parse_binary, parse_binary);
CIV3_NATIVE(cdecl, civ3::engine::parse_hexadecimal, parse_hexadecimal);

CIV3_NATIVE(cdecl, civ3::engine::swap_dwords, swap_dwords);
CIV3_NATIVE(cdecl, civ3::engine::font_set_default, font_set_default);
CIV3_NATIVE(cdecl, civ3::engine::rect_set, rect_set);
CIV3_NATIVE(cdecl, civ3::engine::color_from_rgb, color_from_rgb);

CIV3_NATIVE(cdecl, civ3::engine::color_red_byte, color_red_byte);
CIV3_NATIVE(cdecl, civ3::engine::color_green_byte, color_green_byte);
