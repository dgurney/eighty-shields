// The AI's negotiations (civ3/include/civ3/game/player.h): its trades and
// treaties with the other AIs each turn, the end and renewal of its deals,
// its proposals and demands to a person, and its warnings to a person's units
// in its territory. These are the player vtable's slots 0x70 to 0x80 and 0xa0
// and the functions they and the start of its turn call.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player; the hand-written code
// does the same, as the tester keeps them apart. Its calls are at the depths
// of the original's where it passes the address of a local (the deals'
// lists), else at its entry esp.

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/tech.h"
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
#include "civ3/override.h"

#include <climits>
#include <utility>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(resource_is_tradable);
CIV3_RECOMPILED(mp_unlock_technology);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(diplomacy_form_do_diplomacy);
CIV3_RECOMPILED(mp_send_relation);
CIV3_RECOMPILED(mp_send_diplomacy);
CIV3_HAND_WRITTEN(player_queue_ai_deal);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(player_can_import_from);
CIV3_RECOMPILED(player_ai_map_value);
CIV3_RECOMPILED(player_ai_tech_value);
CIV3_HAND_WRITTEN(flavors_affinity);
CIV3_HAND_WRITTEN(count_bits);
CIV3_RECOMPILED(mp_send_end_deal_item);

namespace {

using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TripleList;
using civ3::TripleNode;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The contact's bit of units of the other's that it has seen come into its
// territory (begin_turn's contact_new), which the warning and the threat
// clear.
constexpr uint32_t contact_new = 4;
// The diplomacy screen's modes: the warning about a unit near a city, and
// the threat.
constexpr uint32_t screen_warning = 7, screen_threat = 8;
// The unit abilities: hidden nationality, [guess: a bombard of no harm] and
// [guess: a unit that counts as military].
constexpr int32_t hidden_nationality = 0x11, harmless_bombard = 3, military_ability = 0x10;
// The meeting's: the contact's bit of a meeting it holds at the start of
// its turn, and the wait before the next meeting with a person.
constexpr uint32_t contact_meeting = 2;
constexpr int32_t meeting_wait = 0x20;
// A deal's items: peace, a map, communications, a luxury, gold (of
// sub-kind 0 a sum a turn, 1 a lump), a tech and a unit.
constexpr int32_t item_peace = 0, item_map = 3, item_communications = 4, item_strategic = 5, item_luxury = 6, item_gold = 7,
                  item_tech = 8, item_unit = 0xa;
constexpr int32_t gold_a_turn = 0, gold_lump = 1;
// The turns a sum a turn is paid over, by which a lump is cut into it.
constexpr int32_t deal_turns = 20;
// The proposals' kinds for the diplomacy screen: a luxury, a tech, a map
// and communications, and the kind of one forced on the meeting.
constexpr uint32_t proposal_luxury = 0xf, proposal_tech = 0xe, proposal_map = 0x12, proposal_communications = 0x14,
                   proposal_forced = 1;
// A GOOD record's bytes.
constexpr uint32_t good_size = 0x5c;
// The network's pending deal (mp_pending_deal, as begin_turn fills it).
constexpr uint32_t pending_kind = 4, pending_amount = 8, pending_from = 0xc, pending_flags = 0x10,
                   pending_list_a = 0x14, pending_list_b = 0x24;
// The proposal's frame: its two lists and the communications' third
// player, whose addresses it passes on, below the entry esp. Here and in
// the proposals below, the locals are at the original's places, and the
// calls below its frame.
constexpr uint32_t propose_depth = 0x40, propose_first_at = 0x1c, propose_second_at = 0x2c,
                   propose_third_at = 0x30;
// The proposals' frames: the depth of their calls, and the locals whose
// addresses go to the AI's makeweights (what it has, what it needs, gold
// and a tech), below the entry esp, or the argument slot of the other
// player (above it), which each uses for one of them.
constexpr uint32_t other_slot = 0xc;
constexpr uint32_t luxury_depth = 0x20, luxury_have_at = 8, luxury_gold_at = 4;
constexpr uint32_t tech_depth = 0x24, tech_need_at = 0x1c, tech_have_at = 0xc, tech_gold_at = 8;
constexpr uint32_t map_depth = 0x14, map_need_at = 0xc, map_tech_at = 8, map_gold_at = 4;
constexpr uint32_t talk_depth = 0x20, talk_have_at = 0x1c, talk_tech_at = 0x10, talk_gold_at = 0xc;
// The demand of tribute's frame (its sum, what it is worth and a tech,
// whose addresses go to the tech's makeweight), what it is worth, and its
// gold at most.
constexpr uint32_t tribute_depth = 0x30, tribute_sum_at = 0x1c, tribute_need_at = 0x18, tribute_tech_at = 4;
constexpr int32_t tribute_worth = 20, tribute_gold_most = 100;
// The trades' frame: its two lists, whose addresses go to the deals' calls,
// below the entry esp.
constexpr uint32_t negotiate_depth = 0x74, negotiate_ours_at = 0x2c, negotiate_theirs_at = 0x3c;
// The relation field that a trade counts up [guess: the trades made].
constexpr uint32_t relation_trades = 10;
// A deal's treaties (item_treaty's sub-kinds) and the alliance and embargo
// against a third player.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2;
constexpr int32_t treaty_peace = 0, treaty_pact = 1, treaty_passage = 2;
// The treaties' frame (its deal), the alliances' peace's and the expiry's
// (its two lists of an offer), below the entry esp.
constexpr uint32_t treaties_depth = 0x60, treaties_deal_at = 0x3c;
constexpr uint32_t alliance_peace_depth = 0x50, alliance_peace_check_depth = 0x48, alliance_peace_deal_at = 0x1c;
constexpr uint32_t expire_depth = 0x6c, expire_a_at = 0x1c, expire_b_at = 0x2c;
// The power rank's top (unknown_24's), the war weariness's count below
// which a war counts as young, the game's flags that make peace likelier
// (Game::flags), and the mood in which
// it treats with no one.
constexpr int32_t rank_top = 0x20, weary_war = 0x3c, mood_hostile = 4;
constexpr uint8_t peace_easier = 0x16;
// The answer of slot 0x94 that accepts a deal, the
// preference that ends every deal with a person at its turn [guess], and
// the diplomacy screen's kinds of a deal offered anew: refused by the AI as
// it was, accepted, and peace.
constexpr int32_t answer_accept = 0x24;
constexpr uint32_t preference_renew_all = 0x8000000, renewal_refused = 5, renewal_offered = 0x20, renewal_peace = 6;
// The value the AIs' searches for the cheapest item start from.
constexpr int32_t dear = 9999;
// The warning's distance of a unit that is not military, by which it counts
// less, and the distance above every other.
constexpr int32_t civilian_shift = 4, far = 9999;

// The frames of what the diplomacy screen asks the AI for: the depths of
// their calls, and the locals whose addresses go to the AI's makeweights
// and to its answer to a deal, below the entry esp, or the argument slots
// (above it) that the originals use for them.
constexpr uint32_t loan_depth = 0x14, loan_have_slot = 0xc, loan_need_slot = 0x10, loan_gold_slot = 0x14;
constexpr uint32_t passage_depth = 0x10, peace_terms_depth = 0x18;
constexpr uint32_t make_up_depth = 0x44, make_up_sum_at = 0x30, make_up_limit_at = 0x2c, make_up_shortfall_at = 0x28,
                   make_up_lasting_at = 0x20, make_up_lump_at = 0x1c, make_up_a_turn_slot = 0xc;
// The treasury below which it lends nothing: 16 a city, and the least it
// lends.
constexpr int32_t loan_reserve_per_city = 16, loan_least = 0x19;
// The answer of slot 0x94 to a deal it will not hear of, and a deal's item
// of a city.
constexpr int32_t answer_never = 0x28, item_city = 9;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
int32_t player_id(const Cpu& c, int32_t q) { return Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size); }
bool in_game(const Cpu& c, int32_t q) { return (civ3::the_game(c).player_bits() & bit(player_id(c, q))) != 0; }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
civ3::biq::UnitType type_of(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + (u32(x) & 0xFFFF) / 2) & 0xFFFF;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* where) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, where);
	return a % b;
}

// The list emptied as the game does it inline: each node deleted through its
// vtable, then the list's fields zeroed.
void clear(Cpu& c, uint32_t depth, const TripleList& list) {
	for (uint32_t node = list.head().get(); node;) {
		const uint32_t next = TripleNode{c.mem, node}.next().get();
		civ3::virtual_at(c, depth, node, 0, {1});
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}
void append(Cpu& c, uint32_t depth, const TripleList& list, int32_t kind, int32_t sub_kind, int32_t amount) {
	civ3::direct_at<civ3::triple_list::append>(c, depth, list, kind, sub_kind, amount);
}
int32_t treasury(const Player& p) { return static_cast<int32_t>(u32(p.gold_key()) + u32(p.gold_rest())); }
// A node put at the head of the list, as the game inlines it where it adds
// a right of passage to a deal (triple_list_append's node, linked first).
void prepend(Cpu& c, uint32_t depth, const TripleList& list, int32_t kind, int32_t sub_kind, int32_t amount) {
	const uint32_t node = civ3::direct_at<civ3::crt::operator_new>(c, depth, uint32_t{sizeof(TripleNode::Layout)}).addr;
	const TripleNode n{c.mem, node};
	if (node) {
		n.vtable() = civ3::globals::triple_node_vtable;
		n.next() = nullptr;
		n.prev() = nullptr;
		n.item()[0] = kind;
		n.item()[1] = sub_kind;
		n.item()[2] = amount;
	}
	if (const uint32_t head = list.head().get()) {
		TripleNode{c.mem, head}.prev().set(node);
		n.next().set(head);
		list.head().set(node);
	} else {
		list.head().set(node);
		list.tail().set(node);
	}
	list.count() = list.count() + 1;
}
// A deal's list, empty, as its constructor leaves it.
TripleList new_list(const Cpu& c, uint32_t at) {
	const TripleList list{c.mem, at};
	list.vtable() = civ3::globals::triple_list_vtable;
	list.count() = 0;
	list.head() = nullptr;
	list.tail() = nullptr;
	return list;
}
int32_t crt_rand(Cpu& c, uint32_t depth) { return static_cast<int32_t>(civ3::call_at(c, depth, civ3_rand)); }
// One chance in n of the C runtime's rand, as the original tests its
// remainder's low word.
bool one_in(Cpu& c, uint32_t depth, int32_t n) { return static_cast<int16_t>(crt_rand(c, depth) % n) == 0; }
bool lists(const TripleList& first, const TripleList& second) { return first.addr != 0 && second.addr != 0; }

// The value it needs for what it gives other, marked up with haggling and
// by its attitude; then the tech and gold of other's that make up what it
// gets (have) to that (need), which it adds to its demands.
int32_t markup(Cpu& c, uint32_t depth, Player p, int32_t other, int32_t value, bool haggle, bool by_attitude) {
	return civ3::direct_at<civ3::players::ai_adjust_value>(c, depth, p, other, value, haggle, by_attitude);
}
void add_tech(Cpu& c, uint32_t depth, Player p, int32_t other, uint32_t tech, uint32_t have, uint32_t need) {
	civ3::direct_at<civ3::players::tech_to_make_up>(c, depth, p, other, tech, have, need, true);
}
void add_gold(Cpu& c, uint32_t depth, Player p, int32_t other, uint32_t gold, uint32_t have, uint32_t need, bool a_turn) {
	using civ3::gaddr;
	civ3::direct_at<civ3::players::ai_add_gold>(c, depth, p, other, gaddr<int32_t>(gold), gaddr<int32_t>(have), gaddr<int32_t>(need),
	                                            true, a_turn);
}

// A map proposal (propose_map_0, propose_map_1): its map and the other's
// map of the sub-kind, where both value the other's, and the tech and gold
// of the other's that make up its markup.
bool propose_map(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude,
                 int32_t sub_kind) {
	constexpr uint32_t depth = map_depth;
	if (!civ3::direct_at<civ3::players::can_trade_maps>(c, depth, p, other)) return false;
	const uint32_t entry = c.esp;
	Field<int32_t> have{c.mem, entry + other_slot}, need{c.mem, entry - map_need_at},
		tech{c.mem, entry - map_tech_at}, gold{c.mem, entry - map_gold_at};
	have = static_cast<int32_t>(civ3::virtual_at(c, depth, p.addr, Player::map_value, {u32(other), u32(sub_kind)}));
	const int32_t theirs = static_cast<int32_t>(
		civ3::method_at(c, depth, civ3_player_ai_map_value, player_at(c, other).addr, {u32(p.id()), u32(sub_kind)}));
	need = theirs;
	if (have == 0 || theirs == 0) return false;
	need = markup(c, depth, p, other, theirs, haggle, by_attitude);
	tech = -1;
	gold = 0;
	add_tech(c, depth, p, other, tech.addr, have.addr, need.addr);
	add_gold(c, depth, p, other, gold.addr, have.addr, need.addr, false);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_map, sub_kind, 0);
		append(c, depth, first, item_map, sub_kind, 0);
		if (tech != -1) append(c, depth, first, item_tech, tech, 0);
		if (gold > 0) append(c, depth, first, item_gold, gold_lump, gold);
	}
	return true;
}

