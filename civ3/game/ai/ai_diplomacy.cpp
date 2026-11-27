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

#include "civ3/guest/bytes.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/diplomacy_form.h"
#include "platform/process.h"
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
#include "civ3/net/senders.h"
#include "civ3/net/meetings.h"

#include <bit>
#include <climits>
#include <utility>

namespace {
namespace source_literals {

CIV3_STRING(str_tech_traded, "Tech traded!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");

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
// The contact's bit of units of the other's that it has seen come into its
// territory (begin_turn's contact_new), which the warning and the threat
// clear.
constexpr uint32_t contact_new = 4;
// The diplomacy screen's modes: the warning about a unit near a city, and
// the threat.
constexpr uint32_t screen_warning = 7, screen_threat = 8;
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
// The proposal's frame: its two lists and the communications' third
// player, whose addresses it passes on, below the entry esp. Here and in
// the proposals below, the locals are at the original's places, and the
// calls below its frame.
// The proposals' frames: the depth of their calls, and the locals whose
// addresses go to the AI's makeweights (what it has, what it needs, gold
// and a tech), below the entry esp, or the argument slot of the other
// player (above it), which each uses for one of them.
// The demand of tribute's frame (its sum, what it is worth and a tech,
// whose addresses go to the tech's makeweight), what it is worth, and its
// gold at most.
constexpr int32_t tribute_worth = 20, tribute_gold_most = 100;
// The trades' frame: its two lists, whose addresses go to the deals' calls,
// below the entry esp.
// The relation field that a trade counts up [guess: the trades made].
constexpr uint32_t relation_trades = 10;
// A deal's treaties (item_treaty's sub-kinds) and the alliance and embargo
// against a third player.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2;
constexpr int32_t treaty_peace = 0, treaty_pact = 1, treaty_passage = 2;
// The treaties' frame (its deal), the alliances' peace's and the expiry's
// (its two lists of an offer), below the entry esp.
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
// The treasury below which it lends nothing: 16 a city, and the least it
// lends.
constexpr int32_t loan_reserve_per_city = 16, loan_least = 0x19;
// The answer of slot 0x94 to a deal it will not hear of, and a deal's item
// of a city.
constexpr int32_t answer_never = 0x28, item_city = 9;


// The list emptied as the game does it inline: each node deleted through its
// vtable, then the list's fields zeroed.
void clear(const TripleList& list) {
	for (TripleNode node = *list.head(); node;) {
		const TripleNode next = *node.next();
		node.delete_with(1u);
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}
void append(const TripleList& list, int32_t kind, int32_t sub_kind, int32_t amount) {
	civ3::triple_list::append(list, kind, sub_kind, amount);
}
// A node put at the head of the list, as the game inlines it where it adds
// a right of passage to a deal (triple_list_append's node, linked first).
void prepend(const TripleList& list, int32_t kind, int32_t sub_kind, int32_t amount) {
	const TripleNode node(civ3::crt::operator_new(uint32_t{sizeof(TripleNode::Layout)}).as<TripleNode>());
	const TripleNode n = node;
	if (node) {
		n.vtable() = CIV3_VTABLE(triple_node_vtable);
		n.next() = nullptr;
		n.prev() = nullptr;
		n.item()[0] = kind;
		n.item()[1] = sub_kind;
		n.item()[2] = amount;
	}
	if (const TripleNode head = *list.head()) {
		head.prev().set(node);
		n.next().set(head);
		list.head().set(node);
	} else {
		list.head().set(node);
		list.tail().set(node);
	}
	list.count() = list.count() + 1;
}
// A deal's list, empty, as its constructor leaves it.
TripleList new_list(TripleList list) {
	list.vtable() = CIV3_VTABLE(triple_list_vtable);
	list.count() = 0;
	list.head() = nullptr;
	list.tail() = nullptr;
	return list;
}
int32_t crt_rand() { return static_cast<int32_t>(civ3::crt::rand()); }
// One chance in n of the C runtime's rand, as the original tests its
// remainder's low word.
bool one_in(int32_t n) { return static_cast<int16_t>(crt_rand() % n) == 0; }
bool lists(const TripleList& first, const TripleList& second) { return first != 0 && second != 0; }

// The value it needs for what it gives other, marked up with haggling and
// by its attitude; then the tech and gold of other's that make up what it
// gets (have) to that (need), which it adds to its demands.
int32_t markup(Player p, int32_t other, int32_t value, bool haggle, bool by_attitude) {
	return civ3::players::ai_adjust_value(p, other, value, haggle, by_attitude);
}
void add_tech(Player p, int32_t other, civ3::gaddr<int32_t> tech, civ3::gaddr<int32_t> have, civ3::gaddr<int32_t> need) {
	civ3::players::tech_to_make_up(p, other, tech, have, need, true);
}
void add_gold(Player p, int32_t other, civ3::gaddr<int32_t> gold, civ3::gaddr<int32_t> have, civ3::gaddr<int32_t> need, bool a_turn) {
	civ3::players::ai_add_gold(p, other, gold, have, need, true, a_turn);
}

// A map proposal (propose_map_0, propose_map_1): its map and the other's
// map of the sub-kind, where both value the other's, and the tech and gold
// of the other's that make up its markup.
bool propose_map(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude, int32_t sub_kind) {
	civ3::storage_t<int32_t> have_storage{};
	if (!civ3::players::can_trade_maps(p, other)) return false;

	civ3::storage_t<int32_t> gold_storage{};
	civ3::storage_t<int32_t> tech_storage{};
	civ3::storage_t<int32_t> need_storage{};
	civ3::Local<int32_t> have = civ3::local_view<int32_t>(have_storage), need = civ3::local_view<int32_t>(need_storage),
		tech = civ3::local_view<int32_t>(tech_storage), gold = civ3::local_view<int32_t>(gold_storage);
	have = p.map_value(other, static_cast<uint8_t>(sub_kind) != 0);
	const int32_t theirs = civ3::players::map_value(civ3::player(other), p.id(), static_cast<uint8_t>(sub_kind) != 0);
	need = theirs;
	if (have == 0 || theirs == 0) return false;
	need = markup(p, other, theirs, haggle, by_attitude);
	tech = -1;
	gold = 0;
	add_tech(p, other, tech.ptr(), have.ptr(), need.ptr());
	add_gold(p, other, gold.ptr(), have.ptr(), need.ptr(), false);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(first);
		clear(second);
		append(second, item_map, sub_kind, 0);
		append(first, item_map, sub_kind, 0);
		if (tech != -1) append(first, item_tech, tech, 0);
		if (gold > 0) append(first, item_gold, gold_lump, gold);
	}
	return true;
}

// The caller tests all of eax. The original writes 0 or 1 at 0x00561618 and 0x0056160c.
bool researchable(Player who, int32_t tech) {
	return civ3::players::can_research(who, tech);
}
// The GOOD record i, and whether it is a luxury.
civ3::biq::Resource good_at(int32_t i) {
	return civ3::the_scenario().resources()[i];
}
bool luxury(int32_t i) {
	return static_cast<uint8_t>(civ3::biq::resource::is_luxury(good_at(i))) != 0;
}
bool can_export_good(Player p, int32_t other, int32_t good) {
	return static_cast<uint8_t>(civ3::players::can_import_from(p, other, good, true, 1, true)) != 0;
}
bool knows(int32_t q, int32_t third) {
	return (civ3::player(q).contact()[third] &
	        Player::has_contact) != 0;
}

// The end of a warning or a threat toward q: in a network game where either
// is a person, its contact's bit of new units cleared on all machines, else
// here.
void clear_contact_new(Player p, int32_t q) {
	if (civ3::net::is_multiplayer() && (civ3::game::player_is_human(p.id()) || civ3::game::player_is_human(civ3::player(q).id()))) {
		civ3::net::send_diplomacy(civ3::the_mp_object(), p.id(), q, contact_new, 1);
		return;
	}
	p.contact()[q] &= ~contact_new;
}

} // namespace

namespace civ3::players {

// Slot 0x80: negotiate_with each AI in the game it has contact with, from
// the one after the game's turn modulo the players' count (last_player),
// which it reads again after each.
void negotiate_all(Player p) {
	const int32_t start = civ3::checked_rem(the_game().turn(), the_game().last_player(), "player_negotiate_all");
	for (int32_t i = 0; i < the_game().last_player(); ++i) {
		const int32_t q = civ3::checked_rem(i + start, the_game().last_player(), "player_negotiate_all") + 1;
		if (q == p.id() || !civ3::game::player_in_game(civ3::player(q).id()) || civ3::game::player_is_human(civ3::player(q).id()) || !(p.contact()[q] & Player::has_contact))
			continue;
		p.negotiate_with(q);
	}
}

// The warning to a person q about its units in its territory: of the
// units of q's it sees on its own tiles, the one nearest a city of its (a
// unit that is not military counts 16 times as far), whose city's id the
// diplomacy screen's warning names for the screen's person. Then the
// contact's bit of new units cleared.
void warn_intruder(Player p, int32_t q) {
	if (civ3::game::player_is_human(civ3::player(q).id())) {
		int32_t best = far;
		City city = City::none();
		const IdList units = the_unit_list();
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || !units::is_visible_to(u, p.id(), 0)) continue;
			const int32_t id = p.id();
			const int32_t owner =
				units::has_ability(u, biq::UnitType::hidden_nationality) && id != -1 && id != 0 && id != u.owner() ? 0 : u.owner();
			if (owner != q) continue;
			const Map map = the_map();
			const Tile tile = civ3::map::tile_at(map, u.x(), u.y());
			if ((static_cast<uint32_t>(tile.get_territory()) & 0xFF) != static_cast<uint32_t>(p.id())) continue;
			const City nearest = civ3::map::nearest_city(u.x(), u.y(), p.id(), static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), civ3::City(0));
			if (!nearest) continue;
			int32_t distance = civ3::map::nearest_city_distance();
			// A bombard counts whether or not it is a cruise missile, but the
			// original asks which before and after a nuclear weapon's ability.
			const auto bombards = [&](bool missile) {
				return civ3::scenario::unit_type(u.type()).bombard_strength() > 0 &&
				       units::has_ability(u, biq::UnitType::cruise_missile) == missile;
			};
			const bool military = units::attack_strength(u) > 0 || units::defence_strength(u) > 0 ||
			                      bombards(false) || units::has_ability(u, biq::UnitType::nuclear) || bombards(true);
			if (!military) distance = static_cast<int32_t>(static_cast<uint32_t>(distance) << civilian_shift);
			if (distance < best) {
				best = distance;
				city = nearest;
			}
		}
		if (city && q == civ3::ui::screen_player().get())
			civ3::ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), static_cast<int32_t>(screen_warning), city.id(), p.id(), 1, 0, 1, TripleList::none(), TripleList::none());
	}
	clear_contact_new(p, q);
}

