#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/drop_list.h"
#include "civ3/ui/popup.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// The picker (constructor 0x006208a0): a drop-down
// choice, its current choice shown in a field with a button beside it, which
// opens either a popup of the choices (where it has a parent,
// Picker::set_parent) or its own drop list, a list box. The game's screens
// make them for their choices of a civilization, a difficulty, a map size
// and the like.
namespace civ3 {

// The field the choice is shown in (constructor 0x00621d30, vtables
// 0x00672328 and 0x00672310): a form that knows its picker.
struct PickerField : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t input_move(int32_t, int32_t, uint32_t) override;
	uint32_t invoke_button(int32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void delete_owned(uint32_t) override;
	struct Picker* picker;       // 0x574, the picker it shows, 0 from the constructor
	UiRect text_area;            // 0x578, the field less the button
	CIV3_FIELDS(picker, text_area)

	PickerField();
	~PickerField();
	uint32_t toggle(uint32_t unused_arg_0);
	civ3::Word move_over(uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
	uint32_t press(int32_t x, int32_t y);
};

struct PickerPopup : Popup {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void delete_owned(uint32_t) override;
	Picker* picker;                   // 0x2134, owner notified on a choice
	CIV3_FIELDS(picker)

	PickerPopup();
	~PickerPopup();
};
// Original PickerPopup.picker = Popup::size.

// The picker, as far as its methods read it.
struct Picker {
	static constexpr bool partial = true;

	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint8_t enabled;                   // 0x0004, 1 from the constructor
	uint8_t flags;                     // 0x0005, Picker::Flag
	uint8_t pad0[0x8 - 0x6];
	int32_t origin_x, origin_y;        // 0x0008, where the picker was made
	int32_t button_width;              // 0x0010, the width passed to Picker::place
	int32_t list_height;               // 0x0014, the height passed to Picker::place
	int32_t drop_offset;               // 0x0018, the button height below the field
	int32_t chosen;                    // 0x001c, the id of the choice shown, -1 from the constructor
	int32_t unknown_20;                // 0x0020, 0 from the constructor
	PickerPopup popup;           // 0x0024, the popup of its choices
	PickerField field;          // 0x215c
	Button button;              // 0x26e4
	DropList drop_list;         // 0x2db8, its own list box
	// Its field's sprites: the left end, the middle tiled between and the
	// right end [guess], picker_topbar's where none is given.
	Sprite* field_sprites[3];     // 0x3494
	Sprite* button_sprites[3];   // 0x34a0, the button's three states'
	Window* window;              // 0x34ac, the window it is made in (Picker::create's), 0 from the constructor
	Window* parent;               // 0x34b0, the window its popup opens over, from Picker::set_parent
	DrawingFont* list_font;       // 0x34b4, assigned to the drop list when present
	int32_t unknown_34b8;              // 0x34b8, 0 from the constructor
	CIV3_FIELDS(vtable, enabled, flags, origin_x, origin_y, button_width, list_height, drop_offset, chosen, unknown_20, popup, field, button,
	            field_sprites, button_sprites, window, parent, list_font, unknown_34b8)

	virtual uint32_t open_choices();
	virtual uint32_t show_choice_help(int32_t);
	virtual void choice_changed();

	static const uint32_t popup_at;
	DropList* drop() { return &drop_list; }

	enum Flag : uint8_t {
		draws_background = 0x1,        // its field's background filled and styled before its text [guess]
		open = 0x2,                    // its choices shown
		with_popup = 0x4,              // its choices in its popup, over `parent`
		centred = 0x8,                 // its text drawn at (4, 4) rather than in the field [guess]
	};

	Window* set_parent(Window* parent);
	uint32_t close();
	const char* selected_text();
	uint32_t enable(uint8_t on);
	uint32_t draw();
	void reset();
	uint32_t draw_field();
	uint32_t open_list();
	uint32_t open_with_sound();
	uint32_t select(int32_t id);
	Picker();
	virtual ~Picker();
	int32_t add(const char* text, int32_t id);
	uint32_t field_width();
	uint32_t create(int32_t x, int32_t y, int32_t width, uint32_t height, Window* parent, uint32_t flags);
	uint32_t close_field();
	uint32_t refresh_field();
	int32_t chosen_id();
	uint32_t set_field_sprites(Sprite** sprites);
	uint32_t set_button_sprites(Sprite** sprites);
	uint32_t place(uint32_t width, uint32_t height);
};

struct ReplayPicker : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
};

// The pickers whose choices' help is their Civilopedia entries: the city's
// production's and the research list's.
struct CivilopediaPicker final : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	uint32_t show_choice_help(int32_t) override;
	void choice_changed() override;
};

struct MpFiltersPicker : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
};
inline constexpr uint32_t Picker::popup_at = offsetof(Picker, popup);

} // namespace civ3

namespace civ3::ui {

const char* snippet_picker_text(Picker* picker, int32_t id);

} // namespace civ3::ui

namespace civ3 { struct Popup; }

namespace civ3::ui {

uint32_t combo_free_topbar();
uint32_t combo_free_buttons();
void picker_click_sound(uint32_t unused_self);
// The height Picker::create gives a field: its default field sprite's, or 0
// before the defaults are set. New code with no original address, for
// layouts that size a window around a picker before making it.
int32_t picker_field_height();

uint32_t* combo_set_topbar(Sprite** sprites);
uint32_t* combo_set_buttons(Sprite** sprites);
Popup* picker_popup_delete(Popup* self, uint32_t flags);
Popup* picker_popup_surface_delete(Surface* surface, uint32_t flags);
uint32_t picker_show_civilopedia(Picker*, int32_t id);
uint32_t picker_popup_chosen(Popup* popup, int32_t, int32_t);
uint32_t drop_list_form_chosen(Form* form, int32_t, int32_t);
uint32_t drop_list_slot_74(Form* form, int32_t x, int32_t y);

} // namespace civ3::ui
