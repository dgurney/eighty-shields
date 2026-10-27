// A player's start of turn (civ3/include/civ3/game/player.h, docs/re/players.md,
// "The player's start of turn"): its begin_turn (the vtable's slot 0x40) and
// the review of its units (slot 0x3c), which perform_interturn calls for
// each player before its units move.
// The code is the same in both releases but for the compilers' arrangement
// of blocks and registers.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and the map's
// continents at theirs; the hand-written code does the same, as the tester
// keeps them apart. Its calls are at the depths of the original's.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <climits>
#include <utility>

CIV3_HAND_WRITTEN(player_find_enemy_near);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(rand);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(unit_has_military_ability);
CIV3_RECOMPILED(triple_list_append);
CIV3_RECOMPILED(diplomacy_form_do_diplomacy);
CIV3_RECOMPILED(player_ai_warn_intruder);
CIV3_RECOMPILED(player_ai_threaten_intruder);
CIV3_RECOMPILED(player_ai_choose_war);
CIV3_RECOMPILED(player_ai_make_demand);
CIV3_RECOMPILED(player_ai_would_meet_with);
CIV3_RECOMPILED(player_ai_offer_peace);
CIV3_RECOMPILED(player_ai_offer_treaty);
CIV3_RECOMPILED(player_ai_offer_trade);
CIV3_RECOMPILED(player_ai_offer_demand);
CIV3_RECOMPILED(player_ai_offer_gift);
CIV3_RECOMPILED(player_queue_ai_contact);
CIV3_RECOMPILED(player_queue_ai_deal);
CIV3_RECOMPILED(game_city_site_ok);
CIV3_RECOMPILED(city_largest_adjacent_sea);
CIV3_RECOMPILED(city_reaches_capital);
CIV3_RECOMPILED(unit_upgrade_type);
CIV3_RECOMPILED(mp_unit_set_state);
CIV3_RECOMPILED(mp_unit_wake);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The preferences that wake a person's sentries [guess: one where an enemy
// comes near, one where it comes into sight], with their scans' flags.
constexpr uint32_t wake_on_enemy_near = 0x4000, wake_on_enemy_seen = 0x8000;
// A unit's states: none, fortified and sentried [guess].
constexpr int32_t state_none = 0, state_fortified = 1, state_sentry = 0xf;
// The states 2 to 14, which a person's sentries' wake leaves alone.
constexpr int32_t state_orders_low = 2, state_orders_high = 0xf;
// A fortified unit's status bits that wake it [guess: on the watch].
constexpr uint32_t status_watch = 0x180, status_watch_near = 0x100;
// The enemy scan's radius.
constexpr int32_t scan_radius = 9;
// The cities in use at most for a new city's site to be looked for, and
// the player's flag that one exists.
constexpr int32_t site_city_limit = 0x200;
constexpr uint32_t flag_city_site = 4;
// The draw that the slot 0x44 is given true on.
constexpr uint32_t slot_44_draw = 6;
// The AI's strategies (PRTO ai_strategies): offence, defence, naval power,
// and those of the upgrade's third pass: naval, [guess: transport, carrier]
// and [guess: explore by sea].
constexpr uint32_t strategy_offence = 1u << 0, strategy_defence = 1u << 1, strategy_naval = 1u << 8;
constexpr uint32_t strategy_third_pass = 1u << 8 | 1u << 10 | 1u << 11 | 1u << 17;
// units_by_strategy's entries of offence and naval power.
constexpr uint32_t units_offence = 0, units_naval = 8;
// Abilities of units the disband spares: [guess: a king, a leader, an army].
constexpr int32_t keep_7 = 7, keep_11 = 0x11, keep_16 = 0x16;
// A sea's tiles above which it is no lake.
constexpr int32_t lake_tiles = 20;
// The small wonder flag whose count cuts the gold an upgrade needs
// [guess: Leonardo's Workshop], and the gold by city and the share.
constexpr uint32_t small_wonder_upgrades = 8;
constexpr int32_t upgrade_gold_by_city = 16, upgrade_gold_share = 1000;
// The count of wars with players whose contact has bit 0x20.
constexpr bool wars_with_contact_20 = true;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
civ3::biq::UnitType type_of(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
Unit unit_at(const Cpu& c, int32_t i) { return {c.mem, civ3::the_unit_list(c).object(i)}; }
// The units of a strategy that it has above a quarter of its cities, and one.
bool above_quarter(const Player& p, uint32_t strategy) {
	return int32_t{p.units_by_strategy()[strategy]} > p.city_count() / 4 + 1;
}
// The start of turn's (begin_turn's) frame: its two deals' lists, which the
// AI's offers fill and the person's screen takes by address, and the
// offer's amount that two of them give back, below the entry esp (GOG's
// build keeps the amount elsewhere in the same frame).
constexpr uint32_t begin_turn_depth = 0xd4, deal_a_at = 0xb0, deal_b_at = 0x9c;
constexpr uint32_t offer_amount_at = civ3::off(0xa0, 0xb4);
// The unit abilities: hidden nationality and [guess: a bombard of no harm].
constexpr int32_t hidden_nationality = 0x11, harmless_bombard = 3;
// The threat a unit in its territory adds toward its owner: on water, a
// military one's and another's; on land next to its city, and further.
constexpr int32_t threat_water_military = 0x20, threat_water = 4, threat_near_military = 0x100, threat_near = 0x20,
                  threat_far_military = 0x80, threat_far = 0x10;
// The contact's bits of units in its territory: those that are new, those
// there, and a threat of 0x200 or more; the treaty's right of passage.
constexpr uint32_t contact_intruders = 0x18, contact_new = 4, contact_present = 8, contact_threat = 0x10,
                   contact_slot_74 = 2, treaty_passage = 2;
constexpr int32_t threat_large = 0x200;
// The relations' decay: the draw of each of the 19 fields that takes one
// off it, but the tenth, which falls by ten above ten, and the fifteenth,
// which goes to 0.
constexpr uint32_t relation_draws[19] = {0x80, 0x100, 0x200, 0x200, 0x20, 4, 0x40, 0x20, 0x20, 0, 0x10, 0x400,
                                         0x100, 2, 0, 0x400, 0x400, 0x80, 0x20};
constexpr uint32_t relation_by_ten = 9, relation_cleared = 14, relation_rank = 13;
constexpr int32_t relation_ten = 10;
// The power rank's top (unknown_24's), the grudge's growth bound by city,
// and the waits that a contact and a meeting set (unknown_b30).
constexpr int32_t rank_top = 0x20, grudge_by_city = 10, contact_wait = 0x20;
// The network's notes of a contact for the screen's person, by the AI's id
// (mp_meetings: flags, and from 0xc their kinds), and the kinds; the
// hotseat queue's.
constexpr uint32_t meeting_kinds = 0xc;
constexpr int32_t meeting_slot_74 = 0, meeting_threat = 1, meeting_new = 2;
// The diplomacy's kinds of the AI's offers: peace, a treaty, a trade, a
// demand and a gift [guess: from the functions that make them].
constexpr uint32_t offer_peace = 0x18, offer_treaty = 2, offer_trade = 0x1a, offer_demand = 0x1d, offer_gift = 0x1e;
// The network's pending deal (mp_pending_deal): its fields and two lists.
constexpr uint32_t pending_kind = 4, pending_amount = 8, pending_from = 0xc, pending_flags = 0x10,
                   pending_list_a = 0x14, pending_list_b = 0x24;

uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + (u32(x) & 0xFFFF) / 2) & 0xFFFF;
}
int32_t quotient(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_begin_turn");
	return a / b;
}
int32_t player_id(const Cpu& c, int32_t q) { return Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size); }
bool in_game(const Cpu& c, int32_t q) { return (civ3::the_game(c).player_bits() & bit(player_id(c, q))) != 0; }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset) {
	return {c.mem, global + u32(q) * player_size + offset};
}
int32_t treasury(const Player& p) { return static_cast<int32_t>(u32(p.gold_key()) + u32(p.gold_rest())); }

} // namespace