// The threat to a person q: q's count of threats (its relation 18 toward
// it) up by one, on all machines in a network game, the diplomacy screen's
// threat for the screen's person, and the contact's bit of new units
// cleared.
void threaten_intruder(Player p, int32_t q) {
	if (civ3::game::player_is_human(civ3::player(q).id())) {
		Field<int32_t> threats = civ3::player(q).relations()[p.id()][Player::threats];
		if (civ3::net::is_multiplayer()) {
			net::send_relation(the_mp_object(), q, p.id(), Player::threats, threats + 1);
		} else {
			threats = static_cast<int32_t>(static_cast<uint32_t>(threats) + 1);
		}
		if (q == civ3::ui::screen_player().get())
			civ3::ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), static_cast<int32_t>(screen_threat), 0, p.id(), 1, 0, 1, TripleList::none(), TripleList::none());
	}
	clear_contact_new(p, q);
}

// A luxury proposal to other: of the luxuries other could export, the one
// other values least (but above 0) on the second list; of its own, the one
// it values least above what other's markup needs short of other's
// treasury, on the first, with gold a turn that makes up the rest.
bool propose_luxury(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	int32_t other_slot_storage = other;
	const Player them = civ3::player(other);
	int32_t cheapest = dear, theirs = -1;
	for (int32_t i = 0; i < civ3::the_scenario().resource_count(); ++i) {
		if (!luxury(i) || !can_export_good(them, p.id(), i)) continue;
		const int32_t v = luxury_value(them, i, true, false);
		if (v > 0 && v < cheapest) {
			cheapest = v;
			theirs = i;
		}
	}
	if (theirs == -1) return false;

	civ3::storage_t<int32_t> gold_storage{};
	civ3::storage_t<int32_t> have_storage{};
	civ3::Local<int32_t> need = civ3::local_view<int32_t>(other_slot_storage), have = civ3::local_view<int32_t>(have_storage),
		gold = civ3::local_view<int32_t>(gold_storage);
	need = cheapest;
	need = markup(p, other, cheapest, haggle, by_attitude);
	cheapest = dear;
	int32_t ours = -1;
	for (int32_t i = 0; i < civ3::the_scenario().resource_count(); ++i) {
		if (!luxury(i) || !can_export_good(p, other, i)) continue;
		const int32_t v = luxury_value(p, i, true, false);
		if (v > 0 && v > static_cast<int32_t>(static_cast<uint32_t>(need) - static_cast<uint32_t>(them.gold_rest()) - static_cast<uint32_t>(them.gold_key())) && v < cheapest) {
			cheapest = v;
			ours = i;
		}
	}
	if (ours == -1) return false;
	have = cheapest;
	gold = 0;
	add_gold(p, other, gold.ptr(), have.ptr(), need.ptr(), true);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(first);
		clear(second);
		append(second, item_luxury, theirs, 0);
		append(first, item_luxury, ours, 0);
		const int32_t turns = gold / deal_turns + (gold % deal_turns > 0 ? 1 : 0);
		if (turns > 0) append(first, item_gold, gold_a_turn, turns);
	}
	return true;
}

// A tech proposal to other: of its techs that other can research and
// whose flavours suit it, the one other values least (or other's current
// research once it has one) where it would trade it to other (slot 0xa4),
// on the second list; the tech and gold of other's that make up its markup
// on the first.
bool propose_tech(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	int32_t other_slot_storage = other;

	civ3::storage_t<int32_t> gold_storage{};
	civ3::storage_t<int32_t> have_storage{};
	civ3::storage_t<int32_t> need_storage{};
	civ3::Local<int32_t> need = civ3::local_view<int32_t>(need_storage), have = civ3::local_view<int32_t>(have_storage),
		gold = civ3::local_view<int32_t>(gold_storage), tech = civ3::local_view<int32_t>(other_slot_storage);
	have = 0;
	need = 0;
	int32_t cheapest = dear, best = -1;
	const Player them = civ3::player(other);
	Field<int32_t> research = them.research();
	for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t) {
		if (!has_tech(p, t) || !researchable(them, t)) continue;
		const auto techs = civ3::the_scenario().techs();
		const auto civ = civ3::the_scenario().civilizations()[p.race()];
		const int32_t affinity = civ3::biq::flavors::affinity(civ3::biq::Flavors(civ3::the_scenario().flavors().get()), techs[t].flavours(), civ.flavours());
		if (affinity < civ3::players::tech_trade_flavor_min()) continue;
		if (best != -1 && research == t) continue;
		const int32_t v = civ3::players::tech_value(them, t, false, false);
		if (!static_cast<uint8_t>(p.would_trade_tech(t, other))) continue;
		if (v < cheapest || research == best) {
			cheapest = v;
			best = t;
		}
	}
	if (best == -1) return false;
	need = static_cast<int32_t>(static_cast<uint32_t>(need) + static_cast<uint32_t>(cheapest));
	need = markup(p, other, need, haggle, by_attitude);
	tech = -1;
	gold = 0;
	add_tech(p, other, tech.ptr(), have.ptr(), need.ptr());
	add_gold(p, other, gold.ptr(), have.ptr(), need.ptr(), false);
	if (have < need) return false;
	if (lists(first, second)) {
		clear(first);
		clear(second);
		append(second, item_tech, best, 0);
		if (tech != -1) append(first, item_tech, tech, 0);
		if (gold > 0) append(first, item_gold, gold_lump, gold);
	}
	return true;
}

bool propose_map_0(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	return propose_map(p, first, second, other, haggle, by_attitude, 0);
}
bool propose_map_1(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	return propose_map(p, first, second, other, haggle, by_attitude, 1);
}

