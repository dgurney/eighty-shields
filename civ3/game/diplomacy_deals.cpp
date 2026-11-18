// The deals between players (civ3/include/civ3/game/player.h): the lists of
// three-dword items that hold them, a deal's record and the items it applies,
// ends and breaks, a map revealed, and the resources exported to another
// player and lost.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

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
#include "civ3/override.h"
#include "civ3/ui/popup.h"

#include <climits>

CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(main_gui_show_notice);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_RECOMPILED(mp_send_diplomacy);
CIV3_RECOMPILED(mp_despawn);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Popup;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t list_size = sizeof(TripleList::Layout);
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
// The contact's bits that a right of passage clears: those of intruders
// (player_turn.cpp's contact_new, contact_present and contact_threat).
constexpr uint32_t contact_intruders = 0x1c;
// A deal's record lasts 20 turns; its header's kind.
constexpr int32_t deal_turns = 20, header_kind = -1;
// The network's message of a right of passage [guess: its kind].
constexpr uint32_t mp_passage = 0x1c;
// The reason of a war that an alliance brings: the ally's id plus this.
constexpr int32_t alliance_war = 0x22;
// A resource trade's bytes: 3 by player, 32 players by GOOD record; the
// first is a trade with the player (or the player's own use of its own),
// the second set where it is the one that receives it.
constexpr uint32_t trade_by_player = 3, players = 32;
// A GOOD record's bytes and the TECH it needs.
constexpr uint32_t good_size = 0x5c, good_tech = 0x4c;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
// Another player's field of `who`, at the players_ global of its field.
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, int32_t who) {
	return {c.mem, global + u32(q) * player_size + u32(who) * uint32_t{sizeof(T)}};
}
int32_t player_id(const Cpu& c, int32_t q) { return Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size); }
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
// What the screen's player may see of q's: an embassy with q while at
// peace with it, or a spy, at the players_ globals of its own.
bool screen_sees(const Cpu& c, int32_t q) {
	const int32_t s = screen_player(c);
	return (others<uint8_t>(c, civ3::globals::players_embassy, s, q) && !others<uint8_t>(c, civ3::globals::players_at_war, s, q)) ||
	       others<uint8_t>(c, civ3::globals::players_spy, s, q);
}
// A player's lists of deals with q, at the players_ global of its own.
TripleList others_list(const Cpu& c, int32_t q, int32_t who) {
	return {c.mem, civ3::globals::players_lists + u32(q) * player_size + u32(who) * list_size};
}
// A player's bytes of resource trades, at the players_ global of the pointer.
uint32_t trades_of(const Cpu& c, int32_t q) { return Field<uint32_t>(c.mem, civ3::globals::players_unknown_1614 + u32(q) * player_size); }
uint32_t trade_at(int32_t good, int32_t q) { return (u32(good) * players + u32(q)) * trade_by_player; }
// Its bytes of a resource's trade with q: [0] a trade with q (with itself,
// its own use), [1] that it is the one that receives it.
bool receives(const Cpu& c, const Player& p, int32_t good, int32_t q) {
	const uint32_t at = p.unknown_1614().get() + trade_at(good, q);
	return rc::rd8(c.mem, at) && rc::rd8(c.mem, at + 1);
}


void text_param(Cpu& c, uint32_t index, uint32_t text) { civ3::call(c, civ3_text_param_string, {index, text, none, none}); }
uint32_t formal_name(Cpu& c, const Player& p) { return civ3::call_method(c, civ3_player_civ_formal_name, p.addr, {none, none}); }
// The popup's text of `key`, in a network game with its flag, and its show.
void show_popup(Cpu& c, uint32_t popup, uint32_t key) {
	const uint32_t flag = multiplayer(c) ? Popup::not_now : 0u;
	civ3::call_virtual(c, popup, Popup::text_slot, {civ3::globals::script_path, key, none, 0, flag, 0});
	civ3::call_method(c, civ3_popup_show, popup, {0, 0});
}
// The original's strcpy: the string's bytes and its NUL.
void copy_string(Cpu& c, uint32_t to, uint32_t from) {
	uint32_t n = 0;
	while (rc::rd8(c.mem, from + n)) ++n;
	for (uint32_t i = 0; i <= n; ++i) rc::wr8(c.mem, to + i, rc::rd8(c.mem, from + i));
}
// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}
// The node after n, none after none.
TripleNode next_of(const TripleNode& n) { return n ? TripleNode{n.mem, n.next().get()} : n; }

} // namespace

