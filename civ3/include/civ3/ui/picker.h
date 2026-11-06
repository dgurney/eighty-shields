// The picker (constructor `picker_construct`, 0x006208a0;
// docs/re/engine-controls.md, "The picker"): a drop-down choice, its
// current choice shown in a field with a button beside it, which opens
// either a popup of the choices (where it has a parent, picker_set_parent)
// or its own drop list, a list box. The game's screens make them for their
// choices of a civilization, a difficulty, a map size and the like.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/view.h"

namespace civ3 {

// The field the choice is shown in (constructor 0x00621d30, vtables
// 0x00672328 and 0x00672310): a form that knows its picker.
struct PickerFieldLayout {
	embed<Form> form;                  // 0x000
	uint32_t picker;                   // 0x574, the picker it shows, 0 from the constructor
	int32_t unknown_578[4];            // 0x578, 0 from the constructor
};
static_assert(offsetof(PickerFieldLayout, picker) == 0x574);
static_assert(sizeof(PickerFieldLayout) == 0x588);

struct PickerField : View<PickerField, PickerFieldLayout> {
	using View::View;
	CIV3_FIELDS(form, picker, unknown_578)

};

// The picker, as far as its methods read it.
struct PickerLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000, 0x00671f9c: slot 0 opens it
	uint8_t enabled;                   // 0x0004, 1 from the constructor
	uint8_t flags;                     // 0x0005, Picker::Flag
	uint8_t pad0[0x8 - 0x6];
	int32_t unknown_08[3];             // 0x0008, 0 from the constructor
	int32_t unknown_14;                // 0x0014
	int32_t unknown_18;                // 0x0018, 0 from the constructor
	int32_t chosen;                    // 0x001c, the id of the choice shown, -1 from the constructor
	int32_t unknown_20;                // 0x0020, 0 from the constructor
	uint8_t popup[0x215c - 0x24];      // 0x0024, the popup of its choices (Picker::popup_at)
	embed<PickerField> field;          // 0x215c
	embed<Button> button;              // 0x26e4
	uint8_t drop_list[0x3494 - 0x2db8]; // 0x2db8, its own list box (Picker::drop_list_at)
	// Its field's sprites: the left end, the middle tiled between and the
	// right end [guess], picker_topbar's where none is given.
	uint32_t field_sprites[3];         // 0x3494
	uint32_t button_sprites[3];        // 0x34a0, the button's three states'
	uint32_t window;                   // 0x34ac, the window it is made in (picker_create's), 0 from the constructor
	uint32_t parent;                   // 0x34b0, the window its popup opens over, from picker_set_parent
	int32_t unknown_34b4[2];           // 0x34b4, 0 from the constructor
};
static_assert(offsetof(PickerLayout, flags) == 0x5);
static_assert(offsetof(PickerLayout, chosen) == 0x1c);
static_assert(offsetof(PickerLayout, field) == 0x215c);
static_assert(offsetof(PickerLayout, button) == 0x26e4);
static_assert(offsetof(PickerLayout, field_sprites) == 0x3494);
static_assert(offsetof(PickerLayout, button_sprites) == 0x34a0);
static_assert(offsetof(PickerLayout, parent) == 0x34b0);
static_assert(sizeof(PickerLayout) == 0x34bc);

struct Picker : View<Picker, PickerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, enabled, flags, unknown_08, unknown_14, unknown_18, chosen, unknown_20, field, button,
	            field_sprites, button_sprites, window, parent, unknown_34b4)

	static constexpr uint32_t popup_at = 0x24, drop_list_at = 0x2db8;

	enum Flag : uint8_t {
		draws_background = 0x1,        // its field's background filled and styled before its text [guess]
		open = 0x2,                    // its choices shown
		with_popup = 0x4,              // its choices in its popup, over `parent`
		centred = 0x8,                 // its text drawn at (4, 4) rather than in the field [guess]
	};

	// The popup's choices' vbtable pointer (at 0x146c in the popup) and
	// the drop list's (its +4), whose third entry places their list's part.
	static constexpr uint32_t popup_choices_vbptr = popup_at + 0x146c, drop_list_vbptr = drop_list_at + 4;
	// A list part's rows (a name list at +0xc0 in the part).
	static constexpr uint32_t part_rows = 0xc0;
};

} // namespace civ3