namespace civ3::players {

// The review of its units at the start of its turn (slot 0x3c), for all but
// the barbarians: a person's sentries woken where an enemy is near and its
// fortified units on the watch where one is; whether a new city's site is
// left (flag 4); the slot 0x44 with a chance of a sixth. Then for an AI: in
// debt with no spare support while it researches at a high tax and is at
// war with no one, the unit its slot 0x34 names disbanded; at peace, its
// offensive units in cities that their type no longer suits and its old
// ships disbanded while it has more than a quarter of its cities of them;
// and its units offered an upgrade (slot 0x44), the defensive first.
void review_units(Cpu& c, Player p) {
	constexpr uint32_t depth = 0x1c;
	if (p.id() == 0) return;
	const auto scan = [&](const Unit& u, bool a, bool b, bool d) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, p.addr,
		                                      {u32(u.x()), u32(u.y()), a, b, d, 1, 0, scan_radius, 0})) != 0;
	};
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const uint32_t preferences = the_game(c).preferences();
	if (p.id() == screen_player(c) && (preferences & (wake_on_enemy_near | wake_on_enemy_seen))) {
		for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
			const Unit u = unit_at(c, i);
			if (!u || u.owner() != p.id()) continue;
			const int32_t state = u.state();
			if (state == state_none || state == state_fortified || state == state_sentry) continue;
			if (state >= state_orders_low && state < state_orders_high) continue;
			if (!human(c, Field<int32_t>(c.mem, globals::players_id + u32(u.owner()) * player_size)) || u.automated())
				continue;
			const auto stop = [&] {
				if (multiplayer())
					method_at(c, depth, civ3_mp_unit_set_state, globals::mp_object, {u32(u.id()), 0});
				else
					direct_at<units::set_state>(c, depth, u, state_none);
			};
			if ((the_game(c).preferences() & wake_on_enemy_near) && scan(u, true, false, true)) stop();
			if ((the_game(c).preferences() & wake_on_enemy_seen) && scan(u, true, true, false)) stop();
		}
	}
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u = unit_at(c, i);
		if (!u || u.owner() != p.id() || (u.state() != state_fortified && u.state() != state_sentry)) continue;
		const uint32_t status = u.status();
		if (!(status & status_watch) || !scan(u, false, (status & status_watch_near) != 0, false)) continue;
		if (multiplayer() && human(c, p.id())) {
			if (static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)))
				method_at(c, depth, civ3_mp_unit_wake, globals::mp_object, {u.addr});
		} else {
			direct_at<units::wake>(c, depth, u);
		}
	}
	bool site = false;
	const IdList cities = the_city_list(c);
	if (cities.last() - cities.free_count() + 1 < site_city_limit) {
		const Map map = the_map(c);
		for (int32_t i = 0; i < int32_t{map.tile_count()} && !site; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t t = i & 0xFFFF;
			if (half == 0) divide_error(c, "player_review_units");
			const int32_t y = t / half, x = (y & 1) + t % half * 2;
			site = static_cast<int32_t>(method_at(c, depth, civ3_game_city_site_ok, globals::game,
			                                      {u32(x) & 0xFFFF, u32(y) & 0xFFFF, u32(p.id()), 0, 0})) > 0;
		}
	}
	p.flags() = site ? p.flags() | flag_city_site : p.flags() & ~flag_city_site;
	const bool chance = (direct_at<random::draw>(c, depth, the_game(c).random(), slot_44_draw) & 0xFFFF) == 0;
	virtual_at(c, depth, p.addr, Player::slot_44, {chance});
	if (human(c, p.id())) return;

	const int32_t gold = treasury(p);
	if ((static_cast<int32_t>(0u - u32(direct_at<compute_income>(c, depth, p))) > gold || (the_game(c).turn() & 3) == 0) &&
	    direct_at<compute_income>(c, depth, p) < 0 && direct_at<spare_unit_support>(c, depth, p, p.government()) == 0 &&
	    p.research() != Field<int32_t>(c.mem, globals::scenario_tech_count) && p.tax_rate() > p.science_rate() &&
	    direct_at<research_turns>(c, depth, p, p.research(), false) > the_scenario(c).rules().min_research_turns() &&
	    direct_at<war_count>(c, depth, p, wars_with_contact_20) == 0) {
		if (const Unit u{c.mem, virtual_at(c, depth, p.addr, Player::slot_34)}) direct_at<units::disband>(c, depth, u);
	}

	if (direct_at<war_count>(c, depth, p, wars_with_contact_20) == 0) {
		if (above_quarter(p, units_offence)) {
			for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
				const Unit u = unit_at(c, i);
				if (!u || u.owner() != p.id() || !(type_of(c, u.type()).ai_strategies() & strategy_offence)) continue;
				if (direct_at<units::containing_army>(c, depth, u) || direct_at<units::has_ability>(c, depth, u, keep_7) ||
				    direct_at<units::has_ability>(c, depth, u, keep_11) || direct_at<units::has_ability>(c, depth, u, keep_16))
					continue;
				if (static_cast<int32_t>(method_at(c, depth, civ3_unit_upgrade_type, u.addr)) != -1) continue;
				const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
				if (!city) continue;
				const int32_t defenders = direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 3, 1, -1, -1);
				if (defenders < static_cast<int32_t>(virtual_at(c, depth, city.addr, City::method_5c))) continue;
				const int32_t best = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::best_unit_type));
				if (best == -1) continue;
				const int32_t attack = static_cast<int32_t>(u32(direct_at<units::attack_strength>(c, depth, u)) * 2);
				bool obsolete = attack < type_of(c, best).attack();
				if (!obsolete && attack == type_of(c, best).attack()) {
					const int32_t ours = direct_at<biq::unit_type::max_move_points>(c, depth, type_of(c, u.type()), p.id());
					obsolete = ours < direct_at<biq::unit_type::max_move_points>(c, depth, type_of(c, best), p.id());
				}
				if (!obsolete) continue;
				direct_at<units::disband>(c, depth, u);
				if (!above_quarter(p, units_offence)) break;
			}
		}
		if (above_quarter(p, units_naval)) {
			int32_t best = -1;
			for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
				const City city{c.mem, the_city_list(c).object(i)};
				if (!city || int32_t{city.owner()} != p.id()) continue;
				const int32_t sea = static_cast<int32_t>(method_at(c, depth, civ3_city_largest_adjacent_sea, city.addr));
				const civ3::Ptr<civ3::Continent> continents{c.mem, Field<uint32_t>(c.mem, globals::map_continents)};
				if (sea == -1 || continents[u32(sea)].tile_count() <= lake_tiles) continue;
				if (!static_cast<uint8_t>(method_at(c, depth, civ3_city_reaches_capital, city.addr))) continue;
				best = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::method_24));
				if (best == -1) goto upgrades;
				break;
			}
			if (best != -1) {
				for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
					const Unit u = unit_at(c, i);
					if (!u || u.owner() != p.id() || !(type_of(c, u.type()).ai_strategies() & strategy_naval)) continue;
					if (direct_at<units::containing_army>(c, depth, u)) continue;
					if (direct_at<units::escortee>(c, depth, u) != -1) {
						const Map map = the_map(c);
						const uint32_t index = u32(map.width() >> 1) * u32(u.y()) + (u32(u.x()) & 0xFFFF) / 2;
						if (!direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index & 0xFFFF))))
							continue;
					}
					if (direct_at<units::has_ability>(c, depth, u, keep_7) || direct_at<units::has_ability>(c, depth, u, keep_11) ||
					    direct_at<units::has_ability>(c, depth, u, keep_16))
						continue;
					const int32_t theirs = static_cast<int32_t>(u32(type_of(c, best).attack()) + u32(type_of(c, best).defence()));
					const uint32_t ours = u32(direct_at<units::attack_strength>(c, depth, u)) + u32(direct_at<units::defence_strength>(c, depth, u));
					if (static_cast<int32_t>(ours * 4) >= theirs) continue;
					direct_at<units::disband>(c, depth, u);
					if (!above_quarter(p, units_naval)) break;
				}
			}
		}
	}
