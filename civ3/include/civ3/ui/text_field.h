// The text field and a window's list of controls: the field's text, cut to
// its length, and its cursor; the control that a window's list is on, and
// whether a control is in it; and the surface's markup switch, which the
// file browser's list box turns off. The compiler inlines its getters and
// setters but the text's setter.
#pragma once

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
struct TextField : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	void advance_focus() override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void set_focus(uint32_t) override;
	uint32_t left_released(int32_t, int32_t) override;
	void delete_owned(uint32_t) override;

	ScrollBar scroll_bar;       // 0x0574
	int8_t* text;                // 0x1934, or null for a field without one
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
	EngineTimer blink_timer;    // 0x1974, which blinks the caret
	CIV3_FIELDS(scroll_bar, text, changed, length, first_shown, background, selected_text, selected_background,
	            frame_light, frame_dark, frame_width, padding, modifiers, flags, selection, caret, blink, blink_timer)

	static constexpr uint32_t redraw = 0x124;
	// Its form's surface, and its scroll bar (a ScrollBar).
	static const uint32_t size;

	enum Flag : uint32_t {
		// Tab from its parent's last control goes on in the parent's own
		// parent (the text field group's fields).
		tab_out = 0x1,
		// Its text is shown as asterisks (the group's passwords [guess]).
		masked = 0x2,
	};
	enum Modifier : uint32_t { shift = 0x1, control = 0x2 };

	bool caret_fits();
	int32_t hit(int32_t x, int32_t y, const char** lines, int32_t line_count);
	int32_t on_char(int32_t character, uint32_t key);
	int32_t on_key(uint32_t key);
	void press_at(int32_t x, int32_t y);
	void release_at(int32_t x, int32_t y);
	void move(int32_t x, int32_t y);
	void wrap(const char** lines, int32_t* count);
	void caret_point(const char** lines, int32_t count, int32_t offset, int32_t* x, int32_t* y);
	int32_t line_at(int32_t offset, const char** lines, int32_t count);
	civ3::Word set_limit(uint32_t limit);
	uint32_t clear_field();
	uint32_t focus_next();
	uint32_t destruct();
	uint32_t redraw_2(uint32_t unused_arg_0, uint32_t unused_arg_1);
	uint32_t create(uint32_t x, uint32_t y, int32_t width, uint32_t height, civ3::Window* parent, uint32_t tab_out);
	bool focused();

	// The field's text (0x006239d0): a field without a buffer is
	// left alone; otherwise the text, cut (in the caller's string, a character
	// at a time from its end) to the field's length, is copied into it, the
	// caret put at its end and the field redrawn.
	void set_text(int8_t* text);
	// The caret at the text's end and the field redrawn, inlined in the
	// original: the redraw is called from `depth` bytes below c.esp, below the
	// caller's frame (civ3::call_at).
	void caret_to_end();
	// The field's text.
	int8_t* get_text();
};
inline constexpr uint32_t TextField::size = sizeof(TextField);

namespace ui {

// The control the list's cursor is on, or none for an
// empty list.
Window* control_list_current(ControlList* self);

// Whether `control` is in the list, the cursor on it
// (past the end without it).
int32_t control_list_has(ControlList* self, TextField* control);

// The surface's markup: whether its text is read with
// it.
void surface_set_markup(Surface* self, uint32_t markup);

} // namespace ui
} // namespace civ3

