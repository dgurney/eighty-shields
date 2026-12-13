//! The interface's art and settings let go of where the scenario's run
//! ends.

use civ3_base::literals::source::STR_SCROLL_SPEED;
use civ3_engine::regions::WindowId;
use civ3_game::prefs;

use crate::advisors_form::AdvisorWindow;
use crate::art::interface_art::unload_building_icons;
use crate::engine::form::{GraphicWindow, Window};
use crate::main_screen::Console;
use crate::state::UiCx;

impl AdvisorWindow {
	/// The advisors' pictures and backgrounds released, each screen's art
	/// freed and its form reset, then the advisors' window reset.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		let (pictures, backgrounds) = {
			let advisors = cx.ui.windows.part::<AdvisorWindow>(id);
			(advisors.advisor_pictures, advisors.background_sprites)
		};
		for sprite in pictures.iter().chain(&backgrounds) {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite.0]);
			lent.close(cx.es);
			cx.es.sprites[sprite.0] = lent;
		}
		for i in 0..8 {
			let Some(screen) = cx.ui.windows.part::<AdvisorWindow>(id).screens[i] else {
				continue;
			};
			crate::dispatch::on_advisor_close(cx, screen);
			let screen = cx.ui.windows.part::<AdvisorWindow>(id).screens[i]
				.expect("a screen that frees its art stays");
			GraphicWindow::close(cx, screen);
		}
		Window::reset_window(cx, id);
	}
}

impl Console {
	/// The map's scroll speed written to the preferences.
	pub fn save_scroll_speed(cx: &mut UiCx<'_>, id: WindowId) {
		let speed = cx.ui.windows.part::<Console>(id).scroll_speed;
		prefs::write_int(&mut cx.rules(), STR_SCROLL_SPEED, speed as u32, 0);
	}
}

/// (0x0054a540) The combo boxes' top bars' and buttons' sprites freed.
pub fn combo_art_free(cx: &mut UiCx<'_>) {
	crate::controls::picker::combo_delete_default_top_bar_sprites(cx);
	crate::controls::picker::combo_delete_default_button_sprites(cx);
}

/// (0x0054ba70) The improvements' art destroyed and freed, then the units'
/// icons deleted through their vector deleting destructor (an array, 2;
/// freed, 1).
pub fn interface_art_free(cx: &mut UiCx<'_>) {
	unload_building_icons(cx);
	crate::art::interface_art::unload_unit_icons(cx);
}
