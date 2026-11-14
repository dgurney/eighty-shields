// The game popup's vtable slots (civ3/include/civ3/ui/popup.h's
// GamePopup), which the six game popup classes' vtables share: its script
// with the right-click menu closed, its directives ("advisor", "map_center"
// and the rest at the start of a script's line), its Civilopedia links, its
// answer, the mouse's cursor over its choices, its style and its poll; and
// the notice popup's own (screen_statics.cpp makes it), a game popup with a
// timer: its destructor, deleting destructors and timer's slots.

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"
#include "civ3/game/mp_object.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"

#include <algorithm>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(popup_read_script);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_register);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(popup_answer);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(popup_set_choices_words);
CIV3_HAND_WRITTEN(popup_set_choices_word_14e0);
CIV3_HAND_WRITTEN(popup_set_choices_word_14e4);
CIV3_HAND_WRITTEN(popup_none_shown);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(string_trim);
CIV3_RECOMPILED(_strnicmp);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(game_popup_center_on_city);
CIV3_HAND_WRITTEN(notice_popup_destruct);
CIV3_HAND_WRITTEN(notice_popup_delete);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(advisors_evaluate);
CIV3_RECOMPILED(mp_session_poll);
CIV3_RECOMPILED(gamespy_poll);
CIV3_RECOMPILED(mp_lobby_poll);
CIV3_RECOMPILED(mp_poll);

namespace {

using civ3::GamePopup;
using civ3::Popup;
namespace g = civ3::globals;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

// The popup's fields that popup.h does not name.
constexpr uint32_t focus_at = 0x12c;         // the window that holds the focus, the head while shown
constexpr uint32_t buttons_at = 0x328;       // its buttons' regions
constexpr uint32_t links_at = 0x4c8;         // its links' regions
constexpr uint32_t pressed_at = 0x208, held_at = 0x214, cursor_at = 0x218;
constexpr uint32_t text_rows_at = 0x2090;    // the text's rows, whose line height is at +0x18
constexpr uint32_t choice_text_hook_at = 0x56c;
constexpr uint32_t answered_at = 0x166c;
constexpr uint32_t head_shown_at = 0x21d8;   // the head's window's flags
constexpr uint32_t head_rect_at = 0x22e4;    // its rect: left, top, right, bottom
constexpr uint32_t head_surface_jgl_at = 0x23b0;
// The cursors: the hand over a button or link, and the arrow.
constexpr uint32_t hand_cursor = 0x7f89, arrow_cursor = 0x7f00;
// The popup's flags (popup.h's Popup::flags) that its slots test.
constexpr uint32_t keeps_advisor = 0x40, no_right_click_close = 0x4000, closes_with_head = 0x14000,
                   no_text_rows = 0x10000;

// The advisor's head put away: its window closed (its slot 8), the cursor
// redrawn, the popup's focus and its advisor gone.
void hide_head(rc::Cpu& c, GamePopup self) {
	const uint32_t head = self.addr + GamePopup::head_at;
	civ3::call_virtual(c, head, 8);
	civ3::call_method(c, civ3_form_reset, head);
	wr(c, self.addr + focus_at, 0);
	self.with_advisor() = 0;
	rc::wr8(c.mem, g::keep_cursor, 1);
}

// A link of the popup's text to the Civilopedia: the head put away and the
// entry shown with no popup running.
template <auto show>
uint32_t open_civilopedia(rc::Cpu& c, uint32_t key) {
	const GamePopup self(c, c.ecx);
	if (self.with_advisor()) hide_head(c, self);
	wr(c, g::popup_running, 0);
	civ3::direct<show>(c, civ3::Civilopedia(c, g::civilopedia), key, 1);
	wr(c, g::popup_running, self.addr);
	return 0;
}

// The directives a line of a popup's script may start with, in the
// script's order, their texts at directive_texts.
enum Directive : int32_t {
	none = -1,
	advisor,
	civ,
	power,
	mood,
	random,
	popup_center,
	map_center,
	timer,
	count
};

// The directive at the text (`*text`), compared without case (the game's
// _strnicmp), which then points past it and its spaces, or none.
int32_t directive(rc::Cpu& c, uint32_t& text) {
	int32_t found = none;
	for (int32_t i = 0; i < count && found == none; ++i) {
		const uint32_t name = rd(c, g::directive_texts + 4 * u32(i));
		const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, name)));
		if (civ3::call(c, civ3__strnicmp, {text, name, n})) continue;
		found = i;
		text += n;
		civ3::call(c, civ3_string_trim, {text});
	}
	return found;
}

} // namespace

