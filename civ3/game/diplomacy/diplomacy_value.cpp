// AI deal valuation: per-item values and trade acceptance evaluation.

#include "civ3/game/interface.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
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
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"

#include <bit>
#include <climits>

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
namespace biq = civ3::biq;

constexpr uint32_t none = 0xFFFFFFFFu;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact.
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// The relation field that the values of pacts and alliances read beside
// Player::Relation's named ones [what: not known].
constexpr uint32_t relation_pacts = 2;
// The power rank's top (unknown_24's), and the scale of every value.
constexpr int32_t rank_top = 0x20, value_scale = 20;
// The items' kinds.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_map = 3, item_communications = 4,
                  item_strategic = 5, item_luxury = 6, item_gold = 7, item_tech = 8, item_city = 9, item_unit = 10;
// A treaty's sub-kinds, a map's and gold's.
constexpr int32_t treaty_peace = 0, treaty_pact_item = 1, treaty_passage_item = 2;
constexpr int32_t map_world = 0, map_territory = 1, gold_a_turn = 0, gold_lump = 1;
// consider_trade's answers.
constexpr int32_t answer_accept = 0x24, answer_close = 0x25, answer_far = 0x26, answer_rejected = 0x27,
                  answer_refused = 0x28, answer_trades = 0x2a, answer_passage = 0x2b, answer_pacts = 0x2c;
// The tiles around a city that the values look at: the 24 of the peace's
// (the 8 nearest first), the 21 of a city's.
constexpr int32_t peace_tiles = 25, near_tiles = 9, city_tiles = 21;
// The units at a city that the peace counts (count_units_at's filter 6).
constexpr uint32_t defenders = 6;
// A city's value of its resources and improvements, and the BLDG flag of
// an improvement that counts.
constexpr int32_t city_resource = 100, city_improvement = 200;
constexpr uint32_t building_flag_4 = 4;
// A strategic resource's worker jobs (TFRM records the value looks at),
// and the luxuries the value counts at most.
constexpr int32_t worker_jobs = 13, luxury_most = 11;
// The BLDG flag of an improvement that doubles a city's luxuries (a
// marketplace's).
constexpr uint32_t marketplace = 0x400;
// The value of gold: 18 a gold, as (gold * 180) / 10.
constexpr int32_t gold_value = 180, gold_divisor = 10;

int32_t relation(civ3::GameState& rules_state, int32_t j, int32_t who, uint32_t k) {
	return civ3::player(rules_state, j)->relations[who][static_cast<int32_t>(k)];
}
bool pact(uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); }
int32_t players_in_game(civ3::GameState& rules_state) {
	return std::popcount(rules_state.game.player_bits);
}
// The map's count of landmasses, as map::continent_count gives it.
int32_t landmass_count(civ3::GameState& rules_state) {
	const uint16_t n = rules_state.scenario.map.stored_continent_count;
	return n ? int32_t{n}
	         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
	                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
}
// x and y wrapped once where the map wraps that way, as these values inline it.
// The value scaled by the AI's attitude toward q for an AI (the compared
// races' difference from 100), as the treaties' values do it.
int32_t by_attitude(civ3::GameState& rules_state, Player* p, int32_t q, int32_t v) {
	const int32_t r = static_cast<int32_t>(p->compare_races(rules_state, q));
	return civ3::diplomacy::by_affinity(rules_state, 100 - r, v, true);
}
// The value multiplied by the regard of the third player j that a person's
// deal names (relation k toward the AI), and by `strong` more where j is q.
int32_t by_third(civ3::GameState& rules_state, Player* p, int32_t q, int32_t j, uint32_t k, int32_t v, uint32_t strong) {
	if (j == -1) return v;
	v = v * (relation(rules_state, j, p->id, k) * 4 + 1);
	return j == q ? static_cast<int32_t>(static_cast<uint32_t>(v) << strong) : v;
}
// Of the players other has contact with and is not at war with (or that are
// out of the game), the one whose relation k toward p is the largest, other's
// own counting `own` times; with `ties`, other wins a tie.
int32_t third_of(civ3::GameState& rules_state, Player* p, int32_t other, uint32_t k, int32_t own, bool ties) {
	int32_t best = 0, found = -1;
	for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
		if (j == p->id || j > rules_state.game.last_player) continue;
		if (civ3::player(rules_state, other)->at_war[j] && civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id)) continue;
		if (other != j && !(civ3::player(rules_state, other)->contact[j] & Player::has_contact))
			continue;
		int32_t v = relation(rules_state, j, p->id, k);
		if (other == j) v = v * own;
		if (v > best || (ties && v > 0 && v == best && other == j)) {
			best = v;
			found = j;
		}
	}
	return found;
}
// The gold a turn that p can pay: a person's income, an AI's above a gold a
// city (computed again where there is any).
int32_t spare_income(civ3::GameState& rules_state, Player* p) {
	if (civ3::game::player_is_human(rules_state, p->id)) return p->compute_income(rules_state);
	if (p->compute_income(rules_state) - p->city_count - 1 < 0) return 0;
	const int32_t cities = p->city_count;
	return p->compute_income(rules_state) - cities - 1;
}
int32_t gold(int32_t amount) { return (amount * gold_value) / gold_divisor; }

} // namespace

