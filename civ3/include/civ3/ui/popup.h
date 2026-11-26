// The popup: the form that every message,
// question and list of choices of the game shows, with its text, its
// choices and its OK and Cancel buttons, which it lays out and runs as a
// modal window. The game's own popup (get_popup_form) and those that the
// game's code constructs on its stack are the same class.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/guest/word.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/text_field_group.h"

namespace civ3 {

// script_set_path (0x00613760) accepts fewer than 0x50 characters.
CIV3_GLOBAL(script_path, script_path, char[0x50]);
CIV3_GLOBAL(entered_text, entered_text, char[0xa000]);
CIV3_GLOBAL(entered_text_slots, entered_text, char[10][0x1000]);
CIV3_GLOBAL(popup_button_styles, popup_button_styles, uint32_t[4][3]);
CIV3_GLOBAL(popup_text_styles, popup_text_styles, uint32_t[4][4]);
CIV3_GLOBAL(popup_button_fonts, popup_button_fonts, gaddr<DrawingFont>[3]);
CIV3_GLOBAL(popup_fonts, popup_fonts, gaddr<DrawingFont>[4]);
CIV3_GLOBAL(popup_choices_hook, popup_choices_hook, Code<void(gaddr<void>, uint32_t)>);
CIV3_GLOBAL(popup_depth_reset, popup_depth_reset, uint32_t);
CIV3_GLOBAL_INIT(popup_owner_size, popup_owner_size, uint32_t[2], {100, 100});
// The window that popups are shown over and its place (popup_set_owner's).
struct PopupOwnerLayout {
	gaddr<Window> window;
	uint32_t x, y;
};
static_assert(sizeof(PopupOwnerLayout) == 12);
struct PopupOwner : View<PopupOwner, PopupOwnerLayout> {
	using View::View;
	CIV3_FIELDS(window, x, y)
};
CIV3_GLOBAL(popup_owner, popup_owner, PopupOwner);
CIV3_GLOBAL(popup_cancel_label, popup_cancel_label, gaddr<int8_t>);
CIV3_GLOBAL(popup_ok_label, popup_ok_label, gaddr<int8_t>);

// Image defaults read by constructors and set by the interface startup.
struct PopupButtonDefaultLayout {
	uint8_t value;
	uint8_t padding[3];
};
struct PopupButtonDefault : View<PopupButtonDefault, PopupButtonDefaultLayout> {
	using View::View;
	CIV3_FIELDS(value)
};

struct PopupDefaultsLayout {
	int32_t unknown_1fdc[3];
	int32_t text_colors[4], text_shadow_colors[4], text_shadow_dx[4], text_shadow_dy[4];
	embed<PopupButtonDefault> button_text_colors[3];
	int32_t button_shadow_colors[3], button_shadow_dx[3], button_shadow_dy[3];
	embed<PopupButtonDefault> button_setting_5fc;
	int32_t button_settings[3];
};
static_assert(offsetof(PopupDefaultsLayout, button_text_colors) == 0x4c);
static_assert(offsetof(PopupDefaultsLayout, button_setting_5fc) == 0x7c);
static_assert(sizeof(PopupDefaultsLayout) == 0x8c);

struct PopupDefaults : View<PopupDefaults, PopupDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(unknown_1fdc, text_colors, text_shadow_colors, text_shadow_dx, text_shadow_dy,
	            button_text_colors, button_shadow_colors, button_shadow_dx, button_shadow_dy,
	            button_setting_5fc, button_settings)
};
CIV3_GLOBAL_INIT(popup_defaults, popup_defaults, PopupDefaults,
                 {{1, 1, 255},
                  {0, -1, -1, -1},
                  {-1, -1, -1, -1},
                  {1, 1, 1, 1},
                  {1, 1, 1, 1},
                  {{{0, {0, 0, 0}}}, {{0xff, {0xff, 0xff, 0xff}}}, {{0xff, {0xff, 0xff, 0xff}}}},
                  {-1, -1, -1},
                  {1, 1, 1},
                  {1, 1, 1},
                  {{0xf7, {0, 0, 0}}},
                  {7, 248, 2}});

