// The list box that keeps a value of each row (civ3/include/civ3/ui/list_box.h,
// TaggedListBox): the city screen's lists and the Civilopedia's sections'
// derive from it. Its life, its rows' values and its slots that are not its
// list box's own (those that are, its form's thunks to the list box's
// methods, are in civ3/ui/city_form_life.cpp with the city lists').

#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/exe_names.h"
#include "civ3/raw.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"

// Its constructor (0x00423500): its virtual bases (its form and its list
// part) where it is the most derived class, the list box's own fields, its
// vtables, and no rows' values or parent.
civ3::TaggedListBox::TaggedListBox() {
	parent = nullptr;
	values = nullptr;
	count = 0;
	capacity = 0;
}

// Its destructor (0x004235e0), entered at its form: its vtables put back,
// its rows' values freed, then the list box's destructor.
civ3::TaggedListBox::~TaggedListBox() { clear_values(); }

void civ3::TaggedListBox::clear_values() {
	TaggedListBox* self = this;
	if (self->values) crt::operator_delete(self->values);
	self->values = nullptr;
}

void civ3::TaggedListBox::set_up(void* rect, int32_t capacity, void* parent) {
	TaggedListBox* self = this;
	self->parent = static_cast<CityForm*>(parent);
	self->capacity = capacity;
	if (!self->values) self->values = static_cast<uint32_t*>(crt::operator_new(static_cast<uint32_t>(capacity) * 4));
	self->count = 0;
	self->box()->clear();
	civ3::ui::list_part_set_bounds_rect(self->box()->base(), static_cast<civ3::UiRect*>(rect), 0);
}

void civ3::TaggedListBox::add(const char* text, int32_t id, uint32_t value, uint32_t tag) {
	TaggedListBox* self = this;
	if (self->capacity <= self->count) return;
	self->values[self->count] = value;
	++self->count;
	self->box()->add(text, id, 1u);
	// The row added, which the rows' cursor is on.
	NameList* rows = &self->box()->base()->rows;
	(rows->first ? rows->current() : nullptr)->unknown_8 = tag;
}

// Its deleting destructor (0x00427270, which nothing calls but its thunks)
// from its form's vtable (0x00427260), its surface's (0x004272c0) and its
// list part's (0x004272e0), each through the form's vtordisp; and its
// form's slot 0x84 (0x004272b0), the list box's notice of a press.
namespace {

using civ3::Form;

// The body the thunks jump to, entered at the form: destroyed with its list
// part and its form, and freed where `flags` has 1. Its `this`.
civ3::TaggedListBox* delete_from(Form* form, uint32_t flags) {
	civ3::TaggedListBox* self = static_cast<civ3::TaggedListBox*>(form);
	self->~TaggedListBox();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}

} // namespace

civ3::TaggedListBox* civ3::ui::tagged_list_box_form_delete(Form* self, uint32_t flags) {
	return delete_from(self, flags);
}
civ3::TaggedListBox* civ3::ui::tagged_list_box_surface_delete(civ3::Surface* self, uint32_t flags) {
	Form* form = Form::from_surface(self);
	return delete_from(form, flags);
}
civ3::TaggedListBox* civ3::ui::tagged_list_box_part_delete(civ3::ListBoxBase* self, uint32_t flags) {
	civ3::Form* form = static_cast<TaggedListBox*>(self)->fixed_form();
	return delete_from(form, flags);
}
uint32_t civ3::ui::tagged_list_box_slot_84(Form* self, uint32_t x, uint32_t y) {
	Form* box_form = static_cast<TaggedListBox*>(self)->box()->window();
	return list_box_notice_78(box_form, x, y);
}
