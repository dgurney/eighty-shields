// The popup's choices' (civ3/ui/popup_choices_parts.cpp) methods of their
// form (at 0x20c) and list part (at 0x784), at 0x00619400 to 0x00619bc0,
// which hand each call to the chosen control's method by the kind (at
// 0x204), or do what the original's dispatch does without one; and the
// thunks of the vtables' slots (0x00426d40 to 0x00426ea0), which reach
// them.

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/radio_list.h"

CIV3_HAND_WRITTEN(check_box_paint);
CIV3_HAND_WRITTEN(check_box_mouse_move);
CIV3_HAND_WRITTEN(check_box_forget_hover);
CIV3_HAND_WRITTEN(check_box_press);
CIV3_HAND_WRITTEN(check_box_key_down);
CIV3_HAND_WRITTEN(check_box_chosen);
CIV3_HAND_WRITTEN(check_box_refresh);
CIV3_HAND_WRITTEN(check_box_attach);
CIV3_HAND_WRITTEN(list_box_paint);
CIV3_HAND_WRITTEN(list_box_mouse_move);
CIV3_HAND_WRITTEN(list_box_mouse_down);
CIV3_HAND_WRITTEN(list_box_key_down);
CIV3_HAND_WRITTEN(radio_list_paint);
CIV3_HAND_WRITTEN(radio_list_mouse_move);
CIV3_HAND_WRITTEN(radio_list_forget_hover);
CIV3_HAND_WRITTEN(radio_list_mouse_down);
CIV3_HAND_WRITTEN(radio_list_key_down);
CIV3_HAND_WRITTEN(radio_list_chosen);
CIV3_HAND_WRITTEN(radio_list_refresh);
CIV3_HAND_WRITTEN(radio_list_attach);
CIV3_HAND_WRITTEN(choice_grid_paint);
CIV3_HAND_WRITTEN(choice_grid_select_at);
CIV3_HAND_WRITTEN(choice_grid_press_78);
CIV3_HAND_WRITTEN(choice_grid_press_7c);
CIV3_HAND_WRITTEN(choice_grid_press_80);
CIV3_HAND_WRITTEN(choice_grid_press_84);
CIV3_HAND_WRITTEN(choice_grid_press_88);
CIV3_HAND_WRITTEN(choice_grid_press_98);
CIV3_HAND_WRITTEN(choice_grid_press_9c);
CIV3_HAND_WRITTEN(choice_grid_key);
CIV3_HAND_WRITTEN(choice_grid_refresh);
CIV3_HAND_WRITTEN(choice_grid_attach);
CIV3_HAND_WRITTEN(text_field_paint);
CIV3_HAND_WRITTEN(text_field_set_focus);
CIV3_HAND_WRITTEN(text_field_make);
CIV3_HAND_WRITTEN(text_field_focus_next);
CIV3_HAND_WRITTEN(engine_noop_2);
CIV3_HAND_WRITTEN(engine_noop_argument);
CIV3_HAND_WRITTEN(window_focus_next);
CIV3_HAND_WRITTEN(popup_choices_parent_slot_20);
CIV3_HAND_WRITTEN(popup_choices_parent_slot_24);
CIV3_HAND_WRITTEN(popup_choices_parent_slot_74);
CIV3_HAND_WRITTEN(popup_choices_paint);
CIV3_HAND_WRITTEN(popup_choices_wheel);
CIV3_HAND_WRITTEN(popup_choices_mouse_move);
CIV3_HAND_WRITTEN(popup_choices_forget_hover);
CIV3_HAND_WRITTEN(popup_choices_mouse_down);
CIV3_HAND_WRITTEN(popup_choices_press_7c);
CIV3_HAND_WRITTEN(popup_choices_press_80);
CIV3_HAND_WRITTEN(popup_choices_press_84);
CIV3_HAND_WRITTEN(popup_choices_press_88);
CIV3_HAND_WRITTEN(popup_choices_press_9c);
CIV3_HAND_WRITTEN(popup_choices_key_down);
CIV3_HAND_WRITTEN(popup_choices_chosen);
CIV3_HAND_WRITTEN(popup_choices_scroll);
CIV3_HAND_WRITTEN(popup_choices_refresh);
CIV3_HAND_WRITTEN(popup_choices_focus_next);
CIV3_HAND_WRITTEN(popup_choices_attach);

