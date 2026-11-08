//! To port here: drawing, engine_audio, engine_audio_policy, engine_fonts, engine_lines,
//! engine_movies, engine_surface_text, engine_text, engine_controls, engine_control_parts,
//! engine_list_controls, engine_windows, engine_window_parts, engine_window_drawing,
//! engine_window_pointer, engine_window_create, engine_menus, engine_leftovers,
//! engine_legacy, engine_drawing_extras, engine_drawing_helpers. crates/gen-core/PORTING.md
//! says what a module crate gives core.

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    Vec::new()
}
