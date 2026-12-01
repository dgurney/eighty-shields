// Diplomatic deals, TripleList* management, resource trades, and hotseat offers.

#include "civ3/engine/snippets.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

#include <climits>

namespace {
namespace source_literals {

CIV3_STRING(str_lostgood, "LOSTGOOD");
CIV3_STRING(str_militaryalliance, "MILITARYALLIANCE");
CIV3_STRING(str_militaryallianceagainstus, "MILITARYALLIANCEAGAINSTUS");
CIV3_STRING(str_mutualprotectionpact, "MUTUALPROTECTIONPACT");
CIV3_STRING(str_tradeembargo, "TRADEEMBARGO");
CIV3_STRING(str_tradeembargoends, "TRADEEMBARGOENDS");

} // namespace source_literals
} // namespace

namespace {
using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// The kinds of a deal's items.
enum Kind : int32_t {
	item_treaty = 0, item_alliance = 1, item_embargo = 2, item_map = 3, item_communications = 4, item_resource = 5,
	item_luxury = 6, item_gold = 7, item_tech = 8, item_city = 9, item_unit = 10,
};
// A treaty's sub-kinds, and gold's.
constexpr int32_t peace = 0, pact = 1, passage = 2;
constexpr int32_t gold_a_turn = 0, gold_lump = 1;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact that no code sets.
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// Contact bits cleared by a right of passage (intruder flags).
constexpr uint32_t contact_intruders = 0x1c;
constexpr int32_t deal_turns = 20, header_kind = -1;
constexpr uint32_t mp_passage = 0x1c;
constexpr int32_t alliance_war = 0x22;
// Resource trade table layout: 3 bytes per player, 32 players per GOOD record.
constexpr uint32_t trade_by_player = 3, max_players = 32;

bool screen_sees(civ3::GameState& rules_state, int32_t q) {
	const int32_t s = civ3::game::the_interface().screen_player();
	return (civ3::player(rules_state, s)->embassy[q] && !civ3::player(rules_state, s)->at_war[q]) ||
	       civ3::player(rules_state, s)->spy[q];
}
TripleList* others_list(civ3::GameState& rules_state, int32_t q, int32_t who) {
	return &civ3::player(rules_state, q)->lists[who];
}
uint8_t*& trades_of(civ3::GameState& rules_state, int32_t q) { return civ3::player(rules_state, q)->unknown_1614; }
uint32_t trade_at(int32_t good, int32_t q) { return (static_cast<uint32_t>(good) * max_players + static_cast<uint32_t>(q)) * trade_by_player; }
void take_back_acceptance(civ3::GameState& rules_state, int32_t other) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	civ3::player(rules_state, screen)->hotseat_accepted[other] = 0;
	civ3::player(rules_state, other)->hotseat_accepted[screen] = 0;
}
// Its bytes of a resource's trade with q: [0] a trade with q (with itself,
// its own use), [1] that it is the one that receives it.
bool receives(Player* p, int32_t good, int32_t q) {
	auto&& trades = p->unknown_1614;
	const uint32_t at = trade_at(good, q);
	return trades[static_cast<int32_t>(at)] && trades[static_cast<int32_t>(at + 1)];
}

void text_param(uint32_t index, const char* text) {
	civ3::engine::text_param_string(index, text, -1, -1);
}
const char* formal_name(civ3::GameState& rules_state, Player* p) { return static_cast<const char*>(p->civ_formal_name(rules_state)); }
// The popup's text of `key`, in a network game with its flag, and its show.
void show_popup(civ3::game::Popup& popup, const char* key) {
	const uint32_t flag = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
	popup.text(key, -1, nullptr, flag);
	popup.show();
}
// idiv's: a divide error for none and for the one quotient that does not fit.
// The node after n, none after none.
TripleNode* next_of(TripleNode* n) { return n ? n->next : n; }

} // namespace

// An empty list (0x0051c800).
civ3::TripleList::TripleList() {
	head = nullptr;
	tail = nullptr;
	count = 0;
}
// Its destructor (0x00441c60): the base's vtable, and it emptied.
civ3::TripleList::~TripleList() { clear(); }

// Its nodes deleted through their vtables, and it emptied.
void civ3::TripleList::clear() {
	TripleList* l = this;
	for (TripleNode* n{l->head}; n;) {
		TripleNode* next{n->next};
		n->delete_with(1u);
		n = next;
	}
	l->head = nullptr;
	l->tail = nullptr;
	l->count = 0;
}

