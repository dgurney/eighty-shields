// The AI's evaluations of a player (civ3/include/civ3/game/player.h): a
// government's value and the
// best government, the government's update when its timer runs out and
// the turn's revolution and mobilization, a tech's value and the research
// it suggests, and the value of another player's map. The person's
// players go through them too where the person asks the advisors.
//
#include "civ3/game/source_literals.h"
#include "civ3/net/state.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/source_literals.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"

#include <climits>

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_0001, float, 0x1.a36e2e0000000p-14f);
CIV3_LITERAL(float_1_5_b, float, 0x1.8000000000000p+0f);

} // namespace source_literals
} // namespace

namespace {

using civ3::Map;
using civ3::Player;
using civ3::Tile;
namespace biq = civ3::biq;
// The government's kinds of war weariness: none, and high.
constexpr int32_t weariness_none = 0, weariness_high = 2;
// The war weariness above which a government of high weariness is out.
constexpr int32_t weariness_too_high = 90;
// The war weariness toward one player of each of the three levels.
constexpr int32_t weary_low = 30, weary_medium = 60, weary_high = 120;
// The civilizations' trait of short anarchy [guess: religious] (as
// player_government.cpp), and the one that a unit's value asks for
// [guess: militaristic].
constexpr uint32_t trait_short_anarchy = 4, trait_military = 0;
// The turns until the next change of government, and the chance of a
// revolution at a turn's start, by its 1 in n.
constexpr int32_t government_wait = 16, revolution_chance = 0x40;
// The tech's flag of mobilization's, and the aggression above which an AI
// mobilizes.
constexpr uint32_t tech_flag_mobilize = 0x20;
constexpr int32_t mobilize_above = 0x20;
// The TECH flags that the value reads, by what they add.
constexpr uint32_t tech_flag_no_era = 0x20000, tech_flag_untradeable = 0x80000;
// The game's flag of the spaceship's victory [guess], under which the
// spaceship's parts count.
constexpr uint32_t game_flag_spaceship = 2;
// The BLDG characteristic of a wonder, and the flags that count more.
constexpr uint32_t building_wonder = 4, building_flags_extra = 0x1800;
// The PRTO strategies of offence and defence, and of the naval transport.
constexpr uint32_t strategy_offence = 1, strategy_defence = 2, strategy_naval_transport = 0x400;
// The worker jobs: the TFRM records, always 13.
constexpr int32_t worker_jobs = 13;
// The affinity above which the tech's value is half again as much, and
// from which its flag of no era halves it no more.
constexpr int32_t affinity_whole = 100, affinity_high = 90;
// The most players a tech's value is shared among.
constexpr int32_t most_researchers = 4;
// The value's least.
constexpr int32_t least_value = 10;

bool has_trait(civ3::GameState& rules_state, Player* p, uint32_t trait) {
	return static_cast<uint8_t>(civ3::scenario::civilization(rules_state, p->race)->has_trait(static_cast<int32_t>(trait))) != 0;
}
int32_t affinity(civ3::GameState& rules_state, uint32_t ours, uint32_t theirs) {
	return rules_state.scenario.flavors->affinity(ours, theirs);
}
// The war weariness toward one player's divisor of a change of
// government's chance, or the factor of the government's value, by the
// level of weariness and the government's kind.
int32_t weariness_step(int32_t weariness, int32_t low, int32_t medium, int32_t high) {
	if (weariness > weary_high) return high;
	if (weariness > weary_medium) return medium;
	if (weariness > weary_low) return low;
	return 0;
}

} // namespace