// The script read, with the right-click menu put away first unless the
// flags keep it.
CIV3_THISCALL(game_popup_read_script, 6) {
	const uint32_t self = c.ecx;
	if (!(A(4) & no_right_click_close) && civ3::call_method(c, civ3_window_shown, g::right_click_menu))
		civ3::direct<civ3::ui::window_dismiss>(c, civ3::Window(c, g::right_click_menu));
	return civ3::call_method(c, civ3_popup_read_script, self, {A(0), A(1), A(2), A(3), A(4), A(5)});
}

CIV3_THISCALL(game_popup_open_civilopedia, 2) { return open_civilopedia<civ3::ui::civilopedia_open>(c, A(1)); }
CIV3_THISCALL(game_popup_show_civilopedia_entry, 2) { return open_civilopedia<civ3::ui::civilopedia_show_entry>(c, A(1)); }

// An answer: Cancel's sound for -2, OK's for -1, the popup's answer, and the
// head put away, but for a Cancel that keeps it (the flags' keeps_advisor
// clear and an answer taken).
CIV3_THISCALL(game_popup_answer, 1) {
	const GamePopup self(c, c.ecx);
	const int32_t answer = static_cast<int32_t>(A(0));
	if (answer == -2) civ3::call(c, civ3_play_sound_effect, {1});
	else if (answer == -1) civ3::call(c, civ3_play_sound_effect, {0});
	civ3::call_method(c, civ3_popup_answer, self.addr, {u32(answer)});
	if (self.with_advisor() &&
	    (answer != -2 || (Popup(c, self.addr).flags() & keeps_advisor) || static_cast<int32_t>(rd(c, self.addr + answered_at)) == -1))
		hide_head(c, self);
	return c.eax;
}

// The popup closed with its head, where its flags ask for both.
CIV3_THISCALL(game_popup_close_with_head, 2) {
	const GamePopup self(c, c.ecx);
	if (self.with_advisor() && (Popup(c, self.addr).flags() & closes_with_head) == closes_with_head) {
		hide_head(c, self);
		civ3::call_virtual(c, self.addr, 8);
	}
	return c.eax;
}

// The mouse at (x, y): the hand over a button, or over a link of the text
// (whose kind the regions' lookup leaves in the y argument's slot), with
// its sound where it was not already shown; the arrow back elsewhere.
CIV3_THISCALL(game_popup_mouse_move, 2) {
	const uint32_t self = c.ecx;
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	const uint32_t kind_slot = c.esp + 8;
	const bool over =
		civ3::direct<civ3::ui::region_map_at>(c, civ3::RegionMap(c, self + buttons_at), x, y, 0, civ3::gaddr<uint32_t>(0)) != -1 ||
		(civ3::direct<civ3::ui::region_map_at>(c, civ3::RegionMap(c, self + links_at), x, y, 0, civ3::gaddr<uint32_t>(kind_slot)) != -1 &&
		 rd(c, kind_slot) == 1);
	const bool hand = !rd(c, self + held_at) && !rd(c, self + pressed_at) && rd(c, self + cursor_at) == hand_cursor;
	if (over) {
		if (hand) return c.eax;
		if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {g::str_mouseoverleft});
		civ3::call_method(c, civ3_window_set_cursor, self, {hand_cursor});
	} else if (hand) {
		civ3::call_method(c, civ3_window_set_cursor, self, {arrow_cursor});
	}
	return c.eax;
}

// The choices' text drawer (the hook at 0x56c that the style sets): the
// text, as long as it is, at the surface's bottom less 12.
CIV3_CDECL(game_popup_draw_choice_text) {
	const uint32_t text = A(1), surface = A(2);
	const uint32_t jgl = rd(c, surface + 4);
	const int32_t height = jgl ? static_cast<int32_t>(civ3::call_virtual(c, jgl, civ3::jgl_surface::height)) : 0;
	if (text)
		civ3::call_method(c, civ3_surface_draw_text_at, surface,
		                  {0, text, 0, u32(height - 12), static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)))});
	return c.eax;
}

