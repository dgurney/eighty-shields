// The list box's paint, mouse and keys (civ3/include/civ3/ui/list_box.h,
// docs/re/engine-controls.md, "The list box's paint and input"), which its
// vtables' thunks reach with `this` the form (the box at -0x64). Its rows
// are drawn by its own vtable's slot 0 (0x00617540), with the row and,
// in list_box_shown_row, the row's place among those shown.
// A rectangle whose address the paint passes on stays where the original's
// frame has it, 0x10 bytes below the entry esp.

#include "civ3/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(sounds_on);
CIV3_HAND_WRITTEN(play_named_sound);
CIV3_HAND_WRITTEN(list_box_select_row);
CIV3_HAND_WRITTEN(list_box_selected_id);
CIV3_HAND_WRITTEN(window_scroll_v_to);
CIV3_HAND_WRITTEN(window_scroll_h_to);
CIV3_RECOMPILED(window_blit);
CIV3_RECOMPILED(form_clear);
CIV3_RECOMPILED(surface_draw_sprite_frame);

namespace {

using civ3::Form;
using civ3::ListBox;
using civ3::ListBoxBase;
using civ3::NameList;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
// idiv's quotient, which traps as the original's does.
int32_t quotient(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

constexpr uint32_t form_at = 0x64, rect_depth = 0x10;
constexpr uint32_t shown_row = civ3::globals::list_box_shown_row;

ListBox box_of(rc::Cpu& c) { return ListBox(c, c.ecx - form_at); }
uint32_t surface_of(ListBox b) { return b.window().addr + Form::surface_at; }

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

// The cursor's row's lines (its item's tag), 0 for a list with no first
// node.
int32_t cursor_lines(NameList rows) { return rows.first() ? s32(rows.current().tag()) : 0; }

// The cursor's item, which a list with nodes has (none where it has no
// first node; the original writes through it either way).
civ3::NameItem cursor_item(NameList rows) { return {rows.mem, rows.first() ? rows.current().addr : 0}; }

// The row under the mouse at (`x`, `y`) among those shown: below the
// part's top margin, by the column and row sizes where the box has columns,
// else by the rows' lines from the first shown. -1 where it is above the
// rows, or none is.
bool row_at(rc::Cpu& c, ListBox b, int32_t x, int32_t y, int32_t& row) {
	const ListBoxBase p = b.base();
	int32_t below = y - p.top_margin();
	if (below < 0) return false;
	if (p.columns() != 1) {
		row = quotient(c, x - p.margin(), p.column_width() + p.gap(), "list_box_row_at") * p.column_rows() +
		      quotient(c, below, p.row_height() + p.gap(), "list_box_row_at");
		return true;
	}
	const NameList rows = p.rows();
	seek(rows, b.top() - 1);
	int32_t k = 0;
	for (int32_t left = rows.count(); left > 0; --left) {
		if (below < 0) break;
		++k;
		rows.advance();
		const int32_t lines = rows.cursor() ? cursor_lines(rows) : 0;
		below -= (p.gap() + p.row_height()) * lines;
	}
	if (rows.count() <= 0 || k == 0) return false;
	row = k - 1;
	return true;
}

// A row drawn by the box's own vtable, its place among those shown first.
void draw_row(rc::Cpu& c, ListBox b, int32_t row) {
	rc::wr32(c.mem, shown_row, u32(row - b.top()));
	civ3::call_virtual(c, b.addr, 0, {u32(row)});
}

void blit(rc::Cpu& c, ListBox b) { civ3::call_method(c, civ3_window_blit, b.window().addr); }

uint32_t parent_of(ListBox b) { return b.window().window().parent(); }

void dispatch_to_parent(rc::Cpu& c, ListBox b) {
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, parent_of(b));
}

uint32_t selected_id(rc::Cpu& c, ListBox b) { return civ3::call_method(c, civ3_list_box_selected_id, b.base().addr); }

// Each mark of the rows from the cursor's next on, `n` of them, set to `on`.
void mark_next(NameList rows, int32_t n, uint32_t on) {
	for (; n; --n) {
		rows.advance();
		cursor_item(rows).unknown_8() = on;
	}
}

} // namespace

