// Coordinate conversions and frame extents of engine windows.
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(window_contains);
CIV3_HAND_WRITTEN(window_shown);

namespace {

using civ3::Window;
using civ3::UiRect;

uint32_t add(uint32_t a, int32_t b) { return a + static_cast<uint32_t>(b); }
void shift(rc::Cpu& c, uint32_t p, uint32_t delta) { rc::wr32(c.mem, p, rc::rd32(c.mem, p) + delta); }
void shift(civ3::Field<int32_t> field, uint32_t delta) {
	field = static_cast<int32_t>(static_cast<uint32_t>(field.get()) + delta);
}

struct Offset { uint32_t x = 0, y = 0; };

Offset origin(rc::Cpu& c, Window window) {
	Offset result{add(static_cast<uint32_t>(window.left().get()), window.area_left()),
	              add(static_cast<uint32_t>(window.top().get()), window.area_top())};
	if ((window.flags() & 0x20) && window.parent()) {
		const Window parent(c, window.parent());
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

void point(rc::Cpu& c, Window window, uint32_t x, uint32_t y, bool to_screen) {
	const uint32_t dx = add(static_cast<uint32_t>(window.left().get()), window.area_left());
	shift(c, x, to_screen ? dx : -dx);
	const uint32_t dy = add(static_cast<uint32_t>(window.top().get()), window.area_top());
	shift(c, y, to_screen ? dy : -dy);
	if ((window.flags() & 0x20) && window.parent()) {
		point(c, Window(c, window.parent()), x, y, to_screen);
		if (window.flags() & 0x8000) {
			const uint32_t px = static_cast<uint32_t>(Window(c, window.parent()).area_left().get());
			shift(c, x, to_screen ? -px : px);
			const uint32_t py = static_cast<uint32_t>(Window(c, window.parent()).area_top().get());
			shift(c, y, to_screen ? -py : py);
		}
	}
}

void translate_rect(rc::Cpu& c, Window window, uint32_t address, bool client) {
	if (!address) return;
	Offset offset = origin(c, window);
	if (!client) {
		offset.x -= static_cast<uint32_t>(window.area_left().get());
		offset.y -= static_cast<uint32_t>(window.area_top().get());
	}
	const UiRect rect(c, address);
	shift(rect.left(), offset.x);
	shift(rect.right(), offset.x);
	shift(rect.top(), offset.y);
	shift(rect.bottom(), offset.y);
}

void size(rc::Cpu& c, Window window, uint32_t width, uint32_t height, bool outer) {
	if (!width || !height) return;
	const uint32_t flags = window.flags();
	const uint32_t direction = outer ? 1 : -uint32_t{1};
	const uint32_t bar = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
	if (flags & 4) shift(c, height, bar * direction);
	if (flags & 8) shift(c, width, bar * direction);
	const uint32_t border = static_cast<uint32_t>(window.frame_top().get());
	if (flags & 0x411) {
		shift(c, width, border * 2 * direction);
		shift(c, height, border * 2 * direction);
		if (window.frame_bottom() != -1)
			shift(c, height, (static_cast<uint32_t>(window.frame_bottom().get()) - border) * direction);
	}
	if (flags & 0x10)
		shift(c, height, (static_cast<uint32_t>(window.frame_width().get()) - border) * direction);
	if (window.refreshed_with() && !(flags & 0x20000000)) {
		const uint32_t extra = civ3::call_virtual(c, window.refreshed_with(), 0x174);
		shift(c, height, extra * direction);
	}
}

void rectangle(rc::Cpu& c, Window window, uint32_t p, bool outer) {
	if (!p) return;
	const UiRect rect(c, p);
	const uint32_t flags = window.flags(), border = static_cast<uint32_t>(window.frame_top().get());
	const uint32_t bar = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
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
		const uint32_t extra = civ3::call_virtual(c, window.refreshed_with(), 0x174);
		shift(rect.top(), -extra * direction);
	}
}

bool contains(rc::Cpu& c, Window window, uint32_t child) {
	if (!child) return false;
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const uint32_t address = window.descendants()[i];
		if (address == child || civ3::call_method(c, civ3_window_contains, address, {child})) return true;
	}
	return false;
}

} // namespace

