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
// Original NoticePopupLayout.timer = 0x26b4.
// Original NoticePopupLayout.flags = 0x26e4.
struct NoticePopup : View<NoticePopup, NoticePopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, timer, flags)
	static NoticePopup from_surface(Surface surface) { return civ3::containing<NoticePopup>(surface, Form::surface_at); }
	static constexpr uint32_t timer_at = offsetof(NoticePopupLayout, timer), flags_at = offsetof(NoticePopupLayout, flags);
};

} // namespace civ3

namespace civ3::ui {

// The constructor: the popup's, the head's, then the game popup's vtables
// and no advisor.
void construct_game_popup(GamePopup self);

// The destructor where the original calls it: the head's, then
// popup_destruct.
void destroy_game_popup(GamePopup self);
void game_popup_destruct(GamePopup self);
void popup_destruct(GamePopup self);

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
void destruct_game_popup_start(GamePopup self);
// The popup's destructor's first steps: the vtables of the popup's base,
// its base's destructor and its table.
void destruct_popup_start(Popup self);

// A name list of the popup's (its text's or the one at 0x13e8).
template <Inline how>
void destruct_popup_list(NameList list) {
	if constexpr (how == Inline::none) {
		name_list_destruct_base(list);
	} else {
		if constexpr (how == Inline::whole || how == Inline::all) {
			const ArenaVirtualBase arena = list.vbtable().virtual_base<ArenaVirtualBase>(1);
			list.vtable() = CIV3_VTABLE(name_list_vtable);
			arena.vtable() = CIV3_VTABLE(name_list_vbase_vtable);
			name_list_clear(list);
			list.index() = 0;
			if constexpr (how == Inline::all) {
				const ArenaVirtualBase base = list.vbtable().virtual_base<ArenaVirtualBase>(1);
				list.vtable() = CIV3_VTABLE(name_list_base_vtable);
				base.vtable() = CIV3_VTABLE(name_list_base_vbase_vtable);
				name_list_clear(list);
				list.index() = 0;
			} else {
				name_list_virtual_base_destruct(list.base_entry());
			}
		} else {
			arena_list_destruct(list.base_vtable().ptr());
		}
		object_arena().set(list.base_arena().get());
		list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	}
}

// The destructor's last steps: the member at 0x13a8, the Cancel and the OK
// button (button_destruct, or their members' and base's), then the member
// at 0x5a4 and the popup's form's part.
void destruct_game_popup_13a8(GamePopup self);
template <Inline how>
void destruct_popup_button(Button button) {
	if constexpr (how == Inline::none) {
		button_destruct(button);
	} else {
		const Form form = button.control().form();
		form.window().vtable() = CIV3_VTABLE(button_vtable);
		form.surface().vtable() = CIV3_VTABLE(button_part_vtable);
		engine::button_destruct_members(button);
		button_base_destruct(button.control());
	}
}
void destruct_game_popup_5a4(GamePopup self);
template <Inline cancel_button, Inline ok_button>
void destruct_game_popup_end(GamePopup self) {
	const Popup p = self.popup();
	destruct_game_popup_13a8(self);
	destruct_popup_button<cancel_button>(p.cancel_button());
	destruct_popup_button<ok_button>(p.ok_button());
	destruct_game_popup_5a4(self);
}

// The popup's own destructor, as popup_destruct's steps, inlined as
// `inlines` says.
template <GamePopupInlines inlines>
void destruct_popup(GamePopup self) {
	const Popup popup = self.popup();
	const PopupChoicesStorage choices = popup.choices_storage();
	destruct_popup_start(popup);
	if constexpr (inlines.choices == Inline::none) {
		popup_choices_destruct(choices);
	} else {
		if constexpr (inlines.choices == Inline::once) {
			popup_choices_destruct_members(choices.form());
		} else {
			destruct_popup_choices_members(choices);
		}
		list_part_destruct(choices.part());
		engine::form_destruct(choices.form());
	}
	destruct_popup_list<inlines.texts>(popup.texts());
	destruct_popup_list<inlines.name_list>(popup.script_button_labels());
	destruct_game_popup_end<inlines.cancel_button, inlines.ok_button>(self);
}

// The game popup's destructor, inlined as `inlines` says: the head's,
// then the popup's.
template <GamePopupInlines inlines>
void destruct_game_popup(GamePopup self) {
	engine::form_destruct(self.head());
	destruct_popup<inlines>(self);
}

// How popup_destruct (and game_popup_destruct, which inlines it) inlines
// its members: the choices' list a level, the name lists whole and the
// buttons a level.
constexpr GamePopupInlines popup_destruct_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once,
                                                  Inline::once};

} // namespace civ3::ui

