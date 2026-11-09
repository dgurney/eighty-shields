// The diplomacy screen (C3X's DiploForm): the form, the global
// diplomacy_form, on which a player meets another's leader, reads their
// words and trades with them.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/game/player.h"
#include "civ3/native.h"
#include "civ3/ui/regions.h"
#include "civ3/view.h"

namespace civ3 {

// An item of the lists of what can be traded (C3X's TradableItem).
struct TradableItemLayout {
	int32_t label;                     // 0x0, its name's text (C3X's); -1 from the start-up for the cities' and the units'
	uint8_t ours;                      // 0x4, the player has it to trade
	uint8_t ours_tradable;             // 0x5, and can trade it
	uint8_t theirs;                    // 0x6, the other has it
	uint8_t theirs_tradable;           // 0x7
	uint32_t offered;                  // 0x8, bit 0 the other offers it, bit 1 the player
};
static_assert(sizeof(TradableItemLayout) == 0xc);

struct TradableItem : View<TradableItem, TradableItemLayout> {
	using View::View;
	CIV3_FIELDS(label, ours, ours_tradable, theirs, theirs_tradable, offered)

	enum Offered : uint32_t { by_them = 1, by_us = 2 };
};

// The screen, as far as its hand-written methods read it.
struct DiplomacyFormLayout {
	static constexpr bool partial = true;
	// The categories of what can be traded (C3X's TradableItemKind).
	static constexpr uint32_t categories = 11;
	// The player's choices that the other can refuse for good: the messages
	// 0x41 to 0x47.
	static constexpr uint32_t refusable = 7;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0xe98 - 0x4];
	int32_t other;                     // 0x0e98, the other party, a player
	int32_t messages_said;             // 0x0e9c, the other's messages so far, which pick its line among a group's
	uint8_t pad1[0xea7 - 0xea0];
	uint8_t open;                      // 0x0ea7, while the screen is open
	uint8_t meeting;                   // 0x0ea8, while the two meet [guess]: their deals end as it closes
	uint8_t pad2[0xeac - 0xea9];
	int32_t outcome;                   // 0x0eac, 5 the player declares war, 1 the other takes offence [guess]
	uint8_t pad3[0xeb4 - 0xeb0];
	int32_t our_selected;              // 0x0eb4, the selected row of the player's list, from the first shown
	int32_t their_selected;            // 0x0eb8
	uint8_t pad4[0xec4 - 0xebc];
	int32_t our_first_row;             // 0x0ec4, the first row shown of the player's list of what can be traded
	int32_t their_first_row;           // 0x0ec8
	int32_t their_offers_first;        // 0x0ecc, the first shown of the other's offers on the table
	int32_t our_offers_first;          // 0x0ed0
	int32_t deals_first;               // 0x0ed4, the first row shown of the deals in force
	int32_t mode;                      // 0x0ed8, C3X's; 2 keeps the offers as it closes
	uint8_t pad5[0xee0 - 0xedc];
	int32_t unknown_ee0;               // 0x0ee0, cleared at each click
	uint32_t input_time;               // 0x0ee4, timeGetTime at the last click or change of the choices
	uint8_t unknown_ee8;               // 0x0ee8, cleared at each click
	uint8_t table_is_theirs;           // 0x0ee9, the deal on the table is the other's, to accept or refuse
	uint8_t pad6[0xeec - 0xeea];
	int32_t table;                     // 0x0eec, DiplomacyForm::Table: what the table shows
	uint32_t opened_time;              // 0x0ef0, timeGetTime as it opened
	int32_t unknown_ef4;               // 0x0ef4, cleared before the advisor speaks
	uint8_t pad7[0xefc - 0xef8];
	uint8_t can_say[refusable];        // 0x0efc, by message from 0x41: not yet refused
	uint8_t expanded[categories];      // 0x0f03, by category: its items shown
	uint8_t our_open[categories];      // 0x0f0e, the player has something of it
	uint8_t their_open[categories];    // 0x0f19
	int32_t our_counts[categories];    // 0x0f24, its items the player has and has not offered
	int32_t their_counts[categories];  // 0x0f50
	uint8_t pad8[0xf80 - 0xf7c];
	// The offers on the table by player (C3X's TradeOfferList): theirs
	// and ours, each a kind (a category), an item of it and an amount.
	embed<TripleList> their_offers[32]; // 0x0f80
	embed<TripleList> our_offers[32];  // 0x1180
	embed<TripleList> our_choices;     // 0x1380, what the player can say: a message, its argument, the lines it takes
	int32_t their_message[3];          // 0x1390, the other's words: the message, its argument, its lines
	gaddr<TradableItem> category_names; // 0x139c, by category, its name the item's label
	// What can be traded, by category and item (C3X's tradable_*); the
	// cities' and the units' by id, 0x200 and 0x2000 of them.
	gaddr<TradableItem> items[categories]; // 0x13a0
	gaddr<int8_t> attitudes[5];        // 0x13cc, C3X's
	embed<RegionMap> boxes;            // 0x13e0, its 16 boxes that the mouse is told in [guess]
	uint8_t pad9[0x193c - 0x1440];
	embed<Surface> leader_surface;     // 0x193c, which the leader's art is drawn into
};
static_assert(offsetof(DiplomacyFormLayout, other) == 0x0e98);
static_assert(offsetof(DiplomacyFormLayout, open) == 0x0ea7);
static_assert(offsetof(DiplomacyFormLayout, meeting) == 0x0ea8);
static_assert(offsetof(DiplomacyFormLayout, outcome) == 0x0eac);
static_assert(offsetof(DiplomacyFormLayout, our_selected) == 0x0eb4);
static_assert(offsetof(DiplomacyFormLayout, our_first_row) == 0x0ec4);
static_assert(offsetof(DiplomacyFormLayout, their_offers_first) == 0x0ecc);
static_assert(offsetof(DiplomacyFormLayout, mode) == 0x0ed8);
static_assert(offsetof(DiplomacyFormLayout, unknown_ee0) == 0x0ee0);
static_assert(offsetof(DiplomacyFormLayout, table_is_theirs) == 0x0ee9);
static_assert(offsetof(DiplomacyFormLayout, table) == 0x0eec);
static_assert(offsetof(DiplomacyFormLayout, can_say) == 0x0efc);
static_assert(offsetof(DiplomacyFormLayout, expanded) == 0x0f03);
static_assert(offsetof(DiplomacyFormLayout, our_open) == 0x0f0e);
static_assert(offsetof(DiplomacyFormLayout, their_open) == 0x0f19);
static_assert(offsetof(DiplomacyFormLayout, our_counts) == 0x0f24);
static_assert(offsetof(DiplomacyFormLayout, their_counts) == 0x0f50);
static_assert(offsetof(DiplomacyFormLayout, their_offers) == 0x0f80);
static_assert(offsetof(DiplomacyFormLayout, our_offers) == 0x1180);
static_assert(offsetof(DiplomacyFormLayout, our_choices) == 0x1380);
static_assert(offsetof(DiplomacyFormLayout, their_message) == 0x1390);
static_assert(offsetof(DiplomacyFormLayout, category_names) == 0x139c);
static_assert(offsetof(DiplomacyFormLayout, items) == 0x13a0);
static_assert(offsetof(DiplomacyFormLayout, attitudes) == 0x13cc);
static_assert(offsetof(DiplomacyFormLayout, boxes) == 0x13e0);
static_assert(offsetof(DiplomacyFormLayout, leader_surface) == 0x193c);

