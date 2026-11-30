#pragma once

#include "civ3/engine/sprites.h"
#include "civ3/guest/code.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

// Check box control (constructor 0x0061de30): virtual bases Form and ListBoxBase;
// base().selected() stores the checked rows as a bitmask.
namespace civ3 {

struct CheckBox : virtual Form, virtual ListBoxBase {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	Vtable part_class() const override;
	void delete_instance(uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	void paint() override;
	void set_focus(uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t attach_to(Window*, int32_t, int32_t, uint32_t) override;
	int32_t cursor_row;                 // 0x04
	Code<uint32_t(uint32_t)> on_change; // 0x08, receives checked-row bitmask
	Code<uint32_t(uint32_t)> on_choose; // 0x0c, receives checked-row bitmask
	Sprite* images[3];            // 0x10, unchecked, hovered, checked
	CIV3_FIELDS(cursor_row, on_change, on_choose, images)

	Form* fixed_form() { return this; }
	ListBoxBase* fixed_part() { return this; }
	static CheckBox* from_form(Form* form) { return dynamic_cast<CheckBox*>(form); }
	static CheckBox* from_part(ListBoxBase* part) { return dynamic_cast<CheckBox*>(part); }

	Form* window() { return this; }
	ListBoxBase* base() { return this; }
	bool any_checked() { return base()->selected != 0; }
};

namespace ui {

// 0x0061de30
CheckBox* check_box_construct(CheckBox* self, uint32_t most_derived);

// 0x0061df10
void check_box_destruct(Form* self);
void check_box_complete_destruct(CheckBox* self);

// 0x0061df70
void check_box_reset(CheckBox* self);

// 0x0061e130
int32_t check_box_set_text(CheckBox* self, const char* text, int32_t id, uint32_t checked);

// 0x0061e1a0 / 0x0061e200 / 0x0061e290 (by id); 0x0061e1d0 / 0x0061e300 / 0x0061e340 (by row)
void check_box_toggle_id(CheckBox* self, int32_t id);
void check_box_mark_id(CheckBox* self, int32_t id, uint32_t on);
uint32_t check_box_marked_id(CheckBox* self, int32_t id);
void check_box_toggle(CheckBox* self, uint32_t row);
void check_box_mark(CheckBox* self, uint32_t row, uint32_t on);
uint32_t check_box_marked(CheckBox* self, uint32_t row);

// 0x0061e360
void check_box_set_checked(CheckBox* self, uint32_t mask);

uint32_t check_box_measure(CheckBox* self);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t check_box_press(Form* self, int32_t x, int32_t y);
uint32_t check_box_key_down(Form* self, uint32_t key);
uint32_t check_box_chosen(Form* self, int32_t, int32_t);
Word check_box_paint(Form* self);
uint32_t check_box_refresh(Form* self, uint32_t);
Word check_box_mouse_move(Form* self, int32_t x, int32_t y);
uint32_t check_box_forget_hover(Form* self, int32_t, int32_t);
uint32_t check_box_draw_row(CheckBox* box, int32_t row, uint32_t checked, uint32_t);

CheckBox* check_box_delete(Form* form, uint32_t flags);
CheckBox* check_box_surface_delete(Surface* surface, uint32_t flags);
CheckBox* check_box_part_delete(ListBoxBase* part, uint32_t flags);
Word check_box_slot_58(Form* form);
Word check_box_slot_6c(Form* form, int32_t x, int32_t y);
uint32_t check_box_slot_70(Form* form, int32_t x, int32_t y);
uint32_t check_box_slot_78(Form* form, int32_t x, int32_t y);
uint32_t check_box_slot_90(Form* form, uint32_t key);
uint32_t check_box_slot_98(Form* form, int32_t x, int32_t y);
uint32_t check_box_slot_f0(Form* form, uint32_t state);
uint32_t check_box_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);
Word check_box_part_paint(ListBoxBase* part);

} // namespace civ3::ui
