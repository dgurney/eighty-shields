#include "civ3/engine/window.h"
#include "civ3/exe_names.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/state.h"
#include "civ3/raw.h"
namespace civ3::ui {

namespace {

void reset_fields(CheckBox* self) {
	self->cursor_row = 0;
	self->on_change = nullptr;
	self->on_choose = nullptr;
	for (uint32_t k = 0; k < 3; ++k) self->images[k] = check_box_marks()[k];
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

} // namespace civ3::ui

// 0x0061de30, after its virtual bases where it is the most derived class.
civ3::CheckBox::CheckBox() {
	ui::reset_fields(this);
	base()->unknown_f8 = 0;
}

// 0x0061df10, before its virtual bases' destructors where it is the most
// derived class (0x0052e3e0).
civ3::CheckBox::~CheckBox() { reset_control(); }

void civ3::CheckBox::reset_control() {
	CheckBox* self = this;
	ui::reset_fields(self);
	civ3::ui::list_part_reset(self->base());
	self->window()->Form::reset_form();
}

int32_t civ3::CheckBox::set_text(const char* text, int32_t id, uint32_t checked) {
	CheckBox* self = this;
	if (!text) return 3;
	ListBoxBase* base = self->base();
	mark(static_cast<uint32_t>(base->rows.count), checked);
	NameList* rows = &base->rows;
	rows->name = reinterpret_cast<int8_t*>(const_cast<char*>(text));
	rows->unknown_20 = 0;
	rows->tag = 0;
	return rows->add(id) ? 4 : 0;
}

void civ3::CheckBox::toggle_id(int32_t id) {
	mark_id(id, marked_id(id) ? 0u : 1u);
}

void civ3::CheckBox::mark_id(int32_t id, uint32_t on) {
	CheckBox* self = this;
	mark(ui::seek(self, id), on);
}

uint32_t civ3::CheckBox::marked_id(int32_t id) {
	CheckBox* self = this;
	return marked(ui::seek(self, id));
}

void civ3::CheckBox::toggle(uint32_t row) {
	mark(row, marked(row) ? 0u : 1u);
}

void civ3::CheckBox::mark(uint32_t row, uint32_t on) {
	CheckBox* self = this;
	ListBoxBase* base = self->base();
	const uint32_t mask = static_cast<uint32_t>(base->selected);
	base->selected = static_cast<int32_t>(on ? mask | civ3::bit(row) : mask & ~civ3::bit(row));
}

uint32_t civ3::CheckBox::marked(uint32_t row) {
	CheckBox* self = this;
	return static_cast<uint32_t>(self->base()->selected) & civ3::bit(row);
}

void civ3::CheckBox::set_checked(uint32_t mask) {
	CheckBox* self = this;
	self->base()->selected = static_cast<int32_t>(mask);
	static_cast<::civ3::Window*>(self->window())->refresh();
}


