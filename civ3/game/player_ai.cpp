// The AI's evaluations of a player (civ3/include/civ3/game/player.h): a
// government's value and the
// best government, the government's update when its timer runs out and
// the turn's revolution and mobilization, a tech's value and the research
// it suggests, and the value of another player's map. The person's
// players go through them too where the person asks the advisors.
//
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/source_literals.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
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
using civ3::Ptr;
using civ3::Tile;
using rc::Cpu;
namespace biq = civ3::biq;
CIV3_GLOBAL(tech_base_portion, flavor_tech_base_portion, float);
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t player_id(const Cpu& c, int32_t q) { return civ3::player(c, q).id(); }
bool player_in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
biq::Government government(const Cpu& c, int32_t g) { return civ3::the_scenario(c).governments()[u32(g)]; }
biq::Civilization civilization(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
}
bool has_trait(Cpu& c, Player p, uint32_t trait) {
	return static_cast<uint8_t>(civilization(c, p.race()).has_trait(c, static_cast<int32_t>(trait))) != 0;
}
int32_t affinity(Cpu& c, uint32_t ours, uint32_t theirs) {
	return civ3::direct<civ3::biq::flavors::affinity>(c,
		civ3::biq::Flavors(c, civ3::the_scenario(c).flavors().get()), ours, theirs);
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

namespace civ3::players {

// The value of a government for the AI: its tile penalty and trade bonus,
// corruption and police by its cities, less its upkeep of units and
// improvements and the war weariness it would suffer, scaled by the
// civilization's favourite and shunned governments.
int32_t government_value(Cpu& c, Player p, int32_t gov) {
	const biq::Government g = government(c, gov);
	if (g.war_weariness() == weariness_high && direct<war_weariness>(c, p) >= weariness_too_high) return INT32_MIN;
	const auto cities = [&](int32_t k) { return times(p.city_count(), k); };
	int32_t v = 0;
	if (g.tile_penalty() == 0) v = cities(8);
	if (g.trade_bonus() != 0) v = plus(v, cities(8));
	switch (g.corruption()) {
	case 0: v = plus(v, cities(12)); break;
	case 1: v = plus(v, cities(8)); break;
	case 2: v = plus(v, cities(4)); break;
	case 3: v = plus(v, cities(2)); break;
	case 5: v = plus(v, cities(4)); break;
	default: break;
	}
	const int32_t count = p.city_count();
	const int32_t police = g.military_police_limit();
	const int32_t units = direct<units_maintenance>(c, p, gov);
	const int32_t improvements = direct<improvements_maintenance>(c, p, gov);
	v = plus(v, minus(minus(times(police, count), units), improvements));
	if (const int32_t kind = g.war_weariness(); kind != weariness_none) {
		const bool high = kind == weariness_high;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!player_in_game(c, player_id(c, q)) || !p.at_war()[u32(q)]) continue;
			const int32_t step = weariness_step(p.unknown_cb0()[u32(q)], high ? 4 : 2, high ? 8 : 4, high ? 16 : 8);
			v = minus(v, times(step, p.city_count()));
		}
	}
	const biq::Civilization civ = civilization(c, p.race());
	if (civ.favourite_government() == gov) v = (v > 0 ? times(v, 9) : times(v, 7)) / 8;
	if (civ.shunned_government() == gov) v = (v > 0 ? times(v, 7) : times(v, 9)) / 8;
	return v;
}

// The original keeps the best government in the slot that `push ecx`
// reserves.
int32_t best_government(Cpu& c, Player p) {
	int32_t best = -1, value = INT32_MIN;
	for (int32_t gov = 0; gov < the_scenario(c).government_count(); ++gov) {
		if (gov == the_scenario(c).transition_government()) continue;
		if (!direct<has_tech>(c, p, government(c, gov).required_tech())) continue;
		const int32_t v = direct<government_value>(c, p, gov);
		if (v > value) value = v, best = gov;
	}
	return best;
}

