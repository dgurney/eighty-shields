#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::TextReader text_reader_construct(rc::Cpu& c, civ3::TextReader reader);
gaddr<char> text_reader_read_line(rc::Cpu& c, civ3::TextReader reader);
void search_path_set_folder(rc::Cpu& c, gaddr<const char> folder);
gaddr<char> search_path_find(rc::Cpu& c, gaddr<const char> name);
gaddr<CrtFile> search_path_fopen(rc::Cpu& c, gaddr<const char> name, gaddr<const char> mode);
bool text_reader_open(rc::Cpu& c, TextReader reader, gaddr<const char> name, gaddr<const char> key);
bool text_open(rc::Cpu& c, gaddr<const char> name, gaddr<const char> key);
gaddr<char> text_read_line(rc::Cpu& c);
int32_t text_close(rc::Cpu& c);
gaddr<char> string_strip_newline(rc::Cpu& c, gaddr<char> text);
gaddr<char> string_trim_start(rc::Cpu& c, gaddr<char> text);
uint32_t string_trim_end(rc::Cpu& c, gaddr<char> text);
gaddr<char> string_trim(rc::Cpu& c, gaddr<char> text);
int32_t text_reader_close(rc::Cpu& c, civ3::TextReader reader);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::text_reader_construct, text_reader_construct);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_line, text_reader_read_line);
CIV3_NATIVE(cdecl, civ3::engine::search_path_set_folder, search_path_set_folder);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_close, text_reader_close);
CIV3_NATIVE(cdecl, civ3::engine::search_path_find, search_path_find);
CIV3_NATIVE(cdecl, civ3::engine::search_path_fopen, search_path_fopen);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_open, text_reader_open);
CIV3_NATIVE(cdecl, civ3::engine::text_open, text_open);
CIV3_NATIVE(cdecl, civ3::engine::text_read_line, text_read_line);
CIV3_NATIVE(cdecl, civ3::engine::text_close, text_close);
CIV3_NATIVE(cdecl, civ3::engine::string_strip_newline, string_strip_newline);
CIV3_NATIVE(cdecl, civ3::engine::string_trim_start, string_trim_start);
CIV3_NATIVE(cdecl, civ3::engine::string_trim_end, string_trim_end);
CIV3_NATIVE(cdecl, civ3::engine::string_trim, string_trim);
