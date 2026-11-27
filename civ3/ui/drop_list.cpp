// The picker's drop list installs its own vtable and places the list box's
// two virtual bases one word farther on. Its form callbacks pass the list
// box's nominal form to base methods, including during destruction.
#include "civ3/ui/native/drop_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/list_part.h"

namespace civ3::ui {

namespace {

DropList drop_list_of(Form form) { return DropList::from_form(form); }

// Base form methods address the control through ListBox::form_at.
Form list_box_form(Form form) {
	return DropList::from_form(form).box().standalone_form();
}

} // namespace

// Restoring the derived vtables precedes destruction of the base at 0x00621fb0.
void drop_list_form_destruct(Form form) {
	const DropList self = drop_list_of(form);
	const Form virtual_form = self.window();
	const ListBoxBase part = self.base();
	self.vtable() = CIV3_VTABLE(drop_list_vtable);
	virtual_form.window().vfptr() = CIV3_VTABLE(drop_list_form_vtable);
	virtual_form.surface().vfptr() = CIV3_VTABLE(drop_list_surface_vtable);
	part.vfptr() = CIV3_VTABLE(drop_list_part_vtable);
	virtual_form.vtordisp() = static_cast<int32_t>(civ3::bytes_of(virtual_form) - civ3::bytes_of(self.fixed_form()));
	part.vtordisp() = static_cast<int32_t>(civ3::bytes_of(part) - civ3::bytes_of(self.fixed_part()));
	self.picker() = nullptr;
	list_box_destruct(list_box_form(form));
}

void drop_list_destruct(DropList self) {
	const Form form = self.fixed_form();
	drop_list_form_destruct(form);
	list_part_destruct(self.fixed_part());
	engine::form_destruct(form);
}

namespace {

DropList delete_drop_list(Form form, uint32_t flags) {
	const DropList self = drop_list_of(form);
	drop_list_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace

uint32_t drop_list_mouse_move(Form form, int32_t x, int32_t y) {
	const DropList self = drop_list_of(form);
	const Window window = self.window().window();
	const Window parent = (*window.parent()).as<Window>();
	parent.focus(self ? window : Window::none());
	return list_box_mouse_move(list_box_form(form), x, y);
}

void drop_list_chosen(Form form, int32_t x, int32_t y) {
	drop_list_of(form).window().window().close();
	list_box_chosen(list_box_form(form), x, y);
}

} // namespace civ3::ui

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
DropList drop_list_delete(Form form, uint32_t flags) {
	return delete_drop_list(form.adjusted_this(), flags);
}

DropList drop_list_surface_delete(Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return delete_drop_list(form.adjusted_this(), flags);
}

DropList drop_list_part_delete(ListBoxBase part, uint32_t flags) {
	const Form form = DropList::from_part(part.adjusted_this()).fixed_form();
	return delete_drop_list(form, flags);
}

gaddr<ScrollBar> drop_list_slot_18(Form form) {
	return control_parent_slot_20(list_box_form(form.adjusted_this()));
}

uint32_t drop_list_slot_1c(Form form, uint32_t value) {
	return control_parent_slot_24(list_box_form(form.adjusted_this()), value);
}

uint32_t drop_list_slot_58(Form form) {
	return list_box_paint(list_box_form(form.adjusted_this()));
}

void drop_list_slot_64(Form form, int32_t delta, int32_t x, int32_t y) {
	list_box_wheel(list_box_form(form.adjusted_this()), delta, x, y);
}

uint32_t drop_list_slot_6c(Form form, int32_t x, int32_t y) {
	return drop_list_mouse_move(form.adjusted_this(), x, y);
}

void drop_list_slot_70(Form form, int32_t x, int32_t y) {
	list_box_forget_hover(list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_78(Form form, int32_t x, int32_t y) {
	return list_box_mouse_down(list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_84(Form form, int32_t x, int32_t y) {
	return list_box_notice_78(list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_90(Form form, uint32_t key) {
	return list_box_key_down(list_box_form(form.adjusted_this()), key);
}

void drop_list_slot_98(Form form, int32_t x, int32_t y) {
	drop_list_chosen(form.adjusted_this(), x, y);
}

uint32_t drop_list_slot_9c(Form form, int32_t x, int32_t y) {
	return list_box_notice_98(list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_e4(Form form, int32_t how, int32_t value) {
	return list_box_form_slot_e8(list_box_form(form.adjusted_this()), how, value);
}

void drop_list_slot_e8(Form form, int32_t how, int32_t value) {
	list_box_scroll(list_box_form(form.adjusted_this()), how, value);
}

uint32_t drop_list_slot_f0(Form, uint32_t state) {
	return engine::engine_noop_argument(state);
}

int32_t drop_list_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return list_box_attach(DropList::from_part(part.adjusted_this()).box().standalone_part(), parent, x, y, flags);
}

uint32_t drop_list_part_paint(ListBoxBase part) {
	const Form form = DropList::from_part(part.adjusted_this()).fixed_form();
	return list_box_paint(list_box_form(form));
}

} // namespace civ3::ui

