//! The overrides suite's engine controls: region maps, buttons, scroll bars, check boxes and radio
//! lists, drop lists, edit fields, list boxes, pickers, and the text reader's fields.
//!
//! What gen-ui above takes from here: ui_parts holds what these modules share with it (the list
//! box, font and choices' layout), and ui_parts::begin is what its kinds' makers call first, as
//! a font's jgl font depends on the kind's guests.

pub mod engine_check_box;
pub mod engine_check_box_form;
pub mod engine_choice_draw;
pub mod engine_control_parts;
pub mod engine_controls;
pub mod engine_drop_list;
pub mod engine_edit_field;
pub mod engine_edit_field_input;
pub mod engine_list_box;
pub mod engine_list_box_draw;
pub mod engine_list_controls;
pub mod engine_picker;
pub mod engine_picker_shown;
pub mod engine_text_field_group;
pub mod engine_text_fields;
pub mod ui_parts;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![
        engine_controls::module(),
        engine_control_parts::module(),
        engine_control_parts::grid_input_module(),
        engine_control_parts::popup_dispatch_module(),
        engine_control_parts::run_lists_module(),
        engine_check_box::module(),
        engine_check_box_form::module(),
        engine_choice_draw::module(),
        engine_drop_list::module(),
        engine_edit_field::module(),
        engine_edit_field_input::module(),
        engine_list_box::module(),
        engine_list_box_draw::module(),
        engine_list_controls::module(),
        engine_picker::module(),
        engine_picker_shown::module(),
        engine_text_fields::module(),
        engine_text_field_group::module(),
    ]
}
