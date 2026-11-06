// The picker's small methods (civ3/include/civ3/ui/picker.h,
// docs/re/engine-controls.md, "The picker"): its parent, its field's and
// button's show and hide, the id of its current choice, its close, the
// default sprites of every picker's field and button, and its field's
// constructor and destructors.
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/picker.h"

CIV3_HAND_WRITTEN(cursor_refresh);
CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(popup_part_destruct);

namespace {

using civ3::Picker;
using civ3::PickerField;
using civ3::Window;

// A virtual base of the sub-object whose vbptr is at `vbptr`, by the
// vbtable's entry at `entry` (4 the form, 8 the list's part).
uint32_t vbase(rc::Cpu& c, uint32_t vbptr, uint32_t entry) {
	return vbptr + rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + entry);
}

// The rows of the list its choices are in: its popup's choices' where it
// has a parent, else its drop list's.
civ3::NameList rows(rc::Cpu& c, Picker p) {
	const uint32_t vbptr = p.addr + ((p.flags() & Picker::with_popup) ? Picker::popup_choices_vbptr
	                                                                   : Picker::drop_list_vbptr);
	return civ3::NameList(c, vbase(c, vbptr, 8) + Picker::part_rows);
}

// The defaults of every picker's field and button sprites, three each.
void set_defaults(rc::Cpu& c, uint32_t defaults, uint32_t from) {
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, defaults + 4 * k, rc::rd32(c.mem, from + 4 * k));
}
void free_defaults(rc::Cpu& c, uint32_t defaults) {
	for (uint32_t k = 0; k < 3; ++k) {
		const uint32_t at = defaults + 4 * k;
		if (const uint32_t sprite = rc::rd32(c.mem, at)) {
			civ3::call_virtual(c, sprite, 0, {1});
			rc::wr32(c.mem, at, 0);
		}
	}
}

PickerField field_destruct(rc::Cpu& c, PickerField f) {
	f.form().window().vtable() = civ3::globals::picker_field_vtable;
	f.form().surface().vtable() = civ3::globals::picker_field_surface_vtable;
	f.picker() = 0;
	civ3::call_method(c, civ3_popup_part_destruct, f.addr);
	return f;
}

} // namespace

// Its popup's parent, which makes it show its choices in the popup.
CIV3_THISCALL(picker_set_parent, 1) {
	const Picker p(c, c.ecx);
	p.flags() |= Picker::with_popup;
	p.parent() = A(0);
	return A(0);
}

// Its field closed (the field's slot 8); the close's result.
CIV3_THISCALL(picker_field_close, 0) {
	return civ3::call_virtual(c, Picker(c, c.ecx).field().addr, Window::close);
}

// Its field's cursor refreshed; the refresh's result.
CIV3_THISCALL(picker_field_refresh, 0) {
	return civ3::call_method(c, civ3_cursor_refresh, Picker(c, c.ecx).field().addr);
}

// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
CIV3_THISCALL(picker_field_width, 0) {
	const uint32_t surface = Picker(c, c.ecx).field().form().surface().jgl_surface();
	return surface ? civ3::call_virtual(c, surface, 0xd8) : 0;
}

// Its choices closed: its popup or its drop list's form.
CIV3_THISCALL(picker_close, 0) {
	const Picker p(c, c.ecx);
	if (p.flags() & Picker::with_popup) civ3::call_virtual(c, p.addr + Picker::popup_at, Window::close);
	else civ3::call_virtual(c, vbase(c, p.addr + Picker::drop_list_vbptr, 4), Window::close);
	const uint8_t flags = p.flags() & static_cast<uint8_t>(~Picker::open);
	p.flags() = flags;
	// The original leaves the new flags in al.
	return (c.eax & ~0xffu) | flags;
}

// The id of the row its list's cursor is on, or 0 for an empty list.
CIV3_THISCALL(picker_chosen_id, 0) {
	const civ3::NameList list = rows(c, Picker(c, c.ecx));
	if (!list.first()) return 0;
	return rc::rd32(c.mem, list.cursor() + 4);
}

// The name of the row its list's cursor is on. With its popup, the
// cursor is first put back on the first row of its own id (the choices'
// list may have moved it). An empty list reads address 4, as the
// original's null item does; the game draws no picker without choices.
CIV3_THISCALL(picker_selected_text, 0) {
	const Picker p(c, c.ecx);
	const civ3::NameList list = rows(c, p);
	if (p.flags() & Picker::with_popup) {
		const uint32_t id = list.first() ? rc::rd32(c.mem, list.cursor() + 4) : 0;
		if (list.first()) {
			list.index() = 0;
			list.cursor() = list.first().get();
			for (int32_t k = 0; k < list.count() && rc::rd32(c.mem, list.cursor() + 4) != id; ++k) {
				list.index() += 1;
				list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
			}
		}
	}
	const uint32_t item = list.first() ? rc::rd32(c.mem, list.cursor() + 8) : 0;
	return rc::rd32(c.mem, item + 4);
}

// The name of the row of `id` in its list (snippet_picker_text, the
// text snippets' choice of a picker's), the list's cursor left on it; 0
// where no row has it. The cursor is left on the first row then, or past
// the last.
CIV3_THISCALL(snippet_picker_text, 1) {
	const civ3::NameList list = rows(c, Picker(c, c.ecx));
	if (!list.first()) return 0;
	const int32_t id = static_cast<int32_t>(A(0));
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		if (static_cast<int32_t>(rc::rd32(c.mem, list.cursor() + 4)) == id)
			return rc::rd32(c.mem, rc::rd32(c.mem, list.cursor() + 8) + 4);
		list.index() += 1;
		list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
	}
	return 0;
}

