#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::DrawingFont font_construct(rc::Cpu& c, civ3::DrawingFont font);
void font_release(rc::Cpu& c, civ3::DrawingFont font);
void font_destruct(rc::Cpu& c, civ3::DrawingFont font);
uint32_t font_text_width(rc::Cpu& c, civ3::DrawingFont font, gaddr<const char> text);
uint32_t font_text_width_n(rc::Cpu& c, civ3::DrawingFont font, gaddr<const char> text, int32_t count);
uint32_t fonts_initialize(rc::Cpu& c, civ3::DrawingFont font);
void fonts_shutdown(rc::Cpu& c);
civ3::DrawingFontTable font_table_construct(rc::Cpu& c, civ3::DrawingFontTable table);
void font_table_release(rc::Cpu& c, civ3::DrawingFontTable table);
DrawingFont font_table_get(rc::Cpu& c, civ3::DrawingFontTable table, int32_t size, int32_t style);
uint32_t font_global_initialize(rc::Cpu& c);
DrawingFont font_global_construct(rc::Cpu& c);
uint32_t font_global_register(rc::Cpu& c);
void font_global_destruct(rc::Cpu& c);

uint32_t font_create(rc::Cpu& c, DrawingFont self, gaddr<const char> name, uint32_t size, uint32_t style);
uint32_t font_create_file(rc::Cpu& c, DrawingFont self, gaddr<const char> path, gaddr<const char> name, uint32_t size, uint32_t style);
gaddr<const char> font_wrap_text(rc::Cpu& c, DrawingFont self, gaddr<const char> text, gaddr<int32_t> available, uint32_t length);
DrawingFontTable font_table_delete(rc::Cpu& c, DrawingFontTable self, uint32_t flags);
uint32_t font_table_create(rc::Cpu& c, DrawingFontTable self, gaddr<const char> path, gaddr<const char> name, int32_t low, int32_t high, int32_t step);
gaddr<void> font_delete(rc::Cpu& c, DrawingFont self, uint32_t flags);
} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::font_construct, font_construct);
CIV3_NATIVE(thiscall, civ3::engine::font_release, font_release);
CIV3_NATIVE(thiscall, civ3::engine::font_destruct, font_destruct);
CIV3_NATIVE(thiscall, civ3::engine::font_text_width, font_text_width);
CIV3_NATIVE(thiscall, civ3::engine::font_text_width_n, font_text_width_n);
CIV3_NATIVE(cdecl, civ3::engine::fonts_initialize, fonts_initialize);
CIV3_NATIVE(cdecl, civ3::engine::fonts_shutdown, fonts_shutdown);
CIV3_NATIVE(thiscall, civ3::engine::font_table_construct, font_table_construct);
CIV3_NATIVE(thiscall, civ3::engine::font_table_release, font_table_release);
CIV3_NATIVE(thiscall, civ3::engine::font_table_get, font_table_get);
CIV3_NATIVE(cdecl, civ3::engine::font_global_initialize, font_global_initialize);
CIV3_NATIVE(cdecl, civ3::engine::font_global_construct, font_global_construct);
CIV3_NATIVE(cdecl, civ3::engine::font_global_register, font_global_register);
CIV3_NATIVE(cdecl, civ3::engine::font_global_destruct, font_global_destruct);

CIV3_NATIVE(thiscall, civ3::engine::font_create, font_create);
CIV3_NATIVE(thiscall, civ3::engine::font_create_file, font_create_file);
CIV3_NATIVE(thiscall, civ3::engine::font_wrap_text, font_wrap_text);
CIV3_NATIVE(thiscall, civ3::engine::font_table_delete, font_table_delete);
CIV3_NATIVE(thiscall, civ3::engine::font_table_create, font_table_create);
CIV3_NATIVE(thiscall, civ3::engine::font_delete, font_delete);
