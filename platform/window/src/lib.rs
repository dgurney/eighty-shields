#![deny(unsafe_code)]
//! The game's one window: its events and their queue, its painting, the
//! virtual display it believes it owns and its presentation on the host,
//! input, the clipboard, dialogs, the queued timers and the repeated-rounds
//! waits. Every call that takes in the host's events takes the game (`Game`),
//! since the window's handler, its timers, the network session and a
//! scripted session reach the game's state from there.
// Unit tests leave out the modules on SDL, which the rest serves.
#![cfg_attr(test, allow(dead_code))]

#[cfg(not(test))]
pub mod dialog;
#[cfg(not(test))]
pub mod display;
#[cfg(not(test))]
mod events;
mod game;
mod geometry;
mod gesture;
pub mod input;
mod keys;
#[cfg(not(test))]
mod overlay;
pub mod phone;
#[cfg(not(test))]
mod presenter;
mod queue;
mod round_logic;
#[cfg(not(test))]
mod rounds;
#[cfg(not(test))]
#[allow(unsafe_code)]
mod sdl;
#[cfg(not(test))]
mod uikit;
#[cfg(not(test))]
mod window;

pub use game::{Area, Game, OverlayInfo, Query, ValueHash};
pub use geometry::{Rect, Size};
pub use gesture::Contact;
pub use queue::{Callback as TimerCallback, Event, Filter, Kind as EventKind};
#[cfg(not(test))]
pub use rounds::{Round, RoundEnd, begin_round_loop, end_round, frame_wait};
#[cfg(not(test))]
pub use sdl::{automation, start};
#[cfg(not(test))]
pub use window::{
	Opened, apply_focus_mute, bounds, cancel_queued_timer, close, dispatch, has_focus, invalidate,
	open, peek, pending_paint, placement, pointer, post_key_down, post_timer_tick, request_close,
	set_bounds, show, start_queued_timer, wait,
};

// A key down's character posted (TranslateMessage's).
#[cfg(not(test))]
pub fn translate(key_down: &Event) {
	events::translate(*key_down);
}

// Clipboard text in the game's Windows-1252 encoding.
#[cfg(not(test))]
pub mod clipboard {
	pub fn set(text: &[u8]) -> bool {
		crate::events::clipboard_set(text)
	}

	// The text there, none where there is none.
	pub fn read() -> Option<Vec<u8>> {
		crate::events::clipboard_read()
	}
}
