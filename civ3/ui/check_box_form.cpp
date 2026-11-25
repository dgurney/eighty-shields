// The check box's methods of its form's part
// (civ3/include/civ3/ui/check_box.h), which its vtables'
// thunks reach with `this` the form: the box is at -0x20 (its own fields:
// the cursor's row at +4, the callbacks of a change at +8 and of a choice at
// +0xc), its virtual bases where its vbtable places them. The thunks,
// `sub ecx, [ecx-4]` with the vtordisp before the virtual base, and those of
// the surface's and the list part's deleting destructors, are here too.

#include "civ3/ui/native/check_box_form.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/engine/native/form.h"
#include "civ3/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/check_box.h"


namespace {

using civ3::CheckBox;
using civ3::Form;
using civ3::ListBoxBase;
using civ3::Window;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }

CheckBox box_of(Form form) { return CheckBox::from_form(form); }

// The row under (x, y) in the form, by column and row, as an index into
// the rows (which may be past the last).
int32_t row_at(ListBoxBase base, int32_t x, int32_t y) {
	const int32_t gap = base.gap().get();
	const int32_t column = x / (gap + base.column_width());
	const int32_t row = y / (gap + base.row_height());
	return i32(u32(column) * u32(base.column_rows()) + u32(row));
}

// Row `row` drawn with its mark, `focus` 1 for the cursor's (0x0061e6e0).
void draw_row(rc::Cpu& c, CheckBox box, int32_t row, uint32_t marked, uint32_t focus) {
	civ3::direct<civ3::ui::check_box_draw_row>(c, box, row, marked, focus);
}

uint32_t marked(rc::Cpu& c, CheckBox box, int32_t row) {
	return civ3::direct<civ3::ui::check_box_marked>(c, box, u32(row));
}

// The change's callback, with the marks.
void changed(rc::Cpu& c, CheckBox box) {
	if (const auto callback = box.on_change().get()) callback(c, u32(box.base().selected()));
}

uint32_t refresh(rc::Cpu& c, CheckBox box) { return box.window().window().refresh(c); }

void set_dispatch(rc::Cpu& c, CheckBox box) {
	civ3::ui::window_handling(c) = box.window().window().parent().get();
}

} // namespace

// A press at (x, y) (form slot 0x78): the row under it turned over and
// the cursor moved to it, the old cursor's row and the new drawn, the
// change's callback told; the window's blit's result.
uint32_t civ3::ui::check_box_press(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const CheckBox box = box_of(self);
	set_dispatch(c, box);
	const ListBoxBase base = box.base();
	const int32_t id = civ3::direct<civ3::ui::list_box_id_at>(c, base, row_at(base, x, y));
	civ3::direct<civ3::ui::check_box_toggle_id>(c, box, id);
	if (civ3::direct<civ3::ui::list_box_id_at>(c, box.base(), box.cursor_row()) != id) {
		const int32_t old = box.cursor_row();
		draw_row(c, box, old, marked(c, box, old), 0);
		box.cursor_row() = i32(static_cast<uint32_t>(civ3::direct<civ3::ui::list_part_find_id>(c, box.base(), id)));
	}
	changed(c, box);
	const uint32_t on = civ3::direct<civ3::ui::check_box_marked_id>(c, box, id);
	draw_row(c, box, i32(static_cast<uint32_t>(civ3::direct<civ3::ui::list_part_find_id>(c, box.base(), id))), on, 1);
	return civ3::direct<civ3::engine::window_blit>(c, box.window());
}
CIV3_ADAPTER(check_box_press, civ3::ui::check_box_press);

