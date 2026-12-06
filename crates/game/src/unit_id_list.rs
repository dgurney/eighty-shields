//! A list of unit ids (C3X's UnitIDList), 0x10 bytes, and its nodes, 0x10
//! bytes, which the list's add (UnitIdList::append) makes with operator new
//! and whose slot 0 deletes one: the main screen's units that cycle, and a
//! network game's attacks.

use civ3_base::{Fields, Handle, Vtable};

use crate::list_classes::NodeStore;

pub type UnitIdNodeRef = Handle<UnitIdNode>;

/// A node of the list, which keeps it (`UnitIdList::nodes`); the links are
/// handles into them.
#[derive(Clone, Copy, Debug, Default, Fields)]
#[save(none)]
pub struct UnitIdNode {
	pub vtable: Vtable,
	/// 0x04
	pub id: i32,
	/// 0x08
	#[hash(skip)]
	pub next: Option<UnitIdNodeRef>,
	/// 0x0c
	#[hash(skip)]
	pub prev: Option<UnitIdNodeRef>,
}

/// Its vtable's one slot, its scalar deleting destructor, is called by
/// nothing.
#[derive(Clone, Debug, Default, Fields)]
pub struct UnitIdList {
	pub vtable: Vtable,
	/// 0x04
	pub count: i32,
	/// 0x08
	#[hash(skip)]
	pub first: Option<UnitIdNodeRef>,
	/// 0x0c
	#[hash(skip)]
	pub last: Option<UnitIdNodeRef>,
	/// The list's nodes, which only it points to.
	#[hash(skip)]
	pub nodes: NodeStore<UnitIdNode>,
}
