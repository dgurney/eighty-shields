//! The city screen's lessons of the tutorial, the first time it shows.

use civ3_base::literals::Text;
use civ3_game::image_strings::{
	STR_TUTORIAL_KEYS_18, STR_TUTORIAL_KEYS_19, STR_TUTORIAL_KEYS_20, STR_TUTORIAL_KEYS_21,
};
use civ3_game::scenario::Scenario;
use civ3_game::tutorial::Civ3Tutorial;

use crate::city::city_form_methods::city_form;
use crate::city_form::CityManagementWindow;
use crate::controls::window::window_redraw;
use crate::engine::form::Window;
use crate::popup::{BasePopup, GamePopup};
use crate::state::UiCx;

/// The lessons' keys in text\tutorial.txt, writable globals that only
/// their initial values fill.
const TUTORIAL_KEY_SHIELDS: Text = STR_TUTORIAL_KEYS_20;
const TUTORIAL_KEY_PRODUCTION_BUTTON: Text = STR_TUTORIAL_KEYS_19;
const TUTORIAL_KEY_FIRST_CITY_MANAGEMENT: Text = STR_TUTORIAL_KEYS_18;
const TUTORIAL_KEY_CITIZENS: Text = STR_TUTORIAL_KEYS_21;

/// A lesson's text from text\tutorial.txt, which `lesson` sets on its
/// popup before the show.
#[derive(Clone, Copy)]
enum Lesson {
	/// BasePopup::set_text_key's.
	Key(Text),
	/// The same, the popup then moved to where it wants to be and its
	/// flags' 1 set.
	Placed(Text),
	/// BasePopup::form_set_text's.
	Form(Text),
}

/// The tutorial's lessons of the city screen, the first time it shows
/// (0x005b18c0, `this` the game's tutorial): whether it was the first time.
pub fn city_screen_lessons(cx: &mut UiCx<'_>) -> bool {
	if cx.gs.tutorial.given[Civ3Tutorial::FIRST_CITY_MANAGEMENT as usize] != 0 {
		return false;
	}
	let form = city_form(cx);
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	// A lesson: its text from text\tutorial.txt shown where the tutorial
	// runs, while its flag of what shows is set.
	let lesson = |cx: &mut UiCx<'_>, text: Lesson| {
		if cx.gs.tutorial.active == 0 {
			return;
		}
		let file = cx.gs.tutorial_file.get();
		let path = Scenario::resolve(&mut cx.rules(), file, true).to_vec();
		match text {
			Lesson::Key(key) => {
				BasePopup::set_text_key(cx, popup, &path, key.get(), -1, None, 0);
			}
			Lesson::Placed(key) => {
				BasePopup::set_text_key(cx, popup, &path, key.get(), -1, None, 0);
				let (x, y) = {
					let p = cx.ui.windows.part::<BasePopup>(popup);
					(p.want_x, p.want_y)
				};
				let head = cx.ui.windows.part::<GamePopup>(popup).head.id;
				Window::r#move(cx, head, x as u32, y as u32);
				let flags = BasePopup::flags(cx, popup);
				BasePopup::set_flags(cx, popup, flags | 1);
			}
			Lesson::Form(key) => {
				BasePopup::form_set_text(cx, popup, &path, key.get(), -1, None, 0, None);
			}
		}
		BasePopup::exec(cx, popup, 0, None);
	};
	// The screen drawn anew after a lesson: refreshed where it shows, and
	// its citizens.
	let redraw = |cx: &mut UiCx<'_>| {
		if Window::shown(cx, form) != 0 {
			window_redraw(cx, form);
		}
		CityManagementWindow::draw_citizens(cx, form);
	};
	lesson(cx, Lesson::Key(TUTORIAL_KEY_FIRST_CITY_MANAGEMENT));
	cx.ui.tutorial_screen.showing[0] = 1;
	cx.gs.tutorial.given[Civ3Tutorial::FIRST_CITY_MANAGEMENT as usize] += 1;
	cx.gs.tutorial.city_lessons_given = 1;
	lesson(cx, Lesson::Key(TUTORIAL_KEY_PRODUCTION_BUTTON));
	cx.ui.tutorial_screen.showing[0] = 0;
	cx.gs.tutorial.given[Civ3Tutorial::PRODUCTION_BUTTON as usize] += 1;
	redraw(cx);
	cx.ui.tutorial_screen.showing[1] = 1;
	lesson(cx, Lesson::Placed(TUTORIAL_KEY_SHIELDS));
	cx.ui.tutorial_screen.showing[1] = 0;
	cx.gs.tutorial.given[Civ3Tutorial::SHIELDS as usize] += 1;
	redraw(cx);
	cx.ui.tutorial_screen.showing[2] = 1;
	lesson(cx, Lesson::Form(TUTORIAL_KEY_CITIZENS));
	cx.ui.tutorial_screen.showing[2] = 0;
	cx.gs.tutorial.given[Civ3Tutorial::CITIZENS as usize] += 1;
	redraw(cx);
	true
}
