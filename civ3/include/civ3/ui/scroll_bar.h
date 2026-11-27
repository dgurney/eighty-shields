#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/native.h"

// The engine scrollbar, including its two arrow buttons.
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
	uint32_t arrow_repeat_interval;              // 0x590
	uint32_t arrow_repeats_per_second;              // 0x594
	int32_t repeating;                 // 0x598
	int32_t drag;                      // 0x59c, -1 when no drag is pending
	int32_t page;                      // 0x5a0, Page Up/Down step
	int32_t repeat_direction;          // 0x5a4
	int32_t initial_delay;             // 0x5a8
	embed<UiRect> thumb;               // 0x5ac
	int32_t repeat_delay;              // 0x5bc
	int32_t button_size;               // 0x5c0
	uint32_t settings[4];              // 0x5c4
	uint8_t pointer_entered;
	uint8_t pad0[3];
	gaddr<Sprite> colors[14];          // 0x5d8
	embed<Button> first;              // 0x610
	embed<Button> last;                // 0xce4
	Code<void(uint32_t, uint32_t)> on_change;                // 0x13b8, cdecl (id, value), or null
	Code<void(uint32_t, uint32_t)> on_drag;
};
struct ScrollBar : View<ScrollBar, ScrollBarLayout> {
	using View::View;
	CIV3_FIELDS(form, background, id, border, minimum, maximum, reversed, position, arrow_repeat_interval, arrow_repeats_per_second,
	            repeating, drag, page, repeat_direction, initial_delay, thumb, repeat_delay, button_size,
	            settings, pointer_entered, colors, first, last, on_change, on_drag)
};

struct ScrollBarImageDefaultsLayout {
	int32_t page;
	uint32_t arrow_repeats_per_second;
	uint32_t arrow_repeat_interval;
	int32_t border;
	int32_t maximum;
	int32_t initial_delay;
	int32_t repeat_delay;
	uint32_t settings[4];
};
static_assert(offsetof(ScrollBarImageDefaultsLayout, settings) == 0x1c);
static_assert(sizeof(ScrollBarImageDefaultsLayout) == 0x2c);

struct ScrollBarImageDefaults : View<ScrollBarImageDefaults, ScrollBarImageDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(page, arrow_repeats_per_second, arrow_repeat_interval, border, maximum, initial_delay, repeat_delay, settings)
};
CIV3_GLOBAL_INIT(the_scroll_bar_image_defaults, scroll_bar_image_defaults, ScrollBarImageDefaults,
                 {2, 0xffffffffu, 250, -1, 100, 247, 247, {7, 2, 255, 248}});
CIV3_GLOBAL(scroll_bar_child, scroll_bar_child, uint32_t);
CIV3_GLOBAL(scroll_bar_keyed, scroll_bar_keyed, uint32_t);

struct ScrollBarLiveDefaultsLayout {
	uint32_t background;
	int32_t minimum;
	gaddr<Sprite> arrows[12];
	uint32_t reserved;
	gaddr<Sprite> thumb;
	gaddr<Sprite> track;
};
struct ScrollBarLiveDefaults : View<ScrollBarLiveDefaults, ScrollBarLiveDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(background, minimum, arrows, thumb, track)
};

CIV3_GLOBAL(the_scroll_bar_live_defaults, scroll_bar_live_defaults, ScrollBarLiveDefaults);
CIV3_GLOBAL(scroll_bar_width, scroll_bar_width, int32_t);
CIV3_GLOBAL(scroll_arrow_sprites, scroll_arrow_sprites, embed<Sprite>[12]);
CIV3_GLOBAL(small_scroll_arrow_sprites, small_scroll_arrow_sprites, embed<Sprite>[12]);
CIV3_GLOBAL(scroll_thumb_sprite, scroll_thumb_sprite, Sprite);
CIV3_GLOBAL(small_scroll_thumb_sprite, small_scroll_thumb_sprite, Sprite);
CIV3_GLOBAL(scroll_track_sprite, scroll_track_sprite, Sprite);
CIV3_GLOBAL(small_scroll_track_sprite, small_scroll_track_sprite, Sprite);

namespace ui {
int32_t scroll_bar_defaults_large();
int32_t scroll_bar_defaults_small();
void scroll_bar_mouse_leave(ScrollBar self, int32_t x, int32_t y);
void scroll_bar_set_range(ScrollBar self, int32_t minimum, int32_t maximum);
void scroll_bar_set_position(ScrollBar self, int32_t position);
void scroll_bar_reset_thumb(ScrollBar self);
void scroll_bar_set_button_size(ScrollBar self, int32_t size);
} // namespace ui
} // namespace civ3

namespace civ3::ui {

civ3::ScrollBar scroll_bar_construct(civ3::ScrollBar self);
uint32_t scroll_bar_reset(civ3::ScrollBar self);
uint32_t scroll_bar_thumb_rect(civ3::ScrollBar self, civ3::UiRect rect);
void scroll_bar_release(civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void scroll_bar_drop(civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);

void scroll_bar_destruct(ScrollBar self);
void scroll_bar_draw(ScrollBar self);
uint32_t scroll_bar_resize(ScrollBar self, int32_t width, int32_t height);
void scroll_bar_mouse_move(ScrollBar self, int32_t x, int32_t y);
void scroll_bar_press(ScrollBar self, int32_t x, int32_t y);
uint32_t scroll_bar_key(ScrollBar self, uint32_t character, uint32_t key);
uint32_t scroll_bar_arrow_repeat(ScrollBar self, uint32_t arrow);
void scroll_bar_arrow_click(ScrollBar self, uint32_t arrow);

uint32_t scroll_bar_create(ScrollBar self, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<Window> parent, int32_t id, uint32_t flags);
uint32_t scroll_bar_create_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id);

} // namespace civ3::ui