// A proposal of communications to other: the first player in the game it
// has contact with and other has not, whose value it marks up, on the
// second list and in `third`; the first that other has contact with and it
// has not, and the tech and gold of other's that make up the rest, on the
// first.
bool propose_communications(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude, gaddr<int32_t> third) {
	int32_t other_slot_storage = other;
	if (!can_trade_communications(p, other)) return false;

	civ3::storage_t<int32_t> gold_storage{};
	civ3::storage_t<int32_t> tech_storage{};
	civ3::storage_t<int32_t> have_storage{};
	civ3::Local<int32_t> have = civ3::local_view<int32_t>(have_storage), need = civ3::local_view<int32_t>(other_slot_storage),
		tech = civ3::local_view<int32_t>(tech_storage), gold = civ3::local_view<int32_t>(gold_storage);
	have = 0;
	need = 0;
	int32_t ours = 1;
	for (;; ++ours) {
		if (ours >= int32_t{Player::count}) return false;
		if (civ3::game::player_in_game(civ3::player(ours).id()) && ours != p.id() && ours != other && (p.contact()[ours] & Player::has_contact) &&
		    !knows(other, ours))
			break;
	}
	need = static_cast<int32_t>(static_cast<uint32_t>(need) + static_cast<uint32_t>(communications_value(civ3::player(other), ours)));
	need = markup(p, other, need, haggle, by_attitude);
	int32_t theirs = -1;
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (civ3::game::player_in_game(civ3::player(r).id()) && r != p.id() && r != other && knows(other, r) &&
		    !(p.contact()[r] & Player::has_contact)) {
			theirs = r;
			have = static_cast<int32_t>(static_cast<uint32_t>(have) + static_cast<uint32_t>(communications_value(p, r)));
			break;
		}
	}
	tech = -1;
	gold = 0;
	add_tech(p, other, tech.ptr(), have.ptr(), need.ptr());
	add_gold(p, other, gold.ptr(), have.ptr(), need.ptr(), false);
	if (have < need) return false;
	if (lists(first, second) && third) {
		clear(first);
		clear(second);
		append(second, item_communications, ours, 0);
		if (theirs != -1) append(first, item_communications, theirs, 0);
		if (tech != -1) append(first, item_tech, tech, 0);
		if (gold > 0) append(first, item_gold, gold_lump, gold);
		civ3::deref(third) = ours;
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
bool propose(Player p, int32_t q, uint32_t forced) {

	civ3::storage_t<TripleList> second_storage{};
	civ3::storage_t<TripleList> first_storage{};
	const TripleList first = new_list(civ3::local_view<TripleList>(first_storage)), second = new_list(civ3::local_view<TripleList>(second_storage));
	const bool asked = static_cast<uint8_t>(forced) != 0;
	const bool haggle = !asked;
	const auto offline = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) == 0; };
	const auto done = [&](bool made) {
		clear(second);
		clear(first);
		return made;
	};
	const auto deliver = [&](uint32_t kind, uint32_t amount) {
		if (asked) kind = proposal_forced;
		if (civ3::game::player_is_human(civ3::player(q).id()) && the_game().is_offline_mp()) {
			queue_ai_deal(civ3::player(q), static_cast<int32_t>(kind), static_cast<int32_t>(amount), p.id(), static_cast<uint8_t>(forced), 0, 0, second, first);
		} else if (q == civ3::ui::screen_player().get()) {
			if (!offline()) {
				const civ3::net::MpPendingDeal pending = civ3::net::the_pending_deal();
				if (!pending.open()) {
					pending.open() = 1;
					pending.arg() = static_cast<int32_t>(amount);
					pending.civ() = p.id();
					pending.no_audience() = static_cast<uint8_t>(forced);
					pending.message() = static_cast<int32_t>(kind);
					pending.meeting() = 0;
					pending.their_proposal() = 0;
					const TripleList to_a = pending.our_offers(), to_b = pending.their_offers();
					clear(to_a);
					clear(to_b);
					for (const auto& [from, to] : {std::pair{second, to_a}, std::pair{first, to_b}})
						for (TripleNode node = *from.head(); node; node = *node.next()) {
							const TripleNode n = node;
							append(to, n.item()[0], n.item()[1], n.item()[2]);
						}
				}
			} else {
				ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), static_cast<int32_t>(kind), static_cast<int32_t>(amount), p.id(), static_cast<uint8_t>(forced), 0, 0, second, first);
			}
		}
		p.unknown_b30()[q] = meeting_wait;
		return done(true);
	};
	if (propose_luxury(p, first, second, q, haggle, offline()) && (asked || one_in(2)))
		return deliver(proposal_luxury, 0);
	if (propose_tech(p, first, second, q, haggle, offline()) && (asked || one_in(4)))
		return deliver(proposal_tech, 0);
	if (propose_map_1(p, first, second, q, haggle, offline()) && (asked || one_in(3)))
		return deliver(proposal_map, 0);
	if (propose_map_0(p, first, second, q, haggle, offline()) && (asked || one_in(2)))
		return deliver(proposal_map, 0);
	civ3::storage_t<int32_t> third_storage{};
	civ3::Local<int32_t> third = civ3::local_view<int32_t>(third_storage);
	if (propose_communications(p, first, second, q, haggle, offline(), gaddr<int32_t>{third.ptr()})) {
		if (!asked) crt_rand();
		return deliver(proposal_communications, static_cast<uint32_t>(third));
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
bool demand_tribute(Player p, TripleList demands, TripleList cleared, int32_t q) {

	civ3::storage_t<int32_t> tech_storage{};
	civ3::storage_t<int32_t> need_storage{};
	civ3::storage_t<int32_t> sum_storage{};
	civ3::Local<int32_t> sum = civ3::local_view<int32_t>(sum_storage), need = civ3::local_view<int32_t>(need_storage),
		tech = civ3::local_view<int32_t>(tech_storage);
	sum = 0;
	need = tribute_worth;
	int32_t third = -1;
	if (can_trade_communications(p, q) && sum < need) {
		int32_t best = 0, found = -1;
		for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
			if (!civ3::game::player_in_game(civ3::player(r).id()) || r == p.id() || r == q || !knows(q, r) || (p.contact()[r] & Player::has_contact))
				continue;
			const int32_t v = communications_value(p, r);
			if (v > best) {
				best = v;
				found = r;
			}
		}
		if (found != -1) {
			third = found;
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(best));
		}
	}
	// The best valued resource of a kind that q could export.
	const auto best_good = [&](bool strategic, int32_t& good) {
		if (sum >= need) return;
		int32_t best = 0, found = -1;
		for (int32_t i = 0; i < civ3::the_scenario().resource_count(); ++i) {
			const biq::Resource resource = the_scenario().resources()[i];
			const bool kind = strategic ? biq::resource::is_strategic(resource)
			                            : biq::resource::is_luxury(resource);
			if (!kind || !can_export_good(p, q, i)) continue;
			const int32_t v = strategic ? strategic_value(p, i, true, false)
			                            : luxury_value(p, i, true, false);
			if (v > best) {
				best = v;
				found = i;
			}
		}
		if (found != -1) {
			good = found;
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(best));
		}
	};
	int32_t strategic = -1, luxury = -1;
	best_good(true, strategic);
	best_good(false, luxury);
	tech = -1;
	add_tech(p, q, tech.ptr(), sum.ptr(), need.ptr());
	bool map_0 = false, map_1 = false;
	if (can_trade_maps(p, q) && sum < need) {
		int32_t v = static_cast<int32_t>(p.map_value(q, true));
		if (v > 0) {
			map_1 = true;
		} else {
			v = static_cast<int32_t>(p.map_value(q, false));
			if (v > 0) map_0 = true;
		}
		if (map_0 || map_1) sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(v));
	}
	int32_t gold = 0;
	if (sum < need) {
		const int32_t shortfall = static_cast<int32_t>(static_cast<uint32_t>(need) - static_cast<uint32_t>(sum));
		const int32_t has = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::player(q).gold_rest()) +
			static_cast<uint32_t>(civ3::player(q).gold_key()));
		gold = has > shortfall
		           ? static_cast<int32_t>(static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(has) - static_cast<uint32_t>(shortfall)) / deal_turns) + static_cast<uint32_t>(shortfall))
		           : has;
		if (gold >= tribute_gold_most) gold = tribute_gold_most;
		sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(gold));
	}
	if (sum == 0) return false;
	if (lists(demands, cleared)) {
		clear(demands);
		clear(cleared);
		if (third != -1) append(demands, item_communications, third, 0);
		if (strategic != -1) append(demands, item_strategic, strategic, 0);
		if (luxury != -1) append(demands, item_luxury, luxury, 0);
		if (map_0) append(demands, item_map, 0, 0);
		else if (map_1) append(demands, item_map, 1, 0);
		if (tech != -1) append(demands, item_tech, tech, 0);
		if (gold > 0) append(demands, item_gold, gold_lump, gold);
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
void negotiate_with(Player p, int32_t q) {

	civ3::storage_t<TripleList> theirs_list_storage{};
	civ3::storage_t<TripleList> ours_list_storage{};
	const TripleList ours_list = new_list(civ3::local_view<TripleList>(ours_list_storage)), theirs_list = new_list(civ3::local_view<TripleList>(theirs_list_storage));
	const auto done = [&] {
		clear(theirs_list);
		clear(ours_list);
	};
	if (p.at_war()[q]) return done();
	const Player them = civ3::player(q);
	const auto goods = [&] { return civ3::the_scenario().resource_count().get(); };
	const auto strategic = [&](int32_t i) {
		return static_cast<uint8_t>(civ3::biq::resource::is_strategic(good_at(i))) != 0;
	};
	const auto good_value = [&](Player who, int32_t i) {
		return strategic(i) ? strategic_value(who, i, true, false)
		                    : luxury_value(who, i, true, false);
	};
	const auto item_of = [&](int32_t i) { return strategic(i) ? item_strategic : item_luxury; };
	const auto apply = [&] {
		apply_trade(p, q, ours_list, theirs_list);
		apply_trade(them, p.id(), theirs_list, ours_list);
	};
	for (;;) {
		int32_t ours = -1, theirs = -1, best_ours = 0, best_theirs = 0;
		for (int32_t i = 0; i < goods(); ++i) {
			if (!civ3::biq::resource::is_tradable(good_at(i))) continue;
			if (can_export_good(p, q, i)) {
				const int32_t v = good_value(p, i);
				if (v > best_ours) {
					ours = i;
					best_ours = v;
				}
			} else if (can_export_good(them, p.id(), i)) {
				const int32_t v = good_value(them, i);
				if (v > best_theirs) {
					theirs = i;
					best_theirs = v;
				}
			}
		}
		if (ours == -1 && theirs == -1) break;
		if (ours == -1 && !players::exchanges_resource_with(p, q))
			break;
		if (ours != -1 && theirs == -1 &&
		    !players::exchanges_resource_with(them, p.id()))
			break;
		clear(ours_list);
		clear(theirs_list);
		if (ours == -1) append(ours_list, item_gold, gold_a_turn, 1);
		else append(ours_list, item_of(ours), ours, 0);
		if (theirs == -1) append(theirs_list, item_gold, gold_a_turn, 1);
		else append(theirs_list, item_of(theirs), theirs, 0);
		apply();
	}
	const auto income = [&](Player who) { return compute_income(who); };
	Field<int32_t> their_key = them.gold_key(), their_rest = them.gold_rest();
	bool traded;
	do {
		int32_t tech_in = -1, tech_out = -1, value_in = 0, value_out = 0;
		bool map_in = false, map_out = false;
		int32_t gold_in = 0, gold_out = 0, turns_in = 0, turns_out = 0;
		for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t) {
			const auto consider = [&](Player has, Player lacks, int32_t& best, int32_t& value) {
				if (!has_tech(has, t) || !researchable(lacks, t)) return;
				const int32_t v = static_cast<int32_t>(p.tech_value(t, false, false));
				if (!static_cast<uint8_t>(p.would_trade_tech(t, q))) return;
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
		if (can_trade_communications(p, q)) {
			for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
				if (!civ3::game::player_in_game(civ3::player(r).id()) || r == p.id() || r == q) continue;
				if (knows(q, r) && !(p.contact()[r] & Player::has_contact))
					in = static_cast<int32_t>(static_cast<uint32_t>(in) + static_cast<uint32_t>(communications_value(p, r)));
				if ((p.contact()[r] & Player::has_contact) && !knows(q, r))
					out = static_cast<int32_t>(static_cast<uint32_t>(out) + static_cast<uint32_t>(communications_value(them, r)));
			}
		}
		const auto rest = [&] {
			// A lump of gold, then gold a turn, from the side that gives less.
			if (out < in) {
				gold_out = in - out;
				if (gold_out >= civ3::players::treasury(p)) gold_out = civ3::players::treasury(p);
				out += gold_out;
			} else if (out > in) {
				gold_in = out - in;
				const int32_t has = their_rest + their_key;
				if (gold_in >= has) gold_in = has;
				in += gold_in;
			}
			if (out < in) {
				const int32_t gap = in - out;
				turns_out = gap / deal_turns;
				if (turns_out >= income(p) - 1) turns_out = income(p) - 1;
				const int32_t sum = turns_out * deal_turns;
				out += gap < sum ? gap : sum;
			} else if (out > in) {
				const int32_t gap = out - in;
				turns_in = gap / deal_turns;
				if (turns_in >= income(them) - 1) turns_in = income(them) - 1;
				const int32_t sum = turns_in * deal_turns;
				in += gap < sum ? gap : sum;
			}
		};
		if (can_trade_maps(p, q) && out != in) {
			const auto map_value = [&](Player who, int32_t other) {
				return civ3::players::map_value(who, other, false);
			};
			if (out < in) {
				map_out = true;
				if (map_value(them, p.id()) + out >= in) {
					out = in;
				} else {
					out += map_value(them, p.id());
					rest();
				}
			} else {
				map_in = true;
				const auto slot = [&] { return static_cast<int32_t>(p.map_value(q, false)); };
				if (slot() + in >= out) {
					in = out;
				} else {
					in += slot();
					rest();
				}
			}
		} else {
			rest();
		}
		const auto margin = [&] {
			return civ3::game::ai_trade_margin(the_game());
		};
		if (static_cast<int32_t>(static_cast<uint32_t>(margin()) * static_cast<uint32_t>(in)) / 100 <= out ||
		    static_cast<int32_t>(static_cast<uint32_t>(margin()) * static_cast<uint32_t>(out)) / 100 <= in)
			break;
		traded = true;
		if (in > 0) {
			Field<int32_t> mine = p.relations()[q][relation_trades];
			mine += 1;
			Field<int32_t> theirs = them.relations()[p.id()][relation_trades];
			theirs += 1;
		}
		const auto give_tech = [&](int32_t tech, Player to, int32_t to_id) {
			if (tech == -1) return;
			platform::process::debug_output(civ3::host_text(::source_literals::str_tech_traded.ptr()));
			if (civ3::net::is_multiplayer()) {
				traded = false;
				if (civ3::net::is_multiplayer_host())
					net::unlock_technology(the_mp_object(), to_id, tech, 0, 1, 1);
			} else {
				unlock_technology(to, tech, false, true, true);
			}
		};
		give_tech(tech_in, p, p.id());
		give_tech(tech_out, them, q);
		if (map_in) reveal_map(them, p.id(), false);
		if (map_out) reveal_map(p, q, false);
		if (gold_in > 0) {
			split_treasury(their_key, their_rest, their_rest + their_key - gold_in);
			split_treasury(p.gold_key(), p.gold_rest(), p.gold_rest() + gold_in + p.gold_key());
		}
		if (gold_out > 0) {
			split_treasury(p.gold_key(), p.gold_rest(), p.gold_rest() - gold_out + p.gold_key());
			split_treasury(their_key, their_rest, their_rest + their_key + gold_out);
		}
		if (turns_in > 0 || turns_out > 0) {
			clear(ours_list);
			clear(theirs_list);
			if (turns_in > 0) append(ours_list, item_gold, gold_a_turn, turns_in);
			if (turns_out > 0) append(theirs_list, item_gold, gold_a_turn, turns_out);
			apply();
		}
		if (can_trade_communications(p, q)) {
			for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
				if (r == p.id() || r == q || !civ3::game::player_in_game(civ3::player(r).id())) continue;
				if (knows(q, r) && !(p.contact()[r] & Player::has_contact))
					make_contact(p, r, true);
				if ((p.contact()[r] & Player::has_contact) && !knows(q, r))
					make_contact(them, r, true);
			}
		}
	} while (traded);
	if (can_trade_maps(p, q)) {
		reveal_map(them, p.id(), true);
		reveal_map(p, q, true);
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
void expire_deals(Player p) {

	civ3::storage_t<TripleList> offer_b_storage{};
	civ3::storage_t<TripleList> offer_a_storage{};
	const TripleList offer_a = new_list(civ3::local_view<TripleList>(offer_a_storage)), offer_b = new_list(civ3::local_view<TripleList>(offer_b_storage));
	const auto host = [&] { return civ3::net::is_multiplayer_host(); };
	const auto remove = [&](const TripleList& list, TripleNode node) {
		return triple_list::remove(list, node);
	};
	const auto next = [&](TripleNode node) { return node ? *node.next() : TripleNode::none(); };
	const auto peace_item = [&](TripleNode node) {
		const TripleNode n = node;
		return n.item()[0] == item_treaty && n.item()[1] == treaty_peace;
	};
	// An item of a deal ended on the side of `who` toward `other` (on all
	// machines in a network game, from `from` to `to`).
	const auto end_item = [&](Player who, int32_t other, int32_t from, int32_t to, TripleNode node) {
		const TripleNode n = node;
		if (civ3::net::is_multiplayer()) {
			if (p.id() == civ3::ui::screen_player().get() || (!civ3::game::player_is_human(p.id()) && host()))
				net::send_end_deal_item(the_mp_object(), from, to, n.item()[0], n.item()[1], n.item()[2]);
		} else {
			end_deal_item(who, other, n.item()[0], n.item()[1], n.item()[2]);
		}
	};
	bool peace = false;
	for (int32_t k = 1; k < int32_t{Player::count}; ++k) {
		if (!civ3::game::player_in_game(civ3::player(k).id()) || k == p.id()) continue;
		const TripleList theirs_list = civ3::player(k).lists()[p.id()];
		const TripleList mine_list = p.lists()[k];
		TripleNode theirs = *theirs_list.head(), mine = *mine_list.head();
		bool renewed = false, refused = false;
		if (!theirs) continue;
		do {
			if (!mine) break;
			const int32_t turn = mine.item()[2], mine_count = mine.item()[1],
			              their_count = theirs.item()[1];
			const int32_t now = the_game().turn();
			const bool ends = (turn == now && (their_count == 0 || mine_count == 0)) ||
			                  (!civ3::game::player_is_human(p.id()) && !civ3::game::player_is_human(civ3::player(k).id()) && turn <= the_game().turn() &&
			                   static_cast<uint8_t>(p.deal_ends(theirs, mine, k)));
			if (ends) {
				theirs = remove(theirs_list, theirs);
				mine = remove(mine_list, mine);
				const auto stays = [&](TripleNode node) { return peace_item(node) && civ3::game::player_in_game(civ3::player(k).id()) && civ3::game::player_in_game(civ3::player(p.id()).id()); };
				for (int32_t n = their_count; n > 0; --n) {
					const bool keep = !stays(theirs);
					end_item(p, k, p.id(), k, theirs);
					theirs = keep ? remove(theirs_list, theirs) : TripleNode::none();
				}
				for (int32_t n = mine_count; n > 0; --n) {
					const bool keep = !stays(mine);
					end_item(civ3::player(k), p.id(), k, p.id(), mine);
					mine = keep ? remove(mine_list, mine) : TripleNode::none();
				}
			} else if (civ3::game::player_is_human(p.id()) || !civ3::game::player_is_human(civ3::player(k).id()) || renewed || turn > the_game().turn()) {
				for (int32_t n = static_cast<int32_t>(static_cast<uint32_t>(their_count) + 1); n > 0; --n) theirs = next(theirs);
				for (int32_t n = static_cast<int32_t>(static_cast<uint32_t>(mine_count) + 1); n > 0; --n) mine = next(mine);
			} else {
				peace = false;
				clear(offer_a);
				clear(offer_b);
				// The items, but the header, copied to the offer's lists.
				const auto copy = [&](TripleNode node, int32_t count, const TripleList& to) {
					for (int32_t i = 0; i < static_cast<int32_t>(static_cast<uint32_t>(count) + 1); ++i) {
						if (i > 0) {
							if (peace_item(node)) peace = true;
							const TripleNode n = node;
							append(to, n.item()[0], n.item()[1], n.item()[2]);
						}
						node = next(node);
					}
					return node;
				};
				const TripleNode theirs_after = copy(theirs, their_count, offer_a);
				const TripleNode mine_after = copy(mine, mine_count, offer_b);
				bool end_all;
				if (peace) {
					end_all = their_count > 1 || mine_count > 1;
				} else {
					refused = static_cast<int32_t>(p.consider_trade(offer_a, offer_b, k, 0, 1, true, false, nullptr, nullptr, nullptr)) !=
					          answer_accept;
					end_all = refused || (the_game().preferences() & preference_renew_all);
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
						if (!peace_item(mine)) end_item(civ3::player(k), p.id(), k, p.id(), mine);
						mine = remove(mine_list, mine);
					}
				}
			}
		} while (theirs);
		if (!renewed) continue;
		uint32_t kind = refused ? renewal_refused : renewal_offered, again = 0;
		if (peace) {
			clear(offer_a);
			clear(offer_b);
			append(offer_b, item_treaty, treaty_peace, 0);
			append(offer_a, item_treaty, treaty_peace, 0);
			kind = renewal_peace;
			again = 1;
		}
		if (civ3::game::player_is_human(civ3::player(k).id()) && the_game().is_offline_mp()) {
			queue_ai_deal(civ3::player(k), static_cast<int32_t>(kind), 0, p.id(), 1, static_cast<uint8_t>(again), 0, offer_b, offer_a);
		} else if (k == civ3::ui::screen_player().get()) {
			if (!civ3::net::is_multiplayer()) {
				ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), static_cast<int32_t>(kind), 0, p.id(), 1, static_cast<uint8_t>(again), 0, offer_b, offer_a);
			} else if (const civ3::net::MpPendingDeal pending = civ3::net::the_pending_deal(); !pending.open()) {
				pending.open() = 1;
				pending.message() = static_cast<int32_t>(kind);
				pending.arg() = 0;
				pending.no_audience() = 1;
				pending.meeting() = static_cast<uint8_t>(again);
				pending.their_proposal() = 0;
				pending.civ() = p.id();
				const TripleList to_a = pending.our_offers(), to_b = pending.their_offers();
				clear(to_a);
				clear(to_b);
				for (const auto& [from, to] : {std::pair{offer_b, to_a}, std::pair{offer_a, to_b}})
					for (TripleNode node = *from.head(); node; node = *node.next()) {
						const TripleNode n = node;
						append(to, n.item()[0], n.item()[1], n.item()[2]);
					}
			}
		}
	}
	clear(offer_b);
	clear(offer_a);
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
void propose_treaties(Player p, int32_t q) {
	civ3::storage_t<TripleList> deal_storage{};
	const TripleList deal = new_list(civ3::local_view<TripleList>(deal_storage));
	const auto done = [&] { clear(deal); };
	const Player them = civ3::player(q);
	const auto draw = [&](uint32_t limit) {
		return (random::draw(the_game().random(), limit) & 0xFFFF) == 0;
	};
	const auto apply = [&] {
		apply_trade(p, q, deal, deal);
		apply_trade(them, p.id(), deal, deal);
	};
	// The gold that pays for a deal: `gold` from one treasury to the other,
	// each split anew.
	const auto pay = [&](Player from, Player to, int32_t gold) {
		split_treasury(from.gold_key(), from.gold_rest(), static_cast<int32_t>(static_cast<uint32_t>(from.gold_key()) + static_cast<uint32_t>(from.gold_rest()) - static_cast<uint32_t>(gold)));
		split_treasury(to.gold_key(), to.gold_rest(), static_cast<int32_t>(static_cast<uint32_t>(to.gold_rest()) + static_cast<uint32_t>(to.gold_key()) + static_cast<uint32_t>(gold)));
	};
	// Where it values a deal more than q, but not beyond q's value and
	// twice its treasury, it pays q the gap, up to its treasury.
	const auto worth = [&](int32_t ours, int32_t theirs) {
		return ours >= theirs && ours <= static_cast<int32_t>(static_cast<uint32_t>(theirs) + 2 * static_cast<uint32_t>(civ3::players::treasury(p)));
	};
	const auto pay_gap = [&](int32_t ours, int32_t theirs) {
		int32_t gap = static_cast<int32_t>(static_cast<uint32_t>(ours) - static_cast<uint32_t>(theirs));
		if (gap >= civ3::players::treasury(p)) gap = civ3::players::treasury(p);
		pay(p, them, gap);
	};
	if (p.at_war()[q]) {
		if (p.unknown_bb0()[q] != 0) return done();
		if (civ3::player(q).unknown_bb0()[p.id()] != 0) return done();
		int32_t chance = static_cast<int32_t>(4 * static_cast<uint32_t>(allies_against_count(p, q)) +
		                                      4 * static_cast<uint32_t>(allies_against_count(them, p.id())));
		const auto add = [&](int32_t n) { chance = static_cast<int32_t>(static_cast<uint32_t>(chance) + static_cast<uint32_t>(n)); };
		if (p.city_count() < static_cast<int32_t>(2 * static_cast<uint32_t>(optimal_city_count(p)))) add(1);
		if (civ3::player(q).city_count() <
		    static_cast<int32_t>(2 * static_cast<uint32_t>(optimal_city_count(them))))
			add(1);
		if (war_count(p, true) < 2) add(1);
		if (war_count(them, true) < 2) add(1);
		const auto low_rank = [&](int32_t rank) {
			const int32_t players = std::popcount(the_game().player_bits().get());
			return static_cast<int32_t>(static_cast<uint32_t>(rank_top) - static_cast<uint32_t>(rank)) <= static_cast<int32_t>(static_cast<uint32_t>(players) - 1) / 2;
		};
		if (low_rank(p.unknown_24())) add(1);
		if (low_rank(civ3::player(q).unknown_24())) add(1);
		const int32_t mine = p.relations()[q][Player::aggression];
		const int32_t theirs =
			civ3::player(q).relations()[p.id()][Player::aggression];
		if (mine >= theirs / 2 && theirs >= mine / 2) add(1);
		const auto governments = civ3::the_scenario().governments();
		if (governments[p.government()].war_weariness() == 0 || p.unknown_cb0()[q] < weary_war) add(2);
		if (governments[civ3::player(q).government()].war_weariness() ==
		        0 ||
		    civ3::player(q).unknown_cb0()[p.id()] < weary_war)
			add(2);
		if (shares_landmass(p, q)) add(2);
		// A city of `owner`'s on the landmass of a capital, as the other's
		// table of cities by landmass names it.
		const auto city_on_capital_landmass = [&](int32_t capital, civ3::Bytes by_landmass, int32_t owner) {
			const City city{the_city_list().object(capital).as<City>()};
			if (!city) return false;
			const Map map = the_map();
			const Tile tile = civ3::map::tile_at(map, city.x(), city.y());
			const int16_t landmass = static_cast<int16_t>(tile.get_landmass());
			const City there{(the_city_list().object(by_landmass.at<int32_t>(static_cast<uint32_t>(int32_t{landmass}) * sizeof(int32_t)))).as<City>()};
			return there && int32_t{there.owner()} == owner;
		};
		if (city_on_capital_landmass(p.capital(), civ3::Bytes(p.unknown_1608()), q)) add(2);
		if (city_on_capital_landmass(civ3::player(q).capital(),
		                             civ3::Bytes(civ3::player(q).unknown_1608()), p.id()))
			add(2);
		const auto aggression = [&](int32_t race) {
			const auto civ = civ3::the_scenario().civilizations()[race];
			return static_cast<int32_t>(civ.effective_aggression());
		};
		add(aggression(p.race()));
		add(aggression(civ3::player(q).race()));
		if (the_game().flags() & peace_easier) add(-1);
		const int32_t limit = static_cast<int32_t>(static_cast<uint32_t>(chance) - 1) < 1 ? 1 : static_cast<int32_t>(static_cast<uint32_t>(chance) - 1);
		if (!draw(static_cast<uint32_t>(limit))) return done();
		const int32_t ours = peace_value(p, q);
		const int32_t theirs_value = peace_value(them, p.id());
		clear(deal);
		prepend(deal, item_treaty, treaty_peace, 0);
		apply();
		if (ours > theirs_value) {
			int32_t gap = static_cast<int32_t>(static_cast<uint32_t>(ours) - static_cast<uint32_t>(theirs_value));
			if (gap >= civ3::players::treasury(p)) gap = civ3::players::treasury(p);
			pay(p, them, gap);
		} else {
			int32_t gap = static_cast<int32_t>(static_cast<uint32_t>(theirs_value) - static_cast<uint32_t>(ours));
			if (gap >= civ3::players::treasury(them)) gap = civ3::players::treasury(them);
			pay(them, p, gap);
		}
		p.make_alliance_peace(q);
		return done();
	}
	if (static_cast<int32_t>(p.mood_toward(q, 0)) == mood_hostile) return done();
	if (can_sign_passage(p, q, 0) && draw(4)) {
		clear(deal);
		prepend(deal, item_treaty, treaty_passage, 0);
		apply();
	}
	if (can_sign_pact(p, q, false) && pact_count(p) < 2 &&
	    pact_count(them) < 2 && draw(0x10)) {
		const int32_t ours = pact_value(p, q);
		const int32_t theirs = pact_value(them, p.id());
		if (worth(ours, theirs)) {
			clear(deal);
			append(deal, item_treaty, treaty_pact, 0);
			if (can_sign_passage(p, q, 0)) prepend(deal, item_treaty, treaty_passage, 0);
			apply();
			pay_gap(ours, theirs);
		}
	}
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (r == p.id() || r == q || !civ3::game::player_in_game(civ3::player(r).id()) || !p.at_war()[r]) continue;
		if (civ3::player(q).at_war()[r]) continue;
		if (!knows(q, r)) continue;
		const bool embargo = draw(2);
		const bool now = draw(2);
		if (!now) continue;
		if (!embargo && civ3::player(q).unknown_bb0()[r] != 0)
			continue;
		if (embargo ? !can_sign_embargo(p, q, r, false)
		            : !can_sign_alliance(p, q, r, false))
			continue;
		if (static_cast<int32_t>(p.mood_toward(r, 0)) == 0) continue;
		if (mood_toward(them, r, 0) == 0) continue;
		const auto value = [&](Player who, int32_t other) {
			return embargo ? embargo_value(who, other, r)
			               : alliance_value(who, other, r);
		};
		const int32_t ours = value(p, q);
		const int32_t theirs = value(them, p.id());
		if (!worth(ours, theirs)) continue;
		clear(deal);
		append(deal, embargo ? item_embargo : item_alliance, r, 0);
		if (!embargo && can_sign_passage(p, q, 0)) prepend(deal, item_treaty, treaty_passage, 0);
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
void make_alliance_peace(Player p, int32_t q) {
	civ3::storage_t<TripleList> deal_storage{};
	const TripleList deal = new_list(civ3::local_view<TripleList>(deal_storage));
	if (!biq::game_setup::has_alliances(civ3::the_scenario().game_setup()))
		return clear(deal);
	const auto alliance = [&](int32_t race) {
		return biq::game_setup::civ_alliance(civ3::the_scenario().game_setup(), race);
	};
	const auto race_of = [&](int32_t r) { return civ3::player(r).race().get(); };
	const int32_t ours = alliance(p.race()), theirs = alliance(race_of(q));
	for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
		if (!civ3::game::player_in_game(civ3::player(r).id())) continue;
		const int32_t first = alliance(race_of(r));
		if (first != ours && first != theirs) continue;
		if (first == 0 && r != q && r != p.id()) continue;
		for (int32_t s = r + 1; s < int32_t{Player::count}; ++s) {
			const Player other = civ3::player(s);
			if (!(the_game().player_bits() & civ3::bit(other.id()))) continue;
			const int32_t second = alliance(other.race());
			if (!civ3::player(r).at_war()[s]) continue;
			if (second == first || (second != ours && second != theirs)) continue;
			if (second == 0 && s != q && s != p.id()) continue;
			peace_value(civ3::player(r), s);
			peace_value(other, r);
			clear(deal);
			append(deal, item_treaty, treaty_peace, 0);
			civ3::player(r).unknown_bb0()[s] = 0;
			civ3::player(s).unknown_bb0()[r] = 0;
			apply_trade(civ3::player(r), s, deal, deal);
			apply_trade(other, r, deal, deal);
		}
	}
	clear(deal);
}

