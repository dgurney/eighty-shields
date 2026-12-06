//! The fields and labels of a group of edit controls. The list part holds
//! the text drawn before the fields in the form.

use civ3_base::Fields;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::list_box::ListBoxBase;
use crate::windows::{Class, ClassId, WindowClass, Windows};

/// `civ3::TextFieldGroupState`, a `ChoiceControl`: the third base of its
/// control, laid out as the original's: its pointer to its virtual bases
/// at 0, its fields from 4, and the two displacements of those bases after
/// them. The form and the list part it uses are those of the window that
/// holds it (its own, or the popup's shared pair).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x90)]
pub struct TextFieldGroupState {
	/// 0x04, its fields, of the heap
	#[layout(offset = 0x04)]
	#[hash(skip)]
	pub fields: [Option<WindowId>; 10],
	/// 0x2c, their labels, copies of the heap
	#[hash(skip)]
	pub labels: [Option<Vec<u8>>; 10],
	/// 0x54, their lengths
	pub limits: [u32; 10],
	/// 0x7c
	pub widest_name: i32,
	/// 0x80
	pub widest_label: i32,
	/// 0x84
	pub unknown_84: u32,
}

impl TextFieldGroupState {
	pub const count: u32 = 10;

	/// The state of the window `id`, which holds one: a text field group's,
	/// or the popups' choices'.
	#[track_caller]
	pub fn of(windows: &Windows, id: WindowId) -> &Self {
		match &windows[id].class {
			Class::TextFieldGroup(group) => &group.state,
			Class::PopupChoices(choices) => &choices.text_fields_storage,
			class => crate::windows::not_derived(class.id(), "TextFieldGroupState"),
		}
	}

	#[track_caller]
	pub fn of_mut(windows: &mut Windows, id: WindowId) -> &mut Self {
		match &mut windows[id].class {
			Class::TextFieldGroup(group) => &mut group.state,
			Class::PopupChoices(choices) => &mut choices.text_fields_storage,
			class => crate::windows::not_derived(class.id(), "TextFieldGroupState"),
		}
	}
}

/// `civ3::TextFieldGroup` (constructor 0x0061f4a0; vtables
/// text_field_group_form_vtable, 0x00671e10, its surface's,
/// text_field_group_surface_vtable, 0x00671dfc, and its part's,
/// text_field_group_part_vtable, 0x00671df0): its form, its list part and
/// its state.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct TextFieldGroup {
	#[hash(skip)]
	pub form: Form,
	pub part: ListBoxBase,
	pub state: TextFieldGroupState,
}

impl WindowClass for TextFieldGroup {
	const CLASS: ClassId = ClassId::TextFieldGroup;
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

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(TextFieldGroupState, "labels"), 0x2c);
		assert_eq!(original_offset!(TextFieldGroupState, "unknown_84"), 0x84);
		assert_eq!(TextFieldGroupState::LAYOUT.size, 0x90);
		assert_eq!(original_offset!(TextFieldGroup, "state"), 0x670);
	}
}