upgrades:
	for (const uint32_t strategies : {strategy_defence, strategy_offence, strategy_third_pass}) {
		for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
			const Unit u = unit_at(c, i);
			if (u && u.owner() == p.id() && (type_of(c, u.type()).ai_strategies() & strategies))
				virtual_at(c, depth, u.addr, Unit::unknown_44);
		}
	}
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u = unit_at(c, i);
		if (!u || u.owner() != p.id()) continue;
		int32_t needed = static_cast<int32_t>(u32(p.city_count()) * upgrade_gold_by_city);
		if (const int32_t n = direct_at<count_wonders_with_small_flag>(c, depth, p, small_wonder_upgrades, City{c, 0}); n > 0)
			needed = static_cast<int32_t>(u32(needed) + u32(upgrade_gold_share / n));
		if (treasury(p) > needed) virtual_at(c, depth, u.addr, Unit::unknown_44);
	}
}

namespace {

// An AI's part of the start of its turn (begin_turn's, which makes its
// deals' lists and gives its draws).
template <class Draw, class Multiplayer, class Clear>
void ai_begin_turn(Cpu& c, Player p, uint32_t depth, const TripleList& deal_a, const TripleList& deal_b, Draw draw,
                   Multiplayer multiplayer, Clear clear) {
	const int32_t id = p.id();
	// Its grudges and waits.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, q) || !(p.contact()[u32(q)] & Player::has_contact)) continue;
		Field<int32_t> grudge = p.unknown_c30()[u32(q)];
		const int32_t their_rank = others<int32_t>(c, globals::players_unknown_24, q, 0);
		if (p.unknown_24() > their_rank || !direct_at<shares_landmass>(c, depth, p, q) ||
		    p.relations()[u32(q)][relation_rank] <
		        others<int32_t>(c, globals::players_relations_13, q, u32(id) * 19 * 4)) {
			grudge = grudge / 2;
		} else if (grudge < static_cast<int32_t>(u32(others<int32_t>(c, globals::players_city_count, q, 0)) * grudge_by_city)) {
			const int32_t step = quotient(c, rank_top - p.unknown_24(), rank_top + 1 - their_rank);
			grudge = static_cast<int32_t>(u32(step) + u32(grudge));
		}
		if (p.unknown_b30()[u32(q)] > 0) p.unknown_b30()[u32(q)] = p.unknown_b30()[u32(q)] - 1;
		if (p.unknown_bb0()[u32(q)] > 0) p.unknown_bb0()[u32(q)] = p.unknown_bb0()[u32(q)] - 1;
	}
	// The intruders' consequences. A network game with a person in it notes
	// them for the screen's person (but its own of the slot 0x74's, which
	// waits), a hotseat game with one queues them for the person, else the
	// AI acts and meets no one it acted toward this turn.
	uint32_t acted = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, q)) continue;
		const uint32_t contact = p.contact()[u32(q)];
		int32_t kind;
		if (contact & contact_slot_74) kind = meeting_slot_74;
		else if (contact & contact_threat) kind = meeting_threat;
		else if (contact & contact_new) kind = meeting_new;
		else continue;
		const bool person = human(c, player_id(c, q)) || human(c, id);
		if (multiplayer() && person) {
			const int32_t screen = screen_player(c);
			if ((q == screen || id == screen) && !human(c, player_id(c, id))) {
				Field<uint8_t>(c.mem, globals::mp_meetings + u32(id)) = 1;
				Field<int32_t>(c.mem, globals::mp_meetings + meeting_kinds + 4 * u32(id)) = kind;
			}
			if (kind == meeting_slot_74) p.unknown_b30()[u32(q)] = contact_wait;
			continue;
		}
		if (the_game(c).is_offline_mp() && person) {
			method_at(c, depth, civ3_player_queue_ai_contact, player_at(c, q).addr, {u32(id), u32(kind)});
			if (kind == meeting_slot_74) p.unknown_b30()[u32(q)] = contact_wait;
			continue;
		}
		if (kind == meeting_slot_74) virtual_at(c, depth, p.addr, Player::slot_74, {u32(q), 1});
		else if (kind == meeting_threat) method_at(c, depth, civ3_player_ai_threaten_intruder, p.addr, {u32(q)});
		else method_at(c, depth, civ3_player_ai_warn_intruder, p.addr, {u32(q)});
		acted |= bit(q);
	}
	// The war's choice: rarer the higher its rank, at a low difficulty, for a
	// peaceful civilization, at war, in anarchy, with a site for a city left
	// on its capital's landmass while it has fewer than twice the optimal
	// cities, under a government of war weariness, with few offensive or
	// defensive units, or without the gold for upgrades.
	const auto choose_war = [&] {
		if (!draw(u32(rank_top - p.unknown_24()))) return;
		if (the_game(c).difficulty() <= 0 && !draw(0x20)) return;
		const auto civ = civ3::Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())];
		const int32_t aggression = static_cast<int32_t>(virtual_at(c, depth, civ.addr, biq::Civilization::effective_aggression));
		if (!draw(u32(12 - aggression * 2))) return;
		if (direct_at<war_count>(c, depth, p, wars_with_contact_20) != 0 && !draw(0x10)) return;
		if (p.government() == the_scenario(c).transition_government() && !draw(8)) return;
		const City capital{c.mem, the_city_list(c).object(p.capital())};
		if (!capital) return;
		const Map map = the_map(c);
		const int32_t home = static_cast<int16_t>(virtual_at(
			c, depth, direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, capital.x(), capital.y()))).addr,
			Tile::get_landmass));
		if (p.city_count() < static_cast<int32_t>(u32(direct_at<optimal_city_count>(c, depth, p)) * 2)) {
			for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
				const int32_t half = map.width() >> 1;
				if (half == 0) divide_error(c, "player_begin_turn");
				const int32_t t = i & 0xFFFF, y = t / half, x = (y & 1) + t % half * 2;
				const Tile tile = direct_at<map::tile_at>(c, depth, static_cast<int32_t>(u32(x) & 0xFFFF),
				                                          static_cast<int32_t>(u32(y) & 0xFFFF));
				if (static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass)) != home) continue;
				if (static_cast<int32_t>(method_at(c, depth, civ3_game_city_site_ok, globals::game,
				                                   {u32(x) & 0xFFFF, u32(y) & 0xFFFF, u32(id), 0, 0})) <= 0)
					continue;
				if (!draw(2)) return;
				break;
			}
		}
		const auto governments = civ3::Ptr<biq::Government>(c.mem, globals::scenario_governments);
		if (governments[u32(p.government())].war_weariness() != 0 && !draw(2)) return;
		const int32_t cities = p.city_count();
		const int32_t offence = p.units_by_strategy()[units_offence], defence = p.units_by_strategy()[1];
		if ((offence < cities / 2 || defence < cities) && !draw(2)) return;
		if ((offence < cities / 2 || defence < static_cast<int32_t>(u32(cities) * 2)) && !draw(2)) return;
		if ((offence < cities || defence < static_cast<int32_t>(u32(cities) * 2)) && !draw(2)) return;
		int32_t needed = static_cast<int32_t>(u32(cities) * upgrade_gold_by_city);
		if (const int32_t n = direct_at<count_wonders_with_small_flag>(c, depth, p, small_wonder_upgrades, City{c, 0}); n > 0)
			needed = static_cast<int32_t>(u32(needed) + u32(upgrade_gold_share / n));
		if (treasury(p) <= needed && !draw(2)) return;
		method_at(c, depth, civ3_player_ai_choose_war, p.addr);
	};
	choose_war();
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == id || !in_game(c, q) || human(c, player_id(c, q))) continue;
		if ((p.contact()[u32(q)] & Player::has_contact) && draw(4)) virtual_at(c, depth, p.addr, Player::slot_78, {u32(q)});
	}
	if (!draw(8)) return;

	// The meetings with the people it has contact with.
	const uint32_t entry = c.esp;
	const uint32_t a = deal_a.addr, b = deal_b.addr, amount = entry - offer_amount_at;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == id || !in_game(c, q) || !human(c, player_id(c, q)) || !(p.contact()[u32(q)] & Player::has_contact)) continue;
		if (!multiplayer() && p.unknown_b30()[u32(q)] > 0) continue;
		if ((acted & bit(q)) || !static_cast<uint8_t>(method_at(c, depth, civ3_player_ai_would_meet_with, p.addr, {u32(q)})))
			continue;
		// The offer's way to the person: the hotseat queue, the network's
		// pending deal (one at a time) or the diplomacy screen for the
		// screen's person; then a wait before the next.
		const auto offer = [&](uint32_t kind, uint32_t sub, uint32_t flag) {
			if (human(c, player_id(c, q)) && the_game(c).is_offline_mp()) {
				method_at(c, depth, civ3_player_queue_ai_deal, player_at(c, q).addr, {kind, sub, u32(id), flag, 0, 0, a, b});
			} else if (q == screen_player(c)) {
				if (multiplayer()) {
					const uint32_t pending = globals::mp_pending_deal;
					if (!Field<uint8_t>(c.mem, pending)) {
						Field<uint8_t>(c.mem, pending) = 1;
						Field<uint32_t>(c.mem, pending + pending_kind) = kind;
						Field<uint32_t>(c.mem, pending + pending_amount) = sub;
						Field<int32_t>(c.mem, pending + pending_from) = id;
						Field<uint8_t>(c.mem, pending + pending_flags) = static_cast<uint8_t>(flag);
						Field<uint8_t>(c.mem, pending + pending_flags + 1) = 0;
						Field<uint8_t>(c.mem, pending + pending_flags + 2) = 0;
						const TripleList to_a{c.mem, pending + pending_list_a}, to_b{c.mem, pending + pending_list_b};
						clear(to_a);
						clear(to_b);
						for (const auto& [from, to] : {std::pair{deal_a, to_a}, std::pair{deal_b, to_b}})
							for (uint32_t node = from.head().get(); node; node = TripleNode{c.mem, node}.next().get()) {
								const TripleNode n{c.mem, node};
								method_at(c, depth, civ3_triple_list_append, to.addr,
								          {u32(n.item()[0]), u32(n.item()[1]), u32(n.item()[2])});
							}
					}
				} else {
					method_at(c, depth, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
					          {kind, sub, u32(id), flag, 0, 0, a, b});
				}
			}
			p.unknown_b30()[u32(q)] = contact_wait;
		};
		// The makers of offers, which fill the deals' lists (b's first).
		const auto made = [&](uint32_t r) { return static_cast<uint8_t>(r) != 0; };
		const auto not_multiplayer = [&] { return static_cast<uint32_t>(!multiplayer()); };
		if (p.at_war()[u32(q)]) {
			if (made(method_at(c, depth, civ3_player_ai_offer_peace, p.addr, {b, a, u32(q), not_multiplayer()})))
				offer(offer_peace, 0, 0);
			continue;
		}
		if (made(method_at(c, depth, civ3_player_ai_offer_treaty, p.addr, {b, a, u32(q)}))) {
			const int32_t their_rank = others<int32_t>(c, globals::players_unknown_24, q, 0);
			if (rank_top - p.unknown_24() <= static_cast<int32_t>(u32(rank_top - their_rank) * 2) &&
			    draw(u32(rank_top - p.unknown_24())) &&
			    p.relations()[u32(q)][relation_rank] <= others<int32_t>(c, globals::players_relations_13, q, u32(id) * 19 * 4)) {
				const auto mood = [&] { return static_cast<int32_t>(0u - virtual_at(c, depth, p.addr, Player::attitude_toward, {u32(q), 0})); };
				const int32_t limit = mood() < 1 ? 1 : mood();
				if (draw(u32(limit))) {
					const auto civ = civ3::Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())];
					if (draw(u32(2 - static_cast<int32_t>(virtual_at(c, depth, civ.addr, biq::Civilization::effective_aggression))))) {
						offer(offer_treaty, 0, 1);
						continue;
					}
				}
			}
		}
		if (!draw(2) && static_cast<uint8_t>(method_at(c, depth, civ3_player_ai_make_demand, p.addr, {u32(q), 0}))) continue;
		const auto crt_rand = [&] { return static_cast<int32_t>(call_at(c, depth, civ3_rand)); };
		if (made(method_at(c, depth, civ3_player_ai_offer_trade, p.addr, {b, a, u32(q), not_multiplayer(), 1})) &&
		    static_cast<int16_t>(crt_rand() % 3) == 0) {
			offer(offer_trade, 0, 0);
			continue;
		}
		if (made(method_at(c, depth, civ3_player_ai_offer_demand, p.addr, {b, a, u32(q), not_multiplayer(), 1, amount})) &&
		    static_cast<int16_t>(crt_rand() % 2) == 0) {
			offer(offer_demand, Field<uint32_t>(c.mem, amount), 0);
			continue;
		}
		if (made(method_at(c, depth, civ3_player_ai_offer_gift, p.addr, {b, a, u32(q), not_multiplayer(), 1, amount}))) {
			crt_rand();
			offer(offer_gift, Field<uint32_t>(c.mem, amount), 0);
		}
	}
}

} // namespace

