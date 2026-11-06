// The list box's methods of its form's part (civ3/include/civ3/ui/list_box.h,
// docs/re/engine-controls.md, "The list box's form"), which its vtables'
// thunks reach with `this` the form: the box's own fields are below it (the
// box at -0x64), its vbptr at -0x60. The thunks, `sub ecx, [ecx-4]` with
// the vtordisp before the virtual base, and those of the surface and the
// list's parts, which move `this` back to the form, are here too.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"

CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(window_scroll_v_to);
CIV3_HAND_WRITTEN(engine_noop_argument);
CIV3_HAND_WRITTEN(list_box_attach);
CIV3_RECOMPILED(popup_14cc_destruct);
CIV3_RECOMPILED(popup_1bec_destruct);
CIV3_RECOMPILED(window_blit);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t form_at = 0x64;

ListBox box_of(rc::Cpu& c, uint32_t form) { return ListBox(c, form - form_at); }

// The form as the vbtable places it, and its parent.
Form form_of(ListBox box) { return box.window(); }
uint32_t parent_of(ListBox box) { return box.window().window().parent(); }

void forget_hover(ListBox box) { box.base().unknown_f4() = -1; }

uint32_t refresh(rc::Cpu& c, ListBox box) { return call_virtual(c, form_of(box).addr, Window::refresh); }

} // namespace

ListBox list_box_delete(rc::Cpu& c, Form form, uint32_t flags) {
	const ListBox box = box_of(c, form.addr);
	call_method(c, civ3_popup_14cc_destruct, form.addr);
	call_method(c, civ3_popup_1bec_destruct, box.addr + ListBox::base_at);
	call_method(c, civ3_popup_part_destruct, form.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(box.addr));
	return box;
}

uint32_t control_parent_slot_20(rc::Cpu& c, Form form) {
	const Window window = form_of(box_of(c, form.addr)).window();
	const uint32_t parent = window.parent();
	if (!(window.flags() & 0x40) || !parent) return 0;
	return call_virtual(c, parent, 0x20);
}

uint32_t control_parent_slot_24(rc::Cpu& c, Form form, uint32_t value) {
	const Window window = form_of(box_of(c, form.addr)).window();
	const uint32_t parent = window.parent();
	if (!(window.flags() & 0x40) || !parent) return value;
	return call_virtual(c, parent, 0x24, {value});
}

void list_box_forget_hover(rc::Cpu& c, Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(c, form.addr);
	forget_hover(box);
	refresh(c, box);
}

uint32_t list_box_parent_slot_74(rc::Cpu& c, Form form, uint32_t a, uint32_t b) {
	const uint32_t parent = parent_of(box_of(c, form.addr));
	// Without one, eax is left the vbtable's address it was read through.
	if (!parent) return box_of(c, form.addr).vbtable();
	return call_virtual(c, parent, 0x74, {a, b});
}

uint32_t list_box_notice_78(rc::Cpu& c, Form form, uint32_t a, uint32_t b) {
	rc::wr32(c.mem, globals::list_box_notice, 1);
	const uint32_t result = call_virtual(c, form_of(box_of(c, form.addr)).addr, 0x78, {a, b});
	rc::wr32(c.mem, globals::list_box_notice, 0);
	return result;
}

uint32_t list_box_notice_98(rc::Cpu& c, Form form, uint32_t a, uint32_t b) {
	rc::wr32(c.mem, globals::list_box_notice, 1);
	const uint32_t result = call_virtual(c, form_of(box_of(c, form.addr)).addr, 0x98, {a, b});
	rc::wr32(c.mem, globals::list_box_notice, 0);
	return result;
}

uint32_t list_box_form_slot_e8(rc::Cpu& c, Form form, uint32_t a, uint32_t b) {
	return call_virtual(c, form_of(box_of(c, form.addr)).addr, 0xe8, {a, b});
}

