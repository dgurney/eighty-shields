// The check box's methods of its form's part
// (civ3/include/civ3/ui/check_box.h), which its vtables'
// thunks reach with `this` the form: the box is at -0x20 (its own fields:
// the cursor's row at +4, the callbacks of a change at +8 and of a choice at
// +0xc), its virtual bases where its vbtable places them. The thunks,
// `sub ecx, [ecx-4]` with the vtordisp before the virtual base, and those of
// the surface's and the list part's deleting destructors, are here too.

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/check_box.h"

CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(list_part_find_id);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(check_box_attach);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(check_box_draw_row);

namespace {

using civ3::CheckBox;
using civ3::Form;
using civ3::ListBoxBase;
using civ3::Window;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

// The list part's fields that place a row: the gap around each cell
// (unknown_48), a cell's width (unknown_68) and height (unknown_6c), as
// check_box_measure sets them; the hover's row (unknown_f4) and whether
// its sound has played since the pointer came in (0xf8).
constexpr uint32_t hover_sounded = 0xf8;

CheckBox box_of(uint32_t form, rc::Cpu& c) { return CheckBox(c, form - CheckBox::form_at); }

// The row under (x, y) in the form, by column and row, as an index into
// the rows (which may be past the last).
int32_t row_at(ListBoxBase base, uint32_t x, uint32_t y) {
	const int32_t gap = i32(base.gap());
	const int32_t column = i32(x) / (gap + base.column_width());
	const int32_t row = i32(y) / (gap + base.row_height());
	return i32(u32(column) * u32(base.column_rows()) + u32(row));
}

// Row `row` drawn with its mark, `focus` 1 for the cursor's (0x0061e6e0).
void draw_row(rc::Cpu& c, CheckBox box, int32_t row, uint32_t marked, uint32_t focus) {
	civ3::call_method(c, civ3_check_box_draw_row, box.addr, {u32(row), marked, focus});
}

uint32_t marked(rc::Cpu& c, CheckBox box, int32_t row) {
	return civ3::direct<civ3::ui::check_box_marked>(c, box, u32(row));
}

// The change's callback, with the marks.
void changed(rc::Cpu& c, CheckBox box) {
	if (const uint32_t callback = box.unknown_08()) civ3::call_indirect(c, callback, {u32(box.base().selected())});
}

uint32_t refresh(rc::Cpu& c, CheckBox box) { return civ3::call_virtual(c, box.window().addr, Window::refresh_slot); }

void set_dispatch(rc::Cpu& c, CheckBox box) {
	rc::wr32(c.mem, civ3::globals::window_handling, box.window().window().parent());
}

} // namespace

// A press at (x, y) (form slot 0x78): the row under it turned over and
// the cursor moved to it, the old cursor's row and the new drawn, the
// change's callback told; the window's blit's result.
CIV3_THISCALL(check_box_press, 2) {
	const CheckBox box = box_of(c.ecx, c);
	set_dispatch(c, box);
	const ListBoxBase base = box.base();
	const int32_t id = civ3::direct<civ3::ui::list_box_id_at>(c, base, row_at(base, A(0), A(1)));
	civ3::direct<civ3::ui::check_box_toggle_id>(c, box, id);
	if (civ3::direct<civ3::ui::list_box_id_at>(c, box.base(), box.unknown_04()) != id) {
		const int32_t old = box.unknown_04();
		draw_row(c, box, old, marked(c, box, old), 0);
		box.unknown_04() = i32(civ3::call_method(c, civ3_list_part_find_id, box.base().addr, {u32(id)}));
	}
	changed(c, box);
	const uint32_t on = civ3::direct<civ3::ui::check_box_marked_id>(c, box, id);
	draw_row(c, box, i32(civ3::call_method(c, civ3_list_part_find_id, box.base().addr, {u32(id)})), on, 1);
	return civ3::call_method(c, civ3_window_blit, box.window().addr);
}