// The controls share a form and a list part (popup_choices_construct,
// 0x00619150). The list box, radio list and check box views include their
// stand-alone virtual bases, so only their own storage is reserved here.
struct PopupChoicesStorageLayout {
	vptr vtable;
	vptr list_vbtable;
	uint8_t list_fields[0x60 - 0x08];
	vptr radio_vbtable;
	gaddr<Sprite> radio_sprites[3];    // popup_set_choices_radio_sprites: the radio buttons' sprites (game_popup_reset_style's)
	uint8_t radio_fields[0x78 - 0x70];
	uint32_t unknown_78;               // popup_set_choices_word_14e0
	uint32_t unknown_7c;               // popup_set_choices_word_14e4
	uint8_t radio_tail[4];
	vptr check_box_vbtable;
	uint8_t check_box_fields[0xa0 - 0x88];
	embed<ChoiceGrid> grid;
	embed<TextFieldGroup> text_fields;
	uint32_t kind;
	int32_t form_displacement;
	embed<Form> form;
	int32_t part_displacement;
	embed<ListBoxBase> part;
};
static_assert(offsetof(PopupChoicesStorageLayout, list_vbtable) == 4);
static_assert(offsetof(PopupChoicesStorageLayout, radio_vbtable) == 0x60);
static_assert(offsetof(PopupChoicesStorageLayout, radio_sprites) == 0x64);
static_assert(offsetof(PopupChoicesStorageLayout, unknown_78) == 0x78);
static_assert(offsetof(PopupChoicesStorageLayout, unknown_7c) == 0x7c);
static_assert(offsetof(PopupChoicesStorageLayout, check_box_vbtable) == 0x84);
static_assert(offsetof(PopupChoicesStorageLayout, grid) == 0xa0);
static_assert(offsetof(PopupChoicesStorageLayout, text_fields) == 0x17c);
static_assert(offsetof(PopupChoicesStorageLayout, kind) == 0x204);
static_assert(offsetof(PopupChoicesStorageLayout, form) == 0x20c);
static_assert(offsetof(PopupChoicesStorageLayout, part) == 0x784);
static_assert(sizeof(PopupChoicesStorageLayout) == 0x880);

struct PopupChoicesStorage : View<PopupChoicesStorage, PopupChoicesStorageLayout> {
	using View::View;
	CIV3_FIELDS(vtable, list_vbtable, radio_vbtable, radio_sprites, unknown_78, unknown_7c, check_box_vbtable, grid,
	            text_fields, kind, form, part)

	enum Kind : uint32_t { check_kind = 1, list_kind = 2, text_kind = 4, grid_kind = 8, radio_kind = 16 };
	static constexpr uint32_t kind_mask = check_kind | list_kind | text_kind | grid_kind | radio_kind;

	ListBox list_box() const { return as<ListBox>(); }
	RadioList radio_list() const { return civ3::cast<RadioList>(radio_vbtable()); }
	CheckBox check_box() const { return civ3::cast<CheckBox>(check_box_vbtable()); }

	Form virtual_form() const { return list_vbtable().virtual_base<Form>(1); }
	ListBoxBase virtual_part() const { return list_vbtable().virtual_base<ListBoxBase>(2); }

	// The constructor and members' destructor install these on the
	// resolved bases (0x00619216 and 0x00425850).
	void install_vtables() const {
		const Form window = virtual_form();
		const ListBoxBase rows = virtual_part();
		vtable() = CIV3_VTABLE(popup_choices_vtable);
		window.window().vtable() = CIV3_VTABLE(popup_choices_form_vtable);
		window.surface().vtable() = CIV3_VTABLE(popup_choices_surface_vtable);
		rows.vtable() = CIV3_VTABLE(popup_choices_part_vtable);
		window.vtordisp() = static_cast<int32_t>(civ3::bytes_of(window) - civ3::bytes_of(form()));
		rows.vtordisp() = static_cast<int32_t>(civ3::bytes_of(rows) - civ3::bytes_of(part()));
	}

