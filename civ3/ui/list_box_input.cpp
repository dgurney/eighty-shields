// The list box's paint, mouse and keys (civ3/include/civ3/ui/list_box.h),
// which its vtables' thunks reach with `this` the form (the box at -0x64).
// Its rows are drawn by its own vtable's slot 0 (0x00617540), with the row
// and, in list_box_shown_row, the row's place among those shown.
// A rectangle whose address the paint passes on stays where the original's
// frame has it, 0x10 bytes below the entry esp.

#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_scroll.h"
#include "platform/input.h"
#include "civ3/guest/override.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/regions.h"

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

ListBox box_of(const rc::Cpu& c, Form form) { return ListBox(c, form.addr - form_at); }
uint32_t surface_of(ListBox b) { return b.window().surface().addr; }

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
	civ3::list_box_shown_row(c) = row - b.top();
	b.draw_row(c, row);
}

void blit(rc::Cpu& c, ListBox b) { civ3::direct<civ3::engine::window_blit>(c, civ3::Form(c, b.window().addr)); }

uint32_t parent_of(ListBox b) { return b.window().window().parent(); }

void dispatch_to_parent(rc::Cpu& c, ListBox b) {
	civ3::ui::window_handling(c) = parent_of(b);
}

uint32_t selected_id(rc::Cpu& c, ListBox b) { return static_cast<uint32_t>(civ3::direct<civ3::ui::list_box_selected_id>(c,
	civ3::ListBoxBase(c, b.base().addr))); }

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
uint32_t civ3::ui::list_box_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const ListBox b = box_of(c, self);
	const ListBoxBase p = b.base();
	if (p.rows().count() == 0) return 0;
	const int32_t old = p.hovered_row();
	b.mouse_x() = x;
	b.mouse_y() = y;
	int32_t k;
	if (!row_at(c, b, x, y, k)) return 0;
	const int32_t row = b.top() + k;
	if (row >= p.rows().count()) return 0;
	if (row == p.selected()) {
		if (p.hovered_row() == -1) return 0;
		p.hovered_row() = -1;
		draw_row(c, b, old);
	} else {
		p.hovered_row() = row;
		if (b.look() & 1) civ3::direct<civ3::ui::list_box_select_row>(c, civ3::ListBox(c, b.addr), row, 1);
		if (p.hovered_row() == old) return 0;
		if (old != -1) draw_row(c, b, old);
		draw_row(c, b, p.hovered_row());
		if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_play>(c, u32(b.unknown_44()));
	}
	blit(c, b);
	return 0;
}
CIV3_ADAPTER(list_box_mouse_move, civ3::ui::list_box_mouse_move);

