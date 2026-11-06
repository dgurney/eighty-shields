// The radio list's and the check box's measures and rows' draws, and the
// radio list's form's paint, mouse and keys (civ3/include/civ3/ui/radio_list.h,
// check_box.h, docs/re/engine-controls.md, "The radio list's and the check
// box's drawing"). The form's methods are reached through the vtable's
// thunks (0x004271a0 on), `this` the form, the list at -0x28. A row's
// rectangle, whose address the draws pass on, stays where the original's
// frame has it, 0x10 bytes below the entry esp.

#include "civ3/override.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/regions.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_HAND_WRITTEN(surface_draw_dotted_frame_rect);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sounds_on);
CIV3_HAND_WRITTEN(play_named_sound);
CIV3_HAND_WRITTEN(list_box_id_at);
CIV3_HAND_WRITTEN(list_box_selected_id);
CIV3_RECOMPILED(surface_draw_wrapped_text);
CIV3_RECOMPILED(window_blit);
CIV3_HAND_WRITTEN(radio_list_draw_row);

namespace {

using civ3::CheckBox;
using civ3::Form;
using civ3::ListBoxBase;
using civ3::NameList;
using civ3::RadioList;
using civ3::UiRect;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
int32_t rd(rc::Cpu& c, uint32_t a) { return s32(rc::rd32(c.mem, a)); }
// The guest's wrapping arithmetic, for the texts' widths, which nothing
// bounds.
int32_t add(int32_t a, int32_t b) { return s32(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return s32(u32(a) - u32(b)); }
int32_t mul(int32_t a, int32_t b) { return s32(u32(a) * u32(b)); }
// idiv's quotient, which traps as the original's does.
int32_t quotient(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

constexpr uint32_t rect_depth = 0x10;

// A radio list or a check box, as their shared code sees them: the form,
// the list's part, and the address of their three pictures.
struct Choices {
	uint32_t self;
	Form form;
	ListBoxBase part;
	uint32_t images;

	uint32_t surface() const { return form.addr + Form::surface_at; }
	uint32_t parent() const { return form.window().parent(); }
	uint32_t image(rc::Cpu& c, uint32_t k) const { return rc::rd32(c.mem, images + 4 * k); }
};

Choices of(RadioList r) { return {r.addr, r.window(), r.base(), r.addr + 0x4}; }
Choices of(CheckBox b) { return {b.addr, b.window(), b.base(), b.addr + 0x10}; }

// The rows' cursor on the row `at` (from the last for a negative one), as
// the original's inlined seek does: false, the cursor perhaps moved to the
// first, where the list is too short.
bool seek(NameList rows, int32_t at) {
	const int32_t count = rows.count();
	if (at > count - 1) return false;
	rows.cursor() = rows.first().get();
	if (at < 0) {
		const int32_t back = -at;
		if (back > count) return false;
		for (int32_t k = back; k > 0; --k) rows.cursor() = rows.at_cursor().prev().get();
		rows.index() = count + at;
	} else {
		for (int32_t k = at; k > 0; --k) rows.cursor() = rows.at_cursor().next().get();
		rows.index() = at;
	}
	return true;
}

// The cursor's row's lines (its item's word at +8, which the radio list's
// measure sets), 0 where the list has no first node.
int32_t cursor_lines(NameList rows) { return rows.first() ? s32(rows.current().unknown_8()) : 0; }

int32_t line_height(rc::Cpu& c, uint32_t surface, uint32_t depth = 0) {
	return s32(civ3::method_at(c, depth, civ3_surface_line_height, surface));
}

// A row's height: the part's, or its lines' where that is more, which the
// original asks the surface for again.
int32_t row_height(rc::Cpu& c, const Choices& l, uint32_t depth = 0) {
	const int32_t row = l.part.row_height();
	const int32_t lines = cursor_lines(l.part.rows());
	if (row > line_height(c, l.surface(), depth) * lines) return row;
	return line_height(c, l.surface(), depth) * cursor_lines(l.part.rows());
}

// The text styles and fonts of the surface from the part's.
void set_styles(rc::Cpu& c, const Choices& l) {
	const ListBoxBase p = l.part;
	const auto style = [&](rc::HostFn fn, uint32_t k) {
		civ3::call_method(c, fn, l.surface(),
		                  {u32(p.text_colors()[k]), u32(p.shadow_colors()[k]), u32(p.shadow_dx()[k]),
		                   u32(p.shadow_dy()[k])});
	};
	style(civ3_surface_set_style0, 0);
	style(civ3_surface_set_style_braces, 1);
	style(civ3_surface_set_style_brackets, 2);
	civ3::call_method(c, civ3_surface_set_font, l.surface(), {p.fonts()[0], p.fonts()[1], p.fonts()[2], 0});
}

// The largest of the pictures' words at `at` (their widths or heights).
int32_t most_of_images(rc::Cpu& c, const Choices& l, uint32_t at) {
	const int32_t a = rd(c, l.image(c, 0) + at), b = rd(c, l.image(c, 1) + at), k = rd(c, l.image(c, 2) + at);
	const int32_t ab = a > b ? a : b;
	return k > ab ? k : ab;
}

bool has_images(rc::Cpu& c, const Choices& l) { return l.image(c, 0) && l.image(c, 1) && l.image(c, 2); }

// The text's indent and a row's height from the pictures where the part has
// none of its own.
void measure_images(rc::Cpu& c, const Choices& l) {
	const ListBoxBase p = l.part;
	if (p.text_indent() == 0 && has_images(c, l)) p.text_indent() = most_of_images(c, l, 0x18);
	if (p.unknown_4c() == -1) p.row_height() = has_images(c, l) ? most_of_images(c, l, 0x1c) : 0;
	else p.row_height() = p.unknown_4c();
}

// The rows' texts measured, in order from the first: the widest's width.
// Each width also goes to `each` with the row's item, where there is one.
template <class F> int32_t widest_row(rc::Cpu& c, const Choices& l, F each) {
	const NameList rows = l.part.rows();
	int32_t widest = 0;
	for (int32_t k = 0; k < rows.count(); ++k) {
		rows.advance();
		const uint32_t text = rows.cursor() ? rows.current().name().get() : 0;
		const int32_t width = s32(civ3::call_method(c, civ3_surface_text_width, l.surface(), {text}));
		if (width > widest) widest = width;
		each(width);
	}
	return widest;
}

// The rest of a measure, from the widest text: a column's width, a row's
// height (the surface's baseline height at least), and the list's size,
// the part's own where its look keeps it. 0.
uint32_t measure_size(rc::Cpu& c, const Choices& l, int32_t widest) {
	const ListBoxBase p = l.part;
	p.column_width() = add(add(p.gap(), p.text_indent()), widest);
	const int32_t row = p.row_height();
	const int32_t baseline = s32(civ3::call_method(c, civ3_surface_baseline_height, l.surface()));
	p.row_height() = row > baseline ? row : s32(civ3::call_method(c, civ3_surface_baseline_height, l.surface()));
	const int32_t margins = add(p.margin(), p.margin());
	if ((p.flags() & ListBoxBase::fixed_width) && p.width()) {
		p.window_width() = p.width();
		p.column_width() = sub(quotient(c, sub(p.width(), margins), p.column_count(), "measure_size"), p.gap());
	} else {
		const int32_t natural = add(mul(p.column_width(), p.column_count()), margins);
		const int32_t asked = add(margins, p.width());
		p.window_width() = asked > natural ? asked : natural;
		p.column_width() = sub(quotient(c, sub(p.window_width(), margins), p.column_count(), "measure_size"), p.gap());
		p.window_width() = sub(p.window_width(), p.gap());
	}
	p.columns() = p.column_count();
	if ((p.flags() & ListBoxBase::fixed_height) && p.height()) {
		p.window_height() = p.height();
		p.column_rows() = quotient(c, p.height(), p.row_height(), "measure_size");
		return 0;
	}
	p.window_height() = mul(add(p.row_height(), p.gap()), p.column_rows());
	return 0;
}

// Where a row is drawn, and its rectangle: the shared start of the rows'
// draws. False where the list has no parent or no such row.
struct RowPlace {
	int32_t x, y, height;
};

bool place_row(rc::Cpu& c, const Choices& l, int32_t row, RowPlace& at) {
	const ListBoxBase p = l.part;
	const NameList rows = p.rows();
	// The rows above it in its column that take more than a row's height
	// push it down by what they take more; the original adds those of the
	// rows above it in the columns before too.
	int32_t below = 0;
	seek(rows, -1);
	for (int32_t k = row; k > 0; --k) {
		rows.advance();
		if (!rows.cursor() || cursor_lines(rows) <= 1) continue;
		below += row_height(c, l) - p.row_height();
	}
	const int32_t column_rows = p.column_rows(), gap = p.gap();
	const int32_t column = row / column_rows;
	at.x = (p.column_width() + gap) * column + p.margin();
	at.y = below + (row - column * column_rows) * (p.row_height() + gap) + (gap >> 1);
	if (row > rows.count() - 1) return false;
	if (!seek(rows, row)) return false;
	at.height = row_height(c, l);
	return true;
}

// The row's rectangle written, and the parent asked to draw it (its slot
// 0x2c, with the form, the row's id, `how` and the rectangle): true where
// it did not, and its background is copied from the parent's surface.
bool parent_declines(rc::Cpu& c, const Choices& l, int32_t row, const RowPlace& at, uint32_t how, UiRect rect) {
	const ListBoxBase p = l.part;
	rect.left() = at.x;
	rect.top() = at.y;
	rect.right() = p.column_width() + at.x;
	rect.bottom() = at.height + at.y;
	const uint32_t parent = l.parent();
	const uint32_t id = civ3::method_at(c, rect_depth, civ3_list_box_id_at, p.addr, {u32(row)});
	if (civ3::virtual_at(c, rect_depth, parent, 0x2c, {l.form.addr, id, how, rect.addr})) return false;
	civ3::method_at(c, rect_depth, civ3_surface_copy_area, parent + Form::surface_at,
	                {l.surface(), u32(p.x() + at.x), u32(p.y() + at.y), u32(at.x), u32(at.y), u32(p.column_width()),
	                 u32(at.height)});
	return true;
}

// A picture drawn at the row's left, in the middle of its rectangle's
// height.
void draw_picture(rc::Cpu& c, const Choices& l, uint32_t sprite, const RowPlace& at, UiRect rect) {
	const int32_t middle = (rect.bottom() - rd(c, sprite + 0x1c) - rect.top()) >> 1;
	civ3::method_at(c, rect_depth, civ3_sprite_draw, sprite, {l.surface(), u32(at.x), u32(at.y + middle), 0});
}

void set_style0(rc::Cpu& c, const Choices& l, int32_t color) {
	civ3::method_at(c, rect_depth, civ3_surface_set_style0, l.surface(), {u32(color), u32(-1), 2, 2});
}

uint32_t length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(civ3::ptr<char>(c, text))); }

// The row's text in its rectangle: one line at the left, or wrapped where
// it takes more, and what follows a '|' at the right, the '|' cut for the
// while.
void draw_text(rc::Cpu& c, const Choices& l, UiRect rect) {
	const NameList rows = l.part.rows();
	const auto name = [&]() -> uint32_t { return rows.first() ? rows.current().name().get() : 0; };
	const bool one_line = rows.first() && rows.current().unknown_8() == 1;
	char* const bar = std::strchr(civ3::ptr<char>(c, name()), '|');
	if (bar) *bar = 0;
	if (one_line) {
		if (const uint32_t text = name())
			civ3::method_at(c, rect_depth, civ3_surface_draw_text_left_in_rect, l.surface(),
			                {text, rect.addr, length(c, text)});
	} else {
		civ3::method_at(c, rect_depth, civ3_surface_draw_wrapped_text, l.surface(), {name(), rect.addr, 0, 0});
	}
	if (!bar) return;
	*bar = '|';
	const uint32_t after = civ3::addr(c, bar + 1);
	civ3::method_at(c, rect_depth, civ3_surface_draw_text_right_in_rect, l.surface(),
	                {after, rect.addr, length(c, after)});
}

// The radio list's row under the mouse's `y`, from the list's top: the
// rows' cursor left on it, each row taking its lines' height or a row's and
// a gap, whichever is more. False where `y` is below the last.
bool radio_row_at(rc::Cpu& c, const Choices& l, int32_t y) {
	const ListBoxBase p = l.part;
	const NameList rows = p.rows();
	bool first = true;
	seek(rows, -1);
	for (int32_t left = y; left > 0;) {
		if (!first && rows.index() == rows.count() - 1) return false;
		first = false;
		rows.advance();
		const int32_t lines = rows.cursor() ? cursor_lines(rows) : 0;
		int32_t height = line_height(c, l.surface()) * lines;
		const int32_t least = p.gap() + p.row_height();
		if (least > height) height = least;
		left -= height;
	}
	return true;
}

// The row under the mouse: its column's by `x`, from the rows' cursor.
int32_t radio_row_under(const Choices& l, int32_t x) {
	const ListBoxBase p = l.part;
	return x / (p.column_width() + p.gap()) * p.column_rows() + p.rows().index();
}

void radio_draw_row(rc::Cpu& c, const Choices& l, int32_t row, uint32_t chosen) {
	civ3::call_method(c, civ3_radio_list_draw_row, l.self, {u32(row), chosen});
}

void radio_tell_parent(rc::Cpu& c, const Choices& l) {
	if (!(l.part.flags() & ListBoxBase::tells_parent)) return;
	if (const uint32_t parent = l.parent()) civ3::call_virtual(c, parent, 0xd4, {u32(-1)});
}

void radio_on_row(rc::Cpu& c, RadioList r, const Choices& l) {
	if (const uint32_t callback = r.on_row()) civ3::call_indirect(c, callback, {u32(l.part.selected())});
}

void play(rc::Cpu& c, uint32_t sound) {
	if (civ3::call(c, civ3_sounds_on)) civ3::call(c, civ3_play_named_sound, {sound});
}

void dispatch_to_parent(rc::Cpu& c, const Choices& l) {
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, l.parent());
}

} // namespace

