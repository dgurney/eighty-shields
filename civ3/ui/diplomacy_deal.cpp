// The diplomacy screen's deals (civ3/include/civ3/ui/diplomacy_form.h): the
// AI's answers to what the player asks and proposes, the deal made, and
// the foreign advisor's word on a trade.

#include "civ3/ui/diplomacy_form.h"

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"

CIV3_RECOMPILED(font_get);
CIV3_RECOMPILED(surface_set_font);
CIV3_RECOMPILED(surface_wrap_line);
CIV3_RECOMPILED(diplomacy_form_print_any_message);
CIV3_RECOMPILED(player_ai_offer_peace);
CIV3_RECOMPILED(player_civ_noun);
CIV3_RECOMPILED(player_trade_route_to);
CIV3_RECOMPILED(text_param_string);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(mp_send_relation);
CIV3_RECOMPILED(mp_send_end_deals);
CIV3_RECOMPILED(mp_send_deal);
CIV3_RECOMPILED(mp_message_make);
CIV3_RECOMPILED(mp_message_send);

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

int32_t me(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }
bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; }
TripleList offers(DiplomacyForm self, uint32_t at) {
	return {self.mem, self.addr + at + u32(self.other()) * DiplomacyForm::offer_list_size};
}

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
	const uint32_t surface = self.addr + Form::surface_at;
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	method_at(c, depth, civ3_diplomacy_form_print_any_message, self.addr, {u32(message), u32(arg)});
	int32_t lines = 0;
	for (uint32_t text = globals::temp_str; text; ++lines)
		text = method_at(c, depth, civ3_surface_wrap_line, surface, {text, u32(words_width)});
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
}

// A count of a player's relations toward another raised to `value`: sent
// in a network game, else set.
void set_relation(rc::Cpu& c, uint32_t depth, int32_t from, int32_t to, uint32_t which, int32_t add) {
	const auto count = [&] { return player(c, u32(from)).relations()[u32(to)][which]; };
	const int32_t value = static_cast<int32_t>(u32(count()) + u32(add));
	if (multiplayer(c, depth))
		method_at(c, depth, civ3_mp_send_relation, globals::mp_object, {u32(from), u32(to), which, u32(value)});
	else
		count() = value;
}

// A list emptied as the game does it inline: each item deleted through its
// vtable, then the list's fields cleared.
void clear(rc::Cpu& c, uint32_t depth, TripleList list) {
	for (uint32_t item = list.head().get(); item;) {
		const uint32_t next = TripleNode{c.mem, item}.next().get();
		virtual_at(c, depth, item, 0, {1});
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
	const auto ours = [&] { return offers(self, DiplomacyForm::our_offers_at).addr; };
	const auto theirs = [&] { return offers(self, DiplomacyForm::their_offers_at).addr; };
	const auto proposed = [&](int32_t message) {
		say(c, depth, self, message, 0);
		direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self);
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_up>(c, depth, self.leader());
	};
	if (static_cast<uint8_t>(method_at(c, depth, civ3_player_ai_offer_peace, them().addr, {ours(), theirs(), u32(me(c)), 1}))) {
		if (self.mode() != 2) self.mode() = 3;
		self.unknown_ee9() = 1;
		self.meetings() = self.meetings() + 1;
		proposed(message_peace);
	} else if (direct_at<players::peace_terms>(c, depth, them(), TripleList(c, ours()), TripleList(c, theirs()), me(c))) {
		self.unknown_ee9() = 1;
		self.mode() = 3;
		self.outcome() = 2;
		self.meetings() = self.meetings() + 1;
		proposed(message_peace_terms);
	} else {
		self.can_ask_peace() = 0;
		self.meetings() = self.meetings() + 1;
		say(c, depth, self, message_no_peace, 0);
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_down>(c, depth, self.leader());
	}
}