	// Slot bodies receive a base at the stand-alone offset of that
	// control. Its vbtable still resolves to the shared virtual bases.
	Form list_form_entry() const { return list_box().member_at<Form>(ListBox::form_at); }
	Form radio_form_entry() const { return radio_list().member_at<Form>(RadioList::form_at); }
	Form check_form_entry() const { return check_box().member_at<Form>(CheckBox::form_at); }
	Form grid_form_entry() const { return grid().member_at<Form>(ChoiceGrid::form_at); }
	Form text_form_entry() const { return text_fields().member_at<Form>(TextFieldGroup::form_at); }
	ListBoxBase list_part_entry() const { return list_box().member_at<ListBoxBase>(ListBox::base_at); }
	ListBoxBase radio_part_entry() const { return radio_list().member_at<ListBoxBase>(RadioList::base_at); }
	ListBoxBase check_part_entry() const { return check_box().member_at<ListBoxBase>(CheckBox::base_at); }
	ListBoxBase grid_part_entry() const { return grid().member_at<ListBoxBase>(ChoiceGrid::part_at); }
	ListBoxBase text_part_entry() const { return text_fields().member_at<ListBoxBase>(TextFieldGroup::part_at); }

	static constexpr uint32_t form_at = offsetof(Layout, form), part_at = offsetof(Layout, part);
	static PopupChoicesStorage from_form(Form form) { return civ3::containing<PopupChoicesStorage>(form, form_at); }
	static PopupChoicesStorage from_part(ListBoxBase part) { return civ3::containing<PopupChoicesStorage>(part, part_at); }
	static Form form_for_surface(Surface surface) { return civ3::containing<Form>(surface, Form::surface_at); }
};

// The sound stored for each popup transition by popup_read_script
// (0x00610df0). The shown and hidden callbacks receive the whole record.
struct PopupSoundLayout {
	char file[0x104];
	int32_t number;
	int32_t volume;
	int32_t fade;
	int32_t pitch;
	int32_t pan;
};
static_assert(offsetof(PopupSoundLayout, number) == 0x104);
static_assert(offsetof(PopupSoundLayout, pan) == 0x114);
static_assert(sizeof(PopupSoundLayout) == 0x118);

struct PopupSound : View<PopupSound, PopupSoundLayout> {
	using View::View;
	CIV3_FIELDS(file, number, volume, fade, pitch, pan)
};

