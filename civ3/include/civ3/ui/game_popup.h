// A game popup that the game's code makes on its stack (GamePopup,
// civ3/include/civ3/ui/popup.h), as its originals construct and destroy it
// inline wherever they make one, the destructor in a few ways
// (GamePopupInlines), which hand-written code follows as each original does.
// Their calls go `depth` below the caller's esp, under their frames.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/native/popup_choices_life.h"

namespace civ3 {

// The notice popup (notice_popup), a game popup with a timer that closes it
// and a byte of flags after it.
struct NoticePopupLayout {
	embed<GamePopup> popup;
	embed<EngineTimer> timer;
	uint8_t flags;
};
static_assert(offsetof(NoticePopupLayout, timer) == 0x26b4);
static_assert(offsetof(NoticePopupLayout, flags) == 0x26e4);

struct NoticePopup : View<NoticePopup, NoticePopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, timer, flags)
	static NoticePopup from_surface(Surface surface) { return {surface.mem, surface.addr - Form::surface_at}; }
	static constexpr uint32_t timer_at = offsetof(NoticePopupLayout, timer), flags_at = offsetof(NoticePopupLayout, flags);
};

} // namespace civ3

namespace civ3::ui {

// The constructor: the popup's, the head's, then the game popup's vtables
// and no advisor.
void construct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self);

// The destructor where the original calls it: the head's, then
// popup_destruct.
void destroy_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self);
void game_popup_destruct(rc::Cpu& c, GamePopup self);
void popup_destruct(rc::Cpu& c, GamePopup self);

// How an original's inlined destructor (popup_destruct's, 0x00425a60)
// destroys a member: by calling the member's destructor, or with
// it inlined, a level of it or all of it. The originals differ in this
// alone, and the tester's call log has the stubs they call. A template
// argument, so that code calls only the functions of its own variant (and
// the tester links only their stubs).
// `all` is `whole` with the name list's base's destructor inlined too: its
// vtables and the list's clear (the city screen's improvement's menu).
enum class Inline : uint8_t { none, once, whole, all };
struct GamePopupInlines {
	// The choices' list: popup_choices_destruct, its members' (once), or
	// their steps (whole: destruct_popup_choices_members).
	Inline choices = Inline::none;
	// The name lists of its text and at 0x13e8: popup_list_destruct, their
	// arena parts' (once), or their own and their bases' (whole).
	Inline texts = Inline::none, name_list = Inline::none;
	// The buttons: button_destruct, or their members' and base's (once).
	Inline cancel_button = Inline::none, ok_button = Inline::none;
};

// The destructor's first steps, which every original inlines alike: the
// head, then the popup's (destruct_popup_start).
void destruct_game_popup_start(rc::Cpu& c, uint32_t depth, GamePopup self);
// The popup's destructor's first steps: the vtables of the popup's base,
// its base's destructor and its table.
void destruct_popup_start(rc::Cpu& c, uint32_t depth, Popup self);

// A name list of the popup's (its text's or the one at 0x13e8).
template <Inline how>
void destruct_popup_list(rc::Cpu& c, uint32_t depth, NameList list) {
	if constexpr (how == Inline::none) {
		direct_at<name_list_destruct_base>(c, depth, list);
	} else {
		if constexpr (how == Inline::whole || how == Inline::all) {
			const ArenaVirtualBase arena = VptrField{list.mem, list.vbtable().addr}.virtual_base<ArenaVirtualBase>(1);
			list.vtable() = CIV3_VTABLE(name_list_vtable).addr;
			arena.vtable() = CIV3_VTABLE(name_list_vbase_vtable);
			direct_at<name_list_clear>(c, depth, list);
			list.index() = 0;
			if constexpr (how == Inline::all) {
				const ArenaVirtualBase base = VptrField{list.mem, list.vbtable().addr}.virtual_base<ArenaVirtualBase>(1);
				list.vtable() = CIV3_VTABLE(name_list_base_vtable).addr;
				base.vtable() = CIV3_VTABLE(name_list_base_vbase_vtable);
				direct_at<name_list_clear>(c, depth, list);
				list.index() = 0;
			} else {
				direct_at<name_list_virtual_base_destruct>(c, depth, list.base_entry());
			}
		} else {
			direct_at<arena_list_destruct>(c, depth, gaddr<void>(list.base_vtable().addr));
		}
		object_arena(c).set(list.base_arena().get());
		list.base_vtable() = CIV3_VTABLE(arena_object_vtable).addr;
	}
}

// The destructor's last steps: the member at 0x13a8, the Cancel and the OK
// button (button_destruct, or their members' and base's), then the member
// at 0x5a4 and the popup's form's part.
void destruct_game_popup_13a8(rc::Cpu& c, uint32_t depth, GamePopup self);
template <Inline how>
void destruct_popup_button(rc::Cpu& c, uint32_t depth, Button button) {
	if constexpr (how == Inline::none) {
		direct_at<button_destruct>(c, depth, button);
	} else {
		const Form form = button.control().form();
		form.window().vtable() = CIV3_VTABLE(button_vtable).addr;
		form.surface().vtable() = CIV3_VTABLE(button_part_vtable).addr;
		direct_at<engine::button_destruct_members>(c, depth, button);
		direct_at<button_base_destruct>(c, depth, button.control());
	}
}
void destruct_game_popup_5a4(rc::Cpu& c, uint32_t depth, GamePopup self);
template <Inline cancel_button, Inline ok_button>
void destruct_game_popup_end(rc::Cpu& c, uint32_t depth, GamePopup self) {
	const Popup p = self.popup();
	destruct_game_popup_13a8(c, depth, self);
	destruct_popup_button<cancel_button>(c, depth, p.cancel_button());
	destruct_popup_button<ok_button>(c, depth, p.ok_button());
	destruct_game_popup_5a4(c, depth, self);
}

// The popup's own destructor, as popup_destruct's steps, inlined as
// `inlines` says.
template <GamePopupInlines inlines>
void destruct_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	const Popup popup = self.popup();
	const PopupChoicesStorage choices = popup.choices_storage();
	destruct_popup_start(c, depth, popup);
	if constexpr (inlines.choices == Inline::none) {
		direct_at<popup_choices_destruct>(c, depth, choices);
	} else {
		if constexpr (inlines.choices == Inline::once) {
			direct_at<popup_choices_destruct_members>(c, depth, choices.form());
		} else {
			destruct_popup_choices_members(c, depth, choices);
		}
		direct_at<list_part_destruct>(c, depth, choices.part());
		direct_at<engine::form_destruct>(c, depth, choices.form());
	}
	destruct_popup_list<inlines.texts>(c, depth, popup.texts());
	destruct_popup_list<inlines.name_list>(c, depth, popup.script_button_labels());
	destruct_game_popup_end<inlines.cancel_button, inlines.ok_button>(c, depth, self);
}

// The game popup's destructor, inlined as `inlines` says: the head's,
// then the popup's.
template <GamePopupInlines inlines>
void destruct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	direct_at<engine::form_destruct>(c, depth, self.head());
	destruct_popup<inlines>(c, depth, self);
}

// How popup_destruct (and game_popup_destruct, which inlines it) inlines
// its members: the choices' list a level, the name lists whole and the
// buttons a level.
constexpr GamePopupInlines popup_destruct_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once,
                                                  Inline::once};

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::popup_destruct, popup_destruct);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_destruct, game_popup_destruct);
