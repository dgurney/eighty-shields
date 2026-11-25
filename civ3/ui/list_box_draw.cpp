// The list box's measure and its row's draw
// (civ3/include/civ3/ui/list_box.h), `this` the
// box. The row's draw is the box's own vtable's slot 0, which the paint,
// the mouse and the keys call with the row, its place among those shown
// in list_box_shown_row. Its two rectangles, whose addresses it passes on,
// stay where the original's frame has them, 0x20 and 0x10 bytes below the
// entry esp, and every call is made from below them.

#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/scroll_bar.h"

#include <cstring>


namespace {

using civ3::Form;
using civ3::ListBox;
using civ3::ListBoxBase;
using civ3::NameList;
using civ3::UiRect;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
// The guest's wrapping arithmetic, for the texts' widths and the sizes
// the box's owner sets, which nothing bounds.
int32_t add(int32_t a, int32_t b) { return s32(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return s32(u32(a) - u32(b)); }
int32_t mul(int32_t a, int32_t b) { return s32(u32(a) * u32(b)); }

// idiv's quotient and remainder, which trap as the original's do.
int32_t quotient(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}

// The window's flag that keeps the scroll bar's room out of the box's
// size (ListBox::flag_40).
constexpr uint32_t bar_inside = ListBox::flag_40;
// The window's flag under which the box's background is its parent's
// surface (as its paint's).
constexpr uint32_t parent_background = 0x80000;
constexpr uint32_t row_rect_depth = 0x20, frame_rect_depth = 0x10, depth = row_rect_depth;

uint32_t surface_of(ListBox b) { return b.window().surface().addr; }

// The text styles from the part's, but for their text colours, which
// `color` replaces where it is given.
void set_styles(rc::Cpu& c, ListBoxBase p, uint32_t surface, const int32_t* color = nullptr) {
	const auto style = [&]<auto fn>(uint32_t k) {
		const int32_t text = color ? *color : p.text_colors()[k].get();
		civ3::direct_at<fn>(c, depth, civ3::Surface(c, surface),
			u32(text), u32(p.shadow_colors()[k]), u32(p.shadow_dx()[k]), u32(p.shadow_dy()[k]));
	};
	style.operator()<civ3::engine::surface_set_style0>(0);
	style.operator()<civ3::engine::surface_set_style_braces>(1);
	style.operator()<civ3::engine::surface_set_style_brackets>(2);
}

void set_font(rc::Cpu& c, ListBoxBase p, uint32_t surface) {
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::DrawingFont(c, p.fonts()[0]), civ3::DrawingFont(c, p.fonts()[1]), civ3::DrawingFont(c, p.fonts()[2]),
		civ3::DrawingFont(c, 0));
}

// The cursor's row's text, none where the cursor is past the last.
uint32_t cursor_name(NameList rows) { return rows.cursor() ? rows.current().name().get() : 0; }

// The cursor's row's lines (its item's tag), 0 where the cursor is past the
// last.
int32_t cursor_lines(NameList rows) { return rows.cursor() ? s32(rows.current().tag()) : 0; }

// The rows' cursor on row `at` (from the last for a negative one), as the
// original's inlined seek: false, the cursor perhaps on the first, where
// the list is too short.
bool seek(NameList rows, int32_t at) {
	const int32_t count = rows.count();
	if (at > count - 1) return false;
	rows.cursor() = rows.first().get();
	if (at < 0) {
		if (-at > count) return false;
		for (int32_t k = -at; k > 0; --k) rows.cursor() = rows.at_cursor().prev().get();
		rows.index() = count + at;
	} else {
		for (int32_t k = at; k > 0; --k) rows.cursor() = rows.at_cursor().next().get();
		rows.index() = at;
	}
	return true;
}

void set_clip(rc::Cpu& c, uint32_t surface, UiRect rect) {
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, rect.addr));
}

