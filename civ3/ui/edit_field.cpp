// The edit field's small methods and the text field group's accessors: the
// field's limit, its line under an offset, its redraws and
// its caret's blink; the group's fields' texts, limits and labels.
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/text_field.h"

#include <cstring>

namespace {

using civ3::TextField;

// The group of up to ten labelled fields (constructor 0x0061f460): its
// fields at +4, their labels (blocks of the heap) at +0x2c and their
// limits at +0x54.
constexpr uint32_t group_parts = 0x4, group_labels = 0x2c, group_limits = 0x54, group_size = 10;

// The caret's blink, which its timer turns over (0 or 1).
constexpr uint32_t field_blink = 0x1970;
// The first of its lines it shows.
constexpr uint32_t field_first_line = 0xb00;

uint32_t redraw(rc::Cpu& c, uint32_t field) { return civ3::call_virtual(c, field, TextField::redraw); }

} // namespace

// The field's limit set to `limit` characters: a new buffer of the limit
// and a byte, where the old one's first min(old limit, limit) + 1 bytes are
// copied (cutting a longer text without its NUL) before it is freed.
CIV3_THISCALL(text_field_set_limit, 1) {
	const TextField f(c, c.ecx);
	const uint32_t limit = A(0), old_limit = f.length();
	if (limit == old_limit) return limit;
	const uint32_t old = f.text().get();
	f.length() = limit;
	const uint32_t buffer = civ3::direct<civ3::crt::malloc>(c, limit + 1).addr;
	f.text().set(buffer);
	rc::wr8(c.mem, buffer, 0);
	if (!old) {
		rc::wr8(c.mem, f.text().get(), 0);
		return f.text().get();
	}
	const uint32_t kept = static_cast<int32_t>(old_limit) < static_cast<int32_t>(f.length().get())
	                          ? old_limit : f.length().get();
	civ3::copy_forward(c, f.text().get(), old, kept + 1);
	civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
	return c.eax;
}

// The index, from the first line shown, of the line of `starts` (`count`
// of them, pointers into the text, ascending) that the text's `offset` is
// in, less one: the first start past it, counted from 0.
CIV3_THISCALL(text_field_line_at, 3) {
	const TextField f(c, c.ecx);
	const uint32_t at = f.text().get() + A(0), starts = A(1);
	const int32_t count = static_cast<int32_t>(A(2));
	int32_t k = 0;
	while (k < count && rc::rd32(c.mem, starts + 4 * static_cast<uint32_t>(k)) <= at) ++k;
	return static_cast<uint32_t>(k - static_cast<int32_t>(rc::rd32(c.mem, f.addr + field_first_line)) - 1);
}

// The field redrawn, for its vtable's slot that takes two arguments.
CIV3_THISCALL(text_field_redraw_2, 2) { return redraw(c, c.ecx); }

// Its caret's timer: the blink turned over and the field redrawn.
CIV3_CDECL(text_field_blink) {
	const uint32_t field = A(0);
	rc::wr32(c.mem, field + field_blink, rc::rd32(c.mem, field + field_blink) == 0);
	return redraw(c, field);
}

// The text of the group's field `index`, or 0 for none.
CIV3_THISCALL(text_field_group_text, 1) {
	const uint32_t part = rc::rd32(c.mem, c.ecx + group_parts + 4 * A(0));
	return part ? TextField(c, part).text().get() : 0;
}

// The limit of every field of the group.
CIV3_THISCALL(text_field_group_set_limits, 1) {
	for (uint32_t k = 0; k < group_size; ++k) rc::wr32(c.mem, c.ecx + group_limits + 4 * k, A(0));
	return A(0);
}

// The label of the group's field `index`: a copy of `text`, or (`text`
// null) the old one emptied. 0, or 4 where the copy's block is not had.
CIV3_THISCALL(text_field_group_set_label, 2) {
	const uint32_t self = c.ecx, text = A(0), slot = self + group_labels + 4 * A(1);
	if (!text) {
		if (const uint32_t label = rc::rd32(c.mem, slot)) rc::wr8(c.mem, label, 0);
		return 0;
	}
	if (const uint32_t old = rc::rd32(c.mem, slot)) civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
	const uint32_t label = civ3::direct<civ3::crt::malloc>(c, n).addr;
	rc::wr32(c.mem, slot, label);
	if (!label) return 4;
	civ3::copy_forward(c, label, text, n);
	return 0;
}

