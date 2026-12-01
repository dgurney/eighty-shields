// The diplomacy screen's table in a network game, as the other machine's
// offers change it (civ3/include/civ3/net/received.h).

#include "civ3/net/state.h"
#include "civ3/raw.h"
#include "civ3/ui/main_screen.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/received.h"

#include "civ3/game/player.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

// The offers of each side with the other party: theirs and ours.
TripleList* their_offers(DiplomacyForm* f) { return &f->their_offers[f->other]; }
TripleList* our_offers(DiplomacyForm* f) { return &f->our_offers[f->other]; }

// The items of a category, none for another than the 11.
TradableItem* items_of(DiplomacyForm* f, int32_t category) {
	if (category < 0 || category >= DiplomacyForm::category_count) return static_cast<TradableItem*>(nullptr);
	return f->items[category];
}

// An item's marks of the sides that offer it (TradableItem::offered).
uint32_t& offered(TradableItem* items, int32_t sub) {
	return (items + sub)->offered;
}

bool same(TripleNode* n, int32_t category, int32_t sub, int32_t amount) {
	return n->item[0] == category && n->item[1] == sub && n->item[2] == amount;
}

bool same(TripleNode* a, TripleNode* b) {
	return a->item[0] == b->item[0] && a->item[1] == b->item[1] && a->item[2] == b->item[2];
}

// Whether the list holds an offer of the three, as the original walks it
// (it compares the amount first on some sides; the outcome is the same).
bool holds(TripleList* l, int32_t category, int32_t sub, int32_t amount) {
	for (TripleNode* n = l->head; n; n = n->next)
		if (same(n, category, sub, amount)) return true;
	return false;
}

// The node unlinked from the list, as the original inlines it: its
// neighbours' links and the list's ends, the node's own left as they are.
void unlink(TripleList* l, TripleNode* n) {
	TripleNode* prev = n->prev, *next = n->next;
	if (prev) {
		if (next) {
			static_cast<TripleNode*>(prev)->next = next;
			static_cast<TripleNode*>(next)->prev = prev;
		} else {
			static_cast<TripleNode*>(prev)->next = nullptr;
			l->tail = prev;
		}
	} else if (next) {
		static_cast<TripleNode*>(next)->prev = nullptr;
		l->head = next;
	} else {
		l->tail = 0;
		l->head = 0;
	}
}

// The node deleted by its destructor (its vtable's slot 0, 1).
void delete_node(TripleNode* n) { n->delete_with(1); }

// The node unlinked, deleted and counted out of the list.
void remove_node(TripleList* l, TripleNode* n) {
	unlink(l, n);
	delete_node(n);
	--l->count;
}

// The list's nodes deleted and the list emptied.
void empty(TripleList* l) {
	for (TripleNode* n = l->head; n;) {
		TripleNode* next = static_cast<TripleNode*>(n)->next;
		delete_node(static_cast<TripleNode*>(n));
		n = next;
	}
	l->head = 0;
	l->tail = 0;
	l->count = 0;
}

} // namespace

} // namespace civ3::ui

void civ3::DiplomacyForm::offer_mutual(int32_t category, int32_t sub, int32_t amount, TradableItem* items) {
	DiplomacyForm* self = this;
	if (ui::holds(ui::their_offers(self), category, sub, amount) || ui::holds(ui::our_offers(self), category, sub, amount)) return;
	ui::their_offers(self)->prepend(category, sub, amount);
	ui::our_offers(self)->prepend(category, sub, amount);
	ui::offered(items, sub) |= DiplomacyForm::by_them | DiplomacyForm::by_us;
	--self->our_counts[category];
	--self->their_counts[category];
	if (category == DiplomacyForm::treaties) self->assemble_tradable_items();
}

void civ3::DiplomacyForm::offer_one(int32_t category, int32_t sub, int32_t amount, TradableItem* items, int32_t from) {
	DiplomacyForm* self = this;
	if (from != civ3::screen_player()) {
		if (ui::holds(ui::their_offers(self), category, sub, amount)) return;
		ui::their_offers(self)->append(category, sub, amount);
		ui::offered(items, sub) |= DiplomacyForm::by_them;
		--self->their_counts[category];
	} else {
		if (ui::holds(ui::our_offers(self), category, sub, amount)) return;
		ui::our_offers(self)->append(category, sub, amount);
		ui::offered(items, sub) |= DiplomacyForm::by_us;
		--self->our_counts[category];
	}
}

void civ3::DiplomacyForm::withdraw_mutual(int32_t category, int32_t sub, int32_t, TradableItem* items, TripleNode* offer, int32_t from) {
	DiplomacyForm* self = this;
	ui::offered(items, sub) = 0;
	++self->our_counts[category];
	++self->their_counts[category];
	if (category == DiplomacyForm::treaties && sub == 0) {
		the_mp_object().MpObject::send_end_deals(civ3::screen_player(), self->other);
		return;
	}
	// The other side's offers like it deleted, then the offer, of `from`'s
	// side.
	const bool ours = from == civ3::screen_player();
	TripleList* others = ours ? ui::their_offers(self) : ui::our_offers(self);
	TripleList* own = ours ? ui::our_offers(self) : ui::their_offers(self);
	for (TripleNode* n = others->head; n;) {
		TripleNode* node(n);
		TripleNode* next = node->next;
		if (ui::same(node, offer)) ui::remove_node(others, node);
		n = next;
	}
	if (offer) ui::remove_node(own, offer);
}