// Whether `who` can research the tech, as the original tests all of eax.
bool researchable(Cpu& c, uint32_t depth, Player who, int32_t tech) {
	civ3::direct_at<civ3::players::can_research>(c, depth, who, tech);
	return c.eax != 0;
}
// The GOOD record i, and whether it is a luxury.
uint32_t good_at(const Cpu& c, int32_t i) {
	return Field<uint32_t>(c.mem, civ3::globals::scenario_goods) + u32(i) * good_size;
}
bool luxury(Cpu& c, uint32_t depth, int32_t i) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_resource_is_luxury, good_at(c, i))) != 0;
}
bool can_export_good(Cpu& c, uint32_t depth, Player p, int32_t other, int32_t good) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_can_import_from, p.addr,
	                                            {u32(other), u32(good), 1, 1, 1})) != 0;
}
bool knows(const Cpu& c, int32_t q, int32_t third) {
	return (Field<uint32_t>(c.mem, civ3::globals::players_contact + u32(q) * player_size + u32(third) * 4) &
	        Player::has_contact) != 0;
}

// The end of a warning or a threat toward q: in a network game where either
// is a person, its contact's bit of new units cleared on all machines, else
// here.
void clear_contact_new(Cpu& c, Player p, int32_t q) {
	if (multiplayer(c) && (human(c, p.id()) || human(c, player_id(c, q)))) {
		civ3::call_method(c, civ3_mp_send_diplomacy, civ3::globals::mp_object, {u32(p.id()), u32(q), contact_new, 1});
		return;
	}
	p.contact()[u32(q)] &= ~contact_new;
}

} // namespace

namespace civ3::players {

// Slot 0x80: negotiate_with each AI in the game it has contact with, from
// the one after the game's turn modulo the players' count (last_player),
// which it reads again after each.
void negotiate_all(Cpu& c, Player p) {
	const int32_t start = remainder(c, the_game(c).turn(), the_game(c).last_player(), "player_negotiate_all");
	for (int32_t i = 0; i < the_game(c).last_player(); ++i) {
		const int32_t q = remainder(c, i + start, the_game(c).last_player(), "player_negotiate_all") + 1;
		if (q == p.id() || !in_game(c, q) || human(c, player_id(c, q)) || !(p.contact()[u32(q)] & Player::has_contact))
			continue;
		call_virtual(c, p.addr, Player::negotiate_with, {u32(q)});
	}
}

// The warning to a person q about its units in its territory: of the
// units of q's it sees on its own tiles, the one nearest a city of its (a
// unit that is not military counts 16 times as far), whose city's id the
// diplomacy screen's warning names for the screen's person. Then the
// contact's bit of new units cleared.
void warn_intruder(Cpu& c, Player p, int32_t q) {
	if (human(c, player_id(c, q))) {
		int32_t best = far;
		uint32_t city = 0;
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u{c.mem, units.object(i)};
			if (!u || !direct<units::is_visible_to>(c, u, p.id(), 0)) continue;
			const int32_t id = p.id();
			const int32_t owner =
				direct<units::has_ability>(c, u, hidden_nationality) && id != -1 && id != 0 && id != u.owner() ? 0 : u.owner();
			if (owner != q) continue;
			const Map map = the_map(c);
			const Tile tile = direct<map::tile>(c, map, static_cast<int32_t>(tile_index(map, u.x(), u.y())));
			if ((call_virtual(c, tile.addr, Tile::get_territory) & 0xFF) != u32(p.id())) continue;
			const uint32_t nearest = call(c, civ3_find_nearest_city,
			                              {u32(u.x()), u32(u.y()), u32(p.id()), 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0});
			if (!nearest) continue;
			int32_t distance = Field<int32_t>(c.mem, globals::nearest_city_distance);
			// A bombard counts whether or not it is harmless, but the original
			// asks which before and after the ability of military units.
			const auto bombards = [&](bool harmless) {
				return type_of(c, u.type()).bombard_strength() > 0 &&
				       direct<units::has_ability>(c, u, harmless_bombard) == harmless;
			};
			const bool military = direct<units::attack_strength>(c, u) > 0 || direct<units::defence_strength>(c, u) > 0 ||
			                      bombards(false) || direct<units::has_ability>(c, u, military_ability) || bombards(true);
			if (!military) distance = static_cast<int32_t>(u32(distance) << civilian_shift);
			if (distance < best) {
				best = distance;
				city = nearest;
			}
		}
		if (city && q == screen_player(c))
			call_method(c, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
			            {screen_warning, u32(City{c.mem, city}.id()), u32(p.id()), 1, 0, 1, 0, 0});
	}
	clear_contact_new(c, p, q);
}

// The threat to a person q: q's count of threats (its relation 18 toward
// it) up by one, on all machines in a network game, the diplomacy screen's
// threat for the screen's person, and the contact's bit of new units
// cleared.
void threaten_intruder(Cpu& c, Player p, int32_t q) {
	if (human(c, player_id(c, q))) {
		Field<int32_t> threats{c.mem, (globals::players_relations + 4 * 18) + u32(q) * player_size + u32(p.id()) * 19 * 4};
		if (multiplayer(c)) {
			call_method(c, civ3_mp_send_relation, globals::mp_object,
			            {u32(q), u32(p.id()), Player::threats, u32(threats) + 1});
		} else {
			threats = static_cast<int32_t>(u32(threats) + 1);
		}
		if (q == screen_player(c))
			call_method(c, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
			            {screen_threat, 0, u32(p.id()), 1, 0, 1, 0, 0});
	}
	clear_contact_new(c, p, q);
}

// A luxury proposal to other: of the luxuries other could export, the one
// other values least (but above 0) on the second list; of its own, the one
// it values least above what other's markup needs short of other's
// treasury, on the first, with gold a turn that makes up the rest.
bool propose_luxury(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	constexpr uint32_t depth = luxury_depth;
	const Player them = player_at(c, other);
	int32_t cheapest = dear, theirs = -1;
	for (int32_t i = 0; i < Field<int32_t>(c.mem, globals::scenario_good_count); ++i) {
		if (!luxury(c, depth, i) || !can_export_good(c, depth, them, p.id(), i)) continue;
		const int32_t v = direct_at<luxury_value>(c, depth, them, i, true, false);
		if (v > 0 && v < cheapest) {
			cheapest = v;
			theirs = i;
		}
	}
	if (theirs == -1) return false;
	const uint32_t entry = c.esp;
	Field<int32_t> need{c.mem, entry + other_slot}, have{c.mem, entry - luxury_have_at},
		gold{c.mem, entry - luxury_gold_at};
	need = cheapest;
	need = markup(c, depth, p, other, cheapest, haggle, by_attitude);
	cheapest = dear;
	int32_t ours = -1;
	for (int32_t i = 0; i < Field<int32_t>(c.mem, globals::scenario_good_count); ++i) {
		if (!luxury(c, depth, i) || !can_export_good(c, depth, p, other, i)) continue;
		const int32_t v = direct_at<luxury_value>(c, depth, p, i, true, false);
		if (v > 0 && v > static_cast<int32_t>(u32(need) - u32(them.gold_rest()) - u32(them.gold_key())) && v < cheapest) {
			cheapest = v;
			ours = i;
		}
	}
	if (ours == -1) return false;
	have = cheapest;
	gold = 0;
	add_gold(c, depth, p, other, gold.addr, have.addr, need.addr, true);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_luxury, theirs, 0);
		append(c, depth, first, item_luxury, ours, 0);
		const int32_t turns = gold / deal_turns + (gold % deal_turns > 0 ? 1 : 0);
		if (turns > 0) append(c, depth, first, item_gold, gold_a_turn, turns);
	}
	return true;
}

// A tech proposal to other: of its techs that other can research and
// whose flavours suit it, the one other values least (or other's current
// research once it has one) where it would trade it to other (slot 0xa4),
// on the second list; the tech and gold of other's that make up its markup
// on the first.
bool propose_tech(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	constexpr uint32_t depth = tech_depth;
	const uint32_t entry = c.esp;
	Field<int32_t> need{c.mem, entry - tech_need_at}, have{c.mem, entry - tech_have_at},
		gold{c.mem, entry - tech_gold_at}, tech{c.mem, entry + other_slot};
	have = 0;
	need = 0;
	int32_t cheapest = dear, best = -1;
	const Player them = player_at(c, other);
	Field<int32_t> research{c.mem, globals::players_research + u32(other) * player_size};
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
		if (!direct_at<has_tech>(c, depth, p, t) || !researchable(c, depth, them, t)) continue;
		const auto techs = Ptr<biq::Tech>(c.mem, globals::scenario_techs);
		const auto civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())];
		const int32_t affinity = static_cast<int32_t>(method_at(c, depth, civ3_flavors_affinity,
		                                                        civ3::the_scenario(c).flavors().get(),
		                                                        {techs[u32(t)].flavours(), civ.flavours()}));
		if (affinity < Field<int32_t>(c.mem, globals::tech_trade_flavor_min)) continue;
		if (best != -1 && research == t) continue;
		const int32_t v = static_cast<int32_t>(method_at(c, depth, civ3_player_ai_tech_value, them.addr, {u32(t), 0, 0}));
		if (!static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::would_trade_tech, {u32(t), u32(other)}))) continue;
		if (v < cheapest || research == best) {
			cheapest = v;
			best = t;
		}
	}
	if (best == -1) return false;
	need = static_cast<int32_t>(u32(need) + u32(cheapest));
	need = markup(c, depth, p, other, need, haggle, by_attitude);
	tech = -1;
	gold = 0;
	add_tech(c, depth, p, other, tech.addr, have.addr, need.addr);
	add_gold(c, depth, p, other, gold.addr, have.addr, need.addr, false);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_tech, best, 0);
		if (tech != -1) append(c, depth, first, item_tech, tech, 0);
		if (gold > 0) append(c, depth, first, item_gold, gold_lump, gold);
	}
	return true;
}

