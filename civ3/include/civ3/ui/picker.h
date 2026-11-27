#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// The picker (constructor `picker_construct`, 0x006208a0): a drop-down
// choice, its current choice shown in a field with a button beside it, which
// opens either a popup of the choices (where it has a parent,
// picker_set_parent) or its own drop list, a list box. The game's screens
// make them for their choices of a civilization, a difficulty, a map size
// and the like.
namespace civ3 {

// The field the choice is shown in (constructor 0x00621d30, vtables
// 0x00672328 and 0x00672310): a form that knows its picker.
struct PickerFieldLayout {
	embed<Form> form;                  // 0x000
	gaddr<struct Picker> picker;       // 0x574, the picker it shows, 0 from the constructor
	embed<UiRect> text_area;            // 0x578, the field less the button
};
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
struct PickerPopup : View<PickerPopup, PickerPopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, picker)
};

struct PickerDropListLayout {
	static constexpr bool partial = true;
	embed<ListBoxFields> box;                 // the ListBox's own fields
	gaddr<Picker> picker;              // 0x60, owner notified on a choice
};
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

gaddr<const char> snippet_picker_text(Picker picker, int32_t id);
gaddr<Window> picker_set_parent(Picker picker, gaddr<Window> parent);

} // namespace civ3::ui

namespace civ3 { struct Popup; }

namespace civ3::ui {

uint32_t picker_close(civ3::Picker p);
gaddr<const char> picker_selected_text(civ3::Picker p);
uint32_t picker_enable(civ3::Picker p, uint8_t on);
uint32_t combo_free_topbar();
uint32_t combo_free_buttons();
civ3::PickerField picker_field_construct(civ3::PickerField f);
uint32_t picker_field_destruct(civ3::PickerField f);
civ3::Picker picker_construct(civ3::Picker p);
uint32_t picker_draw(civ3::Picker p);
void picker_reset(civ3::Picker p);
uint32_t picker_draw_field(civ3::Picker p);
uint32_t picker_open(civ3::Picker p);
uint32_t picker_open_with_sound(civ3::Picker self);
uint32_t picker_select(civ3::Picker p, int32_t id);
uint32_t picker_field_toggle(civ3::PickerField f, uint32_t unused_arg_0);
civ3::Word picker_field_mouse_move(civ3::PickerField f, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
uint32_t picker_destruct(civ3::Picker p);
void picker_click_sound(uint32_t unused_self);

int32_t picker_add(Picker p, gaddr<const char> text, int32_t id);
uint32_t picker_field_width(Picker picker);
uint32_t picker_create(Picker p, int32_t x, int32_t y, int32_t width, uint32_t height, Window parent, uint32_t flags);
uint32_t picker_destruct_thunk(Picker p);

uint32_t picker_field_close(Picker p);
uint32_t picker_field_refresh(Picker p);
int32_t picker_chosen_id(Picker p);
gaddr<uint32_t> combo_set_topbar(gaddr<gaddr<Sprite>> sprites);
gaddr<uint32_t> combo_set_buttons(gaddr<gaddr<Sprite>> sprites);
PickerField picker_field_delete(PickerField field, uint32_t flags);
PickerField picker_field_surface_delete(Surface surface, uint32_t flags);
uint32_t picker_set_field_sprites(Picker p, gaddr<gaddr<Sprite>> sprites);
uint32_t picker_set_button_sprites(Picker p, gaddr<gaddr<Sprite>> sprites);
uint32_t picker_place(Picker p, uint32_t width, uint32_t height);
uint32_t picker_field_press(PickerField f, int32_t x, int32_t y);
Popup picker_popup_delete(Popup self, uint32_t flags);
Popup picker_popup_surface_delete(Surface surface, uint32_t flags);
uint32_t picker_show_civilopedia(Picker, int32_t id);
uint32_t picker_popup_chosen(Popup popup, int32_t, int32_t);
uint32_t drop_list_form_chosen(Form form, int32_t, int32_t);
uint32_t drop_list_slot_74(Form form, int32_t x, int32_t y);
uint32_t picker_popup_destruct(Popup popup);

} // namespace civ3::ui
