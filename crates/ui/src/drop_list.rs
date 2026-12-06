//! The drop list, a picker's list box, which tells its picker of a
//! choice.

use civ3_base::Fields;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::list_box::ListBox;
use crate::picker::PickerRef;
use crate::windows::{ClassId, WindowClass, Windows};

/// `civ3::DropList` (vtables drop_list_vtable, 0x00672138, and its form's
/// drop_list_form_vtable, 0x00671fc8, surface's drop_list_surface_vtable,
/// 0x00671fb4, and list part's drop_list_part_vtable, 0x00671fa8). Its
/// picker is at the list box's part's end (+0x60 in the original, with its
/// virtual bases at +0x68 and +0x5e0, as its destructor 0x00621fb0 has
/// them), 0x6dc bytes in all.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct DropList {
	#[hash(skip)]
	pub list_box: ListBox,
	/// 0x6d8, the picker told of a choice
	#[hash(skip)]
	pub picker: Option<PickerRef>,
}

impl DropList {
	pub const size: u32 = 0x6dc;
}

impl WindowClass for DropList {
	const CLASS: ClassId = ClassId::DropList;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			list_box: ListBox::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.list_box.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.list_box.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(DropList::LAYOUT.size, DropList::size);
	}
}