// A new government where the timer has run out, then the timer again: the
// civilization's trait is asked twice, the second time only where the first
// said no, so its 8 turns never apply.
void update_government(Cpu& c, Player p) {
	if (p.government_timer() >= 1 || p.government() == the_scenario(c).transition_government()) return;
	const int32_t best = static_cast<int32_t>(p.best_government(c));
	if (best == -1 || best == p.government()) return;
	direct<start_revolution>(c, p);
	if (has_trait(c, p, trait_short_anarchy)) return;
	const int32_t wait = p.anarchy_turns();
	p.government_timer() = plus(has_trait(c, p, trait_short_anarchy) ? government_wait / 2 : government_wait, wait);
}

// At a turn's start: the timer counts down, or a draw of 1 in a chance
// that a golden age doubles, peace and the trait halve and war weariness
// divides, calls update_government.
void consider_revolution(Cpu& c, Player p) {
	if (p.government_timer() > 0) {
		--p.government_timer();
		return;
	}
	const biq::Government g = government(c, p.government());
	int32_t chance = the_game(c).turn() < p.golden_age_end() ? revolution_chance * 2 : revolution_chance;
	if (direct<war_count>(c, p, true) == 0) chance /= 2;
	if (has_trait(c, p, trait_short_anarchy)) chance /= 2;
	if (const int32_t kind = g.war_weariness(); kind != weariness_none) {
		const bool high = kind == weariness_high;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!player_in_game(c, player_id(c, q)) || !p.at_war()[u32(q)]) continue;
			const int32_t step = weariness_step(p.unknown_cb0()[u32(q)], high ? 2 : 1, high ? 4 : 2, high ? 8 : 4);
			if (step) chance /= step;
		}
	} else {
		chance = times(chance, plus(direct<war_count>(c, p, false), 1));
	}
	if (chance < 1) chance = 1;
	if ((direct<random::draw>(c, the_game(c).random(), u32(chance)) & 0xFFFF) == 0)
		p.update_government(c);
}

// Mobilizes where it knows the tech for it, outside anarchy, and the
// aggression it suffered from the players at war with it that have cities
// on its capital's landmass exceeds theirs from it by more than 32.
void consider_mobilization(Cpu& c, Player p) {
	if (p.government() == the_scenario(c).transition_government() || p.mobilized() == 1) return;
	if (!direct<knows_tech_with_flags>(c, p, tech_flag_mobilize)) return;
	const City capital = find_city(the_city_list(c), p.capital());
	if (!capital) return;
	const Map map = the_map(c);
	const int32_t index = static_cast<int32_t>(
		(u32(times(map.width() >> 1, int32_t{capital.y()})) + (u32(static_cast<uint16_t>(capital.x())) >> 1)) & 0xFFFF);
	const int32_t landmass = static_cast<int16_t>(::civ3::Tile(c, direct<map::tile>(c, map, index).addr).get_landmass(c));
	int32_t lead = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(c, player_id(c, q)) || !p.at_war()[u32(q)]) continue;
		const Player other = player(c, u32(q));
		if (other.cities_on_landmass()[u32(landmass)] <= 0) continue;
		const int32_t theirs = other.relations()[u32(p.id())][Player::aggression];
		lead = plus(lead, minus(p.relations()[u32(q)][Player::aggression], theirs));
	}
	if (lead <= mobilize_above) return;
	p.mobilized() = 1;
	direct<recompute_gains>(c, p);
}

