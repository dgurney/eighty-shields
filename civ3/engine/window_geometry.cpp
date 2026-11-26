// Coordinate conversions and frame extents of engine windows.
#include "civ3/engine/native/window_drawing.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/virtual.h"
#include "civ3/ui/regions.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(scroll_bar_width, scroll_bar_width, uint32_t);

struct CompanionWindow : Window {
	using Window::Window;
	// The size conversions at 0x00606430 and 0x00606500 use this extent.
	CIV3_VIRTUAL(frame_extent, 0x174, uint32_t())
};

uint32_t add(uint32_t a, int32_t b) { return a + static_cast<uint32_t>(b); }
void shift(civ3::Field<int32_t> field, uint32_t delta) {
	field = static_cast<int32_t>(static_cast<uint32_t>(field.get()) + delta);
}

struct Offset { uint32_t x = 0, y = 0; };

Offset origin(rc::Cpu& c, Window window) {
	Offset result{add(static_cast<uint32_t>(window.left().get()), window.area_left()),
	              add(static_cast<uint32_t>(window.top().get()), window.area_top())};
	if ((window.flags() & 0x20) && window.parent()) {
		const Window parent = window.parent()->as<Window>();
		const Offset enclosing = origin(c, parent);
		result.x += enclosing.x;
		result.y += enclosing.y;
		if (window.flags() & 0x8000) {
			result.x -= static_cast<uint32_t>(parent.area_left().get());
			result.y -= static_cast<uint32_t>(parent.area_top().get());
		}
	}
	return result;
}

void point(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y, bool to_screen) {
	const uint32_t dx = add(static_cast<uint32_t>(window.left().get()), window.area_left());
	shift(deref(c, x), to_screen ? dx : -dx);
	const uint32_t dy = add(static_cast<uint32_t>(window.top().get()), window.area_top());
	shift(deref(c, y), to_screen ? dy : -dy);
	if ((window.flags() & 0x20) && window.parent()) {
		point(c, window.parent()->as<Window>(), x, y, to_screen);
		if (window.flags() & 0x8000) {
			const uint32_t px = static_cast<uint32_t>(window.parent()->as<Window>().area_left().get());
			shift(deref(c, x), to_screen ? -px : px);
			const uint32_t py = static_cast<uint32_t>(window.parent()->as<Window>().area_top().get());
			shift(deref(c, y), to_screen ? -py : py);
		}
	}
}

void translate_rect(rc::Cpu& c, Window window, UiRect rect, bool client) {
	if (!rect) return;
	Offset offset = origin(c, window);
	if (!client) {
		offset.x -= static_cast<uint32_t>(window.area_left().get());
		offset.y -= static_cast<uint32_t>(window.area_top().get());
	}
	shift(rect.left(), offset.x);
	shift(rect.right(), offset.x);
	shift(rect.top(), offset.y);
	shift(rect.bottom(), offset.y);
}

void size(rc::Cpu& c, Window window, gaddr<int32_t> width, gaddr<int32_t> height, bool outer) {
	if (!width || !height) return;
	const uint32_t flags = window.flags();
	const uint32_t direction = outer ? 1 : -uint32_t{1};
	const uint32_t bar = scroll_bar_width(c).get();
	if (flags & 4) shift(deref(c, height), bar * direction);
	if (flags & 8) shift(deref(c, width), bar * direction);
	const uint32_t border = static_cast<uint32_t>(window.frame_top().get());
	if (flags & 0x411) {
		shift(deref(c, width), border * 2 * direction);
		shift(deref(c, height), border * 2 * direction);
		if (window.frame_bottom() != -1)
			shift(deref(c, height), (static_cast<uint32_t>(window.frame_bottom().get()) - border) * direction);
	}
	if (flags & 0x10)
		shift(deref(c, height), (static_cast<uint32_t>(window.frame_width().get()) - border) * direction);
	if (window.refreshed_with() && !(flags & 0x20000000)) {
		const uint32_t extra = CompanionWindow(c, window.refreshed_with()).frame_extent(c);
		shift(deref(c, height), extra * direction);
	}
}

void rectangle(rc::Cpu& c, Window window, UiRect rect, bool outer) {
	if (!rect) return;
	const uint32_t flags = window.flags(), border = static_cast<uint32_t>(window.frame_top().get());
	const uint32_t bar = scroll_bar_width(c).get();
	const uint32_t direction = outer ? 1 : -uint32_t{1};
	if (flags & 4) shift(rect.bottom(), bar * direction);
	if (flags & 8) shift(rect.right(), bar * direction);
	if (flags & 0x411) {
		shift(rect.left(), -border * direction);
		shift(rect.right(), border * direction);
		shift(rect.top(), -border * direction);
		shift(rect.bottom(), border * direction);
		if (window.frame_bottom() != -1)
			shift(rect.bottom(), (static_cast<uint32_t>(window.frame_bottom().get()) - border) * direction);
	}
	if (flags & 0x10)
		shift(rect.top(), -(static_cast<uint32_t>(window.frame_width().get()) - border) * direction);
	if (window.refreshed_with() && !(flags & 0x20000000)) {
		const uint32_t extra = CompanionWindow(c, window.refreshed_with()).frame_extent(c);
		shift(rect.top(), -extra * direction);
	}
}

} // namespace

