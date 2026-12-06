//! The popup that the lobby shows while it connects to GameSpy (the global
//! `gamespy_connecting`): "Attempting to Connect to GameSpy." and the
//! seconds left of two minutes, with a cancel button. The connect's
//! callback ends it, as do a connection, the time running out, ESC and the
//! button. GameSpy is dropped (`libs::gamespy`): its connect fails on the
//! first think, so the popup ends on its first poll.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::GamespyConnecting` (vtables gamespy_connecting_vtable,
/// 0x0066ccf0, and its surface's gamespy_connecting_surface_vtable,
/// 0x0066ccdc), 0xcec bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GamespyConnecting {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	#[hash(skip)]
	pub cancel_button: Embedded<Button>,
	/// 0xc48, the button's images
	#[hash(skip)]
	pub cancel_sprites: [Held<Sprite>; 3],
	/// 0xccc, the popup's place, centred on the screen
	pub rect: UiRect,
	/// 0xcdc, timeGetTime's as it was set up
	pub started: u32,
	/// 0xce0, the seconds since, as the last poll counted them
	pub seconds: i32,
	/// 0xce4, whether it connected (the connect's callback's success, 0 on
	/// a cancel or once the time is up)
	pub connected: u8,
	/// 0xce5, whether the callback came
	pub answered: u8,
	pub pad_ce6: [u8; 2],
	/// 0xce8, the callback's
	pub success: i32,
}

impl GamespyConnecting {
	pub const size: u32 = 0xcec;
	/// The seconds it waits for the connect.
	pub const timeout: i32 = 120;
}

impl WindowClass for GamespyConnecting {
	const CLASS: ClassId = ClassId::GamespyConnecting;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			cancel_button: windows.make::<Button>(es),
			cancel_sprites: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			rect: UiRect::default(),
			started: 0,
			seconds: 0,
			connected: 0,
			answered: 0,
			pad_ce6: [0; 2],
			success: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.cancel_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.cancel_sprites {
			es.sprites.remove(sprite.0);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(GamespyConnecting::LAYOUT.size, GamespyConnecting::size);
		for (path, at) in [
			("cancel_button", 0x574),
			("cancel_sprites", 0xc48),
			("rect", 0xccc),
			("started", 0xcdc),
			("seconds", 0xce0),
			("connected", 0xce4),
			("answered", 0xce5),
			("success", 0xce8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&GamespyConnecting::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
