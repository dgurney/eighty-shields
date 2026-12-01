// The handlers of the network game's received messages of players' research,
// techs, deals and espionage (civ3/include/civ3/net/received.h).

#include "civ3/net/screens.h"
#include "civ3/net/senders.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/engine/text.h"
#include "civ3/ui/controls.h"
#include "civ3/net/layer_globals.h"
#include "civ3/word.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/net/received.h"
#include "civ3/crt/runtime.h"

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/espionage.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/net/mp_screens.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::net {

namespace {

bool diplomacy_open() { return diplomacy_form_is_open() != 0; }

// The marks of a network game's deal on the table: while we, and while
// they, have not accepted it.
int32_t& we_have_not_accepted() { return the_mp_object().we_have_not_accepted; }
int32_t& they_have_not_accepted() { return the_mp_object().they_have_not_accepted; }

// The meeting over: the screen left where it is open, both marks set.
void end_meeting(MpObject* self) {
	if (diplomacy_open()) the_diplomacy_form().leave(uint8_t{0});
	self->in_audience = 0;
	we_have_not_accepted() = 1;
	they_have_not_accepted() = 1;
}

// The ring of goals' index of its i'th: (start + i) % 256, as the
// original's `and 0x800000ff` and its fix of a negative remainder give it.
uint32_t ring_index(int32_t start, int32_t i) { return static_cast<uint32_t>((start + i) % 256); }

// A TripleList of the frame, empty, as the original's inlined constructor
// of its locals writes it.
TripleList* frame_list(TripleList* l) {
	l->count = 0;
	l->head = nullptr;
	l->tail = nullptr;
	return l;
}

// The deal's offers, 0x264 items that end at one of a negative kind, each
// put in front of the list's nodes (an operator new's TripleNode), as the
// original's inlined prepend does; a failed allocation's none is linked as
// the original links it.
constexpr uint32_t deal_offers = 0x264;
void fill_list(TripleList* l, int32_t* items) {
	// The offers, three dwords each.
	const uint8_t* const offers = civ3::raw_bytes(items);
	for (uint32_t k = 0; k < deal_offers; ++k) {
		const uint8_t* const offer = offers + 12 * k;
		const int32_t kind = civ3::load<int32_t>(offer), sub = civ3::load<int32_t>(offer + 4), amount = civ3::load<int32_t>(offer + 8);
		if (kind < 0) break;
		TripleNode* n = static_cast<TripleNode*>(civ3::crt::operator_new(uint32_t{sizeof(TripleNode)}));
		if (n) {
			new (n) civ3::TripleNode;
			n->next = 0;
			n->prev = 0;
			n->item[0] = kind;
			n->item[1] = sub;
			n->item[2] = amount;
		}
		if (l->head) {
			l->head->prev = n;
			n->next = l->head;
		} else {
			l->tail = n;
		}
		l->head = n;
		++l->count;
	}
}

} // namespace

} // namespace civ3::net

civ3::Ring* civ3::net::GoalsMessage::ring(Ring* out) {
	GoalsMessage* message = this;
	new (out) Ring;
	out->changed = message->changed;
	out->start = message->start;
	out->count = message->count;
	for (uint32_t k = 0; k < 256; ++k) out->items[k] = message->items[k];
	return out;
}

void civ3::MpObject::receive_goals(net::GoalsMessage* message) {
	Player* p = player(civ3::game_state, message->player);
	Ring* goals = &p->research_goals;
	goals->start = 0;
	goals->count = 0;
	// The original reads each count and goal of a copy of the message's
	// ring (mp_goals_message_ring), which holds the message's.
	for (int32_t i = 0;; ++i) {
		goals->changed = 1;
		if (message->count <= i) break;
		goals->items[static_cast<int32_t>(net::ring_index(goals->start + goals->count, 0))] = message->items[static_cast<int32_t>(net::ring_index(message->start, i))];
		++goals->count;
	}
	p->set_research(goals->items[static_cast<int32_t>(net::ring_index(goals->start, 0))]);
}

void civ3::MpObject::receive_unlock_technology(net::UnlockTechnologyMessage* message) {
	const int32_t tech = message->tech;
	if (message->player == civ3::the_main_screen().screen_player) net::mp_tech_flags()[tech] = 0;
	player(civ3::game_state, message->player)->unlock_technology(civ3::game_state, tech, message->flags[0], message->flags[1], message->flags[2]);
}

void civ3::MpObject::receive_alliance_peace(net::AlliancePeaceMessage* message) {
	player(civ3::game_state, message->player)->make_alliance_peace(civ3::game_state, message->other);
}

