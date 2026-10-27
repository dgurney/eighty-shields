// Contact, war and peace between players (civ3/include/civ3/game/player.h,
// docs/re/diplomacy.md, "Contact, war and peace"): the check for a meeting
// of units, the contact it makes, a declaration of war with the wars of the
// allies it brings in, the end of the deals between two players and the
// peace that ends a war. The code is the same in both releases but for the
// compilers' arrangement of blocks and registers.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. neighbor_offset's offsets stay where
// the original's frame has them, and the calls are below them.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(advisor_close);
CIV3_RECOMPILED(mp_send_diplomacy);
CIV3_RECOMPILED(player_recompute_landmasses);
CIV3_RECOMPILED(player_cities_method_4c);
CIV3_RECOMPILED(player_ai_expire_deals);
CIV3_RECOMPILED(trade_net_recompute_player_connections);
CIV3_RECOMPILED(trade_net_recompute_resources);
CIV3_RECOMPILED(player_civ_formal_name);
CIV3_RECOMPILED(player_civ_noun);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(message_log_add_summary);

namespace {

using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
using civ3::gaddr;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t relation_size = 19 * 4;
// The unit ability of hidden nationality, and those the peace's test of a
// military unit reads: [guess: a bombard of no harm] and [guess: one that
// counts as military without strength].
constexpr int32_t hidden_nationality = 0x11, harmless_bombard = 3, military_ability = 0x10;
// The contact's bits: the AI's wish to meet [guess: a person], and those a
// war clears (all but contact and the military map).
constexpr uint32_t contact_ai = 2, contact_war_clears = 0x3e;
// The treaties' bits: a mutual protection pact, a right of passage, and
// the bit tested with the pact that no code sets (docs/re/diplomacy.md).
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
// The relation fields these change that Player::Relation leaves unnamed
// (docs/re/diplomacy.md, "The relations"), but 0 and 3, which they reach
// only in another player's (players_relations_0 and _3, every war declared
// on it and those while its units were in the other's territory): the
// alliances' and pacts' deals a peace broke, and one whose 0 makes a war
// weigh on the war weariness [guess: provocations].
constexpr uint32_t relation_peace_broken = 2, relation_provoked = 4;
// A deal's item kinds the peace breaks: a treaty (of sub-kind 1, a mutual
// protection pact) and an alliance.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_pact = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool in_game_id(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
int32_t player_id(const Cpu& c, int32_t q) { return Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size); }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
// Another player's field of `who`, at the players_ global of its field.
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset) {
	return {c.mem, global + u32(q) * player_size + offset};
}
Field<int32_t> relation(const Cpu& c, uint32_t global, int32_t q, int32_t who) {
	return others<int32_t>(c, global, q, u32(who) * relation_size);
}
Unit unit_at(const Cpu& c, int32_t i) { return {c.mem, civ3::the_unit_list(c).object(i)}; }
civ3::biq::UnitType type_of(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
}
// The territory of a unit's tile.
int32_t territory_of(Cpu& c, const Unit& u) {
	const Map map = civ3::the_map(c);
	const Tile t = civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(tile_index(map, u.x(), u.y())));
	return static_cast<int32_t>(civ3::call_virtual(c, t.addr, Tile::get_territory) & 0xFF);
}
// A unit's owner as `viewer` sees it: none (0) for one of hidden nationality
// of another (the war's own test leaves out the barbarians' check).
int32_t seen_owner(Cpu& c, const Unit& u, int32_t viewer, bool check_barbarians) {
	if (civ3::direct<civ3::units::has_ability>(c, u, hidden_nationality) && viewer != -1 &&
	    (!check_barbarians || viewer != 0) && viewer != u.owner())
		return 0;
	return u.owner();
}
// Whether a screen's player sees what happens between it and q: an embassy
// with it while not at war, or a spy (players::embassy_or_spy, inlined).
bool screen_knows(const Cpu& c, int32_t screen, int32_t q) {
	using namespace civ3::globals;
	return (others<uint8_t>(c, players_embassy, screen, u32(q)) && !others<uint8_t>(c, players_at_war, screen, u32(q))) ||
	       others<uint8_t>(c, players_spy, screen, u32(q));
}
void text_param(Cpu& c, uint32_t index, uint32_t text) {
	civ3::call(c, civ3_text_param_string, {index, text, none, none});
}
uint32_t formal_name(Cpu& c, const Player& p) { return civ3::call_method(c, civ3_player_civ_formal_name, p.addr, {none, none}); }
uint32_t noun(Cpu& c, const Player& p) { return civ3::call_method(c, civ3_player_civ_noun, p.addr, {none, none}); }
void summary(Cpu& c, uint32_t text) {
	civ3::call_method(c, civ3_message_log_add_summary, civ3::globals::message_log, {text, 0});
}
void recompute_trade(Cpu& c, int32_t a, int32_t b) {
	using namespace civ3::globals;
	civ3::call_method(c, civ3_trade_net_recompute_player_connections, trade_net, {u32(a), 1, 0, none});
	civ3::call_method(c, civ3_trade_net_recompute_player_connections, trade_net, {u32(b), 1, 0, none});
	civ3::call_method(c, civ3_trade_net_recompute_resources, trade_net, {0});
}

