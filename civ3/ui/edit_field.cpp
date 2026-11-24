#include "civ3/ui/native/text_field_group.h"
// The edit field's small methods and the text field group's accessors: the
// field's limit, its line under an offset, its redraws and
// its caret's blink; the group's fields' texts, limits and labels.
#include "civ3/ui/native/edit_field.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/text_field.h"

#include <cstring>

using civ3::TextField;

// The field's limit set to `limit` characters: a new buffer of the limit
// and a byte, where the old one's first min(old limit, limit) + 1 bytes are
// copied (cutting a longer text without its NUL) before it is freed.
uint32_t civ3::ui::text_field_set_limit(rc::Cpu& c, TextField f, uint32_t limit) {
	const uint32_t old_limit = f.length();
	if (limit == old_limit) return limit;
	const uint32_t old = f.text().get();
	f.length() = limit;
	const uint32_t buffer = civ3::direct<civ3::crt::malloc>(c, limit + 1).addr;
	f.text().set(buffer);
	Bytes(c, buffer).at<uint8_t>(0) = 0;
	if (!old) {
		Bytes(f.text()).at<uint8_t>(0) = 0;
		return f.text().get();
	}
	const uint32_t kept = static_cast<int32_t>(old_limit) < static_cast<int32_t>(f.length().get())
	                          ? old_limit : f.length().get();
	Bytes(f.text()).copy_forward(c, Bytes(c, old), kept + 1);
	civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
	return previous_result(c);
}
CIV3_ADAPTER(text_field_set_limit, civ3::ui::text_field_set_limit);

// The index, from the first line shown, of the line of `starts` (`count`
// of them, pointers into the text, ascending) that the text's `offset` is
// in, less one: the first start past it, counted from 0.
int32_t civ3::ui::text_field_line_at(rc::Cpu& c, TextField f, int32_t offset,
	gaddr<gaddr<const char>> lines, int32_t count) {
	const uint32_t at = f.text().get() + static_cast<uint32_t>(offset);
	const Bytes starts(c, lines);
	int32_t k = 0;
	while (k < count && starts.at<gaddr<const char>>(4 * static_cast<uint32_t>(k)).get() <= at) ++k;
	return k - f.scroll_bar().position() - 1;
}
CIV3_ADAPTER(text_field_line_at, civ3::ui::text_field_line_at);

// The field redrawn, for its vtable's slot that takes two arguments.
uint32_t civ3::ui::text_field_redraw_2(rc::Cpu& c, TextField self, uint32_t, uint32_t) {
	return self.redraw_field(c);
}
CIV3_ADAPTER(text_field_redraw_2, civ3::ui::text_field_redraw_2);

// Its caret's timer: the blink turned over and the field redrawn.
uint32_t civ3::ui::text_field_blink(rc::Cpu& c, TextField field) {
	field.blink() = field.blink() == 0;
	return field.redraw_field(c);
}
CIV3_ADAPTER(text_field_blink, civ3::ui::text_field_blink);

// The text of the group's field `index`, or 0 for none.
civ3::gaddr<const char> civ3::ui::text_field_group_text(rc::Cpu&, TextFieldGroup self, uint32_t index) {
	const Ptr<TextField> field = self.fields()[index];
	return field ? gaddr<const char>(field->text().get()) : gaddr<const char>{};
}
CIV3_ADAPTER(text_field_group_text, civ3::ui::text_field_group_text);

// The limit of every field of the group.
uint32_t civ3::ui::text_field_group_set_limits(rc::Cpu&, TextFieldGroup self, uint32_t limit) {
	for (uint32_t k = 0; k < TextFieldGroup::count; ++k) self.limits()[k] = limit;
	return limit;
}
CIV3_ADAPTER(text_field_group_set_limits, civ3::ui::text_field_group_set_limits);

