// Trade advisor screen (F2).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3 {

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
struct TradeAdvisor : View<TradeAdvisor, TradeAdvisorLayout> {
	using View::View;
	CIV3_FIELDS(advisor, labels, button_text, tip_text, label_font, offset_unconnected, offset_connected, offset_civs, civ_ids, hover, unknown_22e0,
	            cursor_set, busy, close, received_box, spare_box, unused_box, city_boxes, civ_boxes, tip_rect, regions,
	            scroll_connected, scroll_civs, scroll_cities)

};

CIV3_GLOBAL(the_trade_advisor, trade_advisor, TradeAdvisor);

namespace ui {

void trade_reset(TradeAdvisor self);
void trade_button(Window self, int32_t id);

// Hover tooltips and Civilopedia clicks for each panel (0x005adb20, 0x005ae060, 0x005ae460, 0x005ae8a0, 0x005aeb80).
bool trade_explain_received(TradeAdvisor self, int32_t x, int32_t y, bool pressed);
bool trade_explain_spare(TradeAdvisor self, int32_t x, int32_t y, bool pressed);
bool trade_explain_unused(TradeAdvisor self, int32_t x, int32_t y, bool pressed);
bool trade_explain_city(TradeAdvisor self, int32_t x, int32_t y, bool pressed);
bool trade_explain_civ(TradeAdvisor self, int32_t x, int32_t y, bool pressed);

// 0x005ad4c0, 0x005ad5b0
int32_t trade_count_routed(TradeAdvisor self);
int32_t trade_count_no_route(TradeAdvisor self);
// 0x005ab680
void trade_arrange(TradeAdvisor self);

void trade_paint(TradeAdvisor self);
void trade_draw_heading(TradeAdvisor self);
void trade_draw_resources(TradeAdvisor self);
void trade_draw_connected(TradeAdvisor self);
void trade_draw_unconnected(TradeAdvisor self);
void trade_draw_civs(TradeAdvisor self);

void trade_click(Advisor self, int32_t x, int32_t y);
void trade_right_click(TradeAdvisor self, int32_t x, int32_t y);

void trade_draw_received(TradeAdvisor self);
void trade_draw_spare(TradeAdvisor self);
void trade_draw_unused(TradeAdvisor self);
void trade_draw_city_goods(TradeAdvisor self, UiRect box, City city);
void trade_draw_civ(TradeAdvisor self, UiRect box, int32_t other);

void trade_move(TradeAdvisor self, int32_t x, int32_t y);
void trade_scrolled(TradeAdvisor self, int32_t which, int32_t position);
void trade_double_click(TradeAdvisor self, int32_t x, int32_t y);
void trade_wheel(TradeAdvisor self, int32_t delta, int32_t x, int32_t y);
uint8_t trade_busy(TradeAdvisor self);

bool trade_advisor_more_advice(TradeAdvisor self);
bool trade_advisor_route_advice(TradeAdvisor self);
bool trade_advisor_embargo_advice(TradeAdvisor self);
bool trade_advisor_has_nothing(TradeAdvisor self);
uint32_t trade_net_resource_amount(TradeAdvisor self, int32_t good, int32_t from, int32_t to);
TradeAdvisor trade_construct(TradeAdvisor self);
void trade_destruct(Form self);
Form trade_delete(Form self, uint32_t flags);
Form trade_delete_from_surface(Surface surface, uint32_t flags);

} // namespace ui
} // namespace civ3

