#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

TextReader text_reader_construct_sized(rc::Cpu& c, TextReader reader, uint32_t size);
uint32_t text_reader_init(rc::Cpu& c, TextReader reader, uint32_t size);
uint32_t text_reader_base_destruct(rc::Cpu& c, TextReader reader);
TextReader text_reader_delete(rc::Cpu& c, TextReader reader, uint32_t flags);
gaddr<char> text_reader_read_field(rc::Cpu& c, TextReader reader);
gaddr<char> text_reader_read_line_pooled(rc::Cpu& c, TextReader reader);
gaddr<char> text_reader_read_field_pooled(rc::Cpu& c, TextReader reader);
uint32_t text_reader_read_number(rc::Cpu& c, TextReader reader);
uint32_t text_reader_read_bits(rc::Cpu& c, TextReader reader);

gaddr<char> text_read_line_pooled(rc::Cpu& c);
gaddr<char> text_read_field(rc::Cpu& c);
gaddr<char> text_read_field_pooled(rc::Cpu& c);
uint32_t text_read_number(rc::Cpu& c);
uint32_t text_read_bits(rc::Cpu& c);

int32_t text_reader_global_init(rc::Cpu& c);
TextReader text_reader_global_construct(rc::Cpu& c);
int32_t text_reader_global_register(rc::Cpu& c);
void text_reader_global_destruct(rc::Cpu& c);
gaddr<char> prefs_value_init(rc::Cpu& c);
gaddr<char> prefs_value2_init(rc::Cpu& c);

TextIndex text_index_construct(rc::Cpu& c, TextIndex index);
void text_index_destruct(rc::Cpu& c, TextIndex index);
TextIndex text_index_delete(rc::Cpu& c, TextIndex index, uint32_t flags);
int32_t text_index_lookup(rc::Cpu& c, TextIndex index, gaddr<const char> name, gaddr<const char> key);
int32_t text_index_find(rc::Cpu& c, gaddr<const char> name, gaddr<const char> key);
int32_t text_indexes_init(rc::Cpu& c);
uint32_t text_indexes_construct(rc::Cpu& c);
int32_t text_indexes_register(rc::Cpu& c);
void text_indexes_destruct(rc::Cpu& c);

StringPool string_pool_construct(rc::Cpu& c, StringPool pool);
void string_pool_destruct(rc::Cpu& c, StringPool pool);
StringPool string_pool_delete(rc::Cpu& c, StringPool pool, uint32_t flags);
uint32_t string_pool_clear(rc::Cpu& c, StringPool pool);
bool string_pool_reset(rc::Cpu& c, StringPool pool, uint32_t size);
gaddr<char> string_pool_add(rc::Cpu& c, StringPool pool, gaddr<const char> text);
gaddr<char> text_buffer_check_ptr(rc::Cpu& c, StringPool pool, gaddr<const char> text);
int32_t text_buffer_init(rc::Cpu& c);
StringPool text_buffer_construct(rc::Cpu& c);
int32_t text_buffer_register(rc::Cpu& c);
void text_buffer_destruct(rc::Cpu& c);

void text_labels_free(rc::Cpu& c);
bool labels_load(rc::Cpu& c);
int32_t script_keyword(rc::Cpu& c, gaddr<gaddr<char>> cursor);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::text_reader_construct_sized, text_reader_construct_sized);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_init, text_reader_init);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_base_destruct, text_reader_base_destruct);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_delete, text_reader_delete);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_field, text_reader_read_field);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_line_pooled, text_reader_read_line_pooled);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_field_pooled, text_reader_read_field_pooled);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_number, text_reader_read_number);
CIV3_NATIVE(thiscall, civ3::engine::text_reader_read_bits, text_reader_read_bits);

CIV3_NATIVE(cdecl, civ3::engine::text_read_line_pooled, text_read_line_pooled);
CIV3_NATIVE(cdecl, civ3::engine::text_read_field, text_read_field);
CIV3_NATIVE(cdecl, civ3::engine::text_read_field_pooled, text_read_field_pooled);
CIV3_NATIVE(cdecl, civ3::engine::text_read_number, text_read_number);
CIV3_NATIVE(cdecl, civ3::engine::text_read_bits, text_read_bits);

CIV3_NATIVE(cdecl, civ3::engine::text_reader_global_init, text_reader_global_init);
CIV3_NATIVE(cdecl, civ3::engine::text_reader_global_construct, text_reader_global_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_reader_global_register, text_reader_global_register);
CIV3_NATIVE(cdecl, civ3::engine::text_reader_global_destruct, text_reader_global_destruct);
CIV3_NATIVE(cdecl, civ3::engine::prefs_value_init, prefs_value_init);
CIV3_NATIVE(cdecl, civ3::engine::prefs_value2_init, prefs_value2_init);

CIV3_NATIVE(thiscall, civ3::engine::text_index_construct, text_index_construct);
CIV3_NATIVE(thiscall, civ3::engine::text_index_destruct, text_index_destruct);
CIV3_NATIVE(thiscall, civ3::engine::text_index_delete, text_index_delete);
CIV3_NATIVE(thiscall, civ3::engine::text_index_lookup, text_index_lookup);
CIV3_NATIVE(cdecl, civ3::engine::text_index_find, text_index_find);
CIV3_NATIVE(cdecl, civ3::engine::text_indexes_init, text_indexes_init);
CIV3_NATIVE(cdecl, civ3::engine::text_indexes_construct, text_indexes_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_indexes_register, text_indexes_register);
CIV3_NATIVE(cdecl, civ3::engine::text_indexes_destruct, text_indexes_destruct);

CIV3_NATIVE(thiscall, civ3::engine::string_pool_construct, string_pool_construct);
CIV3_NATIVE(thiscall, civ3::engine::string_pool_destruct, string_pool_destruct);
CIV3_NATIVE(thiscall, civ3::engine::string_pool_delete, string_pool_delete);
CIV3_NATIVE(thiscall, civ3::engine::string_pool_clear, string_pool_clear);
CIV3_NATIVE(thiscall, civ3::engine::string_pool_reset, string_pool_reset);
CIV3_NATIVE(thiscall, civ3::engine::string_pool_add, string_pool_add);
CIV3_NATIVE(thiscall, civ3::engine::text_buffer_check_ptr, text_buffer_check_ptr);
CIV3_NATIVE(cdecl, civ3::engine::text_buffer_init, text_buffer_init);
CIV3_NATIVE(cdecl, civ3::engine::text_buffer_construct, text_buffer_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_buffer_register, text_buffer_register);
CIV3_NATIVE(cdecl, civ3::engine::text_buffer_destruct, text_buffer_destruct);

CIV3_NATIVE(cdecl, civ3::engine::text_labels_free, text_labels_free);
CIV3_NATIVE(cdecl, civ3::engine::labels_load, labels_load);
CIV3_NATIVE(cdecl, civ3::engine::script_keyword, script_keyword);
