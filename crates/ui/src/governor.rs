//! The city governor's dialog (GOVERNOR_WIN, the global `governor`): the
//! city screen's governor button, its key and the main screen's menu of a
//! city open it on a city of the person on the screen
//! (`Governor::open_dialog`). Its General tab has the governor's seven bits
//! (labels.txt's "Manage citizen moods" to "Never build Small Wonders"),
//! each Yes or No; its Production tab the fifteen kinds of builds ("Produce
//! Offensive Ground Units" to "Produce Culture"), each Never, Sometimes or
//! Often. Each row also has the cities it applies to: this city, all the
//! person's, or those on its landmass. OK (or RETURN) applies them
//! (`Governor::apply`), and with the check box "Default Setting for New
//! Cities" makes them the new game's defaults too; the close button (or ESC)
//! leaves the cities as they were.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::check_box::CheckBox;
use crate::engine::form::Form;
use crate::picker::{HeldPicker, PickerClass};
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::GovernorPicker` (constructor 0x0053e0a0, vtable
/// governor_picker_vtable, 0x0066d000), 0x34c0 bytes: a picker that knows
/// which of the dialog's rows and columns it is, whose open (slot 0) and
/// choice (slot 8) are the dialog's. Its fields lie past the picker's base.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct GovernorPicker {
	/// 0x34bc, the control's id: of the General tab's choices 0 to 6 and
	/// of their cities 7 to 13, of the Production tab's choices 14 to 28
	/// and of their cities 29 to 43; 0 from the constructor
	#[layout(offset = 0x34bc)]
	pub id: i32,
}

impl GovernorPicker {
	pub const size: u32 = 0x34c0;
}

/// `civ3::Governor` (constructor 0x0053ab00; vtables governor_vtable,
/// 0x0066ce90, and its surface's governor_surface_vtable, 0x0066ce78),
/// 0x943d8 bytes: the global `governor`, whose dialog only the city screen
/// and the main screen open.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Governor {
	#[hash(skip)]
	pub form: Form,
	/// 0x00574, "Default Setting for New Cities"
	#[hash(skip)]
	pub defaults_box: Embedded<CheckBox>,
	/// 0x00c08, which the constructor constructs and nothing draws
	#[hash(skip)]
	pub sprite_c08: Sprite,
	/// 0x00c34, the city's id (governor_city), which the callers set
	pub city: i32,
	/// 0x00c38, the tab under the pointer (a tab of `Governor`'s, or 0 for
	/// none) and the one the last refresh was asked for; the button under
	/// it and the OK and close buttons' sprites (1 where the pointer is
	/// over it)
	pub hover_tab: i32,
	/// 0x00c3c
	pub hover_tab_shown: i32,
	/// 0x00c40
	pub hover_button: i32,
	/// 0x00c44
	pub ok_sprite: i32,
	/// 0x00c48
	pub close_sprite: i32,
	/// 0x00c4c, labels.txt's #GOVERNOR_WIN, by text
	pub texts: [FixedString<0x104>; 37],
	/// 0x031e0, 0 General, 1 Production
	pub tab: i32,
	/// 0x031e4, the General tab's pickers, by row: the choices in 0 to 6
	/// and their cities in 7 to 13
	#[hash(skip)]
	pub general_pickers: [HeldPicker<GovernorPicker>; 14],
	/// 0x31464, the Production tab's: the choices in 0 to 14 and their
	/// cities in 15 to 29
	#[hash(skip)]
	pub production_pickers: [HeldPicker<GovernorPicker>; 30],
	/// 0x942e4, what each shows: the General tab's 0 No or 1 Yes, the
	/// Production tab's 0 Never, 1 Sometimes or 2 Often, and their cities'
	/// scope
	pub general: [i32; 14],
	/// 0x9431c
	pub production: [i32; 30],
	/// 0x94394, the id of the picker shown open, or -1
	pub open_picker: i32,
	/// 0x94398, where the tabs' names and the buttons are, their right and
	/// bottom edges inside
	pub general_tab_rect: UiRect,
	/// 0x943a8
	pub production_tab_rect: UiRect,
	/// 0x943b8
	pub ok_rect: UiRect,
	/// 0x943c8
	pub close_rect: UiRect,
}

impl Governor {
	pub const size: u32 = 0x943d8;

	/// The rows of each tab, and the columns of each row: its choice and
	/// the cities that it applies to.
	pub const general_rows: i32 = 7;
	pub const production_rows: i32 = 15;

	// Governor::Tab: `hover_tab`'s values.
	pub const no_tab: i32 = 0;
	pub const general_tab: i32 = 1;
	pub const production_tab: i32 = 2;

	// Governor::Hover: `hover_button`'s values.
	pub const no_button: i32 = 0;
	pub const ok_button: i32 = 1;
	pub const close_button: i32 = 2;

	// Governor::Scope: the cities a row applies to, the cities column's
	// choices.
	pub const this_city: i32 = 0;
	pub const all_cities: i32 = 1;
	pub const continental_cities: i32 = 2;

	// Governor::Build: the Production tab's choices.
	pub const never: i32 = 0;
	pub const sometimes: i32 = 1;
	pub const often: i32 = 2;

	// Governor::Text: the lines of #GOVERNOR_WIN that the dialog shows, by
	// their index.
	pub const title: u32 = 0;
	pub const general_title: u32 = 1;
	pub const production_title: u32 = 2;
	pub const first_setting: u32 = 3;
	pub const first_kind: u32 = 10;
	pub const never_text: u32 = 25;
	pub const sometimes_text: u32 = 26;
	pub const often_text: u32 = 27;
	pub const this_city_text: u32 = 28;
	pub const all_cities_text: u32 = 29;
	pub const continental_text: u32 = 30;
	pub const in_text: u32 = 34;
	pub const no_text: u32 = 35;
	pub const yes_text: u32 = 36;
	pub const text_count: u32 = 37;
}

/// A governor's picker held by value, made with its holder.
fn picker(windows: &mut Windows, es: &mut EngineState) -> HeldPicker<GovernorPicker> {
	HeldPicker::new(windows.make_picker(es, PickerClass::GovernorPicker(Box::default())))
}

impl WindowClass for Governor {
	const CLASS: ClassId = ClassId::Governor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let defaults_box = windows.make::<CheckBox>(es);
		let general_pickers = std::array::from_fn(|_| picker(windows, es));
		let production_pickers = std::array::from_fn(|_| picker(windows, es));
		Self {
			form,
			defaults_box,
			sprite_c08: Sprite::default(),
			city: 0,
			hover_tab: 0,
			hover_tab_shown: 0,
			hover_button: 0,
			ok_sprite: 0,
			close_sprite: 0,
			texts: std::array::from_fn(|_| FixedString::new()),
			tab: 0,
			general_pickers,
			production_pickers,
			general: [0; 14],
			production: [0; 30],
			open_picker: 0,
			general_tab_rect: UiRect::default(),
			production_tab_rect: UiRect::default(),
			ok_rect: UiRect::default(),
			close_rect: UiRect::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.defaults_box.id);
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
		assert_eq!(GovernorPicker::LAYOUT.size, GovernorPicker::size);
		assert_eq!(Governor::LAYOUT.size, Governor::size);
		for (path, at) in [
			("defaults_box", 0x00574),
			("sprite_c08", 0x00c08),
			("city", 0x00c34),
			("hover_tab", 0x00c38),
			("hover_tab_shown", 0x00c3c),
			("hover_button", 0x00c40),
			("ok_sprite", 0x00c44),
			("close_sprite", 0x00c48),
			("texts", 0x00c4c),
			("tab", 0x031e0),
			("general_pickers", 0x031e4),
			("production_pickers", 0x31464),
			("general", 0x942e4),
			("production", 0x9431c),
			("open_picker", 0x94394),
			("general_tab_rect", 0x94398),
			("production_tab_rect", 0x943a8),
			("ok_rect", 0x943b8),
			("close_rect", 0x943c8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Governor::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
