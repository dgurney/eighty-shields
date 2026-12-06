//! The debug overlay, where the build has it.

use crate::game::Game;
use crate::geometry::Rect;

#[cfg(feature = "debug-overlay")]
pub use civ3_overlay::{shutdown, visible, wants_frame};

#[cfg(not(feature = "debug-overlay"))]
pub fn shutdown() {}
#[cfg(not(feature = "debug-overlay"))]
pub fn visible() -> bool {
	false
}
#[cfg(not(feature = "debug-overlay"))]
pub fn wants_frame() -> bool {
	false
}

#[cfg(feature = "debug-overlay")]
pub fn build(damage: Option<Rect>) -> bool {
	civ3_overlay::build(damage.map(|rect| civ3_overlay::Damage {
		x: rect.left,
		y: rect.top,
		w: rect.width(),
		h: rect.height(),
	}))
}

#[cfg(not(feature = "debug-overlay"))]
pub fn build(_: Option<Rect>) -> bool {
	false
}

// What the overlay reads of the window, registered before a presenter starts
// it.
#[cfg(feature = "debug-overlay")]
pub fn register_display() {
	use civ3_overlay::host::{Display, DisplayFacts, set_display};
	set_display(Display {
		window_point: crate::display::screen_to_window,
		facts: || {
			let mode = crate::display::mode();
			let config = civ3_io::config::current();
			DisplayFacts {
				game_w: mode.width,
				game_h: mode.height,
				keep_aspect: config.keep_aspect,
				integer_scale: config.integer_scale,
			}
		},
	});
}

// While the overlay shows, the pump gives it the game's view and the game
// the overlay's request for its debug mode.
#[cfg(feature = "debug-overlay")]
pub fn refresh(game: &mut dyn Game) {
	if !visible() {
		return;
	}
	civ3_overlay::host::offer_game(game.overlay_info().map(|info| (info.turn, info.debug_bits)));
	if let Some(on) = civ3_overlay::host::take_debug_request() {
		game.set_debug_mode(on);
	}
}

#[cfg(not(feature = "debug-overlay"))]
pub fn refresh(_: &mut dyn Game) {}
