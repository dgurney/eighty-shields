// The list box (civ3/include/civ3/ui/list_box.h, docs/re/interface.md, "The
// list box"): its rows' add, find and clear, the selection of a row and its
// scrolling, its draw anew and its attach. Steam's code reads each field
// through a getter of its own (the parent, the window's flags, the scroll
// bar's width, the selected row) and calls the attach through a set-up of its
// own and the window's making through a wrapper; GOG's inlines them.

#include "civ3/override.h"
#include "civ3/ui/list_box.h"

#include <strings.h>

CIV3_RECOMPILED(surface_set_font);
CIV3_RECOMPILED(surface_wrap);
CIV3_RECOMPILED(cursor_refresh);
CIV3_RECOMPILED(window_shown);
CIV3_RECOMPILED(list_part_reset);
CIV3_RECOMPILED(list_box_draw);
CIV3_RECOMPILED(window_create);
CIV3_RECOMPILED(window_scroll_v_to);
CIV3_RECOMPILED(window_scroll_h_to);
CIV3_RECOMPILED(window_scroll_v_range);
CIV3_RECOMPILED(window_scroll_h_range);
CIV3_RECOMPILED(window_scroll_v_page);
CIV3_RECOMPILED(window_scroll_h_page);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

// The slots of the parent that a selection tells: of the id that is
// selected, then of its id and list_box_notice; and of what it holds at
// 0x94.
constexpr uint32_t parent_selected = 0x104, parent_chosen = 0x100, parent_holder = 0x94, holder_update = 0x1c;

// The holder of the parent told of the change, where it has one.
void update_holder(rc::Cpu& c, uint32_t parent) {
	if (const uint32_t holder = rc::rd32(c.mem, parent + parent_holder)) call_virtual(c, holder, holder_update);
}

// The scroll bar scrolled to `top`: the one across for a box of columns.
void scroll_to(rc::Cpu& c, ListBoxBase b, Form w, int32_t top) {
	call_method(c, b.columns() > 1 ? civ3_window_scroll_h_to : civ3_window_scroll_v_to, w.addr, {u32(top)});
}

// The scroll bar's range, of the rows or of the columns, and its page.
void scroll_ranges(rc::Cpu& c, ListBoxBase b, Form w, uint32_t flags) {
	const int32_t count = b.rows().count();
	if (flags & ListBox::scrolls_down) {
		call_method(c, civ3_window_scroll_v_range, w.addr, {0, u32(minus(count, 1))});
		call_method(c, civ3_window_scroll_v_page, w.addr, {u32(minus(b.column_rows(), 1))});
	} else if (flags & ListBox::scrolls_across) {
		call_method(c, civ3_window_scroll_h_range, w.addr, {0, u32(count / b.column_rows() - 1)});
		call_method(c, civ3_window_scroll_h_page, w.addr, {u32(b.columns())});
	}
}

} // namespace

int32_t list_box_add(rc::Cpu& c, ListBox self, gaddr<const char> text, int32_t id, uint32_t single) {
	if (!text.addr) return 3;
	const ListBoxBase b = self.base();
	const Surface surface = self.window().surface();
	call_method(c, civ3_surface_set_font, surface.addr, {b.fonts()[0], b.fonts()[1], b.fonts()[2], 0});
	const int32_t width = static_cast<int32_t>(u32(b.width()) - rc::rd32(c.mem, globals::scroll_bar_width) -
	                                           u32(b.text_indent()));
	if (width > 0) call_method(c, civ3_surface_wrap, surface.addr, {text.addr, u32(width), 0, 0});
	int32_t lines = width ? static_cast<int32_t>(surface.lines().get()) : 1;
	self.lines() = plus(self.lines(), lines);
	if (single & 0xff) lines = 1;
	return direct<name_list_add_named>(c, b.rows(), text, id, 0, u32(lines));
}

int32_t list_box_find(rc::Cpu& c, ListBox self, gaddr<const char> text) {
	const NameList rows = self.base().rows();
	if (!rows.count() || !text.addr) return -1;
	const int32_t at = rows.index();
	int32_t found = -1;
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (!strcasecmp(ptr(c, direct<name_list_next_name>(c, rows).addr), ptr(c, text.addr))) {
			found = rows.index();
			break;
		}
	}
	direct<name_list_seek>(c, rows, at);
	return found;
}

void list_box_clear(rc::Cpu& c, ListBox self) {
	const ListBoxBase b = self.base();
	call_method(c, civ3_cursor_refresh, self.window().addr);
	call_method(c, civ3_list_part_reset, b.addr);
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	const auto look = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, globals::list_box_look + 4 * k)); };
	const auto setting = [&](uint32_t k) {
		return static_cast<int32_t>(rc::rd32(c.mem, globals::list_box_settings + 4 * k));
	};
	self.unknown_38() = look(0);
	self.unknown_3c() = setting(0);
	self.unknown_40() = look(1);
	self.unknown_18() = look(2);
	self.row_color() = u32(look(3));
	self.unknown_20() = setting(1);
	self.unknown_44() = setting(2);
	b.unknown_b8() = 1;
	self.row_draw() = 0;
	self.unknown_50() = 0;
	self.unknown_54() = 0;
	self.on_select() = 0;
	self.unknown_5c() = 0;
	self.layout() = 0;
}

