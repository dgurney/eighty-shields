#include "civ3/crt/runtime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/text.h"
#include "civ3/guest/global.h"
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
	self->caret = static_cast<int32_t>(std::strlen((reinterpret_cast<char*>(self->text))));
	self->refresh();
}

void style(Surface* surface, ListBoxBase* part) {
	engine::surface_set_style0(surface, static_cast<uint32_t>(part->text_colors[0]), static_cast<uint32_t>(part->shadow_colors[0]), static_cast<uint32_t>(part->shadow_dx[0]), static_cast<uint32_t>(part->shadow_dy[0]));
	engine::surface_set_style_braces(surface, static_cast<uint32_t>(part->text_colors[1]), static_cast<uint32_t>(part->shadow_colors[1]), static_cast<uint32_t>(part->shadow_dx[1]), static_cast<uint32_t>(part->shadow_dy[1]));
	engine::surface_set_style_brackets(surface, static_cast<uint32_t>(part->text_colors[2]), static_cast<uint32_t>(part->shadow_colors[2]), static_cast<uint32_t>(part->shadow_dx[2]), static_cast<uint32_t>(part->shadow_dy[2]));
	engine::surface_set_font(surface, static_cast<DrawingFont*>(part->fonts[0]), static_cast<DrawingFont*>(part->fonts[1]), static_cast<DrawingFont*>(part->fonts[2]), nullptr);
}

void seek_last(NameList* list) {
	const int32_t n = list->count;
	if (n < 0) return;
	list->cursor = list->first;
	if (n < 1) return;
	list->cursor = list->at_cursor()->prev;
	list->index = n - 1;
}

const char* next_name(NameList* list) {
	NameNode* first = list->first;
	list->advance();
	if (!list->cursor) return nullptr;
	return reinterpret_cast<const char*>((first ? list->current()->name : static_cast<NameItem*>(nullptr)->name));
}

} // namespace

} // namespace civ3::ui

void civ3::TextField::set_text(int8_t* text) {
	TextField* self = this;
	if (!self->text) return;
	self->first_shown = 0;
	char* const buffer = (reinterpret_cast<char*>(self->text));
	buffer[0] = 0;
	if (char* const s = (reinterpret_cast<char*>(text)); s) {
		// Truncates the caller's string in place to fit, matching the original.
		for (size_t n = std::strlen(s); n && n > self->length; n = std::strlen(s))
			s[static_cast<uint32_t>(n) - 1] = 0;
		cstr::copy(buffer, s);
	}
	ui::caret_to_end(self);
}

void civ3::TextField::caret_to_end() {
	TextField* self = this;
	ui::caret_to_end(self);
}

int8_t* civ3::TextField::get_text() {
	TextField* self = this;
	return static_cast<int8_t*>(self->text);
}

namespace civ3::ui {

Window* control_list_current(ControlList* self) {
	return self->first ? self->cursor->control : nullptr;
}

int32_t control_list_has(ControlList* self, TextField* control) {
	if (!self->first) return 0;
	self->index = 0;
	self->cursor = self->first;
	for (int32_t k = 0; k < self->count; ++k) {
		if (static_cast<ControlNode*>(self->cursor)->control == static_cast<Window*>(control)) return 1;
		self->index += 1;
		self->cursor = static_cast<ControlNode*>(self->cursor)->next;
	}
	return 0;
}

void surface_set_markup(Surface* self, uint32_t markup) { self->markup = markup; }

// 0x0061f460
TextFieldGroup* text_field_group_construct(TextFieldGroup* self, uint32_t most_derived) {
	// Where it is the most derived class: its class, through which its
	// virtual bases are found, its virtual bases, then its class again over
	// them. A derived class's constructor makes them and its own.
	if (most_derived) {
		new (self) TextFieldGroup;
		engine::form_construct(self->fixed_form());
		list_part_construct(self->fixed_part());
		new (self) TextFieldGroup;
	}
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		self->fields[k] = nullptr;
		self->labels[k] = nullptr;
		self->limits[k] = default_limit;
	}
	self->unknown_84 = default_group_state();
	return self;
}

} // namespace civ3::ui

