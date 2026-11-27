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

#include "civ3/guest/bytes.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/diplomacy_form.h"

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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
Player player_at(int32_t q) { return civ3::player(u32(q)); }
int32_t player_id(int32_t q) { return civ3::player(u32(q)).id(); }
bool player_in_game(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }

// A list emptied as the original inlines it: each node deleted (its slot 0
// with 1), the next read first, then its head, tail and count cleared.
void empty(const TripleList& l) {
	for (civ3::TripleNode node = *l.head(); node;) {
		const civ3::TripleNode next = *node.next();
		node.delete_with(1u);
		node = next;
	}
	l.head().set(0);
	l.tail().set(0);
	l.count() = 0;
}

void append(const TripleList& l, int32_t kind, int32_t sub, int32_t amount) {
	civ3::triple_list::append(l, kind, sub, amount);
}
void prepend(const TripleList& l, int32_t kind, int32_t sub, int32_t amount) {
	civ3::triple_list::prepend(l, kind, sub, amount);
}

// What the AI makes of the other's value of a deal (players::ai_adjust_value),
// with the offer's two flags, their low bytes.
int32_t adjusted(const Player& p, int32_t q, int32_t value, uint32_t flag, uint32_t one) {
	return civ3::players::ai_adjust_value(p, q, value, (flag & 0xFF) != 0, (one & 0xFF) != 0);
}

// The third player p is at war with whom q is not, in contact with q, for a
// deal `can` allows, whose value to p less the other's (adjusted) is the
// least above none; -1 for none.
template <class Can, class Value>
int32_t third_player(const Player& p, int32_t q, uint32_t flag, uint32_t one, Can can, Value value) {
	int32_t best = no_value, third = -1;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p.id() || k == q || !player_in_game(player_id(k))) continue;
		if (!p.at_war()[u32(k)] || civ3::player(u32(q)).at_war()[u32(k)]) continue;
		if (!(civ3::player(u32(q)).contact()[u32(k)] & Player::has_contact)) continue;
		if (!can(k)) continue;
		const int32_t ours = value(p, q, k);
		const int32_t d = static_cast<int32_t>(u32(ours) - u32(adjusted(p, q, value(player_at(q), p.id(), k), flag, one)));
		if (d > 0 && d < best) {
			best = d;
			third = k;
		}
	}
	return third;
}

// A right of passage put first on both lists, where neither side's third
// player turns on it and p may sign one with q.
void add_passage(const Player& p, int32_t q, const TripleList& theirs, const TripleList& ours) {
	if (civ3::players::third_of_relation_3(player_at(q), p.id()) != -1) return;
	if (!civ3::players::can_sign_passage(p, q, 0)) return;
	prepend(ours, item_treaty, passage, 0);
	prepend(theirs, item_treaty, passage, 0);
}

} // namespace

namespace civ3::players {

// A mutual protection pact with q, where no third player's regard turns on it
// and p may sign one: its value to p, made up with gold where the other's
// (adjusted) is more, not below it; the pact (and a right of passage) put on
// both lists, `theirs` taking the gold a turn. The original keeps the values
// and the gold in its own argument slots, which add_gold takes.
bool ai_offer_pact(Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one) {
	civ3::storage_t<int32_t> need_storage = static_cast<int32_t>(flag);
	civ3::storage_t<int32_t> gold_storage = static_cast<int32_t>(one);
	int32_t q_slot_storage = q;

	const Local<int32_t> have = civ3::local_view<int32_t>(q_slot_storage);
	const Local<int32_t> need = civ3::local_view<int32_t>(need_storage);
	const Local<int32_t> gold = civ3::local_view<int32_t>(gold_storage);
	if (third_of_relation_2(player_at(q), p.id()) != -1) return false;
	if (!can_sign_pact(p, q, false)) return false;
	have.set(pact_value(p, q));
	const int32_t value = pact_value(player_at(q), p.id());
	const int32_t wanted = adjusted(p, q, value, flag, one);
	need.set(wanted);
	gold.set(0);
	ai_add_gold(p, q, gold.ptr(), have.ptr(), need.ptr(), true, true);
	if (have.get() < wanted) return false;
	if (!theirs || !ours) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_treaty, pact, 0);
	append(theirs, item_treaty, pact, 0);
	add_passage(p, q, theirs, ours);
	const int32_t lump = gold.get();
	const int32_t a_turn = lump / gold_turns + (lump % gold_turns > 0 ? 1 : 0);
	if (a_turn > 0) append(theirs, item_gold, gold_a_turn, a_turn);
	return true;
}