bool propose_map_0(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	return propose_map(c, p, first, second, other, haggle, by_attitude, 0);
}
bool propose_map_1(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	return propose_map(c, p, first, second, other, haggle, by_attitude, 1);
}

// A proposal of communications to other: the first player in the game it
// has contact with and other has not, whose value it marks up, on the
// second list and in `third`; the first that other has contact with and it
// has not, and the tech and gold of other's that make up the rest, on the
// first.
bool propose_communications(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle,
                            bool by_attitude, gaddr<int32_t> third) {
	constexpr uint32_t depth = talk_depth;
	if (!direct_at<can_trade_communications>(c, depth, p, other)) return false;
	const uint32_t entry = c.esp;
	Field<int32_t> have{c.mem, entry - talk_have_at}, need{c.mem, entry + other_slot},
		tech{c.mem, entry - talk_tech_at}, gold{c.mem, entry - talk_gold_at};
	have = 0;
	need = 0;
	int32_t ours = 1;
	for (;; ++ours) {
		if (ours >= int32_t{Player::count}) return false;
		if (in_game(c, ours) && ours != p.id() && ours != other && (p.contact()[u32(ours)] & Player::has_contact) &&
		    !knows(c, other, ours))
			break;
	}
	need = static_cast<int32_t>(u32(need) + u32(direct_at<communications_value>(c, depth, player_at(c, other), ours)));
	need = markup(c, depth, p, other, need, haggle, by_attitude);
	int32_t theirs = -1;
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (in_game(c, r) && r != p.id() && r != other && knows(c, other, r) &&
		    !(p.contact()[u32(r)] & Player::has_contact)) {
			theirs = r;
			have = static_cast<int32_t>(u32(have) + u32(direct_at<communications_value>(c, depth, p, r)));
			break;
		}
	}
	tech = -1;
	gold = 0;
	add_tech(c, depth, p, other, tech.addr, have.addr, need.addr);
	add_gold(c, depth, p, other, gold.addr, have.addr, need.addr, false);
	if (have < need) return false;
	if (lists(first, second) && third.addr) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_communications, ours, 0);
		if (theirs != -1) append(c, depth, first, item_communications, theirs, 0);
		if (tech != -1) append(c, depth, first, item_tech, tech, 0);
		if (gold > 0) append(c, depth, first, item_gold, gold_lump, gold);
		Field<int32_t>(c.mem, third.addr) = ours;
	}
	return true;
}

// The AI's proposal to a person q (C3X's names it otherwise): a luxury, a
// tech, a map of each kind or communications, the first that it can make
// (and but for a forced one, with chances of a half, a quarter, a third
// and a half, the communications with a draw that changes nothing), which
// goes to the hotseat queue, the screen's person (through the diplomacy
// screen, or in a network game the pending deal), then a wait before the
// next meeting. Whether it made one.
bool propose(Cpu& c, Player p, int32_t q, uint32_t forced) {
	constexpr uint32_t depth = propose_depth;
	const uint32_t entry = c.esp;
	const TripleList first = new_list(c, entry - propose_first_at), second = new_list(c, entry - propose_second_at);
	const bool asked = static_cast<uint8_t>(forced) != 0;
	const bool haggle = !asked;
	const auto offline = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) == 0; };
	const auto done = [&](bool made) {
		clear(c, depth, second);
		clear(c, depth, first);
		return made;
	};
	const auto deliver = [&](uint32_t kind, uint32_t amount) {
		if (asked) kind = proposal_forced;
		if (human(c, player_id(c, q)) && the_game(c).is_offline_mp()) {
			method_at(c, depth, civ3_player_queue_ai_deal, player_at(c, q).addr,
			          {kind, amount, u32(p.id()), forced, 0, 0, second.addr, first.addr});
		} else if (q == screen_player(c)) {
			if (!offline()) {
				const uint32_t pending = globals::mp_pending_deal;
				if (!Field<uint8_t>(c.mem, pending)) {
					Field<uint8_t>(c.mem, pending) = 1;
					Field<uint32_t>(c.mem, pending + pending_amount) = amount;
					Field<int32_t>(c.mem, pending + pending_from) = p.id();
					Field<uint8_t>(c.mem, pending + pending_flags) = static_cast<uint8_t>(forced);
					Field<uint32_t>(c.mem, pending + pending_kind) = kind;
					Field<uint8_t>(c.mem, pending + pending_flags + 1) = 0;
					Field<uint8_t>(c.mem, pending + pending_flags + 2) = 0;
					const TripleList to_a{c.mem, pending + pending_list_a}, to_b{c.mem, pending + pending_list_b};
					clear(c, depth, to_a);
					clear(c, depth, to_b);
					for (const auto& [from, to] : {std::pair{second, to_a}, std::pair{first, to_b}})
						for (uint32_t node = from.head().get(); node; node = TripleNode{c.mem, node}.next().get()) {
							const TripleNode n{c.mem, node};
							append(c, depth, to, n.item()[0], n.item()[1], n.item()[2]);
						}
				}
			} else {
				method_at(c, depth, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
				          {kind, amount, u32(p.id()), forced, 0, 0, second.addr, first.addr});
			}
		}
		p.unknown_b30()[u32(q)] = meeting_wait;
		return done(true);
	};
	if (direct_at<propose_luxury>(c, depth, p, first, second, q, haggle, offline()) && (asked || one_in(c, depth, 2)))
		return deliver(proposal_luxury, 0);
	if (direct_at<propose_tech>(c, depth, p, first, second, q, haggle, offline()) && (asked || one_in(c, depth, 4)))
		return deliver(proposal_tech, 0);
	if (direct_at<propose_map_1>(c, depth, p, first, second, q, haggle, offline()) && (asked || one_in(c, depth, 3)))
		return deliver(proposal_map, 0);
	if (direct_at<propose_map_0>(c, depth, p, first, second, q, haggle, offline()) && (asked || one_in(c, depth, 2)))
		return deliver(proposal_map, 0);
	Field<int32_t> third{c.mem, entry - propose_third_at};
	if (direct_at<propose_communications>(c, depth, p, first, second, q, haggle, offline(), gaddr<int32_t>{third.addr})) {
		if (!asked) crt_rand(c, depth);
		return deliver(proposal_communications, u32(third));
	}
	return done(false);
}

// The AI's demand of tribute from q (C3X's Leader_demand_items), as the
// start of its turn makes it: worth 20 at most, the communications with the
// player q has contact with and it has not that it values most, its best
// valued strategic resource and luxury that q could export, a tech of q's,
// q's map (of sub-kind 1 where it values it, else 0) and gold, each while
// the sum falls short of 20, the gold up to 100 and the rest of the
// shortfall's twentieth of what q has beyond it. The items go to `demands`
// (and `cleared` is emptied) where both lists are given. Whether anything
// is demanded.
bool demand_tribute(Cpu& c, Player p, TripleList demands, TripleList cleared, int32_t q) {
	constexpr uint32_t depth = tribute_depth;
	const uint32_t entry = c.esp;
	Field<int32_t> sum{c.mem, entry - tribute_sum_at}, need{c.mem, entry - tribute_need_at},
		tech{c.mem, entry - tribute_tech_at};
	sum = 0;
	need = tribute_worth;
	int32_t third = -1;
	if (direct_at<can_trade_communications>(c, depth, p, q) && sum < need) {
		int32_t best = 0, found = -1;
		for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
			if (!in_game(c, r) || r == p.id() || r == q || !knows(c, q, r) || (p.contact()[u32(r)] & Player::has_contact))
				continue;
			const int32_t v = direct_at<communications_value>(c, depth, p, r);
			if (v > best) {
				best = v;
				found = r;
			}
		}
		if (found != -1) {
			third = found;
			sum = static_cast<int32_t>(u32(sum) + u32(best));
		}
	}
	// The best valued resource of a kind that q could export.
	const auto best_good = [&](bool strategic, int32_t& good) {
		if (sum >= need) return;
		int32_t best = 0, found = -1;
		for (int32_t i = 0; i < Field<int32_t>(c.mem, globals::scenario_good_count); ++i) {
			const bool kind = static_cast<uint8_t>(method_at(
				c, depth, strategic ? civ3_resource_is_strategic : civ3_resource_is_luxury, good_at(c, i))) != 0;
			if (!kind || !can_export_good(c, depth, p, q, i)) continue;
			const int32_t v = strategic ? direct_at<strategic_value>(c, depth, p, i, true, false)
			                            : direct_at<luxury_value>(c, depth, p, i, true, false);
			if (v > best) {
				best = v;
				found = i;
			}
		}
		if (found != -1) {
			good = found;
			sum = static_cast<int32_t>(u32(sum) + u32(best));
		}
	};
	int32_t strategic = -1, luxury = -1;
	best_good(true, strategic);
	best_good(false, luxury);
	tech = -1;
	add_tech(c, depth, p, q, tech.addr, sum.addr, need.addr);
	bool map_0 = false, map_1 = false;
	if (direct_at<can_trade_maps>(c, depth, p, q) && sum < need) {
		int32_t v = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::map_value, {u32(q), 1}));
		if (v > 0) {
			map_1 = true;
		} else {
			v = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::map_value, {u32(q), 0}));
			if (v > 0) map_0 = true;
		}
		if (map_0 || map_1) sum = static_cast<int32_t>(u32(sum) + u32(v));
	}
	int32_t gold = 0;
	if (sum < need) {
		const int32_t shortfall = static_cast<int32_t>(u32(need) - u32(sum));
		const int32_t has = static_cast<int32_t>(
			u32(Field<int32_t>(c.mem, globals::players_gold_rest + u32(q) * player_size)) +
			u32(Field<int32_t>(c.mem, globals::players_gold_key + u32(q) * player_size)));
		gold = has > shortfall
		           ? static_cast<int32_t>(u32(static_cast<int32_t>(u32(has) - u32(shortfall)) / deal_turns) + u32(shortfall))
		           : has;
		if (gold >= tribute_gold_most) gold = tribute_gold_most;
		sum = static_cast<int32_t>(u32(sum) + u32(gold));
	}
	if (sum == 0) return false;
	if (lists(demands, cleared)) {
		clear(c, depth, demands);
		clear(c, depth, cleared);
		if (third != -1) append(c, depth, demands, item_communications, third, 0);
		if (strategic != -1) append(c, depth, demands, item_strategic, strategic, 0);
		if (luxury != -1) append(c, depth, demands, item_luxury, luxury, 0);
		if (map_0) append(c, depth, demands, item_map, 0, 0);
		else if (map_1) append(c, depth, demands, item_map, 1, 0);
		if (tech != -1) append(c, depth, demands, item_tech, tech, 0);
		if (gold > 0) append(c, depth, demands, item_gold, gold_lump, gold);
	}
	return true;
}

