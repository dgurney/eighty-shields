//! The original's explicit calls through the base Popup vtable in
//! mp_check_draws and the deferred United Nations prompt.

use civ3_engine::regions::WindowId;

use crate::popup::GamePopup;
use crate::state::UiCx;

/// The popup's text of the script's `key`, through the base game popup's
/// slot (`GamePopup::set_script_text`, called by name) whatever the
/// popup's class.
pub fn set_base_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], flags: u32) {
	let script = cx.ui.script_path.view().to_vec();
	GamePopup::set_script_text(cx, popup, &script, key, -1, None, flags, None);
}