// An alliance with q against the third player third_player picks, into
// `third`; with lists to put it on, the alliance on both (and a right of
// passage).
bool ai_offer_alliance(Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one, gaddr<int32_t> third) {
	if (third_of_relation_2(player_at(q), p.id()) != -1) return false;
	const int32_t k = third_player(p, q, flag, one, [&](int32_t e) { return can_sign_alliance(p, q, e, false); }, [&](const Player& a, int32_t b, int32_t e) { return alliance_value(a, b, e); });
	if (k == -1) return false;
	if (!theirs || !ours || !third) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_alliance, k, 0);
	append(theirs, item_alliance, k, 0);
	add_passage(p, q, theirs, ours);
	civ3::deref(third) = k;
	return true;
}

// An embargo with q against a third player, likewise, without the passage.
bool ai_offer_embargo(Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one, gaddr<int32_t> third) {
	const int32_t k = third_player(p, q, flag, one, [&](int32_t e) { return can_sign_embargo(p, q, e, false); }, [&](const Player& a, int32_t b, int32_t e) { return embargo_value(a, b, e); });
	if (k == -1) return false;
	if (!theirs || !ours || !third) return true;
	empty(theirs);
	empty(ours);
	append(ours, item_embargo, k, 0);
	append(theirs, item_embargo, k, 0);
	civ3::deref(third) = k;
	return true;
}

// A greeting of `kind` from the AI `from` for a person (none for an AI).
void queue_ai_contact(Player p, int32_t from, int32_t kind) {
	if (human(player_id(from))) return;
	p.contact_waiting()[u32(from)] = 1;
	p.contact_kind()[u32(from)] = kind;
}

// A deal from the AI `from` for a person, where none waits from it yet: the
// diplomacy screen's message, argument and flags, and its offers copied from
// `ours` and `theirs` (none for null) into the lists kept for it.
void queue_ai_deal(Player p, int32_t message, int32_t arg, int32_t from, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList ours, TripleList theirs) {
	if (from < 0 || from >= int32_t{Player::count} || p.deal_waiting()[u32(from)]) return;
	p.deal_waiting()[u32(from)] = 1;
	p.deal_message()[u32(from)] = message;
	p.deal_arg()[u32(from)] = arg;
	p.deal_from()[u32(from)] = from;
	p.deal_no_audience()[u32(from)] = no_audience;
	p.deal_meeting()[u32(from)] = meeting;
	p.deal_their_proposal()[u32(from)] = their_proposal;
	const TripleList kept_ours = p.lists_1ed0()[u32(from)], kept_theirs = p.hotseat_offers()[u32(from)];
	empty(kept_ours);
	empty(kept_theirs);
	const auto copy = [&](const TripleList& from_list, const TripleList& to) {
		if (!from_list) return;
		for (civ3::TripleNode n = *from_list.head(); n; n = *n.next())
			append(to, n.item()[0], n.item()[1], n.item()[2]);
	};
	copy(ours, kept_ours);
	copy(theirs, kept_theirs);
}

// The greeting `from` keeps for it, where `from` is in the game: a meeting, a
// threat or a warning toward it, then none.
void ai_greet(Player p, int32_t from) {
	if (!p.contact_waiting()[u32(from)] || !player_in_game(player_id(from))) return;
	switch (int32_t{p.contact_kind()[u32(from)]}) {
	case greet_meeting: hold_meeting(player_at(from), p.id(), true); break;
	case greet_threat: threaten_intruder(player_at(from), p.id()); break;
	case greet_warning: warn_intruder(player_at(from), p.id()); break;
	default: break;
	}
	p.contact_waiting()[u32(from)] = 0;
	p.contact_kind()[u32(from)] = -1;
}

// The deal `from` keeps for it, where `from` is in the game: the diplomacy
// screen opened with it and its offers (none for empty lists), then the
// deal and its lists none.
void ai_propose(Player p, int32_t from) {
	if (!p.deal_waiting()[u32(from)] || !player_in_game(player_id(from))) return;
	const TripleList kept_theirs = p.hotseat_offers()[u32(from)], kept_ours = p.lists_1ed0()[u32(from)];
	const TripleList theirs = kept_theirs.head() ? kept_theirs : TripleList::none();
	const TripleList ours = kept_ours.head() ? kept_ours : TripleList::none();
	ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), p.deal_message()[u32(from)].get(), p.deal_arg()[u32(from)].get(), p.deal_from()[u32(from)].get(), p.deal_no_audience()[u32(from)].get(), p.deal_meeting()[u32(from)].get(), p.deal_their_proposal()[u32(from)].get(), ours, theirs);
	p.deal_waiting()[u32(from)] = 0;
	p.deal_message()[u32(from)] = -1;
	p.deal_arg()[u32(from)] = -1;
	p.deal_from()[u32(from)] = -1;
	p.deal_no_audience()[u32(from)] = 0;
	p.deal_meeting()[u32(from)] = 0;
	p.deal_their_proposal()[u32(from)] = 0;
	empty(kept_theirs);
	empty(kept_ours);
}

} // namespace civ3::players