// Slot 0x74, the meeting that the start of its turn holds with q when its
// contact has bit 2. With a person: with `propose`, a proposal (propose),
// else the warning where q's units came into its territory; without, the
// diplomacy screen's greeting for the screen's person and, outside a
// network game, a wait before the next meeting. With an AI: bit 2 of the
// contact cleared both ways (on all machines in a network game with a
// person), then negotiate_with each way.
void hold_meeting(Player p, int32_t q, bool propose) {
	if (civ3::game::player_is_human(civ3::player(q).id())) {
		if (propose) {
			if (!players::propose(p, q, true) && (p.contact()[q] & contact_new))
				players::warn_intruder(p, q);
			return;
		}
		if (q == civ3::ui::screen_player().get())
			civ3::ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), 0, 0, p.id(), 1, 0, 0, TripleList::none(), TripleList::none());
		if (!civ3::net::is_multiplayer()) p.unknown_b30()[q] = meeting_wait;
		return;
	}
	if (civ3::net::is_multiplayer() && (civ3::game::player_is_human(p.id()) || civ3::game::player_is_human(civ3::player(q).id()))) {
		net::send_diplomacy(the_mp_object(), p.id(), q, contact_meeting, 1);
		net::send_diplomacy(the_mp_object(), q, p.id(), contact_meeting, 1);
	} else {
		p.contact()[q] &= ~contact_meeting;
		civ3::player(q).contact()[p.id()] &= ~contact_meeting;
	}
	p.negotiate_with(q);
	players::negotiate_with(civ3::player(q), p.id());
}