civ3::TripleNode::TripleNode(int32_t a, int32_t b, int32_t value) {
	item[0] = a;
	item[1] = b;
	item[2] = value;
	next = nullptr;
	prev = nullptr;
}

// A node of the item at its end. A failed allocation leaves no node, whose
// links the original writes even so.
void civ3::TripleList::append(int32_t a, int32_t b, int32_t item) {
	TripleList* l = this;
	void* const block = crt::operator_new(sizeof(TripleNode));
	TripleNode* n = block ? new (block) TripleNode(a, b, item) : nullptr;
	if (TripleNode* tail{l->tail}) {
		tail->next = n;
		n->prev = static_cast<TripleNode*>(l->tail);
		l->tail = n;
	} else {
		l->head = n;
		l->tail = n;
	}
	l->count += 1;
}

// A node of the item at its start. A failed allocation leaves no node,
// whose links the original writes even so.
void civ3::TripleList::prepend(int32_t a, int32_t b, int32_t item) {
	TripleList* l = this;
	void* const block = crt::operator_new(sizeof(TripleNode));
	TripleNode* n = block ? new (block) TripleNode(a, b, item) : nullptr;
	if (TripleNode* head{l->head}) {
		head->prev = n;
		n->next = static_cast<TripleNode*>(l->head);
		l->head = n;
	} else {
		l->tail = n;
		l->head = n;
	}
	l->count += 1;
}

int32_t civ3::TripleList::get_count() {
	TripleList* l = this;
	return l->count;
}

// A node taken out and deleted: the node after it, none for none.
TripleNode* civ3::TripleList::remove(TripleNode* n) {
	TripleList* l = this;
	if (!n) return n;
	TripleNode* prev = n->prev, *next = n->next;
	if (prev) {
		if (next) {
			prev->next = next;
			next->prev = prev;
		} else {
			prev->next = nullptr;
			l->tail = prev;
		}
	} else if (next) {
		next->prev = nullptr;
		l->head = next;
	} else {
		l->head = nullptr;
		l->tail = nullptr;
	}
	n->delete_with(1u);
	l->count -= 1;
	return next;
}

// Whether a deal with `other` that still runs (its end after the game's
// turn) holds an item of the kind and sub-kind. The items are read past a
// list's end at address 0, as the original reads them.
bool civ3::Player::deal_holds(civ3::GameState& rules_state, int32_t other, int32_t kind, int32_t sub) {
	Player* p = this;
	const int32_t turn = rules_state.game.turn;
	TripleNode* n{p->lists[other].head};
	while (n) {
		const int32_t items = n->item[1];
		if (n->item[2] > turn) {
			n = next_of(n);
			for (int32_t k = 0; k < items; ++k) {
				if (n->item[0] == kind && n->item[1] == sub) return true;
				n = next_of(n);
			}
		} else {
			n = next_of(n);
			for (int32_t k = 0; k < items; ++k) n = next_of(n);
		}
	}
	return false;
}

// Reveals to the player `to` the tiles it has explored, or of those only
// its territory's.
void civ3::Player::reveal_map(civ3::GameState& rules_state, int32_t to, bool territory) {
	Player* p = this;
	Map* m = &rules_state.scenario.map;
	for (int32_t i = 0; i < int32_t{m->tile_count}; ++i) {
		const int32_t half = m->width >> 1;
		const int32_t t = i & 0xFFFF;
		const int32_t y = civ3::checked_div(t, half, "Player::reveal_map");
		const int32_t x = (y & 1) + civ3::checked_rem(t, half, "Player::reveal_map") * 2;
		const auto tile = [&] {
			const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(m->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
			return m->tile(rules_state, index);
		};
		if (territory && int32_t{static_cast<uint8_t>(tile()->get_territory())} != p->id) continue;
		if (!(tile()->explored & civ3::bit(p->id))) continue;
		civ3::player(rules_state, to)->reveal_tile(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF));
	}
	civ3::game::the_interface().redraw_sight();
}

