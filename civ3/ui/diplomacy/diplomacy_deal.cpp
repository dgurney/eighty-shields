// The diplomacy screen's deals (civ3/include/civ3/ui/diplomacy_form.h): the
// AI's answers to what the player asks and proposes, the deal made, and
// the foreign advisor's word on a trade.

#include "civ3/ui/ui_styles.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/ui/diplomacy_form.h"

namespace {
namespace source_literals {

CIV3_STRING(str_dipl_trade_land, "DIPLOADVICETRADE_LAND");
CIV3_STRING(str_dipl_trade_our_embargo, "DIPLOADVICETRADE_OUREMBARGO");
CIV3_STRING(str_dipl_trade_their_embargo, "DIPLOADVICETRADE_THEIREMBARGO");
CIV3_STRING(str_dipl_trade_water, "DIPLOADVICETRADE_WATER");

} // namespace source_literals
} // namespace

#include "civ3/net/senders.h"
#include "civ3/net/received.h"
#include "civ3/net/layer.h"
#include "civ3/ui/diplomacy_deal.h"

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The width the other party's words wrap at.
constexpr int32_t words_width = 0x1a8;
// The relations' counts toward another player that the deals raise: a
// demand it yielded to, one it refused, what it was given and the trades
// made [guess].
constexpr uint32_t relation_yielded = 7, relation_refused = 8, relation_given = 9, relation_trades = 10;
// The AI's answers to a deal (slot 0x94): its acceptance, and the first
// message that is not the AI's own.
constexpr int32_t answer_accept = 0x24, first_other_message = 0x35;
// The messages: its peace, its terms for peace, its refusal of peace, its
// refusal of a threat, and its giving in to a demand and thanks for a
// gift.
constexpr int32_t message_peace = 0x18, message_peace_terms = 0x15, message_no_peace = 0x19, message_reject_threat = 0x29,
                  message_yield = 0x22, message_thanks = 0x23;
// What a proposal is: a demand, a trade or a gift.
constexpr int32_t propose_demand = 0, propose_trade = 1, propose_gift = 2;
// A network game's deal: the items of a side at most, as triples.
constexpr uint32_t mp_deal_items = 0x264;

TripleList ours(DiplomacyForm self) { return self.our_offers()[self.other()]; }
TripleList theirs(DiplomacyForm self) { return self.their_offers()[self.other()]; }

// The other party's words `message` set, with the lines they take.
void say(DiplomacyForm self, int32_t message, int32_t arg) {
	const int32_t lines = diplomacy_form_set_their_message(self, message, arg, words_width);
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
}

// The same for the words that either party may say, each line wrapped by
// itself.
void say_any(DiplomacyForm self, int32_t message, int32_t arg) {
	const Surface surface = self.form().surface();
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xe, 0), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	civ3::ui::diplomacy_form_print_any_message(self, message, arg);
	int32_t lines = 0;
	for (gaddr<const char> text = civ3::temp_str().ptr(); text; ++lines)
		text = civ3::ui::surface_wrap_line(surface, text, words_width);
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
}

// A count of a player's relations toward another raised to `value`: sent
// in a network game, else set.
void set_relation(int32_t from, int32_t to, uint32_t which, int32_t add) {
	const auto count = [&] () -> civ3::Field<int32_t> { return player(from).relations()[to][which]; };
	const int32_t value = static_cast<int32_t>(static_cast<uint32_t>(count()) + static_cast<uint32_t>(add));
	if (civ3::net::is_multiplayer())
		net::send_relation(the_mp_object(), from, to, which, value);
	else
		count() = value;
}

