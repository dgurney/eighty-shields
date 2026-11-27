// Contact, war and peace between players (civ3/include/civ3/game/player.h):
// the check for a meeting
// of units, the contact it makes, a declaration of war with the wars of the
// allies it brings in, the end of the deals between two players and the
// peace that ends a war.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. neighbor_offset's offsets stay where
// the original's frame has them, and the calls are below them.

#include "civ3/engine/native/snippets.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/trade_net.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"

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

using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
using civ3::gaddr;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
bool in_game_id(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }
int32_t player_id(int32_t q) { return civ3::player(u32(q)).id(); }
Player player_at(int32_t q) { return civ3::player(u32(q)); }
// Another player's field of `who`, at the players_ global of its field.
Field<int32_t> relation(uint32_t slot, int32_t q, int32_t who) {
	return player_at(q).relations()[u32(who)][slot];
}
Unit unit_at(int32_t i) { return find_unit(civ3::the_unit_list(), i); }
civ3::biq::UnitType type_of(int32_t t) {
	return civ3::the_scenario().unit_types()[u32(t)];
}
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
}
// The territory of a unit's tile.
int32_t territory_of(const Unit& u) {
	const Map map = civ3::the_map();
	const Tile t = civ3::map::tile(map, static_cast<int32_t>(tile_index(map, u.x(), u.y())));
	return static_cast<int32_t>(static_cast<uint32_t>(t.get_territory()) & 0xFF);
}
// A unit's owner as `viewer` sees it: none (0) for one of hidden nationality
// of another (the war's own test leaves out the barbarians' check).
int32_t seen_owner(const Unit& u, int32_t viewer, bool check_barbarians) {
	if (civ3::units::has_ability(u, civ3::biq::UnitType::hidden_nationality) && viewer != -1 &&
	    (!check_barbarians || viewer != 0) && viewer != u.owner())
		return 0;
	return u.owner();
}
// Whether a screen's player sees what happens between it and q: an embassy
// with it while not at war, or a spy (players::embassy_or_spy, inlined).
bool screen_knows(int32_t screen, int32_t q) {
	return (civ3::player(u32(screen)).embassy()[u32(q)] && !civ3::player(u32(screen)).at_war()[u32(q)]) ||
	       civ3::player(u32(screen)).spy()[u32(q)];
}
void text_param(uint32_t index, civ3::gaddr<const char> text) {
	civ3::engine::text_param_string(index, text, -1, -1);
}
civ3::gaddr<const char> formal_name(Player p) { return civ3::players::civ_formal_name(p).as<const char>(); }
civ3::gaddr<const char> noun(Player p) { return civ3::players::civ_noun(p).as<const char>(); }
void summary(civ3::gaddr<const char> text) {
	civ3::ui::main_gui_show_notice(civ3::the_main_gui(), text, nullptr);
}
void recompute_trade(int32_t a, int32_t b) {
	civ3::trade_net::recompute_player_connections(civ3::the_trade_net(), a, true, false, static_cast<int32_t>(none));
	civ3::trade_net::recompute_player_connections(civ3::the_trade_net(), b, true, false, static_cast<int32_t>(none));
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
}

// A unit that its owner's war may bring a pact's war over, as the peace
// tests it: of attack or defence, or of bombard, or of the military ability.
bool military(const Unit& u) {
	using namespace civ3;
	if (units::attack_strength(u) > 0 || units::defence_strength(u) > 0) return true;
	if (type_of(u.type()).bombard_strength() > 0 && !units::has_ability(u, civ3::biq::UnitType::cruise_missile)) return true;
	if (units::has_ability(u, civ3::biq::UnitType::nuclear)) return true;
	return type_of(u.type()).bombard_strength() > 0 && units::has_ability(u, civ3::biq::UnitType::cruise_missile);
}