// Whether it may export the resource to `other`: none for -1; other must
// know its tech, and get it from no one yet; with `routed`, a trade route
// between their capitals (`route_war` passed on); it doesn't trade it with
// other yet; then yes with a spare copy, else (unless `spare_only`) with
// one of its own in use.
bool civ3::Player::can_export(civ3::GameState& rules_state, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	Player* p = this;
	if (good == -1) return false;
	biq::Resource* resource = &rules_state.scenario.resources[good];
	if (const int32_t t = resource->required_tech; t != -1) {
		if (t == rules_state.scenario.tech_count) return false;
		if (!(rules_state.game.per_tech_1[t] & civ3::bit(civ3::player(rules_state, other)->id))) return false;
	}
	if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, other)->id)) {
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
			auto&& trades = civ3::player(rules_state, other)->unknown_1614;
			const uint32_t at = trade_at(good, q);
			if (trades[static_cast<int32_t>(at)] && trades[static_cast<int32_t>(at + 1)]) return false;
		}
	}
	if (routed && !p->trade_route_to(rules_state, other, static_cast<uint8_t>(route_war) != 0))
		return false;
	auto&& own = p->unknown_1614;
	if (own[static_cast<int32_t>(trade_at(good, other))]) return false;
	if (p->spare_resources[good]) return true;
	if (spare_only) return false;
	return own[static_cast<int32_t>(trade_at(good, p->id))] != 0;
}

bool civ3::Player::uses_received_resource(int32_t good) {
	Player* p = this;
	return receives(p, good, p->id);
}

// Whether it gets the resource from a player in the game, while it is in the
// game itself.
bool civ3::Player::imports_resource(civ3::GameState& rules_state, int32_t good) {
	Player* p = this;
	if (good == -1 || !civ3::game::player_in_game(rules_state, p->id)) return false;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && receives(p, good, q)) return true;
	return false;
}

// The players in the game but itself that it gets the resource from, and
// those it trades it with and doesn't get it from (itself among them, for
// its own use of it).
int32_t civ3::Player::count_resource_spare(civ3::GameState& rules_state, int32_t good) {
	Player* p = this;
	if (good == -1 || !civ3::game::player_in_game(rules_state, p->id)) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p->id && civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && receives(p, good, q)) ++count;
	return count;
}

int32_t civ3::Player::count_resource_offers(civ3::GameState& rules_state, int32_t good) {
	Player* p = this;
	if (good == -1 || !civ3::game::player_in_game(rules_state, p->id)) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
		auto&& trades = p->unknown_1614;
		const uint32_t at = trade_at(good, q);
		if (trades[static_cast<int32_t>(at)] && !trades[static_cast<int32_t>(at + 1)]) ++count;
	}
	return count;
}

// Whether a trade route joins its capital to other's: both in the game and
// civilizations, each with a capital, in contact, not at war where
// `route_war` says so, with no embargo either way, and the trade network
// connecting the two capitals for either city's owner.
bool civ3::Player::trade_route_to(civ3::GameState& rules_state, int32_t other, bool route_war) {
	Player* p = this;
	if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, other)->id) || !civ3::game::player_in_game(rules_state, p->id)) return false;
	if (other == 0 || p->id == 0) return false;
	const int32_t mine = p->capital;
	const int32_t theirs = civ3::player(rules_state, other)->capital;
	if (mine == -1 || theirs == -1) return false;
	if (!(p->contact[other] & Player::has_contact)) return false;
	if (route_war && p->at_war[other]) return false;
	if (p->embargoes[other] || civ3::player(rules_state, other)->embargoes[p->id]) return false;
	civ3::IdList* cities = &rules_state.city_list;
	City* a = civ3::find_city(cities, mine), *b = civ3::find_city(cities, theirs);
	return rules_state.trade_net.connected(a, b, -1);
}

// Whether other may export the resource to it.
bool civ3::Player::can_import_from(civ3::GameState& rules_state, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	Player* p = this;
	return civ3::player(rules_state, other)->can_export(rules_state, p->id, good, spare_only, route_war, routed);
}

// The resource exported to `to`, where it may be: a spare copy, else its
// own use of it given up.
bool civ3::Player::record_export(civ3::GameState& rules_state, int32_t to, int32_t good) {
	Player* p = this;
	const int32_t id = p->id;
	if (good == -1) return false;
	if (!p->can_export(rules_state, to, good, false, 1, true)) return false;
	uint8_t& spare = p->spare_resources[good];
	if (spare) spare = static_cast<uint8_t>(spare - 1);
	else trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, id))] = 0;
	trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, to))] = 1;
	trades_of(rules_state, to)[static_cast<int32_t>(trade_at(good, id))] = 1;
	trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, to) + 1)] = 0;
	trades_of(rules_state, to)[static_cast<int32_t>(trade_at(good, id) + 1)] = 1;
	return true;
}

