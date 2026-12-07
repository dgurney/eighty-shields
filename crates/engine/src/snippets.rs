//! The text substitution records that the popups and the drawing code
//! share. Their functions are `graphics::snippets`'s; a snippet's
//! processing is the interface's.

use civ3_base::{Fields, FixedString, Handle};

pub use crate::graphics::snippets::{
	append_newline, text_first_digit, text_param_int, text_param_link, text_param_list,
	text_param_string, text_params_restore, text_params_save,
};

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SnippetLink {
	pub text: FixedString<0x104>,
	pub target: i32,
}

/// The interface's drop-down pickers and context menus, which the engine
/// cannot name, by their handles in the interface's arenas.
pub enum PickerObject {}
pub type SnippetPicker = Handle<PickerObject>;
pub enum ContextMenuObject {}
pub type ContextMenuId = Handle<ContextMenuObject>;

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct SnippetChoice {
	#[hash(skip)]
	pub menu: Option<ContextMenuId>,
	pub id: i32,
}

#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct SnippetList {
	#[hash(skip)]
	pub picker: Option<SnippetPicker>,
	pub target: i32,
}

pub mod snippet_state {
	pub const TEXT_COUNT: u32 = 10;
	pub const TEXT_SIZE: u32 = 0x1000;
	pub const NUMBER_COUNT: u32 = 20;
}
