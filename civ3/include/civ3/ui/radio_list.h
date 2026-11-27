// The radio list (constructor 0x0061c7e0): a control of rows of which the
// player picks one, each with a picture of whether it is the one, the
// popups' choices of kind 16. An MSVC class with two virtual bases, laid out
// as the check box: the form it is drawn in and its list's part, whose rows
// are a name list.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct RadioListFieldsLayout {
	vptr vbtable;                      // 0x00, radio_list_vbtable: the form at 0x28, the list's part at 0x5a0
	// Its pictures, radio_list_defaults' first three words: a row not
	// chosen, the chosen row and the row under the mouse.
	gaddr<Sprite> images[3];           // 0x04
	Code<void(int32_t), Convention::cdecl> on_row; // 0x10, cdecl, called with the chosen row's index, or null
	Code<void(int32_t), Convention::cdecl> on_choice; // 0x14, cdecl, called with the chosen row's id, or null
	// The text colours of the row under the mouse and of the chosen row:
	// the list part's first colour, from the constructor.
	int32_t hover_color;               // 0x18
	int32_t chosen_color;              // 0x1c
	gaddr<const char> sound;           // 0x20, the mouse's moving onto a row's, radio_list_defaults' fourth word
};
struct RadioListFields : View<RadioListFields, RadioListFieldsLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, images, on_row, on_choice, hover_color, chosen_color, sound)
};

struct RadioListLayout {
	embed<RadioListFields> control;
	intptr_t form_displacement;
	embed<Form> complete_form;         // 0x28, the form in a complete RadioList
	intptr_t part_displacement;
	embed<ListBoxBase> complete_list; // 0x5a0, the list part in a complete RadioList
};
// Original RadioListLayout.images = 0x04.
// Original RadioListLayout.on_row = 0x10.
// Original RadioListLayout.on_choice = 0x14.
// Original RadioListLayout.hover_color = 0x18.
// Original RadioListLayout.chosen_color = 0x1c.
// Original RadioListLayout.sound = 0x20.
// Original RadioListLayout.complete_form = 0x28.
// Original RadioListLayout.complete_list = 0x5a0.
// Original RadioListLayout size = 0x69c.
struct RadioList : View<RadioList, RadioListLayout> {
	using View::View;
	CIV3_FIELDS(control, complete_form, complete_list)
	CIV3_FOR_EACH(CIV3_CONTROL_ACCESSOR, vbtable, images, on_row, on_choice, hover_color, chosen_color, sound)

	static constexpr uint32_t form_at = offsetof(Layout, complete_form), base_at = offsetof(Layout, complete_list);
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(base_at); }
	static RadioList from_form(Form form) { return civ3::containing<RadioList>(form, form_at); }
	static RadioList from_part(ListBoxBase part) { return civ3::containing<RadioList>(part, base_at); }

	// The virtual bases, which the vbtable's entries place.
	Form window() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase base() const { return vbtable().virtual_base<ListBoxBase>(2); }
};

struct RadioListDefaultsLayout {
	gaddr<Sprite> images[3];
	gaddr<const char> sound;
};
// Original RadioListDefaultsLayout.sound = 0xc.
// Original RadioListDefaultsLayout size = 0x10.
struct RadioListDefaults : View<RadioListDefaults, RadioListDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(images, sound)
};

namespace ui {
void radio_list_draw_row(rc::Cpu& c, RadioList self, int32_t row, uint32_t chosen);
uint32_t radio_list_measure(rc::Cpu& c, RadioList self);

uint32_t radio_list_paint(rc::Cpu& c, Form self);
uint32_t radio_list_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t radio_list_mouse_down(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t radio_list_key_down(rc::Cpu& c, Form self, uint32_t key);


uint32_t radio_list_paint(rc::Cpu& c, Form self);
uint32_t radio_list_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t radio_list_mouse_down(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t radio_list_key_down(rc::Cpu& c, Form self, uint32_t key);


// The destructor of the list's own part (0x004259d0), `this` its form: the
// virtual bases' vtables and vtordisps, then the list's reset.
void radio_list_destruct(rc::Cpu& c, Form form);
// The same steps inlined in a caller whose frame is `depth` deep, which the
// reset's call goes below.
void destruct_radio_list(rc::Cpu& c, uint32_t depth, Form form);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::radio_list_destruct, radio_list_destruct);

CIV3_NATIVE(thiscall, civ3::ui::radio_list_paint, radio_list_paint);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_mouse_move, radio_list_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_mouse_down, radio_list_mouse_down);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_key_down, radio_list_key_down);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_measure, radio_list_measure);

CIV3_NATIVE(thiscall, civ3::ui::radio_list_draw_row, radio_list_draw_row);
