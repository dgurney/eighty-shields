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

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/diplomacy_form.h"

CIV3_RECOMPILED(player_ai_adjust_value);
CIV3_RECOMPILED(player_ai_add_gold);
CIV3_RECOMPILED(triple_list_prepend);

namespace {

using civ3::Field;
using civ3::Player;
using civ3::TripleList;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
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
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
int32_t player_id(const Cpu& c, int32_t q) { return Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size); }
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, int32_t who) {
	return {c.mem, global + u32(q) * player_size + u32(who) * uint32_t{sizeof(T)}};
}

// A list emptied as the original inlines it: each node deleted (its slot 0
// with 1), the next read first, then its head, tail and count cleared.
void empty(Cpu& c, const TripleList& l) {
	for (uint32_t node = l.head().get(); node;) {
		const uint32_t next = rc::rd32(c.mem, node + 0x10);
		civ3::call_virtual(c, node, 0, {1});
		node = next;
	}
	rc::wr32(c.mem, l.addr + 8, 0);
	rc::wr32(c.mem, l.addr + 0xc, 0);
	l.count() = 0;
}

void append(Cpu& c, const TripleList& l, int32_t kind, int32_t sub, int32_t amount) {
	civ3::direct<civ3::triple_list::append>(c, l, kind, sub, amount);
}
void prepend(Cpu& c, const TripleList& l, int32_t kind, int32_t sub, int32_t amount) {
	civ3::call_method(c, civ3_triple_list_prepend, l.addr, {u32(kind), u32(sub), u32(amount)});
}

// What the AI makes of the other's value of a deal (#334's
// player_ai_adjust_value), with the offer's two flags.
int32_t adjusted(Cpu& c, const Player& p, int32_t q, int32_t value, uint32_t flag, uint32_t one) {
	return static_cast<int32_t>(civ3::call_method(c, civ3_player_ai_adjust_value, p.addr, {u32(q), u32(value), flag, one}));
}

// The third player p is at war with whom q is not, in contact with q, for a
// deal `can` allows, whose value to p less the other's (adjusted) is the
// least above none; -1 for none.
template <class Can, class Value>
int32_t third_player(Cpu& c, const Player& p, int32_t q, uint32_t flag, uint32_t one, Can can, Value value) {
	int32_t best = no_value, third = -1;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p.id() || k == q || !in_game(c, player_id(c, k))) continue;
		if (!p.at_war()[u32(k)] || others<uint8_t>(c, civ3::globals::players_at_war, q, k)) continue;
		if (!(others<uint32_t>(c, civ3::globals::players_contact, q, k) & Player::has_contact)) continue;
		if (!can(k)) continue;
		const int32_t ours = value(p, q, k);
		const int32_t d = static_cast<int32_t>(u32(ours) - u32(adjusted(c, p, q, value(player_at(c, q), p.id(), k), flag, one)));
		if (d > 0 && d < best) {
			best = d;
			third = k;
		}
	}
	return third;
}

// A right of passage put first on both lists, where neither side's third
// player turns on it and p may sign one with q.
void add_passage(Cpu& c, const Player& p, int32_t q, const TripleList& theirs, const TripleList& ours) {
	if (civ3::direct<civ3::players::third_of_relation_3>(c, player_at(c, q), p.id()) != -1) return;
	if (!civ3::direct<civ3::players::can_sign_passage>(c, p, q, 0)) return;
	prepend(c, ours, item_treaty, passage, 0);
	prepend(c, theirs, item_treaty, passage, 0);
}

} // namespace

