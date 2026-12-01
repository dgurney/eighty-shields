// Contact, war declarations, deal cancellation, and peace treaties.

#include "civ3/engine/snippets.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/game/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/trade_net.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_makepeace, "MAKEPEACE");
CIV3_STRING(str_militaryallianceourwar, "MILITARYALLIANCEOURWAR");
CIV3_STRING(str_militaryalliancewaronus, "MILITARYALLIANCEWARONUS");
CIV3_STRING(str_mutualprotectionourwar, "MUTUALPROTECTIONOURWAR");
CIV3_STRING(str_mutualprotectionwaronus, "MUTUALPROTECTIONWARONUS");
CIV3_STRING(str_summary_declare_war, "SUMMARY_DECLARE_WAR");
CIV3_STRING(str_summary_they_declare_war_on_us, "SUMMARY_THEY_DECLARE_WAR_ON_US");

} // namespace source_literals
} // namespace

namespace {

using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// The contact's bits: the AI's wish to meet [guess: a person], and those a
// war clears (all but contact and the military map).
constexpr uint32_t contact_ai = 2, contact_war_clears = 0x3e;
// The treaties' bits: a mutual protection pact, a right of passage, and
// the bit tested with the pact that no code sets.
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// The network's kinds of a diplomatic change (mp_send_diplomacy): contact,
// the AI's contact bit and war.
constexpr uint32_t mp_contact = 1, mp_contact_ai = 2, mp_war = 0x3e;
// The threat of a player's units in another's territory (unknown_db0) from
// which, without a right of passage, a war counts their incursion.
constexpr int32_t threat_large = 0x200;
// The wait an AI sets after meeting a person (unknown_b30).
constexpr int32_t contact_wait = 0x20;
// The war's reasons that a third player's alliance or pact brings: the
// ally's id plus 0x22, or plus 2.
constexpr int32_t reason_alliance = 0x22, reason_pact = 2;
// The war weariness an unprovoked war adds to the aggressor by its mood
// toward the victim (0, 1), and takes off the victim.
constexpr int32_t weariness_mood_0 = 60, weariness_mood_1 = 30, weariness_victim = 30;
// The grudge the AI starts a peace with (unknown_bb0).
constexpr int32_t peace_grudge = 8;
// The relation fields these change that Player::Relation leaves unnamed,
// but 0 and 3, which they reach only in another player's (players_relations' columns 0
// and 3, every war declared on it and those while its units were in the
// other's territory): the alliances' and pacts' deals a peace broke, and one
// whose 0 makes a war weigh on the war weariness [guess: provocations].
constexpr uint32_t relation_peace_broken = 2, relation_provoked = 4;
// A deal's item kinds the peace breaks: a treaty (of sub-kind 1, a mutual
// protection pact) and an alliance.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_pact = 1;

bool in_game_id(civ3::GameState& rules_state, int32_t id) { return (rules_state.game.player_bits & civ3::bit(id)) != 0; }
int32_t& relation(civ3::GameState& rules_state, uint32_t slot, int32_t q, int32_t who) {
	return civ3::player(rules_state, q)->relations[who][static_cast<int32_t>(slot)];
}
Unit* unit_at(civ3::GameState& rules_state, int32_t i) { return find_unit(&rules_state.unit_list, i); }
// The territory of a unit's tile.
int32_t territory_of(civ3::GameState& rules_state, Unit* u) {
	Map* map = &rules_state.scenario.map;
	Tile* t = map->tile_at(rules_state, u->x, u->y);
	return static_cast<int32_t>(static_cast<uint32_t>(t->get_territory()) & 0xFF);
}
// A unit's owner as `viewer` sees it: none (0) for one of hidden nationality
// of another (the war's own test leaves out the barbarians' check).
int32_t seen_owner(civ3::GameState& rules_state, Unit* u, int32_t viewer, bool check_barbarians) {
	if (u->has_ability(rules_state, civ3::biq::UnitType::hidden_nationality) && viewer != -1 &&
	    (!check_barbarians || viewer != 0) && viewer != u->owner)
		return 0;
	return u->owner;
}
// Whether a screen's player sees what happens between it and q: an embassy
// with it while not at war, or a spy (players::embassy_or_spy, inlined).
bool screen_knows(civ3::GameState& rules_state, int32_t screen, int32_t q) {
	return (civ3::player(rules_state, screen)->embassy[q] && !civ3::player(rules_state, screen)->at_war[q]) ||
	       civ3::player(rules_state, screen)->spy[q];
}
void text_param(uint32_t index, const char* text) {
	civ3::engine::text_param_string(index, text, -1, -1);
}
const char* formal_name(civ3::GameState& rules_state, Player* p) { return static_cast<const char*>(p->civ_formal_name(rules_state)); }
const char* noun(civ3::GameState& rules_state, Player* p) { return static_cast<const char*>(p->civ_noun(rules_state)); }
void summary(const char* text) {
	civ3::game::the_interface().notice(text, civ3::game::NoticeAction::none);
}
void recompute_trade(civ3::GameState& rules_state, int32_t a, int32_t b) {
	rules_state.trade_net.recompute_player_connections(rules_state, a, true, false, static_cast<int32_t>(none));
	rules_state.trade_net.recompute_player_connections(rules_state, b, true, false, static_cast<int32_t>(none));
	rules_state.trade_net.recompute_resources(rules_state, false);
}

// A unit that its owner's war may bring a pact's war over, as the peace
// tests it: of attack or defence, or of bombard, or of the military ability.
bool military(civ3::GameState& rules_state, Unit* u) {
	using namespace civ3;
	if (u->attack_strength(rules_state) > 0 || u->defence_strength(rules_state) > 0) return true;
	if (civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && !u->has_ability(rules_state, civ3::biq::UnitType::cruise_missile)) return true;
	if (u->has_ability(rules_state, civ3::biq::UnitType::nuclear)) return true;
	return civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && u->has_ability(rules_state, civ3::biq::UnitType::cruise_missile);
}

// Removes a node from a list in place, as the end of the deals inlines it:
// the next node.
TripleNode* unlink(TripleList* list, TripleNode* node) {
	TripleNode* n = node;
	TripleNode* prev = n->prev, *next = n->next;
	if (prev) {
		if (next) {
			prev->next = next;
			next->prev = prev;
		} else {
			prev->next = nullptr;
			list->tail = prev;
		}
	} else if (next) {
		next->prev = nullptr;
		list->head = next;
	} else {
		list->head = nullptr;
		list->tail = nullptr;
	}
	node->delete_with(1u);
	list->count = list->count - 1;
	return next;
}

} // namespace

