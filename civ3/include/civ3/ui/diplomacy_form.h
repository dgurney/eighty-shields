// The diplomacy screen (C3X's DiploForm): the form, the global
// diplomacy_form, on which a player meets another's leader, reads their
// words and trades with them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"

namespace civ3 {

// An item of one of the screen's lists of what can be traded (C3X's
// TradableItem).
struct TradableItemLayout {
	gaddr<int8_t> label;               // 0x00, its name, where the list has one
	uint8_t ours;                      // 0x04, the player has it to trade
	uint8_t ours_tradable;             // 0x05, and can trade it
	uint8_t theirs;                    // 0x06, the same of the other party
	uint8_t theirs_tradable;           // 0x07
	uint32_t offered;                  // 0x08, the sides that have it on the table: 1 they, 2 we
};
static_assert(offsetof(TradableItemLayout, ours) == 0x04);
static_assert(offsetof(TradableItemLayout, theirs) == 0x06);
static_assert(offsetof(TradableItemLayout, offered) == 0x08);
static_assert(sizeof(TradableItemLayout) == 0xc);

struct TradableItem : View<TradableItem, TradableItemLayout> {
	using View::View;
	CIV3_FIELDS(label, ours, ours_tradable, theirs, theirs_tradable, offered)

	// The original passes the four adjacent availability bytes as a dword
	// to diplomacy_form_print_tradable_item_name.
	uint32_t availability() const {
		return uint32_t{ours()} | (uint32_t{ours_tradable()} << 8) |
		       (uint32_t{theirs()} << 16) | (uint32_t{theirs_tradable()} << 24);
	}
};

// The screen, as far as its hand-written methods read it.
struct DiplomacyFormLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	// The paths its pictures and words were read from last (Path), which a
	// load reads again only where the scenario resolves them otherwise.
	char paths[9][0x104];              // 0x0574
	int32_t other;                     // 0x0e98, the other party, a player
	int32_t messages_said;             // 0x0e9c, the other's messages so far, which pick its line among a group's
	// Set as the screen draws itself whole, and as a part is drawn again:
	// by a move of the mouse the player's choices, their list, ours, the
	// table and the expressions, and the advisor's words at each step of
	// their fade. The idle (diplomacy_form_show_drawn) puts those on the
	// screen and clears them.
	uint8_t drawn;                     // 0x0ea0
	uint8_t drawn_choices;             // 0x0ea1
	uint8_t drawn_theirs;              // 0x0ea2
	uint8_t drawn_ours;                // 0x0ea3
	uint8_t drawn_table;               // 0x0ea4
	uint8_t drawn_advice;              // 0x0ea5
	uint8_t drawn_expressions;         // 0x0ea6
	uint8_t open;                      // 0x0ea7, while the screen is open (the global diplomacy_form_is_open)
	uint8_t meeting;                   // 0x0ea8, while the two meet [guess]: their deals end as it closes
	uint8_t pad3[0xeac - 0xea9];
	int32_t outcome;                   // 0x0eac, 5 the player declares war, 1 the other takes offence [guess]
	// What the mouse is over, or -1: the row of the player's choices that
	// the choice starts at, the rows shown of our list and of theirs, and
	// the table's rows of their offers and of ours.
	int32_t hovered_choice;            // 0x0eb0
	int32_t hovered_ours;              // 0x0eb4
	int32_t hovered_theirs;            // 0x0eb8
	int32_t hovered_their_offer;       // 0x0ebc
	int32_t hovered_our_offer;         // 0x0ec0
	// The first rows shown: of our list and theirs, of their offers and
	// ours on the table (cleared as it closes), and of the deals in force.
	int32_t first_ours;                // 0x0ec4
	int32_t first_theirs;              // 0x0ec8
	int32_t first_their_offer;         // 0x0ecc
	int32_t first_our_offer;           // 0x0ed0
	int32_t first_deal;                // 0x0ed4
	int32_t mode;                      // 0x0ed8, C3X's; 2 keeps the offers as it closes
	// The advisor's words: they stand for 5 s, or 15 after the AI's answer,
	// then fade out in steps of 50 ms for the next.
	uint32_t fade_time;                // 0x0edc, timeGetTime's at the fade's start or last step
	int32_t advice_shade;              // 0x0ee0, the grey of the advisor's words, by its low byte
	uint32_t advice_time;              // 0x0ee4, timeGetTime's as the advisor spoke
	uint8_t advice_fades;              // 0x0ee8, while the words fade
	uint8_t their_proposal;            // 0x0ee9, the table holds what the AI proposes; cleared as it closes
	uint8_t pad6[0xeec - 0xeea];
	int32_t trade_state;               // 0x0eec, 1 while the two trade, 2 while the table shows their deals in force
	uint32_t leader_time;              // 0x0ef0, timeGetTime's as the leader's art was drawn last, which its next draw takes
	int32_t advice_stays;              // 0x0ef4, 1 from the AI's answer (diplomacy_form_ai_answer), else 0
	int32_t hovered_box;               // 0x0ef8, the box (Box) the mouse was over at its last move, or -1
	// What the player can still ask, by message from first_refusable: 1
	// until the AI refuses it.
	uint8_t can_say[7];                // 0x0efc
	// The lists of what each side can trade, by category (Category): whether
	// it is expanded, opened on each side, and the items of each side that
	// it has and has not offered.
	uint8_t expanded[11];              // 0x0f03
	uint8_t our_open[11];              // 0x0f0e
	uint8_t their_open[11];            // 0x0f19
	int32_t our_counts[11];            // 0x0f24
	int32_t their_counts[11];          // 0x0f50
	uint8_t book_cursor;               // 0x0f7c, the mouse has the Civilopedia's cursor
	uint8_t pad9[0xf80 - 0xf7d];
	// The offers on the table by player (C3X's TradeOfferList; an offer is a
	// kind, an id and an amount): theirs and ours.
	embed<TripleList> their_offers[32]; // 0x0f80
	embed<TripleList> our_offers[32];  // 0x1180
	embed<TripleList> our_choices;     // 0x1380, what the player can say: a message, its argument and the lines it takes
	// The other party's words: the message, its argument and the lines it
	// takes.
	int32_t their_message;             // 0x1390
	int32_t their_message_arg;         // 0x1394
	int32_t their_message_lines;       // 0x1398
	gaddr<TradableItem> categories;    // 0x139c, the categories' names, 11
	// Each category's items (C3X's tradable_diplo_agreements to
	// tradable_units); the cities' and the units' are 0x200 and 0x2000 by
	// id, each with -1 for its label from the start-up.
	gaddr<TradableItem> items[11];     // 0x13a0
	gaddr<int8_t> moods[5];            // 0x13cc, the names of the AI's moods (C3X's attitudes)
	embed<RegionMap> boxes;            // 0x13e0, its 16 boxes that the mouse is told in (Box)
	// Its pictures (C3X's names): the screen's by what it shows, the lists'
	// arrows and the categories' icons.
	embed<Sprite> talk_art;            // 0x1440, talk_offer_img
	embed<Sprite> proposal_art;        // 0x146c, consider_img
	embed<Sprite> trade_art;           // 0x1498, counter_img
	embed<Sprite> up_arrow;            // 0x14c4
	embed<Sprite> down_arrow;          // 0x14f0
	embed<Sprite> person_art;          // 0x151c, MPcounter_img
	embed<Sprite> expanded_icons[11];  // 0x1548, large_icons
	embed<Sprite> icons[11];           // 0x172c, small_icons
	embed<Sprite> advice_box;          // 0x1910, diplowinbox_img
	embed<Surface> leader_surface;     // 0x193c, which the leader's art is drawn into
	embed<LeaderArt> leader;           // 0x1bf4, the other party's animated head
	// A network game's expressions [guess: of the player's leader head]: the
	// one chosen and the one under the mouse (-1 for none), of happy (0),
	// neutral and angry.
	int32_t expression;                // 0x2068
	int32_t hovered_expression;        // 0x206c
	embed<TextField> chat;             // 0x2070, the network chat
};
static_assert(offsetof(DiplomacyFormLayout, paths) == 0x0574);
static_assert(offsetof(DiplomacyFormLayout, other) == 0x0e98);
static_assert(offsetof(DiplomacyFormLayout, drawn) == 0x0ea0);
static_assert(offsetof(DiplomacyFormLayout, drawn_advice) == 0x0ea5);
static_assert(offsetof(DiplomacyFormLayout, open) == 0x0ea7);
static_assert(offsetof(DiplomacyFormLayout, meeting) == 0x0ea8);
static_assert(offsetof(DiplomacyFormLayout, outcome) == 0x0eac);
static_assert(offsetof(DiplomacyFormLayout, hovered_choice) == 0x0eb0);
static_assert(offsetof(DiplomacyFormLayout, first_ours) == 0x0ec4);
static_assert(offsetof(DiplomacyFormLayout, first_their_offer) == 0x0ecc);
static_assert(offsetof(DiplomacyFormLayout, mode) == 0x0ed8);
static_assert(offsetof(DiplomacyFormLayout, fade_time) == 0x0edc);
static_assert(offsetof(DiplomacyFormLayout, advice_fades) == 0x0ee8);
static_assert(offsetof(DiplomacyFormLayout, their_proposal) == 0x0ee9);
static_assert(offsetof(DiplomacyFormLayout, trade_state) == 0x0eec);
static_assert(offsetof(DiplomacyFormLayout, leader_time) == 0x0ef0);
static_assert(offsetof(DiplomacyFormLayout, advice_stays) == 0x0ef4);
static_assert(offsetof(DiplomacyFormLayout, hovered_box) == 0x0ef8);
static_assert(offsetof(DiplomacyFormLayout, can_say) == 0x0efc);
static_assert(offsetof(DiplomacyFormLayout, expanded) == 0x0f03);
static_assert(offsetof(DiplomacyFormLayout, our_open) == 0x0f0e);
static_assert(offsetof(DiplomacyFormLayout, their_open) == 0x0f19);
static_assert(offsetof(DiplomacyFormLayout, our_counts) == 0x0f24);
static_assert(offsetof(DiplomacyFormLayout, their_counts) == 0x0f50);
static_assert(offsetof(DiplomacyFormLayout, book_cursor) == 0x0f7c);
static_assert(offsetof(DiplomacyFormLayout, their_offers) == 0x0f80);
static_assert(offsetof(DiplomacyFormLayout, our_offers) == 0x1180);
static_assert(offsetof(DiplomacyFormLayout, our_choices) == 0x1380);
static_assert(offsetof(DiplomacyFormLayout, their_message) == 0x1390);
static_assert(offsetof(DiplomacyFormLayout, categories) == 0x139c);
static_assert(offsetof(DiplomacyFormLayout, items) == 0x13a0);
static_assert(offsetof(DiplomacyFormLayout, moods) == 0x13cc);
static_assert(offsetof(DiplomacyFormLayout, boxes) == 0x13e0);
static_assert(offsetof(DiplomacyFormLayout, talk_art) == 0x1440);
static_assert(offsetof(DiplomacyFormLayout, up_arrow) == 0x14c4);
static_assert(offsetof(DiplomacyFormLayout, person_art) == 0x151c);
static_assert(offsetof(DiplomacyFormLayout, expanded_icons) == 0x1548);
static_assert(offsetof(DiplomacyFormLayout, icons) == 0x172c);
static_assert(offsetof(DiplomacyFormLayout, advice_box) == 0x1910);
static_assert(offsetof(DiplomacyFormLayout, leader_surface) == 0x193c);
static_assert(offsetof(DiplomacyFormLayout, leader) == 0x1bf4);
static_assert(offsetof(DiplomacyFormLayout, expression) == 0x2068);
static_assert(offsetof(DiplomacyFormLayout, chat) == 0x2070);

