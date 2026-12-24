//! The keyboard's and the mouse's state, and the pointer's cursor. Keys and
//! buttons are virtual-key codes, cursors the ids the original asks
//! LoadCursorA for: the game's key tables, its messages and scripted input
//! hold these values.

// The keys the game names.
pub mod key {
	pub const BACK: u32 = 0x08;
	pub const TAB: u32 = 0x09;
	pub const ENTER: u32 = 0x0d;
	pub const SHIFT: u32 = 0x10;
	pub const CONTROL: u32 = 0x11;
	pub const ALT: u32 = 0x12;
	pub const CAPITAL: u32 = 0x14;
	pub const ESCAPE: u32 = 0x1b;
	pub const SPACE: u32 = 0x20;
	pub const NUMPAD0: u32 = 0x60;
	pub const DIVIDE: u32 = 0x6f;
	pub const F10: u32 = 0x79;
	pub const NUMLOCK: u32 = 0x90;
	pub const SCROLL: u32 = 0x91;
}

// The mouse's buttons.
pub mod button {
	pub const LEFT: u32 = 1;
	pub const RIGHT: u32 = 2;
	pub const MIDDLE: u32 = 4;
}

// The system's cursors, and none, which hides the pointer.
pub mod cursor {
	pub const NONE: u32 = 0;
	pub const ARROW: u32 = 32512;
	pub const IBEAM: u32 = 32513;
	pub const WAIT: u32 = 32514;
	pub const CROSS: u32 = 32515;
	pub const SIZE_NWSE: u32 = 32642;
	pub const SIZE_NESW: u32 = 32643;
	pub const SIZE_WE: u32 = 32644;
	pub const SIZE_NS: u32 = 32645;
	pub const NO: u32 = 32648;
	pub const HAND: u32 = 32649;
	pub const APP_STARTING: u32 = 32650;
}

// The system's metrics the game asks for: a horizontal scroll bar's height
// (GetSystemMetrics(SM_CYHSCROLL)) and the pointer's cursor width and height
// (SM_CXCURSOR and SM_CYCURSOR).
pub const SCROLL_BAR_HEIGHT: u32 = 17;
pub const CURSOR_SIZE: u32 = 32;

// The character an unshifted key types (A to Z upper case, the digits, the
// US punctuation, and Space, Backspace, Tab, Enter and Escape), 0 for none.
pub fn key_to_char(key: u32) -> u32 {
	crate::keys::key_to_char(key)
}

#[cfg(not(test))]
pub use state::*;

#[cfg(not(test))]
mod state {
	use crate::events;
	pub use crate::events::{clear_color_cursor, define_color_cursor, use_color_cursor};
	use crate::game::Game;
	pub use crate::sdl::has_mouse;

	// Whether the key is held now; the host's events are taken in first.
	pub fn is_key_down(game: &mut dyn Game, key: u32) -> bool {
		events::async_key(game, key)
	}

	// Whether the key was held, and whether it is toggled on (Caps Lock, Num
	// Lock), as of the last input event taken off the window's queue.
	pub fn was_key_down(key: u32) -> bool {
		events::previous_key(key)
	}

	pub fn is_key_toggled(key: u32) -> bool {
		events::toggled_key(key)
	}

	// Whether the button is held now.
	pub fn is_mouse_button_down(game: &mut dyn Game, button: u32) -> bool {
		events::async_key(game, button)
	}

	// The cursor shown over the window, which returns the one before.
	pub fn set_cursor(cursor: u32) -> u32 {
		events::set_cursor(cursor)
	}

	pub fn cursor() -> u32 {
		events::cursor()
	}

	// The cursor's display count raised or lowered by one, which it returns:
	// the cursor shows while it is 0 or more.
	pub fn show_cursor(visible: bool) -> i32 {
		events::show_cursor(visible)
	}

	// The pointer kept in the window, or let go.
	pub fn confine_cursor(confined: bool) -> bool {
		events::confine_cursor(confined)
	}
}
