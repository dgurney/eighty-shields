#include "civ3/engine/window_state.h"
// The edit field's wrap, its caret's place and its paint. The locals whose
// addresses they pass on (the asterisks' buffer, the starts of the lines,
// the rectangle and the count of lines) stay where the original's frames
// have them, and they call from below them.
#include "civ3/guest/override.h"
#include "civ3/guest/word.h"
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
using civ3::gaddr;
using civ3::Surface;
namespace ef = civ3::edit_field;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// Whether `a` is below `b` as the original compares two of the text's
// places, as signed dwords (jl). A masked field's line starts point into its
// wrap's local on the stack.
bool signed_below(gaddr<const char> a, gaddr<const char> b) { return civ3::above_signed(b, a); }

// The method's frame below its entry esp, and its locals in it.
struct Frame {
	rc::Cpu& c;
	TextField f;
	uint32_t depth;

	Surface surface() const { return ef::surface(f); }
	civ3::ScrollBar scroll() const { return f.scroll_bar(); }
	int32_t line_height() const { return ef::line_height(c, f, depth); }
	int32_t baseline_height() const {
		return s32(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth, surface()));
	}
	int32_t width(gaddr<const char> text, int32_t n) const {
		return s32(civ3::direct_at<civ3::engine::surface_text_width_n>(c, depth, surface(), text,
			u(n)));
	}
	bool shown() const { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		scroll().as<civ3::Window>()) != 0; }
	int32_t scroll_width() const { return ef::surface_width(c, scroll().form().surface(), depth); }
	void wrap(gaddr<const char> text, int32_t width, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count) const {
		civ3::direct_at<civ3::engine::surface_wrap>(c, depth, surface(), text,
			static_cast<int32_t>(u(width)), lines, count);
	}
	void replace_colour(int32_t x, int32_t y, int32_t w, int32_t h, int32_t from, int32_t to) const {
		civ3::direct_at<civ3::engine::surface_replace_colour>(c, depth, surface(), u(x), u(y),
			u(w), u(h), u(from), u(to));
	}
	int32_t line_at(int32_t offset, gaddr<gaddr<const char>> lines, int32_t count) const {
		return civ3::direct_at<civ3::ui::text_field_line_at>(c, depth, f, offset, lines, count);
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

	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_wrap");
	if (ef::masked(f)) ef::mask(c, f, buffer.as<char>());
	if (const JglSurface jgl = drawing_surface(c, f.form().surface()); jgl)
		jgl.copy_bounds_at(c, fr.depth, rect.as<Clip>());
	rect.left() += f.padding();
	rect.right() -= f.padding();
	deref(c, count) = 1;
	if (rows <= 1) return;
	if (fr.shown()) rect.right() -= fr.scroll_width();
	fr.wrap(ef::masked(f) ? buffer.as<const char>() : f.text().get().as<const char>(), rect.right() - rect.left(), lines,
	        count.as<uint32_t>());
}
CIV3_ADAPTER(edit_field_wrap, civ3::ui::edit_field_wrap);

// Where its text's `offset` is drawn (0x00623c60), from the starts of its
// lines and their count: to `x` the width of its line up to it and the
// padding, to `y` the line's top, its index from the first shown.
void civ3::ui::edit_field_caret_point(rc::Cpu& c, TextField f, gaddr<gaddr<const char>> lines, int32_t count,
	int32_t offset, gaddr<int32_t> x, gaddr<int32_t> y) {
	const ::Frame fr{c, f, 0};
	const int32_t line = fr.line_at(offset, lines, count);
	const gaddr<const char> start = elements(c, lines)[u(fr.first_line() + line)].get();
	deref(c, x) = fr.width(start, f.text().get().as<const char>() - start + offset) + f.padding();
	const int32_t top = fr.line_height() * line;
	deref(c, y) = top;
}
CIV3_ADAPTER(edit_field_caret_point, civ3::ui::edit_field_caret_point);

