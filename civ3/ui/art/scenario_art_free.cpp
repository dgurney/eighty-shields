// The interface's art and settings let go of where the scenario's run ends
// (civ3/include/civ3/ui/scenario_art_free.h).

#include "civ3/engine/sprites.h"
#include "civ3/engine/window.h"
#include "civ3/game/prefs.h"
#include "civ3/guest/override.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scenario_art_free.h"

void civ3::ui::advisors_free_art(AdvisorsForm advisors) {
	const Array<Sprite, 96> pictures = advisors.advisor_pictures();
	const Array<Sprite, 10> backgrounds = advisors.background_sprites();
	for (uint32_t i = 0; i < pictures.count; ++i) engine::sprite_release(pictures[i]);
	for (uint32_t i = 0; i < backgrounds.count; ++i) engine::sprite_release(backgrounds[i]);
	for (uint32_t i = 0; i < 8; ++i) {
		const Advisor screen = *advisors.screens()[i];
		if (!screen) continue;
		screen.free_art();
		engine::form_reset((*advisors.screens()[i]).form());
	}
	engine::window_reset(advisors.form().window());
}

void civ3::ui::main_screen_save_scroll_speed(MainScreen screen) {
	prefs::write_int(::civ3::source_literals::str_scroll_speed.ptr().as<const char>(), static_cast<uint32_t>(screen.scroll_speed()), 0);
}

void civ3::ui::combo_art_free() {
	civ3::ui::combo_free_topbar();
	civ3::ui::combo_free_buttons();
}

namespace {

CIV3_GLOBAL(unit_icon_array, unit_icons, civ3::gaddr<civ3::Sprite>);

} // namespace

void civ3::ui::interface_art_free() {
	improvement_art_free();
	// The vector deleting destructor's flags: an array (2), freed (1).
	if (const Sprite icons = *unit_icon_array()) {
		(void)icons.delete_vector(3);
		unit_icon_array() = nullptr;
	}
}
