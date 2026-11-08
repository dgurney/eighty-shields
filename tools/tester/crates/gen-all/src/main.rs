//! The generators with all the module crates: civ3-gen's command line, with the overrides
//! suite. Nothing here depends on the crates' order: core names the order of what they do.

use civ3_gen_core::registry::Module;

fn modules() -> Vec<Module> {
    [
        civ3_gen_rules::modules(),
        civ3_gen_maps::modules(),
        civ3_gen_files::modules(),
        civ3_gen_dedicated::modules(),
        civ3_gen_units::modules(),
        civ3_gen_cities::modules(),
        civ3_gen_moves::modules(),
        civ3_gen_engine::modules(),
        civ3_gen_controls::modules(),
        civ3_gen_ui::modules(),
    ]
    .into_iter()
    .flatten()
    .collect()
}

fn main() {
    civ3_gen_core::suite::main(modules());
}
