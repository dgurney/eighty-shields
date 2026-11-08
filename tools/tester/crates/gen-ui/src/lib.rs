//! The overrides suite's screens: ui, advisors, city_screen, diplomacy_screen, front_end,
//! map_view and file_browser. crates/gen-core/PORTING.md says what a module crate gives core.
//!
//! city_parts holds what those screens take of city_turn, whose crate has no port of it yet.

mod city_parts;

pub mod advisors;
pub mod city_screen;
pub mod diplomacy_screen;
pub mod file_browser;
pub mod front_end;
pub mod map_view;
pub mod ui;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![
        ui::module(),
        map_view::module(),
        city_screen::module(),
        advisors::module(),
        diplomacy_screen::module(),
        front_end::module(),
        file_browser::module(),
    ]
}