// Establish contact with q if p sees one of q's units or has a unit adjacent to q's territory.
void civ3::Player::check_contact(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	if (!civ3::game::player_is_human(rules_state, p->id) && civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) {
		civ3::player(rules_state, q)->check_contact(rules_state, p->id);
		return;
	}
	bool met = false;
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u = unit_at(rules_state, i);
		if (!u) continue;
		if (seen_owner(rules_state, u, p->id, true) == q) {
			if (!u->is_visible_to(rules_state, p->id, 0)) continue;
			const int32_t x = u->x, y = u->y;
			Map* map = &rules_state.scenario.map;
			uint32_t seen = map->tile_at(rules_state, x, y)->visible[0];
			seen |= map::tile_at(rules_state, x, y)->visible[1];
			seen |= map::tile_at(rules_state, x, y)->visible[2];
			seen |= map::tile_at(rules_state, x, y)->visible_by_recon;
			if (seen & civ3::bit(p->id)) met = true;
			continue;
		}
		if (seen_owner(rules_state, u, q, true) != p->id) continue;
		for (int32_t k = 0; k < 9; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			Map* map = &rules_state.scenario.map;
			const int32_t x = map->wrap_x(static_cast<int32_t>(static_cast<uint32_t>(u->x) + static_cast<uint32_t>(dx)));
			int32_t y = static_cast<int32_t>(static_cast<uint32_t>(u->y) + static_cast<uint32_t>(dy));
			const int32_t height = map->height;
			if (map->wrap_flags & Map::wraps_y) {
				if (y < 0) y = static_cast<int32_t>(static_cast<uint32_t>(y) + static_cast<uint32_t>(height));
				else if (y >= height) y = static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(height));
			}
			if (x < 0 || x >= map->width || y < 0 || y >= height) continue;
			Tile* t = map->tile_at(rules_state, x, y);
			if (static_cast<int32_t>(static_cast<uint32_t>(t->get_territory()) & 0xFF) == q) met = true;
		}
	}
	if (met) p->make_contact(rules_state, q, false);
}