namespace civ3::triple_list {

// An empty list, which it gives back.
TripleList construct(Cpu&, TripleList l) {
	l.vtable() = globals::triple_list_vtable;
	l.head() = nullptr;
	l.tail() = nullptr;
	l.count() = 0;
	return l;
}

// Its nodes deleted through their vtables, and it emptied.
void clear(Cpu& c, TripleList l) {
	for (TripleNode n{c.mem, l.head().get()}; n;) {
		const TripleNode next{c.mem, n.next().get()};
		call_virtual(c, n.addr, 0, {1});
		n = next;
	}
	l.head() = nullptr;
	l.tail() = nullptr;
	l.count() = 0;
}

// Its destructor: the base's vtable, and it emptied.
void destruct(Cpu& c, TripleList l) {
	l.vtable() = globals::triple_list_vtable;
	clear(c, l);
}

// A node of the item, which it gives back.
TripleNode construct_node(Cpu&, TripleNode n, int32_t a, int32_t b, int32_t item) {
	n.vtable() = globals::triple_node_vtable;
	n.item()[0] = a;
	n.item()[1] = b;
	n.item()[2] = item;
	n.next() = nullptr;
	n.prev() = nullptr;
	return n;
}

// A node of the item at its end. A failed allocation leaves no node, whose
// links the original writes even so.
void append(Cpu& c, TripleList l, int32_t a, int32_t b, int32_t item) {
	TripleNode n{c.mem, direct<crt::operator_new>(c, sizeof(TripleNode::Layout)).addr};
	if (n) construct_node(c, n, a, b, item);
	if (const TripleNode tail{c.mem, l.tail().get()}) {
		tail.next() = n;
		n.prev() = TripleNode{c.mem, l.tail().get()};
		l.tail() = n;
	} else {
		l.head() = n;
		l.tail() = n;
	}
	l.count() += 1;
}

// A node of the item at its start. A failed allocation leaves no node,
// whose links the original writes even so.
void prepend(Cpu& c, TripleList l, int32_t a, int32_t b, int32_t item) {
	TripleNode n{c.mem, direct<crt::operator_new>(c, sizeof(TripleNode::Layout)).addr};
	if (n) construct_node(c, n, a, b, item);
	if (const TripleNode head{c.mem, l.head().get()}) {
		head.prev() = n;
		n.next() = TripleNode{c.mem, l.head().get()};
		l.head() = n;
	} else {
		l.tail() = n;
		l.head() = n;
	}
	l.count() += 1;
}

int32_t count(Cpu&, TripleList l) { return l.count(); }

// A node taken out and deleted: the node after it, none for none.
TripleNode remove(Cpu& c, TripleList l, TripleNode n) {
	if (!n) return n;
	const TripleNode prev{c.mem, n.prev().get()}, next{c.mem, n.next().get()};
	if (prev) {
		if (next) {
			prev.next() = next;
			next.prev() = prev;
		} else {
			prev.next() = nullptr;
			l.tail() = prev;
		}
	} else if (next) {
		next.prev() = nullptr;
		l.head() = next;
	} else {
		l.head() = nullptr;
		l.tail() = nullptr;
	}
	call_virtual(c, n.addr, 0, {1});
	l.count() -= 1;
	return next;
}

} // namespace civ3::triple_list

