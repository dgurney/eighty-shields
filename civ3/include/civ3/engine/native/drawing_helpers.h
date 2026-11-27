#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t color_red_byte(int32_t pixel);
uint32_t color_green_byte(int32_t pixel);

uint32_t parse_engine_number(gaddr<char> text);
gaddr<const char> find_character_back(gaddr<const char> first, gaddr<const char> last, uint8_t ch);
uint32_t integer_square_root(int32_t value);
void fill16(gaddr<uint8_t> dest, uint16_t word, uint32_t count);
uint32_t parse_binary(gaddr<const char> text);
uint32_t parse_hexadecimal(gaddr<const char> text);

void swap_dwords(gaddr<uint32_t> first, gaddr<uint32_t> second);
void font_set_default(DrawingFont font);
UiRect rect_set(UiRect rect, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t color_from_rgb(uint32_t red, uint32_t green, uint32_t blue);
} // namespace civ3::engine

