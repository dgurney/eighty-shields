#include "civ3/engine/window_state.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

bool rect_contains(int32_t x, int32_t y, UiRect rect) {
	return x >= rect.left() && x < rect.right() && y >= rect.top() && y < rect.bottom();
}

namespace {
struct RegionArrayLayout {
	int32_t count;
	civ3::embed<civ3::RegionEntry> first;
};
constexpr uint32_t region_array_header = offsetof(RegionArrayLayout, first);

CIV3_GLOBAL(region_entries_moving, region_entries_moving, uint32_t);

int32_t hit(RegionMap map, int32_t x, int32_t y, gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect) {
	// Later regions cover earlier ones, including for tooltip hit testing.
	for (int32_t i = map.count(); i > 0;) {
		const RegionEntry entry = map.entries()[--i];
		if (!rect_contains(x, y, entry.rect())) continue;
		if (id) deref(id) = static_cast<uint32_t>(entry.id().get());
		if (detail) deref(detail) = static_cast<uint32_t>(entry.detail().get());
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

int32_t region_map_at(RegionMap map, int32_t x, int32_t y, gaddr<uint32_t> id, gaddr<uint32_t> detail) {
	return hit(map, x, y, id, detail, UiRect(0));
}

int32_t region_map_at_rect(RegionMap map, int32_t x, int32_t y, gaddr<uint32_t> id, gaddr<uint32_t> detail, UiRect rect) {
	return hit(map, x, y, id, detail, rect);
}

RegionEntry region_entry_construct(RegionEntry entry) {
	entry.vtable() = CIV3_VTABLE(region_entry_vtable);
	entry.tooltip() = 0;
	return entry;
}

void region_entry_clear(RegionEntry entry) {
	if (!region_entries_moving() && entry.tooltip()) {
		crt::free(gaddr<void>{entry.tooltip().get()});
		entry.tooltip() = 0;
	}
}

void region_entry_destruct(RegionEntry entry) {
	entry.vtable() = CIV3_VTABLE(region_entry_vtable);
	region_entry_clear(entry);
}

gaddr<void> region_entry_delete(RegionEntry entry, uint8_t flags) {
	gaddr<void> block = entry.ptr().as<void>();
	if (flags & 2) {
		// new[]'s block: the count in the dword before the entries.
		block = (entry.ptr().as<uint8_t>() - static_cast<int32_t>(region_array_header)).as<void>();
		const int32_t count = civ3::crt::ArrayHeader(block.as<civ3::crt::ArrayHeader>()).count();
		crt::eh_vector_destructor_iterator(entry.ptr(), elem_size<RegionEntry>, count, code_of<&region_entry_destruct>());
	} else region_entry_destruct(entry);
	if (flags & 1) crt::operator_delete(block);
	return block;
}

void region_map_initialize(RegionMap map) {
	map.capacity() = 0;
	map.count() = 0;
	map.entries() = nullptr;
	map.owner() = nullptr;
	map.font() = 0;
	map.unused_14() = 0;
	map.color() = -1;
	map.background() = 0;
	map.hover_id() = -1;
	map.hover_detail() = -1;
	civ3::engine::timer_reset(map.timer());
}

void region_map_clear(RegionMap map) {
	if (map.entries()) {
		map.entries()[0].delete_with(3u);
		map.entries() = 0;
	}
	region_map_initialize(map);
}

RegionMap table_construct(RegionMap map) {
	civ3::engine::timer_construct(map.timer());
	map.vtable() = CIV3_VTABLE(region_map_vtable);
	map.hover_delay() = 1000;
	region_map_initialize(map);
	return map;
}

void table_destruct(RegionMap map) {
	map.vtable() = CIV3_VTABLE(region_map_vtable);
	region_map_clear(map);
	civ3::engine::timer_destruct(map.timer());
}

namespace {
gaddr<RegionEntry> allocate(uint32_t count) {
	const gaddr<void> block = crt::operator_new(count * elem_size<RegionEntry> + region_array_header);
	if (!block) return nullptr;
	civ3::crt::ArrayHeader(block.as<civ3::crt::ArrayHeader>()).count() = static_cast<int32_t>(count);
	const gaddr<RegionEntry> result = (block.as<uint8_t>() + static_cast<int32_t>(region_array_header)).as<RegionEntry>();
	crt::eh_vector_constructor_iterator(result.as<void>(), elem_size<RegionEntry>, static_cast<int32_t>(count), code_of<&region_entry_construct>(), code_of<&region_entry_destruct>());
	return result;
}
}

void region_map_reset(RegionMap map, uint32_t capacity) {
	region_map_clear(map);
	const gaddr<RegionEntry> array = allocate(capacity);
	map.entries().set(array);
	if (array) {
		map.capacity() = static_cast<int32_t>(capacity);
		map.count() = 0;
	}
}

void region_map_grow(RegionMap map) {
	map.capacity() += 10;
	const gaddr<RegionEntry> array = allocate(map.capacity());
	for (int32_t i = 0; i < map.count(); ++i) {
		const RegionEntry old = map.entries()[i], next(array.plus(i));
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
	region_entries_moving() = 1;
	if (map.entries()) map.entries()[0].delete_with(3u);
	region_entries_moving() = 0;
	map.entries().set(array);
}

int32_t region_map_add(RegionMap map, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> tooltip) {
	if (map.count() >= map.capacity()) region_map_grow(map);
	const int32_t index = map.count();
	map.count() += 1;
	const RegionEntry entry = map.entries()[index];
	region_entry_clear(entry);
	entry.rect().left() = x;
	entry.rect().top() = y;
	entry.rect().right() = static_cast<int32_t>(static_cast<uint32_t>(x) + static_cast<uint32_t>(width));
	entry.rect().bottom() = static_cast<int32_t>(static_cast<uint32_t>(y) + static_cast<uint32_t>(height));
	entry.id() = id;
	entry.detail() = detail;
	if (tooltip) {
		const uint32_t bytes = static_cast<uint32_t>(std::strlen(chars(tooltip))) + 1;
		const gaddr<void> copy = crt::malloc(bytes);
		entry.tooltip().set(copy.as<int8_t>());
		if (!copy) return 4;
		std::memmove(raw_bytes(copy), chars(tooltip), bytes);
	}
	return index;
}

// show_tip(index): the tooltip of the entry `index` shown at its rectangle
// on the screen, in the map's font (or the tooltips' default, or the
// engine's), colour and background, once the hover's timer has run out; not
// without an owner or a tooltip. The rectangle and the point the owner
// turns into screen coordinates are locals whose addresses it passes on.
void region_map_show_tip(RegionMap map, int32_t index) {
	civ3::engine::timer_stop(map.timer());
	if (!map.owner()) return;
	const RegionEntry entry = map.entries()[index];
	if (!entry.tooltip()) return;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<int32_t> x_storage{};
	const Local<int32_t> x = civ3::local_view<int32_t>(x_storage);
	civ3::storage_t<int32_t> y_storage{};
	const Local<int32_t> y = civ3::local_view<int32_t>(y_storage);
	rect.left() = entry.rect().left();
	rect.top() = entry.rect().top();
	rect.right() = entry.rect().right();
	rect.bottom() = entry.rect().bottom();
	x.set(0);
	y.set(0);
	civ3::engine::window_to_screen(civ3::Window(map.owner()), x.ptr(), y.ptr());
	const int32_t dx = x.get(), dy = y.get();
	rect.left() += dx;
	rect.top() += dy;
	rect.right() += dx;
	rect.bottom() += dy;
	gaddr<DrawingFont> font = map.font();
	if (!font) font = region_tip_font().get();
	if (!font) font = default_font().get();
	engine::window_system().tooltip_font().set(font);
	engine::window_system().tooltip_background() = static_cast<uint32_t>(map.color().get());
	text_back_color() = map.background().get();
	civ3::engine::window_show_tip(civ3::Window(map.owner()), entry.tooltip().get().as<char>(), rect);
}

// hover(id, detail, owner): the pointer over the entry of `id` and
// `detail`, in `owner`: the timer started that shows its tooltip, if it has
// one, and the entry noted. The owner is kept also without one.
void region_map_hover(RegionMap map, int32_t id, int32_t detail, Window owner) {
	map.owner() = owner;
	for (int32_t i = 0; i < map.count(); ++i) {
		const RegionEntry entry = map.entries()[i];
		if (entry.id() != id || entry.detail() != detail) continue;
		if (entry.tooltip()) {
			civ3::engine::timer_configure_method(map.timer(), civ3::timer_method<&region_map_timer>(), static_cast<uint32_t>(i), map, map.hover_delay(), 5);
			civ3::engine::timer_start_window(map.timer());
		}
		map.hover_id() = id;
		map.hover_detail() = detail;
		return;
	}
}

// hide_tip(): the hover's timer stopped and the tooltip hidden, unless no
// entry is hovered.
void region_map_hide_tip(RegionMap map) {
	if (map.hover_id() == -1 && map.hover_detail() == -1) return;
	civ3::engine::timer_stop(map.timer());
	civ3::engine::tooltip_hide();
	map.hover_id() = -1;
	map.hover_detail() = -1;
}

RegionMap table_delete(RegionMap map, uint8_t flags) {
	table_destruct(map);
	if (flags & 1) crt::operator_delete(map.ptr());
	return map;
}

// The hover timer's callback (index, map).
void region_map_timer(int32_t index, RegionMap map) {
	if (map) region_map_show_tip(map, index);
}

} // namespace civ3::ui