namespace {

using civ3::Form;
using rc::Cpu;
using rc::HostFn;

uint32_t rd(const Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }

// The kinds, as popup_choices_set_kind stores them, and the place of each
// one's control before the form (or the list part) that a thunk gives:
// the check box's at 0xa4, the list box's at 0x64, the text field's at
// 0x208, the picture grid's at 0x180 and the radio list's at 0x88.
enum Kind : uint32_t { check = 1, list = 2, field = 4, grid = 8, radio = 16 };
constexpr uint32_t check_back = 0x168, list_back = 0x1a8, field_back = 4, grid_back = 0x8c, radio_back = 0x184;
// The kind's place before the form, and before the list part.
constexpr uint32_t kind_back = 8, part_kind_back = 0x580;
// The choices from their form, and the form from its list part and its
// surface: back past the vtordisp before each.
constexpr uint32_t form_at = 0x20c, part_from_form = 0x578;
uint32_t from_form(const Cpu& c) { return c.ecx - rd(c, c.ecx - 4); }

struct Route {
	Kind kind;
	uint32_t back;
	HostFn method;
};
using Routes = std::initializer_list<Route>;

// The method of the chosen kind's control, at `self` less its place, with
// the slot's arguments; without one, `otherwise`, which is what the
// original's dispatch leaves in eax.
uint32_t dispatch(Cpu& c, uint32_t self, uint32_t kind, Routes routes, std::initializer_list<uint32_t> args,
                  uint32_t otherwise) {
	for (const Route& r : routes)
		if (r.kind == kind) return civ3::call_method(c, r.method, self - r.back, args);
	return otherwise;
}

// The dispatch of a form's slot: the kind before the form, and without a
// chosen control the kind less one, as the jump table's bounds check leaves
// it in eax.
uint32_t form_dispatch(Cpu& c, Routes routes, std::initializer_list<uint32_t> args) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	return dispatch(c, self, kind, routes, args, kind - 1);
}

// The paint, from the form or the list part.
uint32_t paint(Cpu& c, uint32_t self) {
	const uint32_t kind = rd(c, self - kind_back);
	return dispatch(c, self, kind,
	                {{check, check_back, civ3_check_box_paint},
	                 {list, list_back, civ3_list_box_paint},
	                 {field, field_back, civ3_text_field_paint},
	                 {grid, grid_back, civ3_choice_grid_paint},
	                 {radio, radio_back, civ3_radio_list_paint}},
	                {}, kind - 1);
}

} // namespace

// The form's slots 0x18 and 0x1c: the list box's parent's slots 0x20 and
// 0x24 where it has a parent and the flag 0x40, as the list box's own; for
// the other kinds 0, and the argument back.
CIV3_THISCALL(popup_choices_parent_slot_20, 0) {
	const uint32_t self = c.ecx;
	if (rd(c, self - kind_back) != list) return 0;
	return civ3::direct<civ3::ui::control_parent_slot_20>(c, Form(c, self - list_back));
}
CIV3_THISCALL(popup_choices_parent_slot_24, 1) {
	const uint32_t self = c.ecx;
	if (rd(c, self - kind_back) != list) return A(0);
	return civ3::direct<civ3::ui::control_parent_slot_24>(c, Form(c, self - list_back), A(0));
}

// The paint (slot 0x58; the list part's slot 2).
CIV3_THISCALL(popup_choices_paint, 0) { return paint(c, c.ecx); }

// The wheel (slot 0x64) and the scrolls (0xe4, 0xe8), the list box's
// only; for the other kinds the kind less two, which its test leaves.
CIV3_THISCALL(popup_choices_wheel, 3) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	if (kind != list) return kind - 2;
	return civ3::call_method(c, civ3_list_box_wheel, self - list_back, {A(0), A(1), A(2)});
}
CIV3_THISCALL(popup_choices_scroll, 2) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	if (kind != list) return kind - 2;
	return civ3::call_method(c, civ3_list_box_scroll, self - list_back, {A(0), A(1)});
}

