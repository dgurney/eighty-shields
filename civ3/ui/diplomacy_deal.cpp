// The diplomacy screen's deals (civ3/include/civ3/ui/diplomacy_form.h): the
// AI's answers to what the player asks and proposes, the deal made, and
// the foreign advisor's word on a trade.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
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

CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_wrap_line);
CIV3_HAND_WRITTEN(diplomacy_form_print_any_message);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_trade_route_to);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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

int32_t me(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
TripleList ours(DiplomacyForm self) { return self.our_offers()[u32(self.other())]; }
TripleList theirs(DiplomacyForm self) { return self.their_offers()[u32(self.other())]; }

// The other party's words `message` set, with the lines they take.
void say(rc::Cpu& c, uint32_t depth, DiplomacyForm self, int32_t message, int32_t arg) {
	const int32_t lines = direct_at<diplomacy_form_set_their_message>(c, depth, self, message, arg, words_width);
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
}

// The same for the words that either party may say, each line wrapped by
// itself.
void say_any(rc::Cpu& c, uint32_t depth, DiplomacyForm self, int32_t message, int32_t arg) {
	const Surface surface = self.form().surface();
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
		civ3::ui::font_get_at(c, depth, 0xe, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::ui::diplomacy_form_print_any_message>(c, depth, self,
		message, arg);
	int32_t lines = 0;
	for (gaddr<const char> text = civ3::temp_str(c).ptr(); text; ++lines)
		text = civ3::direct_at<civ3::ui::surface_wrap_line>(c, depth, surface, text, words_width);
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
}

// A count of a player's relations toward another raised to `value`: sent
// in a network game, else set.
void set_relation(rc::Cpu& c, uint32_t depth, int32_t from, int32_t to, uint32_t which, int32_t add) {
	const auto count = [&] () -> civ3::Field<int32_t> { return player(c, u32(from)).relations()[u32(to)][which]; };
	const int32_t value = static_cast<int32_t>(u32(count()) + u32(add));
	if (multiplayer(c, depth))
		direct_at<net::send_relation>(c, depth, the_mp_object(c), from, to, which, value);
	else
		count() = value;
}

// A list emptied as the game does it inline: each item deleted through its
// vtable, then the list's fields cleared.
void clear(rc::Cpu& c, uint32_t depth, TripleList list) {
	for (TripleNode item = *list.head(); item;) {
		const TripleNode next = *item.next();
		item.delete_with_at(c, depth, 1);
		item = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

} // namespace

void diplomacy_form_ask_peace(rc::Cpu& c, DiplomacyForm self) {
	constexpr uint32_t depth = 0x18;
	const auto them = [&] { return player(c, u32(self.other())); };
	const auto proposed = [&](int32_t message) {
		say(c, depth, self, message, 0);
		direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self);
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_up>(c, depth, self.leader());
	};
	if (direct_at<players::ai_offer_peace>(c, depth, them(), ours(self), theirs(self), me(c), true)) {
		if (self.mode() != 2) self.mode() = 3;
		self.their_proposal() = 1;
		self.messages_said() = self.messages_said() + 1;
		proposed(message_peace);
	} else if (direct_at<players::peace_terms>(c, depth, them(), ours(self), theirs(self), me(c))) {
		self.their_proposal() = 1;
		self.mode() = 3;
		self.outcome() = 2;
		self.messages_said() = self.messages_said() + 1;
		proposed(message_peace_terms);
	} else {
		self.can_say()[0x44 - DiplomacyForm::first_refusable] = 0;
		self.messages_said() = self.messages_said() + 1;
		say(c, depth, self, message_no_peace, 0);
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_down>(c, depth, self.leader());
	}
}

void diplomacy_form_accept_deal(rc::Cpu& c, DiplomacyForm self, bool counted) {
	// A network game's copies of the two sides' offers, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t offers_depth = 0x3960, depth = offers_depth + 0x10;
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
		set_relation(c, depth, me(c), other(), relation_trades, 1);
		set_relation(c, depth, other(), me(c), relation_trades, 1);
	}
	if (multiplayer(c, depth)) {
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
		direct_at<net::send_deal>(c, depth, the_mp_object(c), me(c), other(), their_copy.ptr().as<const int32_t>(), our_copy.ptr().as<const int32_t>());
	} else {
		direct_at<players::apply_trade>(c, depth, player(c, u32(me(c))), other(), theirs, ours);
		direct_at<players::apply_trade>(c, depth, player(c, u32(other())), me(c), ours, theirs);
	}
	// With peace among what the other gives, peace between the alliances.
	for (TripleNode item = *theirs.head(); item; item = *item.next()) {
		const TripleNode node = item;
		if (node.item()[0] != 0 || node.item()[1] != 0) continue;
		if (multiplayer(c, depth))
			direct_at<mp_send_alliance_peace>(c, depth, civ3::the_mp_object(c), me(c), other());
		else
			direct_at<players::make_alliance_peace>(c, depth, player(c, u32(me(c))), other());
		break;
	}
	// Peace offered ends the meeting without ending the deals.
	if (self.items()[0]->offered()) self.meeting() = 0;
	self.their_proposal() = 0;
	clear(c, depth, theirs);
	clear(c, depth, ours);
	if (self.meeting()) {
		self.meeting() = 0;
		if (multiplayer(c, depth)) {
			direct_at<net::send_end_deals>(c, depth, the_mp_object(c), me(c), other());
		} else {
			direct_at<players::end_deal_item>(c, depth, player(c, u32(me(c))), other(), 0, 0, 0);
			direct_at<players::end_deal_item>(c, depth, player(c, u32(other())), me(c), 0, 0, 0);
		}
	}
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self);
	if (!(the_game(c).human_players() & (1u << (player(c, u32(other())).id() & 31)))) {
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_up>(c, depth, self.leader());
	}
	direct_at<window_refresh>(c, depth, civ3::the_main_gui(c).as<Form>());
}