// The radio list's rows measured (0x0061c9b0): the text's indent and a
// row's height, the rows split into columns of at most the part's most
// rows, each row's lines its text's width over a column's (wrapped to the
// part's width where its look keeps it), and the list's size. 7 without
// rows, else 0.
CIV3_THISCALL(radio_list_measure, 0) {
	const Choices l = of(RadioList(c, c.ecx));
	const ListBoxBase p = l.part;
	static constexpr const char* fn = "radio_list_measure";
	const int32_t count = p.rows().count();
	if (count == 0) return 7;
	measure_images(c, l);
	p.column_rows() = count < p.most_column_rows() ? count : p.most_column_rows();
	if (p.column_rows() < count) {
		p.column_count() = quotient(c, count, p.column_rows(), fn) + 1;
		p.column_rows() = quotient(c, count, p.column_count(), fn);
		if (p.column_count() * p.column_rows() < count) p.column_rows() = p.column_rows() + 1;
	}
	int32_t width = 100000;
	if ((p.flags() & ListBoxBase::fixed_width) && p.width())
		width = quotient(c, p.width(), p.column_count(), fn) - 2 * p.margin() - p.text_indent();
	const int32_t widest = widest_row(c, l, [&](int32_t w) {
		const NameList rows = p.rows();
		rows.current().unknown_8() = u32(quotient(c, w, width, fn) + 1);
	});
	return measure_size(c, l, widest);
}

