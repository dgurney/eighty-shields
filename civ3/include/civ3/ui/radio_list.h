#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"
#include "civ3/ui/check_box.h"

// The radio list (constructor 0x0061c7e0): a control of rows of which the
// player picks one, each with a picture of whether it is the one, the
// popups' choices of kind 16. An MSVC class with two virtual bases, laid out
// as the check box: the form it is drawn in and its list's part, whose rows
// are a name list.
namespace civ3 {

struct RadioList : virtual Form, virtual ListBoxBase {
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
	// Its pictures, radio_list_defaults' first three words: a row not
	// chosen, the chosen row and the row under the mouse.
	Sprite* images[3];           // 0x04
	Code<void(int32_t)> on_row; // 0x10, cdecl, called with the chosen row's index, or null
	Code<void(int32_t)> on_choice; // 0x14, cdecl, called with the chosen row's id, or null
	// The text colours of the row under the mouse and of the chosen row:
	// the list part's first colour, from the constructor.
	int32_t hover_color;               // 0x18
	int32_t chosen_color;              // 0x1c
	const char* sound;           // 0x20, the mouse's moving onto a row's, radio_list_defaults' fourth word
	CIV3_FIELDS(images, on_row, on_choice, hover_color, chosen_color, sound)

	Form* fixed_form() { return this; }
	ListBoxBase* fixed_part() { return this; }
	static RadioList* from_form(Form* form) { return dynamic_cast<RadioList*>(form); }
	static RadioList* from_part(ListBoxBase* part) { return dynamic_cast<RadioList*>(part); }

	// The virtual bases.
	Form* window() { return this; }
	ListBoxBase* base() { return this; }
};

struct RadioListDefaults {
	Sprite* images[3];
	const char* sound;
	CIV3_FIELDS(images, sound)
};

namespace ui {
void radio_list_draw_row(RadioList* self, int32_t row, uint32_t chosen);
uint32_t radio_list_measure(RadioList* self);

uint32_t radio_list_paint(Form* self);
uint32_t radio_list_mouse_move(Form* self, int32_t x, int32_t y);
uint32_t radio_list_mouse_down(Form* self, int32_t x, int32_t y);
uint32_t radio_list_key_down(Form* self, uint32_t key);
void radio_list_destruct(Form* form); // 0x004259d0

} // namespace ui
} // namespace civ3

namespace civ3::ui {

RadioList* radio_list_construct(RadioList* self, uint32_t most_derived);
uint32_t radio_list_reset(RadioList* self);
uint32_t radio_list_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);
uint32_t check_box_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_chosen(Form* form, int32_t x, int32_t y);
uint32_t radio_list_refresh(Form* form, uint32_t unused);
uint32_t radio_list_forget_hover(Form* form, int32_t x, int32_t y);

RadioList* radio_list_delete(Form* form, uint32_t flags);
RadioList* radio_list_surface_delete(Surface* surface, uint32_t flags);
RadioList* radio_list_part_delete(ListBoxBase* part, uint32_t flags);
uint32_t radio_list_slot_58(Form* form);
uint32_t radio_list_slot_6c(Form* form, int32_t x, int32_t y);
uint32_t radio_list_slot_70(Form* form, int32_t x, int32_t y);
uint32_t radio_list_slot_78(Form* form, int32_t x, int32_t y);
uint32_t radio_list_slot_90(Form* form, uint32_t key);
uint32_t radio_list_slot_98(Form* form, int32_t x, int32_t y);
uint32_t radio_list_slot_f0(Form* form, uint32_t state);
uint32_t radio_list_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_part_paint(ListBoxBase* part);

} // namespace civ3::ui
