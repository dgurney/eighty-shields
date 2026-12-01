// The AI player's choices that its vtable holds (civ3/include/civ3/game/
// player.h): whether it takes a city whose people go over to it and whether
// it razes one it captures, whether a deal between two AIs ends, its rates,
// its espionage, the unit it would disband first, its landmasses' threats
// and target cities, and its units' standing orders.
//
// As in player_ai.cpp, another player's fields are read at the players_
// globals where the original indexes them by a player, and through the
// player's address where it has one.

#include "civ3/net/state.h"
#include "civ3/game/ai.h"
#include "civ3/game/clamp.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <climits>

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleNode;
using civ3::Unit;
namespace biq = civ3::biq;

// The deal items that end_deals weighs (as ai_diplomacy.cpp): a treaty of
// a pact, an alliance, an embargo, and the two kinds of resources.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_strategic = 5, item_luxury = 6;
constexpr int32_t treaty_pact = 1;
// The BLDG characteristic of a wonder.
constexpr uint32_t building_wonder = 4;
// The game's flags under which the AI's targets weigh the units of
// filters 0x12 and 0x13 and the tiles of a victory location.
constexpr uint32_t game_flag_0800 = 0x800, game_flag_1000 = 0x1000, game_flags_22000 = 0x22000, game_flags_24000 = 0x24000;
// The bits of a player's unknown_1600 by landmass: an enemy holds a tile of
// its territory there, it has a target there (best_target_city), and it
// has a weakest target there (weakest_target_city).
constexpr int32_t landmass_threatened = 1, landmass_target = 2, landmass_weakest = 4;
// The tiles of a city's area, its own among them.
constexpr int32_t city_area = 21;
// The bound of each of the two draws that weigh a city's foreign citizens.
constexpr uint32_t foreign_draw = 15;
// The passes of the standing orders' second run, and the unit state after
// the workers' jobs that it leaves to a person's units [what: not known].
constexpr int32_t order_passes = 15, state_0f = 0x0f;

// A wonder of the city as p sees it: one that works for it (of its
// government or none, and not made obsolete by a tech it has), one that no
// longer does that it built, or one that another built.
enum class Wonder { absent, working, ours, theirs };
Wonder wonder_of(civ3::GameState& rules_state, Player* p, City* city, int32_t b) {
	using namespace civ3;
	biq::Building* r = civ3::scenario::building(rules_state, b);
	if ((r->characteristics & building_wonder) != building_wonder) return Wonder::absent;
	if (!city->has_improvement(rules_state, b, false)) return Wonder::absent;
	if (r->required_government == -1 || r->required_government == p->government) {
		if (r->obsolete_by == -1 || !p->has_tech(rules_state, r->obsolete_by)) return Wonder::working;
	}
	return city->buildings.entries[b].civ == p->id ? Wonder::ours : Wonder::theirs;
}
bool counts(Wonder w) { return w == Wonder::working || w == Wonder::ours; }

// A city's defence as the AI sees it: the strength of the land units in it
// that p sees, not in armies, by the defence bonuses of its river and its
// buildings, in percent.
int32_t defence_of(civ3::GameState& rules_state, const civ3::units::Stack& walk, Player* p, City* city) {
	using namespace civ3;
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	const int32_t x = city->x, y = city->y;
	int32_t strength = 0;
	if (map->in_bounds(x, y)) {
		for (int32_t id = walk.first(rules_state, map->tile_at(rules_state, x, y)); id != -1; id = walk.after(rules_state)) {
			Unit* u = find_unit(units, id);
			if (!u || !u->is_visible_to(rules_state, p->id, 1u)) continue;
			biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
			if (type->unit_class != biq::UnitType::land || u->containing_army(rules_state)) continue;
			strength = strength + u->defender_strength(rules_state);
		}
	}
	int32_t bonus = civ3::map::river_defence_bonus(rules_state, -1, -1, x, y);
	Tile* t = map->tile_at(rules_state, x, y);
	if (static_cast<uint8_t>(t->has_river()))
		bonus = bonus + rules_state.scenario.rules.river_defence_bonus / 2;
	const int32_t buildings = map::building_defence_bonus_at(rules_state, x, y, int32_t{city->owner});
	return static_cast<int32_t>(static_cast<uint32_t>(buildings + bonus + 100) * static_cast<uint32_t>(strength)) / 100;
}

} // namespace