// The popup (constructor popup_construct, vtable popup_base_vtable, its
// surface's popup_part_base_vtable; C3X's PopupForm), 0x2134 bytes. The
// game's popup form derives from it (Popup::game_popup_size).
struct PopupLayout {
	embed<Form> form;                  // 0x0000
	uint8_t unknown_574;               // 0x0574, 0 from the constructor
	uint8_t pad0[3];                   // 0x0575
	// What its script reader (its slot 0x170, popup_read_script) was given:
	// a text field's default text, the script's path and section, the
	// default choice, the flags and the frame.
	gaddr<const char> script_text;              // 0x0578
	gaddr<const char> script_path;              // 0x057c
	gaddr<const char> script_key;               // 0x0580
	int32_t script_choice;             // 0x0584
	uint32_t script_flags;             // 0x0588
	gaddr<Window> script_frame;             // 0x058c
	// The window the popup is shown in, or null for one of its own: the
	// popup's defaults' (popup_owner), which a popup without a window of
	// its own cannot keep (window_shown) [guess: the advisors' screen].
	gaddr<Window> owner;               // 0x0590
	int32_t owner_x;                   // 0x0594
	int32_t owner_y;                   // 0x0598
	int32_t owner_width;               // 0x059c
	int32_t owner_height;              // 0x05a0
	embed<Arena> choices_arena;        // 0x05a4, reset by popup_reset and resized by popup_clear_choices
	// The window that the popup is laid out in: itself, as the
	// constructor sets it.
	gaddr<Form> frame;                 // 0x05bc
	int32_t result;                    // 0x05c0, what popup_show returns unless cancelled
	int32_t preset;                    // 0x05c4, the choices' default, -1 (none) from the constructor
	gaddr<int8_t> title;               // 0x05c8, owned title string
	uint8_t pad1[0x5dc - 0x5cc];
	embed<Button> ok_button;           // 0x05dc
	embed<Button> cancel_button;       // 0x0cb0
	int32_t script_button_count;       // 0x1384, incremented for each #BUTTON at 0x00610bff
	gaddr<Button> choice_buttons[8];   // 0x1388, made by popup_show, of operator new
	embed<Sprite> picture_sprite;      // 0x13a8, the popup's owned picture
	gaddr<Sprite> picture;             // 0x13d4, the member's, the picture beside the text, or null [guess]
	gaddr<Sprite> unknown_13d8;        // 0x13d8, the member's, a picture or null
	gaddr<Surface> unknown_13dc[3];    // 0x13dc, the member's, the first the background tiled under the text, or null
	embed<NameList> script_button_labels; // 0x13e8, labels supplied by #BUTTON (0x00610bdd)
	embed<NameList> texts;               // 0x1418, the text's lines, a name list (name_list_construct)
	int32_t text_margins[4];           // 0x1448, from popup_text_margins
	uint32_t text_flags[2];            // 0x1458, from popup_text_flags
	int32_t unknown_1460;              // 0x1460
	int32_t text_style;                // 0x1464, -1 from the constructor: the line's style, or the default
	// The list of the choices (popup_choices, a form with a virtual base,
	// 0x00619150): its vbtable is at +4, the virtual base the
	// choices' kind's list. Of it, the popup's constructor sets the texts
	// of its states and the hook it calls as the popup is shown and hidden.
	embed<PopupChoicesStorage> choices_storage;            // 0x1468
	embed<PopupSound> choices_shown;      // 0x1ce8, from popup_choices_shown
	embed<PopupSound> choices_hidden;     // 0x1e00, from popup_choices_hidden
	Code<void(gaddr<void>, uint32_t)> choices_hook;             // 0x1f18, cdecl (state, shown), or null; from popup_choices_hook
	embed<RegionMap> table;               // 0x1f1c, a table (table_construct)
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
	gaddr<DrawingFont> fonts[4];       // 0x1fe8, its text's styles' fonts, from popup_fonts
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
	gaddr<DrawingFont> button_fonts[3]; // 0x2044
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
	gaddr<Sprite> ok_pictures[3];      // 0x2090
	gaddr<Sprite> cancel_pictures[3];    // 0x209c
	gaddr<void> button_art[10][3];     // 0x20a8, its buttons' art (Button's state_fills, then piece_sprites), from popup_button_art
	gaddr<int8_t> ok_text;               // 0x2120, the OK button's text, a block of the heap, or null
	gaddr<int8_t> cancel_text;           // 0x2124
	gaddr<int8_t> cancel_tooltip;        // 0x2128
	gaddr<int8_t> ok_tooltip;            // 0x212c
	gaddr<Window> default_parent;        // 0x2130, from popup_parent
};
static_assert(offsetof(PopupLayout, script_text) == 0x578);
static_assert(offsetof(PopupLayout, owner) == 0x590);
static_assert(offsetof(PopupLayout, choices_arena) == 0x5a4);
static_assert(offsetof(PopupLayout, frame) == 0x5bc);
static_assert(offsetof(PopupLayout, title) == 0x5c8);
static_assert(offsetof(PopupLayout, ok_button) == 0x5dc);
static_assert(offsetof(PopupLayout, cancel_button) == 0xcb0);
static_assert(offsetof(PopupLayout, script_button_count) == 0x1384);
static_assert(offsetof(PopupLayout, choice_buttons) == 0x1388);
static_assert(offsetof(PopupLayout, picture_sprite) == 0x13a8);
static_assert(offsetof(PopupLayout, picture) == 0x13d4);
static_assert(offsetof(PopupLayout, unknown_13dc) == 0x13dc);
static_assert(offsetof(PopupLayout, script_button_labels) == 0x13e8);
static_assert(offsetof(PopupLayout, texts) == 0x1418);
static_assert(offsetof(PopupLayout, text_margins) == 0x1448);
static_assert(offsetof(PopupLayout, text_flags) == 0x1458);
static_assert(offsetof(PopupLayout, text_style) == 0x1464);
static_assert(offsetof(PopupLayout, choices_storage) == 0x1468);
static_assert(offsetof(PopupLayout, choices_shown) == 0x1ce8);
static_assert(offsetof(PopupLayout, choices_hidden) == 0x1e00);
static_assert(offsetof(PopupLayout, choices_hook) == 0x1f18);
static_assert(offsetof(PopupLayout, table) == 0x1f1c);
static_assert(offsetof(PopupLayout, style) == 0x1f7c);
static_assert(offsetof(PopupLayout, flags) == 0x1f80);
static_assert(offsetof(PopupLayout, unknown_1f88) == 0x1f88);
static_assert(offsetof(PopupLayout, x) == 0x1f8c);
static_assert(offsetof(PopupLayout, height) == 0x1f98);
static_assert(offsetof(PopupLayout, button_width) == 0x1fa4);
static_assert(offsetof(PopupLayout, button_height) == 0x1fa8);
static_assert(offsetof(PopupLayout, unknown_1fac) == 0x1fac);
static_assert(offsetof(PopupLayout, button_bottom) == 0x1fb8);
static_assert(offsetof(PopupLayout, button_gap) == 0x1fbc);
static_assert(offsetof(PopupLayout, unknown_1fc4) == 0x1fc4);
static_assert(offsetof(PopupLayout, want_x) == 0x1fd0);
static_assert(offsetof(PopupLayout, unknown_1fd8) == 0x1fd8);
static_assert(offsetof(PopupLayout, unknown_1fdc) == 0x1fdc);
static_assert(offsetof(PopupLayout, fonts) == 0x1fe8);
static_assert(offsetof(PopupLayout, text_colors) == 0x1ff8);
static_assert(offsetof(PopupLayout, shadow_dy) == 0x2028);
static_assert(offsetof(PopupLayout, unknown_2038) == 0x2038);
static_assert(offsetof(PopupLayout, button_fonts) == 0x2044);
static_assert(offsetof(PopupLayout, button_text_colors) == 0x2050);
static_assert(offsetof(PopupLayout, button_shadow_colors) == 0x2054);
static_assert(offsetof(PopupLayout, button_shadow_dy) == 0x206c);
static_assert(offsetof(PopupLayout, button_setting_5fc) == 0x2078);
static_assert(offsetof(PopupLayout, button_settings) == 0x207c);
static_assert(offsetof(PopupLayout, ok_pictures) == 0x2090);
static_assert(offsetof(PopupLayout, cancel_pictures) == 0x209c);
static_assert(offsetof(PopupLayout, button_art) == 0x20a8);
static_assert(offsetof(PopupLayout, ok_text) == 0x2120);
static_assert(offsetof(PopupLayout, ok_tooltip) == 0x212c);
static_assert(offsetof(PopupLayout, default_parent) == 0x2130);
static_assert(sizeof(PopupLayout) == 0x2134);