// The label of the group's field `index`: a copy of `text`, or (`text`
// null) the old one emptied. 0, or 4 where the copy's block is not had.
uint32_t civ3::ui::text_field_group_set_label(rc::Cpu& c, TextFieldGroup self, gaddr<const char> text, uint32_t index) {
	const Ptr<Field<const char>> slot = self.labels()[index];
	if (!text.addr) {
		if (slot) Bytes(slot).at<int8_t>(0) = 0;
		return 0;
	}
	if (slot) direct<crt::free>(c, slot.get());
	const Bytes source(c, text);
	const uint32_t bytes = static_cast<uint32_t>(source.str().size()) + 1;
	const gaddr<void> label = direct<crt::malloc>(c, bytes);
	slot.set(label.addr);
	if (!label.addr) return 4;
	Bytes(c, label).copy_forward(c, source, bytes);
	return 0;
}
CIV3_ADAPTER(text_field_group_set_label, civ3::ui::text_field_group_set_label);

// Its constructor, destructor, creation, focus and Tab.

namespace {

// Its colours, frame and padding from the interface's defaults, and the
// rest of its state cleared, as its constructor and destructor leave them.
void defaults(rc::Cpu& c, TextField f) {
	const civ3::edit_field::EditFieldStyle style = civ3::edit_field::the_edit_field_style(c);
	const civ3::edit_field::EditFieldColors colors = civ3::edit_field::the_edit_field_colors(c);
	f.frame_light() = colors.frame_light().get();
	f.frame_dark() = colors.frame_dark().get();
	f.frame_width() = style.frame_width().get();
	f.padding() = style.padding().get();
	f.background() = style.background().get();
	f.selected_text() = style.selected_text().get();
	f.selected_background() = style.selected_background().get();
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
civ3::TextField civ3::ui::text_field_construct(rc::Cpu& c, const civ3::TextField f) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, f.addr));
	civ3::direct<civ3::ui::scroll_bar_construct>(c, f.scroll_bar());
	civ3::direct<civ3::engine::timer_construct>(c, f.blink_timer());
	f.vtable() = CIV3_VTABLE(edit_field_vtable).addr;
	f.form().surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable).addr;
	f.text().set(0);
	f.length() = 0;
	defaults(c, f);
	return f;
}
CIV3_ADAPTER(text_field_construct, civ3::ui::text_field_construct);

// Its text freed and its state the constructor's again (0x006237f0), its
// timer reset and the form's cursor refreshed.
uint32_t civ3::ui::text_field_destroy(rc::Cpu& c, const civ3::TextField f) {
	if (const uint32_t text = f.text().get()) {
		civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(text));
		f.text().set(0);
	}
	f.length() = 0;
	defaults(c, f);
	civ3::direct<civ3::engine::timer_reset>(c, f.blink_timer());
	return civ3::direct<civ3::engine::form_reset>(c, civ3::Form(c, f.addr));
}
CIV3_ADAPTER(text_field_destroy, civ3::ui::text_field_destroy);