// Its slot 0x14: whether it takes a city whose people would go over to it.
// It does from an enemy, with a wonder that works for it or that it built,
// with people of its race, or while it has fewer than twice the cities it
// is best off with.
uint8_t civ3::Player::accepts_converted_city(civ3::GameState& rules_state, City* city) {
	Player* p = this;
	if (p->at_war[city->owner]) return true;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (counts(wonder_of(rules_state, p, city, b))) return true;
	if (city->count_citizens_of_race(p->race) > 0) return true;
	const int32_t best = p->optimal_city_count(rules_state);
	return p->city_count < best + best;
}

// Its slot 0x18: whether it razes a city it captures. Never its owner's
// last city or the last of the two players' on its landmass, one whose
// area has a tradable resource that its capital lacks, one with a wonder
// that works for it or that it built, or one of whose people at least half
// are of its race. It razes one with a wonder that no longer works that
// another built, and one whose culture is more the owner's and half of
// whose people are of the owner's race where the owner has more than twice
// its culture or the owner's people outnumber its own by two draws. Any
// other it razes once it has twice the cities it is best off with.
uint8_t civ3::Player::razes_captured_city(civ3::GameState& rules_state, City* city) {
	Player* p = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	Map* map = &rules_state.scenario.map;
	const int32_t owner = city->owner;
	const int16_t land = map::tile_at(rules_state, int32_t{city->x}, int32_t{city->y})->get_landmass();
	if (civ3::player(rules_state, owner)->city_count == 1) return false;
	auto&& owner_on_land = civ3::player(rules_state, owner)->cities_on_landmass;
	if (owner_on_land[int32_t{land}] + p->cities_on_landmass[int32_t{land}] == 1)
		return false;

	if (City* capital{static_cast<City*>(rules_state.city_list.object(p->capital))}) {
		for (int32_t n = 0; n < city_area; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map->wrap_x(int32_t{city->x} + (*dx));
			const int32_t y = map->wrap_y(int32_t{city->y} + (*dy));
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			Tile* t = map->tile_at(rules_state, x, y);
			const int32_t good = static_cast<int32_t>(t->get_resource());
			if (good == -1) continue;
			biq::Resource* record = &rules_state.scenario.resources[good];
			if (!record->is_tradable()) continue;
			if (!capital->has_resource(rules_state, good)) return false;
		}
	}

	const auto wonders = [&](auto stop) {
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
			if (stop(wonder_of(rules_state, p, city, b))) return true;
		return false;
	};
	if (wonders(counts)) return false;
	if (city->count_citizens_of_race(p->race) >= (city->population.size + 1) / 2) return false;
	if (wonders([](Wonder w) { return w == Wonder::theirs; })) return true;

	if (city->culture[owner] > city->culture[p->id]) {
		const int32_t owner_race = civ3::player(rules_state, owner)->race;
		if (city->count_citizens_of_race(owner_race) >= (city->population.size + 1) / 2) {
			const int32_t culture = p->culture.total;
			if (civ3::player(rules_state, owner)->culture.total > culture + culture) return true;
			const int32_t a = rules_state.game.random.draw(foreign_draw) & 0xFFFF;
			const int32_t b = rules_state.game.random.draw(foreign_draw) & 0xFFFF;
			const int32_t ours = city->count_citizens_of_race(p->race);
			const int32_t theirs = city->count_citizens_of_race(owner_race);
			if (static_cast<int32_t>(static_cast<uint32_t>(theirs) - static_cast<uint32_t>(ours)) >= a + b) return true;
		}
	}
	const int32_t best = p->optimal_city_count(rules_state);
	return p->city_count >= best + best;
}

