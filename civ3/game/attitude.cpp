// The AI's regard for the other players and its war plans
// (civ3/include/civ3/game/attitude.h, docs/re/diplomacy.md, "The AI's
// attitude"): the player's vtable slots attitude_toward, mood_toward,
// compare_races, relation_score, eight, would_yield_to_demand and
// roll_to_declare_war, the answer to a meeting, the war plans of the start
// of its turn, and the scaling of a value by the affinity of two races. The
// code is the same in both releases but for the compilers' arrangement of
// registers.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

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
#include "civ3/override.h"

#include <climits>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(count_bits);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(flavors_affinity);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t relation_row = 19 * 4;
// The relations' fields (Player::Relation) that these read by name.
constexpr uint32_t r_deals_broken = Player::deals_broken, r_sneak_attacks = Player::sneak_attacks,
                   r_aggression = Player::aggression, r_aggression_now = Player::aggression_now,
                   r_units_lost = Player::units_lost, r_threats = Player::threats;
// The contact's bits of intruders: present, and a threat (player_turn.cpp).
constexpr uint32_t contact_present = 8, contact_threat = 0x10;
// The contact's bit of a war plotted, which the war's choice sets.
constexpr uint32_t contact_war_plotted = 0x20;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact that no code sets (docs/re/diplomacy.md).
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
// The scaling's ways (FlavorRelationType): linear, square, cubic, steps.
enum Way : int32_t { linear = 0, square = 1, cubic = 2, steps = 3 };
// The player's slot that a war plotted calls, with its argument.
constexpr uint32_t war_plotted_arg = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset) {
	return {c.mem, global + u32(q) * player_size + offset};
}
int32_t player_id(const Cpu& c, int32_t q) { return others<int32_t>(c, civ3::globals::players_id, q, 0); }
bool in_game(const Cpu& c, int32_t q) { return (civ3::the_game(c).player_bits() & bit(player_id(c, q))) != 0; }
bool human(const Cpu& c, int32_t q) { return (civ3::the_game(c).human_players() & bit(player_id(c, q))) != 0; }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
// Another player's relation of index k toward `toward`.
Field<int32_t> their_relation(const Cpu& c, int32_t q, int32_t toward, uint32_t k) {
	return others<int32_t>(c, civ3::globals::players_relations, q, u32(toward) * relation_row + 4 * k);
}
int32_t at_most(int32_t v, int32_t most) { return v < most ? v : most; }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
civ3::biq::Civilization civilization(const Cpu& c, int32_t race) {
	return civ3::Ptr<civ3::biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}
int32_t aggression(Cpu& c, int32_t race) {
	return static_cast<int32_t>(civ3::call_virtual(c, civilization(c, race).addr, civ3::biq::Civilization::effective_aggression));
}
int32_t count_bits(Cpu& c, uint32_t bits) { return static_cast<int32_t>(civ3::call(c, civ3_count_bits, {bits})); }
int32_t draw(Cpu& c, int32_t limit) {
	return civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), u32(limit)) & 0xFFFF;
}
// Its lead in aggression suffered from other over the other's from it.
int32_t aggression_lead(const Cpu& c, Player p, int32_t other) {
	return static_cast<int32_t>(u32(p.relations()[u32(other)][r_aggression]) -
	                            u32(their_relation(c, other, p.id(), r_aggression)));
}
// Half of the map's height and width together, truncated.
int32_t half_map(const Cpu& c) {
	const Map map = civ3::the_map(c);
	return plus(map.height(), map.width()) / 2;
}
// A slot of the player's that answers a value of two arguments.
int32_t mood(Cpu& c, Player p, int32_t other) {
	return static_cast<int32_t>(civ3::call_virtual(c, p.addr, Player::mood_toward, {u32(other), 0}));
}

} // namespace

