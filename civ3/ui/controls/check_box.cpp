#include "civ3/engine/window.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/state.h"
#include "civ3/raw.h"
namespace civ3::ui {

namespace {

void set_vtables(CheckBox* self) {
	Form* form = self->window();
	ListBoxBase* base = self->base();
	form->window.vfptr() = CIV3_VTABLE(check_box_vtable);
	form->surface.vtable = CIV3_VTABLE(check_box_surface_vtable);
	base->vtable = CIV3_VTABLE(check_box_part_vtable);
	civ3::vtordisp(form) = static_cast<int32_t>(raw_bytes(form) - raw_bytes(self->fixed_form()));
	civ3::vtordisp(base) = static_cast<int32_t>(raw_bytes(base) - raw_bytes(self->fixed_part()));
}

void reset_fields(CheckBox* self) {
	self->cursor_row() = 0;
	self->on_change() = nullptr;
	self->on_choose() = nullptr;
	for (uint32_t k = 0; k < 3; ++k) self->images()[k] = check_box_marks()[k];
}

uint32_t seek(CheckBox* self, int32_t id) {
	NameList* rows = &self->base()->rows;
	if (rows->first) {
		rows->index = 0;
		rows->cursor = rows->first;
		for (int32_t k = 0; k < rows->count; ++k) {
			if (rows->cursor->id == id) break;
			rows->index += 1;
			rows->cursor = rows->cursor->next;
		}
	}
	return static_cast<uint32_t>(rows->index);
}

} // namespace

CheckBox* check_box_construct(CheckBox* self, uint32_t most_derived) {
	if (most_derived) {
		self->vbtable() = CIV3_VTABLE(check_box_vbtable);
		engine::form_construct(self->fixed_form());
		civ3::ui::list_part_construct(self->fixed_part());
	}
	set_vtables(self);
	reset_fields(self);
	self->base()->unknown_f8 = 0;
	return self;
}

void check_box_destruct(Form* form) {
	CheckBox* self = CheckBox::from_form(form);
	set_vtables(self);
	check_box_reset(self);
}

void check_box_reset(CheckBox* self) {
	reset_fields(self);
	civ3::ui::list_part_reset(self->base());
	engine::form_reset(self->window());
}

int32_t check_box_set_text(CheckBox* self, const char* text, int32_t id, uint32_t checked) {
	if (!text) return 3;
	ListBoxBase* base = self->base();
	check_box_mark(self, static_cast<uint32_t>(base->rows.count), checked);
	NameList* rows = &base->rows;
	rows->name = civ3::cast<int8_t*>(text);
	rows->unknown_20 = 0;
	rows->tag = 0;
	return name_list_add(rows, id) ? 4 : 0;
}

void check_box_toggle_id(CheckBox* self, int32_t id) {
	check_box_mark_id(self, id, check_box_marked_id(self, id) ? 0u : 1u);
}

void check_box_mark_id(CheckBox* self, int32_t id, uint32_t on) {
	check_box_mark(self, seek(self, id), on);
}

uint32_t check_box_marked_id(CheckBox* self, int32_t id) {
	return check_box_marked(self, seek(self, id));
}

void check_box_toggle(CheckBox* self, uint32_t row) {
	check_box_mark(self, row, check_box_marked(self, row) ? 0u : 1u);
}

void check_box_mark(CheckBox* self, uint32_t row, uint32_t on) {
	ListBoxBase* base = self->base();
	const uint32_t mask = static_cast<uint32_t>(base->selected);
	base->selected = static_cast<int32_t>(on ? mask | civ3::bit(row) : mask & ~civ3::bit(row));
}

uint32_t check_box_marked(CheckBox* self, uint32_t row) {
	return static_cast<uint32_t>(self->base()->selected) & civ3::bit(row);
}

void check_box_set_checked(CheckBox* self, uint32_t mask) {
	self->base()->selected = static_cast<int32_t>(mask);
	civ3::cast<::civ3::Window*>(self->window())->refresh();
}

} // namespace civ3::ui

// 0x0052e3e0
void civ3::ui::check_box_complete_destruct(CheckBox* self) {
	check_box_destruct(&self->complete_form);
	list_part_destruct(&self->complete_list);
	engine::form_destruct(&self->complete_form);
}
