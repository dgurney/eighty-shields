// The menu bar window (docs/re/interface.md, "The menu bar"): a form whose
// titles open context menus, which pass their choice back to it.

#include "civ3/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(menu_bar_close);
CIV3_HAND_WRITTEN(surface_text_width);

namespace {

// Its fields after the form: the callback its choices go to (cdecl, the
// item's id), the menu open (-1 for none), its flags and its menus, a
// context menu every 0x14 bytes.
constexpr uint32_t callback_at = 0x574, open_at = 0x584, flags_at = 0x588, menus_at = 0x5fc, menu_size = 0x14;
// Its surface, and the regions of its titles, whose ids are the menus'.
constexpr uint32_t surface_at = 0x274, regions_at = 0x58c;
// Its flag that holds the open menu while the pointer moves [guess].
constexpr uint32_t holds_menu = 0x1;
// Its flag that keeps the window open after a choice [guess].
constexpr uint32_t stays_open = 0x4;
// The window's slots: close, and redraw.
constexpr uint32_t close_slot = 0x08, refresh_slot = 0x124;
// Its slot that turns its coordinates into the screen's, through pointers.
constexpr uint32_t to_screen_slot = 0x180;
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

// hover(x, y): where the pointer moves onto another title while a menu is
// open, that menu closed and the title's opened under it, a space's width
// left of the title. The point is remembered, and the same point again does
// nothing.
CIV3_THISCALL(menu_bar_hover, 2) {
	const uint32_t self = c.ecx;
	const uint32_t x = A(0), y = A(1);
	if (static_cast<int32_t>(rc::rd32(c.mem, self + open_at)) == -1) return c.eax;
	if (rc::rd32(c.mem, civ3::globals::menu_bar_hover_x) == x && rc::rd32(c.mem, civ3::globals::menu_bar_hover_y) == y)
		return c.eax;
	rc::wr32(c.mem, civ3::globals::menu_bar_hover_y, y);
	rc::wr32(c.mem, civ3::globals::menu_bar_hover_x, x);
	// The title's id, which region_map_at writes to the slot that the
	// original's `push ecx` reserves; the calls go below it.
	constexpr uint32_t depth = 4;
	const uint32_t id_at = c.esp - 4;
	const civ3::RegionMap regions(c, self + regions_at);
	if (civ3::direct_at<civ3::ui::region_map_at>(c, depth, regions, static_cast<int32_t>(x), static_cast<int32_t>(y),
	                                              civ3::gaddr<uint32_t>(id_at), civ3::gaddr<uint32_t>(0u)) == -1)
		return c.eax;
	const int32_t open = static_cast<int32_t>(rc::rd32(c.mem, self + open_at));
	const auto title = static_cast<int32_t>(rc::rd32(c.mem, id_at));
	if (open == title || rc::rd8(c.mem, self + flags_at) & holds_menu) return c.eax;
	civ3::virtual_at(c, depth, menu(c, self, open), close_slot);
	rc::wr32(c.mem, self + open_at, static_cast<uint32_t>(title));
	const uint32_t space = civ3::method_at(c, depth, civ3_surface_text_width, self + surface_at, {civ3::globals::str_space});
	const uint32_t left = static_cast<uint32_t>(regions.entries()[title].rect().left().get()) - space;
	const uint32_t jgl = rc::rd32(c.mem, self + surface_at + 4);
	const uint32_t height = jgl ? civ3::virtual_at(c, depth, jgl, 0xdc) : 0;
	civ3::virtual_at(c, depth, self, refresh_slot);
	// The menu's place, in the argument slots, which the window's slot turns
	// into the screen's.
	const uint32_t px = c.esp + 4, py = c.esp + 8;
	rc::wr32(c.mem, px, left);
	rc::wr32(c.mem, py, height);
	civ3::virtual_at(c, depth, self, to_screen_slot, {px, py});
	return static_cast<uint32_t>(civ3::direct_at<civ3::ui::context_menu_open>(
		c, depth, civ3::ContextMenu(c, menu(c, self, title)), static_cast<int32_t>(rc::rd32(c.mem, px)),
		static_cast<int32_t>(rc::rd32(c.mem, py)), 0));
}
