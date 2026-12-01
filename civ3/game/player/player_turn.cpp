// A player's start of turn (civ3/include/civ3/game/player.h): its begin_turn
// (the vtable's slot 0x40) and the review of its units (slot 0x3c), which
// perform_interturn calls for each player before its units move.
//
// Calls keep the original stack depths.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/attitude.h"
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
#include "civ3/net/senders.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/meetings.h"
#include "civ3/game/state.h"

#include <climits>
#include <utility>

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Player;
using civ3::Unit;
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
// The draw on which recompute_landmasses chooses targets anew (1 in 6).
constexpr uint32_t landmass_targets_draw = 6;
// The AI's strategies (PRTO ai_strategies): offence, defence, naval power,
// and those of the upgrade's third pass: naval, [guess: transport, carrier]
// and [guess: explore by sea].
constexpr uint32_t strategy_offence = 1u << 0, strategy_defence = 1u << 1, strategy_naval = 1u << 8;
constexpr uint32_t strategy_third_pass = 1u << 8 | 1u << 10 | 1u << 11 | 1u << 17;
// units_by_strategy's entries of offence and naval power.
constexpr uint32_t units_offence = 0, units_naval = 8;
// A sea's tiles above which it is no lake.
constexpr int32_t lake_tiles = 20;
// The small wonder flag whose count cuts the gold an upgrade needs
// [guess: Leonardo's Workshop], and the gold by city and the share.
constexpr uint32_t small_wonder_upgrades = 8;
constexpr int32_t upgrade_gold_by_city = 16, upgrade_gold_share = 1000;
// The count of wars with the players it plots war against too (Player::war_plotted).
constexpr bool wars_with_plotted = true;

Unit* unit_at(civ3::GameState& rules_state, int32_t i) { return civ3::find_unit(&rules_state.unit_list, i); }
// The units of a strategy that it has above a quarter of its cities, and one.
bool above_quarter(Player* p, uint32_t strategy) {
	return int32_t{p->units_by_strategy[static_cast<int32_t>(strategy)]} > p->city_count / 4 + 1;
}
// The start of turn's (begin_turn's) frame: its two deals' lists, which the
// AI's offers fill and the person's screen takes by address, and the
// offer's amount that two of them give back, below the entry esp.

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
constexpr int32_t meeting_slot_74 = 0, meeting_threat = 1, meeting_new = 2;
// The diplomacy's kinds of the AI's offers: peace, a demand of tribute, a
// mutual protection pact, an alliance and an embargo against a third player
// (civ3/game/ai_offers.cpp).
constexpr uint32_t offer_peace = 0x18, offer_tribute = 2, offer_pact = 0x1a, offer_alliance = 0x1d, offer_embargo = 0x1e;

} // namespace

// The review of its units at the start of its turn (slot 0x3c), for all but
// the barbarians: a person's sentries woken where an enemy is near and its
// fortified units on the watch where one is; whether a new city's site is
// left (flag 4); the slot 0x44 with a chance of a sixth. Then for an AI: in
// debt with no spare support while it researches at a high tax and is at
// war with no one, the unit its slot 0x34 names disbanded; at peace, its
// offensive units in cities that their type no longer suits and its old
// ships disbanded while it has more than a quarter of its cities of them;
// and its units offered an upgrade (slot 0x44), the defensive first.
void civ3::Player::review_units(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->id == 0) return;
	const auto scan = [&](Unit* u, bool a, bool b, bool d) {
		return static_cast<uint8_t>(p->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), a, b, d, true, false, scan_radius, nullptr)) != 0;
	};
