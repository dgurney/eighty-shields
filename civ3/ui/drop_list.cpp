// The picker's drop list (docs/re/engine-controls.md, "The picker's drop
// list"): a list box (civ3/include/civ3/ui/list_box.h) with a vtable of its
// own at 0, the list box's vbptr at 4 and its virtual bases 4 bytes further
// on than a list box's: the form at 0x68, the list's part at 0x5e0. Its
// vtables' thunks move `this` from the form (less the vtordisp before it)
// to the list box's own `this` for its form's methods, 4 bytes below the
// form; its own methods take the form. Here are those thunks, its form's
// destructor and its deleting destructors.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"

CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(popup_14cc_destruct);
CIV3_HAND_WRITTEN(engine_noop_argument);
CIV3_HAND_WRITTEN(list_box_attach);
CIV3_HAND_WRITTEN(list_box_chosen);
CIV3_HAND_WRITTEN(list_box_scroll);
CIV3_HAND_WRITTEN(list_box_form_slot_e8);
CIV3_HAND_WRITTEN(list_box_notice_98);
CIV3_HAND_WRITTEN(list_box_notice_78);
CIV3_HAND_WRITTEN(list_box_forget_hover);
CIV3_HAND_WRITTEN(list_box_wheel);
CIV3_HAND_WRITTEN(control_parent_slot_24);
CIV3_HAND_WRITTEN(control_parent_slot_20);
CIV3_RECOMPILED(popup_1bec_destruct);
CIV3_RECOMPILED(list_box_paint);
CIV3_RECOMPILED(list_box_mouse_down);
CIV3_RECOMPILED(list_box_key_down);
CIV3_RECOMPILED(list_box_mouse_move);