void civ3::MpObject::receive_end_deal_item(net::EndDealItemMessage* message) {
	player(civ3::game_state, message->player)->end_deal_item(civ3::game_state, message->other, message->item_kind, message->id, message->amount);
}

void civ3::MpObject::receive_end_deals(net::EndDealsMessage* message) {
	MpObject* self = this;
	const int32_t a = message->player, b = message->other;
	player(civ3::game_state, a)->end_deal_item(civ3::game_state, b, 0, 0, 0);
	player(civ3::game_state, b)->end_deal_item(civ3::game_state, a, 0, 0, 0);
	if (!static_cast<civ3::Window*>(&the_diplomacy_form())->Window::shown()) return;
	const int32_t screen = civ3::the_main_screen().screen_player;
	if (message->player != screen && message->other != screen) return;
	net::end_meeting(self);
}

void civ3::MpObject::receive_espionage(net::EspionageMessage* message) {
	MpObject* self = this;
	net::player_carry_out_espionage(player(civ3::game_state, message->player), message->chance, message->city, message->unknown_3c, message->cost, message->mission, message->spy_kind);
	ui::EspionageState* screen = &the_espionage_screen();
	if (screen->restart) {
		screen->restart = 0;
		if (self->MpObject::screens_free(false, true)) {
			screen->open_on(screen->selected);
			return;
		}
	}
	screen->open = 0;
}

void civ3::MpObject::receive_accept_deal(net::AcceptDealMessage* message) {
	MpObject* self = this;
	const int32_t screen = civ3::the_main_screen().screen_player;
	// The mark of the side that accepted, and the other side's.
	const bool ours = message->player == screen;
	int32_t& mark = ours ? net::they_have_not_accepted() : net::we_have_not_accepted();
	int32_t& other = ours ? net::we_have_not_accepted() : net::they_have_not_accepted();
	if (mark == 0) {
		mark = 1;
	} else {
		mark = 0;
		if (other == 0) {
			// Both have accepted: the lower of the two players sends the
			// deal.
			DiplomacyForm* form = &the_diplomacy_form();
			if (screen < form->other) form->send_deal();
			net::we_have_not_accepted() = 1;
			net::they_have_not_accepted() = 1;
			civ3::temp_str()[0] = 0;
			char* const text = civ3::the_text_buffer().check_ptr(civ3::text_labels()[labels::trade_completed / sizeof(uint32_t)]);
			civ3::temp_str().append(text);
			civ3::the_main_gui().log_add(static_cast<const char*>(civ3::temp_str().ptr()), -1, -1);
			net::end_meeting(self);
		}
	}
	if (net::diplomacy_open()) the_diplomacy_form().paint();
}

void civ3::MpObject::receive_offer(net::OfferMessage* message) {
	if (!net::diplomacy_open()) return;
	DiplomacyForm* form = &the_diplomacy_form();
	switch (message->change) {
	case net::OfferMessage::put:
		form->receive_put(message->player, message->category, message->sub, message->amount);
		break;
	case net::OfferMessage::clear: form->receive_clear(message->player); break;
	default:
		form->receive_withdraw(message->player, message->category, message->sub, message->amount, message->index);
		break;
	}
	net::they_have_not_accepted() = 1;
	net::we_have_not_accepted() = 1;
}

void civ3::MpObject::receive_deal(net::DealMessage* message) {
	// The two lists in the frame, as the original's: the player's offers'
	// 0x1c and the other's 0x2c below the entry esp; the calls go below. Their
	// destructors, which the original inlines, delete their nodes at the
	// end, the other's first.
	TripleList players_offers_storage{};
	TripleList* players_offers = net::frame_list(&players_offers_storage);
	TripleList others_offers_storage{};
	TripleList* others_offers = net::frame_list(&others_offers_storage);
	net::fill_list(players_offers, message->ours);
	net::fill_list(others_offers, message->theirs);
	const int32_t p = message->player, q = message->other;
	player(civ3::game_state, p)->apply_trade(civ3::game_state, q, others_offers, players_offers);
	player(civ3::game_state, q)->apply_trade(civ3::game_state, p, players_offers, others_offers);
}

void civ3::MpObject::receive_clear_deal(net::MessageHead*) {
	if (net::diplomacy_open()) the_diplomacy_form().clear_deal();
}

namespace civ3::net {

void player_carry_out_espionage(Player* self, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission, int32_t agent) {
	if (!find_city(&the_city_list(), city)) return;
	if (agent != 1 && agent != 2) return;
	Espionage* e = self->espionage_record(agent - 1);
	e->set_up(civ3::game_state, chance, city, unknown_34, cost, mission);
	e->carry_out(civ3::game_state);
}

} // namespace civ3::net