int32_t civ3::Player::peace_value(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	int32_t v = rank_top - p->unknown_24;
	if (!p->at_war[q]) return v * value_scale;
	const int32_t theirs = civ3::player(rules_state, q)->city_count;
	const int32_t mine = p->city_count;
	v = v + civ3::checked_div(p->relations[q][Player::aggression] * 8, mine + theirs, "peace_value");
	const int32_t ratio = civ3::checked_div(theirs, mine < 1 ? 1 : mine, "peace_value");
	const int32_t share = ratio > 4 ? 4 : ratio;
	v = v + p->war_count(rules_state, false) + share;
	const auto governments = rules_state.scenario.governments;
	const int32_t weariness = governments[p->government].war_weariness;
	if (weariness == 2) v = v + 2;
	else if (weariness == 1) v = v + 1;
	bool exposed_near = false, exposed_far = false;
	Map* map = &rules_state.scenario.map;
	for (int32_t landmass = 0; landmass < ::landmass_count(rules_state); ++landmass) {
		auto&& targets = civ3::player(rules_state, q)->unknown_1608;
		City* city = find_city(&rules_state.city_list, targets[landmass]);
		if (!city || int32_t{city->owner} != p->id) continue;
		bool near = false, seen = false;
		for (int32_t k = 1; k < peace_tiles; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t x = civ3::map::wrap_coord(city->x + dx, map->width, map->wrap_flags & Map::wraps_x);
			const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			Tile* tile = map->tile_at(rules_state, x, y);
			if (static_cast<int16_t>(tile->get_landmass()) != landmass) continue;
			if (map::combat_occupier_at(rules_state, x, y, p->id, true) != q) continue;
			if (k < near_tiles) near = true;
			seen = true;
		}
		if (seen) {
			v = v + (near ? 2 : 1);
			if (map::count_units_at(rules_state, city->x, city->y, defenders, -1, 0, -1) == 0) {
				if (near) exposed_near = true;
				else exposed_far = true;
			}
		} else if (civ3::player(rules_state, q)->cities_on_landmass[landmass] > 0) {
			v = v + 1;
		}
	}
	if (exposed_near) v = v * 2;
	else if (exposed_far) v = (v * 3) / 2;
	if (p->alliances[q] != 0) v = v / 2;
	if (p->pact_count(rules_state) > 0) v = v / 2;
	return v * value_scale;
}

