#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/engine/files.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/name_list.h"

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

namespace civ3::engine {

gaddr<const char> text_scan_draw_boundary(gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_link_boundary(gaddr<const char> text, gaddr<uint32_t> left);
gaddr<const char> text_scan_dropdown_boundary(gaddr<const char> text, gaddr<uint32_t> left);
uint32_t surface_baseline_height(Surface self);
uint32_t surface_line_height(Surface self);
uint32_t surface_draw_text(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_centered(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_centered_at(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_in_width(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_right_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_at(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_left_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_centered_in(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_text_area_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_centered_at_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_width_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length);
uint32_t surface_draw_text_right_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length);
uint32_t surface_draw_text_right_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
uint32_t surface_draw_text_lines(Surface self, DrawingFont font, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect);
} // namespace civ3::engine

namespace civ3::engine {

void text_field_set_focus(Form, uint32_t has_focus);
void text_field_focus_next(Form);
TextFieldGroup text_field_delete(Form, uint32_t flags);
TextFieldGroup text_field_surface_delete(Surface, uint32_t flags);
TextFieldGroup text_field_button_delete(ListBoxBase, uint32_t flags);
void text_field_paint_thunk(Form);
void text_field_button_paint_thunk(ListBoxBase);
void text_field_set_focus_thunk(Form, uint32_t has_focus);
void text_field_focus_next_thunk(Form);
uint32_t text_field_make_thunk(ListBoxBase, Window parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::engine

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

namespace civ3::engine {

uint32_t surface_end_text_measure(civ3::Surface surface);
uint32_t surface_end_text_flow(civ3::Surface surface);

uint32_t surface_draw_text_in(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length);
uint32_t surface_draw_text_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length);
uint32_t surface_draw_wrapped_text(Surface self, gaddr<const char> text, Clip rect, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
uint32_t surface_draw_wrapped_at(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_draw_text_fit_in_rect(Surface self, gaddr<const char> text, Clip rect);
uint32_t surface_draw_wrapped_right(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_begin_text_measure(Surface self, gaddr<const char> text, int32_t width);
uint32_t surface_append_text_measure(Surface self, gaddr<const char> text);
uint32_t surface_begin_text_flow(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t width);
uint32_t surface_append_text_flow(Surface self, gaddr<const char> text);
uint32_t surface_draw_paragraphs(Surface self, NameList list, uint32_t x, int32_t y, uint32_t width, uint32_t flags);
uint32_t surface_add_dropdown_spot(Surface self, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height);
} // namespace civ3::engine

namespace civ3::engine {

gaddr<char> text_change_case(gaddr<char> text, int32_t how);
gaddr<char> text_spread(gaddr<char> text, uint32_t unused, uint8_t fill, uint32_t gap);
uint32_t sort_by_values(int32_t count, gaddr<uint32_t> indices, gaddr<int32_t> values, bool descending);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t text_list_fill_item(civ3::NameList list, civ3::PictureItem item);

uint32_t text_list_free_item(civ3::NameList list, civ3::PictureItem item);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t surface_text_width(Surface self, gaddr<const char> text);
uint32_t surface_text_width_n(Surface self, gaddr<const char> text, uint32_t length);
gaddr<const char> surface_wrap_text(Surface self, gaddr<const char> text, gaddr<int32_t> available, uint32_t length);
uint32_t surface_wrap(Surface self, gaddr<const char> text, int32_t width, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
} // namespace civ3::engine

namespace civ3::engine {

uint32_t surface_draw_plain_text(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t length);
uint32_t surface_render_text_run(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t length);
} // namespace civ3::engine

namespace civ3::engine {

CIV3_GLOBAL(text_sprites, text_sprites, embed<Sprite>[3]);

uint32_t text_sprites_load();
uint32_t text_sprites_release();

} // namespace civ3::engine
