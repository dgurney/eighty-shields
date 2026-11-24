// The popup: the form that every message,
// question and list of choices of the game shows, with its text, its
// choices and its OK and Cancel buttons, which it lays out and runs as a
// modal window. The game's own popup (get_popup_form) and those that the
// game's code constructs on its stack are the same class.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"

namespace civ3 {

// script_set_path (0x00613760) accepts fewer than 0x50 characters.
CIV3_GLOBAL(script_path, script_path, char[0x50]);
CIV3_GLOBAL(entered_text, entered_text, char[0xa000]);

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
	uint32_t script_text;              // 0x0578
	uint32_t script_path;              // 0x057c
	uint32_t script_key;               // 0x0580
	int32_t script_choice;             // 0x0584
	uint32_t script_flags;             // 0x0588
	uint32_t script_frame;             // 0x058c
	// The window the popup is shown in, or null for one of its own: the
	// popup's defaults' (popup_owner), which a popup without a window of
	// its own cannot keep (window_shown) [guess: the advisors' screen].
	uint32_t owner;                      // 0x0590
	int32_t owner_x;                   // 0x0594
	int32_t owner_y;                   // 0x0598
	int32_t owner_width;               // 0x059c
	int32_t owner_height;              // 0x05a0
	uint8_t unknown_5a4[0x18];         // 0x05a4, a member of 0x18 bytes (0x005f7870)
	// The window that the popup is laid out in: itself, as the
	// constructor sets it.
	uint32_t frame;                      // 0x05bc
	int32_t result;                    // 0x05c0, what popup_show returns unless cancelled
	int32_t preset;                    // 0x05c4, the choices' default, -1 (none) from the constructor
	uint32_t parent;                     // 0x05c8, which its window is made in, or null
	uint8_t pad1[0x5dc - 0x5cc];
	embed<Button> ok_button;           // 0x05dc
	embed<Button> cancel_button;       // 0x0cb0
	int32_t unknown_1384;              // 0x1384, the rows of buttons before the choices [guess]
	gaddr<Button> choice_buttons[8];   // 0x1388, made by popup_show, of operator new
	uint8_t unknown_13a8[0x2c];        // 0x13a8, a member (sprite_construct)
	uint32_t picture;                    // 0x13d4, the member's, the picture beside the text, or null [guess]
	int32_t unknown_13d8;              // 0x13d8, the member's
	int32_t unknown_13dc[3];           // 0x13dc, the member's
	uint8_t name_list_13e8[0x30];      // 0x13e8, a name list (name_list_construct)
	uint8_t texts[0x30];               // 0x1418, the text's lines, a name list (name_list_construct)
	int32_t text_margins[4];           // 0x1448, from popup_text_margins
	uint32_t text_flags[2];            // 0x1458, from popup_text_flags
	int32_t unknown_1460;              // 0x1460
	int32_t text_style;                // 0x1464, -1 from the constructor: the line's style, or the default
	// The list of the choices (popup_choices, a form with a virtual base,
	// 0x00619150): its vbtable is at +4, the virtual base the
	// choices' kind's list. Of it, the popup's constructor sets the texts
	// of its states and the hook it calls as the popup is shown and hidden.
	uint8_t choices[0x880];            // 0x1468
	uint8_t choices_shown[0x118];      // 0x1ce8, from popup_choices_shown
	uint8_t choices_hidden[0x118];     // 0x1e00, from popup_choices_hidden
	uint32_t choices_hook;             // 0x1f18, cdecl (state, shown), or null; from popup_choices_hook
	uint8_t table[0x60];               // 0x1f1c, a table (table_construct)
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
	uint32_t fonts[4];                 // 0x1fe8, its text's styles' fonts, from popup_fonts
	// Its text's four styles (the surface's): their colours, shadows'
	// colours and shadows' offsets, from popup_defaults.
	int32_t text_colors[4];            // 0x1ff8
	int32_t shadow_colors[4];          // 0x2008
	int32_t shadow_dx[4];              // 0x2018
	int32_t shadow_dy[4];              // 0x2028
	int32_t unknown_2038[3];           // 0x2038
	// Its buttons' fonts, their text's three styles (a palette index for
	// the text's colour, and their shadows' colours and offsets) and settings
	// (Control's settings), from popup_button_fonts and popup_defaults.
	uint32_t button_fonts[3];          // 0x2044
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
	int32_t ok_pictures[3];            // 0x2090
	int32_t cancel_pictures[3];        // 0x209c
	int32_t button_colors[10][3];      // 0x20a8, its buttons' colours (Button's), from popup_button_colors
	gaddr<int8_t> ok_text;               // 0x2120, the OK button's text, a block of the heap, or null
	gaddr<int8_t> cancel_text;           // 0x2124
	gaddr<int8_t> cancel_tooltip;        // 0x2128
	gaddr<int8_t> ok_tooltip;            // 0x212c
	uint32_t default_parent;             // 0x2130, from popup_parent
};
static_assert(offsetof(PopupLayout, script_text) == 0x578);
static_assert(offsetof(PopupLayout, owner) == 0x590);
static_assert(offsetof(PopupLayout, unknown_5a4) == 0x5a4);
static_assert(offsetof(PopupLayout, frame) == 0x5bc);
static_assert(offsetof(PopupLayout, parent) == 0x5c8);
static_assert(offsetof(PopupLayout, ok_button) == 0x5dc);
static_assert(offsetof(PopupLayout, cancel_button) == 0xcb0);
static_assert(offsetof(PopupLayout, unknown_1384) == 0x1384);
static_assert(offsetof(PopupLayout, choice_buttons) == 0x1388);
static_assert(offsetof(PopupLayout, unknown_13a8) == 0x13a8);
static_assert(offsetof(PopupLayout, picture) == 0x13d4);
static_assert(offsetof(PopupLayout, unknown_13dc) == 0x13dc);
static_assert(offsetof(PopupLayout, name_list_13e8) == 0x13e8);
static_assert(offsetof(PopupLayout, texts) == 0x1418);
static_assert(offsetof(PopupLayout, text_margins) == 0x1448);
static_assert(offsetof(PopupLayout, text_flags) == 0x1458);
static_assert(offsetof(PopupLayout, text_style) == 0x1464);
static_assert(offsetof(PopupLayout, choices) == 0x1468);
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
static_assert(offsetof(PopupLayout, button_colors) == 0x20a8);
static_assert(offsetof(PopupLayout, ok_text) == 0x2120);
static_assert(offsetof(PopupLayout, ok_tooltip) == 0x212c);
static_assert(offsetof(PopupLayout, default_parent) == 0x2130);
static_assert(sizeof(PopupLayout) == 0x2134);

