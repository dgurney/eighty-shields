// The menu bar window (docs/re/interface.md, "The menu bar"): a form whose
// titles open context menus, which pass their choice back to it.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(menu_bar_close);

namespace {

// Its fields after the form: the callback its choices go to (cdecl, the
// item's id), the menu open (-1 for none), its flags and its menus, a
// context menu every 0x14 bytes.
constexpr uint32_t callback_at = 0x574, open_at = 0x584, flags_at = 0x588, menus_at = 0x5fc, menu_size = 0x14;
// Its flag that keeps the window open after a choice [guess].
constexpr uint32_t stays_open = 0x4;
// The window's slots: close, and redraw.
constexpr uint32_t close_slot = 0x08, refresh_slot = 0x124;
// The parent window's sound hook (+0x8c), whose slot 0x1c plays it.
constexpr uint32_t parent_at = 0x130, sound_hook_at = 0x8c, play_slot = 0x1c;

uint32_t menu(const rc::Cpu& c, uint32_t self, int32_t index) {
	return rc::rd32(c.mem, self + menus_at + menu_size * static_cast<uint32_t>(index));
}

} // namespace

// close(): the open menu closed and none open (also the global's), the bar
// redrawn and the screens prepared again.
CIV3_THISCALL(menu_bar_close, 0) {
	const uint32_t self = c.ecx;
	const int32_t open = static_cast<int32_t>(rc::rd32(c.mem, self + open_at));
	if (open == -1) return static_cast<uint32_t>(open);
	civ3::call_virtual(c, menu(c, self, open), close_slot);
	rc::wr32(c.mem, self + open_at, ~0u);
	rc::wr32(c.mem, civ3::globals::menu_bar_open, ~0u);
	civ3::call_virtual(c, self, refresh_slot);
	return civ3::call(c, civ3_game_prepare_screens);
}

// choose(id): its menus closed, the window too unless it stays open, and
// the id given to its callback, with the parent's sound, where it has one.
CIV3_THISCALL(menu_bar_choose, 1) {
	const uint32_t self = c.ecx, id = A(0);
	civ3::call_method(c, civ3_menu_bar_close, self);
	if (!(rc::rd8(c.mem, self + flags_at) & stays_open)) civ3::call_virtual(c, self, close_slot);
	const uint32_t callback = rc::rd32(c.mem, self + callback_at);
	if (!callback) return callback;
	const uint32_t result = civ3::call_indirect(c, callback, {id});
	const uint32_t parent = rc::rd32(c.mem, self + parent_at);
	if (!parent) return result;
	const uint32_t hook = rc::rd32(c.mem, parent + sound_hook_at);
	if (!hook) return result;
	return civ3::call_virtual(c, hook, play_slot);
}
