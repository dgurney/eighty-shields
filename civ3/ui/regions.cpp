#include "civ3/ui/regions.h"
#include "civ3/crt/runtime.h"

#include <cstring>

CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(table_construct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(timer_configure_method);
CIV3_HAND_WRITTEN(timer_start_window);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(region_map_show_tip);

namespace civ3::ui {

bool rect_contains(rc::Cpu&, int32_t x, int32_t y, UiRect rect) {
	return x >= rect.left() && x < rect.right() && y >= rect.top() && y < rect.bottom();
}

namespace {

int32_t hit(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	        gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect) {
	// Later regions cover earlier ones, including for tooltip hit testing.
	for (int32_t i = map.count(); i > 0;) {
		const RegionEntry entry = map.entries()[--i];
		if (!rect_contains(c, x, y, entry.rect())) continue;
		if (id.addr) rc::wr32(c.mem, id.addr, entry.id());
		if (detail.addr) rc::wr32(c.mem, detail.addr, entry.detail());
		if (rect) {
			rect.left() = entry.rect().left();
			rect.top() = entry.rect().top();
			rect.right() = entry.rect().right();
			rect.bottom() = entry.rect().bottom();
		}
		return i;
	}
	return -1;
}

} // namespace

int32_t region_map_at(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	                  gaddr<uint32_t> id, gaddr<uint32_t> detail) {
	return hit(c, map, x, y, id, detail, UiRect(c, 0));
}

int32_t region_map_at_rect(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	                       gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect) {
	return hit(c, map, x, y, id, detail, rect);
}


RegionEntry region_entry_construct(rc::Cpu&, RegionEntry entry) {
	entry.vtable() = globals::region_entry_vtable;
	entry.tooltip() = 0;
	return entry;
}

void region_entry_clear(rc::Cpu& c, RegionEntry entry) {
	if (!rc::rd32(c.mem, globals::region_entries_moving) && entry.tooltip()) {
		direct<crt::free>(c, gaddr<void>{entry.tooltip().get()});
		entry.tooltip() = 0;
	}
}

void region_entry_destruct(rc::Cpu& c, RegionEntry entry) {
	entry.vtable() = globals::region_entry_vtable;
	direct<region_entry_clear>(c, entry);
}

uint32_t region_entry_delete(rc::Cpu& c, RegionEntry entry, uint8_t flags) {
	uint32_t block = entry.addr;
	if (flags & 2) {
		block -= 4;
		const int32_t count = static_cast<int32_t>(rc::rd32(c.mem, block));
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>{entry.addr}, 0x20, count,
		                                          entries::region_entry_destruct);
	} else direct<region_entry_destruct>(c, entry);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>{block});
	return block;
}

void region_map_initialize(rc::Cpu& c, RegionMap map) {
	map.capacity() = 0;
	map.count() = 0;
	map.entries() = 0;
	map.owner() = 0;
	map.font() = 0;
	map.unused_14() = 0;
	map.color() = -1;
	map.background() = 0;
	map.hover_id() = -1;
	map.hover_detail() = -1;
	call_method(c, civ3_timer_reset, map.timer().addr);
}

void region_map_clear(rc::Cpu& c, RegionMap map) {
	if (map.entries()) {
		call_virtual(c, map.entries().get(), 0, {3});
		map.entries() = 0;
	}
	direct<region_map_initialize>(c, map);
}

RegionMap table_construct(rc::Cpu& c, RegionMap map) {
	call_method(c, civ3_timer_construct, map.timer().addr);
	map.vtable() = globals::region_map_vtable;
	map.hover_delay() = 1000;
	direct<region_map_initialize>(c, map);
	return map;
}

void table_destruct(rc::Cpu& c, RegionMap map) {
	map.vtable() = globals::region_map_vtable;
	direct<region_map_clear>(c, map);
	call_method(c, civ3_timer_destruct, map.timer().addr);
}