// The popup's style: of its window 1, the radio buttons' sprites for its
// choices, the surface's text style, the choices' two colours (of the
// screen's pixel format), not centred, and its choices' text drawer.
CIV3_THISCALL(game_popup_reset_style, 0) {
	const GamePopup self(c, c.ecx);
	const Popup popup(c, self.addr);
	popup.style() = 1;
	const uint32_t sprites = g::radio_button_sprites;
	civ3::call_method(c, civ3_popup_set_choices_words, self.addr, {sprites, sprites + 0x58, sprites + 0x2c});
	const uint32_t jgl = rd(c, g::jgl);
	civ3::call_virtual(c, jgl, civ3::jgl_object::is_rgb565);
	civ3::call_method(c, civ3_surface_set_style0, self.addr + 0x274, {0x80000000u, 0xffffffffu, 2, 2});
	const bool rgb565 = civ3::call_virtual(c, rd(c, g::jgl), civ3::jgl_object::is_rgb565) == 1;
	civ3::call_method(c, civ3_popup_set_choices_word_14e0, self.addr, {rgb565 ? 0x8000b2e0u : 0x80005960u});
	const bool rgb565_again = civ3::call_virtual(c, rd(c, g::jgl), civ3::jgl_object::is_rgb565) == 1;
	civ3::call_method(c, civ3_popup_set_choices_word_14e4, self.addr, {rgb565_again ? 0x80000397u : 0x800001d7u});
	self.centred() = 0;
	wr(c, self.addr + choice_text_hook_at, civ3::entries::game_popup_draw_choice_text);
	return c.eax;
}

// The poll: the modal window registered where this one is it and shown;
// then, outside a network game's session, the shown one of the network's
// session, GameSpy and lobby screens polled, else the network's messages;
// then whether no popup is shown (its result).
CIV3_THISCALL(game_popup_poll, 0) {
	const uint32_t self = c.ecx;
	const uint32_t modal = rd(c, g::modal_window);
	if (modal == self && civ3::call_method(c, civ3_window_shown, modal))
		civ3::call_method(c, civ3_window_register, rd(c, g::modal_window));
	if (!rc::rd8(c.mem, g::mp_object + civ3::MpObject::session_flag_at)) {
		if (civ3::call_method(c, civ3_window_shown, g::mp_session)) civ3::call_method(c, civ3_mp_session_poll, g::mp_session);
		else if (civ3::call_method(c, civ3_window_shown, g::gamespy)) civ3::call_method(c, civ3_gamespy_poll, g::gamespy);
		else if (civ3::call_method(c, civ3_window_shown, g::mp_lobby)) civ3::call_method(c, civ3_mp_lobby_poll, g::mp_lobby);
	} else {
		civ3::call(c, civ3_mp_poll);
	}
	return civ3::call_method(c, civ3_popup_none_shown, self);
}

// The head's window closed (its slot 8), where it has one.
CIV3_THISCALL(game_popup_close_head, 0) {
	const GamePopup self(c, c.ecx);
	return self.with_advisor() ? civ3::call_virtual(c, self.addr + GamePopup::head_at, 8) : c.eax;
}

CIV3_THISCALL(game_popup_hide_head, 0) {
	const GamePopup self(c, c.ecx);
	if (self.with_advisor()) hide_head(c, self);
	return c.eax;
}

// The text's lowest y (`*out`): the surface's height less three of its
// rows' lines, where it has rows and its flags draw them.
CIV3_THISCALL(game_popup_text_limit, 3) {
	const uint32_t self = c.ecx, rows = rd(c, self + text_rows_at);
	if (rows && !(Popup(c, self).flags() & no_text_rows)) {
		const uint32_t jgl = rd(c, self + 0x278);
		const int32_t height = jgl ? static_cast<int32_t>(civ3::call_virtual(c, jgl, civ3::jgl_surface::width)) : 0;
		wr(c, A(0), u32(height - static_cast<int32_t>(rd(c, rows + 0x18)) * 3));
	}
	return c.eax;
}