// Its slot 0x38: whether a deal between two AIs whose turn has passed
// ends, by the items of `theirs`, the other's side (its header's count of
// items, then the items), and of `mine`. A pact ends where the other is
// at war with a third player in the game that it is not at war with, or
// where it is at war with none; an alliance always; an embargo once it is
// no longer at war with its target; a resource it receives once it uses
// it [guess: has its own]. And a resource it gives once it no longer
// imports it [guess: has it].
uint8_t civ3::Player::deal_ends(civ3::GameState& rules_state, TripleNode* theirs, TripleNode* mine, int32_t other) {
	Player* p = this;
	const int32_t count = theirs->item[1];
	TripleNode* node = theirs->next;
	for (int32_t walked = 0; walked < count; ++walked, node = node->next) {
		TripleNode* n = node;
		const int32_t arg = n->item[1];
		switch (n->item[0]) {
		case item_treaty:
			if (arg != treaty_pact) break;
			for (int32_t q = 1; q < int32_t{Player::count}; ++q)
				if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && q != p->id && q != other && civ3::player(rules_state, other)->at_war[q] &&
				    !p->at_war[q])
					return true;
			if (p->war_count(rules_state, true) == 0) return true;
			break;
		case item_alliance: return true;
		case item_embargo:
			if (!p->at_war[arg]) return true;
			break;
		case item_strategic:
		case item_luxury:
			if (p->uses_received_resource(arg)) return true;
			break;
		default: break;
		}
	}
	node = mine->next;
	for (int32_t k = 0, given = mine->item[1]; k < given; ++k, node = node->next) {
		TripleNode* n = node;
		if ((n->item[0] == item_strategic || n->item[0] == item_luxury) && !p->imports_resource(rules_state, n->item[1]))
			return true;
	}
	return false;
}

// Its slot 0x2c: its rates set a tenth at a time, each step recomputing
// its economy, toward science while it has a tech to research (none: a
// tenth of science, toward luxury instead). Science first rises to two
// tenths at more than one war, three at one and four at none, from luxury
// before taxes. Without expenses, taxes go to the boosted rate; with a
// treasury above 32 a city (and 1000 over its wonders of small flag 8) and
// income to spare, a tenth of taxes goes to it, for science only where
// its research takes more than the RULE's least turns; while it loses
// money, the boosted rate (science only above the floor of its wars) goes
// back to taxes. With science boosted, luxury then moves a tenth toward its
// government's war weariness's toll (a step per war of weariness above 30,
// 60 and 120, more under one of high weariness, at most four), to science
// or else taxes, or from taxes where it has money to spare, else from
// science above the toll and the floor of its wars. The tail calls of the
// last recomputation are at the entry esp.
void civ3::Player::balance_rates(civ3::GameState& rules_state) {
	Player* p = this;
	biq::Government* gov = &rules_state.scenario.governments[p->government];
	const int32_t cap = gov->rate_cap;
	const auto recompute = [&] { p->recompute_economy(rules_state); };
	const auto income = [&] { return p->compute_income(rules_state); };
	// The least science of its wars.
	const auto war_floor = [&] {
		const int32_t wars = p->war_count(rules_state, true);
		return wars > 1 ? 2 : wars == 1 ? 3 : 4;
	};
	// Gold above the reserve it keeps: 32 a city, and 1000 over its wonders.
	const auto rich = [&] {
		int32_t reserve = static_cast<int32_t>(static_cast<uint32_t>(p->city_count) << 5);
		const int32_t wonders = p->count_wonders_with_small_flag(rules_state, 8u, nullptr);
		if (wonders > 0) reserve = reserve + 1000 / wonders;
		return p->gold_rest + p->gold_key > reserve;
	};
	// A tenth from one rate to another.
	const auto shift = [&](int32_t& to, int32_t& from) {
		++to;
		recompute();
		--from;
		recompute();
	};
	const auto shift_last = [&](int32_t& to, int32_t& from) {
		++to;
		recompute();
		--from;
		p->recompute_economy(rules_state);
	};

	const bool science = p->research != rules_state.scenario.tech_count;
	int32_t& boosted = science ? p->science_rate : p->luxury_rate;
	if (!science) {
		p->science_rate = 1;
		recompute();
	} else {
		while (p->science_rate < war_floor() && p->science_rate < cap) {
			if (p->luxury_rate > 0) shift(p->science_rate, p->luxury_rate);
			else if (p->tax_rate > 0) shift(p->science_rate, p->tax_rate);
		}
	}

	if (p->expenses(rules_state) == 0) {
		while (p->tax_rate > 0 && boosted < cap) shift(boosted, p->tax_rate);
	} else if (rich() && income() + p->gold_rest + p->gold_key > 0) {
		if (income() > 0 && p->tax_rate > 0 && boosted < cap &&
		    (!science || p->turns_to_research(rules_state, p->research, false) > rules_state.scenario.rules.min_research_turns))
			shift(boosted, p->tax_rate);
	} else if (income() < 0) {
		do {
			if (boosted <= (science ? war_floor() : 0) || p->tax_rate >= cap) break;
			shift(p->tax_rate, boosted);
		} while (income() < 0);
	}
	if (!science) return;

	int32_t toll = 0;
	if (const int32_t kind = gov->war_weariness) {
		const int32_t high = kind == 2 ? 1 : 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !p->at_war[q]) continue;
			const int32_t w = p->unknown_cb0[q];
			if (w > 120) toll += 2 + high;
			else if (w > 60) toll += 1 + high;
			else if (w > 30) toll += high;
		}
		if (toll > 4) toll = 4;
	}
	const int32_t luxury = p->luxury_rate;
	if (luxury > toll) {
		if (p->science_rate < cap) shift_last(p->science_rate, p->luxury_rate);
		else if (p->tax_rate < cap) shift_last(p->tax_rate, p->luxury_rate);
		return;
	}
	if (luxury == toll || luxury >= cap) return;
	if (rich() && income() > 0) {
		if (p->tax_rate > 0) shift_last(p->luxury_rate, p->tax_rate);
		return;
	}
	const int32_t sci = p->science_rate;
	if (sci > toll && sci > war_floor()) shift_last(p->luxury_rate, p->science_rate);
}

