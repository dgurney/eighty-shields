// The engine scrollbar, including its two arrow buttons.
#pragma once

#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"

namespace civ3 {

struct ScrollBarLayout {
	embed<Form> form;                  // 0x000
	uint32_t background;               // 0x574
	int32_t id;                        // 0x578
	int32_t border;                    // 0x57c, -1 without the inset
	int32_t minimum;                   // 0x580, sorted bounds
	int32_t maximum;                   // 0x584
	int32_t reversed;                  // 0x588, caller gave descending bounds
	int32_t position;                  // 0x58c, internal increasing position
	uint32_t track_image;              // 0x590
	uint32_t thumb_image;              // 0x594
	int32_t repeating;                 // 0x598
	int32_t drag;                      // 0x59c, -1 when no drag is pending
	int32_t page;                      // 0x5a0, Page Up/Down step
	int32_t repeat_direction;          // 0x5a4
	int32_t initial_delay;             // 0x5a8
	embed<UiRect> thumb;               // 0x5ac
	int32_t repeat_delay;              // 0x5bc
	int32_t button_size;               // 0x5c0
	uint32_t settings[4];              // 0x5c4
	uint8_t unknown_5d4;
	uint8_t pad0[3];
	uint32_t colors[14];               // 0x5d8
	embed<Button> first;              // 0x610
	embed<Button> last;                // 0xce4
	uint32_t on_change;                // 0x13b8, cdecl (id, value), or null
	uint32_t unknown_13bc;
};
static_assert(offsetof(ScrollBarLayout, background) == 0x574);
static_assert(offsetof(ScrollBarLayout, id) == 0x578);
static_assert(offsetof(ScrollBarLayout, border) == 0x57c);
static_assert(offsetof(ScrollBarLayout, minimum) == 0x580);
static_assert(offsetof(ScrollBarLayout, maximum) == 0x584);
static_assert(offsetof(ScrollBarLayout, reversed) == 0x588);
static_assert(offsetof(ScrollBarLayout, position) == 0x58c);
static_assert(offsetof(ScrollBarLayout, repeating) == 0x598);
static_assert(offsetof(ScrollBarLayout, drag) == 0x59c);
static_assert(offsetof(ScrollBarLayout, page) == 0x5a0);
static_assert(offsetof(ScrollBarLayout, repeat_direction) == 0x5a4);
static_assert(offsetof(ScrollBarLayout, initial_delay) == 0x5a8);
static_assert(offsetof(ScrollBarLayout, thumb) == 0x5ac);
static_assert(offsetof(ScrollBarLayout, repeat_delay) == 0x5bc);
static_assert(offsetof(ScrollBarLayout, button_size) == 0x5c0);
static_assert(offsetof(ScrollBarLayout, first) == 0x610);
static_assert(offsetof(ScrollBarLayout, last) == 0xce4);
static_assert(offsetof(ScrollBarLayout, on_change) == 0x13b8);
static_assert(sizeof(ScrollBarLayout) == 0x13c0);

struct ScrollBar : View<ScrollBar, ScrollBarLayout> {
	using View::View;
	CIV3_FIELDS(form, background, id, border, minimum, maximum, reversed, position, track_image, thumb_image,
	            repeating, drag, page, repeat_direction, initial_delay, thumb, repeat_delay, button_size,
	            settings, colors, first, last, on_change)
};

namespace ui {
void scroll_bar_set_range(rc::Cpu& c, ScrollBar self, int32_t minimum, int32_t maximum);
void scroll_bar_set_position(rc::Cpu& c, ScrollBar self, int32_t position);
void scroll_bar_reset_thumb(rc::Cpu& c, ScrollBar self);
void scroll_bar_set_button_size(rc::Cpu& c, ScrollBar self, int32_t size);
} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_set_range, scroll_bar_set_range);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_set_position, scroll_bar_set_position);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_reset_thumb, scroll_bar_reset_thumb);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_set_button_size, scroll_bar_set_button_size);