namespace civ3::players {

// Whether a deal with `other` that still runs (its end after the game's
// turn) holds an item of the kind and sub-kind. The items are read past a
// list's end at address 0, as the original reads them.
bool deal_holds(Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub) {
	const int32_t turn = the_game(c).turn();
	TripleNode n{c.mem, p.lists()[u32(other)].head().get()};
	while (n) {
		const int32_t items = n.item()[1];
		if (n.item()[2] > turn) {
			n = next_of(n);
			for (int32_t k = 0; k < items; ++k) {
				if (n.item()[0] == kind && n.item()[1] == sub) return true;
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
void reveal_map(Cpu& c, Player p, int32_t to, bool territory) {
	const Map m = the_map(c);
	for (int32_t i = 0; i < int32_t{m.tile_count()}; ++i) {
		const int32_t half = m.width() >> 1;
		const int32_t t = i & 0xFFFF;
		const int32_t y = quotient(c, t, half, "player_reveal_map");
		const int32_t x = (y & 1) + remainder(c, t, half, "player_reveal_map") * 2;
		const auto tile = [&] {
			const int32_t index = static_cast<int32_t>((u32(m.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
			return direct<map::tile>(c, m, index);
		};
		if (territory && int32_t{static_cast<uint8_t>(call_virtual(c, tile().addr, Tile::get_territory))} != p.id()) continue;
		if (!(tile().explored() & bit(p.id()))) continue;
		direct<reveal_tile>(c, player_at(c, to), static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF));
	}
	Field<uint8_t>(c.mem, globals::sight_redraw) = 1;
}

// Whether it may export the resource to `other`: none for -1; other must
// know its tech, and get it from no one yet; with `routed`, a trade route
// between their capitals (`route_war` passed on); it doesn't trade it with
// other yet; then yes with a spare copy, else (unless `spare_only`) with
// one of its own in use.
bool can_export(Cpu& c, Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	if (good == -1) return false;
	const uint32_t record = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(good) * good_size;
	if (const int32_t t = Field<int32_t>(c.mem, record + good_tech); t != -1) {
		if (t == Field<int32_t>(c.mem, globals::scenario_tech_count)) return false;
		if (!(the_game(c).per_tech_1()[u32(t)] & bit(player_id(c, other)))) return false;
	}
	if (in_game(c, player_id(c, other))) {
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!in_game(c, player_at(c, q).id())) continue;
			const uint32_t at = player_at(c, other).unknown_1614().get() + trade_at(good, q);
			if (rc::rd8(c.mem, at) && rc::rd8(c.mem, at + 1)) return false;
		}
	}
	if (routed && !direct<trade_route_to>(c, p, other, static_cast<uint8_t>(route_war) != 0))
		return false;
	const uint32_t own = p.unknown_1614().get();
	if (rc::rd8(c.mem, own + trade_at(good, other))) return false;
	if (p.spare_resources()[u32(good)]) return true;
	if (spare_only) return false;
	return rc::rd8(c.mem, own + trade_at(good, p.id())) != 0;
}

bool uses_received_resource(Cpu& c, Player p, int32_t good) { return receives(c, p, good, p.id()); }

// Whether it gets the resource from a player in the game, while it is in the
// game itself.
bool imports_resource(Cpu& c, Player p, int32_t good) {
	if (good == -1 || !in_game(c, p.id())) return false;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, player_id(c, q)) && receives(c, p, good, q)) return true;
	return false;
}

// The players in the game but itself that it gets the resource from, and
// those it trades it with and doesn't get it from (itself among them, for
// its own use of it).
int32_t count_resource_spare(Cpu& c, Player p, int32_t good) {
	if (good == -1 || !in_game(c, p.id())) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && in_game(c, player_id(c, q)) && receives(c, p, good, q)) ++count;
	return count;
}

int32_t count_resource_offers(Cpu& c, Player p, int32_t good) {
	if (good == -1 || !in_game(c, p.id())) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, player_id(c, q))) continue;
		const uint32_t at = p.unknown_1614().get() + trade_at(good, q);
		if (rc::rd8(c.mem, at) && !rc::rd8(c.mem, at + 1)) ++count;
	}
	return count;
}

