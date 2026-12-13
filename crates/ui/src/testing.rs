//! What the crate's tests share: the platform's files, which are the
//! process's, so a test that sets them holds the guard while it uses them.

use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};

/// The platform's files with `install` as C:\Civ3, `cwd` the game's
/// current folder, and the game's writes going below `overlay` where it
/// is given, while the guard is held.
pub fn files(install: PathBuf, cwd: &[u8], overlay: Option<PathBuf>) -> MutexGuard<'static, ()> {
	static FILES: Mutex<()> = Mutex::new(());
	let guard = FILES.lock().unwrap_or_else(|e| e.into_inner());
	civ3_io::vfs::init(install, cwd);
	civ3_io::vfs::set_overlay(overlay.unwrap_or_default());
	guard
}

#[test]
fn original_control_layouts() {
	use crate::aerial_view::CityView;
	use crate::controls::BaseButton;
	use crate::edit_group::EditGroupState;
	use crate::hall_of_fame_screen::HallOfFame;
	use crate::main_screen::GameInterface;
	use crate::mp_setup_screen::NetSetupWindow;
	use crate::player_setup::PlayerSetupComboBox;
	use crate::preferences_screen::PreferencesComboBox;
	use civ3_base::{layout::OriginalLayout, original_offset};
	use civ3_engine::flc::Sprite;

	assert_eq!(original_offset!(BaseButton, "focus_box_color"), 0x610);
	assert_eq!(BaseButton::LAYOUT.size, BaseButton::SIZE);
	assert_eq!(original_offset!(EditGroupState, "selected_color"), 0x84);
	assert_eq!(original_offset!(PlayerSetupComboBox, "x"), 0x34c8);
	assert_eq!(original_offset!(PreferencesComboBox, "x"), 0x34c8);
	assert_eq!(original_offset!(GameInterface, "picture_unit"), 0x10644);
	assert_eq!(
		original_offset!(NetSetupWindow, "unused_scenario_state"),
		0x73fc0
	);
	assert_eq!(NetSetupWindow::LAYOUT.size, NetSetupWindow::SIZE);

	assert_eq!(original_offset!(HallOfFame, "unused_sprites[0]"), 0x1e00);
	assert_eq!(original_offset!(HallOfFame, "unused_sprites[1]"), 0x1e2c);
	assert_eq!(HallOfFame::LAYOUT.size, HallOfFame::SIZE);

	let sprite = original_offset!(CityView, "pieces[4]");
	assert_eq!(sprite, 0x1820);
	assert_eq!(
		original_offset!(CityView, "overlaid_sprite_flags"),
		sprite + original_offset!(Sprite, "flags")
	);
	assert_eq!(
		original_offset!(CityView, "spare_sprite"),
		sprite + Sprite::LAYOUT.size
	);
}
