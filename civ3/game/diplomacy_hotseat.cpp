// The players' deals as the diplomacy screen's clicks reach them
// (civ3/include/civ3/ui/diplomacy_click.h): a hotseat game's deal between
// two people, and the nodes of the deals in force.

#include "civ3/ui/diplomacy_click.h"

#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(triple_list_prepend);

namespace civ3::players {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The screen's player and `other` have no longer accepted their deal.
void take_back_acceptance(rc::Cpu& c, int32_t other) {
	const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
	player(c, u32(screen)).hotseat_accepted()[u32(other)] = 0;
	player(c, u32(other)).hotseat_accepted()[u32(screen)] = 0;
}

} // namespace

void toggle_hotseat_accepted(rc::Cpu&, Player p, int32_t other) {
	p.hotseat_accepted()[u32(other)] = p.hotseat_accepted()[u32(other)] == 0;
}

uint8_t hotseat_accepted(rc::Cpu&, Player p, int32_t other) { return p.hotseat_accepted()[u32(other)]; }

TripleList hotseat_offers(rc::Cpu&, Player p, int32_t other) { return p.hotseat_offers()[u32(other)]; }

void hotseat_offer_first(rc::Cpu& c, Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	call_method(c, civ3_triple_list_prepend, p.hotseat_offers()[u32(other)].addr, {u32(kind), u32(id), u32(amount)});
	take_back_acceptance(c, other);
}

void hotseat_offer(rc::Cpu& c, Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	direct<triple_list::append>(c, p.hotseat_offers()[u32(other)], kind, id, amount);
	take_back_acceptance(c, other);
}

void hotseat_withdraw(rc::Cpu& c, Player p, int32_t kind, int32_t id, int32_t amount, int32_t other) {
	const TripleList offers = p.hotseat_offers()[u32(other)];
	for (uint32_t at = offers.head().get(); at; at = TripleNode(c, at).next().get()) {
		const TripleNode node(c, at);
		if (node.item()[2] != amount || node.item()[0] != kind || node.item()[1] != id) continue;
		unlink(offers, node);
		call_virtual(c, at, 0, {1});
		offers.count() -= 1;
		break;
	}
	take_back_acceptance(c, other);
}

TripleNode first_deal_node(rc::Cpu& c, Player p, int32_t other) {
	return {c, p.lists()[u32(other)].head().get()};
}

TripleNode next_deal_node(rc::Cpu& c, Player, int32_t, TripleNode node) {
	return {c, node ? node.next().get() : 0};
}

TripleNode remove_deal_node(rc::Cpu& c, Player p, int32_t other, TripleNode node) {
	if (!node) return node;
	const TripleList deals = p.lists()[u32(other)];
	const TripleNode next(c, node.next().get());
	unlink(deals, node);
	call_virtual(c, node.addr, 0, {1});
	deals.count() -= 1;
	return next;
}

} // namespace civ3::players

CIV3_ADAPTER(player_toggle_hotseat_accepted, civ3::players::toggle_hotseat_accepted);
CIV3_ADAPTER(player_hotseat_accepted, civ3::players::hotseat_accepted);
CIV3_ADAPTER(player_hotseat_offers, civ3::players::hotseat_offers);
CIV3_ADAPTER(player_hotseat_offer_first, civ3::players::hotseat_offer_first);
CIV3_ADAPTER(player_hotseat_offer, civ3::players::hotseat_offer);
CIV3_ADAPTER(player_hotseat_withdraw, civ3::players::hotseat_withdraw);
CIV3_ADAPTER(player_first_deal_node, civ3::players::first_deal_node);
CIV3_ADAPTER(player_next_deal_node, civ3::players::next_deal_node);
CIV3_ADAPTER(player_remove_deal_node, civ3::players::remove_deal_node);
