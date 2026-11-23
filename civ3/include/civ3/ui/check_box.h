// The check box (constructor 0x0061de30): a control of rows of text, each
// with a check mark, which the preferences and the game's options show. An
// MSVC class with two virtual bases, as the list box: the form it is drawn
// in and its list's part, whose rows are a name list and whose `selected`
// is the mask of the checked rows, a bit by row.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct CheckBoxLayout {
	uint32_t vbtable;                  // 0x00, check_box_vbtable: the form at 0x20, the list's part at 0x598
	int32_t unknown_04;                // 0x04, 0 from the constructor and the reset
	int32_t unknown_08;                // 0x08
	int32_t unknown_0c;                // 0x0c
	// Its pictures: check_box_images' as it is made or reset, a row not
	// checked, the row under the mouse and a checked row.
	uint32_t images[3];                // 0x10
	uint8_t pad0[0x694 - 0x1c];
};
static_assert(offsetof(CheckBoxLayout, images) == 0x10);
static_assert(sizeof(CheckBoxLayout) == 0x694);

struct CheckBox : View<CheckBox, CheckBoxLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, unknown_04, unknown_08, unknown_0c, images)

	static constexpr uint32_t form_at = 0x20, base_at = 0x598;

	// The virtual bases, which the vbtable's entries place.
	Form window() const { return {mem, vbase(4)}; }
	ListBoxBase base() const { return {mem, vbase(8)}; }

private:
	uint32_t vbase(uint32_t entry) const { return addr + rc::rd32(mem, vbtable() + entry); }
};

namespace ui {

// The box's constructor (0x0061de30): its virtual bases' where it is the
// most derived class, their vtables and its own fields. Its `this`.
CheckBox check_box_construct(rc::Cpu& c, CheckBox self, uint32_t most_derived);

// The destructor of its form's part (0x0061df10, `this` the form): its
// vtables back, then the reset.
void check_box_destruct(rc::Cpu& c, Form self);

// The box emptied (0x0061df70): its fields and pictures, the list's part's
// reset and its cursor's refresh.
void check_box_reset(rc::Cpu& c, CheckBox self);

// A row of `text` and `id` added (0x0061e130), its mark `checked`; 0, 4
// where the list's add fails, or 3 without a text.
int32_t check_box_set_text(rc::Cpu& c, CheckBox self, gaddr<const char> text, int32_t id, uint32_t checked);

// The mark of the row of `id` turned over (0x0061e1a0) or set (0x0061e200,
// `on` or not), and whether it is set (0x0061e290): the rows' cursor on the
// row, or past the last where none has the id. The same by the row's
// index (0x0061e1d0, 0x0061e300, 0x0061e340).
void check_box_toggle_id(rc::Cpu& c, CheckBox self, int32_t id);
void check_box_mark_id(rc::Cpu& c, CheckBox self, int32_t id, uint32_t on);
uint32_t check_box_marked_id(rc::Cpu& c, CheckBox self, int32_t id);
void check_box_toggle(rc::Cpu& c, CheckBox self, uint32_t row);
void check_box_mark(rc::Cpu& c, CheckBox self, uint32_t row, uint32_t on);
uint32_t check_box_marked(rc::Cpu& c, CheckBox self, uint32_t row);

// All the marks set from `mask` (0x0061e360) and the box drawn anew.
void check_box_set_checked(rc::Cpu& c, CheckBox self, uint32_t mask);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::check_box_construct, check_box_construct);
CIV3_NATIVE(thiscall, civ3::ui::check_box_destruct, check_box_form_part_destruct);
CIV3_NATIVE(thiscall, civ3::ui::check_box_reset, check_box_reset);
CIV3_NATIVE(thiscall, civ3::ui::check_box_set_text, check_box_set_text);
CIV3_NATIVE(thiscall, civ3::ui::check_box_toggle_id, check_box_toggle_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_mark_id, check_box_mark_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_marked_id, check_box_marked_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_toggle, check_box_toggle);
CIV3_NATIVE(thiscall, civ3::ui::check_box_mark, check_box_mark);
CIV3_NATIVE(thiscall, civ3::ui::check_box_marked, check_box_marked);
CIV3_NATIVE(thiscall, civ3::ui::check_box_set_checked, check_box_set_checked);
