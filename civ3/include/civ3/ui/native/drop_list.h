#pragma once

#include "civ3/ui/list_box.h"

namespace civ3 {

struct Picker;

// The picker slot at +0x60 and the virtual bases at +0x68 and +0x5e0
// appear together in the drop list's destructor (0x00621fb0).
struct DropListLayout {
	embed<ListBoxFields> control;
	gaddr<Picker> picker;
};
// Original DropListLayout.vbtable = 4.
// Original DropListLayout.picker = 0x60.
struct DropList : View<DropList, DropListLayout> {
	using View::View;
	CIV3_FIELDS(control, picker)
	CIV3_FOR_EACH(CIV3_CONTROL_ACCESSOR, vtable, vbtable)
	static constexpr uint32_t form_at = offsetof(CompleteListControl<DropListLayout>, form),
	                          base_at = offsetof(CompleteListControl<DropListLayout>, part);
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(base_at); }
	static DropList from_form(Form form) { return civ3::containing<DropList>(form, form_at); }
	static DropList from_part(ListBoxBase part) { return civ3::containing<DropList>(part, base_at); }
	ListBox box() const { return as<ListBox>(); }
	Form window() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase base() const { return vbtable().virtual_base<ListBoxBase>(2); }
};

} // namespace civ3

namespace civ3::ui {

void drop_list_destruct(rc::Cpu& c, DropList self);
void drop_list_form_destruct(rc::Cpu& c, Form form);
uint32_t drop_list_mouse_move(rc::Cpu& c, Form form, int32_t x, int32_t y);
void drop_list_chosen(rc::Cpu& c, Form form, int32_t x, int32_t y);

DropList drop_list_delete(rc::Cpu& c, Form form, uint32_t flags);
DropList drop_list_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
DropList drop_list_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags);
gaddr<ScrollBar> drop_list_slot_18(rc::Cpu& c, Form form);
uint32_t drop_list_slot_1c(rc::Cpu& c, Form form, uint32_t value);
uint32_t drop_list_slot_58(rc::Cpu& c, Form form);
void drop_list_slot_64(rc::Cpu& c, Form form, int32_t delta, int32_t x, int32_t y);
uint32_t drop_list_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y);
void drop_list_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t drop_list_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t drop_list_slot_84(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t drop_list_slot_90(rc::Cpu& c, Form form, uint32_t key);
void drop_list_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t drop_list_slot_9c(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t drop_list_slot_e4(rc::Cpu& c, Form form, int32_t how, int32_t value);
void drop_list_slot_e8(rc::Cpu& c, Form form, int32_t how, int32_t value);
uint32_t drop_list_slot_f0(rc::Cpu& c, Form, uint32_t state);
int32_t drop_list_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t drop_list_part_paint(rc::Cpu& c, ListBoxBase part);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::drop_list_destruct, drop_list_destruct);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_form_destruct, drop_list_form_destruct);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_mouse_move, drop_list_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_chosen, drop_list_chosen);

CIV3_NATIVE(thiscall, civ3::ui::drop_list_delete, drop_list_delete);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_surface_delete, drop_list_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_part_delete, drop_list_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_18, drop_list_slot_18);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_1c, drop_list_slot_1c);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_58, drop_list_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_64, drop_list_slot_64);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_6c, drop_list_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_70, drop_list_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_78, drop_list_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_84, drop_list_slot_84);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_90, drop_list_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_98, drop_list_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_9c, drop_list_slot_9c);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_e4, drop_list_slot_e4);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_e8, drop_list_slot_e8);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_f0, drop_list_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_part_attach, drop_list_part_attach);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_part_paint, drop_list_part_paint);
