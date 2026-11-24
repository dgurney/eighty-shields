#include "civ3/engine/window_state.h"
// The edit field's wrap, its caret's place and its paint. The locals whose
// addresses they pass on (the asterisks' buffer, the starts of the lines,
// the rectangle and the count of lines) stay where the original's frames
// have them, and they call from below them.
#include "civ3/guest/override.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"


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
	civ3::ScrollBar scroll() const { return f.scroll_bar(); }
	int32_t line_height() const { return ef::line_height(c, f, depth); }
	int32_t baseline_height() const {
		return s32(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth, civ3::Surface(c, surface())));
	}
	int32_t width(uint32_t text, int32_t n) const {
		return s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, depth, civ3::Surface(c, surface()), text,
			u(n)));
	}
	bool shown() const { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		civ3::Window(c, scroll().addr)) != 0; }
	int32_t scroll_width() const { return ef::surface_width(c, scroll().form().surface().addr, depth); }
	void wrap(uint32_t text, int32_t width, uint32_t lines, uint32_t count) const {
		civ3::direct_at<civ3::engine::surface_wrap>(c, depth, civ3::Surface(c, surface()), text,
			static_cast<int32_t>(u(width)), lines, count);
	}
	void replace_colour(int32_t x, int32_t y, int32_t w, int32_t h, int32_t from, int32_t to) const {
		civ3::direct_at<civ3::engine::surface_replace_colour>(c, depth, civ3::Surface(c, surface()), u(x), u(y),
			u(w), u(h), u(from), u(to));
	}
	int32_t line_at(int32_t offset, uint32_t lines, int32_t count) const {
		return civ3::direct_at<civ3::ui::text_field_line_at>(c, depth, f, offset,
			civ3::gaddr<civ3::gaddr<const char>>(lines), count);
	}
	int32_t first_line() const { return scroll().position(); }
};

} // namespace

// The starts of its lines (0x00623ad0), as many as its rectangle less its
// padding (and its scroll bar's width where that is shown) wraps its text
// (or its asterisks) into, to `lines`, and their count to `count`: 1 and no
// wrap for a field of one line.
void civ3::ui::edit_field_wrap(rc::Cpu& c, TextField f, gaddr<gaddr<const char>> lines, gaddr<int32_t> count) {
	const ::Frame fr{c, f, 0x124};
	const civ3::Frame frame(c);
	const uint32_t buffer = frame.local<char[ef::mask_size]>(0x100).addr;
	const UiRect rect = frame.local<UiRect>(0x114);
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_wrap");
	if (ef::masked(f)) ef::mask(c, f, buffer);
	if (const JglSurface jgl = drawing_surface(c, f.form().surface()); jgl)
		jgl.copy_bounds_at(c, fr.depth, Clip(c, rect.addr));
	rect.left() += f.padding();
	rect.right() -= f.padding();
	deref(c, count) = 1;
	if (rows <= 1) return;
	if (fr.shown()) rect.right() -= fr.scroll_width();
	fr.wrap(ef::masked(f) ? buffer : f.text().get(), rect.right() - rect.left(), lines.addr, count.addr);
}
CIV3_ADAPTER(edit_field_wrap, civ3::ui::edit_field_wrap);

// Where its text's `offset` is drawn (0x00623c60), from the starts of its
// lines and their count: to `x` the width of its line up to it and the
// padding, to `y` the line's top, its index from the first shown.
void civ3::ui::edit_field_caret_point(rc::Cpu& c, TextField f, gaddr<gaddr<const char>> lines, int32_t count,
	int32_t offset, gaddr<int32_t> x, gaddr<int32_t> y) {
	const ::Frame fr{c, f, 0};
	const int32_t line = fr.line_at(offset, lines.addr, count);
	const uint32_t start = Bytes(c, lines).at<gaddr<const char>>(4 * u(fr.first_line() + line)).get();
	deref(c, x) = fr.width(start, s32(f.text().get() - start) + offset) + f.padding();
	const int32_t top = fr.line_height() * line;
	deref(c, y) = top;
}
CIV3_ADAPTER(edit_field_caret_point, civ3::ui::edit_field_caret_point);

