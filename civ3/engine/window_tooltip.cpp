// The tooltip and the presentation of a rectangle of the screen: the tooltip
// drawn into the screen's surface over the windows, the software cursor
// drawn over everything, then jgl's present. A tooltip's text breaks its
// lines at '^', and "^^" is a '^' of the text.
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/source_literals.h"
#include "civ3/engine/rectangle.h"
#include <algorithm>
#include <cstring>

#include "civ3/engine/drawing.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

using civ3::DrawingFont;
using civ3::UiRect;

CIV3_GLOBAL(tooltip_owner, tooltip_owner, gaddr<Window>);
CIV3_GLOBAL_INIT(tooltip_color, window_tooltip_color, uint32_t, 0xff);
CIV3_GLOBAL(text_background, text_back_color, uint32_t);
CIV3_GLOBAL(before_present, window_present_hook, Code<void()>);

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

DrawingFont font(rc::Cpu& c) { return *window_system(c).tooltip_font(); }
int32_t line_height(const DrawingFont& font) {
	return font.extra_height() >= 0 ? font.baseline_height() + font.extra_height() : font.line_height();
}

// A doubled caret is drawn as text; a single caret ends this line.
size_t line_end(std::string_view text) {
	size_t end = text.find('^');
	while (end != text.npos && end + 1 < text.size() && text[end + 1] == '^')
		end = text.find('^', end + 2);
	return end;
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
void window_present_rectangle(rc::Cpu& c, UiRect rect) {
	if (const Code<void()> before = before_present(c)) before(c);
	const Surface screen = screen_surface(c);
	if (const Bytes text = Bytes(tooltip_text(c)); text) {
		if (rect) direct<surface_set_clip>(c, screen, rect.as<Clip>());
		const uint32_t frame = text_background(c);
		const UiRect box = tooltip_box(c);
		direct<surface_draw_frame_rect>(c, screen, box.as<Clip>(), frame, frame);
		grow(box, -1);
		direct<surface_fill_rect>(c, screen, box.as<Clip>(), window_system(c).tooltip_background());
		const DrawingFont no_font(c, 0);
		direct<surface_set_font>(c, screen, font(c), no_font, no_font, no_font);
		direct<surface_set_style0>(c, screen, tooltip_color(c), 0xffffffff, 2, 2);
		if (text.str().find('^') != std::string_view::npos) {
			int32_t y = box.top() + 1;
			for (Bytes line = text; ; ) {
				const size_t end = line_end(line.str());
				if (end != std::string_view::npos) line.at<uint8_t>(end) = 0;
				const uint32_t length = static_cast<uint32_t>(line.str().size());
				direct<surface_draw_text_centered>(c, screen, line.ptr<const char>(), u(box.left()), u(y),
				                                    u(box.right() - box.left()), length);
				y += line_height(font(c));
				if (end == std::string_view::npos) break;
				line.at<uint8_t>(end) = '^';
				line = line + static_cast<uint32_t>(end + 1);
			}
		} else {
			direct<surface_draw_text_in_rect>(c, screen, text.ptr<const char>(), box.as<Clip>(),
			                                  static_cast<int32_t>(text.str().size()));
		}
		grow(box, 1);
		if (rect) {
			if (const JglSurface surface = drawing_surface(c, screen)) surface.reset_clip(c);
		}
	}
	if (const Sprite cursor = *cursor_sprite(c)) {
		if (const Ptr<JglObject> graphics = jgl_object_ptr(c)) graphics->set_sprite_scale(c, 1, 1, 1);
		direct<sprite_draw>(c, cursor, screen, u(cursor_x(c)), u(cursor_y(c)), Palette(c, 0));
	}
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->present(c, rect);
}

// The software cursor's rectangle copied back from the screen into its
// background and joined to the area to present; presented now (with no
// cursor drawn) where `present` asks for it.
void window_cursor_erase(rc::Cpu& c, uint32_t present) {
	civ3::storage_t<UiRect> rect_value{};
	if (!cursor_sprite(c)) return;
	const int32_t x = cursor_x(c), y = cursor_y(c);
	const uint32_t w = cursor_width(c), h = cursor_height(c);
	direct<surface_copy_area>(c, pending_surface(c), screen_surface(c), 0, 0, u(x), u(y), w, h);
	const UiRect rect = civ3::local_view<UiRect>(rect_value);
	rect.left() = x;
	rect.top() = y;
	rect.right() = static_cast<int32_t>(u(x) + w);
	rect.bottom() = static_cast<int32_t>(u(y) + h);
	const UiRect dirty = cursor_dirty(c);
	platform::rect::unite(civ3::rect_storage(c, dirty), civ3::rect_storage(c, dirty), civ3::rect_storage(c, rect));
	if (!present) return;
	const Sprite cursor = *cursor_sprite(c);
	cursor_sprite(c) = nullptr;
	direct_at<window_present_rectangle>(c, 16, dirty);
	cursor_sprite(c) = cursor;
	dirty.left() = 0;
	dirty.right() = 0;
}

// The window's tooltip shown above `anchor` (below it where there is no
// room above), centred on it and kept on the screen, as wide as its widest
// line and a space at each side.
void window_show_tip(rc::Cpu& c, Window window, gaddr<char> text, UiRect at) {
	if (!text || !at || !font(c)) return;
	direct<tooltip_hide>(c);
	tooltip_owner(c) = window;
	int32_t lines = 0, width = 0;
	for (Bytes line(c, text); ; ) {
		const size_t end = line_end(line.str());
		if (end != std::string_view::npos) line.at<uint8_t>(end) = 0;
		const int32_t space = static_cast<int32_t>(direct<font_text_width>(c, font(c), source_literals::str_space.ptr()));
		const int32_t w = static_cast<int32_t>(direct<font_text_width>(c, font(c), line.ptr<char>()));
		width = std::max(width, static_cast<int32_t>(u(w) + 2 * u(space)));
		++lines;
		if (end == std::string_view::npos) break;
		line.at<uint8_t>(end) = '^';
		line = line + static_cast<uint32_t>(end + 1);
	}
	const int32_t height = static_cast<int32_t>(u(line_height(font(c))) * u(lines));
	int32_t top = static_cast<int32_t>(u(at.top()) - u(height));
	if (top < 0) top = at.bottom();
	int32_t left = static_cast<int32_t>(u(at.right()) - u(width) + u(at.left())) / 2;
	if (left < 0) left = 0;
	else if (const int32_t screen_width = civ3::ui::screen_width(c); static_cast<int32_t>(u(left) + u(width)) > screen_width)
		left = static_cast<int32_t>(u(civ3::ui::screen_width(c)) - u(width));
	const UiRect box = tooltip_box(c);
	box.left() = left;
	box.top() = top;
	box.right() = static_cast<int32_t>(u(left) + u(width));
	box.bottom() = static_cast<int32_t>(u(top) + u(height));
	tooltip_text(c).set(text.as<uint8_t>());
	direct<window_present_rectangle>(c, box);
}

// The tooltip shown taken away: the windows under it drawn again and its
// rectangle presented.
uint32_t tooltip_hide(rc::Cpu& c) {
	if (!tooltip_text(c)) return 0;
	tooltip_owner(c) = nullptr;
	tooltip_text(c).set(nullptr);
	const UiRect box = tooltip_box(c);
	direct<windows_redraw>(c, box, Window(c, 0));
	direct<window_present_rectangle>(c, box);
	return 0u;
}

} // namespace civ3::engine

CIV3_ADAPTER(tooltip_hide, civ3::engine::tooltip_hide);
CIV3_ADAPTER(window_present_rectangle, civ3::engine::window_present_rectangle);
CIV3_ADAPTER(window_cursor_erase, civ3::engine::window_cursor_erase);
CIV3_ADAPTER(window_show_tip, civ3::engine::window_show_tip);
