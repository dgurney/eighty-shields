// The context menu (docs/re/interface.md, "The context menu"): the form of
// a list of items that a right click opens, such as the map's, run as a
// modal window until one is chosen or none.
#pragma once

#include "civ3/ui/controls.h"

namespace civ3 {

// An item of the menu, 0x1c bytes: its text up to a '|', with the '&' of
// its key taken out, what follows the '|' [guess: its shortcut's text],
// and its id.
struct MenuItemLayout {
	gaddr<int8_t> text;                // 0x00, a block of the heap, or null for a free slot
	gaddr<int8_t> after_bar;           // 0x04, a block of the heap, or null
	int32_t id;                        // 0x08, -1 for none
	uint32_t flags;                    // 0x0c, MenuItem's
	gaddr<int8_t> key;                 // 0x10, the letter after the '&' in `text`, or null
	int32_t unknown_14;                // 0x14
	int32_t unknown_18;                // 0x18, 0 from add_item
};
static_assert(offsetof(MenuItemLayout, id) == 0x08);
static_assert(offsetof(MenuItemLayout, key) == 0x10);
static_assert(sizeof(MenuItemLayout) == 0x1c);

struct MenuItem : View<MenuItem, MenuItemLayout> {
	using View::View;
	CIV3_FIELDS(text, after_bar, id, flags, key, unknown_14, unknown_18)

	enum Flag : uint32_t {
		used = 0x1,
		submenu = 0x2,                 // chosen, it opens another [guess]
		separator = 0x4,
	};
};

// The menu, a form, as far as its items and their layout.
struct ContextMenuLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint32_t style;                    // 0x0574, ContextMenu::from_right
	embed<MenuItem> items[0x100];      // 0x0578
	uint8_t pad1[0x217c - 0x2178];
	int32_t run_flag;                  // 0x217c, the modal loop's second argument, as open was given it
	uint8_t pad2[0x2184 - 0x2180];
	int32_t count;                     // 0x2184, the slots in use, separators among them
	int32_t text_width;                // 0x2188, of the widest item
	int32_t row_height;                // 0x218c, at least the font's
	int32_t chosen;                    // 0x2190, the item chosen, or -1
	int32_t rows;                      // 0x2194
	uint32_t owner;                      // 0x2198, told of the choice, or null [guess: the menu bar it drops from]
	uint8_t dirty;                     // 0x219c, its size to be laid out anew
};
static_assert(offsetof(ContextMenuLayout, style) == 0x574);
static_assert(offsetof(ContextMenuLayout, items) == 0x578);
static_assert(offsetof(ContextMenuLayout, run_flag) == 0x217c);
static_assert(offsetof(ContextMenuLayout, count) == 0x2184);
static_assert(offsetof(ContextMenuLayout, chosen) == 0x2190);
static_assert(offsetof(ContextMenuLayout, dirty) == 0x219c);
static_assert(sizeof(ContextMenuLayout) <= 0x21a0);

struct ContextMenu : View<ContextMenu, ContextMenuLayout> {
	using View::View;
	CIV3_FIELDS(form, style, items, run_flag, count, text_width, row_height, chosen, rows, owner, dirty)

	static constexpr int32_t capacity = 0x100;
	// `style`'s bit of a menu opened to the left of where it is asked to be.
	static constexpr uint32_t from_right = 0x2;

	// What add_item and add_separator return.
	enum Error : int32_t {
		ok = 0,
		full = 1,                      // or an id already there, or (add_separator) no free slot left
		bad_argument = 3,
		out_of_memory = 4,
		slot_taken = 0xc,
	};
};

namespace ui {

// An item of `id` and `text` ("text|after" with '&' before its key letter;
// the caller's string is cut at the '|' and the '&' while it is copied, and
// left cut where the heap fails), then checked (checked) and given `state`
// [guess: enabled] unless 0. 0, or ContextMenu's error.
int32_t context_menu_add_item(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked,
                              int32_t state);

// A separator of `id` in the next slot. Its count goes up first: past the
// capacity it comes down again and 1 is returned, but an id of -1 keeps it
// up. 1 too where no slot has the id -1.
int32_t context_menu_add_separator(rc::Cpu& c, ContextMenu self, int32_t id);

// Lays the menu out where its size changed and opens it at (x, y) in its
// parent or on the screen, within them, then runs its modal loop with
// `flag` and tells its owner, if it has one, of the item chosen (its id),
// or to close its menus where the item opens another. The chosen item, or
// -1.
int32_t context_menu_open(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y, int32_t flag);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::context_menu_add_item, context_menu_add_item);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_add_separator, context_menu_add_separator);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_open, context_menu_open);
