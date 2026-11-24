#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {

void game_popup_answer(rc::Cpu& c, civ3::GamePopup self, int32_t answer);
void game_popup_close_with_head(rc::Cpu& c, civ3::GamePopup self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t game_popup_reset_style(rc::Cpu& c, civ3::GamePopup self);
uint32_t game_popup_poll(rc::Cpu& c, GamePopup self);
uint32_t game_popup_close_head(rc::Cpu& c, civ3::GamePopup self);
void game_popup_hide_head(rc::Cpu& c, civ3::GamePopup self);
uint32_t game_popup_show_head(rc::Cpu& c, civ3::GamePopup self);
uint32_t game_popup_place_beside_head(rc::Cpu& c, civ3::GamePopup self);
NoticePopup the_notice_popup(rc::Cpu& c);
void notice_popup_destruct(rc::Cpu& c, NoticePopup self);
void notice_popup_closed(rc::Cpu& c, NoticePopup self);
uint32_t notice_popup_close_head(rc::Cpu& c, NoticePopup self);

uint32_t game_popup_open_civilopedia(rc::Cpu& c, GamePopup self, int32_t category, gaddr<const char> key);
uint32_t game_popup_show_civilopedia_entry(rc::Cpu& c, GamePopup self, int32_t category, int32_t entry);
void game_popup_mouse_move(rc::Cpu& c, GamePopup self, int32_t x, int32_t y);
int32_t script_line_condition(rc::Cpu& c, gaddr<gaddr<char>> line);
NoticePopup notice_popup_delete(rc::Cpu& c, NoticePopup self, uint32_t flags);
NoticePopup notice_popup_surface_delete(rc::Cpu& c, Surface self, uint32_t flags);

uint32_t game_popup_draw_title(rc::Cpu& c, gaddr<Form> form, gaddr<const char> text, Surface surface);
void game_popup_text_limit(rc::Cpu& c, GamePopup self, gaddr<int32_t> out, uint32_t, uint32_t);
uint32_t game_popup_read_directive(rc::Cpu& c, GamePopup self, gaddr<char> text);
uint32_t script_line_skip(rc::Cpu& c, gaddr<char> line);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::game_popup_answer, game_popup_answer);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_close_with_head, game_popup_close_with_head);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_reset_style, game_popup_reset_style);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_poll, game_popup_poll);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_close_head, game_popup_close_head);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_hide_head, game_popup_hide_head);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_show_head, game_popup_show_head);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_place_beside_head, game_popup_place_beside_head);
CIV3_NATIVE(cdecl, civ3::ui::the_notice_popup, the_notice_popup);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_destruct, notice_popup_destruct);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_closed, notice_popup_closed);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_close_head, notice_popup_close_head);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_open_civilopedia, game_popup_open_civilopedia);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_show_civilopedia_entry, game_popup_show_civilopedia_entry);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_mouse_move, game_popup_mouse_move);
CIV3_NATIVE(cdecl, civ3::ui::script_line_condition, script_line_condition);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_delete, notice_popup_delete);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_surface_delete, notice_popup_surface_delete);
CIV3_NATIVE(cdecl, civ3::ui::game_popup_draw_title, game_popup_draw_title);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_text_limit, game_popup_text_limit);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_read_directive, game_popup_read_directive);
CIV3_NATIVE(stdcall, civ3::ui::script_line_skip, script_line_skip);