void list_box_scroll(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	const ListBox box = box_of(c, form.addr);
	rc::wr32(c.mem, globals::engine_dispatch_window, parent_of(box));
	const int32_t top = box.top();
	const ListBoxBase base = box.base();
	const int32_t selected = base.selected();
	if (how == -2) box.top() = base.column_rows() * value;
	else if (how == -1) box.top() = value;
	if (rc::rd32(c.mem, globals::list_box_scroll_selects)) direct<list_box_select_row>(c, box, box.top(), 1);
	if (box.top() != top) {
		forget_hover(box);
		refresh(c, box);
		return;
	}
	if (selected != base.selected()) {
		call_virtual(c, box.addr, 0, {u32(selected)});
		call_virtual(c, box.addr, 0, {u32(base.selected())});
	}
	call_method(c, civ3_window_blit, form_of(box).addr);
}

void list_box_chosen(rc::Cpu& c, Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(c, form.addr);
	rc::wr32(c.mem, globals::engine_dispatch_window, parent_of(box));
	forget_hover(box);
	if (box.unknown_5c()) call_indirect(c, box.unknown_5c(), {u32(direct<list_box_selected_id>(c, box.base()))});
	const uint32_t parent = parent_of(box);
	if (!parent) return;
	call_virtual(c, parent, 0x10c, {u32(direct<list_box_selected_id>(c, box.base()))});
	const uint32_t notice = rc::rd32(c.mem, globals::list_box_notice);
	const uint32_t again = parent_of(box);
	call_virtual(c, again, 0x108, {u32(direct<list_box_selected_id>(c, box.base())), notice});
	if (const uint32_t holder = rc::rd32(c.mem, parent_of(box) + 0x98)) call_virtual(c, holder, 0x1c);
}

void list_box_wheel(rc::Cpu& c, Form form, int32_t delta, uint32_t, uint32_t) {
	const ListBox box = box_of(c, form.addr);
	if (!(form_of(box).window().flags() & ListBox::scrolls_down)) return;
	const int32_t top = box.top();
	if (delta > 0) {
		if (top <= 0) return;
		box.top() = top - 1;
	} else {
		if (top >= box.base().rows().count() - 1) return;
		box.top() = top + 1;
	}
	call_method(c, civ3_window_scroll_v_to, form_of(box).addr, {u32(box.top())});
	forget_hover(box);
	refresh(c, box);
}

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::list_box_delete, list_box_delete);
CIV3_NATIVE(thiscall, civ3::ui::control_parent_slot_20, control_parent_slot_20);
CIV3_NATIVE(thiscall, civ3::ui::control_parent_slot_24, control_parent_slot_24);
CIV3_NATIVE(thiscall, civ3::ui::list_box_forget_hover, list_box_forget_hover);
CIV3_NATIVE(thiscall, civ3::ui::list_box_parent_slot_74, list_box_parent_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::list_box_notice_78, list_box_notice_78);
CIV3_NATIVE(thiscall, civ3::ui::list_box_notice_98, list_box_notice_98);
CIV3_NATIVE(thiscall, civ3::ui::list_box_form_slot_e8, list_box_form_slot_e8);
CIV3_NATIVE(thiscall, civ3::ui::list_box_scroll, list_box_scroll);
CIV3_NATIVE(thiscall, civ3::ui::list_box_chosen, list_box_chosen);
CIV3_NATIVE(thiscall, civ3::ui::list_box_wheel, list_box_wheel);

CIV3_ADAPTER(list_box_delete, civ3::ui::list_box_delete);
CIV3_ADAPTER(control_parent_slot_20, civ3::ui::control_parent_slot_20);
CIV3_ADAPTER(control_parent_slot_24, civ3::ui::control_parent_slot_24);
CIV3_ADAPTER(list_box_forget_hover, civ3::ui::list_box_forget_hover);
CIV3_ADAPTER(list_box_parent_slot_74, civ3::ui::list_box_parent_slot_74);
CIV3_ADAPTER(list_box_notice_78, civ3::ui::list_box_notice_78);
CIV3_ADAPTER(list_box_notice_98, civ3::ui::list_box_notice_98);
CIV3_ADAPTER(list_box_form_slot_e8, civ3::ui::list_box_form_slot_e8);
CIV3_ADAPTER(list_box_scroll, civ3::ui::list_box_scroll);
CIV3_ADAPTER(list_box_chosen, civ3::ui::list_box_chosen);
CIV3_ADAPTER(list_box_wheel, civ3::ui::list_box_wheel);