const uint32_t preferences = rules_state.game.preferences;
	if (p->id == civ3::game::the_interface().screen_player() && (preferences & (wake_on_enemy_near | wake_on_enemy_seen))) {
		for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
			Unit* u = unit_at(rules_state, i);
			if (!u || u->owner != p->id) continue;
			const int32_t state = u->state;
			if (state == state_none || state == state_fortified || state == state_sentry) continue;
			if (state >= state_orders_low && state < state_orders_high) continue;
			if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) || u->automated)
				continue;
			const auto stop = [&] {
				if (civ3::net::is_multiplayer())
					the_mp_object().MpObject::unit_set_state(u->id, 0);
				else
					u->set_state(rules_state, state_none);
			};
			if ((rules_state.game.preferences & wake_on_enemy_near) && scan(u, true, false, true)) stop();
			if ((rules_state.game.preferences & wake_on_enemy_seen) && scan(u, true, true, false)) stop();
		}
	}
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u = unit_at(rules_state, i);
		if (!u || u->owner != p->id || (u->state != state_fortified && u->state != state_sentry)) continue;
		const uint32_t status = u->status;
		if (!(status & status_watch) || !scan(u, false, (status & status_watch_near) != 0, false)) continue;
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, p->id)) {
			if (net::is_multiplayer_host())
				the_mp_object().MpObject::unit_wake(u);
		} else {
			u->wake(rules_state);
		}
	}
	bool site = false;
	IdList* cities = &rules_state.city_list;
	if (cities->last - cities->free_count + 1 < site_city_limit) {
		Map* map = &rules_state.scenario.map;
		for (int32_t i = 0; i < int32_t{map->tile_count} && !site; ++i) {
			const int32_t half = map->width >> 1;
			const int32_t t = i & 0xFFFF;
			if (half == 0) divide_error("Player::review_units");
			const int32_t y = t / half, x = (y & 1) + t % half * 2;
			site = rules_state.game.city_site_value(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF), p->id, false, nullptr) > 0;
		}
	}
	p->flags = site ? p->flags | flag_city_site : p->flags & ~flag_city_site;
	const bool chance = (rules_state.game.random.draw(landmass_targets_draw) & 0xFFFF) == 0;
	p->recompute_landmasses(rules_state, chance);
	if (civ3::game::player_is_human(rules_state, p->id)) return;

	const int32_t gold = p->treasury();
	if ((static_cast<int32_t>(0u - static_cast<uint32_t>(p->compute_income(rules_state))) > gold || (rules_state.game.turn & 3) == 0) &&
	    p->compute_income(rules_state) < 0 && p->spare_unit_support(rules_state, p->government) == 0 &&
	    p->research != rules_state.scenario.tech_count && p->tax_rate > p->science_rate &&
	    p->turns_to_research(rules_state, p->research, false) > rules_state.scenario.rules.min_research_turns &&
	    p->war_count(rules_state, wars_with_plotted) == 0) {
		if (Unit* u = p->unit_to_disband(rules_state)) u->disband(rules_state);
	}

	if (p->war_count(rules_state, wars_with_plotted) == 0) {
		if (above_quarter(p, units_offence)) {
			for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
				Unit* u = unit_at(rules_state, i);
				if (!u || u->owner != p->id || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & strategy_offence)) continue;
				if (u->containing_army(rules_state) || u->has_ability(rules_state, biq::UnitType::invisible) ||
				    u->has_ability(rules_state, biq::UnitType::hidden_nationality) || u->has_ability(rules_state, biq::UnitType::detects_invisible))
					continue;
				if (u->upgrade_type(rules_state) != -1) continue;
				City* city = map::city_at(rules_state, u->x, u->y);
				if (!city) continue;
				const int32_t defenders = map::count_units_at(rules_state, city->x, city->y, 3, 1, -1, -1);
				if (defenders < static_cast<int32_t>(city->defenders_wanted(rules_state))) continue;
				const int32_t best = static_cast<int32_t>(city->best_attacker(rules_state));
				if (best == -1) continue;
				const int32_t attack = static_cast<int32_t>(static_cast<uint32_t>(u->attack_strength(rules_state)) * 2);
				bool obsolete = attack < civ3::scenario::unit_type(rules_state, best)->attack;
				if (!obsolete && attack == civ3::scenario::unit_type(rules_state, best)->attack) {
					const int32_t ours = civ3::scenario::unit_type(rules_state, u->type)->UnitType::max_move_points(rules_state, p->id);
					obsolete = ours < civ3::scenario::unit_type(rules_state, best)->UnitType::max_move_points(rules_state, p->id);
				}
				if (!obsolete) continue;
				u->disband(rules_state);
				if (!above_quarter(p, units_offence)) break;
			}
		}
		if (above_quarter(p, units_naval)) {
			int32_t best = -1;
			for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
				City* city = find_city(&rules_state.city_list, i);
				if (!city || int32_t{city->owner} != p->id) continue;
				const int32_t sea = city->largest_adjacent_sea(rules_state);
				Continent*& continents = rules_state.scenario.map.continents;
				if (sea == -1 || continents[sea].tile_count <= lake_tiles) continue;
				if (!city->reaches_capital(rules_state)) continue;
				best = static_cast<int32_t>(city->best_warship(rules_state));
				if (best == -1) goto upgrades;
				break;
			}
			if (best != -1) {
				for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
					Unit* u = unit_at(rules_state, i);
					if (!u || u->owner != p->id || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & strategy_naval)) continue;
					if (u->containing_army(rules_state)) continue;
					if (u->escorted_unit() != -1) {
						Map* map = &rules_state.scenario.map;
						const uint32_t index = static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + (static_cast<uint32_t>(u->x) & 0xFFFF) / 2;
						if (!map->tile(rules_state, static_cast<int32_t>(index & 0xFFFF))->has_city())
							continue;
					}
					if (u->has_ability(rules_state, biq::UnitType::invisible) || u->has_ability(rules_state, biq::UnitType::hidden_nationality) ||
					    u->has_ability(rules_state, biq::UnitType::detects_invisible))
						continue;
					const int32_t theirs = static_cast<int32_t>(static_cast<uint32_t>(civ3::scenario::unit_type(rules_state, best)->attack) + static_cast<uint32_t>(civ3::scenario::unit_type(rules_state, best)->defence));
					const uint32_t ours = static_cast<uint32_t>(u->attack_strength(rules_state)) + static_cast<uint32_t>(u->defence_strength(rules_state));
					if (static_cast<int32_t>(ours * 4) >= theirs) continue;
					u->disband(rules_state);
					if (!above_quarter(p, units_naval)) break;
				}
			}
		}
	}