// Whether a trade route joins its capital to other's: both in the game and
// civilizations, each with a capital, in contact, not at war where
// `route_war` says so, with no embargo either way, and the trade network
// connecting the two capitals for either city's owner.
bool trade_route_to(Cpu& c, Player p, int32_t other, bool route_war) {
	if (!in_game(c, player_id(c, other)) || !in_game(c, p.id())) return false;
	if (other == 0 || p.id() == 0) return false;
	const int32_t mine = p.capital();
	const int32_t theirs = Field<int32_t>(c.mem, civ3::globals::players_capital + u32(other) * player_size);
	if (mine == -1 || theirs == -1) return false;
	if (!(p.contact()[u32(other)] & Player::has_contact)) return false;
	if (route_war && p.at_war()[u32(other)]) return false;
	if (p.embargoes()[u32(other)] || others<uint32_t>(c, civ3::globals::players_embargoes, other, p.id())) return false;
	const civ3::IdList cities = civ3::the_city_list(c);
	const City a = civ3::find_city(cities, mine), b = civ3::find_city(cities, theirs);
	return direct<civ3::trade_net::connected>(c, civ3::TradeNet(c.mem, civ3::globals::trade_net), a, b, -1);
}

// Whether other may export the resource to it.
bool can_import_from(Cpu& c, Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	return direct<can_export>(c, player_at(c, other), p.id(), good, spare_only, route_war, routed);
}

// The resource exported to `to`, where it may be: a spare copy, else its
// own use of it given up.
bool record_export(Cpu& c, Player p, int32_t to, int32_t good) {
	const int32_t id = p.id();
	if (good == -1) return false;
	if (!direct<can_export>(c, p, to, good, false, 1, true)) return false;
	Field<uint8_t> spare = p.spare_resources()[u32(good)];
	if (spare) spare = static_cast<uint8_t>(spare - 1);
	else rc::wr8(c.mem, trades_of(c, id) + trade_at(good, id), 0);
	rc::wr8(c.mem, trades_of(c, id) + trade_at(good, to), 1);
	rc::wr8(c.mem, trades_of(c, to) + trade_at(good, id), 1);
	rc::wr8(c.mem, trades_of(c, id) + trade_at(good, to) + 1, 0);
	rc::wr8(c.mem, trades_of(c, to) + trade_at(good, id) + 1, 1);
	return true;
}