void diplomacy_form_propose_deal(rc::Cpu& c, DiplomacyForm self, int32_t how) {
	// The deal's shortfall and the third player the AI's answer names, where
	// the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<int32_t> third_storage{};
	civ3::storage_t<int32_t> shortfall_storage{};
	civ3::Local<int32_t> shortfall = civ3::local_view<int32_t>(shortfall_storage), third = civ3::local_view<int32_t>(third_storage);
	const auto other = [&] { return self.other().get(); };
	const auto them = [&] { return player(c, u32(other())); };
	const int32_t answer = direct_at<players::consider_trade>(
	    c, depth, them(), ours(self),
	    theirs(self), me(c), 0u, 1u, false, false,
	    shortfall.ptr().as<int32_t>(), gaddr<int32_t>(nullptr), third.ptr().as<int32_t>());
	const auto refused = [&](int32_t message, int32_t arg) {
		say(c, depth, self, message, arg);
		direct_at<leader_art_mood_down>(c, depth, self.leader());
	};
	bool accepted = answer == answer_accept;
	if (accepted) {
		if (how == propose_gift && shortfall > 0) set_relation(c, depth, other(), me(c), relation_given, shortfall);
	} else if (how != propose_demand) {
		const int32_t named = third;
		if (answer < first_other_message) self.messages_said() = self.messages_said() + 1;
		return refused(answer, named);
	} else if (direct_at<players::would_yield_to_demand>(c, depth, them(), me(c), shortfall)) {
		accepted = true;
	} else {
		set_relation(c, depth, me(c), other(), relation_refused, 1);
		self.messages_said() = self.messages_said() + 1;
		return refused(message_reject_threat, 0);
	}
	self.mode() = 1;
	if (how == propose_demand) {
		set_relation(c, depth, me(c), other(), relation_yielded, 1);
		self.messages_said() = self.messages_said() + 1;
		say_any(c, depth, self, message_yield, 0);
	} else if (how == propose_gift) {
		self.messages_said() = self.messages_said() + 1;
		say_any(c, depth, self, message_thanks, 0);
	} else {
		const int32_t named = third;
		if (answer < first_other_message) self.messages_said() = self.messages_said() + 1;
		say_any(c, depth, self, answer, named);
	}
	direct_at<diplomacy_form_accept_deal>(c, depth, self, how == propose_trade);
}

