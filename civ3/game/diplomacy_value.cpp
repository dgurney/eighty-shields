// The AI's value of a deal (civ3/include/civ3/game/player.h,
// docs/re/diplomacy.md, "The AI's value of a deal"): its answer to a deal,
// through its value of each kind of item of both sides (peace, the treaties,
// alliances and embargoes, communications, resources, cities and units),
// and the third player whose relations an answer names. The code is the
// same in both releases but for the compilers' arrangement of blocks and
// registers.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. neighbor_offset's offsets stay where
// the original's frame has them, and the calls go below them.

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
#include "civ3/override.h"

#include <climits>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(count_bits);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(map_resource_count);
CIV3_RECOMPILED(player_imports_resource);
CIV3_RECOMPILED(player_uses_received_resource);
CIV3_RECOMPILED(player_can_import_from);
CIV3_RECOMPILED(player_can_build_improvement);
CIV3_RECOMPILED(player_can_build_unit);
CIV3_RECOMPILED(player_can_research);
CIV3_RECOMPILED(player_unit_cost);
CIV3_RECOMPILED(resource_is_tradable);
CIV3_RECOMPILED(resource_is_strategic);
CIV3_RECOMPILED(resource_is_luxury);
CIV3_RECOMPILED(city_count_citizens_of_race);
CIV3_RECOMPILED(city_count_improvements_with_flag);
CIV3_RECOMPILED(player_ai_adjust_value);
CIV3_RECOMPILED(player_ai_map_value);
CIV3_RECOMPILED(player_ai_tech_value);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
using rc::Cpu;
namespace biq = civ3::biq;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact (docs/re/diplomacy.md).
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// The relation field that the values of pacts and alliances read beside
// Player::Relation's named ones [what: not known].
constexpr uint32_t relation_pacts = 2;
// The power rank's top (unknown_24's), and the scale of every value.
constexpr int32_t rank_top = 0x20, value_scale = 20;
// The items' kinds (docs/re/diplomacy.md, "Deals").
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_map = 3, item_communications = 4,
                  item_strategic = 5, item_luxury = 6, item_gold = 7, item_tech = 8, item_city = 9, item_unit = 10;
// A treaty's sub-kinds, a map's and gold's.
constexpr int32_t treaty_peace = 0, treaty_pact_item = 1, treaty_passage_item = 2;
constexpr int32_t map_world = 0, map_territory = 1, gold_a_turn = 0, gold_lump = 1;
// consider_trade's answers (docs/re/diplomacy.md).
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* where) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, where);
	return a / b;
}
int32_t half(int32_t v) { return v / 2; }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
// Another player's field of `who`, at the players_ global of its field.
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset) {
	return {c.mem, global + u32(q) * player_size + offset};
}
int32_t player_id(const Cpu& c, int32_t q) { return others<int32_t>(c, civ3::globals::players_id, q, 0); }
bool in_game(const Cpu& c, int32_t q) { return (civ3::the_game(c).player_bits() & bit(player_id(c, q))) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
// Player j's relation field k toward who, at the players' relations' global.
int32_t relation(const Cpu& c, int32_t j, int32_t who, uint32_t k) {
	return others<int32_t>(c, civ3::globals::players_relations, j, u32(who) * 19 * 4 + k * 4);
}
bool pact(uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); }
int32_t players_in_game(Cpu& c) {
	return static_cast<int32_t>(civ3::call(c, civ3_count_bits, {civ3::the_game(c).player_bits()}));
}
// The map's count of landmasses, as map::continent_count gives it.
int32_t landmass_count(const Cpu& c) {
	const uint16_t n = Field<uint16_t>(c.mem, civ3::globals::map_landmass_count);
	return n ? int32_t{n}
	         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, civ3::globals::map_landmass_high)) -
	                                u32(Field<int32_t>(c.mem, civ3::globals::map_landmass_low)) + 1);
}
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + (u32(x) & 0xFFFF) / 2) & 0xFFFF;
}
// x and y wrapped once where the map wraps that way, as these values inline it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	return v >= size ? minus(v, size) : v;
}
// The value scaled by the AI's attitude toward q for an AI (the compared
// races' difference from 100), as the treaties' values do it.
int32_t by_attitude(Cpu& c, Player p, int32_t q, int32_t v) {
	const int32_t r = static_cast<int32_t>(civ3::call_virtual(c, p.addr, Player::compare_races, {u32(q)}));
	return civ3::direct<civ3::diplomacy::by_affinity>(c, minus(100, r), v, true);
}
// The value multiplied by the regard of the third player j that a person's
// deal names (relation k toward the AI), and by `strong` more where j is q.
int32_t by_third(const Cpu& c, Player p, int32_t q, int32_t j, uint32_t k, int32_t v, uint32_t strong) {
	if (j == -1) return v;
	v = times(v, plus(times(relation(c, j, p.id(), k), 4), 1));
	return j == q ? static_cast<int32_t>(u32(v) << strong) : v;
}
// Of the players other has contact with and is not at war with (or that are
// out of the game), the one whose relation k toward p is the largest, other's
// own counting `own` times; with `ties`, other wins a tie.
int32_t third_of(Cpu& c, Player p, int32_t other, uint32_t k, int32_t own, bool ties) {
	int32_t best = 0, found = -1;
	for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
		if (j == p.id() || j > civ3::the_game(c).unknown_144()) continue;
		if (others<uint8_t>(c, civ3::globals::players_at_war, other, u32(j)) && in_game(c, j)) continue;
		if (other != j && !(others<uint32_t>(c, civ3::globals::players_contact, other, u32(j) * 4) & Player::has_contact))
			continue;
		int32_t v = relation(c, j, p.id(), k);
		if (other == j) v = times(v, own);
		if (v > best || (ties && v > 0 && v == best && other == j)) {
			best = v;
			found = j;
		}
	}
	// The original pops its result's slot into ecx, which callers read.
	c.ecx = u32(found);
	return found;
}
// The gold a turn that p can pay: a person's income, an AI's above a gold a
// city (computed again where there is any).
int32_t spare_income(Cpu& c, Player p) {
	if (human(c, p.id())) return civ3::direct<civ3::players::compute_income>(c, p);
	if (minus(minus(civ3::direct<civ3::players::compute_income>(c, p), p.city_count()), 1) < 0) return 0;
	const int32_t cities = p.city_count();
	return minus(minus(civ3::direct<civ3::players::compute_income>(c, p), cities), 1);
}
int32_t gold(int32_t amount) { return times(amount, gold_value) / gold_divisor; }

} // namespace