// The loan it offers `other` (0x0043c9b0): a quarter of its treasury now,
// for gold a turn. None while a third player keeps other from trading with
// it (third_of_relation_1), while its treasury is under 16 a city (and
// 1000 over the count of its small wonders of flag 8, as the screen's
// choice asks of the person), or for a quarter under 25; else, where
// other's gold makes up its markup of the sum, the deal: the lump in
// `second`, the payments in `first`.
bool propose_loan(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	civ3::storage_t<int32_t> need_storage = static_cast<int32_t>(haggle);
	civ3::storage_t<int32_t> gold_storage = static_cast<int32_t>(by_attitude);
	int32_t other_slot_storage = other;
	if (third_of_relation_1(civ3::player(other), p.id()) != -1) return false;
	int32_t reserve = static_cast<int32_t>(static_cast<uint32_t>(p.city_count()) * static_cast<uint32_t>(loan_reserve_per_city));
	const int32_t wonders = count_wonders_with_small_flag(p, 8, City(0));
	if (wonders > 0) reserve = static_cast<int32_t>(static_cast<uint32_t>(reserve) + static_cast<uint32_t>(1000 / wonders));
	if (civ3::players::treasury(p) < reserve) return false;
	const int32_t lump = civ3::players::treasury(p) / 4;
	if (lump < loan_least) return false;

	civ3::Local<int32_t> have = civ3::local_view<int32_t>(other_slot_storage), need = civ3::local_view<int32_t>(need_storage),
		gold = civ3::local_view<int32_t>(gold_storage);
	const int32_t asked = markup(p, other, lump, haggle, by_attitude);
	need = asked;
	have = 0;
	gold = 0;
	add_gold(p, other, gold.ptr(), have.ptr(), need.ptr(), true);
	if (have < asked) return false;
	if (lists(first, second)) {
		clear(first);
		clear(second);
		append(second, item_gold, gold_lump, lump);
		const int32_t turns = gold / deal_turns + (gold % deal_turns > 0 ? 1 : 0);
		if (turns > 0) append(first, item_gold, gold_a_turn, turns);
	}
	return true;
}

