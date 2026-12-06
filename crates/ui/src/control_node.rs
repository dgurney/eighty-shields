//! The nodes of a window's circular list of controls (`Window::controls`),
//! which live in the interface's arena of them
//! (`InterfaceState::control_nodes`) whether the original allocates them
//! from the heap or from the list's memory arena.

use civ3_base::{Fields, Handle};
use civ3_engine::regions::WindowId;

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ControlNode {
	pub pad0: [u8; 4],
	/// 0x04
	#[hash(skip)]
	pub control: Option<WindowId>,
	/// 0x08, a block of four bytes made with the node, which only says
	/// that the node was made
	#[hash(skip)]
	pub allocation: Option<Box<[u8; 4]>>,
	/// 0x0c
	#[hash(skip)]
	pub next: Option<ControlNodeRef>,
	/// 0x10
	#[hash(skip)]
	pub previous: Option<ControlNodeRef>,
	/// 0x14
	pub pad1: [u8; 8],
}
pub type ControlNodeRef = Handle<ControlNode>;

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layout() {
		assert_eq!(original_offset!(ControlNode, "control"), 0x04);
		assert_eq!(original_offset!(ControlNode, "allocation"), 0x08);
		assert_eq!(original_offset!(ControlNode, "next"), 0x0c);
		assert_eq!(original_offset!(ControlNode, "previous"), 0x10);
		assert_eq!(ControlNode::LAYOUT.size, 0x1c);
		assert_eq!(
			original_offset!(crate::engine::form::ControlList, "first")
				+ crate::engine::form::ControlList::node_next,
			0x10
		);
	}
}
