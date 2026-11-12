// The game menu (globals::game_menu, the interface's menu button and
// Ctrl-M's; game_menu_show): a game popup of a class of its own, its
// constructor, deleting destructors and its key handler, which picks its
// items by letter.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(popup_construct);
CIV3_RECOMPILED(form_construct);
CIV3_RECOMPILED(game_menu_destruct);
CIV3_HAND_WRITTEN(popup_movable2);

namespace {

using civ3::GamePopup;
using civ3::Popup;
using rc::Cpu;

// Its form part, 0x274 into it as a game popup's; the screen it shows (0
// the main menu, 7 the in-game menu [likely]) and its flags, of which bit 7
// Escape clears outside screen 7 and the in-game menu's Q item sets.
constexpr uint32_t part_offset = 0x274, screen_at = 0x26b4, flags_at = 0x26b8;
constexpr int32_t main_menu = 0, in_game = 7;
constexpr uint32_t escape = 0x1b, escape_flag = 0x80;

// An item chosen: the menu closed, its result the item's.
uint32_t choose(Cpu& c, uint32_t self, int32_t item) {
	civ3::call_virtual(c, self, civ3::Window::close);
	Popup(c, self).result() = item;
	return 1;
}

} // namespace

// The constructor: the popup's, the head's form at 0x2138, no advisor, then
// its vtables.
CIV3_THISCALL(game_menu_construct, 0) {
	const GamePopup self(c, c.ecx);
	civ3::call_method(c, civ3_popup_construct, self.addr);
	civ3::call_method(c, civ3_form_construct, self.addr + GamePopup::head_at);
	self.with_advisor() = 0;
	rc::wr32(c.mem, self.addr, civ3::globals::game_menu_vtable);
	rc::wr32(c.mem, self.addr + part_offset, civ3::globals::game_menu_part_vtable);
	return self.addr;
}

// The deleting destructor, and its form part's.
CIV3_THISCALL(game_menu_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_game_menu_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_HAND_WRITTEN(game_menu_delete);
CIV3_THISCALL(game_menu_part_delete, 1) { return civ3::call_method(c, civ3_game_menu_delete, c.ecx - part_offset, {A(0)}); }

// A key (its character, then its virtual key): on the main menu C, G, L, M
// and Z (either case) choose items 1, 0, 4, 2 and 5; on the in-game menu L,
// M, N, P, Q, R and S choose 1, 0, 2, 3, 6, 4 and 5, Q setting the screen's
// bit in the flags. Another key is the popup's (popup_movable2).
CIV3_THISCALL(game_menu_key, 2) {
	const uint32_t self = c.ecx, ch = A(0), vk = A(1);
	const civ3::Field<int32_t> screen(c.mem, self + screen_at);
	civ3::Field<uint32_t> flags(c.mem, self + flags_at);
	if (vk == escape && screen != in_game) flags = flags & ~escape_flag;
	const uint32_t upper = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
	const bool letter = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
	if (screen == main_menu && letter) {
		switch (upper) {
		case 'C': return choose(c, self, 1);
		case 'G': return choose(c, self, 0);
		case 'L': return choose(c, self, 4);
		case 'M': return choose(c, self, 2);
		case 'Z': return choose(c, self, 5);
		default: break;
		}
	} else if (screen == in_game && letter) {
		switch (upper) {
		case 'L': return choose(c, self, 1);
		case 'M': return choose(c, self, 0);
		case 'N': return choose(c, self, 2);
		case 'P': return choose(c, self, 3);
		case 'Q': {
			civ3::call_virtual(c, self, civ3::Window::close);
			const uint32_t bit = 1u << (static_cast<uint32_t>(screen.get()) & 31);
			Popup(c, self).result() = 6;
			flags = flags | bit;
			return 1;
		}
		case 'R': return choose(c, self, 4);
		case 'S': return choose(c, self, 5);
		default: break;
		}
	}
	return civ3::call_method(c, civ3_popup_movable2, self, {ch, vk});
}
