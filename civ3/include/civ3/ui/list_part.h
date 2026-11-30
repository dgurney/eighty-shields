#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"

// The list part's defaults. The image provides the initial values for one
// block, and startup initializes the other.
namespace civ3 {

// list_part_image_defaults, 0x48 bytes of the image's data.
struct ListPartImageDefaults {
	int32_t width;                     // 0x00
	uint32_t gap, column_count, most_column_rows, background;
	int32_t colors[3], shadows[3], dx[3], dy[3];
	uint32_t flags;                    // 0x44
	CIV3_FIELDS(width, gap, column_count, most_column_rows, background, colors, shadows, dx, dy, flags)
};
static_assert(offsetof(ListPartImageDefaults, background) == 0x10);
static_assert(offsetof(ListPartImageDefaults, colors) == 0x14);
static_assert(offsetof(ListPartImageDefaults, dy) == 0x38);
static_assert(offsetof(ListPartImageDefaults, flags) == 0x44);
static_assert(sizeof(ListPartImageDefaults) == 0x48);

// list_part_live_defaults, 0x28 bytes of the uninitialised data: the fonts
// among them are list_font_defaults.
struct ListPartLiveDefaults {
	int32_t height, text_indent;       // 0x00
	uint32_t margin;                   // 0x08
	DrawingFont* fonts[3];       // 0x0c
	uint32_t frame_colors[2], unknown_b8, focus_color;
	CIV3_FIELDS(height, text_indent, margin, fonts, frame_colors, unknown_b8, focus_color)
};

namespace ui {
// The name list's clear as the original inlines it (list_part.cpp).
void name_list_clear_inline(NameList* rows);
ListBoxBase* list_part_construct(ListBoxBase* self);
void list_part_destruct(ListBoxBase* self);
ListBoxBase* list_part_delete(ListBoxBase* self, uint8_t flags);
void list_part_reset(ListBoxBase* self);
uint32_t list_part_prepare(ListBoxBase* self);
uint32_t list_part_set_bounds(ListBoxBase* self, int32_t x, int32_t y, int32_t width, int32_t height, int32_t bytes);
uint32_t list_part_set_bounds_rect(ListBoxBase* self, UiRect* rect, int32_t bytes);
uint32_t list_part_set_allocation(ListBoxBase* self, int32_t bytes);
uint32_t list_part_set_arena(ListBoxBase* self, Arena* arena);
uint32_t choice_list_add(ListBoxBase* self, gaddr<const char> text, int32_t id);
} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t scroll_bar_width_init();

} // namespace civ3::ui
