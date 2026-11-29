// The screens opened, closed, and refreshed by network messages and steps.
#pragma once

#include "civ3/engine/timer.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/palace_view.h"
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
#include "civ3/ui/mp_waiting.h"

namespace civ3::net::screens {

using NoticePopupView = NoticePopup;

// Parts of the larger UI objects touched by the network screen transitions.
struct MenuScrollLayout {
	uint8_t before_paged[8]; // mp_key_down tests the scroll object's byte at offset 8.
	uint8_t paged;
};

struct MenuScroll : View<MenuScroll, MenuScrollLayout> {
	using View::View;
	CIV3_FIELDS(paged)
};

} // namespace civ3::net::screens
