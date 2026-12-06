//! The debug overlay (egui): windows over the presented game, toggled with
//! the key left of 1 (` on US keyboards, § on Nordic ones), for looking at
//! the presenter, the game's debug mode, and the log while it runs.
//!
//! It lives in the presentation: the presenters draw it after the game's
//! screen, on the game's thread. It reads; the one thing it writes is the
//! game's own debug mode, and not in deterministic mode. It takes input only
//! from the host's devices, never the script's, and in deterministic mode
//! keeps all of the host's input while it is open, so that a scripted session
//! plays the same game with it open or not. Screenshots read the game's
//! screen, so they never show it.
// Unit tests leave out the modules on SDL, which the rest serves.
#![cfg_attr(test, allow(dead_code))]

pub mod host;
mod input;
mod model;
#[cfg(not(test))]
mod overlay;
#[cfg(not(test))]
mod render;
#[cfg(not(test))]
mod sdl_input;
#[cfg(not(test))]
mod ui;

#[cfg(not(test))]
pub use overlay::{
	Damage, Presenter, build, handle_event, init_gpu, init_renderer, prepare_gpu, render_gpu,
	render_renderer, shutdown, visible, wants_frame,
};