// Slot 0x7c, its trades with q while at peace. First resources, one each
// way at a time, while either has one the other lacks: of those it could
// export the one it values most, and of q's the one q values most (where
// one side has none, gold 1 a turn takes its place, so long as the other
// already trades a resource both ways with it); both apply the deal.
// Then, while a round trades: the techs each has that the other can
// research and that it would trade (slot 0xa4), the one it values least
// each way, and the communications each has that the other lacks, valued
// both ways; the side that gets less makes up the gap with its map (q's
// value of its map, or its own of q's), then a lump of gold up to its
// treasury, then gold a turn up to its income less one; and the deal is
// made where each side's value is within the difficulty's margin of the
// other's: the techs given, the maps revealed, the gold moved, the gold a
// turn applied as a deal, and the contacts made. Last the maps of their
// territories, where they can trade maps.
void negotiate_with(Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = negotiate_depth;
	const uint32_t entry = c.esp;
	const TripleList ours_list = new_list(c, entry - negotiate_ours_at), theirs_list = new_list(c, entry - negotiate_theirs_at);
	const auto done = [&] {
		clear(c, depth, theirs_list);
		clear(c, depth, ours_list);
	};
	if (p.at_war()[u32(q)]) return done();
	const Player them = player_at(c, q);
	const auto goods = [&] { return Field<int32_t>(c.mem, globals::scenario_good_count).get(); };
	const auto strategic = [&](int32_t i) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, good_at(c, i))) != 0;
	};
	const auto good_value = [&](Player who, int32_t i) {
		return strategic(i) ? direct_at<strategic_value>(c, depth, who, i, true, false)
		                    : direct_at<luxury_value>(c, depth, who, i, true, false);
	};
	const auto item_of = [&](int32_t i) { return strategic(i) ? item_strategic : item_luxury; };
	const auto apply = [&] {
		direct_at<apply_trade>(c, depth, p, q, ours_list, theirs_list);
		direct_at<apply_trade>(c, depth, them, p.id(), theirs_list, ours_list);
	};
	for (;;) {
		int32_t ours = -1, theirs = -1, best_ours = 0, best_theirs = 0;
		for (int32_t i = 0; i < goods(); ++i) {
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, good_at(c, i)))) continue;
			if (can_export_good(c, depth, p, q, i)) {
				const int32_t v = good_value(p, i);
				if (v > best_ours) {
					ours = i;
					best_ours = v;
				}
			} else if (can_export_good(c, depth, them, p.id(), i)) {
				const int32_t v = good_value(them, i);
				if (v > best_theirs) {
					theirs = i;
					best_theirs = v;
				}
			}
		}
		if (ours == -1 && theirs == -1) break;
		if (ours == -1 && !direct_at<players::exchanges_resource_with>(c, depth, p, q))
			break;
		if (ours != -1 && theirs == -1 &&
		    !direct_at<players::exchanges_resource_with>(c, depth, them, p.id()))
			break;
		clear(c, depth, ours_list);
		clear(c, depth, theirs_list);
		if (ours == -1) append(c, depth, ours_list, item_gold, gold_a_turn, 1);
		else append(c, depth, ours_list, item_of(ours), ours, 0);
		if (theirs == -1) append(c, depth, theirs_list, item_gold, gold_a_turn, 1);
		else append(c, depth, theirs_list, item_of(theirs), theirs, 0);
		apply();
	}
	const auto income = [&](Player who) { return direct_at<compute_income>(c, depth, who); };
	Field<int32_t> their_key{c.mem, globals::players_gold_key + u32(q) * player_size},
		their_rest{c.mem, globals::players_gold_rest + u32(q) * player_size};
	bool traded;
	do {
		int32_t tech_in = -1, tech_out = -1, value_in = 0, value_out = 0;
		bool map_in = false, map_out = false;
		int32_t gold_in = 0, gold_out = 0, turns_in = 0, turns_out = 0;
		for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
			const auto consider = [&](Player has, Player lacks, int32_t& best, int32_t& value) {
				if (!direct_at<has_tech>(c, depth, has, t) || !researchable(c, depth, lacks, t)) return;
				const int32_t v = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::tech_value, {u32(t), 0, 0}));
				if (!static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::would_trade_tech, {u32(t), u32(q)}))) return;
				if (best == -1 || v < value) {
					best = t;
					value = v;
				}
			};
			consider(them, p, tech_in, value_in);
			consider(p, them, tech_out, value_out);
		}
		// What it gets (in) and gives (out).
		int32_t in = value_in, out = value_out;
		if (direct_at<can_trade_communications>(c, depth, p, q)) {
			for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
				if (!in_game(c, r) || r == p.id() || r == q) continue;
				if (knows(c, q, r) && !(p.contact()[u32(r)] & Player::has_contact))
					in = static_cast<int32_t>(u32(in) + u32(direct_at<communications_value>(c, depth, p, r)));
				if ((p.contact()[u32(r)] & Player::has_contact) && !knows(c, q, r))
					out = static_cast<int32_t>(u32(out) + u32(direct_at<communications_value>(c, depth, them, r)));
			}
		}
		const auto plus = [](int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); };
		const auto minus = [](int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); };
		const auto rest = [&] {
			// A lump of gold, then gold a turn, from the side that gives less.
			if (out < in) {
				gold_out = minus(in, out);
				if (gold_out >= treasury(p)) gold_out = treasury(p);
				out = plus(out, gold_out);
			} else if (out > in) {
				gold_in = minus(out, in);
				const int32_t has = plus(their_rest, their_key);
				if (gold_in >= has) gold_in = has;
				in = plus(in, gold_in);
			}
			if (out < in) {
				const int32_t gap = minus(in, out);
				turns_out = gap / deal_turns;
				if (turns_out >= minus(income(p), 1)) turns_out = minus(income(p), 1);
				const int32_t sum = static_cast<int32_t>(u32(turns_out) * deal_turns);
				out = plus(out, gap < sum ? gap : sum);
			} else if (out > in) {
				const int32_t gap = minus(out, in);
				turns_in = gap / deal_turns;
				if (turns_in >= minus(income(them), 1)) turns_in = minus(income(them), 1);
				const int32_t sum = static_cast<int32_t>(u32(turns_in) * deal_turns);
				in = plus(in, gap < sum ? gap : sum);
			}
		};
		if (direct_at<can_trade_maps>(c, depth, p, q) && out != in) {
			const auto map_value = [&](Player who, int32_t other) {
				return static_cast<int32_t>(method_at(c, depth, civ3_player_ai_map_value, who.addr, {u32(other), 0}));
			};
			if (out < in) {
				map_out = true;
				if (plus(map_value(them, p.id()), out) >= in) {
					out = in;
				} else {
					out = plus(out, map_value(them, p.id()));
					rest();
				}
			} else {
				map_in = true;
				const auto slot = [&] { return static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::map_value, {u32(q), 0})); };
				if (plus(slot(), in) >= out) {
					in = out;
				} else {
					in = plus(in, slot());
					rest();
				}
			}
		} else {
			rest();
		}
		const auto margin = [&] {
			return direct_at<civ3::game::ai_trade_margin>(c, depth, the_game(c));
		};
		if (static_cast<int32_t>(u32(margin()) * u32(in)) / 100 <= out ||
		    static_cast<int32_t>(u32(margin()) * u32(out)) / 100 <= in)
			break;
		traded = true;
		if (in > 0) {
			Field<int32_t> mine = p.relations()[u32(q)][relation_trades];
			mine = plus(mine, 1);
			Field<int32_t> theirs{c.mem, (globals::players_relations + 4 * 5) + u32(q) * player_size + u32(p.id()) * 19 * 4 +
			                                       (relation_trades - 5) * 4};
			theirs = plus(theirs, 1);
		}
		const auto give_tech = [&](int32_t tech, Player to, int32_t to_id) {
			if (tech == -1) return;
			import_at(c, depth, imports::OutputDebugStringA, {globals::str_tech_traded});
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
				traded = false;
				if (static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)))
					method_at(c, depth, civ3_mp_unlock_technology, globals::mp_object, {u32(to_id), u32(tech), 0, 1, 1});
			} else {
				direct_at<unlock_technology>(c, depth, to, tech, false, true, true);
			}
		};
		give_tech(tech_in, p, p.id());
		give_tech(tech_out, them, q);
		if (map_in) direct_at<reveal_map>(c, depth, them, p.id(), false);
		if (map_out) direct_at<reveal_map>(c, depth, p, q, false);
		if (gold_in > 0) {
			split_treasury(c, depth, their_key, their_rest, minus(plus(their_rest, their_key), gold_in));
			split_treasury(c, depth, p.gold_key(), p.gold_rest(), plus(plus(p.gold_rest(), gold_in), p.gold_key()));
		}
		if (gold_out > 0) {
			split_treasury(c, depth, p.gold_key(), p.gold_rest(), plus(minus(p.gold_rest(), gold_out), p.gold_key()));
			split_treasury(c, depth, their_key, their_rest, plus(plus(their_rest, their_key), gold_out));
		}
		if (turns_in > 0 || turns_out > 0) {
			clear(c, depth, ours_list);
			clear(c, depth, theirs_list);
			if (turns_in > 0) append(c, depth, ours_list, item_gold, gold_a_turn, turns_in);
			if (turns_out > 0) append(c, depth, theirs_list, item_gold, gold_a_turn, turns_out);
			apply();
		}
		if (direct_at<can_trade_communications>(c, depth, p, q)) {
			for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
				if (r == p.id() || r == q || !in_game(c, r)) continue;
				if (knows(c, q, r) && !(p.contact()[u32(r)] & Player::has_contact))
					direct_at<make_contact>(c, depth, p, r, true);
				if ((p.contact()[u32(r)] & Player::has_contact) && !knows(c, q, r))
					direct_at<make_contact>(c, depth, them, r, true);
			}
		}
	} while (traded);
	if (direct_at<can_trade_maps>(c, depth, p, q)) {
		direct_at<reveal_map>(c, depth, them, p.id(), true);
		direct_at<reveal_map>(c, depth, p, q, true);
	}
	done();
}