// Its slot 0x30: its espionage toward each player in the game it has
// contact with. At peace and with a diplomat that can act and gold above
// 16 a city (and 1000 over its wonders of small flag 8), it sets up an
// embassy where it has none, the other has a capital and its diplomats may
// (with a person, one draw in 64), and with a person's where it has one, a
// mission (choose_espionage) with gold above 64 a city. Toward a person,
// with a spy that can act and gold above 32 a city, it plants a spy where
// it has none and nothing of unknown_d90, the other has a capital and its
// spies may, on one draw in 16 (4 at war), and where it has one, a mission
// with gold above 64 a city.
void civ3::Player::plan_espionage(civ3::GameState& rules_state) {
	Player* p = this;
	const auto above = [&](uint32_t shift) {
		int32_t reserve = static_cast<int32_t>(static_cast<uint32_t>(p->city_count) << shift);
		const int32_t wonders = p->count_wonders_with_small_flag(rules_state, 8u, nullptr);
		if (wonders > 0) reserve = reserve + 1000 / wonders;
		return p->gold_key + p->gold_rest > reserve;
	};
	const auto may = [&](int32_t mission, Espionage* e) {
		return (rules_state.scenario.espionage[mission].performed_by & e->kind) != 0;
	};
	const auto draw = [&](uint32_t n) { return rules_state.game.random.draw(n) & 0xFFFF; };
	const auto human = [&](int32_t q) { return (rules_state.game.human_players & civ3::bit(civ3::player(rules_state, q)->id)) != 0; };
	const auto can_act = [&](Espionage* e) { return e->can_run_mission(rules_state) != 0; };
	EspionageChoice* none(nullptr);
	Espionage* diplomat = p->espionage_record(0), *spy = p->espionage_record(1);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !(p->contact[q] & Player::has_contact)) continue;
		if (!p->at_war[q] && can_act(diplomat) && above(4)) {
			if (!p->embassy[q] && civ3::player(rules_state, q)->capital != -1 &&
			    may(espionage::mission::establish_embassy, diplomat) && (!human(q) || draw(0x40) == 0))
				diplomat->start(rules_state, int32_t{espionage::mission::establish_embassy}, q, none);
			if (human(q) && p->embassy[q] && !p->at_war[q] && above(6))
				p->choose_espionage(rules_state, diplomat, q);
		}
		if (!human(q) || !can_act(spy) || !above(5)) continue;
		if (!p->spy[q]) {
			if (!p->unknown_d90[q] && civ3::player(rules_state, q)->capital != -1 &&
			    may(espionage::mission::plant_spy, spy) && draw(p->at_war[q] ? 4 : 16) == 0)
				spy->start(rules_state, int32_t{espionage::mission::plant_spy}, q, none);
			if (!p->spy[q]) continue;
		}
		if (above(6)) p->choose_espionage(rules_state, spy, q);
	}
}