void civ3::TextFieldGroup::reset_fields() {
	TextFieldGroup* self = this;
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) {
		if (TextField* field = self->fields[k]; field) {
			field->delete_instance(1u);
			self->fields[k] = nullptr;
			self->limits[k] = ui::default_limit;
		}
		if (const char* const label = self->labels[k]) {
			crt::free(reinterpret_cast<void*>(const_cast<char*>(label)));
			self->labels[k] = nullptr;
		}
	}
	self->unknown_84 = ui::default_group_state();
	ui::list_part_reset(self->part());
}

namespace civ3::ui {

void text_field_group_destruct(Form* form) {
	TextFieldGroup* self = TextFieldGroup::from_form(form);
	self->reset_fields();
}

} // namespace civ3::ui

uint32_t civ3::TextFieldGroup::add(const char* name, const char* label, uint32_t limit) {
	TextFieldGroup* self = this;
	NameList* list = &self->part()->rows;
	const uint32_t n = static_cast<uint32_t>(list->count);
	if (n == TextFieldGroup::count) return 1;
	if (label) {
		if (const char* const old = self->labels[static_cast<int32_t>(n)]) crt::free(reinterpret_cast<void*>(const_cast<char*>(old)));
		const uint32_t size = static_cast<uint32_t>(std::strlen(label)) + 1;
		void* const copy = crt::malloc(size);
		self->labels[static_cast<int32_t>(n)] = static_cast<const char*>(copy);
		if (!copy) return 4;
		(static_cast<char*>(copy))[0] = 0;
		copy_forward(raw_bytes(copy), raw_bytes(label), static_cast<uint32_t>(std::strlen(label)) + 1);
	}
	list->name = reinterpret_cast<int8_t*>(const_cast<char*>(name));
	list->unknown_20 = 0;
	list->tag = 0;
	if (list->add(static_cast<int32_t>(n))) return 4;
	self->limits[static_cast<int32_t>(n)] = limit;
	return 0;
}