// The moves of the mouse to (`x`, `y`) (0x00618cb0): the row under it
// hovered, and selected where the box's look asks; the old and new hovered
// rows drawn, with the box's sound; over the selected row the hover goes.
CIV3_THISCALL(list_box_mouse_move, 2) {
	const ListBox b = box_of(c);
	const ListBoxBase p = b.base();
	if (p.rows().count() == 0) return 0;
	const int32_t old = p.unknown_f4();
	b.mouse_x() = s32(A(0));
	b.mouse_y() = s32(A(1));
	int32_t k;
	if (!row_at(c, b, s32(A(0)), s32(A(1)), k)) return 0;
	const int32_t row = b.top() + k;
	if (row >= p.rows().count()) return 0;
	if (row == p.selected()) {
		if (p.unknown_f4() == -1) return 0;
		p.unknown_f4() = -1;
		draw_row(c, b, old);
	} else {
		p.unknown_f4() = row;
		if (b.look() & 1) civ3::call_method(c, civ3_list_box_select_row, b.addr, {u32(row), 1});
		if (p.unknown_f4() == old) return 0;
		if (old != -1) draw_row(c, b, old);
		draw_row(c, b, p.unknown_f4());
		if (civ3::call(c, civ3_sounds_on)) civ3::call(c, civ3_play_named_sound, {u32(b.unknown_44())});
	}
	blit(c, b);
	return 0;
}

// A press of the mouse at (`x`, `y`) (0x00616b30): the row under it
// selected. In a box of marks a row other than the selected one also
// changes the marks: without Ctrl they are all cleared first; with Shift
// those from the selected row to it are set, else its own is turned over.
// The parent's slot 0xd4 gets -1 where the part's look asks.
CIV3_THISCALL(list_box_mouse_down, 2) {
	const ListBox b = box_of(c);
	const ListBoxBase p = b.base();
	dispatch_to_parent(c, b);
	if (p.rows().count() == 0) return 0;
	b.mouse_x() = s32(A(0));
	b.mouse_y() = s32(A(1));
	int32_t k;
	if (!row_at(c, b, s32(A(0)), s32(A(1)), k)) return 0;
	if (k >= b.shown()) return 0;
	const int32_t row = b.top() + k;
	const NameList rows = p.rows();
	if (row >= rows.count()) return 0;
	if (b.unknown_0c() && row != p.selected()) {
		if (!(civ3::call_import(c, civ3::imports::GetAsyncKeyState, {0x11}) & 0x8000)) { // VK_CONTROL
			seek(rows, -1);
			mark_next(rows, rows.count() > 0 ? rows.count() : 0, 0);
		}
		if (civ3::call_import(c, civ3::imports::GetAsyncKeyState, {0x10}) & 0x8000) { // VK_SHIFT
			const int32_t selected = p.selected();
			if (row > selected) {
				seek(rows, selected - 1);
				mark_next(rows, row - selected + 1, 1);
			} else {
				seek(rows, row - 1);
				for (int32_t at = row; at <= p.selected(); ++at) mark_next(rows, 1, 1);
			}
		} else {
			seek(rows, row);
			cursor_item(rows).unknown_8() = cursor_item(rows).unknown_8() ? 0 : 1;
		}
	}
	civ3::call_method(c, civ3_list_box_select_row, b.addr, {u32(row), 1});
	if (p.flags() & ListBoxBase::tells_parent)
		if (const uint32_t parent = parent_of(b)) civ3::call_virtual(c, parent, 0xd4, {u32(-1)});
	return 0;
}

