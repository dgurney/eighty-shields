//! The inputs of what the game's exit runs, the C runtime's atexit table (doexit, 0x0064a130)
//! and what its entries call, of which real games reach values that the golden master's
//! sessions don't give them: they all end through WinMain's own end, after engine_shutdown has
//! released jgl and sound_shutdown the sound, but the process ends otherwise too
//! (crates/gen-core/src/reached.rs takes these through `reached_args`).

use civ3_gen_core::registry::ReachedArg;

/// jgl still loaded as the atexit table runs.
pub const JGL_WHY: &str = "the C runtime's exit runs the atexit table (doexit, 0x0064a130) with jgl still loaded where WinMain returns without engine_shutdown, after engine_start's steps past jgl's load (0x0056c31a; civ3/engine/engine_start.cpp) or jgl's display mode (0x0056c3f9, 0x0056c423, 0x0056c43a) fail, and where a failed allocation ends a game in play with exit(3) (arena_alloc's growth, 0x005f7b1b, and arena_new, 0x00601847; civ3/engine/memory.cpp)";

/// A game in play as the atexit table runs.
pub const PLAY_WHY: &str = "the C runtime's exit runs the atexit table (doexit, 0x0064a130) during play where a failed allocation ends the game with exit(3) (arena_alloc's growth, 0x005f7b1b, and arena_new, 0x00601847; civ3/engine/memory.cpp): the sound open, the labels loaded and the preferences' reader at its line, as play leaves them";

/// The atexit table's entries whose tests give jgl, and what only they call: the fonts' (the static
/// font's, 0x0062b620; the table's, 0x0054c88a, whose release deletes its array with
/// font_delete, 0x0062bd4c, which destroys each with font_destruct, 0x0062bcf4), the lines'
/// static object's (0x00537de0), the palettes' and the sprite's (0x005fbe60, 0x005fbea0,
/// 0x005fbee0, whose destructor destroys the list with palette_list_destruct at 0x005fbf09;
/// 0x005fc3e0), the debug window's (0x00633720, whose destructor resets it, 0x00633e45) and the
/// preferences' (0x00587a3a).
const JGL: &[&str] = &[
    "font_global_destruct",
    "font_table_static_destroy",
    "font_delete",
    "font_destruct",
    "opengl_destruct",
    "palette_primary_destruct",
    "palette_secondary_destruct",
    "palette_list_global_destruct",
    "palette_list_destruct",
    "sprite_global_destruct",
    "debug_window_destroy",
    "debug_window_destruct",
    "debug_window_reset",
    "preferences_destruct",
];

/// The inputs of a game in play that the entries read: the sound's state, of the static sounds'
/// destructors (the waves', 0x00535b60 to 0x00535d10 and 0x0054c870, and their deletes through
/// the wave's vtable, 0x00670ca8; the wave manager's channels, 0x005f8ed3; the input device's,
/// 0x005f9c45) and the preferences' (0x00587a3a), with its labels and reader.
const PLAY: &[(&str, &str)] = &[
    ("sound_wave_delete", "g:sound_initialized"),
    ("sound_wave_destroy", "g:sound_initialized"),
    ("sound_channel_destroy", "g:sound_initialized"),
    ("sound_input_manager_destroy", "g:sound_initialized"),
    ("preferences_destruct", "g:sound_initialized"),
    ("preferences_destruct", "g:text_labels"),
    ("preferences_destruct", "g:text_reader+0x214"),
];

fn live(v: i64) -> bool {
    v != 0
}

pub fn reached_args() -> Vec<ReachedArg> {
    let mut out: Vec<ReachedArg> = JGL.iter().map(|function| ReachedArg { function, input: "g:jgl", test: live, why: JGL_WHY }).collect();
    out.extend(PLAY.iter().map(|(function, input)| ReachedArg { function, input, test: live, why: PLAY_WHY }));
    out
}