void window_to_screen(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	point(c, window, x, y, true);
}

void window_from_screen(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	point(c, window, x, y, false);
}

void window_origin_to_screen(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	point(c, window, x, y, true);
	shift(deref(c, x), -static_cast<uint32_t>(window.area_left().get()));
	shift(deref(c, y), -static_cast<uint32_t>(window.area_top().get()));
}

void window_origin_from_screen(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	point(c, window, x, y, false);
	shift(deref(c, x), static_cast<uint32_t>(window.area_left().get()));
	shift(deref(c, y), static_cast<uint32_t>(window.area_top().get()));
}

void window_outer_size(rc::Cpu& c, Window window, gaddr<int32_t> width, gaddr<int32_t> height) {
	size(c, window, width, height, true);
}

void window_inner_size(rc::Cpu& c, Window window, gaddr<int32_t> width, gaddr<int32_t> height) {
	size(c, window, width, height, false);
}

void window_outer_rect(rc::Cpu& c, Window window, UiRect rect) { rectangle(c, window, rect, true); }
void window_inner_rect(rc::Cpu& c, Window window, UiRect rect) { rectangle(c, window, rect, false); }

uint32_t window_contains(rc::Cpu& c, Window window, Window child) {
	if (!child) return 0;
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const Window descendant(c, window.descendants()[i]);
		if (descendant == child || direct<window_contains>(c, descendant, child)) return 1;
	}
	return 0;
}

uint32_t window_shown(rc::Cpu& c, Window window) {
	if (!(window.style() & Window::open_style)) return 0;
	const Window parent = window.parent()->as<Window>();
	return parent ? direct<window_shown>(c, parent) : 1;
}

uint32_t window_is_focused(rc::Cpu& c, Window window) {
	if (window.flags() & 0x1000) return 1;
	if (const Window parent = window.parent()->as<Window>()) {
		const ControlList controls = parent.controls();
		const gaddr<Window> focused = controls.first() ? ControlNode(c, controls.cursor()).control().get() : 0;
		if (focused == window) return 1;
	}
	return 0;
}

void window_set_margin(rc::Cpu&, Window window, int32_t margin) { window.frame_margin() = margin; }

void window_set_border(rc::Cpu& c, Window window, int32_t border) {
	if (window.style() & Window::child) {
		window.frame_top() = border;
		window.resize(c, static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) - window.left().get()),
		                    static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) - window.top().get()), 0, 0);
	}
}

void window_set_bottom_border(rc::Cpu& c, Window window, int32_t border) {
	if (window.style() & Window::child) {
		window.frame_bottom() = border;
		window.resize(c, static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) - window.left().get()),
		                    static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) - window.top().get()), 0, 0);
	}
}

void window_invalidate(rc::Cpu& c, Window window, UiRect rect) { translate_rect(c, window, rect, true); }
void window_invalidate_child(rc::Cpu& c, Window window, UiRect rect) { translate_rect(c, window, rect, false); }

} // namespace civ3::engine

CIV3_ADAPTER(window_to_screen, civ3::engine::window_to_screen);
CIV3_ADAPTER(window_from_screen, civ3::engine::window_from_screen);
CIV3_ADAPTER(window_origin_to_screen, civ3::engine::window_origin_to_screen);
CIV3_ADAPTER(window_origin_from_screen, civ3::engine::window_origin_from_screen);
CIV3_ADAPTER(window_outer_size, civ3::engine::window_outer_size);
CIV3_ADAPTER(window_inner_size, civ3::engine::window_inner_size);
CIV3_ADAPTER(window_outer_rect, civ3::engine::window_outer_rect);
CIV3_ADAPTER(window_inner_rect, civ3::engine::window_inner_rect);
CIV3_ADAPTER(window_contains, civ3::engine::window_contains);
CIV3_ADAPTER(window_shown, civ3::engine::window_shown);
CIV3_ADAPTER(window_is_focused, civ3::engine::window_is_focused);
CIV3_ADAPTER(window_set_margin, civ3::engine::window_set_margin);
CIV3_ADAPTER(window_set_border, civ3::engine::window_set_border);
CIV3_ADAPTER(window_set_bottom_border, civ3::engine::window_set_bottom_border);
CIV3_ADAPTER(window_invalidate, civ3::engine::window_invalidate);
CIV3_ADAPTER(window_invalidate_child, civ3::engine::window_invalidate_child);