namespace civ3::diplomacy {

// The original stores the value as a float in its frame, computes its
// share apart from the scaling, (1 - portion) * value, and adds the scaled
// share to it, portion * scaled, on the x87 at the guest's precision; _ftol
// truncates. The first three ways use the cdecl's third argument's slot for
// the product they load, which the original writes there too.
int32_t by_affinity(Cpu& c, int32_t affinity, int32_t value, bool toward) {
	const float f = static_cast<float>(static_cast<double>(value));
	const double portion = rc::ldf32(c.mem, globals::flavor_relation_portion);
	rc::fpush(c, rc::ldf32(c.mem, globals::float_1));
	rc::farith(c, 0, portion, '-', false);
	rc::farith(c, 0, static_cast<double>(f), '*', false);
	// High affinities weigh more where `toward` and the value's sign agree.
	const bool high = toward == (value > 0);
	const int32_t way = Field<int32_t>(c.mem, globals::flavor_relation_type);
	if (way >= linear && way <= cubic) {
		int32_t power = affinity;
		uint32_t factor = globals::flavor_linear;
		if (way >= square) power = times(power, affinity), factor = globals::flavor_square;
		if (way == cubic) power = times(power, affinity), factor = globals::flavor_cubic;
		const int32_t t = times(high ? power : static_cast<int32_t>(u32(affinity_whole) - u32(power)), value);
		Field<int32_t>(c.mem, c.esp + 0xc) = t;
		rc::fpush(c, static_cast<double>(t));
		rc::farith(c, 0, rc::ldf32(c.mem, factor), '*', false);
	} else {
		rc::fpush(c, static_cast<double>(f));
		if (way == steps) {
			// Twice, once or half the value by the affinity's step, the
			// other way round where low affinities weigh more.
			const int32_t level = affinity > affinity_high ? 2 : affinity > affinity_low ? 1 : 0;
			const int32_t k = high ? level : 2 - level;
			if (k == 2) rc::farith(c, 0, FST(0), '+', false);
			else if (k == 0) rc::farith(c, 0, rc::ldf32(c.mem, globals::float_half), '*', false);
		}
	}
	rc::farith(c, 0, portion, '*', false);
	rc::farith(c, 0, FST(1), '+', false);
	const auto v = static_cast<int32_t>(direct<crt::_ftol>(c));
	rc::fpop(c);
	return v;
}

} // namespace civ3::diplomacy

