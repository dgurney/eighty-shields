#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::DrawingFont font_construct(civ3::DrawingFont font);
void font_release(civ3::DrawingFont font);
void font_destruct(civ3::DrawingFont font);
uint32_t font_text_width(civ3::DrawingFont font, gaddr<const char> text);
uint32_t font_text_width_n(civ3::DrawingFont font, gaddr<const char> text, int32_t count);
uint32_t fonts_initialize(civ3::DrawingFont font);
void fonts_shutdown();
civ3::DrawingFontTable font_table_construct(civ3::DrawingFontTable table);
void font_table_release(civ3::DrawingFontTable table);
DrawingFont font_table_get(civ3::DrawingFontTable table, int32_t size, int32_t style);
uint32_t font_global_initialize();
DrawingFont font_global_construct();
uint32_t font_global_register();
void font_global_destruct();

uint32_t font_create(DrawingFont self, gaddr<const char> name, uint32_t size, uint32_t style);
uint32_t font_create_file(DrawingFont self, gaddr<const char> path, gaddr<const char> name, uint32_t size, uint32_t style);
gaddr<const char> font_wrap_text(DrawingFont self, gaddr<const char> text, gaddr<int32_t> available, uint32_t length);
DrawingFontTable font_table_delete(DrawingFontTable self, uint32_t flags);
uint32_t font_table_create(DrawingFontTable self, gaddr<const char> path, gaddr<const char> name, int32_t low, int32_t high, int32_t step);
gaddr<void> font_delete(DrawingFont self, uint32_t flags);
} // namespace civ3::engine

