// The context menu: the form of a list of items that a right click opens,
// such as the map's, run as a modal window until one is chosen or none.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct ContextMenuColorsLayout {
	int32_t background, chosen_text, disabled_text, shadow;
	int32_t chosen_shadow, disabled_shadow, frame_light, frame_dark;
};
static_assert(offsetof(ContextMenuColorsLayout, chosen_shadow) == 0x10);
static_assert(offsetof(ContextMenuColorsLayout, frame_dark) == 0x1c);
static_assert(sizeof(ContextMenuColorsLayout) == 0x20);

struct ContextMenuColors : View<ContextMenuColors, ContextMenuColorsLayout> {
	using View::View;
	CIV3_FIELDS(background, chosen_text, disabled_text, shadow, chosen_shadow, disabled_shadow, frame_light, frame_dark)
};

struct ContextMenuSelectionColorsLayout {
	int32_t background, text;
};
static_assert(offsetof(ContextMenuSelectionColorsLayout, text) == 4);
static_assert(sizeof(ContextMenuSelectionColorsLayout) == 8);

struct ContextMenuSelectionColors : View<ContextMenuSelectionColors, ContextMenuSelectionColorsLayout> {
	using View::View;
	CIV3_FIELDS(background, text)
};

struct ContextMenuMarkedColorsLayout {
	int32_t text, shadow;
};
static_assert(offsetof(ContextMenuMarkedColorsLayout, shadow) == 4);
static_assert(sizeof(ContextMenuMarkedColorsLayout) == 8);

struct ContextMenuMarkedColors : View<ContextMenuMarkedColors, ContextMenuMarkedColorsLayout> {
	using View::View;
	CIV3_FIELDS(text, shadow)
};

CIV3_GLOBAL_INIT(the_context_menu_colors, menu_look, ContextMenuColors, {247, 255, 7, -1, -1, -1, 7, 248});
CIV3_GLOBAL(the_context_menu_selection_colors, menu_colors, ContextMenuSelectionColors);
CIV3_GLOBAL_INIT(the_context_menu_marked_colors, menu_item_colors, ContextMenuMarkedColors, {249, 248});
CIV3_GLOBAL_INIT(context_menu_border, menu_border, int32_t, 2);
CIV3_GLOBAL_INIT(context_menu_margin, menu_margin, int32_t, 10);
CIV3_GLOBAL(context_menu_font, font_14, gaddr<DrawingFont>);

// An item of the menu, 0x1c bytes: its text up to a '|', with the '&' of
// its key taken out, what follows the '|' [guess: its shortcut's text],
// and its id.
struct MenuItemLayout {
	gaddr<int8_t> text;                // 0x00, a block of the heap, or null for a free slot
	gaddr<int8_t> after_bar;           // 0x04, a block of the heap, or null
	int32_t id;                        // 0x08, -1 for none
	uint32_t flags;                    // 0x0c, MenuItem's
	gaddr<int8_t> key;                 // 0x10, the letter after the '&' in `text`, or null
	gaddr<Sprite> icon;                // 0x14, a sprite drawn before the text (MenuItem::has_icon), or null
	int32_t marked;                    // 0x18, 1 for its text in menu_item_colors, 0 from add_item
};
static_assert(offsetof(MenuItemLayout, id) == 0x08);
static_assert(offsetof(MenuItemLayout, key) == 0x10);
static_assert(sizeof(MenuItemLayout) == 0x1c);

struct MenuItem : View<MenuItem, MenuItemLayout> {
	using View::View;
	CIV3_FIELDS(text, after_bar, id, flags, key, icon, marked)

	enum Flag : uint32_t {
		used = 0x1,                    // shown: the hide (0x0061a220) and show (0x0061a280) count it in the rows
		submenu = 0x2,                 // chosen, it opens another [guess]; disabled (0x0061a2e0) sets it
		separator = 0x4,
		checked = 0x8,                 // check_box_images' third drawn before it
		has_icon = 0x10,               // `icon` drawn before it
	};
};

// The menu, a form, as far as its items and their layout.
struct ContextMenu;
using ContextMenuItemDrawHook = Code<void(gaddr<ContextMenu>, uint32_t, UiRect)>;
using ContextMenuDrawHook = Code<void(gaddr<ContextMenu>)>;

struct ContextMenuDrawHooksLayout {
	ContextMenuItemDrawHook item;
	ContextMenuDrawHook menu;
};
static_assert(offsetof(ContextMenuDrawHooksLayout, menu) == 4);
static_assert(sizeof(ContextMenuDrawHooksLayout) == 8);

