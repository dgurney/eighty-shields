#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::TextReader text_reader_construct(civ3::TextReader reader);
gaddr<char> text_reader_read_line(civ3::TextReader reader);
void search_path_set_folder(gaddr<const char> folder);
gaddr<char> search_path_find(gaddr<const char> name);
gaddr<CrtFile> search_path_fopen(gaddr<const char> name, gaddr<const char> mode);
bool text_reader_open(TextReader reader, gaddr<const char> name, gaddr<const char> key);
bool text_open(gaddr<const char> name, gaddr<const char> key);
gaddr<char> text_read_line();
int32_t text_close();
gaddr<char> string_strip_newline(gaddr<char> text);
gaddr<char> string_trim_start(gaddr<char> text);
uint32_t string_trim_end(gaddr<char> text);
gaddr<char> string_trim(gaddr<char> text);
int32_t text_reader_close(civ3::TextReader reader);

} // namespace civ3::engine

