// The diplomacy screen's table in a network game, as the other machine's
// offers change it (civ3/include/civ3/net/received.h).

#include "civ3/guest/bytes.h"
#include "civ3/ui/main_screen.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/received.h"

#include "civ3/game/player.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_form.h"

CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t screen_player(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player(); }

// The offers of each side with the other party: theirs and ours.
TripleList their_offers(DiplomacyForm f) { return f.their_offers()[u32(f.other())]; }
TripleList our_offers(DiplomacyForm f) { return f.our_offers()[u32(f.other())]; }

// The items of a category, none for another than the 11.
gaddr<TradableItem> items_of(DiplomacyForm f, int32_t category) {
	if (category < 0 || category >= DiplomacyForm::category_count) return gaddr<TradableItem>(nullptr);
	return f.items()[u32(category)].get();
}

// An item's marks of the sides that offer it (TradableItem::offered).
Field<uint32_t> offered(const rc::Cpu& c, gaddr<TradableItem> items, int32_t sub) {
	return TradableItem(c, items.plus(sub)).offered();
}

bool same(TripleNode n, int32_t category, int32_t sub, int32_t amount) {
	return n.item()[0] == category && n.item()[1] == sub && n.item()[2] == amount;
}

bool same(TripleNode a, TripleNode b) {
	return a.item()[0] == b.item()[0] && a.item()[1] == b.item()[1] && a.item()[2] == b.item()[2];
}

// Whether the list holds an offer of the three, as the original walks it
// (it compares the amount first on some sides; the outcome is the same).
bool holds(TripleList l, int32_t category, int32_t sub, int32_t amount) {
	for (TripleNode n = *l.head(); n; n = *n.next())
		if (same(n, category, sub, amount)) return true;
	return false;
}

// The node unlinked from the list, as the original inlines it: its
// neighbours' links and the list's ends, the node's own left as they are.
void unlink(TripleList l, TripleNode n) {
	const gaddr<TripleNode> prev = n.prev().get(), next = n.next().get();
	if (prev) {
		if (next) {
			l.at_address<TripleNode>(prev).next().set(next);
			l.at_address<TripleNode>(next).prev().set(prev);
		} else {
			l.at_address<TripleNode>(prev).next().set(nullptr);
			l.tail().set(prev);
		}
	} else if (next) {
		l.at_address<TripleNode>(next).prev().set(nullptr);
		l.head().set(next);
	} else {
		l.tail().set(0);
		l.head().set(0);
	}
}

// The node deleted by its destructor (its vtable's slot 0, 1).
void delete_node(rc::Cpu& c, TripleNode n) { n.delete_with(c, 1); }

// The node unlinked, deleted and counted out of the list.
void remove_node(rc::Cpu& c, TripleList l, TripleNode n) {
	unlink(l, n);
	delete_node(c, n);
	--l.count();
}

// The list's nodes deleted and the list emptied.
void empty(rc::Cpu& c, TripleList l) {
	for (gaddr<TripleNode> n = l.head().get(); n;) {
		const gaddr<TripleNode> next = TripleNode(c, n).next().get();
		delete_node(c, TripleNode(c, n));
		n = next;
	}
	l.head().set(0);
	l.tail().set(0);
	l.count() = 0;
}

} // namespace

void diplomacy_form_offer_mutual(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t amount,
                                 gaddr<TradableItem> items) {
	if (holds(their_offers(self), category, sub, amount) || holds(our_offers(self), category, sub, amount)) return;
	direct<triple_list::prepend>(c, their_offers(self), category, sub, amount);
	direct<triple_list::prepend>(c, our_offers(self), category, sub, amount);
	offered(c, items, sub) |= DiplomacyForm::by_them | DiplomacyForm::by_us;
	--self.our_counts()[u32(category)];
	--self.their_counts()[u32(category)];
	if (category == DiplomacyForm::treaties) direct<diplomacy_form_assemble_tradable_items>(c, self);
}