// A key (form slot 0x90): the space turns the cursor's row over, the
// arrows and the keypad's 2, 4, 6 and 8 move the cursor (left a column on,
// right a column back, as the original has them), each then told to the
// change's callback and drawn; 1, or 0 for another key, which leaves the
// cursor's row drawn without its focus.
uint32_t civ3::ui::check_box_key_down(rc::Cpu& c, Form self, uint32_t key) {
	const CheckBox box = box_of(self);
	set_dispatch(c, box);
	const int32_t at = box.cursor_row();
	draw_row(c, box, at, marked(c, box, at), 0);
	const ListBoxBase base = box.base();
	switch (key) {
	case 0x20:
		civ3::direct<civ3::ui::check_box_toggle>(c, box, u32(box.cursor_row()));
		break;
	case 0x25:
	case 0x64: {
		const int32_t row = box.cursor_row() + base.column_rows();
		box.cursor_row() = row;
		if (row >= base.rows().count()) box.cursor_row() = row - base.column_rows();
		break;
	}
	case 0x26:
	case 0x68: {
		const int32_t row = box.cursor_row() - 1;
		box.cursor_row() = row <= 0 ? 0 : row;
		break;
	}
	case 0x27:
	case 0x66: {
		const int32_t row = i32(u32(box.cursor_row()) - u32(base.column_rows()));
		box.cursor_row() = row;
		if (row < 0) box.cursor_row() = base.column_rows() + row;
		break;
	}
	case 0x28:
	case 0x62: {
		const int32_t row = box.cursor_row() + 1, last = base.rows().count() - 1;
		box.cursor_row() = row < last ? row : last;
		break;
	}
	default:
		return 0;
	}
	changed(c, box);
	const int32_t now = box.cursor_row();
	draw_row(c, box, now, marked(c, box, now), 1);
	civ3::direct<civ3::engine::window_blit>(c, box.window());
	return 1;
}
CIV3_ADAPTER(check_box_key_down, civ3::ui::check_box_key_down);

// The choice (form slot 0x98): the choice's callback told the marks; its
// result, or 0 without one. The original calls it through eax (0x0061eff7),
// which a callback that answers nothing returns as it found it: the
// popups' popup_answer_running does for a check box's popup, so the result
// is then the callback's address.
uint32_t civ3::ui::check_box_chosen(rc::Cpu& c, Form self, int32_t, int32_t) {
	const CheckBox box = box_of(self);
	set_dispatch(c, box);
	const auto callback = box.on_choose().get();
	if (!callback) return 0;
	return callback.with_entry_result(c, u32(box.base().selected()));
}
CIV3_ADAPTER(check_box_chosen, civ3::ui::check_box_chosen);

// Its paint (form slot 0x58): unless its parent draws its background
// (the parent's slot 0x28), the parent's surface copied under the box at
// its place in its parent, the size of its own surface; then every row
// drawn, the cursor's with its focus. Nothing without a parent. The
// original leaves the vbtable's address in eax, or the row count where
// there are no rows.
uint32_t civ3::ui::check_box_paint(rc::Cpu& c, Form self) {
	const CheckBox box = box_of(self);
	const Form form = box.window();
	const uint32_t parent = form.window().parent();
	if (!parent) return box.vbtable().get().addr;
	civ3::ui::window_handling(c) = parent;
	if (!Window(c, parent).draw_control_background(c, form.addr)) {
		const civ3::Surface surface = form.surface();
		const civ3::JglSurface jgl = civ3::drawing_surface(c, surface);
		const uint32_t height = jgl ? jgl.height(c) : 0;
		const uint32_t width = jgl ? civ3::drawing_surface(c, surface).width(c) : 0;
		const ListBoxBase base = box.base();
		civ3::direct<civ3::engine::surface_copy_area>(c, Form(c, parent).surface(), surface,
		                                             u32(base.x()), u32(base.y()), 0u, 0u, width, height);
	}
	const int32_t count = box.base().rows().count();
	if (count <= 0) return u32(count);
	for (int32_t row = 0; row < box.base().rows().count(); ++row)
		draw_row(c, box, row, marked(c, box, row), box.cursor_row() == row);
	return box.vbtable().get().addr;
}
CIV3_ADAPTER(check_box_paint, civ3::ui::check_box_paint);

// Form slot 0xf0: the form drawn anew.
uint32_t civ3::ui::check_box_refresh(rc::Cpu& c, Form self, uint32_t) { return refresh(c, box_of(self)); }
CIV3_ADAPTER(check_box_refresh, civ3::ui::check_box_refresh);

// The pointer's move to (x, y) (form slot 0x6c): the hover's sound played
// once as it comes in, then the hover on the row under it, or none on a
// checked row; the form drawn anew where the hover changed.
uint32_t civ3::ui::check_box_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const CheckBox box = box_of(self);
	const ListBoxBase base = box.base();
	const int32_t row = row_at(base, x, y);
	if (!base.unknown_f8().get()) {
		if (civ3::direct<civ3::engine::feedback_on>(c))
			civ3::direct<civ3::engine::feedback_play>(c, civ3::source_literals::str_mouseoverleft.ptr());
		box.base().unknown_f8() = -1;
	}
	const ListBoxBase now = box.base();
	if (u32(now.selected()) & (1u << (u32(row) & 31))) {
		// The original leaves base + 0x20 in eax on this early return
		// (0x0061f1a9 and 0x0061f1bb).
		if (now.hovered_row() == -1) return now.allocation_bytes().addr;
		now.hovered_row() = -1;
	} else {
		now.hovered_row() = row;
	}
	return refresh(c, box);
}
CIV3_ADAPTER(check_box_mouse_move, civ3::ui::check_box_mouse_move);