// The right of passage it offers `other` (0x0043dab0), each side's for the
// other's: none while a third player keeps other from it
// (third_of_relation_3), where they may not sign one, or where its value
// to it is under its markup of the value to other.
bool propose_passage(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude) {
	const Player them = civ3::player(other);
	if (third_of_relation_3(them, p.id()) != -1) return false;
	if (!can_sign_passage(p, other, 0)) return false;
	const int32_t have = passage_value(p, other);
	const int32_t theirs = passage_value(them, p.id());
	if (have < markup(p, other, theirs, haggle, by_attitude)) return false;
	if (lists(first, second)) {
		clear(first);
		clear(second);
		append(second, item_treaty, treaty_passage, 0);
		append(first, item_treaty, treaty_passage, 0);
	}
	return true;
}

// Its terms for peace with q (0x0043d610), whom it is at war with and need
// not wait for (unknown_bb0): peace both ways, and of q's a city, or else
// every tech it can research and all the gold. The city is the one its
// table by landmass names for a tile's landmass, if q's and not q's
// capital, else q's nearest to its own capital but q's capital; without
// either capital, none.
bool peace_terms(Player p, TripleList first, TripleList second, int32_t q) {
	if (!p.at_war()[q]) return false;
	if (p.unknown_bb0()[q] > 0) return false;
	const IdList cities = the_city_list();
	const City mine{cities.object(p.capital()).as<City>()};
	const City theirs{cities.object(civ3::player(q).capital()).as<City>()};
	City city{0};
	if (mine && theirs) {
		// The original takes the tile's row from q's capital and its column
		// from its own: the landmass is that tile's, not either capital's.
		const Map map = the_map();
		const Tile tile = civ3::map::tile_at(map, mine.x(), theirs.y());
		const int16_t landmass = static_cast<int16_t>(tile.get_landmass());
		city = City{(cities.object(p.unknown_1608()[int32_t{landmass}])).as<City>()};
		if (!city || int32_t{city.owner()} != q || city == theirs)
			city = (civ3::map::nearest_city(int32_t{mine.x()}, int32_t{mine.y()}, q, static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), static_cast<int32_t>(0xFFFFFFFFu), theirs));
	}
	if (!lists(first, second)) return true;
	clear(first);
	clear(second);
	append(second, item_treaty, treaty_peace, 0);
	append(first, item_treaty, treaty_peace, 0);
	if (city) {
		append(first, item_city, city.id(), 0);
		return true;
	}
	for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t)
		if (has_tech(civ3::player(q), t) && researchable(p, t))
			append(first, item_tech, t, 0);
	const int32_t gold =
		static_cast<int32_t>(static_cast<uint32_t>(civ3::player(q).gold_rest()) +
	                         static_cast<uint32_t>(civ3::player(q).gold_key()));
	if (gold > 0) append(first, item_gold, gold_lump, gold);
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
bool make_up_deal(Player p, TripleList first, TripleList second, int32_t other, uint32_t random_adjust, uint32_t by_attitude, bool demanding) {
	int32_t other_slot_storage = other;
	if (!lists(first, second)) return false;

	civ3::storage_t<int32_t> lump_storage{};
	civ3::storage_t<int32_t> lasting_storage{};
	civ3::storage_t<int32_t> shortfall_storage{};
	civ3::storage_t<int32_t> limit_storage{};
	civ3::storage_t<int32_t> sum_storage{};
	civ3::Local<int32_t> sum = civ3::local_view<int32_t>(sum_storage), limit = civ3::local_view<int32_t>(limit_storage),
		shortfall = civ3::local_view<int32_t>(shortfall_storage), lasting = civ3::local_view<int32_t>(lasting_storage),
		lump = civ3::local_view<int32_t>(lump_storage), a_turn = civ3::local_view<int32_t>(other_slot_storage);
	const Player them = civ3::player(other);
	const int32_t answer =
		demanding ? static_cast<int32_t>(p.consider_trade(first, second, other, random_adjust, by_attitude, false, true, shortfall.ptr(), lasting.ptr(), nullptr))
				  : consider_trade(them, second, first, p.id(), random_adjust, by_attitude, false, true, shortfall.ptr().as<int32_t>(), lasting.ptr().as<int32_t>(), gaddr<int32_t>(nullptr));
	if (answer == answer_never || shortfall == 0) return false;
	bool once = true, over_turns = true;
	if (demanding)
		over_turns = lasting == shortfall || third_of_relation_1(them, p.id()) == -1;
	else
		once = lasting == 0 || third_of_relation_1(p, other) == -1;
	bool all_gold = true, has_lump = false, has_a_turn = false;
	for (TripleNode at = *second.head(); at; at = *at.next()) {
		const TripleNode node = at;
		if (node.item()[0] != item_gold)
			all_gold = false;
		else if (node.item()[1] == gold_lump)
			has_lump = true;
		else if (node.item()[1] == gold_a_turn)
			has_a_turn = true;
	}
	if (demanding) {
		const int32_t owed = static_cast<int32_t>(0u - static_cast<uint32_t>(shortfall));
		limit = static_cast<int32_t>(static_cast<uint32_t>(owed) + static_cast<uint32_t>(owed / 10));
	} else {
		// The most whose markup by other stays within the shortfall.
		int32_t value = shortfall;
		const auto marked = [&] {
			return ai_adjust_value(them, p.id(), value, (random_adjust & 0xFF) != 0, (by_attitude & 0xFF) != 0);
		};
		while (marked() > shortfall) value = static_cast<int32_t>(static_cast<uint32_t>(value) - 1);
		limit = static_cast<int32_t>(static_cast<uint32_t>(value) + static_cast<uint32_t>(value / -10));
	}
	const int32_t most = limit;
	// A candidate among the two most valued of its kind, `taken` being the
	// value of what was picked before: none once the two reach the limit, nor,
	// unless demanding, one that would pass it beside the better of the two;
	// else it takes the lesser's place.
	const auto consider = [&](int32_t value, int32_t item, int32_t& value_a, int32_t& item_a, int32_t& value_b,
	                          int32_t& item_b, int32_t taken) {
		if (static_cast<int32_t>(static_cast<uint32_t>(value_a) + static_cast<uint32_t>(value_b) + static_cast<uint32_t>(taken)) >= most) return;
		const int32_t better = value_a > value_b ? value_a : value_b;
		if (!demanding && static_cast<int32_t>(static_cast<uint32_t>(better) + static_cast<uint32_t>(value) + static_cast<uint32_t>(taken)) > most) return;
		if (value > value_a && !(value > value_b && value_a >= value_b)) {
			value_a = value;
			item_a = item;
		} else if (value > value_b) {
			value_b = value;
			item_b = item;
		}
	};
	const auto strategic = [&](int32_t i) {
		return static_cast<uint8_t>(civ3::biq::resource::is_strategic(good_at(i))) != 0;
	};
	int32_t good_a = -1, good_b = -1, good_value_a = 0, good_value_b = 0;
	if (over_turns) {
		for (int32_t i = 0; i < civ3::the_scenario().resource_count(); ++i) {
			if (!civ3::biq::resource::is_tradable(good_at(i))) continue;
			if (!can_export_good(p, other, i)) continue;
			const int32_t value = strategic(i) ? strategic_value(p, i, true, false)
			                                   : luxury_value(p, i, true, false);
			consider(value, i, good_value_a, good_a, good_value_b, good_b, 0);
		}
	}
	sum = static_cast<int32_t>(static_cast<uint32_t>(good_value_a) + static_cast<uint32_t>(good_value_b));
	int32_t contact = -1;
	if (once && can_trade_communications(p, other) && sum < most) {
		int32_t best = 0;
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (!civ3::game::player_in_game(civ3::player(k).id()) || k == p.id() || k == other || !knows(other, k)) continue;
			if (p.contact()[k] & Player::has_contact) continue;
			const int32_t value = communications_value(p, k);
			if (value <= best) continue;
			if (!demanding && static_cast<int32_t>(static_cast<uint32_t>(value) + static_cast<uint32_t>(sum)) > most) continue;
			best = value;
			contact = k;
		}
		if (contact != -1) sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(best));
	}
	int32_t tech_a = -1, tech_b = -1, tech_value_a = 0, tech_value_b = 0;
	if (once) {
		for (int32_t t = 0; t < civ3::the_scenario().tech_count(); ++t) {
			if (!has_tech(them, t) || !researchable(p, t)) continue;
			const int32_t value = static_cast<int32_t>(p.tech_value(t, false, false));
			if (!static_cast<uint8_t>(p.would_trade_tech(t, other))) continue;
			consider(value, t, tech_value_a, tech_a, tech_value_b, tech_b, sum);
		}
	}
	sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(tech_value_a) + static_cast<uint32_t>(tech_value_b));
	int32_t map = -1;
	if (once && can_trade_maps(p, other) && sum < most) {
		for (const int32_t sub_kind : {0, 1}) {
			const int32_t value =
				p.map_value(other, static_cast<uint8_t>(sub_kind) != 0);
			if (value <= 0 || (!demanding && static_cast<int32_t>(static_cast<uint32_t>(value) + static_cast<uint32_t>(sum)) > most)) continue;
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(value));
			map = sub_kind;
			break;
		}
	}
	lump = 0;
	if (once && !all_gold && !has_lump)
		ai_add_gold(p, other, lump.ptr().as<int32_t>(), sum.ptr().as<int32_t>(), limit.ptr().as<int32_t>(), demanding, false);
	a_turn = 0;
	if (over_turns && !all_gold && !has_a_turn)
		ai_add_gold(p, other, a_turn.ptr().as<int32_t>(), sum.ptr().as<int32_t>(), limit.ptr().as<int32_t>(), demanding, true);
	if (demanding ? sum < most : sum > most) return false;
	for (const int32_t good : {good_a, good_b})
		if (good != -1) append(first, strategic(good) ? item_strategic : item_luxury, good, 0);
	if (contact != -1) append(first, item_communications, contact, 0);
	for (const int32_t tech : {tech_a, tech_b})
		if (tech != -1) append(first, item_tech, tech, 0);
	if (map != -1) append(first, item_map, map, 0);
	const int32_t turns = a_turn / deal_turns + (a_turn % deal_turns > 0 && demanding ? 1 : 0);
	if (turns > 0) append(first, item_gold, gold_a_turn, turns);
	if (lump > 0) append(first, item_gold, gold_lump, lump);
	return true;
}