// A tech's value for the AI: by its flags, what it leads to and makes
// available, scaled by its cost or research, the players who research or
// know it, the civilization's flavours and the game's per-tech masks.
// `ai` is the AI's own value (its research), else the trade's; `noise`
// adds a draw to an AI's own value outside a network game. The original
// keeps the value in a local of its frame and three flags in its bytes.
int32_t tech_value(Cpu& c, Player p, int32_t tech, bool ai, bool noise) {
	const Ptr<biq::Tech> techs = the_scenario(c).techs();
	const uint32_t flags = techs[u32(tech)].flags();
	const auto either = [&](int32_t big, int32_t small) { return ai ? big : small; };
	int32_t v = 40;
	bool doubled = false, spaceship = false, no_era = false;
	if (flags & 1) v = either(48, 42);
	if (flags & 2) v = plus(v, 4);
	if (flags & 4) v = plus(v, 2);
	if (flags & 8) v = plus(v, 4);
	if (flags & 0x10) v = plus(v, 1), doubled = true;
	if (flags & 0x20) v = plus(v, 1), doubled = true;
	if (flags & 0x40) v = plus(v, 1);
	if (flags & 0x80) v = plus(v, 1);
	for (uint32_t f = 0x100; f <= 0x800; f <<= 1)
		if (flags & f) v = plus(v, either(8, 2));
	if (flags & 0x1000) v = plus(v, 2);
	if (flags & 0x2000) v = plus(v, 4);
	if (flags & 0x4000) v = plus(v, 8);
	if (flags & 0x8000) v = plus(v, 2);
	if (flags & 0x10000) v = plus(v, 2);
	if (flags & tech_flag_no_era) no_era = true;
	else v = plus(v, 1);
	if (flags & 0x40000) v = plus(v, 8);
	const Ptr<biq::WorkerJob> jobs = the_scenario(c).worker_jobs();
	for (int32_t j = 0; j < worker_jobs; ++j)
		if (jobs[u32(j)].required_tech() == tech) v = plus(v, 1);
	const Ptr<biq::Resource> goods = the_scenario(c).resources();
	const int32_t good_count = the_scenario(c).resource_count();
	for (int32_t g = 0; g < good_count; ++g)
		if (goods[u32(g)].required_tech() == tech) v = plus(v, 0x10);
	// The techs it leads to, and under the spaceship's flag their parts.
	const Ptr<biq::Building> buildings = the_scenario(c).buildings();
	const Game game = the_game(c);
	const auto wonder_built = [&](int32_t b) {
		return civ3::direct<civ3::game::wonder_built>(c, civ3::Game(c, game.addr), b) != 0;
	};
	const auto counts = [&](int32_t b) {
		return !(buildings[u32(b)].characteristics() & building_wonder) || !wonder_built(b);
	};
	for (int32_t t = 0; t < the_scenario(c).tech_count(); ++t) {
		for (uint32_t k = 0; k < 4; ++k) {
			if (techs[u32(t)].prerequisites()[k] != tech) continue;
			v = plus(v, 1);
			if (!(game.flags() & game_flag_spaceship)) continue;
			for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
				if (buildings[u32(b)].required_tech() != t || !counts(b) || buildings[u32(b)].spaceship_part() == -1) continue;
				v = plus(v, 1);
				spaceship = true;
			}
		}
	}
	// The unit types it makes available to the civilization.
	const Ptr<biq::UnitType> types = the_scenario(c).unit_types();
	for (int32_t i = 0; i < the_scenario(c).unit_type_count(); ++i) {
		const biq::UnitType type = types[u32(i)];
		if (!(type.available_to() & bit(p.race())) || type.required_tech() != tech) continue;
		v = plus(v, 2);
		const uint32_t strategies = type.ai_strategies();
		if (strategies & (strategy_offence | strategy_defence)) {
			v = plus(v, 4);
			no_era = false;
			bool free = true;
			for (uint32_t r = 0; r < 3; ++r)
				if (type.required_resources()[r] != -1) free = false;
			int32_t military = has_trait(c, p, trait_military) ? 0x80 : 0x40;
			if (free) {
				if (!ai) military = 4;
				v = plus(v, military);
			}
		}
		if ((type.ai_strategies() & strategy_defence) &&
		    int32_t{p.units_in_production()[1]} + int32_t{p.units_by_strategy()[1]} == 0)
			v = plus(v, either(0x40, 4));
		if ((type.ai_strategies() & strategy_naval_transport) && p.units_by_strategy()[10] == 0) v = plus(v, either(0x20, 4));
	}
	for (int32_t gov = 0; gov < the_scenario(c).government_count(); ++gov)
		if (government(c, gov).required_tech() == tech) v = plus(v, 1), doubled = true;
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		const biq::Building building = buildings[u32(b)];
		if (building.required_tech() != tech || !counts(b)) continue;
		v = plus(v, 2);
		if (building.characteristics() & building_wonder) v = plus(v, 4);
		if (building.flags() & building_flags_extra) v = plus(v, either(16, 4));
		if ((game.flags() & game_flag_spaceship) && building.spaceship_part() != -1) v = plus(v, 1), spaceship = true;
		const int32_t a = affinity(c, building.flavours(), civilization(c, p.race()).flavours());
		v = plus(v, minus(times(a, 100) / 100, 50));
	}
	const Ptr<biq::Citizen> citizens = the_scenario(c).citizens();
	for (int32_t k = 0; k < the_scenario(c).citizen_count(); ++k)
		if (citizens[u32(k)].required_tech() == tech) v = plus(v, 2);
	if (v > 0) {
		if (!ai) {
			v = plus(v, direct<tech_cost>(c, p, tech, true));
		} else {
			v = plus(v, quotient(c, 0x100, direct<research_turns>(c, p, tech, true), "player_ai_tech_value"));
			// A network game draws no noise; the second test is never false
			// after the first.
			if (noise && !static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c))) {
				if (civ3::direct<civ3::net::is_multiplayer>(c) && the_mp_object(c).online_rand_noise()) {
					const int32_t a = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 32;
					const int32_t b = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % 32;
					v = plus(plus(v, a & 0xFFFF), b & 0xFFFF);
				} else {
					v = plus(v, direct<random::draw>(c, game.random(), 0x20) & 0xFFFF);
					v = plus(v, direct<random::draw>(c, game.random(), 0x20) & 0xFFFF);
				}
			}
		}
	}
	if (doubled) v = plus(v, v);
	if (spaceship) v = plus(v, v);
	int32_t result = v;
	if (ai) {
		if (!human(c, p.id())) {
			if (u32(game.tech_kinds()[u32(tech)]) & civilization(c, p.race()).build_often())
				v = times(v, 3) / 2;
			// Shared among the players in contact that research it.
			int32_t researchers = 0;
			for (int32_t q = 1; q < int32_t{Player::count}; ++q)
				if (player_in_game(c, player_id(c, q)) && (p.contact()[u32(q)] & 1) &&
				    civ3::player(c, q).research() == tech)
					++researchers;
			result = v / (researchers < 1 ? 1 : researchers > most_researchers ? most_researchers : researchers);
		}
	} else {
		int32_t knowers = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if (player_in_game(c, player(c, u32(q)).id()) && (p.contact()[u32(q)] & 1) && direct<has_tech>(c, player(c, u32(q)), tech))
				++knowers;
		if (knowers < 2) v = plus(v, v);
		if (p.research() == tech) {
			const int32_t bulbs = p.research_bulbs();
			int32_t left = 0;
			if (minus(direct<tech_cost>(c, p, tech, true), bulbs) >= 0) {
				const int32_t now = p.research_bulbs();
				left = minus(direct<tech_cost>(c, p, tech, true), now);
			}
			v = quotient(c, times(left, v), direct<tech_cost>(c, p, tech, true), "player_ai_tech_value");
		}
		result = times(v, 2) / 3;
	}
	// The civilization's flavours: half again as much at the most affinity,
	// else by its square, where the tech has flavours.
	const int32_t a = affinity(c, techs[u32(tech)].flavours(), civilization(c, p.race()).flavours());
	double factor;
	if (a >= affinity_whole) factor = static_cast<double>(::civ3::source_literals::float_1_5.get());
	else if (techs[u32(tech)].flavours() == 0) factor = static_cast<double>(::civ3::source_literals::float_1.get());
	else factor = static_cast<double>(times(a, a)) * static_cast<double>(::source_literals::float_0_0001.get());
	result = civ3::ftol((static_cast<double>(tech_base_portion(c).get()) + factor) *
	                    static_cast<double>(result));
	if (a >= affinity_high) no_era = false;
	if (result > 0 && (techs[u32(tech)].flags() & tech_flag_untradeable))
		result = civ3::ftol(static_cast<double>(result) * static_cast<double>(::source_literals::float_1_5_b.get()));
	if (no_era) result = times(result, 2) / 3;
	return result < least_value ? least_value : result;
}

