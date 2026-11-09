//! The overrides suite's screens: the interface's objects, the advisors, the city and diplomacy
//! screens, the front end, the map's view and the file browser.

pub mod advisor_espionage;
pub mod advisor_foreign;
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
        advisor_espionage::module(),
        advisor_foreign::module(),
        diplomacy_screen::module(),
        front_end::module(),
        file_browser::module(),
    ]
}