struct Popup : View<Popup, PopupLayout> {
	using View::View;
	CIV3_FIELDS(form, unknown_574, script_text, script_path, script_key, script_choice, script_flags, script_frame, owner, owner_x, owner_y, owner_width, owner_height, choices_arena, frame, result, preset,
	            title, ok_button, cancel_button, script_button_count, choice_buttons, picture_sprite, picture,
	            unknown_13d8, unknown_13dc, script_button_labels, texts,
	            text_margins, text_flags, unknown_1460, text_style, choices_storage, choices_hook, choices_shown, choices_hidden, table, style, flags, unknown_1f84,
	            unknown_1f88, x, y, width, height, unknown_1f9c, button_width, button_height, unknown_1fac,
	            button_bottom, button_gap, unknown_1fc0, unknown_1fc4, unknown_1fc8, want_x, want_y, unknown_1fd8,
	            unknown_1fdc, fonts, text_colors, shadow_colors, shadow_dx, shadow_dy, unknown_2038, button_fonts,
	            button_text_colors, button_shadow_colors, button_shadow_dx, button_shadow_dy, button_setting_5fc,
	            button_settings, ok_pictures, cancel_pictures, button_art, ok_text, cancel_text, cancel_tooltip,
	            ok_tooltip, default_parent)

	static constexpr uint32_t size = 0x2134;
	static constexpr uint32_t unknown_5a4_at = 0x5a4, unknown_13a8_at = 0x13a8, script_button_labels_at = 0x13e8,
	                          texts_at = 0x1418, choices_at = 0x1468, table_at = 0x1f1c;
	// The choices' list's vbtable, and in its virtual base the kind's list
	// (Popup's choices' kinds) and the flags that a popup's text in it is
	// drawn with.
	static constexpr uint32_t choices_vbtable = choices_at + 4;
	// The list of its choices, the `this` of popup_add_choice.
	gaddr<void> choices() const { return choices_storage().ptr().as<void>(); }
	// The list part of its choices, their list's virtual base by the
	// vbtable's third entry (popup_setters.cpp's choices_part).
	ListBoxBase choices_part() const { return choices_storage().virtual_part(); }
	Form drawing_frame() const { return at_address<Form>(frame().get()); }
	Window choices_window() const { return choices_storage().virtual_form().window(); }
	CheckBox choices_check_box() const { return choices_storage().check_box(); }
	// Its text from a script's entry (popup_set_text_key, popup_form_set_text):
	// its vtable's slot, thiscall (script, key, a, b, flags, c).
	static constexpr uint32_t text_slot = 0x170;
	// Members of its choices' list that the code that fills a popup sets:
	// the picture grid (popup_picture_set's `this`) and the text field of a popup that asks
	// for a text (text_field_init's `this`).
	static constexpr uint32_t image_at = 0x1508, text_field_at = 0x15e4;
	ChoiceGrid picture_grid() const { return member_at<ChoiceGrid>(image_at); }
	// `want_x` and `want_y`: centred, and kept as they are by
	// popup_set_position.
	static constexpr int32_t centred = 0x1000, keep = 0x2000;

