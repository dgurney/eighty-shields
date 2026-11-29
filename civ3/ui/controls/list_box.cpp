#include "civ3/engine/drawing.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/text.h"
#include "civ3/raw.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/state.h"

#include <strings.h>

namespace civ3::ui {

namespace {

void set_vtables(ListBox box) {
	box.vtable() = CIV3_VTABLE(list_box_vtable);
	const Form form = box.window();
	const ListBoxBase part = box.base();
	form.window().vtable() = CIV3_VTABLE(list_box_form_vtable);
	form.surface().vtable() = CIV3_VTABLE(list_box_surface_vtable);
	part.vtable() = CIV3_VTABLE(list_box_part_vtable);
	civ3::set_vtordisp(form, static_cast<uint32_t>(civ3::raw_bytes(form.ptr()) - civ3::raw_bytes(box.ptr())) - ListBox::form_at);
	civ3::set_vtordisp(part, static_cast<uint32_t>(civ3::raw_bytes(part.ptr()) - civ3::raw_bytes(box.ptr())) - ListBox::base_at);
}

int32_t seek_id(ListBoxBase self, int32_t id) {
	const NameList rows = self.rows();
	if (rows.first()) {
		rows.rewind();
		for (int32_t i = 0; i < rows.count(); ++i) {
			if (rows.at_cursor().id() == id) break;
			rows.index() += 1;
			rows.cursor() = rows.at_cursor().next().get();
		}
	}
	return rows.index();
}

void update_holder(Window parent) {
	const WindowEventHook hook = *parent.event_hooks()[32];
	if (hook) hook.notify();
}

void scroll_to(ListBoxBase b, Form w, int32_t top) {
	if (b.columns() > 1) engine::window_scroll_h_to(w.window(), top);
	else engine::window_scroll_v_to(w.window(), top);
}

void scroll_ranges(ListBoxBase b, Form w, uint32_t flags) {
	const int32_t count = b.rows().count();
	if (flags & ListBox::scrolls_down) {
		engine::window_scroll_v_range(w.window(), 0, count - 1);
		engine::window_scroll_v_page(w.window(), b.column_rows() - 1);
	} else if (flags & ListBox::scrolls_across) {
		engine::window_scroll_h_range(w.window(), 0, civ3::checked_div(count, b.column_rows(), "list_box_scroll_ranges") - 1);
		engine::window_scroll_h_page(w.window(), b.columns());
	}
}

} // namespace

ListBox list_box_construct(ListBox self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(list_box_vbtable);
		engine::form_construct(self.standalone_form());
		list_part_construct(self.standalone_part());
	}
	set_vtables(self);
	const ListBoxLook look = the_list_box_look();
	const ListBoxSettings settings = the_list_box_settings();
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.frame() = 0;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.unknown_18() = look.selected_text().get();
	self.row_color() = look.selected_fill().get();
	self.unknown_20() = settings.selected_tint_percent().get();
	self.unknown_44() = settings.hover_sound().get();
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	self.unknown_38() = look.frame_light().get();
	self.unknown_3c() = settings.frame_dark().get();
	self.row_draw() = 0;
	self.unknown_40() = look.frame_width().get();
	self.draw_entire_row() = 0;
	self.draw_row_background() = 0;
	self.on_select() = 0;
	self.on_chosen() = nullptr;
	self.base().unknown_b8() = 1;
	self.layout() = 0;
	self.look() = 0;
	return self;
}

void list_box_destruct(Form form) {
	const ListBox box = ListBox::from_form(form);
	set_vtables(box);
	list_box_clear(box);
}

int32_t list_box_add(ListBox self, gaddr<const char> text, int32_t id, uint32_t single) {
	if (!text) return 3;
	const ListBoxBase b = self.base();
	const Surface surface = self.window().surface();
	engine::surface_set_font(surface, DrawingFont(b.fonts()[0]), DrawingFont(b.fonts()[1]), DrawingFont(b.fonts()[2]), DrawingFont(0));
	const int32_t width = static_cast<int32_t>(static_cast<uint32_t>(b.width()) - static_cast<uint32_t>(scroll_bar_width()) -
	                                           static_cast<uint32_t>(b.text_indent()));
	if (width > 0) engine::surface_wrap(surface, text, width, nullptr, nullptr);
	int32_t lines = width ? static_cast<int32_t>(surface.lines().get()) : 1;
	self.lines() = self.lines() + lines;
	if (single & 0xff) lines = 1;
	return name_list_add_named(b.rows(), text, id, 0, static_cast<uint32_t>(lines));
}