void diplomacy_form_offer_one(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t amount,
                              gaddr<TradableItem> items, int32_t from) {
	if (from != screen_player(c)) {
		if (holds(their_offers(self), category, sub, amount)) return;
		direct<triple_list::append>(c, their_offers(self), category, sub, amount);
		offered(c, items, sub) |= DiplomacyForm::by_them;
		--self.their_counts()[u32(category)];
	} else {
		if (holds(our_offers(self), category, sub, amount)) return;
		direct<triple_list::append>(c, our_offers(self), category, sub, amount);
		offered(c, items, sub) |= DiplomacyForm::by_us;
		--self.our_counts()[u32(category)];
	}
}

void diplomacy_form_withdraw_mutual(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t,
                                    gaddr<TradableItem> items, TripleNode offer, int32_t from) {
	offered(c, items, sub) = 0;
	++self.our_counts()[u32(category)];
	++self.their_counts()[u32(category)];
	if (category == DiplomacyForm::treaties && sub == 0) {
		direct<net::send_end_deals>(c, the_mp_object(c), screen_player(c), self.other().get());
		return;
	}
	// The other side's offers like it deleted, then the offer, of `from`'s
	// side.
	const bool ours = from == screen_player(c);
	const TripleList others = ours ? their_offers(self) : our_offers(self);
	const TripleList own = ours ? our_offers(self) : their_offers(self);
	for (gaddr<TripleNode> n = others.head().get(); n;) {
		const TripleNode node(c, n);
		const gaddr<TripleNode> next = node.next().get();
		if (same(node, offer)) remove_node(c, others, node);
		n = next;
	}
	if (offer) remove_node(c, own, offer);
}

void diplomacy_form_receive_put(rc::Cpu& c, DiplomacyForm self, int32_t from, int32_t category, int32_t sub,
                                int32_t amount) {
	const gaddr<TradableItem> items = items_of(self, category);
	if (category == DiplomacyForm::treaties || category == DiplomacyForm::alliances ||
	    category == DiplomacyForm::embargoes) {
		direct<diplomacy_form_offer_mutual>(c, self, category, sub, amount, items);
	} else {
		// The side of the party that offers: the other's where the screen
		// player sent it.
		const int32_t side = from == screen_player(c) ? self.other().get() : screen_player(c);
		direct<diplomacy_form_offer_one>(c, self, category, sub, amount, items, side);
	}
	self.form().window().paint(c);
}

void diplomacy_form_receive_clear(rc::Cpu& c, DiplomacyForm self, int32_t from) {
	// The screen player's message clears their side, the other's ours: the
	// offers of the side kept that the cleared one has too are taken off it.
	const bool from_screen = from == screen_player(c);
	const TripleList cleared = from_screen ? their_offers(self) : our_offers(self);
	const TripleList kept = from_screen ? our_offers(self) : their_offers(self);
	for (TripleNode t = *cleared.head(); t; t = *t.next()) {
		for (TripleNode n = *kept.head(); n;) {
			if (!same(n, t)) {
				n = *n.next();
				continue;
			}
			// A category beyond the 11, or none of its items, leaves the
			// node where it is, which the original tests again for ever
			// (0x0051bd64, 0x0051bef8). No game reaches it: an offer's
			// category is one of the 11, whose items the start-up makes.
			// Here the node is passed over.
			const gaddr<TradableItem> items = items_of(self, n.item()[0]);
			if (!items) {
				n = *n.next();
				continue;
			}
			const TripleNode next = *n.next();
			offered(c, items, n.item()[1]) &= ~uint32_t{DiplomacyForm::by_us};
			if (from_screen) ++self.our_counts()[u32(n.item()[0])];
			else ++self.their_counts()[u32(n.item()[0])];
			remove_node(c, kept, n);
			n = next;
		}
	}
	empty(c, cleared);
	if (from_screen) self.first_their_offer() = 0;
	else self.first_our_offer() = 0;
	direct<diplomacy_form_assemble_tradable_items>(c, self);
	direct<diplomacy_form_reset_our_message_choices>(c, self);
	self.form().window().paint(c);
}