int32_t civ3::Player::pact_value(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	const int32_t rank = civ3::player(rules_state, q)->unknown_24;
	int32_t v = players_in_game(rules_state) + rank - 0x1f;
	const int32_t pacts = p->pact_count(rules_state);
	v = (pacts * pacts + 1) * v;
	const int32_t wars = p->war_count(rules_state, false);
	v = (wars * wars + 1) * v;
	if (!civ3::game::player_is_human(rules_state, p->id)) return by_attitude(rules_state, p, q, v) * value_scale;
	v = by_third(rules_state, p, q, p->third_of_relation_2(rules_state, q), relation_pacts, v, 4);
	return v * value_scale;
}

int32_t civ3::Player::passage_value(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	bool reason = pact(p->treaties[q]);
	for (int32_t j = 1; !reason && j < int32_t{Player::count}; ++j)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id) && p->at_war[j] && civ3::player(rules_state, q)->at_war[j]) reason = true;
	int32_t v = 0;
	if (!reason || (civ3::game::player_is_human(rules_state, p->id) && p->third_of_relation_3(rules_state, q) != -1)) {
		v = (players_in_game(rules_state) + civ3::player(rules_state, q)->unknown_24 - rank_top) / 4 + 1;
		IdList* cities = &rules_state.city_list;
		City* mine = find_city(cities, p->capital);
		City* theirs = find_city(cities, civ3::player(rules_state, q)->capital);
		int32_t distance = 1;
		if (mine && theirs) {
			Map* map = &rules_state.scenario.map;
			int32_t across = map->distance_x(int32_t{mine->x}, int32_t{theirs->x});
			across = across < 0 ? 0 - across : across;
			int32_t down = map->distance_y(int32_t{mine->y}, int32_t{theirs->y});
			down = down < 0 ? 0 - down : down;
			const int32_t most = across > down ? across : down, least = across < down ? across : down;
			distance = most - ((down + across) / 2 - least + 1) / 2;
		}
		v = v + civ3::checked_div(civ3::player(rules_state, q)->city_count * 4, distance, "passage_value");
		if (civ3::game::player_is_human(rules_state, p->id))
			v = by_third(rules_state, p, q, p->third_of_relation_3(rules_state, q), Player::sneak_attacks, v, 8);
	}
	if (!civ3::game::player_is_human(rules_state, p->id)) v = by_attitude(rules_state, p, q, v);
	return v * value_scale;
}

int32_t civ3::Player::alliance_value(civ3::GameState& rules_state, int32_t q, int32_t e) {
	Player* p = this;
	const int32_t rank = civ3::player(rules_state, q)->unknown_24;
	int32_t v = (players_in_game(rules_state) + rank) * 2 - 0x3f;
	if (City* capital = find_city(&rules_state.city_list, p->capital)) {
		Map* map = &rules_state.scenario.map;
		Tile* tile = map->tile_at(rules_state, capital->x, capital->y);
		const int32_t landmass = static_cast<int16_t>(tile->get_landmass());
		civ3::map::nearest_city(rules_state, int32_t{capital->x}, int32_t{capital->y}, e, landmass, static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
		v = v + civ3::checked_div(0x40, rules_state.nearest_city_distance, "alliance_value");
	}
	switch (static_cast<int32_t>(p->mood_toward(rules_state, e, 0))) {
	case 1: v = v + 1; break;
	case 2: v = v + 2; break;
	case 3: v = v + 4; break;
	case 4: v = v + 8; break;
	default: break;
	}
	const auto balance = [&] {
		return p->relations[e][Player::aggression] - relation(rules_state, e, p->id, Player::aggression);
	};
	if (p->at_war[e]) {
		if (const int32_t d = balance(); d > 0) v = v + civ3::checked_div(d, p->city_count < 1 ? 1 : p->city_count, "alliance_value");
	} else {
		int32_t w = v / 2;
		if (p->trades_resource_with(rules_state, e)) w = v / 2 / 2;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id) || !p->at_war[j] || !civ3::player(rules_state, e)->at_war[j]) continue;
			w = w / 2;
		}
		v = p->shares_landmass(rules_state, e) ? w : w / 2;
		if (civ3::player(rules_state, e)->pact_count(rules_state) > 0) v = v / 2;
		if (pact(p->treaties[e])) v = v / 2;
		v = civ3::checked_div(v, p->alliances_with_count(rules_state, e) + 1, "alliance_value");
		if (const int32_t d = balance(); d > 0) {
			const int32_t per_city = civ3::checked_div(d, p->city_count < 1 ? 1 : p->city_count, "alliance_value");
			v = civ3::checked_div(v, per_city + 1, "alliance_value");
		}
	}
	if (civ3::game::player_is_human(rules_state, p->id)) v = by_third(rules_state, p, q, p->third_of_relation_2(rules_state, q), relation_pacts, v, 4);
	return v * value_scale;
}

