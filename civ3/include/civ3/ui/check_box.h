// The check box (constructor 0x0061de30): a control of rows of text, each
// with a check mark, which the preferences and the game's options show. An
// MSVC class with two virtual bases, as the list box: the form it is drawn
// in and its list's part, whose rows are a name list and whose `selected`
// is the mask of the checked rows, a bit by row.
#pragma once

#include "civ3/engine/native/engine_check_box_sprites.h"
#include "civ3/guest/code.h"
#include "civ3/ui/list_box.h"
#include "civ3/guest/view.h"

namespace civ3 {

CIV3_GLOBAL_INIT(check_box_marks, check_box_images, gaddr<Sprite>[3],
                 {global_ptr<&engine::engine_check_box_sprites>(),
                  global_ptr<&engine::engine_check_box_sprites>().plus(1),
                  global_ptr<&engine::engine_check_box_sprites>().plus(2)});

struct CheckBoxFieldsLayout {
	vptr vbtable;                  // 0x00, check_box_vbtable: the form at 0x20, the list's part at 0x598
	int32_t cursor_row;                // 0x04, 0 from the constructor and the reset
	Code<uint32_t(uint32_t)> on_change; // 0x08, receives the checked rows' mask
	Code<uint32_t(uint32_t)> on_choose; // 0x0c, receives the checked rows' mask
	// Its pictures: check_box_images' as it is made or reset, a row not
	// checked, the row under the mouse and a checked row.
	gaddr<Sprite> images[3];            // 0x10
};
struct CheckBoxFields : View<CheckBoxFields, CheckBoxFieldsLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, cursor_row, on_change, on_choose, images)
};

struct CheckBoxLayout {
	embed<CheckBoxFields> control;
	intptr_t form_displacement;
	embed<Form> complete_form;          // 0x20, in a complete check box
	intptr_t part_displacement;
	embed<ListBoxBase> complete_list;   // 0x598, in a complete check box
};
// Original CheckBoxLayout.cursor_row = 0x04.
// Original CheckBoxLayout.on_change = 0x08.
// Original CheckBoxLayout.on_choose = 0x0c.
// Original CheckBoxLayout.images = 0x10.
// Original CheckBoxLayout.complete_form = 0x20.
// Original CheckBoxLayout.complete_list = 0x598.
// Original CheckBoxLayout size = 0x694.
struct CheckBox : View<CheckBox, CheckBoxLayout> {
	using View::View;
	CIV3_FIELDS(control, complete_form, complete_list)
	CIV3_FOR_EACH(CIV3_CONTROL_ACCESSOR, vbtable, cursor_row, on_change, on_choose, images)

	static constexpr uint32_t form_at = offsetof(Layout, complete_form), base_at = offsetof(Layout, complete_list);
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(base_at); }
	static CheckBox from_form(Form form) { return civ3::containing<CheckBox>(form, form_at); }
	static CheckBox from_part(ListBoxBase part) { return civ3::containing<CheckBox>(part, base_at); }

	// The virtual bases, which the vbtable's entries place.
	Form window() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase base() const { return vbtable().virtual_base<ListBoxBase>(2); }
	bool any_checked() const { return base().selected() != 0; }
};

namespace ui {

// The box's constructor (0x0061de30): its virtual bases' where it is the
// most derived class, their vtables and its own fields. Its `this`.
CheckBox check_box_construct(rc::Cpu& c, CheckBox self, uint32_t most_derived);

// The destructor of its form's part (0x0061df10, `this` the form): its
// vtables back, then the reset.
void check_box_destruct(rc::Cpu& c, Form self);
void check_box_complete_destruct(rc::Cpu& c, CheckBox self);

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

uint32_t check_box_measure(rc::Cpu& c, CheckBox self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::check_box_construct, check_box_construct);
CIV3_NATIVE(thiscall, civ3::ui::check_box_destruct, check_box_form_part_destruct);
CIV3_NATIVE(thiscall, civ3::ui::check_box_complete_destruct, check_box_complete_destruct);
CIV3_NATIVE(thiscall, civ3::ui::check_box_reset, check_box_reset);
CIV3_NATIVE(thiscall, civ3::ui::check_box_set_text, check_box_set_text);
CIV3_NATIVE(thiscall, civ3::ui::check_box_toggle_id, check_box_toggle_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_mark_id, check_box_mark_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_marked_id, check_box_marked_id);
CIV3_NATIVE(thiscall, civ3::ui::check_box_toggle, check_box_toggle);
CIV3_NATIVE(thiscall, civ3::ui::check_box_mark, check_box_mark);
CIV3_NATIVE(thiscall, civ3::ui::check_box_marked, check_box_marked);
CIV3_NATIVE(thiscall, civ3::ui::check_box_set_checked, check_box_set_checked);

CIV3_NATIVE(thiscall, civ3::ui::check_box_measure, check_box_measure);
