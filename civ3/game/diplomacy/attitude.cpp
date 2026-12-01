// AI attitude, mood, race affinity, demand responses, and war-target selection.

#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/map_queries.h"
#include "civ3/exe_names.h"
#include "civ3/game/attitude.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

#include <bit>
#include <climits>
#include <algorithm>

namespace {

namespace source_literals {

CIV3_LITERAL(flavor_cubic, float, 0x1.0c6f7a0000000p-17f);
CIV3_LITERAL(flavor_linear, float, 0x1.47ae140000000p-6f);
CIV3_LITERAL(flavor_square, float, 0x1.a36e2e0000000p-12f);

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
// The relations' fields (Player::Relation) that these read by name.
constexpr uint32_t r_deals_broken = Player::deals_broken, r_sneak_attacks = Player::sneak_attacks,
                   r_aggression = Player::aggression, r_aggression_now = Player::aggression_now,
                   r_units_lost = Player::units_lost, r_threats = Player::threats;
// Intruder contact bits: present and threat.
constexpr uint32_t contact_present = 8, contact_threat = 0x10;
// The contact's bit of a war plotted, which the war's choice sets.
constexpr uint32_t contact_war_plotted = 0x20;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact that no code sets.
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// The power rank of the strongest player, and the ranks' top.
constexpr int32_t rank_strongest = 0x1f, rank_top = 0x20;
// The waits (unknown_bb0) from which the AI would not meet at war.
constexpr int32_t no_meeting_wait = 5;
// The mood of the most hostile.
constexpr int32_t mood_hostile = 4;
// The factors of the affinity, its square and its cube that make 50, 2500
// and 125000 one (the floats' constants), and the steps of the fourth way.
constexpr int32_t affinity_whole = 100, affinity_high = 60, affinity_low = 30;
enum Way : int32_t { linear = 0, square = 1, cubic = 2, steps = 3 };

// Another player's relation of index k toward `toward`.
int32_t& their_relation(civ3::GameState& rules_state, int32_t q, int32_t toward, uint32_t k) {
	return civ3::player(rules_state, q)->relations[toward][static_cast<int32_t>(k)];
}
int32_t aggression(civ3::GameState& rules_state, int32_t race) {
	return static_cast<int32_t>(civ3::scenario::civilization(rules_state, race)->effective_aggression(rules_state));
}
int32_t draw(civ3::GameState& rules_state, int32_t limit) {
	return rules_state.game.random.draw(static_cast<uint32_t>(limit)) & 0xFFFF;
}
// Its lead in aggression suffered from other over the other's from it.
int32_t aggression_lead(civ3::GameState& rules_state, Player* p, int32_t other) {
	return static_cast<int32_t>(static_cast<uint32_t>(p->relations[other][static_cast<int32_t>(r_aggression)]) -
	                            static_cast<uint32_t>(their_relation(rules_state, other, p->id, r_aggression)));
}
// Half of the map's height and width together, truncated.
int32_t half_map(civ3::GameState& rules_state) {
	Map* map = &rules_state.scenario.map;
	return (map->height + map->width) / 2;
}
// A slot of the player's that answers a value of two arguments.
int32_t mood(civ3::GameState& rules_state, Player* p, int32_t other) {
	return static_cast<int32_t>(p->mood_toward(rules_state, other, 0));
}

} // namespace

namespace civ3::diplomacy {

// Blend `value` with its affinity-scaled counterpart by FlavorRelationPortion.
int32_t by_affinity(civ3::GameState& rules_state, int32_t affinity, int32_t value, bool toward) {
	const float f = static_cast<float>(static_cast<double>(value));
	const double portion = static_cast<double>(rules_state.flavor_relation_portion);
	const double unscaled = (static_cast<double>(::civ3::source_literals::float_1.get()) - portion) * static_cast<double>(f);
	// High affinities weigh more where `toward` and the value's sign agree.
	const bool high = toward == (value > 0);
	const int32_t way = rules_state.flavor_relation_type;
	double scaled;
	if (way >= linear && way <= cubic) {
		int32_t power = affinity;
		float factor = ::source_literals::flavor_linear.get();
		if (way >= square) power = power * affinity, factor = ::source_literals::flavor_square.get();
		if (way == cubic) power = power * affinity, factor = ::source_literals::flavor_cubic.get();
		const int32_t t = (high ? power : static_cast<int32_t>(static_cast<uint32_t>(affinity_whole) - static_cast<uint32_t>(power))) * value;
		scaled = static_cast<double>(t) * static_cast<double>(factor);
	} else {
		scaled = static_cast<double>(f);
		if (way == steps) {
			// Twice, once or half the value by the affinity's step, the
			// other way round where low affinities weigh more.
			const int32_t level = affinity > affinity_high ? 2 : affinity > affinity_low ? 1 : 0;
			const int32_t k = high ? level : 2 - level;
			if (k == 2) scaled += scaled;
			else if (k == 0) scaled *= static_cast<double>(::civ3::source_literals::float_half.get());
		}
	}
	return civ3::ftol(scaled * portion + unscaled);
}

} // namespace civ3::diplomacy

int32_t civ3::Player::attitude_toward(civ3::GameState& rules_state, int32_t other, int32_t alone_flag) {
	Player* p = this;
	// The flag's low byte, as the slot's caller passes it.
	const bool alone = static_cast<uint8_t>(alone_flag) != 0;
	const auto r = [&](uint32_t k) { return int32_t{p->relations[other][static_cast<int32_t>(k)]}; };
	int32_t s = ::aggression(rules_state, p->race);
	s = s + r(0) * 4;
	s = s + std::min<int32_t>(r(r_deals_broken) * 4, 8);
	s = s + std::min<int32_t>(r(2) * 8, 16);
	s = s + std::min<int32_t>(r(r_sneak_attacks) * 2, 4) + r(4) * 4;
	const int32_t f5 = std::min<int32_t>(r(5), 10);
	s = s + (static_cast<int32_t>(static_cast<uint32_t>(r(6) * 2) - static_cast<uint32_t>(r(7)) + static_cast<uint32_t>(r(8)))) + f5;
	s = static_cast<int32_t>(static_cast<uint32_t>(s) - static_cast<uint32_t>(std::min<int32_t>(r(9) / 10, 10)));
	const int32_t f10 = std::min<int32_t>(r(10), 1);
	s = s + (static_cast<int32_t>(static_cast<uint32_t>((r(12) + r(11) * 2) * 16) - static_cast<uint32_t>(f10)));
	s = s + std::min<int32_t>(r(r_aggression), 10);
	s = s + std::min<int32_t>(r(r_aggression_now), 10);
	const int32_t f15 = std::min<int32_t>(r(15), 10);
	s = s + (static_cast<int32_t>(static_cast<uint32_t>(r(16) * 16) + static_cast<uint32_t>(r(r_threats)) + static_cast<uint32_t>(r(r_units_lost)) - static_cast<uint32_t>(f15)));
	// Its units of the other's race.
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (u && u->owner == p->id && u->race == civ3::player(rules_state, other)->race) ++s;
	}
	// The other's alliances and embargoes against it.
	if (civ3::player(rules_state, other)->alliances[p->id] != 0) s = s + 10;
	if (civ3::player(rules_state, other)->embargoes[p->id] != 0)
		s = s + (p->at_war[other] ? 2 : 10);
	const bool war = p->at_war[other] != 0;
	if (war || (p->contact[other] & contact_threat)) s = s + 5;
	else if (p->contact[other] & contact_present) ++s;
	// Their governments, against its own and its race's favourite and
	// shunned.
	const int32_t government = civ3::player(rules_state, other)->government;
	biq::Civilization* civ = civ3::scenario::civilization(rules_state, p->race);
	if (government != p->government) s = s + (government == civ->shunned_government ? 5 : 1);
	else if (government == civ->favourite_government) s = s - 5;
	// Their culture: far below its own half, or above twice its own.
	const int32_t theirs = civ3::player(rules_state, other)->culture.total;
	if (theirs < p->culture.total / 2) ++s;
	else if (theirs > p->culture.total * 2) --s;
	if (p->embassy[other]) s = s + (war ? 1 : -2);
	if (civ3::scenario::civilization(rules_state, civ3::player(rules_state, other)->race)->culture_group == civ->culture_group) --s;
	if (p->trades_resource_with(rules_state, other)) s = s - 5;
	const uint32_t treaty = p->treaties[other];
	if ((treaty & treaty_4) || (treaty & treaty_pact)) s = s - 10;
	if (treaty & treaty_passage) s = s - 5;
	s = s - p->alliances_with_count(rules_state, other) * 2;
	// The wars it shares with the other, by the other's aggression suffered
	// from those it fights, and the embargoes of the other's against them.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !p->at_war[q]) continue;
		if (civ3::player(rules_state, other)->at_war[q]) {
			s = static_cast<int32_t>(static_cast<uint32_t>(s) - static_cast<uint32_t>(std::min<int32_t>(their_relation(rules_state, q, other, r_aggression_now), 1)));
			s = s + (static_cast<int32_t>(static_cast<uint32_t>(-3) - static_cast<uint32_t>(std::min<int32_t>(their_relation(rules_state, q, other, 4), 2))));
			s = static_cast<int32_t>(static_cast<uint32_t>(s) - static_cast<uint32_t>(std::min<int32_t>(their_relation(rules_state, q, other, 5), 4)));
			s = static_cast<int32_t>(static_cast<uint32_t>(s) - static_cast<uint32_t>(std::min<int32_t>(their_relation(rules_state, q, other, r_aggression), 5)));
		} else if (civ3::player(rules_state, other)->embargoes[q] != 0) {
			s = s - 2;
		}
	}
	int32_t total = diplomacy::by_affinity(rules_state, static_cast<int32_t>(p->compare_races(rules_state, other)), s, false);
	// What the players it has contact with think of the other, by its
	// affinity with each.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p->id || q == other || q > rules_state.game.last_player) continue;
		if (p->at_war[q] && civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
		if (!(p->contact[q] & Player::has_contact)) continue;
		int32_t v = std::min<int32_t>(their_relation(rules_state, q, other, 0), 2);
		v = v + std::min<int32_t>(their_relation(rules_state, q, other, r_deals_broken), 2);
		v = v + std::min<int32_t>(their_relation(rules_state, q, other, 2), 3);
		v = v + std::min<int32_t>(their_relation(rules_state, q, other, r_sneak_attacks), 1);
		v = v + std::min<int32_t>(their_relation(rules_state, q, other, 16), 8);
		v = std::min<int32_t>(their_relation(rules_state, q, other, r_units_lost), 1) + v;
		const auto affinity = static_cast<int32_t>(p->compare_races(rules_state, q));
		total = total + diplomacy::by_affinity(rules_state, affinity, v, false);
	}
	if (total < 0 && p->at_war[other]) total = 0;
	if (!alone && total < 0 && civ3::player(rules_state, other)->unknown_24 > p->unknown_24) total /= 2;
	const int32_t hi = half_map(rules_state), lo = -hi;
	if (hi < lo || total < lo) return lo;
	return total > hi ? hi : total;
}

