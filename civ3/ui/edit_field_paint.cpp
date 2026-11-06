// The edit field's wrap, its caret's place and its paint
// (docs/re/engine-controls.md, "The edit field's paint"). The locals whose
// addresses they pass on (the asterisks' buffer, the starts of the lines,
// the rectangle and the count of lines) stay where the original's frames
// have them, and they call from below them.
#include "civ3/override.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_wrap);
CIV3_HAND_WRITTEN(surface_text_width_n);
CIV3_HAND_WRITTEN(surface_tint);
CIV3_HAND_WRITTEN(surface_vline);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_wrapped_text);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(text_field_line_at);
CIV3_HAND_WRITTEN(edit_field_focused);

namespace {

using civ3::TextField;
namespace ef = civ3::edit_field;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The method's frame below its entry esp, and its locals in it.
struct Frame {
	rc::Cpu& c;
	TextField f;
	uint32_t depth;

	uint32_t surface() const { return ef::surface(f); }
	uint32_t scroll() const { return f.addr + TextField::scroll_at; }
	int32_t line_height() const { return ef::line_height(c, f, depth); }
	int32_t baseline_height() const {
		return s32(civ3::method_at(c, depth, civ3_surface_baseline_height, surface()));
	}
	int32_t width(uint32_t text, int32_t n) const {
		return s32(civ3::method_at(c, depth, civ3_surface_text_width_n, surface(), {text, u(n)}));
	}
	bool shown() const { return civ3::method_at(c, depth, civ3_window_shown, scroll()) != 0; }
	int32_t scroll_width() const { return ef::jgl_size(c, scroll() + TextField::surface_at, ef::jgl_width, depth); }
	void wrap(uint32_t text, int32_t width, uint32_t lines, uint32_t count) const {
		civ3::method_at(c, depth, civ3_surface_wrap, surface(), {text, u(width), lines, count});
	}
	void tint(int32_t x, int32_t y, int32_t w, int32_t h, int32_t from, int32_t to) const {
		civ3::method_at(c, depth, civ3_surface_tint, surface(), {u(x), u(y), u(w), u(h), u(from), u(to)});
	}
	int32_t line_at(int32_t offset, uint32_t lines, int32_t count) const {
		return s32(civ3::method_at(c, depth, civ3_text_field_line_at, f.addr, {u(offset), lines, u(count)}));
	}
	int32_t first_line() const { return s32(rc::rd32(c.mem, f.addr + ef::first_line)); }
};

} // namespace

// The starts of its lines (0x00623ad0), as many as its rectangle less its
// padding (and its scroll bar's width where that is shown) wraps its text
// (or its asterisks) into, to `lines`, and their count to `count`: 1 and no
// wrap for a field of one line.
CIV3_THISCALL(edit_field_wrap, 2) {
	const Frame fr{c, TextField(c, c.ecx), 0x124};
	const TextField f = fr.f;
	const uint32_t lines = A(0), count = A(1);
	const uint32_t buffer = c.esp - 0x100, rect_at = c.esp - 0x114;
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_wrap");
	if (ef::masked(f)) ef::mask(c, f, buffer);
	if (const uint32_t jgl = rc::rd32(c.mem, fr.surface() + 4)) civ3::virtual_at(c, fr.depth, jgl, ef::jgl_rect, {rect_at});
	const civ3::UiRect rect(c, rect_at);
	rect.left() += f.padding();
	rect.right() -= f.padding();
	rc::wr32(c.mem, count, 1);
	if (rows <= 1) return 1;
	if (fr.shown()) rect.right() -= fr.scroll_width();
	fr.wrap(ef::masked(f) ? buffer : f.text().get(), rect.right() - rect.left(), lines, count);
	return c.eax;
}