// The cursor's row's text in `rect`: wrapped where it takes more than a
// line, else on one line at the left; what follows a '|' at the right, the
// '|' cut for the while.
void draw_text(rc::Cpu& c, ListBox b, UiRect rect) {
	const NameList rows = b.base().rows();
	const uint32_t surface = surface_of(b);
	const auto text = [&]() {
		if (!rows.first()) return;
		const uint32_t name = cursor_name(rows);
		if (s32(rows.current().tag()) > 1) {
			civ3::direct_at<civ3::engine::surface_draw_wrapped_text>(c, depth, civ3::Surface(c, surface), name,
				civ3::Clip(c, rect.addr), 0, 0);
		} else if (name) {
			civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, depth, civ3::Surface(c, surface), name,
				civ3::Clip(c, rect.addr), civ3::Bytes(c, name).str().size());
		}
	};
	const uint32_t name = rows.first() ? cursor_name(rows) : 0;
	const civ3::Bytes caption(c, name);
	const size_t bar = caption ? caption.str().find('|') : std::string_view::npos;
	if (bar == std::string_view::npos) {
		text();
		return;
	}
	const uint32_t split = static_cast<uint32_t>(bar);
	caption.at<int8_t>(split) = 0;
	text();
	caption.at<int8_t>(split) = '|';
	const civ3::Bytes after = caption + (split + 1);
	civ3::direct_at<civ3::engine::surface_draw_text_right_in_rect>(c, depth, civ3::Surface(c, surface), after.ptr<const char>(),
		civ3::Clip(c, rect.addr), after.str().size());
}

} // namespace

