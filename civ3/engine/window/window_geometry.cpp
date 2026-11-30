// Coordinate conversions and frame extents of engine windows.
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/guest/global.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {
namespace {

template <class F> void shift(F&& field, uint32_t delta) {
	field = static_cast<int32_t>(static_cast<uint32_t>(static_cast<int32_t>(field)) + delta);
}

struct Offset { uint32_t x = 0, y = 0; };

Offset origin(Window* window) {
	Offset result{static_cast<uint32_t>(window->left + window->area_left),
	              static_cast<uint32_t>(window->top + window->area_top)};
	if ((window->flags & 0x20) && window->parent) {
		Window* parent = static_cast<Window*>(window->parent);
		const Offset enclosing = origin(parent);
		result.x += enclosing.x;
		result.y += enclosing.y;
		if (window->flags & 0x8000) {
			result.x -= static_cast<uint32_t>(parent->area_left);
			result.y -= static_cast<uint32_t>(parent->area_top);
		}
	}
	return result;
}

void point(Window* window, int32_t* x, int32_t* y, bool to_screen) {
	const uint32_t dx = static_cast<uint32_t>(window->left + window->area_left);
	shift((*x), to_screen ? dx : -dx);
	const uint32_t dy = static_cast<uint32_t>(window->top + window->area_top);
	shift((*y), to_screen ? dy : -dy);
	if ((window->flags & 0x20) && window->parent) {
		point(static_cast<Window*>(window->parent), x, y, to_screen);
		if (window->flags & 0x8000) {
			const uint32_t px = static_cast<uint32_t>(static_cast<Window*>(window->parent)->area_left);
			shift((*x), to_screen ? -px : px);
			const uint32_t py = static_cast<uint32_t>(static_cast<Window*>(window->parent)->area_top);
			shift((*y), to_screen ? -py : py);
		}
	}
}

void translate_rect(Window* window, UiRect* rect, bool client) {
	if (!rect) return;
	Offset offset = origin(window);
	if (!client) {
		offset.x -= static_cast<uint32_t>(window->area_left);
		offset.y -= static_cast<uint32_t>(window->area_top);
	}
	shift(rect->left, offset.x);
	shift(rect->right, offset.x);
	shift(rect->top, offset.y);
	shift(rect->bottom, offset.y);
}

void size(Window* window, int32_t* width, int32_t* height, bool outer) {
	if (!width || !height) return;
	const uint32_t flags = window->flags;
	const uint32_t direction = outer ? 1 : -uint32_t{1};
	const uint32_t bar = static_cast<uint32_t>(civ3::scroll_bar_width());
	if (flags & 4) shift((*height), bar * direction);
	if (flags & 8) shift((*width), bar * direction);
	const uint32_t border = static_cast<uint32_t>(window->frame_top);
	if (flags & 0x411) {
		shift((*width), border * 2 * direction);
		shift((*height), border * 2 * direction);
		if (window->frame_bottom != -1)
			shift((*height), (static_cast<uint32_t>(window->frame_bottom) - border) * direction);
	}
	if (flags & 0x10)
		shift((*height), (static_cast<uint32_t>(window->frame_width) - border) * direction);
	if (window->refreshed_with && !(flags & 0x20000000)) {
		const uint32_t extra = window->refreshed_with->frame_extent();
		shift((*height), extra * direction);
	}
}

void rectangle(Window* window, UiRect* rect, bool outer) {
	if (!rect) return;
	const uint32_t flags = window->flags, border = static_cast<uint32_t>(window->frame_top);
	const uint32_t bar = static_cast<uint32_t>(civ3::scroll_bar_width());
	const uint32_t direction = outer ? 1 : -uint32_t{1};
	if (flags & 4) shift(rect->bottom, bar * direction);
	if (flags & 8) shift(rect->right, bar * direction);
	if (flags & 0x411) {
		shift(rect->left, -border * direction);
		shift(rect->right, border * direction);
		shift(rect->top, -border * direction);
		shift(rect->bottom, border * direction);
		if (window->frame_bottom != -1)
			shift(rect->bottom, (static_cast<uint32_t>(window->frame_bottom) - border) * direction);
	}
	if (flags & 0x10)
		shift(rect->top, -(static_cast<uint32_t>(window->frame_width) - border) * direction);
	if (window->refreshed_with && !(flags & 0x20000000)) {
		const uint32_t extra = window->refreshed_with->frame_extent();
		shift(rect->top, -extra * direction);
	}
}

} // namespace

} // namespace civ3::engine