// Whether q's units crowd it (0x00440cc0): on the land tiles of its
// territory that q's units hold, at least a unit to three of its cities.
bool crowded_by(Player p, int32_t q) {
	const Map map = the_map();
	int32_t units = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error("player_ai_crowded_by");
		const int32_t y = i / half;
		const int32_t x = (i % half) * 2 + (y & 1);
		const auto tile = [&] {
			return map::tile(map, static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF));
		};
		if (static_cast<uint8_t>(tile().is_water())) continue;
		if ((static_cast<uint32_t>(tile().get_territory()) & 0xFF) != static_cast<uint32_t>(p.id())) continue;
		if (map::combat_occupier_at(x & 0xFFFF, y & 0xFFFF, p.id(), true) != q) continue;
		units = static_cast<int32_t>(static_cast<uint32_t>(units) + static_cast<uint32_t>(map::count_units_at(x & 0xFFFF, y & 0xFFFF, 4, p.id(), 0, -1)));
	}
	return units >= static_cast<int32_t>(static_cast<uint32_t>(p.city_count()) + 2) / 3;
}

// A value it asks for (the AI's markup): outside a network game, with
// `haggle`, a random share of up to twice the difficulty in percent more;
// with `by_attitude`, more by its hostility toward other and its
// civilization's aggression, over half the map's height and width. The
// original computes the share from a word of the game's random draw.
int32_t ai_adjust_value(Player p, int32_t other, int32_t value, bool haggle, bool by_attitude) {
	const civ3::Game game = civ3::the_game();
	int32_t v = value;
	if (haggle && !civ3::net::is_multiplayer()) {
		const int32_t share = static_cast<int32_t>(random::draw(game.random(), static_cast<int32_t>(static_cast<uint32_t>(game.difficulty()) * 2)) & 0xFFFF);
		v = static_cast<int32_t>(static_cast<uint32_t>(share + 100) * static_cast<uint32_t>(value)) / 100;
	}
	if (!by_attitude) return v;
	const int32_t hostility = static_cast<int32_t>(p.attitude_toward(other, false));
	const civ3::biq::Civilization civ = civ3::the_scenario().civilizations()[p.race()];
	const int32_t aggression =
	    static_cast<int32_t>(static_cast<uint32_t>(static_cast<int32_t>(civ.effective_aggression()) + 2) * static_cast<uint32_t>(game.difficulty()));
	const civ3::Map map = civ3::the_map();
	const int32_t half = static_cast<int32_t>(static_cast<uint32_t>(map.height()) + static_cast<uint32_t>(map.width())) / 2;
	int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(aggression) * static_cast<uint32_t>(hostility));
	if (hostility > 0) scaled = static_cast<int32_t>(static_cast<uint32_t>(scaled) * 2);
	if (half == 0 || (scaled == INT32_MIN && half == -1)) civ3::divide_error("player_ai_adjust_value");
	const int32_t markup = static_cast<int32_t>(static_cast<uint32_t>(scaled / half) + static_cast<uint32_t>(aggression) + 100);
	return static_cast<int32_t>(static_cast<uint32_t>(markup) * static_cast<uint32_t>(v)) / 100;
}