namespace civ3::players {

int32_t attitude_toward(Cpu& c, Player p, int32_t other, bool alone) {
	const auto r = [&](uint32_t k) { return int32_t{p.relations()[u32(other)][k]}; };
	int32_t s = aggression(c, p.race());
	s = plus(s, times(r(0), 4));
	s = plus(s, at_most(times(r(r_deals_broken), 4), 8));
	s = plus(s, at_most(times(r(2), 8), 16));
	s = plus(s, plus(at_most(times(r(r_sneak_attacks), 2), 4), times(r(4), 4)));
	const int32_t f5 = at_most(r(5), 10);
	s = plus(s, plus(static_cast<int32_t>(u32(times(r(6), 2)) - u32(r(7)) + u32(r(8))), f5));
	s = static_cast<int32_t>(u32(s) - u32(at_most(r(9) / 10, 10)));
	const int32_t f10 = at_most(r(10), 1);
	s = plus(s, static_cast<int32_t>(u32(times(plus(r(12), times(r(11), 2)), 16)) - u32(f10)));
	s = plus(s, at_most(r(r_aggression), 10));
	s = plus(s, at_most(r(r_aggression_now), 10));
	const int32_t f15 = at_most(r(15), 10);
	s = plus(s, static_cast<int32_t>(u32(times(r(16), 16)) + u32(r(r_threats)) + u32(r(r_units_lost)) - u32(f15)));
	// Its units of the other's race.
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u{c.mem, units.object(i)};
		if (u && u.owner() == p.id() && u.race() == others<int32_t>(c, globals::players_race, other, 0)) ++s;
	}
	// The other's alliances and embargoes against it.
	if (others<uint32_t>(c, globals::players_alliances, other, 4 * u32(p.id())) != 0) s = plus(s, 10);
	if (others<uint32_t>(c, globals::players_embargoes, other, 4 * u32(p.id())) != 0)
		s = plus(s, p.at_war()[u32(other)] ? 2 : 10);
	const bool war = p.at_war()[u32(other)] != 0;
	if (war || (p.contact()[u32(other)] & contact_threat)) s = plus(s, 5);
	else if (p.contact()[u32(other)] & contact_present) ++s;
	// Their governments, against its own and its race's favourite and
	// shunned.
	const int32_t government = others<int32_t>(c, globals::players_government, other, 0);
	const biq::Civilization civ = civilization(c, p.race());
	if (government != p.government()) s = plus(s, government == civ.shunned_government() ? 5 : 1);
	else if (government == civ.favourite_government()) s = plus(s, -5);
	// Their culture: far below its own half, or above twice its own.
	const int32_t theirs = Culture(c.mem, globals::players_culture + u32(other) * player_size).total();
	if (theirs < p.culture().total() / 2) ++s;
	else if (theirs > times(p.culture().total(), 2)) --s;
	if (p.embassy()[u32(other)]) s = plus(s, war ? 1 : -2);
	if (civilization(c, others<int32_t>(c, globals::players_race, other, 0)).culture_group() == civ.culture_group()) --s;
	if (direct<trades_resource_with>(c, p, other)) s = plus(s, -5);
	const uint32_t treaty = p.treaties()[u32(other)];
	if ((treaty & treaty_4) || (treaty & treaty_pact)) s = plus(s, -10);
	if (treaty & treaty_passage) s = plus(s, -5);
	s = plus(s, times(-direct<alliances_with_count>(c, p, other), 2));
	// The wars it shares with the other, by the other's aggression suffered
	// from those it fights, and the embargoes of the other's against them.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, q) || !p.at_war()[u32(q)]) continue;
		if (others<uint8_t>(c, globals::players_at_war, other, u32(q))) {
			s = static_cast<int32_t>(u32(s) - u32(at_most(their_relation(c, q, other, r_aggression_now), 1)));
			s = plus(s, static_cast<int32_t>(u32(-3) - u32(at_most(their_relation(c, q, other, 4), 2))));
			s = static_cast<int32_t>(u32(s) - u32(at_most(their_relation(c, q, other, 5), 4)));
			s = static_cast<int32_t>(u32(s) - u32(at_most(their_relation(c, q, other, r_aggression), 5)));
		} else if (others<uint32_t>(c, globals::players_embargoes, other, 4 * u32(q)) != 0) {
			s = plus(s, -2);
		}
	}
	int32_t total = direct<diplomacy::by_affinity>(
		c, static_cast<int32_t>(call_virtual(c, p.addr, Player::compare_races, {u32(other)})), s, false);
	// What the players it has contact with think of the other, by its
	// affinity with each.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || q == other || q > the_game(c).unknown_144()) continue;
		if (p.at_war()[u32(q)] && in_game(c, q)) continue;
		if (!(p.contact()[u32(q)] & Player::has_contact)) continue;
		int32_t v = at_most(their_relation(c, q, other, 0), 2);
		v = plus(v, at_most(their_relation(c, q, other, r_deals_broken), 2));
		v = plus(v, at_most(their_relation(c, q, other, 2), 3));
		v = plus(v, at_most(their_relation(c, q, other, r_sneak_attacks), 1));
		v = plus(v, at_most(their_relation(c, q, other, 16), 8));
		v = plus(at_most(their_relation(c, q, other, r_units_lost), 1), v);
		const auto affinity = static_cast<int32_t>(call_virtual(c, p.addr, Player::compare_races, {u32(q)}));
		total = plus(total, direct<diplomacy::by_affinity>(c, affinity, v, false));
	}
	if (total < 0 && p.at_war()[u32(other)]) total = 0;
	if (!alone && total < 0 && others<int32_t>(c, globals::players_unknown_24, other, 0) > p.unknown_24()) total /= 2;
	const int32_t hi = half_map(c), lo = -hi;
	if (hi < lo || total < lo) return lo;
	return total > hi ? hi : total;
}

int32_t mood_toward(Cpu& c, Player p, int32_t other, int32_t alone) {
	const auto attitude = static_cast<int32_t>(call_virtual(c, p.addr, Player::attitude_toward, {u32(other), u32(alone)}));
	const int32_t half = half_map(c);
	if (attitude < -half / 10) return 0;
	if (attitude > half / 10) return mood_hostile;
	if (attitude < 0) return 1;
	return attitude > 0 ? 3 : 2;
}

int32_t compare_races(Cpu& c, Player p, int32_t other) {
	const uint32_t ours = civilization(c, p.race()).flavours();
	const uint32_t theirs = civilization(c, others<int32_t>(c, globals::players_race, other, 0)).flavours();
	return static_cast<int32_t>(call_method(c, civ3_flavors_affinity, the_scenario(c).flavors().get(), {ours, theirs}));
}