void civ3::DiplomacyForm::receive_put(int32_t from, int32_t category, int32_t sub, int32_t amount) {
	DiplomacyForm* self = this;
	TradableItem* items = ui::items_of(self, category);
	if (category == DiplomacyForm::treaties || category == DiplomacyForm::alliances ||
	    category == DiplomacyForm::embargoes) {
		self->offer_mutual(category, sub, amount, items);
	} else {
		// The side of the party that offers: the other's where the screen
		// player sent it.
		const int32_t side = from == civ3::screen_player() ? self->other : civ3::screen_player();
		self->offer_one(category, sub, amount, items, side);
	}
	self->paint();
}

void civ3::DiplomacyForm::receive_clear(int32_t from) {
	DiplomacyForm* self = this;
	// The screen player's message clears their side, the other's ours: the
	// offers of the side kept that the cleared one has too are taken off it.
	const bool from_screen = from == civ3::screen_player();
	TripleList* cleared = from_screen ? ui::their_offers(self) : ui::our_offers(self);
	TripleList* kept = from_screen ? ui::our_offers(self) : ui::their_offers(self);
	for (TripleNode* t = cleared->head; t; t = t->next) {
		for (TripleNode* n = kept->head; n;) {
			if (!ui::same(n, t)) {
				n = n->next;
				continue;
			}
			// A category beyond the 11, or none of its items, leaves the
			// node where it is, which the original tests again for ever
			// (0x0051bd64, 0x0051bef8). No game reaches it: an offer's
			// category is one of the 11, whose items the start-up makes.
			// Here the node is passed over.
			TradableItem* items = ui::items_of(self, n->item[0]);
			if (!items) {
				n = n->next;
				continue;
			}
			TripleNode* next = n->next;
			ui::offered(items, n->item[1]) &= ~uint32_t{DiplomacyForm::by_us};
			if (from_screen) ++self->our_counts[n->item[0]];
			else ++self->their_counts[n->item[0]];
			ui::remove_node(kept, n);
			n = next;
		}
	}
	ui::empty(cleared);
	if (from_screen) self->first_their_offer = 0;
	else self->first_our_offer = 0;
	self->assemble_tradable_items();
	self->reset_our_message_choices();
	self->paint();
}

void civ3::DiplomacyForm::receive_withdraw(int32_t from, int32_t category, int32_t sub, int32_t amount, int32_t index) {
	DiplomacyForm* self = this;
	const bool from_screen = from == civ3::screen_player();
	// The party whose offer it is, as receive_put's.
	const int32_t side = from_screen ? self->other : civ3::screen_player();
	TradableItem* items = ui::items_of(self, category);
	TripleList* list = from_screen ? ui::their_offers(self) : ui::our_offers(self);
	TripleNode* offer = list->head;
	for (int32_t k = 0; k < index && offer; ++k) offer = offer->next;
	if (category == DiplomacyForm::treaties || category == DiplomacyForm::alliances ||
	    category == DiplomacyForm::embargoes) {
		if (offer && ui::offered(items, sub) != 0)
			self->withdraw_mutual(category, sub, amount, items, offer, side);
		return;
	}
	if (!offer) return;
	uint32_t& mark = ui::offered(items, sub);
	if (mark == 0) return;
	if (side != civ3::screen_player()) {
		mark &= ~uint32_t{DiplomacyForm::by_them};
		++self->their_counts[category];
		ui::remove_node(ui::their_offers(self), offer);
	} else {
		mark &= ~uint32_t{DiplomacyForm::by_us};
		++self->our_counts[category];
		ui::remove_node(ui::our_offers(self), offer);
	}
}

void civ3::DiplomacyForm::send_deal() {
	DiplomacyForm* self = this;
	// The two arrays of 0x264 items in the frame, ours 0x3960 below the
	// entry esp and theirs 0x1cb0 below it, each filled with -1 and then the
	// side's offers; the calls go below them.
	constexpr uint32_t items = 0x264;
	using Offers = int32_t[items][3];

	Offers theirs{};
	Offers ours{};
	std::memset(ours, 0xff, sizeof(Offers));
	std::memset(theirs, 0xff, sizeof(Offers));
	const auto copy = [&](TripleList* l, int32_t (&out)[items][3]) {
		uint32_t k = 0;
		for (TripleNode* n = l->head; n; n = n->next, ++k)
			for (uint32_t w : {2u, 0u, 1u}) out[static_cast<int32_t>(k)][w] = n->item[w];
	};
	copy(ui::their_offers(self), theirs);
	copy(ui::our_offers(self), ours);
	const int32_t other = self->other;
	the_mp_object().MpObject::send_deal(civ3::screen_player(), other, &theirs[0][0], &ours[0][0]);
	the_mp_object().MpObject::send_clear_deal(self->other);
}

void civ3::DiplomacyForm::clear_deal() {
	DiplomacyForm* self = this;
	self->their_proposal = 0;
	ui::empty(ui::their_offers(self));
	ui::empty(ui::our_offers(self));
	if (self->meeting) {
		self->meeting = 0;
		const int32_t other = self->other, screen = civ3::screen_player();
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_end_deals(screen, other);
		} else {
			player(civ3::game_state, screen)->end_deal_item(civ3::game_state, other, 0, 0, 0);
			player(civ3::game_state, self->other)->end_deal_item(civ3::game_state, civ3::screen_player(), 0, 0, 0);
		}
	}
	self->first_their_offer = 0;
	self->first_our_offer = 0;
	self->assemble_tradable_items();
	self->drawn = 1;
}

