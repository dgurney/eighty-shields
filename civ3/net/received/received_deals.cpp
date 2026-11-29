// The handlers of the network game's received messages of players' research,
// techs, deals and espionage (civ3/include/civ3/net/received.h).

#include "civ3/net/screen_views.h"
#include "civ3/net/senders.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/engine/text.h"
#include "civ3/ui/controls.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/word.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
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
Field<int32_t> we_have_not_accepted() { return the_mp_object().we_have_not_accepted(); }
Field<int32_t> they_have_not_accepted() { return the_mp_object().they_have_not_accepted(); }

// The meeting over: the screen left where it is open, both marks set.
void end_meeting(MpObject self) {
	if (diplomacy_open()) ui::diplomacy_form_leave(the_diplomacy_form(), uint8_t{0});
	self.in_audience() = 0;
	we_have_not_accepted() = 1;
	they_have_not_accepted() = 1;
}

// The ring of goals' index of its i'th: (start + i) % 256, as the
// original's `and 0x800000ff` and its fix of a negative remainder give it.
uint32_t ring_index(int32_t start, int32_t i) { return static_cast<uint32_t>((start + i) % 256); }

// A TripleList of the frame at `at`, empty, as the original constructs its
// locals.
TripleList frame_list(TripleList at) {
	const TripleList l = at;
	l.vtable() = CIV3_VTABLE(triple_list_vtable);
	l.count() = 0;
	l.head().set(nullptr);
	l.tail().set(nullptr);
	return l;
}

// The deal's offers, 0x264 items that end at one of a negative kind, each
// put in front of the list's nodes (an operator new's TripleNode), as the
// original's inlined prepend does; a failed allocation's none is linked as
// the original links it.
constexpr uint32_t deal_offers = 0x264;
void fill_list(TripleList l, gaddr<int32_t> items) {
	// The offers, three dwords each.
	const uint8_t* const offers = civ3::raw_bytes(items);
	for (uint32_t k = 0; k < deal_offers; ++k) {
		const uint8_t* const offer = offers + 12 * k;
		const int32_t kind = civ3::load<int32_t>(offer), sub = civ3::load<int32_t>(offer + 4), amount = civ3::load<int32_t>(offer + 8);
		if (kind < 0) break;
		const TripleNode n = TripleNode(civ3::crt::operator_new(uint32_t{sizeof(TripleNodeLayout)}).as<TripleNode>());
		if (n) {
			n.vtable() = CIV3_VTABLE(triple_node_vtable);
			n.next().set(0);
			n.prev().set(0);
			n.item()[0] = kind;
			n.item()[1] = sub;
			n.item()[2] = amount;
		}
		if (l.head().get()) {
			l.head()->prev().set(n);
			n.next().set(l.head().get());
		} else {
			l.tail().set(n);
		}
		l.head().set(n);
		++l.count();
	}
}

// The list's nodes deleted by their destructors (slot 0, 1).
void delete_nodes(gaddr<TripleNode> first) {
	for (gaddr<TripleNode> n = first; n;) {
		const TripleNode item(n);
		const gaddr<TripleNode> next = item.next().get();
		item.delete_with(1);
		n = next;
	}
}

} // namespace

Ring goals_message_ring(GoalsMessage message, Ring out) {
	out.changed() = message.changed().get();
	out.start() = message.start().get();
	out.count() = message.count().get();
	for (uint32_t k = 0; k < 256; ++k) out.items()[k] = message.items()[k].get();
	out.vtable() = CIV3_VTABLE(ring_vtable);
	return out;
}

void receive_goals(MpObject, GoalsMessage message) {
	const Player p = player(message.player());
	const Ring goals = p.research_goals();
	goals.start() = 0;
	goals.count() = 0;
	// The original reads each count and goal of a copy of the message's
	// ring (mp_goals_message_ring), which holds the message's.
	for (int32_t i = 0;; ++i) {
		goals.changed() = 1;
		if (message.count() <= i) break;
		goals.items()[ring_index(goals.start() + goals.count(), 0)] = message.items()[ring_index(message.start(), i)].get();
		++goals.count();
	}
	players::set_research(p, goals.items()[ring_index(goals.start(), 0)].get());
}

void receive_unlock_technology(MpObject, UnlockTechnologyMessage message) {
	const int32_t tech = message.tech();
	if (message.player() == civ3::the_main_screen().screen_player()) mp_tech_flags()[tech] = 0;
	players::unlock_technology(player(message.player()), tech, message.flags()[0].get(), message.flags()[1].get(), message.flags()[2].get());
}

void receive_alliance_peace(MpObject, AlliancePeaceMessage message) {
	players::make_alliance_peace(player(message.player()), message.other().get());
}