	// `flags`.
	enum Flag : uint32_t {
		cancel = 0x40,                 // a Cancel button
		hidden = 0x100,                // laid out but not shown nor run [guess]
		stays_open = 0x200,            // not closed after its modal loop [guess]
		big = 0x400,                   // its line heights not scaled up on a large screen
		not_now = 0x4000,              // not shown in a network game's AI turn [guess]
		quiet = 0x8000,                // not shown at all: popup_show returns 0
		no_ok = 0x10000,               // no OK button
		no_frame = 0x20000,            // [guess]
		buttons_hidden = 0x80000,      // its buttons neither made nor drawn
		in_owner = 0x100000,           // shown in its owner, while it has one
		modal_flags = 0x200000,        // run with the modal loop's flag 1 [guess]
		no_hook = 0x400000,            // the choices' hook not called
		text_framed = 0x800000,        // its text drawn with the flag 0x1000 [guess]
		no_texts = 0x1000000,          // no text on its OK and Cancel buttons
	};

	// The game's popup form, which derives from the popup.
	static constexpr uint32_t game_popup_size = 0x26b4;
	CIV3_VIRTUAL(answer_region, 0xd4, uint32_t(uint32_t))
	CIV3_VIRTUAL(refresh_answer, 0x174, void())
	CIV3_VIRTUAL(place_window, 0x58, void())
	CIV3_VIRTUAL(prepare_to_show, 0x184, uint32_t())
	CIV3_VIRTUAL(layout_window, 0x18c, void())
	CIV3_VIRTUAL(window_created, 0x190, void())
	CIV3_VIRTUAL(position_buttons, 0x198, void(gaddr<int32_t>, gaddr<int32_t>, gaddr<uint32_t>))
	CIV3_VIRTUAL(can_show, 0x19c, uint32_t())
	CIV3_VIRTUAL(delete_popup, 0, void(uint32_t))
	CIV3_VIRTUAL(draw_background, 0x1a0, uint32_t())
	CIV3_VIRTUAL(layout_buttons, 0x194, void())
	CIV3_VIRTUAL(finish_layout, 0x188, void())
	CIV3_VIRTUAL(reset_contents, 0x1a4, void())
	CIV3_VIRTUAL(begin_contents, 0x1a8, void())
	CIV3_VIRTUAL(read_directive, 0x1ac, uint32_t(gaddr<char>))
	CIV3_VIRTUAL(set_script_text, text_slot, int32_t(gaddr<const char>, gaddr<const char>, int32_t, Word, uint32_t, uint32_t))
	// The same slot with its arguments typed as popup_read_script takes
	// them: the script, its section, the default choice, a text field's
	// default text, the flags and the frame.
	CIV3_VIRTUAL(read_script, text_slot,
	             int32_t(gaddr<const char>, gaddr<const char>, int32_t, gaddr<const char>, uint32_t, gaddr<Window>))
};

