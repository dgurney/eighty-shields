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

int32_t seek_id(ListBoxBase* self, int32_t id) {
	NameList* rows = &self->rows;
	if (rows->first) {
		rows->rewind();
		for (int32_t i = 0; i < rows->count; ++i) {
			if (rows->at_cursor()->id == id) break;
			rows->index += 1;
			rows->cursor = rows->at_cursor()->next;
		}
	}
	return rows->index;
}

void update_holder(Window* parent) {
	SoundProxy* hook = parent->event_hooks[32];
	if (hook) hook->play();
}

void scroll_to(ListBoxBase* b, Form* w, int32_t top) {
	if (b->columns > 1) engine::window_scroll_h_to(w, top);
	else engine::window_scroll_v_to(w, top);
}

void scroll_ranges(ListBoxBase* b, Form* w, uint32_t flags) {
	const int32_t count = b->rows.count;
	if (flags & ListBox::scrolls_down) {
		engine::window_scroll_v_range(w, 0, count - 1);
		engine::window_scroll_v_page(w, b->column_rows - 1);
	} else if (flags & ListBox::scrolls_across) {
		engine::window_scroll_h_range(w, 0, civ3::checked_div(count, b->column_rows, "list_box_scroll_ranges") - 1);
		engine::window_scroll_h_page(w, b->columns);
	}
}

} // namespace

ListBox* list_box_construct(ListBox* self, uint32_t most_derived) {
	// Where it is the most derived class: its class, through which its
	// virtual bases are found, its virtual bases, then its class again over
	// them. A derived class's constructor makes them and its own.
	if (most_derived) {
		new (self) ListBox;
		engine::form_construct(self);
		list_part_construct(self);
		new (self) ListBox;
	}
	ListBoxLook* look = &the_list_box_look();
	ListBoxSettings* settings = &the_list_box_settings();
	self->mouse_x = -1;
	self->mouse_y = -1;
	self->frame = 0;
	self->unknown_0c = 0;
	self->selecting = 0;
	self->unknown_18 = look->selected_text;
	self->row_color = look->selected_fill;
	self->unknown_20 = settings->selected_tint_percent;
	self->unknown_44 = settings->hover_sound;
	self->top = 0;
	self->shown = 0;
	self->lines = 0;
	self->unknown_38 = look->frame_light;
	self->unknown_3c = settings->frame_dark;
	self->row_draw = 0;
	self->unknown_40 = look->frame_width;
	self->draw_entire_row = 0;
	self->draw_row_background = 0;
	self->on_select = 0;
	self->on_chosen = nullptr;
	self->base()->unknown_b8 = 1;
	self->layout = 0;
	self->look = 0;
	return self;
}

void list_box_destruct(Form* form) {
	ListBox* box = ListBox::from_form(form);
	box->clear();
}

} // namespace civ3::ui

int32_t civ3::ListBox::add(const char* text, int32_t id, uint32_t single) {
	ListBox* self = this;
	if (!text) return 3;
	ListBoxBase* b = self->base();
	Surface* surface = self->window();
	engine::surface_set_font(surface, static_cast<DrawingFont*>(b->fonts[0]), static_cast<DrawingFont*>(b->fonts[1]), static_cast<DrawingFont*>(b->fonts[2]), nullptr);
	const int32_t width = static_cast<int32_t>(static_cast<uint32_t>(b->width) - static_cast<uint32_t>(scroll_bar_width()) -
	                                           static_cast<uint32_t>(b->text_indent));
	if (width > 0) engine::surface_wrap(surface, text, width, nullptr, nullptr);
	int32_t lines = width ? static_cast<int32_t>(surface->lines) : 1;
	self->lines = self->lines + lines;
	if (single & 0xff) lines = 1;
	return b->rows.add_named(text, id, 0, static_cast<uint32_t>(lines));
}

int32_t civ3::ListBox::find(const char* text) {
	ListBox* self = this;
	NameList* rows = &self->base()->rows;
	if (!rows->count || !text) return -1;
	const int32_t at = rows->index;
	int32_t found = -1;
	for (int32_t k = 0; k < rows->count; ++k) {
		if (!strcasecmp((rows->next_name()), text)) {
			found = rows->index;
			break;
		}
	}
	rows->seek(at);
	return found;
}

