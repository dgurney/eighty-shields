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
void drop_list_form_destruct(rc::Cpu& c, Form form) {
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
	direct<list_box_destruct>(c, list_box_form(form));
}

void drop_list_destruct(rc::Cpu& c, DropList self) {
	const Form form = self.fixed_form();
	drop_list_form_destruct(c, form);
	direct<list_part_destruct>(c, self.fixed_part());
	direct<engine::form_destruct>(c, form);
}

namespace {

DropList delete_drop_list(rc::Cpu& c, Form form, uint32_t flags) {
	const DropList self = drop_list_of(form);
	drop_list_destruct(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

} // namespace

uint32_t drop_list_mouse_move(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	const DropList self = drop_list_of(form);
	const Window window = self.window().window();
	const Window parent = (*window.parent()).as<Window>();
	parent.focus(c, self ? window : Window::none(c));
	return direct<list_box_mouse_move>(c, list_box_form(form), x, y);
}

void drop_list_chosen(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	drop_list_of(form).window().window().close(c);
	direct<list_box_chosen>(c, list_box_form(form), x, y);
}

} // namespace civ3::ui

CIV3_ADAPTER(drop_list_form_destruct, civ3::ui::drop_list_form_destruct);
CIV3_ADAPTER(drop_list_destruct, civ3::ui::drop_list_destruct);
CIV3_ADAPTER(drop_list_mouse_move, civ3::ui::drop_list_mouse_move);
CIV3_ADAPTER(drop_list_chosen, civ3::ui::drop_list_chosen);

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
DropList drop_list_delete(rc::Cpu& c, Form form, uint32_t flags) {
	return delete_drop_list(c, form.adjusted_this(), flags);
}

DropList drop_list_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return delete_drop_list(c, form.adjusted_this(), flags);
}

DropList drop_list_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags) {
	const Form form = DropList::from_part(part.adjusted_this()).fixed_form();
	return delete_drop_list(c, form, flags);
}

gaddr<ScrollBar> drop_list_slot_18(rc::Cpu& c, Form form) {
	return direct<control_parent_slot_20>(c, list_box_form(form.adjusted_this()));
}

uint32_t drop_list_slot_1c(rc::Cpu& c, Form form, uint32_t value) {
	return direct<control_parent_slot_24>(c, list_box_form(form.adjusted_this()), value);
}

uint32_t drop_list_slot_58(rc::Cpu& c, Form form) {
	return direct<list_box_paint>(c, list_box_form(form.adjusted_this()));
}

void drop_list_slot_64(rc::Cpu& c, Form form, int32_t delta, int32_t x, int32_t y) {
	direct<list_box_wheel>(c, list_box_form(form.adjusted_this()), delta, x, y);
}

uint32_t drop_list_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<drop_list_mouse_move>(c, form.adjusted_this(), x, y);
}

void drop_list_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	direct<list_box_forget_hover>(c, list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_mouse_down>(c, list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_84(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_notice_78>(c, list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_90(rc::Cpu& c, Form form, uint32_t key) {
	return direct<list_box_key_down>(c, list_box_form(form.adjusted_this()), key);
}

void drop_list_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	direct<drop_list_chosen>(c, form.adjusted_this(), x, y);
}

uint32_t drop_list_slot_9c(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_notice_98>(c, list_box_form(form.adjusted_this()), x, y);
}

uint32_t drop_list_slot_e4(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	return direct<list_box_form_slot_e8>(c, list_box_form(form.adjusted_this()), how, value);
}

void drop_list_slot_e8(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	direct<list_box_scroll>(c, list_box_form(form.adjusted_this()), how, value);
}

uint32_t drop_list_slot_f0(rc::Cpu& c, Form, uint32_t state) {
	return direct<engine::engine_noop_argument>(c, state);
}

int32_t drop_list_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return direct<list_box_attach>(c, DropList::from_part(part.adjusted_this()).box().standalone_part(), parent, x, y, flags);
}

uint32_t drop_list_part_paint(rc::Cpu& c, ListBoxBase part) {
	const Form form = DropList::from_part(part.adjusted_this()).fixed_form();
	return direct<list_box_paint>(c, list_box_form(form));
}

} // namespace civ3::ui

CIV3_ADAPTER(drop_list_delete, civ3::ui::drop_list_delete);
CIV3_ADAPTER(drop_list_surface_delete, civ3::ui::drop_list_surface_delete);
CIV3_ADAPTER(drop_list_part_delete, civ3::ui::drop_list_part_delete);
CIV3_ADAPTER(drop_list_slot_18, civ3::ui::drop_list_slot_18);
CIV3_ADAPTER(drop_list_slot_1c, civ3::ui::drop_list_slot_1c);
CIV3_ADAPTER(drop_list_slot_58, civ3::ui::drop_list_slot_58);
CIV3_ADAPTER(drop_list_slot_64, civ3::ui::drop_list_slot_64);
CIV3_ADAPTER(drop_list_slot_6c, civ3::ui::drop_list_slot_6c);
CIV3_ADAPTER(drop_list_slot_70, civ3::ui::drop_list_slot_70);
CIV3_ADAPTER(drop_list_slot_78, civ3::ui::drop_list_slot_78);
CIV3_ADAPTER(drop_list_slot_84, civ3::ui::drop_list_slot_84);
CIV3_ADAPTER(drop_list_slot_90, civ3::ui::drop_list_slot_90);
CIV3_ADAPTER(drop_list_slot_98, civ3::ui::drop_list_slot_98);
CIV3_ADAPTER(drop_list_slot_9c, civ3::ui::drop_list_slot_9c);
CIV3_ADAPTER(drop_list_slot_e4, civ3::ui::drop_list_slot_e4);
CIV3_ADAPTER(drop_list_slot_e8, civ3::ui::drop_list_slot_e8);
CIV3_ADAPTER(drop_list_slot_f0, civ3::ui::drop_list_slot_f0);
CIV3_ADAPTER(drop_list_part_attach, civ3::ui::drop_list_part_attach);
CIV3_ADAPTER(drop_list_part_paint, civ3::ui::drop_list_part_paint);