struct Popup : View<Popup, PopupLayout> {
	using View::View;
	CIV3_FIELDS(form, unknown_574, script_text, script_path, script_key, script_choice, script_flags, script_frame, owner, owner_x, owner_y, owner_width, owner_height, frame, result, preset,
	            parent, ok_button, cancel_button, unknown_1384, choice_buttons, picture, unknown_13d8, unknown_13dc,
	            text_margins, text_flags, unknown_1460, text_style, choices_hook, style, flags, unknown_1f84,
	            unknown_1f88, x, y, width, height, unknown_1f9c, button_width, button_height, unknown_1fac,
	            button_bottom, button_gap, unknown_1fc0, unknown_1fc4, unknown_1fc8, want_x, want_y, unknown_1fd8,
	            unknown_1fdc, fonts, text_colors, shadow_colors, shadow_dx, shadow_dy, unknown_2038, button_fonts,
	            button_text_colors, button_shadow_colors, button_shadow_dx, button_shadow_dy, button_setting_5fc,
	            button_settings, ok_pictures, cancel_pictures, button_colors, ok_text, cancel_text, cancel_tooltip,
	            ok_tooltip, default_parent)

	static constexpr uint32_t size = 0x2134;
	static constexpr uint32_t unknown_5a4_at = 0x5a4, unknown_13a8_at = 0x13a8, name_list_13e8_at = 0x13e8,
	                          texts_at = 0x1418, choices_at = 0x1468, table_at = 0x1f1c;
	// The choices' list's vbtable, and in its virtual base the kind's list
	// (Popup's choices' kinds) and the flags that a popup's text in it is
	// drawn with.
	static constexpr uint32_t choices_vbtable = choices_at + 4;
	// The list of its choices, the `this` of popup_add_choice.
	gaddr<void> choices() const { return gaddr<void>(addr + choices_at); }
	// The list part of its choices, their list's virtual base by the
	// vbtable's third entry (popup_setters.cpp's choices_part).
	ListBoxBase choices_part() const {
		const uint32_t vbptr = addr + choices_vbtable;
		return {mem, vbptr + rc::rd32(mem, rc::rd32(mem, vbptr) + 8)};
	}
	// Its text from a script's entry (popup_set_text_key, popup_form_set_text):
	// its vtable's slot, thiscall (script, key, a, b, flags, c).
	static constexpr uint32_t text_slot = 0x170;
	// Members of its choices' list that the code that fills a popup sets:
	// the image beside its text (popup_picture_set's `this`), a flag set
	// where the popup shows none, and the text field of a popup that asks
	// for a text (text_field_init's `this`).
	static constexpr uint32_t image_at = 0x1508, no_image_at = 0x1590, text_field_at = 0x15e4;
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
	CIV3_VIRTUAL(set_script_text, text_slot, int32_t(gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t))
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
	uint8_t head[0x274];               // 0x2138, the advisor's head, a form (vtable at 0)
	uint8_t head_surface[0x300];       // 0x23ac, which the head's sprite is drawn into [guess: its surface's]
	int32_t advisor;                   // 0x26ac, 0 to 5, 6 for none
	int32_t mood;                      // 0x26b0, the head's of the advisor, 0 to 3 [guess]
};
static_assert(offsetof(GamePopupLayout, with_advisor) == 0x2134);
static_assert(offsetof(GamePopupLayout, head) == 0x2138);
static_assert(offsetof(GamePopupLayout, head_surface) == 0x23ac);
static_assert(offsetof(GamePopupLayout, advisor) == 0x26ac);
static_assert(offsetof(GamePopupLayout, mood) == 0x26b0);
static_assert(sizeof(GamePopupLayout) == Popup::game_popup_size);