// Its constructor, destructor, creation, focus and Tab.
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(timer_configure_callback);
CIV3_HAND_WRITTEN(timer_start_periodic);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(window_is_focused);
CIV3_HAND_WRITTEN(window_focus_next);
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(text_field_destruct);
CIV3_HAND_WRITTEN(edit_field_delete);

namespace {

// Its colours, frame and padding from the interface's defaults, and the
// rest of its state cleared, as its constructor and destructor leave them.
void defaults(rc::Cpu& c, TextField f) {
	const auto a = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::ui_colors_a + 4 * k)); };
	const auto b = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::ui_colors_b + 4 * k)); };
	f.frame_light() = b(0);
	f.frame_dark() = b(1);
	f.frame_width() = a(1);
	f.padding() = a(2);
	f.background() = a(0);
	f.selected_text() = a(7);
	f.selected_background() = a(6);
	f.modifiers() = 0;
	f.selection() = 0;
	f.caret() = 0;
	f.blink() = 0;
	f.first_shown() = 0;
	f.flags() = 0;
	f.changed() = 0;
}

// The cursor of the system's arrow and I-beam [guess: IDC_IBEAM].
constexpr uint32_t ibeam = 0x7f01;
// Its caret's blink: every 500 ms, at a resolution of 5.
constexpr uint32_t blink_interval = 500, blink_resolution = 5;
// The window's style for a field in a parent of flag 0x1000, and for the
// others.
constexpr uint32_t parent_flag = 0x1000, style_in_flagged = 0x2020, style = 0x102020;
// Its making's error without a parent.
constexpr uint32_t no_parent = 3;

} // namespace

// The constructor (0x00623700): the form's, its scroll bar's and its caret
// timer's, then its vtables, no text and the defaults.
CIV3_THISCALL(text_field_construct, 0) {
	const TextField f(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, f.addr);
	civ3::call_method(c, civ3_scroll_bar_construct, f.addr + TextField::scroll_at);
	civ3::call_method(c, civ3_timer_construct, f.blink_timer().addr);
	f.vtable() = civ3::globals::edit_field_vtable;
	rc::wr32(c.mem, f.addr + TextField::surface_at, civ3::globals::edit_field_surface_vtable);
	f.text().set(0);
	f.length() = 0;
	defaults(c, f);
	return f.addr;
}

// Its text freed and its state the constructor's again (0x006237f0), its
// timer reset and the form's cursor refreshed.
CIV3_THISCALL(text_field_destroy, 0) {
	const TextField f(c, c.ecx);
	if (const uint32_t text = f.text().get()) {
		civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(text));
		f.text().set(0);
	}
	f.length() = 0;
	defaults(c, f);
	civ3::call_method(c, civ3_timer_reset, f.blink_timer().addr);
	return civ3::call_method(c, civ3_form_reset, f.addr);
}

