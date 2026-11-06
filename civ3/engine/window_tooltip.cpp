// The tooltip and the presentation of a rectangle of the screen: the tooltip
// drawn into the screen's surface over the windows, the software cursor
// drawn over everything, then jgl's present (docs/re/engine-windows.md,
// "Tooltips and presentation"). A tooltip's text breaks its lines at '^',
// and "^^" is a '^' of the text.
#include <algorithm>
#include <cstring>

#include "civ3/engine/drawing.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_text_width);
CIV3_HAND_WRITTEN(windows_redraw);
CIV3_HAND_WRITTEN(window_present_rectangle);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_RECOMPILED(surface_draw_text_in_rect);

namespace {

using civ3::DrawingFont;
using civ3::UiRect;

constexpr uint32_t screen = civ3::globals::window_screen_surface;
constexpr uint32_t pending = civ3::globals::window_pending_rectangle;

uint32_t rd(rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rdi(rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }
uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

// The tooltips' font (ui_defaults' first field), and the height of its line.
uint32_t font(rc::Cpu& c) { return rd(c, civ3::globals::ui_defaults); }
int32_t line_height(rc::Cpu& c) {
	const DrawingFont f(c, font(c));
	return f.extra_height() >= 0 ? f.baseline_height() + f.extra_height() : f.line_height();
}

// The end of the line that starts at `p`, whose '^' it cuts the text at
// (nothing at the last line), past the "^^" that stand for a '^'.
char* line_end(char* p) {
	char* s = std::strchr(p, '^');
	while (s && s[1] == '^') s = std::strchr(s + 2, '^');
	if (s) *s = 0;
	return s;
}

void grow(UiRect r, int32_t by) {
	r.left() = r.left() - by;
	r.top() = r.top() - by;
	r.right() = r.right() + by;
	r.bottom() = r.bottom() + by;
}

} // namespace

// The rectangle of the screen (none: all of it) presented: first the
// callback at 0x00cad32c where one is set, then the tooltip drawn in its
// rectangle where one is shown (its frame, fill and text, each line
// centred), the software cursor drawn, and jgl's present (slot 0xa4) of
// the rectangle.
CIV3_CDECL(window_present_rectangle) {
	if (const uint32_t before = rd(c, civ3::globals::window_present_hook)) civ3::call_indirect(c, before);
	const uint32_t rect = A(0);
	if (const uint32_t text = rd(c, civ3::globals::window_tooltip_text)) {
		if (rect) civ3::call_method(c, civ3_surface_set_clip, screen, {rect});
		const uint32_t frame = rd(c, civ3::globals::text_back_color);
		civ3::call_method(c, civ3_surface_draw_frame_rect, screen, {pending, frame, frame});
		const UiRect box(c, pending);
		grow(box, -1);
		civ3::call_method(c, civ3_surface_fill_rect, screen, {pending, rd(c, civ3::globals::ui_defaults + 0x10)});
		civ3::call_method(c, civ3_surface_set_font, screen, {font(c), 0, 0, 0});
		civ3::call_method(c, civ3_surface_set_style0, screen, {rd(c, civ3::globals::window_tooltip_color), 0xffffffff, 2, 2});
		char* p = civ3::ptr(c, text);
		if (std::strchr(p, '^')) {
			int32_t y = box.top() + 1;
			char* s;
			do {
				s = line_end(p);
				const uint32_t length = static_cast<uint32_t>(std::strlen(p));
				civ3::call_method(c, civ3_surface_draw_text_centered, screen,
				                  {civ3::addr(c, p), u(box.left()), u(y), u(box.right() - box.left()), length});
				y += line_height(c);
				if (s) *s = '^';
				p = s + 1;
			} while (s);
		} else {
			civ3::call_method(c, civ3_surface_draw_text_in_rect, screen,
			                  {text, pending, static_cast<uint32_t>(std::strlen(p))});
		}
		grow(box, 1);
		if (rect) {
			if (const uint32_t s = civ3::Surface(c, screen).jgl_surface()) civ3::call_virtual(c, s, 0xc4);
		}
	}
	if (const uint32_t cursor = rd(c, civ3::globals::window_cursor_sprite)) {
		if (const uint32_t jgl = rd(c, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
		civ3::call_method(c, civ3_sprite_draw, cursor,
		                  {screen, rd(c, civ3::globals::window_cursor_x), rd(c, civ3::globals::window_cursor_y), 0});
	}
	if (const uint32_t jgl = rd(c, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0xa4, {rect});
	return c.eax;
}

// The software cursor's rectangle copied back from the screen into its
// background and joined to the area to present; presented now (with no
// cursor drawn) where `present` asks for it.
CIV3_CDECL(window_cursor_erase) {
	if (!rd(c, civ3::globals::window_cursor_sprite)) return c.eax;
	const int32_t x = rdi(c, civ3::globals::window_cursor_x), y = rdi(c, civ3::globals::window_cursor_y);
	const int32_t w = rdi(c, civ3::globals::window_cursor_width), h = rdi(c, civ3::globals::window_cursor_height);
	civ3::call_method(c, civ3_surface_copy_area, civ3::globals::window_pending_surface,
	                  {screen, 0, 0, u(x), u(y), u(w), u(h)});
	const UiRect r(c, c.esp - 16);
	r.left() = x;
	r.top() = y;
	r.right() = static_cast<int32_t>(u(x) + u(w));
	r.bottom() = static_cast<int32_t>(u(y) + u(h));
	const uint32_t dirty = civ3::globals::window_cursor_dirty;
	civ3::import_at(c, 16, civ3::imports::UnionRect, {dirty, dirty, r.addr});
	if (!A(0)) return c.eax;
	const uint32_t cursor = rd(c, civ3::globals::window_cursor_sprite);
	rc::wr32(c.mem, civ3::globals::window_cursor_sprite, 0);
	civ3::call_at(c, 16, civ3_window_present_rectangle, {dirty});
	rc::wr32(c.mem, civ3::globals::window_cursor_sprite, cursor);
	rc::wr32(c.mem, dirty, 0);
	rc::wr32(c.mem, dirty + 8, 0);
	return c.eax;
}

// The window's tooltip shown above `anchor` (below it where there is no
// room above), centred on it and kept on the screen, as wide as its widest
// line and a space at each side.
CIV3_THISCALL(window_show_tip, 2) {
	const uint32_t text = A(0), anchor = A(1);
	if (!text || !anchor || !font(c)) return c.eax;
	civ3::call(c, civ3_tooltip_hide);
	rc::wr32(c.mem, civ3::globals::tooltip_owner, c.ecx);
	int32_t lines = 0, width = 0;
	char* p = civ3::ptr(c, text);
	char* s;
	do {
		s = line_end(p);
		const int32_t space = static_cast<int32_t>(civ3::call_method(c, civ3_font_text_width, font(c), {civ3::globals::str_space}));
		const int32_t w = static_cast<int32_t>(civ3::call_method(c, civ3_font_text_width, font(c), {civ3::addr(c, p)}));
		width = std::max(width, static_cast<int32_t>(u(w) + 2 * u(space)));
		if (s) *s = '^';
		p = s + 1;
		++lines;
	} while (s);
	const int32_t height = static_cast<int32_t>(u(line_height(c)) * u(lines));
	const UiRect at(c, anchor);
	int32_t top = static_cast<int32_t>(u(at.top()) - u(height));
	if (top < 0) top = at.bottom();
	int32_t left = static_cast<int32_t>(u(at.right()) - u(width) + u(at.left())) / 2;
	if (left < 0) left = 0;
	else if (const int32_t screen_width = civ3::ui::screen_width(c); static_cast<int32_t>(u(left) + u(width)) > screen_width)
		left = static_cast<int32_t>(u(civ3::ui::screen_width(c)) - u(width));
	const UiRect box(c, pending);
	box.left() = left;
	box.top() = top;
	box.right() = static_cast<int32_t>(u(left) + u(width));
	box.bottom() = static_cast<int32_t>(u(top) + u(height));
	rc::wr32(c.mem, civ3::globals::window_tooltip_text, text);
	civ3::call(c, civ3_window_present_rectangle, {pending});
	return c.eax;
}

// The tooltip shown taken away: the windows under it drawn again and its
// rectangle presented.
CIV3_CDECL(tooltip_hide) {
	if (!rd(c, civ3::globals::window_tooltip_text)) return 0;
	rc::wr32(c.mem, civ3::globals::tooltip_owner, 0);
	rc::wr32(c.mem, civ3::globals::window_tooltip_text, 0);
	civ3::call(c, civ3_windows_redraw, {pending, 0});
	civ3::call(c, civ3_window_present_rectangle, {pending});
	return c.eax;
}