// A press of the mouse at (`x`, `y`) (0x00616b30): the row under it
// selected. In a box of marks a row other than the selected one also
// changes the marks: without Ctrl they are all cleared first; with Shift
// those from the selected row to it are set, else its own is turned over.
// The parent's slot 0xd4 gets -1 where the part's look asks.
uint32_t civ3::ui::list_box_mouse_down(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const ListBox b = box_of(c, self);
	const ListBoxBase p = b.base();
	dispatch_to_parent(c, b);
	if (p.rows().count() == 0) return 0;
	b.mouse_x() = x;
	b.mouse_y() = y;
	int32_t k;
	if (!row_at(c, b, x, y, k)) return 0;
	if (k >= b.shown()) return 0;
	const int32_t row = b.top() + k;
	const NameList rows = p.rows();
	if (row >= rows.count()) return 0;
	if (b.unknown_0c() && row != p.selected()) {
		if (!(platform::input::asynchronous_key_state(c, 0x11) & 0x8000)) { // VK_CONTROL
			seek(rows, -1);
			mark_next(rows, rows.count() > 0 ? rows.count() : 0, 0);
		}
		if (platform::input::asynchronous_key_state(c, 0x10) & 0x8000) { // VK_SHIFT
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
	civ3::direct<civ3::ui::list_box_select_row>(c, civ3::ListBox(c, b.addr), row, 1);
	if (p.flags() & ListBoxBase::tells_parent)
		if (const uint32_t parent = parent_of(b)) civ3::Window(c, parent).invoke_button(c, -1);
	return 0;
}
CIV3_ADAPTER(list_box_mouse_down, civ3::ui::list_box_mouse_down);

// The paint (0x006182b0): the rows that fit counted from the top (a box of
// one column), the background (the box's hook's, the parent's, the frame's
// sprites, the parent's surface copied under a box with the window flag
// 0x80000, or its colour), the frame's lines, then the rows shown of each
// column.
uint32_t civ3::ui::list_box_paint(rc::Cpu& c, Form self) {
	const ListBox b = box_of(c, self);
	const ListBoxBase p = b.base();
	const Form form = b.window();
	const uint32_t parent = parent_of(b);
	if (!parent) return 0;
	civ3::ui::window_handling(c) = parent;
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
	if (const civ3::JglSurface jgl(c, form.surface().jgl_surface()); jgl) jgl.reset_clip(c);
	const civ3::Code<uint32_t(Form, int32_t, int32_t, civ3::UiRect)> draw_background(b.draw_row_background());
	if (!(draw_background && draw_background(c, form, 0, 0, civ3::UiRect(c, 0))) &&
		!civ3::Window(c, parent).draw_control_background(c, civ3::gaddr<civ3::Window>{form.addr})) {
		const civ3::JglSurface jgl(c, form.surface().jgl_surface());
		if (b.frame()) {
			const civ3::Clip area = jgl ? jgl.bounds(c) : civ3::Clip(c, 0);
			civ3::direct<civ3::engine::surface_draw_sprite_frame>(c, civ3::Surface(c, surface), area,
				civ3::SurfaceFrame(c, b.frame()));
		} else if ((form.window().flags() & 0x80000) && form.window().parent()) {
			const uint32_t height = jgl ? u32(jgl.height(c)) : 0;
			const uint32_t width = form.surface().jgl_surface() ? ::civ3::JglSurface(c, form.surface().jgl_surface()).width(c) : 0;
			civ3::direct<civ3::engine::surface_copy_area>(c, Form(c, form.window().parent()).surface(), civ3::Surface(c, surface),
				u32(p.x()), u32(p.y()), 0, 0, width, height);
		} else {
			civ3::direct<civ3::engine::form_clear>(c, civ3::Form(c, form.addr), p.background());
		}
	}
	const civ3::UiRect rect = civ3::Frame(c).local<civ3::UiRect>(rect_depth);
	if (const civ3::JglSurface jgl(c, form.surface().jgl_surface()); jgl)
		jgl.copy_bounds_at(c, rect_depth, civ3::Clip(c, rect.addr));
	for (int32_t k = 0; k < p.unknown_b8(); ++k) {
		civ3::direct_at<civ3::engine::surface_draw_frame_rect>(c, rect_depth, civ3::Surface(c, surface), civ3::Clip(c, rect.addr),
			p.frame_colors()[0], p.frame_colors()[1]);
		rect.left() = rect.left() + 1;
		rect.right() = rect.right() - 1;
		rect.top() = rect.top() + 1;
		rect.bottom() = rect.bottom() - 1;
	}
	if (rows.count() == 0) return 0;
	seek(rows, b.top() - 1);
	civ3::list_box_shown_row(c) = 0;
	for (int32_t column = 0; column < p.columns(); ++column) {
		int32_t lines = 0;
		if (p.column_rows() <= 0) continue;
		do {
			b.draw_row(c, b.top() + civ3::list_box_shown_row(c));
			const int32_t next = civ3::list_box_shown_row(c).get() + 1;
			civ3::list_box_shown_row(c) = next;
			if (next == rows.count() - b.top()) break;
			lines += cursor_lines(rows);
		} while (lines < p.column_rows());
	}
	return 0;
}
CIV3_ADAPTER(list_box_paint, civ3::ui::list_box_paint);

// The keys (0x00616fc0): the arrows and the keypad's move the selection by
// a row up and down and by a column's rows left and right (in a box of
// columns), scrolling the box to keep it shown, and tell the box's callback,
// the parent (its slot 0x104) and the parent's holder; another key's
// character (MapVirtualKeyA's, written back to the argument's slot) selects
// the next row from the selected one whose text starts with it, in either
// case. 1 for those keys, else 0.
uint32_t civ3::ui::list_box_key_down(rc::Cpu& c, Form self, uint32_t key) {
	const ListBox b = box_of(c, self);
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
		const uint32_t ch = platform::input::virtual_key(c, key & 0xfff8ffffu, 2) & 0xffff;
		civ3::Frame(c).arg<uint32_t>(0).set(ch);
		if (!(ch & 0xff)) return 0;
		seek(rows, p.selected());
		// The C runtime's tolower in the C locale, which the game never
		// leaves.
		const int32_t letter = static_cast<int8_t>(ch);
		const int32_t lower = letter >= 'A' && letter <= 'Z' ? letter + 0x20 : letter;
		for (int32_t k = 0; k < rows.count(); ++k) {
			rows.advance();
			const uint32_t name = rows.cursor() ? rows.current().name().get() : 0;
			const int32_t first = civ3::Bytes(c, name).at<int8_t>(0).get();
			if (first == letter || first == lower) {
				civ3::direct<civ3::ui::list_box_select_row>(c, civ3::ListBox(c, b.addr), rows.index(), 1);
				return 1;
			}
		}
		return 0;
	}
	}
	const int32_t selected = p.selected();
	if (selected < b.top() || selected >= b.shown() + b.top()) b.top() = selected;
	const Form form = b.window();
	civ3::direct<civ3::engine::window_scroll_v_to>(c, civ3::Window(c, form.addr), b.top());
	civ3::direct<civ3::engine::window_scroll_h_to>(c, form.window(),
		quotient(c, b.top(), p.columns(), "list_box_key_down"));
	if (const civ3::Code<void(int32_t)> on_select(b.on_select()); on_select) on_select(c, s32(selected_id(c, b)));
	if (const uint32_t parent = parent_of(b)) civ3::Window(c, parent).list_selection(c, s32(selected_id(c, b)));
	if (const uint32_t parent = parent_of(b))
		if (const civ3::WindowEventHook hook(c, civ3::Window(c, parent).event_hooks()[32]); hook) hook.notify(c);
	if (b.top() != old_top) {
		p.hovered_row() = -1;
		::civ3::Window(c, form.addr).refresh(c);
		return 1;
	}
	if (old != p.selected()) {
		draw_row(c, b, old);
		draw_row(c, b, p.selected());
	}
	blit(c, b);
	return 1;
}
CIV3_ADAPTER(list_box_key_down, civ3::ui::list_box_key_down);