int32_t list_box_find(ListBox self, gaddr<const char> text) {
	const NameList rows = self.base().rows();
	if (!rows.count() || !text) return -1;
	const int32_t at = rows.index();
	int32_t found = -1;
	for (int32_t k = 0; k < rows.count(); ++k) {
		if (!strcasecmp(civ3::chars(name_list_next_name(rows)), civ3::chars(text))) {
			found = rows.index();
			break;
		}
	}
	name_list_seek(rows, at);
	return found;
}

void list_box_clear(ListBox self) {
	const ListBoxBase b = self.base();
	engine::form_reset(self.window());
	list_part_reset(b);
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	const ListBoxLook look = the_list_box_look();
	const ListBoxSettings settings = the_list_box_settings();
	self.unknown_38() = look.frame_light().get();
	self.unknown_3c() = settings.frame_dark().get();
	self.unknown_40() = look.frame_width().get();
	self.unknown_18() = look.selected_text().get();
	self.row_color() = look.selected_fill().get();
	self.unknown_20() = settings.selected_tint_percent().get();
	self.unknown_44() = settings.hover_sound().get();
	b.unknown_b8() = 1;
	self.row_draw() = 0;
	self.draw_entire_row() = 0;
	self.draw_row_background() = 0;
	self.on_select() = 0;
	self.on_chosen() = nullptr;
	self.layout() = 0;
}

void list_box_select(ListBox self, int32_t id) {
	const NameList rows = self.base().rows();
	list_box_select_row(self, name_list_find_id(rows, id) ? rows.index() : -1, 1);
}

void list_box_select_row(ListBox self, int32_t row, int32_t notify) {
	const ListBoxBase b = self.base();
	const Form w = self.window();
	if (row == b.selected() && !self.selecting()) return;
	b.selected() = row;
	if (row >= 0) {
		bool moved = false;
		while (b.selected() < self.top()) {
			self.top() = self.top() - b.step();
			if (self.top() < 0) self.top() = 0;
			moved = true;
		}
		if (b.rows().count() <= self.shown()) {
			self.top() = 0;
		} else {
			while (b.selected() >= self.top() + self.shown()) {
				self.top() = self.top() + b.step();
				moved = true;
			}
		}
		if (moved && b.rows().count() > self.shown()) scroll_to(b, w, self.top());
		if (const Code<void(int32_t)> on_select(self.on_select()); on_select)
			on_select(list_box_selected_id(b));
		if (notify && w.window().parent()) {
			const int32_t id = list_box_id_at(b, row);
			w.window().parent()->window().list_selection(id);
			const uint32_t notice = list_box_notice();
			const int32_t chosen = list_box_id_at(b, row);
			w.window().parent()->window().list_selection_notice(chosen, notice);
			update_holder(w.window().parent()->window());
		}
	}
	w.as<Window>().refresh();
}

int32_t list_box_refresh(ListBox self) {
	const ListBoxBase b = self.base();
	const Form w = self.window();
	const uint32_t shown = engine::window_shown(w.as<Window>());
	// Side effect: moves the rows cursor to the selected row.
	list_box_selected_id(b);
	const int32_t layout = self.layout();
	const int32_t selected = b.selected();
	list_box_draw(self);
	if (layout != self.layout()) {
		if (const int32_t error = list_box_set_up(self, w.window().parent()->window(), w.window().flags()))
			return error;
		list_box_select_row(self, selected == -1 ? -1 : 0, 1);
		// The original lets go of the mouse capture (ReleaseCapture) here,
		// which the game never takes.
		if (shown) window_open(w.window(), 0u);
	} else {
		list_box_select_row(self, selected, 1);
	}
	scroll_ranges(b, w, w.window().flags());
	if (const Code<void(int32_t)> on_select(self.on_select()); on_select)
		on_select(list_box_selected_id(b));
	if (const Window parent = w.window().parent()->as<Window>())
		parent.list_selection(list_box_selected_id(b));
	if (const Form parent = *w.window().parent()) update_holder(parent.window());
	if (shown) w.as<Window>().refresh();
	return 0;
}