// The head's window opened (its slot 4, with 0), where it has one.
CIV3_THISCALL(game_popup_show_head, 0) {
	const GamePopup self(c, c.ecx);
	return self.with_advisor() ? civ3::call_virtual(c, self.addr + GamePopup::head_at, 4, {0}) : c.eax;
}

// The popup placed beside its head, where the head is shown: right of the
// head's rect by the popup's width, level with its bottom.
CIV3_THISCALL(game_popup_place_beside_head, 0) {
	const GamePopup self(c, c.ecx);
	if (!self.with_advisor() || !(rc::rd8(c.mem, self.addr + head_shown_at) & 1)) return c.eax;
	const int32_t left = static_cast<int32_t>(rd(c, self.addr + head_rect_at));
	const uint32_t bottom = rd(c, self.addr + head_rect_at + 0xc);
	const uint32_t jgl = rd(c, self.addr + head_surface_jgl_at);
	const int32_t width = jgl ? static_cast<int32_t>(civ3::call_virtual(c, jgl, civ3::jgl_surface::width)) : 0;
	return civ3::call_method(c, civ3_popup_set_position, self.addr,
	                         {u32(width - Popup(c, self.addr).width() + left), bottom});
}

// The directive that a line of a script starts with (cdecl, the line's
// pointer, which it moves past the directive): its index, or -1.
CIV3_CDECL(script_line_condition) {
	uint32_t text = rd(c, A(0));
	const int32_t found = directive(c, text);
	if (found != none) wr(c, A(0), text);
	return u32(found);
}

// script_line_skip(line): whether a line of the advisors' scripts is a
// directive's, which their words skip: none for a line of none; for
// "advisor" (moved past it, in the argument's slot), the advisor and mood
// it names evaluated into the frame, and the mood the advice's value.
CIV3_STDCALL(script_line_skip, 1) {
	constexpr uint32_t depth = 0xc;
	const auto found = static_cast<int32_t>(civ3::call_at(c, depth, civ3_script_line_condition, {c.esp + 4}));
	if (found == none) return 0;
	if (found != advisor) return 1;
	civ3::method_at(c, depth, civ3_advisors_evaluate, g::advisors, {A(0), c.esp - 4, c.esp - 8});
	wr(c, g::advice_value, rd(c, c.esp - 8));
	return 1;
}