// A unit that its owner's war may bring a pact's war over, as the peace
// tests it: of attack or defence, or of bombard, or of the military ability.
bool military(Cpu& c, const Unit& u) {
	using namespace civ3;
	if (direct<units::attack_strength>(c, u) > 0 || direct<units::defence_strength>(c, u) > 0) return true;
	if (type_of(c, u.type()).bombard_strength() > 0 && !direct<units::has_ability>(c, u, harmless_bombard)) return true;
	if (direct<units::has_ability>(c, u, military_ability)) return true;
	return type_of(c, u.type()).bombard_strength() > 0 && direct<units::has_ability>(c, u, harmless_bombard);
}

// Removes a node from a list in place, as the end of the deals inlines it:
// the next node.
uint32_t unlink(Cpu& c, const TripleList& list, uint32_t node) {
	const TripleNode n{c.mem, node};
	const uint32_t prev = n.prev().get(), next = n.next().get();
	if (prev) {
		if (next) {
			TripleNode{c.mem, prev}.next() = TripleNode{c.mem, next};
			TripleNode{c.mem, next}.prev() = TripleNode{c.mem, prev};
		} else {
			TripleNode{c.mem, prev}.next() = nullptr;
			list.tail() = TripleNode{c.mem, prev};
		}
	} else if (next) {
		TripleNode{c.mem, next}.prev() = nullptr;
		list.head() = TripleNode{c.mem, next};
	} else {
		list.head() = nullptr;
		list.tail() = nullptr;
	}
	civ3::call_virtual(c, node, 0, {1});
	list.count() = list.count() - 1;
	return next;
}

} // namespace

namespace civ3::players {

// Whether it meets q (for a person, through q's check where q is an AI and
// it is a person, its check being the person's): a unit of q that it sees on
// a tile it sees, or a unit of its own next to q's territory, makes contact.
// neighbor_offset's offsets are at -8 and -4.
void check_contact(Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = 0x28;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	if (!human(c, p.id()) && human(c, player_id(c, q))) {
		direct_at<check_contact>(c, depth, player_at(c, q), p.id());
		return;
	}
	bool met = false;
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u = unit_at(c, i);
		if (!u) continue;
		if (seen_owner(c, u, p.id(), true) == q) {
			if (!direct_at<units::is_visible_to>(c, depth, u, p.id(), 0)) continue;
			const int32_t x = u.x(), y = u.y();
			const Map map = the_map(c);
			uint32_t seen = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y))).visible()[0];
			seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[1];
			seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[2];
			seen |= direct_at<map::tile_at>(c, depth, x, y).visible_by_recon();
			if (seen & bit(p.id())) met = true;
			continue;
		}
		if (seen_owner(c, u, q, true) != p.id()) continue;
		for (int32_t k = 0; k < 9; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const Map map = the_map(c);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(u32(u.x()) + u32(Field<int32_t>(c.mem, dx))));
			int32_t y = static_cast<int32_t>(u32(u.y()) + u32(Field<int32_t>(c.mem, dy)));
			const int32_t height = map.height();
			if (map.wrap_flags() & Map::wraps_y) {
				if (y < 0) y = static_cast<int32_t>(u32(y) + u32(height));
				else if (y >= height) y = static_cast<int32_t>(u32(y) - u32(height));
			}
			if (x < 0 || x >= map.width() || y < 0 || y >= height) continue;
			const Tile t = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y)));
			if (static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_territory) & 0xFF) == q) met = true;
		}
	}
	if (met) direct_at<make_contact>(c, depth, p, q, false);
}

