// The popup's choices' (civ3/ui/popup_choices_parts.cpp) destructors: of
// their members, of the whole and their deleting destructors from the
// form (at 0x20c), its surface and the list part (at 0x784).

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/radio_list.h"

CIV3_HAND_WRITTEN(text_field_form_destruct);
CIV3_HAND_WRITTEN(choice_grid_destruct);
CIV3_HAND_WRITTEN(check_box_form_part_destruct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(operator_delete);

namespace {

using civ3::Form;
using rc::Cpu;

uint32_t rd(const Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }

// The choices from their form, and the form from its list part and its
// surface: back past the vtordisp before each.
constexpr uint32_t form_at = 0x20c, part_from_form = 0x578;
uint32_t from_form(const Cpu& c) { return c.ecx - rd(c, c.ecx - 4); }

// The choices' destructor (popup_choices_destruct): its members', then its
// virtual bases' (the list part's and the form's).
void destruct_choices(Cpu& c, uint32_t self) {
	civ3::call_method(c, civ3_popup_choices_destruct_members, self + form_at);
	civ3::direct<civ3::ui::list_part_destruct>(c, civ3::ListBoxBase(c, self + 0x784));
	civ3::call_method(c, civ3_form_destruct, self + form_at);
}

// The deleting destructor (0x00426d00), from the form: the choices less
// their form.
uint32_t delete_choices(Cpu& c, uint32_t form, uint32_t flags) {
	const uint32_t self = form - form_at;
	destruct_choices(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

void set_vbase(Cpu& c, uint32_t vbptr, uint32_t k, uint32_t extra, uint32_t value) {
	rc::wr32(c.mem, vbptr + rd(c, rd(c, vbptr) + 4 * k) + extra, value);
}

} // namespace

// The members' destructor, `this` the choices' form: the class's vtables
// and its virtual bases' with their vtordisps, then the text field's, the
// picture grid's, the check box's, the radio list's (its vtables and its
// reset inlined) and the list box's. Its first call, of the empty function
// that the linker folded with debug_trace, is left out.
CIV3_THISCALL(popup_choices_destruct_members, 0) {
	const uint32_t self = c.ecx - form_at, vbptr = self + 4;
	rc::wr32(c.mem, self, civ3::globals::popup_choices_vtable);
	set_vbase(c, vbptr, 1, 0, civ3::globals::popup_choices_form_vtable);
	set_vbase(c, vbptr, 1, Form::surface_at, civ3::globals::popup_choices_surface_vtable);
	set_vbase(c, vbptr, 2, 0, civ3::globals::popup_choices_part_vtable);
	set_vbase(c, vbptr, 1, static_cast<uint32_t>(-4), rd(c, rd(c, vbptr) + 4) - 0x208);
	set_vbase(c, vbptr, 2, static_cast<uint32_t>(-4), rd(c, rd(c, vbptr) + 8) - 0x780);
	civ3::call_method(c, civ3_text_field_form_destruct, self + 0x208);
	civ3::call_method(c, civ3_choice_grid_destruct, self + 0x180);
	civ3::call_method(c, civ3_check_box_form_part_destruct, self + 0xa4);
	civ3::ui::radio_list_destruct(c, Form(c, self + 0x60 + civ3::RadioList::form_at));
	return civ3::call_method(c, civ3_list_box_destruct, self + 0x64);
}

CIV3_THISCALL(popup_choices_destruct, 0) {
	destruct_choices(c, c.ecx);
	return c.eax;
}

// The deleting destructors: from the form (slot 0), from its surface,
// back past its vtordisp and the surface's place, and from the list part,
// back past its vtordisp and its place after the form.
CIV3_THISCALL(popup_choices_delete, 1) { return delete_choices(c, from_form(c), A(0)); }
CIV3_THISCALL(popup_choices_surface_delete, 1) {
	return delete_choices(c, c.ecx - rd(c, c.ecx - Form::surface_at - 4) - Form::surface_at, A(0));
}
CIV3_THISCALL(popup_choices_part_delete, 1) { return delete_choices(c, from_form(c) - part_from_form, A(0)); }