// Its export of the resource to `other` ended ("LOSTGOOD" to other on the
// screen): its copy back in its own use, or a spare one if it uses one.
bool erase_export(Cpu& c, Player p, int32_t other, int32_t good) {
	const int32_t id = p.id();
	if (good == -1) return false;
	if (!rc::rd8(c.mem, p.unknown_1614().get() + trade_at(good, other))) return false;
	const uint32_t popup = call(c, civ3_get_popup_form);
	if (other == screen_player(c) && !Field<uint8_t>(c.mem, globals::diplomacy_form_is_open)) {
		const uint32_t record = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(good) * good_size;
		text_param(c, 0, biq::Resource{c.mem, record}.name().addr);
		show_popup(c, popup, globals::str_lostgood);
	}
	rc::wr8(c.mem, trades_of(c, id) + trade_at(good, other), 0);
	rc::wr8(c.mem, trades_of(c, other) + trade_at(good, id), 0);
	if (!rc::rd8(c.mem, trades_of(c, id) + trade_at(good, id))) {
		rc::wr8(c.mem, trades_of(c, id) + trade_at(good, id), 1);
		rc::wr8(c.mem, trades_of(c, id) + trade_at(good, id) + 1, 1);
	} else {
		Field<uint8_t> spare = p.spare_resources()[u32(good)];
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
void apply_deal_item(Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	const int32_t id = p.id();
	const Player them = player_at(c, other);
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			direct<make_peace>(c, p, other);
		} else if (sub == pact) {
			p.treaties()[u32(other)] |= treaty_pact;
			if (id == screen_player(c) || other == screen_player(c)) return;
			const uint32_t theirs = them.treaties()[u32(id)];
			if ((theirs & treaty_4) || (theirs & treaty_pact)) return;
			if (!screen_sees(c, id) && !screen_sees(c, other)) return;
			text_param(c, 0, formal_name(c, p));
			text_param(c, 1, formal_name(c, them));
			call_method(c, civ3_main_gui_show_notice, globals::main_gui, {globals::str_mutualprotectionpact, 0});
		} else if (sub == passage) {
			p.treaties()[u32(other)] |= treaty_passage;
			if (multiplayer(c) && ((the_game(c).human_players() & bit(id)) || (the_game(c).human_players() & bit(player_id(c, other))))) {
				call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(id), u32(other), mp_passage, 1});
			} else {
				p.contact()[u32(other)] &= ~contact_intruders;
			}
			p.unknown_db0()[u32(other)] = 0;
		}
		return;
	case item_alliance: {
		p.alliances()[u32(sub)] |= bit(other);
		const int32_t s = screen_player(c);
		if (id != s && other != s && !(others<uint32_t>(c, globals::players_alliances, other, sub) & bit(id)) &&
		    (screen_sees(c, id) || screen_sees(c, other))) {
			text_param(c, 0, formal_name(c, p));
			text_param(c, 1, formal_name(c, them));
			uint32_t key = globals::str_militaryallianceagainstus;
			if (sub != s) {
				text_param(c, 2, formal_name(c, player_at(c, sub)));
				key = globals::str_militaryalliance;
			}
			call_method(c, civ3_main_gui_show_notice, globals::main_gui, {key, 0});
		}
		if (p.at_war()[u32(sub)])
			direct<declare_war>(c, them, sub, plus(id, alliance_war));
		else if (others<uint8_t>(c, globals::players_at_war, other, sub))
			direct<declare_war>(c, p, sub, plus(other, alliance_war));
		return;
	}
	case item_embargo:
		p.embargoes()[u32(sub)] |= bit(other);
		if (screen_player(c) != sub || (others<uint32_t>(c, globals::players_embargoes, other, sub) & bit(id))) return;
		if (p.at_war()[u32(sub)] && others<uint8_t>(c, globals::players_at_war, other, sub)) return;
		text_param(c, 0, formal_name(c, p));
		text_param(c, 1, formal_name(c, them));
		show_popup(c, popup, globals::str_tradeembargo);
		return;
	case item_map:
		if (sub == 0 || sub == 1) direct<reveal_map>(c, them, id, sub == 1);
		return;
	case item_communications:
		direct<make_contact>(c, p, sub, false);
		return;
	case item_resource:
	case item_luxury:
		direct<record_export>(c, them, id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) {
			others<int32_t>(c, globals::players_unknown_e30, other, id) += amount;
		} else if (sub == gold_lump) {
			const Field<int32_t> key = others<int32_t>(c, globals::players_gold_key, other, 0),
			                     rest = others<int32_t>(c, globals::players_gold_rest, other, 0);
			split_treasury(c, 0, key, rest, minus(plus(rest, key), amount));
			split_treasury(c, 0, p.gold_key(), p.gold_rest(), plus(plus(p.gold_rest(), amount), p.gold_key()));
		}
		return;
	case item_tech:
		if (p.research() == sub) {
			p.unknown_ac() = 1;
			copy_string(c, p.unknown_ad().addr, call_method(c, civ3_player_civ_noun, them.addr));
			p.unknown_ad().bytes()[0x20] = 0;
			p.unknown_f0() = sub;
		}
		direct<unlock_technology>(c, p, sub, 0, 1, 1);
		return;
	case item_city: {
		const City town = find_city(the_city_list(c), sub);
		if (!town) return;
		const int32_t owner = town.owner();
		if (owner == id || owner == other) direct<capture_city>(c, p, town, Unit{c, 0}, false, false);
		return;
	}
	case item_unit: {
		const Unit u = find_unit(the_unit_list(c), sub);
		const City capital = find_city(the_city_list(c), p.capital());
		if (!u || !capital) return;
		call_method(c, civ3_player_spawn_unit, p.addr,
		            {u32(u.type()), u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), none, none, 0, 0, u32(u.race())});
		if (multiplayer(c)) call_method(c, civ3_mp_despawn, globals::mp_object, {u32(u.id()), 0, 0, 0, 0, 0});
		else direct<units::despawn>(c, u, 0, false, false, false, false, false, false);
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
void end_deal_item(Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	const int32_t id = p.id();
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			if (in_game(c, id) && in_game(c, player_id(c, other))) direct<declare_war>(c, p, other, 0);
		} else if (sub == pact) {
			p.treaties()[u32(other)] &= ~treaty_pact;
		} else if (sub == passage) {
			p.treaties()[u32(other)] &= ~treaty_passage;
		}
		return;
	case item_alliance:
		p.alliances()[u32(sub)] &= ~bit(other);
		return;
	case item_embargo:
		p.embargoes()[u32(sub)] &= ~bit(other);
		if (screen_player(c) != sub || !(others<uint32_t>(c, globals::players_embargoes, other, sub) & bit(id))) return;
		if (p.at_war()[u32(sub)] && others<uint8_t>(c, globals::players_at_war, other, sub)) return;
		text_param(c, 0, formal_name(c, p));
		text_param(c, 1, formal_name(c, player_at(c, other)));
		show_popup(c, popup, globals::str_tradeembargoends);
		return;
	case item_resource:
	case item_luxury:
		direct<erase_export>(c, player_at(c, other), id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) others<int32_t>(c, globals::players_unknown_e30, other, id) -= amount;
		return;
	default:
		return;
	}
}

