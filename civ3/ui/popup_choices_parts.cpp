// The popup's choices (docs/re/engine-controls.md, "The popup's choices"):
// one control of five, which its kind (at 0x204, the script's bits)
// chooses, all members of one object that share their virtual bases (the
// form at 0x20c, the list's part at 0x784): the list box at 0, the radio
// list at 0x60, the check box at 0x84, the picture grid at 0xa0 and the
// text field at 0x17c. Its constructor, the making of the chosen control's
// window, its measure, its value and the reset of all five.

#include "civ3/override.h"
#include "civ3/ui/check_box.h"

CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(list_box_attach);
CIV3_HAND_WRITTEN(list_box_draw);
CIV3_HAND_WRITTEN(list_box_clear);
CIV3_HAND_WRITTEN(check_box_construct);
CIV3_HAND_WRITTEN(check_box_reset);
CIV3_HAND_WRITTEN(popup_14c8_destruct);
CIV3_HAND_WRITTEN(radio_list_construct);
CIV3_HAND_WRITTEN(radio_list_attach);
CIV3_HAND_WRITTEN(check_box_attach);
CIV3_RECOMPILED(list_part_construct);
CIV3_RECOMPILED(list_box_construct);
CIV3_RECOMPILED(choice_grid_construct);
CIV3_RECOMPILED(choice_grid_attach);
CIV3_RECOMPILED(choice_grid_layout);
CIV3_RECOMPILED(choice_grid_prepare);
CIV3_RECOMPILED(choice_grid_set_arena);
CIV3_HAND_WRITTEN(text_field_base_construct);
CIV3_HAND_WRITTEN(text_field_make);
CIV3_HAND_WRITTEN(text_field_layout);
CIV3_HAND_WRITTEN(text_field_reset);
CIV3_RECOMPILED(list_part_set_allocation);
CIV3_RECOMPILED(list_part_set_arena);
CIV3_RECOMPILED(radio_list_measure);
CIV3_RECOMPILED(check_box_measure);