// Slot 0x70: its deals whose turn has come end. A deal is a record in both
// sides' `lists` toward each other: a header of the
// count of items and the turn it ends, then the items, its own record
// beside the other's, which it walks together. One ends where its turn
// has come and one side gives nothing, or between AIs once its turn has
// passed where its deal_ends says so: each item ends on its side (but a peace
// between two players in the game, which stays, and with it the rest of
// that side), on all machines in a network game. Toward a person, once its
// turn has passed, the AI weighs it again (slot 0x94): unless it holds
// peace (then only where either side has more than peace) and the AI
// would take it as it is, every item ends, and the person is offered it
// anew, or peace again, through the hotseat queue, the diplomacy screen or
// the network's pending deal; the other deals with that person wait.
void expire_deals(Cpu& c, Player p) {
	constexpr uint32_t depth = expire_depth;
	const uint32_t entry = c.esp;
	const TripleList offer_a = new_list(c, entry - expire_a_at), offer_b = new_list(c, entry - expire_b_at);
	const auto host = [&] { return static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)) != 0; };
	const auto remove = [&](const TripleList& list, uint32_t node) {
		return direct_at<triple_list::remove>(c, depth, list, TripleNode{c.mem, node}).addr;
	};
	const auto next = [&](uint32_t node) { return node ? TripleNode{c.mem, node}.next().get() : 0u; };
	const auto peace_item = [&](uint32_t node) {
		const TripleNode n{c.mem, node};
		return n.item()[0] == item_treaty && n.item()[1] == treaty_peace;
	};
	// An item of a deal ended on the side of `who` toward `other` (on all
	// machines in a network game, from `from` to `to`).
	const auto end_item = [&](Player who, int32_t other, int32_t from, int32_t to, uint32_t node) {
		const TripleNode n{c.mem, node};
		if (multiplayer(c)) {
			if (p.id() == screen_player(c) || (!human(c, p.id()) && host()))
				method_at(c, depth, civ3_mp_send_end_deal_item, globals::mp_object,
				          {u32(from), u32(to), u32(n.item()[0]), u32(n.item()[1]), u32(n.item()[2])});
		} else {
			direct_at<end_deal_item>(c, depth, who, other, n.item()[0], n.item()[1], n.item()[2]);
		}
	};
	bool peace = false;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (!in_game(c, k) || k == p.id()) continue;
		const TripleList theirs_list{c.mem, globals::players_lists + u32(k) * player_size + u32(p.id()) * uint32_t{sizeof(TripleList::Layout)}};
		const TripleList mine_list = p.lists()[u32(k)];
		uint32_t theirs = theirs_list.head().get(), mine = mine_list.head().get();
		bool renewed = false, refused = false;
		if (!theirs) continue;
		do {
			if (!mine) break;
			const int32_t turn = TripleNode{c.mem, mine}.item()[2], mine_count = TripleNode{c.mem, mine}.item()[1],
			              their_count = TripleNode{c.mem, theirs}.item()[1];
			const int32_t now = the_game(c).turn();
			const bool ends = (turn == now && (their_count == 0 || mine_count == 0)) ||
			                  (!human(c, p.id()) && !human(c, player_id(c, k)) && turn <= the_game(c).turn() &&
			                   static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::deal_ends, {theirs, mine, u32(k)})));
			if (ends) {
				theirs = remove(theirs_list, theirs);
				mine = remove(mine_list, mine);
				const auto stays = [&](uint32_t node) { return peace_item(node) && in_game(c, k) && in_game(c, p.id()); };
				for (int32_t n = their_count; n > 0; --n) {
					const bool keep = !stays(theirs);
					end_item(p, k, p.id(), k, theirs);
					theirs = keep ? remove(theirs_list, theirs) : 0;
				}
				for (int32_t n = mine_count; n > 0; --n) {
					const bool keep = !stays(mine);
					end_item(player_at(c, k), p.id(), k, p.id(), mine);
					mine = keep ? remove(mine_list, mine) : 0;
				}
			} else if (human(c, p.id()) || !human(c, player_id(c, k)) || renewed || turn > the_game(c).turn()) {
				for (int32_t n = static_cast<int32_t>(u32(their_count) + 1); n > 0; --n) theirs = next(theirs);
				for (int32_t n = static_cast<int32_t>(u32(mine_count) + 1); n > 0; --n) mine = next(mine);
			} else {
				peace = false;
				clear(c, depth, offer_a);
				clear(c, depth, offer_b);
				// The items, but the header, copied to the offer's lists.
				const auto copy = [&](uint32_t node, int32_t count, const TripleList& to) {
					for (int32_t i = 0; i < static_cast<int32_t>(u32(count) + 1); ++i) {
						if (i > 0) {
							if (peace_item(node)) peace = true;
							const TripleNode n{c.mem, node};
							append(c, depth, to, n.item()[0], n.item()[1], n.item()[2]);
						}
						node = next(node);
					}
					return node;
				};
				const uint32_t theirs_after = copy(theirs, their_count, offer_a);
				const uint32_t mine_after = copy(mine, mine_count, offer_b);
				bool end_all;
				if (peace) {
					end_all = their_count > 1 || mine_count > 1;
				} else {
					refused = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::consider_trade,
					                                          {offer_a.addr, offer_b.addr, u32(k), 0, 1, 1, 0, 0, 0, 0})) !=
					          answer_accept;
					end_all = refused || (the_game(c).preferences() & preference_renew_all);
				}
				if (!end_all) {
					theirs = theirs_after;
					mine = mine_after;
				} else {
					renewed = true;
					theirs = remove(theirs_list, theirs);
					mine = remove(mine_list, mine);
					for (int32_t n = their_count; n > 0; --n) {
						if (!peace_item(theirs)) end_item(p, k, p.id(), k, theirs);
						theirs = remove(theirs_list, theirs);
					}
					for (int32_t n = mine_count; n > 0; --n) {
						if (!peace_item(mine)) end_item(player_at(c, k), p.id(), k, p.id(), mine);
						mine = remove(mine_list, mine);
					}
				}
			}
		} while (theirs);
		if (!renewed) continue;
		uint32_t kind = refused ? renewal_refused : renewal_offered, again = 0;
		if (peace) {
			clear(c, depth, offer_a);
			clear(c, depth, offer_b);
			append(c, depth, offer_b, item_treaty, treaty_peace, 0);
			append(c, depth, offer_a, item_treaty, treaty_peace, 0);
			kind = renewal_peace;
			again = 1;
		}
		if (human(c, player_id(c, k)) && the_game(c).is_offline_mp()) {
			method_at(c, depth, civ3_player_queue_ai_deal, player_at(c, k).addr,
			          {kind, 0, u32(p.id()), 1, again, 0, offer_b.addr, offer_a.addr});
		} else if (k == screen_player(c)) {
			if (!multiplayer(c)) {
				method_at(c, depth, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
				          {kind, 0, u32(p.id()), 1, again, 0, offer_b.addr, offer_a.addr});
			} else if (const uint32_t pending = globals::mp_pending_deal; !Field<uint8_t>(c.mem, pending)) {
				Field<uint8_t>(c.mem, pending) = 1;
				Field<uint32_t>(c.mem, pending + pending_kind) = kind;
				Field<uint32_t>(c.mem, pending + pending_amount) = 0;
				Field<uint8_t>(c.mem, pending + pending_flags) = 1;
				Field<uint8_t>(c.mem, pending + pending_flags + 1) = static_cast<uint8_t>(again);
				Field<uint8_t>(c.mem, pending + pending_flags + 2) = 0;
				Field<int32_t>(c.mem, pending + pending_from) = p.id();
				const TripleList to_a{c.mem, pending + pending_list_a}, to_b{c.mem, pending + pending_list_b};
				clear(c, depth, to_a);
				clear(c, depth, to_b);
				for (const auto& [from, to] : {std::pair{offer_b, to_a}, std::pair{offer_a, to_b}})
					for (uint32_t node = from.head().get(); node; node = TripleNode{c.mem, node}.next().get()) {
						const TripleNode n{c.mem, node};
						append(c, depth, to, n.item()[0], n.item()[1], n.item()[2]);
					}
			}
		}
	}
	clear(c, depth, offer_b);
	clear(c, depth, offer_a);
}

// Slot 0x78, its treaties with q. At war, where neither waits toward the
// other (unknown_bb0), peace with a chance that grows with their alliances
// against each other, their cities short of twice the optimal, their wars
// fewer than two, their power ranks in the bottom half, their relations 13
// within half of each other, the war weariness of their governments (or a
// war young enough), a shared landmass, cities of each other's on their
// capitals' landmasses and their civilizations' aggression: the side that
// values peace less pays the gap from its treasury, and slot 0xa0 follows.
// At peace, unless its mood toward q is 4: a right of passage (a quarter
// of the time), a mutual protection pact where neither has two (with a
// right of passage too where it can), and for each third player it is at
// war with and q is not but knows, an embargo or an alliance against it
// where both are in the mood, each where it values it more than q but not
// beyond q's value and twice its treasury, which pays q the gap.
void propose_treaties(Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = treaties_depth;
	const TripleList deal = new_list(c, c.esp - treaties_deal_at);
	const auto done = [&] { clear(c, depth, deal); };
	const Player them = player_at(c, q);
	const auto draw = [&](uint32_t limit) {
		return (direct_at<random::draw>(c, depth, the_game(c).random(), limit) & 0xFFFF) == 0;
	};
	const auto apply = [&] {
		direct_at<apply_trade>(c, depth, p, q, deal, deal);
		direct_at<apply_trade>(c, depth, them, p.id(), deal, deal);
	};
	// The gold that pays for a deal: `gold` from one treasury to the other,
	// each split anew.
	const auto pay = [&](Player from, Player to, int32_t gold) {
		split_treasury(c, depth, from.gold_key(), from.gold_rest(),
		      static_cast<int32_t>(u32(from.gold_key()) + u32(from.gold_rest()) - u32(gold)));
		split_treasury(c, depth, to.gold_key(), to.gold_rest(),
		      static_cast<int32_t>(u32(to.gold_rest()) + u32(to.gold_key()) + u32(gold)));
	};
	// Where it values a deal more than q, but not beyond q's value and
	// twice its treasury, it pays q the gap, up to its treasury.
	const auto worth = [&](int32_t ours, int32_t theirs) {
		return ours >= theirs && ours <= static_cast<int32_t>(u32(theirs) + 2 * u32(treasury(p)));
	};
	const auto pay_gap = [&](int32_t ours, int32_t theirs) {
		int32_t gap = static_cast<int32_t>(u32(ours) - u32(theirs));
		if (gap >= treasury(p)) gap = treasury(p);
		pay(p, them, gap);
	};
	if (p.at_war()[u32(q)]) {
		if (p.unknown_bb0()[u32(q)] != 0) return done();
		if (Field<int32_t>(c.mem, globals::players_unknown_bb0 + u32(q) * player_size + u32(p.id()) * 4) != 0) return done();
		int32_t chance = static_cast<int32_t>(4 * u32(direct_at<allies_against_count>(c, depth, p, q)) +
		                                      4 * u32(direct_at<allies_against_count>(c, depth, them, p.id())));
		const auto add = [&](int32_t n) { chance = static_cast<int32_t>(u32(chance) + u32(n)); };
		if (p.city_count() < static_cast<int32_t>(2 * u32(direct_at<optimal_city_count>(c, depth, p)))) add(1);
		if (Field<int32_t>(c.mem, globals::players_city_count + u32(q) * player_size) <
		    static_cast<int32_t>(2 * u32(direct_at<optimal_city_count>(c, depth, them))))
			add(1);
		if (direct_at<war_count>(c, depth, p, true) < 2) add(1);
		if (direct_at<war_count>(c, depth, them, true) < 2) add(1);
		const auto low_rank = [&](int32_t rank) {
			const int32_t players = static_cast<int32_t>(call_at(c, depth, civ3_count_bits, {the_game(c).player_bits()}));
			return static_cast<int32_t>(u32(rank_top) - u32(rank)) <= static_cast<int32_t>(u32(players) - 1) / 2;
		};
		if (low_rank(p.unknown_24())) add(1);
		if (low_rank(Field<int32_t>(c.mem, globals::players_unknown_24 + u32(q) * player_size))) add(1);
		const int32_t mine = p.relations()[u32(q)][Player::aggression];
		const int32_t theirs =
			Field<int32_t>(c.mem, (globals::players_relations + 4 * 13) + u32(q) * player_size + u32(p.id()) * 19 * 4);
		if (mine >= theirs / 2 && theirs >= mine / 2) add(1);
		const auto governments = Ptr<biq::Government>(c.mem, globals::scenario_governments);
		if (governments[u32(p.government())].war_weariness() == 0 || p.unknown_cb0()[u32(q)] < weary_war) add(2);
		if (governments[u32(Field<int32_t>(c.mem, globals::players_government + u32(q) * player_size))].war_weariness() ==
		        0 ||
		    Field<int32_t>(c.mem, globals::players_unknown_cb0 + u32(q) * player_size + u32(p.id()) * 4) < weary_war)
			add(2);
		if (direct_at<shares_landmass>(c, depth, p, q)) add(2);
		// A city of `owner`'s on the landmass of a capital, as the other's
		// table of cities by landmass names it.
		const auto city_on_capital_landmass = [&](int32_t capital, uint32_t by_landmass, int32_t owner) {
			const City city{c.mem, the_city_list(c).object(capital)};
			if (!city) return false;
			const Map map = the_map(c);
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, city.x(), city.y())));
			const int16_t landmass = static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass));
			const City there{c.mem, the_city_list(c).object(Field<int32_t>(c.mem, by_landmass + u32(int32_t{landmass}) * 4))};
			return there && int32_t{there.owner()} == owner;
		};
		if (city_on_capital_landmass(p.capital(), p.unknown_1608().get(), q)) add(2);
		if (city_on_capital_landmass(Field<int32_t>(c.mem, globals::players_capital + u32(q) * player_size),
		                             Field<uint32_t>(c.mem, globals::players_unknown_1608 + u32(q) * player_size), p.id()))
			add(2);
		const auto aggression = [&](int32_t race) {
			const auto civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(race)];
			return static_cast<int32_t>(virtual_at(c, depth, civ.addr, biq::Civilization::effective_aggression));
		};
		add(aggression(p.race()));
		add(aggression(Field<int32_t>(c.mem, globals::players_race + u32(q) * player_size)));
		if (the_game(c).flags() & peace_easier) add(-1);
		const int32_t limit = static_cast<int32_t>(u32(chance) - 1) < 1 ? 1 : static_cast<int32_t>(u32(chance) - 1);
		if (!draw(u32(limit))) return done();
		const int32_t ours = direct_at<peace_value>(c, depth, p, q);
		const int32_t theirs_value = direct_at<peace_value>(c, depth, them, p.id());
		clear(c, depth, deal);
		prepend(c, depth, deal, item_treaty, treaty_peace, 0);
		apply();
		if (ours > theirs_value) {
			int32_t gap = static_cast<int32_t>(u32(ours) - u32(theirs_value));
			if (gap >= treasury(p)) gap = treasury(p);
			pay(p, them, gap);
		} else {
			int32_t gap = static_cast<int32_t>(u32(theirs_value) - u32(ours));
			if (gap >= treasury(them)) gap = treasury(them);
			pay(them, p, gap);
		}
		virtual_at(c, depth, p.addr, Player::make_alliance_peace, {u32(q)});
		return done();
	}
	if (static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::mood_toward, {u32(q), 0})) == mood_hostile) return done();
	if (direct_at<can_sign_passage>(c, depth, p, q, 0) && draw(4)) {
		clear(c, depth, deal);
		prepend(c, depth, deal, item_treaty, treaty_passage, 0);
		apply();
	}
	if (direct_at<can_sign_pact>(c, depth, p, q, false) && direct_at<pact_count>(c, depth, p) < 2 &&
	    direct_at<pact_count>(c, depth, them) < 2 && draw(0x10)) {
		const int32_t ours = direct_at<pact_value>(c, depth, p, q);
		const int32_t theirs = direct_at<pact_value>(c, depth, them, p.id());
		if (worth(ours, theirs)) {
			clear(c, depth, deal);
			append(c, depth, deal, item_treaty, treaty_pact, 0);
			if (direct_at<can_sign_passage>(c, depth, p, q, 0)) prepend(c, depth, deal, item_treaty, treaty_passage, 0);
			apply();
			pay_gap(ours, theirs);
		}
	}
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (r == p.id() || r == q || !in_game(c, r) || !p.at_war()[u32(r)]) continue;
		if (Field<uint8_t>(c.mem, globals::players_at_war + u32(q) * player_size + u32(r))) continue;
		if (!knows(c, q, r)) continue;
		const bool embargo = draw(2);
		const bool now = draw(2);
		if (!now) continue;
		if (!embargo && Field<int32_t>(c.mem, globals::players_unknown_bb0 + u32(q) * player_size + u32(r) * 4) != 0)
			continue;
		if (embargo ? !direct_at<can_sign_embargo>(c, depth, p, q, r, false)
		            : !direct_at<can_sign_alliance>(c, depth, p, q, r, false))
			continue;
		if (static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::mood_toward, {u32(r), 0})) == 0) continue;
		if (direct_at<mood_toward>(c, depth, them, r, 0) == 0) continue;
		const auto value = [&](Player who, int32_t other) {
			return embargo ? direct_at<embargo_value>(c, depth, who, other, r)
			               : direct_at<alliance_value>(c, depth, who, other, r);
		};
		const int32_t ours = value(p, q);
		const int32_t theirs = value(them, p.id());
		if (!worth(ours, theirs)) continue;
		clear(c, depth, deal);
		append(c, depth, deal, embargo ? item_embargo : item_alliance, r, 0);
		if (!embargo && direct_at<can_sign_passage>(c, depth, p, q, 0)) prepend(c, depth, deal, item_treaty, treaty_passage, 0);
		apply();
		pay_gap(ours, theirs);
	}
	done();
}

