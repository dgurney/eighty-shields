// The AI's offers at the start of its turn (civ3/game/player_turn.cpp's
// begin_turn) and what it keeps for a person of a hotseat game: a mutual
// protection pact (with a right of passage, and gold to make up its value),
// an alliance and an embargo against a third player, each with the deal's
// items put on the two lists of offers; and the deal or the greeting queued
// for a person, which the person meets at the start of their turn
// (civ3/game/turn_loop.cpp).
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include "civ3/game/interface.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"

namespace {

using civ3::Player;
using civ3::TripleList;
// The deal's items (diplomacy_deals.cpp's Kind): a treaty (a pact, a right of
// passage), an alliance, an embargo, gold.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_gold = 7;
constexpr int32_t pact = 1, passage = 2, gold_a_turn = 0;
// A pact's gold a turn: a twentieth of the lump, rounded up.
constexpr int32_t gold_turns = 20;
// The best value a third player's deal is taken below.
constexpr int32_t no_value = 9999;
// The greetings' kinds.
enum Greeting : int32_t { greet_meeting = 0, greet_threat = 1, greet_warning = 2 };

// A list emptied as the original inlines it: each node deleted (its slot 0
// with 1), the next read first, then its head, tail and count cleared.
void empty(TripleList* l) {
	for (civ3::TripleNode* node = l->head; node;) {
		civ3::TripleNode* next = node->next;
		node->delete_with(1u);
		node = next;
	}
	l->head = 0;
	l->tail = 0;
	l->count = 0;
}

void append(TripleList* l, int32_t kind, int32_t sub, int32_t amount) {
	l->append(kind, sub, amount);
}
void prepend(TripleList* l, int32_t kind, int32_t sub, int32_t amount) {
	l->prepend(kind, sub, amount);
}

// What the AI makes of the other's value of a deal (players::ai_adjust_value),
// with the offer's two flags, their low bytes.
int32_t adjusted(civ3::GameState& rules_state, Player* p, int32_t q, int32_t value, uint32_t flag, uint32_t one) {
	return p->ai_adjust_value(rules_state, q, value, (flag & 0xFF) != 0, (one & 0xFF) != 0);
}

// The third player p is at war with whom q is not, in contact with q, for a
// deal `can` allows, whose value to p less the other's (adjusted) is the
// least above none; -1 for none.
template <class Can, class Value>
int32_t third_player(civ3::GameState& rules_state, Player* p, int32_t q, uint32_t flag, uint32_t one, Can can, Value value) {
	int32_t best = no_value, third = -1;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p->id || k == q || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, k)->id)) continue;
		if (!p->at_war[k] || civ3::player(rules_state, q)->at_war[k]) continue;
		if (!(civ3::player(rules_state, q)->contact[k] & Player::has_contact)) continue;
		if (!can(k)) continue;
		const int32_t ours = value(p, q, k);
		const int32_t d = static_cast<int32_t>(static_cast<uint32_t>(ours) - static_cast<uint32_t>(adjusted(rules_state, p, q, value(civ3::player(rules_state, q), p->id, k), flag, one)));
		if (d > 0 && d < best) {
			best = d;
			third = k;
		}
	}
	return third;
}

// A right of passage put first on both lists, where neither side's third
// player turns on it and p may sign one with q.
void add_passage(civ3::GameState& rules_state, Player* p, int32_t q, TripleList* theirs, TripleList* ours) {
	if (civ3::player(rules_state, q)->third_of_relation_3(rules_state, p->id) != -1) return;
	if (!p->can_sign_passage(rules_state, q, 0)) return;
	prepend(ours, item_treaty, passage, 0);
	prepend(theirs, item_treaty, passage, 0);
}

} // namespace

// A mutual protection pact with q, where no third player's regard turns on it
// and p may sign one: its value to p, made up with gold where the other's
// (adjusted) is more, not below it; the pact (and a right of passage) put on
// both lists, `theirs` taking the gold a turn. The original keeps the values
// and the gold in its own argument slots, which add_gold takes.
bool civ3::Player::ai_offer_pact(civ3::GameState& rules_state, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one) {
	Player* p = this;
	int32_t need = static_cast<int32_t>(flag);
	int32_t gold = static_cast<int32_t>(one);
	int32_t have = q;

	if (civ3::player(rules_state, q)->third_of_relation_2(rules_state, p->id) != -1) return false;
	if (!p->can_sign_pact(rules_state, q, false)) return false;
	have = p->pact_value(rules_state, q);
	const int32_t value = civ3::player(rules_state, q)->pact_value(rules_state, p->id);
	const int32_t wanted = adjusted(rules_state, p, q, value, flag, one);
	need = wanted;
	gold = 0;
	p->ai_add_gold(rules_state, q, &gold, &have, &need, true, true);
	if (have < wanted) return false;
	if (!theirs || !ours) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_treaty, pact, 0);
	append(theirs, item_treaty, pact, 0);
	add_passage(rules_state, p, q, theirs, ours);
	const int32_t lump = gold;
	const int32_t a_turn = lump / gold_turns + (lump % gold_turns > 0 ? 1 : 0);
	if (a_turn > 0) append(theirs, item_gold, gold_a_turn, a_turn);
	return true;
}

