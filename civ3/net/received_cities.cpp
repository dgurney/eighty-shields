// The handlers of the network game's received messages of cities, of a
// player's rates and of the diplomacy screen
// (civ3/include/civ3/net/received.h).

#include "civ3/net/screen_views.h"
#include "civ3/game/native/city_governor_settings.h"
#include "civ3/game/audio.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/received.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/leader_art.h"


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }

} // namespace

void receive_rate_change(rc::Cpu& c, MpObject, RateChangeMessage message) {
	const int32_t p = message.player();
	const Player pl = player(c, u32(p));
	// The rate moved and the other of luxury and science, by their index
	// from luxury_rate; tax is the third.
	const uint32_t moved = message.science() ? 1 : 0, other = message.science() ? 0 : 1;
	const auto rate = [&](uint32_t k) { return k ? pl.science_rate() : pl.luxury_rate(); };
	const int32_t cap = civ3::the_scenario(c).governments()[u32(pl.government())].rate_cap();
	int32_t change = message.change();
	uint32_t sound;
	if (change < 1) {
		const int32_t have = rate(moved);
		int32_t taken = -change;
		if (-have != change && have <= -change) taken = have;
		rate(moved) = have - taken;
		direct<players::recompute_economy>(c, pl);
		pl.tax_rate() += taken;
		direct<players::recompute_economy>(c, pl);
		sound = 0x1f;
	} else {
		const int32_t have = rate(moved);
		if (cap < have + change) change = cap - have;
		rate(moved) = have + change;
		direct<players::recompute_economy>(c, pl);
		if (10 < rate(other) + rate(moved)) {
			rate(other) = 10 - rate(moved);
			direct<players::recompute_economy>(c, pl);
		}
		if (10 < pl.tax_rate() + rate(other) + rate(moved)) {
			pl.tax_rate() = 10 - rate(other) - rate(moved);
			direct<players::recompute_economy>(c, pl);
		}
		sound = 0x20;
	}
	if (p != civ3::the_main_screen(c).screen_player()) return;
	if (!shown(c, screens::domestic_advisor(c))) return;
	civ3::direct<civ3::game::play_sound_effect>(c, sound);
	if (shown(c, screens::domestic_advisor(c))) direct<ui::window_refresh>(c, screens::domestic_advisor(c).as<Form>());
}

void receive_city_owner(rc::Cpu& c, MpObject, CityOwnerMessage message) {
	const City city = find_city(the_city_list(c), message.city());
	if (!city || city.owner() != message.owner()) return;
	direct<game::city_set_governor>(c, city, message.governor());
	direct<game::city_set_build_never>(c, city, message.build_never());
	direct<game::city_set_build_often>(c, city, message.build_often());
}

void receive_specialist_type(rc::Cpu& c, MpObject, SpecialistTypeMessage message) {
	const IdList cities = the_city_list(c);
	const City city = find_city(cities, message.city());
	if (!city) return;
	const Citizen citizen(c, city.citizens().object(message.citizen()).as<Citizen>());
	if (!citizen) return;
	const int32_t type = message.worker_type();
	citizen.worker_type() = type;
	if (type != civ3::the_scenario(c).default_citizen()) citizen.mood() = 4;
	direct<cities::recompute_food_and_yields>(c, city);
	const City home = find_city(cities, citizen.city_id());
	if (!home || home.owner() != civ3::the_main_screen(c).screen_player()) return;
	const Form form = screens::city_form(c).as<Form>();
	if (shown(c, form)) direct<ui::window_refresh>(c, form);
}

void receive_expression(rc::Cpu& c, MpObject, ExpressionMessage message) {
	const DiplomacyForm form = screens::diplomacy_form(c);
	if (shown(c, form)) direct<ui::diplomacy_form_set_expression>(c, form, message.expression().get());
}

} // namespace civ3::net

namespace civ3::ui {

void diplomacy_form_set_expression(rc::Cpu& c, DiplomacyForm self, int32_t expression) {
	const int32_t mood = expression == 2 ? 10 : expression == 1 ? 50 : 90;
	direct<leader_art_set_mood>(c, self.leader(), mood);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_receive_rate_change, civ3::net::receive_rate_change);
CIV3_ADAPTER(mp_receive_city_owner, civ3::net::receive_city_owner);
CIV3_ADAPTER(mp_receive_specialist_type, civ3::net::receive_specialist_type);
CIV3_ADAPTER(mp_receive_expression, civ3::net::receive_expression);
CIV3_ADAPTER(diplomacy_form_set_expression, civ3::ui::diplomacy_form_set_expression);