int32_t relation_score(Cpu& c, Player p, int32_t other) {
	const int32_t sum = plus(plus(p.relations()[u32(other)][0], their_relation(c, other, p.id(), 0)), 1);
	return times(sum / 2, 8);
}

int32_t eight(Cpu&, Player) { return 8; }

bool would_meet_with(Cpu& c, Player p, int32_t other) {
	if (!p.at_war()[u32(other)]) return true;
	const int32_t wait = p.unknown_bb0()[u32(other)];
	if (wait == 0) return true;
	if (wait >= no_meeting_wait) return false;
	const int32_t cities = p.city_count() < 1 ? 1 : p.city_count();
	return aggression_lead(c, p, other) / cities >= wait;
}

bool would_yield_to_demand(Cpu& c, Player p, int32_t other, int32_t amount) {
	if (mood(c, p, other) == mood_hostile) return false;
	Field<int32_t> grudge = p.unknown_c30()[u32(other)];
	if (grudge <= static_cast<int32_t>(0u - u32(amount))) return false;
	grudge = plus(grudge, amount);
	return true;
}

bool roll_to_declare_war(Cpu& c, Player p, int32_t other) {
	const auto government = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(p.government())];
	int32_t s = aggression(c, p.race());
	const int32_t weariness = government.war_weariness();
	if (weariness == 2) s = plus(s, -2);
	else if (weariness == 1) --s;
	switch (mood(c, p, other)) {
	case 0: s = plus(s, static_cast<int32_t>(1u - u32(count_bits(c, the_game(c).player_bits())))); break;
	case 1: --s; break;
	case 3: ++s; break;
	case mood_hostile: s = plus(s, plus(count_bits(c, the_game(c).player_bits()), -1)); break;
	default: break;
	}
	const int32_t lead = aggression_lead(c, p, other);
	if (lead > 0) s = static_cast<int32_t>(u32(s) - u32(lead / (p.city_count() < 1 ? 1 : p.city_count())));
	const int32_t their_rank = others<int32_t>(c, globals::players_unknown_24, other, 0);
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer)) == 0)
		s = plus(s, draw(c, static_cast<int32_t>(u32(rank_top) - u32(their_rank))));
	else
		s = plus(s, static_cast<int32_t>(u32(rank_top) - u32(their_rank / 2)));
	return s >= static_cast<int32_t>(u32(rank_top) - u32(p.unknown_24()));
}

// The original keeps the treaty, then its pact's bit, in its argument's
// slot, which its `ret 4` leaves to the dead stack.
bool cannot_plot_war_against(Cpu& c, Player p, int32_t other) {
	if (p.unknown_bb0()[u32(other)] > 0) return true;
	const uint32_t treaty = p.treaties()[u32(other)];
	if (treaty & treaty_4) return true;
	if (human(c, other) && others<int32_t>(c, globals::players_unknown_24, other, 0) == rank_strongest) return false;
	int32_t odds = 1;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, q) && p.at_war()[u32(q)] && others<uint8_t>(c, globals::players_at_war, other, u32(q))) odds = plus(odds, 2);
	if (treaty & treaty_pact) odds = plus(odds, 2);
	odds = plus(odds, times(direct<alliances_with_count>(c, p, other), 2));
	return draw(c, odds) != 0;
}