int32_t civ3::Player::mood_toward(civ3::GameState& rules_state, int32_t other, int32_t alone) {
	Player* p = this;
	const auto attitude = p->attitude_toward(rules_state, other, alone);
	const int32_t half = half_map(rules_state);
	if (attitude < -half / 10) return 0;
	if (attitude > half / 10) return mood_hostile;
	if (attitude < 0) return 1;
	return attitude > 0 ? 3 : 2;
}

int32_t civ3::Player::compare_races(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	const uint32_t ours = civ3::scenario::civilization(rules_state, p->race)->flavours;
	const uint32_t theirs = civ3::scenario::civilization(rules_state, civ3::player(rules_state, other)->race)->flavours;
	return rules_state.scenario.flavors->affinity(ours, theirs);
}

int32_t civ3::Player::relation_score(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	const int32_t sum = p->relations[other][0] + their_relation(rules_state, other, p->id, 0) + 1;
	return sum / 2 * 8;
}

int32_t civ3::Player::eight() {
	return 8;
}

bool civ3::Player::would_meet_with(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	if (!p->at_war[other]) return true;
	const int32_t wait = p->unknown_bb0[other];
	if (wait == 0) return true;
	if (wait >= no_meeting_wait) return false;
	const int32_t cities = p->city_count < 1 ? 1 : p->city_count;
	return aggression_lead(rules_state, p, other) / cities >= wait;
}

