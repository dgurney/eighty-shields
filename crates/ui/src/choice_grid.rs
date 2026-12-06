//! The grid of pictures to choose from, its own control or the popup's
//! (which supplies its shared form and list part).
//!
//! The state is a `ChoiceControl`, as the check box's
//! (`crate::check_box`): its form and list part are the window that holds
//! it.

use civ3_base::Fields;
use civ3_engine::regions::{RegionMap, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::PictureList;

use crate::engine::form::Form;
use crate::list_box::ListBoxBase;
use crate::windows::{Class, ClassId, WindowClass, Windows, not_derived};

/// The grid's picture drawing hook (sprite, form, id, x, y), which nothing
/// sets (the popup copies its null words in): no hook can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ChoiceGridDraw {}
civ3_base::pointer_layout!(ChoiceGridDraw);

/// The grid's selection and press handlers (the picture's id), which
/// nothing sets: no handler can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ChoiceGridPress {}
civ3_base::pointer_layout!(ChoiceGridPress);

/// `civ3::ChoiceGridState`: the grid's own part, its fields after the
/// original's vbptr and before its two vtordisps.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0xdc)]
pub struct ChoiceGridState {
	/// 0x04, whether the selected picture is framed
	#[layout(offset = 0x04)]
	pub selected_frame: u32,
	pub frame_color: u32,
	pub pad0: [u8; 4],
	#[hash(skip)]
	pub regions: RegionMap,
	pub scale_num: i32,
	pub scale_den: i32,
	#[hash(skip)]
	pub pictures: PictureList,
	pub cell_width: i32,
	pub cell_height: i32,
	pub caption_width: i32,
	pub line_height: i32,
	/// (sprite, form, item_id, x, y)
	#[hash(skip)]
	pub draw_picture: Option<ChoiceGridDraw>,
	#[hash(skip)]
	pub select_picture: Option<ChoiceGridPress>,
	#[hash(skip)]
	pub press_handlers: [Option<ChoiceGridPress>; 7],
}

impl ChoiceGridState {
	/// The state of the window that holds one: a choice grid's own, or the
	/// popup's choices' shared one.
	#[track_caller]
	pub fn of(windows: &Windows, id: WindowId) -> &ChoiceGridState {
		match &windows[id].class {
			Class::ChoiceGrid(part) => &part.state,
			Class::PopupChoices(choices) => &choices.grid_storage,
			class => not_derived(class.id(), "ChoiceGridState"),
		}
	}

	#[track_caller]
	pub fn of_mut(windows: &mut Windows, id: WindowId) -> &mut ChoiceGridState {
		match &mut windows[id].class {
			Class::ChoiceGrid(part) => &mut part.state,
			Class::PopupChoices(choices) => &mut choices.grid_storage,
			class => not_derived(class.id(), "ChoiceGridState"),
		}
	}
}

/// `civ3::ChoiceGrid` (vtable choice_grid_form_vtable, 0x00671730; its
/// surface's choice_grid_surface_vtable, 0x0067171c; its list part's
/// choice_grid_part_vtable, 0x00671710).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ChoiceGrid {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	#[hash(skip)]
	pub part: ListBoxBase,
	/// 0x670
	pub state: ChoiceGridState,
}

impl WindowClass for ChoiceGrid {
	const CLASS: ClassId = ClassId::ChoiceGrid;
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
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(ChoiceGridState, "selected_frame"), 0x04);
		assert_eq!(original_offset!(ChoiceGridState, "regions"), 0x10);
		assert_eq!(original_offset!(ChoiceGridState, "scale_num"), 0x70);
		assert_eq!(original_offset!(ChoiceGrid, "state"), 0x670);
	}
}