// Its export of the resource to `other` ended ("LOSTGOOD" to other on the
// screen): its copy back in its own use, or a spare one if it uses one.
bool civ3::Player::erase_export(civ3::GameState& rules_state, int32_t other, int32_t good) {
	Player* p = this;
	const int32_t id = p->id;
	if (good == -1) return false;
	if (!p->unknown_1614[static_cast<int32_t>(trade_at(good, other))]) return false;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	if (other == civ3::game::the_interface().screen_player() && !civ3::game::the_interface().in_diplomacy()) {
		biq::Resource* record = &rules_state.scenario.resources[good];
		text_param(0, record->name.ptr());
		show_popup(popup, ::source_literals::str_lostgood.ptr());
	}
	trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, other))] = 0;
	trades_of(rules_state, other)[static_cast<int32_t>(trade_at(good, id))] = 0;
	if (!trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, id))]) {
		trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, id))] = 1;
		trades_of(rules_state, id)[static_cast<int32_t>(trade_at(good, id) + 1)] = 1;
	} else {
		uint8_t& spare = p->spare_resources[good];
		spare = static_cast<uint8_t>(spare + 1);
	}
	return true;
}

// An item of a deal that it gets from `other`, applied: a treaty, an
// alliance or embargo with other against a third player (with the wars
// that the alliance brings), other's map revealed, contact with a third
// player, a resource exported to it, gold a turn or a lump, a tech, a city
// of either's, or other's unit spawned at its capital and despawned there.
// The screen's player hears of the pacts and alliances of those it sees,
// and of embargoes against it.
void civ3::Player::apply_deal_item(civ3::GameState& rules_state, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	Player* p = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const int32_t id = p->id;
	Player* them = civ3::player(rules_state, other);
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			p->make_peace(rules_state, other);
		} else if (sub == pact) {
			p->treaties[other] |= treaty_pact;
			if (id == civ3::game::the_interface().screen_player() || other == civ3::game::the_interface().screen_player()) return;
			const uint32_t theirs = them->treaties[id];
			if ((theirs & treaty_4) || (theirs & treaty_pact)) return;
			if (!screen_sees(rules_state, id) && !screen_sees(rules_state, other)) return;
			text_param(0, formal_name(rules_state, p));
			text_param(1, formal_name(rules_state, them));
			civ3::game::the_interface().notice(::source_literals::str_mutualprotectionpact.ptr(), civ3::game::NoticeAction::none);
		} else if (sub == passage) {
			p->treaties[other] |= treaty_passage;
			if (civ3::net::is_multiplayer() && ((rules_state.game.human_players & civ3::bit(id)) || (rules_state.game.human_players & civ3::bit(civ3::player(rules_state, other)->id)))) {
				the_mp_object().MpObject::send_diplomacy(id, other, mp_passage, 1);
			} else {
				p->contact[other] &= ~contact_intruders;
			}
			p->unknown_db0[other] = 0;
		}
		return;
	case item_alliance: {
		p->alliances[sub] |= civ3::bit(other);
		const int32_t s = civ3::game::the_interface().screen_player();
		if (id != s && other != s && !(civ3::player(rules_state, other)->alliances[sub] & civ3::bit(id)) &&
		    (screen_sees(rules_state, id) || screen_sees(rules_state, other))) {
			text_param(0, formal_name(rules_state, p));
			text_param(1, formal_name(rules_state, them));
			const char* key = ::source_literals::str_militaryallianceagainstus.ptr();
			if (sub != s) {
				text_param(2, formal_name(rules_state, civ3::player(rules_state, sub)));
				key = ::source_literals::str_militaryalliance.ptr();
			}
			civ3::game::the_interface().notice(key, civ3::game::NoticeAction::none);
		}
		if (p->at_war[sub])
			them->declare_war(rules_state, sub, id + alliance_war);
		else if (civ3::player(rules_state, other)->at_war[sub])
			p->declare_war(rules_state, sub, other + alliance_war);
		return;
	}
	case item_embargo:
		p->embargoes[sub] |= civ3::bit(other);
		if (civ3::game::the_interface().screen_player() != sub || (civ3::player(rules_state, other)->embargoes[sub] & civ3::bit(id))) return;
		if (p->at_war[sub] && civ3::player(rules_state, other)->at_war[sub]) return;
		text_param(0, formal_name(rules_state, p));
		text_param(1, formal_name(rules_state, them));
		show_popup(popup, ::source_literals::str_tradeembargo.ptr());
		return;
	case item_map:
		if (sub == 0 || sub == 1) them->reveal_map(rules_state, id, sub == 1);
		return;
	case item_communications:
		p->make_contact(rules_state, sub, false);
		return;
	case item_resource:
	case item_luxury:
		them->record_export(rules_state, id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) {
			civ3::player(rules_state, other)->unknown_e30[id] += amount;
		} else if (sub == gold_lump) {
			int32_t &key = civ3::player(rules_state, other)->gold_key, &rest = civ3::player(rules_state, other)->gold_rest;
			players::split_treasury(key, rest, rest + key - amount);
			players::split_treasury(p->gold_key, p->gold_rest, p->gold_rest + amount + p->gold_key);
		}
		return;
	case item_tech:
		if (p->research == sub) {
			p->tech_acquired_pending = 1;
			p->copy_tech_source(false, them->civ_noun(rules_state));
			p->tech_acquired_second_source[0] = 0;
			p->acquired_tech = sub;
		}
		p->unlock_technology(rules_state, sub, 0, 1, 1);
		return;
	case item_city: {
		City* town = find_city(&rules_state.city_list, sub);
		if (!town) return;
		const int32_t owner = town->owner;
		if (owner == id || owner == other) p->capture_city(rules_state, town, nullptr, false, false);
		return;
	}
	case item_unit: {
		Unit* u = find_unit(&rules_state.unit_list, sub);
		City* capital = find_city(&rules_state.city_list, p->capital);
		if (!u || !capital) return;
		p->spawn_unit(rules_state, u->type, int32_t{capital->x}, int32_t{capital->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, u->race);
		if (civ3::net::is_multiplayer()) the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
		else u->despawn(rules_state, 0, false, false, false, false, false, false);
		return;
	}
	default:
		return;
	}
}

