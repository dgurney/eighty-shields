#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"
#include "civ3/crt/runtime.h"


namespace civ3::ui {

bool rect_contains(rc::Cpu&, int32_t x, int32_t y, UiRect rect) {
	return x >= rect.left() && x < rect.right() && y >= rect.top() && y < rect.bottom();
}

namespace {

CIV3_GLOBAL(region_entries_moving, region_entries_moving, uint32_t);
CIV3_GLOBAL(text_back_color, text_back_color, uint32_t);

int32_t hit(rc::Cpu& c, RegionMap map, int32_t x, int32_t y,
	        gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect) {
	// Later regions cover earlier ones, including for tooltip hit testing.
	for (int32_t i = map.count(); i > 0;) {
		const RegionEntry entry = map.entries()[--i];
		if (!rect_contains(c, x, y, entry.rect())) continue;
		if (id.addr) deref(c, id) = static_cast<uint32_t>(entry.id().get());
		if (detail.addr) deref(c, detail) = static_cast<uint32_t>(entry.detail().get());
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
	entry.vtable() = CIV3_VTABLE(region_entry_vtable);
	entry.tooltip() = 0;
	return entry;
}

void region_entry_clear(rc::Cpu& c, RegionEntry entry) {
	if (!region_entries_moving(c) && entry.tooltip()) {
		direct<crt::free>(c, gaddr<void>{entry.tooltip().get()});
		entry.tooltip() = 0;
	}
}

void region_entry_destruct(rc::Cpu& c, RegionEntry entry) {
	entry.vtable() = CIV3_VTABLE(region_entry_vtable);
	direct<region_entry_clear>(c, entry);
}

uint32_t region_entry_delete(rc::Cpu& c, RegionEntry entry, uint8_t flags) {
	uint32_t block = entry.addr;
	if (flags & 2) {
		block -= sizeof(int32_t);
		const int32_t count = Bytes(c, block).at<int32_t>(0).get();
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>{entry.addr}, elem_size<RegionEntry>, count,
		                                          code_of<&region_entry_destruct>().addr);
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
	civ3::direct<civ3::engine::timer_reset>(c, map.timer());
}

void region_map_clear(rc::Cpu& c, RegionMap map) {
	if (map.entries()) {
		map.entries()[0].delete_with(c, 3u);
		map.entries() = 0;
	}
	direct<region_map_initialize>(c, map);
}

RegionMap table_construct(rc::Cpu& c, RegionMap map) {
	civ3::direct<civ3::engine::timer_construct>(c, map.timer());
	map.vtable() = CIV3_VTABLE(region_map_vtable);
	map.hover_delay() = 1000;
	direct<region_map_initialize>(c, map);
	return map;
}

void table_destruct(rc::Cpu& c, RegionMap map) {
	map.vtable() = CIV3_VTABLE(region_map_vtable);
	direct<region_map_clear>(c, map);
	civ3::direct<civ3::engine::timer_destruct>(c, map.timer());
}

namespace {
gaddr<RegionEntry> allocate(rc::Cpu& c, uint32_t count) {
	const gaddr<void> block = direct<crt::operator_new>(c, count * elem_size<RegionEntry> + sizeof(int32_t));
	if (!block.addr) return {0};
	Bytes(c, block).at<int32_t>(0) = static_cast<int32_t>(count);
	const gaddr<RegionEntry> result = (Bytes(c, block) + sizeof(int32_t)).ptr<RegionEntry>();
	direct<crt::eh_vector_constructor_iterator>(c, result.as<void>(), elem_size<RegionEntry>,
	                                          static_cast<int32_t>(count),
	                                          code_of<&region_entry_construct>().addr,
	                                          code_of<&region_entry_destruct>().addr);
	// The constructor sets the vtable and the tooltip: the rectangle, the
	// detail and the id keep what the block held, which may be pointers into
	// frames that are gone (a freed block's). Nothing reads an entry past the
	// map's count (hit and region_map_grow stop at it, and show_tip's index
	// is hit's) before region_map_add writes them all.
	const Array<RegionEntry, 0> entries(Bytes(c, result).mem, result.addr);
	for (uint32_t i = 0; i < count; ++i)
		for (uint32_t at = offsetof(RegionEntryLayout, rect); at < offsetof(RegionEntryLayout, tooltip); at += sizeof(uint32_t))
			frame_pointer_left(c, entries[i].addr + at);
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
	const Array<RegionEntry, 0> entries(map.mem, array.addr);
	for (int32_t i = 0; i < map.count(); ++i) {
		const RegionEntry old = map.entries()[i], next = entries[i];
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
	region_entries_moving(c) = 1;
	if (map.entries()) map.entries()[0].delete_with(c, 3u);
	region_entries_moving(c) = 0;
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
		const Bytes source(c, tooltip);
		const uint32_t bytes = static_cast<uint32_t>(source.str().size()) + 1;
		const gaddr<void> copy = direct<crt::malloc>(c, bytes);
		entry.tooltip().set(copy.addr);
		if (!copy.addr) return 4;
		Bytes(c, copy).copy(source, bytes);
	}
	return index;
}

// show_tip(index): the tooltip of the entry `index` shown at its rectangle
// on the screen, in the map's font (or the tooltips' default, or the
// engine's), colour and background, once the hover's timer has run out; not
// without an owner or a tooltip. The rectangle and the point the owner
// turns into screen coordinates are locals whose addresses it passes on.
void region_map_show_tip(rc::Cpu& c, RegionMap map, int32_t index) {
	civ3::direct<civ3::engine::timer_stop>(c, map.timer());
	if (!map.owner()) return;
	const RegionEntry entry = map.entries()[index];
	if (!entry.tooltip()) return;
	const UiRect rect = civ3::Frame(c).local<UiRect>(0x10);
	const Local<int32_t> x = Frame(c).local<int32_t>(0x18);
	const Local<int32_t> y = Frame(c).local<int32_t>(0x14);
	rect.left() = entry.rect().left();
	rect.top() = entry.rect().top();
	rect.right() = entry.rect().right();
	rect.bottom() = entry.rect().bottom();
	x.set(0);
	y.set(0);
	civ3::direct_at<civ3::engine::window_to_screen>(c, 0x20, civ3::Window(c, map.owner()), x.ptr().addr,
		y.ptr().addr);
	const int32_t dx = x.get(), dy = y.get();
	rect.left() += dx;
	rect.top() += dy;
	rect.right() += dx;
	rect.bottom() += dy;
	uint32_t font = map.font();
	if (!font) font = region_tip_font(c).get();
	if (!font) font = default_font_ptr(c).get();
	engine::window_system(c).tooltip_font().set(font);
	engine::window_system(c).tooltip_background() = static_cast<uint32_t>(map.color().get());
	text_back_color(c) = map.background().get();
	civ3::direct_at<civ3::engine::window_show_tip>(c, 0x20, civ3::Window(c, map.owner()),
		static_cast<uint32_t>(entry.tooltip().get()), civ3::UiRect(c, rect.addr));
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
			civ3::direct<civ3::engine::timer_configure_method>(c, map.timer(),
				civ3::TimerMethod(code_of<&region_map_timer>().addr), static_cast<uint32_t>(i), map.addr,
				map.hover_delay(), 5);
			civ3::direct<civ3::engine::timer_start_window>(c, map.timer());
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
	civ3::direct<civ3::engine::timer_stop>(c, map.timer());
	civ3::direct<civ3::engine::tooltip_hide>(c);
	map.hover_id() = -1;
	map.hover_detail() = -1;
}

uint32_t table_delete(rc::Cpu& c, RegionMap map, uint8_t flags) {
	direct<table_destruct>(c, map);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(map.addr));
	return map.addr;
}

// The hover timer's callback (index, map).
void region_map_timer(rc::Cpu& c, int32_t index, RegionMap map) {
	if (map) direct<region_map_show_tip>(c, map, index);
}

} // namespace civ3::ui

CIV3_ADAPTER(region_map_timer, civ3::ui::region_map_timer);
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