// Its paint (slot 0x58, 0x00623cd0).
void civ3::ui::edit_field_paint(rc::Cpu& c, TextField f) {
	const ::Frame fr{c, f, 0x1144};

	civ3::storage_t<int32_t> line_count_storage{};
	const Local<int32_t> line_count = civ3::local_view<int32_t>(line_count_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const civ3::Clip rect_at = rect.as<civ3::Clip>();
	civ3::storage_t<char[ef::mask_size]> buffer_storage{};
	const gaddr<char> buffer = civ3::local_view<char[ef::mask_size]>(buffer_storage).ptr();
	civ3::storage_t<gaddr<const char>[ef::line_capacity]> lines_data_storage{};
	const Array<Ptr<Field<const char>>, ef::line_capacity> lines_data = civ3::local_view<gaddr<const char>[ef::line_capacity]>(lines_data_storage);
	const gaddr<gaddr<const char>> lines = lines_data.ptr();
	const engine::WindowSystemState input_state = engine::window_system(c);
	const gaddr<civ3::Window> input = input_state.input_holder().get(), input2 = input_state.secondary_input_holder().get();
	// The caret is drawn while it blinks on and while the field holds the
	// mouse.
	const bool caret_drawn = f.blink() || civ3::same_place(input, f) || (civ3::same_place(input2, f) && input);
	const int32_t line_height = fr.line_height();
	const int32_t descent = line_height - fr.baseline_height();
	const int32_t rows = ef::rows(c, f, fr.depth, "edit_field_paint");
	const bool masked = ef::masked(f);
	if (masked) ef::mask(c, f, buffer);
	const Surface surface = f.form().surface();
	if (const JglSurface jgl = drawing_surface(c, surface); jgl) jgl.reset_clip_at(c, fr.depth);
	civ3::direct_at<civ3::engine::form_clear>(c, fr.depth, f.as<civ3::Form>(), u(f.background()));
	if (const JglSurface jgl = drawing_surface(c, surface); jgl) jgl.copy_bounds_at(c, fr.depth, rect_at);
	for (int32_t k = 0; k < f.frame_width(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, fr.depth, surface, rect_at,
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
	const auto shown_text = [&] { return masked ? buffer.as<const char>() : f.text().get().as<const char>(); };
	const auto wrap = [&] { fr.wrap(shown_text(), rect.right() - rect.left(), lines, line_count.ptr().as<uint32_t>()); };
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
	const auto line = [&](int32_t k) { return lines_data[u(k)].get(); };
	const auto caret_at = [&] { return f.text().get().as<const char>() + f.caret().get(); };
	const auto set_first = [&](int32_t k) { civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, fr.depth, scroll, k); };
	if (rows > 1 && f.changed() && count() > rows) {
		while (signed_below(caret_at(), line(fr.first_line()))) set_first(fr.first_line() - 1);
		if ((fr.first_line() + 1) * rows < count() && signed_below(line(fr.first_line() + rows - 1), caret_at())) {
			for (;;) {
				if (fr.first_line() + rows - 1 >= count()) break;
				set_first(fr.first_line() + 1);
				if (fr.first_line() == scroll.maximum()) break;
				if (!signed_below(line(fr.first_line() + rows - 1), caret_at())) break;
			}
		}
	}

	// Its text, and its caret.
	civ3::direct_at<civ3::engine::surface_set_clip>(c, fr.depth, fr.surface(),
		rect_at);
	const auto text_width = [&](gaddr<const char> text) { return static_cast<uint32_t>(civ3::Bytes(c, text).str().size()); };
	if (rows == 1) {
		if (masked) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, fr.depth,
				fr.surface(), buffer, rect_at,
				static_cast<int32_t>(text_width(buffer)));
		} else if (const gaddr<int8_t> from = f.text().get() + u(f.first_shown())) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, fr.depth,
				fr.surface(), from.as<const char>(), rect_at,
				static_cast<int32_t>(text_width(from.as<const char>())));
		}
	} else {
		civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, fr.depth, fr.surface(),
			line(fr.first_line()), rect_at, nullptr, nullptr);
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
		                 : fr.width((f.text().get() + f.first_shown().get()).as<const char>(), f.caret() - f.first_shown());
		caret_x += f.padding();
	} else {
		const int32_t caret_line = fr.line_at(f.caret(), lines, count());
		caret_shown = caret_line >= 0 && fr.first_line() + caret_line < count();
		if (caret_shown) {
			caret_top = fr.line_height() * caret_line - half;
			const gaddr<const char> start = line(fr.first_line() + caret_line);
			caret_x = fr.width(start, f.text().get().as<const char>() - start + f.caret()) + f.padding();
		}
	}
	if (caret_shown && caret_drawn) {
		const int32_t color = f.form().surface().text_colors()[0];
		const int32_t bottom = fr.line_height() + caret_top;
		civ3::direct_at<civ3::engine::surface_vline>(c, fr.depth, fr.surface(), u(caret_x),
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
	const gaddr<const char> text = f.text().get().as<const char>();
	if (rows <= 1) {
		int32_t x = 0, w = 0;
		if (anchor > caret) {
			x = fr.width(masked ? buffer.as<const char>() : text + static_cast<int32_t>(f.first_shown()), caret - f.first_shown()) + f.padding();
			w = fr.width(masked ? buffer.as<const char>() : text + static_cast<int32_t>(caret), anchor - caret);
		} else {
			const int32_t start = anchor > f.first_shown() ? anchor : f.first_shown();
			x = fr.width(masked ? buffer.as<const char>() : text + static_cast<int32_t>(f.first_shown()), start - f.first_shown()) + f.padding();
			w = fr.width(masked ? buffer.as<const char>() : text + static_cast<int32_t>(start), caret - anchor);
		}
		swap(x, caret_top, w, [&] { return fr.line_height(); });
		return finish();
	}
	const int32_t caret_line = fr.line_at(caret, lines, count());
	const int32_t anchor_line = fr.line_at(anchor, lines, count());
	const auto start_of = [&](int32_t k) { return line(fr.first_line() + k); };
	if (caret_line == anchor_line) {
		// The original reads the caret's top from a local that it sets only
		// where the caret's line is shown (docs/re/departures.md).
		const int32_t top = caret_shown ? caret_top : line_height * caret_line - half;
		const int32_t from = anchor > caret ? caret : anchor, to = anchor > caret ? anchor : caret;
		const gaddr<const char> start = start_of(caret_line);
		const int32_t x = fr.width(start, text + from - start) + f.padding();
		const int32_t w = fr.width(text + from, to - from);
		swap(x, top, w, [&] { return fr.baseline_height() + descent; });
		return finish();
	}
	// Across lines: the rest of the first line from the selection's start,
	// the lines between whole, and the last line up to its end.
	const int32_t first = caret_line < anchor_line ? caret_line : anchor_line;
	const int32_t last = caret_line < anchor_line ? anchor_line : caret_line;
	const int32_t from = caret_line < anchor_line ? caret : anchor, to = caret_line < anchor_line ? anchor : caret;
	const gaddr<const char> start = start_of(first);
	const int32_t x = fr.width(start, text + from - start) + f.padding();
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
	const gaddr<const char> end = start_of(last);
	const int32_t end_width = fr.width(end, text + to - end);
	const int32_t below = fr.line_height() * last - y;
	const int32_t height = fr.baseline_height() + half + below;
	swap(f.padding(), y, end_width, [&] { return height; });
	return finish();
}
CIV3_ADAPTER(edit_field_paint, civ3::ui::edit_field_paint);
