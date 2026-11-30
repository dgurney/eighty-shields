#include "civ3/crt/runtime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/text.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/control_node.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/text_field.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/raw.h"

#include <climits>
#include <cstring>

namespace civ3::ui {

namespace {

constexpr uint32_t default_limit = 10;
CIV3_GLOBAL(default_group_state, text_field_group_default_84, uint32_t);

void caret_to_end(TextField* self) {
	self->selection = 0;
	self->caret = static_cast<int32_t>(std::strlen(chars(self->text.as<char>())));
	self->redraw_field();
}

void set_vtables(TextFieldGroup* self) {
	Form* form = self->form();
	ListBoxBase* part = self->part();
	form->window.vtable = CIV3_VTABLE(text_field_group_form_vtable);
	form->surface.vtable = CIV3_VTABLE(text_field_group_surface_vtable);
	part->vtable = CIV3_VTABLE(text_field_group_part_vtable);
	civ3::vtordisp(form) = static_cast<int32_t>(civ3::raw_bytes(form) - civ3::raw_bytes(self->fixed_form()));
	civ3::vtordisp(part) = static_cast<int32_t>(civ3::raw_bytes(part) - civ3::raw_bytes(self->fixed_part()));
}

void style(Surface* surface, ListBoxBase* part) {
	engine::surface_set_style0(surface, static_cast<uint32_t>(part->text_colors[0]), static_cast<uint32_t>(part->shadow_colors[0]), static_cast<uint32_t>(part->shadow_dx[0]), static_cast<uint32_t>(part->shadow_dy[0]));
	engine::surface_set_style_braces(surface, static_cast<uint32_t>(part->text_colors[1]), static_cast<uint32_t>(part->shadow_colors[1]), static_cast<uint32_t>(part->shadow_dx[1]), static_cast<uint32_t>(part->shadow_dy[1]));
	engine::surface_set_style_brackets(surface, static_cast<uint32_t>(part->text_colors[2]), static_cast<uint32_t>(part->shadow_colors[2]), static_cast<uint32_t>(part->shadow_dx[2]), static_cast<uint32_t>(part->shadow_dy[2]));
	engine::surface_set_font(surface, civ3::cast<DrawingFont*>(part->fonts[0]), civ3::cast<DrawingFont*>(part->fonts[1]), civ3::cast<DrawingFont*>(part->fonts[2]), nullptr);
}

void seek_last(NameList* list) {
	const int32_t n = list->count;
	if (n < 0) return;
	list->cursor = list->first;
	if (n < 1) return;
	list->cursor = list->at_cursor()->prev;
	list->index = n - 1;
}

gaddr<const char> next_name(NameList* list) {
	NameNode* first = list->first;
	list->advance();
	if (!list->cursor) return nullptr;
	return (first ? list->current()->name : static_cast<NameItem*>(nullptr)->name).as<const char>();
}

} // namespace

void text_field_set_text(TextField* self, gaddr<int8_t> text) {
	if (!self->text) return;
	self->first_shown = 0;
	char* const buffer = chars(self->text.as<char>());
	buffer[0] = 0;
	if (char* const s = chars(text.as<char>()); s) {
		// Truncates the caller's string in place to fit, matching the original.
		for (size_t n = std::strlen(s); n && n > self->length; n = std::strlen(s))
			s[static_cast<uint32_t>(n) - 1] = 0;
		cstr::copy(buffer, s);
	}
	caret_to_end(self);
}

void text_field_caret_to_end(TextField* self) { caret_to_end(self); }

gaddr<int8_t> text_field_text(TextField* self) { return gaddr<int8_t>(self->text); }

Window* control_list_current(ControlList* self) {
	return self->first ? self->cursor->control : nullptr;
}

int32_t control_list_has(ControlList* self, TextField* control) {
	if (!self->first) return 0;
	self->index = 0;
	self->cursor = self->first;
	for (int32_t k = 0; k < self->count; ++k) {
		if (civ3::cast<ControlNode*>(self->cursor)->control == civ3::cast<Window*>(control)) return 1;
		self->index += 1;
		self->cursor = civ3::cast<ControlNode*>(self->cursor)->next;
	}
	return 0;
}

void surface_set_markup(Surface* self, uint32_t markup) { self->markup = markup; }

// 0x0061f460
TextFieldGroup* text_field_group_construct(TextFieldGroup* self, uint32_t most_derived) {
	if (most_derived) {
		self->vbtable = CIV3_VTABLE(text_field_group_vbtable);
		engine::form_construct(self->fixed_form());
		list_part_construct(self->fixed_part());
	}
	set_vtables(self);
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		self->fields[k] = nullptr;
		self->labels[k] = nullptr;
		self->limits[k] = default_limit;
	}
	self->unknown_84 = default_group_state();
	return self;
}

