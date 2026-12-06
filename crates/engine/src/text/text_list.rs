//! The picture list's fill and free of an item. Text-list items own their
//! copied text only when the list has no arena.

use civ3_base::Handle;

use crate::arena::ArenaRef;
use crate::flc::SpriteRef;
use crate::state::EngineState;
use crate::ui::name_list::{PictureItem, PictureList};

/// The picture list's slot 0 of the list's staged fields: the item's
/// picture, a copy of its caption (in the list's arena if it has one; 4 if
/// none is made), and its kind.
pub fn fill_picture(
	es: &mut EngineState,
	item: Handle<PictureItem>,
	arena: Option<ArenaRef>,
	picture: Option<SpriteRef>,
	text: Option<&[u8]>,
	kind: u32,
) -> u32 {
	es.picture_items[item].picture = picture;
	match text {
		None => es.picture_items[item].text = None,
		Some(source) => {
			let length = source.len() as u32 + 1;
			if let Some(arena) = arena
				&& es.arenas[arena].alloc(length as i32).is_none()
			{
				es.picture_items[item].text = None;
				return 4;
			}
			es.picture_items[item].text = Some(source.to_vec());
		}
	}
	es.picture_items[item].kind = kind;
	0
}

impl PictureList {
	/// Its slot 0: the item's picture, a copy of its caption, and its kind,
	/// from the staged fields.
	pub fn fill_item(&mut self, es: &mut EngineState, item: Option<Handle<PictureItem>>) -> u32 {
		let item = item.expect("a picture list's fill has an item");
		fill_picture(
			es,
			item,
			self.list.arena,
			self.picture,
			self.text.as_deref(),
			self.kind,
		)
	}

	/// Its slot 4: the item's caption freed, where the list has no arena.
	pub fn free_item(&mut self, es: &mut EngineState, item: Option<Handle<PictureItem>>) {
		let item = item.expect("a picture list's node has an item");
		if self.list.arena.is_none() {
			es.picture_items[item].text = None;
		}
	}
}