// Removes a node from a list in place, as the end of the deals inlines it:
// the next node.
TripleNode unlink(const TripleList& list, TripleNode node) {
	const TripleNode n = node;
	const TripleNode prev = *n.prev(), next = *n.next();
	if (prev) {
		if (next) {
			prev.next() = next;
			next.prev() = prev;
		} else {
			prev.next() = nullptr;
			list.tail() = prev;
		}
	} else if (next) {
		next.prev() = nullptr;
		list.head() = next;
	} else {
		list.head() = nullptr;
		list.tail() = nullptr;
	}
	node.delete_with(1u);
	list.count() = list.count() - 1;
	return next;
}

} // namespace

namespace civ3::players {

// Whether it meets q (for a person, through q's check where q is an AI and
// it is a person, its check being the person's): a unit of q that it sees on
// a tile it sees, or a unit of its own next to q's territory, makes contact.
// neighbor_offset's offsets are at -8 and -4.
void check_contact(Player p, int32_t q) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	if (!human(p.id()) && human(player_id(q))) {
		check_contact(player_at(q), p.id());
		return;
	}
	bool met = false;
	for (int32_t i = 0; i <= the_unit_list().last(); ++i) {
		const Unit u = unit_at(i);
		if (!u) continue;
		if (seen_owner(u, p.id(), true) == q) {
			if (!units::is_visible_to(u, p.id(), 0)) continue;
			const int32_t x = u.x(), y = u.y();
			const Map map = the_map();
			uint32_t seen = map::tile(map, static_cast<int32_t>(tile_index(map, x, y))).visible()[0];
			seen |= map::tile_at(x, y).visible()[1];
			seen |= map::tile_at(x, y).visible()[2];
			seen |= map::tile_at(x, y).visible_by_recon();
			if (seen & bit(p.id())) met = true;
			continue;
		}
		if (seen_owner(u, q, true) != p.id()) continue;
		for (int32_t k = 0; k < 9; ++k) {
			map::neighbor_offset(k, dx.ptr(), dy.ptr());
			const Map map = the_map();
			const int32_t x = map::wrap_x(map, static_cast<int32_t>(u32(u.x()) + u32(dx.get())));
			int32_t y = static_cast<int32_t>(u32(u.y()) + u32(dy.get()));
			const int32_t height = map.height();
			if (map.wrap_flags() & Map::wraps_y) {
				if (y < 0) y = static_cast<int32_t>(u32(y) + u32(height));
				else if (y >= height) y = static_cast<int32_t>(u32(y) - u32(height));
			}
			if (x < 0 || x >= map.width() || y < 0 || y >= height) continue;
			const Tile t = map::tile(map, static_cast<int32_t>(tile_index(map, x, y)));
			if (static_cast<int32_t>(static_cast<uint32_t>(t.get_territory()) & 0xFF) == q) met = true;
		}
	}
	if (met) make_contact(p, q, false);
}

// Contact with q, both ways, and the AI's wish to meet on each AI's side;
// in a network game with a person in it, unless `local`, through the
// network. Between a person and an AI, the AI waits before meeting it.
void make_contact(Player p, int32_t q, bool local) {
	if (p.id() == screen_player()) civ3::game::advisor_close();
	if (q <= 0 || q == p.id() || (p.contact()[u32(q)] & Player::has_contact)) return;
	const auto networked = [&] {
		return multiplayer() && !local && (human(p.id()) || human(player_id(q)));
	};
	if (networked()) {
		net::send_diplomacy(the_mp_object(), p.id(), q, mp_contact, 0);
		net::send_diplomacy(the_mp_object(), q, p.id(), mp_contact, 0);
	} else {
		p.contact()[u32(q)] |= Player::has_contact;
		player_at(q).contact()[u32(p.id())] |= Player::has_contact;
	}
	if (!human(p.id())) {
		if (networked())
			net::send_diplomacy(the_mp_object(), p.id(), q, mp_contact_ai, 0);
		else
			p.contact()[u32(q)] |= contact_ai;
	}
	if (!human(player_id(q))) {
		if (networked())
			net::send_diplomacy(the_mp_object(), q, p.id(), mp_contact_ai, 0);
		else
			civ3::player(u32(q)).contact()[u32(p.id())] |= contact_ai;
	}
	const bool ours = human(p.id());
	if (!ours && human(player_id(q))) {
		p.unknown_b30()[u32(q)] = contact_wait;
	} else if (ours && !human(player_id(q))) {
		civ3::player(u32(q)).unknown_b30()[u32(p.id())] = contact_wait;
	}
}