namespace civ3::players {

// A mutual protection pact with q, where no third player's regard turns on it
// and p may sign one: its value to p, made up with gold where the other's
// (adjusted) is more, not below it; the pact (and a right of passage) put on
// both lists, `theirs` taking the gold a turn. The original keeps the values
// and the gold in its own argument slots, which add_gold takes.
bool ai_offer_pact(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one) {
	const uint32_t have = c.esp + 0xc, need = c.esp + 0x10, gold = c.esp + 0x14;
	if (direct<third_of_relation_2>(c, player_at(c, q), p.id()) != -1) return false;
	if (!direct<can_sign_pact>(c, p, q, false)) return false;
	rc::wr32(c.mem, have, u32(direct<pact_value>(c, p, q)));
	const int32_t value = direct<pact_value>(c, player_at(c, q), p.id());
	const int32_t wanted = adjusted(c, p, q, value, flag, one);
	rc::wr32(c.mem, need, u32(wanted));
	rc::wr32(c.mem, gold, 0);
	call_method(c, civ3_player_ai_add_gold, p.addr, {u32(q), gold, have, need, 1, 1});
	if (static_cast<int32_t>(rc::rd32(c.mem, have)) < wanted) return false;
	if (!theirs.addr || !ours.addr) return true;
	empty(c, theirs);
	empty(c, ours);
	append(c, ours, item_treaty, pact, 0);
	append(c, theirs, item_treaty, pact, 0);
	add_passage(c, p, q, theirs, ours);
	const int32_t lump = static_cast<int32_t>(rc::rd32(c.mem, gold));
	const int32_t a_turn = lump / gold_turns + (lump % gold_turns > 0 ? 1 : 0);
	if (a_turn > 0) append(c, theirs, item_gold, gold_a_turn, a_turn);
	return true;
}

// An alliance with q against the third player third_player picks, into
// `third`; with lists to put it on, the alliance on both (and a right of
// passage).
bool ai_offer_alliance(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one,
                       gaddr<int32_t> third) {
	if (direct<third_of_relation_2>(c, player_at(c, q), p.id()) != -1) return false;
	const int32_t k = third_player(
	    c, p, q, flag, one, [&](int32_t e) { return direct<can_sign_alliance>(c, p, q, e, false); },
	    [&](const Player& a, int32_t b, int32_t e) { return direct<alliance_value>(c, a, b, e); });
	if (k == -1) return false;
	if (!theirs.addr || !ours.addr || !third.addr) return true;
	empty(c, theirs);
	empty(c, ours);
	append(c, ours, item_alliance, k, 0);
	append(c, theirs, item_alliance, k, 0);
	add_passage(c, p, q, theirs, ours);
	Field<int32_t>(c.mem, third.addr) = k;
	return true;
}

// An embargo with q against a third player, likewise, without the passage.
bool ai_offer_embargo(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one,
                      gaddr<int32_t> third) {
	const int32_t k = third_player(
	    c, p, q, flag, one, [&](int32_t e) { return direct<can_sign_embargo>(c, p, q, e, false); },
	    [&](const Player& a, int32_t b, int32_t e) { return direct<embargo_value>(c, a, b, e); });
	if (k == -1) return false;
	if (!theirs.addr || !ours.addr || !third.addr) return true;
	empty(c, theirs);
	empty(c, ours);
	append(c, ours, item_embargo, k, 0);
	append(c, theirs, item_embargo, k, 0);
	Field<int32_t>(c.mem, third.addr) = k;
	return true;
}

// A greeting of `kind` from the AI `from` for a person (none for an AI).
void queue_ai_contact(rc::Cpu& c, Player p, int32_t from, int32_t kind) {
	if (human(c, player_id(c, from))) return;
	p.contact_waiting()[u32(from)] = 1;
	p.contact_kind()[u32(from)] = kind;
}

// A deal from the AI `from` for a person, where none waits from it yet: the
// diplomacy screen's message, argument and flags, and its offers copied from
// `ours` and `theirs` (none for null) into the lists kept for it.
void queue_ai_deal(rc::Cpu& c, Player p, int32_t message, int32_t arg, int32_t from, uint8_t no_audience, uint8_t meeting,
                   uint8_t their_proposal, TripleList ours, TripleList theirs) {
	if (from < 0 || from >= int32_t{Player::count} || p.deal_waiting()[u32(from)]) return;
	p.deal_waiting()[u32(from)] = 1;
	p.deal_message()[u32(from)] = message;
	p.deal_arg()[u32(from)] = arg;
	p.deal_from()[u32(from)] = from;
	p.deal_no_audience()[u32(from)] = no_audience;
	p.deal_meeting()[u32(from)] = meeting;
	p.deal_their_proposal()[u32(from)] = their_proposal;
	const TripleList kept_ours = p.lists_1ed0()[u32(from)], kept_theirs = p.hotseat_offers()[u32(from)];
	empty(c, kept_ours);
	empty(c, kept_theirs);
	const auto copy = [&](const TripleList& from_list, const TripleList& to) {
		if (!from_list.addr) return;
		for (civ3::TripleNode n = *from_list.head(); n.addr; n = *n.next())
			append(c, to, n.item()[0], n.item()[1], n.item()[2]);
	};
	copy(ours, kept_ours);
	copy(theirs, kept_theirs);
}

// The greeting `from` keeps for it, where `from` is in the game: a meeting, a
// threat or a warning toward it, then none.
void ai_greet(rc::Cpu& c, Player p, int32_t from) {
	if (!p.contact_waiting()[u32(from)] || !in_game(c, player_id(c, from))) return;
	switch (int32_t{p.contact_kind()[u32(from)]}) {
	case greet_meeting: direct<hold_meeting>(c, player_at(c, from), p.id(), true); break;
	case greet_threat: direct<threaten_intruder>(c, player_at(c, from), p.id()); break;
	case greet_warning: direct<warn_intruder>(c, player_at(c, from), p.id()); break;
	default: break;
	}
	p.contact_waiting()[u32(from)] = 0;
	p.contact_kind()[u32(from)] = -1;
}

// The deal `from` keeps for it, where `from` is in the game: the diplomacy
// screen opened with it and its offers (none for empty lists), then the
// deal and its lists none.
void ai_propose(rc::Cpu& c, Player p, int32_t from) {
	if (!p.deal_waiting()[u32(from)] || !in_game(c, player_id(c, from))) return;
	const TripleList kept_theirs = p.hotseat_offers()[u32(from)], kept_ours = p.lists_1ed0()[u32(from)];
	const uint32_t theirs = kept_theirs.head().get() ? kept_theirs.addr : 0;
	const uint32_t ours = kept_ours.head().get() ? kept_ours.addr : 0;
	direct<ui::diplomacy_form_do_diplomacy>(c, DiplomacyForm(c, globals::diplomacy_form), p.deal_message()[u32(from)].get(),
	                                        p.deal_arg()[u32(from)].get(), p.deal_from()[u32(from)].get(),
	                                        p.deal_no_audience()[u32(from)].get(), p.deal_meeting()[u32(from)].get(),
	                                        p.deal_their_proposal()[u32(from)].get(), ours, theirs);
	p.deal_waiting()[u32(from)] = 0;
	p.deal_message()[u32(from)] = -1;
	p.deal_arg()[u32(from)] = -1;
	p.deal_from()[u32(from)] = -1;
	p.deal_no_audience()[u32(from)] = 0;
	p.deal_meeting()[u32(from)] = 0;
	p.deal_their_proposal()[u32(from)] = 0;
	empty(c, kept_theirs);
	empty(c, kept_ours);
}

} // namespace civ3::players

CIV3_ADAPTER(player_ai_offer_pact, civ3::players::ai_offer_pact);
CIV3_ADAPTER(player_ai_offer_alliance, civ3::players::ai_offer_alliance);
CIV3_ADAPTER(player_ai_offer_embargo, civ3::players::ai_offer_embargo);
CIV3_ADAPTER(player_queue_ai_contact, civ3::players::queue_ai_contact);
CIV3_ADAPTER(player_queue_ai_deal, civ3::players::queue_ai_deal);
CIV3_ADAPTER(player_ai_greet, civ3::players::ai_greet);
CIV3_ADAPTER(player_ai_propose, civ3::players::ai_propose);