bool civ3::Player::would_yield_to_demand(civ3::GameState& rules_state, int32_t other, int32_t amount) {
	Player* p = this;
	if (mood(rules_state, p, other) == mood_hostile) return false;
	int32_t& grudge = p->unknown_c30[other];
	if (grudge <= static_cast<int32_t>(0u - static_cast<uint32_t>(amount))) return false;
	grudge = grudge + amount;
	return true;
}

uint8_t civ3::Player::roll_to_declare_war(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	auto& government = rules_state.scenario.governments[p->government];
	int32_t s = ::aggression(rules_state, p->race);
	const int32_t weariness = government.war_weariness;
	if (weariness == 2) s = s - 2;
	else if (weariness == 1) --s;
	switch (mood(rules_state, p, other)) {
	case 0: s = s + (static_cast<int32_t>(1u - static_cast<uint32_t>(std::popcount(rules_state.game.player_bits)))); break;
	case 1: --s; break;
	case 3: ++s; break;
	case mood_hostile: s = s + std::popcount(rules_state.game.player_bits) - 1; break;
	default: break;
	}
	const int32_t lead = aggression_lead(rules_state, p, other);
	if (lead > 0) s = static_cast<int32_t>(static_cast<uint32_t>(s) - static_cast<uint32_t>(lead / (p->city_count < 1 ? 1 : p->city_count)));
	const int32_t their_rank = civ3::player(rules_state, other)->unknown_24;
	if (civ3::net::is_multiplayer() == 0)
		s = s + draw(rules_state, static_cast<int32_t>(static_cast<uint32_t>(rank_top) - static_cast<uint32_t>(their_rank)));
	else
		s = s + (static_cast<int32_t>(static_cast<uint32_t>(rank_top) - static_cast<uint32_t>(their_rank / 2)));
	return s >= static_cast<int32_t>(static_cast<uint32_t>(rank_top) - static_cast<uint32_t>(p->unknown_24));
}