// The measure (0x00616160): 7 for a box of no rows. Otherwise the surface's
// styles and fonts from the part's; a column's rows (its most at most), a
// column's width from the widest text (the part's width where none has
// any), a row's height (the surface's line's and the gap, where the part
// has none of its own), the columns and the window's size, the part's own
// width and height where its look keeps them (the scroll bar's room taken
// from them where the rows do not all fit), the box's rows shown, and its
// layout's bits where they do not fit (1 a box of columns, 2 of one). The
// rows of more than a line wrapped to the column's width, each row's lines
// what the wrap left. The window's width made even. 0.
uint32_t civ3::ui::list_box_draw(rc::Cpu& c, ListBox b) {
	static constexpr const char* fn = "list_box_draw";
	const ListBoxBase p = b.base();
	const NameList rows = p.rows();
	const uint32_t surface = surface_of(b);
	const auto bar_outside = [&] { return !(b.window().window().flags() & bar_inside); };
	if (rows.count() == 0) return 7;
	b.layout() = 0;
	set_styles(c, p, surface);
	set_font(c, p, surface);
	p.column_rows() = rows.count() < p.most_column_rows() ? rows.count() : p.most_column_rows();
	int32_t widest = 0;
	for (int32_t k = 0; k < rows.count(); ++k) {
		rows.advance();
		const int32_t width = s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			civ3::Surface(c, surface), cursor_name(rows)));
		if (width > widest) widest = width;
	}
	if (widest == 0) widest = p.width();
	p.column_width() = add(add(add(p.gap(), add(mul(b.unknown_40(), 2), 2)), p.text_indent()), widest);
	if (p.unknown_4c() == -1)
		p.row_height() = add(s32(civ3::direct_at<civ3::engine::surface_line_height>(c, depth,
			civ3::Surface(c, surface))), p.gap());
	else
		p.row_height() = p.unknown_4c();
	const int32_t margins = mul(p.margin(), 2);
	if ((p.flags() & ListBoxBase::fixed_width) && p.width()) {
		p.window_width() = p.width();
		p.columns() = p.column_count();
		if (p.columns() == 1) p.column_width() = sub(p.window_width(), margins);
		else p.column_width() = sub(p.column_width(), p.gap());
	} else {
		const int32_t columns = p.column_count();
		if (columns == 1) {
			const int32_t natural = add(p.column_width(), margins);
			p.window_width() = p.width() > natural ? p.width() : natural;
			p.column_width() = sub(p.window_width(), margins);
		} else {
			// From the window's width the box had, not the widest text's.
			const int32_t gap = p.gap();
			p.column_width() = sub(quotient(c, add(sub(p.window_width(), margins), gap), columns, fn), gap);
			const int32_t natural = sub(add(mul(add(p.column_width(), gap), columns), margins), gap);
			p.window_width() = p.width() > natural ? p.width() : natural;
		}
		p.columns() = p.column_count();
	}
	if ((p.flags() & ListBoxBase::fixed_height) && p.height()) {
		p.window_height() = p.height();
		p.column_rows() = quotient(
		    c, add(sub(sub(p.window_height(), p.unknown_40()), p.top_margin()), p.gap()), p.row_height(), fn);
		if (bar_outside() && mul(p.column_rows(), p.columns()) < b.lines()) {
			const int32_t bar = civ3::scroll_bar_width(c).get();
			if (p.columns() > 1) {
				p.window_height() = sub(p.height(), bar);
				p.column_rows() = quotient(c, p.window_height(), p.row_height(), fn);
			} else {
				p.window_width() = sub(p.width(), bar);
				p.columns() = 1;
			}
		}
	} else {
		p.window_height() =
		    add(add(sub(mul(p.row_height(), p.column_rows()), p.gap()), p.unknown_40()), p.top_margin());
	}
	p.row_height() = sub(p.row_height(), p.gap());
	const int32_t fit = quotient(c, add(sub(sub(p.window_height(), p.unknown_40()), p.top_margin()), p.gap()),
	                             add(p.row_height(), p.gap()), fn);
	if (rows.count() <= fit) {
		if (p.flags() & ListBoxBase::fixed_width)
			p.column_width() =
			    sub(quotient(c, add(sub(p.window_width(), margins), p.gap()), p.columns(), fn), p.gap());
		else
			p.column_width() = sub(p.window_width(), margins);
	}
	b.shown() = mul(p.column_rows(), p.columns());
	if (b.lines() > b.shown()) {
		if (p.columns() > 1) {
			if (bar_outside()) p.window_height() = add(p.window_height(), civ3::scroll_bar_width(c).get());
			b.layout() = b.layout() | 1;
		} else {
			if (bar_outside()) p.window_width() = add(p.window_width(), civ3::scroll_bar_width(c).get());
			if (p.flags() & ListBoxBase::fixed_width)
				p.column_width() = sub(p.column_width(), quotient(c, civ3::scroll_bar_width(c).get(), p.columns(), fn));
			b.layout() = b.layout() | 2;
		}
	}
	rows.rewind();
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (rows.first() && s32(rows.current().tag()) > 1) {
			civ3::direct_at<civ3::engine::surface_wrap>(c, depth, civ3::Surface(c, surface), cursor_name(rows),
				sub(p.column_width(), p.text_indent()), 0, 0);
			rows.current().tag() = b.window().surface().lines();
		}
		rows.advance();
	}
	if (p.window_width() > 1 && (p.window_width() & 1)) p.window_width() = p.window_width() - 1;
	return 0;
}
CIV3_ADAPTER(list_box_draw, civ3::ui::list_box_draw);