// Slot 0xa0: in a scenario of alliances (the game setup's), peace between
// each two players at war in the game of different alliances among its
// own and q's, but for the players of no alliance other than it and q:
// both asked the value of peace (which changes nothing they keep) and
// their waits toward each other (unknown_bb0) cleared, then both apply a
// deal of peace.
void make_alliance_peace(Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = alliance_peace_depth;
	const TripleList deal = new_list(c, c.esp - alliance_peace_deal_at);
	if (!direct_at<biq::game_setup::has_alliances>(c, alliance_peace_check_depth, biq::GameSetup{c.mem, globals::game_setup}))
		return clear(c, depth, deal);
	const auto alliance = [&](int32_t race) {
		return direct_at<biq::game_setup::civ_alliance>(c, depth, biq::GameSetup{c.mem, globals::game_setup}, race);
	};
	const auto race_of = [&](int32_t r) { return Field<int32_t>(c.mem, globals::players_race + u32(r) * player_size).get(); };
	const int32_t ours = alliance(p.race()), theirs = alliance(race_of(q));
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (!in_game(c, r)) continue;
		const int32_t first = alliance(race_of(r));
		if (first != ours && first != theirs) continue;
		if (first == 0 && r != q && r != p.id()) continue;
		for (int32_t s = r + 1; s < int32_t{Player::count}; ++s) {
			const Player other = player_at(c, s);
			if (!(the_game(c).player_bits() & bit(other.id()))) continue;
			const int32_t second = alliance(other.race());
			if (!Field<uint8_t>(c.mem, globals::players_at_war + u32(r) * player_size + u32(s))) continue;
			if (second == first || (second != ours && second != theirs)) continue;
			if (second == 0 && s != q && s != p.id()) continue;
			direct_at<peace_value>(c, depth, player_at(c, r), s);
			direct_at<peace_value>(c, depth, other, r);
			clear(c, depth, deal);
			append(c, depth, deal, item_treaty, treaty_peace, 0);
			Field<int32_t>(c.mem, globals::players_unknown_bb0 + u32(r) * player_size + u32(s) * 4) = 0;
			Field<int32_t>(c.mem, globals::players_unknown_bb0 + u32(s) * player_size + u32(r) * 4) = 0;
			direct_at<apply_trade>(c, depth, player_at(c, r), s, deal, deal);
			direct_at<apply_trade>(c, depth, other, r, deal, deal);
		}
	}
	clear(c, depth, deal);
}

// Slot 0x74, the meeting that the start of its turn holds with q when its
// contact has bit 2. With a person: with `propose`, a proposal (propose),
// else the warning where q's units came into its territory; without, the
// diplomacy screen's greeting for the screen's person and, outside a
// network game, a wait before the next meeting. With an AI: bit 2 of the
// contact cleared both ways (on all machines in a network game with a
// person), then negotiate_with each way.
void hold_meeting(Cpu& c, Player p, int32_t q, bool propose) {
	if (human(c, player_id(c, q))) {
		if (propose) {
			if (!direct<players::propose>(c, p, q, true) && (p.contact()[u32(q)] & contact_new))
				direct<players::warn_intruder>(c, p, q);
			return;
		}
		if (q == screen_player(c))
			call_method(c, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form, {0, 0, u32(p.id()), 1, 0, 0, 0, 0});
		if (!multiplayer(c)) p.unknown_b30()[u32(q)] = meeting_wait;
		return;
	}
	if (multiplayer(c) && (human(c, p.id()) || human(c, player_id(c, q)))) {
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(p.id()), u32(q), contact_meeting, 1});
		call_method(c, civ3_mp_send_diplomacy, globals::mp_object, {u32(q), u32(p.id()), contact_meeting, 1});
	} else {
		p.contact()[u32(q)] &= ~contact_meeting;
		Field<uint32_t>(c.mem, globals::players_contact + u32(q) * player_size + u32(p.id()) * 4) &= ~contact_meeting;
	}
	call_virtual(c, p.addr, Player::negotiate_with, {u32(q)});
	direct<players::negotiate_with>(c, player_at(c, q), p.id());
}

// The loan it offers `other` (0x0043c9b0): a quarter of its treasury now,
// for gold a turn. None while a third player keeps other from trading with
// it (third_of_relation_1), while its treasury is under 16 a city (and
// 1000 over the count of its small wonders of flag 8, as the screen's
// choice asks of the person), or for a quarter under 25; else, where
// other's gold makes up its markup of the sum, the deal: the lump in
// `second`, the payments in `first`.
bool propose_loan(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	constexpr uint32_t depth = loan_depth;
	if (direct_at<third_of_relation_1>(c, depth, player_at(c, other), p.id()) != -1) return false;
	int32_t reserve = static_cast<int32_t>(u32(p.city_count()) * u32(loan_reserve_per_city));
	const int32_t wonders = direct_at<count_wonders_with_small_flag>(c, depth, p, 8, City(c, 0));
	if (wonders > 0) reserve = static_cast<int32_t>(u32(reserve) + u32(1000 / wonders));
	if (treasury(p) < reserve) return false;
	const int32_t lump = treasury(p) / 4;
	if (lump < loan_least) return false;
	const uint32_t entry = c.esp;
	Field<int32_t> have{c.mem, entry + loan_have_slot}, need{c.mem, entry + loan_need_slot},
		gold{c.mem, entry + loan_gold_slot};
	const int32_t asked = markup(c, depth, p, other, lump, haggle, by_attitude);
	need = asked;
	have = 0;
	gold = 0;
	add_gold(c, depth, p, other, gold.addr, have.addr, need.addr, true);
	if (have < asked) return false;
	if (lists(first, second)) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_gold, gold_lump, lump);
		const int32_t turns = gold / deal_turns + (gold % deal_turns > 0 ? 1 : 0);
		if (turns > 0) append(c, depth, first, item_gold, gold_a_turn, turns);
	}
	return true;
}

// The right of passage it offers `other` (0x0043dab0), each side's for the
// other's: none while a third player keeps other from it
// (third_of_relation_3), where they may not sign one, or where its value
// to it is under its markup of the value to other.
bool propose_passage(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle,
                     bool by_attitude) {
	constexpr uint32_t depth = passage_depth;
	const Player them = player_at(c, other);
	if (direct_at<third_of_relation_3>(c, depth, them, p.id()) != -1) return false;
	if (!direct_at<can_sign_passage>(c, depth, p, other, 0)) return false;
	const int32_t have = direct_at<passage_value>(c, depth, p, other);
	const int32_t theirs = direct_at<passage_value>(c, depth, them, p.id());
	if (have < markup(c, depth, p, other, theirs, haggle, by_attitude)) return false;
	if (lists(first, second)) {
		clear(c, depth, first);
		clear(c, depth, second);
		append(c, depth, second, item_treaty, treaty_passage, 0);
		append(c, depth, first, item_treaty, treaty_passage, 0);
	}
	return true;
}