// Its making (0x006238b0) at (x, y) of `width` by `height` in `parent`,
// `tab_out` its flag of that name: 3 without a parent, else the window's
// making's error or 0. An odd width above 1 is made one less. It starts
// with a limit of 10, its surface's markup off, its text style the
// defaults', the I-beam, its caret at its text's end and its blink's timer.
uint32_t civ3::ui::text_field_create(rc::Cpu& c, const civ3::TextField f, const uint32_t x, const uint32_t y, int32_t width, const uint32_t height, const uint32_t parent, const uint32_t tab_out) {
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, f.addr));
	if (!parent) return no_parent;
	civ3::direct<civ3::ui::text_field_set_limit>(c, civ3::TextField(c, f.addr), 10);
	const uint32_t window_style = (civ3::Window(c, parent).flags() & parent_flag) ? style_in_flagged : style;
	if (width > 1 && (width & 1)) --width;
	if (const uint32_t error = civ3::direct<civ3::engine::window_create>(c, civ3::Form(c, f.addr),
		static_cast<int32_t>(x), static_cast<int32_t>(y), width, static_cast<int32_t>(height), 0, window_style,
		civ3::Window(c, parent), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0)))
		return error;
	civ3::ui::surface_set_markup(c, f.form().surface(), 0);
	const edit_field::EditFieldStyle styles = edit_field::the_edit_field_style(c);
	const edit_field::EditFieldColors colors = edit_field::the_edit_field_colors(c);
	civ3::direct<civ3::engine::surface_set_style0>(c, f.form().surface(),
		static_cast<uint32_t>(colors.text().get()), static_cast<uint32_t>(styles.text_shadow().get()),
		static_cast<uint32_t>(styles.shadow_dx().get()), static_cast<uint32_t>(styles.shadow_dy().get()));
	civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, f.addr), static_cast<int32_t>(ibeam));
	f.selection() = 0;
	f.caret() = static_cast<int32_t>(civ3::Bytes(f.text()).str().size());
	f.redraw_field(c);
	civ3::direct<civ3::engine::timer_configure_callback>(c, f.blink_timer(),
		civ3::TimerCallback(code_of<&text_field_blink>().addr), f.addr, blink_interval, blink_resolution);
	f.redraw_field(c);
	if (tab_out) f.flags() |= TextField::tab_out;
	else f.flags() &= ~TextField::tab_out;
	return 0;
}
CIV3_ADAPTER(text_field_create, civ3::ui::text_field_create);

// Its slot 0xf0 (0x00625890), as it takes (`has`) or loses the focus: its
// caret's blink started, or stopped and hidden; redrawn.
void civ3::ui::edit_field_set_focus(rc::Cpu& c, TextField f, uint32_t has_focus) {
	if (has_focus) {
		civ3::direct<civ3::engine::timer_start_periodic>(c, f.blink_timer());
	} else {
		civ3::direct<civ3::engine::timer_stop>(c, f.blink_timer());
		f.blink() = 0;
	}
	f.redraw_field(c);
}
CIV3_ADAPTER(edit_field_set_focus, civ3::ui::edit_field_set_focus);

// Whether it has the focus (0x00625f30), as 0 or 1.
bool civ3::ui::edit_field_focused(rc::Cpu& c, TextField f) {
	return direct<engine::window_is_focused>(c, f.form().window()) != 0;
}
CIV3_ADAPTER(edit_field_focused, civ3::ui::edit_field_focused);

// Its Tab (slot 0x12c, 0x00625ed0): the focus to the next control of its
// parent, but for a field that goes on in its parent's parent from the
// parent's last control, whose parent's list starts again at its first and
// which moves the focus from the parent; nothing without a parent.
uint32_t civ3::ui::edit_field_focus_next(rc::Cpu& c, const civ3::TextField f) {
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
	return (civ3::direct<civ3::engine::window_focus_next>(c, civ3::Window(c, from)), civ3::previous_result(c));
}
CIV3_ADAPTER(edit_field_focus_next, civ3::ui::edit_field_focus_next);

// The edit field's destructor (0x00483df0) and its scalar deleting destructors
// for the window (0x00483f00) and surface (0x00483f20) vtables.
uint32_t civ3::ui::text_field_destruct(rc::Cpu& c, const civ3::TextField self) {
	civ3::ui::set_form_vtables(self.form(), CIV3_VTABLE(edit_field_vtable), CIV3_VTABLE(edit_field_surface_vtable));
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, self.addr));
	civ3::direct<civ3::engine::timer_destruct>(c, self.blink_timer());
	civ3::ui::destruct_scroll_bar<true>(c, self.scroll_bar().addr);
	return civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}
CIV3_ADAPTER(text_field_destruct, civ3::ui::text_field_destruct);

civ3::TextField civ3::ui::edit_field_delete(rc::Cpu& c, TextField field, uint32_t flags) {
	direct<text_field_destruct>(c, field);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(field.addr));
	return field;
}
CIV3_ADAPTER(edit_field_delete, civ3::ui::edit_field_delete);

civ3::TextField civ3::ui::edit_field_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<edit_field_delete>(c, TextField(c, Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(edit_field_surface_delete, civ3::ui::edit_field_surface_delete);
