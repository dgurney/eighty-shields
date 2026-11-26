// The foreign advisor's screen (F4): the leaders the player compares, the
// lines of their relations or trade between them, and a panel by its tab.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The FAXX record's object at the screen's 0x5b8, which advisors.cpp's
// set-up of the screen reads by the screen's offsets (in brackets).
struct ForeignRecordLayout {
	civ3::embed<civ3::DataIO> io;      // 0x00 [0x5b8], "FAXX"
	int32_t mode;                      // 0x1c [0x5d4], which group of check boxes shows: 0 or 1; 0 when made
	int32_t compared[8];               // 0x20 [0x5d8], the players it compares, -1 for none
	uint8_t compared_flags[8];         // 0x40 [0x5f8], a flag of each (the other is the screen's 0x37f1); the first 1 when made
	uint8_t mode_0_boxes[6];           // 0x48 [0x600], the first group's check boxes: the first two set when made
	uint8_t mode_1_boxes[3];           // 0x4e [0x606], the second's
	uint8_t pad0[0x54 - 0x51];
	// The screen player, then for each of the players 1 to 7 the last player
	// from it on who is in the game, played by a person and not the screen
	// player, as made.
	int32_t people[8];                 // 0x54 [0x60c]
};
static_assert(offsetof(ForeignRecordLayout, mode) == 0x1c);
static_assert(offsetof(ForeignRecordLayout, compared) == 0x20);
static_assert(offsetof(ForeignRecordLayout, compared_flags) == 0x40);
static_assert(offsetof(ForeignRecordLayout, mode_0_boxes) == 0x48);
static_assert(offsetof(ForeignRecordLayout, mode_1_boxes) == 0x4e);
static_assert(offsetof(ForeignRecordLayout, people) == 0x54);
static_assert(sizeof(ForeignRecordLayout) == 0x74);

struct ForeignRecord : civ3::View<ForeignRecord, ForeignRecordLayout> {
	using View::View;
	CIV3_FIELDS(io, mode, compared, compared_flags, mode_0_boxes, mode_1_boxes, people)
};

} // namespace civ3

