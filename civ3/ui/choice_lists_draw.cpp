// The radio list's and the check box's measures and rows' draws, and the
// radio list's form's paint, mouse and keys (civ3/include/civ3/ui/radio_list.h,
// check_box.h). The form's methods are reached through the vtable's
// thunks (0x004271a0 on), `this` the form, the list at -0x28. A row's
// rectangle, whose address the draws pass on, stays where the original's
// frame has it, 0x10 bytes below the entry esp.

#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/native/check_box_form.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/regions.h"

#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/bytes.h"

namespace civ3 {
namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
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
	gaddr<void> self;
	Form form;
	ListBoxBase part;
	Array<Ptr<Sprite>, 3> images;

	Surface surface() const { return form.surface(); }
	Window parent() const { return (*form.window().parent()).as<Window>(); }
	Sprite image(uint32_t k) const { return *images[k]; }
};

Choices of(RadioList r) { return {r.ptr(), r.window(), r.base(), r.images()}; }
Choices of(CheckBox b) { return {b.ptr(), b.window(), b.base(), b.images()}; }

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

int32_t line_height(rc::Cpu& c, Surface surface, uint32_t depth = 0) {
	return s32(direct_at<engine::surface_line_height>(c, depth, surface));
}

// A row's height: the part's, or its lines' where that is more, which the
// original asks the surface for again.
int32_t row_height(rc::Cpu& c, const Choices& l, uint32_t depth = 0) {
	const int32_t row = l.part.row_height();
	const int32_t lines = cursor_lines(l.part.rows());
	if (row > line_height(c, l.surface(), depth) * lines) return row;
	return line_height(c, l.surface(), depth) * cursor_lines(l.part.rows());
}

template <auto SetStyle>
void set_text_style(rc::Cpu& c, const Choices& l, uint32_t k) {
	const ListBoxBase p = l.part;
	direct<SetStyle>(c, l.surface(), u32(p.text_colors()[k]), u32(p.shadow_colors()[k]),
	                 u32(p.shadow_dx()[k]), u32(p.shadow_dy()[k]));
}

// The text styles and fonts of the surface from the part's.
void set_styles(rc::Cpu& c, const Choices& l) {
	set_text_style<engine::surface_set_style0>(c, l, 0);
	set_text_style<engine::surface_set_style_braces>(c, l, 1);
	set_text_style<engine::surface_set_style_brackets>(c, l, 2);
	const ListBoxBase p = l.part;
	direct<engine::surface_set_font>(c, l.surface(), DrawingFont(c, p.fonts()[0]), DrawingFont(c, p.fonts()[1]),
	                                DrawingFont(c, p.fonts()[2]), DrawingFont::none(c));
}

template <auto Dimension>
int32_t most_of_images(const Choices& l) {
	const int32_t a = (l.image(0).*Dimension)();
	const int32_t b = (l.image(1).*Dimension)();
	const int32_t k = (l.image(2).*Dimension)();
	const int32_t ab = a > b ? a : b;
	return k > ab ? k : ab;
}

bool has_images(const Choices& l) { return l.image(0) && l.image(1) && l.image(2); }

// The text's indent and a row's height from the pictures where the part has
// none of its own.
void measure_images(const Choices& l) {
	const ListBoxBase p = l.part;
	if (p.text_indent() == 0 && has_images(l)) p.text_indent() = most_of_images<&Sprite::width>(l);
	if (p.unknown_4c() == -1) p.row_height() = has_images(l) ? most_of_images<&Sprite::height>(l) : 0;
	else p.row_height() = p.unknown_4c();
}

