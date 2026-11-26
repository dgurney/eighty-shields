// The handlers of the network game's received messages of players' research,
// techs, deals and espionage (civ3/include/civ3/net/received.h).

#include "civ3/net/screen_views.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/controls.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/word.h"
#include "civ3/guest/bytes.h"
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


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool diplomacy_open(const rc::Cpu& c) { return net_globals::diplomacy_form_is_open(c) != 0; }

DiplomacyForm the_diplomacy_form(const rc::Cpu& c) { return screens::diplomacy_form(c); }

// The marks of a network game's deal on the table: while we, and while
// they, have not accepted it.
Field<int32_t> we_have_not_accepted(const rc::Cpu& c) { return the_mp_object(c).we_have_not_accepted(); }
Field<int32_t> they_have_not_accepted(const rc::Cpu& c) { return the_mp_object(c).they_have_not_accepted(); }

// The meeting over: the screen left where it is open, both marks set.
void end_meeting(rc::Cpu& c, MpObject self) {
	if (diplomacy_open(c)) direct<ui::diplomacy_form_leave>(c, the_diplomacy_form(c), uint8_t{0});
	self.in_audience() = 0;
	we_have_not_accepted(c) = 1;
	they_have_not_accepted(c) = 1;
}

// The ring of goals' index of its i'th: (start + i) % 256, as the
// original's `and 0x800000ff` and its fix of a negative remainder give it.
uint32_t ring_index(int32_t start, int32_t i) { return u32((start + i) % 256); }

// A TripleList of the frame at `at`, empty, as the original constructs its
// locals.
TripleList frame_list(rc::Cpu&, TripleList at) {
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
void fill_list(rc::Cpu& c, uint32_t depth, TripleList l, gaddr<int32_t> items) {
	const Array<Array<Field<int32_t>, 3>, deal_offers> offers = Bytes(c, items).at<int32_t[deal_offers][3]>(0);
	for (uint32_t k = 0; k < deal_offers; ++k) {
		const int32_t kind = offers[k][0], sub = offers[k][1], amount = offers[k][2];
		if (kind < 0) break;
		const TripleNode n = TripleNode(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, uint32_t{sizeof(TripleNodeLayout)}).as<TripleNode>());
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
void delete_nodes(rc::Cpu& c, uint32_t depth, gaddr<TripleNode> first) {
	for (gaddr<TripleNode> n = first; n;) {
		const TripleNode item(c, n);
		const gaddr<TripleNode> next = item.next().get();
		item.delete_with_at(c, depth, 1);
		n = next;
	}
}

} // namespace

Ring goals_message_ring(rc::Cpu&, GoalsMessage self, Ring out) {
	const Ring goals = self.goals();
	out.changed() = goals.changed().get();
	out.start() = goals.start().get();
	out.count() = goals.count().get();
	for (uint32_t k = 0; k < 256; ++k) out.items()[k] = goals.items()[k].get();
	out.vtable() = CIV3_VTABLE(ring_vtable);
	return out;
}

void receive_goals(rc::Cpu& c, MpObject, GoalsMessage message) {
	const Player p = player(c, u32(message.player()));
	const Ring goals = p.research_goals();
	const Ring theirs = message.goals();
	goals.start() = 0;
	goals.count() = 0;
	// The original reads each count and goal of a copy of the message's
	// ring (mp_goals_message_ring), which holds the message's.
	for (int32_t i = 0;; ++i) {
		goals.changed() = 1;
		if (theirs.count() <= i) break;
		goals.items()[ring_index(goals.start() + goals.count(), 0)] = theirs.items()[ring_index(theirs.start(), i)].get();
		++goals.count();
	}
	direct<players::set_research>(c, p, goals.items()[ring_index(goals.start(), 0)].get());
}

void receive_unlock_technology(rc::Cpu& c, MpObject self, UnlockTechnologyMessage message) {
	const int32_t tech = message.tech();
	// The flags' bytes are pushed in registers whose upper bytes the
	// original leaves as they were (0x00479c8e..0x00479c98): ecx's `this`,
	// and edx the message's tech where the player is the screen player, else
	// the player. player_unlock_technology passes them on whole.
	const bool mine = message.player() == civ3::the_main_screen(c).screen_player();
	if (mine) net_globals::tech_flags(c)[u32(tech)] = 0;
	const uint32_t ecx = pointer_bits(self, ~0xffu), edx = u32(mine ? tech : message.player().get()) & ~0xffu;
	direct<players::unlock_technology>(c, player(c, u32(message.player())), tech, ecx | message.flags()[0],
	                                   edx | message.flags()[1], ecx | message.flags()[2]);
}

void receive_alliance_peace(rc::Cpu& c, MpObject, AlliancePeaceMessage message) {
	direct<players::make_alliance_peace>(c, player(c, u32(message.player())), message.other().get());
}

void receive_end_deal_item(rc::Cpu& c, MpObject, EndDealItemMessage message) {
	direct<players::end_deal_item>(c, player(c, u32(message.player())), message.other().get(), message.item_kind().get(),
	                               message.id().get(), message.amount().get());
}

void receive_end_deals(rc::Cpu& c, MpObject self, EndDealsMessage message) {
	const int32_t a = message.player(), b = message.other();
	direct<players::end_deal_item>(c, player(c, u32(a)), b, 0, 0, 0);
	direct<players::end_deal_item>(c, player(c, u32(b)), a, 0, 0, 0);
	if (!civ3::direct<civ3::engine::window_shown>(c, screens::diplomacy_form(c).as<civ3::Window>())) return;
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	if (message.player() != screen && message.other() != screen) return;
	end_meeting(c, self);
}

void receive_espionage(rc::Cpu& c, MpObject self, EspionageMessage message) {
	direct<player_carry_out_espionage>(c, player(c, u32(message.player())), message.chance().get(), message.city().get(),
	                                   message.unknown_3c().get(), message.cost().get(), message.mission().get(),
	                                   message.spy_kind().get());
	const screens::EspionageStatus screen = screens::espionage_status(c);
	if (screen.restart()) {
		screen.restart() = 0;
		if (direct<screens_free>(c, self, false, true)) {
			direct<ui::espionage_screen_open>(c, screen.as<ui::EspionageState>(), screen.selected().get());
			return;
		}
	}
	screen.open() = 0;
}

void receive_accept_deal(rc::Cpu& c, MpObject self, AcceptDealMessage message) {
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	// The mark of the side that accepted, and the other side's.
	const bool ours = message.player() == screen;
	Field<int32_t> mark = ours ? they_have_not_accepted(c) : we_have_not_accepted(c);
	Field<int32_t> other = ours ? we_have_not_accepted(c) : they_have_not_accepted(c);
	if (mark == 0) {
		mark = 1;
	} else {
		mark = 0;
		if (other == 0) {
			// Both have accepted: the lower of the two players sends the
			// deal.
			const DiplomacyForm form = the_diplomacy_form(c);
			if (screen < form.other()) direct<ui::diplomacy_form_send_deal>(c, form);
			we_have_not_accepted(c) = 1;
			they_have_not_accepted(c) = 1;
			civ3::temp_str(c).bytes()[0] = 0;
			const gaddr<char> text = civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
				civ3::the_text_buffer(c),
				Bytes(civ3::text_labels(c)).at<gaddr<const char>>(labels::trade_completed).get());
			civ3::bytes_of(civ3::temp_str(c)).strcat(Bytes(c, text));
			direct<ui::message_log_add>(c, civ3::the_main_gui(c), civ3::temp_str(c).ptr().as<const char>(), -1, -1);
			end_meeting(c, self);
		}
	}
	if (diplomacy_open(c)) direct<ui::diplomacy_form_draw>(c, the_diplomacy_form(c));
}