void civ3::ListBox::clear() {
	ListBox* self = this;
	ListBoxBase* b = self->base();
	engine::form_reset(self->window());
	ui::list_part_reset(b);
	self->mouse_x = -1;
	self->mouse_y = -1;
	self->unknown_0c = 0;
	self->selecting = 0;
	self->top = 0;
	self->shown = 0;
	self->lines = 0;
	ListBoxLook* look = &the_list_box_look();
	ListBoxSettings* settings = &the_list_box_settings();
	self->unknown_38 = look->frame_light;
	self->unknown_3c = settings->frame_dark;
	self->unknown_40 = look->frame_width;
	self->unknown_18 = look->selected_text;
	self->row_color = look->selected_fill;
	self->unknown_20 = settings->selected_tint_percent;
	self->unknown_44 = settings->hover_sound;
	b->unknown_b8 = 1;
	self->row_draw = 0;
	self->draw_entire_row = 0;
	self->draw_row_background = 0;
	self->on_select = 0;
	self->on_chosen = nullptr;
	self->layout = 0;
}

void civ3::ListBox::select(int32_t id) {
	ListBox* self = this;
	NameList* rows = &self->base()->rows;
	self->select_row(rows->find_id(id) ? rows->index : -1, 1);
}

void civ3::ListBox::select_row(int32_t row, int32_t notify) {
	ListBox* self = this;
	ListBoxBase* b = self->base();
	Form* w = self->window();
	if (row == b->selected && !self->selecting) return;
	b->selected = row;
	if (row >= 0) {
		bool moved = false;
		while (b->selected < self->top) {
			self->top = self->top - b->step();
			if (self->top < 0) self->top = 0;
			moved = true;
		}
		if (b->rows.count <= self->shown) {
			self->top = 0;
		} else {
			while (b->selected >= self->top + self->shown) {
				self->top = self->top + b->step();
				moved = true;
			}
		}
		if (moved && b->rows.count > self->shown) ui::scroll_to(b, w, self->top);
		if (const auto on_select(self->on_select); on_select)
			on_select(ui::list_box_selected_id(b));
		if (notify && w->parent) {
			const int32_t id = ui::list_box_id_at(b, row);
			w->parent->list_selection(id);
			const uint32_t notice = list_box_notice();
			const int32_t chosen = ui::list_box_id_at(b, row);
			w->parent->list_selection_notice(chosen, notice);
			ui::update_holder(w->parent);
		}
	}
	static_cast<Window*>(w)->refresh();
}

int32_t civ3::ListBox::refresh_list() {
	ListBox* self = this;
	ListBoxBase* b = self->base();
	Form* w = self->window();
	const uint32_t shown = engine::window_shown(static_cast<Window*>(w));
	// Side effect: moves the rows cursor to the selected row.
	ui::list_box_selected_id(b);
	const int32_t layout = self->layout;
	const int32_t selected = b->selected;
	self->draw_list();
	if (layout != self->layout) {
		if (const int32_t error = self->set_up(w->parent, w->flags))
			return error;
		self->select_row(selected == -1 ? -1 : 0, 1);
		// The original lets go of the mouse capture (ReleaseCapture) here,
		// which the game never takes.
		if (shown) ui::window_open(w, 0u);
	} else {
		self->select_row(selected, 1);
	}
	ui::scroll_ranges(b, w, w->flags);
	if (const auto on_select(self->on_select); on_select)
		on_select(ui::list_box_selected_id(b));
	if (Window* parent = static_cast<Window*>(w->parent))
		parent->list_selection(ui::list_box_selected_id(b));
	if (Form* parent = w->parent) ui::update_holder(parent);
	if (shown) static_cast<Window*>(w)->refresh();
	return 0;
}