// An item of a deal with `other` ended: peace ends in war where both are in
// the game; a treaty's, alliance's or embargo's bit cleared ("TRADEEMBARGOENDS"
// to the screen's player against whom it was, where other's still is and
// it is not at war with both); the resource's export ended; gold a turn no
// longer paid.
void civ3::Player::end_deal_item(civ3::GameState& rules_state, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	Player* p = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const int32_t id = p->id;
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			if (civ3::game::player_in_game(rules_state, id) && civ3::game::player_in_game(rules_state, civ3::player(rules_state, other)->id)) p->declare_war(rules_state, other, 0);
		} else if (sub == pact) {
			p->treaties[other] &= ~treaty_pact;
		} else if (sub == passage) {
			p->treaties[other] &= ~treaty_passage;
		}
		return;
	case item_alliance:
		p->alliances[sub] &= ~civ3::bit(other);
		return;
	case item_embargo:
		p->embargoes[sub] &= ~civ3::bit(other);
		if (civ3::game::the_interface().screen_player() != sub || !(civ3::player(rules_state, other)->embargoes[sub] & civ3::bit(id))) return;
		if (p->at_war[sub] && civ3::player(rules_state, other)->at_war[sub]) return;
		text_param(0, formal_name(rules_state, p));
		text_param(1, formal_name(rules_state, civ3::player(rules_state, other)));
		show_popup(popup, ::source_literals::str_tradeembargoends.ptr());
		return;
	case item_resource:
	case item_luxury:
		civ3::player(rules_state, other)->erase_export(rules_state, id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) civ3::player(rules_state, other)->unknown_e30[id] -= amount;
		return;
	default:
		return;
	}
}

// A deal with `other`: its lasting items (diplomacy::item_lasts) of `b`,
// what it gives, recorded in its list of deals with other after a header
// of the deal's count of items and end, made where `a` (what it gets) or b
// holds one; and each item of b applied to other.
void civ3::Player::apply_trade(civ3::GameState& rules_state, int32_t other, TripleList* a, TripleList* b) {
	Player* p = this;
	TripleList* deals = &p->lists[other];
	TripleNode* header = nullptr;
	const auto record_header = [&] {
		deals->append(header_kind, 0, rules_state.game.turn + deal_turns);
		header = static_cast<TripleNode*>(deals->tail);
	};
	for (TripleNode* n{a->head}; n; n = static_cast<TripleNode*>(n->next)) {
		if (diplomacy::item_lasts(n->item[0], n->item[1], 0)) {
			record_header();
			break;
		}
	}
	int32_t recorded = 0;
	for (TripleNode* n{b->head}; n; n = static_cast<TripleNode*>(n->next)) {
		const int32_t kind = n->item[0], sub = n->item[1], amount = n->item[2];
		if (diplomacy::item_lasts(kind, sub, 0)) {
			if (!header) record_header();
			deals->append(kind, sub, amount);
			++recorded;
		}
		civ3::player(rules_state, other)->apply_deal_item(rules_state, p->id, kind, sub, amount);
	}
	if (recorded > 0) header->item[1] = recorded;
}