// Its terms for peace with q (0x0043d610), whom it is at war with and need
// not wait for (unknown_bb0): peace both ways, and of q's a city, or else
// every tech it can research and all the gold. The city is the one its
// table by landmass names for a tile's landmass, if q's and not q's
// capital, else q's nearest to its own capital but q's capital; without
// either capital, none.
bool peace_terms(Cpu& c, Player p, TripleList first, TripleList second, int32_t q) {
	constexpr uint32_t depth = peace_terms_depth;
	if (!p.at_war()[u32(q)]) return false;
	if (p.unknown_bb0()[u32(q)] > 0) return false;
	const IdList cities = the_city_list(c);
	const City mine{c.mem, cities.object(p.capital())};
	const City theirs{c.mem, cities.object(Field<int32_t>(c.mem, globals::players_capital + u32(q) * player_size))};
	City city{c.mem, 0};
	if (mine && theirs) {
		// The original takes the tile's row from q's capital and its column
		// from its own: the landmass is that tile's, not either capital's.
		const Map map = the_map(c);
		const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, mine.x(), theirs.y())));
		const int16_t landmass = static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass));
		city = City{c.mem, cities.object(Field<int32_t>(c.mem, p.unknown_1608().get() + u32(int32_t{landmass}) * 4))};
		if (!city || int32_t{city.owner()} != q || city == theirs)
			city = City{c.mem, call_at(c, depth, civ3_find_nearest_city,
			                           {u32(int32_t{mine.x()}), u32(int32_t{mine.y()}), u32(q), 0xFFFFFFFFu, 0xFFFFFFFFu,
			                            0xFFFFFFFFu, theirs.addr})};
	}
	if (!lists(first, second)) return true;
	clear(c, depth, first);
	clear(c, depth, second);
	append(c, depth, second, item_treaty, treaty_peace, 0);
	append(c, depth, first, item_treaty, treaty_peace, 0);
	if (city) {
		append(c, depth, first, item_city, city.id(), 0);
		return true;
	}
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t)
		if (direct_at<has_tech>(c, depth, player_at(c, q), t) && researchable(c, depth, p, t))
			append(c, depth, first, item_tech, t, 0);
	const int32_t gold =
		static_cast<int32_t>(Field<uint32_t>(c.mem, globals::players_gold_rest + u32(q) * player_size) +
	                         Field<uint32_t>(c.mem, globals::players_gold_key + u32(q) * player_size));
	if (gold > 0) append(c, depth, first, item_gold, gold_lump, gold);
	return true;
}

// What makes up a deal between it and `other` (0x0043bcd0), added to
// `first`: of other's, up to two resources it can import, contact with a
// player other knows and it does not, up to two techs it can research and
// other would trade, a map (the whole, else the territory's), a lump of
// gold and gold a turn, each the most valued to it. `demanding`, it is the
// AI and the deal (`first` for `second`) is its to answer: the items must
// reach its shortfall and a tenth. Otherwise other is the AI and answers
// the deal turned round: the items stay within the shortfall that other's
// markup allows, less a tenth. None where the answer is never (0x28) or
// the deal has no shortfall. Resources and gold a turn are left out where a
// third player keeps the two from lasting deals (third_of_relation_1), and
// for the AI as other, everything else; gold where `second` is all gold or
// has that kind of it.
bool make_up_deal(Cpu& c, Player p, TripleList first, TripleList second, int32_t other, uint32_t random_adjust,
                  uint32_t by_attitude, bool demanding) {
	constexpr uint32_t depth = make_up_depth;
	if (!lists(first, second)) return false;
	const uint32_t entry = c.esp;
	Field<int32_t> sum{c.mem, entry - make_up_sum_at}, limit{c.mem, entry - make_up_limit_at},
		shortfall{c.mem, entry - make_up_shortfall_at}, lasting{c.mem, entry - make_up_lasting_at},
		lump{c.mem, entry - make_up_lump_at}, a_turn{c.mem, entry + make_up_a_turn_slot};
	const Player them = player_at(c, other);
	const int32_t answer =
		demanding ? static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::consider_trade,
	                                                {first.addr, second.addr, u32(other), random_adjust, by_attitude, 0, 1,
	                                                 shortfall.addr, lasting.addr, 0}))
				  : direct_at<consider_trade>(c, depth, them, gaddr<TripleList>(second.addr), gaddr<TripleList>(first.addr),
	                                          p.id(), random_adjust, by_attitude, false, true,
	                                          gaddr<int32_t>(shortfall.addr), gaddr<int32_t>(lasting.addr),
	                                          gaddr<int32_t>(0u));
	if (answer == answer_never || shortfall == 0) return false;
	bool once = true, over_turns = true;
	if (demanding)
		over_turns = lasting == shortfall || direct_at<third_of_relation_1>(c, depth, them, p.id()) == -1;
	else
		once = lasting == 0 || direct_at<third_of_relation_1>(c, depth, p, other) == -1;
	bool all_gold = true, has_lump = false, has_a_turn = false;
	for (uint32_t at = second.head().get(); at; at = TripleNode{c.mem, at}.next().get()) {
		const TripleNode node{c.mem, at};
		if (node.item()[0] != item_gold)
			all_gold = false;
		else if (node.item()[1] == gold_lump)
			has_lump = true;
		else if (node.item()[1] == gold_a_turn)
			has_a_turn = true;
	}
	if (demanding) {
		const int32_t owed = static_cast<int32_t>(0u - u32(shortfall));
		limit = static_cast<int32_t>(u32(owed) + u32(owed / 10));
	} else {
		// The most whose markup by other stays within the shortfall.
		int32_t value = shortfall;
		const auto marked = [&] {
			return direct_at<ai_adjust_value>(c, depth, them, p.id(), value, (random_adjust & 0xFF) != 0, (by_attitude & 0xFF) != 0);
		};
		while (marked() > shortfall) value = static_cast<int32_t>(u32(value) - 1);
		limit = static_cast<int32_t>(u32(value) + u32(value / -10));
	}
	const int32_t most = limit;
	// A candidate among the two most valued of its kind, `taken` being the
	// value of what was picked before: none once the two reach the limit, nor,
	// unless demanding, one that would pass it beside the better of the two;
	// else it takes the lesser's place.
	const auto consider = [&](int32_t value, int32_t item, int32_t& value_a, int32_t& item_a, int32_t& value_b,
	                          int32_t& item_b, int32_t taken) {
		if (static_cast<int32_t>(u32(value_a) + u32(value_b) + u32(taken)) >= most) return;
		const int32_t better = value_a > value_b ? value_a : value_b;
		if (!demanding && static_cast<int32_t>(u32(better) + u32(value) + u32(taken)) > most) return;
		if (value > value_a && !(value > value_b && value_a >= value_b)) {
			value_a = value;
			item_a = item;
		} else if (value > value_b) {
			value_b = value;
			item_b = item;
		}
	};
	const auto strategic = [&](int32_t i) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, good_at(c, i))) != 0;
	};
	int32_t good_a = -1, good_b = -1, good_value_a = 0, good_value_b = 0;
	if (over_turns) {
		for (int32_t i = 0; i < Field<int32_t>(c.mem, globals::scenario_good_count); ++i) {
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, good_at(c, i)))) continue;
			if (!can_export_good(c, depth, p, other, i)) continue;
			const int32_t value = strategic(i) ? direct_at<strategic_value>(c, depth, p, i, true, false)
			                                   : direct_at<luxury_value>(c, depth, p, i, true, false);
			consider(value, i, good_value_a, good_a, good_value_b, good_b, 0);
		}
	}
	sum = static_cast<int32_t>(u32(good_value_a) + u32(good_value_b));
	int32_t contact = -1;
	if (once && direct_at<can_trade_communications>(c, depth, p, other) && sum < most) {
		int32_t best = 0;
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (!in_game(c, k) || k == p.id() || k == other || !knows(c, other, k)) continue;
			if (p.contact()[u32(k)] & Player::has_contact) continue;
			const int32_t value = direct_at<communications_value>(c, depth, p, k);
			if (value <= best) continue;
			if (!demanding && static_cast<int32_t>(u32(value) + u32(sum)) > most) continue;
			best = value;
			contact = k;
		}
		if (contact != -1) sum = static_cast<int32_t>(u32(sum) + u32(best));
	}
	int32_t tech_a = -1, tech_b = -1, tech_value_a = 0, tech_value_b = 0;
	if (once) {
		for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
			if (!direct_at<has_tech>(c, depth, them, t) || !researchable(c, depth, p, t)) continue;
			const int32_t value = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::tech_value, {u32(t), 0, 0}));
			if (!static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::would_trade_tech, {u32(t), u32(other)}))) continue;
			consider(value, t, tech_value_a, tech_a, tech_value_b, tech_b, sum);
		}
	}
	sum = static_cast<int32_t>(u32(sum) + u32(tech_value_a) + u32(tech_value_b));
	int32_t map = -1;
	if (once && direct_at<can_trade_maps>(c, depth, p, other) && sum < most) {
		for (const int32_t sub_kind : {0, 1}) {
			const int32_t value =
				static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::map_value, {u32(other), u32(sub_kind)}));
			if (value <= 0 || (!demanding && static_cast<int32_t>(u32(value) + u32(sum)) > most)) continue;
			sum = static_cast<int32_t>(u32(sum) + u32(value));
			map = sub_kind;
			break;
		}
	}
	lump = 0;
	if (once && !all_gold && !has_lump)
		direct_at<ai_add_gold>(c, depth, p, other, gaddr<int32_t>(lump.addr), gaddr<int32_t>(sum.addr), gaddr<int32_t>(limit.addr), demanding,
		                       false);
	a_turn = 0;
	if (over_turns && !all_gold && !has_a_turn)
		direct_at<ai_add_gold>(c, depth, p, other, gaddr<int32_t>(a_turn.addr), gaddr<int32_t>(sum.addr), gaddr<int32_t>(limit.addr), demanding,
		                       true);
	if (demanding ? sum < most : sum > most) return false;
	for (const int32_t good : {good_a, good_b})
		if (good != -1) append(c, depth, first, strategic(good) ? item_strategic : item_luxury, good, 0);
	if (contact != -1) append(c, depth, first, item_communications, contact, 0);
	for (const int32_t tech : {tech_a, tech_b})
		if (tech != -1) append(c, depth, first, item_tech, tech, 0);
	if (map != -1) append(c, depth, first, item_map, map, 0);
	const int32_t turns = a_turn / deal_turns + (a_turn % deal_turns > 0 && demanding ? 1 : 0);
	if (turns > 0) append(c, depth, first, item_gold, gold_a_turn, turns);
	if (lump > 0) append(c, depth, first, item_gold, gold_lump, lump);
	return true;
}