// A deal with `other`: its lasting items (diplomacy::item_lasts) of `b`,
// what it gives, recorded in its list of deals with other after a header
// of the deal's count of items and end, made where `a` (what it gets) or b
// holds one; and each item of b applied to other.
void apply_trade(Cpu& c, Player p, int32_t other, TripleList a, TripleList b) {
	const TripleList deals = p.lists()[u32(other)];
	TripleNode header{c.mem, 0};
	const auto record_header = [&] {
		direct<triple_list::append>(c, deals, header_kind, 0, plus(the_game(c).turn(), deal_turns));
		header = TripleNode{c.mem, deals.tail().get()};
	};
	for (TripleNode n{c.mem, a.head().get()}; n; n = TripleNode{c.mem, n.next().get()}) {
		if (diplomacy::item_lasts(c, n.item()[0], n.item()[1], 0)) {
			record_header();
			break;
		}
	}
	int32_t recorded = 0;
	for (TripleNode n{c.mem, b.head().get()}; n; n = TripleNode{c.mem, n.next().get()}) {
		const int32_t kind = n.item()[0], sub = n.item()[1], amount = n.item()[2];
		if (diplomacy::item_lasts(c, kind, sub, 0)) {
			if (!header) record_header();
			direct<triple_list::append>(c, deals, kind, sub, amount);
			++recorded;
		}
		direct<apply_deal_item>(c, player_at(c, other), p.id(), kind, sub, amount);
	}
	if (recorded > 0) header.item()[1] = recorded;
}