// War on q, for `reason`: 0 or 1 its own (1 [guess: a provocation's]), 2 to
// 0x21 a pact with that player less 2, 0x22 on an alliance with that player
// less 0x22. Contact first; q counts a war after an incursion of its units
// (q's right of passage, or a large threat) and the war; both are at war,
// through the network in a network game with a person in it; their contact
// bits but contact and the military map and their threats cleared; an
// unprovoked war of its own weighs on its war weariness, and on q's less;
// the AIs' grudges set; their deals ended, the trade network recomputed,
// the screen's player told; then each third player in the game allied with
// either against the other declares war on it.
void declare_war(Player p, int32_t q, int32_t reason) {
	if (q <= 0 || q == p.id() || p.at_war()[u32(q)]) return;
	make_contact(p, q, false);
	if ((p.treaties()[u32(q)] & treaty_passage) ||
	    civ3::player(u32(q)).unknown_db0()[u32(p.id())] >= threat_large) {
		for (int32_t i = 0; i <= the_unit_list().last(); ++i) {
			const Unit u = unit_at(i);
			if (!u || seen_owner(u, q, false) != p.id()) continue;
			if (!units::is_visible_to(u, q, 0) || territory_of(u) != q) continue;
			relation(3, q, p.id()) += 1;
			break;
		}
	}
	relation(0, q, p.id()) += 1;
	civ3::player(u32(q)).at_war()[u32(p.id())] = 1;
	p.at_war()[u32(q)] = 1;
	if (multiplayer() && (human(p.id()) || human(player_id(q)))) {
		net::send_diplomacy(the_mp_object(), q, p.id(), mp_war, 1);
		net::send_diplomacy(the_mp_object(), p.id(), q, mp_war, 1);
	} else {
		civ3::player(u32(q)).contact()[u32(p.id())] &= ~contact_war_clears;
		p.contact()[u32(q)] &= ~contact_war_clears;
	}
	civ3::player(u32(q)).unknown_db0()[u32(p.id())] = 0;
	p.unknown_db0()[u32(q)] = 0;
	if (reason == 0 && p.relations()[u32(q)][relation_provoked] == 0) {
		const int32_t mood = static_cast<int32_t>(p.mood_toward(q, 0));
		if (mood == 0) p.unknown_cb0()[u32(q)] = p.unknown_cb0()[u32(q)] + weariness_mood_0;
		else if (mood == 1) p.unknown_cb0()[u32(q)] = p.unknown_cb0()[u32(q)] + weariness_mood_1;
		civ3::player(u32(q)).unknown_cb0()[u32(p.id())] -= weariness_victim;
	}
	if (!human(player_id(q))) {
		// The other's relation_score, inlined: 8 times the mean of the first
		// relation fields both ways.
		const int32_t theirs = relation(0, p.id(), player_id(q));
		const int32_t ours = relation(0, q, p.id());
		const int32_t mean = static_cast<int32_t>(u32(theirs) + u32(ours) + 1) / 2;
		civ3::player(u32(q)).unknown_bb0()[u32(p.id())] = static_cast<int32_t>(u32(mean) * 8);
	}
	if (!human(p.id())) p.unknown_bb0()[u32(q)] = static_cast<int32_t>(p.relation_score(q));
	cancel_deals(p, q, true);
	recompute_trade(q, p.id());

	const int32_t screen = screen_player();
	if (p.id() != screen && screen != q) {
		if (screen_knows(screen, p.id()) || screen_knows(screen, q)) {
			text_param(0, formal_name(p));
			text_param(1, noun(player_at(q)));
			summary(::source_literals::str_summary_declare_war.ptr());
		}
	} else {
		if (reason == 0 || reason == 1) {
			if (q == screen) {
				text_param(0, noun(p));
				summary(::source_literals::str_summary_they_declare_war_on_us.ptr());
			}
		} else if (reason >= reason_pact && reason < reason_alliance) {
			const Player ally = player_at(reason - reason_pact);
			if (p.id() == screen) {
				text_param(0, formal_name(player_at(q)));
				text_param(1, formal_name(ally));
				summary(::source_literals::str_mutualprotectionourwar.ptr());
			} else if (q == screen) {
				text_param(0, noun(ally));
				text_param(1, noun(p));
				summary(::source_literals::str_mutualprotectionwaronus.ptr());
			}
		} else if (reason >= reason_alliance) {
			const Player ally = player_at(reason - reason_alliance);
			if (p.id() == screen) {
				text_param(0, formal_name(ally));
				text_param(1, formal_name(player_at(q)));
				summary(::source_literals::str_militaryallianceourwar.ptr());
			} else if (q == screen) {
				text_param(0, noun(ally));
				text_param(1, noun(p));
				summary(::source_literals::str_militaryalliancewaronus.ptr());
			}
		}
	}

	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		const Player other = player_at(k);
		if (k == p.id() || k == q || !in_game_id(other.id())) continue;
		if (p.alliances()[u32(q)] & bit(k))
			declare_war(other, q, p.id() + reason_alliance);
		else if (civ3::player(u32(q)).alliances()[u32(p.id())] & bit(k))
			declare_war(other, p.id(), q + reason_alliance);
	}
	const Player victim = player_at(q);
	civ3::players::recompute_landmasses(victim, true);
	p.recompute_landmasses(true);
	if (!human(player_id(q))) civ3::players::cities_rush_unit(victim);
	if (!human(p.id())) p.cities_rush_unit();
}