// The value of a government for the AI: its tile penalty and trade bonus,
// corruption and police by its cities, less its upkeep of units and
// improvements and the war weariness it would suffer, scaled by the
// civilization's favourite and shunned governments.
int32_t civ3::Player::government_value(civ3::GameState& rules_state, int32_t gov) {
	Player* p = this;
	biq::Government* g = civ3::scenario::government(rules_state, gov);
	if (g->war_weariness == weariness_high && p->war_weariness(rules_state) >= weariness_too_high) return INT32_MIN;
	const auto cities = [&](int32_t k) { return p->city_count * k; };
	int32_t v = 0;
	if (g->tile_penalty == 0) v = cities(8);
	if (g->trade_bonus != 0) v = v + cities(8);
	switch (g->corruption) {
	case 0: v = v + cities(12); break;
	case 1: v = v + cities(8); break;
	case 2: v = v + cities(4); break;
	case 3: v = v + cities(2); break;
	case 5: v = v + cities(4); break;
	default: break;
	}
	const int32_t count = p->city_count;
	const int32_t police = g->military_police_limit;
	const int32_t units = p->units_maintenance(rules_state, gov);
	const int32_t improvements = p->improvements_maintenance(rules_state, gov);
	v = v + police * count - units - improvements;
	if (const int32_t kind = g->war_weariness; kind != weariness_none) {
		const bool high = kind == weariness_high;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !p->at_war[q]) continue;
			const int32_t step = weariness_step(p->unknown_cb0[q], high ? 4 : 2, high ? 8 : 4, high ? 16 : 8);
			v = v - step * p->city_count;
		}
	}
	biq::Civilization* civ = civ3::scenario::civilization(rules_state, p->race);
	if (civ->favourite_government == gov) v = (v > 0 ? v * 9 : v * 7) / 8;
	if (civ->shunned_government == gov) v = (v > 0 ? v * 7 : v * 9) / 8;
	return v;
}

// The original keeps the best government in the slot that `push ecx`
// reserves.
int32_t civ3::Player::best_government(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t best = -1, value = INT32_MIN;
	for (int32_t gov = 0; gov < rules_state.scenario.government_count; ++gov) {
		if (gov == rules_state.scenario.transition_government) continue;
		if (!p->has_tech(rules_state, civ3::scenario::government(rules_state, gov)->required_tech)) continue;
		const int32_t v = p->government_value(rules_state, gov);
		if (v > value) value = v, best = gov;
	}
	return best;
}

// A new government where the timer has run out, then the timer again: the
// civilization's trait is asked twice, the second time only where the first
// said no, so its 8 turns never apply.
void civ3::Player::update_government(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->government_timer >= 1 || p->government == rules_state.scenario.transition_government) return;
	const int32_t best = static_cast<int32_t>(p->best_government(rules_state));
	if (best == -1 || best == p->government) return;
	p->start_revolution(rules_state);
	if (has_trait(rules_state, p, trait_short_anarchy)) return;
	const int32_t wait = p->anarchy_turns;
	p->government_timer = (has_trait(rules_state, p, trait_short_anarchy) ? government_wait / 2 : government_wait) + wait;
}

// At a turn's start: the timer counts down, or a draw of 1 in a chance
// that a golden age doubles, peace and the trait halve and war weariness
// divides, calls update_government.
void civ3::Player::consider_revolution(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->government_timer > 0) {
		--p->government_timer;
		return;
	}
	biq::Government* g = civ3::scenario::government(rules_state, p->government);
	int32_t chance = rules_state.game.turn < p->golden_age_end ? revolution_chance * 2 : revolution_chance;
	if (p->war_count(rules_state, true) == 0) chance /= 2;
	if (has_trait(rules_state, p, trait_short_anarchy)) chance /= 2;
	if (const int32_t kind = g->war_weariness; kind != weariness_none) {
		const bool high = kind == weariness_high;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !p->at_war[q]) continue;
			const int32_t step = weariness_step(p->unknown_cb0[q], high ? 2 : 1, high ? 4 : 2, high ? 8 : 4);
			if (step) chance /= step;
		}
	} else {
		chance = chance * (p->war_count(rules_state, false) + 1);
	}
	if (chance < 1) chance = 1;
	if ((rules_state.game.random.draw(static_cast<uint32_t>(chance)) & 0xFFFF) == 0)
		p->update_government(rules_state);
}