void receive_end_deal_item(MpObject, EndDealItemMessage message) {
	players::end_deal_item(player(message.player()), message.other().get(), message.item_kind().get(), message.id().get(), message.amount().get());
}

void receive_end_deals(MpObject self, EndDealsMessage message) {
	const int32_t a = message.player(), b = message.other();
	players::end_deal_item(player(a), b, 0, 0, 0);
	players::end_deal_item(player(b), a, 0, 0, 0);
	if (!civ3::engine::window_shown(the_diplomacy_form().as<civ3::Window>())) return;
	const int32_t screen = civ3::the_main_screen().screen_player();
	if (message.player() != screen && message.other() != screen) return;
	end_meeting(self);
}

void receive_espionage(MpObject self, EspionageMessage message) {
	player_carry_out_espionage(player(message.player()), message.chance().get(), message.city().get(), message.unknown_3c().get(), message.cost().get(), message.mission().get(), message.spy_kind().get());
	const ui::EspionageState screen = the_espionage_screen();
	if (screen.restart()) {
		screen.restart() = 0;
		if (screens_free(self, false, true)) {
			ui::espionage_screen_open(screen, screen.selected().get());
			return;
		}
	}
	screen.open() = 0;
}

void receive_accept_deal(MpObject self, AcceptDealMessage message) {
	const int32_t screen = civ3::the_main_screen().screen_player();
	// The mark of the side that accepted, and the other side's.
	const bool ours = message.player() == screen;
	Field<int32_t> mark = ours ? they_have_not_accepted() : we_have_not_accepted();
	Field<int32_t> other = ours ? we_have_not_accepted() : they_have_not_accepted();
	if (mark == 0) {
		mark = 1;
	} else {
		mark = 0;
		if (other == 0) {
			// Both have accepted: the lower of the two players sends the
			// deal.
			const DiplomacyForm form = the_diplomacy_form();
			if (screen < form.other()) ui::diplomacy_form_send_deal(form);
			we_have_not_accepted() = 1;
			they_have_not_accepted() = 1;
			civ3::temp_str()[0] = 0;
			const gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[labels::trade_completed / sizeof(uint32_t)].get());
			civ3::temp_str().append(civ3::chars(text));
			ui::message_log_add(civ3::the_main_gui(), civ3::temp_str().ptr().as<const char>(), -1, -1);
			end_meeting(self);
		}
	}
	if (diplomacy_open()) ui::diplomacy_form_draw(the_diplomacy_form());
}

void receive_offer(MpObject, OfferMessage message) {
	if (!diplomacy_open()) return;
	const DiplomacyForm form = the_diplomacy_form();
	switch (message.change().get()) {
	case OfferMessage::put:
		ui::diplomacy_form_receive_put(form, message.player().get(), message.category().get(), message.sub().get(), message.amount().get());
		break;
	case OfferMessage::clear: ui::diplomacy_form_receive_clear(form, message.player().get()); break;
	default:
		ui::diplomacy_form_receive_withdraw(form, message.player().get(), message.category().get(), message.sub().get(), message.amount().get(), message.index().get());
		break;
	}
	they_have_not_accepted() = 1;
	we_have_not_accepted() = 1;
}

void receive_deal(MpObject, DealMessage message) {
	// The two lists in the frame, as the original's: the player's offers'
	// 0x1c and the other's 0x2c below the entry esp; the calls go below.
	civ3::storage_t<TripleList> players_offers_storage{};
	const TripleList players_offers = frame_list(civ3::local_view<TripleList>(players_offers_storage));
	civ3::storage_t<TripleList> others_offers_storage{};
	const TripleList others_offers = frame_list(civ3::local_view<TripleList>(others_offers_storage));
	fill_list(players_offers, message.ours().ptr());
	fill_list(others_offers, message.theirs().ptr());
	const int32_t p = message.player(), q = message.other();
	players::apply_trade(player(p), q, others_offers, players_offers);
	players::apply_trade(player(q), p, players_offers, others_offers);
	delete_nodes(others_offers.head().get());
	delete_nodes(players_offers.head().get());
}

void receive_clear_deal(MpObject, MessageHead) {
	if (diplomacy_open()) ui::diplomacy_form_clear_deal(the_diplomacy_form());
}

void player_carry_out_espionage(Player self, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission, int32_t agent) {
	if (!find_city(the_city_list(), city)) return;
	if (agent != 1 && agent != 2) return;
	const Espionage e = self.espionage()[agent - 1];
	espionage::set_up(e, chance, city, unknown_34, cost, mission);
	espionage::carry_out(e);
}

} // namespace civ3::net