// A key (form slot 0x90): the space turns the cursor's row over, the
// arrows and the keypad's 2, 4, 6 and 8 move the cursor (left a column on,
// right a column back, as the original has them), each then told to the
// change's callback and drawn; 1, or 0 for another key, which leaves the
// cursor's row drawn without its focus.
CIV3_THISCALL(check_box_key_down, 1) {
	const CheckBox box = box_of(c.ecx, c);
	set_dispatch(c, box);
	const int32_t at = box.unknown_04();
	draw_row(c, box, at, marked(c, box, at), 0);
	const ListBoxBase base = box.base();
	switch (A(0)) {
	case 0x20:
		civ3::direct<civ3::ui::check_box_toggle>(c, box, u32(box.unknown_04()));
		break;
	case 0x25:
	case 0x64: {
		const int32_t row = box.unknown_04() + base.column_rows();
		box.unknown_04() = row;
		if (row >= base.rows().count()) box.unknown_04() = row - base.column_rows();
		break;
	}
	case 0x26:
	case 0x68: {
		const int32_t row = box.unknown_04() - 1;
		box.unknown_04() = row <= 0 ? 0 : row;
		break;
	}
	case 0x27:
	case 0x66: {
		const int32_t row = i32(u32(box.unknown_04()) - u32(base.column_rows()));
		box.unknown_04() = row;
		if (row < 0) box.unknown_04() = base.column_rows() + row;
		break;
	}
	case 0x28:
	case 0x62: {
		const int32_t row = box.unknown_04() + 1, last = base.rows().count() - 1;
		box.unknown_04() = row < last ? row : last;
		break;
	}
	default:
		return 0;
	}
	changed(c, box);
	const int32_t now = box.unknown_04();
	draw_row(c, box, now, marked(c, box, now), 1);
	civ3::call_method(c, civ3_window_blit, box.window().addr);
	return 1;
}

// The choice (form slot 0x98): the choice's callback told the marks; its
// result, or 0 without one. The original calls it through eax (0x0061eff7),
// which a callback that answers nothing returns as it found it: the
// popups' popup_answer_running does for a check box's popup, so the result
// is then the callback's address.
CIV3_THISCALL(check_box_chosen, 2) {
	const CheckBox box = box_of(c.ecx, c);
	set_dispatch(c, box);
	const uint32_t callback = box.unknown_0c();
	if (!callback) return 0;
	c.eax = callback;
	return civ3::call_indirect(c, callback, {u32(box.base().selected())});
}

// Its paint (form slot 0x58): unless its parent draws its background
// (the parent's slot 0x28), the parent's surface copied under the box at
// its place in its parent, the size of its own surface; then every row
// drawn, the cursor's with its focus. Nothing without a parent. The
// original leaves the vbtable's address in eax, or the row count where
// there are no rows.
CIV3_THISCALL(check_box_paint, 0) {
	const CheckBox box = box_of(c.ecx, c);
	const Form form = box.window();
	const uint32_t parent = form.window().parent();
	if (!parent) return box.vbtable();
	rc::wr32(c.mem, civ3::globals::window_handling, parent);
	if (!civ3::call_virtual(c, parent, 0x28, {form.addr})) {
		const civ3::Surface surface = form.surface();
		const uint32_t jgl = surface.jgl_surface();
		const uint32_t height = jgl ? civ3::call_virtual(c, jgl, 0xdc) : 0;
		const uint32_t width = jgl ? civ3::call_virtual(c, surface.jgl_surface(), 0xd8) : 0;
		const ListBoxBase base = box.base();
		civ3::call_method(c, civ3_surface_copy_area, parent + Form::surface_at,
		                  {surface.addr, u32(base.x()), u32(base.y()), 0, 0, width, height});
	}
	const int32_t count = box.base().rows().count();
	if (count <= 0) return u32(count);
	for (int32_t row = 0; row < box.base().rows().count(); ++row)
		draw_row(c, box, row, marked(c, box, row), box.unknown_04() == row);
	return box.vbtable();
}

// Form slot 0xf0: the form drawn anew.
CIV3_THISCALL(check_box_refresh, 1) { return refresh(c, box_of(c.ecx, c)); }