int32_t civ3::Player::embargo_value(civ3::GameState& rules_state, int32_t q, int32_t e) {
	Player* p = this;
	int32_t v = 0;
	if (!p->at_war[e] || civ3::player(rules_state, q)->at_war[e]) return v;
	Player* enemy = civ3::player(rules_state, e);
	for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
		biq::Resource* good = &rules_state.scenario.resources[g];
		if (!good->is_tradable()) continue;
		if (!enemy->can_import_from(rules_state, q, g, true, 0, false))
			continue;
		if (enemy->imports_resource(rules_state, g)) continue;
		biq::Resource* record = &rules_state.scenario.resources[g];
		if (record->is_strategic())
			v = v + enemy->strategic_value(rules_state, g, true, false);
		else
			v = v + enemy->luxury_value(rules_state, g, true, false);
	}
	return v / 4;
}

int32_t civ3::Player::communications_value(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	const int32_t cities = civ3::player(rules_state, q)->city_count;
	const int32_t more = civ3::player(rules_state, q)->tech_count - p->tech_count;
	int32_t v = (cities + 2) * value_scale + (more < 0 ? 0 : more) * value_scale;
	int32_t met = 0;
	for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id) && (p->contact[j] & Player::has_contact) &&
		    (civ3::player(rules_state, j)->contact[q] & Player::has_contact))
			++met;
	}
	if (met > 1) v = civ3::checked_div(v, met, "communications_value");
	return v;
}

int32_t civ3::Player::strategic_value(civ3::GameState& rules_state, int32_t good, bool offered, bool received) {
	Player* p = this;
	if (offered) {
		if (received) {
			if (p->uses_received_resource(good)) return 0;
		} else if (p->imports_resource(rules_state, good)) {
			return 0;
		}
	}
	int32_t n = 0;
	for (int32_t i = 0; i < worker_jobs; ++i) {
		biq::WorkerJob* job = &rules_state.scenario.worker_jobs[i];
		if (!p->has_tech(rules_state, job->required_tech)) continue;
		biq::WorkerJob* again = &rules_state.scenario.worker_jobs[i];
		for (uint32_t k = 0; k < 2; ++k) {
			if (again->required_resources[k] == good) {
				++n;
				break;
			}
		}
	}
	const auto techs = [&] { return rules_state.scenario.techs; };
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!p->can_build_improvement(rules_state, b, true)) continue;
		biq::Building* building = &rules_state.scenario.buildings[b];
		for (uint32_t k = 0; k < 2; ++k) {
			if (building->required_resources[k] != good) continue;
			++n;
			if (const int32_t t = building->required_tech; t != -1) {
				const int32_t era = techs()[t].era;
				if (era == p->era) n = n + era;
			}
			break;
		}
	}
	for (int32_t u = 0; u < rules_state.scenario.unit_type_count; ++u) {
		if (!p->can_build_unit(rules_state, u, 0, false)) continue;
		biq::UnitType* type = &rules_state.scenario.unit_types[u];
		for (uint32_t k = 0; k < 3; ++k) {
			if (type->required_resources[k] != good) continue;
			++n;
			if (const int32_t t = type->required_tech; t != -1) {
				const int32_t era = techs()[t].era;
				if (era == p->era) {
					n = n + era;
					if (type->unit_class == 0) ++n;
				}
			}
			break;
		}
	}
	int32_t v = (p->city_count / 3 + 1) * n;
	if (v > 0) {
		const uint32_t bits = rules_state.game.player_bits;
		const int32_t held = rules_state.scenario.map.resource_count(good);
		const int32_t lacking = std::popcount(bits) - held - 1;
		if (lacking > 0) v = v + lacking * 2;
	}
	return v * value_scale;
}