namespace civ3::players {

// The value of peace with q, at war with it: its rank's distance from the
// top, the war's balance per city, q's cities beside its own, its wars and
// its government's war weariness; on each landmass where q's city of
// unknown_1608 is its own, 1 or 2 for q's units around it (2 where next to
// it) and more for a city they find without defenders, or 1 where q has
// cities there; less with an alliance against q or a pact. At peace, the
// rank's distance alone.
int32_t peace_value(Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	int32_t v = minus(rank_top, p.unknown_24());
	if (!p.at_war()[u32(q)]) return times(v, value_scale);
	const int32_t theirs = others<int32_t>(c, globals::players_city_count, q, 0);
	const int32_t mine = p.city_count();
	v = plus(v, quotient(c, times(p.relations()[u32(q)][Player::aggression], 8), plus(mine, theirs), "peace_value"));
	const int32_t ratio = quotient(c, theirs, mine < 1 ? 1 : mine, "peace_value");
	const int32_t share = ratio > 4 ? 4 : ratio;
	v = plus(v, plus(direct<war_count>(c, p, false), share));
	const auto governments = Ptr<biq::Government>(c.mem, globals::scenario_governments);
	const int32_t weariness = governments[u32(p.government())].war_weariness();
	if (weariness == 2) v = plus(v, 2);
	else if (weariness == 1) v = plus(v, 1);
	bool exposed_near = false, exposed_far = false;
	const Map map = the_map(c);
	for (int32_t landmass = 0; landmass < landmass_count(c); ++landmass) {
		const uint32_t targets = others<uint32_t>(c, globals::players_unknown_1608, q, 0);
		const City city = find_city(the_city_list(c), Field<int32_t>(c.mem, targets + 4 * u32(landmass)));
		if (!city || int32_t{city.owner()} != p.id()) continue;
		bool near = false, seen = false;
		for (int32_t k = 1; k < peace_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t x = wrapped(plus(city.x(), Field<int32_t>(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x);
			const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y)));
			if (static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass)) != landmass) continue;
			if (direct_at<map::combat_occupier_at>(c, depth, x, y, p.id(), true) != q) continue;
			if (k < near_tiles) near = true;
			seen = true;
		}
		if (seen) {
			v = plus(v, near ? 2 : 1);
			if (direct_at<map::count_units_at>(c, depth, city.x(), city.y(), defenders, -1, 0, -1) == 0) {
				if (near) exposed_near = true;
				else exposed_far = true;
			}
		} else if (Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_cities_on_landmass, q, 0) + 4 * u32(landmass)) > 0) {
			v = plus(v, 1);
		}
	}
	if (exposed_near) v = times(v, 2);
	else if (exposed_far) v = half(times(v, 3));
	if (p.alliances()[u32(q)] != 0) v = half(v);
	if (direct<pact_count>(c, p) > 0) v = half(v);
	return times(v, value_scale);
}

// The value of a mutual protection pact with q: q's rank among the players
// in the game, by the pacts and wars it has (each squared); for an AI scaled
// by its attitude, for a person by the regard of the third player in pacts.
int32_t pact_value(Cpu& c, Player p, int32_t q) {
	const int32_t rank = others<int32_t>(c, globals::players_unknown_24, q, 0);
	int32_t v = minus(plus(players_in_game(c), rank), 0x1f);
	const int32_t pacts = direct<pact_count>(c, p);
	v = times(plus(times(pacts, pacts), 1), v);
	const int32_t wars = direct<war_count>(c, p, false);
	v = times(plus(times(wars, wars), 1), v);
	if (!human(c, p.id())) return times(by_attitude(c, p, q, v), value_scale);
	v = by_third(c, p, q, direct<third_of_relation_2>(c, p, q), relation_pacts, v, 4);
	return times(v, value_scale);
}