// The game's popup form (popup_form; C3X's Popup_Form), a popup with an
// advisor beside its text, 0x26b4 bytes, as far as popup_begin_showing
// reads it.
struct GamePopupLayout {
	static constexpr bool partial = true;

	embed<Popup> popup;                // 0x0000
	uint8_t with_advisor;              // 0x2134, an advisor's head beside the text
	uint8_t centred;                   // 0x2135, placed in the middle of the screen
	uint8_t pad0[2];                   // 0x2136
	embed<Form> head;                  // 0x2138, the advisor's head, drawn on its own surface
	int32_t advisor;                   // 0x26ac, 0 to 5, 6 for none
	int32_t mood;                      // 0x26b0, the head's of the advisor, 0 to 3 [guess]
};
static_assert(offsetof(GamePopupLayout, with_advisor) == 0x2134);
static_assert(offsetof(GamePopupLayout, head) == 0x2138);
static_assert(offsetof(GamePopupLayout, head) + offsetof(FormLayout, surface) == 0x23ac);
static_assert(offsetof(GamePopupLayout, advisor) == 0x26ac);
static_assert(offsetof(GamePopupLayout, mood) == 0x26b0);
static_assert(sizeof(GamePopupLayout) == Popup::game_popup_size);

struct GamePopup : View<GamePopup, GamePopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, with_advisor, centred, head, advisor, mood)

	static constexpr uint32_t head_at = 0x2138, head_surface_at = 0x23ac;
	static constexpr int32_t no_advisor = 6;
};

