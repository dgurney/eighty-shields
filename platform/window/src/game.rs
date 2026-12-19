use std::path::Path;

use civ3_net::Listener;

use crate::queue::{Callback, Event};

// The state hash by value (the `hash` step's): its value, and how many
// pointers it could only hash as not null.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ValueHash {
	pub hash: u64,
	pub elsewhere: u64,
}

// What the debug overlay shows of the game.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct OverlayInfo {
	pub turn: i32,
	pub debug_bits: u32,
}

// A rectangle of the map's tile coordinates: x from `x` up to but not
// including `x + width`, and y likewise.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Area {
	pub x: i32,
	pub y: i32,
	pub width: i32,
	pub height: i32,
}

impl Area {
	pub fn contains(&self, x: i32, y: i32) -> bool {
		x >= self.x
			&& y >= self.y
			&& i64::from(x) < i64::from(self.x) + i64::from(self.width)
			&& i64::from(y) < i64::from(self.y) + i64::from(self.height)
	}
}

// What an agent asks of the game's state (the MCP server's queries), which
// the game answers as text.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Query {
	// The game, its players and the windows shown.
	Overview,
	// The units of one player or of all, in an area of the map or all of it.
	Units {
		player: Option<i32>,
		area: Option<Area>,
	},
	// The cities of one player or of all.
	Cities {
		player: Option<i32>,
	},
	// The map's tiles in an area.
	Tiles(Area),
}

// The game as the window's pump reaches it. Every call that takes in the
// host's events takes the game, whose state it passes on: the window's
// handler (jgl's window procedure, which gets the size and activation at
// once, as the original's sent messages were, and the queue's other events
// from dispatch), its close handler, its queued timers' ticks, the network
// session's listener, and what a scripted session, the repeat check and the
// debug overlay read of its state.
pub trait Game {
	// The window's handler.
	fn window_event(&mut self, event: &Event);

	// Refresh the phone controls where pumping can safely read game state.
	fn phone_frame(&mut self, _device: crate::phone::Device) {}

	// Whether the game handles the window's close button (or Alt+F4): without
	// a handler a close shuts the window, or ends the process where the host
	// closes it.
	fn has_close_handler(&self) -> bool {
		false
	}

	// A close: true where the game handled or ignored it, false to end the
	// process at once.
	fn close(&mut self) -> bool {
		false
	}

	// A queued timer's tick (start_queued_timer's `timer`).
	fn timer(&mut self, id: u32, timer: Callback);

	// The network session's listener, which the pump's dispatch delivers to
	// once the session is started.
	fn network(&mut self) -> Option<&mut dyn Listener> {
		None
	}

	// The state hash by value, writing each value's path and value to the file
	// at `dump` where given; none where the game has none.
	fn value_hash(&mut self, _dump: Option<&Path>) -> Option<ValueHash> {
		None
	}

	// In deterministic mode, frame_wait checks that a round real time would
	// drop changed nothing: a hash of the game's state, which counts the bytes
	// it hashed into `hashed_bytes`: the game hashes its owner states.
	fn state_hash(&mut self, hashed_bytes: &mut u64) -> u64;

	// What the debug overlay shows, and its one write: the game's own debug
	// mode (bits 4 and 8, as the game's toggle sets them), which it asks for
	// outside deterministic mode only.
	fn overlay_info(&mut self) -> Option<OverlayInfo> {
		None
	}
	fn set_debug_mode(&mut self, _on: bool) {}

	// An agent's query, read from the pump where the game's own redraws read
	// its state: the answer as text, or why there is none. It reads and
	// never writes.
	fn query(&mut self, _query: &Query) -> Result<String, String> {
		Err(String::from("the game is not running"))
	}
}
