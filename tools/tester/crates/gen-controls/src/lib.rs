//! To port here: engine_check_box, engine_check_box_form, engine_choice_draw,
//! engine_drop_list, engine_edit_field, engine_edit_field_input, engine_list_box,
//! engine_list_box_draw, engine_picker, engine_picker_shown, engine_text_field_group,
//! engine_text_fields. crates/gen-core/PORTING.md says what a module crate gives core.

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    Vec::new()
}