// Breaks the first deal with `other` that holds an item of the kind and
// sub-kind, of those whose headers it and other both have in turn: war
// where the deal holds the peace; else, with `count_broken`, a broken deal
// that still ran counted in other's relations[id][1], both headers
// removed, other's items ended for it and its own for other, and removed.
// The items are read past a list's end at address 0, as the original reads
// them.
void cancel_pact(Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, bool count_broken) {
	const int32_t id = p.id();
	const TripleList theirs = others_list(c, other, id), mine = p.lists()[u32(other)];
	TripleNode t{c.mem, theirs.head().get()};
	TripleNode m{c.mem, mine.head().get()};
	if (!t) return;
	while (m) {
		const int32_t mine_items = m.item()[1], their_items = t.item()[1];
		bool found = false, has_peace = false;
		TripleNode n = m;
		for (int32_t k = 0; k < mine_items; ++k) {
			n = next_of(n);
			if (n.item()[0] == kind && n.item()[1] == sub) found = true;
			if (n.item()[0] == item_treaty && n.item()[1] == peace) has_peace = true;
		}
		if (!found) {
			// Past the header and its items: none for a count whose
			// successor is not above 0.
			for (int32_t k = plus(their_items, 1); k > 0; --k) t = next_of(t);
			for (int32_t k = plus(mine_items, 1); k > 0; --k) m = next_of(m);
		} else if (has_peace) {
			direct<declare_war>(c, p, other, 0);
			return;
		} else {
			if (count_broken && mine_items > 0 && m.item()[2] > the_game(c).turn())
				others<int32_t>(c, (globals::players_relations + 4 * 1), other, id * 19) += 1;
			t = direct<triple_list::remove>(c, theirs, t);
			m = direct<triple_list::remove>(c, mine, m);
			for (int32_t k = 0; k < their_items; ++k) {
				direct<end_deal_item>(c, p, other, t.item()[0], t.item()[1], t.item()[2]);
				t = direct<triple_list::remove>(c, theirs, t);
			}
			int32_t k = mine_items;
			do {
				direct<end_deal_item>(c, player_at(c, other), id, m.item()[0], m.item()[1], m.item()[2]);
				m = direct<triple_list::remove>(c, mine, m);
			} while (--k != 0);
		}
		if (!t) return;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_uses_received_resource, civ3::players::uses_received_resource);
CIV3_ADAPTER(player_imports_resource, civ3::players::imports_resource);
CIV3_ADAPTER(player_count_resource_spare, civ3::players::count_resource_spare);
CIV3_ADAPTER(player_count_resource_offers, civ3::players::count_resource_offers);
CIV3_ADAPTER(player_trade_route_to, civ3::players::trade_route_to);
CIV3_ADAPTER(player_can_import_from, civ3::players::can_import_from);
CIV3_ADAPTER(triple_list_construct, civ3::triple_list::construct);
CIV3_ADAPTER(triple_list_destruct, civ3::triple_list::destruct);
CIV3_ADAPTER(triple_list_clear, civ3::triple_list::clear);
CIV3_ADAPTER(triple_node_construct, civ3::triple_list::construct_node);
CIV3_ADAPTER(triple_list_append, civ3::triple_list::append);
CIV3_ADAPTER(triple_list_prepend, civ3::triple_list::prepend);
CIV3_ADAPTER(triple_list_count, civ3::triple_list::count);
CIV3_ADAPTER(triple_list_remove, civ3::triple_list::remove);
CIV3_ADAPTER(player_deal_holds, civ3::players::deal_holds);
CIV3_ADAPTER(player_reveal_map, civ3::players::reveal_map);
CIV3_ADAPTER(player_can_export, civ3::players::can_export);
CIV3_ADAPTER(player_record_export, civ3::players::record_export);
CIV3_ADAPTER(player_erase_export, civ3::players::erase_export);
CIV3_ADAPTER(player_apply_deal_item, civ3::players::apply_deal_item);
CIV3_ADAPTER(player_end_deal_item, civ3::players::end_deal_item);
CIV3_ADAPTER(player_apply_trade, civ3::players::apply_trade);
CIV3_ADAPTER(player_cancel_pact, civ3::players::cancel_pact);
