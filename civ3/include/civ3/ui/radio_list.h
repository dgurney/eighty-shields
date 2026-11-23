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

struct RadioListLayout {
	uint32_t vbtable;                  // 0x00, radio_list_vbtable: the form at 0x28, the list's part at 0x5a0
	// Its pictures, radio_list_defaults' first three words: a row not
	// chosen, the chosen row and the row under the mouse.
	uint32_t images[3];                // 0x04
	uint32_t on_row;                   // 0x10, cdecl, called with the chosen row's index, or null
	uint32_t on_choice;                // 0x14, cdecl, called with the chosen row's id, or null
	// The text colours of the row under the mouse and of the chosen row:
	// the list part's first colour, from the constructor.
	int32_t hover_color;               // 0x18
	int32_t chosen_color;              // 0x1c
	gaddr<const char> sound;           // 0x20, the mouse's moving onto a row's, radio_list_defaults' fourth word
	uint8_t pad0[0x69c - 0x24];
};
static_assert(offsetof(RadioListLayout, images) == 0x04);
static_assert(offsetof(RadioListLayout, on_row) == 0x10);
static_assert(offsetof(RadioListLayout, on_choice) == 0x14);
static_assert(offsetof(RadioListLayout, hover_color) == 0x18);
static_assert(offsetof(RadioListLayout, chosen_color) == 0x1c);
static_assert(offsetof(RadioListLayout, sound) == 0x20);
static_assert(sizeof(RadioListLayout) == 0x69c);

struct RadioList : View<RadioList, RadioListLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, images, on_row, on_choice, hover_color, chosen_color, sound)

	static constexpr uint32_t form_at = 0x28, base_at = 0x5a0;

	// The virtual bases, which the vbtable's entries place.
	Form window() const { return {mem, vbase(4)}; }
	ListBoxBase base() const { return {mem, vbase(8)}; }

private:
	uint32_t vbase(uint32_t entry) const { return addr + rc::rd32(mem, vbtable() + entry); }
};

namespace ui {

// The destructor of the list's own part (0x004259d0), `this` its form: the
// virtual bases' vtables and vtordisps, then the list's reset.
void radio_list_destruct(rc::Cpu& c, Form form);
// The same steps inlined in a caller whose frame is `depth` deep, which the
// reset's call goes below.
void destruct_radio_list(rc::Cpu& c, uint32_t depth, Form form);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::radio_list_destruct, radio_list_destruct);