// The paint (0x006182b0): the rows that fit counted from the top (a box of
// one column), the background (the box's hook's, the parent's, the frame's
// sprites, the parent's surface copied under a box with the window flag
// 0x80000, or its colour), the frame's lines, then the rows shown of each
// column.
CIV3_THISCALL(list_box_paint, 0) {
	const ListBox b = box_of(c);
	const ListBoxBase p = b.base();
	const Form form = b.window();
	const uint32_t parent = parent_of(b);
	if (!parent) return 0;
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, parent);
	const NameList rows = p.rows();
	if (p.columns() == 1 && b.top() >= 0) {
		b.shown() = 0;
		seek(rows, b.top());
		int32_t lines = 0;
		if (p.column_rows() > 0)
			for (int32_t k = 0; b.top() + k < rows.count();) {
				lines += cursor_lines(rows);
				rows.advance();
				b.shown() = b.shown() + 1;
				++k;
				if (lines >= p.column_rows()) break;
			}
	}
	const uint32_t surface = surface_of(b);
	if (const uint32_t jgl = form.surface().jgl_surface()) civ3::call_virtual(c, jgl, 0xc4);
	const uint32_t hook = b.unknown_54();
	if (!(hook && civ3::call_indirect(c, hook, {form.addr, 0, 0, 0})) && !civ3::call_virtual(c, parent, 0x28, {form.addr})) {
		const uint32_t jgl = form.surface().jgl_surface();
		if (b.frame()) {
			const uint32_t area = jgl ? civ3::call_virtual(c, jgl, 0xd4) : 0;
			civ3::call_method(c, civ3_surface_draw_sprite_frame, surface, {area, b.frame()});
		} else if ((form.window().flags() & 0x80000) && form.window().parent()) {
			const uint32_t height = jgl ? civ3::call_virtual(c, jgl, 0xdc) : 0;
			const uint32_t width = form.surface().jgl_surface() ? civ3::call_virtual(c, form.surface().jgl_surface(), 0xd8) : 0;
			civ3::call_method(c, civ3_surface_copy_area, form.window().parent() + Form::surface_at,
			                  {surface, u32(p.x()), u32(p.y()), 0, 0, width, height});
		} else {
			civ3::call_method(c, civ3_form_clear, form.addr, {p.background()});
		}
	}
	const civ3::UiRect rect(c, c.esp - rect_depth);
	if (const uint32_t jgl = form.surface().jgl_surface()) civ3::virtual_at(c, rect_depth, jgl, 0xd0, {rect.addr});
	for (int32_t k = 0; k < p.unknown_b8(); ++k) {
		civ3::method_at(c, rect_depth, civ3_surface_draw_frame_rect, surface,
		                {rect.addr, p.frame_colors()[0], p.frame_colors()[1]});
		rect.left() = rect.left() + 1;
		rect.right() = rect.right() - 1;
		rect.top() = rect.top() + 1;
		rect.bottom() = rect.bottom() - 1;
	}
	if (rows.count() == 0) return 0;
	seek(rows, b.top() - 1);
	rc::wr32(c.mem, shown_row, 0);
	for (int32_t column = 0; column < p.columns(); ++column) {
		int32_t lines = 0;
		if (p.column_rows() <= 0) continue;
		do {
			civ3::call_virtual(c, b.addr, 0, {u32(b.top() + s32(rc::rd32(c.mem, shown_row)))});
			const int32_t next = s32(rc::rd32(c.mem, shown_row)) + 1;
			rc::wr32(c.mem, shown_row, u32(next));
			if (next == rows.count() - b.top()) break;
			lines += cursor_lines(rows);
		} while (lines < p.column_rows());
	}
	return 0;
}

