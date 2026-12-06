//! The radio list (constructor 0x0061c7e0), rows of which the player picks
//! one, each with a picture of whether it is the one: the popups' choices
//! of kind 16. Laid out as the check box (`crate::check_box`): the form it
//! is drawn in and its list's part, whose rows are a name list, and its own
//! part, whose form and list part are the window that holds it.

use civ3_base::Fields;
use civ3_base::literals::Text;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::list_box::ListBoxBase;
use crate::windows::{Class, ClassId, WindowClass, Windows, not_derived};

/// A radio list's callback of its chosen row's index (0x10), which nothing
/// sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RadioListRow {}
civ3_base::pointer_layout!(RadioListRow);

/// A radio list's callback of its chosen row's id (0x14), by its original
/// function: the popups' answer, and the era splash's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RadioListChoice {
	popup_answer_choice,
	era_splash_answer,
}
civ3_base::pointer_layout!(RadioListChoice);

/// `civ3::RadioListState`: the radio list's own part, after the original's
/// vbptr and before its two vtordisps.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x2c)]
pub struct RadioListState {
	/// 0x04, radio_list_defaults' first three words: a row not chosen, the
	/// chosen row and the row under the mouse
	#[layout(offset = 0x04)]
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
	/// 0x10, cdecl, called with the chosen row's index, or null
	#[hash(skip)]
	pub on_row: Option<RadioListRow>,
	/// 0x14, cdecl, called with the chosen row's id, or null
	#[hash(skip)]
	pub on_choice: Option<RadioListChoice>,
	/// 0x18, the text colours of the row under the mouse and of the chosen
	/// row: the list part's first colour, from the constructor
	pub hover_color: i32,
	/// 0x1c
	pub chosen_color: i32,
	/// 0x20, the mouse's moving onto a row's, radio_list_defaults' fourth
	/// word
	#[hash(skip)]
	pub sound: Option<Text>,
}

impl RadioListState {
	/// The state of the window that holds one: a radio list's own, or the
	/// popup's choices' shared one.
	#[track_caller]
	pub fn of(windows: &Windows, id: WindowId) -> &RadioListState {
		match &windows[id].class {
			Class::RadioList(part) => &part.state,
			Class::PopupChoices(choices) => &choices.radio_list_storage,
			class => not_derived(class.id(), "RadioListState"),
		}
	}

	#[track_caller]
	pub fn of_mut(windows: &mut Windows, id: WindowId) -> &mut RadioListState {
		match &mut windows[id].class {
			Class::RadioList(part) => &mut part.state,
			Class::PopupChoices(choices) => &mut choices.radio_list_storage,
			class => not_derived(class.id(), "RadioListState"),
		}
	}
}

/// `civ3::RadioList` (vtable radio_list_form_vtable, 0x00666778; its
/// surface's radio_list_surface_vtable, 0x00666764; its list part's
/// radio_list_part_vtable, 0x00666758).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct RadioList {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	#[hash(skip)]
	pub part: ListBoxBase,
	/// 0x670
	pub state: RadioListState,
}

impl WindowClass for RadioList {
	const CLASS: ClassId = ClassId::RadioList;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			part: ListBoxBase::zeroed(es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		self.part.dropped(es);
	}
}

/// The radio lists' defaults (radio_list_defaults, 0x007303f0): their
/// pictures and the sound of the mouse onto a row.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct RadioListDefaults {
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
	#[hash(skip)]
	pub sound: Option<Text>,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(RadioListState, "images"), 0x04);
		assert_eq!(original_offset!(RadioListState, "on_row"), 0x10);
		assert_eq!(original_offset!(RadioListState, "on_choice"), 0x14);
		assert_eq!(original_offset!(RadioListState, "hover_color"), 0x18);
		assert_eq!(original_offset!(RadioListState, "chosen_color"), 0x1c);
		assert_eq!(original_offset!(RadioListState, "sound"), 0x20);
		assert_eq!(RadioListDefaults::LAYOUT.size, 0x10);
	}
}