namespace civ3::ui {

int32_t list_box_attach(ListBoxBase* self, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	ListBox* box = ListBox::from_part(self);
	ListBoxBase* b = box->base();
	Form* w = box->window();
	flags = (flags & ~(ListBox::scrolls_across | ListBox::scrolls_down)) | ListBox::always;
	w->flags = flags;
	if (const int32_t drawn = box->draw_list()) {
		if (drawn != 7) return drawn;
		b->window_width = b->width;
		b->window_height = b->height;
		b->columns = 1;
		b->column_rows = 1;
	}
	b->x = x;
	b->y = y;
	if (box->lines > box->shown) flags |= b->columns > 1 ? ListBox::scrolls_across : ListBox::scrolls_down;
	if (!(parent->flags & ListBox::parent_flag)) flags |= ListBox::flag_100000;
	if (flags & ListBox::flag_40) flags |= ListBox::flag_800;
	if (const uint32_t error = engine::window_create(w, x, y, b->window_width, b->window_height, nullptr, flags, parent, nullptr, nullptr))
		return static_cast<int32_t>(error);
	scroll_ranges(b, w, flags);
	if (!b->rows.count) {
		box->top = 0;
	} else {
		while (b->selected >= box->top + box->shown) box->top = box->top + b->step();
	}
	if (box->lines > box->shown) scroll_to(b, w, box->top);
	Surface* surface = w;
	for (uint32_t k = 0; k < 3; ++k) {
		surface->text_colors[k] = b->text_colors[k];
		surface->shadow_colors[k] = b->shadow_colors[k];
		surface->shadow_dx[k] = b->shadow_dx[k];
		surface->shadow_dy[k] = b->shadow_dy[k];
	}
	engine::surface_set_font(surface, static_cast<DrawingFont*>(b->fonts[0]), static_cast<DrawingFont*>(b->fonts[1]), static_cast<DrawingFont*>(b->fonts[2]), nullptr);
	engine::window_scroll_v_to(static_cast<Window*>(w), box->top);
	engine::window_scroll_h_to(w, civ3::checked_div(box->top, b->columns, "list_box_attach"));
	return 0;
}

} // namespace civ3::ui

int32_t civ3::ListBox::set_up(Window* parent, uint32_t flags) {
	ListBox* self = this;
	ListBoxBase* b = self->base();
	return ui::list_box_attach(self->base(), parent, b->x, b->y, flags);
}

namespace civ3::ui {

int32_t list_box_selected(ListBoxBase* self) { return self->selected; }

int32_t list_box_selected_id(ListBoxBase* self) { return list_box_id_at(self, self->selected); }

int32_t list_box_id_at(ListBoxBase* self, int32_t row) {
	NameList* rows = &self->rows;
	rows->seek(row);
	return rows->cursor_id();
}

void list_part_select_id(ListBoxBase* self, int32_t id) {
	self->selected = seek_id(self, id);
}

int32_t list_part_find_id(ListBoxBase* self, int32_t id) {
	return seek_id(self, id);
}

uint32_t list_part_set_fonts(ListBoxBase* self, DrawingFont* main, DrawingFont* selected, DrawingFont* alternate) {
	if (!main) return 3;
	if (main->jgl_font) self->fonts[0] = main;
	self->fonts[1] = selected;
	self->fonts[2] = alternate;
	return 0;
}

void list_set_normal_text_style(ListBoxBase* self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self->text_colors[0] = color;
	self->shadow_colors[0] = shadow;
	self->shadow_dx[0] = dx;
	self->shadow_dy[0] = dy;
}

void list_set_selected_text_style(ListBoxBase* self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self->text_colors[1] = color;
	self->shadow_colors[1] = shadow;
	self->shadow_dx[1] = dx;
	self->shadow_dy[1] = dy;
}

void list_set_alternate_text_style(ListBoxBase* self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self->text_colors[2] = color;
	self->shadow_colors[2] = shadow;
	self->shadow_dx[2] = dx;
	self->shadow_dy[2] = dy;
}

uint32_t control_set_default_fonts(DrawingFont* main, DrawingFont* selected, DrawingFont* alternate) {
	if (!main) return 3;
	if (main->jgl_font) list_font_defaults()[0] = main;
	list_font_defaults()[1] = selected;
	list_font_defaults()[2] = alternate;
	return 0;
}

void list_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy, int32_t style) {
	if (style < 0 || style > 3) style = 0;
	ListPartImageDefaults& image = list_image_defaults();
	if (style < 3) {
		image.colors[style] = color;
		image.shadows[style] = shadow;
		image.dx[style] = dx;
		image.dy[style] = dy;
		return;
	}
	// Style 3 is one past each three-entry array: the original writes the
	// next array's first entry, and past dy the flags.
	image.shadows[0] = color;
	image.dx[0] = shadow;
	image.dy[0] = dx;
	image.flags = static_cast<uint32_t>(dy);
}

} // namespace civ3::ui

char* civ3::NameList::next_name() {
	NameList* self = this;
	self->next();
	return self->cursor ? self->cursor_name() : static_cast<char*>(nullptr);
}

int32_t civ3::NameList::find_id(int32_t id) {
	NameList* self = this;
	if (!self->first) return 0;
	const int32_t count = self->count;
	self->index = 0;
	self->cursor = self->first;
	for (int32_t k = 0; k < count; ++k) {
		if (self->at_cursor()->id == id) return 1;
		self->index += 1;
		self->cursor = self->at_cursor()->next;
	}
	return 0;
}