// Its slot 0x34: the unit it would disband first, the one of the highest
// score of its units of its own race (not in an army, carrying none,
// escorting only in a city, of neither ability 0x1d nor 0xd); none without
// one. A
// unit's worth (10000; 625 for offence, 312 on a landmass of bit 0 of
// unknown_1600) falls for a defender that its city needs (its capital's,
// the city's best defender while it has no more of them than it wants,
// and by the defenders on its tile, the fewer the more, and with an enemy
// near), a landmass of that bit, and its type's strategies (some by its
// counts of units of strategies 10, 12 and 13); it rises with a fighter's
// experience. The score is the worth over the type's population cost plus
// one (a sixteenth for a named unit), the distance to its nearest city (a
// quarter for a fighter at sea or on a landmass of bit 1), one, and 500
// over its cost but for the battle-created type; doubled on a landmass
// without its cities, but for a type of strategy 13 or a unit at sea.
civ3::Unit* civ3::Player::unit_to_disband(civ3::GameState& rules_state) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	Map* map = &rules_state.scenario.map;
	int32_t best = 0;
	Unit* chosen = nullptr;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* u = find_unit(units, id);
		if (!u || u->owner != p->id) continue;
		if (u->containing_army(rules_state) || u->carried_count(rules_state) != 0) continue;
		if (u->race != p->race) continue;
		const auto tile = [&] { return map->tile_at(rules_state, u->x, u->y); };
		if (u->escorted_unit() != -1 && !tile()->has_city()) continue;
		if (u->has_ability(rules_state, 0x1d) || u->has_ability(rules_state, 0xd)) continue;
		const int32_t land = tile()->get_landmass();
		const auto landmass_bits = [&] { return p->unknown_1600[land]; };
		biq::UnitType* type = &rules_state.scenario.unit_types[u->type];

		int32_t v = 10000;
		if (type->ai_strategies & 1) v = (landmass_bits() & 1) ? 312 : 625;
		if (type->ai_strategies & 2) {
			if (City* city = map::city_at(rules_state, u->x, u->y)) {
				if (city->id == civ3::player(rules_state, city->owner)->capital) v /= 2;
				const int32_t defender = static_cast<int32_t>(city->best_defender(rules_state, 0, 0));
				if (u->type == defender) {
					const int32_t have = map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, 1u, defender, -1, -1);
					if (have <= static_cast<int32_t>(city->defenders_wanted(rules_state))) v /= 8;
				}
				const int32_t guards = units::count_at(rules_state, u, 3, 1, -1, -1);
				if (guards <= 1) v /= 256;
				else if (guards == 2) v /= 64;
				else if (static_cast<uint8_t>(p->find_enemy_near(rules_state, static_cast<uint32_t>(int32_t{city->x}), static_cast<uint32_t>(int32_t{city->y}), true, true, false, false, false, 0x31, static_cast<int32_t*>(nullptr))))
					v /= 64;
				else if (guards == 3) v /= 16;
				else if (guards == 4) v /= 8;
				else if (guards == 5) v /= 4;
				else if (guards == 6) v /= 2;
			} else {
				v /= 16;
			}
			if (landmass_bits() & 1) v /= 2;
		}
		const uint32_t s = type->ai_strategies;
		const auto has = [&](int k) { return (s >> k) & 1; };
		if (has(2)) v /= 2;
		if (has(4)) v /= 128;
		if (has(5)) v /= 2;
		if (has(6)) v /= 4;
		if (has(7)) v /= 8;
		if (has(8)) v /= 16;
		if (has(9)) v /= 2;
		if (has(10)) {
			const int16_t n = p->units_by_strategy[10];
			v /= n > 2 ? 8 : n > 1 ? 16 : 32;
		}
		if (has(11)) v /= 32;
		if (has(12)) {
			const int32_t cities = p->city_count, n = p->units_by_strategy[12];
			const auto above = [&](int32_t k) { return n > static_cast<int32_t>(static_cast<uint32_t>(cities) * static_cast<uint32_t>(k)) / 6 + 1; };
			if (!above(6)) v /= above(5) ? 2 : above(4) ? 4 : above(3) ? 8 : above(2) ? 16 : above(1) ? 32 : 64;
		}
		if (has(13)) {
			const int16_t n = p->units_by_strategy[13];
			v /= n < 2 ? 64 : n < 4 ? 32 : n < 8 ? 16 : 8;
		}
		if (has(14)) v /= 256;
		if (has(15)) v /= 64;
		if (has(16)) v /= 64;
		if (has(17)) v /= 16;
		const auto fighter = [&] {
			return u->attack_strength(rules_state) > 0 || u->defence_strength(rules_state) > 0;
		};
		if (fighter()) {
			switch (u->experience) {
			case 0: v = v + v; break;
			case 2: v /= 2; break;
			case 3: v /= 4; break;
			default: break;
			}
		}
		int32_t worth = civ3::checked_div(v, type->population_cost + 1, "Player::unit_to_disband");
		if (!u->name.view().empty()) worth /= 16;
		civ3::map::nearest_city(rules_state, u->x, u->y, p->id, -1, -1, -1, nullptr);
		int32_t score = rules_state.nearest_city_distance;
		const auto at_sea = [&] { return static_cast<uint8_t>(tile()->is_water()) != 0; };
		if (fighter() && (at_sea() || (landmass_bits() & 2))) score /= 4;
		score = score + worth + 1;
		if (u->type != rules_state.scenario.rules.battle_created_unit)
			score = score + civ3::checked_div(500, p->unit_cost(rules_state, u->type, false), "Player::unit_to_disband");
		if (!at_sea() && !has(13) && p->cities_on_landmass[land] == 0) score = score + score;
		if (score > best) best = score, chosen = u;
	}
	return chosen;
}

