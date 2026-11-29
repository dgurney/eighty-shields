#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/native.h"

namespace civ3 {

struct NoticePopupLayout {
	embed<GamePopup> popup;
	embed<EngineTimer> timer;
	uint8_t flags;
};
struct NoticePopup : View<NoticePopup, NoticePopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, timer, flags)
	static NoticePopup from_surface(Surface surface) { return civ3::containing<NoticePopup>(surface, Form::surface_at); }
	static constexpr uint32_t timer_at = offsetof(NoticePopupLayout, timer), flags_at = offsetof(NoticePopupLayout, flags);
};

// The units' choices' own popups: a stealth attack's target, a telepad, and
// a transport to board.
CIV3_GLOBAL(stealth_target_popup, stealth_target_popup, GamePopup);
CIV3_GLOBAL(telepad_popup, telepad_popup, GamePopup);
CIV3_GLOBAL(unit_selection_popup, popup, GamePopup);

} // namespace civ3

namespace civ3::ui {

void construct_game_popup(GamePopup self);
void destroy_game_popup(GamePopup self);
void game_popup_destruct(GamePopup self);
void popup_destruct(GamePopup self);

} // namespace civ3::ui

namespace civ3::ui {
GamePopup game_popup_surface_delete(Surface self, uint32_t flags);
GamePopup game_popup_delete(GamePopup self, uint32_t flags);
GamePopup popup_surface_delete(Surface self, uint32_t flags);
GamePopup popup_delete(GamePopup self, uint32_t flags);

GamePopup game_popup_construct(GamePopup self);
uint32_t popup_slot_1ac(uint32_t unused_self, uint32_t unused_arg_0);

} // namespace civ3::ui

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
