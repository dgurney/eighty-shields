//! GameSpy's staging room (the global `gamespy_staging`), the screen where
//! an Internet game's players gathered in GameSpy's room before its
//! session. The lobby opens it only for the Internet's games that GameSpy
//! lists and hosts (`MpLobby::run_screen`'s results 1 and 3), which the
//! dropped SDK never gives (`libs::gamespy`), so all of it but its object's
//! making and end is unreachable and left out.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::picker::{HeldPicker, PickerClass};
use crate::scroll_bar::ScrollBar;
use crate::text_field::TextField;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::GamespyPicker` (vtable gamespy_picker_vtable, 0x00667848), 0x34c0
/// bytes: a picker of the room's, with a dword of its class, 0 from its
/// constructor (0x00496880) and destructor (0x004968a0). Its fields lie
/// past the picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct GamespyPicker {
	/// 0x34bc
	#[layout(offset = 0x34bc)]
	pub unknown_34bc: i32,
}

impl GamespyPicker {
	pub const size: u32 = 0x34c0;
}

/// `civ3::GamespyStaging` (vtables gamespy_staging_vtable, 0x006676d8, and
/// its surface's gamespy_staging_surface_vtable, 0x006676c0), as far as its
/// constructor and destructor make and end it. Its sprites, which nothing
/// draws or points to, are values.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GamespyStaging {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574
	#[hash(skip)]
	pub button: Embedded<Button>,
	/// 0x0c48
	#[hash(skip)]
	pub sprite_c48: Sprite,
	/// 0x0c74
	#[hash(skip)]
	pub sprites_c74: [Sprite; 3],
	/// 0x0cf8
	#[hash(skip)]
	pub sprites_cf8: [Sprite; 3],
	/// 0x0d7c
	#[hash(skip)]
	pub sprites_d7c: [Sprite; 3],
	/// 0x0e00
	#[hash(skip)]
	pub sprite_e00: Sprite,
	/// 0x0e2c
	#[hash(skip)]
	pub pickers: [HeldPicker<GamespyPicker>; 2],
	/// 0x77ac
	#[hash(skip)]
	pub chat_field: Embedded<TextField>,
	/// 0x9150
	#[hash(skip)]
	pub scroll: Embedded<ScrollBar>,
	/// 0xa510
	#[hash(skip)]
	pub buttons: [Embedded<Button>; 8],
}

impl WindowClass for GamespyStaging {
	const CLASS: ClassId = ClassId::GamespyStaging;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let button = windows.make::<Button>(es);
		let pickers = std::array::from_fn(|_| {
			HeldPicker::new(windows.make_picker(es, PickerClass::GamespyPicker(Box::default())))
		});
		Self {
			form,
			button,
			sprite_c48: Sprite::default(),
			sprites_c74: Default::default(),
			sprites_cf8: Default::default(),
			sprites_d7c: Default::default(),
			sprite_e00: Sprite::default(),
			pickers,
			chat_field: windows.make::<TextField>(es),
			scroll: windows.make::<ScrollBar>(es),
			buttons: std::array::from_fn(|_| windows.make::<Button>(es)),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.button.id, self.chat_field.id, self.scroll.id]);
		out.extend(self.buttons.iter().map(|b| b.id));
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(GamespyPicker::LAYOUT.size, GamespyPicker::size);
		for (path, at) in [
			("button", 0x0574),
			("sprite_c48", 0x0c48),
			("sprites_c74", 0x0c74),
			("sprites_cf8", 0x0cf8),
			("sprites_d7c", 0x0d7c),
			("sprite_e00", 0x0e00),
			("pickers", 0x0e2c),
			("chat_field", 0x77ac),
			("scroll", 0x9150),
			("buttons", 0xa510),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&GamespyStaging::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(GamespyStaging::LAYOUT.size, 0xdbb0);
	}
}