// Mobilizes where it knows the tech for it, outside anarchy, and the
// aggression it suffered from the players at war with it that have cities
// on its capital's landmass exceeds theirs from it by more than 32.
void civ3::Player::consider_mobilization(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->government == rules_state.scenario.transition_government || p->mobilized == 1) return;
	if (!p->knows_tech_with_flags(rules_state, tech_flag_mobilize)) return;
	City* capital = find_city(&rules_state.city_list, p->capital);
	if (!capital) return;
	Map* map = &rules_state.scenario.map;
	const int32_t index = static_cast<int32_t>(
		(static_cast<uint32_t>((map->width >> 1) * int32_t{capital->y}) + (static_cast<uint32_t>(static_cast<uint16_t>(capital->x)) >> 1)) & 0xFFFF);
	const int32_t landmass = static_cast<int16_t>(map->tile(rules_state, index)->get_landmass());
	int32_t lead = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !p->at_war[q]) continue;
		Player* other = player(rules_state, q);
		if (other->cities_on_landmass[landmass] <= 0) continue;
		const int32_t theirs = other->relations[p->id][Player::aggression];
		lead = lead + p->relations[q][Player::aggression] - theirs;
	}
	if (lead <= mobilize_above) return;
	p->mobilized = 1;
	p->recompute_gains(rules_state);
}

