// The foreign advisor's screen (F4): the leaders the player compares, the
// lines of their relations or trade between them, and a panel by its tab.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::ui {

// The screen, by its offsets.
struct ForeignScreen {
	static constexpr uint32_t mode = 0x5d4, compared = 0x5d8, flags = 0x5f8,
	    // Its panels' texts, of 0x104 bytes each.
	    text_title = 0x1770, text_tab_relations = 0x1464, text_tab_trade = 0x1568, text_tab_deals = 0x166c,
	    text_trading = 0x1874, text_route = 0x1978, text_embargo = 0x1a7c, text_triangle = 0xe4c, text_triangle_right = 0x1b80,
	    text_war = 0x1c84, text_peace = 0x1d88, text_pact = 0x1e8c, text_passage = 0x1f90, text_alliance = 0x125c,
	    text_of = 0x27b0, text_all = 0x28b4, text_none = 0x29b8, text_deals_choose = 0x2fd0, text_deals_none = 0x30d4, text_mpp = 0x31d8,
	    highlight = 0x35f4, highlight_hover = 0x35f8,
	    // The leaders' centres, and how many lines lie between each two.
	    leader_xs = 0x3614, leader_ys = 0x3634, line_counts = 0x3654, said = 0x3754,
	    hover_leader = 0x37d8, shown_leader = 0x37dc, hover_tab = 0x37e0, shown_tab = 0x37e4, cursor_set = 0x37e8,
	    deals_scroll = 0x37ec, in_diplomacy = 0x37f0, spoken = 0x37f1, hover_all = 0x37f9, hover_none = 0x37fa,
	    was_all = 0x37fb, was_none = 0x37fc, sounded = 0x37fd, tab_boxes = 0x3800, leader_boxes = 0x3830,
	    box_all = 0x38c0, box_none = 0x38d0, more_civs_button = 0x38f0, close_button = 0x3fc4,
	    // The check boxes (each its legend's): six of relations, three of trade.
	    box_war = 0x4698, box_peace = 0x4d2c, box_pact = 0x53c0, box_passage = 0x5a54, box_alliance = 0x60e8, box_mpp = 0x677c,
	    box_trading = 0x6e10, box_route = 0x74a4, box_embargo = 0x7b38, scroll_bar = 0x81cc, deals_of = 0x958c,
	    // A player's own fields it reads by their place.
	    player_treaties = 0xf30, player_alliances = 0xfb0, player_embargoes = 0x1030, player_color = 0x10f8, player_deals = 0x1624;
};