// The pointer's moves and presses (slots 0x6c to 0x9c) and the keys (0x90).
CIV3_THISCALL(popup_choices_mouse_move, 2) {
	return form_dispatch(c,
	                     {{check, check_back, civ3_check_box_mouse_move},
	                      {list, list_back, civ3_list_box_mouse_move},
	                      {grid, grid_back, civ3_engine_noop_2},
	                      {radio, radio_back, civ3_radio_list_mouse_move}},
	                     {A(0), A(1)});
}
CIV3_THISCALL(popup_choices_forget_hover, 2) {
	return form_dispatch(c,
	                     {{check, check_back, civ3_check_box_forget_hover},
	                      {list, list_back, civ3_list_box_forget_hover},
	                      {grid, grid_back, civ3_engine_noop_2},
	                      {radio, radio_back, civ3_radio_list_forget_hover}},
	                     {A(0), A(1)});
}
CIV3_THISCALL(popup_choices_parent_slot_74, 2) {
	return form_dispatch(c,
	                     {{list, list_back, civ3_list_box_parent_slot_74},
	                      {grid, grid_back, civ3_choice_grid_select_at}},
	                     {A(0), A(1)});
}
CIV3_THISCALL(popup_choices_mouse_down, 2) {
	return form_dispatch(c,
	                     {{check, check_back, civ3_check_box_press},
	                      {list, list_back, civ3_list_box_mouse_down},
	                      {grid, grid_back, civ3_choice_grid_press_78},
	                      {radio, radio_back, civ3_radio_list_mouse_down}},
	                     {A(0), A(1)});
}
CIV3_THISCALL(popup_choices_key_down, 1) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	return dispatch(c, self, kind,
	                {{check, check_back, civ3_check_box_key_down},
	                 {list, list_back, civ3_list_box_key_down},
	                 {grid, grid_back, civ3_choice_grid_key},
	                 {radio, radio_back, civ3_radio_list_key_down}},
	                {A(0)}, 0);
}
CIV3_THISCALL(popup_choices_chosen, 2) {
	return form_dispatch(c,
	                     {{check, check_back, civ3_check_box_chosen},
	                      {list, list_back, civ3_list_box_chosen},
	                      {grid, grid_back, civ3_choice_grid_press_98},
	                      {radio, radio_back, civ3_radio_list_chosen}},
	                     {A(0), A(1)});
}

// The picture grid's other presses (slots 0x7c to 0x9c), which its tests
// leave eax of: the kind where it reads it into eax first (0x7c), else
// what the caller left there.
CIV3_THISCALL(popup_choices_press_7c, 2) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	if (kind != grid) return kind;
	return civ3::call_method(c, civ3_choice_grid_press_7c, self - grid_back, {A(0), A(1)});
}
namespace {
uint32_t grid_press(Cpu& c, HostFn method) {
	const uint32_t self = c.ecx;
	if (rd(c, self - kind_back) != grid) return c.eax;
	return civ3::call_method(c, method, self - grid_back, {A(0), A(1)});
}
} // namespace
CIV3_THISCALL(popup_choices_press_80, 2) { return grid_press(c, civ3_choice_grid_press_80); }
CIV3_THISCALL(popup_choices_press_84, 2) { return grid_press(c, civ3_choice_grid_press_84); }
CIV3_THISCALL(popup_choices_press_88, 2) { return grid_press(c, civ3_choice_grid_press_88); }
CIV3_THISCALL(popup_choices_press_9c, 2) { return grid_press(c, civ3_choice_grid_press_9c); }

// The refresh (slot 0xf0), and the focus's move to the next window (slot
// 0x12c): the text field's own, the form's window's for the other
// controls (the form by the choices' vbtable), nothing for none.
CIV3_THISCALL(popup_choices_refresh, 1) {
	return form_dispatch(c,
	                     {{check, check_back, civ3_check_box_refresh},
	                      {list, list_back, civ3_engine_noop_argument},
	                      {field, field_back, civ3_text_field_set_focus},
	                      {grid, grid_back, civ3_choice_grid_refresh},
	                      {radio, radio_back, civ3_radio_list_refresh}},
	                     {A(0)});
}
CIV3_THISCALL(popup_choices_focus_next, 0) {
	const uint32_t self = c.ecx, kind = rd(c, self - kind_back);
	switch (kind) {
	case check:
	case list:
	case grid:
	case radio: {
		const uint32_t vbptr = self - form_at + 4;
		return civ3::call_method(c, civ3_window_focus_next, vbptr + rd(c, rd(c, vbptr) + 4));
	}
	case field: return civ3::call_method(c, civ3_text_field_focus_next, self - field_back);
	default: return kind - 1;
	}
}

