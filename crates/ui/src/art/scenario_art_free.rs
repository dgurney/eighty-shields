//! The interface's art and settings let go of where the scenario's run
//! ends.

use civ3_base::literals::source::str_scroll_speed;
use civ3_engine::regions::WindowId;
use civ3_game::prefs;

use crate::advisors_form::AdvisorsForm;
use crate::art::interface_art::improvement_art_free;
use crate::engine::form::{Form, Window};
use crate::main_screen::MainScreen;
use crate::state::UiCx;

impl AdvisorsForm {
	/// The advisors' pictures and backgrounds released, each screen's art
	/// freed and its form reset, then the advisors' window reset.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		let (pictures, backgrounds) = {
			let advisors = cx.ui.windows.part::<AdvisorsForm>(id);
			(advisors.advisor_pictures, advisors.background_sprites)
		};
		for sprite in pictures.iter().chain(&backgrounds) {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.release(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		for i in 0..8 {
			let Some(screen) = cx.ui.windows.part::<AdvisorsForm>(id).screens[i] else {
				continue;
			};
			crate::dispatch::free_art(cx, screen);
			let screen = cx.ui.windows.part::<AdvisorsForm>(id).screens[i]
				.expect("a screen that frees its art stays");
			Form::reset_form(cx, screen);
		}
		Window::reset_window(cx, id);
	}
}

impl MainScreen {
	/// The map's scroll speed written to the preferences.
	pub fn save_scroll_speed(cx: &mut UiCx<'_>, id: WindowId) {
		let speed = cx.ui.windows.part::<MainScreen>(id).scroll_speed;
		prefs::write_int(&mut cx.rules(), str_scroll_speed.get(), speed as u32, 0);
	}
}

/// (0x0054a540) The combo boxes' top bars' and buttons' sprites freed.
pub fn combo_art_free(cx: &mut UiCx<'_>) {
	crate::controls::picker::combo_free_topbar(cx);
	crate::controls::picker::combo_free_buttons(cx);
}

/// (0x0054ba70) The improvements' art destroyed and freed, then the units'
/// icons deleted through their vector deleting destructor (an array, 2;
/// freed, 1).
pub fn interface_art_free(cx: &mut UiCx<'_>) {
	improvement_art_free(cx);
	crate::art::interface_art::units_free_icons(cx);
}