void list_box_select(rc::Cpu& c, ListBox self, int32_t id) {
	const NameList rows = self.base().rows();
	direct<list_box_select_row>(c, self, direct<name_list_find_id>(c, rows, id) ? rows.index() : -1, 1);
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
		if (self.on_select()) call_indirect(c, self.on_select(), {u32(direct<list_box_selected_id>(c, b))});
		if (notify && w.window().parent()) {
			const int32_t id = direct<list_box_id_at>(c, b, row);
			call_virtual(c, w.window().parent(), parent_selected, {u32(id)});
			const uint32_t notice = rc::rd32(c.mem, globals::list_box_notice);
			const int32_t chosen = direct<list_box_id_at>(c, b, row);
			call_virtual(c, w.window().parent(), parent_chosen, {u32(chosen), notice});
			update_holder(c, w.window().parent());
		}
	}
	call_virtual(c, w.addr, Window::refresh);
}

int32_t list_box_refresh(rc::Cpu& c, ListBox self) {
	const ListBoxBase b = self.base();
	const Form w = self.window();
	const uint32_t shown = call_method(c, civ3_window_shown, w.addr);
	// Its id goes unused, but the rows' cursor moves to it.
	direct<list_box_selected_id>(c, b);
	const int32_t layout = self.layout();
	const int32_t selected = b.selected();
	call_method(c, civ3_list_box_draw, self.addr);
	if (layout != self.layout()) {
		if (const int32_t error = direct<list_box_set_up>(c, self, w.window().parent(), w.window().flags()))
			return error;
		direct<list_box_select_row>(c, self, selected == -1 ? -1 : 0, 1);
		call_import(c, imports::ReleaseCapture);
		if (shown) direct<window_open>(c, w.window(), 0u);
	} else {
		direct<list_box_select_row>(c, self, selected, 1);
	}
	scroll_ranges(c, b, w, w.window().flags());
	if (self.on_select()) call_indirect(c, self.on_select(), {u32(direct<list_box_selected_id>(c, b))});
	if (const uint32_t parent = w.window().parent())
		call_virtual(c, parent, parent_selected, {u32(direct<list_box_selected_id>(c, b))});
	if (const uint32_t parent = w.window().parent()) update_holder(c, parent);
	if (shown) call_virtual(c, w.addr, Window::refresh);
	return 0;
}

int32_t list_box_attach(rc::Cpu& c, ListBoxBase self, uint32_t parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const ListBox box(c, self.addr - ListBox::base_at);
	const ListBoxBase b = box.base();
	const Form w = box.window();
	flags = (flags & ~(ListBox::scrolls_across | ListBox::scrolls_down)) | ListBox::always;
	w.window().flags() = flags;
	if (const int32_t drawn = static_cast<int32_t>(call_method(c, civ3_list_box_draw, box.addr))) {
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
	if (const uint32_t error = call_method(c, civ3_window_create, w.addr,
	                                       {u32(x), u32(y), u32(b.window_width()), u32(b.window_height()), 0, flags,
	                                        parent, 0, 0}))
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
	call_method(c, civ3_surface_set_font, surface.addr, {b.fonts()[0], b.fonts()[1], b.fonts()[2], 0});
	call_method(c, civ3_window_scroll_v_to, w.addr, {u32(box.top())});
	call_method(c, civ3_window_scroll_h_to, w.addr, {u32(box.top() / b.columns())});
	return 0;
}

int32_t list_box_set_up(rc::Cpu& c, ListBox self, uint32_t parent, uint32_t flags) {
	const ListBoxBase b = self.base();
	return direct<list_box_attach>(c, ListBoxBase(c, self.addr + ListBox::base_at), parent, b.x(), b.y(), flags);
}

int32_t list_box_selected(rc::Cpu&, ListBoxBase self) { return self.selected(); }

int32_t list_box_selected_id(rc::Cpu& c, ListBoxBase self) { return direct<list_box_id_at>(c, self, self.selected()); }

int32_t list_box_id_at(rc::Cpu& c, ListBoxBase self, int32_t row) {
	const NameList rows = self.rows();
	direct<name_list_seek>(c, rows, row);
	return direct<name_list_cursor_id>(c, rows);
}

gaddr<char> name_list_next_name(rc::Cpu& c, NameList self) {
	direct<name_list_next>(c, self);
	return self.cursor() ? direct<name_list_cursor_name>(c, self) : gaddr<char>(0);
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
CIV3_ADAPTER(list_box_set_up, civ3::ui::list_box_set_up);
CIV3_ADAPTER(list_box_selected, civ3::ui::list_box_selected);
CIV3_ADAPTER(list_box_selected_id, civ3::ui::list_box_selected_id);
CIV3_ADAPTER(list_box_id_at, civ3::ui::list_box_id_at);
CIV3_ADAPTER(name_list_next_name, civ3::ui::name_list_next_name);
CIV3_ADAPTER(name_list_find_id, civ3::ui::name_list_find_id);
