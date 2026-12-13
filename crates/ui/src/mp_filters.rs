//! The lobby's filters (the global `mp_filters`), a screen of check boxes
//! of the kinds of games to list, by their players, type, state and rules,
//! and a picker of the largest ping, which the lobby's filters button runs
//! (0x00481756). OK or RETURN keeps the choices, in conquests.ini
//! (TypeFilters, PlayerFilters, RulesFilters, StateFilters and
//! PingFilters) and in the globals of the filters (mp_filter_*, the
//! lobby's fields), which the screen reads back as it is set up; Cancel
//! and ESC leave them.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::picker::{ComboBoxClass, HeldComboBox};
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `FiltersComboBox` (vtable filters_combo_box_vtable, 0x00666e50):
/// the ping's picker, a picker of no fields of its own, whose open is the
/// click's sound and the picker's open, and whose choice is kept as the
/// filters' ping (`mp_filters_ping_chosen`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x34bc)]
pub struct FiltersComboBox {}

/// `FiltersWin` (vtables filters_window_vtable, 0x00666ce0, and its
/// surface's filters_window_surface_vtable, 0x00666cc8), 0x4b18 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct FiltersWindow {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, art\Multiplayer\x_filters background.pcx
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x0c74
	#[hash(skip)]
	pub cancel_button: Embedded<FlatButton>,
	/// 0x1348, the ping's picker (its vtable 0x00666e50: its open's sound
	/// and the choice kept as the ping, slot 8)
	#[hash(skip)]
	pub ping_picker: HeldComboBox<FiltersComboBox>,
	/// 0x4804, a dword of its class, 0 from the constructor and the set-up
	pub ping_picker_index: i32,
	/// 0x4808, the OK button's tooltip, "OK"
	pub ok_tip: FixedString<0x104>,
	/// 0x490c, the Cancel button's, "Cancel"
	pub cancel_tip: FixedString<0x104>,
	/// 0x4a10, the check boxes' places, by the box (`FiltersWindow`'s boxes):
	/// the box's sprite at the top left, its label 0x16 to the right
	pub boxes: [UiRect; 15],
	/// 0x4b00, whether each box is checked
	pub checked: [u8; 15],
	pub pad_4b0f: u8,
	/// 0x4b10, the ping's choice, the picker's id: 0 to 2
	pub ping: i32,
	/// 0x4b14, the box under the pointer, or -1 for none
	pub hovered: i32,
}

impl FiltersWindow {
	pub const SIZE: u32 = 0x4b18;

	/// The boxes, by their index in `boxes` and `checked`, and the bit of
	/// its ini key and global that each is: PlayerFilters' two,
	/// TypeFilters' three, StateFilters' three and RulesFilters' seven.
	pub const BOXES_COUNT: u32 = 15;
	pub const PLAYERS_FIRST: u32 = 0;
	pub const TYPES_FIRST: u32 = 2;
	pub const STATES_FIRST: u32 = 5;
	pub const RULES_FIRST: u32 = 8;
}

impl WindowClass for FiltersWindow {
	const CLASS: ClassId = ClassId::FiltersWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			background: Held(es.sprites.insert(Sprite::default())),
			ok_button: windows.make::<FlatButton>(es),
			cancel_button: windows.make::<FlatButton>(es),
			ping_picker: HeldComboBox::new(windows.make_picker(es, ComboBoxClass::FiltersComboBox)),
			ping_picker_index: 0,
			ok_tip: FixedString::new(),
			cancel_tip: FixedString::new(),
			boxes: [UiRect::default(); 15],
			checked: [0; 15],
			pad_4b0f: 0,
			ping: 0,
			hovered: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.ok_button.id, self.cancel_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.background.0);
	}
}