// Its button shown and enabled, or hidden (its style's bit 8), and the
// picker's `enabled` set as `on`.
CIV3_THISCALL(picker_enable, 1) {
	const Picker p(c, c.ecx);
	const uint8_t on = static_cast<uint8_t>(A(0));
	const Window button = p.button().control().form().window();
	if (on) {
		button.style() &= ~0x8u;
		civ3::call_virtual(c, button.addr, Window::open, {0});
	} else {
		button.style() |= 0x8u;
		civ3::call_virtual(c, button.addr, Window::close);
	}
	p.enabled() = on;
	return c.eax;
}

CIV3_CDECL(combo_set_topbar) {
	set_defaults(c, civ3::globals::picker_field_defaults, A(0));
	return civ3::globals::picker_field_defaults + 12;
}
CIV3_CDECL(combo_free_topbar) {
	free_defaults(c, civ3::globals::picker_field_defaults);
	return c.eax;
}
CIV3_CDECL(combo_set_buttons) {
	set_defaults(c, civ3::globals::picker_button_defaults, A(0));
	return civ3::globals::picker_button_defaults + 12;
}
CIV3_CDECL(combo_free_buttons) {
	free_defaults(c, civ3::globals::picker_button_defaults);
	return c.eax;
}

// The field's constructor: the form's, then its vtables and fields.
CIV3_THISCALL(picker_field_construct, 0) {
	const PickerField f(c, c.ecx);
	civ3::call_method(c, civ3_popup_part_construct, f.addr);
	f.form().window().vtable() = civ3::globals::picker_field_vtable;
	f.form().surface().vtable() = civ3::globals::picker_field_surface_vtable;
	f.picker() = 0;
	for (uint32_t k = 0; k < 4; ++k) f.unknown_578()[k] = 0;
	return f.addr;
}

// Its destructor: its vtables back, then the form's.
CIV3_THISCALL(picker_field_destruct, 0) {
	const PickerField f(c, c.ecx);
	field_destruct(c, f);
	return c.eax;
}

// Its deleting destructor, through the form's vtable or (`this` its
// surface's part) through the surface's.
CIV3_THISCALL(picker_field_delete, 1) {
	const PickerField f = field_destruct(c, PickerField(c, c.ecx));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(f.addr));
	return f.addr;
}
CIV3_THISCALL(picker_field_surface_delete, 1) {
	const PickerField f = field_destruct(c, PickerField(c, c.ecx - civ3::Form::surface_at));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(f.addr));
	return f.addr;
}

// Its constructor (docs/re/engine-controls.md, "The picker's
// construction").
CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(list_part_construct);
CIV3_HAND_WRITTEN(list_box_construct);
CIV3_HAND_WRITTEN(picker_field_construct);

namespace {

// Its drop list's vtables and the vtordisps before its virtual bases, as
// its constructor sets them.
void drop_list_vtables(rc::Cpu& c, uint32_t drop) {
	const uint32_t vbtable = rc::rd32(c.mem, drop + 4);
	const uint32_t form = rc::rd32(c.mem, vbtable + 4), part = rc::rd32(c.mem, vbtable + 8);
	rc::wr32(c.mem, drop, civ3::globals::drop_list_vtable);
	rc::wr32(c.mem, drop + 4 + form, civ3::globals::drop_list_form_vtable);
	rc::wr32(c.mem, drop + 4 + form + civ3::Form::surface_at, civ3::globals::drop_list_surface_vtable);
	rc::wr32(c.mem, drop + 4 + part, civ3::globals::drop_list_part_vtable);
	rc::wr32(c.mem, drop + form, form - 0x64);
	rc::wr32(c.mem, drop + part, part - 0x5dc);
}

// The drop list's own picker, below its form.
constexpr uint32_t drop_list_picker = 0x60;
// The popup's picker, its field's and the button's owner [guess].
constexpr uint32_t popup_picker = Picker::popup_at + 0x2134;

} // namespace

CIV3_THISCALL(picker_construct, 0) {
	const Picker p(c, c.ecx);
	const uint32_t popup = p.addr + Picker::popup_at, drop = p.addr + Picker::drop_list_at;
	civ3::call_method(c, civ3_popup_construct, popup);
	rc::wr32(c.mem, popup, civ3::globals::picker_popup_vtable);
	rc::wr32(c.mem, popup + civ3::Form::surface_at, civ3::globals::picker_popup_surface_vtable);
	rc::wr32(c.mem, p.addr + popup_picker, 0);
	civ3::call_method(c, civ3_picker_field_construct, p.field().addr);
	civ3::direct<civ3::ui::button_construct>(c, p.button());
	rc::wr32(c.mem, drop + 4, civ3::globals::drop_list_vbtable);
	civ3::call_method(c, civ3_popup_part_construct, drop + 0x68);
	civ3::call_method(c, civ3_list_part_construct, drop + 0x5e0);
	civ3::call_method(c, civ3_list_box_construct, drop, {0});
	drop_list_vtables(c, drop);
	rc::wr32(c.mem, drop + drop_list_picker, 0);
	p.vtable() = civ3::globals::engine_picker_vtable;
	p.enabled() = 1;
	p.flags() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.field_sprites()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) p.button_sprites()[k] = 0;
	p.field().picker() = p.addr;
	rc::wr32(c.mem, drop + drop_list_picker, p.addr);
	rc::wr32(c.mem, p.addr + popup_picker, p.addr);
	p.unknown_20() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.unknown_08()[k] = 0;
	p.unknown_18() = 0;
	p.unknown_34ac() = 0;
	p.chosen() = -1;
	for (uint32_t k = 0; k < 2; ++k) p.unknown_34b4()[k] = 0;
	return p.addr;
}
