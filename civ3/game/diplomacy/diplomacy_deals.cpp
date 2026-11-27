// Diplomatic deals, TripleList management, resource trades, and hotseat offers.

#include "civ3/engine/snippets.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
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
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/popup.h"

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

using civ3::gaddr;
using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Popup;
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

CIV3_GLOBAL(hotseat_screen_player, screen_player, int32_t);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
Player player_at(int32_t q) { return civ3::player(u32(q)); }
int32_t player_id(int32_t q) { return civ3::player(u32(q)).id(); }
bool player_in_game(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
bool screen_sees(int32_t q) {
	const int32_t s = screen_player();
	return (civ3::player(u32(s)).embassy()[u32(q)] && !civ3::player(u32(s)).at_war()[u32(q)]) ||
	       civ3::player(u32(s)).spy()[u32(q)];
}
TripleList others_list(int32_t q, int32_t who) {
	return civ3::player(u32(q)).lists()[u32(who)];
}
civ3::Ptr<Field<uint8_t>> trades_of(int32_t q) { return civ3::player(u32(q)).unknown_1614(); }
uint32_t trade_at(int32_t good, int32_t q) { return (u32(good) * max_players + u32(q)) * trade_by_player; }
void take_back_acceptance(int32_t other) {
	const int32_t screen = hotseat_screen_player();
	civ3::player(u32(screen)).hotseat_accepted()[u32(other)] = 0;
	civ3::player(u32(other)).hotseat_accepted()[u32(screen)] = 0;
}
// Its bytes of a resource's trade with q: [0] a trade with q (with itself,
// its own use), [1] that it is the one that receives it.
bool receives(const Player& p, int32_t good, int32_t q) {
	const civ3::Ptr<Field<uint8_t>> trades = p.unknown_1614();
	const uint32_t at = trade_at(good, q);
	return trades[at] && trades[at + 1];
}

void text_param(uint32_t index, civ3::gaddr<const char> text) {
	civ3::engine::text_param_string(index, text, -1, -1);
}
civ3::gaddr<const char> formal_name(Player p) { return civ3::players::civ_formal_name(p).as<const char>(); }
// The popup's text of `key`, in a network game with its flag, and its show.
void show_popup(civ3::Popup popup, civ3::gaddr<const char> key) {
	const uint32_t flag = multiplayer() ? Popup::not_now : 0u;
	popup.set_script_text(civ3::script_path().ptr(), key, -1, 0, flag, 0);
	civ3::ui::popup_show(popup, 0, 0);
}
// The original's strcpy: the string's bytes and its NUL.
void copy_string(gaddr<char> to, civ3::gaddr<char> from) {
	const civ3::Bytes source(from), target(to);
	const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
	for (uint32_t i = 0; i < size; ++i) target.at<uint8_t>(i) = source.at<uint8_t>(i).get();
}
// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
int32_t remainder(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a % b;
}
// The node after n, none after none.
TripleNode next_of(const TripleNode& n) { return n ? *n.next() : n; }

} // namespace

namespace civ3::triple_list {

// An empty list, which it gives back.
TripleList construct(TripleList l) {
	l.vtable() = CIV3_VTABLE(triple_list_vtable);
	l.head() = nullptr;
	l.tail() = nullptr;
	l.count() = 0;
	return l;
}

// Its nodes deleted through their vtables, and it emptied.
void clear(TripleList l) {
	for (TripleNode n{l.head().get()}; n;) {
		const TripleNode next{n.next().get()};
		n.delete_with(1u);
		n = next;
	}
	l.head() = nullptr;
	l.tail() = nullptr;
	l.count() = 0;
}

// Its destructor: the base's vtable, and it emptied.
void destruct(TripleList l) {
	l.vtable() = CIV3_VTABLE(triple_list_vtable);
	clear(l);
}

// A node of the item, which it gives back.
TripleNode construct_node(TripleNode n, int32_t a, int32_t b, int32_t item) {
	n.vtable() = CIV3_VTABLE(triple_node_vtable);
	n.item()[0] = a;
	n.item()[1] = b;
	n.item()[2] = item;
	n.next() = nullptr;
	n.prev() = nullptr;
	return n;
}

// A node of the item at its end. A failed allocation leaves no node, whose
// links the original writes even so.
void append(TripleList l, int32_t a, int32_t b, int32_t item) {
	TripleNode n{crt::operator_new(sizeof(TripleNode::Layout)).as<TripleNode>()};
	if (n) construct_node(n, a, b, item);
	if (const TripleNode tail{l.tail().get()}) {
		tail.next() = n;
		n.prev() = TripleNode{l.tail().get()};
		l.tail() = n;
	} else {
		l.head() = n;
		l.tail() = n;
	}
	l.count() += 1;
}

// A node of the item at its start. A failed allocation leaves no node,
// whose links the original writes even so.
void prepend(TripleList l, int32_t a, int32_t b, int32_t item) {
	TripleNode n{crt::operator_new(sizeof(TripleNode::Layout)).as<TripleNode>()};
	if (n) construct_node(n, a, b, item);
	if (const TripleNode head{l.head().get()}) {
		head.prev() = n;
		n.next() = TripleNode{l.head().get()};
		l.head() = n;
	} else {
		l.tail() = n;
		l.head() = n;
	}
	l.count() += 1;
}

int32_t count(TripleList l) { return l.count(); }

// A node taken out and deleted: the node after it, none for none.
TripleNode remove(TripleList l, TripleNode n) {
	if (!n) return n;
	const TripleNode prev = *n.prev(), next = *n.next();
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
	n.delete_with(1u);
	l.count() -= 1;
	return next;
}

} // namespace civ3::triple_list

