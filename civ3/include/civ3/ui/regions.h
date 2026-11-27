// The engine's rectangles and hit regions.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/engine/timer.h"

namespace civ3 {
struct Window;
}

namespace civ3 {

struct DrawingFont;
CIV3_GLOBAL(region_tip_font, region_tip_font, gaddr<DrawingFont>);

struct UiRectLayout {
	int32_t left, top, right, bottom;
};
static_assert(offsetof(UiRectLayout, left) == 0);
static_assert(offsetof(UiRectLayout, top) == 4);
static_assert(offsetof(UiRectLayout, right) == 8);
static_assert(offsetof(UiRectLayout, bottom) == 12);
static_assert(sizeof(UiRectLayout) == 16);

struct UiRect : View<UiRect, UiRectLayout> {
	using View::View;
	CIV3_FIELDS(left, top, right, bottom)
};

struct RegionEntryLayout {
	vptr vtable;                       // 0x00
	embed<UiRect> rect;                // 0x04, right and bottom excluded
	int32_t detail;                    // 0x14
	int32_t id;                        // 0x18
	gaddr<int8_t> tooltip;               // 0x1c, owned; null when none
};
// Original RegionEntryLayout.rect = 4.
// Original RegionEntryLayout.detail = 0x14.
// Original RegionEntryLayout.id = 0x18.
// Original RegionEntryLayout.tooltip = 0x1c.
// Original RegionEntryLayout size = 0x20.
struct RegionEntry : View<RegionEntry, RegionEntryLayout> {
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
	using View::View;
	CIV3_FIELDS(vtable, rect, detail, id, tooltip)
};

struct RegionMapLayout {
	vptr vtable;                       // 0x00
	int32_t hover_id, hover_detail;    // 0x04
	gaddr<struct Window> owner;        // 0x0c, the window whose tooltips it shows, set by hover
	gaddr<DrawingFont> font;           // 0x10, the tooltips', or 0 for the default
	uint32_t unused_14;                // 0x14
	int32_t color;                     // 0x18
	uint32_t background;               // 0x1c
	embed<EngineTimer> timer;          // 0x20
	gaddr<RegionEntry> entries;        // 0x50
	int32_t capacity;                  // 0x54, grows by ten
	int32_t count;                     // 0x58
	uint32_t hover_delay;              // 0x5c, milliseconds
};
// Original RegionMapLayout.hover_id = 4.
// Original RegionMapLayout.owner = 0xc.
// Original RegionMapLayout.font = 0x10.
// Original RegionMapLayout.color = 0x18.
// Original RegionMapLayout.timer = 0x20.
// Original RegionMapLayout.entries = 0x50.
// Original RegionMapLayout.capacity = 0x54.
// Original RegionMapLayout.count = 0x58.
// Original RegionMapLayout.hover_delay = 0x5c.
// Original RegionMapLayout size = 0x60.
struct RegionMap : View<RegionMap, RegionMapLayout> {
	using View::View;
	CIV3_FIELDS(vtable, hover_id, hover_detail, owner, font, unused_14, color, background,
	            timer, entries, capacity, count, hover_delay)
	static constexpr uint32_t timer_at = offsetof(Layout, timer);
};

namespace ui {
bool rect_contains(int32_t x, int32_t y, UiRect rect);
int32_t region_map_at(RegionMap map, int32_t x, int32_t y, gaddr<uint32_t> id, gaddr<uint32_t> detail);
int32_t region_map_at_rect(RegionMap map, int32_t x, int32_t y, gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect);
RegionEntry region_entry_construct(RegionEntry entry);
void region_entry_clear(RegionEntry entry);
void region_entry_destruct(RegionEntry entry);
gaddr<void> region_entry_delete(RegionEntry entry, uint8_t flags);
void region_map_initialize(RegionMap map);
void region_map_clear(RegionMap map);
RegionMap table_construct(RegionMap map);
void table_destruct(RegionMap map);
void region_map_reset(RegionMap map, uint32_t capacity);
void region_map_grow(RegionMap map);
int32_t region_map_add(RegionMap map, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> tooltip);

void region_map_show_tip(RegionMap map, int32_t index);
void region_map_hover(RegionMap map, int32_t id, int32_t detail, Window owner);
void region_map_hide_tip(RegionMap map);
void region_map_timer(int32_t index, RegionMap map);
RegionMap table_delete(RegionMap map, uint8_t flags);
} // namespace ui
} // namespace civ3

