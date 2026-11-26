// The trade advisor (F2): its screen's resources, the cities on and off the
// trade network, and the boxes of the eight civilizations it can trade with.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3 {

// The members used by the trade advisor's reset, drawing and input methods.
struct TradeAdvisorLayout {
	static constexpr bool partial = true;

	embed<Advisor> advisor;
	char labels[23][0x104];             // 0x05b8
	char button_text[4][0x104];        // 0x1d14, TRADE_ADVISOR_BUTTONS
	char tip_text[0x104];              // 0x2124
	gaddr<DrawingFont> label_font;     // 0x2228
	int32_t offset_unconnected;        // 0x222c
	int32_t offset_connected;          // 0x2230
	int32_t offset_civs;               // 0x2234
	int32_t civ_ids[35];               // 0x2238
	int32_t hover[7];                  // 0x22c4, rows and boxes last explained
	int32_t unknown_22e0;              // 0x22e0, cleared by trade_reset
	uint8_t cursor_set;                // 0x22e4
	uint8_t busy;                      // 0x22e5, opening diplomacy
	uint8_t pad1[2];
	embed<Button> close;               // 0x22e8
	uint8_t pad2[0x29ec - 0x29bc];
	embed<UiRect> received_box;        // 0x29ec
	embed<UiRect> spare_box;           // 0x29fc
	embed<UiRect> unused_box;          // 0x2a0c
	embed<UiRect> city_boxes[8];       // 0x2a1c
	embed<UiRect> civ_boxes[8];        // 0x2a9c
	embed<UiRect> tip_rect;            // 0x2b1c
	embed<RegionMap> regions;          // 0x2b2c
	embed<ScrollBar> scroll_connected; // 0x2b8c
	embed<ScrollBar> scroll_civs;     // 0x3f4c
	embed<ScrollBar> scroll_cities;    // 0x530c
};
static_assert(offsetof(TradeAdvisorLayout, labels) == 0x05b8);
static_assert(offsetof(TradeAdvisorLayout, tip_text) == 0x2124);
static_assert(offsetof(TradeAdvisorLayout, tip_rect) == 0x2b1c);
static_assert(offsetof(TradeAdvisorLayout, label_font) == 0x2228);
static_assert(offsetof(TradeAdvisorLayout, offset_unconnected) == 0x222c);
static_assert(offsetof(TradeAdvisorLayout, civ_ids) == 0x2238);
static_assert(offsetof(TradeAdvisorLayout, hover) == 0x22c4);
static_assert(offsetof(TradeAdvisorLayout, cursor_set) == 0x22e4);
static_assert(offsetof(TradeAdvisorLayout, close) == 0x22e8);
static_assert(offsetof(TradeAdvisorLayout, received_box) == 0x29ec);
static_assert(offsetof(TradeAdvisorLayout, city_boxes) == 0x2a1c);
static_assert(offsetof(TradeAdvisorLayout, civ_boxes) == 0x2a9c);
static_assert(offsetof(TradeAdvisorLayout, regions) == 0x2b2c);
static_assert(offsetof(TradeAdvisorLayout, scroll_connected) == 0x2b8c);
static_assert(offsetof(TradeAdvisorLayout, scroll_civs) == 0x3f4c);
static_assert(offsetof(TradeAdvisorLayout, scroll_cities) == 0x530c);

struct TradeAdvisor : View<TradeAdvisor, TradeAdvisorLayout> {
	using View::View;
	CIV3_FIELDS(advisor, labels, button_text, tip_text, label_font, offset_unconnected, offset_connected, offset_civs, civ_ids, hover, unknown_22e0,
	            cursor_set, busy, close, received_box, spare_box, unused_box, city_boxes, civ_boxes, tip_rect, regions,
	            scroll_connected, scroll_civs, scroll_cities)

};

CIV3_GLOBAL(the_trade_advisor, trade_advisor, TradeAdvisor);

