// The list box (civ3/include/civ3/ui/list_box.h): its rows' add, find and
// clear, the selection of a row and its scrolling, its draw anew and its
// attach. The original inlines the getters of its fields (the parent, the
// window's flags, the scroll bar's width, the selected row), the attach's
// set-up and the window's making.

#include "platform/input.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_scroll.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"

#include <strings.h>


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
// idiv's quotient, which traps as the original's does.
int32_t quotient(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

// The holder of the parent told of the change, where it has one.
void update_holder(rc::Cpu& c, uint32_t parent) {
	const WindowEventHook hook(c, Window(c, parent).event_hooks()[32]);
	if (hook) hook.notify(c);
}

// The scroll bar scrolled to `top`: the one across for a box of columns.
void scroll_to(rc::Cpu& c, ListBoxBase b, Form w, int32_t top) {
	if (b.columns() > 1) direct<engine::window_scroll_h_to>(c, w.window(), top);
	else direct<engine::window_scroll_v_to>(c, w.window(), top);
}

// The scroll bar's range, of the rows or of the columns, and its page.
void scroll_ranges(rc::Cpu& c, ListBoxBase b, Form w, uint32_t flags) {
	const int32_t count = b.rows().count();
	if (flags & ListBox::scrolls_down) {
		civ3::direct<civ3::engine::window_scroll_v_range>(c, w.window(), 0, minus(count, 1));
		direct<engine::window_scroll_v_page>(c, w.window(), minus(b.column_rows(), 1));
	} else if (flags & ListBox::scrolls_across) {
		direct<engine::window_scroll_h_range>(c, w.window(), 0, quotient(c, count, b.column_rows(), "list_box_scroll_ranges") - 1);
		direct<engine::window_scroll_h_page>(c, w.window(), b.columns());
	}
}

} // namespace

int32_t list_box_add(rc::Cpu& c, ListBox self, gaddr<const char> text, int32_t id, uint32_t single) {
	if (!text.addr) return 3;
	const ListBoxBase b = self.base();
	const Surface surface = self.window().surface();
	civ3::direct<civ3::engine::surface_set_font>(c, surface,
		civ3::DrawingFont(c, b.fonts()[0]), civ3::DrawingFont(c, b.fonts()[1]), civ3::DrawingFont(c, b.fonts()[2]),
		civ3::DrawingFont(c, 0));
	const int32_t width = static_cast<int32_t>(u32(b.width()) - u32(scroll_bar_width(c)) -
	                                           u32(b.text_indent()));
	if (width > 0) civ3::direct<civ3::engine::surface_wrap>(c, surface, text.addr, width, 0,
		0);
	int32_t lines = width ? static_cast<int32_t>(surface.lines().get()) : 1;
	self.lines() = plus(self.lines(), lines);
	if (single & 0xff) lines = 1;
	return name_list_add_named(c, b.rows(), text, id, 0, u32(lines));
}

int32_t list_box_find(rc::Cpu& c, ListBox self, gaddr<const char> text) {
	const NameList rows = self.base().rows();
	if (!rows.count() || !text.addr) return -1;
	const int32_t at = rows.index();
	int32_t found = -1;
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (!strcasecmp(Bytes(c, name_list_next_name(c, rows)).str().data(), Bytes(c, text).str().data())) {
			found = rows.index();
			break;
		}
	}
	direct<name_list_seek>(c, rows, at);
	return found;
}

void list_box_clear(rc::Cpu& c, ListBox self) {
	const ListBoxBase b = self.base();
	civ3::direct<civ3::engine::form_reset>(c, self.window());
	civ3::direct<civ3::ui::list_part_reset>(c, civ3::ListBoxBase(c, b.addr));
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	const ListBoxLook look = the_list_box_look(c);
	const ListBoxSettings settings = the_list_box_settings(c);
	self.unknown_38() = look.frame_light().get();
	self.unknown_3c() = settings.frame_dark().get();
	self.unknown_40() = look.frame_width().get();
	self.unknown_18() = look.selected_text().get();
	self.row_color() = look.selected_fill().get();
	self.unknown_20() = settings.selected_tint_percent().get();
	self.unknown_44() = static_cast<int32_t>(settings.hover_sound().get());
	b.unknown_b8() = 1;
	self.row_draw() = 0;
	self.draw_entire_row() = 0;
	self.draw_row_background() = 0;
	self.on_select() = 0;
	self.on_chosen() = nullptr;
	self.layout() = 0;
}