struct DiplomacyForm : View<DiplomacyForm, DiplomacyFormLayout> {
	using View::View;

	// Its deleting thunk enters through the fixed form surface base.
	static DiplomacyForm from_surface(Surface surface) {
		constexpr uint32_t surface_offset = offsetof(DiplomacyFormLayout, form) + offsetof(FormLayout, surface);
		return civ3::containing<DiplomacyForm>(surface, surface_offset);
	}

	CIV3_FIELDS(form, paths, other, messages_said, drawn, drawn_choices, drawn_theirs, drawn_ours, drawn_table,
	            drawn_advice, drawn_expressions, open, meeting, outcome, hovered_choice, hovered_ours, hovered_theirs,
	            hovered_their_offer, hovered_our_offer, first_ours, first_theirs, first_their_offer, first_our_offer,
	            first_deal, mode, fade_time, advice_shade, advice_time, advice_fades, their_proposal, trade_state,
	            leader_time, advice_stays, hovered_box, can_say, expanded, our_open, their_open, our_counts, their_counts,
	            book_cursor, their_offers, our_offers, our_choices, their_message, their_message_arg,
	            their_message_lines, categories, items, moods, boxes, talk_art, proposal_art, trade_art, up_arrow,
	            down_arrow, person_art, expanded_icons, icons, advice_box, leader_surface, leader, expression,
	            hovered_expression, chat)