// The check box's rows measured (0x0061e390): the surface's text styles and
// fonts the part's, the text's indent and a row's height, all rows in one
// column, and the list's size. 7 without rows, else 0.
CIV3_THISCALL(check_box_measure, 0) {
	const Choices l = of(CheckBox(c, c.ecx));
	if (l.part.rows().count() == 0) return 7;
	set_styles(c, l);
	measure_images(c, l);
	l.part.column_rows() = l.part.rows().count();
	return measure_size(c, l, widest_row(c, l, [](int32_t) {}));
}

// A row of the radio list drawn (0x0061ccf0), `chosen` or not: the
// surface's styles the part's, the row's background, unless its parent
// draws it, and its picture (the chosen one, the one under the mouse or the
// other, with the chosen or hovered row's text colour), its text, and the
// dotted frame of a chosen one.
CIV3_THISCALL(radio_list_draw_row, 2) {
	const RadioList r(c, c.ecx);
	const Choices l = of(r);
	const int32_t row = s32(A(0));
	const uint32_t chosen = A(1);
	if (!l.parent()) return 0;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	set_styles(c, l);
	RowPlace at{};
	if (!place_row(c, l, row, at)) return 0;
	const UiRect rect(c, c.esp - rect_depth);
	const uint32_t how = chosen ? 2 : l.part.unknown_f4() == row ? 1 : 0;
	if (parent_declines(c, l, row, at, how, rect) && r.images()[1] && r.images()[0]) {
		if (chosen) {
			draw_picture(c, l, r.images()[1], at, rect);
			set_style0(c, l, r.chosen_color());
		} else if (l.part.unknown_f4() != row) {
			draw_picture(c, l, r.images()[0], at, rect);
		} else {
			draw_picture(c, l, r.images()[2], at, rect);
			set_style0(c, l, r.hover_color());
		}
	}
	rect.left() = rect.left() + l.part.text_indent();
	draw_text(c, l, rect);
	if (l.part.focus_color() != -1 && chosen) {
		rect.left() = rect.left() - 2;
		civ3::method_at(c, rect_depth, civ3_surface_draw_dotted_frame_rect, l.surface(),
		                {rect.addr, u32(l.part.focus_color())});
	}
	return 0;
}