// Contact with q, both ways, and the AI's wish to meet on each AI's side;
// in a network game with a person in it, unless `local`, through the
// network. Between a person and an AI, the AI waits before meeting it.
void civ3::Player::make_contact(civ3::GameState& rules_state, int32_t q, bool local) {
	Player* p = this;
	if (p->id == civ3::game::the_interface().screen_player()) civ3::game::map_music_next_track(rules_state);
	if (q <= 0 || q == p->id || (p->contact[q] & Player::has_contact)) return;
	const auto networked = [&] {
		return civ3::net::is_multiplayer() && !local && (civ3::game::player_is_human(rules_state, p->id) || civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id));
	};
	if (networked()) {
		the_mp_object().MpObject::send_diplomacy(p->id, q, mp_contact, 0);
		the_mp_object().MpObject::send_diplomacy(q, p->id, mp_contact, 0);
	} else {
		p->contact[q] |= Player::has_contact;
		civ3::player(rules_state, q)->contact[p->id] |= Player::has_contact;
	}
	if (!civ3::game::player_is_human(rules_state, p->id)) {
		if (networked())
			the_mp_object().MpObject::send_diplomacy(p->id, q, mp_contact_ai, 0);
		else
			p->contact[q] |= contact_ai;
	}
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) {
		if (networked())
			the_mp_object().MpObject::send_diplomacy(q, p->id, mp_contact_ai, 0);
		else
			civ3::player(rules_state, q)->contact[p->id] |= contact_ai;
	}
	const bool ours = civ3::game::player_is_human(rules_state, p->id);
	if (!ours && civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) {
		p->unknown_b30[q] = contact_wait;
	} else if (ours && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) {
		civ3::player(rules_state, q)->unknown_b30[p->id] = contact_wait;
	}
}

