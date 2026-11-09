// The diplomacy screen (C3X's DiploForm): the form, the global
// diplomacy_form, on which a player meets another's leader, reads their
// words and trades with them.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/game/player.h"
#include "civ3/native.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/regions.h"
#include "civ3/view.h"

namespace civ3 {

// The screen, as far as its hand-written methods read it.
struct DiplomacyFormLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0xe98 - 0x4];
	int32_t other;                     // 0x0e98, the other party, a player
	int32_t meetings;                  // 0x0e9c, counted up with the AI's words, which pick their line by it
	uint8_t pad1[0xea8 - 0xea0];
	uint8_t meeting;                   // 0x0ea8, while the two meet [guess]: their deals end as it closes
	uint8_t pad2[0xeac - 0xea9];
	int32_t outcome;                   // 0x0eac, 5 the player declares war, 1 the other takes offence [guess]
	uint8_t pad3[0xecc - 0xeb0];
	int32_t unknown_ecc;               // 0x0ecc, cleared as it closes
	int32_t unknown_ed0;               // 0x0ed0, cleared as it closes
	uint8_t pad4[0xed8 - 0xed4];
	int32_t mode;                      // 0x0ed8, C3X's; 2 keeps the offers as it closes
	uint8_t pad5[0xee9 - 0xedc];
	uint8_t unknown_ee9;               // 0x0ee9, cleared as it closes
	uint8_t pad6[0xeff - 0xeea];
	uint8_t can_ask_peace;             // 0x0eff, until the AI refuses peace [guess]
	uint8_t pad9[0x1390 - 0xf00];
	// The other party's words: the message, its argument and the lines it
	// takes.
	int32_t their_message;             // 0x1390
	int32_t their_message_arg;         // 0x1394
	int32_t their_message_lines;       // 0x1398
	uint8_t pad10[0x13a0 - 0x139c];
	// The treaties that can be traded, items of 12 bytes as the cities' below
	// (peace first), whose third dword has the sides that offer it.
	gaddr<int32_t> tradable_treaties;  // 0x13a0
	uint8_t pad11[0x13c4 - 0x13a4];
	// What can be traded of the cities and the units, items of 12 bytes by
	// id (C3X's tradable_cities and tradable_units), 0x200 and 0x2000 of
	// them, each with -1 in its first dword from the start-up.
	gaddr<int32_t> tradable_cities;    // 0x13c4
	gaddr<int32_t> tradable_units;     // 0x13c8
	uint8_t pad7[0x13e0 - 0x13cc];
	embed<RegionMap> boxes;            // 0x13e0, its 16 boxes that the mouse is told in [guess]
	uint8_t pad8[0x193c - 0x1440];
	embed<Surface> leader_surface;     // 0x193c, which the leader's art is drawn into
	embed<LeaderArt> leader;           // 0x1bf4, the other party's animated head
};
static_assert(offsetof(DiplomacyFormLayout, other) == 0x0e98);
static_assert(offsetof(DiplomacyFormLayout, meetings) == 0x0e9c);
static_assert(offsetof(DiplomacyFormLayout, meeting) == 0x0ea8);
static_assert(offsetof(DiplomacyFormLayout, outcome) == 0x0eac);
static_assert(offsetof(DiplomacyFormLayout, unknown_ecc) == 0x0ecc);
static_assert(offsetof(DiplomacyFormLayout, mode) == 0x0ed8);
static_assert(offsetof(DiplomacyFormLayout, unknown_ee9) == 0x0ee9);
static_assert(offsetof(DiplomacyFormLayout, can_ask_peace) == 0x0eff);
static_assert(offsetof(DiplomacyFormLayout, their_message) == 0x1390);
static_assert(offsetof(DiplomacyFormLayout, their_message_lines) == 0x1398);
static_assert(offsetof(DiplomacyFormLayout, tradable_treaties) == 0x13a0);
static_assert(offsetof(DiplomacyFormLayout, tradable_cities) == 0x13c4);
static_assert(offsetof(DiplomacyFormLayout, tradable_units) == 0x13c8);
static_assert(offsetof(DiplomacyFormLayout, boxes) == 0x13e0);
static_assert(offsetof(DiplomacyFormLayout, leader_surface) == 0x193c);
static_assert(offsetof(DiplomacyFormLayout, leader) == 0x1bf4);

struct DiplomacyForm : View<DiplomacyForm, DiplomacyFormLayout> {
	using View::View;
	CIV3_FIELDS(vtable, other, meetings, meeting, outcome, unknown_ecc, unknown_ed0, mode, unknown_ee9, can_ask_peace,
	            their_message, their_message_arg, their_message_lines, tradable_treaties, tradable_cities,
	            tradable_units, boxes, leader_surface, leader)