// 0x0061fc60
uint32_t civ3::TextFieldGroup::layout() {
	TextFieldGroup* self = this;
	ListBoxBase* part = self->part();
	NameList* list = &part->rows;
	if (!list->count) return 7;
	Surface* surface = self->form();
	ui::style(surface, part);
	part->column_rows = list->count < part->most_column_rows ? list->count : part->most_column_rows;
	ui::seek_last(list);
	self->widest_name = 0;
	self->widest_label = 0;
	const int32_t n = list->count;
	for (int32_t k = 0; k < n; ++k) {
		const char* const name = ui::next_name(list);
		const int32_t width = static_cast<int32_t>(engine::surface_text_width(surface, name));
		if (width > self->widest_name) self->widest_name = width;
		const char* const label = self->labels[k];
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

namespace civ3::ui {

// 0x0061f610
uint32_t text_field_group_make(ListBoxBase* base, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	TextFieldGroup* self = TextFieldGroup::from_part(base);
	self->layout();
	ListBoxBase* part = self->part();
	Form* form = self->form();
	part->x = x;
	part->y = y;
	if (!(parent->flags & 0x1000)) flags |= 0x100000;
	if (const uint32_t error = engine::window_create(form, static_cast<int32_t>(static_cast<uint32_t>(x)), static_cast<int32_t>(static_cast<uint32_t>(y)), static_cast<int32_t>(static_cast<uint32_t>(part->window_width)), static_cast<int32_t>(static_cast<uint32_t>(part->window_height)), nullptr, flags, parent, nullptr, nullptr))
		return error;
	style(form, part);
	const int32_t name_width = self->widest_name, gap = part->gap;
	const int32_t left0 = part->text_indent + 2 * gap + name_width, right0 = part->text_indent + part->column_width;
	const int32_t top0 = gap >> 1, bottom0 = part->row_height - gap + (gap >> 1);
	uint32_t k = 0;
	for (int32_t r = 0; r < part->columns; ++r) {
		const int32_t across = part->column_width * r;
		const int32_t left = left0 + across, right = right0 + across;
		int32_t top = top0, bottom = bottom0;
		for (int32_t col = 0; col < part->column_rows; ++col, ++k) {
			if (TextField* old = self->fields[static_cast<int32_t>(k)]; old) old->delete_instance(1u);
			TextField* field = static_cast<TextField*>(crt::operator_new(TextField::size));
			if (field) field = text_field_construct(field);
			self->fields[static_cast<int32_t>(k)] = field;
			if (!field) return 4;
			if (const uint32_t error = field->create(static_cast<uint32_t>(left), static_cast<uint32_t>(top), right - left, static_cast<uint32_t>(bottom - top), static_cast<Window*>(form), 1))
				return error;
			if (part->flags & 0x1000) field->flags |= TextField::masked;
			Form* input = static_cast<Form*>(field);
			Surface* surface = input;
			engine::surface_set_style0(surface, static_cast<uint32_t>(part->text_colors[0]), static_cast<uint32_t>(part->shadow_colors[0]), static_cast<uint32_t>(part->shadow_dx[0]), static_cast<uint32_t>(part->shadow_dy[0]));
			engine::surface_set_font(surface, static_cast<DrawingFont*>(part->fonts[0]), static_cast<DrawingFont*>(part->fonts[1]), static_cast<DrawingFont*>(part->fonts[2]), nullptr);
			field->set_limit(self->limits[static_cast<int32_t>(k)]);
			field->set_text(reinterpret_cast<int8_t*>(const_cast<char*>(self->labels[static_cast<int32_t>(k)])));
			field->background = static_cast<int32_t>(part->background);
			field->frame_light = static_cast<int32_t>(part->frame_colors[0]);
			field->frame_dark = static_cast<int32_t>(part->frame_colors[1]);
			field->frame_width = part->unknown_b8;
			field->padding = part->margin;
			field->selection = 0;
			field->caret = static_cast<int32_t>(std::strlen((reinterpret_cast<char*>(field->text))));
			field->refresh();
			input->open(0);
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
	Form* parent = form->parent;
	if (!parent) return;
	engine::window_handling() = static_cast<Window*>(parent);
	Surface* surface = form;
	JglSurface* jgl = drawing_surface(form);
	const uint32_t h = jgl ? static_cast<uint32_t>(jgl->get_height()) : 0;
	const uint32_t w = jgl ? static_cast<uint32_t>(jgl->get_width()) : 0;
	engine::surface_copy_area(parent, surface, static_cast<uint32_t>(part->x), static_cast<uint32_t>(part->y), 0, 0, w, h);
	const int32_t left0 = part->text_indent + part->margin, right0 = part->column_width + left0;
	const int32_t top0 = part->gap >> 1, bottom0 = part->row_height - part->gap + top0;
	NameList* list = &part->rows;
	seek_last(list);
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	for (int32_t r = 0; r < part->columns; ++r) {
		const int32_t across = part->column_width * r;
		rect->left = left0 + across;
		rect->top = top0;
		rect->right = right0 + across;
		rect->bottom = bottom0;
		for (int32_t col = 0; col < part->column_rows; ++col) {
			if (const char* const name = next_name(list)) {
				const uint32_t length = static_cast<uint32_t>(std::strlen(name));
				engine::surface_draw_text_left_in_rect(surface, name, static_cast<Clip*>(rect), static_cast<int32_t>(length));
			}
			rect->top += part->row_height;
			rect->bottom += part->row_height;
		}
	}
}

} // namespace civ3::ui