// A row of the check box drawn (0x0061e6e0), `checked` or not: as the radio
// list's, its picture the one under the mouse, the checked one or the
// other, its text below by the font's descent. The third argument is
// unused.
CIV3_THISCALL(check_box_draw_row, 3) {
	const CheckBox b(c, c.ecx);
	const Choices l = of(b);
	const int32_t row = s32(A(0));
	const uint32_t checked = A(1);
	if (!l.parent()) return 0;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	RowPlace at{};
	if (!place_row(c, l, row, at)) return 0;
	const UiRect rect(c, c.esp - rect_depth);
	const uint32_t how = checked ? 2 : l.part.unknown_f4() == row ? 1 : 0;
	if (parent_declines(c, l, row, at, how, rect) && b.images()[2] && b.images()[0] && b.images()[1]) {
		const uint32_t sprite = l.part.unknown_f4() == row ? b.images()[1] : checked ? b.images()[2] : b.images()[0];
		draw_picture(c, l, sprite, at, rect);
	}
	const uint32_t font = l.form.surface().fonts()[0];
	rect.top() = rect.top() + rd(c, font + 0x1c);
	rect.left() = rect.left() + l.part.text_indent();
	draw_text(c, l, rect);
	return 0;
}

// The radio list's paint (its form's slot 0x58, 0x0061d890): unless its
// parent draws its background (its slot 0x28), the parent's surface copied
// under it, then each row, the selected one chosen, and the form blitted.
CIV3_THISCALL(radio_list_paint, 0) {
	const Choices l = of(RadioList(c, c.ecx - RadioList::form_at));
	dispatch_to_parent(c, l);
	const uint32_t parent = l.parent();
	if (!parent) return 0;
	if (!civ3::call_virtual(c, parent, 0x28, {l.form.addr})) {
		const uint32_t jgl_surface = l.form.surface().jgl_surface();
		const uint32_t height = jgl_surface ? civ3::call_virtual(c, jgl_surface, 0xdc) : 0;
		const uint32_t width = jgl_surface ? civ3::call_virtual(c, jgl_surface, 0xd8) : 0;
		civ3::call_method(c, civ3_surface_copy_area, parent + Form::surface_at,
		                  {l.surface(), u32(l.part.x()), u32(l.part.y()), 0, 0, width, height});
	}
	for (int32_t row = 0; row < l.part.rows().count(); ++row)
		radio_draw_row(c, l, row, l.part.selected() == row ? 1 : 0);
	return civ3::call_method(c, civ3_window_blit, l.form.addr);
}