// A list emptied as the game does it inline: each item deleted through its
// vtable, then the list's fields cleared.
void clear(TripleList list) {
	for (TripleNode item = *list.head(); item;) {
		const TripleNode next = *item.next();
		item.delete_with(1);
		item = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

} // namespace

void diplomacy_form_ask_peace(DiplomacyForm self) {
	const auto them = [&] { return player(self.other()); };
	const auto proposed = [&](int32_t message) {
		say(self, message, 0);
		diplomacy_form_assemble_tradable_items(self);
		diplomacy_form_reset_our_message_choices(self);
		leader_art_mood_up(self.leader());
	};
	if (players::ai_offer_peace(them(), ours(self), theirs(self), civ3::screen_player().get(), true)) {
		if (self.mode() != 2) self.mode() = 3;
		self.their_proposal() = 1;
		self.messages_said() = self.messages_said() + 1;
		proposed(message_peace);
	} else if (players::peace_terms(them(), ours(self), theirs(self), civ3::screen_player().get())) {
		self.their_proposal() = 1;
		self.mode() = 3;
		self.outcome() = 2;
		self.messages_said() = self.messages_said() + 1;
		proposed(message_peace_terms);
	} else {
		self.can_say()[0x44 - DiplomacyForm::first_refusable] = 0;
		self.messages_said() = self.messages_said() + 1;
		say(self, message_no_peace, 0);
		diplomacy_form_reset_our_message_choices(self);
		leader_art_mood_down(self.leader());
	}
}

void diplomacy_form_accept_deal(DiplomacyForm self, bool counted) {
	// A network game's copies of the two sides' offers, where the original's
	// frame has them; the calls go below it.
	using Offers = int32_t[mp_deal_items][3];

	civ3::storage_t<Offers> our_copy_storage{};
	const Array<Array<Field<int32_t>, 3>, mp_deal_items> our_copy = civ3::local_view<Offers>(our_copy_storage);
	civ3::storage_t<Offers> their_copy_storage{};
	const Array<Array<Field<int32_t>, 3>, mp_deal_items> their_copy = civ3::local_view<Offers>(their_copy_storage);
	const auto other = [&] { return self.other().get(); };
	const TripleList ours = ui::ours(self), theirs = ui::theirs(self);
	if (counted) {
		// Both parts are read before either is sent, as the original does
		// in a network game; outside one the second is raised after the
		// first, which is the same.
		set_relation(civ3::screen_player().get(), other(), relation_trades, 1);
		set_relation(other(), civ3::screen_player().get(), relation_trades, 1);
	}
	if (civ3::net::is_multiplayer()) {
		for (uint32_t item = 0; item < mp_deal_items; ++item)
			for (uint32_t word = 0; word < 3; ++word) {
				our_copy[item][word] = -1;
				their_copy[item][word] = -1;
			}
		const auto copy = [&](TripleList list, const Array<Array<Field<int32_t>, 3>, mp_deal_items>& to) {
			uint32_t index = 0;
			for (TripleNode item = *list.head(); item; item = *item.next(), ++index)
				for (uint32_t word = 0; word < 3; ++word) to[index][word] = item.item()[word];
		};
		copy(theirs, their_copy);
		copy(ours, our_copy);
		net::send_deal(the_mp_object(), civ3::screen_player().get(), other(), their_copy.ptr().as<const int32_t>(), our_copy.ptr().as<const int32_t>());
	} else {
		players::apply_trade(player(civ3::screen_player().get()), other(), theirs, ours);
		players::apply_trade(player(other()), civ3::screen_player().get(), ours, theirs);
	}
	// With peace among what the other gives, peace between the alliances.
	for (TripleNode item = *theirs.head(); item; item = *item.next()) {
		const TripleNode node = item;
		if (node.item()[0] != 0 || node.item()[1] != 0) continue;
		if (civ3::net::is_multiplayer())
			mp_send_alliance_peace(civ3::the_mp_object(), civ3::screen_player().get(), other());
		else
			players::make_alliance_peace(player(civ3::screen_player().get()), other());
		break;
	}
	// Peace offered ends the meeting without ending the deals.
	if (self.items()[0]->offered()) self.meeting() = 0;
	self.their_proposal() = 0;
	clear(theirs);
	clear(ours);
	if (self.meeting()) {
		self.meeting() = 0;
		if (civ3::net::is_multiplayer()) {
			net::send_end_deals(the_mp_object(), civ3::screen_player().get(), other());
		} else {
			players::end_deal_item(player(civ3::screen_player().get()), other(), 0, 0, 0);
			players::end_deal_item(player(other()), civ3::screen_player().get(), 0, 0, 0);
		}
	}
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	diplomacy_form_assemble_tradable_items(self);
	if (!(the_game().human_players() & (1u << (player(other()).id() & 31)))) {
		diplomacy_form_reset_our_message_choices(self);
		leader_art_mood_up(self.leader());
	}
	window_refresh(civ3::the_main_gui().as<Form>());
}

void diplomacy_form_propose_deal(DiplomacyForm self, int32_t how) {
	// The deal's shortfall and the third player the AI's answer names, where
	// the original's frame has them; the calls go below it.
	civ3::storage_t<int32_t> third_storage{};
	civ3::storage_t<int32_t> shortfall_storage{};
	civ3::Local<int32_t> shortfall = civ3::local_view<int32_t>(shortfall_storage), third = civ3::local_view<int32_t>(third_storage);
	const auto other = [&] { return self.other().get(); };
	const auto them = [&] { return player(other()); };
	const int32_t answer = players::consider_trade(them(), ours(self), theirs(self), civ3::screen_player().get(), 0u, 1u, false, false, shortfall.ptr().as<int32_t>(), gaddr<int32_t>(nullptr), third.ptr().as<int32_t>());
	const auto refused = [&](int32_t message, int32_t arg) {
		say(self, message, arg);
		leader_art_mood_down(self.leader());
	};
	bool accepted = answer == answer_accept;
	if (accepted) {
		if (how == propose_gift && shortfall > 0) set_relation(other(), civ3::screen_player().get(), relation_given, shortfall);
	} else if (how != propose_demand) {
		const int32_t named = third;
		if (answer < first_other_message) self.messages_said() = self.messages_said() + 1;
		return refused(answer, named);
	} else if (players::would_yield_to_demand(them(), civ3::screen_player().get(), shortfall)) {
		accepted = true;
	} else {
		set_relation(civ3::screen_player().get(), other(), relation_refused, 1);
		self.messages_said() = self.messages_said() + 1;
		return refused(message_reject_threat, 0);
	}
	self.mode() = 1;
	if (how == propose_demand) {
		set_relation(civ3::screen_player().get(), other(), relation_yielded, 1);
		self.messages_said() = self.messages_said() + 1;
		say_any(self, message_yield, 0);
	} else if (how == propose_gift) {
		self.messages_said() = self.messages_said() + 1;
		say_any(self, message_thanks, 0);
	} else {
		const int32_t named = third;
		if (answer < first_other_message) self.messages_said() = self.messages_said() + 1;
		say_any(self, answer, named);
	}
	diplomacy_form_accept_deal(self, how == propose_trade);
}

void diplomacy_form_advise_trade(DiplomacyForm self) {
	// The script's parse position and its conditions' results, where the
	// original's frame has them; the calls go below it.

	civ3::storage_t<gaddr<char>> line_at_storage{};
	const proxy_t<gaddr<char>> line_at = civ3::local_view<gaddr<char>>(line_at_storage);
	civ3::storage_t<int32_t> value_at_storage{};
	const Local<int32_t> value_at = civ3::local_view<int32_t>(value_at_storage);
	civ3::storage_t<int32_t> other_at_storage{};
	const Local<int32_t> other_at = civ3::local_view<int32_t>(other_at_storage);
	const AdvisorWords words = the_advisor_words();
	const auto mine = [&] { return player(civ3::screen_player().get()); };
	const auto other = [&] { return self.other().get(); };
	const auto begin = [&] {
		words.trade_word().bytes()[0] = 0;
		const gaddr<char> noun = civ3::players::civ_noun(player(other()));
		civ3::engine::text_param_string(0, noun, -1, -1);
		return words.trade_word().ptr();
	};
	if (mine().at_war()[other()]) return;
	if (mine().embargoes()[other()]) {
		const gaddr<char> into = begin();
		advisor_say_skipping(self.ptr(), ::source_literals::str_dipl_trade_our_embargo.ptr(), into);
		return;
	}
	gaddr<const char> section = ::source_literals::str_dipl_trade_their_embargo.ptr();
	if (!player(other()).embargoes()[civ3::screen_player().get()]) {
		if (civ3::players::trade_route_to(mine(), other(), true)) return;
		section = player_capitals_share_landmass(mine(), other()) ? ::source_literals::str_dipl_trade_land.ptr()
		                                                                               : ::source_literals::str_dipl_trade_water.ptr();
	}
	const gaddr<char> into = begin();
	advisor_say_script(section, into, line_at.ptr(), other_at.ptr(), value_at.ptr());
}

bool player_capitals_share_landmass(Player p, int32_t q) {
	const IdList cities = the_city_list();
	const City mine{cities.object(p.capital()).as<City>()};
	const City theirs{cities.object(player(q).capital()).as<City>()};
	if (!mine || !theirs) return false;
	const Map map = the_map();
	const auto tile = [&](City city) {
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(int32_t{city.y()}) + ((static_cast<uint32_t>(int32_t{city.x()}) & 0xffff) >> 1)) & 0xffff;
		return map::tile(map, static_cast<int32_t>(index));
	};
	const Tile here = tile(mine);
	const Tile there = tile(theirs);
	const int16_t theirs_landmass = static_cast<int16_t>(there.get_landmass());
	return static_cast<int16_t>(here.get_landmass()) == theirs_landmass;
}

void mp_send_alliance_peace(MpObject self, int32_t from, int32_t to) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and the two players. Its kind is none of the few that go out in
	// any state of the connection.
	constexpr uint32_t size = sizeof(net::TwoPlayersMessageLayout);
	civ3::storage_t<net::AlliancePeaceMessage> message_storage{};
	const net::AlliancePeaceMessage message = civ3::local_view<net::AlliancePeaceMessage>(message_storage);
	net::message_make(message.head(), net::AlliancePeaceMessage::kind, size, 0u, int32_t{net::to_all});
	message.player() = from;
	message.other() = to;
	if (self.steps_since_reset() > 2) net::message_send(0, message.head(), 8u);
}

} // namespace civ3::ui