// The value of a right of passage with q: without a pact with q or a common
// enemy, q's rank among the players and its cities by the distance between
// their capitals; with one, none, but for a person with a third player of
// regard in passage. For an AI scaled by its attitude, for a person by that
// third player's regard.
int32_t passage_value(Cpu& c, Player p, int32_t q) {
	bool reason = pact(p.treaties()[u32(q)]);
	for (int32_t j = 1; !reason && j < int32_t{Player::count}; ++j)
		if (in_game(c, j) && p.at_war()[u32(j)] && others<uint8_t>(c, globals::players_at_war, q, u32(j))) reason = true;
	int32_t v = 0;
	if (!reason || (human(c, p.id()) && direct<third_of_relation_3>(c, p, q) != -1)) {
		v = plus(minus(plus(players_in_game(c), others<int32_t>(c, globals::players_unknown_24, q, 0)), rank_top) / 4, 1);
		const IdList cities = the_city_list(c);
		const City mine = find_city(cities, p.capital());
		const City theirs = find_city(cities, others<int32_t>(c, globals::players_capital, q, 0));
		int32_t distance = 1;
		if (mine && theirs) {
			const Map map = the_map(c);
			int32_t across = direct<map::distance_x>(c, map, int32_t{mine.x()}, int32_t{theirs.x()});
			across = across < 0 ? minus(0, across) : across;
			int32_t down = direct<map::distance_y>(c, map, int32_t{mine.y()}, int32_t{theirs.y()});
			down = down < 0 ? minus(0, down) : down;
			const int32_t most = across > down ? across : down, least = across < down ? across : down;
			distance = minus(most, half(plus(minus(half(plus(down, across)), least), 1)));
		}
		v = plus(v, quotient(c, times(others<int32_t>(c, globals::players_city_count, q, 0), 4), distance, "passage_value"));
		if (human(c, p.id()))
			v = by_third(c, p, q, direct<third_of_relation_3>(c, p, q), Player::sneak_attacks, v, 8);
	}
	if (!human(c, p.id())) v = by_attitude(c, p, q, v);
	return times(v, value_scale);
}

// The value of an alliance with q against e: twice q's rank among the
// players, the distance from its capital to e's nearest city on its
// landmass, its mood toward e; at war with e the war's balance per city;
// else halved for a resource trade with e, each enemy common with e, no
// landmass shared with e, e's pacts and its own pact with e, and divided by
// its alliances against e and the war's balance per city; for a person by
// the regard of the third player in pacts.
int32_t alliance_value(Cpu& c, Player p, int32_t q, int32_t e) {
	const int32_t rank = others<int32_t>(c, globals::players_unknown_24, q, 0);
	int32_t v = minus(times(plus(players_in_game(c), rank), 2), 0x3f);
	if (const City capital = find_city(the_city_list(c), p.capital())) {
		const Map map = the_map(c);
		const Tile tile = direct<map::tile>(c, map, static_cast<int32_t>(tile_index(map, capital.x(), capital.y())));
		const int32_t landmass = static_cast<int16_t>(call_virtual(c, tile.addr, Tile::get_landmass));
		call(c, civ3_find_nearest_city,
		     {u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), u32(e), u32(landmass), none, none, 0});
		v = plus(v, quotient(c, 0x40, Field<int32_t>(c.mem, globals::unknown_009e5ce4), "alliance_value"));
	}
	switch (static_cast<int32_t>(call_virtual(c, p.addr, Player::mood_toward, {u32(e), 0}))) {
	case 1: v = plus(v, 1); break;
	case 2: v = plus(v, 2); break;
	case 3: v = plus(v, 4); break;
	case 4: v = plus(v, 8); break;
	default: break;
	}
	const auto balance = [&] {
		return minus(p.relations()[u32(e)][Player::aggression], relation(c, e, p.id(), Player::aggression));
	};
	if (p.at_war()[u32(e)]) {
		if (const int32_t d = balance(); d > 0) v = plus(v, quotient(c, d, p.city_count() < 1 ? 1 : p.city_count(), "alliance_value"));
	} else {
		int32_t w = half(v);
		if (direct<trades_resource_with>(c, p, e)) w = half(half(v));
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			if (!in_game(c, j) || !p.at_war()[u32(j)] || !others<uint8_t>(c, globals::players_at_war, e, u32(j))) continue;
			w = half(w);
		}
		v = direct<shares_landmass>(c, p, e) ? w : half(w);
		if (direct<pact_count>(c, player_at(c, e)) > 0) v = half(v);
		if (pact(p.treaties()[u32(e)])) v = half(v);
		v = quotient(c, v, plus(direct<alliances_with_count>(c, p, e), 1), "alliance_value");
		if (const int32_t d = balance(); d > 0) {
			const int32_t per_city = quotient(c, d, p.city_count() < 1 ? 1 : p.city_count(), "alliance_value");
			v = quotient(c, v, plus(per_city, 1), "alliance_value");
		}
	}
	if (human(c, p.id())) v = by_third(c, p, q, direct<third_of_relation_2>(c, p, q), relation_pacts, v, 4);
	return times(v, value_scale);
}