void text_field_group_reset(TextFieldGroup* self) {
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		if (TextField* field = &*self->fields[k]; field) {
			field->delete_with(1u);
			self->fields[k] = nullptr;
			self->limits[k] = default_limit;
		}
		if (const gaddr<const char> label = self->labels[k]) {
			crt::free(label.as<void>());
			self->labels[k] = nullptr;
		}
	}
	self->unknown_84 = default_group_state();
	list_part_reset(self->part());
}

void text_field_group_destruct(Form* form) {
	TextFieldGroup* self = TextFieldGroup::from_form(form);
	set_vtables(self);
	text_field_group_reset(self);
}

uint32_t text_field_group_add(TextFieldGroup* self, gaddr<const char> name, gaddr<const char> label, uint32_t limit) {
	NameList* list = &self->part()->rows;
	const uint32_t n = static_cast<uint32_t>(list->count);
	if (n == TextFieldGroup::count) return 1;
	if (label) {
		if (const gaddr<const char> old = self->labels[static_cast<int32_t>(n)]) crt::free(old.as<void>());
		const uint32_t size = static_cast<uint32_t>(std::strlen(chars(label))) + 1;
		const gaddr<void> copy = crt::malloc(size);
		self->labels[static_cast<int32_t>(n)] = copy.as<const char>();
		if (!copy) return 4;
		chars(copy.as<char>())[0] = 0;
		copy_forward(raw_bytes(copy), raw_bytes(label), static_cast<uint32_t>(std::strlen(chars(label))) + 1);
	}
	list->name = name.as<int8_t>();
	list->unknown_20 = 0;
	list->tag = 0;
	if (name_list_add(list, static_cast<int32_t>(n))) return 4;
	self->limits[static_cast<int32_t>(n)] = limit;
	return 0;
}

// 0x0061fc60
uint32_t text_field_group_layout(TextFieldGroup* self) {
	ListBoxBase* part = self->part();
	NameList* list = &part->rows;
	if (!list->count) return 7;
	Surface* surface = &self->form()->surface;
	style(surface, part);
	part->column_rows = list->count < part->most_column_rows ? list->count : part->most_column_rows;
	seek_last(list);
	self->widest_name = 0;
	self->widest_label = 0;
	const int32_t n = list->count;
	for (int32_t k = 0; k < n; ++k) {
		const gaddr<const char> name = next_name(list);
		const int32_t width = static_cast<int32_t>(engine::surface_text_width(surface, name));
		if (width > self->widest_name) self->widest_name = width;
		const gaddr<const char> label = self->labels[k];
		const int32_t lw = static_cast<int32_t>(engine::surface_text_width(surface, label));
		if (lw > self->widest_label) self->widest_label = lw + 2 * part->margin;
	}
	const int32_t widest = self->widest_label;
	self->widest_label = widest > 10 ? widest : 10;
	part->column_width = part->text_indent + 2 * (part->gap + part->margin) + self->widest_label + self->widest_name;
	part->row_height = static_cast<int32_t>(engine::surface_line_height(surface)) + part->gap;
	if ((part->flags & 2) && part->width) {
		part->window_width = part->width;
		part->columns = civ3::checked_div(part->width, part->column_width, "text_field_layout");
	} else {
		const int32_t cells = part->column_width * part->column_count;
		part->window_width = part->width > cells ? part->width : cells;
		part->column_width = civ3::checked_div(part->window_width, part->column_count, "text_field_layout");
		part->columns = part->column_count;
	}
	if ((part->flags & 1) && part->height) {
		part->window_height = part->height;
		part->column_rows = civ3::checked_div(part->height, part->row_height, "text_field_layout");
		return 0;
	}
	part->window_height = part->row_height * part->column_rows + part->gap;
	return 0;
}