// An alliance with q against the third player third_player picks, into
// `third`; with lists to put it on, the alliance on both (and a right of
// passage).
bool civ3::Player::ai_offer_alliance(civ3::GameState& rules_state, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one, int32_t* third) {
	Player* p = this;
	if (civ3::player(rules_state, q)->third_of_relation_2(rules_state, p->id) != -1) return false;
	const int32_t k = third_player(rules_state, p, q, flag, one, [&](int32_t e) { return p->can_sign_alliance(rules_state, q, e, false); }, [&](Player* a, int32_t b, int32_t e) { return a->alliance_value(rules_state, b, e); });
	if (k == -1) return false;
	if (!theirs || !ours || !third) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_alliance, k, 0);
	append(theirs, item_alliance, k, 0);
	add_passage(rules_state, p, q, theirs, ours);
	(*third) = k;
	return true;
}

// An embargo with q against a third player, likewise, without the passage.
bool civ3::Player::ai_offer_embargo(civ3::GameState& rules_state, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one, int32_t* third) {
	Player* p = this;
	const int32_t k = third_player(rules_state, p, q, flag, one, [&](int32_t e) { return p->can_sign_embargo(rules_state, q, e, false); }, [&](Player* a, int32_t b, int32_t e) { return a->embargo_value(rules_state, b, e); });
	if (k == -1) return false;
	if (!theirs || !ours || !third) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_embargo, k, 0);
	append(theirs, item_embargo, k, 0);
	(*third) = k;
	return true;
}

// A greeting of `kind` from the AI `from` for a person (none for an AI).
void civ3::Player::queue_ai_contact(civ3::GameState& rules_state, int32_t from, int32_t kind) {
	Player* p = this;
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, from)->id)) return;
	p->contact_waiting[from] = 1;
	p->contact_kind[from] = kind;
}

// A deal from the AI `from` for a person, where none waits from it yet: the
// diplomacy screen's message, argument and flags, and its offers copied from
// `ours` and `theirs` (none for null) into the lists kept for it.
void civ3::Player::queue_ai_deal(int32_t message, int32_t arg, int32_t from, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList* ours, TripleList* theirs) {
	Player* p = this;
	if (from < 0 || from >= int32_t{Player::count} || p->deal_waiting[from]) return;
	p->deal_waiting[from] = 1;
	p->deal_message[from] = message;
	p->deal_arg[from] = arg;
	p->deal_from[from] = from;
	p->deal_no_audience[from] = no_audience;
	p->deal_meeting[from] = meeting;
	p->deal_their_proposal[from] = their_proposal;
	TripleList* kept_ours = &p->lists_1ed0[from], *kept_theirs = &p->hotseat_offers[from];
	empty(kept_ours);
	empty(kept_theirs);
	const auto copy = [&](TripleList* from_list, TripleList* to) {
		if (!from_list) return;
		for (civ3::TripleNode* n = from_list->head; n; n = n->next)
			append(to, n->item[0], n->item[1], n->item[2]);
	};
	copy(ours, kept_ours);
	copy(theirs, kept_theirs);
}

// The greeting `from` keeps for it, where `from` is in the game: a meeting, a
// threat or a warning toward it, then none.
void civ3::Player::ai_greet(civ3::GameState& rules_state, int32_t from) {
	Player* p = this;
	if (!p->contact_waiting[from] || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, from)->id)) return;
	switch (int32_t{p->contact_kind[from]}) {
	case greet_meeting: civ3::player(rules_state, from)->hold_meeting(rules_state, p->id, true); break;
	case greet_threat: civ3::player(rules_state, from)->threaten_intruder(rules_state, p->id); break;
	case greet_warning: civ3::player(rules_state, from)->warn_intruder(rules_state, p->id); break;
	default: break;
	}
	p->contact_waiting[from] = 0;
	p->contact_kind[from] = -1;
}

// The deal `from` keeps for it, where `from` is in the game: the diplomacy
// screen opened with it and its offers (none for empty lists), then the
// deal and its lists none.
void civ3::Player::ai_propose(civ3::GameState& rules_state, int32_t from) {
	Player* p = this;
	if (!p->deal_waiting[from] || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, from)->id)) return;
	TripleList* kept_theirs = &p->hotseat_offers[from], *kept_ours = &p->lists_1ed0[from];
	TripleList* theirs = kept_theirs->head ? kept_theirs : nullptr;
	TripleList* ours = kept_ours->head ? kept_ours : nullptr;
	civ3::game::the_interface().diplomacy(p->deal_message[from], p->deal_arg[from], p->deal_from[from], p->deal_no_audience[from], p->deal_meeting[from], p->deal_their_proposal[from], ours, theirs);
	p->deal_waiting[from] = 0;
	p->deal_message[from] = -1;
	p->deal_arg[from] = -1;
	p->deal_from[from] = -1;
	p->deal_no_audience[from] = 0;
	p->deal_meeting[from] = 0;
	p->deal_their_proposal[from] = 0;
	empty(kept_theirs);
	empty(kept_ours);
}

