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
#include "civ3/globals.h"
#include "civ3/exe_names.h"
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

TripleList* ours(DiplomacyForm* self) { return &self->our_offers[self->other]; }
TripleList* theirs(DiplomacyForm* self) { return &self->their_offers[self->other]; }

// The other party's words `message` set, with the lines they take.
void say(DiplomacyForm* self, int32_t message, int32_t arg) {
	const int32_t lines = self->set_their_message(message, arg, words_width);
	self->their_message = message;
	self->their_message_arg = arg;
	self->their_message_lines = lines;
}

// The same for the words that either party may say, each line wrapped by
// itself.
void say_any(DiplomacyForm* self, int32_t message, int32_t arg) {
	Surface* surface = self;
	surface->Surface::set_font(civ3::ui::font_get(0xe, 0), nullptr, nullptr, nullptr);
	self->print_any_message(message, arg);
	int32_t lines = 0;
	for (const char* text = civ3::temp_str().ptr(); text; ++lines)
		text = civ3::ui::surface_wrap_line(surface, text, words_width);
	self->their_message = message;
	self->their_message_arg = arg;
	self->their_message_lines = lines;
}

// A count of a player's relations toward another raised to `value`: sent
// in a network game, else set.
void set_relation(int32_t from, int32_t to, uint32_t which, int32_t add) {
	const auto count = [&] () -> int32_t& { return player(civ3::game_state, from)->relations[to][static_cast<int32_t>(which)]; };
	const int32_t value = static_cast<int32_t>(static_cast<uint32_t>(count()) + static_cast<uint32_t>(add));
	if (civ3::net::is_multiplayer())
		the_mp_object().MpObject::send_relation(from, to, which, value);
	else
		count() = value;
}

// A list emptied as the game does it inline: each item deleted through its
// vtable, then the list's fields cleared.
void clear(TripleList* list) {
	for (TripleNode* item = list->head; item;) {
		TripleNode* next = item->next;
		item->delete_with(1);
		item = next;
	}
	list->head = nullptr;
	list->tail = nullptr;
	list->count = 0;
}

} // namespace

} // namespace civ3::ui

void civ3::DiplomacyForm::ask_peace() {
	DiplomacyForm* self = this;
	const auto them = [&] { return player(civ3::game_state, self->other); };
	const auto proposed = [&](int32_t message) {
		ui::say(self, message, 0);
		self->assemble_tradable_items();
		self->reset_our_message_choices();
		self->leader.mood_up();
	};
	if (them()->ai_offer_peace(civ3::game_state, ui::ours(self), ui::theirs(self), civ3::screen_player(), true)) {
		if (self->mode != 2) self->mode = 3;
		self->their_proposal = 1;
		self->messages_said = self->messages_said + 1;
		proposed(ui::message_peace);
	} else if (them()->peace_terms(civ3::game_state, ui::ours(self), ui::theirs(self), civ3::screen_player())) {
		self->their_proposal = 1;
		self->mode = 3;
		self->outcome = 2;
		self->messages_said = self->messages_said + 1;
		proposed(ui::message_peace_terms);
	} else {
		self->can_say[0x44 - DiplomacyForm::first_refusable] = 0;
		self->messages_said = self->messages_said + 1;
		ui::say(self, ui::message_no_peace, 0);
		self->reset_our_message_choices();
		self->leader.mood_down();
	}
}