	// The categories of what can be traded (C3X's TradableItemKind), which
	// are an offer's kinds too.
	enum Category : int32_t {
		treaties,
		alliances,
		embargoes,
		maps,
		contacts,
		strategic_resources,
		luxuries,
		gold,
		technologies,
		cities,
		units,
		category_count,
	};
	// Its boxes by id, as its start-up makes them: the table's three tabs,
	// the arrows of our list and of theirs, the table and the arrows of
	// their offers and of ours, the advisor's head and words, and the two
	// buttons of a network game.
	enum Box : int32_t {
		clear_table_box,
		new_deal_box,
		active_deals_box,
		ours_up_box,
		ours_down_box,
		theirs_up_box,
		theirs_down_box,
		table_box,
		their_offers_up_box,
		their_offers_down_box,
		our_offers_up_box,
		our_offers_down_box,
		advisor_head_box,
		advisor_words_box,
		accept_box,
		send_box,
	};

	// `paths`' pictures and words, in the order the form keeps them.
	enum Path : uint32_t {
		advice_box_path,
		proposal_art_path,
		trade_art_path,
		down_arrow_path,
		person_art_path,
		talk_art_path,
		words_path,
		up_arrow_path,
		icons_path,
	};
	// trade_state's values.
	enum TradeState : int32_t { new_deal = 1, deals_in_force = 2 };
	// TradableItem::offered's bits.
	enum Offered : uint32_t { by_them = 1, by_us = 2 };
	// The first of the player's messages that the AI can refuse for good
	// (can_say).
	static constexpr int32_t first_refusable = 0x41;
	// The offers by player (C3X's TradeOfferList, 16 bytes: a count at 4,
	// the first and last items at 8 and 0xc, an item's next at its 0x10):
	// theirs and ours.
	static constexpr uint32_t their_offers_at = 0xf80, our_offers_at = 0x1180, offer_list_size = 0x10;
	// The text field of a network game's chat [guess] (0x2070).
	static constexpr uint32_t chat_at = 0x2070;
	// The player's choices of what to say (0x1380, a list of items of a
	// message, its argument and the lines it takes).
	static constexpr uint32_t our_choices_at = 0x1380;
	// The vtable's slots: its drawing (0x58), and its last, which leaves the
	// window (0x170, diplomacy_form_leave: with 1 the leader's art stays).
	static constexpr uint32_t draw_slot = 0x58, leave_slot = 0x170;
	CIV3_VIRTUAL(leave, leave_slot, void(uint8_t))
};