void list_box_select(rc::Cpu& c, ListBox self, int32_t id) {
	const NameList rows = self.base().rows();
	direct<list_box_select_row>(c, self, name_list_find_id(c, rows, id) ? rows.index() : -1, 1);
}

void list_box_select_row(rc::Cpu& c, ListBox self, int32_t row, int32_t notify) {
	const ListBoxBase b = self.base();
	const Form w = self.window();
	if (row == b.selected() && !self.selecting()) return;
	b.selected() = row;
	if (row >= 0) {
		bool moved = false;
		while (b.selected() < self.top()) {
			self.top() = minus(self.top(), b.step());
			if (self.top() < 0) self.top() = 0;
			moved = true;
		}
		if (b.rows().count() <= self.shown()) {
			self.top() = 0;
		} else {
			while (b.selected() >= plus(self.top(), self.shown())) {
				self.top() = plus(self.top(), b.step());
				moved = true;
			}
		}
		if (moved && b.rows().count() > self.shown()) scroll_to(c, b, w, self.top());
		if (const Code<void(int32_t)> on_select(self.on_select()); on_select)
			on_select(c, direct<list_box_selected_id>(c, b));
		if (notify && w.window().parent()) {
			const int32_t id = direct<list_box_id_at>(c, b, row);
			Window(c, w.window().parent()).list_selection(c, id);
			const uint32_t notice = list_box_notice(c);
			const int32_t chosen = direct<list_box_id_at>(c, b, row);
			Window(c, w.window().parent()).list_selection_notice(c, chosen, notice);
			update_holder(c, w.window().parent());
		}
	}
	::civ3::Window(c, w.addr).refresh(c);
}

int32_t list_box_refresh(rc::Cpu& c, ListBox self) {
	const ListBoxBase b = self.base();
	const Form w = self.window();
	const uint32_t shown = civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, w.addr));
	// Its id goes unused, but the rows' cursor moves to it.
	direct<list_box_selected_id>(c, b);
	const int32_t layout = self.layout();
	const int32_t selected = b.selected();
	direct<list_box_draw>(c, self);
	if (layout != self.layout()) {
		if (const int32_t error = list_box_set_up(c, self, w.window().parent(), w.window().flags()))
			return error;
		direct<list_box_select_row>(c, self, selected == -1 ? -1 : 0, 1);
		platform::input::release_capture(c);
		if (shown) direct<window_open>(c, w.window(), 0u);
	} else {
		direct<list_box_select_row>(c, self, selected, 1);
	}
	scroll_ranges(c, b, w, w.window().flags());
	if (const Code<void(int32_t)> on_select(self.on_select()); on_select)
		on_select(c, direct<list_box_selected_id>(c, b));
	if (const uint32_t parent = w.window().parent())
		Window(c, parent).list_selection(c, direct<list_box_selected_id>(c, b));
	if (const uint32_t parent = w.window().parent()) update_holder(c, parent);
	if (shown) ::civ3::Window(c, w.addr).refresh(c);
	return 0;
}