namespace civ3::ui {

struct ForeignAdvisor;
ForeignAdvisor foreign_advisor_delete(rc::Cpu& c, ForeignAdvisor self, uint32_t flags);
ForeignAdvisor foreign_advisor_base_delete(rc::Cpu& c, Surface surface, uint32_t flags);
ForeignAdvisor foreign_advisor_dataio_delete(rc::Cpu& c, DataIO record, uint32_t flags);
uint32_t window_scroll_tracked(rc::Cpu& c, Window self, uint32_t bar, uint32_t position);

// The F4 screen, with its serialized choices and the fields owned by its
// drawing, input and show paths.
struct ForeignAdvisorLayout {
	static constexpr bool partial = true;
	embed<Form> form;
	uint8_t before_record[0x44];
	embed<ForeignRecord> record;
	char labels[46][0x104];
	uint8_t first_input;
	uint8_t before_fonts[0x35e8 - 0x34e5];
	gaddr<DrawingFont> fonts[3];
	gaddr<Sprite> highlight;
	gaddr<Sprite> highlight_hover;
	uint32_t relation_colors[6];
	int32_t leader_xs[8];
	int32_t leader_ys[8];
	int32_t line_counts[64];
	int32_t said;
	int32_t best_unit[32];
	int32_t hover_leader;
	int32_t shown_leader;
	int32_t hover_tab;
	int32_t shown_tab;
	uint8_t cursor_set;
	uint8_t before_deals_scroll[0x3];
	int32_t deals_scroll;
	uint8_t in_diplomacy;
	uint8_t spoken[8];
	uint8_t hover_all;
	uint8_t hover_none;
	uint8_t was_all;
	uint8_t was_none;
	uint8_t sounded;
	uint8_t before_tab_boxes[0x2];
	embed<UiRect> tab_boxes[3];
	embed<UiRect> leader_boxes[8];
	uint8_t before_box_all[0x10];
	embed<UiRect> box_all;
	embed<UiRect> box_none;
	embed<UiRect> more_civs_box;
	embed<Button> more_civs_button;
	embed<Button> close_button;
	embed<CheckBox> check_boxes[9];
	embed<ScrollBar> deals_bar;
	int16_t deals_of;
};
static_assert(offsetof(ForeignAdvisorLayout, form) == 0x0);
static_assert(offsetof(ForeignAdvisorLayout, record) == 0x5b8);
static_assert(offsetof(ForeignAdvisorLayout, labels) == 0x62c);
static_assert(offsetof(ForeignAdvisorLayout, highlight) == 0x35f4);
static_assert(offsetof(ForeignAdvisorLayout, highlight_hover) == 0x35f8);
static_assert(offsetof(ForeignAdvisorLayout, leader_xs) == 0x3614);
static_assert(offsetof(ForeignAdvisorLayout, leader_ys) == 0x3634);
static_assert(offsetof(ForeignAdvisorLayout, line_counts) == 0x3654);
static_assert(offsetof(ForeignAdvisorLayout, said) == 0x3754);
static_assert(offsetof(ForeignAdvisorLayout, best_unit) == 0x3758);
static_assert(offsetof(ForeignAdvisorLayout, hover_leader) == 0x37d8);
static_assert(offsetof(ForeignAdvisorLayout, shown_leader) == 0x37dc);
static_assert(offsetof(ForeignAdvisorLayout, hover_tab) == 0x37e0);
static_assert(offsetof(ForeignAdvisorLayout, shown_tab) == 0x37e4);
static_assert(offsetof(ForeignAdvisorLayout, cursor_set) == 0x37e8);
static_assert(offsetof(ForeignAdvisorLayout, deals_scroll) == 0x37ec);
static_assert(offsetof(ForeignAdvisorLayout, in_diplomacy) == 0x37f0);
static_assert(offsetof(ForeignAdvisorLayout, spoken) == 0x37f1);
static_assert(offsetof(ForeignAdvisorLayout, hover_all) == 0x37f9);
static_assert(offsetof(ForeignAdvisorLayout, hover_none) == 0x37fa);
static_assert(offsetof(ForeignAdvisorLayout, was_all) == 0x37fb);
static_assert(offsetof(ForeignAdvisorLayout, was_none) == 0x37fc);
static_assert(offsetof(ForeignAdvisorLayout, sounded) == 0x37fd);
static_assert(offsetof(ForeignAdvisorLayout, tab_boxes) == 0x3800);
static_assert(offsetof(ForeignAdvisorLayout, leader_boxes) == 0x3830);
static_assert(offsetof(ForeignAdvisorLayout, box_all) == 0x38c0);
static_assert(offsetof(ForeignAdvisorLayout, box_none) == 0x38d0);
static_assert(offsetof(ForeignAdvisorLayout, more_civs_box) == 0x38e0);
static_assert(offsetof(ForeignAdvisorLayout, more_civs_button) == 0x38f0);
static_assert(offsetof(ForeignAdvisorLayout, close_button) == 0x3fc4);
static_assert(offsetof(ForeignAdvisorLayout, check_boxes) == 0x4698);
static_assert(offsetof(ForeignAdvisorLayout, first_input) == 0x34e4);
static_assert(offsetof(ForeignAdvisorLayout, fonts) == 0x35e8);
static_assert(offsetof(ForeignAdvisorLayout, relation_colors) == 0x35fc);
static_assert(offsetof(ForeignAdvisorLayout, deals_bar) == 0x81cc);
static_assert(offsetof(ForeignAdvisorLayout, deals_of) == 0x958c);

struct ForeignAdvisor : View<ForeignAdvisor, ForeignAdvisorLayout> {
	using View::View;
	CIV3_FIELDS(form, record, labels, first_input, fonts, highlight, highlight_hover, relation_colors, leader_xs, leader_ys, line_counts, said, best_unit,
	            hover_leader, shown_leader, hover_tab, shown_tab, cursor_set, deals_scroll, in_diplomacy, spoken,
	            hover_all, hover_none, was_all, was_none, sounded, tab_boxes, leader_boxes, box_all, box_none,
	            more_civs_box, more_civs_button, close_button, check_boxes, deals_bar, deals_of)
	CIV3_VIRTUAL(kind, Advisor::kind_slot, int32_t())