// The rows' texts measured, in order from the first: the widest's width.
// Each width also goes to `each` with the row's item, where there is one.
template <class F> int32_t widest_row(rc::Cpu& c, const Choices& l, F each) {
	const NameList rows = l.part.rows();
	int32_t widest = 0;
	for (int32_t k = 0; k < rows.count(); ++k) {
		rows.advance();
		const gaddr<int8_t> text = rows.cursor() ? rows.current().name().get() : gaddr<int8_t>(nullptr);
		const int32_t width = s32(direct<engine::surface_text_width>(c, l.surface(), text.as<const char>()));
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
	const int32_t baseline = s32(direct<engine::surface_baseline_height>(c, l.surface()));
	p.row_height() = row > baseline ? row : s32(direct<engine::surface_baseline_height>(c, l.surface()));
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
	const Window parent = l.parent();
	const int32_t id = direct_at<ui::list_box_id_at>(c, rect_depth, p, row);
	if (parent.draw_control_row_at(c, rect_depth, l.form.window(), id, how, rect)) return false;
	direct_at<engine::surface_copy_area>(c, rect_depth, parent.as<Form>().surface(), l.surface(),
	                                     u32(p.x() + at.x), u32(p.y() + at.y), u32(at.x), u32(at.y),
	                                     u32(p.column_width()), u32(at.height));
	return true;
}

// A picture drawn at the row's left, in the middle of its rectangle's
// height.
void draw_picture(rc::Cpu& c, const Choices& l, Sprite sprite, const RowPlace& at, UiRect rect) {
	const Sprite image = sprite;
	const int32_t middle = (rect.bottom() - image.height() - rect.top()) >> 1;
	direct_at<engine::sprite_draw>(c, rect_depth, image, l.surface(), u32(at.x), u32(at.y + middle), Palette::none(c));
}

void set_style0(rc::Cpu& c, const Choices& l, int32_t color) {
	direct_at<engine::surface_set_style0>(c, rect_depth, l.surface(), u32(color), u32(-1), 2, 2);
}

// The row's text in its rectangle: one line at the left, or wrapped where
// it takes more, and what follows a '|' at the right, the '|' cut for the
// while.
void draw_text(rc::Cpu& c, const Choices& l, UiRect rect) {
	const NameList rows = l.part.rows();
	const auto name = [&]() -> Bytes { return {c, rows.first() ? rows.current().name().get() : 0}; };
	const bool one_line = rows.first() && rows.current().unknown_8() == 1;
	const Bytes original = name();
	const size_t bar = original.str().find('|');
	const bool has_bar = bar != std::string_view::npos;
	if (has_bar) original.at<uint8_t>(static_cast<uint32_t>(bar)) = 0;
	const Clip clip = rect.as<Clip>();
	if (one_line) {
		if (const Bytes text = name())
			direct_at<engine::surface_draw_text_left_in_rect>(
			    c, rect_depth, l.surface(), text.ptr<const char>(), clip, static_cast<int32_t>(text.str().size()));
	} else {
		direct_at<engine::surface_draw_wrapped_text>(c, rect_depth, l.surface(), name().ptr<const char>(), clip,
		                                            gaddr<gaddr<const char>>(nullptr), gaddr<uint32_t>(nullptr));
	}
	if (!has_bar) return;
	original.at<uint8_t>(static_cast<uint32_t>(bar)) = '|';
	const Bytes after = original + static_cast<uint32_t>(bar + 1);
	direct_at<engine::surface_draw_text_right_in_rect>(
	    c, rect_depth, l.surface(), after.ptr<const char>(), clip, static_cast<int32_t>(after.str().size()));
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
	direct<ui::radio_list_draw_row>(c, RadioList(c, l.self.as<RadioList>()), row, chosen);
}

void radio_tell_parent(rc::Cpu& c, const Choices& l) {
	if (!(l.part.flags() & ListBoxBase::tells_parent)) return;
	if (const Window parent = l.parent()) parent.invoke_button(c, -1);
}

void radio_on_row(rc::Cpu& c, RadioList r, const Choices& l) {
	const Code<void(int32_t)> callback = r.on_row().get();
	if (callback) callback(c, l.part.selected());
}

void play(rc::Cpu& c, gaddr<const char> sound) {
	if (direct<engine::feedback_on>(c)) direct<engine::feedback_play>(c, sound);
}

void dispatch_to_parent(rc::Cpu& c, const Choices& l) {
	ui::window_handling(c) = l.parent();
}

} // namespace
} // namespace civ3

