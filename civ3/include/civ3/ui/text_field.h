// The text field and a window's list of controls: the field's text, cut to
// its length, and its cursor; the control that a window's list is on, and
// whether a control is in it; and the surface's markup switch, which the
// file browser's list box turns off. The compiler inlines its getters and
// setters but the text's setter.
#pragma once

#include "civ3/guest/virtual.h"

#include "civ3/engine/pcx.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The text field (C3X's Edit_Field [guess]; the edit field, constructor
// 0x00623700, 0x19a4 bytes): a form
// with a vertical scroll bar for its lines, its text in a buffer of the heap
// that its limit's setter makes (its limit and a byte), its colours and
// frame, and its caret and selection as offsets into its text.
struct TextFieldLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<ScrollBar> scroll_bar;       // 0x0574
	gaddr<int8_t> text;                // 0x1934, or null for a field without one
	// Whether its text or caret changed since it was painted, which its
	// paint clears: it scrolls the caret's line into view only then.
	int32_t changed;                   // 0x1938
	uint32_t length;                   // 0x193c, the most characters it takes
	int32_t first_shown;               // 0x1940, a field of one line's first character shown
	int32_t background;                // 0x1944
	// The colours of the selection's text and of its background, -1 for the
	// background's and the text's.
	int32_t selected_text;             // 0x1948
	int32_t selected_background;       // 0x194c
	int32_t frame_light;               // 0x1950
	int32_t frame_dark;                // 0x1954
	int32_t frame_width;               // 0x1958
	int32_t padding;                   // 0x195c, between its frame and its text
	// The modifiers of the last key: 1 Shift, 2 Ctrl.
	uint32_t modifiers;                // 0x1960
	uint32_t flags;                    // 0x1964, TextField::Flag
	int32_t selection;                 // 0x1968, where the selection starts, the caret where there is none
	int32_t caret;                     // 0x196c, the text's length as its text is set
	int32_t blink;                     // 0x1970, whether the blinking caret is shown
	embed<EngineTimer> blink_timer;    // 0x1974, which blinks the caret
};
static_assert(offsetof(TextFieldLayout, scroll_bar) == 0x574);
static_assert(offsetof(TextFieldLayout, text) == 0x1934);
static_assert(offsetof(TextFieldLayout, changed) == 0x1938);
static_assert(offsetof(TextFieldLayout, length) == 0x193c);
static_assert(offsetof(TextFieldLayout, first_shown) == 0x1940);
static_assert(offsetof(TextFieldLayout, background) == 0x1944);
static_assert(offsetof(TextFieldLayout, padding) == 0x195c);
static_assert(offsetof(TextFieldLayout, flags) == 0x1964);
static_assert(offsetof(TextFieldLayout, selection) == 0x1968);
static_assert(offsetof(TextFieldLayout, caret) == 0x196c);
static_assert(offsetof(TextFieldLayout, blink_timer) == 0x1974);

struct TextField : View<TextField, TextFieldLayout> {
	using View::View;
	CIV3_FIELDS(form, scroll_bar, text, changed, length, first_shown, background, selected_text, selected_background,
	            frame_light, frame_dark, frame_width, padding, modifiers, flags, selection, caret, blink, blink_timer)

	VptrField vtable() const { return form().window().vtable(); }
	static constexpr uint32_t redraw = 0x124;
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
	CIV3_VIRTUAL(redraw_field, redraw, uint32_t())
	// Its form's surface, and its scroll bar (a ScrollBar).
	static constexpr uint32_t surface_at = 0x274, scroll_at = 0x574;
	static constexpr uint32_t size = 0x19a4;

	enum Flag : uint32_t {
		// Tab from its parent's last control goes on in the parent's own
		// parent (the text field group's fields).
		tab_out = 0x1,
		// Its text is shown as asterisks (the group's passwords [guess]).
		masked = 0x2,
	};
	enum Modifier : uint32_t { shift = 0x1, control = 0x2 };
};

namespace ui {

// The field's text (0x006239d0): a field without a buffer is
// left alone; otherwise the text, cut (in the caller's string, a character
// at a time from its end) to the field's length, is copied into it, the
// caret put at its end and the field redrawn.
void text_field_set_text(rc::Cpu& c, TextField self, gaddr<int8_t> text);

// The caret at the text's end and the field redrawn, inlined in the
// original: the redraw is called from `depth` bytes below c.esp, below the
// caller's frame (civ3::call_at).
void text_field_caret_to_end(rc::Cpu& c, TextField self, uint32_t depth = 0);

// The field's text.
gaddr<int8_t> text_field_text(rc::Cpu& c, TextField self);

// The control the list's cursor is on, or none for an
// empty list.
gaddr<Window> control_list_current(rc::Cpu& c, ControlList self);

// Whether `control` is in the list, the cursor on it
// (past the end without it).
int32_t control_list_has(rc::Cpu& c, ControlList self, TextField control);

// The surface's markup: whether its text is read with
// it.
void surface_set_markup(rc::Cpu& c, Surface self, uint32_t markup);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::text_field_set_text, text_field_set_text);