struct ContextMenuDrawHooks : View<ContextMenuDrawHooks, ContextMenuDrawHooksLayout> {
	using View::View;
	CIV3_FIELDS(item, menu)
};

CIV3_GLOBAL(context_menu_draw_hooks, menu_hooks, ContextMenuDrawHooks);

struct ContextMenuLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint32_t style;                    // 0x0574, ContextMenu::from_right
	embed<MenuItem> items[0x100];      // 0x0578
	int32_t unknown_2178;              // 0x2178, 0 from the constructor and the clears
	int32_t run_flag;                  // 0x217c, the modal loop's second argument, as open was given it
	Code<uint32_t(int32_t, gaddr<void>)> hook; // 0x2180, cdecl (item, menu), 0 from the constructor; the main screen's menus set a callback [guess]
	int32_t count;                     // 0x2184, the slots in use, separators among them
	int32_t text_width;                // 0x2188, of the widest item
	int32_t row_height;                // 0x218c, at least the font's
	int32_t chosen;                    // 0x2190, the item chosen, or -1
	int32_t rows;                      // 0x2194
	gaddr<Window> owner;               // 0x2198, told of the choice, or null [guess: the menu bar it drops from]
	uint8_t dirty;                     // 0x219c, its size to be laid out anew
	uint8_t pad3[0x21a0 - 0x219d];
	// The scale of the items' icons: their widths by icon_scale_x and their
	// heights by icon_scale_y over icon_scale, all 1 from the constructor.
	int32_t icon_scale_x;              // 0x21a0
	int32_t icon_scale_y;              // 0x21a4
	int32_t icon_scale;                // 0x21a8
	// Hooks of its drawing, cdecl, menu_hooks' from the constructor, the
	// clears and each draw: one that draws an item's background, with (the
	// menu, whether it is the chosen one, its rectangle), and one that
	// draws the menu's own, with (the menu), instead of the menu's.
	ContextMenuItemDrawHook item_hook; // 0x21ac
	ContextMenuDrawHook draw_hook;     // 0x21b0
};
static_assert(offsetof(ContextMenuLayout, style) == 0x574);
static_assert(offsetof(ContextMenuLayout, items) == 0x578);
static_assert(offsetof(ContextMenuLayout, run_flag) == 0x217c);
static_assert(offsetof(ContextMenuLayout, count) == 0x2184);
static_assert(offsetof(ContextMenuLayout, chosen) == 0x2190);
static_assert(offsetof(ContextMenuLayout, dirty) == 0x219c);
static_assert(offsetof(ContextMenuLayout, hook) == 0x2180);
static_assert(offsetof(ContextMenuLayout, icon_scale_x) == 0x21a0);
static_assert(offsetof(ContextMenuLayout, item_hook) == 0x21ac);
static_assert(sizeof(ContextMenuLayout) == 0x21b4);

struct ContextMenu : View<ContextMenu, ContextMenuLayout> {
	using View::View;
	CIV3_FIELDS(form, style, items, unknown_2178, run_flag, hook, count, text_width, row_height, chosen, rows, owner,
	            dirty, icon_scale_x, icon_scale_y, icon_scale, item_hook, draw_hook)
	CIV3_VIRTUAL(mouse_released, 0x7c, uint32_t(int32_t, int32_t))

	static constexpr int32_t capacity = 0x100;
	// `style`'s bit of a menu opened to the left of where it is asked to be.
	static constexpr uint32_t from_right = 0x2;

	// What add_item and add_separator return.
	enum Error : int32_t {
		ok = 0,
		full = 1,                      // or an id already there, or (add_separator) no free slot left
		bad_argument = 3,
		out_of_memory = 4,
		no_item = 0xb,                 // no item of the id (or index -1)
		slot_taken = 0xc,
		out_of_range = 0x1b,           // an index past the slots in use
	};
};

CIV3_GLOBAL(the_right_click_menu, right_click_menu, ContextMenu);

namespace ui {

// An item of `id` and `text` ("text|after" with '&' before its key letter;
// the caller's string is cut at the '|' and the '&' while it is copied, and
// left cut where the heap fails), then checked (checked) and given the
// icon `icon` (context_menu_set_state) unless none. 0, or ContextMenu's
// error.
int32_t context_menu_add_item(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked,
                              Sprite icon);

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

// An item's constructor (0x00619be0) and clear (0x00619bf0): a free slot,
// of id -1 and nothing else.
MenuItem context_menu_item_construct(rc::Cpu& c, MenuItem self);
void context_menu_item_clear(rc::Cpu& c, MenuItem self);

// The menu's constructor (0x00619c10), the form's then its items' and its
// own fields; its destructor (0x00619d30), which frees its items' texts
// before the form's, and the deleting one (0x00619d10, and 0x0061b780 for
// its surface part), which frees it too where `flags` has bit 0.
ContextMenu context_menu_construct(rc::Cpu& c, ContextMenu self);
void context_menu_destruct(rc::Cpu& c, ContextMenu self);
ContextMenu context_menu_delete(rc::Cpu& c, ContextMenu self, uint32_t flags);
ContextMenu context_menu_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);