// 0x0061f610
uint32_t text_field_group_make(ListBoxBase* base, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	TextFieldGroup* self = TextFieldGroup::from_part(base);
	text_field_group_layout(self);
	ListBoxBase* part = self->part();
	Form* form = self->form();
	part->x = x;
	part->y = y;
	if (!(parent->flags & 0x1000)) flags |= 0x100000;
	if (const uint32_t error = engine::window_create(form, static_cast<int32_t>(static_cast<uint32_t>(x)), static_cast<int32_t>(static_cast<uint32_t>(y)), static_cast<int32_t>(static_cast<uint32_t>(part->window_width)), static_cast<int32_t>(static_cast<uint32_t>(part->window_height)), nullptr, flags, parent, nullptr, nullptr))
		return error;
	style(&form->surface, part);
	const int32_t name_width = self->widest_name, gap = part->gap;
	const int32_t left0 = part->text_indent + 2 * gap + name_width, right0 = part->text_indent + part->column_width;
	const int32_t top0 = gap >> 1, bottom0 = part->row_height - gap + (gap >> 1);
	uint32_t k = 0;
	for (int32_t r = 0; r < part->columns; ++r) {
		const int32_t across = part->column_width * r;
		const int32_t left = left0 + across, right = right0 + across;
		int32_t top = top0, bottom = bottom0;
		for (int32_t col = 0; col < part->column_rows; ++col, ++k) {
			if (TextField* old = &*self->fields[static_cast<int32_t>(k)]; old) old->delete_with(1u);
			TextField* field = civ3::cast<TextField*>(crt::operator_new(TextField::size));
			if (field) field = text_field_construct(field);
			self->fields[static_cast<int32_t>(k)] = field;
			if (!field) return 4;
			if (const uint32_t error = text_field_create(field, static_cast<uint32_t>(left), static_cast<uint32_t>(top), right - left, static_cast<uint32_t>(bottom - top), civ3::cast<Window*>(form), 1))
				return error;
			if (part->flags & 0x1000) field->flags |= TextField::masked;
			Form* input = civ3::cast<Form*>(field);
			Surface* surface = &input->surface;
			engine::surface_set_style0(surface, static_cast<uint32_t>(part->text_colors[0]), static_cast<uint32_t>(part->shadow_colors[0]), static_cast<uint32_t>(part->shadow_dx[0]), static_cast<uint32_t>(part->shadow_dy[0]));
			engine::surface_set_font(surface, civ3::cast<DrawingFont*>(part->fonts[0]), civ3::cast<DrawingFont*>(part->fonts[1]), civ3::cast<DrawingFont*>(part->fonts[2]), nullptr);
			text_field_set_limit(field, self->limits[static_cast<int32_t>(k)]);
			text_field_set_text(field, self->labels[static_cast<int32_t>(k)].as<int8_t>());
			field->background = static_cast<int32_t>(part->background);
			field->frame_light = static_cast<int32_t>(part->frame_colors[0]);
			field->frame_dark = static_cast<int32_t>(part->frame_colors[1]);
			field->frame_width = part->unknown_b8;
			field->padding = part->margin;
			field->selection = 0;
			field->caret = static_cast<int32_t>(std::strlen(chars(field->text.as<char>())));
			field->redraw_field();
			input->window.open(0);
			top += part->row_height;
			bottom += part->row_height;
		}
	}
	return 0;
}

// 0x0061ff50
void text_field_group_paint(Form* entry) {
	TextFieldGroup* self = TextFieldGroup::from_form(entry);
	Form* form = self->form();
	ListBoxBase* part = self->part();
	Form* parent = &*form->window.parent;
	if (!parent) return;
	engine::window_handling() = civ3::cast<Window*>(parent);
	Surface* surface = &form->surface;
	JglSurface* jgl = drawing_surface(&form->surface);
	const uint32_t h = jgl ? static_cast<uint32_t>(jgl->height()) : 0;
	const uint32_t w = jgl ? static_cast<uint32_t>(jgl->width()) : 0;
	engine::surface_copy_area(&parent->surface, surface, static_cast<uint32_t>(part->x), static_cast<uint32_t>(part->y), 0, 0, w, h);
	const int32_t left0 = part->text_indent + part->margin, right0 = part->column_width + left0;
	const int32_t top0 = part->gap >> 1, bottom0 = part->row_height - part->gap + top0;
	NameList* list = &part->rows;
	seek_last(list);
	UiRect rect_storage{};
	UiRect* rect = civ3::local_view<UiRect>(rect_storage);
	for (int32_t r = 0; r < part->columns; ++r) {
		const int32_t across = part->column_width * r;
		rect->left = left0 + across;
		rect->top = top0;
		rect->right = right0 + across;
		rect->bottom = bottom0;
		for (int32_t col = 0; col < part->column_rows; ++col) {
			if (const gaddr<const char> name = next_name(list)) {
				const uint32_t length = static_cast<uint32_t>(std::strlen(chars(name)));
				engine::surface_draw_text_left_in_rect(surface, name, civ3::cast<Clip*>(rect), static_cast<int32_t>(length));
			}
			rect->top += part->row_height;
			rect->bottom += part->row_height;
		}
	}
}

} // namespace civ3::ui
