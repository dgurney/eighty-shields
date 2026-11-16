//! The overrides suite's worlds of jgl.dll's objects, for the tests of its hand-written
//! functions (jgl/overrides.toml, and the test-only ones of tools/tester/overrides/jgl/),
//! which run in jgl's image in the tester (harness::JGL, image_place): a kind of each object
//! the functions take, made as jgl's own code leaves it, each module's comment saying how
//! the game makes it.
//!
//! - palette.rs: the palette object (`jgl-palette`) and the GDI palette global
//!   (`jgl-gdi-palette`).
//! - graphsy.rs: the library object (`jgl-graphsy`), its window, its procedure's messages, the
//!   display's modes, Present's screen, the exe's event sink and palette holders, the measuring
//!   context; win32.rs: the Win32 functions they call and the exe's methods they call through
//!   vtables, which the tester's platform (tools/tester/platform/jgl_*.cpp) calls as the
//!   originals do.
//! - font.rs: the font object (`jgl-font`) and what its slots are given.
//!
//! An object whose methods the code under test calls through its vtable takes copies of
//! them (registry::CopyRule, by their names in jgl/overrides.toml), and a global of jgl's
//! data is named in its [globals] and set by an override's `globals`, as the exe's are.

pub mod font;
pub mod graphsy;
pub mod palette;
pub mod win32;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![palette::module(), graphsy::module(), font::module()]
}