// Its slot 0x4c: the weakest city on a landmass of the players it is at
// war with or plots war against (contact bit 0x20), by the strength of the
// land units in it that it sees (not in armies) and the defence bonuses of
// its river and buildings; its id, or -1 for none.
int32_t civ3::Player::weakest_target_city(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;

	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	IdList* cities = &rules_state.city_list;
	int32_t weakest = INT32_MAX;
	City* found = nullptr;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city) continue;
		const int32_t owner = city->owner;
		if (!p->at_war[owner] && !(p->contact[owner] & Player::war_plotted)) continue;
		if (map::tile_at(rules_state, int32_t{city->x}, int32_t{city->y})->get_landmass() != landmass) continue;
		const int32_t v = defence_of(rules_state, walk, p, city);
		if (v < weakest) weakest = v, found = city;
	}
	return found ? found->id : -1;
}

// Player vtable slot 0x60: its units' standing orders, those with moves left
// that a network game is not busy with. The first pass carries out the
// workers' jobs (states first_job to last_job, Unit::take_turn_slot); the other
// runs passes 0 to 14 of the others' orders (Unit::standing_orders_slot), but
// for a person's units not automated that are without orders, fortified or
// of state 0x0f.
void civ3::Player::run_unit_orders(civ3::GameState& rules_state, bool first) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	const auto moves_left = [&](Unit* u) {
		const int32_t used = u->moves_used;
		return u->max_move_points(rules_state) - used;
	};
	const auto busy = [&](Unit* u) {
		if (!civ3::net::is_multiplayer()) return false;
		if (!civ3::net::is_multiplayer()) return true;
		return static_cast<uint8_t>(the_mp_object().MpObject::unit_busy(u->id)) != 0;
	};
	const auto job = [](int32_t state) { return state >= Unit::first_job && state <= Unit::last_job; };
	if (first) {
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (!u || u->owner != p->id) continue;
			if (civ3::clamp_int(moves_left(u), 0, 9999) <= 0) continue;
			if (busy(u)) continue;
			if (job(u->state)) u->take_turn(rules_state);
		}
		return;
	}
	for (int32_t pass = 0; pass < order_passes; ++pass) {
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (!u || u->owner != p->id) continue;
			if (moves_left(u) <= 0) continue;
			if (job(u->state) || busy(u)) continue;
			if ((rules_state.game.human_players & civ3::bit(civ3::player(rules_state, u->owner)->id)) && !u->automated) {
				const int32_t state = u->state;
				if (state == Unit::no_orders || state == Unit::fortified || state == state_0f) continue;
			}
			u->standing_orders(rules_state, pass);
		}
	}
}

