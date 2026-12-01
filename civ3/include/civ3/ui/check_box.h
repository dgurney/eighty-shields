#pragma once

#include "civ3/engine/sprites.h"
#include "civ3/ui/list_box.h"
#include "civ3/classes.h"
#include "civ3/word.h"

// Check box control (constructor 0x0061de30). The list part's selected
// field stores the checked rows as a bitmask. The original
// builds its arrays of them (the foreign advisor's, the preferences') with
// the C runtime's vector iterator for classes with virtual bases
// (0x0064bdea), which C++'s member arrays are here.
namespace civ3 {

struct CheckBoxState : ChoiceControl {
	int32_t cursor_row;                 // 0x04
	uint32_t (*on_change)(uint32_t); // 0x08, receives checked-row bitmask
	uint32_t (*on_choose)(uint32_t); // 0x0c, receives checked-row bitmask
	Sprite* images[3];            // 0x10, unchecked, hovered, checked
	CIV3_FIELDS(cursor_row, on_change, on_choose, images)

	Form* window() { return form(); }
	ListBoxBase* base() { return part(); }
	bool any_checked() { return base()->selected != 0; }

	CheckBoxState(Form*, ListBoxBase*);
	~CheckBoxState();
	// 0x0061df70
	void reset_control();
	// 0x0061e130
	int32_t set_text(const char* text, int32_t id, uint32_t checked);
	// 0x0061e1a0 / 0x0061e200 / 0x0061e290 (by id); 0x0061e1d0 / 0x0061e300 / 0x0061e340 (by row)
	void toggle_id(int32_t id);
	void mark_id(int32_t id, uint32_t on);
	uint32_t marked_id(int32_t id);
	void toggle(uint32_t row);
	void mark(uint32_t row, uint32_t on);
	uint32_t marked(uint32_t row);
	// 0x0061e360
	void set_checked(uint32_t mask);
	uint32_t measure();
	uint32_t draw_row(int32_t row, uint32_t checked, uint32_t);
};

struct CheckBox : Form, ListBoxBase, CheckBoxState {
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

	using CheckBoxState::civ3_fields;
	using CheckBoxState::civ3_fields_class;
	using CheckBoxState::for_each_field;
	using CheckBoxState::for_each_layout_field;

	CheckBox() : CheckBoxState(this, this) {}
};

} // namespace civ3

namespace civ3::ui {

uint32_t check_box_press(CheckBoxState* self, int32_t x, int32_t y);
uint32_t check_box_key_down(CheckBoxState* self, uint32_t key);
uint32_t check_box_chosen(CheckBoxState* self, int32_t, int32_t);
Word check_box_paint(CheckBoxState* self);
uint32_t check_box_refresh(CheckBoxState* self, uint32_t);
Word check_box_mouse_move(CheckBoxState* self, int32_t x, int32_t y);
uint32_t check_box_forget_hover(CheckBoxState* self, int32_t, int32_t);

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