namespace ui {

// Slot 0x184: its rectangles, regions, scroll bars and button made anew.
void trade_reset(rc::Cpu& c, TradeAdvisor self);

// Slot 0xe8: a button: close (10).
void trade_button(rc::Cpu& c, Window self, int32_t id);

// What the pointer at (x, y) is over in the received resources' row
// (0x005adb20): each good the player uses that it receives, each of its
// tiles of it on the trade network past those it offers away, an icon's
// step along; over one, with `pressed` the Civilopedia at the good, else
// its tip (the label and the city nearest the tile), unless it is the one
// shown. Whether the pointer is over one.
bool trade_explain_received(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y, bool pressed);
// The same of the spare resources' row (0x005ae060): each copy of a good
// the player has to spare, an icon's step along; over one, the first other
// in the game that buys it of the player, not yet passed in the row, with
// `pressed` the Civilopedia at the good, and its tip (the label, the good
// and the buyer), unless it is the one shown.
bool trade_explain_spare(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y, bool pressed);
// The same of the resources offered away (0x005ae460): each offer of a
// good, an icon's step along; over one, the first other in the game that
// the player sells it to, not yet passed (each row passes as many more as
// its number), with `pressed` the Civilopedia at the good, and its tip
// (the good, the label and the buyer), unless it is the one shown.
bool trade_explain_unused(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y, bool pressed);
// The same of the cities off the network (0x005ae8a0): each of the
// player's that does not reach its capital, past those scrolled by, a row
// of 0x2c; over one's line, with `pressed` the Civilopedia at the trade's
// concept, else its tip (labels by whether it is on the capital's
// landmass, and its name), unless it is the one shown.
bool trade_explain_city(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y, bool pressed);
// The same of the civilizations' boxes (0x005aeb80): the box under the
// pointer kept (0x22c4), with a sound for a new one. Over one with no
// route, why (a war, an embargo either way, or the capitals' landmasses,
// whose Civilopedia entry `pressed` opens), its tip unless it is the one
// shown or `pressed`. Over one with a route (counted past those scrolled
// by), each good it can sell the player, an icon's step along: over one,
// with `pressed` the Civilopedia at the good, else its tip (the label, the
// good and the seller), unless it is the one shown. Whether it was over a
// box of a civilization with a route, or one without.
bool trade_explain_civ(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y, bool pressed);
// The counts of the civilizations it may list (met, or any in debug mode
// outside a network game) that trade no resource with the player and have a
// trade route with it (0x005ad4c0), or none (0x005ad5b0).
int32_t trade_count_routed(rc::Cpu& c, TradeAdvisor self);
int32_t trade_count_no_route(rc::Cpu& c, TradeAdvisor self);
// The three scroll bars set to what the lists hold (0x005ab680).
void trade_arrange(rc::Cpu& c, TradeAdvisor self);

// Slot 0x58: its own drawing.
void trade_paint(rc::Cpu& c, TradeAdvisor self);

void trade_draw_heading(rc::Cpu& c, TradeAdvisor self);
void trade_draw_resources(rc::Cpu& c, TradeAdvisor self);
void trade_draw_connected(rc::Cpu& c, TradeAdvisor self);
void trade_draw_unconnected(rc::Cpu& c, TradeAdvisor self);

// The eight boxes, those it trades with first, then those it could, then
// those with no route, each list under its heading.
void trade_draw_civs(rc::Cpu& c, TradeAdvisor self);

// Slot 0x74: a click, each area told. Slot 0x80's right click likewise.
void trade_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y);
void trade_right_click(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y);

void trade_draw_received(rc::Cpu& c, TradeAdvisor self);
void trade_draw_spare(rc::Cpu& c, TradeAdvisor self);
void trade_draw_unused(rc::Cpu& c, TradeAdvisor self);

// A city's resources in its box.
void trade_draw_city_goods(rc::Cpu& c, TradeAdvisor self, UiRect box, City city);

// A civilization's name and what it can sell in its box.
void trade_draw_civ(rc::Cpu& c, TradeAdvisor self, UiRect box, int32_t other);

// Slot 0x6c: the pointer moved.
void trade_move(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y);

// Slots 0xe4 and 0xe8: a scroll bar (0 the civilizations, 1 the cities off
// the network, 2 on it) moved to `position`.
void trade_scrolled(rc::Cpu& c, TradeAdvisor self, int32_t which, int32_t position);

// Slot 0x98: a double click: diplomacy with the box's civilization.
void trade_double_click(rc::Cpu& c, TradeAdvisor self, int32_t x, int32_t y);

