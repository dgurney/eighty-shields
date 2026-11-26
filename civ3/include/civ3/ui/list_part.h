// The list part's defaults. The image provides the initial values for one
// block, and startup initializes the other.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"

namespace civ3 {

// list_part_image_defaults, 0x48 bytes of the image's data.
struct ListPartImageDefaultsLayout {
	int32_t width;                     // 0x00
	uint32_t gap, column_count, most_column_rows, background;
	int32_t colors[3], shadows[3], dx[3], dy[3];
	uint32_t flags;                    // 0x44
};
static_assert(offsetof(ListPartImageDefaultsLayout, background) == 0x10);
static_assert(offsetof(ListPartImageDefaultsLayout, colors) == 0x14);
static_assert(offsetof(ListPartImageDefaultsLayout, dy) == 0x38);
static_assert(offsetof(ListPartImageDefaultsLayout, flags) == 0x44);
static_assert(sizeof(ListPartImageDefaultsLayout) == 0x48);

struct ListPartImageDefaults : View<ListPartImageDefaults, ListPartImageDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(width, gap, column_count, most_column_rows, background, colors, shadows, dx, dy, flags)
};

// list_part_live_defaults, 0x28 bytes of the uninitialised data: the fonts
// among them are list_font_defaults.
struct ListPartLiveDefaultsLayout {
	int32_t height, text_indent;       // 0x00
	uint32_t margin;                   // 0x08
	gaddr<DrawingFont> fonts[3];       // 0x0c
	uint32_t frame_colors[2], unknown_b8, focus_color;
};
static_assert(offsetof(ListPartLiveDefaultsLayout, fonts) == 0x0c);
static_assert(offsetof(ListPartLiveDefaultsLayout, frame_colors) == 0x18);
static_assert(sizeof(ListPartLiveDefaultsLayout) == 0x28);

struct ListPartLiveDefaults : View<ListPartLiveDefaults, ListPartLiveDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(height, text_indent, margin, fonts, frame_colors, unknown_b8, focus_color)
};

CIV3_GLOBAL_INIT(list_image_defaults, list_part_image_defaults, ListPartImageDefaults,
                 {320, 6, 1, 18, 255, {0, -1, -1}, {-1, -1, -1}, {1, 1, 1}, {1, 1, 1}, 3});
CIV3_GLOBAL(list_live_defaults, list_part_live_defaults, ListPartLiveDefaults);

namespace ui {
// The name list's clear as the original inlines it (list_part.cpp).
void name_list_clear_inline(rc::Cpu& c, NameList rows);
ListBoxBase list_part_construct(rc::Cpu& c, ListBoxBase self);
void list_part_destruct(rc::Cpu& c, ListBoxBase self);
ListBoxBase list_part_delete(rc::Cpu& c, ListBoxBase self, uint8_t flags);
void list_part_reset(rc::Cpu& c, ListBoxBase self);
uint32_t list_part_prepare(rc::Cpu& c, ListBoxBase self);
uint32_t list_part_set_bounds(rc::Cpu& c, ListBoxBase self, int32_t x, int32_t y, int32_t width, int32_t height,
                           int32_t bytes);
uint32_t list_part_set_bounds_rect(rc::Cpu& c, ListBoxBase self, UiRect rect, int32_t bytes);
uint32_t list_part_set_allocation(rc::Cpu& c, ListBoxBase self, int32_t bytes);
uint32_t list_part_set_arena(rc::Cpu& c, ListBoxBase self, gaddr<Arena> arena);
uint32_t choice_list_add(rc::Cpu& c, ListBoxBase self, gaddr<const char> text, int32_t id);
} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::list_part_construct, list_part_construct);
CIV3_NATIVE(thiscall, civ3::ui::list_part_destruct, list_part_destruct);
CIV3_NATIVE(thiscall, civ3::ui::list_part_delete, list_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::list_part_reset, list_part_reset);
CIV3_NATIVE(thiscall, civ3::ui::list_part_prepare, list_part_prepare);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_bounds, list_part_set_bounds);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_bounds_rect, list_part_set_bounds_rect);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_allocation, list_part_set_allocation);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_arena, list_part_set_arena);
CIV3_NATIVE(thiscall, civ3::ui::choice_list_add, choice_list_add);