int32_t list_box_attach(ListBoxBase self, Window parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const ListBox box = ListBox::from_part(self);
	const ListBoxBase b = box.base();
	const Form w = box.window();
	flags = (flags & ~(ListBox::scrolls_across | ListBox::scrolls_down)) | ListBox::always;
	w.window().flags() = flags;
	if (const int32_t drawn = list_box_draw(box)) {
		if (drawn != 7) return drawn;
		b.window_width() = b.width();
		b.window_height() = b.height();
		b.columns() = 1;
		b.column_rows() = 1;
	}
	b.x() = x;
	b.y() = y;
	if (box.lines() > box.shown()) flags |= b.columns() > 1 ? ListBox::scrolls_across : ListBox::scrolls_down;
	if (!(parent.flags() & ListBox::parent_flag)) flags |= ListBox::flag_100000;
	if (flags & ListBox::flag_40) flags |= ListBox::flag_800;
	if (const uint32_t error = engine::window_create(w, x, y, b.window_width(), b.window_height(), nullptr, flags, parent, Window(0), engine::WindowFrameMetrics(0)))
		return static_cast<int32_t>(error);
	scroll_ranges(b, w, flags);
	if (!b.rows().count()) {
		box.top() = 0;
	} else {
		while (b.selected() >= box.top() + box.shown()) box.top() = box.top() + b.step();
	}
	if (box.lines() > box.shown()) scroll_to(b, w, box.top());
	const Surface surface = w.surface();
	for (uint32_t k = 0; k < 3; ++k) {
		surface.text_colors()[k] = b.text_colors()[k].get();
		surface.shadow_colors()[k] = b.shadow_colors()[k].get();
		surface.shadow_dx()[k] = b.shadow_dx()[k].get();
		surface.shadow_dy()[k] = b.shadow_dy()[k].get();
	}
	engine::surface_set_font(surface, DrawingFont(b.fonts()[0]), DrawingFont(b.fonts()[1]), DrawingFont(b.fonts()[2]), DrawingFont(0));
	engine::window_scroll_v_to(w.as<Window>(), box.top());
	engine::window_scroll_h_to(w.window(), civ3::checked_div(box.top(), b.columns(), "list_box_attach"));
	return 0;
}

int32_t list_box_set_up(ListBox self, Window parent, uint32_t flags) {
	const ListBoxBase b = self.base();
	return list_box_attach(self.standalone_part(), parent, b.x(), b.y(), flags);
}

int32_t list_box_selected(ListBoxBase self) { return self.selected(); }

int32_t list_box_selected_id(ListBoxBase self) { return list_box_id_at(self, self.selected()); }

int32_t list_box_id_at(ListBoxBase self, int32_t row) {
	const NameList rows = self.rows();
	name_list_seek(rows, row);
	return name_list_cursor_id(rows);
}

void list_part_select_id(ListBoxBase self, int32_t id) {
	self.selected() = seek_id(self, id);
}

int32_t list_part_find_id(ListBoxBase self, int32_t id) {
	return seek_id(self, id);
}

uint32_t list_part_set_fonts(ListBoxBase self, DrawingFont main, DrawingFont selected, DrawingFont alternate) {
	if (!main) return 3;
	if (main.jgl_font()) self.fonts()[0] = main;
	self.fonts()[1] = selected;
	self.fonts()[2] = alternate;
	return 0;
}

void list_set_normal_text_style(ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[0] = color;
	self.shadow_colors()[0] = shadow;
	self.shadow_dx()[0] = dx;
	self.shadow_dy()[0] = dy;
}

void list_set_selected_text_style(ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[1] = color;
	self.shadow_colors()[1] = shadow;
	self.shadow_dx()[1] = dx;
	self.shadow_dy()[1] = dy;
}

void list_set_alternate_text_style(ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[2] = color;
	self.shadow_colors()[2] = shadow;
	self.shadow_dx()[2] = dx;
	self.shadow_dy()[2] = dy;
}

uint32_t control_set_default_fonts(DrawingFont main, gaddr<DrawingFont> selected, gaddr<DrawingFont> alternate) {
	if (!main) return 3;
	if (main.jgl_font()) list_font_defaults()[0] = main;
	list_font_defaults()[1] = selected;
	list_font_defaults()[2] = alternate;
	return 0;
}

void list_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy, int32_t style) {
	if (style < 0 || style > 3) style = 0;
	// Style 3 intentionally spills into the following three-entry array, matching the original.
	const uint32_t index = static_cast<uint32_t>(style);
	const Array<Field<int32_t>, 13> values = list_color_defaults();
	values[index] = color;
	values[3 + index] = shadow;
	values[6 + index] = dx;
	values[9 + index] = dy;
}

gaddr<char> name_list_next_name(NameList self) {
	name_list_next(self);
	return self.cursor() ? name_list_cursor_name(self) : gaddr<char>(nullptr);
}

int32_t name_list_find_id(NameList self, int32_t id) {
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