int32_t list_box_attach(rc::Cpu& c, ListBoxBase self, uint32_t parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const ListBox box = ListBox::from_part(self);
	const ListBoxBase b = box.base();
	const Form w = box.window();
	flags = (flags & ~(ListBox::scrolls_across | ListBox::scrolls_down)) | ListBox::always;
	w.window().flags() = flags;
	if (const int32_t drawn = direct<list_box_draw>(c, box)) {
		if (drawn != 7) return drawn;
		// The box's own size.
		b.window_width() = b.width();
		b.window_height() = b.height();
		b.columns() = 1;
		b.column_rows() = 1;
	}
	b.x() = x;
	b.y() = y;
	if (box.lines() > box.shown()) flags |= b.columns() > 1 ? ListBox::scrolls_across : ListBox::scrolls_down;
	if (!(Window(c, parent).flags() & ListBox::parent_flag)) flags |= ListBox::flag_100000;
	if (flags & ListBox::flag_40) flags |= ListBox::flag_800;
	if (const uint32_t error = civ3::direct<civ3::engine::window_create>(c, civ3::Form(c, w.addr), x, y,
		b.window_width(), b.window_height(), 0, flags, civ3::Window(c, parent), civ3::Window(c, 0),
		civ3::engine::WindowFrameMetrics(c, 0)))
		return static_cast<int32_t>(error);
	scroll_ranges(c, b, w, flags);
	if (!b.rows().count()) {
		box.top() = 0;
	} else {
		while (b.selected() >= plus(box.top(), box.shown())) box.top() = plus(box.top(), b.step());
	}
	if (box.lines() > box.shown()) scroll_to(c, b, w, box.top());
	const Surface surface = w.surface();
	for (uint32_t k = 0; k < 3; ++k) {
		surface.text_colors()[k] = b.text_colors()[k].get();
		surface.shadow_colors()[k] = b.shadow_colors()[k].get();
		surface.shadow_dx()[k] = b.shadow_dx()[k].get();
		surface.shadow_dy()[k] = b.shadow_dy()[k].get();
	}
	civ3::direct<civ3::engine::surface_set_font>(c, surface,
		civ3::DrawingFont(c, b.fonts()[0]), civ3::DrawingFont(c, b.fonts()[1]), civ3::DrawingFont(c, b.fonts()[2]),
		civ3::DrawingFont(c, 0));
	civ3::direct<civ3::engine::window_scroll_v_to>(c, civ3::Window(c, w.addr), box.top());
	direct<engine::window_scroll_h_to>(c, w.window(), quotient(c, box.top(), b.columns(), "list_box_attach"));
	return 0;
}

int32_t list_box_set_up(rc::Cpu& c, ListBox self, uint32_t parent, uint32_t flags, uint32_t depth) {
	const ListBoxBase b = self.base();
	return direct_at<list_box_attach>(c, depth, self.standalone_part(), parent, b.x(), b.y(),
	                                  flags);
}

int32_t list_box_selected(rc::Cpu&, ListBoxBase self) { return self.selected(); }

int32_t list_box_selected_id(rc::Cpu& c, ListBoxBase self) { return direct<list_box_id_at>(c, self, self.selected()); }

int32_t list_box_id_at(rc::Cpu& c, ListBoxBase self, int32_t row) {
	const NameList rows = self.rows();
	direct<name_list_seek>(c, rows, row);
	return name_list_cursor_id(c, rows);
}

gaddr<char> name_list_next_name(rc::Cpu& c, NameList self) {
	direct<name_list_next>(c, self);
	return self.cursor() ? name_list_cursor_name(c, self) : gaddr<char>(0);
}

int32_t name_list_find_id(rc::Cpu&, NameList self, int32_t id) {
	if (!self.first()) return 0;
	const int32_t count = self.count();
	self.index() = 0;
	self.cursor() = self.first().get();
	for (int32_t k = 0; k < count; ++k) {
		if (self.at_cursor().id() == id) return 1;
		self.index() += 1;
		self.cursor() = self.at_cursor().next().get();
	}
	return 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(list_box_add, civ3::ui::list_box_add);
CIV3_ADAPTER(list_box_find, civ3::ui::list_box_find);
CIV3_ADAPTER(list_box_clear, civ3::ui::list_box_clear);
CIV3_ADAPTER(list_box_select, civ3::ui::list_box_select);
CIV3_ADAPTER(list_box_select_row, civ3::ui::list_box_select_row);
CIV3_ADAPTER(list_box_refresh, civ3::ui::list_box_refresh);
CIV3_ADAPTER(list_box_attach, civ3::ui::list_box_attach);
CIV3_ADAPTER(list_box_selected_id, civ3::ui::list_box_selected_id);
CIV3_ADAPTER(list_box_id_at, civ3::ui::list_box_id_at);