// A tech's value for the AI: by its flags, what it leads to and makes
// available, scaled by its cost or research, the players who research or
// know it, the civilization's flavours and the game's per-tech masks.
// `ai` is the AI's own value (its research), else the trade's; `noise`
// adds a draw to an AI's own value outside a network game. The original
// keeps the value in a local of its frame and three flags in its bytes.
int32_t civ3::Player::tech_value(civ3::GameState& rules_state, int32_t tech, bool ai, bool noise) {
	Player* p = this;
	biq::Tech* techs = rules_state.scenario.techs;
	const uint32_t flags = techs[tech].flags;
	const auto either = [&](int32_t big, int32_t small) { return ai ? big : small; };
	int32_t v = 40;
	bool doubled = false, spaceship = false, no_era = false;
	if (flags & 1) v = either(48, 42);
	if (flags & 2) v = v + 4;
	if (flags & 4) v = v + 2;
	if (flags & 8) v = v + 4;
	if (flags & 0x10) v = v + 1, doubled = true;
	if (flags & 0x20) v = v + 1, doubled = true;
	if (flags & 0x40) v = v + 1;
	if (flags & 0x80) v = v + 1;
	for (uint32_t f = 0x100; f <= 0x800; f <<= 1)
		if (flags & f) v = v + either(8, 2);
	if (flags & 0x1000) v = v + 2;
	if (flags & 0x2000) v = v + 4;
	if (flags & 0x4000) v = v + 8;
	if (flags & 0x8000) v = v + 2;
	if (flags & 0x10000) v = v + 2;
	if (flags & tech_flag_no_era) no_era = true;
	else v = v + 1;
	if (flags & 0x40000) v = v + 8;
	biq::WorkerJob* jobs = rules_state.scenario.worker_jobs;
	for (int32_t j = 0; j < worker_jobs; ++j)
		if (jobs[j].required_tech == tech) v = v + 1;
	biq::Resource* goods = rules_state.scenario.resources;
	const int32_t good_count = rules_state.scenario.resource_count;
	for (int32_t g = 0; g < good_count; ++g)
		if (goods[g].required_tech == tech) v = v + 0x10;
	// The techs it leads to, and under the spaceship's flag their parts.
	biq::Building* buildings = rules_state.scenario.buildings;
	Game* game = &rules_state.game;
	const auto wonder_built = [&](int32_t b) {
		return game->wonder_built(b) != 0;
	};
	const auto counts = [&](int32_t b) {
		return !(buildings[b].characteristics & building_wonder) || !wonder_built(b);
	};
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		for (uint32_t k = 0; k < 4; ++k) {
			if (techs[t].prerequisites[k] != tech) continue;
			v = v + 1;
			if (!(game->flags & game_flag_spaceship)) continue;
			for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
				if (buildings[b].required_tech != t || !counts(b) || buildings[b].spaceship_part == -1) continue;
				v = v + 1;
				spaceship = true;
			}
		}
	}
	// The unit types it makes available to the civilization.
	biq::UnitType* types = rules_state.scenario.unit_types;
	for (int32_t i = 0; i < rules_state.scenario.unit_type_count; ++i) {
		biq::UnitType* type = &types[i];
		if (!(type->available_to & civ3::bit(p->race)) || type->required_tech != tech) continue;
		v = v + 2;
		const uint32_t strategies = type->ai_strategies;
		if (strategies & (strategy_offence | strategy_defence)) {
			v = v + 4;
			no_era = false;
			bool free = true;
			for (uint32_t r = 0; r < 3; ++r)
				if (type->required_resources[r] != -1) free = false;
			int32_t military = has_trait(rules_state, p, trait_military) ? 0x80 : 0x40;
			if (free) {
				if (!ai) military = 4;
				v = v + military;
			}
		}
		if ((type->ai_strategies & strategy_defence) &&
		    int32_t{p->units_in_production[1]} + int32_t{p->units_by_strategy[1]} == 0)
			v = v + either(0x40, 4);
		if ((type->ai_strategies & strategy_naval_transport) && p->units_by_strategy[10] == 0) v = v + either(0x20, 4);
	}
	for (int32_t gov = 0; gov < rules_state.scenario.government_count; ++gov)
		if (civ3::scenario::government(rules_state, gov)->required_tech == tech) v = v + 1, doubled = true;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* building = &buildings[b];
		if (building->required_tech != tech || !counts(b)) continue;
		v = v + 2;
		if (building->characteristics & building_wonder) v = v + 4;
		if (building->flags & building_flags_extra) v = v + either(16, 4);
		if ((game->flags & game_flag_spaceship) && building->spaceship_part != -1) v = v + 1, spaceship = true;
		const int32_t a = affinity(rules_state, building->flavours, civ3::scenario::civilization(rules_state, p->race)->flavours);
		v = v + (a * 100) / 100 - 50;
	}
	biq::Citizen* citizens = rules_state.scenario.citizens;
	for (int32_t k = 0; k < rules_state.scenario.citizen_count; ++k)
		if (citizens[k].required_tech == tech) v = v + 2;
	if (v > 0) {
		if (!ai) {
			v = v + p->tech_cost(rules_state, tech, true);
		} else {
			v = v + civ3::checked_div(0x100, p->turns_to_research(rules_state, tech, true), "Player::tech_value");
			// A network game draws no noise; the second test is never false
			// after the first.
			if (noise && !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
				if (civ3::net::is_multiplayer() && the_mp_object().online_rand_noise) {
					const int32_t a = static_cast<int32_t>(civ3::crt::rand()) % 32;
					const int32_t b = static_cast<int32_t>(civ3::crt::rand()) % 32;
					v = v + (a & 0xFFFF) + (b & 0xFFFF);
				} else {
					v = v + (game->random.draw(0x20) & 0xFFFF);
					v = v + (game->random.draw(0x20) & 0xFFFF);
				}
			}
		}
	}
	if (doubled) v = v + v;
	if (spaceship) v = v + v;
	int32_t result = v;
	if (ai) {
		if (!civ3::game::player_is_human(rules_state, p->id)) {
			if (static_cast<uint32_t>(game->tech_kinds[tech]) & civ3::scenario::civilization(rules_state, p->race)->build_often)
				v = (v * 3) / 2;
			// Shared among the players in contact that research it.
			int32_t researchers = 0;
			for (int32_t q = 1; q < int32_t{Player::count}; ++q)
				if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && (p->contact[q] & 1) &&
				    civ3::player(rules_state, q)->research == tech)
					++researchers;
			result = v / (researchers < 1 ? 1 : researchers > most_researchers ? most_researchers : researchers);
		}
	} else {
		int32_t knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if (civ3::game::player_in_game(rules_state, player(rules_state, q)->id) && (p->contact[q] & 1) && player(rules_state, q)->has_tech(rules_state, tech))
				++knowers;
		if (knowers < 2) v = v + v;
		if (p->research == tech) {
			const int32_t bulbs = p->research_bulbs;
			int32_t left = 0;
			if (p->tech_cost(rules_state, tech, true) - bulbs >= 0) {
				const int32_t now = p->research_bulbs;
				left = p->tech_cost(rules_state, tech, true) - now;
			}
			v = civ3::checked_div(left * v, p->tech_cost(rules_state, tech, true), "Player::tech_value");
		}
		result = (v * 2) / 3;
	}
	// The civilization's flavours: half again as much at the most affinity,
	// else by its square, where the tech has flavours.
	const int32_t a = affinity(rules_state, techs[tech].flavours, civ3::scenario::civilization(rules_state, p->race)->flavours);
	double factor;
	if (a >= affinity_whole) factor = static_cast<double>(::civ3::source_literals::float_1_5.get());
	else if (techs[tech].flavours == 0) factor = static_cast<double>(::civ3::source_literals::float_1.get());
	else factor = static_cast<double>(a * a) * static_cast<double>(::source_literals::float_0_0001.get());
	result = civ3::ftol((static_cast<double>(rules_state.flavor_tech_base_portion) + factor) *
	                    static_cast<double>(result));
	if (a >= affinity_high) no_era = false;
	if (result > 0 && (techs[tech].flags & tech_flag_untradeable))
		result = civ3::ftol(static_cast<double>(result) * static_cast<double>(::source_literals::float_1_5_b.get()));
	if (no_era) result = (result * 2) / 3;
	return result < least_value ? least_value : result;
}

