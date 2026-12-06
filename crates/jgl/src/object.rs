//! The base of every jgl.dll object (vtable 0x1006821c) and the
//! doubly-linked ring tracking live instances (object_list, vtable
//! 0x10068218).

use civ3_base::{Fields, Handle, Vtable};

use crate::font::{FontHolderId, FontRef};
use crate::palette::{PaletteHolder, PaletteHolderId, PaletteRef};
use crate::sprite::{SpriteHolderId, SpriteRef};
use crate::state::JglState;
use crate::surface::{EngineSurface, EngineSurfaceId, SurfaceRef};

/// An object the list tracks: the base every jgl object has, whose vtable
/// alone (slot 0 the scalar deleting destructor) the base constructor and
/// destructor touch. Its fields from 0x04 on are its own class's, so each
/// class is its own struct and the base is the object's kind and handle.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ObjectRef {
	Surface(SurfaceRef),
	Sprite(SpriteRef),
	Palette(PaletteRef),
	Font(FontRef),
}
civ3_base::pointer_layout!(ObjectRef);

/// The exe's objects that hold jgl's, where jgl's destructors clear their
/// pointers to them: the holder each jgl object names, which the exe finds
/// by its identity, or none where it is gone. jgl reaches them where it
/// deletes objects that no caller resolved the holder of (graphsy's
/// Release, its delete slots).
pub trait Holders {
	fn engine_surface(&mut self, id: EngineSurfaceId) -> Option<&mut dyn EngineSurface>;
	fn palette_holder(&mut self, id: PaletteHolderId) -> Option<&mut dyn PaletteHolder>;
	/// The exe's font's +4, its jgl font.
	fn font_holder(&mut self, id: FontHolderId) -> Option<&mut Option<FontRef>>;
	/// Where the sprite's holder keeps it.
	fn sprite_holder(&mut self, id: SpriteHolderId) -> Option<&mut Option<SpriteRef>>;
}

/// A node of the list (0x14 bytes, from jgl's operator new).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ObjectNode {
	pub vtable: Vtable,
	#[hash(skip)]
	pub prev: Option<ObjectNodeRef>,
	#[hash(skip)]
	pub next: Option<ObjectNodeRef>,
	#[hash(skip)]
	pub object: Option<ObjectRef>,
	/// What the list's add is given, 0 from the base constructor, its only
	/// caller. Nothing reads it but the copies into the list's current_flag.
	pub flag: u8,
	pub pad_11: [u8; 3],
}
pub type ObjectNodeRef = Handle<ObjectNode>;

/// The list (0x1c bytes, a static of jgl's.data). Its first word is its
/// vtable (0x10068218), whose one slot is its scalar deleting destructor:
/// nothing calls it, so the static's constructor is omitted.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ObjectList {
	/// The static's vtable (0x10068218); the other fields' names give their
	/// original offsets.
	pub vtable: Vtable,
	/// The object of the node at the cursor and that node's flag: the add
	/// sets them to the new node's, and the base destructor to those of the
	/// node before the one it removes. Only object_list_delete_all reads the
	/// object; nothing reads the flag.
	#[hash(skip)]
	pub current: Option<ObjectRef>,
	pub current_flag: u8,
	pub pad_09: [u8; 3],
	pub count: i32,
	#[hash(skip)]
	pub head: Option<ObjectNodeRef>,
	/// The node last added, or before the one last removed.
	#[hash(skip)]
	pub cursor: Option<ObjectNodeRef>,
	/// Cleared by the list's destructors (0x10001440 and the exit's
	/// 0x10001290); nothing else writes or reads it.
	pub unknown_18: u32,
}

fn node(jgl: &mut JglState, node: ObjectNodeRef) -> &mut ObjectNode {
	jgl.object_nodes
		.get_mut(node)
		.expect("the ring's nodes are live")
}

fn link(node: Option<ObjectNodeRef>) -> ObjectNodeRef {
	node.expect("the ring's nodes are linked")
}

impl ObjectList {
	/// The list's add (0x100014b0): a new node of `object` at the ring's
	/// end, which becomes the cursor. Returns the node. The original takes
	/// the new node for there even where operator new gives none, and so
	/// would write through null; its debug heap gives none only when the
	/// process is out of memory.
	pub fn add(jgl: &mut JglState, object: ObjectRef, flag: u8) -> ObjectNodeRef {
		let added = jgl.object_nodes.insert(ObjectNode {
			vtable: civ3_base::jgl_vtable!(object_node_vtable),
			object: Some(object),
			flag,
			..ObjectNode::default()
		});
		if let Some(head) = jgl.object_list.head {
			let last = link(node(jgl, head).prev);
			let n = node(jgl, added);
			n.prev = Some(last);
			n.next = Some(head);
			node(jgl, head).prev = Some(added);
			node(jgl, last).next = Some(added);
		} else {
			jgl.object_list.head = Some(added);
			let n = node(jgl, added);
			n.prev = Some(added);
			n.next = Some(added);
		}
		let list = &mut jgl.object_list;
		list.cursor = Some(added);
		list.count += 1;
		list.current = Some(object);
		list.current_flag = flag;
		added
	}
}

