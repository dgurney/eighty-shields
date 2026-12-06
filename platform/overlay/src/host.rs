//! What the overlay reads of its host: the display's facts from the window,
//! which registers them as it starts the overlay, and the game's view, what
//! the window's pump last offered of the game, which also takes the
//! overlay's requests for the game's debug mode.

use std::sync::{Mutex, OnceLock};

// The game's resolution and how it is fitted to the window.
#[derive(Clone, Copy, Debug, Default)]
pub struct DisplayFacts {
	pub game_w: u32,
	pub game_h: u32,
	pub keep_aspect: bool,
	pub integer_scale: bool,
}

// What the overlay shows of the game.
#[derive(Clone, Copy, Debug, Default)]
pub struct Probe {
	pub available: bool,
	pub can_set_debug: bool,
	pub turn: i32,
	pub debug_bits: u32,
}

// The window's part: its mapping of screen coordinates to its pixels, and
// the display's facts.
pub struct Display {
	pub window_point: fn(i32, i32) -> (f32, f32),
	pub facts: fn() -> DisplayFacts,
}

static DISPLAY: OnceLock<Display> = OnceLock::new();
static OFFERED: Mutex<Probe> = Mutex::new(Probe {
	available: false,
	can_set_debug: false,
	turn: 0,
	debug_bits: 0,
});
static REQUESTED: Mutex<Option<bool>> = Mutex::new(None);

pub fn set_display(display: Display) {
	let _ = DISPLAY.set(display);
}

// What the pump read of the game (turn, debug bits), none without a view.
pub fn offer_game(view: Option<(i32, u32)>) {
	*OFFERED.lock().unwrap() = view.map_or_else(Probe::default, |(turn, debug_bits)| Probe {
		available: true,
		can_set_debug: true,
		turn,
		debug_bits,
	});
}

// The debug mode the overlay asked for since the pump last looked.
pub fn take_debug_request() -> Option<bool> {
	REQUESTED.lock().unwrap().take()
}

pub(crate) fn window_point(x: i32, y: i32) -> (f32, f32) {
	DISPLAY
		.get()
		.map_or((x as f32, y as f32), |display| (display.window_point)(x, y))
}

pub(crate) fn display_facts() -> DisplayFacts {
	DISPLAY
		.get()
		.map_or_else(DisplayFacts::default, |display| (display.facts)())
}

pub(crate) fn game_probe() -> Probe {
	*OFFERED.lock().unwrap()
}

pub(crate) fn set_debug_mode(on: bool) {
	*REQUESTED.lock().unwrap() = Some(on);
}
