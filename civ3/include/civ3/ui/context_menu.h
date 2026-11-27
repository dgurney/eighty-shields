#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"

// Modal right-click / dropdown context menu.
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

// Menu item (0x1c bytes): text split at '|', with '&' stripped for its mnemonic key.
struct MenuItemLayout {
	gaddr<int8_t> text;                // 0x00, heap string, or null for a free slot
	gaddr<int8_t> after_bar;           // 0x04, text after '|' (shortcut), or null
	int32_t id;                        // 0x08, -1 for none
	uint32_t flags;                    // 0x0c, MenuItem::Flag
	gaddr<int8_t> key;                 // 0x10, mnemonic letter after '&', or null
	gaddr<Sprite> icon;                // 0x14
	int32_t marked;                    // 0x18, 1 uses menu_item_colors
};
struct MenuItem : View<MenuItem, MenuItemLayout> {
	using View::View;
	CIV3_FIELDS(text, after_bar, id, flags, key, icon, marked)

	enum Flag : uint32_t {
		used = 0x1,                    // visible (counted by 0x0061a220 / 0x0061a280)
		submenu = 0x2,                 // disabled / submenu (set by 0x0061a2e0)
		separator = 0x4,
		checked = 0x8,
		has_icon = 0x10,
	};
};

struct ContextMenu;
using ContextMenuItemDrawHook = Code<void(gaddr<ContextMenu>, uint32_t, UiRect)>;
using ContextMenuDrawHook = Code<void(gaddr<ContextMenu>)>;

struct ContextMenuDrawHooksLayout {
	ContextMenuItemDrawHook item;
	ContextMenuDrawHook menu;
};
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
	int32_t unknown_2178;              // 0x2178
	int32_t run_flag;                  // 0x217c, modal loop flag passed to open
	Code<uint32_t(int32_t, gaddr<void>)> hook; // 0x2180, cdecl (item, menu)
	int32_t count;                     // 0x2184, slots in use (including separators)
	int32_t text_width;                // 0x2188
	int32_t row_height;                // 0x218c
	int32_t chosen;                    // 0x2190, chosen item index or -1
	int32_t rows;                      // 0x2194
	gaddr<Window> owner;               // 0x2198
	uint8_t dirty;                     // 0x219c, needs layout
	uint8_t pad3[0x21a0 - 0x219d];
	int32_t icon_scale_x;              // 0x21a0
	int32_t icon_scale_y;              // 0x21a4
	int32_t icon_scale;                // 0x21a8
	// cdecl draw hooks initialized from menu_hooks.
	ContextMenuItemDrawHook item_hook; // 0x21ac
	ContextMenuDrawHook draw_hook;     // 0x21b0
};
struct ContextMenu : View<ContextMenu, ContextMenuLayout> {
	using View::View;
	CIV3_FIELDS(form, style, items, unknown_2178, run_flag, hook, count, text_width, row_height, chosen, rows, owner,
	            dirty, icon_scale_x, icon_scale_y, icon_scale, item_hook, draw_hook)
	CIV3_VIRTUAL(mouse_released, 0x7c, uint32_t(int32_t, int32_t))

	static constexpr int32_t capacity = 0x100;
	static constexpr uint32_t from_right = 0x2;

	enum Error : int32_t {
		ok = 0,
		full = 1,
		bad_argument = 3,
		out_of_memory = 4,
		no_item = 0xb,
		slot_taken = 0xc,
		out_of_range = 0x1b,
	};
};

CIV3_GLOBAL(the_right_click_menu, right_click_menu, ContextMenu);

namespace ui {

// Adds an item ("text|shortcut" with '&' mnemonic), returning ContextMenu::Error.
int32_t context_menu_add_item(ContextMenu self, int32_t id, gaddr<int8_t> text, bool checked, Sprite icon);
int32_t context_menu_add_separator(ContextMenu self, int32_t id);
// Lays out and runs the modal menu at (x, y); returns the chosen item or -1.
int32_t context_menu_open(ContextMenu self, int32_t x, int32_t y, int32_t flag);

// 0x00619be0 / 0x00619bf0
MenuItem context_menu_item_construct(MenuItem self);
void context_menu_item_clear(MenuItem self);

// 0x00619c10 / 0x00619d30 / 0x00619d10 / 0x0061b780
ContextMenu context_menu_construct(ContextMenu self);
void context_menu_destruct(ContextMenu self);
ContextMenu context_menu_delete(ContextMenu self, uint32_t flags);
ContextMenu context_menu_surface_delete(Surface surface, uint32_t flags);

// 0x00619db0
int32_t context_menu_create(ContextMenu self, gaddr<Window> owner);
// 0x00619e10
void context_menu_reset(ContextMenu self);
// 0x0061a410
void context_menu_clear_items(ContextMenu self);
// 0x0061a110
int32_t context_menu_add_item_and_set_color(ContextMenu self, int32_t id, gaddr<int8_t> text, int32_t mark);

// 0x0061a220 / 0x0061a280
int32_t context_menu_hide(ContextMenu self, int32_t index);
int32_t context_menu_show(ContextMenu self, int32_t index);

// 0x0061a2e0 / 0x0061a330 / 0x0061a380
int32_t context_menu_disable_item(ContextMenu self, int32_t id);
int32_t context_menu_check(ContextMenu self, int32_t id);
int32_t context_menu_set_state(ContextMenu self, int32_t id, Sprite icon);
// Paginates a long right-click menu and handles its "More" item hook.
void context_menu_split(ContextMenu self, int32_t first, int32_t last, int32_t count);
uint32_t context_menu_more(int32_t item, ContextMenu menu);

// 0x0061af00
int32_t context_menu_find(ContextMenu self, int32_t id);
// 0x0061af30
void context_menu_measure_item(ContextMenu self, int32_t index);
// 0x0061b0c0
void context_menu_measure(ContextMenu self, gaddr<const char> text);
// 0x0061b200
int32_t context_menu_chosen(ContextMenu self);
// 0x0061a880
void window_dismiss(Window self);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

void context_menu_draw(civ3::ContextMenu self);
void context_menu_draw_item(ContextMenu self, int32_t index, uint32_t blit);

void context_menu_change_chosen(ContextMenu self, int32_t old, int32_t chosen);
void context_menu_hover(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_move(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_down(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_up(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_down(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_up(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_key_down(ContextMenu self, int32_t ch, uint32_t key);

} // namespace civ3::ui
