// The text field's virtual-base thunks and the two methods its window part
// shares with the text field's other bases (docs/re/engine-windows.md,
// "The text field's thunks"). The text field (vtables at 0x00671df0,
// 0x00671dfc and 0x00671e10, constructor at 0x0061f4a0) derives virtually
// from the form: each base's thunk takes the vtordisp that the
// constructor left before its vtable (MSVC's `sub ecx, [ecx-4]`) off
// `this`, then reaches the method of the full object.
#include "civ3/crt/runtime.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(text_field_set_focus);
CIV3_HAND_WRITTEN(text_field_focus_next);
CIV3_HAND_WRITTEN(window_focus_next);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(text_field_paint);
CIV3_HAND_WRITTEN(text_field_make);
CIV3_HAND_WRITTEN(popup_1670_destruct);
CIV3_RECOMPILED(popup_1bec_destruct);

namespace {

// `this` of a thunk whose vtordisp is `at` bytes before its vtable, less
// the base's offset `base` in the full object.
uint32_t adjusted(rc::Cpu& c, uint32_t at = 4, uint32_t base = 0) {
	return c.ecx - rc::rd32(c.mem, c.ecx - at) - base;
}

// The full text field's scalar deleting destructor, from its form part:
// the field's own members (its part at -0x8c, its button at +0x578), then
// the form's, and the block freed where `flags` asks. Its object, at -0x8c.
uint32_t destroy(rc::Cpu& c, uint32_t form, uint32_t flags) {
	const uint32_t object = form - 0x8c;
	civ3::call_method(c, civ3_popup_1670_destruct, form);
	civ3::call_method(c, civ3_popup_1bec_destruct, object + 0x604);
	civ3::call_method(c, civ3_popup_part_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, object);
	return object;
}

} // namespace

// The focus given to the field's first part (slot 0xf0 of its window,
// with `has`) or, as it loses it, taken from each of its ten parts.
CIV3_THISCALL(text_field_set_focus, 1) {
	const uint32_t has = A(0), parts = c.ecx - 0x88;
	if (has) {
		if (const uint32_t first = rc::rd32(c.mem, parts)) return civ3::call_virtual(c, first, 0xf0, {has});
		return c.eax;
	}
	for (uint32_t i = 0; i < 10; ++i)
		if (const uint32_t part = rc::rd32(c.mem, parts + 4 * i)) civ3::call_virtual(c, part, 0xf0, {0});
	return c.eax;
}

// The focus moved on: by the field's virtual base's selected control (its
// slot 0x12c) where the base's control list has one, else as a window's.
CIV3_THISCALL(text_field_focus_next, 0) {
	const uint32_t vbtable = rc::rd32(c.mem, c.ecx - 0x8c);
	const uint32_t base = c.ecx + rc::rd32(c.mem, vbtable + 4);
	if (rc::rd32(c.mem, base + 0xb4) && rc::rd32(c.mem, base + 0xac)) {
		if (const uint32_t control = rc::rd32(c.mem, rc::rd32(c.mem, base + 0xb0) + 4))
			return civ3::call_virtual(c, control, 0x12c);
	}
	civ3::call_method(c, civ3_window_focus_next, base - 0x8c);
	return c.eax;
}

CIV3_THISCALL(text_field_delete, 1) { return destroy(c, adjusted(c), A(0)); }
CIV3_THISCALL(text_field_surface_delete, 1) { return destroy(c, adjusted(c, 0x278, 0x274), A(0)); }
CIV3_THISCALL(text_field_button_delete, 1) { return destroy(c, adjusted(c, 4, 0x578), A(0)); }

CIV3_THISCALL(text_field_paint_thunk, 0) {
	civ3::call_method(c, civ3_text_field_paint, adjusted(c));
	return c.eax;
}
CIV3_THISCALL(text_field_button_paint_thunk, 0) {
	civ3::call_method(c, civ3_text_field_paint, adjusted(c, 4, 0x578));
	return c.eax;
}
CIV3_THISCALL(text_field_set_focus_thunk, 1) { return civ3::call_method(c, civ3_text_field_set_focus, adjusted(c), {A(0)}); }
CIV3_THISCALL(text_field_focus_next_thunk, 0) { return civ3::call_method(c, civ3_text_field_focus_next, adjusted(c)); }
CIV3_THISCALL(text_field_make_thunk, 4) {
	return civ3::call_method(c, civ3_text_field_make, adjusted(c), {A(0), A(1), A(2), A(3)});
}
