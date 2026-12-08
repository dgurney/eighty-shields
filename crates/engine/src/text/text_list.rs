//! The picture list's fill of an item. Text-list items own their copied
//! text only when the list has no arena.

use civ3_base::Handle;

use crate::arena::ArenaRef;
use crate::flc::SpriteRef;
use crate::state::EngineState;
use crate::ui::name_list::PictureItem;

/// The picture list's slot 0 of the list's staged fields: the item's
/// picture, a copy of its caption (in the list's arena if it has one; none,
/// and no kind, where the arena has no room), and its kind.
pub fn fill_picture(
	es: &mut EngineState,
	item: Handle<PictureItem>,
	arena: Option<ArenaRef>,
	picture: Option<SpriteRef>,
	text: Option<&[u8]>,
	kind: u32,
) {
	es.picture_items[item].picture = picture;
	match text {
		None => es.picture_items[item].text = None,
		Some(source) => {
			if let Some(arena) = arena
				&& es.arenas[arena].alloc(source.len() as i32 + 1).is_none()
			{
				es.picture_items[item].text = None;
				return;
			}
			es.picture_items[item].text = Some(source.to_vec());
		}
	}
	es.picture_items[item].kind = kind;
}
