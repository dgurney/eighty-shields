// The interface's windows and buttons (docs/re/interface.md): the window
// that every screen, popup and control derives from, the form, which adds an
// engine surface to draw into, and the button. Classes of MSVC, declared flat
// (docs/ARCHITECTURE.md, "Typed views of game structures"): each starts with
// the one it derives from.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The window (constructor Steam 0x0061a5d0), 0x274 bytes, as far as the
// interface's code that is hand-written reads it. Its geometry is in screen pixels; its methods are
// thiscall, most of them through its vtable (Window's slots below).
struct WindowLayout {
	uint32_t vtable;                   // 0x000
	uint8_t pad0[0x0a0 - 0x004];
	uint32_t style;                    // 0x0a0, Window::child among others
	uint8_t pad1[0x130 - 0x0a4];
	uint32_t parent;                     // 0x130, the window it is drawn in, or null for one of its own
	uint8_t pad2[0x14c - 0x134];
	gaddr<int8_t> title;                 // 0x14c, a block of the heap, or null
	uint8_t pad3[0x180 - 0x150];
	// The frame's sizes, from the window's defaults (Steam 0x0074cedc,
	// 0x0074ceec, 0x0074cef0, 0x0074cef8 [guess: the border's width and
	// height, and the title's height]), which a popup lays its own out by.
	int32_t frame_width;               // 0x180
	int32_t frame_top;                 // 0x184
	int32_t frame_bottom;              // 0x188
	uint8_t pad4[0x194 - 0x18c];
	int32_t frame_margin;              // 0x194
	uint8_t pad5[0x1bc - 0x198];
	// The rectangle the window covers, right and bottom exclusive.
	int32_t left;                      // 0x1bc
	int32_t top;                       // 0x1c0
	int32_t right;                     // 0x1c4
	int32_t bottom;                    // 0x1c8
	uint8_t pad6[0x274 - 0x1cc];
};
static_assert(offsetof(WindowLayout, style) == 0x0a0);
static_assert(offsetof(WindowLayout, parent) == 0x130);
static_assert(offsetof(WindowLayout, title) == 0x14c);
static_assert(offsetof(WindowLayout, frame_width) == 0x180);
static_assert(offsetof(WindowLayout, frame_top) == 0x184);
static_assert(offsetof(WindowLayout, frame_bottom) == 0x188);
static_assert(offsetof(WindowLayout, frame_margin) == 0x194);
static_assert(offsetof(WindowLayout, left) == 0x1bc);
static_assert(offsetof(WindowLayout, bottom) == 0x1c8);
static_assert(sizeof(WindowLayout) == 0x274);

struct Window : View<Window, WindowLayout> {
	using View::View;
	CIV3_FIELDS(vtable, style, parent, title, frame_width, frame_top, frame_bottom, frame_margin, left, top, right,
	            bottom)

	// `style`'s bit of a window drawn in its parent [guess].
	static constexpr uint32_t child = 0x2;

	// The vtable's slots that the hand-written code calls, all thiscall.
	enum Slot : uint32_t {
		draw = 0x04,                   // (0): drawn [guess]
		hide = 0x08,                   // ()
		released = 0x10,               // (): the input it held let go
		run = 0x110,                   // (flags, a, 0): the modal loop, until the window closes; its result
		refresh = 0x124,               // ()
		reset = 0x170,                 // (): before it is made anew
	};
};

// The form (constructor `form_construct`, Steam 0x006180d0, GOG 0x00601e20;
// C3X's Base_Form): a window with an engine surface that it is drawn
// from, 0x574 bytes.
struct FormLayout {
	embed<Window> window;              // 0x000
	embed<Surface> surface;            // 0x274
	uint8_t pad0[0x574 - 0x52c];
};
static_assert(offsetof(FormLayout, surface) == 0x274);
static_assert(sizeof(FormLayout) == 0x574);

struct Form : View<Form, FormLayout> {
	using View::View;
	CIV3_FIELDS(window, surface)

	static constexpr uint32_t surface_at = 0x274;
};

// The control (constructor `control_construct`, Steam 0x00625040, GOG
// 0x0060ad90), a form that the player clicks, the base of the button,
// 0x630 bytes, as far as the button reads it.
struct ControlLayout {
	embed<Form> form;                  // 0x000
	int32_t unknown_574;               // 0x574, 0 from the button's constructor
	int32_t unknown_578;               // 0x578, 0 from the button's constructor
	uint8_t pad0[0x5e8 - 0x57c];
	int32_t id;                        // 0x5e8, which the parent is told of a click
	uint8_t pad1[0x5f4 - 0x5ec];
	gaddr<int8_t> text;                  // 0x5f4, a block of the heap, or null
	gaddr<int8_t> tooltip;               // 0x5f8, a block of the heap, or null
	// Settings that each return the old value as they are set (Steam
	// 0x006299f0, 0x00629a20, 0x00629a50, 0x00629a80, 0x006319b0 and
	// 0x00631980) [guess: the text's alignment and the sounds of a click].
	int32_t setting_5fc;               // 0x5fc, a byte's worth
	int32_t setting_600;               // 0x600
	int32_t setting_604;               // 0x604
	int32_t setting_608;               // 0x608
	int32_t setting_60c;               // 0x60c
	int32_t setting_610;               // 0x610
	uint8_t pad2[0x630 - 0x614];
};
static_assert(offsetof(ControlLayout, id) == 0x5e8);
static_assert(offsetof(ControlLayout, text) == 0x5f4);
static_assert(offsetof(ControlLayout, tooltip) == 0x5f8);
static_assert(offsetof(ControlLayout, setting_5fc) == 0x5fc);
static_assert(offsetof(ControlLayout, setting_610) == 0x610);
static_assert(sizeof(ControlLayout) == 0x630);

