// The engine's files', timers', fonts' and other objects' classes: each
// class's identity, its original vtable, and the methods called through
// it, each the function its vtable's slot holds.
#include "civ3/engine/arena.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/form.h"
#include "civ3/engine/files.h"
#include "civ3/engine/ini_file.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// text_reader_vtable, 0x00666218
civ3::Vtable civ3::TextReader::class_vtable() const { return CIV3_VTABLE(text_reader_vtable); }

// text_index_vtable, 0x006716e8
civ3::Vtable civ3::TextIndex::class_vtable() const { return CIV3_VTABLE(text_index_vtable); }

// mapped_file_vtable, 0x006724ac
civ3::Vtable civ3::MappedFile::class_vtable() const { return CIV3_VTABLE(mapped_file_vtable); }
uint32_t civ3::MappedFile::delete_file(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::mapped_file_delete, uint32_t>(this, a0); }

// timer_vtable, 0x00671f94
civ3::Vtable civ3::EngineTimer::class_vtable() const { return CIV3_VTABLE(timer_vtable); }

// ini_file_vtable, 0x00666a9c
civ3::Vtable civ3::IniFile::class_vtable() const { return CIV3_VTABLE(ini_file_vtable); }

// file_dialog_vtable, 0x0067268c
civ3::Vtable civ3::FileDialog::class_vtable() const { return CIV3_VTABLE(file_dialog_vtable); }

// line_renderer_vtable, 0x006724b4
civ3::Vtable civ3::LineRenderer::class_vtable() const { return CIV3_VTABLE(line_renderer_vtable); }

// movie_player_vtable, 0x006724c4
civ3::Vtable civ3::MoviePlayer::class_vtable() const { return CIV3_VTABLE(movie_player_vtable); }

// font_vtable, 0x0066c3fc
civ3::Vtable civ3::DrawingFont::class_vtable() const { return CIV3_VTABLE(font_vtable); }
void civ3::DrawingFont::delete_fonts(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::font_delete, void>(this, a0); }

// font_table_vtable, 0x0066d520
civ3::Vtable civ3::DrawingFontTable::class_vtable() const { return CIV3_VTABLE(font_table_vtable); }

// arena_vtable, 0x00670994
civ3::Vtable civ3::Arena::class_vtable() const { return CIV3_VTABLE(arena_vtable); }

// string_pool_vtable, 0x006716fc
civ3::Vtable civ3::StringPool::class_vtable() const { return CIV3_VTABLE(string_pool_vtable); }

// control_list_vtable, 0x00671528
civ3::Vtable civ3::ControlList::class_vtable() const { return CIV3_VTABLE(control_list_vtable); }

// window_jgl_hook_vtable, 0x0067138c
civ3::Vtable civ3::engine::WindowEventSink::class_vtable() const { return CIV3_VTABLE(window_jgl_hook_vtable); }
uint32_t civ3::engine::WindowEventSink::size(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::engine_sink_size, uint32_t>(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::paint(jgl::Rect* a0) { return civ3::engine::engine_sink_paint(this, a0); }
uint32_t civ3::engine::WindowEventSink::hit_test(int32_t a0, int32_t a1) { return civ3::engine::engine_sink_hit_test(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::key(uint32_t a0, uint32_t a1) { return civ3::engine::engine_sink_key(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::character(uint32_t a0) { return civ3::engine::engine_sink_char(this, a0); }
uint32_t civ3::engine::WindowEventSink::mouse_move(int32_t a0, int32_t a1) { return civ3::engine::engine_sink_mouse_move(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::engine::engine_sink_wheel(this, a0, a1, a2); }
uint32_t civ3::engine::WindowEventSink::left_down(uint32_t a0, int32_t a1, int32_t a2) { return civ3::engine::engine_sink_left_down(this, a0, a1, a2); }
uint32_t civ3::engine::WindowEventSink::left_up(int32_t a0, int32_t a1) { return civ3::engine::engine_sink_left_up(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::right_down(uint32_t a0, int32_t a1, int32_t a2) { return civ3::engine::engine_sink_right_down(this, a0, a1, a2); }
uint32_t civ3::engine::WindowEventSink::right_up(int32_t a0, int32_t a1) { return civ3::engine::engine_sink_right_up(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::activate(uint32_t a0, uint32_t a1) { return civ3::engine::engine_sink_activate(this, a0, a1); }
uint32_t civ3::engine::WindowEventSink::timer(void* a0) { return civ3::detail::call_slot<&civ3::engine::engine_sink_timer, uint32_t>(this, a0); }
uint32_t civ3::engine::WindowEventSink::network() { return civ3::detail::call_slot<&civ3::engine::engine_sink_network, uint32_t>(this); }