// The menu's window made for `owner` (0x00619db0), without the surface's
// markup and with no items; window_create's result.
int32_t context_menu_create(rc::Cpu& c, ContextMenu self, gaddr<Window> owner);

// The menu emptied (0x00619e10): its items, its cursor and its fields but
// the style and the scale of its icons, its hooks menu_hooks'.
void context_menu_reset(rc::Cpu& c, ContextMenu self);

// The items' texts freed and their slots made free (0x0061a410).
void context_menu_clear_items(rc::Cpu& c, ContextMenu self);

// An item added (0x0061a110), unchecked and of no state, then given the
// mark `mark` (MenuItem::marked) where it is there; 0 or
// ContextMenu::no_item.
int32_t context_menu_add_item_and_set_color(rc::Cpu& c, ContextMenu self, int32_t id, gaddr<int8_t> text,
                                            int32_t mark);

// The item at `index` hidden (0x0061a220) or shown again (0x0061a280),
// counted out of or into the rows; 0, or an error for -1 or an index past
// the slots in use.
int32_t context_menu_hide(rc::Cpu& c, ContextMenu self, int32_t index);
int32_t context_menu_show(rc::Cpu& c, ContextMenu self, int32_t index);

// The item of `id` disabled (0x0061a2e0, MenuItem::submenu), checked
// (0x0061a330) or given the icon `icon` (0x0061a380, its row as high as the
// icon's scaled height at least); 0, ContextMenu::no_item, or
// bad_argument for no icon.
int32_t context_menu_disable_item(rc::Cpu& c, ContextMenu self, int32_t id);
int32_t context_menu_check(rc::Cpu& c, ContextMenu self, int32_t id);
int32_t context_menu_set_state(rc::Cpu& c, ContextMenu self, int32_t id, Sprite icon);
// A long menu split into pages (the right-click menu's, whose class's
// fields after the menu's are its scroll), and its More item's hook (cdecl
// (item, menu)), civ3/ui/main_screen_slots.cpp.
void context_menu_split(rc::Cpu& c, ContextMenu self, int32_t first, int32_t last, int32_t count);
uint32_t context_menu_more(rc::Cpu& c, int32_t item, ContextMenu menu);

// The slot of the item of `id` (0x0061af00), searched up to the first free
// one, or -1.
int32_t context_menu_find(rc::Cpu& c, ContextMenu self, int32_t id);

// The menu's text width widened to fit the item at `index` (0x0061af30):
// what is drawn before its text (the check mark, the scaled icon), its text
// and, after a gap on each side, what follows its '|'.
void context_menu_measure_item(rc::Cpu& c, ContextMenu self, int32_t index);

// The text width widened to fit `text` ("text|after", 0x0061b0c0), or
// measured anew from every item where `text` is null.
void context_menu_measure(rc::Cpu& c, ContextMenu self, gaddr<const char> text);

// The item chosen, or -1 where none is or it is disabled (0x0061b200).
int32_t context_menu_chosen(rc::Cpu& c, ContextMenu self);

// A window taken off the modal windows' stack and closed (0x0061a880).
void window_dismiss(rc::Cpu& c, Window self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::context_menu_add_item, context_menu_add_item);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_add_separator, context_menu_add_separator);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_open, context_menu_open);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_item_construct, context_menu_item_construct);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_item_clear, context_menu_item_clear);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_construct, context_menu_construct);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_destruct, context_menu_destruct);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_delete, context_menu_delete);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_surface_delete, context_menu_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_create, context_menu_make_window);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_reset, context_menu_reset);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_clear_items, context_menu_clear_items);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_add_item_and_set_color, context_menu_add_item_and_set_color);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_hide, context_menu_hide);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_show, context_menu_show);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_disable_item, context_menu_disable_item);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_check, context_menu_check);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_set_state, context_menu_set_state);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_split, context_menu_split);
CIV3_NATIVE(cdecl, civ3::ui::context_menu_more, context_menu_more);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_find, context_menu_find);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_measure_item, context_menu_measure_item);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_measure, context_menu_measure);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_chosen, context_menu_chosen);
CIV3_NATIVE(thiscall, civ3::ui::window_dismiss, window_dismiss);