// The city it would attack on a landmass (0x00443f80), of the players it
// is at war with or plots war against: the one whose value most outweighs
// its defence. The value is its units' attack on the landmass by their hit
// points over their distance (doubled where the steps sum to one), raised
// by a tradable resource in the city's area (an eighth each) and a wonder
// that works for it (a quarter each), and by the game's flags: units of
// filter 0x12 in it (0x800: half, 0x1000: a quarter each up to four), a
// tile of victory_location (0x22000: doubled), units of filter 0x13 (0x24000:
// doubled). The defence is defence_of in elite hit points, rounded and at
// least one, or itself where none; the value is over it plus three. Its id,
// or -1 for none.
int32_t civ3::Player::best_target_city(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;

	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	Map* map = &rules_state.scenario.map;
	IdList* cities = &rules_state.city_list, *units = &rules_state.unit_list;
	int32_t best = 0;
	City* found = nullptr;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city) continue;
		const int32_t owner = city->owner;
		if (!p->at_war[owner] && !(p->contact[owner] & Player::war_plotted)) continue;
		const int32_t cx = city->x, cy = city->y;
		if (map::tile_at(rules_state, cx, cy)->get_landmass() != landmass) continue;

		int32_t value = 0;
		for (int32_t k = 0; k <= units->last; ++k) {
			Unit* u = find_unit(units, k);
			if (!u || u->owner != p->id) continue;
			if (map::tile_at(rules_state, u->x, u->y)->get_landmass() != landmass) continue;
			if (u->x == cx && u->y == cy) continue;
			biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
			if (type->unit_class != biq::UnitType::land || u->containing_army(rules_state)) continue;
			const int32_t left = u->max_hit_points(rules_state) - u->damage;
			const int32_t hp = civ3::clamp_int(left, 0, 9999);
			const int32_t attack = static_cast<int32_t>(static_cast<uint32_t>(u->attack_strength(rules_state)) * static_cast<uint32_t>(hp));
			const int32_t distance = map->distance(u->x, u->y, cx, cy);
			const int32_t steps =
			    map->distance_sum(u->x, u->y, cx, cy);
			const int32_t reach = civ3::checked_div(static_cast<int32_t>(static_cast<uint32_t>(attack) * 100), distance, "Player::best_target_city");
			value = value + (static_cast<int32_t>(static_cast<uint32_t>(steps == 1 ? 2 : 1) * static_cast<uint32_t>(reach)));
		}
		for (int32_t n = 0; n < city_area; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map->wrap_x(cx + (*dx));
			const int32_t y = map->wrap_y(cy + (*dy));
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			Tile* t = map->tile_at(rules_state, x, y);
			const int32_t good = static_cast<int32_t>(t->get_resource());
			if (good == -1) continue;
			biq::Resource* record = &rules_state.scenario.resources[good];
			if (record->is_tradable())
				value = static_cast<int32_t>(static_cast<uint32_t>(value) * 9) / 8;
		}
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			biq::Building* r = civ3::scenario::building(rules_state, b);
			if ((r->characteristics & building_wonder) != building_wonder) continue;
			if (!city->has_improvement(rules_state, b, false)) continue;
			if (r->required_government != -1 && r->required_government != p->government) continue;
			if (r->obsolete_by == -1 || !p->has_tech(rules_state, r->obsolete_by))
				value = static_cast<int32_t>(static_cast<uint32_t>(value) * 5) / 4;
		}
		const auto here = [&](uint32_t filter) {
			return map::count_units_at(rules_state, cx, cy, filter, p->id, -1, -1);
		};
		const uint32_t flags = rules_state.game.flags;
		if (flags & game_flag_0800) {
			if (here(0x12) > 0) value = static_cast<int32_t>(static_cast<uint32_t>(value) * 3) / 2;
		} else if (flags & game_flag_1000) {
			const int32_t n = here(0x12);
			if (n > 0) value = static_cast<int32_t>(static_cast<uint32_t>(std::min(n, 4) + 4) * static_cast<uint32_t>(value)) / 4;
		}
		if ((rules_state.game.flags & game_flags_22000) &&
		    static_cast<uint8_t>(map->tile_at(rules_state, cx, cy)->has_victory_location()))
			value = value + value;
		if ((rules_state.game.flags & game_flags_24000) && here(0x13) > 0) value = value + value;

		int32_t defence = defence_of(rules_state, walk, p, city);
		if (defence > 0) {
			const int32_t elite = rules_state.scenario.experience[3].base_hit_points;
			const int32_t rounded = civ3::checked_div(elite / 2 + defence, elite, "Player::best_target_city");
			defence = rounded >= 1 ? rounded : 1;
		}
		const int32_t score = civ3::checked_div(value, defence + 3, "Player::best_target_city");
		if (score > best) best = score, found = city;
	}
	return found ? found->id : -1;
}