void diplomacy_form_accept_deal(rc::Cpu& c, DiplomacyForm self, bool counted) {
	// A network game's copies of the two sides' offers, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t frame = 0x3960, depth = frame + 0x10;
	const uint32_t ours_at = c.esp - frame, theirs_at = ours_at + mp_deal_items * 12;
	const auto other = [&] { return self.other().get(); };
	const TripleList ours = offers(self, DiplomacyForm::our_offers_at), theirs = offers(self, DiplomacyForm::their_offers_at);
	if (counted) {
		// Both parts are read before either is sent, as the original does
		// in a network game; outside one the second is raised after the
		// first, which is the same.
		set_relation(c, depth, me(c), other(), relation_trades, 1);
		set_relation(c, depth, other(), me(c), relation_trades, 1);
	}
	if (multiplayer(c, depth)) {
		for (uint32_t k = 0; k < mp_deal_items * 3; ++k) {
			rc::wr32(c.mem, ours_at + 4 * k, ~0u);
			rc::wr32(c.mem, theirs_at + 4 * k, ~0u);
		}
		const auto copy = [&](TripleList list, uint32_t to) {
			for (uint32_t item = list.head().get(); item; item = TripleNode{c.mem, item}.next().get(), to += 12)
				for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, to + 4 * k, u32(TripleNode{c.mem, item}.item()[k]));
		};
		copy(theirs, theirs_at);
		copy(ours, ours_at);
		method_at(c, depth, civ3_mp_send_deal, globals::mp_object, {u32(me(c)), u32(other()), theirs_at, ours_at});
	} else {
		direct_at<players::apply_trade>(c, depth, player(c, u32(me(c))), other(), theirs, ours);
		direct_at<players::apply_trade>(c, depth, player(c, u32(other())), me(c), ours, theirs);
	}
	// With peace among what the other gives, peace between the alliances.
	for (uint32_t item = theirs.head().get(); item; item = TripleNode{c.mem, item}.next().get()) {
		const TripleNode node{c.mem, item};
		if (node.item()[0] != 0 || node.item()[1] != 0) continue;
		if (multiplayer(c, depth))
			direct_at<mp_send_alliance_peace>(c, depth, globals::mp_object, me(c), other());
		else
			direct_at<players::make_alliance_peace>(c, depth, player(c, u32(me(c))), other());
		break;
	}
	// Peace offered ends the meeting without ending the deals.
	if (self.tradable_treaties()[2]) self.meeting() = 0;
	self.unknown_ee9() = 0;
	clear(c, depth, theirs);
	clear(c, depth, ours);
	if (self.meeting()) {
		self.meeting() = 0;
		if (multiplayer(c, depth)) {
			method_at(c, depth, civ3_mp_send_end_deals, globals::mp_object, {u32(me(c)), u32(other())});
		} else {
			direct_at<players::end_deal_item>(c, depth, player(c, u32(me(c))), other(), 0, 0, 0);
			direct_at<players::end_deal_item>(c, depth, player(c, u32(other())), me(c), 0, 0, 0);
		}
	}
	self.unknown_ecc() = 0;
	self.unknown_ed0() = 0;
	direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self);
	if (!(the_game(c).human_players() & (1u << (player(c, u32(other())).id() & 31)))) {
		direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
		direct_at<leader_art_mood_up>(c, depth, self.leader());
	}
	direct_at<window_refresh>(c, depth, Form(c, globals::message_log));
}

void diplomacy_form_propose_deal(rc::Cpu& c, DiplomacyForm self, int32_t how) {
	// The deal's shortfall and the third player the AI's answer names, where
	// the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x28;
	Field<int32_t> shortfall{c.mem, c.esp - 0x18}, third{c.mem, c.esp - 0x14};
	const auto other = [&] { return self.other().get(); };
	const auto them = [&] { return player(c, u32(other())); };
	const int32_t answer = direct_at<players::consider_trade>(
	    c, depth, them(), gaddr<TripleList>(offers(self, DiplomacyForm::our_offers_at).addr),
	    gaddr<TripleList>(offers(self, DiplomacyForm::their_offers_at).addr), me(c), 0u, 1u, false, false,
	    gaddr<int32_t>(shortfall.addr), gaddr<int32_t>(0u), gaddr<int32_t>(third.addr));
	const auto refused = [&](int32_t message, int32_t arg) {
		say(c, depth, self, message, arg);
		direct_at<leader_art_mood_down>(c, depth, self.leader());
	};
	bool accepted = answer == answer_accept;
	if (accepted) {
		if (how == propose_gift && shortfall > 0) set_relation(c, depth, other(), me(c), relation_given, shortfall);
	} else if (how != propose_demand) {
		const int32_t named = third;
		if (answer < first_other_message) self.meetings() = self.meetings() + 1;
		return refused(answer, named);
	} else if (direct_at<players::would_yield_to_demand>(c, depth, them(), me(c), shortfall)) {
		accepted = true;
	} else {
		set_relation(c, depth, me(c), other(), relation_refused, 1);
		self.meetings() = self.meetings() + 1;
		return refused(message_reject_threat, 0);
	}
	self.mode() = 1;
	if (how == propose_demand) {
		set_relation(c, depth, me(c), other(), relation_yielded, 1);
		self.meetings() = self.meetings() + 1;
		say_any(c, depth, self, message_yield, 0);
	} else if (how == propose_gift) {
		self.meetings() = self.meetings() + 1;
		say_any(c, depth, self, message_thanks, 0);
	} else {
		const int32_t named = third;
		if (answer < first_other_message) self.meetings() = self.meetings() + 1;
		say_any(c, depth, self, answer, named);
	}
	direct_at<diplomacy_form_accept_deal>(c, depth, self, how == propose_trade);
}

