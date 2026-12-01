// The interface's art and settings let go of where the scenario's run ends
// (civ3/include/civ3/ui/scenario_art_free.h).

#include "civ3/game/state.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window.h"
#include "civ3/game/prefs.h"
#include "civ3/exe_names.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scenario_art_free.h"
#include "civ3/ui/state.h"

void civ3::AdvisorsForm::free_art() {
	AdvisorsForm* advisors = this;
	auto& pictures = advisors->advisor_pictures;
	auto& backgrounds = advisors->background_sprites;
	for (uint32_t i = 0; i < std::size(pictures); ++i) pictures[i].release();
	for (uint32_t i = 0; i < std::size(backgrounds); ++i) backgrounds[i].release();
	for (uint32_t i = 0; i < 8; ++i) {
		Advisor* screen = advisors->screens[i];
		if (!screen) continue;
		screen->free_art();
		(*advisors->screens[i]).Form::reset_form();
	}
	advisors->Window::reset_window();
}

void civ3::MainScreen::save_scroll_speed() {
	MainScreen* screen = this;
	prefs::write_int(civ3::game_state, ::civ3::source_literals::str_scroll_speed.ptr(), static_cast<uint32_t>(screen->scroll_speed), 0);
}

void civ3::ui::combo_art_free() {
	civ3::ui::combo_free_topbar();
	civ3::ui::combo_free_buttons();
}

namespace {

} // namespace

void civ3::ui::interface_art_free() {
	improvement_art_free();
	// The vector deleting destructor's flags: an array (2), freed (1).
	if (Sprite* icons = civ3::the_unit_icons()) {
		(void)icons->delete_with(3);
		civ3::the_unit_icons() = nullptr;
	}
}
