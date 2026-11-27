#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {

void game_popup_answer(civ3::GamePopup self, int32_t answer);
void game_popup_close_with_head(civ3::GamePopup self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t game_popup_reset_style(civ3::GamePopup self);
uint32_t game_popup_poll(GamePopup self);
uint32_t game_popup_close_head(civ3::GamePopup self);
void game_popup_hide_head(civ3::GamePopup self);
uint32_t game_popup_show_head(civ3::GamePopup self);
uint32_t game_popup_place_beside_head(civ3::GamePopup self);
NoticePopup the_notice_popup();
void notice_popup_destruct(NoticePopup self);
void notice_popup_closed(NoticePopup self);
uint32_t notice_popup_close_head(NoticePopup self);

uint32_t game_popup_open_civilopedia(GamePopup self, int32_t category, gaddr<const char> key);
uint32_t game_popup_show_civilopedia_entry(GamePopup self, int32_t category, int32_t entry);
void game_popup_mouse_move(GamePopup self, int32_t x, int32_t y);
int32_t script_line_condition(gaddr<gaddr<char>> line);
NoticePopup notice_popup_delete(NoticePopup self, uint32_t flags);
NoticePopup notice_popup_surface_delete(Surface self, uint32_t flags);

uint32_t game_popup_draw_title(gaddr<Form> form, gaddr<const char> text, Surface surface);
void game_popup_text_limit(GamePopup self, gaddr<int32_t> out, uint32_t, uint32_t);
uint32_t game_popup_read_directive(GamePopup self, gaddr<char> text);
uint32_t script_line_skip(gaddr<char> line);

} // namespace civ3::ui