CIV3_GLOBAL(the_diplomacy_form, diplomacy_form, DiplomacyForm);

namespace ui {

DiplomacyForm diplomacy_form_construct(rc::Cpu& c, DiplomacyForm self);
uint32_t diplomacy_form_destruct(rc::Cpu& c, DiplomacyForm self);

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

// The player's words (0x005157e0), the messages from 0x35: the name of the
// other's leader, the offers of a side or a city where the words take one
// as their parameter, and their section of Text\diplomacy.txt, read as the
// AI's are.
void diplomacy_form_print_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg);

// The words of a section of Text\diplomacy.txt in temp_str, for the two
// functions above, whose frames have the section's name 0x100 below their
// entry esp and the line's parse position under it (their calls go below
// words_depth). The section's head groups its lines by the other's
// civilization, the players' power [guess] and the other's mood; its
// messages so far pick the line in its group. Outside a network game the
// debugging flag [guess] adds the section's name.
constexpr uint32_t words_depth = 0x118;

// The offers of `list` as the text parameter `index` (0x0050ea80): up to
// six items' texts (deal_item_text), without peace's (kind 0, item 0) where
// `skip_peace`, joined by commas and the label "and": "a and b", "a, b, and
// c". The text is built in the frame's 0x100 bytes below the entry esp.
void diplomacy_form_param_offers(rc::Cpu& c, DiplomacyForm self, uint32_t index, TripleList list, uint8_t skip_peace);