// The pointer gone (form slot 0x70): no hover, its sound to play again.
uint32_t civ3::ui::check_box_forget_hover(rc::Cpu& c, Form self, int32_t, int32_t) {
	const CheckBox box = box_of(self);
	box.base().unknown_f8() = 0;
	box.base().hovered_row() = -1;
	return refresh(c, box);
}
CIV3_ADAPTER(check_box_forget_hover, civ3::ui::check_box_forget_hover);

namespace {

// The form, list part and allocation are torn down in this order at 0x0061f360.
civ3::CheckBox delete_check_box(rc::Cpu& c, civ3::Form form, uint32_t flags) {
	const civ3::CheckBox box(c, form.addr - civ3::CheckBox::form_at);
	civ3::direct<civ3::ui::check_box_destruct>(c, form);
	civ3::direct<civ3::ui::list_part_destruct>(c, civ3::ListBoxBase(c, box.addr + civ3::CheckBox::base_at));
	civ3::direct<civ3::engine::form_destruct>(c, form);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(box.addr));
	return box;
}

} // namespace

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
CheckBox check_box_delete(rc::Cpu& c, Form form, uint32_t flags) {
	return delete_check_box(c, form.adjusted_this(), flags);
}

CheckBox check_box_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return delete_check_box(c, form.adjusted_this(), flags);
}

CheckBox check_box_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags) {
	const Form form = CheckBox::from_part(part.adjusted_this()).fixed_form();
	return delete_check_box(c, form, flags);
}

uint32_t check_box_slot_58(rc::Cpu& c, Form form) {
	return direct<check_box_paint>(c, form.adjusted_this());
}

uint32_t check_box_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<check_box_mouse_move>(c, form.adjusted_this(), x, y);
}

uint32_t check_box_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<check_box_forget_hover>(c, form.adjusted_this(), x, y);
}

uint32_t check_box_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<check_box_press>(c, form.adjusted_this(), x, y);
}

uint32_t check_box_slot_90(rc::Cpu& c, Form form, uint32_t key) {
	return direct<check_box_key_down>(c, form.adjusted_this(), key);
}

uint32_t check_box_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<check_box_chosen>(c, form.adjusted_this(), x, y);
}

uint32_t check_box_slot_f0(rc::Cpu& c, Form form, uint32_t state) {
	return direct<check_box_refresh>(c, form.adjusted_this(), state);
}

uint32_t check_box_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return direct<check_box_attach>(c, part.adjusted_this(), parent, x, y, flags);
}

uint32_t check_box_part_paint(rc::Cpu& c, ListBoxBase part) {
	const Form form = CheckBox::from_part(part.adjusted_this()).fixed_form();
	return direct<check_box_paint>(c, form);
}

} // namespace civ3::ui

CIV3_ADAPTER(check_box_delete, civ3::ui::check_box_delete);
CIV3_ADAPTER(check_box_surface_delete, civ3::ui::check_box_surface_delete);
CIV3_ADAPTER(check_box_part_delete, civ3::ui::check_box_part_delete);
CIV3_ADAPTER(check_box_slot_58, civ3::ui::check_box_slot_58);
CIV3_ADAPTER(check_box_slot_6c, civ3::ui::check_box_slot_6c);
CIV3_ADAPTER(check_box_slot_70, civ3::ui::check_box_slot_70);
CIV3_ADAPTER(check_box_slot_78, civ3::ui::check_box_slot_78);
CIV3_ADAPTER(check_box_slot_90, civ3::ui::check_box_slot_90);
CIV3_ADAPTER(check_box_slot_98, civ3::ui::check_box_slot_98);
CIV3_ADAPTER(check_box_slot_f0, civ3::ui::check_box_slot_f0);
CIV3_ADAPTER(check_box_part_attach, civ3::ui::check_box_part_attach);
CIV3_ADAPTER(check_box_part_paint, civ3::ui::check_box_part_paint);