// A row's draw (0x00617540), nothing for a negative one or one past the
// last. Its rectangle: in a box of one column below the rows shown above it
// by their lines, its own lines high; in one of columns at its place in its
// column. It is chosen where it is marked (a box of marks) or selected. The
// box's hook may draw the row's background; else the parent, given the row
// as chosen (2), hovered (1) or neither, may draw it; else the frame's
// sprites, the parent's surface or the background colour do, and the
// part's frame lines. The box's other hook may draw the whole row instead.
// A chosen row of a focused window is filled or tinted with the box's
// colour (and loses the hover); then the box's row callback, the text
// (in the background colour or the box's own where it is chosen), and the
// chosen row's frame lines, where no one else drew its background.
void civ3::ui::list_box_draw_row(rc::Cpu& c, ListBox b, int32_t row) {
	static constexpr const char* fn = "list_box_draw_row";
	const ListBoxBase p = b.base();
	const Form form = b.window();
	const NameList rows = p.rows();
	const uint32_t surface = surface_of(b);
	if (row < 0) return;
	const UiRect rect = civ3::Frame(c).local<UiRect>(row_rect_depth);
	const int32_t pad = p.top_margin(), margin = p.margin();
	rect.left() = margin;
	rect.top() = pad;
	rect.right() = sub(p.column_width(), margin);
	rect.bottom() = add(pad, p.row_height());
	if (p.column_count() == 1) {
		seek(rows, b.top() - 1);
		int32_t above = 0;
		for (int32_t k = sub(row, b.top()); k > 0; --k) {
			rows.advance();
			above = add(above, cursor_lines(rows));
		}
		const int32_t down = mul(add(p.row_height(), p.gap()), above);
		rect.bottom() = add(rect.bottom(), down);
		rect.top() = add(rect.top(), down);
		rows.advance();
		const int32_t lines = cursor_lines(rows);
		rect.bottom() = add(sub(mul(add(p.row_height(), p.gap()), lines), p.gap()), rect.top());
	} else {
		const int32_t at = sub(row, b.top());
		const int32_t across = mul(add(p.column_width(), p.gap()), quotient(c, at, p.column_rows(), fn));
		rect.right() = add(rect.right(), across);
		rect.left() = add(margin, across);
		const int32_t down = mul(add(p.row_height(), p.gap()), remainder(c, at, p.column_rows(), fn));
		rect.top() = add(down, pad);
		rect.bottom() = add(rect.bottom(), down);
	}
	if (row >= rows.count()) return;
	bool chosen;
	if (!b.unknown_0c()) {
		chosen = p.selected() == row;
	} else {
		seek(rows, row);
		chosen = (rows.first() ? rows.current() : civ3::NameItem(c, 0)).unknown_8() != 0;
	}
	const auto shown = [&] { return civ3::list_box_shown_row(c).get(); };
	set_clip(c, surface, rect);
	uint32_t drawn = 0;
	if (const civ3::Code<uint32_t(Form, int32_t, int32_t, UiRect)> hook(b.draw_row_background()); hook) {
		const uint32_t id = static_cast<uint32_t>(civ3::direct_at<civ3::ui::list_box_id_at>(c, depth, civ3::ListBoxBase(c, p.addr), row));
		drawn = hook.at(c, depth, form, s32(id), add(b.top(), shown()), rect);
	}
	set_styles(c, p, surface);
	set_font(c, p, surface);
	if (!chosen) {
		set_styles(c, p, surface);
	} else {
		set_clip(c, surface, rect);
		const int32_t color = b.unknown_18() != -1 ? b.unknown_18() : s32(p.background());
		set_styles(c, p, surface, &color);
	}
	const uint32_t id = static_cast<uint32_t>(civ3::direct_at<civ3::ui::list_box_id_at>(c, depth, civ3::ListBoxBase(c, p.addr), row));
	if (!drawn) {
		if (const uint32_t parent = form.window().parent()) {
			const uint32_t how = chosen ? 2 : p.hovered_row() == row ? 1 : 0;
			drawn = civ3::Window(c, parent).draw_control_row_at(c, depth, form.window(),
				s32(id), how, rect);
			if (!drawn) {
				const uint32_t jgl = form.surface().jgl_surface();
				if (b.frame()) {
					const civ3::Clip area = jgl ? civ3::JglSurface(c, jgl).bounds_at(c, depth) : civ3::Clip(c, 0);
					civ3::direct_at<civ3::engine::surface_draw_sprite_frame>(c, depth, civ3::Surface(c, surface),
						area, civ3::SurfaceFrame(c, b.frame()));
				} else if ((form.window().flags() & parent_background) && form.window().parent()) {
					const uint32_t height = jgl ? ::civ3::JglSurface(c, jgl).height_at(c, depth) : 0;
					const uint32_t width =
					    form.surface().jgl_surface() ? ::civ3::JglSurface(c, form.surface().jgl_surface()).width_at(c, depth) : 0;
					civ3::direct_at<civ3::engine::surface_copy_area>(c, depth,
						Form(c, form.window().parent()).surface(), civ3::Surface(c, surface), u32(p.x()), u32(p.y()), 0, 0, width,
						height);
				} else {
					civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, form.addr), p.background());
				}
			}
		}
		if (!drawn) {
			const UiRect frame = civ3::Frame(c).local<UiRect>(frame_rect_depth);
			if (const civ3::JglSurface jgl = civ3::drawing_surface(c, form.surface()); jgl)
				jgl.copy_bounds_at(c, depth, civ3::Clip(c, frame.addr));
			for (int32_t k = 0; k < p.unknown_b8(); ++k) {
				civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, frame.addr),
					p.frame_colors()[0], p.frame_colors()[1]);
				frame.left() = frame.left() + 1;
				frame.top() = frame.top() + 1;
				frame.right() = frame.right() - 1;
				frame.bottom() = frame.bottom() - 1;
			}
		}
	}
	seek(rows, row);
	if (const civ3::Code<uint32_t(Form, int32_t, int32_t, UiRect, civ3::gaddr<const char>)> whole(b.draw_entire_row()); whole) {
		const uint32_t name = rows.first() ? cursor_name(rows) : 0;
		const uint32_t at = static_cast<uint32_t>(civ3::direct_at<civ3::ui::list_box_id_at>(c, depth, civ3::ListBoxBase(c, p.addr), row));
		if (whole.at(c, depth, form, s32(at), row, rect, civ3::gaddr<const char>{name})) return;
	}
	if (chosen && !drawn && civ3::direct_at<civ3::engine::window_is_focused>(c, depth,
		civ3::Window(c, form.addr))) {
		set_clip(c, surface, rect);
		if (b.row_color() != u32(-1)) {
			if (b.unknown_20() > 0) {
				if (const civ3::JglSurface jgl = civ3::drawing_surface(c, form.surface()); jgl)
					jgl.tint_at(c, depth, civ3::Clip(c, rect.addr), s32(b.row_color()), b.unknown_20());
			} else {
				civ3::direct_at<civ3::engine::form_fill_area>(c, depth, civ3::Form(c, form.addr),
					civ3::UiRect(c, rect.addr), b.row_color());
			}
			p.hovered_row() = -1;
		}
	}
	if (const civ3::Code<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)> draw(b.row_draw()); draw) {
		civ3::list_box_drawing(c).set(b.addr);
		draw.at(c, depth, form, s32(id), add(b.top(), shown()), rect.left(), rect.top(), sub(rect.bottom(), rect.top()));
	}
	// The text inside the chosen row's frame and after the indent.
	const int32_t inset = add(b.unknown_40(), 1);
	rect.right() = sub(rect.right(), inset);
	rect.left() = add(rect.left(), add(p.text_indent(), inset));
	set_clip(c, surface, rect);
	draw_text(c, b, rect);
	rect.left() = sub(sub(rect.left(), inset), p.text_indent());
	rect.right() = add(rect.right(), inset);
	set_clip(c, surface, rect);
	if (!chosen || drawn) return;
	for (int32_t k = 0; k < b.unknown_40(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, rect.addr),
			u32(b.unknown_38()), u32(b.unknown_3c()));
		rect.left() = rect.left() + 1;
		rect.right() = rect.right() - 1;
		rect.top() = rect.top() + 1;
		rect.bottom() = rect.bottom() - 1;
	}
}
CIV3_ADAPTER(list_box_draw_row, civ3::ui::list_box_draw_row);