// Contact with q, both ways, and the AI's wish to meet on each AI's side;
// in a network game with a person in it, unless `local`, through the
// network. Between a person and an AI, the AI waits before meeting it.
void make_contact(Cpu& c, Player p, int32_t q, bool local) {
	if (p.id() == screen_player(c)) call(c, civ3_advisor_close);
	if (q <= 0 || q == p.id() || (p.contact()[u32(q)] & Player::has_contact)) return;
	const auto networked = [&] {
		return multiplayer(c) && !local && (human(c, p.id()) || human(c, player_id(c, q)));
	};
	if (networked()) {
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(p.id()), u32(q), mp_contact, 0});
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(q), u32(p.id()), mp_contact, 0});
	} else {
		p.contact()[u32(q)] |= Player::has_contact;
		player_at(c, q).contact()[u32(p.id())] |= Player::has_contact;
	}
	if (!human(c, p.id())) {
		if (networked())
			call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(p.id()), u32(q), mp_contact_ai, 0});
		else
			p.contact()[u32(q)] |= contact_ai;
	}
	if (!human(c, player_id(c, q))) {
		if (networked())
			call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(q), u32(p.id()), mp_contact_ai, 0});
		else
			others<uint32_t>(c, globals::players_contact, q, u32(p.id()) * 4) |= contact_ai;
	}
	const bool ours = human(c, p.id());
	if (!ours && human(c, player_id(c, q))) {
		p.unknown_b30()[u32(q)] = contact_wait;
	} else if (ours && !human(c, player_id(c, q))) {
		others<int32_t>(c, globals::players_unknown_b30, q, u32(p.id()) * 4) = contact_wait;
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
void declare_war(Cpu& c, Player p, int32_t q, int32_t reason) {
	if (q <= 0 || q == p.id() || p.at_war()[u32(q)]) return;
	direct<make_contact>(c, p, q, false);
	if ((p.treaties()[u32(q)] & treaty_passage) ||
	    others<int32_t>(c, globals::players_unknown_db0, q, u32(p.id()) * 4) >= threat_large) {
		for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
			const Unit u = unit_at(c, i);
			if (!u || seen_owner(c, u, q, false) != p.id()) continue;
			if (!direct<units::is_visible_to>(c, u, q, 0) || territory_of(c, u) != q) continue;
			relation(c, globals::players_relations_3, q, p.id()) += 1;
			break;
		}
	}
	relation(c, globals::players_relations_0, q, p.id()) += 1;
	others<uint8_t>(c, globals::players_at_war, q, u32(p.id())) = 1;
	p.at_war()[u32(q)] = 1;
	if (multiplayer(c) && (human(c, p.id()) || human(c, player_id(c, q)))) {
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(q), u32(p.id()), mp_war, 1});
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(p.id()), u32(q), mp_war, 1});
	} else {
		others<uint32_t>(c, globals::players_contact, q, u32(p.id()) * 4) &= ~contact_war_clears;
		p.contact()[u32(q)] &= ~contact_war_clears;
	}
	others<int32_t>(c, globals::players_unknown_db0, q, u32(p.id()) * 4) = 0;
	p.unknown_db0()[u32(q)] = 0;
	if (reason == 0 && p.relations()[u32(q)][relation_provoked] == 0) {
		const int32_t mood = static_cast<int32_t>(call_virtual(c, p.addr, Player::mood_toward, {u32(q), 0}));
		if (mood == 0) p.unknown_cb0()[u32(q)] = p.unknown_cb0()[u32(q)] + weariness_mood_0;
		else if (mood == 1) p.unknown_cb0()[u32(q)] = p.unknown_cb0()[u32(q)] + weariness_mood_1;
		others<int32_t>(c, globals::players_unknown_cb0, q, u32(p.id()) * 4) -= weariness_victim;
	}
	if (!human(c, player_id(c, q))) {
		// The other's relation_score, inlined: 8 times the mean of the first
		// relation fields both ways.
		const int32_t theirs = relation(c, globals::players_relations_0, p.id(), player_id(c, q));
		const int32_t ours = relation(c, globals::players_relations_0, q, p.id());
		const int32_t mean = static_cast<int32_t>(u32(theirs) + u32(ours) + 1) / 2;
		others<int32_t>(c, globals::players_unknown_bb0, q, u32(p.id()) * 4) = static_cast<int32_t>(u32(mean) * 8);
	}
	if (!human(c, p.id())) p.unknown_bb0()[u32(q)] = static_cast<int32_t>(call_virtual(c, p.addr, Player::relation_score, {u32(q)}));
	direct<cancel_deals>(c, p, q, true);
	recompute_trade(c, q, p.id());

	const int32_t screen = screen_player(c);
	if (p.id() != screen && screen != q) {
		if (screen_knows(c, screen, p.id()) || screen_knows(c, screen, q)) {
			text_param(c, 0, formal_name(c, p));
			text_param(c, 1, noun(c, player_at(c, q)));
			summary(c, globals::str_summary_declare_war);
		}
	} else {
		if (reason == 0 || reason == 1) {
			if (q == screen) {
				text_param(c, 0, noun(c, p));
				summary(c, globals::str_summary_they_declare_war_on_us);
			}
		} else if (reason >= reason_pact && reason < reason_alliance) {
			const Player ally = player_at(c, reason - reason_pact);
			if (p.id() == screen) {
				text_param(c, 0, formal_name(c, player_at(c, q)));
				text_param(c, 1, formal_name(c, ally));
				summary(c, globals::str_mutualprotectionourwar);
			} else if (q == screen) {
				text_param(c, 0, noun(c, ally));
				text_param(c, 1, noun(c, p));
				summary(c, globals::str_mutualprotectionwaronus);
			}
		} else if (reason >= reason_alliance) {
			const Player ally = player_at(c, reason - reason_alliance);
			if (p.id() == screen) {
				text_param(c, 0, formal_name(c, ally));
				text_param(c, 1, formal_name(c, player_at(c, q)));
				summary(c, globals::str_militaryallianceourwar);
			} else if (q == screen) {
				text_param(c, 0, noun(c, ally));
				text_param(c, 1, noun(c, p));
				summary(c, globals::str_militaryalliancewaronus);
			}
		}
	}

	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		const Player other = player_at(c, k);
		if (k == p.id() || k == q || !in_game_id(c, other.id())) continue;
		if (p.alliances()[u32(q)] & bit(k))
			direct<declare_war>(c, other, q, p.id() + reason_alliance);
		else if (others<uint32_t>(c, globals::players_alliances, q, u32(p.id()) * 4) & bit(k))
			direct<declare_war>(c, other, p.id(), q + reason_alliance);
	}
	const Player victim = player_at(c, q);
	call_method(c, civ3_player_recompute_landmasses, victim.addr, {1});
	call_virtual(c, p.addr, Player::slot_44, {1});
	if (!human(c, player_id(c, q))) call_method(c, civ3_player_cities_method_4c, victim.addr);
	if (!human(c, p.id())) call_virtual(c, p.addr, Player::cities_method_4c);
}

