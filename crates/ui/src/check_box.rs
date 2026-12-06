//! The check box (constructor 0x0061de30), whose list part's `selected`
//! holds its checked rows as a bitmask.
//!
//! The state is a `ChoiceControl`: the original's third base, the part of
//! the control of its own (a vbptr at 0, its fields, then a vtordisp before
//! each of its two virtual bases). Its form and list part are always the
//! window that holds it (the check box itself, or the popup's choices,
//! which pass themselves for both), so its functions take that window.

use civ3_base::Fields;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::list_box::ListBoxBase;
use crate::windows::{Class, ClassId, WindowClass, Windows, not_derived};

/// A check box's callback of its change (0x08, the checked rows' mask),
/// which nothing sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CheckBoxChange {}
civ3_base::pointer_layout!(CheckBoxChange);

/// A check box's callback of its choice (0x0c, the checked rows' mask), by
/// its original function: the popups' answer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CheckBoxChoose {
	popup_answer_checked,
}
civ3_base::pointer_layout!(CheckBoxChoose);

/// `civ3::CheckBoxState`: the check box's own part (0x24 bytes in the
/// original's layout).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x24)]
pub struct CheckBoxState {
	/// 0x04
	#[layout(offset = 0x04)]
	pub cursor_row: i32,
	/// 0x08, given the checked rows' mask
	#[hash(skip)]
	pub on_change: Option<CheckBoxChange>,
	/// 0x0c, given the checked rows' mask
	#[hash(skip)]
	pub on_choose: Option<CheckBoxChoose>,
	/// 0x10, unchecked, hovered, checked
	#[hash(skip)]
	pub images: [Option<SpriteRef>; 3],
}

impl CheckBoxState {
	/// The state of the window that holds one: a check box's own, or the
	/// popup's choices' shared one.
	#[track_caller]
	pub fn of(windows: &Windows, id: WindowId) -> &CheckBoxState {
		match &windows[id].class {
			Class::CheckBox(part) => &part.state,
			Class::PopupChoices(choices) => &choices.check_box_storage,
			class => not_derived(class.id(), "CheckBoxState"),
		}
	}

	#[track_caller]
	pub fn of_mut(windows: &mut Windows, id: WindowId) -> &mut CheckBoxState {
		match &mut windows[id].class {
			Class::CheckBox(part) => &mut part.state,
			Class::PopupChoices(choices) => &mut choices.check_box_storage,
			class => not_derived(class.id(), "CheckBoxState"),
		}
	}
}

/// `civ3::CheckBox` (vtable check_box_vtable, 0x00671c70; its surface's
/// check_box_surface_vtable, 0x00671c58; its list part's
/// check_box_part_vtable, 0x00671c4c), 0x694 bytes.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CheckBox {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	#[hash(skip)]
	pub part: ListBoxBase,
	/// 0x670
	pub state: CheckBoxState,
}

impl CheckBox {
	pub const size: u32 = 0x694;
}

impl WindowClass for CheckBox {
	const CLASS: ClassId = ClassId::CheckBox;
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
		assert_eq!(original_offset!(CheckBoxState, "cursor_row"), 0x04);
		assert_eq!(original_offset!(CheckBoxState, "on_change"), 0x08);
		assert_eq!(original_offset!(CheckBoxState, "on_choose"), 0x0c);
		assert_eq!(original_offset!(CheckBoxState, "images"), 0x10);
		assert_eq!(original_offset!(CheckBox, "part"), 0x574);
		assert_eq!(original_offset!(CheckBox, "state"), 0x670);
		// The preferences screen's boxes lie 0x694 apart.
		assert_eq!(CheckBox::LAYOUT.size, CheckBox::size);
	}
}