struct DiplomacyForm : View<DiplomacyForm, DiplomacyFormLayout> {
	using View::View;
	CIV3_FIELDS(vtable, other, messages_said, open, meeting, outcome, our_selected, their_selected, our_first_row,
	            their_first_row, their_offers_first, our_offers_first, deals_first, mode, unknown_ee0, input_time,
	            unknown_ee8, table_is_theirs, table, opened_time, unknown_ef4, can_say, expanded, our_open,
	            their_open, our_counts, their_counts, their_offers, our_offers, our_choices, their_message,
	            category_names, items, attitudes, boxes, leader_surface)

	// What the table shows: the deal being made, or the deals in force.
	enum Table : int32_t { new_deal = 1, deals_in_force = 2 };
	// The categories with two sides, which an offer puts on both lists.
	static constexpr int32_t treaties = 0, alliances = 1, embargoes = 2, gold = 7;
	static constexpr int32_t strategic_resources = 5, luxuries = 6;

	// The offers by player (C3X's TradeOfferList, 16 bytes: a count at 4,
	// the first and last items at 8 and 0xc, an item's next at its 0x10):
	// theirs and ours.
	static constexpr uint32_t their_offers_at = 0xf80, our_offers_at = 0x1180, offer_list_size = 0x10;
	// The leader's art (0x1bf4).
	static constexpr uint32_t leader_art_at = 0x1bf4;
	// A network game's mood of the player's leader, as shown and as last
	// sent [guess] (0x2068, 0x206c).
	static constexpr uint32_t mood_shown_at = 0x2068, mood_sent_at = 0x206c;
	// The text field of a network game's chat [guess] (0x2070).
	static constexpr uint32_t chat_at = 0x2070;
	// The player's choices of what to say (0x1380, a list of items of a
	// message, its argument and the lines it takes).
	static constexpr uint32_t our_choices_at = 0x1380;
	// The vtable's slot that closes it (0x170, with 0).
	static constexpr uint32_t close_slot = 0x170;
};