bool civ3::Player::cannot_plot_war_against(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	if (p->unknown_bb0[other] > 0) return true;
	const uint32_t treaty = p->treaties[other];
	if (treaty & treaty_4) return true;
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, other)->id) && civ3::player(rules_state, other)->unknown_24 == rank_strongest) return false;
	int32_t odds = 1;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && p->at_war[q] && civ3::player(rules_state, other)->at_war[q]) odds = odds + 2;
	if (treaty & treaty_pact) odds = odds + 2;
	odds = odds + p->alliances_with_count(rules_state, other) * 2;
	return draw(rules_state, odds) != 0;
}

int32_t civ3::Player::war_target_value(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	int32_t v = (static_cast<int32_t>(static_cast<uint32_t>(std::popcount(rules_state.game.player_bits)) +
	                                       static_cast<uint32_t>(civ3::player(rules_state, other)->unknown_24) - static_cast<uint32_t>(rank_top))) * 2;
	// The other's city nearest its capital: the closer, the better.
	if (City* capital{static_cast<City*>(rules_state.city_list.object(p->capital))}) {
		Map* map = &rules_state.scenario.map;
		const int32_t index = static_cast<int32_t>(
			(static_cast<uint32_t>((map->width >> 1) * int32_t{capital->y})
		     + (static_cast<uint32_t>(static_cast<uint16_t>(capital->x)) >> 1)) & 0xFFFF);
		const auto landmass = static_cast<int16_t>(map->tile(rules_state, index)->get_landmass());
		civ3::map::nearest_city(rules_state, int32_t{capital->x}, int32_t{capital->y}, other, int32_t{landmass}, static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), nullptr);
		// The value find_nearest_city leaves.
		const int32_t found = rules_state.nearest_city_distance;
		if (found == 0) divide_error("Player::war_target_value");
		v = v + 0x40 / found;
	}
	switch (mood(rules_state, p, other)) {
	case 1: v = v + 1; break;
	case 2: v = v + 2; break;
	case 3: v = v + 4; break;
	case mood_hostile: v = v + 8; break;
	default: break;
	}
	// Its military units per city: the fewer, the better.
	const int32_t cities = civ3::player(rules_state, other)->city_count;
	const auto by_strategy = [&](uint32_t k) {
		return int32_t{civ3::player(rules_state, other)->units_by_strategy[static_cast<int32_t>(k)]};
	};
	const int32_t units = (by_strategy(1) + by_strategy(0)) / (cities < 1 ? 1 : cities);
	if (units == 0) v = v + 4;
	else if (units == 1) v = v + 2;
	else if (units == 2) v = v + 1;
	if (civ3::player(rules_state, other)->government == rules_state.scenario.transition_government) ++v;
	// The strongest, with twice the points of the second.
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, other)->id) && civ3::player(rules_state, other)->unknown_24 == rank_strongest) {
		const int32_t second = rules_state.game.players_by_rank[rank_strongest - 1];
		if (civ3::player(rules_state, other)->unknown_28 > civ3::player(rules_state, second)->unknown_28 * 2)
			v = v + v;
	}
	if (p->trades_resource_with(rules_state, other)) v = (v * 3) / 4;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && p->at_war[q] && civ3::player(rules_state, other)->at_war[q]) v = (v * 2) / 3;
	if (!p->shares_landmass(rules_state, other)) v /= 2;
	if (civ3::player(rules_state, other)->pact_count(rules_state) > 0) v /= 2;
	const uint32_t treaty = p->treaties[other];
	if ((treaty & treaty_4) || (treaty & treaty_pact)) v /= 2;
	v /= p->alliances_with_count(rules_state, other) + 1;
	const int32_t lead = aggression_lead(rules_state, p, other);
	if (lead <= 0) return v;
	const int32_t per_city = lead / (p->city_count < 1 ? 1 : p->city_count);
	return v / (per_city + 1);
}

void civ3::Player::choose_war(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t best = 0, target = -1;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || q == p->id || p->at_war[q] || !(p->contact[q] & Player::has_contact)) continue;
		if (p->cannot_plot_war_against(rules_state, q)) continue;
		const int32_t v = p->war_target_value(rules_state, q);
		if (v > best) best = v, target = q;
	}
	if (target == -1) return;
	p->contact[target] |= contact_war_plotted;
	p->recompute_landmasses(rules_state, true);
}

