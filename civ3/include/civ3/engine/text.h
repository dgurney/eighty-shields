#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/by_value.h"
#include "civ3/engine/files.h"
#include "civ3/engine/pcx.h"

namespace civ3 {
struct NameList;
struct PictureItem;
struct PictureList;
}

namespace civ3::engine {

uint32_t fonts_initialize(civ3::DrawingFont* font);
void fonts_shutdown();
uint32_t font_global_initialize();
DrawingFont* font_global_construct();
uint32_t font_global_register();
void font_global_destruct();

} // namespace civ3::engine

namespace civ3::engine {

const char* text_scan_draw_boundary(const char* text, uint32_t* left);
const char* text_scan_link_boundary(const char* text, uint32_t* left);
const char* text_scan_dropdown_boundary(const char* text, uint32_t* left);
} // namespace civ3::engine

namespace civ3::engine {


char* text_read_line_pooled();
char* text_read_field();
char* text_read_field_pooled();
uint32_t text_read_number();
uint32_t text_read_bits();

int32_t text_reader_global_init();
TextReader* text_reader_global_construct();
int32_t text_reader_global_register();
void text_reader_global_destruct();
char* prefs_value_init();
char* prefs_value2_init();

int32_t text_index_find(const char* name, const char* key);
int32_t text_indexes_init();
uint32_t text_indexes_construct();
int32_t text_indexes_register();
void text_indexes_destruct();

int32_t text_buffer_init();
StringPool* text_buffer_construct();
int32_t text_buffer_register();
void text_buffer_destruct();
// Whether the text buffer holds the labels: its `filled`, and false while
// the buffer is not constructed. The scenario's static constructor resets
// its flavours, which ask this, before the start-up constructs the buffer,
// where the original reads the buffer's zero-filled storage; its exit
// destructor does after the exit has destroyed the buffer, which the
// engine's shutdown has cleared (filled 0) before.
bool text_buffer_filled();

void text_labels_free();
bool labels_load();
int32_t script_keyword(char** cursor);

} // namespace civ3::engine

namespace civ3::engine {

char* text_change_case(char* text, int32_t how);
char* text_spread(char* text, uint32_t unused, uint8_t fill, uint32_t gap);
uint32_t sort_by_values(int32_t count, uint32_t* indices, int32_t* values, bool descending);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t text_sprites_load();
uint32_t text_sprites_release();

} // namespace civ3::engine
