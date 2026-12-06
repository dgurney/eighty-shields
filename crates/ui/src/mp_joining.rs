//! The popup that a join shows while the network layer connects to the
//! session (the global `mp_joining`, the interface's `mp_connecting`):
//! "Attempting to Connect to Multiplayer Game." and the seconds left of
//! twenty, with a cancel button. The lobby joins a game of its list with it,
//! and the setup screen a session at an address (Direct IP) or the one it
//! was given. The connect's result ends it, as do the time running out, ESC
//! and the button; a join that neither connected nor was cancelled is tried
//! again.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::MpJoining` (vtables mp_joining_vtable, 0x00666b50, and its
/// surface's mp_joining_surface_vtable, 0x00666b3c), 0xcf0 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MpJoining {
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
	/// 0xcdc, the connect's state as the network layer gives it: above 0
	/// while it goes on (the poll asks again, 0x0047b2b2), 0 once it
	/// connected and an error below 0 (DirectPlay's HRESULTs, 0x0049ad80)
	pub connect: i32,
	/// 0xce0, timeGetTime's as it was set up
	pub started: u32,
	/// 0xce4, the seconds since, as the last poll counted them
	pub seconds: i32,
	/// 0xce8, the joins tried, which the joins by address pass the network
	/// layer (0x0047afbd, 0x0047aeca) and count (0x0047afd6); 0 from the
	/// constructor and never reset
	pub attempts: i32,
	/// 0xcec, whether it connected (1 from the set-up, 0 once the time is
	/// up, the connect failed or the player cancelled)
	pub connected: u8,
	/// 0xced, whether the player cancelled
	pub cancelled: u8,
	pub pad_cee: [u8; 2],
}

impl MpJoining {
	pub const size: u32 = 0xcf0;
	/// The seconds it waits for the connect.
	pub const timeout: i32 = 20;
}

impl WindowClass for MpJoining {
	const CLASS: ClassId = ClassId::MpJoining;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			cancel_button: windows.make::<Button>(es),
			cancel_sprites: std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default()))),
			rect: UiRect::default(),
			connect: 0,
			started: 0,
			seconds: 0,
			attempts: 0,
			connected: 0,
			cancelled: 0,
			pad_cee: [0; 2],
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
		assert_eq!(MpJoining::LAYOUT.size, MpJoining::size);
		for (path, at) in [
			("cancel_button", 0x574),
			("cancel_sprites", 0xc48),
			("rect", 0xccc),
			("connect", 0xcdc),
			("started", 0xce0),
			("seconds", 0xce4),
			("attempts", 0xce8),
			("connected", 0xcec),
			("cancelled", 0xced),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MpJoining::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
