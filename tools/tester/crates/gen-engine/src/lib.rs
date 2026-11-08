//! The overrides suite's drawing and the engine's windows: drawing, engine_audio,
//! engine_audio_policy, engine_fonts, engine_lines, engine_movies, engine_surface_text,
//! engine_text, engine_windows, engine_window_parts, engine_window_drawing,
//! engine_window_pointer, engine_window_create, engine_menus, engine_leftovers, engine_legacy
//! and engine_drawing_helpers. crates/gen-core/PORTING.md says what a module crate gives core.
//!
//! engine_regions holds what these need of engine_controls, whose crate sits above this one.

pub mod common;
pub mod drawing;
pub mod engine_audio;
pub mod engine_audio_policy;
pub mod engine_drawing_helpers;
pub mod engine_fonts;
pub mod engine_lines;
pub mod engine_movies;
pub mod engine_surface_text;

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
    ]
}
