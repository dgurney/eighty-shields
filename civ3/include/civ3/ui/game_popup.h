// A game popup that the game's code makes on its stack (GamePopup,
// civ3/include/civ3/ui/popup.h), as its originals construct and destroy it
// inline wherever they make one, the destructor in a few ways
// (GamePopupInlines), which hand-written code follows as each original does.
// Their calls go `depth` below the caller's esp, under their frames.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(popup_list_destruct);
CIV3_HAND_WRITTEN(popup_destruct);
CIV3_HAND_WRITTEN(popup_choices_destruct);
CIV3_HAND_WRITTEN(popup_choices_destruct_members);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(arena_list_destruct);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(name_list_base_destruct);
CIV3_HAND_WRITTEN(button_destruct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);

namespace civ3 {

// The notice popup (notice_popup), a game popup with a timer that closes it
// and a byte of flags after it.
struct NoticePopup {
	static constexpr uint32_t timer_at = 0x26b4, flags_at = 0x26e4;
};

} // namespace civ3

namespace civ3::ui {

// The constructor: the popup's, the head's, then the game popup's vtables
// and no advisor.
void construct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self);

// The destructor where the original calls it: the head's, then
// popup_destruct.
void destroy_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self);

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

// The choices' members' destructor (popup_choices_destruct_members,
// 0x00425850) as an original inlines it, from the choices: its vtables,
// then its members' destructors, the radio list's called
// (radio_list_destruct, 0x004259d0) where the members' destructor inlines
// it, or inlined too (`inlined_radio_list`: its vtables and reset).
void destruct_popup_choices_members(rc::Cpu& c, uint32_t depth, uint32_t choices, bool inlined_radio_list = false);

// The destructor's first steps, which every original inlines alike: the
// head, then the popup's (destruct_popup_start).
void destruct_game_popup_start(rc::Cpu& c, uint32_t depth, GamePopup self);
// The popup's destructor's first steps: the vtables of the popup's base,
// its base's destructor and its table.
void destruct_popup_start(rc::Cpu& c, uint32_t depth, Popup self);

// A name list of the popup's (its text's or the one at 0x13e8).
template <Inline how>
void destruct_popup_list(rc::Cpu& c, uint32_t depth, NameList list) {
	// The list's base, whose destructor name_list_base_destruct is.
	constexpr uint32_t base = 0x1c;
	if constexpr (how == Inline::none) {
		method_at(c, depth, civ3_popup_list_destruct, list.addr);
		return;
	} else {
		if constexpr (how == Inline::whole || how == Inline::all) {
			list.vtable() = globals::name_list_vtable;
			rc::wr32(c.mem, list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4), globals::name_list_vbase_vtable);
			method_at(c, depth, civ3_name_list_clear, list.addr);
			list.index() = 0;
			if constexpr (how == Inline::all) {
				list.vtable() = globals::name_list_base_vtable;
				rc::wr32(c.mem, list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4), globals::name_list_base_vbase_vtable);
				method_at(c, depth, civ3_name_list_clear, list.addr);
				list.index() = 0;
			} else {
				method_at(c, depth, civ3_name_list_base_destruct, list.addr + base);
			}
		} else {
			method_at(c, depth, civ3_arena_list_destruct, list.addr + offsetof(NameListLayout, base_vtable));
		}
		// The arena part's destructor gives the object arena back.
		rc::wr32(c.mem, globals::object_arena, list.base_arena());
		list.base_vtable() = globals::arena_object_vtable;
	}
}

// The destructor's last steps: the member at 0x13a8, the Cancel and the OK
// button (button_destruct, or their members' and base's), then the member
// at 0x5a4 and the popup's form's part.
void destruct_game_popup_13a8(rc::Cpu& c, uint32_t depth, GamePopup self);
template <Inline how>
void destruct_popup_button(rc::Cpu& c, uint32_t depth, Button button) {
	if constexpr (how == Inline::none) {
		method_at(c, depth, civ3_button_destruct, button.addr);
	} else {
		const Form form = button.control().form();
		form.window().vtable() = globals::button_vtable;
		form.surface().vtable() = globals::button_part_vtable;
		method_at(c, depth, civ3_button_destruct_members, button.addr);
		method_at(c, depth, civ3_button_base_destruct, button.addr);
	}
}
void destruct_game_popup_5a4(rc::Cpu& c, uint32_t depth, GamePopup self);
template <Inline cancel_button, Inline ok_button>
void destruct_game_popup_end(rc::Cpu& c, uint32_t depth, GamePopup self) {
	const Popup p(c, self.addr);
	destruct_game_popup_13a8(c, depth, self);
	destruct_popup_button<cancel_button>(c, depth, p.cancel_button());
	destruct_popup_button<ok_button>(c, depth, p.ok_button());
	destruct_game_popup_5a4(c, depth, self);
}

// The popup's own destructor, as popup_destruct's steps, inlined as
// `inlines` says.
template <GamePopupInlines inlines>
void destruct_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	// The members of the choices' list whose destructors popup_choices_destruct
	// calls: one at 0x20c past it, whose form part the destructor ends with,
	// and one at 0x784.
	constexpr uint32_t choices_20c = Popup::choices_at + 0x20c, choices_784 = Popup::choices_at + 0x784;
	destruct_popup_start(c, depth, Popup(c, self.addr));
	if constexpr (inlines.choices == Inline::none) {
		method_at(c, depth, civ3_popup_choices_destruct, self.addr + Popup::choices_at);
	} else {
		if constexpr (inlines.choices == Inline::once) {
			method_at(c, depth, civ3_popup_choices_destruct_members, self.addr + choices_20c);
		} else {
			destruct_popup_choices_members(c, depth, self.addr + Popup::choices_at);
		}
		method_at(c, depth, civ3_list_part_destruct, self.addr + choices_784);
		method_at(c, depth, civ3_form_destruct, self.addr + choices_20c);
	}
	destruct_popup_list<inlines.texts>(c, depth, NameList(c, self.addr + Popup::texts_at));
	destruct_popup_list<inlines.name_list>(c, depth, NameList(c, self.addr + Popup::name_list_13e8_at));
	destruct_game_popup_end<inlines.cancel_button, inlines.ok_button>(c, depth, self);
}

// The game popup's destructor, inlined as `inlines` says: the head's,
// then the popup's.
template <GamePopupInlines inlines>
void destruct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	method_at(c, depth, civ3_form_destruct, self.addr + GamePopup::head_at);
	destruct_popup<inlines>(c, depth, self);
}

// How popup_destruct (and game_popup_destruct, which inlines it) inlines
// its members: the choices' list a level, the name lists whole and the
// buttons a level.
constexpr GamePopupInlines popup_destruct_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once,
                                                  Inline::once};

} // namespace civ3::ui