void receive_offer(rc::Cpu& c, MpObject, OfferMessage message) {
	if (!diplomacy_open(c)) return;
	const DiplomacyForm form = the_diplomacy_form(c);
	switch (message.change().get()) {
	case OfferMessage::put:
		direct<ui::diplomacy_form_receive_put>(c, form, message.player().get(), message.category().get(),
		                                       message.sub().get(), message.amount().get());
		break;
	case OfferMessage::clear: direct<ui::diplomacy_form_receive_clear>(c, form, message.player().get()); break;
	default:
		direct<ui::diplomacy_form_receive_withdraw>(c, form, message.player().get(), message.category().get(),
		                                            message.sub().get(), message.amount().get(), message.index().get());
		break;
	}
	they_have_not_accepted(c) = 1;
	we_have_not_accepted(c) = 1;
}

void receive_deal(rc::Cpu& c, MpObject, DealMessage message) {
	// The two lists in the frame, as the original's: the player's offers'
	// 0x1c and the other's 0x2c below the entry esp; the calls go below.
	constexpr uint32_t depth = 0x2c;
	const TripleList players_offers = frame_list(c, Frame(c).local<TripleList>(0x1c));
	const TripleList others_offers = frame_list(c, Frame(c).local<TripleList>(0x2c));
	fill_list(c, depth, players_offers, message.ours().ptr());
	fill_list(c, depth, others_offers, message.theirs().ptr());
	const int32_t p = message.player(), q = message.other();
	direct_at<players::apply_trade>(c, depth, player(c, u32(p)), q, others_offers, players_offers);
	direct_at<players::apply_trade>(c, depth, player(c, u32(q)), p, players_offers, others_offers);
	delete_nodes(c, depth, others_offers.head().get());
	delete_nodes(c, depth, players_offers.head().get());
}

void receive_clear_deal(rc::Cpu& c, MpObject, MessageHead) {
	if (diplomacy_open(c)) direct<ui::diplomacy_form_clear_deal>(c, the_diplomacy_form(c));
}

void player_carry_out_espionage(rc::Cpu& c, Player self, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost,
                                int32_t mission, int32_t agent) {
	if (!find_city(the_city_list(c), city)) return;
	if (agent != 1 && agent != 2) return;
	const Espionage e = self.espionage()[u32(agent - 1)];
	direct<espionage::set_up>(c, e, chance, city, unknown_34, cost, mission);
	direct<espionage::carry_out>(c, e);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_receive_goals, civ3::net::receive_goals);
CIV3_ADAPTER(mp_goals_message_ring, civ3::net::goals_message_ring);
CIV3_ADAPTER(mp_receive_unlock_technology, civ3::net::receive_unlock_technology);
CIV3_ADAPTER(mp_receive_alliance_peace, civ3::net::receive_alliance_peace);
CIV3_ADAPTER(mp_receive_end_deal_item, civ3::net::receive_end_deal_item);
CIV3_ADAPTER(mp_receive_end_deals, civ3::net::receive_end_deals);
CIV3_ADAPTER(mp_receive_espionage, civ3::net::receive_espionage);
CIV3_ADAPTER(mp_receive_accept_deal, civ3::net::receive_accept_deal);
CIV3_ADAPTER(mp_receive_offer, civ3::net::receive_offer);
CIV3_ADAPTER(mp_receive_deal, civ3::net::receive_deal);
CIV3_ADAPTER(mp_receive_clear_deal, civ3::net::receive_clear_deal);
CIV3_ADAPTER(player_carry_out_espionage, civ3::net::player_carry_out_espionage);