namespace {

uint32_t rd(rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

// The members, and the kinds that choose them.
constexpr uint32_t radio = 0x60, check = 0x84, grid = 0xa0, field = 0x17c;
constexpr uint32_t form_at = 0x20c, base_at = 0x784;
enum Kind : uint32_t { check_kind = 1, list_kind = 2, field_kind = 4, grid_kind = 8, radio_kind = 16 };

uint32_t kind(rc::Cpu& c, uint32_t self) { return rd(c, self + 0x204); }

// A member's virtual base by its vbtable at `member` (+8 the list part's).
uint32_t part_of(rc::Cpu& c, uint32_t member) { return member + rd(c, rd(c, member) + 8); }

} // namespace

CIV3_THISCALL(popup_choices_construct, 1) {
	const uint32_t self = c.ecx;
	if (A(0)) {
		rc::wr32(c.mem, self + 4, civ3::globals::popup_choices_vbtable);
		rc::wr32(c.mem, self + radio, civ3::globals::popup_choices_radio_vbtable);
		rc::wr32(c.mem, self + check, civ3::globals::popup_choices_check_vbtable);
		rc::wr32(c.mem, self + grid, civ3::globals::popup_choices_grid_vbtable);
		rc::wr32(c.mem, self + field, civ3::globals::popup_choices_field_vbtable);
		civ3::call_method(c, civ3_popup_part_construct, self + form_at);
		civ3::call_method(c, civ3_list_part_construct, self + base_at);
	}
	civ3::call_method(c, civ3_list_box_construct, self, {0});
	civ3::call_method(c, civ3_radio_list_construct, self + radio, {0});
	civ3::call_method(c, civ3_check_box_construct, self + check, {0});
	civ3::call_method(c, civ3_choice_grid_construct, self + grid, {0});
	civ3::call_method(c, civ3_text_field_base_construct, self + field, {0});
	const uint32_t vbtable = rd(c, self + 4);
	const uint32_t form = self + 4 + rd(c, vbtable + 4), base = self + 4 + rd(c, vbtable + 8);
	rc::wr32(c.mem, self, civ3::globals::popup_1468_vtable);
	rc::wr32(c.mem, form, civ3::globals::popup_1468_vbase_vtable);
	rc::wr32(c.mem, form + civ3::Form::surface_at, civ3::globals::popup_1468_vbase_part_vtable);
	rc::wr32(c.mem, base, civ3::globals::popup_1468_vbase2_vtable);
	rc::wr32(c.mem, form - 4, form - self - form_at);
	rc::wr32(c.mem, base - 4, base - self - base_at);
	return self;
}

// The kind set (its low five bits) and the chosen control's window made at
// (x, y) in `parent`; 3 for a kind of none.
CIV3_THISCALL(popup_choices_set_kind, 5) {
	const uint32_t self = c.ecx;
	const uint32_t k = A(0) & 0x1f;
	rc::wr32(c.mem, self + 0x204, k);
	const std::initializer_list<uint32_t> args = {A(1), A(2), A(3), A(4)};
	switch (k) {
	case check_kind: return civ3::call_method(c, civ3_check_box_attach, self + check + civ3::CheckBox::base_at, args);
	case list_kind: return civ3::call_method(c, civ3_list_box_attach, self + civ3::ListBox::base_at, args);
	case field_kind: return civ3::call_method(c, civ3_text_field_make, self + 0x780, args);
	case grid_kind: return civ3::call_method(c, civ3_choice_grid_attach, self + 0x6f8, args);
	case radio_kind: return civ3::call_method(c, civ3_radio_list_attach, self + radio + 0x5a0, args);
	default: return 3;
	}
}

// The chosen control's measure (0x006199c0), or for none the list part's
// size zero.
CIV3_THISCALL(popup_choices_measure, 0) {
	const uint32_t self = c.ecx;
	switch (kind(c, self)) {
	case check_kind: return civ3::call_method(c, civ3_check_box_measure, self + check);
	case list_kind: return civ3::call_method(c, civ3_list_box_draw, self);
	case field_kind: return civ3::call_method(c, civ3_text_field_layout, self + field);
	case grid_kind: return civ3::call_method(c, civ3_choice_grid_layout, self + grid);
	case radio_kind: return civ3::call_method(c, civ3_radio_list_measure, self + radio);
	default: {
		const civ3::ListBoxBase part(c, part_of(c, self + 4));
		part.window_width() = 0;
		part.window_height() = 0;
		return 0;
	}
	}
}

// The chosen control's value (0x00619b70): the rows' count of the lists,
// the grid's field at 0x128, or 0.
CIV3_THISCALL(popup_choices_count, 0) {
	const uint32_t self = c.ecx;
	switch (kind(c, self)) {
	case check_kind:
	case list_kind:
	case field_kind:
	case radio_kind: return static_cast<uint32_t>(civ3::ListBoxBase(c, part_of(c, self + 4)).rows().count().get());
	case grid_kind: return rd(c, self + 0x128);
	default: return 0;
	}
}

// All five members reset and given the allocation (0x00619a50) or the arena
// (0x00619ae0) of their rows, in turn, until one of them fails.
namespace {
uint32_t prepare(rc::Cpu& c, uint32_t self, uint32_t value, rc::HostFn set_part, rc::HostFn grid_set) {
	const auto set = [&](uint32_t part) { return civ3::call_method(c, set_part, part, {value}); };
	civ3::call_method(c, civ3_popup_14c8_destruct, self + radio);
	if (const uint32_t r = set(part_of(c, self + radio))) return r;
	civ3::call_method(c, civ3_list_box_clear, self);
	if (const uint32_t r = set(part_of(c, self + 4))) return r;
	civ3::call_method(c, civ3_check_box_reset, self + check);
	if (const uint32_t r = set(part_of(c, self + check))) return r;
	if (const uint32_t r = civ3::call_method(c, grid_set, self + grid, {value})) return r;
	civ3::call_method(c, civ3_text_field_reset, self + field);
	return set(part_of(c, self + field));
}
}
CIV3_THISCALL(popup_choices_set_allocation, 1) {
	return prepare(c, c.ecx, A(0), civ3_list_part_set_allocation, civ3_choice_grid_prepare);
}
CIV3_THISCALL(popup_choices_set_arena, 1) {
	return prepare(c, c.ecx, A(0), civ3_list_part_set_arena, civ3_choice_grid_set_arena);
}