// Of the techs it can research, the first of the best value above 0
// (tech_value(tech, true, noise)), else the tech count.
int32_t civ3::Player::choose_research(civ3::GameState& rules_state, uint32_t noise) {
	Player* p = this;
	int32_t best = 0, choice = -1;
	const int32_t count = rules_state.scenario.tech_count;
	if (count <= 0) return count;
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		// The original tests all of eax, which the real function leaves 0 or 1.
		if (!p->can_research(rules_state, t)) continue;
		const int32_t v = p->tech_value(rules_state, t, true, static_cast<uint8_t>(noise) != 0);
		if (v > best) best = v, choice = t;
	}
	return choice != -1 ? choice : rules_state.scenario.tech_count;
}

// The value of other's map to it, in sixteenths, at least 1 where it is
// worth anything: of the tiles that other has explored (in other's
// territory alone, with `own_territory`), 4 for land it has not explored,
// 8 more for a person where at most one player in the game has, 1 for
// water, and 2 where other's view of the tile is up to date and its own
// is not.
int32_t civ3::Player::map_value(civ3::GameState& rules_state, int32_t other, bool own_territory) {
	Player* p = this;
	Map* map = &rules_state.scenario.map;
	const int32_t count = static_cast<uint16_t>(map->tile_count);
	int32_t v = 0;
	if (count == 0) return 0;
	for (int32_t i = 0; i < count; ++i) {
		const int32_t half = map->width >> 1;
		if (half == 0) divide_error("Player::map_value");
		const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
		const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
		const auto at = [&] {
			return map->tile(rules_state, static_cast<int32_t>((static_cast<uint32_t>((map->width >> 1) * y) + ((static_cast<uint32_t>(x) >> 1) & 0x7FFF)) & 0xFFFF));
		};
		if (own_territory) {
			Tile* t = map->tile(rules_state, static_cast<int32_t>((static_cast<uint32_t>(half * y) + ((static_cast<uint32_t>(x) >> 1) & 0x7FFF)) & 0xFFFF));
			if (static_cast<uint8_t>(t->get_territory()) != static_cast<uint32_t>(other)) continue;
		}
		if (!(at()->explored & civ3::bit(civ3::player(rules_state, other)->id))) continue;
		if (!(at()->explored & civ3::bit(p->id))) {
			if (static_cast<uint8_t>(map->tile(rules_state, i)->is_water())) {
				v = v + 1;
				continue;
			}
			if (civ3::game::player_is_human(rules_state, p->id)) {
				int32_t explorers = 0;
				for (int32_t q = 1; q < int32_t{Player::count}; ++q)
					if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && (at()->explored & civ3::bit(civ3::player(rules_state, q)->id))) ++explorers;
				if (explorers < 2) v = v + 8;
			}
			v = v + 4;
			continue;
		}
		const int32_t truth = static_cast<int32_t>(at()->get_overlays(0));
		if (static_cast<int32_t>(at()->get_overlays(static_cast<uint32_t>(other))) != truth) continue;
		if (static_cast<int32_t>(at()->get_overlays(static_cast<uint32_t>(p->id))) != truth) v = v + 2;
	}
	if (v <= 0) return v;
	v /= 16;
	return v < 1 ? 1 : v;
}