CIV3_THISCALL(window_to_screen, 2) { point(c, Window(c, c.ecx), A(0), A(1), true); return 0; }
CIV3_THISCALL(window_from_screen, 2) { point(c, Window(c, c.ecx), A(0), A(1), false); return 0; }

CIV3_THISCALL(window_origin_to_screen, 2) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
	point(c, window, x, y, true);
	shift(c, x, -static_cast<uint32_t>(window.area_left().get()));
	shift(c, y, -static_cast<uint32_t>(window.area_top().get()));
	return 0;
}

CIV3_THISCALL(window_origin_from_screen, 2) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
	point(c, window, x, y, false);
	shift(c, x, static_cast<uint32_t>(window.area_left().get()));
	shift(c, y, static_cast<uint32_t>(window.area_top().get()));
	return 0;
}

CIV3_THISCALL(window_outer_size, 2) { size(c, Window(c, c.ecx), A(0), A(1), true); return 0; }
CIV3_THISCALL(window_inner_size, 2) { size(c, Window(c, c.ecx), A(0), A(1), false); return 0; }
CIV3_THISCALL(window_outer_rect, 1) { rectangle(c, Window(c, c.ecx), A(0), true); return 0; }
CIV3_THISCALL(window_inner_rect, 1) { rectangle(c, Window(c, c.ecx), A(0), false); return 0; }

CIV3_THISCALL(window_contains, 1) { return contains(c, Window(c, c.ecx), A(0)); }

CIV3_THISCALL(window_shown, 0) {
	const Window window(c, c.ecx);
	if (!(window.style() & Window::open_style)) return 0;
	const uint32_t parent = window.parent();
	return parent ? civ3::call_method(c, civ3_window_shown, parent) : 1;
}

CIV3_THISCALL(window_is_focused, 0) {
	const Window window(c, c.ecx);
	if (window.flags() & 0x1000) return 1;
	if (const uint32_t parent = window.parent()) {
		const civ3::ControlList controls = Window(c, parent).controls();
		const uint32_t focused = controls.first() ? rc::rd32(c.mem, controls.cursor() + 4) : 0;
		if (focused == window.addr) return 1;
	}
	return 0;
}

CIV3_THISCALL(window_set_margin, 1) { Window(c, c.ecx).frame_margin() = static_cast<int32_t>(A(0)); return 0; }

CIV3_THISCALL(window_set_border, 1) {
	const Window window(c, c.ecx);
	if (window.style() & Window::child) {
		window.frame_top() = static_cast<int32_t>(A(0));
		civ3::call_virtual(c, window.addr, 0x0c,
		                   {static_cast<uint32_t>(window.right().get()) - static_cast<uint32_t>(window.left().get()),
		                    static_cast<uint32_t>(window.bottom().get()) - static_cast<uint32_t>(window.top().get()), 0, 0});
	}
	return 0;
}

CIV3_THISCALL(window_set_bottom_border, 1) {
	const Window window(c, c.ecx);
	if (window.style() & Window::child) {
		window.frame_bottom() = static_cast<int32_t>(A(0));
		civ3::call_virtual(c, window.addr, 0x0c,
		                   {static_cast<uint32_t>(window.right().get()) - static_cast<uint32_t>(window.left().get()),
		                    static_cast<uint32_t>(window.bottom().get()) - static_cast<uint32_t>(window.top().get()), 0, 0});
	}
	return 0;
}

CIV3_THISCALL(window_invalidate, 1) { translate_rect(c, Window(c, c.ecx), A(0), true); return 0; }
CIV3_THISCALL(window_invalidate_child, 1) { translate_rect(c, Window(c, c.ecx), A(0), false); return 0; }