/// The base's constructor and destructor, and its slot 0, which every jgl
/// object shares.
pub struct Object;

/// The base's vtable, where the object's base keeps it: a font's base is
/// its second, at +4.
fn base_vtable(jgl: &mut JglState, object: ObjectRef) -> &mut Vtable {
	const LIVE: &str = "a constructed object is live";
	match object {
		ObjectRef::Surface(surface) => &mut jgl.surfaces.get_mut(surface).expect(LIVE).vtable,
		ObjectRef::Sprite(sprite) => &mut jgl.sprites.get_mut(sprite).expect(LIVE).vtable,
		ObjectRef::Palette(palette) => &mut jgl.palettes.get_mut(palette).expect(LIVE).vtable,
		ObjectRef::Font(font) => &mut jgl.fonts.get_mut(font).expect(LIVE).object,
	}
}

impl Object {
	/// The base constructor (0x10001310): the base's vtable, and the object
	/// added to the list.
	pub fn construct(jgl: &mut JglState, object: ObjectRef) {
		*base_vtable(jgl, object) = civ3_base::jgl_vtable!(object_vtable);
		ObjectList::add(jgl, object, 0);
	}

	/// The base destructor (0x10001350): the base's vtable, and the object's
	/// node taken out of the list and deleted. The node of `object` is
	/// looked for from the head backwards. One that is not found leaves the
	/// cursor's node to be taken out in its place; and with a single node
	/// in the ring, that node goes whichever object it holds.
	pub fn destruct(jgl: &mut JglState, object: ObjectRef) {
		*base_vtable(jgl, object) = civ3_base::jgl_vtable!(object_vtable);
		let Some(head) = jgl.object_list.head else {
			return;
		};
		let mut at = head;
		let mut found = false;
		loop {
			if node(jgl, at).object == Some(object) {
				found = true;
				break;
			}
			at = link(node(jgl, at).prev);
			if at == head {
				break;
			}
		}
		if found {
			let flag = node(jgl, at).flag;
			let list = &mut jgl.object_list;
			list.cursor = Some(at);
			list.current = Some(object);
			list.current_flag = flag;
		} else {
			at = link(jgl.object_list.cursor);
		}
		let last = link(node(jgl, head).prev);
		if last == head {
			ObjectNode::delete_object(jgl, head, 1);
			let list = &mut jgl.object_list;
			list.head = None;
			list.cursor = None;
			list.count = 0;
			return;
		}
		if head == at {
			jgl.object_list.head = Some(last);
		}
		let before = link(node(jgl, at).prev);
		let after = link(node(jgl, at).next);
		let (before_object, before_flag) = {
			let b = node(jgl, before);
			(b.object, b.flag)
		};
		let list = &mut jgl.object_list;
		list.cursor = Some(before);
		list.current = before_object;
		list.current_flag = before_flag;
		node(jgl, after).prev = Some(before);
		node(jgl, before).next = Some(after);
		ObjectNode::delete_object(jgl, at, 1);
		jgl.object_list.count -= 1;
	}
}

impl ObjectNode {
	/// The node's destructor unlinks nothing but clears its links.
	pub fn destruct(&mut self) {
		self.next = None;
		self.prev = None;
	}

	/// The node's scalar deleting destructor (0x10001530): its destructor
	/// unlinks nothing but clears its links, and the node is freed for bit 0
	/// of `flags`.
	pub fn scalar_deleting_destructor(
		jgl: &mut JglState,
		node: ObjectNodeRef,
		flags: u32,
	) -> Option<ObjectNodeRef> {
		jgl.object_nodes
			.get_mut(node)
			.expect("a node deleted is live")
			.destruct();
		if flags & 1 != 0 {
			crate::crt::operator_delete(jgl.object_nodes.remove(node));
		}
		Some(node)
	}
}

/// Deletes each object of the list in turn (0x10001410, which graphsy's
/// slot 0x0c calls), through its own scalar deleting destructor, until none
/// is left. Returns the count, 0. Each object's destructor takes its node
/// out, which moves `current` to the object before it. The original tests
/// the object it read last for null before each call, and reads it again
/// only after one: with none there and objects left it never stops.
pub fn list_delete_all(jgl: &mut JglState, holders: &mut dyn Holders) -> i32 {
	if jgl.object_list.count == 0 {
		return 0;
	}
	let mut object = jgl.object_list.current;
	loop {
		if let Some(deleted) = object {
			Object::delete_object(jgl, holders, deleted, 1);
			object = jgl.object_list.current;
		}
		if jgl.object_list.count == 0 {
			return 0;
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(ObjectNode::LAYOUT.size, 0x14);
		assert_eq!(civ3_base::original_offset!(ObjectNode, "flag"), 0x10);
		assert_eq!(ObjectList::LAYOUT.size, 0x1c);
		assert_eq!(
			civ3_base::original_offset!(ObjectList, "current_flag"),
			0x08
		);
		assert_eq!(civ3_base::original_offset!(ObjectList, "unknown_18"), 0x18);
	}
}
