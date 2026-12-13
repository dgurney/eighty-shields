//! GameSpy's staging room (the global `net_staging_window`), the screen where
//! an Internet game's players gathered in GameSpy's room before its
//! session. The lobby opens it only for the Internet's games that GameSpy
//! lists and hosts (`NetLobbyWindow::run_screen`'s results 1 and 3), which the
//! dropped SDK never gives (`libs::gamespy`), so all of it but its object's
//! making and end is unreachable and left out.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::picker::{ComboBoxClass, HeldComboBox};
use crate::scroll_bar::ScrollBar;
use crate::text_field::EditBox;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `NetStagingComboBox` (vtable net_staging_combo_box_vtable, 0x00667848), 0x34c0
/// bytes. The room numbers its two pickers at creation (0x00497d4f) so
/// opening one can close the other (0x00499100).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct NetStagingComboBox {
	/// 0x34bc
	#[layout(offset = 0x34bc)]
	pub picker_index: i32,
}

impl NetStagingComboBox {
	pub const SIZE: u32 = 0x34c0;
}

/// `NetStagingWin` (vtables net_staging_window_vtable, 0x006676d8, and
/// its surface's net_staging_window_surface_vtable, 0x006676c0), as far as its
/// constructor and destructor make and end it. Its sprites, which nothing
/// draws or points to, are values.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct NetStagingWindow {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub button: Embedded<FlatButton>,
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
	pub pickers: [HeldComboBox<NetStagingComboBox>; 2],
	/// 0x77ac
	#[hash(skip)]
	pub chat_field: Embedded<EditBox>,
	/// 0x9150
	#[hash(skip)]
	pub scroll: Embedded<ScrollBar>,
	/// 0xa510
	#[hash(skip)]
	pub buttons: [Embedded<FlatButton>; 8],
}

impl WindowClass for NetStagingWindow {
	const CLASS: ClassId = ClassId::NetStagingWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let button = windows.make::<FlatButton>(es);
		let pickers = std::array::from_fn(|_| {
			HeldComboBox::new(
				windows.make_picker(es, ComboBoxClass::NetStagingComboBox(Box::default())),
			)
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
			chat_field: windows.make::<EditBox>(es),
			scroll: windows.make::<ScrollBar>(es),
			buttons: std::array::from_fn(|_| windows.make::<FlatButton>(es)),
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