void civ3::DiplomacyForm::accept_deal(bool counted) {
	DiplomacyForm* self = this;
	// A network game's copies of the two sides' offers, where the original's
	// frame has them; the calls go below it.
	using Offers = int32_t[ui::mp_deal_items][3];

	Offers our_copy{};
	Offers their_copy{};
	const auto other = [&] { return self->other; };
	TripleList* ours = ui::ours(self), *theirs = ui::theirs(self);
	if (counted) {
		// Both parts are read before either is sent, as the original does
		// in a network game; outside one the second is raised after the
		// first, which is the same.
		ui::set_relation(civ3::screen_player(), other(), ui::relation_trades, 1);
		ui::set_relation(other(), civ3::screen_player(), ui::relation_trades, 1);
	}
	if (civ3::net::is_multiplayer()) {
		for (uint32_t item = 0; item < ui::mp_deal_items; ++item)
			for (uint32_t word = 0; word < 3; ++word) {
				our_copy[item][word] = -1;
				their_copy[item][word] = -1;
			}
		const auto copy = [&](TripleList* list, int32_t (&to)[ui::mp_deal_items][3]) {
			uint32_t index = 0;
			for (TripleNode* item = list->head; item; item = item->next, ++index)
				for (uint32_t word = 0; word < 3; ++word) to[static_cast<int32_t>(index)][word] = item->item[word];
		};
		copy(theirs, their_copy);
		copy(ours, our_copy);
		the_mp_object().MpObject::send_deal(civ3::screen_player(), other(), &their_copy[0][0], &our_copy[0][0]);
	} else {
		player(civ3::game_state, civ3::screen_player())->apply_trade(civ3::game_state, other(), theirs, ours);
		player(civ3::game_state, other())->apply_trade(civ3::game_state, civ3::screen_player(), ours, theirs);
	}
	// With peace among what the other gives, peace between the alliances.
	for (TripleNode* item = theirs->head; item; item = item->next) {
		TripleNode* node = item;
		if (node->item[0] != 0 || node->item[1] != 0) continue;
		if (civ3::net::is_multiplayer())
			ui::mp_send_alliance_peace(&civ3::the_mp_object(), civ3::screen_player(), other());
		else
			player(civ3::game_state, civ3::screen_player())->make_alliance_peace(civ3::game_state, other());
		break;
	}
	// Peace offered ends the meeting without ending the deals.
	if (self->items[0]->offered) self->meeting = 0;
	self->their_proposal = 0;
	ui::clear(theirs);
	ui::clear(ours);
	if (self->meeting) {
		self->meeting = 0;
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_end_deals(civ3::screen_player(), other());
		} else {
			player(civ3::game_state, civ3::screen_player())->end_deal_item(civ3::game_state, other(), 0, 0, 0);
			player(civ3::game_state, other())->end_deal_item(civ3::game_state, civ3::screen_player(), 0, 0, 0);
		}
	}
	self->first_their_offer = 0;
	self->first_our_offer = 0;
	self->assemble_tradable_items();
	if (!(the_game().human_players & (1u << (player(civ3::game_state, other())->id & 31)))) {
		self->reset_our_message_choices();
		self->leader.mood_up();
	}
	ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui()));
}

void civ3::DiplomacyForm::propose_deal(int32_t how) {
	DiplomacyForm* self = this;
	// The deal's shortfall and the third player the AI's answer names, where
	// the original's frame has them; the calls go below it.
	int32_t third_storage{};
	int32_t shortfall_storage{};
	int32_t& shortfall = shortfall_storage, &third = third_storage;
	const auto other = [&] { return self->other; };
	const auto them = [&] { return player(civ3::game_state, other()); };
	const int32_t answer = them()->consider_trade(civ3::game_state, ui::ours(self), ui::theirs(self), civ3::screen_player(), 0u, 1u, false, false, &shortfall, static_cast<int32_t*>(nullptr), &third);
	const auto refused = [&](int32_t message, int32_t arg) {
		ui::say(self, message, arg);
		self->leader.mood_down();
	};
	bool accepted = answer == ui::answer_accept;
	if (accepted) {
		if (how == ui::propose_gift && shortfall > 0) ui::set_relation(other(), civ3::screen_player(), ui::relation_given, shortfall);
	} else if (how != ui::propose_demand) {
		const int32_t named = third;
		if (answer < ui::first_other_message) self->messages_said = self->messages_said + 1;
		return refused(answer, named);
	} else if (them()->would_yield_to_demand(civ3::game_state, civ3::screen_player(), shortfall)) {
		accepted = true;
	} else {
		ui::set_relation(civ3::screen_player(), other(), ui::relation_refused, 1);
		self->messages_said = self->messages_said + 1;
		return refused(ui::message_reject_threat, 0);
	}
	self->mode = 1;
	if (how == ui::propose_demand) {
		ui::set_relation(civ3::screen_player(), other(), ui::relation_yielded, 1);
		self->messages_said = self->messages_said + 1;
		ui::say_any(self, ui::message_yield, 0);
	} else if (how == ui::propose_gift) {
		self->messages_said = self->messages_said + 1;
		ui::say_any(self, ui::message_thanks, 0);
	} else {
		const int32_t named = third;
		if (answer < ui::first_other_message) self->messages_said = self->messages_said + 1;
		ui::say_any(self, answer, named);
	}
	self->accept_deal(how == ui::propose_trade);
}