	// The offers by player (C3X's TradeOfferList, 16 bytes: a count at 4,
	// the first and last items at 8 and 0xc, an item's next at its 0x10):
	// theirs and ours.
	static constexpr uint32_t their_offers_at = 0xf80, our_offers_at = 0x1180, offer_list_size = 0x10;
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
// the players' power [guess] and the other's mood; the meetings so far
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
// civilization, the players' power [guess] and the other's mood; the
// meetings so far pick the line in its group. Outside a network game the
// debugging flag [guess] adds the section's name.
constexpr uint32_t words_depth = 0x118;
void diplomacy_form_print_section(rc::Cpu& c, DiplomacyForm self);

// The leader's art set by the AI's mood (0x0051b4f0): 50 less three times
// its attitude toward the player, within 20 and 80, then by what it makes
// of the offers on the table (20 more for those it accepts, none, 10 or 20
// less by how far it is from that), within 0 and 100.
void diplomacy_form_ai_mood(rc::Cpu& c, DiplomacyForm self);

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

// The player asks for peace (0x00516e80): the AI's peace as it offers it
// (its words 0x18, the screen showing its proposal unless trading), else
// its terms for peace (0x15, as a proposal to accept or refuse), each with
// what can be traded and the player's choices anew and the leader's mood
// up; or its refusal (0x19), after which the player cannot ask again
// [guess], with the mood down.
void diplomacy_form_ask_peace(rc::Cpu& c, DiplomacyForm self);

// The deal on the table made (0x005171f0): `counted`, each side's count of
// trades with the other raised; the two sides' offers applied to both
// players (in a network game sent, as copies of at most 0x264 items a
// side); with peace among the other's offers, peace between the alliances
// (player_make_alliance_peace); the offers deleted and, unless peace was
// offered, the two's deals in progress ended; then what can be traded
// anew, for an AI the player's choices and the leader's mood up, and the
// message log refreshed.
void diplomacy_form_accept_deal(rc::Cpu& c, DiplomacyForm self, bool counted);

// The player's proposal put to the AI (0x00517610), a demand (`how` 0), a
// trade (1) or a gift (2), by its answer to the deal (slot 0x94). Accepted:
// a gift's value counted in its relations; its words (0x22 to a demand,
// 0x23 to a gift, else the answer) and the deal made, counted for a trade.
// A demand refused that it yields to (player_would_yield_to_demand) is
// accepted so, with its relations' count of that; one it does not yield to
// counts there too and gets 0x29; anything else refused gets the answer
// as its words, about the third player the answer names. A refusal turns
// the leader's mood down.
void diplomacy_form_propose_deal(rc::Cpu& c, DiplomacyForm self, int32_t how);

// The foreign advisor's word on trade with the other party (0x00517ee0),
// into the advisors' words: none at war; DIPLOADVICETRADE_OUREMBARGO or
// _THEIREMBARGO where one has an embargo against the other; none with a
// trade route to it; else _LAND or _WATER by whether the capitals share a
// landmass.
void diplomacy_form_advise_trade(rc::Cpu& c, DiplomacyForm self);

// Whether its capital and q's are on one landmass (0x00501390); not
// without both.
bool player_capitals_share_landmass(rc::Cpu& c, Player p, int32_t q);

// A network game's message of peace between two players' alliances
// (0x00476040, kind 0x72), on the network object.
void mp_send_alliance_peace(rc::Cpu& c, uint32_t self, int32_t from, int32_t to);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_ask_peace, diplomacy_form_ask_peace);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_accept_deal, diplomacy_form_accept_deal);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_propose_deal, diplomacy_form_propose_deal);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_advise_trade, diplomacy_form_advise_trade);
CIV3_NATIVE(thiscall, civ3::ui::player_capitals_share_landmass, player_capitals_share_landmass);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_alliance_peace, mp_send_alliance_peace);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_set_their_message, diplomacy_form_set_their_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_close, diplomacy_form_close);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_reset_our_message_choices, diplomacy_form_reset_our_message_choices);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_draw_tradeable_items, diplomacy_form_draw_tradeable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_assemble_tradable_items, diplomacy_form_assemble_tradable_items);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_do_diplomacy, diplomacy_form_do_diplomacy);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_ai_message, diplomacy_form_print_ai_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_print_message, diplomacy_form_print_message);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_ai_mood, diplomacy_form_ai_mood);
