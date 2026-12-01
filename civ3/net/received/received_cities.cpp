// The handlers of the network game's received messages of cities, of a
// player's rates and of the diplomacy screen
// (civ3/include/civ3/net/received.h).

#include "civ3/net/screens.h"
#include "civ3/net/senders.h"
#include "civ3/game/city.h"
#include "civ3/game/audio.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/received.h"

#include "civ3/game/biq/government.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::net {

namespace {

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_rate_change(net::RateChangeMessage* message) {
	const int32_t p = message->player;
	Player* pl = player(civ3::game_state, p);
	// The rate moved and the other of luxury and science, by their index
	// from luxury_rate; tax is the third.
	const uint32_t moved = message->science ? 1 : 0, other = message->science ? 0 : 1;
	const auto rate = [&](uint32_t k) -> auto& { return k ? pl->science_rate : pl->luxury_rate; };
	const int32_t cap = civ3::the_scenario().governments[pl->government].rate_cap;
	int32_t change = message->change;
	uint32_t sound;
	if (change < 1) {
		const int32_t have = rate(moved);
		int32_t taken = -change;
		if (-have != change && have <= -change) taken = have;
		rate(moved) = have - taken;
		pl->recompute_economy(civ3::game_state);
		pl->tax_rate += taken;
		pl->recompute_economy(civ3::game_state);
		sound = 0x1f;
	} else {
		const int32_t have = rate(moved);
		if (cap < have + change) change = cap - have;
		rate(moved) = have + change;
		pl->recompute_economy(civ3::game_state);
		if (10 < rate(other) + rate(moved)) {
			rate(other) = 10 - rate(moved);
			pl->recompute_economy(civ3::game_state);
		}
		if (10 < pl->tax_rate + rate(other) + rate(moved)) {
			pl->tax_rate = 10 - rate(other) - rate(moved);
			pl->recompute_economy(civ3::game_state);
		}
		sound = 0x20;
	}
	if (p != civ3::the_main_screen().screen_player) return;
	if (!civ3::engine::is_window_shown(&the_domestic_advisor())) return;
	civ3::game::play_sound_effect(civ3::game_state, sound);
	if (civ3::engine::is_window_shown(&the_domestic_advisor())) ui::window_refresh(static_cast<Form*>(&the_domestic_advisor()));
}

void civ3::MpObject::receive_city_owner(net::CityOwnerMessage* message) {
	City* city = find_city(&the_city_list(), message->city);
	if (!city || city->owner != message->owner) return;
	city->set_governor(message->governor);
	city->set_build_never(message->build_never);
	city->set_build_often(message->build_often);
}

void civ3::MpObject::receive_specialist_type(net::SpecialistTypeMessage* message) {
	IdList* cities = &the_city_list();
	City* city = find_city(cities, message->city);
	if (!city) return;
	Citizen* citizen(static_cast<Citizen*>(city->citizens.object(message->citizen)));
	if (!citizen) return;
	const int32_t type = message->worker_type;
	citizen->worker_type = type;
	if (type != civ3::the_scenario().default_citizen) citizen->mood = 4;
	city->recompute_food_and_yields(civ3::game_state);
	City* home = find_city(cities, citizen->city_id);
	if (!home || home->owner != civ3::the_main_screen().screen_player) return;
	Form* form = static_cast<Form*>(&the_city_form());
	if (civ3::engine::is_window_shown(form)) ui::window_refresh(form);
}

void civ3::MpObject::receive_expression(net::ExpressionMessage* message) {
	DiplomacyForm* form = &the_diplomacy_form();
	if (civ3::engine::is_window_shown(form)) form->set_expression(message->expression);
}

void civ3::DiplomacyForm::set_expression(int32_t expression) {
	DiplomacyForm* self = this;
	const int32_t mood = expression == 2 ? 10 : expression == 1 ? 50 : 90;
	self->leader.set_mood(mood);
}

