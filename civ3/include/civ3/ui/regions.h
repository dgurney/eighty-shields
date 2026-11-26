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
static_assert(offsetof(RegionEntryLayout, rect) == 4);
static_assert(offsetof(RegionEntryLayout, detail) == 0x14);
static_assert(offsetof(RegionEntryLayout, id) == 0x18);
static_assert(offsetof(RegionEntryLayout, tooltip) == 0x1c);
static_assert(sizeof(RegionEntryLayout) == 0x20);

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
static_assert(offsetof(RegionMapLayout, hover_id) == 4);
static_assert(offsetof(RegionMapLayout, owner) == 0xc);
static_assert(offsetof(RegionMapLayout, font) == 0x10);
static_assert(offsetof(RegionMapLayout, color) == 0x18);
static_assert(offsetof(RegionMapLayout, timer) == 0x20);
static_assert(offsetof(RegionMapLayout, entries) == 0x50);
static_assert(offsetof(RegionMapLayout, capacity) == 0x54);
static_assert(offsetof(RegionMapLayout, count) == 0x58);
static_assert(offsetof(RegionMapLayout, hover_delay) == 0x5c);
static_assert(sizeof(RegionMapLayout) == 0x60);

struct RegionMap : View<RegionMap, RegionMapLayout> {
	using View::View;
	CIV3_FIELDS(vtable, hover_id, hover_detail, owner, font, unused_14, color, background,
	            timer, entries, capacity, count, hover_delay)
	static constexpr uint32_t timer_at = 0x20;
};

namespace ui {
bool rect_contains(rc::Cpu& c, int32_t x, int32_t y, UiRect rect);
int32_t region_map_at(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	                  gaddr<uint32_t> id, gaddr<uint32_t> detail);
int32_t region_map_at_rect(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	                       gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect);
RegionEntry region_entry_construct(rc::Cpu& c, RegionEntry entry);
void region_entry_clear(rc::Cpu& c, RegionEntry entry);
void region_entry_destruct(rc::Cpu& c, RegionEntry entry);
gaddr<void> region_entry_delete(rc::Cpu& c, RegionEntry entry, uint8_t flags);
void region_map_initialize(rc::Cpu& c, RegionMap map);
void region_map_clear(rc::Cpu& c, RegionMap map);
RegionMap table_construct(rc::Cpu& c, RegionMap map);
void table_destruct(rc::Cpu& c, RegionMap map);
void region_map_reset(rc::Cpu& c, RegionMap map, uint32_t capacity);
void region_map_grow(rc::Cpu& c, RegionMap map);
int32_t region_map_add(rc::Cpu& c, RegionMap map, int32_t id, int32_t detail,
	                  int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> tooltip);

void region_map_show_tip(rc::Cpu& c, RegionMap map, int32_t index);
void region_map_hover(rc::Cpu& c, RegionMap map, int32_t id, int32_t detail, Window owner);
void region_map_hide_tip(rc::Cpu& c, RegionMap map);
void region_map_timer(rc::Cpu& c, int32_t index, RegionMap map);
RegionMap table_delete(rc::Cpu& c, RegionMap map, uint8_t flags);
} // namespace ui
} // namespace civ3

CIV3_NATIVE(cdecl, civ3::ui::rect_contains, rect_contains);
CIV3_NATIVE(thiscall, civ3::ui::region_map_at, region_map_at);
CIV3_NATIVE(thiscall, civ3::ui::region_map_at_rect, region_map_at_rect);

CIV3_NATIVE(thiscall, civ3::ui::region_entry_construct, region_entry_construct);
CIV3_NATIVE(thiscall, civ3::ui::region_entry_clear, region_entry_clear);
CIV3_NATIVE(thiscall, civ3::ui::region_entry_destruct, region_entry_destruct);
CIV3_NATIVE(thiscall, civ3::ui::region_entry_delete, region_entry_delete);
CIV3_NATIVE(thiscall, civ3::ui::region_map_initialize, region_map_initialize);
CIV3_NATIVE(thiscall, civ3::ui::region_map_clear, region_map_clear);
CIV3_NATIVE(thiscall, civ3::ui::table_construct, table_construct);
CIV3_NATIVE(thiscall, civ3::ui::table_destruct, table_destruct);
CIV3_NATIVE(thiscall, civ3::ui::region_map_reset, region_map_reset);
CIV3_NATIVE(thiscall, civ3::ui::region_map_grow, region_map_grow);
CIV3_NATIVE(thiscall, civ3::ui::region_map_add, region_map_add);

CIV3_NATIVE(thiscall, civ3::ui::region_map_show_tip, region_map_show_tip);
CIV3_NATIVE(thiscall, civ3::ui::region_map_hover, region_map_hover);
CIV3_NATIVE(thiscall, civ3::ui::region_map_hide_tip, region_map_hide_tip);
CIV3_NATIVE(cdecl, civ3::ui::region_map_timer, region_map_timer);
CIV3_NATIVE(thiscall, civ3::ui::table_delete, table_delete);
