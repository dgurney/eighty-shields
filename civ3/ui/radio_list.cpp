// The radio list (constructor 0x0061c7e0), a control of rows of which the
// player picks one, the popups' choices of kind 16, and the check box's
// window making. Laid out as the check box: a vbptr at 0
// (radio_list_vbtable: the form at 0x28, the list's part at 0x5a0), its
// pictures and colours.

#include "civ3/guest/override.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/radio_list.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(list_part_construct);
CIV3_HAND_WRITTEN(list_part_reset);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(radio_list_measure);
CIV3_HAND_WRITTEN(check_box_measure);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(radio_list_paint);
CIV3_HAND_WRITTEN(radio_list_mouse_move);
CIV3_HAND_WRITTEN(radio_list_mouse_down);
CIV3_HAND_WRITTEN(radio_list_key_down);

namespace {

using civ3::ListBoxBase;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd(rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

constexpr uint32_t radio_form = 0x28, radio_base = 0x5a0;

// A control's virtual base by its vbtable at `self` (+4 the form's, +8 the
// list part's).
uint32_t vbase(rc::Cpu& c, uint32_t self, uint32_t entry) { return self + rd(c, rd(c, self) + entry); }

// The radio list's own fields from their defaults (radio_list_defaults:
// its three pictures and the fourth word at 0x20), as the constructor and
// the reset set them.
void radio_defaults(rc::Cpu& c, uint32_t self) {
	rc::wr32(c.mem, self + 0x10, 0);
	rc::wr32(c.mem, self + 0x14, 0);
	rc::wr32(c.mem, self + 0x8, rd(c, civ3::globals::radio_list_defaults + 4));
	rc::wr32(c.mem, self + 0xc, rd(c, civ3::globals::radio_list_defaults + 8));
	rc::wr32(c.mem, self + 0x4, rd(c, civ3::globals::radio_list_defaults));
}

// The making of a control's window (the radio list's and the check box's
// list part's attach): at (x, y) in `parent`, the part's size, taking the
// box's flag 0x100000 unless the parent has 0x1000, which the original
// writes to its argument's slot.
uint32_t make_window(rc::Cpu& c, uint32_t base, uint32_t form, uint32_t parent, uint32_t x, uint32_t y) {
	const ListBoxBase part(c, base);
	part.x() = static_cast<int32_t>(x);
	part.y() = static_cast<int32_t>(y);
	if (!(rd(c, parent + 0x9c) & 0x1000)) rc::wr32(c.mem, c.esp + 0x10, rd(c, c.esp + 0x10) | 0x100000);
	return civ3::call_method(c, civ3_window_create, form,
	                         {x, y, u32(part.window_width()), u32(part.window_height()), 0, rd(c, c.esp + 0x10),
	                          parent, 0, 0});
}

} // namespace

CIV3_THISCALL(radio_list_construct, 1) {
	const uint32_t self = c.ecx;
	if (A(0)) {
		rc::wr32(c.mem, self, civ3::globals::radio_list_vbtable);
		civ3::call_method(c, civ3_form_construct, self + radio_form);
		civ3::call_method(c, civ3_list_part_construct, self + radio_base);
	}
	const uint32_t form = vbase(c, self, 4), base = vbase(c, self, 8);
	rc::wr32(c.mem, form, civ3::globals::radio_list_form_vtable);
	rc::wr32(c.mem, form + civ3::Form::surface_at, civ3::globals::radio_list_surface_vtable);
	rc::wr32(c.mem, base, civ3::globals::radio_list_part_vtable);
	rc::wr32(c.mem, form - 4, form - self - radio_form);
	rc::wr32(c.mem, base - 4, base - self - radio_base);
	radio_defaults(c, self);
	rc::wr32(c.mem, self + 0x20, rd(c, civ3::globals::radio_list_defaults + 0xc));
	rc::wr32(c.mem, self + 0x18, rd(c, vbase(c, self, 8) + 0x80));
	rc::wr32(c.mem, self + 0x1c, rd(c, vbase(c, self, 8) + 0x80));
	return self;
}

// The list emptied (0x0061c8d0): its fields, the list's part's reset and
// its cursor's refresh.
CIV3_THISCALL(radio_list_reset, 0) {
	const uint32_t self = c.ecx;
	radio_defaults(c, self);
	civ3::call_method(c, civ3_list_part_reset, vbase(c, self, 8));
	return civ3::call_method(c, civ3_form_reset, vbase(c, self, 4));
}

// The list part's attach (its slot 4; 0x0061c910): the rows measured,
// then the window made. 3 without a parent, or the measure's or the
// window's error.
CIV3_THISCALL(radio_list_attach, 4) {
	const uint32_t parent = A(0);
	if (!parent) return 3;
	const uint32_t self = c.ecx - radio_base;
	if (const uint32_t error = civ3::call_method(c, civ3_radio_list_measure, self)) return error;
	return make_window(c, vbase(c, self, 8), vbase(c, self, 4), parent, A(1), A(2));
}

// The check box's list part's attach (0x0061dfc0): the rows measured, the
// window made, and its surface's text styles and fonts the list part's.
CIV3_THISCALL(check_box_attach, 4) {
	const uint32_t parent = A(0);
	if (!parent) return 3;
	const civ3::CheckBox self(c, c.ecx - civ3::CheckBox::base_at);
	civ3::call_method(c, civ3_check_box_measure, self.addr);
	if (const uint32_t error = make_window(c, self.base().addr, self.window().addr, parent, A(1), A(2))) return error;
	const ListBoxBase part = self.base();
	const uint32_t surface = self.window().addr + civ3::Form::surface_at;
	const auto style = [&](rc::HostFn fn, uint32_t k) {
		civ3::call_method(c, fn, surface,
		                  {u32(part.text_colors()[k]), u32(part.shadow_colors()[k]), u32(part.shadow_dx()[k]),
		                   u32(part.shadow_dy()[k])});
	};
	style(civ3_surface_set_style0, 0);
	style(civ3_surface_set_style_braces, 1);
	style(civ3_surface_set_style_brackets, 2);
	civ3::call_method(c, civ3_surface_set_font, surface, {part.fonts()[0], part.fonts()[1], part.fonts()[2], 0});
	return 0;
}

// The radio list's form's methods (`this` the form, the list at -0x28):
// the selected row's id to its callback (0x0061d850), the form drawn anew
// (0x0061d9c0) and the hover forgotten (0x0061dbb0).
CIV3_THISCALL(radio_list_chosen, 2) {
	const uint32_t self = c.ecx - radio_form;
	rc::wr32(c.mem, civ3::globals::window_handling, rd(c, vbase(c, self, 4) + 0x130));
	if (const uint32_t callback = rd(c, self + 0x14)) {
		const uint32_t id = u32(civ3::direct<civ3::ui::list_box_selected_id>(c, ListBoxBase(c, vbase(c, self, 8))));
		return civ3::call_indirect(c, callback, {id});
	}
	return 0;
}

CIV3_THISCALL(radio_list_refresh, 1) {
	return civ3::call_virtual(c, vbase(c, c.ecx - radio_form, 4), civ3::Window::refresh_slot);
}

CIV3_THISCALL(radio_list_forget_hover, 2) {
	const uint32_t self = c.ecx - radio_form, base = vbase(c, self, 8);
	rc::wr32(c.mem, base + 0xf4, u32(-1));
	rc::wr32(c.mem, base + 0xf8, u32(-1));
	return civ3::call_virtual(c, vbase(c, self, 4), civ3::Window::refresh_slot);
}

void civ3::ui::radio_list_destruct(rc::Cpu& c, Form form) { destruct_radio_list(c, 0, form); }

void civ3::ui::destruct_radio_list(rc::Cpu& c, uint32_t depth, Form form) {
	const uint32_t self = form.addr - radio_form;
	const uint32_t window = vbase(c, self, 4), base = vbase(c, self, 8);
	rc::wr32(c.mem, window, civ3::globals::radio_list_form_vtable);
	rc::wr32(c.mem, window + civ3::Form::surface_at, civ3::globals::radio_list_surface_vtable);
	rc::wr32(c.mem, base, civ3::globals::radio_list_part_vtable);
	rc::wr32(c.mem, window - 4, rd(c, rd(c, self) + 4) - radio_form);
	rc::wr32(c.mem, base - 4, rd(c, rd(c, self) + 8) - radio_base);
	civ3::method_at(c, depth, civ3_radio_list_reset, self);
}

CIV3_ADAPTER(radio_list_destruct, civ3::ui::radio_list_destruct);

namespace {

// The deleting destructor (0x00427120), `this` the form: the list's part,
// then its virtual bases' destructors, the list part's and the form's.
uint32_t delete_radio_list(rc::Cpu& c, uint32_t form, uint32_t flags) {
	const uint32_t self = form - radio_form;
	civ3::ui::radio_list_destruct(c, civ3::Form(c, form));
	civ3::direct<civ3::ui::list_part_destruct>(c, ListBoxBase(c, self + radio_base));
	civ3::call_method(c, civ3_form_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The thunks of the list's vtables: the form's slots, `this` less the
// vtordisp before the form; from the surface and the list part, `this`
// moved back to the form past their vtordisps and places.
uint32_t form_thunk(rc::Cpu& c) { return c.ecx - rd(c, c.ecx - 4); }
constexpr uint32_t part_from_form = radio_base - radio_form;

} // namespace

CIV3_THISCALL(radio_list_delete, 1) { return delete_radio_list(c, form_thunk(c), A(0)); }
CIV3_THISCALL(radio_list_surface_delete, 1) {
	return delete_radio_list(c, c.ecx - rd(c, c.ecx - civ3::Form::surface_at - 4) - civ3::Form::surface_at, A(0));
}
CIV3_THISCALL(radio_list_part_delete, 1) { return delete_radio_list(c, form_thunk(c) - part_from_form, A(0)); }
CIV3_THISCALL(radio_list_slot_58, 0) { return civ3::call_method(c, civ3_radio_list_paint, form_thunk(c)); }
CIV3_THISCALL(radio_list_slot_6c, 2) {
	return civ3::call_method(c, civ3_radio_list_mouse_move, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(radio_list_slot_70, 2) {
	return civ3::call_method(c, civ3_radio_list_forget_hover, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(radio_list_slot_78, 2) {
	return civ3::call_method(c, civ3_radio_list_mouse_down, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(radio_list_slot_90, 1) { return civ3::call_method(c, civ3_radio_list_key_down, form_thunk(c), {A(0)}); }
CIV3_THISCALL(radio_list_slot_98, 2) {
	return civ3::call_method(c, civ3_radio_list_chosen, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(radio_list_slot_f0, 1) { return civ3::call_method(c, civ3_radio_list_refresh, form_thunk(c), {A(0)}); }
CIV3_THISCALL(radio_list_part_attach, 4) {
	return civ3::call_method(c, civ3_radio_list_attach, form_thunk(c), {A(0), A(1), A(2), A(3)});
}
CIV3_THISCALL(radio_list_part_paint, 0) {
	return civ3::call_method(c, civ3_radio_list_paint, form_thunk(c) - part_from_form);
}
