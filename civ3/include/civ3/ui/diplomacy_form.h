// The diplomacy screen (C3X's DiploForm): the form, the global
// diplomacy_form, on which a player meets another's leader, reads their
// words and trades with them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/player.h"
#include "civ3/by_value.h"
#include "civ3/host_pointers.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/text_field.h"
#include "civ3/classes.h"
#include "civ3/text.h"

namespace civ3 {

// An item of one of the screen's lists of what can be traded (C3X's
// TradableItem).
struct TradableItem {
	int8_t* label;               // 0x00, its name, where the list has one
	uint8_t ours;                      // 0x04, the player has it to trade
	uint8_t ours_tradable;             // 0x05, and can trade it
	uint8_t theirs;                    // 0x06, the same of the other party
	uint8_t theirs_tradable;           // 0x07
	uint32_t offered;                  // 0x08, the sides that have it on the table: 1 they, 2 we
	CIV3_FIELDS(label, ours, ours_tradable, theirs, theirs_tradable, offered)

	// The original uses -1 to request the item's generated name. A null
	// label independently selects the first string in the text buffer.
	static int8_t* generated_name() {
		static int8_t marker;
		return pointer_from_host<int8_t>(&marker);
	}

	// The original passes the four adjacent availability bytes as a dword
	// to DiplomacyForm::print_tradable_item_name.
	uint32_t availability() const {
		return uint32_t{ours} | (uint32_t{ours_tradable} << 8) |
		       (uint32_t{theirs} << 16) | (uint32_t{theirs_tradable} << 24);
	}
};

namespace ui {
// The screen's own copy of the TripleList's class, the player's choices, and
// of its node's (message_list_vtable, message_node_vtable).
struct MessageNode : TripleNode {
	Vtable class_vtable() const override;
	void delete_with(uint32_t flags) override;
};
struct MessageList : TripleList {
	Vtable class_vtable() const override;
};
} // namespace ui

// The screen, as far as its hand-written methods read it.
struct DiplomacyForm : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	// The deleting destructors of the form (0x00504670, slot 0x0) and, as
	// delete_owned, of its surface's part (0x0051c990, the form's 0x274).
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	void input_key(uint32_t, uint32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	uint32_t open(uint32_t) override;
	void paint() override;
	void reset() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	virtual void leave(uint8_t);

	// The paths its pictures and words were read from last (Path), which a
	// load reads again only where the scenario resolves them otherwise.
	FixedString<0x104> paths[9];       // 0x0574
	int32_t other;                     // 0x0e98, the other party, a player
	int32_t messages_said;             // 0x0e9c, the other's messages so far, which pick its line among a group's
	// Set as the screen draws itself whole, and as a part is drawn again:
	// by a move of the mouse the player's choices, their list, ours, the
	// table and the expressions, and the advisor's words at each step of
	// their fade. The idle (DiplomacyForm::show_drawn) puts those on the
	// screen and clears them.
	uint8_t drawn;                     // 0x0ea0
	uint8_t drawn_choices;             // 0x0ea1
	uint8_t drawn_theirs;              // 0x0ea2
	uint8_t drawn_ours;                // 0x0ea3
	uint8_t drawn_table;               // 0x0ea4
	uint8_t drawn_advice;              // 0x0ea5
	uint8_t drawn_expressions;         // 0x0ea6
	uint8_t is_open;                   // 0x0ea7, while the screen is open (the global diplomacy_form_is_open)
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
	int32_t advice_stays;              // 0x0ef4, 1 from the AI's answer (DiplomacyForm::ai_answer), else 0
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
	TripleList their_offers[32]; // 0x0f80
	TripleList our_offers[32];  // 0x1180
	ui::MessageList our_choices; // 0x1380, what the player can say: a message, its argument and the lines it takes
	// The other party's words: the message, its argument and the lines it
	// takes.
	int32_t their_message;             // 0x1390
	int32_t their_message_arg;         // 0x1394
	int32_t their_message_lines;       // 0x1398
	TradableItem* categories;    // 0x139c, the categories' names, 11
	// Each category's items (C3X's tradable_diplo_agreements to
	// tradable_units); the cities' and the units' are 0x200 and 0x2000 by
	// id, each with -1 for its label from the start-up.
	TradableItem* items[11];     // 0x13a0
	int8_t* moods[5];            // 0x13cc, the names of the AI's moods (C3X's attitudes)
	RegionMap boxes;            // 0x13e0, its 16 boxes that the mouse is told in (Box)
	// Its pictures (C3X's names): the screen's by what it shows, the lists'
	// arrows and the categories' icons.
	Sprite talk_art;            // 0x1440, talk_offer_img
	Sprite proposal_art;        // 0x146c, consider_img
	Sprite trade_art;           // 0x1498, counter_img
	Sprite up_arrow;            // 0x14c4
	Sprite down_arrow;          // 0x14f0
	Sprite person_art;          // 0x151c, MPcounter_img
	Sprite expanded_icons[11];  // 0x1548, large_icons
	Sprite icons[11];           // 0x172c, small_icons
	Sprite advice_box;          // 0x1910, diplowinbox_img
	Surface leader_surface;     // 0x193c, which the leader's art is drawn into
	LeaderArt leader;           // 0x1bf4, the other party's animated head
	// A network game's expressions [guess: of the player's leader head]: the
	// one chosen and the one under the mouse (-1 for none), of happy (0),
	// neutral and angry.
	int32_t expression;                // 0x2068
	int32_t hovered_expression;        // 0x206c
	TextField chat;             // 0x2070, the network chat
	// Its deleting thunk enters through the fixed form surface base.
	static DiplomacyForm* from_surface(Surface* surface) { return static_cast<DiplomacyForm*>(Form::from_surface(surface)); }

	CIV3_FIELDS(paths, other, messages_said, drawn, drawn_choices, drawn_theirs, drawn_ours, drawn_table,
	            drawn_advice, drawn_expressions, is_open, meeting, outcome, hovered_choice, hovered_ours, hovered_theirs,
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
	// The text field of a network game's chat [guess] (0x2070).
	// The player's choices of what to say (0x1380, a list of items of a
	// message, its argument and the lines it takes).
	// The vtable's slots: its drawing (0x58), and its last, which leaves the
	// window (0x170, DiplomacyForm::leave: with 1 the leader's art stays).
	static constexpr uint32_t draw_slot = 0x58, leave_slot = 0x170;

	// (0x0051c550, DiplomacyForm::set_expression) The other party's leader's
	// mood by a received expression: 10 for 2, 50 for 1, else 90.
	void set_expression(int32_t expression);
	// The diplomacy screen's table in a network game (civ3/ui/diplomacy_network.cpp),
	// as the received offers change it. An offer is of a category, a sub (an
	// item's index in the category's items, `items`) and an amount.
	// (0x0051b730, DiplomacyForm::offer_mutual) A mutual offer (a treaty, an
	// alliance, an embargo) put on both sides of the table, unless either side
	// has it: its item offered by both and counted out of both; for a treaty,
	// what can be traded assembled anew.
	void offer_mutual(int32_t category, int32_t sub, int32_t amount, TradableItem* items);
	// (0x0051b820, DiplomacyForm::offer_one) An offer put on the side of `from`'s
	// party, ours for the screen player, unless it has it already.
	void offer_one(int32_t category, int32_t sub, int32_t amount, TradableItem* items, int32_t from);
	// (0x0051b930, DiplomacyForm::withdraw_mutual) A mutual offer taken off: its
	// item no longer offered and counted back on both sides; peace (category 0,
	// sub 0) ends the two parties' deals instead (mp_send_end_deals); else the
	// other side's offers like it and the offer itself, on `from`'s side,
	// deleted.
	void withdraw_mutual(int32_t category, int32_t sub, int32_t amount, TradableItem* items, TripleNode* offer, int32_t from);
	// (0x0051bb60, DiplomacyForm::receive_put) A received offer of `from` put on
	// the table, then the screen drawn.
	void receive_put(int32_t from, int32_t category, int32_t sub, int32_t amount);
	// (0x0051bc80, DiplomacyForm::receive_clear) The side of `from`'s party
	// cleared: the other side's offers that it has too deleted and counted back,
	// its own deleted, its first row reset; then what can be traded assembled,
	// the choices of what to say reset and the screen drawn.
	void receive_clear(int32_t from);
	// (0x0051c060, DiplomacyForm::receive_withdraw) The offer at `index` of the
	// side of `from`'s party taken off, where its item is offered: a mutual one
	// on both sides, else its item's mark of that side cleared and counted back.
	void receive_withdraw(int32_t from, int32_t category, int32_t sub, int32_t amount, int32_t index);
	// (0x0051c300, DiplomacyForm::send_deal) The table sent as the deal
	// (mp_send_deal, each side's offers in arrays of the frame) and the other's
	// machine told to clear it (mp_send_clear_deal).
	void send_deal();
	// (0x0051c6b0, DiplomacyForm::clear_deal) The table cleared: the AI's
	// proposal over, both sides' offers deleted; a meeting ended, its deals with
	// it (sent to the others in a network game); the first rows reset, what can
	// be traded assembled and the screen marked drawn.
	void clear_deal();

	// A click on the screen (0x00507600, its slot 0x74; C3X's
	// DiploForm_handle_left_click), at (x, y) of its 1024 by 768:
	// - on one of the player's choices of what to say, with an AI: what the
	//   choice does (the AI's answer and proposals, the deal made, war, the
	//   screen left), with the popups that ask before a war;
	// - on a row of a side's list of what can be traded, while a deal is being
	//   made: a category opened or shut, or an item put on the table (gold
	//   after the popup that asks how much; a treaty, an alliance or an
	//   embargo on both sides);
	// - on one of the screen's 16 boxes: the table cleared, the new deal or
	//   the deals in force shown, the lists and the table scrolled, an offer
	//   taken off the table, a deal in force ended to be made anew, the
	//   advisor asked, and in a game of several people the deal accepted and
	//   the screen left.
	// Then, in a network game with a person, a click on the three radio
	// buttons sends the expression chosen [guess]; and the screen is painted.
	void left_click(int32_t x, int32_t y);
	// The screen's window run (0x0050d810): its slot 0x110 with `flags`, 0
	// and `a`; its result.
	uint32_t run_form(uint32_t flags, Window* other);
	// Whether the other party is played by a person (0x0051cad0).
	bool other_is_person();

	// The player asks for peace (0x00516e80): the AI's peace as it offers it
	// (its words 0x18, the screen showing its proposal unless trading), else
	// its terms for peace (0x15, as a proposal to accept or refuse), each with
	// what can be traded and the player's choices anew and the leader's mood
	// up; or its refusal (0x19), after which the player cannot ask again
	// [guess], with the mood down.
	void ask_peace();
	// The deal on the table made (0x005171f0): `counted`, each side's count of
	// trades with the other raised; the two sides' offers applied to both
	// players (in a network game sent, as copies of at most 0x264 items a
	// side); with peace among the other's offers, peace between the alliances
	// (player_make_alliance_peace); the offers deleted and, unless peace was
	// offered, the two's deals in progress ended; then what can be traded
	// anew, for an AI the player's choices and the leader's mood up, and the
	// message log refreshed.
	void accept_deal(bool counted);
	// The player's proposal put to the AI (0x00517610), a demand (`how` 0), a
	// trade (1) or a gift (2), by its answer to the deal (slot 0x94). Accepted:
	// a gift's value counted in its relations; its words (0x22 to a demand,
	// 0x23 to a gift, else the answer) and the deal made, counted for a trade.
	// A demand refused that it yields to (player_would_yield_to_demand) is
	// accepted so, with its relations' count of that; one it does not yield to
	// counts there too and gets 0x29; anything else refused gets the answer
	// as its words, about the third player the answer names. A refusal turns
	// the leader's mood down.
	void propose_deal(int32_t how);
	// The foreign advisor's word on trade with the other party (0x00517ee0),
	// into the advisors' words: none at war; DIPLOADVICETRADE_OUREMBARGO or
	// _THEIREMBARGO where one has an embargo against the other; none with a
	// trade route to it; else _LAND or _WATER by whether the capitals share a
	// landmass.
	void advise_trade();

	// An item's name in the screen's lists (0x0050e4a0), added to `out`: the
	// label its list gives, if any, else by its kind a resource's, a tech's, a
	// city's or a unit's (its own, else its type's, with its nation's in
	// brackets); none for others or for a city or a unit the lists lack. The
	// last two of the item's words go unread.
	void print_tradable_item_name(char* out, int32_t kind, int32_t id, const char* label, uint32_t, uint32_t);
	// An item of a deal as text (0x0050e6a0), added to `out`: "Alliance",
	// "Embargo" or "Contact" and the third player's civilization, an amount of
	// gold (with the item's name in brackets unless it is the item 1), or else
	// the item's name in the screen's lists.
	void deal_item_text(char* out, int32_t kind, int32_t id, int32_t amount);
	// The foreign advisor's box (0x005182f0): its picture, the advisor's words in
	// their shade of grey, and "More" in red at its right.
	void draw_advice();
	// The other party's words (0x005184f0): its civilization's formal name with
	// its mood toward the player in brackets (and, with the debug bits' 4
	// outside a network game, its attitude), in its colour, or grey once a
	// trade has ended; then what it says.
	void draw_their_message();
	// The player's choices of what to say (0x005187a0), their last line on the
	// ninth row: grey once a trade has ended; the one under the mouse, or else
	// the last where it takes one line, blue, or red where it ends the talk or
	// brings war; the others black.
	void draw_our_choices();
	// The table (0x00519500). While the two trade: with a person the buttons'
	// words and who has accepted; the tabs; the offers of both sides from their
	// first rows shown, the one under the mouse blue (a treaty's on both
	// sides), with their arrows; how long the deal lasts where an offer lasts;
	// and the two sides' heads ("We Offer"). While it shows the deals in force:
	// the tabs, each deal's items of both sides side by side, greyer the fewer
	// turns they are bound for, with those turns in brackets, the deal under
	// the mouse blue once it can be ended; the arrows and the heads.
	void draw_table();
	// A network game's expressions (0x0051c3e0): the three radio buttons, the
	// one under the mouse and the one chosen marked, and with `labels` their
	// names and the title.
	void draw_expressions(bool labels);
	// The mouse moved (0x0050c190, the vtable's slot 0x6c): what it is over
	// found anew (a choice, a row of each list, a row of the table, an
	// expression), the Civilopedia's cursor set over an item that has an entry
	// where the preferences ask for it, the force feedback's effects played, and
	// the parts whose row changed drawn again (the whole screen in a network
	// game).
	void move(int32_t x, int32_t y);

	// A poll (0x0051b5e0, slot 0x118): the network's; a network game one of
	// whose two players has left the game closes the screen; then the
	// advisor's words, which fade out a step each 50 ms once they have stood
	// their time, and at the last step are said anew, with the screen's sound
	// and its paint. 1.
	int32_t poll();
	// The window opened (0x00505bb0, slot 0x4): the menu bar dismissed, the
	// map's music faded, and for another party than the barbarians its
	// culture group's tune started: the early or the late one by the player's
	// era, of war or of peace.
	void open_form(uint32_t how);
	// Whether the player leaves a meeting, or with war declared, on `other`
	// (0x0050dbc0): a popup says that it cannot where a treaty binds the two
	// [guess: an alliance], else asks.
	bool confirm_war(int32_t other);
	// The player whom `me` talks to, as a popup asks (0x0050df80, for the
	// player's own command): of the others in the game that it has met, each
	// with its formal name and whether the two are at war; the one chosen, or
	// -1 where there is none to choose.
	int32_t choose_player(int32_t me);
	// The chat's line sent (0x0051c590), unless it is empty: the field
	// emptied, and the line as a network message to the player's own slot and
	// to the other's.
	void send_chat();
	// A key (0x005072f0, slot 0x8c). Escape and Return close the screen, a
	// meeting or a declared war only once the player confirms it; with a person
	// in a network game Escape ends the audience for both and Return sends the
	// chat's line, as the character 0x60 does anywhere in a network game, and
	// with those keys the characters h, a and n send an expression of the
	// player's instead [guess]. 1.
	int32_t on_key(int32_t character, int32_t key);
	// A right click (0x0050b830, slot 0x80), then the screen's paint. While the
	// two trade, on a row of the lists of what can be traded (ours alone with
	// a person): the Civilopedia at the treaties' concept for the first three
	// categories and their items, at the resources' concepts for theirs, at a
	// resource's or a technology's page for its item. On an offer of gold on
	// the table: a popup asks its amount anew; none takes the offer off the
	// table, one beyond the side's treasury (of a lump sum [guess]) is
	// refused, another replaces it, and the player's choices are made anew.
	void right_click(int32_t x, int32_t y);
	// A key's press or release (0x00507290, slot 0x148): Tab's, the voice
	// chat's key, starts the player's transmission to the other and ends it;
	// then the window's.
	void route_key(int32_t key, uint32_t down);
	// Its pictures and names read (0x00504da0), as a game starts: each picture
	// that the scenario resolves to another path than the one read last (the
	// screen's three, the two arrows, a network game's, the categories' icons
	// and the advisor's box) into its sprites; then from Text\diplomacy.txt
	// the names of the AI's moods, of the categories and of the treaties',
	// alliances', embargoes', maps', contacts' and gold's items, in lists made
	// anew, until a section is missing.
	void load_art();
	// The screen set as at its start (0x00505670, which its constructor, the
	// tables' load and a save's load call): no other party, meeting (1), every
	// flag, hover and first row cleared, the offers and the player's choices
	// deleted, the other's words none; the categories tradable on both sides,
	// the lists' items on neither, as many as each kind's table holds.
	void reset_form();
	// The meeting ended (0x00517150): no longer meeting, and the deals between
	// the two that it left ended on both sides, or in a network game sent to
	// end.
	void end_meeting();
	// The screen's idle (0x0051b4e0, which the window's run takes): the
	// global form's parts drawn since it last ran put on the screen
	// (0x0051b270). Where the window is shown, the leader's art first drawn
	// anew into its surface and that copied onto the form's; then the
	// messages pumped. The whole window where it was drawn whole, else each
	// part drawn again (the player's choices, taller in a trade, their list,
	// ours, both shorter by the chat in a network game with a person, the
	// table, the advisor's words and the expressions, whose height is the
	// radio buttons') and always the leader's. The flags cleared; 1.
	int32_t show_drawn();

	// The diplomacy form's art and tables (0x00505550).
	void load_tables();

	// The diplomacy screen (0x005049d0): its window over the whole screen, a
	// child of the main screen; its 16 boxes [guess]; the leader's surface of
	// 200 by 240; the chat field made, empty, of 0x104 characters, focused, in
	// colours by jgl's pixels and a font of size 16, with a padding of 4; its
	// tables of what can be traded of the cities and the units made anew.
	void init();

	// The constructor (0x00504450), of the global diplomacy_form alone: the
	// form, its members, then its own vtables; no categories or items yet
	// and no path read, then the reset.
	DiplomacyForm();
	// The destructor: the vtables, the tradable items' lists freed, its
	// members from the last, and the form's.
	~DiplomacyForm() override;
	// The other party's words (0x005161c0, C3X's
	// DiploForm_set_their_message) in the text buffer, in the screen's font of
	// size 0xe: the AI's line for a message below 0x35, the others' for the
	// rest; it returns the lines they take at `width`.
	int32_t set_their_message(int32_t message, int32_t arg, int32_t width);
	// The screen closed (0x0050d830, C3X's DiploForm_close): the
	// two parties' deals in progress ended (sent in a network game), the war
	// the player declared declared, or, where the other took offence, its
	// count of that raised and its roll to declare war made; in a network
	// game with a person on the other side, the chat field emptied; unless
	// its mode is 2, the offers of both sides deleted; then the window closed
	// and the message log refreshed.
	void close_form();
	// The player's choices of what to say anew (0x00516260,
	// C3X's DiploForm_reset_our_message_choices), each with the lines its text
	// takes at the width of 0x1a8, by the screen's mode (0xed8): meeting (1),
	// trading (2), the other's proposal (3) or its demand (4). Then, unless
	// the other is a person: in a trade of two filled sides that the screen
	// has not yet asked about, the AI's answer; otherwise the foreign
	// advisor's word, the screen's sound (0x13) and the time it opened; and
	// the AI's mood.
	void reset_our_message_choices();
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
	void draw_tradeable_items(int32_t whose);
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
	void assemble_tradable_items();
	// The AI's words (0x00510730): for each of its 53 messages,
	// the names (the two players', a third's), offers, unit or city the words
	// take as parameters, and the section of Text\diplomacy.txt that has
	// them. The section's head groups its lines by the other's civilization,
	// the players' power [guess] and the other's mood; its messages so far
	// pick the line in its group, which becomes temp_str (and the section's
	// name after it, with a debugging flag [guess] outside a network game).
	void print_ai_message(int32_t message, int32_t arg);
	// The player's words (0x005157e0), the messages from 0x35: the name of the
	// other's leader, the offers of a side or a city where the words take one
	// as their parameter, and their section of Text\diplomacy.txt, read as the
	// AI's are.
	void print_message(int32_t message, int32_t arg);
	// The offers of `list` as the text parameter `index` (0x0050ea80): up to
	// six items' texts (deal_item_text), without peace's (kind 0, item 0) where
	// `skip_peace`, joined by commas and the label "and": "a and b", "a, b, and
	// c". The text is built in the frame's 0x100 bytes below the entry esp.
	void param_offers(uint32_t index, TripleList* list, uint8_t skip_peace);
	// The other party's words or the player's by the message (0x005161a0):
	// the AI's below 0x35, the player's from it.
	void print_any_message(int32_t message, int32_t arg);
	void print_section(const FixedString<0x100>& section);
	// The leader's art set by the AI's mood (0x0051b4f0): 50 less three times
	// its attitude toward the player, within 20 and 80, then by what it makes
	// of the offers on the table (20 more for those it accepts, none, 10 or 20
	// less by how far it is from that), within 0 and 100.
	void ai_mood();
	// The foreign advisor's word on the trade (0x00517b70): emptied, then the
	// AI's answer to the offers on the table said from the script's section of
	// that answer (accepted, or rejected weakly, neutrally or strongly), or
	// for any other answer the total rejection's lines with script_line_skip.
	// The words then stay their longer time, from now.
	void ai_answer();
	// The screen opened with a player (0x00505f40, C3X's
	// DiploForm_do_diplomacy): a war the player starts confirmed first (and
	// refused while a pending deal of a network game is busy), an AI's
	// audience asked for (and refused when it won't meet), the offers copied
	// in, the leader's art loaded and the message set; for message -1 a third
	// civ the AI talks of chosen by a random draw among those it knows. Then
	// the window runs until it closes, its outcome becomes the result, and in
	// a network game the relation sent.
	void do_diplomacy(int32_t message, int32_t arg, int32_t civ, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList* our_offers, TripleList* their_offers);
};

namespace ui {

// The words of a section of Text\diplomacy.txt in temp_str, for the two
// functions above, whose frames have the section's name 0x100 below their
// entry esp and the line's parse position under it (their calls go below
// words_depth). The section's head groups its lines by the other's
// civilization, the players' power [guess] and the other's mood; its
// messages so far pick the line in its group. Outside a network game the
// debugging flag [guess] adds the section's name.
constexpr uint32_t words_depth = 0x118;

// The next line of `text` that fits in `width` (0x0050ea50), or none for no
// text: the surface's wrapping from the text's start, with the width's own
// argument slot for the wrapping to write its line's width back to.
const char* surface_wrap_line(Surface* surface, const char* text, int32_t width);

} // namespace ui
} // namespace civ3