namespace ui {

uint32_t game_popup_read_script(rc::Cpu& c, GamePopup self, gaddr<const char> path, gaddr<const char> key,
                                int32_t choice, gaddr<const char> text, uint32_t flags, gaddr<Window> frame);
void game_popup_center_on_city(rc::Cpu& c, GamePopup self, gaddr<const char> number);
void close_popups(rc::Cpu& c, bool force);

// The game's popup form (popup): what most of the game's messages and
// questions are shown on.
gaddr<Popup> get_popup_form(rc::Cpu& c);

// The popup's picture (its 0x13d8) dropped where it is `picture`, a sprite
// of its caller's frame that is about to go, so that no later show draws a
// sprite that is gone (docs/re/departures.md, "The game popup's picture
// after its caller").
void popup_drop_picture(rc::Cpu& c, Popup popup, Sprite picture);

// The popup's text: through its vtable's slot 0x170 (Popup's text slot),
// from the script `script`'s entry `key`, with its flags, and 0 for the
// slot's last argument. What the slot returns.
int32_t popup_set_text_key(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                           gaddr<const char> b, uint32_t flags);

// The same with all six of the slot's arguments.
int32_t popup_form_set_text(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                            gaddr<const char> b, uint32_t flags, gaddr<Window> c6);

// A line of the popup's text, its alignment from a leading "^" (alone 3,
// before another byte 1, "^^" 2), first (`first`) or
// last in its list. 1 if the list took it, 0 if not, 3 for no text.
int32_t popup_add_text(rc::Cpu& c, Popup self, gaddr<const char> text, bool first);

// A choice in the popup's list, `text` with its `value`, as the list's kind
// takes one. 0 for a kind that takes none.
int32_t popup_add_choice(rc::Cpu& c, gaddr<void> choices, gaddr<const char> text, int32_t value);

// The popup's constructor: its form, members and buttons, and its
// settings from the popups' defaults. Its `this`.
Popup popup_construct(rc::Cpu& c, Popup self);

// Lays the popup out and runs it, unless it is quiet or `no_run`: its
// window, its OK, Cancel and choices' buttons, its texts' and buttons'
// styles, then its modal loop with `a`. The result: the popup's `result`,
// or the loop's own (popup_cancelled) where it was cancelled, -1 with a
// Cancel button; -1 if it cannot be shown, 0 if it is not, or the error of
// one of its steps.
int32_t popup_show(rc::Cpu& c, Popup self, int32_t no_run, int32_t a);

// The game's popup form's slot can_show (0x19c), which popup_show asks
// first: in a network game whose AI turn runs [guess] with no screen open
// (or the preference 0x20000000 set), a popup that is not now
// (Popup::not_now) is not shown: its text's lines go to the message log
// instead, and 0 is returned. Otherwise it is shown: its texts in the
// interface's colours, its choices' list's colour by the screen's pixel
// format, and either the advisor's head of the screen player's era and its
// mood with the advisor's sound, or (centred) its place in the middle of
// the screen; 1.
int32_t popup_begin_showing(rc::Cpu& c, GamePopup self);

// The popup reset to its defaults, its lists and members emptied
// (civ3/ui/popup_reset.cpp), and the start of its filling: the reset, its
// flags, its choices' kind and their arena of `bytes`; 0, or 4 if the
// arena cannot have them.
void popup_reset(rc::Cpu& c, Popup self);
uint32_t popup_clear_choices(rc::Cpu& c, Popup self, uint32_t flags, int32_t bytes);

// The popup's slots ready (0x184) and place (0x58), which popup_show calls
// (civ3/ui/popup_layout.cpp): its text measured and its size laid out, 0
// or the choices' layout's error; and its background, picture and text
// drawn.
uint32_t popup_prepare(rc::Cpu& c, Popup self);

// The popup's slot 0x170 (civ3/ui/popup_script.cpp): its text, choices,
// look and sounds from a section of a script (Text\script.txt), after
// a reset and the start of its filling unless the flags have 0x80. 0 at
// the section's end, 1 if the section is not found or the file ends, 3
// without a section, or the start's error.
uint32_t popup_read_script(rc::Cpu& c, Popup self, gaddr<const char> path, gaddr<const char> key, int32_t choice,
                           gaddr<const char> text, uint32_t flags, gaddr<Window> frame);
void popup_draw_text(rc::Cpu& c, Popup self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(cdecl, civ3::ui::get_popup_form, get_popup_form);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_text_key, popup_set_text_key);
CIV3_NATIVE(thiscall, civ3::ui::popup_form_set_text, popup_form_set_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_add_text, popup_add_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_add_choice, popup_add_choice);
CIV3_NATIVE(thiscall, civ3::ui::popup_construct, popup_construct);
CIV3_NATIVE(thiscall, civ3::ui::popup_show, popup_show);
CIV3_NATIVE(thiscall, civ3::ui::popup_begin_showing, popup_begin_showing);
CIV3_NATIVE(thiscall, civ3::ui::popup_reset, popup_reset);
CIV3_NATIVE(thiscall, civ3::ui::popup_clear_choices, popup_clear_choices);
CIV3_NATIVE(thiscall, civ3::ui::popup_prepare, popup_prepare);
CIV3_NATIVE(thiscall, civ3::ui::popup_draw_text, popup_draw_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_read_script, popup_read_script);

CIV3_NATIVE(thiscall, civ3::ui::game_popup_center_on_city, game_popup_center_on_city);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_read_script, game_popup_read_script);
CIV3_NATIVE(cdecl, civ3::ui::close_popups, close_popups);