	static ForeignAdvisor from_record_io(DataIO io) {
		return civ3::containing<ForeignAdvisor>(io, uint32_t{offsetof(ForeignAdvisorLayout, record) + offsetof(ForeignRecordLayout, io)});
	}
};

CIV3_GLOBAL(the_foreign_advisor, foreign_advisor, ForeignAdvisor);

// Whether the screen may tell of the two: the debug bits' 4 outside a network
// game, one of them the player, or both met with an embassy or spy with one.
bool foreign_advisor_knows_pair(rc::Cpu& c, ForeignAdvisor self, int32_t a, int32_t b);
// The same of three.
bool foreign_advisor_knows_triple(rc::Cpu& c, ForeignAdvisor self, int32_t a, int32_t b, int32_t d);
// The lines that a triangle of three places crosses, counted so that the next
// lines between those places go aside.
void foreign_advisor_count_crossing(rc::Cpu& c, ForeignAdvisor self, int32_t a, int32_t b, int32_t d);
// A line between two places.
void foreign_advisor_draw_line(rc::Cpu& c, ForeignAdvisor self, int32_t a, int32_t b, uint32_t color);
// A dashed triangle: an alliance or embargo of two against a third.
void foreign_advisor_draw_triangle(rc::Cpu& c, ForeignAdvisor self, int32_t a, int32_t b, int32_t d, uint32_t color);
// The lines of the relations tab.
void foreign_advisor_draw_relations(rc::Cpu& c, ForeignAdvisor self);
// The lines of the trade tab.
void foreign_advisor_draw_trade(rc::Cpu& c, ForeignAdvisor self);
// The leaders' pictures, by mood, and their highlights.
void foreign_advisor_draw_leaders(rc::Cpu& c, ForeignAdvisor self);
// The relations tab's legends and check boxes.
void foreign_advisor_draw_relations_panel(rc::Cpu& c, ForeignAdvisor self);
// The trade tab's.
void foreign_advisor_draw_trade_panel(rc::Cpu& c, ForeignAdvisor self);
// The deals tab: both sides' items of the place chosen, with their turns left.
void foreign_advisor_draw_deals_panel(rc::Cpu& c, ForeignAdvisor self);
// The title.
void foreign_advisor_draw_title(rc::Cpu& c, ForeignAdvisor self);
// The leaders' names.
void foreign_advisor_draw_names(rc::Cpu& c, ForeignAdvisor self);
// The check-all and check-none words.
void foreign_advisor_draw_buttons(rc::Cpu& c, ForeignAdvisor self);
// The screen drawn (slot 0x58).
void foreign_advisor_draw(rc::Cpu& c, ForeignAdvisor self);
// A poll (slot 0x118): redrawn where a check box changed.
int32_t foreign_advisor_poll(rc::Cpu& c, ForeignAdvisor self);
// Whether it may close (slot 0x178): its art released, outside diplomacy.
bool foreign_advisor_can_close(rc::Cpu& c, ForeignAdvisor self);
// Which advisor it is (slot 0x170).
int32_t foreign_advisor_kind(rc::Cpu& c, uint32_t self);
// Whether it left for the diplomacy screen (slot 0x174).
bool foreign_advisor_in_diplomacy(rc::Cpu& c, ForeignAdvisor self);
// The deals' scroll bar moved (slot 0xe8).
void foreign_advisor_scrolled(rc::Cpu& c, ForeignAdvisor self, int32_t unused, int32_t position);
// Its state as it is made (slot 0x184).
void foreign_advisor_reset(rc::Cpu& c, Advisor self);
// Opens the close button and, if the screen player has met more than seven
// active non-barbarian players, opens the "more civs" button (0x0052fb40).
void foreign_advisor_arrange(rc::Cpu& c, ForeignAdvisor self);
// The pointer moved (slot 0x6c); a leader newly under it gets a word.
void foreign_advisor_on_move(rc::Cpu& c, ForeignAdvisor self, int32_t x, int32_t y);
// The left button (slot 0x74): a tab, a leader or the check-all words.
void foreign_advisor_on_left(rc::Cpu& c, ForeignAdvisor self, int32_t x, int32_t y);
// A control's press (slot 0xd4): MORE_CIVS's menu of those not listed.
void foreign_advisor_on_button(rc::Cpu& c, ForeignAdvisor self, int32_t id);
// A double click (slot 0x98): diplomacy with the leader.
void foreign_advisor_on_double(rc::Cpu& c, Window self, int32_t x, int32_t y);
// The right button (slot 0x80): the Civilopedia, or with shift the menu.
void foreign_advisor_on_right(rc::Cpu& c, ForeignAdvisor self, int32_t x, int32_t y);

// The screen's next word's kind on a leader (0x00535680): its count of
// words said (0x3754) turned to the next of 0, 1 and 2.
int32_t foreign_advisor_next_word_kind(rc::Cpu& c, ForeignAdvisor self);
// The first of its eight leaders spoken to (0x005356b0), or 0 for none.
int32_t foreign_advisor_first_spoken(rc::Cpu& c, ForeignAdvisor self);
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
bool foreign_advice_text(rc::Cpu& c, Advisor self, int32_t which, int32_t kind);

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

CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_delete, foreign_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_base_delete, foreign_advisor_base_delete);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_dataio_delete, foreign_advisor_dataio_delete);
CIV3_NATIVE(thiscall, civ3::ui::window_scroll_tracked, window_scroll_tracked);
