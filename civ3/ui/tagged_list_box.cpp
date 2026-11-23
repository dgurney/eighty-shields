// The list box that keeps a value of each row (civ3/include/civ3/ui/list_box.h,
// TaggedListBox): the city screen's lists and the Civilopedia's sections'
// derive from it. Its life, its rows' values and its slots that are not its
// list box's own (those that are, its form's thunks to the list box's
// methods, are in civ3/ui/city_form_life.cpp with the city lists').

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(list_box_construct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(list_part_set_bounds_rect);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The class's vtables put in through its vbtable, and its virtual bases'
// vtordisps (the dword before each) set to where the vbtable places them
// past where this class would.
void install(TaggedListBox self) {
	const ListBox box = self.box();
	box.vtable() = globals::tagged_list_box_vtable;
	const Form form = box.window();
	form.window().vtable() = globals::tagged_list_box_form_vtable;
	form.surface().vtable() = globals::tagged_list_box_surface_vtable;
	const ListBoxBase part = box.base();
	part.vtable() = globals::tagged_list_box_part_vtable;
	const auto entry = [&](uint32_t k) { return rc::rd32(self.mem, box.vbtable() + k); };
	Field<uint32_t>(self.mem, form.addr - 4) = entry(4) - TaggedListBox::form_at + 4;
	Field<uint32_t>(self.mem, part.addr - 4) = entry(8) - TaggedListBox::part_at + 4;
}

} // namespace

TaggedListBox tagged_list_box_construct(rc::Cpu& c, TaggedListBox self, uint32_t most_derived) {
	if (most_derived) {
		self.box().vbtable() = globals::tagged_list_box_vbtable;
		call_method(c, civ3_form_construct, self.addr + TaggedListBox::form_at);
		direct<list_part_construct>(c, ListBoxBase(c, self.addr + TaggedListBox::part_at));
	}
	call_method(c, civ3_list_box_construct, self.addr, {0});
	install(self);
	self.parent() = 0;
	self.values() = 0;
	self.count() = 0;
	self.capacity() = 0;
	return self;
}

void tagged_list_box_destruct(rc::Cpu& c, Form form) {
	const TaggedListBox self(c, form.addr - TaggedListBox::form_at);
	install(self);
	direct<tagged_list_box_clear_values>(c, self);
	call_method(c, civ3_list_box_destruct, self.addr + ListBox::form_at);
}

void tagged_list_box_clear_values(rc::Cpu& c, TaggedListBox self) {
	if (self.values()) direct<crt::operator_delete>(c, gaddr<void>(self.values()));
	self.values() = 0;
}

void tagged_list_box_set_up(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent) {
	self.parent() = parent.addr;
	self.capacity() = capacity;
	if (!self.values()) self.values() = direct<crt::operator_new>(c, u32(capacity) * 4).addr;
	self.count() = 0;
	direct<list_box_clear>(c, self.box());
	call_method(c, civ3_list_part_set_bounds_rect, self.box().base().addr, {rect.addr, 0});
}

void tagged_list_box_add(rc::Cpu& c, TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag) {
	if (self.capacity() <= self.count()) return;
	rc::wr32(c.mem, self.values() + 4 * u32(self.count()), value);
	++self.count();
	direct<list_box_add>(c, self.box(), text, id, 1u);
	// The row added, which the rows' cursor is on.
	const NameList rows = self.box().base().rows();
	(rows.first() ? rows.current() : NameItem(c, 0)).unknown_8() = tag;
}

} // namespace civ3::ui

CIV3_ADAPTER(tagged_list_box_construct, civ3::ui::tagged_list_box_construct);
CIV3_ADAPTER(tagged_list_box_destruct, civ3::ui::tagged_list_box_destruct);
CIV3_ADAPTER(tagged_list_box_clear_values, civ3::ui::tagged_list_box_clear_values);
CIV3_ADAPTER(tagged_list_box_set_up, civ3::ui::tagged_list_box_set_up);
CIV3_ADAPTER(tagged_list_box_add, civ3::ui::tagged_list_box_add);

// Its deleting destructor (0x00427270, which nothing calls but its thunks)
// from its form's vtable (0x00427260), its surface's (0x004272c0) and its
// list part's (0x004272e0), each through the form's vtordisp; and its
// form's slot 0x84 (0x004272b0), the list box's notice of a press.
namespace {

using civ3::Form;

// The body the thunks jump to, entered at the form: destroyed with its list
// part and its form, and freed where `flags` has 1. Its `this`.
uint32_t delete_from(rc::Cpu& c, uint32_t form, uint32_t flags) {
	const civ3::TaggedListBox self(c, form - civ3::TaggedListBox::form_at);
	civ3::direct<civ3::ui::tagged_list_box_destruct>(c, Form(c, form));
	civ3::direct<civ3::ui::list_part_destruct>(c, civ3::ListBoxBase(c, self.addr + civ3::TaggedListBox::part_at));
	civ3::call_method(c, civ3_form_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self.addr;
}

} // namespace

CIV3_THISCALL(tagged_list_box_form_delete, 1) { return delete_from(c, Form::of_vtordisp(c, c.ecx).addr, A(0)); }
CIV3_THISCALL(tagged_list_box_surface_delete, 1) {
	const uint32_t form = c.ecx - Form::surface_at;
	return delete_from(c, form - rc::rd32(c.mem, form - 4), A(0));
}
CIV3_THISCALL(tagged_list_box_part_delete, 1) {
	const uint32_t form = Form::of_vtordisp(c, c.ecx).addr - (civ3::TaggedListBox::part_at - civ3::TaggedListBox::form_at);
	return delete_from(c, form, A(0));
}
CIV3_THISCALL(tagged_list_box_slot_84, 2) {
	const uint32_t box_form = Form::of_vtordisp(c, c.ecx).addr - (civ3::TaggedListBox::form_at - civ3::ListBox::form_at);
	return civ3::direct<civ3::ui::list_box_notice_78>(c, Form(c, box_form), A(0), A(1));
}
