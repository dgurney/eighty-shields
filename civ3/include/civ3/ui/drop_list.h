#pragma once

#include "civ3/ui/list_box.h"

namespace civ3 {

struct Picker;

// The picker slot at +0x60 and the virtual bases at +0x68 and +0x5e0
// appear together in the drop list's destructor (0x00621fb0).
struct DropList {
	ListBoxFields control;
	Picker* picker;
	CIV3_FIELDS(control, picker)
	CIV3_FOR_EACH(CIV3_CONTROL_ACCESSOR, vtable, vbtable)
	static const uint32_t form_at, base_at;
	Form* fixed_form() const { return civ3::member_at<Form*>(*this, form_at); }
	ListBoxBase* fixed_part() const { return civ3::member_at<ListBoxBase*>(*this, base_at); }
	static DropList* from_form(Form* form) { return civ3::containing<DropList*>(form, form_at); }
	static DropList* from_part(ListBoxBase* part) { return civ3::containing<DropList*>(part, base_at); }
	ListBox* box() const { return civ3::cast<ListBox*>(this); }
	Form* window() { return civ3::virtual_base<Form*>(&vbtable(), 1); }
	ListBoxBase* base() { return civ3::virtual_base<ListBoxBase*>(&vbtable(), 2); }
};
inline constexpr uint32_t DropList::form_at = offsetof(CompleteListControl<DropList>, form);
inline constexpr uint32_t DropList::base_at = offsetof(CompleteListControl<DropList>, part);

} // namespace civ3

namespace civ3::ui {

void drop_list_destruct(DropList* self);
void drop_list_form_destruct(Form* form);
uint32_t drop_list_mouse_move(Form* form, int32_t x, int32_t y);
void drop_list_chosen(Form* form, int32_t x, int32_t y);

DropList* drop_list_delete(Form* form, uint32_t flags);
DropList* drop_list_surface_delete(Surface* surface, uint32_t flags);
DropList* drop_list_part_delete(ListBoxBase* part, uint32_t flags);
ScrollBar* drop_list_slot_18(Form* form);
uint32_t drop_list_slot_1c(Form* form, uint32_t value);
uint32_t drop_list_slot_58(Form* form);
void drop_list_slot_64(Form* form, int32_t delta, int32_t x, int32_t y);
uint32_t drop_list_slot_6c(Form* form, int32_t x, int32_t y);
void drop_list_slot_70(Form* form, int32_t x, int32_t y);
uint32_t drop_list_slot_78(Form* form, int32_t x, int32_t y);
uint32_t drop_list_slot_84(Form* form, int32_t x, int32_t y);
uint32_t drop_list_slot_90(Form* form, uint32_t key);
void drop_list_slot_98(Form* form, int32_t x, int32_t y);
uint32_t drop_list_slot_9c(Form* form, int32_t x, int32_t y);
uint32_t drop_list_slot_e4(Form* form, int32_t how, int32_t value);
void drop_list_slot_e8(Form* form, int32_t how, int32_t value);
uint32_t drop_list_slot_f0(Form*, uint32_t state);
int32_t drop_list_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);
uint32_t drop_list_part_paint(ListBoxBase* part);

} // namespace civ3::ui
