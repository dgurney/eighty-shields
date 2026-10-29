// The text field and a window's list of controls (docs/re/interface.md,
// "The text field"): the field's text, cut to its length, and its cursor;
// the control that a window's list is on, and whether a control is in it;
// and the surface's markup switch, which the file browser's list box turns
// off. Steam's getters and setters are functions of their own, which GOG's
// compiler inlines but the text's setter, so most are Steam's alone.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/ui/controls.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The text field (C3X's Edit_Field [guess]), as far as its text's methods
// read it: a buffer of the heap that its constructor makes, its length, and
// its cursor and selection [guess] as characters.
struct TextFieldLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000, slot 0x124 redraws it
	uint8_t pad0[0x1934 - 0x4];
	gaddr<int8_t> text;                // 0x1934, or null for a field without one
	uint8_t pad1[0x193c - 0x1938];
	uint32_t length;                   // 0x193c, the most characters it takes
	int32_t unknown_1940;              // 0x1940, 0 as its text is set [guess: the first character shown]
	uint8_t pad2[0x1968 - 0x1944];
	int32_t selection;                 // 0x1968, 0 as its text is set [guess: where the selection starts]
	int32_t caret;                     // 0x196c, the text's length as its text is set
};
static_assert(offsetof(TextFieldLayout, text) == 0x1934);
static_assert(offsetof(TextFieldLayout, length) == 0x193c);
static_assert(offsetof(TextFieldLayout, unknown_1940) == 0x1940);
static_assert(offsetof(TextFieldLayout, selection) == 0x1968);
static_assert(offsetof(TextFieldLayout, caret) == 0x196c);

struct TextField : View<TextField, TextFieldLayout> {
	using View::View;
	CIV3_FIELDS(vtable, text, length, unknown_1940, selection, caret)

	static constexpr uint32_t redraw = 0x124;
};

namespace ui {

// The field's text (0x006478d0 / 0x006239d0): a field without a buffer is
// left alone; otherwise the text, cut (in the caller's string, a character
// at a time from its end) to the field's length, is copied into it, the
// caret put at its end and the field redrawn.
void text_field_set_text(rc::Cpu& c, TextField self, gaddr<int8_t> text);

// The caret at the text's end and the field redrawn (Steam 0x00644710).
void text_field_caret_to_end(rc::Cpu& c, TextField self);

// The field's text (Steam 0x00644600).
gaddr<int8_t> text_field_text(rc::Cpu& c, TextField self);

// The control the list's cursor is on (Steam 0x00623b10), or none for an
// empty list.
uint32_t control_list_current(rc::Cpu& c, ControlList self);

// Whether `control` is in the list (Steam 0x00623950), the cursor on it
// (past the end without it).
int32_t control_list_has(rc::Cpu& c, ControlList self, uint32_t control);

// The surface's markup (Steam 0x00646ec0): whether its text is read with
// it (docs/re/engine.md, "The object").
void surface_set_markup(rc::Cpu& c, Surface self, uint32_t markup);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::text_field_set_text, text_field_set_text);
CIV3_NATIVE(thiscall, civ3::ui::text_field_caret_to_end, text_field_caret_to_end);
CIV3_NATIVE(thiscall, civ3::ui::text_field_text, text_field_text);
CIV3_NATIVE(thiscall, civ3::ui::control_list_current, control_list_current);
CIV3_NATIVE(thiscall, civ3::ui::control_list_has, control_list_has);
CIV3_NATIVE(thiscall, civ3::ui::surface_set_markup, surface_set_markup);