namespace {

using civ3::Form;
using civ3::Window;

// Where its parts are: the form, and the list's part.
constexpr uint32_t form_at = 0x68, part_at = 0x5e0;
// The picker it shows the choices of (its +0x60), below the form.
constexpr uint32_t picker_below = 8;

uint32_t form_thunk(rc::Cpu& c) { return c.ecx - rc::rd32(c.mem, c.ecx - 4); }
// The list box's `this` for its form's methods, from the form.
uint32_t box_this(rc::Cpu& c) { return form_thunk(c) - 4; }

// The form's destructor (0x00621fb0): its vtables and the vtordisps
// before its virtual bases, its picker (below the form) none, then the list
// box's destructor.
void form_destruct(rc::Cpu& c, uint32_t form) {
	const uint32_t self = form - form_at, vbptr = self + 4, vbtable = rc::rd32(c.mem, vbptr);
	const uint32_t form_offset = rc::rd32(c.mem, vbtable + 4), part_offset = rc::rd32(c.mem, vbtable + 8);
	rc::wr32(c.mem, self, civ3::globals::drop_list_vtable);
	rc::wr32(c.mem, vbptr + form_offset, civ3::globals::drop_list_form_vtable);
	rc::wr32(c.mem, vbptr + form_offset + Form::surface_at, civ3::globals::drop_list_surface_vtable);
	rc::wr32(c.mem, vbptr + part_offset, civ3::globals::drop_list_part_vtable);
	rc::wr32(c.mem, vbptr + form_offset - 4, form_offset - 0x64);
	rc::wr32(c.mem, vbptr + part_offset - 4, part_offset - 0x5dc);
	rc::wr32(c.mem, form - picker_below, 0);
	civ3::call_method(c, civ3_popup_14cc_destruct, form - 4);
}

// The deleting destructor's body (0x00622210), `this` the form: the form's
// destructor, the list part's and the form part's, and the list freed
// for flag 1.
uint32_t destroy(rc::Cpu& c, uint32_t form, uint32_t flags) {
	const uint32_t self = form - form_at;
	form_destruct(c, form);
	civ3::call_method(c, civ3_popup_1bec_destruct, self + part_at);
	civ3::call_method(c, civ3_popup_part_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

} // namespace

// The form's destructor (0x00621fb0).
CIV3_THISCALL(drop_list_form_destruct, 0) {
	form_destruct(c, c.ecx);
	return c.eax;
}

// The destructor (0x00621f80), `this` the list: the form's, the list
// part's and the form part's.
CIV3_THISCALL(drop_list_destruct, 0) {
	const uint32_t self = c.ecx;
	form_destruct(c, self + form_at);
	civ3::call_method(c, civ3_popup_1bec_destruct, self + part_at);
	return civ3::call_method(c, civ3_popup_part_destruct, self + form_at);
}

// The deleting destructors of its form, its surface and its list part.
CIV3_THISCALL(drop_list_delete, 1) { return destroy(c, form_thunk(c), A(0)); }
CIV3_THISCALL(drop_list_surface_delete, 1) {
	return destroy(c, c.ecx - rc::rd32(c.mem, c.ecx - 0x278) - Form::surface_at, A(0));
}
CIV3_THISCALL(drop_list_part_delete, 1) { return destroy(c, form_thunk(c) - (part_at - form_at), A(0)); }

// The form's slots that are the list box's.
CIV3_THISCALL(drop_list_slot_18, 0) {
	return civ3::call_method(c, civ3_control_parent_slot_20, box_this(c));
}
CIV3_THISCALL(drop_list_slot_1c, 1) {
	return civ3::call_method(c, civ3_control_parent_slot_24, box_this(c), {A(0)});
}
CIV3_THISCALL(drop_list_slot_58, 0) { return civ3::call_method(c, civ3_list_box_paint, box_this(c)); }
CIV3_THISCALL(drop_list_slot_64, 3) {
	civ3::call_method(c, civ3_list_box_wheel, box_this(c), {A(0), A(1), A(2)});
	return c.eax;
}
CIV3_THISCALL(drop_list_slot_70, 2) {
	civ3::call_method(c, civ3_list_box_forget_hover, box_this(c), {A(0), A(1)});
	return c.eax;
}
CIV3_THISCALL(drop_list_slot_78, 2) {
	return civ3::call_method(c, civ3_list_box_mouse_down, box_this(c), {A(0), A(1)});
}
CIV3_THISCALL(drop_list_slot_84, 2) {
	return civ3::call_method(c, civ3_list_box_notice_78, box_this(c), {A(0), A(1)});
}
CIV3_THISCALL(drop_list_slot_90, 1) { return civ3::call_method(c, civ3_list_box_key_down, box_this(c), {A(0)}); }
CIV3_THISCALL(drop_list_slot_9c, 2) {
	return civ3::call_method(c, civ3_list_box_notice_98, box_this(c), {A(0), A(1)});
}
CIV3_THISCALL(drop_list_slot_e4, 2) {
	return civ3::call_method(c, civ3_list_box_form_slot_e8, box_this(c), {A(0), A(1)});
}
CIV3_THISCALL(drop_list_slot_e8, 2) {
	civ3::call_method(c, civ3_list_box_scroll, box_this(c), {A(0), A(1)});
	return c.eax;
}
CIV3_THISCALL(drop_list_slot_f0, 1) {
	civ3::call(c, civ3_engine_noop_argument, {A(0)});
	return c.eax;
}
CIV3_THISCALL(drop_list_part_attach, 4) {
	return civ3::call_method(c, civ3_list_box_attach, box_this(c), {A(0), A(1), A(2), A(3)});
}
CIV3_THISCALL(drop_list_part_paint, 0) {
	return civ3::call_method(c, civ3_list_box_paint, form_thunk(c) - (part_at - form_at) - 4);
}

// Its own methods, `this` the form: the pointer's move (form slot 0x6c,
// 0x00621ed0), the form given the focus of its parent's (its slot 0x130)
// before the list box's; the choice (0x98, 0x00621ea0), the form closed
// before the list box's.
CIV3_THISCALL(drop_list_mouse_move, 2) {
	const uint32_t form = c.ecx, self = form - form_at;
	const uint32_t vbase = self + 4 + rc::rd32(c.mem, rc::rd32(c.mem, self + 4) + 4);
	civ3::call_virtual(c, Form(c, vbase).window().parent(), 0x130, {self ? vbase : 0});
	return civ3::call_method(c, civ3_list_box_mouse_move, form - 4, {A(0), A(1)});
}
CIV3_THISCALL(drop_list_chosen, 2) {
	const uint32_t form = c.ecx, self = form - form_at;
	civ3::call_virtual(c, self + 4 + rc::rd32(c.mem, rc::rd32(c.mem, self + 4) + 4), Window::close);
	civ3::call_method(c, civ3_list_box_chosen, form - 4, {A(0), A(1)});
	return c.eax;
}

// Their thunks.
CIV3_THISCALL(drop_list_slot_6c, 2) {
	return civ3::call_method(c, civ3_drop_list_mouse_move, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(drop_list_slot_98, 2) {
	return civ3::call_method(c, civ3_drop_list_chosen, form_thunk(c), {A(0), A(1)});
}