int32_t war_target_value(Cpu& c, Player p, int32_t other) {
	int32_t v = times(static_cast<int32_t>(u32(count_bits(c, the_game(c).player_bits())) +
	                                       u32(others<int32_t>(c, globals::players_unknown_24, other, 0)) - u32(rank_top)),
	                  2);
	// The other's city nearest its capital: the closer, the better.
	if (const City capital{c.mem, the_city_list(c).object(p.capital())}) {
		const Map map = the_map(c);
		const int32_t index = static_cast<int32_t>(
			(u32(times(map.width() >> 1, int32_t{capital.y()}))
		     + (u32(static_cast<uint16_t>(capital.x())) >> 1)) & 0xFFFF);
		const auto landmass = static_cast<int16_t>(call_virtual(c, direct<map::tile>(c, map, index).addr, Tile::get_landmass));
		call(c, civ3_find_nearest_city,
		     {u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), u32(other), u32(int32_t{landmass}), 0xFFFFFFFFu,
		      0xFFFFFFFFu, 0});
		// The value find_nearest_city leaves (docs/re/players.md).
		const int32_t found = Field<int32_t>(c.mem, globals::unknown_009e5ce4);
		if (found == 0) divide_error(c, "player_war_target_value");
		v = plus(v, 0x40 / found);
	}
	switch (mood(c, p, other)) {
	case 1: v = plus(v, 1); break;
	case 2: v = plus(v, 2); break;
	case 3: v = plus(v, 4); break;
	case mood_hostile: v = plus(v, 8); break;
	default: break;
	}
	// Its military units per city: the fewer, the better.
	const int32_t cities = others<int32_t>(c, globals::players_city_count, other, 0);
	const auto by_strategy = [&](uint32_t k) {
		return int32_t{Field<int16_t>(c.mem, globals::players_units_by_strategy + u32(other) * player_size + 2 * k)};
	};
	const int32_t units = plus(by_strategy(1), by_strategy(0)) / (cities < 1 ? 1 : cities);
	if (units == 0) v = plus(v, 4);
	else if (units == 1) v = plus(v, 2);
	else if (units == 2) v = plus(v, 1);
	if (others<int32_t>(c, globals::players_government, other, 0) == the_scenario(c).transition_government()) ++v;
	// The strongest, with twice the points of the second.
	if (human(c, other) && others<int32_t>(c, globals::players_unknown_24, other, 0) == rank_strongest) {
		const int32_t second = the_game(c).players_by_rank()[rank_strongest - 1];
		if (others<int32_t>(c, globals::players_unknown_28, other, 0) > times(others<int32_t>(c, globals::players_unknown_28, second, 0), 2))
			v = plus(v, v);
	}
	if (direct<trades_resource_with>(c, p, other)) v = times(v, 3) / 4;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, q) && p.at_war()[u32(q)] && others<uint8_t>(c, globals::players_at_war, other, u32(q))) v = times(v, 2) / 3;
	if (!direct<shares_landmass>(c, p, other)) v /= 2;
	if (direct<pact_count>(c, player_at(c, other)) > 0) v /= 2;
	const uint32_t treaty = p.treaties()[u32(other)];
	if ((treaty & treaty_4) || (treaty & treaty_pact)) v /= 2;
	v /= plus(direct<alliances_with_count>(c, p, other), 1);
	const int32_t lead = aggression_lead(c, p, other);
	if (lead <= 0) return v;
	const int32_t per_city = lead / (p.city_count() < 1 ? 1 : p.city_count());
	return v / plus(per_city, 1);
}

void choose_war(Cpu& c, Player p) {
	int32_t best = 0, target = -1;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, q) || q == p.id() || p.at_war()[u32(q)] || !(p.contact()[u32(q)] & Player::has_contact)) continue;
		if (direct<cannot_plot_war_against>(c, p, q)) continue;
		const int32_t v = direct<war_target_value>(c, p, q);
		if (v > best) best = v, target = q;
	}
	if (target == -1) return;
	p.contact()[u32(target)] |= contact_war_plotted;
	call_virtual(c, p.addr, Player::slot_44, {war_plotted_arg});
}

} // namespace civ3::players

CIV3_ADAPTER(player_attitude_toward, civ3::players::attitude_toward);
CIV3_ADAPTER(player_mood_toward, civ3::players::mood_toward);
CIV3_ADAPTER(player_compare_races, civ3::players::compare_races);
CIV3_ADAPTER(player_relation_score, civ3::players::relation_score);
CIV3_ADAPTER(player_eight, civ3::players::eight);
CIV3_ADAPTER(player_ai_would_meet_with, civ3::players::would_meet_with);
CIV3_ADAPTER(player_would_yield_to_demand, civ3::players::would_yield_to_demand);
CIV3_ADAPTER(player_roll_to_declare_war, civ3::players::roll_to_declare_war);
CIV3_ADAPTER(player_cannot_plot_war_against, civ3::players::cannot_plot_war_against);
CIV3_ADAPTER(player_war_target_value, civ3::players::war_target_value);
CIV3_ADAPTER(player_ai_choose_war, civ3::players::choose_war);
CIV3_ADAPTER(diplomacy_by_affinity, civ3::diplomacy::by_affinity);