void diplomacy_form_advise_trade(rc::Cpu& c, DiplomacyForm self) {
	// The script's parse position and its conditions' results, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x18;
	const uint32_t line_at = c.esp - 0xc, value_at = c.esp - 8, other_at = c.esp - 4;
	const AdvisorWords words(c, globals::advisor_words);
	const auto mine = [&] { return player(c, u32(me(c))); };
	const auto other = [&] { return self.other().get(); };
	const auto begin = [&] {
		words.trade_word().bytes()[0] = 0;
		const uint32_t noun = method_at(c, depth, civ3_player_civ_noun, player(c, u32(other())).addr);
		call_at(c, depth, civ3_text_param_string, {0, noun, ~0u, ~0u});
		return words.trade_word().addr;
	};
	if (mine().at_war()[u32(other())]) return;
	if (mine().embargoes()[u32(other())]) {
		const uint32_t into = begin();
		advisor_say_skipping(c, depth, self.addr, globals::str_dipl_trade_our_embargo, into);
		return;
	}
	uint32_t section = globals::str_dipl_trade_their_embargo;
	if (!player(c, u32(other())).embargoes()[u32(me(c))]) {
		if (static_cast<uint8_t>(method_at(c, depth, civ3_player_trade_route_to, mine().addr, {u32(other()), 1}))) return;
		section = direct_at<player_capitals_share_landmass>(c, depth, mine(), other()) ? globals::str_dipl_trade_land
		                                                                               : globals::str_dipl_trade_water;
	}
	const uint32_t into = begin();
	advisor_say_script(c, depth, section, into, line_at, other_at, value_at);
}

bool player_capitals_share_landmass(rc::Cpu& c, Player p, int32_t q) {
	const IdList cities = the_city_list(c);
	const City mine{c.mem, cities.object(p.capital())};
	const City theirs{c.mem, cities.object(player(c, u32(q)).capital())};
	if (!mine || !theirs) return false;
	const Map map = the_map(c);
	const auto tile = [&](City city) {
		const uint32_t index = (u32(map.width() >> 1) * u32(int32_t{city.y()}) + ((u32(int32_t{city.x()}) & 0xffff) >> 1)) & 0xffff;
		return direct<map::tile>(c, map, static_cast<int32_t>(index));
	};
	const Tile here = tile(mine);
	const Tile there = tile(theirs);
	const int16_t theirs_landmass = static_cast<int16_t>(call_virtual(c, there.addr, Tile::get_landmass));
	return static_cast<int16_t>(call_virtual(c, here.addr, Tile::get_landmass)) == theirs_landmass;
}

void mp_send_alliance_peace(rc::Cpu& c, uint32_t self, int32_t from, int32_t to) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and the two players. Its kind is none of the few that go out in
	// any state of the connection.
	constexpr uint32_t depth = 0x3c, size = 0x38;
	const uint32_t message = c.esp - size;
	method_at(c, depth, civ3_mp_message_make, message, {0x72, size, 0, 0});
	rc::wr32(c.mem, message + 0x30, u32(from));
	rc::wr32(c.mem, message + 0x34, u32(to));
	if (static_cast<int32_t>(rc::rd32(c.mem, self + 0x2060)) > 2) call_at(c, depth, civ3_mp_message_send, {0, message, 8});
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_ask_peace, civ3::ui::diplomacy_form_ask_peace);
CIV3_ADAPTER(diplomacy_form_accept_deal, civ3::ui::diplomacy_form_accept_deal);
CIV3_ADAPTER(diplomacy_form_propose_deal, civ3::ui::diplomacy_form_propose_deal);
CIV3_ADAPTER(diplomacy_form_advise_trade, civ3::ui::diplomacy_form_advise_trade);
CIV3_ADAPTER(player_capitals_share_landmass, civ3::ui::player_capitals_share_landmass);
CIV3_ADAPTER(mp_send_alliance_peace, civ3::ui::mp_send_alliance_peace);