// The pointer's move to (x, y) (form slot 0x6c): the hover's sound played
// once as it comes in, then the hover on the row under it, or none on a
// checked row; the form drawn anew where the hover changed.
CIV3_THISCALL(check_box_mouse_move, 2) {
	const CheckBox box = box_of(c.ecx, c);
	const ListBoxBase base = box.base();
	const int32_t row = row_at(base, A(0), A(1));
	if (!rc::rd32(c.mem, base.addr + hover_sounded)) {
		if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {civ3::globals::str_mouseoverleft});
		rc::wr32(c.mem, box.base().addr + hover_sounded, u32(-1));
	}
	const ListBoxBase now = box.base();
	if (u32(now.selected()) & (1u << (u32(row) & 31))) {
		if (now.unknown_f4() == -1) return now.addr + 0x20;
		now.unknown_f4() = -1;
	} else {
		now.unknown_f4() = row;
	}
	return refresh(c, box);
}

// The pointer gone (form slot 0x70): no hover, its sound to play again.
CIV3_THISCALL(check_box_forget_hover, 2) {
	const CheckBox box = box_of(c.ecx, c);
	rc::wr32(c.mem, box.base().addr + hover_sounded, 0);
	box.base().unknown_f4() = -1;
	return refresh(c, box);
}

namespace {

uint32_t form_thunk(rc::Cpu& c) { return c.ecx - rc::rd32(c.mem, c.ecx - 4); }

// The deleting destructor's body (0x0061f360), `this` the form at +0x20:
// the form's part's destructor, the list part's and the form's, and the
// box freed for flag 1.
uint32_t destroy(rc::Cpu& c, uint32_t form, uint32_t flags) {
	const uint32_t box = form - CheckBox::form_at;
	civ3::direct<civ3::ui::check_box_destruct>(c, Form(c, form));
	civ3::call_method(c, civ3_list_part_destruct, box + CheckBox::base_at);
	civ3::call_method(c, civ3_form_destruct, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(box));
	return box;
}

// The list part's thunks' `this`, moved from the part (0x598) to the form.
constexpr uint32_t part_to_form = CheckBox::base_at - CheckBox::form_at;

} // namespace

// The thunks of the box's vtables: the form's deleting destructor and
// slots, `this` less the vtordisp before the form; the surface's and the
// list part's, `this` moved back to the form.
CIV3_THISCALL(check_box_delete, 1) { return destroy(c, form_thunk(c), A(0)); }
CIV3_THISCALL(check_box_surface_delete, 1) {
	return destroy(c, c.ecx - rc::rd32(c.mem, c.ecx - 0x278) - Form::surface_at, A(0));
}
CIV3_THISCALL(check_box_part_delete, 1) { return destroy(c, form_thunk(c) - part_to_form, A(0)); }
CIV3_THISCALL(check_box_slot_58, 0) { return civ3::call_method(c, civ3_check_box_paint, form_thunk(c)); }
CIV3_THISCALL(check_box_slot_6c, 2) {
	return civ3::call_method(c, civ3_check_box_mouse_move, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(check_box_slot_70, 2) {
	return civ3::call_method(c, civ3_check_box_forget_hover, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(check_box_slot_78, 2) {
	return civ3::call_method(c, civ3_check_box_press, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(check_box_slot_90, 1) { return civ3::call_method(c, civ3_check_box_key_down, form_thunk(c), {A(0)}); }
CIV3_THISCALL(check_box_slot_98, 2) {
	return civ3::call_method(c, civ3_check_box_chosen, form_thunk(c), {A(0), A(1)});
}
CIV3_THISCALL(check_box_slot_f0, 1) { return civ3::call_method(c, civ3_check_box_refresh, form_thunk(c), {A(0)}); }
CIV3_THISCALL(check_box_part_attach, 4) {
	return civ3::call_method(c, civ3_check_box_attach, form_thunk(c), {A(0), A(1), A(2), A(3)});
}
CIV3_THISCALL(check_box_part_paint, 0) {
	return civ3::call_method(c, civ3_check_box_paint, form_thunk(c) - part_to_form);
}