// The value of an embargo with q against e, at war with e while q is not:
// a quarter of what e's resources that q could give it are worth to e,
// those e does not import already.
int32_t embargo_value(Cpu& c, Player p, int32_t q, int32_t e) {
	int32_t v = 0;
	if (!p.at_war()[u32(e)] || others<uint8_t>(c, globals::players_at_war, q, u32(e))) return v;
	const Player enemy = player_at(c, e);
	for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
		const uint32_t good = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(g) * sizeof(biq::Resource::Layout);
		if (!static_cast<uint8_t>(call_method(c, civ3_resource_is_tradable, good))) continue;
		if (!static_cast<uint8_t>(call_method(c, civ3_player_can_import_from, enemy.addr, {u32(q), u32(g), 1, 0, 0})))
			continue;
		if (static_cast<uint8_t>(call_method(c, civ3_player_imports_resource, enemy.addr, {u32(g)}))) continue;
		const uint32_t record = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(g) * sizeof(biq::Resource::Layout);
		if (static_cast<uint8_t>(call_method(c, civ3_resource_is_strategic, record)))
			v = plus(v, direct<strategic_value>(c, enemy, g, true, false));
		else
			v = plus(v, direct<luxury_value>(c, enemy, g, true, false));
	}
	return v / 4;
}

// The value of communications with q: 20 for each of q's cities and two,
// and for each tech q has more, divided among the players in the game that
// both have contact with (itself and q among them).
int32_t communications_value(Cpu& c, Player p, int32_t q) {
	const int32_t cities = others<int32_t>(c, globals::players_city_count, q, 0);
	const int32_t more = minus(others<int32_t>(c, globals::players_unknown_1a0, q, 0), p.unknown_1a0());
	int32_t v = plus(times(plus(cities, 2), value_scale), times(more < 0 ? 0 : more, value_scale));
	int32_t met = 0;
	for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
		if (in_game(c, j) && (p.contact()[u32(j)] & Player::has_contact) &&
		    (others<uint32_t>(c, globals::players_contact, j, u32(q) * 4) & Player::has_contact))
			++met;
	}
	if (met > 1) v = quotient(c, v, met, "communications_value");
	return v;
}

// The value of a strategic resource to p, none where it is `offered` and
// p has it already (imports it, or with `received` uses a copy it receives): a
// point for each worker job of a known tech, improvement and unit it can
// build that needs it, and their techs' era where it is p's (and a land
// unit's one more); by its cities, and more where few players have it.
int32_t strategic_value(Cpu& c, Player p, int32_t good, bool offered, bool received) {
	if (offered) {
		if (received) {
			if (static_cast<uint8_t>(call_method(c, civ3_player_uses_received_resource, p.addr, {u32(good)}))) return 0;
		} else if (static_cast<uint8_t>(call_method(c, civ3_player_imports_resource, p.addr, {u32(good)}))) {
			return 0;
		}
	}
	int32_t n = 0;
	for (int32_t i = 0; i < worker_jobs; ++i) {
		const biq::WorkerJob job = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(i)];
		if (!direct<has_tech>(c, p, job.required_tech())) continue;
		const biq::WorkerJob again = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(i)];
		for (uint32_t k = 0; k < 2; ++k) {
			if (again.required_resources()[k] == good) {
				++n;
				break;
			}
		}
	}
	const auto techs = [&] { return Ptr<biq::Tech>(c.mem, globals::scenario_techs); };
	for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
		if (!static_cast<uint8_t>(call_method(c, civ3_player_can_build_improvement, p.addr, {u32(b), 1}))) continue;
		const biq::Building building = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
		for (uint32_t k = 0; k < 2; ++k) {
			if (building.required_resources()[k] != good) continue;
			++n;
			if (const int32_t t = building.required_tech(); t != -1) {
				const int32_t era = techs()[u32(t)].era();
				if (era == p.era()) n = plus(n, era);
			}
			break;
		}
	}
	for (int32_t u = 0; u < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++u) {
		if (!static_cast<uint8_t>(call_method(c, civ3_player_can_build_unit, p.addr, {u32(u), 0, 0}))) continue;
		const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u)];
		for (uint32_t k = 0; k < 3; ++k) {
			if (type.required_resources()[k] != good) continue;
			++n;
			if (const int32_t t = type.required_tech(); t != -1) {
				const int32_t era = techs()[u32(t)].era();
				if (era == p.era()) {
					n = plus(n, era);
					if (type.unit_class() == 0) ++n;
				}
			}
			break;
		}
	}
	int32_t v = times(plus(p.city_count() / 3, 1), n);
	if (v > 0) {
		const uint32_t bits = the_game(c).player_bits();
		const int32_t held = static_cast<int32_t>(call_method(c, civ3_map_resource_count, globals::map, {u32(good)}));
		const int32_t lacking = minus(minus(static_cast<int32_t>(call(c, civ3_count_bits, {bits})), held), 1);
		if (lacking > 0) v = plus(v, times(lacking, 2));
	}
	return times(v, value_scale);
}

