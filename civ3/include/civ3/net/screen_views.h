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
CIV3_GLOBAL_ALIAS(civilopedia_column_scroll, civilopedia, civilopedia(::civ3::GlobalMemory{}).native().column_scroll);
CIV3_GLOBAL_ALIAS(civilopedia_row_scroll, civilopedia, civilopedia(::civ3::GlobalMemory{}).native().row_scroll);
CIV3_GLOBAL(diplomacy_form, diplomacy_form, DiplomacyForm);
CIV3_GLOBAL(demographics, demographics, Demographics);
CIV3_GLOBAL(governor, governor, Governor);
CIV3_GLOBAL_ALIAS(governor_city, governor, governor(::civ3::GlobalMemory{}).native().city);
CIV3_GLOBAL(victory_status, victory_status, VictoryStatus);
CIV3_GLOBAL(palace_view, palace_view, PalaceView);
CIV3_GLOBAL(mp_wait_dialog, mp_wait_dialog, MpWaitDialog);
CIV3_GLOBAL(map_view, map_view, MapView);
CIV3_GLOBAL(map_renderer, map_renderer, MapRenderer);
CIV3_GLOBAL_ALIAS(clean_map_bits, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().flags);
CIV3_GLOBAL_ALIAS(map_city_shown, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().city);
CIV3_GLOBAL_ALIAS(map_grid_shown, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().grid);
CIV3_GLOBAL_ALIAS(map_range, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().range);
CIV3_GLOBAL_ALIAS(map_range_shown, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().range_shown);
CIV3_GLOBAL_ALIAS(map_range_x, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().range_x);
CIV3_GLOBAL_ALIAS(map_range_y, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().range_y);
CIV3_GLOBAL_ALIAS(map_screen_rect, map_renderer, map_renderer(::civ3::GlobalMemory{}).native().area_left);
CIV3_GLOBAL(era_splash, era_splash, Form);
CIV3_GLOBAL(aerial_view, aerial_view, Form);
CIV3_GLOBAL(spaceship_screen, spaceship_screen, Form);
CIV3_GLOBAL(wonder_movie, wonder_movie, Form);
CIV3_GLOBAL(wonders_screen, wonders_screen, Form);
CIV3_GLOBAL(domestic_advisor, domestic_advisor, Form);
CIV3_GLOBAL(right_click_menu, right_click_menu, Form);
CIV3_GLOBAL(espionage_screen, espionage_screen, ui::EspionageState);
CIV3_GLOBAL(preferences_screen, preferences_screen, Form);
using NoticePopupView = NoticePopup;
CIV3_GLOBAL(notice_popup, notice_popup, NoticePopup);
CIV3_GLOBAL(turn_panel_1, turn_panel_1, Form);
CIV3_GLOBAL(turn_panel_2, turn_panel_2, Form);
CIV3_GLOBAL(turn_panel_3, turn_panel_3, Form);
CIV3_GLOBAL(game_menu, game_menu, Form);

// Parts of the larger UI objects touched by the network screen transitions.
struct MenuScrollLayout {
	uint8_t before_paged[8]; // mp_key_down tests the scroll object's byte at offset 8.
	uint8_t paged;
};

struct MenuScroll : View<MenuScroll, MenuScrollLayout> {
	using View::View;
	CIV3_FIELDS(paged)
};
CIV3_GLOBAL(menu_scroll, right_click_menu_scroll, MenuScroll);

} // namespace civ3::net::screens