void civ3::DiplomacyForm::advise_trade() {
	DiplomacyForm* self = this;
	// The script's parse position and its conditions' results, where the
	// original's frame has them; the calls go below it.

	char* line_at_storage{};
	char*& line_at = line_at_storage;
	int32_t value_at{};
	int32_t other_at{};
	AdvisorWords* words = &the_advisor_words();
	const auto mine = [&] { return player(civ3::game_state, civ3::screen_player()); };
	const auto other = [&] { return self->other; };
	const auto begin = [&] {
		words->trade_word[0] = 0;
		char* const noun = player(civ3::game_state, other())->civ_noun(civ3::game_state);
		civ3::engine::text_param_string(0, noun, -1, -1);
		return words->trade_word.ptr();
	};
	if (mine()->at_war[other()]) return;
	if (mine()->embargoes[other()]) {
		char* const into = begin();
		ui::advisor_say_skipping(self, ::source_literals::str_dipl_trade_our_embargo.ptr(), into);
		return;
	}
	const char* section = ::source_literals::str_dipl_trade_their_embargo.ptr();
	if (!player(civ3::game_state, other())->embargoes[civ3::screen_player()]) {
		if (mine()->trade_route_to(civ3::game_state, other(), true)) return;
		section = ui::player_capitals_share_landmass(mine(), other()) ? ::source_literals::str_dipl_trade_land.ptr()
		                                                                               : ::source_literals::str_dipl_trade_water.ptr();
	}
	char* const into = begin();
	ui::advisor_say_script(section, into, &line_at, &other_at, &value_at);
}

namespace civ3::ui {

bool player_capitals_share_landmass(Player* p, int32_t q) {
	IdList* cities = &the_city_list();
	City* mine{static_cast<City*>(cities->object(p->capital))};
	City* theirs{static_cast<City*>(cities->object(player(civ3::game_state, q)->capital))};
	if (!mine || !theirs) return false;
	Map* map = &the_map();
	const auto tile = [&](City* city) {
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(int32_t{city->y}) + ((static_cast<uint32_t>(int32_t{city->x}) & 0xffff) >> 1)) & 0xffff;
		return map->tile(civ3::game_state, static_cast<int32_t>(index));
	};
	Tile* here = tile(mine);
	Tile* there = tile(theirs);
	const int16_t theirs_landmass = static_cast<int16_t>(there->get_landmass());
	return static_cast<int16_t>(here->get_landmass()) == theirs_landmass;
}

void mp_send_alliance_peace(MpObject* self, int32_t from, int32_t to) {
	// The message, in the original's frame: its head, made for its kind and
	// size, and the two players. Its kind is none of the few that go out in
	// any state of the connection.
	constexpr uint32_t size = sizeof(net::TwoPlayersMessage);
	net::AlliancePeaceMessage message_storage{};
	net::AlliancePeaceMessage* message = &message_storage;
	message->head.MessageHead::make(net::AlliancePeaceMessage::kind, size, 0u, int32_t{net::to_all});
	message->player = from;
	message->other = to;
	if (self->steps_since_reset > 2) net::message_send(0, &message->head, 8u);
}

} // namespace civ3::ui