// The start of its turn (slot 0x40), for all but the barbarians. The threat
// of the units of others in its territory that it sees, by owner; from it
// the contact's bits of intruders and the threat's sum (unknown_db0)
// toward each player it is at peace with; its relations' decay. Then for
// an AI: its grudges (unknown_c30) by the power rank, landmass and
// relation 13, and the waits (unknown_b30, unknown_bb0) less one; to each
// player of intruders the slot 0x74, a threat or a warning, or in a
// network or hotseat game the person's notes of it; now and then the war's
// choice; the slot 0x78 toward a quarter of the AIs it has contact with;
// and an eighth of the turns a meeting with each person it has contact
// with: peace at war, else a treaty, a demand, a trade, a demand of the
// offer's kind or a gift, which the person's diplomacy screen, the hotseat
// queue or the network's pending deal takes. Last its slot 0x70.
void begin_turn(Cpu& c, Player p) {
	constexpr uint32_t depth = begin_turn_depth;
	const uint32_t entry = c.esp;
	const TripleList deal_a{c.mem, entry - deal_a_at}, deal_b{c.mem, entry - deal_b_at};
	for (const TripleList& deal : {deal_b, deal_a}) {
		deal.vtable() = globals::triple_list_vtable;
		deal.count() = 0;
		deal.head() = nullptr;
		deal.tail() = nullptr;
	}
	const auto draw = [&](uint32_t limit) { return (direct_at<random::draw>(c, depth, the_game(c).random(), limit) & 0xFFFF) == 0; };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto human_id = [&](int32_t id) { return human(c, id); };
	const auto clear = [&](const TripleList& list) {
		for (uint32_t node = list.head().get(); node;) {
			const uint32_t next = TripleNode{c.mem, node}.next().get();
			virtual_at(c, depth, node, 0, {1});
			node = next;
		}
		list.head() = nullptr;
		list.tail() = nullptr;
		list.count() = 0;
	};
	if (p.id() != 0) {
		int32_t threat[Player::count] = {};
		const Map map = the_map(c);
		for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
			const Unit u = unit_at(c, i);
			if (!u || !direct_at<units::is_visible_to>(c, depth, u, p.id(), 0)) continue;
			const int32_t id = p.id();
			const int32_t owner = direct_at<units::has_ability>(c, depth, u, hidden_nationality) && id != -1 && id != 0 &&
			                              id != u.owner()
			                          ? 0
			                          : u.owner();
			if (!human_id(p.id()) && !human_id(player_id(c, owner))) continue;
			if (p.at_war()[u32(owner)] || !(p.contact()[u32(owner)] & Player::has_contact)) continue;
			const auto tile = [&] { return direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, u.x(), u.y()))); };
			if ((virtual_at(c, depth, tile().addr, Tile::get_territory) & 0xFF) != u32(p.id())) continue;
			const auto military = [&] {
				if (direct_at<units::attack_strength>(c, depth, u) > 0 || direct_at<units::defence_strength>(c, depth, u) > 0)
					return true;
				if (type_of(c, u.type()).bombard_strength() > 0 && !direct_at<units::has_ability>(c, depth, u, harmless_bombard))
					return true;
				return static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_military_ability, u.addr)) != 0;
			};
			int32_t add;
			if (static_cast<uint8_t>(virtual_at(c, depth, tile().addr, Tile::is_water))) {
				add = military() ? threat_water_military : threat_water;
			} else {
				const auto landmass = static_cast<int16_t>(
					virtual_at(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr, Tile::get_landmass));
				call_at(c, depth, civ3_find_nearest_city,
				        {u32(u.x()), u32(u.y()), u32(p.id()), u32(int32_t{landmass}), 0xFFFFFFFFu, 0xFFFFFFFFu, 0});
				if (Field<int32_t>(c.mem, globals::nearest_city_steps) == 1)
					add = military() ? threat_near_military : threat_near;
				else
					add = military() ? threat_far_military : threat_far;
			}
			threat[u32(owner) & 31] = static_cast<int32_t>(u32(threat[u32(owner) & 31]) + u32(add));
		}
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if (in_game(c, q)) p.contact()[u32(q)] &= ~contact_intruders;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!in_game(c, q) || p.at_war()[u32(q)]) continue;
			Field<int32_t> sum = p.unknown_db0()[u32(q)];
			const int32_t t = threat[q];
			if (t <= 0) {
				sum = sum / 2;
				continue;
			}
			if (!(p.treaties()[u32(q)] & treaty_passage) && sum == 0) p.contact()[u32(q)] |= contact_new;
			sum = static_cast<int32_t>(u32(sum) + u32(t));
			if (!(p.treaties()[u32(q)] & treaty_passage)) {
				p.contact()[u32(q)] |= contact_present;
				if (sum >= threat_large) p.contact()[u32(q)] |= contact_threat;
			}
		}
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!in_game(c, q) || q == p.id()) continue;
			for (uint32_t k = 0; k < 19; ++k) {
				Field<int32_t> r = p.relations()[u32(q)][k];
				if (k == relation_by_ten) {
					if (r > relation_ten) r = r - relation_ten;
				} else if (k == relation_cleared) {
					if (r > 0) r = 0;
				} else if (r > 0 && draw(relation_draws[k])) {
					r = r - 1;
				}
			}
		}
		if (!human_id(p.id())) ai_begin_turn(c, p, depth, deal_a, deal_b, draw, multiplayer, clear);
		virtual_at(c, depth, p.addr, Player::slot_70);
	}
	for (const TripleList& deal : {deal_a, deal_b}) {
		deal.vtable() = globals::triple_list_vtable;
		for (uint32_t node = deal.head().get(); node;) {
			const uint32_t next = TripleNode{c.mem, node}.next().get();
			virtual_at(c, depth, node, 0, {1});
			node = next;
		}
		deal.head() = nullptr;
		deal.tail() = nullptr;
		deal.count() = 0;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_review_units, civ3::players::review_units);
CIV3_ADAPTER(player_begin_turn, civ3::players::begin_turn);