// The value of a luxury to p, none where it is `offered` and p has it
// already: the happy faces one more luxury brings in its cities with
// marketplaces (counting it as one more where offered without `received`),
// and its cities; more where few players have it.
int32_t luxury_value(Cpu& c, Player p, int32_t good, bool offered, bool received) {
	if (offered) {
		if (received) {
			if (static_cast<uint8_t>(call_method(c, civ3_player_uses_received_resource, p.addr, {u32(good)}))) return 0;
		} else if (static_cast<uint8_t>(call_method(c, civ3_player_imports_resource, p.addr, {u32(good)}))) {
			return 0;
		}
	}
	int32_t luxuries = offered && !received ? 1 : 0;
	for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
		if (!static_cast<uint8_t>(call_method(c, civ3_player_imports_resource, p.addr, {u32(g)}))) continue;
		const uint32_t record = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(g) * sizeof(biq::Resource::Layout);
		if (static_cast<uint8_t>(call_method(c, civ3_resource_is_luxury, record)) && luxuries < luxury_most) ++luxuries;
	}
	int32_t markets = 0;
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || int32_t{city.owner()} != p.id()) continue;
		if (static_cast<int32_t>(call_method(c, civ3_city_count_improvements_with_flag, city.addr, {marketplace})) > 0) ++markets;
	}
	int32_t v = 0;
	if (luxuries > 0) {
		const auto faces = [&](int32_t k) { return Field<int32_t>(c.mem, globals::marketplace_luxury_faces + 4 * u32(k)).get(); };
		v = plus(times(minus(minus(faces(luxuries), faces(luxuries - 1)), 1), markets), p.city_count());
		if (v > 0) {
			const uint32_t bits = the_game(c).player_bits();
			const int32_t held = static_cast<int32_t>(call_method(c, civ3_map_resource_count, globals::map, {u32(good)}));
			const int32_t lacking = minus(minus(static_cast<int32_t>(call(c, civ3_count_bits, {bits})), held), 1);
			if (lacking > 0) v = plus(v, lacking);
		}
	}
	return times(half(plus(v, 1)), value_scale);
}

// The value of a city to p: its citizens of p's race (squared) and its size
// (squared), by ten; 100 for each tradable resource around it, 200 for each
// of its improvements of BLDG flag 4 that p's government allows and no tech
// of p's has made obsolete; twice that while p has fewer than twice its
// optimal cities. None for no city.
int32_t city_value(Cpu& c, Player p, int32_t id) {
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	const City city = find_city(the_city_list(c), id);
	if (!city) return 0;
	const int32_t size = city.population().size();
	const int32_t race = p.race();
	const int32_t own = static_cast<int32_t>(method_at(c, depth, civ3_city_count_citizens_of_race, city.addr, {u32(race)}));
	const int32_t again = static_cast<int32_t>(method_at(c, depth, civ3_city_count_citizens_of_race, city.addr, {u32(race)}));
	int32_t v = times(plus(times(own, again), times(size, size)), 10);
	const Map map = the_map(c);
	for (int32_t k = 0; k < city_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
		const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y)));
		const int32_t resource = static_cast<int32_t>(virtual_at(c, depth, tile.addr, Tile::get_resource));
		if (resource == -1) continue;
		const uint32_t record = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(resource) * sizeof(biq::Resource::Layout);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, record))) v = plus(v, city_resource);
	}
	for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
		if ((Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].characteristics() & building_flag_4) != building_flag_4)
			continue;
		if (!direct_at<cities::has_improvement>(c, depth, city, b, false)) continue;
		const biq::Building building = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
		if (const int32_t g = building.required_government(); g != -1 && g != p.government()) continue;
		if (const int32_t t = building.obsolete_by(); t != -1 && direct_at<has_tech>(c, depth, p, t)) continue;
		v = plus(v, city_improvement);
	}
	const int32_t cities = p.city_count();
	if (cities < times(direct_at<optimal_city_count>(c, depth, p), 2)) v = times(v, 2);
	return v;
}

// The value of a unit to p: its cost, by two thirds for one of p's race
// while p runs a deficit with no spare support and taxes above science on a
// long research, else by three halves; four times that for a unit of an AI.
// None for no unit.
int32_t unit_value(Cpu& c, Player p, int32_t id) {
	const Unit unit = find_unit(the_unit_list(c), id);
	if (!unit) return 0;
	int32_t cost = static_cast<int32_t>(call_method(c, civ3_player_unit_cost, p.addr, {u32(unit.type()), 1}));
	if (unit.race() == p.race()) {
		if (direct<compute_income>(c, p) < 0 && direct<spare_unit_support>(c, p, p.government()) == 0 &&
		    p.research() != Field<int32_t>(c.mem, globals::scenario_tech_count) && p.tax_rate() > p.science_rate() &&
		    direct<research_turns>(c, p, p.research(), false) > the_scenario(c).rules().min_research_turns())
			cost = times(cost, 2) / 3;
	} else {
		cost = half(times(cost, 3));
	}
	return human(c, player_id(c, unit.owner())) ? cost : times(cost, 4);
}