void diplomacy_form_receive_withdraw(rc::Cpu& c, DiplomacyForm self, int32_t from, int32_t category, int32_t sub,
                                     int32_t amount, int32_t index) {
	const bool from_screen = from == screen_player(c);
	// The party whose offer it is, as receive_put's.
	const int32_t side = from_screen ? self.other().get() : screen_player(c);
	const gaddr<TradableItem> items = items_of(self, category);
	const TripleList list = from_screen ? their_offers(self) : our_offers(self);
	TripleNode offer = *list.head();
	for (int32_t k = 0; k < index && offer; ++k) offer = *offer.next();
	if (category == DiplomacyForm::treaties || category == DiplomacyForm::alliances ||
	    category == DiplomacyForm::embargoes) {
		if (offer && offered(c, items, sub) != 0)
			direct<diplomacy_form_withdraw_mutual>(c, self, category, sub, amount, items, offer, side);
		return;
	}
	if (!offer) return;
	Field<uint32_t> mark = offered(c, items, sub);
	if (mark == 0) return;
	if (side != screen_player(c)) {
		mark &= ~uint32_t{DiplomacyForm::by_them};
		++self.their_counts()[u32(category)];
		remove_node(c, their_offers(self), offer);
	} else {
		mark &= ~uint32_t{DiplomacyForm::by_us};
		++self.our_counts()[u32(category)];
		remove_node(c, our_offers(self), offer);
	}
}

void diplomacy_form_send_deal(rc::Cpu& c, DiplomacyForm self) {
	// The two arrays of 0x264 items in the frame, ours 0x3960 below the
	// entry esp and theirs 0x1cb0 below it, each filled with -1 and then the
	// side's offers; the calls go below them.
	constexpr uint32_t depth = 0x3960, items = 0x264;
	using Offers = int32_t[items][3];

	civ3::storage_t<Offers> theirs_storage{};
	civ3::storage_t<Offers> ours_storage{};
	const Array<Array<Field<int32_t>, 3>, items> ours = civ3::local_view<Offers>(ours_storage), theirs = civ3::local_view<Offers>(theirs_storage);
	civ3::bytes_of(ours).fill(0xff, sizeof(Offers));
	civ3::bytes_of(theirs).fill(0xff, sizeof(Offers));
	const auto copy = [&](TripleList l, const Array<Array<Field<int32_t>, 3>, items>& out) {
		uint32_t k = 0;
		for (TripleNode n = *l.head(); n; n = *n.next(), ++k)
			for (uint32_t w : {2u, 0u, 1u}) out[k][w] = n.item()[w].get();
	};
	copy(their_offers(self), theirs);
	copy(our_offers(self), ours);
	const int32_t other = self.other();
	direct_at<net::send_deal>(c, depth, the_mp_object(c), screen_player(c), other, theirs.ptr().as<const int32_t>(),
	                          ours.ptr().as<const int32_t>());
	direct_at<net::send_clear_deal>(c, depth, the_mp_object(c), self.other().get());
}

void diplomacy_form_clear_deal(rc::Cpu& c, DiplomacyForm self) {
	self.their_proposal() = 0;
	empty(c, their_offers(self));
	empty(c, our_offers(self));
	if (self.meeting()) {
		self.meeting() = 0;
		const int32_t other = self.other(), screen = screen_player(c);
		if (civ3::direct<civ3::net::is_multiplayer>(c)) {
			direct<net::send_end_deals>(c, the_mp_object(c), screen, other);
		} else {
			direct<players::end_deal_item>(c, player(c, u32(screen)), other, 0, 0, 0);
			direct<players::end_deal_item>(c, player(c, u32(self.other())), screen_player(c), 0, 0, 0);
		}
	}
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	direct<diplomacy_form_assemble_tradable_items>(c, self);
	self.drawn() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_offer_mutual, civ3::ui::diplomacy_form_offer_mutual);
CIV3_ADAPTER(diplomacy_form_offer_one, civ3::ui::diplomacy_form_offer_one);
CIV3_ADAPTER(diplomacy_form_withdraw_mutual, civ3::ui::diplomacy_form_withdraw_mutual);
CIV3_ADAPTER(diplomacy_form_receive_put, civ3::ui::diplomacy_form_receive_put);
CIV3_ADAPTER(diplomacy_form_receive_clear, civ3::ui::diplomacy_form_receive_clear);
CIV3_ADAPTER(diplomacy_form_receive_withdraw, civ3::ui::diplomacy_form_receive_withdraw);
CIV3_ADAPTER(diplomacy_form_send_deal, civ3::ui::diplomacy_form_send_deal);
CIV3_ADAPTER(diplomacy_form_clear_deal, civ3::ui::diplomacy_form_clear_deal);