upgrades:
	for (const uint32_t strategies : {strategy_defence, strategy_offence, strategy_third_pass}) {
		for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
			Unit* u = unit_at(rules_state, i);
			if (u && u->owner == p->id && (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & strategies))
				u->ai_upgrade(rules_state);
		}
	}
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u = unit_at(rules_state, i);
		if (!u || u->owner != p->id) continue;
		int32_t needed = static_cast<int32_t>(static_cast<uint32_t>(p->city_count) * upgrade_gold_by_city);
		if (const int32_t n = p->count_wonders_with_small_flag(rules_state, small_wonder_upgrades, nullptr); n > 0)
			needed = static_cast<int32_t>(static_cast<uint32_t>(needed) + static_cast<uint32_t>(upgrade_gold_share / n));
		if (p->treasury() > needed) u->ai_upgrade(rules_state);
	}
}

namespace civ3::players {

namespace {

// An AI's part of the start of its turn (begin_turn's, which makes its
// deals' lists and gives its draws).
template <class Draw, class Clear>
void ai_begin_turn(civ3::GameState& rules_state, Player* p, TripleList* deal_a, TripleList* deal_b, Draw draw, Clear clear) {
	const int32_t id = p->id;
	// Its grudges and waits.
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !(p->contact[q] & Player::has_contact)) continue;
		int32_t& grudge = p->unknown_c30[q];
		const int32_t their_rank = civ3::player(rules_state, q)->unknown_24;
		if (p->unknown_24 > their_rank || !p->shares_landmass(rules_state, q) ||
		    p->relations[q][static_cast<int32_t>(relation_rank)] <
		        player(rules_state, q)->relations[id][Player::aggression]) {
			grudge = grudge / 2;
		} else if (grudge < static_cast<int32_t>(static_cast<uint32_t>(civ3::player(rules_state, q)->city_count) * grudge_by_city)) {
			const int32_t step = civ3::checked_div(rank_top - p->unknown_24, rank_top + 1 - their_rank, "Player::begin_turn");
			grudge = static_cast<int32_t>(static_cast<uint32_t>(step) + static_cast<uint32_t>(grudge));
		}
		if (p->unknown_b30[q] > 0) p->unknown_b30[q] = p->unknown_b30[q] - 1;
		if (p->unknown_bb0[q] > 0) p->unknown_bb0[q] = p->unknown_bb0[q] - 1;
	}
	// The intruders' consequences. A network game with a person in it notes
	// them for the screen's person (but its own of the slot 0x74's, which
	// waits), a hotseat game with one queues them for the person, else the
	// AI acts and meets no one it acted toward this turn.
	uint32_t acted = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
		const uint32_t contact = p->contact[q];
		int32_t kind;
		if (contact & contact_slot_74) kind = meeting_slot_74;
		else if (contact & contact_threat) kind = meeting_threat;
		else if (contact & contact_new) kind = meeting_new;
		else continue;
		const bool person = civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id) || civ3::game::player_is_human(rules_state, id);
		if (civ3::net::is_multiplayer() && person) {
			const int32_t screen = civ3::game::the_interface().screen_player();
			if ((q == screen || id == screen) && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, id)->id)) {
				net::MpMeetings* meetings = net::the_meetings();
				meetings->asked[id] = 1;
				meetings->kinds[id] = kind;
			}
			if (kind == meeting_slot_74) p->unknown_b30[q] = contact_wait;
			continue;
		}
		if (rules_state.game.is_offline_mp && person) {
			player(rules_state, q)->queue_ai_contact(rules_state, id, kind);
			if (kind == meeting_slot_74) p->unknown_b30[q] = contact_wait;
			continue;
		}
		if (kind == meeting_slot_74) p->hold_meeting(rules_state, q, true);
		else if (kind == meeting_threat) p->threaten_intruder(rules_state, q);
		else p->warn_intruder(rules_state, q);
		acted |= civ3::bit(q);
	}
	// The war's choice: rarer the higher its rank, at a low difficulty, for a
	// peaceful civilization, at war, in anarchy, with a site for a city left
	// on its capital's landmass while it has fewer than twice the optimal
	// cities, under a government of war weariness, with few offensive or
	// defensive units, or without the gold for upgrades.
	const auto choose_war = [&] {
		if (!draw(static_cast<uint32_t>(rank_top - p->unknown_24))) return;
		if (rules_state.game.difficulty <= 0 && !draw(0x20)) return;
		auto& civ = rules_state.scenario.civilizations[p->race];
		const int32_t aggression = static_cast<int32_t>(civ.effective_aggression(rules_state));
		if (!draw(static_cast<uint32_t>(12 - aggression * 2))) return;
		if (p->war_count(rules_state, wars_with_plotted) != 0 && !draw(0x10)) return;
		if (p->government == rules_state.scenario.transition_government && !draw(8)) return;
		City* capital = find_city(&rules_state.city_list, p->capital);
		if (!capital) return;
		Map* map = &rules_state.scenario.map;
		const int32_t home = static_cast<int16_t>(map->tile_at(rules_state, capital->x, capital->y)->get_landmass());
		if (p->city_count < static_cast<int32_t>(static_cast<uint32_t>(p->optimal_city_count(rules_state)) * 2)) {
			for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
				const int32_t half = map->width >> 1;
				if (half == 0) divide_error("Player::begin_turn");
				const int32_t t = i & 0xFFFF, y = t / half, x = (y & 1) + t % half * 2;
				Tile* tile = map::tile_at(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF));
				if (static_cast<int16_t>(tile->get_landmass()) != home) continue;
				if (rules_state.game.city_site_value(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF), id, false, nullptr) <= 0)
					continue;
				if (!draw(2)) return;
				break;
			}
		}
		const auto governments = rules_state.scenario.governments;
		if (governments[p->government].war_weariness != 0 && !draw(2)) return;
		const int32_t cities = p->city_count;
		const int32_t offence = p->units_by_strategy[static_cast<int32_t>(units_offence)], defence = p->units_by_strategy[1];
		if ((offence < cities / 2 || defence < cities) && !draw(2)) return;
		if ((offence < cities / 2 || defence < static_cast<int32_t>(static_cast<uint32_t>(cities) * 2)) && !draw(2)) return;
		if ((offence < cities || defence < static_cast<int32_t>(static_cast<uint32_t>(cities) * 2)) && !draw(2)) return;
		int32_t needed = static_cast<int32_t>(static_cast<uint32_t>(cities) * upgrade_gold_by_city);
		if (const int32_t n = p->count_wonders_with_small_flag(rules_state, small_wonder_upgrades, nullptr); n > 0)
			needed = static_cast<int32_t>(static_cast<uint32_t>(needed) + static_cast<uint32_t>(upgrade_gold_share / n));
		if (p->treasury() <= needed && !draw(2)) return;
		p->choose_war(rules_state);
	};
	choose_war();
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == id || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) continue;
		if ((p->contact[q] & Player::has_contact) && draw(4)) p->propose_treaties(rules_state, q);
	}
	if (!draw(8)) return;

	// The meetings with the people it has contact with.
	int32_t amount{};
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == id || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || !civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id) || !(p->contact[q] & Player::has_contact)) continue;
		if (!civ3::net::is_multiplayer() && p->unknown_b30[q] > 0) continue;
		if ((acted & civ3::bit(q)) || !p->would_meet_with(rules_state, q))
			continue;
		// The offer's way to the person: the hotseat queue, the network's
		// pending deal (one at a time) or the diplomacy screen for the
		// screen's person; then a wait before the next.
		const auto offer = [&](uint32_t kind, uint32_t sub, uint32_t flag) {
			if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id) && rules_state.game.is_offline_mp) {
				player(rules_state, q)->queue_ai_deal(static_cast<int32_t>(kind), static_cast<int32_t>(sub), id, static_cast<uint8_t>(flag), 0, 0, deal_a, deal_b);
			} else if (q == civ3::game::the_interface().screen_player()) {
				if (civ3::net::is_multiplayer()) {
					net::MpPendingDeal* pending = net::the_pending_deal();
					if (!pending->open) {
						pending->open = 1;
						pending->message = static_cast<int32_t>(kind);
						pending->arg = static_cast<int32_t>(sub);
						pending->civ = id;
						pending->no_audience = static_cast<uint8_t>(flag);
						pending->meeting = 0;
						pending->their_proposal = 0;
						TripleList* to_a = &pending->our_offers, *to_b = &pending->their_offers;
						clear(to_a);
						clear(to_b);
						for (const auto& [from, to] : {std::pair{deal_a, to_a}, std::pair{deal_b, to_b}})
							for (TripleNode* at = from->head; at; at = static_cast<TripleNode*>(at)->next) {
								TripleNode* n(at);
								to->append(n->item[0], n->item[1], n->item[2]);
							}
					}
				} else {
					civ3::game::the_interface().diplomacy(static_cast<int32_t>(kind), static_cast<int32_t>(sub), id, static_cast<uint8_t>(flag), 0, 0, deal_a, deal_b);
				}
			}
			p->unknown_b30[q] = contact_wait;
		};
		// The makers of offers, which fill the deals' lists (b's first).
		const auto made = [&](uint32_t r) { return static_cast<uint8_t>(r) != 0; };
		const auto not_multiplayer = [&] { return static_cast<uint32_t>(!civ3::net::is_multiplayer()); };
		if (p->at_war[q]) {
			if (p->ai_offer_peace(rules_state, deal_b, deal_a, q, not_multiplayer() != 0))
				offer(offer_peace, 0, 0);
			continue;
		}
		if (p->demand_tribute(rules_state, deal_b, deal_a, q)) {
			const int32_t their_rank = civ3::player(rules_state, q)->unknown_24;
			if (rank_top - p->unknown_24 <= static_cast<int32_t>(static_cast<uint32_t>(rank_top - their_rank) * 2) &&
			    draw(static_cast<uint32_t>(rank_top - p->unknown_24)) &&
			    p->relations[q][static_cast<int32_t>(relation_rank)] <= player(rules_state, q)->relations[id][Player::aggression]) {
				const auto mood = [&] { return static_cast<int32_t>(0u - static_cast<uint32_t>(p->attitude_toward(rules_state, q, false))); };
				const int32_t limit = mood() < 1 ? 1 : mood();
				if (draw(static_cast<uint32_t>(limit))) {
					auto& civ = rules_state.scenario.civilizations[p->race];
					if (draw(static_cast<uint32_t>(2 - static_cast<int32_t>(civ.effective_aggression(rules_state))))) {
						offer(offer_tribute, 0, 1);
						continue;
					}
				}
			}
		}
		if (!draw(2) && p->propose(rules_state, q, 0)) continue;
		const auto crt_rand = [&] { return static_cast<int32_t>(civ3::crt::rand()); };
		if (made(static_cast<uint32_t>(p->ai_offer_pact(rules_state, deal_b, deal_a, q, not_multiplayer(), 1))) &&
		    static_cast<int16_t>(crt_rand() % 3) == 0) {
			offer(offer_pact, 0, 0);
			continue;
		}
		if (made(static_cast<uint32_t>(p->ai_offer_alliance(rules_state, deal_b, deal_a, q, not_multiplayer(), 1, &amount))) &&
		    static_cast<int16_t>(crt_rand() % 2) == 0) {
			offer(offer_alliance, static_cast<uint32_t>(amount), 0);
			continue;
		}
		if (made(static_cast<uint32_t>(p->ai_offer_embargo(rules_state, deal_b, deal_a, q, not_multiplayer(), 1, &amount)))) {
			crt_rand();
			offer(offer_embargo, static_cast<uint32_t>(amount), 0);
		}
	}
}

} // namespace

} // namespace civ3::players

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
// with: peace at war, else a demand of tribute, a proposal, a trade, a
// demand of the offer's kind or a gift, which the person's diplomacy
// screen, the hotseat queue or the network's pending deal takes. Last its
// slot 0x70.
void civ3::Player::begin_turn(civ3::GameState& rules_state) {
	Player* p = this;

	TripleList deal_a_storage{};
	TripleList* deal_a = &deal_a_storage;
	TripleList deal_b_storage{};
	TripleList* deal_b = &deal_b_storage;
	for (TripleList* deal : {deal_b, deal_a}) {
		deal->count = 0;
		deal->head = nullptr;
		deal->tail = nullptr;
	}
	const auto draw = [&](uint32_t limit) { return (rules_state.game.random.draw(limit) & 0xFFFF) == 0; };
	const auto human_id = [&](int32_t id) { return civ3::game::player_is_human(rules_state, id); };
	const auto clear = [&](TripleList* list) {
		for (TripleNode* at = list->head; at;) {
			TripleNode* node(at);
			TripleNode* next = node->next;
			node->delete_with(1);
			at = next;
		}
		list->head = nullptr;
		list->tail = nullptr;
		list->count = 0;
	};
	if (p->id != 0) {
		int32_t threat[Player::count] = {};
		Map* map = &rules_state.scenario.map;
		for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
			Unit* u = unit_at(rules_state, i);
			if (!u || !u->is_visible_to(rules_state, p->id, 0)) continue;
			const int32_t id = p->id;
			const int32_t owner = u->has_ability(rules_state, biq::UnitType::hidden_nationality) && id != -1 && id != 0 &&
			                              id != u->owner
			                          ? 0
			                          : u->owner;
			if (!human_id(p->id) && !human_id(civ3::player(rules_state, owner)->id)) continue;
			if (p->at_war[owner] || !(p->contact[owner] & Player::has_contact)) continue;
			const auto tile = [&] { return map->tile_at(rules_state, u->x, u->y); };
			if ((static_cast<uint32_t>(tile()->get_territory()) & 0xFF) != static_cast<uint32_t>(p->id)) continue;
			const auto military = [&] {
				if (u->attack_strength(rules_state) > 0 || u->defence_strength(rules_state) > 0)
					return true;
				if (civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && !u->has_ability(rules_state, biq::UnitType::cruise_missile))
					return true;
				return static_cast<uint8_t>(u->has_military_ability(rules_state)) != 0;
			};
			int32_t add;
			if (static_cast<uint8_t>(tile()->is_water())) {
				add = military() ? threat_water_military : threat_water;
			} else {
				const auto landmass = static_cast<int16_t>(
					map::tile_at(rules_state, u->x, u->y)->get_landmass());
				civ3::map::nearest_city(rules_state, u->x, u->y, p->id, int32_t{landmass}, static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), nullptr);
				if (rules_state.nearest_city_steps == 1)
					add = military() ? threat_near_military : threat_near;
				else
					add = military() ? threat_far_military : threat_far;
			}
			threat[static_cast<uint32_t>(owner) & 31] = static_cast<int32_t>(static_cast<uint32_t>(threat[static_cast<uint32_t>(owner) & 31]) + static_cast<uint32_t>(add));
		}
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) p->contact[q] &= ~contact_intruders;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || p->at_war[q]) continue;
			int32_t& sum = p->unknown_db0[q];
			const int32_t t = threat[q];
			if (t <= 0) {
				sum = sum / 2;
				continue;
			}
			if (!(p->treaties[q] & treaty_passage) && sum == 0) p->contact[q] |= contact_new;
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(t));
			if (!(p->treaties[q] & treaty_passage)) {
				p->contact[q] |= contact_present;
				if (sum >= threat_large) p->contact[q] |= contact_threat;
			}
		}
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) || q == p->id) continue;
			for (uint32_t k = 0; k < 19; ++k) {
				int32_t& r = p->relations[q][k];
				if (k == relation_by_ten) {
					if (r > relation_ten) r = r - relation_ten;
				} else if (k == relation_cleared) {
					if (r > 0) r = 0;
				} else if (r > 0 && draw(relation_draws[k])) {
					r = r - 1;
				}
			}
		}
		if (!human_id(p->id)) players::ai_begin_turn(rules_state, p, deal_a, deal_b, draw, clear);
		p->expire_deals(rules_state);
	}
	for (TripleList* deal : {deal_a, deal_b}) {
		for (TripleNode* at = deal->head; at;) {
			TripleNode* node(at);
			TripleNode* next = node->next;
			node->delete_with(1);
			at = next;
		}
		deal->head = nullptr;
		deal->tail = nullptr;
		deal->count = 0;
	}
}