// The thunks of the box's vtables: the form's slots, `this` less the
// vtordisp before the form; the surface's and the list part's deleting
// destructors, `this` moved back to the form.
namespace {
uint32_t form_thunk(rc::Cpu& c) { return c.ecx - rc::rd32(c.mem, c.ecx - 4); }
}
CIV3_THISCALL(list_box_delete_thunk, 1) {
	return civ3::direct<civ3::ui::list_box_delete>(c, civ3::Form(c, form_thunk(c)), A(0)).addr;
}
CIV3_THISCALL(list_box_surface_delete, 1) {
	const uint32_t form = c.ecx - rc::rd32(c.mem, c.ecx - 0x278) - civ3::Form::surface_at;
	return civ3::direct<civ3::ui::list_box_delete>(c, civ3::Form(c, form), A(0)).addr;
}
CIV3_THISCALL(list_box_part_delete, 1) {
	const uint32_t form = form_thunk(c) - (civ3::ListBox::base_at - 0x64);
	return civ3::direct<civ3::ui::list_box_delete>(c, civ3::Form(c, form), A(0)).addr;
}
CIV3_THISCALL(list_box_slot_18, 0) {
	return civ3::direct<civ3::ui::control_parent_slot_20>(c, civ3::Form(c, form_thunk(c)));
}
CIV3_THISCALL(list_box_slot_1c, 1) {
	return civ3::direct<civ3::ui::control_parent_slot_24>(c, civ3::Form(c, form_thunk(c)), A(0));
}
CIV3_THISCALL(list_box_slot_64, 3) {
	civ3::direct<civ3::ui::list_box_wheel>(c, civ3::Form(c, form_thunk(c)), static_cast<int32_t>(A(0)), A(1), A(2));
	return c.eax;
}
CIV3_THISCALL(list_box_slot_70, 2) {
	civ3::direct<civ3::ui::list_box_forget_hover>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(list_box_slot_74, 2) {
	return civ3::direct<civ3::ui::list_box_parent_slot_74>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
}
CIV3_THISCALL(list_box_slot_84, 2) {
	return civ3::direct<civ3::ui::list_box_notice_78>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
}
CIV3_THISCALL(list_box_slot_98, 2) {
	civ3::direct<civ3::ui::list_box_chosen>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(list_box_slot_9c, 2) {
	return civ3::direct<civ3::ui::list_box_notice_98>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
}
CIV3_THISCALL(list_box_slot_e4, 2) {
	return civ3::direct<civ3::ui::list_box_form_slot_e8>(c, civ3::Form(c, form_thunk(c)), A(0), A(1));
}
CIV3_THISCALL(list_box_slot_e8, 2) {
	civ3::direct<civ3::ui::list_box_scroll>(c, civ3::Form(c, form_thunk(c)), static_cast<int32_t>(A(0)),
	                                        static_cast<int32_t>(A(1)));
	return c.eax;
}
CIV3_THISCALL(list_box_slot_f0, 1) {
	civ3::call(c, civ3_engine_noop_argument, {A(0)});
	return c.eax;
}
CIV3_THISCALL(list_box_part_attach, 4) {
	return civ3::call_method(c, civ3_list_box_attach, form_thunk(c), {A(0), A(1), A(2), A(3)});
}

// The thunks of the box's paint (form slot 0x58, and the list part's slot
// 8), its mouse's moves and presses (0x6c, 0x78) and its keys (0x90), whose
// bodies are recompiled.
CIV3_RECOMPILED(list_box_paint);
CIV3_RECOMPILED(list_box_mouse_move);
CIV3_RECOMPILED(list_box_mouse_down);
CIV3_RECOMPILED(list_box_key_down);
CIV3_THISCALL(list_box_slot_58, 0) { return civ3::call_method(c, civ3_list_box_paint, form_thunk(c)); }
CIV3_THISCALL(list_box_part_paint, 0) {
	return civ3::call_method(c, civ3_list_box_paint, form_thunk(c) - (civ3::ListBox::base_at - 0x64));
}
CIV3_THISCALL(list_box_slot_6c, 2) { return civ3::call_method(c, civ3_list_box_mouse_move, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(list_box_slot_78, 2) { return civ3::call_method(c, civ3_list_box_mouse_down, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(list_box_slot_90, 1) { return civ3::call_method(c, civ3_list_box_key_down, form_thunk(c), {A(0)}); }