// The gold other can add to `have` toward `need`, into `gold`: from its
// treasury, or as payments a turn (`a_turn`) from its income (twenty turns
// of it for a person's, else of what it makes beyond a gold a city and one
// more). Where `round`, the sum's tens rounded up (a turn's payments by a
// tenth less, as they count); else above 20 rounded down, after asking
// whether the game is a network game. The original reads no ecx.
void ai_add_gold(Player, int32_t other, gaddr<int32_t> gold, gaddr<int32_t> have, gaddr<int32_t> need, bool round, bool a_turn) {
	if (!gold || !have || !need) return;
	const Player q = civ3::player(other);
	Field<int32_t> out = civ3::deref(gold), sum = civ3::deref(have);
	int32_t available;
	if (!a_turn) {
		available = civ3::players::treasury(q);
	} else if (civ3::game::player_is_human(q.id())) {
		available = static_cast<int32_t>(static_cast<uint32_t>(compute_income(q)) * 20);
	} else {
		const int32_t cities = q.city_count();
		const int32_t spare = static_cast<int32_t>(static_cast<uint32_t>(compute_income(q)) - static_cast<uint32_t>(cities) - 1);
		available = spare < 0 ? 0 : static_cast<int32_t>((static_cast<uint32_t>(compute_income(q)) - static_cast<uint32_t>(q.city_count()) - 1) * 20);
	}
	if (available <= 0) return;
	const int32_t wanted = civ3::deref(need);
	if (sum.get() >= wanted) return;
	const int32_t short_by = static_cast<int32_t>(static_cast<uint32_t>(wanted) - static_cast<uint32_t>(sum.get()));
	int32_t asked = short_by;
	if (round && a_turn) {
		for (int32_t nine = static_cast<int32_t>(static_cast<uint32_t>(asked) * 9); nine / 10 < short_by; nine = static_cast<int32_t>(static_cast<uint32_t>(nine) + 9)) ++asked;
	}
	out = available > asked ? asked : available;
	if (round) {
		const int32_t g = out;
		if (g > 0x19) {
			int32_t up = 10 - g % 10;
			if (up < 10) {
				if (static_cast<int32_t>(static_cast<uint32_t>(g) + static_cast<uint32_t>(up)) > available) up = static_cast<int32_t>(static_cast<uint32_t>(available) - static_cast<uint32_t>(g));
				out = static_cast<int32_t>(static_cast<uint32_t>(g) + static_cast<uint32_t>(up));
			}
		}
		if (a_turn) {
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum.get()) + static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(out.get()) * 9) / 10));
			return;
		}
	} else {
		civ3::net::is_multiplayer();
		const int32_t g = out;
		if (g > 0x14 && g % 10 > 0) out = static_cast<int32_t>(static_cast<uint32_t>(g) - static_cast<uint32_t>(g % 10));
	}
	sum = static_cast<int32_t>(static_cast<uint32_t>(sum.get()) + static_cast<uint32_t>(out.get()));
}

// Its offer of peace to q, at war with it, into the deal's lists (`ask`,
// what it asks of q, and `give`): peace both ways, and where it asks less
// than q would give (or with `insist`, as much at least), q's captives in
// its capital where they share a landmass, a tech and gold, at once and a
// turn, that make up the difference. Whether it offers one. The walk of the
// capital's units keeps its next in a local 0x1c below the entry esp, and
// the values and the gold and tech are the locals 0x18 to 4 below it that
// the makeweights fill.
bool ai_offer_peace(Player p, TripleList ask, TripleList give, int32_t q, bool insist) {
	civ3::storage_t<int32_t> walk_storage{};

	civ3::storage_t<int32_t> a_turn_storage{};
	civ3::storage_t<int32_t> lump_storage{};
	civ3::storage_t<int32_t> tech_storage{};
	civ3::storage_t<int32_t> theirs_storage{};
	civ3::storage_t<int32_t> ours_storage{};
	const gaddr<int32_t> ours = civ3::local_view<int32_t>(ours_storage).ptr(), theirs = civ3::local_view<int32_t>(theirs_storage).ptr(), tech = civ3::local_view<int32_t>(tech_storage).ptr(), lump = civ3::local_view<int32_t>(lump_storage).ptr(), a_turn = civ3::local_view<int32_t>(a_turn_storage).ptr();
	if (!p.at_war()[q]) return false;
	civ3::deref(ours) = peace_value(p, q);
	const Player them = civ3::player(q);
	civ3::deref(theirs) = peace_value(them, p.id());
	const City capital{civ3::the_city_list().object(them.capital()).as<City>()};
	bool captives = false;
	const auto walk_captives = [&](auto&& each) {
		const Map map = civ3::the_map();
		const int32_t x = capital.x(), y = capital.y();
		if (!map::in_bounds(map, x, y)) return;
		const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
		const IdList units = civ3::the_unit_list();
		for (int32_t slot = walk.first(civ3::map::tile_at(map, x, y));
		     slot != -1; slot = walk.after()) {
			const Unit u = find_unit(units, slot);
			if (u && u.type() == civ3::the_scenario().rules().captured_unit()) each(u);
		}
	};
	if (capital && shares_landmass(p, q)) {
		int32_t sum = 0;
		walk_captives([&](const Unit& u) {
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(unit_value(p, u.id())));
			sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(unit_value(them, u.id())));
		});
		Field<int32_t> mine = civ3::deref(ours);
		if (sum > 0 && (insist || static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(mine.get())) <= civ3::deref(theirs))) {
			captives = true;
			mine = static_cast<int32_t>(static_cast<uint32_t>(mine.get()) + static_cast<uint32_t>(sum));
		}
	}
	civ3::deref(tech) = -1;
	civ3::deref(lump) = 0;
	civ3::deref(a_turn) = 0;
	tech_to_make_up(p, q, tech, ours, theirs, insist);
	ai_add_gold(p, q, lump, ours, theirs, insist, false);
	ai_add_gold(p, q, a_turn, ours, theirs, insist, true);
	const int32_t asked = civ3::deref(ours), offered = civ3::deref(theirs);
	if (insist ? asked < offered : asked > offered) return false;
	if (!ask || !give) return true;
	clear(ask);
	clear(give);
	append(give, item_peace, 0, 0);
	append(ask, item_peace, 0, 0);
	if (captives && capital) walk_captives([&](const Unit& u) { append(ask, item_unit, u.id(), 0); });
	if (civ3::deref(tech) != -1) append(ask, item_tech, civ3::deref(tech), 0);
	if (civ3::deref(lump) > 0) append(ask, item_gold, gold_lump, civ3::deref(lump));
	const int32_t per_turn = civ3::deref(a_turn);
	const int32_t turns = per_turn / deal_turns + (per_turn % deal_turns > 0 && insist ? 1 : 0);
	if (turns > 0) append(ask, item_gold, gold_a_turn, turns);
	return true;
}

} // namespace civ3::players