// The radio list's press of the mouse at (`x`, `y`) (its form's slot 0x78,
// 0x0061d440): the row under it chosen and drawn so, and its callback of
// the row called; pressed on the chosen row, its callback of the choice is
// called with the row's id. The parent told either way, where the look
// asks.
CIV3_THISCALL(radio_list_mouse_down, 2) {
	const RadioList r(c, c.ecx - RadioList::form_at);
	const Choices l = of(r);
	dispatch_to_parent(c, l);
	if (!radio_row_at(c, l, s32(A(1)))) return 0;
	const ListBoxBase p = l.part;
	const int32_t row = radio_row_under(l, s32(A(0)));
	if (p.selected() == row) {
		if (const uint32_t callback = r.on_choice())
			civ3::call_indirect(c, callback, {civ3::call_method(c, civ3_list_box_selected_id, p.addr)});
		radio_tell_parent(c, l);
		return 0;
	}
	radio_draw_row(c, l, p.selected(), 0);
	p.selected() = row;
	radio_on_row(c, r, l);
	radio_draw_row(c, l, row, 1);
	p.unknown_f4() = -1;
	p.unknown_f8() = -1;
	civ3::call_method(c, civ3_window_blit, l.form.addr);
	radio_tell_parent(c, l);
	return 0;
}

