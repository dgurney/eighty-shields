// The city screen's lessons of the tutorial, the first time it shows
// (civ3/include/civ3/ui/city_form.h).

#include "civ3/game/image_strings.h"
#include "civ3/engine/window.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/state.h"

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(tutorial_key_shields, tutorial_key_shields, gaddr<const char>, str_tutorial_keys_20.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(tutorial_key_production_button, tutorial_key_production_button, gaddr<const char>, str_tutorial_keys_19.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(tutorial_key_first_city_management, tutorial_key_first_city_management, gaddr<const char>, str_tutorial_keys_18.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(tutorial_key_citizens, tutorial_key_citizens, gaddr<const char>, str_tutorial_keys_21.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::ui {

bool city_screen_lessons(Tutorial self) {
	if (self.given()[Tutorial::first_city_management]) return false;
	const CityForm form = civ3::the_city_form();
	const TutorialScreen screen = the_tutorial_screen();
	const GamePopup lesson_popup = screen.lesson_popup();
	const Popup popup = lesson_popup.popup();
	// A lesson: its text from text\tutorial.txt shown where the tutorial
	// runs, while its flag of what shows is set; `before` what it does
	// before the show.
	const auto lesson = [&](auto before) {
		if (!self.on()) return;
		const gaddr<const char> file = civ3::image_strings::tutorial_file().get();
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), gaddr<const char>(file), true);
		before(path);
		ui::popup_show(popup, 0, 0);
	};
	const auto text = [&](gaddr<const char> key) {
		return [&, key](gaddr<char> path) {
			ui::popup_set_text_key(popup, path.as<const char>(), gaddr<const char>(key), -1, nullptr, 0u);
		};
	};
	// The screen drawn anew after a lesson: refreshed where it shows, and its
	// citizens.
	const auto redraw = [&] {
		if (civ3::engine::window_shown(form.as<civ3::Window>())) window_refresh(form.as<civ3::Form>());
		city_form_draw_citizens(form);
	};
	const gaddr<const char> first = civ3::image_strings::tutorial_key_first_city_management().get();
	lesson(text(first));
	screen.showing()[0] = 1;
	self.given()[Tutorial::first_city_management] += 1;
	self.city_lessons_given() = 1;
	const gaddr<const char> button = civ3::image_strings::tutorial_key_production_button().get();
	lesson(text(button));
	screen.showing()[0] = 0;
	self.given()[Tutorial::production_button] += 1;
	redraw();
	screen.showing()[1] = 1;
	const gaddr<const char> shields = civ3::image_strings::tutorial_key_shields().get();
	lesson([&](gaddr<char> path) {
		text(shields)(path);
		civ3::engine::window_move(lesson_popup.head().window(), static_cast<uint32_t>(popup.want_x().get()), static_cast<uint32_t>(popup.want_y().get()));
		popup.flags() |= 1;
	});
	screen.showing()[1] = 0;
	self.given()[Tutorial::shields] += 1;
	redraw();
	screen.showing()[2] = 1;
	const gaddr<const char> citizens = civ3::image_strings::tutorial_key_citizens().get();
	lesson([&](gaddr<char> path) {
		ui::popup_form_set_text(popup, path.as<const char>(), gaddr<const char>(citizens), -1, nullptr, 0u, nullptr);
	});
	screen.showing()[2] = 0;
	self.given()[Tutorial::citizens] += 1;
	redraw();
	return true;
}

} // namespace civ3::ui
