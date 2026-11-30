#pragma once

#include "civ3/game/interface.h"
#include "civ3/guest/word.h"
#include "civ3/engine/state.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/raw.h"
#include "civ3/guest/native.h"

// The popup: the form that every message,
// question and list of choices of the game shows, with its text, its
// choices and its OK and Cancel buttons, which it lays out and runs as a
// modal window. The game's own popup (get_popup_form) and those that the
// game's code constructs on its stack are the same class.
namespace civ3 {

// The window that popups are shown over and its place (popup_set_owner's).
struct PopupOwner {
	Window* window;
	uint32_t x, y;
	CIV3_FIELDS(window, x, y)
};
// Original PopupOwner* size = 12.

// Image defaults read by constructors and set by the interface startup.
struct PopupButtonDefault {
	uint8_t value;
	uint8_t padding[3];
	CIV3_FIELDS(value)
};

struct PopupDefaults {
	int32_t unknown_1fdc[3];
	int32_t text_colors[4], text_shadow_colors[4], text_shadow_dx[4], text_shadow_dy[4];
	PopupButtonDefault button_text_colors[3];
	int32_t button_shadow_colors[3], button_shadow_dx[3], button_shadow_dy[3];
	PopupButtonDefault button_setting_5fc;
	int32_t button_settings[3];
	CIV3_FIELDS(unknown_1fdc, text_colors, text_shadow_colors, text_shadow_dx, text_shadow_dy,
	            button_text_colors, button_shadow_colors, button_shadow_dx, button_shadow_dy,
	            button_setting_5fc, button_settings)
};
static_assert(offsetof(PopupDefaults, button_text_colors) == 0x4c);
static_assert(offsetof(PopupDefaults, button_setting_5fc) == 0x7c);
static_assert(sizeof(PopupDefaults) == 0x8c);

// The popup's choices (popup_choices_construct, 0x00619150): its list
// box, radio list, check box, picture grid and text fields, which share one
// form and one list part; `kind` says which of them is shown.
struct PopupChoices : ListBox, RadioList, CheckBox, ChoiceGrid, TextFieldGroup {
	Vtable list_box_class() const override;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	Vtable part_class() const override;
	uint32_t attach_window(Window*) override;
	Window* inherited_scroll_bar() override;
	Window* detach_scroll_bar(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	uint32_t input_move(int32_t, int32_t, uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void input_key(uint32_t, uint32_t) override;
	uint32_t input_character(uint32_t) override;
	void input_left_down(uint32_t, int32_t, int32_t, uint32_t) override;
	uint32_t input_left_up(int32_t, int32_t, uint32_t) override;
	void input_right_down(uint32_t, int32_t, int32_t, uint32_t) override;
	uint32_t input_right_up(int32_t, int32_t, uint32_t) override;
	int32_t hit_frame(int32_t, int32_t) override;
	void button_hovered(int32_t, uint32_t) override;
	uint32_t button_repeated(int32_t) override;
	void button_released(int32_t) override;
	void button_pressed(int32_t) override;
	void button_state(int32_t, int32_t) override;
	uint32_t draw_button_text(Window*, const char*, int32_t) override;
	void menu_to_screen(int32_t*, int32_t*) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void advance_focus() override;
	uint32_t region_mouse_move(uint32_t, uint32_t, UiRect*) override;
	void mouse_move(uint32_t, uint32_t) override;
	void alternate_mouse_move(uint32_t, uint32_t) override;
	uint32_t follow_number_link(uint32_t, int32_t) override;
	uint32_t follow_name_link(uint32_t, const char*) override;
	uint32_t release_key(uint32_t) override;
	uint32_t press_key(uint32_t) override;
	ScrollBar* make_scroll_bar() override;
	uint32_t translate_control_value(uint32_t) override;
	uint32_t draw_control_background(Window*) override;
	uint32_t draw_control_row(Window*, int32_t, uint32_t, UiRect*) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	void list_selection_notice(int32_t, uint32_t) override;
	void list_selection(int32_t) override;
	void list_row_notice(int32_t, uint32_t) override;
	void list_row_chosen(int32_t) override;
	void adjust_resize(int32_t*, int32_t*, uint32_t*) override;
	void resized(uint32_t, uint32_t) override;
	uint32_t has_drawing_surface() override;
	void draw_frame() override;
	void draw_frame_surfaces(int32_t) override;
	void present_frame_part(Surface*, int32_t) override;
	void paint_surface(UiRect*) override;
	void paint_frame(UiRect*, int32_t) override;
	uint32_t close() override;
	void closing() override;
	uint32_t end_modal() override;
	void focus(Window*) override;
	uint32_t key_down(uint32_t, int32_t) override;
	uint32_t open(uint32_t) override;
	void opening() override;
	void paint() override;
	uint32_t present() override;
	uint32_t refresh() override;
	void released() override;
	void reset() override;
	uint32_t resize(int32_t, int32_t, uint32_t, uint32_t) override;
	int32_t run(uint32_t, uint32_t, uint32_t) override;
	int32_t run_polled(uint32_t, Code<uint32_t()>, Window*) override;
	void set_focus(uint32_t) override;
	void draw_caption(const char*, Surface*) override;
	uint32_t frame_extent() override;
	uint32_t region_left_double_click(uint32_t, uint32_t, UiRect*) override;
	void alternate_left_double_click(uint32_t, uint32_t) override;
	uint32_t region_right_double_click(uint32_t, uint32_t, UiRect*) override;
	void right_double_click(uint32_t, uint32_t) override;
	void alternate_right_double_click(uint32_t, uint32_t) override;
	uint32_t region_left_up(uint32_t, uint32_t, UiRect*) override;
	void alternate_left_up(uint32_t, uint32_t) override;
	uint32_t region_left_down(uint32_t, uint32_t, UiRect*) override;
	void alternate_left_down(uint32_t, uint32_t) override;
	uint32_t region_left_released(uint32_t, uint32_t, UiRect*) override;
	uint32_t left_released(int32_t, int32_t) override;
	void alternate_left_released(uint32_t, uint32_t) override;
	uint32_t region_right_up(uint32_t, uint32_t, UiRect*) override;
	void right_up(uint32_t, uint32_t) override;
	void alternate_right_up(uint32_t, uint32_t) override;
	uint32_t region_right_down(uint32_t, uint32_t, UiRect*) override;
	void right_down(uint32_t, uint32_t) override;
	void alternate_right_down(uint32_t, uint32_t) override;
	uint32_t region_right_released(uint32_t, uint32_t, UiRect*) override;
	void right_released(uint32_t, uint32_t) override;
	void alternate_right_released(uint32_t, uint32_t) override;
	Window* delegate_window() override;
	void delete_owned(uint32_t) override;
	int32_t attach_to(Window*, int32_t, int32_t, uint32_t) override;
	uint32_t make(int32_t, int32_t, int32_t, uint32_t) override;
	uint32_t release() override;
	uint32_t kind;
	CIV3_FIELDS(kind)

	enum Kind : uint32_t { check_kind = 1, list_kind = 2, text_kind = 4, grid_kind = 8, radio_kind = 16 };
	static constexpr uint32_t kind_mask = check_kind | list_kind | text_kind | grid_kind | radio_kind;

	ListBox* list_box() { return this; }
	RadioList* radio_list() { return this; }
	CheckBox* check_box() { return this; }
	ChoiceGrid* grid() { return this; }
	TextFieldGroup* text_fields() { return this; }
	Form* virtual_form() { return this; }
	ListBoxBase* virtual_part() { return this; }

	static PopupChoices* from_form(Form* form) { return dynamic_cast<PopupChoices*>(form); }
	static PopupChoices* from_part(ListBoxBase* part) { return dynamic_cast<PopupChoices*>(part); }
	static Form* form_for_surface(Surface* surface) { return static_cast<Form*>(surface); }
};

// The sound stored for each popup transition by popup_read_script
// (0x00610df0). The shown and hidden callbacks receive the whole record.
struct PopupSound {
	FixedString<0x104> file;
	int32_t number;
	int32_t volume;
	int32_t fade;
	int32_t pitch;
	int32_t pan;
	CIV3_FIELDS(file, number, volume, fade, pitch, pan)
};
static_assert(offsetof(PopupSound, number) == 0x104);
static_assert(offsetof(PopupSound, pan) == 0x114);
static_assert(sizeof(PopupSound) == 0x118);

// The popup (constructor popup_construct, vtable popup_base_vtable, its
// surface's popup_part_base_vtable; C3X's PopupForm), 0x2134 bytes. The
// game's popup form derives from it (Popup::game_popup_size).
struct Popup : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	int32_t hit_frame(int32_t, int32_t) override;
	void menu_to_screen(int32_t*, int32_t*) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t release_key(uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	void draw_frame_surfaces(int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void delete_owned(uint32_t) override;
	virtual void refresh_answer();
	virtual uint32_t prepare_to_show();
	virtual void layout_window();
	virtual void window_created();
	virtual void position_buttons(int32_t*, int32_t*, uint32_t*);
	virtual uint32_t can_show();
	virtual uint32_t draw_background();
	virtual void layout_buttons();
	virtual void finish_layout();
	virtual void reset_contents();
	virtual void begin_contents();
	virtual uint32_t read_directive(char*);
	virtual int32_t set_script_text(const char*, const char*, int32_t, Word, uint32_t, uint32_t);
	// The same slot with its arguments typed as popup_read_script takes
	// them: the script, its section, the default choice, a text field's
	// default text, the flags and the frame.
	virtual int32_t read_script(const char*, const char*, int32_t, const char*, uint32_t, Window*);
	uint8_t unknown_574;               // 0x0574, 0 from the constructor
	uint8_t pad0[3];                   // 0x0575
	// What its script reader (its slot 0x170, popup_read_script) was given:
	// a text field's default text, the script's path and section, the
	// default choice, the flags and the frame.
	const char* script_text;              // 0x0578
	const char* script_path;              // 0x057c
	const char* script_key;               // 0x0580
	int32_t script_choice;             // 0x0584
	uint32_t script_flags;             // 0x0588
	Window* script_frame;             // 0x058c
	// The window the popup is shown in, or null for one of its own: the
	// popup's defaults' (popup_owner), which a popup without a window of
	// its own cannot keep (window_shown) [guess: the advisors' screen].
	Window* owner;               // 0x0590
	int32_t owner_x;                   // 0x0594
	int32_t owner_y;                   // 0x0598
	int32_t owner_width;               // 0x059c
	int32_t owner_height;              // 0x05a0
	Arena choices_arena;        // 0x05a4, reset by popup_reset and resized by popup_clear_choices
	// The window that the popup is laid out in: itself, as the
	// constructor sets it.
	Form* frame;                 // 0x05bc
	int32_t result;                    // 0x05c0, what popup_show returns unless cancelled
	int32_t preset;                    // 0x05c4, the choices' default, -1 (none) from the constructor
	char* title;                 // 0x05c8, owned title string
	uint8_t pad1[0x5dc - 0x5cc];
	Button ok_button;           // 0x05dc
	Button cancel_button;       // 0x0cb0
	int32_t script_button_count;       // 0x1384, incremented for each #BUTTON at 0x00610bff
	Button* choice_buttons[8];   // 0x1388, made by popup_show, of operator new
	Sprite picture_sprite;      // 0x13a8, the popup's owned picture
	Sprite* picture;             // 0x13d4, the member's, the picture beside the text, or null [guess]
	Sprite* unknown_13d8;        // 0x13d8, the member's, a picture or null
	Surface* unknown_13dc[3];    // 0x13dc, the member's, the first the background tiled under the text, or null
	NameList script_button_labels; // 0x13e8, labels supplied by #BUTTON (0x00610bdd)
	NameList texts;               // 0x1418, the text's lines, a name list (name_list_construct)
	int32_t text_margins[4];           // 0x1448, from popup_text_margins
	uint32_t text_flags[2];            // 0x1458, from popup_text_flags
	int32_t unknown_1460;              // 0x1460
	int32_t text_style;                // 0x1464, -1 from the constructor: the line's style, or the default
	// The list of the choices (popup_choices, 0x00619150), whose form and
	// list part are virtual bases. Of it, the popup's constructor sets the texts
	// of its states and the hook it calls as the popup is shown and hidden.
	PopupChoices choices_storage;            // 0x1468
	PopupSound choices_shown;      // 0x1ce8, from popup_choices_shown
	PopupSound choices_hidden;     // 0x1e00, from popup_choices_hidden
	Code<void(void*, uint32_t)> choices_hook;             // 0x1f18, cdecl (state, shown), or null; from popup_choices_hook
	RegionMap table;               // 0x1f1c, a table (table_construct)
	uint32_t style;                    // 0x1f7c, of its window, from popup_style
	uint32_t flags;                    // 0x1f80, Popup's flags
	uint32_t unknown_1f84;             // 0x1f84
	int32_t unknown_1f88;              // 0x1f88, the columns of buttons [guess]
	int32_t x;                         // 0x1f8c, where it is shown
	int32_t y;                         // 0x1f90
	int32_t width;                     // 0x1f94
	int32_t height;                    // 0x1f98
	int32_t unknown_1f9c[2];           // 0x1f9c
	int32_t button_width;              // 0x1fa4
	int32_t button_height;             // 0x1fa8
	int32_t unknown_1fac[3];           // 0x1fac
	int32_t button_bottom;             // 0x1fb8, the buttons' distance from the bottom [guess]
	int32_t button_gap;                // 0x1fbc
	int32_t unknown_1fc0;              // 0x1fc0
	int32_t unknown_1fc4;              // 0x1fc4
	int32_t unknown_1fc8[2];           // 0x1fc8
	// Where it is shown: a place, centred (Popup::centred), or from the
	// right or bottom if negative; 0x2000 keeps it (popup_set_position).
	int32_t want_x;                    // 0x1fd0, 0x1000 from the constructor
	int32_t want_y;                    // 0x1fd4, 0x1000 from the constructor
	int32_t unknown_1fd8;              // 0x1fd8
	int32_t unknown_1fdc[3];           // 0x1fdc, from popup_defaults
	DrawingFont* fonts[4];       // 0x1fe8, its text's styles' fonts, from popup_fonts
	// Its text's four styles (the surface's): their colours, shadows'
	// colours and shadows' offsets, from popup_defaults.
	int32_t text_colors[4];            // 0x1ff8
	int32_t shadow_colors[4];          // 0x2008
	int32_t shadow_dx[4];              // 0x2018
	int32_t shadow_dy[4];              // 0x2028
	Code<uint32_t(uint32_t)> unknown_2038[3]; // 0x2038, a choice grid's handlers (ChoiceGrid's select_picture, press_handlers[5], draw_picture), or null
	// Its buttons' fonts, their text's three styles (a palette index for
	// the text's colour, and their shadows' colours and offsets) and settings
	// (Control's settings), from popup_button_fonts and popup_defaults.
	DrawingFont* button_fonts[3]; // 0x2044
	uint8_t button_text_colors[3];     // 0x2050
	uint8_t pad2;                      // 0x2053
	int32_t button_shadow_colors[3];   // 0x2054
	int32_t button_shadow_dx[3];       // 0x2060
	int32_t button_shadow_dy[3];       // 0x206c
	uint8_t button_setting_5fc;        // 0x2078
	uint8_t pad3[3];                   // 0x2079
	int32_t button_settings[5];        // 0x207c, the other settings 0x600 to 0x610
	// Pictures of the OK and Cancel buttons, three each, or none [guess:
	// their states'], which take the place of their colours.
	Sprite* ok_pictures[3];      // 0x2090
	Sprite* cancel_pictures[3];    // 0x209c
	ButtonArt button_art;       // 0x20a8, its buttons' art, from popup_button_art
	int8_t* ok_text;               // 0x2120, the OK button's text, a block of the heap, or null
	int8_t* cancel_text;           // 0x2124
	int8_t* cancel_tooltip;        // 0x2128
	int8_t* ok_tooltip;            // 0x212c
	Window* default_parent;        // 0x2130, from popup_parent
	CIV3_FIELDS(unknown_574, script_text, script_path, script_key, script_choice, script_flags, script_frame, owner, owner_x, owner_y, owner_width, owner_height, choices_arena, frame, result, preset,
	            title, ok_button, cancel_button, script_button_count, choice_buttons, picture_sprite, picture,
	            unknown_13d8, unknown_13dc, script_button_labels, texts,
	            text_margins, text_flags, unknown_1460, text_style, choices_storage, choices_hook, choices_shown, choices_hidden, table, style, flags, unknown_1f84,
	            unknown_1f88, x, y, width, height, unknown_1f9c, button_width, button_height, unknown_1fac,
	            button_bottom, button_gap, unknown_1fc0, unknown_1fc4, unknown_1fc8, want_x, want_y, unknown_1fd8,
	            unknown_1fdc, fonts, text_colors, shadow_colors, shadow_dx, shadow_dy, unknown_2038, button_fonts,
	            button_text_colors, button_shadow_colors, button_shadow_dx, button_shadow_dy, button_setting_5fc,
	            button_settings, ok_pictures, cancel_pictures, button_art, ok_text, cancel_text, cancel_tooltip,
	            ok_tooltip, default_parent)

	static const uint32_t size;
	static const uint32_t unknown_5a4_at, unknown_13a8_at, script_button_labels_at, texts_at, choices_at, table_at;
	// The list of its choices, the `this` of popup_add_choice.
	PopupChoices* choices() { return &choices_storage; }
	// The list part of its choices, their list's virtual base.
	ListBoxBase* choices_part() { return choices_storage.virtual_part(); }
	Form* drawing_frame() const { return static_cast<Form*>(frame); }
	Window* choices_window() { return choices_storage.virtual_form(); }
	CheckBox* choices_check_box() { return choices_storage.check_box(); }
	// Its text from a script's entry (popup_set_text_key, popup_form_set_text):
	// its vtable's slot, thiscall (script, key, a, b, flags, c).
	static constexpr uint32_t text_slot = 0x170;
	// The picture grid of its choices, popup_picture_set's `this`.
	ChoiceGrid* picture_grid() { return choices_storage.grid(); }
	// `want_x` and `want_y`: centred, and kept as they are by
	// popup_set_position.
	static constexpr int32_t centred = 0x1000, keep = 0x2000;

	// `flags`: what the rules' popups ask of it.
	using Flag = game::Popup::Flag;
	using enum game::Popup::Flag;

	// The game's popup form, which derives from the popup.
	static constexpr uint32_t game_popup_size = 0x26b4;
};
inline constexpr uint32_t Popup::choices_at = offsetof(Popup, choices_storage);
inline constexpr uint32_t Popup::size = sizeof(Popup);
inline constexpr uint32_t Popup::unknown_5a4_at = offsetof(Popup, choices_arena);
inline constexpr uint32_t Popup::unknown_13a8_at = offsetof(Popup, picture_sprite);
inline constexpr uint32_t Popup::script_button_labels_at = offsetof(Popup, script_button_labels);
inline constexpr uint32_t Popup::texts_at = offsetof(Popup, texts);
inline constexpr uint32_t Popup::table_at = offsetof(Popup, table);

// The game's popup form (popup_form; C3X's Popup_Form), a popup with an
// advisor beside its text, 0x26b4 bytes, as far as popup_begin_showing
// reads it.
struct GamePopup : Popup {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t follow_number_link(uint32_t, int32_t) override;
	uint32_t follow_name_link(uint32_t, const char*) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void closing() override;
	void opening() override;
	void reset() override;
	uint32_t frame_extent() override;
	void delete_owned(uint32_t) override;
	void refresh_answer() override;
	void position_buttons(int32_t*, int32_t*, uint32_t*) override;
	uint32_t can_show() override;
	void finish_layout() override;
	void reset_contents() override;
	void begin_contents() override;
	uint32_t read_directive(char*) override;
	int32_t set_script_text(const char*, const char*, int32_t, Word, uint32_t, uint32_t) override;
	int32_t read_script(const char*, const char*, int32_t, const char*, uint32_t, Window*) override;

	uint8_t with_advisor;              // 0x2134, an advisor's head beside the text
	uint8_t centred;                   // 0x2135, placed in the middle of the screen
	uint8_t pad0[2];                   // 0x2136
	Form head;                  // 0x2138, the advisor's head, drawn on its own surface
	int32_t advisor;                   // 0x26ac, 0 to 5, 6 for none
	int32_t mood;                      // 0x26b0, the head's of the advisor, 0 to 3 [guess]
	CIV3_FIELDS(with_advisor, centred, head, advisor, mood)

	static const uint32_t head_at;
	static constexpr int32_t no_advisor = 6;
};
inline constexpr uint32_t GamePopup::head_at = offsetof(GamePopup, head);
// Original offsetof(GamePopup, head) + offsetof(Form, surface) == 0x23ac.
// Original GamePopup* size = Popup::game_popup_size.

namespace ui {

uint32_t game_popup_read_script(GamePopup* self, const char* path, const char* key, int32_t choice, const char* text, uint32_t flags, Window* frame);
void game_popup_center_on_city(GamePopup* self, const char* number);
void close_popups(bool force);

// The game's popup form (popup): what most of the game's messages and
// questions are shown on.
Popup* get_popup_form();

// The popup's picture (its 0x13d8) dropped where it is `picture`, a sprite
// of its caller's frame that is about to go, so that no later show draws a
// dangling sprite.
void popup_drop_picture(Popup* popup, Sprite* picture);

// The popup's text: through its vtable's slot 0x170 (Popup's text slot),
// from the script `script`'s entry `key`, with its flags, and 0 for the
// slot's last argument. What the slot returns.
int32_t popup_set_text_key(Popup* self, const char* script, const char* key, int32_t a, const char* b, uint32_t flags);

// The same with all six of the slot's arguments.
int32_t popup_form_set_text(Popup* self, const char* script, const char* key, int32_t a, const char* b, uint32_t flags, Window* c6);

// A line of the popup's text, its alignment from a leading "^" (alone 3,
// before another byte 1, "^^" 2), first (`first`) or
// last in its list. 1 if the list took it, 0 if not, 3 for no text.
int32_t popup_add_text(Popup* self, const char* text, bool first);

// A choice in the popup's list, `text` with its `value`, as the list's kind
// takes one. 0 for a kind that takes none.
int32_t popup_add_choice(PopupChoices* choices, const char* text, int32_t value);

// The popup's constructor: its form, members and buttons, and its
// settings from the popups' defaults. Its `this`.
Popup* popup_construct(Popup* self);

// Lays the popup out and runs it, unless it is quiet or `no_run`: its
// window, its OK, Cancel and choices' buttons, its texts' and buttons'
// styles, then its modal loop with `a`. The result: the popup's `result`,
// or the loop's own (popup_cancelled) where it was cancelled, -1 with a
// Cancel button; -1 if it cannot be shown, 0 if it is not, or the error of
// one of its steps.
int32_t popup_show(Popup* self, int32_t no_run, int32_t a);

// The game's popup form's slot can_show (0x19c), which popup_show asks
// first: in a network game whose AI turn runs [guess] with no screen open
// (or the preference 0x20000000 set), a popup that is not now
// (Popup::not_now) is not shown: its text's lines go to the message log
// instead, and 0 is returned. Otherwise it is shown: its texts in the
// interface's colours, its choices' list's colour by the screen's pixel
// format, and either the advisor's head of the screen player's era and its
// mood with the advisor's sound, or (centred) its place in the middle of
// the screen; 1.
int32_t popup_begin_showing(GamePopup* self);

// The popup reset to its defaults, its lists and members emptied
// (civ3/ui/popup_reset.cpp), and the start of its filling: the reset, its
// flags, its choices' kind and their arena of `bytes`; 0, or 4 if the
// arena cannot have them.
void popup_reset(Popup* self);
uint32_t popup_clear_choices(Popup* self, uint32_t flags, int32_t bytes);

// The popup's slots ready (0x184) and place (0x58), which popup_show calls
// (civ3/ui/popup_layout.cpp): its text measured and its size laid out, 0
// or the choices' layout's error; and its background, picture and text
// drawn.
uint32_t popup_prepare(Popup* self);

// The popup's slot 0x170 (civ3/ui/popup_script.cpp): its text, choices,
// look and sounds from a section of a script (Text\script.txt), after
// a reset and the start of its filling unless the flags have 0x80. 0 at
// the section's end, 1 if the section is not found or the file ends, 3
// without a section, or the start's error.
uint32_t popup_read_script(Popup* self, const char* path, const char* key, int32_t choice, const char* text, uint32_t flags, Window* frame);
void popup_draw_text(Popup* self);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

ScrollBar* popup_choices_parent_slot_20(Form* entry);
uint32_t popup_choices_parent_slot_24(Form* entry, uint32_t value);
Word popup_choices_paint(Form* entry);
uint32_t popup_choices_wheel(Form* entry, int32_t delta, int32_t x, int32_t y);
uint32_t popup_choices_scroll(Form* entry, int32_t how, int32_t value);
Word popup_choices_mouse_move(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_forget_hover(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_parent_slot_74(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_mouse_down(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_key_down(Form* entry, uint32_t key);
uint32_t popup_choices_chosen(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_press_7c(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_press_80(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_press_84(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_press_88(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_press_9c(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_refresh(Form* entry, uint32_t state);
uint32_t popup_choices_focus_next(Form* entry);
uint32_t popup_choices_attach(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t flags);
ScrollBar* popup_choices_slot_18(Form* entry);
uint32_t popup_choices_slot_1c(Form* entry, uint32_t value);
Word popup_choices_slot_58(Form* entry);
uint32_t popup_choices_slot_64(Form* entry, int32_t delta, int32_t x, int32_t y);
Word popup_choices_slot_6c(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_70(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_74(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_78(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_7c(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_80(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_84(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_88(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_90(Form* entry, uint32_t key);
uint32_t popup_choices_slot_98(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_9c(Form* entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_e4(Form* entry, int32_t how, int32_t value);
uint32_t popup_choices_slot_f0(Form* entry, uint32_t state);
uint32_t popup_choices_slot_12c(Form* entry);
Word popup_choices_part_paint(ListBoxBase* part);
uint32_t popup_choices_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags);

void popup_choices_destruct_members(Form* form);
void popup_choices_destruct(PopupChoices* self);
PopupChoices* popup_choices_delete(Form* form, uint32_t flags);
PopupChoices* popup_choices_surface_delete(Surface* surface, uint32_t flags);
PopupChoices* popup_choices_part_delete(ListBoxBase* part, uint32_t flags);

PopupChoices* popup_choices_construct(PopupChoices* self, uint32_t most_derived);
uint32_t popup_choices_set_kind(PopupChoices* self, uint32_t kind, Window* parent, int32_t x, int32_t y, uint32_t flags);
uint32_t attach_popup_choices(PopupChoices* self, Window* parent, int32_t x, int32_t y, uint32_t flags, uint32_t no_choice);
uint32_t popup_choices_measure(PopupChoices* self);
uint32_t popup_choices_count(PopupChoices* self);
uint32_t popup_choices_set_allocation(PopupChoices* self, int32_t bytes);
uint32_t popup_choices_set_arena(PopupChoices* self, Arena* arena);

uint32_t popup_none_shown(Popup* self);
uint32_t popup_defaults_init();
void popup_defaults_release();
uint32_t script_set_path(const char* path);
Popup* popup_new();
uint32_t popup_take_answer(Popup* popup, uint32_t unused_arg_0);
uint32_t popup_answer_running();
uint32_t popup_set_ok_text(const char* text);
uint32_t popup_set_cancel_text(const char* text);
uint32_t popup_movable2(civ3::Popup* self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t popup_movable1(civ3::Popup* self, uint32_t unused_arg_0);

uint32_t popup_set_ok_button_text(Popup* p, const char* text);

uint32_t popup_set_cancel_button_text(Popup* p, const char* text);

uint32_t popup_set_ok_tooltip(Popup* p, const char* text);

uint32_t popup_set_cancel_tooltip(Popup* p, const char* text);

uint32_t popup_set_title(Popup* p, const char* text);

uint32_t popup_add_script_button(Popup* p, const char* text);

uint32_t popup_set_choice_spacing(Popup* p, int32_t value);

uint32_t popup_set_choice_height(Popup* p, int32_t value);

uint32_t popup_set_position(Popup* p, int32_t x, int32_t y);

uint32_t popup_set_checked(Popup* p, uint32_t checked);

uint32_t popup_checked(Popup* p);

uint32_t popup_set_default_fonts(DrawingFont* main, DrawingFont* second, DrawingFont* third, DrawingFont* fourth);

uint32_t popup_set_heading_fonts(DrawingFont* main, DrawingFont* second, DrawingFont* third);

uint32_t popup_hit_test(Popup* p, int32_t x, int32_t y);

Sprite* popup_set_choices_radio_sprites(Popup* p, Sprite* first, Sprite* second, Sprite* third);

uint32_t popup_set_choices_word_14e0(Popup* p, uint32_t value);

uint32_t popup_set_choices_word_14e4(Popup* p, uint32_t value);

uint32_t popup_set_owner(Window* window, int32_t x, int32_t y, int32_t width, int32_t height);

uint32_t popup_click_region(Popup* p, int32_t x, int32_t y);

uint32_t popup_answer(Popup* popup, int32_t id);

uint32_t popup_draw_picture(Popup* popup, int32_t part);

uint32_t list_part_set_flag1(ListBoxBase* list, uint32_t enabled);

uint32_t list_part_set_flag2(ListBoxBase* list, uint32_t enabled);

uint32_t popup_set_text_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style3(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

} // namespace civ3::ui