// The list part's attach (its slot 1): the chosen control's, as
// popup_choices_set_kind makes them, from the list part; 7 without one.
CIV3_THISCALL(popup_choices_attach, 4) {
	const uint32_t self = c.ecx, kind = rd(c, self - part_kind_back);
	return dispatch(c, self, kind,
	                {{check, check_back, civ3_check_box_attach},
	                 {list, list_back, civ3_list_box_attach},
	                 {field, field_back, civ3_text_field_make},
	                 {grid, grid_back, civ3_choice_grid_attach},
	                 {radio, radio_back, civ3_radio_list_attach}},
	                {A(0), A(1), A(2), A(3)}, 7);
}

// The thunks of the vtables' slots: the form's, `this` less the vtordisp
// before the form; the list part's paint, less its vtordisp and its place
// after the form, and its attach, less its vtordisp.
CIV3_THISCALL(popup_choices_slot_18, 0) { return civ3::call_method(c, civ3_popup_choices_parent_slot_20, from_form(c)); }
CIV3_THISCALL(popup_choices_slot_1c, 1) {
	return civ3::call_method(c, civ3_popup_choices_parent_slot_24, from_form(c), {A(0)});
}
CIV3_THISCALL(popup_choices_slot_58, 0) { return civ3::call_method(c, civ3_popup_choices_paint, from_form(c)); }
CIV3_THISCALL(popup_choices_slot_64, 3) {
	return civ3::call_method(c, civ3_popup_choices_wheel, from_form(c), {A(0), A(1), A(2)});
}
namespace {
uint32_t thunk2(Cpu& c, HostFn method) { return civ3::call_method(c, method, from_form(c), {A(0), A(1)}); }
} // namespace
CIV3_THISCALL(popup_choices_slot_6c, 2) { return thunk2(c, civ3_popup_choices_mouse_move); }
CIV3_THISCALL(popup_choices_slot_70, 2) { return thunk2(c, civ3_popup_choices_forget_hover); }
CIV3_THISCALL(popup_choices_slot_74, 2) { return thunk2(c, civ3_popup_choices_parent_slot_74); }
CIV3_THISCALL(popup_choices_slot_78, 2) { return thunk2(c, civ3_popup_choices_mouse_down); }
CIV3_THISCALL(popup_choices_slot_7c, 2) { return thunk2(c, civ3_popup_choices_press_7c); }
CIV3_THISCALL(popup_choices_slot_80, 2) { return thunk2(c, civ3_popup_choices_press_80); }
CIV3_THISCALL(popup_choices_slot_84, 2) { return thunk2(c, civ3_popup_choices_press_84); }
CIV3_THISCALL(popup_choices_slot_88, 2) { return thunk2(c, civ3_popup_choices_press_88); }
CIV3_THISCALL(popup_choices_slot_90, 1) { return civ3::call_method(c, civ3_popup_choices_key_down, from_form(c), {A(0)}); }
CIV3_THISCALL(popup_choices_slot_98, 2) { return thunk2(c, civ3_popup_choices_chosen); }
CIV3_THISCALL(popup_choices_slot_9c, 2) { return thunk2(c, civ3_popup_choices_press_9c); }
CIV3_THISCALL(popup_choices_slot_e4, 2) { return thunk2(c, civ3_popup_choices_scroll); }
CIV3_THISCALL(popup_choices_slot_f0, 1) { return civ3::call_method(c, civ3_popup_choices_refresh, from_form(c), {A(0)}); }
CIV3_THISCALL(popup_choices_slot_12c, 0) { return civ3::call_method(c, civ3_popup_choices_focus_next, from_form(c)); }
CIV3_THISCALL(popup_choices_part_paint, 0) {
	return civ3::call_method(c, civ3_popup_choices_paint, from_form(c) - part_from_form);
}
CIV3_THISCALL(popup_choices_part_attach, 4) {
	return civ3::call_method(c, civ3_popup_choices_attach, from_form(c), {A(0), A(1), A(2), A(3)});
}
