//! The engine's movie loop on the shared FFmpeg-backed Bink playback. The
//! player (`MoviePlayer`) is a value of its holder's frame.

use civ3_base::Vtable;
use civ3_movie::Playback;

use crate::engine::window::message_pump::{pump_keyboard, pump_mouse};
use crate::state::UiCx;

/// The movie player (vtable movie_player_vtable): the window it plays in,
/// and the playback while one plays.
pub struct MoviePlayer {
	pub vtable: Vtable,
	pub window: u32,
	pub playback: Option<Playback>,
}

impl MoviePlayer {
	pub const class_vtable: Vtable = civ3_base::vtable!(movie_player_vtable);

	/// The constructor: no playback, no window.
	pub fn new() -> Self {
		Self {
			vtable: MoviePlayer::class_vtable,
			window: 0,
			playback: None,
		}
	}

	/// The destructor: its playback closed.
	pub fn destruct(&mut self) {
		if let Some(playback) = self.playback.take() {
			playback.close();
		}
	}

	/// The scalar deleting destructor: the destructor; the player is its
	/// holder's, which frees it.
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		let _ = flags;
		self.destruct();
	}

	/// The movie at `path` played at (x, y) of the window, the keyboard
	/// and the mouse pumped while each frame waits, until it ends or a key
	/// or a click swallows it: 0; 7 without a window, 1 where it cannot
	/// play. `sound` nothing reads.
	pub fn play(&mut self, cx: &mut UiCx<'_>, path: &[u8], x: i32, y: i32, sound: u32) -> u32 {
		let _ = sound;
		if self.window == 0 {
			return 7;
		}
		self.playback = civ3_movie::open(civ3_base::text::cstr::view(path), x, y);
		if self.playback.is_none() {
			return 1;
		}
		cx.es.key_swallowed = 1;
		civ3_window::input::show_cursor(false);
		loop {
			while self.playback.as_ref().is_some_and(Playback::waiting) {
				pump_keyboard(cx);
				pump_mouse(cx);
			}
			if cx.es.key_swallowed == 0 {
				break;
			}
			if self.frame() & 0xff == 0 {
				break;
			}
		}
		civ3_window::input::show_cursor(true);
		0
	}

	/// The playback's next frame shown: whether another follows.
	pub fn frame(&mut self) -> u32 {
		let playback = self.playback.as_mut().expect("a movie plays");
		u32::from(playback.frame())
	}
}

impl Default for MoviePlayer {
	fn default() -> Self {
		Self::new()
	}
}