// Whether the screen may tell of the two: the debug bits' 4 outside a network
// game, one of them the player, or both met with an embassy or spy with one.
bool foreign_advisor_knows_pair(rc::Cpu& c, uint32_t self, int32_t a, int32_t b);
// The same of three.
bool foreign_advisor_knows_triple(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d);
// The lines that a triangle of three places crosses, counted so that the next
// lines between those places go aside.
void foreign_advisor_count_crossing(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d);
// A line between two places.
void foreign_advisor_draw_line(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, uint32_t color);
// A dashed triangle: an alliance or embargo of two against a third.
void foreign_advisor_draw_triangle(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d, uint32_t color);
// The lines of the relations tab.
void foreign_advisor_draw_relations(rc::Cpu& c, uint32_t self);
// The lines of the trade tab.
void foreign_advisor_draw_trade(rc::Cpu& c, uint32_t self);
// The leaders' pictures, by mood, and their highlights.
void foreign_advisor_draw_leaders(rc::Cpu& c, uint32_t self);
// The relations tab's legends and check boxes.
void foreign_advisor_draw_relations_panel(rc::Cpu& c, uint32_t self);
// The trade tab's.
void foreign_advisor_draw_trade_panel(rc::Cpu& c, uint32_t self);
// The deals tab: both sides' items of the place chosen, with their turns left.
void foreign_advisor_draw_deals_panel(rc::Cpu& c, uint32_t self);
// The title.
void foreign_advisor_draw_title(rc::Cpu& c, uint32_t self);
// The leaders' names.
void foreign_advisor_draw_names(rc::Cpu& c, uint32_t self);
// The check-all and check-none words.
void foreign_advisor_draw_buttons(rc::Cpu& c, uint32_t self);
// The screen drawn (slot 0x58).
void foreign_advisor_draw(rc::Cpu& c, uint32_t self);
// A poll (slot 0x118): redrawn where a check box changed.
int32_t foreign_advisor_poll(rc::Cpu& c, uint32_t self);
// Whether it may close (slot 0x178): its art released, outside diplomacy.
bool foreign_advisor_can_close(rc::Cpu& c, uint32_t self);
// Which advisor it is (slot 0x170).
int32_t foreign_advisor_kind(rc::Cpu& c, uint32_t self);
// Whether it left for the diplomacy screen (slot 0x174).
bool foreign_advisor_in_diplomacy(rc::Cpu& c, uint32_t self);
// The deals' scroll bar moved (slot 0xe8).
void foreign_advisor_scrolled(rc::Cpu& c, uint32_t self, int32_t unused, int32_t position);
// Its state as it is made (slot 0x184).
void foreign_advisor_reset(rc::Cpu& c, uint32_t self);
// Opens the close button and, if the screen player has met more than seven
// active non-barbarian players, opens the "more civs" button (0x0052fb40).
void foreign_advisor_arrange(rc::Cpu& c, uint32_t self);
// The pointer moved (slot 0x6c); a leader newly under it gets a word.
void foreign_advisor_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// The left button (slot 0x74): a tab, a leader or the check-all words.
void foreign_advisor_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// A control's press (slot 0xd4): MORE_CIVS's menu of those not listed.
void foreign_advisor_on_button(rc::Cpu& c, uint32_t self, int32_t id);
// A double click (slot 0x98): diplomacy with the leader.
void foreign_advisor_on_double(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// The right button (slot 0x80): the Civilopedia, or with shift the menu.
void foreign_advisor_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// The screen's next word's kind on a leader (0x00535680): its count of
// words said (0x3754) turned to the next of 0, 1 and 2.
int32_t foreign_advisor_next_word_kind(rc::Cpu& c, uint32_t self);
// The first of its eight leaders spoken to (0x005356b0), or 0 for none.
int32_t foreign_advisor_first_spoken(rc::Cpu& c, uint32_t self);
// The foreign advisor's word on the leader `which` of those it compares
// (0x00534cf0), or with -1 on one that rand picks of those the player has
// met past the first, of a kind rand picks; the advisor's text then made
// in its word (advisor_say_key), the time it spoke (0x5ac) kept and the
// screen refreshed. Of kind 0 the leader's mood toward the player
// (FA_HAPPINESS_1, or _2 for the two worst moods), with a label's line
// of it. On the relations tab, kind 1 the strongest attack of their units
// that the player has seen or knows of through an embassy or spy, kept by
// player at 0x3758 (FA_BEST_UNIT, else FA_NO_KNOWLEDGE), and kind 2 the
// two cultures compared (FA_CULTURAL). On the trade tab, with a trade
// route between them, kind 1 a resource they could sell the player
// (FA_IMPORT_GOOD, else FA_NO_SURPLUS) and kind 2 one the player could
// sell them (FA_EXPORT_GOOD, else FA_WE_NO_SURPLUS); without one,
// FA_NO_CAN_TRADE. Whether a leader was there to speak of.
bool foreign_advice_text(rc::Cpu& c, uint32_t self, int32_t which, int32_t kind);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_knows_pair, foreign_advisor_knows_pair);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_knows_triple, foreign_advisor_knows_triple);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_count_crossing, foreign_advisor_count_crossing);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_line, foreign_advisor_draw_line);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_triangle, foreign_advisor_draw_triangle);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_relations, foreign_advisor_draw_relations);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_trade, foreign_advisor_draw_trade);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_leaders, foreign_advisor_draw_leaders);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_relations_panel, foreign_advisor_draw_relations_panel);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_trade_panel, foreign_advisor_draw_trade_panel);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_deals_panel, foreign_advisor_draw_deals_panel);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_title, foreign_advisor_draw_title);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_names, foreign_advisor_draw_names);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw_buttons, foreign_advisor_draw_buttons);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_draw, foreign_advisor_draw);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_poll, foreign_advisor_poll);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_can_close, foreign_advisor_can_close);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_kind, foreign_advisor_kind);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_in_diplomacy, foreign_advisor_in_diplomacy);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_scrolled, foreign_advisor_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_reset, foreign_advisor_reset);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_arrange, foreign_advisor_arrange);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_on_move, foreign_advisor_on_move);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_on_left, foreign_advisor_on_left);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_on_button, foreign_advisor_on_button);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_on_double, foreign_advisor_on_double);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_on_right, foreign_advisor_on_right);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_next_word_kind, foreign_advisor_next_word_kind);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_first_spoken, foreign_advisor_first_spoken);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advice_text, foreign_advice_text);