// The other party's words or the player's by the message (0x005161a0):
// the AI's below 0x35, the player's from it.
void diplomacy_form_print_any_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg);

// The next line of `text` that fits in `width` (0x0050ea50), or none for no
// text: the surface's wrapping from the text's start, with the width's own
// argument slot for the wrapping to write its line's width back to.
gaddr<const char> surface_wrap_line(rc::Cpu& c, Surface surface, gaddr<const char> text, int32_t width);
void diplomacy_form_print_section(rc::Cpu& c, DiplomacyForm self);

// The leader's art set by the AI's mood (0x0051b4f0): 50 less three times
// its attitude toward the player, within 20 and 80, then by what it makes
// of the offers on the table (20 more for those it accepts, none, 10 or 20
// less by how far it is from that), within 0 and 100.
void diplomacy_form_ai_mood(rc::Cpu& c, DiplomacyForm self);

// The foreign advisor's word on the trade (0x00517b70): emptied, then the
// AI's answer to the offers on the table said from the script's section of
// that answer (accepted, or rejected weakly, neutrally or strongly), or
// for any other answer the total rejection's lines with script_line_skip.
// The words then stay their longer time, from now.
void diplomacy_form_ai_answer(rc::Cpu& c, DiplomacyForm self);

// The screen opened with a player (0x00505f40, C3X's
// DiploForm_do_diplomacy): a war the player starts confirmed first (and
// refused while a pending deal of a network game is busy), an AI's
// audience asked for (and refused when it won't meet), the offers copied
// in, the leader's art loaded and the message set; for message -1 a third
// civ the AI talks of chosen by a random draw among those it knows. Then
// the window runs until it closes, its outcome becomes the result, and in
// a network game the relation sent.
void diplomacy_form_do_diplomacy(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg, int32_t civ,
                                 uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList our_offers,
                                 TripleList their_offers);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_construct, diplomacy_form_construct);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_destruct, diplomacy_form_destruct);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_set_their_message, diplomacy_form_set_their_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_close, diplomacy_form_close);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_reset_our_message_choices, diplomacy_form_reset_our_message_choices);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_tradeable_items, diplomacy_form_draw_tradeable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_assemble_tradable_items, diplomacy_form_assemble_tradable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_do_diplomacy, diplomacy_form_do_diplomacy);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_ai_message, diplomacy_form_print_ai_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_message, diplomacy_form_print_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_any_message, diplomacy_form_print_any_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_param_offers, diplomacy_form_param_offers);
CIV3_NATIVE(thiscall, civ3::ui::surface_wrap_line, surface_wrap_line);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_ai_mood, diplomacy_form_ai_mood);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_ai_answer, diplomacy_form_ai_answer);
