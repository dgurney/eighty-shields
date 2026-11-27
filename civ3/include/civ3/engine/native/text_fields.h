#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

TextReader text_reader_construct_sized(TextReader reader, uint32_t size);
uint32_t text_reader_init(TextReader reader, uint32_t size);
uint32_t text_reader_base_destruct(TextReader reader);
TextReader text_reader_delete(TextReader reader, uint32_t flags);
gaddr<char> text_reader_read_field(TextReader reader);
gaddr<char> text_reader_read_line_pooled(TextReader reader);
gaddr<char> text_reader_read_field_pooled(TextReader reader);
uint32_t text_reader_read_number(TextReader reader);
uint32_t text_reader_read_bits(TextReader reader);

gaddr<char> text_read_line_pooled();
gaddr<char> text_read_field();
gaddr<char> text_read_field_pooled();
uint32_t text_read_number();
uint32_t text_read_bits();

int32_t text_reader_global_init();
TextReader text_reader_global_construct();
int32_t text_reader_global_register();
void text_reader_global_destruct();
gaddr<char> prefs_value_init();
gaddr<char> prefs_value2_init();

TextIndex text_index_construct(TextIndex index);
void text_index_destruct(TextIndex index);
TextIndex text_index_delete(TextIndex index, uint32_t flags);
int32_t text_index_lookup(TextIndex index, gaddr<const char> name, gaddr<const char> key);
int32_t text_index_find(gaddr<const char> name, gaddr<const char> key);
int32_t text_indexes_init();
uint32_t text_indexes_construct();
int32_t text_indexes_register();
void text_indexes_destruct();

StringPool string_pool_construct(StringPool pool);
void string_pool_destruct(StringPool pool);
StringPool string_pool_delete(StringPool pool, uint32_t flags);
uint32_t string_pool_clear(StringPool pool);
bool string_pool_reset(StringPool pool, uint32_t size);
gaddr<char> string_pool_add(StringPool pool, gaddr<const char> text);
gaddr<char> text_buffer_check_ptr(StringPool pool, gaddr<const char> text);
int32_t text_buffer_init();
StringPool text_buffer_construct();
int32_t text_buffer_register();
void text_buffer_destruct();

void text_labels_free();
bool labels_load();
int32_t script_keyword(gaddr<gaddr<char>> cursor);

} // namespace civ3::engine