// Slot 0x64: the wheel, over the list it is on.
void trade_wheel(rc::Cpu& c, TradeAdvisor self, int32_t delta, int32_t x, int32_t y);

// Slot 0x174: whether it holds the screen, for diplomacy.
uint8_t trade_busy(rc::Cpu& c, TradeAdvisor self);

// The parameters of the trade advisor's words (TRADEADVICEMORE, ROUTE,
// EMBARGO), and the condition of WEHAVENOTHING; and the copies of a good a
// player has to spare for another (trade_net_resource_amount).
bool trade_advisor_more_advice(rc::Cpu& c, TradeAdvisor self);
bool trade_advisor_route_advice(rc::Cpu& c, TradeAdvisor self);
bool trade_advisor_embargo_advice(rc::Cpu& c, TradeAdvisor self);
bool trade_advisor_has_nothing(rc::Cpu& c, TradeAdvisor self);
uint32_t trade_net_resource_amount(rc::Cpu& c, TradeAdvisor self, int32_t good, int32_t from, int32_t to);
// Its constructor and destructor (the global trade_advisor's).
TradeAdvisor trade_construct(rc::Cpu& c, TradeAdvisor self);
void trade_destruct(rc::Cpu& c, Form self);
// The scalar deleting destructor (slot 0), and its second vtable's entry
// (0x0066f73c's slot 0xc), which holds the form's surface.
Form trade_delete(rc::Cpu& c, Form self, uint32_t flags);
Form trade_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::trade_reset, trade_reset);
CIV3_NATIVE(thiscall, civ3::ui::trade_button, trade_button);
CIV3_NATIVE(thiscall, civ3::ui::trade_explain_received, trade_explain_received);
CIV3_NATIVE(thiscall, civ3::ui::trade_explain_spare, trade_explain_spare);
CIV3_NATIVE(thiscall, civ3::ui::trade_explain_unused, trade_explain_unused);
CIV3_NATIVE(thiscall, civ3::ui::trade_explain_city, trade_explain_city);
CIV3_NATIVE(thiscall, civ3::ui::trade_explain_civ, trade_explain_civ);
CIV3_NATIVE(thiscall, civ3::ui::trade_count_routed, trade_count_routed);
CIV3_NATIVE(thiscall, civ3::ui::trade_count_no_route, trade_count_no_route);
CIV3_NATIVE(thiscall, civ3::ui::trade_arrange, trade_arrange);
CIV3_NATIVE(thiscall, civ3::ui::trade_paint, trade_paint);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_heading, trade_draw_heading);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_resources, trade_draw_resources);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_connected, trade_draw_connected);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_unconnected, trade_draw_unconnected);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_civs, trade_draw_civs);
CIV3_NATIVE(thiscall, civ3::ui::trade_click, trade_click);
CIV3_NATIVE(thiscall, civ3::ui::trade_right_click, trade_right_click);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_received, trade_draw_received);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_spare, trade_draw_spare);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_unused, trade_draw_unused);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_city_goods, trade_draw_city_goods);
CIV3_NATIVE(thiscall, civ3::ui::trade_draw_civ, trade_draw_civ);
CIV3_NATIVE(thiscall, civ3::ui::trade_move, trade_move);
CIV3_NATIVE(thiscall, civ3::ui::trade_scrolled, trade_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::trade_double_click, trade_double_click);
CIV3_NATIVE(thiscall, civ3::ui::trade_wheel, trade_wheel);
CIV3_NATIVE(thiscall, civ3::ui::trade_busy, trade_busy);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_more_advice, trade_advisor_more_advice);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_route_advice, trade_advisor_route_advice);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_embargo_advice, trade_advisor_embargo_advice);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_has_nothing, trade_advisor_has_nothing);
CIV3_NATIVE(thiscall, civ3::ui::trade_net_resource_amount, trade_net_resource_amount);
CIV3_NATIVE(thiscall, civ3::ui::trade_construct, trade_construct);
CIV3_NATIVE(thiscall, civ3::ui::trade_destruct, trade_destruct);
CIV3_NATIVE(thiscall, civ3::ui::trade_delete, trade_delete);
CIV3_NATIVE(thiscall, civ3::ui::trade_delete_from_surface, trade_delete_from_surface);