namespace ui {

// The other party's words (0x005161c0, C3X's
// DiploForm_set_their_message) in the text buffer, in the screen's font of
// size 0xe: the AI's line for a message below 0x35, the others' for the
// rest; it returns the lines they take at `width`.
int32_t diplomacy_form_set_their_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg,
                                         int32_t width);

// The screen closed (0x0050d830, C3X's DiploForm_close): the
// two parties' deals in progress ended (sent in a network game), the war
// the player declared declared, or, where the other took offence, its
// count of that raised and its roll to declare war made; in a network
// game with a person on the other side, the chat field emptied; unless
// its mode is 2, the offers of both sides deleted; then the window closed
// and the message log refreshed.
void diplomacy_form_close(rc::Cpu& c, DiplomacyForm self);

// The player's choices of what to say anew (0x00516260,
// C3X's DiploForm_reset_our_message_choices), each with the lines its text
// takes at the width of 0x1a8, by the screen's mode (0xed8): meeting (1),
// trading (2), the other's proposal (3) or its demand (4). Then, unless
// the other is a person: in a trade of two filled sides that the screen
// has not yet asked about, the AI's answer; otherwise the foreign
// advisor's word, the screen's sound (0x13) and the time it opened; and
// the AI's mood.
void diplomacy_form_reset_our_message_choices(rc::Cpu& c, DiplomacyForm self);

// One side's list of what it can trade (0x00518aa0, C3X's
// DiploForm_draw_tradeable_items), ours for `whose` 2, theirs else, in the
// font of size 0xe: the arrows where it scrolls; then from its first row
// shown, each of the 11 categories that is open (its name, the side's
// treasury for gold, its icon of expanded or not) and, under an expanded
// one, its items that the side has and has not offered (their names, a
// player's civilization's noun, or the side's copies of a resource to
// spare), grey where they cannot be traded or the trade ended, the selected
// row coloured; until the list's room, less the chat's lines in a network
// game with a person, is full.
void diplomacy_form_draw_tradeable_items(rc::Cpu& c, DiplomacyForm self, int32_t whose);

// What each side can trade assembled (0x0050ec10, C3X's
// DiploForm_assemble_tradable_items): of the 11 categories (the treaties,
// alliances and embargoes against a third, the maps, contact with a third,
// the strategic and the luxury resources, gold, the technologies, the
// cities but the capitals, and the units of the captured type in a capital
// [guess]), each item's having and being able to trade it on both sides,
// by the players' rules; while at war or meeting, only peace unless the
// player offers it. Then the offers checked against them (marked offered
// and counted out, or taken off; peace that cannot be offered ends the
// trade and starts over), gold beyond a treasury taken off, and in a
// hotseat game an offer unlike the deals the two keep clears their flags
// of each other.
void diplomacy_form_assemble_tradable_items(rc::Cpu& c, DiplomacyForm self);

// The AI's words (0x00510730): for each of its 53 messages,
// the names (the two players', a third's), offers, unit or city the words
// take as parameters, and the section of Text\diplomacy.txt that has
// them. The section's head groups its lines by the other's civilization,
// the players' power [guess] and the other's mood; its messages so far
// pick the line in its group, which becomes temp_str (and the section's
// name after it, with a debugging flag [guess] outside a network game).
void diplomacy_form_print_ai_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg);

// The screen opened with a player (0x00505f40, C3X's
// DiploForm_do_diplomacy): a war the player starts confirmed first (and
// refused while a pending deal of a network game is busy), an AI's
// audience asked for (and refused when it won't meet), the offers copied
// in, the leader's art loaded and the message set; for message -1 a third
// civ the AI talks of chosen by a random draw among those it knows. Then
// the window runs until it closes, its outcome becomes the result, and in
// a network game the relation sent.
void diplomacy_form_do_diplomacy(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg, int32_t civ,
                                 uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, uint32_t our_offers,
                                 uint32_t their_offers);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_set_their_message, diplomacy_form_set_their_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_close, diplomacy_form_close);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_reset_our_message_choices, diplomacy_form_reset_our_message_choices);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_tradeable_items, diplomacy_form_draw_tradeable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_assemble_tradable_items, diplomacy_form_assemble_tradable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_do_diplomacy, diplomacy_form_do_diplomacy);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_ai_message, diplomacy_form_print_ai_message);