// Declare war on q (reason: 0/1 own, 2..0x21 MPP with reason-2, >=0x22 alliance with reason-0x22).
void civ3::Player::declare_war(civ3::GameState& rules_state, int32_t q, int32_t reason) {
	Player* p = this;
	if (q <= 0 || q == p->id || p->at_war[q]) return;
	p->make_contact(rules_state, q, false);
	if ((p->treaties[q] & treaty_passage) ||
	    civ3::player(rules_state, q)->unknown_db0[p->id] >= threat_large) {
		for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
			Unit* u = unit_at(rules_state, i);
			if (!u || seen_owner(rules_state, u, q, false) != p->id) continue;
			if (!u->is_visible_to(rules_state, q, 0) || territory_of(rules_state, u) != q) continue;
			relation(rules_state, 3, q, p->id) += 1;
			break;
		}
	}
	relation(rules_state, 0, q, p->id) += 1;
	civ3::player(rules_state, q)->at_war[p->id] = 1;
	p->at_war[q] = 1;
	if (civ3::net::is_multiplayer() && (civ3::game::player_is_human(rules_state, p->id) || civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id))) {
		the_mp_object().MpObject::send_diplomacy(q, p->id, mp_war, 1);
		the_mp_object().MpObject::send_diplomacy(p->id, q, mp_war, 1);
	} else {
		civ3::player(rules_state, q)->contact[p->id] &= ~contact_war_clears;
		p->contact[q] &= ~contact_war_clears;
	}
	civ3::player(rules_state, q)->unknown_db0[p->id] = 0;
	p->unknown_db0[q] = 0;
	if (reason == 0 && p->relations[q][static_cast<int32_t>(relation_provoked)] == 0) {
		const int32_t mood = static_cast<int32_t>(p->mood_toward(rules_state, q, 0));
		if (mood == 0) p->unknown_cb0[q] = p->unknown_cb0[q] + weariness_mood_0;
		else if (mood == 1) p->unknown_cb0[q] = p->unknown_cb0[q] + weariness_mood_1;
		civ3::player(rules_state, q)->unknown_cb0[p->id] -= weariness_victim;
	}
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) {
		// The other's relation_score, inlined: 8 times the mean of the first
		// relation fields both ways.
		const int32_t theirs = relation(rules_state, 0, p->id, civ3::player(rules_state, q)->id);
		const int32_t ours = relation(rules_state, 0, q, p->id);
		const int32_t mean = static_cast<int32_t>(static_cast<uint32_t>(theirs) + static_cast<uint32_t>(ours) + 1) / 2;
		civ3::player(rules_state, q)->unknown_bb0[p->id] = static_cast<int32_t>(static_cast<uint32_t>(mean) * 8);
	}
	if (!civ3::game::player_is_human(rules_state, p->id)) p->unknown_bb0[q] = static_cast<int32_t>(p->relation_score(rules_state, q));
	p->cancel_deals(rules_state, q, true);
	recompute_trade(rules_state, q, p->id);

	const int32_t screen = civ3::game::the_interface().screen_player();
	if (p->id != screen && screen != q) {
		if (screen_knows(rules_state, screen, p->id) || screen_knows(rules_state, screen, q)) {
			text_param(0, formal_name(rules_state, p));
			text_param(1, noun(rules_state, civ3::player(rules_state, q)));
			summary(::source_literals::str_summary_declare_war.ptr());
		}
	} else {
		if (reason == 0 || reason == 1) {
			if (q == screen) {
				text_param(0, noun(rules_state, p));
				summary(::source_literals::str_summary_they_declare_war_on_us.ptr());
			}
		} else if (reason >= reason_pact && reason < reason_alliance) {
			Player* ally = civ3::player(rules_state, reason - reason_pact);
			if (p->id == screen) {
				text_param(0, formal_name(rules_state, civ3::player(rules_state, q)));
				text_param(1, formal_name(rules_state, ally));
				summary(::source_literals::str_mutualprotectionourwar.ptr());
			} else if (q == screen) {
				text_param(0, noun(rules_state, ally));
				text_param(1, noun(rules_state, p));
				summary(::source_literals::str_mutualprotectionwaronus.ptr());
			}
		} else if (reason >= reason_alliance) {
			Player* ally = civ3::player(rules_state, reason - reason_alliance);
			if (p->id == screen) {
				text_param(0, formal_name(rules_state, ally));
				text_param(1, formal_name(rules_state, civ3::player(rules_state, q)));
				summary(::source_literals::str_militaryallianceourwar.ptr());
			} else if (q == screen) {
				text_param(0, noun(rules_state, ally));
				text_param(1, noun(rules_state, p));
				summary(::source_literals::str_militaryalliancewaronus.ptr());
			}
		}
	}

	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		Player* other = civ3::player(rules_state, k);
		if (k == p->id || k == q || !in_game_id(rules_state, other->id)) continue;
		if (p->alliances[q] & civ3::bit(k))
			other->declare_war(rules_state, q, p->id + reason_alliance);
		else if (civ3::player(rules_state, q)->alliances[p->id] & civ3::bit(k))
			other->declare_war(rules_state, p->id, q + reason_alliance);
	}
	Player* victim = civ3::player(rules_state, q);
	victim->recompute_landmasses(rules_state, true);
	p->recompute_landmasses(rules_state, true);
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) victim->cities_rush_unit(rules_state);
	if (!civ3::game::player_is_human(rules_state, p->id)) p->cities_rush_unit(rules_state);
}

// Ends the deals between it and q: each of q's deals with it and its deals
// with q, from their headers on, item by item (end_deal_item), while both
// lists have a deal. With `count`, a deal of its that still runs counts
// in q's deals_broken.
void civ3::Player::cancel_deals(civ3::GameState& rules_state, int32_t q, bool count) {
	Player* p = this;
	TripleList* theirs = &civ3::player(rules_state, q)->lists[p->id], *ours = &p->lists[q];
	TripleNode* a = theirs->head, *b = ours->head;
	while (a && b) {
		int32_t n_a = a->item[1];
		const int32_t n_b = b->item[1];
		if (count && n_b > 0 && b->item[2] > rules_state.game.turn)
			relation(rules_state, 1, q, p->id) += 1;
		a = theirs->remove(a);
		b = ours->remove(b);
		for (; n_a > 0; --n_a) {
			if (!a) continue;
			TripleNode* n = a;
			p->end_deal_item(rules_state, q, int32_t{n->item[0]}, int32_t{n->item[1]}, int32_t{n->item[2]});
			a = unlink(theirs, a);
		}
		for (int32_t n = n_b; n > 0; --n) {
			if (!b) continue;
			TripleNode* node = b;
			civ3::player(rules_state, q)->end_deal_item(rules_state, p->id, int32_t{node->item[0]}, int32_t{node->item[1]}, int32_t{node->item[2]});
			b = unlink(ours, b);
		}
	}
}