// Whether q's units crowd it (0x00440cc0): on the land tiles of its
// territory that q's units hold, at least a unit to three of its cities.
bool crowded_by(Cpu& c, Player p, int32_t q) {
	const Map map = the_map(c);
	int32_t units = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error(c, "player_ai_crowded_by");
		const int32_t y = i / half;
		const int32_t x = (i % half) * 2 + (y & 1);
		const auto tile = [&] {
			return direct<map::tile>(
				c, map, static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF));
		};
		if (static_cast<uint8_t>(call_virtual(c, tile().addr, Tile::is_water))) continue;
		if ((call_virtual(c, tile().addr, Tile::get_territory) & 0xFF) != u32(p.id())) continue;
		if (direct<map::combat_occupier_at>(c, x & 0xFFFF, y & 0xFFFF, p.id(), true) != q) continue;
		units = static_cast<int32_t>(u32(units) + u32(direct<map::count_units_at>(c, x & 0xFFFF, y & 0xFFFF, 4, p.id(), 0, -1)));
	}
	return units >= static_cast<int32_t>(u32(p.city_count()) + 2) / 3;
}

// A value it asks for (the AI's markup): outside a network game, with
// `haggle`, a random share of up to twice the difficulty in percent more;
// with `by_attitude`, more by its hostility toward other and its
// civilization's aggression, over half the map's height and width. The
// original computes the share from a word of the game's random draw.
int32_t ai_adjust_value(Cpu& c, Player p, int32_t other, int32_t value, bool haggle, bool by_attitude) {
	const civ3::Game game = civ3::the_game(c);
	int32_t v = value;
	if (haggle && !multiplayer(c)) {
		const int32_t share = static_cast<int32_t>(direct<random::draw>(c, game.random(), static_cast<int32_t>(u32(game.difficulty()) * 2)) & 0xFFFF);
		v = static_cast<int32_t>(u32(share + 100) * u32(value)) / 100;
	}
	if (!by_attitude) return v;
	const int32_t hostility = static_cast<int32_t>(p.call_virtual(c, Player::attitude_toward, {u32(other), 0}));
	const civ3::biq::Civilization civ = civ3::Ptr<civ3::biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(p.race())];
	const int32_t aggression =
	    static_cast<int32_t>(u32(static_cast<int32_t>(civ.call_virtual(c, civ3::biq::Civilization::effective_aggression)) + 2) * u32(game.difficulty()));
	const civ3::Map map = civ3::the_map(c);
	const int32_t half = static_cast<int32_t>(u32(map.height()) + u32(map.width())) / 2;
	int32_t scaled = static_cast<int32_t>(u32(aggression) * u32(hostility));
	if (hostility > 0) scaled = static_cast<int32_t>(u32(scaled) * 2);
	if (half == 0 || (scaled == INT32_MIN && half == -1)) civ3::divide_error(c, "player_ai_adjust_value");
	const int32_t markup = static_cast<int32_t>(u32(scaled / half) + u32(aggression) + 100);
	return static_cast<int32_t>(u32(markup) * u32(v)) / 100;
}

// The gold other can add to `have` toward `need`, into `gold`: from its
// treasury, or as payments a turn (`a_turn`) from its income (twenty turns
// of it for a person's, else of what it makes beyond a gold a city and one
// more). Where `round`, the sum's tens rounded up (a turn's payments by a
// tenth less, as they count); else above 20 rounded down, after asking
// whether the game is a network game. The original reads no ecx.
void ai_add_gold(Cpu& c, Player, int32_t other, gaddr<int32_t> gold, gaddr<int32_t> have, gaddr<int32_t> need, bool round, bool a_turn) {
	if (!gold.addr || !have.addr || !need.addr) return;
	const Player q = player_at(c, other);
	Field<int32_t> out(c.mem, gold.addr), sum(c.mem, have.addr);
	int32_t available;
	if (!a_turn) {
		available = treasury(q);
	} else if (human(c, q.id())) {
		available = static_cast<int32_t>(u32(direct<compute_income>(c, q)) * 20);
	} else {
		const int32_t cities = q.city_count();
		const int32_t spare = static_cast<int32_t>(u32(direct<compute_income>(c, q)) - u32(cities) - 1);
		available = spare < 0 ? 0 : static_cast<int32_t>((u32(direct<compute_income>(c, q)) - u32(q.city_count()) - 1) * 20);
	}
	if (available <= 0) return;
	const int32_t wanted = Field<int32_t>(c.mem, need.addr);
	if (sum.get() >= wanted) return;
	const int32_t short_by = static_cast<int32_t>(u32(wanted) - u32(sum.get()));
	int32_t asked = short_by;
	if (round && a_turn) {
		for (int32_t nine = static_cast<int32_t>(u32(asked) * 9); nine / 10 < short_by; nine = static_cast<int32_t>(u32(nine) + 9)) ++asked;
	}
	out = available > asked ? asked : available;
	if (round) {
		const int32_t g = out;
		if (g > 0x19) {
			int32_t up = 10 - g % 10;
			if (up < 10) {
				if (static_cast<int32_t>(u32(g) + u32(up)) > available) up = static_cast<int32_t>(u32(available) - u32(g));
				out = static_cast<int32_t>(u32(g) + u32(up));
			}
		}
		if (a_turn) {
			sum = static_cast<int32_t>(u32(sum.get()) + u32(static_cast<int32_t>(u32(out.get()) * 9) / 10));
			return;
		}
	} else {
		multiplayer(c);
		const int32_t g = out;
		if (g > 0x14 && g % 10 > 0) out = static_cast<int32_t>(u32(g) - u32(g % 10));
	}
	sum = static_cast<int32_t>(u32(sum.get()) + u32(out.get()));
}

// Its offer of peace to q, at war with it, into the deal's lists (`ask`,
// what it asks of q, and `give`): peace both ways, and where it asks less
// than q would give (or with `insist`, as much at least), q's captives in
// its capital where they share a landmass, a tech and gold, at once and a
// turn, that make up the difference. Whether it offers one. The walk of the
// capital's units keeps its next in a local 0x1c below the entry esp, and
// the values and the gold and tech are the locals 0x18 to 4 below it that
// the makeweights fill.
bool ai_offer_peace(Cpu& c, Player p, TripleList ask, TripleList give, int32_t q, bool insist) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t entry = c.esp;
	const gaddr<int32_t> ours(entry - 0x18), theirs(entry - 0x14), tech(entry - 0xc), lump(entry - 8), a_turn(entry - 4);
	if (!p.at_war()[u32(q)]) return false;
	Field<int32_t>(c.mem, ours.addr) = direct_at<peace_value>(c, depth, p, q);
	const Player them = player_at(c, q);
	Field<int32_t>(c.mem, theirs.addr) = direct_at<peace_value>(c, depth, them, p.id());
	const City capital{c.mem, civ3::the_city_list(c).object(them.capital())};
	bool captives = false;
	const auto walk_captives = [&](auto&& each) {
		const Map map = civ3::the_map(c);
		const int32_t x = capital.x(), y = capital.y();
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return;
		const units::Stack walk{c, entry - 0x1c};
		const IdList units = civ3::the_unit_list(c);
		for (int32_t slot = walk.first(direct_at<map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y))), depth);
		     slot != -1; slot = walk.after()) {
			const Unit u{c.mem, units.object(slot)};
			if (u && u.type() == Field<int32_t>(c.mem, civ3::globals::scenario_captured_unit)) each(u);
		}
	};
	if (capital && direct_at<shares_landmass>(c, depth, p, q)) {
		int32_t sum = 0;
		walk_captives([&](const Unit& u) {
			sum = static_cast<int32_t>(u32(sum) + u32(direct_at<unit_value>(c, depth, p, u.id())));
			sum = static_cast<int32_t>(u32(sum) + u32(direct_at<unit_value>(c, depth, them, u.id())));
		});
		Field<int32_t> mine(c.mem, ours.addr);
		if (sum > 0 && (insist || static_cast<int32_t>(u32(sum) + u32(mine.get())) <= Field<int32_t>(c.mem, theirs.addr))) {
			captives = true;
			mine = static_cast<int32_t>(u32(mine.get()) + u32(sum));
		}
	}
	Field<int32_t>(c.mem, tech.addr) = -1;
	Field<int32_t>(c.mem, lump.addr) = 0;
	Field<int32_t>(c.mem, a_turn.addr) = 0;
	direct_at<tech_to_make_up>(c, depth, p, q, tech, ours, theirs, insist);
	direct_at<ai_add_gold>(c, depth, p, q, lump, ours, theirs, insist, false);
	direct_at<ai_add_gold>(c, depth, p, q, a_turn, ours, theirs, insist, true);
	const int32_t asked = Field<int32_t>(c.mem, ours.addr), offered = Field<int32_t>(c.mem, theirs.addr);
	if (insist ? asked < offered : asked > offered) return false;
	if (!ask || !give) return true;
	clear(c, depth, ask);
	clear(c, depth, give);
	append(c, depth, give, item_peace, 0, 0);
	append(c, depth, ask, item_peace, 0, 0);
	if (captives && capital) walk_captives([&](const Unit& u) { append(c, depth, ask, item_unit, u.id(), 0); });
	if (Field<int32_t>(c.mem, tech.addr) != -1) append(c, depth, ask, item_tech, Field<int32_t>(c.mem, tech.addr), 0);
	if (Field<int32_t>(c.mem, lump.addr) > 0) append(c, depth, ask, item_gold, gold_lump, Field<int32_t>(c.mem, lump.addr));
	const int32_t per_turn = Field<int32_t>(c.mem, a_turn.addr);
	const int32_t turns = per_turn / deal_turns + (per_turn % deal_turns > 0 && insist ? 1 : 0);
	if (turns > 0) append(c, depth, ask, item_gold, gold_a_turn, turns);
	return true;
}

} // namespace civ3::players

CIV3_ADAPTER(player_expire_deals, civ3::players::expire_deals);
CIV3_ADAPTER(player_ai_adjust_value, civ3::players::ai_adjust_value);
CIV3_ADAPTER(player_ai_add_gold, civ3::players::ai_add_gold);
CIV3_ADAPTER(player_ai_offer_peace, civ3::players::ai_offer_peace);
CIV3_ADAPTER(player_hold_meeting, civ3::players::hold_meeting);
CIV3_ADAPTER(player_propose_treaties, civ3::players::propose_treaties);
CIV3_ADAPTER(player_negotiate_with, civ3::players::negotiate_with);
CIV3_ADAPTER(player_make_alliance_peace, civ3::players::make_alliance_peace);
CIV3_ADAPTER(player_ai_propose_trade, civ3::players::propose);
CIV3_ADAPTER(player_ai_propose_luxury, civ3::players::propose_luxury);
CIV3_ADAPTER(player_ai_propose_tech, civ3::players::propose_tech);
CIV3_ADAPTER(player_ai_propose_map_0, civ3::players::propose_map_0);
CIV3_ADAPTER(player_ai_propose_map_1, civ3::players::propose_map_1);
CIV3_ADAPTER(player_ai_propose_communications, civ3::players::propose_communications);
CIV3_ADAPTER(player_ai_demand_tribute, civ3::players::demand_tribute);
CIV3_ADAPTER(player_negotiate_all, civ3::players::negotiate_all);
CIV3_ADAPTER(player_ai_warn_intruder, civ3::players::warn_intruder);
CIV3_ADAPTER(player_ai_threaten_intruder, civ3::players::threaten_intruder);
CIV3_ADAPTER(player_ai_propose_loan, civ3::players::propose_loan);
CIV3_ADAPTER(player_ai_propose_passage, civ3::players::propose_passage);
CIV3_ADAPTER(player_ai_peace_terms, civ3::players::peace_terms);
CIV3_ADAPTER(player_ai_make_up_deal, civ3::players::make_up_deal);
CIV3_ADAPTER(player_ai_crowded_by, civ3::players::crowded_by);
