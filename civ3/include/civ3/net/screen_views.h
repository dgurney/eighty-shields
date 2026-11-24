// The screens opened, closed, and refreshed by network messages and steps.
#pragma once

#include "civ3/engine/timer.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/palace.h"
#include "civ3/net/poll.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/victory_status.h"

namespace civ3::net::screens {

CIV3_GLOBAL(advisors, advisors, AdvisorsForm);
CIV3_GLOBAL(city_form, city_form, CityForm);
CIV3_GLOBAL(civilopedia, civilopedia, Civilopedia);
CIV3_GLOBAL(diplomacy_form, diplomacy_form, DiplomacyForm);
CIV3_GLOBAL(demographics, demographics, Demographics);
CIV3_GLOBAL(governor, governor, Governor);
CIV3_GLOBAL(victory_status, victory_status, VictoryStatus);
CIV3_GLOBAL(palace_view, palace_view, PalaceView);
CIV3_GLOBAL(mp_wait_dialog, mp_wait_dialog, MpWaitDialog);
CIV3_GLOBAL(map_view, map_view, MapView);
CIV3_GLOBAL(map_renderer, map_renderer, MapRenderer);
CIV3_GLOBAL(era_splash, era_splash, Form);
CIV3_GLOBAL(aerial_view, aerial_view, Form);
CIV3_GLOBAL(spaceship_screen, spaceship_screen, Form);
CIV3_GLOBAL(wonder_movie, wonder_movie, Form);
CIV3_GLOBAL(wonders_screen, wonders_screen, Form);
CIV3_GLOBAL(domestic_advisor, domestic_advisor, Form);
CIV3_GLOBAL(right_click_menu, right_click_menu, Form);
CIV3_GLOBAL(espionage_screen, espionage_screen, Form);
CIV3_GLOBAL(preferences_screen, preferences_screen, Form);
using NoticePopupView = NoticePopup;
CIV3_GLOBAL(notice_popup, notice_popup, NoticePopup);
CIV3_GLOBAL(turn_panel_1, turn_panel_1, Form);
CIV3_GLOBAL(turn_panel_2, turn_panel_2, Form);
CIV3_GLOBAL(turn_panel_3, turn_panel_3, Form);
CIV3_GLOBAL(game_menu, game_menu, Form);

// Parts of the larger UI objects touched by the network screen transitions.
struct EspionageStatusLayout {
	uint8_t before_selected[ui::EspionageScreen::selected];
	int32_t selected;
	uint8_t before_restart[ui::EspionageScreen::restart - ui::EspionageScreen::selected - sizeof(int32_t)];
	uint8_t restart;
	uint8_t before_open[ui::EspionageScreen::open - ui::EspionageScreen::restart - 1];
	uint8_t open;
};
static_assert(offsetof(EspionageStatusLayout, restart) == ui::EspionageScreen::restart);
static_assert(offsetof(EspionageStatusLayout, open) == ui::EspionageScreen::open);

struct EspionageStatus : View<EspionageStatus, EspionageStatusLayout> {
	using View::View;
	CIV3_FIELDS(selected, restart, open)
};
CIV3_GLOBAL(espionage_status, espionage_screen, EspionageStatus);

struct MenuScrollLayout {
	uint8_t before_paged[8]; // mp_key_down tests the scroll object's byte at offset 8.
	uint8_t paged;
};

struct MenuScroll : View<MenuScroll, MenuScrollLayout> {
	using View::View;
	CIV3_FIELDS(paged)
};
CIV3_GLOBAL(menu_scroll, right_click_menu_scroll, MenuScroll);

struct WindowModalStateLayout {
	uint8_t before_count[ui::window_state::modal_count];
	uint32_t count;
};

struct WindowModalState : View<WindowModalState, WindowModalStateLayout> {
	using View::View;
	CIV3_FIELDS(count)
};
CIV3_GLOBAL(modal_state, ui_defaults, WindowModalState);

} // namespace civ3::net::screens