struct Control : View<Control, ControlLayout> {
	using View::View;
	CIV3_FIELDS(form, unknown_574, unknown_578, id, text, tooltip, setting_5fc, setting_600, setting_604, setting_608, setting_60c, setting_610)
};

// The button (constructor `button_construct`, Steam 0x00623c40, GOG
// 0x00609f50; vtable button_vtable, its surface's button_part_vtable), 0x6d4
// bytes, which operator new makes for a popup's choices. Its colours are
// three of each of ten kinds [guess: its states' text, frame and fill
// colours], which the button's defaults (button_colors) give it and a popup
// its own.
struct ButtonLayout {
	embed<Control> control;            // 0x000
	int32_t unknown_630;               // 0x630, 1000 from the constructor
	int32_t unknown_634;               // 0x634, -1 from the constructor
	gaddr<int8_t> sound;                 // 0x638, str_mouseoverleft from the constructor [guess: the sound of the mouse over it]
	int32_t unknown_63c[3];            // 0x63c, -1 from the constructor
	int32_t colors0[3];                // 0x648
	int32_t unknown_654[3];            // 0x654, 0 from the constructor
	int32_t unknown_660;               // 0x660
	int32_t unknown_664;               // 0x664
	int32_t colors[9][3];              // 0x668, the other nine kinds
};
static_assert(offsetof(ButtonLayout, unknown_630) == 0x630);
static_assert(offsetof(ButtonLayout, sound) == 0x638);
static_assert(offsetof(ButtonLayout, unknown_63c) == 0x63c);
static_assert(offsetof(ButtonLayout, colors0) == 0x648);
static_assert(offsetof(ButtonLayout, unknown_654) == 0x654);
static_assert(offsetof(ButtonLayout, unknown_660) == 0x660);
static_assert(offsetof(ButtonLayout, colors) == 0x668);
static_assert(sizeof(ButtonLayout) == 0x6d4);

struct Button : View<Button, ButtonLayout> {
	using View::View;
	CIV3_FIELDS(control, unknown_630, unknown_634, sound, unknown_63c, colors0, unknown_654, unknown_660, unknown_664,
	            colors)

	static constexpr uint32_t size = 0x6d4;
	// What a toggle button's window is made with besides the button's own
	// style (button_create).
	static constexpr uint32_t style = 0x220, toggle_style = 0x8000, made_style = 0x1000000;

	// What button_create and button_set_tooltip return.
	enum Error : int32_t {
		ok = 0,
		no_parent = 3,
		out_of_memory = 4,
	};
};

namespace ui {

// What Steam's getters of a form and of the screen give, which GOG's
// compiler inlines: the form's surface's width and height (its jgl
// surface's slots 0xd8 and 0xdc, 0 without one), and the screen's (jgl's
// slots 0xa8 and 0xac, 0 without jgl).
inline int32_t form_width(rc::Cpu& c, const Form& f) {
	const uint32_t s = f.surface().jgl_surface();
	return s ? static_cast<int32_t>(call_virtual(c, s, 0xd8)) : 0;
}
inline int32_t form_height(rc::Cpu& c, const Form& f) {
	const uint32_t s = f.surface().jgl_surface();
	return s ? static_cast<int32_t>(call_virtual(c, s, 0xdc)) : 0;
}
inline int32_t screen_width(rc::Cpu& c) {
	const uint32_t j = rc::rd32(c.mem, globals::jgl);
	return j ? static_cast<int32_t>(call_virtual(c, j, 0xa8)) : 0;
}
inline int32_t screen_height(rc::Cpu& c) {
	const uint32_t j = rc::rd32(c.mem, globals::jgl);
	return j ? static_cast<int32_t>(call_virtual(c, j, 0xac)) : 0;
}

// The button's constructor: the control's, then the button's vtables,
// defaults and colours (button_colors). Its `this`.
Button button_construct(rc::Cpu& c, Button self);

// Makes the button's window, of the given place and size in `parent` (none
// is an error), with its text (copied into a block of the heap, or none),
// its id, and its style, a toggle's if `toggle`; then its text's styles and
// fonts are the buttons' defaults, and it is drawn. 0, or an error: of the
// heap, or the window's.
int32_t button_create(rc::Cpu& c, Button self, gaddr<const char> text, int32_t id, int32_t x, int32_t y,
                      int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle);

// The button's tooltip: the old one freed, `text` copied into a block of
// the heap, or none. 0, or Button::out_of_memory.
int32_t button_set_tooltip(rc::Cpu& c, Button self, gaddr<const char> text);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::button_construct, button_construct);
CIV3_NATIVE(thiscall, civ3::ui::button_create, button_create);
CIV3_NATIVE(thiscall, civ3::ui::button_set_tooltip, button_set_tooltip);