// Its paint (slot 0x58, 0x00623cd0).
void civ3::ui::edit_field_paint(rc::Cpu& c, TextField f) {
	const ::Frame fr{c, f, 0x1144};
	const civ3::Frame entry(c);
	const Local<int32_t> line_count = entry.local<int32_t>(0x1124);
	const UiRect rect = entry.local<UiRect>(0x1114);
	const uint32_t rect_at = rect.addr, buffer = entry.local<char[ef::mask_size]>(0x1100).addr;
	const Array<Ptr<Field<const char>>, ef::line_capacity> lines_data = entry.local<gaddr<const char>[ef::line_capacity]>(0x1000);
	const uint32_t lines = lines_data.addr;
	const engine::WindowSystemState input_state = engine::window_system(c);
	const uint32_t input = input_state.input_holder().get(), input2 = input_state.secondary_input_holder().get();
	// The caret is drawn while it blinks on and while the field holds the
	// mouse.
	const bool caret_drawn = f.blink() || input == f.addr || (input2 == f.addr && input);
	const int32_t line_height = fr.line_height();
	const int32_t descent = line_height - fr.baseline_height();
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_paint");
	const bool masked = ef::masked(f);
	if (masked) ef::mask(c, f, buffer);
	const Surface surface = f.form().surface();
	if (const JglSurface jgl = drawing_surface(c, surface); jgl) jgl.reset_clip_at(c, fr.depth);
	civ3::direct_at<civ3::engine::form_clear>(c, fr.depth, civ3::Form(c, f.addr), u(f.background()));
	if (const JglSurface jgl = drawing_surface(c, surface); jgl) jgl.copy_bounds_at(c, fr.depth, Clip(c, rect_at));
	for (int32_t k = 0; k < f.frame_width(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, fr.depth, surface, civ3::Clip(c, rect_at),
			u(f.frame_light()), u(f.frame_dark()));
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
	line_count.set(1);
	const auto shown_text = [&] { return masked ? buffer : f.text().get(); };
	const auto wrap = [&] { fr.wrap(shown_text(), rect.right() - rect.left(), lines, line_count.ptr().addr); };
	const auto count = [&] { return line_count.get(); };
	const civ3::ScrollBar scroll = fr.scroll();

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
		if (!fr.shown() || scroll.maximum() != last) {
			civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, fr.depth, scroll, 0, last);
			scroll.form().window().open_at(c, fr.depth, 0u);
		}
		rect.right() -= fr.scroll_width();
		line_count.set(1);
		if (rows > 1) wrap();
	} else if (fr.shown()) {
		civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, fr.depth, scroll, 0, 0);
		scroll.form().window().close_at(c, fr.depth);
	} else {
		wrap();
	}

	// A change scrolls the caret's line into view.
	const auto line = [&](int32_t k) { return s32(lines_data[u(k)].get()); };
	const auto caret_at = [&] { return s32(f.text().get() + u(f.caret())); };
	const auto set_first = [&](int32_t k) { civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, fr.depth, scroll, k); };
	if (rows > 1 && f.changed() && count() > rows) {
		while (caret_at() < line(fr.first_line())) set_first(fr.first_line() - 1);
		if ((fr.first_line() + 1) * rows < count() && caret_at() > line(fr.first_line() + rows - 1)) {
			for (;;) {
				if (fr.first_line() + rows - 1 >= count()) break;
				set_first(fr.first_line() + 1);
				if (fr.first_line() == scroll.maximum()) break;
				if (caret_at() <= line(fr.first_line() + rows - 1)) break;
			}
		}
	}

	// Its text, and its caret.
	civ3::direct_at<civ3::engine::surface_set_clip>(c, fr.depth, civ3::Surface(c, fr.surface()),
		civ3::Clip(c, rect_at));
	const auto text_width = [&](uint32_t text) { return static_cast<uint32_t>(Bytes(c, text).str().size()); };
	if (rows == 1) {
		if (masked) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, fr.depth,
				civ3::Surface(c, fr.surface()), buffer, civ3::Clip(c, rect_at),
				static_cast<int32_t>(text_width(buffer)));
		} else if (const uint32_t from = f.text().get() + u(f.first_shown())) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, fr.depth,
				civ3::Surface(c, fr.surface()), from, civ3::Clip(c, rect_at),
				static_cast<int32_t>(text_width(from)));
		}
	} else {
		civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, fr.depth, civ3::Surface(c, fr.surface()),
			u(line(fr.first_line())), civ3::Clip(c, rect_at), 0, 0);
	}
	const int32_t half = descent / 2;
	// The caret's top, which a field of several lines has only where its
	// caret's line is shown (below).
	int32_t caret_top = 0;
	bool caret_shown = true;
	int32_t caret_x = 0;
	if (rows == 1) {
		const int32_t height = ef::surface_height(c, fr.surface(), fr.depth);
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
		const int32_t color = f.form().surface().text_colors()[0];
		const int32_t bottom = fr.line_height() + caret_top;
		civ3::direct_at<civ3::engine::surface_vline>(c, fr.depth, civ3::Surface(c, fr.surface()), u(caret_x),
			u(caret_top), u(bottom), u(color));
	}

	// The selection, where there is one and the field has the focus: its
	// background's and its text's colours swapped for the selection's (the
	// text's colour for its background without one, the field's background
	// for its text), through the selection's colour and one more.
	const auto finish = [&] {
		f.changed() = 0;
	};
	if (f.selection() == f.caret()) return finish();
	if (!civ3::direct_at<edit_field_focused>(c, fr.depth, f)) return finish();
	const int32_t text_color = f.form().surface().text_colors()[0];
	const auto swap = [&](int32_t x, int32_t y, int32_t w, const auto& height) {
		const int32_t marked = f.selected_background() != -1 ? f.selected_background() : text_color;
		const int32_t marked_text = f.selected_text() != -1 ? f.selected_text() : f.background();
		fr.replace_colour(x, y, w, height(), f.background(), marked + 1);
		fr.replace_colour(x, y, w, height(), f.form().surface().text_colors()[0], marked_text);
		fr.replace_colour(x, y, w, height(), marked + 1, marked);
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
		// where the caret's line is shown (docs/re/departures.md).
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
CIV3_ADAPTER(edit_field_paint, civ3::ui::edit_field_paint);