// Breaks the first deal with `other` that holds an item of the kind and
// sub-kind, of those whose headers it and other both have in turn: war
// where the deal holds the peace; else, with `count_broken`, a broken deal
// that still ran counted in other's relations[id][1], both headers
// removed, other's items ended for it and its own for other, and removed.
// The items are read past a list's end at address 0, as the original reads
// them.
void civ3::Player::cancel_pact(civ3::GameState& rules_state, int32_t other, int32_t kind, int32_t sub, bool count_broken) {
	Player* p = this;
	const int32_t id = p->id;
	TripleList* theirs = others_list(rules_state, other, id), *mine = &p->lists[other];
	TripleNode* t{theirs->head};
	TripleNode* m{mine->head};
	if (!t) return;
	while (m) {
		const int32_t mine_items = m->item[1], their_items = t->item[1];
		bool found = false, has_peace = false;
		TripleNode* n = m;
		for (int32_t k = 0; k < mine_items; ++k) {
			n = next_of(n);
			if (n->item[0] == kind && n->item[1] == sub) found = true;
			if (n->item[0] == item_treaty && n->item[1] == peace) has_peace = true;
		}
		if (!found) {
			// Past the header and its items: none for a count whose
			// successor is not above 0.
			for (int32_t k = their_items + 1; k > 0; --k) t = next_of(t);
			for (int32_t k = mine_items + 1; k > 0; --k) m = next_of(m);
		} else if (has_peace) {
			p->declare_war(rules_state, other, 0);
			return;
		} else {
			if (count_broken && mine_items > 0 && m->item[2] > rules_state.game.turn)
				civ3::player(rules_state, other)->relations[id][Player::deals_broken] += 1;
			t = theirs->remove(t);
			m = mine->remove(m);
			for (int32_t k = 0; k < their_items; ++k) {
				p->end_deal_item(rules_state, other, t->item[0], t->item[1], t->item[2]);
				t = theirs->remove(t);
			}
			int32_t k = mine_items;
			do {
				civ3::player(rules_state, other)->end_deal_item(rules_state, id, m->item[0], m->item[1], m->item[2]);
				m = mine->remove(m);
			} while (--k != 0);
		}
		if (!t) return;
	}
}

void civ3::Player::toggle_hotseat_accepted(int32_t other) {
	Player* p = this;
	p->hotseat_accepted[other] = p->hotseat_accepted[other] == 0;
}

uint8_t civ3::Player::is_hotseat_accepted(int32_t other) {
	Player* p = this;
	return p->hotseat_accepted[other];
}

TripleList* civ3::Player::hotseat_offers_to(int32_t other) {
	Player* p = this;
	return &p->hotseat_offers[other];
}

void civ3::Player::hotseat_offer_first(civ3::GameState& rules_state, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	Player* p = this;
	p->hotseat_offers[other].prepend(kind, id, amount);
	take_back_acceptance(rules_state, other);
}

void civ3::Player::hotseat_offer(civ3::GameState& rules_state, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	Player* p = this;
	p->hotseat_offers[other].append(kind, id, amount);
	take_back_acceptance(rules_state, other);
}

void civ3::Player::hotseat_withdraw(civ3::GameState& rules_state, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	Player* p = this;
	TripleList* offers = &p->hotseat_offers[other];
	for (TripleNode* node = offers->head; node; node = node->next) {
		if (node->item[2] != amount || node->item[0] != kind || node->item[1] != id) continue;
		triple_list::unlink(offers, node);
		node->delete_with(1u);
		offers->count -= 1;
		break;
	}
	take_back_acceptance(rules_state, other);
}

TripleNode* civ3::Player::first_deal_node(int32_t other) {
	Player* p = this;
	return p->lists[other].head;
}

TripleNode* civ3::Player::next_deal_node(int32_t, TripleNode* node) {
	return node ? node->next : nullptr;
}

TripleNode* civ3::Player::remove_deal_node(int32_t other, TripleNode* node) {
	Player* p = this;
	if (!node) return node;
	TripleList* deals = &p->lists[other];
	TripleNode* next = node->next;
	triple_list::unlink(deals, node);
	node->delete_with(1u);
	deals->count -= 1;
	return next;
}

