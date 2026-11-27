// The picker (constructor `picker_construct`, 0x006208a0): a drop-down
// choice, its current choice shown in a field with a button beside it, which
// opens either a popup of the choices (where it has a parent,
// picker_set_parent) or its own drop list, a list box. The game's screens
// make them for their choices of a civilization, a difficulty, a map size
// and the like.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The field the choice is shown in (constructor 0x00621d30, vtables
// 0x00672328 and 0x00672310): a form that knows its picker.
struct PickerFieldLayout {
	embed<Form> form;                  // 0x000
	gaddr<struct Picker> picker;       // 0x574, the picker it shows, 0 from the constructor
	embed<UiRect> text_area;            // 0x578, the field less the button
};
// Original PickerFieldLayout.picker = 0x574.
// Original PickerFieldLayout size = 0x588.
struct PickerField : View<PickerField, PickerFieldLayout> {
	using View::View;
	CIV3_FIELDS(form, picker, text_area)
	CIV3_VIRTUAL(toggle, 0xd4, uint32_t(uint32_t))

};

struct PickerPopupLayout {
	embed<Popup> popup;
	gaddr<Picker> picker;                   // 0x2134, owner notified on a choice
};
// Original PickerPopupLayout.picker = Popup::size.
// Original PickerPopupLayout size = 0x2138.
struct PickerPopup : View<PickerPopup, PickerPopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, picker)
};

struct PickerDropListLayout {
	static constexpr bool partial = true;
	embed<ListBoxFields> box;                 // the ListBox's own fields
	gaddr<Picker> picker;              // 0x60, owner notified on a choice
};
// Original PickerDropListLayout.picker = 0x60.
struct PickerDropList : View<PickerDropList, PickerDropListLayout> {
	using View::View;
	CIV3_FIELDS(picker)
	static constexpr uint32_t form_at = offsetof(CompleteListControl<PickerDropListLayout>, form),
	                          part_at = offsetof(CompleteListControl<PickerDropListLayout>, part);
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(part_at); }
	static PickerDropList from_form(Form form) { return civ3::containing<PickerDropList>(form, form_at); }
	ListBox box() const { return as<ListBox>(); }
};

// The picker, as far as its methods read it.
struct PickerLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x0000, 0x00671f9c: slot 0 opens it
	uint8_t enabled;                   // 0x0004, 1 from the constructor
	uint8_t flags;                     // 0x0005, Picker::Flag
	uint8_t pad0[0x8 - 0x6];
	int32_t origin_x, origin_y;        // 0x0008, where the picker was made
	int32_t button_width;              // 0x0010, the width passed to picker_place
	int32_t list_height;               // 0x0014, the height passed to picker_place
	int32_t drop_offset;               // 0x0018, the button height below the field
	int32_t chosen;                    // 0x001c, the id of the choice shown, -1 from the constructor
	int32_t unknown_20;                // 0x0020, 0 from the constructor
	embed<PickerPopup> popup;           // 0x0024, the popup of its choices
	embed<PickerField> field;          // 0x215c
	embed<Button> button;              // 0x26e4
	CompleteListControl<PickerDropListLayout> drop_list; // 0x2db8, its own list box (Picker::drop_list_at)
	// Its field's sprites: the left end, the middle tiled between and the
	// right end [guess], picker_topbar's where none is given.
	gaddr<Sprite> field_sprites[3];     // 0x3494
	gaddr<Sprite> button_sprites[3];   // 0x34a0, the button's three states'
	gaddr<Window> window;              // 0x34ac, the window it is made in (picker_create's), 0 from the constructor
	gaddr<Window> parent;               // 0x34b0, the window its popup opens over, from picker_set_parent
	gaddr<DrawingFont> list_font;       // 0x34b4, assigned to the drop list when present
	int32_t unknown_34b8;              // 0x34b8, 0 from the constructor
};
// Original PickerLayout.flags = 0x5.
// Original PickerLayout.chosen = 0x1c.
// Original PickerLayout.field = 0x215c.
// Original PickerLayout.button = 0x26e4.
// Original PickerLayout.field_sprites = 0x3494.
// Original PickerLayout.button_sprites = 0x34a0.
// Original PickerLayout.parent = 0x34b0.
// Original PickerLayout.origin_x = 0x0008.
// Original PickerLayout.origin_y = 0x000c.
// Original PickerLayout.button_width = 0x0010.
// Original PickerLayout.list_height = 0x0014.
// Original PickerLayout.drop_offset = 0x0018.
// Original PickerLayout.list_font = 0x34b4.
// Original PickerLayout.unknown_34b8 = 0x34b8.
// Original PickerLayout size = 0x34bc.
struct Picker : View<Picker, PickerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, enabled, flags, origin_x, origin_y, button_width, list_height, drop_offset, chosen, unknown_20, popup, field, button,
	            field_sprites, button_sprites, window, parent, list_font, unknown_34b8)

	CIV3_VIRTUAL(open_choices, 0, uint32_t())
	CIV3_VIRTUAL(show_choice_help, 4, uint32_t(int32_t))
	CIV3_VIRTUAL(choice_changed, 8, void())

	static constexpr uint32_t popup_at = offsetof(Layout, popup), drop_list_at = offsetof(Layout, drop_list);
	PickerDropList drop() const { return member_at<PickerDropList>(drop_list_at); }

	enum Flag : uint8_t {
		draws_background = 0x1,        // its field's background filled and styled before its text [guess]
		open = 0x2,                    // its choices shown
		with_popup = 0x4,              // its choices in its popup, over `parent`
		centred = 0x8,                 // its text drawn at (4, 4) rather than in the field [guess]
	};

};

} // namespace civ3

namespace civ3::ui {

gaddr<const char> snippet_picker_text(rc::Cpu& c, Picker picker, int32_t id);
gaddr<Window> picker_set_parent(rc::Cpu& c, Picker picker, gaddr<Window> parent);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::snippet_picker_text, snippet_picker_text);
CIV3_NATIVE(thiscall, civ3::ui::picker_set_parent, picker_set_parent);
