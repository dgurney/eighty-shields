// The list box that keeps a value of each row (civ3/include/civ3/ui/list_box.h,
// TaggedListBox): the city screen's lists and the Civilopedia's sections'
// derive from it. Its life, its rows' values and its slots that are not its
// list box's own (those that are, its form's thunks to the list box's
// methods, are in civ3/ui/city_form_life.cpp with the city lists').

#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/guest/override.h"
#include "civ3/raw.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"

namespace civ3::ui {

namespace {


// The class's vtables put in through its vbtable, and its virtual bases'
// vtordisps (the dword before each) set to where the vbtable places them
// past where this class would.
void install(TaggedListBox self) {
	const ListBox box = self.box();
	box.vtable() = CIV3_VTABLE(tagged_list_box_vtable);
	const Form form = box.window();
	form.window().vtable() = CIV3_VTABLE(tagged_list_box_form_vtable);
	form.surface().vtable() = CIV3_VTABLE(tagged_list_box_surface_vtable);
	const ListBoxBase part = box.base();
	part.vtable() = CIV3_VTABLE(tagged_list_box_part_vtable);
	set_vtordisp(form, static_cast<uint32_t>(civ3::raw_bytes(form.ptr()) - civ3::raw_bytes(self.fixed_form().ptr())));
	set_vtordisp(part, static_cast<uint32_t>(civ3::raw_bytes(part.ptr()) - civ3::raw_bytes(self.fixed_part().ptr())));
}

} // namespace

TaggedListBox tagged_list_box_construct(TaggedListBox self, uint32_t most_derived) {
	if (most_derived) {
		self.box().vbtable() = CIV3_VTABLE(tagged_list_box_vbtable);
		civ3::engine::form_construct(self.fixed_form());
		list_part_construct(self.fixed_part());
	}
	list_box_construct(self.box(), 0);
	install(self);
	self.parent() = nullptr;
	self.values() = nullptr;
	self.count() = 0;
	self.capacity() = 0;
	return self;
}

void tagged_list_box_destruct(Form form) {
	const TaggedListBox self = TaggedListBox::from_form(form);
	install(self);
	tagged_list_box_clear_values(self);
	civ3::ui::list_box_destruct(self.box().standalone_form());
}

void tagged_list_box_clear_values(TaggedListBox self) {
	if (self.values()) crt::operator_delete(self.values().get());
	self.values() = nullptr;
}

void tagged_list_box_set_up(TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent) {
	self.parent() = parent.as<CityForm>();
	self.capacity() = capacity;
	if (!self.values()) self.values() = crt::operator_new(static_cast<uint32_t>(capacity) * 4).as<uint32_t>();
	self.count() = 0;
	list_box_clear(self.box());
	civ3::ui::list_part_set_bounds_rect(self.box().base(), civ3::UiRect(rect.as<civ3::UiRect>()), 0);
}

void tagged_list_box_add(TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag) {
	if (self.capacity() <= self.count()) return;
	self.values()[static_cast<uint32_t>(self.count())] = value;
	++self.count();
	list_box_add(self.box(), text, id, 1u);
	// The row added, which the rows' cursor is on.
	const NameList rows = self.box().base().rows();
	(rows.first() ? rows.current() : NameItem(0)).unknown_8() = tag;
}

} // namespace civ3::ui

// Its deleting destructor (0x00427270, which nothing calls but its thunks)
// from its form's vtable (0x00427260), its surface's (0x004272c0) and its
// list part's (0x004272e0), each through the form's vtordisp; and its
// form's slot 0x84 (0x004272b0), the list box's notice of a press.
namespace {

using civ3::Form;

// The body the thunks jump to, entered at the form: destroyed with its list
// part and its form, and freed where `flags` has 1. Its `this`.
civ3::TaggedListBox delete_from(Form form, uint32_t flags) {
	const civ3::TaggedListBox self = civ3::TaggedListBox::from_form(form);
	civ3::ui::tagged_list_box_destruct(form);
	civ3::ui::list_part_destruct(self.fixed_part());
	civ3::engine::form_destruct(form);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}

} // namespace

civ3::TaggedListBox civ3::ui::tagged_list_box_form_delete(Form self, uint32_t flags) {
	return delete_from(Form::of_vtordisp(self), flags);
}
civ3::TaggedListBox civ3::ui::tagged_list_box_surface_delete(civ3::Surface self, uint32_t flags) {
	const Form form = Form::from_surface(self);
	return delete_from(Form::of_vtordisp(form), flags);
}
civ3::TaggedListBox civ3::ui::tagged_list_box_part_delete(civ3::ListBoxBase self, uint32_t flags) {
	const civ3::Form form = TaggedListBox::from_part(self.adjusted_this()).fixed_form();
	return delete_from(form, flags);
}
uint32_t civ3::ui::tagged_list_box_slot_84(Form self, uint32_t x, uint32_t y) {
	const Form box_form = TaggedListBox::from_form(self.adjusted_this()).box().standalone_form();
	return list_box_notice_78(box_form, x, y);
}
