// The tooltip and the presentation of a rectangle of the screen: the tooltip
// drawn into the screen's surface over the windows, the software cursor
// drawn over everything, then jgl's present. A tooltip's text breaks its
// lines at '^', and "^^" is a '^' of the text.
#include "civ3/guest/bytes.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/window.h"
#include "civ3/source_literals.h"
#include "civ3/engine/rectangle.h"
#include <algorithm>
#include <cstring>

#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

using civ3::DrawingFont;
using civ3::UiRect;

CIV3_GLOBAL(tooltip_owner, tooltip_owner, gaddr<Window>);
CIV3_GLOBAL_INIT(tooltip_color, window_tooltip_color, uint32_t, 0xff);
CIV3_GLOBAL(text_background, text_back_color, uint32_t);
CIV3_GLOBAL(before_present, window_present_hook, Code<void()>);


DrawingFont font() { return *window_system().tooltip_font(); }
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
void window_present_rectangle(UiRect rect) {
	if (const Code<void()> before = before_present()) before();
	const Surface screen = screen_surface();
	if (const Bytes text = Bytes(tooltip_text()); text) {
		if (rect) surface_set_clip(screen, rect.as<Clip>());
		const uint32_t frame = text_background();
		const UiRect box = tooltip_box();
		surface_draw_frame_rect(screen, box.as<Clip>(), frame, frame);
		grow(box, -1);
		surface_fill_rect(screen, box.as<Clip>(), window_system().tooltip_background());
		const DrawingFont no_font(0);
		surface_set_font(screen, font(), no_font, no_font, no_font);
		surface_set_style0(screen, tooltip_color(), 0xffffffff, 2, 2);
		if (text.str().find('^') != std::string_view::npos) {
			int32_t y = box.top() + 1;
			for (Bytes line = text; ; ) {
				const size_t end = line_end(line.str());
				if (end != std::string_view::npos) line.at<uint8_t>(end) = 0;
				const uint32_t length = static_cast<uint32_t>(line.str().size());
				surface_draw_text_centered(screen, line.ptr<const char>(), static_cast<uint32_t>(box.left()), static_cast<uint32_t>(y), static_cast<uint32_t>(box.right() - box.left()), length);
				y += line_height(font());
				if (end == std::string_view::npos) break;
				line.at<uint8_t>(end) = '^';
				line = line + static_cast<uint32_t>(end + 1);
			}
		} else {
			surface_draw_text_in_rect(screen, text.ptr<const char>(), box.as<Clip>(), static_cast<int32_t>(text.str().size()));
		}
		grow(box, 1);
		if (rect) {
			if (const JglSurface surface = drawing_surface(screen)) surface.reset_clip();
		}
	}
	if (const Sprite cursor = *cursor_sprite()) {
		if (const Ptr<JglObject> graphics = jgl_object_ptr()) graphics->set_sprite_scale(1, 1, 1);
		sprite_draw(cursor, screen, static_cast<uint32_t>(cursor_x()), static_cast<uint32_t>(cursor_y()), Palette(0));
	}
	if (const Ptr<WindowGraphics> graphics = window_graphics()) graphics->present(rect);
}

// The software cursor's rectangle copied back from the screen into its
// background and joined to the area to present; presented now (with no
// cursor drawn) where `present` asks for it.
void window_cursor_erase(uint32_t present) {
	civ3::storage_t<UiRect> rect_value{};
	if (!cursor_sprite()) return;
	const int32_t x = cursor_x(), y = cursor_y();
	const uint32_t w = cursor_width(), h = cursor_height();
	surface_copy_area(pending_surface(), screen_surface(), 0, 0, static_cast<uint32_t>(x), static_cast<uint32_t>(y), w, h);
	const UiRect rect = civ3::local_view<UiRect>(rect_value);
	rect.left() = x;
	rect.top() = y;
	rect.right() = static_cast<int32_t>(static_cast<uint32_t>(x) + w);
	rect.bottom() = static_cast<int32_t>(static_cast<uint32_t>(y) + h);
	const UiRect dirty = cursor_dirty();
	platform::rect::unite(civ3::rect_storage(dirty), civ3::rect_storage(dirty), civ3::rect_storage(rect));
	if (!present) return;
	const Sprite cursor = *cursor_sprite();
	cursor_sprite() = nullptr;
	window_present_rectangle(dirty);
	cursor_sprite() = cursor;
	dirty.left() = 0;
	dirty.right() = 0;
}

// The window's tooltip shown above `anchor` (below it where there is no
// room above), centred on it and kept on the screen, as wide as its widest
// line and a space at each side.
void window_show_tip(Window window, gaddr<char> text, UiRect at) {
	if (!text || !at || !font()) return;
	tooltip_hide();
	tooltip_owner() = window;
	int32_t lines = 0, width = 0;
	for (Bytes line(text); ; ) {
		const size_t end = line_end(line.str());
		if (end != std::string_view::npos) line.at<uint8_t>(end) = 0;
		const int32_t space = static_cast<int32_t>(font_text_width(font(), source_literals::str_space.ptr()));
		const int32_t w = static_cast<int32_t>(font_text_width(font(), line.ptr<char>()));
		width = std::max(width, static_cast<int32_t>(static_cast<uint32_t>(w) + 2 * static_cast<uint32_t>(space)));
		++lines;
		if (end == std::string_view::npos) break;
		line.at<uint8_t>(end) = '^';
		line = line + static_cast<uint32_t>(end + 1);
	}
	const int32_t height = static_cast<int32_t>(static_cast<uint32_t>(line_height(font())) * static_cast<uint32_t>(lines));
	int32_t top = static_cast<int32_t>(static_cast<uint32_t>(at.top()) - static_cast<uint32_t>(height));
	if (top < 0) top = at.bottom();
	int32_t left = static_cast<int32_t>(static_cast<uint32_t>(at.right()) - static_cast<uint32_t>(width) + static_cast<uint32_t>(at.left())) / 2;
	if (left < 0) left = 0;
	else if (const int32_t screen_width = civ3::ui::screen_width(); static_cast<int32_t>(static_cast<uint32_t>(left) + static_cast<uint32_t>(width)) > screen_width)
		left = static_cast<int32_t>(static_cast<uint32_t>(civ3::ui::screen_width()) - static_cast<uint32_t>(width));
	const UiRect box = tooltip_box();
	box.left() = left;
	box.top() = top;
	box.right() = static_cast<int32_t>(static_cast<uint32_t>(left) + static_cast<uint32_t>(width));
	box.bottom() = static_cast<int32_t>(static_cast<uint32_t>(top) + static_cast<uint32_t>(height));
	tooltip_text().set(text.as<uint8_t>());
	window_present_rectangle(box);
}

// The tooltip shown taken away: the windows under it drawn again and its
// rectangle presented.
uint32_t tooltip_hide() {
	if (!tooltip_text()) return 0;
	tooltip_owner() = nullptr;
	tooltip_text().set(nullptr);
	const UiRect box = tooltip_box();
	windows_redraw(box, Window(0));
	window_present_rectangle(box);
	return 0u;
}

} // namespace civ3::engine

