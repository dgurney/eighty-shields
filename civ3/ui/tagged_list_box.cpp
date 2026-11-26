// The list box that keeps a value of each row (civ3/include/civ3/ui/list_box.h,
// TaggedListBox): the city screen's lists and the Civilopedia's sections'
// derive from it. Its life, its rows' values and its slots that are not its
// list box's own (those that are, its form's thunks to the list box's
// methods, are in civ3/ui/city_form_life.cpp with the city lists').

#include "civ3/crt/runtime.h"
#include "civ3/engine/native/form.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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
	set_vtordisp(form, civ3::bytes_of(form) - civ3::bytes_of(self.fixed_form()));
	set_vtordisp(part, civ3::bytes_of(part) - civ3::bytes_of(self.fixed_part()));
}

} // namespace

TaggedListBox tagged_list_box_construct(rc::Cpu& c, TaggedListBox self, uint32_t most_derived) {
	if (most_derived) {
		self.box().vbtable() = CIV3_VTABLE(tagged_list_box_vbtable);
		civ3::direct<civ3::engine::form_construct>(c, self.fixed_form());
		direct<list_part_construct>(c, self.fixed_part());
	}
	direct<list_box_construct>(c, self.box(), 0);
	install(self);
	self.parent() = nullptr;
	self.values() = nullptr;
	self.count() = 0;
	self.capacity() = 0;
	return self;
}

void tagged_list_box_destruct(rc::Cpu& c, Form form) {
	const TaggedListBox self = TaggedListBox::from_form(form);
	install(self);
	direct<tagged_list_box_clear_values>(c, self);
	civ3::direct<civ3::ui::list_box_destruct>(c, self.box().standalone_form());
}

void tagged_list_box_clear_values(rc::Cpu& c, TaggedListBox self) {
	if (self.values()) direct<crt::operator_delete>(c, self.values().get());
	self.values() = nullptr;
}

void tagged_list_box_set_up(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent) {
	self.parent() = parent.as<CityForm>();
	self.capacity() = capacity;
	if (!self.values()) self.values() = direct<crt::operator_new>(c, u32(capacity) * 4).as<uint32_t>();
	self.count() = 0;
	direct<list_box_clear>(c, self.box());
	civ3::direct<civ3::ui::list_part_set_bounds_rect>(c, self.box().base(),
		civ3::UiRect(c, rect.as<civ3::UiRect>()), 0);
}

void tagged_list_box_add(rc::Cpu& c, TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag) {
	if (self.capacity() <= self.count()) return;
	Bytes(c, self.values().get()).at<uint32_t>(4 * u32(self.count())) = value;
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
civ3::TaggedListBox delete_from(rc::Cpu& c, Form form, uint32_t flags) {
	const civ3::TaggedListBox self = civ3::TaggedListBox::from_form(form);
	civ3::direct<civ3::ui::tagged_list_box_destruct>(c, form);
	civ3::direct<civ3::ui::list_part_destruct>(c, self.fixed_part());
	civ3::direct<civ3::engine::form_destruct>(c, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.ptr());
	return self;
}

} // namespace

civ3::TaggedListBox civ3::ui::tagged_list_box_form_delete(rc::Cpu& c, Form self, uint32_t flags) {
	return delete_from(c, Form::of_vtordisp(c, self), flags);
}
CIV3_ADAPTER(tagged_list_box_form_delete, civ3::ui::tagged_list_box_form_delete);

civ3::TaggedListBox civ3::ui::tagged_list_box_surface_delete(rc::Cpu& c, civ3::Surface self, uint32_t flags) {
	const Form form = Form::from_surface(self);
	return delete_from(c, Form::of_vtordisp(c, form), flags);
}
CIV3_ADAPTER(tagged_list_box_surface_delete, civ3::ui::tagged_list_box_surface_delete);

civ3::TaggedListBox civ3::ui::tagged_list_box_part_delete(rc::Cpu& c, civ3::ListBoxBase self, uint32_t flags) {
	const civ3::Form form = TaggedListBox::from_part(self.adjusted_this()).fixed_form();
	return delete_from(c, form, flags);
}
CIV3_ADAPTER(tagged_list_box_part_delete, civ3::ui::tagged_list_box_part_delete);

uint32_t civ3::ui::tagged_list_box_slot_84(rc::Cpu& c, Form self, uint32_t x, uint32_t y) {
	const Form box_form = TaggedListBox::from_form(self.adjusted_this()).box().standalone_form();
	return direct<list_box_notice_78>(c, box_form, x, y);
}
CIV3_ADAPTER(tagged_list_box_slot_84, civ3::ui::tagged_list_box_slot_84);
