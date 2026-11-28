// The keyboard's and the mouse's state, and the pointer's cursor.
#pragma once

#include <cstdint>

namespace platform::input {

// A key, by its virtual-key code: the game's key tables, its messages and
// scripted input hold these values, so any code casts in. Only the keys the
// code names are listed.
enum class Key : uint32_t {
	back = 0x08,
	tab = 0x09,
	enter = 0x0d,
	shift = 0x10,
	control = 0x11,
	alt = 0x12,
	capital = 0x14,
	escape = 0x1b,
	space = 0x20,
	numpad0 = 0x60,
	divide = 0x6f,
	f10 = 0x79,
	numlock = 0x90,
	scroll = 0x91,
};

// A mouse button, by its virtual-key code.
enum class Button : uint32_t { left = 1, right = 2, middle = 4 };

// The system's cursors, by the ids the original asks LoadCursorA for and
// the game's windows keep, and none, which hides the pointer.
enum class SystemCursor : uint32_t {
	none = 0,
	arrow = 32512,
	ibeam = 32513,
	wait = 32514,
	cross = 32515,
	size_nwse = 32642,
	size_nesw = 32643,
	size_we = 32644,
	size_ns = 32645,
	no = 32648,
	hand = 32649,
	app_starting = 32650,
};

// Whether the key is held now; the host's events are taken in first.
bool is_key_down(Key key);
// Whether the key was held, and whether it is toggled on (Caps Lock, Num
// Lock), as of the last input event taken off the window's queue.
bool was_key_down(Key key);
bool is_key_toggled(Key key);
// Whether the button is held now.
bool is_mouse_button_down(Button button);
// The character an unshifted key types (A to Z upper case, the digits, the
// US punctuation, and Space, Backspace, Tab, Enter and Escape), 0 for none.
uint32_t key_to_char(Key key);

// The cursor shown over the window, which returns the one before.
SystemCursor set_cursor(SystemCursor cursor);
SystemCursor cursor();
// The cursor's display count raised or lowered by one, which it returns:
// the cursor shows while it is 0 or more. The game raises it to 1 in places
// and lowers it below 0 in others, so a single hide may leave it shown.
int32_t show_cursor(bool visible);
// The pointer kept in the window, or let go.
bool confine_cursor(bool confined);

// The system's metrics the game asks for: a horizontal scroll bar's height
// (GetSystemMetrics(SM_CYHSCROLL), index 3) and the pointer's cursor width
// and height (SM_CXCURSOR and SM_CYCURSOR, indices 13 and 14).
inline constexpr uint32_t scroll_bar_height = 17, cursor_size = 32;

} // namespace platform::input