// The tech that q has and p can research, which q would give (slot 0xa4),
// whose value to p best makes up the difference from *have to *want: the
// largest within it, or with `over` the smallest above it where none is
// within; it goes to *tech and its value is added to *have.
void tech_to_make_up(Cpu& c, Player p, int32_t q, gaddr<int32_t> tech, gaddr<int32_t> have, gaddr<int32_t> want, bool over) {
	if (!tech.addr || !have.addr || !want.addr) return;
	if (Field<int32_t>(c.mem, have.addr) >= Field<int32_t>(c.mem, want.addr)) return;
	int32_t best = 0, found = -1;
	const Player other = player_at(c, q);
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
		if (!direct<has_tech>(c, other, t) || !call_method(c, civ3_player_can_research, p.addr, {u32(t)})) continue;
		const int32_t v = static_cast<int32_t>(call_virtual(c, p.addr, Player::tech_value, {u32(t), 0, 0}));
		if (!static_cast<uint8_t>(call_virtual(c, p.addr, Player::slot_a4, {u32(t), u32(q)}))) continue;
		if (v > minus(Field<int32_t>(c.mem, want.addr), Field<int32_t>(c.mem, have.addr))) {
			if (!over || (v >= best && found != -1)) continue;
		} else if (v <= best) {
			continue;
		}
		best = v;
		found = t;
	}
	if (found == -1) return;
	Field<int32_t>(c.mem, tech.addr) = found;
	Field<int32_t>(c.mem, have.addr) = plus(Field<int32_t>(c.mem, have.addr), best);
}

// The third player whose regard for p a deal with other turns on: of those
// other has contact with and is not at war with (or that are out of the
// game), the one whose relation toward p in trades (other's own winning a
// tie), in pacts (other's own counting 4 times) or in passage (the same) is
// the largest; -1 for none.
int32_t third_of_relation_1(Cpu& c, Player p, int32_t other) {
	return third_of(c, p, other, Player::deals_broken, 1, true);
}
int32_t third_of_relation_2(Cpu& c, Player p, int32_t other) {
	return third_of(c, p, other, relation_pacts, 4, false);
}
int32_t third_of_relation_3(Cpu& c, Player p, int32_t other) {
	return third_of(c, p, other, Player::sneak_attacks, 4, false);
}