namespace civ3::players {

// Whether a deal with `other` that still runs (its end after the game's
// turn) holds an item of the kind and sub-kind. The items are read past a
// list's end at address 0, as the original reads them.
bool deal_holds(Player p, int32_t other, int32_t kind, int32_t sub) {
	const int32_t turn = the_game().turn();
	TripleNode n{p.lists()[u32(other)].head().get()};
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
void reveal_map(Player p, int32_t to, bool territory) {
	const Map m = the_map();
	for (int32_t i = 0; i < int32_t{m.tile_count()}; ++i) {
		const int32_t half = m.width() >> 1;
		const int32_t t = i & 0xFFFF;
		const int32_t y = quotient(t, half, "player_reveal_map");
		const int32_t x = (y & 1) + remainder(t, half, "player_reveal_map") * 2;
		const auto tile = [&] {
			const int32_t index = static_cast<int32_t>((u32(m.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
			return map::tile(m, index);
		};
		if (territory && int32_t{static_cast<uint8_t>(tile().get_territory())} != p.id()) continue;
		if (!(tile().explored() & bit(p.id()))) continue;
		reveal_tile(player_at(to), static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF));
	}
	civ3::the_animator().sight_redraw() = 1;
}

// Whether it may export the resource to `other`: none for -1; other must
// know its tech, and get it from no one yet; with `routed`, a trade route
// between their capitals (`route_war` passed on); it doesn't trade it with
// other yet; then yes with a spare copy, else (unless `spare_only`) with
// one of its own in use.
bool can_export(Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	if (good == -1) return false;
	const biq::Resource resource = civ3::the_scenario().resources()[u32(good)];
	if (const int32_t t = resource.required_tech(); t != -1) {
		if (t == civ3::the_scenario().tech_count()) return false;
		if (!(the_game().per_tech_1()[u32(t)] & bit(player_id(other)))) return false;
	}
	if (player_in_game(player_id(other))) {
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!player_in_game(player_at(q).id())) continue;
			const civ3::Ptr<Field<uint8_t>> trades = player_at(other).unknown_1614();
			const uint32_t at = trade_at(good, q);
			if (trades[at] && trades[at + 1]) return false;
		}
	}
	if (routed && !trade_route_to(p, other, static_cast<uint8_t>(route_war) != 0))
		return false;
	const civ3::Ptr<Field<uint8_t>> own = p.unknown_1614();
	if (own[trade_at(good, other)]) return false;
	if (p.spare_resources()[u32(good)]) return true;
	if (spare_only) return false;
	return own[trade_at(good, p.id())] != 0;
}

bool uses_received_resource(Player p, int32_t good) { return receives(p, good, p.id()); }

// Whether it gets the resource from a player in the game, while it is in the
// game itself.
bool imports_resource(Player p, int32_t good) {
	if (good == -1 || !player_in_game(p.id())) return false;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (player_in_game(player_id(q)) && receives(p, good, q)) return true;
	return false;
}

// The players in the game but itself that it gets the resource from, and
// those it trades it with and doesn't get it from (itself among them, for
// its own use of it).
int32_t count_resource_spare(Player p, int32_t good) {
	if (good == -1 || !player_in_game(p.id())) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && player_in_game(player_id(q)) && receives(p, good, q)) ++count;
	return count;
}

int32_t count_resource_offers(Player p, int32_t good) {
	if (good == -1 || !player_in_game(p.id())) return 0;
	int32_t count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(player_id(q))) continue;
		const civ3::Ptr<Field<uint8_t>> trades = p.unknown_1614();
		const uint32_t at = trade_at(good, q);
		if (trades[at] && !trades[at + 1]) ++count;
	}
	return count;
}

