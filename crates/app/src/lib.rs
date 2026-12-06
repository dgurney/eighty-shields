//! The application: the launcher (`main`), which finds the install and starts
//! the platform; the game's process and its static objects (`game_start`);
//! and WinMain (`game::win_main`), which starts the engine and runs the game.
//! The application owns the game's three states and lends them to everything
//! it calls as one context (`civ3_ui::state::UiCx`), which is the platform's
//! `civ3_window::Game` and jgl's `EventSink`.
#![forbid(unsafe_code)]
// `main` is the launcher's module, not a binary's root.
#![allow(special_module_name)]
// Names keep the original symbols' spelling.
#![allow(non_camel_case_types, non_upper_case_globals)]

pub mod game;
pub mod game_start;
pub mod main;

pub use main::run;
