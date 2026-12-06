//! The city screen's lessons of the tutorial, the first time it shows.

use civ3_base::literals::Text;
use civ3_game::image_strings::{
	str_tutorial_keys_18, str_tutorial_keys_19, str_tutorial_keys_20, str_tutorial_keys_21,
};
use civ3_game::scenario::Scenario;
use civ3_game::tutorial::Tutorial;

use crate::city::city_form_methods::city_form;
use crate::city_form::CityForm;
use crate::controls::window::window_refresh;
use crate::engine::form::Window;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

/// The lessons' keys in text\tutorial.txt, writable globals that only
/// their initial values fill.
const tutorial_key_shields: Text = str_tutorial_keys_20;
const tutorial_key_production_button: Text = str_tutorial_keys_19;
const tutorial_key_first_city_management: Text = str_tutorial_keys_18;
const tutorial_key_citizens: Text = str_tutorial_keys_21;

/// A lesson's text from text\tutorial.txt, which `lesson` sets on its
/// popup before the show.
#[derive(Clone, Copy)]
enum Lesson {
	/// Popup::set_text_key's.
	Key(Text),
	/// The same, the popup then moved to where it wants to be and its
	/// flags' 1 set.
	Placed(Text),
	/// Popup::form_set_text's.
	Form(Text),
}

/// The tutorial's lessons of the city screen, the first time it shows
/// (0x005b18c0, `this` the game's tutorial): whether it was the first time.
pub fn city_screen_lessons(cx: &mut UiCx<'_>) -> bool {
	if cx.gs.tutorial.given[Tutorial::first_city_management as usize] != 0 {
		return false;
	}
	let form = city_form(cx);
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	// A lesson: its text from text\tutorial.txt shown where the tutorial
	// runs, while its flag of what shows is set.
	let lesson = |cx: &mut UiCx<'_>, text: Lesson| {
		if cx.gs.tutorial.on == 0 {
			return;
		}
		let file = cx.gs.tutorial_file.get();
		let path = Scenario::resolve(&mut cx.rules(), file, true).to_vec();
		match text {
			Lesson::Key(key) => {
				Popup::set_text_key(cx, popup, &path, key.get(), -1, None, 0);
			}
			Lesson::Placed(key) => {
				Popup::set_text_key(cx, popup, &path, key.get(), -1, None, 0);
				let (x, y) = {
					let p = cx.ui.windows.part::<Popup>(popup);
					(p.want_x, p.want_y)
				};
				let head = cx.ui.windows.part::<GamePopup>(popup).head.id;
				Window::r#move(cx, head, x as u32, y as u32);
				let flags = Popup::flags(cx, popup);
				Popup::set_flags(cx, popup, flags | 1);
			}
			Lesson::Form(key) => {
				Popup::form_set_text(cx, popup, &path, key.get(), -1, None, 0, None);
			}
		}
		Popup::show(cx, popup, 0, None);
	};
	// The screen drawn anew after a lesson: refreshed where it shows, and
	// its citizens.
	let redraw = |cx: &mut UiCx<'_>| {
		if Window::shown(cx, form) != 0 {
			window_refresh(cx, form);
		}
		CityForm::draw_citizens(cx, form);
	};
	lesson(cx, Lesson::Key(tutorial_key_first_city_management));
	cx.ui.tutorial_screen.showing[0] = 1;
	cx.gs.tutorial.given[Tutorial::first_city_management as usize] += 1;
	cx.gs.tutorial.city_lessons_given = 1;
	lesson(cx, Lesson::Key(tutorial_key_production_button));
	cx.ui.tutorial_screen.showing[0] = 0;
	cx.gs.tutorial.given[Tutorial::production_button as usize] += 1;
	redraw(cx);
	cx.ui.tutorial_screen.showing[1] = 1;
	lesson(cx, Lesson::Placed(tutorial_key_shields));
	cx.ui.tutorial_screen.showing[1] = 0;
	cx.gs.tutorial.given[Tutorial::shields as usize] += 1;
	redraw(cx);
	cx.ui.tutorial_screen.showing[2] = 1;
	lesson(cx, Lesson::Form(tutorial_key_citizens));
	cx.ui.tutorial_screen.showing[2] = 0;
	cx.gs.tutorial.given[Tutorial::citizens as usize] += 1;
	redraw(cx);
	true
}
