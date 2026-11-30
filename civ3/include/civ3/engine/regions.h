// The engine's rectangles and hit regions.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/timer.h"
#include "jgl/rect.h"

namespace civ3 {

struct Window;
struct DrawingFont;

using UiRect = jgl::Rect;

struct RegionEntry {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	UiRect rect;                // 0x04, right and bottom excluded
	int32_t detail;                    // 0x14
	int32_t id;                        // 0x18
	int8_t* tooltip;               // 0x1c, owned; null when none
	virtual void delete_with(uint32_t);
	CIV3_FIELDS(vtable, rect, detail, id, tooltip)
};
// Original RegionEntry.rect = 4.

struct RegionMap {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t hover_id, hover_detail;    // 0x04
	struct Window* owner;        // 0x0c, the window whose tooltips it shows, set by hover
	DrawingFont* font;           // 0x10, the tooltips', or 0 for the default
	uint32_t unused_14;                // 0x14
	int32_t color;                     // 0x18
	uint32_t background;               // 0x1c
	EngineTimer timer;          // 0x20
	RegionEntry* entries;        // 0x50
	int32_t capacity;                  // 0x54, grows by ten
	int32_t count;                     // 0x58
	uint32_t hover_delay;              // 0x5c, milliseconds
	CIV3_FIELDS(vtable, hover_id, hover_detail, owner, font, unused_14, color, background,
	            timer, entries, capacity, count, hover_delay)
	static const uint32_t timer_at;
};
inline constexpr uint32_t RegionMap::timer_at = offsetof(RegionMap, timer);
// Original RegionMap.hover_id = 4.

} // namespace civ3