// Its making (0x006238b0) at (x, y) of `width` by `height` in `parent`,
// `tab_out` its flag of that name: 3 without a parent, else the window's
// making's error or 0. An odd width above 1 is made one less. It starts
// with a limit of 10, its surface's markup off, its text style the
// defaults', the I-beam, its caret at its text's end and its blink's timer.
CIV3_THISCALL(text_field_create, 6) {
	const TextField f(c, c.ecx);
	const uint32_t x = A(0), y = A(1), height = A(3), parent = A(4), tab_out = A(5);
	int32_t width = static_cast<int32_t>(A(2));
	civ3::call_method(c, civ3_text_field_destroy, f.addr);
	if (!parent) return no_parent;
	civ3::call_method(c, civ3_text_field_set_limit, f.addr, {10});
	const uint32_t window_style = (civ3::Window(c, parent).flags() & parent_flag) ? style_in_flagged : style;
	if (width > 1 && (width & 1)) --width;
	if (const uint32_t error = civ3::call_method(c, civ3_window_create, f.addr,
	                                             {x, y, static_cast<uint32_t>(width), height, 0, window_style, parent, 0, 0}))
		return error;
	civ3::ui::surface_set_markup(c, civ3::Surface(c, f.addr + TextField::surface_at), 0);
	const auto a = [&](uint32_t k) { return rc::rd32(c.mem, civ3::globals::ui_colors_a + 4 * k); };
	civ3::call_method(c, civ3_surface_set_style0, f.addr + TextField::surface_at,
	                  {rc::rd32(c.mem, civ3::globals::ui_colors_b + 8), a(3), a(4), a(5)});
	civ3::call_method(c, civ3_window_set_cursor, f.addr, {ibeam});
	f.selection() = 0;
	f.caret() = static_cast<int32_t>(std::strlen(civ3::ptr(c, f.text().get())));
	redraw(c, f.addr);
	civ3::call_method(c, civ3_timer_configure_callback, f.blink_timer().addr,
	                  {civ3::entries::text_field_blink, f.addr, blink_interval, blink_resolution});
	redraw(c, f.addr);
	if (tab_out) f.flags() |= TextField::tab_out;
	else f.flags() &= ~TextField::tab_out;
	return 0;
}

// Its slot 0xf0 (0x00625890), as it takes (`has`) or loses the focus: its
// caret's blink started, or stopped and hidden; redrawn.
CIV3_THISCALL(edit_field_set_focus, 1) {
	const TextField f(c, c.ecx);
	if (A(0)) {
		civ3::call_method(c, civ3_timer_start_periodic, f.blink_timer().addr);
	} else {
		civ3::call_method(c, civ3_timer_stop, f.blink_timer().addr);
		f.blink() = 0;
	}
	return redraw(c, f.addr);
}

// Whether it has the focus (0x00625f30), as 0 or 1.
CIV3_THISCALL(edit_field_focused, 0) {
	return civ3::call_method(c, civ3_window_is_focused, c.ecx) != 0;
}

// Its Tab (slot 0x12c, 0x00625ed0): the focus to the next control of its
// parent, but for a field that goes on in its parent's parent from the
// parent's last control, whose parent's list starts again at its first and
// which moves the focus from the parent; nothing without a parent.
CIV3_THISCALL(edit_field_focus_next, 0) {
	const TextField f(c, c.ecx);
	const uint32_t parent = civ3::Window(c, f.addr).parent();
	if (!parent) return parent;
	uint32_t from = f.addr;
	if (f.flags() & TextField::tab_out) {
		const civ3::ControlList controls = civ3::Window(c, parent).controls();
		if (controls.index() == controls.count() - 1) {
			if (controls.count() - 1 >= 0) {
				controls.index() = 0;
				controls.cursor() = static_cast<uint32_t>(controls.first());
			}
			from = parent;
		}
	}
	return civ3::call_method(c, civ3_window_focus_next, from);
}

// The edit field's destructor (0x00483df0) and its scalar deleting destructors
// for the window (0x00483f00) and surface (0x00483f20) vtables.
CIV3_THISCALL(text_field_destruct, 0) {
	const TextField self(c, c.ecx);
	civ3::ui::set_form_vtables(c, self.addr, civ3::globals::edit_field_vtable, civ3::globals::edit_field_surface_vtable);
	civ3::call_method(c, civ3_text_field_destroy, self.addr);
	civ3::call_method(c, civ3_timer_destruct, self.blink_timer().addr);
	civ3::ui::destruct_scroll_bar<true>(c, self.addr + TextField::scroll_at);
	return civ3::call_method(c, civ3_form_destruct, self.addr);
}

CIV3_THISCALL(edit_field_delete, 1) {
	return civ3::ui::delete_with(c, civ3_text_field_destruct, c.ecx, A(0));
}

CIV3_THISCALL(edit_field_surface_delete, 1) {
	return civ3::call_method(c, civ3_edit_field_delete, c.ecx - TextField::surface_at, {A(0)});
}