void diplomacy_form_advise_trade(rc::Cpu& c, DiplomacyForm self) {
	// The script's parse position and its conditions' results, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x18;

	civ3::storage_t<gaddr<char>> line_at_storage{};
	const proxy_t<gaddr<char>> line_at = civ3::local_view<gaddr<char>>(line_at_storage);
	civ3::storage_t<int32_t> value_at_storage{};
	const Local<int32_t> value_at = civ3::local_view<int32_t>(value_at_storage);
	civ3::storage_t<int32_t> other_at_storage{};
	const Local<int32_t> other_at = civ3::local_view<int32_t>(other_at_storage);
	const AdvisorWords words = the_advisor_words(c);
	const auto mine = [&] { return player(c, u32(me(c))); };
	const auto other = [&] { return self.other().get(); };
	const auto begin = [&] {
		words.trade_word().bytes()[0] = 0;
		const gaddr<char> noun = civ3::direct_at<civ3::players::civ_noun>(c, depth,
			player(c, u32(other())));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, noun, -1, -1);
		return words.trade_word().ptr();
	};
	if (mine().at_war()[u32(other())]) return;
	if (mine().embargoes()[u32(other())]) {
		const gaddr<char> into = begin();
		advisor_say_skipping(c, depth, self.ptr(), ::source_literals::str_dipl_trade_our_embargo.ptr(), into);
		return;
	}
	gaddr<const char> section = ::source_literals::str_dipl_trade_their_embargo.ptr();
	if (!player(c, u32(other())).embargoes()[u32(me(c))]) {
		if (civ3::direct_at<civ3::players::trade_route_to>(c, depth,
			mine(), other(), true)) return;
		section = direct_at<player_capitals_share_landmass>(c, depth, mine(), other()) ? ::source_literals::str_dipl_trade_land.ptr()
		                                                                               : ::source_literals::str_dipl_trade_water.ptr();
	}
	const gaddr<char> into = begin();
	advisor_say_script(c, depth, section, into, line_at.ptr(), other_at.ptr(), value_at.ptr());
}

bool player_capitals_share_landmass(rc::Cpu& c, Player p, int32_t q) {
	const IdList cities = the_city_list(c);
	const City mine{c, cities.object(p.capital()).as<City>()};
	const City theirs{c, cities.object(player(c, u32(q)).capital()).as<City>()};
	if (!mine || !theirs) return false;
	const Map map = the_map(c);
	const auto tile = [&](City city) {
		const uint32_t index = (u32(map.width() >> 1) * u32(int32_t{city.y()}) + ((u32(int32_t{city.x()}) & 0xffff) >> 1)) & 0xffff;
		return direct<map::tile>(c, map, static_cast<int32_t>(index));
	};
	const Tile here = tile(mine);
	const Tile there = tile(theirs);
	const int16_t theirs_landmass = static_cast<int16_t>(there.get_landmass(c));
	return static_cast<int16_t>(here.get_landmass(c)) == theirs_landmass;
}

void mp_send_alliance_peace(rc::Cpu& c, MpObject self, int32_t from, int32_t to) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and the two players. Its kind is none of the few that go out in
	// any state of the connection.
	constexpr uint32_t depth = 0x3c, size = sizeof(net::TwoPlayersMessageLayout);
	civ3::storage_t<net::AlliancePeaceMessage> message_storage{};
	const net::AlliancePeaceMessage message = civ3::local_view<net::AlliancePeaceMessage>(message_storage);
	direct_at<net::message_make>(c, depth, message.head(), net::AlliancePeaceMessage::kind, size, 0u, int32_t{net::to_all});
	message.player() = from;
	message.other() = to;
	if (self.steps_since_reset() > 2) direct_at<net::message_send>(c, depth, 0, message.head(), 8u);
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_ask_peace, civ3::ui::diplomacy_form_ask_peace);
CIV3_ADAPTER(diplomacy_form_accept_deal, civ3::ui::diplomacy_form_accept_deal);
CIV3_ADAPTER(diplomacy_form_propose_deal, civ3::ui::diplomacy_form_propose_deal);
CIV3_ADAPTER(diplomacy_form_advise_trade, civ3::ui::diplomacy_form_advise_trade);
CIV3_ADAPTER(player_capitals_share_landmass, civ3::ui::player_capitals_share_landmass);
CIV3_ADAPTER(mp_send_alliance_peace, civ3::ui::mp_send_alliance_peace);