// Ends the deals between it and q: each of q's deals with it and its deals
// with q, from their headers on, item by item (end_deal_item), while both
// lists have a deal. With `count`, a deal of its that still runs counts
// in q's deals_broken.
void cancel_deals(Cpu& c, Player p, int32_t q, bool count) {
	const uint32_t theirs_at = globals::players_lists + u32(q) * player_size + u32(p.id()) * 0x10;
	const TripleList theirs{c.mem, theirs_at}, ours = p.lists()[u32(q)];
	uint32_t a = theirs.head().get(), b = ours.head().get();
	while (a && b) {
		int32_t n_a = TripleNode{c.mem, a}.item()[1];
		const int32_t n_b = TripleNode{c.mem, b}.item()[1];
		if (count && n_b > 0 && TripleNode{c.mem, b}.item()[2] > the_game(c).turn())
			relation(c, globals::players_relations_1, q, p.id()) += 1;
		a = direct<triple_list::remove>(c, theirs, TripleNode{c.mem, a}).addr;
		b = direct<triple_list::remove>(c, ours, TripleNode{c.mem, b}).addr;
		for (; n_a > 0; --n_a) {
			if (!a) continue;
			const TripleNode n{c.mem, a};
			direct<end_deal_item>(c, p, q, int32_t{n.item()[0]}, int32_t{n.item()[1]}, int32_t{n.item()[2]});
			a = unlink(c, theirs, a);
		}
		for (int32_t n = n_b; n > 0; --n) {
			if (!b) continue;
			const TripleNode node{c.mem, b};
			direct<end_deal_item>(c, player_at(c, q), p.id(), int32_t{node.item()[0]}, int32_t{node.item()[1]},
			                      int32_t{node.item()[2]});
			b = unlink(c, ours, b);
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
void make_peace(Cpu& c, Player p, int32_t q) {
	if (q <= 0 || q == p.id() || !p.at_war()[u32(q)]) return;
	{
		Field<int32_t> theirs = relation(c, globals::players_relations_13, q, p.id());
		theirs = theirs / 2;
		p.relations()[u32(q)][Player::aggression] = p.relations()[u32(q)][Player::aggression] / 2;
		relation(c, globals::players_relations_14, q, p.id()) = 0;
		p.relations()[u32(q)][Player::aggression_now] = 0;
	}
	others<uint8_t>(c, globals::players_at_war, q, u32(p.id())) = 0;
	p.at_war()[u32(q)] = 0;
	if (others<int32_t>(c, globals::players_mobilized, q, 0) == 1) {
		const Player other = player_at(c, q);
		other.mobilized() = 0;
		direct<recompute_gains>(c, other);
	}
	if (p.mobilized() == 1) {
		p.mobilized() = 0;
		direct<recompute_gains>(c, p);
	}
	const uint32_t humans = the_game(c).human_players();
	if (!(humans & bit(player_id(c, q)))) others<int32_t>(c, globals::players_unknown_bb0, q, u32(p.id()) * 4) = peace_grudge;
	if (!(humans & bit(p.id()))) p.unknown_bb0()[u32(q)] = static_cast<int32_t>(call_virtual(c, p.addr, Player::eight));
	recompute_trade(c, q, p.id());
	const int32_t screen = screen_player(c);
	if (p.id() != screen && q != screen && (screen_knows(c, screen, p.id()) || screen_knows(c, screen, q))) {
		text_param(c, 0, formal_name(c, p));
		text_param(c, 1, formal_name(c, player_at(c, q)));
		summary(c, globals::str_makepeace);
	}

	// A military unit of `enemy`'s in k's territory that k sees, whose deal
	// of a pact `holder` has with k is broken.
	const auto break_pact = [&](int32_t k, int32_t enemy, const Player& holder, Field<int32_t> broken) {
		for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
			const Unit u = unit_at(c, i);
			if (!u || seen_owner(c, u, k, true) != enemy) continue;
			if (!direct<units::is_visible_to>(c, u, k, 1) || !military(c, u) || territory_of(c, u) != k) continue;
			if (direct<deal_holds>(c, holder, k, item_treaty, item_pact))
				broken += 1;
			direct<cancel_pact>(c, holder, k, item_treaty, item_pact, true);
			return;
		}
	};
	const auto pact = [](uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); };
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (k == p.id() || k == q || !in_game_id(c, player_id(c, k))) continue;
		const Player other = player_at(c, q);
		if (p.alliances()[u32(q)] & bit(k)) {
			if (direct<deal_holds>(c, p, k, item_alliance, q))
				relation(c, globals::players_relations_2, k, p.id()) += 1;
			direct<cancel_pact>(c, p, k, item_alliance, q, true);
		} else if (others<uint32_t>(c, globals::players_alliances, q, u32(p.id()) * 4) & bit(k)) {
			if (direct<deal_holds>(c, other, k, item_alliance, p.id()))
				player_at(c, k).relations()[u32(q)][relation_peace_broken] += 1;
			direct<cancel_pact>(c, other, k, item_alliance, p.id(), true);
		}
		// The third's war with q and its relation with q are read through
		// its address, as the original keeps pointers to them in the loop.
		const Player third = player_at(c, k);
		if (pact(p.treaties()[u32(k)]) && third.at_war()[u32(q)])
			break_pact(k, q, p, relation(c, globals::players_relations_2, k, p.id()));
		if (pact(other.treaties()[u32(k)]) && others<uint8_t>(c, globals::players_at_war, k, u32(p.id())))
			break_pact(k, p.id(), other, third.relations()[u32(q)][relation_peace_broken]);
	}
	const Player other = player_at(c, q);
	call_method(c, civ3_player_recompute_landmasses, other.addr, {1});
	call_virtual(c, p.addr, Player::slot_44, {1});
	if (!human(c, player_id(c, q))) call_method(c, civ3_player_ai_expire_deals, other.addr);
	if (!human(c, p.id())) call_virtual(c, p.addr, Player::slot_70);
}

} // namespace civ3::players

CIV3_ADAPTER(player_check_contact, civ3::players::check_contact);
CIV3_ADAPTER(player_make_contact, civ3::players::make_contact);
CIV3_ADAPTER(player_declare_war, civ3::players::declare_war);
CIV3_ADAPTER(player_cancel_deals, civ3::players::cancel_deals);
CIV3_ADAPTER(player_make_peace, civ3::players::make_peace);