// Ends the deals between it and q: each of q's deals with it and its deals
// with q, from their headers on, item by item (end_deal_item), while both
// lists have a deal. With `count`, a deal of its that still runs counts
// in q's deals_broken.
void cancel_deals(Player p, int32_t q, bool count) {
	const TripleList theirs = player_at(q).lists()[u32(p.id())], ours = p.lists()[u32(q)];
	TripleNode a = *theirs.head(), b = *ours.head();
	while (a && b) {
		int32_t n_a = a.item()[1];
		const int32_t n_b = b.item()[1];
		if (count && n_b > 0 && b.item()[2] > the_game().turn())
			relation(1, q, p.id()) += 1;
		a = triple_list::remove(theirs, a);
		b = triple_list::remove(ours, b);
		for (; n_a > 0; --n_a) {
			if (!a) continue;
			const TripleNode n = a;
			end_deal_item(p, q, int32_t{n.item()[0]}, int32_t{n.item()[1]}, int32_t{n.item()[2]});
			a = unlink(theirs, a);
		}
		for (int32_t n = n_b; n > 0; --n) {
			if (!b) continue;
			const TripleNode node = b;
			end_deal_item(player_at(q), p.id(), int32_t{node.item()[0]}, int32_t{node.item()[1]}, int32_t{node.item()[2]});
			b = unlink(ours, b);
		}
	}
}