namespace {
gaddr<RegionEntry> allocate(rc::Cpu& c, uint32_t count) {
	const gaddr<void> block = direct<crt::operator_new>(c, count * 0x20 + 4);
	if (!block.addr) return {0};
	rc::wr32(c.mem, block.addr, count);
	const gaddr<RegionEntry> result{block.addr + 4};
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>{result.addr}, 0x20,
	                                          static_cast<int32_t>(count),
	                                          entries::region_entry_construct,
	                                          entries::region_entry_destruct);
	// The constructor sets the vtable and the tooltip: the rectangle, the
	// detail and the id keep what the block held, which may be pointers into
	// frames that are gone (a freed block's). Nothing reads an entry past the
	// map's count (hit and region_map_grow stop at it, and show_tip's index
	// is hit's) before region_map_add writes them all.
	for (uint32_t i = 0; i < count; ++i)
		for (uint32_t at = offsetof(RegionEntryLayout, rect); at < offsetof(RegionEntryLayout, tooltip); at += 4)
			frame_pointer_left(c, result.addr + 0x20 * i + at);
	return result;
}
}

void region_map_reset(rc::Cpu& c, RegionMap map, uint32_t capacity) {
	direct<region_map_clear>(c, map);
	const gaddr<RegionEntry> array = allocate(c, capacity);
	map.entries().set(array.addr);
	if (array.addr) {
		map.capacity() = static_cast<int32_t>(capacity);
		map.count() = 0;
	}
}

void region_map_grow(rc::Cpu& c, RegionMap map) {
	map.capacity() += 10;
	const gaddr<RegionEntry> array = allocate(c, map.capacity());
	for (int32_t i = 0; i < map.count(); ++i) {
		const RegionEntry old = map.entries()[i], next(c, array.addr + 0x20 * i);
		next.rect().left() = old.rect().left();
		next.rect().top() = old.rect().top();
		next.rect().right() = old.rect().right();
		next.rect().bottom() = old.rect().bottom();
		next.detail() = old.detail();
		next.id() = old.id();
		next.tooltip() = old.tooltip();
	}
	// Ownership follows the copied records; old-array destruction keeps
	// their strings alive until the new records are cleared.
	rc::wr32(c.mem, globals::region_entries_moving, 1);
	if (map.entries()) call_virtual(c, map.entries().get(), 0, {3});
	rc::wr32(c.mem, globals::region_entries_moving, 0);
	map.entries().set(array.addr);
}

int32_t region_map_add(rc::Cpu& c, RegionMap map, int32_t id, int32_t detail,
	                  int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> tooltip) {
	if (map.count() >= map.capacity()) direct<region_map_grow>(c, map);
	const int32_t index = map.count();
	map.count() += 1;
	const RegionEntry entry = map.entries()[index];
	direct<region_entry_clear>(c, entry);
	entry.rect().left() = x;
	entry.rect().top() = y;
	entry.rect().right() = static_cast<int32_t>(static_cast<uint32_t>(x) + static_cast<uint32_t>(width));
	entry.rect().bottom() = static_cast<int32_t>(static_cast<uint32_t>(y) + static_cast<uint32_t>(height));
	entry.id() = id;
	entry.detail() = detail;
	if (tooltip.addr) {
		const char* source = reinterpret_cast<const char*>(c.mem + tooltip.addr);
		const uint32_t bytes = std::strlen(source) + 1;
		const gaddr<void> copy = direct<crt::malloc>(c, bytes);
		entry.tooltip().set(copy.addr);
		if (!copy.addr) return 4;
		civ3::guest_copy(c.mem, copy.addr, source, bytes);
	}
	return index;
}

// show_tip(index): the tooltip of the entry `index` shown at its rectangle
// on the screen, in the map's font (or the tooltips' default, or the
// engine's), colour and background, once the hover's timer has run out; not
// without an owner or a tooltip. The rectangle and the point the owner
// turns into screen coordinates are locals whose addresses it passes on.
void region_map_show_tip(rc::Cpu& c, RegionMap map, int32_t index) {
	call_method(c, civ3_timer_stop, map.timer().addr);
	if (!map.owner()) return;
	const RegionEntry entry = map.entries()[index];
	if (!entry.tooltip()) return;
	const UiRect rect(c, c.esp - 0x10);
	const uint32_t x = c.esp - 0x18, y = c.esp - 0x14;
	rect.left() = entry.rect().left();
	rect.top() = entry.rect().top();
	rect.right() = entry.rect().right();
	rect.bottom() = entry.rect().bottom();
	rc::wr32(c.mem, x, 0);
	rc::wr32(c.mem, y, 0);
	method_at(c, 0x20, civ3_window_to_screen, map.owner(), {x, y});
	const int32_t dx = static_cast<int32_t>(rc::rd32(c.mem, x)), dy = static_cast<int32_t>(rc::rd32(c.mem, y));
	rect.left() += dx;
	rect.top() += dy;
	rect.right() += dx;
	rect.bottom() += dy;
	uint32_t font = map.font();
	if (!font) font = rc::rd32(c.mem, globals::region_tip_font);
	if (!font) font = rc::rd32(c.mem, globals::default_font);
	rc::wr32(c.mem, globals::ui_defaults, font);
	rc::wr32(c.mem, globals::ui_defaults + 0x10, static_cast<uint32_t>(map.color().get()));
	rc::wr32(c.mem, globals::text_back_color, map.background());
	method_at(c, 0x20, civ3_window_show_tip, map.owner(), {static_cast<uint32_t>(entry.tooltip().get()), rect.addr});
}