// The radio list's rows measured (0x0061c9b0): the text's indent and a
// row's height, the rows split into columns of at most the part's most
// rows, each row's lines its text's width over a column's (wrapped to the
// part's width where its look keeps it), and the list's size. 7 without
// rows, else 0.
uint32_t civ3::ui::radio_list_measure(rc::Cpu& c, RadioList self) {
	const Choices l = of(self);
	const ListBoxBase p = l.part;
	static constexpr const char* fn = "radio_list_measure";
	const int32_t count = p.rows().count();
	if (count == 0) return 7;
	measure_images(l);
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
CIV3_ADAPTER(radio_list_measure, civ3::ui::radio_list_measure);

// The check box's rows measured (0x0061e390): the surface's text styles and
// fonts the part's, the text's indent and a row's height, all rows in one
// column, and the list's size. 7 without rows, else 0.
uint32_t civ3::ui::check_box_measure(rc::Cpu& c, CheckBox self) {
	const Choices l = of(self);
	if (l.part.rows().count() == 0) return 7;
	set_styles(c, l);
	measure_images(l);
	l.part.column_rows() = l.part.rows().count();
	return measure_size(c, l, widest_row(c, l, [](int32_t) {}));
}
CIV3_ADAPTER(check_box_measure, civ3::ui::check_box_measure);

// A row of the radio list drawn (0x0061ccf0), `chosen` or not: the
// surface's styles the part's, the row's background, unless its parent
// draws it, and its picture (the chosen one, the one under the mouse or the
// other, with the chosen or hovered row's text colour), its text, and the
// dotted frame of a chosen one.
void civ3::ui::radio_list_draw_row(rc::Cpu& c, RadioList r, int32_t row, uint32_t chosen) {
	const Choices l = of(r);
	if (!l.parent()) return;
	if (const JglObject jgl = *jgl_object_ptr(c)) jgl.set_sprite_scale(c, 1, 1, 1);
	set_styles(c, l);
	RowPlace at{};
	if (!place_row(c, l, row, at)) return;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const uint32_t how = chosen ? 2 : l.part.hovered_row() == row ? 1 : 0;
	if (parent_declines(c, l, row, at, how, rect) && r.images()[1] && r.images()[0]) {
		if (chosen) {
			draw_picture(c, l, *r.images()[1], at, rect);
			set_style0(c, l, r.chosen_color());
		} else if (l.part.hovered_row() != row) {
			draw_picture(c, l, *r.images()[0], at, rect);
		} else {
			draw_picture(c, l, *r.images()[2], at, rect);
			set_style0(c, l, r.hover_color());
		}
	}
	rect.left() = rect.left() + l.part.text_indent();
	draw_text(c, l, rect);
	if (l.part.focus_color() != -1 && chosen) {
		rect.left() = rect.left() - 2;
		direct_at<engine::surface_draw_dotted_frame_rect>(c, rect_depth, l.surface(), rect.as<Clip>(),
		                                                  u32(l.part.focus_color()));
	}
}
CIV3_ADAPTER(radio_list_draw_row, civ3::ui::radio_list_draw_row);

// A row of the check box drawn (0x0061e6e0), `checked` or not: as the radio
// list's, its picture the one under the mouse, the checked one or the
// other, its text below by the font's descent. The third argument is
// unused.
uint32_t civ3::ui::check_box_draw_row(rc::Cpu& c, CheckBox b, int32_t row, uint32_t checked, uint32_t) {
	const Choices l = of(b);
	if (!l.parent()) return 0;
	if (const JglObject jgl = *jgl_object_ptr(c)) jgl.set_sprite_scale(c, 1, 1, 1);
	RowPlace at{};
	if (!place_row(c, l, row, at)) return 0;
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const uint32_t how = checked ? 2 : l.part.hovered_row() == row ? 1 : 0;
	if (parent_declines(c, l, row, at, how, rect) && b.images()[2] && b.images()[0] && b.images()[1]) {
		const Sprite sprite = *(l.part.hovered_row() == row ? b.images()[1] : checked ? b.images()[2] : b.images()[0]);
		draw_picture(c, l, sprite, at, rect);
	}
	const DrawingFont font(c, l.surface().fonts()[0]);
	rect.top() = rect.top() + font.descent();
	rect.left() = rect.left() + l.part.text_indent();
	draw_text(c, l, rect);
	return 0;
}

CIV3_ADAPTER(check_box_draw_row, civ3::ui::check_box_draw_row);

// The radio list's paint (its form's slot 0x58, 0x0061d890): unless its
// parent draws its background (its slot 0x28), the parent's surface copied
// under it, then each row, the selected one chosen, and the form blitted.
uint32_t civ3::ui::radio_list_paint(rc::Cpu& c, Form self) {
	const Choices l = of(RadioList::from_form(self));
	dispatch_to_parent(c, l);
	const Window parent = l.parent();
	if (!parent) return 0;
	if (!parent.draw_control_background(c, l.form.window())) {
		const ::civ3::JglSurface jgl_surface = *l.form.surface().jgl_surface();
		const uint32_t height = jgl_surface ? jgl_surface.height(c) : 0;
		const uint32_t width = jgl_surface ? jgl_surface.width(c) : 0;
		direct<engine::surface_copy_area>(c, parent.as<Form>().surface(), l.surface(),
		                                  u32(l.part.x()), u32(l.part.y()), 0, 0, width, height);
	}
	for (int32_t row = 0; row < l.part.rows().count(); ++row)
		radio_draw_row(c, l, row, l.part.selected() == row ? 1 : 0);
	return direct<engine::window_blit>(c, l.form);
}
CIV3_ADAPTER(radio_list_paint, civ3::ui::radio_list_paint);

// The radio list's press of the mouse at (`x`, `y`) (its form's slot 0x78,
// 0x0061d440): the row under it chosen and drawn so, and its callback of
// the row called; pressed on the chosen row, its callback of the choice is
// called with the row's id. The parent told either way, where the look
// asks.
uint32_t civ3::ui::radio_list_mouse_down(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const RadioList r = RadioList::from_form(self);
	const Choices l = of(r);
	dispatch_to_parent(c, l);
	if (!radio_row_at(c, l, y)) return 0;
	const ListBoxBase p = l.part;
	const int32_t row = radio_row_under(l, x);
	if (p.selected() == row) {
		const Code<void(int32_t)> callback(r.on_choice().get());
		if (callback) callback(c, direct<ui::list_box_selected_id>(c, p));
		radio_tell_parent(c, l);
		return 0;
	}
	radio_draw_row(c, l, p.selected(), 0);
	p.selected() = row;
	radio_on_row(c, r, l);
	radio_draw_row(c, l, row, 1);
	p.hovered_row() = -1;
	p.unknown_f8() = -1;
	direct<engine::window_blit>(c, l.form);
	radio_tell_parent(c, l);
	return 0;
}
CIV3_ADAPTER(radio_list_mouse_down, civ3::ui::radio_list_mouse_down);

// The radio list's keys (its form's slot 0x90, 0x0061d660): the arrows and
// the keypad's move the choice, up and down by a row within the rows, left
// on by a column and right back by one, where that stays within them; the
// hovered row, the old choice and the new one are drawn anew. 1 for those
// keys, else 0.
uint32_t civ3::ui::radio_list_key_down(rc::Cpu& c, Form self, uint32_t key) {
	const RadioList r = RadioList::from_form(self);
	const Choices l = of(r);
	dispatch_to_parent(c, l);
	const ListBoxBase p = l.part;
	const int32_t hover = p.hovered_row(), old = p.selected();
	switch (key) {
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
	p.hovered_row() = -1;
	p.unknown_f8() = -1;
	if (hover != -1) radio_draw_row(c, l, hover, 0);
	radio_draw_row(c, l, old, 0);
	radio_on_row(c, r, l);
	radio_draw_row(c, l, p.selected(), 1);
	direct<engine::window_blit>(c, l.form);
	return 1;
}
CIV3_ADAPTER(radio_list_key_down, civ3::ui::radio_list_key_down);

// The radio list's moves of the mouse to (`x`, `y`) (its form's slot 0x6c,
// 0x0061d9e0): the row under it hovered, with the sound of a new one and
// the form's event hook 14 told (its slot 0x1c), or none over the chosen
// row; the form refreshed where that changed anything.
uint32_t civ3::ui::radio_list_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const RadioList r = RadioList::from_form(self);
	const Choices l = of(r);
	if (!radio_row_at(c, l, y)) return 0;
	const ListBoxBase p = l.part;
	const int32_t row = radio_row_under(l, x);
	if (row == p.selected()) {
		if (p.hovered_row() == -1) return 0;
		p.hovered_row() = -1;
		p.unknown_f8() = row;
		play(c, r.sound().get());
	} else {
		p.hovered_row() = row;
		if (row != p.unknown_f8()) {
			if (const WindowEventHook hook(c, l.form.window().event_hooks()[14]); hook) hook.notify(c);
			play(c, r.sound().get());
			p.unknown_f8() = row;
		}
	}
	return l.form.window().refresh(c);
}
CIV3_ADAPTER(radio_list_mouse_move, civ3::ui::radio_list_mouse_move);
