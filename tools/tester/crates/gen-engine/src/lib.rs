//! The overrides suite's drawing and the engine's windows, fonts, sound, movies, menus and text.
//!
//! What this crate shares with the controls' above it:
//! - engine_regions holds what these modules need of engine_controls;
//! - common::module and common::kind are how a module of the interface joins its one order of
//!   kinds and its guests, and common::hold_allocations what the interface's values do first;
//! - the kinds that need that crate's makers are its to register: engine_surface_text::run_lists
//!   takes engine_picker's picker for drawing-run-lists, and engine_leftovers::grid_value
//!   engine_control_parts' control-grid for control-grid-input and its neighbours.

pub mod common;
pub mod drawing;
pub mod engine_audio;
pub mod engine_audio_policy;
pub mod engine_drawing_helpers;
pub mod engine_fonts;
pub mod engine_leftovers;
pub mod engine_legacy;
pub mod engine_lines;
pub mod engine_menus;
pub mod engine_movies;
pub mod engine_regions;
pub mod engine_surface_text;
pub mod engine_text;
pub mod engine_window_create;
pub mod engine_window_drawing;
pub mod engine_window_parts;
pub mod engine_window_pointer;
pub mod engine_windows;
pub mod exit_inputs;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![
        drawing::module(),
        engine_drawing_helpers::module(),
        engine_fonts::module(),
        engine_lines::module(),
        engine_movies::module(),
        engine_surface_text::module(),
        engine_audio::module(),
        engine_audio_policy::module(),
        engine_windows::module(),
        engine_window_parts::module(),
        engine_window_drawing::module(),
        engine_window_pointer::module(),
        engine_window_create::module(),
        engine_text::module(),
        engine_menus::module(),
        engine_legacy::module(),
        engine_leftovers::module(),
    ]
}