// Make peace with q, clearing war state, breaking conflicting alliances/MPPs, and expiring AI deals.
void civ3::Player::make_peace(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	if (q <= 0 || q == p->id || !p->at_war[q]) return;
	{
		int32_t& theirs = relation(rules_state, 13, q, p->id);
		theirs = theirs / 2;
		p->relations[q][Player::aggression] = p->relations[q][Player::aggression] / 2;
		relation(rules_state, 14, q, p->id) = 0;
		p->relations[q][Player::aggression_now] = 0;
	}
	civ3::player(rules_state, q)->at_war[p->id] = 0;
	p->at_war[q] = 0;
	if (civ3::player(rules_state, q)->mobilized == 1) {
		Player* other = civ3::player(rules_state, q);
		other->mobilized = 0;
		other->recompute_gains(rules_state);
	}
	if (p->mobilized == 1) {
		p->mobilized = 0;
		p->recompute_gains(rules_state);
	}
	const uint32_t humans = rules_state.game.human_players;
	if (!(humans & civ3::bit(civ3::player(rules_state, q)->id))) civ3::player(rules_state, q)->unknown_bb0[p->id] = peace_grudge;
	if (!(humans & civ3::bit(p->id))) p->unknown_bb0[q] = static_cast<int32_t>(p->eight());
	recompute_trade(rules_state, q, p->id);
	const int32_t screen = civ3::game::the_interface().screen_player();
	if (p->id != screen && q != screen && (screen_knows(rules_state, screen, p->id) || screen_knows(rules_state, screen, q))) {
		text_param(0, formal_name(rules_state, p));
		text_param(1, formal_name(rules_state, civ3::player(rules_state, q)));
		summary(::source_literals::str_makepeace.ptr());
	}

	// A military unit of `enemy`'s in k's territory that k sees, whose deal
	// of a pact `holder` has with k is broken.
	const auto break_pact = [&](int32_t k, int32_t enemy, Player* holder, int32_t& broken) {
		for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
			Unit* u = unit_at(rules_state, i);
			if (!u || seen_owner(rules_state, u, k, true) != enemy) continue;
			if (!u->is_visible_to(rules_state, k, 1) || !military(rules_state, u) || territory_of(rules_state, u) != k) continue;
			if (holder->deal_holds(rules_state, k, item_treaty, item_pact))
				broken += 1;
			holder->cancel_pact(rules_state, k, item_treaty, item_pact, true);
			return;
		}
	};
	const auto pact = [](uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); };
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p->id || k == q || !in_game_id(rules_state, civ3::player(rules_state, k)->id)) continue;
		Player* other = civ3::player(rules_state, q);
		if (p->alliances[q] & civ3::bit(k)) {
			if (p->deal_holds(rules_state, k, item_alliance, q))
				relation(rules_state, 2, k, p->id) += 1;
			p->cancel_pact(rules_state, k, item_alliance, q, true);
		} else if (civ3::player(rules_state, q)->alliances[p->id] & civ3::bit(k)) {
			if (other->deal_holds(rules_state, k, item_alliance, p->id))
				civ3::player(rules_state, k)->relations[q][static_cast<int32_t>(relation_peace_broken)] += 1;
			other->cancel_pact(rules_state, k, item_alliance, p->id, true);
		}
		Player* third = civ3::player(rules_state, k);
		if (pact(p->treaties[k]) && third->at_war[q])
			break_pact(k, q, p, relation(rules_state, 2, k, p->id));
		if (pact(other->treaties[k]) && civ3::player(rules_state, k)->at_war[p->id])
			break_pact(k, p->id, other, third->relations[q][static_cast<int32_t>(relation_peace_broken)]);
	}
	Player* other = civ3::player(rules_state, q);
	other->recompute_landmasses(rules_state, true);
	p->recompute_landmasses(rules_state, true);
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id)) other->expire_deals(rules_state);
	if (!civ3::game::player_is_human(rules_state, p->id)) p->expire_deals(rules_state);
}