int32_t civ3::Player::luxury_value(civ3::GameState& rules_state, int32_t good, bool offered, bool received) {
	Player* p = this;
	if (offered) {
		if (received) {
			if (p->uses_received_resource(good)) return 0;
		} else if (p->imports_resource(rules_state, good)) {
			return 0;
		}
	}
	int32_t luxuries = offered && !received ? 1 : 0;
	for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
		if (!p->imports_resource(rules_state, g)) continue;
		biq::Resource* record = &rules_state.scenario.resources[g];
		if (record->is_luxury() && luxuries < luxury_most) ++luxuries;
	}
	int32_t markets = 0;
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || int32_t{city->owner} != p->id) continue;
		if (city->count_improvements_with_flag(rules_state, marketplace) > 0) ++markets;
	}
	int32_t v = 0;
	if (luxuries > 0) {
		const auto faces = [&](int32_t k) -> decltype(auto) { return ::civ3::source_literals::marketplace_luxury_faces.get()[k]; };
		v = (faces(luxuries) - faces(luxuries - 1) - 1) * markets + p->city_count;
		if (v > 0) {
			const uint32_t bits = rules_state.game.player_bits;
			const int32_t held = rules_state.scenario.map.resource_count(good);
			const int32_t lacking = std::popcount(bits) - held - 1;
			if (lacking > 0) v = v + lacking;
		}
	}
	return ((v + 1) / 2) * value_scale;
}

int32_t civ3::Player::city_value(civ3::GameState& rules_state, int32_t id) {
	Player* p = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	City* city = find_city(&rules_state.city_list, id);
	if (!city) return 0;
	const int32_t size = city->population.size;
	const int32_t race = p->race;
	const int32_t own = city->count_citizens_of_race(race);
	const int32_t again = city->count_citizens_of_race(race);
	int32_t v = (own * again + size * size) * 10;
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < city_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t x = map->wrap_x(city->x + dx);
		const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		Tile* tile = map->tile_at(rules_state, x, y);
		const int32_t resource = static_cast<int32_t>(tile->get_resource());
		if (resource == -1) continue;
		biq::Resource* record = &rules_state.scenario.resources[resource];
		if (record->is_tradable()) v = v + city_resource;
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if ((rules_state.scenario.buildings[b].characteristics & building_flag_4) != building_flag_4)
			continue;
		if (!city->has_improvement(rules_state, b, false)) continue;
		biq::Building* building = &rules_state.scenario.buildings[b];
		if (const int32_t g = building->required_government; g != -1 && g != p->government) continue;
		if (const int32_t t = building->obsolete_by; t != -1 && p->has_tech(rules_state, t)) continue;
		v = v + city_improvement;
	}
	const int32_t cities = p->city_count;
	if (cities < p->optimal_city_count(rules_state) * 2) v = v * 2;
	return v;
}

