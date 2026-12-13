//! The palace's view (the global palace_view, `PalaceView`), the screen on
//! which a player builds a level of its palace, a part of one of five
//! styles at a place of the picture (`screens::palace_view`), and the
//! network's message of a player's palace.

use civ3_base::Fields;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::PalacePlace`: a part's place on the Palace View's picture, from
/// PV_SPRITE_XLOCS and PV_SPRITE_YLOCS.
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct PalacePlace {
	/// 0x0
	pub x: i32,
	/// 0x4
	pub y: i32,
}

/// The palace the view shows, which it keeps a pointer to: its index in
/// the game's palaces (`GameState::palaces`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PalaceIndex(pub i32);
civ3_base::pointer_layout!(PalaceIndex);

/// `civ3::PalaceView` (vtables palace_view_vtable, 0x0066e0f8, and its
/// surface's palace_view_part_vtable, 0x0066e0e4), 0x344c bytes: its
/// assets loaded on show (0x0057b550) and freed on close (0x0057bff0).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct PalaceView {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub palace: Option<PalaceIndex>,
	/// 0x0578, left, top, right, bottom
	pub close_box: [i32; 4],
	/// 0x0588, id 5
	#[hash(skip)]
	pub close_button: Embedded<FlatButton>,
	/// 0x0c5c, ids 0..4
	#[hash(skip)]
	pub style_buttons: [Embedded<FlatButton>; 5],
	/// 0x2e80, up / hover / active per style
	#[hash(skip)]
	pub style_pictures: [Held<Sprite>; 15],
	/// 0x3114, art\PalaceView\bkgr.pcx
	#[hash(skip)]
	pub picture: Held<Sprite>,
	/// 0x3140, each style's parts' sprites, an array of new[]'s (entries
	/// of the engine's sprites), or null
	#[hash(skip)]
	pub style_sprites: [Option<Vec<SpriteRef>>; 5],
	/// 0x3154, hit-test surface of selectable parts
	#[hash(skip)]
	pub surface: Held<Buffer>,
	/// 0x340c, per part, of the heap, or null
	#[hash(skip)]
	pub places: Option<Vec<PalacePlace>>,
	/// 0x3410, active style or -1
	pub style: i32,
	/// 0x3414, up to 32 per style
	pub part_counts: [i32; 5],
	/// 0x3428, per style, a mask per part of the parts it needs, of the
	/// heap, or null
	#[hash(skip)]
	pub part_needs: [Option<Vec<u32>>; 5],
	/// 0x343c, max part count across styles
	pub most_parts: i32,
	/// 0x3440, hovered part index or -1
	pub hover: i32,
	/// 0x3444, advisor hotkey forwarded on close
	pub pending_key: i32,
	/// 0x3448
	pub loaded: u8,
	pub pad0: [u8; 0x344c - 0x3449],
}

impl PalaceView {
	pub const SIZE: u32 = 0x344c;
	pub const STYLES: u32 = 5;
	pub const CLOSE_ID: i32 = 5;
}

impl WindowClass for PalaceView {
	const CLASS: ClassId = ClassId::PalaceView;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let close_button = windows.make::<FlatButton>(es);
		let style_buttons = std::array::from_fn(|_| windows.make::<FlatButton>(es));
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let style_pictures = std::array::from_fn(|_| sprite());
		let picture = sprite();
		Self {
			form,
			palace: None,
			close_box: [0; 4],
			close_button,
			style_buttons,
			style_pictures,
			picture,
			style_sprites: Default::default(),
			surface: Held(es.surfaces.insert(Buffer::default())),
			places: None,
			style: 0,
			part_counts: [0; 5],
			part_needs: Default::default(),
			most_parts: 0,
			hover: 0,
			pending_key: 0,
			loaded: 0,
			pad0: [0; 3],
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.close_button.id);
		out.extend(self.style_buttons.iter().map(|b| b.id));
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.style_pictures.iter().chain([&self.picture]) {
			es.sprites.remove(sprite.0);
		}
		for sprites in self.style_sprites.iter().flatten() {
			for &sprite in sprites {
				es.sprites.remove(sprite);
			}
		}
		es.surfaces.remove(self.surface.0);
	}
}

/// The network's message of a player's palace (mp_send_palace_upgrade's, of kind
/// 0x62): the head that mp_message_make fills, then the palace's fields as
/// the sender's palace holds them.
#[derive(Fields, Clone, Copy, Debug, PartialEq, Eq)]
#[save(none)]
pub struct PalaceMessage {
	/// 0x00
	pub head: [u8; 0x30],
	/// 0x30
	pub player: i32,
	/// 0x34
	pub achievements: u32,
	/// 0x38
	pub parts: [i32; 32],
	/// 0xb8
	pub levels_offered: i32,
	/// 0xbc
	pub levels_built: i32,
	/// 0xc0
	pub built: u32,
}

impl PalaceMessage {
	pub const KIND: civ3_game::net::message::MessageKind =
		civ3_game::net::message::MessageKind::PalaceUpgrade;
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn palace_message_size() {
		assert_eq!(PalaceMessage::LAYOUT.size, 0xc4);
	}
}
