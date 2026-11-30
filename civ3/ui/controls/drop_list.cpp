#include "civ3/ui/drop_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/window.h"
#include "civ3/ui/list_part.h"
#include "civ3/raw.h"

namespace civ3::ui {

namespace {

DropList* drop_list_of(Form* form) { return DropList::from_form(form); }

// Base form methods address the control through ListBox::form_at.
Form* list_box_form(Form* form) {
	return DropList::from_form(form)->box()->window();
}

} // namespace

// 0x00621fb0
void drop_list_form_destruct(Form* form) {
	DropList* self = drop_list_of(form);
	self->picker = nullptr;
	list_box_destruct(list_box_form(form));
}

} // namespace civ3::ui

void civ3::DropList::destruct() {
	DropList* self = this;
	Form* form = self->fixed_form();
	ui::drop_list_form_destruct(form);
	ui::list_part_destruct(self->fixed_part());
	engine::form_destruct(form);
}

namespace civ3::ui {

namespace {

DropList* delete_drop_list(Form* form, uint32_t flags) {
	DropList* self = drop_list_of(form);
	self->destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

} // namespace

uint32_t drop_list_mouse_move(Form* form, int32_t x, int32_t y) {
	DropList* self = drop_list_of(form);
	Window* window = self->window();
	Window* parent = static_cast<Window*>(window->parent);
	parent->focus(self ? window : nullptr);
	return list_box_mouse_move(list_box_form(form), x, y);
}

void drop_list_chosen(Form* form, int32_t x, int32_t y) {
	drop_list_of(form)->window()->close();
	list_box_chosen(list_box_form(form), x, y);
}

// The form and list-part thunks undo the construction displacement of their virtual base.
DropList* drop_list_delete(Form* form, uint32_t flags) {
	return delete_drop_list(form, flags);
}

DropList* drop_list_surface_delete(Surface* surface, uint32_t flags) {
	Form* form = Form::from_surface(surface);
	return delete_drop_list(form, flags);
}

DropList* drop_list_part_delete(ListBoxBase* part, uint32_t flags) {
	Form* form = DropList::from_part(part)->fixed_form();
	return delete_drop_list(form, flags);
}

ScrollBar* drop_list_slot_18(Form* form) {
	return static_cast<civ3::Control*>(list_box_form(form))->parent_slot_20();
}

uint32_t drop_list_slot_1c(Form* form, uint32_t value) {
	return static_cast<civ3::Control*>(list_box_form(form))->parent_slot_24(value);
}

uint32_t drop_list_slot_58(Form* form) {
	return list_box_paint(list_box_form(form));
}

void drop_list_slot_64(Form* form, int32_t delta, int32_t x, int32_t y) {
	list_box_wheel(list_box_form(form), delta, x, y);
}

uint32_t drop_list_slot_6c(Form* form, int32_t x, int32_t y) {
	return drop_list_mouse_move(form, x, y);
}

void drop_list_slot_70(Form* form, int32_t x, int32_t y) {
	list_box_forget_hover(list_box_form(form), x, y);
}

uint32_t drop_list_slot_78(Form* form, int32_t x, int32_t y) {
	return list_box_mouse_down(list_box_form(form), x, y);
}

uint32_t drop_list_slot_84(Form* form, int32_t x, int32_t y) {
	return list_box_notice_78(list_box_form(form), x, y);
}

uint32_t drop_list_slot_90(Form* form, uint32_t key) {
	return list_box_key_down(list_box_form(form), key);
}

void drop_list_slot_98(Form* form, int32_t x, int32_t y) {
	drop_list_chosen(form, x, y);
}

uint32_t drop_list_slot_9c(Form* form, int32_t x, int32_t y) {
	return list_box_notice_98(list_box_form(form), x, y);
}

uint32_t drop_list_slot_e4(Form* form, int32_t how, int32_t value) {
	return list_box_form_slot_e8(list_box_form(form), how, value);
}

void drop_list_slot_e8(Form* form, int32_t how, int32_t value) {
	list_box_scroll(list_box_form(form), how, value);
}

uint32_t drop_list_slot_f0(Form*, uint32_t state) {
	return engine::engine_noop_argument(state);
}

int32_t drop_list_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return list_box_attach(DropList::from_part(part)->box()->base(), parent, x, y, flags);
}

uint32_t drop_list_part_paint(ListBoxBase* part) {
	Form* form = DropList::from_part(part)->fixed_form();
	return list_box_paint(list_box_form(form));
}

} // namespace civ3::ui