// The radio list's keys (its form's slot 0x90, 0x0061d660): the arrows and
// the keypad's move the choice, up and down by a row within the rows, left
// on by a column and right back by one, where that stays within them; the
// hovered row, the old choice and the new one are drawn anew. 1 for those
// keys, else 0.
CIV3_THISCALL(radio_list_key_down, 1) {
	const RadioList r(c, c.ecx - RadioList::form_at);
	const Choices l = of(r);
	dispatch_to_parent(c, l);
	const ListBoxBase p = l.part;
	const int32_t hover = p.unknown_f4(), old = p.selected();
	switch (A(0)) {
	case 0x25: // VK_LEFT
	case 0x64: // VK_NUMPAD4
		p.selected() = old + p.column_rows();
		if (p.selected() >= p.rows().count()) p.selected() = p.selected() - p.column_rows();
		break;
	case 0x26: // VK_UP
	case 0x68: // VK_NUMPAD8
		p.selected() = old - 1 > 0 ? old - 1 : 0;
		break;
	case 0x27: // VK_RIGHT
	case 0x66: // VK_NUMPAD6
		p.selected() = old - p.column_rows();
		if (p.selected() < 0) p.selected() = p.selected() + p.column_rows();
		break;
	case 0x28: // VK_DOWN
	case 0x62: // VK_NUMPAD2
		p.selected() = old + 1 < p.rows().count() - 1 ? old + 1 : p.rows().count() - 1;
		break;
	default: return 0;
	}
	p.unknown_f4() = -1;
	p.unknown_f8() = -1;
	if (hover != -1) radio_draw_row(c, l, hover, 0);
	radio_draw_row(c, l, old, 0);
	radio_on_row(c, r, l);
	radio_draw_row(c, l, p.selected(), 1);
	civ3::call_method(c, civ3_window_blit, l.form.addr);
	return 1;
}

// The radio list's moves of the mouse to (`x`, `y`) (its form's slot 0x6c,
// 0x0061d9e0): the row under it hovered, with the sound of a new one and
// the form's event hook 14 told (its slot 0x1c), or none over the chosen
// row; the form refreshed where that changed anything.
CIV3_THISCALL(radio_list_mouse_move, 2) {
	const RadioList r(c, c.ecx - RadioList::form_at);
	const Choices l = of(r);
	if (!radio_row_at(c, l, s32(A(1)))) return 0;
	const ListBoxBase p = l.part;
	const int32_t row = radio_row_under(l, s32(A(0)));
	if (row == p.selected()) {
		if (p.unknown_f4() == -1) return 0;
		p.unknown_f4() = -1;
		p.unknown_f8() = row;
		play(c, r.sound().get());
	} else {
		p.unknown_f4() = row;
		if (row != p.unknown_f8()) {
			if (const uint32_t hook = l.form.window().event_hooks()[14]) civ3::call_virtual(c, hook, 0x1c);
			play(c, r.sound().get());
			p.unknown_f8() = row;
		}
	}
	return civ3::call_virtual(c, l.form.addr, civ3::Window::refresh);
}