// The AI's answer to a deal with q (slot 0x94): its value of what q gives
// (`theirs`, by its own values) against what it gives (`ours`, by q's),
// both lasting and in all; an item it cannot sign, gold a turn beyond what
// either can pay (unless `unchecked`), gold both ways, a city without peace
// at war or with more, or anything for a city without peace (and with
// `no_city_gift` anything) refuse it; else the share of the value it gets
// answers, or the third player whose regard tips it (through *third). The
// value of what it gives is adjusted by random_adjust and by_attitude
// without peace. *shortfall and *lasting_shortfall take what its side is
// short of in all and in lasting items.
int32_t consider_trade(Cpu& c, Player p, gaddr<TripleList> theirs, gaddr<TripleList> ours, int32_t q, uint32_t random_adjust,
                       uint32_t by_attitude_flag, bool unchecked, bool no_city_gift, gaddr<int32_t> shortfall,
                       gaddr<int32_t> lasting_shortfall, gaddr<int32_t> third) {
	for (const gaddr<int32_t>& out : {shortfall, lasting_shortfall, third})
		if (out.addr) Field<int32_t>(c.mem, out.addr) = 0;
	if (!theirs.addr || !ours.addr) return answer_far;
	bool refuse = false, peace = false, pact_or_alliance = false, city = false, passage = false;
	bool world_map = false, territory_map = false, their_world_map = false, their_territory_map = false;
	bool gold_turn = false, their_gold_turn = false, gold_once = false, their_gold_once = false;
	int32_t got = 0, got_lasting = 0;
	const Player other = player_at(c, q);
	const auto spare = [&](int32_t g) { return Field<uint8_t>(c.mem, p.unknown_1618().get() + u32(g)).get() != 0; };
	for (uint32_t node = TripleList{c.mem, theirs.addr}.head().get(); node; node = TripleNode{c.mem, node}.next().get()) {
		const TripleNode n{c.mem, node};
		const int32_t kind = n.item()[0], sub = n.item()[1], amount = n.item()[2];
		int32_t v = 0;
		switch (kind) {
		case item_treaty:
			if (sub == treaty_peace) {
				peace = true;
				v = direct<peace_value>(c, p, q);
			} else if (sub == treaty_pact_item) {
				pact_or_alliance = true;
				if (!direct<can_sign_pact>(c, p, q, false) && !pact(p.treaties()[u32(q)])) refuse = true;
				v = direct<pact_value>(c, p, q);
			} else if (sub == treaty_passage_item) {
				passage = true;
				if (!direct<can_sign_passage>(c, p, q, 0) && !(p.treaties()[u32(q)] & treaty_passage)) refuse = true;
				v = direct<passage_value>(c, p, q);
			}
			break;
		case item_alliance:
			pact_or_alliance = true;
			if (!direct<can_sign_alliance>(c, p, q, sub, false) && !(p.alliances()[u32(sub)] & bit(q))) refuse = true;
			v = direct<alliance_value>(c, p, q, sub);
			break;
		case item_embargo:
			if (!direct<can_sign_embargo>(c, p, q, sub, false) && !(p.embargoes()[u32(sub)] & bit(q))) refuse = true;
			v = direct<embargo_value>(c, p, q, sub);
			break;
		case item_map:
			if (sub == map_world) {
				world_map = true;
				const int32_t without = territory_map ? static_cast<int32_t>(call_virtual(c, p.addr, Player::slot_5c, {u32(q), 1})) : 0;
				v = minus(static_cast<int32_t>(call_virtual(c, p.addr, Player::slot_5c, {u32(q), 0})), without);
			} else if (sub == map_territory) {
				territory_map = true;
				if (!world_map) v = static_cast<int32_t>(call_virtual(c, p.addr, Player::slot_5c, {u32(q), 1}));
			}
			break;
		case item_communications: v = direct<communications_value>(c, p, sub); break;
		case item_strategic: v = direct<strategic_value>(c, p, sub, true, unchecked); break;
		case item_luxury: v = direct<luxury_value>(c, p, sub, true, unchecked); break;
		case item_gold:
			if (sub == gold_a_turn) {
				gold_turn = true;
				if (!unchecked && amount > spare_income(c, other)) v = gold(spare_income(c, other));
				else v = gold(amount);
			} else if (sub == gold_lump) {
				gold_once = true;
				v = amount;
			}
			break;
		case item_tech:
			if (static_cast<uint8_t>(call_virtual(c, p.addr, Player::slot_a4, {u32(sub), u32(q)})))
				v = static_cast<int32_t>(call_virtual(c, p.addr, Player::tech_value, {u32(sub), 0, 0}));
			break;
		case item_city:
			city = true;
			v = direct<city_value>(c, p, sub);
			v = plus(v, direct<city_value>(c, other, sub));
			break;
		case item_unit:
			v = direct<unit_value>(c, p, sub);
			v = plus(v, direct<unit_value>(c, other, sub));
			break;
		default: break;
		}
		if (direct<diplomacy::item_lasts>(c, kind, sub, amount)) got_lasting = plus(got_lasting, v);
		got = plus(got, v);
	}
	int32_t given = 0, given_lasting = 0;
	for (uint32_t node = TripleList{c.mem, ours.addr}.head().get(); node; node = TripleNode{c.mem, node}.next().get()) {
		const TripleNode n{c.mem, node};
		const int32_t kind = n.item()[0], sub = n.item()[1], amount = n.item()[2];
		int32_t v = 0;
		switch (kind) {
		case item_treaty:
			if (sub == treaty_peace) {
				peace = true;
				v = direct<peace_value>(c, other, p.id());
			} else if (sub == treaty_pact_item) {
				pact_or_alliance = true;
				if (!direct<can_sign_pact>(c, other, p.id(), false) && !pact(other.treaties()[u32(p.id())])) refuse = true;
				v = direct<pact_value>(c, other, p.id());
			} else if (sub == treaty_passage_item) {
				passage = true;
				if (!direct<can_sign_passage>(c, other, p.id(), 0) && !(other.treaties()[u32(p.id())] & treaty_passage))
					refuse = true;
				v = direct<passage_value>(c, other, p.id());
			}
			break;
		case item_alliance:
			pact_or_alliance = true;
			if (!direct<can_sign_alliance>(c, other, p.id(), sub, false) &&
			    !(others<uint32_t>(c, globals::players_alliances, q, u32(sub) * 4) & bit(p.id())))
				refuse = true;
			v = direct<alliance_value>(c, other, p.id(), sub);
			break;
		case item_embargo:
			if (!direct<can_sign_embargo>(c, other, p.id(), sub, false) &&
			    !(others<uint32_t>(c, globals::players_embargoes, q, u32(sub) * 4) & bit(p.id())))
				refuse = true;
			v = direct<embargo_value>(c, other, p.id(), sub);
			break;
		case item_map:
			if (sub == map_world) {
				their_world_map = true;
				const int32_t without = their_territory_map
				                            ? static_cast<int32_t>(call_method(c, civ3_player_ai_map_value, other.addr, {u32(p.id()), 1}))
				                            : 0;
				v = minus(static_cast<int32_t>(call_method(c, civ3_player_ai_map_value, other.addr, {u32(p.id()), 0})), without);
			} else if (sub == map_territory) {
				their_territory_map = true;
				if (!their_world_map)
					v = static_cast<int32_t>(call_method(c, civ3_player_ai_map_value, other.addr, {u32(p.id()), 1}));
			}
			break;
		case item_communications: v = direct<communications_value>(c, other, sub); break;
		case item_strategic:
			v = direct<strategic_value>(c, other, sub, true, unchecked);
			if (!unchecked && !spare(sub)) refuse = true;
			break;
		case item_luxury:
			v = direct<luxury_value>(c, other, sub, true, unchecked);
			if (!unchecked && !spare(sub)) refuse = true;
			break;
		case item_gold:
			if (sub == gold_a_turn) {
				their_gold_turn = true;
				if (!unchecked && amount > spare_income(c, p)) refuse = true;
				v = gold(amount);
			} else if (sub == gold_lump) {
				their_gold_once = true;
				v = amount;
			}
			break;
		case item_tech:
			v = static_cast<int32_t>(call_method(c, civ3_player_ai_tech_value, other.addr, {u32(sub), 0, 0}));
			break;
		case item_city:
			city = true;
			v = direct<city_value>(c, other, sub);
			v = plus(v, direct<city_value>(c, p, sub));
			break;
		case item_unit:
			v = direct<unit_value>(c, other, sub);
			v = plus(v, direct<unit_value>(c, p, sub));
			break;
		default: break;
		}
		if (direct<diplomacy::item_lasts>(c, kind, sub, amount)) given_lasting = plus(given_lasting, v);
		given = plus(given, v);
	}
	if (!peace) {
		given = static_cast<int32_t>(call_method(c, civ3_player_ai_adjust_value, p.addr,
		                                         {u32(q), u32(given), random_adjust, by_attitude_flag}));
		given_lasting = static_cast<int32_t>(call_method(c, civ3_player_ai_adjust_value, p.addr,
		                                                 {u32(q), u32(given_lasting), random_adjust, by_attitude_flag}));
	}
	int32_t answer = answer_refused;
	int32_t wanted = given;
	const auto name_third = [&](int32_t j, int32_t a) {
		if (third.addr) Field<int32_t>(c.mem, third.addr) = j;
		answer = a;
	};
	[&] {
		if (refuse) return;
		if ((gold_turn && their_gold_turn) || (gold_once && their_gold_once)) {
			const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
			if (static_cast<uint8_t>(call(c, civ3_is_multiplayer)) || q != screen || p.id() == screen) return;
		}
		if (!peace && got_lasting > 0 && minus(given, given_lasting) > 0) {
			const int32_t j = direct<third_of_relation_1>(c, other, p.id());
			if (j != -1) {
				wanted = times(wanted, plus(times(relation(c, j, q, Player::deals_broken), 4), 1));
				if (j == p.id()) return name_third(j, answer_trades);
			}
		}
		if (city) {
			if (peace) {
				const bool many = u32(TripleList{c.mem, theirs.addr}.count()) > 1 && u32(TripleList{c.mem, ours.addr}.count()) > 1;
				if (many || !p.at_war()[u32(q)]) return;
			} else if (wanted > 0 || no_city_gift) {
				return;
			}
		}
		if (got >= wanted) {
			answer = answer_accept;
		} else if (got > times(wanted, 7) / 8) {
			answer = answer_close;
		} else if (got > half(wanted)) {
			answer = answer_far;
		} else {
			answer = answer_rejected;
			if (pact_or_alliance) {
				if (const int32_t j = direct<third_of_relation_2>(c, other, p.id()); j != -1) return name_third(j, answer_pacts);
			}
			if (passage) {
				if (const int32_t j = direct<third_of_relation_3>(c, other, p.id()); j != -1) return name_third(j, answer_passage);
			}
			if (!peace && got_lasting > 0 && minus(wanted, given_lasting) > 0) {
				if (const int32_t j = direct<third_of_relation_1>(c, other, p.id()); j != -1) return name_third(j, answer_trades);
			}
		}
	}();
	if (shortfall.addr) Field<int32_t>(c.mem, shortfall.addr) = minus(got, wanted);
	if (lasting_shortfall.addr) Field<int32_t>(c.mem, lasting_shortfall.addr) = minus(got_lasting, given_lasting);
	return answer;
}

} // namespace civ3::players

CIV3_ADAPTER(player_peace_value, civ3::players::peace_value);
CIV3_ADAPTER(player_pact_value, civ3::players::pact_value);
CIV3_ADAPTER(player_passage_value, civ3::players::passage_value);
CIV3_ADAPTER(player_alliance_value, civ3::players::alliance_value);
CIV3_ADAPTER(player_embargo_value, civ3::players::embargo_value);
CIV3_ADAPTER(player_communications_value, civ3::players::communications_value);
CIV3_ADAPTER(player_strategic_value, civ3::players::strategic_value);
CIV3_ADAPTER(player_luxury_value, civ3::players::luxury_value);
CIV3_ADAPTER(player_city_value, civ3::players::city_value);
CIV3_ADAPTER(player_unit_value, civ3::players::unit_value);
CIV3_ADAPTER(player_tech_to_make_up, civ3::players::tech_to_make_up);
CIV3_ADAPTER(player_third_of_relation_1, civ3::players::third_of_relation_1);
CIV3_ADAPTER(player_third_of_relation_2, civ3::players::third_of_relation_2);
CIV3_ADAPTER(player_third_of_relation_3, civ3::players::third_of_relation_3);
CIV3_ADAPTER(player_consider_trade, civ3::players::consider_trade);
