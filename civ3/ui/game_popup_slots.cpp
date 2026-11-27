// The game popup's vtable slots (civ3/include/civ3/ui/popup.h's
// GamePopup), which the six game popup classes' vtables share: its script
// with the right-click menu closed, its directives ("advisor", "map_center"
// and the rest at the start of a script's line), its Civilopedia links, its
// answer, the mouse's cursor over its choices, its style and its poll; and
// the notice popup's own (screen_statics.cpp makes it), a game popup with a
// timer: its destructor, deleting destructors and timer's slots.

#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/game/player.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/poll.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/session.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/native/popup_setters.h"

#include <algorithm>
#include <string>

namespace civ3 {
namespace {

constexpr int32_t hand_cursor = 0x7f89, arrow_cursor = 0x7f00;
CIV3_GLOBAL(current_modal_window, modal_window, gaddr<Window>);
CIV3_GLOBAL(notice, notice_popup, NoticePopup);
CIV3_GLOBAL(advice_value, advice_value, int32_t);
CIV3_GLOBAL(portrait_sprites, advisor_sprites, embed<Sprite>[96]);

// The advisor's head put away: its window closed (its slot 8), the cursor
// redrawn, the popup's focus and its advisor gone.
void hide_head(GamePopup self) {
	const Form head = self.head();
	head.window().close();
	engine::form_reset(head);
	self.popup().form().window().companion() = 0;
	self.with_advisor() = 0;
	net::net_globals::keep_cursor() = 1;
}

// A link of the popup's text to the Civilopedia: the head put away and the
// entry shown with no popup running.
template <auto show, class Key>
uint32_t open_civilopedia(GamePopup self, Key key) {
	if (self.with_advisor()) hide_head(self);
	net::net_globals::popup_running().set(0);
	show(the_civilopedia(), key, 1);
	net::net_globals::popup_running().set(self.popup().ptr());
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
CIV3_STRING(str_directive_advisor, "advisor ");
CIV3_STRING(str_directive_civ, "civ ");
CIV3_STRING(str_directive_power, "power ");
CIV3_STRING(str_directive_mood, "mood ");
CIV3_STRING(str_directive_random, "random ");
CIV3_STRING(str_directive_popup_center, "popup_center");
CIV3_STRING(str_directive_map_center, "map_center ");
CIV3_STRING(str_directive_timer, "timer ");
CIV3_GLOBAL_INIT(directive_names, directive_texts, gaddr<const char>[count],
                 {str_directive_advisor.ptr(), str_directive_civ.ptr(), str_directive_power.ptr(),
                  str_directive_mood.ptr(), str_directive_random.ptr(), str_directive_popup_center.ptr(),
                  str_directive_map_center.ptr(), str_directive_timer.ptr()});

int32_t directive(gaddr<char>& text) {
	int32_t found = none;
	for (int32_t i = 0; i < count && found == none; ++i) {
		const Bytes name(directive_names()[i].get());
		const uint32_t length = static_cast<uint32_t>(name.str().size());
		if (!crt::starts_ignoring_case(text, name.ptr().as<const char>(), length)) continue;
		found = i;
		text = (Bytes(text) + length).ptr<char>();
		engine::string_trim(text);
	}
	return found;
}

} // namespace
} // namespace civ3

using namespace civ3;
using namespace civ3::ui;

// The script read, with the right-click menu put away first unless the
// flags have Popup::not_now.
uint32_t civ3::ui::game_popup_read_script(GamePopup self, gaddr<const char> path, gaddr<const char> key, int32_t choice, gaddr<const char> text, uint32_t flags, gaddr<Window> frame) {
	const Window menu = net::screens::right_click_menu().window();
	if (!(flags & Popup::not_now) && engine::window_shown(menu)) window_dismiss(menu);
	return popup_read_script(self.popup(), path, key, choice, text, flags, frame);
}
uint32_t civ3::ui::game_popup_open_civilopedia(GamePopup self, int32_t, gaddr<const char> key) {
	return open_civilopedia<civilopedia_open>(self, key);
}
uint32_t civ3::ui::game_popup_show_civilopedia_entry(GamePopup self, int32_t, int32_t entry) {
	return open_civilopedia<civilopedia_show_entry>(self, entry);
}
// An answer: Cancel's sound for -2, OK's for -1, the popup's answer, and the
// head put away, but for a -2 of a popup without a Cancel button (the flags'
// Popup::cancel) whose answer was taken.
void civ3::ui::game_popup_answer(const civ3::GamePopup self, const int32_t answer) {
	if (answer == -2) game::play_sound_effect(1);
	else if (answer == -1) game::play_sound_effect(0);
	popup_answer(self.popup(), answer);
	if (self.with_advisor() &&
	    (answer != -2 || (self.popup().flags() & Popup::cancel) || static_cast<int32_t>(self.popup().choices_storage().kind().get()) == -1))
		hide_head(self);
	return;
}
// The popup closed with its head, where its flags have both not_now and
// no_ok.
void civ3::ui::game_popup_close_with_head(const civ3::GamePopup self, uint32_t, uint32_t) {
	constexpr uint32_t both = Popup::not_now | Popup::no_ok;
	if (self.with_advisor() && (self.popup().flags() & both) == both) {
		hide_head(self);
		self.popup().form().window().close();
	}
	return;
}
// The mouse at (x, y): the hand over a button, or over a link of the text
// (whose kind the regions' lookup leaves in the y argument's slot), with
// its sound where it was not already shown; the arrow back elsewhere.
void civ3::ui::game_popup_mouse_move(GamePopup self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> kind_slot_storage = static_cast<uint32_t>(y);
	const Local<uint32_t> kind_slot = civ3::local_view<uint32_t>(kind_slot_storage);
	const bool over =
		civ3::ui::region_map_at(self.popup().form().surface().link_spots(), x, y, nullptr, nullptr) != -1 ||
		(civ3::ui::region_map_at(self.popup().form().surface().dropdown_spots(), x, y, nullptr, kind_slot.ptr()) != -1 &&
		 kind_slot.get() == 1);
	const Window w = self.popup().form().window();
	const bool hand = !w.cursor_214().get() && !w.cursor_image() && w.system_cursor() == hand_cursor;
	if (over) {
		if (hand) return;
		if (engine::feedback_on()) engine::feedback_play(source_literals::str_mouseoverleft.ptr());
		engine::window_set_cursor(w, hand_cursor);
	} else if (hand) {
		engine::window_set_cursor(w, arrow_cursor);
	}
}
// The title's drawer (the form's hook at 0x56c, background_hook, which the
// style sets and form_draw_frame_parts calls with the window's title and
// its frame's top surface for a titled window): the title, as long as it
// is, at the surface's bottom less 12. Nothing calls it: an unowned popup with
// a script title is titled, but the original installs this hook only at
// 0x0049f446, after popup_reset's window_reset has cleared the child bit and
// freed the frame surfaces. The child bit is set again only in window_create,
// whose form_reset first overwrites the hook at +0x56c with [0xcac324]
// (0x0060200f), so form_draw_frame_parts stops at 0x00602b39/0x00602b40 or
// 0x00602be2 before calling it.
uint32_t civ3::ui::game_popup_draw_title(gaddr<Form>, gaddr<const char> text, Surface surface) {
	const JglSurface drawing = drawing_surface(surface);
	const int32_t height = drawing ? drawing.height() : 0;
	if (!text) return 0u;
	return engine::surface_draw_text_at(surface, DrawingFont(0), text, 0, static_cast<uint32_t>(height - 12), static_cast<int32_t>(Bytes(text).str().size()));
}
// The popup's style: of its window 1, the radio buttons' sprites for its
// choices, the surface's text style, the choices' two colours (of the
// screen's pixel format), not centred, and its choices' text drawer.
uint32_t civ3::ui::game_popup_reset_style(const civ3::GamePopup self) {
	const Popup popup = self.popup();
	popup.style() = 1;
	const Array sprites = radio_button_sprites();
	popup_set_choices_radio_sprites(popup, sprites[0], sprites[2], sprites[1]);
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	engine::surface_set_style0(popup.form().surface(), 0x80000000u, 0xffffffffu, 2, 2);
	popup_set_choices_word_14e0(popup, 0x80005960u);
	const uint32_t result = popup_set_choices_word_14e4(popup, 0x800001d7u);
	self.centred() = 0;
	popup.form().background_hook() = code_of<&game_popup_draw_title>();
	return result;
}
// The poll: the modal window registered where this one is it and shown;
// then, outside a network game's session, the shown one of the network's
// session, GameSpy and lobby screens polled, else the network's messages;
// then whether no popup is shown (its result).
uint32_t civ3::ui::game_popup_poll(GamePopup self) {
	const Window modal(current_modal_window().get());
	if (civ3::same_place(modal, self.popup().form().window()) && engine::window_shown(modal))
		engine::window_register(modal);
	if (the_mp_object().running()) {
		net::poll();
	} else {
		const net::MpSession session = net::the_mp_session();
		const MpLobby lobby = the_mp_lobby();
		if (engine::window_shown(session.as<Window>())) {
			net::session_poll(session);
		} else if (!engine::window_shown(the_gamespy_staging().form().window()) &&
		           engine::window_shown(lobby.form().window())) {
			mp_lobby_poll(lobby);
		}
	}
	return popup_none_shown(self.popup());
}
// The head's window closed (its slot 8), where it has one.
uint32_t civ3::ui::game_popup_close_head(const civ3::GamePopup self) {
	return self.with_advisor() ? self.head().window().close() : 0u;
}
void civ3::ui::game_popup_hide_head(const civ3::GamePopup self) {
	if (self.with_advisor()) hide_head(self);
	return;
}
// The text's lower bound uses the surface's width and the first OK
// button sprite's width (0x0049f570 reads the sprite field at 0x18).
void civ3::ui::game_popup_text_limit(GamePopup self, gaddr<int32_t> out, uint32_t, uint32_t) {
	const Popup popup = self.popup();
	const Sprite image(popup.ok_pictures()[0].get());
	if (image && !(popup.flags() & Popup::no_ok)) {
		const JglSurface drawing = drawing_surface(popup.form().surface());
		const int32_t width = drawing ? drawing.width() : 0;
		Bytes(out).at<int32_t>(0) = width - image.width() * 3;
	}
}
// The head's window opened (its slot 4, with 0), where it has one.
uint32_t civ3::ui::game_popup_show_head(const civ3::GamePopup self) {
	return self.with_advisor() ? self.head().window().open(0) : 0u;
}
// The popup placed beside its head, where the head is shown: right of the
// head's rect by the popup's width, level with its bottom.
uint32_t civ3::ui::game_popup_place_beside_head(const civ3::GamePopup self) {
	const Form head = self.head();
	const Window window = head.window();
	if (!self.with_advisor() || !(window.style() & Window::open_style)) return 0u;
	const int32_t left = window.area_left();
	const int32_t bottom = window.area_bottom();
	const JglSurface drawing = drawing_surface(head.surface());
	const int32_t width = drawing ? drawing.width() : 0;
	return popup_set_position(self.popup(), width - self.popup().width() + left, bottom);
}
// The directive that a line of a script starts with (cdecl, the line's
// pointer, which it moves past the directive): its index, or -1.
int32_t civ3::ui::script_line_condition(gaddr<gaddr<char>> line) {
	const Ptr<Field<int8_t>> cursor = Bytes(line).at<gaddr<int8_t>>(0);
	gaddr<char> text = cursor.get().as<char>();
	const int32_t found = directive(text);
	if (found != none) cursor.set(text.as<int8_t>());
	return found;
}
// script_line_skip(line): whether a line of the advisors' scripts is a
// directive's, which their words skip: none for a line of none; for
// "advisor" (moved past it, in the argument's slot), the advisor and mood
// it names evaluated into the frame, and the mood the advice's value.
uint32_t civ3::ui::script_line_skip(gaddr<char> text) {

	gaddr<int8_t> next = text.as<int8_t>();
	const Ptr<Field<int8_t>> line = deref(pointer_from_host<gaddr<int8_t>>(&next));
	const int32_t found = script_line_condition(line.ptr().as<gaddr<char>>());
	if (found == none) return 0;
	if (found != advisor) return 1;
	civ3::storage_t<int32_t> selected_storage{};
	const Local<int32_t> selected = civ3::local_view<int32_t>(selected_storage);
	civ3::storage_t<int32_t> mood_storage{};
	const Local<int32_t> mood = civ3::local_view<int32_t>(mood_storage);
	advisors_evaluate(the_advisors(), line.get().as<char>(), selected.ptr(), mood.ptr());
	advice_value() = mood.get();
	return 1;
}
// A directive at the start of the script's line: "advisor", its advisor and
// mood and the popup's title, and its head made beside the text; "civ",
// "power", "mood", "random" and "timer", nothing here; "popup_center", the
// popup centred; "map_center", the map centred on a city. 0 for a line of
// none, else 1.
uint32_t civ3::ui::game_popup_read_directive(GamePopup self, gaddr<char> text) {
	switch (directive(text)) {
	case none: return 0;
	case advisor: break;
	case popup_center: self.centred() = 1; return 1;
	case map_center: game_popup_center_on_city(self, text.as<const char>()); return 1;
	default: return 1;
	}
	// The head's rect, a local whose address the window's set-up takes, in
	// the original's frame, and the calls below it.

	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const AdvisorsForm advisors = the_advisors();
	advisors_evaluate(advisors, text, self.advisor().ptr(), self.mood().ptr());
	const int32_t who = self.advisor();
	const auto name = [&](int32_t k) { return std::string(civ3::bytes_of(advisors.tab_names()[k]).str()); };
	std::string title;
	if (snippet_state::language() == 4) {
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
	civ3::storage_t<char[title_room]> title_text_storage{};
	const Text<title_room> title_text = civ3::local_view<char[title_room]>(title_text_storage);
	const size_t letters = std::min(title.size(), title_room - size_t{1});
	civ3::bytes_of(title_text).copy(title.data(), letters);
	title_text.bytes()[letters] = 0;
	popup_set_title(self.popup(), title_text.ptr().as<const char>());
	if (who != GamePopup::no_advisor) {
		const MainScreen screen = the_main_screen();
		const int32_t era = the_players()[screen.screen_player()].era();
		const Sprite sprite = portrait_sprites()[(era + who * 4) * 4 + self.mood()];
		const Form head = self.head();
		constexpr int32_t head_left = 0x352;
		rect.left() = head_left;
		rect.top() = 0;
		rect.right() = sprite.width() + head_left;
		rect.bottom() = sprite.height().get();
		engine::window_set_rect(head, rect, nullptr, 0x1000800, Window(0), Window(0), engine::WindowFrameMetrics(0));
		self.popup().form().window().companion() = head.window();
		// The head uses the main interface's transparent colour.
		const JglSurface drawing = drawing_surface(the_main_gui().form().surface());
		const uint32_t clear = drawing ? drawing.colour_key() : 0xffu;
		engine::form_clear(head, clear);
	}
	self.with_advisor() = 1;
	return 1;
}

// The notice popup (notice_popup): the address of the one there is.
NoticePopup civ3::ui::the_notice_popup() {
	return notice();
}
void civ3::ui::notice_popup_destruct(NoticePopup self) {
	engine::timer_destruct(self.timer());
	destruct_game_popup<popup_destruct_inlines>(self.popup());
}
NoticePopup civ3::ui::notice_popup_delete(NoticePopup self, uint32_t flags) {
	notice_popup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}
NoticePopup civ3::ui::notice_popup_surface_delete(Surface self, uint32_t flags) {
	return notice_popup_delete(NoticePopup::from_surface(self), flags);
}
void civ3::ui::notice_popup_closed(NoticePopup self) {
	engine::timer_reset(self.timer());
	self.flags() &= uint8_t{0xfe};
	if (self.popup().with_advisor()) hide_head(self.popup());
}
uint32_t civ3::ui::notice_popup_close_head(NoticePopup self) {
	const uint32_t result = engine::timer_stop(self.timer());
	const GamePopup popup = self.popup();
	return popup.with_advisor() ? popup.head().window().close() : result;
}