// Where its text's `offset` is drawn (0x00623c60), from the starts of its
// lines and their count: to `x` the width of its line up to it and the
// padding, to `y` the line's top, its index from the first shown.
CIV3_THISCALL(edit_field_caret_point, 5) {
	const Frame fr{c, TextField(c, c.ecx), 0};
	const TextField f = fr.f;
	const uint32_t lines = A(0), count = A(1), x = A(3), y = A(4);
	const int32_t offset = s32(A(2));
	const int32_t line = fr.line_at(offset, lines, s32(count));
	const uint32_t start = rc::rd32(c.mem, lines + 4 * u(fr.first_line() + line));
	rc::wr32(c.mem, x, u(fr.width(start, s32(f.text().get() - start) + offset) + f.padding()));
	const int32_t top = fr.line_height() * line;
	rc::wr32(c.mem, y, u(top));
	return u(top);
}

// Its paint (slot 0x58, 0x00623cd0; docs/re/engine-controls.md, "The edit
// field's paint").
CIV3_THISCALL(edit_field_paint, 0) {
	const Frame fr{c, TextField(c, c.ecx), 0x1144};
	const TextField f = fr.f;
	const uint32_t count_at = c.esp - 0x1124, rect_at = c.esp - 0x1114, buffer = c.esp - 0x1100,
	               lines = c.esp - 0x1000;
	const auto state = [&](uint32_t at) { return rc::rd32(c.mem, civ3::globals::ui_defaults + at); };
	const uint32_t input = state(civ3::ui::window_state::input), input2 = state(civ3::ui::window_state::input2);
	// The caret is drawn while it blinks on and while the field holds the
	// mouse.
	const bool caret_drawn = f.blink() || input == f.addr || (input2 == f.addr && input);
	const int32_t line_height = fr.line_height();
	const int32_t descent = line_height - fr.baseline_height();
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_paint");
	const bool masked = ef::masked(f);
	if (masked) ef::mask(c, f, buffer);
	const uint32_t jgl = rc::rd32(c.mem, fr.surface() + 4);
	if (jgl) civ3::virtual_at(c, fr.depth, jgl, 0xc4);
	civ3::method_at(c, fr.depth, civ3_form_clear, f.addr, {u(f.background())});
	if (const uint32_t now = rc::rd32(c.mem, fr.surface() + 4)) civ3::virtual_at(c, fr.depth, now, ef::jgl_rect, {rect_at});
	const civ3::UiRect rect(c, rect_at);
	for (int32_t k = 0; k < f.frame_width(); ++k) {
		civ3::method_at(c, fr.depth, civ3_surface_draw_frame_rect, fr.surface(),
		                {rect_at, u(f.frame_light()), u(f.frame_dark())});
		rect.left() += 1;
		rect.top() += 1;
		rect.right() -= 1;
		rect.bottom() -= 1;
	}
	// Back out to the frame's edge, less the padding across.
	const int32_t frame = f.frame_width(), inset = frame - f.padding();
	rect.left() -= inset;
	rect.right() += inset;
	rect.top() -= frame;
	rect.bottom() += frame;
	rc::wr32(c.mem, count_at, 1);
	const auto shown_text = [&] { return masked ? buffer : f.text().get(); };
	const auto wrap = [&] { fr.wrap(shown_text(), rect.right() - rect.left(), lines, count_at); };
	const auto count = [&] { return s32(rc::rd32(c.mem, count_at)); };
	const civ3::ScrollBar scroll(c, fr.scroll());

	// Its lines, with the scroll bar shown where they are more than it
	// shows, and its range their count past its rows.
	if (rows > 1) {
		if (fr.shown()) rect.right() -= fr.scroll_width();
		wrap();
	}
	if (count() > rows) {
		if (!fr.shown()) {
			rect.right() -= fr.scroll_width();
			wrap();
		}
		const int32_t last = count() - rows + 1;
		if (!fr.shown() || s32(rc::rd32(c.mem, f.addr + ef::last_first_line)) != last) {
			civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, fr.depth, scroll, 0, last);
			civ3::virtual_at(c, fr.depth, scroll.addr, 4, {0});
		}
		rect.right() -= fr.scroll_width();
		rc::wr32(c.mem, count_at, 1);
		if (rows > 1) wrap();
	} else if (fr.shown()) {
		civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, fr.depth, scroll, 0, 0);
		civ3::virtual_at(c, fr.depth, scroll.addr, 8);
	} else {
		wrap();
	}

	// A change scrolls the caret's line into view.
	const auto line = [&](int32_t k) { return s32(rc::rd32(c.mem, lines + 4 * u(k))); };
	const auto caret_at = [&] { return s32(f.text().get() + u(f.caret())); };
	const auto set_first = [&](int32_t k) { civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, fr.depth, scroll, k); };
	if (rows > 1 && f.changed() && count() > rows) {
		while (caret_at() < line(fr.first_line())) set_first(fr.first_line() - 1);
		if ((fr.first_line() + 1) * rows < count() && caret_at() > line(fr.first_line() + rows - 1)) {
			for (;;) {
				if (fr.first_line() + rows - 1 >= count()) break;
				set_first(fr.first_line() + 1);
				if (fr.first_line() == s32(rc::rd32(c.mem, f.addr + ef::last_first_line))) break;
				if (caret_at() <= line(fr.first_line() + rows - 1)) break;
			}
		}
	}

	// Its text, and its caret.
	civ3::method_at(c, fr.depth, civ3_surface_set_clip, fr.surface(), {rect_at});
	const auto text_width = [&](uint32_t text) { return u(static_cast<int32_t>(std::strlen(civ3::ptr(c, text)))); };
	if (rows == 1) {
		if (masked) {
			civ3::method_at(c, fr.depth, civ3_surface_draw_text_left_in_rect, fr.surface(),
			                {buffer, rect_at, text_width(buffer)});
		} else if (const uint32_t from = f.text().get() + u(f.first_shown())) {
			civ3::method_at(c, fr.depth, civ3_surface_draw_text_left_in_rect, fr.surface(), {from, rect_at, text_width(from)});
		}
	} else {
		civ3::method_at(c, fr.depth, civ3_surface_draw_wrapped_text, fr.surface(),
		                {u(line(fr.first_line())), rect_at, 0, 0});
	}
	const int32_t half = descent / 2;
	// The caret's top, which a field of several lines has only where its
	// caret's line is shown (below).
	int32_t caret_top = 0;
	bool caret_shown = true;
	int32_t caret_x = 0;
	if (rows == 1) {
		const int32_t height = ef::jgl_size(c, fr.surface(), ef::jgl_height, fr.depth);
		caret_top = (height - fr.line_height()) >> 1;
		caret_x = masked ? fr.width(buffer, f.caret() - f.first_shown())
		                 : fr.width(f.text().get() + u(f.first_shown()), f.caret() - f.first_shown());
		caret_x += f.padding();
	} else {
		const int32_t caret_line = fr.line_at(f.caret(), lines, count());
		caret_shown = caret_line >= 0 && fr.first_line() + caret_line < count();
		if (caret_shown) {
			caret_top = fr.line_height() * caret_line - half;
			const uint32_t start = u(line(fr.first_line() + caret_line));
			caret_x = fr.width(start, s32(f.text().get() - start) + f.caret()) + f.padding();
		}
	}
	if (caret_shown && caret_drawn) {
		const int32_t color = s32(rc::rd32(c.mem, f.addr + ef::text_color));
		const int32_t bottom = fr.line_height() + caret_top;
		civ3::method_at(c, fr.depth, civ3_surface_vline, fr.surface(), {u(caret_x), u(caret_top), u(bottom), u(color)});
	}

	// The selection, where there is one and the field has the focus: its
	// background's and its text's colours swapped for the selection's (the
	// text's colour for its background without one, the field's background
	// for its text), through the selection's colour and one more.
	const auto finish = [&] {
		f.changed() = 0;
		return c.eax;
	};
	if (f.selection() == f.caret()) return finish();
	if (!civ3::method_at(c, fr.depth, civ3_edit_field_focused, f.addr)) return finish();
	const int32_t text_color = s32(rc::rd32(c.mem, f.addr + ef::text_color));
	const auto swap = [&](int32_t x, int32_t y, int32_t w, const auto& height) {
		const int32_t marked = f.selected_background() != -1 ? f.selected_background() : text_color;
		const int32_t marked_text = f.selected_text() != -1 ? f.selected_text() : f.background();
		fr.tint(x, y, w, height(), f.background(), marked + 1);
		fr.tint(x, y, w, height(), s32(rc::rd32(c.mem, f.addr + ef::text_color)), marked_text);
		fr.tint(x, y, w, height(), marked + 1, marked);
	};
	const int32_t anchor = f.selection(), caret = f.caret();
	const uint32_t text = f.text().get();
	if (rows <= 1) {
		int32_t x = 0, w = 0;
		if (anchor > caret) {
			x = fr.width(masked ? buffer : text + u(f.first_shown()), caret - f.first_shown()) + f.padding();
			w = fr.width(masked ? buffer : text + u(caret), anchor - caret);
		} else {
			const int32_t start = anchor > f.first_shown() ? anchor : f.first_shown();
			x = fr.width(masked ? buffer : text + u(f.first_shown()), start - f.first_shown()) + f.padding();
			w = fr.width(masked ? buffer : text + u(start), caret - anchor);
		}
		swap(x, caret_top, w, [&] { return fr.line_height(); });
		return finish();
	}
	const int32_t caret_line = fr.line_at(caret, lines, count());
	const int32_t anchor_line = fr.line_at(anchor, lines, count());
	const auto start_of = [&](int32_t k) { return u(line(fr.first_line() + k)); };
	if (caret_line == anchor_line) {
		// The original reads the caret's top from a local that it sets only
		// where the caret's line is shown (docs/re/engine-controls.md).
		const int32_t top = caret_shown ? caret_top : line_height * caret_line - half;
		const int32_t from = anchor > caret ? caret : anchor, to = anchor > caret ? anchor : caret;
		const uint32_t start = start_of(caret_line);
		const int32_t x = fr.width(start, s32(text + u(from) - start)) + f.padding();
		const int32_t w = fr.width(text + u(from), to - from);
		swap(x, top, w, [&] { return fr.baseline_height() + descent; });
		return finish();
	}
	// Across lines: the rest of the first line from the selection's start,
	// the lines between whole, and the last line up to its end.
	const int32_t first = caret_line < anchor_line ? caret_line : anchor_line;
	const int32_t last = caret_line < anchor_line ? anchor_line : caret_line;
	const int32_t from = caret_line < anchor_line ? caret : anchor, to = caret_line < anchor_line ? anchor : caret;
	const uint32_t start = start_of(first);
	const int32_t x = fr.width(start, s32(text + u(from) - start)) + f.padding();
	const int32_t w = rect.right() - rect.left() - f.padding() - x;
	int32_t y = fr.line_height() * first - half;
	swap(x, y, w, [&] { return fr.line_height(); });
	const int32_t between = last - first - 1;
	if (between <= 0) {
		y += fr.line_height();
	} else {
		y += fr.line_height();
		const int32_t full = rect.right() - 2 * f.padding() - rect.left();
		const int32_t part = fr.line_height() * (between - 1);
		const int32_t height = part + fr.line_height();
		swap(f.padding(), y, full, [&] { return height; });
		y += height;
	}
	const uint32_t end = start_of(last);
	const int32_t end_width = fr.width(end, s32(text + u(to) - end));
	const int32_t below = fr.line_height() * last - y;
	const int32_t height = fr.baseline_height() + half + below;
	swap(f.padding(), y, end_width, [&] { return height; });
	return finish();
}
