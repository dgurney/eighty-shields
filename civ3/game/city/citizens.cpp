// Citizen* queries, resistance, assimilation, and tooltips.

#include "civ3/source_literals.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <functional>

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::IdList;

int32_t count_if(City* city, const std::function<bool(Citizen*)>& counts) {
	IdList* zs = &city->citizens;
	int32_t n = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z = civ3::find_citizen(zs, i);
		if (z && counts(z)) ++n;
	}
	return n;
}

constexpr int32_t percent = 100;

int32_t culture_total(civ3::GameState& rules_state, int32_t player) {
	return civ3::player(rules_state, player)->culture.total;
}
int32_t nation(civ3::GameState& rules_state, Citizen* z) {
	auto& civ = rules_state.scenario.civilizations[z->race];
	return civ.player(rules_state);
}
int32_t owner_of(civ3::GameState& rules_state, Citizen* z) {
	return static_cast<City*>(rules_state.city_list.object(z->city_id))->owner;
}
int32_t draw(civ3::GameState& rules_state, int32_t n) {
	return static_cast<int32_t>(rules_state.game.random.draw(n) & 0xFFFF);
}

} // namespace

bool civ3::Citizen::is_specialist(civ3::GameState& rules_state) {
	Citizen* z = this;
	return z->worker_type != rules_state.scenario.default_citizen;
}

uint8_t civ3::Citizen::update_resistance(civ3::GameState& rules_state, bool first) {
	Citizen* z = this;
	bool resists = false;
	if (z->owner_turn != -1 && z->owner_race >= 0) {
		const int32_t p = nation(rules_state, z), owner = owner_of(rules_state, z);
		if (civ3::player(rules_state, p)->city_count > 0 && civ3::player(rules_state, owner)->at_war[p]) {
			const int32_t level = culture::opinion(rules_state, &rules_state.unknown_00a2a7e8, culture_total(rules_state, owner), culture_total(rules_state, p));
			biq::Culture* record = &rules_state.scenario.cultures[level];
			const int32_t chance = first ? record->initial_resistance_chance : record->continued_resistance_chance;
			const int32_t modifier = civ3::scenario::government(rules_state, civ3::player(rules_state, owner)->government)->relations[
				civ3::player(rules_state, p)->government].resistance_modifier;
			resists = draw(rules_state, percent) < modifier + chance;
		}
	}
	z->set_resisting(rules_state, resists);
	return z->status;
}

bool civ3::Citizen::assimilate(civ3::GameState& rules_state) {
	Citizen* z = this;
	if (z->owner_turn == -1 || z->owner_race < 0) return false;
	const int32_t p = nation(rules_state, z), owner = owner_of(rules_state, z);
	if (z->status) return false;
	const int32_t turn = rules_state.game.turn;
	if (turn - z->owner_turn <= z->owner_turn - z->race_turn) return false;
	if (culture_total(rules_state, owner) <= culture_total(rules_state, p)) return false;
	if (draw(rules_state, percent) >= civ3::scenario::government(rules_state, civ3::player(rules_state, owner)->government)->assimilation) return false;
	z->race = z->owner_race;
	z->race_turn = rules_state.game.turn;
	z->owner_race = -1;
	z->owner_turn = -1;
	return true;
}

int32_t civ3::City::resisting_citizens(int32_t race) {
	City* city = this;
	return count_if(city, [&](Citizen* z) { return z->status != 0 && (race == -1 || z->race == race); });
}

int32_t civ3::City::citizen_count() {
	City* city = this;
	return count_if(city, [](Citizen*) { return true; });
}

int32_t civ3::City::count_citizens_of_race(int32_t race) {
	City* city = this;
	return count_if(city, [&](Citizen* z) { return z->race == race; });
}

int32_t civ3::City::specialists_of(civ3::GameState& rules_state, int32_t worker_type) {
	City* city = this;
	return count_if(city, [&](Citizen* z) {
		return z->is_specialist(rules_state) && z->worker_type == worker_type;
	});
}

int32_t civ3::City::citizens_in_mood(int32_t mood) {
	City* city = this;
	return count_if(city, [&](Citizen* z) { return z->mood == mood; });
}

int32_t civ3::City::idle_workers(civ3::GameState& rules_state) {
	City* city = this;
	return count_if(city, [&](Citizen* z) {
		return z->status == 0 && !z->is_specialist(rules_state) && z->tile == 0;
	});
}

Citizen* civ3::City::worker_of_tile(civ3::GameState& rules_state, uint32_t tile) {
	City* city = this;
	IdList* zs = &city->citizens;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (z && !z->status && !z->is_specialist(rules_state) && uint32_t{z->tile} == tile) return z;
	}
	return nullptr;
}

double civ3::City::nationals_share(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t race = civ3::player(rules_state, city->owner)->race;
	const int32_t nationals = count_if(city, [&](Citizen* z) { return z->race == race; });
	const int32_t all = count_if(city, [](Citizen*) { return true; });
	if (all <= 0) return static_cast<double>(::civ3::source_literals::float_1.get());
	return static_cast<double>(nationals) / static_cast<double>(all);
}