// Peace with q, at war with it: aggression halved and aggression_now
// cleared on both sides, at war no more, the mobilization of either ended,
// the AIs' grudges set, the trade network recomputed and the screen's player
// told. Then for each third player in the game: the deal of an alliance
// either has with it against the other broken (counting in the third's
// relation_peace_broken where it still runs); and where either has a pact
// with the third and the third is at war with the other, the pact's deal
// broken over a military unit of the other's in the third's territory that
// the third sees. Last the AIs' turn of their deals.
void make_peace(Player p, int32_t q) {
	if (q <= 0 || q == p.id() || !p.at_war()[u32(q)]) return;
	{
		Field<int32_t> theirs = relation(13, q, p.id());
		theirs = theirs / 2;
		p.relations()[u32(q)][Player::aggression] = p.relations()[u32(q)][Player::aggression] / 2;
		relation(14, q, p.id()) = 0;
		p.relations()[u32(q)][Player::aggression_now] = 0;
	}
	civ3::player(u32(q)).at_war()[u32(p.id())] = 0;
	p.at_war()[u32(q)] = 0;
	if (civ3::player(u32(q)).mobilized() == 1) {
		const Player other = player_at(q);
		other.mobilized() = 0;
		recompute_gains(other);
	}
	if (p.mobilized() == 1) {
		p.mobilized() = 0;
		recompute_gains(p);
	}
	const uint32_t humans = the_game().human_players();
	if (!(humans & bit(player_id(q)))) civ3::player(u32(q)).unknown_bb0()[u32(p.id())] = peace_grudge;
	if (!(humans & bit(p.id()))) p.unknown_bb0()[u32(q)] = static_cast<int32_t>(p.eight());
	recompute_trade(q, p.id());
	const int32_t screen = screen_player();
	if (p.id() != screen && q != screen && (screen_knows(screen, p.id()) || screen_knows(screen, q))) {
		text_param(0, formal_name(p));
		text_param(1, formal_name(player_at(q)));
		summary(::source_literals::str_makepeace.ptr());
	}

	// A military unit of `enemy`'s in k's territory that k sees, whose deal
	// of a pact `holder` has with k is broken.
	const auto break_pact = [&](int32_t k, int32_t enemy, const Player& holder, Field<int32_t> broken) {
		for (int32_t i = 0; i <= the_unit_list().last(); ++i) {
			const Unit u = unit_at(i);
			if (!u || seen_owner(u, k, true) != enemy) continue;
			if (!units::is_visible_to(u, k, 1) || !military(u) || territory_of(u) != k) continue;
			if (deal_holds(holder, k, item_treaty, item_pact))
				broken += 1;
			cancel_pact(holder, k, item_treaty, item_pact, true);
			return;
		}
	};
	const auto pact = [](uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); };
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p.id() || k == q || !in_game_id(player_id(k))) continue;
		const Player other = player_at(q);
		if (p.alliances()[u32(q)] & bit(k)) {
			if (deal_holds(p, k, item_alliance, q))
				relation(2, k, p.id()) += 1;
			cancel_pact(p, k, item_alliance, q, true);
		} else if (civ3::player(u32(q)).alliances()[u32(p.id())] & bit(k)) {
			if (deal_holds(other, k, item_alliance, p.id()))
				player_at(k).relations()[u32(q)][relation_peace_broken] += 1;
			cancel_pact(other, k, item_alliance, p.id(), true);
		}
		// The third's war with q and its relation with q are read through
		// its address, as the original keeps pointers to them in the loop.
		const Player third = player_at(k);
		if (pact(p.treaties()[u32(k)]) && third.at_war()[u32(q)])
			break_pact(k, q, p, relation(2, k, p.id()));
		if (pact(other.treaties()[u32(k)]) && civ3::player(u32(k)).at_war()[u32(p.id())])
			break_pact(k, p.id(), other, third.relations()[u32(q)][relation_peace_broken]);
	}
	const Player other = player_at(q);
	civ3::players::recompute_landmasses(other, true);
	p.recompute_landmasses(true);
	if (!human(player_id(q))) expire_deals(other);
	if (!human(p.id())) p.expire_deals();
}

} // namespace civ3::players

