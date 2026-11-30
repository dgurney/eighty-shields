#pragma once

#include "civ3/ui/list_box.h"

namespace civ3 {

struct Picker;

// The picker slot at +0x60 and the virtual bases at +0x68 and +0x5e0
// appear together in the drop list's destructor (0x00621fb0).
struct DropList : ListBox {
	Vtable list_box_class() const override;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	Vtable part_class() const override;
	Window* inherited_scroll_bar() override;
	Window* detach_scroll_bar(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	void paint() override;
	void set_focus(uint32_t) override;
	void right_double_click(uint32_t, uint32_t) override;
	void right_down(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t attach_to(Window*, int32_t, int32_t, uint32_t) override;
	Picker* picker; // 0x60, owner notified on a choice
	CIV3_FIELDS(picker)
	Form* fixed_form() { return this; }
	ListBoxBase* fixed_part() { return this; }
	static DropList* from_form(Form* form) { return dynamic_cast<DropList*>(form); }
	static DropList* from_part(ListBoxBase* part) { return dynamic_cast<DropList*>(part); }
	ListBox* box() { return this; }
};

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