// hover(id, detail, owner): the pointer over the entry of `id` and
// `detail`, in `owner`: the timer started that shows its tooltip, if it has
// one, and the entry noted. The owner is kept also without one.
void region_map_hover(rc::Cpu& c, RegionMap map, int32_t id, int32_t detail, uint32_t owner) {
	map.owner() = owner;
	for (int32_t i = 0; i < map.count(); ++i) {
		const RegionEntry entry = map.entries()[i];
		if (entry.id() != id || entry.detail() != detail) continue;
		if (entry.tooltip()) {
			call_method(c, civ3_timer_configure_method, map.timer().addr,
			            {entries::region_map_timer, static_cast<uint32_t>(i), map.addr, map.hover_delay(), 5});
			call_method(c, civ3_timer_start_window, map.timer().addr);
		}
		map.hover_id() = id;
		map.hover_detail() = detail;
		return;
	}
}

// hide_tip(): the hover's timer stopped and the tooltip hidden, unless no
// entry is hovered.
void region_map_hide_tip(rc::Cpu& c, RegionMap map) {
	if (map.hover_id() == -1 && map.hover_detail() == -1) return;
	call_method(c, civ3_timer_stop, map.timer().addr);
	call(c, civ3_tooltip_hide);
	map.hover_id() = -1;
	map.hover_detail() = -1;
}

uint32_t table_delete(rc::Cpu& c, RegionMap map, uint8_t flags) {
	direct<table_destruct>(c, map);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(map.addr));
	return map.addr;
}

} // namespace civ3::ui

// The hover timer's callback (index, map).
CIV3_CDECL(region_map_timer) {
	if (A(1)) civ3::call_method(c, civ3_region_map_show_tip, A(1), {A(0)});
	return c.eax;
}

CIV3_ADAPTER(region_map_show_tip, civ3::ui::region_map_show_tip);
CIV3_ADAPTER(region_map_hover, civ3::ui::region_map_hover);
CIV3_ADAPTER(region_map_hide_tip, civ3::ui::region_map_hide_tip);
CIV3_ADAPTER(table_delete, civ3::ui::table_delete);

CIV3_ADAPTER(rect_contains, civ3::ui::rect_contains);
CIV3_ADAPTER(region_map_at, civ3::ui::region_map_at);
CIV3_ADAPTER(region_map_at_rect, civ3::ui::region_map_at_rect);

CIV3_ADAPTER(region_entry_construct, civ3::ui::region_entry_construct);
CIV3_ADAPTER(region_entry_clear, civ3::ui::region_entry_clear);
CIV3_ADAPTER(region_entry_destruct, civ3::ui::region_entry_destruct);
CIV3_ADAPTER(region_entry_delete, civ3::ui::region_entry_delete);
CIV3_ADAPTER(region_map_initialize, civ3::ui::region_map_initialize);
CIV3_ADAPTER(region_map_clear, civ3::ui::region_map_clear);
CIV3_ADAPTER(table_construct, civ3::ui::table_construct);
CIV3_ADAPTER(table_destruct, civ3::ui::table_destruct);
CIV3_ADAPTER(region_map_reset, civ3::ui::region_map_reset);
CIV3_ADAPTER(region_map_grow, civ3::ui::region_map_grow);
CIV3_ADAPTER(region_map_add, civ3::ui::region_map_add);