int32_t civ3::Player::unit_value(civ3::GameState& rules_state, int32_t id) {
	Player* p = this;
	Unit* unit = find_unit(&rules_state.unit_list, id);
	if (!unit) return 0;
	int32_t cost = p->unit_cost(rules_state, unit->type, true);
	if (unit->race == p->race) {
		if (p->compute_income(rules_state) < 0 && p->spare_unit_support(rules_state, p->government) == 0 &&
		    p->research != rules_state.scenario.tech_count && p->tax_rate > p->science_rate &&
		    p->turns_to_research(rules_state, p->research, false) > rules_state.scenario.rules.min_research_turns)
			cost = (cost * 2) / 3;
	} else {
		cost = (cost * 3) / 2;
	}
	return civ3::game::player_is_human(rules_state, civ3::player(rules_state, unit->owner)->id) ? cost : cost * 4;
}

// Pick a tradeable tech from q that best bridges *have toward *want, updating *tech and *have.
void civ3::Player::tech_to_make_up(civ3::GameState& rules_state, int32_t q, int32_t* tech, int32_t* have, int32_t* want, bool over) {
	Player* p = this;
	if (!tech || !have || !want) return;
	if ((*have) >= (*want)) return;
	int32_t best = 0, found = -1;
	Player* other = civ3::player(rules_state, q);
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		if (!other->has_tech(rules_state, t) || !static_cast<uint32_t>(p->can_research(rules_state, t))) continue;
		const int32_t v = static_cast<int32_t>(p->tech_value(rules_state, t, false, false));
		if (!static_cast<uint8_t>(p->would_trade_tech(rules_state, t, q))) continue;
		if (v > (*want) - (*have)) {
			if (!over || (v >= best && found != -1)) continue;
		} else if (v <= best) {
			continue;
		}
		best = v;
		found = t;
	}
	if (found == -1) return;
	(*tech) = found;
	(*have) = (*have) + best;
}

// Third player whose reputation record (trades, pacts, or passage) blocks deals with `other`, or -1.
int32_t civ3::Player::third_of_relation_1(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	return third_of(rules_state, p, other, Player::deals_broken, 1, true);
}

int32_t civ3::Player::third_of_relation_2(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	return third_of(rules_state, p, other, relation_pacts, 4, false);
}

int32_t civ3::Player::third_of_relation_3(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	return third_of(rules_state, p, other, Player::sneak_attacks, 4, false);
}