struct GamePopup : View<GamePopup, GamePopupLayout> {
	using View::View;
	CIV3_FIELDS(popup, with_advisor, centred, advisor, mood)

	static constexpr uint32_t head_at = 0x2138, head_surface_at = 0x23ac;
	static constexpr int32_t no_advisor = 6;
};

namespace ui {

// The game's popup form (popup): what most of the game's messages and
// questions are shown on.
gaddr<Popup> get_popup_form(rc::Cpu& c);

// The popup's picture (its 0x13d8) dropped where it is `picture`, a sprite
// of its caller's frame that is about to go, so that no later show draws a
// sprite that is gone (docs/re/departures.md, "The game popup's picture
// after its caller").
void popup_drop_picture(rc::Cpu& c, Popup popup, uint32_t picture);

// The popup's text: through its vtable's slot 0x170 (Popup's text slot),
// from the script `script`'s entry `key`, with its flags, and 0 for the
// slot's last argument. What the slot returns.
int32_t popup_set_text_key(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                           int32_t b, uint32_t flags);

// The same with all six of the slot's arguments.
int32_t popup_form_set_text(rc::Cpu& c, Popup self, gaddr<const char> script, gaddr<const char> key, int32_t a,
                            int32_t b, uint32_t flags, int32_t c6);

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
uint32_t popup_read_script(rc::Cpu& c, Popup self, uint32_t path, uint32_t key, int32_t choice, uint32_t text,
                           uint32_t flags, uint32_t frame);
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