// Whether a trade route joins its capital to other's: both in the game and
// civilizations, each with a capital, in contact, not at war where
// `route_war` says so, with no embargo either way, and the trade network
// connecting the two capitals for either city's owner.
bool trade_route_to(Player p, int32_t other, bool route_war) {
	if (!player_in_game(player_id(other)) || !player_in_game(p.id())) return false;
	if (other == 0 || p.id() == 0) return false;
	const int32_t mine = p.capital();
	const int32_t theirs = civ3::player(u32(other)).capital();
	if (mine == -1 || theirs == -1) return false;
	if (!(p.contact()[u32(other)] & Player::has_contact)) return false;
	if (route_war && p.at_war()[u32(other)]) return false;
	if (p.embargoes()[u32(other)] || civ3::player(u32(other)).embargoes()[u32(p.id())]) return false;
	const civ3::IdList cities = civ3::the_city_list();
	const City a = civ3::find_city(cities, mine), b = civ3::find_city(cities, theirs);
	return civ3::trade_net::connected(civ3::the_trade_net(), a, b, -1);
}

// Whether other may export the resource to it.
bool can_import_from(Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed) {
	return can_export(player_at(other), p.id(), good, spare_only, route_war, routed);
}

// The resource exported to `to`, where it may be: a spare copy, else its
// own use of it given up.
bool record_export(Player p, int32_t to, int32_t good) {
	const int32_t id = p.id();
	if (good == -1) return false;
	if (!can_export(p, to, good, false, 1, true)) return false;
	Field<uint8_t> spare = p.spare_resources()[u32(good)];
	if (spare) spare = static_cast<uint8_t>(spare - 1);
	else trades_of(id)[trade_at(good, id)] = 0;
	trades_of(id)[trade_at(good, to)] = 1;
	trades_of(to)[trade_at(good, id)] = 1;
	trades_of(id)[trade_at(good, to) + 1] = 0;
	trades_of(to)[trade_at(good, id) + 1] = 1;
	return true;
}