void civ3::Window::to_screen(int32_t* x, int32_t* y) {
	Window* window = this;
	engine::point(window, x, y, true);
}

void civ3::Window::from_screen(int32_t* x, int32_t* y) {
	Window* window = this;
	engine::point(window, x, y, false);
}

void civ3::Window::origin_to_screen(int32_t* x, int32_t* y) {
	Window* window = this;
	engine::point(window, x, y, true);
	engine::shift((*x), -static_cast<uint32_t>(window->area_left));
	engine::shift((*y), -static_cast<uint32_t>(window->area_top));
}

void civ3::Window::origin_from_screen(int32_t* x, int32_t* y) {
	Window* window = this;
	engine::point(window, x, y, false);
	engine::shift((*x), static_cast<uint32_t>(window->area_left));
	engine::shift((*y), static_cast<uint32_t>(window->area_top));
}

void civ3::Window::outer_size(int32_t* width, int32_t* height) {
	Window* window = this;
	engine::size(window, width, height, true);
}

void civ3::Window::inner_size(int32_t* width, int32_t* height) {
	Window* window = this;
	engine::size(window, width, height, false);
}

void civ3::Window::outer_rect(UiRect* rect) {
	Window* window = this;
	engine::rectangle(window, rect, true);
}

void civ3::Window::inner_rect(UiRect* rect) {
	Window* window = this;
	engine::rectangle(window, rect, false);
}

uint32_t civ3::Window::contains(Window* child) {
	Window* window = this;
	if (!child) return 0;
	for (int32_t i = 0; i < window->descendant_count; ++i) {
		Window* descendant(window->descendants[i]);
		if (descendant == child || descendant->Window::contains(child)) return 1;
	}
	return 0;
}

uint32_t civ3::Window::shown() {
	Window* window = this;
	if (!(window->style & Window::open_style)) return 0;
	Window* parent = static_cast<Window*>(window->parent);
	return parent ? parent->Window::shown() : 1;
}

uint32_t civ3::Window::is_focused() {
	Window* window = this;
	if (window->flags & 0x1000) return 1;
	if (Window* parent = static_cast<Window*>(window->parent)) {
		ControlList* controls = &parent->controls;
		Window* focused = controls->first ? static_cast<ControlNode*>(controls->cursor)->control : 0;
		if (focused == window) return 1;
	}
	return 0;
}

void civ3::Window::set_margin(int32_t margin) {
	Window* window = this;
	window->frame_margin = margin;
}

void civ3::Window::set_border(int32_t border) {
	Window* window = this;
	if (window->style & Window::child) {
		window->frame_top = border;
		window->resize(static_cast<int32_t>(static_cast<uint32_t>(window->right) - window->left),
		                    static_cast<int32_t>(static_cast<uint32_t>(window->bottom) - window->top), 0, 0);
	}
}

void civ3::Window::set_bottom_border(int32_t border) {
	Window* window = this;
	if (window->style & Window::child) {
		window->frame_bottom = border;
		window->resize(static_cast<int32_t>(static_cast<uint32_t>(window->right) - window->left),
		                    static_cast<int32_t>(static_cast<uint32_t>(window->bottom) - window->top), 0, 0);
	}
}

void civ3::Window::invalidate(UiRect* rect) {
	Window* window = this;
	engine::translate_rect(window, rect, true);
}

void civ3::Window::invalidate_child(UiRect* rect) {
	Window* window = this;
	engine::translate_rect(window, rect, false);
}

