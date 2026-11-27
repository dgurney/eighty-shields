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
template <class V> bool shown(V screen) {
	return civ3::engine::window_shown(screen.template as<Window>()) != 0;
}
template <class V> bool shown(gaddr<V> screen) { return shown(Window(screen.template as<Window>())); }

} // namespace

void receive_rate_change(MpObject, RateChangeMessage message) {
	const int32_t p = message.player();
	const Player pl = player(u32(p));
	// The rate moved and the other of luxury and science, by their index
	// from luxury_rate; tax is the third.
	const uint32_t moved = message.science() ? 1 : 0, other = message.science() ? 0 : 1;
	const auto rate = [&](uint32_t k) { return k ? pl.science_rate() : pl.luxury_rate(); };
	const int32_t cap = civ3::the_scenario().governments()[u32(pl.government())].rate_cap();
	int32_t change = message.change();
	uint32_t sound;
	if (change < 1) {
		const int32_t have = rate(moved);
		int32_t taken = -change;
		if (-have != change && have <= -change) taken = have;
		rate(moved) = have - taken;
		players::recompute_economy(pl);
		pl.tax_rate() += taken;
		players::recompute_economy(pl);
		sound = 0x1f;
	} else {
		const int32_t have = rate(moved);
		if (cap < have + change) change = cap - have;
		rate(moved) = have + change;
		players::recompute_economy(pl);
		if (10 < rate(other) + rate(moved)) {
			rate(other) = 10 - rate(moved);
			players::recompute_economy(pl);
		}
		if (10 < pl.tax_rate() + rate(other) + rate(moved)) {
			pl.tax_rate() = 10 - rate(other) - rate(moved);
			players::recompute_economy(pl);
		}
		sound = 0x20;
	}
	if (p != civ3::the_main_screen().screen_player()) return;
	if (!shown(screens::domestic_advisor())) return;
	civ3::game::play_sound_effect(sound);
	if (shown(screens::domestic_advisor())) ui::window_refresh(screens::domestic_advisor().as<Form>());
}

void receive_city_owner(MpObject, CityOwnerMessage message) {
	const City city = find_city(the_city_list(), message.city());
	if (!city || city.owner() != message.owner()) return;
	game::city_set_governor(city, message.governor());
	game::city_set_build_never(city, message.build_never());
	game::city_set_build_often(city, message.build_often());
}

void receive_specialist_type(MpObject, SpecialistTypeMessage message) {
	const IdList cities = the_city_list();
	const City city = find_city(cities, message.city());
	if (!city) return;
	const Citizen citizen(city.citizens().object(message.citizen()).as<Citizen>());
	if (!citizen) return;
	const int32_t type = message.worker_type();
	citizen.worker_type() = type;
	if (type != civ3::the_scenario().default_citizen()) citizen.mood() = 4;
	cities::recompute_food_and_yields(city);
	const City home = find_city(cities, citizen.city_id());
	if (!home || home.owner() != civ3::the_main_screen().screen_player()) return;
	const Form form = screens::city_form().as<Form>();
	if (shown(form)) ui::window_refresh(form);
}

void receive_expression(MpObject, ExpressionMessage message) {
	const DiplomacyForm form = screens::diplomacy_form();
	if (shown(form)) ui::diplomacy_form_set_expression(form, message.expression().get());
}

} // namespace civ3::net

namespace civ3::ui {

void diplomacy_form_set_expression(DiplomacyForm self, int32_t expression) {
	const int32_t mood = expression == 2 ? 10 : expression == 1 ? 50 : 90;
	leader_art_set_mood(self.leader(), mood);
}

} // namespace civ3::ui