// Of the techs it can research, the first of the best value above 0
// (tech_value(tech, true, noise)), else the tech count.
int32_t suggest_research(Cpu& c, Player p, uint32_t noise) {
	int32_t best = 0, choice = -1;
	const int32_t count = the_scenario(c).tech_count();
	if (count <= 0) return count;
	for (int32_t t = 0; t < the_scenario(c).tech_count(); ++t) {
		// The original tests all of eax, which the real function leaves 0 or 1.
		if (!direct<can_research>(c, p, t)) continue;
		const int32_t v = p.tech_value(c, t, true, static_cast<uint8_t>(noise) != 0);
		if (v > best) best = v, choice = t;
	}
	return choice != -1 ? choice : the_scenario(c).tech_count();
}

// The value of other's map to it, in sixteenths, at least 1 where it is
// worth anything: of the tiles that other has explored (in other's
// territory alone, with `own_territory`), 4 for land it has not explored,
// 8 more for a person where at most one player in the game has, 1 for
// water, and 2 where other's view of the tile is up to date and its own
// is not.
int32_t map_value(Cpu& c, Player p, int32_t other, bool own_territory) {
	const Map map = the_map(c);
	const int32_t count = static_cast<uint16_t>(map.tile_count());
	int32_t v = 0;
	if (count == 0) return 0;
	for (int32_t i = 0; i < count; ++i) {
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error(c, "player_ai_map_value");
		const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
		const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
		const auto at = [&] {
			return direct<map::tile>(c, map, static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) >> 1) & 0x7FFF)) & 0xFFFF));
		};
		if (own_territory) {
			const Tile t = direct<map::tile>(c, map, static_cast<int32_t>((u32(times(half, y)) + ((u32(x) >> 1) & 0x7FFF)) & 0xFFFF));
			if (static_cast<uint8_t>(::civ3::Tile(c, t.addr).get_territory(c)) != u32(other)) continue;
		}
		if (!(at().explored() & bit(player_id(c, other)))) continue;
		if (!(at().explored() & bit(p.id()))) {
			if (static_cast<uint8_t>(::civ3::Tile(c, direct<map::tile>(c, map, i).addr).is_water(c))) {
				v = plus(v, 1);
				continue;
			}
			if (human(c, p.id())) {
				int32_t explorers = 0;
				for (int32_t q = 1; q < int32_t{Player::count}; ++q)
					if (player_in_game(c, player_id(c, q)) && (at().explored() & bit(player_id(c, q)))) ++explorers;
				if (explorers < 2) v = plus(v, 8);
			}
			v = plus(v, 4);
			continue;
		}
		const int32_t truth = static_cast<int32_t>(::civ3::Tile(c, at().addr).get_overlays(c, 0));
		if (static_cast<int32_t>(::civ3::Tile(c, at().addr).get_overlays(c, u32(other))) != truth) continue;
		if (static_cast<int32_t>(at().get_overlays(c, u32(p.id()))) != truth) v = plus(v, 2);
	}
	if (v <= 0) return v;
	v /= 16;
	return v < 1 ? 1 : v;
}

} // namespace civ3::players

CIV3_ADAPTER(player_ai_government_value, civ3::players::government_value);
CIV3_ADAPTER(player_best_government, civ3::players::best_government);
CIV3_ADAPTER(player_update_government, civ3::players::update_government);
CIV3_ADAPTER(player_consider_revolution, civ3::players::consider_revolution);
CIV3_ADAPTER(player_consider_mobilization, civ3::players::consider_mobilization);
CIV3_ADAPTER(player_ai_tech_value, civ3::players::tech_value);
CIV3_ADAPTER(player_suggest_research, civ3::players::suggest_research);
CIV3_ADAPTER(player_ai_map_value, civ3::players::map_value);