// A directive at the start of the script's line: "advisor", its advisor and
// mood and the popup's title, and its head made beside the text; "civ",
// "power", "mood", "random" and "timer", nothing here; "popup_center", the
// popup centred; "map_center", the map centred on a city. 0 for a line of
// none, else 1.
CIV3_THISCALL(game_popup_read_directive, 1) {
	const GamePopup self(c, c.ecx);
	uint32_t text = A(0);
	switch (directive(c, text)) {
	case none: return 0;
	case advisor: break;
	case popup_center: self.centred() = 1; return 1;
	case map_center: civ3::call_method(c, civ3_game_popup_center_on_city, self.addr, {text}); return 1;
	default: return 1;
	}
	// The head's rect, a local whose address the window's set-up takes, in
	// the original's frame, and the calls below it.
	constexpr uint32_t depth = 0x134;
	const uint32_t rect = c.esp - 0x114;
	civ3::method_at(c, depth, civ3_advisors_evaluate, g::advisors, {text, self.advisor().addr, self.mood().addr});
	const int32_t who = self.advisor();
	const civ3::AdvisorsForm advisors(c, g::advisors);
	const uint32_t names = advisors.tab_names().addr;
	const auto name = [&](int32_t k) { return std::string(civ3::ptr(c, names + 0x104 * u32(k))); };
	std::string title;
	if (static_cast<int32_t>(rd(c, g::language)) == 4) {
		if (who < GamePopup::no_advisor) title += " " + name(GamePopup::no_advisor) + ":  ";
		title += name(who);
	} else {
		title += name(who);
		if (who < GamePopup::no_advisor) title += " " + name(GamePopup::no_advisor);
	}
	// The title, a local of the frame whose address the popup copies from,
	// with room for 0x103 letters below the return address: two names of
	// the labels' 0x104 each can be longer, which the original writes over
	// its return address, and the rewrite cuts (docs/re/departures.md, "An
	// advisor's title past its local").
	constexpr uint32_t title_room = 0x104;
	const uint32_t title_at = c.esp - title_room;
	const size_t letters = std::min<size_t>(title.size(), title_room - 1);
	std::memcpy(civ3::ptr(c, title_at), title.data(), letters);
	rc::wr8(c.mem, title_at + u32(letters), 0);
	civ3::method_at(c, depth, civ3_popup_set_title, self.addr, {title_at});
	if (self.advisor() != GamePopup::no_advisor) {
		const auto era = static_cast<int32_t>(
			rd(c, g::players_era + static_cast<uint32_t>(sizeof(civ3::PlayerLayout)) * rd(c, g::screen_player)));
		const uint32_t sprite = g::advisor_sprites + 0x2c * u32((era + self.advisor() * 4) * 4 + self.mood());
		const uint32_t head = self.addr + GamePopup::head_at;
		wr(c, rect, 0x352);
		wr(c, rect + 4, 0);
		wr(c, rect + 8, rd(c, sprite + 0x18) + 0x352);
		wr(c, rect + 0xc, rd(c, sprite + 0x1c));
		civ3::method_at(c, depth, civ3_window_set_rect, head, {rect, 0, 0x1000800, 0, 0, 0});
		wr(c, self.addr + focus_at, head);
		// The head's background: the colour that the main interface's surface
		// clears with, or 0xff where it has no jgl surface.
		const civ3::MainGui gui(c, g::main_screen + offsetof(civ3::MainScreenLayout, main_gui));
		const uint32_t jgl = gui.form().surface().jgl_surface();
		civ3::method_at(c, depth, civ3_form_clear, head,
		                {jgl ? civ3::virtual_at(c, depth, jgl, civ3::jgl_surface::clear_colour) : 0xffu});
	}
	self.with_advisor() = 1;
	return 1;
}

// The notice popup (notice_popup): the address of the one there is.
CIV3_CDECL(the_notice_popup) {
	(void)c;
	return g::notice_popup;
}

// Its destructor: its timer's, then the game popup's, inlined as the
// original inlines it.
CIV3_THISCALL(notice_popup_destruct, 0) {
	const GamePopup self(c, c.ecx);
	civ3::call_method(c, civ3_timer_destruct, self.addr + civ3::NoticePopup::timer_at);
	civ3::ui::destruct_game_popup<civ3::ui::GamePopupInlines{.choices = civ3::ui::Inline::once,
	                                                         .texts = civ3::ui::Inline::whole,
	                                                         .name_list = civ3::ui::Inline::whole,
	                                                         .cancel_button = civ3::ui::Inline::once,
	                                                         .ok_button = civ3::ui::Inline::once}>(c, 0, self);
	return c.eax;
}

// Its deleting destructor, and its surface part's thunk (0x274 into it).
CIV3_THISCALL(notice_popup_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_notice_popup_destruct, self);
	if (A(0) & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
CIV3_THISCALL(notice_popup_surface_delete, 1) { return civ3::call_method(c, civ3_notice_popup_delete, c.ecx - 0x274, {A(0)}); }

// The notice closed: its timer reset, its flag 1 cleared and its head put
// away.
CIV3_THISCALL(notice_popup_closed, 0) {
	const GamePopup self(c, c.ecx);
	civ3::call_method(c, civ3_timer_reset, self.addr + civ3::NoticePopup::timer_at);
	rc::wr8(c.mem, self.addr + civ3::NoticePopup::flags_at, rc::rd8(c.mem, self.addr + civ3::NoticePopup::flags_at) & 0xfe);
	if (self.with_advisor()) hide_head(c, self);
	return c.eax;
}

// Its timer stopped and its head's window closed, where it has one.
CIV3_THISCALL(notice_popup_close_head, 0) {
	const GamePopup self(c, c.ecx);
	civ3::call_method(c, civ3_timer_stop, self.addr + civ3::NoticePopup::timer_at);
	return self.with_advisor() ? civ3::call_virtual(c, self.addr + GamePopup::head_at, 8) : c.eax;
}