// The keys (0x00616fc0): the arrows and the keypad's move the selection by
// a row up and down and by a column's rows left and right (in a box of
// columns), scrolling the box to keep it shown, and tell the box's callback,
// the parent (its slot 0x104) and the parent's holder; another key's
// character (MapVirtualKeyA's, written back to the argument's slot) selects
// the next row from the selected one whose text starts with it, in either
// case. 1 for those keys, else 0.
CIV3_THISCALL(list_box_key_down, 1) {
	const ListBox b = box_of(c);
	const ListBoxBase p = b.base();
	const NameList rows = p.rows();
	dispatch_to_parent(c, b);
	const int32_t count = rows.count();
	b.mouse_x() = -1;
	b.mouse_y() = -1;
	int32_t columns = quotient(c, count, p.column_rows(), "list_box_key_down");
	if (p.column_rows() * columns < count) ++columns;
	const int32_t last_shown = b.shown() + b.top() - 1;
	if (p.selected() == -1) p.selected() = 0;
	const int32_t old_top = b.top(), old = p.selected();
	const int32_t top = b.top(), shown = b.shown(), cr = p.column_rows();
	const uint32_t key = A(0);
	switch (key) {
	case 0x26: // VK_UP
	case 0x68: // VK_NUMPAD8
		if (old == 0) return 1;
		p.selected() = old - 1;
		// A box of columns scrolls back by the rows shown (the original's
		// jump into the Left key's code keeps them where that has the
		// column's rows).
		if (shown < count && p.selected() < top) b.top() = p.columns() != 1 ? top - shown : p.selected();
		break;
	case 0x28: // VK_DOWN
	case 0x62: // VK_NUMPAD2
		if (shown < count) {
			if (p.columns() == 1) {
				if ((old + 1 > cr + top - 1 || old == count - 1) && top < count - 1) b.top() = top + 1;
			} else {
				if (old + 1 > last_shown && cr + top <= count - 1) b.top() = top + shown;
				if (p.selected() == count - 1 && b.top() < cr * (columns - 1)) b.top() = shown + b.top();
			}
		}
		if (p.selected() < count - 1) p.selected() = p.selected() + 1;
		break;
	case 0x25: // VK_LEFT
	case 0x64: // VK_NUMPAD4
		if (p.columns() == 1) return 0;
		if (old >= cr) p.selected() = old - cr;
		if (shown < count && p.selected() < top) b.top() = top - p.column_rows();
		break;
	case 0x27: // VK_RIGHT
	case 0x66: // VK_NUMPAD6
		if (p.columns() == 1) return 0;
		if (shown < count) {
			if (old >= (p.columns() - 1) * cr + top) {
				if (top + cr <= count - 1) b.top() = top + cr;
			} else {
				const int32_t before_last = (columns - 1) * cr;
				if (old >= top + before_last && top < before_last) b.top() = top + cr;
			}
		}
		if (p.selected() < (columns - 1) * p.column_rows()) p.selected() = p.selected() + p.column_rows();
		if (p.selected() > count - 1) p.selected() = count - 1;
		break;
	default: {
		if (key - 0x60 <= 0xf && key != 0x6c) return 0;
		const uint32_t ch = civ3::call_import(c, civ3::imports::MapVirtualKeyA, {key & 0xfff8ffffu, 2}) & 0xffff;
		rc::wr32(c.mem, c.esp + 4, ch);
		if (!(ch & 0xff)) return 0;
		seek(rows, p.selected());
		// The C runtime's tolower in the C locale, which the game never
		// leaves.
		const int32_t letter = static_cast<int8_t>(ch);
		const int32_t lower = letter >= 'A' && letter <= 'Z' ? letter + 0x20 : letter;
		for (int32_t k = 0; k < rows.count(); ++k) {
			rows.advance();
			const uint32_t name = rows.cursor() ? rows.current().name().get() : 0;
			const int32_t first = static_cast<int8_t>(rc::rd8(c.mem, name));
			if (first == letter || first == lower) {
				civ3::call_method(c, civ3_list_box_select_row, b.addr, {u32(rows.index()), 1});
				return 1;
			}
		}
		return 0;
	}
	}
	const int32_t selected = p.selected();
	if (selected < b.top() || selected >= b.shown() + b.top()) b.top() = selected;
	const Form form = b.window();
	civ3::call_method(c, civ3_window_scroll_v_to, form.addr, {u32(b.top())});
	civ3::call_method(c, civ3_window_scroll_h_to, form.addr, {u32(quotient(c, b.top(), p.columns(), "list_box_key_down"))});
	if (const uint32_t callback = b.on_select()) civ3::call_indirect(c, callback, {selected_id(c, b)});
	if (const uint32_t parent = parent_of(b)) civ3::call_virtual(c, parent, 0x104, {selected_id(c, b)});
	if (const uint32_t parent = parent_of(b))
		if (const uint32_t holder = rc::rd32(c.mem, parent + 0x94)) civ3::call_virtual(c, holder, 0x1c);
	if (b.top() != old_top) {
		p.unknown_f4() = -1;
		civ3::call_virtual(c, form.addr, civ3::Window::refresh);
		return 1;
	}
	if (old != p.selected()) {
		draw_row(c, b, old);
		draw_row(c, b, p.selected());
	}
	blit(c, b);
	return 1;
}