// Its slot 0x44: its landmasses' bits (unknown_1600). Each with its cities
// is threatened where an enemy at war with it holds a tile of its
// territory there (map_military_owner_at). With `targets`, its targets are
// chosen anew: where it has cities or units of offence there, the city it
// would attack (best_target_city, bit 2), else its foes' weakest city
// (weakest_target_city, bit 4), in unknown_1608; and its foes' weakest city
// again in unknown_160c.
void civ3::Player::recompute_landmasses(civ3::GameState& rules_state, bool targets) {
	Player* p = this;
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	const auto bits = [&](int32_t land) -> int32_t& { return p->unknown_1600[land]; };
	for (int32_t land = 0; land < map->continent_count(); ++land) {
		bits(land) = bits(land) & ~landmass_threatened;
		if (p->cities_on_landmass[land] > 0) {
			for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
				const int32_t half = map->width >> 1;
				const int32_t y = civ3::checked_div(i & 0xFFFF, half, "Player::recompute_landmasses");
				const int32_t x = (y & 1) + 2 * ((i & 0xFFFF) % half);
				const int32_t at = map->tile_index(x, y);
				if (map->tile(rules_state, at)->get_landmass() != land || (bits(land) & landmass_threatened)) continue;
				const int32_t own = p->id;
				Tile* t = map->tile(rules_state, at);
				if ((static_cast<uint32_t>(t->get_territory()) & 0xFF) != static_cast<uint32_t>(own)) continue;
				const int32_t holder = static_cast<int32_t>(
				    static_cast<uint32_t>(civ3::map::military_owner_at(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF), p->id, true)));
				if (holder != -1 && holder != p->id && p->at_war[holder]) bits(land) = bits(land) | landmass_threatened;
			}
		}
		if (!targets) continue;
		bits(land) = bits(land) & ~(landmass_target | landmass_weakest);
		p->unknown_1608[land] = -1;
		p->unknown_160c[land] = -1;
		bool attackers = p->cities_on_landmass[land] != 0;
		for (int32_t id = 0; !attackers && id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (!u || u->owner != p->id) continue;
			if (!(rules_state.scenario.unit_types[u->type].ai_strategies & 1)) continue;
			if (map->tile_at(rules_state, u->x, u->y)->get_landmass() == land) attackers = true;
		}
		if (attackers) {
			const int32_t target = p->best_target_city(rules_state, land);
			if (target != -1) {
				p->unknown_1608[land] = target;
				bits(land) = bits(land) | landmass_target;
			}
		} else {
			const int32_t target = static_cast<int32_t>(p->weakest_target_city(rules_state, land));
			if (target != -1) {
				p->unknown_1608[land] = target;
				bits(land) = bits(land) | landmass_weakest;
			}
		}
		const int32_t weakest = static_cast<int32_t>(p->weakest_target_city(rules_state, land));
		if (weakest != -1) p->unknown_160c[land] = weakest;
	}
}