// Slot 0x94: evaluate a trade between `theirs` and `ours`, returning an answer code and optional shortfalls/third-party.
int32_t civ3::Player::consider_trade(civ3::GameState& rules_state, TripleList* theirs, TripleList* ours, int32_t q, uint32_t random_adjust, uint32_t by_attitude_flag, bool unchecked, bool no_city_gift, int32_t* shortfall, int32_t* lasting_shortfall, int32_t* third) {
	Player* p = this;
	for (int32_t* const& out : {shortfall, lasting_shortfall, third})
		if (out) (*out) = 0;
	if (!theirs || !ours) return answer_far;
	bool refuse = false, peace = false, pact_or_alliance = false, city = false, passage = false;
	bool world_map = false, territory_map = false, their_world_map = false, their_territory_map = false;
	bool gold_turn = false, their_gold_turn = false, gold_once = false, their_gold_once = false;
	int32_t got = 0, got_lasting = 0;
	Player* other = civ3::player(rules_state, q);
	const auto spare = [&](int32_t g) { return p->spare_resources[g] != 0; };
	for (TripleNode* node = theirs->head; node; node = node->next) {
		TripleNode* n = node;
		const int32_t kind = n->item[0], sub = n->item[1], amount = n->item[2];
		int32_t v = 0;
		switch (kind) {
		case item_treaty:
			if (sub == treaty_peace) {
				peace = true;
				v = p->peace_value(rules_state, q);
			} else if (sub == treaty_pact_item) {
				pact_or_alliance = true;
				if (!p->can_sign_pact(rules_state, q, false) && !pact(p->treaties[q])) refuse = true;
				v = p->pact_value(rules_state, q);
			} else if (sub == treaty_passage_item) {
				passage = true;
				if (!p->can_sign_passage(rules_state, q, 0) && !(p->treaties[q] & treaty_passage)) refuse = true;
				v = p->passage_value(rules_state, q);
			}
			break;
		case item_alliance:
			pact_or_alliance = true;
			if (!p->can_sign_alliance(rules_state, q, sub, false) && !(p->alliances[sub] & civ3::bit(q))) refuse = true;
			v = p->alliance_value(rules_state, q, sub);
			break;
		case item_embargo:
			if (!p->can_sign_embargo(rules_state, q, sub, false) && !(p->embargoes[sub] & civ3::bit(q))) refuse = true;
			v = p->embargo_value(rules_state, q, sub);
			break;
		case item_map:
			if (sub == map_world) {
				world_map = true;
				const int32_t without = territory_map ? static_cast<int32_t>(p->map_value(rules_state, q, true)) : 0;
				v = (static_cast<int32_t>(p->map_value(rules_state, q, false))) - without;
			} else if (sub == map_territory) {
				territory_map = true;
				if (!world_map) v = static_cast<int32_t>(p->map_value(rules_state, q, true));
			}
			break;
		case item_communications: v = p->communications_value(rules_state, sub); break;
		case item_strategic: v = p->strategic_value(rules_state, sub, true, unchecked); break;
		case item_luxury: v = p->luxury_value(rules_state, sub, true, unchecked); break;
		case item_gold:
			if (sub == gold_a_turn) {
				gold_turn = true;
				if (!unchecked && amount > spare_income(rules_state, other)) v = gold(spare_income(rules_state, other));
				else v = gold(amount);
			} else if (sub == gold_lump) {
				gold_once = true;
				v = amount;
			}
			break;
		case item_tech:
			if (static_cast<uint8_t>(p->would_trade_tech(rules_state, sub, q)))
				v = static_cast<int32_t>(p->tech_value(rules_state, sub, false, false));
			break;
		case item_city:
			city = true;
			v = p->city_value(rules_state, sub);
			v = v + other->city_value(rules_state, sub);
			break;
		case item_unit:
			v = p->unit_value(rules_state, sub);
			v = v + other->unit_value(rules_state, sub);
			break;
		default: break;
		}
		if (diplomacy::item_lasts(kind, sub, amount)) got_lasting = got_lasting + v;
		got = got + v;
	}
	int32_t given = 0, given_lasting = 0;
	for (TripleNode* node = ours->head; node; node = node->next) {
		TripleNode* n = node;
		const int32_t kind = n->item[0], sub = n->item[1], amount = n->item[2];
		int32_t v = 0;
		switch (kind) {
		case item_treaty:
			if (sub == treaty_peace) {
				peace = true;
				v = other->peace_value(rules_state, p->id);
			} else if (sub == treaty_pact_item) {
				pact_or_alliance = true;
				if (!other->can_sign_pact(rules_state, p->id, false) && !pact(other->treaties[p->id])) refuse = true;
				v = other->pact_value(rules_state, p->id);
			} else if (sub == treaty_passage_item) {
				passage = true;
				if (!other->can_sign_passage(rules_state, p->id, 0) && !(other->treaties[p->id] & treaty_passage))
					refuse = true;
				v = other->passage_value(rules_state, p->id);
			}
			break;
		case item_alliance:
			pact_or_alliance = true;
			if (!other->can_sign_alliance(rules_state, p->id, sub, false) &&
			    !(civ3::player(rules_state, q)->alliances[sub] & civ3::bit(p->id)))
				refuse = true;
			v = other->alliance_value(rules_state, p->id, sub);
			break;
		case item_embargo:
			if (!other->can_sign_embargo(rules_state, p->id, sub, false) &&
			    !(civ3::player(rules_state, q)->embargoes[sub] & civ3::bit(p->id)))
				refuse = true;
			v = other->embargo_value(rules_state, p->id, sub);
			break;
		case item_map:
			if (sub == map_world) {
				their_world_map = true;
				const int32_t without = their_territory_map
				                            ? other->map_value(rules_state, p->id, true)
				                            : 0;
				v = other->map_value(rules_state, p->id, false) - without;
			} else if (sub == map_territory) {
				their_territory_map = true;
				if (!their_world_map)
					v = other->map_value(rules_state, p->id, true);
			}
			break;
		case item_communications: v = other->communications_value(rules_state, sub); break;
		case item_strategic:
			v = other->strategic_value(rules_state, sub, true, unchecked);
			if (!unchecked && !spare(sub)) refuse = true;
			break;
		case item_luxury:
			v = other->luxury_value(rules_state, sub, true, unchecked);
			if (!unchecked && !spare(sub)) refuse = true;
			break;
		case item_gold:
			if (sub == gold_a_turn) {
				their_gold_turn = true;
				if (!unchecked && amount > spare_income(rules_state, p)) refuse = true;
				v = gold(amount);
			} else if (sub == gold_lump) {
				their_gold_once = true;
				v = amount;
			}
			break;
		case item_tech:
			v = other->tech_value(rules_state, sub, false, false);
			break;
		case item_city:
			city = true;
			v = other->city_value(rules_state, sub);
			v = v + p->city_value(rules_state, sub);
			break;
		case item_unit:
			v = other->unit_value(rules_state, sub);
			v = v + p->unit_value(rules_state, sub);
			break;
		default: break;
		}
		if (diplomacy::item_lasts(kind, sub, amount)) given_lasting = given_lasting + v;
		given = given + v;
	}
	if (!peace) {
		const bool haggle = (random_adjust & 0xFF) != 0, by_attitude = (by_attitude_flag & 0xFF) != 0;
		given = p->ai_adjust_value(rules_state, q, given, haggle, by_attitude);
		given_lasting = p->ai_adjust_value(rules_state, q, given_lasting, haggle, by_attitude);
	}
	int32_t answer = answer_refused;
	int32_t wanted = given;
	const auto name_third = [&](int32_t j, int32_t a) {
		if (third) (*third) = j;
		answer = a;
	};
	[&] {
		if (refuse) return;
		if ((gold_turn && their_gold_turn) || (gold_once && their_gold_once)) {
			const int32_t screen = civ3::game::the_interface().screen_player();
			if (civ3::net::is_multiplayer() || q != screen || p->id == screen) return;
		}
		if (!peace && got_lasting > 0 && given - given_lasting > 0) {
			const int32_t j = other->third_of_relation_1(rules_state, p->id);
			if (j != -1) {
				wanted = wanted * (relation(rules_state, j, q, Player::deals_broken) * 4 + 1);
				if (j == p->id) return name_third(j, answer_trades);
			}
		}
		if (city) {
			if (peace) {
				const bool many = static_cast<uint32_t>(theirs->count) > 1 && static_cast<uint32_t>(ours->count) > 1;
				if (many || !p->at_war[q]) return;
			} else if (wanted > 0 || no_city_gift) {
				return;
			}
		}
		if (got >= wanted) {
			answer = answer_accept;
		} else if (got > (wanted * 7) / 8) {
			answer = answer_close;
		} else if (got > wanted / 2) {
			answer = answer_far;
		} else {
			answer = answer_rejected;
			if (pact_or_alliance) {
				if (const int32_t j = other->third_of_relation_2(rules_state, p->id); j != -1) return name_third(j, answer_pacts);
			}
			if (passage) {
				if (const int32_t j = other->third_of_relation_3(rules_state, p->id); j != -1) return name_third(j, answer_passage);
			}
			if (!peace && got_lasting > 0 && wanted - given_lasting > 0) {
				if (const int32_t j = other->third_of_relation_1(rules_state, p->id); j != -1) return name_third(j, answer_trades);
			}
		}
	}();
	if (shortfall) (*shortfall) = got - wanted;
	if (lasting_shortfall) (*lasting_shortfall) = got_lasting - given_lasting;
	return answer;
}

