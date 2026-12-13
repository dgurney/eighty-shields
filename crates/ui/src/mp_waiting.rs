//! The popup that a network game shows while it waits for its players (the
//! global `link_loss_window`): "Waiting for players." or "Waiting on Player
//! #%d (%s).", with the seconds left of a minute. After half a minute it
//! shows its button "Drop Player" where it waits on one player; at a
//! minute, or at the button, it drops the player it waits on (or this
//! machine's, where it waits for all). The network game's poll opens it
//! (0x0046eaff) and closes it (0x00468bc7, 0x0046eab5); its set-up
//! (0x0047d940), run (0x0047db00) and close (0x0047de70) are driven by
//! received messages.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `LinkLossWin` (vtables link_loss_window_vtable, 0x00666e78, and its
/// surface's link_loss_window_surface_vtable, 0x00666e60), 0xce8 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct LinkLossWindow {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x574
	#[hash(skip)]
	pub drop_button: Embedded<FlatButton>,
	/// 0xc48, the button's images
	#[hash(skip)]
	pub drop_sprites: [Held<Sprite>; 3],
	/// 0xccc, the player it waits on, which its run sets (0x0047db07), or
	/// -1 for all of them
	pub player: i32,
	/// 0xcd0, the popup's place
	pub rect: UiRect,
	/// 0xce0, timeGetTime's as it was set up
	pub started: u32,
	/// 0xce4, the seconds since, as the last poll counted them
	pub seconds: i32,
}

impl LinkLossWindow {
	pub const SIZE: u32 = 0xce8;
	/// The seconds it waits, and those after which it offers to drop the
	/// player.
	pub const TIMEOUT: i32 = 60;
	pub const OFFER: i32 = 30;
	/// The widest its first line is drawn, in pixels.
	pub const LINE_WIDTH: i32 = 0x118;
}

impl WindowClass for LinkLossWindow {
	const CLASS: ClassId = ClassId::LinkLossWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			drop_button: windows.make::<FlatButton>(es),
			drop_sprites: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			player: 0,
			rect: UiRect::default(),
			started: 0,
			seconds: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.drop_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.drop_sprites {
			es.sprites.remove(sprite.0);
		}
	}
}