// Its export of the resource to `other` ended ("LOSTGOOD" to other on the
// screen): its copy back in its own use, or a spare one if it uses one.
bool erase_export(Player p, int32_t other, int32_t good) {
	const int32_t id = p.id();
	if (good == -1) return false;
	if (!p.unknown_1614()[trade_at(good, other)]) return false;
	const Popup popup = civ3::deref(civ3::ui::get_popup_form());
	if (other == screen_player() && !civ3::the_diplomacy_form().open()) {
		const biq::Resource record = civ3::the_scenario().resources()[u32(good)];
		text_param(0, record.name().ptr());
		show_popup(popup, ::source_literals::str_lostgood.ptr());
	}
	trades_of(id)[trade_at(good, other)] = 0;
	trades_of(other)[trade_at(good, id)] = 0;
	if (!trades_of(id)[trade_at(good, id)]) {
		trades_of(id)[trade_at(good, id)] = 1;
		trades_of(id)[trade_at(good, id) + 1] = 1;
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
void apply_deal_item(Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	const Popup popup = civ3::deref(civ3::ui::get_popup_form());
	const int32_t id = p.id();
	const Player them = player_at(other);
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			make_peace(p, other);
		} else if (sub == pact) {
			p.treaties()[u32(other)] |= treaty_pact;
			if (id == screen_player() || other == screen_player()) return;
			const uint32_t theirs = them.treaties()[u32(id)];
			if ((theirs & treaty_4) || (theirs & treaty_pact)) return;
			if (!screen_sees(id) && !screen_sees(other)) return;
			text_param(0, formal_name(p));
			text_param(1, formal_name(them));
			ui::main_gui_show_notice(the_main_gui(), ::source_literals::str_mutualprotectionpact.ptr(), nullptr);
		} else if (sub == passage) {
			p.treaties()[u32(other)] |= treaty_passage;
			if (multiplayer() && ((the_game().human_players() & bit(id)) || (the_game().human_players() & bit(player_id(other))))) {
				net::send_diplomacy(the_mp_object(), id, other, mp_passage, 1);
			} else {
				p.contact()[u32(other)] &= ~contact_intruders;
			}
			p.unknown_db0()[u32(other)] = 0;
		}
		return;
	case item_alliance: {
		p.alliances()[u32(sub)] |= bit(other);
		const int32_t s = screen_player();
		if (id != s && other != s && !(civ3::player(u32(other)).alliances()[u32(sub)] & bit(id)) &&
		    (screen_sees(id) || screen_sees(other))) {
			text_param(0, formal_name(p));
			text_param(1, formal_name(them));
			gaddr<const char> key = ::source_literals::str_militaryallianceagainstus.ptr();
			if (sub != s) {
				text_param(2, formal_name(player_at(sub)));
				key = ::source_literals::str_militaryalliance.ptr();
			}
			ui::main_gui_show_notice(the_main_gui(), key, nullptr);
		}
		if (p.at_war()[u32(sub)])
			declare_war(them, sub, plus(id, alliance_war));
		else if (civ3::player(u32(other)).at_war()[u32(sub)])
			declare_war(p, sub, plus(other, alliance_war));
		return;
	}
	case item_embargo:
		p.embargoes()[u32(sub)] |= bit(other);
		if (screen_player() != sub || (civ3::player(u32(other)).embargoes()[u32(sub)] & bit(id))) return;
		if (p.at_war()[u32(sub)] && civ3::player(u32(other)).at_war()[u32(sub)]) return;
		text_param(0, formal_name(p));
		text_param(1, formal_name(them));
		show_popup(popup, ::source_literals::str_tradeembargo.ptr());
		return;
	case item_map:
		if (sub == 0 || sub == 1) reveal_map(them, id, sub == 1);
		return;
	case item_communications:
		make_contact(p, sub, false);
		return;
	case item_resource:
	case item_luxury:
		record_export(them, id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) {
			civ3::player(u32(other)).unknown_e30()[u32(id)] += amount;
		} else if (sub == gold_lump) {
			const Field<int32_t> key = civ3::player(u32(other)).gold_key(),
			                     rest = civ3::player(u32(other)).gold_rest();
			split_treasury(key, rest, minus(plus(rest, key), amount));
			split_treasury(p.gold_key(), p.gold_rest(), plus(plus(p.gold_rest(), amount), p.gold_key()));
		}
		return;
	case item_tech:
		if (p.research() == sub) {
			p.tech_acquired_pending() = 1;
			copy_string(p.tech_acquired_first_source().ptr(), civ3::players::civ_noun(them));
			p.tech_acquired_second_source().bytes()[0] = 0;
			p.acquired_tech() = sub;
		}
		unlock_technology(p, sub, 0, 1, 1);
		return;
	case item_city: {
		const City town = find_city(the_city_list(), sub);
		if (!town) return;
		const int32_t owner = town.owner();
		if (owner == id || owner == other) capture_city(p, town, Unit{0}, false, false);
		return;
	}
	case item_unit: {
		const Unit u = find_unit(the_unit_list(), sub);
		const City capital = find_city(the_city_list(), p.capital());
		if (!u || !capital) return;
		civ3::players::spawn_unit(p, u.type(), int32_t{capital.x()}, int32_t{capital.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, u.race());
		if (multiplayer()) net::despawn(the_mp_object(), u.id(), 0, 0, 0, 0, 0);
		else units::despawn(u, 0, false, false, false, false, false, false);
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
void end_deal_item(Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount) {
	const Popup popup = civ3::deref(civ3::ui::get_popup_form());
	const int32_t id = p.id();
	switch (kind) {
	case item_treaty:
		if (sub == peace) {
			if (player_in_game(id) && player_in_game(player_id(other))) declare_war(p, other, 0);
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
		if (screen_player() != sub || !(civ3::player(u32(other)).embargoes()[u32(sub)] & bit(id))) return;
		if (p.at_war()[u32(sub)] && civ3::player(u32(other)).at_war()[u32(sub)]) return;
		text_param(0, formal_name(p));
		text_param(1, formal_name(player_at(other)));
		show_popup(popup, ::source_literals::str_tradeembargoends.ptr());
		return;
	case item_resource:
	case item_luxury:
		erase_export(player_at(other), id, sub);
		return;
	case item_gold:
		if (sub == gold_a_turn) civ3::player(u32(other)).unknown_e30()[u32(id)] -= amount;
		return;
	default:
		return;
	}
}

// A deal with `other`: its lasting items (diplomacy::item_lasts) of `b`,
// what it gives, recorded in its list of deals with other after a header
// of the deal's count of items and end, made where `a` (what it gets) or b
// holds one; and each item of b applied to other.
void apply_trade(Player p, int32_t other, TripleList a, TripleList b) {
	const TripleList deals = p.lists()[u32(other)];
	TripleNode header{0};
	const auto record_header = [&] {
		triple_list::append(deals, header_kind, 0, plus(the_game().turn(), deal_turns));
		header = TripleNode{deals.tail().get()};
	};
	for (TripleNode n{a.head().get()}; n; n = TripleNode{n.next().get()}) {
		if (diplomacy::item_lasts(n.item()[0], n.item()[1], 0)) {
			record_header();
			break;
		}
	}
	int32_t recorded = 0;
	for (TripleNode n{b.head().get()}; n; n = TripleNode{n.next().get()}) {
		const int32_t kind = n.item()[0], sub = n.item()[1], amount = n.item()[2];
		if (diplomacy::item_lasts(kind, sub, 0)) {
			if (!header) record_header();
			triple_list::append(deals, kind, sub, amount);
			++recorded;
		}
		apply_deal_item(player_at(other), p.id(), kind, sub, amount);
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
void cancel_pact(Player p, int32_t other, int32_t kind, int32_t sub, bool count_broken) {
	const int32_t id = p.id();
	const TripleList theirs = others_list(other, id), mine = p.lists()[u32(other)];
	TripleNode t{theirs.head().get()};
	TripleNode m{mine.head().get()};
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
			declare_war(p, other, 0);
			return;
		} else {
			if (count_broken && mine_items > 0 && m.item()[2] > the_game().turn())
				player_at(other).relations()[u32(id)][Player::deals_broken] += 1;
			t = triple_list::remove(theirs, t);
			m = triple_list::remove(mine, m);
			for (int32_t k = 0; k < their_items; ++k) {
				end_deal_item(p, other, t.item()[0], t.item()[1], t.item()[2]);
				t = triple_list::remove(theirs, t);
			}
			int32_t k = mine_items;
			do {
				end_deal_item(player_at(other), id, m.item()[0], m.item()[1], m.item()[2]);
				m = triple_list::remove(mine, m);
			} while (--k != 0);
		}
		if (!t) return;
	}
}

void toggle_hotseat_accepted(Player p, int32_t other) {
	p.hotseat_accepted()[u32(other)] = p.hotseat_accepted()[u32(other)] == 0;
}

uint8_t hotseat_accepted(Player p, int32_t other) { return p.hotseat_accepted()[u32(other)]; }

TripleList hotseat_offers(Player p, int32_t other) { return p.hotseat_offers()[u32(other)]; }

void hotseat_offer_first(Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	triple_list::prepend(p.hotseat_offers()[u32(other)], kind, id, amount);
	take_back_acceptance(other);
}

void hotseat_offer(Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	triple_list::append(p.hotseat_offers()[u32(other)], kind, id, amount);
	take_back_acceptance(other);
}

void hotseat_withdraw(Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	const TripleList offers = p.hotseat_offers()[u32(other)];
	for (TripleNode node = *offers.head(); node; node = *node.next()) {
		if (node.item()[2] != amount || node.item()[0] != kind || node.item()[1] != id) continue;
		unlink(offers, node);
		node.delete_with(1u);
		offers.count() -= 1;
		break;
	}
	take_back_acceptance(other);
}

TripleNode first_deal_node(Player p, int32_t other) {
	return *p.lists()[u32(other)].head();
}

TripleNode next_deal_node(Player, int32_t, TripleNode node) {
	return node ? *node.next() : TripleNode(0);
}

TripleNode remove_deal_node(Player p, int32_t other, TripleNode node) {
	if (!node) return node;
	const TripleList deals = p.lists()[u32(other)];
	const TripleNode next = *node.next();
	unlink(deals, node);
	node.delete_with(1u);
	deals.count() -= 1;
	return next;
}

} // namespace civ3::players

